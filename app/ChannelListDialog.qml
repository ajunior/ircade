import QtQuick
import QtQuick.Layouts
import Mahina

// /list results: filterable channel directory with click-to-join.
Dialog {
    id: root
    title: "Channel list"
    preferredWidth: 640

    required property var controller

    property var allRows: []
    property var rows: []
    property bool loading: false

    function refresh() {
        const net = controller.currentNetwork
        if (!net) return
        loading = true
        allRows = []
        rows = []
        net.requestChannelList()
    }

    function applyFilter() {
        const q = filterField.text.toLowerCase()
        let r = q === "" ? allRows.slice()
                         : allRows.filter(c => c.name.toLowerCase().includes(q)
                                            || c.topic.toLowerCase().includes(q))
        r.sort((a, b) => b.users - a.users)
        rows = r.slice(0, 2000) // keep the delegate count sane
    }

    Connections {
        target: root.controller.currentNetwork
        function onChannelListReady(count) {
            root.loading = false
            root.allRows = root.controller.currentNetwork.channelList()
            root.applyFilter()
        }
    }

    ColumnLayout {
        width: parent.width
        spacing: Theme.sp3

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.sp2

            SearchInput {
                id: filterField
                Layout.fillWidth: true
                placeholder: "Filter channels…"
                onTextChanged: root.applyFilter()
            }
            Button {
                text: root.loading ? "Loading…" : "Refresh"
                loading: root.loading
                onClicked: root.refresh()
            }
        }

        Text {
            visible: root.rows.length > 0
            text: root.rows.length + " channels"
                  + (root.rows.length < root.allRows.length
                     ? " (of " + root.allRows.length + ")" : "")
            color: Theme.textSecondary
            font { family: Theme.fontFamily; pixelSize: Theme.textXs }
        }

        ListView {
            Layout.fillWidth: true
            Layout.preferredHeight: 360
            clip: true
            model: root.rows

            delegate: Rectangle {
                required property var modelData
                width: ListView.view.width
                height: 44
                radius: Theme.radiusSm
                color: chanHover.hovered ? Theme.surface : "transparent"
                HoverHandler { id: chanHover }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: Theme.sp2
                    anchors.rightMargin: Theme.sp2
                    spacing: Theme.sp3

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        RowLayout {
                            spacing: Theme.sp2
                            Text {
                                text: modelData.name
                                color: Theme.textPrimary
                                font { family: Theme.fontFamilyMono; pixelSize: Theme.textSm; weight: Font.DemiBold }
                            }
                            Badge { text: modelData.users + ""; pill: true }
                        }
                        Text {
                            Layout.fillWidth: true
                            text: modelData.topic
                            elide: Text.ElideRight
                            color: Theme.textSecondary
                            font { family: Theme.fontFamily; pixelSize: Theme.textXs }
                        }
                    }
                    Button {
                        text: "Join"
                        size: Button.Size.Sm
                        onClicked: {
                            root.controller.submitInput("/join " + modelData.name)
                            root.close()
                        }
                    }
                }
            }
        }
    }

    footer: RowLayout {
        Item { Layout.fillWidth: true }
        Button { text: "Close"; variant: Button.Variant.Outlined; onClicked: root.close() }
    }
}
