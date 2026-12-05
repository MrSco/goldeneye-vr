"""A folder for building the settings table (port/src/gevr_settings.c) natively:
the net headers it includes, as the few calls port/tests/settings_table_stubs.h
answers, and the table itself, copied in so its "net/..." includes find them."""
from pathlib import Path
import re
import shutil

# a top-level global's literal initial value: int VrX = 1; float VrY = 0.35f; bool VrZ = false;
DEFINITION = re.compile(r'^\s*(?:int|float|bool)\s+(Vr\w+)\s*=\s*(-?[0-9][0-9.]*f?|true|false)\s*;')
CONDITION = re.compile(r'^\s*#\s*(if|ifdef|ifndef|elif|else|endif)\b')


def builtins(root, stubs):
    """gevrTestApplyBuiltIns(): every global the stubs define set to its initial value in
    the game's own files (port/vr/vr_settings_defaults.c, vr_settings.cpp), as this
    flavour's preprocessor picks it (#ifdef GEVR_FLAT ...): what a fresh start holds."""
    names = set(re.findall(r'\bVr\w+', stubs))
    out = ['static void gevrTestApplyBuiltIns(void)', '{']
    for name in ('port/vr/vr_settings_defaults.c', 'port/vr/vr_settings.cpp'):
        depth = 0
        for line in (root / name).read_text(encoding='utf8').splitlines():
            if CONDITION.match(line):
                out.append(line.split('//')[0].rstrip())
                continue
            m = DEFINITION.match(line)
            if depth == 0 and m and m.group(1) in names:
                out.append(f'    {m.group(1)} = {m.group(2)};')
            depth += line.count('{') - line.count('}')
    out.append('}')
    return '\n'.join(out) + '\n'


def make(temp, root):
    temp, root = Path(temp), Path(root)
    net = temp / 'net'
    net.mkdir(exist_ok=True)
    (net / 'net_core.h').write_text('#pragma once\n#include <stdbool.h>\n'
                                    '#ifdef __cplusplus\nextern "C" {\n#endif\n'
                                    'bool netIsActive(void);\nbool netIsHost(void);\nbool netLocalIsPermanentSpectator(void);\n'
                                    '#ifdef __cplusplus\n}\n#endif\n')
    game = (root / 'port/src/net/net_game.h').read_text(encoding='utf8')
    cfg = game[game.index('enum { CFG_'):]
    cfg = cfg[:cfg.index('};') + 2]
    (net / 'net_game.h').write_text('#pragma once\n' + cfg + '\n#ifdef __cplusplus\nextern "C" {\n#endif\n'
                                    'int gevrNetConfigCoop(void);\nint gevrNetConfigPve(void);\nint gevrNetConfigGet(int field);\n'
                                    'int gevrCoopFastReinforcements(void);\nvoid gevrNetConfigSet(int field, int value);\n'
                                    'int netActiveMovementSpeed(void);\n#ifdef __cplusplus\n}\n#endif\n')
    shutil.copy(root / 'port/src/net/net_rules.h', net / 'net_rules.h')
    shutil.copy(root / 'port/src/gevr_settings.c', temp / 'gevr_settings.c')
    stubs = (root / 'port/tests/settings_table_stubs.h').read_text(encoding='utf8')
    (temp / 'settings_builtins.h').write_text(builtins(root, stubs), encoding='utf8')
    return temp / 'gevr_settings.c'
