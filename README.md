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

## 3. Proprietary Studworks Engine & Client Architecture

* **Engine Ownership:** Studworks will develop its own engine, primarily in **Rust**. Studworks Engine is no longer the planned runtime, renderer, scene shell, or shipping-engine dependency. The engine architecture, runtime, scene model, asset pipeline, scripting integration, and platform abstractions are Studworks-owned designs and implementations.
* **Shared Engine Core:** Common systems include the scene graph/world model, entity and component systems, resource and asset management, animation, audio, input, physics integration, networking, UI framework, scripting bridge, profiling, and diagnostics.
* **Rendering Architecture:** All engine systems call a Studworks-owned **Renderer API**. The API separates engine-facing rendering concepts from platform-specific graphics implementations:
  * **PC:** Evaluate Rust-native **wgpu** or a C/C++ renderer such as **bgfx** as candidate backends. Treat these as replaceable implementation choices, not as the Studworks Engine itself.
  * **Xbox Series X|S:** Implement a platform backend using Microsoft's authorized Xbox development environment and graphics interfaces after approval and access to the relevant GDK.
  * **PlayStation 5:** Implement a platform backend using Sony's authorized PlayStation development environment and graphics interfaces after PlayStation Partners approval and access to the relevant SDK.
  * **Important platform boundary:** Public support for Vulkan, Direct3D, or Metal does not prove that a library supports PS5 or Xbox Series X|S. Do not claim console compatibility until it has been verified with the official SDKs and platform-holder requirements.
* **Rust Interoperability:** Prefer Rust for engine systems. Where a selected graphics backend is not Rust-native, isolate its C/C++ interface behind a narrow, audited FFI layer. Keep platform SDK code in private platform-specific modules and do not expose proprietary SDK headers or binaries in public source distributions.
* **Scene & Content Model:** Define a native Studworks scene format and asset pipeline. Importers may be added for documented, user-authorized interchange formats, but imported scripts must never execute automatically and imported content must pass validation before use.
* **Creator Scripting:** Embed the open-source **Luau** runtime through a carefully maintained Rust integration. Define Studworks-owned scripting APIs and capability boundaries. Keep compilation and publishing responsibilities explicit; bytecode encryption or opcode variation may raise reverse-engineering costs but must never be treated as a security boundary.
* **Physics:** Evaluate Jolt and Rapier against the engine's deterministic, networking, platform, and licensing requirements. Use client prediction for responsiveness and server reconciliation for authoritative outcomes; do not assume that every client-side simulation result is trustworthy.
* **Character Systems:** Support an original six-part **Studworks Classic** rig and a more articulated **Studworks Advanced** rig. Keep rig definitions, joint layouts, animation retargeting, hitboxes, and creator-facing APIs documented as Studworks formats rather than copying proprietary assets or source code.
* **Console UI:** Build a shared Rust UI framework with controller-first focus navigation, TV-safe layouts, dynamic button glyphs, accessibility options, and platform-specific integration adapters. Do not depend on Studworks Engine scenes or Studworks Engine-specific UI files.
* **Performance Targets:** Treat 60 FPS as a baseline target and 120 FPS as an optional high-refresh target where the console, display, game workload, and platform certification allow it. Offer Low, Medium, High, Ultra, and Max quality presets, plus supported per-setting controls. Resolution and frame rate are measured outcomes—not guarantees. Use profiling, frame-time budgets, dynamic resolution where permitted, and platform-specific quality profiles.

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

## 5. Defense-in-Depth Anti-Cheat & Client Security Plan

> **Security policy:** Studworks will not claim to be cheat-proof or promise that cheating is mathematically impossible. The objective is to prevent client authority over valuable game outcomes, reduce information leaks, detect abuse proportionately, protect player privacy, and provide meaningful appeals.

### Layer 1 — Server-Authoritative Gameplay

