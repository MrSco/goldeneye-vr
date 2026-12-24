/*
 * Which settings travel between a player's devices, for every sync: iCloud
 * (port/ios/ios_icloud.mm) and the cross-platform sync (port/pc/gevr_sync_core.cpp,
 * docs/cloud-sync.md). C++, header only (the iCloud test includes ios_icloud.mm
 * whole).
 *
 *  - shared: the player's (controls, look speed, gameplay, cheats, gun fits...)
 *  - kind: one kind of device's (its display, frame rate, touch screen, room
 *    scale): synced between devices of the same kind only
 *  - device: this device's alone, never synced: what belongs to the room it
 *    is in (which pad is which player, the split-screen guest seats) and to its
 *    hardware (audio output, window), and the sync switches themselves
 */
#ifndef GEVR_SYNC_KEYS_H
#define GEVR_SYNC_KEYS_H

#include <cstdlib>
#include <cstring>
#include <string>

namespace gevrsync {

enum KeyScope { KEY_SHARED, KEY_KIND, KEY_DEVICE };

inline bool keyHasPrefix(const std::string &k, const char *p)
{
    return k.compare(0, strlen(p), p) == 0;
}

inline bool keyHasSuffix(const std::string &k, const char *s)
{
    const size_t n = strlen(s);
    return k.size() >= n && k.compare(k.size() - n, n, s) == 0;
}

/* goldeneye-vr.ini */
inline KeyScope iniKeyScope(const std::string &k)
{
    static const char *const device[] = {
        "ICloudSync", "ICloudPacks",   // each device chooses
        "FriendsRestoreNoted",         // each device is its own friends player, with its own restore code
        "AchScanned",                  // achievements: this device's saves were credited (its saves are its own)
    };
    for (const char *d : device) {
        if (k == d) return KEY_DEVICE;
    }
    // the split-screen guest seats (Guest2Name, Guest3Chr, Guest4Loadout1...):
    // the people on that couch; two Apple TVs in two rooms keep their own
    if (keyHasPrefix(k, "Guest")) return KEY_DEVICE;
    if (keyHasPrefix(k, "CloudSync")) return KEY_DEVICE;   // the cross-platform sync's rows
    static const char *const kind[] = {
        "FrameRate", "DisplayHz", "SpaceWarp", "EyeMsaa", "CpuLevel", "ShowStats",
        "ScreenDistance", "ScreenFov", "ScreenCurved", "ScreenCurve", "ScreenPassthrough", "ScreenShape", "ScreenFit", "ScreenHeight",
        "MixedReality",
        "MrDioramaScale", "MrDioramaRadius", "MrDioramaRoofCut", "MrDioramaRoofHeight", "MrDioramaAimLine",
        "FlatDiorama", "FlatDioramaZoom", "FlatDioramaTilt",   // a phone's picture is not a monitor's
        "TouchControls", "TouchLayout", "TouchHaptics", "PlayMode", "SeatedMode", "PlayerHeight",
        "MatchCharacterHeight", "WorldScale", "HudDistance", "StereoCrosshair", "PadDefaults",
        "LookUprightFolders", "MicMuted", "VoiceTalk", "MuteOthers", "LiveSplit", "LiveSplitHost",
        "MasterVolume",   // a phone's speaker and a living room's TV want their own
        // what the device's chip and screen can carry: a PC's eye resolution on a Quest
        // would cost it its frame rate
        "EyeResolution", "TextureAniso", "VolumetricExplosions", "DynamicLights",
        "GyroAim", "GyroSpeed",   // a phone's or tablet's gyroscope
    };
    for (const char *d : kind) {
        if (k == d) return KEY_KIND;
    }
    return KEY_SHARED;
}

/*
 * Keys merged by value instead of by time (port/src/gevr_achievements.c): an
 * achievement's unlock stamp ("Ach.m.dam=1734100000") keeps the earliest, its
 * progress ("AchP.kills=57", "AchP.map.3=1") the largest, so a device that is
 * behind never takes an unlock's date or progress back. 1: a wins, -1: b
 * wins, 0: no such rule for this key, or neither wins (the newest does).
 */
inline int iniMergeRule(const std::string &k, const std::string &a, const std::string &b)
{
    const bool stamp = keyHasPrefix(k, "Ach."), progress = keyHasPrefix(k, "AchP.");
    if (!stamp && !progress) return 0;
    char *ea = nullptr, *eb = nullptr;
    const long long va = strtoll(a.c_str(), &ea, 10), vb = strtoll(b.c_str(), &eb, 10);
    const bool oka = !a.empty() && *ea == '\0', okb = !b.empty() && *eb == '\0';
    if (!oka || !okb) return oka ? 1 : okb ? -1 : 0;   // a number beats a broken value
    if (stamp) {
        if (va <= 0 || vb <= 0) return va > 0 ? 1 : vb > 0 ? -1 : 0;
        return va < vb ? 1 : va > vb ? -1 : 0;
    }
    return va > vb ? 1 : va < vb ? -1 : 0;
}

/* goldeneye.ini ("Section.key") */
inline KeyScope cfgKeyScope(const std::string &k)
{
    // which pad is which player: the pads in this room
    if (keyHasPrefix(k, "Input.Player") && keyHasSuffix(k, ".ControllerIndex")) return KEY_DEVICE;
    // its audio output and its window
    if (keyHasPrefix(k, "Audio.") || keyHasPrefix(k, "Video.Default") || k == "Video.CenterWindow" ||
        k == "Video.ExclusiveFullscreen") {
        return KEY_DEVICE;
    }
    // the kind's display and input backends
    static const char *const kind[] = {
        "Video.", "Input.Use", "Input.FakeGamepads", "Input.FirstGamepadNum",
        "Input.Mouse", "Game.MemorySize", "Game.ExtraSleep",
        "Game.TickRateDivisor", "Game.MaxExplosions",   // the device's speed
    };
    for (const char *p : kind) {
        if (keyHasPrefix(k, p)) return KEY_KIND;
    }
    return KEY_SHARED;
}

}   // namespace gevrsync

#endif
