cmake_minimum_required(VERSION 3.15)
project(blackhole C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# Percorso dove hai messo raylib
set(RAYLIB_ROOT "C:/librerie/raylib")

add_executable(${PROJECT_NAME} src/main.c)


# Header
target_include_directories(${PROJECT_NAME} PRIVATE ${RAYLIB_ROOT}/include)

# Libreria (scegli quella che hai nella cartella lib)
# Di solito con i binari MinGW di raylib è una di queste due:
target_link_libraries(${PROJECT_NAME} 
    ${RAYLIB_ROOT}/lib/libraylib.a          # ← prova prima questa
    # oppure:
    # ${RAYLIB_ROOT}/lib/libraylib.dll.a    # ← se la prima non esiste
)

# Librerie di sistema Windows
if (WIN32)
    target_link_libraries(${PROJECT_NAME} opengl32 gdi32 winmm)
endif()