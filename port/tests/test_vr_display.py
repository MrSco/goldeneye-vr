"""Native checks of production display math, refresh policy, settings and lifecycle.

Like test_surfaces.py, compile production functions with mocked runtime/GL calls;
fault injection never allocates large buffers or mutates headset settings.
"""
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
engine = (root / "port/vr/vr_openxr.cpp").read_text(encoding="utf-8")


def function(signature, source=engine):
    match = re.search(re.escape(signature) + r"\s*\{", source)
    assert match, signature
    end = match.end()
    depth = 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[match.start():end]


parts = {
    "REFRESH": ["static XrVersion vr_api_version(void)", "static bool vr_cache_refresh_rates(void)",
                'extern "C" int vr_get_supported_refresh_rates(int *rates, int capacity)',
                "static void vr_request_refresh_rate(void)", "static void vr_follow_refresh_rate(void)"],
    "RESOURCES": ["static bool vr_create_swapchains()", "static bool vr_ensure_swapchain_images()",
                  "static GLsizei vr_eye_samples(void)",
                  "static bool vr_attach_eye_fbo(GLuint colorTexture, bool validate)", "static bool vr_create_eye_fbos()",
                  "static void vr_destroy_menu_swapchains()"],
    "LIFECYCLE": ['extern "C" bool openxr_initialize_vr(JavaVM* vm, jobject activity, ANativeWindow* window)',
                  'extern "C" void vr_shutdown()', 'extern "C" void vr_initialize()'],
}
# the version asked for is vr_api_version's, and a runtime that refuses it is asked for 1.0
create = function("static bool vr_create_instance(const std::vector<const char*>& extensions)\n#endif")
assert re.search(r"apiVersion\s*= vr_api_version\(\);", create) and "XR_ERROR_API_VERSION_UNSUPPORTED" in create
# Bean turned on or off in play: the rate is looked at again as the game runs
assert "vr_follow_refresh_rate();" in function("static void vr_stats_xr_frame(void)")
fixture = (root / "port/tests/vr_display_native.cpp").read_text(encoding="utf-8")
for marker, signatures in parts.items():
    fixture = fixture.replace(f"/* INSERT_{marker} */", "\n\n".join(map(function, signatures)))

