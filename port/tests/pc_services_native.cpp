/*
 * The PC services' rules, offline (port/pc: pc_mods.cpp, pc_reports.cpp,
 * pc_friends.cpp, pc_updater.cpp, pc_files.cpp). The cases follow the Java
 * tests where there are some: tools/updater_test/UpdateVersionTest.java,
 * android/app/src/test/.../ModArchiveTest.java and CrashExitPolicyTest.java.
 * Nothing here touches the network.
 *
 *   clang -c port/vr/miniz/miniz.c -o miniz.o
 *   clang -I port/include -c port/src/gevr_sha256.c -o sha256.o
 *   clang++ -std=c++20 -I port/pc -I port/include port/tests/pc_services_native.cpp port/pc/pc_http.cpp port/pc/pc_files.cpp miniz.o sha256.o -lwinhttp -o pc_services_test.exe
 *
 * Run it from an empty folder: it writes its zips and their unpacked files there.
 */
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <string>
#include <thread>
#ifndef _WIN32
#include <unistd.h>   // symlink
#include <signal.h>   // kill, for the still-open run's child
#include <sys/wait.h>
#endif

#include "gevr_bean_import.h"
#include "gevr_bean_ce.h"

extern "C" void sysLogPrintf(int, const char *, ...) {}
void pcRestartSelf(void) {}

/* The Bean import itself (port/src/gevr_bean_import.c, gevr_bean_ce.c) is not
 * linked here: pc_mods.cpp only hands it the picked file. */
static int s_importCalls;
static bool s_importOk;
extern "C" int gevrBeanImportStream(FILE *src, const char *dest, char *msg, size_t msgLen)
{
    s_importCalls++;
    if (src) fclose(src);
    if (s_importOk) {
        FILE *f = fopen((std::string(dest) + "/bond.bin").c_str(), "wb");
        if (f) fclose(f);
        return 1;
    }
    snprintf(msg, msgLen, "stub");
    return -1;
}
extern "C" int gevrBeanImportPercent(void) { return 42; }
extern "C" void gevrBeanImportCancel(void) {}
extern "C" int gevrBeanCeApply(FILE *zip, const char *, char *msg, size_t msgLen)
{
    if (zip) fclose(zip);
    snprintf(msg, msgLen, "stub");
    return -1;
}

#include "../pc/pc_mods.cpp"
#include "../pc/pc_reports.cpp"
#include "../pc/pc_friends.cpp"
#include "../pc/pc_updater.cpp"
#define PC_INSTANCE_NO_UI   // the folder lock without its SDL message
#include "../pc/pc_instance.cpp"

static int failures, checks;
#define CHECK(cond) do { checks++; if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)

/* A zip of 100 GOLDENEYE/N.png and, optionally, one more entry (ModArchiveTest.pack). */
static std::string pack(const char *name, const char *extra = nullptr, const std::string &data = "")
{
    mz_zip_archive z;
    memset(&z, 0, sizeof(z));
    mz_zip_writer_init_file(&z, name, 0);
    for (int i = 0; i < 100; i++) {
        const std::string entry = "GOLDENEYE/" + std::to_string(i) + ".png";
        mz_zip_writer_add_mem(&z, entry.c_str(), "\x01\x02\x03\x04", 4, MZ_DEFAULT_COMPRESSION);
    }
    if (extra) mz_zip_writer_add_mem(&z, extra, data.data(), data.size(), MZ_DEFAULT_COMPRESSION);
    mz_zip_writer_finalize_archive(&z);
    mz_zip_writer_end(&z);
    return name;
}

static bool throws(const std::function<void()> &f, int status = 0)
{
    try { f(); } catch (const HttpError &e) { return e.status == status; }
    return false;
}

/* sha256File (the updater's download check): port/src/gevr_sha256.c on every
 * platform; FIPS 180-4's known answers, the last over many read chunks */
