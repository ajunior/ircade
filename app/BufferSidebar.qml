import QtQuick
import QtQuick.Layouts
import Mahina

// Flat network & buffer treebar (server console, channels, direct messages).
Rectangle {
    id: root

    required property var model
    required property int currentIndex

    signal bufferSelected(int index)
    signal addNetworkRequested()

    implicitWidth: 240
    color: Theme.panel

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // 54px flat top bar aligned with ActivityRail and ChannelHeader
        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: 54

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: Theme.sp4
                anchors.rightMargin: Theme.sp2
                spacing: Theme.sp2

                Text {
                    Layout.fillWidth: true
                    text: "ircade"
                    color: Theme.textPrimary
                    font { family: Theme.fontFamily; pixelSize: Theme.textBase; weight: Font.DemiBold }
                }

                Button {
                    id: addBtn
                    variant: Button.Variant.Ghost
                    size: Button.Size.Sm
                    iconName: Icons.plus
                    iconOnly: true
                    onClicked: root.addNetworkRequested()
                }
                Tooltip {
                    target: addBtn
                    text: "Add or connect network (Ctrl+E)"
                    delay: 350
                }
            }
        }

        Divider { Layout.fillWidth: true }

        ListView {
            id: bufferList
            Layout.fillWidth: true
            Layout.fillHeight: true
            topMargin: 6
            bottomMargin: 6
            clip: true
            model: root.model
            currentIndex: root.currentIndex

            section.property: "networkName"
            section.delegate: Item {
                required property string section
                width: bufferList.width
                height: 30
                Text {
                    anchors { left: parent.left; leftMargin: Theme.sp4; bottom: parent.bottom; bottomMargin: 5 }
                    text: section
                    color: Theme.textSecondary
                    font {
                        family: Theme.fontFamily
                        pixelSize: Theme.textXs
                        weight: Font.DemiBold
                        capitalization: Font.AllUppercase
                        letterSpacing: 0.4
                    }
                }
            }

            delegate: Item {
                id: rowItem
                required property int index
                required property string name
                required property int type
                required property int unread
                required property bool highlight

                readonly property bool isActive: index === root.currentIndex

                width: bufferList.width
                height: 34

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
                        anchors.rightMargin: 8
                        spacing: Theme.sp2

                        Icon {
                            name: rowItem.type === 0 ? Icons.hardDrives
                                : rowItem.type === 1 ? Icons.hash : Icons.at
                            size: 14
                            color: rowItem.isActive ? Theme.primary
                                 : rowItem.highlight ? Theme.warning
                                 : rowItem.unread > 0 ? Theme.textPrimary : Theme.textSecondary
                        }

                        Text {
                            Layout.fillWidth: true
                            text: rowItem.name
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

                        Badge {
                            visible: rowItem.unread > 0
                            text: rowItem.unread > 99 ? "99+" : String(rowItem.unread)
                            pill: true
                            colorScheme: rowItem.highlight ? Badge.Color.Warning : Badge.Color.Default
                        }
                    }
                }
            }
        }
    }
}
