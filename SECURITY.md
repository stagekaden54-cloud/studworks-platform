# Network security configuration

The C++ game server currently authenticates joins with `STUDWORKS_JOIN_TOKEN` over TCP. TLS from the previous Rust QUIC transport is not yet part of the C++ build. Do not treat the current C++ socket path as a production security boundary.

The remaining Rust iOS client still uses the previous QUIC transport. The notes below describe that transport.

The QUIC transport does not generate ephemeral self-signed certificates and does not skip certificate verification. Both server and client must be configured explicitly.

## Create a local development certificate

Run these commands in a private working directory on a machine with OpenSSL:

```sh
openssl req -x509 -newkey rsa:3072 -keyout server-key.pem -out server-cert.pem -days 365 -nodes \
  -subj "/CN=localhost" \
  -addext "subjectAltName=DNS:localhost,IP:127.0.0.1" \
  -addext "basicConstraints=critical,CA:FALSE" \
  -addext "keyUsage=digitalSignature,keyEncipherment" \
  -addext "extendedKeyUsage=serverAuth"

openssl x509 -in server-cert.pem -outform DER -out server-cert.der
openssl pkcs8 -topk8 -nocrypt -in server-key.pem -outform DER -out server-key.der
openssl rand -hex 32
```

The last command prints a random 256-bit join token. Keep the private key and join token secret. Do not commit them to Git, upload them to public CI logs, or share them in screenshots.

For a remote server, issue a certificate whose Subject Alternative Name contains the exact DNS name clients use, and set `STUDWORKS_TLS_SERVER_NAME` to that name. The local example certificate is only suitable for localhost testing.

## Server environment

The Rust QUIC game server has been removed. These variables applied to that retired server:

- `STUDWORKS_TLS_CERT_DER`: path to the server certificate in DER format.
- `STUDWORKS_TLS_KEY_DER`: path to the matching private key in unencrypted PKCS#8 DER format.
- `STUDWORKS_JOIN_TOKEN`: the random token from `openssl rand -hex 32` (at least 32 bytes).

## Client environment

Set these variables in the remaining Rust iOS client process environment:

- `STUDWORKS_TLS_SERVER_CERT_DER`: path to the trusted server certificate in DER format.
- `STUDWORKS_TLS_SERVER_NAME`: certificate DNS name; use `localhost` for the local example.
- `STUDWORKS_JOIN_TOKEN`: the same private-server join token used by the server.

The client validates the server certificate chain against the supplied trust certificate and validates the server name. A certificate mismatch or missing configuration causes the connection to fail closed.

## Current authentication boundary

The join token is a shared private-server password, not individual account authentication. Anyone who obtains it can join that server. Do not use this mechanism as a substitute for production identity, account authorization, per-user session tickets, revocation, or abuse controls. Player IDs are now allocated by the server per connection and are no longer accepted from clients.
