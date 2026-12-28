"""The threads that ask the disk for the game: every line and save arrives, whoever is slow.

port/src/gevr_log.c, the log files' writer, gevr_control.c, the control files' watcher, and
gevr_bean_ahead.c, the XBLA files' reader, the real ones, and vr_settings.cpp's save queue, cut out:

  a. until the writer runs (a test, the dedicated server) each line is in its file as it is logged;
  b. six threads logging at once: every line, each thread's in order;
  c. a drive that takes nothing (a pipe nobody reads) holds up nobody who logs, and has it all once it
     takes it again;
  d. the last lines before an exit, a crash (the handler's own after them; "stuck": while the writer
     hangs in another log's write) and a restart are there;
  e. a control file is seen when it comes, not once it is gone, in any folder, and one that was there first;
     one that stays has a stamp, another once it is written again;
  f. a save goes to the save thread, a file's newest text is the one written, two files don't replace each
     other, and vrSettingsFlush and the exit wait for all;
  g. the class: no code that runs in play looks for a gevr_ control file but through gevr_control.c;
  h. an XBLA file asked for ahead costs its reader no look at the disk, there or not; one that is waited
     for is read next; on a drive that waits it says so; and other folders make it forget them all;
  i. each press for another gun made while the hand is empty, its gun's file awaited, moves on by one.

The whole game on a slow drive: test_game_thread_files.py.
"""
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

from gevr_sources import ROOT, function_source, repo_files

# as much of SDL as the two files use, on the system's threads
SDL_H = r'''
#ifndef STUB_SDL_H
#define STUB_SDL_H
#include <errno.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#define SDLCALL
typedef uint64_t Uint64;
typedef struct { int value; } SDL_atomic_t;
typedef int SDL_SpinLock;
typedef pthread_mutex_t SDL_mutex;
typedef pthread_cond_t SDL_cond;
typedef struct { pthread_t t; int (*f)(void *); void *arg; } SDL_Thread;
static inline int SDL_AtomicGet(SDL_atomic_t *a) { return __atomic_load_n(&a->value, __ATOMIC_SEQ_CST); }
static inline int SDL_AtomicSet(SDL_atomic_t *a, int v) { return __atomic_exchange_n(&a->value, v, __ATOMIC_SEQ_CST); }
static inline int SDL_AtomicAdd(SDL_atomic_t *a, int v) { return __atomic_fetch_add(&a->value, v, __ATOMIC_SEQ_CST); }
static inline void SDL_AtomicLock(SDL_SpinLock *l) { while (__atomic_exchange_n(l, 1, __ATOMIC_ACQUIRE)) { } }
static inline void SDL_AtomicUnlock(SDL_SpinLock *l) { __atomic_store_n(l, 0, __ATOMIC_RELEASE); }
static inline SDL_mutex *SDL_CreateMutex(void)
{
	SDL_mutex *m = malloc(sizeof(*m));
	pthread_mutexattr_t a;
	pthread_mutexattr_init(&a);
	pthread_mutexattr_settype(&a, PTHREAD_MUTEX_RECURSIVE);
	pthread_mutex_init(m, &a);
	return m;
}
static inline SDL_cond *SDL_CreateCond(void) { SDL_cond *c = malloc(sizeof(*c)); pthread_cond_init(c, NULL); return c; }
static inline int SDL_LockMutex(SDL_mutex *m) { return pthread_mutex_lock(m); }
static inline int SDL_TryLockMutex(SDL_mutex *m) { return pthread_mutex_trylock(m) ? 1 : 0; }
static inline int SDL_UnlockMutex(SDL_mutex *m) { return pthread_mutex_unlock(m); }
static inline int SDL_CondWait(SDL_cond *c, SDL_mutex *m) { return pthread_cond_wait(c, m); }
static inline int SDL_CondSignal(SDL_cond *c) { return pthread_cond_signal(c); }
static inline int SDL_CondBroadcast(SDL_cond *c) { return pthread_cond_broadcast(c); }
static inline void *sdlStubRun(void *p) { SDL_Thread *t = p; t->f(t->arg); return NULL; }
static inline SDL_Thread *SDL_CreateThread(int (*f)(void *), const char *name, void *arg)
{
	SDL_Thread *t = malloc(sizeof(*t));
	(void)name;
	t->f = f;
	t->arg = arg;
	pthread_create(&t->t, NULL, sdlStubRun, t);
	return t;
}
static inline void SDL_DetachThread(SDL_Thread *t) { pthread_detach(t->t); }
static inline void SDL_WaitThread(SDL_Thread *t, int *r) { (void)r; pthread_join(t->t, NULL); }
static inline Uint64 SDL_GetTicks64(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (Uint64)t.tv_sec * 1000 + (Uint64)t.tv_nsec / 1000000; }
static inline void SDL_Delay(int ms) { struct timespec t = { ms / 1000, (long)(ms % 1000) * 1000000 }; nanosleep(&t, NULL); }
#endif
'''

