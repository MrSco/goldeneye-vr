
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include <unistd.h>
#include <PR/ultratypes.h>
#include <PR/os.h>
#include <sched.h>
#include <signal.h>
#include "platform.h"
#ifndef G_ASPECT_CENTER_EXT
#define G_ASPECT_CENTER_EXT 0
#define G_ASPECT_LEFT_EXT 1
#define G_ASPECT_RIGHT_EXT 2
#define G_ASPECT_WIDE_EXT 4
#endif

#ifndef ARRAYCOUNT
#define ARRAYCOUNT(a) (s32)(sizeof(a) / sizeof((a)[0]))
#endif

#ifndef MAX_PLAYERS
#define MAX_PLAYERS 4
#endif

#ifndef CROUCHMODE_TOGGLE_ANALOG
#define CROUCHMODE_TOGGLE_ANALOG 0
#endif

#ifndef CROSSHAIR_HEALTH_ON_WHITE
#define CROSSHAIR_HEALTH_ON_WHITE 0
#endif

#ifndef HUDCENTER_NORMAL
#define HUDCENTER_NORMAL 0
#define HUDCENTER_WIDE 1
#endif

/*
 * GoldenEye's title stage. 0x25 was Perfect Dark's, and in GoldenEye's level
 * table that number is an ordinary mission, so the port booted straight into
 * a level load instead of the menus. LEVELID_TITLE in bondconstants.h.
 */
#ifndef STAGE_TITLE
#define STAGE_TITLE 90
#endif

#ifndef STAGE_CITRAINING
#define STAGE_CITRAINING 0x26
#endif

struct extplayerconfig {
    f32 fovy;
    s32 fovzoom;
    f32 fovzoommult;
    s32 mouseaimmode;
    f32 mouseaimspeedx;
    f32 mouseaimspeedy;
    f32 radialmenuspeed;
    f32 crosshairsway;
    s32 crouchmode;
    s32 extcontrols;
    u32 crosshaircolour;
    u32 crosshairsize;
    s32 crosshairhealth;
    s32 crosshairhideunlessaiming;
    s32 hidesightzoom;
    s32 usereloads;
};

static struct extplayerconfig g_PlayerExtCfg[MAX_PLAYERS];
static s32 g_HudCenter = 0;
u32 g_HudAlignModeL = 0;
u32 g_HudAlignModeR = 0;
static s32 g_MenuMouseControl = 0;
static f32 g_ViShakeIntensityMult = 1.0f;
static s32 g_MusicDisableMpDeath = 0;
static s32 g_BgunGeMuzzleFlashes = 0;
static s32 g_MaxExplosions = 64;
static s32 g_ValidGbcRomFound = 0;
static s32 g_SndDisabled = 0;

extern void bossEntry(void);

#include "video.h"
#include "audio.h"
#include "input.h"
#include "fs.h"
#include "gevr_icloud.h"
#if (defined(ANDROID) || defined(GEVR_PC)) && !defined(GEVR_HEADLESS)
extern void gevrLoadingBoot(const char *status, float progress);
extern void gevrLoadingStatus(const char *status, float progress);
#else
#define gevrLoadingStatus(status, progress) ((void)0)
#endif
#include "gevr_sync.h"
#include "romdata.h"
#include "config.h"
#include "mod.h"
#include "system.h"
#include "utils.h"
#include "ext_tex.h"

#include "../vr/vr_log.h"


#ifdef GEVR_WEB
#include <emscripten.h>
#include <pthread.h>
#include <sys/stat.h>

/* The cross-platform sync's launch (port/pc/gevr_sync.cpp) on a thread of its own:
 * the browser's HTTP blocks only off the page's thread (port/web/web_http.cpp). The
 * game waits for it before reading the files it brings, as every other platform's
 * launch does, but not on the page's thread: main starts the frame loop at once and
 * the loop runs the rest of the start once the sync is done (gevrWebMainLoopTick), so
 * a slow or unreachable Drive never freezes the page. Its file calls come back to the
 * page's thread, which the browser's event loop serves meanwhile. */
static pthread_t s_webSync;
static int s_webSyncState;   /* 0 none, 1 running, 2 done (the thread's last word) */
static void *gevrSyncLaunchThread(void *arg)
{
    (void)arg;
    gevrSyncLaunch();
    __atomic_store_n(&s_webSyncState, 2, __ATOMIC_RELEASE);
    return NULL;
}
#endif
static int gevrInitSystems(void);

#ifdef ANDROID
#include <jni.h>
#include <android/log.h>
#include <SDL.h>
#include <SDL_main.h>
#include <EGL/egl.h>
#include <sys/stat.h>

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO,  "GoldenEye-VR", __VA_ARGS__)
#elif defined(GEVR_HEADLESS) || defined(GEVR_PC)
/* The dedicated server (port/server) and the PC game (port/pc): the Android
 * boot below, logged to stdout. */
#include <SDL.h>
#define ANDROID_LOG_INFO 4
#define ANDROID_LOG_ERROR 6
#define __android_log_print(prio, tag, ...) (printf("%s: ", tag), printf(__VA_ARGS__), printf("\n"))
#define LOGI(...) printf(__VA_ARGS__)
#else
#define LOGI(...) printf(__VA_ARGS__)


#endif


extern void vrShowWaitingWindow(const char *bmpPath);

#if defined(ANDROID) || defined(GEVR_HEADLESS) || defined(GEVR_PC)
u32 g_OsMemSize = 0;
s32 g_OsMemSizeMb = 16;
u8 g_Is4Mb = 0;
s8 g_Resetting = false;
OSSched g_Sched;

OSMesgQueue g_MainMesgQueue;
OSMesg g_MainMesgBuf[32];

u8 *g_MempHeap = NULL;
u32 g_MempHeapSize = 0;

u32 g_VmNumTlbMisses = 0;
u32 g_VmNumPageMisses = 0;
u32 g_VmNumPageReplaces = 0;
u8 g_VmShowStats = 0;

s32 g_TickRateDiv = 0; // VR
s32 g_TickExtraSleep = true;

