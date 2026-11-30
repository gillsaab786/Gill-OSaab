import QtQuick

// the seek bar: played (coral→purple), buffered, chapter gaps, SponsorBlock parts in green
Item {
    id: sb
    property real duration: 0
    property real position: 0
    property real buffered: 0
    property var chapters: []
    property var segments: []
    signal seek(real t)
    signal dragging()
    height: 22
    readonly property real shown: drag.pressed ? drag.at : (duration ? position / duration : 0)
    readonly property real thick: drag.pressed || drag.containsMouse ? 7 : 4

    Item {
        id: track
        anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter }
        height: sb.thick
        Behavior on height { NumberAnimation { duration: 120 } }
        Rectangle { anchors.fill: parent; radius: height / 2; color: Qt.rgba(1, 1, 1, 0.25) }
        Rectangle { height: parent.height; radius: height / 2; color: Qt.rgba(1, 1, 1, 0.35)
                    width: sb.duration ? parent.width * Math.min(1, (sb.position + sb.buffered) / sb.duration) : 0 }
        Repeater {
            model: sb.segments
            Rectangle { height: parent.height; color: "#34c759"; opacity: 0.85
                        x: sb.duration ? parent.width * modelData.start / sb.duration : 0
                        width: sb.duration ? Math.max(2, parent.width * (modelData.end - modelData.start) / sb.duration) : 0 }
        }
        Rectangle {
            height: parent.height; radius: height / 2; width: parent.width * sb.shown
            gradient: Gradient { orientation: Gradient.Horizontal
                GradientStop { position: 0; color: Theme.accent } GradientStop { position: 1; color: Theme.accent2 } }
        }
        Repeater {
            model: sb.chapters
            Rectangle { visible: index > 0 && sb.duration > 0; width: 2; height: parent.height; color: "black"; opacity: 0.6
                        x: sb.duration ? parent.width * modelData.start / sb.duration - 1 : 0 }
        }
        Rectangle {
            width: drag.pressed ? 18 : 13; height: width; radius: width / 2; color: "white"
            anchors.verticalCenter: parent.verticalCenter
            x: parent.width * sb.shown - width / 2
            Behavior on width { NumberAnimation { duration: 120 } }
        }
    }
    MouseArea {
        id: drag
        anchors { fill: parent; topMargin: -10; bottomMargin: -10 }
        hoverEnabled: true
        preventStealing: true
        property real at: 0
        function f(x) { return Math.max(0, Math.min(1, x / width)) }
        onPressed: (m) => { at = f(m.x); sb.dragging() }
        onPositionChanged: (m) => { if (pressed) { at = f(m.x); sb.dragging() } }
        onReleased: sb.seek(at * sb.duration)
    }
}
