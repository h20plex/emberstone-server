/* Each player's own respawn point: PocketMine's Player::setSpawn, /spawnpoint and beds.

   A respawn point is a world and a block, kept in players/<name>.json as
   "spawn": "<world> <x> <y> <z> <bed 0/1>". The game only knows one point per
   player and not which world it is in, so after the game respawns someone we
   move them to theirs (into another world if need be). A bed point is dropped
   when the bed is gone, as in vanilla. */
#include "../server.h"
#include "../plugin/plugins.h"
#include <math.h>

#define MAX_SPAWNS 256
typedef struct { char name[32]; int known, set, bed, x, y, z; char world[64]; } spawn_t;
static spawn_t spawns[MAX_SPAWNS];
static int n_spawns;
static int ourselves;   /* we are the ones calling setRespawnPosition */
static void (*orig_set_respawn)(void *player, const int *pos);

/* "key": "value" from a line */
static int json_text(const char *line, const char *key, char *out, size_t size) {
    const char *p = strstr(line, key), *e;
    if (!p) return 0;
    p = strchr(p + strlen(key), ':');
    if (!p || !(p = strchr(p, '"')) || !(e = strchr(++p, '"'))) return 0;
    snprintf(out, size, "%.*s", (int)(e - p), p);
    return 1;
}

/* write (or with value NULL, remove) one "key": "value" line of a player's file */
static void save_line(const char *name, const char *key, const char *value) {
    static char lines[200][1024];
    char path[1200], tmp[1220], quoted[80];
    FILE *in, *out;
    int n = 0, i, last = -1, close = -1;
    if (!player_file(path, sizeof(path), name)) return;
    snprintf(quoted, sizeof(quoted), "\"%s\"", key);
    if ((in = fopen(path, "r"))) {
        while (n < 200 && fgets(lines[n], sizeof(lines[0]), in)) {
            if (strstr(lines[n], quoted)) continue;   /* the old value */
            n++;
        }
        fclose(in);
    }
    for (i = 0; i < n; i++) if (lines[i][0] == '}') { close = i; break; }
    if (close < 0) {   /* no file yet (or not one of ours) */
        n = 0;
        snprintf(lines[n++], sizeof(lines[0]), "{\n");
        snprintf(lines[n++], sizeof(lines[0]), "  \"name\": \"%s\"\n", name);
        close = n;
        snprintf(lines[n++], sizeof(lines[0]), "}\n");
    }
    for (i = close - 1; i > 0; i--) if (strchr(lines[i], '"')) { last = i; break; }
    if (last >= 0) {   /* the last value: a comma only if another follows */
        char *e = lines[last] + strlen(lines[last]);
        while (e > lines[last] && (e[-1] == '\n' || e[-1] == ' ' || e[-1] == ',')) e--;
        snprintf(e, sizeof(lines[0]) - (size_t)(e - lines[last]), "%s\n", value ? "," : "");
    }
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    if (!(out = fopen(tmp, "w"))) { log_err("Could not write %s", path); return; }
    for (i = 0; i < n; i++) {
        if (i == close && value) fprintf(out, "  \"%s\": \"%s\"\n", key, value);
        fputs(lines[i], out);
    }
    fclose(out);
    rename(tmp, path);
}

static spawn_t *find(const char *name) {
    int i;
    char path[1200], line[1024], v[200];
    FILE *f;
    spawn_t *s;
    for (i = 0; i < n_spawns; i++) if (!strcasecmp(spawns[i].name, name)) return &spawns[i];
    if (n_spawns == MAX_SPAWNS) {   /* forget the oldest (it is read again when needed) */
        memmove(&spawns[0], &spawns[1], sizeof(spawns[0]) * (MAX_SPAWNS - 1));
        n_spawns--;
    }
    s = &spawns[n_spawns++];
    memset(s, 0, sizeof(*s));
    snprintf(s->name, sizeof(s->name), "%s", name);
    s->known = 1;
    if (player_file(path, sizeof(path), name) && (f = fopen(path, "r"))) {
        while (fgets(line, sizeof(line), f)) {
            if (json_text(line, "\"spawn\"", v, sizeof(v))) {
                char w[64];
                int x, y, z, bed = 0;
                if (sscanf(v, "%63s %d %d %d %d", w, &x, &y, &z, &bed) >= 4) {
                    snprintf(s->world, sizeof(s->world), "%s", w);
                    s->x = x; s->y = y; s->z = z; s->bed = bed; s->set = 1;
                }
            }
        }
        fclose(f);
    }
    return s;
}

/* their own respawn point: 1 = there is one */
int player_spawn_get(const char *name, char *world, size_t size, int *x, int *y, int *z) {
    spawn_t *s = find(name);
    if (!s->set) return 0;
    if (world) snprintf(world, size, "%s", s->world);
    *x = s->x; *y = s->y; *z = s->z;
    return 1;
}

/* "<world> x y z bed" for the player's file: 1 = there is one */
int player_spawn_line(const char *name, char *out, size_t size) {
    spawn_t *s = find(name);
    if (!s->set) return 0;
    snprintf(out, size, "%s %d %d %d %d", s->world, s->x, s->y, s->z, s->bed);
    return 1;
}

/* the game's own point, for when they respawn in that world */
static void tell_game(void *p, spawn_t *s) {
    int at[3];
    if (!p) return;
    if (s->set && world_find(s->world) == player_world(p)) { at[0] = s->x; at[1] = s->y; at[2] = s->z; }
    else if (!world_spawn_of(player_world(p), at) || at[1] > 127) return;   /* none here: the world's spawn (once it is known), not one from another world */
    ourselves = 1;
    player_set_spawn(p, at[0], at[1], at[2]);
    ourselves = 0;
}

