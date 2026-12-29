import QtQuick
import QtQuick.Layouts
import Mahina

// URL grabber (mIRC's URL list): links seen in conversations.
Dialog {
    id: root
    title: qsTr("URLs")
    preferredWidth: 620

    required property var controller

    ColumnLayout {
        width: parent.width
        spacing: Theme.sp2

        Text {
            visible: root.controller.urls.length === 0
            text: qsTr("No URLs seen yet.")
            color: Theme.textSecondary
            font { family: Theme.fontFamily; pixelSize: Theme.textSm }
        }

        ListView {
            Layout.fillWidth: true
            Layout.preferredHeight: 360
            visible: root.controller.urls.length > 0
            clip: true
            // newest first
            model: [...root.controller.urls].reverse()

            delegate: Rectangle {
                required property var modelData
                width: ListView.view.width
                height: 40
                radius: Theme.radiusSm
                color: urlHover.hovered ? Theme.surface : "transparent"
                HoverHandler { id: urlHover }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: Theme.sp2
                    anchors.rightMargin: Theme.sp2
                    spacing: Theme.sp2

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Text {
                            Layout.fillWidth: true
                            text: modelData.url
                            elide: Text.ElideMiddle
                            color: Theme.info
                            font { family: Theme.fontFamilyMono; pixelSize: Theme.textXs }
                        }
                        Text {
                            text: qsTr("%1 in %2").arg(modelData.nick).arg(modelData.buffer)
                            color: Theme.textSecondary
                            font { family: Theme.fontFamily; pixelSize: Theme.textXs }
                        }
                    }
                    CopyButton { text: modelData.url; size: "sm" }
                    Button {
                        text: qsTr("Open")
                        size: Button.Size.Sm
                        onClicked: root.controller.openUrl(modelData.url)
                    }
                }
            }
        }
    }

    footer: RowLayout {
        Item { Layout.fillWidth: true }
        Button { text: qsTr("Close"); variant: Button.Variant.Outlined; onClicked: root.close() }
    }
}
