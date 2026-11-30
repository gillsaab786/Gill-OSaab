import QtQuick

// a Liquid Glass pane: see-through fill, light rim, a sheen across the top and a soft edge below
Rectangle {
    id: g
    property bool strong: false
    radius: 22
    color: strong ? Theme.glassStrong : Theme.glass
    border.width: 1
    border.color: Theme.stroke
    Rectangle {
        anchors.fill: parent
        anchors.margins: 1
        radius: Math.max(0, g.radius - 1)
        gradient: Gradient {
            GradientStop { position: 0.0; color: Theme.sheen }
            GradientStop { position: 0.38; color: "transparent" }
            GradientStop { position: 1.0; color: Qt.rgba(0, 0, 0, Theme.dark ? 0.12 : 0.02) }
        }
    }
}
