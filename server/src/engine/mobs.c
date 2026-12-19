/*
    Mobs and other entities for plugins: the game's own creatures, made with the game's own factories,
    so they walk, fight, burn and drop items the vanilla way. A plugin's mob object (PHP) is a handle to
    one of these, found by its entity id.

      mob_spawn    MobFactory::CreateMob (animals and monsters) or EntityFactory::CreateEntity (minecart,
                   boat, TNT...), then Level::addEntity: the game tells that world's players
      mob_find     Level::getEntity
      mobs_list    everything in a world but players: id, type, place, health
*/
#include "server.h"
#include <math.h>

#define ENTITY_UNIQUE_ID   0x114
#define LEVEL_ENTITIES     0x1c         /* unordered_map<EntityUniqueID, Entity*>: first node {next, id(8), Entity*} */
#define VT_ENTITY_TYPE_ID  77           /* Entity::getEntityTypeId() */
#define MOB_HEALTH         0x168
#define ENTITY_POS         0x18         /* Vec3: x, y (feet + height), z */
#define ENTITY_HEIGHT_OFF  0xa8
#define ENTITY_YAW_OFF     0x54
#define ENTITY_PITCH_OFF   0x58
#define ENTITY_REMOVED     0x13d        /* Entity::remove() sets it */

typedef struct { void *p; } uptr_t;   /* std::unique_ptr<...>, returned through a hidden pointer */
typedef struct { float x, y, z; } vec3_t;
typedef struct { float x, y; } vec2_t;

static uptr_t (GAME_ABI *create_mob)(int type, void *region, const vec3_t *pos, vec2_t *rot);
static uptr_t (GAME_ABI *create_entity)(int type, void *region);
static void (*add_entity)(void *level, uptr_t *e);
static void *(*get_entity)(void *level, unsigned lo, unsigned hi, int include_removed);
static const unsigned long long *(*unique_id)(void *e);
static void (*move_to)(void *e, float x, float y, float z, float yaw, float pitch);
static void (*entity_remove)(void *e);
static int (*mob_hurt_fn)(void *e, void *src, int damage);
static int ready = -1;

static int mobs_ready(void) {
    if (ready >= 0) return ready;
    *(void **)&create_mob = game_sym("_ZN10MobFactory9CreateMobEiR10TileSourceRK4Vec3P4Vec2");
    *(void **)&create_entity = game_sym("_ZN13EntityFactory12CreateEntityEiR10TileSource");
    *(void **)&add_entity = game_sym("_ZN5Level9addEntityESt10unique_ptrI6EntitySt14default_deleteIS1_EE");
    *(void **)&get_entity = game_sym("_ZN5Level9getEntityE14EntityUniqueIDb");
    *(void **)&move_to = game_sym("_ZN6Entity6moveToEfffff");
    *(void **)&unique_id = game_sym("_ZNK6Entity11getUniqueIDEv");
    *(void **)&entity_remove = game_sym("_ZN6Entity6removeEv");
    *(void **)&mob_hurt_fn = game_sym("_ZN3Mob4hurtER18EntityDamageSourcei");
    ready = unique_id && create_mob && create_entity && add_entity && get_entity && move_to && entity_remove && mob_hurt_fn;
    if (!ready) log_err("Plugins can't spawn mobs (the game file is missing what they need)");
    return ready;
}

/* animals and monsters (10 to 47) come from MobFactory, the rest (minecart 84, TNT 65, boat 90...) from EntityFactory */
static int full_type(int type);
static int is_mob_type(int type) { return full_type(type) != 0; }

/* the network id (what PocketMine calls NETWORK_ID): the game's type id is that plus its family bits */
int entity_type_of(void *e) { return e ? ((int (*)(void *))(*(void ***)e)[VT_ENTITY_TYPE_ID])(e) & 0xff : 0; }

