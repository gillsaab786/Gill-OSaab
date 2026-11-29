import QtQuick

// Gill(OS)'s Trash: a frosted glass bin with a ribbed side and a hinged lid. When something goes in
// (a window, a file) the lid swings open and the bin blushes red, then the lid drops shut.
// Drawn in code, so it is sharp at any size.
Item {
    id: bin
    property bool full: false
    property real lift: 0 // the bin hops a little when something is dropped in
    property real lid: 0  // 0 shut .. 1 open
    property real red: 0  // 0 glass .. 1 red tint

    // Something is going in: open now, stay open for `ms`, then drop shut
    function gulp(ms) {
        shut.stop()
        openAnim.restart()
        hold.interval = Math.max(120, ms)
        hold.restart()
    }
    ParallelAnimation {
        id: openAnim
        NumberAnimation { target: bin; property: "lid"; to: 1; duration: 170; easing.type: Easing.OutCubic }
        NumberAnimation { target: bin; property: "red"; to: 1; duration: 170 }
    }
    Timer { id: hold; onTriggered: shut.restart() }
    ParallelAnimation {
        id: shut
        NumberAnimation { target: bin; property: "lid"; to: 0; duration: 420; easing.type: Easing.OutBounce }
        NumberAnimation { target: bin; property: "red"; to: 0; duration: 500 }
    }

    Canvas { // body
        id: body
        anchors.fill: parent
        antialiasing: true
        property real red: bin.red
        property bool full: bin.full
        onRedChanged: requestPaint()
        onFullChanged: requestPaint()
        onWidthChanged: requestPaint()
        function tint(r, g, b, a) {
            const k = red * 0.8
            return `rgba(${Math.round((r + (1 - r) * k) * 255)},${Math.round((g + (0.36 - g) * k) * 255)},${Math.round((b + (0.33 - b) * k) * 255)},${a})`
        }
        onPaint: {
            const c = getContext("2d")
            c.reset()
            const s = width / 100
            c.scale(s, s)
            c.translate(0, -bin.lift / s)
            const top = 30, bottom = 94, l0 = 20, r0 = 80, l1 = 27, r1 = 73
            const shape = () => {
                c.beginPath()
                c.moveTo(l0, top); c.lineTo(r0, top)
                c.lineTo(r1, bottom - 6); c.quadraticCurveTo(r1 - 1, bottom, r1 - 7, bottom)
                c.lineTo(l1 + 7, bottom); c.quadraticCurveTo(l1 + 1, bottom, l1, bottom - 6)
                c.closePath()
            }
            shape()
            const g = c.createLinearGradient(l0, 0, r0, 0)
            g.addColorStop(0, tint(0.88, 0.91, 0.96, 0.8))
            g.addColorStop(0.45, tint(0.98, 0.99, 1.0, 0.6))
            g.addColorStop(1, tint(0.75, 0.78, 0.86, 0.85))
            c.fillStyle = g; c.fill()
            c.save(); shape(); c.clip()
            for (let i = 0; i <= 10; i++) {
                const t = i / 10
                c.beginPath(); c.moveTo(l0 + (r0 - l0) * t, top); c.lineTo(l1 + (r1 - l1) * t, bottom)
                c.strokeStyle = i % 2 ? "rgba(255,255,255,0.65)" : "rgba(130,145,170,0.35)"
                c.lineWidth = i % 2 ? 1.6 : 1.0; c.stroke()
            }
            const shade = c.createLinearGradient(0, top, 0, bottom)
            shade.addColorStop(0, "rgba(255,255,255,0.25)"); shade.addColorStop(1, "rgba(60,70,90,0.22)")
            c.fillStyle = shade; c.fillRect(0, 0, 100, 100)
            if (full) { // papers seen through the glass
                c.fillStyle = "rgba(255,255,255,0.75)"
                c.fillRect(32, 44, 18, 22); c.fillRect(48, 40, 18, 24)
            }
            c.restore()
            shape(); c.strokeStyle = "rgba(255,255,255,0.9)"; c.lineWidth = 1.2; c.stroke()
            // rim, and the dark mouth that shows when the lid lifts
            c.beginPath(); c.ellipse(l0 - 13, top - 5, (r0 - l0) + 26, 10)
            c.fillStyle = tint(0.92, 0.94, 0.98, 0.98); c.fill()
            c.beginPath(); c.ellipse(l0 - 9, top - 3, (r0 - l0) + 18, 6)
            c.fillStyle = `rgba(${Math.round(40 + 75 * red)},46,60,0.75)`; c.fill()
        }
    }
    Canvas { // lid: hinged at the back left, swings up and back
        id: lidCanvas
        anchors.fill: parent
        antialiasing: true
        property real red: bin.red
        onRedChanged: requestPaint()
        onWidthChanged: requestPaint()
        transform: Rotation {
            origin.x: lidCanvas.width * 0.08; origin.y: lidCanvas.height * 0.28 - bin.lift
            angle: -bin.lid * 50
        }
        onPaint: {
            const c = getContext("2d")
            c.reset()
            const s = width / 100
            c.scale(s, s)
            c.translate(0, -bin.lift / s)
            const k = red * 0.8
            const col = (r, g, b) => `rgba(${Math.round((r + (1 - r) * k) * 255)},${Math.round((g + (0.36 - g) * k) * 255)},${Math.round((b + (0.33 - b) * k) * 255)},0.97)`
            c.beginPath()
            c.moveTo(8, 28); c.bezierCurveTo(10, 15, 90, 15, 92, 28)
            c.closePath()
            const lg = c.createLinearGradient(0, 15, 0, 28)
            lg.addColorStop(0, col(0.99, 1, 1)); lg.addColorStop(1, col(0.7, 0.75, 0.84))
            c.fillStyle = lg; c.fill()
            c.strokeStyle = "rgba(255,255,255,0.95)"; c.lineWidth = 1.1; c.stroke()
            c.beginPath(); c.moveTo(41, 18.5); c.bezierCurveTo(41, 10, 59, 10, 59, 18.5)
            c.lineWidth = 3.2; c.lineCap = "round"
            c.strokeStyle = col(0.93, 0.95, 0.99); c.stroke()
        }
    }
    onLiftChanged: { body.requestPaint(); lidCanvas.requestPaint() }
}