SAVES = r'''
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
@QUEUE@
static int s_failed;
static void check(bool ok, const char *what) { printf("%s %s\n", ok ? "PASS" : "FAIL", what); s_failed += !ok; }
static std::mutex s_diskLock;
static std::map<std::string, std::string> s_disk;
static int s_writes, s_onMain;
static std::thread::id s_main;
static void slowWrite(const char *path, const void *data, size_t n)
{
    if (std::this_thread::get_id() == s_main) s_onMain++;
    else std::this_thread::sleep_for(std::chrono::milliseconds(100));
    std::lock_guard<std::mutex> hold(s_diskLock);
    s_disk[path].assign((const char *)data, n);
    s_writes++;
}
static void save(const char *path, const char *text) { gevrSaveSoon(path, text, std::string(text).size(), slowWrite); }
static void atEnd() { printf("%s f. the exit waits for the last save\n", s_disk["save"] == "last" ? "PASS" : "FAIL"); fflush(stdout); if (s_disk["save"] != "last") _Exit(1); }
int main()
{
    s_main = std::this_thread::get_id();
    save("save", "at once");
    check(s_disk["save"] == "at once" && s_onMain == 1, "f. before the thread is asked for, a save is written at once");
    atexit(atEnd);
    vrSettingsAsyncSaves(1);
    const auto start = std::chrono::steady_clock::now();
    char text[32];
    for (int i = 0; i < 50; i++) { snprintf(text, sizeof(text), "save %d", i); save("save", text); save("settings", text); }
    const auto took = std::chrono::steady_clock::now() - start;
    check(took < std::chrono::milliseconds(80) && s_onMain == 1, "f. then the game's thread hands it over and goes on");
    vrSettingsFlush();
    check(s_disk["save"] == "save 49" && s_disk["settings"] == "save 49", "f. each file has its newest text after a flush");
    check(s_writes <= 6, "f. those that were replaced while they waited were not written");
    gevrSavesAtCrash(1000);
    save("save", "last");
    gevrSavesAtCrash(1000);
    { std::lock_guard<std::mutex> hold(s_diskLock); check(s_disk["save"] == "last", "f. a crash gives a save underway its moment"); s_disk["save"] = ""; }
    save("save", "last");
    exit(s_failed);
}
'''


def queue_source():
    """vr_settings.cpp's save thread, from its queue to the crash's wait"""
    text = (ROOT / 'port/vr/vr_settings.cpp').read_text(encoding='utf-8').replace('\r\n', '\n')
    start = text.index('namespace {\nstruct GevrSave {')
    end = text.index('extern "C" void gevrSavesAtCrash(int ms)')
    return text[start:text.index('\n}\n', end) + 3]


