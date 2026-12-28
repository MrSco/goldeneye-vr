/*
 * Crash and debug-log reports on PC (docs/pc-platforms.md P3): a port of the
 * Quest's android/app/src/main/java/com/gevr/port/LogReporter.java and
 * CrashExitPolicy.java.
 *
 * The launcher (port/vr/vr_menus.cpp gevrReportPage) reads reportStatus
 * ("idle", "offer" after a crash, "sending", "sent", "error:why") and sends
 * reportCommand ("offered", "send|note64|player64|build") through
 * pc_services.cpp, as it reaches MainActivity on the Quest.
 *
 * What Android gives LogReporter and the PC has to make for itself:
 * - Exit records (ApplicationExitInfo): Windows keeps none for us. crash.c's
 *   Windows handler (now built on PC) and sysFatalError write gevr_crash.txt
 *   beside the exe (pcCrashRecord): the time, the exception and its address in
 *   the exe (for the release's .debug file), and the stack walk. It stands in
 *   for the exit record and its tombstone (crash.getTraceInputStream).
 * - The foreground marker (SharedPreferences debug_reports): gevr_prefs.txt.
 *   Kept while the game runs, cleared on a clean exit (atexit) and before a
 *   restart; one left behind is a run that ended without either (killed, hung
 *   and ended from Task Manager, a crash the handler could not record).
 * - The install time (PackageInfo.lastUpdateTime): the exe's last write time;
 *   an update replaces the exe.
 * - Boot detection: the boot time (now - GetTickCount64, which counts sleep as
 *   the Quest's elapsedRealtime does); Windows has no boot count, so Lepton's
 *   bootCountChanged has no PC counterpart.
 * - The game log: gevr.log and gevr.prev.log beside the exe, rotated at start
 *   as on the Quest (port/src/system.c). logcat's place in the report is taken
 *   by the tail of vr_debug.txt (port/vr/vr_log.c, the launcher's log).
 *
 * The report goes to lobbies.goldeneyevr.com/v1/reports, or GEVR_REPORTS_URL
 * (tests point it at a local mock: a real report becomes a GitHub issue).
 *
 * Community ROM hacks (gevr_modpack.h; owner, 2026-12-18: "we support the hacks
 * we support"): a dead run whose own record (gevr_run_hack.txt) says it played
 * an imported hack is never offered or sent. It is marked offered at once, and
 * gevr_hack_stopped.txt (reason=crash) has the next boot put the campaign back
 * to GoldenEye and say why (vr_menus.cpp). Nor is a debug log sent while this
 * run plays one. "save|note64|player64|build" writes what a send would have
 * sent to debug-reports/ instead, for the player's own GitHub issue
 * (reportStatus "saved:<path>").
 */

#include <string>
#include <mutex>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cctype>
#include <ctime>

#ifdef _WIN32
#include <windows.h>
#include <process.h>
#else
#include <unistd.h>         // getpid, readlink, write
#include <fcntl.h>          // open, for the crash record from a signal handler
#include <sys/utsname.h>    // the kernel for the report's device line
#endif

#include "pc_http.h"
#include "../vr/miniz/miniz.h"

extern "C" void sysLogPrintf(int level, const char *fmt, ...);

using namespace pcnet;