s32 g_SkipIntro = false;

s32 g_FileAutoSelect = -1;

extern s32 g_StageNum;

s32 bootGetMemSize(void)
{
    return (s32)g_OsMemSize;
}

void *bootAllocateStack(s32 threadid, s32 size)
{
    static u8 bruh[0x1000];
    return bruh;
}

void bootCreateSched(void)
{
    osCreateMesgQueue(&g_MainMesgQueue, g_MainMesgBuf, ARRAYCOUNT(g_MainMesgBuf));
    if (osTvType == OS_TV_MPAL) {
        osCreateScheduler(&g_Sched, NULL, OS_VI_MPAL_LAN1, 1);
    } else {
        osCreateScheduler(&g_Sched, NULL, OS_VI_NTSC_LAN1, 1);
    }
}




static void gameInit(void)
{

    osMemSize = g_OsMemSizeMb * 1024 * 1024;

    for (s32 i = 0; i < MAX_PLAYERS; ++i) {
        struct extplayerconfig *cfg = g_PlayerExtCfg + i;

        cfg->fovzoommult = cfg->fovzoom ? cfg->fovy / 60.0f : 1.0f;
    }

    if (g_HudCenter == HUDCENTER_NORMAL) {
        g_HudAlignModeL = G_ASPECT_CENTER_EXT;
        g_HudAlignModeR = G_ASPECT_CENTER_EXT;
    } else if (g_HudCenter == HUDCENTER_WIDE) {
        g_HudAlignModeL = G_ASPECT_LEFT_EXT | G_ASPECT_WIDE_EXT;
        g_HudAlignModeR = G_ASPECT_RIGHT_EXT | G_ASPECT_WIDE_EXT;
    }
}

extern void vrSettingsSave(void);
extern void vrSettingsFlush(void);          /* vr_settings.cpp: the writer thread's save written */
extern void vrSettingsAsyncSaves(int on);
#ifdef GEVR_PCVR
extern void vr_exit_teardown(void);   /* port/vr/vr_openxr.cpp */
#endif

static void cleanup(void)
{

    sysLogPrintf(LOG_NOTE, "shutdown");

    inputSaveBinds();
    configSave(CONFIG_PATH);
    vrSettingsSave();
    vrSettingsFlush();
#ifdef GEVR_PCVR
    /* End and destroy the XR session and instance before the process goes:
     * left running, the runtime's DLL (Virtual Desktop's VDXR) was unloaded
     * with its threads still going and aborted the exit (FAST_FAIL_FATAL_APP_EXIT
     * on closing the mirror window, 2026-11-09). The crash marker goes
     * first (vr_openxr.cpp vr_exit_teardown). */
    vr_exit_teardown();
#endif
    videoShutdown();
    crashShutdown();



    // TODO: actually shut down all subsystems
}

#ifdef ANDROID
// Android-specific globals
static char g_data_path[512] = {0};
static int g_initialized = 0;
/* Set by nativeInit: our MainActivity is there. Not when another host runs the
 * APK's SDL activity alone (Klepton on Vision Pro): the game then skips its
 * calls into MainActivity's Java (updater, friends, pickers, restart, resize). */
int gevrAndroidJava = 0;

// JNI functions for Android
JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* vm, void* reserved) {
    return JNI_VERSION_1_6;
}

JNIEXPORT void JNICALL
Java_com_gevr_port_MainActivity_nativeInit(JNIEnv* env, jobject thiz, jstring dataPath) {
    if (g_initialized) return;

    const char* path = (*env)->GetStringUTFChars(env, dataPath, NULL);
    strncpy(g_data_path, path, sizeof(g_data_path) - 1);
    (*env)->ReleaseStringUTFChars(env, dataPath, path);

    g_initialized = 1;
    gevrAndroidJava = 1;

    sysLogPrintf(LOG_NOTE, "GEVR Android native init complete, data path: %s", g_data_path);
}

int pd_main(int argc, const char **argv);

JNIEXPORT void JNICALL
Java_com_gevr_port_MainActivity_nativeStartGame(JNIEnv* env, jobject thiz) {
    __android_log_print(ANDROID_LOG_INFO, "GEVR", "nativeStartGame called");
    if (g_initialized) {
        char* argv[] = {"gevr", NULL};
        pd_main(1, (const char**)argv);
    }
}

JNIEXPORT void JNICALL
Java_com_gevr_port_MainActivity_nativeDestroy(JNIEnv* env, jobject thiz) {
    extern void audioPause(void);
    vrSettingsSave();
    vrSettingsFlush();
    /* Paused, not closed (audio.c audioShutdown): SDL_CloseAudioDevice joins
     * SDL's audio thread, which sleeps until OpenSL ES hands back a buffer, and
     * once the activity's pause has stopped the player it never does. onDestroy
     * hung there until Android's input timeout killed the app (ANR, report
     * ecbc2428: the phone APK on a Quest 3S, closed from the launcher; the
     * destroyTimeout before it was the same). MainActivity.onDestroy ends the
     * process right after this, which lets the device go. */
    audioPause();
    g_initialized = 0;
}

JNIEXPORT void JNICALL
Java_com_gevr_port_MainActivity_nativeAudioPause(JNIEnv* env, jobject thiz) {
    extern void audioPause(void);
    audioPause();
}

JNIEXPORT void JNICALL
Java_com_gevr_port_MainActivity_nativeAudioResume(JNIEnv* env, jobject thiz) {
    extern void audioResume(void);
    audioResume();
}

JNIEXPORT void JNICALL
Java_com_gevr_port_MainActivity_nativeVoicePermissionResult(JNIEnv* env, jobject thiz, jboolean granted) {
    extern void netVoicePermissionResult(int granted);
    netVoicePermissionResult(granted ? 1 : 0);
}




// Forward declaration
int pd_main(int argc, const char **argv);