* The server is authoritative for health, damage, hit validation, inventory, currency, purchases, progression, cooldowns, rewards, and persistent player data.
* Clients send bounded player inputs and action requests—not final positions, damage values, rewards, or wallet changes.
* Use client-side prediction for responsive movement, followed by server validation and reconciliation. Validate movement against the current game mode, physics state, latency allowance, and legitimate abilities; unusual states should be investigated rather than automatically treated as proof of cheating.
* Validate every remote action for schema, ownership, state, rate, permissions, and replay resistance. Apply per-account, per-session, and per-action rate limits.
* Choose and document a single transport strategy per use case. Do not describe `quinn`/QUIC and `renet` as interchangeable: QUIC provides encrypted transport semantics, while a custom UDP-based protocol requires its own carefully reviewed authentication, encryption, replay protection, congestion handling, and reliability design.

### Layer 2 — Information Minimization & Anti-ESP

* Replicate only information a client needs for its current game state. Use spatial partitioning, relevance rules, and visibility/occlusion policy to avoid sending hidden opponent state unnecessarily.
* Account for legitimate game mechanics such as radar, spectators, audio cues, team vision, and abilities. Treat these as explicit, server-authorized disclosure rules.
* Audit secondary channels—including replicated objects, metadata, effects, event payloads, and cached state—for accidental disclosure.
* Interest management reduces information available to unauthorized clients; it cannot prevent inspection of information that must be rendered locally.

### Layer 3 — Abuse Detection & Risk Review

* Combine server-side rule violations, repeated impossible state transitions, action-rate anomalies, match context, and longer-term behavioral signals. Use multiple observations and compare against device type, input method, latency, accessibility settings, and game-specific mechanics.
* A statistical anomaly is a signal for review, not automatic proof. Avoid permanent bans based solely on aim smoothness, click timing, a single match, or a single automated score.
* Separate gameplay telemetry from identity and payment data. Restrict access by role, document retention periods, protect logs, and provide an appeal path.
* Use delayed enforcement only where it materially improves detection and does not expose legitimate players to prolonged harm. Publish clear enforcement categories and review procedures.

### Layer 4 — Client Integrity & Platform Security

* Sign release builds, protect signing keys, maintain reproducible build records where practical, verify update integrity, and use secure distribution channels.
* Use platform-supported integrity signals where available (for example, Apple App Attest on supported Apple platforms and Google Play Integrity on supported Android distribution). Treat these as risk signals, not guarantees that every modified client or emulator is blocked.
* Desktop and console integrity capabilities differ. Do not assume mobile attestation, Windows process-mitigation policies, or anti-debugging checks transfer to consoles or provide kernel-level protection.
* Minimize invasive client inspection. Studworks anti-cheat must not scan personal files, browser history, unrelated processes, or collect unrelated device data. Do not rely on obfuscation, anti-debugging, memory hashes, or client secrecy to protect server-owned game rules.
* Keep platform-specific protections optional and compatible with accessibility tools, overlays, capture/streaming software, and legitimate system features. Document any restrictions and test them before release.

### Layer 5 — Enforcement, Appeals & Operational Response

* Use a proportionate ladder: server correction or action rejection for invalid state; temporary match removal or account restrictions for corroborated abuse; escalating suspensions for repeated confirmed violations; permanent termination for severe or repeated misconduct under published rules.
* Do not issue hardware bans automatically. Device-level restrictions create shared-device and resale risks and require a narrow policy, evidence review, expiration/reversal controls, and an appeal process.
* Provide players with a clear notice category, duration, and appeal route without revealing sensitive detection methods that would undermine security.
* Maintain incident response procedures for compromised accounts, leaked credentials, payment abuse, vulnerable clients, and server-side exploits. Rotate secrets, revoke compromised sessions, preserve only necessary evidence, and communicate material incidents appropriately.

### Security Engineering Rules

