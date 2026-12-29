import QtQuick
import QtQuick.Layouts
import Mahina
import Ircade

// A direct peer-to-peer DCC chat, in its own flat window.
Window {
    id: root
    width: 560
    height: 440
    minimumWidth: 380
    minimumHeight: 280
    title: chat ? qsTr("DCC chat — %1").arg(chat.peer) : qsTr("DCC chat")
    color: Theme.background

    // The DccChat object this window drives; set by the opener.
    property DccChat chat
    property var lines: []

    function nowDate() {
        const d = new Date()
        const pad = (n) => (n < 10 ? "0" : "") + n
        return d.getFullYear() + "-" + pad(d.getMonth() + 1) + "-" + pad(d.getDate())
    }

    function nowTime() {
        const d = new Date()
        const pad = (n) => (n < 10 ? "0" : "") + n
        return pad(d.getHours()) + ":" + pad(d.getMinutes())
    }

    Connections {
        target: root.chat
        function onLineReceived(text) {
            root.appendLine({ kind: "message", time: root.nowTime(), date: root.nowDate(),
                              nick: root.chat.peer, text: text })
        }
        function onConnectedChanged() {
            root.appendLine({ kind: "notice", time: root.nowTime(), date: root.nowDate(),
                              nick: "", text: root.chat.connected ? qsTr("Connected.") : qsTr("Disconnected.") })
        }
        function onErrorOccurred(desc) {
            root.appendLine({ kind: "error", time: root.nowTime(), date: root.nowDate(),
                              nick: "", text: desc })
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

        // Flat header
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 46
            color: Theme.panel

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: Theme.sp4
                anchors.rightMargin: Theme.sp3
                spacing: 8

                Rectangle {
                    Layout.preferredWidth: 8
                    Layout.preferredHeight: 8
                    radius: 4
                    color: (root.chat && root.chat.connected) ? Theme.success : Theme.textDisabled
                }

                Text {
                    text: root.chat ? root.chat.peer : qsTr("DCC chat")
                    color: Theme.textPrimary
                    font { family: Theme.fontFamily; pixelSize: Theme.textBase; weight: Font.DemiBold }
                }

                Rectangle {
                    implicitWidth: p2pLbl.implicitWidth + 12
                    implicitHeight: 19
                    radius: 4
                    color: Theme.dark ? "#2A231B" : "#FEF3E6"

                    Text {
                        id: p2pLbl
                        anchors.centerIn: parent
                        text: "DCC P2P"
                        color: Theme.warning
                        font { family: Theme.fontFamilyMono; pixelSize: 10; weight: Font.DemiBold }
                    }
                }

                Item { Layout.fillWidth: true }
            }
        }

        Divider { Layout.fillWidth: true }

        IrcTextView {
            id: view
            Layout.fillWidth: true
            Layout.fillHeight: true
            showBorder: false
            selfNick: "you"
            backgroundColor: Theme.dark ? "#191F2B" : Theme.surface
            lines: root.lines
        }

        Divider { Layout.fillWidth: true }

        // Flat composer matching ComposerBar
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 58
            color: Theme.panel

            Rectangle {
                anchors {
                    fill: parent
                    leftMargin: Theme.sp3
                    rightMargin: Theme.sp3
                    topMargin: 10
                    bottomMargin: 10
                }
                radius: Theme.radiusMd
                color: Theme.surface
                border.color: field.activeFocus ? Theme.primary : Theme.border
                border.width: 1

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    spacing: Theme.sp2

                    Item {
                        Layout.fillWidth: true
                        Layout.fillHeight: true

                        Text {
                            anchors { left: parent.left; verticalCenter: parent.verticalCenter }
                            visible: field.text === ""
                            text: (root.chat && root.chat.connected)
                                ? qsTr("Message %1…").arg(root.chat.peer)
                                : qsTr("Waiting for peer…")
                            color: Theme.textDisabled
                            font { family: Theme.fontFamily; pixelSize: Theme.textSm }
                        }

                        TextInput {
                            id: field
                            anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter }
                            color: Theme.textPrimary
                            selectionColor: Theme.primary
                            font { family: Theme.fontFamilyMono; pixelSize: Theme.textSm }
                            clip: true
                            focus: true
                            enabled: root.chat && root.chat.connected
                            onAccepted: {
                                if (text === "" || !root.chat) return
                                root.chat.send(text)
                                root.appendLine({ kind: "self", time: root.nowTime(), date: root.nowDate(),
                                                  nick: "you", text: text })
                                text = ""
                            }
                        }
                    }
                }
            }
        }
    }
}