def direct_looks():
    """a control file opened or looked for some other way: (file:line)"""
    # written or read once, at the start or by a menu, not looked for in play
    once = re.compile(r'gevr_(stderr|house|shaders_\w+|logo|crash|prefs|run_hack|hack_stopped|campaign_failed|resume|pending_join|'
                      r'house_stations|mic|scope\.pam|halfrate|watchdog_kill|micdump)')
    asks = re.compile(r'(?<!gevrControl)(?<!\w)(?:std::)?(?:fopen|access|stat|opendir|fsFileSize|fsFileOpenRead)\s*\([^;]*?"[^"]*gevr_\w+(?:\.txt)?"')
    calls = r'(?<!gevrControl)(?<!\w)(?:std::)?(?:fopen|access|stat|opendir|fsFileSize|fsFileOpenRead)\s*\((?:fsFullPath\()?\s*'
    # the same through a name: a variable, a table or a #define that holds the path
    held = re.compile(r'(\w+)\s*(?:\[[^\]]*\]\s*)*=\s*[^;"]*("[^;]*gevr_\w+[^;]*);|#define\s+(\w+)\s+([^\n]*"[^"\n]*gevr_\w+[^\n]*)')
    found = []
    for path in repo_files('port/**/*.c', 'port/**/*.cpp', 'port/**/*.h', 'port/**/*.mm', 'src/**/*.c'):
        rel = path.relative_to(ROOT).as_posix()
        if rel.startswith(('port/tests/', 'port/include/external/')):
            continue
        for n, line in enumerate(path.read_text(encoding='utf-8', errors='replace').splitlines(), 1):
            m = asks.search(line.split('//')[0])
            if m and not once.search(m.group()):
                found.append(f'{rel}:{n}')
        text = path.read_text(encoding='utf-8', errors='replace')
        for m in held.finditer(text):
            name, what = m.group(1) or m.group(3), m.group(2) or m.group(4)
            if once.search(what) or rel == 'port/pc/pc_testinput.c' or name in ('path', 'to'):   # each file's many paths, not this one
                continue
            for use in re.finditer(calls + re.escape(name) + r'\b(?![^;]*"[wa]b?")', text):
                if not re.search(re.escape(name) + r'[^;]*stamp', text[use.start():use.start() + 200]) and 'gevrControlStamp' not in text[max(0, use.start() - 300):use.start()]:
                    found.append(f'{rel}:{text[:use.start()].count(chr(10)) + 1}')
    return found


# the game's own request for another gun (gun.c), a hand in the state named, an inventory of guns 1 to 30
HAND = r'''
#include <stdio.h>
typedef int s32;
typedef enum GUNHAND { GUNRIGHT, GUNLEFT } GUNHAND;
typedef s32 ITEM_IDS;
enum { ITEM_UNARMED, ITEM_FIST, ITEM_WATCHLASER = 23, ITEM_BOMBCASE = 90 };
enum { GUN_ANIM_STATE_IDLE, GUN_ANIM_STATE_SWITCH_LOWER, GUN_ANIM_STATE_SWITCH_SWAP, GUN_ANIM_STATE_SWITCH_HOLD };
#define GEVR_ITEM_AS(i) (i)
#define FALSE 0
struct hand { s32 weaponnum, weapon_next_weapon, previous_weapon, weapon_animation_trigger, weapon_action_state,
              weapon_current_animation, field_890, field_8B0, field_8B8; };
static struct player { struct hand hands[2]; } player, *g_CurrentPlayer = &player;
s32 g_gevrStereo;
static s32 getPlayerCount(void) { return 1; }
static s32 getCurrentPlayerWeaponId(s32 hand) { return player.hands[hand].weaponnum; }
s32 gevrMissionItemClaimed(s32 hand, s32 item) { (void)hand; (void)item; return 0; }
static void bondinvCycleForward(ITEM_IDS *right, ITEM_IDS *left, s32 all) { (void)left; (void)all; ++*right; }
static void bondinvCycleBackward(ITEM_IDS *right, ITEM_IDS *left, s32 all) { (void)left; (void)all; --*right; }
@GUN@
int main(void)
{
	int bad = 0;
	for (int state = GUN_ANIM_STATE_SWITCH_LOWER; state <= GUN_ANIM_STATE_SWITCH_HOLD; state++) {
		struct hand *h = &player.hands[GUNRIGHT];
		/* the hand has gun 10 already once it waits for it (HOLD), or is still to take it */
		h->weaponnum = state == GUN_ANIM_STATE_SWITCH_HOLD ? 10 : 9;
		h->weapon_next_weapon = 10;
		h->weapon_animation_trigger = 1;
		h->weapon_action_state = state;
		h->field_8B8 = 1;
		for (int i = 0; i < 3; i++) advance_through_inventory();
		const int on = h->weapon_next_weapon;
		if (state == GUN_ANIM_STATE_SWITCH_HOLD) for (int i = 0; i < 5; i++) backstep_through_inventory();
		const int back = h->weapon_next_weapon, ok = on == 13 && (state != GUN_ANIM_STATE_SWITCH_HOLD || back == 8);
		printf("%s i. three presses in a hand that %s: gun %d after gun 10%s\n", ok ? "PASS" : "FAIL",
		       state == GUN_ANIM_STATE_SWITCH_LOWER ? "lowers its gun" : state == GUN_ANIM_STATE_SWITCH_SWAP ? "changes it"
		       : "waits for one's file", on, state == GUN_ANIM_STATE_SWITCH_HOLD ? ", and five back" : "");
		bad += !ok;
	}
	return bad;
}
'''