* Threat-model each major system before launch: client, server, Studio plugins/assets, account sessions, creator uploads, economy, moderation tools, build pipeline, and staff access.
* Use least privilege, short-lived scoped credentials, secrets management, dependency/license review, code review, automated tests, fuzzing of parsers and network message handling, and independent security assessments before public scale.
* Server authority, information minimization, secure operations, and fair enforcement are the core controls. Client hardening is supplementary—not the foundation of anti-cheat.

## 6. Website, Backend & Infrastructure Stack
* **Frontend (`Next.js` + `TypeScript` + `Tailwind CSS`):**
  * Clean-room 2016 portal: Royal Blue (`#0074BD`) fixed topbar, collapsible left navigation drawer, Cool Light Gray (`#E3E5E8`) background, sharp white cards, and Emerald Green (`#00B06F`) action buttons + Classic Light/Dark theme toggle.
  * Pages: **Home**, **Games Catalog**, **Game Details & Live Servers**, **2D R6 Avatar Customizer**, **User Profile & Badges**, **Studs Store**, **Develop & DevEx Portal**, **Parent Portal**, and **Smart `/download` Page**.
* **Backend API (`Rust` + `Axum` + `SQLx`):**
  * Password hashing with **`Argon2id`**, `HttpOnly; Secure; SameSite=Strict` cookies, parameterized SQL queries (zero SQL injection), and `tower-governor` rate limiting.
  * **Session-Locked `DataStoreService`:** Locks player save rows in PostgreSQL to the active game server UUID to prevent item duplication glitches and save wipes.
  * **Global `MessagingService` & Remote Feature Flags:** Powered by Redis Pub/Sub and live config endpoints.
* **Secondary Platform Services (ASP.NET Core):**
  * **ASP.NET Core** runs alongside the existing Rust/Axum backend as a separate service; it does not replace Axum or duplicate the core platform API.
  * **Service Ownership:** ASP.NET Core is intended for designated secondary services such as staff administration, moderation review, internal support tools, operational dashboards, and selected creator-management workflows.
  * **Core Authority Remains in Axum:** Axum remains the authoritative owner of accounts and sessions, core player-facing APIs, game-session coordination, launch tickets, player DataStore operations, platform messaging, wallet mutations, and payment transaction processing.
  * **Identity & Authorization:** ASP.NET Core uses the platform's established identity authority and shared role/permission definitions. It must not introduce a separate user identity system or independently authoritative staff-role records.
  * **Service-to-Service Communication:** Calls between ASP.NET Core and Axum use authenticated internal APIs with narrowly scoped permissions. ASP.NET Core requests core operations through Axum rather than bypassing its business rules.
  * **Database Ownership & Consistency:** Both services may use PostgreSQL where appropriate, but each business capability has one authoritative owner. Avoid competing writes to the same business records; use explicit APIs or documented contracts for cross-service operations.
  * **Wallet & Payments Boundary:** Axum remains the sole authority for Studs wallet credits/debits, purchase fulfillment, Paddle webhook verification, transaction deduplication, and receipt-processing decisions. ASP.NET Core must never independently credit or debit the wallet.
  * **Deployment & Operations:** ASP.NET Core is deployed and monitored as an independent service with its own configuration, health checks, logging, and release pipeline. Add it incrementally when a concrete secondary-service requirement exists; do not split the backend into services solely for technology variety.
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
* **Data-Minimizing Verification Goal:** Prefer privacy-preserving age and parent-verification methods, but do not promise that no ID-based verification will ever be required in every jurisdiction or by every platform. Any verification design requires legal review and clear data-retention limits.
* **Zero Ad Trackers & Minimal Data:** No third-party ad networks, no selling user data, optional email for 13+ accounts, and RAM-only temporary IP routing.
* **Best-in-Class Parent Portal (`/parent`):**
  * Neutral birthdate gate at sign-up; under-13 accounts require a legally appropriate parental-consent process before collecting or processing covered personal information; an email check or PIN alone must not be assumed to satisfy legal requirements.
  * Single-page parent controls for **Chat Mode**, **Game Maturity Rating**, **Monthly Spending Cap**, **Daily Playtime Limit**, and one-click account deletion.
