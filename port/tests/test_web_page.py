"""The browser page is the ROM and PLAY; a ?join= or ?watch= link's code goes to the game.

Decision 6 (docs/in-game-launcher.md): the page lost its lobby list, code box,
Quick Play, Join and Spectate, which the game's Online folder has on every platform.
tools/webtest/page_test.mjs serves a built web game, opens it in headless Chrome and
checks:
  a. the card has the ROM box and PLAY only;
  b. ?join=CODE: PLAY names the game (the code cleaned), waits for a ROM, then starts
     the game, which joins that code itself ("online: join CODE");
  c. ?watch=CODE with the ROM kept: PLAY is ready at once and the game watches it;
  d. no code: PLAY, and the game joins nothing.

GEVR_WEB_BUILD_DIR names a built web folder (tools/build_web.ps1); the ROM is
GEVR_GE_ROM or the main checkout's "007 - GoldenEye.z64"; Chrome is GEVR_CHROME or its
usual Windows place. Node fetches puppeteer-core into tools/webtest the first time.
About two minutes.
"""
import os
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
WEBTEST = ROOT / "tools" / "webtest"


def main():
    build = os.environ.get("GEVR_WEB_BUILD_DIR")
    if not build or not shutil.which("node"):
        print("SKIP: set GEVR_WEB_BUILD_DIR to a built web folder (and have node) to check the browser page")
        return 0
    rom = os.environ.get("GEVR_GE_ROM")
    if not rom:
        main_checkout = Path(subprocess.check_output(["git", "rev-parse", "--path-format=absolute", "--git-common-dir"],
                                                     cwd=ROOT, text=True).strip()).parent
        rom = str(main_checkout / "007 - GoldenEye.z64")
    if not (WEBTEST / "node_modules" / "puppeteer-core").exists():
        subprocess.check_call("npm install --no-audit --no-fund --silent", cwd=WEBTEST, shell=True)
    return subprocess.call(["node", str(WEBTEST / "page_test.mjs"), build, rom], cwd=ROOT)


if __name__ == "__main__":
    sys.exit(main())
