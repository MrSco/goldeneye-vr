"""A stand-in for Google's sign-in (oauth2.googleapis.com) and Drive API (www.googleapis.com)
on 127.0.0.1, for the cross-platform sync's tests: test_sync_drive.py (the sync's code on
its own) and test_web_sync.py (the browser game, with CORS added there).

    g = FakeGoogle()
    server = ThreadingHTTPServer(("127.0.0.1", 0), handler_for(g))
    g.base = "http://127.0.0.1:%d" % server.server_address[1]
"""
from http.server import BaseHTTPRequestHandler
from urllib.parse import urlparse, parse_qs
import itertools
import json
import re
import threading
import time


class FakeGoogle:
    def __init__(self):
        self.truncate = False     # downloads cut short (a dropped connection)
        self.down = False         # Drive's listing answers 503 (an outage)
        self.slow = 0.0           # seconds before each answer (a slow network)
        self.trickle = 0.0        # seconds between an answer's bytes (a reply that keeps coming, slowly)
        self.sessions = {}        # resumable upload id -> dict(meta, total, data)
        self.pieces = 0
        self.files = {}           # id -> dict(name, mimeType, parents, appProperties, data, trashed, created, modified)
        self.ids = itertools.count(1)
        self.clock = itertools.count(1)
        self.pending = {}         # device_code -> polls left before it is allowed
        self.refresh = {}         # refresh token -> access token generation
        self.access = set()
        self.revoked = []
        self.lock = threading.Lock()
        self.calls = []
        self.base = ""            # where it answers, http://127.0.0.1:port (the resumable upload's Location)

    def new_id(self):
        return "f%d" % next(self.ids)


