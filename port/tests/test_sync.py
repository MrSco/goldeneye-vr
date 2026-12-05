"""Cross-platform sync (docs/cloud-sync.md): the rules with simulated devices, then
the real file glue (port/pc/gevr_sync.cpp) launching several save folders against
one folder store, each launch its own process, as on the devices."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]


def build(temp):
    exe = Path(temp) / "sync_test.exe"
    args = [shutil.which("g++") or "g++", "-std=c++20", "-O1", "-Wall", "-Wno-unused-function",
            "-DGEVR_PC=1", "-DGEVR_SYNC_TEST=1", "-Iport/pc", "-Iport/include",
            "port/tests/sync_native.cpp", "port/pc/gevr_sync_core.cpp", "port/pc/gevr_sync.cpp", "-o", str(exe)]
    subprocess.run(args, cwd=ROOT, check=True)
    return exe


def run(exe, action, folder, kind, store, game=None, extra=()):
    env = dict(os.environ)
    env.pop("GEVR_SYNC_GAME_DIR", None)
    if game is not None:
        env["GEVR_SYNC_GAME_DIR"] = str(game)
    env.pop("GEVR_SYNC_DIR", None)
    if store is not None:
        env["GEVR_SYNC_DIR"] = str(store)
    out = subprocess.run([str(exe), action, str(folder), kind, *map(str, extra)], env=env, check=True,
                         capture_output=True, text=True).stdout
    return dict(line.split("=", 1) for line in out.splitlines() if "=" in line)


def ini(folder):
    p = Path(folder) / "goldeneye-vr.ini"
    return dict(l.split("=", 1) for l in p.read_text().splitlines() if "=" in l) if p.exists() else {}


def blank():
    return bytes(2048)


def progress(level):
    b = bytearray(2048)
    b[32 + 20] = level
    return bytes(b)


def check(ok, what):
    if not ok:
        raise AssertionError(what)


with tempfile.TemporaryDirectory(prefix="gevr-sync-") as temp:
    exe = build(temp)
    subprocess.run([str(exe), "core"], check=True)

    t = Path(temp)
    store, a, b = t / "store", t / "quest", t / "tv"
    for d in (store, a, b):
        d.mkdir()

    # nothing linked: nothing happens
    (a / "goldeneye-vr.ini").write_text("[VR]\nLookSpeed=5\nGuest2Name=Den\nFrameRate=90\n")
    (a / "eeprom.bin").write_bytes(progress(1))
    old = time.time() - 3600
    os.utime(a / "eeprom.bin", (old, old))
    r = run(exe, "launch", a, "quest", None)
    check(r["active"] == "0" and not list(store.iterdir()), "off until a store is linked")
    # a store that can't be reached: nothing changes either
    r = run(exe, "launch", a, "quest", t / "missing")
    check(r["active"] == "0" and ini(a)["LookSpeed"] == "5", "an unreachable store changes nothing")

    # the first device
    r = run(exe, "launch", a, "quest", store)
    records = [p.name for p in store.iterdir()]
    check(r["active"] == "1" and len(records) == 1 and records[0].startswith("device-"), "the first device's record")
    text = (store / records[0]).read_text()
    check("LookSpeed" in text and "FrameRate@quest" in text and "Guest2Name" not in text,
          "shared and kind keys go up, the guest seats stay")

    # a second device joins: the first's settings and save win, its own seats stay
    (b / "goldeneye-vr.ini").write_text("[VR]\nLookSpeed=3\nGuest2Name=Bedroom\n")
    (b / "eeprom.bin").write_bytes(blank())
    r = run(exe, "launch", b, "tv", store)
    check(ini(b)["LookSpeed"] == "5" and ini(b)["Guest2Name"] == "Bedroom" and "FrameRate" not in ini(b),
          "joining takes the others' shared settings, not another kind's, keeps its seats")
    check((b / "eeprom.bin").read_bytes() == progress(1), "progress beats a new device's blank save")
    check(abs((b / "eeprom.bin").stat().st_mtime - old) < 2, "the save keeps the time it was written")
    check(len(list(b.glob("eeprom.bin.before-sync-*"))) == 1, "the blank save is kept aside")
    check("message" not in r and r["status"].startswith("Sync: 1 setting"), "status, no conflict note")

    # a change on the TV while playing goes up; the Quest's next launch takes it
    (b / "goldeneye-vr.ini").write_text(ini_text := "[VR]\nLookSpeed=7\nGuest2Name=Bedroom\n")
    run(exe, "push", b, "tv", store)
    run(exe, "launch", a, "quest", store)
    check(ini(a)["LookSpeed"] == "7" and ini(a)["Guest2Name"] == "Den", "a pushed change arrives")

    # both play between syncs: the newer save is kept, the other device is told
    run(exe, "launch", b, "tv", store)
    (a / "eeprom.bin").write_bytes(progress(3))
    run(exe, "push", a, "quest", store)
    time.sleep(1.2)
    (b / "eeprom.bin").write_bytes(progress(4))
    run(exe, "push", b, "tv", store)
    r = run(exe, "launch", a, "quest", store)
    check((a / "eeprom.bin").read_bytes() == progress(4), "the newer save wins")
    check("message" in r and "Apple TV" in r["message"], "the conflict is told, naming the other device")
    check(len(list(a.glob("eeprom.bin.before-sync-*"))) == 1, "this device's save is kept aside")
    r = run(exe, "launch", b, "tv", store)
    check("message" not in r and (b / "eeprom.bin").read_bytes() == progress(4), "the winner hears nothing")

    # the Quest's layout: goldeneye-vr.ini (and the ROMs) in files/data, goldeneye.ini and saves in files
    q = t / "questfiles"
    (q / "data").mkdir(parents=True)
    (q / "data" / "goldeneye-vr.ini").write_text("[VR]\nLookSpeed=1\n")
    (q / "goldeneye.ini").write_text("[Game]\nCenterHUD=1\n")
    run(exe, "launch", q, "quest", store, game=q / "data")
    vr = dict(l.split("=", 1) for l in (q / "data" / "goldeneye-vr.ini").read_text().splitlines() if "=" in l)
    check(vr["LookSpeed"] == "7" and not (q / "goldeneye-vr.ini").exists(),
          "the Quest's goldeneye-vr.ini is read and written in files/data")
    (b / "goldeneye.ini").write_text("[Game]\nCenterHUD=0\n")
    run(exe, "launch", b, "tv", store)
    run(exe, "launch", q, "quest", store, game=q / "data")
    check("CenterHUD=0" in (q / "goldeneye.ini").read_text() and not (q / "data" / "goldeneye.ini").exists(),
          "and goldeneye.ini in files")

    # a saved face's photos (docs/in-game-launcher.md 6b): photos/face0.png kept on the TV goes up
    # when the game says it saved it, reaches the Quest, and so does its removal
    (b / "photos").mkdir()
    png = b"\x89PNG\r\n\x1a\n" + bytes(range(256)) * 4
    (b / "photos" / "face0.png").write_bytes(png)
    run(exe, "saved", b, "tv", store, extra=[b / "photos" / "face0.png"])
    tv = next(p for p in store.iterdir() if "photo\tphotos/face0.png" in p.read_text())
    check(tv is not None, "the saved photo is in the TV's record")
    run(exe, "launch", a, "quest", store)
    check((a / "photos" / "face0.png").read_bytes() == png, "a photo kept on one device arrives on the other")
    (b / "photos" / "face0.png").unlink()
    run(exe, "saved", b, "tv", store, extra=[b / "photos" / "face0.png"])
    run(exe, "launch", a, "quest", store)
    check(not (a / "photos" / "face0.png").exists(), "its removal arrives too")
    run(exe, "launch", b, "tv", store)
    run(exe, "launch", a, "quest", store)
    check(not (a / "photos" / "face0.png").exists() and not (b / "photos" / "face0.png").exists(),
          "and it stays removed")
    # another file of that name elsewhere is not a photo
    (b / "face0.png").write_bytes(png)
    run(exe, "saved", b, "tv", store, extra=[b / "face0.png"])
    run(exe, "launch", a, "quest", store)
    check(not (a / "photos" / "face0.png").exists() and not (a / "face0.png").exists(),
          "a face0.png outside photos/ never travels")
    # nor an older build's seat photo (photos/player<N>.png, before the saved faces), nor what
    # a line-up keeps beside a face (its picture and fit)
    kept = ("player1.png", "face0-front.jpg", "face0-front.txt")
    for name in kept:
        (b / "photos" / name).write_bytes(png)
        run(exe, "saved", b, "tv", store, extra=[b / "photos" / name])
    run(exe, "launch", a, "quest", store)
    check(not any((a / "photos" / name).exists() for name in kept),
          "an older build's player1.png and a line-up's picture and fit never travel")
    for name in kept:
        (b / "photos" / name).unlink()

    # a download that can't be put in place (the file in use) is tried again at the next
    # launch, and the old file never goes back as this device's edit (found in review): the
    # Quest has the TV's photo and save, the TV changes both, the Quest's install fails
    # (a folder where its .sync-tmp would go), then works
    png1, png2 = png + b"one", png + b"two"
    (b / "photos" / "face1.png").write_bytes(png1)
    run(exe, "saved", b, "tv", store, extra=[b / "photos" / "face1.png"])
    run(exe, "launch", a, "quest", store)
    run(exe, "launch", b, "tv", store)
    check((a / "photos" / "face1.png").read_bytes() == png1 and (a / "eeprom.bin").read_bytes() == progress(4),
          "the Quest has the TV's photo and save")
    time.sleep(1.2)
    (b / "photos" / "face1.png").write_bytes(png2)
    run(exe, "saved", b, "tv", store, extra=[b / "photos" / "face1.png"])
    (b / "eeprom.bin").write_bytes(progress(5))
    run(exe, "push", b, "tv", store)
    blockers = [a / "photos" / "face1.png.sync-tmp", a / "eeprom.bin.sync-tmp"]
    for x in blockers:
        x.mkdir()
    run(exe, "launch", a, "quest", store)
    check((a / "photos" / "face1.png").read_bytes() == png1 and (a / "eeprom.bin").read_bytes() == progress(4),
          "an install that fails leaves the old photo and save")
    for x in blockers:
        x.rmdir()
    run(exe, "launch", a, "quest", store)
    check((a / "photos" / "face1.png").read_bytes() == png2, "the next launch puts the newer photo in place")
    check((a / "eeprom.bin").read_bytes() == progress(5), "and the newer save")
    run(exe, "launch", b, "tv", store)
    check((b / "photos" / "face1.png").read_bytes() == png2 and (b / "eeprom.bin").read_bytes() == progress(5),
          "the old photo and save never went back to the others")

print("sync: ok")
