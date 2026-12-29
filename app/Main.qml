import QtQuick
import QtQuick.Layouts
import Mahina
import Ircade

// Main window: activity rail | buffer treebar | header + messages + composer | nick list.
Window {
    id: root
    width: 1280
    height: 760
    minimumWidth: 820
    minimumHeight: 520
    visible: true
    title: {
        const b = app.currentBuffer
        return b ? (b.name + " — ircade") : "ircade"
    }
    color: Theme.background

    AppController { id: app }

    readonly property var buf: app.currentBuffer
    readonly property var net: app.currentNetwork
    readonly property bool isChannel: buf !== null && buf.bufferType === 1

    property bool sidebarVisible: true
    property bool nickListVisible: true
    property bool hasScripts: false
    property var lastSeenCount: ({})
    property string lastBufferKey: ""

    function bufferKey(b, n) {
        return (n ? n.name : "") + "/" + (b ? b.name : "")
    }

    function refreshScriptIndicator() {
        hasScripts = app.scriptSource().trim().length > 0
    }

    function reloadView() {
        // Remember where we stopped reading in the buffer we are leaving.
        if (lastBufferKey !== "") {
            let map = Object.assign({}, lastSeenCount)
            map[lastBufferKey] = view.lines.length
            lastSeenCount = map
        }

        const nextLines = buf ? buf.lineArray() : []
        const key = bufferKey(buf, net)
        const prevCount = lastSeenCount[key]
        view.markerIndex = (prevCount !== undefined && prevCount > 0 && prevCount < nextLines.length)
            ? prevCount
            : -1
        lastBufferKey = key

        view.lines = nextLines
        view.selfNick = net ? net.nick : ""
        view.scrollToBottom()
    }

    function toggleTheme() {
        const nextDark = !Theme.dark
        Theme.dark = nextDark
        app.setSetting("darkTheme", nextDark)
    }

    Connections {
        target: app
        function onCurrentChanged() { root.reloadView() }
    }
    Connections {
        target: root.buf
        function onLineAdded(line) { view.appendLine(line) }
    }
    Component.onCompleted: {
        Theme.dark = app.settings.darkTheme !== false
        refreshScriptIndicator()
        app.connectStartupNetworks()
        if (app.savedNetworks.length === 0)
            connectDialog.open()
    }

    // ── Shortcuts ────────────────────────────────────────────────────────────
    Shortcut { sequence: "Ctrl+T"; onActivated: { palette.model = app.paletteItems(); palette.open() } }
    Shortcut { sequence: "Alt+Down";  onActivated: app.selectBuffer(app.currentIndex + 1) }
    Shortcut { sequence: "Alt+Up";    onActivated: app.selectBuffer(app.currentIndex - 1) }
    Shortcut { sequence: "Ctrl+W";    onActivated: app.closeBuffer(app.currentIndex) }
    Shortcut { sequence: "Ctrl+E";    onActivated: connectDialog.open() }
    Shortcut { sequence: "Ctrl+L";    onActivated: { channelListDialog.open(); channelListDialog.refresh() } }
    Shortcut { sequence: "Ctrl+U";    onActivated: urlDialog.open() }
    Shortcut { sequence: "Ctrl+,";    onActivated: settingsDialog.open() }
    Shortcut { sequence: "Ctrl+D";    onActivated: transfersDialog.open() }
    Shortcut { sequence: "Ctrl+R";    onActivated: scriptDialog.open() }

    Connections {
        target: app
        function onChannelListRequested() { channelListDialog.open() }
        function onDccOfferReceived(id, peerNick, type, fileName, fileSize, proposedPath) {
            dccOfferDialog.enqueue({ id: id, nick: peerNick, type: type,
                                     fileName: fileName, fileSize: fileSize,
                                     proposedPath: proposedPath })
        }
        function onDccChatOpened(chat) {
            const win = dccChatComponent.createObject(root, { chat: chat })
            if (win)
                win.show()
        }
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        // ── 1. Left flat activity/tool rail ──────────────────────────────────
        ActivityRail {
            Layout.preferredWidth: 54
            Layout.fillHeight: true
            sidebarVisible: root.sidebarVisible
            urlCount: app.urls.length
            transferCount: app.dcc.count
            hasScripts: root.hasScripts

            onToggleSidebar: root.sidebarVisible = !root.sidebarVisible
            onOpenNetworks: connectDialog.open()
            onOpenChannelList: { channelListDialog.open(); channelListDialog.refresh() }
            onOpenUrls: urlDialog.open()
            onOpenTransfers: transfersDialog.open()
            onOpenScripts: scriptDialog.open()
            onToggleTheme: root.toggleTheme()
            onOpenSettings: settingsDialog.open()
        }

        Divider { Layout.fillHeight: true; vertical: true }

        // ── 2. Network & buffer treebar ──────────────────────────────────────
        BufferSidebar {
            visible: root.sidebarVisible
            Layout.preferredWidth: 240
            Layout.fillHeight: true
            model: app.buffers
            currentIndex: app.currentIndex
            currentNetwork: root.net

            onBufferSelected: (idx) => app.selectBuffer(idx)
            onBufferClosed: (idx) => app.closeBuffer(idx)
            onOpenQuickSwitcher: { palette.model = app.paletteItems(); palette.open() }
            onAddNetworkRequested: connectDialog.open()
        }

        Divider { Layout.fillHeight: true; vertical: true; visible: root.sidebarVisible }

        // ── 3. Center conversation column ────────────────────────────────────
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            ChannelHeader {
                Layout.fillWidth: true
                Layout.preferredHeight: 54
                buffer: root.buf
                network: root.net
                isChannel: root.isChannel
                urlCount: app.urls.length
                nickListVisible: root.nickListVisible

                onTopicSubmitted: (topic) => app.submitInput("/topic " + topic)
                onOpenUrls: urlDialog.open()
                onToggleNickList: root.nickListVisible = !root.nickListVisible
            }

            Divider { Layout.fillWidth: true }

            IrcTextView {
                id: view
                Layout.fillWidth: true
                Layout.fillHeight: true
                readonly property bool isServerBuffer: root.buf !== null && root.buf.bufferType === 0
                readonly property string tsMode: app.settings.timestampMode || "iso"
                showBorder: false
                timestampFormat: tsMode === "day_dividers" ? "time" : tsMode
                showDateDividers: tsMode === "day_dividers"
                alignedColumns: !isServerBuffer && app.settings.alignedColumns === true
                showColumnDivider: !isServerBuffer && app.settings.alignedColumns === true
                proportionalBody: !isServerBuffer && app.settings.proportionalBody === true
                clickableNicks: true
                styledSystemLines: true
                highlightAccentBar: true
                backgroundColor: Theme.dark ? "#191F2B" : Theme.surface
                highlightWords: app.settings.highlightWords || []
                copyOnSelect: app.settings.copyOnSelect !== false // default on
                onLinkClicked: (url) => {
                    // Scheme allowlist (security.md §7)
                    if (url.startsWith("http://") || url.startsWith("https://"))
                        Qt.openUrlExternally(url)
                }
                onNickClicked: (nick) => composer.insertNick(nick)
                onTextCopied: (text) => copyToast.flash(text.length)
            }

            Divider { Layout.fillWidth: true }

            ComposerBar {
                id: composer
                Layout.fillWidth: true
                Layout.preferredHeight: 66
                controller: app
                nick: root.net ? root.net.nick : ""
                targetName: root.buf ? root.buf.name : ""

                onSubmitted: (line) => app.submitInput(line)
            }
        }

        Divider {
            Layout.fillHeight: true
            vertical: true
            visible: root.isChannel && root.nickListVisible && root.buf.userModel !== null
        }

        // ── 4. Collapsible nick list ─────────────────────────────────────────
        NickSidebar {
            visible: root.isChannel && root.nickListVisible && root.buf.userModel !== null
            Layout.preferredWidth: 208
            Layout.fillHeight: true
            controller: app
            model: root.isChannel ? root.buf.userModel : null
            channelName: root.buf ? root.buf.name : ""
            selfNick: root.net ? root.net.nick : ""

            onNickClicked: (nick) => composer.insertNick(nick)
            onCommandRequested: (cmd) => app.submitInput(cmd)
        }
    }

    // Brief confirmation when copy-on-select copies a selection to the clipboard.
    Rectangle {
        id: copyToast
        property int chars: 0
        function flash(n) { chars = n; opacity = 1; copyToastHide.restart() }

        anchors { bottom: parent.bottom; horizontalCenter: parent.horizontalCenter; bottomMargin: 76 }
        width: copyToastText.implicitWidth + Theme.sp5
        height: 30
        radius: Theme.radiusFull
        color: Theme.panel
        border.color: Theme.border
        opacity: 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: 150 } }

        Text {
            id: copyToastText
            anchors.centerIn: parent
            text: "Copied " + copyToast.chars + " character" + (copyToast.chars === 1 ? "" : "s")
            color: Theme.textSecondary
            font { family: Theme.fontFamily; pixelSize: Theme.textXs }
        }
        Timer { id: copyToastHide; interval: 1200; onTriggered: copyToast.opacity = 0 }
    }

    CommandPalette {
        id: palette
        anchors.fill: parent
        placeholder: "Switch buffer…"
        onTriggered: (item) => app.selectBuffer(item.idx)
    }

    ConnectDialog {
        id: connectDialog
        controller: app
    }
    SettingsDialog {
        id: settingsDialog
        controller: app
    }
    ChannelListDialog {
        id: channelListDialog
        controller: app
    }
    UrlGrabberDialog {
        id: urlDialog
        controller: app
    }
    DccOfferDialog {
        id: dccOfferDialog
        controller: app
    }
    DccTransfersDialog {
        id: transfersDialog
        controller: app
    }
    ScriptManagerDialog {
        id: scriptDialog
        controller: app
        onVisibleChanged: if (!visible) root.refreshScriptIndicator()
    }
    Component {
        id: dccChatComponent
        DccChatWindow {}
    }
}
