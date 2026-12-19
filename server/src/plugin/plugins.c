#include "plugins.h"
#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <time.h>
#include <dirent.h>
#include <sys/stat.h>
#include "../utils/compat.h"
#include "lua_lib.h"
#include "plugin_bootstrap_lua.h"   /* made from plugin_bootstrap.lua at build time */
#include "plugin_formats_lua.h"     /* and plugin_formats.lua (json, yaml, base64) */

/*
    Lua plugins for Emberstone Server.

    <home>/plugins/<name>.lua or <home>/plugins/<name>/main.lua
    saved data: <home>/plugins/<name>/data.lua (its data folder, like PocketMine)

    The plugin system itself is plugin_bootstrap.lua (embedded); this file
    gives it the server functions ("H") and passes events to it ("D").
*/

static lua_State *L = NULL;
static int d_ref = LUA_NOREF;
static const plugin_host_t *host = NULL;
static char home_dir[512];

/* ---------------- helpers ---------------- */

/* exact (case-insensitive) name -> player, or NULL */
static void *exact_player(const char *name) {
    void *p = host->find(name);
    if (p && !strcasecmp(host->name(p), name)) return p;
    return NULL;
}

static void *arg_player(lua_State *l) {
    return exact_player(luaL_checkstring(l, 1));
}

static void data_path(char *out, size_t size, const char *name) {
    snprintf(out, size, "%s/plugins/%s/data.lua", home_dir, name);
}

static int safe_name(const char *s) {
    if (!*s) return 0;
    for (; *s; s++) if (!isalnum((unsigned char)*s) && *s != '_' && *s != '-') return 0;
    return 1;
}

/* ---------------- H: functions the plugin system may call ---------------- */

static int h_log(lua_State *l) { host->log(luaL_checkstring(l, 1)); return 0; }
static int h_broadcast(lua_State *l) { host->broadcast(luaL_checkstring(l, 1)); return 0; }

static int h_find(lua_State *l) {
    void *p = host->find(luaL_checkstring(l, 1));
    if (p) lua_pushstring(l, host->name(p)); else lua_pushnil(l);
    return 1;
}

static int h_players(lua_State *l) {
    int i, n = host->count();
    lua_createtable(l, n, 0);
    for (i = 0; i < n; i++) {
        void *p = host->at(i);
        if (!p) continue;
        lua_pushstring(l, host->name(p));
        lua_rawseti(l, -2, (lua_Integer)lua_rawlen(l, -2) + 1);
    }
    return 1;
}

static int h_pos(lua_State *l) {
    void *p = arg_player(l);
    float pos[3];
    if (!p || !host->pos(p, pos)) { lua_pushnil(l); return 1; }
    lua_pushnumber(l, pos[0]);
    lua_pushnumber(l, pos[1]);
    lua_pushnumber(l, pos[2]);
    return 3;
}

static int h_msg(lua_State *l) {
    void *p = arg_player(l);
    if (p) host->msg(p, luaL_checkstring(l, 2));
    lua_pushboolean(l, p != NULL);
    return 1;
}

static int h_tp(lua_State *l) {
    void *p = arg_player(l);
    float x = (float)luaL_checknumber(l, 2), y = (float)luaL_checknumber(l, 3), z = (float)luaL_checknumber(l, 4);
    lua_pushboolean(l, p && host->tp(p, x, y, z));
    return 1;
}

static int h_give(lua_State *l) {
    void *p = arg_player(l);
    const char *item = luaL_checkstring(l, 2);
    lua_Integer n = luaL_optinteger(l, 3, 1);
    if (n < 1) n = 1;
    if (n > 64 * 36) n = 64 * 36;
    lua_pushboolean(l, p && host->give(p, item, (int)n));
    return 1;
}

static int h_kick(lua_State *l) {
    void *p = arg_player(l);
    if (p) host->kick(p, luaL_optstring(l, 2, "Kicked"));
    lua_pushboolean(l, p != NULL);
    return 1;
}

