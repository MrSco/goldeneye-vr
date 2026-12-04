"""The suite runner (tools/gevr_run_tests.py) gives each test its own temp folder and
deletes it when the test passes.

25 tests made a run folder with mkdtemp and never deleted it: on 2026-12-04 the
system's temp held 934 gevr-* folders, 201 GB, and the suite died with "No space left
on device". The runner now points TEMP/TMP/TMPDIR at a folder of the test's own
(run_env) and removes it on a pass (remove_run_folder), so a test that forgets
cleans up anyway.

  a. run_env: the test's temp variables are its folder; GEVR_TEST_CACHE is the
     system's temp (test_multiplayer's Steam Audio download is kept between runs),
     and the rest of the environment is passed through;
  b. remove_run_folder deletes nested folders, files and a read-only file;
  c. a junction (Windows) or symlink in the folder goes as a link, and what it points
     at is left whole: test_death_texture_memory and the Bean tests link the real
     XBLA files and HD pack in, and a delete that followed them would empty them;
  d. test_multiplayer reads its cache from GEVR_TEST_CACHE.
"""
import os
import stat
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import gevr_run_tests as runner  # noqa: E402

failures = []


def check(name, ok, detail=""):
    print(("ok   " if ok else "FAIL ") + name + (f": {detail}" if detail and not ok else ""))
    if not ok:
        failures.append(name)


def link_dir(link, target):
    """a junction on Windows (what the tests make), else a symlink"""
    if os.name == "nt":
        subprocess.run(["cmd", "/c", "mklink", "/J", str(link), str(target)], check=True,
                       stdout=subprocess.DEVNULL)
    else:
        os.symlink(target, link, target_is_directory=True)


with tempfile.TemporaryDirectory(prefix="gevr-tempdir-test-") as scratch:
    scratch = Path(scratch)

    # a
    env = runner.run_env({"PATH": "x", "GEVR_GE_ROM": "rom"}, scratch / "run")
    check("a. TEMP, TMP and TMPDIR are the test's folder",
          all(env.get(k) == str(scratch / "run") for k in ("TEMP", "TMP", "TMPDIR")), env)
    check("a. GEVR_TEST_CACHE is the system's temp", env.get("GEVR_TEST_CACHE") == runner.SYSTEM_TEMP,
          env.get("GEVR_TEST_CACHE"))
    check("a. the rest passes through", env["PATH"] == "x" and env["GEVR_GE_ROM"] == "rom", env)

    # the assets a test links in
    assets = scratch / "assets"
    (assets / "deep").mkdir(parents=True)
    (assets / "deep" / "texture.png").write_bytes(b"png")
    (assets / "top.bin").write_bytes(b"bin")

    run = scratch / "run"
    (run / "case" / "texture-packs" / "ge007-bean").mkdir(parents=True)
    (run / "case" / "shots").mkdir(parents=True)
    (run / "case" / "shots" / "a.bmp").write_bytes(b"bmp")
    (run / "case" / "gevr.log").write_text("log")
    readonly = run / "case" / "readonly.txt"
    readonly.write_text("ro")
    os.chmod(readonly, stat.S_IREAD)
    link_dir(run / "case" / "texture-packs" / "ge007-bean" / "files", assets)
    link_dir(run / "hd", assets / "deep")

    left = runner.remove_run_folder(run)
    # b
    check("b. the run folder is gone", not run.exists() and not left, left)
    # c
    def has(path, data):
        return path.is_file() and path.read_bytes() == data

    check("c. a linked folder's files are left whole",
          has(assets / "top.bin", b"bin") and has(assets / "deep" / "texture.png", b"png"),
          sorted(str(p) for p in assets.rglob("*")))

# d
source = (ROOT / "port/tests/test_multiplayer.py").read_text(encoding="utf-8")
check("d. test_multiplayer caches in GEVR_TEST_CACHE", 'os.environ.get("GEVR_TEST_CACHE")' in source)

if failures:
    print("FAIL: " + ", ".join(failures))
    sys.exit(1)
print("PASS: each test's own temp folder, deleted on a pass without following the asset links")
