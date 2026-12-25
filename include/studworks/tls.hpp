#pragma once

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>

namespace studworks {

struct TlsIdentity {
    std::string cert_pem_path;
    std::string key_pem_path;
};

struct TlsClientTrust {
    std::string ca_pem_path;
    std::string server_name;
};

class TlsSession {
public:
    TlsSession();
    ~TlsSession();
    TlsSession(TlsSession&& other) noexcept;
    TlsSession& operator=(TlsSession&& other) noexcept;
    TlsSession(const TlsSession&) = delete;
    TlsSession& operator=(const TlsSession&) = delete;

    bool handshake_server(int socket, const TlsIdentity& identity, std::string& error);
    bool handshake_client(int socket, const TlsClientTrust& trust, std::string& error);
    bool send_all(const std::string& bytes);
    int recv(char* buffer, int length);
    void close();
    bool active() const { return active_; }

    static constexpr int kRecvTimeout = -2;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    bool active_ = false;
};

bool tls_write_localhost_identity(const std::string& cert_pem_path, const std::string& key_pem_path, std::string& error);
bool tls_server_identity_from_env(TlsIdentity& identity, std::string& error);
bool tls_client_trust_from_env(TlsClientTrust& trust, std::string& error);

}  // namespace studworks
