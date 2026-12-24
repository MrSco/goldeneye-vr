"""The Apple Watch companion (docs/apple-watch.md).

1. The packets: the C header (port/include/gevr_companion.h) compiled, every
   field's offset and every packet's size against the watch app's reader
   (port/watchos/Shared/CompanionPacket.swift, its Wire table), so the two can
   never drift apart unnoticed.
2. The LAN way (port/src/gevr_companion.c) against a mock iPhone: the game asks
   for _gevr-watch._udp in an mDNS question (legacy unicast), the mock answers
   it, the game sends its states to the relay, the relay answers with the
   watch's heart rate and an Action Button press, the press reaches the game
   once, the hits count up, and a game in its menus says so once a second.
   The inventory and the briefing go beside the states (the briefing only up
   to its text's end); an older watch app's 12-byte answer still presses, and
   a newer one's page turn reaches the game's own commands once, with its
   arguments, never as a press. Through the platform (the iPhone app), a
   press for the LAN game it relays for never runs here, and a watch app
   started again (its count back at 0) has its first press run.
   On the test's own ports on 127.0.0.1, never a real phone's.
3. The iPhone's two sources (gevrCompanionPickSource): its own game in a level
   wins, else a LAN game that talks, so neither's standby cuts into the other.
"""
from pathlib import Path
import re, shutil, socket, struct, subprocess, sys, tempfile, threading, time

root = Path(__file__).resolve().parents[2]
header = root / 'port/include/gevr_companion.h'
swift = (root / 'port/watchos/Shared/CompanionPacket.swift').read_text(encoding='utf-8')
# SDL's mutex, thread, clock and delay on pthreads: test_livesplit.py's (read, not
# imported: importing it would run that test)
FAKE_SDL = re.search(r"FAKE_SDL = r'''(.*?)'''", (root / 'port/tests/test_livesplit.py').read_text(encoding='utf-8'),
                     re.S).group(1)

cc = shutil.which('gcc') or 'gcc'
win = sys.platform == 'win32'


def fail(message):
    print('FAIL:', message)
    sys.exit(1)


def build(work, name, source, extra=()):
    c = work / (name + '.c')
    c.write_text(source, encoding='utf-8')
    exe = work / (name + ('.exe' if win else ''))
    args = [cc, '-std=gnu11', '-O1', '-pthread', '-Wall', '-Werror', '-Wno-unused-function',
            '-I', str(work), '-I', str(root / 'port/include'), str(c), *extra, '-o', str(exe)]
    if win:
        args += ['-lws2_32']
    r = subprocess.run(args, capture_output=True, text=True)
    if r.returncode != 0:
        fail(f'{name} did not compile:\n{r.stdout}{r.stderr}')
    return exe


# ---- 1. the layout ----

