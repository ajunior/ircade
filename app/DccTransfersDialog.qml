import QtQuick
import QtQuick.Layouts
import Mahina

// Transfer manager: live progress for every accepted DCC file transfer.
Dialog {
    id: root
    title: qsTr("File transfers")
    preferredWidth: 620

    required property var controller

    // state enum: 0 Pending 1 Connecting 2 Active 3 Completed 4 Failed 5 Cancelled
    function stateLabel(s) {
        return [
            qsTr("Pending"), qsTr("Connecting"), qsTr("Transferring"),
            qsTr("Completed"), qsTr("Failed"), qsTr("Cancelled")
        ][s] || ""
    }
    function stateColor(s) {
        if (s === 3) return Theme.success
        if (s === 4 || s === 5) return Theme.error
        if (s === 2) return Theme.info
        return Theme.textSecondary
    }
    function humanSize(bytes) {
        if (bytes <= 0) return "0 B"
        const units = ["B", "KB", "MB", "GB", "TB"]
        let v = bytes, i = 0
        while (v >= 1024 && i < units.length - 1) { v /= 1024; i++ }
        return v.toFixed(i === 0 ? 0 : 1) + " " + units[i]
    }

    ColumnLayout {
        width: parent.width
        spacing: Theme.sp3

        Text {
            visible: root.controller.dcc.count === 0
            text: qsTr("No transfers yet. Files people send you appear here after you accept them.")
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
            color: Theme.textSecondary
            font { family: Theme.fontFamily; pixelSize: Theme.textSm }
        }

        ListView {
            Layout.fillWidth: true
            Layout.preferredHeight: 340
            clip: true
            spacing: Theme.sp1
            model: root.controller.dcc

            delegate: Rectangle {
                required property int index
                required property string fileName
                required property string peer
                required property bool incoming
                required property var fileSize
                required property var transferred
                required property int xferState
                required property real rate
                required property string error

                width: ListView.view.width
                height: 60
                radius: Theme.radiusMd
                color: Theme.surface

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: Theme.sp2
                    spacing: 2

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.sp2
                        Icon {
                            name: incoming ? Icons.downloadSimple : Icons.uploadSimple
                            size: 16
                            color: Theme.textSecondary
                        }
                        Text {
                            text: fileName
                            color: Theme.textPrimary
                            font { family: Theme.fontFamilyMono; pixelSize: Theme.textSm; weight: Font.DemiBold }
                        }
                        Text {
                            text: incoming ? qsTr("from %1").arg(peer) : qsTr("to %1").arg(peer)
                            color: Theme.textSecondary
                            font { family: Theme.fontFamily; pixelSize: Theme.textXs }
                        }
                        Item { Layout.fillWidth: true }
                        Text {
                            text: root.stateLabel(xferState)
                            color: root.stateColor(xferState)
                            font { family: Theme.fontFamily; pixelSize: Theme.textXs; weight: Font.DemiBold }
                        }
                        Button {
                            visible: xferState <= 2
                            text: qsTr("Cancel")
                            size: Button.Size.Sm
                            variant: Button.Variant.Ghost
                            onClicked: root.controller.dcc.removeTransfer(index)
                        }
                    }

                    ProgressBar {
                        Layout.fillWidth: true
                        visible: xferState <= 3 && fileSize > 0
                        value: fileSize > 0 ? Math.min(1, transferred / fileSize) : 0
                    }

                    Text {
                        Layout.fillWidth: true
                        text: xferState === 4 ? error
                            : (root.humanSize(transferred) + " / " + root.humanSize(fileSize)
                               + (xferState === 2 && rate > 0 ? "  ·  " + root.humanSize(rate) + "/s" : ""))
                        elide: Text.ElideRight
                        color: xferState === 4 ? Theme.error : Theme.textSecondary
                        font { family: Theme.fontFamily; pixelSize: Theme.textXs }
                    }
                }
            }
        }
    }

    footer: RowLayout {
        Button {
            text: qsTr("Clear finished")
            variant: Button.Variant.Ghost
            onClicked: root.controller.dcc.clearFinished()
        }
        Item { Layout.fillWidth: true }
        Button { text: qsTr("Close"); variant: Button.Variant.Outlined; onClicked: root.close() }
    }
}
