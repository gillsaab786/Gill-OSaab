import QtQuick

// round glass button with an icon (and an optional label)
Item {
    id: b
    property string icon
    property string text
    property bool active: false
    property bool accent: false
    property int size: 40
    property int iconSize: Math.round(size * 0.5)
    property color tint: accent || active ? "white" : Theme.text
    signal clicked()
    implicitWidth: text ? row.implicitWidth + 30 : size
    implicitHeight: size
    width: implicitWidth; height: implicitHeight
    Glass {
        anchors.fill: parent
        radius: height / 2
        color: b.accent ? "transparent" : b.active ? Qt.rgba(1, 1, 1, Theme.dark ? 0.22 : 0.9) : Theme.glass
        Rectangle {
            anchors.fill: parent; radius: parent.radius; visible: b.accent
            gradient: Gradient { orientation: Gradient.Horizontal
                GradientStop { position: 0; color: Theme.accent } GradientStop { position: 1; color: Theme.accent2 } }
        }
        Rectangle { anchors.fill: parent; radius: parent.radius; color: ma.pressed ? Theme.pressed : ma.containsMouse ? Theme.hover : "transparent" }
    }
    Row {
        id: row
        anchors.centerIn: parent
        spacing: 7
        Icon { name: b.icon; size: b.iconSize; color: b.active && !b.accent ? (Theme.dark ? "white" : Theme.text) : b.tint; visible: b.icon !== ""; anchors.verticalCenter: parent.verticalCenter }
        Text { text: b.text; visible: text !== ""; color: b.active && !b.accent ? Theme.text : b.tint; font.family: Theme.font; font.pixelSize: 14; font.weight: Font.DemiBold; anchors.verticalCenter: parent.verticalCenter }
    }
    scale: ma.pressed ? 0.94 : 1
    Behavior on scale { NumberAnimation { duration: 120; easing.type: Easing.OutQuad } }
    MouseArea { id: ma; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: b.clicked() }
}