static void testSha256()
{
    CHECK(writeFileAtomic("sha_abc.bin", "abc"));
    CHECK(sha256File("sha_abc.bin") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CHECK(writeFileAtomic("sha_empty.bin", ""));
    CHECK(sha256File("sha_empty.bin") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK(writeFileAtomic("sha_million.bin", std::string(1000000, 'a')));
    CHECK(sha256File("sha_million.bin") == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
    CHECK(sha256File("sha_missing.bin").empty());
    removeFile("sha_abc.bin");
    removeFile("sha_empty.bin");
    removeFile("sha_million.bin");
}

static void testArchive()
{
    UnzipRules png;
    png.kinds = { ".png" };
    png.least = 100;
    // extractsTexturesWithNamesIntact
    CHECK(unzipBounded(pack("t1.zip"), "t1", png, nullptr) == 100);
    CHECK(isFile("t1/GOLDENEYE/42.png"));
    // texturePacksCannotInstallMeshes
    CHECK(unzipBounded(pack("t2.zip", "files/new/char/boilerbond/default.bin", "CAFF"), "t2", png, nullptr) == 100);
    CHECK(!isDir("t2/files"));
    // rejectsTooFewTextures
    {
        mz_zip_archive z;
        memset(&z, 0, sizeof(z));
        mz_zip_writer_init_file(&z, "t3.zip", 0);
        mz_zip_writer_add_mem(&z, "GOLDENEYE/1.png", "\x01\x02\x03\x04", 4, MZ_DEFAULT_COMPRESSION);
        mz_zip_writer_finalize_archive(&z);
        mz_zip_writer_end(&z);
        CHECK(throws([&] { unzipBounded("t3.zip", "t3", png, nullptr); }));
    }
    // preventsZipTraversal (and Windows' own escapes)
    CHECK(throws([&] { unzipBounded(pack("t4.zip", "GOLDENEYE/../../escape.png", "\x01\x02\x03\x04"), "t4", png, nullptr); }));
    CHECK(!isFile("escape.png"));
    CHECK(throws([&] { unzipBounded(pack("t5.zip", "C:/escape.png", "\x01\x02\x03\x04"), "t5", png, nullptr); }));
    CHECK(throws([&] { unzipBounded(pack("t6.zip", "GOLDENEYE\\..\\..\\escape.png", "\x01\x02\x03\x04"), "t6", png, nullptr); }));
    // two names NTFS would make one file
    CHECK(throws([&] { unzipBounded(pack("t7.zip", "goldeneye/42.PNG", "\x01\x02\x03\x04"), "t7", png, nullptr); }));
    // an entry outside the size limits
    CHECK(throws([&] { unzipBounded(pack("t8.zip", "GOLDENEYE/tiny.png", "\x01"), "t8", png, nullptr); }));
    // cancelsDuringExtraction
    CHECK(throws([&] { unzipBounded(pack("t9.zip"), "t9", png, [](int) { return false; }); }, -1));
    // rejectsCorruptCrc: the central directory's CRC of the first entry, one bit off
    {
        pack("t10.zip");
        std::string bytes;
        readFile("t10.zip", &bytes, 1 << 20);
        for (size_t i = 0; i + 20 < bytes.size(); i++) {
            if (bytes[i] == 'P' && bytes[i + 1] == 'K' && bytes[i + 2] == 1 && bytes[i + 3] == 2) {
                bytes[i + 16] ^= 1;
                break;
            }
        }
        writeFileAtomic("t10.zip", bytes);
        CHECK(throws([&] { unzipBounded("t10.zip", "t10", png, nullptr); }));
    }
    // the updater's zip: one top folder taken off, every kind of file
    {
        mz_zip_archive z;
        memset(&z, 0, sizeof(z));
        mz_zip_writer_init_file(&z, "t11.zip", 0);
        mz_zip_writer_add_mem(&z, "GoldenEyeVR-1.2.3-windows-x64/GoldenEyeVR.exe", "MZ..", 4, MZ_DEFAULT_COMPRESSION);
        mz_zip_writer_add_mem(&z, "GoldenEyeVR-1.2.3-windows-x64/VERSION", "1.2.3\n", 6, MZ_DEFAULT_COMPRESSION);
        mz_zip_writer_add_mem(&z, "GoldenEyeVR-1.2.3-windows-x64/licenses/a.txt", "", 0, MZ_DEFAULT_COMPRESSION);
        mz_zip_writer_finalize_archive(&z);
        mz_zip_writer_end(&z);
        UnzipRules all;
        all.least = 1;
        all.minEntry = 0;
        all.stripPrefix = "GoldenEyeVR-1.2.3-windows-x64/";
        std::vector<std::string> files;
        CHECK(unzipBounded("t11.zip", "t11", all, nullptr, &files) == 3);
        CHECK(files.size() == 3 && files[0] == "GoldenEyeVR.exe" && files[2] == "licenses/a.txt");
        CHECK(isFile("t11/VERSION"));
        all.stripPrefix = "GoldenEyeVR-9.9.9-windows-x64/";   // a zip for another version
        CHECK(throws([&] { unzipBounded("t11.zip", "t11b", all, nullptr); }));
    }
}

static void testMods()
{
    CHECK(sameVersion("2026-10-19", "2026.10.19"));
    CHECK(sameVersion("V2025.12.30", "v2025.12.30"));
    CHECK(!sameVersion("1.1", "1.2"));
    // the status line's fields, as vr_menus.cpp splits them
    ModManager &m = mods();
    const std::string status = m.status();
    CHECK(status.find("oddjob-hat\tOddjob's hat\tEurocom / EA (007 Nightfire), GoldenEye VR\tgithub.com/MrSco/goldeneye-vr-mods\t1.1\t0\tnone\t-1\t\t") != std::string::npos);
    CHECK(status.find("ge007-hd\tGoldenEye 007 HD\tintermissionfb and GhostlyDark\tevilgames.eu\tv2025.12.30\t129\tnone\t-1\t\t") == 0);
    // the player's own copy (importOwn): the Bean row's line once the job ends
    auto beanLine = [&] {
        std::string line;
        for (int i = 0; i < 300; i++) {
            const std::string all = m.status();
            const size_t at = all.find("ge007-bean\t");
            line = all.substr(at, all.find('\n', at) - at);
            if (line.find("\timporting\t") == std::string::npos && line.find("\tpatching\t") == std::string::npos) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        return line;
    };
    m.importOwn("ge007-bean", "no-such-copy.7z");
    CHECK(beanLine().find("\terror\t-1\tcould not open that file\t") != std::string::npos);
    CHECK(s_importCalls == 0 && !isDir("texture-packs/.ge007-bean.unpacking"));
    writeFileAtomic("copy.7z", "not a copy");
    m.importOwn("ge007-bean", "copy.7z");
    CHECK(beanLine().find("\terror\t-1\tstub\t") != std::string::npos);   // the import's own message
    CHECK(s_importCalls == 1 && !isDir("texture-packs/.ge007-bean.unpacking") && !isDir("texture-packs/ge007-bean"));
    m.importOwn("ge007-hd", "copy.7z");   // only an own-copy pack imports
    CHECK(s_importCalls == 1);
    m.applyCe("copy.7z");                 // the Community Edition needs the imported copy
    CHECK(beanLine().find("\tpatching\t") == std::string::npos && beanLine().find("\tstub\t") != std::string::npos);
    // a stray file, then a dead link, in the pack's place: cleared, not "could not finish importing"
    s_importOk = true;
    writeFileAtomic("texture-packs/ge007-bean", "stray");
    m.importOwn("ge007-bean", "copy.7z");
    CHECK(beanLine().find("\terror\t") == std::string::npos && isFile("texture-packs/ge007-bean/bond.bin"));
    deleteTree("texture-packs/ge007-bean");
#ifdef _WIN32
    makeDirs("dead-target");
    CHECK(system("cmd /c mklink /J texture-packs\\ge007-bean dead-target >nul") == 0);
    deleteTree("dead-target");
#else
    CHECK(symlink("dead-target", "texture-packs/ge007-bean") == 0);
#endif
    CHECK(!isDir("texture-packs/ge007-bean"));
    m.importOwn("ge007-bean", "copy.7z");
    CHECK(beanLine().find("\terror\t") == std::string::npos && isFile("texture-packs/ge007-bean/bond.bin"));
    deleteTree("texture-packs/ge007-bean");
    s_importOk = false;
}

/* A child process for the still-open marker (report f0743b24): this test's own
 * exe idling (a run from the game's folder), or one from another folder. */
struct Child {
    int pid = 0;
#ifdef _WIN32
    HANDLE h = nullptr;
#endif
};

static Child startChild(bool fromHere, bool exitAtOnce = false, const char *mode = "--idle")
{
    Child c;
#ifdef _WIN32
    wchar_t self[MAX_PATH * 4];
    GetModuleFileNameW(nullptr, self, MAX_PATH * 4);
    wchar_t wmode[32];
    MultiByteToWideChar(CP_UTF8, 0, exitAtOnce ? "--exit" : mode, -1, wmode, 32);
    std::wstring cmd = fromHere ? L"\"" + std::wstring(self) + L"\" " + wmode
                                : std::wstring(L"cmd.exe /c ping -n 5 127.0.0.1");
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    memset(&pi, 0, sizeof(pi));
    if (CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        CloseHandle(pi.hThread);
        c.pid = (int)pi.dwProcessId;
        c.h = pi.hProcess;
    }
    if (exitAtOnce && c.h) {
        WaitForSingleObject(c.h, 10000);
        CloseHandle(c.h);
        c.h = nullptr;
    }
#else
    const std::string self = exePath();
    const pid_t pid = fork();
    if (pid == 0) {
        if (exitAtOnce) _exit(0);
        if (fromHere) execl(self.c_str(), self.c_str(), mode, (char *)nullptr);
        else execl("/bin/sleep", "sleep", "5", (char *)nullptr);
        _exit(1);
    }
    c.pid = (int)pid;
    if (exitAtOnce && pid > 0) waitpid(pid, nullptr, 0);
    else usleep(200000);   // past exec, so /proc/N/exe names the new image
#endif
    return c;
}

static void stopChild(Child &c)
{
#ifdef _WIN32
    if (c.h) {
        TerminateProcess(c.h, 0);
        WaitForSingleObject(c.h, 10000);
        CloseHandle(c.h);
        c.h = nullptr;
    }
#else
    if (c.pid > 0) {
        kill(c.pid, SIGKILL);
        waitpid(c.pid, nullptr, 0);
    }
#endif
    c.pid = 0;
}

/* A marker as a run of pid left it, now (LogReporter.foreground(true)). */
static void writeMarker(int pid)
{
    long long elapsed = 0;
    const long long boot = bootTimeMs(&elapsed);
    prefSetInt("debug_reports.foreground_run", std::max(wallMs(), fileTimeMs(exePath()) + 1000));
    prefSetInt("debug_reports.foreground_boot", boot);
    prefSetInt("debug_reports.foreground_elapsed", elapsed);
    prefSetInt("debug_reports.run_pid", pid);
}

static void testReports()
{
    // CrashExitPolicyTest's qualifies / unexpectedExit
    const long long INSTALL = 1700000000000LL;
    CHECK(!qualifies(INSTALL - 5LL * 86400000, INSTALL, 0));
    CHECK(!qualifies(INSTALL, INSTALL, 0));
    CHECK(qualifies(INSTALL + 60000, INSTALL, 0));
    CHECK(qualifies(INSTALL + 60000, INSTALL, INSTALL + 59999));
    CHECK(!qualifies(INSTALL + 60000, INSTALL, INSTALL + 60000));
    CHECK(!unexpectedExit(INSTALL - 1, INSTALL, 0, 0, 0));
    CHECK(!unexpectedExit(0, INSTALL, 0, 0, 0));
    CHECK(unexpectedExit(INSTALL + 1, INSTALL, 0, 0, 0));
    CHECK(!unexpectedExit(INSTALL + 1, INSTALL, INSTALL + 1, 0, 0));
    const long long markerAt = INSTALL + 3600000;
    CHECK(!unexpectedExit(markerAt, INSTALL, 0, markerAt + 1000, 0));
    CHECK(!unexpectedExit(markerAt, INSTALL, 0, markerAt, 0));
    CHECK(unexpectedExit(markerAt, INSTALL, 0, markerAt - 60000, 0));
    CHECK(!unexpectedExit(markerAt, INSTALL, 0, 0, markerAt + 1000));   // a restart of the PC since
    CHECK(unexpectedExit(markerAt, INSTALL, 0, 0, markerAt - 1000));

    // the device line names the GPU and its driver once GL is up (reports #55)
    {
        const std::string bare = device();
        CHECK(bare.rfind("PC ", 0) == 0 && bare.find("GL ") == std::string::npos);
        pcReportSetGpu("Test GPU/PCIe/SSE2, GL 4.6.0 NVIDIA 999.99");
        CHECK(device() == bare + ", Test GPU/PCIe/SSE2, GL 4.6.0 NVIDIA 999.99");
        pcReportSetGpu("");
        CHECK(device() == bare);
    }

    // LogReporter.redact's two patterns
    CHECK(redact("peer 192.168.1.20:5000 and 10.0.0.5") == "peer [redacted address]:5000 and [redacted address]");
    CHECK(redact("loopback 127.0.0.1 stays") == "loopback 127.0.0.1 stays");
    CHECK(redact("version 1.2.3.4.5 and 1.2.3 and 1234.1.1.1") == "version 1.2.3.4.5 and 1.2.3 and 1234.1.1.1");
    CHECK(redact("a1.2.3.4") == "a[redacted address]");
    CHECK(redact("launcher: lobbyCommand offer|dj0wDQo=\nnext 8.8.8.8\r\n") ==
          "launcher: lobbyCommand offer|[redacted signaling]\nnext [redacted address]\r\n");
    CHECK(redact("lobbyCommand answer|j1|abc|offer|xyz") == "lobbyCommand answer|j1|abc|offer|[redacted signaling]");
    CHECK(redact("offer| before LOBBYCOMMAND") == "offer| before LOBBYCOMMAND");

    // GZIPOutputStream's member, read back with miniz's inflate
    const std::string plain = "=== exit history ===\n" + std::string(5000, 'x') + "\nend\n";
    const std::string gz = gzip(plain);
    CHECK(gz.size() > 18 && (unsigned char)gz[0] == 0x1f && (unsigned char)gz[1] == 0x8b && gz[2] == 8);
    size_t outLen = 0;
    void *back = tinfl_decompress_mem_to_heap(gz.data() + 10, gz.size() - 18, &outLen, 0);
    CHECK(back && std::string((const char *)back, outLen) == plain);
    mz_free(back);
    const unsigned crc = (unsigned char)gz[gz.size() - 8] | ((unsigned char)gz[gz.size() - 7] << 8)
                       | ((unsigned char)gz[gz.size() - 6] << 16) | ((unsigned)(unsigned char)gz[gz.size() - 5] << 24);
    CHECK(crc == (unsigned)mz_crc32(MZ_CRC32_INIT, (const unsigned char *)plain.data(), plain.size()));

    // the crash record the handler writes, read back
    s_recorded = false;
    pcCrashRecord("EXCEPTION 0xc0000005 at 0000 (module 0000 + 0x1234)\n", "BACKTRACE:\n#00\n");
    CrashRecord c;
    CHECK(readCrashRecord(&c));
    CHECK(c.at > INSTALL && c.summary == "EXCEPTION 0xc0000005 at 0000 (module 0000 + 0x1234) " && c.trace == "BACKTRACE:\n#00\n");
    pcCrashRecord("second", "");   // the first record of a run wins
    CHECK(readCrashRecord(&c) && c.trace == "BACKTRACE:\n#00\n");
    removeFile("gevr_crash.txt");

    // stale crash retirement (report fd01e420): a clean exit after skipping the
    // launcher retires an earlier un-offered crash, while the crashing process's
    // own exit (supersedeCrash=false) and backgrounding (foreground(false)) do not.
    removeFile("gevr_prefs.txt");
    const long long crashAt = std::max(wallMs(), fileTimeMs(exePath()) + 60000);
    CHECK(writeFileAtomic("gevr_crash.txt", std::to_string(crashAt) + " EXCEPTION test\n#00\n"));
    {
        LogReporter r1;
        CHECK(r1.status() == "offer");
        // backgrounding without exiting must keep the crash un-offered
        r1.foreground(false);
        CHECK(prefGetInt("debug_reports.offered_crash", 0) == 0);
        // crashing process exiting (s_recorded == true -> supersedeCrash=false) keeps it offered
        r1.cleanExit(false);
        CHECK(prefGetInt("debug_reports.offered_crash", 0) == 0);
        CHECK(prefGetInt("debug_reports.foreground_run", 0) == 0);
    }
    {
        // next run (e.g. --boot-stage skipping launcher) starts with the offer, then exits cleanly
        LogReporter r2;
        CHECK(r2.status() == "offer");
        r2.cleanExit(true);
        CHECK(r2.status() == "idle");
        CHECK(prefGetInt("debug_reports.offered_crash", 0) == crashAt);
        CHECK(prefGetInt("debug_reports.foreground_run", 0) == 0);
    }
    {
        // a later launcher open must not offer that retired crash
        LogReporter r3;
        CHECK(r3.status() == "idle");
        // a newer crash recorded during this run is still offered on the next start
        CHECK(writeFileAtomic("gevr_crash.txt", std::to_string(crashAt + 1000) + " EXCEPTION newer\n#01\n"));
        r3.cleanExit(false);
    }
    {
        LogReporter r4;
        CHECK(r4.status() == "offer");
        r4.cleanExit(true);
    }
    removeFile("gevr_crash.txt");
    removeFile("gevr_prefs.txt");

    // the other exe still open (report f0743b24): its marker is no crash, and
    // its clean exit leaves the marker of the run that took it over
    CHECK(gameRunAlive(myPid()));
    CHECK(!gameRunAlive(0));
    {
        Child open = startChild(true);
        CHECK(open.pid > 0 && gameRunAlive(open.pid));
        writeMarker(open.pid);
        LogReporter r;
        CHECK(r.status() == "idle");
        CHECK(prefGetInt("debug_reports.run_pid", 0) == myPid());
        prefSetInt("debug_reports.run_pid", open.pid);   // the other run's clean exit, after this one took the marker...
        r.foreground(false);                              // ...stands in as a run not holding it
        CHECK(prefGetInt("debug_reports.foreground_run", 0) != 0);
        stopChild(open);
        CHECK(!gameRunAlive(open.pid));
        r.cleanExit(true);
    }
    {
        // a live process from another folder is a reused pid, not the game: still a crash
        Child other = startChild(false);
        CHECK(other.pid > 0 && !gameRunAlive(other.pid));
        writeMarker(other.pid);
        LogReporter r;
        CHECK(r.status() == "offer");
        r.cleanExit(true);
        stopChild(other);
    }
    {
        // a run that is gone left its marker: the crash is offered as before
        Child gone = startChild(true, true);
        CHECK(gone.pid > 0 && !gameRunAlive(gone.pid));
        writeMarker(gone.pid);
        LogReporter r;
        CHECK(r.status() == "offer");
        r.cleanExit(true);
    }
    removeFile("gevr_prefs.txt");

    // imported community ROM hacks (gevr_modpack.h): the dead run's own record decides
    auto fileExists = [](const char *path) {
        FILE *f = fopen(path, "rb");
        if (f) fclose(f);
        return f != nullptr;
    };
    auto hackRecord = [](int pid, long long at) {
        CHECK(writeFileAtomic(kHackRunFile, std::to_string(pid) + " " + std::to_string(at)
                                                + "\nname=GoldenEye Tower\nid=rom-0123456789abcdef0123456789ab\nhash=ab12"
                                                  "\nsource=local import (a patch or cartridge the player chose)\n"));
    };
    auto waitDone = [](LogReporter &r) {
        for (int i = 0; i < 200 && (r.status() == "saving" || r.status() == "sending"); i++)
            std::this_thread::sleep_for(std::chrono::milliseconds(25));
        return r.status();
    };
    {
        // a crash in a hack's run: not offered (now or later), the record used up, the stop
        // handed to the next boot (vr_menus.cpp gevrHackStoppedAtBoot) as a crash
        CHECK(writeFileAtomic("gevr_crash.txt", std::to_string(crashAt) + " EXCEPTION hack\n#00\n"));
        hackRecord(424242, crashAt - 5000);
        LogReporter r;
        CHECK(r.status() == "idle");
        CHECK(prefGetInt("debug_reports.offered_crash", 0) == crashAt);
        CHECK(!fileExists(kHackRunFile));
        std::string stopped;
        CHECK(readFile(kHackStoppedFile, &stopped, 8192) && stopped.find("reason=crash\n") != std::string::npos
              && stopped.find("name=GoldenEye Tower\n") != std::string::npos
              && stopped.find("id=rom-0123456789abcdef0123456789ab\n") != std::string::npos);
        // Save debug report: the bundle in debug-reports/, the hack named, the crash in it
        r.command("save|" + std::string("dGVzdA") + "|QWdlbnQ|test");
        const std::string saved = waitDone(r);
        CHECK(saved.compare(0, 6, "saved:") == 0);
        std::string text;
        const size_t slash = saved.find_last_of("/\\");
        CHECK(readFile(std::string(kSaveFolder) + "/" + saved.substr(slash + 1), &text, 1 << 22)
              && text.find("Community ROM hack: the run that stopped: GoldenEye Tower") != std::string::npos
              && text.find("EXCEPTION hack") != std::string::npos && text.find("Note: test") != std::string::npos);
        r.cleanExit(true);
        removeFile(kHackStoppedFile);
    }
    {
        // a hack record newer than the crash is a later run's (it exited cleanly): the crash is
        // GoldenEye's and offered as before
        CHECK(writeFileAtomic("gevr_crash.txt", std::to_string(crashAt + 2000) + " EXCEPTION retail\n#00\n"));
        hackRecord(424242, crashAt + 2000 + kHackRecordSlackMs + 1000);
        LogReporter r;
        CHECK(r.status() == "offer");
        CHECK(!fileExists(kHackRunFile) && !fileExists(kHackStoppedFile));
        r.cleanExit(true);
    }
    removeFile("gevr_crash.txt");
    {
        // this run plays a hack (its own record): Send debug log refuses, nothing posted
        hackRecord(myPid(), wallMs());
        LogReporter r;
        r.command("send|dGVzdA|QWdlbnQ|test");
        CHECK(r.status().compare(0, 6, "error:") == 0 && r.status().find("community ROM hacks") != std::string::npos);
        r.cleanExit(true);
        removeFile(kHackRunFile);
    }
    removeFile("gevr_prefs.txt");
}

/* One game per folder (pc_instance.cpp): a run holding gevr_run.lock refuses
 * the next, names itself to it, and frees it however it ends. */
static void testInstanceLock()
{
    const char *lock = "test_run.lock";
    removeFile(lock);
    int pid = -1;
    std::string exe = "x";
    CHECK(pcInstanceTryLock(lock, &pid, &exe));
    CHECK(pid == 0 && exe.empty());
    CHECK(pcInstanceTryLock(lock, &pid, &exe));   // held already: still ours
    pcInstanceUnlock();

    Child holder = startChild(true, false, "--hold-lock");
    for (int i = 0; i < 50; i++) {   // until the child has it: its pid in the file
        std::string text;
        if (FILE *f = fopen(lock, "rb")) {
            char buf[64];
            const size_t n = fread(buf, 1, sizeof(buf), f);
            text.assign(buf, n);
            fclose(f);
        }
        if (holder.pid > 0 && atoi(text.c_str()) == holder.pid) break;
#ifdef _WIN32
        Sleep(100);
#else
        usleep(100000);
#endif
    }
    const bool refused = !pcInstanceTryLock(lock, &pid, &exe);
    CHECK(refused);
    CHECK(pid == holder.pid);
    CHECK(exe == instanceExeName());
    stopChild(holder);   // killed, as a crash or Task Manager ends it: no stale lock
    CHECK(pcInstanceTryLock(lock, &pid, &exe));
    pcInstanceUnlock();
    removeFile(lock);
}

static void testFriends()
{
    std::string text = R"({"id":"abc","name":"Natty|Bond","n":7,"x":null})";
    jspan o;
    CHECK(jsonParse(text, &o));
    CHECK(need(o, "id") == "abc");
    CHECK(clean(need(o, "name")) == "Natty Bond");
    CHECK(need(o, "n") == "7");   // getString reads a number as text
    CHECK(throws([&] { need(o, "missing"); }));
    CHECK(throws([&] { need(o, "x"); }));
    CHECK(opt(o, "x").empty() && opt(o, "missing").empty());
    CHECK(optInt(o, "n") == "7" && optInt(o, "missing") == "0");
}

static Release rel(const char *tag, bool pre, bool draft, bool zip)
{
    Release r;
    r.tag = tag;
    r.prerelease = pre;
    r.draft = draft;
    if (zip) r.zipUrl = std::string("https://x/") + tag + ".zip";
    return r;
}

static std::string pickTag(const std::vector<Release> &rs, const char *installed, bool tests)
{
    Release r;
    return pick(rs, installed, tests, &r) ? r.tag : std::string("none");
}

static int sgn(int x) { return x < 0 ? -1 : x > 0 ? 1 : 0; }

static void testUpdater()
{
    // UpdateVersionTest's ordering
    const char *lt[][2] = { {"v0.1.12","v0.1.13"}, {"0.1.9","0.1.10"}, {"v0.1.12","0.2"}, {"0.1.13-test.1","0.1.13"}, {"0.1.13-test.1","0.1.13-test.2"},
        {"0.1.13-test.2","0.1.13-test.10"}, {"0.1.13-rc.1","0.1.13-test.1"}, {"0.1.13-1","0.1.13-alpha"}, {"0.1.13-test","0.1.13-test.1"}, {"0.1.12","0.1.13-test.1"},
        {"0.9","0.10"}, {"1.0.0","1.0.1"} };
    for (auto &p : lt) {
        CHECK(sgn(compare(p[0], p[1])) == -1);
        CHECK(sgn(compare(p[1], p[0])) == 1);
    }
    const char *same[][2] = { {"v0.1.12","0.1.12"}, {"0.1","0.1.0"}, {"V1.2.3","1.2.3+build5"}, {" v0.1.12 ","0.1.12"} };
    for (auto &p : same) CHECK(compare(p[0], p[1]) == 0);
    // pick
    const std::vector<Release> rs = { rel("v0.1.14-test.1", true, false, true), rel("v0.1.15", false, true, true),
        rel("v0.1.13", false, false, true), rel("v0.1.12", false, false, true), rel("v0.1.16", false, false, false) };
    CHECK(pickTag(rs, "0.1.12", false) == "v0.1.13");          // stable offer, draft and zip-less skipped
    CHECK(pickTag(rs, "0.1.12", true) == "v0.1.14-test.1");    // test builds on
    CHECK(pickTag(rs, "0.1.13", false) == "none");             // up to date
    CHECK(pickTag(rs, "0.1.14-test.1", true) == "none");       // on the newest test build
    CHECK(pickTag(rs, "0.1.14-test.1", false) == "none");      // test builds off, older stable
    CHECK(pickTag({ rel("v0.1.14", false, false, true) }, "0.1.14-test.1", false) == "v0.1.14");
    CHECK(pickTag({}, "0.1.12", true) == "none");
    // the Windows zip among a release's files, and GitHub's digest
    CHECK(isWindowsAsset("GoldenEyeVR-0.5.16-windows-x64.zip"));
    CHECK(!isWindowsAsset("GoldenEye-VR-0.5.16.apk") && !isWindowsAsset("GoldenEyeVR-0.5.16-windows-x64.debug")
          && !isWindowsAsset("gevr-server-0.5.16-linux-x64.tar.gz"));
    CHECK(isLinuxAsset("GoldenEyeVR-0.5.16-linux-x64.zip") && !isLinuxAsset("GoldenEyeVR-0.5.16-windows-x64.zip")
          && !isLinuxAsset("gevr-server-0.5.16-linux-x64.tar.gz"));
    const std::vector<Release> parsed = parseReleases(R"([
        {"tag_name":"v0.5.16","prerelease":false,"draft":false,"body":"notes","assets":[
            {"name":"GoldenEye-VR-0.5.16.apk","size":9,"browser_download_url":"https://x/a.apk"},
            {"name":"GoldenEyeVR-0.5.16-windows-x64.zip","size":22000000,"digest":"sha256:ABCDEF0123",
             "browser_download_url":"https://x/w.zip"}]},
        {"tag_name":"v0.5.15","prerelease":true,"assets":[]}])");
    CHECK(parsed.size() == 2);
    CHECK(parsed[0].tag == "v0.5.16" && parsed[0].zipName == "GoldenEyeVR-0.5.16-windows-x64.zip"
          && parsed[0].zipUrl == "https://x/w.zip" && parsed[0].zipSize == 22000000 && parsed[0].zipSha256 == "abcdef0123");
    CHECK(parsed[1].prerelease && parsed[1].zipUrl.empty());
    CHECK(pickTag(parsed, "0.5.15-test.32", false) == "v0.5.16");
    CHECK(throws([] { parseReleases(R"({"message":"Not Found"})"); }));
    // the unpacked zip (package_pc.py's layout): both exes, the DLLs, the launch scripts
    {
        mz_zip_archive z;
        memset(&z, 0, sizeof(z));
        mz_zip_writer_init_file(&z, "t12.zip", 0);
        const char *names[] = { "GoldenEyeVR.exe", "GoldenEyeVR-VR.exe", "phonon.dll", "openxr_loader.dll", "Play VR.cmd",
                                "Play SteamVR.cmd", "Start-SteamVR.ps1", "README.txt", "VERSION", "licenses/openxr-loader.txt" };
        for (const char *n : names) {
            const std::string entry = std::string("GoldenEyeVR-0.5.16-windows-x64/") + n;
            mz_zip_writer_add_mem(&z, entry.c_str(), "0.5.16\n", 7, MZ_DEFAULT_COMPRESSION);
        }
        mz_zip_writer_finalize_archive(&z);
        mz_zip_writer_end(&z);
        UnzipRules all;
        all.least = 1;
        all.minEntry = 0;
        all.stripPrefix = "GoldenEyeVR-0.5.16-windows-x64/";
        std::vector<std::string> files;
        CHECK(unzipBounded("t12.zip", "t12", all, nullptr, &files) == 10);
        CHECK(isFile("t12/Play VR.cmd") && isFile("t12/licenses/openxr-loader.txt"));
        CHECK(stagedProblem(files, "0.5.16\n", "v0.5.16", "0.5.15-test.32", "GoldenEyeVR.exe").empty());
        CHECK(stagedProblem(files, "0.5.16", "v0.5.16", "0.5.15", "GoldenEyeVR-VR.exe").empty());
        CHECK(stagedProblem(files, "0.5.16", "v0.5.16", "0.5.15", "goldeneyevr-vr.EXE").empty());   // NTFS case
        // a zip without the exe that is running (an older flat-only zip under PC VR)
        CHECK(stagedProblem({ "GoldenEyeVR.exe", "VERSION" }, "0.5.16", "v0.5.16", "0.5.15", "GoldenEyeVR-VR.exe")
              == "the download has no GoldenEyeVR-VR.exe");
        CHECK(stagedProblem({ "GoldenEyeVR-VR.exe", "VERSION" }, "0.5.16", "v0.5.16", "0.5.15", "GoldenEyeVR-VR.exe")
              == "the download is not GoldenEye VR for Windows");
        CHECK(stagedProblem(files, "0.5.17", "v0.5.16", "0.5.15", "GoldenEyeVR.exe").find("different version") != std::string::npos);
        CHECK(stagedProblem(files, "", "v0.5.16", "0.5.15", "GoldenEyeVR.exe") == "the download is a different version (none)");
        CHECK(stagedProblem(files, "0.5.16", "v0.5.16", "0.5.17", "GoldenEyeVR.exe") == "that build is older than the one installed");
    }
}

int main(int argc, char **argv)
{
    // the child runs of testReports' still-open marker
    if (argc > 1 && !strcmp(argv[1], "--exit")) return 0;
    if (argc > 1 && !strcmp(argv[1], "--hold-lock")) {
        if (!pcInstanceTryLock("test_run.lock", nullptr, nullptr)) return 2;
#ifdef _WIN32
        Sleep(8000);
#else
        sleep(8);
#endif
        return 0;
    }
    if (argc > 1 && !strcmp(argv[1], "--idle")) {
#ifdef _WIN32
        Sleep(8000);
#else
        sleep(8);
#endif
        return 0;
    }
    testSha256();
    testArchive();
    testMods();
    testReports();
    testInstanceLock();
    testFriends();
    testUpdater();
    printf(failures ? "pc_services: %d of %d failed\n" : "pc_services: all %d passed\n", failures ? failures : checks, checks);
    return failures ? 1 : 0;
}
