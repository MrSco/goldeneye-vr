"""Co-op aims by the player's own Auto-aim option (#379).

The getters (bondview2.c currentPlayerGet[XY]AutoAimEnabled) used the
player's option only for getPlayerCount() == 1, else the deathmatch aim table
(g_playerPerm->autoaim, "Sight ON, Auto Aim ON" by default). Online that count
is the whole party, so every co-op player had auto-aim on, whatever the
option said. Co-op plays solo's rules (gevrSoloRules); deathmatch keeps the
match's table.

Builds both production getters with the game's state stubbed and checks solo,
co-op (host or client) and deathmatch, the option on and off.
"""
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
    getters = body(src, "bool currentPlayerGetYAutoAimEnabled(void)") + "\n" + \
        body(src, "bool currentPlayerGetXAutoAimEnabled(void)")
    player = (ROOT / "src/game/player.c").read_text(encoding="utf-8")
    rules = body(player, "s32 gevrSoloRules(void)")
    harness = f"""
#include <stdio.h>
typedef int s32;
typedef int bool;
#define FALSE 0
#define TRUE 1
#define GEVR 1
struct player {{ s32 autoyaimenabled, autoxaimenabled; }};
struct perm {{ s32 autoaim; }};
static struct player s_player, *g_CurrentPlayer = &s_player;
static struct perm s_perm, *g_playerPerm = &s_perm;
static s32 s_players, s_coop;
static s32 getPlayerCount(void) {{ return s_players; }}
static s32 gevrCoopActive(void) {{ return s_coop; }}
static s32 get_cur_playernum(void) {{ return 0; }}
static s32 gevrNetSlotIsBot(s32 slot) {{ (void)slot; return 0; }}
{rules}
{getters}
static int check(const char *what, s32 players, s32 coop, s32 option, s32 table, s32 want)
{{
    s_players = players; s_coop = coop;
    s_player.autoyaimenabled = s_player.autoxaimenabled = option;
    s_perm.autoaim = table;
    if (currentPlayerGetYAutoAimEnabled() != want || currentPlayerGetXAutoAimEnabled() != want) {{
        printf("FAIL: %s: auto-aim %d, want %d\\n", what, currentPlayerGetYAutoAimEnabled(), want);
        return 1;
    }}
    return 0;
}}
int main(void)
{{
    int bad = 0;
    bad += check("solo, option off", 1, 0, 0, 1, 0);
    bad += check("solo, option on", 1, 0, 1, 0, 1);
    bad += check("co-op of 2, option off", 2, 1, 0, 1, 0);
    bad += check("co-op of 4, option on", 4, 1, 1, 0, 1);
    bad += check("deathmatch, the table's on", 2, 0, 0, 1, 1);
    bad += check("deathmatch, the table's off", 2, 0, 1, 0, 0);
    if (!bad) printf("auto-aim: the player's own option in solo and co-op, the match's in deathmatch\\n");
    return bad;
}}
"""
    cc = shutil.which("gcc") or shutil.which("cc")
    assert cc, "no C compiler"
    with tempfile.TemporaryDirectory(prefix="gevr-autoaim-") as temp:
        c, exe = Path(temp) / "autoaim.c", Path(temp) / "autoaim.exe"
        c.write_text(harness, encoding="utf-8")
        subprocess.run([cc, "-std=c99", "-Wall", "-Wno-unused-function", str(c), "-o", str(exe)], check=True)
        result = subprocess.run([str(exe)], capture_output=True, text=True)
        print(result.stdout, end="")
        assert result.returncode == 0, result.stdout + result.stderr


if __name__ == "__main__":
    main()
