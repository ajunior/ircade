pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Mahina

// Slim 54px flat activity/tool rail on the far left of the window.
// Surfaces every built-in dialog (Networks, /list, URL Grabber, DCC Transfers,
// mSL Scripts, Settings) and theme switching in one click.
Rectangle {
    id: root

    property int urlCount: 0
    property int transferCount: 0
    property bool hasScripts: false
    property bool sidebarVisible: true

    signal toggleSidebar()
    signal openNetworks()
    signal openChannelList()
    signal openUrls()
    signal openTransfers()
    signal openScripts()
    signal toggleTheme()
    signal openSettings()

    implicitWidth: 54
    color: Theme.dark ? "#10141C" : "#E5E9F3"

    // Shared flat rail button with hover tint, optional active bar and badge.
    component RailButton: Item {
        id: btn
        property string iconName: ""
        property string tip: ""
        property bool active: false
        property string badgeText: ""
        property color badgeColor: Theme.primary
        property bool showDot: false
        property color dotColor: Theme.success
        signal clicked()

        Layout.fillWidth: true
        Layout.preferredHeight: 44

        // 3px flat left accent bar when active
        Rectangle {
            visible: btn.active
            anchors { left: parent.left; verticalCenter: parent.verticalCenter }
            width: 3
            height: 24
            radius: 1.5
            color: Theme.primary
        }

        Rectangle {
            id: hit
            anchors.centerIn: parent
            width: 36
            height: 36
            radius: Theme.radiusMd
            color: btn.active
                ? (Theme.dark ? "#212B3F" : "#D6E3FC")
                : (hover.hovered ? Theme.hover : "transparent")

            Icon {
                anchors.centerIn: parent
                name: btn.iconName
                size: 19
                color: btn.active ? Theme.primary
                     : hover.hovered ? Theme.textPrimary : Theme.textSecondary
            }

            // Optional numeric badge (e.g., active DCC transfers / URLs)
            Rectangle {
                visible: btn.badgeText !== ""
                anchors { right: parent.right; top: parent.top; rightMargin: -2; topMargin: -2 }
                width: Math.max(16, badgeLbl.implicitWidth + 8)
                height: 16
                radius: 8
                color: btn.badgeColor
                border.color: root.color
                border.width: 1.5

                Text {
                    id: badgeLbl
                    anchors.centerIn: parent
                    text: btn.badgeText
                    color: Theme.textOnPrimary
                    font { family: Theme.fontFamilyMono; pixelSize: 9; weight: Font.Bold }
                }
            }

            // Optional small status dot (e.g., mSL scripts loaded)
            Rectangle {
                visible: btn.showDot && btn.badgeText === ""
                anchors { right: parent.right; top: parent.top; rightMargin: 3; topMargin: 3 }
                width: 8
                height: 8
                radius: 4
                color: btn.dotColor
                border.color: root.color
                border.width: 1.5
            }

            HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
            TapHandler { onTapped: btn.clicked() }
        }

        Tooltip {
            target: hit
            text: btn.tip
            delay: 350
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 2

        // Brand mark aligned with the 54px top header plane
        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: 54

            Image {
                anchors.centerIn: parent
                width: 30
                height: 30
                source: "qrc:/ircade/ircade-128.png"
                sourceSize.width: 64
                sourceSize.height: 64
                smooth: true
                mipmap: true
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.leftMargin: 10
            Layout.rightMargin: 10
            Layout.bottomMargin: 6
            Layout.preferredHeight: 1
            color: Theme.border
        }

        RailButton {
            iconName: Icons.hash
            tip: qsTr("Channels (toggle sidebar)")
            active: root.sidebarVisible
            onClicked: root.toggleSidebar()
        }

        RailButton {
            iconName: Icons.hardDrives
            tip: qsTr("Networks (Ctrl+E)")
            onClicked: root.openNetworks()
        }

        RailButton {
            iconName: Icons.listBullets
            tip: qsTr("Channel list (Ctrl+L)")
            onClicked: root.openChannelList()
        }

        RailButton {
            iconName: Icons.linkSimple
            tip: qsTr("URL grabber (Ctrl+U)")
            badgeText: root.urlCount > 0 ? (root.urlCount > 99 ? "99+" : String(root.urlCount)) : ""
            badgeColor: Theme.info
            onClicked: root.openUrls()
        }

        RailButton {
            iconName: Icons.downloadSimple
            tip: qsTr("File transfers (Ctrl+D)")
            badgeText: root.transferCount > 0 ? String(root.transferCount) : ""
            badgeColor: Theme.primary
            onClicked: root.openTransfers()
        }

        RailButton {
            iconName: Icons.terminal
            tip: qsTr("mSL Scripts (Ctrl+R)")
            showDot: root.hasScripts
            dotColor: Theme.success
            onClicked: root.openScripts()
        }

        Item { Layout.fillHeight: true }

        RailButton {
            iconName: Theme.dark ? Icons.sun : Icons.moon
            tip: Theme.dark ? qsTr("Switch to light theme") : qsTr("Switch to dark theme")
            onClicked: root.toggleTheme()
        }

        RailButton {
            Layout.bottomMargin: 6
            iconName: Icons.gear
            tip: qsTr("Settings (Ctrl+,)")
            onClicked: root.openSettings()
        }
    }
}
