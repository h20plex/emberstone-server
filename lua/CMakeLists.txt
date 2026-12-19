# Lua 5.4.7 (www.lua.org, MIT license), built into Ninecraft for server plugins
file(GLOB LUA_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/src/*.c)
list(REMOVE_ITEM LUA_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/src/lua.c ${CMAKE_CURRENT_SOURCE_DIR}/src/luac.c)
add_library(lua STATIC ${LUA_SOURCES})
if (NOT WIN32)
    target_compile_definitions(lua PRIVATE LUA_USE_POSIX)
endif()
target_include_directories(lua PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
