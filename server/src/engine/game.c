/*
    The game layer: loads Mojang's libminecraftpe.so (0.11.1 x86) with no
    client, starts the world in the game's own dedicated-server class
    (ServerInstance) and wraps what the rest of the server needs to do with
    players and items. All game offsets live in this file.
*/
#include "server.h"
#include <ninecraft/android/android_alloc.h>
#include <ninecraft/patch/patch_address.h>
#include <ancmp/android_dlfcn.h>
#include <ancmp/linker.h>
#include <ctype.h>
#include <math.h>
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO_WARNINGS
#include <stb_image.h>
#include <strings.h>
#include <unistd.h>
#ifndef _WIN32
#include <sys/mman.h>
#endif
#include <sys/stat.h>
#include <pthread.h>
#include <time.h>

/* ---- MCPE 0.11.1 x86 layout ---- */
#define LEVEL_PLAYERS_LIST       0x44    /* singly linked list: {next, Player*} */
#define PLAYER_NAME              0xc74   /* std::string */
#define PLAYER_GUID              0xc88   /* RakNetGUID */
#define PLAYER_INVENTORY         0xca8
#define ENTITY_POS               0x18    /* x, y (eyes), z */
#define ENTITY_YAW               0x54
#define ENTITY_PITCH             0x58
#define ENTITY_HEIGHT            0xa8    /* eyes above feet */
#define ENTITY_UNIQUE_ID         0x114
#define ENTITY_FALL_DISTANCE     0x108    /* float; Entity::checkFallDamage */
#define ITEM_NAME                0x44    /* "item.x" */
#define TILE_NAME                0x88    /* "tile.x" */
#define ITEMINSTANCE_VALID       0x0c
#define INSTANCE_SIZE            0x18
#define INSTANCE_SENDER          0x08    /* RakNetPacketSender* */
#define INSTANCE_LEVEL           0x10    /* ServerLevel* */
#define INSTANCE_HANDLER         0x14    /* ServerNetworkHandler* */
#define INSTANCE_GAMEMODE        0x0c    /* GameMode* */
#define INSTANCE_RAKNET          0x04    /* RakNetInstance*; its +4 is the RakPeer */
#define STORAGE_SOURCE_SIZE      0x08

typedef struct {
    int seed;
    int game_type;      /* 0 survival, 1 creative */
    int flat;
    int generator;      /* 1 = infinite */
    int spawn[3];       /* TilePos, MIN = no fixed spawn */
} level_settings_t;

static void *lib;
static void *instance;

static void *(*game_new)(unsigned int);
static void (*storage_source_ctor)(void *self, android_string_t *path);
static void (*instance_ctor)(void *self, void *source);
static void (*instance_load)(void *self, android_string_t *id, android_string_t *name, level_settings_t *s);
static void (*instance_start)(void *self, android_string_t *name, int port, int max);
static void (*instance_tick)(void *self);
static void (*instance_dtor)(void *self);
static void (*level_save)(void *level);
static void (*level_save_all)(void *level);
static void *(*level_get_data)(void *level);
static int (*level_data_type)(void *data);
static void (*level_data_set_type)(void *data, int type);
static void (*level_set_time)(void *level, long t);
static void (*handler_allow_incoming)(void *handler, android_string_t *name);   /* announces the server name to the world list */
static int (*level_get_time)(void *level);
static void *(*pool_get)(void);
static pthread_t main_thread;
static volatile int closing_world;
static int in_pump;
static void (*pool_process)(void *pool);
static int *tile_pos_min;

static void *(*get_player_by_guid)(void *handler, void *guid);
static void (*display_message)(void *player, android_string_t *text);
static void (*display_game_message)(void *handler, android_string_t *src, android_string_t *msg);
static void (*disconnect)(void *handler, void *guid, android_string_t *reason);
static void (*send_inventory)(void *player);
static void (*packet_ctor)(void *packet);
static void **move_packet_vt;
static void (*entity_set_pos)(void *e, float x, float y, float z);
static void (*item_instance_ctor)(void *ii, int id, int count, int aux);
static void (*inventory_add)(void *inv, void *ii);
static void *(*spawn_at)(void *e, void *ii, float y);
static void **items, **tiles;   /* the game's Item::items[512] and Tile::tiles[256] arrays */

void *game_sym(const char *name) { return android_dlsym(lib, name); }
/* where the game file sits in memory (crash reports name places as game offsets) */
uintptr_t game_base(void) { return lib ? (uintptr_t)((soinfo *)lib)->base : 0; }
size_t game_size(void) { return lib ? (size_t)((soinfo *)lib)->size : 0; }

#define NEED(var, name) do { *(void **)&(var) = game_sym(name); \
    if (!(var)) { log_err("The game file is missing %s (is it MCPE 0.11.1 x86?)", name); return 1; } } while (0)

/* Blocks and items look up their texture positions while they are set up,
   so the two layout files (images/terrain.meta, images/items.meta) are
   loaded like the game's Minecraft::init() does. Only position data, no
   images. TextureAtlas::load asks a Minecraft object for the platform
   (vtable slot 8); a tiny stand-in answers that. */
#define ATLAS_SIZE 0x38
static void *platform;
/* Every joining player gets a "client skin" that registers a texture with
   the client's texture list (Textures, only a std::vector at +0x58 is used
   there). A server has no client, so it gets an empty stand-in. */
static void *textures_stand_in[0x100];
static void *fake_minecraft_vt[16];
static void *fake_minecraft[4];
static void *fake_get_platform(void *self) { (void)self; return platform; }
typedef struct { void *ptr; int *ctrl; } shared_ptr_t;
static int atlas_ctrl[2][5];   /* shared_ptr control blocks that never free */

static int load_atlas(const char *file, int type, const char *global, const char *setter) {
    void (*ctor)(void *, android_string_t *, int);
    void (*load)(void *, void *);
    void (*set)(shared_ptr_t *);
    shared_ptr_t *slot, arg;
    android_string_t path;
    void *atlas;
    NEED(ctor, "_ZN12TextureAtlasC1ERKSs11TextureFile");
    NEED(load, "_ZN12TextureAtlas4loadEP9Minecraft");
    NEED(slot, global);
    NEED(set, setter);
    atlas = game_new(ATLAS_SIZE);
    android_string_cstr(&path, (char *)file);
    ctor(atlas, &path, type);
    android_string_destroy(&path);
    load(atlas, fake_minecraft);
    atlas_ctrl[type][1] = atlas_ctrl[type][2] = 1 << 28;
    atlas_ctrl[type][3] = (int)(uintptr_t)atlas;
    slot->ptr = atlas;
    slot->ctrl = atlas_ctrl[type];
    arg = *slot;
    set(&arg);
    return 0;
}


/* ---- small code patches ---- */
void patch_bytes(void *addr, const void *bytes, size_t size, int executable) {
    patch_address(addr, (void *)bytes, size, executable ? PATCH_ADDRESS_PROT_XR : PATCH_ADDRESS_PROT_RW);
}
void hook_set(hook_t *h, int on) { patch_bytes(h->target, on ? h->jump : h->orig, 5, 1); }
int hook_install(hook_t *h, void *target, void *fn) {
    int32_t rel;
    if (!target) return 0;
    h->target = target;
    memcpy(h->orig, target, 5);
    rel = (int32_t)((uintptr_t)fn - ((uintptr_t)target + 5));
    h->jump[0] = 0xE9;
    memcpy(h->jump + 1, &rel, 4);
    hook_set(h, 1);
    return 1;
}

/* A hook that stays in place: the first instructions of the game function are copied into a small stub that then
   jumps back into the rest of it, so the original can be called at any time, from any thread, without unpatching.
   Only knows the instructions game functions start with (push reg, mov %esp,%ebp, sub $n,%esp, call get_pc_thunk);
   returns NULL for anything else. */
