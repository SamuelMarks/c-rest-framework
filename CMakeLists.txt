cmake_minimum_required(VERSION 3.15...4.0)

foreach(_crf_pol IN ITEMS CMP0069 CMP0077 CMP0079 CMP0091 CMP0092 CMP0126 CMP0135 CMP0141 CMP0184)
    if(POLICY ${_crf_pol})
        cmake_policy(SET ${_crf_pol} NEW)
    endif()
endforeach()
unset(_crf_pol)

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/CRestWineMSVC.cmake")
c_rest_wine_msvc_pre_project()

if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Darwin")
    if(CMAKE_SYSTEM_NAME MATCHES "^(Windows|DOS)$")
        set(CMAKE_OSX_ARCHITECTURES "")
        set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
    elseif(NOT CMAKE_SYSTEM_NAME OR CMAKE_SYSTEM_NAME STREQUAL "Darwin")
        if(DEFINED CACHE{CMAKE_OSX_SYSROOT} AND "${CMAKE_OSX_SYSROOT}" STREQUAL "")
            unset(CMAKE_OSX_SYSROOT CACHE)
        endif()
        if(NOT CMAKE_OSX_DEPLOYMENT_TARGET)
            set(_crf_pre_arch "${CMAKE_HOST_SYSTEM_PROCESSOR}")
            if(NOT _crf_pre_arch)
                execute_process(COMMAND uname -m OUTPUT_VARIABLE _crf_pre_arch OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
            endif()
            if(_crf_pre_arch MATCHES "arm64|aarch64")
                set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS deployment version")
            else()
                set(CMAKE_OSX_DEPLOYMENT_TARGET "10.10" CACHE STRING "Minimum macOS deployment version")
            endif()
            unset(_crf_pre_arch)
        endif()
    endif()
endif()

project(c-rest-framework LANGUAGES C)

if(NOT DEFINED PROJECT_IS_TOP_LEVEL)
    string(COMPARE EQUAL "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}" PROJECT_IS_TOP_LEVEL)
endif()

c_rest_wine_msvc_post_project()

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/CRestTargets.cmake")
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/CRestDependencies.cmake")

function(_c_rest_declare_options)
    set(_is_dos FALSE)
    if(CMAKE_SYSTEM_NAME STREQUAL "DOS")
        set(_is_dos TRUE)
    endif()

    # Acknowledge optional CI matrix variables to avoid spurious unused-CLI warnings.
    foreach(_ci_var IN ITEMS
        CDD_CHARSET CDD_THREADING CDD_MSVC_RTC CDD_CRT_LINKAGE CDD_DEPS CDD_LTO
        C_REST_FRAMEWORK_TESTING c_rest_framework_TESTING
        CMAKE_DISABLE_FIND_PACKAGE_SQLite3 CMAKE_DISABLE_FIND_PACKAGE_ZLIB
        CMAKE_DISABLE_FIND_PACKAGE_Brotli CMAKE_DISABLE_FIND_PACKAGE_CURL
        CMAKE_DISABLE_FIND_PACKAGE_OpenSSL
        FETCHCONTENT_SOURCE_DIR_PARSON
        FETCHCONTENT_SOURCE_DIR_C-ABSTRACT-HTTP FETCHCONTENT_SOURCE_DIR_C_ABSTRACT_HTTP
        FETCHCONTENT_SOURCE_DIR_C89STRINGUTILS
        FETCHCONTENT_SOURCE_DIR_CDD-C FETCHCONTENT_SOURCE_DIR_CDD_C
        FETCHCONTENT_SOURCE_DIR_C-STR-SPAN FETCHCONTENT_SOURCE_DIR_C_STR_SPAN
        FETCHCONTENT_SOURCE_DIR_C-ORM FETCHCONTENT_SOURCE_DIR_C_ORM
        FETCHCONTENT_SOURCE_DIR_CFS FETCHCONTENT_SOURCE_DIR_C_FS
        FETCHCONTENT_SOURCE_DIR_GREATEST
        FETCHCONTENT_SOURCE_DIR_AUTO_WIN_MSVC FETCHCONTENT_SOURCE_DIR_AUTO-WIN-MSVC)
        if(DEFINED ${_ci_var})
            set(_ack "${${_ci_var}}")
        endif()
    endforeach()

    if(PROJECT_IS_TOP_LEVEL)
        option(BUILD_TESTING "Build tests" ON)
        set(_def_testing "${BUILD_TESTING}")
    else()
        set(_def_testing OFF)
    endif()
    foreach(_t_alias IN ITEMS C_REST_FRAMEWORK_TESTING c_rest_framework_TESTING)
        if(DEFINED ${_t_alias})
            set(_def_testing "${${_t_alias}}")
        endif()
    endforeach()
    option(C_REST_FRAMEWORK_BUILD_TESTING "Build c-rest-framework tests" "${_def_testing}")
    if(PROJECT_IS_TOP_LEVEL)
        set(BUILD_TESTING "${C_REST_FRAMEWORK_BUILD_TESTING}" CACHE BOOL "Build the testing tree." FORCE)
    endif()

    set(_def_hooks OFF)
    if(C_REST_FRAMEWORK_BUILD_TESTING OR BUILD_TESTING)
        set(_def_hooks ON)
    endif()
    option(C_REST_FRAMEWORK_ENABLE_TEST_HOOKS "Enable fault-injection test seam hooks" "${_def_hooks}")

    set(_def_examples OFF)
    if(PROJECT_IS_TOP_LEVEL AND NOT _is_dos)
        set(_def_examples ON)
    endif()
    option(C_REST_FRAMEWORK_BUILD_EXAMPLES "Build c-rest-framework example applications" "${_def_examples}")

    if(_is_dos)
        set(_def_charset "ANSI")
        set(_def_threading OFF)
    else()
        set(_def_charset "UNICODE")
        set(_def_threading ON)
    endif()

    set(C_REST_FRAMEWORK_CRT_LINKAGE "dynamic" CACHE STRING "CRT Linkage (static/dynamic)")
    set_property(CACHE C_REST_FRAMEWORK_CRT_LINKAGE PROPERTY STRINGS "static" "dynamic")
    set(C_REST_FRAMEWORK_CHARSET "${_def_charset}" CACHE STRING "Character set (UNICODE/ANSI)")
    set_property(CACHE C_REST_FRAMEWORK_CHARSET PROPERTY STRINGS "UNICODE" "ANSI")
    option(C_REST_FRAMEWORK_THREADING "Enable multi-threading" "${_def_threading}")
    set(C_REST_FRAMEWORK_MSVC_RTC "OFF" CACHE STRING "MSVC Runtime Checks (OFF, 1, s, u)")
    set_property(CACHE C_REST_FRAMEWORK_MSVC_RTC PROPERTY STRINGS "OFF" "1" "s" "u" "RTC1" "RTCs" "RTCu")
    option(C_REST_FRAMEWORK_LTO "Enable Link-Time Optimization (IPO)" OFF)
    option(C_REST_FRAMEWORK_COVERAGE "Enable coverage instrumentation on project targets" OFF)
    option(C_REST_FRAMEWORK_USE_ASAN "Enable AddressSanitizer" OFF)
    option(C_REST_FRAMEWORK_USE_TSAN "Enable ThreadSanitizer" OFF)

    # Synchronize incoming CI matrix overrides only when their values actually change.
    macro(_crf_sync_opt EXT_VAR DEST_VAR TYPE DOC)
        if(DEFINED ${EXT_VAR} AND NOT "${${EXT_VAR}}" STREQUAL "")
            if(NOT DEFINED _CRF_PREV_${EXT_VAR} OR NOT "${${EXT_VAR}}" STREQUAL "${_CRF_PREV_${EXT_VAR}}")
                set(${DEST_VAR} "${${EXT_VAR}}" CACHE ${TYPE} "${DOC}" FORCE)
            endif()
            set(_CRF_PREV_${EXT_VAR} "${${EXT_VAR}}" CACHE INTERNAL "")
        endif()
    endmacro()

    _crf_sync_opt(CDD_CHARSET C_REST_FRAMEWORK_CHARSET STRING "Character set (UNICODE/ANSI)")
    if(NOT _is_dos)
        _crf_sync_opt(CDD_THREADING C_REST_FRAMEWORK_THREADING BOOL "Enable multi-threading")
    endif()
    _crf_sync_opt(CDD_MSVC_RTC C_REST_FRAMEWORK_MSVC_RTC STRING "MSVC Runtime Checks (OFF, 1, s, u)")
    _crf_sync_opt(CDD_LTO C_REST_FRAMEWORK_LTO BOOL "Enable Link-Time Optimization (IPO)")
    _crf_sync_opt(CMAKE_INTERPROCEDURAL_OPTIMIZATION C_REST_FRAMEWORK_LTO BOOL "Enable Link-Time Optimization (IPO)")

    if(MSVC)
        if(DEFINED CDD_CRT_LINKAGE AND NOT "${CDD_CRT_LINKAGE}" STREQUAL "")
            string(TOLOWER "${CDD_CRT_LINKAGE}" _cdd_crt_low)
            if(_cdd_crt_low STREQUAL "shared")
                set(_cdd_crt_low "dynamic")
            endif()
            _crf_sync_opt(_cdd_crt_low C_REST_FRAMEWORK_CRT_LINKAGE STRING "CRT Linkage (static/dynamic)")
        elseif(DEFINED CMAKE_MSVC_RUNTIME_LIBRARY AND NOT "${CMAKE_MSVC_RUNTIME_LIBRARY}" STREQUAL "")
            if(NOT DEFINED _CRF_PREV_MSVC_RT_LIB OR NOT "${CMAKE_MSVC_RUNTIME_LIBRARY}" STREQUAL "${_CRF_PREV_MSVC_RT_LIB}")
                if(CMAKE_MSVC_RUNTIME_LIBRARY MATCHES "DLL")
                    set(C_REST_FRAMEWORK_CRT_LINKAGE "dynamic" CACHE STRING "CRT Linkage (static/dynamic)" FORCE)
                else()
                    set(C_REST_FRAMEWORK_CRT_LINKAGE "static" CACHE STRING "CRT Linkage (static/dynamic)" FORCE)
                endif()
            endif()
            set(_CRF_PREV_MSVC_RT_LIB "${CMAKE_MSVC_RUNTIME_LIBRARY}" CACHE INTERNAL "")
        endif()
    endif()

    c_rest_get_backends(_backends)
    foreach(_backend IN LISTS _backends)
        option(C_REST_FRAMEWORK_USE_${_backend} "Use ${_backend} backend" OFF)
    endforeach()

    set(_def_c_orm ON)
    if(_is_dos)
        set(_def_c_orm OFF)
    endif()
    option(C_REST_FRAMEWORK_MULTIPLATFORM_INTEGRATION "Integrate with c-multiplatform" OFF)
    option(C_REST_FRAMEWORK_PREFER_LOCAL_SIBLINGS "Prefer sibling ../${PROJECT} checkouts before GitHub master" ON)
    option(C_REST_FRAMEWORK_FETCH_CAH "Resolve c-abstract-http from ../c-abstract-http or GitHub master" ON)
    option(C_REST_FRAMEWORK_FETCH_C_ORM "Resolve c-orm from ../c-orm or GitHub master" "${_def_c_orm}")
    option(C_REST_FRAMEWORK_FETCH_C_FS "Resolve c-fs from ../c-fs or GitHub master" ON)
    option(C_REST_ENABLE_HOT_RELOADING_AUTO_RESTART "Enable Hot-Reloading / Auto-Restart" ON)
    option(C_REST_FRAMEWORK_ENABLE_GRAPHQL "Enable GraphQL API Parsing & Resolving module" ON)
    option(C_REST_FRAMEWORK_ENABLE_SERVER_SIDE_TEMPLATE_ENGINE_HTML_RENDERING "Enable Server-Side Template Engine" ON)
    option(C_REST_ENABLE_RATE_LIMITING_THROTTLING_MIDDLEWARE "Enable Rate Limiting / Throttling Middleware" ON)
    option(C_REST_ENABLE_JWT_JSON_WEB_TOKENS_AUTHENTICATION_MIDDLEWARE "Enable JWT Authentication Middleware" ON)
    option(C_REST_FRAMEWORK_ENABLE_RESPONSE_COMPRESSION_GZIP_BROTLI "Enable response compression (gzip/brotli)" ON)
    option(C_REST_ENABLE_FULL_MULTIPART_FORM_STREAMING "Enable Full Multipart Form Streaming" ON)
    option(C_REST_ENABLE_SERVER_SENT_EVENTS_SSE "Enable Server-Sent Events (SSE)" ON)
    option(TRY_SYS_LIB "Fallback to system packages if vcpkg is not available" ON)
endfunction()

_c_rest_declare_options()
c_rest_init_build_targets()
c_rest_propagate_subproject_options()
if(C_REST_FRAMEWORK_BUILD_TESTING)
    c_rest_ensure_greatest()
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "DOS")
    add_library(c-rest-framework STATIC)
