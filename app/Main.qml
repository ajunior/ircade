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

    function openQuickSwitcher() {
        let items = []
        const rawBuffers = app.paletteItems()
        for (const b of rawBuffers) {
            const icon = b.type === 0 ? Icons.hardDrives
                       : b.type === 1 ? Icons.hash : Icons.at
            let label = b.name
            if (b.unread > 0)
                label += "  (" + b.unread + (b.highlight ? (" " + qsTr("mention")) : (" " + qsTr("unread"))) + ")"
            items.push({
                label: label,
                icon: icon,
                group: b.network,
                idx: b.idx,
            })
        }
        items.push(
            { label: qsTr("Networks"), icon: Icons.hardDrives, shortcut: "Ctrl+E", group: qsTr("Actions"), action: "networks" },
            { label: qsTr("Channel list (/list)"), icon: Icons.listBullets, shortcut: "Ctrl+L", group: qsTr("Actions"), action: "list" },
            { label: qsTr("URL grabber (%1)").arg(app.urls.length), icon: Icons.linkSimple, shortcut: "Ctrl+U", group: qsTr("Actions"), action: "urls" },
            { label: qsTr("File transfers (DCC)"), icon: Icons.downloadSimple, shortcut: "Ctrl+D", group: qsTr("Actions"), action: "transfers" },
            { label: qsTr("mSL Scripts"), icon: Icons.terminal, shortcut: "Ctrl+R", group: qsTr("Actions"), action: "scripts" },
            { label: qsTr("Settings"), icon: Icons.gear, shortcut: "Ctrl+,", group: qsTr("Actions"), action: "settings" },
            { label: qsTr("Help"), icon: Icons.bookOpen, shortcut: "F1", group: qsTr("Actions"), action: "help" },
            { label: Theme.dark ? qsTr("Switch to light theme") : qsTr("Switch to dark theme"),
              icon: Theme.dark ? Icons.sun : Icons.moon, group: qsTr("View"), action: "theme" },
            { label: root.sidebarVisible ? qsTr("Hide sidebar") : qsTr("Show sidebar"),
              icon: Icons.sidebarSimple, group: qsTr("View"), action: "sidebar" },
            { label: root.nickListVisible ? qsTr("Hide member list") : qsTr("Show member list"),
              icon: Icons.users, group: qsTr("View"), action: "nicklist" }
        )
        palette.model = items
        palette.open()
    }

    function runPaletteItem(item) {
        if (item.idx !== undefined) {
            app.selectBuffer(item.idx)
            return
        }
        switch (item.action) {
        case "networks":  connectDialog.open(); break
        case "list":      channelListDialog.openAndLoad(); break
        case "urls":      urlDialog.open(); break
        case "transfers": transfersDialog.open(); break
        case "scripts":   scriptDialog.open(); break
        case "settings":  settingsDialog.open(); break
        case "help":      app.openHelp(); break
        case "theme":     root.toggleTheme(); break
        case "sidebar":   root.sidebarVisible = !root.sidebarVisible; break
        case "nicklist":  root.nickListVisible = !root.nickListVisible; break
        }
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
    Shortcut { sequence: "Ctrl+T"; onActivated: root.openQuickSwitcher() }
    Shortcut { sequence: "Alt+Down";  onActivated: app.selectBuffer(app.currentIndex + 1) }
    Shortcut { sequence: "Alt+Up";    onActivated: app.selectBuffer(app.currentIndex - 1) }
    Shortcut { sequence: "Ctrl+W";    onActivated: app.closeBuffer(app.currentIndex) }
    Shortcut { sequence: "Ctrl+E";    onActivated: connectDialog.open() }
    Shortcut { sequence: "Ctrl+L";    onActivated: channelListDialog.openAndLoad() }
    Shortcut { sequence: "Ctrl+U";    onActivated: urlDialog.open() }
    Shortcut { sequence: "Ctrl+,";    onActivated: settingsDialog.open() }
    Shortcut { sequence: "Ctrl+D";    onActivated: transfersDialog.open() }
    Shortcut { sequence: "Ctrl+R";    onActivated: scriptDialog.open() }
    Shortcut { sequence: "F1";        onActivated: app.openHelp() }

    Connections {
        target: app
        function onChannelListRequested() { channelListDialog.openPending() }
        function onDccOfferReceived(id, peerNick, type, fileName, fileSize, proposedPath) {
            dccOfferBanner.enqueue({ id: id, nick: peerNick, type: type,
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
            transferCount: app.dcc.count + dccOfferBanner.pendingCount
            hasScripts: root.hasScripts

            onToggleSidebar: root.sidebarVisible = !root.sidebarVisible
            onOpenNetworks: connectDialog.open()
            onOpenChannelList: channelListDialog.openAndLoad()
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
            onOpenQuickSwitcher: root.openQuickSwitcher()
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

            // Inline flat DCC security offer bar (security.md §3)
            DccOfferBanner {
                id: dccOfferBanner
                Layout.fillWidth: true
                controller: app
            }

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
            text: copyToast.chars === 1
                ? qsTr("Copied 1 character")
                : qsTr("Copied %1 characters").arg(copyToast.chars)
            color: Theme.textSecondary
            font { family: Theme.fontFamily; pixelSize: Theme.textXs }
        }
        Timer { id: copyToastHide; interval: 1200; onTriggered: copyToast.opacity = 0 }
    }

    CommandPalette {
        id: palette
        anchors.fill: parent
        placeholder: qsTr("Jump to channel, DM, or command…")
        maxResults: 10
        onTriggered: (item) => root.runPaletteItem(item)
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
