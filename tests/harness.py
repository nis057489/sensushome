"""harness.py - the real service (the PC build) against a folder that stands in for the unit, and a stand-in for Home Assistant"""
import atexit
import json
import mmap
import os
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time
import urllib.error
import urllib.parse
import urllib.request
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SVC = os.path.join(HERE, "build", "host", "homesvc.exe")
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "tests"))
failed, count = [], 0


def check(name, ok, detail=""):
    global count
    count += 1
    if not ok:
        failed.append(name)
    print("%s  %s%s" % ("ok  " if ok else "FAIL", name, "" if ok else "  -> %s" % (str(detail)[:600],)), flush=True)
    return ok


def finish():
    print("%d checks, %d failed%s" % (count, len(failed), ": " + "; ".join(failed) if failed else ""), flush=True)
    os._exit(1 if failed else 0)


TOKEN = "eyJhbGciOiJIUzI1NiIsInR5cCI6IkpXVCJ9." + "Q2FyVG9rZW4x" * 11 + "." + "c2lnbmF0dXJl-_" * 3


class House:
    """plays Home Assistant: its REST API as its documentation gives it"""

    def __init__(self):
        me = self
        self.asked, self.calls, self.token, self.up, self.fail, self.extra = [], [], TOKEN, True, {}, ""
        self.things = {}
        for i, n, s, c in (("cover.garage_door", "Garage Door", "closed", "garage"), ("light.hall", "Hall", "off", None), ("lock.front", "Front Door", "locked", None), ("scene.evening", "Evening", "unknown", None),
                           ("switch.pump", "Pump", "on", None), ("script.arrive", "Arrive", "off", None), ("sensor.temperature", "Temperature", "21", None), ("cover.gate", "Gate {[\"}", "open", "gate")):
            self.things[i] = {"entity_id": i, "state": s, "attributes": dict({"friendly_name": n}, **({"device_class": c} if c else {})), "context": {"id": "x", "user_id": None}}

        class H(BaseHTTPRequestHandler):
            protocol_version = "HTTP/1.1"

            def log_message(self, *a): pass

            def reply(self, status, o):
                body = (o if isinstance(o, str) else json.dumps(o)).encode()
                self.send_response(status)
                self.send_header("Content-Type", "application/json")
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)

            def handle_one(self, body):
                me.asked.append((self.command, self.path, self.headers.get("Host"), self.headers.get("Authorization")))
                if not me.up: self.close_connection = True; return
                for p, status in me.fail.items():
                    if p in self.path: return self.reply(status, {"message": "no"})
                if self.headers.get("Authorization") != "Bearer " + me.token: return self.reply(401, "401: Unauthorized")
                p = self.path
                if self.command == "GET":
                    if p == "/api/": return self.reply(200, {"message": "API running."})
                    if p == "/api/states": return self.reply(200, "[" + me.extra + ",".join(json.dumps(t) for t in me.things.values()) + "]")
                    t = me.things.get(p[len("/api/states/"):])
                    return self.reply(200, t) if t else self.reply(404, {"message": "Entity not found."})
                _, _, _, domain, service = p.split("/")
                i = json.loads(body)["entity_id"]
                me.calls.append((domain, service, i, self.headers.get("Host").split(":")[0]))
                t = me.things[i]
                t["state"] = {"open_cover": "open", "close_cover": "closed", "turn_on": "on", "turn_off": "off", "lock": "locked", "unlock": "unlocked"}.get(service, t["state"])
                self.reply(200, [t])

            def do_GET(self): self.handle_one(None)
            def do_POST(self): self.handle_one(self.rfile.read(int(self.headers.get("Content-Length") or 0)))
        self.http = ThreadingHTTPServer(("127.0.0.1", 0), H)
        self.http.daemon_threads = True
        self.http.handle_error = lambda *a: None
        self.port = self.http.server_port
        self.home, self.outside = "http://127.0.0.1:%d" % self.port, "http://localhost:%d" % self.port
        threading.Thread(target=self.http.serve_forever, daemon=True).start()


