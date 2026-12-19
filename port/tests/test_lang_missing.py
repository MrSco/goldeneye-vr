"""langGet's missing text (src/game/language.c): v0.6.4's NULL for GoldenEye and the
built-in campaigns, an empty stand-in only in an imported hack's run (owner 2026-12-19).

The hack-data batch made every missing string "" for every game, but langGet's callers
test its answer for NULL (no second intro caption, a HUD message not shown, the watch's
briefing page skipped, ...), so "" drew an empty caption or message where v0.6.4 drew
none. langGet is cut from language.c and played here against fake banks:

  1. GoldenEye (no imported pack): a slot past the banks, a bank not loaded and an empty
     entry each answer NULL with v0.6.4's own log line, and no "hack data:" line;
  2. an imported hack's run (gevrModHackDataFallback): each answers the empty stand-in,
     named once by a "hack data:" line, which langIsNone takes as no string;
  3. a real string is itself in both, and langIsNone says it is one;
  4. each caller that tested langGet's answer for NULL in v0.6.4 tests it with langIsNone,
     so a hack's stand-in reads as none there too.

The retail ROM's intro cameras (the second caption a caller tests) were read off the US
cartridge for this fix: 63 cameras, 10 with a second caption, none of them empty.
"""
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
failed = []


def check(name, ok, detail=''):
    print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
    if not ok:
        failed.append(name)


def read(path):
    return (ROOT / path).read_bytes().decode('utf-8', errors='replace').replace('\r\n', '\n')


HARNESS = r'''
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
typedef unsigned char u8;
typedef unsigned int u32;
typedef int s32;
#define NULL ((void *)0)
#define ARRAYCOUNT(a) (sizeof(a) / sizeof((a)[0]))
enum { LOG_NOTE, LOG_WARNING, LOG_ERROR };
static int s_hackRun, s_hackLines, s_v064Lines;
static char s_last[256];
int gevrModHackDataFallback(void) { return s_hackRun; }
void sysLogPrintf(s32 level, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(s_last, sizeof(s_last), fmt, ap);
    va_end(ap);
    if (strncmp(fmt, "hack data: ", 11) == 0) s_hackLines++;
    else if (strncmp(fmt, "text: ", 6) == 0) s_v064Lines++;
}
#define sysLogHackData(fmt, ...) sysLogPrintf(LOG_NOTE, "hack data: " fmt, ##__VA_ARGS__)
void *g_LangBanks[45];
#define GEVR 1
/* LANGUAGE_CUT */

static u32 bank[8] = { 0, 4 * 4, 0, 0 };   /* slot 1 at byte 16, slot 2 empty */
int main(void)
{
    memcpy(&bank[4], "Hi!", 4);
    g_LangBanks[3] = bank;
    for (s_hackRun = 0; s_hackRun < 2; s_hackRun++) {
        const s32 ids[3] = { 45 << 10, (7 << 10) | 1, (3 << 10) | 2 };
        for (int c = 0; c < 3; c++) {
            s_hackLines = s_v064Lines = 0;
            u8 *t = langGet(ids[c]);
            printf("case %s %d %s none=%d hack=%d v064=%d empty=%d last=%s\n", s_hackRun ? "hack" : "ge", c,
                   t == NULL ? "NULL" : "text", langIsNone(t), s_hackLines, s_v064Lines, t && !*t, s_last);
            /* the same id again: still none, the hack line not repeated */
            s_hackLines = 0;
            t = langGet(ids[c]);
            printf("again %s %d none=%d hack=%d\n", s_hackRun ? "hack" : "ge", c, langIsNone(t), s_hackLines);
        }
        u8 *real = langGet((3 << 10) | 1);
        printf("real %s %s none=%d\n", s_hackRun ? "hack" : "ge", real ? (char *)real : "NULL", langIsNone(real));
    }
    return 0;
}
'''


