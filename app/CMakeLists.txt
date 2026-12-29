qt_add_executable(ircade main.cpp)

if(APPLE)
    set_target_properties(ircade PROPERTIES
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_SOURCE_DIR}/packaging/macos/Info.plist.in"
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
    )
endif()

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
)

if(TARGET Mahina::Mahina)
    target_link_libraries(ircade PRIVATE Mahina::Mahina)
else()
    target_link_libraries(ircade PRIVATE Mahina Mahinaplugin Mahinaplugin_init)
endif()

# ── Install (FreeBSD / Freesbee / Linux / macOS) ─────────────────────────────
include(GNUInstallDirs)

target_compile_definitions(ircade PRIVATE
    IRCADE_VERSION="${PROJECT_VERSION}"
    IRCADE_BUILD_TRANSLATIONS="${CMAKE_BINARY_DIR}/translations"
    IRCADE_INSTALL_TRANSLATIONS="${CMAKE_INSTALL_FULL_DATADIR}/ircade/translations"
)

install(TARGETS ircade
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    BUNDLE  DESTINATION .
)

if(UNIX AND NOT APPLE)
    install(FILES "${CMAKE_SOURCE_DIR}/ircade.desktop"
        DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
    install(FILES "${CMAKE_SOURCE_DIR}/assets/icons/ircade.svg"
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
    install(FILES "${CMAKE_SOURCE_DIR}/assets/icons/ircade-symbolic.svg"
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/symbolic/apps)
    # Offline help for F1, read by Freesbee's Help app (freesbee-help).
    install(DIRECTORY "${CMAKE_SOURCE_DIR}/docs/help/"
        DESTINATION ${CMAKE_INSTALL_DATADIR}/freesbee/help)
endif()
