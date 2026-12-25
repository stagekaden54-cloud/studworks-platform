#include "studworks/tls.hpp"

#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/error.h>
#include <mbedtls/pem.h>
#include <mbedtls/pk.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>

#include <cstdlib>
#include <cstring>
#include <fstream>
#include <mutex>
#include <sstream>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
using socket_t = SOCKET;
#else
#include <cerrno>
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
using socket_t = int;
#endif

namespace studworks {
namespace {

std::string mbedtls_message(int code) {
    char buffer[256];
    mbedtls_strerror(code, buffer, sizeof(buffer));
    return buffer;
}

std::string read_text_file(const std::string& path, std::string& error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        error = "could not read " + path;
        return {};
    }
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}

int bio_send(void* ctx, const unsigned char* buf, size_t len) {
    const socket_t sock = *static_cast<socket_t*>(ctx);
#ifdef _WIN32
    const int n = send(sock, reinterpret_cast<const char*>(buf), static_cast<int>(len), 0);
#else
#ifdef MSG_NOSIGNAL
    const ssize_t n = send(sock, buf, len, MSG_NOSIGNAL);
#else
    const ssize_t n = send(sock, buf, len, 0);
#endif
#endif
    if (n < 0) {
#ifdef _WIN32
        if (WSAGetLastError() == WSAEWOULDBLOCK) {
            return MBEDTLS_ERR_SSL_WANT_WRITE;
        }
#else
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            return MBEDTLS_ERR_SSL_WANT_WRITE;
        }
#endif
        return MBEDTLS_ERR_SSL_INTERNAL_ERROR;
    }
    return static_cast<int>(n);
}

int bio_recv(void* ctx, unsigned char* buf, size_t len) {
    const socket_t sock = *static_cast<socket_t*>(ctx);
#ifdef _WIN32
    const int n = recv(sock, reinterpret_cast<char*>(buf), static_cast<int>(len), 0);
#else
    const ssize_t n = recv(sock, buf, len, 0);
#endif
    if (n == 0) {
        return MBEDTLS_ERR_SSL_CONN_EOF;
    }
    if (n < 0) {
#ifdef _WIN32
        const int err = WSAGetLastError();
        if (err == WSAETIMEDOUT || err == WSAEWOULDBLOCK) {
            return MBEDTLS_ERR_SSL_WANT_READ;
        }
#else
        if (errno == EAGAIN || errno == EWOULDBLOCK || errno == ETIMEDOUT) {
            return MBEDTLS_ERR_SSL_WANT_READ;
        }
#endif
        return MBEDTLS_ERR_SSL_INTERNAL_ERROR;
    }
    return static_cast<int>(n);
}

void set_nonblocking(socket_t sock) {
#ifdef _WIN32
    u_long enabled = 1;
    ioctlsocket(sock, FIONBIO, &enabled);
#else
    const int flags = fcntl(sock, F_GETFL, 0);
    if (flags >= 0) {
        fcntl(sock, F_SETFL, flags | O_NONBLOCK);
    }
#endif
}

bool wait_socket(socket_t sock, bool writable, int timeout_ms) {
#ifdef _WIN32
    fd_set fds;
    FD_ZERO(&fds);
    FD_SET(sock, &fds);
    timeval tv{};
    tv.tv_sec = timeout_ms / 1000;
    tv.tv_usec = (timeout_ms % 1000) * 1000;
    const int rc = select(0, writable ? nullptr : &fds, writable ? &fds : nullptr, nullptr, &tv);
    return rc > 0;
#else
    pollfd pfd{};
    pfd.fd = sock;
    pfd.events = writable ? POLLOUT : POLLIN;
    return poll(&pfd, 1, timeout_ms) > 0;
#endif
}

bool seed_rng(mbedtls_entropy_context& entropy, mbedtls_ctr_drbg_context& ctr, std::string& error) {
    mbedtls_entropy_init(&entropy);
    mbedtls_ctr_drbg_init(&ctr);
    const char* pers = "studworks-tls";
    const int rc = mbedtls_ctr_drbg_seed(&ctr, mbedtls_entropy_func, &entropy, reinterpret_cast<const unsigned char*>(pers),
                                         std::strlen(pers));
    if (rc != 0) {
        error = "TLS RNG seed failed: " + mbedtls_message(rc);
        return false;
    }
    return true;
}

}  // namespace

struct TlsSession::Impl {
    socket_t socket =
#ifdef _WIN32
        INVALID_SOCKET;
#else
        -1;
#endif
    mbedtls_ssl_context ssl;
    mbedtls_ssl_config conf;
    mbedtls_x509_crt cert;
    mbedtls_pk_context key;
    mbedtls_entropy_context entropy;
    mbedtls_ctr_drbg_context ctr;
    std::mutex mutex;
    bool ready = false;

