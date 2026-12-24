#include "studworks/game_net.hpp"

#include <iostream>
#include <string>

int main(int argc, char** argv) {
    std::string bind = "0.0.0.0";
    int port = 7777;
    if (argc >= 2) {
        const std::string addr = argv[1];
        const auto colon = addr.find(':');
        if (colon != std::string::npos) {
            bind = addr.substr(0, colon);
            port = std::stoi(addr.substr(colon + 1));
        }
    }
    return studworks::run_game_server(bind, port);
}
