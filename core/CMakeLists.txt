qt_add_library(ircade-core STATIC
    src/ircmessage.h      src/ircmessage.cpp
    src/casemapping.h     src/casemapping.cpp
    src/isupport.h        src/isupport.cpp
    src/modes.h           src/modes.cpp
    src/ctcp.h            src/ctcp.cpp
    src/dcc.h             src/dcc.cpp
    src/dcctransfer.h     src/dcctransfer.cpp
    src/dccchat.h         src/dccchat.cpp
    src/dccmanager.h      src/dccmanager.cpp
    src/ignorelist.h      src/ignorelist.cpp
    src/textutil.h        src/textutil.cpp
    src/sasl.h            src/sasl.cpp
    src/ircconnection.h   src/ircconnection.cpp
    src/buffer.h          src/buffer.cpp
    src/userlistmodel.h   src/userlistmodel.cpp
    src/network.h         src/network.cpp
    src/client.h          src/client.cpp
)

target_include_directories(ircade-core PUBLIC src)
target_link_libraries(ircade-core PUBLIC Qt6::Core Qt6::Network)
