import QtQuick

Item {
    id: c
    property string text
    property bool selected: false
    signal clicked()
    width: t.implicitWidth + 28; height: 34
    Glass {
        anchors.fill: parent; radius: height / 2
        color: c.selected ? (Theme.dark ? "#f5f5f7" : "#15151a") : ma.containsMouse ? Theme.hover : Theme.glass
    }
    Text { id: t; anchors.centerIn: parent; text: c.text; font.family: Theme.font; font.pixelSize: 14; font.weight: Font.DemiBold
           color: c.selected ? (Theme.dark ? "#15151a" : "white") : Theme.text }
    MouseArea { id: ma; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: c.clicked() }
}
