import QtQuick

// Home, Explore (topic chips), Subscriptions and search results
Item {
    id: p
    property string kind: "home"     // home explore subs search
    property string query: ""
    property var videos: []
    property bool loading: false
    property string error: ""
    property int req: -1

    function load() {
        loading = true; error = ""
        var method = kind === "home" ? "home" : kind === "subs" ? "subscriptions" : "search"
        var args = kind === "search" ? [query] : kind === "explore" ? [App.topic] : []
        if (kind === "subs" && tube.subscriptions().length === 0) {
            loading = false; videos = []
            error = "Subscribe to channels and their newest videos show up here. To bring in your YouTube subscriptions, sign in with Google: Settings › YouTube account."
            return
        }
        var mine = App.call(method, args, function (ok, data) {
            if (mine !== p.req) return
            p.loading = false
            if (ok) { p.videos = data; if (!data.length) p.error = "Nothing found." }
            else p.error = data
        })
        req = mine
    }
    Component.onCompleted: load()
    onQueryChanged: if (kind === "search") load()
    Connections { target: App; enabled: p.kind === "explore"; function onTopicChanged() { p.videos = []; p.load() } }

    Flow {
        id: chips
        visible: p.kind === "explore"
        x: 24; width: parent.width - 48; spacing: 8
        height: visible ? implicitHeight + 10 : 0
        Repeater {
            model: tube.topics
            Chip { text: modelData; selected: App.topic === modelData; onClicked: App.topic = modelData }
        }
    }
    Text {
        id: heading
        x: 26; y: chips.height
        visible: p.kind === "search"
        height: visible ? 40 : 0
        text: "Results for “" + p.query + "”"
        color: Theme.text; font.family: Theme.font; font.pixelSize: 20; font.weight: Font.Bold
    }
    VideoGrid {
        anchors { fill: parent; topMargin: chips.height + heading.height }
        videos: p.videos; loading: p.loading; error: p.error
        onRetry: p.load()
    }
}
