"""A campaign chosen in a running game (Options > Mods, a hack ROM added) waits for
the next start (port/vr/vr_menus.cpp gevrCampaignChoose): the running game keeps
the campaign it booted, whose ROM and tables are loaded, and Restart Game applies
the choice. A mod campaign (docs/rom-hack-converter.md) is a cartridge and a mod's id,
and its choice waits the same way (VrCampaignModNext): its scripts or patched ROM load with
the game. It switched the ROM layout and VrCampaign at once before (found in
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
launcher = (root / 'port/vr/vr_menus.cpp').read_text(encoding='utf-8')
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
#include <cstring>
#include <string>
static int VrCampaign = 0, VrCampaignNext = -1, VrBeanCommunityEdition = 0;
static char VrCampaignMod[33] = "", VrCampaignModNext[33] = "";
static int VrCampaignModNextSet = 0;
static char g_ActiveExtTexPack[64] = "";
static int s_layout = 0, s_saved = -1, s_saves = 0;
static std::string s_savedMod;
static void gevrRomCampaignSet(int c) { s_layout = c; }
/* the ini's Campaign and CampaignMod lines, as vr_settings.cpp writes them (checked below) */
static void vrSettingsSave(void)
{
    s_saved = VrCampaignNext >= 0 ? VrCampaignNext : VrCampaign;
    s_savedMod = VrCampaignModNextSet ? VrCampaignModNext : VrCampaignMod;
    s_saves++;
}
static void gevrCampaignChoose(int campaign, const char *mod = "");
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
    // a mod campaign on the running cartridge: the mod waits too, and Restart Game is offered
    gevrCampaignChoose(2, "tactical");
    assert(VrCampaign == 2 && !VrCampaignMod[0] && s_savedMod == "tactical" && !strcmp(gevrCampaignModChosen(), "tactical"));
    assert(gevrBootChoiceNow() != s_bootChoice);
    gevrCampaignChoose(2);
    assert(!VrCampaignModNextSet && s_savedMod.empty() && !(gevrBootChoiceNow() != s_bootChoice));
    std::puts("ok");
    return 0;
}
'''


# The row itself (found in review): gevrCampaignAction(gevrCampaignCombo(&chosen, ...), chosen)
# read chosen in one argument while the other wrote it, so the order of evaluation
# (g++ goes right to left) saved the old campaign. Played: the combo picks campaign 3.
ROW_FIXTURE = r'''
#include <cassert>
#include <cstdio>
#include <string>
typedef unsigned int Uint32;
struct ImVec4 { float x, y, z, w; };
enum { ImGuiCol_TextDisabled };
namespace ImGui {
static void TextWrapped(const char *, ...) {}
static void AlignTextToFramePadding() {}
static void SameLine() {}
static void TextColored(const ImVec4 &, const char *, ...) {}
static float GetFontSize() { return 16.0f; }
static ImVec4 GetStyleColorVec4(int) { return ImVec4(); }
}
enum { GEVR_START_ROW_NONE, GEVR_START_ROW_CAMPAIGN };
struct GevrCampaigns { bool gfGood = true, tndGood = true, mirrorGood = true, marioGood = true;
                       std::string gfNote, tndNote, mirrorNote, marioNote; };
static GevrCampaigns s_campaigns;
static void gevrCampaignsTick(Uint32) {}
static bool netIsActive() { return false; }
static int gevrCampaignChosen() { return 0; }
#define GEVR_MOD_ID_MAX 32
static const char *gevrCampaignModChosen() { return ""; }
static void gevrLauncherModsTick() {}
static std::string gevrLauncherModFooter() { return std::string(); }
static int gevrCampaignCombo(int *campaign, const bool *, bool, float, char *mod)
{
    *campaign = 3;
    std::snprintf(mod, GEVR_MOD_ID_MAX + 1, "tactical");
    return GEVR_START_ROW_CAMPAIGN;
}
static int s_action = -1, s_campaign = -1;
static std::string s_mod;
static void gevrCampaignAction(int action, int campaign, const char *mod) { s_action = action; s_campaign = campaign; s_mod = mod; }
%s
int main()
{
    gevrCampaignRow(1, ImVec4(), ImVec4());
    std::printf("action %%d campaign %%d\n", s_action, s_campaign);
    assert(s_action == GEVR_START_ROW_CAMPAIGN && s_campaign == 3 && s_mod == "tactical");
    std::puts("ok");
    return 0;
}
'''


PICKER_FIXTURE = r'''
#include "gevr_modpack.h"
#include "gevr_romhack.h"
#include <atomic>
#include <cassert>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <algorithm>
#include <memory>
#include <cctype>
#include <vector>
enum { GEVR_CAMPAIGN_COUNT = 5 };
bool s_campaignInstalled[5] = {true};
const char *gevrCampaignTitle(int) { return "GoldenEye"; }
int gevrCampaignChosen() { return 0; }
const char *gevrCampaignModChosen() { return ""; }
void gevrCampaignChoose(int) { assert(false); }
static bool opens, listUp;   /* the picker opens; the game's own file list is still up */
bool gevrOpenPicker(const char *) { return opens; }
bool gevrFileListUp() { return listUp; }
std::string gevrTakePickResult() { return {}; }
void gevrModStartup() {}
unsigned gevrModSessionPlayMode() { return GEVR_MOD_PLAY_FLAT; }
const gevrModInfo *gevrModActive() { return nullptr; }
int gevrModRemove(const char *, char *, size_t) { return -1; }
static bool installed;
static bool many, script;
int gevrModInstallZipFile(FILE *f, gevrModInfo *out, int (*progress)(int, void *), void *ud, char *, size_t) {
    assert(f && progress(50, ud));
    strcpy(out->m.title, "Tactical");
    out->m.kind = GEVR_MOD_CAMPAIGN;
    script = true;
    return 0;
}
int gevrModList(char (*ids)[GEVR_MOD_ID_MAX+1], int cap) {
    if (many) {
        for (int i=0; i<cap && i<150; ++i) snprintf(ids[i], GEVR_MOD_ID_MAX+1, "hack-%03d", i);
        return cap < 150 ? cap : 150;
    }
    strcpy(ids[0], "overlay");
    strcpy(ids[1], "hack");
    strcpy(ids[2], "other");
    strcpy(ids[3], "alpha");
    if (script) strcpy(ids[4], "script");
    return script ? 5 : installed ? 4 : 1;
}
int gevrModLoad(const char *id, gevrModInfo *info, char *, size_t) {
    *info = {};
    strcpy(info->m.id, id);
    info->m.kind = strcmp(id, "overlay") ? GEVR_MOD_ROM : GEVR_MOD_OVERLAY;
    if (!strcmp(id, "script")) info->m.kind = GEVR_MOD_CAMPAIGN;
    strcpy(info->m.title, !strcmp(id, "alpha") ? "Alpha" : "Same");
    info->m.playModes = GEVR_MOD_PLAY_ALL;
    return 0;
}
#define GEVR_CAMPAIGN_GE 0
const char *gevrCampaignRomFile(int) { return "ge.z64"; }
std::string dataDir() { return "."; }
void gevrHackClear(gevrHackChoices *c) { *c = {}; }
int gevrRomHackImport(FILE *f, const char *label, const char *, const char *, gevrHackChoices *choices, char *why, size_t len) {
    if (!f) {
        assert(choices->selected == 1 && choices->count == 2);
        gevrHackClear(choices);
        installed = true;
        snprintf(why, len, "Imported");
        return 0;
    }
    if (!strcmp(label, "multiple.rar")) {
        choices->count = 2;
        return 1;
    }
    assert(!strcmp(label, "test.bps") && fgetc(f) == 'B');
    installed = true;
    snprintf(why, len, "Imported");
    return 0;
}
/* picker */
int main() {
    gevrLauncherModsTick();
    assert(s_modsView.mods.size() == 1 && s_modsView.mods.front().base == -1 && !gevrLauncherModCampaign("overlay"));
    for (bool cancel : {true, false}) {
        gevrLauncherModPicked(tmpfile(), nullptr, "multiple.rar");
        do { gevrLauncherModsTick(); std::this_thread::yield(); } while (s_modsView.busy);
        assert(s_modsView.choosing && !installed);
        if (cancel) s_modsView.cancelChoice = true;
        else s_modsView.choice = 1;
        do { gevrLauncherModsTick(); std::this_thread::yield(); } while (s_modsView.busy);
        assert(!s_modsView.choosing && !s_modsView.archive.count && installed == !cancel);
    }
    /* the desktop's dialog has answered by the time it returns: nothing handed over is a cancel;
     * the game's own list (PC VR) is up for as long as the player looks, and the pick waits */
    opens = true;
    s_modsView.wantPick = true;
    gevrLauncherModsTick();
    assert(!s_modPicking && s_modsView.message.empty());
    listUp = s_modsView.wantPick = true;
    for (int i = 0; i < 3; i++) gevrLauncherModsTick();
    assert(s_modPicking && !s_modsView.message.empty());
    listUp = false;
    gevrLauncherModsTick();
    assert(!s_modPicking && s_modsView.message.empty());
    FILE *f = tmpfile();
    assert(f);
    fputc('B', f);
    rewind(f);
    gevrLauncherModPicked(f, nullptr, "test.bps");
    do { gevrLauncherModsTick(); std::this_thread::yield(); } while (s_modsView.busy);
    assert(s_modsView.mods.size() == 4 && gevrLauncherModCampaign("hack"));
    assert(gevrLauncherModCampaign("hack")->title != gevrLauncherModCampaign("other")->title);
    assert(s_modCampaigns.front().title == "Alpha");
    for (auto &row : s_modsView.mods) if (row.base >= 0) assert(row.title == gevrLauncherModCampaign(row.id.c_str())->title);
    assert(!s_modsView.bad && s_modsView.message == "Imported");
    s_modsView.packPicker = true;
    gevrLauncherModPicked(tmpfile(), nullptr, "script.zip");
    do { gevrLauncherModsTick(); std::this_thread::yield(); } while (s_modsView.busy);
    assert(script && !s_modsView.packPicker && gevrLauncherModCampaign("script"));
    assert(!gevrLauncherModCampaign("script")->rom && gevrLauncherModCampaign("hack")->rom);
    many = true;
    gevrLauncherModsRescan();
    assert(s_modsView.mods.size() == 150 && gevrLauncherModCampaign("hack-149"));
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
    check('the ini saves the next start\'s mod campaign',
          'iniPrintf(f, "CampaignMod=%s\\n", VrCampaignModNextSet ? VrCampaignModNext : VrCampaignMod);' in settings)
    front = (root / 'src/game/front.c').read_text(encoding='utf-8')
    restart = front.split('if (gevrResumeIs(GEVR_RESUME_OPTIONS)', 1)[1].split('}', 1)[0]
    check('Restart Game reads the campaign saves before skipping to file select (#420)',
          0 <= restart.find('fileValidateSaves();') < restart.find('menu_update = MENU_FILE_SELECT;'))
    # the class: who switches the ROM layout
    others = [launcher.count('\n', 0, m.start()) + 1 for m in re.finditer(r'gevrRomCampaignSet\((?!VrCampaign\);)', launcher)]
    allowed = launcher.count('gevrRomCampaignSet(VrCampaign);')
    check('the ROM layout switched only by gevrCampaignChoose',
          allowed == 1 and not others, f'{allowed} gevrRomCampaignSet(VrCampaign), others at lines {others}')
    # the in-game combo shows the chosen campaign, not the running one
    row = block('static void gevrCampaignRow(', 'static void gevrCampaignRow(')
    check('Options > Mods shows and sets the chosen campaign',
          'int chosen = gevrCampaignChosen();' in row and '&VrCampaign' not in row)
    # the row played: the action gets the campaign the combo just chose, at -O0 and -O2
    (tmp / 'row.cpp').write_text(ROW_FIXTURE % row, encoding='utf-8')
    for opt in ('-O0', '-O2'):
        rowexe = tmp / f'row{opt}.exe'
        built = subprocess.run([gxx, '-std=c++17', opt, str(tmp / 'row.cpp'), '-o', str(rowexe)], capture_output=True, text=True)
        ran = subprocess.run([str(rowexe)], capture_output=True, text=True) if built.returncode == 0 else None
        check(f'Options > Mods saves the campaign the combo chose ({opt})',
              ran is not None and ran.returncode == 0 and 'ok' in ran.stdout,
              built.stderr[-600:] if ran is None else (ran.stdout + ran.stderr)[-300:])
    # Run the picker handoff and rescan against a fake importer and two pack kinds.
    picker = launcher[launcher.index('struct LauncherModCampaign {'):launcher.index('} s_modsView;') + len('} s_modsView;')]
    picker += block('static std::mutex s_modPickLock;', 'static void gevrLauncherModsTick()')
    src.write_text(PICKER_FIXTURE.replace('/* picker */', picker), encoding='utf-8')
    built = subprocess.run([gxx, '-std=c++17', '-I', str(root / 'port/include'), str(src), '-o', str(exe)],
                           capture_output=True, text=True)
    ran = subprocess.run([str(exe)], capture_output=True, text=True, timeout=10) if not built.returncode else None
    check('the picked file and label reach the importer and only ROM packs appear',
          ran is not None and ran.returncode == 0, built.stderr[-800:] if ran is None else ran.stderr)
    shutil.rmtree(tmp, ignore_errors=True)
    print('FAIL' if failed else 'PASS: a campaign chosen in the game waits for Restart Game')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
