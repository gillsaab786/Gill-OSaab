import QtQuick
import QtQuick.Effects

// a line icon from icons/, tinted
Item {
    property string name
    property color color: Theme.text
    property int size: 22
    width: size; height: size
    Image {
        id: img
        anchors.fill: parent
        source: parent.name ? "icons/" + parent.name + ".svg" : ""
        sourceSize: Qt.size(parent.size * 2, parent.size * 2)
        smooth: true
        visible: false
    }
    MultiEffect {
        anchors.fill: parent
        source: img
        colorization: 1
        colorizationColor: parent.color
        brightness: 1
    }
}
