"""Check real native catalog registration and memory safety.

Passing these checks does not establish correct meshes, materials or visual fit.

python port/tests/test_bean_mapping.py ROM.z64 path/to/xbla/files
(or set GEVR_GE_ROM and GEVR_BEAN_FILES). The cartridge and extracted models
are read locally and never committed; without them this says SKIP.
"""
from pathlib import Path
from gevr_sources import repo_files
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
from gevr_model_probe import load_rom, manifest_lookup, decompress_1172
from gevr_model_export import header_counts

_SKELETONS = None


def header_skeleton(name):
    """GoldenEye's skeleton for a model, from its MODELFILEHEADER ('none' for NULL)."""
    global _SKELETONS
    if _SKELETONS is None:
        _SKELETONS = {}
        rx = re.compile(r"MODELFILEHEADER\(\s*(\w+)\s*,[^,]*,\s*&SKELETON\((\w+)\)")
        for path in repo_files("assets/obseg/**/*.inc.c"):
            for m in rx.finditer(path.read_text(encoding="utf-8", errors="replace")):
                _SKELETONS[m.group(1).lower()] = m.group(2)
    stem = re.sub(r"[Zz]$", "", re.sub(r"^[A-Z]", "", name)).lower()
    return _SKELETONS.get(stem, "none")


# DAB's GoldenEye monitor screens under Bean's meshes (gevr_bean_screens.inc.h),
# against what DAB's gebeanBuildRigid() logs (CLAUDE-notes/ge-bean.md). Backing:
# "doorconsole 4, bridgeconsole1a/2a/3a/3b 4, tuningconsole1 6, nothing else on
# the twenty missions' monitors" (2026-09-25), and since 0d0bf4a1d the panes of
# beanVertexDrops[] are backing too where they lie on a screen (Dam's modem 4,
# the gate switch's two lamps 8, Silo's console2/3 placeholders 16). Recess:
# "modembox 12, Silo's tuning console 10, nothing else on the missions' opening
# views" (2fead5355); the same rule gives the door console and Frigate's bridge
# consoles 2a/3a/3b theirs, which no opening view showed. Fitted: "consolesev2b,
# consolesevb, console1-3, tv1; the bridge consoles (placeholders) are left
# alone", consolesev2b's pane "594x377 where GoldenEye's quad is 535x423" and
# Silo's "screen 378 by 369".
SCREEN_BACKING = {"PdoorconsoleZ": 4, "Pbridge_console1aZ": 4, "Pbridge_console2aZ": 4,
                  "Pbridge_console3aZ": 4, "Pbridge_console3bZ": 4, "Ptuning_console1Z": 6,
                  "PmodemboxZ": 4, "PdoorpanelZ": 8, "Pconsole2Z": 16, "Pconsole3Z": 16}
SCREEN_RECESS = {"PmodemboxZ": 12, "Ptuning_console1Z": 10, "PdoorconsoleZ": 7,
                 "Pbridge_console2aZ": 4, "Pbridge_console3aZ": 4, "Pbridge_console3bZ": 4}
# beanVertexDrops[]: console2/3 118-133, modembox 0-3, doorpanel 0-7
SCREEN_PANES = {"Pconsole2Z": 16, "Pconsole3Z": 16, "PmodemboxZ": 4, "PdoorpanelZ": 8}
SCREEN_FITTED = {"Pconsole_sev2bZ": 0x1, "Pconsole_sevbZ": 0x1, "Pconsole1Z": 0xf, "Pconsole2Z": 0xf,
                 "Pconsole3Z": 0xf, "Ptv1Z": 0x1}
# GoldenEye's monitors with a Bean mesh: every screen list handed to the programme
MONITORS = set(SCREEN_BACKING) | set(SCREEN_RECESS) | set(SCREEN_FITTED)


# DAB gebean.c beanGunFlashDraws(): of the release's gun pickups, these carry
# their muzzle flash as geometry (a draw each; the Automatic Shotgun's two
# layers in four draws), which a rigid pickup drew all the time, with the
# flash's triangles. DAB's notes also name the D5K; this pack's chrmp5k has
# no such card (its only flat draws near the front are two small strips
# beside the barrel, part of the gun).
FLASH_PICKUPS = {'PchrautoshotZ': 16, 'Pchrfnp90Z': 6, 'Pchrm16Z': 12, 'PchrlaserZ': 4}


