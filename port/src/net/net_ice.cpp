#include "net_ice.h"
#include "net/netenet.h"
#include "net_core.h"
#include "system.h"
#include "juice/juice.h"
#ifdef GEVR_WEBRTC
#include <rtc/rtc.hpp>
#include <variant>
#endif

#include <array>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

extern "C" void netSetVirtualTransport(ENetVirtualSendCallback, ENetVirtualReceiveCallback, void *);

namespace {
constexpr int kMaxInternetPeers = GEVR_MAX_PLAYERS - 1;   /* every client slot can join over the internet */
constexpr size_t kMaxQueuedPackets = 512;                /* shared by all peers: seven players' states a frame */
constexpr uint16_t kGamePort = 27007;

struct Incoming {
    ENetAddress address{};
    std::vector<char> data;
};
struct Peer {
    std::string id;
    std::string turnUser;
    std::string turnPassword;
    ENetAddress virtualAddress{};
    juice_agent_t *agent = nullptr;
#ifdef GEVR_WEBRTC
    bool isWebRtc = false;
    bool closed = false;                      /* closePeer took pc and dc; under g_mutex */
    std::shared_ptr<rtc::PeerConnection> pc;  /* pc and dc: read and written under g_mutex */
    std::shared_ptr<rtc::DataChannel> dc;
    std::string localSdp;
#endif
    bool gathered = false;
    bool descriptionTaken = false;
    bool connected = false;
    bool failed = false;
    bool enetStarted = false;
    bool relayAvailable = false;
    bool reflexiveAvailable = false;
    std::chrono::steady_clock::time_point created = std::chrono::steady_clock::now();
    /* candidates as they come (netIceTakeDescription publishes before gathering ends) */
    bool sawRelay = false, sawReflexive = false;
    std::chrono::steady_clock::time_point firstRelay{};
};

/*
 * When a description can go out (no trickle ICE: it carries the candidates gathered
 * so far, and none after). Gathering's end can be long coming: a relay server that
 * never answers on one of its ports is retried until it times out, and a browser
 * joining a PC host waited ~30 s for the answer (2026-12-01). A relay candidate is a
 * sure path, so a short grace after the first; past kGatherCapMs a server-reflexive
 * one will do. The browser caps its own gathering the same way (rtc-transport.js).
 */
constexpr auto kRelayGrace = std::chrono::milliseconds(300);
constexpr auto kGatherCap = std::chrono::milliseconds(3000);
bool gatherReady(const Peer *peer, std::chrono::steady_clock::time_point now) {
    if (peer->gathered) return true;
    if (peer->sawRelay && now - peer->firstRelay >= kRelayGrace) return true;
    return now - peer->created >= kGatherCap && (peer->sawRelay || peer->sawReflexive);
}

/* one candidate line (an SDP attribute) gathered */
void noteCandidate(Peer *peer, const char *line) {
    if (!line) return;
    if (std::strstr(line, " typ relay")) {
        if (!peer->sawRelay) peer->firstRelay = std::chrono::steady_clock::now();
        peer->sawRelay = true;
    } else if (std::strstr(line, " typ srflx")) {
        peer->sawReflexive = true;
    }
}

long long msSince(std::chrono::steady_clock::time_point t) {
    return (long long)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t).count();
}

std::mutex g_mutex;
/* shared: a libdatachannel callback holds a weak_ptr and keeps its peer alive while it runs */
std::array<std::shared_ptr<Peer>, kMaxInternetPeers> g_peers;
std::deque<Incoming> g_incoming;
bool g_hosting = false;
uint16_t g_portFirst = 0, g_portLast = 0;   // netIceSetPortRange; 0, 0: any

Peer *findPeer(const char *id) {
    for (auto &peer : g_peers) if (peer && peer->id == id) return peer.get();
    return nullptr;
}

