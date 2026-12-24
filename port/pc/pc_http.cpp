/*
 * The PC services' HTTP, JSON and text helpers (pc_http.h). The JSON reader and
 * the WinHTTP request were pc_lobby.cpp's; the lobby, mods, reports, friends and
 * updater share them now.
 */

#include "pc_http.h"
#include "gevr_sha256.h"

#include <algorithm>
#include <chrono>
#include <ctime>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#ifdef _WIN32
#include <windows.h>
#include <winhttp.h>
#include <bcrypt.h>
#elif !defined(GEVR_IOS) && !defined(GEVR_WEB)
#include <curl/curl.h>   // Linux: libcurl in WinHTTP's place (and Android's, over mbedTLS)
#include <strings.h>     // strncasecmp: the Location header
#include <cerrno>
#include <poll.h>
#endif
#include <atomic>
#ifdef ANDROID
/* curl's Mozilla CA bundle, built in (CMakeLists.txt): an Android build run
 * without MainActivity (Klepton on Vision Pro) has no system trust store. */
extern "C" const unsigned char gevr_cacert_pem[];
extern "C" const size_t gevr_cacert_pem_size;
#endif

#ifndef GEVR_APP_VERSION
#define GEVR_APP_VERSION "0"
#endif

namespace pcnet {

/* ---- JSON: Dab's Mod's bounded reader (port/src/net/netlobby.c) ---- */

const char *jsonWs(const char *p, const char *e)
{
    while (p < e && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) p++;
    return p;
}

const char *jsonSkip(const char *p, const char *e, int depth)
{
    p = jsonWs(p, e);
    if (p >= e || depth > 16) return nullptr;
    if (*p == '"') {
        for (p++; p < e; p++) {
            if (*p == '\\') p++;
            else if (*p == '"') return p + 1;
        }
        return nullptr;
    }
    if (*p == '{' || *p == '[') {
        const char close = *p == '{' ? '}' : ']';
        p = jsonWs(p + 1, e);
        if (p < e && *p == close) return p + 1;
        while (p < e) {
            if (close == '}') {
                p = jsonSkip(p, e, depth + 1);
                if (!p) return nullptr;
                p = jsonWs(p, e);
                if (p >= e || *p != ':') return nullptr;
                p++;
            }
            p = jsonSkip(p, e, depth + 1);
            if (!p) return nullptr;
            p = jsonWs(p, e);
            if (p < e && *p == ',') { p++; continue; }
            if (p < e && *p == close) return p + 1;
            return nullptr;
        }
        return nullptr;
    }
    while (p < e && *p != ',' && *p != '}' && *p != ']' && *p != ' ' && *p != '\n' && *p != '\r' && *p != '\t') p++;
    return p;
}

static bool jsonParseOpen(const std::string &text, char open, jspan *out)
{
    const char *e = text.data() + text.size();
    const char *p = jsonWs(text.data(), e);
    if (p >= e || *p != open) return false;
    const char *end = jsonSkip(p, e, 0);
    if (!end) return false;
    out->p = p;
    out->e = end;
    return true;
}

bool jsonParse(const std::string &text, jspan *out) { return jsonParseOpen(text, '{', out); }
bool jsonParseArray(const std::string &text, jspan *out) { return jsonParseOpen(text, '[', out); }

bool jsonGet(jspan obj, const char *key, jspan *out)
{
    const char *p = obj.p, *e = obj.e;
    const size_t keylen = strlen(key);
    if (p >= e || *p != '{') return false;
    p = jsonWs(p + 1, e);
    while (p < e && *p == '"') {
        const char *k = p + 1;
        const char *kend = jsonSkip(p, e, 1);
        if (!kend) return false;
        p = jsonWs(kend, e);
        if (p >= e || *p != ':') return false;
        const char *v = jsonWs(p + 1, e);
        const char *vend = jsonSkip(v, e, 1);
        if (!vend) return false;
        if ((size_t)(kend - 1 - k) == keylen && memcmp(k, key, keylen) == 0) {
            out->p = v;
            out->e = vend;
            return true;
        }
        p = jsonWs(vend, e);
        if (p < e && *p == ',') p = jsonWs(p + 1, e);
        else break;
    }
    return false;
}

bool jsonAt(jspan arr, int index, jspan *out)
{
    const char *p = arr.p, *e = arr.e;
    int i = 0;
    if (p >= e || *p != '[') return false;
    p = jsonWs(p + 1, e);
    while (p < e && *p != ']') {
        const char *end = jsonSkip(p, e, 1);
        if (!end) return false;
        if (i++ == index) { out->p = p; out->e = end; return true; }
        p = jsonWs(end, e);
        if (p < e && *p == ',') p = jsonWs(p + 1, e);
    }
    return false;
}

bool jsonIsNull(jspan v) { return v.e - v.p == 4 && memcmp(v.p, "null", 4) == 0; }

bool jsonStr(jspan v, std::string *out)
{
    out->clear();
    const char *p = v.p;
    if (p >= v.e || *p != '"') return false;
    for (p++; p < v.e && *p != '"'; p++) {
        char c = *p;
        if (c == '\\' && p + 1 < v.e) {
            p++;
            switch (*p) {
            case 'n': c = '\n'; break;
            case 'r': c = '\r'; break;
            case 't': c = '\t'; break;
            case 'b': c = '\b'; break;
            case 'f': c = '\f'; break;
            case 'u': {
                unsigned cp = 0;
                for (int i = 0; i < 4 && p + 1 < v.e; i++) {
                    const char h = *++p;
                    cp = cp * 16 + (unsigned)(h >= '0' && h <= '9' ? h - '0' : (h | 32) - 'a' + 10);
                }
                if (cp < 0x80) { out->push_back((char)cp); }
                else if (cp < 0x800) { out->push_back((char)(0xc0 | (cp >> 6))); out->push_back((char)(0x80 | (cp & 0x3f))); }
                else { out->push_back((char)(0xe0 | (cp >> 12))); out->push_back((char)(0x80 | ((cp >> 6) & 0x3f))); out->push_back((char)(0x80 | (cp & 0x3f))); }
                continue;
            }
            default: c = *p; break;
            }
        }
        out->push_back(c);
    }
    return true;
}

long long jsonInt(jspan v, long long def)
{
    char buf[32];
    const long n = (long)(v.e - v.p);
    if (n <= 0 || n >= (long)sizeof(buf) || jsonIsNull(v)) return def;
    memcpy(buf, v.p, n);
    buf[n] = '\0';
    if (!strcmp(buf, "true")) return 1;
    if (!strcmp(buf, "false")) return 0;
    if (!((buf[0] >= '0' && buf[0] <= '9') || buf[0] == '-')) return def;
    return (long long)strtod(buf, nullptr);
}

std::string jsonGetStr(jspan obj, const char *key, const char *def)
{
    jspan v;
    std::string s;
    if (jsonGet(obj, key, &v) && jsonStr(v, &s)) return s;
    return def;
}

long long jsonGetInt(jspan obj, const char *key, long long def)
{
    jspan v;
    return jsonGet(obj, key, &v) ? jsonInt(v, def) : def;
}

bool jsonGetBool(jspan obj, const char *key, bool def)
{
    jspan v;
    if (!jsonGet(obj, key, &v)) return def;
    if (v.e - v.p == 4 && !memcmp(v.p, "true", 4)) return true;
    if (v.e - v.p == 5 && !memcmp(v.p, "false", 5)) return false;
    std::string s;
    if (jsonStr(v, &s)) {   // org.json reads "true"/"false" strings too
        if (s == "true") return true;
        if (s == "false") return false;
    }
    return def;
}

std::string q(const std::string &s)
{
    std::string out = "\"";
    for (unsigned char c : s) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20) { char u[8]; snprintf(u, sizeof(u), "\\u%04x", c); out += u; }
            else out.push_back((char)c);
        }
    }
    return out + "\"";
}

