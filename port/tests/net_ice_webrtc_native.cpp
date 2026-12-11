/*
 * Browser crossplay over WebRTC (port/src/net/net_ice.cpp, docs/web-platform.md):
 * the game's internet link against a plain libdatachannel peer that does what the
 * browser does (port/web/shell/rtc-transport.js), both ways round.
 *
 *   1. The game hosts, a browser joins: the browser offers an unordered, unreliable
 *      DataChannel; the host takes the offer (a=fingerprint: marks it WebRTC), answers,
 *      and packets cross both ways through ENet's virtual transport.
 *   2. The game joins a browser host (netIceStartWebRtcClient): the game offers, the
 *      browser answers, the game's ENet connect starts once the channel is open, and
 *      packets cross both ways.
 *   3. A browser leaves while the game drops its peer: a libdatachannel callback still
 *      running after the teardown must not touch the freed peer.
 *
 * Built by test_net_ice_webrtc.py with net_ice.cpp's own compile command from a PC
 * build with WebRTC (CMakeLists.txt GEVR_WEBRTC), linked to that build's libraries,
 * plus AddressSanitizer (a use-after-free aborts the run).
 * Loopback only: the peers find each other by their host candidates, no STUN needed.
 */
#define ENET_IMPLEMENTATION
#include "net/netenet.h"
#include "../src/net/net_ice.cpp"

#include <atomic>
#include <cstdarg>
#include <thread>

static ENetVirtualSendCallback g_send;
static ENetVirtualReceiveCallback g_recv;
static std::atomic<int> g_connects{0};

extern "C" void netSetVirtualTransport(ENetVirtualSendCallback s, ENetVirtualReceiveCallback r, void *)
{
    g_send = s;
    g_recv = r;
}
extern "C" bool netConnect(const char *, uint16_t) { g_connects++; return true; }
extern "C" void sysLogPrintf(int, const char *, ...) {}

static int failures;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)