else()
    add_library(c-rest-framework)
endif()
add_library(c-rest-framework::c-rest-framework ALIAS c-rest-framework)

target_sources(c-rest-framework PRIVATE
    src/modality.c
    src/modality_sync.c
    src/modality_single_thread.c
    src/modality_async.c
    src/modality_multi_thread.c
    src/modality_greenthread.c
    src/modality_message_passing.c
    src/parser.c
    src/client.c
    src/tls.c
    src/multipart.c
    src/router.c
    src/middleware.c
    src/request.c
    src/response.c
    src/c_orm_middleware.c
    src/c_orm_crud.c
    src/c_rest_string.c
    src/c_rest_hashmap.c
    src/c_rest_list.c
    src/c_rest_log.c
    src/c_rest_pool.c
    src/c_rest_ts_queue.c
    src/c_rest_mem.c
    src/c_rest_str_utils.c
    src/c_rest_endian.c
    src/c_rest_base64.c
    src/c_rest_crypto.c
    src/c_rest_time.c
    src/c_rest_openapi.c
    src/c_rest_graphql.c
    src/c_rest_template.c
    src/c_rest_http23.c
    src/c_rest_rate_limit.c
    src/c_rest_jwt_middleware.c
    src/websocket.c
    src/c_rest_compression.c
)

