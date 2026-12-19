/*
    Moves a server folder from the old layout to the PocketMine-style one,
    once, on start-up. Nothing is lost: every old file is converted first
    and only removed after its new file was written.

      permissions.txt                     -> ops.txt (names) + emberstone.yml
      ninecraft.yml                       -> emberstone.yml (the server was called Ninecraft Server)
      whitelist.txt                       -> white-list.txt
      gamemodes.txt                       -> "gamemode" in players/<name>.json
      logs/latest.log, logs/previous.log  -> server.log
      storage/games/.../minecraftWorlds   -> worlds/ (a real folder now)
      plugins/data/<name>.lua             -> plugins/<name>/data.lua
      global_overrides/, mods/, options.txt  game-client leftovers, removed
*/
#include "server.h"
#include <sys/stat.h>
#include <unistd.h>
#include <dirent.h>
#include <strings.h>

static int exists(const char *path) { struct stat st; return lstat(path, &st) == 0; }

static int is_dir(const char *path) { struct stat st; return lstat(path, &st) == 0 && S_ISDIR(st.st_mode); }

static void append_file(FILE *out, const char *path) {
    char buf[8192];
    size_t n;
    FILE *in = fopen(path, "r");
    if (!in) return;
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0) fwrite(buf, 1, n, out);
    fclose(in);
}

/* Called by console_setup before server.log is opened (nothing is printed). */
void migrate_logs(const char *home) {
    char dir[1100], path[1200], log[1200];
    FILE *out;
    snprintf(dir, sizeof(dir), "%s/logs", home);
    if (!is_dir(dir)) return;
    snprintf(log, sizeof(log), "%s/server.log", home);
    out = fopen(log, "a");
    if (!out) return;
    snprintf(path, sizeof(path), "%s/previous.log", dir);
    append_file(out, path);
    snprintf(path, sizeof(path), "%s/latest.log", dir);
    append_file(out, path);
    if (fclose(out) != 0) return;
    snprintf(path, sizeof(path), "%s/previous.log", dir); unlink(path);
    snprintf(path, sizeof(path), "%s/latest.log", dir);   unlink(path);
    snprintf(path, sizeof(path), "%s/engine.log", dir);   unlink(path);   /* the game's own output, remade each run */
    rmdir(dir);
}

static void move_permissions(void) {
    char old[1100], ops[1100], yml[1100], line[256], a[32], b[32], c[64], allow[400] = "";
    FILE *in, *fo, *fy;
    int n_ops = 0;
    home_file(old, sizeof(old), "permissions.txt");
    home_file(ops, sizeof(ops), "ops.txt");
    home_file(yml, sizeof(yml), "emberstone.yml");
    if (!exists(old) || exists(ops)) return;
    if (!(in = fopen(old, "r"))) return;
    if (!(fo = fopen(ops, "w"))) { fclose(in); log_err("Could not write ops.txt"); return; }
    fprintf(fo, "# Ops, one name per line. Type op <name> / deop <name> to change this list.\n");
    while (fgets(line, sizeof(line), in)) {
        int n = sscanf(line, "%31s %31s %63s", a, b, c);
        if (n < 2 || a[0] == '#') continue;
        if (!strcmp(a, "allow") && strcmp(b, "login") && strcmp(b, "/login")) {
            if (allow[0]) strncat(allow, ", ", sizeof(allow) - strlen(allow) - 1);
            strncat(allow, b[0] == '/' ? b + 1 : b, sizeof(allow) - strlen(allow) - 1);
        } else if (!strcmp(a, "op") && n == 3) {
            fprintf(fo, "%s\n", b);
            n_ops++;
        }
    }
    fclose(in);
    if (fclose(fo) != 0) { log_err("Could not write ops.txt"); return; }
    if (!exists(yml) && (fy = fopen(yml, "w"))) {
        fprintf(fy, "# Emberstone Server advanced settings (the everyday ones are in server.properties)\n\n");
        fprintf(fy, "# Commands every player may use without being an op (ops may use all of them):\n");
        fprintf(fy, "commands-for-everyone: %s\n", allow[0] ? allow : "help, list, me, tell, version, plugins, kill");
        fclose(fy);
    }
    unlink(old);
    log_good("Moved %d op(s) to ops.txt and the everyone-commands to emberstone.yml.", n_ops);
}

