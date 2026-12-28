/*
 * The internet lobby for the PC game (docs/pc-platforms.md P3): a port of the
 * Quest's android/app/src/main/java/com/gevr/port/LobbyClient.java.
 *
 * The launcher (port/vr/vr_menus.cpp) sends it one-line commands and reads
 * one-line events, through pc_services.cpp as it reaches Java on the Quest:
 *
 *   create|visibility|name|version|stage|weapons|maxPlayers[|vrOnly[|campaign[|transport]]]   CREATED|code|ownerToken
 *   resume|code|ownerToken|maxPlayers|phase|players[|name[|transport]]     CREATED|code|ownerToken
 *   refresh|players|open[|maxPlayers[|vrOnly[|flatPlayers]]]   devices|key@build,...   reload|handOnly|buttonPlayers
 *   spectators|allow   (the host's "Allow spectators": allowSpectators with the heartbeat)
 *   match|stage|weapons|scenario   (the game as it is now: stage, weapons and scenario with the
 *       heartbeat, so the list shows the mode and the map the host changed in the lobby)
 *   phase|warmup|players   stop   leave
 *   list|version[|inputClass[|hideFlat[|transport]]]
 *       LIST_BEGIN, LOBBY|code|name|stage|weapons|players|max|phase|flatPlayers|vrOnly|campaign|dedicated|handOnly|buttonPlayers|spectators|scenario|ping, LIST_END
 *       (spectators: the row's allowSpectators, 1 or 0; -1 an older service did not say;
 *        scenario: a deathmatch's scenario, -1 not said;
 *        ping: about the way to the host in ms, -1 not known, -2 a service that says none)
 *   join|code|version[|inputClass]   JOINED|joinId|user|credential|hostTransport|code
 *   quickplay|version|inputClass[|hideFlat[|campaign[|transport]]]   QUICKPLAY_JOIN|code|name, QUICKPLAY_HOST
 * (vrOnly and inputClass: "VR players only"; a flat player neither sees nor joins one.
 *  flatPlayers and hideFlat: a VR player may hide games with flat players in them.
 *  transport, from the launcher: what this build speaks, "both" with WebRTC (net_ice.cpp)
 *  and none without; the service then lists browser-hosted games for it. hostTransport:
 *  what the game's host speaks, "webrtc" for a browser, so the launcher picks the link)
 *   offer|sdp64         answer|joinId|sdp64
 *   (polled)            HOST_PEER|id|offer64|user|credential, ANSWER|joinId|sdp64,
 *                       LOBBY_LOST|code|why, ERROR|message
 *
 * Same worker model: one thread runs the commands in order and polls every
 * 2 s (heartbeat every 15 s, join requests every 4 s while waiting and 10 s
 * in a match, an answer for a sent offer). HTTPS is WinHTTP, as Dab's Mod's
 * ghostnet.c does it; JSON is Dab's bounded span reader (netlobby.c) with
 * strings unescaped in full, since offers and answers are SDP. Both live in
 * pc_http.cpp now, shared with the other services.
 */

#include <string>
#include <deque>
#include <set>
#include <vector>
#include <algorithm>
#include <mutex>
#include <thread>
#include <condition_variable>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "pc_http.h"

extern "C" void sysLogPrintf(int level, const char *fmt, ...);

using namespace pcnet;   // the JSON, Base64 and HTTPS the PC services share (pc_http.h)

namespace {

/* devices|key@build,... as the Worker takes it: [{device, build}], at most eight,
 * odd entries left out (LobbyClient.java devicesJson). */
std::string devicesJson(const std::string &devices)
{
    std::string out = "[";
    int n = 0;
    size_t start = 0;
    while (start <= devices.size() && !devices.empty()) {
        size_t end = devices.find(',', start);
        if (end == std::string::npos) end = devices.size();
        const std::string entry = devices.substr(start, end - start);
        const size_t at = entry.find('@');
        const std::string key = entry.substr(0, at);
        const std::string build = at == std::string::npos ? "" : entry.substr(at + 1);
        bool ok = !key.empty() && key.size() <= 16 && build.size() <= 23 && n < 8;
        for (char c : key) ok = ok && ((c >= 'a' && c <= 'z') || c == '-');
        for (char c : build) ok = ok && ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || c == '.' || c == '-');
        if (ok) {
            out += std::string(n ? "," : "") + "{\"device\":\"" + key + "\",\"build\":\"" + build + "\"}";
            n++;
        }
        start = end + 1;
    }
    return out + "]";
}

/* GEVR_LOBBY_URL: a test's lobby service (tools/gevr_lobby_bridge.py takes the same). */
const std::string &base()
{
    static const std::string url = envOr("GEVR_LOBBY_URL", "https://lobbies.goldeneyevr.com/v1/lobbies");
    return url;
}

