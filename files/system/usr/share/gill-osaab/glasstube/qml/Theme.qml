pragma Singleton
import QtQuick

// Liquid Glass colours: Dark, Light, Black (OLED) or follow the system
QtObject {
    property string mode: "dark"
    readonly property bool dark: mode === "black" || mode === "dark"
                                 || (mode === "system" && Qt.styleHints.colorScheme !== 1 /* light */)
    readonly property bool black: mode === "black"
    readonly property color bg: black ? "#000000" : dark ? "#0c0c11" : "#eceef5"
    readonly property color text: dark ? "#f5f5f7" : "#15151a"
    readonly property color sub: dark ? Qt.rgba(1, 1, 1, 0.58) : Qt.rgba(0, 0, 0, 0.55)
    readonly property color faint: dark ? Qt.rgba(1, 1, 1, 0.32) : Qt.rgba(0, 0, 0, 0.3)
    readonly property color glass: dark ? Qt.rgba(1, 1, 1, black ? 0.055 : 0.075) : Qt.rgba(1, 1, 1, 0.55)
    readonly property color glassStrong: dark ? Qt.rgba(0.11, 0.11, 0.14, 0.78) : Qt.rgba(1, 1, 1, 0.82)
    readonly property color sheen: dark ? Qt.rgba(1, 1, 1, 0.10) : Qt.rgba(1, 1, 1, 0.75)
    readonly property color stroke: dark ? Qt.rgba(1, 1, 1, 0.13) : Qt.rgba(1, 1, 1, 0.9)
    readonly property color edge: dark ? Qt.rgba(0, 0, 0, 0.35) : Qt.rgba(0, 0, 0, 0.07)
    readonly property color hover: dark ? Qt.rgba(1, 1, 1, 0.09) : Qt.rgba(0, 0, 0, 0.05)
    readonly property color pressed: dark ? Qt.rgba(1, 1, 1, 0.16) : Qt.rgba(0, 0, 0, 0.1)
    readonly property color accent: "#ff4d6a"
    readonly property color accent2: "#9a5cff"
    readonly property color good: "#34c759"
    readonly property string font: "Inter"
}
