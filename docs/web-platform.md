# GoldenEye VR — Web / Browser Play Platform (`GEVR_PLATFORM=web`)

Browser-playable Emscripten (`wasm64` + WebGL2 + pthreads/SharedArrayBuffer) target for GoldenEye VR (GitHub issue #389), sharing its WASM/WebGL2/transport core with Web Spectator Mode.

## Architecture Overview

- **Target**: `GEVR_PLATFORM=web` (`GEVR_WEB=1`, `GEVR_PC=1`, `GEVR_PC_FLAT=1`, `GEVR_FLAT=1`, `GEVR_GLES=1`, `wasm64` via `-sMEMORY64=1` so N64-to-host 64-bit struct layouts match native platforms identically).
- **Browser support**: Chrome, Edge, Firefox and Safari (so every iPhone and iPad browser), desktop and mobile. The build needs SharedArrayBuffer on a cross-origin-isolated page and WebGL2. It's linked twice from the same objects (`GEVR_WEB_COMPAT`, on by default): `gevr.js`/`gevr.wasm` is wasm64 with 64-bit memory, and `gevr-compat.js`/`gevr-compat.wasm` is the same wasm64 code lowered to 32-bit memory by Binaryen (`-sMEMORY64=2`) for engines without Memory64 (Safari). Pointers stay 64-bit inside both, so the structs are laid out as on every native build. The page picks one by feature (`hasMemory64` in `port/web/shell/app.js`, a one-memory module with the 64-bit flag), and `?compat=1` forces the compat build for tests in Chrome. play.ge32.net ships its game the same way (`ge007.wasm64` / `ge007.compat`).
- **Graphics**: WebGL2 (OpenGL ES 3.0) via Fast3D (`port/fast3d/gfx_opengl.cpp`) with single-view `!use_multiview` shaders, standard `glBufferData` uploads, and shared Tabletop Diorama / Dollhouse clip uniforms (`gfx_opengl_set_diorama_clip`).
- **Audio**: Dedicated `AudioWorkletProcessor` (`port/web/shell/audio-worklet.js`) reading lock-free from a 22,050 Hz stereo `Int16` ring in WASM SharedArrayBuffer (`port/src/audio.c`).
- **BYO-ROM & Persistence**: Strictly client-side. No copyrighted ROM data is ever bundled or uploaded. Users drop or pick their own `ge.z64` (NTSC 1.0, `.z64`/`.v64`/`.n64`), which is validated and persisted locally in browser IndexedDB (`IDBFS` mounted at `/data`) alongside `goldeneye-vr.ini` and save data.
- **Input**: Pointer Lock mouse-look with Chrome pointer-lock spike clamping (`abs(movementX/Y) > 300`), full WASD + mouse controls, Gamepad API with USB-headset blocklist and dual-rumble bridge, plus fullscreen & touch hooks.
- **Multiplayer (`NET_PLATFORM_WEB = 9`)**:
  - ENet runs in virtual-only socket mode (`port/include/external/enet.h`, no raw UDP syscalls).
  - Browser peers connect via `RTCDataChannel` (`ordered: false, maxRetransmits: 0`, label `"gevr-enet"`) in `port/web/shell/rtc-transport.js` + `port/web/web_net_rtc.cpp`.
  - Every native build links `libdatachannel` (`port/src/net/net_ice.cpp`): hosts answer WebRTC offers (`a=fingerprint:`) and native juice ones alike, and native clients join browser hosts over WebRTC (see Crossplay below).
- **The page is the ROM and PLAY** (2026-12-04, `docs/in-game-launcher.md` decision 6): the card has the ROM box and one PLAY button. Online play, a code, the open games and Options are the game's own Online folder and panel, as on every platform; the page's lobby list, code box, Quick Play, Join and Spectate are gone. `tools/webtest/page_test.mjs` (`port/tests/test_web_page.py`) checks it.
- **Quick Play & Invite Links**:
  - One-click **Quick Play** is available across **all platforms** (the Online folder's Quick Play, `src/game/gevr_online.c`, driving `port/vr/vr_menus.cpp`). It queries `POST /v1/lobbies/quickplay` (with automatic fallback to `GET /v1/lobbies` client-side matching) and either joins the best open room or auto-hosts a public Deathmatch room with `NET_BOT_FILL` warmup bots.
  - Hosting any room shows a **Copy Invite Link** button copying `https://play.goldeneyevr.com/?join=CODE`. On that link the page's PLAY reads "PLAY: join game CODE" (the code cleaned to letters and digits); PLAY starts the game and the game joins the room itself (`gevrWebSetJoinCode`, then `gevrOnlineTick`'s `GEVR_WEB` block: "online: join CODE").
- **Spectating from the browser (`?watch=CODE`)**:
  - `https://play.goldeneyevr.com/?watch=CODE`: PLAY reads "PLAY: watch game CODE", and the game joins as a **permanent spectator**, as the Online folder's Watch (START on Open Games) does: `netSetJoinAsSpectator(true)`, then the lobby's `join` and the same WebRTC connection a player gets (`port/vr/vr_menus.cpp`, the `GEVR_WEB` block after `?join=`: "online: watch CODE").
  - A spectator never plays, so a **VR-only** game takes one too (the host's VR-only check is for players, `net_core.c`); it does take a seat, so a full game can't be watched.
  - The earlier plan, a read-only relay socket on the lobby service (`/v1/lobbies/<CODE>/spectate` into `gevrWebSpecPush`, `port/web/web_net_ws.cpp`), was never built on the service side; the page no longer opens it (2026-12-01).
  - `gfx_opengl_set_diorama_clip()` (`port/fast3d/gfx_opengl.cpp`) exposes Tabletop Diorama box clipping and Dollhouse ceiling cutoff on `!use_multiview` (WebGL2, PC Flat, Mobile).

---

## Building Locally

### Prerequisites
- [Emscripten SDK](https://emscripten.org/) (tested with `emsdk` 7.0.1)
- CMake + Ninja
- Python 3 (for the local COOP/COEP dev server)

### Build Commands (Windows PowerShell)
```powershell
# Default RelWithDebInfo build into build-web/
powershell -ExecutionPolicy Bypass -File tools/build_web.ps1

# Optimized Release build (strips DWARF debug info for deployment)
powershell -ExecutionPolicy Bypass -File tools/build_web.ps1 -BuildType Release -Clean
```

### Run Locally (with COOP/COEP headers for SharedArrayBuffer)
```powershell
python tools/serve_web.py build-web 8080
```
Then open `http://localhost:8080/` (or `http://localhost:8080/?join=CODE`).

### Crossplay: browsers and native builds, both ways

Every native build (Quest, Android, PC, Linux, iOS/tvOS/visionOS, dedicated server) links WebRTC: `GEVR_BROWSER_CROSSPLAY` is on by default (it defines `GEVR_WEBRTC` for the code) and builds `libdatachannel` with Mbed TLS from source (no OpenSSL), sharing the game's libjuice (`CMakeLists.txt`). Turn it off with `-DGEVR_BROWSER_CROSSPLAY=OFF` for a juice-only build.

- **Hosting:** a native host answers a browser's WebRTC offer (`a=fingerprint:`) as well as a native juice one (`port/src/net/net_ice.cpp`) and registers its lobby as `"transport":"both"`; the launcher adds the field to `create` (`port/vr/vr_menus.cpp` → `port/pc/pc_lobby.cpp`, `LobbyClient.java`), and a dedicated server's `create` line carries it to `tools/gevr_lobby_bridge.py`.
- **Joining:** native `list` and `quickplay` say `transport=both`, so browser-hosted games show. Before a join, the lobby client looks the game up (`GET /v1/lobbies/:code`) and ends `JOINED` with the host's transport; the launcher then starts a WebRTC client for a browser host (`netIceStartWebRtcClient`) and a juice client otherwise, so native-to-native play is unchanged.
- **Older hosts** (before 0.5.34) are juice only: the service hides them from browsers, and a browser opening an invite to one is told why.
- Offline builds: `-DFETCHCONTENT_SOURCE_DIR_LIBDATACHANNEL=<clone>` and `-DFETCHCONTENT_SOURCE_DIR_MBEDTLS=<clone>` (each with its submodules).

---

### Traps the browser build hit (2026-12-01)

- **wasm64 pointers.** A pointer reaches JavaScript as a BigInt: an EM_JS body wraps it in `Number()` before `UTF8ToString` or a `HEAP*` view, and the page passes a pointer into a C export through `ccall` typed `'pointer'` (`_malloc`'s wrapper returns a Number; the game's exports are raw). `port/tests/test_web_pointers.py`.
- **Clocks.** Emscripten defines `CLOCK_MONOTONIC_RAW` but has only `CLOCK_REALTIME` and `CLOCK_MONOTONIC`: ENet read the other, got stack garbage for its time, and dropped peers at random (a spectator left seconds into a match). `port/tests/test_web_clocks.py`.
- **Address 0 is readable.** A use of a freed or NULL object does not crash in WebAssembly: ENet serviced a destroyed host and spun forever, freezing the page (`netPoll` now services only the host it started with).
- **One thread, long stalls.** A stage load blocks the page for seconds with no network service; `netApplyLoadingTimeouts` keeps a long ENet timeout while a peer loads and for 10 s after it, and after any stall of the game's own thread.
- **C++ exceptions (2026-12-04).** Emscripten builds without them by default, and then every `throw` aborts the game, even one its caller catches: the friends client's `HttpError` (a 429 from the lobby service, a dead network) ended the browser game a few seconds after PLAY. The build compiles and links with `-fwasm-exceptions` (about 200 KB). `port/tests/test_web_page.py` points the friends client at a dead address and checks for page errors.
- **No fsync.** With threads, Emscripten's `fsync` syncs the file's whole mount to IndexedDB and waits for the page's thread: the launch's sync, a thread the page waits on, hung PLAY at its first written file. The page stores `/data` itself (every 15 s, on hide, and when asked by `webStoreFilesSoon` after an atomic write). `port/tests/test_web_fsync.py` keeps every `fsync` out of the browser build.
- **Testing it.** A hidden PC host plus headless Chrome (`?debuglog=1` sends every engine line to the console at once); Chrome needs a granted microphone (`--use-fake-ui-for-media-stream`) to offer its local addresses to a PC host.

## Deploying `play.goldeneyevr.com`

The page is a Workers static-assets Worker in the `goldeneyevr.com` repository (not Pages). Deploying, like any deploy, needs the owner's OK.

1. Run a `Release` web build: `powershell -ExecutionPolicy Bypass -File tools/build_web.ps1 -BuildType Release -Clean` (the Release `gevr.wasm` is about 5.7 MiB; RelWithDebInfo's is too big for static assets). It makes both builds, `gevr.*` and `gevr-compat.*`.
2. In the `goldeneyevr.com` repository: `node play/stage.mjs <build-web dir>`, then `npx wrangler deploy -c play/wrangler.jsonc`. `stage.mjs`'s file list must name `gevr-compat.js`, `gevr-compat.wasm` and `gevr-compat.data` (added with the first release that has them).
3. `port/web/shell/_headers` sets `Cross-Origin-Opener-Policy: same-origin` and `Cross-Origin-Embedder-Policy: require-corp`, the cross-origin isolation SharedArrayBuffer needs.
4. Quick Play and the lobby list match by exact network protocol: after a protocol bump, rebuild and redeploy the page with the bumped build.

---

## Companion Changes for `goldeneyevr.com` (Cloudflare Worker)

The lobby Worker (`lobbies.goldeneyevr.com`) lives in the separate `goldeneyevr.com` repository. To unlock full browser online features, add the following backward-compatible extensions to that Worker:

1. **CORS headers** on `/v1/lobbies*`:
   - Allow `Origin: https://play.goldeneyevr.com` (and `http://localhost:*` for local testing).
   - Allow methods `GET, POST, PUT, PATCH, DELETE, OPTIONS` and headers `Content-Type, Authorization`.
2. **Socket tickets** for `/v1/lobbies/:code/socket` (deployed):
   - Browser `new WebSocket(url)` cannot send an `Authorization` header, and request logs keep URLs, so no token goes in the URL. `POST /v1/lobbies/:code/socket-ticket` (owner token in `Authorization`; a joiner adds body `{id}` with its join token) returns `{ticket, expiresIn: 60}`; the page opens `…/socket?ticket=` (or `?join=<id>&ticket=`) with a fresh ticket per connect. On an older Worker the ticket call 404s and the page keeps polling `GET /joins` and `GET /joins/:id/answer`. The Worker still accepts `?token=` until no build sends it.
3. **Optional `transport` metadata** (`"webrtc"` vs omitted/`"juice"`):
   - Store optional `transport` on lobby creation (`POST /v1/lobbies`) and return it in `GET /v1/lobbies` listings so native clients know when to use `netIceStartWebRtcClient()`.
4. **Atomic Quick Play endpoint** `POST /v1/lobbies/quickplay`:
   - Request JSON: `{ version, inputClass, hideFlat, campaign, transport? }`
   - Selects the best matching open lobby (preferring populated rooms with open slots in `lobby`/`warmup`/`in_progress`, respecting `vrOnly`, `hideFlat`, and `campaign`) and returns:
     - `{ "action": "join", "code": "ABCD", "name": "..." }`, or
     - `{ "action": "host" }` when no open room matches (so the client auto-hosts a public room with warmup bots).
   - *(Note: Both native `pc_lobby.cpp` and browser `app.js` fall back cleanly to `GET /v1/lobbies` client-side matching until this endpoint is deployed.)*
5. **Clickable "Play in Browser" buttons on `goldeneyevr.com` lobby cards**:
   - For any non-`vrOnly` lobby card, link directly to `https://play.goldeneyevr.com/?join=<CODE>`.
6. **The game as it is now in the heartbeat** (docs/in-game-launcher.md step 9): hosts send optional `stage`, `weapons` (0..255) and `scenario` (0..14, 255 for co-op and Horde) with each heartbeat (`PUT /v1/lobbies/:code` and the socket's `state`). Store them (a heartbeat without them keeps the last), and return `scenario` in `GET /v1/lobbies` rows and the lookup by code; `stage` and `weapons` replace the create's. Until then the Open Games rows show the map the game was created with and no mode.
