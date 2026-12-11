"""Co-op: a list's guard takes a setup object on every screen (AI_ChrEquipObject).

Only the host runs the level's lists. Facility's Dr. Doak takes the door decoder
as he spawns (chr_equip_object on himself), and a teammate's decoder stayed on
the floor: the co-op play test's keydrop scenario found "host 4, client 5" things
lying. The host now names the object (setup index) and the guard (host slot,
body, head); the teammate's guard takes its copy through the same code. This
builds the production AI cases (chrai.c), chraiEquipObject and net_coop.c's
equip section around a stubbed world, plus a source audit of the class: every
list command that moves, reparents, drops, collects or destroys a setup object
names how the others hear of it.
"""
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
from test_reinforcements import block

ROOT = Path(__file__).resolve().parents[2]
coop = (ROOT / "port/src/net/net_coop.c").read_text(encoding="utf-8")
ai = (ROOT / "src/game/chrai.c").read_text(encoding="utf-8")
propobj = (ROOT / "src/game/propobj.c").read_text(encoding="utf-8")
core = (ROOT / "port/src/net/net_core.c").read_text(encoding="utf-8")
chr_c = (ROOT / "src/game/chr.c").read_text(encoding="utf-8")


def between(text, start, end):
    at = text.index(start)
    return text[at:text.index(end, at)]


# ---- the class: each list command that changes a setup object's place or owner ----
run = ai[ai.index("void                   ai(PropDefHeaderRecord *Entityp"):]
cases = dict(re.findall(r"\n                case (AI_\w+):[^\n]*\n(                \{.*?\n                \})", run, re.S))
# what changes where an object is, who holds it, or whether it is there
MUTATORS = ("chrpropReparent", "objDetach", "chraiEquipObject", "propPickupByPlayer", "propobjSetDropped",
            "chrDropItems", "objApplyDamage", "sub_GAME_7F04088C", "objFree", "chrDropItem(")
scripted = set(re.findall(r"case (AI_\w+):", block(coop, "static int coopScriptAllowed(u8 op)")))
# how each one reaches the other screens
HEARD = {
    "AI_ChrEquipObject": "gevrCoopChrEquippedObject(obj, chr)",       # NET_COOP_GUN_EQUIP
    "AI_BondCollectObject": "netSendHostObjectPickup(obj, op)",       # NET_OBJECT_PICKUP from the host
}
# drops: the guard's tick drops it through objDrop, which tells the party (gevrCoopGuardDropped)
DROPPED = {"AI_DropObject", "AI_ChrDropAllConcealedItems", "AI_ChrDropAllHeldItems"}
# a grenade made for the throw (Cradle): a pool object, the guard's grenade path, not a setup object
POOL = {"AI_TRYDroppingItem"}
found = set()
for name, body in cases.items():
    if not any(m in body for m in MUTATORS):
        continue
    found.add(name)
    if name in scripted:
        continue   # NET_MSG_COOP_SCRIPT replays it on the others' copy (#216)
    if name in HEARD:
        assert HEARD[name] in body, f"{name}: the others are not told ({HEARD[name]})"
    elif name in DROPPED:
        assert "propobjSetDropped" in body or "chrDropItems" in body, name
    else:
        assert name in POOL, f"{name} changes a setup object on the host only: how do the others hear of it?"
assert {"AI_ChrEquipObject", "AI_BondCollectObject", "AI_DropObject", "AI_DestroyObject", "AI_MoveObject",
        "AI_ChrDropAllConcealedItems", "AI_ChrDropAllHeldItems"} <= found, found
assert "AI_DestroyObject" in scripted and "AI_MoveObject" in scripted
drop = block(propobj, "s32 objDrop(")
assert "gevrCoopGuardDropped(" in drop, "objDrop no longer tells the party about a guard's drop"

# a joiner hears it in its roster, after the guards are made; a client retries until its guard is made
roster = block(coop, "static void coopSendRoster(int slot)\n{")
assert "coopEquipSendRoster(slot);" in roster and roster.index("coopEquipSendRoster(slot);") > roster.index("coopWriteSpawn(&buf")
assert "coopRetryEquips();" in block(coop, "void netCoopReviveTick(void)\n{")
assert "coopEquipReset();" in block(coop, "void netCoopStageLoaded(void)\n{")

# ---- the apply path, built ----
gun_case = coop[coop.index("        case NET_MSG_COOP_GUN:"):]
gun_case = gun_case[:gun_case.index("            break;") + len("            break;")]
parts = {
    "CHR_LIVE": block(coop, "static int coopChrLive(const ChrRecord *chr)\n{"),
    "HEADER_SLOT": block(coop, "static void coopHeaderSlot(struct netbuf *b, u8 type, int slot)\n{"),
    "EQUIP_OBJECT": block(ai, "void chraiEquipObject(ObjectRecord *obj, ChrRecord *chr)\n{"),
    "EQUIP_SECTION": between(coop, "/*\n * A list gives a guard a setup object", "/*\n * chr.c chrTick, on a client"),
    "GUN_CASE": gun_case,
    "EQUIP_CASE": "case AI_ChrEquipObject:\n" + block(ai, "case AI_ChrEquipObject:\n                {")[len("case AI_ChrEquipObject:\n"):],
    "COLLECT_CASE": "case AI_BondCollectObject:\n" + block(ai, "case AI_BondCollectObject:\n                {")[len("case AI_BondCollectObject:\n"):],
    # the others' side of a pickup (NET_MSG_OBJECT_STATE) and a local one's send
    "PICKUP_RX": block(core, "if (action == NET_OBJECT_PICKUP) {"),
    "PICKUP_TX": block(core, "void netSendObjectPickup(ObjectRecord *obj, s32 tickop) {"),
    "DROP_ITEMS": block(chr_c, "void chrDropItems(ChrRecord *self)\n{"),
}
fixture = (ROOT / "port/tests/coop_equip_native.c").read_text(encoding="utf-8")
for marker, code in parts.items():
    assert "/* INSERT_" + marker + " */" in fixture, marker
    fixture = fixture.replace("/* INSERT_" + marker + " */", code)

with tempfile.TemporaryDirectory(prefix="gevr-coop-equip-") as temp:
    source, exe = Path(temp) / "test.c", Path(temp) / "test"
    source.write_text(fixture, encoding="utf-8")
    args = [shutil.which("gcc") or "gcc", "-std=c11", "-O2", "-fms-extensions",
            "-Wno-builtin-declaration-mismatch"]
    args += ["-D" + v for v in ("GEVR=1", "PLATFORM_64BIT=1", "_LANGUAGE_C=1",
                                "VERSION=2", "VERSION_US=1", "LANG_US=1")]
    args += ["-I" + str(ROOT / path) for path in
             (".", "port/include", "include", "src", "src/game", "port/src", "port/src/net")]
    result = subprocess.run(args + [str(source), str(ROOT / "port/src/net/netbuf.c"), "-lm", "-o", str(exe)],
                            capture_output=True, text=True)
    if result.returncode:
        raise RuntimeError(result.stderr)
    subprocess.run([str(exe)], check=True)
print("Co-op list equips (Doak's decoder on every screen, a guard made late, a joiner's roster, Bond's collection; "
      "a held decoder collected leaves his hands, a pickup voids a late equip) and the object command audit passed")
