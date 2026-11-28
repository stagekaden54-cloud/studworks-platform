# studworks-platform
# STUDWORKS — Master Platform & Engine Blueprint (`STUDWORKS_BLUEPRINT.md`)

> **Core Mission:** Build a 100% private, fan-owned, privacy-first multiplayer 3D sandbox platform and creation engine inspired by the classic 2016 stud-and-block aesthetic—free forever to play, built clean-room from scratch on modern memory-safe technology, and engineered to eliminate the anti-cheat, Linux support, and corporate policy flaws of legacy platforms.

---

## 1. Brand Identity & Ecosystem Naming
* **Platform & Player Client:** **Studworks** (`studworks.com` / `playstudworks.com`)
* **Creation Engine:** **Studworks Studio**
* **Virtual Currency:** **Studs** (optional purchases; platform is 100% free forever)
* **Custom Desktop URI Schemes:**
  * Player Client: `studworks://launch?ticket=<ONE_TIME_REDIS_TOKEN>`
  * Studio Editor: `studworks-studio://open?placeId=<PLACE_ID>`
* **Linux Flatpak App IDs:** `com.studworks.Player` & `com.studworks.Studio`
* **Clean-Room Legal Rule:** Zero leaked code, zero ripped textures/meshes/sounds, and zero trademarked terms (`Roblox`, `Blox`, `Robux`) anywhere in code, branding, or app store descriptions.

---

## 2. Target Platforms & Launch Waves
* **Wave 1 — Desktop & Web (Zero Store Gatekeepers):**
  * **Windows PC:** Direct `.exe` installers (`StudworksPlayer.exe` & `StudworksStudio.exe`) hosted on Cloudflare R2; zero Steam 30% cut.
  * **Linux & Steam Deck:** Native Vulkan builds distributed via **Flathub** and direct `.AppImage`.
  * **macOS:** Universal `.dmg` binary (Apple Silicon M1–M5+ & Intel) notarized via Apple Developer Program.
  * **Web Portal:** `studworks.com` with smart OS-detection `/download` page (redirects mobile users directly to official App Store / Google Play listings).
* **Wave 2 — Mobile App Stores:**
  * **iOS (iPhone & iPad):** Apple App Store (enforced with **Apple App Attest**).
  * **Android:** Google Play Store (enforced with **Google Play Integrity API**).
* **Wave 3 — Current-Gen Consoles Only (Post-LLC & Live Traction):**
  * **Xbox Series X/S** (via **ID@Xbox**) & **PlayStation 5** (via **PlayStation Partners**).
  * *Intentionally Excluded:* Last-gen consoles (PS4, Xbox One), Nintendo Switch / Switch 2, and VR headsets (Meta Quest / SteamVR).

---

## 3. Core Game Engine & Client Architecture (`Godot 4 + Rust`)
* **Rendering & Scene Shell:** **Godot 4** (MIT Open-Source private fork) — tiny download size (~40–70 MB), ~1-second cold boot, native Vulkan/Metal/DirectX 12, and scalable graphics presets (Levels 1–10) targeting **120+ FPS on modern PCs/Macs/Consoles** and **45–60 FPS on budget/school laptops**.
* **Native Rust Core (`gdext`):** Compiled C-ABI extension (`client_core.dll` / `.so` / `.dylib`) handling networking, client-side prediction, physics, and anti-cheat with zero garbage-collection stutters.
* **Sandboxed Creator Scripting (`mlua` + Luau):**
  * Official MIT-licensed **Luau** embedded safely in Rust with strict memory caps, execution timeouts, and blocked `os`/`io`/`debug` libraries.
  * **Compiler Stripped From Clients:** Luau text-to-bytecode compilation happens *exclusively* on backend servers and inside Studworks Studio. Client builds contain **no compiler** and use shuffled VM opcodes + bytecode encryption.
* **Classic 2016 Aesthetic & Physics:**
  * **R6 Articulated Avatar Rig:** Classic 6-part blocky proportions with crisp directional shadow maps, subtle Neon bloom, and GPU-instanced plastic/stud/brick surface shaders.
  * **Jolt / Rapier Physics:** Snappy classic 16-stud movement, crisp jump physics, and Shift-Lock support.
* **Pre-PS5 Console 10-Foot UI (`ConsoleShell.tscn`):**
  * Automatically activates on Xbox Series X/S and PS5.
  * Features the classic dark-slate/blue gradient, top horizontal bumper tabs (`LB`/`RB` or `L1`/`R1` for **HOME**, **GAMES**, **AVATAR**, **FRIENDS**, **STORE**), glowing white tile selection borders, rotatable 3D R6 avatar pedestal, dynamic controller button glyphs, and TV safe-zone margins.

---

## 4. Studworks Studio (Creator Tools & Opt-In AI)
* **Classic 2016 Workspace Layout:** Clean top ribbon bar (Select, Move, Scale, Rotate, Material, Color, Anchor, Lock, Play Solo/Server) + dockable Explorer, Properties, Toolbox, and Output panels.
* **Built-In Action & Combat Tools (For *Battlegrounds* & *Blox Fruits*-Style Games):**
  * **`HitboxService`:** Frame-accurate server-validated spatial hitboxes (eliminating client hit-detection exploits).
  * **R6 Keyframe Animation Editor & VFX Sequencer:** Smooth combo animations, camera shakes, hit-stop frames, and particle trails.
  * **Voxels / Part Destruction API:** Native fracturing and timed map regeneration for destructible arenas.
