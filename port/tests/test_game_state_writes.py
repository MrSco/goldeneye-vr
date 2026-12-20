"""The game's own changing values are the game's to change (#377).

Some of GoldenEye's values change as you play: the watch quickens 10% with each
pause (watch_transition_time, trigger_solo_watch_menu), the clocks tick, the
music's second track fades. Port code that writes one of them every frame
silently undoes the original behaviour: the VR watch kept a copy of the watch's
first speed and put it back each frame, so every pause was as slow as the
first. The #377 audit found no other such write; every write that remains is
the game's own, or the port's undoing only its own change.

Each write (=, +=, ++ ...) to these values is counted per file below, as
reviewed on 2026-11-29. A new one fails this test: make sure it changes the
value only as the game does, or undoes only the port's own change (as
gevrWatchOpeningByGesture now does), then raise the count.
"""
import re
from pathlib import Path
from gevr_sources import repo_files

ROOT = Path(__file__).resolve().parents[2]

WATCHED = ("watch_transition_time", "pause_animation_counter", "pause_watch_related_scaled", "g_ClockTimer",
           "g_GlobalTimer", "g_GlobalTimerDelta", "speedgraphframes", "mTrack2Vol", "g_CheatActivated",
           "g_AppendCheatSinglePlayer")

REVIEWED = {
    ("src/game/bondview.c", "pause_animation_counter"): 1,
    ("src/game/bondview.c", "watch_transition_time"): 1,
    ("src/game/bondview2.c", "pause_animation_counter"): 4,
    ("src/game/bondview2.c", "pause_watch_related_scaled"): 4,
    ("src/game/bondview2.c", "watch_transition_time"): 4,   # the game's 10% a pause; the gesture boost and its undoing
    ("src/game/bondview_r.c", "watch_transition_time"): 1,  # each level's start
    ("src/game/frametiming.c", "speedgraphframes"): 2,
    ("src/game/front.c", "g_AppendCheatSinglePlayer"): 4,   # its start, file select, the mission's saved cheats, update_menu15_cheat (the game's own, hidden from this count until 2026-12-15)
    ("src/game/gevr_footsteps.c", "mTrack2Vol"): 2,         # a hack's own start, as on the N64
    ("src/game/lv.c", "g_ClockTimer"): 5,
    ("src/game/lv.c", "g_GlobalTimer"): 4,
    ("src/game/lv.c", "g_GlobalTimerDelta"): 8,
    ("src/game/options.c", "mTrack2Vol"): 2,
    ("src/game/player.c", "pause_animation_counter"): 1,
}

WRITE = re.compile(r"(?<![\w])(" + "|".join(WATCHED) + r")\s*(?:=(?!=)|\+=|-=|\*=|/=|\+\+|--)")


def writes():
    found = {}
    for top in ("src", "port"):
        for path in repo_files(top + "/**/*"):
            if path.suffix not in (".c", ".cpp", ".h") or "tests" in path.parts:
                continue
            text = path.read_text(encoding="utf-8", errors="replace")
            text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
            text = re.sub(r"//[^\n]*", "", text)
            for m in WRITE.finditer(text):
                key = (path.relative_to(ROOT).as_posix(), m.group(1))
                found[key] = found.get(key, 0) + 1
    return found


def main():
    found = writes()
    problems = []
    for key in sorted(set(found) | set(REVIEWED)):
        have, want = found.get(key, 0), REVIEWED.get(key, 0)
        if have > want:
            problems.append(f"{key[0]}: {have} writes to {key[1]}, {want} reviewed. Does the new one undo the game's "
                            "own change of it (as the watch speed's reset each frame did, #377)?")
        elif have < want:
            problems.append(f"{key[0]}: {have} writes to {key[1]}, {want} reviewed: lower the count here")
    assert not problems, "\n".join(problems)
    print(f"game state writes: {sum(found.values())} writes to {len(WATCHED)} changing values, all reviewed")


if __name__ == "__main__":
    main()
