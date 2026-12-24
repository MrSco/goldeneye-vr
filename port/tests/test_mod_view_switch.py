"""The headset's view switch (input.c inputViewNext) under a mod held to its play modes.

A mod made for one play mode stays in it while it runs (docs/mod-system.md, Play modes): the
stick hold says why and changes and saves nothing, or from the Diorama passes over the refused
flat screen to Stereo VR. The production function and the production rule
(gevr_modpack.h gevrModPlayModeRefusal) run here over stubs, for every view, mod and match.
"""
import os
import re
import shutil
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def function(source, signature):
    start = source.index(signature)
    end = source.index("\n}\n", start) + 3
    return source[start:end]


FIXTURE = r"""
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
/* MODES */
typedef struct { struct { unsigned playModes; char id[8]; } m; } gevrModInfo;
int VrPlayMode, VrMixedReality;
static gevrModInfo mod = { { 0, "test" } };
static bool playing, online, pve, watching;
static int views, saves, toasts, recentres;
static char toast_[64];
const gevrModInfo *gevrModActive(void) { return playing ? &mod : NULL; }
void vr_mr_recenter(void) { recentres++; }
int gevrLocalViewCount(void) { return views; }
int gevrNetConfigPve(void) { return pve; }
static bool netIsActive(void) { return online; }
static bool netLocalIsPermanentSpectator(void) { return watching; }
static void vrSettingsSave(void) { saves++; }
static void gevrNotifyModeChange(const char *text) { toasts++; snprintf(toast_, sizeof(toast_), "%s", text); }
#define LOGI(...) ((void)0)
#define LOG_NOTE 0
#define sysLogPrintf(...) ((void)0)
/* RULE */
/* VIEW */
static void at(int play, int mixed) { VrPlayMode = play; VrMixedReality = mixed; saves = toasts = recentres = 0; }
static void goes(int play, int mixed, const char *said)
{
    inputViewNext();
    assert(VrPlayMode == play && VrMixedReality == mixed && saves == 1 && toasts == 1 && !strcmp(toast_, said));
}
static void stays(const char *why)
{
    const int play = VrPlayMode, mixed = VrMixedReality;
    inputViewNext();
    assert(VrPlayMode == play && VrMixedReality == mixed && !saves && !recentres && toasts == 1 && !strcmp(toast_, why));
}
int main(void)
{
    int pass;
    views = 1;
    /* no mod, then one for both (and one that does not say): the whole round */
    for (pass = 0; pass < 3; pass++) {
        playing = pass > 0;
        mod.m.playModes = pass == 1 ? GEVR_MOD_PLAY_ALL : 0;
        at(1, 0); goes(1, 2, "View: Diorama"); assert(recentres == 1);
        at(1, 2); goes(0, 0, "View: Flat screen");
        at(0, 0); goes(1, 0, "View: Stereo VR");
    }
    /* for VR: the Diorama is VR, the flat screen is not */
    mod.m.playModes = GEVR_MOD_PLAY_VR;
    at(1, 0); goes(1, 2, "View: Diorama");
    at(1, 2); goes(1, 0, "View: Stereo VR");   /* past the flat screen, not stuck on the table */
    at(0, 0); goes(1, 0, "View: Stereo VR");
    /* where players fight there is no Diorama: the next view is the flat screen, refused; in co-op there is */
    online = true;
    at(1, 0); stays("This mod is for VR");
    at(1, 2); stays("This mod is for VR");   /* Stereo VR is on show, the Diorama kept for later */
    pve = true;
    at(1, 0); goes(1, 2, "View: Diorama");
    online = pve = false;
    /* for the flat screen */
    mod.m.playModes = GEVR_MOD_PLAY_FLAT;
    at(0, 0); stays("This mod is for flat screen");
    at(1, 0); stays("This mod is for flat screen");
    at(1, 2); goes(0, 0, "View: Flat screen");
    puts("ok");
    return 0;
}
"""


def main():
    source = (ROOT / "port/src/input.c").read_bytes().decode().replace("\r\n", "\n")
    header = (ROOT / "port/include/gevr_modpack.h").read_bytes().decode().replace("\r\n", "\n")
    modes = re.findall(r"^#define GEVR_MOD_PLAY_\w+ .*$|^enum \{[^}]*GEVR_MOD_PLAY_[^}]*\};", header, re.M)
    assert modes, "gevr_modpack.h names its play modes"
    text = (FIXTURE.replace("/* MODES */", "\n".join(modes))
            .replace("/* RULE */", function(header, "static inline const char *gevrModPlayModeRefusal("))
            .replace("/* VIEW */", function(source, "static void inputViewNext(void)")))
    with tempfile.TemporaryDirectory() as temp:
        c, exe = Path(temp) / "view.c", Path(temp) / ("view.exe" if os.name == "nt" else "view")
        c.write_bytes(text.encode())
        subprocess.run([shutil.which("gcc") or "cc", "-std=gnu11", "-Wall", "-Werror", str(c), "-o", str(exe)], check=True)
        out = subprocess.run([str(exe)], capture_output=True, text=True, timeout=60)
        assert out.returncode == 0 and out.stdout.strip() == "ok", out.stdout + out.stderr
    print("mod view switch: ok")


if __name__ == "__main__":
    main()
