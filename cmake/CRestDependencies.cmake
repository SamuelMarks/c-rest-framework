include_guard(GLOBAL)

include(FetchContent)

# Compute vcpkg and system-package eligibility without global variables, honoring CDD_DEPS.
function(_c_rest_dep_modes OUT_VCPKG OUT_SYS)
    string(TOUPPER "${CDD_DEPS}" _deps_mode)

    set(_vcpkg FALSE)
    if(NOT _deps_mode STREQUAL "FETCHCONTENT"
       AND NOT _deps_mode STREQUAL "SYSTEM"
       AND DEFINED CMAKE_TOOLCHAIN_FILE
       AND CMAKE_TOOLCHAIN_FILE MATCHES "vcpkg\\.cmake"
       AND NOT MINGW
       AND NOT CYGWIN
       AND NOT (MSVC AND MSVC_VERSION LESS 1500)
       AND NOT CMAKE_SYSTEM_NAME STREQUAL "DOS")
        set(_vcpkg TRUE)
    endif()

    set(_sys FALSE)
    if(TRY_SYS_LIB
       AND NOT _deps_mode STREQUAL "FETCHCONTENT"
       AND NOT _deps_mode STREQUAL "VCPKG"
       AND NOT (CMAKE_CROSSCOMPILING AND CMAKE_CROSSCOMPILING_EMULATOR MATCHES "wine")
       AND NOT CMAKE_SYSTEM_NAME STREQUAL "DOS")
        set(_sys TRUE)
    endif()

    set(${OUT_VCPKG} "${_vcpkg}" PARENT_SCOPE)
    set(${OUT_SYS} "${_sys}" PARENT_SCOPE)
endfunction()

# Locate a sibling repository at ../${LOCAL_DIR} containing ${MARKER_FILE}.
function(c_rest_find_local_repo LOCAL_DIR MARKER_FILE OUT_VAR)
    set(_found_dir "")
    if(C_REST_FRAMEWORK_PREFER_LOCAL_SIBLINGS
       AND NOT "${LOCAL_DIR}" STREQUAL ""
       AND NOT "${MARKER_FILE}" STREQUAL "")
        get_filename_component(_real_proj "${PROJECT_SOURCE_DIR}" REALPATH)
        foreach(_cand IN ITEMS
            "${PROJECT_SOURCE_DIR}/../${LOCAL_DIR}"
            "${_real_proj}/../${LOCAL_DIR}")
            if(EXISTS "${_cand}/${MARKER_FILE}")
                get_filename_component(_found_dir "${_cand}" REALPATH)
                if(CYGWIN AND _found_dir MATCHES "^([a-zA-Z]):/(.*)")
                    string(TOLOWER "${CMAKE_MATCH_1}" _drv)
                    set(_found_dir "/cygdrive/${_drv}/${CMAKE_MATCH_2}")
                endif()
                break()
            endif()
        endforeach()
    endif()
    set(${OUT_VAR} "${_found_dir}" PARENT_SCOPE)
endfunction()

# Pre-seed FETCHCONTENT_SOURCE_DIR_${FC_KEY} when ../${LOCAL_DIR} exists locally,
# so transitive subproject FetchContent declarations prefer ../${PROJECT_NAME} before GitHub master.
function(c_rest_seed_local_fetchcontent FC_KEY LOCAL_DIR MARKER_FILE)
    string(TOUPPER "${FC_KEY}" _fc_upper)
    set(_var_name "FETCHCONTENT_SOURCE_DIR_${_fc_upper}")
    if(NOT DEFINED ${_var_name} OR "${${_var_name}}" STREQUAL "")
        c_rest_find_local_repo("${LOCAL_DIR}" "${MARKER_FILE}" _local_dir)
        if(NOT "${_local_dir}" STREQUAL "")
            set(${_var_name} "${_local_dir}" CACHE PATH "Local ${LOCAL_DIR} source directory")
        endif()
    endif()
endfunction()

