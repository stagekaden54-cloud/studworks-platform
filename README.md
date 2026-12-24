# studworks-platform
# STUDWORKS — Master Platform & Engine Blueprint (`STUDWORKS_BLUEPRINT.md`)

> **Core Mission:** Build an independently developed, privacy-conscious multiplayer 3D sandbox platform and creation engine inspired by the colorful, block-based game aesthetic of the mid-2010s. Studworks is designed as a free-to-play platform with optional purchases, original technology and assets, broad device support, creator tools, and server-authoritative security.

---

## 1. Brand Identity & Ecosystem Naming
* **Platform & Player Client:** **Studworks** (`studworks.com` / `playstudworks.com`)
* **Creation Engine:** **Studworks Studio**
* **Virtual Currency:** **Studs** (optional purchases; platform is 100% free forever)
* **Custom Desktop URI Schemes:**
  * Player Client: `studworks://launch?ticket=<ONE_TIME_REDIS_TOKEN>`
  * Studio Editor: ``studworks-studio://open?placeId=<PLACE_ID>``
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
  * *Intentionally Excluded from the initial platform scope:* Last-gen consoles (PS4, Xbox One) and Nintendo Switch / Switch 2. VR is not an initial launch commitment; a future VR client may be evaluated separately after performance, comfort, accessibility, and platform requirements are validated.

---

## 3. Proprietary Studworks Engine & Client Architecture

* **Engine Ownership:** Studworks will develop and own its own engine, primarily in **Rust**. The Studworks Engine is the planned runtime, renderer, scene/world system, asset pipeline, scripting integration, and platform abstraction layer. External libraries may be evaluated as replaceable components; they do not replace the Studworks Engine or define the platform's identity.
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
* **Performance Targets:** Treat 60 FPS as a general desktop/console target and higher refresh rates, including 120 FPS, as optional targets where the device, display, workload, and platform rules allow them. Offer Low, Medium, High, Ultra, and Max quality presets, plus supported per-setting controls. Resolution and frame rate are measured outcomes—not guarantees. Use profiling, frame-time budgets, dynamic resolution where permitted, and platform-specific quality profiles.

## 4. Studworks Studio (Creator Tools & Opt-In AI)
* **Classic 2016 Workspace Layout:** Clean top ribbon bar (Select, Move, Scale, Rotate, Material, Color, Anchor, Lock, Play Solo/Server) + dockable Explorer, Properties, Toolbox, and Output panels.
* **Built-In Action-Game Tools:**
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
  * Automated safety and rights-management tools may flag potentially disallowed textures, audio, or other uploads for review. Automated matches are signals for trained review, not final legal findings or the sole basis for severe enforcement.
  * Where appropriate, moderators may temporarily restrict or unlist specific content while reviewing a report, identify the affected asset to the creator when safe and appropriate, and provide a correction or appeal path. Serious safety incidents require a separate protective response.
* **Staff Maturity Verification (Zero ID / Face Scans):**
  * **16+ Limited Community Helpers:** Any youth participation must be lawful, voluntary, appropriately supervised, narrowly permissioned, and reviewed by qualified adults. Helpers under 18 must not independently handle sensitive child-safety reports, payment disputes, legal notices, or private user data.
  * **18+ Moderation and Trust & Safety Roles:** Adults supervise users and handle sensitive reports, escalations, and enforcement. Staff screening and age-assurance methods must be proportionate, privacy-conscious, and reviewed for legal compliance; payment onboarding is not an age-verification substitute.

---

