/*
 * GoldenEye VR — Browser (Emscripten) host shims, IDBFS sync, URL invite/watch
 * state, and PC test-input / crash-report stubs.
 */
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <emscripten.h>
#include <PR/ultratypes.h>

#include "web_platform.h"
#include "system.h"

/* port/flat/flat_headset.c: a player's browser game is never idle */
int gevrServerIdle(void) { return 0; }

/* ---- IndexedDB persistence (/data via IDBFS) ---------------------------- */

EM_JS(void, gevr_js_sync_fs, (void), {
    if (typeof window !== 'undefined' && typeof window.gevrSyncFs === 'function') {
        window.gevrSyncFs();
    } else if (typeof FS !== 'undefined' && FS.syncfs) {
        try {
            FS.syncfs(false, function(err) {
                if (err) console.warn('IDBFS sync error:', err);
            });
        } catch (e) {}
    }
});

void gevrWebSyncFs(void)
{
    gevr_js_sync_fs();
}

EM_JS(void, gevr_js_copy_text, (const char *text), {
    if (typeof window !== 'undefined' && typeof window.gevrCopyText === 'function') {
        window.gevrCopyText(UTF8ToString(Number(text)));
    } else if (typeof navigator !== 'undefined' && navigator.clipboard && navigator.clipboard.writeText) {
        navigator.clipboard.writeText(UTF8ToString(Number(text))).catch(function() {});
    }
});

void gevrWebCopyText(const char *text)
{
    if (text && text[0]) gevr_js_copy_text(text);
}

/* ---- Pointer Lock & Gamepad Rumble bridges ------------------------------ */

EM_JS(void, gevr_js_set_pointer_lock_want, (int want), {
    if (typeof window !== 'undefined' && typeof window.gevrSetPointerLockWant === 'function') {
        window.gevrSetPointerLockWant(!!want);
    }
});

void gevrWebSetPointerLockWant(int want)
{
    gevr_js_set_pointer_lock_want(want);
}

EM_JS(void, gevr_js_pad_rumble, (int idx, float amp, unsigned int durationMs), {
    if (typeof window !== 'undefined' && typeof window.gevrPadRumble === 'function') {
        window.gevrPadRumble(idx, amp, durationMs);
    }
});

void gevrWebPadRumble(int idx, float amp, unsigned int durationMs)
{
    gevr_js_pad_rumble(idx, amp, durationMs);
}

/* ---- Menu mode query (for mobile touch shell) --------------------------- */

extern s32 bossGetStageNum(void);
extern int gevrNativePauseOpen(void);

EMSCRIPTEN_KEEPALIVE int gevrWebMenuMode(void)
{
    const s32 stage = bossGetStageNum();
    if (stage <= 0 || stage == 90) return 1;
    if (gevrNativePauseOpen()) return 1;
    return 0;
}

/* ---- URL ?join=CODE and ?watch=CODE deep-link state --------------------- */

static char s_joinCode[16];
static char s_watchCode[16];

EMSCRIPTEN_KEEPALIVE void gevrWebSetJoinCode(const char *code)
{
    if (!code) {
        s_joinCode[0] = '\0';
        return;
    }
    snprintf(s_joinCode, sizeof(s_joinCode), "%s", code);
    sysLogPrintf(LOG_NOTE, "web: queued auto-join code '%s'", s_joinCode);
}

const char *gevrWebGetJoinCode(void) { return s_joinCode; }
void gevrWebClearJoinCode(void) { s_joinCode[0] = '\0'; }

EMSCRIPTEN_KEEPALIVE void gevrWebSetWatchCode(const char *code)
{
    if (!code) {
        s_watchCode[0] = '\0';
        return;
    }
    snprintf(s_watchCode, sizeof(s_watchCode), "%s", code);
    sysLogPrintf(LOG_NOTE, "web: queued spectator watch code '%s'", s_watchCode);
}

const char *gevrWebGetWatchCode(void) { return s_watchCode; }
void gevrWebClearWatchCode(void) { s_watchCode[0] = '\0'; }

/* ---- PC test-input stubs (flat_window.cpp / flat_render.cpp / input.c) -- */

s32 pcTestInputActive(void) { return 0; }
s32 pcTestInputPadAllowed(s32 jidx)
{
    (void)jidx;
    return 1;
}
void pcTestInputFrame(s32 *mdx, s32 *mdy, u32 *buttons, s32 *lock)
{
    if (mdx) *mdx = 0;
    if (mdy) *mdy = 0;
    if (buttons) *buttons = 0;
    if (lock) *lock = -1;
}
s32 pcTestInputKey(s32 scancode) { (void)scancode; return 0; }
const char *pcTestInputTakeShot(void) { return NULL; }
s32 pcTestInputTakeBurst(char *name, s32 len)
{
    if (name && len > 0) name[0] = '\0';
    return 0;
}
u32 pcTestInputOwnPresses(void) { return 0; }
s32 pcTestInputPointer(s32 *x, s32 *y) { (void)x; (void)y; return 0; }
s32 pcTestInputMouse(f32 *fx, f32 *fy) { (void)fx; (void)fy; return 0; }
s32 pcTestInputLeftDown(void) { return 0; }
s32 pcTestInputTakePick(char *out, s32 outLen)
{
    if (out && outLen > 0) out[0] = '\0';
    return 0;
}

/* ---- Crash / report stubs (system.c / crash.c) -------------------------- */

void pcReportStartup(void) {}
void pcReportCleanExit(void) {}
void pcCrashRecord(const char *summary, const char *trace)
{
    sysLogPrintf(LOG_ERROR, "web crash: %s %s", summary ? summary : "", trace ? trace : "");
}
