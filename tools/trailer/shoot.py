"""Shoot the PC takes the shorts cut from: hidden, silent copies of the game play scripted runs.

    python tools/trailer/shoot.py --list
    python tools/trailer/shoot.py four hd bean_36 net_dam [--build DIR | --release v0.6.4]

Each take (tools/trailer/takes.json) runs in its own copy of the game under
build/trailer/takes/<name>: --portable, --hidden, --no-launcher, an --input-script, the dummy
audio driver, the online services pointed at nothing. The script's "burst NAME N" writes N
frames, encoded at 60 fps to captures/<name>.mp4 with a contact sheet (<name>.jpg). The run
folder (ROM copies and the texture packs' links included; links are removed, never followed)
goes when the take is encoded; --keep leaves it.

Kinds:
  game       one copy (split-screen takes drive pads 2-4 from the same script)
  companion  one copy with the watch relay on a local socket (port/tests/companion_rig.py):
             also writes captures/<name>.json, the watch's readings (health, armor, clock,
             weapon, ammo) per packet, t=0 at the burst's start; cheats fire at their delays
  network    two copies on this PC, Slate hosting a deathmatch and Ember joining over
             127.0.0.1 (the game's port, 27007: one host at a time on this computer, the test
             runner's lock); writes <name>-Slate.mp4, <name>-Ember.mp4 and <name>-ready.bmp

What it needs (nothing here is committed):
  the PC build    --build DIR, else GEVR_PC_BUILD / build/pc-* (the tests' find_build), or
                  --release TAG: the release's windows-x64 zip from GitHub (gh), unpacked
                  in build/trailer/releases/TAG; the zip's SHA-256 is printed
  the ROM         --rom, else GEVR_GE_ROM / the repo's "007 - GoldenEye.z64", else
                  GEVR_TEST_ASSETS (default ~/OneDrive/GoldenEyeVR)
  hack ROMs       <campaign>.z64 in GEVR_TEST_ASSETS (mirror, goldfinger64, tnd64, mario)
  XBLA files      --bean DIR, else the main checkout's added-content/xbla/files or build/xbla-files
  HD pack         --hd-pack DIR: the GLideN64 PNG pack unpacked (holds GOLDENEYE/), e.g.
                  ge007-hd-v2025.12.30-gliden64-png-hd.zip from evilgames.eu

Script timings are from the takes made for the published shorts; a newer build's menus can
move under them. Check each contact sheet before cutting (the lessons in PLAYBOOK.md:
"Press Start" stalls, a lobby that never starts, a first run landing in the online menu).
"""
import argparse
import concurrent.futures
import hashlib
import json
import os
import shutil
import subprocess as sp
import sys
import time
import zipfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
sys.path[:0] = [str(HERE), str(REPO / "tools"), str(REPO / "port" / "tests")]
import trailer_paths  # noqa: E402
from gevr_interp_capture import SCRIPT as INTERP_SCRIPT  # noqa: E402
from gevr_run_tests import GamePort, is_link, main_checkout, remove_run_folder  # noqa: E402
from gevr_split_playtest import TO_DAM  # noqa: E402
from test_split_playtest import find_build, find_rom  # noqa: E402

EXE = "GoldenEyeVR.exe" if os.name == "nt" else "GoldenEyeVR"
FLAGS = sp.CREATE_NO_WINDOW if os.name == "nt" else 0
TAKES = HERE / "takes.json"
WORK = trailer_paths.BUILD / "takes"
ASSETS = Path(os.environ.get("GEVR_TEST_ASSETS") or Path.home() / "OneDrive" / "GoldenEyeVR")
CAMPAIGNS = {"goldfinger64": 1, "tnd64": 2, "mirror": 3, "mario": 4}
VIDEO_INI = "[Video]\nDefaultWidth=1920\nDefaultHeight=1080\nDefaultFullscreen=0\nVSync=0\n"

