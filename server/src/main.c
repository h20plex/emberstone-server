/*
    Emberstone Server - start-up, main loop and shutdown.

    emberstone-server [--home <folder>] [--game <folder>]
      --home  where server.properties, worlds/, players/, plugins/ and server.log
              live (default: the current folder)
      --game  the folder with lib/x86/libminecraftpe.so and assets/
              (default: found next to this program)
*/
#include "server.h"
#include "plugins.h"
#include <signal.h>
#include <unistd.h>
#include <limits.h>
#include <sys/stat.h>
#ifndef _WIN32
#include <sys/socket.h>
#include <netinet/in.h>
#endif

static char home[PATH_MAX], game[PATH_MAX];
static volatile sig_atomic_t stop_signal = 0;
static int stopping = 0;

const char *server_home(void) { return home; }
const char *server_game_dir(void) { return game; }
void server_request_stop(void) { stopping = 1; }

void home_file(char *out, size_t size, const char *name) { snprintf(out, size, "%s/%s", home, name); }

void mkdir_p(const char *path) {
    char tmp[1100];
    size_t i;
    snprintf(tmp, sizeof(tmp), "%s", path);
    for (i = 1; tmp[i]; i++) {
        if (tmp[i] == '/') { tmp[i] = '\0'; mkdir(tmp, 0755); tmp[i] = '/'; }
    }
    mkdir(tmp, 0755);
}

long mono_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000L + ts.tv_nsec / 1000000L;
}

static void on_signal(int sig) { (void)sig; stop_signal = 1; }
#ifdef _WIN32
/* Ctrl+C, or the window's close button: save and stop. Windows ends the
   program a few seconds after a close, so this waits for the main loop. */
static BOOL WINAPI on_console_event(DWORD type) {
    (void)type;
    stop_signal = 1;
    Sleep(10000);
    return TRUE;
}
#endif

static int has_game(const char *dir) {
    char p[PATH_MAX + 64];
    snprintf(p, sizeof(p), "%s/lib/x86/libminecraftpe.so", dir);
    return access(p, R_OK) == 0;
}

/* look upward from this program's folder for lib/x86/libminecraftpe.so */
static void find_game(void) {
    char exe[PATH_MAX], *slash;
    if (!nc_exe_path(exe, sizeof(exe))) return;
    while ((slash = strrchr(exe, '/')) && slash != exe) {
        *slash = '\0';
        if (has_game(exe)) { snprintf(game, sizeof(game), "%s", exe); return; }
    }
}

static int no_setup;   /* --no-setup */
static int any_game;   /* --any-game: skip the check that the game file is Mojang's original */

static int parse_args(int argc, char **argv) {
    int i;
    if (!getcwd(home, sizeof(home))) snprintf(home, sizeof(home), ".");
    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--home") && i + 1 < argc) {
            if (!realpath(argv[++i], home)) {
                mkdir_p(argv[i]);
                if (!realpath(argv[i], home)) snprintf(home, sizeof(home), "%s", argv[i]);
            }
        } else if (!strcmp(argv[i], "--game") && i + 1 < argc) {
            if (!realpath(argv[++i], game)) snprintf(game, sizeof(game), "%s", argv[i]);
        } else if (!strcmp(argv[i], "--no-setup")) {
            no_setup = 1;
        } else if (!strcmp(argv[i], "--any-game")) {
            any_game = 1;
        } else if (!strcmp(argv[i], "--version")) {
            printf("Emberstone Server %s (Minecraft PE 0.11.1)\n", SERVER_VERSION);
            return 1;
        } else {
            printf("Emberstone Server %s for Minecraft PE 0.11.1\n\n", SERVER_VERSION);
            printf("  %s [--home <folder>] [--game <folder>] [--no-setup]\n\n", argv[0]);
            printf("  --home   server folder: server.properties, worlds/, players/, plugins/, server.log\n");
            printf("           (default: the current folder)\n");
            printf("  --game   folder with lib/x86/libminecraftpe.so and assets/\n");
            printf("           (default: found next to this program)\n");
            printf("  --no-setup  first start: no questions, the default settings\n");
            printf("  --any-game  use a game file that isn't Mojang's original (unsafe: it is code that runs here)\n");
            return 1;
        }
    }
    return 0;
}

static void shutdown_server(void) {
    log_line("Saving the world and stopping...");
    players_save_all(0);
    remote_stop();
    plugins_stop();
    world_close();
    log_good("World saved.");
    log_line("Server stopped.");
}

int autosave_on = 1;                 /* /save-off turns it off */
tick_stats_t tick_stats;             /* /timings */
long server_started;                 /* /status */
double ticks_per_second = 20.0;

#ifdef _WIN32
static int started;   /* the server got as far as "ready" */

/* double-clicked (this window is ours alone) and stopped while starting: keep the window open to read why */
static void keep_window_open(void) {
    DWORD ids[2];
    if (started || GetConsoleProcessList(ids, 2) != 1 || !_isatty(0)) return;
    fprintf(console_window(), "\n  Press Enter to close this window...");
    fflush(console_window());
    getchar();
}
#endif

