"""The pause window's player list fits each name to its column (port/vr/gevr_fit_text.h gevrFitText, compiled
as written over a fixed-width measure). Owner, 2026-12-05: a bot's name cut to "Trevelyan (B" by a fixed
14-character cut. A name that fits stays whole (the bots' longest, every width the column has from 120 pixels);
a name too long ends "..." with no space before it, the host's " *" kept whole; and at every width the text
is within its room, down to "..." alone. The list draws through it (gevr_pause_widgets.h: no fixed cut left)."""
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[2]
widgets = (root / 'port/vr/gevr_pause_widgets.h').read_text(encoding='utf-8')

failures = []
if re.search(r'%\.\d+s%s(##pm%d)?",p\.name', widgets):
    failures.append('the player list still cuts names at a fixed length')
if widgets.count('gevrFitText(') < 1:
    failures.append('the player list does not fit its names (gevrFitText)')

fixture = r'''
#include "gevr_fit_text.h"
#include <cstdio>
#include <cstring>
static int failures;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: " __VA_ARGS__); printf("\n"); failures++; } } while (0)
/* every glyph 7 pixels wide */
static float measure(const char *s) { return 7.0f * (float)strlen(s); }

int main()
{
    static const char *const names[] = { "Trevelyan", "Inspector Inkwell", "Sergeant Sprocket", "Commander Crouton",
                                         "Natalya", "AGENT 4462 (2)", "A very long player name here", "Q" };
    char out[96];

    /* the longest bot name whole in a 140-pixel column (20 glyphs) and wider */
    for (float w = 140; w <= 400; w += 1) {
        gevrFitText(out, sizeof(out), "Inspector Inkwell", "", w, measure);
        CHECK(!strcmp(out, "Inspector Inkwell"), "%g: %s", w, out);
        gevrFitText(out, sizeof(out), "Trevelyan", " *", w, measure);
        CHECK(!strcmp(out, "Trevelyan *"), "%g: %s", w, out);
    }
    /* cut: "...", no space before it, the mark whole, within the room */
    gevrFitText(out, sizeof(out), "Commander Crouton", " *", 7 * 14, measure);
    CHECK(!strcmp(out, "Commander... *"), "%s", out);
    gevrFitText(out, sizeof(out), "A very long player name here", "", 7 * 12, measure);
    CHECK(!strcmp(out, "A very lo..."), "%s", out);
    for (int i = 0; i < (int)(sizeof(names) / sizeof(names[0])); i++) {
        for (float w = 0; w <= 300; w += 1) {
            gevrFitText(out, sizeof(out), names[i], " *", w, measure);
            const int whole = measure(names[i]) + measure(" *") <= w;
            CHECK(whole ? !strncmp(out, names[i], strlen(names[i])) : strstr(out, "...") != nullptr, "%s at %g: %s", names[i], w, out);
            CHECK(measure(out) <= w || !strcmp(out, "... *"), "%s at %g over: %s", names[i], w, out);
            CHECK(strstr(out, " ...") == nullptr, "%s at %g: a space before the cut: %s", names[i], w, out);
            CHECK(!strcmp(out + strlen(out) - 2, " *"), "%s at %g: the mark: %s", names[i], w, out);
        }
    }
    if (failures) { printf("%d failures\n", failures); return 1; }
    printf("PASS: names whole when they fit, cut with ... and the mark kept, within their room\n");
    return 0;
}
'''

compiler = shutil.which('g++') or shutil.which('clang++') or shutil.which('c++')
if compiler is None:
    print('FAIL: no C++ compiler (g++ or clang++)')
    sys.exit(1)
with tempfile.TemporaryDirectory(prefix='gevr-fit-names-') as tmp:
    src = Path(tmp) / 'fit_names.cpp'
    exe = Path(tmp) / 'fit_names.exe'
    src.write_text(fixture)
    built = subprocess.run([compiler, '-std=c++17', '-Wall', '-Werror', '-Wno-unused-function',
                            '-I', str(root / 'port/vr'), str(src), '-o', str(exe)])
    ran = subprocess.run([str(exe)]) if built.returncode == 0 else built
for f in failures:
    print('FAIL: ' + f)
if failures or ran.returncode != 0:
    sys.exit(1)
print('PASS')