set_target_properties(c-rest-framework PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON)
c_rest_configure_target(c-rest-framework COVERAGE)

if(NOT EMSCRIPTEN AND NOT CMAKE_SYSTEM_NAME STREQUAL "DOS")
    target_sources(c-rest-framework PRIVATE src/modality_multi_process.c)
endif()

if(C_REST_ENABLE_HOT_RELOADING_AUTO_RESTART AND NOT EMSCRIPTEN)
    target_sources(c-rest-framework PRIVATE src/c_rest_hot_reload.c)
    target_compile_definitions(c-rest-framework PUBLIC C_REST_ENABLE_HOT_RELOADING_AUTO_RESTART)
endif()

if(C_REST_ENABLE_SERVER_SENT_EVENTS_SSE)
    target_sources(c-rest-framework PRIVATE src/c_rest_sse.c)
    target_compile_definitions(c-rest-framework PUBLIC C_REST_ENABLE_SERVER_SENT_EVENTS_SSE)
endif()

target_compile_definitions(c-rest-framework PUBLIC
    "$<$<BOOL:${C_REST_ENABLE_RATE_LIMITING_THROTTLING_MIDDLEWARE}>:C_REST_ENABLE_RATE_LIMITING_THROTTLING_MIDDLEWARE>"
    "$<$<BOOL:${C_REST_ENABLE_JWT_JSON_WEB_TOKENS_AUTHENTICATION_MIDDLEWARE}>:C_REST_ENABLE_JWT_JSON_WEB_TOKENS_AUTHENTICATION_MIDDLEWARE>"
    "$<$<BOOL:${C_REST_ENABLE_FULL_MULTIPART_FORM_STREAMING}>:C_REST_ENABLE_FULL_MULTIPART_FORM_STREAMING>"
    "$<$<BOOL:${C_REST_FRAMEWORK_MULTIPLATFORM_INTEGRATION}>:C_REST_FRAMEWORK_MULTIPLATFORM_INTEGRATION>"
    "$<$<BOOL:${C_REST_FRAMEWORK_ENABLE_GRAPHQL}>:C_REST_FRAMEWORK_ENABLE_GRAPHQL>"
    "$<$<BOOL:${C_REST_FRAMEWORK_ENABLE_SERVER_SIDE_TEMPLATE_ENGINE_HTML_RENDERING}>:C_REST_ENABLE_SERVER_SIDE_TEMPLATE_ENGINE_HTML_RENDERING>"
    "$<$<NOT:$<STREQUAL:$<TARGET_PROPERTY:c-rest-framework,TYPE>,SHARED_LIBRARY>>:C_REST_FRAMEWORK_STATIC=1;C_REST_FRAMEWORK_STATIC_DEFINE=1>"
)