void onState(juice_agent_t *, juice_state_t state, void *user) {
    auto *peer = static_cast<Peer *>(user);
    std::lock_guard<std::mutex> lock(g_mutex);
    peer->connected = state == JUICE_STATE_CONNECTED || state == JUICE_STATE_COMPLETED;
    peer->failed = state == JUICE_STATE_FAILED || state == JUICE_STATE_DISCONNECTED;
}

void onGathered(juice_agent_t *, void *user) {
    auto *peer = static_cast<Peer *>(user);
    std::lock_guard<std::mutex> lock(g_mutex);
    peer->gathered = true;
    sysLogPrintf(LOG_NOTE, "net: ice %s: gathering done after %lld ms", peer->id.c_str(), msSince(peer->created));
}

void onCandidate(juice_agent_t *, const char *sdp, void *user) {
    auto *peer = static_cast<Peer *>(user);
    std::lock_guard<std::mutex> lock(g_mutex);
    noteCandidate(peer, sdp);
}

void onReceive(juice_agent_t *, const char *data, size_t size, void *user) {
    if (!data || !size || size > ENET_PROTOCOL_MAXIMUM_MTU) return;
    auto *peer = static_cast<Peer *>(user);
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_incoming.size() >= kMaxQueuedPackets) g_incoming.pop_front();
    g_incoming.push_back({peer->virtualAddress, std::vector<char>(data, data + size)});
}