wire = {m.group(1): int(m.group(2)) for m in re.finditer(r'static let (\w+)(?::\s*\w+)?\s*=\s*(\d+)\b', swift)}
fields = {
    # Swift's name: the C expression
    'stateMode': 'offsetof(GevrCompanionState, mode)',
    'stateFlags': 'offsetof(GevrCompanionState, flags)',
    'stateHealth': 'offsetof(GevrCompanionState, health)',
    'stateArmor': 'offsetof(GevrCompanionState, armor)',
    'stateMagazine': 'offsetof(GevrCompanionState, magazine)',
    'stateSpare': 'offsetof(GevrCompanionState, spare)',
    'stateWeapon': 'offsetof(GevrCompanionState, weapon)',
    'nameSize': 'GEVR_COMP_NAME',
    'stateClock60': 'offsetof(GevrCompanionState, clock60)',
    'statePoints': 'offsetof(GevrCompanionState, points)',
    'stateKills': 'offsetof(GevrCompanionState, kills)',
    'stateDeaths': 'offsetof(GevrCompanionState, deaths)',
    'stateHits': 'offsetof(GevrCompanionState, hits)',
    'stateKillEvents': 'offsetof(GevrCompanionState, killEvents)',
    'stateDeathEvents': 'offsetof(GevrCompanionState, deathEvents)',
    'stateObjectivesHash': 'offsetof(GevrCompanionState, objectivesHash)',
    'stateObjectivesDone': 'offsetof(GevrCompanionState, objectivesDone)',
    'stateObjectiveCount': 'offsetof(GevrCompanionState, objectiveCount)',
    'stateStage': 'offsetof(GevrCompanionState, stage)',
    'stateBlipCount': 'offsetof(GevrCompanionState, blipCount)',
    'stateBlips': 'offsetof(GevrCompanionState, blips)',
    'stateStageName': 'offsetof(GevrCompanionState, stageName)',
    'stateDifficulty': 'offsetof(GevrCompanionState, difficulty)',
    'stateMagSize': 'offsetof(GevrCompanionState, magSize)',
    'stateWatchPage': 'offsetof(GevrCompanionState, watchPage)',
    'stateHandItem': 'offsetof(GevrCompanionState, handItem)',
    'stateControlStyle': 'offsetof(GevrCompanionState, controlStyle)',
    'stateOptions': 'offsetof(GevrCompanionState, options)',
    'stateScreen': 'offsetof(GevrCompanionState, screen)',
    'stateMusicVolume': 'offsetof(GevrCompanionState, musicVolume)',
    'stateFxVolume': 'offsetof(GevrCompanionState, fxVolume)',
    'stateInventoryHash': 'offsetof(GevrCompanionState, inventoryHash)',
    'stateBriefingHash': 'offsetof(GevrCompanionState, briefingHash)',
    'stateControlStyleName': 'offsetof(GevrCompanionState, controlStyleName)',
    'stateMusicHash': 'offsetof(GevrCompanionState, musicHash)',
    'stateScoresHash': 'offsetof(GevrCompanionState, scoresHash)',
    'stateSoundsHash': 'offsetof(GevrCompanionState, soundsHash)',
    'blipSize': 'sizeof(GevrCompanionBlip)',
    'blipsMax': 'GEVR_COMP_BLIPS',
    'stateSize': 'sizeof(GevrCompanionState)',
    'objectivesHash': 'offsetof(GevrCompanionObjectives, hash)',
    'objectivesCount': 'offsetof(GevrCompanionObjectives, count)',
    'objectivesItems': 'offsetof(GevrCompanionObjectives, items)',
    'objectiveSize': 'sizeof(GevrCompanionObjective)',
    'objectiveText': 'GEVR_COMP_OBJECTIVE_TEXT',
    'objectivesMax': 'GEVR_COMP_OBJECTIVES_MAX',
    'objectivesSize': 'sizeof(GevrCompanionObjectives)',
    'inventoryHash': 'offsetof(GevrCompanionInventory, hash)',
    'inventoryCount': 'offsetof(GevrCompanionInventory, count)',
    'inventoryItems': 'offsetof(GevrCompanionInventory, items)',
    'itemSize': 'sizeof(GevrCompanionItem)',
    'itemName': 'offsetof(GevrCompanionItem, name)',
    'inventoryMax': 'GEVR_COMP_INVENTORY_MAX',
    'inventorySize': 'sizeof(GevrCompanionInventory)',
    'briefingHash': 'offsetof(GevrCompanionBriefing, hash)',
    'briefingTextSize': 'offsetof(GevrCompanionBriefing, size)',
    'briefingText': 'offsetof(GevrCompanionBriefing, text)',
    'briefingTextMax': 'GEVR_COMP_BRIEFING_TEXT',
    'modelItem': 'offsetof(GevrCompanionModel, item)',
    'modelPart': 'offsetof(GevrCompanionModel, part)',
    'modelParts': 'offsetof(GevrCompanionModel, parts)',
    'modelReserved': 'offsetof(GevrCompanionModel, reserved)',
    'modelHash': 'offsetof(GevrCompanionModel, hash)',
    'modelPartSize': 'offsetof(GevrCompanionModel, size)',
    'modelData': 'offsetof(GevrCompanionModel, data)',
    'modelPartMax': 'GEVR_COMP_MODEL_PART',
    'scoresHash': 'offsetof(GevrCompanionScores, hash)',
    'scoresCount': 'offsetof(GevrCompanionScores, count)',
    'scoresPlayers': 'offsetof(GevrCompanionScores, players)',
    'playerSize': 'sizeof(GevrCompanionPlayer)',
    'playerChr': 'offsetof(GevrCompanionPlayer, chr)',
    'playerFlags': 'offsetof(GevrCompanionPlayer, flags)',
    'playerPoints': 'offsetof(GevrCompanionPlayer, points)',
    'playerKills': 'offsetof(GevrCompanionPlayer, kills)',
    'playerDeaths': 'offsetof(GevrCompanionPlayer, deaths)',
    'playerName': 'offsetof(GevrCompanionPlayer, name)',
    'playersMax': 'GEVR_COMP_PLAYERS',
    'scoresSize': 'sizeof(GevrCompanionScores)',
    'fromHeartRate': 'offsetof(GevrCompanionFromWatch, heartRate)',
    'fromCommandSeq': 'offsetof(GevrCompanionFromWatch, commandSeq)',
    'fromCommand': 'offsetof(GevrCompanionFromWatch, command)',
    'fromArg': 'offsetof(GevrCompanionFromWatch, arg)',
    'fromArgItem': 'offsetof(GevrCompanionFromWatch, argItem)',
    'fromSize': 'sizeof(GevrCompanionFromWatch)',
    'version': 'GEVR_COMPANION_VERSION',
    'kindState': 'GEVR_COMP_STATE',
    'kindObjectives': 'GEVR_COMP_OBJECTIVES',
    'kindFromWatch': 'GEVR_COMP_FROM_WATCH',
    'kindInventory': 'GEVR_COMP_INVENTORY',
    'kindBriefing': 'GEVR_COMP_BRIEFING',
    'kindModel': 'GEVR_COMP_MODEL',
    'kindScores': 'GEVR_COMP_SCORES',
}
missing = [k for k in fields if k not in wire]
if missing:
    fail(f'CompanionPacket.swift has no Wire.{", ".join(missing)}')
