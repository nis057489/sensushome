// the chosen things, two side by side: all eight in full screen, the first four on the half screen
import QtQuick 2.0

Item {
    id: pg
    property int shown_: app.tile ? 4 : 8
    property int top_: app.tile ? 76 : 100
    property int high: app.tile ? 150 : 164
    Row {
        x: 24; y: app.tile ? 22 : 32; spacing: 12
        Rectangle { width: 16; height: 16; radius: 8; anchors.verticalCenter: parent.verticalCenter; color: app.reached ? "#35c46f" : "#ffb84a" }
        T { objectName: "where"; width: pg.width - 220; text: app.old_ ? "Restart the car's screen to finish the update" : app.reached ? (app.st.where === "home" ? "Connected at home" : app.st.where === "vpn" ? "Connected through the VPN" : "Connected from outside") : app.st.error !== "" ? app.st.error : "Connecting..." }
    }
    Btn { objectName: "full"; visible: app.tile; anchors.right: parent.right; anchors.rightMargin: 12; y: 2; kind: "icon"; icon: "fullscreen"; iconSize: 44; onClicked: app.fullScreenAsked() }
    Row {
        visible: !app.tile; anchors.right: parent.right; anchors.rightMargin: 12; y: 8
        Btn { objectName: "refresh"; kind: "icon"; icon: "refresh"; onClicked: app.send("refresh") }
        Btn { objectName: "settings"; kind: "icon"; icon: "settings"; onClicked: app.page = "settings" }
    }
    Repeater {
        model: Math.min(app.tiles.length, pg.shown_)
        Rectangle {
            id: one
            property var t: index < app.tiles.length ? app.tiles[index] : null
            property bool lit: t !== null && app.reached && app.active(t)
            property bool dim: t !== null && (app.lost(t) && !app.starts(t) || !app.reached)
            objectName: t ? "thing:" + t.id : ""
            x: 16 + (index % 2) * (width + 14); y: pg.top_ + Math.floor(index / 2) * (pg.high + 14)
            width: (pg.width - 46) / 2; height: pg.high; radius: 22; opacity: dim ? 0.6 : 1
            color: touch.pressed ? "#58ffffff" : lit ? "#7a5a12" : "#22ffffff"; border.width: lit ? 3 : 0; border.color: "#ffc85a"
            Ic { x: 20; y: 18; size: 56; name: one.t ? app.icon(one.t) : "" }
            T { x: 20; y: pg.high - 66; width: parent.width - 36; kind: "head"; text: one.t ? one.t.name : "" }
            T { x: 20; y: pg.high - 35; width: parent.width - 36; kind: "small"; color: one.lit ? "#ffe0a0" : "#d8ffffff"; text: one.t ? app.status(one.t) : "" }
            Rectangle {
                visible: one.t !== null && app.st.arrive.id === one.t.id
                anchors.right: parent.right; anchors.rightMargin: 14; y: 16; width: tag.implicitWidth + 18; height: 30; radius: 9; color: "#4aa3ff"
                Text { id: tag; anchors.centerIn: parent; text: "ON ARRIVAL"; font.pixelSize: 16; font.bold: true; color: "#07131c" }
            }
            MouseArea { id: touch; anchors.fill: parent; enabled: one.t !== null && !one.t.sending; onClicked: app.tap(one.t) }
        }
    }
}
