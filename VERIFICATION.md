# C++ migration verification

## Implemented and tested

- CMake Release build on macOS produced `build/Studworks` and `build/StudworksServer`.
- `studworks_tests` passed, including WebP decode, Luau sandbox limits, and a TLS game-server join. TLS reads and writes are serialized so the client reader thread cannot race the session send path.
- `Studworks --headless` completed a local session join, character request, input, and tick.
- `Studworks --studio-headless` listed the Starter Place.
- The macOS windowed client started and remained running with an SDL2 OpenGL context.
- Development HTTP GET to `http://example.com` returned status 200.
- `Studworks --join-smoke` connected to `StudworksServer` over TLS, spawned a character, and reported `Playing` after movement to x=16.
- MinGW cross-compile produced `build-win/Studworks.exe` and `build-win/StudworksServer.exe`.
- GitHub Actions `windows-latest` built `Studworks.exe`, ran the C++ tests and `--headless`, and uploaded the Windows artifact.
- The C++ iOS simulator app launched on iPhone 27.2 and rendered the local play scene with touch controls.
- The iOS simulator `Studworks.app` rebuilt successfully after TLS, Luau, WebP, and Core Audio were added.
- The macOS windowed client opened Core Audio without the FMOD runtime and stayed in the Playing scene.

## Implemented but not tested

- WinHTTP/WinINet on a real Windows process.
- FMOD device playback. The official FMOD runtime was not installed on this host.
- Windowed networked play on Windows.
- iOS device runtime on physical hardware. The device `.app` is built unsigned in CI.

## Partially implemented

- glTF/GLB import covers embedded or external buffers and rejects scripts. Data-URI buffers are rejected.
- Windows audio falls back to a silent mixer when `fmod.dll` is missing. Apple builds use Core Audio when FMOD is absent.

## Not implemented

- Windows 7 build or test.
- Production accounts, website, and backend APIs.
- Full Studworks Studio editor.

## Compatibility notes

Windows 10/11 are the intended CI targets. Windows 7 support is not claimed. The MinGW cross-build is a local compile check; the official Release artifact is the MSVC CI build of `Studworks.exe`.
