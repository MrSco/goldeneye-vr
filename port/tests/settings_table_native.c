/* The settings table (port/src/gevr_settings.c) against stubbed globals:
 * every row's positions read back as set, Reset lands on the default, rows
 * that depend on another hide and block with it, online rows go to the host,
 * and a section's rows fit the in-game screen's two columns. */
#include "gevr_settings.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "settings_table_stubs.h"
#include "net/net_rules.h"
#include "gevr_screen_fit.h"
#include "settings_builtins.h"   /* settings_stub_dir.py: the game's own initial values, this flavour's */

static void check(int ok, const char *message) { if (!ok) { fprintf(stderr, "FAIL: %s\n", message); exit(1); } }

static int find(const char *label)
{
    for (int id = 0; id < gevrSettingCount(); id++) {
        GevrSettingInfo info;
        if (gevrSettingInfo(id, &info) && !strcmp(info.label, label)) return id;
    }
    fprintf(stderr, "FAIL: no row \"%s\"\n", label);
    exit(1);
}

static void text(int id, char *buf) { gevrSettingText(id, -1, buf, 64); }

/* Screen shape: 4:3, 16:9 and, in a flat game's window, Fit window, its own key
 * (ScreenFit) with ScreenShape kept at 16:9, so an older build reads 16:9. The
 * flat build (test_settings_table.py) runs only this. */
static void screenShape(void)
{
    const int shape = find("Screen shape");
    VrScreenShape = 1; VrScreenFit = 0;
#ifdef GEVR_FLAT
    char t[64];
    check(gevrSettingPositions(shape) == 3 && gevrSettingDefault(shape) < 0,
          "a flat game's screen shape: 4:3, 16:9, Fit window; reset to the built-in (16:9)");
    gevrSettingSet(shape, 2); text(shape, t);
    check(VrScreenFit == 1 && VrScreenShape == 1 && gevrSettingIndex(shape) == 2 && strstr(t, "Fit window"),
          "Fit window keeps ScreenShape at 16:9 for older builds");
    gevrSettingSet(shape, 0);
    check(VrScreenFit == 0 && VrScreenShape == 0, "4:3 turns Fit window off");
    gevrSettingSet(shape, 2); gevrSettingSet(shape, 1);
    check(VrScreenFit == 0 && VrScreenShape == 1, "16:9 turns Fit window off");
#else
    check(gevrSettingPositions(shape) == 2, "a headset's screen shape: 4:3 or 16:9, no Fit window");
    VrScreenFit = 1;
    check(gevrSettingIndex(shape) == 1, "a headset reads a saved Fit window as 16:9");
    gevrSettingSet(shape, 0);
    check(VrScreenFit == 0 && VrScreenShape == 0, "a headset's 4:3 clears a saved Fit window");
#endif
    /* the shape a window gets: 16:9 or narrower draws 16:9; wider up to 64:27 */
    check(gevrScreenFitAspect(4.0f / 3.0f) == 16.0f / 9.0f && gevrScreenFitAspect(16.0f / 9.0f) == 16.0f / 9.0f,
          "Fit window: a 4:3 or 16:9 window draws 16:9");
    check(gevrScreenFitAspect(20.0f / 9.0f) == 20.0f / 9.0f && gevrScreenFitAspect(2560.0f / 1080.0f) == 2560.0f / 1080.0f,
          "Fit window: a phone's 20:9 and a 21:9 monitor fill the window");
    check(gevrScreenFitAspect(32.0f / 9.0f) == GEVR_SCREEN_FIT_MAX && GEVR_SCREEN_FIT_MAX < 2.4f,
          "Fit window: a 32:9 window stops at the cap, under the fork's 2.4");
    check(gevrScreenFitAspect(0.0f / 0.0f) == 16.0f / 9.0f, "Fit window: no window draws 16:9");
    VrScreenShape = 0; VrScreenFit = 0;
}

/* Reset all settings gives a row its named default (Reset's), else its built-in value: on a
 * fresh start, with the game's own initial values (settings_builtins.h), each named default is
 * where the row already is, on this flavour; and Reset all settings leaves a fresh start as it
 * is (found in review: Screen shape's 16:9 on a headset, whose screen starts at 4:3). */
static void builtInDefaults(void)
{
    gevrTestApplyBuiltIns();
    gevrSettingsReadBuiltIn();   /* vrSettingsLoad's, before the ini (a headset's run read it before) */
    int wrong = 0;
    for (int id = 0; id < gevrSettingCount(); id++) {
        GevrSettingInfo info;
        const int def = gevrSettingDefault(id);
        if (def < 0 || !gevrSettingInfo(id, &info) || gevrSettingIndex(id) == def) continue;
        fprintf(stderr, "  \"%s\": a fresh start at %d, its default %d\n", info.label, gevrSettingIndex(id), def);
        wrong++;
    }
    check(!wrong, "every named default is the built-in value on this flavour");
    const int shape = find("Screen shape"), fresh = gevrSettingIndex(shape);
    gevrSettingSet(shape, fresh ? 0 : 1);
    gevrSettingResetAll();
    check(gevrSettingIndex(shape) == fresh, "Reset all settings: the screen shape a fresh start has (4:3 in a headset, 16:9 flat)");
}

