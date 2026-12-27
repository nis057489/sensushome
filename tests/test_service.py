#!/usr/bin/env python3
"""The service against a stand-in for Home Assistant.  python tests/test_service.py [part of a name ...]

In tests its times are short: away counts after 0.6 s, a position is good for 4 s, and arriving has to happen within 5 s."""
import json
import os
import sys
import time

from harness import Way, House, PASSWORD, TOKEN, USER, Unit, check, finish

HOME, NEAR, FAR = (-27.4700, 153.0300), (-27.4720, 153.0300), (-27.5000, 153.0300)      # 0, 220 m, 3.3 km
TESTS = {}
def test(f): TESTS[f.__name__] = f; return f


def go(u, where, seconds=1.2):
    """the car is there for so long; the unit gives a position now and then"""
    end = time.time() + seconds
    while time.time() < end: u.gps(*where); time.sleep(0.12)


def ready(**k):
    h, u = House(), Unit(link=True); u.set_up(h, "cover.garage_door", **k)
    u.until(lambda s: u.linked()["gps_want"] and s["where"] == "home"); u.gps(*HOME); u.until(lambda s: s["arrive"]["position"])
    return h, u


def on(h, u, what="cover.garage_door"):
    r = u.post("arrive", id=what); check("switched on at home", r["ok"], r); h.calls.clear()


@test
def asks_first():
    h, u = House(), Unit(); r = u.post("signin", address=h.home, user=USER, password=PASSWORD); time.sleep(0.6); check("nothing goes online before the user says yes", not r["ok"] and not h.asked, (r, h.asked))
    u.post("online", on=1); s = u.sign_in(h.home); check("and after it does", s["sign"] == "done" and s["set_up"], s); s = u.until(lambda s: s["things"]); check("the things are read", s["where"] == "home" and s["things"] == 7, s); u.end()


@test
def setup():
    h, u = House(), Unit(); u.post("online", on=1)
    for a, word in (("homeassistant.local", "numbers"), ("http://my.house.example", "https"), ("http://8.8.8.8:8123", "https"), ("", "Type the address"), ("x" * 135, "too long")):
        s = u.sign_in(a); check("refused with a reason: " + a[:30], word in s["sign_error"] and not s["set_up"], s["sign_error"])
    s = u.sign_in("127.0.0.1:1"); check("nobody there", "Nothing answers" in s["sign_error"], s["sign_error"]); check("nothing was sent to any of them", not h.asked, h.asked)
    s = u.sign_in(h.home, password="wrong"); check("a wrong password: said so, and tried once", "password is wrong" in s["sign_error"] and not s["set_up"] and len(h.asked) == 2, (s["sign_error"], h.asked))
    h.fail["/auth/"] = 404; s = u.sign_in(h.home); check("something else at that address", "no Home Assistant" in s["sign_error"], s["sign_error"]); h.fail["/auth/"] = 403; s = u.sign_in(h.home); check("blocked", "blocked" in s["sign_error"], s["sign_error"]); h.fail.clear()
    s = u.sign_in(h.home.replace("http://", " ") + "/lovelace/0"); s = u.until(lambda s: s["things"]); check("signed in; the page behind the address does no harm", s["things"] == 7 and s["local"] == h.home and not s["remote"], s)
    u.kill(); u.start(); s = u.until(lambda s: s["where"]); check("it is kept", s["where"] == "home", s)
    r = list(h.refresh)[0]; f = open(os.path.join(u.data, "home.json")).read(); check("neither the password nor the short token is on the disk", r in f and TOKEN[:30] not in f and "p&ss" not in f and "w=rd" not in f, f)
    said = u.log() + json.dumps(s) + json.dumps(u.get("things")); check("no secret in the log or the answers", not [w for w in (r, TOKEN[:30], "p&ss", "w=rd") if w in said], said); check("nor the address in the log", str(h.port) not in u.log(), u.log())
    h.refresh.clear(); h.token = "another"; s = u.until(lambda s: s["error"]); check("signed out over there: said so", "Sign in again" in s["error"] and s["where"] == "", s)
    s = u.sign_in(h.home); s = u.until(lambda s: s["where"] == "home"); check("signed in again", s["where"] == "home" and s["error"] == "", s)
    n = len(h.refresh); u.sign_in(h.home); time.sleep(0.6); check("the sign-in before is given back", n == 1 and len(h.refresh) == 1, h.refresh)
    u.post("forget"); time.sleep(0.8); s = u.get("state"); f = open(os.path.join(u.data, "home.json")).read(); check("signed out: gone from the disk and in Home Assistant", not s["set_up"] and str(h.port) not in f and '"refresh":""' in f and not h.refresh, (f, h.refresh)); u.end()


