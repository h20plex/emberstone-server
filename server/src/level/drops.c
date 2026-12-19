/* What a broken block drops: PocketMine's BlockBreakEvent getDrops / setDrops.

   Before a player's break, the game is asked what the block drops (its own
   Tile::spawnResources): the dropped items are caught as they enter the world
   (Level::addEntity) instead of being added. Plugins see that list, and that
   list is what drops (PocketMine drops what the event holds): while the block
   breaks, the game's own dropped items are refused the same way, and the
   list's items are dropped the game's way (Tile::popResource). Blocks whose
   drops depend on the tool keep the game's own unless a plugin changes them
   (drops_game_decides). */
#include "../server.h"

#define PLAYER_REGION_OFF 0x30
#define ITEM_ENTITY_ITEM  0x140    /* ItemEntity's ItemInstance (ItemEntity::ItemEntity copies it there) */
#define ITEM_ENTITY_TYPE  64
#define MAX_CAUGHT 16

typedef struct { void *p; } uptr_t;   /* std::unique_ptr<Entity>, passed by address */
static void (*orig_add)(void *level, uptr_t *e);
static void (*pop)(void *tile, void *region, int x, int y, int z, const void *item);
static int (*item_id)(const void *item), (*item_aux)(const void *item);
static void (*item_ctor)(void *item, int id, int count, int aux);
static int (*can_destroy)(void *player, void *tile);
static int pending;   /* a break whose drops are ours: refusing starts at canDestroy */
static void **tiles;
static int spawn_slot = -1;   /* Tile::spawnResources in the tiles' vtables */
static enum { NORMAL, CATCH, SKIP } mode;
static struct { int id, count, aux; } caught[MAX_CAUGHT];
static int n_caught;

/* a dropped item entering the world while a break's drops are being decided: kept out (the caller's
   unique_ptr still owns it and deletes it, as for any entity the level doesn't take) */
static void add_hook(void *level, uptr_t *e) {
    if (mode != NORMAL && e && e->p && entity_type_of(e->p) == ITEM_ENTITY_TYPE) {
        const void *item = (const char *)e->p + ITEM_ENTITY_ITEM;
        int count = *(const unsigned char *)item;   /* the count is the first byte */
        if (mode == CATCH && n_caught < MAX_CAUGHT && count > 0) {
            caught[n_caught].id = item_id(item);
            caught[n_caught].aux = item_aux(item);
            caught[n_caught].count = count;
            n_caught++;
        }
        return;
    }
    orig_add(level, e);
}

/* breaking a block, the game removes it first (a chest spills its items then: those stay), then asks
   Player::canDestroy, then Tile::playerDestroy drops the block's own items: those are refused */
static int can_destroy_hook(void *player, void *tile) {
    int r = can_destroy(player, tile);
    if (pending) { pending = 0; mode = SKIP; }
    return r;
}

void drops_install(void) {
    void *add = game_sym("_ZN5Level9addEntityESt10unique_ptrI6EntitySt14default_deleteIS1_EE");
    void **vt = (void **)game_sym("_ZTV4Tile");
    void *spawn = game_sym("_ZN4Tile14spawnResourcesEP10TileSourceiiiif");
    int i;
    *(void **)&pop = game_sym("_ZN4Tile11popResourceEP10TileSourceiiiRK12ItemInstance");
    *(void **)&item_id = game_sym("_ZNK12ItemInstance5getIdEv");
    *(void **)&item_aux = game_sym("_ZNK12ItemInstance11getAuxValueEv");
    *(void **)&item_ctor = game_sym("_ZN12ItemInstanceC1Eiii");
    {
        void *cd = game_sym("_ZN6Player10canDestroyEP4Tile");
        if (cd) *(void **)&can_destroy = hook_install_stub(cd, (void *)can_destroy_hook);
    }
    tiles = (void **)game_sym("_ZN4Tile5tilesE");
    if (vt && spawn) for (i = 2; i < 200; i++) if (vt[i] == spawn) { spawn_slot = i - 2; break; }
    if (add && pop && item_id && item_aux && item_ctor && tiles)
        *(void **)&orig_add = hook_install_stub(add, (void *)add_hook);
    if (!orig_add || spawn_slot < 0) log_warn("Plugins can't see or change block drops (game functions not found)");
}

static int is_creative(void *p) {
    int m = gamemode_of(p);
    return m == 1 || (m < 0 && world_creative());
}

/* what breaking (x y z) = (id data) drops for them: "id:aux:count id:aux:count" ("" nothing).
   0 = unknown (the plugin then sees nothing it can rely on) */
int drops_preview(void *p, int x, int y, int z, int id, int data, char *out, size_t size) {
    void *tile, *region;
    size_t o = 0;
    int i;
    out[0] = '\0';
    if (!orig_add || spawn_slot < 0 || !p || id <= 0 || id > 255 || !(tile = tiles[id])) return 0;
    if (is_creative(p)) return 1;                          /* creative breaks drop nothing */
    if (can_destroy && !can_destroy(p, tile)) return 1;    /* the wrong tool: stone by hand */
    if (id == 97) return 1;                                /* silverfish stone: a silverfish, no items */
    region = *(void **)((char *)p + PLAYER_REGION_OFF);
    if (!region) return 0;
    n_caught = 0;
    mode = CATCH;
    ((void (*)(void *, void *, int, int, int, int, float))(*(void ***)tile)[spawn_slot])(tile, region, x, y, z, data, 1.0f);
    mode = NORMAL;
    for (i = 0; i < n_caught && o + 24 < size; i++)
        o += (size_t)snprintf(out + o, size - o, "%s%d:%d:%d", i ? " " : "", caught[i].id, caught[i].aux, caught[i].count);
    return 1;
}

/* blocks whose drops depend on the tool (shears: leaves, grass, vines...; ice turns to water): the game decides
   them while breaking, so the list plugins see may differ; unless a plugin changes it, the game drops its own */
int drops_game_decides(int id) {
    switch (id) {
    case 18: case 161: case 31: case 32: case 106: case 78: case 79: case 175: return 1;
    }
    return 0;
}

/* while on, the game drops none of the block's own items (the event's list drops instead); a chest's
   contents still spill */
void drops_skip(int on) { pending = on; mode = NORMAL; }

/* drop "id:aux:count ..." at a block, as the game drops a block's items */
void drops_drop(void *p, int x, int y, int z, const char *list) {
    void *region = p ? *(void **)((char *)p + PLAYER_REGION_OFF) : NULL;
    const char *s = list;
    if (!orig_add || !pop || !region || !list || is_creative(p)) return;   /* creative breaks drop nothing (as PocketMine) */
    while (*s) {
        int id, aux, count, used = 0;
        if (sscanf(s, "%d:%d:%d%n", &id, &aux, &count, &used) < 3 || used <= 0) break;
        s += used;
        while (*s == ' ') s++;
        while (count > 0 && item_exists(id, aux)) {
            unsigned char item[64];
            int n = count > 64 ? 64 : count;
            memset(item, 0, sizeof(item));
            item_ctor(item, id, n, aux);
            pop(tiles[1], region, x, y, z, item);
            count -= n;
        }
    }
}
