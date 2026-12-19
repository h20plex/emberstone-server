/*
    World generators written in Lua (a Lua plugin's server.generator(name, file)).

    New chunks are made on the game's background thread, so a generator runs there, in a Lua state
    of its own: only the generator file, with math, string, table and utf8, and no server functions.
    The file defines

        function generate(chunk, cx, cz, seed, options)
            chunk:set(x, y, z, id [, meta])     -- x, z 0..15 inside the chunk, y 0..127
            chunk:get(x, y, z)                  -- id, meta
            chunk:fill(id, meta, y_from, y_to)  -- whole layers
        end

    and it may use random(seed) for numbers that come out the same every time for the same seed.
    A world made with it keeps "class=lua:<name>" in worlds/<folder>/generator.txt (generate.c).
*/
#include "server.h"
#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>
#include <pthread.h>
#include <unistd.h>
#include <time.h>

#define MAX_GENS   32
#define N_IDS      32768
#define N_DATA     16384
#define LIMIT      200000000   /* instructions per chunk: a generator stuck in a loop is stopped */

typedef struct {
    char name[64];
    char path[700];
    lua_State *L;       /* made on the chunk thread when first needed */
    int broken;         /* its file failed: chunks stay empty, said once */
} gen_t;

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static gen_t gens[MAX_GENS];
static int n_gens = 0;
static int plugins_started = 0;   /* the Lua plugins have registered theirs at least once */

/* ---- the main thread: plugins register and forget their generators ---- */

void lua_gen_register(const char *name, const char *path) {
    int i;
    pthread_mutex_lock(&lock);
    for (i = 0; i < n_gens && strcmp(gens[i].name, name); i++) {}
    if (i == n_gens && n_gens < MAX_GENS) memset(&gens[n_gens++], 0, sizeof(gens[0]));   /* a new one */
    if (i < n_gens) {
        if (gens[i].L) lua_close(gens[i].L);   /* registered again: its file may have changed */
        memset(&gens[i], 0, sizeof(gens[i]));
        snprintf(gens[i].name, sizeof(gens[i].name), "%s", name);
        snprintf(gens[i].path, sizeof(gens[i].path), "%s", path);
    }
    pthread_mutex_unlock(&lock);
}

/* the plugins stopped (or reload): every generator goes, until they register again */
void lua_gen_clear(void) {
    int i;
    pthread_mutex_lock(&lock);
    for (i = 0; i < n_gens; i++) if (gens[i].L) lua_close(gens[i].L);
    memset(gens, 0, sizeof(gens));   /* no closed state left behind */
    n_gens = 0;
    pthread_mutex_unlock(&lock);
}

void lua_gen_started(void) { plugins_started = 1; }

/* ---- the chunk ---- */

typedef struct { unsigned char *ids, *data; } chunk_t;

static int idx(lua_State *l, int first) {
    lua_Integer x = luaL_checkinteger(l, first), y = luaL_checkinteger(l, first + 1), z = luaL_checkinteger(l, first + 2);
    if (x < 0 || x > 15 || z < 0 || z > 15 || y < 0 || y > 127) return -1;
    return (int)(x << 11 | z << 7 | y);
}

static void put(chunk_t *c, int i, int id, int meta) {
    c->ids[i] = (unsigned char)id;
    if (i & 1) c->data[i >> 1] = (unsigned char)((c->data[i >> 1] & 0x0f) | ((meta & 15) << 4));
    else c->data[i >> 1] = (unsigned char)((c->data[i >> 1] & 0xf0) | (meta & 15));
}

static int c_set(lua_State *l) {
    chunk_t *c = luaL_checkudata(l, 1, "nc.chunk");
    int i = idx(l, 2);
    lua_Integer id = luaL_checkinteger(l, 5), meta = luaL_optinteger(l, 6, 0);
    if (!c->ids) return luaL_error(l, "this chunk is finished");
    if (i >= 0 && id >= 0 && id < 256) put(c, i, (int)id, (int)meta);
    return 0;
}

static int c_get(lua_State *l) {
    chunk_t *c = luaL_checkudata(l, 1, "nc.chunk");
    int i = idx(l, 2);
    if (!c->ids) return luaL_error(l, "this chunk is finished");
    if (i < 0) { lua_pushinteger(l, 0); lua_pushinteger(l, 0); return 2; }
    lua_pushinteger(l, c->ids[i]);
    lua_pushinteger(l, (i & 1) ? c->data[i >> 1] >> 4 : c->data[i >> 1] & 15);
    return 2;
}

/* fill(id, meta, y_from, y_to): whole layers */
static int c_fill(lua_State *l) {
    chunk_t *c = luaL_checkudata(l, 1, "nc.chunk");
    lua_Integer id = luaL_checkinteger(l, 2), meta = luaL_optinteger(l, 3, 0);
    lua_Integer y0 = luaL_optinteger(l, 4, 0), y1 = luaL_optinteger(l, 5, y0);
    int x, z, y;
    if (!c->ids) return luaL_error(l, "this chunk is finished");
    if (id < 0 || id > 255) return 0;
    if (y0 < 0) y0 = 0;
    if (y1 > 127) y1 = 127;
    for (x = 0; x < 16; x++)
        for (z = 0; z < 16; z++)
            for (y = (int)y0; y <= (int)y1; y++) put(c, x << 11 | z << 7 | y, (int)id, (int)meta);
    return 0;
}

/* ---- random(seed): the same numbers for the same seed (xorshift) ---- */