# the shared openings: boot, menus and into the level, from the repo's own test scripts
BASES = {
    # boot to Dam on agent, standing on the road at 45 s (gevr_interp_capture.py)
    "interp": INTERP_SCRIPT.split("46000")[0],
    # split-screen: two players into Dam (gevr_split_playtest.py)
    "to_dam": TO_DAM,
    # the same, player 2 not joined yet (drops in later with start)
    "to_dam_solo": TO_DAM.replace("25000 pad2 a 100\n", ""),
    # boot straight into gevr_level.txt's stage through the menus (the Next takes)
    "menu": "0 axis leftx 0 1\n" + "".join(f"{ms} pad start 100\n" for ms in (6000, 8000, 10000, 12000, 14000, 22000, 26000, 30000)),
}


def log(msg):
    print(msg, flush=True)


def load_takes():
    takes = {t["name"]: t for t in json.loads(TAKES.read_text(encoding="utf-8"))["takes"]}
    return takes


def script_of(take, takes):
    """the take's full input script"""
    if "from" in take:
        parent = takes[take["from"]]
        lines = [line for line in script_of(parent, takes).splitlines() if line not in take.get("remove", [])]
        lines += take.get("add", [])
        # stable sort by time: the game reads the script in order
        return "\n".join(sorted(lines, key=lambda line: int(line.split()[0]))) + "\n"
    return BASES.get(take.get("base", ""), "") + "".join(line + "\n" for line in take.get("script", []))


def burst_name(script):
    for line in script.splitlines():
        parts = line.split()
        if len(parts) >= 3 and parts[1] == "burst":
            return parts[2]
    raise ValueError("the script has no burst")


def link(target, source):
    """a junction (Windows) or symlink at target pointing at source"""
    target.parent.mkdir(parents=True, exist_ok=True)
    if os.name == "nt":
        sp.run(["cmd", "/c", "mklink", "/J", str(target), str(source)], check=True, stdout=sp.DEVNULL)
    else:
        os.symlink(source, target)


def ini_text(values):
    return "[VR]\n" + "".join(f"{key}={value}\n" for key, value in values.items())


def env_for(extra=None):
    env = dict(os.environ, GEVR_TEST_LOOPBACK="1", SDL_AUDIODRIVER="dummy")
    for key in ("FRIENDS", "LOBBY", "REPORTS", "UPDATES"):
        env[f"GEVR_{key}_URL"] = "http://127.0.0.1:9"
    env.update(extra or {})
    return env


def copy_game(build, folder, rom):
    (folder / "data").mkdir(parents=True, exist_ok=True)
    shutil.copy2(build / EXE, folder / EXE)
    for dll in build.glob("*.dll"):
        shutil.copy2(dll, folder / dll.name)
    shutil.copy2(rom, folder / "data" / "ge.z64")
    (folder / "goldeneye.ini").write_text(VIDEO_INI)


def drop_roms(folder):
    for rom in (Path(folder) / "data").glob("*.z64"):
        rom.unlink(missing_ok=True)


def encode(frames, name, out, crf, tile="fps=1,scale=240:-2,tile=4x3"):
    """frames (a %03d pattern) to out/<name>.mp4 and its contact sheet"""
    video = out / f"{name}.mp4"
    sp.run(["ffmpeg", "-y", "-v", "error", "-framerate", "60", "-i", str(frames), "-c:v", "libx264", "-preset", "veryfast",
            "-crf", str(crf), "-pix_fmt", "yuv420p", "-movflags", "+faststart", str(video)], check=True)
    sp.run(["ffmpeg", "-y", "-v", "error", "-i", str(video), "-vf", tile, "-frames:v", "1", str(out / f"{name}.jpg")], check=True)
    return video


def finish(folder, keep):
    drop_roms(folder)
    if not keep:
        left = remove_run_folder(folder)
        if left:
            log(f"  left in {folder}: {left[:3]}")


