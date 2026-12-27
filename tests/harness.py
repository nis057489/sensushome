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


USER, PASSWORD = "car", "p&ss w=rd+%\"\\1"
TOKEN = "eyJhbGciOiJIUzI1NiIsInR5cCI6IkpXVCJ9." + "Q2FyVG9rZW4x" * 11 + "." + "c2lnbmF0dXJl-_" * 3


class House:
    """plays Home Assistant: its REST API as its documentation gives it"""

    def __init__(self):
        me = self
        self.refresh, self.clients, self.flows, self.code, self.pick, self.life, self.served = set(), {}, {}, None, False, 1800, 0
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
                if self.path.startswith("/auth/"): return self.auth(body)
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

            def auth(self, body):
                p, kind = self.path, self.headers.get("Content-Type"); bad = lambda e: self.reply(400, {"error": e})
                form = lambda step, **e: self.reply(200, {"type": "form", "flow_id": p.split("/")[-1] if step != "init" or e else flow, "handler": ["homeassistant", None], "step_id": step, "data_schema": [], "errors": e, "description_placeholders": None})
                if p == "/auth/token":
                    if kind != "application/x-www-form-urlencoded": return bad("invalid_request")
                    q = dict(urllib.parse.parse_qsl(body.decode(), strict_parsing=True))
                    if q.get("action") == "revoke": me.refresh.discard(q["token"]); self.send_response(200); self.send_header("Content-Length", "0"); self.end_headers(); return
                    if q["grant_type"] == "authorization_code":
                        if me.flows.pop("code " + q["code"], None) != q["client_id"]: return bad("invalid_request")
                        me.served += 1; r = "%0128x" % (0xabc123 + me.served); me.refresh.add(r); me.clients[r] = q["client_id"]
                    else:
                        r = q["refresh_token"]
                        if r not in me.refresh: return bad("invalid_grant")
                        if me.clients[r] != q["client_id"]: return bad("invalid_request")
                    me.served += 1; me.token = TOKEN + str(me.served)
                    return self.reply(200, dict({"access_token": me.token, "token_type": "Bearer", "expires_in": me.life}, **({"refresh_token": r} if q["grant_type"] != "refresh_token" else {})))
                if kind != "application/json": return self.reply(400, {"message": "Invalid JSON."})
                q = json.loads(body); c = q["client_id"]
                if p == "/auth/login_flow":
                    if q["handler"] != ["homeassistant", None] or q["redirect_uri"] != c: return self.reply(400, {"message": "no"})
                    flow = "f%031x" % len(me.asked); me.flows[flow] = "init"; return form("init")
                f = p.split("/")[-1]; step = me.flows.get(f)
                if not step: return self.reply(404, {"message": "Invalid flow specified"})
                if step == "init":
                    if (q.get("username"), q.get("password")) != (USER, PASSWORD): return form("init", base="invalid_auth")
                    if me.code: me.flows[f] = "select_mfa_module" if me.pick else "mfa"; return form(me.flows[f])
                elif step == "select_mfa_module":
                    if q.get("multi_factor_auth_module") != "totp": return self.reply(400, {"message": "User input malformed"})
                    me.flows[f] = "mfa"; return form("mfa")
                elif q.get("code") != me.code: return form("mfa", base="invalid_code")
                del me.flows[f]; me.flows["code " + f[::-1]] = c
                self.reply(200, {"type": "create_entry", "flow_id": f, "handler": ["homeassistant", None], "title": "Car", "version": 1, "result": f[::-1]})

            def do_GET(self): self.handle_one(None)
            def do_POST(self): self.handle_one(self.rfile.read(int(self.headers.get("Content-Length") or 0)))
        self.http = ThreadingHTTPServer(("127.0.0.1", 0), H)
        self.http.daemon_threads = True
        self.http.handle_error = lambda *a: None
        self.port = self.http.server_port
        self.home, self.outside = "http://127.0.0.1:%d" % self.port, "http://localhost:%d" % self.port
        threading.Thread(target=self.http.serve_forever, daemon=True).start()


class Way:
    """a door on this PC that leads to the house: straight, as the address at home, or (vpn) as the VPN app's proxy, which first wants CONNECT"""
    def __init__(self, house, vpn=False):
        self.house, self.vpn, self.up, self.asked, self.say = house, vpn, True, [], b"200 Connected"
        self.s = socket.socket(); self.s.bind(("127.0.0.1", 0)); self.s.listen(20); self.port = self.s.getsockname()[1]
        threading.Thread(target=self.run, daemon=True).start()

    def run(self):
        while True:
            c, _ = self.s.accept()
            if not self.up: c.close(); continue
            threading.Thread(target=self.one, args=(c,), daemon=True).start()

    def one(self, c):
        if self.vpn:
            q = b""
            while b"\r\n\r\n" not in q:
                d = c.recv(1000)
                if not d: c.close(); return
                q += d
            self.asked.append(q.split(b"\r\n")[0].decode()); c.sendall(b"HTTP/1.1 " + self.say + b"\r\n\r\n")
            if not self.say.startswith(b"200"): c.close(); return
        o = socket.create_connection(("127.0.0.1", self.house.port))
        def pump(a, b):
            try:
                while True:
                    d = a.recv(65536)
                    if not d: break
                    b.sendall(d)
            except OSError: pass
            for x in (a, b):
                try: x.shutdown(socket.SHUT_RDWR)
                except OSError: pass
        threading.Thread(target=pump, args=(o, c), daemon=True).start(); pump(c, o)


class Unit:
    LINK = struct.Struct("<IIIiiI64s40sI")               # core/link.h

    def __init__(self, link=False, vpn=1):
        import build
        self.vpn = vpn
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
        a = [SVC, "--root", self.root, "--port", str(self.port), "--server", "test", "--vpn", str(self.vpn)] + (["--link", self.link_name] if self.link else [])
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

    def sign_in(self, address, user=USER, password=PASSWORD):
        r = self.post("signin", address=address, user=user, password=password)
        return self.until(lambda s: s["sign"] != "busy") if r["ok"] else dict(self.get("state"), sign_error=r["error"])

    def set_up(self, house, *tiles, outside=False):
        """as a person does it: online, signing in, the things for the screen"""
        self.post("online", on=1); self.sign_in(house.home)
        if outside: self.post("address", address=house.outside); self.until(lambda s: s["sign"] != "busy")
        self.until(lambda s: s["things"])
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
