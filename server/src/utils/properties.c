/* server.properties: one table describes every setting, its comment and how
   it is read, so adding a setting is one line in settings[]. */
#include "server.h"
#include <strings.h>
#include <unistd.h>
#include <sys/stat.h>

#define DEFAULT_PORT        19132
#define DEFAULT_MAX_PLAYERS 5

properties_t props;

typedef enum { T_TEXT, T_INT, T_BOOL, T_MODE, T_DIFFICULTY, T_LEVEL_TYPE } kind_t;

typedef struct {
    const char *key;
    kind_t kind;
    void *value;           /* char[64] for T_TEXT, int otherwise */
    const char *fallback;  /* default, written like it is in the file */
    const char *help;
    int seen;
    int size;              /* T_TEXT buffer size (0 = 64) */
} setting_t;

static setting_t settings[] = {
    {"server-name",   T_TEXT,       props.server_name,    "Emberstone Server", "name shown in players' world list"},
    {"server-port",   T_INT,        &props.port,          "19132",    "UDP port players connect to"},
    {"max-players",   T_INT,        &props.max_players,   "5",        "how many players can be on at once"},
    {"level-name",    T_TEXT,       props.level_name,     "world",    "folder in worlds/ (a new world is made if it does not exist)"},
    {"level-seed",    T_TEXT,       props.level_seed,     "",         "seed for NEW worlds (empty = random; words work too)"},
    {"level-type",    T_LEVEL_TYPE, &props.level_type,    "infinite", "NEW worlds: infinite, flat or old (the small 256x256 kind)"},
    {"gamemode",      T_MODE,       &props.gamemode,      "survival", "survival|creative for NEW worlds and players without their own mode"},
    {"force-gamemode",T_BOOL,       &props.force_gamemode,"false",    "true = everyone plays in `gamemode` (per-player modes are ignored)"},
    {"difficulty",    T_DIFFICULTY, &props.difficulty,    "normal",   "peaceful, easy, normal or hard"},
    {"spawn-protection", T_INT,     &props.spawn_protection, "16",    "blocks around spawn only ops can change (0 = off; off while there are no ops)"},
    {"pvp",           T_BOOL,       &props.pvp,           "true",     "false = players can't hurt each other (mobs still can)"},
    {"spawn-mobs",    T_BOOL,       &props.spawn_mobs,    "true",     "monsters spawn by themselves (spawn eggs still work)"},
    {"spawn-animals", T_BOOL,       &props.spawn_animals, "true",     "animals spawn by themselves (spawn eggs still work)"},
    {"white-list",    T_BOOL,       &props.white_list,    "false",    "true = only names in white-list.txt (and ops) can join"},
    {"plugins",       T_TEXT,       props.plugins,        "both",     "which plugins load: both (Lua and PocketMine), lua, php or none"},
    {"allow-flight",  T_BOOL,       &props.allow_flight,  "false",    "true = Survival players may fly (flying mods); false = they're put back on the ground"},
    {"join-message",  T_TEXT,       props.join_message,   "",         "told to each player who joins (empty = none); {player} {online} {max} {server}, &a colors, \\n new line", 0, sizeof(props.join_message)},
    {"enable-query",  T_BOOL,       &props.enable_query,  "false",    "true = server-list sites and tools can ask for the name, players and version (GameSpy4 query, same port)"},
    {"enable-rcon",   T_BOOL,       &props.enable_rcon,   "false",    "true = remote console: run commands from another program with rcon.password"},
    {"rcon.port",     T_INT,        &props.rcon_port,     "19132",    "TCP port for the remote console"},
    {"rcon.password", T_TEXT,       props.rcon_password,  "",         "remote console password (empty = one is made for you when rcon is on)"},
};
#define N_SETTINGS (sizeof(settings) / sizeof(settings[0]))

static const char *difficulty_names[] = {"peaceful", "easy", "normal", "hard"};
static const char *level_type_names[] = {"old", "infinite", "flat"};

const char *difficulty_name(int d) { return d >= 0 && d <= 3 ? difficulty_names[d] : "?"; }

static int pick(const char *val, const char **names, int n, const char *const *aliases, int *out) {
    int i;
    char *end;
    long v = strtol(val, &end, 10);
    if (*val && !*end && v >= 0 && v < n) { *out = (int)v; return 1; }
    for (i = 0; i < n; i++) if (!strcasecmp(val, names[i])) { *out = i; return 1; }
    for (i = 0; aliases && aliases[i]; i += 2)
        if (!strcasecmp(val, aliases[i])) return pick(aliases[i + 1], names, n, NULL, out);
    return 0;
}

