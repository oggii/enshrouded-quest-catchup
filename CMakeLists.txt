cmake_minimum_required(VERSION 3.28)
project(enshrouded_quest_catchup VERSION 0.0.1 LANGUAGES CXX ASM_MASM)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Static CRT: the Wine prefix of the server image needs no extra runtime.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

include(FetchContent)
set(SAFETYHOOK_FETCH_ZYDIS ON CACHE BOOL "" FORCE)
FetchContent_Declare(
    safetyhook
    GIT_REPOSITORY https://github.com/cursey/safetyhook.git
    GIT_TAG v0.7.0
)
FetchContent_MakeAvailable(safetyhook)

add_library(qcu_core STATIC src/scan.cpp src/memory.cpp src/log.cpp)
target_include_directories(qcu_core PUBLIC src)
target_compile_definitions(qcu_core PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)

# Research probe for the test server (MODLOG.md, R2-R4). Named dinput8.dll because the server
# loads it in place of the real one. Never part of a release.
add_library(probe SHARED
    probe/probe.cpp
    src/proxy.cpp
    src/proxy_stubs.asm
    src/proxy.def
)
set_target_properties(probe PROPERTIES OUTPUT_NAME dinput8 RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/probe)
target_link_libraries(probe PRIVATE qcu_core safetyhook::safetyhook)
target_compile_definitions(probe PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)
target_compile_options(probe PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/W4 /permissive->)
