"""The host's HOST DELAY CAP (hit equalization), built natively from src/game/mpmenu.c:

the launcher's slider took any cap from 0 to 80 ms (net_core.c clamps to that). The
pause window's row steps 0..80 in 5 ms, and a saved cap between two (12, 37) is one of
its choices, shown and kept until it is stepped; the steps stop at 0 and 80, and the
equalization's on/off stays as it was. The list the pause window shows and picks from
(gevrPauseChoiceInfo, gevrPauseChoice) is the same one."""
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def function(source, signature):
    start = source.index(signature)
    brace = source.index('{', start)
    end, depth = brace + 1, 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}')
        end += 1
    return source[start:end]


menu = (ROOT / 'src/game/mpmenu.c').read_text(encoding='utf-8')
fixture = '''#include <assert.h>
#include <stdio.h>
#include <string.h>
typedef int s32;
static int on = 1;
static unsigned capMs;
/* net_core.c's own pair, as it clamps */
static void netSetHostEqualization(int enabled, unsigned cap) { on = enabled != 0; capMs = cap > 80 ? 80 : cap; }
static int netGetHostEqualization(unsigned *cap) { if (cap) *cap = capMs > 80 ? 80 : capMs; return on; }
''' + function(menu, 'static int hostCapChoices(') + '\n'
fixture += function(menu, 'static int hostCapIndex(') + '\n'
fixture += function(menu, 'static void rowEqualizationCapStep(s32 dir)') + '\n'
fixture += function(menu, 'static void rowEqualizationCapValue(') + '\n'
fixture += r'''
static int has(unsigned v) { unsigned c[18]; int n = hostCapChoices(c); for (int i = 0; i < n; i++) if (c[i] == v) return 1; return 0; }
static int count(void) { unsigned c[18]; return hostCapChoices(c); }
int main(void) {
    char text[16];
    /* every 5 ms from 0 to 80, in order */
    capMs = 40; assert(count() == 17);
    { unsigned c[18]; hostCapChoices(c); for (int i = 0; i < 17; i++) assert(c[i] == (unsigned)i * 5); assert(c[hostCapIndex(c, 17)] == 40); }
    /* a saved 12 shows (and the value says so) and stays until stepped; then the 5 ms steps */
    capMs = 12; assert(count() == 18 && has(12));
    { unsigned c[18]; int n = hostCapChoices(c); assert(c[hostCapIndex(c, n)] == 12 && c[3] == 12); }
    rowEqualizationCapValue(text, sizeof(text)); assert(strcmp(text, "12ms") == 0);
    rowEqualizationCapStep(1); assert(capMs == 15 && on == 1);
    capMs = 12; rowEqualizationCapStep(-1); assert(capMs == 10);
    capMs = 37; rowEqualizationCapStep(1); assert(capMs == 40);
    capMs = 37; rowEqualizationCapStep(-1); assert(capMs == 35);
    /* 1 ms and 79 ms: kept beside their neighbours */
    capMs = 1; assert(count() == 18 && has(1) && has(0) && has(5));
    capMs = 79; assert(count() == 18 && has(79) && has(80));
    /* the ends stop, as the slider did */
    capMs = 0; rowEqualizationCapStep(-1); assert(capMs == 0);
    capMs = 80; rowEqualizationCapStep(1); assert(capMs == 80);
    /* from 0 every step is reachable to 80, then back */
    capMs = 0; for (int i = 1; i <= 16; i++) { rowEqualizationCapStep(1); assert(capMs == (unsigned)i * 5); }
    for (int i = 15; i >= 0; i--) { rowEqualizationCapStep(-1); assert(capMs == (unsigned)i * 5); }
    /* the step keeps the switch as it is */
    on = 0; capMs = 20; rowEqualizationCapStep(1); assert(on == 0 && capMs == 25);
    /* a pick in the list comes as its steps (gevrPauseSelect: index - current) */
    on = 1; capMs = 12; rowEqualizationCapStep(17 - 3); assert(capMs == 80);
    return 0;
}
'''
# the pause window's list is the same choices (no table of its own)
info = function(menu, 'static int gevrPauseChoiceInfo(')
choice = function(menu, 'const char *gevrPauseChoice(int id,int index)')
for name, body in (('gevrPauseChoiceInfo', info), ('gevrPauseChoice', choice)):
    part = body[body.index('"HOST DELAY CAP"'):]
    part = part[:part.index('}')]
    assert 'hostCapChoices(' in part, f'{name}: HOST DELAY CAP does not list hostCapChoices'
    assert not re.search(r'\{\s*20\s*,\s*40', part), f'{name}: a fixed list of caps'
with tempfile.TemporaryDirectory(prefix='gevr-hostcap-') as temp:
    source, exe = Path(temp) / 'cap.c', Path(temp) / 'cap.exe'
    source.write_text(fixture, encoding='utf-8')
    subprocess.run([shutil.which('gcc') or 'gcc', '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter',
                    '-Wno-unused-function', str(source), '-o', str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
print('PASS: the host delay cap takes 0 to 80 ms, keeps a saved one between steps, and the pause list is the same')
