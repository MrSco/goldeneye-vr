"""Cross-platform sync's Google Drive (port/pc/gevr_sync_drive.cpp, docs/cloud-sync.md)
against a stand-in for Google's sign-in and Drive API on 127.0.0.1: the device code
sign-in, the folder made once, records found by their tag (renamed, moved or
trashed), two devices syncing, a token refreshed, unlinking. Then ROMs and packs
(gevr_sync_files.cpp): resumable uploads in pieces, downloads, a pack zipped and
unpacked, already here stays, a changed ROM waiting for the next launch, the old
blob removed; the same through a folder store; and step 4's device name and a
save set aside used again."""
from http.server import ThreadingHTTPServer
from pathlib import Path
import os
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import time

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(Path(__file__).resolve().parent))
from fake_google import FakeGoogle, handler_for  # noqa: E402


def build(temp):
    exe = Path(temp) / ("sync_drive_test" + (".exe" if os.name == "nt" else ""))
    miniz = Path(temp) / "miniz.o"
    subprocess.run([shutil.which("gcc") or "gcc", "-O1", "-c", "port/vr/miniz/miniz.c", "-o", str(miniz)], cwd=ROOT, check=True)
    sha256 = Path(temp) / "gevr_sha256.o"   # pc_http.cpp's download check (port/src/gevr_sha256.c)
    subprocess.run([shutil.which("gcc") or "gcc", "-O1", "-Iport/include", "-Iport/src", "-c", "port/src/gevr_sha256.c", "-o", str(sha256)],
                   cwd=ROOT, check=True)
    args = [shutil.which("g++") or "g++", "-std=c++20", "-O1", "-Wno-unused-function",
            "-DGEVR_PC=1", "-DGEVR_SYNC_TEST=1", "-DGEVR_SYNC_DRIVE=1", '-DGEVR_APP_VERSION="test"',
            "-Iport/pc", "-Iport/include", "port/tests/sync_native.cpp", "port/pc/gevr_sync_core.cpp",
            "port/pc/gevr_sync.cpp", "port/pc/gevr_sync_drive.cpp", "port/pc/gevr_sync_files.cpp",
            "port/pc/pc_http.cpp", "port/pc/pc_files.cpp",
            str(miniz), str(sha256), "-o", str(exe)]
    if os.name == "nt":
        args[1:1] = ["-include", "io.h"]
        args += ["-lwinhttp", "-lbcrypt"]
    else:
        args += ["-lcurl", "-lpthread"]
    subprocess.run(args, cwd=ROOT, check=True)
    return exe


def check(ok, what):
    if not ok:
        raise AssertionError(what)


g = FakeGoogle()
server = ThreadingHTTPServer(("127.0.0.1", 0), handler_for(g))
threading.Thread(target=server.serve_forever, daemon=True).start()
base = "http://127.0.0.1:%d" % server.server_address[1]
g.base = base

