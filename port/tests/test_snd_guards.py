"""Search and destroy's guards that live in the game's own code (the rules are net_snd.h's, test_multiplayer.py).

a. The dead wait for the next round on every respawn path (review of the
   launcher batch, 2026-12-05): the death screen applied gevrSndHoldsDead() to
   its own respawn only, so a dead player who held A, Z or START after the fade
   came back in the same round. The guard is in mp_respawn_handler, which every
   ask goes through (the death screen's, a button after the fall, a bot's);
   only the round's respawn (mp_respawn_handler_round) and a copy's
   (mp_respawn_handler_net) go past it. This fails when the guard goes, or when
   another path calls mp_respawn_handler_internal itself.
"""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
BONDVIEW2 = ROOT / "src/game/bondview2.c"


def function(text, signature):
    start = text.index(signature)
    brace = text.index("{", start)
    depth, end = 1, brace + 1
    while depth:
        depth += (text[end] == "{") - (text[end] == "}")
        end += 1
    return text[start:end]


def strip_comments(text):
    return re.sub(r"//[^\n]*|/\*.*?\*/", " ", text, flags=re.S)


class SndGuards(unittest.TestCase):
    def test_a_the_dead_wait_on_every_respawn_path(self):
        src = strip_comments(BONDVIEW2.read_text(encoding="utf-8"))
        body = function(src, "void mp_respawn_handler(void)")
        guard = re.search(r"if\s*\(\s*g_CurrentPlayer->bonddead\s*&&\s*gevrSndHoldsDead\(\)\s*\)\s*\{?\s*return;", body)
        self.assertTrue(guard, "mp_respawn_handler respawns a dead Search and destroy player mid-round")
        self.assertLess(guard.start(), body.index("mp_respawn_handler_internal("), "the guard comes after the respawn")
        # every caller of the internal respawn: the guarded one, the round's, a copy's
        callers = []
        for m in re.finditer(r"\bmp_respawn_handler_internal\s*\(", src):
            if re.match(r"[ \t]*static\s+void\s*$", src[src.rfind("\n", 0, m.start()) + 1:m.start()]):
                continue   # its definition or declaration
            head = src.rfind("\n{", 0, m.start())   # the function it is called in
            callers.append(src[src.rfind("\n", 0, head) + 1:head].strip())
        self.assertEqual(sorted(callers), sorted(["void mp_respawn_handler(void)", "void mp_respawn_handler_round(void)",
                                                  "void mp_respawn_handler_net(s32 pad_index, f32 theta)"]),
                         "a respawn path that does not go through mp_respawn_handler's guard")


if __name__ == "__main__":
    unittest.main()
