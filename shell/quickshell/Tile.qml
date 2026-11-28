import QtQuick

// A Control Centre toggle: round icon that lights up blue when on, with a label.
Rectangle {
    id: tile
    property string icon: "dot"
    property string label: ""
    property string detail: ""
    property bool on: false
    signal toggled()
    // double-click (or press and hold with a finger) opens this setting's page in Gill(OS) Settings
    property string settingsPage: ""
    implicitHeight: 68
    radius: 34
    scale: mouse.pressed ? 0.95 : 1
    Behavior on scale { SpringAnimation { spring: 5; damping: 0.38; epsilon: 0.002 } }
    color: mouse.containsMouse ? Theme.tileHover : Theme.tile
    Behavior on color { ColorAnimation { duration: Theme.fast } }
    Row {
        anchors { left: parent.left; leftMargin: 10; verticalCenter: parent.verticalCenter }
        spacing: 9
        Rectangle {
            id: bubble
            width: 40; height: 40; radius: 20
            color: tile.on ? Theme.accent : Qt.rgba(1, 1, 1, 0.14)
            Behavior on color { ColorAnimation { duration: Theme.normal } }
            // a little "pop" when it turns on, like iOS Control Centre
            SequentialAnimation on scale {
                id: pop
                running: false
                NumberAnimation { to: 1.16; duration: 110; easing.type: Easing.OutQuad }
                SpringAnimation { to: 1; spring: 5; damping: 0.3; epsilon: 0.002 }
            }
            Icon { anchors.centerIn: parent; name: tile.icon; width: 21; height: 21; color: tile.on ? Theme.onAccent : "white" }
        }
        Column {
            anchors.verticalCenter: parent.verticalCenter
            Text { text: tile.label; color: Theme.text; font { family: Theme.font; pixelSize: 14; weight: Font.DemiBold } }
            Text { visible: text !== ""; text: tile.detail; color: Theme.subtext; font { family: Theme.font; pixelSize: 12 } }
        }
    }
    GlassRim { radius: 34; strength: 0.6 }
    onOnChanged: if (on) pop.restart()
    function openSettings() {
        if (settingsPage === "") return
        ShellState.haptic("toggle")
        ShellState.closeAll()
        ShellState.run("gosaab-settings " + settingsPage)
    }
    // a single click waits a moment so a double-click can open Settings without flipping the switch
    Timer { id: single; interval: settingsPage !== "" ? 230 : 0; onTriggered: { ShellState.haptic("toggle"); tile.toggled() } }
    MouseArea { id: mouse; anchors.fill: parent; hoverEnabled: true
        property bool held: false
        onPressed: held = false
        onPressAndHold: { held = true; single.stop(); tile.openSettings() }
        onClicked: if (!held) { if (tile.settingsPage === "") { ShellState.haptic("toggle"); tile.toggled() } else single.restart() }
        onDoubleClicked: { single.stop(); tile.openSettings() } }
}
