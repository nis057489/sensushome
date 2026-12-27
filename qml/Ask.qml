// a door or a lock is never moved by one tap that may have been an accident
import QtQuick 2.0

Rectangle {
    id: ask
    property var t: app.asked
    property bool cover: t !== null && t.domain === "cover"
    color: "#d0060b10"
    MouseArea { anchors.fill: parent; onClicked: app.asked = null }
    Rectangle {
        anchors.centerIn: parent; width: parent.width - 80; height: 268; radius: 24; color: "#1d2a35"; border.width: 2; border.color: "#50ffffff"
        MouseArea { anchors.fill: parent }
        T { x: 28; y: 26; width: parent.width - 56; kind: "title"; text: ask.t ? ask.t.name : "" }
        T { x: 28; y: 74; width: parent.width - 56; text: ask.t ? app.status(ask.t) + (ask.cover ? ". Is the way clear?" : "") : "" }
        Row {
            x: 28; y: 126; spacing: 14
            property int w: (parent.width - 56 - 2 * spacing) / 3
            Btn { objectName: "ask:on"; width: parent.w; height: 72; kind: "fill"; label: ask.cover ? "Open" : "Unlock"; onClicked: app.act(ask.t, ask.cover ? "open" : "unlock") }
            Btn { objectName: "ask:off"; width: parent.w; height: 72; kind: "fill"; label: ask.cover ? "Close" : "Lock"; onClicked: app.act(ask.t, ask.cover ? "close" : "lock") }
            Btn { objectName: "ask:stop"; visible: ask.cover; width: parent.w; height: 72; label: "Stop"; onClicked: app.act(ask.t, "stop") }
        }
        Btn { objectName: "ask:no"; anchors.horizontalCenter: parent.horizontalCenter; y: 208; height: 48; kind: "bare"; label: "Cancel"; onClicked: app.asked = null }
    }
}
