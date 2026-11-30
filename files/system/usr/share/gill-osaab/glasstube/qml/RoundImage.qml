import QtQuick
import QtQuick.Effects

// a picture with rounded corners
Item {
    id: r
    property alias source: img.source
    property real radius: 14
    property alias status: img.status
    property alias fillMode: img.fillMode
    Rectangle { anchors.fill: parent; radius: r.radius; color: Theme.dark ? Qt.rgba(1, 1, 1, 0.06) : Qt.rgba(0, 0, 0, 0.06) }
    Image {
        id: img
        anchors.fill: parent
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        cache: true
        visible: false
        sourceSize.width: Math.min(640, r.width * 2)
    }
    Rectangle { id: mask; anchors.fill: parent; radius: r.radius; visible: false; layer.enabled: true; layer.smooth: true }
    MultiEffect {
        anchors.fill: parent
        source: img
        maskEnabled: true
        maskSource: mask
        opacity: img.status === Image.Ready ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 220 } }
    }
}