    Impl() {
        mbedtls_ssl_init(&ssl);
        mbedtls_ssl_config_init(&conf);
        mbedtls_x509_crt_init(&cert);
        mbedtls_pk_init(&key);
        mbedtls_entropy_init(&entropy);
        mbedtls_ctr_drbg_init(&ctr);
    }

    ~Impl() {
        mbedtls_ssl_free(&ssl);
        mbedtls_ssl_config_free(&conf);
        mbedtls_x509_crt_free(&cert);
        mbedtls_pk_free(&key);
        mbedtls_ctr_drbg_free(&ctr);
        mbedtls_entropy_free(&entropy);
    }
};

TlsSession::TlsSession() : impl_(std::make_unique<Impl>()) {}
TlsSession::~TlsSession() { close(); }

TlsSession::TlsSession(TlsSession&& other) noexcept : impl_(std::move(other.impl_)), active_(other.active_) {
    other.active_ = false;
}

TlsSession& TlsSession::operator=(TlsSession&& other) noexcept {
    if (this != &other) {
        close();
        impl_ = std::move(other.impl_);
        active_ = other.active_;
        other.active_ = false;
    }
    return *this;
}

bool TlsSession::handshake_server(int socket, const TlsIdentity& identity, std::string& error) {
    close();
    impl_ = std::make_unique<Impl>();
    impl_->socket = static_cast<socket_t>(socket);
    if (!seed_rng(impl_->entropy, impl_->ctr, error)) {
        return false;
    }
    const std::string cert_pem = read_text_file(identity.cert_pem_path, error);
    const std::string key_pem = read_text_file(identity.key_pem_path, error);
    if (cert_pem.empty() || key_pem.empty()) {
        return false;
    }
    int rc = mbedtls_x509_crt_parse(&impl_->cert, reinterpret_cast<const unsigned char*>(cert_pem.c_str()),
                                    cert_pem.size() + 1);
    if (rc != 0) {
        error = "server certificate parse failed: " + mbedtls_message(rc);
        return false;
    }
    rc = mbedtls_pk_parse_key(&impl_->key, reinterpret_cast<const unsigned char*>(key_pem.c_str()), key_pem.size() + 1,
                              nullptr, 0, mbedtls_ctr_drbg_random, &impl_->ctr);
    if (rc != 0) {
        error = "server private key parse failed: " + mbedtls_message(rc);
        return false;
    }
    rc = mbedtls_ssl_config_defaults(&impl_->conf, MBEDTLS_SSL_IS_SERVER, MBEDTLS_SSL_TRANSPORT_STREAM,
                                     MBEDTLS_SSL_PRESET_DEFAULT);
    if (rc != 0) {
        error = "TLS server config failed: " + mbedtls_message(rc);
        return false;
    }
    mbedtls_ssl_conf_rng(&impl_->conf, mbedtls_ctr_drbg_random, &impl_->ctr);
    mbedtls_ssl_conf_authmode(&impl_->conf, MBEDTLS_SSL_VERIFY_NONE);
    rc = mbedtls_ssl_conf_own_cert(&impl_->conf, &impl_->cert, &impl_->key);
    if (rc != 0) {
        error = "TLS server certificate setup failed: " + mbedtls_message(rc);
        return false;
    }
    rc = mbedtls_ssl_setup(&impl_->ssl, &impl_->conf);
    if (rc != 0) {
        error = "TLS server setup failed: " + mbedtls_message(rc);
        return false;
    }
    mbedtls_ssl_set_bio(&impl_->ssl, &impl_->socket, bio_send, bio_recv, nullptr);
    while ((rc = mbedtls_ssl_handshake(&impl_->ssl)) != 0) {
        if (rc != MBEDTLS_ERR_SSL_WANT_READ && rc != MBEDTLS_ERR_SSL_WANT_WRITE) {
            error = "TLS server handshake failed: " + mbedtls_message(rc);
            return false;
        }
    }
    impl_->ready = true;
    active_ = true;
    set_nonblocking(impl_->socket);
    return true;
}