int virtualSend(const ENetAddress *address, const ENetBuffer *buffers, size_t count, void *) {
    Peer *target = nullptr;
#ifdef GEVR_WEBRTC
    /* onDataChannel sets peer->dc on a libdatachannel thread: copy it under g_mutex, send outside it */
    std::shared_ptr<rtc::DataChannel> dc;
    std::unique_lock<std::mutex> lock(g_mutex);
#endif
    for (auto &peer : g_peers) {
        bool ready = peer && (peer->agent != nullptr
#ifdef GEVR_WEBRTC
                              || (peer->isWebRtc && peer->dc && peer->dc->isOpen())
#endif
                              );
        if (ready && peer->virtualAddress.port == address->port &&
            std::memcmp(&peer->virtualAddress.ipv6, &address->ipv6, sizeof(address->ipv6)) == 0) {
            target = peer.get();
#ifdef GEVR_WEBRTC
            dc = peer->dc;
#endif
            break;
        }
    }
#ifdef GEVR_WEBRTC
    lock.unlock();
#endif
    if (!target) return -2;
    std::vector<char> packet;
    for (size_t i = 0; i < count; ++i) {
        auto *data = static_cast<const char *>(buffers[i].data);
        packet.insert(packet.end(), data, data + buffers[i].dataLength);
    }
    if (packet.size() > ENET_PROTOCOL_MAXIMUM_MTU) return -1;
#ifdef GEVR_WEBRTC
    if (target->isWebRtc) {
        try {
            if (!dc || !dc->isOpen()) return -1;
            dc->send(reinterpret_cast<const std::byte *>(packet.data()), packet.size());
            return static_cast<int>(packet.size());
        } catch (...) {
            return -1;
        }
    }
#endif
    return juice_send(target->agent, packet.data(), packet.size()) == JUICE_ERR_SUCCESS
        ? static_cast<int>(packet.size()) : -1;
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

bool createPeer(Peer *peer, const char *offer) {
    // TURN is the fallback for peers that STUN hole punching cannot reach (symmetric
    // and carrier-grade NAT). Cloudflare answers TURN over UDP on 3478 and 443; the
    // second entry covers networks that block 3478. libjuice speaks UDP only, so
    // there is no TCP or TLS fallback here. Without credentials (the lobby service
    // refused or ran out of relay budget) the session gathers STUN candidates only.
    juice_turn_server_t turn[2]{};
    for (auto &server : turn) {
        server.host = "turn.cloudflare.com";
        server.username = peer->turnUser.c_str();
        server.password = peer->turnPassword.c_str();
    }
    turn[0].port = 3478;
    turn[1].port = 443;
    const bool haveTurn = !peer->turnUser.empty() && !peer->turnPassword.empty();
    juice_config_t config{};
    config.concurrency_mode = JUICE_CONCURRENCY_MODE_THREAD;
    config.stun_server_host = "stun.cloudflare.com";
    config.stun_server_port = 3478;
    config.turn_servers = haveTurn ? turn : nullptr;
    config.turn_servers_count = haveTurn ? 2 : 0;
    config.cb_state_changed = onState;
    config.cb_gathering_done = onGathered;
    config.cb_candidate = onCandidate;
    config.cb_recv = onReceive;
    config.user_ptr = peer;
    config.local_port_range_begin = g_portFirst;
    config.local_port_range_end = g_portLast;
    peer->agent = juice_create(&config);
    if (!peer->agent) return false;
    if (offer && juice_set_remote_description(peer->agent, offer) != JUICE_ERR_SUCCESS) return false;
    return juice_gather_candidates(peer->agent) == JUICE_ERR_SUCCESS;
}

#ifdef GEVR_WEBRTC
bool isWebRtcSdp(const char *sdp) {
    return sdp && std::strstr(sdp, "a=fingerprint:") != nullptr;
}

/*
 * libdatachannel calls back on its own threads, and can still run one after closePeer:
 * the Closed state callback is moved out and run unlocked on whichever thread closes
 * the connection (a browser leaving). So callbacks hold a weak_ptr, never the Peer.
 */
void attachWebRtcChannel(const std::weak_ptr<Peer> &weak, std::shared_ptr<rtc::DataChannel> dc) {
    dc->onOpen([weak]() {
        auto peer = weak.lock();
        if (!peer) return;
        std::lock_guard<std::mutex> lock(g_mutex);
        peer->connected = true;
    });
    dc->onClosed([weak]() {
        auto peer = weak.lock();
        if (!peer) return;
        std::lock_guard<std::mutex> lock(g_mutex);
        peer->connected = false;
        peer->failed = true;
    });
    dc->onMessage([weak](rtc::message_variant msg) {
        if (auto *bin = std::get_if<rtc::binary>(&msg)) {
            if (bin->empty() || bin->size() > ENET_PROTOCOL_MAXIMUM_MTU) return;
            auto peer = weak.lock();
            if (!peer) return;
            std::lock_guard<std::mutex> lock(g_mutex);
            if (g_incoming.size() >= kMaxQueuedPackets) g_incoming.pop_front();
            const char *p = reinterpret_cast<const char *>(bin->data());
            g_incoming.push_back({peer->virtualAddress, std::vector<char>(p, p + bin->size())});
        }
    });
    auto peer = weak.lock();
    if (!peer) return;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (peer->closed) return;
    peer->dc = std::move(dc);
    if (peer->dc && peer->dc->isOpen()) peer->connected = true;
}

bool createWebRtcPeer(const std::shared_ptr<Peer> &peer, const char *offer) {
    peer->isWebRtc = true;
    rtc::Configuration cfg;
    cfg.iceServers.emplace_back("stun:stun.cloudflare.com:3478");
    if (!peer->turnUser.empty() && !peer->turnPassword.empty()) {
        cfg.iceServers.emplace_back("turn.cloudflare.com", 3478, peer->turnUser, peer->turnPassword,
                                    rtc::IceServer::RelayType::TurnUdp);
        cfg.iceServers.emplace_back("turn.cloudflare.com", 443, peer->turnUser, peer->turnPassword,
                                    rtc::IceServer::RelayType::TurnUdp);
    }
    if (g_portFirst > 0 && g_portLast >= g_portFirst) {
        cfg.portRangeBegin = g_portFirst;
        cfg.portRangeEnd = g_portLast;
    }
    const std::weak_ptr<Peer> weak = peer;
    try {
        auto pc = std::make_shared<rtc::PeerConnection>(cfg);
        {
            std::lock_guard<std::mutex> lock(g_mutex);
            peer->pc = pc;
        }
        pc->onStateChange([weak](rtc::PeerConnection::State st) {
            auto peer = weak.lock();
            if (!peer) return;
            std::lock_guard<std::mutex> lock(g_mutex);
            if (st == rtc::PeerConnection::State::Failed || st == rtc::PeerConnection::State::Closed)
                peer->failed = true;
        });
        pc->onLocalCandidate([weak](rtc::Candidate candidate) {
            auto peer = weak.lock();
            if (!peer) return;
            const std::string line = std::string(candidate);
            std::lock_guard<std::mutex> lock(g_mutex);
            noteCandidate(peer.get(), line.c_str());
        });
        pc->onGatheringStateChange([weak](rtc::PeerConnection::GatheringState st) {
            if (st == rtc::PeerConnection::GatheringState::Complete) {
                auto peer = weak.lock();
                if (!peer) return;
                std::shared_ptr<rtc::PeerConnection> pc;
                {
                    std::lock_guard<std::mutex> lock(g_mutex);
                    pc = peer->pc;
                }
                auto desc = pc ? pc->localDescription() : std::nullopt;
                if (desc) {
                    std::lock_guard<std::mutex> lock(g_mutex);
                    if (!peer->descriptionTaken) peer->localSdp = std::string(*desc);
                    peer->gathered = true;
                    sysLogPrintf(LOG_NOTE, "net: ice %s: gathering done after %lld ms", peer->id.c_str(), msSince(peer->created));
                }
            }
        });
        if (offer) {
            pc->onDataChannel([weak](std::shared_ptr<rtc::DataChannel> dc) {
                attachWebRtcChannel(weak, std::move(dc));
            });
            pc->setRemoteDescription(rtc::Description(offer, rtc::Description::Type::Offer));
        } else {
            rtc::DataChannelInit init;
            init.reliability.unordered = true;
            init.reliability.maxRetransmits = 0;
            auto dc = pc->createDataChannel("gevr-enet", init);
            attachWebRtcChannel(weak, std::move(dc));
        }
        return true;
    } catch (...) {
        return false;   /* the caller's closePeer unhooks and closes what was made */
    }
}
#endif

/*
 * libjuice: juice_destroy joins the agent's threads, so no callback runs after it and
 * the raw Peer pointer they get stays good. libdatachannel: unhook, then close. Each
 * resetCallbacks waits out a callback in flight, and close() can run a callback on this
 * thread, so neither is called with g_mutex held (every callback takes it).
 */
void closePeer(Peer *peer) {
    if (!peer) return;
    if (peer->agent) {
        juice_destroy(peer->agent);
        peer->agent = nullptr;
    }
#ifdef GEVR_WEBRTC
    std::shared_ptr<rtc::DataChannel> dc;
    std::shared_ptr<rtc::PeerConnection> pc;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        peer->closed = true;
        dc = std::move(peer->dc);
        pc = std::move(peer->pc);
    }
    if (dc) { dc->resetCallbacks(); dc->close(); }
    if (pc) { pc->resetCallbacks(); pc->close(); }
#endif
}