/* ---- text ---- */

static std::string encodeWith(const std::string &in, const char *t)
{
    std::string out;
    size_t i = 0;
    for (; i + 2 < in.size(); i += 3) {
        const unsigned v = ((unsigned char)in[i] << 16) | ((unsigned char)in[i + 1] << 8) | (unsigned char)in[i + 2];
        out += t[v >> 18]; out += t[(v >> 12) & 63]; out += t[(v >> 6) & 63]; out += t[v & 63];
    }
    if (i + 1 == in.size()) {
        const unsigned v = (unsigned char)in[i] << 16;
        out += t[v >> 18]; out += t[(v >> 12) & 63]; out += "==";
    } else if (i + 2 == in.size()) {
        const unsigned v = ((unsigned char)in[i] << 16) | ((unsigned char)in[i + 1] << 8);
        out += t[v >> 18]; out += t[(v >> 12) & 63]; out += t[(v >> 6) & 63]; out += '=';
    }
    return out;
}

std::string encode64(const std::string &in) { return encodeWith(in, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_"); }
std::string encodeBase64(const std::string &in) { return encodeWith(in, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"); }

std::string decode64(const std::string &in)
{
    std::string out;
    unsigned v = 0;
    int bits = 0;
    for (char c : in) {
        int d;
        if (c >= 'A' && c <= 'Z') d = c - 'A';
        else if (c >= 'a' && c <= 'z') d = c - 'a' + 26;
        else if (c >= '0' && c <= '9') d = c - '0' + 52;
        else if (c == '-' || c == '+') d = 62;
        else if (c == '_' || c == '/') d = 63;
        else continue;   // '=' and anything else
        v = (v << 6) | (unsigned)d;
        bits += 6;
        if (bits >= 8) { bits -= 8; out.push_back((char)((v >> bits) & 0xff)); }
    }
    return out;
}

std::string clean(std::string s)
{
    for (char &c : s) if (c == '|' || c == '\n' || c == '\r' || c == '\t') c = ' ';
    return s;
}

std::vector<std::string> splitBar(const std::string &raw)
{
    std::vector<std::string> f;
    size_t start = 0;
    for (;;) {
        const size_t bar = raw.find('|', start);
        f.push_back(raw.substr(start, bar == std::string::npos ? std::string::npos : bar - start));
        if (bar == std::string::npos) return f;
        start = bar + 1;
    }
}

std::wstring wide(const std::string &s)
{
#ifdef _WIN32
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring w(n > 0 ? n - 1 : 0, L'\0');
    if (n > 1) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &w[0], n);
    return w;
#else
    return std::wstring(s.begin(), s.end());
#endif
}

std::string narrow(const std::wstring &w)
{
#ifdef _WIN32
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr);
    std::string s(n > 0 ? n - 1 : 0, '\0');
    if (n > 1) WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, &s[0], n, nullptr, nullptr);
    return s;
#else
    return std::string(w.begin(), w.end());
#endif
}

std::string upper(std::string s)
{
    for (char &c : s) if (c >= 'a' && c <= 'z') c = (char)(c - 32);
    return s;
}

/* ---- clocks and the build ---- */

long long nowMs()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

long long wallMs()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

std::string isoUtc(long long ms)
{
    const time_t t = (time_t)(ms / 1000);
    struct tm tm;
#ifdef _WIN32
    gmtime_s(&tm, &t);
#else
    gmtime_r(&t, &tm);
#endif
    char buf[32];
    strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &tm);
    return buf;
}

