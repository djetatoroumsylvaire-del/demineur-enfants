cmake_minimum_required(VERSION 3.16)
project(Demineur VERSION 1.0.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

if(MSVC)
    add_compile_options(/W3 /utf-8)
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# Verification memoire (Linux / macOS) : cmake -B build -DDEMINEUR_SANITIZE=ON
option(DEMINEUR_SANITIZE "Compiler avec AddressSanitizer et UBSan" OFF)
if(DEMINEUR_SANITIZE AND NOT MSVC)
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer -g)
    add_link_options(-fsanitize=address,undefined)
endif()

# --- Noyau : logique du jeu et scores (sans SDL) --------------------------------
add_library(demineur_core STATIC src/board.c src/scores.c)
target_include_directories(demineur_core PUBLIC src)

# --- Application ----------------------------------------------------------------
find_package(SDL3 REQUIRED)
add_executable(Demineur src/main.c src/render.c src/font.c src/audio.c)
target_link_libraries(Demineur PRIVATE demineur_core SDL3::SDL3)
if(NOT MSVC)
    target_link_libraries(Demineur PRIVATE m)
endif()

# Les images sont chargees au demarrage depuis le dossier assets, copie a cote de l'executable.
add_custom_command(TARGET Demineur POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/assets $<TARGET_FILE_DIR:Demineur>/assets)

# Copier SDL3.dll a cote de l'executable (Windows)
if(WIN32)
    add_custom_command(TARGET Demineur POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:SDL3::SDL3> $<TARGET_FILE_DIR:Demineur>)
endif()

# --- Tests ------------------------------------------------------------------------
include(CTest)
if(BUILD_TESTING AND EXISTS ${CMAKE_SOURCE_DIR}/tests/test_board.c)
    add_executable(test_board tests/test_board.c)
    target_link_libraries(test_board PRIVATE demineur_core)
    add_test(NAME logique COMMAND test_board)
endif()