// SDL2 will call this as the main function on Android
int SDL_main(int argc, char* argv[]) {
    // Add some basic logging to see if we get here
    __android_log_print(ANDROID_LOG_INFO, "GoldenEye", "SDL_main started on Android");

    // Wait for initialization if needed
    int timeout = 50; // 5 seconds
    while (!g_initialized && timeout > 0) {
        SDL_Delay(100);
        timeout--;
    }

    // No nativeInit: an Android host that starts SDL's activity without our
    // MainActivity (Klepton on Vision Pro, docs/mobile-platforms.md). Use the
    // folder MainActivity would pass, getExternalFilesDir(null)/data, from SDL.
    if (!g_initialized) {
        const char *external = SDL_AndroidGetExternalStoragePath();
        if (external && external[0]) {
            snprintf(g_data_path, sizeof(g_data_path), "%s/data", external);
            mkdir(g_data_path, 0755);
            g_initialized = 1;
#ifdef GEVR_NATIVE_SERVICES
            {
                /* port/pc's services stand in for the Java ones, in their folder */
                extern void pcServicesSetRoot(const char *dir);
                pcServicesSetRoot(external);
            }
#endif
            __android_log_print(ANDROID_LOG_INFO, "GoldenEye", "No nativeInit: data path from SDL");
        }
    }
    if (!g_initialized) {
        __android_log_print(ANDROID_LOG_ERROR, "GoldenEye", "Android not initialized after timeout");
        return -1;
    }

    // Log the data path for debugging
    __android_log_print(ANDROID_LOG_INFO, "GoldenEye", "Android data path: %s", g_data_path);

    // Change to the data directory so the game can find files
    if (chdir(g_data_path) != 0) {
        __android_log_print(ANDROID_LOG_ERROR, "GoldenEye", "Failed to change to data directory: %s", g_data_path);
    } else {
        __android_log_print(ANDROID_LOG_INFO, "GoldenEye", "Changed working directory to: %s", g_data_path);
    }

    return pd_main(argc, (const char**)argv);
}

const char* sysGetDataPath(void) {
    if (g_data_path[0] == '\0') {
        // Default to SDL2's internal storage path for Android
        strcpy(g_data_path, "/data/data/com.gevr.port/files");
        sysLogPrintf(LOG_NOTE, "Using default Android data path: %s", g_data_path);
    }
    return g_data_path;
}


int pd_main(int argc, const char **argv)
#else
/* The dedicated server and the PC game: the data folder is the working
 * directory, or --basedir. */
const char* sysGetDataPath(void) {
    static char path[512];
    if (!path[0] && !getcwd(path, sizeof(path))) strcpy(path, ".");
    return path;
}

#ifdef GEVR_VISIONOS
/* Vision Pro: SwiftUI's app owns the process's main (port/visionos/
 * VosApp.swift), and the game's runs on a thread of its own once the
 * immersive space is open (port/visionos/vos_app.mm). */
int gevrVosGameMain(int argc, const char **argv)
#elif defined(GEVR_IOS)
/* iOS: SDL's UIKit app delegate owns the process's main and calls this one
 * once the app has launched (SDL_UIKitRunApp, below). */