int main(void)
{
    char t[64];
#ifdef GEVR_FLAT
    screenShape();
    builtInDefaults();
    (void)t;
    puts("PASS: settings table, a flat game's: Screen shape and Fit window");
    return 0;
#endif
    /* every row shown and open: flat screen, third person, the ally, the switches others need */
    VrRagdolls = VrDismemberment = VrThirdPerson = 1;
    VrPlayMode = 0;
    VrMotionThrowing = VrForcePull = VrBodySlots = VrAlly = 1;

    /* Every row: each position reads back as set, and Reset lands on the default. */
    for (int id = 0; id < gevrSettingCount(); id++) {
        GevrSettingInfo info;
        check(gevrSettingInfo(id, &info) && info.label && info.tooltip, "every row has a label and a tooltip");
        check(info.section >= 0 && info.section < GEVR_SEC_COUNT, "every row is in a section");
        if (gevrSettingBlocked(id)) continue;
        const int n = gevrSettingPositions(id);
        check(n >= 2, "every row has at least two positions");
        if (info.kind == GEVR_SET_TOGGLE) check(n == 2, "a toggle has two positions");
        check(info.launcherSection >= 0 && info.launcherSection < GEVR_LSEC_COUNT, "every row has a launcher place");
        const int was = gevrSettingIndex(id);
        for (int i = 0; i < n; i++) {
            gevrSettingSet(id, i);
            if (gevrSettingIndex(id) != i) {
                fprintf(stderr, "FAIL: %s position %d reads back %d\n", info.label, i, gevrSettingIndex(id));
                exit(1);
            }
            gevrSettingText(id, i, t, sizeof(t));
            check(t[0] != '\0', "every position has text");
        }
        const int def = gevrSettingDefault(id);
        if (def >= 0) {
            gevrSettingSet(id, def);
            check(gevrSettingIndex(id) == def, "Reset lands on the default");
        }
        gevrSettingSet(id, was);   /* as it was, so the rows after it stay open */
    }
    check(s_saves > 0, "setting a row saves goldeneye-vr.ini");

    /* Values as the launcher and the watch had them. */
    int id = find("Turn speed");
    check(gevrSettingDefault(id) == 5 && gevrSettingPositions(id) == 14, "turn speed: 45..240 by 15, default 120");
    gevrSettingSet(id, gevrSettingDefault(id));
    check(VrSmoothTurnSpeed == 120, "turn speed's Reset is 120");
    id = find("Throw aim help");
    gevrSettingSet(id, 6); text(id, t);
    check(!strcmp(t, "30%"), "throw aim help reads as a percentage, by 5%");
    check(gevrSettingDefault(id) == 7, "throw aim help's default is 35% (#384)");
    id = find("Vignette");
    gevrSettingSet(id, 0); text(id, t);
    check(!strcmp(t, "Off (default)"), "vignette's zero reads Off, its default");
    id = find("Turning");
    gevrSettingSet(id, 2); text(id, t);
    check(VrUseSnapTurn == 45 && !strcmp(t, "Snap 45"), "turning snaps by 45");
    VrScreenDistance = 3;
    id = find("Turn speed");
    VrUseSnapTurn = 45;
    check(gevrSettingBlocked(id) != NULL, "turn speed is smooth turning's");
    VrUseSnapTurn = 0;
    id = find("Screen size");
    gevrSettingSet(id, gevrSettingPositions(id) - 1);
    check(VrScreenFov == 180 && VrScreenDistance == 3, "screen size resizes the screen, keeping its distance (up to 180 for a curved one)");
    id = find("Refresh");
    check(gevrSettingPositions(id) == 4, "refresh: Auto and the headset's three rates");
    gevrSettingSet(id, 3); text(id, t);
    check(VrRefreshRate == 120 && s_applied && !strcmp(t, "120 Hz"), "refresh 120 applies the rate");
    /* a Quest 3's list since the app asks for OpenXR 1.0.63 (#447): 144 Hz, and what no frame
     * of the game fits, left out; a rate saved that the headset no longer lists reads Auto */
    s_fastRates = 1; s_hmdClass = GEVR_HMD_QUEST3;
    check(gevrSettingPositions(id) == 8, "refresh on a Quest 3: Auto and 72 to 144 Hz, seven rates");
    gevrSettingSet(id, 7); text(id, t);
    check(VrRefreshRate == 144 && !strcmp(t, "144 Hz"), "...the last of them 144 Hz");
    check(!gevrSettingWarning(id) && gevrWantedRefreshHz() == 144, "...asked for as it is with the N64 or HD art");
    check(gevrSettingBlocked(find("SpaceWarp")) && !strcmp(gevrSettingBlocked(find("SpaceWarp")), "Up to 120 Hz"),
          "SpaceWarp is not offered at 144 Hz");
    s_bean = 1; text(id, t);
    check(gevrWantedRefreshHz() == 120 && VrRefreshRate == 144 && !strcmp(t, "144 Hz (now 120)")
              && gevrSettingWarning(id) && strstr(gevrSettingWarning(id), "runs at 120 Hz"),
          "with Bean on a Quest 3 runs at 120 Hz, keeps the choice and says so");
    check(gevrSettingIndex(id) == 7, "...144 Hz still the row's value");
    VrSpaceWarp = 0; gevrSettingSet(id, 6); text(id, t);
    check(gevrWantedRefreshHz() == 120 && !strcmp(t, "120 Hz") && gevrSettingWarning(id)
              && strstr(gevrSettingWarning(id), "stutter"), "120 Hz with Bean and no SpaceWarp warns of the stutter");
    VrSpaceWarp = 1;
    check(!gevrSettingWarning(id), "...not with SpaceWarp");
    VrSpaceWarp = -1; gevrSettingSet(id, 7);
    s_hmdClass = GEVR_HMD_PC; text(id, t);
    check(gevrWantedRefreshHz() == 144 && !strcmp(t, "144 Hz") && !gevrSettingWarning(id), "PC VR runs Bean at the rate chosen");
    s_hmdClass = GEVR_HMD_QUEST3; s_bean = 0;
    gevrSettingSet(id, 8);
    check(VrRefreshRate != 180, "...never 180 Hz");
    s_hmdClass = GEVR_HMD_PC;
    check(gevrSettingPositions(id) == 11, "refresh on PC VR: every rate the headset lists");
    s_fastRates = 0; s_hmdClass = GEVR_HMD_OTHER;
    VrRefreshRate = 144; text(id, t);
    check(gevrSettingIndex(id) == 0, "a saved 144 Hz where the headset has none reads Auto");
    gevrSettingSet(id, 3);
    id = find("SpaceWarp");
    VrSpaceWarp = -1; text(id, t);
    check(!strcmp(t, "On (auto)"), "SpaceWarp's default reads On (auto) at 120 Hz");
    id = find("Anti-aliasing");
    check(gevrSettingBlocked(id) && !strcmp(gevrSettingBlocked(id), "Not on this headset"), "anti-aliasing blocks where unsupported");
    /* 4x back on Quest, warned as "(slower)" (24a8d14a dropped it for its cost) */
    VrEyeMsaa = 4; text(id, t);
    check(!strcmp(t, "4x (slower)") && gevrSettingWarning(id) != NULL, "anti-aliasing 4x reads (slower) and warns on a headset");
    VrEyeMsaa = 2; text(id, t);
    check(!strcmp(t, "2x") && !gevrSettingWarning(id), "anti-aliasing 2x has no warning");
    VrEyeMsaa = 1;
    /* Resolution: Auto (this headset's, else the scale in use), then the scales, made as VR
     * starts; above 1x warns */
    id = find("Resolution");
    VrRenderScale = 0.0f; s_liveRenderScale = 1.0f; text(id, t);
    check(gevrSettingIndex(id) == 0 && !strcmp(t, "Auto (1x)") && !gevrSettingWarning(id),
          "resolution's Auto reads the scale in use on an unknown headset, no warning at 1x");
    check(gevrSettingDefault(id) == 0, "resolution's default is Auto");
    gevrSettingSet(id, 4); text(id, t);
    check(VrRenderScale == 1.5f && !strcmp(t, "1.5x (next start)"), "resolution 1.5x waits for the next start");
    check(gevrSettingWarning(id) != NULL, "resolution above 1x warns of the cost");
    s_liveRenderScale = 1.5f; text(id, t);
    check(!strcmp(t, "1.5x"), "resolution in use drops (next start)");
    gevrSettingSet(id, 1);
    check(VrRenderScale == 0.8f && !gevrSettingWarning(id), "resolution below 1x has no warning");
    gevrSettingSet(id, 0);
    check(VrRenderScale == 0.0f, "resolution back to Auto");
    /* each headset offers what its GPU holds: Quest 3 up to 1.5x, others 1.25x, PC VR 2x */
    check(gevrSettingPositions(id) == 5, "resolution on a Quest 3: Auto, then up to 1.5x");
    s_scaleMax = 1.25f;
    check(gevrSettingPositions(id) == 4, "resolution on a lesser standalone headset stops at 1.25x");
    VrRenderScale = 2.0f; text(id, t);
    check(gevrSettingIndex(id) == 3 && !strncmp(t, "1.25x", 5), "a saved 2x reads as the headset's most");
    s_scaleMax = 2.0f;
    check(gevrSettingPositions(id) == 7, "resolution on PC VR reaches 2x");
    s_scaleMax = 1.5f;
    /* at more than 90 Hz without SpaceWarp it says what holds it */
    VrRenderScale = 1.25f; VrRefreshRate = 120; VrSpaceWarp = 0;
    check(gevrSettingWarning(id) && strstr(gevrSettingWarning(id), "90 Hz"), "resolution at 120 Hz without SpaceWarp says 90 Hz or SpaceWarp");
    VrSpaceWarp = 1;
    check(gevrSettingWarning(id) && !strstr(gevrSettingWarning(id), "90 Hz"), "resolution with SpaceWarp warns only of the cost");
    VrSpaceWarp = 0; VrRefreshRate = 90;
    check(gevrSettingWarning(id) && !strstr(gevrSettingWarning(id), "90 Hz"), "resolution at 90 Hz warns only of the cost");
    VrRefreshRate = 0; g_gevrDisplayHz = 120.0f;
    check(gevrSettingWarning(id) && strstr(gevrSettingWarning(id), "90 Hz"), "Auto reads the display's rate");
    VrRefreshRate = 120; VrSpaceWarp = -1; g_gevrDisplayHz = 0.0f;
    VrRenderScale = 0.0f; s_liveRenderScale = 1.0f;
    /* each headset's defaults (Auto), measured on Quest 3 (2026-11-23): 90 Hz, 1.25x at
     * 90 Hz or less, 4x anti-aliasing "(slower)" only above 90 Hz without SpaceWarp */
    s_hmdClass = GEVR_HMD_QUEST3;
    VrRefreshRate = 0; VrSpaceWarp = -1;
    text(find("Refresh"), t);
    check(!strcmp(t, "Auto (90 Hz)") && gevrAutoRefreshHz() == 90, "Quest 3's Auto refresh is 90 Hz");
    text(id, t);
    check(!strcmp(t, "Auto (1.25x)") && !gevrSettingWarning(id), "Quest 3's Auto resolution is 1.25x at 90 Hz, no warning");
    VrRenderScale = 1.5f; VrRefreshRate = 0; g_gevrDisplayHz = 120.0f;
    check(gevrSettingWarning(id) && !strstr(gevrSettingWarning(id), "90 Hz"), "Quest 3 at Auto refresh: 1.5x warns only of the cost");
    VrRenderScale = 0.0f; g_gevrDisplayHz = 0.0f;
    VrRefreshRate = 120; VrSpaceWarp = 0; text(id, t);
    check(!strcmp(t, "Auto (1x)") && !gevrSettingWarning(id), "Quest 3's Auto resolution is 1x at 120 Hz without SpaceWarp");
    VrSpaceWarp = 1; text(id, t);
    check(!strcmp(t, "Auto (1.25x)"), "Quest 3's Auto resolution is 1.25x at 120 Hz with SpaceWarp");
    {
        const int aa = find("Anti-aliasing");
        VrEyeMsaa = 4; VrRefreshRate = 0; VrSpaceWarp = 0; VrRenderScale = 1.0f; text(aa, t);
        check(!strcmp(t, "4x") && !gevrSettingWarning(aa), "Quest 3: 4x anti-aliasing at 90 Hz and 1x is no slower");
        VrRenderScale = 0.0f; text(aa, t);
        check(!strcmp(t, "4x (slower)") && gevrSettingWarning(aa) && strstr(gevrSettingWarning(aa), "Resolution"),
              "Quest 3: 4x anti-aliasing with Auto's 1.25x is near the limit");
        VrRenderScale = 1.0f; VrRefreshRate = 120; text(aa, t);
        check(!strcmp(t, "4x (slower)") && gevrSettingWarning(aa) && strstr(gevrSettingWarning(aa), "90 Hz"),
              "Quest 3: 4x anti-aliasing at 120 Hz says 90 Hz or SpaceWarp");
        VrEyeMsaa = 1; VrRenderScale = 0.0f;
    }
    /* Quest 2 and Pro: 72 Hz and the scale in use (not measured: scaled from Quest 3's) */
    s_hmdClass = GEVR_HMD_QUEST2; VrRefreshRate = 0;
    text(find("Refresh"), t);
    check(!strcmp(t, "Auto (72 Hz)"), "Quest 2's Auto refresh is 72 Hz");
    text(id, t);
    check(!strcmp(t, "Auto (1x)"), "Quest 2's Auto resolution is the scale in use");
    s_hmdClass = GEVR_HMD_OTHER; VrRefreshRate = 120; VrSpaceWarp = -1;
    /* Anisotropic filtering: Auto (this headset's), then Off to 16x, live */
    id = find("Anisotropic filtering");
    text(id, t);
    check(gevrSettingIndex(id) == 0 && !strcmp(t, "Auto (2x)") && !gevrSettingWarning(id),
          "anisotropic filtering is Auto by default, 2x on an unknown headset, no warning");
    check(gevrSettingDefault(id) == 0, "anisotropic filtering's default is Auto");
    gevrSettingSet(id, 5); text(id, t);
    check(VrTextureAniso == 16 && !strcmp(t, "16x (slower)"), "anisotropic filtering reaches 16x");
    check(gevrSettingWarning(id) != NULL, "anisotropic filtering above Auto warns on an unknown headset");
    s_hmdClass = GEVR_HMD_QUEST3; text(id, t);
    check(!strcmp(t, "16x") && !gevrSettingWarning(id), "Quest 3: 16x is its Auto, no warning");
    gevrSettingSet(id, 0); text(id, t);
    check(VrTextureAniso == 0 && !strcmp(t, "Auto (16x)") && gevrAutoAniso() == 16, "Quest 3's Auto anisotropic filtering is 16x");
    s_hmdClass = GEVR_HMD_QUEST2; text(id, t);
    check(!strcmp(t, "Auto (4x)"), "Quest 2's Auto anisotropic filtering is 4x");
    s_hmdClass = GEVR_HMD_OTHER;
    gevrSettingSet(id, 1);
    check(VrTextureAniso == 1 && !gevrSettingWarning(id), "anisotropic filtering off");
    VrTextureAniso = 0;
    /* Texture filtering: the N64 pictures, live, saved to the game config */
    id = find("Texture filtering");
    text(id, t);
    check(gevrSettingIndex(id) == 1 && !strcmp(t, "Smooth (default)") && !gevrSettingWarning(id),
          "texture filtering is Smooth by default, no warning");
    gevrSettingSet(id, 0); text(id, t);
    check(s_texFilter == 0 && !strcmp(t, "Pixelated") && !gevrSettingWarning(id) && s_configSaves > 0,
          "pixelated is the game's FILTER_NONE, saved to the game config");
    gevrSettingSet(id, 2); text(id, t);
    check(s_texFilter == 2 && !strcmp(t, "N64 accurate (slower)") && gevrSettingWarning(id) != NULL,
          "N64 accurate is the three-point filter and warns on a headset");
    gevrSettingSet(id, 1);
    check(s_texFilter == 1 && gevrSettingDefault(id) == 1, "texture filtering back to Smooth, its default");
    /* Volumetric smoke & explosions (#249): live, off (Classic) by default */
    id = find("Explosions");
    check(gevrSettingIndex(id) == 0 && VrVolumetricExplosions == 0, "explosions default to Classic");
    text(id, t);
    check(!strcmp(t, "Classic"), "explosions default label is Classic");
    gevrSettingSet(id, 1); text(id, t);
    check(VrVolumetricExplosions == 1 && !strcmp(t, "Volumetric"), "explosions switch live to Volumetric");
    gevrSettingSet(id, 0);
    check(VrVolumetricExplosions == 0, "explosions switch back to Classic");
    /* Dynamic lights (#386): live, Off by default, three choices */
    id = find("Dynamic lights");
    check(gevrSettingIndex(id) == 0 && VrDynamicLights == 0, "dynamic lights default to Off");
    gevrSettingSet(id, 1); text(id, t);
    check(VrDynamicLights == 1 && !strcmp(t, "Explosions"), "dynamic lights: explosions only");
    gevrSettingSet(id, 2); text(id, t);
    check(VrDynamicLights == 2 && !strcmp(t, "On"), "dynamic lights: every source");
    gevrSettingSet(id, 0);
    check(VrDynamicLights == 0, "dynamic lights back Off");
    /* Fog: live, the levels' own (Original) by default, Off in every mode */
    id = find("Fog");
    text(id, t);
    check(gevrSettingIndex(id) == 1 && VrFog == 1 && !strcmp(t, "Original"), "fog defaults to Original");
    gevrSettingSet(id, 0); text(id, t);
    check(VrFog == 0 && !strcmp(t, "Off"), "fog switches live to Off");
    gevrSettingSet(id, 1);
    check(VrFog == 1, "fog back to Original");
    /* Remote VR players' arms (#423): Character IK by default, Floating optional */
    id = find("VR player arms");
    text(id, t);
    check(gevrSettingIndex(id) == 0 && VrRemoteArms == 0 && !strcmp(t, "Character IK"),
          "VR player arms default to Character IK");
    gevrSettingSet(id, 1); text(id, t);
    check(VrRemoteArms == 1 && !strcmp(t, "Floating"), "VR player arms switch live to Floating");
    gevrSettingSet(id, 0);
    check(VrRemoteArms == 0, "VR player arms back to Character IK");
    id = find("Movement speed");
    gevrSettingSet(id, 2); text(id, t);
    check(!strcmp(t, "100% (default)") && VrMovementSpeed == 0, "movement speed 100% is the normal mode");
    id = find("Frame rate");
    check(gevrSettingDefault(id) == 0 && gevrSettingPositions(id) == 10,
          "frame rate: Auto, standard caps (30..240), and Uncapped");
    gevrSettingSet(id, 0); text(id, t);
    check(VrFrameRate == 0 && !strcmp(t, "Auto (default)"), "frame rate 0 is Auto");
    gevrSettingSet(id, 2); text(id, t);
    check(VrFrameRate == 60 && !strcmp(t, "60 fps"), "frame rate cap 60");
    gevrSettingSet(id, 5); text(id, t);
    check(VrFrameRate == 144 && !strcmp(t, "144 fps"), "frame rate cap 144");
    gevrSettingSet(id, gevrSettingPositions(id) - 1); text(id, t);
    check(VrFrameRate == -1 && !strcmp(t, "Uncapped"), "frame rate last choice is Uncapped");
    gevrSettingSet(id, 0);

    /* The launcher's places: Play holds the play mode, third person, stats, the speedrun timer, the ghost race and the volumes;
     * the watch face is on Hands; the ally has its own sub-tab; gun size is a cheat. */
    {
        VrPlayMode = 0;
        VrMixedReality = 0;
        static const char *const play[] = { "Play mode", "Third person", "  Distance", "  Height", "  Shoulder", "Diorama", "Show stats",
                                            "Speedrun timer", "Ghost race", "Master volume", "Music", "Sound effects", "Menu sounds" };
        const int flat = gevrSettingShown(find("Diorama"));   /* a flat game's row */
        int ids[48], n = gevrSettingSectionRows(GEVR_LSEC_PLAY, GEVR_SET_LAUNCHER, ids, 48);
        check(n == 12 + flat, "Play: the play mode, third person and its camera, a flat screen's Diorama, stats, the speedrun timer and ghost race, the volumes, the menus' sounds");
        for (int i = 0; i < n; i++) {
            GevrSettingInfo info;
            gevrSettingInfo(ids[i], &info);
            check(!strcmp(info.label, play[i + (!flat && i >= 5)]), "Play's rows in order");
        }
        /* Unified Play mode: Flat screen, Stereo VR, Diorama (the Window was scrapped 2026-12-01) */
        int pm = find("Play mode");
        check(gevrSettingPositions(pm) == 3, "Play mode has 3 views: Flat screen, Stereo VR, Diorama");
        gevrSettingSet(pm, 2);
        check(VrPlayMode == 1 && VrMixedReality == 2, "Play mode 2 selects Diorama");
        /* mid-mission too: the figures' room is in every solo headset stage (gevr_house_level.c),
         * so the switch plucks at once and says nothing of a restart */
        check(s_lastToast && !strcmp(s_lastToast, "View: Diorama"), "...and says just that");
        check(gevrSettingBlocked(find("Third person")) != NULL, "Diorama is third person by itself (the row is flat-screen only)");
        VrMixedReality = 1;
        check(gevrSettingIndex(pm) == 1, "A saved Window shows as Stereo VR");
        gevrSettingSet(pm, 2);
        check(gevrSettingShown(find("Diorama scale")) == 1, "Diorama sub-rows show in Diorama mode");
        {
            GevrSettingInfo dinfo;
            gevrSettingInfo(find("Diorama scale"), &dinfo);
            check(dinfo.launcherSection == GEVR_LSEC_MR && dinfo.section == GEVR_SEC_DISPLAY,
                  "Diorama tuning rows live in Comfort & display > Mixed reality in launcher, keeping General uncrowded");
            /* Verify Diorama scale reaches 1:180 for large multiplayer arenas */
            int ds = find("Diorama scale");
            gevrSettingSet(ds, gevrSettingPositions(ds) - 1);
            check(VrMrDioramaScale == 180.0f, "Diorama scale reaches 1:180 max");
            gevrSettingSet(ds, gevrSettingDefault(ds));
        }
        /* Online co-op keeps the Diorama (owner, 2026-12-21); the spectator's own controls
         * stay a spectator's */
        s_net = 1; s_permSpec = 0; s_coop = 1;
        check(gevrSettingPositions(pm) == 3 && gevrSettingIndex(pm) == 2, "Online co-op keeps the Diorama");
        check(gevrSettingShown(find("Diorama scale")) == 1 && gevrSettingShown(find("Clean HUD")) == 0,
              "Online co-op sees Diorama scale, not the spectator's Clean HUD");
        /* and Horde, the other co-op mode */
        s_coop = 0; s_horde = 1;
        check(gevrSettingPositions(pm) == 3 && gevrSettingIndex(pm) == 2, "Online Horde keeps the Diorama");
        /* but where players fight each other, no: its X-ray of the walls is an edge there */
        s_horde = 0;
        check(gevrSettingPositions(pm) == 2 && gevrSettingIndex(pm) == 1, "Online PvP locked to Flat/Stereo VR");
        check(gevrSettingShown(find("Diorama scale")) == 0 && gevrSettingShown(find("Clean HUD")) == 0,
              "Online PvP hides Diorama & spectator controls");
        gevrSettingSet(pm, 2);
        check(VrMixedReality == 0, "Online PvP cannot force Diorama via Play mode");
        /* nor a split screen, co-op or not: one table cannot stand for several views */
        s_coop = 1; gevrSettingSet(pm, 2);
        s_views = 2;
        check(gevrSettingPositions(pm) == 2 && gevrSettingIndex(pm) == 1, "Split screen locked to Flat/Stereo VR");
        check(gevrSettingShown(find("Diorama scale")) == 0, "Split screen hides the Diorama's rows");
        gevrSettingSet(pm, 0);
        gevrSettingSet(pm, 2);
        check(VrMixedReality == 0, "Split screen cannot force Diorama via Play mode");
        s_views = 1; s_coop = 0;
        s_permSpec = 1;
        check(gevrSettingPositions(pm) == 3, "Permanent spectator unlocks the Diorama");
        gevrSettingSet(pm, 2);
        check(VrPlayMode == 1 && VrMixedReality == 2, "Permanent spectator can enter Diorama");
        check(gevrSettingShown(find("Diorama scale")) == 1 && gevrSettingShown(find("Clean HUD")) == 1,
              "Permanent spectator sees Diorama scale and Clean HUD");
        s_net = 0; s_permSpec = 0;
        gevrSettingSet(pm, 0);
        check(VrPlayMode == 0 && VrMixedReality == 0, "Play mode 0 returns to Flat screen");
        GevrSettingInfo info;
        gevrSettingInfo(find("Watch face"), &info);
        check(info.launcherSection == GEVR_LSEC_HANDS && info.section == GEVR_SEC_DISPLAY, "watch face: Hands, in game Display");
        gevrSettingInfo(find("Gun size"), &info);
        check(!(info.where & GEVR_SET_LAUNCHER) && (info.where & GEVR_SET_INGAME),
              "gun size: in game only, the launcher's Cheats tab is gone (the Cheat Options page has it)");
        check(gevrSettingSectionRows(GEVR_LSEC_ALLY, GEVR_SET_LAUNCHER, ids, 48) == 6, "the ally's six rows");
        /* (an LSEC past the in-game sections: Cheats was, until Graphics made nine) */
        check(GEVR_LSEC_MP_FUN >= GEVR_SEC_COUNT && gevrSettingSectionRows(GEVR_LSEC_MP_FUN, GEVR_SET_INGAME, ids, 48) == 0,
              "an LSEC asked of the in-game screen is its own section number");
        n = gevrSettingSectionRows(GEVR_SEC_AUDIO, GEVR_SET_INGAME, ids, 48);
        check(n == 4 && ids[0] == find("Master volume") && ids[1] == find("Music") && ids[2] == find("Sound effects") && ids[3] == find("Menu sounds"),
              "in game, Audio: the Play tab's volumes and Menu sounds (solo too)");
        check(gevrSettingIndex(ids[3]) == 1, "the menus sound unless turned off");
        gevrSettingSet(ids[3], 0); text(ids[3], t);
        check(VrMenuSounds == 0 && !strcmp(t, "Off"), "Menu sounds off");
        gevrSettingSet(ids[3], 1);
        n = gevrSettingSectionRows(GEVR_SEC_RULES, GEVR_SET_INGAME, ids, 48);
        for (int i = 0; i < n; i++) {
            gevrSettingInfo(ids[i], &info);
            check(info.launcherSection != GEVR_LSEC_ALLY, "the ally is the launcher's only");
        }
        check(gevrSettingSectionRows(GEVR_LSEC_MODS, GEVR_SET_LAUNCHER, ids, 48) == 0, "the launcher's Mods draws its own rows, with their packs");
        /* Context visibility table: each context shows only what applies */
        gevrSettingsSetContextOverride(GEVR_CTX_PC_FLAT);
        check(gevrSettingShown(find("Frame rate")) && gevrSettingShown(find("Fullscreen")) &&
              !gevrSettingShown(find("Turning")) && !gevrSettingShown(find("Gyro aim")),
              "PC flat shows frame rate and fullscreen, hides VR turning and phone gyro");
        gevrSettingsSetContextOverride(GEVR_CTX_MOBILE);
        check(gevrSettingShown(find("Frame rate")) && gevrSettingShown(find("Gyro aim")) &&
              !gevrSettingShown(find("Fullscreen")) && !gevrSettingShown(find("SpaceWarp")),
              "Mobile shows frame rate and gyro, hides PC fullscreen and VR SpaceWarp");
        gevrSettingsSetContextOverride(GEVR_CTX_APPLE_TV);
        check(gevrSettingShown(find("Pad vibration")) && !gevrSettingShown(find("Gyro aim")) && !gevrSettingShown(find("Fullscreen")),
              "Apple TV shows pad rows, hides touch/gyro and PC fullscreen");
        gevrSettingsSetContextOverride(GEVR_CTX_QUEST);
        check(gevrSettingShown(find("Turning")) && gevrSettingShown(find("SpaceWarp")) &&
              !gevrSettingShown(find("Frame rate")) && !gevrSettingShown(find("Fullscreen")),
              "Quest VR shows VR turning and SpaceWarp, hides flat frame rate and PC fullscreen");
        gevrSettingsSetContextOverride(0);
    }
    VrPlayMode = 1;
    check(gevrSettingBlocked(find("Third person")) != NULL && !gevrSettingShown(find("  Distance")),
          "third person is the flat screen's");
    VrPlayMode = 0;
    /* the Diorama on a flat screen (docs/mixed-reality.md): a flat game's row, its own camera */
    gevrSettingsSetContextOverride(GEVR_CTX_PC_FLAT);
    VrThirdPerson = 1;
    check(gevrSettingShown(find("Diorama")) && !gevrSettingShown(find("  Zoom")) && gevrSettingShown(find("  Distance")),
          "a flat game offers the Diorama");
    VrFlatDiorama = 1;
    check(gevrSettingShown(find("  Zoom")) && gevrSettingShown(find("  Tilt")) && !gevrSettingShown(find("  Distance"))
          && gevrSettingBlocked(find("Third person")) != NULL, "...on, it has its camera and third person waits");
    gevrSettingsSetContextOverride(GEVR_CTX_QUEST);
    check(!gevrSettingShown(find("Diorama")) && !gevrSettingShown(find("  Zoom")) && gevrSettingBlocked(find("Third person")) == NULL,
          "a headset has its own, in Play mode");
    VrFlatDiorama = 0;
    gevrSettingsSetContextOverride(0);

    /* The ally: GoldenEye, co-op or Horde, the host's; its parts need it on. */
    VrAlly = 0;
    check(gevrSettingBlocked(find("Weapon")) != NULL, "the ally's weapon needs the ally on");
    VrAlly = 1; VrAllyInvincible = 1;
    check(gevrSettingBlocked(find("Health")) != NULL && !gevrSettingBlocked(find("Damage")), "an invincible ally has no health to set");
    VrAllyInvincible = 0;
    VrCampaign = 1;
    check(gevrSettingBlocked(find("AI ally")) != NULL, "the ally is GoldenEye's");
    VrCampaign = 0;
    s_net = 1; s_host = 1; s_coop = 0; s_horde = 0;
    check(gevrSettingBlocked(find("AI ally")) != NULL, "no ally in a deathmatch");
    s_horde = 1;
    check(!gevrSettingBlocked(find("AI ally")), "the Horde host picks the ally");
    s_host = 0;
    check(gevrSettingBlocked(find("AI ally")) != NULL, "a joiner can't");
    s_net = s_host = s_horde = 0;

    /* Hidden and blocked with the row they depend on. */
    int ids[48], before = gevrSettingSectionRows(GEVR_SEC_DISPLAY, GEVR_SET_INGAME, ids, 48);
    VrThirdPerson = 0;
    check(gevrSettingSectionRows(GEVR_SEC_DISPLAY, GEVR_SET_INGAME, ids, 48) == before - 3,
          "third person's three sliders hide while it is off");
    VrDismemberment = 0;
    check(!gevrSettingShown(find("  Chance")), "dismemberment's thresholds hide while it is off");
    VrRagdolls = 0;
    check(gevrSettingBlocked(find("Dismemberment")) != NULL, "dismemberment needs ragdolls");
    /* hand reload has magazines to take with every model set of GoldenEye's own art; a ROM hack's
     * own guns under GoldenEye's names have none (gevr_n64mag.h) */
    VrGexGuns = 0;
    check(gevrSettingBlocked(find("Hand reload")) == NULL, "hand reload works on GoldenEye's own guns");
    s_campaign = 1;   /* GEVR_CAMPAIGN_GF64 */
    check(gevrSettingBlocked(find("Hand reload")) != NULL, "hand reload is not for a hack's own guns");
    /* ... and GoldenEye X's guns are not for a hack either: its row cannot be switched on there */
    check(gevrSettingBlocked(find("GoldenEye X")) != NULL, "GoldenEye X's guns are blocked in a hack campaign");
    s_campaign = 0;
    check(gevrSettingBlocked(find("GoldenEye X")) == NULL, "GoldenEye X's guns are offered on GoldenEye's own ROM");
    /* hand reload holds grip use on: blocked, and shown on whatever the ini says */
    VrGexGuns = 1;
    VrManualReloading = 1;
    VrGestureGripUse = 0;
    check(gevrSettingBlocked(find("Grip use")) != NULL && gevrSettingIndex(find("Grip use")) == 1,
          "grip use shows on while hand reload needs it");
    VrManualReloading = 0;
    check(gevrSettingBlocked(find("Grip use")) == NULL && gevrSettingIndex(find("Grip use")) == 0,
          "grip use is its own again without hand reload");
    VrGexGuns = 0;
    /* ... with GoldenEye's own guns too (owner, 2026-11-23): hand reload works with every set */
    VrManualReloading = 1;
    check(gevrSettingBlocked(find("Grip use")) != NULL && gevrSettingIndex(find("Grip use")) == 1,
          "grip use shows on with hand reload on GoldenEye's own guns");
    s_campaign = 1;   /* a hack's own guns: no hand reload, so grip use is the player's */
    check(gevrSettingBlocked(find("Grip use")) == NULL && gevrSettingIndex(find("Grip use")) == 0,
          "grip use is the player's where hand reload cannot be on");
    s_campaign = 0;
    VrManualReloading = 0;
    VrBodySlots = 0;
    check(gevrSettingBlocked(find("Show slots")) != NULL && gevrSettingBlocked(find("Slot size")) != NULL,
          "the slots' size and display need body slots");
    /* force pull is one setting (owner, 2026-11-23): no disarm, visuals or auto pickup rows */
    for (int id = 0; id < gevrSettingCount(); id++) {
        GevrSettingInfo info;
        check(!gevrSettingInfo(id, &info) || (strcmp(info.label, "Pull disarm") && strcmp(info.label, "Pull visuals")
              && strcmp(info.label, "Auto pickup")), "force pull is one setting");
    }
    VrMotionThrowing = 0;
    check(gevrSettingBlocked(find("Throw power")) != NULL, "throw power needs motion throw");

    /* Online: movement speed and fast reinforcements are the host's. */
    s_net = 1; s_host = 0; s_coop = 1; s_netSpeed = 4;
    id = find("Movement speed"); text(id, t);
    check(!strcmp(t, "Host: 150%"), "a joiner sees the host's movement speed");
    check(gevrSettingBlocked(id) && !strcmp(gevrSettingBlocked(id), "Host's choice"), "a joiner can't change it");
    gevrSettingSet(id, 0);
    check(s_netSpeed == 4 && VrMovementSpeed == 0, "a joiner's set changes nothing");
    s_host = 1;
    gevrSettingSet(id, 6);
    check(s_netSpeed == 6 && VrMovementSpeed == 0, "the host's set changes the match's rule, not the solo preference");
    id = find("Fast reinforcements");
    gevrSettingSet(id, 1); text(id, t);
    check(s_netFast == 1 && VrFastReinforcements == 0 && !strcmp(t, "Host: on"), "the co-op host sets fast reinforcements for the match");
    s_coop = 0;
    check(gevrSettingBlocked(id) && !strcmp(gevrSettingBlocked(id), "Co-op only"), "fast reinforcements is co-op only online");
    s_net = 0;

    /* Every section has rows, none more than two columns of seven. */
    VrThirdPerson = VrRagdolls = VrDismemberment = 1;
    for (int s = 0; s < gevrSettingSectionCount(); s++) {
        const int n = gevrSettingSectionRows(s, GEVR_SET_INGAME, ids, 48);
        check(n > 0 && n <= 14, "a section fills one or two columns of at most seven rows");
        check(gevrSettingSectionName(s) != NULL, "every section has a name");
    }
    /* Multiplayer's Fun: the host's preference offline; online the match's, the host's only */
    {
        int ids[48];
        check(gevrSettingSectionRows(GEVR_LSEC_MP_FUN, GEVR_SET_LAUNCHER, ids, 48) == 7, "Fun: five switches, hit immunity, gun size");
        check(gevrSettingSectionRows(GEVR_LSEC_MP_AUDIO, GEVR_SET_LAUNCHER, ids, 48) == 8, "Audio: the mic, Talk, Mute everyone, three volumes, Menu sounds, the voice mode (music, effects and Menu sounds on Play too)");
        int dk = -1, immunity = -1, gun = -1, music = -1, sfx = -1;
        for (int id = 0; id < gevrSettingCount(); id++) {
            GevrSettingInfo info;
            gevrSettingInfo(id, &info);
            if (info.launcherSection == GEVR_LSEC_MP_FUN && !strcmp(info.label, "DK mode")) dk = id;
            if (info.launcherSection == GEVR_LSEC_MP_FUN && !strcmp(info.label, "Hit immunity")) immunity = id;
            if (info.launcherSection == GEVR_LSEC_MP_FUN && !strcmp(info.label, "Gun size")) gun = id;
            if (!strcmp(info.label, "Music")) music = id;
            if (!strcmp(info.label, "Sound effects")) sfx = id;
        }
        s_net = 0; VrMpFunFlags = 0;
        gevrSettingSet(dk, 1);
        check(VrMpFunFlags == NET_FUN_DK, "offline, DK mode is the host's saved preference");
        gevrSettingSet(immunity, 0);
        check(netHitImmunity(VrMpFunFlags) == 0 && (VrMpFunFlags & NET_FUN_DK), "hit immunity keeps the other switches");
        s_net = 1; s_host = 0; s_cfg[CFG_FUN_FLAGS] = NET_FUN_PAINTBALL;
        check(gevrSettingIndex(dk) == 0 && gevrSettingBlocked(dk) != NULL, "a joiner sees the match's switches, and can't change them");
        gevrSettingSet(dk, 1);
        check(s_cfg[CFG_FUN_FLAGS] == NET_FUN_PAINTBALL, "a joiner's set changes nothing");
        s_host = 1;
        gevrSettingSet(dk, 1);
        check(s_cfg[CFG_FUN_FLAGS] == (NET_FUN_PAINTBALL | NET_FUN_DK), "the host's set goes to the match, live");
        gevrSettingSet(gun, 2);
        check(s_cfg[CFG_GUN_SIZE] == 2 && VrMpGunSize == 2, "the host's gun size goes to the match");
        s_net = s_host = 0;
        gevrSettingSet(music, 10);
        check(s_music == (unsigned short)((50 * 32767 + 50) / 100) && VrMusicVolume == 0.5f && gevrSettingIndex(music) == 10,
              "music at 50% sets the game's music volume");
        gevrSettingSet(sfx, 10);
        check(VrSfxVolume > 0.49f && VrSfxVolume < 0.51f && s_sfxApplied == (50 * 32767 + 50) / 100, "sound effects apply at once");
    }
    {
        /* #269 #10: Reset all settings puts every row back, in one save: a
         * slider to its Reset, a toggle or choice to its value before the ini */
        int before[256], moved = 0;
        const int rows = gevrSettingCount();
        check(rows <= 256, "rows fit the test's table");
        gevrSettingsReadBuiltIn();
        for (int id = 0; id < rows; id++) before[id] = gevrSettingIndex(id);
        for (int id = 0; id < rows; id++) {
            if (gevrSettingBlocked(id) || gevrSettingPositions(id) < 2) continue;
            const int def = gevrSettingDefault(id) >= 0 ? gevrSettingDefault(id) : before[id];
            gevrSettingSet(id, def == 0 ? 1 : 0);
            moved += gevrSettingIndex(id) != def;
        }
        check(moved > 30, "rows moved off their defaults, toggles too");
        const int saves = s_saves;
        check(gevrSettingResetAll() > 0, "the moved rows reset (rows sharing a value count once)");
        check(s_saves == saves + 1, "Reset all settings saves once");
        for (int id = 0; id < rows; id++) {
            if (gevrSettingBlocked(id)) continue;
            const int def = gevrSettingDefault(id) >= 0 ? gevrSettingDefault(id) : before[id];
            check(gevrSettingIndex(id) == def, "every row at its default");
        }
        check(gevrSettingResetAll() == 0, "a second reset changes nothing");
    }
    for (int s = 0; s < GEVR_LSEC_COUNT; s++)
        check(gevrSettingSectionRows(s, GEVR_SET_LAUNCHER, ids, 48) <= 16, "a launcher place fills at most two columns of eight");
    screenShape();
    builtInDefaults();
    puts("PASS: settings table: every row round-trips, Reset, hidden and blocked rows, the host's online rules, "
         "the launcher's places and the ally, each section fits two columns, Reset all settings");
    return 0;
}