* **Strictly Opt-In Studio AI (Off by Default):**
  * First-launch prompt asks creators to choose **Classic Mode (AI Off by Default)** or **Assisted Mode (Luau Code Helper & Stud Blockout Generator)**.
  * Zero training on creator scripts/games, sends only selected snippet context, and supports local offline **Ollama / llama.cpp** endpoints.

---

## 5. Zero-Trust Anti-Cheat & Anti-Reverse-Engineering
* **100% Server-Authoritative R6 Physics:** Clients send *only* raw inputs (`Move`, `Jump`, `LookYaw`, `LookPitch`) over encrypted UDP/QUIC (`quinn` / `renet`). Dedicated Linux Rust servers simulate movement and replicate state—making **flying, noclip, and speed-hacking mathematically impossible**.
* **Anti-Silent Aim & Anti-Aimbot:**
  * Server casts all weapon rays and melee hitboxes strictly from the shooter's server-verified position and camera look vector (with 250ms lag-compensation rewind).
  * Server telemetry flags inhuman single-frame angular camera snaps and robotic zero-variance click intervals (**anti-auto-farm / anti-Cronus**).
* **Anti-Implantation & Binary Hardening:**
  * **Hardware Attestation:** **Apple App Attest** (iOS) and **Google Play Integrity API** (Android) block modified `.ipa`/`.apk` clients and PC emulators.
  * **Windows Process Lockdown:** `SetProcessMitigationPolicy` (`MicrosoftSignedOnly` / store-signed DLL policy + `ProhibitDynamicCode`) blocks external DLL injectors at the OS kernel level.
  * **Rust Release Hardening:** `strip = "symbols"`, `lto = "fat"`, `codegen-units = 1`, `panic = "abort"`, `obfstr` compile-time string encryption, anti-debugging checks (`IsDebuggerPresent` / `TracerPid` / `P_TRACED`), and runtime **BLAKE3** `.text` memory-hash challenge-response checks.

---

## 6. Website, Backend & Infrastructure Stack
* **Frontend (`Next.js` + `TypeScript` + `Tailwind CSS`):**
  * Clean-room 2016 portal: Royal Blue (`#0074BD`) fixed topbar, collapsible left navigation drawer, Cool Light Gray (`#E3E5E8`) background, sharp white cards, and Emerald Green (`#00B06F`) action buttons + Classic Light/Dark theme toggle.
  * Pages: **Home**, **Games Catalog**, **Game Details & Live Servers**, **2D R6 Avatar Customizer**, **User Profile & Badges**, **Studs Store**, **Develop & DevEx Portal**, **Parent Portal**, and **Smart `/download` Page**.
* **Backend API (`Rust` + `Axum` + `SQLx`):**
  * Password hashing with **`Argon2id`**, `HttpOnly; Secure; SameSite=Strict` cookies, parameterized SQL queries (zero SQL injection), and `tower-governor` rate limiting.
  * **Session-Locked `DataStoreService`:** Locks player save rows in PostgreSQL to the active game server UUID to prevent item duplication glitches and save wipes.
  * **Global `MessagingService` & Remote Feature Flags:** Powered by Redis Pub/Sub and live config endpoints.
* **Database, Cache & Hosting:**
  * **PostgreSQL 17:** Users, encrypted/nullable emails, COPPA parent tokens, dual-ledger wallets (`purchased_studs` vs. `creator_earned_studs`), badges, tenure levels, and DataStores.
  * **Redis / Valkey:** 60-second single-use `studworks://` launch tickets, live server player counts, and waiting queues.
  * **Cloudflare + Caddy + Linux VPS/Bare-Metal:** Cloudflare DNS/WAF/DDoS proxy hiding origin server IPs + **Cloudflare R2** CDN for `.exe` installers, R6 avatar renders, and game assets.

---

## 7. Community Features, Badges & Moderation
* **Classic Platform Badges & Loyalty Tenure:**
  * **Combat & Social Badges:** *Friend*, *Initiate* (10 KOs), *Warrior* (100 KOs), *Studmaster* (250 KOs), *Administrator*.
  * **"Server Melter" Award:** Special badge & profile trophy awarded to creators whose game updates push server concurrency to record highs.
  * **Non-Tradable Account Tenure Tiers:** *Newcomer*, *Regular* (3 mo), *Veteran* (1 yr), *Pioneer* (2 yr), *Founding Legend* (5 yr).
* **Fix-First Creator Moderation:**
  * Automated pre-upload AI scanning blocks explicit textures, copyrighted audio, and CSAM before publishing.
  * For accidental violations, moderators temporarily unlist the game and highlight the exact flagged asset so the creator can fix it and republish rather than losing their account.
* **Staff Maturity Verification (Zero ID / Face Scans):**
  * **16+ Community Helpers:** Verified via historical account birthdate + 6-month clean tenure + anonymous age-verification tokens (**Yoti / k-ID**) + written maturity scenario interview.
  * **18+ Trust & Safety Moderators:** Strictly trusted adult team members onboarded via **Stripe Connect**, never random public ID uploads.

---

## 8. Privacy, Child Safety (COPPA) & Legal Policies
* **Strict Zero-Biometric / Zero-ID Promise:** Studworks will **never** ask players or parents for face scans, selfies, or government IDs.
* **Zero Ad Trackers & Minimal Data:** No third-party ad networks, no selling user data, optional email for 13+ accounts, and RAM-only temporary IP routing.
* **Best-in-Class Parent Portal (`/parent`):**
  * Neutral birthdate gate at sign-up; under-13 accounts require parent email verification + **4-digit Parent PIN**.
  * Single-page parent controls for **Chat Mode**, **Game Maturity Rating**, **Monthly Spending Cap**, **Daily Playtime Limit**, and one-click account deletion.
