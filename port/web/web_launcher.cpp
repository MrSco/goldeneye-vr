/*
 * Browser launcher hooks: client-side BYO-ROM file picker (never uploaded),
 * reload/quit actions, and IDBFS persistence after ROM drop.
 */
#include <cstdio>
#include <cstring>
#include <string>
#include <emscripten.h>

#include "web_platform.h"

extern "C" {
void sysLogPrintf(int level, const char *fmt, ...);
void gevrLauncherWebRescanRom(void);
}

static std::string s_pickNote;

EM_JS(int, gevr_js_open_picker, (const char *destName), {
    if (typeof window !== 'undefined' && typeof window.gevrOpenRomPicker === 'function') {
        window.gevrOpenRomPicker(UTF8ToString(Number(destName)));
        return 1;
    }
    return 0;
});

EM_JS(void, gevr_js_restart_page, (void), {
    if (typeof window !== 'undefined') {
        if (typeof window.gevrSyncFs === 'function') {
            window.gevrSyncFs(function() { window.location.reload(); });
        } else {
            window.location.reload();
        }
    }
});

extern "C" EMSCRIPTEN_KEEPALIVE void gevrWebOnRomReady(void)
{
    gevrWebSyncFs();
    gevrLauncherWebRescanRom();
}

std::string pcTakePickResult(void)
{
    std::string out;
    out.swap(s_pickNote);
    return out;
}

bool pcOpenPicker(const char *method)
{
    if (!method) return false;
    const char *dest = !strcmp(method, "openRomPicker") ? "picked.z64"
                     : !strcmp(method, "openGexPicker") ? "picked-gex.z64"
                     : !strcmp(method, "openGoldfingerPicker") ? "picked-goldfinger.z64"
                     : !strcmp(method, "openTndPicker") ? "picked-tnd.z64"
                     : !strcmp(method, "openMirrorPicker") ? "picked-mirror.z64"
                     : !strcmp(method, "openMarioPicker") ? "picked-mario.z64"
                     : nullptr;
    if (!dest) {
        s_pickNote = "That picker is not supported in the web build yet.";
        return false;
    }
    const int ok = gevr_js_open_picker(dest);
    sysLogPrintf(0, "web launcher: open picker %s -> %s (%d)", method, dest, ok);
    return ok != 0;
}

void pcRestartSelf(void)
{
    gevr_js_restart_page();   /* the files stored first, then the reload */
}

void pcQuitApp(void)
{
    gevr_js_restart_page();   /* the files stored first, then the reload */
}
