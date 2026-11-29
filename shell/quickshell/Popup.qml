import QtQuick
import Quickshell
import Quickshell.Wayland

// A glass panel that drops down from the top bar with a quick spring (Control Centre, menus...).
PanelWindow {
    id: popup
    property bool open: false
    property int panelWidth: 340
    property bool alignLeft: false
    property bool fromBottom: false // rises from the bottom right corner (Activity) instead
    default property alias content: inner.data

    anchors { top: !fromBottom; bottom: fromBottom; left: alignLeft; right: !alignLeft }
    margins { top: 6; bottom: 10; left: 8; right: 8 }
    implicitWidth: panelWidth
    implicitHeight: Math.max(1, inner.implicitHeight + 28)
    color: "transparent"
    visible: open || panel.opacity > 0.01
    exclusionMode: ExclusionMode.Normal // sit below the menu bar
    WlrLayershell.namespace: "gosaab-popup:r26"
    WlrLayershell.layer: WlrLayer.Overlay

    Rectangle {
        id: panel
        anchors.fill: parent
        radius: 26
        color: Theme.panel
        border { color: Theme.panelBorder; width: 1 }
        opacity: popup.open ? 1 : 0
        scale: popup.open ? 1 : 0.94
        transformOrigin: popup.fromBottom ? Item.BottomRight : popup.alignLeft ? Item.TopLeft : Item.TopRight
        Behavior on opacity { NumberAnimation { duration: Theme.fast; easing.type: Easing.OutCubic } }
        Behavior on scale { SpringAnimation { spring: 4.5; damping: 0.38; epsilon: 0.002 } }
        GlassRim { radius: 26 }
        Column {
            id: inner
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: 14 }
            spacing: 10
            // contents settle in just after the glass (macOS-style)
            opacity: popup.open ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: Theme.normal; easing.type: Easing.OutCubic } }
            transform: Translate {
                y: popup.open ? 0 : (popup.fromBottom ? 10 : -10)
                Behavior on y { SpringAnimation { spring: 4; damping: 0.42; epsilon: 0.05 } }
            }
        }
    }
}