static int h_is_op(lua_State *l) {
    void *p = arg_player(l);
    lua_pushboolean(l, p && host->is_op(p));
    return 1;
}

static int h_mode(lua_State *l) {
    void *p = arg_player(l);
    if (!p) { lua_pushnil(l); return 1; }
    lua_pushstring(l, host->mode(p) ? "creative" : "survival");
    return 1;
}

static int h_set_mode(lua_State *l) {
    void *p = arg_player(l);
    const char *m = luaL_checkstring(l, 2);
    int creative;
    if (!strcasecmp(m, "creative") || !strcmp(m, "1") || !strcasecmp(m, "c")) creative = 1;
    else if (!strcasecmp(m, "survival") || !strcmp(m, "0") || !strcasecmp(m, "s")) creative = 0;
    else return luaL_error(l, "game mode must be 'creative' or 'survival'");
    lua_pushboolean(l, p && host->set_mode(p, creative));
    return 1;
}

static int h_time(lua_State *l) { lua_pushinteger(l, host->get_time()); return 1; }
static int h_set_time(lua_State *l) { host->set_time((long)luaL_checkinteger(l, 1)); return 0; }

static int h_now_ms(lua_State *l) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    lua_pushnumber(l, (lua_Number)ts.tv_sec * 1000.0 + (lua_Number)ts.tv_nsec / 1e6);
    return 1;
}

static int h_read_data(lua_State *l) {
    const char *name = luaL_checkstring(l, 1);
    char path[700];
    FILE *f;
    long size;
    char *buf;
    if (!safe_name(name)) { lua_pushnil(l); return 1; }
    data_path(path, sizeof(path), name);
    f = fopen(path, "rb");
    if (!f) { lua_pushnil(l); return 1; }
    fseek(f, 0, SEEK_END);
    size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size < 0 || size > 16 * 1024 * 1024) { fclose(f); lua_pushnil(l); return 1; }
    buf = malloc((size_t)size + 1);
    if (!buf) { fclose(f); lua_pushnil(l); return 1; }
    size = (long)fread(buf, 1, (size_t)size, f);
    fclose(f);
    lua_pushlstring(l, buf, (size_t)size);
    free(buf);
    return 1;
}

static int h_write_data(lua_State *l) {
    const char *name = luaL_checkstring(l, 1);
    size_t len;
    const char *text = luaL_checklstring(l, 2, &len);
    char dir[600], path[700], tmp[720];
    FILE *f;
    if (!safe_name(name)) return 0;
    snprintf(dir, sizeof(dir), "%s/plugins", home_dir);
    mkdir(dir, 0755);
    snprintf(dir, sizeof(dir), "%s/plugins/%s", home_dir, name);
    mkdir(dir, 0755);
    data_path(path, sizeof(path), name);
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    f = fopen(tmp, "wb");
    if (!f) return 0;
    fwrite(text, 1, len, f);
    if (fclose(f) == 0) rename(tmp, path);   /* never leave a half-written file */
    return 0;
}

/* the engine's actions and questions (the ones PocketMine plugins use: pocketmine.c), for the plugin system */
void engine_act(int n, const char **f);
void engine_ask(int n, const char **f, char *out, size_t size);

static int fields_from(lua_State *l, const char **f, int max) {
    int i, n = lua_gettop(l);
    if (n + 1 > max) n = max - 1;
    f[0] = "L";
    for (i = 1; i <= n; i++) f[i] = luaL_tolstring(l, i, NULL);   /* pushes each; they live until we return */
    return n + 1;
}
static int h_act(lua_State *l) {
    const char *f[24];
    int n = fields_from(l, f, 24);
    engine_act(n, f);
    return 0;
}
/* the answer as several values (an empty answer: none) */
static int h_ask(lua_State *l) {
    static char out[65536];
    const char *f[24];
    int n = fields_from(l, f, 24), k = 0;
    char *s, *o, *start;
    engine_ask(n, f, out, sizeof(out));
    lua_settop(l, 0);
    if (!out[0]) return 0;
    start = o = out;
    for (s = out;; s++) {
        if (*s == '\\' && s[1]) { s++; *o++ = *s == 't' ? '\t' : *s == 'n' ? '\n' : *s; continue; }
        if (*s == '\t' || !*s) {
            int end = !*s;
            luaL_checkstack(l, 1, "answer too long");
            lua_pushlstring(l, start, (size_t)(o - start));
            k++;
            if (end) break;
            start = o = s + 1;
            continue;
        }
        *o++ = *s;
    }
    return k;
}

