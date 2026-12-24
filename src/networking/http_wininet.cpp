#include "studworks/http.hpp"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <wininet.h>
#pragma comment(lib, "wininet.lib")

namespace studworks {

HttpResponse wininet_get(const std::string& url, int timeout_ms) {
    HttpResponse response;
    HINTERNET session = InternetOpenA("Studworks/1.0", INTERNET_OPEN_TYPE_PRECONFIG, nullptr, nullptr, 0);
    if (!session) {
        response.error = "InternetOpen failed";
        return response;
    }
    DWORD timeout = static_cast<DWORD>(timeout_ms);
    InternetSetOptionA(session, INTERNET_OPTION_CONNECT_TIMEOUT, &timeout, sizeof(timeout));
    HINTERNET file = InternetOpenUrlA(session, url.c_str(), nullptr, 0,
                                      INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE, 0);
    if (!file) {
        response.error = "WinINet request failed";
        InternetCloseHandle(session);
        return response;
    }
    char buffer[4096];
    DWORD read = 0;
    while (InternetReadFile(file, buffer, sizeof(buffer), &read) && read > 0) {
        response.body.append(buffer, buffer + read);
    }
    DWORD status = 0;
    DWORD status_size = sizeof(status);
    HttpQueryInfoA(file, HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER, &status, &status_size, nullptr);
    response.status = static_cast<int>(status);
    InternetCloseHandle(file);
    InternetCloseHandle(session);
    return response;
}

}  // namespace studworks
#endif
