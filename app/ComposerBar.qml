import QtQuick
import QtQuick.Layouts
import Mahina

// Flat bottom message composer:
//   - Nick pill on the left
//   - Tab/Shift+Tab completion, Up/Down history (preserving live draft)
//   - Quick mIRC formatting buttons (B / I / U / K) + Ctrl+B/I/U/K/O shortcuts
//   - Live UTF-8 byte counter (450B single-message budget)
//   - Crisp flat Send button
Rectangle {
    id: root

    property string nick: ""
    property string targetName: ""
    property int byteLimit: 450
    required property var controller

    signal submitted(string line)

    function insertNick(targetNick) {
        input.insertNick(targetNick)
        input.forceActiveFocus()
    }

    function focusInput() {
        input.forceActiveFocus()
    }

    // Accurate UTF-8 byte count (IRC's 512-byte line budget is in bytes).
    function utf8ByteLength(str) {
        let bytes = 0
        for (let i = 0; i < str.length; i++) {
            const c = str.charCodeAt(i)
            if (c < 0x80) bytes += 1
            else if (c < 0x800) bytes += 2
            else if (c >= 0xD800 && c <= 0xDBFF) { bytes += 4; i++ }
            else bytes += 3
        }
        return bytes
    }

    readonly property int currentBytes: utf8ByteLength(input.text)
    readonly property bool hasText: input.text.length > 0

    implicitHeight: 66
    color: Theme.panel

    component FormatButton: Item {
        id: fbtn
        property string glyph: ""
        property string tip: ""
        property bool bold: false
        property bool italic: false
        property bool underline: false
        property bool mono: false
        signal triggered()

        implicitWidth: 24
        implicitHeight: 24

        Rectangle {
            id: fhit
            anchors.fill: parent
            radius: 4
            color: fhover.hovered ? Theme.hover : "transparent"

            Text {
                anchors.centerIn: parent
                text: fbtn.glyph
                color: fhover.hovered ? Theme.textPrimary : Theme.textDisabled
                font {
                    family: fbtn.mono ? Theme.fontFamilyMono : Theme.fontFamily
                    pixelSize: 12
                    bold: fbtn.bold
                    italic: fbtn.italic
                    underline: fbtn.underline
                    weight: fbtn.bold ? Font.Bold : Font.Medium
                }
            }

            HoverHandler { id: fhover; cursorShape: Qt.PointingHandCursor }
            TapHandler { onTapped: fbtn.triggered() }
        }

        Tooltip {
            target: fhit
            text: fbtn.tip
            delay: 350
        }
    }

    Rectangle {
        anchors {
            fill: parent
            leftMargin: Theme.sp3
            rightMargin: Theme.sp3
            topMargin: 11
            bottomMargin: 11
        }
        radius: Theme.radiusMd
        color: Theme.surface
        border.color: input.activeFocus ? Theme.primary : Theme.border
        border.width: 1

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 8
            anchors.rightMargin: 7
            spacing: 8

            // Flat nick pill
            Rectangle {
                visible: root.nick !== ""
                implicitWidth: nickLbl.implicitWidth + 16
                implicitHeight: 26
                radius: 5
                color: Theme.dark ? "#1E2A42" : "#E7EFFD"

                Text {
                    id: nickLbl
                    anchors.centerIn: parent
                    text: root.nick
                    color: Theme.primary
                    font { family: Theme.fontFamilyMono; pixelSize: Theme.textXs; weight: Font.DemiBold }
                }
            }

            // Text input field
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                Text {
                    anchors { left: parent.left; verticalCenter: parent.verticalCenter }
                    visible: input.text === ""
                    text: root.targetName !== ""
                        ? qsTr("Message %1 or type /command…").arg(root.targetName)
                        : qsTr("Type a message or /command…")
                    color: Theme.textDisabled
                    font { family: Theme.fontFamily; pixelSize: Theme.textSm }
                }

                TextInput {
                    id: input
                    anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter }
                    color: Theme.textPrimary
                    selectionColor: Theme.primary
                    font { family: Theme.fontFamilyMono; pixelSize: Theme.textSm }
                    clip: true
                    focus: true

                    property var history: []
                    property int historyPos: -1
                    property string draft: ""
                    property var candidates: []
                    property int candidatePos: -1
                    property int wordStart: 0
                    property bool completing: false

                    function insertNick(n) {
                        const t = text
                        insert(cursorPosition, (t === "" ? n + ": " : n + " "))
                    }

                    function insertCode(code) {
                        insert(cursorPosition, String.fromCharCode(code))
                        forceActiveFocus()
                    }

                    function submitCurrent() {
                        if (text === "") return
                        const h = history
                        if (h.length === 0 || h[h.length - 1] !== text) {
                            h.push(text)
                            if (h.length > 100) h.shift()
                            history = h
                        }
                        historyPos = -1
                        draft = ""
                        const line = text
                        text = ""
                        root.submitted(line)
                    }

                    function resetCompletion() {
                        if (!completing) { candidates = []; candidatePos = -1 }
                    }
                    onTextChanged: resetCompletion()

                    function cycleCompletion(backwards) {
                        if (candidates.length === 0) {
                            wordStart = text.lastIndexOf(" ", cursorPosition - 1) + 1
                            const word = text.substring(wordStart, cursorPosition)
                            if (word === "") return
                            candidates = root.controller.completionsFor(word)
                            candidatePos = -1
                            if (candidates.length === 0) return
                        }
                        if (backwards) {
                            candidatePos = candidatePos <= 0
                                ? (candidates.length - 1)
                                : (candidatePos - 1)
                        } else {
                            candidatePos = (candidatePos + 1) % candidates.length
                        }
                        let repl = candidates[candidatePos]
                        if (wordStart === 0 && !repl.startsWith("/"))
                            repl += ": "
                        completing = true
                        text = text.substring(0, wordStart) + repl
                        cursorPosition = text.length
                        completing = false
                    }

                    Keys.onPressed: (event) => {
                        if (event.key === Qt.Key_Tab || event.key === Qt.Key_Backtab) {
                            cycleCompletion(event.key === Qt.Key_Backtab
                                            || (event.modifiers & Qt.ShiftModifier))
                            event.accepted = true
                        } else if (event.key === Qt.Key_Up) {
                            if (history.length > 0) {
                                if (historyPos === -1) {
                                    draft = text
                                    historyPos = history.length - 1
                                } else if (historyPos > 0) {
                                    historyPos--
                                }
                                text = history[historyPos]
                                cursorPosition = text.length
                            }
                            event.accepted = true
                        } else if (event.key === Qt.Key_Down) {
                            if (historyPos !== -1 && historyPos < history.length - 1) {
                                historyPos++
                                text = history[historyPos]
                                cursorPosition = text.length
                            } else if (historyPos !== -1) {
                                historyPos = -1
                                text = draft
                                cursorPosition = text.length
                            }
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

                    onAccepted: submitCurrent()
                }
            }

            // mIRC formatting toggles (B / I / U / K)
            RowLayout {
                spacing: 2

                FormatButton {
                    glyph: "B"; bold: true
                    tip: qsTr("Bold (Ctrl+B)")
                    onTriggered: input.insertCode(0x02)
                }
                FormatButton {
                    glyph: "I"; italic: true
                    tip: qsTr("Italic (Ctrl+I)")
                    onTriggered: input.insertCode(0x1D)
                }
                FormatButton {
                    glyph: "U"; underline: true
                    tip: qsTr("Underline (Ctrl+U)")
                    onTriggered: input.insertCode(0x1F)
                }
                FormatButton {
                    glyph: "K"; mono: true
                    tip: qsTr("Color code (Ctrl+K)")
                    onTriggered: input.insertCode(0x03)
                }
            }

            // Subtle 1px vertical separator
            Rectangle {
                implicitWidth: 1
                implicitHeight: 16
                color: Theme.border
            }

            // Live UTF-8 byte counter (warns near 450B IRC line split threshold)
            Text {
                text: root.currentBytes + "/" + root.byteLimit + "B"
                color: root.currentBytes > root.byteLimit ? Theme.error
                     : root.currentBytes > Math.floor(root.byteLimit * 0.85) ? Theme.warning
                     : Theme.textDisabled
                font {
                    family: Theme.fontFamilyMono
                    pixelSize: 10
                    weight: root.currentBytes > root.byteLimit ? Font.DemiBold : Font.Normal
                }
            }

            // Crisp flat Send button
            Rectangle {
                id: sendBtn
                implicitWidth: 32
                implicitHeight: 28
                radius: 6
                color: root.hasText
                    ? (sendHover.hovered ? Theme.primaryHover : Theme.primary)
                    : Theme.panel
                border.color: root.hasText ? "transparent" : Theme.border
                border.width: 1

                Icon {
                    anchors.centerIn: parent
                    name: Icons.paperPlaneRight
                    size: 14
                    color: root.hasText ? Theme.textOnPrimary : Theme.textDisabled
                }

                HoverHandler {
                    id: sendHover
                    cursorShape: root.hasText ? Qt.PointingHandCursor : Qt.ArrowCursor
                }
                TapHandler {
                    enabled: root.hasText
                    onTapped: input.submitCurrent()
                }
            }
            Tooltip {
                target: sendBtn
                text: qsTr("Send message (Enter)")
                delay: 350
            }
        }
    }
}
