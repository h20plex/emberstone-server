/*
    ops.txt              one op name per line, like PocketMine; op powers
                         start as soon as they join
    emberstone.yml        commands-for-everyone: help, list, me, tell, version, plugins, kill
    permission names     emberstone.command.<command> (+ a few more, at the end); plugins may give
                         them to players or take them away

*/
#include "server.h"
#include <strings.h>

#define MAX_OPS     32
#define MAX_ALLOWED 32

static struct { char name[32]; } ops[MAX_OPS];
static int n_ops = 0;
static char allowed[MAX_ALLOWED][24];
static int n_allowed = 0;

static void save(void) {
    char path[1100];
    FILE *f;
    int i;
    home_file(path, sizeof(path), "ops.txt");
    f = fopen(path, "w");
    if (!f) { log_err("Could not write %s", path); return; }
    fprintf(f, "# Ops, one name per line. Type op <name> / deop <name> to change this list.\n");
    for (i = 0; i < n_ops; i++) fprintf(f, "%s\n", ops[i].name);
    fclose(f);
}

static void add_allowed(const char *cmd) {
    if (*cmd == '/') cmd++;
    if (!strcmp(cmd, "login")) return;   /* there is no /login any more */
    if (*cmd && n_allowed < MAX_ALLOWED) snprintf(allowed[n_allowed++], sizeof(allowed[0]), "%.23s", cmd);
}

/* what PocketMine lets every player use (kill: only on themselves) */
static const char *EVERYONE[] = {"help", "list", "me", "tell", "version", "plugins", "kill", "credits"};
#define EVERYONE_TEXT "help, list, me, tell, version, plugins, kill"

static void rewrite_everyone_line(const char *path) {
    char tmp[1200], line[512];
    FILE *in = fopen(path, "r"), *out;
    if (!in) return;
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    if (!(out = fopen(tmp, "w"))) { fclose(in); return; }
    while (fgets(line, sizeof(line), in))
        fputs(strncmp(line, "commands-for-everyone:", 22) ? line : "commands-for-everyone: " EVERYONE_TEXT "\n", out);
    fclose(in);
    fclose(out);
    rename(tmp, path);
}

/* emberstone.yml: the server's advanced settings, like PocketMine's pocketmine.yml */
static void load_yml(void) {
    char path[1100], line[512];
    FILE *f;
    int found = 0, existed, i;
    home_file(path, sizeof(path), "emberstone.yml");
    f = fopen(path, "r");
    existed = f != NULL;
    if (f) {
        while (fgets(line, sizeof(line), f)) {
            char *tok;
            static const char *sep = " ,[]\t\r\n\"'";
            if (strncmp(line, "commands-for-everyone:", 22)) continue;
            found = 1;
            for (tok = strtok(line + 22, sep); tok; tok = strtok(NULL, sep)) add_allowed(tok);
        }
        fclose(f);
    }
    if (found && !(n_allowed == 2 && !strcmp(allowed[0], "help") && !strcmp(allowed[1], "list"))) return;
    if (found) {   /* the old default "help, list": move to PocketMine's everyone-commands */
        rewrite_everyone_line(path);
        n_allowed = 0;
        for (i = 0; i < (int)(sizeof(EVERYONE) / sizeof(EVERYONE[0])); i++) add_allowed(EVERYONE[i]);
        return;
    }
    for (i = 0; i < (int)(sizeof(EVERYONE) / sizeof(EVERYONE[0])); i++) add_allowed(EVERYONE[i]);
    f = fopen(path, existed ? "a" : "w");
    if (!f) { log_err("Could not write %s", path); return; }
    if (!existed) fprintf(f, "# Emberstone Server advanced settings (the everyday ones are in server.properties)\n\n");
    fprintf(f, "# Commands every player may use without being an op (ops may use all of them):\n");
    fprintf(f, "commands-for-everyone: %s\n", EVERYONE_TEXT);
    fclose(f);
}

void permissions_load(void) {
    char path[1100], line[256], a[32];
    FILE *f;
    int old_format = 0;
    n_ops = n_allowed = 0;
    load_yml();
    home_file(path, sizeof(path), "ops.txt");
    f = fopen(path, "r");
    if (!f) {
        save();
        log_line("Made ops.txt. Add an op with: op <name>");
        return;
    }
    while (fgets(line, sizeof(line), f)) {
        char rest[64];
        int n = sscanf(line, "%31s %63s", a, rest);
        if (n < 1 || a[0] == '#' || n_ops >= MAX_OPS || op_find(a) >= 0) continue;
        if (n == 2) old_format = 1;   /* "name password" from before: passwords are gone */
        snprintf(ops[n_ops].name, sizeof(ops[0].name), "%s", a);
        n_ops++;
    }
    fclose(f);
    if (old_format) save();
    log_line("Permissions: %d op(s), %d command(s) for everyone.", n_ops, n_allowed);
}

int op_find(const char *name) {
    int i;
    for (i = 0; i < n_ops; i++) if (!strcasecmp(ops[i].name, name)) return i;
    return -1;
}

int op_add(const char *name) {
    int i = op_find(name);
    if (i >= 0) return 1;
    if (n_ops >= MAX_OPS) return 0;
    i = n_ops++;
    snprintf(ops[i].name, sizeof(ops[i].name), "%s", name);
    save();
    return 1;
}