/* 1 = understood */
static int parse(setting_t *s, const char *val) {
    static const char *bools[] = {"false", "true"};
    static const char *bool_aliases[] = {"off", "false", "no", "false", "on", "true", "yes", "true", NULL};
    static const char *modes[] = {"survival", "creative"};
    static const char *type_aliases[] = {"default", "infinite", "legacy", "old", "limited", "old", NULL};
    switch (s->kind) {
    case T_TEXT: snprintf((char *)s->value, s->size ? (size_t)s->size : 64, "%s", val); return 1;
    case T_INT: {
        char *end;
        long v = strtol(val, &end, 10);
        if (!*val || *end) return 0;
        *(int *)s->value = (int)v;
        return 1;
    }
    case T_BOOL:       return pick(val, bools, 2, bool_aliases, (int *)s->value);
    case T_MODE:       return pick(val, modes, 2, NULL, (int *)s->value);
    case T_DIFFICULTY: return pick(val, difficulty_names, 4, NULL, (int *)s->value);
    case T_LEVEL_TYPE: return pick(val, level_type_names, 3, type_aliases, (int *)s->value);
    }
    return 0;
}

int difficulty_parse(const char *s) {
    int d;
    return pick(s, difficulty_names, 4, NULL, &d) ? d : -1;
}

static void write_value(FILE *f, setting_t *s) {
    int v = s->kind == T_TEXT ? 0 : *(int *)s->value;
    switch (s->kind) {
    case T_TEXT:       fprintf(f, "%s", (char *)s->value); break;
    case T_INT:        fprintf(f, "%d", v); break;
    case T_BOOL:       fprintf(f, "%s", v ? "true" : "false"); break;
    case T_MODE:       fprintf(f, "%s", v ? "creative" : "survival"); break;
    case T_DIFFICULTY: fprintf(f, "%s", difficulty_name(v)); break;
    case T_LEVEL_TYPE: fprintf(f, "%s", level_type_names[v]); break;
    }
}

/* settings Emberstone doesn't use (PocketMine's motd, enable-query...): kept as they are, for plugins */
#define MAX_EXTRA 32
static struct { char key[64], val[192]; } extra[MAX_EXTRA];
static int n_extra;

void properties_save(void) {
    char path[1100];
    FILE *f;
    size_t i;
    home_file(path, sizeof(path), "server.properties");
    f = fopen(path, "w");
    if (!f) { log_err("Could not write %s", path); return; }
    fprintf(f, "# Emberstone Server settings (restart the server after changing)\n");
    for (i = 0; i < N_SETTINGS; i++) fprintf(f, "# %-14s %s\n", settings[i].key, settings[i].help);
    for (i = 0; i < N_SETTINGS; i++) {
        fprintf(f, "%s=", settings[i].key);
        write_value(f, &settings[i]);
        fputc('\n', f);
    }
    for (i = 0; i < (size_t)n_extra; i++) fprintf(f, "%s=%s\n", extra[i].key, extra[i].val);
    fclose(f);
}

/* a setting as written in server.properties: 1 = there is one */
int properties_get(const char *key, char *out, size_t size) {
    size_t i;
    int k;
    for (i = 0; i < N_SETTINGS; i++) {
        setting_t *s = &settings[i];
        int v;
        if (strcmp(key, s->key)) continue;
        v = s->kind == T_TEXT ? 0 : *(int *)s->value;
        switch (s->kind) {
        case T_TEXT:       snprintf(out, size, "%s", (char *)s->value); break;
        case T_INT:        snprintf(out, size, "%d", v); break;
        case T_BOOL:       snprintf(out, size, "%s", v ? "true" : "false"); break;
        case T_MODE:       snprintf(out, size, "%s", v ? "creative" : "survival"); break;
        case T_DIFFICULTY: snprintf(out, size, "%s", difficulty_name(v)); break;
        case T_LEVEL_TYPE: snprintf(out, size, "%s", level_type_names[v]); break;
        }
        return 1;
    }
    for (k = 0; k < n_extra; k++) if (!strcmp(extra[k].key, key)) { snprintf(out, size, "%s", extra[k].val); return 1; }
    return 0;
}

/* a plugin changes a setting (Server::setConfigString/Int/Bool): saved at once, and used at once where the
   server can (difficulty, pvp, white-list, spawn-protection, mobs, the name in the world list, force-gamemode).
   1 = done, 0 = kept but Emberstone doesn't use it, -1 = not a valid value */
int properties_set(const char *key, const char *val) {
    size_t i;
    int k;
    for (i = 0; i < N_SETTINGS; i++) {
        setting_t *s = &settings[i];
        char old[256];
        if (strcmp(key, s->key)) continue;
        if (s->kind == T_TEXT) snprintf(old, sizeof(old), "%s", (char *)s->value);
        else memcpy(old, s->value, sizeof(int));
        if (!parse(s, val)) {   /* back as it was */
            if (s->kind == T_TEXT) parse(s, old);
            else memcpy(s->value, old, sizeof(int));
            return -1;
        }
        if (!strcmp(key, "difficulty")) rules_set_difficulty(props.difficulty);
        else if (!strcmp(key, "server-name")) world_set_name(props.server_name);
        properties_save();
        return 1;
    }
    for (k = 0; k < n_extra && strcmp(extra[k].key, key); k++) {}
    if (k == n_extra) {
        if (n_extra == MAX_EXTRA || !*key || strchr(key, '=') || strchr(key, '\n')) return -1;
        n_extra++;
    }
    snprintf(extra[k].key, sizeof(extra[k].key), "%s", key);
    snprintf(extra[k].val, sizeof(extra[k].val), "%s", val);
    for (i = 0; extra[k].val[i]; i++) if (extra[k].val[i] == '\n' || extra[k].val[i] == '\r') extra[k].val[i] = ' ';
    properties_save();
    return 0;
}

