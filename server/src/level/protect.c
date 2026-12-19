/* spawn-protection: a square of `spawn-protection` blocks around the world
   spawn where only ops (and players a plugin gave emberstone.spawnprotect.bypass)
   may break, place or use blocks (like
   Java's server: height doesn't matter, and it is off while there are no
   ops). The block packets are hooked in gamemode.c and ask here first. */
#include "server.h"

#define LEVEL_SPAWN 0xad8   /* Level+0xac4 LevelData, +0x14 spawn TilePos */
#define PLAYER_REGION 0x30  /* TileSource* the player is in */

typedef struct { unsigned char id, data; } full_tile_t;

int protect_denies(void *p, int x, int y, int z) {
    const int *spawn;
    int r = props.spawn_protection, dx, dz;
    (void)y;
    if (r <= 0 || !world_level() || !op_count() || has_permission(p, "emberstone.spawnprotect.bypass")) return 0;
    spawn = (const int *)((char *)world_level() + LEVEL_SPAWN);
    dx = x - spawn[0];
    dz = z - spawn[2];
    return dx >= -r && dx <= r && dz >= -r && dz <= r;
}

/* the client already changed the block on its screen: send the real one */
void protect_resend(void *p, int x, int y, int z) {
    static full_tile_t (GAME_ABI *get_tile)(void *region, const int *pos);
    static void (*tile_changed)(void *handler, void *region, const int *pos, full_tile_t *old_t, full_tile_t *new_t, int flags);
    void *region = *(void **)((char *)p + PLAYER_REGION);
    int pos[3] = {x, y, z};
    full_tile_t t;
    if (!get_tile) {
        get_tile = (void *)game_sym("_ZN10TileSource14getTileAndDataERK7TilePos");
        tile_changed = (void (*)(void *, void *, const int *, full_tile_t *, full_tile_t *, int))
            game_sym("_ZN20ServerNetworkHandler13onTileChangedEP10TileSourceRK7TilePos8FullTileS5_i");
    }
    if (!get_tile || !tile_changed || !region || !world_handler()) return;
    t = get_tile(region, pos);
    tile_changed(world_handler(), region, pos, &t, &t, 0xb);   /* 0xb: what the game uses for a break */
}

void protect_tell(void *p) {
    static void *last_p;
    static long last_ms;
    long now = mono_ms();
    if (p == last_p && now - last_ms < 3000) return;   /* not on every click */
    last_p = p;
    last_ms = now;
    player_message(p, "The area around spawn is protected. Only ops can build here.");
    log_line("%s tried to change blocks in the spawn protection area", player_name(p));
}

void protect_describe(void) {
    const int *spawn;
    if (!world_level()) return;
    spawn = (const int *)((char *)world_level() + LEVEL_SPAWN);
    if (props.spawn_protection <= 0) log_line("Spawn protection is off.");
    else log_line("Spawn protection: %d blocks around the world spawn (%d, %d)%s.", props.spawn_protection,
                  spawn[0], spawn[2], op_count() ? "" : ", but off until there is an op");
}

/* the block at x,y,z in the player's world: id, and data in *data */
int block_at(void *p, int x, int y, int z, int *data) {
    return region_block(p ? *(void **)((char *)p + PLAYER_REGION) : NULL, x, y, z, data);
}

int region_block(void *region, int x, int y, int z, int *data) {
    static full_tile_t (GAME_ABI *get_tile)(void *region, const int *pos);
    int pos[3] = {x, y, z};
    full_tile_t t;
    if (!get_tile) get_tile = (void *)game_sym("_ZN10TileSource14getTileAndDataERK7TilePos");
    if (data) *data = 0;
    if (!get_tile || !region) return 0;
    t = get_tile(region, pos);
    if (data) *data = t.data;
    return t.id;
}

/* light at a block: TileSource::getBrightness(layer, x, y, z), 0-15; sky = 1 for daylight, 0 for torches/lava */
int block_light_at(void *p, int x, int y, int z, int sky) {
    typedef struct { unsigned char v; } brightness_t;
    static brightness_t (GAME_ABI *get)(void *region, const void *layer, int x, int y, int z);
    static const void *layers[2];
    void *region = p ? *(void **)((char *)p + PLAYER_REGION) : plugin_region();
    if (!get) {
        get = (void *)game_sym("_ZN10TileSource13getBrightnessERK10LightLayeriii");
        layers[0] = game_sym("_ZN10LightLayer5BlockE");
        layers[1] = game_sym("_ZN10LightLayer3SkyE");
    }
    if (!get || !region || !layers[sky ? 1 : 0]) return 0;
    return get(region, layers[sky ? 1 : 0], x, y, z).v;
}

/* the world's time (any world) */
int world_time_of(int world) {
    void *level = world_level_at(world);
    static int (*get)(void *);
    if (!get) *(void **)&get = game_sym("_ZNK5Level7getTimeEv");
    return level && get ? get(level) : world_time();
}
void world_set_time_of(int world, int t) {
    void *level = world_level_at(world);
    static void (*set)(void *, long);
    if (!set) *(void **)&set = game_sym("_ZN5Level7setTimeEl");
    if (level && set && world) set(level, t); else world_set_time(t);
}

/* any world's spawn (index from world_find) */
int world_spawn_of(int world, int out[3]) {
    void *level = world_level_at(world);
    const int *spawn;
    if (!level) return world_spawn(out);
    spawn = (const int *)((char *)level + LEVEL_SPAWN);
    out[0] = spawn[0]; out[1] = spawn[1]; out[2] = spawn[2];
    if (out[1] < 1 || out[1] > 127) out[1] = 128;   /* not decided yet: from the top, as the game does */
    return 1;
}

int world_spawn(int out[3]) {
    const int *spawn;
    if (!world_level()) return 0;
    spawn = (const int *)((char *)world_level() + LEVEL_SPAWN);
    out[0] = spawn[0]; out[1] = spawn[1]; out[2] = spawn[2];
    return 1;
}
