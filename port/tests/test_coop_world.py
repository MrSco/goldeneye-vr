"""Execute co-op world packets and the production mission-effect handlers.

No ROM, renderer or socket is needed. The fixture provides native AI lists,
props and engine boundaries; packet parsing and replay use production code.
"""
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
from test_reinforcements import block
from gevr_testcc import sanitize  # the sanitizers where the compiler links them

ROOT = Path(__file__).resolve().parents[2]

# #377 audit: every function that gives an object a projectile (a flight of its own),
# and why each is the same on every screen. Each machine runs its own copy of the world,
# so a new one moves an object on one screen only until it is routed (net_coop.c's
# shared gun and item records, net_objects.c's crates) or decided to be its owner's.
PROJECTILE_SITES = {
    ('port/src/net/net_objects.c', 'gevrAmmoApplyTransform'): "the host's crate state (NET_MSG_AMMO_STATE)",
    ('port/src/net/net_objects.c', 'gevrAmmoImpulseWorld'): "the host's knock of a crate (NET_MSG_AMMO_IMPULSE)",
    ('src/game/chrai.c', 'ai'): "AI_ObjectRocketLaunch, replayed on every machine (gevrCoopScriptEffect)",
    ('src/game/gevr_forcepull.c', 'gevrPullFling'): "a force pull's flight (NET_MSG_FORCE_PULL)",
    ('src/game/gun.c', 'gunInitProjectileObject'): "a thrown or fired object: its thrower's, a guard's copied (NET_MSG_COOP_SHOT)",
    ('src/game/propobj.c', 'doorFinishOpen'): "a fall-away door, opened on every machine (NET_OBJECT_DOOR)",
    ('src/game/propobj.c', 'gevrCoopGunFly'): "the host's throw or knock of a shared gun or item",
    ('src/game/propobj.c', 'gevrCoopGunKick'): "the host's knock of a shared gun or item",
    ('src/game/propobj.c', 'objBounce'): "a shot's knock: crates, shared guns and setup pickups are routed first",
    ('src/game/propobj.c', 'objDrop'): "a drop: a guard's gun or carried setup object is named (gevrCoopGuardDropped)",
    ('src/game/propobj.c', 'objFall'): "a support destroyed (NET_OBJECT_DESTROYED replays the cause); the fall is each machine's",
    ('src/game/propobj.c', 'projectileReset'): "clears a projectile (no flight)",
    ('src/game/propobj.c', 'propobjSetDropped'): "the start of a drop; objDrop names it",
}
PROJECTILE_PATTERN = re.compile(r"sub_GAME_7F03FDA8\s*\(|\|=\s*PROJECTILEFLAG_AIRBORNE"
                                r"|\b(?:projectile|p|pr)->speed\b(?:\.[xyz]|\.f\[[^\]]*\])?\s*[-+*]?=(?!=)")
BUILD_DEFINES = {'GEVR', 'VERSION_US', 'PLATFORM_64BIT', '_LANGUAGE_C', 'LANG_US'}


def _condition(expr):
    expr = re.sub(r"defined\s*\(\s*(\w+)\s*\)|defined\s+(\w+)",
                  lambda m: '1' if (m.group(1) or m.group(2)) in BUILD_DEFINES else '0', expr)
    expr = expr.replace('&&', ' and ').replace('||', ' or ').replace('!', ' not ')
    expr = re.sub(r"\b[A-Za-z_]\w*\b", lambda m: m.group(0) if m.group(0) in ('and', 'or', 'not')
                  else ('1' if m.group(0) in BUILD_DEFINES else '0'), expr)
    try:
        return bool(eval(expr, {}, {}))
    except Exception:
        return True


