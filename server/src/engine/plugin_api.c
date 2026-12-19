/*
    World and player changes plugins ask for (PocketMine's Level::setBlock,
    inventories, armor, signs). Plain game calls; the PHP side is in
    src/plugin/pocketmine.c.

    Inventory slots are PocketMine's: 0-35 the inventory, hotbar place h shows
    slot h (as PocketMine does by default). In the game's container those
    are after its 9 hotbar links, so slot s is container index 9 + s.
*/
#include "server.h"
#include <math.h>

#define PLAYER_REGION     0x30     /* TileSource* the player is in */
#define PLAYER_INVENTORY  0xca8
#define CONTAINER_ITEMS   0x10     /* vector<ItemInstance*> begin, end */
#define SIGN_LINES        0x60     /* SignTileEntity: 4 std::string */
#define SET_TILE_NOTIFY   3        /* neighbours update + players are told */

typedef struct { unsigned char id, data; } full_tile_t;
typedef struct { int x, y, z; } tile_pos_t;

/* any player's TileSource (the world is one dimension) */
static void first_cb(void *p, void *ctx) { if (!*(void **)ctx) *(void **)ctx = p; }
/* Which world a plugin's block/sign/light call is about (pocketmine.c sets it per call; 0 = main). */
int plugin_world;
#define LEVEL_REGION 0xb54   /* the level's own TileSource over its whole world (Level::_createLevelSources) */
typedef struct { void *level, *found; } in_level_t;
static void in_level_cb(void *p, void *ctx) {
    in_level_t *c = ctx;
    if (!c->found && *(void **)((char *)p + 0x38) == c->level) c->found = p;
}
/* a view of world w: someone there (their chunks are surely loaded), else the level's own */
void *world_region(int w) {
    void *level = world_level_at(w);
    in_level_t c;
    if (!level) level = world_level();
    if (!level) return NULL;
    c.level = level; c.found = NULL;
    players_each(in_level_cb, &c);
    if (c.found) return *(void **)((char *)c.found + PLAYER_REGION);
    return *(void **)((char *)level + LEVEL_REGION);
}
static void *any_region(void) { return world_region(plugin_world); }

/* ---- block changes, also where nobody is ----
   The game loads chunks in the background, so a change to a chunk that isn't loaded can't happen at once (the
   game would drop it). Such a change waits in a queue: the chunk is asked for, and once it is ready the queued
   changes are made in the order they came, before any later change to that world. Reads see queued blocks. */
typedef struct { int x, z; } chunk_pos_t;
enum { EDIT_BLOCK, EDIT_TREE, EDIT_CHEST, EDIT_SIGN };
/* EDIT_SIGN: the sign's 4 lines wait in sign_lines[slot] (a sign placed just before gets its text) */
#define SIGN_QUEUE 64
static char sign_lines[SIGN_QUEUE][4][128];
static int sign_next = 0;
/* EDIT_CHEST: id/data/count go in chest slot `slot` (half: slot of this chest alone, not of a double chest) */
typedef struct { int world, kind, x, y, z, id, data, age, slot, count, half; } edit_t;
static edit_t *edits;
static int n_edits, cap_edits;
#define EDIT_GIVE_UP 1200   /* ticks (a minute) for a chunk that never comes */
#define LOAD_DEFERRED 1     /* ChunkSource::LoadMode: load in the background */
#define CHUNK_STATE 0x40    /* LevelChunk: above 3 = ready (ChunkSource::getAvailableChunk) */

static void *(*chunk_source_of)(void *level);
static void *(*available_chunk)(void *source, const chunk_pos_t *pos);
static void *(*get_or_load)(void *source, const chunk_pos_t *pos, int mode);
static int (*set_tile)(void *region, const tile_pos_t *pos, const full_tile_t *t, int flags);   /* FullTile by address */
static void (*grow_tree)(void *sapling, void *region, int x, int y, int z, void *random);

