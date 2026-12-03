/*
 * Browser WebRTC DataChannel transport implementing net_ice.h over ENet's
 * virtual transport hook (netSetVirtualTransport).
 *
 * Uses unreliable, unordered RTCDataChannel ("enet", ordered: false,
 * maxRetransmits: 0) via port/web/shell/rtc-transport.js, reusing the exact
 * Cloudflare STUN/TURN credentials and SDP offer/answer signaling brokered by
 * lobbies.goldeneyevr.com.
 */
#include "net_ice.h"
#include "net/netenet.h"
#include "net_core.h"
#include "system.h"
#include "web_platform.h"

#include <array>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
#include <emscripten.h>

extern "C" void netSetVirtualTransport(ENetVirtualSendCallback, ENetVirtualReceiveCallback, void *);

namespace {
constexpr int kMaxInternetPeers = GEVR_MAX_PLAYERS - 1;
constexpr size_t kMaxQueuedPackets = 512;
constexpr uint16_t kGamePort = 27007;

struct Incoming {
    ENetAddress address{};
    std::vector<uint8_t> data;
};

struct Peer {
    std::string id;
    ENetAddress virtualAddress{};
    std::string localSdp;
    bool gathered = false;
    bool descriptionTaken = false;
    bool connected = false;
    bool failed = false;
    bool enetStarted = false;
    bool relayAvailable = false;
    bool reflexiveAvailable = false;
    std::chrono::steady_clock::time_point created = std::chrono::steady_clock::now();
};

std::mutex g_mutex;
std::array<std::unique_ptr<Peer>, kMaxInternetPeers> g_peers;
std::deque<Incoming> g_incoming;
bool g_hosting = false;

Peer *findPeerLocked(const char *id) {
    if (!id) return nullptr;
    for (auto &peer : g_peers) {
        if (peer && peer->id == id) return peer.get();
    }
    return nullptr;
}

EM_JS(int, gevr_js_rtc_start_client, (const char *id, const char *turnUser, const char *turnPass), {
    if (typeof window !== 'undefined' && window.GevrRtc) {
        return window.GevrRtc.startClient(UTF8ToString(Number(id)), UTF8ToString(Number(turnUser)), UTF8ToString(Number(turnPass))) ? 1 : 0;
    }
    return 0;
});

EM_JS(int, gevr_js_rtc_add_host_peer, (const char *id, const char *offer, const char *turnUser, const char *turnPass), {
    if (typeof window !== 'undefined' && window.GevrRtc) {
        return window.GevrRtc.addHostPeer(UTF8ToString(Number(id)), UTF8ToString(Number(offer)), UTF8ToString(Number(turnUser)), UTF8ToString(Number(turnPass))) ? 1 : 0;
    }
    return 0;
});

EM_JS(int, gevr_js_rtc_apply_answer, (const char *id, const char *answer), {
    if (typeof window !== 'undefined' && window.GevrRtc) {
        return window.GevrRtc.applyAnswer(UTF8ToString(Number(id)), UTF8ToString(Number(answer))) ? 1 : 0;
    }
    return 0;
});

EM_JS(int, gevr_js_rtc_send, (const char *id, const uint8_t *ptr, int len), {
    if (typeof window !== 'undefined' && window.GevrRtc) {
        return window.GevrRtc.send(UTF8ToString(Number(id)), ptr, len) ? len : -1;
    }
    return -1;
});

EM_JS(void, gevr_js_rtc_close, (const char *id), {
    if (typeof window !== 'undefined' && window.GevrRtc) {
        window.GevrRtc.closePeer(UTF8ToString(Number(id)));
    }
});

EM_JS(void, gevr_js_rtc_close_all, (void), {
    if (typeof window !== 'undefined' && window.GevrRtc) {
        window.GevrRtc.closeAll();
    }
});

int virtualSend(const ENetAddress *address, const ENetBuffer *buffers, size_t count, void *) {
    std::string targetId;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        for (auto &peer : g_peers) {
            if (peer && peer->virtualAddress.port == address->port &&
                std::memcmp(&peer->virtualAddress.ipv6, &address->ipv6, sizeof(address->ipv6)) == 0) {
                targetId = peer->id;
                break;
            }
        }
    }
    if (targetId.empty()) return -2;