def shoot_game(take, takes, opts):
    name = take["name"]
    folder = WORK / name
    if folder.exists():
        remove_run_folder(folder)
    script = script_of(take, takes)
    burst = burst_name(script)
    copy_game(opts.build, folder, opts.rom)
    try:
        values = {"FrameRate": 60}
        pack = take.get("pack", "")
        if pack == "hd":
            link(folder / "texture-packs" / "ge007-hd", opts.hd_pack)
            values.update(ActiveTexturePack="ge007-hd")
        elif pack == "bean":
            link(folder / "texture-packs" / "ge007-bean" / "files", opts.bean)
            values.update(ActiveTexturePack="ge007-bean", XblaVisualsMode=1, BeanFillTextures=0)
        campaign = take.get("campaign")
        if campaign:
            shutil.copy2(ASSETS / f"{campaign}.z64", folder / "data" / f"{campaign}.z64")
            values["Campaign"] = CAMPAIGNS[campaign]
        values.update(take.get("ini", {}))
        (folder / "goldeneye-vr.ini").write_text(ini_text(values))
        if "level" in take:
            (folder / "gevr_level.txt").write_text(f"{take['level']} 0\n")
        (folder / "script.txt").write_text(script)
        # a match's PRESS START prompt off: these scripts drive from the first frame
        env = env_for({"GEVR_TEST_NO_PRESS_START": "1"})
        if take.get("kind") == "companion":
            shoot_companion(take, folder, script, values, env, opts)
        else:
            with (folder / "out.txt").open("wb") as out:
                try:
                    sp.run([str(folder / EXE), "--portable", "--hidden", "--no-launcher", "--input-script", "script.txt"],
                           cwd=folder, env=env, stdout=out, stderr=sp.STDOUT, creationflags=FLAGS,
                           timeout=take.get("timeout", 110))
                except sp.TimeoutExpired:
                    log(f"  {name}: the game outlived its script (killed)")
        drop_roms(folder)
        frames = sorted((folder / "shots").glob(f"{burst}_*.bmp"))
        if not frames:
            raise RuntimeError(f"{name}: no frames (see {folder / 'out.txt'} and gevr.log)")
        video = encode(folder / "shots" / f"{burst}_%03d.bmp", name, opts.out, take.get("crf", 14))
        log(f"{name}: {len(frames)} frames -> {video}")
    finally:
        finish(folder, opts.keep)


def shoot_companion(take, folder, script, values, env, opts):
    """the watch relay's readings while the burst records; cheats at their delays"""
    import struct
    import companion_rig as rig
    parse, prepare = rig.parse_state, rig.prepare

    def reading(packet):
        return dict(parse(packet), armor=packet[11], mag=struct.unpack_from("<h", packet, 12)[0],
                    reserve=struct.unpack_from("<h", packet, 16)[0],
                    weapon=packet[20:40].split(b"\0")[0].decode("ascii", "replace"))

    def prepare_full_size(*args, **kwargs):
        # the rig's copy at 1920x1080, silent, with our environment
        cmd, rig_env, flags = prepare(*args, **kwargs)
        (Path(args[2]) / "goldeneye.ini").write_text(VIDEO_INI)
        return cmd, dict(env, GEVR_WATCH_RELAY=rig_env["GEVR_WATCH_RELAY"]), flags
    rig.parse_state, rig.prepare = reading, prepare_full_size
    game = rig.Rig(opts.build, opts.rom, folder, script, ini_text(values), ["--no-launcher"])
    try:
        mark = folder / "shots" / "mark.bmp"
        while not mark.exists():
            if game.game.poll() is not None:
                raise RuntimeError("the game closed before the mark")
            time.sleep(.01)
        start = time.monotonic() + .2
        for delay, event in take.get("cheats", []):
            time.sleep(max(0, start + delay - time.monotonic()))
            game.hook("gevr_cheat.txt", event)
        game.game.wait(timeout=take.get("timeout", 60))
        rows = [dict(row, t=round(row["t"] - start, 4)) for row in game.states if row["t"] > start - 1]
        out = opts.out / f"{take['name']}.json"
        out.write_text("[\n" + ",\n".join(json.dumps(row) for row in rows) + "\n]\n")
        log(f"  {take['name']}: {len(rows)} watch readings -> {out}")
    finally:
        rig.parse_state, rig.prepare = parse, prepare
        game.close()   # kills the copy if it is still running
        drop_roms(folder)


