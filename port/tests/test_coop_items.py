"""Co-op mission gadgets, gadget-on-object use, and tank globals."""
from pathlib import Path
import shutil
import subprocess
import tempfile
from test_reinforcements import block

ROOT = Path(__file__).resolve().parents[2]
coop = (ROOT / "port/src/net/net_coop.c").read_text(encoding="utf-8")
action = (ROOT / "src/game/chraction.c").read_text(encoding="utf-8")
ai = (ROOT / "src/game/chrai.c").read_text(encoding="utf-8")
propobj = (ROOT / "src/game/propobj.c").read_text(encoding="utf-8")
gunfire = (ROOT / "src/game/gunfire.c").read_text(encoding="utf-8")
bondview = (ROOT / "src/game/bondview2.c").read_text(encoding="utf-8")
player = (ROOT / "src/game/player.c").read_text(encoding="utf-8")
gun = (ROOT / "src/game/gun.c").read_text(encoding="utf-8")
ally = (ROOT / "src/game/gevr_ally.c").read_text(encoding="utf-8")

tick = block(action, "void chrlvAllChrTick(void)")
assert "gevrCoopNearestPlayer(" in tick
assert "set_cur_player(gevrTarget)" in tick
# #356: a background list's run may leave the player who passed a party test
# as current, prop or not; the tick puts the list's starting player back.
assert "if (gevrCoop && get_cur_playernum() != gevrPrev)" in tick
for case in ("AI_IFBondInRoomWithPad", "AI_IFBondDistanceToPadLessThanDecimeter",
             "AI_IFBondDistanceToPadGreaterThanDecimeter", "AI_IFBondYPosLessThan", "AI_IFBondHasItemEquipped"):
    assert "GEVR_PARTY_TEST(" in block(ai, "                case " + case + ":"), case
run = ai[ai.index("void                   ai(PropDefHeaderRecord *Entityp"):]
assert "gevrCoopPartyRunStart();" in run[:run.index("gevrCoopScriptEffect(AiListp, Offset)")]
assert "GEVR_PARTY_TEST(TRUE," in block(ai, "                case AI_IFBondDistanceToPadGreaterThanDecimeter:")
chrprop = (ROOT / "src/game/chrprop.c").read_text(encoding="utf-8")
assert chrprop.count("tickop = propobjInteract(prop);\n#ifdef GEVR\n") == 2 and chrprop.count("gevrInteractObjectOnline(prop);") == 2
# whatever way a thing is taken, the others hear of it: walked over, by hand, or with B (a setup flag makes some B's alone)
for taker, op in (("void propsTickPlayer(void)", "isCollected"), ("s32 gevrHandPickup(PropRecord *prop, s32 mine)", "op"),
                  ("bool bond_interact_object(void)", "tickop"), ("s32 gevrHandInteract(PropRecord *prop)", "tickop")):
    assert f"gevrPickupOnline(prop, {op});" in block(chrprop, taker), taker