    std::vector<uint8_t> packet;
    for (size_t i = 0; i < count; ++i) {
        const auto *data = static_cast<const uint8_t *>(buffers[i].data);
        packet.insert(packet.end(), data, data + buffers[i].dataLength);
    }
    if (packet.size() > ENET_PROTOCOL_MAXIMUM_MTU) return -1;
    return gevr_js_rtc_send(targetId.c_str(), packet.data(), static_cast<int>(packet.size()));
}

int virtualReceive(ENetAddress *address, ENetBuffer *buffer, void *) {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_incoming.empty()) return 0;
    Incoming packet = std::move(g_incoming.front());
    g_incoming.pop_front();
    if (packet.data.size() > buffer->dataLength) return -2;
    *address = packet.address;
    std::memcpy(buffer->data, packet.data.data(), packet.data.size());
    return static_cast<int>(packet.data.size());
}

void destroyPeers() {
    netSetVirtualTransport(nullptr, nullptr, nullptr);
    gevr_js_rtc_close_all();
    std::lock_guard<std::mutex> lock(g_mutex);
    for (auto &peer : g_peers) peer.reset();
    g_incoming.clear();
}
} // namespace

extern "C" EMSCRIPTEN_KEEPALIVE void gevrWebNetPush(const char *peerId, const uint8_t *data, int len) {
    if (!peerId || !data || len <= 0 || len > ENET_PROTOCOL_MAXIMUM_MTU) return;
    std::lock_guard<std::mutex> lock(g_mutex);
    Peer *peer = findPeerLocked(peerId);
    if (!peer) return;
    if (g_incoming.size() >= kMaxQueuedPackets) g_incoming.pop_front();
    g_incoming.push_back({peer->virtualAddress, std::vector<uint8_t>(data, data + len)});
}

extern "C" EMSCRIPTEN_KEEPALIVE void gevrWebNetState(const char *peerId, int state) {
    if (!peerId) return;
    std::lock_guard<std::mutex> lock(g_mutex);
    Peer *peer = findPeerLocked(peerId);
    if (!peer) return;
    if (state == 1) {
        peer->connected = true;
    } else if (state == 2) {
        peer->failed = true;
    }
}

extern "C" EMSCRIPTEN_KEEPALIVE void gevrWebNetSdp(const char *peerId, const char *sdp, int hasRelay, int hasReflexive) {
    if (!peerId || !sdp) return;
    std::lock_guard<std::mutex> lock(g_mutex);
    Peer *peer = findPeerLocked(peerId);
    if (!peer) return;
    peer->localSdp = sdp;
    peer->relayAvailable = hasRelay != 0;
    peer->reflexiveAvailable = hasReflexive != 0;
    peer->gathered = true;
}

extern "C" void netIceStartHost(void) {
    destroyPeers();
    g_hosting = true;
    netSetVirtualTransport(virtualSend, virtualReceive, nullptr);
}

extern "C" bool netIceStartClient(const char *id, const char *turnUser, const char *turnPassword) {
    if (!id || !turnUser || !turnPassword) return false;
    destroyPeers();
    g_hosting = false;
    auto peer = std::make_unique<Peer>();
    peer->id = id;
    enet_address_set_ip(&peer->virtualAddress, "127.100.0.1");
    peer->virtualAddress.port = kGamePort;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_peers[0] = std::move(peer);
    }
    if (!gevr_js_rtc_start_client(id, turnUser, turnPassword)) {
        destroyPeers();
        return false;
    }
    netSetVirtualTransport(virtualSend, virtualReceive, nullptr);
    return true;
}

extern "C" bool netIceStartWebRtcClient(const char *id, const char *turnUser, const char *turnPassword)
{
    return netIceStartClient(id, turnUser, turnPassword);
}

