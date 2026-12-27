// what is shown while there is nothing to tap: the question before going online, the way to connect, or to choose something
import QtQuick 2.0

Item {
    id: w
    property string need: !app.st ? "" : !app.st.asked ? "online" : !app.st.online ? "off" : !app.st.set_up ? "setup" : "choose"
    Btn { objectName: "settings"; visible: !app.tile && w.need !== "online"; anchors.right: parent.right; anchors.rightMargin: 12; y: 8; kind: "icon"; icon: "settings"; onClicked: app.page = "settings" }
    Btn { objectName: "full"; visible: app.tile; anchors.right: parent.right; anchors.rightMargin: 12; y: 2; kind: "icon"; icon: "fullscreen"; iconSize: 44; onClicked: app.fullScreenAsked() }
    Column {
        anchors.centerIn: parent; anchors.verticalCenterOffset: app.tile ? 14 : 0; width: parent.width - 96; spacing: app.tile ? 14 : 26
        Image { visible: !app.tile; anchors.horizontalCenter: parent.horizontalCenter; source: "icons/garage.png"; width: 130; height: 130; smooth: true }
        T { width: parent.width; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap; kind: "title"; font.pixelSize: app.tile ? 30 : 38
            text: w.need === "online" ? "Your home, from the car" : w.need === "off" ? "The app is offline" : w.need === "setup" ? "Connect to Home Assistant" : "What do you want here?" }
        T { width: parent.width; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap; font.pixelSize: app.tile ? 22 : 26; color: "#e4ffffff"
            text: w.need === "online" ? "The app talks to your own Home Assistant over the car's internet connection, and to nothing else."
                : w.need === "off" ? "Going online is turned off, so nothing at home can be reached."
                : w.need === "setup" ? "Sign in once with your user name and password. They go to your own Home Assistant and nowhere else."
                : app.st && app.st.error !== "" ? app.st.error : "Choose up to eight things: the garage, lights, scenes." }
        Row {
            anchors.horizontalCenter: parent.horizontalCenter; spacing: 16
            Btn { objectName: "allow"; visible: w.need === "online" || w.need === "off"; kind: "fill"; label: "Go online"; onClicked: app.send("online?on=1") }
            Btn { objectName: "later"; visible: w.need === "online"; label: "Not now"; onClicked: app.send("online?on=0") }
            Btn { objectName: "signin"; visible: w.need === "setup"; kind: "fill"; label: "Sign in"; onClicked: app.signIn("") }
            Btn { objectName: "choose"; visible: w.need === "choose"; kind: "fill"; label: "Choose"; onClicked: { app.choose("choose"); if (app.tile) app.fullScreenAsked() } }
        }
    }
}
