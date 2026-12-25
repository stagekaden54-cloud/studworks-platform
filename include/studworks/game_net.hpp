#pragma once

#include "studworks/protocol.hpp"
#include "studworks/tls.hpp"

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace studworks {

class GameClient {
public:
    bool connect_to(const std::string& host, int port, const std::string& username, const std::string& token,
                    std::string& error);
    void close();
    bool send(const ClientMessage& message);
    void poll(ClientView& view, std::string& status);
    bool connected() const { return connected_; }

private:
    void reader_loop();

    int socket_ = -1;
    std::unique_ptr<TlsSession> tls_;
    std::atomic<bool> connected_{false};
    std::atomic<bool> stop_{false};
    std::thread reader_;
    std::mutex mutex_;
    std::vector<std::uint8_t> inbox_;
    std::string status_ = "Disconnected";
};

class GameServer {
public:
    bool start(const std::string& bind, int port, std::string& error);
    void stop();
    int bound_port() const { return bound_port_; }

private:
    void accept_loop();
    void tick_loop();

    int listener_ = -1;
    int bound_port_ = 0;
    std::string bind_address_ = "127.0.0.1";
    std::atomic<bool> running_{false};
    std::thread acceptor_;
    std::thread ticker_;
};

int run_game_server(const std::string& bind, int port);

}  // namespace studworks
