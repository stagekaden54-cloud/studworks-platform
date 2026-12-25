# Studworks Engine

Copyrighted proprietary C++ engine for Studworks.

The primary build is CMake. Windows uses `Studworks.exe`. iOS uses the same C++ engine as `Studworks.app`.

## Build

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
./build/studworks_tests
./build/Studworks --headless
```

Windows Release output is `build/Release/Studworks.exe`. Place `SDL2.dll` and, for audio, the official FMOD `fmod.dll` next to the executable.

iOS simulator build:

```bash
cmake -S . -B build-ios-sim -G Xcode \
  -DCMAKE_SYSTEM_NAME=iOS \
  -DCMAKE_OSX_SYSROOT=iphonesimulator \
  -DCMAKE_OSX_ARCHITECTURES=arm64 \
  -DCMAKE_OSX_DEPLOYMENT_TARGET=15.0
cmake --build build-ios-sim --config Release --target Studworks
```

## Run

```bash
./build/Studworks
STUDWORKS_JOIN_TOKEN=... STUDWORKS_TLS_CERT_PEM=server-cert.pem STUDWORKS_TLS_KEY_PEM=server-key.pem ./build/StudworksServer 0.0.0.0:7777
STUDWORKS_JOIN_TOKEN=... STUDWORKS_TLS_CA_PEM=server-cert.pem STUDWORKS_TLS_SERVER_NAME=localhost ./build/Studworks --join 127.0.0.1:7777 Player
```

The C++ server authenticates joins with `STUDWORKS_JOIN_TOKEN` over TLS. See [SECURITY.md](SECURITY.md) for certificate setup.

See [README.md](README.md) for architecture, dependencies, and the completion checklist.

## License

All rights reserved for now unless a LICENSE file is added later.
