// GoldenEye VR — Browser WebRTC DataChannel transport for ENet virtual transport
// (port/web/web_net_rtc.cpp). Uses unreliable, unordered DataChannels over
// Cloudflare STUN/TURN credentials issued by lobbies.goldeneyevr.com.
(function () {
    const peers = new Map();
    let wasmMod = null;

    function buildIceServers(turnUser, turnPass) {
        const servers = [{ urls: 'stun:stun.cloudflare.com:3478' }];
        if (turnUser && turnPass) {
            servers.push({
                urls: [
                    'turn:turn.cloudflare.com:3478?transport=udp',
                    'turn:turn.cloudflare.com:3478?transport=tcp',
                    'turns:turn.cloudflare.com:443?transport=tcp',
                ],
                username: turnUser,
                credential: turnPass,
            });
        }
        return servers;
    }

    function pushState(id, state) {
        if (!wasmMod) return;
        wasmMod.ccall('gevrWebNetState', null, ['string', 'number'], [id, state]);
    }

    function pushSdp(id, sdp) {
        if (!wasmMod || !sdp) return;
        const hasRelay = sdp.indexOf(' typ relay') !== -1 ? 1 : 0;
        const hasReflexive = sdp.indexOf(' typ srflx') !== -1 ? 1 : 0;
        wasmMod.ccall('gevrWebNetSdp', null, ['string', 'string', 'number', 'number'], [
            id, sdp, hasRelay, hasReflexive,
        ]);
    }

    function attachChannel(id, entry, dc) {
        entry.dc = dc;
        dc.binaryType = 'arraybuffer';
        dc.onopen = () => {
            pushState(id, 1);
        };
        dc.onclose = () => {
            pushState(id, 2);
        };
        dc.onerror = () => {
            pushState(id, 2);
        };
        dc.onmessage = (ev) => {
            if (!wasmMod || !(ev.data instanceof ArrayBuffer)) return;
            const bytes = new Uint8Array(ev.data);
            if (!bytes.length) return;
            const ptr = wasmMod._malloc ? wasmMod._malloc(bytes.length) : 0;   // (its wrapper takes and returns Numbers)
            const off = Number(ptr);
            if (!off) return;
            try {
                wasmMod.HEAPU8.set(bytes, off);
                // wasm64: _malloc's wrapper returns a Number; the export has no wrapper and
                // takes its pointer as a BigInt, which ccall makes only for a 'pointer' type
                wasmMod.ccall('gevrWebNetPush', null, ['string', 'pointer', 'number'], [id, ptr, bytes.length]);
            } finally {
                wasmMod._free(ptr);
            }
        };
    }

    function waitIceGathering(pc, id, entry) {
        let published = false;
        const finish = () => {
            if (published || entry.closed) return;
            published = true;
            if (entry.gatherTimer) {
                clearTimeout(entry.gatherTimer);
                entry.gatherTimer = 0;
            }
            if (pc.localDescription && pc.localDescription.sdp) {
                pushSdp(id, pc.localDescription.sdp);
            }
        };
        pc.onicegatheringstatechange = () => {
            if (pc.iceGatheringState === 'complete') finish();
        };
        // No trickle ICE: the description carries what is gathered, so gathering's end
        // is waited for, but not at any price (a relay port that never answers is
        // retried for a long time). A relay is a sure path: a short grace after the
        // first one, as the native side does (net_ice.cpp gatherReady).
        let relayTimer = 0;
        pc.onicecandidate = (ev) => {
            if (!ev.candidate) { finish(); return; }
            if (!relayTimer && / typ relay/.test(ev.candidate.candidate || '')) relayTimer = setTimeout(finish, 300);
        };
        entry.gatherTimer = setTimeout(finish, 3000);
    }

    function createPeerEntry(id, turnUser, turnPass) {
        closePeer(id);
        const pc = new RTCPeerConnection({ iceServers: buildIceServers(turnUser, turnPass) });
        const entry = { pc, dc: null, closed: false, gatherTimer: 0 };
        peers.set(id, entry);
        pc.oniceconnectionstatechange = () => {
            if (pc.iceConnectionState === 'failed' || pc.iceConnectionState === 'closed') {
                pushState(id, 2);
            }
        };
        pc.onconnectionstatechange = () => {
            if (pc.connectionState === 'failed' || pc.connectionState === 'closed') {
                pushState(id, 2);
            }
        };
        return entry;
    }

    function startClient(id, turnUser, turnPass) {
        try {
            const entry = createPeerEntry(id, turnUser, turnPass);
            const dc = entry.pc.createDataChannel('enet', { ordered: false, maxRetransmits: 0 });
            attachChannel(id, entry, dc);
            waitIceGathering(entry.pc, id, entry);
            entry.pc.createOffer()
                .then((offer) => entry.pc.setLocalDescription(offer))
                .catch(() => pushState(id, 2));
            return true;
        } catch (e) {
            console.error('GevrRtc.startClient failed:', e);
            return false;
        }
    }

    // The browser host takes the DTLS server's side (a=setup:passive). Chrome answers
    // "active" by default, making it the DTLS client, and the game's libdatachannel
    // (mbedtls) never answered Chrome 158's ClientHello: a Quest or PC joining a browser
    // host saw "Internet connection failed" (ICE connected, DTLS stuck, 2026-12-03). As
    // the server, the browser gets the game's small ClientHello, as when it joins a
    // native host, which always worked. A browser joiner offers actpass, so either way works.
    function preferDtlsServer(sdp) {
        return String(sdp || '').replace(/^a=setup:active\r?$/gm, (line) => line.replace('active', 'passive'));
    }

    function addHostPeer(id, offerSdp, turnUser, turnPass) {
        try {
            const entry = createPeerEntry(id, turnUser, turnPass);
            entry.pc.ondatachannel = (ev) => {
                attachChannel(id, entry, ev.channel);
            };
            waitIceGathering(entry.pc, id, entry);
            entry.pc.setRemoteDescription({ type: 'offer', sdp: offerSdp })
                .then(() => entry.pc.createAnswer())
                .then((answer) => entry.pc.setLocalDescription({ type: 'answer', sdp: preferDtlsServer(answer.sdp) }))
                .catch(() => pushState(id, 2));
            return true;
        } catch (e) {
            console.error('GevrRtc.addHostPeer failed:', e);
            return false;
        }
    }

    function applyAnswer(id, answerSdp) {
        const entry = peers.get(id);
        if (!entry || entry.closed) return false;
        entry.pc.setRemoteDescription({ type: 'answer', sdp: answerSdp })
            .catch(() => pushState(id, 2));
        return true;
    }

    function send(id, ptr, len) {
        const entry = peers.get(id);
        if (!wasmMod || !entry || !entry.dc || entry.dc.readyState !== 'open') return false;
        try {
            // Copy out of SharedArrayBuffer before DataChannel.send (WebRTC rejects SAB views).
            const off = Number(ptr);
            const view = wasmMod.HEAPU8.slice(off, off + len);
            entry.dc.send(view);
            return true;
        } catch (e) {
            return false;
        }
    }

    function closePeer(id) {
        const entry = peers.get(id);
        if (!entry) return;
        entry.closed = true;
        if (entry.gatherTimer) clearTimeout(entry.gatherTimer);
        try { if (entry.dc) entry.dc.close(); } catch (e) {}
        try { entry.pc.close(); } catch (e) {}
        peers.delete(id);
    }

    function closeAll() {
        for (const id of Array.from(peers.keys())) closePeer(id);
    }

    window.GevrRtc = {
        bindModule(mod) { wasmMod = mod; },
        startClient,
        addHostPeer,
        applyAnswer,
        send,
        closePeer,
        closeAll,
    };
})();