static int edits_ready(void) {
    if (!set_tile) {
        set_tile = (int (*)(void *, const tile_pos_t *, const full_tile_t *, int))game_sym("_ZN10TileSource14setTileAndDataERK7TilePos8FullTilei");
        chunk_source_of = (void *(*)(void *))game_sym("_ZNK5Level14getChunkSourceEv");
        available_chunk = (void *(*)(void *, const chunk_pos_t *))game_sym("_ZN11ChunkSource17getAvailableChunkERK8ChunkPos");
        get_or_load = (void *(*)(void *, const chunk_pos_t *, int))game_sym("_ZN11ChunkSource14getOrLoadChunkERK8ChunkPosNS_8LoadModeE");
        grow_tree = (void (*)(void *, void *, int, int, int, void *))game_sym("_ZN7Sapling8growTreeEP10TileSourceiiiR6Random");
    }
    return set_tile && chunk_source_of && available_chunk && get_or_load;
}
static void *level_of(int w) { void *l = world_level_at(w); return l ? l : world_level(); }
static chunk_pos_t chunk_of(int x, int z) { chunk_pos_t c = {x >> 4, z >> 4}; return c; }
static int chunk_ready(int w, int x, int z, int ask) {
    void *level, *src;
    if (!edits_ready()) return 0;   /* the game functions below are looked up there (a mob spawn can come first) */
    level = level_of(w);
    src = level ? chunk_source_of(level) : NULL;
    chunk_pos_t c = chunk_of(x, z);
    if (!src) return 0;
    if (available_chunk(src, &c)) return 1;
    if (ask) {   /* the game finishes a chunk (trees, ores) once the ones around it are there too */
        int dx, dz;
        for (dx = -1; dx <= 1; dx++) for (dz = -1; dz <= 1; dz++) {
            chunk_pos_t n = {c.x + dx, c.z + dz};
            get_or_load(src, &n, LOAD_DEFERRED);
        }
    }
    return 0;
}
/* the region to change world w through: someone's there with that chunk, or the level's own */
static void *region_for(int w, int x, int z) {
    void *r = world_region(w), *level = level_of(w);
    static void *(*get_chunk)(void *region, int cx, int cz);
    if (!get_chunk) get_chunk = (void *(*)(void *, int, int))game_sym("_ZN10TileSource8getChunkEii");
    if (r && get_chunk && get_chunk(r, x >> 4, z >> 4)) return r;
    return level ? *(void **)((char *)level + LEVEL_REGION) : NULL;
}
static void *game_random(void) {
    static unsigned char mem[8192];   /* Random: a Mersenne twister, well under this */
    static int made;
    static void (*ctor)(void *);
    if (!made) {
        if (!ctor) ctor = (void (*)(void *))game_sym("_ZN6RandomC2Ev");
        if (!ctor) return NULL;
        ctor(mem);
        made = 1;
    }
    return mem;
}
static int chest_put(void *region, const edit_t *e);
static void edit_now(const edit_t *e) {
    void *region = region_for(e->world, e->x, e->z);
    tile_pos_t pos = {e->x, e->y, e->z};
    full_tile_t t;
    if (!region) return;
    if (e->kind == EDIT_CHEST) { chest_put(region, e); return; }
    if (e->kind == EDIT_SIGN) {
        const char *lines[4] = {sign_lines[e->slot][0], sign_lines[e->slot][1], sign_lines[e->slot][2], sign_lines[e->slot][3]};
        int saved = plugin_world;
        plugin_world = e->world;
        sign_set_text(e->x, e->y, e->z, lines);
        plugin_world = saved;
        return;
    }
    worlds_context(level_of(e->world));   /* who hears about it: that world's players */
    if (e->kind == EDIT_BLOCK) {
        t.id = (unsigned char)e->id; t.data = (unsigned char)(e->data & 0xf);
        set_tile(region, &pos, &t, SET_TILE_NOTIFY);
    } else {
        /* a tree the game's way: a sapling of that kind, grown at once (Sapling::growTree) */
        void **sapling = (void **)game_sym("_ZN4Tile7saplingE");
        int d, before = region_block(region, e->x, e->y, e->z, &d);
        void *rnd = game_random();
        t.id = 6; t.data = (unsigned char)(e->data & 0x7);
        set_tile(region, &pos, &t, SET_TILE_NOTIFY);
        if (grow_tree && sapling && *sapling && rnd) grow_tree(*sapling, region, e->x, e->y, e->z, rnd);
        if (region_block(region, e->x, e->y, e->z, &d) == 6) {   /* no room to grow: as it was */
            t.id = (unsigned char)before; t.data = 0;
            set_tile(region, &pos, &t, SET_TILE_NOTIFY);
        }
    }
    worlds_context(NULL);
}
/* is that spot of world w loaded? (if not, it is asked for) */
int world_chunk_ready(int w, int x, int z) { return chunk_ready(w, x, z, 1); }