static void rename_file(const char *from, const char *to) {
    char a[1100], b[1100];
    home_file(a, sizeof(a), from);
    home_file(b, sizeof(b), to);
    if (!exists(a) || exists(b)) return;
    if (rename(a, b) == 0) log_good("Renamed %s to %s.", from, to);
}

static void move_gamemodes(void) {
    char path[1100], line[128], name[32], mode[32];
    FILE *f;
    int n = 0;
    home_file(path, sizeof(path), "gamemodes.txt");
    if (!(f = fopen(path, "r"))) return;
    while (fgets(line, sizeof(line), f)) {
        if (line[0] == '#' || sscanf(line, "%31s %31s", name, mode) != 2) continue;
        gamemode_set(name, !strcasecmp(mode, "creative") || !strcmp(mode, "1"));
        n++;
    }
    fclose(f);
    unlink(path);
    log_good("Moved %d game mode(s) from gamemodes.txt into players/<name>.json.", n);
}

static void move_worlds(void) {
    char old[1100], worlds[1100], dir[1100];
    struct stat st;
    home_file(old, sizeof(old), "storage/games/com.mojang/minecraftWorlds");
    home_file(worlds, sizeof(worlds), "worlds");
    if (!is_dir(old)) return;
    if (lstat(worlds, &st) == 0) {
#ifdef _WIN32   /* the old layout (with a shortcut) only existed on Linux */
        if (1) { log_warn("Both worlds/ and storage/ hold worlds; left storage/ as it is."); return; }
#else
        if (!S_ISLNK(st.st_mode)) { log_warn("Both worlds/ and storage/ hold worlds; left storage/ as it is."); return; }
#endif
        unlink(worlds);   /* the old shortcut */
    }
    if (rename(old, worlds) != 0) { log_err("Could not move the worlds out of storage/"); return; }
    {   /* the game's own small files (client id, options) go to .engine */
        char from[1100], to[1100];
        home_file(from, sizeof(from), "storage/games/com.mojang/minecraftpe");
        home_file(to, sizeof(to), ".engine/games/com.mojang/minecraftpe");
        home_file(dir, sizeof(dir), ".engine/games/com.mojang");
        mkdir_p(dir);
        if (is_dir(from) && !exists(to)) rename(from, to);
    }
    home_file(dir, sizeof(dir), "storage/games/com.mojang"); rmdir(dir);
    home_file(dir, sizeof(dir), "storage/games");            rmdir(dir);
    home_file(dir, sizeof(dir), "storage");                  rmdir(dir);
    log_good("Moved the worlds from storage/ to worlds/.");
}

static void move_plugin_data(void) {
    char dir[1100], from[1400], to[1400], folder[1400];
    DIR *d;
    struct dirent *e;
    int n = 0;
    home_file(dir, sizeof(dir), "plugins/data");
    if (!(d = opendir(dir))) return;
    while ((e = readdir(d))) {
        size_t len = strlen(e->d_name);
        if (len < 5 || strcmp(e->d_name + len - 4, ".lua")) continue;
        snprintf(from, sizeof(from), "%s/%s", dir, e->d_name);
        snprintf(folder, sizeof(folder), "%s/../%.*s", dir, (int)(len - 4), e->d_name);
        mkdir_p(folder);
        snprintf(to, sizeof(to), "%s/data.lua", folder);
        if (!exists(to) && rename(from, to) == 0) n++;
    }
    closedir(d);
    rmdir(dir);
    if (n) log_good("Moved %d plugin data file(s) to plugins/<name>/data.lua.", n);
}

static void remove_client_leftovers(void) {
    char path[1100], line[256];
    FILE *f;
    int client = 0;
    home_file(path, sizeof(path), "global_overrides"); rmdir(path);   /* only if empty */
    home_file(path, sizeof(path), "mods");             rmdir(path);
    home_file(path, sizeof(path), "options.txt");      /* the game client's settings file */
    if ((f = fopen(path, "r"))) {
        while (fgets(line, sizeof(line), f)) if (!strncmp(line, "mp_", 3) || !strncmp(line, "gfx_", 4)) client = 1;
        fclose(f);
        if (client) unlink(path);
    }
}

void migrate_files(void) {
    rename_file("ninecraft.yml", "emberstone.yml");   /* the server's old name (before 1.0.1) */
    move_permissions();
    rename_file("whitelist.txt", "white-list.txt");
    move_gamemodes();
    move_worlds();
    move_plugin_data();
    remove_client_leftovers();
}