static int r_next(lua_State *l) {
    lua_Integer *s = luaL_checkudata(l, 1, "nc.random");
    unsigned long long x = (unsigned long long)*s;
    x ^= x << 13; x ^= x >> 7; x ^= x << 17;
    *s = (lua_Integer)x;
    if (lua_gettop(l) >= 3) {   /* r:next(a, b): a whole number from a to b */
        lua_Integer a = luaL_checkinteger(l, 2), b = luaL_checkinteger(l, 3);
        if (b < a) return luaL_error(l, "random: b < a");
        lua_pushinteger(l, a + (lua_Integer)(x % (unsigned long long)(b - a + 1)));
    } else if (lua_gettop(l) == 2) {   /* r:next(n): 1 to n */
        lua_Integer n = luaL_checkinteger(l, 2);
        if (n < 1) return luaL_error(l, "random: n < 1");
        lua_pushinteger(l, 1 + (lua_Integer)(x % (unsigned long long)n));
    } else {   /* 0 <= r < 1 */
        lua_pushnumber(l, (lua_Number)(x >> 11) / 9007199254740992.0);
    }
    return 1;
}

static int r_new(lua_State *l) {
    lua_Integer seed = luaL_optinteger(l, 1, 0);
    lua_Integer *s = lua_newuserdatauv(l, sizeof(lua_Integer), 0);
    *s = seed ? seed : 0x2545F4914F6CDD1DLL;
    *s ^= (lua_Integer)0x9E3779B97F4A7C15ULL;
    luaL_setmetatable(l, "nc.random");
    return 1;
}

static void stop_hook(lua_State *l, lua_Debug *ar) { luaL_error(l, "took too long, stopped"); }

static void report(gen_t *g, const char *what) {
    log_err("[generator %s] %s", g->name, what);
}

static lua_State *gen_open(gen_t *g) {
    static const luaL_Reg chunk_m[] = {{"set", c_set}, {"get", c_get}, {"fill", c_fill}, {NULL, NULL}};
    static const luaL_Reg libs[] = {{LUA_GNAME, luaopen_base}, {LUA_MATHLIBNAME, luaopen_math}, {LUA_STRLIBNAME, luaopen_string},
                                    {LUA_TABLIBNAME, luaopen_table}, {LUA_UTF8LIBNAME, luaopen_utf8}, {NULL, NULL}};
    static const char *gone[] = {"dofile", "loadfile", "load", "require", "collectgarbage", NULL};
    lua_State *L = luaL_newstate();
    const luaL_Reg *lib;
    int i;
    if (!L) return NULL;
    for (lib = libs; lib->func; lib++) { luaL_requiref(L, lib->name, lib->func, 1); lua_pop(L, 1); }
    for (i = 0; gone[i]; i++) { lua_pushnil(L); lua_setglobal(L, gone[i]); }
    luaL_newmetatable(L, "nc.chunk");
    lua_newtable(L);
    luaL_setfuncs(L, chunk_m, 0);
    lua_setfield(L, -2, "__index");
    lua_pop(L, 1);
    luaL_newmetatable(L, "nc.random");
    lua_newtable(L);
    lua_pushcfunction(L, r_next);
    lua_setfield(L, -2, "next");
    lua_setfield(L, -2, "__index");
    lua_pop(L, 1);
    lua_pushcfunction(L, r_new);
    lua_setglobal(L, "random");
    lua_sethook(L, stop_hook, LUA_MASKCOUNT, LIMIT);
    if (luaL_loadfilex(L, g->path, "t") != LUA_OK || lua_pcall(L, 0, 0, 0) != LUA_OK) {
        report(g, lua_tostring(L, -1));
        lua_close(L);
        return NULL;
    }
    lua_sethook(L, NULL, 0, 0);
    lua_getglobal(L, "generate");
    if (!lua_isfunction(L, -1)) {
        report(g, "its file has no function generate(chunk, cx, cz, seed, options)");
        lua_close(L);
        return NULL;
    }
    lua_pop(L, 1);
    return L;
}

/* 1 made, 0 it failed (the chunk stays empty), -1 no generator by that name (yet) */
int lua_gen_chunk(const char *name, int seed, const char *options, int cx, int cz, unsigned char *ids, unsigned char *data) {
    gen_t *g = NULL;
    chunk_t *c;
    int i, ok = 0;
    for (i = 0; i < 100 && !plugins_started; i++) usleep(100000);   /* at start-up: the plugins may not be loaded yet */
    pthread_mutex_lock(&lock);
    for (i = 0; i < n_gens; i++) if (!strcmp(gens[i].name, name)) g = &gens[i];
    if (!g) { pthread_mutex_unlock(&lock); return -1; }
    if (g->broken) { pthread_mutex_unlock(&lock); return 0; }
    if (!g->L && !(g->L = gen_open(g))) { g->broken = 1; pthread_mutex_unlock(&lock); return 0; }
    memset(ids, 0, N_IDS);
    memset(data, 0, N_DATA);
    lua_getglobal(g->L, "generate");
    c = lua_newuserdatauv(g->L, sizeof(chunk_t), 0);
    c->ids = ids;
    c->data = data;
    luaL_setmetatable(g->L, "nc.chunk");
    lua_pushinteger(g->L, cx);
    lua_pushinteger(g->L, cz);
    lua_pushinteger(g->L, seed);
    lua_pushstring(g->L, options ? options : "");
    lua_sethook(g->L, stop_hook, LUA_MASKCOUNT, LIMIT);
    if (lua_pcall(g->L, 5, 0, 0) != LUA_OK) {
        char why[400];
        snprintf(why, sizeof(why), "chunk %d, %d: %s", cx, cz, lua_tostring(g->L, -1));
        report(g, why);
        lua_pop(g->L, 1);
    } else {
        ok = 1;
    }
    lua_sethook(g->L, NULL, 0, 0);
    c->ids = c->data = NULL;   /* a generator that kept the chunk can't write after this */
    pthread_mutex_unlock(&lock);
    return ok;
}
