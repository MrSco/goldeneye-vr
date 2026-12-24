"""Every effect of a shot reaches the other screens online, not only the shooter's (2026-12-20).

Online each machine fires the other players' copies, and the host's and guests'
bots, in an undrawn view pass (lv.c gevrViewPass). gunfire.c gunUpdateAndFire
runs only for a view drawn on this machine, so whatever a shot makes there, a
copy's shot never made: the tracer was missing on every teammate's screen (owner
2026-12-20: "can't see coop teammates shot tracers... just their bullet
impacts"; test_coop_tracers_play.py plays it), and bots' grenades and rockets
never left the hand (2026-12-03, test_bot_projectiles.py).

This is the class guard. Each call in gunUpdateAndFire that makes something the
other players see (a beam, a casing, a projectile, a light, a sound, a spark,
smoke, an explosion, a decal) must be in ROUTES, which says how a copy's shot
gets it, and each route is checked here:
 - the tracer: gevrViewPass brackets the copy's trace with gevrCopyBeamBegin
   and gevrCopyBeamEnd, which makes the body's beam for the guns gunUpdateAndFire
   gives one (the same list), and the drawn view draws the other players' beams;
 - casings: none in any game of two players or more, for anyone (the cartridge's
   own rule, sub_GAME_7F068508's first test), so a copy needs none;
 - projectiles: a bot's pass launches them (gevrUnseenHandFire), a human's come
   over the net from its owner (NET_MSG_PROJECTILE);
 - the muzzle flash's light: the copy's body lights it (gevrDlightChrGunFlash),
   from the flash flag the per-player tick sets.
And the effects made outside gunUpdateAndFire, in the per-player tick that copies
run too: the gunfire sound (placed at the copy, gevrPlaceRemoteGunSound) and the
flash on the body's gun (chrSetFiring).
"""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
GAME = ROOT / "src/game"

# a call in gunUpdateAndFire that makes something the other players see
EFFECT = re.compile(r"beam|casing|7F068508|projectile|dlight|snd|sfx|sound|explo|spark|smoke|decal|splat|tracer|impact",
                    re.I)
# each such call, and how a copy's shot gets it (the test below that checks it)
ROUTES = {
    "gunCreateBeamForHand": "test_copy_pass_makes_the_tracer",
    "sub_GAME_7F068508": "test_no_casings_in_any_multiplayer_game",
    "gunLaunchHandProjectile": "test_copy_projectiles_launch",
    "gevrDlightPlayerGunFlash": "test_copy_flash_lights_from_its_body",
}


def read(name):
    return (GAME / name).read_text(encoding="utf-8", errors="replace")


def strip_comments(text):
    return re.sub(r"//[^\n]*|/\*.*?\*/", " ", text, flags=re.S)


def bodies(text, name):
    """every definition of the function name in text, its body from the brace"""
    out = []
    for m in re.finditer(r"^[A-Za-z_][\w \*]*?\b" + name + r"\s*\([^;{)]*\)\s*\{", text, re.M):
        depth = 0
        for i in range(m.end() - 1, len(text)):
            if text[i] == "{":
                depth += 1
            elif text[i] == "}":
                depth -= 1
                if depth == 0:
                    out.append(text[m.end() - 1:i + 1])
                    break
    return out


def body(text, name):
    found = bodies(text, name)
    if not found:
        raise AssertionError(f"{name} not found")
    return found[0]


def calls(text):
    return set(re.findall(r"\b([A-Za-z_]\w*)\s*\(", text)) - {"if", "while", "for", "switch", "return", "sizeof"}


