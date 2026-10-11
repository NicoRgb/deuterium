cmake_minimum_required(VERSION 3.21)

project(deuterium VERSION 0.1.0 LANGUAGES C)

include(CTest)

file(GLOB_RECURSE DEUTERIUM_CORE_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/compiler/src/*.c")
list(FILTER DEUTERIUM_CORE_SOURCES EXCLUDE REGEX "/Driver/main[.]c$|/Tests/")

add_library(deuterium_core STATIC ${DEUTERIUM_CORE_SOURCES})
target_include_directories(deuterium_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/compiler/include")
target_compile_features(deuterium_core PUBLIC c_std_11)
set_target_properties(deuterium_core PROPERTIES C_EXTENSIONS ON)

if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(deuterium_core PRIVATE
        -Wall -Wextra -Wpedantic -Wshadow -Wformat=2 -Wstrict-prototypes
        -Wundef -fno-common -Wno-address-of-packed-member -Wno-unused-function)
endif()

add_executable(deuterium compiler/src/Driver/main.c)
target_compile_definitions(deuterium PRIVATE DEUTERIUM_VERSION="${PROJECT_VERSION}")
target_link_libraries(deuterium PRIVATE deuterium_core)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(deuterium PRIVATE
        -Wall -Wextra -Wpedantic -Wshadow -Wformat=2 -Wstrict-prototypes -Wundef)
endif()

if(BUILD_TESTING)
    add_executable(deuterium_tests
        compiler/src/Tests/test_main.c
        compiler/src/Tests/testing.c
        compiler/src/Tests/test_lexer.c
        compiler/src/Tests/test_tokstream.c
        compiler/src/Tests/test_hashtable.c
        compiler/src/Tests/test_arguments.c)
    target_link_libraries(deuterium_tests PRIVATE deuterium_core)

    if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(deuterium_tests PRIVATE
            -Wall -Wextra -Wpedantic -Wshadow -Wformat=2 -Wstrict-prototypes -Wundef)
    endif()

    add_test(NAME deuterium.unit COMMAND deuterium_tests)
    add_test(NAME deuterium.cli.help COMMAND deuterium --help)
    add_test(NAME deuterium.cli.version COMMAND deuterium --version)
    add_test(NAME deuterium.cli.compile
        COMMAND deuterium --debug --output "${CMAKE_CURRENT_BINARY_DIR}/deuterium-cli-test.s"
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/main.c")
    add_test(NAME deuterium.cli.stdout
        COMMAND deuterium --output - "${CMAKE_CURRENT_SOURCE_DIR}/tests/main.c")
    add_test(NAME deuterium.cli.missing-input COMMAND deuterium)
    set_tests_properties(deuterium.cli.missing-input PROPERTIES WILL_FAIL TRUE)
endif()
