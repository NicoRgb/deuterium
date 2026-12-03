cmake_minimum_required(VERSION 3.21)

project(deuterium VERSION 0.1.0 LANGUAGES C)

option(DEUTERIUM_BUILD_TESTING "Build project test executables" OFF)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)

function(deuterium_enable_warnings target)
    if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${target} PRIVATE
            -Wall -Wextra -Wpedantic -Wshadow -Wformat=2 -Wstrict-prototypes
            -Wundef -fno-common -Wno-address-of-packed-member -Wno-unused-function)
    endif()
endfunction()

file(GLOB_RECURSE DEUTERIUM_COMMON_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/common/src/*.c")
add_library(deuterium_common STATIC ${DEUTERIUM_COMMON_SOURCES})
target_include_directories(deuterium_common PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/common/include")
deuterium_enable_warnings(deuterium_common)

file(GLOB_RECURSE DEUTERIUM_IR_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/ir/src/*.c")
add_library(deuterium_ir STATIC ${DEUTERIUM_IR_SOURCES})
target_include_directories(deuterium_ir PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/ir/include")
target_link_libraries(deuterium_ir PUBLIC deuterium_common)
deuterium_enable_warnings(deuterium_ir)

file(GLOB_RECURSE DEUTERIUM_FRONTEND_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/frontend/src/*.c")
add_library(deuterium_frontend STATIC ${DEUTERIUM_FRONTEND_SOURCES})
target_include_directories(deuterium_frontend PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/frontend/include")
target_link_libraries(deuterium_frontend PUBLIC deuterium_ir deuterium_common)
deuterium_enable_warnings(deuterium_frontend)

file(GLOB_RECURSE DEUTERIUM_X86_64_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/targets/x86_64/src/*.c")
add_library(deuterium_x86_64 STATIC ${DEUTERIUM_X86_64_SOURCES})
target_include_directories(deuterium_x86_64 PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/targets/x86_64/include")
target_link_libraries(deuterium_x86_64 PUBLIC deuterium_ir deuterium_common)
deuterium_enable_warnings(deuterium_x86_64)

add_library(deuterium_cli STATIC cli/src/arguments.c)
target_include_directories(deuterium_cli PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/cli/include")
target_link_libraries(deuterium_cli PUBLIC deuterium_common)
deuterium_enable_warnings(deuterium_cli)

add_executable(deuterium cli/src/main.c)
target_compile_definitions(deuterium PRIVATE DEUTERIUM_VERSION="${PROJECT_VERSION}")
target_link_libraries(deuterium PRIVATE
    deuterium_cli deuterium_frontend deuterium_x86_64 deuterium_ir deuterium_common)
deuterium_enable_warnings(deuterium)

if(DEUTERIUM_BUILD_TESTING)
    add_library(deuterium_test_support STATIC tests/src/testing.c)
    target_include_directories(deuterium_test_support PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/include")
    deuterium_enable_warnings(deuterium_test_support)

    function(deuterium_add_test_executable target)
        add_executable(${target} ${ARGN})
        target_link_libraries(${target} PRIVATE deuterium_test_support)
        deuterium_enable_warnings(${target})
    endfunction()

    deuterium_add_test_executable(deuterium_common_tests
        common/tests/main.c common/tests/test_hashtable.c)
    target_link_libraries(deuterium_common_tests PRIVATE deuterium_common)

    deuterium_add_test_executable(deuterium_ir_tests
        ir/tests/main.c ir/tests/test_ir.c)
    target_link_libraries(deuterium_ir_tests PRIVATE deuterium_ir)

    deuterium_add_test_executable(deuterium_frontend_tests
        frontend/tests/main.c frontend/tests/test_lexer.c frontend/tests/test_tokstream.c
        frontend/tests/test_parser.c)
    target_link_libraries(deuterium_frontend_tests PRIVATE deuterium_frontend)

    deuterium_add_test_executable(deuterium_x86_64_tests
        targets/x86_64/tests/main.c targets/x86_64/tests/test_x86_64.c)
    target_link_libraries(deuterium_x86_64_tests PRIVATE deuterium_x86_64)

    deuterium_add_test_executable(deuterium_cli_tests
        cli/tests/main.c cli/tests/test_arguments.c)
    target_link_libraries(deuterium_cli_tests PRIVATE deuterium_cli)
endif()