if(WIN32)
    if(C_REST_FRAMEWORK_CHARSET MATCHES "^[Uu][Nn][Ii][Cc][Oo][Dd][Ee]$")
        target_compile_definitions(c-rest-framework PUBLIC UNICODE _UNICODE)
    elseif(C_REST_FRAMEWORK_CHARSET MATCHES "^([Aa][Nn][Ss][Ii]|[Mm][Bb][Cc][Ss])$")
        target_compile_definitions(c-rest-framework PUBLIC _MBCS)
    endif()
endif()

c_rest_apply_compression(c-rest-framework)
c_rest_apply_crypto(c-rest-framework)

include(GenerateExportHeader)
generate_export_header(c-rest-framework
    EXPORT_MACRO_NAME C_REST_EXPORT
    EXPORT_FILE_NAME c_rest_export.h
)
target_include_directories(c-rest-framework PUBLIC
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include;${CMAKE_CURRENT_BINARY_DIR}>"
    "$<INSTALL_INTERFACE:include>"
)

c_rest_apply_parson(c-rest-framework)
c_rest_apply_ecosystem_deps(c-rest-framework)

if(C_REST_FRAMEWORK_ENABLE_TEST_HOOKS OR C_REST_FRAMEWORK_BUILD_TESTING)
    target_sources(c-rest-framework PRIVATE src/c_orm_mock.c)
    target_compile_definitions(c-rest-framework PUBLIC
        C_REST_TESTING_MALLOC_HOOK
        C_REST_TESTING_ENDIAN_HOOK
    )
