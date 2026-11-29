import QtQuick
import Qt.labs.folderlistmodel
import Quickshell
import Quickshell.Io
import Quickshell.Wayland

// Activity: what Gill(OS) is downloading and installing (app setup, Flatpaks, Android) and your browser
// downloads - done, in progress, waiting. A little progress ring sits in the bottom right corner while
// something is going on; click it (or swipe up from the bottom right corner) for the list.
Scope {
    id: act
    readonly property string home: Quickshell.env("HOME") || "/tmp"
    property var job: ({ title: "", items: [] })
    readonly property var items: job.items || []
    readonly property var active: items.filter(i => i.state === "active")
    readonly property bool partials: downloads.partialCount > 0
    readonly property bool busy: active.length > 0 || items.some(i => i.state === "waiting") || partials
    readonly property real overall: {
        if (items.length === 0) return 0
        let sum = 0
        for (const i of items) sum += i.state === "done" || i.state === "failed" ? 100 : i.state === "active" ? (i.percent || 0) : 0
        return sum / items.length
    }

    FileView {
        id: jobFile
        path: act.home + "/.cache/gill-osaab/activity.json"
        watchChanges: true
        printErrors: false // no file = nothing going on
        onFileChanged: reload()
        onLoaded: { try { act.job = JSON.parse(text()) } catch (e) {} }
        onLoadFailed: act.job = ({ title: "", items: [] })
    }
    // a watch only works on a file that exists: look again now and then (it appears when setup starts)
    Timer { interval: 3000; repeat: true; running: true; onTriggered: jobFile.reload() }

    // browser downloads: files still arriving (.crdownload/.part) and the newest finished ones
    FolderListModel {
        id: downloads
        folder: "file://" + act.home + "/Downloads"
        showDirs: false
        sortField: FolderListModel.Time
        property int partialCount: 0
        function recount() {
            let n = 0
            for (let i = 0; i < count; i++) if (/\.(crdownload|part|download)$/.test(get(i, "fileName"))) n++
            partialCount = n
        }
        onCountChanged: recount()
        onStatusChanged: recount()
    }
    Timer { interval: 1500; repeat: true; running: act.partials; onTriggered: downloads.recount() }

    // the corner ring (only while something is going on)
    PanelWindow {
        anchors { bottom: true; right: true }
        margins { bottom: 18; right: 18 }
        implicitWidth: 54; implicitHeight: 54
        color: "transparent"
        exclusionMode: ExclusionMode.Ignore
        WlrLayershell.namespace: "gosaab-activity-ring"
        WlrLayershell.layer: WlrLayer.Top
        visible: act.busy && !ShellState.activity
        Rectangle {
            anchors.fill: parent; radius: width / 2
            color: Theme.panel; border { color: Theme.panelBorder; width: 1 }
            GlassRim { radius: parent.radius }
            ProgressRing {
                anchors.fill: parent; anchors.margins: 5
                value: act.items.length ? act.overall : 50
                showText: act.items.length > 0
            }
            MouseArea { anchors.fill: parent; onClicked: ShellState.toggle("activity") }
        }
    }

    Popup {
        open: ShellState.activity
        fromBottom: true
        panelWidth: 380
        Text {
            text: act.job.title || "Activity"
            color: Theme.text; font { family: Theme.font; pixelSize: 17; weight: Font.DemiBold }
        }
        Text {
            visible: act.items.length === 0 && !act.partials && downloads.count === 0
            text: "Nothing downloading right now."
            color: Theme.subtext; font { family: Theme.font; pixelSize: 13 }
        }
        Repeater {
            model: act.items
            Item {
                required property var modelData
                width: parent ? parent.width : 340; height: 54
                Rectangle { anchors.fill: parent; radius: 14; color: Qt.rgba(1, 1, 1, 0.05) }
                Item { // state: ring while it goes, tick when done, ! when it failed, clock while waiting
                    id: badge
                    width: 34; height: 34
                    anchors { left: parent.left; leftMargin: 10; verticalCenter: parent.verticalCenter }
                    ProgressRing {
                        anchors.fill: parent; visible: modelData.state === "active"
                        value: modelData.percent || 0; showText: false
                    }
                    Text {
                        anchors.centerIn: parent; visible: modelData.state !== "active"
                        text: modelData.state === "done" ? "✓" : modelData.state === "failed" ? "!" : "…"
                        color: modelData.state === "done" ? "#30d158" : modelData.state === "failed" ? "#ff453a" : Theme.subtext
                        font { family: Theme.font; pixelSize: 20; weight: Font.Bold }
                    }
                }
                Column {
                    anchors { left: badge.right; leftMargin: 10; right: pct.left; rightMargin: 8; verticalCenter: parent.verticalCenter }
                    spacing: 2
                    Text { text: modelData.name; color: Theme.text; elide: Text.ElideRight; width: parent.width
                           font { family: Theme.font; pixelSize: 14; weight: Font.Medium } }
                    Text {
                        width: parent.width; elide: Text.ElideRight
                        text: modelData.state === "done" ? "Installed" : modelData.state === "waiting" ? "Waiting"
                              : modelData.state === "failed" ? (modelData.detail || "Didn't finish") : (modelData.detail || "Installing")
                        color: Theme.subtext; font { family: Theme.font; pixelSize: 12 }
                    }
                }
                Text {
                    id: pct
                    anchors { right: parent.right; rightMargin: 12; verticalCenter: parent.verticalCenter }
                    visible: modelData.state === "active"
                    text: (modelData.percent || 0) + "%"
                    color: Theme.text; font { family: Theme.font; pixelSize: 13; weight: Font.DemiBold }
                }
            }
        }
        Text {
            visible: downloads.count > 0
            text: "Downloads"
            color: Theme.subtext; font { family: Theme.font; pixelSize: 12; weight: Font.DemiBold; capitalization: Font.AllUppercase }
        }
        Repeater {
            model: downloads
            Item {
                required property string fileName
                required property string filePath
                required property int index
                readonly property bool partial: /\.(crdownload|part|download)$/.test(fileName)
                visible: index < 6
                width: parent ? parent.width : 340; height: index < 6 ? 40 : 0
                Rectangle { anchors.fill: parent; radius: 12; color: dl.containsMouse ? Qt.rgba(1, 1, 1, 0.08) : "transparent" }
                Text {
                    anchors { left: parent.left; leftMargin: 12; right: dlState.left; rightMargin: 8; verticalCenter: parent.verticalCenter }
                    text: fileName.replace(/\.(crdownload|part|download)$/, ""); elide: Text.ElideMiddle
                    color: Theme.text; font { family: Theme.font; pixelSize: 13 }
                }
                Text {
                    id: dlState
                    anchors { right: parent.right; rightMargin: 12; verticalCenter: parent.verticalCenter }
                    text: partial ? "Downloading…" : "Done"
                    color: partial ? "#0a84ff" : Theme.subtext; font { family: Theme.font; pixelSize: 12 }
                }
                MouseArea {
                    id: dl
                    anchors.fill: parent; hoverEnabled: true
                    onClicked: {
                        const f = partial ? act.home + "/Downloads" : filePath
                        ShellState.run("xdg-open '" + f.replace(/'/g, "'\\''") + "'")
                        ShellState.activity = false
                    }
                }
            }
        }
    }
}