void destroyPeers() {
    netSetVirtualTransport(nullptr, nullptr, nullptr);
    for (auto &peer : g_peers) {
        closePeer(peer.get());
        peer.reset();
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    g_incoming.clear();
}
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
    auto peer = std::make_shared<Peer>();
    peer->id = id;
    peer->turnUser = turnUser;
    peer->turnPassword = turnPassword;
    enet_address_set_ip(&peer->virtualAddress, "127.100.0.1");
    peer->virtualAddress.port = kGamePort;
    if (!createPeer(peer.get(), nullptr)) {
        closePeer(peer.get());
        return false;
    }
    g_peers[0] = std::move(peer);
    netSetVirtualTransport(virtualSend, virtualReceive, nullptr);
    return true;
}

extern "C" bool netIceStartWebRtcClient(const char *id, const char *turnUser, const char *turnPassword) {
#ifdef GEVR_WEBRTC
    if (!id || !turnUser || !turnPassword) return false;
    destroyPeers();
    g_hosting = false;
    auto peer = std::make_shared<Peer>();
    peer->id = id;
    peer->turnUser = turnUser;
    peer->turnPassword = turnPassword;
    enet_address_set_ip(&peer->virtualAddress, "127.100.0.1");
    peer->virtualAddress.port = kGamePort;
    if (!createWebRtcPeer(peer, nullptr)) {
        closePeer(peer.get());
        return false;
    }
    g_peers[0] = std::move(peer);
    netSetVirtualTransport(virtualSend, virtualReceive, nullptr);
    return true;
#else
    return netIceStartClient(id, turnUser, turnPassword);
#endif
}

