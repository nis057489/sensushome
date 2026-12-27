#!/usr/bin/env python3
"""The real screens in front of the real service; pictures in build/look. Needs PySide6.  python tests/test_screens.py"""
import os

from harness import HERE, House, TOKEN, Unit, check, finish
from screenkit import Screen, lacking

out = os.path.join(HERE, "build", "look"); os.makedirs(out, exist_ok=True)
check("nothing the unit's Qt 5.1 lacks", not lacking(), lacking())
h = House(); u = Unit(link=True); s = Screen(u, True, out)
del h.things["cover.gate"]
def sane(name): s.wait(0.2); s.picture(name); check(name + ": nothing outside the screen", not s.narrow(), s.narrow())
def text(name): i = s.find(name); return [t.property("text") for t in s.items(i) if t.property("text")] if i else []
s.until(lambda: s.find("allow")); sane("ask-half"); s.place(False); sane("ask")
s.tap("allow"); s.tap("how"); check("how to connect", s.until(lambda: s.says("Waiting for the stick")), s.texts()); sane("setup")
u.stick("http://homeassistant.local:8123 " + TOKEN); check("what is wrong with the file", s.until(lambda: s.says("must be numbers")), s.texts())
u.stick(h.home + "\n" + h.outside + "\n" + TOKEN); check("connected, and the file should go", s.until(lambda: s.says("delete the file")), s.texts()); sane("setup-done")
s.tap("setup:done"); check("all things", s.until(lambda: s.find("pick:cover.garage_door")), s.texts())
for i in ("cover.garage_door", "light.hall", "lock.front", "switch.pump", "scene.evening"): s.tap("pick:" + i)
s.until(lambda: s.says("5 of 8")); s.wait(0.4); check("counted", s.says("5 of 8"), s.texts()); sane("choose")
s.tap("kind:Lights"); check("only lights", s.find("pick:light.hall") and not s.find("pick:cover.garage_door")); s.tap("back")
check("they are on the screen", s.until(lambda: "Closed" in text("thing:cover.garage_door")) and "On" in text("thing:switch.pump") and "Tap to start" in text("thing:scene.evening"), s.texts()); sane("things")
s.tap("thing:light.hall"); check("a light goes on at once", s.until(lambda: "On" in text("thing:light.hall")) and h.calls == [("light", "turn_on", "light.hall", "127.0.0.1")], h.calls); h.calls.clear()
s.tap("thing:cover.garage_door"); check("the garage asks first", s.until(lambda: s.find("ask:on")) and not h.calls, s.texts()); sane("confirm")
s.tap("ask:no"); s.wait(0.5); check("Cancel does nothing", not h.calls and not s.find("ask:on"))
s.tap("thing:cover.garage_door"); s.tap("ask:on"); check("Open opens it", s.until(lambda: "Open" in text("thing:cover.garage_door")) and h.calls == [("cover", "open_cover", "cover.garage_door", "127.0.0.1")], h.calls); check("and says so", s.until(lambda: s.says("Garage Door: sent")), s.texts())
s.tap("thing:lock.front"); check("a lock asks too", s.until(lambda: s.find("ask:off")) and s.says("Unlock") and not s.find("ask:stop"), s.texts()); s.tap("ask:no")
s.tap("settings"); check("off until it is chosen", s.until(lambda: s.find("arrive:says") and s.find("arrive:says").property("text") == "Off")); sane("settings")
s.tap("arrive:choose"); s.until(lambda: s.find("pick:cover.garage_door")); check("no locks to choose", not s.find("pick:lock.front")); s.tap("pick:cover.garage_door")
check("without a position: why not", s.until(lambda: s.says("where it is yet")), s.texts()); sane("arrive"); u.gps(-27.47, 153.03); s.wait(1); s.tap("pick:cover.garage_door")
check("switched on", s.until(lambda: s.find("arrive:says") and s.find("arrive:says").property("text") == "Open: Garage Door"), s.texts()); sane("settings-on"); s.tap("back")
check("marked", "ON ARRIVAL" in text("thing:cover.garage_door"), text("thing:cover.garage_door")); s.core.setProperty("toast", ""); sane("things-arrive"); s.place(True); s.wait(0.4); sane("things-half"); s.place(False)
h.up = False; check("nothing old is shown as if it was true", s.until(lambda: s.says("cannot be reached") and "Not known now" in text("thing:cover.garage_door")), s.texts()); sane("lost"); h.up = True; s.until(lambda: s.says("Connected"))
s.tap("settings"); s.tap("forget"); check("removing asks once more", u.get("state")["set_up"] and s.until(lambda: s.says("Tap again"))); s.tap("forget"); check("removed", s.until(lambda: not u.get("state")["set_up"]))
check("the screen knows its version", s.core.property("version_") in open(os.path.join(HERE, "app.conf")).read() and s.core.property("old_") is False)
check("no warnings from the QML", not s.warnings, s.warnings[:6])
finish()
