import QtQuick
import QtQuick.Controls

// cards in as many columns as fit; header item on top (chips, channel banner...)
GridView {
    id: g
    property var videos: []
    property bool loading: false
    property string error: ""
    signal retry()
    readonly property int columns: Math.max(1, Math.floor((width - 24) / 330))
    model: videos
    clip: true
    leftMargin: 24; rightMargin: 0; topMargin: 8; bottomMargin: 40
    cellWidth: Math.floor((width - 24) / columns)
    cellHeight: (cellWidth - 24) * 9 / 16 + 104
    boundsBehavior: Flickable.DragAndOvershootBounds
    flickDeceleration: 2600
    maximumFlickVelocity: 7000
    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
    delegate: Item {
        width: g.cellWidth; height: g.cellHeight
        VideoCard { id: vc; x: 0; y: 6; width: parent.width - 24; v: modelData; onMenu: (vv, mx, my) => menu.openFor(vv, vc, mx, my) }
    }
    VideoMenu { id: menu }
    BusyIndicator { anchors.centerIn: parent; running: g.loading && g.count === 0; visible: running }
    Column {
        anchors.centerIn: parent; spacing: 14; width: Math.min(420, g.width - 40)
        visible: !g.loading && g.count === 0 && g.error !== ""
        Text { width: parent.width; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap; text: g.error
               color: Theme.sub; font.family: Theme.font; font.pixelSize: 15 }
        GlassButton { anchors.horizontalCenter: parent.horizontalCenter; text: "Try again"; icon: "history"; onClicked: g.retry() }
    }
}