# Unified DRY helper to fetch any archive URL or sibling/git repository as a static subproject
# inside an isolated function scope (eliminates global BUILD_SHARED_LIBS / BUILD_TESTING / policy pollution).
function(c_rest_fetch_dep PKG_NAME)
    cmake_parse_arguments(_FC "HEADER_ONLY" "URL;GIT_REPO;GIT_TAG;LOCAL_DIR;MARKER" "" ${ARGN})

    string(TOLOWER "${PKG_NAME}" _pkg_lower)
    string(REPLACE "-" "_" _pkg_var "${_pkg_lower}")
    string(TOUPPER "${PKG_NAME}" _pkg_upper)
    string(REPLACE "-" "_" _pkg_upper_us "${_pkg_upper}")
    string(REPLACE "_" "-" _pkg_upper_hy "${_pkg_upper}")

    set(_saved_bt "${BUILD_TESTING}")
    if(NOT DEFINED CMAKE_POLICY_VERSION_MINIMUM)
        set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
    endif()
    foreach(_pol IN ITEMS CMP0069 CMP0077 CMP0079 CMP0091 CMP0126 CMP0135 CMP0141 CMP0184)
        set(CMAKE_POLICY_DEFAULT_${_pol} NEW)
    endforeach()

    _c_rest_dep_modes(_vcpkg_enabled _unused_sys)
    if(CMAKE_CROSSCOMPILING AND NOT _vcpkg_enabled)
        set(CMAKE_DISABLE_FIND_PACKAGE_SQLite3 ON)
        set(CMAKE_DISABLE_FIND_PACKAGE_CURL ON)
    endif()

    set(BUILD_SHARED_LIBS OFF)
    set(BUILD_TESTING OFF)
    set(CMAKE_INTERPROCEDURAL_OPTIMIZATION FALSE)

    if(TARGET c_rest_framework_build_flags)
        get_target_property(_pic c_rest_framework_build_flags INTERFACE_CRF_PIC)
        if(_pic)
            set(CMAKE_POSITION_INDEPENDENT_CODE ON)
        endif()
        if(MSVC)
            get_target_property(_msvc_rt c_rest_framework_build_flags INTERFACE_CRF_MSVC_RUNTIME)
            if(_msvc_rt)
                set(CMAKE_MSVC_RUNTIME_LIBRARY "${_msvc_rt}")
            endif()
            get_target_property(_msvc_dbg c_rest_framework_build_flags INTERFACE_CRF_MSVC_DEBUG_FMT)
            if(_msvc_dbg)
                set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT "${_msvc_dbg}")
            endif()
            get_target_property(_has_cmp0184 c_rest_framework_build_flags INTERFACE_CRF_HAS_CMP0184)
            get_target_property(_rtc_prop c_rest_framework_build_flags INTERFACE_CRF_MSVC_RTC_PROP)
            if(_has_cmp0184 AND NOT "${_rtc_prop}" STREQUAL "__DEFAULT__")
                set(CMAKE_MSVC_RUNTIME_CHECKS "${_rtc_prop}")
            endif()
        endif()
    endif()

    set(_extra_fc_args "")
    if(_FC_HEADER_ONLY AND CMAKE_VERSION VERSION_GREATER_EQUAL "3.18")
        list(APPEND _extra_fc_args SOURCE_SUBDIR "_crf_header_only")
    endif()

    set(_local_dir "")
    set(_fc_cands
        "FETCHCONTENT_SOURCE_DIR_${_pkg_upper}"
        "FETCHCONTENT_SOURCE_DIR_${_pkg_upper_us}"
        "FETCHCONTENT_SOURCE_DIR_${_pkg_upper_hy}")
    if("${PKG_NAME}" STREQUAL "cfs")
        list(APPEND _fc_cands "FETCHCONTENT_SOURCE_DIR_C_FS" "FETCHCONTENT_SOURCE_DIR_C-FS")
    endif()
    foreach(_cand_var IN LISTS _fc_cands)
        if(DEFINED ${_cand_var} AND NOT "${${_cand_var}}" STREQUAL "")
            set(_local_dir "${${_cand_var}}")
            break()
        endif()
    endforeach()

    if("${_local_dir}" STREQUAL "" AND _FC_LOCAL_DIR)
        if(NOT _FC_MARKER)
            set(_FC_MARKER "CMakeLists.txt")
        endif()
        c_rest_find_local_repo("${_FC_LOCAL_DIR}" "${_FC_MARKER}" _local_dir)
    endif()

    if(NOT "${_local_dir}" STREQUAL "")
        message(STATUS "Using local ${PKG_NAME} from ${_local_dir}")
        FetchContent_Declare(${PKG_NAME} SOURCE_DIR "${_local_dir}" ${_extra_fc_args})
    elseif(_FC_URL)
        FetchContent_Declare(${PKG_NAME} URL "${_FC_URL}" ${_extra_fc_args})
    elseif(_FC_GIT_REPO)
        if(NOT _FC_GIT_TAG)
            set(_FC_GIT_TAG "master")
        endif()
        message(STATUS "Fetching ${PKG_NAME} from ${_FC_GIT_REPO} (${_FC_GIT_TAG})")
        FetchContent_Declare(
            ${PKG_NAME}
            GIT_REPOSITORY "${_FC_GIT_REPO}"
            GIT_TAG "${_FC_GIT_TAG}"
            ${_extra_fc_args}
        )
    else()
        message(FATAL_ERROR "c_rest_fetch_dep(${PKG_NAME}): URL or GIT_REPO required")
    endif()

    FetchContent_MakeAvailable(${PKG_NAME})

    if(PROJECT_IS_TOP_LEVEL AND DEFINED CACHE{BUILD_TESTING})
        set(BUILD_TESTING "${_saved_bt}" CACHE BOOL "Build the testing tree." FORCE)
    endif()

    FetchContent_GetProperties(${PKG_NAME})
    if(DEFINED ${_pkg_lower}_SOURCE_DIR)
        set(${_pkg_lower}_SOURCE_DIR "${${_pkg_lower}_SOURCE_DIR}" PARENT_SCOPE)
        set(${_pkg_lower}_BINARY_DIR "${${_pkg_lower}_BINARY_DIR}" PARENT_SCOPE)
    endif()
    if(NOT "${_pkg_var}" STREQUAL "${_pkg_lower}" AND DEFINED ${_pkg_var}_SOURCE_DIR)
        set(${_pkg_var}_SOURCE_DIR "${${_pkg_var}_SOURCE_DIR}" PARENT_SCOPE)
        set(${_pkg_var}_BINARY_DIR "${${_pkg_var}_BINARY_DIR}" PARENT_SCOPE)
    endif()
