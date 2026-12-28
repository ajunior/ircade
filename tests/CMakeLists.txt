macro(ircade_test name)
    qt_add_executable(${name} ${name}.cpp)
    target_link_libraries(${name} PRIVATE ircade-core Qt6::Test)
    add_test(NAME ${name} COMMAND ${name})
endmacro()

ircade_test(tst_ircmessage)
ircade_test(tst_casemapping)
ircade_test(tst_isupport)
ircade_test(tst_modes)
ircade_test(tst_ctcp)
ircade_test(tst_dcc)
ircade_test(tst_dccmanager)

ircade_test(tst_msl)
target_link_libraries(tst_msl PRIVATE ircade-script)

ircade_test(tst_scriptengine)
target_link_libraries(tst_scriptengine PRIVATE ircade-app)

ircade_test(tst_msl_corpus)
target_link_libraries(tst_msl_corpus PRIVATE ircade-app)
target_compile_definitions(tst_msl_corpus PRIVATE
    CORPUS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/corpus")
ircade_test(tst_sasl)
ircade_test(tst_ignorelist)
ircade_test(tst_network)
ircade_test(tst_connection)

ircade_test(tst_certpin)
target_link_libraries(tst_certpin PRIVATE Qt6::Network)

ircade_test(tst_dispatcher)
target_link_libraries(tst_dispatcher PRIVATE ircade-app)

ircade_test(tst_credentials)
target_link_libraries(tst_credentials PRIVATE ircade-app)
