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
    // what's shown: the finger's level while dragging, else `value` as the system reports it. (Writing
    // to `value` broke its binding, so the blocks froze while brightness and volume kept changing.)
    property real held: -1
    readonly property real shown: held >= 0 ? held : value
    readonly property int lit: muted ? 0 : Math.round(Math.max(0, Math.min(1, shown)) * blocks)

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
        text: bs.text !== "" ? bs.text : bs.muted ? "Off" : Math.round(Math.max(0, Math.min(1, bs.shown)) * 100) + bs.suffix
        color: Theme.text
        font { family: Theme.font; pixelSize: 13; weight: Font.DemiBold; features: { "tnum": 1 } }
    }
    MouseArea {
        id: drag
        anchors.fill: row
        property int lastLit: -1
        function set(x) {
            const v = Math.max(0, Math.min(1, x / width))
            bs.held = v
            if (bs.lit !== lastLit) { // a tick for every block, a firmer one at the ends
                ShellState.haptic(bs.lit === 0 || bs.lit === bs.blocks ? "toggle" : "tick")
                lastLit = bs.lit
            }
            bs.moved(v)
        }
        onPressed: m => { bs.forceActiveFocus(); set(m.x) }
        onPositionChanged: m => { if (pressed) set(m.x) }
        onReleased: release.restart()
        onCanceled: release.restart()
        onWheel: w => step(w.angleDelta.y > 0 ? 1 : -1)
    }
    // after letting go, show what the system reports again (a moment later, once it has caught up)
    Timer { id: release; interval: 600; onTriggered: bs.held = -1 }
    function step(d) {
        const v = Math.max(0, Math.min(1, (lit + d) / blocks))
        held = v
        release.restart()
        ShellState.haptic("tick")
        moved(v)
    }
    Keys.onLeftPressed: step(-1)
    Keys.onRightPressed: step(1)
}
