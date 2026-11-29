import QtQuick

// A Control Centre level (Display, Sound): its name and icon above a row of blocks with the
// percentage, like the classic Mac pop-up (BlockSlider).
Item {
    id: row
    property string label: ""
    property string icon: "sun"
    property real value: 0.5
    signal moved(real v)
    implicitHeight: 56
    Row {
        spacing: 6
        Icon { name: row.icon; level: row.value; width: 14; height: 14; color: Theme.text; anchors.verticalCenter: parent.verticalCenter }
        Text { text: row.label; color: Theme.text; font { family: Theme.font; pixelSize: 13; weight: Font.DemiBold } }
    }
    BlockSlider {
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: 30
        value: row.value
        onMoved: v => row.moved(v) // (writing row.value would cut it off from the real level)
    }
}
