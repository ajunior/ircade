import QtQuick
import QtQuick.Layouts
import Mahina
import Ircade

// A direct DCC chat, in its own window (it belongs to no server/network).
Window {
    id: root
    width: 520
    height: 420
    title: chat ? ("DCC chat — " + chat.peer) : "DCC chat"
    color: Theme.background

    // The DccChat object this window drives; set by the opener.
    property DccChat chat

    property var lines: []

    Connections {
        target: root.chat
        function onLineReceived(text) {
            root.appendLine({ kind: "message", nick: root.chat.peer, text: text })
        }
        function onConnectedChanged() {
            root.appendLine({ kind: "notice", nick: "",
                              text: root.chat.connected ? "Connected." : "Disconnected." })
        }
        function onErrorOccurred(desc) {
            root.appendLine({ kind: "error", nick: "", text: desc })
        }
    }

    function appendLine(entry) {
        const l = root.lines
        l.push(entry)
        root.lines = l
        view.appendLine(entry)
    }

    onClosing: if (root.chat) root.chat.close()

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        IrcTextView {
            id: view
            Layout.fillWidth: true
            Layout.fillHeight: true
            selfNick: "you"
            backgroundColor: Theme.background
            lines: root.lines
        }

        Divider { Layout.fillWidth: true }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 42
            color: Theme.panel

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: Theme.sp3
                anchors.rightMargin: Theme.sp3
                spacing: Theme.sp2

                TextInput {
                    id: field
                    Layout.fillWidth: true
                    color: Theme.textPrimary
                    font { family: Theme.fontFamilyMono; pixelSize: Theme.textSm }
                    clip: true
                    focus: true
                    enabled: root.chat && root.chat.connected
                    onAccepted: {
                        if (text === "" || !root.chat) return
                        root.chat.send(text)
                        root.appendLine({ kind: "self", nick: "you", text: text })
                        text = ""
                    }
                }
            }
        }
    }
}
