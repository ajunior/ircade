import QtQuick
import QtQuick.Layouts
import Mahina

// Flat 54px conversation header:
//   Row 1: buffer icon + name + channel modes pill (+ntC) + TLS/PLAIN badge
//   Row 2: editable channel topic (double-click) or network summary
//   Right: URL counter pill (Ctrl+U) + collapsible member list toggle
Rectangle {
    id: root

    property var buffer: null
    property var network: null
    property bool isChannel: false
    property int urlCount: 0
    property bool nickListVisible: true

    signal topicSubmitted(string newTopic)
    signal openUrls()
    signal toggleNickList()

    readonly property int bufferType: buffer ? buffer.bufferType : -1
    readonly property string displayName: {
        if (!buffer) return "ircade"
        if (bufferType === 1 && buffer.name.startsWith("#"))
            return buffer.name.substring(1)
        return buffer.name
    }
    readonly property string channelModes: (buffer && isChannel && buffer.modes) ? buffer.modes : ""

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
            spacing: 2

            Item { Layout.fillHeight: true }

            // ── Primary title row: icon + name + modes pill + TLS pill ───────
            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Icon {
                    visible: root.buffer !== null
                    name: root.bufferType === 0 ? Icons.hardDrives
                        : root.bufferType === 1 ? Icons.hash : Icons.at
                    size: 16
                    color: root.bufferType === 1 ? Theme.primary : Theme.textSecondary
                }

                Text {
                    text: root.displayName
                    elide: Text.ElideRight
                    color: Theme.textPrimary
                    font { family: Theme.fontFamily; pixelSize: Theme.textBase; weight: Font.DemiBold }
                }

                // Channel mode pill (+ntC)
                Rectangle {
                    visible: root.channelModes !== ""
                    implicitWidth: modeLbl.implicitWidth + 12
                    implicitHeight: 19
                    radius: 4
                    color: Theme.surface
                    border.color: Theme.border
                    border.width: 1

                    Text {
                        id: modeLbl
                        anchors.centerIn: parent
                        text: root.channelModes
                        color: Theme.textSecondary
                        font { family: Theme.fontFamilyMono; pixelSize: 10; weight: Font.Medium }
                    }
                }

                // Live TLS / Plaintext security pill (security.md §1)
                Rectangle {
                    id: tlsPill
                    visible: root.network !== null
                    readonly property bool isTls: root.network !== null && root.network.tls
                    readonly property string label: {
                        if (!root.network) return ""
                        if (!root.network.tls) return "PLAIN"
                        return root.network.tlsProtocol !== "" ? root.network.tlsProtocol : "TLS"
                    }
                    implicitWidth: tlsRow.implicitWidth + 12
                    implicitHeight: 19
                    radius: 4
                    color: isTls
                        ? (Theme.dark ? "#1B2C22" : "#E8F5E6")
                        : (Theme.dark ? "#2D1D22" : "#FDECEC")

                    RowLayout {
                        id: tlsRow
                        anchors.centerIn: parent
                        spacing: 4

                        Icon {
                            name: tlsPill.isTls ? Icons.lock : Icons.lockOpen
                            size: 10
                            color: tlsPill.isTls ? Theme.success : Theme.error
                        }
                        Text {
                            text: tlsPill.label
                            color: tlsPill.isTls ? Theme.success : Theme.error
                            font { family: Theme.fontFamilyMono; pixelSize: 10; weight: Font.DemiBold }
                        }
                    }
                }

                Item { Layout.fillWidth: true }
            }

            // ── Secondary row: inline editable topic ─────────────────────────
            Item {
                Layout.fillWidth: true
                Layout.preferredHeight: 17
                visible: root.isChannel

                property bool editing: false

                Text {
                    id: topicText
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width
                    visible: !parent.editing
                    text: (root.buffer && root.buffer.topic)
                        ? root.buffer.topic
                        : qsTr("Double-click to set a topic")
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

        // ── Right flat utility buttons ───────────────────────────────────────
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
                text: qsTr("URL grabber (Ctrl+U)")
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
                text: root.nickListVisible ? qsTr("Hide member list") : qsTr("Show member list")
                delay: 350
            }
        }
    }
}
