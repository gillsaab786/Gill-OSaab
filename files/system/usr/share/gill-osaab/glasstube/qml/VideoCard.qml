import QtQuick
import "fmt.js" as F

// a video in a grid: picture, length, title, channel · views · age
Item {
    id: card
    property var v: ({})
    property bool compact: false     // Up next: picture on the left
    signal menu(var v, real x, real y)
    height: compact ? 100 : width * 9 / 16 + 84

    Rectangle {
        anchors.fill: parent; anchors.margins: -6; radius: 20
        color: ma.containsMouse ? Theme.hover : "transparent"
        Behavior on color { ColorAnimation { duration: 140 } }
    }
    RoundImage {
        id: pic
        width: card.compact ? 168 : card.width
        height: width * 9 / 16
        radius: card.compact ? 12 : 16
        source: card.v.thumbnail || ""
        scale: ma.pressed ? 0.97 : 1
        Behavior on scale { NumberAnimation { duration: 140 } }
        Rectangle {
            visible: !!card.v.duration || !!card.v.live
            anchors { right: parent.right; bottom: parent.bottom; margins: 7 }
            radius: 7; height: 21; width: dur.implicitWidth + 12
            color: card.v.live ? Theme.accent : Qt.rgba(0, 0, 0, 0.72)
            Text { id: dur; anchors.centerIn: parent; color: "white"; font.family: Theme.font; font.pixelSize: 12; font.weight: Font.DemiBold
                   text: card.v.live ? "LIVE" : F.time(card.v.duration) }
        }
        Rectangle {  // how far you got
            property real done: card.v.id && tube.settings.resume ? (App.positions[card.v.id] || 0) / Math.max(1, card.v.duration || 0) : 0
            visible: done > 0 && done < 1
            anchors { left: parent.left; bottom: parent.bottom; leftMargin: 10; bottomMargin: 4 }
            width: (parent.width - 20) * done; height: 3; radius: 2; color: Theme.accent
        }
    }
    Column {
        x: card.compact ? pic.width + 12 : 2
        y: card.compact ? 0 : pic.height + 10
        width: card.width - x - 30
        spacing: 4
        Text {
            width: parent.width; text: card.v.title || ""
            color: Theme.text; font.family: Theme.font; font.pixelSize: card.compact ? 14 : 15.5; font.weight: Font.DemiBold
            wrapMode: Text.Wrap; maximumLineCount: 2; elide: Text.ElideRight; lineHeight: 1.08
        }
        Text {
            width: parent.width; text: F.meta(card.v)
            color: Theme.sub; font.family: Theme.font; font.pixelSize: 13
            wrapMode: card.compact ? Text.Wrap : Text.NoWrap; maximumLineCount: 2; elide: Text.ElideRight
        }
    }
    MouseArea {
        id: ma
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        cursorShape: Qt.PointingHandCursor
        onClicked: (m) => m.button === Qt.RightButton ? card.menu(card.v, m.x, m.y) : App.play(card.v)
        onPressAndHold: (m) => card.menu(card.v, m.x, m.y)
    }
    GlassButton {
        anchors { right: parent.right; bottom: parent.bottom; rightMargin: -6; bottomMargin: card.compact ? 30 : 20 }
        size: 30; icon: "more"; opacity: ma.containsMouse ? 1 : 0.0001
        Behavior on opacity { NumberAnimation { duration: 120 } }
        onClicked: card.menu(card.v, x, y)
    }
}