def check_flash(results):
    seen = {}
    for line in results:
        for m in re.finditer(r"FLASH (\w+) draws (\d+) mask ([0-9a-f]+) tris (\d+) emitted (\d+) expected (\d+)", line):
            seen[m.group(1)] = (int(m.group(2)), int(m.group(3), 16), int(m.group(4)), int(m.group(5)), int(m.group(6)))
    assert seen, "no FLASH lines: the muzzle flash checks did not run"
    flashing = {name for name, (_, mask, *_) in seen.items() if mask}
    print("Muzzle flash draws left out:", ", ".join(f"{n} {seen[n][1]:x} ({seen[n][2]} tris)" for n in sorted(flashing)))
    assert flashing == set(FLASH_PICKUPS), f"flash pickups {sorted(flashing)}"
    for name, tris in FLASH_PICKUPS.items():
        assert seen[name][2] == tris, f"{name}: {seen[name][2]} flash triangles"
        assert seen[name][3] == seen[name][4], f"{name}: {seen[name][3]} emitted of {seen[name][4]}"
    print(f"Muzzle flashes: {len(seen)} gun pickups checked")


def check_own_neck(results):
    """A guard's body under a head file does not draw its own head section (gevr_bean.c
    beanOwnNeck, DAB dropownskin): drawn, it stood out through the head's neck. It is
    kept collapsed, the seam a beheading caps the collar along."""
    rx = re.compile(r"OWNNECK (\w+) head section (\d+) left out (\d+)")
    seen = {m.group(1): (int(m.group(2)), int(m.group(3))) for line in results for m in rx.finditer(line)}
    assert seen, "no OWNNECK lines: no guard body was laid out under a head file"
    for name in ("Cgreatguard2Z", "CcommguardZ", "ColiveguardZ"):
        # all of it stays in the skin collapsed, nothing drawn, so a cut takes it with the head and caps the collar
        assert name in seen and seen[name][0] > 0 and seen[name][1] == 0, f"{name}: {seen.get(name)}"
    print(f"Own necks: {len(seen)} guard bodies keep their head section collapsed under a head file")


def check_screens(results):
    seen = {}
    rx = re.compile(r"SCREENS (\w+) backing (\d+) recess (\d+) fitted (\d+) panes (\d+) screens (\d+) "
                    r"handed (\d+) drawn (\d+) main (\d+) pane (\d+)x(\d+) quad (\d+)x(\d+)")
    for line in results:
        for m in rx.finditer(line):
            seen[m.group(1)] = tuple(int(x) for x in m.groups()[1:])
    assert seen, "no SCREENS lines: the monitor screen checks did not run"
    for name, (backing, recess, fitted, panes, screens, handed, drawn, main, *_) in sorted(seen.items()):
        assert panes == SCREEN_PANES.get(name, 0), f"{name}: {panes} vertices on beanVertexDrops[]"
        assert backing == SCREEN_BACKING.get(name, 0), f"{name}: {backing} screen backing vertices"
        assert recess == SCREEN_RECESS.get(name, 0), f"{name}: {recess} screen recess vertices"
        assert fitted == SCREEN_FITTED.get(name, 0), f"{name}: screens fitted mask {fitted}"
        assert not panes or drawn, f"{name}: the panes were not laid behind any screen"
        if name in MONITORS:
            assert screens and handed == screens and not main, f"{name}: {handed}/{screens} screens handed back"
    for name in MONITORS:
        assert name in seen, f"{name}: screens not checked"
    sizes = {name: seen[name][8:] for name in seen}
    assert abs(sizes["Pconsole_sev2bZ"][0] - 594) <= 1 and abs(sizes["Pconsole_sev2bZ"][1] - 377) <= 1
    assert sizes["Pconsole_sev2bZ"][2:] == (535, 423)
    for name in ("Pconsole1Z", "Pconsole2Z", "Pconsole3Z"):
        assert abs(sizes[name][2] - 378) <= 1 and abs(sizes[name][3] - 369) <= 1, name
    print(f"Monitor screens: {len(seen)} props checked against DAB's counts")