bool TlsSession::handshake_client(int socket, const TlsClientTrust& trust, std::string& error) {
    close();
    impl_ = std::make_unique<Impl>();
    impl_->socket = static_cast<socket_t>(socket);
    if (!seed_rng(impl_->entropy, impl_->ctr, error)) {
        return false;
    }
    const std::string ca_pem = read_text_file(trust.ca_pem_path, error);
    if (ca_pem.empty()) {
        return false;
    }
    int rc = mbedtls_x509_crt_parse(&impl_->cert, reinterpret_cast<const unsigned char*>(ca_pem.c_str()), ca_pem.size() + 1);
    if (rc != 0) {
        error = "trusted certificate parse failed: " + mbedtls_message(rc);
        return false;
    }
    rc = mbedtls_ssl_config_defaults(&impl_->conf, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM,
                                     MBEDTLS_SSL_PRESET_DEFAULT);
    if (rc != 0) {
        error = "TLS client config failed: " + mbedtls_message(rc);
        return false;
    }
    mbedtls_ssl_conf_rng(&impl_->conf, mbedtls_ctr_drbg_random, &impl_->ctr);
    mbedtls_ssl_conf_authmode(&impl_->conf, MBEDTLS_SSL_VERIFY_REQUIRED);
    mbedtls_ssl_conf_ca_chain(&impl_->conf, &impl_->cert, nullptr);
    rc = mbedtls_ssl_setup(&impl_->ssl, &impl_->conf);
    if (rc != 0) {
        error = "TLS client setup failed: " + mbedtls_message(rc);
        return false;
    }
    rc = mbedtls_ssl_set_hostname(&impl_->ssl, trust.server_name.c_str());
    if (rc != 0) {
        error = "TLS hostname setup failed: " + mbedtls_message(rc);
        return false;
    }
    mbedtls_ssl_set_bio(&impl_->ssl, &impl_->socket, bio_send, bio_recv, nullptr);
    while ((rc = mbedtls_ssl_handshake(&impl_->ssl)) != 0) {
        if (rc != MBEDTLS_ERR_SSL_WANT_READ && rc != MBEDTLS_ERR_SSL_WANT_WRITE) {
            error = "TLS client handshake failed: " + mbedtls_message(rc);
            return false;
        }
    }
    const std::uint32_t flags = mbedtls_ssl_get_verify_result(&impl_->ssl);
    if (flags != 0) {
        error = "TLS certificate verification failed";
        return false;
    }
    impl_->ready = true;
    active_ = true;
    set_nonblocking(impl_->socket);
    return true;
}

bool TlsSession::send_all(const std::string& bytes) {
    if (!impl_) {
        return false;
    }
    std::size_t sent = 0;
    while (sent < bytes.size()) {
        int n = 0;
        {
            std::lock_guard<std::mutex> lock(impl_->mutex);
            if (!active_ || !impl_->ready) {
                return false;
            }
            n = mbedtls_ssl_write(&impl_->ssl, reinterpret_cast<const unsigned char*>(bytes.data() + sent),
                                  bytes.size() - sent);
        }
        if (n == MBEDTLS_ERR_SSL_WANT_READ || n == MBEDTLS_ERR_SSL_WANT_WRITE || n == MBEDTLS_ERR_SSL_TIMEOUT) {
            wait_socket(impl_->socket, n != MBEDTLS_ERR_SSL_WANT_READ, 50);
            continue;
        }
        if (n <= 0) {
            return false;
        }
        sent += static_cast<std::size_t>(n);
    }
    return true;
}

int TlsSession::recv(char* buffer, int length) {
    if (!impl_) {
        return -1;
    }
    while (true) {
        int n = 0;
        socket_t sock;
#ifdef _WIN32
        sock = INVALID_SOCKET;
#else
        sock = -1;
#endif
        {
            std::lock_guard<std::mutex> lock(impl_->mutex);
            if (!active_ || !impl_->ready) {
                return -1;
            }
            n = mbedtls_ssl_read(&impl_->ssl, reinterpret_cast<unsigned char*>(buffer), static_cast<std::size_t>(length));
            sock = impl_->socket;
        }
        if (n == MBEDTLS_ERR_SSL_WANT_READ || n == MBEDTLS_ERR_SSL_WANT_WRITE || n == MBEDTLS_ERR_SSL_TIMEOUT) {
            if (!wait_socket(sock, n == MBEDTLS_ERR_SSL_WANT_WRITE, 50)) {
                return kRecvTimeout;
            }
            continue;
        }
        if (n == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY) {
            return 0;
        }
        return n;
    }
}

void TlsSession::close() {
    if (!impl_) {
        active_ = false;
        return;
    }
    std::lock_guard<std::mutex> lock(impl_->mutex);
    if (impl_->ready) {
        mbedtls_ssl_close_notify(&impl_->ssl);
        impl_->ready = false;
    }
    active_ = false;
}

