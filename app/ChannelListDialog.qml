import QtQuick
import QtQuick.Layouts
import Mahina

// /list results: filterable channel directory with click-to-join.
Dialog {
    id: root
    title: qsTr("Channel list")
    preferredWidth: 640

    required property var controller

    property var allRows: []
    property var rows: []
    property bool loading: false
    property int loadedCount: 0
    property string statusMessage: ""
    property bool statusError: false

    function openAndLoad() {
        open()
        const net = controller.currentNetwork
        if (!net) {
            loading = false
            statusError = true
            statusMessage = qsTr("No active network selected.")
            return
        }
        const cached = net.channelList()
        if (cached && cached.length > 0 && !loading) {
            statusError = false
            statusMessage = ""
            allRows = cached
            applyFilter()
            return
        }
        if (!loading)
            refresh()
    }

    function openPending() {
        loading = true
        loadedCount = 0
        statusError = false
        statusMessage = ""
        allRows = []
        rows = []
        open()
    }

    function refresh() {
        const net = controller.currentNetwork
        if (!net) {
            loading = false
            statusError = true
            statusMessage = qsTr("No active network selected.")
            return
        }
        loading = true
        loadedCount = 0
        statusError = false
        statusMessage = ""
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
        function onChannelListProgress(received) {
            root.loadedCount = received
        }
        function onChannelListReady(count) {
            root.loading = false
            root.loadedCount = count
            root.statusError = false
            root.statusMessage = ""
            root.allRows = root.controller.currentNetwork.channelList()
            root.applyFilter()
        }
        function onChannelListFailed(reason) {
            root.loading = false
            root.statusError = true
            root.statusMessage = reason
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
                placeholder: qsTr("Filter channels…")
                onTextChanged: root.applyFilter()
            }
            Button {
                text: root.loading ? qsTr("Loading…") : qsTr("Refresh")
                loading: root.loading
                onClicked: root.refresh()
            }
        }

        Text {
            visible: root.loading || root.statusMessage !== "" || root.rows.length > 0
            text: root.statusMessage !== ""
                  ? root.statusMessage
                  : root.loading
                    ? (root.loadedCount > 0
                       ? qsTr("Loading channels… %1 received").arg(root.loadedCount)
                       : qsTr("Requesting channel list from server…"))
                    : (root.rows.length < root.allRows.length
                       ? qsTr("%1 channels (of %2)").arg(root.rows.length).arg(root.allRows.length)
                       : qsTr("%1 channels").arg(root.rows.length))
            color: root.statusError ? Theme.error : Theme.textSecondary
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
                color: chanHover.hovered ? Theme.hover : "transparent"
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
                        text: qsTr("Join")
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
        Button { text: qsTr("Close"); variant: Button.Variant.Outlined; onClicked: root.close() }
    }
}
