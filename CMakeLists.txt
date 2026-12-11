cmake_minimum_required(VERSION 3.15)
project(bmw_m4_app VERSION 1.0.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# =====================================================================
# VERSIONING: usa PROJECT_VERSION (default 1.0.0) o tag git
# =====================================================================
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/.git")
    execute_process(
        COMMAND git describe --tags --always --dirty
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        OUTPUT_VARIABLE GIT_VERSION
        OUTPUT_STRIP_TRAILING_WHITESPACE
        RESULT_VARIABLE GIT_RESULT
    )
    if(GIT_RESULT EQUAL 0 AND GIT_VERSION)
        string(REGEX REPLACE "^v" "" PROJECT_VERSION ${GIT_VERSION})
        message(STATUS "Versione da git tag: ${PROJECT_VERSION}")
    else()
        message(STATUS "Nessun tag git, uso versione default: ${PROJECT_VERSION}")
    endif()
else()
    message(STATUS "Nessun repo git, uso versione default: ${PROJECT_VERSION}")
endif()

# =====================================================================
# DEPENDENCY: raylib via FetchContent (portabile, scarica automaticamente)
# =====================================================================
include(FetchContent)

FetchContent_Declare(
    raylib
    GIT_REPOSITORY https://github.com/raysan5/raylib.git
    GIT_TAG        6.0
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(raylib)

# =====================================================================
# EXECUTABLE
# =====================================================================
add_executable(${PROJECT_NAME} src/main.c src/win32_error.c)

target_include_directories(${PROJECT_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${raylib_SOURCE_DIR}/src
)

target_link_libraries(${PROJECT_NAME} PRIVATE raylib)

if (WIN32)
    target_link_libraries(${PROJECT_NAME} PRIVATE opengl32 gdi32 winmm)
endif()

# =====================================================================
# COPY ASSETS: copia assets/ accanto all'eseguibile in build/
# =====================================================================
add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory
        "$<TARGET_FILE_DIR:${PROJECT_NAME}>/assets"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/assets"
        "$<TARGET_FILE_DIR:${PROJECT_NAME}>/assets"
    COMMENT "Copio assets/ nella cartella build/"
)

# =====================================================================
# INSTALL: per CPack (crea zip standalone)
# =====================================================================
install(TARGETS ${PROJECT_NAME}
    RUNTIME DESTINATION .
)
install(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/assets/
    DESTINATION assets
)
install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/README.md
    DESTINATION .
)

# =====================================================================
# CPACK: pacchetto ZIP con versione
# =====================================================================
set(CPACK_GENERATOR "ZIP")
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_PACKAGE_FILE_NAME "${PROJECT_NAME}-${PROJECT_VERSION}-${CMAKE_SYSTEM_NAME}-${CMAKE_SYSTEM_PROCESSOR}")
set(CPACK_SOURCE_IGNORE_FILES "\.git/;;\.github;;;\\.DS_Store;;;\\~$")
include(CPack)

# =====================================================================
# VERSION FILE (embed in binary)
# =====================================================================
configure_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/src/version.h.in
    ${CMAKE_CURRENT_BINARY_DIR}/version.h
    @ONLY
)
target_include_directories(${PROJECT_NAME} PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
