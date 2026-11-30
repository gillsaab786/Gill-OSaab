.pragma library
function count(n) {
    if (n === undefined || n === null || n === "") return ""
    n = Number(n)
    var u = [[1e9, "B"], [1e6, "M"], [1e3, "K"]]
    for (var i = 0; i < u.length; i++) if (n >= u[i][0]) {
        var v = n / u[i][0]
        return (v < 10 ? Math.round(v * 10) / 10 : Math.round(v)) + u[i][1]
    }
    return String(Math.round(n))
}
function views(n) { return (n === undefined || n === null) ? "" : count(n) + " views" }
function time(sec) {
    sec = Math.max(0, Math.floor(sec || 0))
    var h = Math.floor(sec / 3600), m = Math.floor(sec % 3600 / 60), s = sec % 60
    var ss = (s < 10 ? "0" : "") + s
    return h ? h + ":" + (m < 10 ? "0" : "") + m + ":" + ss : m + ":" + ss
}
function age(ts) {
    if (!ts) return ""
    var d = Math.max(0, Date.now() / 1000 - ts)
    var u = [["year", 31536000], ["month", 2592000], ["week", 604800], ["day", 86400], ["hour", 3600], ["minute", 60]]
    for (var i = 0; i < u.length; i++) if (d >= u[i][1]) {
        var k = Math.floor(d / u[i][1])
        return k + " " + u[i][0] + (k === 1 ? "" : "s") + " ago"
    }
    return "just now"
}
function meta(v) {
    return [v.channel, views(v.views), age(v.published)].filter(function (x) { return x }).join(" · ")
}
