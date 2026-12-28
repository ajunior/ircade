import QtQuick
import QtQuick.Layouts
import Mahina
import Ircade

// Main window: treebar (buffer list) | messages + input | nick list.
Window {
    id: root
    width: 1200
    height: 760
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

    function reloadView() {
        view.lines = buf ? buf.lineArray() : []
        view.selfNick = net ? net.nick : ""
        view.scrollToBottom()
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

        // ── Treebar ──────────────────────────────────────────────────────────
        Rectangle {
            Layout.preferredWidth: 230
            Layout.fillHeight: true
            color: Theme.panel

            ColumnLayout {
                anchors.fill: parent
                spacing: 0

                Item {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 46
                    Text {
                        anchors { left: parent.left; leftMargin: Theme.sp4; verticalCenter: parent.verticalCenter }
                        text: "ircade"
                        color: Theme.textPrimary
                        font { family: Theme.fontFamily; pixelSize: Theme.textLg; weight: Font.DemiBold }
                    }
                    Button {
                        anchors { right: parent.right; rightMargin: Theme.sp2; verticalCenter: parent.verticalCenter }
                        variant: Button.Variant.Ghost
                        size: Button.Size.Sm
                        iconName: Icons.plus
                        iconOnly: true
                        onClicked: connectDialog.open()
                    }
                }
                Divider { Layout.fillWidth: true }

                ListView {
                    id: bufferList
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    model: app.buffers
                    currentIndex: app.currentIndex

                    section.property: "networkName"
                    section.delegate: Item {
                        required property string section
                        width: bufferList.width
                        height: 30
                        Text {
                            anchors { left: parent.left; leftMargin: Theme.sp4; bottom: parent.bottom; bottomMargin: 4 }
                            text: section
                            color: Theme.textSecondary
                            font { family: Theme.fontFamily; pixelSize: Theme.textXs; weight: Font.DemiBold; capitalization: Font.AllUppercase }
                        }
                    }

                    delegate: Rectangle {
                        required property int index
                        required property string name
                        required property int type
                        required property int unread
                        required property bool highlight

                        width: bufferList.width
                        height: 32
                        radius: Theme.radiusSm
                        color: index === app.currentIndex ? Theme.surfaceVariant
                             : rowHover.hovered ? Theme.surface
                             : "transparent"

                        HoverHandler { id: rowHover }
                        TapHandler { onTapped: app.selectBuffer(index) }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: Theme.sp4
                            anchors.rightMargin: Theme.sp2
                            spacing: Theme.sp2

                            Icon {
                                name: type === 0 ? Icons.hardDrives : type === 1 ? Icons.hash : Icons.at
                                size: 14
                                color: index === app.currentIndex ? Theme.textPrimary : Theme.textSecondary
                            }
                            Text {
                                Layout.fillWidth: true
                                text: name
                                elide: Text.ElideRight
                                color: highlight ? Theme.warning
                                     : unread > 0 ? Theme.textPrimary
                                     : index === app.currentIndex ? Theme.textPrimary : Theme.textSecondary
                                font { family: Theme.fontFamily; pixelSize: Theme.textSm; weight: unread > 0 ? Font.DemiBold : Font.Normal }
                            }
                            Badge {
                                visible: unread > 0
                                text: unread > 99 ? "99+" : String(unread)
                                pill: true
                                colorScheme: highlight ? Badge.Color.Warning : Badge.Color.Default
                            }
                        }
                    }
                }
            }
        }

        Divider { Layout.fillHeight: true; vertical: true }

        // ── Center column ────────────────────────────────────────────────────
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 38
                color: Theme.panel
                visible: root.buf !== null

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: Theme.sp4
                    anchors.rightMargin: Theme.sp4
                    spacing: Theme.sp3

                    Text {
                        text: root.buf ? root.buf.name : ""
                        color: Theme.textPrimary
                        font { family: Theme.fontFamily; pixelSize: Theme.textBase; weight: Font.DemiBold }
                    }
                    Item {
                        Layout.fillWidth: true
                        Layout.fillHeight: true

                        property bool editing: false

                        Text {
                            id: topicText
                            anchors.verticalCenter: parent.verticalCenter
                            width: parent.width
                            visible: !parent.editing
                            text: root.isChannel ? (root.buf.topic || "Double-click to set a topic") : ""
                            elide: Text.ElideRight
                            color: Theme.textSecondary
                            font { family: Theme.fontFamily; pixelSize: Theme.textSm }

                            TapHandler {
                                enabled: root.isChannel
                                onDoubleTapped: {
                                    topicEdit.text = root.buf.topic || ""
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
                            font { family: Theme.fontFamily; pixelSize: Theme.textSm }
                            onAccepted: {
                                app.submitInput("/topic " + text)
                                parent.editing = false
                            }
                            Keys.onEscapePressed: parent.editing = false
                            onActiveFocusChanged: if (!activeFocus) parent.editing = false
                        }
                    }
                }
            }
            Divider { Layout.fillWidth: true }

            IrcTextView {
                id: view
                Layout.fillWidth: true
                Layout.fillHeight: true
                backgroundColor: Theme.background
                highlightWords: app.settings.highlightWords || []
                copyOnSelect: app.settings.copyOnSelect !== false // default on
                onLinkClicked: (url) => {
                    // Scheme allowlist (security.md §7)
                    if (url.startsWith("http://") || url.startsWith("https://"))
                        Qt.openUrlExternally(url)
                }
                onNickClicked: (nick) => input.insertNick(nick)
                onTextCopied: (text) => copyToast.flash(text.length)
            }

            Divider { Layout.fillWidth: true }

            // ── Input line ───────────────────────────────────────────────────
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 44
                color: Theme.panel

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: Theme.sp3
                    anchors.rightMargin: Theme.sp3
                    spacing: Theme.sp2

                    Text {
                        text: root.net ? root.net.nick : ""
                        color: Theme.primary
                        font { family: Theme.fontFamilyMono; pixelSize: Theme.textSm }
                        visible: text !== ""
                    }

                    TextInput {
                        id: input
                        Layout.fillWidth: true
                        color: Theme.textPrimary
                        font { family: Theme.fontFamilyMono; pixelSize: Theme.textSm }
                        clip: true
                        focus: true

                        property var history: []
                        property int historyPos: -1
                        property var candidates: []
                        property int candidatePos: -1
                        property int wordStart: 0
                        property bool completing: false

                        function insertNick(nick) {
                            const t = text
                            insert(cursorPosition, (t === "" ? nick + ": " : nick + " "))
                        }

                        function insertCode(code) {
                            insert(cursorPosition, String.fromCharCode(code))
                        }

                        function resetCompletion() {
                            if (!completing) { candidates = []; candidatePos = -1 }
                        }
                        onTextChanged: resetCompletion()

                        function cycleCompletion() {
                            if (candidates.length === 0) {
                                wordStart = text.lastIndexOf(" ", cursorPosition - 1) + 1
                                const word = text.substring(wordStart, cursorPosition)
                                if (word === "") return
                                candidates = app.completionsFor(word)
                                candidatePos = -1
                                if (candidates.length === 0) return
                            }
                            candidatePos = (candidatePos + 1) % candidates.length
                            let repl = candidates[candidatePos]
                            if (wordStart === 0 && !repl.startsWith("/"))
                                repl += ": "
                            completing = true
                            text = text.substring(0, wordStart) + repl
                            cursorPosition = text.length
                            completing = false
                        }

                        Keys.onPressed: (event) => {
                            if (event.key === Qt.Key_Tab) {
                                cycleCompletion()
                                event.accepted = true
                            } else if (event.key === Qt.Key_Up) {
                                if (history.length > 0) {
                                    if (historyPos === -1) historyPos = history.length
                                    if (historyPos > 0) { historyPos--; text = history[historyPos] }
                                }
                                event.accepted = true
                            } else if (event.key === Qt.Key_Down) {
                                if (historyPos !== -1 && historyPos < history.length - 1) {
                                    historyPos++
                                    text = history[historyPos]
                                } else { historyPos = -1; text = "" }
                                event.accepted = true
                            } else if (event.modifiers & Qt.ControlModifier) {
                                // mIRC formatting codes: bold, color, underline, italic, reset
                                if (event.key === Qt.Key_B) { insertCode(0x02); event.accepted = true }
                                else if (event.key === Qt.Key_K) { insertCode(0x03); event.accepted = true }
                                else if (event.key === Qt.Key_U) { insertCode(0x1F); event.accepted = true }
                                else if (event.key === Qt.Key_I) { insertCode(0x1D); event.accepted = true }
                                else if (event.key === Qt.Key_O) { insertCode(0x0F); event.accepted = true }
                            }
                        }

                        onAccepted: {
                            if (text === "") return
                            const h = history
                            h.push(text)
                            if (h.length > 100) h.shift()
                            history = h
                            historyPos = -1
                            app.submitInput(text)
                            text = ""
                        }
                    }
                }
            }
        }

        Divider { Layout.fillHeight: true; vertical: true; visible: root.isChannel }

        // ── Nick list ────────────────────────────────────────────────────────
        Rectangle {
            Layout.preferredWidth: 180
            Layout.fillHeight: true
            color: Theme.panel
            visible: root.isChannel && root.buf.userModel !== null

            ColumnLayout {
                anchors.fill: parent
                spacing: 0

                Item {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 34
                    Text {
                        anchors { left: parent.left; leftMargin: Theme.sp4; verticalCenter: parent.verticalCenter }
                        text: nickList.count + " users"
                        color: Theme.textSecondary
                        font { family: Theme.fontFamily; pixelSize: Theme.textXs; weight: Font.DemiBold; capitalization: Font.AllUppercase }
                    }
                }
                Divider { Layout.fillWidth: true }

                ListView {
                    id: nickList
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    model: root.isChannel ? root.buf.userModel : null

                    delegate: Rectangle {
                        id: nickRow
                        required property string nick
                        required property string prefix
                        required property bool away

                        width: nickList.width
                        height: 26
                        color: nickHover.hovered ? Theme.surface : "transparent"
                        HoverHandler { id: nickHover }
                        TapHandler {
                            acceptedButtons: Qt.LeftButton
                            onTapped: input.insertNick(nickRow.nick)
                        }

                        ContextMenu {
                            id: nickMenu
                            anchor: nickRow

                            // Built-in actions, plus any script-defined nicklist
                            // popup items appended below a divider.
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
                                scriptItems = app.scriptMenu("nicklist", nickRow.nick)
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
                                const c = root.buf.name
                                if (item.command !== undefined) {
                                    app.runScriptMenuCommand(item.command, n)
                                    return
                                }
                                switch (item.label) {
                                case "Query":   app.submitInput("/query " + n); break
                                case "Whois":   app.submitInput("/whois " + n); break
                                case "Op":      app.submitInput("/mode " + c + " +o " + n); break
                                case "Deop":    app.submitInput("/mode " + c + " -o " + n); break
                                case "Voice":   app.submitInput("/mode " + c + " +v " + n); break
                                case "Devoice": app.submitInput("/mode " + c + " -v " + n); break
                                case "Kick":    app.submitInput("/kick " + n); break
                                case "Ignore":  app.submitInput("/ignore " + n); break
                                }
                            }
                        }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: Theme.sp4
                            spacing: 2

                            Text {
                                text: prefix
                                color: Theme.primary
                                font { family: Theme.fontFamilyMono; pixelSize: Theme.textSm }
                                visible: prefix !== ""
                            }
                            Text {
                                Layout.fillWidth: true
                                text: nick
                                elide: Text.ElideRight
                                color: away ? Theme.textDisabled : Theme.textPrimary
                                font { family: Theme.fontFamilyMono; pixelSize: Theme.textSm }
                            }
                        }
                    }
                }
            }
        }
    }

    // Brief confirmation when copy-on-select copies a selection to the clipboard.
    Rectangle {
        id: copyToast
        property int chars: 0
        function flash(n) { chars = n; opacity = 1; copyToastHide.restart() }

        anchors { bottom: parent.bottom; horizontalCenter: parent.horizontalCenter; bottomMargin: 64 }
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
    }
    Component {
        id: dccChatComponent
        DccChatWindow {}
    }
}