static int world_has_edits(int w) {
    int i;
    for (i = 0; i < n_edits; i++) if (edits[i].world == w) return 1;
    return 0;
}
static int queue_edit(edit_t e) {
    e.world = plugin_world; e.age = 0;
    if (!world_has_edits(e.world) && chunk_ready(e.world, e.x, e.z, 0)) { edit_now(&e); return 1; }
    if (n_edits == cap_edits) {
        int cap = cap_edits ? cap_edits * 2 : 256;
        edit_t *more = realloc(edits, sizeof(edit_t) * cap);
        if (!more) return 0;
        edits = more; cap_edits = cap;
    }
    chunk_ready(e.world, e.x, e.z, 1);   /* ask for the chunk */
    edits[n_edits++] = e;
    return 1;
}
static int world_edit(int kind, int x, int y, int z, int id, int data) {
    edit_t e;
    if (!edits_ready() || y < 0 || y > 127 || id < 0 || id > 255) return 0;
    memset(&e, 0, sizeof(e));
    e.kind = kind; e.x = x; e.y = y; e.z = z; e.id = id; e.data = data;
    return queue_edit(e);
}
int world_set_block(int x, int y, int z, int id, int data) { return world_edit(EDIT_BLOCK, x, y, z, id, data); }
int world_grow_tree(int x, int y, int z, int kind) { return world_edit(EDIT_TREE, x, y, z, 6, kind); }

/* Sign::setText: in turn with the plugin's block changes (its sign may still be on the way) */
int sign_text_queued(int x, int y, int z, const char *const lines[4]) {
    edit_t e;
    int i;
    if (!edits_ready() || y < 0 || y > 127) return 0;
    memset(&e, 0, sizeof(e));
    e.kind = EDIT_SIGN; e.x = x; e.y = y; e.z = z;
    e.slot = sign_next;
    sign_next = (sign_next + 1) % SIGN_QUEUE;
    for (i = 0; i < 4; i++) snprintf(sign_lines[e.slot][i], sizeof(sign_lines[0][0]), "%s", lines[i] ? lines[i] : "");
    return queue_edit(e);
}

/* A plugin that builds somewhere and then sends a player there (SkyBlock's new island) expects the blocks to be
   there when they arrive, as on PocketMine, which loaded the chunk on the spot. So a teleport to near queued
   changes waits until they are made. */
typedef struct { void *p; int world, look, cross; float x, y, z, yaw, pitch; int age; } held_tp_t;
static held_tp_t held[32];
static int n_held;
static int edits_near(int w, float fx, float fz) {
    int i, cx = (int)floorf(fx) >> 4, cz = (int)floorf(fz) >> 4;
    for (i = 0; i < n_edits; i++)
        if (edits[i].world == w && abs((edits[i].x >> 4) - cx) <= 2 && abs((edits[i].z >> 4) - cz) <= 2) return 1;
    return 0;
}
/* 1 = it waits (done later by world_edits_tick) */
int world_hold_teleport(void *p, int world, int cross, float x, float y, float z, int look, float yaw, float pitch) {
    held_tp_t *h;
    if (!edits_near(world, x, z) || n_held >= 32) return 0;
    h = &held[n_held++];
    h->p = p; h->world = world; h->cross = cross; h->x = x; h->y = y; h->z = z;
    h->look = look; h->yaw = yaw; h->pitch = pitch; h->age = 0;
    return 1;
}
typedef struct { void *p; int found; } still_t;
static void still_cb(void *p, void *ctx) { still_t *s = ctx; if (p == s->p) s->found = 1; }
static void held_tick(void) {
    int i;
    for (i = 0; i < n_held; i++) {
        held_tp_t *h = &held[i];
        still_t st = {h->p, 0};
        players_each(still_cb, &st);
        if (st.found && edits_near(h->world, h->x, h->z) && ++h->age < EDIT_GIVE_UP) continue;
        if (st.found) {
            if (h->cross) {
                if (h->look) player_set_look(h->p, h->yaw, h->pitch);
                player_move_world(h->p, h->world, h->x, h->y, h->z);
            } else if (h->look) player_teleport_look(h->p, h->x, h->y, h->z, h->yaw, h->pitch);
            else player_teleport(h->p, h->x, h->y, h->z);
        }
        held[i--] = held[--n_held];
    }
}