/* the game's full type id for a network id (MobFactory::CreateMob wants it) */
static int full_type(int type) {
    static const short fam[48] = {
        [10] = 0x1700, [11] = 0x1700, [12] = 0x1700, [13] = 0x1700, [14] = 0x5700, [15] = 0x0700, [16] = 0x1700,
        [17] = 0x2700, [19] = 0x8100, [32] = 0xb00, [33] = 0xb00, [34] = 0xb00, [35] = 0xb00, [36] = 0xb00, [37] = 0xb00,
        [38] = 0xb00, [39] = 0xb00, [40] = 0xb00, [41] = 0xb00, [42] = 0xb00};
    return type >= 0 && type < 48 && fam[type] ? (fam[type] & 0xffff) | type : 0;
}
static int is_player(void *e) { return entity_type_of(e) == 63; }

/* a new entity of that network type in world w; its id, or 0 (no such type, or that spot isn't loaded) */
unsigned long long mob_spawn(int w, int type, float x, float y, float z, float yaw, float pitch) {
    void *level = world_level_at(w), *region = world_region(w), *e;
    vec3_t pos = {x, y, z};
    vec2_t rot = {yaw, pitch};
    uptr_t made;
    unsigned long long id;
    int tries;
    if (!mobs_ready() || !level || !region || type <= 0 || type == 63) return 0;
    if (!world_chunk_ready(w, (int)floorf(x), (int)floorf(z))) return 0;   /* that chunk isn't there yet (it is asked for) */
    made = is_mob_type(type) ? create_mob(full_type(type), region, &pos, &rot) : create_entity(type, region);
    if (!(e = made.p)) return 0;
    move_to(e, x, y, z, yaw, pitch);
    /* its id: the game counts up from where it started this run, so it can land on a creature loaded from the save */
    for (tries = 0; tries < 1000; tries++) {
        id = *unique_id(e);
        if (!get_entity(level, (unsigned)id, (unsigned)(id >> 32), 1)) break;
        memset((char *)e + ENTITY_UNIQUE_ID, 0xff, 8);   /* taken: ask again */
    }
    worlds_context(level);         /* that world's players are told */
    add_entity(level, &made);
    worlds_context(NULL);
    if (!get_entity(level, (unsigned)id, (unsigned)(id >> 32), 0)) return 0;   /* the game didn't take it (monsters on Peaceful) */
    return id;
}

void *mob_find(int w, unsigned long long id) {
    void *level = world_level_at(w), *e;
    if (!mobs_ready() || !level || !id) return NULL;
    e = get_entity(level, (unsigned)id, (unsigned)(id >> 32), 0);
    return e && !is_player(e) && !*((unsigned char *)e + ENTITY_REMOVED) ? e : NULL;
}

/* into another world, the game's way of saving it: saved (Entity::save, as into the world file), loaded there
   (EntityFactory::loadEntity: same kind, health, colour, owner, name...), the old one taken out.
   Its new id, or 0 (it stays where it was) */