## 8. Privacy, Child Safety (COPPA) & Legal Policies
* **Data-Minimizing Verification Goal:** Prefer privacy-preserving age and parent-verification methods, but do not promise that no ID-based verification will ever be required in every jurisdiction or by every platform. Any verification design requires legal review and clear data-retention limits.
* **Zero Ad Trackers & Minimal Data (Policy Goal):** No third-party behavioral-advertising trackers and no sale of personal data. Collect only data needed to operate, secure, and support the service; define retention periods and access controls. Email requirements and age-based account features must follow applicable law and platform rules. Network routing necessarily processes connection metadata, so do not describe IP handling as RAM-only.
* **Best-in-Class Parent Portal (`/parent`):**
  * Neutral birthdate gate at sign-up; under-13 accounts require a legally appropriate parental-consent process before collecting or processing covered personal information; an email check or PIN alone must not be assumed to satisfy legal requirements.
  * Single-page parent controls for **Chat Mode**, **Game Maturity Rating**, **Monthly Spending Cap**, **Daily Playtime Limit**, and one-click account deletion.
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
     * **Settings:** Real-time **Graphics Quality Presets (Low, Medium, High, Ultra, Max)**, **FPS Cap Selector (platform-supported 30, 60, 120, and other appropriate limits)**, Shift-Lock toggle, mouse/touch sensitivity, and audio sliders.
     * **Controls:** Auto-detected control diagram matching PC keyboard/mouse, mobile touch, Xbox, or PS5.
     * **Bottom Bar:** Quick **Leave Game (`L`)**, **Reset Character (`R`)**, and **Resume (`ESC`)** buttons.
  2. **Chat Bubble (`/`):** Toggles the translucent top-left chat box. Server-side filter masks cuss words with `####` with **zero punishment for standard filtered swearing**; graduated chat-only mutes apply only to filter bypassing, slurs, harassment, or doxxing.
  3. **Three-Line Menu (`≡`):** Quick dropdown for **Leaderboard (`Tab`)**, **Backpack (`~`)**, **Emotes**, and **Quick Profile**.
* **Device Adaptation:** Scales from `36×36px` on Desktop to `44×44px` with Dynamic Island/notch safe margins on iOS/Android, and switches to 10-foot TV bumper navigation (`LB/RB` or `L1/R1`) + D-Pad Quick-Chat Wheel on PS5 and Xbox Series X/S.

### D. Anti-Cheat Implementation Roadmap
* Implement the five-layer design in Section 5 incrementally: server authority first, then replication minimization, calibrated detection, client integrity, and enforcement/appeals.
* Gate each stage on threat-model review, measurable abuse-resistance tests, privacy review, and false-positive evaluation. Do not deploy automated permanent bans as an initial milestone.
> **Core Security Policy:** Studworks never claims to be "100% cheat-proof." Our goal is to make cheating technically difficult, neutralize unfair advantages on the server, protect legitimate players with fair appeals, and never inspect personal files or compromise privacy.
* **Layer 1 — Server Authority:** 100% server-authoritative R6 movement/physics over encrypted UDP/QUIC (`quinn`/`renet`), server-side weapon raycasts, and 250ms lag-compensated melee `HitboxService` (helps detect or reject invalid movement and hit claims).
* **Layer 2 — Information Protection (Server-Side Interest Management / Anti-ESP):** 3D spatial grid + line-of-sight occlusion culling withholds hidden/distant player coordinates from network replication (accounting for radar, footsteps, and spectator exceptions while preventing metadata leaks).
* **Layer 3 — Calibrated Behavioral Detection:** Multi-session statistical suspicion scoring calibrated by input device, sensitivity, latency, and skill level—decoupled from instant bans so suspicious scores trigger deeper monitoring rather than false bans.
* **Layer 4 — Client Integrity:** Use signed releases, secure update verification, and platform-supported integrity signals where available. Any desktop user-space integrity check must be narrowly scoped to Studworks itself, documented, proportionate, and compatible with accessibility and legitimate system tools. Do not treat obfuscation or client checks as a security boundary.
* **Layer 5 — Graduated Enforcement & Telemetry Privacy:** Use proportionate, evidence-based enforcement with clear notice categories, defined review procedures, limited telemetry retention, and an appeal path. Do not pre-commit to fixed suspension durations or hardware bans before threat modeling, false-positive testing, legal review, and operational safeguards are complete.

### E. Spatial Voice Chat + Real-Time RAM-Only Safety Detector
* **3D Proximity Opus Audio:** Opt-in 13+ (or Parent-PIN unlocked) spatial voice routed through a dedicated Rust Voice SFU (`60-stud` proximity radius, `24 kbps` Opus codec, floating mic icon above R6 heads, one-click local mute).
* **Real-Time RAM-Only Detector (Zero Audio Stored):** Activates immediately when a player unmutes, scanning a **2.5-second rolling audio buffer strictly in RAM** (deleted immediately, never saved to disk).
  * **1st Offense:** Instantly cuts mic transmission mid-sentence and displays a live warning banner.
  * **2nd Offense:** Automatic **10-minute voice timeout** enforced via Redis (`EX 600`), escalating only for repeated abuse.