const char *appVersion() { return GEVR_APP_VERSION; }

std::string envOr(const char *name, const char *def)
{
    const char *v = getenv(name);
    return v && *v ? std::string(v) : std::string(def);
}

/* ---- HTTP(S): WinHTTP, after Dab's Mod's ghostnet.c ---- */

#ifdef _WIN32
static std::string winhttpReason(DWORD err)
{
    // HttpURLConnection's exceptions as LogReporter/ModManager.reason word them
    switch (err) {
    case ERROR_WINHTTP_NAME_NOT_RESOLVED: return "no internet connection";
    case ERROR_WINHTTP_TIMEOUT: return "the connection timed out";
    case ERROR_WINHTTP_CANNOT_CONNECT: return "could not connect";
    case ERROR_WINHTTP_CONNECTION_ERROR: return "the connection was reset";
    case ERROR_WINHTTP_SECURE_FAILURE: return "the secure connection failed";
    default: {
        char m[64];
        snprintf(m, sizeof(m), "network error %lu", (unsigned long)err);
        return m;
    }
    }
}

/* the wait for the answer and for each read after it (httpSend's totalMs) */
static bool setReadWait(HINTERNET request, int ms)
{
    DWORD v = (DWORD)ms;
    WinHttpSetOption(request, WINHTTP_OPTION_RECEIVE_RESPONSE_TIMEOUT, &v, sizeof(v));
    WinHttpSetOption(request, WINHTTP_OPTION_RECEIVE_TIMEOUT, &v, sizeof(v));
    return true;
}
#endif

#ifdef GEVR_IOS
HttpReply httpSendApple(const HttpRequest &r);   // NSURLSession (port/ios/ios_http.mm)
#elif defined(GEVR_WEB)
HttpReply httpSendWeb(const HttpRequest &r);     // the browser's XMLHttpRequest (port/web/web_http.cpp)
#endif