static int gevrIosMain(int argc, const char **argv);
int main(int argc, char **argv)
{
    extern void gevrIosPrepare(void);   /* port/ios/ios_app.m: SDL's hints */
    gevrIosPrepare();
    return SDL_UIKitRunApp(argc, argv, (SDL_main_func)gevrIosMain);
}
static int gevrIosMain(int argc, const char **argv)
#else
int main(int argc, const char **argv)
#endif
#endif
{


#ifdef GEVR_PC
    SDL_SetMainReady();   /* SDL_MAIN_HANDLED: this is the program's own main */
#if defined(_WIN32) && !defined(GEVR_IOS)
    {
        extern void pcConsoleInit(void);   /* port/pc/pc_console.c: a Windows program, no console */
        pcConsoleInit();
    }
#endif
    /* The log is stdout. Windows' C runtime buffers _IOLBF like _IOFBF, so a
     * crash lost its last lines: unbuffered instead. */
    setvbuf(stdout, NULL, _IONBF, 0);
    /* Everything lives beside the exe, as in Time Crisis II VR's PC build: the
     * ROM, goldeneye-vr.ini, saves and logs. A shortcut or a double click may
     * start it anywhere. */
#if defined(GEVR_IOS) && !defined(GEVR_TVOS) && !defined(GEVR_VISIONOS)
    {
        /* HealthKit may launch the app in the background for the Apple Watch's
         * workout (port/ios/ios_watch.mm, the relay): no game, no GL context,
         * until someone opens it */
        extern void gevrIosWatchWaitForeground(void);
        gevrIosWatchWaitForeground();
    }
#endif
#ifdef GEVR_IOS
    /* iOS: the app's Documents folder, which the Files app shows (On My
     * iPhone > GoldenEye VR): the ROM goes there, and the ini, saves and logs
     * live there. The app bundle itself is read-only. */
    {
        char docs[1024];
        const char *home = getenv("HOME");
#ifdef GEVR_TVOS
        /* Apple TV: an app keeps only caches on the device (Documents is
         * refused there, though the simulator allows it, so it is the same
         * folder in both): the ROM, ini, saves and logs live in
         * Library/Caches/GoldenEyeVR, which tvOS may empty when the device
         * runs short of space. The ROM then has to be sent again
         * (port/tvos/tvos_upload.mm). There is no Files app to show it. */
        snprintf(docs, sizeof(docs), "%s/Library/Caches", home ? home : ".");
        mkdir(docs, 0755);
        snprintf(docs, sizeof(docs), "%s/Library/Caches/GoldenEyeVR", home ? home : ".");
#else
        snprintf(docs, sizeof(docs), "%s/Documents", home ? home : ".");
#endif
        mkdir(docs, 0755);
        if (chdir(docs) != 0) {
            printf("ios: could not enter %s\n", docs);
        }
        /* an app has no console: the renderer's stderr notes go beside gevr.log */
        freopen("gevr_stderr.txt", "w", stderr);
        setvbuf(stderr, NULL, _IONBF, 0);
    }
#elif defined(GEVR_WEB)
    /* Emscripten: app.js mounts IDBFS at /data and hydrates IndexedDB before callMain(). */
    mkdir("/data", 0755);
    if (chdir("/data") != 0) {
        printf("web: could not enter /data\n");
    }
#else
    {
        char *exeDir = SDL_GetBasePath();
        if (exeDir) {
            if (chdir(exeDir) != 0) {
                printf("pc: could not enter %s\n", exeDir);
            }
            SDL_free(exeDir);
        }
    }
#endif
#endif
    sysInitArgs(argc, argv);
#if defined(GEVR_PC) && !defined(GEVR_IOS) && !defined(GEVR_WEB)
    {
        /* one game per folder: the flat and VR exes share its settings, saves
         * and logs (port/pc/pc_instance.cpp, report f0743b24); before the VR
         * exe's wait for the headset, and before anything is written */
        extern void pcSingleInstance(void);
        pcSingleInstance();
    }
#endif
#ifdef GEVR_PC
    if (sysArgCheck("--input-script")) {
        /* a test script (port/pc/pc_testinput.c) runs while someone uses the
         * desktop: the windows never take the focus, and SDL keeps feeding the
         * (virtual) pad to a window without it */
        SDL_SetHint(SDL_HINT_WINDOW_NO_ACTIVATION_WHEN_SHOWN, "1");
        SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
        /* and makes no sound (owner, 2026-12-04: several tests at once blasted
         * the desktop): SDL's dummy driver plays the mix at the real rate into
         * nothing, so the game's timing and music logic run as with speakers.
         * SDL_AUDIODRIVER set outside (disk, to record the mix) still wins.
         * audio.c logs the driver ("audio: dummy at ..."; test_tests_silent.py). */
        SDL_setenv("SDL_AUDIODRIVER", "dummy", 0);
    }
#endif
#if defined(GEVR_PCVR) && !defined(GEVR_VISIONOS)   /* Vision Pro's runtime is in the app */
    /* PC VR: wait, in a small window, until the OpenXR runtime has a headset
     * (Quest Link, Air Link, Virtual Desktop, SteamVR), as Perfect Dark VR's PC
     * build does (port/fast3d/gfx_sdl2.cpp), rather than failing at the
     * session; closing it quits. */
#ifndef _WIN32
    /* Linux: OpenXR's desktop GL binding is GLX (vr_openxr.cpp), so SDL's X11
     * driver, under Wayland too (XWayland) */
    SDL_SetHint(SDL_HINT_VIDEODRIVER, "x11");
#endif
    vrShowWaitingWindow("logo.bmp");
#endif
#ifdef GEVR_HEADLESS
    /* A line at a time: a log file holds stdout and the unbuffered stderr, and a
     * warning landed inside a buffered line (a server stats line lost its
     * ", idle" and failed gevr_server_test's 60 frames/s check). */
    setvbuf(stdout, NULL, _IOLBF, 0);
    /* No window and no sound card: SDL's dummy drivers stand in for both.
     * SDL_AUDIODRIVER=disk set outside records a client's sound to a file. */
    SDL_setenv("SDL_VIDEODRIVER", "dummy", 1);
    SDL_setenv("SDL_AUDIODRIVER", "dummy", 0);
    /* SDL would turn SIGTERM/SIGINT into a quit event nothing reads; the server
     * stops on them itself (port/server/server_host.c) */
    SDL_setenv("SDL_NO_SIGNAL_HANDLERS", "1", 1);
#endif

    __android_log_print(ANDROID_LOG_INFO, "GoldenEye", "Starting initialization sequence");

    __android_log_print(ANDROID_LOG_INFO, "GoldenEye", "sysInit starting");
    sysInit();

    if (!sysArgCheck("--no-crash-handler")) {
        crashInit();
    }

#ifdef __APPLE__
    /* iOS, tvOS and visionOS tear down a suspended app's sockets, and the
     * first send on one after it comes back raises SIGPIPE, which ends the
     * process without a word: an Apple TV left mid-match for the home screen
     * died on its return (issue #268, report f2d199f1). Ignored, the send
     * fails with EPIPE and the network code sees a lost connection. */
    signal(SIGPIPE, SIG_IGN);
#endif

#if defined(GEVR_IOS) && defined(GEVR_FLAT)
    extern void gevrOpenLoadingWindow(void);
    gevrOpenLoadingWindow();
    gevrLoadingBoot("Opening game files", 0.03f);
#endif
    __android_log_print(ANDROID_LOG_INFO, "GoldenEye", "fsInit starting");
    fsInit();
    /* Apple builds: the other devices' settings and saves into the files
     * before they are read, and the ROM/pack sync started (port/ios/ios_icloud.mm) */
    if (gevrCloudAvailable()) gevrLoadingStatus("Checking iCloud", 0.06f);
    gevrCloudLaunch();
    /* then the cross-platform sync, once a store is linked (port/pc/gevr_sync.cpp):
     * after iCloud, so what iCloud brought goes on to the other devices */
#ifdef GEVR_WEB
    {
        extern void gevrWebStartMainLoop(void);
        s_webSyncState = 1;
        if (pthread_create(&s_webSync, NULL, gevrSyncLaunchThread, NULL) != 0) {
            sysLogPrintf(LOG_WARNING, "sync: no thread for the launch, nothing synced");
            s_webSyncState = 0;
        }
        gevrWebStartMainLoop();   /* the rest of the start (gevrInitSystems) once the sync is done */
        return 0;
    }
#else
    gevrLoadingStatus("Checking synced saves", 0.10f);
    gevrSyncLaunch();
#endif
    gevrLoadingStatus("Loading settings", 0.14f);
    if (gevrInitSystems() != 0) return -1;
#if defined(ANDROID) || defined(GEVR_HEADLESS) || defined(GEVR_PC)
    /*
     * The in-VR launcher (port/vr/vr_menus.cpp): ROM, stereo or screen,
     * turning and comfort, then Start - before the ROM is loaded, so a ROM
     * picked there is the one the game reads. Like VirtualBoyGo, the options
     * live inside VR; a 2D launcher activity hangs a vr_only app.
     */
    {
        extern void gevrLauncherRun(void);
        gevrLoadingStatus("Checking ROM and mods", 0.26f);
        gevrLauncherRun();
    }
    /*
     * Issue #54, as gepc-ref D257 (Game.AllUnlocked): the launcher's "Unlock
     * all missions and cheats" sets the game's own debug unlock flags, which
     * fileIsStageUnlockedAtDifficulty and the 007-mode gate already OR in:
     * every solo mission at every difficulty, and 007 mode. The Cheat Options
     * list is opened in front.c. Nothing is written to the saves.
     */
    {
        extern int VrUnlockAll;
        extern s32 debug_enable_all_levels_flag;
        extern s32 debug_007_unlock_flag;

        if (VrUnlockAll) {
            debug_enable_all_levels_flag = 1;
            debug_007_unlock_flag = 1;
            sysLogPrintf(LOG_NOTE, "unlock all: missions, 007 mode and cheats");
        }
    }
#ifndef GEVR_HEADLESS
    /* the loading screen from START until the title (#269): the ROM, packs and
     * the game's set-up, then the shaders this install has needed (gfx_pc.cpp) */
    {
        extern const char *gevrBeanCacheStamp;   /* gevr_bean_load.c: Bean's disk cache, this build's */
        extern const char *gevrBeanCacheDir;
        extern const char gevrBuildId[];
        static char cacheDir[512];
        snprintf(cacheDir, sizeof(cacheDir), "%s", fsFullPath("$S/gevr_cache"));
        gevrBeanCacheDir = cacheDir;
        gevrBeanCacheStamp = gevrBuildId;
        gevrLoadingStatus("Loading ROM", 0.30f);
    }
#endif
#endif
    __android_log_print(ANDROID_LOG_INFO, "GoldenEye", "romdataInit starting");
    if (romdataInit() != 0) {
        /* Missing/wrong ROM is a setup error, not a crash: tell the user clearly without recording gevr_crash.txt. */
        sysUserError("%s", romdataLastError());
    }
    __android_log_print(ANDROID_LOG_INFO, "GoldenEye", "romdataInit complete");
    gevrLoadingStatus("Loading texture packs", 0.42f);
    extTexInit();
    __android_log_print(ANDROID_LOG_INFO, "GoldenEye", "extTexInit complete");

    g_ValidGbcRomFound = romdataCheckGbcRom();
    __android_log_print(ANDROID_LOG_INFO, "GoldenEye", "GBC ROM check complete");

    __android_log_print(ANDROID_LOG_INFO, "GoldenEye", "gameInit starting");
    gevrLoadingStatus("Preparing game data", 0.50f);
    gameInit();
    __android_log_print(ANDROID_LOG_INFO, "GoldenEye", "gameInit complete");

    if (fsGetModDir()) {
        modConfigLoad(MOD_CONFIG_FNAME);
    }

    atexit(cleanup);
#ifndef GEVR_HEADLESS
    /* the settings file written off the game's thread (#269: 120-140 ms on the
     * Apple TV HD, a stutter in the menus that save on every change) */
    vrSettingsAsyncSaves(1);
#endif

    bootCreateSched();

    g_OsMemSize = osGetMemSize();

    g_MempHeapSize = g_OsMemSize;
    g_MempHeap = sysMemZeroAlloc(g_MempHeapSize);
    if (!g_MempHeap) {
        sysFatalError("Could not alloc %u bytes for memp heap.", g_MempHeapSize);
    }

    sysLogPrintf(LOG_NOTE, "memp heap at %p - %p", g_MempHeap, g_MempHeap + g_MempHeapSize);
    sysLogPrintf(LOG_NOTE, "rom  file at %p - %p", g_RomFile, g_RomFile + g_RomFileSize);

    if (sysArgCheck("--boot-stage")) {
        g_StageNum = sysArgGetInt("--boot-stage", STAGE_TITLE);
    } else if (g_StageNum <= 0) {
        g_StageNum = STAGE_TITLE;
    }

    if (g_StageNum == STAGE_TITLE && (sysArgCheck("--skip-intro") || g_SkipIntro)) {
        // shorthand for --boot-stage 0x26
        g_StageNum = STAGE_CITRAINING;
    } else if (g_StageNum < 0x01 || g_StageNum > 0x5d) {
        // stage num out of range
        g_StageNum = STAGE_TITLE; // boot normal !!
    }

    if (g_StageNum != STAGE_TITLE) {
        sysLogPrintf(LOG_NOTE, "boot stage set to 0x%02x", g_StageNum);
    }

    g_FileAutoSelect = sysArgGetInt("--profile", -1);
    if (g_FileAutoSelect >= 0) {
        sysLogPrintf(LOG_NOTE, "player profile set to %d", g_FileAutoSelect);
    }







#if (defined(ANDROID) || defined(GEVR_PC)) && !defined(GEVR_HEADLESS)
    {
        extern int gfx_prewarm_shaders(void);
        const u64 t0 = sysGetMicroseconds();
        gevrLoadingStatus("Compiling shaders", 0.60f);
        const int made = gfx_prewarm_shaders();
        gevrLoadingStatus("Starting game", 0.85f);
        sysLogPrintf(LOG_NOTE, "boot: %d shaders compiled ahead of play, %llu ms", made,
                     (unsigned long long)((sysGetMicroseconds() - t0) / 1000));
    }
#endif
    bossEntry();

    return 0;
}