### F. Age Assurance & Parent-Control Design (Requires Legal Review)
1. Use a neutral age-screening flow as one signal, not as proof of age.
2. Evaluate platform family controls and privacy-preserving verification options where available.
3. Apply age-appropriate defaults, parental controls, and feature restrictions based on applicable law and platform rules.
4. Obtain specialist legal review of parental consent, age assurance, voice/chat eligibility, data minimization, and retention before launch. A probation period or self-disclosure is not a substitute for required consent.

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
## 10. Studs Purchase & Multi-Platform Checkout Flow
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


## 11. Classic Visual Identity & Rendering Direction

* **Art Direction:** Studworks' default visual identity is a colorful, approachable, block-based style inspired by the broad look and feel of mid-2010s sandbox games. It is not intended to become photorealistic.
* **World Appearance:** Prefer simple geometric architecture, readable silhouettes, bright colors, blue skies, green terrain, clean surfaces, and restrained visual effects.
* **Materials & Lighting:** Provide simple plastic-like and matte materials, straightforward sunlight, soft shadows, readable ambient shading, and lightweight water and particle effects. Keep the visual language consistent across quality presets.
* **Character Style:** The original six-part Studworks Classic rig is the default nostalgic character style. The more articulated Studworks Advanced rig is an optional character system, not a replacement for the Classic identity.
* **Quality Presets:** Low, Medium, High, Ultra, Max, and Custom may adjust resolution, shadow quality, view distance, effects, texture detail, and other supported rendering costs. Higher settings improve rendering fidelity and smoothness without changing the fundamental art direction into realism.
* **Performance:** Profile on representative hardware. Prefer stable frame times and readable gameplay over expensive effects. Frame-rate options are device- and platform-dependent and are never guaranteed by a display's refresh-rate capability alone.
* **Originality:** All shipped meshes, textures, UI assets, audio, character designs, and branding must be original or properly licensed. Nostalgia is a visual direction, not permission to copy another platform's proprietary assets.

## 12. Games Catalog, Discovery & Experience Details

* **Game Selection:** Selecting a catalog entry opens an experience-details page before launch.
* **Experience Information:** Show the game title, creator identity, description, creator-provided game icon, optional creator-provided banner, player count or server availability where reliable, content rating, relevant tags, and last-updated information.
* **Optional Artwork:** A creator may omit a banner. In that case, use a consistent Studworks fallback background or generated layout treatment; do not leave a broken or empty image region. Validate image dimensions, file type, size, and content before publication.
* **Primary Actions:** Provide a clear Play action, creator/profile navigation, and a share action where supported.
* **Game-Card Context Menu:** A three-line menu beside a game entry opens actions such as Report Game, Game Information, Share Game, and—only for authorized users—Edit in Studio. This catalog menu is separate from the in-game system menu described elsewhere in this blueprint.
* **Accessible UI:** Support keyboard, mouse, touch, controller focus navigation, screen-safe layouts, readable text, and platform-appropriate confirmation dialogs.

## 13. Catalog Uploads & Asset Validation

* **Primary 3D Interchange Format:** GLB (.glb) is the preferred creator upload format for static models and supported material, texture, rig, and animation data.
* **Additional Interchange Formats:** OBJ (.obj) for basic static geometry, with any required material sidecar files; FBX (.fbx) for supported model, rig, and animation workflows. Importers must be versioned and tested.
* **Image & Texture Formats:** PNG, JPEG/JPG, and WebP may be accepted for clothing templates, thumbnails, and supported textures. TGA may be considered later. KTX2 is primarily an optimized runtime texture format produced by the asset pipeline, not necessarily a creator-facing upload requirement. STL is optional and limited to basic geometry if ever supported.
* **Catalog Categories:** Hats, face accessories, shoulder accessories, back accessories, other approved avatar accessories, classic shirt and pants templates, and other categories added through documented review.
* **Clothing Templates:** Publish original Studworks UV templates and document their dimensions, UV layout, transparency rules, and preview process. Do not require creators to reverse-engineer another platform's templates.
* **Validation:** Enforce configurable file-size, geometry, material, texture-dimension, animation, and complexity budgets. Reject malformed files and unsupported features safely. Parse uploads in isolated workers with resource limits.
* **Safety & Rights:** Scan and review uploads for policy violations and potential rights conflicts. Automated matches are review signals, not conclusive ownership determinations. Require creators to confirm they have the rights and permissions needed to upload and distribute their content.
* **Conversion:** Convert approved source files into versioned, optimized Studworks runtime assets and platform-specific variants. Keep source files separate from runtime packages where appropriate.
* **No Automatic Script Execution:** Imported assets and project files must never execute embedded scripts during upload, preview, conversion, or moderation.