endfunction()

# Resolve a package via vcpkg -> system -> FetchContent.
function(c_rest_resolve_package PKG_NAME FETCH_URL)
    cmake_parse_arguments(_RP "NO_MINGW_SYS" "" "" ${ARGN})
    _c_rest_dep_modes(_use_vcpkg _use_sys)
    set(_resolved FALSE)
    string(TOLOWER "${PKG_NAME}" _pkg_lower)

    if(_use_vcpkg)
        if(DEFINED _VCPKG_INSTALLED_DIR AND DEFINED VCPKG_TARGET_TRIPLET
           AND EXISTS "${_VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/share/${_pkg_lower}/vcpkg-cmake-wrapper.cmake")
            find_package(${PKG_NAME} QUIET)
        elseif("${PKG_NAME}" STREQUAL "ZLIB")
            find_package(ZLIB CONFIG COMPONENTS shared QUIET)
            if(NOT ZLIB_FOUND)
                find_package(ZLIB CONFIG COMPONENTS static QUIET)
            endif()
        else()
            find_package(${PKG_NAME} CONFIG QUIET)
        endif()
        if(${PKG_NAME}_FOUND)
            message(STATUS "Found ${PKG_NAME} via vcpkg")
            set(_resolved TRUE)
        endif()
    endif()

    if(NOT _resolved AND _use_sys AND NOT (_RP_NO_MINGW_SYS AND MINGW))
        find_package(${PKG_NAME} QUIET)
        if(${PKG_NAME}_FOUND)
            message(STATUS "Found ${PKG_NAME} via system packages")
            set(_resolved TRUE)
        endif()
    endif()

    if(NOT _resolved AND NOT "${FETCH_URL}" STREQUAL "")
        message(STATUS "Fetching ${PKG_NAME} via FetchContent")
        c_rest_fetch_dep(${PKG_NAME} URL "${FETCH_URL}")
        if(DEFINED ${_pkg_lower}_SOURCE_DIR)
            set(${_pkg_lower}_SOURCE_DIR "${${_pkg_lower}_SOURCE_DIR}" PARENT_SCOPE)
            set(${_pkg_lower}_BINARY_DIR "${${_pkg_lower}_BINARY_DIR}" PARENT_SCOPE)
        endif()
    endif()
endfunction()

# Mark fetched dependency includes as SYSTEM and strip leaked upstream coverage / Werror flags.
function(_c_rest_sanitize_dep_target DEP_NAME)
    if(TARGET "${DEP_NAME}")
        get_target_property(_dep_alias "${DEP_NAME}" ALIASED_TARGET)
        if(NOT _dep_alias)
            get_target_property(_dep_inc "${DEP_NAME}" INTERFACE_INCLUDE_DIRECTORIES)
            if(_dep_inc)
                set_target_properties("${DEP_NAME}" PROPERTIES INTERFACE_SYSTEM_INCLUDE_DIRECTORIES "${_dep_inc}")
            endif()
        endif()
    endif()
    string(REPLACE "-" "_" _dep_us "${DEP_NAME}")
    foreach(_tgt IN ITEMS
        "${DEP_NAME}_compiler_flags"
        "${DEP_NAME}_internal_flags"
        "${DEP_NAME}_build_flags"
        "${DEP_NAME}_lib_flags"
        "${DEP_NAME}_coverage_flags"
        "${_dep_us}_compiler_flags"
        "${_dep_us}_internal_flags"
        "${_dep_us}_build_flags"
        "${_dep_us}_lib_flags"
        "${_dep_us}_coverage_flags"
        "${DEP_NAME}")
        if(TARGET "${_tgt}")
            get_target_property(_tgt_alias "${_tgt}" ALIASED_TARGET)
            if(NOT _tgt_alias)
                foreach(_prop IN ITEMS INTERFACE_COMPILE_OPTIONS COMPILE_OPTIONS)
                    get_target_property(_opts "${_tgt}" ${_prop})
                    if(_opts)
                        string(REGEX REPLACE "\\$<\\$<BOOL:[^>]+>:(-Werror|[/-]WX|-we)>" "" _opts "${_opts}")
                        string(REGEX REPLACE "(-fprofile-arcs|-ftest-coverage|--coverage|-Wcast-qual|-Werror|[/-]WX|-we)" "" _opts "${_opts}")
                        if(MSVC)
                            string(REGEX REPLACE "[/-]Zi" "/Z7" _opts "${_opts}")
                        endif()
                        set_target_properties("${_tgt}" PROPERTIES ${_prop} "${_opts}")
                    endif()
                endforeach()
                get_target_property(_lopts "${_tgt}" INTERFACE_LINK_OPTIONS)
                if(_lopts)
                    string(REGEX REPLACE "(-fprofile-arcs|-ftest-coverage|--coverage)" "" _lopts "${_lopts}")
                    if(WATCOM OR CMAKE_C_COMPILER_ID MATCHES "Watcom")
                        list(REMOVE_ITEM _lopts "-ml" "-mm" "-ms" "-mc" "-mh" "-mf")
                    endif()
                    set_target_properties("${_tgt}" PROPERTIES INTERFACE_LINK_OPTIONS "${_lopts}")
                endif()
            endif()
        endif()
    endforeach()