bool tls_write_localhost_identity(const std::string& cert_pem_path, const std::string& key_pem_path, std::string& error) {
    mbedtls_entropy_context entropy;
    mbedtls_ctr_drbg_context ctr;
    mbedtls_pk_context key;
    mbedtls_x509write_cert crt;
    mbedtls_mpi serial;
    mbedtls_entropy_init(&entropy);
    mbedtls_ctr_drbg_init(&ctr);
    mbedtls_pk_init(&key);
    mbedtls_x509write_crt_init(&crt);
    mbedtls_mpi_init(&serial);

    auto cleanup = [&] {
        mbedtls_mpi_free(&serial);
        mbedtls_x509write_crt_free(&crt);
        mbedtls_pk_free(&key);
        mbedtls_ctr_drbg_free(&ctr);
        mbedtls_entropy_free(&entropy);
    };

    const char* pers = "studworks-cert";
    int rc = mbedtls_ctr_drbg_seed(&ctr, mbedtls_entropy_func, &entropy, reinterpret_cast<const unsigned char*>(pers),
                                   std::strlen(pers));
    if (rc != 0) {
        error = "certificate RNG seed failed: " + mbedtls_message(rc);
        cleanup();
        return false;
    }
    rc = mbedtls_pk_setup(&key, mbedtls_pk_info_from_type(MBEDTLS_PK_ECKEY));
    if (rc != 0) {
        error = "certificate key setup failed: " + mbedtls_message(rc);
        cleanup();
        return false;
    }
    rc = mbedtls_ecp_gen_key(MBEDTLS_ECP_DP_SECP256R1, mbedtls_pk_ec(key), mbedtls_ctr_drbg_random, &ctr);
    if (rc != 0) {
        error = "certificate key generation failed: " + mbedtls_message(rc);
        cleanup();
        return false;
    }
    rc = mbedtls_mpi_read_string(&serial, 10, "1");
    if (rc != 0) {
        error = "certificate serial failed";
        cleanup();
        return false;
    }
    mbedtls_x509write_crt_set_md_alg(&crt, MBEDTLS_MD_SHA256);
    mbedtls_x509write_crt_set_subject_key(&crt, &key);
    mbedtls_x509write_crt_set_issuer_key(&crt, &key);
    rc = mbedtls_x509write_crt_set_subject_name(&crt, "CN=localhost");
    if (rc == 0) {
        rc = mbedtls_x509write_crt_set_issuer_name(&crt, "CN=localhost");
    }
    if (rc == 0) {
        rc = mbedtls_x509write_crt_set_serial(&crt, &serial);
    }
    if (rc == 0) {
        rc = mbedtls_x509write_crt_set_validity(&crt, "20240101000000", "20340101000000");
    }
    if (rc == 0) {
        rc = mbedtls_x509write_crt_set_basic_constraints(&crt, 0, -1);
    }
    if (rc != 0) {
        error = "certificate fields failed: " + mbedtls_message(rc);
        cleanup();
        return false;
    }

    unsigned char cert_buf[4096];
    unsigned char key_buf[4096];
    rc = mbedtls_x509write_crt_pem(&crt, cert_buf, sizeof(cert_buf), mbedtls_ctr_drbg_random, &ctr);
    if (rc != 0) {
        error = "certificate PEM write failed: " + mbedtls_message(rc);
        cleanup();
        return false;
    }
    rc = mbedtls_pk_write_key_pem(&key, key_buf, sizeof(key_buf));
    if (rc != 0) {
        error = "private key PEM write failed: " + mbedtls_message(rc);
        cleanup();
        return false;
    }
    {
        std::ofstream cert_out(cert_pem_path, std::ios::binary);
        std::ofstream key_out(key_pem_path, std::ios::binary);
        if (!cert_out || !key_out) {
            error = "could not write localhost certificate files";
            cleanup();
            return false;
        }
        cert_out << reinterpret_cast<char*>(cert_buf);
        key_out << reinterpret_cast<char*>(key_buf);
    }
    cleanup();
    return true;
}

bool tls_server_identity_from_env(TlsIdentity& identity, std::string& error) {
    const char* cert = std::getenv("STUDWORKS_TLS_CERT_PEM");
    const char* key = std::getenv("STUDWORKS_TLS_KEY_PEM");
    if (!cert || !key || !*cert || !*key) {
        error = "set STUDWORKS_TLS_CERT_PEM and STUDWORKS_TLS_KEY_PEM";
        return false;
    }
    identity.cert_pem_path = cert;
    identity.key_pem_path = key;
    return true;
}

bool tls_client_trust_from_env(TlsClientTrust& trust, std::string& error) {
    const char* ca = std::getenv("STUDWORKS_TLS_CA_PEM");
    if (!ca || !*ca) {
        ca = std::getenv("STUDWORKS_TLS_SERVER_CERT_PEM");
    }
    const char* name = std::getenv("STUDWORKS_TLS_SERVER_NAME");
    if (!ca || !*ca) {
        error = "set STUDWORKS_TLS_CA_PEM or STUDWORKS_TLS_SERVER_CERT_PEM";
        return false;
    }
    trust.ca_pem_path = ca;
    trust.server_name = (name && *name) ? name : "localhost";
    return true;
}

}  // namespace studworks
