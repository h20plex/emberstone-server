/*
    PocketMine plugins (PHP) for Emberstone Server.

    PocketMine-MP plugins (.phar files in plugins/, or folders with a plugin.yml)
    run in a separate PHP program that acts like PocketMine (API 1.x, the
    MCPE 0.11 era). PHP is <home>/bin/php (like PocketMine's bin folder) or
    `php` on the PATH. It is only started when there are such plugins.

    The two programs talk over pipes, one message per line, fields split
    by tabs (a tab, new line or backslash inside a field is \t, \n, \\):

      server -> php   start, E (event), X (command), T (tick), H (help),
                      L (list), Q (quit)
      php -> server   A (action, no answer), ? (question, answered by V),
                      R (the answer that ends the server's message)

    PHP only runs while the server waits for its R, so plugins never touch
    the game at the same time as the game itself. If PHP stops answering
    for TIMEOUT_MS it is stopped, PocketMine plugins are turned off and
    the server keeps going.
*/
#include "server.h"
#include "plugins.h"
#include <unistd.h>
#include <signal.h>
#include <fcntl.h>
#include <dirent.h>
#include <strings.h>
#include <sys/stat.h>
#ifdef _WIN32
static HANDLE proc = NULL, h_to = NULL, h_from = NULL;   /* php.exe and its pipes */
#else
#include <poll.h>
#include <sys/wait.h>
#endif

#define MAX_FIELDS   24
#define LINE_SIZE    65536
#define TIMEOUT_MS   5000
#define START_MS     30000
#define MAX_CMDS     128
#define MAX_DEFERRED 16

#ifndef NC_PHP_SRC
#define NC_PHP_SRC "php"
#endif

static pid_t pid = 0;
static int to_php = -1, from_php = -1;
static char rbuf[LINE_SIZE];
static int rlen = 0;
static int busy = 0;            /* inside a call: never send PHP a second message */
static char home_dir[1024];

static struct { char name[32]; int op; char desc[96]; char usage[96]; } cmds[MAX_CMDS];
static int n_cmds = 0;
/* events only sent to PHP when a plugin listens (they come often) */
static const char *listen_names[] = {"move", "respawn", "packet", "blockupdate"};
#define N_LISTEN 4
static int listening[N_LISTEN];

int pm_listens(const char *event) {
    int i;
    if (pid <= 0) return 0;
    for (i = 0; i < N_LISTEN; i++) if (!strcmp(listen_names[i], event)) return listening[i];
    return 0;
}

static int b64_value(int c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    return c == '+' ? 62 : c == '/' ? 63 : -1;
}

static int b64_decode(const char *in, unsigned char *out, int max) {
    int n = 0, bits = 0, v;
    unsigned int acc = 0;
    for (; *in && *in != '='; in++) {
        if ((v = b64_value((unsigned char)*in)) < 0) return -1;
        acc = (acc << 6) | (unsigned int)v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            if (n >= max) return -1;
            out[n++] = (unsigned char)(acc >> bits);
        }
    }
    return n;
}