endif()

# Platform backend & system libraries
if(EMSCRIPTEN)
    target_sources(c-rest-framework PRIVATE src/platform_posix.c)
    target_compile_options(c-rest-framework PUBLIC -pthread)
    target_link_options(c-rest-framework PUBLIC -pthread "-sASYNCIFY=1")
elseif(CMAKE_SYSTEM_NAME STREQUAL "DOS")
    option(C_REST_DOS_USE_WATT32 "Enable WATT-32 TCP/IP stack on DOS when available" ON)
    target_sources(c-rest-framework PRIVATE src/platform_dos.c)
    target_compile_definitions(c-rest-framework PUBLIC CDD_DOS=1 C_REST_NO_THREADS=1)
    if(C_REST_DOS_USE_WATT32)
        find_path(WATT32_INCLUDE_DIR NAMES tcp.h PATH_SUFFIXES inc include)
        find_library(WATT32_LIBRARY NAMES wattcpwf wattcpwl wattcp watt PATH_SUFFIXES lib lib/x86)
        if(WATT32_LIBRARY)
            target_link_libraries(c-rest-framework PUBLIC "${WATT32_LIBRARY}")
            if(WATT32_INCLUDE_DIR)
                target_include_directories(c-rest-framework SYSTEM PRIVATE "${WATT32_INCLUDE_DIR}")
            endif()
            target_compile_definitions(c-rest-framework PRIVATE C_REST_WATT32=1)
        endif()
    endif()
elseif(WIN32)
    target_sources(c-rest-framework PRIVATE src/platform_win32.c)
    target_link_libraries(c-rest-framework PUBLIC ws2_32)
    if(NOT C_REST_FRAMEWORK_THREADING)
        target_compile_definitions(c-rest-framework PUBLIC C_REST_NO_THREADS=1)
    endif()
else()
    target_sources(c-rest-framework PRIVATE src/platform_posix.c)
    if(C_REST_FRAMEWORK_THREADING)
        find_package(Threads REQUIRED)
        target_link_libraries(c-rest-framework PUBLIC Threads::Threads)
    else()
        target_compile_definitions(c-rest-framework PUBLIC C_REST_NO_THREADS=1)
    endif()
    if(CMAKE_DL_LIBS)
        target_link_libraries(c-rest-framework PRIVATE ${CMAKE_DL_LIBS})
    endif()
endif()

if(PROJECT_IS_TOP_LEVEL)
    if(C_REST_FRAMEWORK_BUILD_TESTING)
        if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/.valgrind.supp" AND NOT MEMORYCHECK_SUPPRESSIONS_FILE)
            set(MEMORYCHECK_SUPPRESSIONS_FILE "${CMAKE_CURRENT_SOURCE_DIR}/.valgrind.supp" CACHE FILEPATH "Valgrind suppressions file" FORCE)
        endif()
        if(NOT MEMORYCHECK_COMMAND_OPTIONS)
            set(MEMORYCHECK_COMMAND_OPTIONS "--leak-check=full --error-exitcode=1" CACHE STRING "Valgrind options" FORCE)
        endif()
        include(CTest)
        enable_testing()
        add_subdirectory(tests)
    endif()
    if(C_REST_FRAMEWORK_BUILD_EXAMPLES)
        add_subdirectory(examples)
    endif()
endif()