def _as_built(text):
    """the source as the GEVR build compiles it: comments, strings and untaken branches blanked"""
    text = re.sub(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'',
                  lambda m: ''.join(c if c == '\n' else ' ' for c in m.group()), text, flags=re.S)
    out, stack = [], []   # each open #if: [taking it now, a branch was taken]
    for line in text.split('\n'):
        m = re.match(r"\s*#\s*(ifdef|ifndef|if|elif|else|endif)\b(.*)", line)
        if m:
            kind, rest = m.group(1), m.group(2).strip()
            if kind in ('ifdef', 'ifndef', 'if'):
                word = rest.split()[0] if rest.split() else ''
                c = (word in BUILD_DEFINES) if kind == 'ifdef' else (word not in BUILD_DEFINES) if kind == 'ifndef' else _condition(rest)
                stack.append([c, c])
            elif kind == 'elif' and stack:
                c = not stack[-1][1] and _condition(rest)
                stack[-1] = [c, stack[-1][1] or c]
            elif kind == 'else' and stack:
                stack[-1] = [not stack[-1][1], True]
            elif kind == 'endif' and stack:
                stack.pop()
            out.append('')
            continue
        out.append(line if all(s[0] for s in stack) else '')
    return '\n'.join(out)


def projectile_sites():
    """{(file, function)} of every function body that gives an object a projectile"""
    found = set()
    for path in sorted(list((ROOT / 'src').rglob('*.c')) + list((ROOT / 'port/src').rglob('*.c'))):
        text = path.read_text(encoding='utf-8', errors='replace')
        if not PROJECTILE_PATTERN.search(text):
            continue
        built = _as_built(text)
        bodies, depth, name, start = [], 0, None, 0
        for i, c in enumerate(built):
            if c == '{':
                if depth == 0:
                    head = built[max(built.rfind(';', 0, i), built.rfind('}', 0, i)) + 1:i]
                    names = re.findall(r"([A-Za-z_]\w*)\s*\(", head)
                    name, start = (names[-1] if names else None), i
                depth += 1
            elif c == '}':
                depth -= 1
                if depth == 0 and name:
                    bodies.append((name, start, i))
        for m in PROJECTILE_PATTERN.finditer(built):
            for name, start, end in bodies:
                if start < m.start() < end:
                    found.add((path.relative_to(ROOT).as_posix(), name))
    return found


