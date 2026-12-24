#include "studworks/game_net.hpp"

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <unordered_map>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#pragma comment(lib, "ws2_32.lib")
using socket_t = SOCKET;
constexpr socket_t kInvalid = INVALID_SOCKET;
#else
#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
using socket_t = int;
constexpr socket_t kInvalid = -1;
#endif

namespace studworks {
namespace {

bool sockets_ready() {
#ifdef _WIN32
    static bool ready = false;
    if (!ready) {
        WSADATA data;
        ready = WSAStartup(MAKEWORD(2, 2), &data) == 0;
    }
    return ready;
#else
    return true;
#endif
}

void close_socket(socket_t sock) {
#ifdef _WIN32
    closesocket(sock);
#else
    close(sock);
#endif
}

bool send_all(socket_t sock, const std::string& bytes) {
    std::size_t sent = 0;
    while (sent < bytes.size()) {
#ifdef _WIN32
        const int n = send(sock, bytes.data() + sent, static_cast<int>(bytes.size() - sent), 0);
#else
        const ssize_t n = send(sock, bytes.data() + sent, bytes.size() - sent, 0);
#endif
        if (n <= 0) {
            return false;
        }
        sent += static_cast<std::size_t>(n);
    }
    return true;
}

bool constant_time_equal(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) {
        return false;
    }
    unsigned char diff = 0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        diff |= static_cast<unsigned char>(a[i] ^ b[i]);
    }
    return diff == 0;
}

std::string required_token() {
    const char* token = std::getenv("STUDWORKS_JOIN_TOKEN");
    return token ? std::string(token) : std::string();
}

}  // namespace

bool GameClient::connect_to(const std::string& host, int port, const std::string& username, const std::string& token,
                            std::string& error) {
    if (!sockets_ready()) {
        error = "socket startup failed";
        return false;
    }
    addrinfo hints{};
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* result = nullptr;
    const std::string port_text = std::to_string(port);
    if (getaddrinfo(host.c_str(), port_text.c_str(), &hints, &result) != 0) {
        error = "could not resolve host";
        return false;
    }
    socket_t sock = kInvalid;
    for (addrinfo* rp = result; rp; rp = rp->ai_next) {
        sock = socket(rp->ai_family, rp->ai_socktype, rp->ai_protocol);
        if (sock != kInvalid && connect(sock, rp->ai_addr, static_cast<int>(rp->ai_addrlen)) == 0) {
            break;
        }
        if (sock != kInvalid) {
            close_socket(sock);
            sock = kInvalid;
        }
    }
    freeaddrinfo(result);
    if (sock == kInvalid) {
        error = "connect failed";
        return false;
    }
    socket_ = static_cast<int>(sock);
    connected_ = true;
    stop_ = false;
    reader_ = std::thread([this] { reader_loop(); });
    ClientMessage join;
    join.kind = ClientMessage::Kind::Join;
    join.username = username;
    join.join_token = token;
    join.platform = current_platform();
    if (!send(join)) {
        error = "join send failed";
        close();
        return false;
    }
    ClientMessage request;
    request.kind = ClientMessage::Kind::RequestCharacter;
    if (!send(request)) {
        error = "character request failed";
        close();
        return false;
    }
    return true;
}

void GameClient::reader_loop() {
    char buffer[2048];
    while (!stop_) {
#ifdef _WIN32
        const int n = recv(static_cast<socket_t>(socket_), buffer, sizeof(buffer), 0);
#else
        const ssize_t n = recv(socket_, buffer, sizeof(buffer), 0);
#endif
        if (n <= 0) {
            std::lock_guard<std::mutex> lock(mutex_);
            status_ = "Server closed the connection";
            connected_ = false;
            break;
        }
        std::lock_guard<std::mutex> lock(mutex_);
        inbox_.insert(inbox_.end(), buffer, buffer + n);
    }
}

void GameClient::poll(ClientView& view, std::string& status) {
    std::lock_guard<std::mutex> lock(mutex_);
    status = status_;
    std::string error;
    while (auto envelope = try_decode(inbox_, &error)) {
        if (!envelope->from_client) {
            view.apply(envelope->server);
            if (view.join_rejected) {
                status_ = "Join rejected";
            } else if (view.local_character()) {
                status_ = "Playing";
            } else {
                status_ = "Joined";
            }
        }
    }
    status = status_;
}

bool GameClient::send(const ClientMessage& message) {
    if (socket_ < 0) {
        return false;
    }
    WireEnvelope envelope;
    envelope.from_client = true;
    envelope.client = message;
    return send_all(static_cast<socket_t>(socket_), encode_envelope(envelope));
}

void GameClient::close() {
    stop_ = true;
    if (socket_ >= 0) {
        ClientMessage leave;
        leave.kind = ClientMessage::Kind::Leave;
        send(leave);
        close_socket(static_cast<socket_t>(socket_));
        socket_ = -1;
    }
    if (reader_.joinable()) {
        reader_.join();
    }
    connected_ = false;
}

