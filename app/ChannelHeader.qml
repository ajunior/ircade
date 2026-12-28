import QtQuick
import QtQuick.Layouts
import Mahina

// Flat 54px conversation header: buffer name, editable channel topic, and
// quick right-aligned channel actions (URLs count + collapsible nick list).
Rectangle {
    id: root

    property var buffer: null
    property bool isChannel: false
    property int urlCount: 0
    property bool nickListVisible: true

    signal topicSubmitted(string newTopic)
    signal openUrls()
    signal toggleNickList()

    implicitHeight: 54
    color: Theme.panel

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: Theme.sp4
        anchors.rightMargin: Theme.sp3
        spacing: Theme.sp3

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 1

            Item { Layout.fillHeight: true }

            Text {
                Layout.fillWidth: true
                text: root.buffer ? root.buffer.name : "ircade"
                elide: Text.ElideRight
                color: Theme.textPrimary
                font { family: Theme.fontFamily; pixelSize: Theme.textBase; weight: Font.DemiBold }
            }

            Item {
                Layout.fillWidth: true
                Layout.preferredHeight: 18
                visible: root.isChannel

                property bool editing: false

                Text {
                    id: topicText
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width
                    visible: !parent.editing
                    text: (root.buffer && root.buffer.topic)
                        ? root.buffer.topic
                        : "Double-click to set a topic"
                    elide: Text.ElideRight
                    color: (root.buffer && root.buffer.topic) ? Theme.textSecondary : Theme.textDisabled
                    font { family: Theme.fontFamily; pixelSize: Theme.textXs }

                    TapHandler {
                        enabled: root.isChannel
                        onDoubleTapped: {
                            topicEdit.text = (root.buffer && root.buffer.topic) ? root.buffer.topic : ""
                            topicText.parent.editing = true
                            topicEdit.forceActiveFocus()
                        }
                    }
                }

                TextInput {
                    id: topicEdit
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width
                    visible: parent.editing
                    color: Theme.textPrimary
                    selectionColor: Theme.primary
                    font { family: Theme.fontFamily; pixelSize: Theme.textXs }
                    onAccepted: {
                        root.topicSubmitted(text)
                        parent.editing = false
                    }
                    Keys.onEscapePressed: parent.editing = false
                    onActiveFocusChanged: if (!activeFocus) parent.editing = false
                }
            }

            Item { Layout.fillHeight: true }
        }

        // Right-side flat utility buttons
        RowLayout {
            spacing: Theme.sp2

            // URL counter pill button
            Rectangle {
                id: urlsBtn
                visible: root.urlCount > 0
                implicitWidth: urlsRow.implicitWidth + 16
                implicitHeight: 30
                radius: Theme.radiusMd - 2
                color: urlsHover.hovered ? Theme.hover : Theme.surface
                border.color: Theme.border
                border.width: 1

                RowLayout {
                    id: urlsRow
                    anchors.centerIn: parent
                    spacing: 5
                    Icon { name: Icons.linkSimple; size: 14; color: Theme.textSecondary }
                    Text {
                        text: String(root.urlCount)
                        color: Theme.textSecondary
                        font { family: Theme.fontFamilyMono; pixelSize: Theme.textXs; weight: Font.Medium }
                    }
                }
                HoverHandler { id: urlsHover; cursorShape: Qt.PointingHandCursor }
                TapHandler { onTapped: root.openUrls() }
            }
            Tooltip {
                target: urlsBtn
                text: "URL grabber (Ctrl+U)"
                delay: 350
            }

            // Collapsible nicklist toggle
            Rectangle {
                id: nickToggleBtn
                visible: root.isChannel
                implicitWidth: 30
                implicitHeight: 30
                radius: Theme.radiusMd - 2
                color: root.nickListVisible
                    ? (Theme.dark ? "#212B3F" : "#E2ECFD")
                    : (nickHover.hovered ? Theme.hover : Theme.surface)
                border.color: root.nickListVisible ? "transparent" : Theme.border
                border.width: 1

                Icon {
                    anchors.centerIn: parent
                    name: Icons.users
                    size: 16
                    color: root.nickListVisible ? Theme.primary : Theme.textSecondary
                }
                HoverHandler { id: nickHover; cursorShape: Qt.PointingHandCursor }
                TapHandler { onTapped: root.toggleNickList() }
            }
            Tooltip {
                target: nickToggleBtn
                text: root.nickListVisible ? "Hide member list" : "Show member list"
                delay: 350
            }
        }
    }
}