compiler = shutil.which("g++") or "g++"
with tempfile.TemporaryDirectory(prefix="gevr-vr-display-") as temp:
    temp = Path(temp)
    cpp = temp / "vr_display_native.cpp"
    cpp.write_text(fixture, encoding="utf-8")
    exe = temp / "vr_display_native.exe"
    subprocess.run([compiler, "-std=c++17", "-O2", "-DANDROID", "-DGEVR_XR_ES=1", "-I" + str(root / "port/vr"),
                    "-I" + str(root / "port/include"),
                    "-I" + str(root / "OpenXR/Include"), str(cpp), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], cwd=temp, check=True)

    # Link the actual settings reader/writer and platform defaults, not copied parsing logic.
    input_source = (root / "port/src/input.c").read_text()
    snapshot = re.search(r"static struct \{\s*float gun\[3\].*?\} s_gunFitSaved;", input_source, re.S).group()
    snapshot += "\n" + function("static void gevrGunFitSaved(bool restore)", input_source)
    settings_fixture = temp / "settings_native.cpp"
    settings_fixture.write_text((root / "port/tests/vr_display_settings_native.cpp").read_text().replace(
        "/* FIT_SNAPSHOT */", snapshot))
    registry = temp / "registry.o"
    subprocess.run([shutil.which("gcc") or "cc", "-std=c11", "-O2", "-D_LANGUAGE_C",
                    "-I" + str(root), "-I" + str(root / "include"), "-I" + str(root / "src"), "-I" + str(root / "port/include"),
                    "-c", str(root / "port/src/gevr_gexweapon.c"), "-o", str(registry)], check=True)
    maps = temp / "net_match.o"
    subprocess.run([shutil.which("gcc") or "cc", "-std=c11", "-O2", "-fms-extensions", "-D_LANGUAGE_C",
                    "-I" + str(root), "-I" + str(root / "include"), "-I" + str(root / "src"), "-I" + str(root / "port/include"),
                    "-c", str(root / "port/src/net/net_match.c"), "-o", str(maps)], check=True)
    for android in (False, True):
        exe = temp / ("settings-quest.exe" if android else "settings-desktop.exe")
        # Defaults are production C, including C99 designated initializers.
        defaults = temp / ("defaults-quest.o" if android else "defaults-desktop.o")
        subprocess.run([shutil.which("gcc") or "cc", "-std=c11", "-O2", "-D_LANGUAGE_C",
                        *(["-DANDROID"] if android else []), "-I" + str(root / "include"),
                        "-I" + str(root / "port/vr"), "-I" + str(root / "port/include"),
                        "-c", str(root / "port/vr/vr_settings_defaults.c"), "-o", str(defaults)], check=True)
        subprocess.run([compiler, "-std=c++17", "-O2", "-D_LANGUAGE_C", *(["-DANDROID"] if android else []),
                        "-include", str(root / "port/tests/vr_display_settings_stubs.h"),
                        "-I" + str(root / "include"), "-I" + str(root / "port/vr"),
                        "-I" + str(root / "port/include"),
                        "-I" + str(root / "port/src/net"), str(settings_fixture),
                        str(root / "port/vr/vr_settings.cpp"), str(defaults), str(registry), str(maps),
                        "-x", "c", str(root / "port/src/gevr_fsreplace.c"), "-x", "none",
                        "-o", str(exe)], check=True)
        ini = temp / "goldeneye-vr.ini"
        ini.unlink(missing_ok=True)
        for stage in (9, 20, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32,
                      33, 34, 35, 36, 37, 38, 39, 41, 43, 45, 46, 48, 50):
            subprocess.run([str(exe), "horde_write", str(stage)], cwd=temp, check=True)
            subprocess.run([str(exe), "horde_read", str(stage)], cwd=temp, check=True)
        for invalid in (-1, 0, 40, 54, 90, 127, 255, 280):
            ini.write_text(f"HordeStage={invalid}\n")
            subprocess.run([str(exe), "horde_read", "24"], cwd=temp, check=True)
        ini.unlink(missing_ok=True)
        print("PASS: all 26 Horde map choices persist; invalid IDs fall back to Archives")
        for campaign in range(5):
            subprocess.run([str(exe), "campaign_write", str(campaign)], cwd=temp, check=True)
            subprocess.run([str(exe), "campaign_read", str(campaign)], cwd=temp, check=True)
        print("PASS: five campaign selections survive independent save/load processes")
        for invalid in (-1, 5, 99):
            ini.write_text(f"Campaign={invalid}\n", encoding="utf-8")
            subprocess.run([str(exe), "campaign_read", "0"], cwd=temp, check=True)
        ini.unlink(missing_ok=True)
        subprocess.run([str(exe)], cwd=temp, check=True, stdout=subprocess.DEVNULL)
        subprocess.run([str(exe), "speed_read", "100", "100"], cwd=temp, check=True)
        for solo in range(50, 201, 25):
            for host in range(50, 201, 25):
                subprocess.run([str(exe), "speed_write", str(solo), str(host)], cwd=temp, check=True)
                subprocess.run([str(exe), "speed_read", str(solo), str(host)], cwd=temp, check=True)
        for value, expected in ((-1,50),(999,200),(113,125)):
            ini.write_text(f"MovementSpeed={value}\nMpMovementSpeed=75\n", encoding="utf-8")
            subprocess.run([str(exe), "speed_read", str(expected), "75"], cwd=temp, check=True)
        print("PASS: solo and host movement speed defaults, independent round trips and clamping")
        for fast in (0, 1):
            for bodies in (0, 12, 24):
                for coop in (0, 1):
                    subprocess.run([str(exe), "rules_write", str(fast), str(bodies), str(coop)], cwd=temp, check=True)
                    subprocess.run([str(exe), "rules_read", str(fast), str(bodies), str(coop)], cwd=temp, check=True)
            # 48 was an option until 2026-10-30: a saved 48 keeps 24
            subprocess.run([str(exe), "rules_write", str(fast), "48", "0"], cwd=temp, check=True)
            subprocess.run([str(exe), "rules_read", str(fast), "24", "0"], cwd=temp, check=True)
        # Hand reload: on once for a file from before v0.5.26 (it was off by the old default),
        # then the player's own choice; on for a new install
        ini.write_text("ManualReloading=0\n", encoding="utf-8")
        subprocess.run([str(exe), "reload_read", "1"], cwd=temp, check=True)
        ini.write_text("ManualReloading=0\nHandReloadDefaulted=1\n", encoding="utf-8")
        subprocess.run([str(exe), "reload_read", "0"], cwd=temp, check=True)
        ini.unlink(missing_ok=True)
        subprocess.run([str(exe), "reload_read", "1"], cwd=temp, check=True)
        ini.unlink(missing_ok=True)
        ini.write_text("[VR]\nRefreshRate=120\n", encoding="utf-8")
        subprocess.run([str(exe)], cwd=temp, check=True, stdout=subprocess.DEVNULL)
        for rate in (0, 72, 80, 90, 120, 87):
            subprocess.run([str(exe), "write", str(rate)], cwd=temp, check=True, stdout=subprocess.DEVNULL)
            subprocess.run([str(exe), "read", str(rate)], cwd=temp, check=True, stdout=subprocess.DEVNULL)
        # Stuck read-only INI write recovery check
        import stat
        ini.chmod(stat.S_IREAD)
        subprocess.run([str(exe), "write", "72"], cwd=temp, check=True, stdout=subprocess.DEVNULL)
        subprocess.run([str(exe), "read", "72"], cwd=temp, check=True, stdout=subprocess.DEVNULL)
        ini.write_text("DisplayHz=-10\n", encoding="utf-8")
        subprocess.run([str(exe), "read", "0"], cwd=temp, check=True, stdout=subprocess.DEVNULL)
        for choice in (0, 1, 2):
            for gesture in (0, 1):
                subprocess.run([str(exe), "watch_write", str(choice), str(gesture)], cwd=temp, check=True)
                subprocess.run([str(exe), "watch_read", str(choice), str(gesture)], cwd=temp, check=True)
        for invalid in ("-1", "3", "999", "garbage", "", "0.5", "2junk"):
            ini.write_text("WatchFaceStatus=" + invalid + "\n", encoding="utf-8")
            subprocess.run([str(exe), "watch_read", "1", "1"], cwd=temp, check=True)
        ini.write_text("ArmBodyFollow=0.0000\n", encoding="utf-8")
        subprocess.run([str(exe), "slots_default"], cwd=temp, check=True)
        subprocess.run([str(exe), "slots_write"], cwd=temp, check=True)
        subprocess.run([str(exe), "slots_read"], cwd=temp, check=True)
        text = ini.read_text()
        assert "BodySlots=1" in text and "BodySlotHipGun=" in text and "BodySlotBelt=" in text
        assert all(len(line) < 128 for line in text.splitlines())   # vrSettingsLoad's line buffer
        for row, size in (("BodySlotSize=7", 2), ("BodySlotSize=-3", 0), ("BodySlotChest=1 nan 3", 1),
                          ("BodySlotChest=1 2", 1), ("BodySlotChestX=1 2 3", 1)):
            ini.write_text(row + "\n", encoding="utf-8")
            subprocess.run([str(exe), "slots_invalid", str(size)], cwd=temp, check=True)
        for flags in (0, 7, 16, 17, 23, 32, 55, 64, 87, 128, 215):   # 32: GoldenEye's hit immunity, 64: the short one, 128: No Teleport
            subprocess.run([str(exe), "fun_write", str(flags)], cwd=temp, check=True)
            subprocess.run([str(exe), "fun_read", str(flags)], cwd=temp, check=True)
        for invalid in ("8", "24", "256", "255", "-1"):
            ini.write_text("MpFunFlags=" + invalid + "\n", encoding="utf-8")
            subprocess.run([str(exe), "fun_read", "0"], cwd=temp, check=True)
        ini.unlink(missing_ok=True)
        subprocess.run([str(exe), "fit_write"], cwd=temp, check=True, stdout=subprocess.DEVNULL)
        subprocess.run([str(exe), "fit_read"], cwd=temp, check=True, stdout=subprocess.DEVNULL)
        assert "GexFit18_" in ini.read_text()  # the Cougar is implemented: its fits are saved
        assert "GexFit0_" not in ini.read_text()  # an unregistered item writes no zero overrides
        assert "GexFit1_" in ini.read_text() and "GexFit34_" in ini.read_text()  # GE-X's fist and plastique are saved
        assert "GexFit2_" in ini.read_text() and "GexFit3_" not in ini.read_text()  # throwing knife shares the knife's
        assert "GexFit20_" not in ini.read_text() and "GexFit21_" not in ini.read_text()  # bonus PP7s share item 4's
        for row in ("GexFit-1_0=1 2 3", "GexFit64_0=1 2 3", "GexFit6_10=1 2 3", "GexFit6_3=1 nan 3", "GexFit6_3=1 2", "GexFit6_3junk=1 2 3", "GexFit23_0=0 0 0"):
            ini.write_text(row + "\n", encoding="utf-8")
            subprocess.run([str(exe), "fit_invalid"], cwd=temp, check=True)
        print("PASS: " + ("Quest" if android else "desktop") + " defaults, saved rates, Auto round trips, missing/legacy keys, load-once")
        print("PASS: gun fit, GoldenEye X's own and the scopes' trims round trip")
        print("PASS: watch defaults On, all status/gesture round trips, invalid settings and load-once")
        print("PASS: solo/co-op Fast reinforcements default off and round trip independently of every body count")
        subprocess.run([str(exe), "mr_write", "2", "34.0", "0.75", "0"], cwd=temp, check=True)
        subprocess.run([str(exe), "mr_read",  "2", "34.0", "0.75", "0"], cwd=temp, check=True)
        ini.write_text("MixedReality=99\nMrDioramaScale=2.0\nMrDioramaRadius=4.0\n", encoding="utf-8")
        subprocess.run([str(exe), "mr_read",  "0", "10.0", "2.50", "1"], cwd=temp, check=True)
        # a saved Window (scrapped 2026-12-01) loads as Stereo VR; its old keys are ignored
        ini.write_text("MixedReality=1\nMrWindowDist=1.2\nMrWindowWidth=2.8\nMrWindowThirdPerson=1\n", encoding="utf-8")
        subprocess.run([str(exe), "mr_read",  "0", "30.0", "1.15", "1"], cwd=temp, check=True)
        print("PASS: Mixed Reality settings persist and clamp cleanly")
        # the spectator's board where a grip put it (owner, 2026-12-10): kept, and within reach
        subprocess.run([str(exe), "board_write", "1", "0.625", "0.180", "-0.410"], cwd=temp, check=True)
        subprocess.run([str(exe), "board_read",  "1", "0.625", "0.180", "-0.410"], cwd=temp, check=True)
        # a board pulled behind the player, 4 m from the table (code review 2026-12-10: the load
        # clamped to 3 m, closer than a grip may put it, so it moved after a restart)
        subprocess.run([str(exe), "board_write", "1", "4.0", "0.5", "-4.0"], cwd=temp, check=True)
        subprocess.run([str(exe), "board_read",  "1", "4.0", "0.5", "-4.0"], cwd=temp, check=True)
        ini.write_text("MrSpectatorBoardPlaced=1\nMrSpectatorBoardX=19.0\nMrSpectatorBoardY=0.5\nMrSpectatorBoardZ=-12.5\n", encoding="utf-8")
        subprocess.run([str(exe), "board_read",  "1", "8.0", "0.5", "-8.0"], cwd=temp, check=True)
        # the grip's hold keeps it inside the same limit as the load
        mr = (root / "port/vr/vr_mr.cpp").read_text(encoding="utf-8")
        hold = mr[mr.index("vr_mr_spectator_board_hold(int hand"):]
        hold = hold[:hold.index("\n}")]
        assert "mr_clamp(VrMrSpectatorBoard[i], -VR_MR_SPECTATOR_BOARD_MAX, VR_MR_SPECTATOR_BOARD_MAX)" in hold
        print("PASS: the spectator's board placement persists and clamps")
        # Remote VR players' arms (#423): RemoteVrArms default 0 (Character IK), persists 0/1 and clamps nonzero
        subprocess.run([str(exe), "remote_arms_write", "1"], cwd=temp, check=True)
        assert "RemoteVrArms=1" in ini.read_text(encoding="utf-8")
        subprocess.run([str(exe), "remote_arms_read", "1"], cwd=temp, check=True)
        subprocess.run([str(exe), "remote_arms_write", "0"], cwd=temp, check=True)
        assert "RemoteVrArms=0" in ini.read_text(encoding="utf-8")
        subprocess.run([str(exe), "remote_arms_read", "0"], cwd=temp, check=True)
        ini.write_text("RemoteVrArms=7\n", encoding="utf-8")
        subprocess.run([str(exe), "remote_arms_read", "1"], cwd=temp, check=True)
        print("PASS: RemoteVrArms persists and clamps cleanly")
        for on in ("0", "1"):   # Menu sounds (#447), on for a file from before it
            subprocess.run([str(exe), "menu_sounds_write", on], cwd=temp, check=True)
            assert f"MenuSounds={on}" in ini.read_text(encoding="utf-8")
            subprocess.run([str(exe), "menu_sounds_read", on], cwd=temp, check=True)
        ini.write_text("SfxVolume=0.50\n", encoding="utf-8")
        subprocess.run([str(exe), "menu_sounds_read", "1"], cwd=temp, check=True)
        print("PASS: Menu sounds persists, on by default")
