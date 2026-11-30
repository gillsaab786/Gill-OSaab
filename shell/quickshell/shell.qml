//@ pragma UseQApplication
//@ pragma IconTheme Papirus-Dark
import QtQuick
import Quickshell
import Quickshell.Wayland
import Quickshell.Io

// Gill(OS) shell: menu bar, Dock, notifications, Control Centre, Spotlight.
ShellRoot {
    Variants {
        model: Quickshell.screens
        delegate: Component { Wallpaper {} }
    }
    Variants {
        model: Quickshell.screens
        delegate: Component { DesktopWidgets {} }
    }
    Variants {
        model: Quickshell.screens
        delegate: Component { TopBar {} }
    }
    Variants {
        model: Quickshell.screens
        delegate: Component { Dock {} }
    }

    // Click anywhere outside an open menu/panel to close it
    PanelWindow {
        visible: ShellState.anyPopup
        anchors { top: true; left: true; right: true; bottom: true }
        color: "transparent"
        exclusionMode: ExclusionMode.Ignore
        WlrLayershell.layer: WlrLayer.Top
        WlrLayershell.namespace: "gosaab-dismiss"
        MouseArea { anchors.fill: parent; onClicked: ShellState.closeAll() }
    }

    SystemMenu {}
    ControlCenter {}
    Activity {}
    Loader { source: "AuthDialog.qml" } // password prompts (falls back to the classic agent)
    Notifications {}
    Spotlight {}
    Launchpad {}
    AppMenu {}
    AppInfo {}
    Switcher {}
    OSD {}
    KeyboardHide {}
    ModeTransition {}
    LockScreen {}
    GlassesProfiles {}
    BluetoothBatteries {}

    IpcHandler {
        target: "shell"
        function closeAll(): void { ShellState.closeAll() }
        function setDark(on: bool): void { Theme.set("mode", on ? "dark" : "light") }
        function appearance(key: string, value: string): void { Theme.set(key, value) }
        function iconStyle(): string { return Theme.iconStyle }
        function wallpaper(): string { return Theme.wallpaper }
        function ping(): string { return "gill-osaab shell ok" }
        function keyboard(): void { ShellState.toggleKeyboard() }
        function osk(height: int): void { ShellState.oskHeight = height }
        function haptic(kind: string): void { ShellState.haptic(kind) }
        function oskHeight(): int { return ShellState.oskHeight }
        function hideKeyboard(): void { ShellState.hideKeyboard() }
        function trashGulp(ms: int): void { ShellState.trashGulp(ms) }
        function activity(): void { ShellState.toggle("activity") }
        function dockPopup(name: string): void { ShellState.dockPopup = name }
        function hideApp(id: string, hide: bool): void { Theme.setHidden(id, hide) }
        function amoled(on: bool): void { Theme.set("amoled", on) }
        function isAmoled(): bool { return Theme.amoled }
        function liveTime(): real { return ShellState.liveTime }
        function dockApps(): string { return Theme.dockApps.join(",") }
    }
}