@test
def second_step():
    h, u = House(), Unit(); u.post("online", on=1); h.code = "123456"
    s = u.sign_in(h.home); check("a code is asked for", s["sign"] == "code" and not s["set_up"], s); u.post("code", code="000000"); s = u.until(lambda s: s["sign_error"]); check("a wrong one: said so, and another may be typed", s["sign"] == "code" and "not right" in s["sign_error"], s)
    u.post("code", code="123456"); s = u.until(lambda s: s["things"]); check("the right one", s["set_up"] and s["sign"] == "done", s); h.pick = True
    s = u.sign_in(h.home); check("of several second steps the codes", s["sign"] == "code", s); h.flows.clear(); u.post("code", code="123456"); s = u.until(lambda s: s["sign_error"]); check("too late: said so", s["sign"] == "" and "too long" in s["sign_error"], s); u.end()


@test
def renewing():
    h, u = House(), Unit(); h.life = 3; u.set_up(h, "light.hall"); n = h.served; time.sleep(4); s = u.until(lambda s: h.served > n + 1); check("the token is renewed before it ends", h.served > n + 1 and s["error"] == "" and s["where"] == "home", (h.served, n, s))
    h.life = 1800; u.until(lambda s: h.served > n + 3, 4); h.token = "restarted"; r = u.post("act", id="light.hall", what="on"); u.until(lambda s: h.calls); time.sleep(0.6); check("one that is refused early is renewed too, and the tap done once", len(h.calls) == 1 and u.get("state")["error"] == "", (r, h.calls))
    s = u.sign_in(h.home); other = House(); u.post("address", address=other.outside); s = u.until(lambda s: s["sign"] != "busy"); check("another house is not taken for the same", "another Home Assistant" in s["sign_error"] and not s["remote"], s); check("and learned no password", "p&ss" not in str(other.asked))
    u.post("address", address=h.outside); s = u.until(lambda s: s["remote"]); check("a second address needs no password", s["remote"] == h.outside and s["local"] == h.home and s["set_up"], s); u.end()


@test
def things():
    h, u = House(), Unit(); big = {"entity_id": "light.big", "state": "on", "attributes": {"friendly_name": "Big", "list": ["x\\\"]}" * 50000]}}
    h.extra = json.dumps(big) + "," + ",".join(json.dumps({"entity_id": "sensor.s%d" % i, "state": "1", "attributes": {"a": [{"b": "}]"}]}}) for i in range(3000)) + ","
    u.set_up(h); g = u.get("things")["items"]
    check("only what can be tapped, doors first, by name", [i["id"] for i in g] == ["cover.garage_door", "cover.gate", "lock.front", "light.hall", "switch.pump", "scene.evening", "script.arrive"], [i["id"] for i in g])
    check("brackets in names", g[1]["name"] == 'Gate {["}', g[1]); check("a door's kind", g[0]["cls"] == "garage" and g[0]["state"] == "closed", g[0])
    h.extra = ",".join(json.dumps({"entity_id": "light.l%d" % i, "state": "off", "attributes": {}}) for i in range(500)) + ","
    u.post("list"); s = u.until(lambda s: s["things"] == 400); check("at most 400 are kept", s["things"] == 400 and len(u.get("things")["items"]) == 400, s["things"])
    for i in range(8): u.post("tile", id="light.l%d" % i, on=1)
    r = u.post("tile", id="light.l9", on=1); check("room for eight", not r["ok"] and "eight" in r["error"], r); u.post("tile", id="light.l0", on=0); check("and one less", len(u.get("state")["tiles"]) == 7); u.end()