endfunction()

# Forward project options consistently to ecosystem subprojects.
function(c_rest_propagate_subproject_options)
    if(IS_SYMLINK "${PROJECT_BINARY_DIR}/_deps")
        get_filename_component(_real_fc_base "${PROJECT_BINARY_DIR}/_deps" REALPATH)
        set(FETCHCONTENT_BASE_DIR "${_real_fc_base}" CACHE PATH "" FORCE)
    endif()
    if(CMAKE_CROSSCOMPILING_EMULATOR MATCHES "wine")
        set(FETCHCONTENT_UPDATES_DISCONNECTED ON CACHE BOOL "" FORCE)
    endif()
    if(CMAKE_SYSTEM_NAME STREQUAL "DOS" AND NOT DEFINED CMAKE_INSTALL_LIBDIR)
        set(CMAKE_INSTALL_LIBDIR "lib" CACHE PATH "Library install directory")
    endif()

    foreach(_var IN ITEMS CDD_CHARSET CFS_CHARSET C_FS_CHARSET C_ABSTRACT_HTTP_CHARSET C_ORM_CHARSET)
        set(${_var} "${C_REST_FRAMEWORK_CHARSET}" CACHE STRING "" FORCE)
    endforeach()

    foreach(_var IN ITEMS CDD_THREADING C_FS_THREADING C_ABSTRACT_HTTP_THREADING C_ORM_THREADING)
        set(${_var} "${C_REST_FRAMEWORK_THREADING}" CACHE BOOL "" FORCE)
    endforeach()
    if(C_REST_FRAMEWORK_THREADING)
        set(CFS_THREADING "Multi-threaded" CACHE STRING "" FORCE)
    else()
        set(CFS_THREADING "Single-threaded" CACHE STRING "" FORCE)
    endif()
    set(CDD_MSVC_RTC "${C_REST_FRAMEWORK_MSVC_RTC}" CACHE STRING "" FORCE)

    if(MSVC)
        if(C_REST_FRAMEWORK_CRT_LINKAGE STREQUAL "static")
            set(_crt_cap "Static")
        else()
            set(_crt_cap "Shared")
        endif()
        foreach(_var IN ITEMS
            CDD_CRT_LINKAGE C_STR_SPAN_CRT_LINKAGE C89STRINGUTILS_CRT_LINKAGE
            CFS_CRT_LINKAGE C_FS_CRT_LINKAGE C_ABSTRACT_HTTP_CRT_LINKAGE
            C_CDD_CRT_LINKAGE CDD_C_CRT_LINKAGE)
            set(${_var} "${_crt_cap}" CACHE STRING "" FORCE)
        endforeach()
        set(C_ORM_CRT_LINKAGE "${C_REST_FRAMEWORK_CRT_LINKAGE}" CACHE STRING "" FORCE)
    endif()

    c_rest_get_backends(_backends)
    foreach(_backend IN LISTS _backends)
        set(C_ABSTRACT_HTTP_USE_${_backend} "${C_REST_FRAMEWORK_USE_${_backend}}" CACHE BOOL "" FORCE)
    endforeach()
endfunction()

# Configure greatest.h test header interface target when testing is enabled.
function(c_rest_ensure_greatest)
    if(TARGET c_rest_greatest)
        return()
    endif()
    set(GREATEST_BUILD_TESTING OFF CACHE BOOL "" FORCE)
    set(GREATEST_INSTALL OFF CACHE BOOL "" FORCE)
    c_rest_fetch_dep(greatest
        LOCAL_DIR "greatest"
        MARKER "CMakeLists.txt"
        GIT_REPO "https://github.com/SamuelMarks/greatest.git"
        GIT_TAG "master"
    )
    _c_rest_sanitize_dep_target(greatest)
    add_library(c_rest_greatest INTERFACE)
    if(TARGET greatest::greatest)
        target_link_libraries(c_rest_greatest INTERFACE greatest::greatest)
    else()
        target_include_directories(c_rest_greatest SYSTEM INTERFACE "$<BUILD_INTERFACE:${greatest_SOURCE_DIR}>")
    endif()
endfunction()

