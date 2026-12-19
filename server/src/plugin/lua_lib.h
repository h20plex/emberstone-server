#ifndef NC_LUA_LIB_H
#define NC_LUA_LIB_H
#include <lua.h>

void lua_lib_set_home(const char *home);
/* adds hashing, random bytes and file functions to the table on top of the stack */
void lua_lib_add(lua_State *l);

#endif
