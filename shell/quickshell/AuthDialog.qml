import QtQuick
import Quickshell
import Quickshell.Wayland
import Quickshell.Services.Polkit

// Password prompts for system changes (installing, settings that need admin, Face/Fingerprint setup), as a
// Liquid Glass card like the rest of Gill(OS) instead of a plain Qt dialog. Loaded through a Loader: on a
// Quickshell without polkit support (or if registering fails) the old agent starts instead.
Scope {
    id: auth
    PolkitAgent {
        id: agent
        onAuthenticationRequestStarted: { pass.text = ""; card.shake = 0; pass.forceActiveFocus() }
    }
    readonly property var flow: agent.flow
    // nobody answered polkit: start the classic agent so prompts still work
    Timer {
        interval: 6000; running: true
        onTriggered: if (!agent.isRegistered) {
            console.log("polkit: the shell's agent isn't registered; starting lxqt-policykit-agent")
            ShellState.run("for a in /usr/libexec/lxqt-policykit-agent /usr/bin/lxqt-policykit-agent; do [ -x \"$a\" ] && exec \"$a\"; done")
        }
    }
    Connections {
        target: auth.flow
        ignoreUnknownSignals: true
        function onAuthenticationFailed() { pass.text = ""; shakeAnim.restart(); ShellState.haptic("error") }
    }

    PanelWindow {
        anchors { top: true; bottom: true; left: true; right: true }
        color: "transparent"
        visible: agent.isActive && auth.flow !== null
        exclusionMode: ExclusionMode.Ignore
        WlrLayershell.namespace: "gosaab-auth"
        WlrLayershell.layer: WlrLayer.Overlay
        WlrLayershell.keyboardFocus: visible ? WlrKeyboardFocus.Exclusive : WlrKeyboardFocus.None

        Rectangle { anchors.fill: parent; color: Qt.rgba(0, 0, 0, 0.35) }
        MouseArea { anchors.fill: parent } // the screen behind waits

        Rectangle {
            id: card
            property real shake: 0
            width: 380; height: col.implicitHeight + 44
            anchors.centerIn: parent
            anchors.horizontalCenterOffset: shake
            radius: 28
            color: Theme.panel
            border { color: Theme.panelBorder; width: 1 }
            GlassRim { radius: 28 }
            scale: parent.visible ? 1 : 0.92
            Behavior on scale { SpringAnimation { spring: 4; damping: 0.4; epsilon: 0.002 } }
            SequentialAnimation {
                id: shakeAnim
                NumberAnimation { target: card; property: "shake"; to: -14; duration: 50 }
                NumberAnimation { target: card; property: "shake"; to: 12; duration: 70 }
                NumberAnimation { target: card; property: "shake"; to: -8; duration: 60 }
                NumberAnimation { target: card; property: "shake"; to: 0; duration: 60 }
            }
            Column {
                id: col
                anchors { left: parent.left; right: parent.right; top: parent.top; margins: 22 }
                spacing: 12
                Rectangle { // a lock in a blue circle
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: 58; height: 58; radius: 29; color: "#0a84ff"
                    Icon { anchors.centerIn: parent; width: 28; height: 28; name: "lock"; color: "white" }
                }
                Text {
                    width: parent.width; horizontalAlignment: Text.AlignHCenter
                    text: "Gill(OS) needs your password"
                    color: Theme.text; font { family: Theme.font; pixelSize: 18; weight: Font.DemiBold }
                }
                Text {
                    width: parent.width; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap
                    text: auth.flow ? auth.flow.message : ""
                    color: Theme.subtext; font { family: Theme.font; pixelSize: 13 }
                }
                Rectangle {
                    width: parent.width; height: 44; radius: 14
                    color: Qt.rgba(1, 1, 1, 0.08)
                    border { color: pass.activeFocus ? "#0a84ff" : Qt.rgba(1, 1, 1, 0.12); width: 1 }
                    TextInput {
                        id: pass
                        anchors { fill: parent; leftMargin: 14; rightMargin: 14 }
                        verticalAlignment: TextInput.AlignVCenter
                        echoMode: auth.flow && auth.flow.responseVisible ? TextInput.Normal : TextInput.Password
                        color: Theme.text; font { family: Theme.font; pixelSize: 15 }
                        focus: true
                        onAccepted: auth.answer()
                        Keys.onEscapePressed: auth.cancel()
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            visible: pass.text === ""
                            text: auth.flow && auth.flow.inputPrompt && !/^password:?$/i.test(auth.flow.inputPrompt.trim())
                                  ? auth.flow.inputPrompt : "Password"
                            color: Theme.subtext; font: pass.font
                        }
                    }
                }
                Text {
                    width: parent.width; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap
                    visible: text !== ""
                    text: auth.flow && auth.flow.supplementaryMessage ? auth.flow.supplementaryMessage : ""
                    color: auth.flow && auth.flow.supplementaryIsError ? "#ff453a" : Theme.subtext
                    font { family: Theme.font; pixelSize: 12 }
                }
                Row {
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: 10
                    Rectangle {
                        width: 160; height: 42; radius: 14; color: Qt.rgba(1, 1, 1, 0.1)
                        Text { anchors.centerIn: parent; text: "Cancel"; color: Theme.text; font { family: Theme.font; pixelSize: 14 } }
                        MouseArea { anchors.fill: parent; onClicked: auth.cancel() }
                    }
                    Rectangle {
                        width: 160; height: 42; radius: 14; color: "#0a84ff"
                        Text { anchors.centerIn: parent; text: "OK"; color: "white"; font { family: Theme.font; pixelSize: 14; weight: Font.DemiBold } }
                        MouseArea { anchors.fill: parent; onClicked: auth.answer() }
                    }
                }
            }
        }
    }
    function answer() { if (auth.flow && auth.flow.isResponseRequired) auth.flow.submit(pass.text) }
    function cancel() { if (auth.flow) auth.flow.cancelAuthenticationRequest(); pass.text = "" }
}
