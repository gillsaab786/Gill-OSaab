import QtQuick
import Quickshell
import Quickshell.Io
import Quickshell.Wayland
import Quickshell.Widgets

// Launchpad: every app in one grid that scrolls up and down, over frosted glass (Super+G, or the Dock).
PanelWindow {
    id: pad
    visible: ShellState.launchpad || stage.opacity > 0.01
    anchors { top: true; left: true; right: true; bottom: true }
    color: "transparent"
    exclusionMode: ExclusionMode.Ignore
    WlrLayershell.namespace: "gosaab-launchpad"
    WlrLayershell.layer: WlrLayer.Overlay
    WlrLayershell.keyboardFocus: ShellState.launchpad ? WlrKeyboardFocus.Exclusive : WlrKeyboardFocus.None

    readonly property int columns: width > 1600 ? 7 : width > 1000 ? 6 : 5
    readonly property int rows: height > 900 ? 5 : 4
    readonly property int perPage: columns * rows
    readonly property string query: search.text.trim().toLowerCase()
    property bool showHidden: false // "Hidden apps" view: only the apps you hid, to unhide them
    readonly property int hiddenCount: DesktopEntries.applications.values.filter(e => !Theme.helperApp(e) && Theme.isHidden(e.id)).length
    onHiddenCountChanged: if (hiddenCount === 0) showHidden = false
    // 3D shelf: games and emulators set to 3D in Settings > Glasses
    property bool show3d: false
    readonly property var apps: DesktopEntries.applications.values
        .filter(e => !Theme.helperApp(e) && Theme.isHidden(e.id) === showHidden
                 && (!show3d || ShellState.glasses3dApps.indexOf(e.id.toLowerCase()) >= 0)
                 && (query === "" || e.name.toLowerCase().includes(query)
                 || e.keywords.some(k => k.toLowerCase().includes(query))))
        .sort((a, b) => a.name.localeCompare(b.name))
    readonly property int pages: Math.max(1, Math.ceil(apps.length / perPage))
    property int page: 0
    property int selected: -1 // highlighted app (controller D-pad / arrow keys), -1 = none
    onQueryChanged: { page = 0; selected = query === "" ? -1 : 0 }
    function moveSelection(dx, dy) {
        if (apps.length === 0) return
        let i = selected < 0 ? 0 : selected + dx + dy * columns
        i = Math.max(0, Math.min(apps.length - 1, i))
        selected = i
    }

    function open(e, from) {
        if (from) ShellState.launchFrom(from, pad.screen ? pad.screen.x : 0, pad.screen ? pad.screen.y : 0, 72)
        e.execute()
        ShellState.launchpad = false
    }

    Connections {
        target: ShellState
        function onLaunchpadChanged() { if (ShellState.launchpad) { search.text = ""; pad.page = 0; grid.positionViewAtBeginning(); pad.showHidden = false; pad.show3d = ShellState.glassesConnected && ShellState.stereo; search.forceActiveFocus() } }
    }

    Rectangle {
        id: stage
        anchors.fill: parent
        color: Qt.rgba(0.03, 0.03, 0.06, 0.38)
        opacity: ShellState.launchpad ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.normal; easing.type: Easing.OutCubic } }

        MouseArea { // click empty space to close; scrolling beside the grid scrolls it too
            anchors.fill: parent
            onClicked: ShellState.launchpad = false
            onWheel: w => {
                const dy = w.pixelDelta.y !== 0 ? w.pixelDelta.y : w.angleDelta.y / 120 * 90
                grid.contentY = Math.max(grid.originY, Math.min(grid.originY + grid.contentHeight - grid.height, grid.contentY - dy))
            }
        }

        Rectangle { // search field
            id: searchBox
            anchors { horizontalCenter: parent.horizontalCenter; top: parent.top; topMargin: 60 }
            width: 260; height: 32; radius: 9
            color: Qt.rgba(1, 1, 1, 0.14)
            border { color: Qt.rgba(1, 1, 1, 0.12); width: 1 }
            Icon { id: glass; name: "search"; width: 14; height: 14; color: Theme.subtext
                anchors { left: parent.left; leftMargin: 10; verticalCenter: parent.verticalCenter } }
            TextInput {
                id: search
                anchors { left: glass.right; leftMargin: 8; right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter }
                color: Theme.text; font { family: Theme.font; pixelSize: 14 }
                Text { visible: !search.text; text: "Search"; color: Theme.subtext; font: search.font }
                Keys.onEscapePressed: { if (search.text) search.text = ""; else ShellState.launchpad = false }
                Keys.onReturnPressed: if (pad.apps.length) pad.open(pad.apps[Math.max(0, pad.selected)])
                Keys.onRightPressed: pad.moveSelection(1, 0)
                Keys.onLeftPressed: pad.moveSelection(-1, 0)
                Keys.onUpPressed: pad.moveSelection(0, -1)
                Keys.onDownPressed: pad.moveSelection(0, 1)
            }
        }

        Rectangle { // "3D Games": the 3D shelf (opens by itself when the glasses are in 3D)
            visible: ShellState.glasses3dApps.length > 0
            anchors { right: searchBox.left; rightMargin: 12; verticalCenter: searchBox.verticalCenter }
            width: shelfLabel.implicitWidth + 24; height: 32; radius: 16
            color: pad.show3d ? Theme.accent : shelfMouse.containsMouse ? Qt.rgba(1, 1, 1, 0.22) : Qt.rgba(1, 1, 1, 0.12)
            border { color: Qt.rgba(1, 1, 1, 0.12); width: 1 }
            Behavior on color { ColorAnimation { duration: Theme.fast } }
            Text { id: shelfLabel; anchors.centerIn: parent; color: pad.show3d ? Theme.onAccent : "white"; font { family: Theme.font; pixelSize: 13; weight: Font.Medium }
                text: pad.show3d ? "All apps" : "3D Games" }
            MouseArea { id: shelfMouse; anchors.fill: parent; hoverEnabled: true
                onClicked: { pad.show3d = !pad.show3d; pad.showHidden = false; pad.page = 0; ShellState.haptic("tick") } }
        }
        Rectangle { // "Hidden apps (n)": see and unhide the apps you hid
            visible: pad.hiddenCount > 0
            anchors { left: searchBox.right; leftMargin: 12; verticalCenter: searchBox.verticalCenter }
            width: hiddenLabel.implicitWidth + 24; height: 32; radius: 16
            color: pad.showHidden ? Theme.accent : hiddenMouse.containsMouse ? Qt.rgba(1, 1, 1, 0.22) : Qt.rgba(1, 1, 1, 0.12)
            border { color: Qt.rgba(1, 1, 1, 0.12); width: 1 }
            Behavior on color { ColorAnimation { duration: Theme.fast } }
            Text { id: hiddenLabel; anchors.centerIn: parent; color: pad.showHidden ? Theme.onAccent : "white"; font { family: Theme.font; pixelSize: 13; weight: Font.Medium }
                text: pad.showHidden ? "Done" : "Hidden apps (" + pad.hiddenCount + ")" }
            MouseArea { id: hiddenMouse; anchors.fill: parent; hoverEnabled: true
                onClicked: { pad.showHidden = !pad.showHidden; pad.page = 0; ShellState.haptic("tick") } }
        }
        Text {
            visible: pad.showHidden
            anchors { horizontalCenter: parent.horizontalCenter; top: searchBox.bottom; topMargin: 12 }
            text: "Hidden apps don't show in Launchpad or Spotlight. Right-click or hold one to unhide it."
            color: Qt.rgba(1, 1, 1, 0.75); font { family: Theme.font; pixelSize: 13 }
        }

        Item {
            id: viewport
            anchors { left: parent.left; right: parent.right; top: searchBox.bottom; topMargin: 40; bottom: dots.top; bottomMargin: 24 }
            clip: true
            // the zoom-in as Launchpad opens, like macOS
            scale: ShellState.launchpad ? 1 : 1.08
            Behavior on scale { NumberAnimation { duration: Theme.normal + 60; easing.type: Easing.OutCubic } }

            // one continuous grid that scrolls up and down (flick with a finger, wheel or two fingers)
            GridView {
                id: grid
                readonly property real cellW: Math.min(150, (viewport.width - 200) / pad.columns)
                readonly property real cellH: Math.min(150, viewport.height / pad.rows)
                width: cellW * pad.columns
                anchors { top: parent.top; bottom: parent.bottom; horizontalCenter: parent.horizontalCenter }
                cellWidth: cellW; cellHeight: cellH
                model: pad.apps
                boundsBehavior: Flickable.DragAndOvershootBounds
                flickDeceleration: 2600
                maximumFlickVelocity: 5200
                cacheBuffer: 600
                currentIndex: pad.selected
                onCurrentIndexChanged: if (currentIndex >= 0) positionViewAtIndex(currentIndex, GridView.Contain)
                delegate: Item {
                    id: cell
                    required property var modelData
                    required property int index
                    width: grid.cellW; height: grid.cellH
                    opacity: pad.showHidden ? 0.75 : 1
                    z: appMouse.containsMouse ? 1 : 0
                    Rectangle { // controller / keyboard highlight: glass pill around the app
                        anchors.fill: parent; anchors.margins: 6; radius: 26
                        color: Qt.rgba(1, 1, 1, 0.16)
                        visible: pad.selected === cell.index
                        GlassRim { radius: 26 }
                    }
                    Column {
                        anchors.centerIn: parent
                        spacing: 8
                        IconTile {
                            anchors.horizontalCenter: parent.horizontalCenter
                            width: 72; height: 72
                            source: Theme.icon(cell.modelData.icon, "application-x-executable"); label: Theme.displayName(cell.modelData)
                            // grows clearly under the pointer (it was a barely-visible 6%)
                            scale: appMouse.pressed ? 0.9 : appMouse.containsMouse ? 1.24 : 1
                            Behavior on scale { SpringAnimation { spring: 4.5; damping: 0.32; epsilon: 0.002 } }
                        }
                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter
                            width: Math.min(implicitWidth, cell.width - 12)
                            text: Theme.displayName(cell.modelData); color: "white"; elide: Text.ElideRight
                            horizontalAlignment: Text.AlignHCenter
                            font { family: Theme.font; pixelSize: 13 }
                            style: Text.Raised; styleColor: Qt.rgba(0, 0, 0, 0.35)
                        }
                    }
                    MouseArea {
                        id: appMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        // right-click or hold (touch): Hide / App Info / Keep in Dock
                        onPressAndHold: ShellState.openAppMenu(cell.modelData, cell, "launchpad")
                        onClicked: m => {
                            if (m.button === Qt.RightButton) ShellState.openAppMenu(cell.modelData, cell, "launchpad")
                            else pad.open(cell.modelData, cell)
                        }
                    }
                }
            }
            Rectangle { // scroll position, while there is more than a screenful
                visible: grid.contentHeight > grid.height + 2
                anchors.right: grid.right; anchors.rightMargin: -24
                width: 4; radius: 2; color: Qt.rgba(1, 1, 1, 0.45)
                height: Math.max(30, grid.height * grid.height / Math.max(1, grid.contentHeight))
                y: (grid.height - height) * Math.max(0, Math.min(1, grid.contentY / Math.max(1, grid.contentHeight - grid.height)))
                opacity: grid.moving ? 1 : 0.35
                Behavior on opacity { NumberAnimation { duration: Theme.normal } }
            }
        }

        Item { // where the page dots were: the grid ends above the Dock
            id: dots
            anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 110 }
            width: 1; height: 1
        }
    }

    IpcHandler {
        target: "launchpad"
        function toggle(): void { ShellState.toggle("launchpad") }
        function showHiddenApps(on: bool): void { pad.showHidden = on }
        function count(): int { return pad.apps.length }
    }
}
