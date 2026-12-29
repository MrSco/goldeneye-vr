#include "gevr_control.h"
#include "gevr_log.h"
#include "gevr_logo.h"
#include "gevr_launcher_ui.h"
#include "gevr_settings_ui.h"
#include "gevr_file_list_ui.h"
#if defined(ANDROID) || (defined(GEVR_PC) && !defined(GEVR_WEB) && !defined(GEVR_IOS))
#define GEVR_FILE_LIST 1   // the game's own file list can stand in for the system's window here
#endif
#include "gevr_romcheck.h"
#include "gevr_romlayout.h"
#include "gevr_romimport.h"
#include "gevr_fsreplace.h"
#include "gevr_bean.h"
#include "gevr_gex.h"
#include "gevr_icloud.h"
#include "gevr_sync.h"
#include "gevr_sync_ui.h"
#include "gevr_bean_ce.h"
#include "gevr_oddjobhat.h"
#include "gevr_modpack.h"
#include "gevr_romhack.h"
#include "gevr_resume.h"
#include "gevr_online.h"
#include "gevr_pause_menu.h"   // the Player tab's rows, for the test hook's watch and play
#ifdef GEVR_WEB
#include "web_platform.h"
#endif
/*
 * GoldenEye VR launcher, inside VR.
 *
 * Shown on the virtual screen before the game boots (port/src/main.c calls
 * gevrLauncherRun after inputInit and before romdataInit, so a ROM chosen here
 * is the one the game loads). The model is VirtualBoyGo's: a vr_only app keeps
 * its options inside VR; a 2D launcher activity leaves Quest's shell waiting in
 * the loading space for an XR session (HANDOFF 52).
 *
 * What it offers, and where it lands:
 *  - the ROM in use (the first of gevr_romload.c's names that exists under the
 *    data directory) with its header check, and any other GoldenEye ROMs found
 *    in the data directory, /sdcard/GEVR and /sdcard/Download; picking one
 *    copies it over data/ge.z64. Goldfinger 64 and Tomorrow Never Dies sit
 *    beside it (data/goldfinger64.z64, data/tnd64.z64). The campaign radio
 *    chooses which file Start loads, and the choice is saved;
 *  - Stereo VR or the flat screen (VrPlayMode), right-stick turning, smooth or
 *    snap 30/45/90 (VrUseSnapTurn), the comfort vignette (VrComfortVignette);
 *    saved to goldeneye-vr.ini with the game's own vrSettingsSave.
 *
 * Drawn with the vendored Dear ImGui (port/vr/imgui, OpenGL3 backend on GLES 3)
 * into a 2D texture that vr_screen_present_tex2d hands to the screen quad; the
 * XR frames come from the engine shim's own pump (gevrVrPumpBegin/End), which
 * also brings the session up and loads the ini. Either thumbstick moves between
 * items (ImGui gamepad navigation), A or a trigger selects, B backs out; Start
 * has the focus from the first frame, so A alone starts the game.
 */
#include <cmath>
#include <cstdio>
#include <climits>
#include <cstdlib>
#include <cfloat>
#include <cstring>
#include <string>
#include <utility>
#include <algorithm>
#include <memory>
#include <cctype>
#include <chrono>
#include <future>
#include <vector>
#include <atomic>
#include <mutex>
#include <thread>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include <SDL.h>
#include <SDL_system.h>
#ifdef ANDROID
#include <jni.h>
#include <GLES3/gl3.h>
#ifdef GEVR_NATIVE_SERVICES
#include <dlfcn.h>   // Klepton's file request, looked up by name
/* No MainActivity (Klepton on Vision Pro, gevrAndroidJava 0): the PC's ports of
 * its Java services answer the same messages (port/pc/pc_services.cpp). */
std::string pcServiceString(const char *method);
void pcServiceCommand(const char *method, const char *arg);
bool pcModsImportOwn(const char *id, const std::string &path);   // pc_mods.cpp: a Klepton pick's hand-off
void pcModsApplyCe(const std::string &path);
int pcModsApplyCeWhenReady(const std::string &path);   // 0 started, 1 no Bean, 2 busy
#endif
#else
/* The PC game (docs/pc-platforms.md): desktop GL, and port/pc for what
 * Android's Java does here (pc_launcher.cpp, pc_services.cpp). */
#ifdef GEVR_GLES
#include <GLES3/gl3.h>
#else
#include "../fast3d/glad/glad.h"
#endif
std::string pcServiceString(const char *method);
void pcServiceCommand(const char *method, const char *arg);
bool pcOpenPicker(const char *method);
void pcUseFile(const char *utf8);
std::string pcFilePlaces(std::vector<std::pair<std::string, std::string>> *places);
extern "C" s32 pcPhotoPickOpen(void);
extern "C" s32 pcPhotoPickPoll(char *path, s32 size);
std::string pcTakePickResult(void);   // pc_launcher.cpp: what the last pick started
void pcRestartSelf(void);
void pcQuitApp(void);
extern "C" int sysArgCheck(const char *arg);   // port/src/system.c
#endif
#ifdef GEVR_FLAT
/* a flat game's window, PC or Android phone/tablet (port/flat/window/flat_launcher.cpp) */
struct ImGuiIO;
bool flatLauncherStickClick(int hand);   // a pad's stick click
void flatLauncherInit(ImGuiIO &io);
void flatLauncherShutdown(void);
void flatLauncherFeedInput(ImGuiIO &io);
void flatLauncherDrawPointer(void);
#endif

#include "imgui/imgui.h"
#include "imgui/imgui_impl_opengl3.h"
#ifdef GEVR_VISIONOS
// the active text box's state (the keyboard window); PR/os.h's BLOCKSIZE
// macro would break its template parameter of that name
#pragma push_macro("BLOCKSIZE")
#undef BLOCKSIZE
#include "imgui/imgui_internal.h"
#pragma pop_macro("BLOCKSIZE")
#include "../visionos/vos_bridging.h"
#endif
#if defined(GEVR_FLAT) && !defined(GEVR_HEADLESS)
#endif
#include "vr_input.h"
#include "vr_log.h"
#include "vr_screen.h"
#include "vr_settings.h"
#include "vr_mr.h"
#include "vr_haptics.h"
#include "vr_friends.h"
#include "gevr_add_friend_ui.h"                      // the roster's Add friend, as the ghost boards'
#include "vr_ghosts.h"
#include "gevr_livesplit.h"
#include "gevr_companion.h"
#include "gevr_friends_ui.h"

extern "C" {
int gevrVrPumpBegin(void);            // port/src/gevr_engine_shim.c
void gevrVrPumpEnd(void);
const char *fsFullPath(const char *relPath);  // port/src/fs.c
int fsFileSize(const char *name);             // port/src/fs.c: -1 when absent
extern const char gevrBuildId[];              // generated, port/cmake/buildid.cmake
void vrSettingsSave(void);            // vr_settings.cpp
#if defined(GEVR_IOS) && !defined(GEVR_HEADLESS)
extern int VrICloudSync, VrICloudPacks;   // gevr_settings.c: iCloud, chosen on Play > Sync
#endif
#ifdef GEVR_PCVR
void gfx_pc_mirror_frame(void);       // fast3d gfx_pc.cpp: the desktop mirror window, for the launcher's frames
#endif
void vrEnsurePlayerName(void);        // vr_settings.cpp: make up a name if there is none
extern char g_ActiveExtTexPack[];     // port/src/ext_tex.c: the texture pack in use ("" = none), saved in the ini
void gevrTexpackStartEarly(void);     // fast3d/gfx_pc.cpp: index that pack in the background
void vr_apply_refresh_rate(void);     // vr_openxr.cpp
int vr_get_supported_refresh_rates(int *rates, int capacity);
int gevrVrSessionRunning(void);       // vr_openxr.cpp: includes the unfocused Quest menu
unsigned long long sysGetMicroseconds(void);  // port/src/system.c: wall clock, runs on through a headset's sleep
extern int selected_num_players;      // src/game/front.c
extern int gamemode;                  // src/game/front.c
extern int g_StageNum;                 // port/src/main.c
void bossSetLoadedStage(int stage);
void init_mp_options_for_scenario(int numplayers);
void reset_mp_options_for_scenario(int scenarioid);
void setMPWeaponSet(int setNUM);
int getMPWeaponSet(void);
extern int player_char[];
extern int player_handicap[];
}
#include "net_core.h"
#include "net_game.h"
#include "net_voice.h"
#include "net_discovery.h"
#include "net_ice.h"
#ifdef GEVR_WEB
#ifndef JUICE_MAX_SDP_STRING_LEN
#define JUICE_MAX_SDP_STRING_LEN 8192
#endif
#else
#include "juice/juice.h"
#endif
#ifdef GEVR_FLAT
#include "gevr_keybinds_ui.h"
#endif
static void gevrSpectateControlsPage(const ImVec4 &gold);   // Controls > Spectating (below)
bool vr_begin_eye_render();           // vr_openxr.cpp
void vr_end_eye_render();

// Options > Mods' campaign state (defined after this namespace), for the online engine in it
static void gevrCampaignsTick(Uint32 nowMs);
static void gevrCampaignChoose(int campaign, const char *mod = "");
static int gevrCampaignChosen(void);              // the campaign the next start plays
static const char *gevrCampaignModChosen(void);  // ... and its mod campaign's id ("" none)
static void gevrNoticesAtBoot(const std::string &dir);   // the title's notices (below), raised at boot
static void gevrHackStoppedAtBoot(void);                 // ... a community hack that stopped: GoldenEye again
static void gevrHackStopTick(void);                      // ... and a running one's "hack data: " line ends it
extern "C" void gevrTitleNoticesTick(void);               // ... and the panel opened for them at the title
static void gevrSessionNoticeTick();                     // ... and those a session asks too
#ifdef GEVR_FILE_LIST
static void gevrPhotoFilesAsk();                         // ... and the file list over the FACE page
#endif
extern "C" void gevrSaveCheckLetGo(void);                 // ... the save check, when the game goes on without it

namespace {

const int kTexW = 1280;
const int kTexH = 960;
const long kRomSize = 12582912;       // every retail GoldenEye cartridge

struct RomInfo {
    std::string path;
    std::string status;
    bool good = false;
};

// The same checks as gevr_romload.c: size, byte order, header name, NTSC-U
// cartridge id. The loader converts .v64/.n64 dumps to .z64 order before it
// checks them, so the header is converted here too: a byte-swapped PAL dump
// used to pass on its size alone, enable START and then abort the game.
RomInfo probeRom(const std::string &path)
{
    RomInfo r;
    r.path = path;
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) {
        r.status = "cannot be read";
        return r;
    }
    unsigned char hdr[0x40] = {};
    size_t n = fread(hdr, 1, sizeof(hdr), f);
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fclose(f);

    if (size != kRomSize) {
        r.status = "not a 12 MB GoldenEye ROM (" + std::to_string(size / 1024) + " KB)";
        return r;
    }
    if (n != sizeof(hdr)) {
        r.status = "cannot be read";
        return r;
    }

    const char *order;
    if (hdr[0] == 0x80 && hdr[1] == 0x37 && hdr[2] == 0x12 && hdr[3] == 0x40) {
        order = "";
    } else if (hdr[0] == 0x37 && hdr[1] == 0x80 && hdr[2] == 0x40 && hdr[3] == 0x12) {
        for (size_t i = 0; i + 1 < sizeof(hdr); i += 2) {     // .v64
            std::swap(hdr[i], hdr[i + 1]);
        }
        order = ", byte-swapped";
    } else if (hdr[0] == 0x40 && hdr[1] == 0x12 && hdr[2] == 0x37 && hdr[3] == 0x80) {
        for (size_t i = 0; i + 3 < sizeof(hdr); i += 4) {     // .n64
            std::swap(hdr[i], hdr[i + 3]);
            std::swap(hdr[i + 1], hdr[i + 2]);
        }
        order = ", byte-swapped";
    } else {
        r.status = "not an N64 ROM image";
        return r;
    }

    if (memcmp(hdr + 0x20, "GOLDENEYE", 9) != 0) {
        r.status = "header name is not GOLDENEYE";
        return r;
    }
    if (memcmp(hdr + 0x3b, "NGEE", 4) != 0) {
        const char *region = hdr[0x3e] == 'P' ? "PAL" : hdr[0x3e] == 'J' ? "Japanese" : "non-USA";
        r.status = std::string(region) + " cartridge (" + std::string((const char *)hdr + 0x3b, 4)
            + ") - needs the USA one (NGEE)";
        return r;
    }
    // A correct cartridge header alone does not establish usable game data.
    // Report 109c2b77 reached langInit with a non-1172 language bank.
    std::vector<unsigned char> rom(kRomSize);
    f = fopen(path.c_str(), "rb");
    if (!f) {
        r.status = "cannot be read";
        return r;
    }
    n = fread(rom.data(), 1, rom.size(), f);
    fclose(f);
    if (n != rom.size() || !gevrRomNormaliseOrder(rom.data(), (unsigned int)n)) {
        r.status = "cannot read cartridge data";
        return r;
    }
    char error[192];
    if (!gevrRomCheckFiles(rom.data(), (unsigned int)n, error, sizeof(error))) {
        r.status = error;
        return r;
    }
    r.status = std::string("GoldenEye 007 (USA)") + order + " - OK";
    r.good = true;
    return r;
}

// The data directory is the working directory (fsFullPath gives "./ge.z64");
// show and compare absolute paths.
std::string absPath(const std::string &p)
{
    char buf[PATH_MAX];
    return realpath(p.c_str(), buf) ? std::string(buf) : p;
}

std::string dataDir()
{
    return absPath(fsFullPath("$B"));
}

#ifdef ANDROID
// that folder as a computer shows it over USB. Each APK has its own package: a name written out
// here sent the Steam Frame's players to the Quest's folder (#445)
std::string dataDirOverUsb()
{
    const std::string dir = dataDir();
    const size_t at = dir.find("Android/data/");
    return at == std::string::npos ? dir : dir.substr(at);
}
#endif

bool endsWithRomExt(const char *name)
{
    size_t l = strlen(name);
    if (l < 4) return false;
    const char *e = name + l - 4;
    return strcasecmp(e, ".z64") == 0 || strcasecmp(e, ".v64") == 0 || strcasecmp(e, ".n64") == 0;
}

std::string activeRomPath()
{
    const std::string p = gevrCampaignRomFile(GEVR_CAMPAIGN_GE);   // the loader's own names
    return p.empty() ? p : absPath(p);
}

#ifdef GEVR_FRAME
// The folder the player keeps the APK in (#445): Steam's Lepton shows all of it as the folder the
// app is installed in, so a ROM beside the APK is one the game can read.
const std::string &apkFolder()
{
    static std::string dir;
    static bool asked;
    JNIEnv *env = asked ? nullptr : (JNIEnv *)SDL_AndroidGetJNIEnv();
    jobject activity = env != nullptr ? (jobject)SDL_AndroidGetActivity() : nullptr;
    if (activity == nullptr) return dir;
    asked = true;
    jclass cls = env->GetObjectClass(activity);
    jmethodID m = env->GetMethodID(cls, "getPackageCodePath", "()Ljava/lang/String;");
    jstring apk = m != nullptr ? (jstring)env->CallObjectMethod(activity, m) : nullptr;
    if (env->ExceptionCheck()) env->ExceptionClear();
    if (apk != nullptr) {
        const char *path = env->GetStringUTFChars(apk, nullptr);
        if (path != nullptr) {
            dir = path;
            dir.resize(dir.rfind('/') == std::string::npos ? 0 : dir.rfind('/'));
            env->ReleaseStringUTFChars(apk, path);
        }
        env->DeleteLocalRef(apk);
    }
    env->DeleteLocalRef(cls);
    env->DeleteLocalRef(activity);
    vr_log("launcher: the APK's folder %s, %s", dir.c_str(), access(dir.c_str(), R_OK) == 0 ? "read" : "not read");
    return dir;
}
#endif

std::vector<RomInfo> findRoms(const std::string &active)
{
    std::vector<RomInfo> out;
    // the shared folders where the app may read them (gevr_file_list_ui.h)
    std::string dirs[] = {dataDir(), "/sdcard/GEVR", "/sdcard/Download",
#ifdef GEVR_FRAME
                          apkFolder(),
#endif
    };
    for (const std::string &d : dirs) {
        DIR *dir = opendir(d.c_str());
        if (!dir) continue;
        while (struct dirent *e = readdir(dir)) {
            if (!endsWithRomExt(e->d_name)) continue;
            std::string p = d;
            if (!p.empty() && p.back() != '/') p += '/';
            p += e->d_name;
            if (absPath(p) == active) continue;
#ifdef GEVR_FRAME
            // an APK kept in Downloads: that folder again
            if (d == apkFolder() && std::any_of(out.begin(), out.end(), [&](const RomInfo &r) {
                    return r.path.substr(r.path.rfind('/') + 1) == e->d_name; })) continue;
#endif
            RomInfo r = probeRom(p);
            if (r.good) out.push_back(r);
        }
        closedir(dir);
    }
    return out;
}

// that ROM's place, as the player knows it
std::string romPlace(const std::string &path)
{
#ifdef GEVR_FRAME
    const std::string dir = apkFolder() + "/";
    if (path.compare(0, dir.size(), dir) == 0) return path.substr(dir.size()) + " (beside the APK)";
#endif
    return path;
}

bool copyFile(const std::string &from, const std::string &to)
{
    FILE *in = fopen(from.c_str(), "rb");
    if (!in) return false;
    std::string tmp = to + ".part";
    FILE *o = fopen(tmp.c_str(), "wb");
    if (!o) {
        fclose(in);
        return false;
    }
    std::vector<char> buf(1 << 16);
    size_t n;
    bool ok = true;
    while ((n = fread(buf.data(), 1, buf.size(), in)) > 0) {
        if (fwrite(buf.data(), 1, n, o) != n) {
            ok = false;
            break;
        }
    }
    fclose(in);
    fclose(o);
    if (!ok || !gevrFileReplace(tmp.c_str(), to.c_str())) {   // over the ROM that is there
        remove(tmp.c_str());
        return false;
    }
    return true;
}

// The PC test hook (port/src/libultra.c gevrPollInjectedInput) reaches the
// launcher too: 8000 = A, 4000 = B, a stick y of +-80 moves the focus.
struct Injected {
    unsigned mask = 0;
    int x = 0, y = 0, frames = 0;
};

void pollInjected(Injected &in)
{
    static unsigned tick;
    if (in.frames > 0) {
        in.frames--;
        return;
    }
    in.mask = 0;
    in.x = in.y = 0;
    if ((++tick % 15) != 0) return;
#ifdef GEVR_IOS
    const char *path = "gevr_input.txt";   /* Apple: the app's Documents (its working folder) */
#else
    const char *path = "/sdcard/Android/data/com.gevr.port/files/gevr_input.txt";
#endif
    FILE *f = gevrControlOpen(path, "r");
    if (!f) return;
    int frames = 4;
    if (fscanf(f, "%x %d %d %d", &in.mask, &in.x, &in.y, &frames) >= 1) {
        in.frames = frames < 1 ? 1 : frames > 600 ? 600 : frames;
        vr_log("launcher: injecting buttons %04x stick %d,%d", in.mask, in.x, in.y);
    }
    fclose(f);
    unlink(path);
}

// The system file picker, opened by MainActivity.openRomPicker; it copies the
// chosen file to data/picked.z64, which scan() checks and adopts.
// Issue #16: back to the launcher from a level (port/src/input.c menu hold).
// The launcher runs before the ROM loads, so the app restarts into it.
#ifdef ANDROID
extern "C" int gevrAndroidJava;
extern "C" void vrSettingsFlush(void);   // vr_settings.cpp: a save on its writer thread
extern "C" void gevrRestartTo(const char *where)
{
    vrSettingsFlush();   // the new run reads the settings file
    gevrResumeSet(where);   // where the new run opens (gevr_resume.h)
    if (!gevrAndroidJava) {
        vr_log("launcher: no restart without MainActivity");
        return;
    }
    JNIEnv *env = (JNIEnv *)SDL_AndroidGetJNIEnv();
    jobject activity = (jobject)SDL_AndroidGetActivity();
    if (env == nullptr || activity == nullptr) {
        vr_log("launcher: restart failed (no activity)");
        return;
    }
    jclass cls = env->GetObjectClass(activity);
    jmethodID m = env->GetMethodID(cls, "restartToLauncher", "()V");
    if (m != nullptr) {
        vr_log("launcher: restarting (to %s)", where);
        gevrLogFlush(1000);   // the new process ends this one
        env->CallVoidMethod(activity, m);
    }
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
    }
    env->DeleteLocalRef(cls);
    env->DeleteLocalRef(activity);
}

extern "C" void gevrLobbySessionStopped(void);
extern "C" void gevrQuitApp(void)
{
    vrSettingsFlush();
    if (netIsActive()) gevrLobbySessionStopped();
    if (!gevrAndroidJava) {
        vr_log("launcher: quitting app");
        exit(0);
    }
    JNIEnv *env = (JNIEnv *)SDL_AndroidGetJNIEnv();
    jobject activity = (jobject)SDL_AndroidGetActivity();
    if (env == nullptr || activity == nullptr) {
        vr_log("launcher: quit fallback exit");
        exit(0);
    }
    jclass cls = env->GetObjectClass(activity);
    jmethodID m = env->GetMethodID(cls, "quitApp", "()V");
    if (m != nullptr) {
        vr_log("launcher: quitting app");
        gevrLogFlush(1000);   // MainActivity ends the process
        env->CallVoidMethod(activity, m);
    }
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
    }
    env->DeleteLocalRef(cls);
    env->DeleteLocalRef(activity);
    if (m == nullptr) exit(0);
}
#else
extern "C" void vrSettingsFlush(void);   // vr_settings.cpp: a save on its writer thread
extern "C" void gevrLobbySessionStopped(void);
#ifdef GEVR_PCVR
extern "C" void vr_shutdown(void);
#endif
extern "C" void gevrRestartTo(const char *where)
{
    vrSettingsFlush();   // the new run reads the settings file
    gevrResumeSet(where);   // where the new run opens (gevr_resume.h)
    vr_log("launcher: restarting (to %s)", where);
    pcRestartSelf();
}

extern "C" void gevrQuitApp(void)
{
    vrSettingsFlush();
    if (netIsActive()) gevrLobbySessionStopped();
    vr_log("launcher: quitting app");
#ifdef GEVR_PCVR
    vr_shutdown();
#endif
    pcQuitApp();
}
#endif

// The importer closes the picked file and removes any temporary platform copy.
extern "C" void gevrLauncherModPicked(FILE *f, const char *removeAfter, const char *label);
// A mission left (the panel's Back to title): a restart, the game's front end again.
extern "C" void gevrRestartToTitle(void) { gevrRestartTo(GEVR_RESUME_TITLE); }
extern "C" void gevrLeaveMatch(void)
{
    if (netPracticeActive()) gevrResumeSetArg("practice");   // back on the Practice page (gevr_online.c)
    if (netHordeSoloActive()) gevrResumeSetArg("practice");   // solo Horde is Practice's Horde mode: back there
    // co-op: back on the Coop Campaign page it was started from, on its row (gevr_online.c)
    else if (netCouchCoopActive()) gevrResumeSetArg("coop-here");
    else if (netCoopActive() && !netHordeActive()) gevrResumeSetArg("coop");
    gevrLobbySessionStopped();
    gevrRestartTo(GEVR_RESUME_ONLINE);   // Multiplayer's folder (couch co-op's Coop Campaign page too)
}

#if defined(ANDROID) && defined(GEVR_NATIVE_SERVICES)
/*
 * No MainActivity (Klepton on Vision Pro): Klepton's file request
 * (klepton_import_file in its kl_import.h, looked up by name, so an Android
 * device without it is unaffected) shows visionOS's file picker and copies
 * the choice to where MainActivity's picker would have: data/picked*.z64 for
 * the ROMs, which the launcher adopts as on the Quest. The XBLA copy and the
 * Community Edition updater are staged beside the services' files and handed
 * to the Mods page's import once copied (ModManager.importOwn / applyCe).
 */
namespace {
int (*s_klImport)(const char *title, const char *extensions, const char *dest);
int (*s_klImportStatus)(int ticket);
int s_klTicket;
std::string s_klMethod, s_klDest;
// the pick's message, and whether a Play page pick is still being read (on a thread of its own)
std::mutex s_klLock;
std::string s_klResult;
std::atomic<bool> s_klTaking{false};
int s_klPickNo;
}

static bool gevrKleptonPick(const char *method)
{
    static bool looked;
    if (!looked) {
        looked = true;
        s_klImport = (int (*)(const char *, const char *, const char *))dlsym(RTLD_DEFAULT, "klepton_import_file");
        s_klImportStatus = (int (*)(int))dlsym(RTLD_DEFAULT, "klepton_import_status");
    }
    if (!s_klImport || !s_klImportStatus) return false;
    const char *rom = !strcmp(method, "openRomPicker") ? "picked.z64"
                    : !strcmp(method, "openGexPicker") ? "picked-gex.z64"
                    : !strcmp(method, "openGoldfingerPicker") ? "picked-goldfinger.z64"
                    : !strcmp(method, "openTndPicker") ? "picked-tnd.z64"
                    : !strcmp(method, "openMirrorPicker") ? "picked-mirror.z64"
                    : !strcmp(method, "openMarioPicker") ? "picked-mario.z64" : nullptr;
    const char *files = SDL_AndroidGetExternalStoragePath();
    std::string dest, title, extensions;
    if (!strcmp(method, "openRomPicker") && files) {
        if (s_klTaking) {   // a second pick would clear the first's files half taken (gevrRomImportTakeBegin)
            std::lock_guard<std::mutex> lock(s_klLock);
            s_klResult = "Still reading the files you chose: try again in a moment.";
            return true;
        }
        // anything: ROMs, zips, the XBLA copy, the CE updater (gevrKleptonPickPoll takes it); a name
        // per pick, as the Bean import may still read the last one (pc_mods.cpp removes it after)
        dest = std::string(files) + "/.import-pick-" + std::to_string(++s_klPickNo);
        title = "Choose ROMs, a .zip of them, your GoldenEye XBLA copy or the CE updater";
    } else if (rom) {
        dest = dataDir() + "/" + rom;
        title = !strcmp(method, "openGexPicker") ? "Choose your GoldenEye X ROM"
              : !strcmp(method, "openGoldfingerPicker") ? "Choose your Goldfinger 64 ROM"
              : !strcmp(method, "openTndPicker") ? "Choose your Tomorrow Never Dies 64 ROM"
              : !strcmp(method, "openMirrorPicker") ? "Choose your Mirror ROM"
              : !strcmp(method, "openMarioPicker") ? "Choose your Mario Characters ROM" : "Choose your GoldenEye 007 ROM";
        extensions = "z64,v64,n64";
    } else if (!strcmp(method, "openXblaPicker") && files) {
        dest = std::string(files) + "/.import-xbla";
        title = "Choose your copy of GoldenEye XBLA (its .7z, .zip or Xbox 360 package)";
    } else if (!strcmp(method, "openCePicker") && files) {
        dest = std::string(files) + "/.import-ce.zip";
        title = "Choose the GoldenEye XBLA Community Edition updater";
        extensions = "zip";
    } else if (!strcmp(method, "openModPicker") && files) {
        dest = std::string(files) + "/.import-mod.zip";
        title = "Choose a patch, hacked ROM or converted zip";
        extensions = "ips,bps,xdelta,vcdiff,z64,v64,n64,zip,rar,7z";
    } else {
        return false;
    }
    const int ticket = s_klImport(title.c_str(), extensions.c_str(), dest.c_str());
    if (ticket <= 0) return false;
    s_klTicket = ticket;
    s_klMethod = method;
    s_klDest = dest;
    return true;
}

// A Klepton pick answered: the XBLA copy and the updater go on to the Mods
// page's import; a cancel or a failed copy leaves MainActivity.pickResult's message.
static void gevrKleptonPickPoll()
{
    if (!s_klTicket || !s_klImportStatus) return;
    const int status = s_klImportStatus(s_klTicket);
    if (status == 0) return;   // the picker is still up
    s_klTicket = 0;
    if (status == 1) {
        vr_log("launcher: file picker (%s) copied", s_klMethod.c_str());
        if (s_klMethod == "openXblaPicker") pcModsImportOwn("ge007-bean", s_klDest);
        else if (s_klMethod == "openCePicker") pcModsApplyCe(s_klDest);
        else if (s_klMethod == "openModPicker") {
            // the staged copy goes once it is installed
            FILE *f = fopen(s_klDest.c_str(), "rb");
            if (f) gevrLauncherModPicked(f, s_klDest.c_str(), "ROM hack");
            else s_klResult = "Could not read that file.";
        }
        else if (s_klMethod == "openRomPicker") {
            // the Play page's pick, taken as MainActivity.takeMainPick takes it
            // (gevr_romimport.h): ROMs to the sort, the XBLA copy and the CE
            // updater read from the staged copy where it is. Off the frame: a
            // zip of everything takes seconds.
            const std::string data = dataDir(), pick = s_klDest;
            s_klTaking = true;
            std::thread([data, pick] {
                struct gevrRomImportTake t;
                gevrRomImportTakeBegin(data.c_str());
                gevrRomImportTake(fopen(pick.c_str(), "rb"), "the file chosen", data.c_str(), &t);
                // handed on before the pick ends, so what could not be is said with the ROMs
                const bool bean = t.xbla && pcModsImportOwn("ge007-bean", pick);   // the Play page shows how far it is
                if (t.xbla && !bean) gevrRomImportTakeNote(data.c_str(), "the file chosen", GEVR_ROM_IMPORT_NOTE_MODS_BUSY);
                const std::string ce = t.cePath[0] ? std::string(t.cePath) : t.ce ? pick : std::string();
                const int ceResult = ce.empty() ? -1 : pcModsApplyCeWhenReady(ce);
                if (ceResult > 0) {
                    gevrRomImportTakeNote(data.c_str(), "the file chosen",
                                          ceResult == 1 ? GEVR_ROM_IMPORT_NOTE_NEEDS_BEAN : GEVR_ROM_IMPORT_NOTE_MODS_BUSY);
                }
                // Mods removes the pick once read only when it reads the pick itself
                // (the Bean import, or the CE applied from it, not from its zipped copy)
                if (!bean && !(ceResult == 0 && ce == pick)) remove(pick.c_str());
                const int staged = gevrRomImportTakeEnd(data.c_str());
                if (staged == 0) {   // nothing for the ROM check: the message ends the pick
                    std::lock_guard<std::mutex> lock(s_klLock);
                    s_klResult = bean ? "Importing Bean from your GoldenEye XBLA copy."
                        : ceResult == 0 ? "Applying the Community Edition."
                        : "Nothing this knows in that: choose ROMs, a .zip of them or your GoldenEye XBLA copy.";
                }
                s_klTaking = false;
            }).detach();
        }
    } else {
        std::lock_guard<std::mutex> lock(s_klLock);
        s_klResult = status == 2 ? "No file chosen." : "Could not copy that file.";
    }
}
#endif

// MainActivity.openRomPicker / openGexPicker / openGoldfingerPicker /
// openTndPicker: the system file picker, copying the pick to data/picked*.z64
#ifdef ANDROID
// file: the game's own list chose it, and the picker takes it in place of asking the system
static bool gevrOpenSystemPicker(const char *method, const char *file)
{
    if (!gevrAndroidJava) {   // no MainActivity (see gevrAndroidJava)
        bool ok = false;
#ifdef GEVR_NATIVE_SERVICES
        ok = gevrKleptonPick(method);
#endif
        vr_log("launcher: file picker (%s) %s", method, ok ? "asked of Klepton" : "not available");
        return ok;
    }
    JNIEnv *env = (JNIEnv *)SDL_AndroidGetJNIEnv();
    jobject activity = (jobject)SDL_AndroidGetActivity();
    if (env == nullptr || activity == nullptr) {
        return false;
    }
    jclass cls = env->GetObjectClass(activity);
    if (file != nullptr) {
        jmethodID use = env->GetMethodID(cls, "useFile", "(Ljava/lang/String;)V");
        jstring path = use != nullptr ? env->NewStringUTF(file) : nullptr;
        if (path != nullptr) {
            env->CallVoidMethod(activity, use, path);
            env->DeleteLocalRef(path);
        }
    }
    jmethodID m = env->ExceptionCheck() ? nullptr : env->GetMethodID(cls, method, "()V");
    bool ok = false;
    if (m != nullptr) {
        env->CallVoidMethod(activity, m);
        ok = !env->ExceptionCheck();
    }
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
    }
    env->DeleteLocalRef(cls);
    env->DeleteLocalRef(activity);
    vr_log("launcher: file picker (%s) %s%s", method, ok ? "opened" : "failed", file ? " with the list's file" : "");
    return ok;
}

// MainActivity's int sharedStorageAccess() / void askSharedStorage()
static int gevrSharedStorage(bool ask)
{
    JNIEnv *env = gevrAndroidJava ? (JNIEnv *)SDL_AndroidGetJNIEnv() : nullptr;
    jobject activity = env != nullptr ? (jobject)SDL_AndroidGetActivity() : nullptr;
    if (activity == nullptr) return GEVR_STORAGE_NONE;
    jclass cls = env->GetObjectClass(activity);
    int access = GEVR_STORAGE_NONE;
    if (ask) {
        jmethodID m = env->GetMethodID(cls, "askSharedStorage", "()V");
        if (m != nullptr) env->CallVoidMethod(activity, m);
    } else {
        jmethodID m = env->GetMethodID(cls, "sharedStorageAccess", "()I");
        if (m != nullptr) access = env->CallIntMethod(activity, m);
    }
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        access = GEVR_STORAGE_NONE;
    }
    env->DeleteLocalRef(cls);
    env->DeleteLocalRef(activity);
    return access;
}

#else
// the PC's own dialog, the browser's, the Apple builds' picker: answered at once
static bool gevrOpenSystemPicker(const char *method, const char *file)
{
#ifdef GEVR_FILE_LIST
    if (file != nullptr) pcUseFile(file);
#endif
    const bool ok = !strcmp(method, "openPhotoPicker") ? pcPhotoPickOpen() != 0 : pcOpenPicker(method);
#ifdef GEVR_FILE_LIST
    pcUseFile(nullptr);
#endif
    vr_log("launcher: file picker (%s) %s", method, ok ? "picked" : "closed");
    return ok;
}
#endif

#ifdef GEVR_FILE_LIST
/*
 * The game's own file list (gevr_file_list_ui.h): the Quest 1's build, where the shared storage
 * can be read by path (issue #403: its system file window gave nothing back), and PC VR, where
 * the system's dialog opens on the desktop. Every picker goes through gevrOpenPicker, so every
 * one has it; gevrFileListDraw draws it over the page that asked. Test hook: gevr_filelist.txt
 * beside the settings holds a folder, listed on any headset or PC ("places": the PC's own).
 */
static GevrFileList s_fileList;
static std::string s_fileListResult;   // gevrTakePickResult's, for a cancel
static bool s_fileListHook;

static int gevrFileListAccess()
{
    if (s_fileListHook) return GEVR_STORAGE_READ;
#ifdef ANDROID
    return gevrSharedStorage(false);
#elif defined(GEVR_PCVR)
    return GEVR_STORAGE_READ;
#else
    return GEVR_STORAGE_NONE;   // a window's own dialog is where the player looks
#endif
}

/* the list set up for that picker; false: the system's window it is */
static bool gevrFileListBegin(const char *method)
{
    char hook[512] = "";
#ifdef ANDROID
    const char *hookPath = "/sdcard/Android/data/com.gevr.port/files/gevr_filelist.txt";
#else
    const std::string hookPath = fsFullPath("$S/gevr_filelist.txt");
#endif
    if (FILE *f = fopen(std::string(hookPath).c_str(), "r")) {
        if (!fgets(hook, sizeof(hook), f)) hook[0] = '\0';
        fclose(f);
        hook[strcspn(hook, "\r\n")] = '\0';
    }
    s_fileListHook = hook[0] != '\0';
    if (gevrFileListAccess() == GEVR_STORAGE_NONE) return false;
    s_fileListResult.clear();
#ifdef ANDROID
#ifdef GEVR_FRAME
    s_fileList.systemLabel.clear();   // Lepton's opens out of sight
#endif
    std::error_code ec;
    if (s_fileListHook) s_fileList.begin(method, hook, hook);
    else s_fileList.begin(method, "/sdcard", std::filesystem::is_directory("/sdcard/Download", ec) ? "/sdcard/Download" : "/sdcard");
#else
    s_fileList.systemLabel = "Choose on the desktop";
    s_fileList.places.clear();
    const std::string downloads = pcFilePlaces(&s_fileList.places);
    if (s_fileListHook && strcmp(hook, "places")) s_fileList.begin(method, hook, hook);
    else s_fileList.begin(method, "", downloads);
#endif
    vr_log("launcher: file picker (%s): the game's own list", method);
    return true;
}

static bool gevrOpenPicker(const char *method)
{
    return gevrFileListBegin(method) || gevrOpenSystemPicker(method, nullptr);
}