HttpReply httpSend(const HttpRequest &r)
{
#ifdef GEVR_IOS
    return httpSendApple(r);
#elif defined(GEVR_WEB)
    return httpSendWeb(r);
#else
    HttpReply reply;
#ifdef _WIN32
    const std::wstring wurl = wide(r.url);
    URL_COMPONENTS uc;
    memset(&uc, 0, sizeof(uc));
    uc.dwStructSize = sizeof(uc);
    wchar_t host[256] = L"";
    uc.lpszHostName = host;
    uc.dwHostNameLength = 256;
    uc.dwUrlPathLength = (DWORD)-1;
    uc.dwExtraInfoLength = (DWORD)-1;
    if (!WinHttpCrackUrl(wurl.c_str(), (DWORD)wurl.size(), 0, &uc) || !host[0]) throw HttpError{0, "bad address"};
    std::wstring path(uc.lpszUrlPath ? std::wstring(uc.lpszUrlPath, uc.dwUrlPathLength) : L"/");
    if (uc.lpszExtraInfo) path += std::wstring(uc.lpszExtraInfo, uc.dwExtraInfoLength);
    if (path.empty()) path = L"/";
    const bool secure = uc.nScheme == INTERNET_SCHEME_HTTPS;

    HINTERNET session = WinHttpOpen(wide(r.agent).c_str(), WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) throw HttpError{0, "no network"};
    // totalMs: each wait cut to what is left of it, and the reads stop when it is spent
    // (WinHTTP's own timeouts are per step, so a trickling reply never ends otherwise)
    const ULONGLONG started = GetTickCount64();
    auto left = [&](int stepMs) -> int {
        if (r.totalMs <= 0) return stepMs;
        const long long rest = (long long)r.totalMs - (long long)(GetTickCount64() - started);
        return rest <= 0 ? 0 : (int)std::min<long long>(stepMs, rest);
    };
    bool late = false;
    WinHttpSetTimeouts(session, left(r.connectMs), left(r.connectMs), left(r.readMs), left(r.readMs));
    HINTERNET connect = WinHttpConnect(session, host, uc.nPort, 0);
    HINTERNET request = nullptr;
    bool ok = false, stopped = false;
    if (connect) {
        request = WinHttpOpenRequest(connect, wide(r.method).c_str(), path.c_str(), nullptr, WINHTTP_NO_REFERER,
                                     WINHTTP_DEFAULT_ACCEPT_TYPES, secure ? WINHTTP_FLAG_SECURE : 0);
        if (request && !r.followRedirects) {
            DWORD off = WINHTTP_DISABLE_REDIRECTS;
            WinHttpSetOption(request, WINHTTP_OPTION_DISABLE_FEATURE, &off, sizeof(off));
        }
    }
    if (request) {
        std::string headers;
        for (const std::string &h : r.headers) headers += h + "\r\n";
        const std::wstring wh = wide(headers);
        if (WinHttpSendRequest(request, wh.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : wh.c_str(), wh.empty() ? 0 : (DWORD)-1,
                               r.body ? (LPVOID)r.body->data() : WINHTTP_NO_REQUEST_DATA,
                               r.body ? (DWORD)r.body->size() : 0, r.body ? (DWORD)r.body->size() : 0, 0)
            && !(late = r.totalMs > 0 && left(r.readMs) == 0)
            && setReadWait(request, left(r.readMs))
            && WinHttpReceiveResponse(request, nullptr)) {
            DWORD status = 0, size = sizeof(status);
            WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX);
            reply.status = (int)status;
            wchar_t len[32];
            size = sizeof(len);
            if (WinHttpQueryHeaders(request, WINHTTP_QUERY_CONTENT_LENGTH, WINHTTP_HEADER_NAME_BY_INDEX,
                                    len, &size, WINHTTP_NO_HEADER_INDEX)) {
                reply.length = _wtoi64(len);
            }
            wchar_t where[2048];
            size = sizeof(where);
            if (WinHttpQueryHeaders(request, WINHTTP_QUERY_LOCATION, WINHTTP_HEADER_NAME_BY_INDEX,
                                    where, &size, WINHTTP_NO_HEADER_INDEX)) {
                reply.location = narrow(where);
            }
            ok = true;
            std::vector<char> chunk(r.sink ? (1 << 16) : 4096);
            for (;;) {
                DWORD avail = 0, got = 0;
                if (r.totalMs > 0) {
                    const int wait = left(r.readMs);
                    if (wait == 0) { late = true; ok = false; break; }
                    setReadWait(request, wait);
                }
                if (!WinHttpQueryDataAvailable(request, &avail)) { ok = false; break; }
                if (avail == 0) break;
                if (avail > chunk.size()) avail = (DWORD)chunk.size();
                if (!WinHttpReadData(request, chunk.data(), avail, &got)) { ok = false; break; }
                if (got == 0) break;
                // a streamed body only while the answer is a success: an error page is kept as text
                if (r.sink && status < 400) {
                    if (!r.sink(chunk.data(), got)) { stopped = true; break; }
                } else if (reply.body.size() < r.maxReply) {
                    reply.body.append(chunk.data(), std::min<size_t>(got, r.maxReply - reply.body.size()));
                }
            }
        }
    }
    const DWORD err = ok ? 0 : GetLastError();
    if (request) WinHttpCloseHandle(request);
    if (connect) WinHttpCloseHandle(connect);
    WinHttpCloseHandle(session);
    if (stopped) throw HttpError{-1, "cancelled"};
    if (late) throw HttpError{0, winhttpReason(ERROR_WINHTTP_TIMEOUT)};
    if (!ok) throw HttpError{0, winhttpReason(err)};
    return reply;
