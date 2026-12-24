#pragma once

#include <string>

namespace studworks {

int run_headless();
int run_windowed_local();
int run_join(const std::string& host, int port, const std::string& username);
int run_join_smoke(const std::string& host, int port, const std::string& username);
int run_http_get(const std::string& url);
int run_studio_headless();

}  // namespace studworks
