import QtQuick
import QtQuick.Layouts
import Mahina

// Flat inline confirmation bar for incoming DCC offers (security.md §3).
// Appears above the message pane without blocking the whole window; nothing
// connects or writes to disk until the user explicitly clicks Accept.
Rectangle {
    id: root

    required property var controller

    property var queue: []
    property var current: null

    readonly property bool isSend: current !== null && current.type === 2
    readonly property int pendingCount: (current !== null ? 1 : 0) + queue.length

    function enqueue(offer) {
        let q = queue.slice()
        q.push(offer)
        queue = q
        if (!current)
            showNext()
    }

    function showNext() {
        if (queue.length === 0) {
            current = null
            return
        }
        let q = queue.slice()
        current = q.shift()
        queue = q
    }

    function humanSize(bytes) {
        if (!bytes || bytes <= 0) return qsTr("unknown size")
        const units = ["B", "KB", "MB", "GB", "TB"]
        let v = bytes, i = 0
        while (v >= 1024 && i < units.length - 1) { v /= 1024; i++ }
        return v.toFixed(i === 0 ? 0 : 1) + " " + units[i]
    }

    visible: current !== null
    implicitHeight: visible ? 54 : 0
    color: Theme.dark ? "#2A231B" : "#FEF3E6"

    // 3px flat amber left accent bar
    Rectangle {
        anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
        width: 3
        color: Theme.warning
    }

    // 1px bottom hairline
    Rectangle {
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: 1
        color: Theme.border
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 14
        anchors.rightMargin: 12
        spacing: 10

        Icon {
            name: Icons.shieldWarning
            size: 18
            color: Theme.warning
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2

            RowLayout {
                Layout.fillWidth: true
                spacing: 6

                Text {
                    text: root.current
                        ? (root.isSend
                           ? qsTr("DCC SEND from %1:").arg(root.current.nick)
                           : qsTr("DCC CHAT from %1").arg(root.current.nick))
                        : ""
                    color: Theme.textPrimary
                    font { family: Theme.fontFamily; pixelSize: Theme.textSm; weight: Font.DemiBold }
                }

                Text {
                    visible: root.isSend && root.current !== null
                    Layout.fillWidth: true
                    elide: Text.ElideMiddle
                    text: root.current
                        ? (root.current.fileName + " (" + root.humanSize(root.current.fileSize) + ")")
                        : ""
                    color: Theme.warning
                    font { family: Theme.fontFamilyMono; pixelSize: Theme.textXs; weight: Font.DemiBold }
                }

                Text {
                    visible: root.queue.length > 0
                    text: qsTr("(+%1 more)").arg(root.queue.length)
                    color: Theme.textSecondary
                    font { family: Theme.fontFamilyMono; pixelSize: 10 }
                }
            }

            Text {
                Layout.fillWidth: true
                elide: Text.ElideMiddle
                text: root.isSend && root.current
                    ? qsTr("Direct transfer exposes your IP address. Save to: %1").arg(root.current.proposedPath)
                    : qsTr("Direct peer-to-peer chat exposes your IP address to the sender.")
                color: Theme.textSecondary
                font { family: Theme.fontFamily; pixelSize: Theme.textXs }
            }
        }

        Button {
            visible: root.isSend
            text: qsTr("Resume")
            variant: Button.Variant.Outlined
            size: Button.Size.Sm
            onClicked: {
                root.controller.acceptDccSend(root.current.id, true)
                root.showNext()
            }
        }

        Button {
            text: root.isSend ? qsTr("Accept") : qsTr("Accept chat")
            size: Button.Size.Sm
            onClicked: {
                if (root.isSend)
                    root.controller.acceptDccSend(root.current.id, false)
                else
                    root.controller.acceptDccChat(root.current.id)
                root.showNext()
            }
        }

        Button {
            text: qsTr("Decline")
            variant: Button.Variant.Ghost
            size: Button.Size.Sm
            onClicked: {
                root.controller.declineDcc(root.current.id)
                root.showNext()
            }
        }
    }
}