@test
def acting():
    h, u = House(), Unit(); u.set_up(h, "cover.garage_door", "light.hall", "lock.front", "scene.evening")
    def act(i, what): n = len(h.calls); r = u.post("act", id=i, what=what); u.until(lambda s: len(h.calls) > n or not r["ok"], 3); u.until(lambda s: not any(t["sending"] for t in s["tiles"])); return h.calls[n:]
    for i, what, want in (("cover.garage_door", "open", "open_cover"), ("cover.garage_door", "stop", "stop_cover"), ("cover.garage_door", "close", "close_cover"), ("light.hall", "toggle", "turn_on"), ("lock.front", "unlock", "unlock"), ("scene.evening", "start", "turn_on")):
        c = act(i, what); check("%s %s" % (i, what), c == [(i.split(".")[0], want, i, "127.0.0.1")], c)
    s = u.until(lambda s: s["tiles"][1]["state"] == "on"); check("its state is read again", s["tiles"][1]["state"] == "on", s["tiles"]); c = act("light.hall", "toggle"); check("toggle goes by it", c and c[0][1] == "turn_off", c)
    n = len(h.calls); bad = [("cover.garage_door", "toggle"), ("lock.front", "toggle"), ("lock.front", "open"), ("scene.evening", "off"), ("sensor.temperature", "on"), ("cover.none", "open"), ('light.hall"}', "on"), ("light.hall/../x", "on"), ("", "")]
    check("what makes no sense is refused", not any(u.post("act", id=i, what=w)["ok"] for i, w in bad) and len(h.calls) == n)
    h.fail["/api/services/"] = 403; u.post("act", id="light.hall", what="on"); s = u.until(lambda s: "Not done" in s["said"]); check("not allowed: said so", "Not done" in s["said"] and "user" in s["said"], s["said"]); h.fail.clear()
    del h.things["light.hall"]; s = u.until(lambda s: s["tiles"][1]["state"] == "gone"); check("one that was removed", s["tiles"][1]["state"] == "gone" and s["where"] == "home", s["tiles"]); u.end()


@test
def comes_home():
    h, u = ready(); on(h, u)
    go(u, FAR); check("away: the garage stays shut", not h.calls); go(u, NEAR, 2.5)
    check("home again: it opens, once", h.calls == [("cover", "open_cover", "cover.garage_door", "127.0.0.1")], h.calls)
    s = u.get("state"); check("and says so", "sent" in s["arrive"]["last"] and s["arrive"]["at"] and "Welcome home" in s["said"], s)
    h.calls.clear(); go(u, HOME, 2); check("staying opens nothing more", not h.calls, h.calls)
    go(u, FAR); go(u, HOME, 2); check("the next trip counts again", len(h.calls) == 1, h.calls)
    u.post("arrive"); h.calls.clear(); go(u, FAR); go(u, HOME, 2); check("switched off: nothing", not h.calls, h.calls)
    check("neither place nor name in the log", "27.4" not in u.log() and "arage" not in u.log(), u.log()); u.end()


@test
def parked():
    h, u = ready(); on(h, u)
    h.up = False; go(u, HOME, 2); h.up = True; go(u, HOME, 2); check("Home Assistant restarts while the car stands in the garage: nothing", not h.calls, h.calls)
    go(u, FAR, 0.3); go(u, HOME, 2); check("a few bad positions are no trip", not h.calls, h.calls)
    u.gps(*FAR); time.sleep(1.5); u.gps(*FAR); go(u, HOME, 2); check("nor are two that are far apart in time", not h.calls, h.calls)
    u.kill(); u.start(); go(u, HOME, 2); check("the unit starts in the garage: nothing", not h.calls, h.calls)
    go(u, FAR); u.kill(); u.start(); go(u, HOME, 2); check("a trip from before a restart does not count", not h.calls, h.calls); u.end()


@test
def late():
    h, u = ready(); on(h, u); go(u, FAR); h.up = False; go(u, NEAR, 2); check("near, but not in the home network yet", not h.calls)
    h.up = True; go(u, NEAR, 1.5); check("then it connects", len(h.calls) == 1, h.calls); h.calls.clear()
    go(u, FAR); h.up = False; go(u, NEAR, 6.5); h.up = True; go(u, NEAR, 1.5); check("connecting long after is no arrival", not h.calls, h.calls); u.end()


@test
def not_there():
    h, u = ready(); on(h, u); go(u, HOME, 2.5); go(u, FAR, 1); h.asked.clear(); go(u, FAR, 2); check("with the screen closed and far from home nothing is asked", not h.asked, h.asked)
    AWAY = (-27.6, 153.03); u.get("state"); go(u, AWAY, 1); h.asked.clear()
    for _ in range(6): u.get("state"); go(u, AWAY, 0.2)
    check("and with it open the token is not shown to that address elsewhere", not h.asked, h.asked); u.end()
    h, u = House(), Unit(link=True); u.set_up(h, "cover.garage_door"); r = u.post("arrive", id="cover.garage_door"); check("without a position it cannot be switched on", not r["ok"] and "where it is" in r["error"], r)
    u.gps(*HOME); u.until(lambda s: s["arrive"]["position"]); r = u.post("arrive", id="lock.front"); check("a lock never", not r["ok"], r)
    h.up = False; u.until(lambda s: s["where"] == ""); r = u.post("arrive", id="cover.garage_door"); check("nor away from home", not r["ok"] and "at home" in r["error"], r); u.end()


