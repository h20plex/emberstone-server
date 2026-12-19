cmake_minimum_required(VERSION 3.1)
project(emberstone-server C)

# Emberstone Server: standalone server software for Minecraft PE 0.11.1.
# Runs Mojang's libminecraftpe.so with no window, graphics or game client.
# Shares only Ninecraft's Android-compatibility helpers, never its client.
set(NC ${CMAKE_CURRENT_SOURCE_DIR}/../ninecraft)

file(GLOB_RECURSE SERVER_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/*.c)
set(NC_SHARED
    ${NC}/src/android/android_alloc.c
    ${NC}/src/android/android_string.c
    ${NC}/src/android/android_vector.c
    ${NC}/src/patch/patch_address.c)

# the Lua plugin system is built into the program
find_package(PythonInterp 3 REQUIRED)
add_custom_command(
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/plugin_bootstrap_lua.h
    COMMAND ${PYTHON_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/embed_lua.py
            ${CMAKE_CURRENT_SOURCE_DIR}/src/plugin/plugin_bootstrap.lua
            ${CMAKE_CURRENT_BINARY_DIR}/plugin_bootstrap_lua.h
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/plugin/plugin_bootstrap.lua ${CMAKE_CURRENT_SOURCE_DIR}/tools/embed_lua.py)

add_custom_command(
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/plugin_formats_lua.h
    COMMAND ${PYTHON_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/embed_lua.py
            ${CMAKE_CURRENT_SOURCE_DIR}/src/plugin/plugin_formats.lua
            ${CMAKE_CURRENT_BINARY_DIR}/plugin_formats_lua.h plugin_formats_lua
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/plugin/plugin_formats.lua ${CMAKE_CURRENT_SOURCE_DIR}/tools/embed_lua.py)

add_executable(emberstone-server ${SERVER_SOURCES} ${NC_SHARED} ${CMAKE_CURRENT_BINARY_DIR}/plugin_bootstrap_lua.h
               ${CMAKE_CURRENT_BINARY_DIR}/plugin_formats_lua.h)
target_include_directories(emberstone-server PRIVATE src src/plugin src/engine ${CMAKE_CURRENT_BINARY_DIR} ${NC}/include ${CMAKE_CURRENT_SOURCE_DIR}/../stb)
target_compile_options(emberstone-server PRIVATE -Wall -Wno-unused-parameter)
# PocketMine plugin support: the PHP half lives in php/ (copied next to the program)
option(EMBERSTONE_RELEASE "a build to share: php/ only next to the program, no paths of this computer inside" OFF)
if (NOT EMBERSTONE_RELEASE)
    target_compile_definitions(emberstone-server PRIVATE NC_PHP_SRC="${CMAKE_CURRENT_SOURCE_DIR}/php")
endif()
target_link_libraries(emberstone-server ancmp zlibstatic lua m pthread ${CMAKE_DL_LIBS})
if (WIN32)
    target_link_libraries(emberstone-server ws2_32 iphlpapi psapi -static)   # one .exe with no extra DLLs
    target_compile_options(emberstone-server PRIVATE -fpcc-struct-return)   # structs come back the way the game does it (see GAME_ABI)
endif()