taken = block(chrprop, "static void gevrPickupOnline(PropRecord *prop, TICKOP op)")
assert "netSendObjectPickup(prop->obj, op);" in taken and "netSendSpecialTaken(prop->weapon->weaponnum);" in taken
online = block(chrprop, "static void gevrInteractObjectOnline(PropRecord *prop)\n{")
assert "gevrCoopReportActivate(prop->obj);" in online
# a switch's door goes out only from this player's own press, never from a host's co-op script
assert "netSendDoorState(link->second->obj" in online and "(netCoopActive() && netIsHost())" in online
assert "netSendDoorState" not in block(chrprop, "void sub_GAME_7F03E6A0(PropRecord *prop)")
assert "set_cur_player(gevrPrev)" in tick
assert "gevrCoopGrantItem(wep->weaponnum)" in propobj
# the use queues in the gun tick and reports from the frame's view (#357)
assert "gevrGadgetUseQueue();" in gunfire
assert "gevrCoopReportGadgetUse(prop->obj);" in block(chrprop, "void gevrGadgetUseFlush(void)")
casualties = block(gunfire, "s32 get_civilian_casualties(void)")
assert "gevrCoopActive()" in casualties and "g_playerPlayerData[i].killed_civilians" in casualties
collision = block(bondview, "void bondviewCalcUpdatePlayerCollision(")
assert "gevrCoopReleaseTank()" in collision
move = block(bondview, "void MoveBond(")
frozen = block(bondview, "void bondviewFrozenMoveBond(")
assert "gevrCoopPushTank(&gevrTank)" in move and "gevrCoopPopTank(&gevrTank)" in move
assert frozen.count("gevrCoopPopTank(&gevrTank)") == 2
held = block(player, "void sub_GAME_7F09B398(")
assert "gevrCoopThrownMissionItem(wepid)" in held
thrown = block(gun, "void generate_player_thrown_object(")
assert thrown.count("gevrSoloRules()") == 4
assert "gevrCoopDeferRemoteMineSettle" in propobj
assert "gevrCoopReportMineSettled" in propobj
assert "case NET_COOP_EVENT_MINE:" in coop
assert "coopApplyMineSettled(slot, item, tag)" in coop
# #379: the solo press and a teammate's both end the scene through one fade-out; a
# teammate's player tick asks the host; the seat follows by its own index
skip = bondview[bondview.index("    if (stop_time_flag != 0)\n    {"):bondview.index("    if (g_CameraAfterCinema")]
assert "bondviewOutroFadeOut();" in skip and "bossReturnTitleStage();" in skip
assert "gevrCoopOutroSkipPress(gevrCur >= 0 && gevrCur < MAX_PLAYER_COUNT && s_gevrCinemaOn[gevrCur]," in skip
assert "currentPlayerSetFadeFrac" not in skip   # moved, not copied
import re as _re
assert not _re.findall(r"s_gevrCinemaOn(?!\[)", bondview), \
    "s_gevrCinemaOn read as one flag (it is one per seat)"
assert "case NET_COOP_EVENT_SKIP:" in coop and "NET_COOP_EVENT_SKIP = 12" in (ROOT / "port/src/net/net_protocol.h").read_text(encoding="utf-8")

tank_start = bondview.index("typedef struct GevrTankGuard")
release = bondview.index("static void gevrCoopReleaseTank(void)", tank_start)
tank_end = release + len(block(bondview[release:], "static void gevrCoopReleaseTank(void)"))
sync_start = bondview.index("#define GEVR_COOP_TANK_HELD_US")
sync_end = bondview.index("void gevrCoopApplyTank(")
sync_end += len(block(bondview[sync_end:], "void gevrCoopApplyTank("))
assert "gevrCoopSendTank();" in move
assert "!gevrCoopTankTaken(g_PlayerTankProp)" in bondview
assert "gevrCoopTankReset();" in (ROOT / "src/game/bondview_r.c").read_text(encoding="utf-8")
core = (ROOT / "port/src/net/net_core.c").read_text(encoding="utf-8")
route = core[core.index("case NET_MSG_COOP_TANK:"):]
route = route[:route.index("case NET_MSG_COUNTDOWN:")]
assert "netBroadcastPacket(data, size, NET_CHAN_PLAYER_STATE, 0, peer)" in route
assert "netBroadcastPacket(data, size, NET_CHAN_RELIABLE, ENET_PACKET_FLAG_RELIABLE, peer)" in route
assert "s_client_peers[slot_id] != peer" in route and "peer != s_server_peer" in route
assert "case NET_MSG_COOP_TANK: coopReceiveTank(slot, b); break;" in coop
# the door's own timer, as the US build has it (propobj.c objTick)
door_tick = propobj[propobj.index("previousOpenPosition = door->openPosition;"):]
auto_close = door_tick[door_tick.index("#else", door_tick.index("#elif defined(VERSION_JP)")) + len("#else"):]
assert "gevrCoopHoldScriptDoor(AiListp, obj);" in block(ai, "case AI_DoorOpen:\n                {")
assert "coopHeldDoorTick();" in block(coop, "void netCoopHostTick(void)\n{")
assert "coopHeldDoorReset();" in block(coop, "void netCoopStageLoaded(")
# #446: a key or mission item goes to every player: from a pickup here, on another screen, from a
# list (the host's), from the roster of a player who joins (before the guards it removes) and, for
# a new life or a spectator back in play, twice a second; a mission starts with none
for sender in ("void netSendObjectPickup(ObjectRecord *obj, s32 tickop) {", "void netSendHostObjectPickup(ObjectRecord *obj, s32 tickop) {"):
    assert "gevrCoopItemTaken(obj, tickop);" in block(core, sender), sender
