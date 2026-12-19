/*
    World generators beyond the game's own three (old, infinite, flat):

      void     nothing at all, one bedrock block under the spawn (0, 64, 0) to stand on
      plugin   a PocketMine plugin's Generator class (MyPlot's plots, NotSoFlat...), run in a PHP
               process of its own (php/src/emberstone/GenWorker.php): a Unix socket on Linux; on Windows a
               local TCP port, written with a key in .engine/gen.port, the key sent first

    Such a world is the game's flat world underneath: the game makes each new chunk (on its
    background thread), then this replaces the chunk's blocks before anything else sees them, and the
    game works out light and heights again. Chunks already saved are loaded as they are.
    Which generator a world has is kept in worlds/<folder>/generator.txt.
*/
#include "server.h"
#include <pthread.h>
#include <sys/stat.h>
#ifndef _WIN32
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#endif
#include <errno.h>
#include <unistd.h>
#include <time.h>

#define CHUNK_IDS    0xa34    /* LevelChunk: block ids, index x << 11 | z << 7 | y */
#define CHUNK_DATA   0x8a34   /* block data, two per byte (even index: low half) */
#define CHUNK_MIN_X  0x04     /* the chunk's first block: x, y, z */
#define CHUNK_MIN_Z  0x0c
#define N_IDS        32768
#define N_DATA       16384

typedef struct {
    void *level;
    int kind;
    int seed;
    char cls[160];
    char options[2048];
} gen_world_t;

static gen_world_t worlds[MAX_WORLDS];
static int n_worlds_gen = 0;
static gen_world_t pending;
static int pending_set = 0;

static void (*load_chunk_orig)(void *source, void *chunk);
static void (*recalc_lights)(void *chunk);
static void (*recalc_heights)(void *chunk);
typedef struct { void *p; } chunk_source_ptr_t;
static chunk_source_ptr_t (GAME_ABI *create_generator_orig)(void *level, int type);

static void gen_file(char *path, size_t size, const char *folder) {
    snprintf(path, size, "%s/worlds/%s/generator.txt", server_home(), folder);
}

static void save_file(const char *folder, const gen_world_t *g) {
    char path[1200];
    FILE *f;
    snprintf(path, sizeof(path), "%s/worlds/%s", server_home(), folder);
    mkdir(path, 0755);
    gen_file(path, sizeof(path), folder);
    if (!(f = fopen(path, "w"))) { log_err("Could not write %s", path); return; }
    fprintf(f, "# How new chunks of this world are made (Emberstone). Don't change it once the world exists.\n");
    fprintf(f, "kind=%s\nseed=%d\nclass=%s\noptions=%s\n", g->kind == GEN_VOID ? "void" : "plugin", g->seed, g->cls, g->options);
    fclose(f);
}

static int read_file(const char *folder, gen_world_t *g) {
    char path[1200], line[2300];
    FILE *f;
    gen_file(path, sizeof(path), folder);
    if (!(f = fopen(path, "r"))) return 0;
    memset(g, 0, sizeof(*g));
    while (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = '\0';
        if (!strncmp(line, "kind=", 5)) g->kind = !strcmp(line + 5, "void") ? GEN_VOID : !strcmp(line + 5, "plugin") ? GEN_PLUGIN : 0;
        else if (!strncmp(line, "seed=", 5)) g->seed = atoi(line + 5);
        else if (!strncmp(line, "class=", 6)) snprintf(g->cls, sizeof(g->cls), "%s", line + 6);
        else if (!strncmp(line, "options=", 8)) snprintf(g->options, sizeof(g->options), "%s", line + 8);
    }
    fclose(f);
    return g->kind != 0;
}

/* world_load, before the game loads the world: which generator it gets. Returns the kind (0 = the game's) */
int generate_prepare(const char *folder, int create, int kind, int seed, const char *cls, const char *options) {
    gen_world_t g;
    memset(&g, 0, sizeof(g));
    pending_set = 0;
    if (!read_file(folder, &g)) {
        if (!create || (kind != GEN_VOID && kind != GEN_PLUGIN)) return 0;
        g.kind = kind;
        g.seed = seed;
        snprintf(g.cls, sizeof(g.cls), "%s", cls ? cls : "");
        snprintf(g.options, sizeof(g.options), "%s", options ? options : "");
        save_file(folder, &g);
    }
    pending = g;
    pending_set = 1;
    return g.kind;
}
void generate_done(void) { pending_set = 0; }