#else
    // libcurl, the same contract: redirects followed, the body kept to
    // maxReply or streamed to the sink, HttpError{0} for no answer, {-1} when
    // the sink stops.
    static const bool curlReady = curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK;
    if (!curlReady) throw HttpError{0, "no HTTPS (libcurl)"};
    CURL *curl = curl_easy_init();
    if (!curl) throw HttpError{0, "no HTTPS (libcurl)"};
    struct Sink {
        const HttpRequest *r;
        HttpReply *reply;
        bool stopped;
    } sink{&r, &reply, false};
    auto write = +[](char *data, size_t size, size_t count, void *user) -> size_t {
        Sink *s = (Sink *)user;
        const size_t n = size * count;
        if (s->r->sink) {
            if (!s->r->sink(data, n)) {
                s->stopped = true;
                return 0;   // libcurl stops with CURLE_WRITE_ERROR
            }
        } else if (s->reply->body.size() < s->r->maxReply) {
            s->reply->body.append(data, std::min(n, s->r->maxReply - s->reply->body.size()));
        }
        return n;
    };
    // the Location header (the last answer's, after any redirects)
    auto header = +[](char *data, size_t size, size_t count, void *user) -> size_t {
        HttpReply *rep = (HttpReply *)user;
        const size_t n = size * count;
        if (n > 9 && !strncasecmp(data, "location:", 9)) {
            std::string v(data + 9, n - 9);
            while (!v.empty() && (v.back() == '\r' || v.back() == '\n' || v.back() == ' ')) v.pop_back();
            size_t b = 0;
            while (b < v.size() && v[b] == ' ') b++;
            rep->location = v.substr(b);
        } else if (n > 5 && !strncasecmp(data, "HTTP/", 5)) {
            rep->location.clear();   // a new answer (after a redirect)
        }
        return n;
    };
    curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, header);
    curl_easy_setopt(curl, CURLOPT_HEADERDATA, &reply);
    struct curl_slist *headers = nullptr;
    for (const std::string &h : r.headers) headers = curl_slist_append(headers, h.c_str());
    curl_easy_setopt(curl, CURLOPT_URL, r.url.c_str());
#ifdef ANDROID
    struct curl_blob ca;
    ca.data = (void *)gevr_cacert_pem;
    ca.len = gevr_cacert_pem_size;
    ca.flags = CURL_BLOB_NOCOPY;
    curl_easy_setopt(curl, CURLOPT_CAINFO_BLOB, &ca);
#endif
    curl_easy_setopt(curl, CURLOPT_USERAGENT, r.agent.c_str());
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, r.followRedirects ? 1L : 0L);
    curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 10L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);   // worker threads
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, (long)r.connectMs);
    // WinHTTP's read timeout is per read; libcurl's nearest is "too slow for too long"
    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 1L);
    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, (long)std::max(1, r.readMs / 1000));
    if (r.totalMs > 0) curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, (long)r.totalMs);
    curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, r.method.c_str());
    if (r.method == "HEAD") curl_easy_setopt(curl, CURLOPT_NOBODY, 1L);
    if (r.body) {
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, r.body->data());
        curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE_LARGE, (curl_off_t)r.body->size());
    }
    if (headers) curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &sink);
    const CURLcode rc = curl_easy_perform(curl);
    long status = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
    curl_off_t length = -1;
    curl_easy_getinfo(curl, CURLINFO_CONTENT_LENGTH_DOWNLOAD_T, &length);
    const std::string reason = curl_easy_strerror(rc);
    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);
    if (sink.stopped) throw HttpError{-1, "cancelled"};
    if (rc != CURLE_OK) throw HttpError{0, reason};
    reply.status = (int)status;
    reply.length = (long long)length;
    return reply;