9
## 5. Five-Layer Privacy-First Anti-Cheat & Security Architecture

> **Core Security Policy:** Studworks never claims to be "100% cheat-proof." Instead, our goal is to make cheating technically difficult, neutralize unfair advantages at the server level, protect legitimate players with fair appeals, and **never use anti-cheat as an excuse to spy on players' personal files or compromise privacy**.

### Layer 1 — Server Authority (Movement, Physics & Hit Validation)
* **100% Server-Authoritative R6 Physics:** Clients send only raw inputs (`Move`, `Jump`, `LookYaw`, `LookPitch`) over encrypted UDP/QUIC (`quinn` / `renet`). Dedicated Linux Rust servers calculate movement and physics—rejecting or correcting movement that fails server-side validation.
* **Server-Side Raycasts & Hitboxes:** Weapon raycasts and melee `HitboxService` checks run strictly from the shooter's server-verified position and camera angle (with 250ms lag compensation), neutralizing Silent Aim.

### Layer 2 — Information Protection (Server-Side Interest Management / Anti-ESP)
* **Principle of Minimum Disclosure:** The server never sends positional data a player does not legitimately need.
* **Spatial Grid + Line-of-Sight Culling:** Maps are partitioned into a fast 3D spatial grid in Rust. Hidden or distant opponents behind solid walls are withheld from network replication (with smart corner-peek buffers so legitimate players never see opponents pop in late).
* **Gameplay-Aware Exceptions & Leak Prevention:** Explicitly accounts for legitimate game mechanics (radar abilities, footsteps/audio cues, spectator cameras) while stripping hidden player coordinates from secondary replicated objects, particle emitters, and metadata. *(Note: Reduces cross-wall ESP dramatically, though visible on-screen entities remain readable by the local renderer.)*

### Layer 3 — Calibrated Behavioral Detection (Decoupled From Instant Bans)
* **Multi-Session Statistical Scoring:** Evaluates aiming smoothness, snap consistency, and click-interval entropy over **hundreds of observations across multiple matches**—never banning off a single lucky shot.
* **Context-Normalized Calibration:** Separate statistical baselines account for **input device** (mouse/keyboard vs. controller aim assist vs. mobile touch), **sensitivity settings**, **network latency/jitter**, and high-skill player patterns.
* **Detection ≠ Automatic Ban:** High suspicion scores trigger **increased server telemetry monitoring and human/Mythos-assisted review** rather than instant permanent bans.

### Layer 4 — Client Integrity & Binary Hardening
* **Compiler-Free Client Luau VM:** Luau text-to-bytecode compilation exists *only* on backend servers and inside Studworks Studio. Client builds strip the compiler completely and use encrypted bytecode with per-update shuffled opcodes.
* **Platform Hardware Attestation:** **Apple App Attest** (iOS) and **Google Play Integrity API** (Android) block modified `.ipa`/`.apk` clients and unverified emulators.
* **OS & Binary Hardening:** Windows `SetProcessMitigationPolicy` (`MicrosoftSignedOnly` + `ProhibitDynamicCode`), Rust release hardening (`strip = "symbols"`, `lto = "fat"`, `panic = "abort"`, `obfstr` compile-time string encryption), anti-debugging checks, and signed update verification. These measures increase tampering cost but do not replace server-side security.

### Layer 5 — Graduated Enforcement, Appeals & Telemetry Privacy
* **Proportionate Enforcement Ladder:**
  * *Lag / Physics Desyncs:* Silent server rubberbanding (zero punishment).
  * *1st Confirmed Behavioral Offense:* Instant server kick + temporary account suspension (e.g., 3 days) with clear explanation.
  * *Repeat Offenses:* Escalating suspensions (14 days → Permanent account termination) + delayed ban waves (12–48h) for memory/injector detections.
  * *Hardware / Device Bans:* Reserved **strictly for confirmed ban evasion** or commercial cheat distribution—never automatic on first offenses, and always reversible to protect shared family PCs or resold devices.
