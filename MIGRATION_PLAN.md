# Studworks C++ migration plan

This plan was written after inspecting the repository and before replacing the Rust engine as the primary implementation. Existing Rust sources stay in the tree until the C++ port accounts for their behavior.

## Inspection summary

The repository is a Rust Cargo workspace. There is no existing CMake, SDL2, OpenGL, FMOD, WinHTTP, or DirectInput implementation.

| Area | Current implementation | Migration decision |
|---|---|---|
| Engine core | `engine-core`: world slots, parts, transforms, Classic rig, quality, Starter Place JSON, scenery, chat filter, frame profiler | Port to `src/core` |
| Physics | `physics`: Rapier3D capsules, ground, scenery colliders, LOS, Classic hitboxes | Replace Rapier with a C++ character/AABB solver that keeps the same speeds, gravity, ground, scenery, LOS, and hitbox tests |
| Players | `player-system`: identity, health, clothing, spawn/despawn | Port to `src/player` |
| Session protocol | `networking/protocol`: join, input, chat, reset, interest, rate limits, snapshots | Port message semantics to `src/protocol` |
| Transport | `networking/transport`: QUIC + rustls, bincode frames | Replace with TLS TCP + length-prefixed JSON. QUIC/bincode cannot be spoken from the required C++ stack without adding a QUIC library |
| HTTP backend | Blueprint only. No HTTP client, no implemented `/api` routes | Add WinHTTP/WinINet client. Do not invent endpoints |
| Rendering | `rendering`: wgpu, WGSL sky/ground/lit/UI, Classic body, HUD | Replace with OpenGL 3.3 + a Studworks function loader |
| Window/input | winit | Replace with SDL2 |
| Audio | Kira generated jump/footstep/UI tones | Replace with FMOD Core, same generated tones and volume/mute rules |
| Assets | GLB/glTF, OBJ, PNG, JPEG, WebP budgets | Port OBJ/image/mesh validation; GLB import uses a bounded parser |
| Scripting | mlua/Luau sandbox and command queue | Port a C++ Luau host only if the Luau sources can be built; otherwise keep the command-queue contract and mark the VM incomplete |
| Desktop client | `studWorks.exe` | Replace with `Studworks.exe` |
| Game server | `studWorksServer.exe` | Replace with `StudworksServer.exe` so the C++ client still has a matching authoritative server |
| Studio | headless Starter Place + windowed view | Port headless listing; full editor remains incomplete |
| iOS | Rust `StudworksPlayer` | Out of this Windows C++ deliverable; Rust iOS sources remain until a later client port |
| Windows CI | Cargo MSVC `studWorks.exe` | Replace with CMake Release `Studworks.exe` |

## Existing bugs and incomplete work

- Production accounts, launch tickets, website, and Axum backend are not in this repository.
- Studio ribbon/panels are incomplete.
- iOS audio is a silent mixer.
- Shared join token is an interim access gate, not account authentication.
- Rapier is a Rust-only dependency and cannot remain in a C++-only Windows build.
- wgpu/WGSL must be replaced because graphics must be OpenGL only.

## Target layout

```
CMakeLists.txt
src/{core,application,platform,rendering,audio,input,networking,resources,utilities,physics,player,protocol}
include/studworks/
content/                  existing original assets
external/stb/             public-domain PNG/JPEG loader
tests/
scripts/
```

## Required stack mapping

- SDL2: window, resize, keyboard, mouse, fullscreen, focus, events
- OpenGL32 + Studworks GL loader: all drawing
- FMOD Core C API: init, SFX, music, volume, shutdown
- WinHTTP: HTTP/HTTPS requests with timeouts
- WinINet: fallback/status helpers where WinHTTP is not the right API
- DirectInput 8: not used for a second input path; SDL2 already covers keyboard and mouse
- MSVC runtime: `/MD` so the Release binary uses MSVCP140/VCRUNTIME140

## Compatibility

Windows 10 and Windows 11 are the verified CI targets (`windows-latest`). Windows 7 is a stated goal only. It will not be claimed as supported until a Windows 7-compatible toolchain and dependency set are built and tested.

## Implementation order

1. Core, physics, players, protocol, assets
2. OpenGL renderer, HUD, camera
3. SDL2 platform/input and FMOD audio
4. WinHTTP client and TLS game session
5. `Studworks.exe` / `StudworksServer.exe`
6. Tests, Windows Release CI, README, verification report
