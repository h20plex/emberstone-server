/*
    Chat and commands.

    Player chat arrives in ServerNetworkHandler::handle(TextPacket); it is
    hooked so chat shows in the server window, plugins can see or block it,
    and "/..." lines run as commands (the game itself ignores them).
    The server window runs the same commands with full power.
*/
#include "server.h"
#include <math.h>
#include "plugins.h"
#include <ctype.h>
#include <strings.h>

#define TEXTPACKET_TYPE     0xd     /* 1 = chat */
#define TEXTPACKET_SOURCE   0x10    /* std::string */
#define TEXTPACKET_MESSAGE  0x14    /* std::string */
#define DAY_LENGTH          19200   /* Java is 24000 */
#define MAX_ARGS            10

static hook_t hook_text;

static const char *cstr(void *android_string) {
    const char *s = *(const char **)android_string;
    return s ? s : "";
}

/* The game puts the sender's name in the chat packet itself, and Mojang's
   server showed whatever name it said: anyone could chat as anyone. The
   server now uses the name of the connection the message came from, and
   cleans the text (length, control characters). Only chat (type 1) is
   accepted from players. */
#define MAX_CHAT 255
static void text_hook(void *handler, void *guid, void *packet) {
    char msg[MAX_CHAT + 1];
    const char *raw, *who;
    void *p;
    size_t i, n = 0;
    if (*((unsigned char *)packet + TEXTPACKET_TYPE) != 1) return;   /* players only send chat */
    if (!(p = player_from_guid(guid))) return;
    who = player_name(p);
    raw = cstr((char *)packet + TEXTPACKET_MESSAGE);
    for (i = 0; raw[i] && n < MAX_CHAT; i++) {
        unsigned char c = (unsigned char)raw[i];
        if (c < 0x20 || c == 0x7f) continue;                                    /* control characters */
        if (c == 0xc2 && (unsigned char)raw[i + 1] == 0xa7) { i += raw[i + 2] ? 2 : 1; continue; }   /* colour codes */
        msg[n++] = (char)c;
    }
    while (n && msg[n - 1] == ' ') n--;
    msg[n] = '\0';
    if (!n) return;
    if (msg[0] == '/') { command_run(p, msg + 1); return; }
    {
        char line[512];
        int r = plugins_chat(who, msg, line, sizeof(line));
        if (!r) return;   /* a plugin blocked it */
        if (r == 2) {     /* a plugin changed the message or its format */
            broadcast_raw(line);
            log_chat("%s", line);
            return;
        }
    }
    log_chat("<%s> %s", who, msg);
    broadcast_chat(who, msg);
}

void commands_install(void) {
    if (!hook_install(&hook_text, game_sym("_ZN20ServerNetworkHandler6handleERKN6RakNet10RakNetGUIDEP10TextPacket"), (void *)text_hook))
        log_err("Chat commands are off (chat handler not found)");
}