def shoot_network(take, opts):
    """Slate hosts a deathmatch with bots, Ember joins on 127.0.0.1; both record the match"""
    name = take["name"]
    players = ["Slate", "Ember"]
    root = WORK / name
    if root.exists():
        remove_run_folder(root)
    procs = []

    def hook(player, text, kind="net"):
        (root / player / f"gevr_{kind}.txt").write_text(text + "\n")

    def wait(player, text, seconds=30):
        end = time.monotonic() + seconds
        log_file = root / player / "gevr.log"
        while time.monotonic() < end:
            if log_file.exists() and text in log_file.read_text(errors="ignore"):
                return
            time.sleep(.2)
        raise RuntimeError(f"{name}: {player} never logged {text!r}")

    env = env_for()
    with GamePort():   # the game's port: one host at a time on this computer
        try:
            for player in players:
                folder = root / player
                copy_game(opts.build, folder, opts.rom)
                values = dict(FrameRate=60, MpMode=0, PlayerName=player, MpBotMode=2, MpWarmup=0)
                values.update(take.get("ini", {}))
                (folder / "goldeneye-vr.ini").write_text(ini_text(values))
                (folder / "script.txt").write_text("0 axis leftx 0 1\n110000 quit\n")
                procs.append(sp.Popen([str(folder / EXE), "--portable", "--hidden", "--input-script", "script.txt"], cwd=folder,
                                      env=env, stdout=sp.DEVNULL, stderr=sp.DEVNULL, creationflags=FLAGS))
                wait(player, "vr: session driven")
                time.sleep(3)
                hook(player, "host deathmatch" if player == "Slate" else "join 127.0.0.1")
                wait(player, "Multiplayer server hosted" if player == "Slate" else "Connected! Assigned local slot")
            time.sleep(8)
            hook("Ember", "play")
            time.sleep(2)
            hook("Slate", "0 shot ready", "script")
            time.sleep(1)
            hook("Slate", "start")
            time.sleep(3)
            # the lobby's own start button: a fresh profile's lobby can sit waiting otherwise
            hook("Slate", "0 point 208 893\n200 click 80\n1900 shot after", "script")
            time.sleep(6)
            for player in players:
                turn = take.get("turn", 0.4) * (1 if player == "Ember" else -1)
                hook(player, "\n".join(take["moves"]).replace("{turn}", f"{turn:g}"), "script")
            time.sleep(take.get("wait", 21))
        finally:
            for proc in procs:
                if proc.poll() is None:
                    proc.terminate()
                    try:
                        proc.wait(timeout=10)
                    except sp.TimeoutExpired:
                        proc.kill()
            for player in players:
                drop_roms(root / player)
    try:
        burst = burst_name("\n".join(take["moves"]))
        for player in players:
            frames = root / player / "shots" / f"{burst}_%03d.bmp"
            video = encode(frames, f"{name}-{player}", opts.out, take.get("crf", 15), "fps=1,scale=210:-2,tile=5x2")
            log(f"{name}: {player} -> {video}")
        ready = root / "Slate" / "shots" / "ready.bmp"
        if ready.exists():
            shutil.copy2(ready, opts.out / f"{name}-ready.bmp")
    finally:
        finish(root, opts.keep)


def release_build(tag):
    """the release's windows-x64 zip from GitHub, unpacked once"""
    folder = trailer_paths.BUILD / "releases" / tag
    exe = next(folder.rglob(EXE), None) if folder.exists() else None
    if exe:
        return exe.parent
    folder.mkdir(parents=True, exist_ok=True)
    sp.run(["gh", "release", "download", tag, "-R", "MrSco/goldeneye-vr", "-p", "*windows-x64.zip", "-D", str(folder), "--clobber"],
           check=True)
    archive = next(folder.glob("*windows-x64.zip"))
    log(f"{archive.name}: sha256 {hashlib.sha256(archive.read_bytes()).hexdigest()}")
    with zipfile.ZipFile(archive) as z:
        z.extractall(folder / "game")
    archive.unlink()
    return next((folder / "game").rglob(EXE)).parent