extern "C" bool netIceAddHostPeer(const char *id, const char *offer, const char *turnUser, const char *turnPassword) {
    if (!g_hosting || !id || !offer || !turnUser || !turnPassword || findPeer(id)) return false;
    for (int i = 0; i < kMaxInternetPeers; ++i) {
        if (g_peers[i]) continue;
        auto peer = std::make_shared<Peer>();
        peer->id = id;
        peer->turnUser = turnUser;
        peer->turnPassword = turnPassword;
        char address[32];
        std::snprintf(address, sizeof(address), "127.100.0.%d", i + 2);
        enet_address_set_ip(&peer->virtualAddress, address);
        peer->virtualAddress.port = kGamePort;
        bool ok = false;
#ifdef GEVR_WEBRTC
        if (isWebRtcSdp(offer)) {
            ok = createWebRtcPeer(peer, offer);
        } else {
            ok = createPeer(peer.get(), offer);
        }
#else
        ok = createPeer(peer.get(), offer);
#endif
        if (!ok) {
            closePeer(peer.get());
            return false;
        }
        g_peers[i] = std::move(peer);
        return true;
    }
    return false;
}

extern "C" bool netIceApplyAnswer(const char *id, const char *answer) {
    Peer *peer = id ? findPeer(id) : nullptr;
    if (!peer || !answer) return false;
#ifdef GEVR_WEBRTC
    if (peer->isWebRtc) {
        std::shared_ptr<rtc::PeerConnection> pc;
        {
            std::lock_guard<std::mutex> lock(g_mutex);
            pc = peer->pc;
        }
        try {
            if (!pc) return false;
            pc->setRemoteDescription(rtc::Description(answer, rtc::Description::Type::Answer));
            return true;
        } catch (...) {
            return false;
        }
    }
#endif
    return juice_set_remote_description(peer->agent, answer) == JUICE_ERR_SUCCESS;
}

extern "C" bool netIceTakeDescription(const char *id, char *out, size_t capacity) {
    Peer *peer = id ? findPeer(id) : nullptr;
    if (!peer || !out || capacity < JUICE_MAX_SDP_STRING_LEN) return false;
    bool early = false;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        if (peer->descriptionTaken || !gatherReady(peer, std::chrono::steady_clock::now())) return false;
        early = !peer->gathered;
        peer->descriptionTaken = true;
    }
    bool got = false;
#ifdef GEVR_WEBRTC
    if (peer->isWebRtc) {
        if (early) {
            // what is gathered so far (the callback holds g_mutex only after it reads this)
            std::shared_ptr<rtc::PeerConnection> pc;
            {
                std::lock_guard<std::mutex> lock(g_mutex);
                pc = peer->pc;
            }
            std::optional<rtc::Description> desc;
            try { if (pc) desc = pc->localDescription(); } catch (...) {}
            std::lock_guard<std::mutex> lock(g_mutex);
            if (desc) peer->localSdp = std::string(*desc);
        }
        std::lock_guard<std::mutex> lock(g_mutex);
        if (!peer->localSdp.empty() && peer->localSdp.size() < capacity) {
            std::memcpy(out, peer->localSdp.c_str(), peer->localSdp.size() + 1);
            got = true;
        }
    } else
