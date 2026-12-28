"""Players in the game, or views on this screen? (#377)

getPlayerCount() is every player the game has loaded. Online that is the whole
party (and a match loads every slot, so players can drop in) on every machine,
while each screen draws its own one view; a couch match of two or three seats
loads four. Code that means "one view on this screen", "split screen" or "a
quarter of the screen" must ask gevrLocalViewCount() / gevrLocalViewIndex()
(port/src/net/net_core.c) instead. Asking getPlayerCount() held every online
game to 60 fps on a 180 Hz monitor, laid an online deathmatch's ammo counter out
as a quarter screen, cut its pickup messages to split screen's and gave it a
quarter of the glass and debris: all found at once by the #377 audit.

Each comparison of getPlayerCount() with a number is counted per file below,
as reviewed on 2026-11-29: the ones left mean the players in the match (the
game's multiplayer rules and effect cuts, co-op's own checks, loops), or are
paired with netIsActive(). A new one fails this test. Decide what it means:
views on the screen -> gevrLocalViewCount(); players or rules -> add it to the
count here, with the file's reason if it is new.
"""
import re
from pathlib import Path
from gevr_sources import repo_files

ROOT = Path(__file__).resolve().parents[2]

REVIEWED = {
    "port/src/input.c": 4,               # offline couch pads; the gun-fit chord; trigger feel (offline seats); the Diorama asks gevrLocalViewCount
    "port/src/gevr_house_level.c": 1,    # the Diorama's figures' room: solo only, by design
    "port/src/net/net_objects.c": 1,     # ammo crates are networked when the match has players
    "src/game/bondinv.c": 5,             # All Guns' doubling: multiplayer rules
    "src/game/bondview.c": 2,
    "src/game/bondview2.c": 59,          # rules, loops, VR HUD (net-paired; the bottom line's wrap re-centres by the same panel rule); the redraw gates use views; #405 sleeves: a solo mission vs a match's per-player bodies (players); the intro Bond's models read ahead: the solo mission solo_char_load asks for (players)
    "src/game/bondview_r.c": 3,
    "src/game/cheat.c": 1,
    "src/game/chraction.c": 5,
    "src/game/chrprop.c": 2,
    "src/game/debugmenu_handler.c": 2,
    "src/game/explosion.c": 5,           # the N64's multiplayer effect cuts (scorch marks)
    "src/game/file2.c": 1,
    "src/game/gevr_ally.c": 1,
    "src/game/gevr_bodyslots.c": 2,      # the flag scenario
    "src/game/gevr_dam_boat.c": 1,
    "src/game/gevr_forcepull.c": 1,
    "src/game/gevr_ghost.c": 1,
    "src/game/gevr_speedrun.c": 2,       # solo only, by design
    "src/game/gevr_thirdperson.c": 4,    # third person solo; the online Diorama's body: players in the game
    "src/game/gun.c": 7,
    "src/game/gunfire.c": 18,            # casings and the like: multiplayer effect cuts; the ammo counter uses views; the trigger log: this machine's one player
    "src/game/initBondDATA.c": 1,
    "src/game/initexplosioncasing.c": 1, # casings off in multiplayer; the debris pool uses views
    "src/game/lv.c": 3,
    "src/game/mpmenu.c": 1,
    "src/game/player.c": 2,              # gevrMpRules / gevrSoloRules themselves
    "src/game/prop.c": 7,
    "src/game/propobj.c": 5,             # mines stick solo, quantities; the pickup text uses views
    "src/game/radar.c": 1,               # no radar with one player
    "src/game/sky.c": 2,
    "src/game/viewport.c": 3,            # the vanilla sides of #ifdef GEVR
    "src/game/vtxstore.c": 1,
}

COMPARISON = re.compile(r"getPlayerCount\(\)\s*(?:==|!=|<=|>=|<|>)\s*\d|\d\s*(?:==|!=|<=|>=|<|>)\s*getPlayerCount\(\)"
                        r"|MIN\(getPlayerCount\(\)")


def counts():
    found = {}
    for top in ("src", "port"):
        for path in repo_files(top + "/**/*"):
            if path.suffix not in (".c", ".cpp", ".h") or "tests" in path.parts:
                continue
            text = path.read_text(encoding="utf-8", errors="replace")
            text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
            text = re.sub(r"//[^\n]*", "", text)
            n = len(COMPARISON.findall(text))
            if n:
                found[path.relative_to(ROOT).as_posix()] = n
    return found


def main():
    found = counts()
    problems = []
    for path in sorted(set(found) | set(REVIEWED)):
        have, want = found.get(path, 0), REVIEWED.get(path, 0)
        if have > want:
            problems.append(f"{path}: {have} getPlayerCount() comparisons, {want} reviewed. Does the new one mean "
                            "the views on this screen (gevrLocalViewCount) or the players in the game?")
        elif have < want:
            problems.append(f"{path}: {have} getPlayerCount() comparisons, {want} reviewed: lower the count here")
    assert not problems, "\n".join(problems)
    print(f"view count checks: {sum(found.values())} getPlayerCount() comparisons in {len(found)} files, all reviewed")


if __name__ == "__main__":
    main()