/* each tick: make the queued changes whose chunks came in, in order per world */
void world_edits_tick(void) {
    int i, j, done = 0;
    unsigned char blocked[MAX_WORLDS] = {0};
    for (i = 0; i < n_edits; i++) {
        edit_t *e = &edits[i];
        if (e->world < 0 || e->world >= MAX_WORLDS || (!world_level_at(e->world) && e->world != 0)) { e->kind = -1; done++; continue; }
        if (blocked[e->world]) continue;
        if (chunk_ready(e->world, e->x, e->z, ++e->age % 100 == 0)) { edit_now(e); e->kind = -1; done++; continue; }
        if (e->age > EDIT_GIVE_UP) {
            log_warn("A plugin's block change at %d %d %d was dropped: that part of %s never loaded", e->x, e->y, e->z, world_folder_at(e->world));
            e->kind = -1; done++; continue;
        }
        blocked[e->world] = 1;   /* later changes to this world wait their turn */
    }
    if (done) {
        for (i = j = 0; i < n_edits; i++) if (edits[i].kind != -1) edits[j++] = edits[i];
        n_edits = j;
    }
    if (n_held) held_tick();
}

void *player_any(void) {
    void *p = NULL;
    players_each(first_cb, &p);
    return p;
}
void *plugin_region(void) { return any_region(); }

int world_block(int x, int y, int z, int *data) {
    int i;
    for (i = n_edits - 1; i >= 0; i--)   /* a queued change is what the plugin last set there */
        if (edits[i].kind == EDIT_BLOCK && edits[i].world == plugin_world && edits[i].x == x && edits[i].y == y && edits[i].z == z) {
            if (data) *data = edits[i].data & 0xf;
            return edits[i].id;
        }
    if (edits_ready() && !chunk_ready(plugin_world, x, z, 0))
        chunk_ready(plugin_world, x, z, 1);   /* not loaded: asked for, so a later read sees it */
    return region_block(region_for(plugin_world, x, z), x, y, z, data);
}

/* ---- inventory ---- */
static void *(*get_item)(void *inv, int i);
static void (*set_item)(void *inv, int i, void *item);
static int (*nlinked)(void *inv), (*link)(void *inv, int h, int s), (*is_null)(const void *);
static void (*item_ctor)(void *ii, int id, int count, int aux);
static int (*item_id)(const void *), (*item_aux)(const void *);
static void *(*selected)(void *player);
static void (*set_armor)(void *player, int slot, const void *item);
static void *(*get_armor)(void *player, int slot);

static int inv_ready(void) {
    if (!get_item) {
        get_item = (void *(*)(void *, int))game_sym("_ZNK16FillingContainer7getItemEi");
        set_item = (void (*)(void *, int, void *))game_sym("_ZN16FillingContainer7setItemEiP12ItemInstance");
        nlinked = (int (*)(void *))game_sym("_ZNK16FillingContainer19getLinkedSlotsCountEv");
        link = (int (*)(void *, int, int))game_sym("_ZN16FillingContainer8linkSlotEii");
        is_null = (int (*)(const void *))game_sym("_ZNK12ItemInstance6isNullEv");
        item_ctor = (void (*)(void *, int, int, int))game_sym("_ZN12ItemInstanceC1Eiii");
        item_id = (int (*)(const void *))game_sym("_ZNK12ItemInstance5getIdEv");
        item_aux = (int (*)(const void *))game_sym("_ZNK12ItemInstance11getAuxValueEv");
        selected = (void *(*)(void *))game_sym("_ZNK6Player15getSelectedItemEv");
        set_armor = (void (*)(void *, int, const void *))game_sym("_ZN6Player8setArmorEiPK12ItemInstance");
        get_armor = (void *(*)(void *, int))game_sym("_ZN6Player8getArmorEi");
    }
    return get_item && set_item && nlinked && link && is_null && item_ctor && item_id && item_aux && selected && set_armor && get_armor;
}

