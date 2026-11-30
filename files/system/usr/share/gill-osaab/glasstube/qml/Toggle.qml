import QtQuick

// iOS-style switch
Item {
    id: s
    property bool checked
    signal toggled(bool on)
    width: 52; height: 32
    Rectangle {
        anchors.fill: parent; radius: height / 2
        color: s.checked ? Theme.good : (Theme.dark ? Qt.rgba(1, 1, 1, 0.16) : Qt.rgba(0, 0, 0, 0.12))
        Behavior on color { ColorAnimation { duration: 160 } }
    }
    Rectangle {
        width: 28; height: 28; radius: 14; y: 2
        x: s.checked ? s.width - width - 2 : 2
        color: "white"
        border.color: Qt.rgba(0, 0, 0, 0.06)
        Behavior on x { NumberAnimation { duration: 180; easing.type: Easing.OutBack; easing.overshoot: 1.2 } }
    }
    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: s.toggled(!s.checked) }
}