int main(int argc, char **argv) {
    long next_tick, last_second, last_autosave, last_background, t0 = mono_ms();
    char line[256];

#ifdef _WIN32
    { WSADATA wsa; WSAStartup(MAKEWORD(2, 2), &wsa); }
    SetConsoleOutputCP(CP_UTF8);
    atexit(keep_window_open);
#endif
    if (parse_args(argc, argv)) return 0;
    mkdir_p(home);
    console_setup(home);
    crash_install(home);
    console_banner();
    /* the game: --game, else unpacked from the owner's APK, else next to this program */
    if (!game[0] && !apk_setup(home, game, sizeof(game))) find_game();
    if ((!game[0] || !has_game(game)) && !no_setup && setup_ask_apk(home, game, sizeof(game))) console_banner();
    if (game[0] && has_game(game) && !any_game && !game_file_genuine(game)) {
        log_err("The game file in %s/lib/x86/ isn't Mojang's original Minecraft PE 0.11.1 (x86).", game);
        log_err("It may have been changed. It is program code that would run on this computer, so it isn't used.");
        log_err("Give the server your own original APK instead (put it in %s and start again).", home);
        return 1;
    }
    if (!game[0] || !has_game(game)) {
        log_err("Emberstone Server needs Minecraft PE 0.11.1 to run, and doesn't include it.");
        log_err("Put your own Minecraft PE 0.11.1 APK (x86 build) in this folder and start again:");
        log_err("  %s", home);
        log_err("(or point --game at a folder with lib/x86/libminecraftpe.so and assets/)");
        log_err("Use a copy you own. The server checks it against Mojang's signature, but please do your own");
        log_err("due diligence too: see SAFETY.md.");
        return 1;
    }
    if (game_load()) return 1;
    if (!game_version_ok()) return 1;

    migrate_files();      /* old folder layout -> PocketMine-style, once */
    {
        char props_path[1100], first_op[32] = "";
        int first;
        home_file(props_path, sizeof(props_path), "server.properties");
        first = access(props_path, F_OK) != 0;
        properties_load();
        if (first && !no_setup) {
            setup_first_run(first_op, sizeof(first_op));
            console_banner();
        }
        permissions_load();
        if (first_op[0] && op_find(first_op) < 0) op_add(first_op);
    }
    access_load();
    gamemode_load();
    gamemode_install();
    commands_install();
    rules_install();
    updates_install();
    worlds_install();
    generate_install();
    access_install();
    packet_guard_install();
    inv_guard_install();
    move_guard_install();
    spawns_install();
    drops_install();
    plugin_api_install();

    {   /* the game's network layer doesn't say when the port is taken */
        int fd = socket(AF_INET, SOCK_DGRAM, 0);
        struct sockaddr_in a;
        memset(&a, 0, sizeof(a));
        a.sin_family = AF_INET;
        a.sin_port = htons((unsigned short)props.port);
        if (fd >= 0 && bind(fd, (struct sockaddr *)&a, sizeof(a)) < 0) {
            log_err("Port %d is already in use (is another server running?).", props.port);
            log_err("Stop the other server, or change server-port in server.properties.");
            sock_close(fd);
            return 1;
        }
        if (fd >= 0) sock_close(fd);
    }
    log_line("Starting world worlds/%s...", props.level_name);
    if (world_start(props.level_name, props.server_name, seed_from_text(props.level_seed),
                    props.gamemode, props.port, props.max_players)) {
        log_err("Could not start the world (is port %d already in use?)", props.port);
        return 1;
    }
    rules_world_ready();
    plugins_languages(props.plugins);
    plugins_begin();
    crash_install(home);   /* again: the game sets its own handlers while it loads */
    remote_start();
#ifdef _WIN32
    started = 1;
#endif
    log_good("\"%s\" is ready on port %d (max %d players), started in %ld ms.",
             props.server_name, props.port, props.max_players, mono_ms() - t0);
    console_lan_addresses(props.port);

    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);
#ifdef _WIN32
    SetConsoleCtrlHandler(on_console_event, TRUE);
#else
    signal(SIGHUP, on_signal);
    signal(SIGPIPE, SIG_IGN);
#endif
    console_start_input();

    next_tick = last_second = last_autosave = last_background = mono_ms();
    server_started = tick_stats.since = mono_ms();
    {
    long ticks_this_second = 0;
    while (!stopping) {
        long now = mono_ms();
        int ticks = 0;
        if (stop_signal) break;
        while (console_pop(line, sizeof(line))) command_run(NULL, line);
        remote_tick();
        /* finished chunk work is handed over at the game's own pace (40 a
           second); faster makes huge chunk batches that clients drop */
        if (now - last_background >= 25) { last_background = now; game_background_work(); }
        while (now >= next_tick && ticks < 5) {   /* 20 ticks a second */
            struct timespec a, b, c;
            double w, pl;
            clock_gettime(CLOCK_MONOTONIC, &a);
            world_tick();
            inv_guard_tick();
            clock_gettime(CLOCK_MONOTONIC, &b);
            plugins_tick();
            clock_gettime(CLOCK_MONOTONIC, &c);
            w = (b.tv_sec - a.tv_sec) * 1000.0 + (b.tv_nsec - a.tv_nsec) / 1e6;
            pl = (c.tv_sec - b.tv_sec) * 1000.0 + (c.tv_nsec - b.tv_nsec) / 1e6;
            tick_stats.ticks++;
            tick_stats.world_ms += w;
            tick_stats.plugin_ms += pl;
            if (w + pl > tick_stats.max_ms) tick_stats.max_ms = w + pl;
            if (w + pl > 50.0) tick_stats.slow++;
            ticks_this_second++;
            next_tick += 50;
            ticks++;
        }
        if (now - next_tick > 1000) next_tick = now;   /* far behind: skip ahead */
        if (now - last_second >= 1000) {
            ticks_per_second = ticks_this_second * 1000.0 / (double)(now - last_second);
            ticks_this_second = 0;
            last_second = now;
            players_update();
        }
        if (autosave_on && now - last_autosave >= 5 * 60 * 1000) {    /* autosave */
            last_autosave = now;
            world_save();
            players_save_all(1);
            plugins_save();
        }
        if (next_tick > mono_ms()) usleep(2000);
    }
    }
    shutdown_server();
    fflush(stdout);
    _exit(0);   /* the game's own shutdown can hang on its threads */
}
