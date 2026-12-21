"""Every shooter that fires on one machine and shows on another draws its tracer there (2026-12-20).

Owner 2026-12-20: "I assume that you fixed it generically so that tracers online
just work across the board, right?" Not for guards: in co-op and Horde the host
runs the guards' fire (chraction.c chrlvFireWeaponRelated makes the beam), and a
client's puppets mirrored only the shot's flash and sound (NET_CHR_FIRE_*), so
the client never saw a guard's tracer (test_coop_guard_tracers_play.py plays
it). Other players and bots were already right (test_copy_shot_effects.py,
test_online_tracers_play.py).

This is the class guard. Every place the game makes a beam must be in MAKERS,
which says how the other machines get that shooter's tracer, and each route is
checked here:
 - the players (gunCreateBeamForHand) and their copies (gevrCopyBeamEnd): every
   other player's and every bot's shot fires again on each machine in an
   undrawn view pass (lv.c gevrViewPass), test_copy_shot_effects.py;
 - the guards (chrlvFireWeaponRelated): the host sends each beam's hit with the
   guard's state (gevrCoopGuardBeam -> NET_CHR_BEAM_*), and the client's puppet
   makes the same beam from it (coopPuppetBeam);
 - the autoguns: every machine runs them (propobj.c, the first player's pass;
   every machine runs every player's pass), so each makes its own beam.
"""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SOURCES = sorted((ROOT / "src/game").glob("*.c")) + sorted((ROOT / "port/src/net").glob("*.c"))

# (file, the function that makes a beam) -> the test that checks how the other machines get it
MAKERS = {
    ("gunfire.c", "gunCreateBeamForHand"): "test_players_and_bots_fire_again_on_every_machine",
    ("gunfire.c", "gevrCopyBeamEnd"): "test_players_and_bots_fire_again_on_every_machine",
    ("chraction.c", "chrlvFireWeaponRelated"): "test_guard_beams_cross_the_net",
    ("net_coop.c", "coopPuppetBeam"): "test_guard_beams_cross_the_net",
    ("propobj.c", "autogun"): "test_autoguns_run_on_every_machine",
}

FUNC = re.compile(r"^[A-Za-z_][\w \*]*?\b(\w+)\s*\([^;{)]*\)\s*\{", re.M)


def read(path):
    return path.read_text(encoding="utf-8", errors="replace")


def strip_comments(text):
    return re.sub(r"//[^\n]*|/\*.*?\*/", " ", text, flags=re.S)


def body(text, name):
    m = re.search(r"^[A-Za-z_][\w \*]*?\b" + name + r"\s*\([^;{)]*\)\s*\{", text, re.M)
    if not m:
        raise AssertionError(f"{name} not found")
    depth = 0
    for i in range(m.end() - 1, len(text)):
        depth += {"{": 1, "}": -1}.get(text[i], 0)
        if depth == 0:
            return text[m.end() - 1:i + 1]
    raise AssertionError(f"{name}: no end")


def enclosing(text, at):
    names = [m.group(1) for m in FUNC.finditer(text) if m.start() < at]
    return names[-1] if names else None


def beam_makers():
    """(file, function) of each call that fills a beam: CapBeamLengthAndDecideIfRendered,
    and the autogun's own beam (propobj.c fills autogun->beam by hand)"""
    found = {}
    for path in SOURCES:
        text = strip_comments(read(path))
        for m in re.finditer(r"\bCapBeamLengthAndDecideIfRendered\s*\(\s*&", text):
            found.setdefault((path.name, enclosing(text, m.start())), m.start())
        for m in re.finditer(r"=\s*autogun->beam\s*;", text):
            found.setdefault((path.name, "autogun"), m.start())
    return found