extern "C" bool netIceAddHostPeer(const char *id, const char *offer, const char *turnUser, const char *turnPassword) {
    if (!g_hosting || !id || !offer || !turnUser || !turnPassword) return false;
    int slot = -1;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        if (findPeerLocked(id)) return false;
        for (int i = 0; i < kMaxInternetPeers; ++i) {
            if (!g_peers[i]) {
                auto peer = std::make_unique<Peer>();
                peer->id = id;
                char address[32];
                std::snprintf(address, sizeof(address), "127.100.0.%d", i + 2);
                enet_address_set_ip(&peer->virtualAddress, address);
                peer->virtualAddress.port = kGamePort;
                g_peers[i] = std::move(peer);
                slot = i;
                break;
            }
        }
    }
    if (slot < 0) return false;
    if (!gevr_js_rtc_add_host_peer(id, offer, turnUser, turnPassword)) {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_peers[slot].reset();
        return false;
    }
    return true;
}

extern "C" bool netIceApplyAnswer(const char *id, const char *answer) {
    if (!id || !answer) return false;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        if (!findPeerLocked(id)) return false;
    }
    return gevr_js_rtc_apply_answer(id, answer) != 0;
}

extern "C" bool netIceTakeDescription(const char *id, char *out, size_t capacity) {
    if (!id || !out || capacity < 512) return false;
    std::lock_guard<std::mutex> lock(g_mutex);
    Peer *peer = findPeerLocked(id);
    if (!peer || !peer->gathered || peer->descriptionTaken) return false;
    if (peer->localSdp.size() + 1 > capacity) {
        sysLogPrintf(LOG_WARNING, "web rtc: local SDP (%zu bytes) exceeds buffer (%zu)", peer->localSdp.size(), capacity);
        peer->failed = true;
        return false;
    }
    peer->descriptionTaken = true;
    std::memcpy(out, peer->localSdp.c_str(), peer->localSdp.size() + 1);
    return peer->relayAvailable || peer->reflexiveAvailable || !peer->localSdp.empty();
}

extern "C" const char *netIceStatus(const char *id) {
    std::lock_guard<std::mutex> lock(g_mutex);
    Peer *peer = findPeerLocked(id);
    if (!peer) return "Internet connection ended";
    if (peer->failed) return "WebRTC connection failed";
    if (!g_hosting && !peer->connected &&
        std::chrono::steady_clock::now() - peer->created > std::chrono::seconds(45)) {
        return "WebRTC connection timed out";
    }
    return nullptr;
}

extern "C" void netIcePoll(void) {
    if (g_hosting) {
        std::vector<std::string> toClose;
        {
            std::lock_guard<std::mutex> lock(g_mutex);
            const auto now = std::chrono::steady_clock::now();
            for (auto &peer : g_peers) {
                if (!peer) continue;
                const bool timedOut = !peer->connected && (now - peer->created > std::chrono::seconds(90));
                if (peer->failed || timedOut) {
                    toClose.push_back(peer->id);
                    peer.reset();
                }
            }
        }
        for (const auto &id : toClose) gevr_js_rtc_close(id.c_str());
        return;
    }

    bool startEnet = false;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        Peer *peer = g_peers[0].get();
        if (peer && peer->connected && !peer->enetStarted) {
            peer->enetStarted = true;
            startEnet = true;
        }
    }
    if (startEnet) {
        netConnect("127.100.0.1", kGamePort);
    }
}

extern "C" void netIceStop(void) {
    destroyPeers();
    g_hosting = false;
}

extern "C" int netIceMaxPeers(void) { return kMaxInternetPeers; }
extern "C" void netIceSetPortRange(unsigned short, unsigned short) {}

extern "C" int netIcePeerCount(void) {
    std::lock_guard<std::mutex> lock(g_mutex);
    int count = 0;
    for (const auto &peer : g_peers) if (peer) ++count;
    return count;
}

extern "C" void netIceForgetPeer(const char *virtualIp) {
    if (!virtualIp) return;
    std::string closeId;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        for (auto &peer : g_peers) {
            if (!peer) continue;
            char address[64];
            enet_address_get_ip(&peer->virtualAddress, address, sizeof(address));
            if (std::strcmp(address, virtualIp) == 0) {
                closeId = peer->id;
                peer.reset();
                break;
            }
        }
    }
    if (!closeId.empty()) gevr_js_rtc_close(closeId.c_str());
}
