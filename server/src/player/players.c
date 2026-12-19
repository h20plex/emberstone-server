/* Joins, leaves and players/<name>.json */
#include "server.h"
#include <ctype.h>
#include <sys/stat.h>

#include "plugins.h"

#define MAX_TRACKED MAX_PLAYERS_LIMIT

static struct {
    void *player;
    char name[32];
    float pos[3];
} tracked[MAX_TRACKED];

static void json_escape(char *out, size_t size, const char *in) {
    size_t o = 0;
    for (; *in && o + 7 < size; in++) {
        unsigned char c = (unsigned char)*in;
        if (c == '"' || c == '\\') { out[o++] = '\\'; out[o++] = (char)c; }
        else if (c < 0x20) o += (size_t)snprintf(out + o, size - o, "\\u%04x", c);
        else out[o++] = (char)c;
    }
    out[o] = '\0';
}

/* players/<name>.json, with only letters, digits, - and _ in the file name */
int player_file(char *out, size_t size, const char *player) {
    char dir[1100], safe[32];
    size_t k;
    home_file(dir, sizeof(dir), "players");
    mkdir_p(dir);
    for (k = 0; player[k] && k < sizeof(safe) - 1; k++) {
        char c = player[k];
        safe[k] = (isalnum((unsigned char)c) || c == '-' || c == '_') ? c : '_';
    }
    safe[k] = '\0';
    if (!safe[0]) return 0;
    snprintf(out, size, "%s/%s.json", dir, safe);
    return 1;
}

static void write_file(int i, int online) {
    char path[1200], name[80], ts[32];
    FILE *f;
    time_t now = time(NULL);
    struct tm tmv;
    int mode;
    char spawn[160];
    int has_spawn;
    if (!player_file(path, sizeof(path), tracked[i].name)) return;
    has_spawn = player_spawn_line(tracked[i].name, spawn, sizeof(spawn));   /* read before the file is emptied */
    f = fopen(path, "w");
    if (!f) return;
    localtime_r(&now, &tmv);
    strftime(ts, sizeof(ts), "%Y-%m-%d %H:%M:%S", &tmv);
    json_escape(name, sizeof(name), tracked[i].name);
    mode = gamemode_stored(tracked[i].name);   /* their own mode, even while force-gamemode is on */
    fprintf(f, "{\n");
    fprintf(f, "  \"name\": \"%s\",\n", name);
    fprintf(f, "  \"online\": %s,\n", online ? "true" : "false");
    fprintf(f, "  \"last_seen\": \"%s\",\n", ts);
    fprintf(f, "  \"position\": [%.1f, %.1f, %.1f],\n", tracked[i].pos[0], tracked[i].pos[1], tracked[i].pos[2]);
    fprintf(f, "  \"op\": %s,\n", op_find(tracked[i].name) >= 0 ? "true" : "false");
    fprintf(f, "  \"gamemode\": \"%s\"", mode == 1 ? "creative" : mode == 0 ? "survival" : "world default");
    if (has_spawn) fprintf(f, ",\n  \"spawn\": \"%s\"", spawn);   /* their own respawn point (spawns.c) */
    fprintf(f, "\n}\n");
    fclose(f);
}

typedef struct { int joined[MAX_TRACKED]; int n; } join_list_t;

static void join_cb(void *p, void *ctx) {
    join_list_t *j = (join_list_t *)ctx;
    int i, free_i = -1;
    for (i = 0; i < MAX_TRACKED; i++) {
        if (tracked[i].player == p) return;
        if (!tracked[i].player && free_i < 0) free_i = i;
    }
    if (free_i < 0) return;
    tracked[free_i].player = p;
    snprintf(tracked[free_i].name, sizeof(tracked[free_i].name), "%s", player_name(p));
    player_feet(p, tracked[free_i].pos);
    j->joined[j->n++] = free_i;
}

/* join-message: {player} {online} {max} {server}, &-colors, \\n = new line */
static void join_message(void *p, const char *name) {
    char text[512], *line, *next;
    const char *s = props.join_message;
    size_t o = 0;
    while (*s && o < sizeof(text) - 64) {
        if (!strncmp(s, "{player}", 8)) { o += snprintf(text + o, sizeof(text) - o, "%s", name); s += 8; }
        else if (!strncmp(s, "{online}", 8)) { o += snprintf(text + o, sizeof(text) - o, "%d", players_online()); s += 8; }
        else if (!strncmp(s, "{max}", 5)) { o += snprintf(text + o, sizeof(text) - o, "%d", props.max_players); s += 5; }
        else if (!strncmp(s, "{server}", 8)) { o += snprintf(text + o, sizeof(text) - o, "%s", props.server_name); s += 8; }
        else if (s[0] == '&' && s[1] && strchr("0123456789abcdefklmnor", s[1])) { text[o++] = '\xc2'; text[o++] = '\xa7'; text[o++] = s[1]; s += 2; }
        else if (s[0] == '\\' && s[1] == 'n') { text[o++] = '\n'; s += 2; }
        else text[o++] = *s++;
    }
    text[o] = '\0';
    for (line = text; line; line = next) {
        next = strchr(line, '\n');
        if (next) *next++ = '\0';
        if (*line) player_message(p, line);
    }
}

void players_update(void) {
    join_list_t j;
    int i;
    /* leaves */
    for (i = 0; i < MAX_TRACKED; i++) {
        if (!tracked[i].player) continue;
        if (player_in_world(tracked[i].player)) { player_feet(tracked[i].player, tracked[i].pos); continue; }
        tracked[i].player = NULL;
        write_file(i, 0);
        log_warn("%s left (%d online)", tracked[i].name, players_online());
        plugins_event("leave", tracked[i].name, NULL);
    }
    /* joins */
    j.n = 0;
    players_each(join_cb, &j);
    for (i = 0; i < j.n; i++) {
        int k = j.joined[i];
        char ip[32];
        void *p = player_find(tracked[k].name);
        write_file(k, 1);
        if (p && player_ip(p, ip, sizeof(ip))) log_good("%s joined from %s (%d online)", tracked[k].name, ip, players_online());
        else log_good("%s joined (%d online)", tracked[k].name, players_online());
        spawns_entered(p);
        plugins_event("join", tracked[k].name, NULL);
        if (p && props.join_message[0] && player_in_world(p)) join_message(p, tracked[k].name);
    }
}

void players_save_all(int online) {
    int i;
    for (i = 0; i < MAX_TRACKED; i++) {
        if (!tracked[i].player) continue;
        if (player_in_world(tracked[i].player)) player_feet(tracked[i].player, tracked[i].pos);
        write_file(i, online);
    }
}
