/* Who may join: white-list.txt, banned-players.txt, banned-ips.txt.
   Checked in the login handler, before the player exists in the world.

   File format (all three): one entry per line, "name | reason" or
   "ip | reason" (the reason is optional), # starts a comment. Names are not
   case sensitive. */
#include "server.h"
#include "plugin/plugins.h"
#include <ctype.h>
#include <strings.h>

#define MAX_ENTRIES 512

typedef struct { char key[64]; char reason[128]; } entry_t;
typedef struct {
    const char *file, *title;
    entry_t e[MAX_ENTRIES];
    int n;
} list_t;

static list_t whitelist   = {"white-list.txt",      "Players allowed when white-list=true (ops are always allowed)"};
static list_t ban_names   = {"banned-players.txt", "Banned players: name | reason"};
static list_t ban_ips     = {"banned-ips.txt",     "Banned addresses: ip | reason"};

static void trim(char *s) {
    char *a = s;
    size_t n;
    while (*a == ' ' || *a == '\t') a++;
    if (a != s) memmove(s, a, strlen(a) + 1);
    n = strlen(s);
    while (n && (s[n - 1] == '\n' || s[n - 1] == '\r' || s[n - 1] == ' ' || s[n - 1] == '\t')) s[--n] = '\0';
}

static void list_save(list_t *l) {
    char path[1100];
    FILE *f;
    int i;
    home_file(path, sizeof(path), l->file);
    if (!(f = fopen(path, "w"))) { log_err("Could not write %s", path); return; }
    fprintf(f, "# %s\n", l->title);
    for (i = 0; i < l->n; i++) {
        if (l->e[i].reason[0]) fprintf(f, "%s | %s\n", l->e[i].key, l->e[i].reason);
        else fprintf(f, "%s\n", l->e[i].key);
    }
    fclose(f);
}

static void list_load(list_t *l) {
    char path[1100], line[256];
    FILE *f;
    l->n = 0;
    home_file(path, sizeof(path), l->file);
    if (!(f = fopen(path, "r"))) { list_save(l); return; }   /* make an empty one */
    while (fgets(line, sizeof(line), f) && l->n < MAX_ENTRIES) {
        char *bar;
        entry_t *e;
        trim(line);
        if (!line[0] || line[0] == '#') continue;
        e = &l->e[l->n++];
        e->reason[0] = '\0';
        if ((bar = strchr(line, '|'))) {
            *bar = '\0';
            snprintf(e->reason, sizeof(e->reason), "%s", bar + 1);
            trim(e->reason);
        }
        trim(line);
        snprintf(e->key, sizeof(e->key), "%s", line);
    }
    fclose(f);
}

static int list_find(list_t *l, const char *key) {
    int i;
    for (i = 0; i < l->n; i++) if (!strcasecmp(l->e[i].key, key)) return i;
    return -1;
}

/* 1 = added (or reason updated), -1 = full */
static int list_add(list_t *l, const char *key, const char *reason) {
    int i = list_find(l, key);
    if (i < 0) {
        if (l->n >= MAX_ENTRIES) return -1;
        i = l->n++;
        snprintf(l->e[i].key, sizeof(l->e[i].key), "%s", key);
    }
    snprintf(l->e[i].reason, sizeof(l->e[i].reason), "%s", reason ? reason : "");
    list_save(l);
    return 1;
}

static int list_remove(list_t *l, const char *key) {
    int i = list_find(l, key);
    if (i < 0) return 0;
    memmove(&l->e[i], &l->e[i + 1], (size_t)(l->n - i - 1) * sizeof(entry_t));
    l->n--;
    list_save(l);
    return 1;
}

static void list_show(void *sender, list_t *l, const char *what) {
    char buf[400] = "";
    int i;
    for (i = 0; i < l->n; i++) {
        if (buf[0]) strncat(buf, ", ", sizeof(buf) - strlen(buf) - 1);
        strncat(buf, l->e[i].key, sizeof(buf) - strlen(buf) - 1);
    }
    reply(sender, "%d %s%s%s", l->n, what, l->n ? ": " : "", buf);
}

void access_load(void) {
    list_load(&whitelist);
    list_load(&ban_names);
    list_load(&ban_ips);
    log_line("Access: white-list %s (%d name(s)), %d banned player(s), %d banned address(es).",
             props.white_list ? "ON" : "off", whitelist.n, ban_names.n, ban_ips.n);
}

