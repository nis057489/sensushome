// how the address and the token get into the car; the service looks for a stick while this page is open
import QtQuick 2.0

Item {
    id: pg
    property bool had: false
    Component.onCompleted: { had = app.st !== null && app.st.set_up; app.send("setup?open=1") }
    Component.onDestruction: app.send("setup?open=0")
    Head { id: head; title: "Connect to Home Assistant"; onBack: app.page = "" }
    Flickable {
        y: head.height; width: parent.width; height: parent.height - y; clip: true; boundsBehavior: Flickable.StopAtBounds
        contentWidth: width; contentHeight: col.height + 30; flickableDirection: Flickable.VerticalFlick
        Column {
            id: col
            x: 24; width: parent.width - 48; spacing: 18
            T { width: parent.width; wrapMode: Text.Wrap; lineHeight: 1.1; text: "1.  In Home Assistant, make a user for the car that is not an administrator. Log in as that user, open its profile, Security, and create a long-lived access token." }
            T { width: parent.width; wrapMode: Text.Wrap; lineHeight: 1.1; text: "2.  On a USB stick, save a text file named home-assistant.txt with the address and the token:" }
            Rectangle {
                width: parent.width; height: sample.height + 32; radius: 14; color: "#50000000"
                T { id: sample; x: 18; y: 16; width: parent.width - 36; wrapMode: Text.Wrap; font.pixelSize: 21; lineHeight: 1.2; text: "http://192.168.1.10:8123\nhttps://your-address-from-outside\neyJhbGciOi...  (the whole token)" }
            }
            T { width: parent.width; wrapMode: Text.Wrap; lineHeight: 1.1; kind: "small"; text: "The first is the address at home, in numbers. It is needed for the garage to open when you arrive. The second only if you can reach your home from outside. One of the two is enough." }
            T { width: parent.width; wrapMode: Text.Wrap; lineHeight: 1.1; text: "3.  Plug the stick into the car now." }
            Rectangle {
                width: parent.width; height: told.height + 36; radius: 16; color: app.st && app.st.set_up ? "#12402a" : "#22ffffff"
                T { id: told; objectName: "told"; x: 18; y: 18; width: parent.width - 36; wrapMode: Text.Wrap
                    text: !app.st ? "" : app.st.error !== "" ? app.st.error : !app.st.set_up ? "Waiting for the stick..." : app.reached ? "Connected. Now delete the file from the stick: the token opens your home." : pg.had ? "Already set up. A stick with another file replaces it." : "Saved. Trying it..." }
            }
            Btn { objectName: "setup:done"; visible: app.reached; kind: "fill"; label: "Choose what to show"; onClicked: app.choose("choose") }
        }
    }
}