def main():
    coop = (ROOT / 'port/src/net/net_coop.c').read_text()
    core = (ROOT / 'port/src/net/net_core.c').read_text()
    ai = (ROOT / 'src/game/chrai.c').read_text()
    props = (ROOT / 'src/game/propobj.c').read_text()
    blast = (ROOT / 'src/game/explosion.c').read_text()
    player = (ROOT / 'src/game/bondview2.c').read_text()
    effects = coop[coop.index('/* ---- Shared effects from'):coop.index('/*\n * Mission gadgets the whole party')]
    handlers = ('DestroyObject', 'MoveObject', 'SetObjectFlags', 'UnsetObjectFlags',
                'SetObjectFlags2', 'UnsetObjectFlags2', 'TvChangeScreenBank', 'SwitchSky',
                'ObjectRocketLaunch', 'SfxPlay', 'SfxStopChannel', 'SfxSetChannelVolume',
                'SfxFadeChannelVolume', 'SfxEmitFromObject', 'SfxEmitFromPad',
                'MusicPlaySlot', 'MusicStopSlot')
    ai_cases = '\n'.join(block(ai, '                case AI_' + name + ':') for name in handlers)
    # The network preamble is exercised before the renderer allocates a blast.
    create = block(blast, 'explosionCreate(PropRecord *arg0,')
    start = create.index('#ifdef GEVR')
    end = create.index('\n#endif\n\n#if defined(VERSION_US)', start) + len('\n#endif')
    parts = {
        'EFFECTS': effects,
        'HEADER': block(coop, 'static void coopHeader(struct netbuf *b, u8 type)\n{'),
        'AI_CASES': ai_cases,
        'GLASS': block(props, 'void sub_GAME_7F04DCB4('),
        'OBJECTS': '\n'.join(block(core, sig) for sig in (
            'static bool netSnapshotObjectType(', 'static ObjectRecord *netObjectByIndex(',
            'static int netObjectIndex(', 'static void netSendObjectEvent(',
            'void netSendObjectPickup(',
            'void netSendObjectDestroyed(', 'void netSendHostDoorState(', 'void netSendHostDoorLock(',
            'void netSendHostDoorHold(',
            'void netSendHostGlassBreak(', 'static void netSendWorldSnapshot(')),
        'DESTROYED': '\n'.join(block(props, sig) for sig in (
            'bool check_if_destroyable_object_type(', 'void gevrNetObjectDestroyed(ObjectRecord *obj, s32 playernum)\n{')),
        'RECEIVE_OBJECT': block(core, '        case NET_MSG_OBJECT_STATE:'),
        'RECEIVE_SNAPSHOT': block(core, '        case NET_MSG_WORLD_SNAPSHOT:'),
        'SEND_BLAST': '\n'.join(block(core, sig) for sig in (
            'void netSendExplosionAs(', 'void netSendExplosion(')),
        'CREATE_BLAST': create[start:end],
        'RECEIVE_BLAST': block(blast, 'void gevrNetExplosionReceive('),
        'TICK_BLAST': block(player, 'void bondviewPlayerTickExplode('),
    }
    fixture = (ROOT / 'port/tests/coop_world_native.c').read_text()
    for marker, code in parts.items():
        fixture = fixture.replace('/* INSERT_' + marker + ' */', code)
    # Verify the exercised handlers are actually wired into the game paths.
    assert 'gevrCoopScriptEffect(AiListp, Offset);' in ai
    # #374: the destroyed state is set in one place, which tells the party
    explode = block(props, 'void objExplode(ObjectRecord *obj, coord3d *target_pos, s32 playernum)')
    assert explode.index('->state |= PROPSTATE_DESTROYED;') < explode.index('netSendObjectDestroyed(obj, playernum);')
    assert props.count('state |= PROPSTATE_DESTROYED;') == 2   # objExplode, and glass (sub_GAME_7F04DCB4)
    assert 'coopHostClock(now);' in block(coop, 'void netCoopHostTick(')
    # #374: a guard's dropped gun is one for the party, named by guard and hand (net_coop.c)
    drop = block(props, 's32 objDrop(PropRecord *prop)')
    assert 'gevrCoopGuardGunPlaced(prop);' in drop
    # #377: every drop type is named (a surrender, a hit, a script's, a death): the seed
    # comes before the drop type's throw and the hook after it, outside every branch
    chain = drop.index('if (projectile->droptype == DROPTYPE_SURRENDER')
    hook = drop.index('gevrCoopGuardDropped(parent->chr, prop, projectile->droptype);')
    assert drop.index('gevrCoopGuardDropSeed(parent->chr, prop, projectile->droptype, &gevrSeed)') < chain
    assert chain < drop.index('DROPTYPE_HAT') < drop.index('// DROPTYPE_OWNERREAP') < hook < drop.index('while (root->parent != NULL)')
    assert 'droptype' not in drop[drop.index('// DROPTYPE_OWNERREAP'):hook]
    assert drop.count('gevrCoopGuardDropped(parent->chr') == 1
    # net_coop.c turns away only a guard's grenade (NET_MSG_COOP_SHOT) and its hat
    assert set(re.findall(r'DROPTYPE_\w+', block(coop, 'void gevrCoopGuardDropped('))) == {'DROPTYPE_THROWGRENADE', 'DROPTYPE_HAT'}
    # a client keeps a living guard's gun in its hand until the host's throw drops it
    assert 'else if (coopGunLetGo(chr, hand)) {}' in block(coop, 'static void coopSyncHand(')
    assert 'coopGunDropHeld(g);' in coop and 'coopGunLetGoTick();' in block(coop, 'static void coopGunClientTick(void)\n{')
    assert 'gevrCoopGuardGunRested(obj);' in props
    # #377 audit: a late joiner is told where the party's guns lie and which were taken,
    # before the roster removes the guards that dropped them
    roster = block(coop, 'static void coopSendRoster(int slot)')
    assert roster.index('coopGunSendRoster(slot);') < roster.index('coopWriteRemove(&buf, s);')
    assert 'netCoopSendTo(to, buf.data, buf.wp);' in block(coop, 'static void coopSendGunTo(')
    # #377 audit: a new way to give an object a flight fails here until someone decides
    # whether it needs routing (PROJECTILE_SITES above)
    sites = projectile_sites()
    assert sites == set(PROJECTILE_SITES), ('new', sorted(sites - set(PROJECTILE_SITES)),
                                            'gone', sorted(set(PROJECTILE_SITES) - sites))
    # objBounce routes every collectable type before the game's own knock: crates first,
    # then a shared gun or a setup pickup, all objIsCollectable's types (net_coop.c)
    bounce = block(props, 'void objBounce(ObjectRecord *obj, coord3d *arg1)')
    own = bounce.index('sub_GAME_7F03FDA8(obj->prop);')
    assert bounce.index('if (gevrAmmoNetworked(obj))') < bounce.index('if (gevrCoopGuardGunShot(obj, world.f, get_cur_playernum()))') < own
    collectable = set(re.findall(r'case (PROPDEF_\w+):', block(props, 'bool objIsCollectable(PropDefHeaderRecord *obj)')))
    routed = set(re.findall(r'(PROPDEF_\w+)', block(coop, 'static int coopItemType(int type)\n{')))
    assert collectable == routed and len(collectable) == 6, (collectable, routed)
    shot = block(coop, 'int gevrCoopGuardGunShot(')
    assert 'coopItemType(obj->type)' in shot and 'netSetupObjectIndex(obj)' in shot
    # #377: a freed object leaves the party's records; a full pool frees a shared gun last,
    # and then from every screen (net_coop.c gevrCoopWeaponEvicted)
    free = block(props, 'void objFree(ObjectRecord* obj, s32 freeprop, s32 canregen)')
    assert free.index('gevrCoopObjectFreed(obj);') < free.index('if (obj->prop != NULL)')
    create = block(props, 'WeaponObjRecord* weaponCreate(')
    assert 'if (gevrCoopKeepsWeapon((ObjectRecord *)slot))' in create
    last = create.rindex('gevrCoopWeaponEvicted(')
    assert last < create.index('objFreePermanently(', last) < create.rindex('return NULL;')
    assert 'coopGunHostTick();' in block(coop, 'void netCoopHostTick(')
    assert 'coopGunReset();' in block(coop, 'void netCoopStageLoaded(')
    gun_case = coop[coop.index('        case NET_MSG_COOP_GUN:'):]
    gun_case = gun_case[:gun_case.index('            break;')]
    # a list's equip (NET_COOP_GUN_EQUIP, the host's only) has its own receiver; the rest is the gun's
    assert 'coopReceiveGun(slot, from_host, b);' in gun_case and 'coopReceiveEquip(b);' in gun_case
    assert 'gevrCoopGuardGunTaken(obj, netActingSlot())' in block(core, 'void netSendObjectPickup(')
    gun_route = core[core.index('        case NET_MSG_COOP_GUN:'):core.index('        case NET_MSG_COOP_HIT:')]
    assert 'peer == s_server_peer' in gun_route and 'netPeerOwnsSlot(peer, slot_id)' in gun_route
    assert 'coopClockReset();' in block(coop, 'void netCoopPlayerJoined(')
    assert 'coopSendScriptSnapshot(slot);' in block(coop, 'static void coopSendRoster(')
    assert 'coopScriptReset();' in block(coop, 'void netCoopStageLoaded(')
    route = core[core.index('        case NET_MSG_CHR_STATE:'):core.index('        case NET_MSG_COOP_HIT:')]
    assert 'case NET_MSG_COOP_CLOCK:' in route and 'case NET_MSG_COOP_SCRIPT:' in route
    assert 'peer != s_server_peer' in route and 'netIsHost()' in route
    with tempfile.TemporaryDirectory(prefix='gevr-coop-world-') as temp:
        source, exe = Path(temp) / 'world.c', Path(temp) / 'world'
        source.write_text(fixture)
        flags = ['-std=c11', '-O1', '-g', '-fms-extensions',
                 '-Wno-builtin-declaration-mismatch', '-Wno-incompatible-pointer-types', *sanitize('-fsanitize=address,undefined'),
                 '-fno-omit-frame-pointer', '-no-pie']
        flags += ['-D' + v for v in ('GEVR=1', 'PLATFORM_64BIT=1', '_LANGUAGE_C=1',
                                     'VERSION=2', 'VERSION_US=1', 'LANG_US=1')]
        flags += ['-I' + str(ROOT / p) for p in ('.', 'include', 'src', 'src/game',
                                                'port/include', 'port/src', 'port/src/net')]
        result = subprocess.run([shutil.which('gcc') or 'gcc', *flags, str(source),
                                 str(ROOT / 'port/src/net/netbuf.c'), '-lm', '-o', str(exe)],
                                capture_output=True, text=True)
        if result.returncode:
            raise RuntimeError(result.stderr)
        subprocess.run([str(exe)], check=True)


if __name__ == '__main__':
    main()