* **Transparent Ban Appeals:** Every suspended or banned account gets a clear, accessible appeal review process on `studworks.com`.
* **Strict Anti-Cheat Telemetry Privacy:** User-space checks inspect *only* the Studworks game process—never personal files, browser history, or background apps. Security logs collect minimal gameplay telemetry, enforce strict retention deletion windows, restrict internal access, and are documented transparently in the Privacy Policy.
---

## 9. Blueprint Addendum — Latest Refinements & System Specs

### A. Clean-Room 6-Part Blocky Avatar (`R6 Classic`)
* **Mesh Proportions (100% Original Clean-Room Geometry):**
  * **Torso:** `2.0 × 2.0 × 1.0` studs with subtle micro-beveled edges and stud-socket details.
  * **Head:** `1.2 × 1.2 × 1.2` studs clean beveled block/cylinder sculpted fresh in Blender (zero copied vertex meshes).
  * **Left & Right Arms:** `1.0 × 2.0 × 1.0` studs each, pivoting cleanly at the top shoulder socket.
  * **Left & Right Legs:** `1.0 × 2.0 × 1.0` studs each, matching classic snappy walk/jump animation cycles.
* **Customization & Hitboxes:**
  * Independent 6-part body color picker (classic 64-color swatch grid), original **Studworks UV Shirt & Pants PNG Templates**, and 100% original vector faces and low-poly accessories.
  * Each character stays under **300–600 triangles** as a design budget to be validated through profiling and representative 100-player load tests and aligns 1-to-1 with Rust `HitboxService` bounding boxes.

### B. Configurable Server Player Limits (`15` to `100` Players)
* **Creator Setting (`/develop` & Studio):** Creators set `games.max_players` anywhere from **`15` to `100` players per server**, choosing between **Fill Servers First** (packs rooms to ~90% for lively action) or **Low-Ping / Friends Priority**.
* **100-Player Performance Goal:** Evaluate GPU instancing with adaptive network replication (60Hz updates for nearby visible players, 15Hz for distant visible players, and zero updates for players hidden behind walls).

### C. In-Game Top-Left HUD & `"S"` System Menu (the shared in-engine HUD framework)
* **Top-Left Dock (`CanvasLayer` 100):**
  1. **Capital `"S"` Button (`ESC` / `Options`):** Opens the 3-tab system modal:
     * **Players:** Server roster with R6 headshots and live device icons (**Windows**, **Linux/Steam Deck**, **Apple iOS/macOS**, **Android**, **PS5**, **Xbox Series X/S**—automatically showing a generic `"Console"` icon for rival consoles on PS5/Xbox to satisfy platform certification).
     * **Settings:** Real-time **Graphics Quality Presets (Low, Medium, High, Ultra, Max)**, **FPS Cap Selector (platform-supported 30, 60, 120, and other appropriate limits)****, Shift-Lock toggle, mouse/touch sensitivity, and audio sliders.
     * **Controls:** Auto-detected control diagram matching PC keyboard/mouse, mobile touch, Xbox, or PS5.
     * **Bottom Bar:** Quick **Leave Game (`L`)**, **Reset Character (`R`)**, and **Resume (`ESC`)** buttons.
  2. **Chat Bubble (`/`):** Toggles the translucent top-left chat box. Server-side filter masks cuss words with `####` with **zero punishment for standard filtered swearing**; graduated chat-only mutes apply only to filter bypassing, slurs, harassment, or doxxing.
  3. **Three-Line Menu (`≡`):** Quick dropdown for **Leaderboard (`Tab`)**, **Backpack (`~`)**, **Emotes**, and **Quick Profile**.