def hand_source():
    gun = (ROOT / 'src/game/gun.c').read_text(encoding='utf-8', errors='replace')
    return HAND.replace('@GUN@', '\n'.join(function_source(gun, head) for head in (
        'ITEM_IDS get_next_weapon_in_cycle_for_hand(GUNHAND hand, s32 direction)',
        'void gunRequestHandWeaponChange(enum GUNHAND hand', 'void advance_through_inventory(void)',
        'void backstep_through_inventory(void)')))


def main():
    gcc, gxx = shutil.which('gcc') or shutil.which('clang'), shutil.which('g++') or shutil.which('clang++')
    if not gcc or not gxx:
        print('FAIL: needs a C and a C++ compiler')
        return 1
    failed = 0
    looks = direct_looks()
    print(('FAIL' if looks else 'PASS') + ' g. control files are looked for through gevrControlOpen ' + ' '.join(looks))
    failed += bool(looks)
    exe = '.exe' if sys.platform == 'win32' else ''
    with tempfile.TemporaryDirectory(prefix='gevr-bgfiles-', ignore_cleanup_errors=True) as temp:
        temp = Path(temp)
        (temp / 'SDL.h').write_text(SDL_H)
        native = temp / f'bgfiles{exe}'
        subprocess.run([gcc, '-std=gnu11', '-O1', '-Wall', '-pthread', '-I', str(temp), '-I', str(ROOT / 'port/include'),
                        str(ROOT / 'port/tests/bgfiles_native.c'), str(ROOT / 'port/src/gevr_log.c'), str(ROOT / 'port/src/gevr_control.c'),
                        '-o', str(native), '-lm'], check=True)

        def play(what):
            folder = temp / what
            (folder / 'sub').mkdir(parents=True)
            (folder / 'gevr_folder').mkdir()
            (folder / 'gevr_here.txt').write_text('x')
            (folder / 'other.txt').write_text('x')
            return subprocess.run([str(native), what], cwd=folder, timeout=60).returncode, folder

        failed += play('logs')[0] != 0
        for what, expect, own in (('exit', 0, False), ('crash', 3, True), ('stuck', 3, True), ('restart', 0, False)):
            code, folder = play(what)
            lines = (folder / 'end.log').read_text().split('\n')
            want = [f'0 {i}' for i in range(20000)] + (['1 0'] if own else []) + ['']
            ok = code == expect and lines == want
            print(('PASS' if ok else 'FAIL') + f' d. the last lines before {"an" if what[0] == "e" else "a"} {what} are there '
                  f'(exit {code}, {len(lines) - 1} lines)', flush=True)
            failed += not ok
        failed += play('control')[0] != 0
        failed += play('ahead')[0] != 0
        (temp / 'saves.cpp').write_text(SAVES.replace('@QUEUE@', queue_source()))
        saves = temp / f'saves{exe}'
        subprocess.run([gxx, '-std=c++17', '-O1', '-Wall', '-pthread', str(temp / 'saves.cpp'), '-o', str(saves)], check=True)
        failed += subprocess.run([str(saves)], timeout=60).returncode != 0
        (temp / 'hand.c').write_text(hand_source())
        hand = temp / f'hand{exe}'
        subprocess.run([gcc, '-std=gnu11', '-DGEVR', str(temp / 'hand.c'), '-o', str(hand)], check=True)
        failed += subprocess.run([str(hand)], timeout=60).returncode != 0
    print('FAIL' if failed else 'PASS')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
