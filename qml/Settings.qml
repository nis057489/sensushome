import QtQuick 2.0

Item {
    id: pg
    property bool sure: false                     // "remove" has been tapped once
    property var a: app.st ? app.st.arrive : null
    Head { id: head; title: "Settings"; onBack: app.page = "" }
    Flickable {
        y: head.height; width: parent.width; height: parent.height - y; clip: true; boundsBehavior: Flickable.StopAtBounds
        contentWidth: width; contentHeight: col.height + 30; flickableDirection: Flickable.VerticalFlick
        Column {
            id: col
            x: 24; width: parent.width - 48; spacing: 16
            Rectangle {
                width: parent.width; height: inside.height + 40; radius: 20; color: "#1cffffff"
                Column {
                    id: inside
                    x: 20; y: 20; width: parent.width - 40; spacing: 12
                    T { kind: "head"; text: "When I get home" }
                    T { objectName: "arrive:says"; width: parent.width; wrapMode: Text.Wrap; color: pg.a && pg.a.id !== "" ? "#7fe7a8" : "#ffffff"; text: !pg.a || pg.a.id === "" ? "Off" : (pg.a.id.indexOf("cover.") === 0 ? "Open: " : "Start: ") + pg.a.name }
                    Row {
                        spacing: 14
                        Btn { objectName: "arrive:choose"; kind: "fill"; label: pg.a && pg.a.id !== "" ? "Change" : "Choose"; on: app.ready_; onClicked: app.choose("arrive") }
                        Btn { objectName: "arrive:off"; visible: pg.a !== null && pg.a.id !== ""; label: "Turn off"; onClicked: app.send("arrive") }
                    }
                    T { width: parent.width; wrapMode: Text.Wrap; kind: "small"; text: "Done once, when the car is back from a trip of more than 700 m and reaches Home Assistant over your home Wi-Fi. It happens without asking, also if you only drive past and connect. Choose it at home: that is how the app learns where home is." }
                    T { visible: pg.a !== null && pg.a.last !== ""; width: parent.width; wrapMode: Text.Wrap; kind: "small"; color: "#ffe3a6"; text: pg.a ? "Last time: " + pg.a.last : "" }
                }
            }
            Btn { objectName: "things"; label: "Choose what is on the screen"; on: app.ready_; onClicked: app.choose("choose") }
            Item {
                width: parent.width; height: 80
                T { x: 4; y: 8; text: "Go online" }
                T { x: 4; y: 42; kind: "small"; width: parent.width - 200; text: "Only to your own Home Assistant" }
                Rectangle {
                    property bool on: app.st !== null && app.st.online
                    anchors.right: parent.right; y: 10; width: 116; height: 60; radius: 30; color: on ? "#ffffff" : "#40000000"; border.width: 2; border.color: "#b0ffffff"
                    Rectangle { width: 44; height: 44; radius: 22; y: 8; x: parent.on ? parent.width - 52 : 8; color: parent.on ? "#1f6db3" : "#ffffff"; Behavior on x { NumberAnimation { duration: 120 } } }
                    MouseArea { objectName: "online"; anchors.fill: parent; onClicked: app.send("online?on=" + (parent.on ? 0 : 1)) }
                }
            }
            Item {
                visible: app.st !== null && app.st.set_up
                width: parent.width; height: 80
                T { x: 4; y: 8; text: "Use the VPN app away from home" }
                T { x: 4; y: 42; kind: "small"; width: parent.width - 140; text: "Needs the app VPN, set up and connected" }
                Rectangle {
                    property bool on: app.st !== null && app.st.vpn === true
                    anchors.right: parent.right; y: 10; width: 116; height: 60; radius: 30; color: on ? "#ffffff" : "#40000000"; border.width: 2; border.color: "#b0ffffff"
                    Rectangle { width: 44; height: 44; radius: 22; y: 8; x: parent.on ? parent.width - 52 : 8; color: parent.on ? "#1f6db3" : "#ffffff"; Behavior on x { NumberAnimation { duration: 120 } } }
                    MouseArea { objectName: "vpn"; anchors.fill: parent; onClicked: app.send("vpn?on=" + (parent.on ? 0 : 1)) }
                }
            }
            T { x: 4; width: parent.width - 8; wrapMode: Text.Wrap; lineHeight: 1.2
                text: !app.st || !app.st.set_up ? "Not signed in" : "At home:  " + (app.st.local || "no address") + "\nFrom outside:  " + (app.st.remote || "no address") }
            Btn { objectName: "address"; visible: app.st !== null && app.st.set_up; label: app.st && app.st.local !== "" && app.st.remote !== "" ? "Change an address" : app.st && app.st.local !== "" ? "Add the address from outside" : "Add the address at home"; onClicked: app.signIn("address") }
            Row {
                spacing: 14
                Btn { objectName: "setup"; label: app.st && app.st.set_up ? "Sign in again" : "Sign in"; onClicked: app.signIn("") }
                Btn { objectName: "forget"; visible: app.st !== null && app.st.set_up; label: pg.sure ? "Tap again to sign out" : "Sign out"; onClicked: if (pg.sure) { pg.sure = false; app.send("forget") } else pg.sure = true }
            }
            T { width: parent.width; kind: "small"; wrapMode: Text.Wrap; lineHeight: 1.15
                text: "Smart Home " + (app.st ? app.st.version : "") + ", unofficial. Your password is not kept. The car's access is kept in the app's folder on the unit, where other homebrew apps can read it. Sign out before you sell the car." }
        }
    }
}
