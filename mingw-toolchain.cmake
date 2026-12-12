# MinGW toolchain for Windows
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_C_COMPILER gcc)
set(CMAKE_CXX_COMPILER g++)
set(CMAKE_RC_COMPILER windres)

# Usa il primo make disponibile
find_program(CMAKE_MAKE_PROGRAM NAMES make mingw32-make ninja)
if(NOT CMAKE_MAKE_PROGRAM)
    message(FATAL_ERROR "nmake/gmake/ninja not found")
endif()
message(STATUS "Using make: ${CMAKE_MAKE_PROGRAM}")