static void trim(char *s) {
    size_t n = strlen(s);
    while (n && (s[n - 1] == '\n' || s[n - 1] == '\r' || s[n - 1] == ' ')) s[--n] = '\0';
}

static int plain_folder_name(const char *s) {
    if (!*s || !strcmp(s, ".") || !strcmp(s, "..")) return 0;
    for (; *s; s++) if (*s == '/' || *s == '\\') return 0;
    return 1;
}

void properties_load(void) {
    char path[1100], line[512];
    FILE *f;
    int missing = 0;
    size_t i;

    for (i = 0; i < N_SETTINGS; i++) { settings[i].seen = 0; parse(&settings[i], settings[i].fallback); }
    n_extra = 0;

    home_file(path, sizeof(path), "server.properties");
    f = fopen(path, "r");
    if (f) {
        while (fgets(line, sizeof(line), f)) {
            char *eq, *val;
            trim(line);
            if (line[0] == '#' || !(eq = strchr(line, '='))) continue;
            *eq = '\0';
            val = eq + 1;
            for (i = 0; i < N_SETTINGS && strcmp(line, settings[i].key); i++) {}
            if (i == N_SETTINGS && n_extra < MAX_EXTRA && line[0]) {   /* not ours: kept */
                snprintf(extra[n_extra].key, sizeof(extra[0].key), "%s", line);
                snprintf(extra[n_extra].val, sizeof(extra[0].val), "%s", val);
                n_extra++;
                continue;
            }
            for (i = 0; i < N_SETTINGS; i++) {
                if (strcmp(line, settings[i].key)) continue;
                settings[i].seen = 1;
                if (settings[i].kind == T_TEXT && !*val && strcmp(settings[i].key, "level-seed")) break;
                if (!parse(&settings[i], val)) {
                    log_warn("server.properties: \"%s\" is not a valid %s, using %s", val, line, settings[i].fallback);
                    parse(&settings[i], settings[i].fallback);
                }
                break;
            }
        }
        fclose(f);
    }
    for (i = 0; i < N_SETTINGS; i++) if (!settings[i].seen) missing = 1;

    if (props.port < 1 || props.port > 65535) {
        log_warn("server-port must be 1-65535, using %d", DEFAULT_PORT);
        props.port = DEFAULT_PORT;
    }
    if (props.max_players < 1 || props.max_players > MAX_PLAYERS_LIMIT) {
        log_warn("max-players must be 1-%d, using %d", MAX_PLAYERS_LIMIT, DEFAULT_MAX_PLAYERS);
        props.max_players = DEFAULT_MAX_PLAYERS;
    }
    if (props.rcon_port < 1 || props.rcon_port > 65535) {
        log_warn("rcon.port must be 1-65535, using %d", props.port);
        props.rcon_port = props.port;
    }
    if (props.enable_rcon && strlen(props.rcon_password) < 8) {   /* like PocketMine: make one */
        static const char abc[] = "abcdefghijkmnpqrstuvwxyzABCDEFGHJKLMNPQRSTUVWXYZ23456789";
        unsigned char r[12];
        if (nc_random(r, sizeof(r))) {
            for (i = 0; i < sizeof(r); i++) props.rcon_password[i] = abc[r[i] % (sizeof(abc) - 1)];
            props.rcon_password[sizeof(r)] = '\0';
            if (missing == 0) missing = 2;
            log_warn("rcon.password was empty or shorter than 8 letters: made a new one (see server.properties)");
        } else {
            log_err("Could not make an rcon password; the remote console stays off");
            props.enable_rcon = 0;
        }
    }
    if (!plain_folder_name(props.level_name)) {
        log_warn("level-name must be a plain folder name, using \"world\"");
        snprintf(props.level_name, sizeof(props.level_name), "world");
    }
    if (missing) properties_save();   /* adds new settings with their defaults, keeps the user's values */

    /* worlds/ is the real folder; the game finds it through .engine */
    {
        char link[1100], dir[1100];
        struct stat st;
        home_file(dir, sizeof(dir), "worlds");
        mkdir_p(dir);
        home_file(dir, sizeof(dir), ".engine/games/com.mojang");
        mkdir_p(dir);
        home_file(link, sizeof(link), ".engine/games/com.mojang/minecraftWorlds");
#ifdef _WIN32
        (void)st; (void)link;   /* the game is pointed at worlds/ directly (game.c) */
        if (0)
#else
        if (lstat(link, &st) != 0 && symlink("../../../worlds", link) != 0)
#endif
            log_warn("Could not link the worlds folder for the game");
    }
}

/* Java's String.hashCode, so word seeds behave like Java's */
int seed_from_text(const char *s) {
    char *end;
    long v;
    int h = 0;
    if (!*s) return (int)(time(NULL) ^ (uintptr_t)&h);
    v = strtol(s, &end, 10);
    if (!*end) return (int)v;
    for (; *s; s++) h = 31 * h + (unsigned char)*s;
    return h;
}
