qt_add_executable(ircade main.cpp)

qt_add_qml_module(ircade
    URI Ircade
    VERSION 1.0
    QML_FILES
        Main.qml
        ConnectDialog.qml
        SettingsDialog.qml
        ChannelListDialog.qml
        UrlGrabberDialog.qml
        DccOfferDialog.qml
        DccTransfersDialog.qml
        DccChatWindow.qml
        ScriptManagerDialog.qml
)

target_link_libraries(ircade PRIVATE
    Qt6::Quick
    ircade-app
    Mahina Mahinaplugin Mahinaplugin_init
)