/* Push signaling (the Worker's /socket, LobbyClient.java's LobbySocket): offers and
 * answers arrive at once, and the host's heartbeat rides the socket. Polling is the
 * fallback whenever there is no socket. */
std::string socketBase()
{
    const std::string &b = base();
    if (b.rfind("https://", 0) == 0) return "wss://" + b.substr(8);
    if (b.rfind("http://", 0) == 0) return "ws://" + b.substr(7);
    return b;
}
const long long kSocketRetryMs = 60000;   // after a failed or dropped host socket
const long long kSocketPingMs = 30000;    // the Worker answers "ping" without waking
const int kSocketSilenceMs = 75000;       // nothing heard this long: the socket is dead
const long long kStateReplyMs = 10000;    // a heartbeat unanswered this long: back to HTTP

/* The reply's JSON object; throws HttpError as LobbyClient.http does (status >= 400,
 * the reply's "error" when it has one, status 0 for a network failure). */
#ifdef GEVR_LOBBY_TEST_HTTP   /* port/tests/pc_lobby_native.cpp: a fake service, nothing sent */
std::string GEVR_LOBBY_TEST_HTTP(const char *method, const std::string &url, const std::string *body, const std::string &token);
#endif
std::string http(const char *method, const std::string &url, const std::string *body, const std::string &token)
{
#ifdef GEVR_LOBBY_TEST_HTTP
    return GEVR_LOBBY_TEST_HTTP(method, url, body, token);
#else
    return httpJson(method, url, body, token);
#endif
}

/* ---- LobbyClient ---- */

class LobbyClient {
public:
    LobbyClient() : worker_(&LobbyClient::run, this) {}

    std::string event()
    {
        std::lock_guard<std::mutex> lock(eventsLock_);
        if (events_.empty()) return std::string();
        std::string e = events_.front();
        events_.pop_front();
        return e;
    }

    void command(const std::string &raw)
    {
        std::lock_guard<std::mutex> lock(cmdLock_);
        commands_.push_back(raw);
        cmdWake_.notify_one();
    }