static void b64_encode(const unsigned char *in, int len, char *out) {
    static const char t[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    int i, o = 0;
    for (i = 0; i + 2 < len; i += 3) {
        out[o++] = t[in[i] >> 2]; out[o++] = t[((in[i] & 3) << 4) | (in[i + 1] >> 4)];
        out[o++] = t[((in[i + 1] & 15) << 2) | (in[i + 2] >> 6)]; out[o++] = t[in[i + 2] & 63];
    }
    if (i < len) {
        out[o++] = t[in[i] >> 2];
        if (i + 1 < len) { out[o++] = t[((in[i] & 3) << 4) | (in[i + 1] >> 4)]; out[o++] = t[(in[i + 1] & 15) << 2]; }
        else { out[o++] = t[(in[i] & 3) << 4]; out[o++] = '='; }
        out[o++] = '=';
    }
    out[o] = '\0';
}

/* commands PHP asks the server to run wait until PHP has answered */
static struct { char sender[32]; char line[256]; } deferred[MAX_DEFERRED];
static int n_deferred = 0;

static char result_line[LINE_SIZE];
static char *result[MAX_FIELDS];
static int n_result = 0;

/* ---------------- lines ---------------- */

static void put(char *out, size_t size, size_t *o, const char *s) {
    for (; s && *s && *o + 3 < size; s++) {
        if (*s == '\\') { out[(*o)++] = '\\'; out[(*o)++] = '\\'; }
        else if (*s == '\t') { out[(*o)++] = '\\'; out[(*o)++] = 't'; }
        else if (*s == '\n') { out[(*o)++] = '\\'; out[(*o)++] = 'n'; }
        else if (*s != '\r') out[(*o)++] = *s;
    }
}

static int write_all(const char *buf, size_t n) {
#ifdef _WIN32
    while (n > 0) {
        DWORD k = 0;
        if (!WriteFile(h_to, buf, (DWORD)n, &k, NULL) || !k) return 0;
        buf += k;
        n -= k;
    }
    return 1;
#endif
    while (n > 0) {
        ssize_t k = write(to_php, buf, n);
        if (k <= 0) return 0;
        buf += k;
        n -= (size_t)k;
    }
    return 1;
}

static int send_fields(int n, const char **f) {
    static char line[LINE_SIZE];
    size_t o = 0;
    int i;
    for (i = 0; i < n; i++) {
        if (i) line[o++] = '\t';
        put(line, sizeof(line) - 1, &o, f[i]);
    }
    line[o++] = '\n';
    return write_all(line, o);
}

static char *read_line(int timeout_ms) {
    static char line[LINE_SIZE];
    long deadline = mono_ms() + timeout_ms;
#ifdef _WIN32
    long idle_since = 0;
#endif
    for (;;) {
        char *nl = memchr(rbuf, '\n', (size_t)rlen);
#ifndef _WIN32
        struct pollfd pf;
#endif
        long left;
        ssize_t k;
        if (nl) {
            int n = (int)(nl - rbuf);
            memcpy(line, rbuf, (size_t)n);
            line[n] = '\0';
            memmove(rbuf, nl + 1, (size_t)(rlen - n - 1));
            rlen -= n + 1;
            return line;
        }
        if (rlen >= (int)sizeof(rbuf) - 1) rlen = 0;   /* a line too long to be real: drop it */
        left = deadline - mono_ms();
        if (left <= 0) return NULL;
#ifdef _WIN32
        {   /* pipes can't be polled on Windows: look, then wait. PHP's answer usually comes within microseconds, and
               Sleep(1) lasts ~15 ms on Windows: so look again at once for a few ms, and only then sleep */
            DWORD avail = 0, got = 0;
            if (!PeekNamedPipe(h_from, NULL, 0, NULL, &avail, NULL)) return NULL;   /* PHP ended */
            if (!avail) {
                long now = mono_ms();
                if (!idle_since) idle_since = now;
                if (now - idle_since < 4) SwitchToThread(); else Sleep(1);
                continue;
            }
            idle_since = 0;
            if (avail > sizeof(rbuf) - 1 - (size_t)rlen) avail = (DWORD)(sizeof(rbuf) - 1 - (size_t)rlen);
            if (!ReadFile(h_from, rbuf + rlen, avail, &got, NULL) || !got) return NULL;
            k = (ssize_t)got;
        }
#else
        pf.fd = from_php;
        pf.events = POLLIN;
        pf.revents = 0;
        if (poll(&pf, 1, (int)left) <= 0) continue;
        k = read(from_php, rbuf + rlen, sizeof(rbuf) - 1 - (size_t)rlen);
#endif
        if (k <= 0) return NULL;
        rlen += (int)k;
    }
}

static void unescape(char *s) {
    char *o = s;
    for (; *s; s++) {
        if (*s == '\\' && s[1]) {
            s++;
            *o++ = *s == 't' ? '\t' : *s == 'n' ? '\n' : *s;
        } else {
            *o++ = *s;
        }
    }
    *o = '\0';
}

static int split(char *line, char **f, int max) {
    int n = 0, i;
    char *p;
    f[n++] = line;
    for (p = line; *p && n < max; p++)
        if (*p == '\t') { *p = '\0'; f[n++] = p + 1; }
    for (i = 0; i < n; i++) unescape(f[i]);
    return n;
}

/* ---------------- the PHP program ---------------- */

static void shut(const char *why) {
#ifdef _WIN32
    if (proc) { TerminateProcess(proc, 1); WaitForSingleObject(proc, 2000); CloseHandle(proc); }
    if (h_to) CloseHandle(h_to);
    if (h_from) CloseHandle(h_from);
    proc = h_to = h_from = NULL;
#else
    if (pid > 0) {
        kill(pid, SIGKILL);
        waitpid(pid, NULL, 0);
    }
    if (to_php >= 0) close(to_php);
    if (from_php >= 0) close(from_php);
#endif
    pid = 0;
    to_php = from_php = -1;
    rlen = 0;
    n_cmds = 0;
    memset(listening, 0, sizeof(listening));
    if (why) log_err("PocketMine plugins turned off: %s", why);
}

static void *exact(const char *name) {
    void *p = name && *name ? player_find(name) : NULL;
    return p && !strcasecmp(player_name(p), name) ? p : NULL;
}

/* inventories plugins changed: sent once PHP is done (setItem many times = one update) */
static char dirty[8][32];
static int n_dirty;
static void inv_dirty(void *p) {
    int i;
    for (i = 0; i < n_dirty; i++) if (!strcasecmp(dirty[i], player_name(p))) return;
    if (n_dirty < 8) snprintf(dirty[n_dirty++], sizeof(dirty[0]), "%s", player_name(p));
}
static void inv_flush(void) {
    int i;
    for (i = 0; i < n_dirty; i++) {
        void *p = exact(dirty[i]);
        if (p) player_send_inventory(p);
    }
    n_dirty = 0;
}

/* Damage and deaths a plugin causes wait until PHP has answered, so PHP can hear the death (PlayerDeathEvent)
   and the damage that follows; PocketMine fires those inside the plugin's call. */
#define MAX_LATE 32
static struct { char line[512]; } late[MAX_LATE];
static int n_late = 0;

/* answers go to PHP's pipe, or (a Lua plugin asking) into this buffer */
static char *cap = NULL;
static size_t cap_size = 0;
static void reply_v(const char *text) {
    if (cap) { snprintf(cap, cap_size, "%s", text); return; }
    {
        size_t len = strlen(text);
        char *line = malloc(len + 4);
        if (!line) return;
        memcpy(line, "V\t", 2);
        memcpy(line + 2, text, len);
        line[len + 2] = '\n';
        write_all(line, len + 3);
        free(line);
    }
}

static void o_serverinfo(char *out, size_t size) {
    snprintf(out, size, "%s\t%d\t%d\t%s\t%s\t%d\t%d\t%d", props.server_name, props.port, props.max_players, SERVER_VERSION,
             props.level_name, props.white_list, props.pvp, props.difficulty);
}

static void action_in(char **f, int n);
/* "@world" in the player slot: the call is about that world (blocks, signs, light, time, spawn) */
static int world_slot(char **f, int n) {
    int w;
    if (n <= 2 || f[2][0] != '@') return -1;
    w = world_find(f[2] + 1);
    return w < 0 ? 0 : w;
}
static void action(char **f, int n) {
    int saved = plugin_world, w = world_slot(f, n);
    if (w >= 0) plugin_world = w;
    action_in(f, n);
    plugin_world = saved;
}
static void action_in(char **f, int n) {
    const char *a = f[1];
    void *p = n > 2 ? exact(f[2]) : NULL;
    if (busy && n_late < MAX_LATE && n >= 4 && (!strcmp(a, "hurt") || (!strcmp(a, "health") && atoi(f[3]) <= 0))) {
        int i, o = 0;
        for (i = 0; i < n && o < (int)sizeof(late[0].line) - 1; i++)
            o += snprintf(late[n_late].line + o, sizeof(late[0].line) - (size_t)o, "%s%s", i ? "\t" : "", f[i]);
        n_late++;
        return;
    }
    if (!strcmp(a, "log") && n >= 4) {
        int level = atoi(f[2]);
        if (level >= 3) log_err("%s", f[3]);
        else if (level == 2) log_warn("%s", f[3]);
        else if (level == 1) log_good("%s", f[3]);
        else log_line("%s", f[3]);
    } else if (!strcmp(a, "broadcast") && n >= 3) {
        broadcast_raw(f[2]);
        log_chat("%s", f[2]);
    } else if (!strcmp(a, "msg") && n >= 4) {
        if (p) player_message(p, f[3]);
        else if (!f[2][0]) log_line("%s", f[3]);   /* to the console */
    } else if (!strcmp(a, "kick") && n >= 4 && p) {
        player_kick(p, f[3]);
    } else if (!strcmp(a, "select") && n >= 4 && p) {   /* PlayerInventory::setHeldItemIndex */
        player_set_held_index(p, atoi(f[3]));
    } else if (!strcmp(a, "fire") && n >= 4 && p) {   /* ticks of fire (0 = put it out) */
        entity_set_fire_ticks(p, atoi(f[3]));
    } else if (!strcmp(a, "hurt") && n >= 5 && p) {   /* Entity::attack: damage, PocketMine cause */
        player_hurt_by_plugin(p, atoi(f[3]), atoi(f[4]));
    } else if (!strcmp(a, "skin") && n >= 5 && p) {   /* "skin <player> <slim 0/1> <base64>": Player::setSkin */
        static unsigned char raw[16384 + 4];
        int len = b64_decode(f[4], raw, sizeof(raw));
        player_set_skin(p, atoi(f[3]), raw, len);
    } else if (!strcmp(a, "show") && n >= 4 && p) {   /* Player::showPlayer: f[3] appears for f[2] again */
        void *t = exact(f[3]);
        if (t) player_show_to(p, t);
    } else if (!strcmp(a, "tp") && n >= 6 && p) {
        int look = n >= 8 && f[6][0] && f[7][0];
        if (world_hold_teleport(p, player_world(p), 0, (float)atof(f[3]), (float)atof(f[4]), (float)atof(f[5]),
                                look, look ? (float)atof(f[6]) : 0, look ? (float)atof(f[7]) : 0)) { /* waits for the blocks there */ }
        else if (look)   /* where to look as well */
            player_teleport_look(p, (float)atof(f[3]), (float)atof(f[4]), (float)atof(f[5]), (float)atof(f[6]), (float)atof(f[7]));
        else player_teleport(p, (float)atof(f[3]), (float)atof(f[4]), (float)atof(f[5]));
        if (atof(f[4]) >= 127) player_land_later(p, (float)atof(f[3]), (float)atof(f[5]));
    } else if (!strcmp(a, "give") && n >= 6 && p) {
        player_give(p, atoi(f[3]), atoi(f[5]), atoi(f[4]));
    } else if (!strcmp(a, "mode") && n >= 4 && p) {
        int m = atoi(f[3]);
        if (m == 2 || m == 3) gamemode_set_special(player_name(p), m);   /* adventure, spectator: not saved */
        else {
            gamemode_set_special(player_name(p), 0);
            gamemode_set(player_name(p), m == 1);
        }
        gamemode_apply(p);
    } else if (!strcmp(a, "setblock") && n >= 8) {
        world_set_block(atoi(f[3]), atoi(f[4]), atoi(f[5]), atoi(f[6]), atoi(f[7]));
    } else if (!strcmp(a, "tree") && n >= 7) {   /* tree @world x y z kind (PocketMine's Tree::growTree) */
        world_grow_tree(atoi(f[3]), atoi(f[4]), atoi(f[5]), atoi(f[6]));
    } else if (!strcmp(a, "slot") && n >= 7 && p) {
        player_slot_set(p, atoi(f[3]), atoi(f[4]), atoi(f[5]), atoi(f[6]));
        inv_dirty(p);
    } else if (!strcmp(a, "armor") && n >= 6 && p) {
        player_armor_set(p, atoi(f[3]), atoi(f[4]), atoi(f[5]));
        inv_dirty(p);
    } else if (!strcmp(a, "clear") && n >= 3 && p) {
        player_inventory_clear(p);
        inv_dirty(p);
    } else if (!strcmp(a, "sendinv") && n >= 3 && p) {
        inv_dirty(p);
    } else if (!strcmp(a, "signtext") && n >= 10) {
        const char *lines[4] = {f[6], f[7], f[8], f[9]};
        sign_text_queued(atoi(f[3]), atoi(f[4]), atoi(f[5]), lines);
    } else if (!strcmp(a, "databyte") && n >= 5 && p) {   /* Entity::setDataProperty / setDataFlag on a byte */
        entity_set_data_byte(p, atoi(f[3]), atoi(f[4]));
    } else if (!strcmp(a, "fly") && n >= 4 && p) {   /* Player::setAllowFlight */
        player_allow_flight(p, atoi(f[3]));
    } else if (!strcmp(a, "chestslot") && n >= 11) {   /* chestslot @world x y z half slot id count aux */
        chest_slot_set(atoi(f[3]), atoi(f[4]), atoi(f[5]), atoi(f[6]), atoi(f[7]), atoi(f[8]), atoi(f[9]), atoi(f[10]));
    } else if (!strcmp(a, "effect") && n >= 6 && p) {
        player_effect(p, atoi(f[3]), atoi(f[4]), atoi(f[5]));
    } else if (!strcmp(a, "health") && n >= 4 && p) {   /* Player::setHealth / heal */
        player_set_health(p, atoi(f[3]));
    } else if (!strcmp(a, "nametag") && n >= 4 && p) {   /* Player::setNameTag: the name above their head */
        if (!entity_set_name_tag(p, f[3])) log_warn("[PocketMine] Couldn't change the name above %s's head", player_name(p));
    } else if (!strcmp(a, "noeffects") && n >= 3 && p) {
        player_clear_effects(p);
    } else if (!strcmp(a, "grace") && n >= 3 && p) {   /* a plugin is about to move them (setMotion) */
        move_guard_grace(p);
    } else if (!strcmp(a, "time") && n >= 3) {   /* "time <t> [@world]" */
        int w = n >= 4 && f[3][0] == '@' ? world_find(f[3] + 1) : 0;
        world_set_time_of(w < 0 ? 0 : w, atoi(f[2]));
    } else if (!strcmp(a, "setprop") && n >= 4) {   /* Server::setConfigString/Int/Bool */
        int r = properties_set(f[2], f[3]);
        if (r < 0) log_warn("[PocketMine] A plugin set %s to \"%s\", which isn't a valid value (unchanged)", f[2], f[3]);
        else if (r == 1) log_line("A plugin set %s to %s", f[2], f[3]);
    } else if (!strcmp(a, "daycycle") && n >= 4) {   /* "daycycle @world 0/1": Level::stopTime / startTime */
        int w = f[2][0] == '@' ? world_find(f[2] + 1) : 0;
        if (w >= 0) world_day_cycle_of(w, atoi(f[3]));
    } else if (!strcmp(a, "worldtp") && n >= 7 && p) {   /* "worldtp <player> <folder> x y z [yaw pitch]": into another world */
        int w = world_find(f[3]);
        if (w >= 0) {
            int look = n >= 9;
            if (!world_hold_teleport(p, w, 1, (float)atof(f[4]), (float)atof(f[5]), (float)atof(f[6]),
                                     look, look ? (float)atof(f[7]) : 0, look ? (float)atof(f[8]) : 0)) {
                if (look) player_set_look(p, (float)atof(f[7]), (float)atof(f[8]));
                player_move_world(p, w, (float)atof(f[4]), (float)atof(f[5]), (float)atof(f[6]));
            }
        }
    } else if (!strcmp(a, "name") && n >= 3) {   /* Network::setName: the name in players' world list */
        world_set_name(f[2]);
    } else if (!strcmp(a, "run") && n >= 4 && n_deferred < MAX_DEFERRED) {
        snprintf(deferred[n_deferred].sender, sizeof(deferred[0].sender), "%s", f[2]);
        snprintf(deferred[n_deferred].line, sizeof(deferred[0].line), "%s", f[3]);
        n_deferred++;
    } else if (!strcmp(a, "packet") && n >= 4 && p) {   /* a game message a plugin built */
        static unsigned char buf[LINE_SIZE];
        int len = b64_decode(f[3], buf, sizeof(buf));
        if (len < 1 || !player_send_raw(p, buf, len)) log_warn("[PocketMine] A plugin sent a message the game doesn't know (ignored)");
    } else if (!strcmp(a, "listen") && n >= 3) {
        int i;
        for (i = 0; i < N_LISTEN; i++) if (!strcmp(listen_names[i], f[2])) listening[i] = 1;
    } else if (!strcmp(a, "pspawn") && n >= 7) {   /* "pspawn <name> <world> x y z": Player::setSpawn (world "": none) */
        player_spawn_set(f[2], f[3], atoi(f[4]), atoi(f[5]), atoi(f[6]), 0);
    } else if (!strcmp(a, "setspawn") && n >= 6) {   /* "setspawn @world x y z": Level::setSpawnLocation */
        world_set_spawn_of(plugin_world, atoi(f[3]), atoi(f[4]), atoi(f[5]));
    } else if (!strncmp(a, "mob", 3) && n >= 4) {   /* a plugin's mob: "<action> @world <id> ..." */
        void *e = mob_find(plugin_world, strtoull(f[3], NULL, 10));
        if (!e) {}
        else if (!strcmp(a, "mobmove") && n >= 9) mob_move(e, (float)atof(f[4]), (float)atof(f[5]), (float)atof(f[6]), (float)atof(f[7]), (float)atof(f[8]));
        else if (!strcmp(a, "mobremove")) mob_remove(e);
        else if (!strcmp(a, "mobhurt") && n >= 6) mob_hurt(e, atoi(f[4]), atoi(f[5]));
        else if (!strcmp(a, "mobhealth") && n >= 5) mob_set_health(e, atoi(f[4]));
        else if (!strcmp(a, "mobtag") && n >= 5) entity_set_name_tag(e, f[4]);
        else if (!strcmp(a, "mobdata") && n >= 6) entity_set_data_byte(e, atoi(f[4]), atoi(f[5]));
    } else if (!strcmp(a, "perms") && n >= 3) {   /* "perms <player>|* <node=1 node=0 ...>": what plugins set */
        permissions_set_player(f[2], n >= 4 ? f[3] : "");
    } else if (!strcmp(a, "cmd") && n >= 6 && n_cmds < MAX_CMDS) {
        snprintf(cmds[n_cmds].name, sizeof(cmds[0].name), "%s", f[2]);
        cmds[n_cmds].op = atoi(f[3]);
        snprintf(cmds[n_cmds].desc, sizeof(cmds[0].desc), "%s", f[4]);
        snprintf(cmds[n_cmds].usage, sizeof(cmds[0].usage), "%s", f[5]);
        n_cmds++;
        if (n >= 7 && atoi(f[6])) command_release(f[2]);   /* it replaces the server's own */
    }
}

typedef struct { char *buf; size_t size, o; } names_t;
static void names_cb(void *p, void *ctx) {
    names_t *nm = (names_t *)ctx;
    const char *f[1];
    if (nm->o) nm->buf[nm->o++] = '\t';
    f[0] = player_name(p);
    put(nm->buf, nm->size, &nm->o, f[0]);
}


static void answer_in(char **f, int n);
static void answer(char **f, int n) {
    int saved = plugin_world, w = world_slot(f, n);
    if (w >= 0) plugin_world = w;
    answer_in(f, n);
    plugin_world = saved;
}
static void answer_in(char **f, int n) {
    static char out[8192];
    const char *q = f[1];
    void *p = n > 2 ? exact(f[2]) : NULL;
    out[0] = '\0';
    if (!strcmp(q, "players")) {
        names_t nm = {out, sizeof(out) - 1, 0};
        players_each(names_cb, &nm);
        out[nm.o] = '\0';
        reply_v(out);   /* already escaped */
        return;
    }
    if (!strcmp(q, "skin") && p) {   /* too big for `out`: its own line */
        static char line[LINE_SIZE];
        int len, slim;
        const unsigned char *d = player_skin(p, &len, &slim);
        if (!d || len < 0 || len > 16384) len = 0;
        line[0] = slim ? '1' : '0';
        line[1] = '\t';
        b64_encode(d, len, line + 2);
        reply_v(line);
        return;
    }
    if (!strcmp(q, "pos") && p) {
        float v[3], yaw, pitch;
        player_feet(p, v);
        player_facing(p, &yaw, &pitch);
        snprintf(out, sizeof(out), "%.3f\t%.3f\t%.3f\t%.1f\t%.1f", v[0], v[1], v[2], yaw, pitch);
    } else if (!strcmp(q, "online")) {
        snprintf(out, sizeof(out), "%d", p ? 1 : 0);
    } else if (!strcmp(q, "op")) {
        snprintf(out, sizeof(out), "%d", p ? is_op(p) : (n > 2 && op_find(f[2]) >= 0));
    } else if (!strcmp(q, "mode")) {
        int m = p ? gamemode_of(p) : -1, sp = p ? gamemode_special(p) : 0;
        snprintf(out, sizeof(out), "%d", sp ? sp : m >= 0 ? m : world_creative());
    } else if (!strcmp(q, "slot") && n >= 4 && p) {
        int id, count, aux;
        player_slot_get(p, atoi(f[3]), &id, &count, &aux);
        snprintf(out, sizeof(out), "%d\t%d\t%d", id, count, aux);
    } else if (!strcmp(q, "inv") && p) {   /* 36 slots then 4 armor: "id:count:aux" */
        int i, o = 0, id, count, aux;
        for (i = 0; i < 40 && o < (int)sizeof(out) - 40; i++) {
            if (i < 36) player_slot_get(p, i, &id, &count, &aux);
            else { player_armor_get(p, i - 36, &id, &aux); count = id ? 1 : 0; }
            o += snprintf(out + o, sizeof(out) - (size_t)o, "%s%d:%d:%d", i ? "\t" : "", id, count, aux);
        }
    } else if (!strcmp(q, "eid") && p) {
        snprintf(out, sizeof(out), "%lld", (long long) player_entity_id(p));
    } else if (!strcmp(q, "hand") && p) {
        int id, count, aux;
        player_hand(p, &id, &count, &aux);
        snprintf(out, sizeof(out), "%d\t%d\t%d", id, count, aux);
    } else if (!strcmp(q, "sign") && n >= 6) {
        char lines[4][128];
        if (sign_get_text(atoi(f[3]), atoi(f[4]), atoi(f[5]), lines)) {
            int i, o = snprintf(out, sizeof(out), "1");
            for (i = 0; i < 4; i++) {   /* a tab or new line inside a line would split it: escaped */
                const char *c;
                out[o++] = '\t';
                for (c = lines[i]; *c && o < (int)sizeof(out) - 4; c++) {
                    if (*c == '\t') { out[o++] = '\\'; out[o++] = 't'; }
                    else if (*c == '\n') { out[o++] = '\\'; out[o++] = 'n'; }
                    else if (*c == '\\') { out[o++] = '\\'; out[o++] = '\\'; }
                    else out[o++] = *c;
                }
            }
            out[o] = '\0';
        } else snprintf(out, sizeof(out), "0");
    } else if (!strcmp(q, "signs")) {
        signs_list(out, sizeof(out));
    } else if (!strcmp(q, "chest") && n >= 7) {   /* chest @world x y z half -> size, then id:count:aux per slot */
        static char items[2048];
        int size = chest_items(atoi(f[3]), atoi(f[4]), atoi(f[5]), atoi(f[6]), items, sizeof(items));
        if (size < 0) snprintf(out, sizeof(out), "-1");
        else snprintf(out, sizeof(out), "%d%s%s", size, size ? "\t" : "", items);
    } else if (!strcmp(q, "column") && n >= 5) {   /* column @world x z -> block ids for y 0..127, space-separated */
        int y, o = 0, d, x = atoi(f[3]), z = atoi(f[4]);
        for (y = 0; y < 128 && o < (int)sizeof(out) - 8; y++) o += snprintf(out + o, sizeof(out) - (size_t)o, "%s%d", y ? " " : "", world_block(x, y, z, &d));
    } else if (!strcmp(q, "databyte") && n >= 4 && p) {
        snprintf(out, sizeof(out), "%d", entity_data_byte(p, atoi(f[3])));
    } else if (!strcmp(q, "mayfly") && p) {
        snprintf(out, sizeof(out), "%d", player_may_fly(p));
    } else if (!strcmp(q, "ops")) {   /* every op's name */
        size_t o = 0;
        int i;
        for (i = 0; i < op_count() && o + 40 < sizeof(out); i++) {
            if (o) out[o++] = '\t';
            put(out, sizeof(out), &o, op_name(i));
        }
        out[o] = '\0';
        reply_v(out);
        return;
    } else if (!strcmp(q, "accesslist") && n >= 3) {   /* "accesslist whitelist|bans|ipbans" -> key, reason, key, reason... */
        access_list_text(f[2], out, sizeof(out));
        reply_v(out);
        return;
    } else if (!strcmp(q, "serverinfo")) {   /* name, port, max players, version, main world, white-list on, pvp, difficulty */
        o_serverinfo(out, sizeof(out));
    } else if (!strcmp(q, "permnodes")) {   /* the server's permission names and who has them by default */
        permission_nodes(out, sizeof(out));
    } else if (!strcmp(q, "servercmds")) {
        commands_list(out, sizeof(out));
    } else if (!strcmp(q, "chests")) {   /* chests @world */
        chests_list(out, sizeof(out));
    } else if (!strcmp(q, "time")) {
        snprintf(out, sizeof(out), "%d", world_shown_time(plugin_world));
    } else if (!strcmp(q, "loadworld") && n >= 6) {   /* "loadworld <folder> <create 0/1> <seed> <generator>" -> index or -1 */
        snprintf(out, sizeof(out), "%d", world_load_gen(f[2], atoi(f[3]), atoi(f[4]), atoi(f[5]), n > 6 ? f[6] : NULL, n > 7 ? f[7] : NULL));
    } else if (!strcmp(q, "seed")) {   /* "seed @world" */
        static unsigned (*level_seed)(void *level);
        void *level = world_level_at(plugin_world);
        if (!level_seed) *(void **)&level_seed = game_sym("_ZN5Level7getSeedEv");
        snprintf(out, sizeof(out), "%d", level && level_seed ? (int)level_seed(level) : world_seed());
    } else if (!strcmp(q, "unloadworld") && n >= 3) {   /* "unloadworld <folder>" -> 1 / 0 */
        int w = world_find(f[2]);
        snprintf(out, sizeof(out), "%d", w > 0 ? world_unload(w) : 0);
    } else if (!strcmp(q, "spawnmob") && n >= 9) {   /* "spawnmob @world type x y z yaw pitch" -> id (0 = couldn't) */
        snprintf(out, sizeof(out), "%lld", (long long)mob_spawn(plugin_world, atoi(f[3]), (float)atof(f[4]), (float)atof(f[5]), (float)atof(f[6]), (float)atof(f[7]), (float)atof(f[8])));
    } else if (!strcmp(q, "mobs")) {   /* "mobs @world": every entity but players */
        mobs_list(plugin_world, out, sizeof(out));
    } else if (!strcmp(q, "mob") && n >= 4) {   /* "mob @world id" -> type x y z yaw pitch health, or nothing (gone) */
        void *e = mob_find(plugin_world, strtoull(f[3], NULL, 10));
        if (e) {
            float pos[3], yaw, pitch;
            entity_feet(e, pos);
            player_facing(e, &yaw, &pitch);
            snprintf(out, sizeof(out), "%d\t%.2f\t%.2f\t%.2f\t%.1f\t%.1f\t%d", entity_type_of(e), pos[0], pos[1], pos[2], yaw, pitch, mob_health(e));
        }
    } else if (!strcmp(q, "gensock")) {   /* where the plugins' world generator process listens */
        generate_socket_path(out, sizeof(out));
    } else if (!strcmp(q, "worlds")) {   /* every loaded world's folder, main first */
        int i, o = 0;
        for (i = 0; i < world_count() && o < (int)sizeof(out) - 140; i++)
            o += snprintf(out + o, sizeof(out) - (size_t)o, "%s%s", i ? "\t" : "", world_folder_at(i));
    } else if (!strcmp(q, "world") && p) {   /* the world a player is in */
        snprintf(out, sizeof(out), "%s", world_folder_at(player_world(p)));
    } else if (!strcmp(q, "worldexists") && n >= 3) {
        char path[1200];
        struct stat st;
        snprintf(path, sizeof(path), "%s/worlds/%s", server_home(), f[2]);
        snprintf(out, sizeof(out), "%d", !strchr(f[2], '/') && stat(path, &st) == 0 && S_ISDIR(st.st_mode));
    } else if (!strcmp(q, "ip") && p) {
        if (!player_ip(p, out, sizeof(out))) out[0] = '\0';
    } else if (!strcmp(q, "health") && p) {
        snprintf(out, sizeof(out), "%d", player_health(p));
    } else if (!strcmp(q, "light") && n >= 7) {   /* "light <player or @world> x y z sky" */
        snprintf(out, sizeof(out), "%d", block_light_at(p, atoi(f[3]), atoi(f[4]), atoi(f[5]), atoi(f[6])));
    } else if (!strcmp(q, "held") && p) {
        snprintf(out, sizeof(out), "%d", player_held_index(p));
    } else if (!strcmp(q, "fire") && p) {
        snprintf(out, sizeof(out), "%d", entity_fire_ticks(p));
    } else if (!strcmp(q, "spawn")) {
        int s[3] = {0, 64, 0};
        world_spawn_of(plugin_world, s);
        {   /* a place to stand, as PocketMine's getSafeSpawn: the world's spawn height
               is often a placeholder (128) the game fixes up when someone spawns */
            int y = s[1] > 127 ? 127 : s[1] < 1 ? 1 : s[1], d;
            while (y > 1 && world_block(s[0], y - 1, s[2], &d) == 0) y--;
            while (y < 126 && (world_block(s[0], y, s[2], &d) != 0 || world_block(s[0], y + 1, s[2], &d) != 0)) y++;
            if (y > 1) s[1] = y;   /* 1: nothing found (chunk not there): keep the saved one */
        }
        snprintf(out, sizeof(out), "%d\t%d\t%d", s[0], s[1], s[2]);
    } else if (!strcmp(q, "block") && n >= 6) {
        int data, id;
        id = p ? block_at(p, atoi(f[3]), atoi(f[4]), atoi(f[5]), &data) : world_block(atoi(f[3]), atoi(f[4]), atoi(f[5]), &data);
        snprintf(out, sizeof(out), "%d\t%d", id, data);
    } else if (!strcmp(q, "hasperm") && n >= 4) {   /* "hasperm <player or empty = console> <node>" */
        snprintf(out, sizeof(out), "%d", !f[2][0] ? 1 : p ? has_permission(p, f[3]) : 0);
    } else if (!strcmp(q, "iteminfo") && n >= 4) {   /* "iteminfo id aux" -> name, max stack (nothing: no such item) */
        char name[96];
        int max;
        if (item_describe(atoi(f[2]), atoi(f[3]), name, sizeof(name), &max)) snprintf(out, sizeof(out), "%s\t%d", name, max);
    } else if (!strcmp(q, "item") && n >= 3) {
        int id, aux;
        if (item_lookup(f[2], &id, &aux)) snprintf(out, sizeof(out), "%d\t%d", id, aux);
    } else if (!strcmp(q, "mobworld") && n >= 10) {   /* "mobworld @from <id> <to> x y z yaw pitch" -> its new id (nothing: not moved) */
        int from = f[2][0] == '@' ? world_find(f[2] + 1) : -1, to = world_find(f[4]);
        void *e = from >= 0 ? mob_find(from, strtoull(f[3], NULL, 10)) : NULL;
        unsigned long long id = e && to >= 0 ? mob_move_world(e, to, (float)atof(f[5]), (float)atof(f[6]), (float)atof(f[7]),
                                                             (float)atof(f[8]), (float)atof(f[9])) : 0;
        if (id) snprintf(out, sizeof(out), "%llu", id);
    } else if (!strcmp(q, "getprop") && n >= 3) {   /* "getprop key" -> 1, value (nothing: no such setting) */
        char v[200];
        if (properties_get(f[2], v, sizeof(v))) snprintf(out, sizeof(out), "1\t%s", v);
    } else if (!strcmp(q, "timestopped") && n >= 3) {   /* "timestopped @world" -> 1 / 0 */
        int w = f[2][0] == '@' ? world_find(f[2] + 1) : 0;
        snprintf(out, sizeof(out), "%d", w >= 0 && world_time_stopped(w));
    } else if (!strcmp(q, "pspawn") && n >= 3) {   /* "pspawn <name>" -> world, x, y, z (nothing: the world's spawn) */
        char world[64];
        int x, y, z;
        if (player_spawn_get(f[2], world, sizeof(world), &x, &y, &z)) snprintf(out, sizeof(out), "%s\t%d\t%d\t%d", world, x, y, z);
    }
    reply_v(out);   /* out may hold tabs on purpose (several values): sent as it is */
}

/* The same actions and questions for Lua plugins: f[1] is the name, f[2] a player or "@world", then its values.
   An answer's fields are tab separated (escaped as for PHP: \t \n \\). */
void engine_act(int n, const char **f) {
    char *g[MAX_FIELDS];
    int i;
    if (n < 2 || n > MAX_FIELDS) return;
    for (i = 0; i < n; i++) g[i] = (char *)f[i];
    action(g, n);
    inv_flush();
}
void engine_ask(int n, const char **f, char *out, size_t size) {
    char *g[MAX_FIELDS], *saved = cap;
    size_t saved_size = cap_size;
    int i;
    out[0] = '\0';
    if (n < 2 || n > MAX_FIELDS) return;
    for (i = 0; i < n; i++) g[i] = (char *)f[i];
    cap = out; cap_size = size;
    answer(g, n);
    cap = saved; cap_size = saved_size;
}

static void after_call(void);
/* Sends one message and serves PHP's actions and questions until its R. */
static int call(int timeout_ms, int n, const char **f) {
    char *line;
    if (pid <= 0 || busy) return 0;
    busy = 1;
    if (!send_fields(n, f)) { busy = 0; shut("PHP stopped"); return 0; }
    for (;;) {
        char *g[MAX_FIELDS];
        int k;
        line = read_line(timeout_ms);
        if (!line) {
            char why[200];
            const char *what = !strcmp(f[0], "X") && n > 2 ? f[2] : !strcmp(f[0], "E") && n > 1 ? f[1] :
                               !strcmp(f[0], "T") ? "a timed task" : !strcmp(f[0], "start") ? "start-up" : f[0];
            snprintf(why, sizeof(why), "no answer while running %s%s%s (a plugin stuck in a loop, or PHP crashed: see .engine/php.log)",
                     !strcmp(f[0], "X") ? "/" : "", what, !strcmp(f[0], "E") ? " event" : "");
            busy = 0;
            shut(why);
            return 0;
        }
        if (line[0] == 'R' && (line[1] == '\0' || line[1] == '\t')) {
            snprintf(result_line, sizeof(result_line), "%s", line);
            n_result = split(result_line, result, MAX_FIELDS);
            break;
        }
        snprintf(result_line, sizeof(result_line), "%s", line);
        k = split(result_line, g, MAX_FIELDS);
        if (k >= 2 && !strcmp(g[0], "A")) action(g, k);
        else if (k >= 2 && !strcmp(g[0], "?")) answer(g, k);
    }
    busy = 0;
    after_call();
    return 1;
}

/* what plugins asked for that waits until no plugin is running: inventories, plugin-made damage, commands */
static void after_call(void) {
    inv_flush();
    while (n_late > 0) {   /* plugin-made damage and deaths, now that PHP can hear about them */
        static struct { char line[512]; } run[MAX_LATE];
        int i, todo = n_late;
        memcpy(run, late, sizeof(run[0]) * (size_t)todo);
        n_late = 0;
        for (i = 0; i < todo; i++) {
            char *g[MAX_FIELDS];
            int k = split(run[i].line, g, MAX_FIELDS);
            if (k >= 2) action(g, k);
        }
    }
    while (n_deferred > 0) {   /* commands plugins asked for, now that PHP is idle */
        int i, todo = n_deferred;
        static struct { char sender[32]; char line[256]; } run[MAX_DEFERRED];
        memcpy(run, deferred, sizeof(run[0]) * (size_t)todo);
        n_deferred = 0;
        for (i = 0; i < todo; i++) {
            void *s = run[i].sender[0] ? exact(run[i].sender) : NULL;
            if (run[i].sender[0] && !s) continue;
            command_run(s, run[i].line);
        }
    }
}

/* Lua plugins' requests (they don't go through call()): once per tick */
void pm_after(void) { if (!busy) after_call(); }

/* a plugin.yml whose main is a .lua file: a Lua plugin, not PocketMine's */
static int lua_plugin_yml(const char *path) {
    char line[512];
    int lua = 0;
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    while (fgets(line, sizeof(line), f)) {
        char *v, *end;
        if (strncmp(line, "main:", 5)) continue;
        v = line + 5;
        while (*v == ' ' || *v == '\t' || *v == '"' || *v == '\'') v++;
        end = v + strcspn(v, "\"'# \t\r\n");
        lua = end - v > 4 && !strncasecmp(end - 4, ".lua", 4);
        break;
    }
    fclose(f);
    return lua;
}

static int has_pm_plugins(void) {
    char dir[1100], path[1400];
    DIR *d;
    struct dirent *e;
    struct stat st;
    int found = 0;
    snprintf(dir, sizeof(dir), "%s/plugins", home_dir);
    if (!(d = opendir(dir))) return 0;
    while (!found && (e = readdir(d))) {
        size_t len = strlen(e->d_name);
        if (e->d_name[0] == '.') continue;
        if (len > 5 && !strcasecmp(e->d_name + len - 5, ".phar")) found = 1;
        snprintf(path, sizeof(path), "%s/%s/plugin.yml", dir, e->d_name);
        if (stat(path, &st) == 0 && !lua_plugin_yml(path)) found = 1;
    }
    closedir(d);
    return found;
}

static void find_php(char *out, size_t size) {
#ifdef _WIN32   /* PocketMine's Windows layout: bin/php/php.exe */
    static const char *spots[] = {"bin/php/php.exe", "bin/php.exe", "bin/php8/php.exe"};
#else
    static const char *spots[] = {"bin/php", "bin/php/bin/php", "bin/php7/bin/php", "bin/php8/bin/php"};
#endif
    struct stat st;
    size_t i;
    for (i = 0; i < sizeof(spots) / sizeof(spots[0]); i++) {
        snprintf(out, size, "%s/%s", home_dir, spots[i]);
#ifdef _WIN32
        if (stat(out, &st) == 0 && S_ISREG(st.st_mode)) return;
#else
        if (stat(out, &st) == 0 && S_ISREG(st.st_mode) && (st.st_mode & 0111)) return;
#endif
    }
    snprintf(out, size, "php");   /* the PATH */
}

static void find_start(char *out, size_t size) {
    char exe[1024];
    struct stat st;
    if (nc_exe_path(exe, sizeof(exe))) {
        char *slash;
        if ((slash = strrchr(exe, '/'))) *slash = '\0';
        snprintf(out, size, "%s/php/start.php", exe);
        if (stat(out, &st) == 0) return;
    }
    snprintf(out, size, "%s/start.php", NC_PHP_SRC);
}

void pm_start(const char *home) {
    int in_p[2], out_p[2];
    char php[1200], start[1200], logpath[1200], max[16], port[16];
    const char *f[8];
    if (home) snprintf(home_dir, sizeof(home_dir), "%s", home);
    if (pid > 0 || !has_pm_plugins()) return;
    find_php(php, sizeof(php));
    find_start(start, sizeof(start));
    snprintf(logpath, sizeof(logpath), "%s/.engine/php.log", home_dir);
#ifdef _WIN32
    (void)in_p; (void)out_p;
    {
        SECURITY_ATTRIBUTES sa = {sizeof(sa), NULL, TRUE};
        HANDLE child_in = NULL, child_out = NULL, err;
        STARTUPINFOA si;
        PROCESS_INFORMATION pi;
        char cmd[3000];
        if (!CreatePipe(&child_in, &h_to, &sa, 65536)) return;   /* 64 KB like Linux (the default is 4 KB) */
        if (!CreatePipe(&h_from, &child_out, &sa, 65536)) { CloseHandle(child_in); CloseHandle(h_to); h_to = NULL; return; }
        SetHandleInformation(h_to, HANDLE_FLAG_INHERIT, 0);     /* our ends stay ours */
        SetHandleInformation(h_from, HANDLE_FLAG_INHERIT, 0);
        err = CreateFileA(logpath, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        memset(&si, 0, sizeof(si));
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdInput = child_in;
        si.hStdOutput = child_out;
        si.hStdError = err != INVALID_HANDLE_VALUE ? err : child_out;
        snprintf(cmd, sizeof(cmd), "\"%s\" -d display_errors=stderr -d memory_limit=512M -d phar.readonly=1 \"%s\"", php, start);
        if (!CreateProcessA(NULL, cmd, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
            CloseHandle(h_to); CloseHandle(h_from); h_to = h_from = NULL;
            pid = 0;
        } else {
            CloseHandle(pi.hThread);
            proc = pi.hProcess;
            pid = (pid_t)pi.dwProcessId;
        }
        CloseHandle(child_in);
        CloseHandle(child_out);
        if (err != INVALID_HANDLE_VALUE) CloseHandle(err);
        if (!pid) { log_err("PocketMine plugins need PHP 8 for Windows: the steps are in bin\\php\\PUT-PHP-HERE.txt (everything else works without it)."); return; }
    }
#else
    signal(SIGPIPE, SIG_IGN);
    if (pipe(in_p) != 0) return;
    if (pipe(out_p) != 0) { close(in_p[0]); close(in_p[1]); return; }
    pid = fork();
    if (pid == 0) {
        int fd, i;
        dup2(in_p[0], 0);
        dup2(out_p[1], 1);
        fd = open(logpath, O_WRONLY | O_CREAT | O_APPEND, 0644);
        if (fd >= 0) dup2(fd, 2);
        for (i = 3; i < 1024; i++) close(i);   /* not the game's network socket */
        execlp(php, php, "-d", "display_errors=stderr", "-d", "memory_limit=512M", "-d", "phar.readonly=1", start, (char *)NULL);
        fprintf(stderr, "could not start %s\n", php);
        _exit(127);
    }
    close(in_p[0]);
    close(out_p[1]);
    if (pid < 0) { pid = 0; close(in_p[1]); close(out_p[0]); return; }
    to_php = in_p[1];
    from_php = out_p[0];
    fcntl(to_php, F_SETFD, FD_CLOEXEC);
    fcntl(from_php, F_SETFD, FD_CLOEXEC);
#endif
    n_cmds = 0;
    snprintf(max, sizeof(max), "%d", props.max_players);
    snprintf(port, sizeof(port), "%d", props.port);
    f[0] = "start"; f[1] = home_dir; f[2] = props.server_name; f[3] = port; f[4] = max;
    f[5] = SERVER_VERSION; f[6] = props.level_name;
    if (!call(START_MS, 7, f)) {
        if (!pid) log_err("PocketMine plugins need PHP 8: put it at bin/php in the server folder, or install php-cli.");
        return;
    }
}

void pm_stop(void) {
    const char *f[1] = {"Q"};
    if (pid <= 0) return;
    call(TIMEOUT_MS, 1, f);
    shut(NULL);
}

void pm_reload(void) {
    pm_stop();
    pm_start(NULL);
}

void pm_tick(void) {
    const char *f[1] = {"T"};
    if (pid > 0) call(TIMEOUT_MS, 1, f);
}

/* 0 = cancelled, 1 = go on, 2 = go on with changed text (copied to out) */
int pm_event(const char *event, const char *player, const char *text, char *out, size_t size) {
    const char *f[4];
    int code;
    if (pid <= 0 || busy) return 1;
    f[0] = "E"; f[1] = event; f[2] = player ? player : ""; f[3] = text ? text : "";
    if (!call(TIMEOUT_MS, 4, f) || n_result < 2) return 1;
    code = atoi(result[1]);
    if (code == 2 && out && size && n_result >= 3) snprintf(out, size, "%s", result[2]);
    return code;
}

int pm_command_permission(const char *name) {
    int i;
    for (i = 0; i < n_cmds; i++) if (!strcasecmp(cmds[i].name, name)) return cmds[i].op;
    return -1;
}

int pm_command(void *sender, const char *name, const char *args) {
    const char *f[4];
    if (pm_command_permission(name) < 0 || busy) return 0;
    f[0] = "X"; f[1] = sender ? player_name(sender) : ""; f[2] = name; f[3] = args ? args : "";
    return call(TIMEOUT_MS, 4, f) && n_result >= 2 && atoi(result[1]);
}

/* a new world from a plugin's generator (registered name): 1 made, 0 failed, -1 no plugin has that generator */
int pm_generate(const char *folder, int seed, const char *generator) {
    char sd[16];
    const char *f[4];
    if (busy || pid <= 0) return -1;
    snprintf(sd, sizeof(sd), "%d", seed);
    f[0] = "G"; f[1] = folder; f[2] = sd; f[3] = generator;
    return call(TIMEOUT_MS, 4, f) && n_result >= 2 ? atoi(result[1]) : -1;
}

void pm_help(int op, void (*line)(void *ctx, const char *text), void *ctx) {
    int i;
    char buf[256];
    for (i = 0; i < n_cmds; i++) {
        if (cmds[i].op && !op) continue;
        snprintf(buf, sizeof(buf), "/%s - %s", cmds[i].name, cmds[i].desc[0] ? cmds[i].desc : cmds[i].usage);
        line(ctx, buf);
    }
}

/* the plugin commands this player may use (each command checks its own permission): PHP is asked */
void pm_help_for(void *sender, void (*line)(void *ctx, const char *text), void *ctx) {
    const char *f[2];
    char allowed[8192], buf[256], name[64];
    int i;
    if (!sender || busy || pid <= 0) { pm_help(!sender || is_op(sender), line, ctx); return; }
    f[0] = "H"; f[1] = player_name(sender);
    if (!call(TIMEOUT_MS, 2, f) || n_result < 2) { pm_help(is_op(sender), line, ctx); return; }
    snprintf(allowed, sizeof(allowed), " %s ", result[1]);
    for (i = 0; i < n_cmds; i++) {
        snprintf(name, sizeof(name), " %s ", cmds[i].name);
        if (!strcasestr(allowed, name)) continue;
        snprintf(buf, sizeof(buf), "/%s - %s", cmds[i].name, cmds[i].desc[0] ? cmds[i].desc : cmds[i].usage);
        line(ctx, buf);
    }
}

void pm_list(char *out, int size) {
    const char *f[1] = {"L"};
    out[0] = '\0';
    if (pid > 0 && call(TIMEOUT_MS, 1, f) && n_result >= 2) snprintf(out, (size_t)size, "%s", result[1]);
}
