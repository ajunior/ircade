qt_add_library(ircade-script STATIC
    src/mslvalue.h    src/mslvalue.cpp
    src/mslhost.h
    src/mslparser.h   src/mslparser.cpp
    src/mslengine.h   src/mslengine.cpp
)

target_include_directories(ircade-script PUBLIC src)
target_link_libraries(ircade-script PUBLIC Qt6::Core)