namespace {

const char *const kEndpoint = "https://lobbies.goldeneyevr.com/v1/reports";
const char *const kCrashFile = "gevr_crash.txt";
const char *const kHackRunFile = "gevr_run_hack.txt";          // gevr_modpack.h GEVR_HACK_RUN_FILE
const char *const kHackStoppedFile = "gevr_hack_stopped.txt";  // GEVR_HACK_STOPPED_FILE
const char *const kSaveFolder = "debug-reports";
/* A hack run's record is written at its boot, a second or so after the
 * foreground marker the unexpected end goes by: the record belongs to the dead
 * run when it is no later than this after its end. */
const long long kHackRecordSlackMs = 60000;
const size_t kMaxLog = 2500000;
const size_t kMaxTrace = 1000000;

/* ---- CrashExitPolicy, for the PC's records ---- */

/* A crash of THIS install that has not been offered yet (CrashExitPolicy.qualifies). */
bool qualifies(long long exitAt, long long installAt, long long offeredAt)
{
    return exitAt > installAt && exitAt > offeredAt;
}

/* CrashExitPolicy.unexpectedExit: the marker stands in for missing records. */
bool unexpectedExit(long long markerAt, long long installAt, long long offeredAt, long long lastExitAt, long long bootAt)
{
    return markerAt > installAt && markerAt > offeredAt && lastExitAt < markerAt && markerAt >= bootAt;
}

/* One record as it appears in the log and the report's exit history (CrashExitPolicy.describe). */
std::string describe(long long exitAt, const std::string &summary, long long installAt)
{
    return isoUtc(exitAt) + " crash " + summary + (exitAt <= installAt ? " [before install]" : "");
}

/* ---- LogReporter.redact: no network addresses or signalling in a report ---- */

bool isDigit(char c) { return c >= '0' && c <= '9'; }

/* (?<![0-9.])(?!127\.)\d{1,3}(?:\.\d{1,3}){3}(?![0-9.]) -> [redacted address] */
std::string redactAddresses(const std::string &s)
{
    std::string out;
    size_t i = 0;
    while (i < s.size()) {
        if (!isDigit(s[i]) || (i > 0 && (isDigit(s[i - 1]) || s[i - 1] == '.'))) {
            out.push_back(s[i++]);
            continue;
        }
        size_t p = i;
        bool match = true;
        size_t firstLen = 0;
        for (int group = 0; group < 4 && match; group++) {
            size_t start = p;
            while (p < s.size() && isDigit(s[p])) p++;
            const size_t len = p - start;
            if (group == 0) firstLen = len;
            if (len < 1 || len > 3) { match = false; break; }
            if (group < 3) {
                if (p < s.size() && s[p] == '.') p++;
                else match = false;
            } else if (p < s.size() && s[p] == '.') {
                match = false;
            }
        }
        if (match && firstLen == 3 && s.compare(i, 4, "127.") == 0) match = false;
        if (match) {
            out += "[redacted address]";
            i = p;
        } else {
            // not an address starting here: the whole run of digits stays
            while (i < s.size() && isDigit(s[i])) out.push_back(s[i++]);
        }
    }
    return out;
}

/* (?im)^(.*(?:lobbyCommand|launcher: lobbyCommand).*(?:offer|answer)\|).*$ -> $1[redacted signaling] */
std::string redactSignalling(const std::string &s)
{
    std::string out;
    size_t start = 0;
    while (start <= s.size()) {
        size_t end = s.find('\n', start);
        const bool last = end == std::string::npos;
        if (last) end = s.size();
        size_t lineEnd = end;
        // Java's '.' and '$' stop before any line terminator, '\r' included
        const size_t cr = s.find('\r', start);
        if (cr != std::string::npos && cr < lineEnd) lineEnd = cr;
        std::string line = s.substr(start, lineEnd - start);
        std::string lower = line;   // (?i)
        for (char &c : lower) if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
        const size_t cmd = lower.find("lobbycommand");
        if (cmd != std::string::npos) {
            const size_t afterCmd = cmd + 12;
            const size_t o = lower.rfind("offer|"), a = lower.rfind("answer|");
            size_t keep = std::string::npos;
            if (o != std::string::npos && o >= afterCmd) keep = o + 6;
            if (a != std::string::npos && a >= afterCmd && (keep == std::string::npos || a + 7 > keep)) keep = a + 7;
            if (keep != std::string::npos) line = line.substr(0, keep) + "[redacted signaling]";
        }
        out += line + s.substr(lineEnd, end - lineEnd);
        if (last) break;
        out += '\n';
        start = end + 1;
    }
    return out;
}

std::string redact(const std::string &value) { return redactAddresses(redactSignalling(value)); }

/* GZIPOutputStream: a gzip member around miniz's raw deflate. */
std::string gzip(const std::string &plain)
{
    size_t rawLen = 0;
    void *raw = tdefl_compress_mem_to_heap(plain.data(), plain.size(), &rawLen,
                                           (int)tdefl_create_comp_flags_from_zip_params(6, -MZ_DEFAULT_WINDOW_BITS, MZ_DEFAULT_STRATEGY));
    std::string out("\x1f\x8b\x08\x00\x00\x00\x00\x00\x00\xff", 10);
    if (raw) out.append((const char *)raw, rawLen);
    else out.append("\x03\x00", 2);   // an empty final block
    mz_free(raw);
    const unsigned crc = (unsigned)mz_crc32(MZ_CRC32_INIT, (const unsigned char *)plain.data(), plain.size());
    const unsigned size = (unsigned)plain.size();
    for (int i = 0; i < 4; i++) out.push_back((char)((crc >> (8 * i)) & 0xff));
    for (int i = 0; i < 4; i++) out.push_back((char)((size >> (8 * i)) & 0xff));
    return out;
}

/* The exe, for the install time. */
std::string exePath()
{
#ifdef _WIN32
    wchar_t buf[MAX_PATH * 4];
    const DWORD n = GetModuleFileNameW(nullptr, buf, MAX_PATH * 4);
    return n ? narrow(std::wstring(buf, n)) : std::string("GoldenEyeVR.exe");
#else
    char buf[4096];
    const ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    return n > 0 ? std::string(buf, (size_t)n) : std::string("GoldenEyeVR");
#endif
}

long long bootTimeMs(long long *elapsed)
{
#ifdef _WIN32
    const long long up = (long long)GetTickCount64();
#else
    const long long up = nowMs();
#endif
    if (elapsed) *elapsed = up;
    return wallMs() - up;
}

int myPid()
{
#ifdef _WIN32
    return (int)GetCurrentProcessId();
#else
    return (int)getpid();
#endif
}

/* The folder of an exe's path, for comparing two runs' installs (case-folded on Windows). */
std::string runFolder(std::string path)
{
#ifdef _WIN32
    for (char &c : path) {
        if (c == '/') c = '\\';
        c = (char)tolower((unsigned char)c);
    }
    const size_t slash = path.rfind('\\');
#else
    const size_t slash = path.rfind('/');
#endif
    return slash == std::string::npos ? std::string() : path.substr(0, slash);
}

/* The marker's run still going: a live process started from this exe's folder.
 * GoldenEyeVR.exe and GoldenEyeVR-VR.exe share gevr_prefs.txt, so one open
 * while the other starts left the other's marker behind it (report f0743b24:
 * the VR exe waited three minutes for Link, then took the flat game, still
 * open in the launcher, for a crash). The folder check keeps a reused pid of
 * some other program from hiding a real crash. */
bool gameRunAlive(int pid)
{
    if (pid <= 0) return false;
    std::string path;
#ifdef _WIN32
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, (DWORD)pid);
    if (!h) return false;
    DWORD code = 0;
    wchar_t buf[MAX_PATH * 4];
    DWORD n = MAX_PATH * 4;
    const bool alive = GetExitCodeProcess(h, &code) && code == STILL_ACTIVE
        && QueryFullProcessImageNameW(h, 0, buf, &n);
    CloseHandle(h);
    if (!alive) return false;
    path = narrow(std::wstring(buf, n));
#else
    char link[64], buf[4096];
    snprintf(link, sizeof(link), "/proc/%d/exe", pid);
    const ssize_t n = readlink(link, buf, sizeof(buf) - 1);
    if (n <= 0) return false;
    path.assign(buf, (size_t)n);
    const std::string deleted = " (deleted)";   // an update replaced its exe: still this install's run
    if (path.size() > deleted.size() && path.compare(path.size() - deleted.size(), deleted.size(), deleted) == 0)
        path.resize(path.size() - deleted.size());
#endif
    const std::string dir = runFolder(path);
    return !dir.empty() && dir == runFolder(exePath());
}