pickup_rx = core[core.index("if (action == NET_OBJECT_PICKUP) {"):core.index("} else if (action == NET_OBJECT_GLASS_BREAK)")]
assert "gevrCoopItemTaken(obj, value);" in pickup_rx[pickup_rx.index("value == TICKOP_GIVETOPLAYER"):]
assert "coopItemsTick();" in block(coop, "void netCoopReviveTick(void)\n{")
assert "coopItemsReset();" in block(coop, "void netCoopStageLoaded(")
roster = block(coop, "static void coopSendRoster(int slot)\n{")
assert roster.index("coopItemsSendRoster(slot);") < roster.index("coopWriteRemove(&buf, s);")
hold_rx = core[core.index("action == NET_OBJECT_DOOR_HOLD"):core.index("action == NET_OBJECT_DOOR_LOCK")]
assert "slot == s_host_slot" in hold_rx and "PROPFLAG_DOOR_KEEPOPEN" in hold_rx
parts = {
    "NEAREST": "\n\n".join((
        block(coop, "static int coopPlayerTargetable("),
        block(coop, "s32 gevrCoopNearestPlayer("),
    )),
    "GRANT": "\n\n".join((
        block(coop, "int gevrCoopSharedGadget("),
        block(coop, "static void coopGrantLocal("),
        block(coop, "static void coopHeaderSlot(struct netbuf *b, u8 type, int slot)\n{"),
        block(coop, "static void coopHeader(struct netbuf *b, u8 type)\n{"),
        block(coop, "static void coopSendEventFor(int slot, u8 kind, s32 a, s32 b2, int nargs)\n{"),
        block(coop, "static void coopSendEvent(u8 kind, s32 a, s32 b2, int nargs)\n{"),
        block(coop, "static void coopBroadcastGrant("),
        block(coop, "void gevrCoopGrantItem("),
        block(coop, "static void coopReceiveGrant("),
    )),
    # #446: keys and mission items, everyone's when anyone takes one
    "ITEMS": block(propobj, "void gevrItemOfTheParty(PropRecord *prop, s32 showstring)\n{") + "\n\n"
             + coop[coop.index("#define COOP_ITEMS 96"):coop.index("static void coopBroadcastGrant(")],
    "GADGET": "\n\n".join((
        block(coop, "static s32 coopTagOf("),
        coop[coop.index("#define COOP_GADGET_USES"):coop.index("static void coopRememberGadgetUser(")],
        block(coop, "static void coopRememberGadgetUser("),
        block(coop, "static void coopGadgetReset(void)\n{"),
        block(coop, "void gevrCoopReportGadgetUse("),
        block(coop, "static void coopApplyGadgetUse("),
        block(coop, "void gevrCoopGadgetTaken("),
        block(coop, "int gevrCoopGadgetUser("),
        coop[coop.index("#define COOP_GADGET_FOLLOWUP_TICKS"):coop.index("/*", coop.index("#define COOP_GADGET_FOLLOWUP_TICKS"))],
    )),
    "TANK": bondview[tank_start:tank_end],
    "TANK_SEND": "\n\n".join((
        "#define COOP_TANK_SEND_US 50000ull\nstatic u64 s_tank_sent_us;",
        block(coop, "void netCoopSendTank("),
        block(coop, "static void coopReceiveTank("),
    )),
    "TANK_SYNC": bondview[sync_start:sync_end],
    "PARTY": "\n\n".join((
        ai[ai.index("#define GEVR_PARTY_TEST"):ai.index("#endif", ai.index("#define GEVR_PARTY_TEST"))],
        coop[coop.index("static int s_party_prev"):coop.index("int gevrCoopPartyTestBegin(")],
        block(ally, "s32 gevrStoryCharacter("),
        block(coop, "int gevrCoopPartyTestBegin("),
        block(coop, "int gevrCoopPartyTestTry("),
        block(coop, "int gevrCoopPartyTestSettled("),
        block(coop, "void gevrCoopPartyTestEnd("),    )),
    "PRESS": "\n\n".join((
        coop[coop.index("#define COOP_PRESSES"):coop.index("static void coopRememberPress(")],
        block(coop, "static void coopRememberPress("),
        block(coop, "static void coopPressReset(void)\n{"),
        block(coop, "void gevrCoopReportActivate("),
        block(coop, "static void coopApplyActivate("),
        block(coop, "void gevrCoopPressTaken("),
    )),
    "ACTIVATE_CASE": block(coop, "case NET_COOP_EVENT_ACTIVATE:"),
    # #379: a list's locked door, held open until the party is through; the door's own timer
    "HELD_DOOR": coop[coop.index("#define COOP_HELD_DOORS 8"):coop.index("static void coopHeldDoorReset(void)\n{")]
                 + block(coop, "static void coopHeldDoorReset(void)\n{"),
    "DOOR_OPEN_CASE": block(ai, "case AI_DoorOpen:\n                {"),
    "AUTO_CLOSE": "\n".join(line for line in block(auto_close, "if (")[:].splitlines() if not line.strip().startswith("#")),
    # #379: a teammate's press at the mission's last scene, and the host's fade-out
    "SKIP_CASE": coop[coop.index("        case NET_COOP_EVENT_SKIP:"):coop.index("            break;", coop.index("        case NET_COOP_EVENT_SKIP:")) + len("            break;")],
    "OUTRO": "\n\n".join((
        block(bondview, "void bondviewOutroFadeOut(void)\n{"),
        block(coop, "void gevrCoopOutroSkipPress("),
        block(coop, "static void coopApplyOutroSkip("),
    )),
    "ACTIVATED_CASE": block(ai, "case AI_IFObjectWasActivated:\n                {"),
    "SIGHT_CASE": block(ai, "case AI_IFICouldSeeBond:\n                {"),
    "IN_ROOM_CASE": block(ai, "case AI_IFBondInRoomWithPad:\n                {"),
    "FAR_CASE": block(ai, "case AI_IFBondDistanceToPadGreaterThanDecimeter:\n                {"),
    "GRANT_CASE": block(coop, "case NET_COOP_EVENT_GRANT:"),
    "GADGET_CASE": block(coop, "case NET_COOP_EVENT_GADGET:"),
    "AI_CASE": block(ai, "case AI_IFBondUsedGadgetOnObject:\n                {"),
    "EQUIPPED_CASE": block(ai, "case AI_IFBondHasItemEquipped:\n                {"),
    "MINE": "\n\n".join((
        block(coop, "int gevrCoopThrownMissionItem("),
        block(coop, "int gevrCoopDeferRemoteMineSettle("),
        block(coop, "void gevrCoopReportMineSettled("),
        block(coop, "static void coopApplyMineSettled("),
    )),
}
fixture = (ROOT / "port/tests/coop_items_native.c").read_text(encoding="utf-8")
for marker, code in parts.items():
    fixture = fixture.replace("/* INSERT_" + marker + " */", code)

with tempfile.TemporaryDirectory(prefix="gevr-coop-items-") as temp:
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
print("Co-op gadget grant, gadget use, party tests and presses (#356 #357), tank isolation, tank pose sync, and Surface 2 mine checks passed")