def handler_for(g):
    class H(BaseHTTPRequestHandler):
        def log_message(self, *a):
            pass

        def reply(self, code, obj=None, raw=None):
            if g.slow:
                time.sleep(g.slow)
            body = raw if raw is not None else json.dumps(obj or {}).encode()
            self.send_response(code)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            if not g.trickle:
                self.wfile.write(body)
                return
            try:
                for i in range(len(body)):
                    self.wfile.write(body[i:i + 1])
                    self.wfile.flush()
                    time.sleep(g.trickle)
            except OSError:
                pass   # the client gave up on it

        def body(self):
            n = int(self.headers.get("Content-Length") or 0)
            return self.rfile.read(n) if n else b""

        def authed(self):
            a = self.headers.get("Authorization", "")
            ok = a.startswith("Bearer ") and a[7:] in g.access
            if not ok:
                self.reply(401, {"error": {"message": "Invalid Credentials"}})
            return ok

        def do_POST(self):
            u = urlparse(self.path)
            with g.lock:
                g.calls.append(("POST", u.path))
                if u.path == "/device/code":
                    f = parse_qs(self.body().decode())
                    if f.get("scope") != ["https://www.googleapis.com/auth/drive.file"]:
                        return self.reply(400, {"error": "invalid_scope"})
                    code = "dc%d" % next(g.ids)
                    g.pending[code] = 2
                    return self.reply(200, {"device_code": code, "user_code": "GEVR-TEST",
                                            "verification_url": "https://www.google.com/device",
                                            "expires_in": 60, "interval": 1})
                if u.path == "/token":
                    f = {k: v[0] for k, v in parse_qs(self.body().decode()).items()}
                    if f.get("client_secret") != "test-secret":
                        return self.reply(401, {"error": "invalid_client"})
                    if f.get("grant_type") == "urn:ietf:params:oauth:grant-type:device_code":
                        left = g.pending.get(f.get("device_code"))
                        if left is None:
                            return self.reply(400, {"error": "expired_token"})
                        if left > 0:
                            g.pending[f["device_code"]] = left - 1
                            return self.reply(428, {"error": "authorization_pending"})
                        rt = "rt%d" % next(g.ids)
                        at = "at%d" % next(g.ids)
                        g.refresh[rt] = 0
                        g.access.add(at)
                        return self.reply(200, {"access_token": at, "expires_in": 3599, "refresh_token": rt})
                    if f.get("grant_type") == "refresh_token":
                        if f.get("refresh_token") not in g.refresh:
                            return self.reply(400, {"error": "invalid_grant"})
                        at = "at%d" % next(g.ids)
                        g.access.add(at)
                        return self.reply(200, {"access_token": at, "expires_in": 3599})
                    return self.reply(400, {"error": "unsupported_grant_type"})
                if u.path == "/revoke":
                    tok = parse_qs(self.body().decode()).get("token", [""])[0]
                    g.revoked.append(tok)
                    g.refresh.pop(tok, None)
                    return self.reply(200, {})
                if not self.authed():
                    return
                if u.path == "/drive/v3/files":
                    meta = json.loads(self.body())
                    fid = g.new_id()
                    g.files[fid] = dict(name=meta["name"], mimeType=meta.get("mimeType"), parents=meta.get("parents", []),
                                        appProperties=meta.get("appProperties", {}), data=b"", trashed=False,
                                        created=next(g.clock), modified=next(g.clock))
                    return self.reply(200, {"id": fid})
                if u.path == "/upload/drive/v3/files" and parse_qs(u.query).get("uploadType") == ["resumable"]:
                    sid = "s%d" % next(g.ids)
                    g.sessions[sid] = dict(meta=json.loads(self.body()), data=bytearray(),
                                           total=int(self.headers.get("X-Upload-Content-Length")))
                    self.send_response(200)
                    self.send_header("Location", g.base + "/upload/session/" + sid)
                    self.send_header("Content-Length", "0")
                    self.end_headers()
                    return
                if u.path == "/upload/drive/v3/files":
                    ctype = self.headers.get("Content-Type", "")
                    boundary = re.search(r"boundary=(\S+)", ctype).group(1).encode()
                    parts = self.body().split(b"--" + boundary)
                    meta = json.loads(parts[1].split(b"\r\n\r\n", 1)[1].rsplit(b"\r\n", 1)[0])
                    data = parts[2].split(b"\r\n\r\n", 1)[1].rsplit(b"\r\n", 1)[0]
                    fid = g.new_id()
                    g.files[fid] = dict(name=meta["name"], mimeType=meta.get("mimeType"), parents=meta.get("parents", []),
                                        appProperties=meta.get("appProperties", {}), data=data, trashed=False,
                                        created=next(g.clock), modified=next(g.clock))
                    return self.reply(200, {"id": fid})
            self.reply(404, {"error": {"message": "no " + u.path}})

        def do_PUT(self):
            u = urlparse(self.path)
            with g.lock:
                g.calls.append(("PUT", u.path))
                if not self.authed():
                    return
                m = re.fullmatch(r"/upload/session/(\w+)", u.path)
                if not m or m.group(1) not in g.sessions:
                    return self.reply(404, {"error": {"message": "no such upload"}})
                sess = g.sessions[m.group(1)]
                rng = re.fullmatch(r"bytes (\d+)-(\d+)/(\d+)", self.headers.get("Content-Range", ""))
                body = self.body()
                if not rng or int(rng.group(1)) != len(sess["data"]) or int(rng.group(2)) - int(rng.group(1)) + 1 != len(body):
                    return self.reply(400, {"error": {"message": "bad range"}})
                if len(body) % (256 * 1024) and int(rng.group(2)) + 1 != sess["total"]:
                    return self.reply(400, {"error": {"message": "a piece not a multiple of 256 KiB"}})
                sess["data"] += body
                g.pieces += 1
                if len(sess["data"]) < sess["total"]:
                    self.send_response(308)
                    self.send_header("Range", "bytes=0-%d" % (len(sess["data"]) - 1))
                    self.send_header("Content-Length", "0")
                    self.end_headers()
                    return
                meta = sess["meta"]
                fid = g.new_id()
                g.files[fid] = dict(name=meta["name"], mimeType="application/octet-stream", parents=meta.get("parents", []),
                                    appProperties=meta.get("appProperties", {}), data=bytes(sess["data"]), trashed=False,
                                    created=next(g.clock), modified=next(g.clock))
                del g.sessions[m.group(1)]
                return self.reply(200, {"id": fid})

        def do_DELETE(self):
            u = urlparse(self.path)
            with g.lock:
                g.calls.append(("DELETE", u.path))
                if not self.authed():
                    return
                m = re.fullmatch(r"/drive/v3/files/(\w+)", u.path)
                if m and m.group(1) in g.files:
                    del g.files[m.group(1)]
                    self.send_response(204)
                    self.send_header("Content-Length", "0")
                    self.end_headers()
                    return
            self.reply(404, {"error": {"message": "File not found"}})

        def do_PATCH(self):
            u = urlparse(self.path)
            with g.lock:
                g.calls.append(("PATCH", u.path))
                if not self.authed():
                    return
                m = re.fullmatch(r"/upload/drive/v3/files/(\w+)", u.path)
                if m and m.group(1) in g.files and not g.files[m.group(1)]["trashed"]:
                    g.files[m.group(1)]["data"] = self.body()
                    g.files[m.group(1)]["modified"] = next(g.clock)
                    return self.reply(200, {"id": m.group(1)})
            self.reply(404, {"error": {"message": "File not found"}})

        def do_GET(self):
            u = urlparse(self.path)
            qs = parse_qs(u.query)
            with g.lock:
                g.calls.append(("GET", u.path))
                if not self.authed():
                    return
                if u.path == "/drive/v3/about":
                    return self.reply(200, {"user": {"emailAddress": "bond@example.com"}})
                if u.path == "/drive/v3/files" and g.down:
                    return self.reply(503, {"error": {"message": "Service unavailable"}})
                if u.path == "/drive/v3/files":
                    q = qs.get("q", [""])[0]
                    role = re.search(r"value='(\w+)'", q).group(1)
                    hits = [(fid, f) for fid, f in g.files.items()
                            if f["appProperties"].get("gevr") == role and not f["trashed"]]
                    key = "created" if "createdTime" in qs.get("orderBy", [""])[0] else "modified"
                    hits.sort(key=lambda h: h[1][key], reverse=(key == "modified"))
                    return self.reply(200, {"files": [{"id": fid, "name": f["name"], "appProperties": f["appProperties"],
                                                       "size": str(len(f["data"]))} for fid, f in hits]})
                m = re.fullmatch(r"/drive/v3/files/(\w+)", u.path)
                if m and qs.get("alt") == ["media"] and m.group(1) in g.files:
                    data = g.files[m.group(1)]["data"]
                    return self.reply(200, raw=data[:len(data) // 2] if g.truncate else data)
            self.reply(404, {"error": {"message": "no " + u.path}})
    return H