unsigned long long mob_move_world(void *e, int w, float x, float y, float z, float yaw, float pitch) {
    static void (*tag_ctor)(void *tag), (*tag_dtor)(void *tag);
    static int (*save)(void *e, void *tag);
    static uptr_t (GAME_ABI *load)(const void *tag, void *region);
    void *level = world_level_at(w), *region = world_region(w), *moved;
    unsigned char tag[512] __attribute__((aligned(16)));
    uptr_t made;
    unsigned long long id;
    int tries, saved;
    if (!tag_ctor) {
        *(void **)&tag_ctor = game_sym("_ZN11CompoundTagC1Ev");
        *(void **)&tag_dtor = game_sym("_ZN11CompoundTagD1Ev");
        *(void **)&save = game_sym("_ZN6Entity4saveER11CompoundTag");
        *(void **)&load = game_sym("_ZN13EntityFactory10loadEntityEPK11CompoundTagR10TileSource");
    }
    if (!e || !mobs_ready() || !tag_ctor || !tag_dtor || !save || !load || !level || !region || is_player(e)) return 0;
    if (!world_chunk_ready(w, (int)floorf(x), (int)floorf(z))) return 0;   /* asked for: try again when it's there */
    memset(tag, 0, sizeof(tag));
    tag_ctor(tag);
    saved = save(e, tag);
    made.p = NULL;
    if (saved) made = load(tag, region);
    tag_dtor(tag);
    if (!(moved = made.p)) return 0;
    move_to(moved, x, y, z, yaw, pitch);
    for (tries = 0; tries < 1000; tries++) {   /* a free id in that world */
        id = *unique_id(moved);
        if (!get_entity(level, (unsigned)id, (unsigned)(id >> 32), 1)) break;
        memset((char *)moved + ENTITY_UNIQUE_ID, 0xff, 8);
    }
    worlds_context(level);
    add_entity(level, &made);
    worlds_context(NULL);
    if (!get_entity(level, (unsigned)id, (unsigned)(id >> 32), 0)) return 0;   /* not taken (a monster on Peaceful) */
    entity_remove(e);   /* the old one: gone without drops, its players told */
    return id;
}

int mob_health(void *e) { return e ? *(int *)((char *)e + MOB_HEALTH) : 0; }
void mob_set_health(void *e, int h) { if (e && is_mob_type(entity_type_of(e))) *(int *)((char *)e + MOB_HEALTH) = h < 0 ? 0 : h; }

void mob_move(void *e, float x, float y, float z, float yaw, float pitch) { if (e && mobs_ready()) move_to(e, x, y, z, yaw, pitch); }

/* gone without dying (Entity::close / despawn): the game takes it out and tells its players */
void mob_remove(void *e) { if (e && mobs_ready()) entity_remove(e); }

/* damage the game's way (a plugin's attack, cause as PocketMine's); a mob at 0 health dies with its drops */
int mob_hurt(void *e, int damage, int pm_cause) {
    struct { void **vt; int cause; } src;
    void **vt = (void **)game_sym("_ZTV18EntityDamageSource");
    if (!e || !vt || damage <= 0 || !mobs_ready()) return 0;
    if (!is_mob_type(entity_type_of(e))) { mob_remove(e); return 1; }   /* not alive: hurting it breaks it */
    src.vt = vt + 2;
    src.cause = pm_cause >= 0 && pm_cause <= 13 ? pm_cause + 1 : 0;
    return mob_hurt_fn(e, &src, damage);
}

/* "id type x y z yaw pitch health" per entity (not players), tab separated, into out */
int mobs_list(int w, char *out, size_t size) {
    void *level = world_level_at(w);
    void **node;
    size_t o = 0;
    int n = 0;
    out[0] = '\0';
    if (!level) return 0;
    for (node = *(void ***)((char *)level + LEVEL_ENTITIES); node; node = (void **)node[0]) {
        void *e = node[3];
        const float *pos;
        unsigned long long id;
        int type, wr;
        if (!e || *((unsigned char *)e + ENTITY_REMOVED) || (type = entity_type_of(e)) == 63) continue;
        memcpy(&id, (char *)node + 4, 8);
        pos = (const float *)((char *)e + ENTITY_POS);
        wr = snprintf(out + o, size - o, "%s%lld\t%d\t%.2f\t%.2f\t%.2f\t%.1f\t%.1f\t%d", o ? "\t" : "", (long long)id, type,
                      pos[0], pos[1] - *(float *)((char *)e + ENTITY_HEIGHT_OFF), pos[2], *(float *)((char *)e + ENTITY_YAW_OFF), *(float *)((char *)e + ENTITY_PITCH_OFF),
                      is_mob_type(type) ? mob_health(e) : 0);
        if (wr < 0 || (size_t)wr >= size - o) { out[o] = '\0'; break; }
        o += (size_t)wr;
        n++;
    }
    return n;
}
