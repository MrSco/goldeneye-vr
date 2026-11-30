# GoldenEye VR — Web / Browser Play Platform (`GEVR_PLATFORM=web`)

Browser-playable Emscripten (`wasm64` + WebGL2 + pthreads/SharedArrayBuffer) target for GoldenEye VR (GitHub issue #389), sharing its WASM/WebGL2/transport core with Web Spectator Mode.

## Architecture Overview

- **Target**: `GEVR_PLATFORM=web` (`GEVR_WEB=1`, `GEVR_PC=1`, `GEVR_PC_FLAT=1`, `GEVR_FLAT=1`, `GEVR_GLES=1`, `wasm64` via `-sMEMORY64=1` so N64-to-host 64-bit struct layouts match native platforms identically).
- **Graphics**: WebGL2 (OpenGL ES 3.0) via Fast3D (`port/fast3d/gfx_opengl.cpp`) with single-view `!use_multiview` shaders, standard `glBufferData` uploads, and shared Tabletop Diorama / Dollhouse clip uniforms (`gfx_opengl_set_diorama_clip`).
- **Audio**: Dedicated `AudioWorkletProcessor` (`port/web/shell/audio-worklet.js`) reading lock-free from a 22,050 Hz stereo `Int16` ring in WASM SharedArrayBuffer (`port/src/audio.c`).
- **BYO-ROM & Persistence**: Strictly client-side. No copyrighted ROM data is ever bundled or uploaded. Users drop or pick their own `ge.z64` (NTSC 1.0, `.z64`/`.v64`/`.n64`), which is validated and persisted locally in browser IndexedDB (`IDBFS` mounted at `/data`) alongside `goldeneye-vr.ini` and save data.
- **Input**: Pointer Lock mouse-look with Chrome pointer-lock spike clamping (`abs(movementX/Y) > 300`), full WASD + mouse controls, Gamepad API with USB-headset blocklist and dual-rumble bridge, plus fullscreen & touch hooks.
- **Multiplayer (`NET_PLATFORM_WEB = 9`)**:
  - ENet runs in virtual-only socket mode (`port/include/external/enet.h`, no raw UDP syscalls).
  - Browser peers connect via `RTCDataChannel` (`ordered: false, maxRetransmits: 0`, label `"gevr-enet"`) in `port/web/shell/rtc-transport.js` + `port/web/web_net_rtc.cpp`.
  - Native hosts and `gevr-server` built with `-DGEVR_WEBRTC=ON` link `libdatachannel` (`port/src/net/net_ice.cpp`), auto-detecting WebRTC offers (`a=fingerprint:`) while continuing to answer legacy native Quest/PC/Mobile/Apple clients over raw `libjuice`.
- **Quick Play & Invite Links**:
  - One-click **Quick Play** is available across **all platforms** (`Online > Join > Public` in `port/vr/vr_launcher.cpp`, plus the pre-launch web card). It queries `POST /v1/lobbies/quickplay` (with automatic fallback to `GET /v1/lobbies` client-side matching) and either joins the best open room or auto-hosts a public Deathmatch room with `NET_BOT_FILL` warmup bots.
  - Hosting any room shows a **Copy Invite Link** button copying `https://play.goldeneyevr.com/?join=CODE`. Opening that URL in a browser auto-joins the room as soon as the local ROM is ready.
- **Shared Web Spectator Mode Foundation (`?watch=CODE`)**:
  - Opening `https://play.goldeneyevr.com/?watch=CODE` connects a read-only binary WebSocket to `wss://lobbies.goldeneyevr.com/v1/lobbies/<CODE>/spectate` and forwards frames into `gevrWebSpecPush` (`port/web/web_net_ws.cpp`).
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

### Building Native / Dedicated Server with Browser Crossplay (`-DGEVR_WEBRTC=ON`)
```bash
cmake -B build-server -DGEVR_PLATFORM=server -DGEVR_WEBRTC=ON
cmake --build build-server -j
```
Requires OpenSSL development headers on the build host for `libdatachannel` DTLS. Legacy native-to-native peers continue using raw `libjuice` automatically.

The lobby service lists a game for browsers only when its host says it takes WebRTC. A native host built with `GEVR_WEBRTC` sends `"transport":"both"` on `POST /v1/lobbies` (`port/pc/pc_lobby.cpp`); a dedicated server's lobby bridge does so with `GEVR_LOBBY_TRANSPORT=both` in its environment (`tools/gevr_lobby_bridge.py`). Native list and Quick Play requests send no transport, so native players never see browser-hosted games: no native client joins over WebRTC yet (`netIceStartWebRtcClient` has no caller).

---

## Deploying `play.goldeneyevr.com`

The page is a Workers static-assets Worker in the `goldeneyevr.com` repository (not Pages). Deploying, like any deploy, needs the owner's OK.

1. Run a `Release` web build: `powershell -ExecutionPolicy Bypass -File tools/build_web.ps1 -BuildType Release -Clean` (the Release `gevr.wasm` is about 5.7 MiB; RelWithDebInfo's is too big for static assets).
2. In the `goldeneyevr.com` repository: `node play/stage.mjs <build-web dir>`, then `npx wrangler deploy -c play/wrangler.jsonc`.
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