## 14. Edit in Studio & Project Permissions

* **Visibility:** Show Edit in Studio only when the signed-in account is the experience owner or has an explicitly granted editing permission. Authorized administrators may use a separately audited support workflow only when their role and purpose permit it.
* **Server-Side Authorization:** The client interface is not an access-control boundary. Before issuing project access or a launch ticket, the platform backend must verify the user's identity, project membership, role, permission scope, and current authorization.
* **Installed Studio:** If Studworks Studio is installed, the player client may invoke the registered studworks-studio://open?placeId=<PLACE_ID> URI scheme with a short-lived, single-use authorization ticket. Do not place long-lived credentials or reusable secrets in the URI.
* **Studio Handoff:** Studio validates the ticket with the platform, retrieves only the project the user is authorized to edit, and opens the latest saved version. Expired, replayed, revoked, or incorrectly scoped tickets must be rejected.
* **Studio Not Installed:** Show an official installation prompt and supported download instructions. After installation, the user can return to the experience and choose Edit in Studio again.
* **Editing Scope:** Authorized creators can edit supported world content, scripts, mechanics, assets, and settings. Collaborators receive only the permissions granted by the owner.
* **Version History:** Save immutable project revisions or snapshots with timestamps and authorship metadata. Provide a reviewed restore workflow so creators can recover from a broken update without silently overwriting newer work.
* **Auditability:** Record security-relevant project access and administrative actions with limited retention and role-restricted access.

## 15. Starter Place & New-Creator Onboarding

* **Default Project:** Every new creator account receives a private, editable Starter Place in its project library. Creating the project does not automatically publish it.
* **Baseplate Template:** The default Starter Place includes a simple baseplate, sky and lighting, a spawn location, a basic camera and player controller, the Studworks Classic character, and a small set of basic building objects.
* **First Studio Launch:** On first opening Studio, guide the creator into the Starter Place with a brief explanation of the Viewport, Explorer, Properties, Toolbox/Asset Browser, Output, Save, and Play Test controls.
* **Templates:** Offer optional starting templates such as Classic Obby, Town, Racing, and an empty Baseplate. Templates must be original Studworks content and remain editable.
* **Playtesting:** Provide Play, Pause, Stop, Restart, Play Solo, and local server/multiplayer simulation modes as those systems become available. Runtime-only test changes should not overwrite the saved project unless the creator explicitly applies them.
* **Creator Choice:** The Starter Place is a starting point, not a restriction. Creators may rename, replace, reset, or delete it and create a new project.

## 16. Reports, Copyright Takedowns & Legal Requests

* **Separate Workflows:** Keep ordinary game-safety reports, intellectual-property complaints, and formal legal requests as distinct case types with separate forms, permissions, queues, and procedures.
* **Game-Safety Reports:** Offer clear categories such as inappropriate content, graphic violence, harassment or bullying, and other policy concerns. Allow optional context and a relevant in-experience or asset location. Provide a confirmation reference and a way to view report status where appropriate.
* **Copyright Complaints:** Collect the claimant's contact details, identification of the protected work, the specific Studworks material at issue, its location, an explanation of the claimed infringement, and the declarations or signature required by applicable law. Do not treat an incomplete allegation as a proven violation.
* **Trademark & Other Rights Complaints:** Route these to a separate intellectual-property review process. Do not label every rights complaint as a DMCA notice.
* **Formal Legal Requests:** Restrict intake and review to trained, authorized adult personnel with qualified legal counsel available. Validate the issuing authority, scope, authenticity, deadlines, jurisdiction, and disclosure requirements before acting.
* **Case Lifecycle:** Use auditable states such as Received, Awaiting Information, Under Review, Temporarily Restricted, Actioned, Rejected, Counter-Notice/Appeal Received, and Closed. A temporary restriction must be justified by policy, risk, and applicable law; it is not an automatic response to every complaint.
* **DMCA Procedures:** Where US DMCA safe-harbor procedures apply, implement the statutory notice, counter-notice, repeat-infringer, and restoration processes with legal review. Do not improvise deadlines or promise a particular outcome in the README.
* **Creator Communication:** Notify affected creators when legally and safely appropriate. Explain the relevant policy category and available response or appeal path without disclosing sensitive reporter information.
* **Evidence & Privacy:** Limit evidence collection to what is necessary. Restrict case access by role, protect contact details, maintain audit logs, define retention and deletion schedules, and prohibit public display of private claimant information.
* **No Automated Legal Verdicts:** Automated matching may prioritize review but must not make final legal ownership or infringement determinations by itself.

