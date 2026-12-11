import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs

// GlassTube's settings (saved in ~/.config/glasstube)
Flickable {
    id: f
    contentHeight: col.implicitHeight + 60
    clip: true
    flickDeceleration: 2600
    ScrollBar.vertical: ScrollBar {}
    readonly property var s: tube.settings
    function set(k, v) { tube.setSetting(k, v) }
    readonly property bool windows: Qt.platform.os === "windows"
    property int subsCount: tube.subscriptions().length
    property bool importing: false
    function imported(ok, data, from) {
        importing = false
        subsCount = tube.subscriptions().length
        if (!ok) { App.toast(data); return }
        App.toast(data.added + " channel" + (data.added === 1 ? "" : "s") + " added from " + from +
                  (data.found > data.added ? " (" + (data.found - data.added) + " were already here)" : ""))
    }
    function importSubs() {
        if (!s.signin_browser && !tube.signedIn) { App.toast("Sign in with Google first"); return }
        importing = true
        App.call("import_subscriptions", [], function (ok, data) { f.imported(ok, data, "your YouTube account") })
    }
    FileDialog {
        id: takeout
        title: "subscriptions.csv from Google Takeout"
        nameFilters: ["Takeout subscriptions (*.csv)", "All files (*)"]
        onAccepted: {
            f.importing = true
            App.call("import_takeout", [String(selectedFile)], function (ok, data) { f.imported(ok, data, "the Takeout file") })
        }
    }

    component Group: Column {
        property string title
        width: col.width; spacing: 8
        Text { text: parent.title; x: 6; color: Theme.sub; font.family: Theme.font; font.pixelSize: 13; font.weight: Font.DemiBold; font.capitalization: Font.AllUppercase; font.letterSpacing: 0.6 }
    }
    component Row_: Glass {
        id: r
        property string title
        property string detail
        default property alias extra: slot.data
        width: col.width; height: detail ? 66 : 54; radius: 16
        Column {
            anchors { left: parent.left; leftMargin: 18; right: slot.left; rightMargin: 12; verticalCenter: parent.verticalCenter }
            spacing: 2
            Text { text: r.title; color: Theme.text; font.family: Theme.font; font.pixelSize: 15 }
            Text { visible: r.detail !== ""; width: parent.width; elide: Text.ElideRight; text: r.detail; color: Theme.sub; font.family: Theme.font; font.pixelSize: 13 }
        }
        Row {
            id: slot; spacing: 6
            anchors { right: parent.right; rightMargin: 14; verticalCenter: parent.verticalCenter }
        }
    }
    component Switch_: Row_ {
        property string key
        Toggle { checked: !!f.s[key]; onToggled: (on) => f.set(key, on) }
    }
    component Choice: Row_ {
        property string key
        property var options: []   // [[value, label], ...]
        Repeater {
            model: options
            Chip { text: modelData[1]; selected: f.s[key] === modelData[0]; onClicked: f.set(key, modelData[0]) }
        }
    }

    Column {
        id: col
        x: 24; width: Math.min(760, f.width - 48)
        spacing: 22
        Group {
            title: "YouTube account"
            Row_ {
                visible: tube.canSignIn
                title: tube.signedIn ? "Signed in with Google" : "Sign in with Google"
                detail: tube.signedIn ? "Your recommendations, subscriptions and age-restricted videos work"
                                      : "Opens Google's sign-in page in a small window; GlassTube never sees your password"
                GlassButton { text: tube.signedIn ? "Sign out" : "Sign in"; icon: tube.signedIn ? "close" : "subs"; size: 34
                              accent: !tube.signedIn; onClicked: tube.signedIn ? tube.signOut() : tube.signIn() }
            }
            Choice {
                visible: !tube.signedIn
                title: "Signed in through"
                detail: f.windows ? "Sign in on youtube.com in Firefox first (Windows locks Chrome's, Edge's and Brave's)"
                                  : "Sign in on youtube.com in that browser first"
                key: "signin_browser"
                options: f.windows ? [["", "Off"], ["firefox", "Firefox"]]
                                   : [["", "Off"], ["firefox", "Firefox"], ["brave", "Brave"], ["chrome", "Chrome"], ["chromium", "Chromium"]]
            }
            Row_ {
                title: "Your YouTube subscriptions"
                detail: f.subsCount + " channels here" + (f.s.signin_browser || tube.signedIn ? " · new ones on YouTube come in daily" : "")
                GlassButton { text: f.importing ? "Bringing in…" : "Bring in"; icon: "subs"; size: 34; enabled: !f.importing; onClicked: f.importSubs() }
            }
            Row_ {
                visible: !tube.signedIn
                title: "From Google Takeout"
                detail: "No browser sign-in? takeout.google.com › YouTube › subscriptions.csv"
                GlassButton { text: "Choose file"; icon: "folder"; size: 34; enabled: !f.importing; onClicked: takeout.open() }
            }
        }
        Group {
            title: "Appearance"
            Choice { title: "Theme"; key: "theme"; options: [["system", "Auto"], ["light", "Light"], ["dark", "Dark"], ["black", "Black"]] }
            Switch_ { title: "Hide Shorts"; detail: "Leave out videos of a minute or less"; key: "hide_shorts" }
        }
        Group {
            title: "Player gestures"
            Switch_ { title: "Swipe for brightness"; detail: "Swipe up or down on the left of the video"; key: "gesture_brightness" }
            Switch_ { title: "Swipe for volume"; detail: "Swipe up or down on the right of the video"; key: "gesture_volume" }
            Switch_ { title: "Swipe to seek"; detail: "Swipe sideways to move through the video"; key: "gesture_seek" }
            Choice { title: "Double-tap to skip"; key: "double_tap_seek"; options: [[0, "Off"], [5, "5 s"], [10, "10 s"], [15, "15 s"], [30, "30 s"]] }
        }
        Group {
            title: "Playback"
            Choice { title: "Default quality"; key: "quality"; options: [[480, "480p"], [720, "720p"], [1080, "1080p"], [1440, "1440p"], [2160, "4K"]] }
            Choice { title: "Speed"; key: "speed"; options: [[0.75, "0.75×"], [1.0, "1×"], [1.25, "1.25×"], [1.5, "1.5×"], [2.0, "2×"]] }
            Switch_ { title: "Autoplay"; detail: "Play the next video when one ends"; key: "autoplay" }
            Switch_ { title: "Background play"; detail: "Keep playing when GlassTube is minimised"; key: "background_play" }
            Switch_ { title: "Carry on where you left off"; key: "resume" }
            Switch_ { title: "Captions on"; detail: "When the video has them (English)"; key: "captions" }
        }
        Group {
            title: "Extras"
            Switch_ { title: "Skip sponsors (SponsorBlock)"; detail: "Jumps over sponsors, self-promotion, subscribe reminders, intros and end cards"; key: "sponsorblock" }
            Switch_ { title: "Show dislikes"; detail: "Return YouTube Dislike"; key: "dislikes" }
        }
        Group {
            title: "Downloads"
            Choice { title: "Format"; key: "download_format"; options: [["mp4", "MP4"], ["best", "Best (4K)"], ["audio", "Audio"]] }
            Row_ { title: "Saved in"; detail: f.s.download_dir
                   GlassButton { text: "Open"; icon: "folder"; size: 34; onClicked: tube.openFile(f.s.download_dir) } }
        }
        Group {
            title: "Library"
            Row_ { title: "Watch history"; detail: "Kept only on this PC"
                   GlassButton { text: "Clear"; icon: "trash"; size: 34; onClicked: { tube.clearHistory(); App.toast("History cleared") } } }
            Row_ { title: "Subscriptions"; detail: f.subsCount + " channels, kept on this PC (bring in yours under YouTube account)" }
        }
        Group {
            title: "About"
            Row_ { title: "GlassTube for Gill(OS)"; detail: "Video engine: yt-dlp " + tube.ytdlpVersion() }
            Switch_ { title: "Keep the video engine up to date"; detail: "Gets the newest yt-dlp from its official releases (checked), as YouTube changes often"; key: "update_engine" }
        }
    }
}
