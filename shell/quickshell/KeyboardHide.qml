import QtQuick
import Quickshell
import Quickshell.Wayland

// A "hide keyboard" button that floats just above the on-screen keyboard (wvkbd), like the ⌄ key on
// an iPad. The window manager says when the keyboard shows and how tall it is (`osk <height>`).
PanelWindow {
    id: win
    anchors { bottom: true }
    margins { bottom: ShellState.oskHeight + 10 }
    implicitWidth: 196
    implicitHeight: 46
    color: "transparent"
    exclusionMode: ExclusionMode.Ignore
    visible: ShellState.oskHeight > 0
    WlrLayershell.namespace: "gosaab-oskhide:r23"
    WlrLayershell.layer: WlrLayer.Overlay
    WlrLayershell.keyboardFocus: WlrKeyboardFocus.None

    Rectangle {
        id: pill
        anchors.fill: parent
        radius: height / 2
        color: area.pressed ? Qt.rgba(1, 1, 1, 0.30) : Qt.rgba(0.11, 0.11, 0.13, 0.62)
        border { color: Qt.rgba(1, 1, 1, 0.22); width: 1 }
        Behavior on color { ColorAnimation { duration: 120 } }
        Row {
            anchors.centerIn: parent
            spacing: 8
            Text { text: "⌄"; color: "white"; font { family: Theme.font; pixelSize: 22; weight: Font.DemiBold }
                   anchors.verticalCenter: parent.verticalCenter; anchors.verticalCenterOffset: -4 }
            Text { text: "Hide keyboard"; color: "white"; font { family: Theme.font; pixelSize: 15; weight: Font.Medium }
                   anchors.verticalCenter: parent.verticalCenter }
        }
        MouseArea {
            id: area
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: ShellState.hideKeyboard()
        }
    }
}