int run_game_server(const std::string& bind, int port) {
    if (!sockets_ready()) {
        std::cerr << "socket startup failed\n";
        return 1;
    }
    const std::string token = required_token();
    if (token.size() < 32) {
        std::cerr << "STUDWORKS_JOIN_TOKEN must contain at least 32 bytes\n";
        return 1;
    }
    socket_t listener = socket(AF_INET, SOCK_STREAM, 0);
    if (listener == kInvalid) {
        std::cerr << "listen socket failed\n";
        return 1;
    }
    int reuse = 1;
    setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse), sizeof(reuse));
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<std::uint16_t>(port));
    inet_pton(AF_INET, bind.c_str(), &addr.sin_addr);
    if (bind == "0.0.0.0") {
        addr.sin_addr.s_addr = INADDR_ANY;
    }
    if (::bind(listener, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0 || listen(listener, 16) != 0) {
        std::cerr << "bind/listen failed\n";
        return 1;
    }
    std::cout << "StudworksServer listening on " << bind << ":" << port << "\n";

    Session session;
    std::mutex session_mutex;
    std::unordered_map<std::uint64_t, socket_t> peers;
    std::mutex peers_mutex;
    std::atomic<bool> running{true};
    std::uint64_t next_id = 1;

    std::thread ticker([&] {
        while (running) {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            std::vector<std::pair<std::optional<PlayerId>, ServerMessage>> outbound;
            {
                std::lock_guard<std::mutex> lock(session_mutex);
                session.tick(1.0f / kTickHz);
                outbound = session.drain_outbound();
            }
            std::lock_guard<std::mutex> lock(peers_mutex);
            for (const auto& item : outbound) {
                WireEnvelope envelope;
                envelope.from_client = false;
                envelope.server = item.second;
                const std::string frame = encode_envelope(envelope);
                for (const auto& peer : peers) {
                    if (!item.first || item.first->get() == peer.first) {
                        send_all(peer.second, frame);
                    }
                }
            }
        }
    });

    while (running) {
        sockaddr_in remote{};
#ifdef _WIN32
        int remote_len = sizeof(remote);
#else
        socklen_t remote_len = sizeof(remote);
#endif
        socket_t client = accept(listener, reinterpret_cast<sockaddr*>(&remote), &remote_len);
        if (client == kInvalid) {
            continue;
        }
        const std::uint64_t player_raw = next_id++;
        std::thread([&, client, player_raw, token] {
            auto player = PlayerId::make(player_raw);
            std::vector<std::uint8_t> buffer;
            bool joined = false;
            char chunk[2048];
            while (true) {
#ifdef _WIN32
                const int n = recv(client, chunk, sizeof(chunk), 0);
#else
                const ssize_t n = recv(client, chunk, sizeof(chunk), 0);
#endif
                if (n <= 0) {
                    break;
                }
                buffer.insert(buffer.end(), chunk, chunk + n);
                std::string error;
                while (auto envelope = try_decode(buffer, &error)) {
                    if (!envelope->from_client) {
                        continue;
                    }
                    if (!joined) {
                        if (envelope->client.kind != ClientMessage::Kind::Join ||
                            !constant_time_equal(envelope->client.join_token, token)) {
                            ServerMessage rejected;
                            rejected.kind = ServerMessage::Kind::JoinRejected;
                            rejected.reason = JoinRejectReason::Unauthorized;
                            WireEnvelope out;
                            out.from_client = false;
                            out.server = rejected;
                            send_all(client, encode_envelope(out));
                            close_socket(client);
                            return;
                        }
                    }
                    std::vector<std::pair<std::optional<PlayerId>, ServerMessage>> outbound;
                    {
                        std::lock_guard<std::mutex> lock(session_mutex);
                        session.handle(*player, envelope->client);
                        outbound = session.drain_outbound();
                        joined = session.players().get(*player) != nullptr;
                    }
                    if (joined) {
                        std::lock_guard<std::mutex> lock(peers_mutex);
                        peers[player_raw] = client;
                    }
                    std::lock_guard<std::mutex> lock(peers_mutex);
                    for (const auto& item : outbound) {
                        WireEnvelope out;
                        out.from_client = false;
                        out.server = item.second;
                        const std::string frame = encode_envelope(out);
                        for (const auto& peer : peers) {
                            if (!item.first || item.first->get() == peer.first) {
                                send_all(peer.second, frame);
                            }
                        }
                    }
                    if (envelope->client.kind == ClientMessage::Kind::Leave) {
                        close_socket(client);
                        std::lock_guard<std::mutex> lock(peers_mutex);
                        peers.erase(player_raw);
                        return;
                    }
                }
            }
            {
                std::lock_guard<std::mutex> lock(session_mutex);
                ClientMessage leave;
                leave.kind = ClientMessage::Kind::Leave;
                session.handle(*player, leave);
            }
            std::lock_guard<std::mutex> lock(peers_mutex);
            peers.erase(player_raw);
            close_socket(client);
        }).detach();
    }
    running = false;
    ticker.join();
    close_socket(listener);
    return 0;
}

}  // namespace studworks
