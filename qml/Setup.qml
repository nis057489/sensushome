// signing in to Home Assistant, and typing a second address of it (app.signFor "address")
import QtQuick 2.0

Item {
    id: pg
    property bool more: app.signFor === "address"
    property bool code: !more && app.st !== null && app.st.sign === "code"
    property bool busy: waiting || (app.st !== null && app.st.sign === "busy")
    property bool waiting: false                  // sent, and the service has not said anything about it yet
    property bool began: false
    property bool clear_: false                   // the password is shown
    property int at: 0
    property var values: ["", "", "", ""]         // address, user, password, code
    property var names: ["Address", "User name", "Password", "Code"]
    property string wrong: ""
    property string state_: app.st ? app.st.sign : ""

    function set(i, v) { var a = values.slice(0); a[i] = v; values = a; wrong = "" }
    function go() {
        if (busy) return
        var e = encodeURIComponent
        wrong = ""; waiting = true; began = true
        app.send(code ? "code?code=" + e(values[3]) : more ? "address?address=" + e(values[0]) : "signin?address=" + e(values[0]) + "&user=" + e(values[1]) + "&password=" + e(values[2]),
                 function (r) { if (!r || !r.ok) { waiting = false; began = false; wrong = r ? r.error : "The app's service does not answer." } }, true)
    }
    function next() { if (more || code || at === 2) go(); else at++ }
    // one look at the service's state after another: what has become of it
    property int looks: app.looks
    onLooksChanged: {
        if (!pg.began || !app.st || app.st.sign === "busy") return
        pg.waiting = false; pg.began = false
        if (app.st.sign === "code") { pg.set(2, ""); pg.set(3, ""); pg.at = 3 }
        if (app.st.sign_error !== "") { pg.wrong = app.st.sign_error; if (app.st.sign !== "code") pg.at = pg.values[2] !== "" && pg.wrong.indexOf("password") > 0 ? 2 : 0 }
        else if (app.st.sign === "done") { pg.values = ["", "", "", ""]; app.say("Connected"); if (app.st.tiles.length === 0) app.choose("choose"); else app.page = "" }
    }
    Component.onCompleted: if (app.st && !more) set(0, (app.st.local !== "" ? app.st.local : app.st.remote).replace("http://", ""))

    Head { id: head; title: pg.code ? "Second step" : pg.more ? "Another address" : "Sign in to Home Assistant"; onBack: app.page = "" }

    // the half screen has no room for the keyboard
    Column {
        visible: app.tile; anchors.centerIn: parent; anchors.verticalCenterOffset: 30; width: parent.width - 96; spacing: 20
        T { width: parent.width; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap; text: "The keyboard needs the full screen." }
        Btn { anchors.horizontalCenter: parent.horizontalCenter; kind: "fill"; label: "Open it"; onClicked: app.fullScreenAsked() }
    }

    Column {
        id: fields
        visible: !app.tile; x: 16; y: head.height; width: parent.width - 32; spacing: 10
        Repeater {
            model: 4
            Rectangle {
                property bool here: pg.at === index || pg.code
                property bool secret: index === 2 && !pg.clear_
                objectName: "field:" + index
                visible: pg.code ? index === 3 : pg.more ? index === 0 : index < 3
                width: fields.width; height: 64; radius: 14; color: here ? "#60000000" : "#30000000"; border.width: 2; border.color: here ? "#ffffff" : "#50ffffff"
                T { x: 18; anchors.verticalCenter: parent.verticalCenter; font.pixelSize: 21; color: "#c0ffffff"; text: pg.names[index] }
                T { objectName: "typed:" + index; x: 150; width: parent.width - 166 - (eye.visible ? eye.width : 0); anchors.verticalCenter: parent.verticalCenter; elide: Text.ElideLeft; font.pixelSize: 25
                    text: (parent.secret ? pg.values[index].replace(/./g, "\u2022") : pg.values[index]) + (parent.here && !pg.busy ? "|" : "") }
                MouseArea { anchors.fill: parent; onClicked: pg.at = index }
                Btn { id: eye; objectName: "show"; visible: index === 2; anchors.right: parent.right; height: 64; kind: "bare"; label: pg.clear_ ? "Hide" : "Show"; onClicked: pg.clear_ = !pg.clear_ }
            }
        }
        T {
            objectName: "told"
            x: 8; width: parent.width - 16; wrapMode: Text.Wrap; maximumLineCount: 5; lineHeight: 1.1; font.pixelSize: 21
            color: pg.wrong !== "" ? "#ffd98a" : "#d8ffffff"
            text: pg.wrong !== "" ? pg.wrong : pg.busy ? "Connecting..." : pg.code ? "Type the code from your authenticator app."
                : pg.at === 0 ? (pg.more ? "At home: the address in numbers, such as 192.168.1.10. From outside: a name with https, such as my-house.duckdns.org."
                                         : "At home, type it in numbers, such as 192.168.1.10. Home Assistant shows it under Settings, System, Network.")
                : pg.at === 1 ? "The one you use for Home Assistant. Better: a user of its own for the car, who is not an administrator." : "It is used once, to sign in, and not kept."
        }
    }
    Board {
        id: keys
        objectName: "keys"
        visible: !app.tile; anchors.bottom: parent.bottom; anchors.bottomMargin: 10; x: 10; width: parent.width - 20; opacity: pg.busy ? 0.4 : 1
        numbers: pg.code; last: pg.code || pg.more || pg.at === 2 ? (pg.more ? "Save" : "Sign in") : "Next"
        onTyped: { var i = pg.code ? 3 : pg.at; if (!pg.busy && pg.values[i].length < (i === 3 ? 10 : 120)) pg.set(i, pg.values[i] + key) }
        onBack: { var i = pg.code ? 3 : pg.at; if (!pg.busy) pg.set(i, pg.values[i].slice(0, -1)) }
        onNext: pg.next()
    }
}
