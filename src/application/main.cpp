#include "studworks/app.hpp"

#include <iostream>
#include <string>

int main(int argc, char** argv) {
    if (argc <= 1) {
        return studworks::run_windowed_local();
    }
    const std::string flag = argv[1];
    if (flag == "--headless") {
        return studworks::run_headless();
    }
    if (flag == "--studio-headless") {
        return studworks::run_studio_headless();
    }
    if (flag == "--http-get" && argc >= 3) {
        return studworks::run_http_get(argv[2]);
    }
    if (flag == "--join") {
        std::string host = "127.0.0.1";
        int port = 7777;
        std::string username = "Player";
        if (argc >= 3) {
            const std::string addr = argv[2];
            const auto colon = addr.find(':');
            if (colon != std::string::npos) {
                host = addr.substr(0, colon);
                port = std::stoi(addr.substr(colon + 1));
            } else {
                host = addr;
            }
        }
        if (argc >= 4) {
            username = argv[3];
        }
        return studworks::run_join(host, port, username);
    }
    if (flag == "--join-smoke") {
        std::string host = "127.0.0.1";
        int port = 7777;
        std::string username = "Player";
        if (argc >= 3) {
            const std::string addr = argv[2];
            const auto colon = addr.find(':');
            if (colon != std::string::npos) {
                host = addr.substr(0, colon);
                port = std::stoi(addr.substr(colon + 1));
            } else {
                host = addr;
            }
        }
        if (argc >= 4) {
            username = argv[3];
        }
        return studworks::run_join_smoke(host, port, username);
    }
    std::cerr << "unknown flag " << flag
              << "; use (default windowed) | --headless | --join [host:port] [name] | --http-get URL | --studio-headless\n";
    return 2;
}
