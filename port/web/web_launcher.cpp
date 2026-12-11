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

/* A picture for the FACE page's photos (vr_menus.cpp gevrPhotoPickOpen): the
 * page's own file input (app.js gevrOpenPhotoPicker) writes /data/photo-pick and
 * sets window.gevrPhotoPickState to 1, or -1 when nothing was chosen. The
 * browser opens a file input only soon after a click or a key on the page: after
 * a pad's A it opens nothing, and the state is -2 at once. */
EM_JS(int, gevr_js_open_photo_picker, (void), {
    if (typeof window !== 'undefined' && typeof window.gevrOpenPhotoPicker === 'function') {
        window.gevrOpenPhotoPicker();
        return 1;
    }
    return 0;
});

EM_JS(int, gevr_js_photo_pick_state, (void), {
    if (typeof window === 'undefined') return -1;
    const s = window.gevrPhotoPickState | 0;
    if (s !== 0) window.gevrPhotoPickState = 0;
    return s;
});

extern "C" int pcPhotoPickOpen(void)
{
    const int ok = gevr_js_open_photo_picker();
    sysLogPrintf(0, "face: photo picker %s", ok ? "opened" : "not available");
    return ok;
}

extern "C" int pcPhotoPickPoll(char *path, int size)
{
    const int s = gevr_js_photo_pick_state();
    if (s == 1) snprintf(path, (size_t)size, "/data/photo-pick");
    return s;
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
