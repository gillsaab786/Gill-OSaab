pragma Singleton
import QtQuick

// what's on screen and the bridge to Python: App.call("search", ["cats"], function(ok, data) {...})
QtObject {
    id: app
    property string page: "home"          // home explore subs library downloads settings search channel
    property string query: ""
    property string topic: "Trending"
    property var channel: ({})             // {id, name}
    property var video: null               // the video open or playing
    property bool watching: false          // the watch page is in front
    property bool fullscreen: false
    property var history: []               // pages to go back to
    property var downloads: ({})           // id -> {pct, detail}
    property var cbs: ({})
    property var positions: ({})           // id -> seconds watched (the red line under a picture)
    function refresh() { positions = tube.positions() }
    signal toast(string text)

    function call(method, args, cb) {
        var id = tube.call(method, args || [])
        if (id >= 0 && cb) cbs[id] = cb
        return id
    }
    function go(p) {
        if (page !== p || watching) history = history.concat([{page: page, query: query, channel: channel}]).slice(-30)
        watching = false
        page = p
        refresh()
    }
    function search(q) { if (!q.trim()) return; query = q.trim(); go("search") }
    function openChannel(id, name) { if (!id) return; channel = {id: id, name: name || ""}; go("channel") }
    function play(v) { video = v; watching = true }
    function back() {
        if (fullscreen) { fullscreen = false; return }
        if (watching) { watching = false; return }
        if (!history.length) return
        var h = history[history.length - 1]
        history = history.slice(0, -1)
        page = h.page; query = h.query; channel = h.channel
        refresh()
    }

    property Connections bridge: Connections {
        target: tube
        function onReply(id, ok, data) {
            var cb = app.cbs[id]
            if (cb) { delete app.cbs[id]; cb(ok, data) }
        }
        function onToast(text) { app.toast(text) }
        function onDownloadProgress(id, pct, detail) {
            var d = Object.assign({}, app.downloads); d[id] = {pct: pct, detail: detail}; app.downloads = d
        }
        function onDownloadDone(id, ok, msg) {
            var d = Object.assign({}, app.downloads); delete d[id]; app.downloads = d
            app.toast(ok ? "Download finished" : "Download failed: " + msg)
        }
    }
}