/* The start after the sync (main; the browser's frame loop once its sync is done):
 * the settings, SDL, video, input and sound. -1: SDL could not start. */
static int gevrInitSystems(void)
{
    __android_log_print(ANDROID_LOG_INFO, "GoldenEye", "configInit starting");
    configInit();
    __android_log_print(ANDROID_LOG_INFO, "GoldenEye", "SDL2 init starting");
#ifdef GEVR_VISIONOS
    /* no SDL video on Vision Pro (CMakeLists.txt): the headset's pictures are
     * the OpenXR runtime's (port/visionos), the pads SDL's events read */
    if (SDL_Init(SDL_INIT_AUDIO | SDL_INIT_EVENTS) != 0) {
#else
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) != 0) {
#endif
        __android_log_print(ANDROID_LOG_ERROR, "GoldenEye", "SDL_Init failed: %s", SDL_GetError());
        return -1;
    }

#ifndef GEVR_PC   // the PC window picks its own desktop context (port/pc/pc_window.cpp)
    // Set OpenGL ES attributes for Android
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
#endif

    __android_log_print(ANDROID_LOG_INFO, "GoldenEye", "videoInit starting");
    gevrLoadingStatus("Starting graphics", 0.18f);
    videoInit();
#if !(defined(GEVR_IOS) && defined(GEVR_FLAT)) && !defined(GEVR_HEADLESS) && (defined(ANDROID) || defined(GEVR_PC))
    gevrLoadingBoot("Connecting controllers", 0.21f);