/* The renderer and its driver ("NVIDIA GeForce GTX 1060/PCIe/SSE2, GL 4.6.0 NVIDIA 566.36"),
 * from GL init (gfx_opengl.cpp); empty before it. A report is sent from the game's
 * menus, after it. */
char s_gpu[256];

/* Build.MANUFACTURER + " " + Build.MODEL's place: the PC, its Windows and its GPU. */
std::string device()
{
    const std::string gpu = s_gpu[0] ? std::string(", ") + s_gpu : std::string();
#ifdef _WIN32
    typedef LONG(WINAPI * RtlGetVersionFn)(OSVERSIONINFOW *);
    OSVERSIONINFOW v;
    memset(&v, 0, sizeof(v));
    v.dwOSVersionInfoSize = sizeof(v);
    RtlGetVersionFn get = (RtlGetVersionFn)(void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion");
    if (get) get(&v);
    char buf[96];
    snprintf(buf, sizeof(buf), "PC Windows %lu.%lu.%lu x64", (unsigned long)v.dwMajorVersion,
             (unsigned long)v.dwMinorVersion, (unsigned long)v.dwBuildNumber);
    return buf + gpu;
#else
    struct utsname u;
    if (uname(&u) != 0) return "PC Linux" + gpu;
    return std::string("PC Linux ") + u.release + " " + u.machine + gpu;
#endif
}

struct CrashRecord {
    long long at = 0;
    std::string summary, trace;
};

/* gevr_crash.txt: "<ms since 1970> <summary>", then the trace. */
bool readCrashRecord(CrashRecord *c)
{
    std::string text;
    if (!readFile(kCrashFile, &text, kMaxTrace + 4096)) return false;
    const size_t nl = text.find('\n');
    std::string first = text.substr(0, nl);
    if (!first.empty() && first.back() == '\r') first.pop_back();
    char *end = nullptr;
    c->at = strtoll(first.c_str(), &end, 10);
    if (c->at <= 0) return false;
    c->summary = end && *end == ' ' ? std::string(end + 1) : std::string();
    c->trace = nl == std::string::npos ? std::string() : text.substr(nl + 1);
    if (c->trace.size() > kMaxTrace) c->trace.resize(kMaxTrace);
    return true;
}

/* gevr_run_hack.txt (gevr_modpack.c hackRunRecord): a run that played an imported community ROM hack */
struct HackRecord {
    int pid = 0;
    long long at = 0;
    std::string name, id, hash, source;
    bool valid() const { return at > 0; }
    std::string describe() const
    {
        return name + " (" + (source.empty() ? std::string("unknown source") : source) + ", cartridge "
            + (hash.empty() ? std::string("unknown") : hash) + ")";
    }
};

bool readHackRecord(HackRecord *h)
{
    std::string text;
    if (!readFile(kHackRunFile, &text, 8192)) return false;
    size_t start = 0;
    bool first = true;
    while (start < text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(start, end - start);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        start = end + 1;
        if (first) {
            first = false;
            char *rest = nullptr;
            h->pid = (int)strtol(line.c_str(), &rest, 10);
            h->at = rest ? strtoll(rest, nullptr, 10) : 0;
            continue;
        }
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = line.substr(0, eq), value = line.substr(eq + 1);
        if (key == "name") h->name = value;
        else if (key == "id") h->id = value;
        else if (key == "hash") h->hash = value;
        else if (key == "source") h->source = value;
    }
    if (h->name.empty()) h->name = h->id.empty() ? std::string("a community ROM hack") : h->id;
    return h->valid();
}

/* gevr_hack_stopped.txt for a crash: the next boot plays GoldenEye and says why (vr_menus.cpp) */
void writeHackStopped(const HackRecord &h)
{
    writeFileAtomic(kHackStoppedFile, "reason=crash\nname=" + h.name + "\nid=" + h.id + "\nhash=" + h.hash
                    + "\nsource=" + h.source + "\nline=\n");
}

/* A saved report's name: the local time, as a file name can have it */
std::string saveName()
{
    const time_t now = time(nullptr);
    struct tm tm;
#ifdef _WIN32
    localtime_s(&tm, &now);
#else
    localtime_r(&now, &tm);
#endif
    char buf[64];
    strftime(buf, sizeof(buf), "gevr-report-%Y%m%d-%H%M%S.txt", &tm);
    return buf;
}

/* Where a saved report is, said in full (the folder the player opens) */
std::string shownPath(const std::string &rel)
{
#ifdef _WIN32
    wchar_t buf[MAX_PATH * 4];
    const DWORD n = GetFullPathNameW(wide(rel).c_str(), MAX_PATH * 4, buf, nullptr);
    return n && n < MAX_PATH * 4 ? narrow(std::wstring(buf, n)) : rel;
#elif defined(ANDROID)
    return "files/" + rel;   // the app's files folder (Klepton's)
#else
    char cwd[4096];
    return getcwd(cwd, sizeof(cwd)) ? std::string(cwd) + "/" + rel : rel;
#endif
}

class LogReporter {
public:
    LogReporter()
    {
#ifdef ANDROID
        // no exe to date (an Android build without MainActivity): the first run of
        // this version stands for the Quest's PackageInfo.lastUpdateTime
        if (prefGet("debug_reports.install_version") != appVersion()) {
            prefSet("debug_reports.install_version", appVersion());
            prefSetInt("debug_reports.install_at", wallMs());
        }
        installTime_ = prefGetInt("debug_reports.install_at", 0);
#else
        installTime_ = fileTimeMs(exePath());
#endif
        const long long offered = prefGetInt("debug_reports.offered_crash", 0);
        long long lastExit = 0;
        sysLogPrintf(0, "reports: install %s version %s%s", isoUtc(installTime_).c_str(), appVersion(),
                     offered ? (", last offered crash " + isoUtc(offered)).c_str() : "");
        CrashRecord record;
        if (readCrashRecord(&record)) {
            const std::string line = describe(record.at, record.summary, installTime_);
            sysLogPrintf(0, "reports: previous crash: %s", line.c_str());
            exitHistory_ += line + "\n";
            lastExit = record.at;
            if (qualifies(record.at, installTime_, offered)) {
                crash_ = record;
                hasCrash_ = true;
                crashTimestamp_ = record.at;
                state_ = "offer";
            }
        }
        // The marker stands in for the exit records Windows doesn't keep for us. A
        // marker older than the install is the update replacing a running game; one
        // followed by a crash record already has its reason; one from before this
        // boot ended with the PC shutting down or restarting, not a game crash.
        const long long previousRun = prefGetInt("debug_reports.foreground_run", 0);
        long long currentElapsed = 0;
        const long long bootAt = bootTimeMs(&currentElapsed);
        const long long previousBoot = prefGetInt("debug_reports.foreground_boot", 0);
        const long long previousElapsed = prefGetInt("debug_reports.foreground_elapsed", 0);
        const bool rebooted = previousRun < bootAt
            || (previousBoot != 0 && llabs(bootAt - previousBoot) > 5000)
            || (previousElapsed != 0 && currentElapsed < previousElapsed);
        const int previousPid = (int)prefGetInt("debug_reports.run_pid", 0);
        const bool stillOpen = previousRun && previousPid != myPid() && gameRunAlive(previousPid);
        if (stillOpen) {
            exitHistory_ += isoUtc(previousRun) + " foreground run still open (pid " + std::to_string(previousPid) + ")\n";
            sysLogPrintf(0, "reports: the run from %s is still open (pid %d), not a crash", isoUtc(previousRun).c_str(), previousPid);
        } else if (previousRun) {
            exitHistory_ += isoUtc(previousRun) + " foreground run without a clean exit" + (rebooted ? " (before a restart of the PC)" : "") + "\n";
        }
        if (!hasCrash_ && !rebooted && !stillOpen && unexpectedExit(previousRun, installTime_, offered, lastExit, bootAt)
            && previousPid != myPid()) {
            crashTimestamp_ = previousRun;
            unexpectedExit_ = true;
            state_ = "offer";
            sysLogPrintf(0, "reports: the run from %s ended unexpectedly", isoUtc(previousRun).c_str());
        }
        // The dead run's own record: an imported community ROM hack is never
        // offered or sent. Another pid's record is the run before this one; this
        // run's boot writes its own (gevr_modpack.c).
        HackRecord hack;
        if (readHackRecord(&hack) && hack.pid != myPid()) {
            removeFile(kHackRunFile);
            if ((hasCrash_ || unexpectedExit_) && hack.at <= crashTimestamp_ + kHackRecordSlackMs) {
                deadHack_ = hack;
                prefSetInt("debug_reports.offered_crash", crashTimestamp_);   // not offered now, nor later
                state_ = "idle";
                writeHackStopped(hack);
                sysLogPrintf(0, "reports: the run from %s played the community ROM hack %s: not sent (the next boot "
                             "plays GoldenEye and says so)", isoUtc(crashTimestamp_).c_str(), hack.describe().c_str());
            }
        }
        foreground(true);
    }

    void foreground(bool active)
    {
        // Only the run that holds the marker clears it: with the other exe open
        // too, its clean exit must not take away this run's.
        if (!active && prefGetInt("debug_reports.run_pid", 0) != myPid()) return;
        long long elapsed = 0;
        const long long boot = bootTimeMs(&elapsed);
        prefSetAll({ { "debug_reports.foreground_run", std::to_string(active ? wallMs() : 0) },
                     { "debug_reports.foreground_boot", std::to_string(active ? boot : 0) },
                     { "debug_reports.foreground_elapsed", std::to_string(active ? elapsed : 0) },
                     { "debug_reports.run_pid", std::to_string(myPid()) } });
    }

    /* A clean exit clears the foreground marker and, when this run did not
     * record a crash of its own, retires any older un-offered crash whose log
     * has now been rotated away (e.g. a --boot-stage / --no-launcher run that
     * skipped the launcher UI and exited cleanly; report fd01e420). */
    void cleanExit(bool supersedeCrash)
    {
        foreground(false);
        if (supersedeCrash) {
            std::lock_guard<std::mutex> lock(lock_);
            if (crashTimestamp_ > 0 && crashTimestamp_ > prefGetInt("debug_reports.offered_crash", 0)) {
                prefSetInt("debug_reports.offered_crash", crashTimestamp_);
            }
            if (state_ == "offer") state_ = "idle";
        }
    }

    std::string status()
    {
        std::lock_guard<std::mutex> lock(lock_);
        return state_;
    }

    void command(const std::string &command)
    {
        std::lock_guard<std::mutex> lock(lock_);
        if (command == "offered") {
            if (crashTimestamp_ != 0) prefSetInt("debug_reports.offered_crash", crashTimestamp_);
            if (state_ == "offer") state_ = "idle";
            return;
        }
        const bool save = command.compare(0, 5, "save|") == 0;
        if (!save && command.compare(0, 5, "send|") != 0) return;
        if (state_ == "sending" || state_ == "saving") return;
        // split("\\|", 4): the build is the rest
        const size_t a = command.find('|', 5);
        const size_t b = a == std::string::npos ? a : command.find('|', a + 1);
        if (b == std::string::npos) { state_ = "error:Invalid report"; return; }
        const std::string note = redact(decode64(command.substr(5, a - 5)));
        const std::string player = redact(decode64(command.substr(a + 1, b - a - 1)));
        const std::string build = command.substr(b + 1);
        if (note.size() > 500 || player.size() > 64 || build.size() > 64) {
            state_ = "error:Report details too long";
            return;
        }
        if (save) {
            // all of it, the hack's crash too: the player attaches it to their own issue
            const bool withCrash = hasCrash_ || unexpectedExit_;
            state_ = "saving";
            worker_.post([this, withCrash, note, player, build] { saveReport(withCrash, note, player, build); });
            return;
        }
        HackRecord now;
        if (readHackRecord(&now) && now.pid == myPid()) {
            sysLogPrintf(0, "reports: not sent: this run plays the community ROM hack %s", now.describe().c_str());
            state_ = "error:Reports from community ROM hacks aren't sent. Save the debug report for a GitHub issue instead.";
            return;
        }
        // a community hack's crash is never sent: a debug log sent after it is this run's alone
        const bool withCrash = (hasCrash_ || unexpectedExit_) && !deadHack_.valid();
        state_ = "sending";
        worker_.post([this, withCrash, note, player, build] { send(withCrash, note, player, build); });
    }

private:
    void setState(const std::string &s)
    {
        std::lock_guard<std::mutex> lock(lock_);
        state_ = s;
    }

    /* What a report holds: the log text (redacted, clipped), the crash's trace and its summary line. */
    struct Bundle {
        std::string plain, trace, crashSummary;
    };

    Bundle bundle(bool withCrash)
    {
        Bundle out;
        std::string text;
        const char *ini = isFile("data/goldeneye-vr.ini") ? "data/goldeneye-vr.ini" : "goldeneye-vr.ini";
        if (isFile(ini)) text += "=== goldeneye-vr.ini ===\n" + tailFile(ini, 50000) + "\n";
        /* Gun fit's gadget poses (bondview2.c gevrGadgetFitEnd): "item left up fwd rx ry rz scale fist" */
        if (isFile("gevr_itempose.txt")) text += "=== gevr_itempose.txt ===\n" + tailFile("gevr_itempose.txt", 20000) + "\n";
        CrashRecord crash;
        bool hasCrash;
        bool unexpected;
        long long crashAt;
        {
            std::lock_guard<std::mutex> lock(lock_);
            crash = crash_;
            hasCrash = hasCrash_;
            unexpected = unexpectedExit_;
            crashAt = crashTimestamp_;
        }
        text += "=== exit history ===\ninstall " + isoUtc(installTime_) + " version " + appVersion() + "\n"
            + (exitHistory_.empty() ? std::string("(no records)\n") : exitHistory_) + "\n";
        text += "=== previous game run ===\n" + tailFile("gevr.prev.log", 1200000);
        text += "\n=== current game run ===\n" + tailFile("gevr.log", 800000);
        text += "\n=== vr_debug.txt ===\n" + tailFile("vr_debug.txt", 600000);   // the Quest's app logcat
        out.plain = redact(text);
        if (out.plain.size() > kMaxLog) out.plain = out.plain.substr(out.plain.size() - kMaxLog);
        out.trace = withCrash && hasCrash ? crash.trace : std::string();
        out.crashSummary = withCrash && hasCrash ? redact(describe(crash.at, crash.summary, installTime_))
            : withCrash && unexpected ? "Previous foreground run from " + isoUtc(crashAt) + " ended unexpectedly" : "";
        if (out.crashSummary.size() > 500) out.crashSummary.resize(500);
        return out;
    }

    /* "save|": the report as a file the player can attach to a GitHub issue, nothing sent */
    void saveReport(bool withCrash, const std::string &note, const std::string &player, const std::string &build)
    {
        try {
            const Bundle b = bundle(withCrash);
            HackRecord now;
            const bool playing = readHackRecord(&now) && now.pid == myPid();
            std::string hack = deadHack_.valid() ? "the run that stopped: " + deadHack_.describe()
                : playing ? "this run: " + now.describe() : std::string("none");
            std::string text = std::string("GoldenEye VR debug report (saved on this device, not sent)\n")
                + "Version: " + appVersion() + "\nBuild: " + build + "\nDevice: " + device() + "\nPlayer: " + player
                + "\nNote: " + note + "\nCrash: " + (b.crashSummary.empty() ? std::string("none") : b.crashSummary)
                + "\nCommunity ROM hack: " + redact(hack) + "\nSaved: " + isoUtc(wallMs()) + "\n\n";
            if (!b.trace.empty()) text += "=== crash trace (gevr_crash.txt) ===\n" + b.trace + "\n";
            text += b.plain;
            makeDirs(kSaveFolder);
            const std::string rel = std::string(kSaveFolder) + "/" + saveName();
            if (!writeFileAtomic(rel, text)) throw HttpError{0, "Could not write " + shownPath(rel)};
            const std::string shown = shownPath(rel);
            sysLogPrintf(0, "reports: saved a debug report to %s (%zu bytes)", shown.c_str(), text.size());
            setState("saved:" + shown);
        } catch (const HttpError &e) {
            sysLogPrintf(1, "reports: save failed: %s", e.message.c_str());
            setState("error:" + e.message);
        } catch (...) {
            setState("error:Could not save the report");
        }
    }

    void send(bool withCrash, const std::string &note, const std::string &player, const std::string &build)
    {
        try {
            const Bundle b = bundle(withCrash);
            const std::string &plain = b.plain;
            const std::string compressed = gzip(plain);
            /* community_hack: the run this report is about played an imported community
             * ROM hack (its name). Never sent so: "" tells the lobby Worker this build
             * checked, where 0.6.4's sent no field and the Worker reads its log instead. */
            const std::string body = std::string("{\"kind\":") + q(withCrash ? "crash" : "manual")
                + ",\"version\":" + q(appVersion()) + ",\"build\":" + q(build)
                + ",\"device\":" + q(device())
                + ",\"player\":" + q(player) + ",\"note\":" + q(note)
                + ",\"crash_summary\":" + q(b.crashSummary)
                + ",\"community_hack\":\"\""
                + ",\"log_gz_b64\":" + q(encodeBase64(compressed))
                + ",\"tombstone_b64\":" + q(encodeBase64(b.trace)) + "}";
            HttpRequest r;
            r.method = "POST";
            r.url = envOr("GEVR_REPORTS_URL", kEndpoint);
            r.body = &body;
            r.connectMs = 10000;
            r.readMs = 20000;
            r.headers.push_back("Content-Type: application/json");
            const HttpReply reply = httpSend(r);
            if (reply.status < 200 || reply.status >= 300) throw HttpError{reply.status, "Server returned HTTP " + std::to_string(reply.status)};
            sysLogPrintf(0, "reports: sent a %s report (%zu bytes of log)", withCrash ? "crash" : "manual", plain.size());
            std::lock_guard<std::mutex> lock(lock_);
            state_ = "sent";
            hasCrash_ = false;
            unexpectedExit_ = false;   // reported: a later debug log is not that crash again
        } catch (const HttpError &e) {
            sysLogPrintf(1, "reports: report failed: %s", e.message.c_str());
            setState("error:" + e.message);
        } catch (...) {
            setState("error:Report failed");
        }
    }

    std::mutex lock_;
    std::string state_ = "idle";
    long long crashTimestamp_ = 0;
    CrashRecord crash_;
    bool hasCrash_ = false;
    bool unexpectedExit_ = false;
    /** The dead run's record when it played an imported community ROM hack: not offered or sent. */
    HackRecord deadHack_;
    /** When this exe was written (installed or updated); crashes before it belong to another build. */
    long long installTime_ = 0;
    /** The records as logged at startup, for the report's exit history section. */
    std::string exitHistory_;
    SerialWorker worker_;   // last
};

LogReporter *s_reporter;
std::atomic<bool> s_recorded{false};

void reporterAtExit(void)
{
    // a clean exit: the marker goes (MainActivity.onDestroy's reporter.foreground(false)),
    // and any older un-offered crash is retired unless this process itself recorded a crash.
    if (s_reporter) s_reporter->cleanExit(!s_recorded.load());
}

LogReporter &reporter()
{
    if (!s_reporter) {
        s_reporter = new LogReporter();   // lives as long as the process, as the Quest's
        atexit(reporterAtExit);
    }
    return *s_reporter;
}

}   // namespace