static void *inventory_of(void *p) { return p ? *(void **)((char *)p + PLAYER_INVENTORY) : NULL; }

static int container_size(void *inv) {
    char *items = (char *)inv + CONTAINER_ITEMS;
    return (int)((*(void ***)(items + 4)) - (*(void ***)items));
}

static int describe(const void *it, int *id, int *count, int *aux) {
    if (!it || is_null(it)) { *id = 0; *count = 0; *aux = 0; return 0; }
    *id = item_id(it);
    *count = *(const unsigned char *)it;   /* count is the first byte */
    *aux = item_aux(it);
    return 1;
}

/* an ItemInstance the game gave us (packet, slot): 0 if empty */
int item_info(const void *it, int *id, int *count, int *aux) {
    *id = *count = *aux = 0;
    if (!inv_ready()) return 0;
    return describe(it, id, count, aux);
}

int player_slot_get(void *p, int slot, int *id, int *count, int *aux) {
    void *inv = inventory_of(p);
    int n;
    *id = *count = *aux = 0;
    if (!inv || !inv_ready() || slot < 0) return 0;
    n = nlinked(inv);
    if (n + slot >= container_size(inv)) return 0;
    return describe(get_item(inv, n + slot), id, count, aux);
}

int player_slot_set(void *p, int slot, int id, int count, int aux) {
    void *inv = inventory_of(p);
    unsigned char stack[64];
    int n;
    if (!inv || !inv_ready() || slot < 0) return 0;
    n = nlinked(inv);
    if (n + slot >= container_size(inv)) return 0;
    if (id <= 0 || count <= 0) {
        set_item(inv, n + slot, NULL);
    } else {
        if (!item_exists(id, aux)) return 0;
        memset(stack, 0, sizeof(stack));
        item_ctor(stack, id, count > 255 ? 255 : count, aux);
        set_item(inv, n + slot, stack);   /* the game keeps a copy */
    }
    if (slot < n) link(inv, slot, n + slot);   /* hotbar place = slot, like PocketMine */
    return 1;
}

/* the hotbar place they hold (0-8): Inventory +0x20, what Inventory::selectSlot sets */
#define INVENTORY_SELECTED 0x20
int player_held_index(void *p) { void *inv = inventory_of(p); return inv ? *(int *)((char *)inv + INVENTORY_SELECTED) : 0; }
void player_set_held_index(void *p, int i) { void *inv = inventory_of(p); if (inv && i >= 0 && i <= 8) *(int *)((char *)inv + INVENTORY_SELECTED) = i; }

int player_hand(void *p, int *id, int *count, int *aux) {
    *id = *count = *aux = 0;
    if (!p || !inv_ready()) return 0;
    return describe(selected(p), id, count, aux);
}

/* armor slot 0 helmet .. 3 boots; id 0 = take it off */
int player_armor_set(void *p, int slot, int id, int aux) {
    unsigned char stack[64];
    if (!p || !inv_ready() || slot < 0 || slot > 3) return 0;
    memset(stack, 0, sizeof(stack));
    if (id > 0 && item_exists(id, aux)) item_ctor(stack, id, 1, aux);
    else item_ctor(stack, 0, 0, 0);
    set_armor(p, slot, stack);
    return 1;
}

int player_armor_get(void *p, int slot, int *id, int *aux) {
    int count;
    *id = *aux = 0;
    if (!p || !inv_ready() || slot < 0 || slot > 3) return 0;
    return describe(get_armor(p, slot), id, &count, aux);
}

/* PlayerDeathEvent::setKeepInventory: what they carry, kept aside while the game's death runs (so nothing drops) */
#define KEEP_SLOTS 64
typedef struct { int n, slot[KEEP_SLOTS][3], armor[4][2]; } kept_inventory_t;
static kept_inventory_t kept;

