cmake_minimum_required(VERSION 3.5)
project(emberstone-server-all C)

# Emberstone Server source release: just the server and what it is built from (no game client, no game files).
#   Linux (32-bit x86): cmake -B build -DCMAKE_TOOLCHAIN_FILE=cmake/i686_toolchain.cmake -DEMBERSTONE_RELEASE=ON && cmake --build build --target emberstone-server
#   Windows (from Linux, MinGW-w64): cmake -B build-win -DCMAKE_TOOLCHAIN_FILE=cmake/mingw32_toolchain.cmake -DEMBERSTONE_RELEASE=ON && cmake --build build-win --target emberstone-server
include_directories(${PROJECT_SOURCE_DIR}/stb)
add_subdirectory(zlib)
add_subdirectory(ancmp)
add_subdirectory(lua)
add_subdirectory(server)
