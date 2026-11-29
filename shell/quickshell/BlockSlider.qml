import QtQuick

// A level shown as a row of blocks, like the classic Mac volume/brightness pop-up, with the
// percentage beside it. Click or drag anywhere on it; the scroll wheel and arrow keys move a block.
Item {
    id: bs
    property real value: 0.5          // 0..1
    property int blocks: 16
    property bool muted: false
    property string suffix: "%"
    property string text: ""          // shown instead of the percentage (e.g. "15 W")
    signal moved(real v)
    implicitHeight: 30
    activeFocusOnTab: true
    readonly property bool pressed: drag.pressed // a pop-up holding it stays open while you drag
    readonly property int lit: muted ? 0 : Math.round(Math.max(0, Math.min(1, value)) * blocks)

    Row {
        id: row
        anchors { left: parent.left; right: pct.left; rightMargin: 10; verticalCenter: parent.verticalCenter }
        spacing: 3
        readonly property real cell: (width - spacing * (bs.blocks - 1)) / bs.blocks
        Repeater {
            model: bs.blocks
            Rectangle {
                required property int index
                readonly property bool on: index < bs.lit
                width: row.cell; height: drag.pressed ? 20 : 16
                anchors.verticalCenter: parent.verticalCenter
                radius: 3.5
                color: on ? (Theme.dark ? Qt.rgba(1, 1, 1, 0.94) : Qt.rgba(0.11, 0.11, 0.13, 0.88))
                          : (Theme.dark ? Qt.rgba(1, 1, 1, 0.10) : Qt.rgba(0, 0, 0, 0.07))
                border { width: 1; color: on ? "transparent" : (Theme.dark ? Qt.rgba(1, 1, 1, 0.20) : Qt.rgba(0, 0, 0, 0.16)) }
                Behavior on color { ColorAnimation { duration: 90 } }
                Behavior on height { NumberAnimation { duration: Theme.fast } }
            }
        }
    }
    Text {
        id: pct
        anchors { right: parent.right; verticalCenter: parent.verticalCenter }
        width: 44
        horizontalAlignment: Text.AlignRight
        text: bs.text !== "" ? bs.text : bs.muted ? "Off" : Math.round(Math.max(0, Math.min(1, bs.value)) * 100) + bs.suffix
        color: Theme.text
        font { family: Theme.font; pixelSize: 13; weight: Font.DemiBold; features: { "tnum": 1 } }
    }
    MouseArea {
        id: drag
        anchors.fill: row
        property int lastLit: -1
        function set(x) {
            const v = Math.max(0, Math.min(1, x / width))
            bs.value = v
            if (bs.lit !== lastLit) { // a tick for every block, a firmer one at the ends
                ShellState.haptic(bs.lit === 0 || bs.lit === bs.blocks ? "toggle" : "tick")
                lastLit = bs.lit
            }
            bs.moved(v)
        }
        onPressed: m => { bs.forceActiveFocus(); set(m.x) }
        onPositionChanged: m => { if (pressed) set(m.x) }
        onWheel: w => step(w.angleDelta.y > 0 ? 1 : -1)
    }
    function step(d) {
        value = Math.max(0, Math.min(1, (lit + d) / blocks))
        ShellState.haptic("tick")
        moved(value)
    }
    Keys.onLeftPressed: step(-1)
    Keys.onRightPressed: step(1)
}
