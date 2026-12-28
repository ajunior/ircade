if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    message(FATAL_ERROR "IRCADE_FUZZ requires clang (libFuzzer)")
endif()

add_executable(fuzz_message fuzz_message.cpp)
target_link_libraries(fuzz_message PRIVATE ircade-core)
target_compile_options(fuzz_message PRIVATE -fsanitize=fuzzer,address,undefined)
target_link_options(fuzz_message PRIVATE -fsanitize=fuzzer,address,undefined)