#endif
#endif   /* GEVR_IOS */
}

std::string httpJson(const char *method, const std::string &url, const std::string *body, const std::string &token,
                     size_t maxReply, int readMs)
{
    HttpRequest r;
    r.method = method;
    r.url = url;
    r.body = body;
    r.maxReply = maxReply;
    r.readMs = readMs;
    r.headers.push_back("Accept: application/json");
    if (!token.empty()) r.headers.push_back("Authorization: Bearer " + token);
    if (body) r.headers.push_back("Content-Type: application/json");
    const HttpReply reply = httpSend(r);   // LobbyClient's 5 s connect and read
    jspan obj;
    const bool parsed = reply.body.empty() || jsonParse(reply.body, &obj);
    if (reply.status >= 400) {
        std::string e = parsed && !reply.body.empty() ? jsonGetStr(obj, "error") : std::string();
        if (e.empty()) e = "HTTP " + std::to_string(reply.status);
        throw HttpError{reply.status, e};
    }
    if (!parsed) throw HttpError{reply.status, "bad reply"};
    return reply.body.empty() ? std::string("{}") : reply.body;
}

/* ---- WebSocket ---- */

#if defined(_WIN32)

namespace {

/* WinHTTP's own WebSocket: the upgrade on a synchronous request, then
 * WinHttpWebSocketSend/Receive; the receive timeout is the silence limit. */
class WinHttpWebSocket : public WebSocket {
public:
    WinHttpWebSocket(HINTERNET session, HINTERNET connect, HINTERNET socket) : session_(session), connect_(connect), socket_(socket) {}
    ~WinHttpWebSocket() override
    {
        WinHttpCloseHandle(socket_);
        WinHttpCloseHandle(connect_);
        WinHttpCloseHandle(session_);
    }

    bool send(const std::string &text) override
    {
        std::lock_guard<std::mutex> lock(sendLock_);
        if (closed_) return false;
        return WinHttpWebSocketSend(socket_, WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE,
                                    (PVOID)text.data(), (DWORD)text.size()) == NO_ERROR;
    }

    bool receive(std::string *text, std::string *why) override
    {
        text->clear();
        char buf[4096];
        for (;;) {
            DWORD got = 0;
            WINHTTP_WEB_SOCKET_BUFFER_TYPE type;
            const DWORD err = WinHttpWebSocketReceive(socket_, buf, sizeof(buf), &got, &type);
            if (err != NO_ERROR) {
                *why = closed_ ? "closed here" : winhttpReason(err);
                return false;
            }
            if (type == WINHTTP_WEB_SOCKET_CLOSE_BUFFER_TYPE) {
                USHORT status = 0;
                char reason[128];
                DWORD length = 0;
                WinHttpWebSocketQueryCloseStatus(socket_, &status, reason, sizeof(reason), &length);
                *why = "closed by the service: " + std::to_string(status) + " " + std::string(reason, length);
                return false;
            }
            if (type == WINHTTP_WEB_SOCKET_UTF8_FRAGMENT_BUFFER_TYPE || type == WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE) {
                if (text->size() + got > 65536) {
                    *why = "message too large";
                    return false;
                }
                text->append(buf, got);
                if (type == WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE) return true;
            }
            // binary: not used
        }
    }

    void close() override
    {
        std::lock_guard<std::mutex> lock(sendLock_);
        if (closed_) return;
        closed_ = true;
        WinHttpWebSocketShutdown(socket_, WINHTTP_WEB_SOCKET_SUCCESS_CLOSE_STATUS, nullptr, 0);
    }

private:
    HINTERNET session_, connect_, socket_;
    std::mutex sendLock_;
    std::atomic<bool> closed_{false};
};

}   // namespace