#else
    gevrLoadingStatus("Connecting controllers", 0.21f);
#endif
    __android_log_print(ANDROID_LOG_INFO, "GoldenEye", "inputInit starting");
    inputInit();
    /*
     * Before the launcher: multiplayer lobby voice (port/src/net/net_voice.c)
     * plays through the game's output device while players wait to start.
     */
    __android_log_print(ANDROID_LOG_INFO, "GoldenEye", "audioInit starting");
    gevrLoadingStatus("Starting audio", 0.23f);
    audioInit();
    return 0;
}

#ifdef GEVR_WEB
static int s_webLoopPhase = 0; /* -1 = the sync, 0 = launcher, 1 = boot, 2 = game */

static void gevrWebBootGame(void)
{
    extern int VrUnlockAll;
    extern s32 debug_enable_all_levels_flag;
    extern s32 debug_007_unlock_flag;
    extern int gfx_prewarm_shaders(void);
    extern const char *gevrBeanCacheStamp;
    extern const char *gevrBeanCacheDir;
    extern const char gevrBuildId[];
    extern void bossWebInit(void);
    static char cacheDir[512];

    if (VrUnlockAll) {
        debug_enable_all_levels_flag = 1;
        debug_007_unlock_flag = 1;
        sysLogPrintf(LOG_NOTE, "unlock all: missions, 007 mode and cheats");
    }

    snprintf(cacheDir, sizeof(cacheDir), "%s", fsFullPath("$S/gevr_cache"));
    gevrBeanCacheDir = cacheDir;
    gevrBeanCacheStamp = gevrBuildId;

    if (romdataInit() != 0) {
        sysUserError("%s", romdataLastError());
    }
    gevrLoadingStatus("Loading texture packs", 0.42f);
    extTexInit();
    g_ValidGbcRomFound = romdataCheckGbcRom();
    gevrLoadingStatus("Preparing game data", 0.50f);
    gameInit();

    if (fsGetModDir()) {
        modConfigLoad(MOD_CONFIG_FNAME);
    }

    atexit(cleanup);
    bootCreateSched();

    g_OsMemSize = osGetMemSize();
    g_MempHeapSize = g_OsMemSize;
    g_MempHeap = sysMemZeroAlloc(g_MempHeapSize);
    if (!g_MempHeap) {
        sysFatalError("Could not alloc %u bytes for memp heap.", g_MempHeapSize);
    }

    if (sysArgCheck("--boot-stage")) {
        g_StageNum = sysArgGetInt("--boot-stage", STAGE_TITLE);
    } else if (g_StageNum <= 0) {
        g_StageNum = STAGE_TITLE;
    }

    if (g_StageNum == STAGE_TITLE && (sysArgCheck("--skip-intro") || g_SkipIntro)) {
        g_StageNum = STAGE_CITRAINING;
    } else if (g_StageNum < 0x01 || g_StageNum > 0x5d) {
        g_StageNum = STAGE_TITLE;
    }

    g_FileAutoSelect = sysArgGetInt("--profile", -1);

    {
        const u64 t0 = sysGetMicroseconds();
        gevrLoadingStatus("Compiling shaders", 0.60f);
        const int made = gfx_prewarm_shaders();
        gevrLoadingStatus("Starting game", 0.85f);
        sysLogPrintf(LOG_NOTE, "boot: %d shaders compiled ahead of play, %llu ms", made,
                     (unsigned long long)((sysGetMicroseconds() - t0) / 1000));
    }
    bossWebInit();
}

static void gevrWebMainLoopTick(void)
{
    extern int gevrLauncherWebStep(void);
    extern void bossWebStep(void);
    extern int gevrWebTestCrashTick(void);

    if (gevrWebTestCrashTick()) return;   /* a test page's stand-in crash (web_host.c) */
    if (s_webLoopPhase < 0) {
        extern void gevrLauncherWebInit(void);
        /* the files the sync brings are in place before anything reads them */
        const int sync = __atomic_load_n(&s_webSyncState, __ATOMIC_ACQUIRE);
        if (sync == 1) return;   /* still syncing: the page draws and takes input meanwhile */
        if (sync == 2) pthread_join(s_webSync, NULL);   /* done: no wait */
        s_webSyncState = 0;
        if (gevrInitSystems() != 0) {
            emscripten_cancel_main_loop();
            return;
        }
        gevrLauncherWebInit();
        s_webLoopPhase = 0;
        return;
    }
    if (s_webLoopPhase == 0) {
        if (!gevrLauncherWebStep()) {
            gevrLoadingStatus("Loading ROM", 0.30f);
            s_webLoopPhase = 1;
        }
        return;
    }
    if (s_webLoopPhase == 1) {
        gevrWebBootGame();
        s_webLoopPhase = 2;
        return;
    }
    bossWebStep();
}

void gevrWebStartMainLoop(void)
{
    s_webLoopPhase = -1;
    emscripten_set_main_loop(gevrWebMainLoopTick, 0, 1);
}
#endif