/* Level::_createGenerator: a world of ours is made by the flat generator underneath */
static GAME_ABI chunk_source_ptr_t create_generator_hook(void *level, int type) {
    if (pending_set && n_worlds_gen < MAX_WORLDS) {
        pending.level = level;
        worlds[n_worlds_gen++] = pending;   /* before its first chunk: the background thread only reads */
        pending_set = 0;
        type = 2;
    }
    return create_generator_orig(level, type);
}

static const gen_world_t *world_gen(void *level) {
    int i;
    for (i = 0; i < n_worlds_gen; i++) if (worlds[i].level == level) return &worlds[i];
    return NULL;
}

/* the world was unloaded: its pointer may come back for another world */
void generate_forget(void *level) {
    int i;
    for (i = 0; i < n_worlds_gen; i++) if (worlds[i].level == level) { worlds[i] = worlds[--n_worlds_gen]; return; }
}

const char *generate_kind_of(void *level) {
    const gen_world_t *g = world_gen(level);
    return !g ? NULL : g->kind == GEN_VOID ? "void" : g->cls;
}

/* ---- the PHP generator process ---- */
static pthread_mutex_t php_lock = PTHREAD_MUTEX_INITIALIZER;
static int php_fd = -1;
static time_t php_failed = 0;
static int php_warned = 0;

void generate_socket_path(char *out, size_t size) {
#ifdef _WIN32   /* "<port> <key>" of the helper's TCP port (not gen.sock: a server folder moved from Linux may hold that socket) */
    snprintf(out, size, "%s/.engine/gen.port", server_home());
#else
    snprintf(out, size, "%s/.engine/gen.sock", server_home());
#endif
}

static int php_connect(void) {
#ifdef _WIN32
    char path[1100], line[128], key[80];
    int port = 0, n;
    FILE *f;
    struct sockaddr_in a;
    DWORD tv = 30000;
    SOCKET s;
    generate_socket_path(path, sizeof(path));
    if (!(f = fopen(path, "r"))) return -1;
    n = fgets(line, sizeof(line), f) && sscanf(line, "%d %64s", &port, key) == 2;
    fclose(f);
    if (!n || port <= 0 || port > 65535) return -1;
    if ((s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP)) == INVALID_SOCKET) return -1;
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_port = htons((unsigned short)port);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (connect(s, (struct sockaddr *)&a, sizeof(a)) != 0) { closesocket(s); return -1; }
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&tv, sizeof(tv));
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char *)&tv, sizeof(tv));
    n = snprintf(line, sizeof(line), "%s\n", key);
    if (send(s, line, n, 0) != n) { closesocket(s); return -1; }
    return (int)s;
#else
    struct sockaddr_un a;
    struct timeval tv = {30, 0};
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) return -1;
    memset(&a, 0, sizeof(a));
    a.sun_family = AF_UNIX;
    generate_socket_path(a.sun_path, sizeof(a.sun_path));
    if (connect(fd, (struct sockaddr *)&a, sizeof(a)) != 0) { close(fd); return -1; }
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    return fd;
#endif
}

#ifdef _WIN32   /* sockets aren't files there */
#define gen_write(fd, b, n) send((SOCKET)(fd), (const char *)(b), (int)(n), 0)
#define gen_read(fd, b, n)  recv((SOCKET)(fd), (char *)(b), (int)(n), 0)
#else
#define gen_write write
#define gen_read  read
#endif
static int write_all(int fd, const char *b, size_t n) {
    while (n) { ssize_t w = gen_write(fd, b, n); if (w <= 0) { if (w < 0 && errno == EINTR) continue; return 0; } b += w; n -= (size_t)w; }
    return 1;
}
static int read_all(int fd, unsigned char *b, size_t n) {
    while (n) { ssize_t r = gen_read(fd, b, n); if (r <= 0) { if (r < 0 && errno == EINTR) continue; return 0; } b += r; n -= (size_t)r; }
    return 1;
}