static int s_photoState;   // gevrPhotoPickPoll's, when the list ends it: -1
static bool gevrFileListUp() { return s_fileList.up(); }

static void gevrFileListDraw()
{
    if (!s_fileList.up()) return;
    std::string file;
    const char *method = s_fileList.method.c_str();
    const bool photo = !strcmp(method, "openPhotoPicker");
    switch (gevrFileListModal(s_fileList, gevrFileListAccess(), &file)) {
    case GEVR_FILES_PICKED:
        // the archive picker is openModPicker with another system window
        if (!strcmp(method, "openHackArchivePicker")) method = "openModPicker";
        if (gevrOpenSystemPicker(method, file.c_str())) break;
        if (photo) s_photoState = -1;
        else s_fileListResult = "Could not read that file.";
        break;
    case GEVR_FILES_SYSTEM:
#ifdef ANDROID
        if (gevrOpenSystemPicker(method, nullptr)) break;
        if (photo) s_photoState = -1;
        else s_fileListResult = "Could not open the file picker.";
#else
        if (gevrOpenSystemPicker(photo || strcmp(method, "openHackArchivePicker") ? method : "openModPicker", nullptr)) break;
        if (photo) s_photoState = -1;
        else s_fileListResult = "No file chosen.";
#endif
        break;
    case GEVR_FILES_ALLOW:
#ifdef ANDROID
        gevrSharedStorage(true);
#endif
        break;
    case GEVR_FILES_CANCELLED:
        // as MainActivity.takePick: the Bean pickers' cancel says nothing
        if (photo) s_photoState = -1;
        else if (strcmp(method, "openXblaPicker") && strcmp(method, "openCePicker")) s_fileListResult = "No file chosen.";
        break;
    }
}
#else
static bool gevrOpenPicker(const char *method) { return gevrOpenSystemPicker(method, nullptr); }
static int gevrFileListAccess() { return GEVR_STORAGE_NONE; }
static bool gevrFileListUp() { return false; }
static void gevrFileListDraw() {}
#endif

bool gevrOpenRomPicker()
{
    return gevrOpenPicker("openRomPicker");
}

/*
 * A picture for the FACE page's photos (gevr_photo.h): the platform's picker,
 * polled. Android: MainActivity.openPhotoPicker copies the pick to
 * data/photo-pick and writes data/photo-pick.state ("1" or "-1"), a Quest 1's
 * from the game's own list in the panel (gevrPhotoFilesAsk); without
 * MainActivity, Klepton's import does the same copy. Elsewhere the PC's
 * chooser (Windows, Linux, the Apple builds) or the browser's file input
 * (pc_launcher.cpp, web_launcher.cpp pcPhotoPick*).
 */
#ifdef ANDROID
static int s_photoKlTicket;

extern "C" s32 gevrPhotoPickOpen(void)
{
    const std::string dir = dataDir();
    remove((dir + "/photo-pick").c_str());
    remove((dir + "/photo-pick.state").c_str());
    if (!gevrAndroidJava) {
#ifdef GEVR_NATIVE_SERVICES
        static int (*imp)(const char *, const char *, const char *);
        if (!imp) imp = (int (*)(const char *, const char *, const char *))dlsym(RTLD_DEFAULT, "klepton_import_file");
        if (imp) {
            s_photoKlTicket = imp("Choose a picture of your face", "jpg,jpeg,png,bmp,gif,webp",
                                  (dir + "/photo-pick").c_str());
            vr_log("face: photo picker %s", s_photoKlTicket > 0 ? "asked of Klepton" : "not available");
            return s_photoKlTicket > 0;
        }
#endif
        vr_log("face: photo picker not available");
        return 0;
    }
    s_photoState = 0;
    if (!gevrFileListBegin("openPhotoPicker")) return gevrOpenSystemPicker("openPhotoPicker", nullptr);
    gevrPhotoFilesAsk();
    return 1;
}

extern "C" s32 gevrPhotoPickPoll(char *path, s32 size)
{
    const std::string dir = dataDir();
    int state = s_photoState;
    s_photoState = 0;
#ifdef GEVR_NATIVE_SERVICES
    if (s_photoKlTicket > 0) {
        static int (*st)(int);
        if (!st) st = (int (*)(int))dlsym(RTLD_DEFAULT, "klepton_import_status");
        const int k = st ? st(s_photoKlTicket) : -1;
        if (k == 0) return 0;
        s_photoKlTicket = 0;
        state = k == 1 ? 1 : -1;
    }
#endif
    if (state == 0) {
        FILE *f = fopen((dir + "/photo-pick.state").c_str(), "rb");
        char buf[8] = "";
        if (!f) return 0;
        const size_t n = fread(buf, 1, sizeof(buf) - 1, f);
        fclose(f);
        if (n == 0) return 0;   /* not written yet (MainActivity renames it in whole): asked again */
        buf[n] = 0;
        remove((dir + "/photo-pick.state").c_str());
        state = atoi(buf) == 1 ? 1 : -1;
    }
    snprintf(path, (size_t)size, "%s/photo-pick", dir.c_str());
    return state;
}
#else
extern "C" s32 gevrPhotoPickOpen(void)
{
#ifdef GEVR_FILE_LIST
    s_photoState = 0;
    if (gevrFileListBegin("openPhotoPicker")) {
        gevrPhotoFilesAsk();
        return 1;
    }
#endif
    return pcPhotoPickOpen();
}
extern "C" s32 gevrPhotoPickPoll(char *path, s32 size)
{
#ifdef GEVR_FILE_LIST
    if (s_photoState) {
        s_photoState = 0;
        return -1;
    }
#endif
    return pcPhotoPickPoll(path, size);
}
#endif

static bool hackHeaderOk(const std::string &path, const char *tag)
{
    FILE *f = fopen(path.c_str(), "rb");
    unsigned char hdr[0x40] = {};
    size_t n;
    long size;
    const struct gevrRomLayout *layout;
    if (!f) return false;
    n = fread(hdr, 1, sizeof(hdr), f);
    fseek(f, 0, SEEK_END);
    size = ftell(f);
    fclose(f);
    if (n != sizeof(hdr) || size <= 0) return false;
    if (!gevrRomNormaliseOrder(hdr, (unsigned int)sizeof(hdr))) return false;
    layout = gevrRomLayoutMatchHeader(hdr, (uint32_t)size);
    return layout && std::strcmp(layout->tag, tag) == 0;
}

static bool adoptHackFile(const char *pickedName, const char *finalName, const char *tag,
                          const char *okText, const char *badText, std::string &message)
{
    const std::string picked = dataDir() + "/" + pickedName;
    struct stat st;
    if (stat(picked.c_str(), &st) != 0) return false;
    if (hackHeaderOk(picked, tag) && gevrRomImportReplace(picked.c_str(), (dataDir() + "/" + finalName).c_str())) {
        message = okText;
        vr_log("launcher: %s adopted", finalName);
        return true;
    }
    message = badText;
    remove(picked.c_str());
    return false;
}

// MainActivity.pickResult: a message about a failed or cancelled pick (a
// successful one shows up as data/picked.z64 instead), read and cleared.
#ifdef ANDROID
std::string gevrTakePickResult()
{
    std::string out;
    if (!gevrAndroidJava) {   // no MainActivity: Klepton's picker, if one is up
#ifdef GEVR_NATIVE_SERVICES
        gevrKleptonPickPoll();
        std::lock_guard<std::mutex> lock(s_klLock);
        out.swap(s_klResult);
#endif
        return out;
    }
    if (!s_fileListResult.empty()) {
        out.swap(s_fileListResult);
        return out;
    }
    JNIEnv *env = (JNIEnv *)SDL_AndroidGetJNIEnv();
    jobject activity = (jobject)SDL_AndroidGetActivity();
    if (env == nullptr || activity == nullptr) {
        return out;
    }
    jclass cls = env->GetObjectClass(activity);
    jfieldID f = env->GetStaticFieldID(cls, "pickResult", "Ljava/lang/String;");
    if (f != nullptr) {
        jstring s = (jstring)env->GetStaticObjectField(cls, f);
        if (s != nullptr) {
            const char *c = env->GetStringUTFChars(s, nullptr);
            if (c) {
                out = c;
                env->ReleaseStringUTFChars(s, c);
            }
            env->SetStaticObjectField(cls, f, nullptr);
            env->DeleteLocalRef(s);
        }
    }
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
    }
    env->DeleteLocalRef(cls);
    env->DeleteLocalRef(activity);
    return out;
}
#else
std::string gevrTakePickResult()
{
#ifdef GEVR_FILE_LIST
    if (!s_fileListResult.empty()) {
        std::string out;
        out.swap(s_fileListResult);
        return out;
    }
#endif
    return pcTakePickResult();   // the PC's picker copied the file already; scan() adopts it
}
#endif

// Update check against the GitHub releases (android UpdateChecker.java, through
// MainActivity.updaterStatus / updaterCommand). Java does the network and the
// install; the launcher shows its state and forwards the buttons.
struct UpdateStatus {
    std::string state;      // idle checking uptodate available downloading permission installing error
    std::string offered;    // version the Update button installs
    std::string message;
    std::string installed;
    int progress = -1;
    bool testBuilds = false;
};

#ifdef ANDROID
static std::string gevrJavaString(const char *method);

UpdateStatus gevrUpdaterStatus()
{
    UpdateStatus st;
    std::string raw;
    if (!gevrAndroidJava) {
        raw = gevrJavaString("updaterStatus");   // the native services' answer, or none
    } else {
    JNIEnv *env = (JNIEnv *)SDL_AndroidGetJNIEnv();
    jobject activity = (jobject)SDL_AndroidGetActivity();
    if (env == nullptr || activity == nullptr) {
        return st;
    }
    jclass cls = env->GetObjectClass(activity);
    jmethodID m = env->GetMethodID(cls, "updaterStatus", "()Ljava/lang/String;");
    if (m != nullptr) {
        jstring s = (jstring)env->CallObjectMethod(activity, m);
        if (!env->ExceptionCheck() && s != nullptr) {
            const char *c = env->GetStringUTFChars(s, nullptr);
            if (c) {
                raw = c;
                env->ReleaseStringUTFChars(s, c);
            }
        }
        if (s != nullptr) env->DeleteLocalRef(s);
    }
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
    }
    env->DeleteLocalRef(cls);
    env->DeleteLocalRef(activity);
    }

    // state \t offered \t progress \t message \t testBuilds \t installed
    std::vector<std::string> f;
    size_t pos = 0;
    while (true) {
        size_t tab = raw.find('\t', pos);
        f.push_back(raw.substr(pos, tab == std::string::npos ? std::string::npos : tab - pos));
        if (tab == std::string::npos) break;
        pos = tab + 1;
    }
    if (f.size() >= 6) {
        st.state = f[0];
        st.offered = f[1];
        st.progress = atoi(f[2].c_str());
        st.message = f[3];
        st.testBuilds = f[4] == "1";
        st.installed = f[5];
    }
#ifdef GEVR_NATIVE_SERVICES
    else if (!gevrAndroidJava) {
        st.state = "idle";
        st.installed = GEVR_APP_VERSION;
    }
#endif
    return st;
}
#else
UpdateStatus gevrUpdaterStatus()
{
    // port/pc/pc_updater.cpp (UpdateChecker, ported): the same line as the Quest's
    UpdateStatus st;
    const std::string raw = pcServiceString("updaterStatus");
    std::vector<std::string> f;
    size_t pos = 0;
    while (true) {
        size_t tab = raw.find('\t', pos);
        f.push_back(raw.substr(pos, tab == std::string::npos ? std::string::npos : tab - pos));
        if (tab == std::string::npos) break;
        pos = tab + 1;
    }
    if (f.size() >= 6) {
        st.state = f[0];
        st.offered = f[1];
        st.progress = atoi(f[2].c_str());
        st.message = f[3];
        st.testBuilds = f[4] == "1";
        st.installed = f[5];
    } else {
        st.state = "idle";
        st.installed = GEVR_APP_VERSION;
    }
    return st;
}
#endif

#ifdef ANDROID
static void gevrJavaCommand(const char *method, const char *arg);

void gevrUpdaterCommand(const char *cmd)
{
    if (!gevrAndroidJava) {
        gevrJavaCommand("updaterCommand", cmd);   // the native services, or nothing
        return;
    }
    JNIEnv *env = (JNIEnv *)SDL_AndroidGetJNIEnv();
    jobject activity = (jobject)SDL_AndroidGetActivity();
    if (env == nullptr || activity == nullptr) {
        return;
    }
    jclass cls = env->GetObjectClass(activity);
    jmethodID m = env->GetMethodID(cls, "updaterCommand", "(Ljava/lang/String;)V");
    if (m != nullptr) {
        jstring s = env->NewStringUTF(cmd);
        env->CallVoidMethod(activity, m, s);
        env->DeleteLocalRef(s);
    }
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
    }
    env->DeleteLocalRef(cls);
    env->DeleteLocalRef(activity);
    vr_log("launcher: updater %s", cmd);
}
#else
void gevrUpdaterCommand(const char *cmd)
{
    pcServiceCommand("updaterCommand", cmd);   // port/pc/pc_updater.cpp
    vr_log("launcher: updater %s", cmd);
}
#endif

// Java calls for the Mods page (MainActivity.modsStatus / modsCommand).
#ifdef ANDROID
static std::string gevrJavaString(const char *method)
{
    std::string out;
    if (!gevrAndroidJava) {   // no MainActivity (see gevrAndroidJava)
#ifdef GEVR_NATIVE_SERVICES
        gevrKleptonPickPoll();   // the Mods page asks every frame: a Bean pick's hand-off
        out = pcServiceString(method);
#endif
        return out;
    }
    JNIEnv *env = (JNIEnv *)SDL_AndroidGetJNIEnv();
    jobject activity = (jobject)SDL_AndroidGetActivity();
    if (env == nullptr || activity == nullptr) {
        return out;
    }
    jclass cls = env->GetObjectClass(activity);
    jmethodID m = env->GetMethodID(cls, method, "()Ljava/lang/String;");
    if (m != nullptr) {
        jstring s = (jstring)env->CallObjectMethod(activity, m);
        if (!env->ExceptionCheck() && s != nullptr) {
            const char *c = env->GetStringUTFChars(s, nullptr);
            if (c) {
                out = c;
                env->ReleaseStringUTFChars(s, c);
            }
        }
        if (s != nullptr) env->DeleteLocalRef(s);
    }
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
    }
    env->DeleteLocalRef(cls);
    env->DeleteLocalRef(activity);
    return out;
}
#else
static std::string gevrJavaString(const char *method)
{
    return pcServiceString(method);   // port/pc/pc_services.cpp
}
#endif

#ifdef ANDROID
static void gevrJavaCommand(const char *method, const char *arg)
{
    if (!gevrAndroidJava) {   // no MainActivity (see gevrAndroidJava)
#ifdef GEVR_NATIVE_SERVICES
        pcServiceCommand(method, arg);
#endif
        return;
    }
    JNIEnv *env = (JNIEnv *)SDL_AndroidGetJNIEnv();
    jobject activity = (jobject)SDL_AndroidGetActivity();
    if (env == nullptr || activity == nullptr) {
        return;
    }
    jclass cls = env->GetObjectClass(activity);
    jmethodID m = env->GetMethodID(cls, method, "(Ljava/lang/String;)V");
    if (m != nullptr) {
        jstring s = env->NewStringUTF(arg);
        env->CallVoidMethod(activity, m, s);
        env->DeleteLocalRef(s);
    }
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
    }
    env->DeleteLocalRef(cls);
    env->DeleteLocalRef(activity);
    // Report commands contain the optional private note and player name.
    if (strcmp(method, "reportCommand") == 0) vr_log("launcher: reportCommand");
    else vr_log("launcher: %s %s", method, arg);
}
#else
static void gevrJavaCommand(const char *method, const char *arg)
{
    pcServiceCommand(method, arg);   // port/pc/pc_services.cpp
}
#endif

static std::string gevrEncodeUrl64(const char *input)
{
    static const char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    std::string out;
    const unsigned char *p = (const unsigned char *)input;
    const size_t n = strlen(input);
    for (size_t i = 0; i < n; i += 3) {
        unsigned value = (unsigned)p[i] << 16;
        if (i + 1 < n) value |= (unsigned)p[i + 1] << 8;
        if (i + 2 < n) value |= p[i + 2];
        out.push_back(alphabet[(value >> 18) & 63]);
        out.push_back(alphabet[(value >> 12) & 63]);
        if (i + 1 < n) out.push_back(alphabet[(value >> 6) & 63]);
        if (i + 2 < n) out.push_back(alphabet[value & 63]);
    }
    return out;
}

static void gevrHapticsPage(const ImVec4 &gold, const ImVec4 &good, const ImVec4 &bad)
{
    static int activeTab = HAPTIC_CAT_PISTOLS;

    ImGui::TextDisabled("Vibration strength (0-10) and length (ms) for each weapon and action; each change buzzes.");

    // Category Tabs (6 categories, keeping every category to <= 8 items so nothing is cut off)
    const char *catNames[] = {
        "Pistols",
        "Automatics",
        "Rifles & Heavy",
        "Melee & Thrown",
        "Gadgets",
        "Damage & Actions"
    };

    for (int i = 0; i < HAPTIC_CAT_COUNT; ++i) {
        if (i > 0) ImGui::SameLine();
        bool isSelected = (activeTab == i);
        if (isSelected) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.35f, 0.30f, 0.15f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_Text, gold);
        }
        if (ImGui::Button(catNames[i])) {
            activeTab = i;
        }
        if (isSelected) {
            ImGui::PopStyleColor(2);
        }
    }

    ImGui::Separator();

    // Scrollable region for table so the footer is always pinned visible and nothing is ever clipped
    const float footerH = ImGui::GetFrameHeightWithSpacing() * 2.0f;
    ImGui::BeginChild("##haptics_scroll", ImVec2(0, -footerH), false, ImGuiWindowFlags_None);
    ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(ImGui::GetStyle().CellPadding.x, 3.0f));

    // Table of items for activeTab
    if (ImGui::BeginTable("haptics_table", 4, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH)) {
        ImGui::TableSetupColumn("Item / Action", ImGuiTableColumnFlags_WidthFixed, 270.0f);
        ImGui::TableSetupColumn("Intensity", ImGuiTableColumnFlags_WidthFixed, 330.0f);
        ImGui::TableSetupColumn("Duration", ImGuiTableColumnFlags_WidthFixed, 390.0f);
        ImGui::TableSetupColumn("Test Feel", ImGuiTableColumnFlags_WidthFixed, 110.0f);
        ImGui::TableHeadersRow();

        int count = vrHapticsGetCount();
        for (int i = 0; i < count; ++i) {
            HapticProfile *p = vrHapticsGetProfileByIndex(i);
            if (!p || p->category != (HapticCategory)activeTab) continue;

            ImGui::PushID(p->iniKey);

            // Column 0: Name
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::Text("%s", p->name);

            // Column 1: Intensity Stepper & Slider
            ImGui::TableNextColumn();
            bool changed = false;
            bool save = false;      // a step or a slider let go: written now (no Back button saves the tab)
            bool sliding = false;   // a slider held: written when it is let go, not every frame
            if (ImGui::Button("-##int", ImVec2(34, 0))) {
                if (p->intensity > 0) {
                    p->intensity--;
                    changed = true;
                }
            }
            ImGui::SameLine();
            ImGui::SetNextItemWidth(170.0f);
            if (ImGui::SliderInt("##int_sl", &p->intensity, 0, 10, "%d")) {
                changed = true;
            }
            save |= ImGui::IsItemDeactivatedAfterEdit();
            sliding |= ImGui::IsItemActive();
            ImGui::SameLine();
            if (ImGui::Button("+##int", ImVec2(34, 0))) {
                if (p->intensity < 10) {
                    p->intensity++;
                    changed = true;
                }
            }

            // Column 2: Duration Stepper & Slider
            ImGui::TableNextColumn();
            if (ImGui::Button("-##dur", ImVec2(34, 0))) {
                if (p->durationMs > 10) {
                    p->durationMs = std::max(10, p->durationMs - 10);
                    changed = true;
                } else if (p->durationMs > 0 && p->intensity == 0) {
                    p->durationMs = 0;
                    changed = true;
                }
            }
            ImGui::SameLine();
            ImGui::SetNextItemWidth(220.0f);
            if (ImGui::SliderInt("##dur_sl", &p->durationMs, 10, 500, "%d ms")) {
                changed = true;
            }
            save |= ImGui::IsItemDeactivatedAfterEdit();
            sliding |= ImGui::IsItemActive();
            ImGui::SameLine();
            if (ImGui::Button("+##dur", ImVec2(34, 0))) {
                if (p->durationMs < 500) {
                    p->durationMs = std::min(500, p->durationMs + 10);
                    changed = true;
                }
            }

            // Column 3: Test Button
            ImGui::TableNextColumn();
            if (ImGui::Button("Test", ImVec2(100, 0)) || changed) {
                vrHapticsTriggerTest(p->id);
            }
            if (save || (changed && !sliding)) {
                vrSettingsSave();
            }

            ImGui::PopID();
        }

        ImGui::EndTable();
    }

    ImGui::PopStyleVar();
    ImGui::EndChild();

    ImGui::Spacing();
    ImGui::Separator();

    // Footer actions
    if (ImGui::Button("Reset Category to Defaults")) {
        vrHapticsResetCategory((HapticCategory)activeTab);
        vrSettingsSave();
    }
    ImGui::SameLine();
    if (ImGui::Button("Reset All to Defaults")) {
        vrHapticsResetAll();
        vrSettingsSave();
    }
}

/*
 * Community ROM hacks (gevr_modpack.h; owner, 2026-12-18): "We support the hacks we support."
 * Nothing from an imported hack is sent: the player can open a GitHub issue of their own, with
 * the debug report saved on the device ("save|", the same bundle a send would have sent).
 * Drawn by the stopped hack's notice (GEVR_NOTICE_HACK) and by Send debug log in a hack's run.
 */
static const char *const kGevrIssuesUrl = "https://github.com/MrSco/goldeneye-vr/issues";

#if defined(GEVR_PC) && !defined(GEVR_IOS) && !defined(GEVR_WEB)
extern "C" s32 pcTestInputActive(void);   // port/pc/pc_testinput.c: a scripted (test) run
#endif
static void gevrOpenUrl(const std::string &url)
{
#if defined(GEVR_PC) && !defined(GEVR_IOS) && !defined(GEVR_WEB)
    if (pcTestInputActive()) {   // a hidden test run opens no browser or Explorer window
        vr_log("hack help: would open %s (a scripted run)", url.c_str());
        return;
    }
#endif
    if (SDL_OpenURL(url.c_str()) != 0) vr_log("hack help: could not open %s: %s", url.c_str(), SDL_GetError());
    else vr_log("hack help: opened %s", url.c_str());
}

#if defined(GEVR_PC) && !defined(GEVR_IOS) && !defined(GEVR_WEB)
#define GEVR_HACK_HELP_FOLDER 1   /* a desktop: the saved report's folder opens */
static void gevrOpenFolderOf(const std::string &path)
{
    std::string dir = path.substr(0, path.find_last_of("/\\"));
    for (char &c : dir) if (c == '\\') c = '/';
    gevrOpenUrl("file:///" + (dir.size() && dir[0] == '/' ? dir.substr(1) : dir));
}
#endif

struct GevrHackSave {
    bool asked = false;      // Save debug report pressed: the reporter's status is its answer
    bool opened = false;     // its folder opened once (a desktop)
    Uint32 lastPoll = 0;
    std::string status;      // "saving", "saved:<path>", "error:<why>"
};
static GevrHackSave s_hackSave;

/* note: what the saved report's Note line says (the hack, why it stopped) */
static void gevrHackHelp(const std::string &note, const ImVec4 &gold, const ImVec4 &good, const ImVec4 &bad)
{
    GevrHackSave &s = s_hackSave;
    ImGui::Spacing();
    ImGui::TextWrapped("If you'd like it looked at, open an issue on GitHub with:");
    for (const char *line : { "screenshots", "the debug report (Save debug report, below)",
                              "the hack's name and where you got it", "your platform, your settings and what you were doing",
                              "anything and everything else you can tell us" }) {
        ImGui::Bullet();
        ImGui::TextWrapped("%s", line);
    }
    ImGui::TextDisabled("Community hack issues are looked at in due time; they aren't high priority.");
    ImGui::TextDisabled("github.com/MrSco/goldeneye-vr/issues");
    ImGui::Spacing();
    if (ImGui::Button("Open GitHub issues")) gevrOpenUrl(kGevrIssuesUrl);
    ImGui::SameLine();
    const Uint32 now = SDL_GetTicks();
    if (s.asked && (now - s.lastPoll > 250 || !s.lastPoll)) {
        s.status = gevrJavaString("reportStatus");
        s.lastPoll = now;
    }
    const bool saving = s.asked && s.status == "saving";
    ImGui::BeginDisabled(saving);
    if (ImGui::Button("Save debug report")) {
        std::string n = note.substr(0, 500);
        gevrJavaCommand("reportCommand", ("save|" + gevrEncodeUrl64(n.c_str()) + "|" + gevrEncodeUrl64(VrPlayerName) + "|"
                                          + gevrBuildId).c_str());
        s.asked = true;
        s.opened = false;
        s.status = "saving";
        s.lastPoll = now;
        vr_log("hack help: saving the debug report");
    }
    ImGui::EndDisabled();
    if (!s.asked) return;
    if (s.status == "saving") {
        ImGui::TextColored(gold, "Saving...");
    } else if (s.status.rfind("saved:", 0) == 0) {
        const std::string path = s.status.substr(6);
        ImGui::TextColored(good, "Saved. Attach this file to your issue:");
        ImGui::TextWrapped("%s", path.c_str());
#ifdef GEVR_HACK_HELP_FOLDER
        if (!s.opened) {
            s.opened = true;
            vr_log("hack help: saved %s", path.c_str());
            gevrOpenFolderOf(path);
        }
        if (ImGui::Button("Open folder")) gevrOpenFolderOf(path);
#else
        if (!s.opened) {
            s.opened = true;
            vr_log("hack help: saved %s", path.c_str());
        }
#endif
    } else if (s.status.rfind("error:", 0) == 0) {
        ImGui::TextColored(bad, "%s", s.status.c_str() + 6);
    }
}

static void gevrReportPage(bool &open, bool crash, const ImVec4 &gold, const ImVec4 &good, const ImVec4 &bad)
{
    static char note[501] = {};
    static Uint32 lastPoll = 0;
    static std::string status;
    Uint32 now = SDL_GetTicks();
    gevrHackRun hack;
    if (!crash && gevrModHackRun(&hack)) {
        /* Send debug log in a community hack's run: nothing is sent */
        static bool said;
        if (!said) {
            said = true;
            vr_log("hack help: debug log asked in the community ROM hack %s: not sent", hack.name);
        }
        ImGui::TextColored(gold, "SEND DEBUG LOG");
        ImGui::TextWrapped("You're playing the community ROM hack %s. Debug logs from community hacks aren't sent.",
                           hack.name);
        gevrHackHelp(std::string("Community ROM hack ") + hack.name + " (" + hack.source + ", cartridge "
                         + (hack.hash[0] ? hack.hash : "unknown") + "): debug log from its run",
                     gold, good, bad);
        ImGui::Spacing();
        if (ImGui::Button("Back", ImVec2(-1, 0))) {
            open = false;
            said = false;
            s_hackSave = GevrHackSave();
        }
        return;
    }
    if (now - lastPoll > 250 || !lastPoll) {
        status = gevrJavaString("reportStatus");
        lastPoll = now;
    }
    if (crash && status == "offer") {
        gevrJavaCommand("reportCommand", "offered");
        status = "idle";
    }
    ImGui::TextColored(gold, crash ? "SEND CRASH REPORT" : "SEND DEBUG LOG");
    ImGui::TextWrapped("This sends the game log, available crash data, your player name and headset model. Network addresses and connection details are removed from text logs.");
    ImGui::Spacing();
    ImGui::TextWrapped("Optional note (what happened just before the problem):");
    ImGui::InputTextMultiline("##reportnote", note, sizeof(note), ImVec2(-1, ImGui::GetTextLineHeight() * 4));
    ImGui::Spacing();
    /*
     * One report per send: after "Sent", Send stays away until the note
     * changes (another problem to tell of) or the page is left. A second press
     * sent the same report again (reports #27 and #28, 2026-11-14).
     */
    static std::string sentNote;
    static bool sentOnce = false;
    const bool alreadySent = sentOnce && status != "sending" && status.rfind("error:", 0) != 0 && sentNote == note;
    if (status != "sending" && !alreadySent && ImGui::Button("Send", ImVec2(-1, 0))) {
        vrHapticsDumpCTable();
        std::string command = "send|" + gevrEncodeUrl64(note) + "|"
            + gevrEncodeUrl64(VrPlayerName) + "|" + gevrBuildId;
        gevrJavaCommand("reportCommand", command.c_str());
        status = "sending";
        sentNote = note;
        sentOnce = true;
    }
    if (status == "sending") ImGui::TextColored(gold, "Sending...");
    else if (status == "sent") ImGui::TextColored(good, "Sent. Thank you.");
    else if (status.rfind("error:", 0) == 0) ImGui::TextColored(bad, "%s", status.c_str() + 6);
    ImGui::Spacing();
    if (ImGui::Button("Back", ImVec2(-1, 0))) {
        open = false;
        sentOnce = false;
    }
}

static std::string gevrDecodeUrl64(const std::string &input)
{
    std::string out;
    unsigned value = 0;
    int bits = -8;
    for (unsigned char c : input) {
        int digit = c >= 'A' && c <= 'Z' ? c - 'A' :
                    c >= 'a' && c <= 'z' ? c - 'a' + 26 :
                    c >= '0' && c <= '9' ? c - '0' + 52 :
                    c == '-' ? 62 : c == '_' ? 63 : -1;
        if (digit < 0) break;
        value = (value << 6) | (unsigned)digit;
        bits += 6;
        if (bits >= 0) {
            out.push_back((char)((value >> bits) & 255));
            bits -= 8;
        }
    }
    return out;
}

static std::vector<std::string> gevrSplitLobbyEvent(const std::string &raw)
{
    std::vector<std::string> fields;
    size_t pos = 0;
    while (true) {
        size_t sep = raw.find('|', pos);
        fields.push_back(raw.substr(pos, sep == std::string::npos ? std::string::npos : sep - pos));
        if (sep == std::string::npos) break;
        pos = sep + 1;
    }
    return fields;
}

static std::vector<std::string> gevrSplit(const std::string &s, char sep)
{
    std::vector<std::string> f;
    size_t pos = 0;
    while (true) {
        size_t at = s.find(sep, pos);
        f.push_back(s.substr(pos, at == std::string::npos ? std::string::npos : at - pos));
        if (at == std::string::npos) break;
        pos = at + 1;
    }
    return f;
}

// Issue #25: the Mods page. Fan-made texture packs that ModManager.java
// downloads from their authors' sites and unpacks into files/texture-packs;
// the renderer (port/fast3d/gevr_texpack.cpp) uses the one picked here from
// the next START. Nothing of theirs ships with the app.
struct ModPack {
    std::string id, title, by, site, version, state, message, update;   // update: a newer release's version
    int mb = 0, progress = -1;
};

/*
 * The main page's START row, with the campaign beside it rather than above:
 * the page is laid out to its last pixel and must not scroll, so choosing
 * a hack campaign costs no height. A hack whose ROM is
 * not installed is listed but disabled; the last three entries open the file
 * picker for it.
 */
enum {
    GEVR_START_ROW_NONE,
    GEVR_START_ROW_START,
    GEVR_START_ROW_CAMPAIGN,    // *campaign changed
    GEVR_START_ROW_PICK_GF,
    GEVR_START_ROW_PICK_TND,
    GEVR_START_ROW_PICK_MIRROR,
    GEVR_START_ROW_PICK_MARIO,
};

// Installed campaign mods, listed after the hacks (docs/rom-hack-converter.md). A mod
// campaign is its cartridge (VrCampaign) plus its id (VrCampaignMod);
// gevrLauncherModsRescan fills this and gevrLauncherModsTick keeps reason.
struct LauncherModCampaign {
    std::string id, title, by, version;
    std::string reason;   // why it can't start now ("needs Goldfinger 64"); "" when it can
    std::string modeReason;   // not in this Play mode ("This mod is for VR"); "" when it can
    int base = 0;
    unsigned playModes = GEVR_MOD_PLAY_ALL;   // its manifest's (GEVR_MOD_PLAY_*)
    bool coop = false;    // its manifest offers online co-op
};
static std::vector<LauncherModCampaign> s_modCampaigns;
extern "C" int gevrCampaignCoopOk(int campaign);   // gevr_romload.c: a mod campaign's co-op too

static const LauncherModCampaign *gevrLauncherModCampaign(const char *id)
{
    for (const LauncherModCampaign &m : s_modCampaigns)
        if (id && id[0] && m.id == id) return &m;
    return nullptr;
}

// The Mods page's mod packs row: what the install and the scan report
// (gevrLauncherModsTick), and what the row asks of them.
struct LauncherModRow {
    std::string id, title, by, version;
    std::string reason;   // why it can't run (a broken install, a missing cartridge, the Play mode); "" when it can
    int base = -1;
    unsigned playModes = 0;   // its manifest's (GEVR_MOD_PLAY_*); 0 when it didn't load
};
static struct {
    std::vector<LauncherModRow> mods;
    bool updatedActive = false;
    bool busy = false;        // an install is running
    std::string message;      // the last pick's, install's or remove's outcome
    bool bad = false;
    bool wantPick = false, alternatePicker = false;
    bool choosing = false, cancelChoice = false;
    int choice = -1, page = 0;
    gevrHackChoices archive{};
    std::string wantRemove;
} s_modsView;

// The campaign combo: GoldenEye or an installed hack campaign, and "Add ... ROM..."
// for each (the START row, Options' Mods tab), and the installed campaign mods
// when mod is given (its id, written on a choice; "" for a cartridge's own).
// Returns a GEVR_START_ROW_ action.
static int gevrCampaignCombo(int *campaign, const bool installed[GEVR_CAMPAIGN_COUNT], bool online, float width,
                             char *mod = nullptr)
{
    static const char *const names[] = { "GoldenEye", "Goldfinger 64", "Tomorrow Never Dies", "Mirror Mode (Wreck)",
                                         "Mario Characters" };
    static_assert(sizeof(names) / sizeof(names[0]) == GEVR_CAMPAIGN_COUNT, "a name for every campaign");
    int action = GEVR_START_ROW_NONE;
    const int shown = *campaign >= 0 && *campaign < GEVR_CAMPAIGN_COUNT ? *campaign : 0;
    const LauncherModCampaign *chosen = mod ? gevrLauncherModCampaign(mod) : nullptr;
    char preview[96];

    if (chosen) snprintf(preview, sizeof(preview), "%s", chosen->title.c_str());
    else snprintf(preview, sizeof(preview), "%s", names[shown]);
    ImGui::SetNextItemWidth(width);
    // online the party plays one campaign (net_core.c's join check): not changed mid-session
    ImGui::BeginDisabled(online);
    if (ImGui::BeginCombo("##campaign", preview, ImGuiComboFlags_HeightLarge)) {
        ImGui::BeginDisabled(s_modsView.busy || s_modsView.choosing);
        if (ImGui::Selectable("Install ROM hack or patch...")) s_modsView.wantPick = true;
        ImGui::EndDisabled();
        ImGui::Separator();
        for (int c = 0; c < GEVR_CAMPAIGN_COUNT; c++) {
            char label[64];

            snprintf(label, sizeof(label), installed[c] ? "%s" : "%s (not installed)", names[c]);
            ImGui::BeginDisabled(!installed[c]);
            if (ImGui::Selectable(label, shown == c && !chosen) && (c != shown || chosen)) {
                *campaign = c;
                if (mod) mod[0] = '\0';
                action = GEVR_START_ROW_CAMPAIGN;
            }
            if (shown == c && !chosen) ImGui::SetItemDefaultFocus();
            ImGui::EndDisabled();
        }
        ImGui::Separator();
        if (ImGui::Selectable("Add Goldfinger 64 ROM...")) action = GEVR_START_ROW_PICK_GF;
        if (ImGui::Selectable("Add Tomorrow Never Dies ROM...")) action = GEVR_START_ROW_PICK_TND;
        if (ImGui::Selectable("Add Mirror Mode ROM...")) action = GEVR_START_ROW_PICK_MIRROR;
        if (ImGui::Selectable("Add Mario Characters ROM...")) action = GEVR_START_ROW_PICK_MARIO;
        // campaign mods (Mods page), each on its cartridge
        if (mod && !s_modCampaigns.empty()) {
            ImGui::Separator();
            for (const LauncherModCampaign &m : s_modCampaigns) {
                char label[128];

                if (!m.reason.empty()) snprintf(label, sizeof(label), "%s (%s)", m.title.c_str(), m.reason.c_str());
                else if (!m.modeReason.empty()) snprintf(label, sizeof(label), "%s (ROM hack): %s", m.title.c_str(), m.modeReason.c_str());
                else snprintf(label, sizeof(label), "%s (ROM hack)", m.title.c_str());
                ImGui::PushID(m.id.c_str());
                // listed, but not started where it can't run (a Play mode its manifest leaves out)
                ImGui::BeginDisabled(!m.reason.empty() || !m.modeReason.empty());
                if (ImGui::Selectable(label, chosen == &m) && chosen != &m) {
                    *campaign = m.base;
                    snprintf(mod, GEVR_MOD_ID_MAX + 1, "%s", m.id.c_str());
                    action = GEVR_START_ROW_CAMPAIGN;
                }
                if (chosen == &m) ImGui::SetItemDefaultFocus();
                ImGui::EndDisabled();
                if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                    gevrTooltip("%s %s by %s\nA ROM hack on %s, with its own save.", m.title.c_str(), m.version.c_str(),
                                m.by.c_str(), names[m.base >= 0 && m.base < GEVR_CAMPAIGN_COUNT ? m.base : 0]);
                ImGui::PopID();
            }
        }
        ImGui::EndCombo();
    }
    ImGui::EndDisabled();
    if (online && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) gevrTooltip("Leave the online game to change campaign.");
    if (ImGui::IsItemHovered())
        gevrTooltip("Choose an installed campaign or install a patch or hacked ROM.\nRestart Game to switch campaigns during play.");
    return action;
}


