"""A campaign chosen in a running game (Options > Mods, a hack ROM added) waits for
the next start (port/vr/vr_launcher.cpp gevrCampaignChoose): the running game keeps
the campaign it booted, whose ROM and tables are loaded, and Restart Game applies
the choice. It switched the ROM layout and VrCampaign at once before (found in
review), under the loaded ROM and the online engine.

The production functions are compiled with g++ against stubs and played: a choice
before the boot, the boot, a choice in the game, the same choice undone. Then the
class guard: the ROM layout is switched only by gevrCampaignChoose (and the
launcher's join of another campaign's game, which runs before any boot).
"""
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

root = Path(__file__).resolve().parents[2]
launcher = (root / 'port/vr/vr_launcher.cpp').read_text(encoding='utf-8')
settings = (root / 'port/vr/vr_settings.cpp').read_text(encoding='utf-8')


def block(start, end_marker):
    """from start to the end of the function or struct that end_marker begins"""
    a = launcher.index(start)
    b = launcher.index(end_marker, a)
    opening = launcher.index('{', b)
    end = opening + 1
    depth = 1
    while depth:
        depth += (launcher[end] == '{') - (launcher[end] == '}')
        end += 1
    return launcher[a:end]


FIXTURE = r'''
#include <cassert>
#include <cstdio>
#include <string>
static int VrCampaign = 0, VrCampaignNext = -1, VrBeanCommunityEdition = 0;
static char g_ActiveExtTexPack[64] = "";
static int s_layout = 0, s_saved = -1, s_saves = 0;
static void gevrRomCampaignSet(int c) { s_layout = c; }
/* the ini's Campaign line, as vr_settings.cpp writes it (checked below) */
static void vrSettingsSave(void) { s_saved = VrCampaignNext >= 0 ? VrCampaignNext : VrCampaign; s_saves++; }
%s
%s
int main()
{
    // before the boot (the launcher, or the boot itself): this start's campaign
    gevrCampaignChoose(2);
    assert(VrCampaign == 2 && s_layout == 2 && s_saved == 2 && VrCampaignNext == -1);
    gevrBootChoiceRemember();
    assert(!(gevrBootChoiceNow() != s_bootChoice));
    // in the running game: saved for the next start, the loaded campaign kept, Restart Game offered
    gevrCampaignChoose(3);
    assert(VrCampaign == 2 && s_layout == 2);
    assert(s_saved == 3 && gevrCampaignChosen() == 3);
    assert(gevrBootChoiceNow() != s_bootChoice);
    // chosen back: nothing waits, no restart asked
    gevrCampaignChoose(2);
    assert(VrCampaignNext == -1 && s_saved == 2 && VrCampaign == 2 && s_layout == 2);
    assert(!(gevrBootChoiceNow() != s_bootChoice));
    std::puts("ok");
    return 0;
}
'''


def main():
    gxx = shutil.which('g++')
    if not gxx:
        print('SKIP: needs g++')
        return 0
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''))
        if not ok:
            failed.append(name)

    choose = block('static bool s_gameBooted;', 'static void gevrCampaignChoose(')
    boot = block('struct GevrBootChoice {', 'static void gevrBootChoiceRemember()')
    tmp = Path(tempfile.mkdtemp(prefix='gevr-campaign-'))
    src = tmp / 'campaign.cpp'
    src.write_text(FIXTURE % (choose, boot), encoding='utf-8')
    exe = tmp / 'campaign.exe'
    built = subprocess.run([gxx, '-std=c++17', '-O1', str(src), '-o', str(exe)], capture_output=True, text=True)
    check('the production functions compile', built.returncode == 0, built.stderr[-600:])
    if built.returncode == 0:
        ran = subprocess.run([str(exe)], capture_output=True, text=True)
        check('a choice in a running game waits for the next start; before the boot it is this one',
              ran.returncode == 0 and 'ok' in ran.stdout, (ran.stderr or ran.stdout)[-400:])
    check('the ini saves the next start\'s campaign',
          'iniPrintf(f, "Campaign=%d\\n", VrCampaignNext >= 0 ? VrCampaignNext : VrCampaign);' in settings)
    # the class: who switches the ROM layout
    others = [launcher.count('\n', 0, m.start()) + 1 for m in re.finditer(r'gevrRomCampaignSet\((?!VrCampaign\);)', launcher)]
    allowed = launcher.count('gevrRomCampaignSet(VrCampaign);')
    check('the ROM layout switched only by gevrCampaignChoose and the launcher\'s other-campaign join',
          allowed == 2 and not others, f'{allowed} gevrRomCampaignSet(VrCampaign), others at lines {others}')
    # the in-game combo shows the chosen campaign, not the running one
    row = block('static void gevrCampaignRow(', 'static void gevrCampaignRow(')
    check('Options > Mods shows and sets the chosen campaign',
          'int chosen = gevrCampaignChosen();' in row and '&VrCampaign' not in row)
    shutil.rmtree(tmp, ignore_errors=True)
    print('FAIL' if failed else 'PASS: a campaign chosen in the game waits for Restart Game')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
