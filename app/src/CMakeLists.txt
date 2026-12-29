# UI-agnostic application logic (controller, sidebar model, config store):
# a separate lib so tests can use it without building the QML app.
qt_add_library(ircade-app STATIC
    appcontroller.h   appcontroller.cpp
    bufferlistmodel.h bufferlistmodel.cpp
    configstore.h     configstore.cpp
    credentialstore.h credentialstore.cpp
    logger.h          logger.cpp
    notifier.h        notifier.cpp
    scriptengine.h    scriptengine.cpp
)

target_include_directories(ircade-app PUBLIC .)
target_link_libraries(ircade-app PUBLIC ircade-core ircade-script Qt6::Gui)

if(UNIX AND NOT APPLE AND TARGET Qt6::DBus)
    target_link_libraries(ircade-app PUBLIC Qt6::DBus)
    target_compile_definitions(ircade-app PRIVATE IRCADE_HAVE_DBUS)
endif()
