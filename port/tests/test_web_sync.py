"""The cross-platform sync (Google Drive) in the browser game: two browsers, one account.

Step 7 of docs/in-game-launcher.md (owner, 2026-12-03: every platform has the same
features). The web build runs the PC's sync (port/pc/gevr_sync*.cpp) over the browser's
HTTP (port/web/web_http.cpp), on threads: its launch on one the page waits for
(port/src/main.c). Google's sign-in and Drive answer a page with CORS, and hide Location
from it: the resumable upload's address is made from X-GUploader-UploadID.

tools/webtest/sync_test.mjs plays it in headless Chrome against fake_google.py on
127.0.0.1, here with CORS as Google's (its preflights, its exposed headers, Location
hidden):
  a. device A, signed in, PlayerName=Web Agent A: its launch syncs as a browser, its
     record and its ROM go up (pieces by the made address);
  b. device B, signed in, no name: A's name is its own when the game starts;
  c. B loaded again: the name was kept (IndexedDB).
Here, after: A's ROM on Drive is the ROM, byte for byte.

GEVR_WEB_BUILD_DIR names a built web folder (tools/build_web.ps1); the ROM is
GEVR_GE_ROM or the main checkout's "007 - GoldenEye.z64"; Chrome is GEVR_CHROME. About
three minutes.
"""
from http.server import ThreadingHTTPServer
from pathlib import Path
from urllib.parse import urlparse, parse_qs
import json
import os
import shutil
import subprocess
import sys
import threading
import time

ROOT = Path(__file__).resolve().parents[2]
WEBTEST = ROOT / "tools" / "webtest"
sys.path.insert(0, str(Path(__file__).resolve().parent))
from fake_google import FakeGoogle, handler_for  # noqa: E402


def cors_handler(g):
    """fake_google's handler as Google answers a page: CORS on everything, Location sent
    but not exposed (only X-GUploader-UploadID and Range are), and a piece put to the
    address made from the upload id"""
    base = handler_for(g)

    class H(base):
        # GET /__slow?ms=N: every request after waits N ms first (a slow Drive, step d)
        def slow(self):
            if g.slow_ms:
                time.sleep(g.slow_ms / 1000.0)

        def do_POST(self):
            self.slow()
            super().do_POST()

        def do_DELETE(self):
            self.slow()
            super().do_DELETE()

        def do_PATCH(self):
            self.slow()
            super().do_PATCH()

        def send_header(self, name, value):
            super().send_header(name, value)
            if name == "Location" and "/upload/session/" in value:
                super().send_header("X-GUploader-UploadID", value.rsplit("/", 1)[1])

        def end_headers(self):
            super().send_header("Access-Control-Allow-Origin", self.headers.get("Origin") or "*")
            super().send_header("Access-Control-Expose-Headers", "X-GUploader-UploadID, Range")
            super().end_headers()

        def do_OPTIONS(self):
            self.send_response(200)
            self.send_header("Access-Control-Allow-Methods", "DELETE,GET,HEAD,OPTIONS,PATCH,POST,PUT")
            self.send_header("Access-Control-Allow-Headers", self.headers.get("Access-Control-Request-Headers") or "")
            self.send_header("Access-Control-Max-Age", "3600")
            self.send_header("Content-Length", "0")
            self.end_headers()

        def do_PUT(self):
            self.slow()
            u = urlparse(self.path)
            sid = parse_qs(u.query).get("upload_id", [""])[0]
            if u.path == "/upload/drive/v3/files" and sid:
                with g.lock:
                    g.upload_ids += 1
                self.path = "/upload/session/" + sid
            super().do_PUT()

        def do_GET(self):
            if self.path.startswith("/__slow"):
                g.slow_ms = int(parse_qs(urlparse(self.path).query).get("ms", ["0"])[0])
                self.send_response(200)
                self.send_header("Content-Length", "0")
                self.end_headers()
                return
            if self.path != "/__state":
                self.slow()
            if self.path == "/__state":   # the test's look at Drive
                with g.lock:
                    files = [{"name": f["name"], "role": f["appProperties"].get("gevr", ""), "size": len(f["data"]),
                              "text": f["data"].decode("utf-8", "replace") if len(f["data"]) < 65536 else None}
                             for f in g.files.values() if not f["trashed"]]
                    state = {"files": files, "pieces": g.pieces, "uploadIds": g.upload_ids}
                body = json.dumps(state).encode()
                self.send_response(200)
                self.send_header("Content-Type", "application/json")
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)
                return
            super().do_GET()
    return H


def main():
    build = os.environ.get("GEVR_WEB_BUILD_DIR")
    if not build or not shutil.which("node"):
        print("SKIP: set GEVR_WEB_BUILD_DIR to a built web folder (and have node) to sync the browser game")
        return 0
    rom = os.environ.get("GEVR_GE_ROM")
    if not rom:
        main_checkout = Path(subprocess.check_output(["git", "rev-parse", "--path-format=absolute", "--git-common-dir"],
                                                     cwd=ROOT, text=True).strip()).parent
        rom = str(main_checkout / "007 - GoldenEye.z64")
    if not (WEBTEST / "node_modules" / "puppeteer-core").exists():
        subprocess.check_call("npm install --no-audit --no-fund --silent", cwd=WEBTEST, shell=True)

    g = FakeGoogle()
    g.upload_ids = 0
    g.slow_ms = 0
    for rt in ("rt-web-a", "rt-web-b", "rt-web-c"):   # the browsers' sign-ins (their google.txt)
        g.refresh[rt] = 0
    server = ThreadingHTTPServer(("127.0.0.1", 0), cors_handler(g))
    g.base = "http://127.0.0.1:%d" % server.server_address[1]
    threading.Thread(target=server.serve_forever, daemon=True).start()
    try:
        rc = subprocess.call(["node", str(WEBTEST / "sync_test.mjs"), build, rom, g.base], cwd=ROOT)
        want = Path(rom).read_bytes()
        with g.lock:
            whole = [f for f in g.files.values() if len(f["data"]) == len(want)]
        same = any(f["data"] == want for f in whole)
        print(("PASS" if same else "FAIL") + " A's ROM on Drive is the ROM, byte for byte")
        return rc or (0 if same else 1)
    finally:
        server.shutdown()


if __name__ == "__main__":
    sys.exit(main())