* **Device Adaptation:** Scales from `36×36px` on Desktop to `44×44px` with Dynamic Island/notch safe margins on iOS/Android, and switches to 10-foot TV bumper navigation (`LB/RB` or `L1/R1`) + D-Pad Quick-Chat Wheel on PS5 and Xbox Series X/S.

### D. Upgraded 5-Layer Privacy-First Anti-Cheat (Replacing Section 5)
> **Core Security Policy:** Studworks never claims to be "100% cheat-proof." Our goal is to make cheating technically difficult, neutralize unfair advantages on the server, protect legitimate players with fair appeals, and never inspect personal files or compromise privacy.
* **Layer 1 — Server Authority:** 100% server-authoritative R6 movement/physics over encrypted UDP/QUIC (`quinn`/`renet`), server-side weapon raycasts, and 250ms lag-compensated melee `HitboxService` (helps detect or reject invalid movement and hit claims).
* **Layer 2 — Information Protection (Server-Side Interest Management / Anti-ESP):** 3D spatial grid + line-of-sight occlusion culling withholds hidden/distant player coordinates from network replication (accounting for radar, footsteps, and spectator exceptions while preventing metadata leaks).
* **Layer 3 — Calibrated Behavioral Detection:** Multi-session statistical suspicion scoring calibrated by input device, sensitivity, latency, and skill level—decoupled from instant bans so suspicious scores trigger deeper monitoring rather than false bans.
* **Layer 4 — Client Integrity:** Compiler-free client Luau VM with shuffled opcodes, **Apple App Attest** (iOS 16.0+ minimum), **Google Play Integrity API**, Windows `SetProcessMitigationPolicy`, Rust symbol stripping/LTO/`obfstr` string encryption, anti-debugging, and runtime **BLAKE3** `.text` memory-hash checks.
* **Layer 5 — Graduated Enforcement & Telemetry Privacy:** Lag desyncs rubberband silently; confirmed behavioral cheats follow a **3-Day → 14-Day → Permanent** suspension ladder; memory/injector detections trigger delayed ban waves (12–48h); **hardware bans are reversible and reserved strictly for confirmed ban evasion**; user-space checks inspect only the Studworks process with strict log retention limits and transparent appeals.

### E. Spatial Voice Chat + Real-Time RAM-Only Safety Detector
* **3D Proximity Opus Audio:** Opt-in 13+ (or Parent-PIN unlocked) spatial voice routed through a dedicated Rust Voice SFU (`60-stud` proximity radius, `24 kbps` Opus codec, floating mic icon above R6 heads, one-click local mute).
* **Real-Time RAM-Only Detector (Zero Audio Stored):** Activates immediately when a player unmutes, scanning a **2.5-second rolling audio buffer strictly in RAM** (deleted immediately, never saved to disk).
  * **1st Offense:** Instantly cuts mic transmission mid-sentence and displays a live warning banner.
  * **2nd Offense:** Automatic **10-minute voice timeout** enforced via Redis (`EX 600`), escalating only for repeated abuse.

### F. 4-Layer Anti-Bypass 13+ Verification (Zero IDs / Zero Face Scans)
1. Neutral birthdate gate + device-level `iOS Keychain` / `Android EncryptedSharedPreferences` retry lockout.
2. Automatic OS-level family/child signals (**iOS Screen Time**, **Android Google Family Link**, **Xbox/PS5 Parental Controls**).
3. 14–30 day new-account probation before unlocking Voice Chat (or anonymous age tokens via **Yoti / k-ID**).
4. In-RAM self-disclosure & youth-safety guardrails.