## 17. Official Client Build Cloud & Worker Fleet

* **Purpose:** Build and test Studworks' own official player clients, Studio applications, and approved platform packages. This worker fleet is an internal release system, not an assumption that arbitrary creator projects receive access to official signing credentials.
* **Coordinator:** A central service validates build requests, pins the exact source revision and dependency set, queues jobs, assigns eligible workers, collects logs and test results, and records immutable artifact metadata.
* **Worker Targets:** Windows, Linux, macOS/iOS, Android, Xbox Series X|S, and PlayStation 5. Each target has its own supported toolchain, environment, packaging, and release requirements.
* **Apple Builds:** iOS builds require Apple's supported toolchain and signing process, including macOS/Xcode access. A remote or hosted macOS worker may be used; owning a local Mac is not an architectural requirement.
* **Android Builds:** Use the supported Android SDK/NDK and Rust target toolchains to produce appropriately signed test or release packages.
* **Console Builds:** Xbox and PlayStation builds are conditional on platform-holder approval, authorized SDK access, and applicable testing and certification rules. Do not claim a console build is available before those conditions are met.
* **Isolation:** Workers run jobs in isolated, short-lived environments with least-privilege credentials, restricted network access, cleanup, and audit logs. Signing keys and release secrets must be protected and unavailable to untrusted build inputs.
* **Operations:** Provide queue status, cancellation, build logs, test summaries, artifact history, worker health, and release notifications. Require explicit approval before publishing or distributing a release package.
* **Reproducibility:** Record source commit, toolchain versions, dependency lockfiles, build configuration, signing status, and artifact checksums for each build.

## 18. Future VR Exploration

* **Scope:** VR is a possible future platform, not an initial launch promise. It requires a separate product, comfort, accessibility, safety, and platform-approval review.
* **Refresh Targets:** Evaluate 72 Hz, 80 Hz, 90 Hz, and 120 Hz modes only where a headset and runtime support them. These are target modes, not a promise that every experience will sustain every rate.
* **Comfort & Performance:** Prioritize stable frame pacing, low motion-to-photon latency, comfortable locomotion options, readable UI, and predictable head tracking over expensive visual effects.
* **Classic Art Direction:** Preserve the Studworks Classic block-based visual identity in VR. Higher performance settings must not turn the platform into a photorealistic experience.
* **Device Testing:** Validate each headset/runtime combination independently. Headset refresh rate and application frame rate are related but are not interchangeable.

## 19. Community Neutrality & Platform Governance

* **Viewpoint-Neutral Rules:** Apply community standards consistently based on conduct and policy violations, not a user's political viewpoint or identity.
* **Official Channels:** Do not use official Studworks channels, badges, or platform announcements for partisan campaigning or endorsements. Ordinary discussion may be permitted where it follows the same rules on harassment, threats, discrimination, and spam.
* **No Belief Tests:** Do not require players, creators, contributors, or staff to adopt a particular political affiliation or personal belief.
* **Accountability:** Publish clear rules, moderation explanations, conflict-of-interest expectations, staff permissions, and appeal procedures. Keep private personal information separate from public company communications while meeting applicable legal and business disclosure obligations.

---

## 20. Implemented Source Code & Project Completion Checklist

