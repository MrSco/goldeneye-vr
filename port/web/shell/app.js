// GoldenEye VR — Browser Shell (Emscripten + WebGL2 + IndexedDB BYO-ROM +
// AudioWorklet SAB Ring + Hardened Pointer Lock/Gamepad + lobbies.goldeneyevr.com)
(function () {
    // ?lobby=<url> points the lobby client at a test server, on a local page only: on the
    // live page a crafted link would hand that server the owner and join tokens.
    const LOCAL_PAGE = location.hostname === 'localhost' || location.hostname === '127.0.0.1';
    const LOBBY_API = (LOCAL_PAGE && new URLSearchParams(location.search).get('lobby')) || 'https://lobbies.goldeneyevr.com/v1/lobbies';
    const LOBBY_WS = LOBBY_API.replace(/^https:/, 'wss:').replace(/^http:/, 'ws:');
    const NET_VERSION = 31;
    // not a game controller, though the browser lists it as a gamepad (GE32's list and ours)
    const NOTPAD_RE = /head ?set|headphone|earbud|audio|speaker|micro?phone|webcam|camera|\bdac\b|dongle|receiver|keyboard|mouse|corsair|steelseries|arctis|kraken|barracuda|blackshark|virtuoso|\bvoid\b|\bhs\d{2}\b|cloud (ii|alpha|flight|stinger)|astro a\d|1b1c/i;

    const canvas = document.getElementById('canvas');
    const overlay = document.getElementById('overlay');
    const isoWarning = document.getElementById('iso-warning');
    const romDrop = document.getElementById('rom-drop');
    const romStatus = document.getElementById('rom-status');
    const romFileInput = document.getElementById('rom-file-input');
    const btnPickRom = document.getElementById('btn-pick-rom');
    const romForget = document.getElementById('rom-forget');
    const btnRomBar = document.getElementById('btn-rom-bar');
    const btnPlay = document.getElementById('btn-play');
    const padSelect = document.getElementById('pad-select');
    const btnFullscreen = document.getElementById('btn-fullscreen');
    const btnLog = document.getElementById('btn-log');
    const logPanel = document.getElementById('log-panel');
    const logText = document.getElementById('log-text');
    const stopCard = document.getElementById('stop-card');
    const stopMsg = document.getElementById('stop-msg');

    let mod = null;
    let gameStarted = false;
    let romReady = false;
    let pendingPickDest = 'ge.z64';
    let audioCtx = null;
    let audioWorkletReady = false;
    let pointerLockWanted = false;
    let syncingFs = false;
    let syncFsAgain = false;   // a sync asked for while one ran: the files written since need another pass
    let syncFsWaiters = [];    // called once the files are in IndexedDB (a restart's reload)

    // ?join=CODE and ?watch=CODE (an invite, a friend's link, the site's Watch): PLAY says
    // so, and the game opens that lobby (vr_menus.cpp gevrOnlineTick, gevrWebGetJoinCode)
    const urlParams = new URLSearchParams(location.search);
    const linkCode = (k) => (urlParams.get(k) || '').toUpperCase().replace(/[^A-Z0-9]/g, '').slice(0, 8);
    const initialJoinCode = linkCode('join');
    const initialWatchCode = initialJoinCode ? '' : linkCode('watch');
    if (initialJoinCode) btnPlay.textContent = 'PLAY: join game ' + initialJoinCode;
    else if (initialWatchCode) btnPlay.textContent = 'PLAY: watch game ' + initialWatchCode;
    // ?debuglog=1: every engine line to the console as it is written, so a page that
    // hangs mid-frame still shows its last lines (the panel shows them only after)
    const debugLog = new URLSearchParams(location.search).get('debuglog') === '1';
    // The log: kept here, drawn only while it shows (the top bar's Log, ?log, or by itself
    // when the game stops or draws nothing: how a phone's problems get seen). Copy log
    // takes all of it.
    const logLines = [];
    let logDirty = false;
    function logDraw() {
        if (!logDirty) return;
        logDirty = false;
        logText.textContent = logLines.join('\n');
        logText.scrollTop = logText.scrollHeight;
    }
    function appendLog(line) {
        if (!line) return;
        if (debugLog) console.log('LOG|' + line);
        logLines.push(line);
        if (logLines.length > 600) logLines.splice(0, logLines.length - 600);
        if (logPanel.classList.contains('open') && !logDirty) {
            logDirty = true;
            requestAnimationFrame(logDraw);
            setTimeout(logDraw, 500);   // a stopped game's page draws no frames
        }
    }
    function showLog(on) {
        logPanel.classList.toggle('open', on);
        if (on) { logDirty = true; logDraw(); }
    }
    if (urlParams.has('log')) showLog(true);
    document.getElementById('log-hide').addEventListener('click', () => showLog(false));
    const logCopy = document.getElementById('log-copy');
    logCopy.addEventListener('click', () => {
        const t = logLines.join('\n');
        (navigator.clipboard && navigator.clipboard.writeText ? navigator.clipboard.writeText(t) : Promise.reject()).then(
            () => { logCopy.textContent = 'Copied'; },
            () => { logCopy.textContent = 'Select the text to copy'; });
        setTimeout(() => { logCopy.textContent = 'Copy log'; }, 3000);
    });

    // ---- The game stopped, or never drew --------------------------------------
    // Emscripten's abort (onAbort, below) and a WebAssembly trap (an uncaught RuntimeError:
    // the main loop is gone) stop the game for good: the stop card says so, with RELOAD,
    // and the log opens. A page error that isn't the game's is only logged.
    let stopped = false;
    function stopGame(what) {
        if (stopped) return;
        stopped = true;
        // C's abort() gives Emscripten no reason
        stopMsg.textContent = 'GoldenEye VR stopped: ' + (String(what || '').trim() || 'the game called abort()') + '.';
        stopCard.classList.add('on');
        overlay.classList.add('hidden');
        try { if (document.pointerLockElement) document.exitPointerLock(); } catch (_e) {}
        appendLog('[web] stopped: ' + (what || 'abort'));
        showLog(true);
    }
    window.gevrStopped = () => stopped;   // tests
    const GAME_DEATH_RE = /RuntimeError|Aborted\(|unreachable|memory access out of bounds|worker sent an error/;
    window.addEventListener('error', (e) => {
        const msg = String((e.error && String(e.error)) || e.message || '').replace(/\. Build with -s.*$/, '');
        appendLog('[page error] ' + msg + (e.filename ? ' @' + e.filename + ':' + e.lineno : ''));
        if (gameStarted && ((typeof WebAssembly === 'object' && e.error instanceof WebAssembly.RuntimeError) || GAME_DEATH_RE.test(msg))) {
            stopGame(msg);
        }
    });
    window.addEventListener('unhandledrejection', (e) => {
        const r = e.reason;
        appendLog('[page rejection] ' + (r && (r.stack || r.message) || r));
        if (gameStarted && typeof WebAssembly === 'object' && r instanceof WebAssembly.RuntimeError) stopGame(r.message);
    });
    document.getElementById('btn-reload').addEventListener('click', () => location.reload());

    // A frame drawn: the first WebGL draw call, then the methods go back as they were (no
    // cost per draw). None 25 s after PLAY (a load that hangs, a game that never starts):
    // the log opens by itself. GE32 does the same.
    let framesDrawn = false;
    (function watchFirstDraw() {
        const proto = window.WebGL2RenderingContext && WebGL2RenderingContext.prototype;
        if (!proto) return;
        const orig = { drawArrays: proto.drawArrays, drawElements: proto.drawElements };
        const seen = function () {
            framesDrawn = true;
            proto.drawArrays = orig.drawArrays;
            proto.drawElements = orig.drawElements;
        };
        proto.drawArrays = function () { seen(); return orig.drawArrays.apply(this, arguments); };
        proto.drawElements = function () { seen(); return orig.drawElements.apply(this, arguments); };
    })();
    function watchStall() {
        setTimeout(() => {
            if (framesDrawn || stopped) return;
            appendLog('[web] no frame drawn 25 s after PLAY');
            showLog(true);
        }, 25000);
    }

    if (!self.crossOriginIsolated) {
        isoWarning.style.display = 'block';
        appendLog('[warn] crossOriginIsolated is false; SharedArrayBuffer/pthreads require COOP+COEP headers.');
    }

    // ---- Pointer Lock hardening (unadjustedMovement + Chrome spike filter) ----
    const origReqPL = HTMLCanvasElement.prototype.requestPointerLock;
    if (origReqPL) {
        HTMLCanvasElement.prototype.requestPointerLock = function (opts) {
            try {
                const res = origReqPL.call(this, Object.assign({ unadjustedMovement: true }, opts || {}));
                if (res && typeof res.catch === 'function') {
                    return res.catch(() => origReqPL.call(this));
                }
                return res;
            } catch (_e) {
                return origReqPL.call(this);
            }
        };
    }

    let lastMouseMag = 0;
    window.addEventListener('mousemove', (e) => {
        if (document.pointerLockElement !== canvas) {
            lastMouseMag = 0;
            return;
        }
        const mag = Math.abs(e.movementX || 0) + Math.abs(e.movementY || 0);
        if (mag > 500 && mag > 6 * Math.max(lastMouseMag, 40)) {
            e.stopImmediatePropagation();
            return;
        }
        lastMouseMag = mag * 0.5 + lastMouseMag * 0.5;
    }, true);

    canvas.addEventListener('click', () => {
        canvas.focus();
        if (gameStarted && pointerLockWanted && document.pointerLockElement !== canvas) {
            canvas.requestPointerLock();
        }
        if (audioCtx && audioCtx.state === 'suspended') {
            audioCtx.resume().catch(() => {});
        }
    });

    window.gevrSetPointerLockWant = (want) => {
        pointerLockWanted = !!want;
        if (!want && document.pointerLockElement === canvas) {
            try { document.exitPointerLock(); } catch (_e) {}
        }
    };

    // ---- Which controllers the game takes (GE32's picker) ----------------------
    // The browser lists every device that says it is a gamepad: a Corsair headset came
    // first and took the game. The game asks here for each pad it would open (web_host.c
    // pcTestInputPadAllowed) and rescans when the choice changes. Auto: every controller
    // (the couch split screen's pads too), never a headset, keyboard, receiver or a
    // Corsair device. A pick (kept in this browser): that one alone, while it's plugged in.
    // A browser shows a pad to the page only after a button press, and a long-running
    // Chrome can stop showing any until it restarts: the card says both.
    const padText = document.getElementById('pad-text');
    const padHelp = document.getElementById('pad-help');
    const padNote = document.getElementById('pad-note');
    const padVendor = (id) => ((id.match(/Vendor: ([0-9a-f]{4})/i) || id.match(/^([0-9a-f]{4})-[0-9a-f]{4}-/i) || [])[1] || '').toLowerCase();
    const notPad = (p) => NOTPAD_RE.test(p.id || '') || padVendor(p.id || '') === '1b1c' || !p.buttons || p.buttons.length < 4;
    const padName = (id) => String(id).replace(/\s*\(.*$/, '').replace(/^[0-9a-f]{4}-[0-9a-f]{4}-/i, '').trim() || String(id);
    const padList = () => (navigator.getGamepads ? Array.from(navigator.getGamepads()) : []).filter((p) => p && p.connected !== false);
    // the game's name for a pad: SDL keeps 63 characters of its id (EmscriptenGamepadEvent),
    // spaces trimmed and runs of them made one (SDL_CreateJoystickName)
    const sdlName = (id) => String(id).slice(0, 63).replace(/\s+/g, ' ').trim();
    const sameId = (id, name) => sdlName(id) === sdlName(name);
    let padChoice = '';
    try { padChoice = localStorage.getItem('gevrPad') || ''; } catch (_e) {}
    const padPicked = () => padChoice && padList().some((p) => p.id === padChoice);
    window.gevrPadAllowed = (name) => {
        const p = padList().find((q) => sameId(q.id, name));
        if (padPicked()) return sameId(padChoice, name);
        return !(p ? notPad(p) : NOTPAD_RE.test(name) || padVendor(name) === '1b1c');
    };
    let noteTimer = 0;
    function note(t) {
        padNote.textContent = t;
        padNote.classList.add('on');
        clearTimeout(noteTimer);
        noteTimer = setTimeout(() => padNote.classList.remove('on'), 5000);
        appendLog('[pad] ' + t);
    }
    const padsOpened = new Set();
    window.gevrPadOpened = (name) => {
        padsOpened.add(sdlName(name));
        note('Controller ready: ' + padName(name));
    };
    window.gevrPadClosed = (name) => {
        padsOpened.delete(sdlName(name));
        appendLog('[pad] the game let go of ' + padName(name));
    };
    function padUI() {
        const pads = padList().filter((p) => !notPad(p));
        const key = pads.map((p) => p.id).join('|') + '#' + padChoice;
        if (padSelect.dataset.key !== key) {
            padSelect.dataset.key = key;
            padSelect.textContent = '';
            const add = (v, t) => { const o = document.createElement('option'); o.value = v; o.textContent = t; padSelect.appendChild(o); };
            add('', pads.length > 1 ? 'Auto: every controller' : 'Auto' + (pads.length ? ': ' + padName(pads[0].id) : ''));
            for (const p of pads) add(p.id, padName(p.id));
            if (padChoice && !pads.some((p) => p.id === padChoice)) add(padChoice, padName(padChoice) + ' (not plugged in)');
            padSelect.value = padChoice;
        }
        padSelect.hidden = !pads.length;
        padText.textContent = pads.length ? 'Controller:' : document.body.classList.contains('touch')
            ? 'Controller: touch controls (or pair a Bluetooth controller)' : 'Controller: press any button';
    }
    const padRescan = () => {
        if (gameStarted && mod && mod._gevrWebPadRescan) mod._gevrWebPadRescan();
    };
    padSelect.addEventListener('change', () => {
        padChoice = padSelect.value;
        try { if (padChoice) localStorage.setItem('gevrPad', padChoice); else localStorage.removeItem('gevrPad'); } catch (_e) {}
        appendLog('[pad] chosen: ' + (padChoice || 'Auto'));
        padUI();
        padRescan();
        padSelect.blur();   // the game keeps the keys
        if (gameStarted) canvas.focus();
    });
    const padSince = Date.now();
    (function padCheck() {
        padUI();
        if (!gameStarted) {
            const none = !padList().some((p) => !notPad(p)) && !document.body.classList.contains('touch');
            padHelp.classList.toggle('on', none && Date.now() - padSince > 5000);
        }
        setTimeout(padCheck, 400);
    })();
    window.addEventListener('gamepadconnected', (e) => {
        const p = e.gamepad;
        appendLog(`[pad] the browser sees "${p.id}" (mapping "${p.mapping}")`);
        padUI();
        padRescan();
        if (!gameStarted) return;
        if (!window.gevrPadAllowed(p.id)) { note(padName(p.id) + ' connected (not the chosen controller)'); return; }
        const name = sdlName(p.id);
        if (!padsOpened.has(name)) note('Controller: ' + padName(p.id));
        setTimeout(() => { if (!padsOpened.has(name)) note('Controller seen, not picked up by the game'); }, 3000);
    });
    window.addEventListener('gamepaddisconnected', (e) => {
        if (e.gamepad) padsOpened.delete(sdlName(e.gamepad.id));
        padUI();
        padRescan();
    });

    // the game's Rumble Pak, on the pad it names (Chrome and Edge have it)
    window.gevrPadRumble = (name, amp, durationMs) => {
        const p = padList().find((q) => sameId(q.id, name));
        if (!p || !p.vibrationActuator || typeof p.vibrationActuator.playEffect !== 'function') return;
        const clamped = Math.max(0, Math.min(1, amp));
        p.vibrationActuator.playEffect('dual-rumble', {
            duration: Math.max(10, Math.min(2000, durationMs || 60)),
            strongMagnitude: clamped,
            weakMagnitude: clamped * 0.7,
        }).catch(() => {});
    };

    // ---- IDBFS sync helpers --------------------------------------------------
    function syncFs(cb) {
        if (!mod || !mod.FS) {
            if (cb) cb();
            return;
        }
        if (cb) syncFsWaiters.push(cb);
        if (syncingFs) {
            // never answered before the files are stored: a reload then lost the resume
            // marker and the settings a Restart Game wrote after that sync began
            syncFsAgain = true;
            return;
        }
        syncingFs = true;
        syncFsAgain = false;
        mod.FS.syncfs(false, (err) => {
            syncingFs = false;
            if (err) appendLog('[idbfs] sync error: ' + err);
            if (syncFsAgain) {
                syncFs();
                return;
            }
            const waiters = syncFsWaiters;
            syncFsWaiters = [];
            waiters.forEach((w) => w(err));
        });
    }
    window.gevrSyncFs = syncFs;

    setInterval(() => { if (gameStarted) syncFs(); }, 15000);
    document.addEventListener('visibilitychange', () => {
        if (document.hidden && gameStarted) syncFs();
        if (!document.hidden && audioCtx && audioCtx.state === 'suspended') {
            audioCtx.resume().catch(() => {});
        }
    });

    // ---- AudioWorklet + iOS Safari synchronous unlock ------------------------
    function unlockAudioSync() {
        try {
            if (navigator.audioSession) navigator.audioSession.type = 'playback';
        } catch (_e) {}
        if (!audioCtx) {
            const Ctx = window.AudioContext || window.webkitAudioContext;
            if (!Ctx) return;
            audioCtx = new Ctx({ latencyHint: 'interactive' });
        }
        if (audioCtx.state === 'suspended') {
            audioCtx.resume().catch(() => {});
        }
        try {
            const buf = audioCtx.createBuffer(1, 1, audioCtx.sampleRate);
            const src = audioCtx.createBufferSource();
            src.buffer = buf;
            src.connect(audioCtx.destination);
            src.start(0);
        } catch (_e) {}
    }

    async function attachAudioWorklet() {
        if (audioWorkletReady || !audioCtx || !mod || !mod._gevrWebAudioInfo) return;
        if (!audioCtx.audioWorklet) return;
        try {
            await audioCtx.audioWorklet.addModule('audio-worklet.js');
            const ringOffset = Number(mod._gevrWebAudioInfo(0));
            const wOffset = Number(mod._gevrWebAudioInfo(1));
            const rOffset = Number(mod._gevrWebAudioInfo(2));
            const capacity = Number(mod._gevrWebAudioInfo(3));
            const srcRate = Number(mod._gevrWebAudioInfo(4));
            const node = new AudioWorkletNode(audioCtx, 'gevr-audio', {
                numberOfInputs: 0,
                numberOfOutputs: 1,
                outputChannelCount: [2],
                processorOptions: {
                    sab: mod.HEAPU8.buffer,
                    ringOffset,
                    wOffset,
                    rOffset,
                    capacity,
                    srcRate,
                },
            });
            node.connect(audioCtx.destination);
            audioWorkletReady = true;
            appendLog(`[audio] AudioWorklet attached (${srcRate} Hz -> ${audioCtx.sampleRate} Hz)`);
        } catch (e) {
            appendLog('[audio] AudioWorklet failed: ' + e);
        }
    }

    // ---- Client-side BYO-ROM byte-order normalization & validation -----------
    function normalizeRomToZ64(bytes) {
        if (bytes.length < 64) return null;
        const b0 = bytes[0], b1 = bytes[1], b2 = bytes[2], b3 = bytes[3];
        const out = new Uint8Array(bytes);
        if (b0 === 0x80 && b1 === 0x37 && b2 === 0x12 && b3 === 0x40) {
            return out; // .z64 big-endian
        }
        if (b0 === 0x37 && b1 === 0x80 && b2 === 0x40 && b3 === 0x12) {
            // .v64 byte-swapped
            for (let i = 0; i + 1 < out.length; i += 2) {
                const t = out[i]; out[i] = out[i + 1]; out[i + 1] = t;
            }
            return out;
        }
        if (b0 === 0x40 && b1 === 0x12 && b2 === 0x37 && b3 === 0x80) {
            // .n64 little-endian word-swapped
            for (let i = 0; i + 3 < out.length; i += 4) {
                const a = out[i], b = out[i + 1], c = out[i + 2], d = out[i + 3];
                out[i] = d; out[i + 1] = c; out[i + 2] = b; out[i + 3] = a;
            }
            return out;
        }
        return null;
    }

    function validateGeRom(z64) {
        if (!z64) return 'Not a recognized N64 ROM (.z64 / .v64 / .n64).';
        if (z64.length !== 12582912) return `Wrong ROM size (${z64.length} bytes; expected 12 MiB USA GoldenEye 007).`;
        const cartId = String.fromCharCode(z64[0x3b], z64[0x3c], z64[0x3d], z64[0x3e]);
        if (cartId !== 'NGEE') return `Unsupported region '${cartId}'; GoldenEye VR requires a USA (NGEE) cartridge dump.`;
        const title = String.fromCharCode(...z64.slice(0x20, 0x29));
        if (title !== 'GOLDENEYE') return 'Header title is not GOLDENEYE.';
        return null;
    }

    function updateRomUi() {
        if (romReady) {
            romDrop.classList.add('ready');
            romStatus.className = 'rom-status ok';
            romStatus.textContent = 'GoldenEye 007 (USA / NGEE) ROM ready in local browser IndexedDB.';
            btnPlay.disabled = false;
        } else {
            romDrop.classList.remove('ready');
            romStatus.className = 'rom-status';
            romStatus.textContent = 'Drop your GoldenEye 007 (USA) ROM anywhere on the page: .z64, .v64, .n64 or a .zip (stored locally, never uploaded).';
            btnPlay.disabled = true;
        }
        romForget.hidden = !romReady;
    }

    // ---- A zipped ROM, opened here (GE32 takes a .zip too) ------------------
    // The ROM inside: the largest .z64/.v64/.n64/.rom/.bin, else the largest file. Stored
    // or deflated; deflate by the browser's DecompressionStream, or by the small inflate
    // below where a browser has none (Safari before 16.4).
    function inflateRaw(src, outSize) {
        const out = new Uint8Array(outSize);
        let op = 0, pos = 0, bitBuf = 0, bitCnt = 0;
        const bits = (n) => {
            while (bitCnt < n) {
                if (pos >= src.length) throw new Error('the zip\'s data ends early');
                bitBuf |= src[pos++] << bitCnt;
                bitCnt += 8;
            }
            const v = bitBuf & ((1 << n) - 1);
            bitBuf >>>= n;
            bitCnt -= n;
            return v;
        };
        const build = (lengths) => {   // canonical Huffman: codes per length, symbols in order
            const counts = new Uint16Array(16), offs = new Uint16Array(16), syms = new Uint16Array(lengths.length);
            for (const l of lengths) counts[l]++;
            counts[0] = 0;
            for (let i = 1; i < 16; i++) offs[i] = offs[i - 1] + counts[i - 1];
            for (let i = 0; i < lengths.length; i++) if (lengths[i]) syms[offs[lengths[i]]++] = i;
            return { counts, syms };
        };
        const decode = (t) => {   // zlib's puff.c, a bit at a time
            let code = 0, first = 0, index = 0;
            for (let len = 1; len < 16; len++) {
                code |= bits(1);
                const count = t.counts[len];
                if (code - count < first) return t.syms[index + (code - first)];
                index += count;
                first = (first + count) << 1;
                code <<= 1;
            }
            throw new Error('the zip\'s data is damaged');
        };
        const LBASE = [3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258];
        const LEXT = [0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0];
        const DBASE = [1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577];
        const DEXT = [0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13];
        const ORDER = [16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15];
        let fixed = null;
        let last;
        do {
            last = bits(1);
            const type = bits(2);
            let lit, dist;
            if (type === 0) {   // stored: to the byte, a length, its copy
                bitBuf = 0;
                bitCnt = 0;
                const len = src[pos] | (src[pos + 1] << 8);
                pos += 4;
                if (pos + len > src.length || op + len > out.length) throw new Error('the zip\'s data is damaged');
                out.set(src.subarray(pos, pos + len), op);
                op += len;
                pos += len;
                continue;
            } else if (type === 1) {
                if (!fixed) {
                    const l = new Uint8Array(288);
                    l.fill(8, 0, 144); l.fill(9, 144, 256); l.fill(7, 256, 280); l.fill(8, 280, 288);
                    fixed = [build(l), build(new Uint8Array(30).fill(5))];
                }
                [lit, dist] = fixed;
            } else if (type === 2) {
                const hlit = bits(5) + 257, hdist = bits(5) + 1, hclen = bits(4) + 4;
                const cl = new Uint8Array(19);
                for (let i = 0; i < hclen; i++) cl[ORDER[i]] = bits(3);
                const clt = build(cl);
                const lens = new Uint8Array(hlit + hdist);
                for (let i = 0; i < lens.length;) {
                    const sym = decode(clt);
                    if (sym < 16) { lens[i++] = sym; continue; }
                    let rep, val = 0;
                    if (sym === 16) { if (!i) throw new Error('the zip\'s data is damaged'); val = lens[i - 1]; rep = 3 + bits(2); }
                    else if (sym === 17) rep = 3 + bits(3);
                    else rep = 11 + bits(7);
                    if (i + rep > lens.length) throw new Error('the zip\'s data is damaged');
                    lens.fill(val, i, i + rep);
                    i += rep;
                }
                lit = build(lens.subarray(0, hlit));
                dist = build(lens.subarray(hlit));
            } else {
                throw new Error('the zip\'s data is damaged');
            }
            for (;;) {
                let sym = decode(lit);
                if (sym < 256) {
                    if (op >= out.length) throw new Error('the zip\'s data is damaged');
                    out[op++] = sym;
                    continue;
                }
                if (sym === 256) break;
                sym -= 257;
                if (sym >= 29) throw new Error('the zip\'s data is damaged');
                const len = LBASE[sym] + bits(LEXT[sym]);
                const ds = decode(dist);
                if (ds >= 30) throw new Error('the zip\'s data is damaged');
                const d = DBASE[ds] + bits(DEXT[ds]);
                if (d > op || op + len > out.length) throw new Error('the zip\'s data is damaged');
                for (let k = 0; k < len; k++, op++) out[op] = out[op - d];
            }
        } while (!last);
        if (op !== out.length) throw new Error('the zip\'s data is damaged');
        return out;
    }

    async function unzipRom(zip) {
        const dv = new DataView(zip.buffer, zip.byteOffset, zip.byteLength);
        let eocd = -1;
        for (let i = zip.length - 22; i >= Math.max(0, zip.length - 22 - 65535); i--) {
            if (dv.getUint32(i, true) === 0x06054b50) { eocd = i; break; }
        }
        if (eocd < 0) throw new Error('That zip can\'t be read.');
        const n = dv.getUint16(eocd + 10, true);
        let at = dv.getUint32(eocd + 16, true);
        const files = [];
        for (let i = 0; i < n && at + 46 <= zip.length && dv.getUint32(at, true) === 0x02014b50; i++) {
            const nameLen = dv.getUint16(at + 28, true);
            files.push({
                method: dv.getUint16(at + 10, true),
                csize: dv.getUint32(at + 20, true),
                size: dv.getUint32(at + 24, true),
                local: dv.getUint32(at + 42, true),
                name: new TextDecoder().decode(zip.subarray(at + 46, at + 46 + nameLen)),
            });
            at += 46 + nameLen + dv.getUint16(at + 30, true) + dv.getUint16(at + 32, true);
        }
        const real = files.filter((f) => !f.name.endsWith('/') && f.size > 0);
        if (!real.length) throw new Error('That zip is empty.');
        const roms = real.filter((f) => /\.(z64|v64|n64|rom|bin)$/i.test(f.name));
        const f = (roms.length ? roms : real).reduce((a, b) => (b.size > a.size ? b : a));
        if (f.size > 64 << 20) throw new Error('That zip\'s largest file is too big for a ROM.');
        if (dv.getUint32(f.local, true) !== 0x04034b50) throw new Error('That zip can\'t be read.');
        const start = f.local + 30 + dv.getUint16(f.local + 26, true) + dv.getUint16(f.local + 28, true);
        const data = zip.subarray(start, start + f.csize);
        appendLog(`[rom] a zip: taking ${f.name} (${f.size} bytes, ${f.method === 0 ? 'stored' : 'deflated'})`);
        if (f.method === 0) return data.slice();
        if (f.method !== 8) throw new Error('That zip is packed a way this page can\'t open (unzip the ROM first).');
        if (typeof DecompressionStream === 'function') {
            try {
                const out = new Uint8Array(await new Response(new Blob([data]).stream().pipeThrough(new DecompressionStream('deflate-raw'))).arrayBuffer());
                if (out.length === f.size) return out;
            } catch (_e) {
                // no 'deflate-raw' here: the small inflate
            }
        }
        appendLog('[rom] unzipping on the page (no DecompressionStream)');
        return inflateRaw(data, f.size);
    }

    async function handleRomFile(file, destName) {
        if (!file || !mod || !mod.FS) return;
        let buf = new Uint8Array(await file.arrayBuffer());
        if (buf.length >= 4 && buf[0] === 0x50 && buf[1] === 0x4b && buf[2] === 0x03 && buf[3] === 0x04) {
            romStatus.className = 'rom-status';
            romStatus.textContent = 'Unzipping the ROM...';
            try {
                buf = await unzipRom(buf);
            } catch (e) {
                const m = (e && e.message) || String(e);
                romStatus.className = 'rom-status err';
                romStatus.textContent = /^[a-z]/.test(m) ? `That zip can't be opened: ${m}.` : m;
                appendLog('[rom] zip: ' + romStatus.textContent);
                return;
            }
        }
        const target = destName || 'ge.z64';
        if (target === 'ge.z64' || target === 'picked.z64') {
            const z64 = normalizeRomToZ64(buf);
            const err = validateGeRom(z64);
            if (err) {
                romStatus.className = 'rom-status err';
                romStatus.textContent = err;
                return;
            }
            mod.FS.writeFile('/data/' + target, z64);
            if (target === 'ge.z64') romReady = true;
        } else {
            mod.FS.writeFile('/data/' + target, buf);
        }
        syncFs(() => {
            appendLog(`[rom] saved /data/${target} to IndexedDB`);
            if (gameStarted && mod._gevrWebOnRomReady) {
                mod._gevrWebOnRomReady();
            } else {
                romReady = checkSavedRom();
                updateRomUi();
            }
        });
    }

    function checkSavedRom() {
        if (!mod || !mod.FS) return false;
        try {
            const st = mod.FS.stat('/data/ge.z64');
            return st && st.size === 12582912;
        } catch (_e) {
            return false;
        }
    }

    // a picture for the FACE page's photos (web_launcher.cpp pcPhotoPickOpen):
    // read here, written to /data/photo-pick for the game; never uploaded
    const photoInput = document.createElement('input');
    photoInput.type = 'file';
    photoInput.accept = 'image/*';
    photoInput.style.display = 'none';
    document.body.appendChild(photoInput);
    window.gevrPhotoPickState = 0;
    photoInput.addEventListener('change', async () => {
        const file = photoInput.files && photoInput.files[0];
        if (!file || !mod || !mod.FS) { window.gevrPhotoPickState = -1; return; }
        try {
            mod.FS.writeFile('/data/photo-pick', new Uint8Array(await file.arrayBuffer()));
            window.gevrPhotoPickState = 1;
        } catch (_e) {
            window.gevrPhotoPickState = -1;
        }
    });
    photoInput.addEventListener('cancel', () => { window.gevrPhotoPickState = -1; });
    // the browser opens it only soon after a click or a key on the page: a pad's press is
    // neither, and the picker never opened, so the game waited on it for good (found in
    // review). -2 tells the game to ask for a click.
    window.gevrOpenPhotoPicker = () => {
        if (navigator.userActivation && !navigator.userActivation.isActive) {
            window.gevrPhotoPickState = -2;
            return;
        }
        window.gevrPhotoPickState = 0;
        photoInput.value = '';
        photoInput.click();
    };

    window.gevrOpenRomPicker = (destName) => {
        pendingPickDest = destName || 'picked.z64';
        romFileInput.value = '';
        romFileInput.click();
    };

    btnPickRom.addEventListener('click', () => {
        pendingPickDest = gameStarted ? 'picked.z64' : 'ge.z64';
        romFileInput.value = '';
        romFileInput.click();
    });
    btnRomBar.addEventListener('click', () => {
        pendingPickDest = gameStarted ? 'picked.z64' : 'ge.z64';
        romFileInput.value = '';
        romFileInput.click();
    });
    romFileInput.addEventListener('change', (e) => {
        const f = e.target.files && e.target.files[0];
        if (f) handleRomFile(f, pendingPickDest);
    });
    // A ROM (or a zip of one) dropped anywhere on the page, as on GE32: the box lights up
    // while a file is dragged over the page. In the game it is the game's pick, as the
    // top bar's ROM is.
    let dragDepth = 0;
    const dragHasFiles = (e) => !!(e.dataTransfer && Array.from(e.dataTransfer.types || []).includes('Files'));
    document.addEventListener('dragenter', (e) => {
        if (!dragHasFiles(e)) return;
        e.preventDefault();
        dragDepth++;
        romDrop.classList.add('dragover');
    });
    document.addEventListener('dragover', (e) => { if (dragHasFiles(e)) e.preventDefault(); });
    document.addEventListener('dragleave', () => {
        if (dragDepth > 0 && --dragDepth === 0) romDrop.classList.remove('dragover');
    });
    document.addEventListener('drop', (e) => {
        e.preventDefault();
        dragDepth = 0;
        romDrop.classList.remove('dragover');
        const f = e.dataTransfer && e.dataTransfer.files && e.dataTransfer.files[0];
        if (f) handleRomFile(f, gameStarted ? 'picked.z64' : 'ge.z64');
    });

    // "Forget my ROM": the saved ROM out of this browser (the game's /data, IndexedDB)
    romForget.addEventListener('click', (e) => {
        e.preventDefault();
        if (!mod || !mod.FS || gameStarted) return;
        for (const name of ['ge.z64', 'picked.z64']) {
            try { mod.FS.unlink('/data/' + name); } catch (_e) {}
        }
        romReady = false;
        syncFs(() => {
            appendLog('[rom] forgot the saved ROM');
            romReady = checkSavedRom();
            updateRomUi();
        });
        updateRomUi();
    });

    // ---- lobbies.goldeneyevr.com Web Client & Quick Play ---------------------
    const lobbyState = {
        code: '',
        ownerToken: '',
        joinId: '',
        joinToken: '',
        ws: null,
        pingTimer: 0,
    };

    function pushLobbyEvent(line) {
        if (window.gevrLobbyEventSeen) window.gevrLobbyEventSeen(line);   // tests
        if (mod && mod.ccall) {
            mod.ccall('gevrWebLobbyPushEvent', null, ['string'], [line]);
        }
    }

    function encodeUrl64(str) {
        return btoa(unescape(encodeURIComponent(str))).replace(/\+/g, '-').replace(/\//g, '_').replace(/=+$/, '');
    }

    function decodeUrl64(b64) {
        const norm = b64.replace(/-/g, '+').replace(/_/g, '/');
        const pad = norm + '='.repeat((4 - (norm.length % 4)) % 4);
        return decodeURIComponent(escape(atob(pad)));
    }

    function cleanField(v) {
        return String(v == null ? '' : v).replace(/[\|\r\n\t]/g, ' ');
    }

    // The lobby service refuses "in_progress" with fewer than 2 players (HTTP 400).
    function effectivePhase(phase, players) {
        return phase === 'in_progress' && players < 2 ? 'warmup' : phase;
    }

    async function lobbyFetch(method, path, body, token) {
        const headers = { Accept: 'application/json' };
        if (body !== undefined) headers['Content-Type'] = 'application/json';
        if (token) headers.Authorization = 'Bearer ' + token;
        const res = await fetch(LOBBY_API + path, {
            method,
            headers,
            body: body !== undefined ? JSON.stringify(body) : undefined,
        });
        const text = await res.text();
        let data = {};
        try { data = text ? JSON.parse(text) : {}; } catch (_e) {}
        if (!res.ok) throw new Error(data.error || `HTTP ${res.status}`);
        return data;
    }

    function closeLobbySocket() {
        if (lobbyState.pingTimer) { clearInterval(lobbyState.pingTimer); lobbyState.pingTimer = 0; }
        if (lobbyState.pollTimer) { clearInterval(lobbyState.pollTimer); lobbyState.pollTimer = 0; }
        if (lobbyState.ws) { try { lobbyState.ws.close(); } catch (_e) {} lobbyState.ws = null; }
        if (lobbyState.seenRequests) lobbyState.seenRequests.clear();
        lobbyState.answerReceived = false;
    }

    async function fetchTurnCreds(code, bodyObj, token) {
        try {
            const turn = await lobbyFetch('POST', `/${encodeURIComponent(code)}/turn`, bodyObj, token);
            return { user: cleanField(turn.username || ''), pass: cleanField(turn.credential || '') };
        } catch (_e) {
            return { user: '', pass: '' };
        }
    }

    async function emitHostPeer(code, token, id, offer) {
        if (!id || !offer) return;
        if (!lobbyState.seenRequests) lobbyState.seenRequests = new Set();
        if (lobbyState.seenRequests.has(id)) return;
        lobbyState.seenRequests.add(id);
        const turn = await fetchTurnCreds(code, {}, token);
        pushLobbyEvent(`HOST_PEER|${cleanField(id)}|${encodeUrl64(offer)}|${turn.user}|${turn.pass}`);
    }

    function startHostPolling(code, token) {
        if (lobbyState.pollTimer) clearInterval(lobbyState.pollTimer);
        lobbyState.pollTimer = setInterval(async () => {
            if (lobbyState.code !== code || lobbyState.ownerToken !== token) return;
            try {
                const reqs = await lobbyFetch('GET', `/${encodeURIComponent(code)}/joins`, undefined, token);
                for (const r of (reqs.requests || [])) {
                    await emitHostPeer(code, token, r.id, r.offer);
                }
            } catch (_e) {}
            const now = Date.now();
            if (!lobbyState.lastHeartbeat || now - lobbyState.lastHeartbeat >= 15000) {
                lobbyState.lastHeartbeat = now;
                const players = lobbyState.players || 1;
                lobbyFetch('PUT', `/${encodeURIComponent(code)}`, {
                    transport: 'webrtc',   // a tab elected host by a migration says it: native rejoins come over WebRTC
                    players,
                    open: lobbyState.open !== false,
                    phase: effectivePhase(lobbyState.phase || 'waiting', players),
                    maxPlayers: lobbyState.maxPlayers || 8,
                    ...(lobbyState.name ? { name: lobbyState.name } : {}),
                }, token).catch(() => {});
            }
        }, 3000);
    }

    function startAnswerPolling(code, joinId, joinToken) {
        if (lobbyState.pollTimer) clearInterval(lobbyState.pollTimer);
        lobbyState.answerReceived = false;
        lobbyState.pollTimer = setInterval(async () => {
            if (lobbyState.answerReceived || lobbyState.code !== code || lobbyState.joinId !== joinId) return;
            try {
                const data = await lobbyFetch('GET', `/${encodeURIComponent(code)}/joins/${encodeURIComponent(joinId)}/answer`, undefined, joinToken);
                if (data && data.answer) {
                    lobbyState.answerReceived = true;
                    clearInterval(lobbyState.pollTimer);
                    lobbyState.pollTimer = 0;
                    pushLobbyEvent(`ANSWER|${cleanField(joinId)}|${encodeUrl64(data.answer)}`);
                }
            } catch (_e) {}
        }, 1000);
    }

    // The socket opens with a one-use ticket (POST /socket-ticket, 60 s), never the owner
    // token in the URL: request logs keep URLs. A fresh ticket for every connect.
    async function openHostSocket(code, token) {
        closeLobbySocket();
        startHostPolling(code, token);
        let ticket = '';
        try {
            ticket = (await lobbyFetch('POST', `/${encodeURIComponent(code)}/socket-ticket`, {}, token)).ticket || '';
        } catch (_e) {}
        // No ticket (an older Worker), or the lobby changed meanwhile: polling carries on.
        if (!ticket || lobbyState.code !== code || lobbyState.ownerToken !== token) return;
        try {
            const ws = new WebSocket(`${LOBBY_WS}/${encodeURIComponent(code)}/socket?ticket=${encodeURIComponent(ticket)}`);
            lobbyState.ws = ws;
            ws.onopen = () => {
                lobbyState.pingTimer = setInterval(() => {
                    if (ws.readyState === WebSocket.OPEN) ws.send('ping');
                }, 30000);
            };
            ws.onmessage = (ev) => {
                if (typeof ev.data !== 'string' || ev.data === 'pong') return;
                try {
                    const msg = JSON.parse(ev.data);
                    if ((msg.type === 'request' || msg.type === 'peer') && msg.id && msg.offer) {
                        emitHostPeer(code, token, msg.id, msg.offer);
                    }
                } catch (_e) {}
            };
            ws.onclose = () => {
                if (lobbyState.ws === ws) {
                    if (lobbyState.pingTimer) { clearInterval(lobbyState.pingTimer); lobbyState.pingTimer = 0; }
                    lobbyState.ws = null;
                }
            };
        } catch (_e) {}
    }

    // ---- Clipboard helper for "Copy Invite Link" -----------------------------
    window.gevrCopyText = (text) => {
        if (!text) return;
        if (navigator.clipboard && navigator.clipboard.writeText) {
            navigator.clipboard.writeText(text).catch(() => {});
        } else {
            const ta = document.createElement('textarea');
            ta.value = text;
            ta.style.position = 'fixed';
            ta.style.opacity = '0';
            document.body.appendChild(ta);
            ta.select();
            try { document.execCommand('copy'); } catch (_e) {}
            document.body.removeChild(ta);
        }
    };

    // One command at a time, in order, as the Quest's and the PC's lobby clients run them
    // on one thread: a cancel's stop or leave runs after the join it cancels. A join's or
    // Quick Play's answer that comes after a newer join, Quick Play, create, resume, stop or
    // leave was asked for is dropped: the game would take it for the newer one's.
    let lobbyChain = Promise.resolve();
    let lobbyAsk = 0;
    window.gevrLobbyCommand = (raw) => {
        if (/^(join|quickplay|create|resume|stop|leave)(\||$)/.test(String(raw || ''))) lobbyAsk++;
        const ask = lobbyAsk;
        lobbyChain = lobbyChain.then(() => lobbyCommand(raw, ask));
        return lobbyChain;
    };
    async function lobbyCommand(raw, ask) {
        const f = String(raw || '').split('|');
        const cmd = f[0];
        const answer = (line) => { if (ask === lobbyAsk) pushLobbyEvent(line); };
        try {
            if (cmd === 'list') {
                const qs = new URLSearchParams();
                if (f[1]) qs.set('version', f[1]);
                if (f[2]) qs.set('inputClass', f[2]);
                if (f[3]) qs.set('hideFlat', f[3]);
                const data = await lobbyFetch('GET', '?' + qs.toString());
                pushLobbyEvent('LIST_BEGIN');
                for (const l of (data.lobbies || [])) {
                    pushLobbyEvent([
                        'LOBBY', cleanField(l.code), cleanField(l.name), l.stage || 0, l.weapons || 0,
                        l.players || 0, l.maxPlayers || 8, cleanField(l.phase || 'waiting'),
                        l.flatPlayers == null ? -1 : l.flatPlayers, l.vrOnly ? 1 : 0,
                        l.campaign || 0, l.dedicated ? 1 : 0, l.handReloadOnly ? 1 : 0,
                        l.buttonPlayers == null ? -1 : l.buttonPlayers,
                        l.allowSpectators == null ? -1 : l.allowSpectators ? 1 : 0,
                        l.scenario == null ? -1 : l.scenario,
                    ].join('|'));
                }
                pushLobbyEvent('LIST_END');
            } else if (cmd === 'create') {
                closeLobbySocket();
                const payload = {
                    visibility: f[1] || 'public',
                    name: f[2] || 'Web Lobby',
                    version: Number(f[3]) || NET_VERSION,
                    stage: Number(f[4]) || 0,
                    weapons: Number(f[5]) || 0,
                    maxPlayers: Number(f[6]) || 8,
                    vrOnly: f[7] === '1',
                    campaign: Number(f[8]) || 0,
                    transport: 'webrtc',
                };
                const data = await lobbyFetch('POST', '', payload);
                lobbyState.code = data.code || '';
                lobbyState.ownerToken = data.ownerToken || '';
                lobbyState.name = payload.name;
                lobbyState.maxPlayers = payload.maxPlayers;
                lobbyState.players = 1;
                lobbyState.phase = 'waiting';
                lobbyState.open = true;
                lobbyState.match = null;   // the last game's mode and map: this one's come with its 'match'
                lobbyState.lastHeartbeat = Date.now();
                pushLobbyEvent(`CREATED|${cleanField(lobbyState.code)}|${cleanField(lobbyState.ownerToken)}`);
                if (lobbyState.code && lobbyState.ownerToken) openHostSocket(lobbyState.code, lobbyState.ownerToken);
            } else if (cmd === 'resume') {
                // resume|code|ownerToken|maxPlayers|phase|players[|name[|transport]]: a host migration
                // elected this tab (vr_menus.cpp gevrLobbyGameTick). The lobby goes on under the
                // owner token the old host handed over, as pc_lobby.cpp and LobbyClient.java
                // take it: heartbeats, the host's socket and its join requests from here, so the
                // others' rejoins reach this tab
                if (f.length < 6 || f.length > 8) return;
                closeLobbySocket();
                lobbyState.code = f[1] || '';
                lobbyState.ownerToken = f[2] || '';
                lobbyState.name = f.length >= 7 ? f[6] : '';
                lobbyState.maxPlayers = Number(f[3]) || 8;
                lobbyState.phase = f[4] || 'waiting';
                lobbyState.players = Number(f[5]) || 1;
                lobbyState.open = lobbyState.players < lobbyState.maxPlayers;
                lobbyState.joinId = '';
                lobbyState.joinToken = '';
                lobbyState.match = null;
                lobbyState.allowSpectators = undefined;   // the next refresh says them again
                pushLobbyEvent(`CREATED|${cleanField(lobbyState.code)}|${cleanField(lobbyState.ownerToken)}`);
                if (!lobbyState.code || !lobbyState.ownerToken) return;
                openHostSocket(lobbyState.code, lobbyState.ownerToken);
                // the first heartbeat now (the PC's and the Quest's are due at once): a rejoin
                // before it is refused and asked again. A refusal waits for the next, as the
                // polling's own heartbeats do (the game's refresh follows with the count)
                lobbyState.lastHeartbeat = Date.now();
                await lobbyFetch('PUT', `/${encodeURIComponent(lobbyState.code)}`, {
                    transport: 'webrtc',
                    players: lobbyState.players,
                    open: lobbyState.open,
                    phase: effectivePhase(lobbyState.phase, lobbyState.players),
                    maxPlayers: lobbyState.maxPlayers,
                    ...(lobbyState.name ? { name: lobbyState.name } : {}),
                }, lobbyState.ownerToken).catch(() => {});
            } else if (cmd === 'join') {
                closeLobbySocket();
                const code = (f[1] || '').trim().toUpperCase();
                // A host on a build without WebRTC (before 0.5.34) can't take a browser player:
                // say so, rather than time out finding a connection. A failed look-up joins anyway.
                try {
                    const info = await lobbyFetch('GET', `/${encodeURIComponent(code)}?version=${Number(f[2]) || NET_VERSION}`);
                    if (info && info.transport === 'juice') {
                        answer('ERROR|This game\'s host is on an older version that browser players can\'t join');
                        return;
                    }
                } catch (_e) {}
                const data = await lobbyFetch('POST', `/${encodeURIComponent(code)}/joins`, {
                    version: Number(f[2]) || NET_VERSION,
                    inputClass: f[3] ? Number(f[3]) : 1,
                    transport: 'webrtc',
                });
                lobbyState.code = code;
                lobbyState.joinId = data.id || data.joinId || '';
                lobbyState.joinToken = data.joinToken || '';
                const turn = await fetchTurnCreds(code, { id: lobbyState.joinId }, lobbyState.joinToken);
                // the code last (pc_lobby.cpp's too): the game takes only its own join's
                answer(`JOINED|${cleanField(lobbyState.joinId)}|${turn.user}|${turn.pass}|webrtc|${cleanField(code)}`);
            } else if (cmd === 'quickplay') {
                // quickplay|version|inputClass|hideFlat|campaign
                const version = Number(f[1]) || NET_VERSION;
                const inputClass = f[2] ? Number(f[2]) : 1;
                const hideFlat = f[3] === '1';
                const campaign = Number(f[4]) || 0;
                let matched = false;
                try {
                    const data = await lobbyFetch('POST', '/quickplay', {
                        version, inputClass, hideFlat, campaign, transport: 'webrtc',
                    });
                    if (data.action === 'join' && data.code) {
                        answer(`QUICKPLAY_JOIN|${cleanField(data.code)}|${cleanField(data.name || '')}`);
                        matched = true;
                    } else if (data.action === 'host') {
                        answer('QUICKPLAY_HOST');
                        matched = true;
                    }
                } catch (_e) {
                    // Fallback to GET /v1/lobbies client-side matching if /quickplay is not deployed yet
                }
                if (!matched) {
                    const qs = new URLSearchParams({ version: String(version), inputClass: String(inputClass) });
                    if (hideFlat) qs.set('hideFlat', '1');
                    const data = await lobbyFetch('GET', '?' + qs.toString());
                    let best = null;
                    let bestScore = -1;
                    for (const l of (data.lobbies || [])) {
                        const players = Number(l.players) || 0;
                        const maxP = Number(l.maxPlayers) || 0;
                        const camp = Number(l.campaign) || 0;
                        if (!l.code || maxP <= 0 || players >= maxP || camp !== campaign || l.vrOnly) continue;
                        const score = players * 100 + (l.dedicated ? 25 : 0) + (l.phase === 'warmup' || l.phase === 'lobby' ? 10 : 0);
                        if (score > bestScore) { bestScore = score; best = l; }
                    }
                    if (best) answer(`QUICKPLAY_JOIN|${cleanField(best.code)}|${cleanField(best.name || '')}`);
                    else answer('QUICKPLAY_HOST');
                }
            } else if (cmd === 'offer' && lobbyState.code && lobbyState.joinId) {
                const sdp = decodeUrl64(f[1] || '');
                await lobbyFetch('PUT', `/${encodeURIComponent(lobbyState.code)}/joins/${encodeURIComponent(lobbyState.joinId)}/offer`,
                    { sdp, transport: 'webrtc' }, lobbyState.joinToken);
                startAnswerPolling(lobbyState.code, lobbyState.joinId, lobbyState.joinToken);
            } else if (cmd === 'answer' && lobbyState.code && lobbyState.ownerToken) {
                const peerId = f[1] || '';
                const sdp = decodeUrl64(f[2] || '');
                await lobbyFetch('PUT', `/${encodeURIComponent(lobbyState.code)}/joins/${encodeURIComponent(peerId)}/answer`,
                    { sdp }, lobbyState.ownerToken);
            } else if (cmd === 'spectators') {
                // the host's "Allow spectators": with the next heartbeat (refresh, phase)
                lobbyState.allowSpectators = f[1] === '1';
            } else if (cmd === 'match') {
                // the game as it is now: with the next heartbeat (refresh, phase), for the list's mode and map
                lobbyState.match = { stage: Number(f[1]) || 0, weapons: Number(f[2]) || 0, scenario: Number(f[3]) || 0 };
            } else if (cmd === 'refresh' && lobbyState.code && lobbyState.ownerToken) {
                lobbyState.players = Number(f[1]) || 1;
                lobbyState.open = f[2] !== '0';
                if (f[3]) lobbyState.maxPlayers = Number(f[3]) || lobbyState.maxPlayers;
                lobbyState.lastHeartbeat = Date.now();
                await lobbyFetch('PUT', `/${encodeURIComponent(lobbyState.code)}`, {
                    transport: 'webrtc',
                    players: lobbyState.players,
                    open: lobbyState.open,
                    phase: effectivePhase(lobbyState.phase || 'waiting', lobbyState.players),
                    maxPlayers: lobbyState.maxPlayers || 8,
                    ...(lobbyState.name ? { name: lobbyState.name } : {}),
                    allowSpectators: lobbyState.allowSpectators,   // left out until the host says it
                    ...(lobbyState.match || {}),
                }, lobbyState.ownerToken);
            } else if (cmd === 'phase' && lobbyState.code && lobbyState.ownerToken) {
                lobbyState.phase = f[1] || 'warmup';
                lobbyState.players = Number(f[2]) || 1;
                lobbyState.open = lobbyState.players < (lobbyState.maxPlayers || 8);
                lobbyState.lastHeartbeat = Date.now();
                await lobbyFetch('PUT', `/${encodeURIComponent(lobbyState.code)}`, {
                    transport: 'webrtc',
                    phase: effectivePhase(lobbyState.phase, lobbyState.players),
                    players: lobbyState.players,
                    open: lobbyState.open,
                    maxPlayers: lobbyState.maxPlayers || 8,
                    ...(lobbyState.name ? { name: lobbyState.name } : {}),
                    allowSpectators: lobbyState.allowSpectators,
                    ...(lobbyState.match || {}),
                }, lobbyState.ownerToken);
            } else if (cmd === 'stop' || cmd === 'leave') {
                const code = lobbyState.code;
                const tok = lobbyState.ownerToken;
                closeLobbySocket();
                lobbyState.code = '';
                lobbyState.ownerToken = '';
                lobbyState.joinId = '';
                lobbyState.joinToken = '';
                if (cmd === 'stop' && code && tok) {
                    lobbyFetch('DELETE', `/${encodeURIComponent(code)}`, undefined, tok).catch(() => {});
                }
            }
        } catch (err) {
            (cmd === 'join' || cmd === 'quickplay' ? answer : pushLobbyEvent)('ERROR|' + cleanField(err.message || String(err)));
        }
    }

    // ---- Phones and tablets -------------------------------------------------
    // The game draws its own touch controls (port/flat/window/flat_touch.cpp, the phone
    // apps' overlay) and asks the same question itself. Here: the page around it. A
    // finger never reaches the canvas as a click (SDL takes the touch), so the audio
    // wakes on any touch; iOS pauses it for a call or another app and wants a touch to
    // bring it back. ?touch=1 makes a desktop browser act as a phone's page (tests).
    const touchDevice = urlParams.get('touch') === '1'
        || (window.matchMedia && matchMedia('(pointer: coarse)').matches && 'ontouchstart' in window);
    const iOS = /iPhone|iPad|iPod/.test(navigator.userAgent) || (navigator.platform === 'MacIntel' && navigator.maxTouchPoints > 1);
    const homeScreenApp = (window.matchMedia && matchMedia('(display-mode: standalone)').matches) || navigator.standalone === true;
    if (touchDevice) {
        document.body.classList.add('touch');
        padUI();   // "Controller: touch controls (or pair a Bluetooth controller)"
    }
    for (const ev of ['pointerdown', 'touchend', 'keydown']) {
        document.addEventListener(ev, () => {
            if (audioCtx && audioCtx.state !== 'running') audioCtx.resume().catch(() => {});
        }, true);
    }
    if (touchDevice) {
        // no page scroll, pull-to-refresh or pinch zoom under the game
        document.addEventListener('touchmove', (e) => { if (gameStarted) e.preventDefault(); }, { passive: false });
        document.addEventListener('gesturestart', (e) => e.preventDefault());
    }

    // ---- The phone's keyboard for the game's text boxes ---------------------------------
    // A browser shows no keyboard for SDL's text input. While the game wants text (input.c
    // inputKeyboardShow: the Online folder's code, a panel's name or search box) a hidden
    // field has the focus, which brings the phone's keyboard up, and what it types goes to
    // the game as SDL's keys and text would (gevrWebType). iOS shows the keyboard only for
    // a focus inside a touch, and the game opens its box a frame after the tap that asked
    // for it, so a touch while the game wants text focuses the field. A desktop keeps SDL's.
    const kbd = document.createElement('input');
    kbd.type = 'text';
    kbd.id = 'gevr-keyboard';
    for (const [k, v] of [['autocomplete', 'off'], ['autocorrect', 'off'], ['autocapitalize', 'off'],
                          ['spellcheck', 'false'], ['enterkeyhint', 'done'], ['aria-hidden', 'true']]) {
        kbd.setAttribute(k, v);
    }
    // 16px: iOS zooms the page into a smaller field; off screen but focusable
    kbd.style.cssText = 'position:fixed;left:0;bottom:0;width:1px;height:1px;opacity:0;font-size:16px;border:0;padding:0;';
    document.body.appendChild(kbd);
    let kbdWanted = false, kbdSent = '';

    // the field's whole value too: the game's own box takes that (web_host.c gevrWebType)
    function kbdType(text, backspaces, key) {
        if (mod && mod.ccall) {
            mod.ccall('gevrWebType', null, ['string', 'number', 'number', 'string'], [text, backspaces, key, kbd.value]);
        }
    }
    function kbdFocus() {
        if (document.activeElement !== kbd) kbd.focus({ preventScroll: true });
    }
    window.gevrKeyboard = (on, text) => {
        if (!touchDevice) return;
        kbdWanted = !!on;
        if (kbdWanted) {
            kbd.value = kbdSent = text || '';
            kbdFocus();
        } else if (document.activeElement === kbd) {
            kbd.blur();
        }
    };
    window.gevrKeyboardShown = () => kbdWanted && document.activeElement === kbd;   // tests
    document.addEventListener('touchend', () => { if (kbdWanted) kbdFocus(); }, true);
    // what changed since the last send: Backspace for what went, then what came (a word the
    // keyboard corrected, a composition finished: one diff)
    function kbdSync() {
        const v = kbd.value;
        let same = 0;
        while (same < v.length && same < kbdSent.length && v[same] === kbdSent[same]) same++;
        const back = kbdSent.length - same, add = v.slice(same);
        kbdSent = v;
        if (back || add) kbdType(add, back, 0);
    }
    kbd.addEventListener('input', (e) => { if (!e.isComposing) kbdSync(); });
    kbd.addEventListener('compositionend', kbdSync);
    // the field's keys are its own: SDL's listeners on the window would type them twice
    for (const ev of ['keydown', 'keypress', 'keyup']) {
        kbd.addEventListener(ev, (e) => {
            e.stopPropagation();
            if (ev !== 'keydown') return;
            if (e.key === 'Enter') { e.preventDefault(); kbdSync(); kbdType('', 0, 1); }
            else if (e.key === 'Escape') { e.preventDefault(); kbdType('', 0, 2); }
            else if (e.key === 'Backspace' && kbd.value === '') kbdType('', 1, 0);   // past what the field holds
        });
    }
    // Full screen where the browser has it for a page (Android: on PLAY, held sideways).
    function phoneFullScreen() {
        if (!touchDevice || iOS) return;
        const el = document.documentElement;
        if (!el.requestFullscreen) return;
        el.requestFullscreen({ navigationUI: 'hide' }).then(() => {
            if (screen.orientation && screen.orientation.lock) screen.orientation.lock('landscape').catch(() => {});
        }).catch(() => {});
    }

    // The card's "Full screen (no browser bar)", as GE32's: Safari has no full screen for a
    // page, but the page on the Home Screen opens full screen, so an iPhone or iPad gets the
    // steps; Android gets the browser's own install prompt once it offers one (the site's
    // manifest asks for full screen, sideways), else plain full screen.
    const btnHome = document.getElementById('btn-home');
    const howFull = document.getElementById('how-full');
    let installPrompt = null;
    if (iOS && !homeScreenApp) document.body.classList.add('canfull');
    window.addEventListener('beforeinstallprompt', (e) => {
        e.preventDefault();
        installPrompt = e;
        if (touchDevice && !homeScreenApp) document.body.classList.add('canfull');
        appendLog('[web] the browser offers to install the page');
    });
    window.addEventListener('appinstalled', () => { installPrompt = null; document.body.classList.remove('canfull'); });
    btnHome.addEventListener('click', () => {
        if (installPrompt) {
            const p = installPrompt;
            installPrompt = null;   // one prompt per event
            p.prompt();
            if (p.userChoice) p.userChoice.then((c) => appendLog('[web] install: ' + c.outcome)).catch(() => {});
            return;
        }
        if (iOS) howFull.classList.add('on');
        else phoneFullScreen();
    });
    document.getElementById('how-close').addEventListener('click', () => howFull.classList.remove('on'));

    // ---- A phone held upright: the game turned sideways ---------------------------
    // The game is landscape. Upright, the stage is turned a quarter (style.css), as GE32
    // does, rather than asking for the phone to be turned. The page's real size (iOS's
    // 100vh counts the hidden address bar) and the screen's safe area (the notch, the home
    // bar) go to CSS: the stage keeps the game, its touch controls included, clear of them,
    // the insets turned with the stage.
    const safeProbe = document.createElement('div');
    safeProbe.id = 'safe-probe';
    safeProbe.style.cssText = 'position:fixed;visibility:hidden;pointer-events:none;padding:env(safe-area-inset-top) env(safe-area-inset-right) env(safe-area-inset-bottom) env(safe-area-inset-left)';
    document.body.appendChild(safeProbe);
    const turned = () => document.body.classList.contains('portrait') && gameStarted;
    function fit() {
        const w = window.innerWidth, h = window.innerHeight;
        const root = document.documentElement.style;
        root.setProperty('--vw', w + 'px');
        root.setProperty('--vh', h + 'px');
        document.body.classList.toggle('portrait', touchDevice && h > w);
        const cs = getComputedStyle(safeProbe), px = (k) => (parseFloat(cs[k]) || 0) + 'px';
        const t = px('paddingTop'), r = px('paddingRight'), b = px('paddingBottom'), l = px('paddingLeft');
        const ins = touchDevice && h > w ? [r, b, l, t] : [t, r, b, l];   // the stage's top right bottom left
        ['--safe-t', '--safe-r', '--safe-b', '--safe-l'].forEach((k, i) => root.setProperty(k, ins[i]));
    }
    window.gevrFit = fit;   // tests: after a stand-in safe area
    fit();
    window.addEventListener('resize', fit);
    window.addEventListener('orientationchange', () => setTimeout(fit, 250));
    // The game sizes its picture, and SDL measures a touch, from the canvas's box on the
    // screen; turned, that box is the wrong way round: the canvas's own (landscape) size,
    // from where the box starts.
    const canvasBox = canvas.getBoundingClientRect.bind(canvas);
    canvas.getBoundingClientRect = () => {
        const r = canvasBox();
        if (!turned()) return r;
        const w = canvas.clientWidth, h = canvas.clientHeight;
        return { left: r.left, top: r.top, x: r.left, y: r.top, width: w, height: h, right: r.left + w, bottom: r.top + h };
    };
    // A touch on the turned canvas: the same touch in the canvas's own coordinates, given
    // to SDL as a copy of the event (SDL reads where each touch is from the box above). A
    // touch at screen (x, y) is at (y - top, right - x) on the turned stage.
    const turnedCopy = new WeakSet();
    const turnTouches = (list, r) => Array.from(list || [], (t) => {
        const x = r.left + (t.clientY - r.top), y = r.top + (r.right - t.clientX);
        return { identifier: t.identifier, target: canvas, clientX: x, clientY: y, pageX: x, pageY: y, screenX: x, screenY: y,
                 force: t.force, radiusX: t.radiusY, radiusY: t.radiusX };
    });
    for (const type of ['touchstart', 'touchmove', 'touchend', 'touchcancel']) {
        window.addEventListener(type, (e) => {
            if (turnedCopy.has(e) || e.target !== canvas || !turned()) return;
            e.stopImmediatePropagation();
            if (e.cancelable) e.preventDefault();   // no scroll, zoom or made-up mouse
            const r = canvasBox();
            const copy = new Event(type, { bubbles: true, cancelable: true });
            Object.defineProperties(copy, {
                touches: { value: turnTouches(e.touches, r) },
                changedTouches: { value: turnTouches(e.changedTouches, r) },
                targetTouches: { value: turnTouches(e.targetTouches, r) },
                ctrlKey: { value: e.ctrlKey }, shiftKey: { value: e.shiftKey }, altKey: { value: e.altKey }, metaKey: { value: e.metaKey },
            });
            turnedCopy.add(copy);
            canvas.dispatchEvent(copy);   // in this touch's own handler: iOS's keyboard and audio still count it
        }, { capture: true, passive: false });
    }

    // ---- Launch game ---------------------------------------------------------
    // PLAY: the game, at its title. A link's code goes with it, and the game opens that
    // lobby once it is up (as a join by code in its Online folder).
    async function launchGame() {
        if (gameStarted || !mod || !romReady) return;
        unlockAudioSync();
        phoneFullScreen();
        gameStarted = true;
        document.body.classList.add('playing');
        overlay.classList.add('hidden');
        fit();
        appendLog(`[web] ${window.innerWidth}x${window.innerHeight}${turned() ? ', upright: the game turned sideways' : ''}`);
        btnFullscreen.before(padSelect);   // the picker comes along, beside Fullscreen

        if (initialJoinCode) {
            mod.ccall('gevrWebSetJoinCode', null, ['string'], [initialJoinCode]);
        } else if (initialWatchCode) {
            mod.ccall('gevrWebSetWatchCode', null, ['string'], [initialWatchCode]);
        }
        // the link's code is the game's now: a restart's reload (a match left, web_launcher.cpp
        // gevr_js_restart_page) must not offer it again. The other parameters stay (?env=).
        if (urlParams.has('join') || urlParams.has('watch')) {
            const kept = new URL(location.href);
            kept.searchParams.delete('join');
            kept.searchParams.delete('watch');
            try { history.replaceState(history.state, '', kept.href); } catch (_e) {}
        }

        appendLog('[web] calling main([])');
        watchStall();
        mod.callMain([]);
        await attachAudioWorklet();
        canvas.focus();
    }

    btnPlay.addEventListener('click', () => launchGame());
    btnLog.addEventListener('click', () => showLog(!logPanel.classList.contains('open')));
    btnFullscreen.addEventListener('click', () => {
        if (!document.fullscreenElement) {
            document.getElementById('stage').requestFullscreen().catch(() => {});
        } else {
            document.exitFullscreen().catch(() => {});
        }
    });

    // ---- Browser support -----------------------------------------------------
    // Two builds of the same game (CMakeLists.txt, GEVR_WEB_COMPAT): gevr.js is wasm64 with
    // 64-bit memory; gevr-compat.js is the same wasm64 code lowered to 32-bit memory
    // (MEMORY64=2) for engines without Memory64, which is Safari (every iPhone and iPad
    // browser is WebKit). The module below declares one 64-bit memory (limits flag 0x04).
    // By feature, not user agent; ?compat=1 forces the 32-bit build (tests on Chrome).
    function hasMemory64() {
        const m64 = new Uint8Array([0x00, 0x61, 0x73, 0x6d, 0x01, 0x00, 0x00, 0x00, 0x05, 0x03, 0x01, 0x04, 0x00]);
        try { return WebAssembly.validate(m64); } catch (_e) { return false; }
    }
    const GAME_SCRIPT = hasMemory64() && urlParams.get('compat') !== '1' ? 'gevr.js' : 'gevr-compat.js';

    function browserSupport() {
        const missing = [];
        if (typeof WebAssembly !== 'object') missing.push('WebAssembly');
        if (typeof SharedArrayBuffer === 'undefined' || !self.crossOriginIsolated) missing.push('SharedArrayBuffer (cross-origin isolation)');
        if (!document.createElement('canvas').getContext('webgl2')) missing.push('WebGL2');
        return missing;
    }

    function loadGameScript() {
        return new Promise((resolve, reject) => {
            const s = document.createElement('script');
            s.src = GAME_SCRIPT;
            s.onload = resolve;
            s.onerror = () => reject(new Error(GAME_SCRIPT + ' failed to load'));
            document.body.appendChild(s);
        });
    }

    // In place of the ROM picker and PLAY: what is missing and where to play instead.
    function showUnsupported(missing) {
        romDrop.style.display = 'none';
        isoWarning.style.display = 'none';
        const actions = btnPlay.closest('.action-row');
        if (actions) actions.style.display = 'none';
        const note = document.createElement('div');
        note.className = 'warn-banner';
        note.style.display = 'block';
        const lead = document.createElement('p');
        lead.textContent = `This browser can't run GoldenEye VR yet (missing: ${missing.join(', ')}).`;
        const where = document.createElement('p');
        where.append('Play in a recent Chrome, Edge, Firefox or Safari, or use the app: ');
        const link = document.createElement('a');
        link.href = 'https://goldeneyevr.com/#platforms';
        link.textContent = 'goldeneyevr.com/#platforms';
        where.append(link, '.');
        note.append(lead, where);
        romDrop.parentNode.insertBefore(note, romDrop);
        appendLog('[web] unsupported browser, missing: ' + missing.join(', '));
    }

    // ---- Bootstrap Emscripten module + IDBFS ---------------------------------
    async function boot() {
        const missing = browserSupport();
        if (missing.length) {
            showUnsupported(missing);
            return;   // never start the module: it would fail with a raw compile error
        }
        appendLog('[web] loading ' + GAME_SCRIPT);
        try { await loadGameScript(); } catch (_e) {}
        if (typeof createGevrModule !== 'function') {
            romStatus.className = 'rom-status err';
            romStatus.textContent = 'The game files failed to load. Reload the page to try again.';
            return;
        }
        mod = await createGevrModule({
            noInitialRun: true,
            canvas,
            // ?env=GEVR_NAME=value, on a local page only (as ?lobby=): a test's stand-ins,
            // a fake Google for the sync (GEVR_GOOGLE_OAUTH_URL, GEVR_GOOGLE_API_URL). Set
            // before the module's start, which reads the environment once.
            preRun: [(m) => {
                if (!LOCAL_PAGE) return;
                for (const kv of urlParams.getAll('env')) {
                    const at = kv.indexOf('=');
                    const key = at > 0 ? kv.slice(0, at) : '';
                    if (/^GEVR_[A-Z0-9_]+$/.test(key)) m.ENV[key] = kv.slice(at + 1);
                }
            }],
            print: (t) => appendLog(t),
            printErr: (t) => appendLog('[err] ' + t),
            onAbort: (what) => stopGame(what),
        });
        window.GevrRtc.bindModule(mod);

        try { mod.FS.mkdir('/data'); } catch (_e) {}
        mod.FS.mount(mod.IDBFS, {}, '/data');
        await new Promise((resolve) => {
            mod.FS.syncfs(true, (err) => {
                if (err) appendLog('[idbfs] hydrate error: ' + err);
                resolve();
            });
        });

        // tests (a local page only): the game's files, as IndexedDB gave them, to seed and read
        if (LOCAL_PAGE) window.gevrTestFs = mod.FS;

        romReady = checkSavedRom();
        updateRomUi();

        if (initialJoinCode) appendLog(`[web] invite link (?join=${initialJoinCode}): PLAY joins that game`);
        else if (initialWatchCode) appendLog(`[web] spectator link (?watch=${initialWatchCode}): PLAY watches that game`);
    }

    boot().catch((e) => {
        romStatus.className = 'rom-status err';
        romStatus.textContent = 'Failed to initialize WASM: ' + e;
        appendLog('[fatal] ' + e);
    });
})();
