import QtQuick
import QtQuick.Layouts
import Mahina

// Flat bottom message composer with Tab completion, command history, and
// mIRC formatting shortcuts (Ctrl+B/K/U/I/O).
Rectangle {
    id: root

    property string nick: ""
    property string targetName: ""
    required property var controller

    signal submitted(string line)

    function insertNick(targetNick) {
        input.insertNick(targetNick)
        input.forceActiveFocus()
    }

    function focusInput() {
        input.forceActiveFocus()
    }

    implicitHeight: 62
    color: Theme.panel

    Rectangle {
        anchors {
            fill: parent
            leftMargin: Theme.sp3
            rightMargin: Theme.sp3
            topMargin: 10
            bottomMargin: 10
        }
        radius: Theme.radiusMd
        color: Theme.surface
        border.color: input.activeFocus ? Theme.primary : Theme.border
        border.width: 1

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: Theme.sp2
            anchors.rightMargin: Theme.sp2
            spacing: Theme.sp2

            // Flat nick pill
            Rectangle {
                visible: root.nick !== ""
                implicitWidth: nickLbl.implicitWidth + 14
                implicitHeight: 24
                radius: Theme.radiusSm + 1
                color: Theme.dark ? "#1E2A42" : "#E7EFFD"

                Text {
                    id: nickLbl
                    anchors.centerIn: parent
                    text: root.nick
                    color: Theme.primary
                    font { family: Theme.fontFamilyMono; pixelSize: Theme.textXs; weight: Font.DemiBold }
                }
            }

            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                Text {
                    anchors { left: parent.left; verticalCenter: parent.verticalCenter }
                    visible: input.text === ""
                    text: root.targetName !== ""
                        ? ("Message " + root.targetName + " or type /command…")
                        : "Type a message or /command…"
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
                            candidates = root.controller.completionsFor(word)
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
                        root.submitted(text)
                        text = ""
                    }
                }
            }
        }
    }
}
