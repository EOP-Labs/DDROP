cmake_minimum_required(VERSION 3.20)
project(DDROP LANGUAGES CXX)
if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "Build for Windows x64")
endif()
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
include(FetchContent)
set(ASMJIT_STATIC ON CACHE BOOL "Build AsmJit into the roster DLL" FORCE)
set(ASMJIT_NO_AARCH64 ON CACHE BOOL "The roster DLL targets Windows x64")
set(ASMJIT_TEST OFF CACHE BOOL "Build only the dependency library")
set(DARKEST_ASMJIT_ARCHIVE "" CACHE FILEPATH "Optional local copy of the pinned AsmJit archive")
set(asmjit_archive https://codeload.github.com/asmjit/asmjit/tar.gz/c5e044a02494a0f01c2399940b7cd50e59880d67)
if(DARKEST_ASMJIT_ARCHIVE)
    set(asmjit_archive "${DARKEST_ASMJIT_ARCHIVE}")
endif()
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()
FetchContent_Declare(asmjit URL "${asmjit_archive}"
    URL_HASH SHA256=8d170bc40b5c8808ef3ebfa404e15b15f94c454f1ee4f25e4c8d9e2d9ac0fea2)
FetchContent_MakeAvailable(asmjit)
add_library(DDROPgame STATIC src/patch/build_profile.cpp src/text_encoding.cpp)
target_compile_features(DDROPgame PUBLIC cxx_std_20)
target_compile_definitions(DDROPgame PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(DDROPgame PUBLIC bcrypt)
add_library(DDROPgroups STATIC src/groups.cpp)
target_compile_features(DDROPgroups PUBLIC cxx_std_20)
target_compile_definitions(DDROPgroups PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(DDROPgroups PUBLIC DDROPgame)
add_library(DDROPlib SHARED
    src/patch/patch.cpp
    src/patch/install.cpp
    src/patch/game_roster.cpp
    src/patch/roster_groups.cpp
    src/patch/roster_input.cpp
    src/patch/roster_projection.cpp
    src/patch/roster_render.cpp
    src/patch/roster_drop.cpp
)
target_include_directories(DDROPlib PRIVATE src)
target_compile_features(DDROPlib PRIVATE cxx_std_20)
target_compile_definitions(DDROPlib PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(DDROPlib PRIVATE DDROPgroups comctl32 asmjit::asmjit)
add_executable(DDROP src/patch/launcher.cpp)
target_include_directories(DDROP PRIVATE src)
target_compile_features(DDROP PRIVATE cxx_std_20)
target_compile_definitions(DDROP PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(DDROP PRIVATE DDROPgame)
if(MSVC)
    target_compile_options(DDROPlib PRIVATE /W4 /utf-8)
    target_compile_options(DDROP PRIVATE /W4 /utf-8)
    target_compile_options(DDROPgame PRIVATE /W4 /utf-8)
    target_compile_options(DDROPgroups PRIVATE /W4 /utf-8)
endif()