void *hook_install_stub(void *target, void *fn) {
    static unsigned char *pool;
    static size_t used;
    unsigned char *t = (unsigned char *)target, *s;
    size_t n = 0, o = 0;
    unsigned char jump[5];
    int32_t rel;
    if (!target) return NULL;
    if (!pool) {
#ifdef _WIN32
        pool = VirtualAlloc(NULL, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
        if (!pool) return NULL;
#else
        pool = mmap(NULL, 4096, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (pool == MAP_FAILED) { pool = NULL; return NULL; }
#endif
    }
    if (used + 64 > 4096) return NULL;
    s = pool + used;
    while (n < 5) {
        unsigned char b = t[n];
        if (b >= 0x50 && b <= 0x57) { s[o++] = b; n += 1; }                                   /* push reg */
        else if (b == 0x89 && t[n + 1] == 0xe5) { s[o++] = b; s[o++] = 0xe5; n += 2; }         /* mov %esp,%ebp */
        else if (b == 0x83 && t[n + 1] == 0xec) { memcpy(s + o, t + n, 3); o += 3; n += 3; }   /* sub $imm8,%esp */
        else if (b == 0xe8) {                                                                   /* call rel32 */
            uintptr_t dest = (uintptr_t)t + n + 5 + *(int32_t *)(t + n + 1), back = (uintptr_t)t + n + 5;
            s[o++] = 0x68; memcpy(s + o, &back, 4); o += 4;                                     /* push return address */
            rel = (int32_t)(dest - ((uintptr_t)s + o + 5));
            s[o++] = 0xe9; memcpy(s + o, &rel, 4); o += 4;                                      /* jmp to the callee */
            n += 5;
            if (n >= 5) { used += o; goto patch; }                                              /* the callee returns into the game */
        }
        else return NULL;
    }
    rel = (int32_t)(((uintptr_t)t + n) - ((uintptr_t)s + o + 5));
    s[o++] = 0xe9; memcpy(s + o, &rel, 4); o += 4;
    used += o;
patch:
    used = (used + 15) & ~(size_t)15;
    rel = (int32_t)((uintptr_t)fn - ((uintptr_t)t + 5));
    jump[0] = 0xE9; memcpy(jump + 1, &rel, 4);
    patch_bytes(target, jump, 5, 1);
    return s;
}

/* Grass and leaf colors come from two color-map pictures that the client
   loads at start-up. The server colors new land with them and sends the
   colors with each chunk, so without them grass shows up purple. */
typedef struct { int width, height; android_string_t pixels; int format, unknown0, mipmap_level; } image_data_t;

static void load_color_map(const char *file, const char *setter) {
    char path[1100];
    int w, h;
    unsigned char *px;
    image_data_t img;
    void (*set)(image_data_t *) = (void (*)(image_data_t *))game_sym(setter);
    snprintf(path, sizeof(path), "%s/assets/images/colormap/%s", server_game_dir(), file);
    if (!set || !(px = stbi_load(path, &w, &h, NULL, STBI_rgb_alpha))) {
        log_warn("Could not load %s: grass/leaf colors will be wrong", path);
        return;
    }
    memset(&img, 0, sizeof(img));
    img.width = w;
    img.height = h;
    android_string_cstrl(&img.pixels, (char *)px, (size_t)w * h * 4);
    set(&img);                         /* the game keeps its own copy */
    android_string_destroy(&img.pixels);
    stbi_image_free(px);
}

/* ---- loading ---- */
int game_load(void) {
    char path[1100];
    void (*init_fn)(void);
    void (*pool_start)(int);
    void (*plat_ctor)(void *);
    static const char *content_init[] = {
        "_ZN8Material13initMaterialsEv", "_ZN4Tile9initTilesEv", "_ZN9MobEffect11initEffectsEv",
        "_ZN4Item9initItemsEv", "_ZN5Biome10initBiomesEv", "_ZN10TileEntity16initTileEntitiesEv", NULL
    };
    int i;
    long cpus;

    snprintf(path, sizeof(path), "%s/lib/x86/libminecraftpe.so", server_game_dir());
    if (access(path, R_OK) != 0) {
        log_err("Can't find the game file %s", path);
        return 1;
    }
    android_linker_init();
    main_thread = pthread_self();
    platform_link_setup();
    lib = android_dlopen(path, ANDROID_RTLD_LAZY);
    if (!lib) { log_err("Could not load %s: %s", path, android_dlerror()); return 1; }
    android_alloc_setup_hooks(lib);

    NEED(plat_ctor, "_ZN11AppPlatformC2Ev");
    NEED(game_new, "_Znwj");
    NEED(storage_source_ctor, "_ZN30ExternalFileLevelStorageSourceC1ERKSs");
    NEED(instance_ctor, "_ZN14ServerInstanceC1ER18LevelStorageSource");
    NEED(instance_load, "_ZN14ServerInstance9loadLevelESsSsRK13LevelSettings");
    NEED(instance_start, "_ZN14ServerInstance11startServerESsii");
    NEED(instance_tick, "_ZN14ServerInstance4tickEv");
    NEED(instance_dtor, "_ZN14ServerInstanceD1Ev");
    NEED(level_save, "_ZN5Level12saveGameDataEv");
    NEED(level_save_all, "_ZN5Level14onAppSuspendedEv");
    NEED(level_get_data, "_ZN5Level12getLevelDataEv");
    NEED(level_data_type, "_ZNK9LevelData11getGameTypeEv");
    NEED(level_data_set_type, "_ZN9LevelData11setGameTypeEi");
    NEED(level_set_time, "_ZN5Level7setTimeEl");
    NEED(handler_allow_incoming, "_ZN20ServerNetworkHandler24allowIncomingConnectionsESs");
    NEED(level_get_time, "_ZNK5Level7getTimeEv");
    NEED(pool_get, "_ZN19BackgroundQueuePool11getInstanceEv");
    NEED(pool_process, "_ZN19BackgroundQueuePool17processCoroutinesEv");
    NEED(pool_start, "_ZN19BackgroundQueuePool5startEi");
    NEED(tile_pos_min, "_ZN7TilePos3MINE");
    NEED(get_player_by_guid, "_ZN20ServerNetworkHandler9getPlayerERKN6RakNet10RakNetGUIDE");
    NEED(display_message, "_ZN12ServerPlayer20displayClientMessageERKSs");
    NEED(display_game_message, "_ZN20ServerNetworkHandler18displayGameMessageERKSsS1_");
    NEED(disconnect, "_ZN20ServerNetworkHandler16disconnectClientERKN6RakNet10RakNetGUIDERKSs");
    NEED(send_inventory, "_ZN6Player13sendInventoryEv");
    NEED(packet_ctor, "_ZN6PacketC2Ev");
    NEED(move_packet_vt, "_ZTV16MovePlayerPacket");
    NEED(entity_set_pos, "_ZN6Entity6setPosEfff");
    NEED(item_instance_ctor, "_ZN12ItemInstanceC1Eiii");
    NEED(inventory_add, "_ZN9Inventory3addEP12ItemInstance");
    NEED(spawn_at, "_ZN6Entity15spawnAtLocationERK12ItemInstancef");
    NEED(items, "_ZN4Item5itemsE");
    NEED(tiles, "_ZN4Tile5tilesE");

    platform = platform_create(plat_ctor);
    fake_minecraft_vt[8] = (void *)fake_get_platform;
    fake_minecraft[0] = fake_minecraft_vt;
    if (load_atlas("images/terrain.meta", 0, "_ZN9Minecraft20_terrainTextureAtlasE", "_ZN4Tile15setTextureAtlasESt10shared_ptrI12TextureAtlasE")) return 1;
    if (load_atlas("images/items.meta", 1, "_ZN9Minecraft18_itemsTextureAtlasE", "_ZN4Item15setTextureAtlasESt10shared_ptrI12TextureAtlasE")) return 1;
    /* what Minecraft::init does, minus the client */
    for (i = 0; content_init[i]; i++) {
        NEED(init_fn, content_init[i]);
        init_fn();
    }
    {
        void **skin_textures;
        NEED(skin_textures, "_ZN18ClientSkinInfoData8texturesE");
        *skin_textures = textures_stand_in;
    }
    {
        /* The game's fast sin/cos read a 65536-entry table that the client
           fills at start-up (MinecraftClient::init). Without it every angle
           is 0: mobs can't turn, and world generation can't place
           strongholds and loops forever looking for one. */
        float *sin_table; const float *sin_scale;
        NEED(sin_table, "_ZN3Mth4_sinE");
        NEED(sin_scale, "_ZN3Mth9_sinScaleE");
        for (i = 0; i < 0x10000; i++) sin_table[i] = (float)sin((double)((float)i * (1.0f / *sin_scale)));
    }
    load_color_map("grass.png", "_ZN12FoliageColor14setGrassColorsERK9ImageData");
    load_color_map("foliage.png", "_ZN12FoliageColor16setFoliageColorsERK9ImageData");
#ifdef _WIN32
    { SYSTEM_INFO si; GetSystemInfo(&si); cpus = (long)si.dwNumberOfProcessors; }
#else
    cpus = sysconf(_SC_NPROCESSORS_ONLN);
#endif
    pool_start(cpus < 1 ? 1 : cpus > 4 ? 4 : (int)cpus);   /* world generation workers */
    return 0;
}

void game_background_work(void) {
    pool_process(pool_get());
}

/* The game's own waits (like pausing its worker threads when the world
   closes) sleep on the main thread. Workers can need the main thread to
   take their finished chunks first, so while closing we keep handing work
   back from inside those sleeps instead of waiting forever. */

int game_nanosleep(const struct timespec *want, struct timespec *left) {
    if (closing_world && !in_pump && pool_get && pthread_equal(pthread_self(), main_thread)) {
        in_pump = 1;
        pool_process(pool_get());
        in_pump = 0;
    }
#ifdef _WIN32   /* the game's timespec (two 32-bit numbers) isn't Windows' own */
    {
        extern int android_nanosleep(const void *req, void *rem);
        return android_nanosleep(want, left);
    }
#else
    return nanosleep(want, left);
#endif
}

static void *close_watchdog(void *arg) {
    (void)arg;
    sleep(20);
    log_warn("The world took too long to close; it was already saved, so quitting anyway.");
    _exit(0);
    return NULL;
}

/* ---- world ---- */
/* Every world is the game's own ServerInstance + ServerLevel (built by ServerInstance::loadLevel, as the
   first one). Slot 0 is the main world, the one the network runs on; the others are ticked here and their
   players are routed by level/worlds.c. */
typedef struct { char folder[128]; void *instance; int unloading; } world_slot_t;
static world_slot_t extra[MAX_WORLDS];
static int n_worlds;
static void *storage_source;

int world_count(void) { return n_worlds; }
void *world_level_at(int i) { return i >= 0 && i < n_worlds && extra[i].instance ? *(void **)((char *)extra[i].instance + INSTANCE_LEVEL) : NULL; }
const char *world_folder_at(int i) { return i >= 0 && i < n_worlds ? extra[i].folder : NULL; }
int world_find(const char *folder) {
    int i;
    for (i = 0; i < n_worlds; i++) if (extra[i].instance && !strcasecmp(extra[i].folder, folder)) return i;
    return -1;
}
int world_index_of_level(void *level) {
    int i;
    for (i = 0; i < n_worlds; i++) if (level && world_level_at(i) == level) return i;
    return -1;
}

/* load worlds/<folder> (create = make it with the game's own generator if it isn't there): its index, or -1 */
int world_load(const char *folder, int create, int seed, int generator) {
    return world_load_gen(folder, create, seed, generator, NULL, NULL);
}

/* generator: 0 old, 1 infinite, 2 flat (the game's), GEN_VOID, GEN_PLUGIN (a plugin's class + its options) */
int world_load_gen(const char *folder, int create, int seed, int generator, const char *cls, const char *options) {
    int kind;
    char path[1200];
    struct stat st;
    android_string_t s_id, s_name;
    level_settings_t settings;
    void *inst, *level;
    int i = world_find(folder);
    if (i >= 0) return i;
    if (!storage_source || n_worlds >= MAX_WORLDS || !folder[0] || strchr(folder, '/') || strstr(folder, "..")) return -1;
    snprintf(path, sizeof(path), "%s/worlds/%s", server_home(), folder);
    if (stat(path, &st) != 0 && !create) return -1;
    memset(&settings, 0, sizeof(settings));
    settings.seed = seed;
    settings.game_type = world_creative();
    kind = generate_prepare(folder, create, generator, seed, cls, options);
    if (kind) generator = 2;   /* the flat generator underneath (generate.c) */
    settings.generator = generator;
    settings.flat = generator == 2;
    memcpy(settings.spawn, tile_pos_min, sizeof(settings.spawn));
    if (kind == GEN_VOID) { settings.spawn[0] = 0; settings.spawn[1] = 65; settings.spawn[2] = 0; }   /* on its block */
    inst = game_new(INSTANCE_SIZE);
    memset(inst, 0, INSTANCE_SIZE);
    instance_ctor(inst, storage_source);
    android_string_cstr(&s_id, (char *)folder);
    android_string_cstr(&s_name, (char *)folder);
    instance_load(inst, &s_id, &s_name, &settings);
    generate_done();
    android_string_destroy(&s_id);
    android_string_destroy(&s_name);
    level = *(void **)((char *)inst + INSTANCE_LEVEL);
    if (!level) return -1;
    for (i = 1; i < n_worlds && extra[i].instance; i++) {}   /* an unloaded world's slot, or a new one */
    if (i == n_worlds) n_worlds++;
    extra[i].unloading = 0;
    snprintf(extra[i].folder, sizeof(extra[i].folder), "%s", folder);
    extra[i].instance = inst;
    worlds_attach(level, i);   /* entity ids of its own, the network listens to it */
    log_line("Loaded world %s", folder);
    return i;
}

/* the extra worlds' turn: what ServerInstance::tick does, minus the network (that is the main world's) */
static void tick_extra(void) {
    static void (*update_lights)(void *level);
    int i;
    if (!update_lights) *(void **)&update_lights = game_sym("_ZN5Level12updateLightsEv");
    for (i = 1; i < n_worlds; i++) {
        void *inst = extra[i].instance, *gm, *level;
        if (!inst) continue;
        gm = *(void **)((char *)inst + INSTANCE_GAMEMODE);
        level = *(void **)((char *)inst + INSTANCE_LEVEL);
        worlds_context(level);
        if (gm) ((void (*)(void *))(*(void ***)gm)[0x18 / 4])(gm);
        ((void (*)(void *))(*(void ***)level)[0x3c / 4])(level);   /* ServerLevel::tick */
        if (update_lights) update_lights(level);
        worlds_context(NULL);   /* sends what this world changed to its players */
    }
}

int world_start(const char *folder, const char *name, int seed, int creative, int port, int max_players) {
    char storage[1100];
    android_string_t s_storage, s_id, s_name, s_lan;
    void *source;
    level_settings_t settings;

    snprintf(storage, sizeof(storage), "%s/.engine", server_home());
    android_string_cstr(&s_storage, storage);
    source = game_new(STORAGE_SOURCE_SIZE);
    storage_source_ctor(source, &s_storage);
    storage_source = source;   /* .engine/games/com.mojang/minecraftWorlds -> worlds/ */
#ifdef _WIN32
    {   /* Windows: no folder link (wine and FAT/exFAT drives can't make one), so the game is
           pointed at worlds/ itself: its only field (after the vtable) is that folder's path */
        char worlds[1100];
        snprintf(worlds, sizeof(worlds), "%s/worlds", server_home());
        android_string_cstr((android_string_t *)((char *)source + 4), worlds);
    }
#endif
    android_string_destroy(&s_storage);

    memset(&settings, 0, sizeof(settings));
    settings.seed = seed;
    settings.game_type = creative ? 1 : 0;
    settings.generator = props.level_type;   /* new worlds only: 0 old, 1 infinite, 2 flat */
    memcpy(settings.spawn, tile_pos_min, sizeof(settings.spawn));

    instance = game_new(INSTANCE_SIZE);
    memset(instance, 0, INSTANCE_SIZE);
    instance_ctor(instance, source);
    android_string_cstr(&s_id, (char *)folder);
    android_string_cstr(&s_name, (char *)name);
    instance_load(instance, &s_id, &s_name, &settings);
    android_string_destroy(&s_id);
    android_string_destroy(&s_name);
    if (!world_level()) return 1;
    snprintf(extra[0].folder, sizeof(extra[0].folder), "%s", folder);
    extra[0].instance = instance;
    n_worlds = 1;
    android_string_cstr(&s_lan, (char *)name);
    instance_start(instance, &s_lan, port, max_players);
    android_string_destroy(&s_lan);
    return world_handler() ? 0 : 1;
}

void *world_level(void) { return instance ? *(void **)((char *)instance + INSTANCE_LEVEL) : NULL; }
void *world_handler(void) { return instance ? *(void **)((char *)instance + INSTANCE_HANDLER) : NULL; }
/* Server::unloadLevel: its players go to the main world's spawn first; once nobody is left in it, it is
   saved and the game's objects for it are deleted (as at shut-down). 0 = can't (the main world, or none) */
typedef struct { int world, sp[3]; } evict_t;
static void evict_cb(void *p, void *ctx) {
    evict_t *e = (evict_t *)ctx;
    if (player_world(p) == e->world) player_move_world(p, 0, e->sp[0] + 0.5f, (float)e->sp[1], e->sp[2] + 0.5f);
}
int world_unload(int i) {
    evict_t e;
    if (i <= 0 || i >= n_worlds || !extra[i].instance) return 0;
    e.world = i;
    world_spawn(e.sp);
    players_each(evict_cb, &e);
    extra[i].unloading = 1;
    return 1;
}
static void unload_tick(void) {
    int i;
    for (i = 1; i < n_worlds; i++) {
        void *level;
        if (!extra[i].instance || !extra[i].unloading) continue;
        level = world_level_at(i);
        if (level && players_in_level(level, NULL, NULL) > 0) {
            if (++extra[i].unloading > 200) world_unload(i);   /* someone came back in: out again */
            continue;
        }
        if (level) level_save_all(level);
        instance_dtor(extra[i].instance);
        extra[i].instance = NULL;
        extra[i].unloading = 0;
        generate_forget(level);
        log_line("Unloaded world %s", extra[i].folder);
        extra[i].folder[0] = '\0';
    }
}

void world_tick(void) { if (instance) { instance_tick(instance); worlds_events_done(); tick_extra(); world_edits_tick(); worlds_tick_end(); unload_tick(); } }
/* the game's full save: level + players + every changed chunk, then a flush (every world) */
void world_save(void) {
    int i;
    for (i = 0; i < n_worlds; i++) if (world_level_at(i)) level_save_all(world_level_at(i));
}

void world_close(void) {
    pthread_t dog;
    if (!instance) return;
    world_save();
    closing_world = 1;
    pthread_create(&dog, NULL, close_watchdog, NULL);
    {   /* extra worlds first: their players were sent home on the way out */
        int i;
        for (i = n_worlds - 1; i >= 1; i--) if (extra[i].instance) { instance_dtor(extra[i].instance); extra[i].instance = NULL; }
    }
    instance_dtor(instance);   /* stops the workers, closes the world database */
    instance = NULL;
    n_worlds = 0;
    closing_world = 0;
}

int world_creative(void) {
    void *level = world_level();
    return level ? level_data_type(level_get_data(level)) == 1 : 0;
}
void world_set_creative(int creative) {
    void *level = world_level();
    if (level) level_data_set_type(level_get_data(level), creative ? 1 : 0);
}
int world_time(void) { return world_level() ? level_get_time(world_level()) : 0; }
void world_set_time(int t) { if (world_level()) level_set_time(world_level(), t); }

/* change the name players see in their world list, while running */
void world_set_name(const char *name) {
    void *h = instance ? *(void **)((char *)instance + INSTANCE_HANDLER) : NULL;
    if (!h) return;
    android_string_t s;
    android_string_cstr(&s, (char *)name);
    handler_allow_incoming(h, &s);
    android_string_destroy(&s);
}

/* ---- entities ----
   Level+0x14 is the unordered_map<EntityUniqueID, Entity*> of every entity.
   libstdc++ layout: buckets, bucket count, first node, element count; a node
   is {next, id (8 bytes), Entity*, cached hash}. */
#define LEVEL_ENTITY_MAP   0x14
#define VT_ENTITY_TYPE_ID  77     /* Entity::getEntityTypeId() */

int entities_each(void (*fn)(void *e, int type, void *ctx), void *ctx) {
    char *level = world_level();
    void **node;
    int n = 0;
    if (!level) return 0;
    for (node = *(void ***)(level + LEVEL_ENTITY_MAP + 8); node; node = (void **)node[0]) {
        void *e = node[3];
        int type;
        if (!e) continue;
        type = ((int (*)(void *))(*(void ***)e)[VT_ENTITY_TYPE_ID])(e);
        if (fn) fn(e, type, ctx);
        n++;
    }
    return n;
}

int entities_counted(void) {
    char *level = world_level();
    return level ? *(int *)(level + LEVEL_ENTITY_MAP + 12) : 0;
}

/* ---- players ---- */
const char *player_name(void *p) {
    const char *s = p ? *(const char **)((char *)p + PLAYER_NAME) : NULL;
    return s ? s : "?";
}

/* everyone online, in every world */
int players_each(void (*fn)(void *p, void *ctx), void *ctx) {
    int i, n = 0;
    for (i = 0; i < (n_worlds ? n_worlds : 1); i++) n += players_in_level(i ? world_level_at(i) : world_level(), fn, ctx);
    return n;
}
/* the players of one level */
int players_in_level(void *level, void (*fn)(void *p, void *ctx), void *ctx) {
    void **node;
    int n = 0;
    if (!level) return 0;
    for (node = *(void ***)((char *)level + LEVEL_PLAYERS_LIST); node; node = (void **)node[0]) {
        if (!node[1]) continue;
        n++;
        if (fn) fn(node[1], ctx);
    }
    return n;
}
int players_online(void) { return players_each(NULL, NULL); }

typedef struct { void *want; int found; } in_world_t;
static void in_world_cb(void *p, void *ctx) { if (p == ((in_world_t *)ctx)->want) ((in_world_t *)ctx)->found = 1; }
int player_in_world(void *p) {
    in_world_t c = {p, 0};
    players_each(in_world_cb, &c);
    return c.found;
}

typedef struct { const char *name; void *found; int matches; } find_t;
static void find_cb(void *p, void *ctx) {
    find_t *f = (find_t *)ctx;
    const char *n = player_name(p);
    if (!strcasecmp(n, f->name)) { f->found = p; f->matches = 1000; return; }
    if (f->matches < 1000 && !strncasecmp(n, f->name, strlen(f->name))) { f->found = p; f->matches++; }
}
void *player_find(const char *name) {
    find_t f = {name, NULL, 0};
    if (!name || !*name) return NULL;
    players_each(find_cb, &f);
    return (f.matches == 1 || f.matches >= 1000) ? f.found : NULL;
}

void *player_from_guid(void *guid) { return world_handler() ? get_player_by_guid(world_handler(), guid) : NULL; }
void *player_guid(void *p) { return (char *)p + PLAYER_GUID; }

void player_send_inventory(void *p) { if (p) send_inventory(p); }

/* the player's entity id (as other players' games know them) */
unsigned long long player_entity_id(void *p) { return p ? *(unsigned long long *)((char *)p + ENTITY_UNIQUE_ID) : 0; }

#define MOB_HEALTH 0x168
int player_health(void *p) { return *(int *)((char *)p + MOB_HEALTH); }

void player_facing(void *p, float *yaw, float *pitch) {
    memcpy(yaw, (char *)p + ENTITY_YAW, 4);
    memcpy(pitch, (char *)p + ENTITY_PITCH, 4);
}

void entity_feet(void *e, float out[3]) { player_feet(e, out); }
void player_feet(void *p, float out[3]) {
    float *pos = (float *)((char *)p + ENTITY_POS);
    out[0] = pos[0];
    out[1] = pos[1] - *(float *)((char *)p + ENTITY_HEIGHT);
    out[2] = pos[2];
}

int player_teleport(void *p, float x, float y, float z) {
    unsigned char pk[0x40];
    void *sender = instance ? *(void **)((char *)instance + INSTANCE_SENDER) : NULL;
    float eye = y + *(float *)((char *)p + ENTITY_HEIGHT);
    if (!sender) return 0;
    move_guard_teleported(p, x, y, z);            /* not a cheat: the server moved them */
    entity_set_pos(p, x, eye, z);                 /* the server's copy */
    *(float *)((char *)p + ENTITY_FALL_DISTANCE) = 0.0f;   /* a fall before the teleport doesn't hurt after it (as PocketMine) */
    memset(pk, 0, sizeof(pk));
    packet_ctor(pk);                              /* MovePlayerPacket, mode 1 = teleport */
    *(void ***)pk = move_packet_vt + 2;
    memcpy(pk + 0x10, (char *)p + ENTITY_UNIQUE_ID, 8);
    memcpy(pk + 0x18, &x, 4);
    memcpy(pk + 0x1c, &eye, 4);
    memcpy(pk + 0x20, &z, 4);
    memcpy(pk + 0x24, (char *)p + ENTITY_PITCH, 4);
    memcpy(pk + 0x28, (char *)p + ENTITY_YAW, 4);
    memcpy(pk + 0x2c, (char *)p + ENTITY_YAW, 4);
    pk[0x30] = 1;
    /* PacketSender::send(const RakNetGUID&, const Packet&) */
    ((void (*)(void *, void *, void *))(*(void ***)sender)[3])(sender, player_guid(p), pk);
    /* the client's teleport (mode 1) resets where they look up or down: mode 2 (rotation) sets it again */
    pk[0x30] = 2;
    ((void (*)(void *, void *, void *))(*(void ***)sender)[3])(sender, player_guid(p), pk);
    return 1;
}

/* fire: Entity +0xe0 counts down in ticks (Entity::setOnFire(seconds) keeps the longer of old and new) */
#define ENTITY_FIRE_TICKS 0xe0
int  entity_fire_ticks(void *e) { return e ? *(int *)((char *)e + ENTITY_FIRE_TICKS) : 0; }
void entity_set_fire_ticks(void *e, int ticks) { if (e) *(int *)((char *)e + ENTITY_FIRE_TICKS) = ticks < 0 ? 0 : ticks; }

void player_set_look(void *p, float yaw, float pitch) {
    *(float *)((char *)p + ENTITY_YAW) = yaw;
    *(float *)((char *)p + ENTITY_PITCH) = pitch;
}

int player_teleport_look(void *p, float x, float y, float z, float yaw, float pitch) {
    *(float *)((char *)p + ENTITY_YAW) = yaw;
    *(float *)((char *)p + ENTITY_PITCH) = pitch;
    return player_teleport(p, x, y, z);
}

/* A message already in the game's wire format (first byte = message id),
   e.g. built by a PocketMine plugin. Sent through a stand-in packet whose
   write() copies the bytes; slots as in every Packet: 2 destructors, getId,
   write, read, handle. */
typedef struct {
    void **vt;
    int priority, reliability;      /* as Packet::Packet() sets them */
    unsigned char flag, pad[3];
    const unsigned char *data;
    int len;
} raw_packet_t;

static void raw_dtor(void *self) { (void)self; }
static int raw_id(raw_packet_t *self) { return (self->data[0] - 0x81) & 0xff; }
static void raw_write(raw_packet_t *self, void *bitstream) {
    static void (*bs_write)(void *bs, const void *data, unsigned int len);
    if (!bs_write) bs_write = (void (*)(void *, const void *, unsigned int))game_sym("_ZN6RakNet9BitStream5WriteEPKcj");
    if (bs_write) bs_write(bitstream, self->data, (unsigned int)self->len);
}
static void raw_read(void *self, void *bitstream) { (void)self; (void)bitstream; }
static void raw_handle(void *self, void *guid, void *callback) { (void)self; (void)guid; (void)callback; }
static void *raw_vt[6] = {(void *)raw_dtor, (void *)raw_dtor, (void *)raw_id, (void *)raw_write, (void *)raw_read, (void *)raw_handle};

int player_send_raw(void *p, const unsigned char *data, int len) {
    void *sender = instance ? *(void **)((char *)instance + INSTANCE_SENDER) : NULL;
    raw_packet_t pk;
    if (!sender || !p || len < 1) return 0;
    /* 0.11.1 game messages, plus 0x1b: the "strange packet" PocketMine's
       FastTransfer used, which makes the game reconnect to another server */
    if ((data[0] < 0x82 || data[0] > 0xb1) && data[0] != 0x1b) return 0;
    memset(&pk, 0, sizeof(pk));
    pk.vt = raw_vt;
    pk.priority = 2;
    pk.reliability = 3;
    pk.data = data;
    pk.len = len;
    ((void (*)(void *, void *, void *))(*(void ***)sender)[3])(sender, player_guid(p), &pk);
    return 1;
}

/* a packet the game made (any Packet subclass) to one player */
int player_send_packet(void *p, void *pk) {
    void *sender = instance ? *(void **)((char *)instance + INSTANCE_SENDER) : NULL;
    if (!sender || !p || !pk) return 0;
    ((void (*)(void *, void *, void *))(*(void ***)sender)[3])(sender, player_guid(p), pk);
    return 1;
}

/* Show `target` to `viewer` again (after a plugin hid them): the game's own AddPlayerPacket, built from the player
   (name, skin, place, held item, entity data), sent to the viewer only. */
int player_show_to(void *viewer, void *target) {
    static void (*ctor)(void *pk, void *player);
    unsigned char *pk;
    if (!ctor) *(void **)&ctor = game_sym("_ZN15AddPlayerPacketC2ERK6Player");
    if (!ctor) *(void **)&ctor = game_sym("_ZN15AddPlayerPacketC1ERK6Player");
    if (!ctor || !viewer || !target || viewer == target) return 0;
    pk = calloc(1, 0x2000);   /* the packet is about 0xca0 bytes */
    if (!pk) return 0;
    ctor(pk, target);
    player_send_packet(viewer, pk);
    ((void (*)(void *))(*(void ***)pk)[0])(pk);   /* its destructor (frees its strings) */
    free(pk);
    return 1;
}

/* the player's skin: pixel bytes (64x32 or 64x64 RGBA); slim arms in *slim */
const unsigned char *player_skin(void *p, int *len, int *slim) {
    static void *(*get_skin)(void *);
    static const unsigned char *(*get_data)(void *);
    static int (*get_len)(void *), (*is_slim)(void *);
    void *skin;
    if (!get_skin) {
        get_skin = (void *(*)(void *))game_sym("_ZNK6Player7getSkinEv");
        get_data = (const unsigned char *(*)(void *))game_sym("_ZNK8SkinInfo7getDataEv");
        get_len = (int (*)(void *))game_sym("_ZNK8SkinInfo13getDataLengthEv");
        is_slim = (int (*)(void *))game_sym("_ZN8SkinInfo6isSlimEv");
    }
    *len = 0; *slim = 0;
    if (!p || !get_skin || !get_data || !get_len || !is_slim || !(skin = get_skin(p))) return NULL;
    *len = get_len(skin);
    *slim = is_slim(skin) & 1;
    return get_data(skin);
}

/* Player::setSkin: the server's copy changes (the game's SkinInfoData::updateSkin), then everyone else in that
   world forgets the player and gets them again (RemovePlayer + the game's AddPlayer, which carries the skin) */
typedef struct { void *target; int world; } reskin_t;
static void reskin_cb(void *q, void *ctx) {
    reskin_t *r = (reskin_t *)ctx;
    unsigned char b[17];
    unsigned long long id = player_entity_id(r->target);
    int i;
    if (q == r->target || player_world(q) != r->world) return;
    b[0] = 0x89;   /* RemovePlayerPacket: entity id, client id */
    for (i = 0; i < 8; i++) b[1 + i] = b[9 + i] = (unsigned char)(id >> (56 - 8 * i));
    player_send_raw(q, b, 17);
    player_show_to(q, r->target);
}
int player_set_skin(void *p, int slim, const unsigned char *data, int len) {
    static void *(*get_skin)(void *);
    static void (*update)(void *skin, int slim, android_string_t *data);
    android_string_t s;
    reskin_t r;
    void *skin;
    if (!get_skin) {
        get_skin = (void *(*)(void *))game_sym("_ZNK6Player7getSkinEv");
        *(void **)&update = game_sym("_ZN8SkinInfo10updateSkinEbRKSs");   /* SkinInfo holds the SkinInfoData */
    }
    if (!p || !data || (len != 8192 && len != 16384) || !get_skin || !update || !(skin = get_skin(p))) return 0;
    android_string_cstrl(&s, (char *)data, (size_t)len);   /* binary: its own length */
    update(skin, slim, &s);
    android_string_destroy(&s);
    r.target = p;
    r.world = player_world(p);
    players_each(reskin_cb, &r);
    return 1;
}

void player_message(void *p, const char *text) {
    android_string_t s;
    android_string_cstr(&s, (char *)text);
    display_message(p, &s);
    android_string_destroy(&s);
}

void connection_kick(void *guid, const char *reason) {
    android_string_t s;
    if (!world_handler() || !guid) return;
    android_string_cstr(&s, (char *)reason);
    disconnect(world_handler(), guid, &s);
    android_string_destroy(&s);
}

void player_kick(void *p, const char *reason) { connection_kick(player_guid(p), reason); }

/* RakNetGUID is {uint64 id; uint16 index} (12 bytes here) and goes by value;
   the SystemAddress comes back through a hidden pointer. Its start is a
   sockaddr_in: family (2 = IPv4), port, then the 4 address bytes. */
typedef struct { uint32_t w[3]; } raknet_guid_t;
typedef struct { unsigned char b[32]; } system_address_t;

int connection_ip(void *guid, char *out, size_t size) {
    static system_address_t (GAME_ABI *from_guid)(void *peer, raknet_guid_t g);
    void *raknet, *peer;
    system_address_t a;
    raknet_guid_t g;
    out[0] = '\0';
    if (!from_guid) from_guid = (void *)
        game_sym("_ZNK6RakNet7RakPeer24GetSystemAddressFromGuidENS_10RakNetGUIDE");
    if (!instance || !guid || !from_guid) return 0;
    raknet = *(void **)((char *)instance + INSTANCE_RAKNET);
    peer = raknet ? *(void **)((char *)raknet + 4) : NULL;
    if (!peer) return 0;
    memcpy(&g, guid, sizeof(g));
    a = from_guid(peer, g);
    if (a.b[0] != 2 || a.b[1] != 0) return 0;          /* not IPv4 */
    snprintf(out, size, "%u.%u.%u.%u", a.b[4], a.b[5], a.b[6], a.b[7]);
    return 1;
}

int player_ip(void *p, char *out, size_t size) { return connection_ip(player_guid(p), out, size); }

void broadcast(const char *text) {
    android_string_t src, msg;
    if (!world_handler()) return;
    android_string_cstr(&src, "Server");
    android_string_cstr(&msg, (char *)text);
    display_game_message(world_handler(), &src, &msg);
    android_string_destroy(&src);
    android_string_destroy(&msg);
}

/* player chat as "<name> message", the name chosen by the server */
void broadcast_chat(const char *name, const char *text) {
    android_string_t src, msg;
    if (!world_handler()) return;
    android_string_cstr(&src, (char *)name);
    android_string_cstr(&msg, (char *)text);
    display_game_message(world_handler(), &src, &msg);
    android_string_destroy(&src);
    android_string_destroy(&msg);
}

/* the text as it is, to everyone (no "<Server>" in front) */
static void raw_cb(void *p, void *ctx) { player_message(p, (const char *)ctx); }
void broadcast_raw(const char *text) { players_each(raw_cb, (void *)text); }

/* ---- items ---- */

/* Java-style names whose 0.11 name differs, plus a few handy ones */
static const struct { const char *name; int id; int aux; } aliases[] = {
    {"grass_block", 2, 0}, {"cobblestone", 4, 0}, {"oak_planks", 5, 0}, {"planks", 5, 0},
    {"spruce_planks", 5, 1}, {"birch_planks", 5, 2}, {"jungle_planks", 5, 3},
    {"acacia_planks", 5, 4}, {"dark_oak_planks", 5, 5}, {"oak_log", 17, 0}, {"log", 17, 0},
    {"spruce_log", 17, 1}, {"birch_log", 17, 2}, {"jungle_log", 17, 3}, {"oak_leaves", 18, 0},
    {"glass", 20, 0}, {"lapis_block", 22, 0}, {"sandstone", 24, 0}, {"bed", 355, 0},
    {"wool", 35, 0}, {"white_wool", 35, 0}, {"tnt", 46, 0}, {"bookshelf", 47, 0},
    {"mossy_cobblestone", 48, 0}, {"obsidian", 49, 0}, {"torch", 50, 0},
    {"oak_stairs", 53, 0}, {"chest", 54, 0}, {"diamond_ore", 56, 0}, {"diamond_block", 57, 0},
    {"crafting_table", 58, 0}, {"workbench", 58, 0}, {"furnace", 61, 0}, {"ladder", 65, 0},
    {"rail", 66, 0}, {"stone_stairs", 67, 0}, {"cobblestone_stairs", 67, 0},
    {"iron_door", 330, 0}, {"oak_door", 324, 0}, {"door", 324, 0}, {"ice", 79, 0},
    {"snow_block", 80, 0}, {"cactus", 81, 0}, {"clay", 82, 0}, {"pumpkin", 86, 0},
    {"netherrack", 87, 0}, {"glowstone", 89, 0}, {"jack_o_lantern", 91, 0}, {"cake", 354, 0},
    {"stone_bricks", 98, 0}, {"melon_block", 103, 0}, {"glass_pane", 102, 0},
    {"nether_bricks", 112, 0}, {"end_stone", 121, 0}, {"emerald_block", 133, 0},
    {"quartz_block", 155, 0}, {"hay_block", 170, 0}, {"carpet", 171, 0},
    {"iron_block", 42, 0}, {"gold_block", 41, 0}, {"coal_block", 173, 0},
    {"iron_shovel", 256, 0}, {"iron_pickaxe", 257, 0}, {"iron_axe", 258, 0},
    {"flint_and_steel", 259, 0}, {"apple", 260, 0}, {"bow", 261, 0}, {"arrow", 262, 0},
    {"coal", 263, 0}, {"charcoal", 263, 1}, {"diamond", 264, 0}, {"iron_ingot", 265, 0},
    {"gold_ingot", 266, 0}, {"iron_sword", 267, 0}, {"wooden_sword", 268, 0},
    {"wooden_shovel", 269, 0}, {"wooden_pickaxe", 270, 0}, {"wooden_axe", 271, 0},
    {"stone_sword", 272, 0}, {"stone_shovel", 273, 0}, {"stone_pickaxe", 274, 0},
    {"stone_axe", 275, 0}, {"diamond_sword", 276, 0}, {"diamond_shovel", 277, 0},
    {"diamond_pickaxe", 278, 0}, {"diamond_axe", 279, 0}, {"stick", 280, 0}, {"bowl", 281, 0},
    {"mushroom_stew", 282, 0}, {"golden_sword", 283, 0}, {"golden_shovel", 284, 0},
    {"golden_pickaxe", 285, 0}, {"golden_axe", 286, 0}, {"string", 287, 0},
    {"feather", 288, 0}, {"gunpowder", 289, 0}, {"wooden_hoe", 290, 0}, {"stone_hoe", 291, 0},
    {"iron_hoe", 292, 0}, {"diamond_hoe", 293, 0}, {"golden_hoe", 294, 0},
    {"wheat_seeds", 295, 0}, {"seeds", 295, 0}, {"wheat", 296, 0}, {"bread", 297, 0},
    {"leather_helmet", 298, 0}, {"leather_chestplate", 299, 0}, {"leather_leggings", 300, 0},
    {"leather_boots", 301, 0}, {"chainmail_helmet", 302, 0}, {"chainmail_chestplate", 303, 0},
    {"chainmail_leggings", 304, 0}, {"chainmail_boots", 305, 0}, {"iron_helmet", 306, 0},
    {"iron_chestplate", 307, 0}, {"iron_leggings", 308, 0}, {"iron_boots", 309, 0},
    {"diamond_helmet", 310, 0}, {"diamond_chestplate", 311, 0}, {"diamond_leggings", 312, 0},
    {"diamond_boots", 313, 0}, {"golden_helmet", 314, 0}, {"golden_chestplate", 315, 0},
    {"golden_leggings", 316, 0}, {"golden_boots", 317, 0}, {"flint", 318, 0},
    {"porkchop", 319, 0}, {"cooked_porkchop", 320, 0}, {"painting", 321, 0},
    {"golden_apple", 322, 0}, {"sign", 323, 0}, {"bucket", 325, 0}, {"water_bucket", 325, 8},
    {"lava_bucket", 325, 10}, {"milk_bucket", 325, 1}, {"minecart", 328, 0}, {"saddle", 329, 0},
    {"redstone", 331, 0}, {"snowball", 332, 0}, {"boat", 333, 0}, {"leather", 334, 0},
    {"brick", 336, 0}, {"clay_ball", 337, 0}, {"sugar_cane", 338, 0}, {"paper", 339, 0},
    {"book", 340, 0}, {"slime_ball", 341, 0}, {"egg", 344, 0}, {"compass", 345, 0},
    {"fishing_rod", 346, 0}, {"clock", 347, 0}, {"glowstone_dust", 348, 0}, {"fish", 349, 0},
    {"cooked_fish", 350, 0}, {"bone_meal", 351, 15}, {"dye", 351, 0}, {"bone", 352, 0},
    {"sugar", 353, 0}, {"shears", 359, 0}, {"melon", 360, 0}, {"pumpkin_seeds", 361, 0},
    {"melon_seeds", 362, 0}, {"beef", 363, 0}, {"steak", 364, 0}, {"cooked_beef", 364, 0},
    {"chicken", 365, 0}, {"cooked_chicken", 366, 0}, {"rotten_flesh", 367, 0},
    {"spawn_egg", 383, 0}, {"emerald", 388, 0}, {"carrot", 391, 0}, {"potato", 392, 0},
    {"baked_potato", 393, 0}, {"pumpkin_pie", 400, 0}, {"nether_brick", 405, 0},
    {"quartz", 406, 0}, {"camera", 456, 0}, {"beetroot", 457, 0}, {"beetroot_seeds", 458, 0},
    {"beetroot_soup", 459, 0}
};

static void normalize(const char *in, char *out, size_t size) {
    size_t n = 0;
    for (; *in && n < size - 1; in++) {
        if (*in == '_' || *in == ' ' || *in == '-') continue;
        out[n++] = (char)tolower((unsigned char)*in);
    }
    out[n] = '\0';
}

static int name_matches(void *desc, const char *wanted) {
    char norm[96];
    char *s = android_string_to_str((android_string_t *)desc), *dot;
    if (!s || !*s) return 0;
    dot = strchr(s, '.');
    normalize(dot ? dot + 1 : s, norm, sizeof(norm));
    return !strcmp(norm, wanted);
}

int item_lookup(const char *arg, int *id, int *aux) {
    char lowered[96], norm[96];
    const char *colon;
    size_t i;
    int n;
    if (isdigit((unsigned char)arg[0])) {            /* 264 or 35:14 */
        char *end;
        *id = (int)strtol(arg, &end, 10);
        *aux = 0;
        if (*end == ':') *aux = (int)strtol(end + 1, &end, 10);
        return *end == '\0';
    }
    colon = strchr(arg, ':');
    n = colon ? (int)(colon - arg) : (int)strlen(arg);
    if (n >= (int)sizeof(lowered)) return 0;
    for (i = 0; i < (size_t)n; i++) lowered[i] = (char)tolower((unsigned char)arg[i]);
    lowered[n] = '\0';
    if (!strncmp(lowered, "minecraft:", 10)) memmove(lowered, lowered + 10, strlen(lowered + 10) + 1);
    *aux = colon ? atoi(colon + 1) : 0;
    for (i = 0; i < sizeof(aliases) / sizeof(aliases[0]); i++) {
        if (!strcmp(lowered, aliases[i].name)) {
            *id = aliases[i].id;
            if (!colon) *aux = aliases[i].aux;
            return 1;
        }
    }
    normalize(lowered, norm, sizeof(norm));          /* the game's own names */
    for (i = 1; i < 256; i++)
        if (tiles[i] && name_matches((char *)tiles[i] + TILE_NAME, norm)) { *id = (int)i; return 1; }
    for (i = 256; i < 512; i++)
        if (items[i] && name_matches((char *)items[i] + ITEM_NAME, norm)) { *id = (int)i; return 1; }
    return 0;
}

int item_exists(int id, int aux) {
    unsigned char stack[64];
    if (id < 1 || id >= 512) return 0;
    if (id < 256 && !tiles[id]) return 0;
    memset(stack, 0, sizeof(stack));
    item_instance_ctor(stack, id, 1, aux);
    return stack[ITEMINSTANCE_VALID] != 0;
}

/* the game's name for an item ("diamond", "stone": its description id without "item." / "tile.")
   and how many fit in one stack; 0 if there's no such item */
int item_describe(int id, int aux, char *name, size_t size, int *max_stack) {
    static int (*max_of)(const void *ii);
    unsigned char stack[64];
    void *desc = NULL;
    char *s, *dot;
    name[0] = '\0';
    *max_stack = 0;
    if (!item_exists(id, aux)) return 0;
    if (id < 256 && tiles[id]) desc = (char *)tiles[id] + TILE_NAME;
    else if (id >= 256 && id < 512 && items[id]) desc = (char *)items[id] + ITEM_NAME;
    else if (id < 256 && items[id]) desc = (char *)items[id] + ITEM_NAME;
    s = desc ? android_string_to_str((android_string_t *)desc) : NULL;
    if (s) {
        dot = strchr(s, '.');
        snprintf(name, size, "%s", dot ? dot + 1 : s);
    }
    if (!max_of) *(void **)&max_of = game_sym("_ZNK12ItemInstance15getMaxStackSizeEv");
    memset(stack, 0, sizeof(stack));
    item_instance_ctor(stack, id, 1, aux);
    *max_stack = max_of ? max_of(stack) : 64;
    return 1;
}

/* items go into the inventory; what doesn't fit drops at their feet
   (on a server they're picked up straight away) */
int player_give(void *p, int id, int count, int aux) {
    void *inv = *(void **)((char *)p + PLAYER_INVENTORY);
    int done = 0;
    if (!item_exists(id, aux)) return 0;
    if (count > 64 * 36) count = 64 * 36;
    while (done < count) {
        unsigned char stack[64];
        int n = count - done > 64 ? 64 : count - done;
        memset(stack, 0, sizeof(stack));
        item_instance_ctor(stack, id, n, aux);
        if (inv) inventory_add(inv, stack);
        if (stack[0] > 0) spawn_at(p, stack, 0.0f);   /* count is the first byte */
        done += n;
    }
    send_inventory(p);
    return done;
}

/* ---- for PocketMine's built-in commands: seed, spawn points, kill, effects, day cycle ---- */
typedef struct { int x, y, z; } tile_pos_t;

int world_seed(void) {
    static int (*get_seed)(void *level);
    if (!get_seed) get_seed = (int (*)(void *))game_sym("_ZN5Level7getSeedEv");
    return get_seed && world_level() ? get_seed(world_level()) : 0;
}

/* the spawn of any loaded world (0 = the main one) */
int world_set_spawn_of(int world, int x, int y, int z) {
    static void (*set_spawn)(void *level, const tile_pos_t *pos);
    tile_pos_t t = {x, y, z};
    void *level = world_level_at(world);
    if (!set_spawn) set_spawn = (void (*)(void *, const tile_pos_t *))game_sym("_ZN5Level15setDefaultSpawnERK7TilePos");
    if (!set_spawn || !level) return 0;
    set_spawn(level, &t);
    return 1;
}

int world_set_spawn(int x, int y, int z) {
    static void (*set_spawn)(void *level, const tile_pos_t *pos);
    tile_pos_t t = {x, y, z};
    if (!set_spawn) set_spawn = (void (*)(void *, const tile_pos_t *))game_sym("_ZN5Level15setDefaultSpawnERK7TilePos");
    if (!set_spawn || !world_level()) return 0;
    set_spawn(world_level(), &t);
    return 1;
}

int player_set_spawn(void *p, int x, int y, int z) {
    static void (*set_respawn)(void *player, const tile_pos_t *pos);
    tile_pos_t t = {x, y, z};
    if (!set_respawn) set_respawn = (void (*)(void *, const tile_pos_t *))game_sym("_ZN6Player18setRespawnPositionERK7TilePos");
    if (!set_respawn || !p) return 0;
    set_respawn(p, &t);
    return 1;
}

/* the day cycle of any world (index from world_find): Level::setDayCycleActive, kept in level.dat */
int world_day_cycle_of(int w, int on) {
    static void (*set_cycle)(void *level, int on);
    void *level = world_level_at(w);
    if (!set_cycle) set_cycle = (void (*)(void *, int))game_sym("_ZN5Level17setDayCycleActiveEb");
    if (!set_cycle || !level) return 0;
    set_cycle(level, on ? 1 : 0);
    return 1;
}

/* 1 = its time is stopped (LevelData's stop time is set: -1 when it runs) */
#define LEVEL_STOP_TIME 0xb24
int world_time_stopped(int w) {
    void *level = world_level_at(w);
    return level && *(int *)((char *)level + LEVEL_STOP_TIME) >= 0;
}

/* the time players see: the stop time while it is stopped (the game's own counter keeps going underneath) */
int world_shown_time(int w) {
    void *level = world_level_at(w);
    if (level && *(int *)((char *)level + LEVEL_STOP_TIME) >= 0) return *(int *)((char *)level + LEVEL_STOP_TIME);
    return world_time_of(w);
}

int world_day_cycle(int on) {
    static void (*set_cycle)(void *level, int on);
    if (!set_cycle) set_cycle = (void (*)(void *, int))game_sym("_ZN5Level17setDayCycleActiveEb");
    if (!set_cycle || !world_level()) return 0;
    set_cycle(world_level(), on ? 1 : 0);
    return 1;
}

/* Player::die with a plain damage source {vtable, cause}; health goes to 0 first */
int player_kill(void *p) {
    static void (*die)(void *player, void *source);
    static void **vt;
    struct { void **vt; int cause; int pad[6]; } source;
    if (!die) {
        die = (void (*)(void *, void *))game_sym("_ZN6Player3dieER18EntityDamageSource");
        vt = (void **)game_sym("_ZTV18EntityDamageSource");
    }
    if (!die || !vt || !p) return 0;
    memset(&source, 0, sizeof(source));
    source.vt = vt + 2;
    *(int *)((char *)p + MOB_HEALTH) = 0;
    die(p, &source);
    return 1;
}

/* set health: up through the game's own Mob::heal (capped at the most it can have), down by writing it
   (0 or less = dies, like a kill); the game tells the player's client on its next tick */
int player_set_health(void *p, int h) {
    static void (*heal)(void *mob, int amount);
    if (!heal) heal = (void (*)(void *, int))game_sym("_ZN3Mob4healEi");
    if (!p) return 0;
    int cur = player_health(p);
    if (h <= 0) return player_kill(p);
    if (h > cur) { if (heal) heal(p, h - cur); }
    else if (h < cur) *(int *)((char *)p + MOB_HEALTH) = h;
    return 1;
}

/* effects by name (Java/PocketMine names) -> the game's MobEffect objects */
static const struct { const char *name; const char *sym; } effect_syms[] = {
    {"speed", "_ZN9MobEffect13movementSpeedE"}, {"slowness", "_ZN9MobEffect16movementSlowdownE"},
    {"haste", "_ZN9MobEffect8digSpeedE"}, {"mining_fatigue", "_ZN9MobEffect11digSlowdownE"},
    {"strength", "_ZN9MobEffect11damageBoostE"}, {"instant_health", "_ZN9MobEffect4healE"},
    {"instant_damage", "_ZN9MobEffect4harmE"}, {"jump", "_ZN9MobEffect4jumpE"},
    {"nausea", "_ZN9MobEffect9confusionE"}, {"regeneration", "_ZN9MobEffect12regenerationE"},
    {"resistance", "_ZN9MobEffect16damageResistanceE"}, {"fire_resistance", "_ZN9MobEffect14fireResistanceE"},
    {"water_breathing", "_ZN9MobEffect14waterBreathingE"}, {"invisibility", "_ZN9MobEffect12invisibilityE"},
    {"blindness", "_ZN9MobEffect9blindnessE"}, {"night_vision", "_ZN9MobEffect11nightVisionE"},
    {"hunger", "_ZN9MobEffect6hungerE"}, {"weakness", "_ZN9MobEffect8weaknessE"},
    {"poison", "_ZN9MobEffect6poisonE"}, {"wither", "_ZN9MobEffect6witherE"},
    {"health_boost", "_ZN9MobEffect11healthBoostE"}, {"absorption", "_ZN9MobEffect10absorptionE"},
    {"saturation", "_ZN9MobEffect10saturationE"},
};

static int effect_id_of(int i) {
    static int (*get_id)(void *effect);
    void **slot = (void **)game_sym(effect_syms[i].sym);
    if (!get_id) get_id = (int (*)(void *))game_sym("_ZNK9MobEffect5getIdEv");
    return slot && *slot && get_id ? get_id(*slot) : -1;
}

/* "speed", "jump_boost", "1" -> id; *name gets the effect's name; -1 if unknown */
int effect_lookup(const char *text, const char **name) {
    size_t i;
    char want[40];
    int num = -1;
    snprintf(want, sizeof(want), "%s", text);
    for (i = 0; want[i]; i++) want[i] = want[i] == ' ' || want[i] == '-' ? '_' : (char)tolower((unsigned char)want[i]);
    if (!strcmp(want, "jump_boost")) snprintf(want, sizeof(want), "jump");
    if (want[0] >= '0' && want[0] <= '9') num = atoi(want);
    for (i = 0; i < sizeof(effect_syms) / sizeof(effect_syms[0]); i++) {
        int id = effect_id_of((int)i);
        if (id < 0) continue;
        if ((num >= 0 && id == num) || (num < 0 && !strcmp(want, effect_syms[i].name))) {
            if (name) *name = effect_syms[i].name;
            return id;
        }
    }
    return -1;
}

int player_effect(void *p, int id, int ticks, int amplifier) {
    static void (*ctor)(void *inst, int id, int duration, int amplifier);
    static void (*add)(void *mob, const void *inst);
    union { char bytes[128]; long long align; } inst;
    if (!ctor) {
        ctor = (void (*)(void *, int, int, int))game_sym("_ZN17MobEffectInstanceC1Eiii");
        add = (void (*)(void *, const void *))game_sym("_ZN3Mob9addEffectERK17MobEffectInstance");
    }
    if (!ctor || !add || !p) return 0;
    memset(&inst, 0, sizeof(inst));
    ctor(&inst, id, ticks, amplifier);
    add(p, &inst);
    return 1;
}

int player_clear_effects(void *p) {
    static void (*clear)(void *mob);
    if (!clear) clear = (void (*)(void *))game_sym("_ZN3Mob16removeAllEffectsEv");
    if (!clear || !p) return 0;
    clear(p);
    return 1;
}

/* The name above an entity's head: entity data slot 2 (a text item). Changed in the game's own data and marked
   changed, so the game sends it to everyone who sees the entity, players who come later included.
   SynchedEntityData (entity +0x08): +0x0c lowest / +0x0d highest changed slot (0xff / 0 when nothing changed).
   DataItem: +0x04 type (4 = text), +0x06 changed flag, +0x08 the value. */
int entity_set_name_tag(void *e, const char *name) {
    static void *(*find)(void *data, unsigned char id);
    if (!find) find = (void *(*)(void *, unsigned char))game_sym("_ZNK17SynchedEntityData5_findEh");
    if (!find || !e) return 0;
    unsigned char *data = (unsigned char *)e + 0x08;
    unsigned char *item = find(data, 2);
    if (!item || item[4] != 4) return 0;
    android_string_t *v = (android_string_t *)(item + 8);
    android_string_destroy(v);
    android_string_cstr(v, (char *)name);
    item[6] = 1;
    if (data[0x0c] == 0xff || data[0x0c] > 2) data[0x0c] = 2;
    if (data[0x0d] < 2) data[0x0d] = 2;
    return 1;
}

/* A byte of the entity's synched data (0 = flags, 3 = show name tag...), as Mob::setInvisible changes one: the
   game sends what changed to the players who see it. -1 if there's no such byte. */
static unsigned char *data_byte(void *e, int id) {
    static void *(*find)(void *data, unsigned char id);
    unsigned char *item;
    if (!find) find = (void *(*)(void *, unsigned char))game_sym("_ZNK17SynchedEntityData5_findEh");
    if (!find || !e || id < 0 || id > 31) return NULL;
    item = find((unsigned char *)e + 0x08, (unsigned char)id);
    return item && item[4] == 0 ? item : NULL;   /* type 0: byte, at +7 */
}
int entity_data_byte(void *e, int id) { unsigned char *item = data_byte(e, id); return item ? item[7] : -1; }
int entity_set_data_byte(void *e, int id, int value) {
    unsigned char *item = data_byte(e, id), *data = (unsigned char *)e + 0x08;
    if (!item) return 0;
    if (item[7] == (unsigned char)value) return 1;
    item[7] = (unsigned char)value;
    item[6] = 1;   /* changed: sent */
    if (data[0x0c] == 0xff || data[0x0c] > id) data[0x0c] = (unsigned char)id;
    if (data[0x0d] < id) data[0x0d] = (unsigned char)id;
    return 1;
}

/* Live game mode switch, like PocketMine 1.5 did for 0.11: a StartGamePacket
   sent to a player who is already in the world. The 0.11.1 client then only
   calls setIsCreativeMode(gametype == 1) and resets its inventory screen; it
   does not reload the world. Layout as _sendLevelData builds it:
   +0x08 3 (reliable ordered), +0x10 seed, +0x14 dimension, +0x18 generator,
   +0x1c spawn x y z, +0x28 game type, +0x2c unique id (8), +0x34 x y z. */
int player_send_game_type(void *p, int creative) {
    static void **vt;
    static void *(*default_spawn)(void *level);
    static void *(*level_data)(void *level);
    static int (*generator)(void *data);
    unsigned char pk[0x40];
    void *sender = instance ? *(void **)((char *)instance + INSTANCE_SENDER) : NULL;
    void *level = world_level();
    int *spawn, gen = 1, seed = world_seed(), dim;
    if (!vt) {
        vt = (void **)game_sym("_ZTV15StartGamePacket");
        default_spawn = (void *(*)(void *))game_sym("_ZNK5Level15getDefaultSpawnEv");
        level_data = (void *(*)(void *))game_sym("_ZN5Level12getLevelDataEv");
        generator = (int (*)(void *))game_sym("_ZNK9LevelData12getGeneratorEv");
    }
    if (!vt || !sender || !level || !p || !default_spawn) return 0;
    if (level_data && generator) gen = generator(level_data(level));
    spawn = (int *)default_spawn(level);
    dim = *(int *)((char *)level + 0xb50);
    memset(pk, 0, sizeof(pk));
    packet_ctor(pk);
    *(void ***)pk = vt + 2;
    *(int *)(pk + 0x08) = 3;
    memcpy(pk + 0x10, &seed, 4);
    memcpy(pk + 0x14, &dim, 4);
    memcpy(pk + 0x18, &gen, 4);
    memcpy(pk + 0x1c, spawn, 12);
    *(int *)(pk + 0x28) = creative ? 1 : 0;
    memcpy(pk + 0x2c, (char *)p + ENTITY_UNIQUE_ID, 8);
    memcpy(pk + 0x34, (char *)p + ENTITY_POS, 12);
    ((void (*)(void *, void *, void *))(*(void ***)sender)[3])(sender, player_guid(p), pk);
    return 1;
}

/* Put items that aren't on the hotbar onto its empty places (inventory slot
   order), the way picking items up does. Used after a live mode switch, when
   the client has thrown its hotbar away. */
void player_fill_hotbar(void *p) {
    static void *(*get_item)(void *, int);
    static int (*linked)(void *, int), (*nlinked)(void *), (*link)(void *, int, int), (*is_null)(void *);
    void *inv;
    int size, n, h, s, i, used;
    if (!get_item) {
        get_item = (void *(*)(void *, int))game_sym("_ZNK16FillingContainer7getItemEi");
        linked = (int (*)(void *, int))game_sym("_ZNK16FillingContainer13getLinkedSlotEi");
        nlinked = (int (*)(void *))game_sym("_ZNK16FillingContainer19getLinkedSlotsCountEv");
        link = (int (*)(void *, int, int))game_sym("_ZN16FillingContainer8linkSlotEii");
        is_null = (int (*)(void *))game_sym("_ZNK12ItemInstance6isNullEv");
    }
    if (!p || !get_item || !linked || !nlinked || !link || !is_null) return;
    inv = *(void **)((char *)p + PLAYER_INVENTORY);
    size = ((int (*)(void *))(*(void ***)inv)[6])(inv);
    n = nlinked(inv);
    s = n;
    for (h = 0; h < n; h++) {
        int cur = linked(inv, h);
        void *it = cur >= n && cur < size ? get_item(inv, cur) : NULL;
        if (it && !is_null(it)) continue;   /* this hotbar place already shows an item */
        for (; s < size; s++) {
            void *cand = get_item(inv, s);
            if (!cand || is_null(cand)) continue;
            for (used = 0, i = 0; i < n; i++) if (linked(inv, i) == s) used = 1;
            if (used) continue;
            link(inv, h, s++);
            break;
        }
    }
}
