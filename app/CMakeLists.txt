qt_add_executable(ircade main.cpp)

qt_add_qml_module(ircade
    URI Ircade
    VERSION 1.0
    QML_FILES
        Main.qml
        ActivityRail.qml
        BufferSidebar.qml
        ChannelHeader.qml
        ComposerBar.qml
        NickSidebar.qml
        DccOfferBanner.qml
        ConnectDialog.qml
        SettingsDialog.qml
        ChannelListDialog.qml
        UrlGrabberDialog.qml
        DccOfferDialog.qml
        DccTransfersDialog.qml
        DccChatWindow.qml
        ScriptManagerDialog.qml
)

qt_add_resources(ircade "ircade_icons"
    PREFIX "/ircade"
    BASE "${CMAKE_SOURCE_DIR}/assets/icons"
    FILES
        "${CMAKE_SOURCE_DIR}/assets/icons/ircade.svg"
        "${CMAKE_SOURCE_DIR}/assets/icons/ircade-128.png"
)

target_link_libraries(ircade PRIVATE
    Qt6::Quick
    ircade-app
    Mahina Mahinaplugin Mahinaplugin_init
)