def default_bean():
    for path in (main_checkout() / "added-content" / "xbla" / "files", REPO / "build" / "xbla-files",
                 main_checkout() / "build" / "xbla-files"):
        if path.is_dir():
            return path
    return None


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0], formatter_class=argparse.RawDescriptionHelpFormatter,
                                 epilog=__doc__.split("\n\n", 1)[1])
    ap.add_argument("takes", nargs="*", help="take names (takes.json); --list shows them")
    ap.add_argument("--list", action="store_true", help="list the takes and what they were for")
    ap.add_argument("--build", help="a PC build folder (holds GoldenEyeVR.exe)")
    ap.add_argument("--release", help="shoot a published release instead, e.g. v0.6.4 (gh release download)")
    ap.add_argument("--rom", help="the GoldenEye ROM (z64)")
    ap.add_argument("--bean", help="the XBLA files folder (bean takes)")
    ap.add_argument("--hd-pack", help="the unpacked HD texture pack (hd takes)")
    ap.add_argument("--out", help=f"where the takes go (default {trailer_paths.CAPTURES})")
    ap.add_argument("--jobs", type=int, default=3, help="game takes at once (default 3)")
    ap.add_argument("--keep", action="store_true", help="keep each run folder (ROMs and links still go)")
    ap.add_argument("--print-script", action="store_true", help="print each take's input script and stop")
    opts = ap.parse_args()
    takes = load_takes()
    if opts.list or not opts.takes:
        for take in takes.values():
            log(f"{take['name']:<16} {take.get('kind', 'game'):<9} {take.get('used', '')}")
        return 0
    unknown = [name for name in opts.takes if name not in takes]
    if unknown:
        ap.error(f"no such take: {', '.join(unknown)} (--list)")
    chosen = [takes[name] for name in opts.takes]
    if opts.print_script:
        for take in chosen:
            log(f"== {take['name']}")
            log("\n".join(take["moves"]) if take.get("kind") == "network" else script_of(take, takes))
        return 0
    opts.build = Path(release_build(opts.release) if opts.release else (opts.build or find_build() or ""))
    if not (opts.build / EXE).is_file():
        ap.error("no PC build: --build DIR, --release TAG or GEVR_PC_BUILD")
    opts.rom = Path(opts.rom) if opts.rom else (find_rom() or ASSETS / "007 - GoldenEye.z64")
    if not opts.rom.is_file():
        ap.error("no GoldenEye ROM: --rom, GEVR_GE_ROM or GEVR_TEST_ASSETS")
    opts.bean = Path(opts.bean) if opts.bean else default_bean()
    opts.hd_pack = Path(opts.hd_pack) if opts.hd_pack else None
    for take in chosen:
        if take.get("pack") == "bean" and not (opts.bean and opts.bean.is_dir()):
            ap.error(f"{take['name']} needs the XBLA files: --bean DIR")
        if take.get("pack") == "hd" and not (opts.hd_pack and (opts.hd_pack / "GOLDENEYE").is_dir()):
            ap.error(f"{take['name']} needs the HD pack unpacked: --hd-pack DIR (holds GOLDENEYE/)")
        if take.get("campaign") and not (ASSETS / f"{take['campaign']}.z64").is_file():
            ap.error(f"{take['name']} needs {take['campaign']}.z64 in {ASSETS} (GEVR_TEST_ASSETS)")
    opts.out = Path(opts.out or trailer_paths.CAPTURES)
    opts.out.mkdir(parents=True, exist_ok=True)
    WORK.mkdir(parents=True, exist_ok=True)
    log(f"build {opts.build}\nout   {opts.out}")
    failed = 0
    games = [t for t in chosen if t.get("kind", "game") == "game"]
    with concurrent.futures.ThreadPoolExecutor(max(1, opts.jobs)) as pool:
        for take, result in zip(games, pool.map(lambda t: run_safely(shoot_game, t, takes, opts), games)):
            failed += not result
    for take in chosen:
        if take.get("kind") == "companion":
            failed += not run_safely(shoot_game, take, takes, opts)
        elif take.get("kind") == "network":
            failed += not run_safely(shoot_network, take, opts)
    return failed


def run_safely(fn, *args):
    try:
        fn(*args)
        return True
    except Exception as e:  # one take's failure doesn't stop the others
        log(f"FAILED {args[0]['name']}: {e}")
        return False


if __name__ == "__main__":
    sys.exit(main())