/* which events Lua plugins listen to ("move", "respawn", "packet" are only made when someone does) */
static char listening[32][16];
static int n_listening = 0;
static int h_listen(lua_State *l) {
    const char *e = luaL_checkstring(l, 1);
    int i;
    for (i = 0; i < n_listening; i++) if (!strcmp(listening[i], e)) return 0;
    if (n_listening < 32) snprintf(listening[n_listening++], sizeof(listening[0]), "%s", e);
    return 0;
}

void lua_gen_register(const char *name, const char *path);
void lua_gen_clear(void);
void lua_gen_started(void);
/* gen_register(name, absolute path of the generator file) */
static int h_gen_register(lua_State *l) {
    const char *name = luaL_checkstring(l, 1), *path = luaL_checkstring(l, 2);
    char plugins_dir[600];
    snprintf(plugins_dir, sizeof(plugins_dir), "%s/plugins/", home_dir);
    if (strncmp(path, plugins_dir, strlen(plugins_dir)) || strstr(path, "..")) return luaL_error(l, "a generator file must be inside plugins/");
    lua_gen_register(name, path);
    return 0;
}

static const luaL_Reg host_funcs[] = {
    {"gen_register", h_gen_register},
    {"act", h_act}, {"ask", h_ask}, {"listen", h_listen},
    {"log", h_log}, {"broadcast", h_broadcast}, {"find", h_find}, {"players", h_players},
    {"pos", h_pos}, {"msg", h_msg}, {"tp", h_tp}, {"give", h_give}, {"kick", h_kick},
    {"is_op", h_is_op}, {"mode", h_mode}, {"set_mode", h_set_mode},
    {"time", h_time}, {"set_time", h_set_time}, {"now_ms", h_now_ms},
    {"read_data", h_read_data}, {"write_data", h_write_data},
    {NULL, NULL}
};

/* ---------------- calling into D ---------------- */

/* pushes D[fname]; returns 0 if missing */
static int push_d(const char *fname) {
    if (!L || d_ref == LUA_NOREF) return 0;
    lua_rawgeti(L, LUA_REGISTRYINDEX, d_ref);
    lua_getfield(L, -1, fname);
    lua_remove(L, -2);
    if (!lua_isfunction(L, -1)) { lua_pop(L, 1); return 0; }
    return 1;
}

static int call_d(int nargs, int nresults) {
    if (lua_pcall(L, nargs, nresults, 0) != LUA_OK) {
        char msg[300];
        snprintf(msg, sizeof(msg), "[plugins] internal error: %s", lua_tostring(L, -1));
        host->log(msg);
        lua_pop(L, 1);
        return 0;
    }
    return 1;
}

/* ---------------- finding plugins ---------------- */

typedef struct { char name[64]; char path[600]; } plugin_file_t;

static int cmp_files(const void *a, const void *b) {
    return strcasecmp(((const plugin_file_t *)a)->name, ((const plugin_file_t *)b)->name);
}