std::shared_ptr<WebSocket> webSocketOpen(const std::string &url, const std::string &token, int silenceMs, std::string *why)
{
    // WinHttpCrackUrl knows http(s): ws:// and wss:// are those with an upgrade
    std::string address = url;
    if (address.rfind("wss://", 0) == 0) address = "https://" + address.substr(6);
    else if (address.rfind("ws://", 0) == 0) address = "http://" + address.substr(5);
    const std::wstring wurl = wide(address);
    URL_COMPONENTS uc;
    memset(&uc, 0, sizeof(uc));
    uc.dwStructSize = sizeof(uc);
    wchar_t host[256] = L"";
    uc.lpszHostName = host;
    uc.dwHostNameLength = 256;
    uc.dwUrlPathLength = (DWORD)-1;
    uc.dwExtraInfoLength = (DWORD)-1;
    if (!WinHttpCrackUrl(wurl.c_str(), (DWORD)wurl.size(), 0, &uc) || !host[0]) {
        *why = "bad address";
        return nullptr;
    }
    std::wstring path(uc.lpszUrlPath ? std::wstring(uc.lpszUrlPath, uc.dwUrlPathLength) : L"/");
    if (uc.lpszExtraInfo) path += std::wstring(uc.lpszExtraInfo, uc.dwExtraInfoLength);
    HINTERNET session = WinHttpOpen(L"GoldenEyeVR-PC", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) {
        *why = "no network";
        return nullptr;
    }
    WinHttpSetTimeouts(session, 5000, 5000, 5000, silenceMs);
    HINTERNET connect = WinHttpConnect(session, host, uc.nPort, 0);
    HINTERNET request = connect ? WinHttpOpenRequest(connect, L"GET", path.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                                     uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0) : nullptr;
    HINTERNET socket = nullptr;
    DWORD status = 0;
    if (request && WinHttpSetOption(request, WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET, nullptr, 0)) {
        const std::wstring headers = wide("Authorization: Bearer " + token + "\r\n");
        if (WinHttpSendRequest(request, headers.c_str(), (DWORD)-1, WINHTTP_NO_REQUEST_DATA, 0, 0, 0)
            && WinHttpReceiveResponse(request, nullptr)) {
            DWORD size = sizeof(status);
            WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                                &status, &size, WINHTTP_NO_HEADER_INDEX);
            if (status == 101) socket = WinHttpWebSocketCompleteUpgrade(request, 0);
        }
    }
    const DWORD err = GetLastError();
    if (request) WinHttpCloseHandle(request);
    if (!socket) {
        *why = status && status != 101 ? "upgrade refused (HTTP " + std::to_string(status) + ")" : winhttpReason(err);
        if (connect) WinHttpCloseHandle(connect);
        WinHttpCloseHandle(session);
        return nullptr;
    }
    return std::make_shared<WinHttpWebSocket>(session, connect, socket);
}

#elif !defined(GEVR_IOS) && defined(CURLWS_TEXT)   /* libcurl 7.86+, built with WebSockets */

namespace {

/* libcurl's WebSocket: CONNECT_ONLY = 2 does the upgrade, then curl_ws_send and
 * curl_ws_recv on the connection (pongs are curl's own). The handle is not
 * thread-safe, so every call holds lock_; receive waits on the socket outside it. */
class CurlWebSocket : public WebSocket {
public:
    CurlWebSocket(CURL *curl, curl_socket_t fd, int silenceMs) : curl_(curl), fd_(fd), silenceMs_(silenceMs) {}
    ~CurlWebSocket() override { curl_easy_cleanup(curl_); }

    bool send(const std::string &text) override
    {
        std::lock_guard<std::mutex> lock(lock_);
        return !closed_ && sendLocked(text.data(), text.size(), CURLWS_TEXT);
    }

    bool receive(std::string *text, std::string *why) override
    {
        text->clear();
        long long heard = nowMs();
        for (;;) {
            if (closed_) {
                *why = "closed here";
                return false;
            }
            struct pollfd p = {fd_, POLLIN, 0};
            const int ready = poll(&p, 1, 500);
            if (ready < 0 && errno != EINTR) {
                *why = "connection lost";
                return false;
            }
            if (ready <= 0) {
                if (nowMs() - heard > silenceMs_) {
                    *why = "silent too long";
                    return false;
                }
                continue;
            }
            for (;;) {   // everything curl has buffered, not one frame per poll
                char buf[4096];
                size_t got = 0;
                const struct curl_ws_frame *meta = nullptr;
                CURLcode rc;
                {
                    std::lock_guard<std::mutex> lock(lock_);
                    if (closed_) break;
                    rc = curl_ws_recv(curl_, buf, sizeof(buf), &got, &meta);
                }
                if (rc == CURLE_AGAIN) break;
                if (rc != CURLE_OK) {
                    *why = rc == CURLE_GOT_NOTHING ? "connection ended" : curl_easy_strerror(rc);
                    return false;
                }
                heard = nowMs();
                if (meta && (meta->flags & CURLWS_CLOSE)) {
                    *why = "closed by the service";
                    return false;
                }
                if (meta && (meta->flags & CURLWS_TEXT)) {
                    if (text->size() + got > 65536) {
                        *why = "message too large";
                        return false;
                    }
                    text->append(buf, got);
                    if (meta->bytesleft == 0 && !(meta->flags & CURLWS_CONT)) return true;
                }
            }
        }
    }

