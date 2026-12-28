import QtQuick
import QtQuick.Layouts
import Mahina

// Confirmation gate for an incoming DCC offer. Nothing connects or writes to
// disk until the user clicks Accept here (security.md §3). A queue is kept so
// simultaneous offers are shown one at a time.
Dialog {
    id: root
    title: "Incoming DCC"
    preferredWidth: 460
    closeable: false

    required property var controller

    property var queue: []
    property var current: null

    function enqueue(offer) {
        const q = queue
        q.push(offer)
        queue = q
        if (!current) showNext()
    }
    function showNext() {
        if (queue.length === 0) { current = null; close(); return }
        const q = queue
        current = q.shift()
        queue = q
        open()
    }

    // type: 0 Unknown, 1 Chat, 2 Send
    readonly property bool isSend: current && current.type === 2

    ColumnLayout {
        width: parent.width
        spacing: Theme.sp4

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.sp3
            Icon {
                name: root.isSend ? Icons.downloadSimple : Icons.chatCircle
                size: 32
                color: Theme.warning
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                Text {
                    text: root.current
                          ? (root.isSend
                             ? (root.current.nick + " wants to send you a file")
                             : (root.current.nick + " wants to start a direct chat"))
                          : ""
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                    color: Theme.textPrimary
                    font { family: Theme.fontFamily; pixelSize: Theme.textBase; weight: Font.DemiBold }
                }
                Text {
                    visible: root.isSend
                    text: root.current
                          ? (root.current.fileName + "  ·  " + root.humanSize(root.current.fileSize))
                          : ""
                    color: Theme.textSecondary
                    font { family: Theme.fontFamilyMono; pixelSize: Theme.textSm }
                }
            }
        }

        Banner {
            Layout.fillWidth: true
            type: Banner.Type.Warning
            message: "Only accept from people you trust — a direct connection exposes your "
                + "IP address to the sender, and the file is written to your download folder."
        }

        Text {
            visible: root.isSend
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            text: root.current ? ("Will be saved to:\n" + root.current.proposedPath) : ""
            color: Theme.textSecondary
            font { family: Theme.fontFamilyMono; pixelSize: Theme.textXs }
        }
    }

    footer: RowLayout {
        spacing: Theme.sp2
        Button {
            text: "Decline"
            variant: Button.Variant.Ghost
            onClicked: {
                root.controller.declineDcc(root.current.id)
                root.showNext()
            }
        }
        Item { Layout.fillWidth: true }
        Button {
            text: "Accept && Resume"
            variant: Button.Variant.Outlined
            visible: root.isSend
            onClicked: {
                root.controller.acceptDccSend(root.current.id, true)
                root.showNext()
            }
        }
        Button {
            text: root.isSend ? "Accept" : "Accept chat"
            onClicked: {
                if (root.isSend)
                    root.controller.acceptDccSend(root.current.id, false)
                else
                    root.controller.acceptDccChat(root.current.id)
                root.showNext()
            }
        }
    }

    function humanSize(bytes) {
        if (bytes <= 0) return "unknown size"
        const units = ["B", "KB", "MB", "GB", "TB"]
        let v = bytes, i = 0
        while (v >= 1024 && i < units.length - 1) { v /= 1024; i++ }
        return v.toFixed(i === 0 ? 0 : 1) + " " + units[i]
    }
}