@test
def refused():
    h, u = ready(); on(h, u, "script.arrive") if u.post("tile", id="script.arrive", on=1)["ok"] else None; h.fail["/api/services/"] = 500; go(u, FAR); n = len(h.asked); go(u, HOME, 2.5)
    c = [a for a in h.asked[n:] if a[0] == "POST" and a[1].startswith("/api/")]; check("a script that failed is not started again and again", len(c) == 1, c); s = u.get("state"); check("and it is said", "not done" in s["arrive"]["last"], s["arrive"]); u.end()


@test
def outside():
    h, u = ready(outside=True); on(h, u); s = u.get("state"); check("at home by the address at home", s["where"] == "home" and s["remote"], s)
    for _ in range(12): u.get("state"); go(u, FAR, 0.2)
    s = u.until(lambda s: s["where"] == "away", 3); check("elsewhere by the other", s["where"] == "away", s); h.calls.clear()
    u.post("act", id="cover.garage_door", what="close"); u.until(lambda s: h.calls); check("which can do things too", h.calls == [("cover", "close_cover", "cover.garage_door", "localhost")], h.calls); check("neither address in the log", "localhost" not in u.log() and "127.0.0.1:" not in u.log().replace("listening on 127.0.0.1:", ""), u.log()); u.end()


@test
def by_vpn():
    h = House(); road, vpn = Way(h), Way(h, True); h.home = "http://127.0.0.1:%d" % road.port
    u = Unit(link=True, vpn=vpn.port); r = u.post("vpn", on=1); check("the VPN needs the address at home", not r["ok"], r); u.set_up(h, "cover.garage_door")
    u.until(lambda s: u.linked()["gps_want"] and s["where"] == "home"); u.gps(*HOME); u.until(lambda s: s["arrive"]["position"]); on(h, u)
    r = u.post("vpn", on=1); s = u.get("state"); time.sleep(1); check("switched on; at home it is not used", r["ok"] and s["vpn"] and s["where"] == "home" and not vpn.asked, (s, vpn.asked))
    road.up = False; AWAY = (-27.6, 153.03)
    for _ in range(12): u.get("state"); go(u, AWAY, 0.2)
    s = u.until(lambda s: s["where"] == "vpn", 5); check("away: through the VPN, to the address at home", s["where"] == "vpn" and vpn.asked and set(vpn.asked) == {"CONNECT 127.0.0.1:%d HTTP/1.1" % road.port}, (s, vpn.asked[:3]))
    h.calls.clear(); u.post("act", id="cover.garage_door", what="close"); u.until(lambda s: h.calls); check("a tap is done", [c[1] for c in h.calls] == ["close_cover"], h.calls); h.calls.clear()
    for _ in range(12): u.get("state"); go(u, NEAR, 0.25)
    check("near home, but only the VPN reaches it: the garage stays shut", not h.calls and u.get("state")["where"] == "vpn", (h.calls, u.get("state")["where"]))
    r = u.post("arrive", id="cover.garage_door"); check("nor does the VPN teach it where home is", u.get("state")["where"] == "vpn", r)
    road.up = True; go(u, AWAY, 1.5); go(u, NEAR, 2.5); check("with the home Wi-Fi it opens, once", [c[1] for c in h.calls] == ["open_cover"], h.calls); h.calls.clear()
    road.up = False; vpn.say = b"503 The VPN is off"; s = u.until(lambda s: s["where"] == "", 8); check("the VPN is off: said that it cannot be reached", "cannot be reached" in s["error"], s); check("and why, in the log", "The VPN is off" in u.log(), u.log()[-600:])
    u.post("vpn", on=0); vpn.say = b"200 Connected"; vpn.asked.clear(); time.sleep(1.5); u.get("state"); check("switched off: not asked", not vpn.asked, vpn.asked)
    u.post("vpn", on=1); u.kill(); u.start(); s = u.until(lambda s: s["where"] == "vpn", 8); check("it is kept", s["vpn"] and s["where"] == "vpn", s); check("no address in the log", str(road.port) not in u.log()); u.end()


want = sys.argv[1:]
for name, f in TESTS.items():
    if not want or name in want: f()
finish()
