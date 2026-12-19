include_guard(GLOBAL)

# Pre-project() hook: locate MSVC lib.exe and link.exe when running cl.exe under Wine.
function(c_rest_wine_msvc_pre_project)
    if(NOT (CMAKE_CROSSCOMPILING_EMULATOR MATCHES "wine" AND CMAKE_C_COMPILER MATCHES "cl"))
        return()
    endif()

    set(_wine_hints
        "${MSVC_WINE_PATH}/bin/x64"
        "$ENV{MSVC_WINE_PATH}/bin/x64"
        "$ENV{HOME}/my_msvc/bin/x64"
        "$ENV{HOME}/my_msvc/opt/msvc/bin/x64"
        "/opt/msvc/bin/x64"
    )
    find_program(_crf_msvc_lib NAMES lib.exe lib HINTS ${_wine_hints})
    find_program(_crf_msvc_link NAMES link.exe link HINTS ${_wine_hints})

    if(_crf_msvc_lib)
        set(CMAKE_AR "${_crf_msvc_lib}" CACHE FILEPATH "Archiver" FORCE)
    else()
        set(CMAKE_AR "lib.exe" CACHE FILEPATH "Archiver" FORCE)
    endif()
    if(_crf_msvc_link)
        set(CMAKE_LINKER "${_crf_msvc_link}" CACHE FILEPATH "Linker" FORCE)
    else()
        set(CMAKE_LINKER "link.exe" CACHE FILEPATH "Linker" FORCE)
    endif()
endfunction()

