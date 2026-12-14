set(CMAKE_SYSTEM_NAME DOS)
if(NOT DEFINED CMAKE_SYSTEM_PROCESSOR OR "${CMAKE_SYSTEM_PROCESSOR}" STREQUAL "")
    set(CMAKE_SYSTEM_PROCESSOR i386)
endif()

set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

if(DEFINED ENV{DJDIR} AND NOT "$ENV{DJDIR}" STREQUAL "")
    file(TO_CMAKE_PATH "$ENV{DJDIR}" _djgpp_root)
else()
    set(_djgpp_root "/usr/local/djgpp")
endif()

set(CMAKE_C_COMPILER i586-pc-msdosdjgpp-gcc)
set(CMAKE_CXX_COMPILER i586-pc-msdosdjgpp-g++)
set(CMAKE_AR i586-pc-msdosdjgpp-ar)
set(CMAKE_RANLIB i586-pc-msdosdjgpp-ranlib)

set(CMAKE_FIND_ROOT_PATH "${_djgpp_root}")
if(DEFINED ENV{WATT_ROOT} AND NOT "$ENV{WATT_ROOT}" STREQUAL "")
    file(TO_CMAKE_PATH "$ENV{WATT_ROOT}" _djgpp_watt)
    list(APPEND CMAKE_FIND_ROOT_PATH "${_djgpp_watt}")
    unset(_djgpp_watt)
endif()
unset(_djgpp_root)

set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