static void *online(const char *name) {
    void *p = player_find(name);
    return p && !strcasecmp(player_name(p), name) ? p : NULL;
}

/* world NULL or "": no point of their own (the world's spawn) */
void player_spawn_set(const char *name, const char *world, int x, int y, int z, int bed) {
    spawn_t *s = find(name);
    char v[200];
    if (!world || !world[0]) {
        if (!s->set) return;
        s->set = 0;
        save_line(name, "spawn", NULL);
        return;
    }
    snprintf(s->world, sizeof(s->world), "%s", world);
    s->x = x; s->y = y; s->z = z; s->bed = bed; s->set = 1;
    snprintf(v, sizeof(v), "%s %d %d %d %d", world, x, y, z, bed);
    save_line(name, "spawn", v);
    tell_game(online(name), s);
}

/* a bed next to the point? */
static int bed_near(void *p, int x, int y, int z) {
    int dx, dy, dz, data;
    for (dy = -1; dy <= 1; dy++)
        for (dx = -1; dx <= 1; dx++)
            for (dz = -1; dz <= 1; dz++)
                if (block_at(p, x + dx, y + dy, z + dz, &data) == 26) return 1;
    return 0;
}

/* the game sets a respawn point: a bed (it also calls this when setting the world's spawn: ignored) */
static void set_respawn_hook(void *p, const int *pos) {
    orig_set_respawn(p, pos);
    if (ourselves || !p || !pos) return;
    if (!bed_near(p, pos[0], pos[1], pos[2])) return;
    {
        const char *folder = world_folder_at(player_world(p));
        spawn_t *s = find(player_name(p));
        if (s->set && s->bed && s->x == pos[0] && s->y == pos[1] && s->z == pos[2] && !strcmp(s->world, folder)) return;
        player_spawn_set(player_name(p), folder, pos[0], pos[1], pos[2], 1);
    }
}

void spawns_install(void) {
    void *f = game_sym("_ZN6Player18setRespawnPositionERK7TilePos");
    if (f) orig_set_respawn = (void (*)(void *, const int *))hook_install_stub(f, (void *)set_respawn_hook);
    if (!orig_set_respawn) log_warn("Players' own respawn points are off (the game's function wasn't found)");
}

/* joining or changing world: the game gets their point if it is in this world */
void spawns_entered(void *p) {
    if (p) tell_game(p, find(player_name(p)));
}

/* before the game respawns them */
void spawns_before_respawn(void *p) {
    spawn_t *s;
    if (!p) return;
    s = find(player_name(p));
    tell_game(p, s);
}

/* send them somewhere, into another world if need be */
static void send_to(void *p, int w, float x, float y, float z) {
    if (w == player_world(p)) {
        if (!world_hold_teleport(p, w, 0, x, y, z, 0, 0, 0)) player_teleport(p, x, y, z);
    } else if (!world_hold_teleport(p, w, 1, x, y, z, 0, 0, 0)) {
        player_move_world(p, w, x, y, z);
    }
}

/* after the game respawned them (at the world's spawn or the point it knows): their own point, the
   respawn event (plugins may move it), then there */
void spawns_after_respawn(void *p) {
    spawn_t *s;
    float f[3], to[3];
    int w, target_w;
    char ev[200], out[200];
    if (!p) return;
    s = find(player_name(p));
    player_feet(p, f);
    w = player_world(p);
    target_w = w;
    memcpy(to, f, sizeof(f));
    if (s->set) {
        int sw = world_find(s->world);
        if (sw < 0) sw = world_load(s->world, 0, 0, 0);   /* saved but not loaded */
        if (sw < 0) {
            log_warn("%s's respawn point is in world %s, which isn't there: the world's spawn is used", player_name(p), s->world);
        } else if (s->bed && sw == w && !bed_near(p, s->x, s->y, s->z)) {
            player_message(p, "\xc2\xa7" "eYour home bed was missing or obstructed");
            player_spawn_set(player_name(p), NULL, 0, 0, 0, 0);
        } else {
            target_w = sw;
            to[0] = s->x + 0.5f; to[1] = (float)s->y + (s->bed ? 0.6f : 0.0f); to[2] = s->z + 0.5f;
        }
    }
    if (plugins_listen("respawn")) {   /* PlayerRespawnEvent: setRespawnPosition */
        snprintf(ev, sizeof(ev), "%.3f %.3f %.3f %s", to[0], to[1], to[2], world_folder_at(target_w));
        if (plugins_event_ex("respawn", player_name(p), ev, out, sizeof(out)) == 2) {
            float x, y, z;
            char folder[64] = "";
            if (sscanf(out, "%f %f %f %63s", &x, &y, &z, folder) >= 3) {
                int nw = folder[0] ? world_find(folder) : target_w;
                if (nw < 0 && folder[0]) nw = world_load(folder, 0, 0, 0);
                if (nw >= 0) { target_w = nw; to[0] = x; to[1] = y; to[2] = z; }
            }
        }
    }
    if (target_w != w || fabsf(to[0] - f[0]) > 0.6f || fabsf(to[1] - f[1]) > 1.1f || fabsf(to[2] - f[2]) > 0.6f) {
        move_guard_grace(p);
        send_to(p, target_w, to[0], to[1], to[2]);
    }
}
