#!/usr/bin/env python3
"""The service against a stand-in for Home Assistant.  python tests/test_service.py [part of a name ...]

In tests its times are short: away counts after 0.6 s, a position is good for 4 s, and arriving has to happen within 5 s."""
import json
import os
import sys
import time

from harness import House, TOKEN, Unit, check, finish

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
    h, u = House(), Unit(); u.stick(h.home + "\n" + TOKEN); time.sleep(0.8); u.get("state"); time.sleep(0.5); check("a stick is only read when asked for", not u.get("state")["set_up"]); u.post("setup", open=1)
    s = u.until(lambda s: s["set_up"]); time.sleep(1); check("nothing goes online before the user says yes", s["set_up"] and not s["asked"] and not h.asked, h.asked)
    u.post("online", on=1); s = u.until(lambda s: s["things"]); check("and after it does", s["where"] == "home" and s["things"] == 7, s); u.end()


@test
def setup():
    h, u = House(), Unit(); u.post("online", on=1); u.post("setup", open=1)
    u.stick("http://homeassistant.local:8123\n" + TOKEN); s = u.until(lambda s: s["error"]); check("a name without https is refused, and why", "numbers" in s["error"] and not s["set_up"], s)
    u.stick("http://8.8.8.8:8123\n" + TOKEN); time.sleep(0.8); check("so is plain http outside a home network", not u.get("state")["set_up"])
    u.stick(h.home + "\n" + TOKEN[:80]); s = u.until(lambda s: "token" in s["error"]); check("half a token: said so", "token" in s["error"], s)
    u.stick("notes", "other.txt"); os.remove(os.path.join(u.root, "UH0", "home-assistant.txt"))
    u.stick(("My house\r\nAddress: %s/lovelace/0\r\nToken: \"%s\"\r\n" % (h.home, TOKEN)).encode("utf-16"), "Home Assistant.txt.txt")
    s = u.until(lambda s: s["things"]); check("words around them, quotes and Notepad's Unicode do no harm", s["things"] == 7 and s["has_local"] and not s["has_remote"], s)
    u.kill(); u.start(); s = u.until(lambda s: s["where"]); check("it is kept", s["where"] == "home", s)
    check("no token in the log or the answers", TOKEN[:30] not in u.log() and TOKEN[:30] not in json.dumps(s) + json.dumps(u.get("things")), u.log()); check("nor the address", str(h.port) not in u.log(), u.log())
    h.token = "another"; s = u.until(lambda s: s["error"]); check("a token that was withdrawn: said so", "token" in s["error"] and s["where"] == "", s)
    u.post("setup", open=0); u.post("forget"); time.sleep(0.8); s = u.get("state"); time.sleep(0.5); s = u.get("state"); f = open(os.path.join(u.data, "home.json")).read(); check("removed from the disk too", not s["set_up"] and TOKEN[:30] not in f and str(h.port) not in f, f); u.end()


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
    c = [a for a in h.asked[n:] if a[0] == "POST"]; check("a script that failed is not started again and again", len(c) == 1, c); s = u.get("state"); check("and it is said", "not done" in s["arrive"]["last"], s["arrive"]); u.end()


@test
def outside():
    h, u = ready(outside=True); on(h, u); s = u.get("state"); check("at home by the address at home", s["where"] == "home" and s["has_remote"], s)
    for _ in range(12): u.get("state"); go(u, FAR, 0.2)
    s = u.until(lambda s: s["where"] == "away", 3); check("elsewhere by the other", s["where"] == "away", s); h.calls.clear()
    u.post("act", id="cover.garage_door", what="close"); u.until(lambda s: h.calls); check("which can do things too", h.calls == [("cover", "close_cover", "cover.garage_door", "localhost")], h.calls); check("neither address in the log", "localhost" not in u.log() and "127.0.0.1:" not in u.log().replace("listening on 127.0.0.1:", ""), u.log()); u.end()


want = sys.argv[1:]
for name, f in TESTS.items():
    if not want or name in want: f()
finish()