/* the plugin's generator makes chunk cx, cz: ids and data in the chunk's own layout. 0 = it couldn't */
static int php_generate(const gen_world_t *g, int cx, int cz, unsigned char *ids, unsigned char *data) {
    char req[2600];
    unsigned char status;
    int i, ok = 0;
    pthread_mutex_lock(&php_lock);
    /* at start-up the plugins may not be running yet: wait for them (not again soon after a failure) */
    for (i = 0; php_fd < 0 && i < 150 && time(NULL) - php_failed > 10; i++) {
        if ((php_fd = php_connect()) >= 0) break;
        usleep(200000);
    }
    if (php_fd < 0) {
        php_failed = time(NULL);
        if (!php_warned++) log_err("World generator %s isn't running (is its plugin loaded?): new chunks stay empty", g->cls);
        pthread_mutex_unlock(&php_lock);
        return 0;
    }
    snprintf(req, sizeof(req), "%s\t%d\t%s\t%d\t%d\n", g->cls, g->seed, g->options, cx, cz);
    if (write_all(php_fd, req, strlen(req)) && read_all(php_fd, &status, 1) && read_all(php_fd, ids, N_IDS) && read_all(php_fd, data, N_DATA)) {
        ok = status == 1;
        php_warned = 0;
    } else {
        sock_close(php_fd);   /* it stopped (plugins reloaded): connect again next time */
        php_fd = -1;
        log_err("World generator %s stopped answering", g->cls);
    }
    pthread_mutex_unlock(&php_lock);
    return ok;
}

/* FlatLevelSource::loadChunk, on the game's background thread */
static void load_chunk_hook(void *source, void *chunk) {
    const gen_world_t *g;
    unsigned char *ids, *data;
    load_chunk_orig(source, chunk);
    if (!(g = world_gen(*(void **)chunk))) return;
    ids = (unsigned char *)chunk + CHUNK_IDS;
    data = (unsigned char *)chunk + CHUNK_DATA;
    if (g->kind == GEN_PLUGIN) {
        int cx = *(int *)((char *)chunk + CHUNK_MIN_X) >> 4, cz = *(int *)((char *)chunk + CHUNK_MIN_Z) >> 4;
        int ok;
        if (!strncmp(g->cls, "lua:", 4)) {   /* a Lua plugin's generator (lua_gen.c) */
            static int warned;
            int r = lua_gen_chunk(g->cls + 4, g->seed, g->options, cx, cz, ids, data);
            if (r < 0 && !warned++) log_err("World generator %s isn't running (is its Lua plugin loaded?): new chunks stay empty", g->cls + 4);
            if (r >= 0) warned = 0;
            ok = r == 1;
        } else {
            ok = php_generate(g, cx, cz, ids, data);
        }
        if (!ok) { memset(ids, 0, N_IDS); memset(data, 0, N_DATA); }
    } else {
        memset(ids, 0, N_IDS);
        memset(data, 0, N_DATA);
        if (*(int *)((char *)chunk + CHUNK_MIN_X) == 0 && *(int *)((char *)chunk + CHUNK_MIN_Z) == 0) ids[64] = 7;   /* bedrock at 0, 64, 0 */
    }
    recalc_lights(chunk);
    recalc_heights(chunk);
}

void generate_install(void) {
    *(void **)&recalc_lights = game_sym("_ZN10LevelChunk17recalcBlockLightsEv");
    *(void **)&recalc_heights = game_sym("_ZN10LevelChunk15recalcHeightmapEv");
    if (!recalc_lights || !recalc_heights) { log_err("Void and plugin worlds won't work (chunk functions not found)"); return; }
    *(void **)&load_chunk_orig = hook_install_stub(game_sym("_ZN15FlatLevelSource9loadChunkER10LevelChunk"), (void *)load_chunk_hook);
    *(void **)&create_generator_orig = hook_install_stub(game_sym("_ZN5Level16_createGeneratorE13GeneratorType"), (void *)create_generator_hook);
    if (!load_chunk_orig || !create_generator_orig) log_err("Void and plugin worlds won't work (generator hooks failed)");
}
