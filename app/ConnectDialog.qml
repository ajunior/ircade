import QtQuick
import QtQuick.Layouts
import Mahina

// Server list manager (mIRC's Alt+E): saved networks plus an add/edit form.
Dialog {
    id: root
    title: qsTr("Networks")
    subtitle: qsTr("Connect to a saved network or add a new one")
    preferredWidth: 560

    required property var controller

    ColumnLayout {
        width: parent.width
        spacing: Theme.sp4

        // ── Saved networks ───────────────────────────────────────────────────
        ColumnLayout {
            Layout.fillWidth: true
            spacing: Theme.sp1
            visible: root.controller.savedNetworks.length > 0

            Repeater {
                model: root.controller.savedNetworks

                delegate: Rectangle {
                    required property var modelData
                    Layout.fillWidth: true
                    height: 44
                    radius: Theme.radiusMd
                    color: Theme.surface

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: Theme.sp3
                        anchors.rightMargin: Theme.sp2
                        spacing: Theme.sp2

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            Text {
                                text: modelData.name
                                color: Theme.textPrimary
                                font { family: Theme.fontFamily; pixelSize: Theme.textSm; weight: Font.DemiBold }
                            }
                            Text {
                                text: modelData.host + ":" + (modelData.port || 6697)
                                      + (modelData.tls === false ? ("  (" + qsTr("plaintext!") + ")") : "")
                                color: modelData.tls === false ? Theme.error : Theme.textSecondary
                                font { family: Theme.fontFamilyMono; pixelSize: Theme.textXs }
                            }
                        }
                        Button {
                            text: qsTr("Connect")
                            size: Button.Size.Sm
                            onClicked: {
                                root.controller.connectToSaved(modelData.name)
                                root.close()
                            }
                        }
                        Button {
                            variant: Button.Variant.Ghost
                            size: Button.Size.Sm
                            iconName: Icons.trash
                            iconOnly: true
                            onClicked: root.controller.removeSavedNetwork(modelData.name)
                        }
                    }
                }
            }
        }

        Divider { Layout.fillWidth: true; visible: root.controller.savedNetworks.length > 0 }

        // ── Add / edit form ──────────────────────────────────────────────────
        GridLayout {
            Layout.fillWidth: true
            columns: 2
            columnSpacing: Theme.sp3
            rowSpacing: Theme.sp3

            Input { id: fName; Layout.fillWidth: true; label: qsTr("Name"); placeholderText: "Libera.Chat" }
            Input { id: fNick; Layout.fillWidth: true; label: qsTr("Nick"); placeholderText: "mynick" }
            Input { id: fHost; Layout.fillWidth: true; label: qsTr("Host"); placeholderText: "irc.libera.chat" }
            Input {
                id: fPort
                Layout.fillWidth: true
                label: qsTr("Port")
                placeholderText: "6697"
                validator: IntValidator { bottom: 1; top: 65535 }
            }
            Input { id: fSaslUser; Layout.fillWidth: true; label: qsTr("SASL user (optional)") }
            Input { id: fSaslPass; Layout.fillWidth: true; label: qsTr("SASL password"); echoMode: TextInput.Password }
            Input {
                id: fAutojoin
                Layout.columnSpan: 2
                Layout.fillWidth: true
                label: qsTr("Auto-join channels")
                placeholderText: "#channel1, #channel2"
            }
            Input {
                id: fProxyHost
                Layout.fillWidth: true
                label: qsTr("SOCKS5 proxy (optional)")
                placeholderText: "127.0.0.1"
            }
            Input {
                id: fProxyPort
                Layout.fillWidth: true
                label: qsTr("Proxy port")
                placeholderText: "9050"
                validator: IntValidator { bottom: 1; top: 65535 }
            }
            Toggle {
                id: fTls
                Layout.columnSpan: 2
                text: qsTr("Use TLS (recommended)")
                checked: true
            }
            Toggle {
                id: fAutoConnect
                Layout.columnSpan: 2
                text: qsTr("Connect on startup")
            }
        }

        Text {
            Layout.fillWidth: true
            visible: fSaslPass.text !== ""
            wrapMode: Text.WordWrap
            text: root.controller.credentialStorage() === "keychain"
                ? qsTr("Your password will be stored in the system keyring, not in a file.")
                : qsTr("No system keyring found — your password will be stored in a config file readable only by your user.")
            color: Theme.textSecondary
            font { family: Theme.fontFamily; pixelSize: Theme.textXs }
        }
    }

    footer: RowLayout {
        spacing: Theme.sp2

        Item { Layout.fillWidth: true }
        Button {
            text: qsTr("Save")
            variant: Button.Variant.Outlined
            enabled: fHost.text !== "" && fName.text !== ""
            onClicked: root.saveEntry(false)
        }
        Button {
            text: qsTr("Save & connect")
            enabled: fHost.text !== "" && fName.text !== "" && fNick.text !== ""
            onClicked: root.saveEntry(true)
        }
    }

    function saveEntry(andConnect) {
        const autojoin = fAutojoin.text.split(",")
            .map(s => s.trim())
            .filter(s => s !== "")
        const entry = {
            name: fName.text,
            host: fHost.text,
            port: parseInt(fPort.text) || (fTls.checked ? 6697 : 6667),
            tls: fTls.checked,
            nick: fNick.text,
            saslUser: fSaslUser.text,
            saslPassword: fSaslPass.text,
            autojoin: autojoin,
            autoConnect: fAutoConnect.checked,
            proxyHost: fProxyHost.text,
            proxyPort: parseInt(fProxyPort.text) || 0,
        }
        controller.saveNetwork(entry)
        if (andConnect) {
            controller.connectToSaved(entry.name)
            close()
        }
    }
}
