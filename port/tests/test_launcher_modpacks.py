"""Options > Mods' mod packs (docs/mod-system.md, plan step 2b), cut from vr_menus.cpp.

Drives gevrLauncherModsTick, the MODS row's state, the CAMPAIGN list's mods
and the campaign choice (gevrCampaignChoose: this start's before the game
boots, the next start's once it runs) against the real installer
(port/src/gevr_modpack.c, gevr_sha256.c, gevr_patch.c, miniz), with the PC's picker stood
in for: a pick handed over as an open file, a cancel, a failure, a cancelled
install, a temporary copy deleted after, removal (never the mod the running
game plays), a mod campaign staying on its own cartridge, and a mod made for
one play mode listed but not choosable in the other (built as PC VR, so
Play mode switches it; docs/mod-system.md, Play modes).
Run: python port/tests/test_launcher_modpacks.py
"""
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_modpack import MANIFEST, FILES, make_zip, sha256_list  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]


def balanced_end(text, opening):
    end, depth = opening + 1, 1
    while depth:
        depth += (text[end] == "{") - (text[end] == "}")
        end += 1
    return end


source = (ROOT / "port/vr/vr_menus.cpp").read_bytes().decode().replace("\r\n", "\n")
state = source[source.index("// Installed campaign mods, listed after the hacks"):
               source.index("// The campaign combo: GoldenEye or an installed hack campaign")]
start = source.index("// Import the picked file off the render thread.")
online = source.index("static bool gevrLauncherCampaignOnline()", start)
machinery = source[start:balanced_end(source, source.index("{", online))]
# the choice itself: a campaign and its mod, this start's or the next's
choice_at = source.index("/* the campaign chosen: the running one, or the next start's (VrCampaignNext) */")
choose = source.index("static void gevrCampaignChoose(int campaign, const char *mod)", choice_at)
choice = source[choice_at:balanced_end(source, source.index("{", choose))]
# the file select's line (Next start / Starts with) and the installed list's Remove
title_at = source.index("/* the file select's line under the folders (front.c)")
title_line = source[title_at:balanced_end(source, source.index("{", source.index("gevrTitleInfoLine(void)", title_at)))]
assert '"Sure?###remove" : "Remove###remove"' in source, "Remove and Sure? must keep one ID (a pad's focus stays)"

