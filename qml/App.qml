// the app: asks the service, keeps what the screens show, and says which screen that is
import QtQuick 2.0

Item {
    id: app
    property string base: "http://127.0.0.1:47148/api/"
    property bool tile: false                     // the half screen
    property bool onScreen: true
    signal fullScreenAsked()
    property int looks: 0                         // how often the state has been read
    property string signFor: ""                   // the page for signing in: "", or "address" for a second address

    property var st: null                         // the service's state, null until it answers
    property var tiles: []
    property var things: []                       // all there are to choose from; read when a page needs them
    property var asked: null                      // the thing whose tap has to be confirmed
    property int stamp: 0
    property int silent: 0                        // how often the service did not answer
    property int saidN: -1
    property string page: ""                      // "" the things; choose, arrive, settings, setup
    property string toast: ""

    property string version_: "0.1.0-beta"        // as in app.conf; the service may still be the one of before an update
    property bool old_: st !== null && st.version !== version_
    property bool reached: st !== null && st.online && st.set_up && st.where !== ""
    property bool ready_: st !== null && st.online && st.set_up

    function icon(t) {
        if (t.domain === "cover") return t.state === "closed" || t.state === "closing" ? "garage" : "garage_open"
        if (t.domain === "lock") return t.state === "locked" ? "lock" : "lock_open"
        return t.domain === "light" ? "lightbulb" : t.domain === "fan" ? "fan" : t.domain === "switch" || t.domain === "input_boolean" ? "power" : "play_arrow"
    }
    function starts(t) { return t.domain === "scene" || t.domain === "script" || t.domain === "button" || t.domain === "input_button" }
    function active(t) { return t.domain === "cover" ? t.state !== "closed" && !lost(t) : t.domain === "lock" ? t.state !== "locked" && !lost(t) : !starts(t) && t.state === "on" }
    function lost(t) { return t.state === "" || t.state === "unavailable" || t.state === "unknown" || t.state === "gone" }
    function status(t) {
        if (t.sending) return "Sending..."
        if (t.state === "gone") return "No longer in Home Assistant"
        if (starts(t)) return t.state === "unavailable" ? "Not available" : t.domain === "script" && t.state === "on" ? "Running" : "Tap to start"
        if (!reached) return "Not known now"
        if (lost(t)) return "Not available"
        return { open: "Open", closed: "Closed", opening: "Opening...", closing: "Closing...", locked: "Locked", unlocked: "Unlocked", locking: "Locking...", unlocking: "Unlocking...", jammed: "Jammed", on: "On", off: "Off" }[t.state] || t.state
    }
    // doors and locks ask first; the others do it at once
    function tap(t) { if (t.domain === "cover" || t.domain === "lock") asked = t; else act(t, starts(t) ? "start" : "toggle") }
    function act(t, what) { asked = null; send("act?id=" + t.id + "&what=" + what) }

    // ---- the service

    function request(method, path, done) {
        var xhr = new XMLHttpRequest()
        xhr.onreadystatechange = function () {
            if (xhr.readyState !== 4) return
            var o = null
            try { o = JSON.parse(xhr.responseText) } catch (e) { o = null }
            if (done) done(o)
        }
        xhr.open(method, base + path)
        xhr.send()
    }
    function signIn(what) { signFor = what; page = "setup"; if (tile) fullScreenAsked() }
    function send(path, done, quiet) {
        request("POST", path, function (r) { if (r && !r.ok && !quiet) app.say(r.error); poll(); if (done) done(r) })
    }
    function poll() {
        request("GET", "state", function (s) {
            if (!s) { silent++; return }
            silent = 0
            if (saidN >= 0 && s.said_n !== saidN) say(s.said)
            saidN = s.said_n
            if (st === null || s.stamp !== stamp || JSON.stringify(s.tiles) !== JSON.stringify(st.tiles)) { tiles = s.tiles; if (page === "choose" || page === "arrive") fetch() }
            stamp = s.stamp
            st = s
            looks++
        })
    }
    function fetch() { request("GET", "things", function (g) { if (g) things = g.items }) }
    function choose(which) { page = which; if (!st.things) send("list"); fetch() }
    function say(text) { toast = text; toastTime.restart() }

    Timer { interval: 1000; repeat: true; triggeredOnStart: true; running: app.onScreen; onTriggered: app.poll() }
    Timer { id: toastTime; interval: 6000; onTriggered: app.toast = "" }

    // ---- the screens

    Loader { anchors.fill: parent; visible: app.page === ""; source: !app.st ? "" : !app.ready_ || app.tiles.length === 0 ? "Welcome.qml" : "Things.qml" }
    Loader { anchors.fill: parent; source: app.page === "choose" || app.page === "arrive" ? "Choose.qml" : app.page === "settings" ? "Settings.qml" : app.page === "setup" ? "Setup.qml" : "" }
    Loader { anchors.fill: parent; source: app.asked && app.page === "" ? "Ask.qml" : "" }

    T {
        visible: !app.st; anchors.centerIn: parent; width: parent.width - 80; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap
        text: app.silent < 15 ? "Starting..." : "The app's service does not answer. Close the app and open it again."
    }
    Rectangle {
        visible: app.toast !== ""; anchors.horizontalCenter: parent.horizontalCenter; anchors.bottom: parent.bottom; anchors.bottomMargin: 20
        width: Math.min(parent.width - 40, said.implicitWidth + 56); height: said.height + 32; radius: 16; color: "#f0304050"
        T { id: said; anchors.centerIn: parent; width: Math.min(implicitWidth, app.width - 96); wrapMode: Text.Wrap; maximumLineCount: 3; horizontalAlignment: Text.AlignHCenter; text: app.toast }
        MouseArea { anchors.fill: parent; onClicked: app.toast = "" }
    }
}