PD_CONSTRUCTOR static void gameConfigInit(void)
{
    configRegisterInt("Game.MemorySize", &g_OsMemSizeMb, 4, 2048);
    configRegisterInt("Game.CenterHUD", &g_HudCenter, 0, 2);
    configRegisterInt("Game.MenuMouseControl", &g_MenuMouseControl, 0, 1);
    configRegisterFloat("Game.ScreenShakeIntensity", &g_ViShakeIntensityMult, 0.f, 10.f);
    configRegisterInt("Game.TickRateDivisor", &g_TickRateDiv, 0, 10);
    configRegisterInt("Game.ExtraSleep", &g_TickExtraSleep, 0, 1);
    configRegisterInt("Game.SkipIntro", &g_SkipIntro, 0, 1);
    configRegisterInt("Game.DisableMpDeathMusic", &g_MusicDisableMpDeath, 0, 1);
    configRegisterInt("Game.GEMuzzleFlashes", &g_BgunGeMuzzleFlashes, 0, 1);
    configRegisterInt("Game.MaxExplosions", &g_MaxExplosions, 6, 96);
    for (s32 j = 0; j < MAX_PLAYERS; ++j) {
        const s32 i = j + 1;
        configRegisterFloat(strFmt("Game.Player%d.FovY", i), &g_PlayerExtCfg[j].fovy, 5.f, 175.f);
        configRegisterInt(strFmt("Game.Player%d.FovAffectsZoom", i), &g_PlayerExtCfg[j].fovzoom, 0, 1);
        configRegisterInt(strFmt("Game.Player%d.MouseAimMode", i), &g_PlayerExtCfg[j].mouseaimmode, 0, 1);
        configRegisterFloat(strFmt("Game.Player%d.MouseAimSpeedX", i), &g_PlayerExtCfg[j].mouseaimspeedx, 0.f, 10.f);
        configRegisterFloat(strFmt("Game.Player%d.MouseAimSpeedY", i), &g_PlayerExtCfg[j].mouseaimspeedy, 0.f, 10.f);
        configRegisterFloat(strFmt("Game.Player%d.RadialMenuSpeed", i), &g_PlayerExtCfg[j].radialmenuspeed, 0.f, 10.f);
        configRegisterFloat(strFmt("Game.Player%d.CrosshairSway", i), &g_PlayerExtCfg[j].crosshairsway, 0.f, 10.f);
        configRegisterInt(strFmt("Game.Player%d.CrouchMode", i), &g_PlayerExtCfg[j].crouchmode, 0, CROUCHMODE_TOGGLE_ANALOG);
        configRegisterInt(strFmt("Game.Player%d.ExtendedControls", i), &g_PlayerExtCfg[j].extcontrols, 0, 1);
        configRegisterUInt(strFmt("Game.Player%d.CrosshairColour", i), &g_PlayerExtCfg[j].crosshaircolour, 0, 0xFFFFFFFF);
        configRegisterUInt(strFmt("Game.Player%d.CrosshairSize", i), &g_PlayerExtCfg[j].crosshairsize, 0, 4);
        configRegisterInt(strFmt("Game.Player%d.CrosshairHealth", i), &g_PlayerExtCfg[j].crosshairhealth, 0, CROSSHAIR_HEALTH_ON_WHITE);
        configRegisterInt(strFmt("Game.Player%d.CrosshairHideUnlessAiming", i), &g_PlayerExtCfg[j].crosshairhideunlessaiming, 0, 1);
        configRegisterInt(strFmt("Game.Player%d.HideSightZoom", i), &g_PlayerExtCfg[j].hidesightzoom, 0, 1);
        configRegisterInt(strFmt("Game.Player%d.UseKeyReloads", i), &g_PlayerExtCfg[j].usereloads, 0, false);
    }
}

#else
u32 g_OsMemSize = 0;
s32 g_OsMemSizeMb = 16;
u8 g_Is4Mb = 0;
s8 g_Resetting = false;
OSSched g_Sched;

OSMesgQueue g_MainMesgQueue;
OSMesg g_MainMesgBuf[32];

u8* g_MempHeap = NULL;
u32 g_MempHeapSize = 0;

u32 g_VmNumTlbMisses = 0;
u32 g_VmNumPageMisses = 0;
u32 g_VmNumPageReplaces = 0;
u8 g_VmShowStats = 0;

s32 g_TickRateDiv = 0; // VR
s32 g_TickExtraSleep = true;

s32 g_SkipIntro = false;

s32 g_FileAutoSelect = -1;

extern s32 g_StageNum;

s32 bootGetMemSize(void)
{
		return (s32)g_OsMemSize;
}

void* bootAllocateStack(s32 threadid, s32 size)
{
		static u8 bruh[0x1000];
		return bruh;
}

void bootCreateSched(void)
{
		osCreateMesgQueue(&g_MainMesgQueue, g_MainMesgBuf, ARRAYCOUNT(g_MainMesgBuf));
		if (osTvType == OS_TV_MPAL) {
				osCreateScheduler(&g_Sched, NULL, OS_VI_MPAL_LAN1, 1);
		}
		else {
				osCreateScheduler(&g_Sched, NULL, OS_VI_NTSC_LAN1, 1);
		}
}

static void gameInit(void)
{
		osMemSize = g_OsMemSizeMb * 1024 * 1024;

		for (s32 i = 0; i < MAX_PLAYERS; ++i) {
				struct extplayerconfig* cfg = g_PlayerExtCfg + i;

				cfg->fovzoommult = cfg->fovzoom ? cfg->fovy / 60.0f : 1.0f;
		}

		if (g_HudCenter == HUDCENTER_NORMAL) {
				g_HudAlignModeL = G_ASPECT_CENTER_EXT;
				g_HudAlignModeR = G_ASPECT_CENTER_EXT;
		}
		else if (g_HudCenter == HUDCENTER_WIDE) {
				g_HudAlignModeL = G_ASPECT_LEFT_EXT | G_ASPECT_WIDE_EXT;
				g_HudAlignModeR = G_ASPECT_RIGHT_EXT | G_ASPECT_WIDE_EXT;
		}
}

