cmake_minimum_required(VERSION 3.15...4.0)

foreach(_oauth2_pol IN ITEMS CMP0069 CMP0077 CMP0079 CMP0091 CMP0092 CMP0126 CMP0135 CMP0141 CMP0184)
    if(POLICY ${_oauth2_pol})
        cmake_policy(SET ${_oauth2_pol} NEW)
    endif()
endforeach()
unset(_oauth2_pol)

project(oauth2_example LANGUAGES C)

if(NOT DEFINED PROJECT_IS_TOP_LEVEL)
    string(COMPARE EQUAL "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}" PROJECT_IS_TOP_LEVEL)
endif()
if(PROJECT_IS_TOP_LEVEL)
    option(BUILD_TESTING "Build tests" ON)
endif()

if(DEFINED OAUTH2_LTO AND NOT DEFINED C_REST_FRAMEWORK_LTO)
    set(C_REST_FRAMEWORK_LTO "${OAUTH2_LTO}" CACHE BOOL "Enable Link-Time Optimization (IPO)")
endif()

if(NOT TARGET c-rest-framework)
    include(FetchContent)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../../CMakeLists.txt")
        get_filename_component(_oauth2_crf_dir "${CMAKE_CURRENT_SOURCE_DIR}/../.." REALPATH)
        FetchContent_Declare(c-rest-framework SOURCE_DIR "${_oauth2_crf_dir}")
        unset(_oauth2_crf_dir)
    else()
        FetchContent_Declare(
            c-rest-framework
            GIT_REPOSITORY https://github.com/SamuelMarks/c-rest-framework.git
            GIT_TAG master
        )
    endif()
    FetchContent_MakeAvailable(c-rest-framework)
endif()

if(NOT TARGET c-orm)
    c_rest_fetch_dep(c-orm
        LOCAL_DIR "c-orm"
        MARKER "CMakeLists.txt"
        GIT_REPO "https://github.com/SamuelMarks/c-orm.git"
        GIT_TAG "master"
    )
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "DOS" OR EMSCRIPTEN
   OR (DEFINED C_REST_FRAMEWORK_THREADING AND NOT C_REST_FRAMEWORK_THREADING)
   OR (DEFINED CDD_THREADING AND NOT CDD_THREADING))
    set(OAUTH2_MULTI_THREADED OFF CACHE BOOL "Enable multi-threading" FORCE)
elseif(DEFINED C_REST_FRAMEWORK_THREADING AND C_REST_FRAMEWORK_THREADING)
    set(OAUTH2_MULTI_THREADED ON CACHE BOOL "Enable multi-threading" FORCE)
else()
    option(OAUTH2_MULTI_THREADED "Enable multi-threading" ON)
endif()

if(DEFINED C_REST_FRAMEWORK_CHARSET)
    if(C_REST_FRAMEWORK_CHARSET MATCHES "^[Uu][Nn][Ii][Cc][Oo][Dd][Ee]$")
        set(OAUTH2_UNICODE ON CACHE BOOL "Enable UNICODE" FORCE)
    else()
        set(OAUTH2_UNICODE OFF CACHE BOOL "Enable UNICODE" FORCE)
    endif()
else()
    option(OAUTH2_UNICODE "Enable UNICODE" OFF)
endif()

option(OAUTH2_LTO "Enable LTO" "${C_REST_FRAMEWORK_LTO}")

add_library(oauth2_example_common INTERFACE)
target_include_directories(oauth2_example_common INTERFACE
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>"
    "$<INSTALL_INTERFACE:include>"
)
target_link_libraries(oauth2_example_common INTERFACE c-rest-framework c-orm)

if(OAUTH2_MULTI_THREADED)
    find_package(Threads REQUIRED)
    target_compile_definitions(oauth2_example_common INTERFACE OAUTH2_MULTI_THREADED=1)
    target_link_libraries(oauth2_example_common INTERFACE Threads::Threads)
endif()

if(OAUTH2_UNICODE)
    target_compile_definitions(oauth2_example_common INTERFACE UNICODE _UNICODE)
endif()

set(_oauth2_srcs src/oauth2_server.c src/oauth2_client.c)
add_library(oauth2_example_static STATIC ${_oauth2_srcs})
add_library(oauth2_example_header_only INTERFACE)

target_link_libraries(oauth2_example_static PUBLIC oauth2_example_common)
target_link_libraries(oauth2_example_header_only INTERFACE oauth2_example_common)
c_rest_configure_target(oauth2_example_static COVERAGE)

if(NOT EMSCRIPTEN AND NOT CMAKE_SYSTEM_NAME STREQUAL "DOS")
    add_library(oauth2_example_shared SHARED ${_oauth2_srcs})
    set_target_properties(oauth2_example_shared PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON)
    target_link_libraries(oauth2_example_shared PUBLIC oauth2_example_common)
    c_rest_configure_target(oauth2_example_shared)
endif()

c_rest_add_example(oauth2_cli SOURCES src/main.c LIBS oauth2_example_static)

if(PROJECT_IS_TOP_LEVEL)
    option(OAUTH2_BUILD_TESTS "Build tests" "${BUILD_TESTING}")
else()
    option(OAUTH2_BUILD_TESTS "Build tests" "${C_REST_FRAMEWORK_BUILD_TESTING}")
endif()
if(OAUTH2_BUILD_TESTS AND (PROJECT_IS_TOP_LEVEL OR C_REST_FRAMEWORK_BUILD_TESTING OR BUILD_TESTING))
    enable_testing()
    c_rest_ensure_greatest()
    c_rest_add_test(oauth2_tests
        SOURCES tests/test_oauth2.c
        SUITE oauth2_suite
        LIBS oauth2_example_static
        EXTRA_DLLS oauth2_example_shared
        TEST_NAME oauth2_test
        TIMEOUT 300
    )
endif()
