#include "studworks/game_net.hpp"

#include "studworks/scripting.hpp"

#include <chrono>
#include <csignal>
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
    static bool ready = false;
    if (!ready) {
        std::signal(SIGPIPE, SIG_IGN);
        ready = true;
    }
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

void run_starter_script(Session& session) {
    ScriptRuntime runtime;
    ScriptError error;
    if (!runtime.create(RuntimeConfig{}, error)) {
        std::cerr << "Luau runtime failed: " << error.message << "\n";
        return;
    }
    ScriptPermissions permissions;
    permissions.can_read_world = true;
    if (!runtime.bind_world(&session.world(), permissions, error)) {
        std::cerr << "Luau world bind failed: " << error.message << "\n";
        return;
    }
    ExecutionOutput output;
    const char* source = "print('Studworks Luau ready')\nprint(workspace:GetPartCount())\n";
    if (!runtime.execute("server_startup", source, output, error)) {
        std::cerr << "Luau startup script failed: " << error.message << "\n";
        return;
    }
    for (const std::string& line : output.logs) {
        std::cout << "luau: " << line << "\n";
    }
}

}  // namespace

bool GameClient::connect_to(const std::string& host, int port, const std::string& username, const std::string& token,
                            std::string& error) {
    if (!sockets_ready()) {
        error = "socket startup failed";
        return false;
    }
    TlsClientTrust trust;
    if (!tls_client_trust_from_env(trust, error)) {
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
    tls_ = std::make_unique<TlsSession>();
    if (!tls_->handshake_client(socket_, trust, error)) {
        close_socket(sock);
        socket_ = -1;
        tls_.reset();
        return false;
    }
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
        const int n = tls_ ? tls_->recv(buffer, sizeof(buffer)) : -1;
        if (n == TlsSession::kRecvTimeout) {
            continue;
        }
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
    if (!tls_ || socket_ < 0) {
        return false;
    }
    WireEnvelope envelope;
    envelope.from_client = true;
    envelope.client = message;
    return tls_->send_all(encode_envelope(envelope));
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
    if (tls_) {
        tls_->close();
        tls_.reset();
    }
    connected_ = false;
}

namespace {

struct ServerState {
    TlsIdentity identity;
    std::string token;
    Session session;
    std::mutex session_mutex;
    std::unordered_map<std::uint64_t, std::shared_ptr<TlsSession>> peers;
    std::mutex peers_mutex;
    std::atomic<bool> running{true};
    std::uint64_t next_id = 1;
};

}  // namespace

bool GameServer::start(const std::string& bind, int port, std::string& error) {
    stop();
    if (!sockets_ready()) {
        error = "socket startup failed";
        return false;
    }
    const std::string token = required_token();
    if (token.size() < 32) {
        error = "STUDWORKS_JOIN_TOKEN must contain at least 32 bytes";
        return false;
    }
    TlsIdentity identity;
    if (!tls_server_identity_from_env(identity, error)) {
        return false;
    }
    socket_t listener = socket(AF_INET, SOCK_STREAM, 0);
    if (listener == kInvalid) {
        error = "listen socket failed";
        return false;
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
        close_socket(listener);
        error = "bind/listen failed";
        return false;
    }
    sockaddr_in bound{};
#ifdef _WIN32
    int bound_len = sizeof(bound);
#else
    socklen_t bound_len = sizeof(bound);
#endif
    if (getsockname(listener, reinterpret_cast<sockaddr*>(&bound), &bound_len) == 0) {
        bound_port_ = ntohs(bound.sin_port);
    } else {
        bound_port_ = port;
    }
    listener_ = static_cast<int>(listener);
    bind_address_ = (bind == "0.0.0.0") ? "127.0.0.1" : bind;
    running_ = true;
    acceptor_ = std::thread([this, identity, token] {
        auto state = std::make_shared<ServerState>();
        state->identity = identity;
        state->token = token;
        run_starter_script(state->session);
        std::thread ticker([state] {
            while (state->running) {
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
                std::vector<std::pair<std::optional<PlayerId>, ServerMessage>> outbound;
                {
                    std::lock_guard<std::mutex> lock(state->session_mutex);
                    state->session.tick(1.0f / kTickHz);
                    outbound = state->session.drain_outbound();
                }
                std::vector<std::pair<std::uint64_t, std::shared_ptr<TlsSession>>> snapshot;
                {
                    std::lock_guard<std::mutex> lock(state->peers_mutex);
                    snapshot.assign(state->peers.begin(), state->peers.end());
                }
                for (const auto& item : outbound) {
                    WireEnvelope envelope;
                    envelope.from_client = false;
                    envelope.server = item.second;
                    const std::string frame = encode_envelope(envelope);
                    for (const auto& peer : snapshot) {
                        if (!item.first || item.first->get() == peer.first) {
                            peer.second->send_all(frame);
                        }
                    }
                }
            }
        });
        while (running_) {
            sockaddr_in remote{};
#ifdef _WIN32
            int remote_len = sizeof(remote);
#else
            socklen_t remote_len = sizeof(remote);
#endif
            socket_t client = accept(static_cast<socket_t>(listener_), reinterpret_cast<sockaddr*>(&remote), &remote_len);
            if (client == kInvalid) {
                continue;
            }
            const std::uint64_t player_raw = state->next_id++;
            std::thread([state, client, player_raw] {
                auto player = PlayerId::make(player_raw);
                auto tls = std::make_shared<TlsSession>();
                std::string handshake_error;
                if (!tls->handshake_server(static_cast<int>(client), state->identity, handshake_error)) {
                    close_socket(client);
                    return;
                }
                std::vector<std::uint8_t> buffer;
                bool joined = false;
                char chunk[2048];
                while (true) {
                    const int n = tls->recv(chunk, sizeof(chunk));
                    if (n == TlsSession::kRecvTimeout) {
                        continue;
                    }
                    if (n <= 0) {
                        break;
                    }
                    buffer.insert(buffer.end(), chunk, chunk + n);
                    std::string decode_error;
                    while (auto envelope = try_decode(buffer, &decode_error)) {
                        if (!envelope->from_client) {
                            continue;
                        }
                        if (!joined) {
                            if (envelope->client.kind != ClientMessage::Kind::Join ||
                                !constant_time_equal(envelope->client.join_token, state->token)) {
                                ServerMessage rejected;
                                rejected.kind = ServerMessage::Kind::JoinRejected;
                                rejected.reason = JoinRejectReason::Unauthorized;
                                WireEnvelope out;
                                out.from_client = false;
                                out.server = rejected;
                                tls->send_all(encode_envelope(out));
                                tls->close();
                                close_socket(client);
                                return;
                            }
                        }
                        std::vector<std::pair<std::optional<PlayerId>, ServerMessage>> outbound;
                        {
                            std::lock_guard<std::mutex> lock(state->session_mutex);
                            state->session.handle(*player, envelope->client);
                            outbound = state->session.drain_outbound();
                            joined = state->session.players().get(*player) != nullptr;
                        }
                        if (joined) {
                            std::lock_guard<std::mutex> lock(state->peers_mutex);
                            state->peers[player_raw] = tls;
                        }
                        std::vector<std::pair<std::uint64_t, std::shared_ptr<TlsSession>>> snapshot;
                        {
                            std::lock_guard<std::mutex> lock(state->peers_mutex);
                            snapshot.assign(state->peers.begin(), state->peers.end());
                        }
                        for (const auto& item : outbound) {
                            WireEnvelope out;
                            out.from_client = false;
                            out.server = item.second;
                            const std::string frame = encode_envelope(out);
                            for (const auto& peer : snapshot) {
                                if (!item.first || item.first->get() == peer.first) {
                                    peer.second->send_all(frame);
                                }
                            }
                        }
                        if (envelope->client.kind == ClientMessage::Kind::Leave) {
                            tls->close();
                            close_socket(client);
                            std::lock_guard<std::mutex> lock(state->peers_mutex);
                            state->peers.erase(player_raw);
                            return;
                        }
                    }
                }
                {
                    std::lock_guard<std::mutex> lock(state->session_mutex);
                    ClientMessage leave;
                    leave.kind = ClientMessage::Kind::Leave;
                    state->session.handle(*player, leave);
                }
                std::lock_guard<std::mutex> lock(state->peers_mutex);
                state->peers.erase(player_raw);
                tls->close();
                close_socket(client);
            }).detach();
        }
        state->running = false;
        ticker.join();
    });
    return true;
}

void GameServer::stop() {
    running_ = false;
    if (listener_ >= 0) {
#ifdef _WIN32
        shutdown(static_cast<socket_t>(listener_), SD_BOTH);
#else
        shutdown(static_cast<socket_t>(listener_), SHUT_RDWR);
#endif
        if (bound_port_ > 0) {
            socket_t wake = socket(AF_INET, SOCK_STREAM, 0);
            if (wake != kInvalid) {
                sockaddr_in addr{};
                addr.sin_family = AF_INET;
                addr.sin_port = htons(static_cast<std::uint16_t>(bound_port_));
                inet_pton(AF_INET, bind_address_.c_str(), &addr.sin_addr);
                connect(wake, reinterpret_cast<sockaddr*>(&addr), sizeof(addr));
                close_socket(wake);
            }
        }
        close_socket(static_cast<socket_t>(listener_));
        listener_ = -1;
    }
    if (acceptor_.joinable()) {
        acceptor_.join();
    }
    bound_port_ = 0;
}

void GameServer::accept_loop() {}
void GameServer::tick_loop() {}

int run_game_server(const std::string& bind, int port) {
    GameServer server;
    std::string error;
    if (!server.start(bind, port, error)) {
        std::cerr << error << "\n";
        return 1;
    }
    std::cout << "StudworksServer listening on " << bind << ":" << server.bound_port() << " with TLS\n";
    while (true) {
        std::this_thread::sleep_for(std::chrono::seconds(1));
    }
}

}  // namespace studworks