    /* Wait behind queued commands for the lobby's removal, up to ms (the app is quitting). */
    void stopAndWait(int ms)
    {
        command("stop");
        const long long until = nowMs() + ms;
        for (;;) {
            {
                std::lock_guard<std::mutex> lock(cmdLock_);
                if (commands_.empty() && !busy_) break;
            }
            if (nowMs() >= until) {
                sysLogPrintf(1, "lobby: removal not confirmed within %d ms", ms);
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
    }

private:
    void push(const std::string &e)
    {
        std::lock_guard<std::mutex> lock(eventsLock_);
        events_.push_back(e);
    }

    void error(const std::string &message)
    {
        sysLogPrintf(1, "lobby: %s", message.c_str());
        push("ERROR|" + clean(message));
    }

    void run()
    {
        long long nextPoll = nowMs() + 2000;
        for (;;) {
            std::string cmd;
            {
                std::unique_lock<std::mutex> lock(cmdLock_);
                cmdWake_.wait_for(lock, std::chrono::milliseconds(std::max(0LL, nextPoll - nowMs())),
                                  [this] { return !commands_.empty() || !socketInbox_.empty(); });
                if (commands_.empty() && !socketInbox_.empty()) {
                    SocketEvent ev = std::move(socketInbox_.front());
                    socketInbox_.pop_front();
                    lock.unlock();
                    try { socketEvent(ev); }
                    catch (const HttpError &e) { error("Lobby service: " + e.message); }
                    catch (...) { error("Lobby service: failed"); }
                    continue;
                }
                if (!commands_.empty()) {
                    cmd = commands_.front();
                    commands_.pop_front();
                    busy_ = true;
                }
            }
            if (!cmd.empty()) {
                try { execute(cmd); }
                catch (const HttpError &e) { error("Lobby service: " + e.message); }
                catch (...) { error("Lobby service: failed"); }
                std::lock_guard<std::mutex> lock(cmdLock_);
                busy_ = false;
                continue;
            }
            if (nowMs() >= nextPoll) {
                poll();
                nextPoll = nowMs() + 2000;
            }
        }
    }

    static bool validTransport(const std::string &t) { return t == "juice" || t == "webrtc" || t == "both"; }
    /* The lobby service refuses "in_progress" with fewer than 2 players (HTTP 400). */
    static std::string effectivePhase(const std::string &phase, int players)
    {
        return phase == "in_progress" && players < 2 ? "warmup" : phase;
    }

    // What a game's host speaks (GET /v1/lobbies/:code): "webrtc" for a browser host,
    // "both" or "juice" for a native one. An older service or a failed look-up: juice,
    // as every host spoke before.
    std::string lobbyTransport(const std::string &code, int version)
    {
        try {
            const std::string reply = http("GET", base() + "/" + code + "?version=" + std::to_string(version), nullptr, "");
            jspan obj;
            jsonParse(reply, &obj);
            const std::string t = jsonGetStr(obj, "transport", "juice");
            return validTransport(t) ? t : "juice";
        } catch (const HttpError &) {
            return "juice";
        }
    }

    void execute(const std::string &raw)
    {
        const std::vector<std::string> f = splitBar(raw);
        const std::string &c = f[0];
        if (c == "create") {
            if (f.size() < 7 || f.size() > 10) return;
            stop();
            name_ = f[2];
            lastKeepalive_ = nowMs();
            players_ = 1;
            maxPlayers_ = atoi(f[6].c_str());
            open_ = true;
            phase_ = "waiting";
            pendingCreate_ = "{\"visibility\":" + q(f[1]) + ",\"name\":" + q(f[2]) + ",\"version\":" + std::to_string(atoi(f[3].c_str()))
                + ",\"stage\":" + std::to_string(atoi(f[4].c_str())) + ",\"weapons\":" + std::to_string(atoi(f[5].c_str()))
                + ",\"maxPlayers\":" + std::to_string(atoi(f[6].c_str()));
            vrOnly_ = f.size() >= 8 ? (f[7] == "1" ? 1 : 0) : -1;
            flatPlayers_ = -1;
            handOnly_ = -1;
            buttonPlayers_ = -1;
            spectators_ = -1;
            matchStage_ = matchWeapons_ = matchScenario_ = -1;
            devicesKnown_ = false;
            if (vrOnly_ >= 0) pendingCreate_ += std::string(",\"vrOnly\":") + (vrOnly_ ? "true" : "false");
            // the game's campaign (gevr_romlayout.h GEVR_CAMPAIGN_*): a ROM hack's co-op game says which
            if (f.size() >= 9) pendingCreate_ += ",\"campaign\":" + std::to_string(atoi(f[8].c_str()));
            // what the host speaks ("both": it answers a browser's WebRTC offer too); none is juice
            transport_ = f.size() == 10 && validTransport(f[9]) ? f[9] : "";
            if (!transport_.empty()) pendingCreate_ += ",\"transport\":" + q(transport_);
            pendingCreate_ += "}";
            registerPending();
        } else if (c == "stop") {
            stop();
        } else if (c == "leave") {
            forget();   // a host leaving players behind: the lobby stays for the one they elect
        } else if (c == "resume") {
            if (f.size() < 6 || f.size() > 8) return;
            pendingCreate_.clear();
            code_ = f[1];
            ownerToken_ = f[2];
            name_ = f.size() >= 7 ? f[6] : "";
            transport_ = f.size() >= 8 && validTransport(f[7]) ? f[7] : "";
            lastKeepalive_ = nowMs();
            heartbeatPaused_ = false;
            maxPlayers_ = atoi(f[3].c_str());
            vrOnly_ = -1;   // the Worker keeps it; the next refresh says it again
            flatPlayers_ = -1;
            handOnly_ = -1;
            buttonPlayers_ = -1;
            spectators_ = -1;
            matchStage_ = matchWeapons_ = matchScenario_ = -1;
            devicesKnown_ = false;
            phase_ = f[4];
            players_ = atoi(f[5].c_str());
            open_ = players_ < maxPlayers_;
            joinId_.clear();
            joinToken_.clear();
            offerSent_ = answerReceived_ = false;
            hosting_ = true;
            nextHeartbeat_ = nextRequests_ = 0;
            seenRequests_.clear();
            push("CREATED|" + code_ + "|" + ownerToken_);
        } else if (c == "refresh") {
            lastKeepalive_ = nowMs();
            if (f.size() >= 3 && f.size() <= 6) {
                const int newPlayers = atoi(f[1].c_str());
                const bool newOpen = f[2] == "1";
                const int newMax = f.size() >= 4 ? atoi(f[3].c_str()) : maxPlayers_;
                const int newVrOnly = f.size() >= 5 ? (f[4] == "1" ? 1 : 0) : vrOnly_;
                const int newFlat = f.size() == 6 ? std::max(0, std::min(atoi(f[5].c_str()), newPlayers)) : flatPlayers_;
                if (newPlayers != players_ || newOpen != open_ || newMax != maxPlayers_ || newVrOnly != vrOnly_ ||
                    newFlat != flatPlayers_) {
                    players_ = newPlayers;
                    open_ = newOpen;
                    maxPlayers_ = newMax;
                    vrOnly_ = newVrOnly;
                    flatPlayers_ = newFlat;
                    nextHeartbeat_ = 0;
                }
            }
        } else if (c == "reload") {
            // "Hand reload only" and how many reload with the button: passed on when they change
            if (f.size() == 3) {
                const int nextHand = f[1] == "1" ? 1 : 0;
                const int nextButton = std::max(0, atoi(f[2].c_str()));
                if (nextHand != handOnly_ || nextButton != buttonPlayers_) {
                    handOnly_ = nextHand;
                    buttonPlayers_ = nextButton;
                    nextHeartbeat_ = 0;
                }
            }
        } else if (c == "spectators") {
            // the host's "Allow spectators": passed on when it changes
            if (f.size() == 2) {
                const int next = f[1] == "1" ? 1 : 0;
                if (next != spectators_) {
                    spectators_ = next;
                    nextHeartbeat_ = 0;
                }
            }
        } else if (c == "match") {
            // the game as it is now (stage, weapon set, scenario): passed on when it changes
            if (f.size() == 4) {
                const int stage = std::max(0, std::min(atoi(f[1].c_str()), 255));
                const int weapons = std::max(0, std::min(atoi(f[2].c_str()), 255));
                const int scenario = std::max(0, std::min(atoi(f[3].c_str()), 255));
                if (stage != matchStage_ || weapons != matchWeapons_ || scenario != matchScenario_) {
                    matchStage_ = stage;
                    matchWeapons_ = weapons;
                    matchScenario_ = scenario;
                    nextHeartbeat_ = 0;
                }
            }
        } else if (c == "devices") {
            // what each person runs: passed on with the next heartbeat when it changes
            const std::string next = f.size() >= 2 ? f[1] : "";
            if (!devicesKnown_ || next != devices_) {
                devices_ = next;
                devicesKnown_ = true;
                nextHeartbeat_ = 0;
            }
        } else if (c == "phase") {
            lastKeepalive_ = nowMs();
            if (f.size() == 3 && (f[1] == "lobby" || f[1] == "warmup" || f[1] == "in_progress")) {
                phase_ = f[1];
                players_ = atoi(f[2].c_str());
                open_ = players_ < maxPlayers_;
                nextHeartbeat_ = nextRequests_ = 0;
            }
        } else if (c == "list") {
            const int version = atoi(f.size() > 1 ? f[1].c_str() : "0");
            std::string input = f.size() > 2 && !f[2].empty() ? "&inputClass=" + std::to_string(atoi(f[2].c_str())) : "";
            if (f.size() > 3 && f[3] == "1") input += "&hideFlat=1";
            if (f.size() > 4 && validTransport(f[4])) input += "&transport=" + f[4];
            const std::string reply = http("GET", base() + "?version=" + std::to_string(version) + input, nullptr, "");
            jspan obj, rows, row, field;
            jsonParse(reply, &obj);
            push("LIST_BEGIN");
            int listed = 0;
            if (jsonGet(obj, "lobbies", &rows)) {
                for (int i = 0; jsonAt(rows, i, &row); i++, listed++) {
                    push("LOBBY|" + jsonGetStr(row, "code") + "|" + clean(jsonGetStr(row, "name")) + "|"
                         + std::to_string(jsonGetInt(row, "stage", 0)) + "|" + std::to_string(jsonGetInt(row, "weapons", 0)) + "|"
                         + std::to_string(jsonGetInt(row, "players", 0)) + "|" + std::to_string(jsonGetInt(row, "maxPlayers", 0)) + "|"
                         + jsonGetStr(row, "phase", "waiting") + "|"
                         + std::to_string(jsonGetInt(row, "flatPlayers", -1)) + "|" + (jsonGetBool(row, "vrOnly", false) ? "1" : "0")
                         + "|" + std::to_string(jsonGetInt(row, "campaign", 0))
                         + "|" + (jsonGetBool(row, "dedicated", false) ? "1" : "0")
                         + "|" + (jsonGetBool(row, "handReloadOnly", false) ? "1" : "0")
                         + "|" + std::to_string(jsonGetInt(row, "buttonPlayers", -1))
                         + "|" + (!jsonGet(row, "allowSpectators", &field) ? "-1" : jsonGetBool(row, "allowSpectators", true) ? "1" : "0")
                         + "|" + std::to_string(jsonGetInt(row, "scenario", -1))
                         + "|" + (!jsonGet(row, "ping", &field) ? "-2" : std::to_string(jsonInt(field, -1))));
                }
            }
            push("LIST_END");
            sysLogPrintf(0, "lobby: %d open games (version %d)", listed, version);
        } else if (c == "join") {
            if (f.size() != 3 && f.size() != 4) return;
            closeJoinSocket();
            joinId_.clear();
            joinToken_.clear();
            offerSent_ = answerReceived_ = false;
            std::string requested = f[1];
            while (!requested.empty() && requested.back() == ' ') requested.pop_back();
            while (!requested.empty() && requested.front() == ' ') requested.erase(0, 1);
            for (char &ch : requested) ch = (char)toupper((unsigned char)ch);
            std::string body = "{\"version\":" + std::to_string(atoi(f[2].c_str()));
            if (f.size() == 4 && !f[3].empty()) body += ",\"inputClass\":" + std::to_string(atoi(f[3].c_str()));
            body += "}";
            const std::string hostTransport = lobbyTransport(requested, atoi(f[2].c_str()));
            const std::string reply = http("POST", base() + "/" + requested + "/joins", &body, "");
            jspan obj;
            jsonParse(reply, &obj);
            joinId_ = jsonGetStr(obj, "id");
            joinToken_ = jsonGetStr(obj, "joinToken");
            code_ = requested;
            push("JOINED|" + joinId_ + "|" + relayCredentials("{\"id\":" + q(joinId_) + "}", joinToken_) + "|" + hostTransport + "|" + requested);
        } else if (c == "offer") {
            if (f.size() != 2 || joinId_.empty()) return;
            const std::string body = "{\"sdp\":" + q(decode64(f[1])) + "}";
            http("PUT", base() + "/" + code_ + "/joins/" + joinId_ + "/offer", &body, joinToken_);
            // an answer stored before the socket opens is sent on connect; without a socket, poll
            joinSocket_ = openSocket(socketBase() + "/" + code_ + "/socket?join=" + joinId_, joinToken_);
            offerSent_ = true;
        } else if (c == "answer") {
            if (f.size() != 3 || !hosting_) return;
            const std::string body = "{\"sdp\":" + q(decode64(f[2])) + "}";
            http("PUT", base() + "/" + code_ + "/joins/" + f[1] + "/answer", &body, ownerToken_);
        } else if (c == "quickplay") {
            // quickplay|version|inputClass[|hideFlat[|campaign[|transport]]]
            const int version = atoi(f.size() > 1 ? f[1].c_str() : "0");
            const std::string inputClassStr = f.size() > 2 ? f[2] : "";
            const bool hideFlat = f.size() > 3 && f[3] == "1";
            const int campaign = f.size() > 4 ? atoi(f[4].c_str()) : 0;
            const std::string transport = f.size() > 5 && validTransport(f[5]) ? f[5] : "";
            std::string body = "{\"version\":" + std::to_string(version);
            if (!inputClassStr.empty()) body += ",\"inputClass\":" + std::to_string(atoi(inputClassStr.c_str()));
            if (hideFlat) body += ",\"hideFlat\":true";
            if (!transport.empty()) body += ",\"transport\":" + q(transport);
            body += ",\"campaign\":" + std::to_string(campaign) + "}";
            bool matched = false;
            try {
                const std::string reply = http("POST", base() + "/quickplay", &body, "");
                jspan obj;
                jsonParse(reply, &obj);
                const std::string action = jsonGetStr(obj, "action");
                const std::string roomCode = jsonGetStr(obj, "code");
                const std::string roomName = clean(jsonGetStr(obj, "name"));
                if (action == "join" && !roomCode.empty()) {
                    push("QUICKPLAY_JOIN|" + roomCode + "|" + roomName);
                    matched = true;
                } else if (action == "host") {
                    push("QUICKPLAY_HOST");
                    matched = true;
                }
            } catch (const HttpError &) {
                // Server endpoint not yet deployed or unreachable: fall back to client-side list matching.
            }
            if (!matched) {
                std::string qstr = "?version=" + std::to_string(version);
                if (!inputClassStr.empty()) qstr += "&inputClass=" + std::to_string(atoi(inputClassStr.c_str()));
                if (hideFlat) qstr += "&hideFlat=1";
                if (!transport.empty()) qstr += "&transport=" + transport;
                const std::string reply = http("GET", base() + qstr, nullptr, "");
                jspan obj, rows, row;
                jsonParse(reply, &obj);
                std::string bestCode, bestName;
                int bestScore = -1;
                if (jsonGet(obj, "lobbies", &rows)) {
                    for (int i = 0; jsonAt(rows, i, &row); i++) {
                        const int players = jsonGetInt(row, "players", 0);
                        const int maxP = jsonGetInt(row, "maxPlayers", 0);
                        const int camp = jsonGetInt(row, "campaign", 0);
                        const std::string code = jsonGetStr(row, "code");
                        const std::string phase = jsonGetStr(row, "phase", "waiting");
                        const bool dedicated = jsonGetBool(row, "dedicated", false);
                        if (code.empty() || maxP <= 0 || players >= maxP || camp != campaign) continue;
                        // Prefer populated open rooms, then dedicated servers, then waiting lobbies
                        int score = players * 100 + (dedicated ? 25 : 0) + (phase == "warmup" || phase == "lobby" ? 10 : 0);
                        if (score > bestScore) {
                            bestScore = score;
                            bestCode = code;
                            bestName = clean(jsonGetStr(row, "name"));
                        }
                    }
                }
                if (!bestCode.empty())
                    push("QUICKPLAY_JOIN|" + bestCode + "|" + bestName);
                else
                    push("QUICKPLAY_HOST");
            }
        }
    }

    void poll()
    {
        try {
            const long long now = nowMs();
            const bool keepalive = now - lastKeepalive_ <= 60000;
            if (hosting_ || !pendingCreate_.empty()) {
                if (!keepalive && !heartbeatPaused_) {
                    sysLogPrintf(0, "lobby: heartbeat paused for %s: no keepalive for 60 s", code_.c_str());
                    heartbeatPaused_ = true;
                } else if (keepalive && heartbeatPaused_) {
                    sysLogPrintf(0, "lobby: heartbeat resumed for %s", code_.c_str());
                    heartbeatPaused_ = false;
                    nextHeartbeat_ = nextRequests_ = 0;
                }
            }
            if (!pendingCreate_.empty() && keepalive) registerPending();
            if (hosting_ && !code_.empty()) {
                if (!keepalive) {
                    closeSockets();
                    return;
                }
                if (!hostSocket_ && now >= nextSocketTry_) {
                    hostSocket_ = openSocket(socketBase() + "/" + code_ + "/socket", ownerToken_);
                    if (!hostSocket_) nextSocketTry_ = nowMs() + kSocketRetryMs;
                }
                if (hostSocket_ && stateSentAt_ > 0 && nowMs() - stateSentAt_ > kStateReplyMs) {
                    sysLogPrintf(1, "lobby: the socket did not answer a heartbeat; polling again");
                    dropHostSocket("unanswered");
                }
                if (nowMs() >= nextHeartbeat_) {
                    std::string state = "{\"players\":" + std::to_string(players_) + ",\"open\":" + (open_ ? "true" : "false")
                        + ",\"phase\":" + q(effectivePhase(phase_, players_)) + ",\"maxPlayers\":" + std::to_string(maxPlayers_);
                    if (vrOnly_ >= 0) state += std::string(",\"vrOnly\":") + (vrOnly_ ? "true" : "false");
                    if (flatPlayers_ >= 0) state += ",\"flatPlayers\":" + std::to_string(std::min(flatPlayers_, players_));
                    if (handOnly_ >= 0) state += std::string(",\"handReloadOnly\":") + (handOnly_ ? "true" : "false");
                    if (buttonPlayers_ >= 0) state += ",\"buttonPlayers\":" + std::to_string(std::min(buttonPlayers_, players_));
                    if (spectators_ >= 0) state += std::string(",\"allowSpectators\":") + (spectators_ ? "true" : "false");
                    if (matchStage_ >= 0)
                        state += ",\"stage\":" + std::to_string(matchStage_) + ",\"weapons\":" + std::to_string(matchWeapons_) +
                                 ",\"scenario\":" + std::to_string(matchScenario_);
                    if (devicesKnown_) state += ",\"devices\":" + devicesJson(devices_);
                    if (!name_.empty()) state += ",\"name\":" + q(name_);
                    if (!transport_.empty()) state += ",\"transport\":" + q(transport_);
                    state += "}";
                    bool sent = false;
                    if (hostSocket_) {
                        if (hostSocket_->send("{\"type\":\"state\"," + state.substr(1))) {
                            stateSentAt_ = nowMs();
                            sent = true;
                        } else {
                            dropHostSocket("send failed");
                        }
                    }
                    if (!sent) {
                        try { http("PUT", base() + "/" + code_, &state, ownerToken_); }
                        catch (const HttpError &e) { if (lost(e)) return; throw; }
                    }
                    nextHeartbeat_ = nowMs() + 15000;
                }
                pingSockets();
                // with a socket the Worker sends each request itself (the pending ones on connect)
                if (!hostSocket_ && open_ && nowMs() >= nextRequests_) {
                    std::string reply;
                    try { reply = http("GET", base() + "/" + code_ + "/joins", nullptr, ownerToken_); }
                    catch (const HttpError &e) { if (lost(e)) return; throw; }
                    nextRequests_ = nowMs() + (phase_ == "waiting" ? 4000 : 10000);
                    jspan obj, reqs, r;
                    jsonParse(reply, &obj);
                    if (jsonGet(obj, "requests", &reqs)) {
                        for (int i = 0; jsonAt(reqs, i, &r); i++) hostPeer(jsonGetStr(r, "id"), jsonGetStr(r, "offer"));
                    }
                }
            } else if (!joinId_.empty() && offerSent_ && !answerReceived_ && joinSocket_) {
                pingSockets();
            } else if (!joinId_.empty() && offerSent_ && !answerReceived_) {
                const std::string reply = http("GET", base() + "/" + code_ + "/joins/" + joinId_ + "/answer", nullptr, joinToken_);
                jspan obj, answer;
                jsonParse(reply, &obj);
                if (jsonGet(obj, "answer", &answer) && !jsonIsNull(answer)) {
                    std::string sdp;
                    jsonStr(answer, &sdp);
                    push("ANSWER|" + joinId_ + "|" + encode64(sdp));
                    answerReceived_ = true;
                }
            }
            lastError_.clear();
        } catch (const HttpError &e) {
            const std::string message = "Lobby service: " + e.message;
            if (message != lastError_) error(message);
            lastError_ = message;
        }
    }

    void hostPeer(const std::string &id, const std::string &offer)
    {
        if (id.empty() || seenRequests_.count(id)) return;
        push("HOST_PEER|" + id + "|" + encode64(offer) + "|" + relayCredentials("{}", ownerToken_));
        seenRequests_.insert(id);
    }

    struct SocketEvent {
        std::shared_ptr<WebSocket> from;
        bool closed;
        std::string text;   // the message, or why it closed
    };

    void postSocket(SocketEvent ev)
    {
        std::lock_guard<std::mutex> lock(cmdLock_);
        socketInbox_.push_back(std::move(ev));
        cmdWake_.notify_one();
    }

    /* A push socket with its reader thread, or null (and the caller polls). */
    std::shared_ptr<WebSocket> openSocket(const std::string &url, const std::string &token)
    {
#ifdef GEVR_LOBBY_TEST_HTTP
        if (!getenv("GEVR_LOBBY_URL")) return nullptr;   // the fake service has no socket: poll
#endif
        std::string why;
        std::shared_ptr<WebSocket> socket = webSocketOpen(url, token, kSocketSilenceMs, &why);
        const bool join = url.find("?join=") != std::string::npos;
        if (!socket) {
            sysLogPrintf(1, "lobby: socket unavailable, polling instead: %s", why.c_str());
            return nullptr;
        }
        sysLogPrintf(0, "lobby: socket open (%s)", join ? "join" : "host");
        lastSocketPing_ = nowMs();
        std::thread([this, socket] {
            std::string text, why;
            while (socket->receive(&text, &why)) postSocket({socket, false, text});
            postSocket({socket, true, why});
        }).detach();   // the client lives as long as the process
        return socket;
    }

    /* On the worker thread, as everything that touches the lobby state. */
    void socketEvent(const SocketEvent &ev)
    {
        if (!ev.from || (ev.from != hostSocket_ && ev.from != joinSocket_)) return;   // an old socket's
        if (ev.closed) {
            if (ev.from == hostSocket_) dropHostSocket(ev.text);
            else {
                sysLogPrintf(0, "lobby: join socket closed (%s)", ev.text.c_str());
                joinSocket_.reset();
            }
            return;
        }
        if (ev.text == "pong") return;
        jspan obj;
        if (!jsonParse(ev.text, &obj)) return;
        const std::string type = jsonGetStr(obj, "type");
        if (ev.from == hostSocket_ && type == "request") {
            hostPeer(jsonGetStr(obj, "id"), jsonGetStr(obj, "offer"));
        } else if (ev.from == hostSocket_ && type == "state") {
            stateSentAt_ = 0;
            const int status = (int)jsonGetInt(obj, "status", 200);
            if (status >= 400) {
                const HttpError e{status, jsonGetStr(obj, "error", ("HTTP " + std::to_string(status)).c_str())};
                if (!lost(e)) error("Lobby service: " + e.message);
            }
        } else if (ev.from == joinSocket_ && type == "answer" && !answerReceived_) {
            push("ANSWER|" + joinId_ + "|" + encode64(jsonGetStr(obj, "answer")));
            answerReceived_ = true;
            closeJoinSocket();
        }
    }

    void dropHostSocket(const std::string &why)
    {
        std::shared_ptr<WebSocket> socket = std::move(hostSocket_);
        hostSocket_.reset();
        if (socket) {
            sysLogPrintf(0, "lobby: socket closed (%s); polling, socket again in %lld s", why.c_str(), kSocketRetryMs / 1000);
            socket->close();
        }
        stateSentAt_ = 0;
        nextSocketTry_ = nowMs() + kSocketRetryMs;
        nextHeartbeat_ = nextRequests_ = 0;   // the last heartbeat may not have landed
    }

    void closeJoinSocket()
    {
        std::shared_ptr<WebSocket> socket = std::move(joinSocket_);
        joinSocket_.reset();
        if (socket) socket->close();
    }

    void closeSockets()
    {
        std::shared_ptr<WebSocket> socket = std::move(hostSocket_);
        hostSocket_.reset();
        if (socket) socket->close();
        stateSentAt_ = 0;
        nextSocketTry_ = 0;
        closeJoinSocket();
    }

    void pingSockets()
    {
        if (nowMs() - lastSocketPing_ < kSocketPingMs) return;
        lastSocketPing_ = nowMs();
        if (hostSocket_) hostSocket_->send("ping");   // a failure ends the socket: its reader says so
        if (joinSocket_) joinSocket_->send("ping");
    }

    /* TURN is a fallback: a refused relay leaves "|" and ICE gathers STUN only. */
    std::string relayCredentials(const std::string &body, const std::string &token)
    {
        try {
            const std::string reply = http("POST", base() + "/" + code_ + "/turn", &body, token);
            jspan obj;
            jsonParse(reply, &obj);
            return clean(jsonGetStr(obj, "username")) + "|" + clean(jsonGetStr(obj, "credential"));
        } catch (const HttpError &e) {
            sysLogPrintf(1, "lobby: relay credentials unavailable; direct connection only: %s", e.message.c_str());
            return "|";
        }
    }

    void registerPending()
    {
        if (pendingCreate_.empty()) return;
        const std::string body = pendingCreate_;
        const std::string reply = http("POST", base(), &body, "");
        jspan obj;
        jsonParse(reply, &obj);
        code_ = jsonGetStr(obj, "code");
        ownerToken_ = jsonGetStr(obj, "ownerToken");
        pendingCreate_.clear();
        hosting_ = true;
        nextHeartbeat_ = nextRequests_ = 0;
        seenRequests_.clear();
        push("CREATED|" + code_ + "|" + ownerToken_);
    }

    void stop()
    {
        pendingCreate_.clear();
        if (hosting_ && !code_.empty()) {
            try {
                http("DELETE", base() + "/" + code_, nullptr, ownerToken_);
                sysLogPrintf(0, "lobby: removed %s", code_.c_str());
            } catch (const HttpError &e) {
                if (e.status == 404 || e.status == 410) sysLogPrintf(0, "lobby: %s already gone (HTTP %d)", code_.c_str(), e.status);
                else sysLogPrintf(1, "lobby: failed to remove %s: %s", code_.c_str(), e.message.c_str());
            }
        }
        forget();
    }

    void forget()
    {
        closeSockets();
        pendingCreate_.clear();
        hosting_ = false;
        phase_ = "waiting";
        code_.clear();
        ownerToken_.clear();
        name_.clear();
        transport_.clear();
        lastKeepalive_ = 0;
        heartbeatPaused_ = false;
        joinId_.clear();
        joinToken_.clear();
        offerSent_ = answerReceived_ = false;
        seenRequests_.clear();
    }

    bool lost(const HttpError &e)
    {
        if (!hosting_ || (e.status != 404 && e.status != 410)) return false;
        const std::string lostCode = code_;
        sysLogPrintf(0, "lobby: %s is gone (HTTP %d: %s)", lostCode.c_str(), e.status, e.message.c_str());
        forget();
        push("LOBBY_LOST|" + lostCode + "|" + clean(e.message));
        return true;
    }

    std::mutex eventsLock_, cmdLock_;
    std::condition_variable cmdWake_;
    std::deque<std::string> events_, commands_;
    std::deque<SocketEvent> socketInbox_;   // under cmdLock_
    std::shared_ptr<WebSocket> hostSocket_, joinSocket_;
    long long nextSocketTry_ = 0, lastSocketPing_ = 0, stateSentAt_ = 0;
    bool busy_ = false;
    std::set<std::string> seenRequests_;
    std::string code_, ownerToken_, name_, transport_, joinId_, joinToken_, phase_ = "waiting", lastError_, pendingCreate_;
    bool hosting_ = false, offerSent_ = false, answerReceived_ = false, open_ = true, heartbeatPaused_ = false;
    int players_ = 1, maxPlayers_ = 4;
    int vrOnly_ = -1;   // "VR players only" as the host last sent it; -1 not known (a resume before its refresh)
    int flatPlayers_ = -1;   // how many play flat, as the host last counted them; -1 not known
    int handOnly_ = -1;      // "Hand reload only" as the host last sent it; -1 not known
    int buttonPlayers_ = -1; // how many reload with the button; -1 not known
    int spectators_ = -1;    // "Allow spectators" as the host last sent it; -1 not known
    int matchStage_ = -1, matchWeapons_ = -1, matchScenario_ = -1;   // match|...: the game now; -1 not said
    std::string devices_;     // devices|key@build,... as the host last sent it
    bool devicesKnown_ = false;
    long long nextHeartbeat_ = 0, nextRequests_ = 0, lastKeepalive_ = 0;
    std::thread worker_;   // last: starts once the state above exists
};

LobbyClient *s_lobby;

void lobbyAtExit(void)
{
    // MainActivity.onDestroy's lobbies.shutdown(): take the hosted lobby down
    if (s_lobby) s_lobby->stopAndWait(1500);
}

LobbyClient &lobby()
{
    if (!s_lobby) {
        s_lobby = new LobbyClient();   // lives as long as the process, as the Quest's
        atexit(lobbyAtExit);
    }
    return *s_lobby;
}

}   // namespace

std::string pcLobbyEvent(void) { return s_lobby ? s_lobby->event() : std::string(); }
void pcLobbyCommand(const char *cmd) { lobby().command(cmd ? cmd : ""); }