with tempfile.TemporaryDirectory(prefix="gevr-sync-drive-") as temp:
    exe = build(temp)
    env = dict(os.environ, GEVR_GOOGLE_CLIENT_ID="test-client", GEVR_GOOGLE_CLIENT_SECRET="test-secret",
               GEVR_GOOGLE_OAUTH_URL=base, GEVR_GOOGLE_API_URL=base)
    env.pop("GEVR_SYNC_DIR", None)
    env["GEVR_SYNC_NO_FILES_WORKER"] = "1"   # the test runs the files passes itself

    def run(*a):
        out = subprocess.run([str(exe), *map(str, a)], env=env, check=True, capture_output=True, text=True, timeout=120).stdout
        return dict(line.split("=", 1) for line in out.splitlines() if "=" in line)

    def ini(folder):
        return dict(l.split("=", 1) for l in (folder / "goldeneye-vr.ini").read_text().splitlines() if "=" in l)

    t = Path(temp)
    a, b = t / "quest", t / "pc"
    a.mkdir()
    b.mkdir()
    (a / "goldeneye-vr.ini").write_text("[VR]\nPadLookSpeed=1.7\nGuest2Name=Den\n")
    (b / "goldeneye-vr.ini").write_text("[VR]\nPadLookSpeed=0.5\n")

    # not linked: nothing reaches Google
    r = run("launch", a, "quest")
    check(r["active"] == "0" and not g.calls, "off until linked")

    # the sign-in: a code shown, Google polled until allowed, the account kept
    r = run("drive-link", a, "quest")
    check(r.get("code") == "GEVR-TEST" and r["url"] == "https://www.google.com/device", "the code and where to enter it")
    check(r["state"] == "5" and r["account"] == "bond@example.com" and r["syncing"] == "0", "linked, syncs from the next start")
    link = (a / ".gevr-sync" / "google.txt").read_text()
    check("refresh=rt" in link and "email=bond@example.com" in link, "the sign-in kept in the save folder")

    # the first launch: the folder (with its README) and this device's record
    r = run("launch", a, "quest")
    check(r["active"] == "1", "syncs once linked")
    folders = [f for f in g.files.values() if f["appProperties"].get("gevr") == "root"]
    readme = [f for f in g.files.values() if f["appProperties"].get("gevr") == "readme"]
    records = {fid: f for fid, f in g.files.items() if f["appProperties"].get("gevr") == "record"}
    check(len(folders) == 1 and folders[0]["name"] == "GoldenEye VR", "one GoldenEye VR folder")
    check(len(readme) == 1 and b"Please don't edit" in readme[0]["data"], "a README beside the records")
    check(len(records) == 1, "one record")
    rid, rec = next(iter(records.items()))
    check(rec["name"].startswith("device-") and rec["appProperties"]["name"] == rec["name"], "the record is tagged")
    check(b"PadLookSpeed\t1.7" in rec["data"] and b"Guest2Name" not in rec["data"], "settings up, the guest seats stay")

    # a second device links and joins: the first one's settings win
    run("drive-link", b, "pc")
    r = run("launch", b, "pc")
    check(ini(b)["PadLookSpeed"] == "1.7", "the second device takes the first one's settings")
    check(len([f for f in g.files.values() if f["appProperties"].get("gevr") == "root"]) == 1, "the folder is made once")

    # a change pushed from the PC reaches the Quest, though the player renamed its record
    (b / "goldeneye-vr.ini").write_text("[VR]\nPadLookSpeed=2.2\n")
    run("push", b, "pc")
    pc_record = [f for f in g.files.values() if f["appProperties"].get("gevr") == "record" and f is not rec][0]
    pc_record["name"] = "renamed by the player.txt"
    run("launch", a, "quest")
    check(ini(a)["PadLookSpeed"] == "2.2", "a pushed change arrives through a renamed record")
    records = [f for f in g.files.values() if f["appProperties"].get("gevr") == "record" and not f["trashed"]]
    check(len(records) == 2, "no duplicate made for a renamed record")

    # the Quest's record trashed: made again at its next launch
    rec["trashed"] = True
    (a / "goldeneye-vr.ini").write_text("[VR]\nPadLookSpeed=3.3\nGuest2Name=Den\n")
    run("launch", a, "quest")
    live = [f for f in g.files.values() if f["appProperties"].get("gevr") == "record" and not f["trashed"]]
    check(len(live) == 2 and any(b"PadLookSpeed\t3.3" in f["data"] for f in live), "a trashed record is made again")
    run("launch", b, "pc")
    check(ini(b)["PadLookSpeed"] == "3.3", "and the other device reads it")

    # access tokens die: the stored refresh token gets a new one
    g.access.clear()
    r = run("launch", b, "pc")
    check(r["active"] == "1", "a dead access token is refreshed")

    # the PC signed out on Google's side: its launch changes nothing and says why
    g.refresh.pop(re.search(r"refresh=(\S+)", (b / ".gevr-sync" / "google.txt").read_text()).group(1))
    before = ini(b)
    r = run("launch", b, "pc")
    check(r["active"] == "0" and ini(b) == before, "a revoked sign-in changes nothing")
    check(not (b / ".gevr-sync" / "google.txt").exists()
          and "Link it again" in (b / ".gevr-sync" / "google-signed-out.txt").read_text(),
          "signed out here too, with the reason kept for the launcher")
    r = run("launch", b, "pc")
    check(r["active"] == "0", "stays off until linked again")
    run("drive-link", b, "pc")
    check(not (b / ".gevr-sync" / "google-signed-out.txt").exists(), "linking again clears the reason")
    r = run("launch", b, "pc")
    check(r["active"] == "1" and ini(b)["PadLookSpeed"] == "3.3", "and syncs again")

    # a slow network: the launch (which the game waits for before its window) gives up
    # within its budget and changes nothing; with Google quick again it syncs
    before = ini(b)
    g.access.clear()   # a token to fetch too, as at most launches
    g.slow = 0.6
    slow_env = dict(env, GEVR_SYNC_LAUNCH_BUDGET_MS="1500")
    started = time.monotonic()
    out = subprocess.run([str(exe), "launch", str(b), "pc"], env=slow_env, check=True, capture_output=True,
                         text=True, timeout=120).stdout
    took = time.monotonic() - started
    g.slow = 0.0
    r = dict(line.split("=", 1) for line in out.splitlines() if "=" in line)
    check(took < 4.0, "a slow store holds the launch about its budget, not a minute: %.1f s" % took)
    check(r["active"] == "0" and ini(b) == before, "and that launch changes nothing")
    r = run("launch", b, "pc")
    check(r["active"] == "1" and ini(b)["PadLookSpeed"] == "3.3", "the next launch syncs")

    # a reply that keeps coming a byte at a time: each read waits less than its own
    # timeout, so only a limit on the whole request holds the launch to its budget
    # (each request's waits capped alone, a token's answer took most of a minute)
    before = ini(b)
    g.access.clear()
    g.trickle = 0.4
    started = time.monotonic()
    out = subprocess.run([str(exe), "launch", str(b), "pc"], env=slow_env, check=True, capture_output=True,
                         text=True, timeout=180).stdout
    took = time.monotonic() - started
    g.trickle = 0.0
    r = dict(line.split("=", 1) for line in out.splitlines() if "=" in line)
    check(took < 4.0, "a trickling store holds the launch about its budget too: %.1f s" % took)
    check(r["active"] == "0" and ini(b) == before, "and that launch changes nothing")
    r = run("launch", b, "pc")
    check(r["active"] == "1" and ini(b)["PadLookSpeed"] == "3.3", "the next launch syncs")

    # unlinking: the file goes, Google is told
    rt = re.search(r"refresh=(\S+)", (a / ".gevr-sync" / "google.txt").read_text()).group(1)
    r = run("drive-unlink", a, "quest")
    check(r["state"] == "1" and not (a / ".gevr-sync" / "google.txt").exists() and rt not in g.revoked,
          "unlinked: forgotten here only (Google isn't told: that would sign the other devices out)")
    r = run("launch", a, "quest")
    check(r["active"] == "0", "off again once unlinked")

    # ---- ROMs and packs through Drive (step 3) ----
    def blobs():
        return {f["appProperties"]["blob"]: f for f in g.files.values() if f["appProperties"].get("gevr") == "blob"}

    rom = os.urandom(5 * 1024 * 1024 + 12345)   # two pieces and a bit
    (a / "ge.z64").write_bytes(rom)
    hd = a / "texture-packs" / "hd"
    (hd / "sub").mkdir(parents=True)
    (hd / "one.png").write_bytes(os.urandom(70000))
    (hd / "sub" / "two.png").write_bytes(os.urandom(3000))
    (hd / "empty.txt").write_bytes(b"")
    run("drive-link", a, "quest")
    run("launch", a, "quest")
    g.pieces = 0
    r = run("files-packs", a, "quest")
    check(r["files"].startswith("2 0 "), "the ROM and the pack go up: " + r["files"])
    check(len(blobs()) == 2 and g.pieces >= 3, "two blobs, the ROM in pieces")
    rom_blob = [k for k in blobs() if k.startswith("r")][0]
    check(blobs()[rom_blob]["data"] == rom and blobs()[rom_blob]["name"] == "ge.z64", "the ROM whole, named for a person")
    r = run("files-packs", a, "quest")
    check(r["files"].startswith("0 0 "), "nothing moves a second time: " + r["files"])

    # the PC (linked again earlier): the ROM comes, the pack only with Big packs too
    r = run("files", b, "pc")
    check((b / "ge.z64").read_bytes() == rom and r["rom"] == "1" and "ge.z64" in r.get("message", ""),
          "the ROM arrives and the launcher hears of it")
    check(not (b / "texture-packs").exists(), "no pack without Big packs too")
    r = run("files-packs", b, "pc")
    check((b / "texture-packs/hd/one.png").read_bytes() == (hd / "one.png").read_bytes()
          and (b / "texture-packs/hd/sub/two.png").read_bytes() == (hd / "sub" / "two.png").read_bytes()
          and (b / "texture-packs/hd/empty.txt").exists(), "the pack arrives whole")
    check(len(blobs()) == 2, "the same content is not uploaded again")

    # a changed ROM on the Quest: the PC has the old one, so the new one waits for its next launch
    rom2 = os.urandom(300000)
    (a / "ge.z64").write_bytes(rom2)
    r = run("files", a, "quest")
    check(r["files"].startswith("1 0 "), "the change goes up: " + r["files"])
    check(rom_blob not in blobs(), "the blob it replaced is removed")
    r = run("files", b, "pc")
    check(r["files"].split()[3] == "1" and (b / "ge.z64").read_bytes() == rom, "in use here: it waits")
    run("launch", b, "pc")
    check((b / "ge.z64").read_bytes() == rom2, "in place at the next launch")
    r = run("files", b, "pc")
    check(r["files"].startswith("0 0 "), "and in step after: " + r["files"])

    # already here stays: a new device with its own ge.z64 keeps it
    c = t / "tv"
    c.mkdir()
    (c / "goldeneye-vr.ini").write_text("[VR]\n")
    mine = os.urandom(1000)
    (c / "ge.z64").write_bytes(mine)
    (c / ".gevr-sync").mkdir()
    shutil.copy(a / ".gevr-sync" / "google.txt", c / ".gevr-sync" / "google.txt")
    run("launch", c, "tv")
    r = run("files", c, "tv")
    check((c / "ge.z64").read_bytes() == mine and r["files"].startswith("0 0 "), "a ROM already here stays")

    # the Quest's layout: ROMs in files/data (its game folder); the PC's beside the save folder
    qd = t / "quest2"
    (qd / "data").mkdir(parents=True)
    (qd / "data" / "goldeneye-vr.ini").write_text("[VR]\n")
    (qd / ".gevr-sync").mkdir()
    shutil.copy(a / ".gevr-sync" / "google.txt", qd / ".gevr-sync" / "google.txt")
    qenv = dict(env, GEVR_SYNC_GAME_DIR=str(qd / "data"))

    def qrun(*a_):
        out = subprocess.run([str(exe), *map(str, a_)], env=qenv, check=True, capture_output=True, text=True, timeout=120).stdout
        return dict(line.split("=", 1) for line in out.splitlines() if "=" in line)

    qrun("launch", qd, "quest")
    r = qrun("files", qd, "quest")
    check((qd / "data" / "ge.z64").read_bytes() == rom2 and not (qd / "ge.z64").exists(),
          "a PC's ROM lands in the Quest's files/data")
    r = qrun("files", qd, "quest")
    check(r["files"].startswith("0 0 "), "and is in step there (no second copy): " + r["files"])

    # a download cut short never goes in place
    g.truncate = True
    (qd / "data" / "ge.z64").unlink()
    r = qrun("files", qd, "quest")
    g.truncate = False
    check(not (qd / "data" / "ge.z64").exists() and "incomplete" in r["files"], "a short download is refused: " + r["files"])
    r = qrun("files", qd, "quest")
    check((qd / "data" / "ge.z64").read_bytes() == rom2, "and the next pass gets it whole")

    # ---- a quit mid-step (the app closed, a crash, a flat battery): put right at the next launch ----
    st = qd / ".gevr-sync"
    (st / "work").mkdir(exist_ok=True)
    (st / "work" / "rdeadbeef.bin").write_bytes(os.urandom(70000))           # a partial download
    (st / "ready" / "pdeadbeef" / "item" / "sub").mkdir(parents=True)      # a pack half unpacked, no descriptor
    (st / "ready" / "pdeadbeef" / "item" / "sub" / "x.png").write_bytes(b"x")
    os.replace(qd / "data" / "ge.z64", qd / "data" / "ge.z64.sync-old")    # an install cut between its renames
    (qd / "texture-packs" / "hd").mkdir(parents=True, exist_ok=True)
    (qd / "texture-packs" / "hd" / "a.png").write_bytes(b"new")
    (qd / "texture-packs" / "hd.sync-old").mkdir(exist_ok=True)             # the old copy of an installed pack
    (qd / "texture-packs" / "hd.sync-old" / "a.png").write_bytes(b"old")
    qrun("launch", qd, "quest")
    check(not list((st / "work").iterdir()), "partial downloads gone")
    check(not (st / "ready" / "pdeadbeef").exists(), "a half-unpacked pack gone")
    check((qd / "data" / "ge.z64").read_bytes() == rom2 and not (qd / "data" / "ge.z64.sync-old").exists(),
          "the ROM back where the launcher looks")
    check((qd / "texture-packs" / "hd" / "a.png").read_bytes() == b"new" and not (qd / "texture-packs" / "hd.sync-old").exists(),
          "the installed pack kept, its old copy gone")
    r = qrun("files", qd, "quest")
    check(r["files"].startswith("0 0 "), "and in step after: " + r["files"])
    shutil.rmtree(qd / "texture-packs")

    # ---- a level loaded: the worker starts nothing (here: a pass is held at once) ----
    (a / "gf.z64").write_bytes(os.urandom(5000))
    benv = dict(env, GEVR_SYNC_TEST_BUSY="1")
    out = subprocess.run([str(exe), "files", str(a), "quest"], env=benv, check=True, capture_output=True, text=True, timeout=120).stdout
    held = dict(line.split("=", 1) for line in out.splitlines() if "=" in line)
    check(held["files"].startswith("0 0 0 0 held"), "nothing moves while a level is loaded: " + held["files"])
    r = run("files", a, "quest")
    check(r["files"].startswith("1 0 "), "and it moves once the level is over: " + r["files"])

    # ---- a ROM in data/, which the game loads too (gevr_romload.c: $B, then $B/data) ----
    (b / "data").mkdir(exist_ok=True)
    mario = os.urandom(6000)
    (b / "data" / "mario.z64").write_bytes(mario)
    r = run("files", b, "pc")
    check(r["files"].split()[1] == "0" and any(f["name"] == "mario.z64" and f["data"] == mario for f in blobs().values()),
          "a ROM in data/ goes up whole, by its name: " + r["files"])
    run("files", a, "quest")
    check((a / "mario.z64").read_bytes() == mario, "and arrives in the other device's game folder")
    r = run("files", b, "pc")
    check(r["files"].startswith("0 0 ") and not (b / "mario.z64").exists(),
          "in step from data/, no second copy beside it: " + r["files"])
    (b / "gf.z64").write_bytes((b / "gf.z64").read_bytes())    # the same name in both: the one the game loads counts
    (b / "data" / "gf.z64").write_bytes(os.urandom(700))
    r = run("files", b, "pc")
    check(r["files"].startswith("0 0 "), "a copy in data/ behind the loaded one changes nothing: " + r["files"])
    shutil.rmtree(b / "data")

    # ---- the save check at START: another device saved while this one sat in the launcher ----
    def progress_save(level):
        b = bytearray(2048)
        b[32 + 20] = level
        return bytes(b)

    def savecheck(folder, kind, choice, between, extra_env=None):
        e = dict(env, GEVR_SYNC_SAVECHECK_AGE_MS="0", **(extra_env or {}))
        proc = subprocess.Popen([str(exe), "savecheck", str(folder), kind, choice], env=e, stdout=subprocess.PIPE, text=True)
        first = proc.stdout.readline()
        check(first.startswith("launched"), "the check's launch")
        between()
        (folder / "go").write_text("")
        out = proc.communicate(timeout=120)[0]
        (folder / "go").unlink()
        return dict(line.split("=", 1) for line in out.splitlines() if "=" in line)

    run("name", c, "tv", "Den")
    (b / "eeprom.bin").write_bytes(progress_save(1))
    run("launch", b, "pc")
    run("launch", c, "tv")
    check((c / "eeprom.bin").read_bytes() == progress_save(1), "both start on the same save")

    def tv_plays_on():   # Den saves a newer game while the PC sits in its launcher
        (c / "eeprom.bin").write_bytes(progress_save(2))
        run("push", c, "tv")

    before = len(list(b.glob("eeprom.bin.before-sync-*")))
    r = savecheck(b, "pc", "use", tv_plays_on)
    check(r["needed"] == "1" and r["state"] == "2" and r["from"] == "Den" and r["when"], "the newer save is offered: " + str(r))
    check((b / "eeprom.bin").read_bytes() == progress_save(2), "Use it: in place before the game reads it")
    check(len(list(b.glob("eeprom.bin.before-sync-*"))) == before + 1, "this device's kept aside")
    r = run("launch", b, "pc")
    check("message" not in r and (b / "eeprom.bin").read_bytes() == progress_save(2), "and in step at the next launch")

    # nothing newer: straight in
    r = savecheck(b, "pc", "use", lambda: None)
    check(r["state"] == "3", "nothing newer: no question: " + str(r))

    # can't check (the store doesn't answer): said so
    def google_down():
        g.down = True
    r = savecheck(b, "pc", "use", google_down)
    g.down = False
    check(r["state"] == "4", "no answer: Play anyway or Try again: " + str(r))

    # the launch's own check was recent: no check at START
    (b / "go").write_text("")
    out = subprocess.run([str(exe), "savecheck", str(b), "pc", "keep"], env=env, check=True, capture_output=True,
                         text=True, timeout=120).stdout
    (b / "go").unlink()
    check("needed=0" in out, "a launch that just read the saves doesn't ask again at START")

    # ---- step 4: the device's name in its record, a save set aside used again ----
    r = run("name", c, "tv", "Den")
    check(r["name"] == "Den", "the name kept")
    check(any(b"name\tDen" in f["data"] for f in g.files.values() if f["appProperties"].get("gevr") == "record"),
          "and carried in the record")
    (c / "eeprom.bin").write_bytes(b"\0" * 2048)
    (c / "eeprom.bin.before-sync-20261124-100000").write_bytes(b"\0" * 2048)   # blank: not offered
    (c / "eeprom.bin.before-sync-20261124-110000").write_bytes(b"\0" * 10)     # cut short: not offered
    aside = "eeprom.bin.before-sync-20261125-201400"
    kept = bytearray(2048)
    kept[32 + 20] = 7
    (c / aside).write_bytes(bytes(kept))
    r = run("aside", c, "tv", aside)
    check(r.get("aside") == aside and r.get("chosen") == aside, "listed (only the one worth using) and chosen")
    r = run("launch", c, "tv")
    check((c / "eeprom.bin").read_bytes() == bytes(kept) and not (c / aside).exists(), "used again at the next start")
    check("message" in r and "save you chose" in r["message"], "and said so")

    # ---- the same through a folder store (GEVR_SYNC_DIR) ----
    store = t / "folder-store"
    store.mkdir()
    fenv = dict(env)
    for k in ("GEVR_GOOGLE_CLIENT_ID", "GEVR_GOOGLE_CLIENT_SECRET"):
        fenv.pop(k, None)
    fenv["GEVR_SYNC_DIR"] = str(store)
    x, y = t / "fx", t / "fy"
    for d in (x, y):
        d.mkdir()
        (d / "goldeneye-vr.ini").write_text("[VR]\n")
    (x / "gf.z64").write_bytes(os.urandom(4096))

    def frun(*a_):
        out = subprocess.run([str(exe), *map(str, a_)], env=fenv, check=True, capture_output=True, text=True, timeout=120).stdout
        return dict(line.split("=", 1) for line in out.splitlines() if "=" in line)

    frun("launch", x, "pc")
    frun("files", x, "pc")
    frun("launch", y, "quest")
    frun("files", y, "quest")
    check((y / "gf.z64").read_bytes() == (x / "gf.z64").read_bytes(), "a ROM through a folder")
    check(len([n for n in os.listdir(store) if n.startswith("blob-")]) == 1, "one blob in the folder")

server.shutdown()
print("sync drive: ok")