extern "C" void pcReportSetGpu(const char *text)
{
    snprintf(s_gpu, sizeof(s_gpu), "%s", text ? text : "");
}
std::string pcReportStatus(void) { return reporter().status(); }
void pcReportCommand(const char *cmd) { reporter().command(cmd ? cmd : ""); }

/* Before the game ends itself to start again (pcRestartSelf, the updater): the
 * run ended cleanly, as MainActivity.restartToLauncher's foreground(false). */
void pcReportCleanExit(void)
{
    if (s_reporter) s_reporter->cleanExit(!s_recorded.load());
}

extern "C" {

/* The app in or out of the foreground: MainActivity's onResume/onPause, for an
 * Android build without it (vr_openxr.cpp, from the XR session's state). */
void pcReportForeground(int active)
{
    if (s_reporter) s_reporter->foreground(active != 0);
}

/* At start (crash.c crashInit): read the last run's records before this run's marker. */
void pcReportStartup(void)
{
    reporter();
}

/* A crash or a fatal error (crash.c's handler, sysFatalError): gevr_crash.txt.
 * The first record of a run wins: the handler's has the trace, the fatal
 * error it ends in does not. Plain C stdio: the process is going down. */
void pcCrashRecord(const char *summary, const char *trace)
{
    if (s_recorded.exchange(true)) return;
#if !defined(_WIN32) && !defined(ANDROID)
    /* Linux and Apple: from the signal handler (crash.c), maybe on glibc's
     * abort over a damaged heap with malloc's lock held, so nothing here
     * allocates: a static line, then write() of the trace as given. */
    {
        static char line[600];
        int n = snprintf(line, sizeof(line), "%lld %s", wallMs(), summary ? summary : "");
        if (n < 0) n = 0;
        if (n > (int)sizeof(line) - 2) n = (int)sizeof(line) - 2;
        for (int i = 0; i < n; i++) if (line[i] == '\n' || line[i] == '\r') line[i] = ' ';
        line[n++] = '\n';
        const int fd = open(kCrashFile, O_WRONLY | O_CREAT | O_TRUNC, 0644);   // beside the log, the working folder
        if (fd < 0) return;
        bool ok = write(fd, line, (size_t)n) == n;
        if (ok && trace) {
            const size_t len = strlen(trace);
            ok = write(fd, trace, len) == (ssize_t)len;
        }
        (void)ok;
        close(fd);
        return;
    }
#endif
    FILE *f = openFile(kCrashFile, "wb");   // beside the log (pc_files.cpp: Android's services folder)
    if (!f) return;
    std::string one = summary ? summary : "";
    for (char &c : one) if (c == '\n' || c == '\r') c = ' ';
    fprintf(f, "%lld %s\n%s", wallMs(), one.c_str(), trace ? trace : "");
    fclose(f);
}

}
