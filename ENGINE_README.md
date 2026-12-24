# Studworks Engine

Copyrighted proprietary C++ engine for Studworks.

The primary build is CMake. Legacy Rust crates remain in the repository for reference and are not required to build `Studworks.exe`.

## Build

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
./build/studworks_tests
./build/Studworks --headless
```

Windows Release output is `build/Release/Studworks.exe`. Place `SDL2.dll` and, for audio, the official FMOD `fmod.dll` next to the executable.

## Run

```bash
./build/Studworks
STUDWORKS_JOIN_TOKEN=... ./build/StudworksServer 0.0.0.0:7777
STUDWORKS_JOIN_TOKEN=... ./build/Studworks --join 127.0.0.1:7777 Player
```

The C++ server currently authenticates joins with `STUDWORKS_JOIN_TOKEN`. See [SECURITY.md](SECURITY.md) for the current access gate and the retired Rust QUIC notes.

See [README.md](README.md) for architecture, dependencies, and the completion checklist.

## License

All rights reserved for now unless a LICENSE file is added later.