static void gevrModsPage(Uint32 now, const ImVec4 &gold, const ImVec4 &good, const ImVec4 &bad)
{
    static std::vector<ModPack> packs;
    static Uint32 lastPoll = 0;
    static bool checked = false;
    static std::string beanMessage;   // the picker would not open
    if (!checked) {
        checked = true;
        gevrJavaCommand("modsCommand", "check");   // newer pack releases on GitHub (ModManager.checkLatest)
    }
    if (now - lastPoll > 250 || lastPoll == 0) {
        lastPoll = now;
        gevrBeanInit();   // an imported or downloaded pack becomes available without reopening the launcher
        packs.clear();
        std::string raw = gevrJavaString("modsStatus");
        if (!raw.empty()) {
            for (const std::string &line : gevrSplit(raw, '\n')) {
                std::vector<std::string> f = gevrSplit(line, '\t');
                if (f.size() < 9) continue;
                ModPack p;
                p.id = f[0];
                p.title = f[1];
                p.by = f[2];
                p.site = f[3];
                p.version = f[4];
                p.mb = atoi(f[5].c_str());
                p.state = f[6];
                p.progress = atoi(f[7].c_str());
                p.message = f[8];
                if (f.size() > 9) p.update = f[9];
                packs.push_back(p);
            }
        }
    }

    if (ImGui::RadioButton("Original", !gevrBeanIsEnabled() && !g_ActiveExtTexPack[0])) {
        g_ActiveExtTexPack[0] = '\0';
        gevrBeanSetEnabled(0);
    }
    if (ImGui::IsItemHovered()) gevrTooltip("The game's own look. The packs below change it from your next game.");
    bool beanListed = false;
    if (ImGui::BeginTable("##visual-packs", 3, ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("Look", ImGuiTableColumnFlags_WidthStretch, 1.4f);
        ImGui::TableSetupColumn("Status", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableSetupColumn("Actions", ImGuiTableColumnFlags_WidthStretch, 1.2f);
        for (const ModPack &p : packs) {
            if (p.id == "oddjob-hat") continue;   // a mod, not a look: the row above Done
            ImGui::PushID(p.id.c_str());
            const bool bean = p.id == "ge007-bean";
            const bool installed = p.state == "installed";
            const bool busy = p.state == "downloading" || p.state == "installing" || p.state == "importing" || p.state == "patching";
            const bool localBean = bean && gevrBeanIsAvailable();
            const bool usable = installed || localBean;
            const bool active = bean ? gevrBeanIsEnabled() : !gevrBeanIsEnabled() && p.id == g_ActiveExtTexPack;
            const char *title = bean ? "XBLA / Bean" : p.id == "ge007-hd-ai" ? "HD + AI" : "HD";
            beanListed |= bean && usable;
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            // Bean's meshes are GoldenEye's models remade: off in a hack campaign
            // but Mirror Mode, which keeps GoldenEye's (and Bean flips them with it)
            ImGui::BeginDisabled(!usable || (bean && (!gevrCampaignRetailArt(gevrCampaignChosen()) || gevrCampaignModChosen()[0])));
            if (ImGui::RadioButton(title, active)) {
                snprintf(g_ActiveExtTexPack, 256, "%s", p.id.c_str());
                gevrBeanSetEnabled(bean);
                vrSettingsSave();
            }
            ImGui::EndDisabled();
            // one line a pack: under the tab rows and above START the tab does not scroll
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
                if (bean) gevrTooltip("%s: meshes + textures\nby %s\nFrom your own copy of the game\nIn game: VR options, or hold one grip + right-stick click for 1 second",
                                            p.title.c_str(), p.by.c_str());
                else gevrTooltip("%s: textures\nby %s\n%s\nVersion %s", p.title.c_str(), p.by.c_str(), p.site.c_str(), p.version.c_str());
            }
            ImGui::TableNextColumn();
            const std::string &message = bean && p.message.empty() ? beanMessage : p.message;
            if (busy) {
                const char *verb = p.state == "downloading" ? "Downloading" : p.state == "importing" ? "Importing"
                                   : p.state == "patching" ? "Applying CE" : "Unpacking";
                if (p.progress >= 0) ImGui::TextColored(gold, "%s %d%%", verb, p.progress);
                else ImGui::TextColored(gold, "%s...", verb);
            } else if (!message.empty()) {
                // the failure in the status's place, cut to the column; hovering shows it whole
                ImGui::PushStyleColor(ImGuiCol_Text, bad);
                gevrLauncherStatus(message.c_str());
                ImGui::PopStyleColor();
            } else {
                ImGui::TextColored(p.state == "error" ? bad : usable ? good : ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled),
                                   "%s%s", active ? "Selected" : installed ? "Installed" : localBean ? "Local files"
                                   : p.state == "error" ? (bean ? "Import failed" : "Download failed") : "Not installed",
                                   p.update.empty() ? "" : ", update");
            }
            ImGui::TableNextColumn();
            if (busy) {
                // the Community Edition's patch runs to its end once started
                if (p.state != "patching" && ImGui::Button("Cancel")) gevrJavaCommand("modsCommand", "cancel");
            } else if (bean && !installed) {
                // Never downloaded: the player picks their own copy of the
                // release and ModManager imports Bean's files from it
                // (port/src/gevr_bean_import.c)
                const char *label = "Choose copy...";
                if (ImGui::Button(label))
                    beanMessage = gevrOpenPicker("openXblaPicker") ? "" : "Could not open the file picker.";
            } else if (!installed || !p.update.empty()) {
                char label[64];
                snprintf(label, sizeof(label), "%s (%d MB)", installed ? "Update" : p.state == "error" ? "Retry" : "Download", p.mb);
                if (ImGui::Button(label)) gevrJavaCommand("modsCommand", ("install:" + p.id).c_str());
            }
            if (installed) {
                if (!p.update.empty()) ImGui::SameLine();
                if (ImGui::SmallButton("Remove")) {
                    if (bean) gevrBeanSetEnabled(0);
                    if (p.id == g_ActiveExtTexPack) g_ActiveExtTexPack[0] = '\0';
                    vrSettingsSave();
                    gevrJavaCommand("modsCommand", ("remove:" + p.id).c_str());
                }
                // The Community Edition over the imported copy (port/src/gevr_bean_ce.c):
                // the player picks its updater zip once, then switches it here
                if (bean) {
                    ImGui::SameLine();
                    if (gevrBeanCeApplied()) {
                        bool ce = VrBeanCommunityEdition != 0;
                        if (ImGui::Checkbox("CE", &ce)) { VrBeanCommunityEdition = ce ? 1 : 0; vrSettingsSave(); }
                        if (ImGui::IsItemHovered())
                            gevrTooltip("GoldenEye XBLA Community Edition: new skies, Frigate's water,\nprops and fixes over your copy. From the next level you start.");
                    } else {
                        if (ImGui::SmallButton("CE..."))
                            beanMessage = gevrOpenPicker("openCePicker") ? "" : "Could not open the file picker.";
                        if (ImGui::IsItemHovered())
                            gevrTooltip("Apply the GoldenEye XBLA Community Edition to your copy:\nchoose its updater, CommunityEditionUpdaterV6.zip.");
                    }
                }
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::BeginDisabled(!gevrCampaignRetailArt(gevrCampaignChosen()) || gevrCampaignModChosen()[0]);
    if (!beanListed && gevrBeanIsAvailable() && ImGui::RadioButton("XBLA / Bean (local files)", gevrBeanIsEnabled())) {
        gevrBeanSetEnabled(1);
        vrSettingsSave();
    }
    ImGui::EndDisabled();
    if ((!gevrCampaignRetailArt(gevrCampaignChosen()) || gevrCampaignModChosen()[0]) && gevrBeanIsAvailable())
        ImGui::TextWrapped("XBLA / Bean is off while this ROM hack is chosen.");
    else if (gevrBeanIsEnabled()) {
        // How to toggle Bean in game is the Bean row's tooltip: with the HD fill
        // row and Done's blood patch, its two lines ran the page past the panel.
        // the pictures Bean leaves at the cartridge's, from an installed HD pack (gfx_pc.cpp tp_find)
        const char *fill = nullptr;
        for (const char *id : { "ge007-hd-ai", "ge007-hd" })
            for (const ModPack &p : packs)
                if (!fill && p.id == id && p.state == "installed") fill = p.id == "ge007-hd-ai" ? "HD + AI" : "HD";
        bool on = VrBeanFillTextures != 0;
        char label[96];
        snprintf(label, sizeof(label), "Fill Bean's gaps with %s textures", fill ? fill : "HD");
        ImGui::BeginDisabled(fill == nullptr);
        if (ImGui::Checkbox(label, &on)) { VrBeanFillTextures = on ? 1 : 0; vrSettingsSave(); }
        ImGui::EndDisabled();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            gevrTooltip(fill ? "Pictures the XBLA release left as the cartridge's (the stage pictures and the like)\ncome from the %s pack."
                                   : "Install the HD or HD + AI pack above to fill the pictures\nthe XBLA release left as the cartridge's.", fill);
    }
    else if (!gevrBeanIsAvailable())
        ImGui::TextWrapped("XBLA / Bean reads your own GoldenEye XBLA: its .7z, .zip or Xbox 360 package. Nothing is downloaded.");
    ImGui::Separator();

    // GoldenEye X's first-person guns, read from the player's own patched ROM
    // (port/src/gevr_gex.c, docs/gex-weapons.md); nothing of it ships. The
    // picker copies the file to data/picked-gex.z64, adopted as gex.z64 when
    // its header names GoldenEye X.
    static int s_gexRom = -1;
    static bool s_gexPicking = false;
    static std::string s_gexMessage;
    if (s_gexRom < 0) s_gexRom = gevrGexRomFile()[0] ? 1 : 0;   // where the game loads it from
    if (s_gexPicking) {
        const std::string r = gevrTakePickResult();
        if (!r.empty()) {
            s_gexMessage = r;
            s_gexPicking = false;
        }
    }
    {
        const std::string picked = dataDir() + "/picked-gex.z64";
        struct stat st;
        if (stat(picked.c_str(), &st) == 0) {
            char head[0x40] = {0};
            FILE *f = fopen(picked.c_str(), "rb");
            const bool read = f != nullptr && fread(head, 1, sizeof(head), f) == sizeof(head);
            if (f) fclose(f);
            const bool isGex = read && st.st_size == 0x2000000 && (unsigned char)head[0] == 0x80
                && (unsigned char)head[1] == 0x37 && memcmp(head + 0x20, "GoldenEye X", 11) == 0;
            if (isGex && gevrRomImportReplace(picked.c_str(), (dataDir() + "/gex.z64").c_str())) {
                s_gexMessage = "GoldenEye X ROM chosen.";
                s_gexRom = 1;
                vr_log("launcher: GoldenEye X ROM adopted");
            } else {
                s_gexMessage = "That is not a GoldenEye X .z64 ROM (Perfect Dark 1.1 with the GE-X 6a patch).";
                remove(picked.c_str());
            }
            s_gexPicking = false;
        }
    }
    ImGui::TextColored(gold, "GOLDENEYE X");
    bool gex = VrGexGuns != 0;
    // Off for a Goldfinger 64 or Tomorrow Never Dies run (gevr_romload.c): its
    // models would replace the hack's guns and its textures share Goldfinger's ids.
    ImGui::BeginDisabled(gevrCampaignChosen() != GEVR_CAMPAIGN_GE || gevrCampaignModChosen()[0]);
    if (ImGui::Checkbox("GE-X guns, hands and watch", &gex)) { VrGexGuns = gex ? 1 : 0; vrSettingsSave(); }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::SmallButton(s_gexRom ? "Change ROM..." : "Choose ROM...")) {
        s_gexPicking = gevrOpenPicker("openGexPicker");
        s_gexMessage = s_gexPicking ? "Pick the GoldenEye X ROM in the window that opened."
                                    : "Could not open the file picker.";
    }
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::TextWrapped("%s", !s_gexMessage.empty() ? s_gexMessage.c_str()
                       : (gevrCampaignChosen() != GEVR_CAMPAIGN_GE || gevrCampaignModChosen()[0]) ? "Off while a hack campaign is chosen."
                       : s_gexRom ? "Uses your GoldenEye X ROM."
                                  : "Needs your own GoldenEye X ROM: Perfect Dark 1.1 with the GE-X 6a patch.");
    ImGui::PopStyleColor();
    if (gex && gevrBeanIsEnabled()) ImGui::TextDisabled("GE-X supplies first-person gear; Bean supplies the world.");
    // Wreck's blood patch (chr.c chrCreateHitPuffs): a cosmetic table, so it goes
    // with every look and campaign, and online each headset its own.
    ImGui::Separator();
    bool blood = VrBloodPatch != 0;
    if (ImGui::Checkbox("Blood patch (by Wreck)", &blood)) { VrBloodPatch = blood ? 1 : 0; vrSettingsSave(); }
    if (ImGui::IsItemHovered())
        gevrTooltip("Shot guards spray the red blood sparks Rare left in the game,\ninstead of smoke and sparks, and leave blood on the walls\nand pools on the floor.");
    // Oddjob's hat shares the row: a mod pack (ModManager "oddjob-hat") the
    // player downloads here, then turns on and off.
    for (const ModPack &p : packs) {
        if (p.id != "oddjob-hat") continue;
        ImGui::PushID("oddjob-hat");
        ImGui::SameLine();
        const bool busy = p.state == "downloading" || p.state == "installing";
        if (busy) {
            ImGui::TextColored(gold, "Oddjob's hat %d%%", p.progress < 0 ? 0 : p.progress);
            ImGui::SameLine();
            if (ImGui::SmallButton("Cancel")) gevrJavaCommand("modsCommand", "cancel");
        } else if (p.state == "installed" || gevrHatAvailable()) {
            bool hat = VrOddjobHat != 0;
            if (ImGui::Checkbox("Oddjob's hat", &hat)) { VrOddjobHat = hat ? 1 : 0; vrSettingsSave(); }
            if (ImGui::IsItemHovered())
                gevrTooltip("Throwing knives are Oddjob's hat (007 Nightfire): in your hand,\nin flight and lying about. Only the look changes.");
            if (!p.update.empty()) {
                ImGui::SameLine();
                if (ImGui::SmallButton("Update")) gevrJavaCommand("modsCommand", "install:oddjob-hat");
            }
            if (p.state == "installed") {
                ImGui::SameLine();
                if (ImGui::SmallButton("Remove")) gevrJavaCommand("modsCommand", "remove:oddjob-hat");
            }
        } else {
            if (ImGui::SmallButton(p.state == "error" ? "Retry Oddjob's hat" : "Get Oddjob's hat"))
                gevrJavaCommand("modsCommand", "install:oddjob-hat");
            if (ImGui::IsItemHovered())
                gevrTooltip(p.state == "error" ? "%s" : "Throwing knives become Oddjob's hat (007 Nightfire).\nA small download.",
                                  p.message.c_str());
        }
        ImGui::PopID();
    }

}

static void gevrHackLibrary(const ImVec4 &gold, const ImVec4 &good, const ImVec4 &bad)
{
    ImGui::Separator();
    ImGui::PushID("mod-packs");
    ImGui::TextColored(gold, "ROM HACKS");
    ImGui::SameLine();
    ImGui::BeginDisabled(s_modsView.busy || s_modsView.choosing);
    if (ImGui::SmallButton("Install from file...")) s_modsView.wantPick = true;
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        gevrTooltip("Choose an IPS, BPS or xdelta patch, a hacked ROM, ZIP, RAR or 7z.\nThen select the hack under CAMPAIGN.");
    ImGui::SameLine();
#ifdef ANDROID
    if (gevrAndroidJava) {
        ImGui::BeginDisabled(s_modsView.busy || s_modsView.choosing);
        if (ImGui::SmallButton("Browse archives...")) {
            s_modsView.alternatePicker = true;
            s_modsView.wantPick = true;
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
    }
#endif
    char installedLabel[48];
    snprintf(installedLabel, sizeof(installedLabel), "Installed (%d)...", (int)s_modsView.mods.size());
    if (ImGui::SmallButton(installedLabel)) ImGui::OpenPopup("installed-mods");
    if (s_modsView.choosing) {
        const auto &files = s_modsView.archive;
        const int pages = (files.count + 3) / 4;
        int &page = s_modsView.page;
        ImGui::TextColored(gold, "Choose one file");
        if (pages > 1) {
            ImGui::SameLine();
            ImGui::BeginDisabled(page == 0);
            if (ImGui::SmallButton("Previous")) --page;
            ImGui::EndDisabled();
            ImGui::SameLine(); ImGui::Text("%d / %d", page + 1, pages); ImGui::SameLine();
            ImGui::BeginDisabled(page + 1 >= pages);
            if (ImGui::SmallButton("Next")) ++page;
            ImGui::EndDisabled();
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Cancel")) s_modsView.cancelChoice = true;
        for (int i = page * 4; i < files.count && i < page * 4 + 4; ++i) {
            ImGui::PushID(i);
            const std::string name = files.names[i];
            const std::string shown = name.size() > 62 ? name.substr(0, 23) + "..." + name.substr(name.size()-35) : name;
            if (ImGui::Selectable(shown.c_str())) s_modsView.choice = i;
            if (ImGui::IsItemHovered() || ImGui::IsItemFocused()) gevrTooltip("%s", name.c_str());
            ImGui::PopID();
        }
    } else if (s_modsView.busy) {
        ImGui::TextColored(gold, "Reading ROM hack...");
    } else if (!s_modsView.message.empty()) {

        ImGui::PushStyleColor(ImGuiCol_Text, s_modsView.bad ? bad : good);
        ImGui::TextWrapped("%s", s_modsView.message.c_str());
        ImGui::PopStyleColor();
    }
    if (ImGui::BeginPopup("installed-mods")) {
        static std::string confirm;   // Remove asks once more
        if (s_modsView.mods.empty()) ImGui::TextDisabled("No ROM hacks installed.");
        static int page = 0;
        if (ImGui::IsWindowAppearing()) { confirm.clear(); page = 0; }
        const int count = (int)s_modsView.mods.size(), pages = (count + 3) / 4;
        if (page >= pages) page = pages ? pages - 1 : 0;
        if (pages > 1) {
            ImGui::BeginDisabled(!page);
            if (ImGui::Button("Previous")) { --page; confirm.clear(); }
            ImGui::EndDisabled();
            ImGui::SameLine(); ImGui::Text("%d / %d", page + 1, pages); ImGui::SameLine();
            ImGui::BeginDisabled(page + 1 >= pages);
            if (ImGui::Button("Next")) { ++page; confirm.clear(); }
            ImGui::EndDisabled();
        }
        for (int i = page * 4; i < count && i < page * 4 + 4; ++i) {
            const LauncherModRow &m = s_modsView.mods[i];
            ImGui::PushID(m.id.c_str());
            ImGui::BeginDisabled(s_modsView.busy || s_modsView.choosing);
            const bool selected = m.id == gevrCampaignModChosen();
            ImGui::BeginDisabled(selected || !m.reason.empty() || netIsActive());
            if (ImGui::SmallButton(selected ? "Selected" : "Select")) {
                gevrCampaignChoose(m.base, m.id.c_str());
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndDisabled();
            ImGui::SameLine();
            // one ID for both labels (###), so a pad's focus stays on it for the second A
            if (ImGui::SmallButton(confirm == m.id ? "Sure?###remove" : "Remove###remove")) {
                if (confirm == m.id) {
                    s_modsView.wantRemove = m.id;
                    confirm.clear();
                } else {
                    confirm = m.id;
                }
            }
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::PushTextWrapPos(ImGui::GetFontSize() * 36);
            ImGui::TextWrapped("%s %s", m.title.c_str(), m.version.c_str());
            if (!m.reason.empty()) ImGui::TextColored(bad, "%s", m.reason.c_str());
            ImGui::PopTextWrapPos();
            ImGui::PopID();
        }
        ImGui::EndPopup();
    }
    ImGui::PopID();
}

// Names: printable ASCII, which the game's font can draw over a player's head,
// less '|', the lobby service's field separator.
int nameCharFilter(ImGuiInputTextCallbackData *data)
{
    return data->EventChar < 0x20 || data->EventChar > 0x7e || data->EventChar == '|';
}

extern "C" uint16_t get_mTrack2Vol(void);
extern "C" void set_mTrack2Vol(uint16_t);
extern "C" void musicTrack1ApplySeqpVol(uint16_t);
extern "C" void musicTrack3ApplySeqpVol(uint16_t);
extern "C" void gevrSndApplySfxVolume(uint16_t);

// How this headset reached its game: through the internet lobby (ICE) or the
// LAN. A host migration rejoins the same way (gevrLobbyGameTick).
static bool g_joinedViaInternet = false;

static std::string gevrLobbyName()
{
    char name[GEVR_MAX_NAME_LEN];
    snprintf(name, sizeof(name), "%s's game", VrPlayerName);
    return name;
}

// The lobby service's visibility: the host page's choice, or private for a
// lobby the Friends page started to invite into (VrMpVisibility stays as chosen).
static const char *gevrVisibilityName(int visibility)
{
    return visibility == 2 ? "friends" : visibility == 1 ? "private" : "public";
}
static const char *s_hostVisibility = nullptr;
extern "C" const char *gevrHostedLobbyVisibility(void)
{
    if (netCouchCoopActive() || netPracticeActive() || netHordeSoloActive()) return "local";   // couch co-op, Practice, solo Horde: on this machine only, never joinable
    return !netIsHost() ? "" : s_hostVisibility ? s_hostVisibility : gevrVisibilityName(VrMpVisibility);
}

/* "VR players only" for the lobby service: the host's setting goes with its
 * create and refresh commands; what this player plays with goes with list and
 * join (net_protocol.h NET_INPUT_*), so a flat player is not offered the game. */
extern "C" int gevrNetLocalInputClass(void);   // net_core.c
static std::string gevrInputClassField(void) { return "|" + std::to_string(gevrNetLocalInputClass()); }
/* What this build's internet link speaks, for the lobby service (docs/web-platform.md):
 * "both" with WebRTC (net_ice.cpp answers a browser's offer and joins a browser host),
 * so browser players see its games and it sees theirs; empty: juice only, as before. */
#if defined(GEVR_WEBRTC) || defined(GEVR_WEB)
static const char *gevrLobbyTransport(void) { return "both"; }
#else
static const char *gevrLobbyTransport(void) { return ""; }
#endif
/* Start the internet link to a game's host: WebRTC to a browser host ("webrtc", from
 * JOINED's last field), juice to a native one as every build did before. */
static bool gevrIceStartClientFor(const std::vector<std::string> &f)
{
    if (f.size() >= 5 && f[4] == "webrtc")
        return netIceStartWebRtcClient(f[1].c_str(), f[2].c_str(), f[3].c_str());
    return netIceStartClient(f[1].c_str(), f[2].c_str(), f[3].c_str());
}
static const char *gevrVrOnlyField(void) { return VrMpVrOnly ? "|1" : "|0"; }

/* The host's heartbeat: refresh|players|open|maxPlayers|vrOnly|flatPlayers. The
 * flat count (net_core.c) never above the players the service is told of. */
static std::string gevrLobbyRefreshCommand(int players)
{
    const int maxP = netGetMaxPlayers();
    const int flat = std::min(netGetFlatPlayerCount(), players);
    return "refresh|" + std::to_string(players) + "|" + (players < maxP ? "1" : "0") + "|" + std::to_string(maxP) +
           gevrVrOnlyField() + "|" + std::to_string(flat);
}

/* reload|handOnly|buttonPlayers: the host's "Hand reload only" and how many reload
 * with the button (net_core.c netGetButtonReloadCount), for the Join list's filter and
 * notes. Its own command, as devices: an older lobby client or bridge ignores it. */
static std::string gevrLobbyReloadCommand(int players)
{
    const int button = std::min(netGetButtonReloadCount(), players);
    return std::string("reload|") + (VrMpHandReloadOnly ? "1" : "0") + "|" + std::to_string(button);
}

/* spectators|allow: the host's "Allow spectators" (net_core.c turns a watcher away without
 * it), listed so a player is offered Watch only where the host takes one. Its own command,
 * as reload: an older lobby client ignores it, and an older service the field it sends. */
static std::string gevrLobbySpectatorsCommand(void)
{
    return std::string("spectators|") + (VrMpAllowSpectators ? "1" : "0");
}

/* match|stage|weapons|scenario: the game as it is now (the map and set the host changed in the
 * lobby, the scenario the list's row shows, GE32's "Ops CTF Streets 0/16"). Its own command, as
 * spectators: an older lobby client ignores it, an older service the fields it sends. */
static std::string gevrLobbyMatchCommand(void)
{
    return "match|" + std::to_string(netGetLobbyStage()) + "|" + std::to_string(netGetLobbyWeaponSet()) + "|" +
           std::to_string(netGetLobbyScenario());
}

/* devices|key@build,...: what each person in the game runs (net_core.c
 * netGetSlotDeviceKey, netGetSlotBuild), for the lobby service's live board
 * and its platform and build totals. Its own command: an older lobby client
 * or bridge ignores it, where a longer refresh would be dropped whole. */
static std::string gevrLobbyDevicesCommand(void)
{
    std::string out = "devices|";
    bool first = true;
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
        const char *key = netGetSlotDeviceKey(i);   // "" for a bot, a server seat, an empty slot
        if (!key[0]) continue;
        char build[24];
        netGetSlotBuild(i, build, sizeof(build));
        out += (first ? "" : ",") + std::string(key) + "@" + build;
        first = false;
    }
    return out;
}

/* list|version|inputClass[|1]: a VR player who chose "Hide games with flat
 * players" asks the service to leave them out. A flat player asks with no class
 * (255, as an older client): the VR-only games come too, listed to watch only
 * (gevrOnlineGameGet), as the web page's list had them. */
static bool gevrLocalPlaysVr(void) { return gevrNetLocalInputClass() == 0; }   // NET_INPUT_VR
static bool gevrLocalPlaysFlat(void)
{
    const int c = gevrNetLocalInputClass();
    return c == NET_INPUT_MOUSE || c == NET_INPUT_PAD || c == NET_INPUT_TOUCH;
}
static std::string gevrLobbyListCommand(void)
{
    return "list|" + std::to_string(GEVR_NET_VERSION) + (gevrLocalPlaysFlat() ? "|255" : gevrInputClassField()) +
           (gevrLocalPlaysVr() && VrMpHideFlat ? "|1|" : "|0|") + gevrLobbyTransport();
}

static std::string gevrLobbyQuickPlayCommand(void)
{
    return "quickplay|" + std::to_string(GEVR_NET_VERSION) + gevrInputClassField() +
           (gevrLocalPlaysVr() && VrMpHideFlat ? "|1|" : "|0|") + std::to_string(VrCampaign) + "|" + gevrLobbyTransport();
}

/* The same rules for a LAN game, which the lobby service never sees: a VR player
 * who chose to is not shown one with flat players (flat 0xFF: an older host did not
 * say). A game the host's rules keep this player from playing ("VR players only" to a
 * flat player, "Hand reload only" to one who reloads with the button) is shown to watch
 * only, online and on LAN, where the host takes watchers. A player who chose "Hide games
 * with button reload" is not shown one where someone reloads with the button (button
 * below 0 or 0xFF: an older host did not say, and it shows). Off, everything shows
 * (owner, 2026-11-23: "a filter ... it's gonna show everybody"). */
/* What the host's rules (net_core.c's join checks) let this player do in a listed game, the
 * two apart: play (not "VR players only" to a flat player, not "Hand reload only" to one who
 * reloads with the button: GEVR_WATCH_ONLY_* why not), and watch ("Allow spectators"; a
 * watcher plays no seat, so neither of the others turns one away). spectators -1 or 0xFF:
 * an older host or service did not say, and the host took watchers then by default. */
static int gevrPlayRefused(bool vrOnly, bool handOnly)
{
    if (vrOnly && gevrLocalPlaysFlat()) return GEVR_WATCH_ONLY_VR;
    if (handOnly && netGetLocalReloadMode() == NET_RELOAD_BUTTON) return GEVR_WATCH_ONLY_HAND_RELOAD;
    return 0;
}
static bool gevrWatchAllowed(int spectators) { return spectators != 0; }

/* listed: what the player can play, or else watch; a player who chose "Hide games with
 * button reload" is not shown one where someone reloads with the button */
static bool gevrReloadListed(bool vrOnly, bool handOnly, int button, int spectators)
{
    if (gevrPlayRefused(vrOnly, handOnly) && !gevrWatchAllowed(spectators)) return false;
    if (VrMpHideButton && button > 0 && button != 0xFF) return false;
    return true;
}

static bool gevrLanGameListed(bool vrOnly, int flat, bool handOnly, int button, int spectators)
{
    if (gevrLocalPlaysVr() && VrMpHideFlat && flat > 0 && flat != 0xFF) return false;
    return gevrReloadListed(vrOnly, handOnly, button, spectators);
}

/* the LAN games heard (netDiscovery's beacons) that the rules above show */
static std::vector<const NetDiscoveredServer *> gevrLanListed(void)
{
    std::vector<const NetDiscoveredServer *> out;
    netDiscoveryInit();
    for (int i = 0, n = netDiscoveryGetServerCount(); i < n; i++) {
        const NetDiscoveredServer *srv = netDiscoveryGetServer(i);
        if (srv && gevrLanGameListed(srv->vr_only, srv->flat_players, srv->hand_only, srv->button_players, srv->spectators))
            out.push_back(srv);
    }
    return out;
}

/* ", VR only", ", 2 flat", ", hand reload only", ", 3 button reload" or nothing, after a
 * listed game's players (flat and button 0xFF or below 0: not said). */
static void gevrFlatNote(char *out, size_t cap, bool vrOnly, int flat, bool handOnly = false, int button = -1)
{
    if (!cap) return;
    out[0] = '\0';
    size_t n = 0;
    if (vrOnly) n += snprintf(out + n, cap - n, ", VR only");
    else if (flat > 0 && flat != 0xFF) n += snprintf(out + n, cap - n, ", %d flat", flat);
    if (n >= cap) return;
    if (handOnly) snprintf(out + n, cap - n, ", hand reload only");
    else if (button > 0 && button != 0xFF) snprintf(out + n, cap - n, ", %d button reload", button);
}


static std::string gevrLobbyCreateCommand(const std::string &name, int stage, int set, int max)
{
    return std::string("create|") + (s_hostVisibility ? s_hostVisibility : gevrVisibilityName(VrMpVisibility)) + "|" + name + "|" +
        std::to_string(GEVR_NET_VERSION) + "|" + std::to_string(stage) + "|" +
        std::to_string(set) + "|" + std::to_string(max) + gevrVrOnlyField() + "|" + std::to_string(VrCampaign) +
        "|" + gevrLobbyTransport();
}


static const char *stageNameById(int levelId) { return netStageName(netStageIndexOf((uint8_t)levelId)); }

// A game list's entry (the lobby service, a LAN beacon): a co-op game lists
// 0x80 | where the party is (its menus or a mission's level id), and its
// difficulty in the weapons' place (net_core.c netGetLobbyStage).
static std::string listedGameLabel(int stage, int weapons) {
    // Horde lists its map in the weapons' place (net_core.c netGetLobbyWeaponSet)
    if (stage == NET_LOBBY_HORDE_STAGE)
        return netHordeStageValid((unsigned)weapons) ? std::string("Horde: ") + netHordeStageName((unsigned)weapons) +
               (netStageIsHouse((unsigned)weapons) ? " (Your House)" : "") : "Horde";
    if (stage & NET_LOBBY_COOP_STAGE) {
        const uint8_t where = (uint8_t)(stage & 0x7F);
        if (where == NET_COOP_FRONT_STAGE)
            return "Co-op campaign, in the menus";
        return std::string("Co-op campaign: ") + netCoopStageName(where) + ", " + netDifficultyName(weapons);
    }
    return std::string(stageNameById(stage)) + ", " + netWeaponSetName(weapons);
}

// The same entry in parts, for the folder's row (GE32's "name, mode, map, count"): the mode in a
// few letters, the map, and the set (a co-op game's difficulty) for the info line
static void listedGameParts(int stage, int weapons, int scenario, GevrOnlineGame *out) {
    out->mode[0] = out->map[0] = out->weapons[0] = '\0';
    if (stage == NET_LOBBY_HORDE_STAGE) {
        snprintf(out->mode, sizeof(out->mode), "Horde");
        if (netHordeStageValid((unsigned)weapons))
            snprintf(out->map, sizeof(out->map), "%s%s", netHordeStageName((unsigned)weapons),
                     netStageIsHouse((unsigned)weapons) ? " (House)" : "");
        return;
    }
    if (stage & NET_LOBBY_COOP_STAGE) {
        const uint8_t where = (uint8_t)(stage & 0x7F);
        snprintf(out->mode, sizeof(out->mode), "Co-op");
        snprintf(out->map, sizeof(out->map), "%s", where == NET_COOP_FRONT_STAGE ? "Menus" : netCoopStageName(where));
        if (where != NET_COOP_FRONT_STAGE) snprintf(out->weapons, sizeof(out->weapons), "%s", netDifficultyName(weapons));
        return;
    }
    if (scenario >= 0 && scenario < netScenarioCount()) snprintf(out->mode, sizeof(out->mode), "%s", netScenarioShortName(scenario));
    snprintf(out->map, sizeof(out->map), "%s", stageNameById(stage));
    snprintf(out->weapons, sizeof(out->weapons), "%s", netWeaponSetName(weapons));
}

// The host's match config from the saved choices (net_core.c, shared with the dedicated server).
static NetMatchConfig gevrLauncherConfig() { return netMatchConfigFromSettings(); }


static void gevrSendLoadout() {
    uint8_t items[4];
    for (int i = 0; i < 4; i++)
        items[i] = (uint8_t)(netItemIndexOf(VrMpLoadout[i]) >= 0 ? VrMpLoadout[i] : netItem(0)->item);
    netLobbySetLoadout(items);
}


#ifdef GEVR_FLAT
extern "C" int inputJoinDeviceCount(void);   // input.c: pads and the own controls
/*
 * Online split screen: no count chosen up front. Player 1 joins or hosts;
 * another controller presses START once the match is on and the screen
 * splits for it (input.c inputOnlineTickDropIn), as offline Multiplayer
 * shows only with two devices. Guests chosen up front with no controller
 * stood still (owner, 2026-11-24). Here: the guests' names and characters,
 * kept for when they join, and in a lobby the ones already in.
 */
static const int s_localDesired = 1;

#endif

/* the open slots a join needs: one per player on this screen (online split screen
 * joins one and drops the others in) */
static int gevrLocalNeed(void)
{
#ifdef GEVR_FLAT
    return s_localDesired > 1 ? s_localDesired : 1;
#else
    return 1;
#endif
}


// Online (docs/in-game-launcher.md): the lobby service's events, the connections,
// the host's heartbeat and a client's match starting, run by the game's front end
// (gevrLobbyGameTick, gevrOnlineTick); the game's Multiplayer folder draws it
// (gevr_online.c).
struct GevrOnlineLobby {
    std::string code, name, phase;
    int stage, weapons, players, maxPlayers;
    int flatPlayers = -1;   // -1: the service did not say
    bool vrOnly = false;
    int campaign = 0;       // GEVR_CAMPAIGN_*: a ROM hack's co-op game; 0 from an older host
    bool dedicated = false; // a dedicated server with a key from the project (the lobby service says)
    bool handOnly = false;  // the host's "Hand reload only"
    int buttonPlayers = -1; // how many reload with the button; -1: the service did not say
    int spectators = -1;    // the host's "Allow spectators"; -1: the service did not say
    int scenario = -1;      // a deathmatch's scenario (the host's "match" command); -1 or 255: not said, or PvE
    int ping = -2;          // about the way to its host in ms (the service's estimate); -1: not known, -2: the service says none
};

// Which campaigns' ROMs are installed (the main frame's header checks, about once a
// second): a listed game of another campaign switches to it before joining.
static bool s_campaignInstalled[GEVR_CAMPAIGN_COUNT] = { true };

// GEVR_CAMPAIGN_*, as a listed game names it
static const char *gevrCampaignTitle(int campaign)
{
    static const char *const names[] = { "GoldenEye", "Goldfinger 64", "Tomorrow Never Dies", "Mirror Mode",
                                         "Mario Characters" };
    static_assert(sizeof(names) / sizeof(names[0]) == GEVR_CAMPAIGN_COUNT, "a name for every campaign");
    return campaign >= 0 && campaign < GEVR_CAMPAIGN_COUNT ? names[campaign] : "another campaign";
}

// Import the picked file off the render thread.
static std::mutex s_modPickLock;
static FILE *s_modPicked;              // a pick waiting to be installed
static std::string s_modPickedLabel;
static std::string s_modPickedRemove;  // its temporary copy, deleted once installed
static bool s_modPicking;              // our picker is up: a pick result is ours

extern "C" void gevrLauncherModPicked(FILE *f, const char *removeAfter, const char *label)
{
    std::lock_guard<std::mutex> lock(s_modPickLock);
    if (s_modPicked) fclose(s_modPicked);   // a second pick replaces one not started
    s_modPickedLabel = label ? label : "ROM hack";
    s_modPicked = f;
    s_modPickedRemove = removeAfter ? removeAfter : "";
}

#ifdef ANDROID
// MainActivity.onActivityResult: the picked file's descriptor, read and closed here
extern "C" JNIEXPORT jboolean JNICALL Java_com_gevr_port_MainActivity_nativeModPicked(JNIEnv *env, jclass, jint fd, jstring name)
{
    FILE *f = fdopen(fd, "rb");
    if (!f) {
        close(fd);
        return JNI_FALSE;
    }
    const char *label = env->GetStringUTFChars(name, nullptr);
    gevrLauncherModPicked(f, nullptr, label);
    if (label) env->ReleaseStringUTFChars(name, label);
    return JNI_TRUE;
}
#endif

static struct {
    std::atomic<bool> done{false};
    bool running = false;
    int rc = 0;
    char why[300] = "";
    std::string removeAfter;
} s_modInstall;

// The installed mods again: the Mods page's list and the campaign list's mods.
static void gevrLauncherModsRescan()
{
    using Id = char[GEVR_MOD_ID_MAX + 1];
    int capacity = 128, n;
    std::unique_ptr<Id[]> ids;
    do {
        ids.reset(new Id[capacity]);
        n = gevrModList(ids.get(), capacity);
        if (n < capacity) break;
        capacity *= 2;
    } while (true);

    s_modsView.mods.clear();

    s_modCampaigns.clear();
    for (int i = 0; i < n; i++) {
        gevrModInfo info;
        char why[300];
        LauncherModRow row;
        int base = -1;

        row.id = ids[i];
        if (gevrModLoad(ids[i], &info, why, sizeof(why)) == 0) {
            row.title = info.m.title;
            row.by = info.m.by;
            row.version = info.m.version;
            if (info.m.kind != GEVR_MOD_ROM) continue;
            row.playModes = info.m.playModes;
            {
                LauncherModCampaign c;
                c.id = info.m.id;
                c.title = info.m.title;
                c.by = info.m.by;
                c.version = info.m.version;
                c.base = base = info.m.base;
                c.playModes = info.m.playModes;
                c.coop = info.m.coop != 0;
                s_modCampaigns.push_back(c);
            }
        } else {
            row.title = ids[i];
            row.reason = why;   // listed, so it can be removed
        }
        row.base = base;
        s_modsView.mods.push_back(row);
    }
    // Different downloads can share a filename. Use the same identifying
    // label when selecting a campaign and when removing it.
    for (LauncherModCampaign &c : s_modCampaigns) {
        int matches = 0;
        for (const auto &row : s_modsView.mods)
            if (row.title == c.title) ++matches;
        for (int i = 0; i < GEVR_CAMPAIGN_COUNT; ++i)
            if (c.title == gevrCampaignTitle(i)) ++matches;
        if (matches > 1) c.title += " [" + c.id.substr(c.id.size() > 8 ? c.id.size() - 8 : 0) + "]";
    }
    for (auto &row : s_modsView.mods)
        if (const auto *c = gevrLauncherModCampaign(row.id.c_str())) row.title = c->title;
    const auto byTitle = [](const auto &a, const auto &b) {
        return std::lexicographical_compare(a.title.begin(), a.title.end(), b.title.begin(), b.title.end(),
            [](unsigned char x, unsigned char y) { return std::tolower(x) < std::tolower(y); });
    };
    std::sort(s_modCampaigns.begin(), s_modCampaigns.end(), byTitle);
    std::sort(s_modsView.mods.begin(), s_modsView.mods.end(), byTitle);
}

// Each frame on Options > Mods: the row's asks, a pick that
// came, an install that ended, and which campaign mods can start now.
static void gevrLauncherModsTick()
{
    static bool started = false;
    if (!started) {
        started = true;
        gevrModStartup();   // here, on the launcher's thread, before any install
        gevrLauncherModsRescan();
    }
    // a campaign mod needs its cartridge's ROM (s_campaignInstalled, checked once a second),
    // and runs in the Play modes its manifest names (docs/rom-hack-converter.md, Play modes)
    const unsigned playMode = gevrModSessionPlayMode();
    for (LauncherModCampaign &c : s_modCampaigns) {
        c.reason = c.base >= 0 && c.base < GEVR_CAMPAIGN_COUNT && s_campaignInstalled[c.base]
                       ? std::string() : std::string("needs ") + gevrCampaignTitle(c.base);
        const char *mode = gevrModPlayModeRefusal(c.playModes, playMode);
        c.modeReason = mode ? mode : "";
    }
    for (LauncherModRow &row : s_modsView.mods) {
        const int base = row.base;
        if (!row.playModes) continue;   // a broken install keeps what's wrong with it
        const char *mode = gevrModPlayModeRefusal(row.playModes, playMode);
        row.reason = base >= 0 && !s_campaignInstalled[base] ? std::string("needs ") + gevrCampaignTitle(base)
                   : mode ? std::string(mode) : std::string();
    }
    // the next start's mod (gevrCampaignModChosen) no longer installed: its cartridge's own
    // campaign instead. Choosing another campaign ends a mod's (gevrCampaignChoose).
    if (const char *chosen = gevrCampaignModChosen(); chosen[0] && !gevrLauncherModCampaign(chosen)) {
        s_modsView.message = std::string(chosen) + " is no longer installed, or can't start.";
        s_modsView.bad = true;
        gevrCampaignChoose(gevrCampaignChosen());
    }

    if (s_modsView.wantPick) {
        s_modsView.wantPick = false;
        s_modPicking = gevrOpenPicker(s_modsView.alternatePicker ? "openHackArchivePicker" : "openModPicker");
        s_modsView.alternatePicker = false;
        s_modsView.message = s_modPicking ? "Choose a patch, hacked ROM, ZIP, RAR or 7z." : "Could not open the file picker.";
        s_modsView.bad = !s_modPicking;
    }
    if (s_modPicking && !s_modInstall.running) {
        const std::string r = gevrTakePickResult();   // the Quest's or Klepton's cancel or failure
        if (!r.empty()) {
            s_modPicking = false;
            s_modsView.message = r;
            s_modsView.bad = r.find("ancel") == std::string::npos;
        }
#ifndef ANDROID
        // PC and Apple: the picker has returned already (the game's own list once it is down);
        // nothing handed over is a cancel
        std::lock_guard<std::mutex> lock(s_modPickLock);
        if (s_modPicking && !gevrFileListUp() && !s_modPicked) {
            s_modPicking = false;
            s_modsView.message.clear();
        }
#endif
    }
    if (s_modsView.cancelChoice) {
        gevrHackClear(&s_modsView.archive);
        s_modsView.choosing = s_modsView.cancelChoice = false;
        s_modsView.choice = -1;
        s_modsView.message.clear();
    }
    if (!s_modInstall.running) {
        FILE *f = nullptr;
        std::string label;
        {
            std::lock_guard<std::mutex> lock(s_modPickLock);
            label.swap(s_modPickedLabel);
            f = s_modPicked;
            s_modPicked = nullptr;
            s_modInstall.removeAfter.swap(s_modPickedRemove);
            s_modPickedRemove.clear();
        }
        if (f || s_modsView.choice >= 0) {
            s_modsView.archive.selected = s_modsView.choice;
            s_modsView.choice = -1;
            s_modsView.choosing = false;
            s_modPicking = false;
            s_modInstall.running = true;
            s_modInstall.why[0] = '\0';
            s_modInstall.done = false;
            s_modsView.busy = true;
            s_modsView.message.clear();
            // Resolve the shared file-system path buffer on the UI thread.
            const std::string basePath = gevrCampaignRomFile(GEVR_CAMPAIGN_GE);
            const std::string folder = dataDir();
            std::thread([f, label, basePath, folder]() {
                s_modInstall.rc = gevrRomHackImport(f, label.c_str(), basePath.c_str(), folder.c_str(), &s_modsView.archive, s_modInstall.why, sizeof(s_modInstall.why));
                if (f) fclose(f);
                s_modInstall.done = true;
            }).detach();
        }
    }
    if (s_modInstall.running) {
        if (s_modInstall.done) {
            s_modInstall.running = false;
            s_modsView.busy = false;
            if (!s_modInstall.removeAfter.empty()) remove(s_modInstall.removeAfter.c_str());
            if (s_modInstall.rc == 1) {
                s_modsView.page = 0;
                s_modsView.choosing = true;
                return;
            }
            s_modsView.bad = s_modInstall.rc != 0;
            s_modsView.message = s_modInstall.why;
            if (!s_modsView.bad) {
                if (const auto *active = gevrModActive()) {
                    gevrModInfo disk;
                    char why[256];
                    s_modsView.updatedActive = !gevrModLoad(active->m.id, &disk, why, sizeof(why))
                        && memcmp(disk.content, active->content, sizeof(disk.content)) != 0;
                }
            }
            gevrLauncherModsRescan();
        }
    }
    if (!s_modsView.wantRemove.empty()) {
        const std::string id = s_modsView.wantRemove;
        char why[300];

        s_modsView.wantRemove.clear();
        const gevrModInfo *playing = gevrModActive();
        if (playing && id == playing->m.id) {
            // its files are in use: another campaign, Restart now, then Remove
            s_modsView.message = playing->m.title + std::string(" is playing: choose another campaign and restart first.");
            s_modsView.bad = true;
        } else if (!s_modInstall.running) {
            if (gevrModRemove(id.c_str(), why, sizeof(why)) == 0) {
                s_modsView.message = "Removed " + id + ".";
                s_modsView.bad = false;
                if (id == gevrCampaignModChosen()) gevrCampaignChoose(gevrCampaignChosen());   // its cartridge's own
            } else {
                s_modsView.message = why;
                s_modsView.bad = true;
            }
            gevrLauncherModsRescan();
        }
    }
}

// What to do about a mod made for the other Play mode: switch it here, or play
// the mod on another device (a flat build has no stereo view).
static std::string gevrLauncherModModeHint(const LauncherModCampaign &m)
{
    const unsigned can = m.playModes & gevrModBuildPlayModes();
    if (can & GEVR_MOD_PLAY_VR) return "Set Play mode to Stereo VR, or choose another campaign.";
    if (can & GEVR_MOD_PLAY_FLAT) return "Set Play mode to Flat screen, or choose another campaign.";
    return (m.playModes & GEVR_MOD_PLAY_VR) ? "Play it on a headset, or choose another campaign."
                                            : "Play it on a flat screen, or choose another campaign.";
}

// The line beside CAMPAIGN for a chosen mod campaign: whose it is, what it needs, its terms.
static std::string gevrLauncherModFooter()
{
    const LauncherModCampaign *m = gevrLauncherModCampaign(gevrCampaignModChosen());
    if (!m) return std::string();
    if (!m->reason.empty()) return m->title + " " + m->reason + ": add its ROM with this menu.";
    if (!m->modeReason.empty()) return m->title + ": " + m->modeReason + ". " + gevrLauncherModModeHint(*m);
    return m->title + " by " + m->by + (m->coop ? ": solo or co-op online (every player needs this mod), its own save."
                                                : ": for one player, with its own save.");
}

// Before boot, check the selected pack too. A missing pack cannot join as GoldenEye.
static bool gevrLauncherCampaignOnline()
{
    const gevrModInfo *pack = gevrModPlay();
    if (VrCampaignMod[0] || pack)
        return pack && pack->m.kind == GEVR_MOD_ROM && pack->m.coop && !strcmp(pack->m.id, VrCampaignMod);
    return gevrCampaignCoopOk(VrCampaign) != 0;
}

// A listed game's mode, map and set for the folder's row (another campaign's co-op: its title)
static void lobbyGameParts(const GevrOnlineLobby &game, GevrOnlineGame *out)
{
    if (game.campaign != GEVR_CAMPAIGN_GE) {
        out->weapons[0] = '\0';
        snprintf(out->mode, sizeof(out->mode), "Co-op");
        snprintf(out->map, sizeof(out->map), "%s", gevrCampaignTitle(game.campaign));
    } else
        listedGameParts(game.stage, game.weapons, game.scenario, out);
}
static struct {
    int joinMethod = 0;   // 0 = Public Internet, 1 = Private Code, 2 = LAN Games, 3 = Direct IP
    char directIp[64] = "192.168.1.";
    char privateCode[16] = "";
    std::string hostedCode, onlineMessage, clientJoinId;
    std::vector<std::string> hostJoinIds;
    std::vector<GevrOnlineLobby> onlineLobbies;
    // the list coming in (LIST_BEGIN, LOBBY...): shown whole at LIST_END, so a refresh that
    // spans frames never shows part of it (the Open Games page kept to the list half read)
    std::vector<GevrOnlineLobby> listIncoming;
    std::string listLogged;   // the games last logged (code, stage, set, scenario): a new list logs its rows once
    bool listLoading = false;
    uint32_t lastListMs = 0, lastHeartbeatMs = 0;
    int sentSlot = -1;
    char customServer[128] = "";
    // a server address being looked up off the frame thread (gevrJoinAddress): its IP, "" if not found
    std::future<std::string> resolving;
    std::string resolvingName;
    uint16_t resolvingPort = 0;
    bool resolveWanted = false;   // that lookup's join still wanted (a cancel lets it finish unused)
} s_mp;
/* a request to the lobby service is out (a code's join, Quick Play): its reply is
 * wanted. Cancel and a disconnect clear it, and a reply that comes after (the
 * service's queue answers the request before the stop) is dropped. */
static bool s_onlineLookingUp;
// the join page's (gevr_online.c, ONLINE_JOINING): what a join is on its way to, as its start
// named it (a code, a LAN game, an address, Quick Play's find), and when it began
static std::string s_joinName;
static Uint32 s_joinBeganMs;
/* the code that join asked for: a JOINED that names another code (the lobby client's
 * last field, JOINED|id|user|pass|transport|CODE) answers a cancelled join */
static std::string s_onlineJoinCode;

/* JOINED for a join that is not the one out now: none out (cancelled), or, when the
 * lobby client names the code (the browser's and the PC's do; the Quest's older 5
 * fields do not), another code. Codes are upper case on the wire; typed ones may not be. */
static bool gevrJoinedIsStale(const std::vector<std::string> &f)
{
    if (!s_onlineLookingUp) return true;
    if (f.size() < 6) return false;
    std::string want = s_onlineJoinCode;
    for (char &ch : want) ch = (char)toupper((unsigned char)ch);
    while (!want.empty() && want.back() == ' ') want.pop_back();
    while (!want.empty() && want.front() == ' ') want.erase(0, 1);
    return f[5] != want;
}

/* The engine's hold on a session let go: the requests out, the lobby's codes and joins,
 * an address being looked up. Everything gevrOnlineJoining reads; a disconnect, Cancel
 * and a session stopped (a match left, a host migration given up) all come here. */
static void gevrMpForgetSession()
{
    s_onlineLookingUp = false;
    s_mp.resolveWanted = false;
    s_mp.hostedCode.clear();
    s_mp.hostJoinIds.clear();
    s_mp.clientJoinId.clear();
}

static void gevrMpDisconnect()
{
    gevrJavaCommand("lobbyCommand", "stop");
    netDiscoveryStopBroadcasting();
    netDisconnect();
    netIceStop();
    gevrMpForgetSession();
}

/* A server's address as the player typed it (Direct IP, a custom dedicated
 * server): "host", "host:port", "[IPv6]:port" or a bare IPv6 address. False
 * when it names no host or a bad port. */
static bool gevrParseServerAddress(const std::string &text, std::string *host, uint16_t *port)
{
    std::string s = text;
    s.erase(0, s.find_first_not_of(" \t"));
    s.erase(s.find_last_not_of(" \t") + 1);
    *port = GEVR_DEFAULT_PORT;
    std::string portText;
    if (!s.empty() && s[0] == '[') {
        const size_t close = s.find(']');
        if (close == std::string::npos) return false;
        *host = s.substr(1, close - 1);
        if (close + 1 < s.size()) {
            if (s[close + 1] != ':') return false;
            portText = s.substr(close + 2);
            if (portText.empty()) return false;
        }
    } else if (std::count(s.begin(), s.end(), ':') == 1) {
        const size_t colon = s.find(':');
        *host = s.substr(0, colon);
        portText = s.substr(colon + 1);
        if (portText.empty()) return false;
    } else {
        *host = s;
    }
    if (!portText.empty()) {
        char *end = nullptr;
        const long value = strtol(portText.c_str(), &end, 10);
        if (*end || value < 1 || value > 65535) return false;
        *port = (uint16_t)value;
    }
    // ';' separates the saved custom servers (MpCustomServers)
    return !host->empty() && host->find_first_of(" \t;|#") == std::string::npos;
}

// The Join page's server choice (MpServerFilter)
enum { GEVR_SERVERS_ALL, GEVR_SERVERS_DEDICATED, GEVR_SERVERS_PLAYER, GEVR_SERVERS_CUSTOM };

// The custom servers the player has joined, newest first (MpCustomServers).
static const size_t GEVR_CUSTOM_SERVERS_MAX = 8;
static std::vector<std::string> gevrCustomServers()
{
    std::vector<std::string> out;
    const std::string all = VrMpCustomServers;
    size_t start = 0;
    while (start <= all.size() && out.size() < GEVR_CUSTOM_SERVERS_MAX) {
        const size_t end = std::min(all.find(';', start), all.size());
        if (end > start) out.push_back(all.substr(start, end - start));
        start = end + 1;
    }
    return out;
}

static void gevrSaveCustomServers(const std::vector<std::string> &servers)
{
    std::string all;
    for (size_t i = 0; i < servers.size() && i < GEVR_CUSTOM_SERVERS_MAX; i++) {
        const std::string next = (all.empty() ? "" : ";") + servers[i];
        if (all.size() + next.size() >= sizeof(VrMpCustomServers)) break;
        all += next;
    }
    snprintf(VrMpCustomServers, sizeof(VrMpCustomServers), "%s", all.c_str());
    vrSettingsSave();
}

static void gevrRememberCustomServer(const std::string &address)
{
    std::vector<std::string> servers = gevrCustomServers();
    servers.erase(std::remove(servers.begin(), servers.end(), address), servers.end());
    servers.insert(servers.begin(), address);
    gevrSaveCustomServers(servers);
}

/* A join with no lobby service (an address, a LAN game): the internet lobby and
 * its ICE put down, play or watch, networking up. False when it cannot start. */
static bool gevrMpDirectPrepare(bool spectate)
{
    gevrJavaCommand("requestVoicePermission", "");
    gevrJavaCommand("lobbyCommand", "stop");
    netIceStop();
    s_mp.clientJoinId.clear();
    g_joinedViaInternet = false;
    netSetJoinAsSpectator(spectate);
    if (netInit()) return true;
    s_mp.onlineMessage = "Could not start networking";
    return false;
}

/* A LAN game heard (its beacon), to play or to watch */
static void gevrMpJoinLan(const NetDiscoveredServer *srv, bool spectate)
{
    if (!gevrMpDirectPrepare(spectate)) return;
    vr_log("online: %s LAN game '%s' at %s:%u", spectate ? "watch" : "join", srv->server_name, srv->host_ip, srv->port);
    s_joinName = srv->server_name;
    s_mp.onlineMessage = "Connecting to the host...";
    netConnect(srv->host_ip, srv->port);
}

/* Joins a server by its address (Direct IP, or a custom server, which is
 * remembered). The name is looked up off the frame thread;
 * gevrOnlineTick connects when it has the IP. Returns false when the
 * address does not parse. */
static bool gevrJoinAddress(const std::string &text, bool remember = false, bool spectate = false)
{
    std::string host, address = text;
    uint16_t port = 0;
    address.erase(0, address.find_first_not_of(" \t"));
    address.erase(address.find_last_not_of(" \t") + 1);
    if (!gevrParseServerAddress(address, &host, &port)) {
        s_mp.onlineMessage = "Enter the server as a name or IP address, with :port if it is not " +
                             std::to_string(GEVR_DEFAULT_PORT) + ".";
        return false;
    }
    if (s_mp.resolving.valid()) {   // one lookup at a time
        if (!s_mp.resolveWanted) s_mp.onlineMessage = "Still finishing the last lookup. Try again in a moment.";
        return true;
    }
    if (remember) gevrRememberCustomServer(address);
    if (!gevrMpDirectPrepare(spectate)) return true;
    s_mp.resolvingName = host;
    s_mp.resolvingPort = port;
    s_joinName = address;
    s_mp.resolveWanted = true;
    s_mp.onlineMessage = "Looking up " + host + "...";
    s_mp.resolving = std::async(std::launch::async, [host]() {
        char ip[64] = "";
        return netResolveHost(host.c_str(), ip, sizeof(ip)) ? std::string(ip) : std::string();
    });
    return true;
}

static void gevrJoinAddressTick()
{
    if (!s_mp.resolving.valid() || s_mp.resolving.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
        return;
    const std::string ip = s_mp.resolving.get();
    if (!s_mp.resolveWanted) {
        vr_log("online: the lookup of %s finished after a cancel: not joined", s_mp.resolvingName.c_str());
        return;
    }
    s_mp.resolveWanted = false;
    if (ip.empty()) {
        s_mp.onlineMessage = "Could not find " + s_mp.resolvingName + ". Check the name and your connection.";
    } else if (netIsActive()) {
        s_mp.onlineMessage.clear();   // hosting or joined another game meanwhile
    } else {
        s_mp.onlineMessage.clear();
        netConnect(ip.c_str(), s_mp.resolvingPort);
    }
}

static void gevrMpStartHosting()
{
    auto &hostedCode = s_mp.hostedCode;
    auto &hostJoinIds = s_mp.hostJoinIds;
    auto &onlineMessage = s_mp.onlineMessage;
    // the game's name in the LAN and internet lists: the host's
    const std::string gameName = gevrLobbyName();
    if (netHostStart(0)) {   // 27007, or a free port when another program holds it
        netSetGameName(gameName.c_str()); // the clients keep it: the LAN beacon of a migrated host
        g_joinedViaInternet = false;
        gevrJavaCommand("requestVoicePermission", "");
        netIceStartHost();
        netDiscoveryInit();
        netDiscoveryStartBroadcasting(gameName.c_str());
        netLobbySetCharacter((uint8_t)VrMpChr);
        gevrSendLoadout();
        {
            const NetMatchConfig c = gevrLauncherConfig();
            char text[256];
            netLobbySetConfig(&c);
            netMatchConfigText(netGetMatchConfig(), text, sizeof(text));
            vr_log("online: hosting %s", text);   /* the Host Options page's match, as the lobby took it */
        }
        hostedCode.clear();
        hostJoinIds.clear();
        onlineMessage = "Registering online lobby...";
        const std::string command =
            gevrLobbyCreateCommand(gameName, netGetLobbyStage(), netGetLobbyWeaponSet(), netGetMaxPlayers());
        gevrJavaCommand("lobbyCommand", command.c_str());
    } else
        onlineMessage = std::string("Could not host: ") + netHostError();
}

/*
 * A match the engine hosted or joined, into its stage. Before the boot (the
 * launcher): the game's globals from its config, as every headset sets them
 * before a load, and the stage the boot loads (co-op's menus are the title the
 * boot loads anyway: named twice, the Rare logo and folder music played twice
 * over, #94). In the game (gevrOnlineFrontTick), at the title: as a round
 * reset loads one (boss.c bossNetLoadRound), the settings applied with the
 * stage's load, so the title's frame never runs on the match's globals; the
 * pre-match lobby and co-op's menus are the title stage, loaded for the
 * session: one loading screen, as the launcher's boot was.
 */
static bool s_engineInGame;   // the game's front end ticks the engine, not the launcher
extern "C" void bossNetLoadRound(void);
static void gevrMpLoadMatch()
{
    if (s_engineInGame) {
        bossNetLoadRound();
        return;
    }
    netApplyMatchConfig();
    if (netGetMatchConfig()->mode != NET_MODE_COOP)
        bossSetLoadedStage(g_StageNum);
}

/*
 * Into the match a host has started (Host, a friend's invite): a deathmatch's
 * warmup, a Horde run's setup break, co-op's mission select. The lobby service
 * lists one player as warming up (it refuses "in progress" alone); its
 * registration completes in the game (gevrLobbyGameTick sends the phase again
 * once it is CREATED).
 */
/*
 * The phase the lobby service lists a hosted game in (goldeneyevr.com
 * services/lobbies): the pre-match lobby is its own ("In lobby"), a round in
 * progress needs two players there (it refuses one), the rest is warmup.
 */
static const char *gevrLobbyPhaseName(int players)
{
    if (netInMatchLobby()) return "lobby";
    return netGetPhase() == NET_PHASE_IN_PROGRESS && players > 1 ? "in_progress" : "warmup";
}

/* What this host's heartbeats advertise on resume: "webrtc" in a browser tab (app.js always
 * sends "webrtc"), "both" on native builds with WebRTC, "juice" on native builds without it. */
static const char *gevrLobbyResumeTransport(void)
{
#ifdef GEVR_WEB
    return "webrtc";
#else
    const char *t = gevrLobbyTransport();
    return t[0] ? t : "juice";
#endif
}

/* Host migration resumes the lobby with 1 live player until the others reconnect;
 * pass 1 to gevrLobbyPhaseName because the lobby service refuses in_progress with < 2.
 * Appends this host's transport so a native host taking over a browser ("webrtc") lobby
 * switches the lobby's transport back to "both" (or "juice") on its heartbeats. */
static std::string gevrLobbyResumeCommand(void)
{
    return std::string("resume|") + netGetLobbyCode() + "|" + netGetLobbyToken() + "|" +
        std::to_string(netGetMaxPlayers()) + "|" + gevrLobbyPhaseName(1) + "|1|" + gevrLobbyName() +
        "|" + gevrLobbyResumeTransport();
}

static void gevrMpLaunch(bool &startMatch)
{
    const int players = netGetHumanPlayerCount();   // the lobby service counts the people
    if (!netIsHost() || !netLobbyHostLaunchMatch()) return;
    gevrJavaCommand("lobbyCommand", (std::string("phase|") + (netInMatchLobby() ? "lobby" : players > 1 ? "in_progress" : "warmup") +
                                     "|" + std::to_string(players)).c_str());
    gevrMpLoadMatch();
    startMatch = true;
}

/*
 * PORT test hook (tools/gevr_coop_playtest.py): gevr_net.txt in the game's folder
 * (a headset's or phone's: its files folder, as gevr_warp.txt),
 * as gevr_level.txt and gevr_cheat.txt. "host [coop|deathmatch|horde]" (co-op if no
 * mode) is the Host button: hosting and into the match, the mission select for
 * co-op. "join <address>[:port]" joins it as Direct IP does (gevrJoinAddress, then
 * gevrJoinAddressTick's netConnect); "spectate <address>[:port]" the same as a
 * permanent spectator (Direct IP's Spectate). "join <CODE>" and "spectate <CODE>"
 * (no dot or colon: a lobby's code) go through the internet lobby, as the Join
 * page's buttons. Read once a ROM is chosen, then deleted. In a match the game's
 * tick reads it instead (gevrNetHookGameProbe).
 */
#ifdef GEVR_PC
static const char *const s_netHookPath = "gevr_net.txt";
#else
static const char *const s_netHookPath = "/sdcard/Android/data/com.gevr.port/files/gevr_net.txt";
#endif
static void gevrMpJoinCode(const std::string &code, bool spectate, const std::string &message);
static void gevrNetHookProbe(bool &startMatch, bool romReady)
{
    static unsigned tick;
    const char *path = s_netHookPath;
    if ((++tick % 15) != 0 || !romReady) return;
    FILE *f = gevrControlOpen(path, "r");
    if (!f) return;
    char word[16] = "", arg[128] = "";
    const int n = fscanf(f, "%15s %127s", word, arg);
    fclose(f);
    unlink(path);
    if (n < 1) {
        vr_log("nethook: empty");
    } else if (netIsActive()) {
        vr_log("nethook: '%s' ignored: already %s", word, netIsHost() ? "hosting" : "joined");
    } else if (strcmp(word, "host") == 0) {
        VrMpMode = strcmp(arg, "deathmatch") == 0 ? NET_MODE_DEATHMATCH
                 : strcmp(arg, "horde") == 0      ? NET_MODE_HORDE
                                                  : NET_MODE_COOP;
        vr_log("nethook: host (mode %d)", VrMpMode);
        s_hostVisibility = nullptr;
        gevrMpStartHosting();
        gevrMpLaunch(startMatch);
        if (!netIsHost()) vr_log("nethook: host failed: %s", s_mp.onlineMessage.c_str());
    } else if ((strcmp(word, "join") == 0 || strcmp(word, "spectate") == 0) && n == 2 && !strchr(arg, '.') && !strchr(arg, ':')) {
        /* a lobby's code: through the internet lobby, as the Join page's Join and Spectate
         * (a headset on another network than the host, 2026-12-01) */
        const bool spectate = strcmp(word, "spectate") == 0;
        std::string code(arg);
        for (char &c : code) c = (char)toupper((unsigned char)c);
        vr_log("nethook: %s lobby %s", word, code.c_str());
        gevrMpJoinCode(code, spectate, "Looking up the game...");
    } else if ((strcmp(word, "join") == 0 || strcmp(word, "spectate") == 0) && n == 2) {
        const bool spectate = strcmp(word, "spectate") == 0;
        vr_log("nethook: %s %s", word, arg);
        if (!gevrJoinAddress(arg, false, spectate)) vr_log("nethook: %s failed: %s", word, s_mp.onlineMessage.c_str());
    } else {
        vr_log("nethook: unknown '%s'", word);
    }
}

/*
 * The test hook's words in a match (gevrLobbyGameTick), the Player tab's rows
 * (tools/gevr_spectate_playtest.py --host-watches plays #396 with them):
 * "watch" the local player's WATCH NEXT ROUND, "play" its READY (a watcher's
 * PLAY NEXT ROUND), "start" the host's START, "team N" its side, "wave" Horde's START WAVE, "faces N" the host's
 * Faces rule, "dropout N" the player here in slot N leaves (the guest's DROP OUT), "lobby" the pause window's Return
 * to lobby. Any other word stays for the launcher's probe.
 */
extern "C" void gevrHordeHouseToggle(void);   // mpmenu.c: the Horde lobby's YOUR HOUSE row
/* the pause window's Player tab row of this label (or Horde's, starting label2: its switches are
 * made at once, mpmenu.c gevrRowName, PLAY NOW or PLAY AT WAVE END), stepped once unless it already reads `on` (a player has only the
 * rows the window shows: a hook that set the slot itself passed where no one could, owner
 * 2026-12-08). 0: the tab has no such row. */
static int gevrNetHookPlayerRow(const char *label, const char *label2, const char *on, const char *on2)
{
    GevrPauseField f;
    for (int i = 0; gevrPauseReadField(GEVR_PAUSE_PLAYER, i, &f); i++) {
        if (strcmp(f.label, label) != 0 && strncmp(f.label, label2, strlen(label2)) != 0) continue;
        if (strcmp(f.value, on) != 0 && (!on2 || strcmp(f.value, on2) != 0)) gevrPauseStep(f.id, 1);
        return 1;
    }
    return 0;
}
static void gevrNetHookGameProbe(void)
{
    static unsigned tick;   // a quarter second, as the launcher's probe: no file check every frame
    if (!netIsActive() || (++tick % 15) != 0) return;
    FILE *f = gevrControlOpen(s_netHookPath, "r");
    if (!f) return;
    char word[16] = "";
    int side = -1;
    const int n = fscanf(f, "%15s %d", word, &side);
    fclose(f);
    if (n >= 1 && strcmp(word, "team") == 0) {
        /* "team N": the local player's side on Teams, 0 red, 1 blue (test_ctf_sync.py) */
        vr_log("nethook: team %d", side);
        if (side == 0 || side == 1) netLobbySetTeamSlot(netGetLocalSlot(), (uint8_t)side);
    } else if (n >= 1 && strcmp(word, "watch") == 0) {
        /* the Player tab's WATCH NEXT ROUND, as a player has it */
        const int row = gevrNetHookPlayerRow("WATCH NEXT ROUND", "WATCH NOW", "ON", NULL);
        vr_log("nethook: watch next round (%s)", row ? "the Player tab's row" : "no Player tab row: set directly");
        if (!row) netLobbySetWatchSlot(netGetLocalSlot(), 1);
    } else if (n >= 1 && strcmp(word, "play") == 0) {
        /* the Player tab's NEXT ROUND READY (a watcher's PLAY NEXT ROUND) */
        const int row = gevrNetHookPlayerRow("NEXT ROUND READY", "PLAY ", "READY", "PLAY: YES");
        vr_log("nethook: ready (play next round) (%s)", row ? "the Player tab's row" : "no Player tab row: set directly");
        if (!row) netLobbySetReady(1);
    } else if (n >= 1 && strcmp(word, "start") == 0) {
        vr_log("nethook: start%s", netIsHost() ? "" : " ignored: not the host");
        if (netIsHost()) netHostStartRoundNow();
    } else if (n >= 1 && strcmp(word, "lobby") == 0) {
        /* the pause window's Return to lobby (test_lobby_pages_play.py) */
        const bool can = gevrPauseActionAvailable("RETURN TO LOBBY") != 0;
        vr_log("nethook: return to the lobby%s", can ? "" : " ignored: no such row now");
        if (can) gevrPauseAction("RETURN TO LOBBY");
    } else if (n >= 1 && strcmp(word, "wave") == 0) {
        /* Horde's START WAVE (test_house_horde.py) */
        vr_log("nethook: start wave%s (can start %d, restart pending %d)", netIsHost() ? "" : " ignored: not the host",
               netHordeHostCanStart(), netHordeRestartPending());
        if (netIsHost()) netHordeHostStart();
    } else if (n >= 1 && strcmp(word, "faces") == 0) {
        /* "faces N": the host's Faces rule, live (test_host_faces_sync.py) */
        if (netIsHost() && (side == 0 || side == 1)) gevrNetConfigSet(CFG_FACES, side);
        vr_log("nethook: faces %d%s", side, netIsHost() ? "" : " ignored: not the host");
    } else if (n >= 1 && strcmp(word, "drop") == 0) {
        /* "drop N": the host's Drop Weapon rule, live (#409) */
        if (netIsHost() && (side == 0 || side == 1)) gevrNetConfigSet(CFG_DROP_WEAPON, side);
        vr_log("nethook: drop weapon %d%s", side, netIsHost() ? "" : " ignored: not the host");
    } else if (n >= 1 && strcmp(word, "dropout") == 0) {
        /* "dropout N": a second player at this machine leaves, as mpmenu.c rowDropOutStep's (test_couch_second_player_play.py) */
        vr_log("nethook: drop out %d: %d", side, netRequestRemoveLocalGuest(side) ? 1 : 0);
    } else if (n >= 1 && strcmp(word, "house") == 0) {
        /* the Horde lobby's YOUR HOUSE row (test_house_warning.py) */
        gevrHordeHouseToggle();
        vr_log("nethook: your house %s", gevrNetConfigGet(CFG_HORDE_HOUSE) ? "on" : "off");
    } else {
        return;
    }
    unlink(s_netHookPath);
}

static bool s_onlineStart;      // the engine's startMatch, in the game
static int s_onlineShow;        // a GevrOnlineShow the front end has yet to take

static void gevrMpHost(bool &startMatch)
{
    s_hostVisibility = nullptr;
    gevrMpStartHosting();
    gevrMpLaunch(startMatch);
}

static void gevrMpJoinCode(const std::string &code, bool spectate, const std::string &message)
{
    gevrJavaCommand("requestVoicePermission", "");
    netDisconnect();
    netIceStop();
    s_mp.clientJoinId.clear();
    netSetJoinAsSpectator(spectate);
    s_mp.onlineMessage = message;
    s_onlineLookingUp = true;
    s_onlineJoinCode = code;
    s_joinName = code;
    // a watcher never plays: no class (255), so the service lets a flat one watch a VR-only
    // game (it refuses a flat player's join to one; the host's own check is for players)
    gevrJavaCommand("lobbyCommand", ("join|" + code + "|" + std::to_string(GEVR_NET_VERSION) +
                                     (spectate ? std::string("|255") : gevrInputClassField())).c_str());
}

static void gevrMpQuickPlay()
{
    gevrJavaCommand("requestVoicePermission", "");
    netDisconnect();
    netIceStop();
    s_mp.clientJoinId.clear();
    s_mp.listLoading = true;
    s_mp.onlineMessage = "Quick Play: finding an open match...";
    s_onlineLookingUp = true;
    s_joinName.clear();
    gevrJavaCommand("lobbyCommand", gevrLobbyQuickPlayCommand().c_str());
}

/*
 * The online engine: the lobby service's events, a join by code, address,
 * invite or link, Quick Play, and the ICE offers and answers until a match is
 * joined. The game's front end ticks it before a session (gevrLobbyGameTick). Returns the page
 * a join or a Quick Play host brings up; startMatch: the match is ready.
 */
enum GevrOnlineShow { GEVR_ONLINE_SHOW_NONE, GEVR_ONLINE_SHOW_JOIN, GEVR_ONLINE_SHOW_HOST };

static GevrOnlineShow gevrOnlineTick(bool &startMatch, bool romReady) {
    auto &hostedCode = s_mp.hostedCode;
    auto &onlineMessage = s_mp.onlineMessage;
    auto &clientJoinId = s_mp.clientJoinId;
    auto &hostJoinIds = s_mp.hostJoinIds;
    auto &onlineLobbies = s_mp.onlineLobbies;
    auto &listLoading = s_mp.listLoading;
    auto &lastHeartbeatMs = s_mp.lastHeartbeatMs;
    GevrOnlineShow show = GEVR_ONLINE_SHOW_NONE;
    const char *joinEnded = nullptr;   // why the internet join under way cannot go on
    if (!gevrLauncherCampaignOnline() && !netIsActive()) {
        // the tab says why in a hack campaign without co-op
        return show;
    }
    // A hack campaign plays co-op only: deathmatch, Horde and bots use GoldenEye's
    // multiplayer maps and tables, which a hack's levels do not fit.
    if ((VrCampaign != GEVR_CAMPAIGN_GE || VrCampaignMod[0]) && VrMpMode != NET_MODE_COOP && !netIsActive()) VrMpMode = NET_MODE_COOP;
    vrEnsurePlayerName(); // here, not at launcher start: the settings load on the first frame
    // the last character chosen in a match: the one a join asks for (the game's Select Character saves it)
    netSetPreferredCharacter((uint8_t)VrMpChr);
    gevrNetHookProbe(startMatch, romReady);
    gevrJoinAddressTick();
    for (int i = 0; i < 32; ++i) {
        const std::string raw = gevrJavaString("lobbyEvent");
        if (raw.empty())
            break;
        const auto f = gevrSplitLobbyEvent(raw);
        if (f[0] == "CREATED" && f.size() >= 2 && netIsHost()) {
            hostedCode = f[1];
            onlineMessage = "Lobby online";
            // the clients keep the lobby and its token: whoever is elected host
            // if this one leaves resumes the same lobby (net_core.c netHostLost)
            netSetLobbyHandoff(f[1].c_str(), f.size() >= 3 ? f[2].c_str() : "");
        } else if (f[0] == "LOBBY_LOST" && f.size() >= 3 && netIsHost()) {
            vr_log("launcher: lobby %s lost (%s); registering again", f[1].c_str(), f[2].c_str());
            hostedCode.clear();
            hostJoinIds.clear();
            onlineMessage = "Registering online lobby...";
            lastHeartbeatMs = 0;
            gevrJavaCommand("lobbyCommand", gevrLobbyCreateCommand(gevrLobbyName(), netGetLobbyStage(),
                                                                   netGetLobbyWeaponSet(), netGetMaxPlayers())
                                                .c_str());
        } else if (f[0] == "LIST_BEGIN") {
            s_mp.listIncoming.clear();
            listLoading = true;
        } else if (f[0] == "LIST_END") {
            onlineLobbies.swap(s_mp.listIncoming);
            s_mp.listIncoming.clear();
            listLoading = false;
            // each game's mode and map as its row shows them, once per changed list (the
            // folder's tests read them; a refresh of the same games logs nothing)
            std::string seen;
            for (const GevrOnlineLobby &game : onlineLobbies)
                seen += game.code + ":" + std::to_string(game.stage) + "/" + std::to_string(game.weapons) + "/" +
                        std::to_string(game.scenario) + "/" + std::to_string(game.campaign) + ",";
            if (seen != s_mp.listLogged) {
                s_mp.listLogged = seen;
                for (size_t i = 0; i < onlineLobbies.size() && i < 16; i++) {
                    GevrOnlineGame parts;
                    memset(&parts, 0, sizeof(parts));
                    lobbyGameParts(onlineLobbies[i], &parts);
                    vr_log("online: listed %s: mode \"%s\" map \"%s\" set \"%s\"", onlineLobbies[i].code.c_str(), parts.mode,
                           parts.map, parts.weapons);
                }
            }
        } else if (f[0] == "LOBBY" && f.size() >= 8) {
            // LOBBY|code|name|stage|weapons|players|max|phase[|flatPlayers|vrOnly[|campaign[|dedicated[|handOnly|buttonPlayers[|spectators[|scenario[|ping]]]]]]]
            GevrOnlineLobby game{f[1], f[2], f[7], atoi(f[3].c_str()), atoi(f[4].c_str()), atoi(f[5].c_str()), atoi(f[6].c_str())};
            if (f.size() >= 17) game.ping = atoi(f[16].c_str());
            if (f.size() >= 16) game.scenario = atoi(f[15].c_str());
            if (f.size() >= 15) game.spectators = f[14] == "1" ? 1 : f[14] == "0" ? 0 : -1;
            if (f.size() >= 14) {
                game.handOnly = f[12] == "1";
                game.buttonPlayers = atoi(f[13].c_str());
            }
            if (f.size() >= 12) game.dedicated = f[11] == "1";
            if (f.size() >= 11) game.campaign = atoi(f[10].c_str());
            if (f.size() >= 10) {
                game.flatPlayers = atoi(f[8].c_str());
                game.vrOnly = f[9] == "1";
            }
            s_mp.listIncoming.push_back(game);
        } else if (f[0] == "JOINED" && f.size() >= 4 && gevrJoinedIsStale(f)) {
            // the cancel's stop, queued behind the join, takes its entry away; a stop here
            // could end a game hosted since. A join since (another code) waits for its own.
            vr_log("online: the lobby's late JOINED dropped: the join was cancelled");
        } else if (f[0] == "JOINED" && f.size() >= 4) {
            s_onlineLookingUp = false;
            clientJoinId = f[1];
            g_joinedViaInternet = true;
            if (!gevrIceStartClientFor(f))
                joinEnded = "Could not start internet connection";
            else
                onlineMessage = "Finding a connection to host...";
        } else if (f[0] == "HOST_PEER" && f.size() >= 5 && netIsHost()) {
            if (netIcePeerCount() < netIceMaxPeers() &&
                netIceAddHostPeer(f[1].c_str(), gevrDecodeUrl64(f[2]).c_str(), f[3].c_str(), f[4].c_str()))
                hostJoinIds.push_back(f[1]);
        } else if (f[0] == "ANSWER" && f.size() >= 3) {
            if (!netIceApplyAnswer(f[1].c_str(), gevrDecodeUrl64(f[2]).c_str()) && f[1] == clientJoinId)
                joinEnded = "Internet connection failed";
        } else if ((f[0] == "QUICKPLAY_JOIN" || f[0] == "QUICKPLAY_HOST") && !s_onlineLookingUp) {
            listLoading = false;
            vr_log("online: the lobby's late %s dropped: Quick Play was cancelled", f[0].c_str());
        } else if (f[0] == "QUICKPLAY_JOIN" && f.size() >= 2) {
            s_onlineLookingUp = false;
            listLoading = false;
            if (!netIsActive() && romReady) {
                s_onlineLookingUp = true;   // the room's join, out now
                s_onlineJoinCode = f[1];
                s_joinName = f.size() >= 3 && !f[2].empty() ? f[2] : f[1];
                gevrJavaCommand("requestVoicePermission", "");
                netDisconnect();
                netIceStop();
                clientJoinId.clear();
                onlineMessage = f.size() >= 3 && !f[2].empty()
                    ? "Quick Play: joining " + f[2] + "..."
                    : "Quick Play: joining room " + f[1] + "...";
                gevrJavaCommand(
                    "lobbyCommand",
                    ("join|" + f[1] + "|" + std::to_string(GEVR_NET_VERSION) + gevrInputClassField()).c_str());
                show = GEVR_ONLINE_SHOW_JOIN;
            }
        } else if (f[0] == "QUICKPLAY_HOST") {
            s_onlineLookingUp = false;
            listLoading = false;
            if (!netIsActive() && romReady) {
                VrMpVisibility = 0; // Public so the next Quick Play player joins right in
                VrMpMode = (VrCampaign == GEVR_CAMPAIGN_GE && !VrCampaignMod[0]) ? NET_MODE_DEATHMATCH : NET_MODE_COOP;
                if (VrMpMode == NET_MODE_DEATHMATCH && VrMpBotMode == NET_BOT_OFF) {
                    VrMpBotMode = NET_BOT_FILL; // Warmup bots while waiting for other humans
                }
                vrSettingsSave();
                s_hostVisibility = "public";
                onlineMessage = "Quick Play: no open rooms found, hosting a public room with bots...";
                gevrMpStartHosting();
                show = GEVR_ONLINE_SHOW_HOST;
                gevrMpLaunch(startMatch);
            }
        } else if (f[0] == "ERROR" && f.size() >= 2) {
            s_onlineLookingUp = false;
            listLoading = false;
            onlineMessage = f[1];
        }
    }
#ifdef GEVR_WEB
    // Auto-join ?join=CODE once the browser ROM is ready in /data
    if (romReady && !netIsActive() && clientJoinId.empty()) {
        const char *urlCode = gevrWebGetJoinCode();
        if (urlCode && urlCode[0]) {
            std::string code(urlCode);
            gevrWebClearJoinCode();
            vr_log("online: join %s (the page's link)", code.c_str());
            gevrMpJoinCode(code, false, "Joining room " + code + " from invite link...");
            show = GEVR_ONLINE_SHOW_JOIN;
        }
        // ?watch=CODE, or the page's Spectate: the same join as a permanent
        // spectator, as the Join page's Spectate button does
        const char *urlWatch = gevrWebGetWatchCode();
        if (clientJoinId.empty() && urlWatch && urlWatch[0]) {
            std::string code(urlWatch);
            gevrWebClearWatchCode();
            vr_log("online: watch %s (the page's link)", code.c_str());
            gevrMpJoinCode(code, true, "Spectating room " + code + "...");
            show = GEVR_ONLINE_SHOW_JOIN;
        }
    }
#endif
    // From the Friends page: a friend's lobby or an invite's, joined by its code
    // as the Private tab does; or a private lobby to invite friends into. Either
    // brings up its Multiplayer page.
    if (gevrFriendsJoinPending()) {
        const std::string code = gevrFriendsTakeJoin();
        if (netIsActive()) {
            onlineMessage = netIsHost() ? "Stop hosting before joining a friend's game." : "Disconnect before joining a friend's game.";
        } else if (!romReady) {
            onlineMessage = "Choose a GoldenEye ROM before joining a friend's game.";
        } else {
            gevrMpJoinCode(code, false, "Joining your friend's game...");
            show = GEVR_ONLINE_SHOW_JOIN;
        }
    }
    if (gevrFriendsTakeHostRequest() && !netIsActive() && clientJoinId.empty()) {
        // a lobby hosted to invite friends into is private unless friends-only was chosen;
        // into the match, as Host does (the invites go from the pause menu's Friends)
        s_hostVisibility = VrMpVisibility == 0 ? "private" : nullptr;
        gevrMpStartHosting();
        show = GEVR_ONLINE_SHOW_HOST;
        if (romReady) gevrMpLaunch(startMatch);
    }
    char iceSdp[JUICE_MAX_SDP_STRING_LEN];
    if (!clientJoinId.empty() && netIceTakeDescription(clientJoinId.c_str(), iceSdp, sizeof(iceSdp)))
        gevrJavaCommand("lobbyCommand", ("offer|" + gevrEncodeUrl64(iceSdp)).c_str());
    if (!clientJoinId.empty() && !joinEnded) joinEnded = netIceStatus(clientJoinId.c_str());
    for (const std::string &id : hostJoinIds) {
        if (netIceTakeDescription(id.c_str(), iceSdp, sizeof(iceSdp)))
            gevrJavaCommand("lobbyCommand", ("answer|" + id + "|" + gevrEncodeUrl64(iceSdp)).c_str());
        const char *status = netIceStatus(id.c_str());
        if (status && strcmp(status, "Internet connection ended") != 0 && netIsHost())
            onlineMessage = status;
    }
    netIcePoll();

    auto disconnect = [] { gevrMpDisconnect(); };
    if (const char *refusal = netTakeJoinRefusal()) {
        onlineMessage = refusal;   // a different ROM from the host's (net_core.c NET_CONTENT_*)
        disconnect();
    } else if (joinEnded && !clientJoinId.empty() && netGetState() != NET_STATE_INGAME) {
        // no way to the host, or it has gone: the join is over, and the folder is back on the page
        // it began on with why (it stayed on Joining, its time running, until B)
        vr_log("online: the join ended: %s", joinEnded);
        onlineMessage = joinEnded;
        disconnect();
    }
    if (netIsActive() && !netIsHost() && netGetState() == NET_STATE_INGAME) {
        if (!romReady) {
            onlineMessage = "Cannot join match: no valid GoldenEye ROM loaded.";
            disconnect();
        } else {
            gevrMpLoadMatch();
            startMatch = true;
        }
    }
    int &sentSlot = s_mp.sentSlot;
    if (!netIsActive())
        sentSlot = -1;
    if (netIsActive() && !netIsHost() && netGetLocalSlot() >= 0) {
        if (sentSlot != netGetLocalSlot()) {
            sentSlot = netGetLocalSlot();
            gevrSendLoadout();
        }
    }
    return show;
}


/*
 * The engine for the game's Online folder (port/include/gevr_online.h,
 * src/game/gevr_online.c): the state and the commands of the launcher's
 * pages above. At the title, before a session, the game ticks the engine
 * (gevrOnlineFrontTick, from gevrLobbyGameTick); a match it joins or hosts
 * then loads there, as the launcher's START would have booted it.
 */
/* the listed games: the reload rules and the server filter (Custom server lists them all) */
static std::vector<const GevrOnlineLobby *> gevrOnlineListed()
{
    std::vector<const GevrOnlineLobby *> out;
    for (const GevrOnlineLobby &game : s_mp.onlineLobbies) {
        if (!gevrReloadListed(game.vrOnly, game.handOnly, game.buttonPlayers, game.spectators)) continue;
        if (VrMpServerFilter == GEVR_SERVERS_DEDICATED && !game.dedicated) continue;
        if (VrMpServerFilter == GEVR_SERVERS_PLAYER && game.dedicated) continue;
        out.push_back(&game);
    }
    return out;
}

// The games table's Status: what stops this player, else how far the game is
static void gameStatus(GevrOnlineGame *out, const char *phase) {
    const char *says = out->otherCampaign >= 0 && !out->canSwitch ? "No ROM" : out->canJoin ? phase : out->canWatch ? "Watch" : "Full";
    snprintf(out->status, sizeof(out->status), "%s", says);
}

extern "C" const char *gevrOnlineMessage(void) { return s_mp.onlineMessage.c_str(); }
extern "C" int gevrOnlineGameCount(void) { return (int)gevrOnlineListed().size(); }

extern "C" int gevrOnlineGameGet(int i, GevrOnlineGame *out)
{
    const std::vector<const GevrOnlineLobby *> listed = gevrOnlineListed();
    if (!out || i < 0 || i >= (int)listed.size()) return 0;
    const GevrOnlineLobby &game = *listed[i];
    char flat[72];
    memset(out, 0, sizeof(*out));
    snprintf(out->code, sizeof(out->code), "%s", game.code.c_str());
    snprintf(out->name, sizeof(out->name), "%s", game.name.c_str());
    const std::string where = game.campaign != GEVR_CAMPAIGN_GE ? std::string("Co-op in ") + gevrCampaignTitle(game.campaign)
                                                                : listedGameLabel(game.stage, game.weapons);
    snprintf(out->where, sizeof(out->where), "%s", where.c_str());
    lobbyGameParts(game, out);
    gevrFlatNote(flat, sizeof(flat), game.vrOnly, game.flatPlayers, game.handOnly, game.buttonPlayers);
    snprintf(out->note, sizeof(out->note), "%s%s",
             game.phase == "lobby" ? "In lobby" : game.phase == "warmup" ? "Warmup" : game.phase == "in_progress" ? "In progress" : "",
             flat);
    out->players = game.players;
    out->maxPlayers = game.maxPlayers;
    out->dedicated = game.dedicated;
    out->ping = game.ping;
    out->pingAbout = 1;
    const int localNeed = gevrLocalNeed();
    // another campaign's party: the game plays the campaign it booted (Restart Game to change it)
    const bool same = game.campaign == VrCampaign;
    out->otherCampaign = same ? -1 : game.campaign;
    out->canSwitch = !same && game.campaign >= 0 && game.campaign < GEVR_CAMPAIGN_COUNT &&
                     s_campaignInstalled[game.campaign] && gevrCampaignCoop(game.campaign);
    // the host's rules turn this player away (VR players only, Hand reload only): listed to
    // watch, when the host takes watchers
    out->watchOnly = gevrPlayRefused(game.vrOnly, game.handOnly);
    out->canJoin = (same || out->canSwitch) && game.maxPlayers - game.players >= localNeed && !out->watchOnly;
    out->canWatch = (same || out->canSwitch) && game.maxPlayers - game.players >= 1 && gevrWatchAllowed(game.spectators);
    gameStatus(out, game.phase == "lobby" ? "Lobby" : game.phase == "warmup" ? "Warmup" : game.phase == "in_progress" ? "Playing" : "Open");
    return 1;
}

extern "C" int gevrOnlineListLoading(void) { return s_mp.listLoading ? 1 : 0; }
extern "C" int gevrOnlineLocalPlaysVr(void) { return gevrLocalPlaysVr() ? 1 : 0; }

extern "C" void gevrOnlineListRefresh(void)
{
    s_mp.lastListMs = SDL_GetTicks();
    s_mp.listLoading = true;
    gevrJavaCommand("lobbyCommand", gevrLobbyListCommand().c_str());
}

extern "C" void gevrOnlineListTick(void)
{
    gevrCampaignsTick(SDL_GetTicks());   // which other campaigns' games a join can restart into
    if (s_mp.lastListMs == 0 || SDL_GetTicks() - s_mp.lastListMs > 8000) gevrOnlineListRefresh();
}

/* a second Join, Watch or Quick Play while one is finding its way to the host started it
 * again, dropping the connection it nearly had: owner 2026-12-07 clicked Watch, Watch, then
 * the game, and each began over until the relay gave out. One at a time; B cancels it. */
static bool gevrJoinUnderWay(const char *what)
{
    if (!gevrOnlineJoining()) return false;
    vr_log("online: %s ignored: a join is under way (B cancels it)", what);
    return true;
}

extern "C" void gevrOnlineQuickPlay(void)
{
    if (!gevrJoinUnderWay("Quick Play")) gevrMpQuickPlay();
}
extern "C" void gevrOnlineHost(void) { gevrMpHost(s_onlineStart); }

/* Practice (the Multiplayer folder's page): against bots on this machine only, the map
 * straight into play. The map loads as a round's does (net_core.c netPracticeLaunch). */
extern "C" int gevrOnlinePractice(void)
{
    netDisconnect();
    if (!netPracticeHost()) {
        vr_log("practice: could not host");
        return 0;
    }
    netLobbySetCharacter((uint8_t)VrMpChr);
    gevrSendLoadout();
    if (!netPracticeLaunch()) return 0;
    s_onlineStart = true;
    return 1;
}

/* Solo Horde (the Multiplayer folder's Horde page): Practice's loopback, Horde's saved map,
 * first wave and Your House, into the run's setup break as a hosted Horde (gevrMpLaunch) */
extern "C" int gevrOnlineHordeSolo(void)
{
    netDisconnect();
    if (!netHordeSoloHost()) {
        vr_log("solo horde: could not host");
        return 0;
    }
    netLobbySetCharacter((uint8_t)VrMpChr);
    gevrSendLoadout();
    if (!netHordeSoloLaunch()) return 0;
    gevrMpLoadMatch();
    s_onlineStart = true;
    return 1;
}

extern "C" void gevrOnlineJoinCode(const char *code, int spectate)
{
    std::string c;
    for (const char *p = code ? code : ""; *p; p++)
        if (*p != ' ' && *p != '-') c += (char)toupper((unsigned char)*p);
    if (c.empty() || gevrJoinUnderWay(spectate ? "watch" : "join")) return;
    vr_log("online: %s %s", spectate ? "watch" : "join", c.c_str());
    gevrMpJoinCode(c, spectate != 0, spectate ? "Looking up the game to watch..." : "Looking up the game...");
}

extern "C" void gevrOnlineJoinGame(int i, int spectate)
{
    GevrOnlineGame g;
    if (!gevrOnlineGameGet(i, &g) || !(spectate ? g.canWatch : g.canJoin) || gevrJoinUnderWay(spectate ? "watch" : "join"))
        return;
    if (g.otherCampaign < 0) {
        gevrOnlineJoinCode(g.code, spectate);
        return;
    }
    // the party's campaign, which only a fresh boot loads: chosen for the next start, and
    // the new run joins the game from the Online folder (gevrOnlineFrontTick)
    vr_log("online: %s %s in %s: restarting into it", spectate ? "watch" : "join", g.code, gevrCampaignTitle(g.otherCampaign));
    gevrCampaignChoose(g.otherCampaign);
    gevrResumeSetArg((std::string(spectate ? "watch:" : "join:") + g.code).c_str());
    gevrRestartTo(GEVR_RESUME_ONLINE);
}

extern "C" int gevrOnlineJoining(void)
{
    // hosting, in a match or between its hosts: whatever a join left behind, none is under way
    const bool joining = !gevrOnlineInSession() &&
                         (s_onlineLookingUp || !s_mp.clientJoinId.empty() || (s_mp.resolving.valid() && s_mp.resolveWanted) ||
                          (netIsActive() && !netIsHost() && netGetState() == NET_STATE_CONNECTING));
    if (!joining) s_joinBeganMs = 0;
    else if (!s_joinBeganMs) s_joinBeganMs = SDL_GetTicks() | 1;
    return joining ? 1 : 0;
}

/* The join page (gevr_online.c ONLINE_JOINING): the game a join is on its way to (a listed
 * game's name for its code), whether it watches, how it goes, and the seconds since it began.
 * Owner 2026-12-09: "it just loads in the background without the user knowing and it looks
 * like the game is hanging or ignoring the inputs". */
extern "C" int gevrOnlineJoinWhat(char *name, int size, int *watch, const char **status)
{
    std::string n = s_joinName;
    for (int i = 0; i < gevrOnlineGameCount(); i++) {
        GevrOnlineGame g;
        if (!n.empty() && gevrOnlineGameGet(i, &g) && strcasecmp(g.code, n.c_str()) == 0) {
            n = g.name;
            break;
        }
    }
    if (name && size > 0) snprintf(name, (size_t)size, "%s", n.c_str());
    if (watch) *watch = netGetJoinAsSpectator() ? 1 : 0;
    if (status) *status = s_mp.onlineMessage.empty() ? "Connecting to the host..." : s_mp.onlineMessage.c_str();
    return gevrOnlineJoining() ? (int)((SDL_GetTicks() - s_joinBeganMs) / 1000) : 0;
}

extern "C" void gevrOnlineCancel(void)
{
    gevrMpDisconnect();
    s_mp.onlineMessage.clear();
}

extern "C" int gevrOnlineTakeShow(void)
{
    const int show = s_onlineShow;
    s_onlineShow = GEVR_ONLINE_SHOW_NONE;
    return show;
}

extern "C" int gevrOnlineShowPending(void) { return s_onlineShow != GEVR_ONLINE_SHOW_NONE; }

extern "C" int gevrOnlineInSession(void)
{
    return netIsActive() && (netIsHost() || netGetState() == NET_STATE_INGAME || netGetState() == NET_STATE_MIGRATING);
}

extern "C" int gevrOnlineAvailable(void) { return gevrLauncherCampaignOnline() ? 1 : 0; }

extern "C" int gevrOnlineLanCount(void) { return (int)gevrLanListed().size(); }

extern "C" int gevrOnlineLanGet(int i, GevrOnlineGame *out)
{
    const std::vector<const NetDiscoveredServer *> listed = gevrLanListed();
    if (!out || i < 0 || i >= (int)listed.size()) return 0;
    const NetDiscoveredServer &srv = *listed[i];
    char flat[72];
    memset(out, 0, sizeof(*out));
    snprintf(out->code, sizeof(out->code), "%s", "");
    snprintf(out->name, sizeof(out->name), "%s", srv.server_name);
    snprintf(out->where, sizeof(out->where), "%s", listedGameLabel(srv.stage_num, srv.weapon_set).c_str());
    listedGameParts(srv.stage_num, srv.weapon_set, srv.scenario == 0xFF ? -1 : srv.scenario, out);
    gevrFlatNote(flat, sizeof(flat), srv.vr_only, srv.flat_players, srv.hand_only, srv.button_players);
    snprintf(out->note, sizeof(out->note), "%s%s",
             srv.phase == NET_PHASE_WARMUP ? "Warmup" : srv.phase == NET_PHASE_IN_PROGRESS ? "In progress" : "", flat);
    out->players = srv.player_count;
    out->maxPlayers = srv.max_players;
    out->ping = srv.ping_ms == NET_LAN_PING_UNKNOWN ? -1 : srv.ping_ms;
    out->otherCampaign = -1;   // a beacon does not say: a join of another campaign's game is turned away by the host
    out->watchOnly = gevrPlayRefused(srv.vr_only, srv.hand_only);
    out->canJoin = srv.joinable && srv.max_players - srv.player_count >= gevrLocalNeed() && !out->watchOnly;
    out->canWatch = srv.joinable && srv.max_players - srv.player_count >= 1 && gevrWatchAllowed(srv.spectators);
    gameStatus(out, srv.phase == NET_PHASE_WARMUP ? "Warmup" : srv.phase == NET_PHASE_IN_PROGRESS ? "Playing" : "Open");
    return 1;
}

extern "C" void gevrOnlineLanJoin(int i, int spectate)
{
    const std::vector<const NetDiscoveredServer *> listed = gevrLanListed();
    if (i >= 0 && i < (int)listed.size() && !gevrJoinUnderWay(spectate ? "watch" : "join"))
        gevrMpJoinLan(listed[i], spectate != 0);
}

extern "C" int gevrOnlineJoinAddress(const char *address, int spectate)
{
    if (gevrJoinUnderWay(spectate ? "watch" : "join")) return 0;
    vr_log("online: %s address %s", spectate ? "watch" : "join", address ? address : "");
    return gevrJoinAddress(address ? address : "", true, spectate != 0) ? 1 : 0;
}

extern "C" int gevrOnlineRecentCount(void) { return (int)gevrCustomServers().size(); }

extern "C" int gevrOnlineRecentGet(int i, char *out, int size)
{
    const std::vector<std::string> saved = gevrCustomServers();
    if (!out || size <= 0 || i < 0 || i >= (int)saved.size()) return 0;
    snprintf(out, (size_t)size, "%s", saved[i].c_str());
    return 1;
}

extern "C" void gevrOnlineRecentForget(int i)
{
    std::vector<std::string> saved = gevrCustomServers();
    if (i < 0 || i >= (int)saved.size()) return;
    vr_log("online: forgot server %s", saved[i].c_str());
    saved.erase(saved.begin() + i);
    gevrSaveCustomServers(saved);
}

/* a match the engine joined or hosted from the front end: the engine applied its
 * config and loaded its stage (gevrMpLoadMatchStage) */
static bool s_frontJoined;   // the match the engine joined or hosted in the game has begun
static void gevrOnlineFrontStart()
{
    if (!netIsActive()) s_frontJoined = false;
    if (!s_onlineStart) return;
    s_onlineStart = false;
    s_onlineLookingUp = false;
    if (!netIsActive()) return;
    s_frontJoined = true;
    // the join is done. Its id stayed for the session and after it, so the folder opened in a
    // party (this machine the host now, its first host gone) showed Joining, the join's last
    // words, "Finding a connection to host...", under it (owner 2026-12-26)
    s_mp.clientJoinId.clear();
    vr_log("online: into the match from the front end (mode %d, %s)", (int)netGetMatchConfig()->mode,
           netIsHost() ? "hosting" : "joined");
}

/* Every frame of the game: at the title, before a session, the engine runs as it
 * ran in the launcher. Whether it did (the in-game tick then leaves the events to it). */
static bool gevrOnlineFrontTick()
{
    gevrOnlineFrontStart();
    if (netCouchCoopActive() || g_StageNum != LEVELID_TITLE) return false;
    // hosting, or a join's match begun: the in-game tick's (a join reaching the match is the engine's)
    if (netIsActive() && (netIsHost() || s_frontJoined || netGetState() == NET_STATE_MIGRATING)) return false;
    if (gevrFriendsJoinPending() && !gevrOnlineAvailable())
        vr_log("online: friend's lobby %s not joined: this campaign has no online play", gevrFriendsTakeJoin().c_str());
    static bool resumeTaken;   // a restart into another campaign to join its game (gevrOnlineJoinGame)
    if (!resumeTaken && gevrResumeIs(GEVR_RESUME_ONLINE)) {
        resumeTaken = true;
        const std::string arg = gevrResumeArg();
        const bool watch = arg.rfind("watch:", 0) == 0;
        if ((watch || arg.rfind("join:", 0) == 0) && gevrOnlineAvailable() && !netIsActive()) {
            const std::string code = arg.substr(arg.find(':') + 1);
            gevrOnlineJoinCode(code.c_str(), watch);
            s_onlineShow = GEVR_ONLINE_SHOW_JOIN;
        }
    }
    s_engineInGame = true;
    const GevrOnlineShow show = gevrOnlineTick(s_onlineStart, true);
    if (show != GEVR_ONLINE_SHOW_NONE) s_onlineShow = show;
    gevrOnlineFrontStart();
    return true;
}

/* A client whose host left: to the elected one, the way this machine came in - the internet
 * lobby (the new host resumes it; a join before its first heartbeat is refused and asked again)
 * or the LAN beacon under the game's name, skipping the old host's while it lingers. The ICE
 * peer, once connected, connects ENet itself (net_ice.cpp). A client whose own game stood still
 * goes back to the same host first (net_core.c netReturnToHost): the same lobby, or its address. */
static void gevrMigrationRejoinTick(Uint32 now)
{
    static Uint32 attemptMs = 0;
    static Uint32 rejoinMs = 0;
    static bool rejoinAnswered = false;
    static bool wasConnecting = false;
    static std::string rejoinId;
    const char *oldIp = "";
    if (!netMigrationWantsRejoin(&oldIp)) {
        rejoinId.clear();
        attemptMs = 0;
        rejoinMs = 0;
        rejoinAnswered = false;
        wasConnecting = false;
        return;
    }
    const bool internet = g_joinedViaInternet && netGetLobbyCode()[0] != '\0';
    const bool connecting = netMigrationConnecting();
    if (wasConnecting && !connecting) {
        // the attempt failed: start over
        rejoinId.clear();
        rejoinAnswered = false;
        attemptMs = 0;
        if (internet) netIceStop();
    }
    wasConnecting = connecting;
    for (int i = 0; i < 32; ++i) {
        const std::string event = gevrJavaString("lobbyEvent");
        if (event.empty()) break;
        const auto f = gevrSplitLobbyEvent(event);
        if (f[0] == "JOINED" && f.size() >= 4) {
            rejoinId = f[1];
            rejoinMs = now;
            rejoinAnswered = false;
            if (!gevrIceStartClientFor(f)) rejoinId.clear();
        } else if (f[0] == "ANSWER" && f.size() >= 3 && !rejoinId.empty() && f[1] == rejoinId) {
            netMigrationHostAnswered();   // the host itself wrote it: it is there
            if (netIceApplyAnswer(f[1].c_str(), gevrDecodeUrl64(f[2]).c_str())) {
                rejoinAnswered = true;
            } else {
                vr_log("launcher: rejoin: Internet connection failed");
                rejoinId.clear();
                rejoinAnswered = false;
                netIceStop();
            }
        } else if (f[0] == "ERROR" && f.size() >= 2) {
            vr_log("launcher: rejoin: %s", f[1].c_str());
            rejoinId.clear();
            rejoinAnswered = false;
            if (internet) netIceStop();
        }
    }
    char sdp[JUICE_MAX_SDP_STRING_LEN];
    if (!rejoinId.empty() && netIceTakeDescription(rejoinId.c_str(), sdp, sizeof(sdp)))
        gevrJavaCommand("lobbyCommand", ("offer|" + gevrEncodeUrl64(sdp)).c_str());
    if (!rejoinId.empty()) {
        // Match gevrOnlineTick / host loop: clear failed ICE peers and expire unanswered offers
        // so the retry loop can issue a fresh join before the migration deadline expires.
        const char *status = netIceStatus(rejoinId.c_str());
        if (status) {
            vr_log("launcher: rejoin: %s", status);
            rejoinId.clear();
            rejoinAnswered = false;
            netIceStop();
        } else if (!connecting && !rejoinAnswered && now - rejoinMs >= 8000) {
            // no answer: ask again. An answered offer is ICE's to time out (netIceStatus, as a
            // first join's): its checks over a TURN relay can take longer than a few seconds
            vr_log("launcher: rejoin: no answer; retrying");
            rejoinId.clear();
            rejoinAnswered = false;
            netIceStop();
        }
    }
    if (!connecting && now - attemptMs >= 4000) {
        if (internet) {
            if (rejoinId.empty()) {
                attemptMs = now;
                netIceStop();
                // Spectators send no input class (255), matching gevrMpJoinCode, so flat/browser
                // spectators can rejoin a VR-only lobby after a host change.
                const std::string inputField = (netLocalIsPermanentSpectator() || netGetJoinAsSpectator())
                    ? std::string("|255") : gevrInputClassField();
                gevrJavaCommand("lobbyCommand", (std::string("join|") + netGetLobbyCode() + "|" +
                                std::to_string(GEVR_NET_VERSION) + inputField).c_str());
                vr_log("launcher: rejoining lobby %s after the host change", netGetLobbyCode());
            }
        } else if (uint16_t oldPort = 0; netMigrationReturning(&oldIp, &oldPort)) {
            // this game stood still, not the host: to it, where it was
            attemptMs = now;
            vr_log("launcher: going back to the host at %s:%u", oldIp, static_cast<unsigned>(oldPort));
            netConnect(oldIp, oldPort);
        } else {
            netDiscoveryInit();
            for (int i = 0; i < netDiscoveryGetServerCount(); ++i) {
                const NetDiscoveredServer *srv = netDiscoveryGetServer(i);
                if (strcmp(srv->server_name, netGetGameName()) != 0 || strcmp(srv->host_ip, oldIp) == 0) continue;
                attemptMs = now;
                vr_log("launcher: rejoining '%s' at %s after the host change", srv->server_name, srv->host_ip);
                netConnect(srv->host_ip, srv->port);
                break;
            }
        }
    }
}

/* The launcher is no longer pumping signaling after the stage starts. Keep the
 * tiny JNI event drain on the game thread; all HTTP work stays on LobbyClient's
 * background executor. */
extern "C" void gevrLobbyGameTick(void)
{
    static Uint32 lastTick = 0;
    static Uint32 lastRefresh = 0;
    static NetPhase lastPhase = NET_PHASE_WAITING;
    static bool lastLobby = false;   /* the pre-match lobby is a warmup round of its own (gevrLobbyPhaseName) */
    static std::string lastPhaseName;   /* the phase the service was last told: it changes with the players too */
    static bool keepalivePaused = false;
    static std::vector<std::string> pendingAnswers;
    const Uint32 now = SDL_GetTicks();
    gevrHackStopTick();   // a community hack's unsupported data: out, back to GoldenEye
    // A file picker can return after the player closes Options.
    if (s_modPicking || s_modInstall.running || s_modsView.wantPick || s_modsView.cancelChoice || s_modsView.choice >= 0 || !s_modsView.wantRemove.empty())
        gevrLauncherModsTick();
    if (g_StageNum == LEVELID_TITLE && !netIsActive()) gevrTitleNoticesTick();   // the launcher's questions, in the panel
    else {
        gevrSessionNoticeTick();   // Your House's warning and a photo's file list, asked in a session too
        // a session (hosting, joined) or a mission lets the save check go; a join still
        // connecting keeps it: refused or timed out, it is back at the title to be answered
        if (g_StageNum != LEVELID_TITLE || netGetState() != NET_STATE_CONNECTING) gevrSaveCheckLetGo();
    }
    const bool front = gevrOnlineFrontTick();   // at the title, before a session: the online engine
    if (now - lastTick < 250) return;
    lastTick = now;
    gevrFriendsTick(1);   // presence from the running game, and invites to announce
    if (front) {
        // a join saved for the restart (an invite taken in a match), or a link opened: the engine's
        gevrFriendsLoadPendingJoin();
        return;
    }
    gevrNetHookGameProbe();

    // Host migration (net_core.c netHostLost): elected, this headset serves
    // the same match. The ICE transport first when there is an internet lobby
    // to resume (netSetVirtualTransport reaches the ENet host it then makes),
    // the lobby under its owner token, and the LAN beacon under the old name.
    if (netTakeHostTakeover()) {
        const bool internet = netGetLobbyCode()[0] != '\0';
        netIceStop();
        if (internet) netIceStartHost();
        if (netHostTakeOver(0)) {
            if (internet) {
                gevrJavaCommand("lobbyCommand", gevrLobbyResumeCommand().c_str());
            }
            netDiscoveryInit();
            netDiscoveryStartBroadcasting(netGetGameName());
            vr_log("launcher: took the match over%s, beacon '%s'", internet ? " with the internet lobby" : "", netGetGameName());
            lastPhase = NET_PHASE_WAITING;
            lastRefresh = 0;
        }
    }

    if (netCouchCoopActive() || netPracticeActive() || netHordeSoloActive()) {
        // couch co-op, Practice, solo Horde: on this machine only, in no list and with no host to find again
    } else if (netIsHost()) {
        for (int i = 0; i < 32; ++i) {
            const std::string event = gevrJavaString("lobbyEvent");
            if (event.empty()) break;
            const auto fields = gevrSplitLobbyEvent(event);
            if (fields[0] == "CREATED" && fields.size() >= 3) {
                netSetLobbyHandoff(fields[1].c_str(), fields[2].c_str());
                lastPhase = NET_PHASE_WAITING;
                lastRefresh = 0;
            } else if (fields[0] == "LOBBY_LOST" && fields.size() >= 3) {
                pendingAnswers.clear();
                // joinable at any time, as a player or to watch (a host alone in a round lists
                // as warmup: the service takes it)
                const int players = netGetLivePlayerCount();
                if (players < netGetMaxPlayers()) {
                    vr_log("launcher: lobby %s lost (%s); registering again", fields[1].c_str(), fields[2].c_str());
                    gevrJavaCommand("lobbyCommand", gevrLobbyCreateCommand(gevrLobbyName(),
                        netGetLobbyStage(), netGetLobbyWeaponSet(), netGetMaxPlayers()).c_str());
                } else {
                    vr_log("launcher: lobby %s lost (%s); match is not joinable", fields[1].c_str(), fields[2].c_str());
                }
            } else if (fields[0] == "HOST_PEER" && fields.size() >= 5 && netIcePeerCount() < netIceMaxPeers() &&
                netIceAddHostPeer(fields[1].c_str(), gevrDecodeUrl64(fields[2]).c_str(),
                                  fields[3].c_str(), fields[4].c_str()))
                pendingAnswers.push_back(fields[1]);
        }
        for (auto it = pendingAnswers.begin(); it != pendingAnswers.end();) {
            char sdp[JUICE_MAX_SDP_STRING_LEN];
            if (netIceTakeDescription(it->c_str(), sdp, sizeof(sdp))) {
                gevrJavaCommand("lobbyCommand", ("answer|" + *it + "|" + gevrEncodeUrl64(sdp)).c_str());
                it = pendingAnswers.erase(it);
            } else if (netIceStatus(it->c_str())) {
                it = pendingAnswers.erase(it);
            } else ++it;
        }
        const NetPhase phase = netGetPhase();
        const bool running = gevrVrSessionRunning() != 0;
        if (!running && !keepalivePaused) {
            vr_log("launcher: lobby keepalive paused (XR session not running)");
            keepalivePaused = true;
        } else if (running && keepalivePaused) {
            vr_log("launcher: lobby keepalive resumed (XR session running)");
            keepalivePaused = false;
            lastRefresh = 0;
        }
        const bool lobby = netInMatchLobby();
        const int players = netGetLivePlayerCount();
        // The service refuses "in progress" with one player and the heartbeats behind it, so the
        // listing would lapse: a host alone in a round (Horde and co-op are in progress from the
        // load) lists as warmup, and in progress once a second player is in (gevrLobbyPhaseName,
        // as at the launch and on the dedicated server, server_lobby.c).
        const char *phaseName = gevrLobbyPhaseName(players);
        const bool renamed = lastPhaseName != phaseName;
        if (running && (phase != lastPhase || lobby != lastLobby || renamed || now - lastRefresh >= 5000 || lastRefresh == 0)) {
            lastRefresh = now;
            if (phase != lastPhase || lobby != lastLobby || renamed) {
                lastPhase = phase;
                lastLobby = lobby;
                lastPhaseName = phaseName;
                gevrJavaCommand("lobbyCommand", (std::string("phase|") + phaseName + "|" + std::to_string(players)).c_str());
            } else {
                // live connections: a player yet to come back after a host
                // change must find the lobby open
                gevrJavaCommand("lobbyCommand", gevrLobbyDevicesCommand().c_str());
                gevrJavaCommand("lobbyCommand", gevrLobbyReloadCommand(players).c_str());
                gevrJavaCommand("lobbyCommand", gevrLobbySpectatorsCommand().c_str());
                gevrJavaCommand("lobbyCommand", gevrLobbyMatchCommand().c_str());
                gevrJavaCommand("lobbyCommand", gevrLobbyRefreshCommand(players).c_str());
            }
        }
    } else {
        keepalivePaused = false;
        lastPhase = NET_PHASE_WAITING;
        lastRefresh = 0;
        pendingAnswers.clear();
        gevrMigrationRejoinTick(now);
    }
    netIcePoll();
}

extern "C" void gevrLobbySessionStopped(void)
{
    // A host leaving players behind hands the internet lobby to the one they
    // elect (net_core.c netHostLost): left, not deleted.
    const bool handover = netIsHost() && netGetState() == NET_STATE_INGAME && netGetLivePlayerCount() > 1;
    // ENet's goodbye first: over the internet it travels through the ICE
    // peers, and with those torn down first it was dropped, so the host kept
    // a stale player until the timeout (the quit-and-rejoin hang, user).
    netDisconnect();
    netIceStop();
    netDiscoveryShutdown();
    gevrJavaCommand("lobbyCommand", handover ? "leave" : "stop");
    gevrMpForgetSession();   // the folder then shows no join under way (a migration given up left one)
}

// A co-op party ended from its menus (front.c gevrCoopPartyEnd: the Hosting page's Back or
// Stop Hosting): Leave match's goodbye without its restart, and the session's own words
// ("Registering online lobby...", "Lobby online") gone from the folder's pages, which a
// restart had cleared
extern "C" void gevrOnlinePartyEnd(void)
{
    gevrLobbySessionStopped();
    s_mp.onlineMessage.clear();
}

// Laser pointer (vr_openxr.cpp gevrVrScreenPointer): a controller pointed at
// the screen is the mouse, and a trigger clicks. Returns whether it points.
//
// The pointer takes over only when it really moves (over 1% of the screen) or
// a trigger is pulled, and hands back as soon as the stick or a button is
// used: ImGui hides the gamepad focus on every mouse move, and a controller
// lying still still jitters, which left A doing nothing.
bool feedPointer(ImGuiIO &io, bool navUsed, bool blockClick=false) {
    static GevrPointerOwner owner;
    float u = 0, v = 0;
    const bool on = gevrVrScreenPointer(&u, &v) != 0;
    const bool trig = !blockClick && (get_button_state(1, "trigger") || get_button_state(0, "trigger"));
    bool owns = owner.update(on, u, v, trig, navUsed);
    io.AddMousePosEvent(owns ? u * io.DisplaySize.x : -FLT_MAX, owns ? v * kTexH : -FLT_MAX);
    io.AddMouseButtonEvent(0, owns && trig);
    return owns;
}

// What of the rules the ghost boards do not rank is on now (gevr_ghost.h GEVR_GHF_UNRANKED,
// gevr_ghost.c ghostRunFlags), "" if none: the warning before a run that would not count
static std::string gevrUnrankedOn() {
    std::string out;
    auto add = [&out](bool on, const char *name) {
        if (!on) return;
        if (!out.empty()) out += ", ";
        out += name;
    };
    add(VrTeleport != 0, "Teleport movement");
    add(VrForcePull != 0, out.empty() ? "Force pull" : "force pull");
    add(VrAlly != 0, out.empty() ? "The AI ally" : "the AI ally");
    add(VrMovementSpeed != 0, out.empty() ? "A changed movement speed" : "a changed movement speed");
#ifdef GEVR_FLAT
    add(VrFlatDiorama != 0, out.empty() ? "The Diorama" : "the Diorama");
#else
    add(VrPlayMode != 0 && VrMixedReality == 2, out.empty() ? "The Diorama" : "the Diorama");
#endif
    return out;
}

// Returns whether the stick or a button drove the focus this frame.
// The test hook's START (1000) presses the launcher's Start directly.
bool s_injectStart = false;

bool feedGamepad(ImGuiIO &io) {
    static Injected inj;
    pollInjected(inj);
    if (inj.mask & 0x1000) {
        s_injectStart = true;
    }
    static bool pickerHookDone = false;
    if ((inj.mask & 0x0020) && !pickerHookDone) { // test hook: L opens the file picker
        pickerHookDone = true;
        gevrOpenRomPicker();
    }
    if (!(inj.mask & 0x0020)) {
        pickerHookDone = false;
    }

    XrVector2f l = {0, 0}, r = {0, 0};
    get_2d_input(0, "thumbstick", &l);
    get_2d_input(1, "thumbstick", &r);
    // whichever stick is pushed further
    XrVector2f s = (l.x * l.x + l.y * l.y > r.x * r.x + r.y * r.y) ? l : r;
    if (inj.x || inj.y)
        s = {inj.x / 80.0f, inj.y / 80.0f};
    const float t = 0.5f;
    const bool back = get_button_state(1, "b") || get_button_state(0, "y") || (inj.mask & 0x4000);
    const bool select = get_button_state(1, "a") || get_button_state(0, "x") || (inj.mask & 0x8000);
    const bool navUsed = fabsf(s.x) > t || fabsf(s.y) > t || back || select;
    const bool pointing = feedPointer(io, navUsed);
    io.AddKeyEvent(ImGuiKey_GamepadDpadUp, s.y > t);
    io.AddKeyEvent(ImGuiKey_GamepadDpadDown, s.y < -t);
    io.AddKeyEvent(ImGuiKey_GamepadDpadLeft, s.x < -t);
    io.AddKeyEvent(ImGuiKey_GamepadDpadRight, s.x > t);
    io.AddKeyEvent(
        ImGuiKey_GamepadFaceDown,
        gevrGamepadActivate(pointing, select, get_button_state(1, "trigger") || get_button_state(0, "trigger")));
    io.AddKeyEvent(ImGuiKey_GamepadFaceRight, back);
    return navUsed;
}

// The Quest system keyboard (AndroidManifest: oculus.software.overlay_keyboard).
// SDL_StartTextInput shows it over the launcher (SDLActivity's DummyEdit), and
// it types into SDL: text as SDL_TEXTINPUT, Backspace and Return as key
// presses. Those come on Android's UI thread, so they wait here, '\b' and '\r'
// standing for the two keys, and go to ImGui with the frame's other input.
SDL_mutex *s_kbdLock;
std::string s_kbdQueue;

int SDLCALL keyboardWatch(void *, SDL_Event *e)
{
    const bool text = e->type == SDL_TEXTINPUT;
    // a held Return types one new line, not one per repeat (a held Backspace still repeats)
    const bool key = e->type == SDL_KEYDOWN
        && (e->key.keysym.sym == SDLK_BACKSPACE || (e->key.keysym.sym == SDLK_RETURN && !e->key.repeat));
    if (!text && !key) return 1;
    SDL_LockMutex(s_kbdLock);
    if (key) s_kbdQueue += e->key.keysym.sym == SDLK_BACKSPACE ? '\b' : '\r';
    else for (const char *c = e->text.text; *c; c++) {
        if ((unsigned char)*c >= 0x20) s_kbdQueue += *c;   // Return comes as a key too
    }
    SDL_UnlockMutex(s_kbdLock);
    return 1;
}

extern "C" void inputKeyboardShow(int on, const char *text, int multiline);   // input.c (s32: int)
extern "C" int inputIsTextInputActive(void);
extern "C" void inputTextReplace(const char *utf8, int submit);
bool s_kbdShown;   // the keyboard up for a panel's box (showKeyboard)

#ifdef GEVR_VISIONOS
// Vision Pro: SDL has no video there, so SDL_StartTextInput shows nothing.
// A window beside the space (VosApp.swift) holds a text field with the
// system's keyboard. It sends the field's whole text on each change, and the
// box's text is replaced with it: all of it selected, then typed over.
std::string s_vosText;
bool s_vosTextPending, s_vosSubmit;
#endif

void feedKeyboard(ImGuiIO &io)
{
    std::string q;
    SDL_LockMutex(s_kbdLock);
    q.swap(s_kbdQueue);
#ifdef GEVR_VISIONOS
    std::string vosText;
    const bool vosPending = s_vosTextPending, vosSubmit = s_vosSubmit;
    vosText.swap(s_vosText);
    s_vosTextPending = s_vosSubmit = false;
#endif
    SDL_UnlockMutex(s_kbdLock);
    if (!io.WantTextInput) return;   // no text box to type into
#ifdef GEVR_VISIONOS
    if (vosPending) {
        if (ImGuiInputTextState *st = ImGui::GetInputTextState(ImGui::GetActiveID())) {
            st->SelectAll();
            if (vosText.empty()) {
                io.AddKeyEvent(ImGuiKey_Backspace, true);
                io.AddKeyEvent(ImGuiKey_Backspace, false);
            } else {
                io.AddInputCharactersUTF8(vosText.c_str());
            }
        }
    }
    if (vosSubmit) q += '\r';
#endif
    size_t run = 0;
    for (size_t i = 0; i <= q.size(); i++) {
        if (i < q.size() && q[i] != '\b' && q[i] != '\r') continue;
        if (i > run) io.AddInputCharactersUTF8(q.substr(run, i - run).c_str());
        if (i < q.size()) {
            const ImGuiKey k = q[i] == '\b' ? ImGuiKey_Backspace : ImGuiKey_Enter;
            io.AddKeyEvent(k, true);
            io.AddKeyEvent(k, false);
        }
        run = i + 1;
    }
}

// Up while a text box has the focus: shown when one takes it, put away when it
// lets go (Return, or pointing elsewhere). Closed with its own button, it
// comes back on pointing at the box again.
void showKeyboard(const ImGuiIO &io)
{
    // the keyboard starts from the box's text (Vision Pro's field, the page's); one-line
    // boxes end on Return
    auto open = [] {
        const ImGuiInputTextState *st = ImGui::GetInputTextState(ImGui::GetActiveID());
        const std::string text = st && st->TextA.Data ? std::string(st->TextA.Data, (size_t)st->TextLen) : "";
        inputKeyboardShow(1, text.c_str(), st && (st->Flags & ImGuiInputTextFlags_Multiline) ? 1 : 0);
    };
    if (io.WantTextInput != s_kbdShown) {
        s_kbdShown = io.WantTextInput;
        if (s_kbdShown) open();
        else inputKeyboardShow(0, nullptr, 0);
        vr_log("launcher: system keyboard %s", s_kbdShown ? "up" : "down");
    } else if (s_kbdShown && io.MouseClicked[0]) {
        open();
    }
}

}  // namespace

// The same keyboard for the in-game surface (vr_pause_menu.cpp): the Friends
// panel's name, search and code boxes. Begin when it opens, End when it closes.
void gevrTextInputBegin()
{
    if (!s_kbdLock) s_kbdLock = SDL_CreateMutex();
    inputKeyboardShow(0, nullptr, 0);
    s_kbdShown = false;
    SDL_AddEventWatch(keyboardWatch, nullptr);
}
#ifdef GEVR_VISIONOS
// VosApp.swift's keyboard window, on the main thread: the field's whole text
// (fed to the box with the next frame's input), and Return on a one-line box
extern "C" void vosKeyboardText(const char *utf8)
{
    if (inputIsTextInputActive()) {   // the game's own box (the Online folder's)
        inputTextReplace(utf8 ? utf8 : "", 0);
        return;
    }
    if (!s_kbdLock) return;
    SDL_LockMutex(s_kbdLock);
    s_vosText = utf8 ? utf8 : "";
    s_vosTextPending = true;
    SDL_UnlockMutex(s_kbdLock);
}
extern "C" void vosKeyboardSubmit(void)
{
    if (inputIsTextInputActive()) {
        inputTextReplace(nullptr, 1);
        return;
    }
    if (!s_kbdLock) return;
    SDL_LockMutex(s_kbdLock);
    s_vosSubmit = true;
    SDL_UnlockMutex(s_kbdLock);
}
#endif
void gevrTextInputFeed(ImGuiIO &io) { feedKeyboard(io); }
void gevrTextInputShow(const ImGuiIO &io) { showKeyboard(io); }
void gevrTextInputEnd()
{
    SDL_DelEventWatch(keyboardWatch, nullptr);
    inputKeyboardShow(0, nullptr, 0);
    s_kbdShown = false;
    if (s_kbdLock) SDL_LockMutex(s_kbdLock);
    s_kbdQueue.clear();
    if (s_kbdLock) SDL_UnlockMutex(s_kbdLock);
}


/*
 * The Bean import and the Community Edition's apply, for the Play page: the
 * XBLA copy and the updater can be picked there with the ROMs
 * (MainActivity.takeMainPick, pc_launcher.cpp pcTakeMainPick), and their
 * progress would otherwise show only on the Mods page. Empty when none ran;
 * after one, how it ended, until the launcher closes.
 */
static std::string gevrBeanImportLine(Uint32 now)
{
    static Uint32 last = 0;
    static std::string running;   // "importing" or "patching" while one runs
    static std::string line;
    if (last != 0 && now - last < 1000) return line;
    last = now ? now : 1;
    for (const std::string &row : gevrSplit(gevrJavaString("modsStatus"), '\n')) {
        const std::vector<std::string> f = gevrSplit(row, '\t');
        if (f.size() < 9 || f[0] != "ge007-bean") continue;
        const int pct = atoi(f[7].c_str());
        if (f[6] == "importing") {
            line = pct >= 0 ? "Importing Bean from your GoldenEye XBLA copy: " + std::to_string(pct) + "%"
                            : std::string("Importing Bean from your GoldenEye XBLA copy...");
            running = f[6];
        } else if (f[6] == "patching") {
            line = pct >= 0 ? "Applying the Community Edition to Bean: " + std::to_string(pct) + "%"
                            : std::string("Applying the Community Edition to Bean...");
            running = f[6];
        } else if (!running.empty()) {
            const bool ce = running == "patching";
            running.clear();
            // a failure leaves an installed Bean "installed", with the reason as the message
            line = !f[8].empty() ? "Bean: " + f[8]
                 : f[6] == "installed" ? (ce ? "Community Edition applied." : "Bean imported: choose it under Mods.")
                 : (ce ? "The Community Edition stopped: see Mods." : "The Bean import stopped: see Mods.");
        }
        break;
    }
    return line;
}

/*
 * The campaigns beside GoldenEye (Goldfinger 64, Tomorrow Never Dies, Mirror Mode,
 * Mario Characters): which hack ROMs are installed, a picked one adopted (a pick
 * lands as data/picked-*.z64), and what to say. The launcher's START row and
 * Options' Mods tab share it (docs/in-game-launcher.md).
 */
struct GevrCampaigns {
    bool gfGood = false, tndGood = false, mirrorGood = false, marioGood = false;
    std::string gfNote, tndNote, mirrorNote, marioNote;
    std::string *picking = nullptr, pickSaid;   // the note of the pick under way, as it was opened with
    Uint32 checkMs = 0;
};
static GevrCampaigns s_campaigns;
static bool s_gameBooted;   // the game has booted (gevrBootChoiceRemember): its ROM's campaign is loaded

/* the campaign chosen: the running one, or the next start's (VrCampaignNext) */
static int gevrCampaignChosen(void) { return VrCampaignNext >= 0 ? VrCampaignNext : VrCampaign; }
/* ... and its mod campaign's id (docs/rom-hack-converter.md; "" its cartridge's own): the running
 * one, or the next start's (VrCampaignModNext) */
static const char *gevrCampaignModChosen(void) { return VrCampaignModNextSet ? VrCampaignModNext : VrCampaignMod; }

/* A campaign chosen (the combo, a hack ROM adopted, a chosen one gone missing), with the
 * mod campaign played on it ("" none: choosing a cartridge ends a mod's). Before the game
 * boots it is this start's. A running game keeps the campaign it booted, whose ROM and
 * tables are loaded (the online engine reads it too), and the ROM hack loaded at boot: the choice is saved for the next start, which Restart
 * Game makes (gevrOptionsDraw). */
static void gevrCampaignChoose(int campaign, const char *mod)
{
    if (!mod) mod = "";
    if (s_gameBooted) {
        VrCampaignNext = campaign == VrCampaign ? -1 : campaign;
        VrCampaignModNextSet = strcmp(mod, VrCampaignMod) != 0;
        snprintf(VrCampaignModNext, sizeof(VrCampaignModNext), "%s", VrCampaignModNextSet ? mod : "");
    } else {
        VrCampaign = campaign;
        VrCampaignNext = -1;
        snprintf(VrCampaignMod, sizeof(VrCampaignMod), "%s", mod);
        VrCampaignModNextSet = 0;
        VrCampaignModNext[0] = '\0';
        gevrRomCampaignSet(VrCampaign);
    }
    vrSettingsSave();
}

// About once a second, not every frame: each check opens a 16-24 MB file on the
// headset's shared storage.
static void gevrCampaignsTick(Uint32 nowMs)
{
    GevrCampaigns &c = s_campaigns;
    if (c.picking) {   // a pick cancelled or failed says so in place of "Pick the ... ROM"
        const std::string r = gevrTakePickResult();
        if (!r.empty()) *c.picking = r;
        if (*c.picking != c.pickSaid) c.picking = nullptr;   // or its ROM came, or another campaign was chosen
    }
    if (c.checkMs == 0 || nowMs - c.checkMs > 1000) {
        c.checkMs = nowMs ? nowMs : 1;
        if (adoptHackFile("picked-goldfinger.z64", GEVR_ROM_GF_FILE, "gf64",
                          "Goldfinger 64 ROM chosen.",
                          "That is not Goldfinger 64 1.0 (24 MB, title GOLDFINGER).",
                          c.gfNote)) {
            gevrCampaignChoose(GEVR_CAMPAIGN_GF64);
        }
        if (adoptHackFile("picked-tnd.z64", GEVR_ROM_TND_FILE, "tnd64",
                          "Tomorrow Never Dies ROM chosen.",
                          "That is not Tomorrow Never Dies 64 Expanded 06-22.",
                          c.tndNote)) {
            gevrCampaignChoose(GEVR_CAMPAIGN_TND64);
        }
        if (adoptHackFile("picked-mirror.z64", GEVR_ROM_MIRROR_FILE, "mirror",
                          "Mirror Mode ROM chosen (by Wreck).",
                          "That is not Wreck's Mirror Mode (August 2017).",
                          c.mirrorNote)) {
            gevrCampaignChoose(GEVR_CAMPAIGN_MIRROR);
        }
        if (adoptHackFile("picked-mario.z64", GEVR_ROM_MARIO_FILE, "mario",
                          "Mario Characters ROM chosen.",
                          "That is not GoldenEye with Mario Characters V3.17.",
                          c.marioNote)) {
            gevrCampaignChoose(GEVR_CAMPAIGN_MARIO);
        }
        // installed = the file the campaign's start loads (the loader's names: base folder or data/)
        c.mirrorGood = hackHeaderOk(gevrCampaignRomFile(GEVR_CAMPAIGN_MIRROR), "mirror");
        c.marioGood = hackHeaderOk(gevrCampaignRomFile(GEVR_CAMPAIGN_MARIO), "mario");
        c.gfGood = hackHeaderOk(gevrCampaignRomFile(GEVR_CAMPAIGN_GF64), "gf64");
        c.tndGood = hackHeaderOk(gevrCampaignRomFile(GEVR_CAMPAIGN_TND64), "tnd64");
        s_campaignInstalled[GEVR_CAMPAIGN_GF64] = c.gfGood;
        s_campaignInstalled[GEVR_CAMPAIGN_TND64] = c.tndGood;
        s_campaignInstalled[GEVR_CAMPAIGN_MIRROR] = c.mirrorGood;
        s_campaignInstalled[GEVR_CAMPAIGN_MARIO] = c.marioGood;
        if (gevrCampaignChosen() == GEVR_CAMPAIGN_GF64 && !c.gfGood) {
            gevrCampaignChoose(GEVR_CAMPAIGN_GE);
            if (c.gfNote.empty()) c.gfNote = "Goldfinger 64 is not installed. This start uses GoldenEye.";
        } else if (gevrCampaignChosen() == GEVR_CAMPAIGN_TND64 && !c.tndGood) {
            gevrCampaignChoose(GEVR_CAMPAIGN_GE);
            if (c.tndNote.empty()) c.tndNote = "Tomorrow Never Dies is not installed. This start uses GoldenEye.";
        } else if (gevrCampaignChosen() == GEVR_CAMPAIGN_MIRROR && !c.mirrorGood) {
            gevrCampaignChoose(GEVR_CAMPAIGN_GE);
            if (c.mirrorNote.empty()) c.mirrorNote = "Mirror Mode is not installed. This start uses GoldenEye.";
        } else if (gevrCampaignChosen() == GEVR_CAMPAIGN_MARIO && !c.marioGood) {
            gevrCampaignChoose(GEVR_CAMPAIGN_GE);
            if (c.marioNote.empty()) c.marioNote = "Mario Characters is not installed. This start uses GoldenEye.";
        }
    }
}

// The campaign combo's choice (gevrCampaignCombo): a campaign (the one it shows) and its
// mod ("" none), or a hack ROM to add.
static void gevrCampaignAction(int action, int campaign, const char *mod)
{
    bool opened = false;
    GevrCampaigns &c = s_campaigns;
    switch (action) {
    case GEVR_START_ROW_CAMPAIGN:
        gevrCampaignChoose(campaign, mod);
        c.gfNote.clear();
        c.tndNote.clear();
        c.mirrorNote.clear();
        c.marioNote.clear();
        break;
    case GEVR_START_ROW_PICK_GF:
        c.gfNote = (opened = gevrOpenPicker("openGoldfingerPicker")) ? "Pick the Goldfinger 64 ROM in the window that opened."
                                                          : "Could not open the file picker.";
        break;
    case GEVR_START_ROW_PICK_TND:
        c.tndNote = (opened = gevrOpenPicker("openTndPicker")) ? "Pick the Tomorrow Never Dies ROM in the window that opened."
                                                    : "Could not open the file picker.";
        break;
    case GEVR_START_ROW_PICK_MIRROR:
        c.mirrorNote = (opened = gevrOpenPicker("openMirrorPicker")) ? "Pick Wreck's Mirror Mode ROM in the window that opened."
                                                          : "Could not open the file picker.";
        break;
    case GEVR_START_ROW_PICK_MARIO:
        c.marioNote = (opened = gevrOpenPicker("openMarioPicker")) ? "Pick the Mario Characters ROM in the window that opened."
                                                        : "Could not open the file picker.";
        break;
    }
    if (action == GEVR_START_ROW_CAMPAIGN) return;
    c.picking = !opened ? nullptr : action == GEVR_START_ROW_PICK_GF ? &c.gfNote : action == GEVR_START_ROW_PICK_TND ? &c.tndNote
              : action == GEVR_START_ROW_PICK_MIRROR ? &c.mirrorNote : action == GEVR_START_ROW_PICK_MARIO ? &c.marioNote : nullptr;
    if (c.picking) c.pickSaid = *c.picking;
}

// Options > Mods: the campaign and its hack ROMs, as the launcher's START row has them
static void gevrCampaignRow(Uint32 now, const ImVec4 &gold, const ImVec4 &bad)
{
    GevrCampaigns &c = s_campaigns;
    gevrCampaignsTick(now ? now : 1);
    gevrLauncherModsTick();   // mod packs: a pick, an install, the campaign mods (docs/rom-hack-converter.md)
    const bool installed[] = { true, c.gfGood, c.tndGood, c.mirrorGood, c.marioGood };
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(gold, "CAMPAIGN");
    ImGui::SameLine();
    int chosen = gevrCampaignChosen();
    char mod[GEVR_MOD_ID_MAX + 1];
    snprintf(mod, sizeof(mod), "%s", gevrCampaignModChosen());
    // the combo writes chosen and mod: its own statement, so the action reads the new values
    const int action = gevrCampaignCombo(&chosen, installed, netIsActive(), ImGui::GetFontSize() * 28.0f, mod);
    gevrCampaignAction(action, chosen, mod);
    const std::string modNote = gevrLauncherModFooter();
    const std::string &news = !c.gfNote.empty() ? c.gfNote : !c.tndNote.empty() ? c.tndNote
                            : !c.mirrorNote.empty() ? c.mirrorNote : !c.marioNote.empty() ? c.marioNote : modNote;
    if (!news.empty()) {
        ImGui::TextWrapped("%s", news.c_str());
    }
}

/*
 * Restart Game (docs/in-game-launcher.md): what only a fresh boot applies,
 * as this run booted with it. Bean and the GE-X guns switch live (the
 * in-game rows); the texture pack, the campaign and Bean's Community
 * Edition wait for the next start.
 */
struct GevrBootChoice {
    std::string pack, mod;
    int campaign = 0, beanCe = 0;
    bool operator!=(const GevrBootChoice &o) const
    {
        return pack != o.pack || mod != o.mod || campaign != o.campaign || beanCe != o.beanCe;
    }
};
static GevrBootChoice gevrBootChoiceNow()
{
    GevrBootChoice c;
    c.pack = g_ActiveExtTexPack;
    c.mod = gevrCampaignModChosen();   // the patched ROM loads at boot
    c.campaign = gevrCampaignChosen();
    c.beanCe = VrBeanCommunityEdition;
    return c;
}
static GevrBootChoice s_bootChoice;   // taken as the game boots (the launcher's run, or none)
static void gevrBootChoiceRemember()
{
    s_bootChoice = gevrBootChoiceNow();
    s_gameBooted = true;
}

#ifdef GEVR_FLAT
/* Options' Keyboard & mouse and Gamepad pages' binds (their capture ends with the
 * page: gevrOptionsKeybindFrameEnd, called by the panel every frame, drawn or closed) */
static GevrKeybindUiState s_kbUi;
void gevrOptionsKeybindFrameEnd() { gevrKeybindFrameEnd(gevrKeybindLive(), s_kbUi); }
#endif

/*
 * The launcher's pages but Online (docs/in-game-launcher.md): the launcher's
 * tabs draw them, and Options in the game (the in-game panel at the title,
 * gevrOptionsDraw below) draws the same.
 */
static void gevrOptionsPage(int tab, int sub, Uint32 now, const ImVec4 &gold, const ImVec4 &good, const ImVec4 &bad)
{
    const GevrSettingsApi settings = gevrSettingsLive();
    auto note = [](const char *text) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        ImGui::TextWrapped("%s", text);
        ImGui::PopStyleColor();
    };
    (void)good;
    switch (tab) {
    case GEVR_LTAB_PLAY: {
        if (sub == GEVR_LSUB_PLAY_GHOSTS) {
            // the ghost boards and which run each mission races (vr_ghosts.cpp, docs/speedrun.md)
            gevrGhostsPage(gold, good, bad);
            break;
        }
        if (sub == GEVR_LSUB_PLAY_SYNC) {
            // Google Drive sync (gevr_sync_ui.h, docs/cloud-sync.md); on an
            // Apple build signed for iCloud, first which one this device uses
#if defined(GEVR_IOS) && !defined(GEVR_HEADLESS)
            if (gevrCloudAvailable()) {
                char status[160];
                gevrCloudStatus(status, sizeof(status));
                const GevrSyncICloud icloud = { &VrICloudSync, &VrICloudPacks, [] {
                                                    gevrCloudSetOptions(VrICloudSync, VrICloudPacks);
                                                    vrSettingsSave();
                                                }, status };
                gevrSyncPage(gold, bad, &icloud);
                break;
            }
#endif
            gevrSyncPage(gold, bad);
            break;
        }
        gevrSettingsSection(settings, GEVR_LSEC_PLAY, GEVR_SET_LAUNCHER);
        // LiveSplit (port/src/gevr_livesplit.c, docs/speedrun.md): the mission clock
        // to the TCP server of LiveSplit on the runner's PC
        ImGui::Spacing();
        {
            bool liveSplit = VrLiveSplit != 0;
            if (ImGui::Checkbox("LiveSplit", &liveSplit)) {
                VrLiveSplit = liveSplit ? 1 : 0;
                vrSettingsSave();
            }
            if (ImGui::IsItemHovered())
                gevrTooltip("The mission time to LiveSplit (Control > Start TCP Server): it starts, splits at each "
                            "completed mission and keeps the debrief's time as Game Time.");
            ImGui::SameLine();
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 9.0f);
            ImGui::BeginDisabled(!VrLiveSplit);
#ifdef ANDROID
            const char *hint = "PC's address";
#else
            const char *hint = "this computer";
#endif
            ImGui::InputTextWithHint("##livesplithost", hint, VrLiveSplitHost, sizeof(VrLiveSplitHost),
                                     ImGuiInputTextFlags_CharsNoBlank);
            if (ImGui::IsItemDeactivatedAfterEdit()) vrSettingsSave();
            ImGui::EndDisabled();
            if (VrLiveSplit) {
                ImGui::SameLine();
                ImGui::AlignTextToFramePadding();
                ImGui::PushStyleColor(ImGuiCol_Text, gevrLiveSplitConnected() ? good : ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
                gevrLauncherStatus(gevrLiveSplitStatus());
                ImGui::PopStyleColor();
            }
        }
        // the Apple Watch app (port/src/gevr_companion.c, docs/apple-watch.md): this
        // HUD to the watch, through the iPhone app on the network unless this is the
        // iPhone. Straight under LiveSplit, no spacing: the page is full (test_options_fit)
        {
            bool watch = VrWatchCompanion != 0;
            if (ImGui::Checkbox("Apple Watch", &watch)) {
                VrWatchCompanion = watch ? 1 : 0;
                vrSettingsSave();
            }
            if (ImGui::IsItemHovered())
                gevrTooltip("Health, armor, the radar, ammo and objectives on the GoldenEye VR app on your Apple "
                            "Watch, which taps your wrist when you are hit. Away from the iPhone, open the GoldenEye "
                            "VR app on the iPhone on this network once; the watch's workout keeps it going.");
            if (VrWatchCompanion) {
                const char *status = gevrCompanionStatus();
                ImGui::SameLine();
                ImGui::AlignTextToFramePadding();
                ImGui::PushStyleColor(ImGuiCol_Text, std::strncmp(status, "Looking", 7) != 0 && status[0]
                                                         ? good : ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
                gevrLauncherStatus(status);
                ImGui::PopStyleColor();
            }
        }
#ifndef GEVR_IOS   // no updates in the app on iOS (the update line above)
        ImGui::Spacing();
        static UpdateStatus upd;   // the launcher's own poll is its run's
        static Uint32 updPoll = 0;
        if (!updPoll || now - updPoll > 1000) {
            updPoll = now;
            upd = gevrUpdaterStatus();
        }
        bool tests = upd.testBuilds;
        if (ImGui::Checkbox("Offer test builds", &tests)) {
            upd.testBuilds = tests;
            gevrUpdaterCommand(tests ? "testbuilds:1" : "testbuilds:0");
        }
        if (ImGui::IsItemHovered()) gevrTooltip("Pre-release builds show up as updates too.");
        ImGui::SameLine(0.0f, ImGui::GetStyle().ItemSpacing.x * 2.0f);
#else
        ImGui::Spacing();
#endif
        // #269 #10: the settings table's rows, every tab's, back to their defaults
        if (ImGui::Button("Reset all settings")) ImGui::OpenPopup("Reset all settings?");
        if (ImGui::IsItemHovered())
            gevrTooltip("Every setting in these tabs back to its default. Saves, the ROM, packs, "
                        "your name and friends stay.");
        if (ImGui::BeginPopupModal("Reset all settings?", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::TextUnformatted("Every setting in these tabs goes back to its default.");
            ImGui::TextDisabled("Saves, the ROM, packs, your name and friends stay.");
            if (ImGui::Button("Cancel", ImVec2(220, 52))) ImGui::CloseCurrentPopup();
            ImGui::SameLine();
            if (ImGui::Button("Reset", ImVec2(220, 52))) {
                gevrSettingResetAll();
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        break;
    }
    case GEVR_LTAB_CONTROLS:
        if (sub == GEVR_LSUB_SPECTATE) {
            gevrSpectateControlsPage(gold);
            break;
        }
#ifdef GEVR_FLAT
        {
            const GevrKeybindApi kbApi = gevrKeybindLive();
            if (sub == GEVR_LSUB_KBM) {
                gevrDrawKbmPage(kbApi, s_kbUi, VrCampaign);
            } else if (sub == GEVR_LSUB_GAMEPAD) {
                gevrDrawGamepadPage(kbApi, s_kbUi, VrCampaign);
            } else {
                gevrKeybindCancelCapture(kbApi, s_kbUi);
#ifdef GEVR_TVOS
                note("Siri Remote: click the ring's edge (a 1st generation remote: the touch surface's "
                     "edge) to move between items (hold to keep going), click the centre to choose, Back "
                     "to go back; right past the last item for Friends. In the game: the edges walk and "
                     "strafe, the centre fires, Play/Pause changes gun (hold it to pause), Back opens "
                     "doors. A game pad works too, and takes player 1 from the remote.");
#endif
                gevrSettingsSection(settings, GEVR_LSEC_LOOK, GEVR_SET_LAUNCHER);
            }
        }
#else
        if (sub == GEVR_LSUB_HANDS) {
            gevrSettingsSection(settings, GEVR_LSEC_HANDS, GEVR_SET_LAUNCHER);
            note("Gun fit: in the next level, with a gun in hand, the sticks move the gun on your hand; "
                 "A saves, B undoes. In single player, Menu + A starts and ends it during play.");
        } else if (sub == GEVR_LSUB_GESTURES) {
            // GEVR PC's grip gestures (its CONTROLS.md, vr450..vr453), Perfect Dark VR's hand reload
            note("Stereo. Squeeze the grip with the hand in place; anywhere else the grip aims as before.");
            gevrSettingsSection(settings, GEVR_LSEC_GESTURES, GEVR_SET_LAUNCHER);
        } else if (sub == GEVR_LSUB_THROWING) {
            note("Hold Grip on grenades, knives and mines, swing your arm and let go to throw. "
                 "Grip + Trigger cooks a grenade.");
            gevrSettingsSection(settings, GEVR_LSEC_THROWING, GEVR_SET_LAUNCHER);
        } else if (sub == GEVR_LSUB_LOOK) {
            gevrSettingsSection(settings, GEVR_LSEC_LOOK, GEVR_SET_LAUNCHER);
        } else {
            gevrHapticsPage(gold, good, bad);
        }
#endif
        break;
    case GEVR_LTAB_COMFORT_DISPLAY:
        if (sub == GEVR_LSUB_MR) {
            int mrIds[8];
            note("Window & Diorama (solo & spectators): hold both grips to move, rotate and scale; "
                 "right stick = table size; left stick = ceiling/view cut; A/X = cycle roof mode; B/Y = reset.");
            if (!settings.sectionRows(GEVR_LSEC_MR, GEVR_SET_LAUNCHER, mrIds, 8)) {
                ImGui::Spacing();
                note("Select Play mode: Diorama on Play > General to tune tabletop scale, table size and ceiling cutoff.");
            } else {
                gevrSettingsSection(settings, GEVR_LSEC_MR, GEVR_SET_LAUNCHER);
            }
            break;
        }
        if (sub == GEVR_LSUB_GRAPHICS) {
            // Refresh, SpaceWarp, Resolution, Anti-aliasing, Anisotropic and Texture
            // filtering, and a flat game's window (gevr_settings.c): a warned value reads
            // in the warning colour, its cost in the tooltip
            gevrSettingsSection(settings, GEVR_LSEC_GRAPHICS, GEVR_SET_LAUNCHER);
            // Refresh's own warning in full: Bean at more than the headset holds
            if (const char *slow = (gevrLauncherContext() & GEVR_CTX_VR) != 0 ? gevrRefreshWarning() : nullptr) {
                ImGui::PushStyleColor(ImGuiCol_Text, bad);
                ImGui::TextWrapped("%s.", slow);
                ImGui::PopStyleColor();
            }
            break;
        }
        if ((gevrLauncherContext() & GEVR_CTX_VR) != 0) {
            note("Both grips grab the screen; the right stick sets its distance and size. "
                 "Hold the left stick click to recentre it.");
        }
        gevrSettingsSection(settings, GEVR_LSEC_COMFORT_DISPLAY, GEVR_SET_LAUNCHER);
        break;
    case GEVR_LTAB_GAME:
        if (sub == GEVR_LSUB_GAME_RULES) {
            // Game rules GEVR PC changed (vr450.2, its CORPSEKEEP); off keeps the original game's rule
            note("Off keeps the original rules. Mines are solo; with ragdolls on, bodies stay in every mode. "
                 "Fast reinforcements works in co-op too, the host's.");
            gevrSettingsSection(settings, GEVR_LSEC_RULES, GEVR_SET_LAUNCHER);
            ImGui::Spacing();
            if (ImGui::Button("Original rules")) {
                VrAlly = 0;
                VrMinesStickToGuards = 0;
                VrBodiesStay = 0;
                VrRagdolls = VrDismemberment = 0;
                if (netIsActive()) gevrNetConfigSet(CFG_FAST_REINFORCEMENTS, 0);
                else VrFastReinforcements = 0;
                vrSettingsSave();
            }
        } else if (sub == GEVR_LSUB_ALLY) {
            // #194: Natalya as a companion (src/game/gevr_ally.c). The host's choice in co-op and Horde.
            note("GoldenEye solo, campaign co-op and Horde: one companion for the party. The host chooses; "
                 "changes apply from the next mission or Horde retry.");
            gevrSettingsSection(settings, GEVR_LSEC_ALLY, GEVR_SET_LAUNCHER);
        }
        // Cheats are GoldenEye's own Cheat Options page, the one cheat page (front.c gevrCheatRowsBuild)
        break;
    case GEVR_LTAB_MODS:
        if (sub == GEVR_LSUB_VISUALS) {
            gevrModsPage(now, gold, good, bad);
        } else {
            // the base ROM, changed at Add your ROM after a restart (v0.5.34's ROM details' Change...)
            if (gevrBaseRomRow(gold, "GoldenEye 007 (USA)", !netIsActive() && !s_modsView.busy && !s_modPicking)) {
                vr_log("options: base ROM: Change... (restarting at Add your ROM)");
                gevrRestartTo(GEVR_RESUME_ROM);
            }
            gevrCampaignRow(now, gold, bad);   // the campaign and its hack ROMs (docs/in-game-launcher.md)
            gevrHackLibrary(gold, good, bad);
        }
        break;
    }
}

struct GevrLauncherRunState {
    struct ImportResult { std::string summary; int filed = 0; int gotGe = 0; };
    ImGuiIO *ioPtr = nullptr;
    GLuint iconTex = 0, tex = 0, fbo = 0;
    std::string active, message;
    std::string footerNote;
    bool footerBad = false;
    RomInfo activeInfo;
    std::vector<RomInfo> others;
    bool pickerPending = false, wasPlayable = false;
    bool romError = false;
    GevrLauncherSession launcherSession;
    std::future<ImportResult> importJob;
    bool importSummaryShown = false;
    std::string pickOutcome;
    bool start = false;
    Uint32 last = 0;
    std::string appVersion;

    /*
     * Boot into the game (docs/in-game-launcher.md): the game starts at its own
     * front end. Only a first run without a good ROM opens this window first, the
     * one screen before the game (owner decision 5: Add your ROM). What it asked
     * besides (a crash report, a newer save elsewhere, a failed campaign) is the
     * game's now, in its panel at the title (gevrNoticesAtBoot). Called once the
     * ini is loaded. A join waiting (an invite, a link, the web page's ?join= or
     * ?watch=) is the game's online engine's, at the title (gevrOnlineFrontTick).
     */
    bool launcherWanted() {
#ifdef GEVR_PC
        if (sysArgCheck("--launcher")) return true;   // tools that drive the ROM screen
#endif
        if (gevrResumeIs(GEVR_RESUME_ROM)) return true;   // Options > Mods' Base ROM: Change...
        return active.empty() || !activeInfo.good;
    }

    /* what the launcher's run does for the game without it (init, step's first
     * frame, shutdown) */
    void bootStraight() {
        appVersion = gevrUpdaterStatus().installed;
        char localVerStr[32];
        snprintf(localVerStr, sizeof(localVerStr), "v%s (%.7s)", appVersion.c_str(), gevrBuildId);
        netSetLocalAppVersion(localVerStr);
        gevrUpdaterCommand("check");
        vr_apply_refresh_rate();
        gevrTexpackStartEarly();   // index the chosen pack while the game boots
        gevrBootChoiceRemember();
        gevrNoticesAtBoot(dataDir());
        vr_log("launcher: not needed, v%s build %s booting into the game (rom %s)", appVersion.c_str(), gevrBuildId,
               active.c_str());
    }

    void scan() {
        importSummaryShown = false;
        const bool hadRom = activeInfo.good;
        if (importJob.valid()) {
            if (importJob.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
            const ImportResult r = importJob.get();
            vr_log("launcher: ROM import sorted %d (%s)", r.filed, r.summary.c_str());
            if (!r.summary.empty()) {
                message = r.summary;
                romError = r.filed == 0 && r.summary.compare(0, 18, "No ROM this knows ") == 0;
                importSummaryShown = true;
                pickOutcome = r.summary;
            }
            if (!r.gotGe) {
                launcherSession.romSelectionFinished();
                pickerPending = false;
            }
        }
        if (pickerPending) {
            const std::string r = gevrTakePickResult();
            if (!r.empty()) {
                message = importSummaryShown ? message + " " + r : r;
                if (r.compare(0, 14, "Importing Bean") != 0 && r.compare(0, 22, "Applying the Community") != 0) {
                    pickOutcome = importSummaryShown ? pickOutcome + " " + r : r;
                }
                romError = (importSummaryShown && romError) || r.compare(0, 9, "Could not") == 0;
                launcherSession.romSelectionFinished();
                pickerPending = false;
            }
        }
        if (!importSummaryShown && gevrRomImportPending(dataDir().c_str())) {
            message = "Sorting the ROMs you chose...";
            romError = false;
            const std::string dir = dataDir();
            importJob = std::async(std::launch::async, [dir]() {
                ImportResult r;
                char summary[1024];
                r.filed = gevrRomImportRun(dir.c_str(), summary, (int)sizeof(summary), &r.gotGe);
                r.summary = summary;
                return r;
            });
            pickerPending = true;
            return;
        }
        {
            const std::string picked = dataDir() + "/picked.z64";
            struct stat st;
            if (stat(picked.c_str(), &st) == 0) {
                RomInfo r = probeRom(picked);
                launcherSession.romSelectionFinished();
                if (r.good && gevrRomImportReplace(picked.c_str(), (dataDir() + "/ge.z64").c_str())) {
                    if (!importSummaryShown) message = "ROM chosen.";
                    romError = false;
                    gevrCloudKick();
                    gevrSyncKick();
                    vr_log("launcher: picked ROM adopted");
                } else {
                    message = (importSummaryShown ? message + " " : std::string())
                        + (r.good ? "Could not replace the ROM in the data folder." :
                           "That file is not a GoldenEye 007 (USA) ROM: " + r.status + ".");
                    romError = true;
                    remove(picked.c_str());
                }
                pickerPending = false;
            }
        }
        active = activeRomPath();
        others = findRoms(active);
        if (active.empty()) {
            const std::string dir = dataDir() + "/";
            for (const RomInfo &r : others) {
                if (r.path.compare(0, dir.size(), dir) == 0 && r.path.find('/', dir.size()) == std::string::npos
                    && gevrFileReplace(r.path.c_str(), (dir + "ge.z64").c_str())) {   // over an empty ge.z64
                    message = "Found " + r.path.substr(dir.size()) + " - using it.";
                    romError = false;
                    gevrCloudKick();
                    gevrSyncKick();
                    launcherSession.romSelectionFinished();
                    vr_log("launcher: renamed %s to ge.z64", r.path.c_str());
                    active = activeRomPath();
                    others = findRoms(active);
                    break;
                }
            }
        }
        activeInfo = active.empty() ? RomInfo() : probeRom(active);
        if (pickerPending && !hadRom && activeInfo.good) {
            // copied in by hand while a picker was still to answer (the Quest 1's never did):
            // PLAY must not wait for it
            launcherSession.romSelectionFinished();
            pickerPending = false;
            message.clear();
        }
    }

    bool init() {
#ifdef GEVR_PC
        /* --boot-stage (straight into a level) and --no-launcher, for tests:
         * the ini as the launcher's first frame would load it, and no launcher */
        if (sysArgCheck("--no-launcher") || sysArgCheck("--boot-stage")) {
            gevrVrPumpBegin();
            gevrVrPumpEnd();
            gevrHackStoppedAtBoot();
            vr_log("launcher: skipped (command line)");
            return false;
        }
#endif
        scan();
        gevrVrPumpBegin();   // the ini, as the launcher's first frame would load it
        gevrVrPumpEnd();
        gevrHackStoppedAtBoot();   // a community hack that stopped: GoldenEye before anything picks a campaign
        if (!launcherWanted()) {
            bootStraight();
            return false;
        }
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGuiIO &io = ImGui::GetIO();
        ioPtr = &io;
        io.IniFilename = nullptr;
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
        io.BackendFlags |= ImGuiBackendFlags_HasGamepad;
        io.DisplaySize = ImVec2((float)kTexW, (float)kTexH);
        io.FontGlobalScale = 2.2f;
        io.MouseDrawCursor = false;  // the pointer's own spot is drawn in 3D (vr_pointer_draw)
        s_kbdLock = SDL_CreateMutex();
        SDL_StopTextInput();         // no keyboard until a text box asks for it
        SDL_AddEventWatch(keyboardWatch, nullptr);
        ImGui::StyleColorsDark();
        ImGuiStyle &style = ImGui::GetStyle();
        style.ScaleAllSizes(2.2f);
        style.WindowRounding = 0.0f;
#if defined(ANDROID) || defined(GEVR_GLES)
        ImGui_ImplOpenGL3_Init("#version 300 es");
#else
        ImGui_ImplOpenGL3_Init("#version 330");
#endif
#ifdef GEVR_FLAT
        flatLauncherInit(io);   // mouse, keyboard and pad in the window (PC, Android phone/tablet)
#endif

        if (const unsigned char *px = gevrLogoPixels()) {
            glGenTextures(1, &iconTex);
            glBindTexture(GL_TEXTURE_2D, iconTex);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kGevrLogoW, kGevrLogoH, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        }

        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kTexW + kGevrSidebarW, kTexH, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glGenFramebuffers(1, &fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);

        last = SDL_GetTicks();
        appVersion = gevrUpdaterStatus().installed;
        {
            char localVerStr[32];
            snprintf(localVerStr, sizeof(localVerStr), "v%s (%.7s)", appVersion.c_str(), gevrBuildId);
            netSetLocalAppVersion(localVerStr);
        }

        vr_log("launcher: open, v%s build %s (rom %s)", appVersion.c_str(), gevrBuildId,
               active.empty() ? "none" : active.c_str());

        gevrUpdaterCommand("check");
        return true;
    }

    bool step() {
        if (start) return false;
        ImGuiIO &io = *ioPtr;
        SDL_PumpEvents();

#ifdef GEVR_FLAT
        gevrVrPumpBegin();   // no headset: every frame is the launcher's (and loads the ini the first time)
        if (false) {
#else
        if (!gevrVrPumpBegin()) {
#endif
            // the Quest menu can suppress rendering without stopping XR
            SDL_Delay(5);
            return true;
        }

        Uint32 now = SDL_GetTicks();
#ifdef GEVR_FLAT
        // the same gesture on a pad: both sticks clicked; on the keyboard
        // Ctrl+Shift+D held (pc_launcher.cpp)
        launcherSession.updateDebugCombo(flatLauncherStickClick(0), flatLauncherStickClick(1));
#else
        launcherSession.updateDebugCombo(get_button_state(0, "thumbstick_click"),
                                         get_button_state(1, "thumbstick_click"));
#endif
        io.DeltaTime = (now > last) ? (now - last) / 1000.0f : 1.0f / 72.0f;
        last = now;
        // Look for a ROM about once a second while there is none or the file
        // picker is out (copied over USB, or picked).
        {
            static Uint32 lastScan = 0;
            if ((!activeInfo.good || pickerPending) && now - lastScan > 1000) {
                lastScan = now;
                scan();
            }
        }
        // Both grips: the screen is in your hands, as in game (port/src/input.c):
        // it follows them, and the right stick moves it nearer/farther
        // (up/down) and makes it bigger/smaller (left/right).
        const bool grabbing = get_button_state(0, "grip") && get_button_state(1, "grip");
        vr_screen_grab(grabbing ? 1 : 0);
        if (grabbing) {
            XrVector2f r = {0, 0};
            get_2d_input(1, "thumbstick", &r);
            const float dt = io.DeltaTime > 0.1f ? 0.1f : io.DeltaTime;
            const float dy = fabsf(r.y) > 0.2f ? r.y : 0.0f;
            const float dx = fabsf(r.x) > 0.2f ? r.x : 0.0f;
            if (dy != 0.0f || dx != 0.0f) {
                const float width = 2.0f * VrScreenDistance * tanf(VrScreenFov * 0.5f * 3.14159265f / 180.0f);
                float dist = VrScreenDistance + dy * 1.5f * dt;
                if (dist < VR_SCREEN_DISTANCE_MIN) dist = VR_SCREEN_DISTANCE_MIN;
                if (dist > VR_SCREEN_DISTANCE_MAX) dist = VR_SCREEN_DISTANCE_MAX;
                float fov = 2.0f * (float)atan((double)(width / (2.0f * dist))) * 180.0f / 3.14159265f;
                fov += dx * 25.0f * dt;
                if (fov < VR_SCREEN_FOV_MIN) fov = VR_SCREEN_FOV_MIN;
                if (fov > VR_SCREEN_FOV_MAX) fov = VR_SCREEN_FOV_MAX;
                vr_screen_resize(dist, fov);
            }
        }
        {
            // no stick navigation while the stick is resizing the screen
#ifdef GEVR_FLAT
            flatLauncherFeedInput(io);
#else
            if (!grabbing) feedGamepad(io);
#endif
            if (grabbing) {
                io.AddKeyEvent(ImGuiKey_GamepadDpadUp, false);
                io.AddKeyEvent(ImGuiKey_GamepadDpadDown, false);
                io.AddKeyEvent(ImGuiKey_GamepadDpadLeft, false);
                io.AddKeyEvent(ImGuiKey_GamepadDpadRight, false);
            }
            if (grabbing) feedPointer(io, false);
            feedKeyboard(io);
        }

        // the screen's 1280 pixels (no Friends panel before the game)
        const int canvasW = kTexW;
        io.DisplaySize = ImVec2((float)canvasW, (float)kTexH);
        vr_screen_set_width_scale(1.0f);
        ImGui_ImplOpenGL3_NewFrame();
        ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(ImVec2((float)kTexW, (float)kTexH));
        ImGui::Begin("##launcher", nullptr,
                     ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove
                     | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings
                     | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        const ImVec4 gold(0.88f, 0.69f, 0.25f, 1.0f);
        const ImVec4 good(0.5f, 0.9f, 0.5f, 1.0f);
        const ImVec4 bad(0.95f, 0.5f, 0.4f, 1.0f);

        // header: the logo left (the title in text without it), build stamp
        // and Quit stacked right
        const float headerY = ImGui::GetCursorPosY();
        const float headerH = ImGui::GetTextLineHeight() * 2.2f;
        if (iconTex) {
            ImGui::Image((ImTextureID)(intptr_t)iconTex, ImVec2(headerH * 3.0f, headerH));
        } else {
            ImGui::TextColored(ImVec4(1.0f, 0.84f, 0.47f, 1.0f), "GOLDENEYE VR");
        }
        {
            char build[128];
            if (!appVersion.empty()) {
                snprintf(build, sizeof(build), "v%s  Build %s", appVersion.c_str(), gevrBuildId);
            } else {
                snprintf(build, sizeof(build), "Build %s", gevrBuildId);
            }
            const float w = ImGui::CalcTextSize(build).x;
            const float padX = ImGui::GetStyle().FramePadding.x * 2.0f;
            const float quitW = ImGui::CalcTextSize("Quit").x + padX;
            const float right = ImGui::GetWindowWidth() - ImGui::GetStyle().WindowPadding.x;
            const float btnY = headerY + ImGui::GetTextLineHeight() + ImGui::GetStyle().ItemSpacing.y;
            ImGui::SetCursorPos(ImVec2(right - w, headerY));
            ImGui::TextDisabled("%s", build);
            ImGui::SetCursorPos(ImVec2(right - quitW, btnY));
            ImGui::PushStyleColor(ImGuiCol_Text, bad);
            if (ImGui::SmallButton("Quit")) {
                ImGui::OpenPopup("Quit GoldenEye VR?");
            }
            ImGui::PopStyleColor();
            if (ImGui::IsItemHovered()) gevrTooltip("Exit GoldenEye VR.");
        }
        if (gevrConfirmModal("Quit GoldenEye VR?", "Quit GoldenEye VR and close the app?", "Quit") == 1) {
            gevrQuitApp();
        }
        const float iconBottom = headerY + headerH + ImGui::GetStyle().ItemSpacing.y;
        if (ImGui::GetCursorPosY() < iconBottom) ImGui::SetCursorPosY(iconBottom);
        ImGui::Separator();

        // Add your ROM (owner decision 5): the one screen before the game, the
        // ROM box open; PLAY under it once the ROM is good
        const bool romReady = !active.empty() && activeInfo.good;
        ImGui::TextColored(gold, "ADD YOUR ROM");
        {
            gevrLauncherBeginRomDetails();
            if (active.empty()) {
                ImGui::TextColored(bad, "No ROM yet.");
                ImGui::SameLine();
#ifdef GEVR_FRAME
                // Lepton's /sdcard/Download is the Frame's own Downloads
                ImGui::TextWrapped("Put your GoldenEye 007 (USA) ROM in the Steam Frame's Downloads folder "
                                   "(any name), then choose it here.");
#elif defined(GEVR_TVOS)
                // no Files app: the picker takes it from a phone or computer (port/tvos/tvos_upload.mm)
                ImGui::TextWrapped("Choose your GoldenEye 007 (USA) ROM, then send it from a phone or "
                                   "computer on the same network.");
#elif defined(GEVR_IOS)
                ImGui::TextWrapped("Choose your GoldenEye 007 (USA) ROM, or put it in GoldenEye VR's "
                                   "folder in the Files app (any name).");
#elif defined(ANDROID)
                if (!gevrAndroidJava) {
                    // Vision Pro (Klepton): the app's folder in the Files app
                    ImGui::TextWrapped("Choose your GoldenEye 007 (USA) ROM, or put it in GoldenEye VR's "
                                       "android-files/files/data folder in the Files app (any name).");
                } else {
                    ImGui::TextWrapped("Choose your GoldenEye 007 (USA) ROM, or copy it over USB into "
                                       "%s (any name).", dataDirOverUsb().c_str());
                }
#elif defined(GEVR_WEB)
                ImGui::TextWrapped("Choose your GoldenEye 007 (USA) ROM.");
#else
                ImGui::TextWrapped("Choose your GoldenEye 007 (USA) ROM, or put it in %s (any name).", dataDir().c_str());
#endif
                ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
                ImGui::TextWrapped("%s: the other "
                                   "campaigns' ROMs, GoldenEye X, your GoldenEye XBLA copy (Bean) and the "
                                   "Community Edition updater each go where they belong.",
                                   gevrFileListAccess() != GEVR_STORAGE_NONE   // the game's own list takes one
                                       ? "One .zip of everything works too"
                                       : "Several files at once, or one .zip of everything, works too");
                ImGui::PopStyleColor();
                if (ImGui::Button("Choose ROM file...")) {
                    pickOutcome.clear();
                    pickerPending = gevrOpenRomPicker();
                    romError = !pickerPending;
                    if (romError) launcherSession.romSelectionFinished();
                    message = pickerPending ? "Pick the ROM in the window that opened." : "Could not open the file picker.";
                }
                ImGui::SameLine();
                if (ImGui::Button("Look again")) {
                    romError = false;
                    scan();
                    if (active.empty()) message = "Still no ROM in that folder.";
                }
            } else {
                ImGui::TextColored(activeInfo.good ? good : bad, "ROM: %s", activeInfo.status.c_str());
                ImGui::SameLine();
                if (ImGui::SmallButton("Change...")) {
                    pickOutcome.clear();
                    pickerPending = gevrOpenRomPicker();
                    romError = !pickerPending;
                    if (romError) launcherSession.romSelectionFinished();
                    message = pickerPending ? "Pick the ROM in the window that opened." : "Could not open the file picker.";
                }
                ImGui::TextDisabled("%s", active.c_str());
            }
            for (size_t i = 0; i < others.size() && i < 2; i++) {
                ImGui::PushID((int)i);
                if (ImGui::SmallButton("Use")) {
                    launcherSession.romSelectionFinished();
                    std::string dst = dataDir();
                    if (!dst.empty() && dst.back() != '/') dst += '/';
                    dst += "ge.z64";
                    if (copyFile(others[i].path, dst)) {
                        romError = false;
                        scan();
                        message = "ROM copied in.";
                    } else {
                        romError = true;
                        message = "Could not copy that ROM.";
                    }
                    ImGui::PopID();
                    break;
                }
                ImGui::SameLine();
                ImGui::TextDisabled("%s", romPlace(others[i].path).c_str());
                ImGui::PopID();
            }
            if (!message.empty()) ImGui::TextWrapped("%s", message.c_str());
            ImGui::EndChild();
        }
        {
            // a Bean import takes minutes
            const std::string bean = gevrBeanImportLine(now);
            if (!bean.empty()) ImGui::TextWrapped("%s", bean.c_str());
        }
        if (!romReady) {
            // or from the player's other devices, as v0.5.34's Play > Sync was here before a ROM:
            // Google Drive's sign-in (Apple: iCloud's choice too), then the restart whose sync
            // brings the ROM down; this screen finds it when it comes (gevrSyncTakeRomArrived)
            ImGui::Separator();
            bool restart = false;
#if defined(GEVR_IOS) && !defined(GEVR_HEADLESS)
            if (gevrCloudAvailable()) {
                char status[160];
                gevrCloudStatus(status, sizeof(status));
                const GevrSyncICloud icloud = { &VrICloudSync, &VrICloudPacks, [] {
                                                    gevrCloudSetOptions(VrICloudSync, VrICloudPacks);
                                                    vrSettingsSave();
                                                }, status };
                restart = gevrSyncRomBox(gold, bad, &icloud);
            } else
#endif
                restart = gevrSyncRomBox(gold, bad);
            if (restart) {
                vr_log("launcher: Google Drive linked: restarting to bring the ROM");
                gevrRestartTo(GEVR_RESUME_ROM);
            }
        }

        ImGui::Separator();
        {
            const ImVec2 size(-1, ImGui::GetFrameHeight() * 1.8f);
            ImGui::BeginDisabled(!romReady || pickerPending);
            if (ImGui::Button("PLAY", size) || (s_injectStart && romReady && !pickerPending)) start = true;
            // a ROM just in: A plays (the button that brought it is gone, and the focus fell on Quit)
            const bool playable = romReady && !pickerPending;
            if (playable && !wasPlayable) {
                ImGui::SetItemDefaultFocus();
                ImGui::SetKeyboardFocusHere(-1);
            }
            wasPlayable = playable;
            ImGui::EndDisabled();
            s_injectStart = false;
        }
        {
            // iCloud and the cross-platform sync: a ROM that came down is looked for again;
            // their notes on the line at the foot (a transfer's bar there too)
            static std::string s_cloudNote;
            static Uint32 s_cloudNoteUntil = 0;
            char cloud[512];
            if (gevrCloudTakeMessage(cloud, sizeof(cloud))) {
                s_cloudNote = cloud;
                s_cloudNoteUntil = SDL_GetTicks() + 8000;
                scan();
            }
            if (gevrSyncTakeMessage(cloud, sizeof(cloud))) {
                s_cloudNote = cloud;
                s_cloudNoteUntil = SDL_GetTicks() + 15000;
            }
            if (gevrSyncTakeRomArrived()) scan();
            if (!s_cloudNote.empty() && SDL_GetTicks() < s_cloudNoteUntil) footerNote = s_cloudNote;
        }
        float cloudDone = 0;
        char cloudLine[192];
        if (footerNote.empty() && (gevrCloudProgress(&cloudDone, cloudLine, sizeof(cloudLine)) ||
                                   gevrSyncProgress(&cloudDone, cloudLine, sizeof(cloudLine)))) {
            // a share not known yet (packing a pack, checking a ROM): the bar's own pulse
            ImGui::ProgressBar(cloudDone < 0 ? -1.0f * (float)ImGui::GetTime() : cloudDone,
                               ImVec2(-1, ImGui::GetTextLineHeight()), cloudLine);
        } else if (footerNote.empty()) {
#if defined(GEVR_TVOS)
            ImGui::TextDisabled("Use the remote, or a pad's stick and A.");
#elif defined(GEVR_MOBILE) || defined(GEVR_IOS)
            ImGui::TextDisabled("Tap, or use a pad's stick and A.");
#elif defined(GEVR_FLAT)
            ImGui::TextDisabled("Click, or use the arrows and Return, or a pad's stick and A.");
#else
            ImGui::TextDisabled("Point and pull the trigger, or use the stick and A.");
#endif
        } else {
            ImGui::PushStyleColor(ImGuiCol_Text, footerBad ? bad : ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
            gevrLauncherStatus(footerNote.c_str());
            ImGui::PopStyleColor();
            footerNote.clear();
        }
        gevrFileListDraw();
        ImGui::End();
#ifdef GEVR_FLAT
        flatLauncherDrawPointer();
#endif
        ImGui::Render();
        showKeyboard(io);

        GLint prevFbo = 0;
        glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glViewport(0, 0, canvasW, kTexH);
        glDisable(GL_SCISSOR_TEST);
        glClearColor(0.02f, 0.02f, 0.03f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)prevFbo);

        // Eye buffers black behind the screen, the launcher on the screen quad.
        if (vr_begin_eye_render()) {
            vr_pointer_draw();
            vr_end_eye_render();
        }
        vr_screen_set_visible(1);
        vr_screen_present_tex2d(tex, canvasW, kTexH);
#ifdef GEVR_PCVR
        gfx_pc_mirror_frame();   // the desktop mirror shows the launcher too
#endif
        gevrVrPumpEnd();
        return !start;
    }

    void shutdown() {
        vr_screen_set_width_scale(1.0f);   // the game's screen and the pause are 4:3 again
        vrSettingsSave();
        vr_apply_refresh_rate();
        vr_log("launcher: start (%s, snap %.0f, vignette %.2f)", VrPlayMode ? "stereo" : "screen",
               VrUseSnapTurn, VrComfortVignette);
        gevrTexpackStartEarly();   // index the chosen pack while the game boots
        gevrBootChoiceRemember();
        gevrNoticesAtBoot(dataDir());

#ifdef GEVR_FLAT
        flatLauncherShutdown();
#endif
        SDL_StopTextInput();
        SDL_DelEventWatch(keyboardWatch, nullptr);
        SDL_DestroyMutex(s_kbdLock);
        s_kbdLock = nullptr;
        s_kbdQueue.clear();
        ImGui_ImplOpenGL3_Shutdown();
        ImGui::DestroyContext();
        if (iconTex) glDeleteTextures(1, &iconTex);
        glDeleteFramebuffers(1, &fbo);
        glDeleteTextures(1, &tex);
    }
};

extern "C" void gevrLauncherRun(void)
{
    GevrLauncherRunState state;
    if (!state.init()) return;
    while (state.step()) {}
    state.shutdown();
}

/*
 * The title's notices (docs/in-game-launcher.md, the launcher frame deleted): what
 * the launcher asked before the game, now asked in the in-game panel over the
 * game's own menus. Raised at boot (a crash report to offer, a newer save on
 * another device, a campaign that would not load), from the briefing (a ghost-race
 * or speedrun run that would not count) or by Options' Send debug log; the title's
 * tick (gevrTitleNoticesTick) opens the panel for them, one at a time.
 */
enum {
    GEVR_NOTICE_REPORT = 1 << 0,     // the crash report offer, or a debug log asked for
    GEVR_NOTICE_SAVES = 1 << 1,      // the save check: a newer save elsewhere, or no answer
    GEVR_NOTICE_CAMPAIGN = 1 << 2,   // the chosen campaign failed to load (gevr_romload.c)
    GEVR_NOTICE_UNRANKED = 1 << 3,   // a run that won't count (the briefing's START)
    GEVR_NOTICE_HOUSE = 1 << 4,      // Your House's safety warning, before it is first played
    GEVR_NOTICE_HACK = 1 << 5,       // a community ROM hack stopped: back to GoldenEye (gevrHackStoppedAtBoot)
    GEVR_NOTICE_UPDATE = 1 << 6,     // the update check found a newer release (gevrUpdateOfferTick)
    GEVR_NOTICE_FILES = 1 << 7,      // the game's own file list for a FACE photo (gevrPhotoPickOpen)
};
static unsigned s_notices;
static bool s_houseButtonsLogged;     // the warning's buttons, said once (test_house_warning.py clicks them)
static bool s_noticeCrash;            // the report is the crash's (else a debug log)
static bool s_noticeOpened;           // the panel was opened for them
static std::string s_noticeCampaign;  // what failed
static gevrHackRun s_hackStopped;     // the community hack that stopped (GEVR_NOTICE_HACK)
static int s_unrankedGo;              // the briefing may start: 1 once, after Start anyway or Turn off

static unsigned gevrNoticeFirst() { return s_notices & (0u - s_notices); }

static void gevrNoticeRaise(unsigned which)
{
    s_notices |= which;
    vr_log("notice: %s", which == GEVR_NOTICE_REPORT ? (s_noticeCrash ? "crash report offer" : "debug log")
                         : which == GEVR_NOTICE_SAVES ? "your saves"
                         : which == GEVR_NOTICE_CAMPAIGN ? "the campaign failed"
                         : which == GEVR_NOTICE_HOUSE ? "your house's safety warning"
                         : which == GEVR_NOTICE_HACK ? "a community ROM hack stopped"
                         : which == GEVR_NOTICE_UPDATE ? "an update to offer"
                         : which == GEVR_NOTICE_FILES ? "a picture to choose"
                         : "this run won't count");
}

/* the save check begun at boot, answered at the title (gevrTitleNoticesTick): the
 * game runs meanwhile, as v0.5.34's launcher let the player go on */
static bool s_saveCheckRunning;

/* the boot's: the crash report offer, the failed campaign, the save check (asked
 * only when there's something to ask: a newer save, or no answer to try again) */
static void gevrNoticesAtBoot(const std::string &dir)
{
    if (gevrJavaString("reportStatus") == "offer") {
        s_noticeCrash = true;
        gevrNoticeRaise(GEVR_NOTICE_REPORT);
    }
    {
        const std::string failed = dir + "/" + GEVR_CAMPAIGN_FAILED_FILE;
        FILE *f = fopen(failed.c_str(), "rb");
        if (f) {
            char text[160] = {};
            fread(text, 1, sizeof(text) - 1, f);
            fclose(f);
            remove(failed.c_str());
            s_noticeCampaign = text;
            gevrNoticeRaise(GEVR_NOTICE_CAMPAIGN);
        }
    }
    if (gevrSyncSaveCheckNeeded()) {
        // never waited for here (a slow network, the web's one thread): the title polls it
        gevrSyncSaveCheckBegin();
        s_saveCheckRunning = true;
        vr_log("notice: checking your other devices' saves");
    }
}

/*
 * A community ROM hack that stopped (gevr_modpack.h GEVR_HACK_STOPPED_FILE): its "hack data: "
 * line ended the last session (gevrHackStopTick), the party's host ended it, or it crashed
 * (the crash reporter wrote the file). Before the campaign this boot plays is taken, it is
 * GoldenEye again if it still names that hack, and saved: only choosing the hack again brings it
 * back, so a broken hack never loops (owner, 2026-12-18). Then the notice says why, once.
 */
static void gevrHackStoppedAtBoot(void)
{
    gevrHackRun h;
    if (!gevrModHackStoppedRead(&h)) return;
    gevrModHackStoppedClear();
    const bool chosen = h.id[0] && (!strcmp(VrCampaignMod, h.id) || (VrCampaignModNextSet && !strcmp(VrCampaignModNext, h.id)));
    if (chosen) gevrCampaignChoose(GEVR_CAMPAIGN_GE, "");   // before the boot: this start's, saved
    vr_log("hack stop: %s stopped last run (%s)%s", h.name, h.reason,
           chosen ? "; the campaign is GoldenEye again (saved)" : "; it isn't the chosen campaign (GoldenEye was saved as it stopped)");
    s_hackStopped = h;
    gevrNoticeRaise(GEVR_NOTICE_HACK);
}

/*
 * A community hack's first "hack data: " line (gevr_modpack.c gevrModLogLine), or the host's
 * NET_DISCONNECT_HACK_DATA: the run ends through the game's own exits (Leave in a session, the
 * panel's Back to title otherwise), with the campaign GoldenEye from the next start, saved, and
 * the next boot says why (GEVR_HACK_STOPPED_FILE). The host tells its guests first. Once: a
 * second line, or one while the exit runs, changes nothing (gevrModHackStop asks once).
 */
static void gevrHackStopTick(void)
{
    static bool stopping;
    const int why = gevrModHackStop();
    if (!why || stopping) return;
    stopping = true;
    gevrHackRun h;
    gevrModHackRun(&h);
    vr_log("hack stop: %s (%s): %s; ending the %s, the campaign back to GoldenEye", h.name, h.source,
           why == 2 ? "the host ended the session" : "unsupported hack data", netIsActive() || why == 2 ? "session" : "run");
    gevrModHackStopWrite();
    /* GoldenEye from the next start, saved (this run keeps the cartridge it booted until it ends) */
    gevrCampaignChoose(GEVR_CAMPAIGN_GE, "");
    if (netIsActive() || why == 2) {   // a guest the host sent out is offline already: still Leave's way out
        if (netIsActive() && netIsHost()) netHostEndForHackData();   // every guest told why, then the host's own Leave
        gevrLeaveMatch();
    } else {
        gevrRestartToTitle();
    }
}

/* the save check's answer, polled at the title: a newer save, or none in the sync's
 * own time (8 s: Try again), is the notice; nothing newer is let go */
static void gevrSaveCheckTick()
{
    if (!s_saveCheckRunning) return;
    GevrSyncSaveCheck chk;
    const int st = gevrSyncSaveCheckPoll(&chk);
    if (st == GEVR_SAVECHECK_CHECKING) return;
    s_saveCheckRunning = false;
    if (st == GEVR_SAVECHECK_NEWER || st == GEVR_SAVECHECK_FAILED) gevrNoticeRaise(GEVR_NOTICE_SAVES);
    else gevrSyncSaveCheckDone();
}

/* a mission or a match begun while it still looked: played, as Play now was */
extern "C" void gevrSaveCheckLetGo(void)
{
    if (!s_saveCheckRunning) return;
    s_saveCheckRunning = false;
    gevrSyncSaveCheckDone();
    vr_log("notice: the save check let go (the game went on)");
}

/*
 * The update check's offer (owner, 2026-12-21: "pop a dialogue when the game first
 * launches ... they can hit okay to update or cancel to not"): the check begun at boot
 * (bootStraight, the launcher's init) answered "available" while the game is at the
 * title, the notice asks once a run: OK is Options' Update, Cancel lets it be until the
 * next start. A run Restart Game began (gevrResumeWhere) was asked already. Never in a
 * mission or a session: gevrTitleNoticesTick is the title's alone. While an update
 * waits the file select's Options has a dot (front.c, gevrUpdateWaiting). No updates
 * in the app on iOS (gevrUpdateLine).
 */
static void gevrUpdateLine(const ImVec4 &gold, const ImVec4 &good, const ImVec4 &bad, float right);
static bool s_updateOffered;      // the notice was raised this run (once, whatever the answer)
static bool s_updateStarted;      // its OK was pressed: the notice shows the update's progress
static std::string s_updateOffer; // the version it offered

/* the updater's status, polled at most twice a second (front.c asks every frame) */
static const UpdateStatus &gevrUpdatePolled()
{
    static UpdateStatus st;
    static Uint32 last;
    static bool polled;
    const Uint32 now = SDL_GetTicks();
    if (!polled || now - last > 500) {
        polled = true;
        last = now;
        st = gevrUpdaterStatus();
    }
    return st;
}

/* front.c's Options dot: a newer release offered, or on its way in */
extern "C" int gevrUpdateWaiting(void)
{
#ifdef GEVR_IOS
    return 0;
#else
    const std::string &s = gevrUpdatePolled().state;
    return s == "available" || s == "downloading" || s == "permission" || s == "installing";
#endif
}

/* the title's (gevrTitleNoticesTick): the check's "available", asked once a run */
static void gevrUpdateOfferTick()
{
#ifndef GEVR_IOS
    if (s_updateOffered) return;
    const UpdateStatus &u = gevrUpdatePolled();
    if (u.state != "available") return;
    s_updateOffered = true;
    if (gevrResumeWhere()[0]) {
        vr_log("notice: update v%s not asked (a restarted run)", u.offered.c_str());
        return;
    }
    s_updateOffer = u.offered;
    s_updateStarted = false;
    gevrNoticeRaise(GEVR_NOTICE_UPDATE);
#endif
}

/*
 * What the game starts with (v0.5.34's START summary, the old first page's "Mods...
 * (Bean on)" and "Cheats... (3 on)" before it): the chosen campaign's, not the last
 * run's: a hack turns GoldenEye X off (gevr_romload.c), and Bean, HD packs and Oddjob's
 * hat are fitted to GoldenEye's own models, which only Mirror Mode keeps (gevr_bean.c,
 * gfx_pc.cpp, gevr_oddjobhat.c). Cheats count as the old page did: the gun size, Unlock
 * all, and the ticked cheats with GoldenEye's campaign only. "" with none of them.
 */
static std::string gevrStartsWith(int campaign, bool hack)
{
    std::string parts;
    int cheats = (VrGunSizeCheat ? 1 : 0) + (VrUnlockAll ? 1 : 0);
    const bool retailArt = !hack && gevrCampaignRetailArt(campaign);
    for (int b = 0; b < 64 && campaign == GEVR_CAMPAIGN_GE; b++) cheats += (int)((VrCheatMask >> b) & 1ULL);
    if (retailArt && gevrBeanIsEnabled()) parts = "Bean";
    else if (retailArt && g_ActiveExtTexPack[0]) parts = "HD";
    if (!hack && VrGexGuns && campaign == GEVR_CAMPAIGN_GE) parts += parts.empty() ? "GE-X" : ", GE-X";
    if (retailArt && VrOddjobHat && gevrHatAvailable()) parts += parts.empty() ? "Oddjob's hat" : ", Oddjob's hat";
    if (cheats) parts += (parts.empty() ? "" : ", ") + std::to_string(cheats) + (cheats == 1 ? " cheat" : " cheats");
    return parts;
}

/* the file select's line under the folders (front.c), where the player looks before
 * playing: the save check while it looks, else what the game starts with */
extern "C" const char *gevrTitleInfoLine(void)
{
    static std::string s_line, s_said;
    if (s_saveCheckRunning) {
        s_line = "Checking your other devices' saves...";
    } else {
        // a campaign chosen for the next start (Options' Restart now) says so, led by its
        // name (a mod campaign's title); a mod campaign playing leads with its title too
        const int campaign = gevrCampaignChosen();
        const char *mod = gevrCampaignModChosen();
        const bool next = campaign != VrCampaign || strcmp(mod, VrCampaignMod) != 0;
        std::string parts = gevrStartsWith(campaign, mod[0] != 0);
        std::string lead;
        if (mod[0]) {
            const LauncherModCampaign *m = gevrLauncherModCampaign(mod);
            const gevrModInfo *playing = gevrModActive();
            lead = m ? m->title : playing && !strcmp(playing->m.id, mod) ? playing->m.title : mod;
        } else if (next) {
            lead = gevrCampaignTitle(campaign);
        }
        if (!lead.empty()) parts = parts.empty() ? lead : lead + ", " + parts;
        s_line = parts.empty() ? "" : (next ? "Next start: " : "Starts with: ") + parts;
    }
    if (s_said != s_line) {
        s_said = s_line;
        vr_log("title: info line \"%s\"", s_line.c_str());
    }
    return s_line.c_str();
}

extern "C" int gevrTitleNoticePending(void) { return s_notices != 0; }

/* the title's every frame: the panel opened for a notice; closed (Resume, B) the
 * notice is let go as its Back would */
#if (defined(ANDROID) && !defined(GEVR_MOBILE)) || defined(GEVR_PCVR) || defined(GEVR_FLAT)   /* input.c's panel */
extern "C" void gevrNativePauseOpenPanel(void);
extern "C" int gevrNativePauseOpen(void);
extern "C" int gevrPanelIsOpen(void);
#else
static void gevrNativePauseOpenPanel(void) {}
static int gevrNativePauseOpen(void) { return 1; }   /* no panel: nothing asks */
static int gevrPanelIsOpen(void) { return 1; }
#endif
static void gevrHouseDecline(const char *how);
static void gevrPhotoFilesClosed();
extern "C" void gevrTitleNoticesTick(void)
{
    gevrSaveCheckTick();
    gevrUpdateOfferTick();
    const bool open = gevrNativePauseOpen() != 0;
    if (s_noticeOpened && !open) {   // closed without an answer
        s_noticeOpened = false;
        const unsigned first = gevrNoticeFirst();
        if (first == GEVR_NOTICE_SAVES) gevrSyncSaveCheckDone();   // Keep this one
        if (first == GEVR_NOTICE_HOUSE) gevrHouseDecline("closed unanswered");   // Not now
        if (first == GEVR_NOTICE_FILES) gevrPhotoFilesClosed();   // no picture
        s_notices &= ~first;
        vr_log("notice: closed");
    }
    if (s_notices && !open) {
        s_noticeOpened = true;
        gevrNativePauseOpenPanel();
    }
}

/* front.c, the briefing's START in a solo mission: 0 start now; 1 asked (the panel
 * opened with the question), the briefing waits for gevrUnrankedGo */
extern "C" int gevrUnrankedAsk(void)
{
    if (!(VrGhostRace || VrSpeedrunTimer) || netIsActive() || gevrUnrankedOn().empty()) return 0;
    gevrNoticeRaise(GEVR_NOTICE_UNRANKED);
    return 1;
}
extern "C" int gevrUnrankedGo(void)
{
    const int go = s_unrankedGo;
    s_unrankedGo = 0;
    return go;
}

/*
 * Your House's safety warning (docs/house-mixed-reality.md, safety): the first time YOUR HOUSE
 * is turned on (the Horde lobby's row, mpmenu.c), and again after Options > Mixed reality's
 * Safety warning is turned back on. The guards run through your real rooms with the boundary
 * off; I understand turns it on and never asks again, Not now (or leaving it unanswered)
 * leaves it off. 1: asked (YOUR HOUSE waits for the answer).
 */
extern "C" int gevrHouseWarnAsk(void)
{
    if (VrHouseWarned) return 0;
    s_houseButtonsLogged = false;
    gevrNoticeRaise(GEVR_NOTICE_HOUSE);
    s_noticeOpened = true;
    gevrNativePauseOpenPanel();
    return 1;
}
/* the online pause (vr_pause_menu.cpp): only these notices are asked in a session */
extern "C" int gevrSessionNoticePending(void) { return (s_notices & (GEVR_NOTICE_HOUSE | GEVR_NOTICE_FILES)) != 0; }

/*
 * A photo's picture on a Quest 1 or in PC VR (gevrPhotoPickOpen, gevr_file_list_ui.h): the game draws the
 * FACE page itself, so the list comes up in the panel over it, as a notice does. The panel
 * closed with the list still up (Menu) is a cancel.
 */
#ifdef GEVR_FILE_LIST
static void gevrPhotoFilesAsk()
{
    gevrNoticeRaise(GEVR_NOTICE_FILES);
    s_noticeOpened = true;
    gevrNativePauseOpenPanel();
}
#endif
static void gevrPhotoFilesClosed()
{
#ifdef GEVR_FILE_LIST
    if (!s_fileList.up()) return;
    s_fileList.wantOpen = s_fileList.shown = false;
    s_photoState = -1;
#endif
}

/* Not now: YOUR HOUSE stays off (it was never turned on before the answer) */
static void gevrHouseDecline(const char *how)
{
    if (netIsActive() && gevrNetConfigGet(CFG_HORDE_HOUSE)) gevrNetConfigSet(CFG_HORDE_HOUSE, 0);
    VrHordeHouse = 0;
    vrSettingsSave();
    vr_log("house: the safety warning %s; Your House off", how);
}

/* In a session (the Horde lobby, gevrTitleNoticesTick being the title's alone): the panel
 * opened for the warning and closed without an answer (Resume, B, Menu) is its Not now
 * (a photo's file list: no picture).
 * Left asked, the online pause showed the warning in place of itself every time it opened
 * (review, 2026-12-10). */
static void gevrSessionNoticeTick()
{
    if (!s_noticeOpened || gevrPanelIsOpen()) return;
    s_noticeOpened = false;
    if (s_notices & GEVR_NOTICE_FILES) gevrPhotoFilesClosed();
    s_notices &= ~GEVR_NOTICE_FILES;
    if (!(s_notices & GEVR_NOTICE_HOUSE)) return;
    s_notices &= ~GEVR_NOTICE_HOUSE;
    gevrHouseDecline("closed unanswered");
}

/* Options' Send debug log */
static void gevrDebugLogAsk() { s_noticeCrash = false; gevrNoticeRaise(GEVR_NOTICE_REPORT); }

/* the first notice, in the panel (gevr_panel_ui.h drawNotice): 1 still up, 0 answered */
extern "C" int gevrTitleNoticeDraw(void)
{
    const ImVec4 gold(0.88f, 0.69f, 0.25f, 1.0f), good(0.5f, 0.9f, 0.5f, 1.0f), bad(0.95f, 0.5f, 0.4f, 1.0f);
    const unsigned first = gevrNoticeFirst();
    bool done = false;
    const float labelW = std::max({ImGui::CalcTextSize("Turn off and start").x, ImGui::CalcTextSize("Keep this one").x,
                                   ImGui::CalcTextSize("Start anyway").x});
    const ImVec2 size(labelW + ImGui::GetStyle().FramePadding.x * 2.0f + ImGui::GetFontSize(), ImGui::GetFrameHeight() * 1.4f);
    ImGui::PushTextWrapPos(ImGui::GetContentRegionAvail().x);
    if (first == GEVR_NOTICE_REPORT) {
        bool open = true;
        gevrReportPage(open, s_noticeCrash, gold, good, bad);
        done = !open;
    } else if (first == GEVR_NOTICE_SAVES) {
        /*
         * The save check (gevr_sync.h, docs/cloud-sync.md): a save another device
         * wrote hasn't come down yet (owner, 2026-11-25: "maybe they want that
         * save... and then it makes another save"). Use it restarts, so the game
         * reads it from the start.
         */
        ImGui::TextColored(gold, "YOUR SAVES");
        GevrSyncSaveCheck chk;
        const int st = gevrSyncSaveCheckPoll(&chk);
        if (st == GEVR_SAVECHECK_CHECKING) {
            ImGui::TextUnformatted("Checking your other devices' saves...");
            ImGui::ProgressBar(-1.0f * (float)ImGui::GetTime(), ImVec2(-1, ImGui::GetTextLineHeight()), "");
            if (ImGui::Button("Play now", size)) { gevrSyncSaveCheckDone(); done = true; }
        } else if (st == GEVR_SAVECHECK_NEWER) {
            ImGui::TextWrapped("Your save from %s is newer (%s).", chk.from, chk.when);
            ImGui::TextDisabled("Use it to carry on from there; this device's save is kept aside and the game "
                                "restarts with it. Keep this one plays it as it is.");
            if (ImGui::Button("Use it", size)) {
                gevrSyncSaveCheckUse();
                vr_log("notice: the newer save used; restarting");
                gevrRestartTo(GEVR_RESUME_TITLE);
                done = true;
            }
            ImGui::SameLine();
            if (ImGui::Button("Keep this one", size)) { gevrSyncSaveCheckDone(); done = true; }
        } else if (st == GEVR_SAVECHECK_FAILED) {
            ImGui::TextWrapped("Couldn't check your other devices for a newer save.");
            if (ImGui::Button("Play anyway", size)) { gevrSyncSaveCheckDone(); done = true; }
            ImGui::SameLine();
            if (ImGui::Button("Try again", size)) gevrSyncSaveCheckBegin();
        } else {   // nothing newer after all
            gevrSyncSaveCheckDone();
            done = true;
        }
    } else if (first == GEVR_NOTICE_CAMPAIGN) {
        ImGui::TextColored(bad, "THE CAMPAIGN DID NOT LOAD");
        ImGui::TextWrapped("%s", s_noticeCampaign.c_str());
        ImGui::TextDisabled("GoldenEye 007 is loaded instead. Options > Mods chooses the campaign.");
        if (ImGui::Button("OK", size)) done = true;
    } else if (first == GEVR_NOTICE_UNRANKED) {
        /*
         * The ghost boards and their races rank only the original rules (gevr_ghost.h
         * GEVR_GHF_UNRANKED): a run with teleport movement, force pull, the AI ally or a
         * changed movement speed is kept but never ranked, nor takes a ranked best's place
         * (owner, 2026-11-22: "it really shouldn't let them start the game ... a warning
         * saying ... it's not going to count").
         */
        const std::string on = gevrUnrankedOn();
        ImGui::TextColored(gold, "THIS RUN WON'T COUNT");
        ImGui::TextWrapped("%s %s on. Ghost race and the speedrun timer rank only the original rules, "
                           "so this run won't count.", on.c_str(), on.find(',') != std::string::npos ? "are" : "is");
        ImGui::TextDisabled("It is still kept, but never replaces a ranked best or goes on the ghost boards.");
        if (ImGui::Button("Turn off and start", size)) {
            VrTeleport = 0;
            VrForcePull = 0;
            VrAlly = 0;
            VrMovementSpeed = 0;   /* net_rules.h NET_MOVE_NORMAL */
            vrSettingsSave();
            s_unrankedGo = 1;
            done = true;
        }
        ImGui::SameLine();
        if (ImGui::Button("Start anyway", size)) { s_unrankedGo = 1; done = true; }
        ImGui::SameLine();
        if (ImGui::Button("Back", size)) done = true;
    } else if (first == GEVR_NOTICE_HOUSE) {
        ImGui::TextColored(gold, "YOUR HOUSE: BEFORE YOU PLAY");
        ImGui::TextWrapped("GoldenEye's guards come into your real home. You walk and duck through your own rooms "
                           "with the headset's boundary off, so:");
        // BulletText does not wrap: a bullet, then wrapped text beside it
        for (const char *line : { "Clear the floor: toys, cables, bags. Close doors to rooms you won't play in.",
                                  "Keep pets and people out of the rooms while you play.",
                                  "Walk, never run. Stairs and steps down glow amber ahead of your feet when the room "
                                  "scan has a mesh; take them slowly, or not at all.",
                                  "Take the headset off whenever you are unsure where you are." }) {
            ImGui::Bullet();
            ImGui::TextWrapped("%s", line);
        }
        ImGui::TextDisabled("Options > Comfort & display > Mixed reality shows this again and scans the house again.");
        const bool understood = ImGui::Button("I understand", size);
        const ImVec2 ua = ImGui::GetItemRectMin(), ub = ImGui::GetItemRectMax();
        if (understood) {
            VrHouseWarned = 1;
            /* read: YOUR HOUSE on now, as the row asked */
            if (netIsActive()) gevrNetConfigSet(CFG_HORDE_HOUSE, 1);
            else VrHordeHouse = 1;
            vrSettingsSave();
            vr_log("house: the safety warning accepted; Your House %s", gevrNetConfigGet(CFG_HORDE_HOUSE) || VrHordeHouse ? "on" : "off");
            done = true;
        }
        ImGui::SameLine();
        const bool notNow = ImGui::Button("Not now", size);
        if (!s_houseButtonsLogged) {
            const ImVec2 na = ImGui::GetItemRectMin(), nb = ImGui::GetItemRectMax();
            vr_log("house: the safety warning's buttons at %.0f %.0f and %.0f %.0f", 0.5f * (ua.x + ub.x),
                   0.5f * (ua.y + ub.y), 0.5f * (na.x + nb.x), 0.5f * (na.y + nb.y));
            s_houseButtonsLogged = true;
        }
        if (notNow) {
            gevrHouseDecline("declined");
            done = true;
        }
    } else if (first == GEVR_NOTICE_HACK) {
        /* a community ROM hack stopped (gevrHackStoppedAtBoot): what happened, and what the player can do */
        const gevrHackRun &h = s_hackStopped;
        ImGui::TextColored(gold, "BACK TO GOLDENEYE");
        if (!strcmp(h.reason, "crash"))
            ImGui::TextWrapped("GoldenEye VR stopped while playing the community ROM hack %s, so this start plays "
                               "standard GoldenEye. Crashes in community hacks aren't sent automatically.", h.name);
        else if (!strcmp(h.reason, "host"))
            ImGui::TextWrapped("The host's community ROM hack %s ran into something GoldenEye VR doesn't support, so "
                               "the session ended and the game went back to standard GoldenEye.", h.name);
        else
            ImGui::TextWrapped("The community ROM hack %s ran into something GoldenEye VR doesn't support, so the "
                               "game went back to standard GoldenEye.", h.name);
        ImGui::TextDisabled("To play it again, choose it under Options > Mods > Campaigns.");
        gevrHackHelp(std::string("Community ROM hack ") + h.name + " stopped (" + h.reason + (h.line[0] ? ": " : "")
                         + h.line + "); " + (h.source[0] ? h.source : "unknown source") + ", cartridge "
                         + (h.hash[0] ? h.hash : "unknown"),
                     gold, good, bad);
        ImGui::Spacing();
        if (ImGui::Button("OK", size)) {
            s_hackSave = GevrHackSave();
            done = true;
        }
    } else if (first == GEVR_NOTICE_FILES) {
        ImGui::TextColored(gold, "YOUR FACE");
        gevrFileListDraw();
        done = !gevrFileListUp();
    } else if (first == GEVR_NOTICE_UPDATE) {
        /* the update check's offer (gevrUpdateOfferTick): OK is Options' Update, Cancel waits for the next start */
        ImGui::TextColored(gold, "UPDATE AVAILABLE");
        if (!s_updateStarted) {
            const UpdateStatus &u = gevrUpdatePolled();
            ImGui::TextWrapped("GoldenEye VR v%s is out (this is v%s). Update now?", s_updateOffer.c_str(),
                               u.installed.c_str());
            if (!u.message.empty()) ImGui::TextDisabled("%s", u.message.c_str());
#ifdef ANDROID
            ImGui::TextDisabled("OK downloads it, then asks you to confirm the install. "
                                "Cancel asks again next start; Options updates any time.");
#else
            ImGui::TextDisabled("OK downloads and installs it, then the game restarts. "
                                "Cancel asks again next start; Options updates any time.");
#endif
            if (ImGui::Button("OK", size)) {
                gevrUpdaterCommand("update");
                s_updateStarted = true;
                vr_log("notice: update v%s accepted", s_updateOffer.c_str());
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel", size)) {
                vr_log("notice: update v%s declined", s_updateOffer.c_str());
                done = true;
            }
        } else {
            /* the update under way: the Options line (progress, Cancel, Retry), Close leaves it running */
            gevrUpdateLine(gold, good, bad, ImGui::GetWindowContentRegionMax().x);
            ImGui::TextDisabled("Close keeps it going; Options shows how it's doing.");
            if (ImGui::Button("Close", size)) done = true;
        }
    } else {
        done = true;
    }
    ImGui::PopTextWrapPos();
    if (!done) return 1;
    vr_log("notice: answered");
    s_notices &= ~first;
    if (!s_notices) s_noticeOpened = false;
    return s_notices ? 1 : 0;
}

/* the updater's line (the launcher's, under its START): only when there's something to say.
 * right: where it stops (Send debug log beside it); a longer note ends in "...", whole on hover */
static void gevrUpdateLine(const ImVec4 &gold, const ImVec4 &good, const ImVec4 &bad, float right)
{
#ifndef GEVR_IOS   // an iPhone or iPad app cannot replace itself
    auto text = [right](const ImVec4 &colour, const std::string &note) {
        const float room = right - ImGui::GetCursorPosX();
        std::string shown = note;
        if (ImGui::CalcTextSize(shown.c_str()).x > room) {
            while (!shown.empty() && ImGui::CalcTextSize((shown + "...").c_str()).x > room) shown.pop_back();
            shown += "...";
        }
        ImGui::TextColored(colour, "%s", shown.c_str());
        if (shown != note && ImGui::IsItemHovered()) gevrTooltip(note.c_str());
    };
    static Uint32 lastPoll;
    static UpdateStatus upd;
    const Uint32 now = SDL_GetTicks();
    if (!lastPoll || now - lastPoll > 250) {
        lastPoll = now;
        upd = gevrUpdaterStatus();
    }
    if (upd.state == "available") {
        ImGui::TextColored(gold, "Update available: v%s", upd.offered.c_str());
        ImGui::SameLine();
        if (ImGui::SmallButton("Update")) gevrUpdaterCommand("update");
        if (!upd.message.empty()) {
            ImGui::SameLine();
            text(ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled), upd.message);
        }
    } else if (upd.state == "downloading") {
        if (ImGui::SmallButton("Cancel##update")) gevrUpdaterCommand("cancel");
        ImGui::SameLine();
        if (upd.progress >= 0) ImGui::TextColored(gold, "Downloading v%s... %d%%", upd.offered.c_str(), upd.progress);
        else ImGui::TextColored(gold, "Downloading v%s...", upd.offered.c_str());
    } else if (upd.state == "permission" || upd.state == "installing") {
        if (ImGui::SmallButton("Cancel##update")) gevrUpdaterCommand("cancel");
        ImGui::SameLine();
        text(gold, upd.message);
    } else if (upd.state == "error") {
        if (ImGui::SmallButton("Retry##update")) gevrUpdaterCommand("retry");
        ImGui::SameLine();
        text(bad, upd.message);
    } else if (!upd.message.empty()) {
        text(good, upd.message);   // "Updated to v0.1.13."
    }
#else
    (void)gold; (void)good; (void)bad; (void)right;
#endif
}

/*
 * Options (docs/in-game-launcher.md): every setting, as the launcher's tabs
 * (gevr_launcher_ui.h) but Online, in the in-game panel opened from the file
 * select (vr_pause_menu.cpp, gevr_panel_ui.h). footerH: the room the caller
 * keeps under the pages.
 */
void gevrOptionsDraw(float footerH)
{
    static GevrLauncherTabs tabs;
    const ImVec4 gold(0.88f, 0.69f, 0.25f, 1.0f);
    const ImVec4 good(0.5f, 0.9f, 0.5f, 1.0f);
    const ImVec4 bad(0.95f, 0.5f, 0.4f, 1.0f);
    // a choice only a fresh boot applies: Restart Game, back here (gevr_resume.h)
    // A failed pack boot falls back to the actual running campaign.
    if (!VrCampaignMod[0]) s_bootChoice.mod.clear();
    const bool restart = gevrBootChoiceNow() != s_bootChoice || s_modsView.updatedActive;
    // the bottom row: the updater's line and Send debug log; Restart Game's above it
    const float row = ImGui::GetFrameHeightWithSpacing() + ImGui::GetStyle().ItemSpacing.y;
    const float bar = row + (restart ? row : 0.0f);
    gevrLauncherTabRows(tabs, [&](int tab, int sub) {
        gevrLauncherBeginPage("options-page", footerH + bar);
        gevrOptionsPage(tab, sub, SDL_GetTicks(), gold, good, bad);
        ImGui::EndChild();
    }, 0, GEVR_LTAB_ONLINE);
#ifdef GEVR_FLAT
    if (tabs.top != GEVR_LTAB_CONTROLS) inputSetBindingCapture(0);
#endif
    if (restart) {
#ifdef GEVR_IOS
        // an iOS app cannot start itself again: it closes, and opens on Options
        const char *label = "Close to apply", *what = "Applies when the game opens again.";
#else
        const char *label = "Restart now", *what = "Applies when the game restarts.";
#endif
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(gold, "%s", s_modsView.busy ? "Wait for installation to finish." : what);
        ImGui::SameLine();
        ImGui::BeginDisabled(s_modsView.busy || s_modPicking);
        if (ImGui::Button(label)) {
            vrSettingsSave();
            gevrRestartTo(GEVR_RESUME_OPTIONS);
        }
        ImGui::EndDisabled();
    }
    {
        // the launcher's update line, and its Send debug log (both its, until the frame went)
        const ImGuiStyle &st = ImGui::GetStyle();
        const float debugW = ImGui::CalcTextSize("Send debug log").x + st.FramePadding.x * 2.0f;
        const float y = ImGui::GetCursorPosY();
        const float debugX = ImGui::GetWindowContentRegionMax().x - debugW;
        gevrUpdateLine(gold, good, bad, debugX - st.ItemSpacing.x);
        ImGui::SetCursorPos(ImVec2(debugX, y));
        if (ImGui::SmallButton("Send debug log")) gevrDebugLogAsk();
    }
    gevrFileListDraw();
}

/*
 * Controls > Spectating (docs/spectator.md): how a match is watched with what is in
 * hand here. A flat game lists its keys and pad buttons as bound now (the Keyboard &
 * mouse and Gamepad pages rebind them, under "Watching a match"); a headset its Touch
 * controllers' gestures.
 */
/* a row of the table: what, then how at the table and how in a player's eyes */
static void gevrSpectateRow(const char *what, const char *table, const char *eyes)
{
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::TextUnformatted(what);
    ImGui::TableNextColumn();
    ImGui::TextWrapped("%s", table);
    ImGui::TableNextColumn();
    ImGui::TextWrapped("%s", eyes);
}

static void gevrSpectateControlsPage(const ImVec4 &gold)
{
    ImGui::TextWrapped("Spectate a game from Online > Join or a play.goldeneyevr.com/?watch= link. You start "
                       "at the Diorama: the whole arena, roofs cut away.");
    ImGui::Spacing();
#ifdef GEVR_FLAT
    auto bound = [](unsigned ck, int pad) -> std::string {
        std::string s;
        for (int slot = 0; slot < 2; slot++) {
            const unsigned vk = inputGetClassBind(0, ck, pad, slot);
            if (!vk) continue;
            if (!s.empty()) s += ", ";
            s += inputGetKeyDisplayName((int)vk);
        }
        return s.empty() ? std::string("-") : s;
    };
    const std::string kNext = bound(GEVR_CK_SPEC_NEXT, 0) + " / " + bound(GEVR_CK_SPEC_PREV, 0);
    const std::string pNext = bound(GEVR_CK_SPEC_NEXT, 1) + " / " + bound(GEVR_CK_SPEC_PREV, 1);
    const std::string kFollow = "click them (or their row), " + kNext;
    const std::string pFollow = pNext + ", then " + bound(GEVR_CK_SPEC_SELECT, 1);
    const std::string kEyes = "click them again, " + bound(GEVR_CK_SPEC_VIEW, 0);
    const std::string pEyes = bound(GEVR_CK_SPEC_SELECT, 1) + " on the one followed, " + bound(GEVR_CK_SPEC_VIEW, 1);
    const std::string kBack = "right click, " + bound(GEVR_CK_SPEC_BACK, 0);
    const std::string pBack = bound(GEVR_CK_SPEC_BACK, 1) + ", " + bound(GEVR_CK_SPEC_VIEW, 1);
    gevrSectionHeader(gold, "WATCHING A MATCH");
    if (ImGui::BeginTable("##spec-flat", 3, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg)) {
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthStretch, 0.30f);
        ImGui::TableSetupColumn("Keyboard & mouse", ImGuiTableColumnFlags_WidthStretch, 0.38f);
        ImGui::TableSetupColumn("Gamepad", ImGuiTableColumnFlags_WidthStretch, 0.32f);
        ImGui::TableHeadersRow();
        gevrSpectateRow("Follow a player", kFollow.c_str(), pFollow.c_str());
        gevrSpectateRow("Into their eyes", kEyes.c_str(), pEyes.c_str());
        gevrSpectateRow("Next / previous", (kNext + "; in their eyes, a click").c_str(), pNext.c_str());
        gevrSpectateRow("Back out a step", kBack.c_str(), pBack.c_str());
        gevrSpectateRow("Orbit, tilt, pan", "right drag, look keys; walk keys", "right stick; left stick");
        gevrSpectateRow("Zoom", "mouse wheel", "triggers");
        /* one row for both: a row more scrolled the page */
        gevrSpectateRow("Clean HUD; floor", (bound(GEVR_CK_SPEC_HUD, 0) + "; " + bound(GEVR_CK_SPEC_FLOOR, 0)).c_str(),
                        (bound(GEVR_CK_SPEC_HUD, 1) + "; " + bound(GEVR_CK_SPEC_FLOOR, 1)).c_str());
        ImGui::EndTable();
    }
    ImGui::TextDisabled("Rebind them on Keyboard & mouse and Gamepad, under \"Watching a match\".");
#else
    gevrSectionHeader(gold, "WATCHING A MATCH");
    if (ImGui::BeginTable("##spec-vr", 3, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg)) {
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthStretch, 0.30f);
        ImGui::TableSetupColumn("At the table", ImGuiTableColumnFlags_WidthStretch, 0.44f);
        ImGui::TableSetupColumn("In their eyes", ImGuiTableColumnFlags_WidthStretch, 0.26f);
        ImGui::TableHeadersRow();
        gevrSpectateRow("Follow a player", "point at them, trigger: their card", "");
        gevrSpectateRow("Into their eyes", "point, grip, pull toward you; X", "");
        gevrSpectateRow("Play next round", "Menu: PLAY NEXT ROUND", "Menu: PLAY NEXT ROUND");
        gevrSpectateRow("Next / previous", "A / B", "A / B");
        gevrSpectateRow("The arena again", "trigger off the players, left stick", "X: the Diorama");
        gevrSpectateRow("Orbit, size, pan", "sticks; both grips: the table", "");
        gevrSpectateRow("Clean HUD; floor", "Y; right stick click", "Y");
        ImGui::EndTable();
    }
#endif
}

#ifdef GEVR_WEB
static GevrLauncherRunState *s_webLauncherState = nullptr;

extern "C" void gevrLauncherWebInit(void)
{
    delete s_webLauncherState;
    s_webLauncherState = new GevrLauncherRunState();
    if (!s_webLauncherState->init()) {
        delete s_webLauncherState;
        s_webLauncherState = nullptr;
    }
}

extern "C" int gevrLauncherWebStep(void)
{
    if (!s_webLauncherState) return 0;
    if (s_webLauncherState->step()) return 1;
    s_webLauncherState->shutdown();
    delete s_webLauncherState;
    s_webLauncherState = nullptr;
    return 0;
}

extern "C" void gevrLauncherWebRescanRom(void)
{
    if (s_webLauncherState) {
        s_webLauncherState->pickerPending = true;
        s_webLauncherState->scan();
    }
}
#endif

#if (defined(ANDROID) && !defined(GEVR_MOBILE)) || defined(GEVR_PCVR)
// The same ownership rules and ray coordinates as the boot launcher, with
// no launch/ROM-picker test hooks in a running match. The test hook's pad
// (libultra.c gevr_input.txt) drives it too: A selects, B backs, the stick
// moves the focus, so a headset's window can be worked without hands.
extern "C" int gevrInjectedPad(unsigned *buttons, int *x, int *y);
extern "C" void gevrFeedPauseInput(int opening) {
    static bool waitRelease=false,waitBack=false,waitSelect=false;
    const bool trigger=get_button_state(1,"trigger") || get_button_state(0,"trigger");
    const bool grabbing=get_button_state(1,"grip") && get_button_state(0,"grip");
    unsigned injected=0;int injX=0,injY=0;
    const bool injecting=gevrInjectedPad(&injected,&injX,&injY)!=0;
    if(!injecting)injected=0;
    const bool backHeld=get_button_state(1,"b") || get_button_state(0,"y") || (injected&0x4000);
    const bool selectHeld=get_button_state(1,"a") || get_button_state(0,"x") || (injected&0x8000);
    /* A or B still held from what was in front (the game's Select Character or
     * Select Stage, mpmenu.c, which hands back here): not this window's press;
     * the B that left the screen closed the window, the A reopened the screen */
    if(opening){waitRelease=trigger;waitBack=backHeld;waitSelect=selectHeld;}
    if(!trigger)waitRelease=false;
    if(!backHeld)waitBack=false;
    if(!selectHeld)waitSelect=false;
    ImGuiIO&io=ImGui::GetIO();XrVector2f l={0,0},r={0,0};
    get_2d_input(0,"thumbstick",&l);get_2d_input(1,"thumbstick",&r);
    XrVector2f stick=l.x*l.x+l.y*l.y>r.x*r.x+r.y*r.y?l:r;
    if(injecting && (injX || injY))stick={injX/80.f,injY/80.f};
    const bool back=backHeld && !waitBack;
    const bool select=selectHeld && !waitSelect;
    const bool nav=fabsf(stick.x)>.5f || fabsf(stick.y)>.5f || back || select;
    if(grabbing){stick={0,0};}
    const bool pointing=feedPointer(io,nav,waitRelease || grabbing);
    io.AddKeyEvent(ImGuiKey_GamepadDpadUp,stick.y>.5f);io.AddKeyEvent(ImGuiKey_GamepadDpadDown,stick.y<-.5f);
    io.AddKeyEvent(ImGuiKey_GamepadDpadLeft,stick.x<-.5f);io.AddKeyEvent(ImGuiKey_GamepadDpadRight,stick.x>.5f);
    io.AddKeyEvent(ImGuiKey_GamepadFaceDown,gevrGamepadActivate(pointing,select,!waitRelease && !grabbing && trigger));
    io.AddKeyEvent(ImGuiKey_GamepadFaceRight,back);
}
#endif