template <class F> static bool waitFor(F done, int ms = 15000)
{
    for (int t = 0; t < ms; t += 10) {
        if (done()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return done();
}

/* The browser's side: no ICE servers (loopback), what rtc-transport.js sets on its channel. */
struct Browser {
    std::shared_ptr<rtc::PeerConnection> pc;
    std::shared_ptr<rtc::DataChannel> dc;
    std::mutex lock;
    std::vector<std::string> got;
    std::atomic<bool> open{false}, gathered{false};

    Browser()
    {
        pc = std::make_shared<rtc::PeerConnection>(rtc::Configuration{});
        pc->onGatheringStateChange([this](rtc::PeerConnection::GatheringState s) {
            if (s == rtc::PeerConnection::GatheringState::Complete) gathered = true;
        });
    }
    void attach(std::shared_ptr<rtc::DataChannel> channel)
    {
        dc = std::move(channel);
        dc->onOpen([this] { open = true; });
        dc->onMessage([this](rtc::message_variant m) {
            if (auto *b = std::get_if<rtc::binary>(&m)) {
                std::lock_guard<std::mutex> g(lock);
                got.emplace_back(reinterpret_cast<const char *>(b->data()), b->size());
            }
        });
        if (dc->isOpen()) open = true;
    }
    bool has(const std::string &s)
    {
        std::lock_guard<std::mutex> g(lock);
        for (auto &x : got) if (x == s) return true;
        return false;
    }
    std::string local() { return std::string(*pc->localDescription()); }
};

/* What the game's ENet hands its virtual transport, and what it reads back. */
static int gameSend(const char *ip, const std::string &data)
{
    ENetAddress to{};
    enet_address_set_ip(&to, ip);
    to.port = kGamePort;
    ENetBuffer b;
    b.data = const_cast<char *>(data.data());
    b.dataLength = data.size();
    return g_send(&to, &b, 1, nullptr);
}
static bool gameReceives(const std::string &want, std::string *fromIp)
{
    return waitFor([&] {
        char buf[ENET_PROTOCOL_MAXIMUM_MTU];
        ENetBuffer b;
        b.data = buf;
        b.dataLength = sizeof(buf);
        ENetAddress from{};
        const int n = g_recv(&from, &b, nullptr);
        if (n <= 0) return false;
        if (std::string(buf, n) != want) return false;
        char ip[64];
        enet_address_get_ip(&from, ip, sizeof(ip));
        *fromIp = ip;
        return true;
    });
}

/* The game's description once gathered (netIceTakeDescription writes it even when it
 * says no for want of a STUN candidate, as on a machine with no internet). */
static std::string takeDescription(const char *id)
{
    std::string sdp;
    waitFor([&] {
        char out[16384] = {};
        netIceTakeDescription(id, out, sizeof(out));
        if (!out[0]) return false;
        sdp = out;
        return true;
    }, 30000);
    return sdp;
}

int main()
{
    if (enet_initialize() != 0) { std::printf("FAIL: enet_initialize\n"); return 1; }

    { // 1. the game hosts, a browser joins
        netIceStartHost();
        Browser browser;
        rtc::DataChannelInit init;
        init.reliability.unordered = true;
        init.reliability.maxRetransmits = 0;
        browser.attach(browser.pc->createDataChannel("enet", init));
        CHECK(waitFor([&] { return browser.gathered.load(); }));
        const std::string offer = browser.local();
        CHECK(offer.find("a=fingerprint:") != std::string::npos);
        CHECK(netIceAddHostPeer("browser-1", offer.c_str(), "user", "pass"));
        const std::string answer = takeDescription("browser-1");
        CHECK(answer.find("a=fingerprint:") != std::string::npos);
        browser.pc->setRemoteDescription(rtc::Description(answer, rtc::Description::Type::Answer));
        CHECK(waitFor([&] { return browser.open.load(); }));
        CHECK(waitFor([&] { netIcePoll(); return netIcePeerCount() == 1 && gameSend("127.100.0.2", "probe") > 0; }));

        const std::string hello = "browser to host";
        browser.dc->send(reinterpret_cast<const std::byte *>(hello.data()), hello.size());
        std::string from;
        CHECK(gameReceives(hello, &from));
        CHECK(from == "127.100.0.2");   // the first client slot's virtual address
        const std::string reply = "host to browser";
        CHECK(gameSend("127.100.0.2", reply) == (int)reply.size());
        CHECK(waitFor([&] { return browser.has(reply); }));
        browser.pc->close();
        netIceStop();
    }

    { // 2. the game joins a browser host
        Browser host;
        host.pc->onDataChannel([&](std::shared_ptr<rtc::DataChannel> dc) { host.attach(std::move(dc)); });
        g_connects = 0;
        CHECK(netIceStartWebRtcClient("join-1", "user", "pass"));
        const std::string offer = takeDescription("join-1");
        CHECK(offer.find("a=fingerprint:") != std::string::npos);
        CHECK(offer.find("webrtc-datachannel") != std::string::npos);
        host.pc->setRemoteDescription(rtc::Description(offer, rtc::Description::Type::Offer));
        CHECK(waitFor([&] { return host.gathered.load(); }));
        CHECK(netIceApplyAnswer("join-1", host.local().c_str()));
        CHECK(waitFor([&] { netIcePoll(); return g_connects.load() == 1; }));   // ENet connects once the channel is open
        CHECK(waitFor([&] { return host.open.load(); }));
        CHECK(netIceStatus("join-1") == nullptr);

        const std::string out = "client to browser host";
        CHECK(gameSend("127.100.0.1", out) == (int)out.size());
        CHECK(waitFor([&] { return host.has(out); }));
        const std::string back = "browser host to client";
        host.dc->send(reinterpret_cast<const std::byte *>(back.data()), back.size());
        std::string from;
        CHECK(gameReceives(back, &from));
        CHECK(from == "127.100.0.1");
        host.pc->close();
        netIceStop();
    }

    { // 3. a browser leaves while the game drops its peer. The host's connection calls back
      //    on libdatachannel's thread, one at a time: Disconnected, then Closed (moved out of
      //    the connection and run unlocked). Park the first on g_mutex, drop the peer from
      //    another thread (the game's ENet disconnect), then let them run: none may touch
      //    the freed Peer (test_net_ice_webrtc.py builds this with AddressSanitizer).
        netIceStartHost();
        Browser browser;
        rtc::DataChannelInit init;
        init.reliability.unordered = true;
        init.reliability.maxRetransmits = 0;
        browser.attach(browser.pc->createDataChannel("enet", init));
        CHECK(waitFor([&] { return browser.gathered.load(); }));
        CHECK(netIceAddHostPeer("browser-2", browser.local().c_str(), "user", "pass"));
        browser.pc->setRemoteDescription(rtc::Description(takeDescription("browser-2"), rtc::Description::Type::Answer));
        CHECK(waitFor([&] { std::lock_guard<std::mutex> l(g_mutex); return g_peers[0] && g_peers[0]->connected; }));
        browser.dc->close();   // the channel goes first, so the teardown below runs no callback itself
        CHECK(waitFor([&] { std::lock_guard<std::mutex> l(g_mutex); return g_peers[0]->failed; }));
        std::shared_ptr<rtc::PeerConnection> hostPc;
        {
            std::lock_guard<std::mutex> l(g_mutex);
            hostPc = g_peers[0]->pc;
        }
        std::atomic<bool> forgot{false};
        std::thread game;
        {
            std::lock_guard<std::mutex> hold(g_mutex);
            browser.pc->close();
            CHECK(waitFor([&] { return hostPc->state() == rtc::PeerConnection::State::Disconnected; }));
            std::this_thread::sleep_for(std::chrono::milliseconds(100));   // its callback now waits on g_mutex
            game = std::thread([&] { netIceForgetPeer("127.100.0.2"); forgot = true; });
            waitFor([&] { return forgot.load(); }, 500);   // the fix makes this wait for g_mutex
        }
        game.join();
        CHECK(waitFor([&] { return hostPc->state() == rtc::PeerConnection::State::Closed; }));   // queued behind it
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        CHECK(netIcePeerCount() == 0);
        netIceStop();
    }

    enet_deinitialize();
    if (failures) { std::printf("net_ice_webrtc: %d failed\n", failures); return 1; }
    std::printf("net_ice_webrtc: all passed\n");
    std::fflush(stdout);
    std::_Exit(0);   // libdatachannel's threads: no static teardown race
}