# Post-project() hook: configure compile/archive/link retry wrappers and pre-seed try_compile checks under Wine.
function(c_rest_wine_msvc_post_project)
    if(NOT (MSVC AND CMAKE_CROSSCOMPILING_EMULATOR MATCHES "wine"))
        return()
    endif()

    set(_retry_sh "${PROJECT_BINARY_DIR}/crf_wine_retry.sh")
    file(WRITE "${_retry_sh}"
"#!/bin/sh
TARGET=\"$1\"
shift
rm -f \"$TARGET\"
\"$@\" && test -s \"$TARGET\" && exit 0
rm -f \"$TARGET\"
sleep 1
\"$@\" && test -s \"$TARGET\" && exit 0
rm -f \"$TARGET\"
sleep 2
\"$@\" && test -s \"$TARGET\" && exit 0
rm -f \"$TARGET\"
sleep 4
\"$@\" && test -s \"$TARGET\"
")

    string(REPLACE "/FS" "" _compile_obj "${CMAKE_C_COMPILE_OBJECT}")
    if(NOT _compile_obj MATCHES "crf_wine_retry\\.sh")
        set(_compile_obj "/bin/sh \"${_retry_sh}\" <OBJECT> ${_compile_obj}")
    endif()
    set(CMAKE_C_COMPILE_OBJECT "${_compile_obj}" PARENT_SCOPE)

    set(_ar_rule "${CMAKE_C_CREATE_STATIC_LIBRARY}")
    if(_ar_rule AND NOT _ar_rule MATCHES "crf_wine_retry\\.sh")
        string(REPLACE "<CMAKE_AR>" "/bin/sh \"${_retry_sh}\" <TARGET> <CMAKE_AR>" _ar_rule "${_ar_rule}")
        set(CMAKE_C_CREATE_STATIC_LIBRARY "${_ar_rule}" PARENT_SCOPE)
    endif()

    set(_dll_rule "${CMAKE_C_CREATE_SHARED_LIBRARY}")
    if(_dll_rule AND NOT _dll_rule MATCHES "crf_wine_retry\\.sh")
        string(REPLACE "<CMAKE_COMMAND> -E vs_link_dll" "/bin/sh \"${_retry_sh}\" <TARGET> <CMAKE_COMMAND> -E vs_link_dll" _dll_rule "${_dll_rule}")
        set(CMAKE_C_CREATE_SHARED_LIBRARY "${_dll_rule}" PARENT_SCOPE)
    endif()

    set(_exe_rule "${CMAKE_C_LINK_EXECUTABLE}")
    if(_exe_rule AND NOT _exe_rule MATCHES "crf_wine_retry\\.sh")
        string(REPLACE "<CMAKE_COMMAND> -E vs_link_exe" "/bin/sh \"${_retry_sh}\" <TARGET> <CMAKE_COMMAND> -E vs_link_exe" _exe_rule "${_exe_rule}")
        set(CMAKE_C_LINK_EXECUTABLE "${_exe_rule}" PARENT_SCOPE)
    endif()

    foreach(_var_true IN ITEMS
        CMAKE_C_ABI_COMPILED CMAKE_CXX_ABI_COMPILED
        HAVE_SIZEOF_LONG_LONG HAVE_SIZEOF___INT64 Threads_FOUND)
        set(${_var_true} TRUE CACHE INTERNAL "")
    endforeach()
    set(HAVE_OFF64_T FALSE CACHE INTERNAL "")
    set(OFF64_T "" CACHE INTERNAL "")
    set(SIZEOF_LONG_LONG 8 CACHE INTERNAL "")
    set(SIZEOF___INT64 8 CACHE INTERNAL "")

    foreach(_var_one IN ITEMS
        COMPILER_HAS_DEPRECATED HAVE_SYS_TYPES_H HAVE_STDINT_H
        HAVE_STDDEF_H HAVE_STDARG_H CMAKE_USE_WIN32_THREADS_INIT)
        set(${_var_one} 1 CACHE INTERNAL "")
    endforeach()
    foreach(_var_zero IN ITEMS
        COMPILER_HAS_DEPRECATED_ATTR HAVE_FSEEKO HAVE_UNISTD_H
        HAVE___ATTR__VIS_HIDDEN HAVE_LIB_M
        CMAKE_HAVE_LIBC_PTHREAD CMAKE_HAVE_PTHREADS_CREATE CMAKE_HAVE_PTHREAD_CREATE)
        set(${_var_zero} 0 CACHE INTERNAL "")
    endforeach()

    # Pre-seed c89stringutils probes only under Wine on UCRT MSVC (>= 2015 / 1900),
    # never on legacy MSVC 2005 (1400) where C99 snprintf/va_copy/%zu do not exist.
    if(MSVC_VERSION GREATER_EQUAL 1900)
        foreach(_c89_on IN ITEMS
            PRINTF_ZU PRINTF_LLD PRINTF_I64D PRINTF_IU VSNPRINTF_NULL VA_COPY
            SAL ERRNO_T RSIZE_T WCHAR_H STRNCPY_S STRCPY_S STRNCAT_S STRCAT_S
            STRNLEN STRNLEN_S MEMCPY_S TMPFILE_S FOPEN_S FREOPEN_S VSSCANF
            VSSCANF_S VFSCANF VFSCANF_S WCSCPY WCSNCPY WCSCPY_S WCSNCPY_S
            VSWPRINTF VSWPRINTF_S SWPRINTF SWPRINTF_S SPRINTF_S VSNPRINTF
            _VSNPRINTF VSNPRINTF_S _VSNPRINTF_S _SNPRINTF_S _SNPRINTF
            VFPRINTF_S FPRINTF_S _VSCPRINTF SNPRINTF _STRNICMP _STRICMP
            STRERROR_S LONG_LONG ___INT64)
            set(C89STRINGUTILS_HAVE_${_c89_on} 1 CACHE INTERNAL "")
        endforeach()
        foreach(_c89_off IN ITEMS
            __VA_COPY ATTR_FORMAT ATTR_NONNULL TYPEOF STRINGS_H SYS_PARAM_H
            STRLCPY STRLCAT SET_CONSTRAINT_HANDLER_S REALLOCARRAY SNPRINTF_S
            STRNCASECMP STRCASECMP STRNSTR STRCASESTR VASPRINTF ASPRINTF STRERROR_R)
            set(C89STRINGUTILS_HAVE_${_c89_off} 0 CACHE INTERNAL "")
        endforeach()
    endif()
endfunction()
