import QtQuick
import QtQuick.Effects
import Quickshell.Widgets

// An app icon drawn in the chosen "Icon & widget style" (Settings > Appearance), like macOS Tahoe:
//   default - the app's own colourful icon
//   dark    - the icon on a dark glass squircle, a touch dimmer
//   clear   - frosted glass tile (brighter at the top, a glint that follows the pointer) with the
//             icon turned into glass: white on dark wallpapers, dark glass in Light mode
//   tinted  - glass washed with the accent colour, the icon in that colour
// The glass styles need GPU effects; with software rendering they fall back to the default look.
Item {
    id: tile
    property string source: ""
    property string label: ""  // app name: its first letter stands in when the app has no icon
    readonly property bool missing: source === "" || img.status === Image.Error
    property string style: Theme.iconStyle
    readonly property bool effects: GraphicsInfo.api !== GraphicsInfo.Software && style !== "default"

    // where the light catches the glass: follows the pointer across the icon, eases back when it leaves
    property real shine: hover.hovered ? Math.max(-1, Math.min(1, hover.point.position.x / Math.max(1, width) * 2 - 1)) : -0.35
    Behavior on shine { NumberAnimation { duration: 260; easing.type: Easing.OutCubic } }
    HoverHandler { id: hover; enabled: tile.effects }
    readonly property bool glass: style === "clear" || style === "tinted"
    readonly property bool lightGlass: !Theme.dark && style === "clear" // frostier on bright wallpapers

    Rectangle { // soft shadow under glass tiles: they float a little above the wallpaper
        visible: tile.effects && tile.glass
        anchors.fill: plate
        anchors.topMargin: plate.height * 0.10
        anchors.bottomMargin: -plate.height * 0.05
        radius: plate.radius
        color: Qt.rgba(0, 0, 0, tile.lightGlass ? 0.16 : 0.30)
        layer.enabled: visible
        layer.effect: MultiEffect { blurEnabled: true; blur: 0.8; blurMax: 24 }
    }
    Rectangle { // the glass squircle behind restyled icons
        id: plate
        visible: tile.effects
        anchors.fill: parent
        anchors.margins: parent.width * 0.04
        radius: width * 0.26
        // frosted: brighter at the top, fading towards the bottom (flat before)
        gradient: Gradient {
            GradientStop {
                position: 0
                color: tile.style === "dark" ? Qt.rgba(0.13, 0.13, 0.15, 0.94)
                     : tile.style === "tinted" ? Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.50)
                     : tile.lightGlass ? Qt.rgba(1, 1, 1, 0.62) : Qt.rgba(1, 1, 1, 0.34)
            }
            GradientStop {
                position: 1
                color: tile.style === "dark" ? Qt.rgba(0.09, 0.09, 0.11, 0.94)
                     : tile.style === "tinted" ? Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.20)
                     : tile.lightGlass ? Qt.rgba(1, 1, 1, 0.30) : Qt.rgba(1, 1, 1, 0.07)
            }
        }
        GlassRim { radius: plate.radius; strength: tile.style === "dark" ? 0.6 : 1.2 }
        Rectangle { // inner shade along the bottom edge: the tile has thickness
            visible: tile.glass
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
            height: parent.height * 0.35
            radius: plate.radius
            gradient: Gradient {
                GradientStop { position: 0; color: "transparent" }
                GradientStop { position: 1; color: Qt.rgba(0, 0, 0, tile.lightGlass ? 0.06 : 0.16) }
            }
        }
        Rectangle { // specular glint on the top edge, sliding with the pointer
            visible: tile.glass
            y: 1
            x: plate.width * (0.22 + tile.shine * 0.18)
            width: plate.width * 0.42
            height: Math.max(1, plate.height * 0.018)
            radius: height
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: "transparent" }
                GradientStop { position: 0.5; color: Qt.rgba(1, 1, 1, 0.85) }
                GradientStop { position: 1; color: "transparent" }
            }
        }
    }
    IconImage {
        id: img
        anchors.fill: parent
        anchors.margins: tile.effects ? parent.width * 0.17 : 0
        source: tile.source
        asynchronous: true
        visible: !tile.effects && !tile.missing
    }
    Rectangle { // no icon anywhere: a glass squircle with the app's initial, like macOS's generic app
        visible: tile.missing
        anchors.fill: parent
        anchors.margins: parent.width * 0.06
        radius: width * 0.26
        gradient: Gradient {
            GradientStop { position: 0; color: Qt.lighter(Theme.accent, 1.25) }
            GradientStop { position: 1; color: Qt.darker(Theme.accent, 1.35) }
        }
        GlassRim { radius: parent.radius }
        Text {
            anchors.centerIn: parent
            text: (tile.label.trim()[0] || "?").toUpperCase()
            color: "white"
            font { family: Theme.font; pixelSize: parent.height * 0.5; weight: Font.DemiBold }
        }
    }
    // Clear / Tinted: the icon turned into glass (shaders/glassicon.frag); its dark parts go
    // see-through, bright parts solid, edges catch the light, a streak follows the pointer
    ShaderEffectSource { id: iconTex; sourceItem: img; hideSource: tile.glass && glassFx.ok; live: true; visible: false }
    ShaderEffect {
        id: glassFx
        readonly property bool ok: status !== ShaderEffect.Error && fragmentShader !== "" // compiles once shown
        visible: tile.effects && tile.glass && !tile.missing && ok
        anchors.fill: img
        property variant source: iconTex
        property real tinted: tile.style === "tinted" ? 1 : 0
        property real light: tile.lightGlass ? 1 : 0
        property real shine: tile.shine
        property real px: 1 / Math.max(1, img.width)
        property color tint: Qt.lighter(Theme.accent, 1.15)
        fragmentShader: Qt.resolvedUrl("shaders/glassicon.frag.qsb")
    }
    MultiEffect { // Dark style, and the fallback when the glass shader isn't available
        visible: tile.effects && !tile.missing && !(tile.glass && glassFx.ok)
        anchors.fill: img
        source: img
        saturation: tile.glass ? -1 : 0.1
        brightness: tile.style === "clear" ? 0.55 : tile.style === "tinted" ? 0.35 : -0.05
        colorization: tile.style === "tinted" ? 0.85 : 0
        colorizationColor: Qt.lighter(Theme.accent, 1.35)
        opacity: tile.style === "clear" ? 0.92 : 1
    }
}