def run_native():
    src = read('src/game/language.c')
    start = src.index('#ifdef GEVR\n/*\n * A text id no loaded bank holds')
    end = src.index('\n}\n', src.index('u8 * langGet(s32 slotID)')) + 3
    cut = src[start:end]
    gcc = shutil.which('gcc')
    if not gcc:
        check('gcc to build the harness', False)
        return None
    work = Path(tempfile.mkdtemp(prefix='gevr-lang-missing-'))
    try:
        (work / 'lang.c').write_text(HARNESS.replace('/* LANGUAGE_CUT */', cut), encoding='utf-8')
        exe = work / 'lang.exe'
        r = subprocess.run([gcc, '-O1', '-Wno-builtin-declaration-mismatch', str(work / 'lang.c'), '-o', str(exe)],
                           capture_output=True, text=True)
        if r.returncode:
            check('the harness builds', False, r.stderr.strip()[-600:])
            return None
        return subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout
    finally:
        shutil.rmtree(work, ignore_errors=True)


def main():
    out = run_native()
    if out is not None:
        lines = out.splitlines()
        what = ('a slot past the banks', 'a bank not loaded', 'an empty entry')
        v064 = ('is outside the 45 banks', 'which is not loaded', 'is empty; table starts')
        for c in range(3):
            ge = next(l for l in lines if l.startswith(f'case ge {c} '))
            check(f'1. GoldenEye: {what[c]} is v0.6.4\'s NULL with its own line',
                  ' NULL none=1 hack=0 v064=1 ' in ge and v064[c] in ge, ge)
            hack = next(l for l in lines if l.startswith(f'case hack {c} '))
            check(f'2. the hack: {what[c]} is the empty stand-in, one hack data line, none to langIsNone',
                  ' text none=1 hack=1 v064=0 empty=1 ' in hack, hack)
            again = next(l for l in lines if l.startswith(f'again hack {c} '))
            check(f'2. the hack: {what[c]} again is named once', again.endswith('none=1 hack=0'), again)
        for run in ('ge', 'hack'):
            real = next(l for l in lines if l.startswith(f'real {run} '))
            check(f'3. {run}: a real string is itself', real == f'real {run} Hi! none=0', real)

    # 4. the callers that test langGet's answer (v0.6.4 tested each for NULL)
    sites = (
        ('src/game/bondview2.c', 'bondviewFrozenCameraTick', 'langIsNone((u8 *) ptr_random06cam_entry->lang20.lang_ptr)'),
        ('src/game/bondview2.c', 'hudmsgBottomShow', 'langIsNone((const u8 *) mess)'),
        ('src/game/bondview2.c', 'hudmsgTopShow', 'langIsNone((const u8 *) mess)'),
        ('src/game/front.c', 'constructor_menu05_fileselect', 'langIsNone((const u8 *) langp)'),
        ('src/game/front.c', 'gevrCoopStageLabel', 'langIsNone((const u8 *) text)'),
        ('src/game/objective_status.c', 'get_ptr_text_for_watch_breifing_page', 'langIsNone((const u8 *) textptr)'),
        ('port/src/net/net_coop.c', 'coopShowText', 'langIsNone((const u8 *)text)'),
        ('src/game/mpmenu.c', 'mpCalculateAwards', 'langIsNone((const u8 *) harmless)'),
    )
    gone = {'hudmsgBottomShow': 'mess == NULL', 'hudmsgTopShow': 'mess == NULL', 'gevrCoopStageLabel': 'text == NULL',
            'mpCalculateAwards': 'harmless != NULL', 'coopShowText': 'if (!text)'}
    for path, func, test in sites:
        text = read(path)
        # the definition holding the site (bondview2.c keeps the cartridge's own versions under #if)
        found = [text[m.start():text.index('\n}\n', m.start())] for m in
                 re.finditer(r'\n[^\n;]*\b' + re.escape(func) + r'\([^;{]*\)\s*(?:#[^\n]*\n\s*)*\{', text)]
        m = bool(found)
        body = next((b for b in found if test in b), '')
        old = gone.get(func)
        check(f'4. {path} {func} tests langGet\'s answer with langIsNone' + (f', not {old}' if old else ''),
              test in body and not (old and old in body), 'function not found' if not m else '')

    print('FAIL' if failed else 'PASS: GoldenEye\'s missing text is v0.6.4\'s NULL; only a hack\'s run gets the stand-in')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