class RemoteShooterTracers(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.net = strip_comments(read(ROOT / "port/src/net/net_coop.c"))
        cls.proto = strip_comments(read(ROOT / "port/src/net/net_protocol.h"))

    def test_every_beam_maker_has_a_route(self):
        makers = set(beam_makers())
        self.assertEqual(sorted(makers - set(MAKERS)), [],
                         "a shooter makes a beam with no route to the other machines: make the other screens "
                         "draw it, then add it to MAKERS")
        self.assertEqual(sorted(set(MAKERS) - makers), [], "MAKERS names a beam maker that is gone")

    def test_players_and_bots_fire_again_on_every_machine(self):
        """the copy route itself is test_copy_shot_effects.py's; here, that every other player
        and every bot reaches it"""
        lv = strip_comments(read(ROOT / "src/game/lv.c"))
        vp = body(lv, "gevrViewPass")
        self.assertRegex(vp, r"gevrCopyBeamBegin\s*\(\s*hand\b[\s\S]*chraiCheckUseHeldItem\s*\(\s*hand\b[\s\S]*"
                             r"gevrCopyBeamEnd\s*\(\s*hand\b")
        self.assertRegex(lv, r"gevrViewPass\s*\(\s*playernum\s*,\s*GUNRIGHT\s*\)",
                         "every remote or bot player's pass, the right hand")
        self.assertRegex(lv, r"gevrViewPass\s*\(\s*playernum\s*,\s*GUNLEFT\s*\)", "and the left")
        gunfire = strip_comments(read(ROOT / "src/game/gunfire.c"))
        self.assertRegex(body(gunfire, "gunCreateBeamForHand"),
                         r"CapBeamLengthAndDecideIfRendered\s*\(\s*&chr->beams\[hand\]",
                         "the shooter's own body beam, which the other local screens draw")

    def test_guard_beams_cross_the_net(self):
        chraction = strip_comments(read(ROOT / "src/game/chraction.c"))
        fire = body(chraction, "chrlvFireWeaponRelated")
        m = re.search(r"CapBeamLengthAndDecideIfRendered\s*\(\s*&self->beams\[hand\]\s*,[^;]*,\s*&(\w+)\s*\)\s*;"
                      r"\s*(?:#\s*ifdef\s+GEVR\s*)?gevrCoopGuardBeam\s*\(\s*self\s*,\s*hand\s*,\s*&(\w+)\s*\)", fire)
        self.assertTrue(m, "chrlvFireWeaponRelated: each guard beam the host makes goes to the clients "
                           "(gevrCoopGuardBeam right after CapBeamLengthAndDecideIfRendered)")
        self.assertEqual(m.group(1), m.group(2), "gevrCoopGuardBeam must send the beam's own hit")
        # the host keeps the hit until the guard's next state goes out, and sends it with it
        self.assertRegex(body(self.net, "gevrCoopGuardBeam"), r"netIsHost\s*\(\s*\)")
        self.assertRegex(body(self.net, "gevrCoopGuardBeam"), r"fresh\s*=\s*(true|TRUE|1)")
        collect = body(self.net, "coopCollect")
        for flag in ("NET_CHR_BEAM_RIGHT", "NET_CHR_BEAM_LEFT"):
            self.assertIn(flag, collect, f"coopCollect must set {flag}")
        self.assertRegex(body(self.net, "coopChanged"), r"NET_CHR_BEAM_", "a state with a beam always goes out")
        # every fire flag the wire carries has its beam
        fires = re.findall(r"NET_CHR_FIRE_(\w+)\s*=", self.proto)
        beams = re.findall(r"NET_CHR_BEAM_(\w+)\s*=", self.proto)
        self.assertTrue(fires)
        self.assertEqual(sorted(fires), sorted(beams), "each NET_CHR_FIRE_* hand needs its NET_CHR_BEAM_*")
        self.assertRegex(body(self.proto, "netbufWriteChrState"), r"NET_CHR_BEAM_[\s\S]*beam\[")
        self.assertRegex(body(self.proto, "netbufReadChrState"), r"NET_CHR_BEAM_[\s\S]*beam\[")
        # the client's puppet makes the same beam, which its drawn view draws and its tick runs out
        self.assertRegex(body(self.net, "netCoopPuppetTick"), r"coopPuppetBeam\s*\(")
        self.assertRegex(body(self.net, "coopPuppetBeam"), r"CapBeamLengthAndDecideIfRendered\s*\(\s*&chr->beams\[hand\]")
        render = body(strip_comments(read(ROOT / "src/game/propobj.c")), "weaponRenderTracers")
        self.assertRegex(render, r"PROP_TYPE_CHR[\s\S]*sub_GAME_7F061E18\s*\(\s*gdl\s*,\s*&chr->beams\[0\]")
        self.assertRegex(strip_comments(read(ROOT / "src/game/chrprop.c")),
                         r"PROP_TYPE_CHR\s*\)\s*\{[^}]*gunAdvanceBeamTimer\s*\(\s*&chr->beams\[0\]")

    def test_autoguns_run_on_every_machine(self):
        propobj = strip_comments(read(ROOT / "src/game/propobj.c"))
        at = beam_makers()[("propobj.c", "autogun")]
        before = propobj[:at]
        gate = before.rfind("if (isSimOwner)")
        self.assertGreater(gate, before.rfind("PROPDEF_AUTOGUN") - 400, "the autogun's beam is made in its sim")
        self.assertIn("PROPDEF_AUTOGUN", propobj[gate:at])
        # the sim runs in the first player's pass, which every machine runs; a host-only gate
        # would leave the clients without the autogun's tracer
        self.assertRegex(before, r"isSimOwner\s*=\s*get_player_position_in_shuffled\s*\(\s*get_cur_playernum\s*\(\s*\)\s*\)\s*==\s*0")
        self.assertNotRegex(propobj[gate:at], r"netIsHost|netIsActive",
                            "the autogun's fire is gated to one machine: its tracer must reach the others")
        net = strip_comments(read(ROOT / "port/src/net/net_core.c")) + self.net
        self.assertNotRegex(net, r"PROPDEF_AUTOGUN", "autoguns went on the wire: give their beam a route there")


if __name__ == "__main__":
    unittest.main()
