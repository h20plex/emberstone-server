/* What Lua plugins are allowed to do on the server (see plugins.h). */
#include "server.h"
#include "plugins.h"

static void ph_log(const char *text) {
    if (strstr(text, "] error: ") || strstr(text, "internal error") || strstr(text, "could not"))
        log_err("%s", text);
    else if (!strncmp(text, "Skipped plugin", 14))
        log_warn("%s", text);
    else
        log_line("%s", text);
}

static void ph_broadcast(const char *text) { broadcast(text); log_chat("<Server> %s", text); }
static void *ph_find(const char *name) { return player_find(name); }
static const char *ph_name(void *p) { return player_name(p); }

typedef struct { int want, i; void *found; } at_t;
static void at_cb(void *p, void *ctx) {
    at_t *a = (at_t *)ctx;
    if (a->i++ == a->want) a->found = p;
}
static int ph_count(void) { return players_online(); }
static void *ph_at(int index) {
    at_t a = {index, 0, NULL};
    players_each(at_cb, &a);
    return a.found;
}
static void ph_msg(void *p, const char *text) { player_message(p, text); }
static int ph_tp(void *p, float x, float y, float z) { return player_teleport(p, x, y, z); }
static int ph_pos(void *p, float *out) { player_feet(p, out); return 1; }
static int ph_give(void *p, const char *item, int count) {
    int id, aux;
    if (!item_lookup(item, &id, &aux)) return 0;
    return player_give(p, id, count, aux) > 0;
}
static void ph_kick(void *p, const char *reason) { player_kick(p, reason); }
static int ph_is_op(void *p) { return is_op(p); }
static int ph_mode(void *p) {
    int m = gamemode_of(p);
    return m >= 0 ? m : world_creative();
}
static int ph_set_mode(void *p, int creative) {
    gamemode_set(player_name(p), creative);
    return gamemode_apply(p);
}
static long ph_get_time(void) { return world_time(); }
static void ph_set_time(long t) { world_set_time((int)t); }

static const plugin_host_t host = {
    ph_log, ph_broadcast, ph_find, ph_name, ph_count, ph_at, ph_msg, ph_tp, ph_pos,
    ph_give, ph_kick, ph_is_op, ph_mode, ph_set_mode, ph_get_time, ph_set_time
};

void plugins_begin(void) {
    plugins_start(&host, server_home());
}

/* ---- help lines from plugins: "/home - go back to your home" ---- */
static int console_rows = 0;
static void console_line(void *ctx, const char *text) {
    char cmd[128];
    const char *dash = strstr(text, " - ");
    (void)ctx;
    if (!console_rows++) console_help_title("From plugins (players type these in chat):");
    if (dash) {
        size_t n = (size_t)(dash - text);
        if (n >= sizeof(cmd)) n = sizeof(cmd) - 1;
        memcpy(cmd, text, n);
        cmd[n] = '\0';
        console_help_row(cmd, dash + 3);
    } else {
        console_help_row(text, "");
    }
}
void plugins_help_console(void) {
    console_rows = 0;
    plugins_help(1, console_line, NULL);
}

static void player_line(void *ctx, const char *text) { player_message(ctx, text); }
void plugins_help_player(void *p, int op) { plugins_help(op, player_line, p); }
