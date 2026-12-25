#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace studworks {

struct HttpResponse {
    int status = 0;
    std::string body;
    std::string error;
    bool ok() const { return error.empty() && status >= 200 && status < 300; }
};

class HttpClient {
public:
    explicit HttpClient(int timeout_ms = 8000);

    HttpResponse get(const std::string& url) const;
    HttpResponse post(const std::string& url, const std::string& body, const std::string& content_type) const;
    HttpResponse request(const std::string& method, const std::string& url, const std::string& body,
                         const std::string& content_type) const;

private:
    int timeout_ms_ = 8000;
};

#ifdef __APPLE__
HttpResponse apple_http_request(const std::string& method, const std::string& url, const std::string& body,
                                const std::string& content_type, int timeout_ms);
#endif

}  // namespace studworks