### G. Bottom-Right Official Announcements Widget (`studworks.com`)
* **Frontend UI:** Collapsible dock pinned at `bottom: 0; right: 20px` in Royal Blue (`#0074BD`) with an unread dot badge; expands to show the latest 3–5 official posts (`[UPDATE]`, `[EVENT]`, `[MAINTENANCE]`, `[COMMUNITY]`) with **Founder / Administrator** badges and a link to `/announcements`.
* **Backend RBAC:** Stored in PostgreSQL `official_announcements` (cached in Redis) and protected by `RequireAdminOrStaffRole` middleware in Rust `Axum` so **only the Founder and authorized Staff** can publish posts, pushed live via Server-Sent Events (SSE).

### H. Recommended Development PC Specs (When Ready to Buy)
* **Sweet-Spot Creator Rig (~\$1,000–\$1,300):**
  * **CPU:** AMD Ryzen 7 7700X / 9700X (8-Core) or Intel Core Ultra 7 265K (fast multi-threaded Rust `cargo` compiles)
  * **RAM:** 32 GB DDR5 (`2×16 GB`)
  * **GPU:** NVIDIA RTX 4060 Ti / RTX 5060 or AMD RX 7700 XT / 9060 XT
  * **Storage:** 1 TB or 2 TB PCIe Gen4 NVMe SSD
  * **OS:** Dual-Boot **Windows 11 + Linux** (or Windows 11 + WSL2 Ubuntu) to test both `.exe` and Flathub builds natively.
### 10. Studs Purchase & Multi-Platform Checkout Flow
* **Cross-Platform Wallet Design (Policy-Dependent):** Design a central entitlement ledger where cross-platform balance sharing is enabled only where permitted by the relevant platform-holder rules, payment terms, consumer law, and regional requirements. Keep purchase provenance and platform restrictions explicit; do not assume every purchased currency balance can be shared across every storefront.
* **Website Checkout (`://studworks.com` via Paddle):**
  * **Supported Payment Methods:** Credit/Debit Cards, Apple Pay, Google Pay, PayPal, and regional payment methods via **Paddle** (Merchant of Record — handles all global VAT and U.S. sales tax automatically).
  * **Parent Spending Controls:** Apply age-appropriate purchase restrictions and parental authorization where required. A PIN is an additional control, not a substitute for legally valid parental consent or platform billing requirements.
  * **Verified Payment Events:** The selected payment provider sends a signed webhook to `POST /api/webhooks/paddle`, verified and deduplicated via `processed_transactions` in PostgreSQL before crediting Studs in real time.
* **Recommended Launch Studs Pricing Tiers (With +20% Web Bonus):**
  * **\$4.99 Tier:** `400 Studs` (Mobile/Console) | **`480 Studs`** on Web *(400 + 80 Bonus)*
  * **\$9.99 Tier:** `800 Studs` (Mobile/Console) | **`960 Studs`** on Web *(800 + 160 Bonus)*
  * **\$19.99 Tier:** `1,700 Studs` (Mobile/Console) | **`2,040 Studs`** on Web *(1,700 + 340 Bonus)*
  * **\$49.99 Tier:** `4,500 Studs` (Mobile/Console) | **`5,400 Studs`** on Web *(4,500 + 900 Bonus)*
  * **\$99.99 Tier:** `10,000 Studs` (Mobile/Console) | **`12,000 Studs`** on Web *(10,000 + 2,000 Bonus)*
* **Mobile & Console Storefront Compliance:**
  * **iOS (`StoreKit 2`), Android (`Google Play Billing`), Xbox Store, and PlayStation Store** use native platform IAP dialogs and server-side receipt verification.
  * Mobile and console clients display standard Studs packs only (never referencing the +20% web bonus or external website checkout links inside native apps) to support platform-specific billing and entitlement rules, subject to each store's current policies and legal review.
* **Digital Gift Codes (Post-Launch Expansion):** Once established, sell digital **Studworks Gift Codes** directly on `studworks.com` via Paddle (emailing a single-use redeemable code stored hashed in PostgreSQL) without needing physical retail card manufacturing.