    void close() override
    {
        std::lock_guard<std::mutex> lock(lock_);
        if (closed_) return;
        closed_ = true;
        const unsigned char normal[2] = {0x03, 0xE8};   // 1000
        sendLocked((const char *)normal, 2, CURLWS_CLOSE);
    }

private:
    bool sendLocked(const char *data, size_t n, unsigned flags)
    {
        const long long until = nowMs() + 5000;
        while (n > 0) {
            size_t sent = 0;
            const CURLcode rc = curl_ws_send(curl_, data, n, &sent, 0, flags);
            if (rc == CURLE_AGAIN) {
                if (nowMs() > until) return false;
                struct pollfd p = {fd_, POLLOUT, 0};
                poll(&p, 1, 100);
                continue;
            }
            if (rc != CURLE_OK) return false;
            data += sent;
            n -= sent;
        }
        return true;
    }

    CURL *curl_;
    curl_socket_t fd_;
    int silenceMs_;
    std::mutex lock_;
    std::atomic<bool> closed_{false};
};

}   // namespace

std::shared_ptr<WebSocket> webSocketOpen(const std::string &url, const std::string &token, int silenceMs, std::string *why)
{
    static const bool curlReady = curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK;
    CURL *curl = curlReady ? curl_easy_init() : nullptr;
    if (!curl) {
        *why = "no libcurl";
        return nullptr;
    }
    struct curl_slist *headers = curl_slist_append(nullptr, ("Authorization: Bearer " + token).c_str());
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
#ifdef ANDROID
    struct curl_blob ca;
    ca.data = (void *)gevr_cacert_pem;
    ca.len = gevr_cacert_pem_size;
    ca.flags = CURL_BLOB_NOCOPY;
    curl_easy_setopt(curl, CURLOPT_CAINFO_BLOB, &ca);
#endif
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "GoldenEyeVR-PC");
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, 5000L);
    curl_easy_setopt(curl, CURLOPT_CONNECT_ONLY, 2L);   // the upgrade, then the frames are ours
    const CURLcode rc = curl_easy_perform(curl);
    curl_slist_free_all(headers);   // used by the perform only
    curl_socket_t fd = CURL_SOCKET_BAD;
    if (rc == CURLE_OK) curl_easy_getinfo(curl, CURLINFO_ACTIVESOCKET, &fd);
    if (rc != CURLE_OK || fd == CURL_SOCKET_BAD) {
        long status = 0;
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
        *why = status && status != 101 ? "upgrade refused (HTTP " + std::to_string(status) + ")" : std::string(curl_easy_strerror(rc));
        curl_easy_cleanup(curl);
        return nullptr;
    }
    return std::make_shared<CurlWebSocket>(curl, fd, silenceMs);
}

#else   /* iOS (NSURLSession has its own; not wired yet), or a libcurl without WebSockets */

std::shared_ptr<WebSocket> webSocketOpen(const std::string &, const std::string &, int, std::string *why)
{
    *why = "no WebSocket support in this build";
    return nullptr;
}

#endif

std::string sha256File(const std::string &path)
{
    // port/src/gevr_sha256.c, the mod packs' own; only the open differs
    // (a Windows path is UTF-8 here, so it opens as wide).
#ifdef _WIN32
    FILE *f = _wfopen(wide(path).c_str(), L"rb");
#else
    FILE *f = fopen(path.c_str(), "rb");
#endif
    if (!f) return std::string();
    gevrSha256 s;
    gevrSha256Init(&s);
    std::vector<unsigned char> buf(1 << 16);
    size_t n;
    while ((n = fread(buf.data(), 1, buf.size(), f)) > 0) gevrSha256Update(&s, buf.data(), n);
    const bool bad = ferror(f) != 0;
    fclose(f);
    if (bad) return std::string();
    uint8_t digest[32];
    char hex[65];
    gevrSha256Final(&s, digest);
    gevrSha256Hex(digest, hex);
    return hex;
}

}   // namespace pcnet