# A fitted prop stands where GoldenEye's model does, and none of GoldenEye's
# lists under a joint is left drawing beside it. The fit is in the model's
# first list's matrix space: the Streets jeep's first list is its front left
# wheel, and laid on the root's list as if that were the frame the HD jeep, the
# articulated lorry and the Zil stood 512 up and 700-1600 off their places,
# with GoldenEye's own wheels still drawn on the road (2026-11-05). The Hind's
# rotors and gun are held lists, outside this; hats and
# the rocket differ in shape from GoldenEye's (up to 28% of their size off).
def check_placement(results):
    placed, kept = {}, {}
    for line in results:
        for m in re.finditer(r"PROPPLACE (\w+) off (\d+) size (\d+)", line):
            placed[m.group(1)] = (int(m.group(2)), int(m.group(3)))
        for m in re.finditer(r"PROPKEPT (\w+) (\d+) native lists \((\d+) under joints, (\d+) held", line):
            kept[m.group(1)] = int(m.group(3)) - int(m.group(4))
    assert len(placed) > 300, f"only {len(placed)} fitted props placed"
    off = {name: o for name, (o, size) in placed.items() if o > 0.3 * size}
    assert not off, f"fitted props off their place: {off}"
    for name in ("PjeepZ", "ParticZ", "PcarzilZ"):
        assert placed[name][0] < 0.02 * placed[name][1], f"{name}: {placed[name]}"
    joint = {name: n for name, n in kept.items() if n > 0}
    assert not joint, f"GoldenEye's jointed lists drawn beside Bean's: {joint}"
    print(f"Prop placement: {len(placed)} fitted props within 30% of GoldenEye's box, no jointed native lists")


# mod.attach without tracking (gevr_avatar.c gevrAvatarModelAttachFrame): every
# body on the guard skeleton with a Bean skin had its hand and torso joints checked
# (gevr_bean_mapping_test.c ATTACHFRAME): the guns' nodes on the wrists, the rest
# pose facing +Z, the skin drawn from those matrices
def check_attach_frames(results):
    seen = set()
    for line in results:
        seen.update(re.findall(r"ATTACHFRAME (\w+) hands", line))
    for name in ("CdjbondZ", "Cgreatguard2Z", "CmaydayZ", "CjawsZ"):
        assert name in seen, f"{name}: attachment frames not checked"
    assert len(seen) >= 30, f"only {len(seen)} bodies' attachment frames checked"
    print(f"Attachment frames without tracking: {len(seen)} Bean bodies' hand and torso joints checked")