fixture = r'''
#include <algorithm>
#include <atomic>
#include <cassert>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "gevr_modpack.h"
#include "gevr_romlayout.h"
#include "gevr_romhack.h"
void gevrHackClear(gevrHackChoices *) {}
int gevrRomHackImport(FILE *, const char *, const char *, const char *, gevrHackChoices *, char *, size_t) { assert(false); return -1; }
const char *gevrCampaignRomFile(int) { return "ge.z64"; }
static std::string dataDir() { return ""; }


extern "C" {
int VrCampaign;
int VrCampaignNext = -1;
char VrCampaignMod[GEVR_MOD_ID_MAX + 1];
char VrCampaignModNext[GEVR_MOD_ID_MAX + 1];
int VrCampaignModNextSet;
int VrPlayMode = 1;   /* 1 stereo VR, 0 the flat screen (gevrModSessionPlayMode) */
const char *fsFullPath(const char *rel)
{
    static char buf[1024];
    if (rel[0] == '$' && rel[1] == 'S') { snprintf(buf, sizeof(buf), "save%s", rel + 2); return buf; }
    return rel;
}
FILE *fsFileOpenWrite(const char *name) { return fopen(fsFullPath(name), "wb"); }
void sysLogPrintf(int, const char *, ...) {}
/* gevr_romlayout.c's rows ("rom" packs start from GoldenEye's): no "rom" pack here */
const struct gevrRomLayout *gevrRomCampaignLayout(int) { return nullptr; }
void gevrLauncherModPicked(FILE *f, const char *removeAfter, const char *label);
/* gevr_romload.c's: a cartridge's co-op, and the running mod's manifest says co-op */
int gevrCampaignCoopOk(int campaign) { return gevrCampaignCoop(campaign) && (!gevrModActive() || gevrModActive()->m.coop); }
}

static bool s_campaignInstalled[GEVR_CAMPAIGN_COUNT] = { true, true, true, true, true };
static const char *gevrCampaignTitle(int c)
{
    static const char *const names[] = { "GoldenEye", "Goldfinger 64", "Tomorrow Never Dies", "Mirror Mode", "Mario Characters" };
    return c >= 0 && c < GEVR_CAMPAIGN_COUNT ? names[c] : "another campaign";
}
static int saves, romSets;
static void vrSettingsSave() { saves++; }
void gevrRomCampaignSet(int) { romSets++; }   /* gevr_romlayout.h's: the cartridge this start loads */
static void vr_log(const char *, ...) {}
static std::string pickResult;
static std::string gevrTakePickResult() { std::string r; r.swap(pickResult); return r; }
/* the PC's picker (pc_launcher.cpp): returns with the file handed over, or nothing for a cancel */
static std::string nextPick;
static bool nextPickIsCopy;
static bool listUp;   /* the game's own file list (vr_menus.cpp s_fileList), still up when the picker returns */
static bool gevrFileListUp() { return listUp; }
static bool gevrOpenPicker(const char *method)
{
    assert(!strcmp(method, "openModPicker"));
    if (!nextPick.empty()) gevrLauncherModPicked(fopen(nextPick.c_str(), "rb"), nextPickIsCopy ? nextPick.c_str() : nullptr, nextPick.c_str());
    return true;
}
static void gevrCampaignChoose(int campaign, const char *mod = "");
static bool s_gameBooted;   /* the game has booted: a choice is the next start's */
static bool s_saveCheckRunning;
static std::string startsWith;   /* gevrStartsWith's extras (HD, cheats) */
static std::string gevrStartsWith(int, bool) { return startsWith; }

/* STATE */
/* CHOICE */
/* MACHINERY */
/* TITLE */

static void settle()
{
    gevrLauncherModsTick();
    for (int i = 0; i < 20000 && s_modsView.busy; i++) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        gevrLauncherModsTick();
    }
    assert(!s_modsView.busy);
}

static void pick(const char *path, bool copy = false)
{
    nextPick = path ? path : "";
    nextPickIsCopy = copy;
    s_modsView.packPicker = true; s_modsView.wantPick = true;
    settle();
}

/* a failed check says what the row said */
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "check failed at line %d: %s\n  row message: %s\n", __LINE__, #c, s_modsView.message.c_str()); return 1; } } while (0)

static bool exists(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (f) fclose(f);
    return f != nullptr;
}

int main(int argc, char **argv)
{
    CHECK(argc == 7);
    const char *good = argv[1], *bad = argv[2], *copy = argv[3], *big = argv[4], *vrOnly = argv[5], *flatOnly = argv[6];

    gevrLauncherModsTick();
    CHECK(s_modsView.mods.empty() && s_modCampaigns.empty());

    /* a cancelled pick: no note left behind */
    pick(nullptr);
    CHECK(s_modsView.message.empty() && !s_modsView.busy);

    /* the game's own file list: up with nothing handed over yet is no cancel; down with nothing is */
    listUp = true;
    s_modsView.packPicker = true; s_modsView.wantPick = true;
    for (int i = 0; i < 3; i++) gevrLauncherModsTick();
    CHECK(s_modPicking && s_modsView.message == "Choose a mod ZIP." && s_modsView.packPicker);
    listUp = false;
    settle();
    CHECK(!s_modPicking && s_modsView.message.empty());

    /* a campaign mod installs and is listed under CAMPAIGN */
    pick(good);
    CHECK(s_modsView.message == "Installed Tactical 1.0.0. Select it under Campaign." && !s_modsView.bad);
    CHECK(s_modsView.mods.size() == 1 && s_modsView.mods[0].base >= 0 && s_modCampaigns.size() == 1);
    CHECK(s_modCampaigns[0].base == GEVR_CAMPAIGN_GF64 && s_modCampaigns[0].reason.empty());

    /* before the game boots, a choice is this start's: the cartridge and the mod */
    gevrCampaignChoose(GEVR_CAMPAIGN_GF64, "tactical");
    CHECK(VrCampaign == GEVR_CAMPAIGN_GF64 && !strcmp(VrCampaignMod, "tactical") && VrCampaignNext == -1 && !VrCampaignModNextSet);
    CHECK(!strcmp(gevrCampaignModChosen(), "tactical") && gevrLauncherModFooter().find("Tactical by Kelly-D-Ripper: solo or co-op") == 0);
    /* its cartridge's ROM decides whether it can be played */
    s_campaignInstalled[GEVR_CAMPAIGN_GF64] = false;
    gevrLauncherModsTick();
    CHECK(s_modCampaigns[0].reason == "needs Goldfinger 64" && s_modsView.mods[0].reason == "needs Goldfinger 64");
    CHECK(gevrLauncherModFooter() == "Tactical needs Goldfinger 64: add its ROM with this menu.");
    CHECK(!strcmp(VrCampaignMod, "tactical"));   /* still chosen: the ROM may come */
    s_campaignInstalled[GEVR_CAMPAIGN_GF64] = true;
    gevrLauncherModsTick();
    CHECK(s_modCampaigns[0].reason.empty());

    /* another cartridge chosen (the list, a hack's ROM adopted, a listed game joined): the mod is off */
    const int before = saves;
    gevrCampaignChoose(GEVR_CAMPAIGN_GE);
    CHECK(VrCampaign == GEVR_CAMPAIGN_GE && !VrCampaignMod[0] && saves == before + 1 && gevrLauncherModFooter().empty());

    /* a zip that fails a check: said, and nothing changes */
    pick(bad);
    CHECK(s_modsView.bad && s_modsView.message.find("checksum in files.sha256") != std::string::npos);
    CHECK(s_modsView.message.find("doesn't match its checksum") != std::string::npos);
    CHECK(s_modsView.mods.size() == 1);

    /* an Apple picker's own copy goes once installed */
    pick(copy, true);
    CHECK(!s_modsView.bad && !exists(copy));

    /* a cancelled install: nothing changes */
    nextPick = big;
    nextPickIsCopy = false;
    s_modsView.packPicker = true; s_modsView.wantPick = true;
    gevrLauncherModsTick();
    CHECK(s_modsView.busy);
    s_modsView.wantCancel = true;
    settle();
    CHECK(s_modsView.message == "Install cancelled. Nothing changed." && s_modsView.mods.size() == 1);
    CHECK(s_modsView.mods[0].version == "1.0.0");

    /* the game running (GoldenEye, no mod): a choice is the next start's, the running one stays */
    s_gameBooted = true;
    const int sets = romSets;
    gevrCampaignChoose(GEVR_CAMPAIGN_GF64, "tactical");
    CHECK(VrCampaign == GEVR_CAMPAIGN_GE && !VrCampaignMod[0] && romSets == sets);
    CHECK(VrCampaignNext == GEVR_CAMPAIGN_GF64 && VrCampaignModNextSet && !strcmp(VrCampaignModNext, "tactical"));
    CHECK(gevrCampaignChosen() == GEVR_CAMPAIGN_GF64 && !strcmp(gevrCampaignModChosen(), "tactical"));
    /* chosen back: nothing waits for the next start */
    gevrCampaignChoose(GEVR_CAMPAIGN_GE);
    CHECK(VrCampaignNext == -1 && !VrCampaignModNextSet && !gevrCampaignModChosen()[0]);

    /* removing the next start's mod: its cartridge's own campaign stays chosen */
    gevrCampaignChoose(GEVR_CAMPAIGN_GF64, "tactical");
    s_modsView.wantRemove = "tactical";
    gevrLauncherModsTick();
    CHECK(s_modsView.message == "Removed tactical." && !gevrCampaignModChosen()[0] && gevrCampaignChosen() == GEVR_CAMPAIGN_GF64);
    CHECK(s_modsView.mods.empty() && s_modCampaigns.empty());

    /* a chosen mod that isn't installed (the ini names one since removed) */
    s_gameBooted = false;
    strcpy(VrCampaignMod, "ghost");
    gevrLauncherModsTick();
    CHECK(!VrCampaignMod[0] && s_modsView.bad && s_modsView.message == "ghost is no longer installed, or can't start.");

    /* the mod the game plays: online with its manifest's co-op, and never removed under it */
    pick(good);
    gevrCampaignChoose(GEVR_CAMPAIGN_GF64, "tactical");
    gevrModBoot();   /* the game's start (gevr_romload.c) */
    s_gameBooted = true;
    CHECK(gevrModActive() && VrCampaign == GEVR_CAMPAIGN_GF64 && gevrLauncherCampaignOnline());
    s_modsView.wantRemove = "tactical";
    gevrLauncherModsTick();
    CHECK(s_modsView.bad && s_modsView.message == "Tactical is playing: choose another campaign and restart first.");
    CHECK(s_modsView.mods.size() == 1 && exists("save/texture-packs/mods/tactical/mod.json"));

    /* play modes: a VR mod and a flat one, listed in both, choosable only in their own */
    pick(vrOnly);
    CHECK(!s_modsView.bad);
    pick(flatOnly);
    CHECK(!s_modsView.bad && s_modCampaigns.size() == 3 && s_modsView.mods.size() == 3);
    const LauncherModCampaign *flat = gevrLauncherModCampaign("desk-job"), *vr = gevrLauncherModCampaign("hands-on");
    CHECK(flat && vr && vr->playModes == GEVR_MOD_PLAY_VR && flat->playModes == GEVR_MOD_PLAY_FLAT);
    VrPlayMode = 1;
    gevrLauncherModsTick();
    CHECK(vr->modeReason.empty() && flat->modeReason == "This mod is for flat screen" && flat->reason.empty());
    /* the installed list's rows say it too (sorted by title: Desk Job, Hands On, Tactical) */
    CHECK(s_modsView.mods[0].reason == "This mod is for flat screen" && s_modsView.mods[1].reason.empty());
    gevrCampaignChoose(GEVR_CAMPAIGN_GF64, "hands-on");
    CHECK(!strcmp(gevrCampaignModChosen(), "hands-on") && gevrLauncherModFooter().find("Hands On by") == 0);
    /* Play mode switched to the flat screen: still chosen, and the line says what to do */
    VrPlayMode = 0;
    gevrLauncherModsTick();
    CHECK(!strcmp(gevrCampaignModChosen(), "hands-on") && vr->modeReason == "This mod is for VR" && flat->modeReason.empty());
    CHECK(gevrLauncherModFooter() == "Hands On: This mod is for VR. Set Play mode to Stereo VR, or choose another campaign.");
    CHECK(s_modsView.mods[0].reason.empty() && s_modsView.mods[1].reason == "This mod is for VR");
    /* a missing cartridge is said before the play mode */
    s_campaignInstalled[GEVR_CAMPAIGN_GF64] = false;
    gevrLauncherModsTick();
    CHECK(vr->reason == "needs Goldfinger 64" && s_modsView.mods[1].reason == "needs Goldfinger 64");
    CHECK(gevrLauncherModFooter() == "Hands On needs Goldfinger 64: add its ROM with this menu.");
    s_campaignInstalled[GEVR_CAMPAIGN_GF64] = true;
    VrPlayMode = 1;

    /* the file select's line: the next start's mod campaign by its title, back to a cartridge by its
     * name, the mod playing named too (a pad user reads it there, not the Options page) */
    s_gameBooted = true;
    VrCampaign = GEVR_CAMPAIGN_GE;
    VrCampaignNext = -1;
    VrCampaignMod[0] = 0;
    VrCampaignModNextSet = 0;
    startsWith = "";
    CHECK(!strcmp(gevrTitleInfoLine(), ""));
    gevrCampaignChoose(GEVR_CAMPAIGN_GE, "tactical");
    CHECK(!strcmp(gevrTitleInfoLine(), "Next start: Tactical"));
    startsWith = "HD, 2 cheats";
    CHECK(!strcmp(gevrTitleInfoLine(), "Next start: Tactical, HD, 2 cheats"));
    strcpy(VrCampaignMod, "tactical");   /* restarted into it */
    VrCampaignModNextSet = 0;
    CHECK(!strcmp(gevrTitleInfoLine(), "Starts with: Tactical, HD, 2 cheats"));
    gevrCampaignChoose(GEVR_CAMPAIGN_GE);
    CHECK(!strcmp(gevrTitleInfoLine(), "Next start: GoldenEye, HD, 2 cheats"));
    startsWith = "";
    CHECK(!strcmp(gevrTitleInfoLine(), "Next start: GoldenEye"));
    gevrCampaignChoose(GEVR_CAMPAIGN_GF64);
    CHECK(!strcmp(gevrTitleInfoLine(), "Next start: Goldfinger 64"));
    VrCampaignMod[0] = 0;
    VrCampaignNext = -1;
    VrCampaignModNextSet = 0;
    s_gameBooted = false;

    puts("PASS: Options > Mods' mod packs: picks handed over, installs on their thread, cancel, failures, copies "
         "deleted, removal (not the running mod's), a mod campaign on its own cartridge, this start's or the next's, "
         "online when it offers co-op, play modes, the title's Next start line");
    return 0;
}
'''.replace("/* STATE */", state).replace("/* CHOICE */", choice).replace("/* MACHINERY */", machinery).replace("/* TITLE */", title_line)


