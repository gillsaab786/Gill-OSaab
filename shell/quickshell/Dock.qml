import QtQuick
import Quickshell
import Quickshell.Wayland
import Quickshell.Widgets
import Qt.labs.folderlistmodel

// The Dock: pinned + running apps, magnifies under the pointer, bounces on launch.
PanelWindow {
    id: dock
    property var modelData
    screen: modelData
    anchors.bottom: true
    // as many apps as you like: past the screen's width the whole Dock shrinks to fit, like macOS
    readonly property real fit: Math.min(1, ((modelData ? modelData.width : 1920) - 40) / Math.max(1, shelf.width))
    // room for the magnified icons from the start: the window doesn't resize while the pointer moves
    // over the Dock (resizing it every frame made the Dock jump)
    implicitWidth: Math.min(modelData ? modelData.width : 1920,
                            Math.max(400, (restWidth + 16 + (Theme.dockMagnified - Theme.dockIcon) * 3) * fit + 160))
    implicitHeight: Theme.dockMagnified + 36 + (Theme.dockLabels ? 44 : 0) // room for names over magnified icons
    exclusiveZone: Theme.dockIcon + 22
    exclusionMode: ExclusionMode.Normal
    color: "transparent"
    WlrLayershell.namespace: "gosaab-dock:r28"
    WlrLayershell.layer: WlrLayer.Top
    mask: Region { item: hitArea }

    // Apps kept in the Dock (right-click an app > Keep in Dock); running apps follow them.
    readonly property var pinned: {
        const apps = DesktopEntries.applications.values // re-evaluates once app scanning finishes
        return Theme.dockApps.map(id => apps.find(e => e.id === id)).filter(e => e)
    }
    readonly property var windows: ToplevelManager.toplevels.values
    readonly property var running: {
        const seen = {}
        const out = []
        for (const w of windows) {
            const e = DesktopEntries.heuristicLookup(w.appId)
            const key = e ? e.id : w.appId
            if (seen[key] || pinned.some(p => p.id === key)) continue
            seen[key] = true
            out.push({ entry: e, appId: w.appId })
        }
        return out
    }
    function windowsFor(entry, appId) {
        return windows.filter(w => {
            const e = DesktopEntries.heuristicLookup(w.appId)
            return entry ? (e && e.id === entry.id) : w.appId === appId
        })
    }

    property real oskAway: ShellState.oskHeight > 0 ? Theme.dockIcon + 60 : 0
    Behavior on oskAway { NumberAnimation { duration: Theme.normal; easing.type: Easing.OutCubic } }
    property real mouseX: -1000 // pointer along the Dock *at rest* (see DockItem's magnification)
    property real magnify: 0    // 0 at rest .. 1 while the pointer is over the Dock (eases in and out)
    Behavior on magnify { NumberAnimation { duration: 170; easing.type: Easing.OutCubic } }
    property real restWidth: 1

    Item { // where the Dock takes clicks: the shelf plus room for magnified icons
        id: hitArea
        x: shelf.x + shelf.width * (1 - dock.fit) / 2
        width: ShellState.oskHeight > 0 ? 0 : shelf.width * dock.fit // no clicks while it's away
        y: shelf.y + shelf.height * (1 - dock.fit) - (Theme.dockMagnified - Theme.dockIcon) * dock.fit
        height: (shelf.height + (Theme.dockMagnified - Theme.dockIcon)) * dock.fit
        z: 10
        // The pointer along the Dock drives the magnification. A HoverHandler sees the pointer even over
        // the icons' own mouse areas (a plain MouseArea under them only got moves now and then, so the
        // zoom worked "sometimes")
        HoverHandler {
            id: hover
            // measured from the Dock's middle (which never moves), in the at-rest layout: icons growing
            // under the pointer don't feed back into where it is
            onPointChanged: if (hovered) {
                const wx = hitArea.mapToItem(null, point.position.x, point.position.y).x
                dock.mouseX = dock.restWidth / 2 + (wx - dock.width / 2) / Math.max(0.1, dock.fit)
            }
            onHoveredChanged: dock.magnify = hovered ? 1 : 0
        }
    }

    Rectangle {
        id: shelf
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 8 }
        width: items.width + 16
        height: Theme.dockIcon + 14
        radius: 28
        color: Theme.dock
        scale: dock.fit
        transformOrigin: Item.Bottom
        GlassRim { radius: 28 }
        // rises in on arrival; slides away while the on-screen keyboard is up (it covered the keys)
        transform: Translate { y: (1 - ShellState.intro) * (Theme.dockIcon + 40) + dock.oskAway }
        // apps opening/closing: glide; magnifying: follow the icons exactly
        Behavior on width { enabled: dock.magnify <= 0.001; NumberAnimation { duration: Theme.normal; easing.type: Easing.OutCubic } }


        Row {
            id: items
            anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 7 }
            spacing: 6
            onWidthChanged: if (dock.magnify <= 0.001) dock.restWidth = width
            Component.onCompleted: dock.restWidth = width
            DockItem { // Launchpad: every app, iPad style
                builtinIcon: "launchpad"
                label: "Launchpad"
                pointerX: dock.mouseX; magnify: dock.magnify
                onActivated: ShellState.toggle("launchpad")
            }
            Repeater {
                model: dock.pinned
                DockItem {
                    id: pinnedItem
                    entry: modelData
                    onMenuRequested: ShellState.openAppMenu(modelData, pinnedItem, "dock")
                    dockWindow: dock
                    windows: dock.windowsFor(modelData, "")
                    pointerX: dock.mouseX; magnify: dock.magnify
                }
            }
            Rectangle { // macOS-style divider before apps you opened that aren't kept in the Dock
                visible: dock.running.length > 0
                width: 1; height: Theme.dockIcon - 14
                anchors.bottom: parent.bottom; anchors.bottomMargin: 7
                color: Theme.dark ? Qt.rgba(1, 1, 1, 0.28) : Qt.rgba(0, 0, 0, 0.18)
            }
            Repeater { // recently opened apps that aren't kept in the Dock
                model: dock.running
                DockItem {
                    id: runningItem
                    entry: modelData.entry
                    onMenuRequested: ShellState.openAppMenu(modelData.entry, runningItem, "dock")
                    appId: modelData.appId
                    dockWindow: dock
                    windows: dock.windowsFor(modelData.entry, modelData.appId)
                    pointerX: dock.mouseX; magnify: dock.magnify
                }
            }
            Rectangle { // macOS-style divider before Downloads and Trash
                width: 1; height: Theme.dockIcon - 14
                anchors.bottom: parent.bottom; anchors.bottomMargin: 7
                color: Theme.dark ? Qt.rgba(1, 1, 1, 0.28) : Qt.rgba(0, 0, 0, 0.18)
            }
            Repeater { // minimised windows, as pictures (the window manager draws them into these slots)
                model: dock.windows.filter(w => w.minimized)
                Item {
                    id: thumbSlot
                    required property var modelData
                    // magnifies with the icons beside it (the window manager draws the picture into it)
                    property real restCentre: 0
                    readonly property real centreNow: x + Theme.dockIcon * 1.35 / 2 // read at rest only
                    onCentreNowChanged: if (dock.magnify <= 0.001) restCentre = centreNow
                    Component.onCompleted: restCentre = centreNow
                    readonly property real reach: Theme.dockIcon * 2.4
                    readonly property real dist: Math.abs(dock.mouseX - restCentre)
                    readonly property real zoom: dock.magnify * (dist > reach ? 0 : Math.pow((Math.cos(dist / reach * Math.PI) + 1) / 2, 1.3))
                    readonly property real grow: 1 + (Theme.dockMagnified / Theme.dockIcon - 1) * zoom
                    width: Math.round(Theme.dockIcon * 1.35 * grow); height: Math.round(Theme.dockIcon * grow)
                    anchors.bottom: parent.bottom
                    property string last: ""
                    function publish() {
                        const a = thumbSlot.mapToItem(null, 0, 0), b = thumbSlot.mapToItem(null, width, height)
                        const r = Qt.rect(Math.round(a.x), Math.round(a.y), Math.round(b.x - a.x), Math.round(b.y - a.y))
                        const key = r.x + "," + r.y + "," + r.width + "," + r.height
                        if (key !== last) { last = key; modelData.setRectangle(dock, r) }
                    }
                    // follow the Dock every frame while it magnifies (smooth), now and then otherwise
                    FrameAnimation { running: dock.magnify > 0.001; onTriggered: thumbSlot.publish() }
                    Timer { interval: 150; running: dock.magnify <= 0.001; repeat: true; onTriggered: thumbSlot.publish() }
                    MouseArea {
                        anchors.fill: parent
                        onClicked: { thumbSlot.modelData.activate(); ShellState.haptic("tick") }
                    }
                }
            }
            DockItem { // Downloads: click for a fan of the newest files
                id: downloadsItem
                builtinIcon: "downloads"
                label: "Downloads"
                pointerX: dock.mouseX; magnify: dock.magnify
                onActivated: ShellState.dockPopup = ShellState.dockPopup === "downloads" ? "" : "downloads"
                onMenuRequested: ShellState.run("xdg-open \"$HOME/Downloads\"")
            }
            DockItem { // Trash, always last: drop files on it; right-click to empty
                id: trashItem
                builtinIcon: "trash"
                label: "Trash"
                pointerX: dock.mouseX; magnify: dock.magnify
                trashFull: trashFolder.count > 0
                onActivated: ShellState.run("gio open trash:/// || xdg-open trash:///")
                onMenuRequested: ShellState.dockPopup = ShellState.dockPopup === "trash" ? "" : "trash"
                onFilesDropped: urls => Quickshell.execDetached(["gio", "trash"].concat(urls.map(u => u.toString())))
            }
        }
    }

    readonly property string home: Quickshell.env("HOME") || "/tmp"
    FolderListModel {
        id: trashFolder
        folder: "file://" + dock.home + "/.local/share/Trash/files"
        showHidden: true
        showDotAndDotDot: false
        property int seen: -1
        onCountChanged: {
            // something was deleted (from Files, a drop on the Trash, anywhere): a page pours into the bin
            if (seen >= 0 && count > seen && status === FolderListModel.Ready) dock.fileIntoTrash()
            seen = count
        }
        onStatusChanged: if (status === FolderListModel.Ready && seen < 0) seen = count
    }

    // Tell the window manager where the Trash is (layout coordinates, centre and size), so closed
    // windows pour into it genie-style. The Dock is centred at the bottom of its screen.
    function publishTrash() {
        if (!dock.screen) return
        const p = trashItem.mapToItem(null, trashItem.width / 2, trashItem.height / 2)
        const m = downloadsItem.mapToItem(null, 0, downloadsItem.height / 2) // a new minimised window lands here
        const ox = dock.screen.x + (dock.screen.width - dock.width) / 2, oy = dock.screen.y + dock.screen.height - dock.height
        ShellState.run("printf '%d %d %d %d %d' " + Math.round(ox + p.x) + " " + Math.round(oy + p.y) + " " +
                       Math.round(Theme.dockIcon * dock.fit) + " " + Math.round(ox + m.x) + " " + Math.round(oy + m.y) +
                       " > \"$XDG_RUNTIME_DIR/gosaab-trash\"")
    }
    Timer { id: trashSpot; interval: 400; onTriggered: dock.publishTrash() }
    onWidthChanged: trashSpot.restart()
    onFitChanged: trashSpot.restart()
    Connections { target: shelf; function onWidthChanged() { trashSpot.restart() } }
    Component.onCompleted: trashSpot.restart()
    // A window is pouring into the Trash (the window manager says so): open the lid for it
    Connections {
        target: ShellState
        function onTrashGulp(ms) { trashItem.gulp(ms) }
    }

    // a deleted file: a little page drops into the bin, squeezing in genie-style
    function fileIntoTrash() {
        const p = trashItem.mapToItem(page.parent, trashItem.width / 2, trashItem.height * 0.3)
        page.x = p.x - page.width / 2
        page.targetY = p.y - page.height * 0.2
        trashItem.gulp(620)
        pour.restart()
    }
    Rectangle {
        id: page
        property real targetY: 0
        property real t: 0 // 0 above the bin .. 1 inside it
        width: 30 * dock.fit; height: 38 * dock.fit; radius: 4
        color: "white"
        border.color: Qt.rgba(0.6, 0.65, 0.75, 0.6)
        visible: t > 0 && t < 1
        z: 20
        y: targetY - (1 - t) * 64 * dock.fit
        opacity: t < 0.85 ? 1 : (1 - t) / 0.15
        transform: Scale { // genie: narrows first, then squeezes down into the mouth
            origin.x: page.width / 2; origin.y: page.height
            xScale: 1 - 0.75 * Math.min(1, page.t * 1.6)
            yScale: 1 - 0.85 * Math.max(0, (page.t - 0.35) / 0.65)
        }
        Column {
            anchors.centerIn: parent; spacing: 4 * dock.fit
            Repeater { model: 4; Rectangle { width: page.width * 0.6; height: 2; radius: 1; color: Qt.rgba(0.55, 0.6, 0.7, 0.6) } }
        }
    }
    NumberAnimation { id: pour; target: page; property: "t"; from: 0.001; to: 1; duration: 560; easing.type: Easing.InQuad }
    FolderListModel {
        id: downloads
        folder: "file://" + dock.home + "/Downloads"
        sortField: FolderListModel.Time
        showDotAndDotDot: false
    }
    function fileIcon(name, isDir) {
        if (isDir) return Theme.icon("folder-download", "folder")
        const ext = (name.split(".").pop() || "").toLowerCase()
        const byExt = { pdf: "application-pdf", zip: "package-x-generic", gz: "package-x-generic", xz: "package-x-generic",
            "7z": "package-x-generic", exe: "application-x-ms-dos-executable", msi: "application-x-msi",
            apk: "application-vnd.android.package-archive", png: "image-x-generic", jpg: "image-x-generic",
            jpeg: "image-x-generic", webp: "image-x-generic", gif: "image-x-generic", mp4: "video-x-generic",
            mkv: "video-x-generic", webm: "video-x-generic", mp3: "audio-x-generic", flac: "audio-x-generic",
            iso: "application-x-cd-image", txt: "text-x-generic", doc: "x-office-document", docx: "x-office-document",
            xlsx: "x-office-spreadsheet", pptx: "x-office-presentation" }
        return Theme.icon(byExt[ext] || "text-x-generic", "text-x-generic")
    }

    // The Downloads fan and the Trash menu float above everything (so the click-away layer
    // doesn't cover them)
    PanelWindow {
        id: pop
        screen: dock.modelData
        visible: ShellState.dockPopup !== "" || card.opacity > 0.01
        anchors { bottom: true; left: true }
        readonly property Item anchorItem: ShellState.dockPopup === "trash" ? trashItem : downloadsItem
        readonly property real anchorX: {
            const sw = dock.modelData ? dock.modelData.width : 1920
            const p = anchorItem.mapToItem(null, anchorItem.width / 2, 0)
            return (sw - dock.width) / 2 + p.x
        }
        margins { bottom: Theme.dockIcon + 26; left: Math.max(8, anchorX - implicitWidth / 2) }
        implicitWidth: ShellState.dockPopup === "trash" ? 200 : 340
        implicitHeight: 8 * 60 + 64
        color: "transparent"
        exclusionMode: ExclusionMode.Ignore
        WlrLayershell.layer: WlrLayer.Overlay
        WlrLayershell.namespace: "gosaab-dockpopup"
        WlrLayershell.keyboardFocus: WlrKeyboardFocus.None

        Item {
            id: card
            anchors.fill: parent
            opacity: ShellState.dockPopup !== "" ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: Theme.fast } }
            MouseArea { anchors.fill: parent; onClicked: ShellState.dockPopup = "" } // empty space closes it

            // Trash menu
            Rectangle {
                visible: ShellState.dockPopup === "trash"
                anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                height: 104
                radius: 16
                color: Theme.panel
                GlassRim { radius: 16 }
                Column {
                    anchors { fill: parent; margins: 6 }
                    Repeater {
                        model: [{ t: "Open", c: "gio open trash:/// || xdg-open trash:///" },
                                { t: trashFolder.count > 0 ? "Empty Trash" : "Trash is empty", c: "gio trash --empty" }]
                        Rectangle {
                            required property var modelData
                            required property int index
                            width: parent.width; height: 46; radius: 11
                            color: m.containsMouse && enabled ? Theme.accent : "transparent"
                            enabled: index === 0 || trashFolder.count > 0
                            Text { anchors { left: parent.left; leftMargin: 14; verticalCenter: parent.verticalCenter }
                                text: modelData.t; font { family: Theme.font; pixelSize: 14 }
                                color: m.containsMouse && parent.enabled ? Theme.onAccent : parent.enabled ? Theme.text : Theme.subtext }
                            MouseArea { id: m; anchors.fill: parent; hoverEnabled: true
                                onClicked: { ShellState.run(modelData.c); ShellState.haptic("toggle"); ShellState.dockPopup = "" } }
                        }
                    }
                }
            }

            // Downloads fan: newest file nearest the Dock, rising in a gentle arc
            Item {
                visible: ShellState.dockPopup === "downloads"
                anchors.fill: parent
                Repeater {
                    id: fan
                    model: downloads
                    delegate: Item {
                        id: fanItem
                        required property int index
                        required property string fileName
                        required property url fileUrl
                        required property bool fileIsDir
                        visible: index < 8
                        readonly property real t: index / 7
                        width: card.width - 84; height: 56 // room for the fan's curve and tilt
                        x: (ShellState.dockPopup === "downloads" ? 1 : 0) * (index * index * 1.6)
                        y: card.height - 60 - (ShellState.dockPopup === "downloads" ? index * 60 : 0)
                        rotation: -index * 1.2
                        transformOrigin: Item.Right
                        Behavior on y { SpringAnimation { spring: 4; damping: 0.38; epsilon: 0.3 } }
                        Behavior on x { NumberAnimation { duration: Theme.normal; easing.type: Easing.OutCubic } }
                        Rectangle {
                            anchors { right: icon.left; rightMargin: 8; verticalCenter: parent.verticalCenter }
                            width: Math.min(name.implicitWidth + 22, card.width - 80); height: 28; radius: 14
                            color: fanMouse.containsMouse ? Theme.accent : Theme.panel
                            GlassRim { radius: 14; strength: 0.7 }
                            Text { id: name; anchors.centerIn: parent; width: parent.width - 20; elide: Text.ElideMiddle
                                horizontalAlignment: Text.AlignHCenter
                                text: fanItem.fileName; color: fanMouse.containsMouse ? Theme.onAccent : Theme.text
                                font { family: Theme.font; pixelSize: 12; weight: Font.Medium } }
                        }
                        Item {
                            id: icon
                            anchors { right: parent.right; rightMargin: 4; verticalCenter: parent.verticalCenter }
                            width: 50; height: 50
                            scale: fanMouse.pressed ? 0.9 : fanMouse.containsMouse ? 1.08 : 1
                            Behavior on scale { NumberAnimation { duration: Theme.fast } }
                            readonly property string src: dock.fileIcon(fanItem.fileName, fanItem.fileIsDir)
                            IconImage { anchors.fill: parent; source: parent.src; visible: parent.src !== "" }
                            Rectangle { // no icon theme entry: a plain paper page with the file's extension
                                visible: parent.src === ""
                                anchors { fill: parent; leftMargin: 7; rightMargin: 7; topMargin: 2; bottomMargin: 2 }
                                radius: 6; color: "white"
                                GlassRim { radius: 6; strength: 0.6 }
                                Icon { anchors { horizontalCenter: parent.horizontalCenter; top: parent.top; topMargin: 6 }
                                    width: 20; height: 20; name: fanItem.fileIsDir ? "folder" : "file"; color: Theme.accent }
                                Text { anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 5 }
                                    text: fanItem.fileIsDir ? "" : (fanItem.fileName.split(".").pop() || "").toUpperCase().substring(0, 4)
                                    color: "#3a3a3c"; font { family: Theme.font; pixelSize: 9; weight: Font.Bold } }
                            }
                        }
                        MouseArea { id: fanMouse; anchors.fill: parent; hoverEnabled: true
                            onClicked: { Quickshell.execDetached(["xdg-open", fanItem.fileUrl.toString()]); ShellState.dockPopup = "" } }
                    }
                }
                Rectangle { // "Open in Files" at the top of the fan
                    x: card.width - 84 - width - 4 + Math.min(8, fan.count) * Math.min(8, fan.count) * 1.2
                    y: card.height - 60 - Math.min(8, fan.count) * 60 + 18
                    width: 140; height: 30; radius: 15
                    color: openAll.containsMouse ? Theme.accent : Theme.panel
                    GlassRim { radius: 15; strength: 0.7 }
                    Text { anchors.centerIn: parent; font { family: Theme.font; pixelSize: 12; weight: Font.DemiBold }
                        text: fan.count > 0 ? "Open in Files" : "No downloads yet"; color: openAll.containsMouse ? Theme.onAccent : Theme.text }
                    MouseArea { id: openAll; anchors.fill: parent; hoverEnabled: true
                        onClicked: { ShellState.run("xdg-open \"$HOME/Downloads\""); ShellState.dockPopup = "" } }
                }
            }
        }
    }
}
