import QtQuick
import QtQuick.Layouts
import Mahina

// Script manager (mIRC's Alt+R, minimal): edit the combined mSL source, reload,
// and see parse notes. Aliases become /commands; on <EVENT> handlers fire on
// incoming traffic.
Dialog {
    id: root
    title: qsTr("Scripts")
    subtitle: qsTr("mSL aliases and events")
    preferredWidth: 720

    required property var controller

    function reload() {
        editor.code = root.controller.scriptSource()
        notes.text = ""
    }
    onVisibleChanged: if (visible) reload()

    ColumnLayout {
        width: parent.width
        spacing: Theme.sp3

        Banner {
            Layout.fillWidth: true
            type: Banner.Type.Info
            message: qsTr("Scripts run with full client access. Only load code you trust. Runaway loops and deep recursion are automatically stopped.")
        }

        CodeEditor {
            id: editor
            Layout.fillWidth: true
            Layout.preferredHeight: 380
            language: "text"
            code: root.controller.scriptSource()
        }

        Text {
            id: notes
            Layout.fillWidth: true
            visible: text !== ""
            wrapMode: Text.WordWrap
            color: Theme.warning
            font { family: Theme.fontFamilyMono; pixelSize: Theme.textXs }
        }
    }

    footer: RowLayout {
        spacing: Theme.sp2
        Text {
            text: qsTr("Example:  alias hi { msg $chan hello $1 }")
            color: Theme.textSecondary
            font { family: Theme.fontFamilyMono; pixelSize: Theme.textXs }
        }
        Item { Layout.fillWidth: true }
        Button { text: qsTr("Close"); variant: Button.Variant.Ghost; onClicked: root.close() }
        Button {
            text: qsTr("Save && reload")
            onClicked: {
                const errs = root.controller.reloadScripts(editor.code)
                notes.text = errs.length > 0 ? errs.join("\n") : qsTr("Loaded — no problems reported.")
                notes.color = errs.length > 0 ? Theme.warning : Theme.success
            }
        }
    }
}