This section tracks what is present in the consolidated source repository, not merely what is planned in this blueprint. A checked item means the corresponding foundation is implemented in source and has passed the applicable verification recorded below. It does **not** mean the feature is production-complete or released.

### Repository consolidation
- [x] Rust engine workspace source copied into this repository from [`stagekaden54-cloud/studworks`](https://github.com/stagekaden54-cloud/studworks).
- [x] Engine source tree includes its Cargo workspace, package manifests, source modules, tests, CI workflow, security notes, and original content assets.
- [x] Original engine build and setup notes preserved in [`ENGINE_README.md`](ENGINE_README.md).
- [x] Migration pull request reviewed and merged into `main`.

### Implemented engine foundations
- [x] **Workspace/build configuration:** root Cargo workspace and crate manifests.
- [x] **Engine core:** world storage, parts, transforms, entity/world operations, and transform tests.
- [x] **Physics foundation:** Rapier3D integration crate.
- [x] **Player system foundation:** player identity and character lifecycle logic.
- [x] **Networking protocol:** message definitions, protocol codec, and session/protocol foundation.
- [x] **Networking transport:** QUIC transport and TLS configuration.
- [x] **Dedicated game server foundation:** server executable, session handling, and network loop; graphics/window rendering is not initialized by the server.
- [x] **Desktop client foundation:** client executable, command-line options, and server joining.
- [x] **Windowed networked play:** `--join` opens a play window, WASD/Space send movement input, and the renderer draws server-authoritative character positions.
- [x] **Classic play scene:** the play window draws a six-part Studworks Classic body, a studded baseplate, simple scene blocks, and a third-person camera.
- [x] **Play animation and player list:** Classic bodies swing their arms and legs while walking and raise their arms while jumping. A black S button opens a player list of usernames, and Windows players show a platform badge after the name. The server accepts a known platform at join and replicates that validated value. More platform badges can be added later.
- [x] **Mouse camera and play scene look:** the pointer stays visible, right-drag orbits the camera, the wheel zooms, and WASD follows the camera. The play scene uses a bright studded baseplate, a blue sky with clouds, block trees, simple buildings, and block character heads. The camera stays above the ground and pulls in when scenery blocks the view. Players spawn apart from each other, including later joins while earlier players are still connected.
- [x] **Rendering foundation:** wgpu-based window/render loop, mesh support, and HUD module.
- [x] **Luau runtime foundation:** embedded Luau VM, sandbox mode, source-size limit, memory limit, execution-work limit, and captured script output.
- [x] **Windows executable CI:** automated Windows x64 release builds for `studWorks.exe` and `studWorksServer.exe`, with build artifacts.
- [x] **Linux quality-check workflow:** formatting, tests, and Clippy checks are configured; the merged baseline passed these checks.
- [x] **Original content files:** Studworks avatar mesh files and UI texture assets are included.
- [x] **Classic rig, hitboxes, quality presets, diagnostics, and native scene format:** engine-core now owns Classic proportions, standing hitboxes, quality/FPS helpers, a rolling frame profiler, and the versioned Starter Place scene.
- [x] **Audio foundation:** Kira-backed mixer with generated jump, footstep, and UI sounds, volume/mute controls, and a silent fallback for tests and hosts without a device.
- [x] **Asset pipeline foundation:** GLB/glTF, OBJ, PNG, JPEG, and WebP import with size, triangle, and texture budgets. Imported scripts are rejected and never executed.
- [x] **Permission-checked Luau workspace bindings:** scripts can read `workspace` by default. Mutations enqueue server-authoritative commands that the host applies after validation.
- [x] **Play HUD, chat, and reset:** the S menu has Players, Settings, and Controls tabs. Slash opens chat. The server filters chat and replicates the masked text. Reset returns the character to spawn. Windows and iOS roster badges are shown from the platform the server accepted.
- [x] **Interest and hitbox checks:** character transforms are withheld when scenery blocks line of sight. Physics exposes Classic hitbox overlap tests.
- [x] **Studio foundation:** `studWorksStudio --headless` loads the Starter Place, prints Explorer entries, and runs a read-only Luau boot script. The default launch opens the windowed Starter Place view.
- [x] **iOS player client foundation:** `StudworksPlayer` builds for the iOS simulator and device. The simulator launch showed the Classic play scene, touch Jump control, and backpack icon.
- [x] **Windows and iOS client compile path:** local Windows x64 GNU builds produced `studWorks.exe`, and local iOS builds produced simulator and device `StudworksPlayer` binaries. CI is configured to build the Windows MSVC client and the iOS client. Other platform clients were not compiled.

### Present but still scaffolding / not complete
- [ ] **Full Studworks Studio editor:** the Studio foundation loads the Starter Place, but the ribbon, dockable panels, and editing tools are not complete.
- [ ] **Platform website and production backend:** described in this blueprint; not implemented by the copied engine source.
- [ ] **Production account system and signed launch tickets:** not implemented; the current shared private-server join token is an interim access gate.
- [ ] **Production-ready multiplayer authority, persistence, moderation, economy, and live operations:** not complete.
- [ ] **Production packaging, signing, auto-update, and release distribution:** not complete.
- [ ] **Android, Xbox, PlayStation, macOS, Linux release support:** not verified as shippable builds. Official client compiles in this change are Windows and iOS only.
- [ ] **Production performance, security, compatibility, and scale certification:** not complete.
- [ ] **iOS App Store packaging, signing, and App Attest:** the simulator client runs, but store signing and attestation are not complete.
- [ ] **iOS device audio output:** the iOS client currently keeps the silent mixer so CoreAudio does not deadlock during scene startup.

### Pending work (not counted as complete)
- [x] Permission-checked Luau `workspace` engine bindings, rewritten here with a command queue instead of direct world mutation.
- [x] Replace direct script-side shared-world mutation with a server-authoritative command/transaction boundary.

### Verification record
- The merged engine baseline previously passed the repository's Linux format/test/lint checks and Windows x64 executable build in GitHub Actions.
- The current unmerged Luau engine-bindings branch builds the Windows executables, but its latest Linux quality job failed at `cargo fmt --check`. Therefore those bindings are intentionally not marked complete.
- Re-run the target repository's CI after this migration. A successful file transfer alone is not a test or release verification.
- Windowed networked play was verified locally on Windows: `--join` opened the play window, WASD/Space moved and jumped the local character from server transforms, a second client saw the first character in the world snapshot, and disconnect cleanup removed the leaving player. Workspace `cargo fmt --all -- --check`, `cargo test --workspace --all-targets`, and `cargo clippy --workspace --all-targets -- -D warnings` passed locally.
- The classic play scene was verified locally on Windows: the play window showed a six-part body with head, torso, arms, and legs on a studded baseplate, and WASD still moved the character. Rendering tests, workspace tests, Clippy, and formatting checks passed locally.
- Play animation and the player list were verified locally on Windows: walking swung the arms and legs, jumping raised the arms, the black S button opened and closed the player list, and two Windows clients appeared as SecondPlayer and WindowPlayer with a platform badge after each name. Workspace `cargo fmt --all -- --check`, `cargo test --workspace --all-targets`, and `cargo clippy --workspace --all-targets -- -D warnings` passed locally.
- Mouse camera and the play scene look were verified locally on Windows: the pointer stayed visible, right-drag orbited the camera, the wheel zoomed, WASD followed the orbited camera, and the scene showed studded ground, clouds, trees, buildings, block heads, and two players standing apart. A pitched-down zoom-out kept the camera above the ground. A protocol test confirmed that a ninth join does not reuse the first player's spawn while that player is still connected. Workspace `cargo fmt --all -- --check`, `cargo test --workspace --all-targets`, and `cargo clippy --workspace --all-targets -- -D warnings` passed locally.
- Engine systems, Windows, and iOS clients were verified locally on macOS: workspace tests, Clippy, and formatting passed; `studWorks.exe` built for Windows x64; `StudworksPlayer` built for the iOS simulator and device; the iOS simulator launched the Classic play scene with the touch Jump control; `studWorks --headless` and `studWorksStudio --headless` completed. Android, Linux, macOS, Xbox, and PlayStation clients were not compiled.

### Update policy
Whenever an engine or platform feature is implemented, update this entire checklist in the same change: add the new capability, reassess related unchecked items, preserve the distinction between implemented foundations and production-ready features, and record the relevant test/build verification. Do not check off planned, scaffold-only, unmerged, or unverified work.