void player_inventory_keep(void *p) {
    void *inv = inventory_of(p);
    int i, size;
    memset(&kept, 0, sizeof(kept));
    if (!inv || !inv_ready()) return;
    size = container_size(inv) - nlinked(inv);
    kept.n = size > KEEP_SLOTS ? KEEP_SLOTS : size;
    for (i = 0; i < kept.n; i++) player_slot_get(p, i, &kept.slot[i][0], &kept.slot[i][1], &kept.slot[i][2]);
    for (i = 0; i < 4; i++) player_armor_get(p, i, &kept.armor[i][0], &kept.armor[i][1]);
}

void player_inventory_give_back(void *p) {
    int i;
    for (i = 0; i < kept.n; i++) if (kept.slot[i][0] > 0) player_slot_set(p, i, kept.slot[i][0], kept.slot[i][1], kept.slot[i][2]);
    for (i = 0; i < 4; i++) if (kept.armor[i][0] > 0) player_armor_set(p, i, kept.armor[i][0], kept.armor[i][1]);
    player_send_inventory(p);
}

void player_inventory_clear(void *p) {
    void *inv = inventory_of(p);
    int i, n, size;
    if (!inv || !inv_ready()) return;
    n = nlinked(inv);
    size = container_size(inv);
    for (i = n; i < size; i++) set_item(inv, i, NULL);
    for (i = 0; i < n; i++) link(inv, i, n + i);
    for (i = 0; i < 4; i++) player_armor_set(p, i, 0, 0);
}

/* ---- signs ----
   Every sign the game creates (placed or loaded with a chunk) goes through
   SignTileEntity's constructor: its position is kept so plugins can list
   signs (PocketMine's Level::getTiles). Checked again when asked. */
#define MAX_SIGNS 4096
static tile_pos_t signs[MAX_SIGNS];
static int n_signs;
static hook_t hook_sign_ctor;

static void *sign_entity(int x, int y, int z) {
    static void *(*get_te)(void *region, const tile_pos_t *pos);
    void *region = any_region();
    tile_pos_t pos = {x, y, z};
    int data, id;
    if (!get_te) get_te = (void *(*)(void *, const tile_pos_t *))game_sym("_ZN10TileSource13getTileEntityERK7TilePos");
    if (!get_te || !region) return NULL;
    id = world_block(x, y, z, &data);
    if (id != 63 && id != 68) return NULL;   /* sign post, wall sign */
    return get_te(region, &pos);
}

static void sign_ctor_hook(void *self, const tile_pos_t *pos) {
    int i;
    hook_set(&hook_sign_ctor, 0);
    ((void (*)(void *, const tile_pos_t *))hook_sign_ctor.target)(self, pos);
    hook_set(&hook_sign_ctor, 1);
    for (i = 0; i < n_signs; i++) if (!memcmp(&signs[i], pos, sizeof(*pos))) return;
    if (n_signs < MAX_SIGNS) signs[n_signs++] = *pos;
}

void plugin_api_install(void) {
    if (!hook_install(&hook_sign_ctor, game_sym("_ZN14SignTileEntityC2ERK7TilePos"), (void *)sign_ctor_hook))
        log_err("Plugins can't list signs (sign hook failed)");
    chests_install();
}

/* lines: 4 x 128 bytes; 1 if there's a sign */
int sign_get_text(int x, int y, int z, char lines[4][128]) {
    char *te = (char *)sign_entity(x, y, z);
    int i;
    if (!te) return 0;
    for (i = 0; i < 4; i++) {
        const char *s = *(const char **)(te + SIGN_LINES + 4 * i);   /* std::string: points at the text */
        snprintf(lines[i], 128, "%s", s ? s : "");
    }
    return 1;
}

static void send_cb(void *p, void *pk) { player_send_packet(p, pk); }

