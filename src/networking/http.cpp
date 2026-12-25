#include "studworks/http.hpp"

#include <cstdlib>
#include <cstring>
#include <string>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winhttp.h>
#pragma comment(lib, "winhttp.lib")
#elif !defined(__APPLE__)
#include <arpa/inet.h>
#include <netdb.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace studworks {
namespace {

struct UrlParts {
    bool https = false;
    std::string host;
    std::string path = "/";
    int port = 80;
};

bool parse_url(const std::string& url, UrlParts& parts, std::string& error) {
    std::string rest = url;
    if (rest.rfind("https://", 0) == 0) {
        parts.https = true;
        parts.port = 443;
        rest = rest.substr(8);
    } else if (rest.rfind("http://", 0) == 0) {
        rest = rest.substr(7);
    } else {
        error = "URL must start with http:// or https://";
        return false;
    }
    const auto slash = rest.find('/');
    std::string hostport = slash == std::string::npos ? rest : rest.substr(0, slash);
    parts.path = slash == std::string::npos ? "/" : rest.substr(slash);
    const auto colon = hostport.find(':');
    if (colon != std::string::npos) {
        parts.host = hostport.substr(0, colon);
        parts.port = std::stoi(hostport.substr(colon + 1));
    } else {
        parts.host = hostport;
    }
    if (parts.host.empty()) {
        error = "URL host is empty";
        return false;
    }
    return true;
}

#ifdef _WIN32
std::wstring widen(const std::string& text) {
    if (text.empty()) {
        return L"";
    }
    const int size = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, nullptr, 0);
    std::wstring out(static_cast<std::size_t>(size - 1), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, out.data(), size);
    return out;
}

HttpResponse winhttp_request(const std::string& method, const UrlParts& parts, const std::string& body,
                             const std::string& content_type, int timeout_ms) {
    HttpResponse response;
    HINTERNET session = WinHttpOpen(L"Studworks/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME,
                                    WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) {
        response.error = "WinHttpOpen failed";
        return response;
    }
    WinHttpSetTimeouts(session, timeout_ms, timeout_ms, timeout_ms, timeout_ms);
    HINTERNET connect = WinHttpConnect(session, widen(parts.host).c_str(), static_cast<INTERNET_PORT>(parts.port), 0);
    if (!connect) {
        response.error = "WinHttpConnect failed";
        WinHttpCloseHandle(session);
        return response;
    }
    const DWORD flags = parts.https ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET request = WinHttpOpenRequest(connect, widen(method).c_str(), widen(parts.path).c_str(), nullptr,
                                           WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!request) {
        response.error = "WinHttpOpenRequest failed";
        WinHttpCloseHandle(connect);
        WinHttpCloseHandle(session);
        return response;
    }
    std::wstring headers;
    if (!content_type.empty()) {
        headers = L"Content-Type: " + widen(content_type);
    }
    const BOOL sent = WinHttpSendRequest(request, headers.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : headers.c_str(),
                                         headers.empty() ? 0 : static_cast<DWORD>(-1),
                                         body.empty() ? WINHTTP_NO_REQUEST_DATA : const_cast<char*>(body.data()),
                                         static_cast<DWORD>(body.size()), static_cast<DWORD>(body.size()), 0);
    if (!sent || !WinHttpReceiveResponse(request, nullptr)) {
        response.error = "WinHTTP request failed";
        WinHttpCloseHandle(request);
        WinHttpCloseHandle(connect);
        WinHttpCloseHandle(session);
        return response;
    }
    DWORD status = 0;
    DWORD status_size = sizeof(status);
    WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                        &status, &status_size, WINHTTP_NO_HEADER_INDEX);
    response.status = static_cast<int>(status);
    DWORD available = 0;
    while (WinHttpQueryDataAvailable(request, &available) && available > 0) {
        std::string chunk(available, '\0');
        DWORD read = 0;
        if (!WinHttpReadData(request, chunk.data(), available, &read)) {
            break;
        }
        chunk.resize(read);
        response.body += chunk;
    }
    WinHttpCloseHandle(request);
    WinHttpCloseHandle(connect);
    WinHttpCloseHandle(session);
    return response;
}

#elif !defined(__APPLE__)
HttpResponse posix_request(const std::string& method, const UrlParts& parts, const std::string& body,
                           const std::string& content_type) {
    HttpResponse response;
    if (parts.https) {
        response.error = "HTTPS on this development host requires the Windows WinHTTP client";
        return response;
    }
    addrinfo hints{};
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* result = nullptr;
    const std::string port = std::to_string(parts.port);
    if (getaddrinfo(parts.host.c_str(), port.c_str(), &hints, &result) != 0) {
        response.error = "DNS lookup failed";
        return response;
    }
    int fd = -1;
    for (addrinfo* rp = result; rp; rp = rp->ai_next) {
        fd = static_cast<int>(socket(rp->ai_family, rp->ai_socktype, rp->ai_protocol));
        if (fd >= 0 && connect(fd, rp->ai_addr, rp->ai_addrlen) == 0) {
            break;
        }
        if (fd >= 0) {
            close(fd);
            fd = -1;
        }
    }
    freeaddrinfo(result);
    if (fd < 0) {
        response.error = "connect failed";
        return response;
    }
    std::string request = method + " " + parts.path + " HTTP/1.1\r\nHost: " + parts.host +
                          "\r\nConnection: close\r\n";
    if (!body.empty()) {
        request += "Content-Type: " + content_type + "\r\nContent-Length: " + std::to_string(body.size()) + "\r\n";
    }
    request += "\r\n";
    request += body;
    send(fd, request.data(), request.size(), 0);
    std::string raw;
    char buffer[4096];
    ssize_t n = 0;
    while ((n = recv(fd, buffer, sizeof(buffer), 0)) > 0) {
        raw.append(buffer, buffer + n);
    }
    close(fd);
    const auto split = raw.find("\r\n\r\n");
    if (split == std::string::npos) {
        response.error = "invalid HTTP response";
        return response;
    }
    const std::string header = raw.substr(0, split);
    response.body = raw.substr(split + 4);
    const auto code_at = header.find(' ');
    if (code_at != std::string::npos) {
        response.status = std::atoi(header.c_str() + code_at + 1);
    }
    return response;
}
#endif

}  // namespace

#ifdef _WIN32
HttpResponse wininet_get(const std::string& url, int timeout_ms);
#endif

HttpClient::HttpClient(int timeout_ms) : timeout_ms_(timeout_ms) {}

HttpResponse HttpClient::get(const std::string& url) const { return request("GET", url, {}, {}); }

HttpResponse HttpClient::post(const std::string& url, const std::string& body, const std::string& content_type) const {
    return request("POST", url, body, content_type);
}

HttpResponse HttpClient::request(const std::string& method, const std::string& url, const std::string& body,
                                 const std::string& content_type) const {
    HttpResponse response;
    UrlParts parts;
    if (!parse_url(url, parts, response.error)) {
        return response;
    }
#ifdef _WIN32
    response = winhttp_request(method, parts, body, content_type, timeout_ms_);
    if (!response.error.empty() && method == "GET") {
        HttpResponse fallback = wininet_get(url, timeout_ms_);
        if (fallback.error.empty()) {
            return fallback;
        }
    }
    return response;
#elif defined(__APPLE__)
    return apple_http_request(method, url, body, content_type, timeout_ms_);
#else
    (void)timeout_ms_;
    return posix_request(method, parts, body, content_type);
#endif
}

}  // namespace studworks