def main():
    if len(sys.argv) > 3:
        raise SystemExit(__doc__)
    # as the other Bean checks: the arguments, else GEVR_GE_ROM and GEVR_BEAN_FILES; both
    # are the player's own, so without them this is a skip, not a failure
    rom_path = sys.argv[1] if len(sys.argv) > 1 else os.environ.get("GEVR_GE_ROM")
    files = sys.argv[2] if len(sys.argv) > 2 else os.environ.get("GEVR_BEAN_FILES")
    if not rom_path or not files:
        print("SKIP: pass a GoldenEye 007 (USA) ROM and the XBLA files folder to check the native catalog")
        return
    rom, assets = load_rom(rom_path), Path(files).resolve()
    # gevr_bean_tex.c keys a model's pictures by "<path>:<n>" in 160 characters:
    # a longer path cuts every key to one, and all of them share one picture
    assert len(str(assets / "new/char/suitlfhand/default.bin:11")) < 160, \
        "files path too long for the texture cache keys; use a shorter one"
    mappings = re.findall(r'\{ "([^"]+)", (\w+), "([^"]+)" \}',
                          (ROOT / "port/include/gevr_bean_files.h").read_text())
    assert len({m[0] for m in mappings}) == len(mappings), "duplicate native file"
    results, failures, rooms = [], [], []
    compiler = os.environ.get("CC") or shutil.which("gcc") or "cc"
    sanitizers = ["-fsanitize=address,undefined", "-fno-omit-frame-pointer", "-no-pie"] if os.environ.get("BEAN_SANITIZE") else []
    with tempfile.TemporaryDirectory(prefix="bean-mapping-") as temporary:
        directory = Path(temporary)
        exe = directory / "mapping.exe"
        subprocess.run([
            compiler, "-std=c11", "-O2", "-fms-extensions", "-include", "stdarg.h", *sanitizers,
            "-DPLATFORM_64BIT=1", "-D_LANGUAGE_C", "-DGEVR", "-DVERSION_US",
            *["-I" + str(ROOT / p) for p in (".", "include", "src", "src/game", "port/include")],
            *[str(ROOT / "port/tests" / p) for p in ("gevr_bean_mapping_test.c", "gevr_bean_native_model.c")],
            *[str(ROOT / "port/src" / (p + ".c")) for p in ("gevr_bean_load", "gevr_bean_tex", "gevr_bean_logic",
                                                              "gevr_bean_folder", "gevr_fsreplace")],
            "-lm", "-o", str(exe),
        ], check=True)
        for name, kind, source in mappings:
            # Windows fopen ignores case; Android does not. Check every component.
            file = assets
            for component in (source + "/default.bin").split("/"):
                assert component in {p.name for p in file.iterdir()}, f"missing/case-mismatched {source}"
                file /= component
            offset, size = manifest_lookup(name)
            raw = directory / "native.bin"
            raw.write_bytes(decompress_1172(rom[offset:offset + size]))
            switches, matrices, textures = header_counts(name)
            run = subprocess.run([str(exe), str(raw), name, str(switches), str(textures),
                                  str(matrices), str(file), kind, header_skeleton(name)],
                                 cwd=directory, capture_output=True, text=True)
            if run.returncode:
                failures.append(name)
                print(name, run.stderr[-1200:], flush=True)
            else:
                result = run.stdout.strip()
                if name == 'CcamguardZ':
                    assert 'COMBINED ' in result, 'guard whole-body proof was not exercised'
                # the closed-hand guards (gevr_bean_mapping_test.c beanOpenEdges)
                if name in ('GtriggerZ', 'GwatchlaserZ'):
                    assert 'PRESSHAND ' in result, 'pressing-hand closure was not checked'
                if name == 'Csuit_lf_handZ':
                    assert 'WATCHARM ' in result, 'watch-arm closure was not checked'
                results.append(result)
                print(result, flush=True)
        room_exe = directory / "rooms.exe"
        subprocess.run([
            compiler, "-std=c11", "-O2", "-fms-extensions", "-include", "stdarg.h", *sanitizers,
            "-DPLATFORM_64BIT=1", "-D_LANGUAGE_C", "-DGEVR", "-DVERSION_US",
            *["-I" + str(ROOT / p) for p in (".", "include", "src", "src/game", "port/include")],
            str(ROOT / "port/tests/gevr_bean_room_mapping_test.c"),
            str(ROOT / "port/src/gevr_romcheck.c"), str(ROOT / "port/src/gevr_rom_manifest.c"),
            *[str(ROOT / "port/src" / (p + ".c")) for p in ("gevr_bean_load", "gevr_bean_tex", "gevr_bean_logic", "gevr_fsreplace")],
            "-lz", "-lm", "-o", str(room_exe),
        ], check=True)
        stage_ids = re.findall(r'\{\s*(LEVELID_\w+),', (ROOT / "port/src/gevr_bean_world.c").read_text())
        assert len(stage_ids) == 26, "stage catalog was not parsed completely"
        backgrounds = dict(re.findall(r'\{(LEVELID_\w+),\s*"([^" ]+)"', (ROOT / "src/game/bg.c").read_text()))
        for stage in stage_ids:
            name = backgrounds[stage]
            offset, size = manifest_lookup(name)
            raw = directory / "bg.bin"
            raw.write_bytes(rom[offset:offset + size])
            world = (ROOT / "port/src/gevr_bean_world.c").read_text()
            bean_name, converted_scale = re.search(r'\{\s*' + stage + r',\s*"([^" ]+)",\s*([0-9.]+)f', world).groups()
            render_level_scale = float(re.search(r'\{' + stage + r',\s*"[^" ]+",\s*"[^" ]+",\s*([0-9.]+)',
                                                   (ROOT / "src/game/bg.c").read_text()).group(1))
            original = assets / "original/background" / bean_name / "default.bin"
            args = [str(room_exe), str(raw)]
            if original.exists():
                args += [str(original), converted_scale, str(1 / render_level_scale)]
            run = subprocess.run(args, capture_output=True, text=True)
            if run.returncode:
                failures.append(stage)
                print(stage, run.stderr[-1200:], flush=True)
            else:
                result = stage + " " + run.stdout.splitlines()[0]
                rooms.append(result)
                print(result, flush=True)
    catalog = re.findall(r'/\*\s*\S+\s+([CGP]\w+Z)\s*\*/',
                         (ROOT / "port/src/gevr_rom_manifest.c").read_text())
    unmapped = sorted(set(catalog) - {row[0] for row in mappings})
    report = ROOT / "build/bean/mapping-audit.json"
    report.parent.mkdir(parents=True, exist_ok=True)
    report.write_text(json.dumps({"catalogRows": len(mappings), "renderParityVerified": False, "results": results, "rooms": rooms, "nativeFallbackFiles": unmapped, "failures": failures}, indent=2))
    print(f"Native Bean registration checks: {len(results)}/{len(mappings)} passed; report: {report}")
    if failures:
        raise SystemExit("Failed mapping: " + ", ".join(failures))
    check_screens(results)
    check_flash(results)
    check_placement(results)
    check_attach_frames(results)
    check_own_neck(results)


if __name__ == "__main__":
    main()