/* ---- the check at login ---- */
static const char *deny_reason(const char *name, const char *ip) {
    static char msg[200];
    int i;
    if ((i = list_find(&ban_names, name)) >= 0) {
        snprintf(msg, sizeof(msg), "You are banned%s%s", ban_names.e[i].reason[0] ? ": " : "", ban_names.e[i].reason);
        return msg;
    }
    if (ip[0] && (i = list_find(&ban_ips, ip)) >= 0) {
        snprintf(msg, sizeof(msg), "Your address is banned%s%s", ban_ips.e[i].reason[0] ? ": " : "", ban_ips.e[i].reason);
        return msg;
    }
    {   /* PocketMine's rule: 1-16 letters, digits or _ (no spaces, colours or "Server") */
        size_t i, len = strlen(name);
        if (len < 1 || len > 16) return "Your name must be 1 to 16 characters long";
        for (i = 0; i < len; i++)
            if (!isalnum((unsigned char)name[i]) && name[i] != '_') return "Your name may only use letters, numbers and _";
        if (!strcasecmp(name, "server") || !strcasecmp(name, "console") || !strcasecmp(name, "rcon"))
            return "That name is reserved";
    }
    if (props.white_list && op_find(name) < 0 && list_find(&whitelist, name) < 0)
        return "You are not on the white-list of this server";
    return NULL;
}

/* LoginPacket+0x10 -> RakString whose +0x10 is the name */
#define LOGIN_NAME 0x10

typedef void (*login_handler_t)(void *handler, void *guid, void *packet);
static hook_t hook_login;
static login_handler_t login_orig;

static void login_hook(void *handler, void *guid, void *packet) {
    char ip[32];
    const char *name = NULL, *why;
    void *rs = *(void **)((char *)packet + LOGIN_NAME);
    if (rs) name = *(const char **)((char *)rs + 0x10);
    connection_ip(guid, ip, sizeof(ip));
    if (!name) { connection_kick(guid, "Bad login"); return; }
    if (name && (why = deny_reason(name, ip))) {
        log_warn("Refused %s (%s): %s", name, ip[0] ? ip : "?", why);
        connection_kick(guid, why);
        return;
    }
    {   /* plugins: PocketMine's PlayerPreLoginEvent + PlayerLoginEvent (2 = refused, out = the kick message) */
        char out[200] = "";
        int r = plugins_event_ex("login", name, ip, out, sizeof(out));
        if (r != 1) {
            if (!out[0]) snprintf(out, sizeof(out), "Plugin reason");
            log_warn("Refused %s (%s) by a plugin: %s", name, ip[0] ? ip : "?", out);
            connection_kick(guid, out);
            return;
        }
    }
    hook_set(&hook_login, 0);
    login_orig(handler, guid, packet);
    hook_set(&hook_login, 1);
}

void access_install(void) {
    login_orig = (login_handler_t)game_sym("_ZN20ServerNetworkHandler6handleERKN6RakNet10RakNetGUIDEP11LoginPacket");
    if (!login_orig || !hook_install(&hook_login, (void *)login_orig, (void *)login_hook))
        log_err("Could not hook logins: white-list and bans won't work");
}

/* ---- commands (console, or ops in game) ---- */
static void kick_if_online(const char *name, const char *why) {
    void *p = player_find(name);
    if (p && !strcasecmp(player_name(p), name)) player_kick(p, why);
}

typedef struct { const char *ip, *why; int n; } ip_kick_t;
static void kick_ip_one(void *p, void *ctx) {
    ip_kick_t *k = ctx;
    char ip[32];
    if (player_ip(p, ip, sizeof(ip)) && !strcmp(ip, k->ip)) { player_kick(p, k->why); k->n++; }
}

static int looks_like_ip(const char *s) {
    int dots = 0;
    for (; *s; s++) { if (*s == '.') dots++; else if (!isdigit((unsigned char)*s)) return 0; }
    return dots == 3;
}