# Apply selected TLS / cryptography backend to target (data-driven table).
function(c_rest_apply_crypto TARGET_NAME)
    set(_tls_specs
        "MBEDTLS|mbedtls|https://github.com/Mbed-TLS/mbedtls/archive/refs/tags/v3.4.0.zip|mbedtls,mbedcrypto,mbedx509"
        "OPENSSL|OpenSSL|https://github.com/openssl/openssl/archive/refs/tags/openssl-3.1.2.zip|OpenSSL::SSL,OpenSSL::Crypto"
        "LIBRESSL|LibreSSL|https://github.com/libressl/portable/archive/refs/tags/v3.8.0.zip|LibreSSL::TLS,LibreSSL::Crypto"
        "BORINGSSL|BoringSSL|https://github.com/google/boringssl/archive/refs/heads/master.zip|crypto,ssl"
        "WOLFSSL|wolfssl|https://github.com/wolfSSL/wolfssl/archive/refs/tags/v5.6.6-stable.zip|wolfssl"
        "S2N|s2n|https://github.com/aws/s2n-tls/archive/refs/heads/main.zip|s2n::s2n"
    )
    foreach(_spec IN LISTS _tls_specs)
        string(REPLACE "|" ";" _fields "${_spec}")
        list(GET _fields 0 _key)
        if(C_REST_FRAMEWORK_USE_${_key})
            list(GET _fields 1 _pkg)
            list(GET _fields 2 _url)
            list(GET _fields 3 _libs_csv)
            string(REPLACE "," ";" _libs "${_libs_csv}")
            if(_key STREQUAL "WOLFSSL")
                set(WOLFSSL_EXAMPLES OFF CACHE BOOL "" FORCE)
                set(WOLFSSL_CRYPT_TESTS OFF CACHE BOOL "" FORCE)
            endif()
            c_rest_resolve_package(${_pkg} "${_url}")
            target_link_libraries(${TARGET_NAME} PUBLIC ${_libs})
            target_compile_definitions(${TARGET_NAME} PUBLIC C_REST_HAS_TLS C_REST_USE_${_key})
            return()
        endif()
    endforeach()

    foreach(_native_tls IN ITEMS BEARSSL SCHANNEL GNUTLS BOTAN COMMONCRYPTO WINCRYPT)
        if(C_REST_FRAMEWORK_USE_${_native_tls})
            target_compile_definitions(${TARGET_NAME} PUBLIC C_REST_HAS_TLS C_REST_USE_${_native_tls})
            return()
        endif()
    endforeach()
endfunction()

