/*
 * Browser platform services bridge (port/pc/pc_services.cpp counterpart).
 * Routes lobby commands (list, create, join, offer, answer, refresh, phase,
 * devices, reload, quickplay, stop, leave) to browser fetch() + WebSocket via
 * JS in app.js, and buffers incoming one-line events for vr_launcher.cpp.
 */
#include <cstring>
#include <deque>
#include <mutex>
#include <string>
#include <emscripten.h>

#include "web_platform.h"

extern "C" {
void sysLogPrintf(int level, const char *fmt, ...);
void netVoicePermissionResult(int granted);
}

/* The PC's friends client (port/pc/pc_friends.cpp), unchanged: friends,
 * presence, invites, search and the speedrun ghost boards, over the browser's
 * HTTP (web_http.cpp). Its player is /data/gevr_player.json, in IndexedDB. */
std::string pcFriendsEvent(void);
void pcFriendsCommand(const char *cmd);

namespace {
std::mutex g_lobbyLock;
std::deque<std::string> g_lobbyEvents;
}

extern "C" EMSCRIPTEN_KEEPALIVE void gevrWebLobbyPushEvent(const char *line)
{
    if (!line || !line[0]) return;
    std::lock_guard<std::mutex> lock(g_lobbyLock);
    if (g_lobbyEvents.size() >= 256) g_lobbyEvents.pop_front();
    g_lobbyEvents.emplace_back(line);
}

EM_JS(void, gevr_js_lobby_command, (const char *cmd), {
    if (typeof window !== 'undefined' && typeof window.gevrLobbyCommand === 'function') {
        window.gevrLobbyCommand(UTF8ToString(Number(cmd)));
    }
});

std::string pcServiceString(const char *method)
{
    if (!method) return std::string();
    if (!strcmp(method, "lobbyEvent")) {
        std::lock_guard<std::mutex> lock(g_lobbyLock);
        if (g_lobbyEvents.empty()) return std::string();
        std::string ev = std::move(g_lobbyEvents.front());
        g_lobbyEvents.pop_front();
        return ev;
    }
    if (!strcmp(method, "updaterStatus")) {
#ifdef GEVR_APP_VERSION
        return std::string("idle|") + GEVR_APP_VERSION + "|||";
#else
        return std::string("idle|web|||");
#endif
    }
    if (!strcmp(method, "modsStatus")) return "idle|";
    if (!strcmp(method, "reportStatus")) return "idle";
    if (!strcmp(method, "friendsEvent")) return pcFriendsEvent();
    return std::string();
}

void pcServiceCommand(const char *method, const char *arg)
{
    if (!method) return;
    if (!strcmp(method, "lobbyCommand")) {
        gevr_js_lobby_command(arg ? arg : "");
        return;
    }
    if (!strcmp(method, "requestVoicePermission")) {
        /* Browser audio playback works without mic permission; mic capture is opt-in. */
        netVoicePermissionResult(0);
        return;
    }
    if (!strcmp(method, "friendsCommand")) {
        pcFriendsCommand(arg ? arg : "");
        return;
    }
    if (!strcmp(method, "updaterCommand") || !strcmp(method, "modsCommand") || !strcmp(method, "reportCommand")) {
        return;
    }
    sysLogPrintf(0, "web services: unhandled %s (%s)", method, arg ? arg : "");
}