def main():
    with tempfile.TemporaryDirectory(prefix="gevr-launcher-mods-") as temp:
        temp = Path(temp)
        cc, cxx = shutil.which("gcc") or "cc", shutil.which("g++") or "c++"
        # the sanitizers where the compiler has them (not Windows' MinGW gcc): run in WSL for them
        sanitize = [] if os.name == "nt" else ["-fsanitize=address,undefined", "-fno-omit-frame-pointer"]
        objects = []
        for src in ("port/src/gevr_modpack.c", "port/src/gevr_sha256.c", "port/src/gevr_patch.c", "port/vr/miniz/miniz.c"):
            obj = temp / (Path(src).stem + ".o")
            # as PC VR (GEVR_PCVR): Play mode decides the session's (gevrModSessionPlayMode)
            subprocess.run([cc, "-std=gnu11", "-O1", "-D_LANGUAGE_C=1", "-DGEVR=1", "-DGEVR_PCVR=1", *sanitize, "-I" + str(ROOT / "include"),
                            "-I" + str(ROOT / "port/include"), "-c", str(ROOT / src), "-o", str(obj)], check=True)
            objects.append(str(obj))
        cpp = temp / "launcher_mods.cpp"
        cpp.write_text(fixture)
        exe = temp / ("launcher_mods.exe" if os.name == "nt" else "launcher_mods")
        subprocess.run([cxx, "-std=c++17", "-O1", "-DGEVR_PCVR=1", *sanitize, "-I" + str(ROOT / "include"), "-I" + str(ROOT / "port/include"),
                        str(cpp), *objects, "-lpthread", "-o", str(exe)], check=True)

        run = temp / "run"
        (run / "save").mkdir(parents=True)
        good, bad, copy, big, vr_only, flat_only = (temp / n for n in ("good.zip", "bad.zip", "copy.zip", "big.zip",
                                                                       "vr.zip", "flat.zip"))
        make_zip(good)
        mod_json = __import__("json").dumps(MANIFEST, indent=2).encode()
        wrong = sha256_list({**FILES, "mod.json": mod_json}).replace(
            __import__("hashlib").sha256(FILES["scripts/main.lua"]).hexdigest().encode(), b"0" * 64)
        make_zip(bad, listing=wrong)
        make_zip(copy)
        make_zip(big, manifest={**MANIFEST, "version": "2.0.0"}, files={**FILES, "assets/big.bin": os.urandom(24 << 20)})
        make_zip(vr_only, manifest={**MANIFEST, "id": "hands-on", "title": "Hands On", "playModes": ["vr"]})
        make_zip(flat_only, manifest={**MANIFEST, "id": "desk-job", "title": "Desk Job", "playModes": ["flat"]})
        out = subprocess.run([str(exe), str(good), str(bad), str(copy), str(big), str(vr_only), str(flat_only)], cwd=run,
                             capture_output=True, text=True)
        print(out.stdout.strip() or out.stderr.strip())
        if out.returncode != 0:
            sys.exit(out.returncode or 1)


if __name__ == "__main__":
    main()
