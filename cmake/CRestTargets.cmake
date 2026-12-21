include_guard(GLOBAL)

# Single source of truth for supported TLS, cryptography, and transport backend toggles.
function(c_rest_get_backends OUT_VAR)
    set(${OUT_VAR}
        MBEDTLS OPENSSL LIBRESSL BORINGSSL WOLFSSL S2N
        BEARSSL SCHANNEL GNUTLS BOTAN COMMONCRYPTO WINCRYPT
        LSQUIC PICOQUIC NGHTTP3 MSH3 LIBSOUP3 LIBUV LIBEVENT LIBFETCH
        PARENT_SCOPE
    )
endfunction()

# Initialize build-only INTERFACE flag targets and attach target-configuration metadata as
# INTERFACE_CRF_* properties (zero global/directory-scope variable leakage).
function(c_rest_init_build_targets)
    if(TARGET c_rest_framework_build_flags)
        return()
    endif()

    set(_is_dos FALSE)
    if(CMAKE_SYSTEM_NAME STREQUAL "DOS")
        set(_is_dos TRUE)
    endif()

    set(_is_watcom FALSE)
    set(_is_watcom_16 FALSE)
    if(WATCOM OR CMAKE_C_COMPILER_ID MATCHES "Watcom")
        set(_is_watcom TRUE)
        get_filename_component(_ow_cc "${CMAKE_C_COMPILER}" NAME)
        if(_ow_cc MATCHES "^wcl(\\.exe)?$"
           OR CMAKE_SYSTEM_PROCESSOR MATCHES "^(I86|i86|8086|i286)$"
           OR (DEFINED CMAKE_SIZEOF_VOID_P AND CMAKE_SIZEOF_VOID_P EQUAL 2))
            set(_is_watcom_16 TRUE)
        endif()
    endif()

    set(_is_msvc FALSE)
    set(_is_gnu_like FALSE)
    if(MSVC AND NOT CMAKE_C_COMPILER_FRONTEND_VARIANT STREQUAL "GNU")
        set(_is_msvc TRUE)
    elseif(CMAKE_C_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$"
           OR CMAKE_C_COMPILER_FRONTEND_VARIANT STREQUAL "GNU")
        set(_is_gnu_like TRUE)
    endif()

    # Isolate coverage instrumentation strictly to project targets (never fetched dependencies).
    set(_cov_enabled FALSE)
    if(C_REST_FRAMEWORK_COVERAGE)
        set(_cov_enabled TRUE)
    endif()
    foreach(_cov_var IN ITEMS
        CMAKE_C_FLAGS CMAKE_C_FLAGS_DEBUG CMAKE_C_FLAGS_RELEASE
        CMAKE_C_FLAGS_RELWITHDEBINFO CMAKE_C_FLAGS_MINSIZEREL
        CMAKE_EXE_LINKER_FLAGS CMAKE_EXE_LINKER_FLAGS_DEBUG
        CMAKE_SHARED_LINKER_FLAGS CMAKE_SHARED_LINKER_FLAGS_DEBUG)
        if(DEFINED ${_cov_var} AND ${_cov_var} MATCHES "--coverage|-fprofile-arcs|-ftest-coverage")
            set(_cov_enabled TRUE)
            if(PROJECT_IS_TOP_LEVEL)
                string(REGEX REPLACE "(--coverage|-fprofile-arcs|-ftest-coverage)" "" _cleaned "${${_cov_var}}")
                set(${_cov_var} "${_cleaned}" PARENT_SCOPE)
            endif()
        endif()
    endforeach()

    if(_cov_enabled AND _is_gnu_like)
        add_library(c_rest_framework_coverage_flags INTERFACE)
        target_compile_options(c_rest_framework_coverage_flags INTERFACE "$<BUILD_INTERFACE:--coverage>")
        target_link_options(c_rest_framework_coverage_flags INTERFACE "$<BUILD_INTERFACE:--coverage>")
    endif()

    set(_enable_pic FALSE)
    if(NOT WIN32 AND NOT CYGWIN AND NOT MINGW AND NOT _is_dos AND NOT _is_watcom)
        set(_enable_pic TRUE)
    endif()

    # Work around CMake GenerateExportHeader checking only CMAKE_CXX_COMPILER_ID for Watcom in C-only builds.
    if(_is_watcom)
        set(COMPILER_HAS_HIDDEN_VISIBILITY 0 CACHE INTERNAL "")
        set(COMPILER_HAS_HIDDEN_INLINE_VISIBILITY 0 CACHE INTERNAL "")
        set(COMPILER_HAS_DEPRECATED 0 CACHE INTERNAL "")
        set(COMPILER_HAS_DEPRECATED_ATTR 0 CACHE INTERNAL "")
    endif()

    # Normalize 16-bit DOS OpenWatcom memory model (-ml without -zc) and compact Debug flags across subprojects.
    if(PROJECT_IS_TOP_LEVEL AND _is_dos AND _is_watcom_16)
        set(_ow_cf "${CMAKE_C_FLAGS}")
        string(REGEX REPLACE "(^| )-m[smch]( |$)" "\\1-ml\\2" _ow_cf "${_ow_cf}")
        if(NOT _ow_cf MATCHES "(^| )-m[lh]( |$)")
            string(APPEND _ow_cf " -ml")
        endif()
        string(REGEX REPLACE "(^| )-zc( |$)" " " _ow_cf "${_ow_cf}")
        set(CMAKE_C_FLAGS "${_ow_cf}" PARENT_SCOPE)

        set(_ow_cfd "${CMAKE_C_FLAGS_DEBUG}")
        string(REPLACE "-d2" "-d0" _ow_cfd "${_ow_cfd}")
        string(REPLACE "-od" "-os" _ow_cfd "${_ow_cfd}")
        set(CMAKE_C_FLAGS_DEBUG "${_ow_cfd}" PARENT_SCOPE)

        string(REPLACE "debug all" "" _ow_lfd "${CMAKE_EXE_LINKER_FLAGS_DEBUG}")
        set(CMAKE_EXE_LINKER_FLAGS_DEBUG "${_ow_lfd}" PARENT_SCOPE)
    endif()

    # MSVC CRT linkage, debug info format, and runtime checks (MSVC 2005 through MSVC 2026).
    set(_msvc_runtime "")
    set(_msvc_dbg_fmt "")
    set(_msvc_rtc_active FALSE)
    set(_msvc_rtc_flag "")
    set(_msvc_rtc_prop "__DEFAULT__")
    set(_has_cmp0184 FALSE)
    if(POLICY CMP0184)
        set(_has_cmp0184 TRUE)
    endif()

    if(MSVC)
        string(TOUPPER "${C_REST_FRAMEWORK_CRT_LINKAGE}" _crt_upper)
        if(_crt_upper STREQUAL "STATIC" OR _crt_upper STREQUAL "MT")
            set(_msvc_runtime "MultiThreaded$<$<CONFIG:Debug>:Debug>")
        else()
            set(_msvc_runtime "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
        endif()

        if(DEFINED CMAKE_MSVC_DEBUG_INFORMATION_FORMAT AND NOT "${CMAKE_MSVC_DEBUG_INFORMATION_FORMAT}" STREQUAL "")
            set(_msvc_dbg_fmt "${CMAKE_MSVC_DEBUG_INFORMATION_FORMAT}")
        elseif(POLICY CMP0141)
            set(_msvc_dbg_fmt "$<$<CONFIG:Debug,RelWithDebInfo>:Embedded>")
        elseif(PROJECT_IS_TOP_LEVEL)
            foreach(_dbg_var IN ITEMS CMAKE_C_FLAGS_DEBUG CMAKE_C_FLAGS_RELWITHDEBINFO)
                if(DEFINED ${_dbg_var})
                    string(REGEX REPLACE "[/-]Zi" "/Z7" _dbg_clean "${${_dbg_var}}")
                    set(${_dbg_var} "${_dbg_clean}" PARENT_SCOPE)
                endif()
            endforeach()
        endif()

        if(CMAKE_CROSSCOMPILING)
            set(CMAKE_INCLUDE_SYSTEM_FLAG_C "-I" PARENT_SCOPE)
        endif()
    endif()

    if(_is_msvc AND NOT "${C_REST_FRAMEWORK_MSVC_RTC}" STREQUAL "" AND NOT "${C_REST_FRAMEWORK_MSVC_RTC}" STREQUAL "OFF")
        set(_msvc_rtc_active TRUE)
        set(C_REST_FRAMEWORK_LTO OFF CACHE BOOL "Enable Link-Time Optimization (IPO)" FORCE)
        string(REGEX REPLACE "^[/-]?RTC" "" _rtc_suffix "${C_REST_FRAMEWORK_MSVC_RTC}")
        set(_msvc_rtc_flag "/RTC${_rtc_suffix}")
        if(_rtc_suffix MATCHES "^(1|su|us)$")
            set(_msvc_rtc_prop "StackFrameErrorCheck;UninitializedVariable")
        elseif(_rtc_suffix STREQUAL "s")
            set(_msvc_rtc_prop "StackFrameErrorCheck")
        elseif(_rtc_suffix STREQUAL "u")
            set(_msvc_rtc_prop "UninitializedVariable")
        elseif(_rtc_suffix STREQUAL "c")
            set(_msvc_rtc_prop "PossibleDataLoss")
        endif()

        if(PROJECT_IS_TOP_LEVEL)
            foreach(_flag_var IN ITEMS
                CMAKE_C_FLAGS CMAKE_C_FLAGS_DEBUG CMAKE_C_FLAGS_RELEASE
                CMAKE_C_FLAGS_MINSIZEREL CMAKE_C_FLAGS_RELWITHDEBINFO)
                if(DEFINED ${_flag_var})
                    set(_fval "${${_flag_var}}")
                    if(NOT _has_cmp0184)
                        string(REGEX REPLACE "[/-]RTC[1suc]+" "" _fval "${_fval}")
                    endif()
                    string(REGEX REPLACE "[/-]O[12x]" "/Od" _fval "${_fval}")
                    set(${_flag_var} "${_fval}" PARENT_SCOPE)
                endif()
            endforeach()
        endif()
    endif()

    # Target-scoped LTO / IPO detection (never global CMAKE_INTERPROCEDURAL_OPTIMIZATION).
    set(_ipo_active FALSE)
    set(_use_lld FALSE)
    if(C_REST_FRAMEWORK_LTO
       AND NOT _msvc_rtc_active
       AND NOT CMAKE_CROSSCOMPILING_EMULATOR MATCHES "wine"
       AND NOT _is_dos
       AND NOT _is_watcom
       AND NOT (APPLE AND CMAKE_C_COMPILER_ID STREQUAL "GNU"))
        if(CMAKE_C_COMPILER_ID STREQUAL "Clang" AND NOT APPLE AND NOT MSVC AND NOT WIN32)
            find_program(_lld_prog NAMES ld.lld lld)
            mark_as_advanced(_lld_prog)
            if(_lld_prog)
                set(_use_lld TRUE)
            endif()
        endif()
        include(CheckIPOSupported)
        if(_use_lld)
            string(APPEND CMAKE_EXE_LINKER_FLAGS " -fuse-ld=lld")
            string(APPEND CMAKE_SHARED_LINKER_FLAGS " -fuse-ld=lld")
        endif()
        check_ipo_supported(RESULT _ipo_active LANGUAGES C)
        if(_ipo_active AND CMAKE_C_COMPILER_ID STREQUAL "GNU")
            if(CMAKE_C_COMPILER_AR AND EXISTS "${CMAKE_C_COMPILER_AR}")
                set(CMAKE_AR "${CMAKE_C_COMPILER_AR}" PARENT_SCOPE)
            endif()
            if(CMAKE_C_COMPILER_RANLIB AND EXISTS "${CMAKE_C_COMPILER_RANLIB}")
                set(CMAKE_RANLIB "${CMAKE_C_COMPILER_RANLIB}" PARENT_SCOPE)
            endif()
        endif()
        if(_ipo_active AND _is_msvc)
            if(_has_cmp0184)
                set(_msvc_rtc_prop "")
            elseif(PROJECT_IS_TOP_LEVEL)
                foreach(_flag_var IN ITEMS
                    CMAKE_C_FLAGS CMAKE_C_FLAGS_DEBUG CMAKE_C_FLAGS_RELEASE
                    CMAKE_C_FLAGS_MINSIZEREL CMAKE_C_FLAGS_RELWITHDEBINFO)
                    if(DEFINED ${_flag_var})
                        string(REGEX REPLACE "[/-]RTC[1suc]+" "" _fval "${${_flag_var}}")
                        set(${_flag_var} "${_fval}" PARENT_SCOPE)
                    endif()
                endforeach()
            endif()
        endif()
    endif()
    set(CMAKE_INTERPROCEDURAL_OPTIMIZATION FALSE PARENT_SCOPE)

    # Build-only INTERFACE target carrying strict C89 and warning flags (zero global add_compile_options).
    add_library(c_rest_framework_build_flags INTERFACE)

    if(APPLE)
        target_compile_definitions(c_rest_framework_build_flags INTERFACE "$<BUILD_INTERFACE:_DARWIN_C_SOURCE>")
    endif()

    set(_apple_sdk "")
    if(APPLE AND CMAKE_C_COMPILER_ID MATCHES "^(GNU|Clang)$")
        if(CMAKE_OSX_SYSROOT AND IS_DIRECTORY "${CMAKE_OSX_SYSROOT}")
            set(_apple_sdk "${CMAKE_OSX_SYSROOT}")
        else()
            execute_process(
                COMMAND xcrun --show-sdk-path
                OUTPUT_VARIABLE _apple_sdk
                OUTPUT_STRIP_TRAILING_WHITESPACE
                ERROR_QUIET
            )
        endif()
        if(_apple_sdk AND IS_DIRECTORY "${_apple_sdk}")
            target_compile_options(c_rest_framework_build_flags INTERFACE
                "$<BUILD_INTERFACE:-iframework;${_apple_sdk}/System/Library/Frameworks>")
        endif()
        if(CMAKE_OSX_DEPLOYMENT_TARGET)
            target_compile_options(c_rest_framework_build_flags INTERFACE
                "$<BUILD_INTERFACE:-mmacosx-version-min=${CMAKE_OSX_DEPLOYMENT_TARGET}>")
            target_link_options(c_rest_framework_build_flags INTERFACE
                "$<BUILD_INTERFACE:-mmacosx-version-min=${CMAKE_OSX_DEPLOYMENT_TARGET}>")
        endif()
    endif()

    set(_dos_stack "")
    if(_is_msvc)
        target_compile_options(c_rest_framework_build_flags INTERFACE "$<BUILD_INTERFACE:/W4;/WX>")
        if(NOT DEFINED MSVC_VERSION OR MSVC_VERSION GREATER_EQUAL 1910)
            target_compile_options(c_rest_framework_build_flags INTERFACE "$<BUILD_INTERFACE:/permissive->")
        endif()
        if(MSVC_VERSION GREATER_EQUAL 1800
           AND NOT CMAKE_CROSSCOMPILING_EMULATOR MATCHES "wine"
           AND NOT "${_msvc_dbg_fmt}" MATCHES "Embedded")
            target_compile_options(c_rest_framework_build_flags INTERFACE "$<BUILD_INTERFACE:/FS>")
        endif()
        if(CMAKE_CROSSCOMPILING_EMULATOR MATCHES "wine")
            target_link_options(c_rest_framework_build_flags INTERFACE "$<BUILD_INTERFACE:/MANIFEST:NO>")
        endif()
        if(_msvc_rtc_active)
            target_compile_options(c_rest_framework_build_flags INTERFACE "$<BUILD_INTERFACE:/Od>")
            if(NOT _has_cmp0184 OR "${_msvc_rtc_prop}" STREQUAL "__DEFAULT__")
                target_compile_options(c_rest_framework_build_flags INTERFACE "$<BUILD_INTERFACE:${_msvc_rtc_flag}>")
            endif()
        endif()
    elseif(_is_watcom)
        target_compile_options(c_rest_framework_build_flags INTERFACE "$<BUILD_INTERFACE:-wx;-we>")
        target_compile_definitions(c_rest_framework_build_flags INTERFACE "$<BUILD_INTERFACE:__inline__=__inline>")
        if(_is_dos)
            if(_is_watcom_16)
                target_compile_options(c_rest_framework_build_flags INTERFACE
                    "$<BUILD_INTERFACE:-ml;-os;-d0;-zm;-zt=128>")
                set(_dos_stack "16384")
            else()
                set(_dos_stack "65536")
            endif()
        endif()
    elseif(_is_gnu_like)
        include(CheckCCompilerFlag)
        include(CMakePushCheckState)
        target_compile_options(c_rest_framework_build_flags INTERFACE
            "$<BUILD_INTERFACE:-ansi;-pedantic;-pedantic-errors;-Wall;-Wextra;-Werror;-Wformat=2;-Wformat-security;-Wshadow;-Wwrite-strings;-Wstrict-prototypes;-Wmissing-prototypes;-Wmissing-declarations;-Wdeclaration-after-statement;-Wpointer-arith;-Wold-style-definition;-Wredundant-decls;-Wnested-externs;-Wvla;-Winit-self;-Wundef;-Wcast-align;-Wfloat-equal>")

        cmake_push_check_state()
        set(CMAKE_REQUIRED_FLAGS "-Werror")
        foreach(_extra_flag IN ITEMS
            "-Wunused-result"
            "-Wdocumentation"
            "-Wimplicit-int-enum-cast"
            "-Wassign-enum"
            "-Wnull-dereference"
            "-Wcomma"
            "-Wlogical-op"
            "-Wduplicated-cond"
            "-Wduplicated-branches"
            "-Wjump-misses-init"
            "-Wendif-labels"
            "-Wtrampolines")
            string(MAKE_C_IDENTIFIER "CRF_HAS${_extra_flag}" _flag_var)
            check_c_compiler_flag("${_extra_flag}" ${_flag_var})
            if(${_flag_var})
                target_compile_options(c_rest_framework_build_flags INTERFACE "$<BUILD_INTERFACE:${_extra_flag}>")
            endif()
        endforeach()
        cmake_pop_check_state()

        if(_ipo_active AND _use_lld)
            target_link_options(c_rest_framework_build_flags INTERFACE "$<BUILD_INTERFACE:-fuse-ld=lld>")
        endif()
        if(C_REST_FRAMEWORK_USE_ASAN)
            target_compile_options(c_rest_framework_build_flags INTERFACE "$<BUILD_INTERFACE:-fsanitize=address;-fno-omit-frame-pointer>")
            target_link_options(c_rest_framework_build_flags INTERFACE "$<BUILD_INTERFACE:-fsanitize=address>")
        endif()
        if(C_REST_FRAMEWORK_USE_TSAN)
            target_compile_options(c_rest_framework_build_flags INTERFACE "$<BUILD_INTERFACE:-fsanitize=thread>")
            target_link_options(c_rest_framework_build_flags INTERFACE "$<BUILD_INTERFACE:-fsanitize=thread>")
        endif()
    endif()

    set(_top_bin_dir "")
    if(PROJECT_IS_TOP_LEVEL)
        set(_top_bin_dir "${PROJECT_BINARY_DIR}")
    endif()

    set_target_properties(c_rest_framework_build_flags PROPERTIES
        INTERFACE_CRF_PIC "${_enable_pic}"
        INTERFACE_CRF_IPO "${_ipo_active}"
        INTERFACE_CRF_MSVC_RUNTIME "${_msvc_runtime}"
        INTERFACE_CRF_MSVC_DEBUG_FMT "${_msvc_dbg_fmt}"
        INTERFACE_CRF_HAS_CMP0184 "${_has_cmp0184}"
        INTERFACE_CRF_MSVC_RTC_PROP "${_msvc_rtc_prop}"
        INTERFACE_CRF_APPLE_SDK "${_apple_sdk}"
        INTERFACE_CRF_DOS_STACK "${_dos_stack}"
        INTERFACE_CRF_TOP_BIN_DIR "${_top_bin_dir}"
    )
endfunction()

# Configure a project target with target-scoped flags, C89 standard, CRT/debug/RTC properties, LTO, and output dirs.
function(c_rest_configure_target TARGET_NAME)
    if(NOT TARGET "${TARGET_NAME}")
        return()
    endif()
    cmake_parse_arguments(_CFG "COVERAGE" "" "" ${ARGN})
    get_target_property(_tgt_type "${TARGET_NAME}" TYPE)
    if(_tgt_type STREQUAL "INTERFACE_LIBRARY")
        return()
    endif()

    target_link_libraries(${TARGET_NAME} PRIVATE "$<BUILD_INTERFACE:c_rest_framework_build_flags>")

    if("c_std_90" IN_LIST CMAKE_C_COMPILE_FEATURES
       AND NOT MSVC AND NOT WATCOM AND NOT CMAKE_C_COMPILER_ID MATCHES "Watcom")
        set_target_properties(${TARGET_NAME} PROPERTIES
            C_STANDARD 90
            C_STANDARD_REQUIRED ON
            C_EXTENSIONS ON
        )
    endif()

    if(MSVC)
        get_target_property(_msvc_rt c_rest_framework_build_flags INTERFACE_CRF_MSVC_RUNTIME)
        if(_msvc_rt)
            set_property(TARGET ${TARGET_NAME} PROPERTY MSVC_RUNTIME_LIBRARY "${_msvc_rt}")
        endif()
        get_target_property(_msvc_dbg c_rest_framework_build_flags INTERFACE_CRF_MSVC_DEBUG_FMT)
        if(POLICY CMP0141 AND _msvc_dbg)
            set_property(TARGET ${TARGET_NAME} PROPERTY MSVC_DEBUG_INFORMATION_FORMAT "${_msvc_dbg}")
        endif()
        get_target_property(_has_cmp0184 c_rest_framework_build_flags INTERFACE_CRF_HAS_CMP0184)
        get_target_property(_rtc_prop c_rest_framework_build_flags INTERFACE_CRF_MSVC_RTC_PROP)
        if(_has_cmp0184 AND NOT "${_rtc_prop}" STREQUAL "__DEFAULT__")
            set_property(TARGET ${TARGET_NAME} PROPERTY MSVC_RUNTIME_CHECKS "${_rtc_prop}")
        endif()
    endif()

    get_target_property(_pic c_rest_framework_build_flags INTERFACE_CRF_PIC)
    if(_pic AND _tgt_type MATCHES "LIBRARY$")
        set_property(TARGET ${TARGET_NAME} PROPERTY POSITION_INDEPENDENT_CODE ON)
    endif()

    get_target_property(_ipo c_rest_framework_build_flags INTERFACE_CRF_IPO)
    if(_ipo)
        set_property(TARGET ${TARGET_NAME} PROPERTY INTERPROCEDURAL_OPTIMIZATION TRUE)
    endif()

    get_target_property(_dos_stack c_rest_framework_build_flags INTERFACE_CRF_DOS_STACK)
    if(_dos_stack AND _tgt_type STREQUAL "EXECUTABLE")
        target_link_options(${TARGET_NAME} PRIVATE "SHELL:option eliminate")
        if(NOT CMAKE_EXE_LINKER_FLAGS MATCHES "stack=")
            target_link_options(${TARGET_NAME} PRIVATE "SHELL:option stack=${_dos_stack}")
        endif()
    endif()

    if(_CFG_COVERAGE AND TARGET c_rest_framework_coverage_flags)
        target_link_libraries(${TARGET_NAME} PRIVATE "$<BUILD_INTERFACE:c_rest_framework_coverage_flags>")
        if(_tgt_type MATCHES "LIBRARY$")
            target_link_options(${TARGET_NAME} PUBLIC "$<BUILD_INTERFACE:--coverage>")
        endif()
    endif()

    get_target_property(_out_root c_rest_framework_build_flags INTERFACE_CRF_TOP_BIN_DIR)
    if(NOT _out_root AND PROJECT_IS_TOP_LEVEL)
        set(_out_root "${PROJECT_BINARY_DIR}")
    endif()
    if(_out_root)
        set_target_properties(${TARGET_NAME} PROPERTIES
            RUNTIME_OUTPUT_DIRECTORY "${_out_root}/bin"
            LIBRARY_OUTPUT_DIRECTORY "${_out_root}/lib"
            ARCHIVE_OUTPUT_DIRECTORY "${_out_root}/lib"
        )
    endif()
endfunction()

# Force-include a header on a compiled target across MSVC (/FI), OpenWatcom (-fi=), and GCC/Clang (-include).
function(c_rest_force_include TARGET_NAME HEADER_PATH)
    if(NOT TARGET "${TARGET_NAME}")
        return()
    endif()
    get_target_property(_tgt_alias "${TARGET_NAME}" ALIASED_TARGET)
    get_target_property(_tgt_type "${TARGET_NAME}" TYPE)
    if(_tgt_alias OR _tgt_type STREQUAL "INTERFACE_LIBRARY")
        return()
    endif()
    if(MSVC AND NOT CMAKE_C_COMPILER_FRONTEND_VARIANT STREQUAL "GNU")
        target_compile_options(${TARGET_NAME} PRIVATE "/FI${HEADER_PATH}")
    elseif(WATCOM OR CMAKE_C_COMPILER_ID MATCHES "Watcom")
        target_compile_options(${TARGET_NAME} PRIVATE "-fi=${HEADER_PATH}")
    else()
        target_compile_options(${TARGET_NAME} PRIVATE -include "${HEADER_PATH}")
    endif()
endfunction()

# Copy shared runtime DLLs next to an executable target on Windows / Cygwin.
function(c_rest_copy_runtime_dlls TARGET_NAME)
    if(NOT (WIN32 OR CYGWIN))
        return()
    endif()
    foreach(_dep IN ITEMS c-rest-framework cfs c89stringutils c-abstract-http c-orm c_cdd c_str_span ${ARGN})
        if(TARGET ${_dep})
            get_target_property(_dep_type ${_dep} TYPE)
            if(_dep_type STREQUAL "SHARED_LIBRARY")
                add_custom_command(TARGET ${TARGET_NAME} POST_BUILD
                    COMMAND ${CMAKE_COMMAND} -E copy_if_different
                        "$<TARGET_FILE:${_dep}>"
                        "$<TARGET_FILE_DIR:${TARGET_NAME}>"
                )
            endif()
        endif()
    endforeach()
endfunction()

# DRY helper for example executables.
function(c_rest_add_example TARGET_NAME)
    cmake_parse_arguments(_EX "" "" "SOURCES;LIBS" ${ARGN})
    if(NOT _EX_SOURCES)
        set(_EX_SOURCES ${_EX_UNPARSED_ARGUMENTS})
    endif()
    if(NOT _EX_LIBS)
        set(_EX_LIBS c-rest-framework)
    endif()
    add_executable(${TARGET_NAME} ${_EX_SOURCES})
    target_link_libraries(${TARGET_NAME} PRIVATE ${_EX_LIBS})
    c_rest_configure_target(${TARGET_NAME})
    c_rest_copy_runtime_dlls(${TARGET_NAME})
    if(CMAKE_CROSSCOMPILING_EMULATOR MATCHES "wine")
        set_target_properties(${TARGET_NAME} PROPERTIES EXCLUDE_FROM_ALL TRUE)
    endif()
endfunction()

# DRY helper for test executables (supports direct main() sources or auto-generated greatest.h SUITE runners).
function(c_rest_add_test TARGET_NAME)
    cmake_parse_arguments(_TST "" "SUITE;TEST_NAME;TIMEOUT;PTHREAD_POOL_SIZE" "SOURCES;LIBS;INCLUDES;EXTRA_DLLS" ${ARGN})

    set(_srcs ${_TST_SOURCES})
    if(_TST_SUITE)
        set(_runner "${CMAKE_CURRENT_BINARY_DIR}/runner_${TARGET_NAME}.c")
        file(CONFIGURE OUTPUT "${_runner}" CONTENT
"/* clang-format off */
#include <greatest.h>
/* clang-format on */
SUITE_EXTERN(${_TST_SUITE});
GREATEST_MAIN_DEFS();
int main(int argc, char **argv) {
  GREATEST_MAIN_BEGIN();
  RUN_SUITE(${_TST_SUITE});
  GREATEST_MAIN_END();
}
" @ONLY)
        list(APPEND _srcs "${_runner}")
    endif()

    if(NOT _TST_LIBS)
        set(_TST_LIBS c-rest-framework)
    endif()
    if(NOT _TST_TEST_NAME)
        set(_TST_TEST_NAME "${TARGET_NAME}")
    endif()

    add_executable(${TARGET_NAME} ${_srcs})
    if(_TST_INCLUDES)
        target_include_directories(${TARGET_NAME} PRIVATE ${_TST_INCLUDES})
    endif()
    target_link_libraries(${TARGET_NAME} PRIVATE ${_TST_LIBS} c_rest_greatest)
    c_rest_configure_target(${TARGET_NAME} COVERAGE)
    c_rest_copy_runtime_dlls(${TARGET_NAME} ${_TST_EXTRA_DLLS})

    if(EMSCRIPTEN)
        target_link_options(${TARGET_NAME} PRIVATE
            "-sALLOW_MEMORY_GROWTH=1"
            "-sSTACK_SIZE=1048576"
            "-sEXIT_RUNTIME=1"
        )
        if(_TST_PTHREAD_POOL_SIZE)
            target_link_options(${TARGET_NAME} PRIVATE "-sPTHREAD_POOL_SIZE=${_TST_PTHREAD_POOL_SIZE}")
        endif()
    endif()

    add_test(NAME ${_TST_TEST_NAME} COMMAND ${TARGET_NAME})
    if(_TST_TIMEOUT)
        set_tests_properties(${_TST_TEST_NAME} PROPERTIES TIMEOUT ${_TST_TIMEOUT})
    endif()
endfunction()