# Apply Gzip (ZLIB) and Brotli compression dependencies to target.
function(c_rest_apply_compression TARGET_NAME)
    if(NOT C_REST_FRAMEWORK_ENABLE_RESPONSE_COMPRESSION_GZIP_BROTLI)
        return()
    endif()

    target_compile_definitions(${TARGET_NAME} PUBLIC
        C_REST_FRAMEWORK_ENABLE_RESPONSE_COMPRESSION_GZIP_BROTLI
        C_REST_FRAMEWORK_ENABLE_RESPONSE_COMPRESSION_GZIP
    )

    c_rest_resolve_package(ZLIB "" NO_MINGW_SYS)
    if(TARGET ZLIB::ZLIB)
        target_link_libraries(${TARGET_NAME} PUBLIC ZLIB::ZLIB)
    elseif(TARGET ZLIB::ZLIBSTATIC)
        target_link_libraries(${TARGET_NAME} PUBLIC ZLIB::ZLIBSTATIC)
    else()
        set(ZLIB_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
        set(ZLIB_BUILD_TESTING OFF CACHE BOOL "" FORCE)
        set(ZLIB_BUILD_SHARED OFF CACHE BOOL "" FORCE)
        set(ZLIB_BUILD_STATIC ON CACHE BOOL "" FORCE)
        set(SKIP_INSTALL_ALL ON CACHE BOOL "" FORCE)
        c_rest_fetch_dep(zlib URL "https://github.com/madler/zlib/archive/refs/heads/master.zip")
        foreach(_ztgt IN ITEMS zlibstatic zlib)
            if(TARGET ${_ztgt})
                set_target_properties(${_ztgt} PROPERTIES C_EXTENSIONS ON)
                if(MSVC AND MSVC_VERSION LESS 1600)
                    target_compile_definitions(${_ztgt} PRIVATE EWOULDBLOCK=140)
                endif()
            endif()
        endforeach()
        if(TARGET zlibstatic)
            target_link_libraries(${TARGET_NAME} PUBLIC zlibstatic)
            if(TARGET zlib)
                set_target_properties(zlib PROPERTIES EXCLUDE_FROM_ALL TRUE)
            endif()
        elseif(TARGET zlib)
            target_link_libraries(${TARGET_NAME} PUBLIC zlib)
        endif()
        target_include_directories(${TARGET_NAME} SYSTEM PUBLIC
            "$<BUILD_INTERFACE:${zlib_SOURCE_DIR};${zlib_BINARY_DIR}>")
    endif()

    # Brotli requires C99 <stdint.h> and a large static dictionary; skip on MSVC < 2010 and MS-DOS / OpenWatcom.
    if((NOT MSVC OR MSVC_VERSION GREATER_EQUAL 1600)
       AND NOT WATCOM
       AND NOT CMAKE_C_COMPILER_ID MATCHES "Watcom"
       AND NOT CMAKE_SYSTEM_NAME STREQUAL "DOS")
        target_compile_definitions(${TARGET_NAME} PUBLIC C_REST_FRAMEWORK_ENABLE_RESPONSE_COMPRESSION_BROTLI)
        _c_rest_dep_modes(_use_vcpkg _unused_sys)
        if(_use_vcpkg)
            find_package(unofficial-brotli CONFIG QUIET)
        endif()
        if(TARGET unofficial::brotli::brotlienc)
            target_link_libraries(${TARGET_NAME} PUBLIC unofficial::brotli::brotlienc)
            if(TARGET unofficial::brotli::brotlidec)
                target_link_libraries(${TARGET_NAME} PUBLIC unofficial::brotli::brotlidec)
            endif()
        else()
            set(BROTLI_DISABLE_TESTS ON CACHE BOOL "" FORCE)
            set(BROTLI_BUNDLED_MODE ON CACHE BOOL "" FORCE)
            c_rest_fetch_dep(brotli URL "https://github.com/google/brotli/archive/refs/heads/master.zip")
            if(TARGET brotli)
                set_target_properties(brotli PROPERTIES EXCLUDE_FROM_ALL TRUE)
            endif()
            if(TARGET brotlienc-static)
                target_compile_definitions(brotlienc-static PRIVATE BROTLI_ENCODER_CLEANUP_ON_OOM)
                target_link_libraries(${TARGET_NAME} PUBLIC brotlienc-static brotlidec-static brotlicommon-static)
            else()
                target_compile_definitions(brotlienc PRIVATE BROTLI_ENCODER_CLEANUP_ON_OOM)
                target_link_libraries(${TARGET_NAME} PUBLIC brotlienc brotlidec brotlicommon)
            endif()
            target_compile_definitions(${TARGET_NAME} PRIVATE C_REST_BROTLI_CLEANUP_ON_OOM=1)
            target_include_directories(${TARGET_NAME} SYSTEM PUBLIC
                "$<BUILD_INTERFACE:${brotli_SOURCE_DIR}/c/include>")
        endif()
    endif()
endfunction()

# Resolve parson JSON library and stage parson.h ahead of cdd-c's namespaced parson.h.
function(c_rest_apply_parson TARGET_NAME)
    _c_rest_dep_modes(_use_vcpkg _unused_sys)
    set(_resolved FALSE)
    set(_parson_dirs "")

    if(_use_vcpkg)
        find_package(parson CONFIG QUIET)
        if(parson_FOUND AND TARGET parson::parson)
            set(_resolved TRUE)
            get_target_property(_vcpkg_inc parson::parson INTERFACE_INCLUDE_DIRECTORIES)
            if(_vcpkg_inc)
                target_include_directories(${TARGET_NAME} BEFORE PUBLIC ${_vcpkg_inc})
                list(APPEND _parson_dirs ${_vcpkg_inc})
            endif()
            target_link_libraries(${TARGET_NAME} PUBLIC parson::parson)
        endif()
    endif()

    if(NOT _resolved AND TARGET parson)
        set(_resolved TRUE)
        target_link_libraries(${TARGET_NAME} PUBLIC parson)
        get_target_property(_tgt_inc parson INTERFACE_INCLUDE_DIRECTORIES)
        if(NOT _tgt_inc)
            get_target_property(_tgt_inc parson INCLUDE_DIRECTORIES)
        endif()
        if(_tgt_inc)
            list(APPEND _parson_dirs ${_tgt_inc})
        endif()
    endif()

    if(NOT _resolved)
        set(PARSON_BUILD_TESTING OFF CACHE BOOL "" FORCE)
        set(PARSON_INSTALL OFF CACHE BOOL "" FORCE)
        c_rest_fetch_dep(parson
            LOCAL_DIR "parson"
            MARKER "CMakeLists.txt"
            GIT_REPO "https://github.com/SamuelMarks/parson.git"
            GIT_TAG "master"
        )
        if(TARGET parson AND NOT TARGET parson::parson)
            add_library(parson::parson ALIAS parson)
        endif()
        if(TARGET parson)
            target_include_directories(parson PUBLIC "$<BUILD_INTERFACE:${parson_SOURCE_DIR}>")
            target_link_libraries(${TARGET_NAME} PUBLIC parson)
        endif()
        list(APPEND _parson_dirs "${parson_SOURCE_DIR}")
    endif()

    list(APPEND _parson_dirs "${PROJECT_SOURCE_DIR}/../parson")
    foreach(_pdir IN LISTS _parson_dirs)
        if(_pdir AND EXISTS "${_pdir}/parson.h")
            file(MAKE_DIRECTORY "${PROJECT_BINARY_DIR}/crf_parson_inc")
            file(COPY "${_pdir}/parson.h" DESTINATION "${PROJECT_BINARY_DIR}/crf_parson_inc")
            target_include_directories(${TARGET_NAME} BEFORE PUBLIC
                "$<BUILD_INTERFACE:${PROJECT_BINARY_DIR}/crf_parson_inc>")
            break()
        endif()
    endforeach()
endfunction()

# Generate cdd-c JSON symbol namespace isolation header.
function(_c_rest_write_cdd_namespace_header OUT_HEADER)
    set(_ns_pairs
        "json_array_append_boolean:cdd_dom_json_array_append_boolean"
        "json_array_append_null:cdd_dom_json_array_append_null"
        "json_array_append_number:cdd_dom_json_array_append_number"
        "json_array_append_string:cdd_dom_json_array_append_string"
        "json_array_append_value:cdd_dom_json_array_append_value"
        "json_array_clear:cdd_dom_json_array_clear"
        "json_array_get_boolean:cdd_dom_json_get_array_boolean"
        "json_array_remove:cdd_dom_json_array_remove"
        "json_array_replace_boolean:cdd_dom_json_array_replace_boolean"
        "json_array_replace_null:cdd_dom_json_array_replace_null"
        "json_array_replace_number:cdd_dom_json_array_replace_number"
        "json_array_replace_string:cdd_dom_json_array_replace_string"
        "json_array_replace_value:cdd_dom_json_array_replace_value"
        "json_free_serialized_string:cdd_dom_json_free_serialized_string"
        "json_object_clear:cdd_dom_json_object_clear"
        "json_object_dothas_value:cdd_dom_json_object_dothas_value"
        "json_object_dotremove:cdd_dom_json_object_dotremove"
        "json_object_dotset_boolean:cdd_dom_json_object_dotset_boolean"
        "json_object_dotset_null:cdd_dom_json_object_dotset_null"
        "json_object_dotset_number:cdd_dom_json_object_dotset_number"
        "json_object_dotset_string:cdd_dom_json_object_dotset_string"
        "json_object_dotset_value:cdd_dom_json_object_dotset_value"
        "json_object_get_boolean:cdd_dom_json_object_get_boolean"
        "json_object_has_value:cdd_dom_json_object_has_value"
        "json_object_has_value_of_type:cdd_dom_json_object_has_value_of_type"
        "json_object_remove:cdd_dom_json_object_remove"
        "json_object_set_boolean:cdd_dom_json_object_set_boolean"
        "json_object_set_null:cdd_dom_json_object_set_null"
        "json_object_set_number:cdd_dom_json_object_set_number"
        "json_object_set_string:cdd_dom_json_object_set_string"
        "json_object_set_value:cdd_dom_json_object_set_value"
        "json_serialize_to_file_pretty:cdd_dom_json_serialize_to_file_pretty"
        "json_set_allocation_functions:cdd_dom_json_set_allocation_functions"
        "json_validate:cdd_dom_json_validate"
        "json_value_equals:cdd_dom_json_value_equals"
        "json_value_free:cdd_dom_json_value_free"
        "json_value_get_boolean:cdd_dom_json_value_get_boolean"
        "json_value_get_type:cdd_dom_json_value_get_type"
    )
    set(_content "#ifndef CDD_JSON_NAMESPACE_H\n#define CDD_JSON_NAMESPACE_H\n")
    foreach(_pair IN LISTS _ns_pairs)
        string(REPLACE ":" ";" _kv "${_pair}")
        list(GET _kv 0 _from)
        list(GET _kv 1 _to)
        string(APPEND _content "#define ${_from} ${_to}\n")
    endforeach()
    string(APPEND _content
"#ifndef NO_DISCARD_TYPE
#if (defined(__cplusplus) && __cplusplus >= 201703L) || (defined(__STDC_VERSION__) && __STDC_VERSION__ >= 202311L)
#define NO_DISCARD_TYPE [[nodiscard]]
#elif defined(__clang__)
#define NO_DISCARD_TYPE __attribute__((warn_unused_result))
#else
#define NO_DISCARD_TYPE
#endif
#endif
#ifndef NO_DISCARD_TYPEDEF
#define NO_DISCARD_TYPEDEF
#endif
#endif
")
    file(CONFIGURE OUTPUT "${OUT_HEADER}" CONTENT "${_content}" @ONLY)
endfunction()

# Resolve direct ecosystem dependencies (c-fs, c-abstract-http, c-orm) from ../${PROJECT_NAME}
# with fallback to GitHub master.
function(c_rest_apply_ecosystem_deps TARGET_NAME)
    _c_rest_dep_modes(_unused_vcpkg _use_sys)
    if(_use_sys AND NOT WIN32 AND NOT APPLE AND NOT EMSCRIPTEN)
        find_package(CURL QUIET)
    endif()
    if(TARGET CURL::libcurl OR TARGET libcurl)
        set(CURL_FOUND TRUE CACHE BOOL "CURL already resolved" FORCE)
        set(curl_FOUND TRUE CACHE BOOL "CURL already resolved" FORCE)
        if(NOT TARGET CURL)
            add_library(CURL INTERFACE IMPORTED)
            if(TARGET CURL::libcurl)
                target_link_libraries(CURL INTERFACE CURL::libcurl)
            else()
                target_link_libraries(CURL INTERFACE libcurl)
            endif()
        endif()
    endif()

    if(C_REST_FRAMEWORK_FETCH_C_FS OR C_REST_FRAMEWORK_FETCH_CAH OR C_REST_FRAMEWORK_FETCH_C_ORM)
        set(CDD_DEPS "FETCHCONTENT")
        foreach(_inst_opt IN ITEMS
            CFS_INSTALL C_FS_INSTALL C_ORM_INSTALL C_CDD_INSTALL
            C_STR_SPAN_INSTALL C89STRINGUTILS_INSTALL C_ABSTRACT_HTTP_INSTALL)
            set(${_inst_opt} OFF CACHE BOOL "" FORCE)
        endforeach()
    endif()

    if(C_REST_FRAMEWORK_FETCH_CAH OR C_REST_FRAMEWORK_FETCH_C_ORM)
        c_rest_seed_local_fetchcontent(C89STRINGUTILS "c89stringutils" "CMakeLists.txt")
    endif()
    if(C_REST_FRAMEWORK_FETCH_C_ORM)
        foreach(_seed IN ITEMS
            "CFS:c-fs"
            "C_STR_SPAN:c-str-span"
            "C-STR-SPAN:c-str-span"
            "CDD_C:cdd-c"
            "CDD-C:cdd-c")
            string(REPLACE ":" ";" _kv "${_seed}")
            list(GET _kv 0 _key)
            list(GET _kv 1 _dir)
            c_rest_seed_local_fetchcontent("${_key}" "${_dir}" "CMakeLists.txt")
        endforeach()
    endif()

    if(C_REST_FRAMEWORK_FETCH_C_FS AND NOT TARGET cfs)
        set(CFS_BUILD_SHARED OFF CACHE BOOL "" FORCE)
        set(CFS_BUILD_STATIC ON CACHE BOOL "" FORCE)
        set(CFS_BUILD_TESTING OFF CACHE BOOL "" FORCE)
        c_rest_fetch_dep(cfs
            LOCAL_DIR "c-fs"
            MARKER "CMakeLists.txt"
            GIT_REPO "https://github.com/SamuelMarks/c-fs.git"
            GIT_TAG "master"
        )
    endif()

    if(C_REST_FRAMEWORK_FETCH_CAH)
        if(NOT TARGET c-abstract-http)
            set(C_ABSTRACT_HTTP_BUILD_TESTING OFF CACHE BOOL "" FORCE)
            c_rest_fetch_dep(c-abstract-http
                LOCAL_DIR "c-abstract-http"
                MARKER "CMakeLists.txt"
                GIT_REPO "https://github.com/SamuelMarks/c-abstract-http.git"
                GIT_TAG "master"
            )
        endif()
        if(TARGET c-abstract-http)
            if(TARGET c_rest_framework_build_flags)
                get_target_property(_apple_sdk c_rest_framework_build_flags INTERFACE_CRF_APPLE_SDK)
                if(_apple_sdk AND IS_DIRECTORY "${_apple_sdk}")
                    target_compile_options(c-abstract-http PRIVATE
                        "-iframework" "${_apple_sdk}/System/Library/Frameworks")
                endif()
            endif()
            if(EMSCRIPTEN)
                target_compile_definitions(c-abstract-http PRIVATE CDD_NO_UCONTEXT=1)
            endif()
            target_link_libraries(${TARGET_NAME} PUBLIC c-abstract-http)
            target_compile_definitions(${TARGET_NAME} PUBLIC C_REST_FRAMEWORK_USE_REAL_CAH)
        endif()
    endif()

    if(C_REST_FRAMEWORK_FETCH_C_ORM)
        set(_cdd_ns_hdr "${PROJECT_BINARY_DIR}/cdd_json_namespace.h")
        _c_rest_write_cdd_namespace_header("${_cdd_ns_hdr}")

        if(NOT TARGET c-orm)
            if(NOT C_REST_FRAMEWORK_PREFER_LOCAL_SIBLINGS)
                set(C_ORM_FORCE_FETCH_MASTER ON CACHE BOOL "" FORCE)
            endif()
            foreach(_corm_off IN ITEMS
                C_ORM_TESTING C_ORM_BUILD_TESTING C_ORM_BUILD_TESTS
                C_ORM_BUILD_EXAMPLES C_ORM_BUILD_CLI
                C_CDD_BUILD_TESTS CDD_BUILD_TESTS)
                set(${_corm_off} OFF CACHE BOOL "" FORCE)
            endforeach()
            c_rest_fetch_dep(c-orm
                LOCAL_DIR "c-orm"
                MARKER "CMakeLists.txt"
                GIT_REPO "https://github.com/SamuelMarks/c-orm.git"
                GIT_TAG "master"
            )
        endif()

        if(TARGET c-orm)
            foreach(_ns_tgt IN ITEMS c_cdd c_cdd_transform c-orm c-orm-async c-orm-cli c_orm_legacy_cdd_db)
                c_rest_force_include(${_ns_tgt} "${_cdd_ns_hdr}")
            endforeach()
            if(TARGET c_orm_legacy_cdd_db)
                set_target_properties(c_orm_legacy_cdd_db PROPERTIES EXCLUDE_FROM_ALL TRUE)
            endif()
            target_link_libraries(${TARGET_NAME} PUBLIC c-orm)
            target_compile_definitions(${TARGET_NAME} PUBLIC C_REST_FRAMEWORK_USE_REAL_C_ORM)
        endif()
    endif()

    if(C_REST_FRAMEWORK_FETCH_C_FS AND TARGET cfs)
        target_link_libraries(${TARGET_NAME} PUBLIC cfs)
    endif()

    foreach(_dep IN ITEMS c_cdd c-abstract-http cah c-orm c_str_span cfs c89stringutils parson)
        _c_rest_sanitize_dep_target(${_dep})
    endforeach()
endfunction()