static int find_plugins(plugin_file_t *out, int max) {
    char dir[560], path[600];
    DIR *d;
    struct dirent *e;
    struct stat st;
    int n = 0;
    snprintf(dir, sizeof(dir), "%s/plugins", home_dir);
    mkdir(dir, 0755);
    d = opendir(dir);
    if (!d) return 0;
    while ((e = readdir(d)) && n < max) {
        size_t len = strlen(e->d_name);
        if (e->d_name[0] == '.' || !strcmp(e->d_name, "data")) continue;
        snprintf(path, sizeof(path), "%s/%s", dir, e->d_name);
        if (stat(path, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {   /* a folder with main.lua or a plugin.yml (the plugin system reads it: PHP ones are left alone) */
            char probe[700];
            int has_main, has_yml;
            snprintf(probe, sizeof(probe), "%s/main.lua", path);
            has_main = stat(probe, &st) == 0;
            snprintf(probe, sizeof(probe), "%s/plugin.yml", path);
            has_yml = stat(probe, &st) == 0;
            if ((!has_main && !has_yml) || len >= sizeof(out[n].name)) continue;
            snprintf(out[n].path, sizeof(out[n].path), "%s/", path);
            snprintf(out[n].name, sizeof(out[n].name), "%s", e->d_name);
            n++;
            continue;
        } else if (len > 4 && !strcmp(e->d_name + len - 4, ".lua") && len - 4 < sizeof(out[n].name)) {
            memcpy(out[n].name, e->d_name, len - 4);
            out[n].name[len - 4] = '\0';
            snprintf(out[n].path, sizeof(out[n].path), "%s", path);
        } else {
            continue;
        }
        if (!safe_name(out[n].name)) {
            char msg[200];
            snprintf(msg, sizeof(msg), "Skipped plugin '%s': use only letters, digits, - and _ in names", out[n].name);
            host->log(msg);
            continue;
        }
        n++;
    }
    closedir(d);
    qsort(out, (size_t)n, sizeof(out[0]), cmp_files);
    return n;
}

/* ---------------- public ---------------- */

static void lua_start(const plugin_host_t *h, const char *home) {
    static plugin_file_t files[256];
    int n, i;
    if (h) host = h;
    if (home) snprintf(home_dir, sizeof(home_dir), "%s", home);
    if (!host || L) return;

    L = luaL_newstate();
    if (!L) { host->log("[plugins] could not start Lua"); return; }
    luaL_openlibs(L);

    if (luaL_loadbufferx(L, plugin_bootstrap_lua, strlen(plugin_bootstrap_lua), "=plugin_system", "t") != LUA_OK) {
        host->log(lua_tostring(L, -1));
        lua_close(L);
        L = NULL;
        return;
    }
    luaL_newlib(L, host_funcs);
    lua_lib_set_home(home_dir);
    lua_lib_add(L);
    lua_getglobal(L, "debug");
    if (luaL_loadbufferx(L, plugin_formats_lua, strlen(plugin_formats_lua), "=plugin_formats", "t") != LUA_OK ||
        lua_pcall(L, 0, 1, 0) != LUA_OK) {
        host->log(lua_tostring(L, -1));
        lua_close(L);
        L = NULL;
        return;
    }
    if (lua_pcall(L, 3, 1, 0) != LUA_OK || !lua_istable(L, -1)) {
        host->log(lua_tostring(L, -1));
        lua_close(L);
        L = NULL;
        return;
    }
    d_ref = luaL_ref(L, LUA_REGISTRYINDEX);

    /* plugins run in their own sandbox; also hide these from the system globals */
    lua_pushnil(L); lua_setglobal(L, "debug");
    lua_pushnil(L); lua_setglobal(L, "io");
    lua_pushnil(L); lua_setglobal(L, "package");
    lua_pushnil(L); lua_setglobal(L, "require");
    lua_pushnil(L); lua_setglobal(L, "dofile");

    n = find_plugins(files, 256);
    if (!push_d("load_all")) return;
    lua_createtable(L, n, 0);
    for (i = 0; i < n; i++) {
        lua_createtable(L, 2, 0);
        lua_pushstring(L, files[i].name);
        lua_rawseti(L, -2, 1);
        lua_pushstring(L, files[i].path);
        lua_rawseti(L, -2, 2);
        lua_rawseti(L, -2, i + 1);
    }
    call_d(1, 0);
    lua_gen_started();   /* chunks waiting for a Lua generator go on (with it, or empty) */
}

static void lua_stop(void) {
    if (!L) return;
    lua_gen_clear();
    if (push_d("event")) {
        lua_pushstring(L, "disable");
        call_d(1, 1);
        n_listening = 0;
        lua_pop(L, 1);
    }
    if (push_d("save")) call_d(0, 0);
    luaL_unref(L, LUA_REGISTRYINDEX, d_ref);
    d_ref = LUA_NOREF;
    lua_close(L);
    L = NULL;
}


static void lua_save(void) {
    if (L && push_d("save")) call_d(0, 0);
}

static void lua_tick(void) {
    if (!L) return;
    if (push_d("tick")) call_d(0, 0);
}

/* 0 cancelled, 1 go on, 2 go on with `out` (a handler returned a string: the changed value) */
static int lua_event(const char *event, const char *player_name, const char *text, char *out, size_t size) {
    int result = 1;
    if (!L || !push_d("event")) return 1;
    lua_pushstring(L, event);
    if (player_name) lua_pushstring(L, player_name); else lua_pushnil(L);
    if (text) lua_pushstring(L, text); else lua_pushnil(L);
    if (call_d(3, 1)) {
        if (lua_type(L, -1) == LUA_TSTRING) {
            if (out && size) { snprintf(out, size, "%s", lua_tostring(L, -1)); result = 2; }
        } else {
            result = lua_toboolean(L, -1);
        }
        lua_pop(L, 1);
    }
    return result;
}

int lua_listens(const char *event) {
    int i;
    if (!L) return 0;
    for (i = 0; i < n_listening; i++) if (!strcmp(listening[i], event)) return 1;
    return 0;
}

static int lua_command_permission(const char *name) {
    int perm = -1;
    if (!L || !push_d("permission")) return -1;
    lua_pushstring(L, name);
    if (call_d(1, 1)) {
        const char *s = lua_tostring(L, -1);
        if (s) perm = strcmp(s, "everyone") ? 1 : 0;
        lua_pop(L, 1);
    }
    return perm;
}

static int lua_command(void *sender, const char *name, const char *argline) {
    int handled = 0;
    if (!L || !push_d("command")) return 0;
    if (sender) lua_pushstring(L, host->name(sender)); else lua_pushnil(L);
    lua_pushstring(L, name);
    lua_pushstring(L, argline ? argline : "");
    if (call_d(3, 1)) {
        handled = lua_toboolean(L, -1);
        lua_pop(L, 1);
    }
    return handled;
}

/* who: the player asking (their permissions count), NULL for the console or "ops/everyone" only */
static void lua_help(int is_op, const char *who, void (*line)(void *ctx, const char *text), void *ctx) {
    const char *s;
    if (!L || !push_d("help")) return;
    lua_pushboolean(L, is_op);
    if (who) lua_pushstring(L, who); else lua_pushnil(L);
    if (!call_d(2, 1)) return;
    s = lua_tostring(L, -1);
    while (s && *s) {
        char buf[256];
        const char *nl = strchr(s, '\n');
        size_t n = nl ? (size_t)(nl - s) : strlen(s);
        if (n >= sizeof(buf)) n = sizeof(buf) - 1;
        memcpy(buf, s, n);
        buf[n] = '\0';
        line(ctx, buf);
        s = nl ? nl + 1 : NULL;
    }
    lua_pop(L, 1);
}

static void lua_list(char *out, int size) {
    out[0] = '\0';
    if (!L || !push_d("list")) return;
    if (call_d(0, 1)) {
        snprintf(out, (size_t)size, "%s", lua_tostring(L, -1) ? lua_tostring(L, -1) : "");
        lua_pop(L, 1);
    }
}

/* ---------------- both plugin kinds: Lua and PocketMine (pocketmine.c) ---------------- */

/* server.properties "plugins": both, lua, php or none */
static int use_lua = 1, use_php = 1;
void plugins_languages(const char *which) {
    use_lua = !strcasecmp(which, "both") || !strcasecmp(which, "lua");
    use_php = !strcasecmp(which, "both") || !strcasecmp(which, "php");
    if (!use_lua && !use_php && strcasecmp(which, "none")) {
        fprintf(stderr, "server.properties: plugins=%s isn't both, lua, php or none: using both\n", which);
        use_lua = use_php = 1;
    }
}

void crash_set_plugins(const char *list);   /* utils/crash.c */
void plugins_start(const plugin_host_t *h, const char *home) {
    static int told;
    char list[1024];
    if (use_lua) lua_start(h, home);
    if (use_php) pm_start(home);
    plugins_list(list, sizeof(list));
    crash_set_plugins(list);
    if (!told++ && (!use_lua || !use_php))
        fprintf(stderr, "Plugins: %s (change \"plugins\" in server.properties)\n",
                use_lua ? "Lua only" : use_php ? "PocketMine (PHP) only" : "none");
}
void plugins_stop(void) { lua_stop(); pm_stop(); }
void plugins_reload(void) { plugins_stop(); plugins_start(NULL, NULL); }
void plugins_save(void) { lua_save(); }
void plugins_tick(void) { lua_tick(); pm_tick(); pm_after(); }

int plugins_event(const char *event, const char *player_name, const char *text) {
    if (!lua_event(event, player_name, text, NULL, 0)) return 0;
    return pm_event(event, player_name, text, NULL, 0) != 0;
}

/* a plugin (Lua or PocketMine) wants this event (some are only made when one does) */
int plugins_listen(const char *event) { return lua_listens(event) || pm_listens(event); }

/* Lua first, then PocketMine: either may cancel; PocketMine's change wins over Lua's */
static int both(const char *event, const char *player_name, const char *text, char *out, size_t size) {
    int r = lua_event(event, player_name, text, out, size), r2;
    char mine[512];
    if (!r) return 0;
    if (r == 2) snprintf(mine, sizeof(mine), "%s", out);
    r2 = pm_event(event, player_name, text, out, size);
    if (!r2) return 0;
    if (r2 == 2) return 2;
    if (r == 2) { snprintf(out, size, "%s", mine); return 2; }
    return 1;
}

/* chat: 0 blocked, 1 as it is, 2 send `out` (the whole line) instead */
int plugins_chat(const char *player_name, const char *msg, char *out, size_t size) { return both("chat", player_name, msg, out, size); }

/* 0 cancelled, 1 go on, 2 go on with `out` (e.g. a new damage amount) */
int plugins_event_ex(const char *event, const char *player_name, const char *text, char *out, size_t size) {
    return both(event, player_name, text, out, size);
}

/* 1 ops only, 0 everyone, -1 no such plugin command. A PocketMine plugin's command checks its own
   permission when it runs (as on PocketMine), so the server lets everyone try it. */
int plugins_command_permission(const char *name) {
    int p = lua_command_permission(name);
    return p >= 0 ? p : pm_command_permission(name) >= 0 ? 0 : -1;
}

int plugins_command(void *sender, const char *name, const char *argline) {
    return lua_command(sender, name, argline) || pm_command(sender, name, argline);
}

void plugins_help_for(void *sender, void (*line)(void *ctx, const char *text), void *ctx) {
    lua_help(!sender || (host && host->is_op(sender)), sender && host ? host->name(sender) : NULL, line, ctx);
    pm_help_for(sender, line, ctx);
}

void plugins_help(int is_op, void (*line)(void *ctx, const char *text), void *ctx) {
    lua_help(is_op, NULL, line, ctx);
    pm_help(is_op, line, ctx);
}

void plugins_list(char *out, int size) {
    char pm[400];
    lua_list(out, size);
    pm_list(pm, sizeof(pm));
    if (pm[0]) snprintf(out + strlen(out), (size_t)size - strlen(out), "%s%s", out[0] ? ", " : "", pm);
}