void reply(void *p, const char *fmt, ...) {
    char text[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(text, sizeof(text), fmt, ap);
    va_end(ap);
    if (!p) log_line("%s", text);
    else player_message(p, text);
}

static int split(char *line, char **argv) {
    int argc = 0;
    char *p = line;
    while (*p && argc < MAX_ARGS) {
        while (*p == ' ') *p++ = '\0';
        if (!*p) break;
        argv[argc++] = p;
        while (*p && *p != ' ') p++;
    }
    return argc;
}

static int parse_int(const char *s, int *out) {
    char *end;
    long v = strtol(s, &end, 10);
    if (end == s || *end) return 0;
    *out = (int)v;
    return 1;
}

static int parse_coord(const char *s, float base, float *out) {
    char *end;
    double v;
    if (*s == '~') {
        if (!s[1]) { *out = base; return 1; }
        v = strtod(s + 1, &end);
        if (*end) return 0;
        *out = base + (float)v;
        return 1;
    }
    v = strtod(s, &end);
    if (end == s || *end) return 0;
    *out = (float)v;
    return 1;
}

static int parse_mode(const char *s) {
    if (!strcasecmp(s, "c") || !strcmp(s, "1") || !strcasecmp(s, "creative")) return 1;
    if (!strcasecmp(s, "s") || !strcmp(s, "0") || !strcasecmp(s, "survival")) return 0;
    return -1;
}

/* ---- commands ----
   One table, like PocketMine's command map: name, other names, usage and the
   description help shows. Who may use a command: ops always; everyone else
   only the ones in emberstone.yml "commands-for-everyone". */

typedef void (*cmd_fn)(void *sender, int argc, char **argv, const char *rest);
typedef struct {
    const char *name;
    const char *aliases;   /* space-separated */
    const char *usage;
    const char *desc;
    cmd_fn fn;
} command_t;

static const command_t *find_command(const char *name);
static int is_released(const char *name);
static const command_t commands[];
static const size_t n_commands;

#define TELL(...) reply(sender, __VA_ARGS__)

static void *need_player(void *sender, const char *name) {
    void *p = player_find(name);
    if (!p) TELL("Can't find player %s", name);
    return p;
}

static void usage(void *sender, const char *cmd) {
    const command_t *c = find_command(cmd);
    if (c) TELL("Usage: %s", c->usage);
}

/* ---- help: PocketMine's layout ---- */
typedef struct { char name[32]; char desc[160]; } help_row_t;
typedef struct { help_row_t rows[160]; int n; } help_list_t;

static void help_add(help_list_t *h, const char *name, const char *desc) {
    int i;
    if (h->n >= (int)(sizeof(h->rows) / sizeof(h->rows[0]))) return;
    for (i = 0; i < h->n; i++) if (!strcasecmp(h->rows[i].name, name)) return;
    snprintf(h->rows[h->n].name, sizeof(h->rows[0].name), "%s", name);
    snprintf(h->rows[h->n].desc, sizeof(h->rows[0].desc), "%s", desc);
    h->n++;
}

static void help_plugin_line(void *ctx, const char *text) {   /* "/name - description" */
    char name[32];
    const char *dash = strstr(text, " - ");
    size_t n;
    if (*text == '/') text++;
    n = dash ? (size_t)(dash - text) : strlen(text);
    if (n >= sizeof(name)) n = sizeof(name) - 1;
    memcpy(name, text, n);
    name[n] = '\0';
    help_add((help_list_t *)ctx, name, dash ? dash + 3 : "");
}

static int cmp_rows(const void *a, const void *b) { return strcasecmp(((const help_row_t *)a)->name, ((const help_row_t *)b)->name); }

static void cmd_help(void *sender, int argc, char **argv, const char *rest) {
    static help_list_t h;
    int page = 1, pages, per = sender ? 5 : 1000, i, first;
    size_t k;
    if (argc >= 2 && !parse_int(argv[1], &page)) {   /* /help <command> */
        const command_t *c = find_command(argv[1]);
        const char *name = argv[1][0] == '/' ? argv[1] + 1 : argv[1];
        if (c && may_use(sender, c->name)) {
            if (sender) {
                TELL("\xc2\xa7" "e--------- \xc2\xa7" "fHelp: /%s\xc2\xa7" "e ---------", c->name);
                TELL("\xc2\xa7" "6Description: \xc2\xa7" "f%s", c->desc);
                TELL("\xc2\xa7" "6Usage: \xc2\xa7" "f%s", c->usage);
                if (c->aliases[0]) TELL("\xc2\xa7" "6Aliases: \xc2\xa7" "f%s", c->aliases);
            } else {
                console_raw("\n  \033[33m---------\033[0m Help: /%s \033[33m---------\033[0m\n", c->name);
                console_raw("  \033[33mDescription:\033[0m %s\n  \033[33mUsage:\033[0m %s\n", c->desc, c->usage);
                if (c->aliases[0]) console_raw("  \033[33mAliases:\033[0m %s\n", c->aliases);
                console_raw("\n");
            }
            return;
        }
        h.n = 0;
        plugins_help_for(sender, help_plugin_line, &h);
        for (i = 0; i < h.n; i++) {
            if (strcasecmp(h.rows[i].name, name)) continue;
            TELL("\xc2\xa7" "e--------- \xc2\xa7" "fHelp: /%s\xc2\xa7" "e ---------", h.rows[i].name);
            TELL("\xc2\xa7" "6Description: \xc2\xa7" "f%s", h.rows[i].desc);
            TELL("\xc2\xa7" "6Usage: \xc2\xa7" "f/%s (from a plugin)", h.rows[i].name);
            return;
        }
        TELL("\xc2\xa7" "cNo help for %s", name);
        return;
    }
    h.n = 0;
    for (k = 0; k < n_commands; k++) if (!is_released(commands[k].name) && may_use(sender, commands[k].name)) help_add(&h, commands[k].name, commands[k].desc);
    plugins_help_for(sender, help_plugin_line, &h);
    qsort(h.rows, (size_t)h.n, sizeof(h.rows[0]), cmp_rows);
    pages = (h.n + per - 1) / per;
    if (pages < 1) pages = 1;
    if (page < 1) page = 1;
    if (page > pages) page = pages;
    first = (page - 1) * per;
    if (sender) {
        TELL("--- Showing help page %d of %d (/help <pageNumber>) ---", page, pages);
        for (i = first; i < h.n && i < first + per; i++) TELL("\xc2\xa7" "2/%s: \xc2\xa7" "f%s", h.rows[i].name, h.rows[i].desc);
    } else {
        console_raw("\n  --- Showing help page 1 of 1 (help <command> for more) ---\n");
        for (i = 0; i < h.n; i++) console_raw("  \033[32m/%s:\033[0m %s\n", h.rows[i].name, h.rows[i].desc);
        console_raw("\n");
    }
}

/* ---- players ---- */
static void list_add(void *p, void *ctx) {
    char *buf = (char *)ctx;
    if (buf[0]) strncat(buf, ", ", 399 - strlen(buf));
    strncat(buf, player_name(p), 399 - strlen(buf));
}

static void cmd_list(void *sender, int argc, char **argv, const char *rest) {
    char names[400] = "";
    int n = players_each(list_add, names);
    TELL("There are %d/%d players online:", n, props.max_players);
    if (n) TELL("%s", names);
}

static void cmd_say(void *sender, int argc, char **argv, const char *rest) {
    char msg[300];
    if (!*rest) { usage(sender, "say"); return; }
    snprintf(msg, sizeof(msg), "\xc2\xa7" "d[%s] %s", sender ? player_name(sender) : "Server", rest);
    broadcast_raw(msg);
    log_chat("[%s] %s", sender ? player_name(sender) : "Server", rest);
}

static void cmd_me(void *sender, int argc, char **argv, const char *rest) {
    char msg[300];
    if (!*rest) { usage(sender, "me"); return; }
    snprintf(msg, sizeof(msg), "* %s %s", sender ? player_name(sender) : "Server", rest);
    broadcast_raw(msg);
    log_chat("%s", msg);
}

static void cmd_tell(void *sender, int argc, char **argv, const char *rest) {
    void *p;
    const char *msg;
    char line[300];
    if (argc < 3) { usage(sender, "tell"); return; }
    if (!(p = need_player(sender, argv[1]))) return;
    msg = rest + strlen(argv[1]);
    while (*msg == ' ') msg++;
    if (p == sender) { TELL("\xc2\xa7" "cYou can't send a message to yourself"); return; }
    snprintf(line, sizeof(line), "[%s -> me] %s", sender ? player_name(sender) : "Server", msg);
    player_message(p, line);
    TELL("[me -> %s] %s", player_name(p), msg);
    log_line("[%s -> %s] %s", sender ? player_name(sender) : "Server", player_name(p), msg);
}

static void cmd_kick(void *sender, int argc, char **argv, const char *rest) {
    void *p;
    const char *why;
    if (argc < 2) { usage(sender, "kick"); return; }
    if (!(p = need_player(sender, argv[1]))) return;
    why = rest + strlen(argv[1]);
    while (*why == ' ') why++;
    log_warn("Kicked %s%s%s", player_name(p), *why ? ": " : "", why);
    if (sender) TELL("Kicked %s%s%s", player_name(p), *why ? ": " : "", why);
    player_kick(p, *why ? why : "Kicked by admin");
}

static void cmd_kill(void *sender, int argc, char **argv, const char *rest) {
    void *p = sender;
    if (argc >= 2) {
        if (!has_permission(sender, "emberstone.command.kill.other")) { TELL("\xc2\xa7" "cYou don't have permission to kill other players"); return; }
        if (!(p = need_player(sender, argv[1]))) return;
    }
    if (!p) { usage(sender, "kill"); return; }
    if (!player_kill(p)) { TELL("Couldn't kill %s", player_name(p)); return; }
    if (p == sender) TELL("Ouch. That look like it hurt.");
    else TELL("Killed %s", player_name(p));
    log_line("%s was killed by /kill%s%s", player_name(p), p != sender ? " from " : "", p != sender ? (sender ? player_name(sender) : "the console") : "");
}

static void cmd_tp(void *sender, int argc, char **argv, const char *rest) {
    void *who = sender, *to;
    float base[3], dest[3];
    int a = 1;
    if (argc == 2 || argc == 3) {          /* tp <target> | tp <player> <target> */
        if (argc == 3 && !(who = need_player(sender, argv[1]))) return;
        if (!(to = need_player(sender, argv[argc - 1]))) return;
        if (!who) { usage(sender, "tp"); return; }
        player_feet(to, dest);
        if (player_teleport(who, dest[0], dest[1], dest[2]))
            TELL("Teleported %s to %s", player_name(who), player_name(to));
        return;
    }
    if (argc == 5) {                       /* tp <player> x y z */
        if (!(who = need_player(sender, argv[1]))) return;
        a = 2;
    } else if (argc != 4 || !sender) {
        usage(sender, "tp");
        return;
    }
    player_feet(who, base);
    if (!parse_coord(argv[a], base[0], &dest[0]) || !parse_coord(argv[a + 1], base[1], &dest[1]) ||
        !parse_coord(argv[a + 2], base[2], &dest[2])) {
        TELL("Bad coordinates");
        return;
    }
    if (player_teleport(who, dest[0], dest[1], dest[2]))
        TELL("Teleported %s to %.1f, %.1f, %.1f", player_name(who), dest[0], dest[1], dest[2]);
}

/* give <player> <item[:damage]> [amount]  (players may leave out their own name) */
static void cmd_give(void *sender, int argc, char **argv, const char *rest) {
    void *target = sender;
    int a = 1, id, aux, count = 1, given;
    char item[64], *colon;
    if (argc >= 3 || (!sender && argc >= 2)) {
        void *p = player_find(argv[1]);
        if (p) { target = p; a = 2; }
        else if (!sender || argc >= 4 || !item_lookup(argv[1], &id, &aux)) { TELL("Can't find player %s", argv[1]); return; }
    }
    if (!target || argc <= a) { usage(sender, "give"); return; }
    snprintf(item, sizeof(item), "%s", argv[a]);
    colon = strchr(item, ':');
    if (colon) *colon++ = '\0';
    if (!item_lookup(item, &id, &aux)) { TELL("There is no such item called %s", item); return; }
    if (colon && !parse_int(colon, &aux)) { TELL("Bad damage value '%s'", colon); return; }
    if (argc > a + 1 && (!parse_int(argv[a + 1], &count) || count < 1)) { TELL("Bad amount '%s'", argv[a + 1]); return; }
    given = player_give(target, id, count, aux);
    if (!given) { TELL("There is no item with id %d", id); return; }
    TELL("Gave %s %d x %s (%d:%d)", player_name(target), given, item, id, aux);
    if (target != sender) reply(target, "%s gave you %d x %s", sender ? player_name(sender) : "The server", given, item);
}

static void cmd_gamemode(void *sender, int argc, char **argv, const char *rest) {
    int m = argc >= 2 ? parse_mode(argv[1]) : -1;
    void *target = sender;
    if (m < 0) { usage(sender, "gamemode"); return; }
    if (props.force_gamemode) {
        TELL("force-gamemode is on, so everyone plays in %s. Set force-gamemode=false in server.properties for per-player modes.",
             props.gamemode ? "Creative" : "Survival");
        return;
    }
    if (argc >= 3 && !(target = player_find(argv[2]))) {
        gamemode_set(argv[2], m);   /* offline: for when they join */
        TELL("%s will be in %s Mode when they join", argv[2], m ? "Creative" : "Survival");
        return;
    }
    if (!target) { usage(sender, "gamemode"); return; }
    gamemode_set(player_name(target), m);
    if (target != sender) TELL("Set %s's game mode to %s Mode", player_name(target), m ? "Creative" : "Survival");
    log_line("%s is now in %s Mode", player_name(target), m ? "Creative" : "Survival");
    gamemode_apply(target);
}

static void cmd_gm_short(void *sender, int argc, char **argv, const char *rest) {   /* gmc / gms [player] */
    char *av[3];
    av[0] = "gamemode";
    av[1] = argv[0][2] == 'c' ? "creative" : "survival";
    av[2] = argc >= 2 ? argv[1] : NULL;
    cmd_gamemode(sender, argc >= 2 ? 3 : 2, av, rest);
}

static void cmd_defaultgamemode(void *sender, int argc, char **argv, const char *rest) {
    int m = argc == 2 ? parse_mode(argv[1]) : -1;
    if (m < 0) { usage(sender, "defaultgamemode"); return; }
    props.gamemode = m;
    properties_save();
    world_set_creative(m);
    TELL("Default game mode set to %s Mode (players with their own mode keep it)", m ? "Creative" : "Survival");
    if (sender) log_line("%s set the default game mode to %s", player_name(sender), m ? "Creative" : "Survival");
}

static void cmd_effect(void *sender, int argc, char **argv, const char *rest) {
    void *p;
    const char *name = "";
    int id, seconds = 30, amp = 0;
    if (argc < 3) { usage(sender, "effect"); return; }
    if (!(p = need_player(sender, argv[1]))) return;
    if (!strcasecmp(argv[2], "clear")) {
        player_clear_effects(p);
        TELL("Took all effects from %s", player_name(p));
        return;
    }
    if ((id = effect_lookup(argv[2], &name)) < 0) { TELL("There is no such mob effect with ID %s", argv[2]); return; }
    if (argc >= 4 && (!parse_int(argv[3], &seconds) || seconds < 0 || seconds > 1000000)) { TELL("Bad number of seconds '%s'", argv[3]); return; }
    if (argc >= 5 && (!parse_int(argv[4], &amp) || amp < 0 || amp > 255)) { TELL("Bad amplifier '%s'", argv[4]); return; }
    if (seconds == 0) {   /* 0 seconds = take it away, like PocketMine */
        void (*remove_effect)(void *, int) = (void (*)(void *, int))game_sym("_ZN3Mob12removeEffectEi");
        if (remove_effect) remove_effect(p, id);
        TELL("Took %s from %s", name, player_name(p));
        return;
    }
    player_effect(p, id, seconds * 20, amp);
    TELL("Given %s (ID %d) * %d to %s for %d seconds", name, id, amp, player_name(p), seconds);
}

static void cmd_where(void *sender, int argc, char **argv, const char *rest) {
    static const char *dirs[] = {"south", "west", "north", "east"};
    void *p = argc >= 2 ? player_find(argv[1]) : sender;
    float f[3], yaw, pitch;
    if (!p) { if (argc >= 2) TELL("Can't find player %s", argv[1]); else usage(sender, "where"); return; }
    player_feet(p, f);
    player_facing(p, &yaw, &pitch);
    TELL("%s is at %.1f %.1f %.1f, facing %s (yaw %.0f, pitch %.0f), health %d/20", player_name(p), f[0], f[1], f[2],
         dirs[((int)floorf((yaw + 45.0f) / 90.0f) % 4 + 4) % 4], yaw, pitch, player_health(p));
}

static void cmd_op(void *sender, int argc, char **argv, const char *rest) {
    int give = argv[0][0] == 'o';
    void *target;
    if (argc != 2) { usage(sender, argv[0]); return; }
    if (give ? !op_add(argv[1]) : !op_remove(argv[1])) {
        TELL(give ? "Too many ops" : "%s isn't an op", argv[1]);
        return;
    }
    target = player_find(argv[1]);
    if (target && strcasecmp(player_name(target), argv[1])) target = NULL;
    if (target) player_message(target, give ? "\xc2\xa7" "7You are now op!" : "\xc2\xa7" "7You are no longer op!");
    if (sender) TELL(give ? "Opped %s" : "De-opped %s", argv[1]);
    log_line(give ? "%s opped %s" : "%s de-opped %s", sender ? player_name(sender) : "Console", argv[1]);
}

static void cmd_ops(void *sender, int argc, char **argv, const char *rest) {
    char names[400] = "";
    int k;
    for (k = 0; k < op_count(); k++) {
        if (k) strncat(names, ", ", sizeof(names) - strlen(names) - 1);
        strncat(names, op_name(k), sizeof(names) - strlen(names) - 1);
    }
    TELL("%d op(s)%s%s", op_count(), op_count() ? ": " : "", names);
}

static void cmd_spawnpoint(void *sender, int argc, char **argv, const char *rest) {
    void *p = sender;
    float f[3];
    int a = 1;
    if (argc == 2 || argc == 5) { if (!(p = need_player(sender, argv[1]))) return; a = 2; }
    else if (argc != 1 && argc != 4) { usage(sender, "spawnpoint"); return; }
    if (!p) { usage(sender, "spawnpoint"); return; }
    player_feet(p, f);
    if (argc >= 4 && (!parse_coord(argv[a], f[0], &f[0]) || !parse_coord(argv[a + 1], f[1], &f[1]) || !parse_coord(argv[a + 2], f[2], &f[2]))) {
        TELL("Bad coordinates");
        return;
    }
    player_spawn_set(player_name(p), world_folder_at(player_world(p)), (int)floorf(f[0]), (int)floorf(f[1]), (int)floorf(f[2]), 0);
    TELL("Set %s's spawn point to (%d, %d, %d)", player_name(p), (int)floorf(f[0]), (int)floorf(f[1]), (int)floorf(f[2]));
}

/* ---- world ---- */
static void cmd_time(void *sender, int argc, char **argv, const char *rest) {
    static const struct { const char *name; int java; } names[] = {
        {"day", 1000}, {"noon", 6000}, {"sunset", 12000}, {"night", 13000}, {"midnight", 18000}, {"sunrise", 23000}
    };
    const char *mode = argc >= 2 ? argv[1] : "";
    int now = world_time(), value = -1;
    size_t i;
    if (now < 0) now = 0;
    if (argc == 2 && (!strcasecmp(mode, "start") || !strcasecmp(mode, "stop"))) {
        int on = !strcasecmp(mode, "start");
        if (!world_day_cycle(on)) { TELL("Couldn't change the day cycle"); return; }
        TELL(on ? "Restarted the time" : "Stopped the time");
        return;
    }
    if (argc == 2 && !strcasecmp(mode, "query")) { TELL("Time is %d (a day is %d)", now % DAY_LENGTH, DAY_LENGTH); return; }
    if (argc != 3) { usage(sender, "time"); return; }
    if (!strcasecmp(mode, "set")) {
        for (i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
            if (!strcasecmp(argv[2], names[i].name)) {
                int day_start = now - now % DAY_LENGTH;   /* keep the day count, move forward */
                value = day_start + names[i].java * DAY_LENGTH / 24000;
                if (value < now) value += DAY_LENGTH;
            }
        }
        if (value < 0 && (!parse_int(argv[2], &value) || value < 0)) { TELL("Unknown time '%s'", argv[2]); return; }
    } else if (!strcasecmp(mode, "add")) {
        int add;
        if (!parse_int(argv[2], &add)) { usage(sender, "time"); return; }
        value = now + add < 0 ? 0 : now + add;
    } else {
        usage(sender, "time");
        return;
    }
    world_set_time(value);
    TELL("Set the time to %d (a day is %d)", value % DAY_LENGTH, DAY_LENGTH);
}

static void cmd_difficulty(void *sender, int argc, char **argv, const char *rest) {
    int d;
    if (argc != 2) { TELL("Difficulty is %s", difficulty_name(props.difficulty)); usage(sender, "difficulty"); return; }
    if ((d = difficulty_parse(argv[1])) < 0) { TELL("Unknown difficulty '%s'", argv[1]); return; }
    rules_set_difficulty(d);
    props.difficulty = d;
    properties_save();
    TELL("Set difficulty to %s", difficulty_name(d));
    if (sender) log_line("%s set the difficulty to %s", player_name(sender), difficulty_name(d));
}

static void cmd_pvp(void *sender, int argc, char **argv, const char *rest) {
    if (argc == 2 && (!strcasecmp(argv[1], "on") || !strcasecmp(argv[1], "off"))) {
        props.pvp = !strcasecmp(argv[1], "on");
        properties_save();
        if (sender) log_line("%s turned pvp %s", player_name(sender), props.pvp ? "on" : "off");
        broadcast_raw(props.pvp ? "PvP is now ON: players can hurt each other" : "PvP is now OFF: players can't hurt each other");
    }
    TELL("PvP is %s. Change it: /pvp on|off", props.pvp ? "on" : "off");
}

static void cmd_mobs(void *sender, int argc, char **argv, const char *rest) { rules_report_mobs(sender); }

static void cmd_seed(void *sender, int argc, char **argv, const char *rest) { TELL("Seed: %d", world_seed()); }

/* /world: more worlds at once (each one the game's own level) */
static void cmd_world(void *sender, int argc, char **argv, const char *rest) {
    (void)rest;
    if (argc >= 2 && !strcasecmp(argv[1], "list")) {
        int i;
        for (i = 0; i < world_count(); i++) if (world_level_at(i))
            TELL("%d: %s%s (%d player(s))", i, world_folder_at(i), i ? "" : " [main]", players_in_level(world_level_at(i), NULL, NULL));
        return;
    }
    if (argc >= 3 && (!strcasecmp(argv[1], "load") || !strcasecmp(argv[1], "create"))) {
        int create = !strcasecmp(argv[1], "create");
        int gen = argc >= 5 ? (!strcasecmp(argv[4], "flat") ? 2 : !strcasecmp(argv[4], "old") ? 0 : !strcasecmp(argv[4], "void") ? GEN_VOID : 1) : 1;
        if (create && argc >= 5 && gen == 1 && strcasecmp(argv[4], "normal") && world_find(argv[2]) < 0) {   /* a plugin's generator */
            int r = pm_generate(argv[2], argc >= 4 ? atoi(argv[3]) : (int)time(NULL), argv[4]);
            if (r < 0) TELL("There is no generator called %s (the game's: normal, flat, old; Emberstone's: void; or a plugin's)", argv[4]);
            else if (!r) TELL("Could not create world %s", argv[2]);
            else TELL("World %s is loaded (made by %s)", argv[2], argv[4]);
            return;
        }
        int i = world_load(argv[2], create, argc >= 4 ? atoi(argv[3]) : (int)time(NULL), gen);
        if (i < 0) TELL("Could not %s world %s%s", create ? "create" : "load", argv[2], create ? "" : " (no such folder in worlds/? use /world create)");
        else TELL("World %s is loaded (%d)", argv[2], i);
        return;
    }
    if (argc >= 3 && !strcasecmp(argv[1], "unload")) {
        int i = world_find(argv[2]);
        if (i == 0) TELL("The main world can't be unloaded");
        else if (i < 0 || !world_unload(i)) TELL("World %s isn't loaded", argv[2]);
        else TELL("Unloading world %s (its players go to the main world)", argv[2]);
        return;
    }
    if (argc >= 3 && !strcasecmp(argv[1], "tp")) {
        void *p = argc >= 4 ? player_find(argv[2]) : sender;
        const char *w = argv[argc >= 4 ? 3 : 2];
        int i = world_find(w), sp[3];
        if (!p) { TELL("No such player"); return; }
        if (i < 0) { TELL("World %s isn't loaded (/world load %s)", w, w); return; }
        world_spawn_of(i, sp);
        if (argc >= 7) { sp[0] = atoi(argv[4]); sp[1] = atoi(argv[5]); sp[2] = atoi(argv[6]); }   /* /world tp <player> <world> x y z */
        player_move_world(p, i, sp[0] + 0.5f, (float)sp[1], sp[2] + 0.5f);
        TELL("Sending %s to %s", player_name(p), world_folder_at(i));
        return;
    }
    usage(sender, "world");
}

static void cmd_setworldspawn(void *sender, int argc, char **argv, const char *rest) {
    float f[3] = {0, 0, 0};
    if (argc == 1) {
        if (!sender) { usage(sender, "setworldspawn"); return; }
        player_feet(sender, f);
    } else if (argc == 4) {
        if (sender) player_feet(sender, f);
        if (!parse_coord(argv[1], f[0], &f[0]) || !parse_coord(argv[2], f[1], &f[1]) || !parse_coord(argv[3], f[2], &f[2])) { TELL("Bad coordinates"); return; }
    } else {
        usage(sender, "setworldspawn");
        return;
    }
    if (!world_set_spawn((int)floorf(f[0]), (int)floorf(f[1]), (int)floorf(f[2]))) { TELL("Couldn't set the world spawn"); return; }
    TELL("Set world spawn to (%d, %d, %d)", (int)floorf(f[0]), (int)floorf(f[1]), (int)floorf(f[2]));
    if (sender) log_line("%s set the world spawn to (%d, %d, %d)", player_name(sender), (int)floorf(f[0]), (int)floorf(f[1]), (int)floorf(f[2]));
}

/* ---- server ---- */
static void cmd_save_all(void *sender, int argc, char **argv, const char *rest) {
    long t0 = mono_ms();
    TELL("Saving...");
    world_save();
    players_save_all(1);
    plugins_save();
    TELL("Saved the world (%ld ms)", mono_ms() - t0);
}

static void cmd_save_toggle(void *sender, int argc, char **argv, const char *rest) {
    autosave_on = !strcmp(argv[0], "save-on");
    TELL(autosave_on ? "Turned on world auto-saving (every 5 minutes)" : "Turned off world auto-saving");
}

static void cmd_stop(void *sender, int argc, char **argv, const char *rest) {
    if (sender) log_line("%s stopped the server", player_name(sender));
    TELL("Stopping the server...");
    server_request_stop();
}

static void cmd_reload(void *sender, int argc, char **argv, const char *rest) {
    TELL("Reloading ops, white-list, bans and plugins...");
    permissions_load();
    access_load();
    plugins_reload();
    TELL("Reload complete.");
}

static void cmd_plugins(void *sender, int argc, char **argv, const char *rest) {
    char names[400];
    int n = 0;
    const char *s;
    plugins_list(names, sizeof(names));
    for (s = names; *s; s++) if (*s == ',') n++;
    if (names[0]) n++;
    TELL("Plugins (%d): %s", n, names[0] ? names : "");
}

static void cmd_credits(void *sender, int argc, char **argv, const char *rest) {
    (void)argc; (void)argv; (void)rest;
    TELL("Emberstone Server %s, thanks to:", SERVER_VERSION);
    TELL("  Mojang Studios / Microsoft: Minecraft: Pocket Edition 0.11.1");
    TELL("  MFDGaming + MCPI-Revival: Ninecraft and ancmp (MIT, Apache 2.0)");
    TELL("  Lua.org, PUC-Rio: Lua (MIT)  -  The PHP Group: PHP (PHP License)");
    TELL("  PocketMine-MP team: the plugin API we are compatible with");
    TELL("  Festival, zlib (Gailly + Adler), stb (Sean Barrett), plugin authors");
    TELL("Not an official Minecraft product. Not approved by or associated with Mojang or Microsoft.");
    TELL("Free software (GNU GPL v3): anyone may use, share and change it. See LICENSE.");
    TELL("Full list and licences: CREDITS.md and licenses/");
}

static void cmd_version(void *sender, int argc, char **argv, const char *rest) {
    if (argc >= 2) {
        char names[400], want[64], *hit;
        plugins_list(names, sizeof(names));
        snprintf(want, sizeof(want), "%s", rest);
        hit = strcasestr(names, want);
        if (hit) TELL("%s is a plugin loaded on this server (type /plugins for the list)", want);
        else TELL("This server is not running any plugin by that name. Use /plugins to get a list of plugins.");
        return;
    }
    TELL("This server is running Emberstone Server %s for Minecraft: PE v0.11.1 alpha (PocketMine plugin API %s)", SERVER_VERSION, "1.12.0");
}

static void cmd_status(void *sender, int argc, char **argv, const char *rest) {
    long up = (mono_ms() - server_started) / 1000;
    double avg = tick_stats.ticks ? (tick_stats.world_ms + tick_stats.plugin_ms) / tick_stats.ticks : 0;
    long rss = nc_memory_kb();
    TELL("\xc2\xa7" "2---- \xc2\xa7" "fServer status\xc2\xa7" "2 ----");
    TELL("\xc2\xa7" "6Uptime: \xc2\xa7" "c%ld days %ld hours %ld minutes %ld seconds", up / 86400, up / 3600 % 24, up / 60 % 60, up % 60);
    TELL("\xc2\xa7" "6Current TPS: \xc2\xa7" "a%.2f (%.0f%%)", ticks_per_second, ticks_per_second * 5.0);
    TELL("\xc2\xa7" "6Tick time: \xc2\xa7" "a%.2f ms average, %.1f ms slowest", avg, tick_stats.max_ms);
    TELL("\xc2\xa7" "6Players: \xc2\xa7" "a%d/%d", players_online(), props.max_players);
    TELL("\xc2\xa7" "6Entities: \xc2\xa7" "a%d", entities_counted());
    TELL("\xc2\xa7" "6Memory: \xc2\xa7" "a%.1f MB", rss / 1024.0);
}

static void cmd_timings(void *sender, int argc, char **argv, const char *rest) {
    const char *sub = argc >= 2 ? argv[1] : "";
    double secs = (mono_ms() - tick_stats.since) / 1000.0;
    if (!strcasecmp(sub, "on") || !strcasecmp(sub, "off")) {
        TELL("Timings are always on in Emberstone (they cost almost nothing). Use /timings report or /timings reset.");
    } else if (!strcasecmp(sub, "reset")) {
        memset(&tick_stats, 0, sizeof(tick_stats));
        tick_stats.since = mono_ms();
        TELL("Timings reset");
    } else if (!strcasecmp(sub, "report") || !strcasecmp(sub, "paste")) {
        long t = tick_stats.ticks ? tick_stats.ticks : 1;
        TELL("Timings for the last %.0f seconds (%ld ticks):", secs, tick_stats.ticks);
        TELL("  World (Mojang's game code): %.2f ms a tick", tick_stats.world_ms / t);
        TELL("  Plugins (Lua + PocketMine): %.2f ms a tick", tick_stats.plugin_ms / t);
        TELL("  Slowest tick: %.1f ms; ticks over 50 ms: %ld", tick_stats.max_ms, tick_stats.slow);
    } else {
        usage(sender, "timings");
    }
}

static void cmd_access(void *sender, int argc, char **argv, const char *rest) { access_command(sender, argc, argv, rest); }

static const command_t commands[] = {
    {"ban", "", "/ban <player> [reason ...]", "Prevents the specified player from using this server", cmd_access},
    {"ban-ip", "", "/ban-ip <address|player> [reason ...]", "Prevents the specified IP address from using this server", cmd_access},
    {"banlist", "", "/banlist [ips|players]", "View all players banned from this server", cmd_access},
    {"defaultgamemode", "", "/defaultgamemode <mode>", "Set the default gamemode", cmd_defaultgamemode},
    {"deop", "", "/deop <player>", "Takes the specified player's operator status", cmd_op},
    {"difficulty", "", "/difficulty <new difficulty>", "Sets the game difficulty", cmd_difficulty},
    {"effect", "", "/effect <player> <effect> [seconds] [amplifier] OR /effect <player> clear", "Adds/Removes effects on players", cmd_effect},
    {"gamemode", "gm", "/gamemode <mode> [player]", "Changes the player to a specific game mode", cmd_gamemode},
    {"give", "", "/give <player> <item[:damage]> [amount]", "Gives the specified player a certain amount of items", cmd_give},
    {"gmc", "", "/gmc [player]", "Creative mode (short for /gamemode creative)", cmd_gm_short},
    {"gms", "", "/gms [player]", "Survival mode (short for /gamemode survival)", cmd_gm_short},
    {"help", "?", "/help [page|command name]", "Shows the help menu", cmd_help},
    {"kick", "", "/kick <player> [reason ...]", "Removes the specified player from the server", cmd_kick},
    {"kill", "suicide", "/kill [player]", "Commit suicide or kill other players", cmd_kill},
    {"list", "", "/list", "Lists all online players", cmd_list},
    {"me", "", "/me <action ...>", "Performs the specified action in chat", cmd_me},
    {"mobs", "", "/mobs", "Counts monsters, animals and items in the loaded world", cmd_mobs},
    {"op", "", "/op <player>", "Gives the specified player operator status", cmd_op},
    {"ops", "", "/ops", "Lists the ops", cmd_ops},
    {"pardon", "unban", "/pardon <player>", "Allows the specified player to use this server", cmd_access},
    {"pardon-ip", "unban-ip", "/pardon-ip <address>", "Allows the specified IP address to use this server", cmd_access},
    {"plugins", "pl", "/plugins", "Gets a list of plugins running on the server", cmd_plugins},
    {"pvp", "", "/pvp <on|off>", "Lets players hurt each other, or not", cmd_pvp},
    {"reload", "", "/reload", "Reloads the server configuration and plugins", cmd_reload},
    {"save-all", "save", "/save-all", "Saves the server to disk", cmd_save_all},
    {"save-off", "", "/save-off", "Disables server autosaving", cmd_save_toggle},
    {"save-on", "", "/save-on", "Enables server autosaving", cmd_save_toggle},
    {"say", "", "/say <message ...>", "Broadcasts the given message as the sender", cmd_say},
    {"seed", "", "/seed", "Shows the world seed", cmd_seed},
    {"setworldspawn", "", "/setworldspawn [<x> <y> <z>]", "Sets a world's spawn point. If no coordinates are specified, the player's coordinates will be used.", cmd_setworldspawn},
    {"spawnpoint", "", "/spawnpoint [player] [<x> <y> <z>]", "Sets a player's spawn point", cmd_spawnpoint},
    {"status", "", "/status", "Reads back the server's performance.", cmd_status},
    {"stop", "", "/stop", "Stops the server", cmd_stop},
    {"tell", "w msg", "/tell <player> <private message ...>", "Sends a private message to the given player", cmd_tell},
    {"time", "", "/time <set|add> <value> OR /time <start|stop|query>", "Changes the time on each world", cmd_time},
    {"timings", "", "/timings <reset|report>", "Records timings to see performance of the server.", cmd_timings},
    {"tp", "teleport", "/tp [player] <target player> OR /tp [player] <x> <y> <z>", "Teleports the given player (or yourself) to another player or coordinates", cmd_tp},
    {"credits", "thanks", "/credits", "Shows who made the things this server is built on", cmd_credits},
    {"version", "ver about", "/version [plugin name]", "Gets the version of this server including any plugins in use", cmd_version},
    {"world", "mw", "/world <list|load <folder>|create <folder> [seed] [normal|flat|old|void|<plugin generator>]|unload <folder>|tp [player] <folder> [x y z]>", "Loads more worlds and sends players between them", cmd_world},
    {"where", "", "/where <player>", "Shows where a player is, which way they face and their health", cmd_where},
    {"whitelist", "white-list", "/whitelist <on|off|list|add|remove|reload>", "Manages the list of players allowed to use this server", cmd_access},
};
static const size_t n_commands = sizeof(commands) / sizeof(commands[0]);

static int has_alias(const char *aliases, const char *name) {
    const char *s = aliases;
    size_t n = strlen(name);
    while (*s) {
        const char *e = strchr(s, ' ');
        size_t len = e ? (size_t)(e - s) : strlen(s);
        if (len == n && !strncasecmp(s, name, n)) return 1;
        if (!e) break;
        s = e + 1;
    }
    return 0;
}

/* names a PocketMine plugin took over (PocketMine's way: setLabel + unregister on the built-in one, then its own) */
static char released[32][32];
static int n_released;
static int is_released(const char *name) {
    int i;
    for (i = 0; i < n_released; i++) if (!strcasecmp(released[i], name)) return 1;
    return 0;
}
void command_release(const char *name) {
    if (*name == '/') name++;
    if (is_released(name) || n_released >= 32) return;
    snprintf(released[n_released++], sizeof(released[0]), "%s", name);
    log_line("/%s is now a plugin's command (the server's own is still /emberstone:%s)", name, name);
}

static const command_t *find_command(const char *name) {
    size_t i;
    if (*name == '/') name++;
    if (!strncasecmp(name, "emberstone:", 11)) name += 11;   /* the server's own, even if a plugin took the name */
    else if (is_released(name)) return NULL;
    for (i = 0; i < n_commands; i++) if (!strcasecmp(commands[i].name, name)) return &commands[i];
    for (i = 0; i < n_commands; i++) if (has_alias(commands[i].aliases, name)) return &commands[i];
    return NULL;
}

/* the built-in commands for PocketMine's command map: name, aliases, usage, description, ... tab-separated */
int command_count(void) { return (int)n_commands; }
const char *command_name(int i) { return i >= 0 && i < (int)n_commands ? commands[i].name : ""; }

int commands_list(char *out, size_t size) {
    size_t i, o = 0;
    out[0] = '\0';
    for (i = 0; i < n_commands; i++) {
        int w = snprintf(out + o, size - o, "%s%s\t%s\t%s\t%s", i ? "\t" : "", commands[i].name, commands[i].aliases, commands[i].usage, commands[i].desc);
        if (w < 0 || (size_t)w >= size - o) { out[o] = '\0'; break; }
        o += (size_t)w;
    }
    return (int)i;
}

void command_run(void *sender, const char *text) {
    char line[256], orig[256], *argv[MAX_ARGS], *rest;
    const command_t *c;
    int argc;
    size_t i;
    while (*text == ' ' || *text == '/') text++;
    snprintf(orig, sizeof(orig), "%s", text);
    snprintf(line, sizeof(line), "%s", orig);
    argc = split(line, argv);
    if (!argc) return;
    for (i = 0; argv[0][i]; i++) argv[0][i] = (char)tolower((unsigned char)argv[0][i]);
    rest = orig + strlen(argv[0]);
    while (*rest == ' ') rest++;
    c = find_command(argv[0]);
    if (c) argv[0] = (char *)c->name;   /* other names run as the real one */

    if (c ? !may_use(sender, c->name) : plugins_command_permission(argv[0]) > 0 && !is_op(sender)) {
        TELL("\xc2\xa7" "cYou don't have permission to use this command.");
        log_warn("%s tried /%s (no permission)", player_name(sender), argv[0]);
        return;
    }
    if (sender) log_line("%s ran /%s", player_name(sender), orig);
    if (!plugins_event("command", sender ? player_name(sender) : NULL, orig)) return;   /* a plugin blocked it */

    if (c) { c->fn(sender, argc, argv, rest); return; }
    if (plugins_command(sender, argv[0], rest)) return;
    TELL("Unknown command. Try %shelp for a list of commands", sender ? "/" : "");
}
