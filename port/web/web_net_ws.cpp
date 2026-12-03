/*
 * Milestone 3 shared foundation: read-only binary WebSocket spectator stream
 * receiver for ?watch=ABC123 (Phase 4 of spectator_mode_plan.md).
 *
 * Buffers SPEC_* binary frames pushed from the browser WebSocket to
 * wss://lobbies.goldeneyevr.com/v1/lobbies/<code>/spectate so the engine can
 * decode live world/player/guard state without occupying a combat slot.
 */
#include <cstdint>
#include <cstring>
#include <deque>
#include <mutex>
#include <vector>
#include <emscripten.h>

#include "web_platform.h"

namespace {
constexpr size_t kMaxSpecPackets = 128;
std::mutex g_specLock;
std::deque<std::vector<uint8_t>> g_specQueue;
}

extern "C" EMSCRIPTEN_KEEPALIVE void gevrWebSpecPush(const uint8_t *data, int len)
{
    if (!data || len <= 0 || len > 65536) return;
    std::lock_guard<std::mutex> lock(g_specLock);
    if (g_specQueue.size() >= kMaxSpecPackets) g_specQueue.pop_front();
    g_specQueue.emplace_back(data, data + len);
}

extern "C" int gevrWebSpecPop(uint8_t *out, int cap)
{
    if (!out || cap <= 0) return 0;
    std::lock_guard<std::mutex> lock(g_specLock);
    if (g_specQueue.empty()) return 0;
    const auto &pkt = g_specQueue.front();
    const int n = static_cast<int>(pkt.size()) <= cap ? static_cast<int>(pkt.size()) : cap;
    std::memcpy(out, pkt.data(), static_cast<size_t>(n));
    g_specQueue.pop_front();
    return n;
}

extern "C" void gevrWebSpecClear(void)
{
    std::lock_guard<std::mutex> lock(g_specLock);
    g_specQueue.clear();
}