unknown = [k for k in wire if k not in fields]
if unknown:
    fail(f'Wire.{", ".join(unknown)} is not checked here: add it to fields')
if not re.search(r'static let magic: UInt32 = 0x4357_4547', swift):
    fail('the Swift magic is not "GEWC" (0x43574547)')

with tempfile.TemporaryDirectory() as tmp:
    work = Path(tmp)
    body = '\n'.join(f'    printf("{k} %d\\n", (int)({v}));' for k, v in fields.items())
    exe = build(work, 'layout', '#include <stdio.h>\n#include <stddef.h>\n#include "gevr_companion.h"\n'
                'int main(void) {\n' + body + '\n'
                '    printf("magic %u\\n", (unsigned)GEVR_COMPANION_MAGIC);\n'
                '    printf("stateMin %d\\n", (int)GEVR_COMP_STATE_MIN);\n'
                '    printf("statePages %d\\n", (int)GEVR_COMP_STATE_PAGES);\n'
                '    printf("stateMusic %d\\n", (int)GEVR_COMP_STATE_MUSIC);\n'
                '    printf("stateScores %d\\n", (int)GEVR_COMP_STATE_SCORES);\n'
                '    printf("stateSounds %d\\n", (int)GEVR_COMP_STATE_SOUNDS);\n'
                '    printf("modelSounds %d\\n", (int)GEVR_COMP_MODEL_SOUNDS);\n'
                '    printf("fromMin %d\\n", (int)GEVR_COMP_FROM_WATCH_MIN);\n    return 0;\n}\n')
    out = subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout
    c = dict(line.split() for line in out.splitlines())
    for k in fields:
        if int(c[k]) != wire[k]:
            fail(f'{k}: C says {c[k]}, the watch reads {wire[k]}')
    # an older game's state (152 bytes, before magSize) is still read and relayed
    if int(c['stateMin']) != wire['stateMagSize'] or int(c['stateMin']) != 152:
        fail(f'GEVR_COMP_STATE_MIN is {c["stateMin"]}, not 152 (the first layout, which older games send)')
    # a game before the watch pages (156 bytes) is still read, without them
    if int(c['statePages']) != wire['stateWatchPage'] or int(c['statePages']) != 156:
        fail(f'GEVR_COMP_STATE_PAGES is {c["statePages"]}, not 156 (the layout before the pages)')
    # an older watch app's answer (12 bytes, no argItem) is still taken
    if int(c['fromMin']) != wire['fromArgItem'] or int(c['fromMin']) != 12:
        fail(f'GEVR_COMP_FROM_WATCH_MIN is {c["fromMin"]}, not 12 (an older watch app\'s answer)')
    # a game before the pause music (188 bytes) is still read, without its hash
    if int(c['stateMusic']) != wire['stateMusicHash'] or int(c['stateMusic']) != 188:
        fail(f'GEVR_COMP_STATE_MUSIC is {c["stateMusic"]}, not 188 (the layout before the music)')
    if not re.search(r'data\.count >= Wire\.stateMusicHash \{[^\n]*\n\s*s\.hasPages = true', swift):
        fail('the watch reads the pages\' fields without checking the state is long enough for them')
    # ...and one before the scoreboard (190 bytes) still has its music hash read
    if int(c['stateScores']) != wire['stateScoresHash'] or int(c['stateScores']) != 190:
        fail(f'GEVR_COMP_STATE_SCORES is {c["stateScores"]}, not 190 (the layout before the scoreboard)')
    if not re.search(r'data\.count >= Wire\.stateScoresHash \{\s*s\.musicHash = data\.u16\(Wire\.stateMusicHash\)', swift):
        fail('the watch reads the music hash without checking the state is long enough for it')
    # ...and one before the sound effects (192 bytes) has no sounds' hash read
    if int(c['stateSounds']) != wire['stateSoundsHash'] or int(c['stateSounds']) != 192:
        fail(f'GEVR_COMP_STATE_SOUNDS is {c["stateSounds"]}, not 192 (the layout before the sound effects)')
    if not re.search(r'data\.count >= Wire\.stateSoundsHash \+ 2 \{\s*s\.soundsHash = data\.u16\(Wire\.stateSoundsHash\)', swift):
        fail('the watch reads the sounds\' hash without checking the state is long enough for it')
    sounds_swift = (root / 'port/watchos/App/WatchSounds.swift').read_text(encoding='utf-8')
    if not re.search(rf'static let item: UInt8 = 0x{int(c["modelSounds"]):X}\b', sounds_swift):
        fail(f'the watch asks for its sounds with another item than GEVR_COMP_MODEL_SOUNDS ({c["modelSounds"]})')
    if int(c['magic']).to_bytes(4, 'little') != b'GEWC':
        fail('the magic is not "GEWC" in memory order')
    print(f'layout: {len(fields)} offsets and sizes agree (state {c["stateSize"]} bytes, '
          f'objectives {c["objectivesSize"]}, from the watch {c["fromSize"]})')

    # ---- 3. the iPhone's two sources ----

    cases = [
        # (the phone's game last in a level, s ago; the LAN game last heard, s ago; who has the watch)
        (-1, -1, 'PHONE'),    # nothing yet: the phone's menus
        (-1, 0.2, 'LAN'),     # a Quest through the relay, the phone app at its menus
        (0.1, 0.2, 'PHONE'),  # both in levels: the phone in hand
        (5.0, 0.3, 'LAN'),    # the phone's game left its level: the Quest again
        (1.5, 0.3, 'PHONE'),  # ...but not on a moment's gap in the phone's states
        (5.0, 9.0, 'PHONE'),  # the Quest went quiet: the phone's menus
        (-1, 2.5, 'PHONE'),
    ]
    body = '\n'.join(f'    printf("%d\\n", gevrCompanionPickSource({p}, {l}));' for p, l, _ in cases)
    exe = build(work, 'source', '#include <stdio.h>\n#include "gevr_companion.h"\n'
                'int main(void) {\n' + body + '\n    return 0;\n}\n')
    got = subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout.split()
    for (p, l, want), g in zip(cases, got):
        if ('PHONE', 'LAN')[int(g)] != want:
            fail(f"the phone's game {p} s ago, the LAN game {l} s ago: the watch should follow {want}")
    print(f"sources: {len(cases)} cases, the phone's game in a level first, then a LAN game that talks")

    # ---- 2. the LAN way, against a mock phone ----

    mdns = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    mdns.bind(('127.0.0.1', 0))
    relay = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    relay.bind(('127.0.0.1', 0))
    mdns_port, relay_port = mdns.getsockname()[1], relay.getsockname()[1]
    seen = {'questions': [], 'states': [], 'objectives': 0, 'idle': 0, 'inventory': [], 'briefing': [], 'model': [],
            'scores': []}
    stop = threading.Event()

    def phone_mdns():
        # the phone's responder: one answer (a PTR record) to our question, to its socket
        mdns.settimeout(0.2)
        while not stop.is_set():
            try:
                q, addr = mdns.recvfrom(1500)
            except socket.timeout:
                continue
            qid, flags, qd = struct.unpack('>HHH', q[:6])
            name, i = [], 12
            while q[i]:
                name.append(q[i + 1:i + 1 + q[i]].decode())
                i += 1 + q[i]
            qtype = struct.unpack('>H', q[i + 1:i + 3])[0]
            seen['questions'].append(('.'.join(name), qtype, flags))
            answer = struct.pack('>HHHHHH', qid, 0x8400, 1, 1, 0, 0) + q[12:i + 5]
            answer += b'\xc0\x0c' + struct.pack('>HHIH', 12, 1, 10, 2) + b'\xc0\x0c'
            mdns.sendto(answer, addr)

    def phone_relay():
        # the relay: states in; the watch's word back, a press on the 6th state
        relay.settimeout(0.2)
        press_seq = 0
        new_answer = False
        while not stop.is_set():
            try:
                p, addr = relay.recvfrom(65536)   # a model's parts are 6 KB
            except socket.timeout:
                continue
            magic, version, kind = struct.unpack('<IBB', p[:6])
            if magic != 0x43574547 or version != 1:
                continue
            if kind == 1:
                mode, flags, health, armor = p[8], p[9], p[10], p[11]
                hits = struct.unpack('<H', p[70:72])[0]
                seen['states'].append((mode, health, hits, time.monotonic()))
                if mode == 0:
                    seen['idle'] += 1
                if len(seen['states']) == 6:
                    press_seq = 1
                if len(seen['states']) == 12:
                    new_answer = True       # the newer watch app: a page turn, 13 bytes
            elif kind == 2:
                seen['objectives'] += 1
            elif kind == 4:
                seen['inventory'].append((len(p), p[10], p[11], p[12:12 + 20].split(b'\0')[0]))
            elif kind == 5:
                size = struct.unpack('<H', p[10:12])[0]
                seen['briefing'].append((len(p), size, p[12:12 + size].split(b'\0')))
            elif kind == 7:
                seen['scores'].append((len(p), p[10], [(p[11 + i * 30], p[12 + i * 30], p[13 + i * 30],
                                                        struct.unpack_from('<3h', p, 15 + i * 30),
                                                        p[21 + i * 30:41 + i * 30].split(b'\0')[0]) for i in range(p[10])]))
            elif kind == 6:
                item, part, parts = p[8], p[9], p[10]
                mhash, size = struct.unpack('<HH', p[12:16])
                seen['model'].append((len(p), item, part, parts, mhash, size, p[16:16 + size]))
            if new_answer:
                # GEVR_COMP_CMD_PAGE to page 3 (Options), item 0x21; a newer commandSeq
                relay.sendto(struct.pack('<IBBHBBBBB', 0x43574547, 1, 3, 1, 99, 2, 2, 3, 0x21), addr)
            else:
                # an older watch app's answer: 12 bytes, the Action Button
                relay.sendto(struct.pack('<IBBHBBBB', 0x43574547, 1, 3, 1, 99, press_seq, 1 if press_seq else 0, 0), addr)

    threading.Thread(target=phone_mdns, daemon=True).start()
    threading.Thread(target=phone_relay, daemon=True).start()

    (work / 'SDL.h').write_text(FAKE_SDL, encoding='utf-8')
    game = r'''
#include <stdio.h>
#include <string.h>
#include "SDL.h"
#include "gevr_companion.h"
int VrWatchCompanion = 1;
static int s_frame, s_menus;
/* a mission: health falling every 4th sample, one objective, two lines of
   inventory, a short briefing */
int gevrCompanionGather(GevrCompanionState *s, GevrCompanionObjectives *o,
                        GevrCompanionInventory *inv, GevrCompanionBriefing *b, GevrCompanionScores *sc)
{
    static const char brief[] = "Dam\0Background\0Arkhangelsk.\nA dam.\0M\0Infiltrate.";
    if (s_menus) return 0;
    s_frame++;
    s->mode = GEVR_COMP_MODE_SOLO;
    s->health = (uint8_t)(255 - (s_frame / 4) * 10);
    s->hits = (uint16_t)(s_frame / 4);
    strcpy(s->weapon[0], "PP7");
    s->magazine[0] = 7; s->spare[0] = 42; s->magazine[1] = s->spare[1] = -1; s->magSize[0] = 7;
    o->count = 1; o->hash = 0x1234; strcpy(o->items[0].text, "Neutralize all alarms");
    s->objectiveCount = 1; s->objectivesHash = 0x1234;
    inv->count = 2; inv->hash = 0x5678;
    inv->items[0].item = 0x01; strcpy(inv->items[0].name, "Unarmed");
    inv->items[1].item = 0x21; strcpy(inv->items[1].name, "PP7");
    s->inventoryHash = 0x5678;
    memcpy(b->text, brief, sizeof(brief)); b->size = sizeof(brief); b->hash = 0x9abc;
    s->briefingHash = 0x9abc;
    /* a match's board beside it (the watch reads what comes): two players, you second */
    sc->count = 2; sc->hash = 0x4321;
    sc->players[0].slot = 1; sc->players[0].chr = 4; sc->players[0].points = 5; sc->players[0].kills = 5;
    strcpy(sc->players[0].name, "Natalya");
    sc->players[1].slot = 0; sc->players[1].chr = 0xFF; sc->players[1].flags = GEVR_COMP_PLAYER_SELF;
    sc->players[1].points = 2; sc->players[1].kills = 3; sc->players[1].deaths = 1; strcpy(sc->players[1].name, "Bond");
    s->scoresHash = 0x4321;
    return 1;
}
int main(void)
{
    int presses = 0, heart = 0, turns = 0, arg = 0, item = 0;
    for (int i = 0; i < 300; i++) {          /* 3 s of a mission, 100 frames a second */
        gevrCompanionFrame();
        int cmd = gevrCompanionTakeCommand();
        if (cmd) { presses++; printf("press %d\n", cmd); }
        int game = gevrCompanionTakeGameCommand(&arg, &item);
        if (game) { turns++; printf("command %d arg %d item %d\n", game, arg, item); }
        if (gevrCompanionHeartRate()) heart = gevrCompanionHeartRate();
        if (i == 150) {                      /* a model the watch asked for: 15000 bytes, three parts */
            static unsigned char model[15000];
            for (int k = 0; k < (int)sizeof(model); k++) model[k] = (unsigned char)(k * 7 + k / 256);
            gevrCompanionPostModel(0x21, model, (int)sizeof(model));
        }
        SDL_Delay(10);
    }
    s_menus = 1;                             /* the menus: no HUD */
    for (int i = 0; i < 250; i++) {
        gevrCompanionFrame();
        if (gevrCompanionTakeCommand()) presses++;
        SDL_Delay(10);
    }
    printf("turns %d\n", turns);
    printf("presses %d heart %d status %s\n", presses, heart, gevrCompanionStatus());
    return 0;
}
'''
    extra = [str(root / 'port/src/gevr_companion.c'),
             f'-DGEVR_COMPANION_TEST_RELAY_PORT={relay_port}', f'-DGEVR_COMPANION_TEST_MDNS_PORT={mdns_port}']
    exe = build(work, 'game', game, extra)
    r = subprocess.run([str(exe)], capture_output=True, text=True, timeout=60)
    stop.set()
    print(r.stdout.strip())
    if r.returncode != 0:
        fail(f'the game exited {r.returncode}: {r.stderr}')

    if not seen['questions'] or seen['questions'][0][:2] != ('_gevr-watch._udp.local', 12):
        fail(f'no PTR question for _gevr-watch._udp.local: {seen["questions"]}')
    if seen['questions'][0][2] & 0x8000:
        fail('the question is marked a response')
    states = [s for s in seen['states'] if s[0] != 0]
    # ten a second at most (gevrCompanionFrame's COMP_EVERY_MS), and not far under
    rate = (len(states) - 1) / max(states[-1][3] - states[0][3], 0.001)
    if len(states) < 15 or not 7 <= rate <= 10.5:
        fail(f'{len(states)} mission states at {rate:.1f} a second, not ten')
    if states[-1][2] <= states[0][2] or states[-1][1] >= states[0][1]:
        fail(f'the hits did not count up as health fell: {states[0]} .. {states[-1]}')
    if seen['objectives'] < 1:
        fail('the objectives never came')
    if seen['idle'] < 1:
        fail('the menus were never reported (an idle state once a second)')
    if not seen['inventory'] or seen['inventory'][0][1:] != (2, 0x01, b'Unarmed'):
        fail(f'the inventory did not come as the game listed it: {seen["inventory"][:1]}')
    if seen['inventory'][0][0] != wire['inventorySize']:
        fail(f'the inventory came as {seen["inventory"][0][0]} bytes, not {wire["inventorySize"]}')
    if not seen['scores']:
        fail('the scoreboard never came')
    if seen['scores'][0] != (wire['scoresSize'], 2, [(1, 4, 0, (5, 5, 0), b'Natalya'), (0, 0xFF, 1, (2, 3, 1), b'Bond')]):
        fail(f'the scoreboard did not come as the game posted it: {seen["scores"][0]}')
    if len(seen['scores']) > 1:
        fail(f'the scoreboard came {len(seen["scores"])} times in 3 s (once, then every 5 s or when it changes)')
    if not seen['briefing']:
        fail('the briefing never came')
    blen, bsize, bparts = seen['briefing'][0]
    if blen != wire['briefingText'] + bsize or bparts[:3] != [b'Dam', b'Background', b'Arkhangelsk.\nA dam.']:
        fail(f'the briefing came as {blen} bytes ({bsize} of text): {bparts}')
    if len(seen['briefing']) > 1:
        fail(f'the briefing came {len(seen["briefing"])} times in 3 s (once, then every 20 s)')
    # the model: three parts in order, one hash, each sent up to its data's end, the whole as posted
    model = bytes((k * 7 + k // 256) & 0xFF for k in range(15000))
    parts = seen['model']
    if [(p[2], p[3], p[1], p[5]) for p in parts] != [(0, 3, 0x21, 6000), (1, 3, 0x21, 6000), (2, 3, 0x21, 3000)]:
        fail(f'the model came as {[(p[2], p[3], p[1], p[5]) for p in parts]}, not three parts of item 0x21')
    if len({p[4] for p in parts}) != 1 or any(p[0] != wire['modelData'] + p[5] for p in parts):
        fail(f'the model\'s parts differ in hash or are not sent up to their data\'s end: {[(p[0], p[4]) for p in parts]}')
    if b''.join(p[6] for p in parts) != model:
        fail('the model\'s parts do not put back together as the game posted it')
    if not re.search(r'^command 2 arg 3 item 33$', r.stdout, re.M) or 'turns 1' not in r.stdout:
        fail('the page turn (13-byte answer) did not reach the game\'s commands once with page 3, item 0x21')
    m = re.search(r'presses (\d+) heart (\d+) status (.*)', r.stdout)
    if not m:
        fail('no summary from the game')
    if int(m.group(1)) != 1:
        fail(f'the Action Button press reached the game {m.group(1)} times, not once (it is resent with every answer)')
    if int(m.group(2)) != 99:
        fail(f'the heart rate read {m.group(2)}, not the watch\'s 99')
    if 'iPhone at 127.0.0.1' not in m.group(3):
        fail(f'the status line says "{m.group(3)}"')
    print(f'LAN: question {seen["questions"][0][0]}, {len(states)} states at {rate:.1f}/s, {seen["objectives"]} objective packets, '
          f'{len(seen["inventory"])} inventory, {len(seen["scores"])} scoreboard, {len(seen["briefing"])} briefing ({blen} bytes), {seen["idle"]} idle, '
          f'one press (old answer), one page turn (new answer), a model in {len(parts)} parts, heart 99, "{m.group(3)}"')

    # ---- 4. the watch's presses through the platform (the iPhone app, ios_watch.mm) ----
    # A watch app started again counts its presses from 0, so its first press may
    # carry the count the game saw last; a press for the LAN game the phone relays
    # for is that game's alone, never run by the phone's own (and never later).
    presses = r"""
#include <stdio.h>
#include <string.h>
#include "SDL.h"
#include "gevr_companion.h"
int VrWatchCompanion = 1;
int gevrCompanionGather(GevrCompanionState *s, GevrCompanionObjectives *o,
                        GevrCompanionInventory *inv, GevrCompanionBriefing *b, GevrCompanionScores *sc)
{ (void)o; (void)inv; (void)b; (void)sc; s->mode = GEVR_COMP_MODE_SOLO; return 1; }
static void word(int seq, int command, int forThisGame, const char *what)
{
    GevrCompanionFromWatch w;
    memset(&w, 0, sizeof(w));
    w.h.magic = GEVR_COMPANION_MAGIC; w.h.version = 1; w.h.kind = GEVR_COMP_FROM_WATCH;
    w.commandSeq = (uint8_t)seq; w.command = (uint8_t)command;
    gevrCompanionFromWatchFor(&w, (int)sizeof(w), forThisGame);
    /* "word": the companion's own thread logs to this output too ("watch: Looking for the
     * iPhone app"), whenever it runs, so the test reads only these lines */
    printf("word %s %d\n", what, gevrCompanionTakeCommand());
}
int main(void)
{
    gevrCompanionFrame();                    /* the companion on */
    word(0, GEVR_COMP_CMD_NONE, 1, "launch");
    word(1, GEVR_COMP_CMD_WATCH, 1, "press");
    word(1, GEVR_COMP_CMD_WATCH, 1, "resent");
    word(2, GEVR_COMP_CMD_WATCH, 0, "lan");          /* the watch follows the LAN game */
    word(2, GEVR_COMP_CMD_WATCH, 1, "lan-resent");   /* ...and back on the phone's */
    word(0, GEVR_COMP_CMD_NONE, 1, "restart");
    word(1, GEVR_COMP_CMD_WATCH, 1, "first");
    word(0, GEVR_COMP_CMD_NONE, 1, "restart");
    word(1, GEVR_COMP_CMD_WATCH, 1, "same-count");   /* the count the game saw last */
    return 0;
}
"""
    exe = build(work, 'presses', presses, [str(root / 'port/src/gevr_companion.c'),
                f'-DGEVR_COMPANION_TEST_RELAY_PORT={relay_port}', f'-DGEVR_COMPANION_TEST_MDNS_PORT={mdns_port}'])
    out = subprocess.run([str(exe)], capture_output=True, text=True, timeout=30, check=True).stdout.split('\n')
    want = [('launch', 0), ('press', 1), ('resent', 0), ('lan', 0), ('lan-resent', 0),
            ('restart', 0), ('first', 1), ('restart', 0), ('same-count', 1)]
    # only the program's own lines: the companion's thread logs between them at any time
    # (2026-12-20 Linux full suite: a three-word log line broke the unpacking here)
    lines = [tuple(line.split()[1:]) for line in out if line.startswith('word ')]
    if [(a, int(b)) for a, b in lines] != want:
        fail(f'the platform presses ran as {lines}, not {want} (a LAN press runs here, '
             'or a restarted watch app\'s first press is lost)')
    print('platform: a press runs once, a LAN game\'s press never here, a restarted watch app\'s first press runs')
print('PASS')