int op_remove(const char *name) {
    int i = op_find(name);
    if (i < 0) return 0;
    ops[i] = ops[--n_ops];
    save();
    return 1;
}

int op_count(void) { return n_ops; }
const char *op_name(int i) { return i >= 0 && i < n_ops ? ops[i].name : ""; }

int is_op(void *p) {
    if (!p) return 1;   /* the server window */
    return op_find(player_name(p)) >= 0;
}

static int for_everyone(const char *node);
int has_permission(void *p, const char *node);

/* may they run this command of the server? (its permission: emberstone.command.<name>) */
int may_use(void *p, const char *cmd) {
    char node[64];
    snprintf(node, sizeof(node), "emberstone.command.%s", cmd);
    return has_permission(p, node);
}

const char *allowed_list(void) {
    static char buf[400];
    int i;
    buf[0] = '\0';
    for (i = 0; i < n_allowed; i++) {
        strncat(buf, "/", sizeof(buf) - strlen(buf) - 1);
        strncat(buf, allowed[i], sizeof(buf) - strlen(buf) - 1);
        strncat(buf, " ", sizeof(buf) - strlen(buf) - 1);
    }
    return buf;
}


/* ---- permission names ----
   Every command of the server has one: emberstone.command.<name>. Ops have them all, everyone has the
   commands-for-everyone ones (emberstone.yml). A few other things have their own (below).
   Plugins may give or take any of them away from a player: the plugin layer works out what each
   player was given (with everything under a group name) and sends the server the result for the
   server's own names. What a plugin set wins, also over op. */
static const char *EXTRA_NODES[] = {
    "emberstone.command.kill.other",      /* /kill <someone else> */
    "emberstone.spawnprotect.bypass",     /* build in the spawn area */
};
#define N_EXTRA ((int)(sizeof(EXTRA_NODES) / sizeof(EXTRA_NODES[0])))

#define MAX_GRANT_PLAYERS 64
#define MAX_GRANTS        128
static struct {
    char player[32];
    int n;
    struct { char node[56]; char on; } g[MAX_GRANTS];
} granted[MAX_GRANT_PLAYERS];
static int n_granted = 0;

static int granted_find(const char *player) {
    int i;
    for (i = 0; i < n_granted; i++) if (!strcasecmp(granted[i].player, player)) return i;
    return -1;
}

/* "node=1 node=0 ..." from the plugin layer; player "*" forgets everyone (the plugins started again) */
void permissions_set_player(const char *player, const char *list) {
    char buf[8192], *tok, *save_ptr;
    int i;
    if (!strcmp(player, "*")) { n_granted = 0; return; }
    i = granted_find(player);
    if (!list || !*list) {
        if (i >= 0) granted[i] = granted[--n_granted];
        return;
    }
    if (i < 0) {
        if (n_granted >= MAX_GRANT_PLAYERS) return;
        i = n_granted++;
        snprintf(granted[i].player, sizeof(granted[i].player), "%s", player);
    }
    granted[i].n = 0;
    snprintf(buf, sizeof(buf), "%s", list);
    for (tok = strtok_r(buf, " ", &save_ptr); tok && granted[i].n < MAX_GRANTS; tok = strtok_r(NULL, " ", &save_ptr)) {
        char *eq = strrchr(tok, '=');
        if (!eq || eq == tok) continue;
        *eq = '\0';
        snprintf(granted[i].g[granted[i].n].node, sizeof(granted[i].g[0].node), "%s", tok);
        granted[i].g[granted[i].n].on = eq[1] == '1';
        granted[i].n++;
    }
}

/* who has it when no plugin said otherwise: 1 everyone, 0 ops only */
static int for_everyone(const char *node) {
    int i;
    static const char prefix[] = "emberstone.command.";
    if (strncmp(node, prefix, sizeof(prefix) - 1)) return 0;
    node += sizeof(prefix) - 1;
    for (i = 0; i < n_allowed; i++) if (!strcasecmp(allowed[i], node)) return 1;
    return 0;
}

int has_permission(void *p, const char *node) {
    int i, k;
    if (!p) return 1;   /* the server window */
    if ((i = granted_find(player_name(p))) >= 0)
        for (k = 0; k < granted[i].n; k++) if (!strcmp(granted[i].g[k].node, node)) return granted[i].g[k].on;
    return for_everyone(node) || is_op(p);
}

/* every permission name of the server with who has it by default: "node\tdefault" ..., default "true" or "op" */
int permission_nodes(char *out, size_t size) {
    size_t o = 0;
    int i, n = 0, count = command_count();
    char node[64];
    out[0] = '\0';
    for (i = 0; i < count + N_EXTRA; i++) {
        int w;
        if (i < count) snprintf(node, sizeof(node), "emberstone.command.%s", command_name(i));
        else snprintf(node, sizeof(node), "%s", EXTRA_NODES[i - count]);
        w = snprintf(out + o, size - o, "%s%s\t%s", o ? "\t" : "", node, for_everyone(node) ? "true" : "op");
        if (w < 0 || (size_t)w >= size - o) { out[o] = '\0'; break; }
        o += (size_t)w;
        n++;
    }
    return n;
}
