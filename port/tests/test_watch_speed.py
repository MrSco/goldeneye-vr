"""The watch gets quicker with each pause, as in the N64 game (#377).

GoldenEye starts each level's watch at 0.91 and gains 10% with every pause,
up to 1.7 (trigger_solo_watch_menu). The port's gesture-opened watch
(bondview2.c gevrWatchOpeningByGesture, run every frame) put the speed back
to its first value each frame, so every pause was as slow as the first.

Builds the production function and the game's own speed-up lines (both cut
from bondview2.c) and plays ten pauses: each one is quicker than the last, to
1.7, and a gesture-opened watch's 4x boost goes away when it has opened,
leaving the game's speed where it was.
"""
import re
import shutil
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def body(text, signature):
    start = text.index(signature)
    brace = text.index("{", start)
    depth, end = 1, brace + 1
    while depth:
        depth += {"{": 1, "}": -1}.get(text[end], 0)
        end += 1
    return text[start:end]


def main():
    src = (ROOT / "src/game/bondview2.c").read_text(encoding="utf-8")
    opening = body(src, "static s32 gevrWatchOpeningByGesture(s32 inlevel)\n{")
    speed = re.search(r"#define GEVR_WATCH_OPEN_SPEED [0-9.]+f", src).group(0)
    trigger = body(src, "void trigger_solo_watch_menu(s32 arg0)\n{")
    gain = re.search(r"watch_transition_time \*= 1\.1f;\s*if \(watch_transition_time > 1\.7f\)\s*\{[^}]*\}", trigger)
    assert gain, "trigger_solo_watch_menu no longer speeds the watch up the game's way"

    harness = f"""
#include <stdio.h>
typedef int s32;
typedef float f32;
#define TRUE 1
#define FALSE 0
#define NULL ((void *)0)
struct player {{ s32 watch_animation_state; }};
static struct player s_player, *g_CurrentPlayer = &s_player;
f32 watch_transition_time;
{speed}
s32 g_gevrWatchGesturePending;
static s32 s_gevrWatchByGesture;
static s32 s_gevrGestureWait;
{opening}
static void pauseGain(void) {{ {gain.group(0)} }}

/* one pause: START (the game's gain), the watch's states, then closed again */
static void pauseOnce(s32 gesture, f32 *during)
{{
    *during = 0;
    if (gesture) g_gevrWatchGesturePending = 1;
    gevrWatchOpeningByGesture(1);
    pauseGain();
    for (s32 st = 1; st <= 6; st++) {{
        s_player.watch_animation_state = st;
        for (s32 f = 0; f < 3; f++) {{
            gevrWatchOpeningByGesture(1);
            if (watch_transition_time > *during) *during = watch_transition_time;
        }}
    }}
    s_player.watch_animation_state = 0;
    for (s32 f = 0; f < 3; f++) gevrWatchOpeningByGesture(1);
}}

int main(void)
{{
    f32 last, during;
    watch_transition_time = 0.9090909f;   /* bondview_r.c: each level's start */
    for (s32 f = 0; f < 5; f++) gevrWatchOpeningByGesture(1);
    last = watch_transition_time;
    for (s32 i = 1; i <= 10; i++) {{
        const s32 gesture = i == 4;
        pauseOnce(gesture, &during);
        printf("pause %d%s: %.3f\\n", i, gesture ? " (gesture)" : "", watch_transition_time);
        if (gesture && during < watch_transition_time * {speed.split()[-1]} * 0.99f) {{
            printf("FAIL: the gesture-opened watch was not boosted (%.3f)\\n", during);
            return 1;
        }}
        const f32 least = last * 1.09f < 1.7f ? last * 1.09f : 1.7f;   /* 10% more, to 1.7 */
        if (watch_transition_time < least || watch_transition_time > 1.7001f) {{
            printf("FAIL: pause %d left the watch at %.3f after %.3f\\n", i, watch_transition_time, last);
            return 1;
        }}
        last = watch_transition_time;
    }}
    if (last < 1.6999f) {{ printf("FAIL: ten pauses only reached %.3f\\n", last); return 1; }}
    printf("ten pauses: 0.909 to %.3f, the gesture's boost undone\\n", last);
    return 0;
}}
"""
    cc = shutil.which("gcc") or shutil.which("cc")
    assert cc, "no C compiler"
    with tempfile.TemporaryDirectory(prefix="gevr-watch-speed-") as temp:
        c, exe = Path(temp) / "watch_speed.c", Path(temp) / "watch_speed.exe"
        c.write_text(harness, encoding="utf-8")
        subprocess.run([cc, "-std=c99", "-Wall", "-Werror", str(c), "-o", str(exe)], check=True)
        result = subprocess.run([str(exe)], capture_output=True, text=True)
        print(result.stdout, end="")
        assert result.returncode == 0, result.stdout + result.stderr


if __name__ == "__main__":
    main()
