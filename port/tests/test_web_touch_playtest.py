"""The browser build played by touch on a phone, Safari's build included.

tools/webtest/touch_playtest.mjs serves a built web game, opens it in headless
Chrome as a phone held sideways and plays the front end by touch: the game's
touch controls show from the start, taps get through the intro (a finger put down
on the logo and lifted once the logo has gone on to the file select by itself chooses
nothing there: a tap chooses on its own screen), a drag over a
folder only moves the crosshair, a tap on a folder opens it, the Online folder's
code box types by the phone's keyboard, and Practice plays against bots, its stage
loaded once (a loading screen's wait once restarted it forever). It runs twice:
the 32-bit-memory build Safari gets (gevr-compat) and the wasm64 one.

GEVR_WEB_BUILD_DIR names a built web folder (tools/build_web.ps1); the ROM is
GEVR_GE_ROM or the main checkout's "007 - GoldenEye.z64"; Chrome is GEVR_CHROME
or its usual Windows place. Node fetches puppeteer-core into tools/webtest the
first time. About two minutes a run.

A third run holds the phone upright (--portrait): the page turns the game sideways
rather than asking for the phone to be turned (GE32's way), so the same touches play
through the turned stage, and a notch's safe area pads the stage on its turned side.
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
        print("SKIP: set GEVR_WEB_BUILD_DIR to a built web folder (and have node) to play the browser build by touch")
        return 0
    rom = os.environ.get("GEVR_GE_ROM")
    if not rom:
        main_checkout = Path(subprocess.check_output(["git", "rev-parse", "--path-format=absolute", "--git-common-dir"],
                                                     cwd=ROOT, text=True).strip()).parent
        rom = str(main_checkout / "007 - GoldenEye.z64")
    if not (WEBTEST / "node_modules" / "puppeteer-core").exists():
        subprocess.check_call("npm install --no-audit --no-fund --silent", cwd=WEBTEST, shell=True)
    failed = 0
    for extra in ([], ["--wasm64"], ["--portrait"]):
        print("== touch play test", {"--wasm64": "wasm64", "--portrait": "compat, upright"}.get(extra[0] if extra else "", "compat (Safari's build)"), flush=True)
        failed += subprocess.call(["node", str(WEBTEST / "touch_playtest.mjs"), build, rom] + extra, cwd=ROOT) != 0
    return failed


if __name__ == "__main__":
    sys.exit(main())
