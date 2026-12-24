/*
 * GoldenEye VR — Browser (Emscripten) host shims, IDBFS sync, URL invite/watch
 * state, and PC test-input / crash-report stubs.
 */
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <emscripten.h>
#include <SDL.h>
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

/* ---- The tab's title (flat_window.cpp: the lobby online, GE32's) --------- */

EM_JS(void, gevr_js_set_title, (const char *text), {
    if (typeof document === 'undefined') return;
    if (typeof window.gevrPageTitle !== 'string') window.gevrPageTitle = document.title;
    var t = UTF8ToString(Number(text));
    document.title = t ? t : window.gevrPageTitle;
});

void gevrWebSetTitle(const char *title)
{
    gevr_js_set_title(title ? title : "");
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

EM_JS(void, gevr_js_pad_rumble, (const char *name, float amp, unsigned int durationMs), {
    if (typeof window !== 'undefined' && typeof window.gevrPadRumble === 'function') {
        window.gevrPadRumble(UTF8ToString(Number(name)), amp, durationMs);
    }
});

void gevrWebPadRumble(const char *name, float amp, unsigned int durationMs)
{
    gevr_js_pad_rumble(name ? name : "", amp, durationMs);
}

/* ---- Which controllers the game takes (app.js, GE32's picker) ------------
 * The browser lists every device that says it is a gamepad: a USB headset
 * (Corsair's) took the game. The page's picker answers for each pad the game
 * would open (input.c inputPadIgnored); a change rescans. */

EM_JS(int, gevr_js_pad_allowed, (const char *name), {
    if (typeof window !== 'undefined' && typeof window.gevrPadAllowed === 'function') {
        return window.gevrPadAllowed(UTF8ToString(Number(name))) ? 1 : 0;
    }
    return 1;
});

EM_JS(void, gevr_js_pad_opened, (const char *name), {
    if (typeof window !== 'undefined' && typeof window.gevrPadOpened === 'function') {
        window.gevrPadOpened(UTF8ToString(Number(name)));
    }
});

void gevrWebPadOpened(const char *name)
{
    gevr_js_pad_opened(name ? name : "");
}

EM_JS(void, gevr_js_pad_closed, (const char *name), {
    if (typeof window !== 'undefined' && typeof window.gevrPadClosed === 'function') {
        window.gevrPadClosed(UTF8ToString(Number(name)));
    }
});

void gevrWebPadClosed(const char *name)
{
    gevr_js_pad_closed(name ? name : "");
}

void inputPadsRescan(void);

EMSCRIPTEN_KEEPALIVE void gevrWebPadRescan(void)
{
    inputPadsRescan();
}

/* ---- The phone's keyboard (input.c inputKeyboardShow) ------------------- */

EM_JS(void, gevr_js_keyboard, (int on, const char *text), {
    if (typeof window !== 'undefined' && typeof window.gevrKeyboard === 'function') {
        window.gevrKeyboard(!!on, UTF8ToString(Number(text)));
    }
});

void gevrWebKeyboard(int on, const char *text)
{
    gevr_js_keyboard(on, text ? text : "");
}

static void webKey(SDL_Keycode sym, SDL_Scancode code)
{
    SDL_Event e;
    memset(&e, 0, sizeof(e));
    e.type = SDL_KEYDOWN;
    e.key.state = SDL_PRESSED;
    e.key.keysym.sym = sym;
    e.key.keysym.scancode = code;
    SDL_PushEvent(&e);
    e.type = SDL_KEYUP;
    e.key.state = SDL_RELEASED;
    SDL_PushEvent(&e);
}

s32 inputIsTextInputActive(void);                  /* input.c: the game's own box is taking text */
void inputTextReplace(const char *utf8, s32 submit);

/* app.js: what the page's field typed, as SDL's own keyboard would send it to the panels'
 * text boxes (vr_menus.cpp keyboardWatch, which takes the keys in order): Backspace so many
 * times, then the text, then key 1 Return or 2 Escape. The game's own box (the Online
 * folder's code: input.c inputTextHandler) keeps one key press a frame and takes it after
 * the text, so a selection typed over (several Backspaces, then the text) became another
 * code: it takes the field's whole text instead (inputTextReplace, as Vision Pro's
 * keyboard window sends it). */
EMSCRIPTEN_KEEPALIVE void gevrWebType(const char *text, int backspaces, int key, const char *whole)
{
    if (whole && inputIsTextInputActive()) {
        if (backspaces || (text && text[0])) inputTextReplace(whole, 0);
        backspaces = 0;
        text = NULL;
    }
    for (int i = 0; i < backspaces && i < 256; i++) webKey(SDLK_BACKSPACE, SDL_SCANCODE_BACKSPACE);
    for (size_t at = 0, n = text ? strlen(text) : 0; at < n;) {
        SDL_Event e;
        size_t take = n - at < sizeof(e.text.text) - 1 ? n - at : sizeof(e.text.text) - 1;
        while (take > 0 && at + take < n && ((unsigned char)text[at + take] & 0xc0) == 0x80) take--;   /* whole UTF-8 characters */
        if (!take) break;
        memset(&e, 0, sizeof(e));
        e.type = SDL_TEXTINPUT;
        memcpy(e.text.text, text + at, take);
        SDL_PushEvent(&e);
        at += take;
    }
    if (key == 1) webKey(SDLK_RETURN, SDL_SCANCODE_RETURN);
    else if (key == 2) webKey(SDLK_ESCAPE, SDL_SCANCODE_ESCAPE);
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

/* ---- A test page's stand-in crash (app.js: the stop card, the log) ---------
 * GEVR_WEB_TEST_CRASH, which only a local page can set (?env=): "stall" never
 * runs a frame, "abort" calls abort() and "trap" hits a WebAssembly trap once
 * the game has run 120 ticks. Returns 1 for a tick to skip. */
int gevrWebTestCrashTick(void)
{
    static int mode = -1, ticks;
    if (mode < 0) {
        const char *v = getenv("GEVR_WEB_TEST_CRASH");
        mode = !v ? 0 : !strcmp(v, "stall") ? 1 : !strcmp(v, "abort") ? 2 : !strcmp(v, "trap") ? 3 : 0;
        if (mode) sysLogPrintf(LOG_NOTE, "web: test crash '%s'", v);
    }
    if (mode == 1) return 1;
    if (mode >= 2 && ++ticks == 120) {
        if (mode == 2) abort();
        __builtin_trap();
    }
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
    const char *name = SDL_JoystickNameForIndex(jidx);
    return gevr_js_pad_allowed(name ? name : "");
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
void pcTestInputBurstDone(void) {}
void pcTestInputLogLine(const char *line) { (void)line; }
u32 pcTestInputOwnPresses(void) { return 0; }
s32 pcTestInputPointer(s32 *x, s32 *y) { (void)x; (void)y; return 0; }
s32 pcTestInputMouse(f32 *fx, f32 *fy) { (void)fx; (void)fy; return 0; }
s32 pcTestInputFingerDown(s64 touch, s64 finger) { (void)touch; (void)finger; return 0; }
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
