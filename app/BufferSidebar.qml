pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Mahina

// Flat network & buffer treebar:
//   - Top 54px quick-switcher trigger ("Jump to…  Ctrl+T")
//   - Collapsible network sections with live connection dot & TLS/PLAIN badge
//   - Active 3px accent bar, unread/highlight badges, hover close on channels/DMs
//   - Bottom 56px self-identity footer (monogram, nick, TLS/SASL state)
Rectangle {
    id: root

    required property var model
    required property int currentIndex
    property var currentNetwork: null

    signal bufferSelected(int index)
    signal bufferClosed(int index)
    signal openQuickSwitcher()
    signal addNetworkRequested()

    // Track collapsed network names locally (pure UI state).
    property var collapsedNetworks: ({})

    function isCollapsed(netName) {
        return collapsedNetworks[netName] === true
    }

    function toggleNetwork(netName) {
        let next = Object.assign({}, collapsedNetworks)
        next[netName] = !isCollapsed(netName)
        collapsedNetworks = next
    }

    function initials(nick) {
        if (!nick || nick.length === 0) return "?"
        return nick.substring(0, Math.min(2, nick.length))
    }

    implicitWidth: 240
    color: Theme.panel

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // ── Top 54px Quick Switcher bar ──────────────────────────────────────
        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: 54

            Rectangle {
                id: jumpBtn
                anchors {
                    left: parent.left; right: parent.right
                    leftMargin: 12; rightMargin: 12
                    verticalCenter: parent.verticalCenter
                }
                height: 32
                radius: Theme.radiusMd - 2
                color: jumpHover.hovered ? Theme.hover : Theme.surface
                border.color: jumpHover.hovered ? Theme.borderStrong : Theme.border
                border.width: 1

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 6
                    spacing: 8

                    Icon {
                        name: Icons.magnifyingGlass
                        size: 13
                        color: Theme.textDisabled
                    }
                    Text {
                        Layout.fillWidth: true
                        text: qsTr("Jump to…")
                        elide: Text.ElideRight
                        color: Theme.textDisabled
                        font { family: Theme.fontFamily; pixelSize: Theme.textSm }
                    }
                    Rectangle {
                        implicitWidth: keycapLbl.implicitWidth + 10
                        implicitHeight: 20
                        radius: 4
                        color: Theme.panel
                        border.color: Theme.border
                        border.width: 1

                        Text {
                            id: keycapLbl
                            anchors.centerIn: parent
                            text: "Ctrl+T"
                            color: Theme.textDisabled
                            font { family: Theme.fontFamilyMono; pixelSize: 10; weight: Font.Medium }
                        }
                    }
                }

                HoverHandler { id: jumpHover; cursorShape: Qt.PointingHandCursor }
                TapHandler { onTapped: root.openQuickSwitcher() }
            }
        }

        Divider { Layout.fillWidth: true }

        // ── Networks & buffers list ──────────────────────────────────────────
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            // Empty state when no networks are connected yet
            ColumnLayout {
                anchors.centerIn: parent
                width: parent.width - 32
                spacing: Theme.sp2
                visible: bufferList.count === 0

                Text {
                    Layout.alignment: Qt.AlignHCenter
                    text: qsTr("No active networks")
                    color: Theme.textSecondary
                    font { family: Theme.fontFamily; pixelSize: Theme.textSm; weight: Font.DemiBold }
                }
                Button {
                    Layout.alignment: Qt.AlignHCenter
                    text: qsTr("Connect…")
                    size: Button.Size.Sm
                    onClicked: root.addNetworkRequested()
                }
            }

            ListView {
                id: bufferList
                anchors.fill: parent
                topMargin: 8
                bottomMargin: 8
                clip: true
                model: root.model
                currentIndex: root.currentIndex

                section.property: "networkName"
                section.delegate: Item {
                    id: secItem
                    required property string section

                    readonly property var netInfo: (root.model && root.model.statusRevision >= 0)
                        ? root.model.networkStatus(section)
                        : ({ connected: false, connecting: false, tls: true, tlsProtocol: "" })
                    readonly property bool collapsed: root.isCollapsed(section)

                    width: bufferList.width
                    height: 32

                    Rectangle {
                        anchors { fill: parent; leftMargin: 6; rightMargin: 6; topMargin: 2; bottomMargin: 2 }
                        radius: Theme.radiusSm
                        color: secHover.hovered ? Theme.hover : "transparent"

                        HoverHandler { id: secHover; cursorShape: Qt.PointingHandCursor }
                        TapHandler { onTapped: root.toggleNetwork(secItem.section) }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 6
                            anchors.rightMargin: 6
                            spacing: 6

                            Icon {
                                name: secItem.collapsed ? Icons.caretRight : Icons.caretDown
                                size: 11
                                color: Theme.textDisabled
                            }

                            // Live connection dot (green / amber / red)
                            Rectangle {
                                Layout.preferredWidth: 7
                                Layout.preferredHeight: 7
                                radius: 3.5
                                color: secItem.netInfo.connected ? Theme.success
                                     : secItem.netInfo.connecting ? Theme.warning
                                     : Theme.error
                            }

                            Text {
                                Layout.fillWidth: true
                                text: secItem.section
                                elide: Text.ElideRight
                                color: Theme.textSecondary
                                font {
                                    family: Theme.fontFamily
                                    pixelSize: 11
                                    weight: Font.DemiBold
                                    capitalization: Font.AllUppercase
                                    letterSpacing: 0.4
                                }
                            }

                            // TLS verified / Plaintext security badge (security.md §1)
                            Rectangle {
                                id: tlsBadge
                                readonly property bool isTls: secItem.netInfo.tls !== false
                                implicitWidth: secBadgeRow.implicitWidth + 10
                                implicitHeight: 17
                                radius: 4
                                color: isTls
                                    ? (Theme.dark ? "#1B2C22" : "#E8F5E6")
                                    : (Theme.dark ? "#2D1D22" : "#FDECEC")

                                RowLayout {
                                    id: secBadgeRow
                                    anchors.centerIn: parent
                                    spacing: 3

                                    Icon {
                                        name: tlsBadge.isTls ? Icons.lock : Icons.lockOpen
                                        size: 10
                                        color: tlsBadge.isTls ? Theme.success : Theme.error
                                    }
                                    Text {
                                        text: tlsBadge.isTls ? "TLS" : "PLAIN"
                                        color: tlsBadge.isTls ? Theme.success : Theme.error
                                        font { family: Theme.fontFamilyMono; pixelSize: 9; weight: Font.DemiBold }
                                    }
                                }
                            }
                        }
                    }
                }

                delegate: Item {
                    id: rowItem
                    required property int index
                    required property string name
                    required property string networkName
                    required property int type
                    required property int unread
                    required property bool highlight

                    readonly property bool isActive: index === root.currentIndex
                    readonly property bool hiddenByCollapse: root.isCollapsed(networkName) && !isActive

                    width: bufferList.width
                    height: hiddenByCollapse ? 0 : 33
                    visible: !hiddenByCollapse

                    Rectangle {
                        anchors {
                            fill: parent
                            leftMargin: 8
                            rightMargin: 8
                            topMargin: 1
                            bottomMargin: 1
                        }
                        radius: Theme.radiusMd - 2
                        color: rowItem.isActive
                            ? (Theme.dark ? "#212B3F" : "#E2ECFD")
                            : (rowHover.hovered ? Theme.hover : "transparent")

                        // 3px flat left accent bar for the active buffer
                        Rectangle {
                            visible: rowItem.isActive
                            anchors { left: parent.left; verticalCenter: parent.verticalCenter }
                            width: 3
                            height: 18
                            radius: 1.5
                            color: Theme.primary
                        }

                        HoverHandler { id: rowHover; cursorShape: Qt.PointingHandCursor }
                        TapHandler { onTapped: root.bufferSelected(rowItem.index) }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 6
                            spacing: Theme.sp2

                            // Distinct visual cues: server blade / # channel / DM online dot
                            Item {
                                implicitWidth: 14
                                implicitHeight: 14

                                Icon {
                                    anchors.centerIn: parent
                                    visible: rowItem.type !== 2
                                    name: rowItem.type === 0 ? Icons.hardDrives : Icons.hash
                                    size: 14
                                    color: rowItem.isActive ? Theme.primary
                                         : rowItem.highlight ? Theme.warning
                                         : rowItem.unread > 0 ? Theme.textPrimary : Theme.textSecondary
                                }
                                Rectangle {
                                    anchors.centerIn: parent
                                    visible: rowItem.type === 2
                                    width: 7
                                    height: 7
                                    radius: 3.5
                                    color: rowItem.highlight ? Theme.warning
                                         : rowItem.isActive ? Theme.primary : Theme.success
                                }
                            }

                            Text {
                                Layout.fillWidth: true
                                text: rowItem.type === 1 && rowItem.name.startsWith("#")
                                    ? rowItem.name.substring(1)
                                    : rowItem.name
                                elide: Text.ElideRight
                                color: rowItem.highlight ? Theme.warning
                                     : (rowItem.isActive || rowItem.unread > 0) ? Theme.textPrimary
                                     : Theme.textSecondary
                                font {
                                    family: Theme.fontFamily
                                    pixelSize: Theme.textSm
                                    weight: (rowItem.isActive || rowItem.unread > 0) ? Font.DemiBold : Font.Normal
                                }
                            }

                            // Hover close button for channels & DMs (never for server console)
                            Rectangle {
                                visible: rowItem.type !== 0 && rowHover.hovered
                                implicitWidth: 20
                                implicitHeight: 20
                                radius: 4
                                color: closeHover.hovered ? Theme.hover : "transparent"

                                Icon {
                                    anchors.centerIn: parent
                                    name: Icons.x
                                    size: 11
                                    color: closeHover.hovered ? Theme.textPrimary : Theme.textSecondary
                                }
                                HoverHandler { id: closeHover; cursorShape: Qt.PointingHandCursor }
                                TapHandler { onTapped: root.bufferClosed(rowItem.index) }
                            }

                            Badge {
                                visible: rowItem.unread > 0 && !(rowItem.type !== 0 && rowHover.hovered)
                                text: rowItem.unread > 99 ? "99+" : String(rowItem.unread)
                                pill: true
                                colorScheme: rowItem.highlight ? Badge.Color.Warning : Badge.Color.Default
                            }
                        }
                    }
                }
            }
        }

        // ── Bottom 56px Self Identity Footer ─────────────────────────────────
        Divider { Layout.fillWidth: true }

        Rectangle {
            id: footerBox
            Layout.fillWidth: true
            Layout.preferredHeight: 56
            color: footerHover.hovered ? Theme.hover : Theme.panel

            readonly property var net: root.currentNetwork
            readonly property bool isConnected: net !== null && net.connected
            readonly property bool isConnecting: net !== null && (net.connectionState === 1 || net.connectionState === 2)
            readonly property string subtitleText: {
                if (!net) return qsTr("Click to connect")
                let parts = []
                if (net.tls)
                    parts.push(net.tlsProtocol !== "" ? net.tlsProtocol : "TLS")
                else
                    parts.push(qsTr("Plaintext"))
                if (net.saslAuthenticated)
                    parts.push("SASL")
                if (isConnecting)
                    parts.push(qsTr("Connecting…"))
                else if (!isConnected)
                    parts.push(qsTr("Offline"))
                return parts.join(" · ")
            }

            HoverHandler { id: footerHover; cursorShape: Qt.PointingHandCursor }
            TapHandler { onTapped: root.addNetworkRequested() }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 12
                spacing: 10

                // Flat monogram avatar + live connection status dot
                Item {
                    implicitWidth: 32
                    implicitHeight: 32

                    Rectangle {
                        anchors.fill: parent
                        radius: 7
                        color: Theme.dark ? "#1E2A42" : "#E7EFFD"

                        Text {
                            anchors.centerIn: parent
                            text: root.initials(footerBox.net ? footerBox.net.nick : "")
                            color: Theme.primary
                            font { family: Theme.fontFamilyMono; pixelSize: Theme.textSm; weight: Font.DemiBold }
                        }
                    }

                    Rectangle {
                        anchors { right: parent.right; bottom: parent.bottom; rightMargin: -2; bottomMargin: -2 }
                        width: 10
                        height: 10
                        radius: 5
                        color: footerBox.isConnected ? Theme.success
                             : footerBox.isConnecting ? Theme.warning
                             : Theme.textDisabled
                        border.color: Theme.panel
                        border.width: 2
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 1

                    Text {
                        Layout.fillWidth: true
                        text: footerBox.net ? footerBox.net.nick : qsTr("Not connected")
                        elide: Text.ElideRight
                        color: Theme.textPrimary
                        font { family: Theme.fontFamily; pixelSize: Theme.textSm; weight: Font.DemiBold }
                    }
                    Text {
                        Layout.fillWidth: true
                        text: footerBox.subtitleText
                        elide: Text.ElideRight
                        color: (footerBox.net && !footerBox.net.tls) ? Theme.error : Theme.textDisabled
                        font { family: Theme.fontFamilyMono; pixelSize: 10 }
                    }
                }
            }

            Tooltip {
                target: footerBox
                text: qsTr("Manage networks & connections (Ctrl+E)")
                delay: 400
            }
        }
    }
}