int sign_set_text(int x, int y, int z, const char *const lines[4]) {
    static void (*fire)(void *region, void *te);
    char *te = (char *)sign_entity(x, y, z);
    void *region = any_region();
    int i;
    if (!fire) fire = (void (*)(void *, void *))game_sym("_ZN10TileSource21fireTileEntityChangedER10TileEntity");
    if (!te || !fire || !region) return 0;
    for (i = 0; i < 4; i++) {   /* the game's own string type: free the old text, make the new */
        android_string_t *line = (android_string_t *)(te + SIGN_LINES + 4 * i);
        android_string_destroy(line);
        android_string_cstr(line, (char *)lines[i]);
    }
    fire(region, te);
    {   /* players see the new text: the sign's own update packet (as when a chunk is sent) */
        typedef struct { void *pk; } packet_ptr_t;   /* unique_ptr<Packet>, returned through a hidden pointer */
        static packet_ptr_t (GAME_ABI *update)(void *te);
        packet_ptr_t made;
        if (!update) update = (void *)game_sym("_ZN14SignTileEntity15getUpdatePacketEv");
        if (update) {
            made = update(te);
            if (made.pk) {
                players_each(send_cb, made.pk);
                ((void (*)(void *))(*(void ***)made.pk)[1])(made.pk);   /* deleting destructor */
            }
        }
    }
    return 1;
}

/* signs still standing, as "x y z" separated by tabs, into out */
int signs_list(char *out, size_t size) {
    size_t o = 0;
    int i, k = 0, data;
    out[0] = '\0';
    for (i = 0; i < n_signs; i++) {
        int id = world_block(signs[i].x, signs[i].y, signs[i].z, &data);
        int w;
        if (id != 63 && id != 68) continue;
        w = snprintf(out + o, size - o, "%s%d %d %d", k ? "\t" : "", signs[i].x, signs[i].y, signs[i].z);
        if (w < 0 || (size_t)w >= size - o) break;
        o += (size_t)w;
        k++;
    }
    return k;
}

/* ---- chests ----
   A chest's items are the game's ChestTileEntity: getItem/setItem over 27 slots, or 54 for a double chest
   (setItem copies the item and marks the chest changed, so it is saved; whoever has it open sees the change,
   the game sends open menus their changes each tick). Writes go through the block queue, so a plugin can place
   a chest and fill it before its chunk is loaded. Every chest the game makes is noted, for Level::getTiles. */
#define CHEST_ID      54
#define CHEST_SLOTS   27
#define CHEST_PAIR    0x94   /* the other half of a double chest, or NULL */
#define CHEST_FIRST   0x98   /* byte: 1 = its own slots come first in the double chest */
static void *(*chest_get)(void *te, int slot);
static void (*chest_set)(void *te, int slot, void *item);
static int (*chest_size)(void *te);
static hook_t hook_chest_ctor;
static tile_pos_t chests[MAX_SIGNS];
static int n_chests;

static int chest_ready(void) {
    if (!chest_get) {
        chest_get = (void *(*)(void *, int))game_sym("_ZNK15ChestTileEntity7getItemEi");
        chest_set = (void (*)(void *, int, void *))game_sym("_ZN15ChestTileEntity7setItemEiP12ItemInstance");
        chest_size = (int (*)(void *))game_sym("_ZNK15ChestTileEntity16getContainerSizeEv");
    }
    return chest_get && chest_set && chest_size && inv_ready();
}
static void *chest_at(void *region, int x, int y, int z) {
    static void *(*get_te)(void *region, const tile_pos_t *pos);
    tile_pos_t pos = {x, y, z};
    int data;
    if (!get_te) get_te = (void *(*)(void *, const tile_pos_t *))game_sym("_ZN10TileSource13getTileEntityERK7TilePos");
    if (!get_te || !region || region_block(region, x, y, z, &data) != CHEST_ID) return NULL;
    return get_te(region, &pos);
}
/* slot i of this chest alone, as an index of the (maybe double) chest */
static int chest_index(char *te, int slot, int half) {
    if (half && *(void **)(te + CHEST_PAIR) && !*(unsigned char *)(te + CHEST_FIRST)) return CHEST_SLOTS + slot;
    return slot;
}
static int chest_put(void *region, const edit_t *e) {
    char *te = chest_at(region, e->x, e->y, e->z);
    unsigned char stack[64];
    int i;
    if (!te || !chest_ready()) return 0;
    i = chest_index(te, e->slot, e->half);
    if (i < 0 || i >= chest_size(te)) return 0;
    if (e->id <= 0 || e->count <= 0) { chest_set(te, i, NULL); return 1; }
    memset(stack, 0, sizeof(stack));
    item_ctor(stack, e->id, e->count > 255 ? 255 : e->count, e->data);
    chest_set(te, i, stack);
    return 1;
}

