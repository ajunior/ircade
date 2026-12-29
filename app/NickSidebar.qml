import QtQuick
import QtQuick.Layouts
import Mahina

// Collapsible right-hand channel member list:
//   - 54px flat header: MEMBERS + total pill + mode summary (@ops +voiced)
//   - Flat inline nick filter ("Filter nicks…")
//   - Mode-grouped sections (OPERATORS / VOICED / USERS) with counts
//   - Synchronized IrcPalette nick colors, "you"/"away" tags, and mSL context menu
Rectangle {
    id: root

    property var model: null
    property string channelName: ""
    property string selfNick: ""
    required property var controller

    signal nickClicked(string nick)
    signal commandRequested(string command)

    readonly property string query: filterInput.text.trim().toLowerCase()
    readonly property int totalCount: model ? model.count : 0
    readonly property string modeSummary: model ? model.modeSummary : ""

    onChannelNameChanged: filterInput.text = ""

    implicitWidth: 208
    color: Theme.panel

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // ── 54px flat top header aligned with ChannelHeader ──────────────────
        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: 54

            ColumnLayout {
                anchors.fill: parent
                anchors.leftMargin: Theme.sp3
                anchors.rightMargin: Theme.sp3
                spacing: 2

                Item { Layout.fillHeight: true }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    Text {
                        text: qsTr("MEMBERS")
                        color: Theme.textSecondary
                        font {
                            family: Theme.fontFamily
                            pixelSize: 11
                            weight: Font.DemiBold
                            letterSpacing: 0.4
                        }
                    }

                    Rectangle {
                        implicitWidth: countLbl.implicitWidth + 12
                        implicitHeight: 18
                        radius: 9
                        color: Theme.surface
                        border.color: Theme.border
                        border.width: 1

                        Text {
                            id: countLbl
                            anchors.centerIn: parent
                            text: String(root.totalCount)
                            color: Theme.textPrimary
                            font { family: Theme.fontFamilyMono; pixelSize: 10; weight: Font.DemiBold }
                        }
                    }

                    Item { Layout.fillWidth: true }
                }

                Text {
                    Layout.fillWidth: true
                    visible: root.modeSummary !== ""
                    text: root.modeSummary
                    elide: Text.ElideRight
                    color: Theme.textDisabled
                    font { family: Theme.fontFamilyMono; pixelSize: 10 }
                }

                Item { Layout.fillHeight: true }
            }
        }

        Divider { Layout.fillWidth: true }

        // ── Flat inline nick filter ──────────────────────────────────────────
        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: 46

            Rectangle {
                anchors {
                    left: parent.left; right: parent.right
                    leftMargin: 10; rightMargin: 10
                    verticalCenter: parent.verticalCenter
                }
                height: 28
                radius: Theme.radiusMd - 2
                color: Theme.surface
                border.color: filterInput.activeFocus ? Theme.primary : Theme.border
                border.width: 1

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    anchors.rightMargin: 6
                    spacing: 6

                    Icon {
                        name: Icons.magnifyingGlass
                        size: 12
                        color: Theme.textDisabled
                    }

                    Item {
                        Layout.fillWidth: true
                        Layout.fillHeight: true

                        Text {
                            anchors { left: parent.left; verticalCenter: parent.verticalCenter }
                            visible: filterInput.text === ""
                            text: qsTr("Filter nicks…")
                            color: Theme.textDisabled
                            font { family: Theme.fontFamily; pixelSize: Theme.textXs }
                        }

                        TextInput {
                            id: filterInput
                            anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter }
                            color: Theme.textPrimary
                            selectionColor: Theme.primary
                            font { family: Theme.fontFamily; pixelSize: Theme.textXs }
                            clip: true
                            Keys.onEscapePressed: text = ""
                        }
                    }

                    // Clear filter button
                    Rectangle {
                        visible: filterInput.text !== ""
                        implicitWidth: 16
                        implicitHeight: 16
                        radius: 8
                        color: clearHover.hovered ? Theme.hover : "transparent"

                        Icon {
                            anchors.centerIn: parent
                            name: Icons.x
                            size: 10
                            color: Theme.textSecondary
                        }
                        HoverHandler { id: clearHover; cursorShape: Qt.PointingHandCursor }
                        TapHandler { onTapped: filterInput.text = "" }
                    }
                }
            }
        }

        // ── Grouped member list ──────────────────────────────────────────────
        ListView {
            id: nickList
            Layout.fillWidth: true
            Layout.fillHeight: true
            bottomMargin: 8
            clip: true
            model: root.model

            section.property: "group"
            section.delegate: Item {
                id: secHdr
                required property string section
                readonly property bool showHeader: root.query === ""
                readonly property int secCount: (root.model && root.totalCount >= 0)
                    ? root.model.groupCount(section) : 0

                width: nickList.width
                height: showHeader ? 26 : 0
                visible: showHeader

                RowLayout {
                    anchors {
                        left: parent.left; right: parent.right; bottom: parent.bottom
                        leftMargin: 12; rightMargin: 12; bottomMargin: 4
                    }
                    spacing: 6

                    Text {
                        text: secHdr.section
                        color: Theme.textDisabled
                        font {
                            family: Theme.fontFamily
                            pixelSize: 10
                            weight: Font.DemiBold
                            capitalization: Font.AllUppercase
                            letterSpacing: 0.4
                        }
                    }
                    Text {
                        text: String(secHdr.secCount)
                        color: Theme.textDisabled
                        font { family: Theme.fontFamilyMono; pixelSize: 10; weight: Font.Medium }
                    }
                    Item { Layout.fillWidth: true }
                }
            }

            delegate: Item {
                id: nickRow
                required property string nick
                required property string prefix
                required property bool away

                readonly property bool matches: root.query === ""
                    || nick.toLowerCase().indexOf(root.query) !== -1
                readonly property bool isSelf: root.selfNick !== ""
                    && nick.toLowerCase() === root.selfNick.toLowerCase()

                width: nickList.width
                height: matches ? 27 : 0
                visible: matches

                Rectangle {
                    anchors {
                        fill: parent
                        leftMargin: 6
                        rightMargin: 6
                        topMargin: 1
                        bottomMargin: 1
                    }
                    radius: Theme.radiusSm + 1
                    color: nickHover.hovered ? Theme.hover
                         : nickRow.isSelf ? (Theme.dark ? "#1E2534" : "#E7EBF5")
                         : "transparent"

                    HoverHandler { id: nickHover; cursorShape: Qt.PointingHandCursor }
                    TapHandler {
                        acceptedButtons: Qt.LeftButton
                        onTapped: root.nickClicked(nickRow.nick)
                    }

                    ContextMenu {
                        id: nickMenu
                        anchor: nickRow

                        readonly property var builtins: [
                            { label: qsTr("Query"),   action: "query",   icon: Icons.at },
                            { label: qsTr("Whois"),   action: "whois",   icon: Icons.gear },
                            null,
                            { label: qsTr("Op"),      action: "op" },
                            { label: qsTr("Deop"),    action: "deop" },
                            { label: qsTr("Voice"),   action: "voice" },
                            { label: qsTr("Devoice"), action: "devoice" },
                            null,
                            { label: qsTr("Kick"),    action: "kick" },
                            { label: qsTr("Ignore"),  action: "ignore",  danger: true },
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
                            switch (item.action) {
                            case "query":   root.commandRequested("/query " + n); break
                            case "whois":   root.commandRequested("/whois " + n); break
                            case "op":      root.commandRequested("/mode " + c + " +o " + n); break
                            case "deop":    root.commandRequested("/mode " + c + " -o " + n); break
                            case "voice":   root.commandRequested("/mode " + c + " +v " + n); break
                            case "devoice": root.commandRequested("/mode " + c + " -v " + n); break
                            case "kick":    root.commandRequested("/kick " + n); break
                            case "ignore":  root.commandRequested("/ignore " + n); break
                            }
                        }
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 8
                        anchors.rightMargin: 8
                        spacing: 6

                        // Mode prefix (@/+) or presence dot for regular users
                        Item {
                            implicitWidth: 12
                            implicitHeight: 14

                            Text {
                                anchors.centerIn: parent
                                visible: nickRow.prefix !== ""
                                text: nickRow.prefix
                                color: IrcPalette.modeColor(nickRow.prefix)
                                font { family: Theme.fontFamilyMono; pixelSize: Theme.textSm; weight: Font.DemiBold }
                            }
                            Rectangle {
                                anchors.centerIn: parent
                                visible: nickRow.prefix === ""
                                width: 6
                                height: 6
                                radius: 3
                                color: nickRow.away ? Theme.textDisabled : Theme.success
                            }
                        }

                        Text {
                            Layout.fillWidth: true
                            text: nickRow.nick
                            elide: Text.ElideRight
                            color: nickRow.away ? Theme.textDisabled : IrcPalette.nickColor(nickRow.nick)
                            font {
                                family: Theme.fontFamilyMono
                                pixelSize: Theme.textSm
                                weight: nickRow.isSelf ? Font.DemiBold : Font.Normal
                            }
                        }

                        Text {
                            visible: nickRow.away || nickRow.isSelf
                            text: nickRow.away ? qsTr("away") : qsTr("you")
                            color: Theme.textDisabled
                            font { family: Theme.fontFamily; pixelSize: 10; weight: nickRow.isSelf ? Font.Medium : Font.Normal }
                        }
                    }
                }
            }
        }
    }
}