class CopyShotEffects(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.gunfire = strip_comments(read("gunfire.c"))
        cls.fire = body(cls.gunfire, "gunUpdateAndFire")

    def test_every_effect_in_gunUpdateAndFire_has_a_route(self):
        effects = {c for c in calls(self.fire) if EFFECT.search(c)}
        self.assertEqual(sorted(effects - set(ROUTES)), [],
                         "gunUpdateAndFire makes an effect only a drawn view runs: give copies' shots it "
                         "(lv.c gevrViewPass) and add its route to ROUTES")
        self.assertEqual(sorted(set(ROUTES) - effects), [], "ROUTES names a call gunUpdateAndFire no longer makes")

    def test_copy_pass_makes_the_tracer(self):
        lv = strip_comments(read("lv.c"))
        vp = body(lv, "gevrViewPass")
        traced = vp[vp.index("gevrSetCopyTrace(TRUE"):vp.index("gevrSetCopyTrace(FALSE")]
        self.assertRegex(traced, r"^[^{]*?if\s*\(\s*islocal\s*\)", "gevrViewPass: the local trace first")
        copy = traced[traced.find("else"):]
        found = [re.search(n + r"\s*\(\s*hand\b", copy) for n in ("gevrCopyBeamBegin", "chraiCheckUseHeldItem",
                                                                    "gevrCopyBeamEnd")]
        order = [m.start() if m else -1 for m in found]
        self.assertTrue(all(i >= 0 for i in order) and order == sorted(order),
                        "the copy's trace (chraiCheckUseHeldItem) must sit between gevrCopyBeamBegin and gevrCopyBeamEnd")
        self.assertIn("s_gevrTracerSet", body(self.gunfire, "gunSetTracerTarget"),
                      "gunSetTracerTarget must note the hit for gevrCopyBeamEnd")
        end = body(self.gunfire, "gevrCopyBeamEnd")
        self.assertRegex(end, r"CapBeamLengthAndDecideIfRendered\s*\(\s*&chr->beams\[hand\]",
                         "gevrCopyBeamEnd must make the body's beam")
        # the drawn view draws the other players' body beams, and their timers run
        tracers = strip_comments(read("propobj.c"))
        self.assertRegex(body(tracers, "weaponRenderTracers"), r"sub_GAME_7F061E18\s*\(\s*gdl\s*,\s*&chr2->beams\[")
        self.assertRegex(body(strip_comments(read("chrprop.c")), "chrpropTick"), r"gunAdvanceBeamTimer\s*\(\s*&[^)]*beams\[")

    def test_copy_beam_guns_match_gunUpdateAndFire(self):
        """the guns whose shot makes a beam, the same on the shooter's screen and the others'"""
        first = self.fire.find("gunCreateBeamForHand(")
        last = self.fire.rfind("gunCreateBeamForHand(")
        start = self.fire.rfind("switch", 0, first)
        fire_guns = set(re.findall(r"case\s+(ITEM_\w+)\s*:", self.fire[start:last]))
        copy_guns = set(re.findall(r"case\s+(ITEM_\w+)\s*:", body(self.gunfire, "gevrCopyBeamEnd")))
        self.assertTrue(fire_guns, "no beam list found in gunUpdateAndFire")
        self.assertEqual(sorted(fire_guns ^ copy_guns), [],
                         "gevrCopyBeamEnd's guns differ from gunUpdateAndFire's beam list")

    def test_no_casings_in_any_multiplayer_game(self):
        found = bodies(self.gunfire, "sub_GAME_7F068508")
        self.assertTrue(found, "sub_GAME_7F068508 not found")
        for b in found:
            self.assertRegex(b, r"getPlayerCount\s*\(\s*\)\s*>=\s*2[\s)]*\{?\s*return\s*;",
                             "casings: the cartridge makes none with two players or more; if they come back, "
                             "copies' shots need them too")

    def test_copy_projectiles_launch(self):
        self.assertIn("gunLaunchHandProjectile", calls(body(self.gunfire, "gevrUnseenHandFire")))
        self.assertIn("gevrUnseenHandFire", calls(body(strip_comments(read("lv.c")), "gevrViewPass")))
        net = (ROOT / "port/src/net/net_core.c").read_text(encoding="utf-8", errors="replace")
        self.assertRegex(net, r"netbufWriteU8\s*\(\s*&buf\s*,\s*NET_MSG_PROJECTILE\s*\)")
        self.assertRegex(net, r"case\s+NET_MSG_PROJECTILE\s*:")

    def test_copy_flash_lights_from_its_body(self):
        self.assertIn("gevrDlightChrGunFlash", calls(strip_comments(read("propobj.c"))))
        self.assertRegex(strip_comments(read("bondview2.c")),
                         r"chrSetFiring\s*\(\s*chr\s*,\s*GUNRIGHT\s*,\s*ppointers\[index\]->hands\[GUNRIGHT\]\.field_87D\s*\)")

    def test_sound_and_flash_tick_for_every_player(self):
        """gunTickHandState plays the shot's sound and sets the flash flag; it runs in
        bondviewProcessInput, every player's tick, the copies' included"""
        hs = body(self.gunfire, "gunTickHandState")
        self.assertIn("gevrPlaceRemoteGunSound", calls(hs), "the gunfire sound must be placed at a copy")
        self.assertIn("field_87D", hs)
        self.assertIn("gunTickHandState", calls(body(self.gunfire, "gunTickGameplay")))
        self.assertIn("gunTickGameplay", calls(body(strip_comments(read("bondview2.c")), "bondviewProcessInput")))


if __name__ == "__main__":
    unittest.main()
