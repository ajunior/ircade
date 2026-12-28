import QtQuick
import QtQuick.Layouts
import Mahina

// Collapsible right-hand channel member list with synchronized IrcPalette
// nick colors and built-in + mSL-script context menu actions.
Rectangle {
    id: root

    property var model: null
    property string channelName: ""
    required property var controller

    signal nickClicked(string nick)
    signal commandRequested(string command)

    implicitWidth: 204
    color: Theme.panel

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // 54px flat top header aligned with ChannelHeader
        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: 54

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: Theme.sp4
                anchors.rightMargin: Theme.sp3
                spacing: Theme.sp2

                Text {
                    text: "MEMBERS"
                    color: Theme.textSecondary
                    font {
                        family: Theme.fontFamily
                        pixelSize: Theme.textXs
                        weight: Font.DemiBold
                        letterSpacing: 0.4
                    }
                }
                Badge {
                    text: String(nickList.count)
                    pill: true
                    colorScheme: Badge.Color.Default
                }
                Item { Layout.fillWidth: true }
            }
        }

        Divider { Layout.fillWidth: true }

        ListView {
            id: nickList
            Layout.fillWidth: true
            Layout.fillHeight: true
            topMargin: 6
            bottomMargin: 6
            clip: true
            model: root.model

            delegate: Rectangle {
                id: nickRow
                required property string nick
                required property string prefix
                required property bool away

                width: nickList.width
                height: 28
                color: nickHover.hovered ? Theme.hover : "transparent"

                HoverHandler { id: nickHover; cursorShape: Qt.PointingHandCursor }
                TapHandler {
                    acceptedButtons: Qt.LeftButton
                    onTapped: root.nickClicked(nickRow.nick)
                }

                ContextMenu {
                    id: nickMenu
                    anchor: nickRow

                    readonly property var builtins: [
                        { label: "Query",  icon: Icons.at },
                        { label: "Whois",  icon: Icons.gear },
                        null,
                        { label: "Op" }, { label: "Deop" },
                        { label: "Voice" }, { label: "Devoice" },
                        null,
                        { label: "Kick" },
                        { label: "Ignore", danger: true },
                    ]
                    property var scriptItems: []

                    function rebuild() {
                        scriptItems = root.controller.scriptMenu("nicklist", nickRow.nick)
                        let m = builtins.slice()
                        if (scriptItems.length > 0) {
                            m.push(null)
                            for (const it of scriptItems)
                                if (!it.separator && it.command !== "")
                                    m.push({ label: it.label, command: it.command })
                        }
                        model = m
                    }
                    Component.onCompleted: rebuild()

                    onTriggered: (index, item) => {
                        const n = nickRow.nick
                        const c = root.channelName
                        if (item.command !== undefined) {
                            root.controller.runScriptMenuCommand(item.command, n)
                            return
                        }
                        switch (item.label) {
                        case "Query":   root.commandRequested("/query " + n); break
                        case "Whois":   root.commandRequested("/whois " + n); break
                        case "Op":      root.commandRequested("/mode " + c + " +o " + n); break
                        case "Deop":    root.commandRequested("/mode " + c + " -o " + n); break
                        case "Voice":   root.commandRequested("/mode " + c + " +v " + n); break
                        case "Devoice": root.commandRequested("/mode " + c + " -v " + n); break
                        case "Kick":    root.commandRequested("/kick " + n); break
                        case "Ignore":  root.commandRequested("/ignore " + n); break
                        }
                    }
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: Theme.sp4
                    anchors.rightMargin: Theme.sp3
                    spacing: 4

                    Text {
                        text: nickRow.prefix
                        color: IrcPalette.modeColor(nickRow.prefix)
                        font { family: Theme.fontFamilyMono; pixelSize: Theme.textSm; weight: Font.DemiBold }
                        visible: nickRow.prefix !== ""
                    }
                    Text {
                        Layout.fillWidth: true
                        text: nickRow.nick
                        elide: Text.ElideRight
                        color: nickRow.away ? Theme.textDisabled : IrcPalette.nickColor(nickRow.nick)
                        font { family: Theme.fontFamilyMono; pixelSize: Theme.textSm }
                    }
                    Text {
                        visible: nickRow.away
                        text: "away"
                        color: Theme.textDisabled
                        font { family: Theme.fontFamily; pixelSize: 10 }
                    }
                }
            }
        }
    }
}
