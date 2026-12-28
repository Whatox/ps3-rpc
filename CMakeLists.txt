cmake_minimum_required(VERSION 3.16)
project(PS3DiscordRPC LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

add_executable(PS3DiscordRPC WIN32
    src/main.cpp
    src/utf8_util.cpp
    src/discord_ipc.cpp
    src/ps3_client.cpp
    src/config.cpp
    src/app_icon.rc
)

target_include_directories(PS3DiscordRPC PRIVATE src)
target_compile_definitions(PS3DiscordRPC PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)

if(MINGW)
    target_compile_options(PS3DiscordRPC PRIVATE -Wall -Wextra -O2)
    target_link_options(PS3DiscordRPC PRIVATE -static -static-libgcc -static-libstdc++ -mwindows -municode)
elseif(MSVC)
    target_compile_options(PS3DiscordRPC PRIVATE /W4 /O2 /utf-8)
endif()

target_link_libraries(PS3DiscordRPC PRIVATE
    winhttp
    comctl32
    shell32
    gdi32
    gdiplus
    dwmapi
    uxtheme
    user32
    advapi32
    ole32
)

add_executable(ps3_rpc_tests
    tests/test_ps3_rpc.cpp
    src/utf8_util.cpp
    src/ps3_client.cpp
)

target_include_directories(ps3_rpc_tests PRIVATE src)
target_compile_definitions(ps3_rpc_tests PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
if(MINGW)
    target_compile_options(ps3_rpc_tests PRIVATE -Wall -Wextra -O2)
    target_link_options(ps3_rpc_tests PRIVATE -static -static-libgcc -static-libstdc++)
endif()
target_link_libraries(ps3_rpc_tests PRIVATE winhttp)
