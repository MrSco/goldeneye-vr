/*
 * Browser platform services bridge (port/pc/pc_services.cpp counterpart).
 * Routes lobby commands (list, create, join, offer, answer, refresh, phase,
 * devices, reload, quickplay, stop, leave) to browser fetch() + WebSocket via
 * JS in app.js, and buffers incoming one-line events for vr_menus.cpp.
 */
#include <cstdio>
#include <cstring>
#include <ctime>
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
std::string g_reportStatus = "idle";   // reportStatus: the browser sends no reports; Save gives a download

std::string readWhole(const char *path)
{
    std::string out;
    if (FILE *f = fopen(path, "rb")) {
        char buf[65536];
        size_t n;
        while ((n = fread(buf, 1, sizeof(buf), f)) > 0) out.append(buf, n);
        fclose(f);
    }
    return out;
}

std::string decodeUrl64(const std::string &in)
{
    std::string out;
    unsigned value = 0;
    int bits = 0;
    for (char c : in) {
        int v = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52
              : c == '-' ? 62 : c == '_' ? 63 : -1;
        if (v < 0) continue;
        value = (value << 6) | (unsigned)v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back((char)((value >> bits) & 0xff));
        }
    }
    return out;
}
}

/* the file, handed to the browser as a download (it lands in the player's Downloads) */
EM_JS(int, gevr_js_download_text, (const char *name, const char *data, int size), {
    try {
        const bytes = HEAPU8.slice(Number(data), Number(data) + size);
        const blob = new Blob([bytes], {type: 'text/plain'});
        const a = document.createElement('a');
        a.href = URL.createObjectURL(blob);
        a.download = UTF8ToString(Number(name));
        document.body.appendChild(a);
        a.click();
        setTimeout(() => { URL.revokeObjectURL(a.href); a.remove(); }, 10000);
        return 1;
    } catch (e) {
        console.warn('debug report download failed', e);
        return 0;
    }
});

/*
 * Options' and the hack notice's Save debug report (vr_menus.cpp gevrHackHelp,
 * "save|note64|player64|build"): the browser has no report uploader, so the same
 * text the PC would send (the ini, the run before this one, this run) becomes a
 * download for a GitHub issue. The game's folder is /data (main.c).
 */
static void webSaveReport(const std::string &arg)
{
    const size_t a = arg.find('|', 5), b = a == std::string::npos ? a : arg.find('|', a + 1);
    const std::string note = a == std::string::npos ? std::string() : decodeUrl64(arg.substr(5, a - 5));
    const std::string player = b == std::string::npos ? std::string() : decodeUrl64(arg.substr(a + 1, b - a - 1));
    const std::string build = b == std::string::npos ? std::string() : arg.substr(b + 1);
    char stamp[64], name[64];
    const time_t now = time(nullptr);
    struct tm tmv;
    localtime_r(&now, &tmv);
    strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", &tmv);
    strftime(name, sizeof(name), "gevr-report-%Y%m%d-%H%M%S.txt", &tmv);
    std::string text = "GoldenEye VR debug report (saved, not sent)\n";
#ifdef GEVR_APP_VERSION
    text += std::string("Version: ") + GEVR_APP_VERSION + "\n";
#endif
    text += "Build: " + build + "\nDevice: web browser\nPlayer: " + player + "\nNote: " + note + "\nSaved: " + stamp + "\n\n";
    text += "=== goldeneye-vr.ini ===\n" + readWhole("goldeneye-vr.ini") + "\n";
    text += "=== previous game run ===\n" + readWhole("gevr.prev.log") + "\n";
    text += "=== current game run ===\n" + readWhole("gevr.log") + "\n";
    if (gevr_js_download_text(name, text.data(), (int)text.size())) {
        g_reportStatus = std::string("saved:Downloads/") + name;
        sysLogPrintf(0, "reports: saved the debug report as the download %s (%zu bytes)", name, text.size());
    } else {
        g_reportStatus = "error:The browser refused the download.";
    }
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
    if (!strcmp(method, "reportStatus")) return g_reportStatus;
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
    if (!strcmp(method, "reportCommand") && arg && !strncmp(arg, "save|", 5)) {
        webSaveReport(arg);
        return;
    }
    if (!strcmp(method, "updaterCommand") || !strcmp(method, "modsCommand") || !strcmp(method, "reportCommand")) {
        return;
    }
    sysLogPrintf(0, "web services: unhandled %s (%s)", method, arg ? arg : "");
}
