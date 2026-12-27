// all things of Home Assistant that can be tapped: which of them are on the screen, or which one is done on arrival
import QtQuick 2.0

Item {
    id: pg
    property bool arrive: app.page === "arrive"
    property string only: ""                      // one kind, "" all
    property var kinds: [["", "All"], ["cover", "Doors"], ["light", "Lights"], ["switch", "Switches"], ["scene", "Scenes"]]
    function kind(t) { return t.domain === "input_boolean" || t.domain === "fan" ? "switch" : t.domain === "script" || t.domain === "button" || t.domain === "input_button" ? "scene" : t.domain === "lock" ? "cover" : t.domain }
    function list() {
        var out = []
        for (var i = 0; i < app.things.length; i++) { var t = app.things[i]; if ((only === "" || kind(t) === only) && !(arrive && t.domain === "lock")) out.push(t) }
        return out
    }
    Head { id: head; title: pg.arrive ? "When I get home" : "On the screen"; sub: pg.arrive ? "" : app.tiles.length + " of 8"; onBack: app.page = pg.arrive ? "settings" : "" }
    Btn { objectName: "reload"; anchors.right: parent.right; anchors.rightMargin: 12; y: 8; kind: "icon"; icon: "refresh"; busy: app.st !== null && app.st.listing; onClicked: app.send("list") }
    Row {
        id: bar
        x: 20; y: head.height + 2; spacing: 8
        Repeater {
            model: pg.kinds
            Rectangle {
                property bool on: pg.only === modelData[0]
                width: (pg.width - 40 - 4 * 8) / 5; height: 56; radius: 14; color: on ? "#ffffff" : "#22ffffff"
                Text { anchors.centerIn: parent; text: modelData[1]; font.pixelSize: 21; font.bold: true; color: parent.on ? "#12304f" : "#ffffff" }
                MouseArea { objectName: "kind:" + modelData[1]; anchors.fill: parent; onClicked: pg.only = modelData[0] }
            }
        }
    }
    T { visible: rows.count === 0; anchors.centerIn: rows; width: parent.width - 80; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap; text: app.st && app.st.listing ? "Asking Home Assistant..." : app.st && app.st.error !== "" ? app.st.error : "Nothing of this kind" }
    ListView {
        id: rows
        x: 20; y: bar.y + 68; width: parent.width - 40; height: parent.height - y; clip: true; boundsBehavior: Flickable.StopAtBounds; spacing: 8
        model: pg.list()
        delegate: Rectangle {
            property bool on: pg.arrive ? app.st.arrive.id === modelData.id : modelData.chosen
            width: rows.width; height: 78; radius: 16; color: tap.pressed ? "#48ffffff" : on ? "#1f4f7a" : "#1cffffff"
            Ic { x: 18; anchors.verticalCenter: parent.verticalCenter; size: 40; name: app.icon(modelData) }
            T { x: 76; y: 11; kind: "head"; width: parent.width - 150; text: modelData.name }
            T { x: 76; y: 44; kind: "small"; width: parent.width - 150; text: modelData.id }
            Ic { anchors.right: parent.right; anchors.rightMargin: 20; anchors.verticalCenter: parent.verticalCenter; size: 40; name: parent.on ? "check" : "add"; visible: parent.on || !pg.arrive }
            MouseArea { id: tap; objectName: "pick:" + modelData.id; anchors.fill: parent
                onClicked: if (pg.arrive) app.send("arrive?id=" + modelData.id, function (r) { if (r && r.ok) app.page = "settings" }); else app.send("tile?id=" + modelData.id + "&on=" + (parent.on ? 0 : 1), function () { app.fetch() }) }
        }
    }
}
