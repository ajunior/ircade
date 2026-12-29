import QtQuick
import QtQuick.Layouts
import Mahina

// App settings (mIRC's Alt+O).
Dialog {
    id: root
    title: qsTr("Settings")
    preferredWidth: 500

    required property var controller

    readonly property var timestampModes: [
        { label: qsTr("Date & time (2026-12-29 00:34)"),   value: "iso" },
        { label: qsTr("Short date & time (29/12 00:34)"),  value: "short" },
        { label: qsTr("Time + day dividers (00:34)"),      value: "day_dividers" },
        { label: qsTr("Time only (00:34)"),                value: "time" },
        { label: qsTr("Hidden"),                           value: "none" },
    ]

    function timestampModeIndex(mode) {
        const key = mode || "iso"
        for (let i = 0; i < timestampModes.length; i++)
            if (timestampModes[i].value === key) return i
        return 0
    }

    function reload() {
        const s = controller.settings
        fLogging.checked = s.logging === true
        fNotifications.checked = s.notifications !== false
        fCopyOnSelect.checked = s.copyOnSelect !== false
        fTimestamps.currentIndex = timestampModeIndex(s.timestampMode)
        fAlignedColumns.checked = s.alignedColumns === true
        fProportionalBody.checked = s.proportionalBody === true
        fSockets.checked = s.scriptSockets === true
        fHighlights.text = (s.highlightWords || []).join(", ")
    }
    onVisibleChanged: if (visible) reload()

    ColumnLayout {
        width: parent.width
        spacing: Theme.sp4

        ComboBox {
            id: fTimestamps
            Layout.fillWidth: true
            label: qsTr("Timestamps")
            searchable: false
            model: root.timestampModes
            onSelectionChanged: (index, item) => {
                if (item && item.value)
                    root.controller.setSetting("timestampMode", item.value)
            }
        }

        Toggle {
            id: fAlignedColumns
            text: qsTr("Aligned nick column in channels")
            onToggled: root.controller.setSetting("alignedColumns", checked)
        }

        Toggle {
            id: fProportionalBody
            text: qsTr("Proportional font for message text")
            enabled: fAlignedColumns.checked
            onToggled: root.controller.setSetting("proportionalBody", checked)
        }

        Divider { Layout.fillWidth: true }

        Toggle {
            id: fLogging
            text: qsTr("Log conversations to disk")
            onToggled: root.controller.setSetting("logging", checked)
        }
        Text {
            Layout.fillWidth: true
            text: qsTr("Logs are plain text, stored only on this machine, readable only by your user.")
            wrapMode: Text.WordWrap
            color: Theme.textSecondary
            font { family: Theme.fontFamily; pixelSize: Theme.textXs }
        }

        Toggle {
            id: fNotifications
            text: qsTr("Desktop notifications on highlights")
            onToggled: root.controller.setSetting("notifications", checked)
        }

        Toggle {
            id: fCopyOnSelect
            text: qsTr("Copy text to clipboard when selected")
            onToggled: root.controller.setSetting("copyOnSelect", checked)
        }

        Toggle {
            id: fSockets
            text: qsTr("Allow scripts to open network connections")
            onToggled: root.controller.setSetting("scriptSockets", checked)
        }
        Text {
            Layout.fillWidth: true
            text: qsTr("Scripts can use /sockopen to connect anywhere. Leave off unless you trust every loaded script — this is a powerful capability.")
            wrapMode: Text.WordWrap
            color: Theme.textSecondary
            font { family: Theme.fontFamily; pixelSize: Theme.textXs }
        }

        Input {
            id: fHighlights
            Layout.fillWidth: true
            label: qsTr("Highlight words (besides your nick)")
            placeholderText: qsTr("word1, word2")
            onEditingFinished: {
                const words = text.split(",").map(s => s.trim()).filter(s => s !== "")
                root.controller.setSetting("highlightWords", words)
            }
        }
    }

    footer: RowLayout {
        Item { Layout.fillWidth: true }
        Button {
            text: qsTr("Done")
            onClicked: root.close()
        }
    }
}