#endif
    {
        got = juice_get_local_description(peer->agent, out, capacity) == JUICE_ERR_SUCCESS;
    }
    if (got) {
        // Publish once the peer has some path to the internet: a server-reflexive
        // candidate (STUN hole punching) or a relay. TURN is a fallback, not a gate,
        // so a blocked relay port no longer fails a join that could have gone direct.
        // Host-only candidates mean STUN itself failed; that session would depend on
        // router forwarding, so it is not advertised.
        const bool relay = std::strstr(out, " typ relay") != nullptr;
        const bool reflexive = std::strstr(out, " typ srflx") != nullptr;
        {
            std::lock_guard<std::mutex> lock(g_mutex);
            peer->relayAvailable = relay;
            peer->reflexiveAvailable = reflexive;
        }
        sysLogPrintf(LOG_NOTE, "net: ice %s: description after %lld ms%s", peer->id.c_str(), msSince(peer->created),
                     early ? ", gathering still running" : "");
        if (!relay)
            sysLogPrintf(LOG_NOTE, "net: ice %s: no relay candidate, %s", peer->id.c_str(),
                         reflexive ? "direct path only" : "no internet path");
        return relay || reflexive;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    peer->descriptionTaken = false;
    return false;
}

extern "C" const char *netIceStatus(const char *id) {
    Peer *peer = id ? findPeer(id) : nullptr;
    if (!peer) return "Internet connection ended";
    std::lock_guard<std::mutex> lock(g_mutex);
    if (peer->failed) return "Internet connection failed";
    if (peer->gathered && peer->descriptionTaken && !peer->relayAvailable && !peer->reflexiveAvailable)
        return "No internet path found; check your connection";
    if (!g_hosting && !peer->connected && std::chrono::steady_clock::now() - peer->created > std::chrono::seconds(45))
        return "Internet connection timed out";
    return nullptr;
}

extern "C" void netIcePoll(void) {
    if (g_hosting) {
        for (auto &peer : g_peers) {
            if (!peer) continue;
            bool failed, connected;
            {
                std::lock_guard<std::mutex> lock(g_mutex);
                failed = peer->failed;
                connected = peer->connected;
            }
            const bool timedOut = !connected && std::chrono::steady_clock::now() - peer->created > std::chrono::seconds(90);
            if (failed || timedOut) {
                closePeer(peer.get());
                peer.reset();
            }
        }
        return;
    }
    Peer *peer = g_peers[0].get();
    if (!peer) return;
    bool connected;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        connected = peer->connected;
    }
    if (connected && !peer->enetStarted) {
        peer->enetStarted = true;
        netConnect("127.100.0.1", kGamePort);
    }
}

extern "C" void netIceStop(void) {
    destroyPeers();
    g_hosting = false;
}

extern "C" int netIceMaxPeers(void) { return kMaxInternetPeers; }

extern "C" void netIceSetPortRange(unsigned short first, unsigned short last) {
    g_portFirst = first <= last ? first : 0;
    g_portLast = first <= last ? last : 0;
}

extern "C" int netIcePeerCount(void) {
    int count = 0;
    for (const auto &peer : g_peers) if (peer) ++count;
    return count;
}

extern "C" void netIceForgetPeer(const char *virtualIp) {
    if (!virtualIp) return;
    for (auto &peer : g_peers) {
        if (!peer) continue;
        char address[64];
        enet_address_get_ip(&peer->virtualAddress, address, sizeof(address));
        if (std::strcmp(address, virtualIp) != 0) continue;
        closePeer(peer.get());
        peer.reset();
        break;
    }
}