static void chest_ctor_hook(void *self, const tile_pos_t *pos) {
    int i;
    hook_set(&hook_chest_ctor, 0);
    ((void (*)(void *, const tile_pos_t *))hook_chest_ctor.target)(self, pos);
    hook_set(&hook_chest_ctor, 1);
    for (i = 0; i < n_chests; i++) if (!memcmp(&chests[i], pos, sizeof(*pos))) return;
    if (n_chests < MAX_SIGNS) chests[n_chests++] = *pos;
}
void chests_install(void) {
    if (!hook_install(&hook_chest_ctor, game_sym("_ZN15ChestTileEntityC2ERK7TilePos"), (void *)chest_ctor_hook))
        log_err("Plugins can't list chests (chest hook failed)");
}

/* set a slot (of the plugin's world); 0 if it can't be */
int chest_slot_set(int x, int y, int z, int half, int slot, int id, int count, int aux) {
    edit_t e;
    if (!edits_ready() || !chest_ready() || y < 0 || y > 127 || slot < 0 || slot >= 2 * CHEST_SLOTS) return 0;
    if (id > 0 && count > 0 && !item_exists(id, aux)) return 0;
    memset(&e, 0, sizeof(e));
    e.kind = EDIT_CHEST; e.x = x; e.y = y; e.z = z; e.id = id; e.data = aux; e.count = count; e.slot = slot; e.half = half;
    return queue_edit(e);
}

/* a chest's items as "id:count:aux" separated by tabs (what's queued for it included); its size, or -1 if
   there's no chest there */
int chest_items(int x, int y, int z, int half, char *out, size_t size) {
    char *te;
    int i, n, o = 0, d, queued = 0;
    int slot[2 * CHEST_SLOTS][3];
    out[0] = '\0';
    if (!chest_ready()) return -1;
    for (i = 0; i < n_edits; i++)
        if (edits[i].world == plugin_world && edits[i].x == x && edits[i].y == y && edits[i].z == z) queued = 1;
    if (world_block(x, y, z, &d) != CHEST_ID) return -1;
    te = chest_at(region_for(plugin_world, x, z), x, y, z);
    if (!te && !queued) return -1;
    n = te ? (half ? CHEST_SLOTS : chest_size(te)) : CHEST_SLOTS;
    for (i = 0; i < n; i++) {
        slot[i][0] = slot[i][1] = slot[i][2] = 0;
        if (te) describe(chest_get(te, chest_index(te, i, half)), &slot[i][0], &slot[i][1], &slot[i][2]);
    }
    for (i = 0; i < n_edits; i++) {   /* what the plugin set and is still waiting is what it reads back */
        edit_t *e = &edits[i];
        if (e->kind != EDIT_CHEST || e->world != plugin_world || e->x != x || e->y != y || e->z != z || e->half != half || e->slot >= n) continue;
        if (e->id > 0 && e->count > 0) { slot[e->slot][0] = e->id; slot[e->slot][1] = e->count; slot[e->slot][2] = e->data; }
        else slot[e->slot][0] = slot[e->slot][1] = slot[e->slot][2] = 0;
    }
    for (i = 0; i < n; i++) {
        int w = snprintf(out + o, size - o, "%s%d:%d:%d", i ? "\t" : "", slot[i][0], slot[i][1], slot[i][2]);
        if (w < 0 || (size_t)w >= size - o) break;
        o += w;
    }
    return n;
}

/* chests still standing in the plugin's world, as "x y z" separated by tabs */
int chests_list(char *out, size_t size) {
    size_t o = 0;
    int i, k = 0, data;
    out[0] = '\0';
    for (i = 0; i < n_chests; i++) {
        int w;
        if (world_block(chests[i].x, chests[i].y, chests[i].z, &data) != CHEST_ID) continue;
        w = snprintf(out + o, size - o, "%s%d %d %d", k ? "\t" : "", chests[i].x, chests[i].y, chests[i].z);
        if (w < 0 || (size_t)w >= size - o) break;
        o += (size_t)w;
        k++;
    }
    return k;
}