static void cleanup(void)
{
		sysLogPrintf(LOG_NOTE, "shutdown");
		inputSaveBinds();
		configSave(CONFIG_PATH);
		vrSettingsSave();
		videoShutdown();
		crashShutdown();
		// TODO: actually shut down all subsystems
}

int main(int argc, const char** argv)
{
        vrShowWaitingWindow("logo.bmp"); // VR
		sysInitArgs(argc, argv);
		sysInit();
		if (!sysArgCheck("--no-crash-handler")) {
				crashInit();
		}
		fsInit();
		configInit();
		videoInit();
		inputInit();
		audioInit();
		if (romdataInit() != 0) {
				sysUserError("%s", romdataLastError());
		}
        extTexInit();

		g_ValidGbcRomFound = romdataCheckGbcRom();

		gameInit();


		if (fsGetModDir()) {
				modConfigLoad(MOD_CONFIG_FNAME);
		}

		atexit(cleanup);

		bootCreateSched();

		g_OsMemSize = osGetMemSize();

		g_MempHeapSize = g_OsMemSize;
		g_MempHeap = sysMemZeroAlloc(g_MempHeapSize);
		if (!g_MempHeap) {
				sysFatalError("Could not alloc %u bytes for memp heap.", g_MempHeapSize);
		}

		sysLogPrintf(LOG_NOTE, "memp heap at %p - %p", g_MempHeap, g_MempHeap + g_MempHeapSize);
		sysLogPrintf(LOG_NOTE, "rom  file at %p - %p", g_RomFile, g_RomFile + g_RomFileSize);

		g_SndDisabled = sysArgCheck("--no-sound");

		g_StageNum = sysArgGetInt("--boot-stage", STAGE_TITLE);

		if (g_StageNum == STAGE_TITLE && (sysArgCheck("--skip-intro") || g_SkipIntro)) {
				// shorthand for --boot-stage 0x26
				g_StageNum = STAGE_CITRAINING;
		}
		else if (g_StageNum < 0x01 || g_StageNum > 0x5d) {
				// stage num out of range
				g_StageNum = STAGE_TITLE;
		}

		if (g_StageNum != STAGE_TITLE) {
				sysLogPrintf(LOG_NOTE, "boot stage set to 0x%02x", g_StageNum);
		}

		g_FileAutoSelect = sysArgGetInt("--profile", -1);
		if (g_FileAutoSelect >= 0) {
				sysLogPrintf(LOG_NOTE, "player profile set to %d", g_FileAutoSelect);
		}

		bossEntry();

		return 0;
}


PD_CONSTRUCTOR static void gameConfigInit(void)
{
	configRegisterInt("Game.MemorySize", &g_OsMemSizeMb, 4, 2048);
	configRegisterInt("Game.CenterHUD", &g_HudCenter, 0, 2);
	configRegisterInt("Game.MenuMouseControl", &g_MenuMouseControl, 0, 1);
	configRegisterFloat("Game.ScreenShakeIntensity", &g_ViShakeIntensityMult, 0.f, 10.f);
	configRegisterInt("Game.TickRateDivisor", &g_TickRateDiv, 0, 10);
	configRegisterInt("Game.ExtraSleep", &g_TickExtraSleep, 0, 1);
	configRegisterInt("Game.SkipIntro", &g_SkipIntro, 0, 1);
	configRegisterInt("Game.DisableMpDeathMusic", &g_MusicDisableMpDeath, 0, 1);
	configRegisterInt("Game.GEMuzzleFlashes", &g_BgunGeMuzzleFlashes, 0, 1);
	configRegisterInt("Game.MaxExplosions", &g_MaxExplosions, 6, 96);
	for (s32 j = 0; j < MAX_PLAYERS; ++j) {
		const s32 i = j + 1;
		configRegisterFloat(strFmt("Game.Player%d.FovY", i), &g_PlayerExtCfg[j].fovy, 5.f, 175.f);
		configRegisterInt(strFmt("Game.Player%d.FovAffectsZoom", i), &g_PlayerExtCfg[j].fovzoom, 0, 1);
		configRegisterInt(strFmt("Game.Player%d.MouseAimMode", i), &g_PlayerExtCfg[j].mouseaimmode, 0, 1);
		configRegisterFloat(strFmt("Game.Player%d.MouseAimSpeedX", i), &g_PlayerExtCfg[j].mouseaimspeedx, 0.f, 10.f);
		configRegisterFloat(strFmt("Game.Player%d.MouseAimSpeedY", i), &g_PlayerExtCfg[j].mouseaimspeedy, 0.f, 10.f);
		configRegisterFloat(strFmt("Game.Player%d.RadialMenuSpeed", i), &g_PlayerExtCfg[j].radialmenuspeed, 0.f, 10.f);
		configRegisterFloat(strFmt("Game.Player%d.CrosshairSway", i), &g_PlayerExtCfg[j].crosshairsway, 0.f, 10.f);
		//configRegisterFloat(strFmt("Game.Player%d.CrosshairEdgeBoundary", i), &g_PlayerExtCfg[j].crosshairedgeboundary, 0.0f, 1.0f);
		configRegisterInt(strFmt("Game.Player%d.CrouchMode", i), &g_PlayerExtCfg[j].crouchmode, 0, CROUCHMODE_TOGGLE_ANALOG);
		configRegisterInt(strFmt("Game.Player%d.ExtendedControls", i), &g_PlayerExtCfg[j].extcontrols, 0, 1);
		configRegisterUInt(strFmt("Game.Player%d.CrosshairColour", i), &g_PlayerExtCfg[j].crosshaircolour, 0, 0xFFFFFFFF);
		configRegisterUInt(strFmt("Game.Player%d.CrosshairSize", i), &g_PlayerExtCfg[j].crosshairsize, 0, 4);
		configRegisterInt(strFmt("Game.Player%d.CrosshairHealth", i), &g_PlayerExtCfg[j].crosshairhealth, 0, CROSSHAIR_HEALTH_ON_WHITE);
		configRegisterInt(strFmt("Game.Player%d.UseKeyReloads", i), &g_PlayerExtCfg[j].usereloads, 0, false);
	}
}
#endif
