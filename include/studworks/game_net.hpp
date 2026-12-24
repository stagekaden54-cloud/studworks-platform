#pragma once

#include "studworks/protocol.hpp"

#include <atomic>
#include <cstdint>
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
    std::atomic<bool> connected_{false};
    std::atomic<bool> stop_{false};
    std::thread reader_;
    std::mutex mutex_;
    std::vector<std::uint8_t> inbox_;
    std::string status_ = "Disconnected";
};

int run_game_server(const std::string& bind, int port);

}  // namespace studworks