class Unit:
    LINK = struct.Struct("<IIIiiI64s40sI")               # core/link.h

    def __init__(self, link=False):
        import build
        self.proc = None
        atexit.register(lambda: self.proc and self.proc.kill())
        self.root = tempfile.mkdtemp(prefix="sensus-home-")
        self.app = os.path.join(self.root, "HDD3", "Qt", "0x000000DF", "app")
        self.data = os.path.join(self.root, "HDD3", "Qt", "0x000000DF", "data")
        build.content(self.app)
        with socket.socket() as s:
            s.bind(("127.0.0.1", 0))
            self.port = s.getsockname()[1]
        self.proc = None
        self.link_name = self.link = None
        if link and os.name == "nt":
            self.link_name = "SensusHomeTest%d" % self.port
            self.link = mmap.mmap(-1, self.LINK.size, tagname=self.link_name)
        elif link:                                             # posix.c maps a file
            self.link_name = "/tmp/home%d" % self.port         # short: the service takes 79 letters
            with open(self.link_name, "w+b") as f:
                f.truncate(self.LINK.size)
                self.link = mmap.mmap(f.fileno(), self.LINK.size)
        self.start()

    def start(self):
        a = [SVC, "--root", self.root, "--port", str(self.port), "--server", "test"] + (["--link", self.link_name] if self.link else [])
        self.proc = subprocess.Popen(a, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        for _ in range(100):
            try:
                self.get("log")
                return
            except OSError:
                time.sleep(0.05)
        raise SystemExit("the service does not answer")

    def kill(self):
        self.proc.kill()
        self.proc.wait()

    def end(self):
        self.kill()
        if self.link:
            self.link.close()
            if os.name != "nt": os.remove(self.link_name)
        shutil.rmtree(self.root, ignore_errors=True)

    def log(self): return open(os.path.join(self.data, "home.log"), encoding="utf-8", errors="replace").read()

    def call(self, method, path, **q):
        url = "http://127.0.0.1:%d/api/%s" % (self.port, path) + ("?" + urllib.parse.urlencode(q) if q else "")
        try:
            with urllib.request.urlopen(urllib.request.Request(url, method=method), timeout=20) as r:
                return json.loads(r.read())
        except urllib.error.HTTPError as e:
            return dict(json.loads(e.read()), http=e.code)

    def get(self, path, **q): return self.call("GET", path, **q)
    def post(self, path, **q): return self.call("POST", path, **q)

    def until(self, what, seconds=12, path="state"):
        end = time.time() + seconds
        while time.time() < end:
            s = self.get(path)
            if what(s):
                return s
            time.sleep(0.05)
        return self.get(path)

    def stick(self, text, name="home-assistant.txt"):
        d = os.path.join(self.root, "UH0"); os.makedirs(d, exist_ok=True)
        open(os.path.join(d, name), "wb").write(text if isinstance(text, bytes) else text.encode())

    def set_up(self, house, *tiles, outside=False):
        """as a person does it: online, a stick, the things for the screen"""
        self.post("online", on=1); self.post("setup", open=1)
        self.stick(house.home + "\n" + (house.outside + "\n" if outside else "") + TOKEN + "\n")
        self.until(lambda s: s["things"]); self.post("setup", open=0)
        for t in tiles: check("chosen: " + t, self.post("tile", id=t, on=1)["ok"])

    # the screen's half of the shared block
    def linked(self):
        k = "gps_want gps_state gps_seq lat lon tile_seq text icon beat".split()
        d = dict(zip(k, self.LINK.unpack(self.link[:self.LINK.size])))
        for t in ("text", "icon"): d[t] = d[t].split(b"\0")[0].decode("utf-8")
        return d

    def gps(self, lat, lon):
        seq = self.linked()["gps_seq"]
        self.link[8:12] = struct.pack("<I", seq + 1)
        self.link[12:20] = struct.pack("<ii", round(lat * 3600000), round(lon * 3600000))
        self.link[8:12] = struct.pack("<I", seq + 2)
