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
            'void netSendObjectDestroyed(',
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
    assert 'case NET_MSG_COOP_GUN: coopReceiveGun(slot, from_host, b); break;' in coop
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
