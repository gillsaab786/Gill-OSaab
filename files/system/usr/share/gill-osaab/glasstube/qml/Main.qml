import QtQuick
import QtQuick.Controls
import QtQuick.Effects
import QtQuick.Window

ApplicationWindow {
    id: win
    width: 1340; height: 860
    minimumWidth: 640; minimumHeight: 480
    visible: true
    title: App.watching && App.video ? App.video.title + " – GlassTube" : "GlassTube"
    color: Theme.bg
    visibility: App.fullscreen ? Window.FullScreen : Window.AutomaticVisibility
    font.family: Theme.font

    Binding { target: Theme; property: "mode"; value: tube.settings.theme }
    readonly property bool narrow: width < 980
    readonly property real side: App.fullscreen ? 0 : narrow ? 76 : 232

    // pause when hidden, unless background play is on
    onVisibilityChanged: (vis) => { if ((vis === Window.Minimized || vis === Window.Hidden) && !tube.settings.background_play) player.setPaused(true) }
    onClosing: player.save()

    // ------------------------------------------------------------ the liquid backdrop
    Item {
        id: backdrop
        anchors.fill: parent
        visible: !Theme.black && !App.fullscreen
        Rectangle { width: parent.width * 0.7; height: width; radius: width / 2; x: -width * 0.25; y: -width * 0.45
                    color: Theme.accent; opacity: Theme.dark ? 0.22 : 0.18 }
        Rectangle { width: parent.width * 0.6; height: width; radius: width / 2; x: parent.width - width * 0.6; y: parent.height - width * 0.55
                    color: Theme.accent2; opacity: Theme.dark ? 0.22 : 0.16 }
        Image {
            anchors.fill: parent
            source: App.video && App.video.thumbnail ? App.video.thumbnail : ""
            fillMode: Image.PreserveAspectCrop
            sourceSize.width: 320
            opacity: Theme.dark ? 0.5 : 0.35
            Behavior on opacity { NumberAnimation { duration: 400 } }
        }
        layer.enabled: true
        layer.effect: MultiEffect { blurEnabled: true; blur: 1; blurMax: 64; saturation: 0.25 }
    }
    Rectangle { anchors.fill: parent; color: Theme.bg; opacity: Theme.dark ? 0.35 : 0.25; visible: backdrop.visible }

    // ------------------------------------------------------------ sidebar
    Glass {
        id: sidebar
        visible: !App.fullscreen
        x: 12; y: 12; width: win.side - 12; height: parent.height - 24; radius: 26
        Column {
            x: 10; y: 16; width: parent.width - 20; spacing: 4
            Item {
                width: parent.width; height: 52
                Image { id: logo; x: win.narrow ? (parent.width - 34) / 2 : 8; width: 34; height: 34; anchors.verticalCenter: parent.verticalCenter
                        source: "../glasstube.svg"; sourceSize: Qt.size(68, 68) }
                Text { visible: !win.narrow; anchors { left: logo.right; leftMargin: 10; verticalCenter: parent.verticalCenter }
                       text: "GlassTube"; color: Theme.text; font.pixelSize: 19; font.weight: Font.Bold }
            }
            Item { width: 1; height: 8 }
            Repeater {
                model: [["home", "Home", "home"], ["explore", "Explore", "explore"], ["subs", "Subscriptions", "subs"],
                        ["library", "Library", "library"], ["downloads", "Downloads", "download"], ["settings", "Settings", "settings"]]
                delegate: Item {
                    width: parent.width; height: 46
                    readonly property bool on: App.page === modelData[0] && !App.watching
                    Rectangle { anchors.fill: parent; radius: 14
                                color: parent.on ? (Theme.dark ? Qt.rgba(1, 1, 1, 0.14) : Qt.rgba(1, 1, 1, 0.9)) : nm.containsMouse ? Theme.hover : "transparent"
                                border.width: parent.on ? 1 : 0; border.color: Theme.stroke }
                    Icon { id: ic; name: modelData[2]; size: 22; x: win.narrow ? (parent.width - 22) / 2 : 14; anchors.verticalCenter: parent.verticalCenter
                           color: parent.on ? Theme.accent : Theme.text }
                    Text { visible: !win.narrow; anchors { left: ic.right; leftMargin: 14; verticalCenter: parent.verticalCenter }
                           text: modelData[1]; color: Theme.text; font.pixelSize: 15; font.weight: parent.on ? Font.DemiBold : Font.Normal }
                    Rectangle {  // downloads running
                        visible: modelData[0] === "downloads" && Object.keys(App.downloads).length > 0
                        width: 9; height: 9; radius: 5; color: Theme.accent
                        x: ic.x + 18; y: ic.y - 2
                    }
                    MouseArea { id: nm; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: App.go(modelData[0]) }
                }
            }
            Item { width: 1; height: 14 }
            Text { visible: !win.narrow && subsList.count > 0; x: 14; text: "SUBSCRIPTIONS"; color: Theme.sub; font.pixelSize: 12; font.weight: Font.DemiBold; font.letterSpacing: 0.6 }
        }
        ListView {
            id: subsList
            visible: !win.narrow
            x: 10; y: 16 + 52 + 8 + 6 * 50 + 14 + 24; width: parent.width - 20; height: parent.height - y - 12
            clip: true
            model: tube.subscriptions()
            Connections { target: App; function onChannelChanged() { subsList.model = tube.subscriptions() } function onWatchingChanged() { subsList.model = tube.subscriptions() } }
            delegate: Item {
                width: ListView.view.width; height: 38
                Rectangle { anchors.fill: parent; radius: 12; color: sm.containsMouse ? Theme.hover : "transparent" }
                Rectangle { id: dot; x: 12; width: 24; height: 24; radius: 12; anchors.verticalCenter: parent.verticalCenter
                    gradient: Gradient { GradientStop { position: 0; color: Theme.accent } GradientStop { position: 1; color: Theme.accent2 } }
                    Text { anchors.centerIn: parent; text: modelData.name[0].toUpperCase(); color: "white"; font.pixelSize: 11; font.weight: Font.Bold } }
                Text { anchors { left: dot.right; leftMargin: 10; right: parent.right; verticalCenter: parent.verticalCenter }
                       elide: Text.ElideRight; text: modelData.name; color: Theme.text; font.pixelSize: 14 }
                MouseArea { id: sm; anchors.fill: parent; hoverEnabled: true; onClicked: App.openChannel(modelData.id, modelData.name) }
            }
        }
    }

    // ------------------------------------------------------------ top bar: back, search
    Item {
        id: top
        visible: !App.fullscreen
        x: win.side + 12; y: 12; width: parent.width - x - 12; height: 54
        GlassButton { id: backBtn; size: 46; icon: "back"; visible: App.watching || App.history.length > 0
                      anchors.verticalCenter: parent.verticalCenter; onClicked: App.back() }
        Glass {
            id: searchBox
            anchors { horizontalCenter: parent.horizontalCenter; verticalCenter: parent.verticalCenter }
            width: Math.min(620, parent.width - 140); height: 46; radius: 23
            border.color: field.activeFocus ? Theme.accent : Theme.stroke
            Icon { id: sIcon; name: "search"; size: 19; x: 16; anchors.verticalCenter: parent.verticalCenter; color: Theme.sub }
            TextField {
                id: field
                anchors { left: sIcon.right; leftMargin: 8; right: clearBtn.left; verticalCenter: parent.verticalCenter }
                background: null
                color: Theme.text; font.pixelSize: 15
                placeholderText: "Search videos or paste a link"
                placeholderTextColor: Theme.faint
                selectByMouse: true
                onAccepted: {
                    var m = text.match(/(?:v=|youtu\.be\/|shorts\/|live\/)([\w-]{11})/)
                    if (m) App.play({id: m[1], title: "", thumbnail: "https://i.ytimg.com/vi/" + m[1] + "/hqdefault.jpg"})
                    else App.search(text)
                    focus = false
                }
            }
            GlassButton { id: clearBtn; size: 30; icon: "close"; visible: field.text !== ""; anchors { right: parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter }
                          onClicked: field.text = "" }
        }
    }

    // ------------------------------------------------------------ pages
    Item {
        id: content
        x: App.fullscreen ? 0 : win.side + 12
        y: App.fullscreen ? 0 : top.y + top.height + 12
        width: parent.width - x - (App.fullscreen ? 0 : 0)
        height: parent.height - y
        Loader {
            id: pageLoader
            anchors.fill: parent
            visible: !App.watching
            opacity: App.watching ? 0 : 1
            Behavior on opacity { NumberAnimation { duration: 180 } }
            sourceComponent: {
                switch (App.page) {
                case "explore": return explore
                case "subs": return subs
                case "library": return library
                case "downloads": return downloads
                case "settings": return settings
                case "search": return search
                case "channel": return channel
                default: return home
                }
            }
        }
        Component { id: home; FeedPage { kind: "home" } }
        Component { id: explore; FeedPage { kind: "explore" } }
        Component { id: subs; FeedPage { kind: "subs" } }
        Component { id: search; FeedPage { kind: "search"; query: App.query } }
        Component { id: channel; ChannelPage {} }
        Component { id: library; LibraryPage {} }
        Component { id: downloads; DownloadsPage {} }
        Component { id: settings; SettingsPage {} }

        WatchPage { id: watch; anchors.fill: parent }
    }

    // ------------------------------------------------------------ toasts
    Glass {
        id: toast
        property string text
        strong: true
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 28 }
        width: tt.implicitWidth + 36; height: 44; radius: 22
        opacity: 0; visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: 200 } }
        Text { id: tt; anchors.centerIn: parent; text: toast.text; color: Theme.text; font.pixelSize: 15 }
        Timer { id: toastTimer; interval: 2400; onTriggered: toast.opacity = 0 }
        Connections { target: App; function onToast(t) { toast.text = t; toast.opacity = 1; toastTimer.restart() } }
    }

    // ------------------------------------------------------------ keys
    Shortcut { sequence: "Esc"; onActivated: App.back() }
    Shortcut { sequences: ["Alt+Left", "Back"]; onActivated: App.back() }
    Shortcut { sequence: "Ctrl+F"; onActivated: field.forceActiveFocus() }
    Shortcut { sequence: "/"; enabled: !field.activeFocus; onActivated: field.forceActiveFocus() }
    Shortcut { sequences: ["Space", "K"]; enabled: !!App.video && !field.activeFocus; onActivated: player.toggle() }
    Shortcut { sequence: "J"; enabled: !!App.video && !field.activeFocus; onActivated: player.seekBy(-10) }
    Shortcut { sequence: "L"; enabled: !!App.video && !field.activeFocus; onActivated: player.seekBy(10) }
    Shortcut { sequence: "Left"; enabled: !!App.video && !field.activeFocus; onActivated: player.seekBy(-5) }
    Shortcut { sequence: "Right"; enabled: !!App.video && !field.activeFocus; onActivated: player.seekBy(5) }
    Shortcut { sequence: "Up"; enabled: App.watching && !field.activeFocus; onActivated: tube.volume(0.05) }
    Shortcut { sequence: "Down"; enabled: App.watching && !field.activeFocus; onActivated: tube.volume(-0.05) }
    Shortcut { sequence: "F"; enabled: App.watching && !field.activeFocus; onActivated: App.fullscreen = !App.fullscreen }
    Shortcut { sequence: "F11"; enabled: App.watching; onActivated: App.fullscreen = !App.fullscreen }

    // the screenshot tour (tests)
    function testStep(step, arg) {
        if (step === "go") App.go(arg)
        else if (step === "play") App.play({id: arg, title: "", thumbnail: ""})
        else if (step === "back") App.back()
        else if (step === "fullscreen") App.fullscreen = arg === "1"
        else if (step === "theme") tube.setSetting("theme", arg)
        else if (step === "menu") watch.view.openMenu()
        else if (step === "closemenu") watch.view.closeMenu()
        else if (step === "gesture") watch.view.showLevel(arg)
    }

    Component.onCompleted: {
        App.refresh()
        if (startArg) { field.text = startArg; field.accepted() }
    }
}