/* returns 1 if the command was one of ours */
int access_command(void *sender, int argc, char **argv, const char *rest) {
    const char *cmd = argv[0];
    if (!strcmp(cmd, "whitelist") || !strcmp(cmd, "white-list")) {
        const char *sub = argc > 1 ? argv[1] : "";
        if (!strcasecmp(sub, "on") || !strcasecmp(sub, "off")) {
            props.white_list = !strcasecmp(sub, "on");
            properties_save();
            reply(sender, "White-list is now %s", props.white_list ? "ON: only listed players and ops can join" : "off");
            if (sender) log_line("%s turned the white-list %s", player_name(sender), props.white_list ? "on" : "off");
        } else if ((!strcasecmp(sub, "add") || !strcasecmp(sub, "remove")) && argc == 3) {
            if (sub[0] == 'a' || sub[0] == 'A') {
                if (list_add(&whitelist, argv[2], NULL) < 0) { reply(sender, "The white-list is full"); return 1; }
                reply(sender, "Added %s to the white-list", argv[2]);
                if (sender) log_line("%s added %s to the white-list", player_name(sender), argv[2]);
            } else {
                if (!list_remove(&whitelist, argv[2])) { reply(sender, "%s is not on the white-list", argv[2]); return 1; }
                reply(sender, "Removed %s from the white-list", argv[2]);
                if (sender) log_line("%s removed %s from the white-list", player_name(sender), argv[2]);
                if (props.white_list && op_find(argv[2]) < 0) kick_if_online(argv[2], "You were removed from the white-list");
            }
        } else if (!strcasecmp(sub, "list")) {
            list_show(sender, &whitelist, "on the white-list");
            reply(sender, "White-list is %s", props.white_list ? "ON" : "off");
        } else if (!strcasecmp(sub, "reload")) {
            access_load();
            reply(sender, "Reloaded white-list.txt and the ban lists");
        } else {
            reply(sender, "Usage: whitelist <on|off|add <name>|remove <name>|list|reload>");
        }
        return 1;
    }
    if (!strcmp(cmd, "ban")) {
        const char *why;
        if (argc < 2) { reply(sender, "Usage: ban <name> [reason]"); return 1; }
        why = rest + strlen(argv[1]);
        while (*why == ' ') why++;
        if (sender && !strcasecmp(argv[1], player_name(sender))) { reply(sender, "You can't ban yourself"); return 1; }
        if (list_add(&ban_names, argv[1], why) < 0) { reply(sender, "The ban list is full"); return 1; }
        reply(sender, "Banned %s%s%s", argv[1], *why ? ": " : "", why);
        if (sender) log_warn("%s banned %s%s%s", player_name(sender), argv[1], *why ? ": " : "", why);
        kick_if_online(argv[1], *why ? why : "You are banned");
        return 1;
    }
    if (!strcmp(cmd, "pardon") || !strcmp(cmd, "unban")) {
        if (argc != 2) { reply(sender, "Usage: pardon <name>"); return 1; }
        if (!list_remove(&ban_names, argv[1])) reply(sender, "%s is not banned", argv[1]);
        else { reply(sender, "Unbanned %s", argv[1]); if (sender) log_line("%s unbanned %s", player_name(sender), argv[1]); }
        return 1;
    }
    if (!strcmp(cmd, "ban-ip") || !strcmp(cmd, "banip")) {
        char ip[32];
        const char *why;
        ip_kick_t k;
        if (argc < 2) { reply(sender, "Usage: ban-ip <address|online player> [reason]"); return 1; }
        if (looks_like_ip(argv[1])) snprintf(ip, sizeof(ip), "%s", argv[1]);
        else {
            void *p = player_find(argv[1]);
            if (!p || !player_ip(p, ip, sizeof(ip))) { reply(sender, "'%s' is not an address or an online player", argv[1]); return 1; }
        }
        why = rest + strlen(argv[1]);
        while (*why == ' ') why++;
        if (list_add(&ban_ips, ip, why) < 0) { reply(sender, "The ban list is full"); return 1; }
        k.ip = ip; k.why = *why ? why : "Your address is banned"; k.n = 0;
        players_each(kick_ip_one, &k);
        reply(sender, "Banned address %s%s%s (%d player(s) kicked)", ip, *why ? ": " : "", why, k.n);
        if (sender) log_warn("%s banned address %s (%d kicked)", player_name(sender), ip, k.n);
        return 1;
    }
    if (!strcmp(cmd, "pardon-ip") || !strcmp(cmd, "unban-ip")) {
        if (argc != 2) { reply(sender, "Usage: pardon-ip <address>"); return 1; }
        if (!list_remove(&ban_ips, argv[1])) reply(sender, "%s is not banned", argv[1]);
        else { reply(sender, "Unbanned address %s", argv[1]); if (sender) log_line("%s unbanned address %s", player_name(sender), argv[1]); }
        return 1;
    }
    if (!strcmp(cmd, "banlist")) {
        if (argc > 1 && !strcasecmp(argv[1], "ips")) list_show(sender, &ban_ips, "banned address(es)");
        else list_show(sender, &ban_names, "banned player(s)");
        return 1;
    }
    return 0;
}

/* a list's entries for plugins: "whitelist", "bans" or "ipbans" -> "key\treason\t..." (escaped like the plugin lines) */
static void put_field(char *out, size_t size, size_t *o, const char *s) {
    for (; *s && *o + 3 < size; s++) {
        if (*s == '\t') { out[(*o)++] = '\\'; out[(*o)++] = 't'; }
        else if (*s == '\n') { out[(*o)++] = '\\'; out[(*o)++] = 'n'; }
        else if (*s == '\\') { out[(*o)++] = '\\'; out[(*o)++] = '\\'; }
        else out[(*o)++] = *s;
    }
    out[*o] = '\0';
}
int access_list_text(const char *which, char *out, size_t size) {
    list_t *l = !strcmp(which, "whitelist") ? &whitelist : !strcmp(which, "bans") ? &ban_names : !strcmp(which, "ipbans") ? &ban_ips : NULL;
    size_t o = 0;
    int i;
    out[0] = '\0';
    if (!l) return 0;
    for (i = 0; i < l->n && o + 200 < size; i++) {
        if (o) out[o++] = '\t';
        put_field(out, size, &o, l->e[i].key);
        out[o++] = '\t';
        put_field(out, size, &o, l->e[i].reason);
    }
    return l->n;
}
