/* More than one world at a time.

   Each world is the game's own ServerLevel (engine/game.c loads it with ServerInstance::loadLevel), but there is
   one network: the main world's ServerNetworkHandler. The handler looks players up in "its" level (+0xc) and the
   game sends to everyone with RakNetPacketSender::send / sendBroadcast. So here:

   - a packet from a player: getPlayer(guid) searches every world, and the handler is pointed at the level that
     player is in while the packet is handled (put back after the network events);
   - "send to everyone" goes to the players of the world it happened in (the context: the world being ticked, or
     the world of the player whose packet is being handled). Chat goes to all. The game's batch of block changes
     and entity moves is sent out at every world switch, so each batch is one world's;
   - moving a player: the game's own steps. Level::removeEntity (others there see them go), out of the old
     level's player set, Player::destroyRegion, the player's level = the new one, Player::prepareRegion with the
     new level's chunks (the new world streams in), Level::addPlayer (others there see them come). Their game is
     told to forget the old world's players and mobs, and is shown the new world's players.

   Nothing here changes how a world plays: each is ticked by the game's own code. */
#include "server.h"
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <strings.h>

#define HANDLER_LEVEL      0x0c    /* ServerNetworkHandler: the Level* it serves */
#define HANDLER_LISTENER   0x04    /* its LevelListener part (what Level::addListener gets) */
#define ENTITY_LEVEL       0x38    /* Entity: Level* */
#define PLAYER_GUID_OFF    0xc88
#define LEVEL_ID_COUNTER   0xaac   /* Level::getNewUniqueID: 64-bit counter */
#define LEVEL_ENTITY_MAP   0x1c    /* unordered_map<EntityUniqueID, Entity*>: first node; node {next, id(8), ...} */
#define LEVEL_PLAYER_SET   0x3c    /* unordered_set<Player*>: buckets, count, first node, size */
#define LEVEL_LISTENERS    0xab4   /* vector<LevelListener*> begin, end */
#define VT_ADD_PLAYER      (0x34 / 4)
#define VT_REMOVE_ENTITY   (0x5c / 4)   /* Level::removeEntity(Entity&) */
#define TEXT_PACKET_ID     0x04    /* game ids (wire id - 0x81) */

static void *(*get_player_orig)(void *handler, void *guid);
static void (*run_events_orig)(void *raknet, void *callback);
static void (*send_all_orig)(void *sender, void *packet);
static void (*send_except_orig)(void *sender, void *guid, void *packet);
static void (*send_to)(void *sender, void *guid, void *packet);
static void (*disconnect_orig)(void *handler, void *guid, void *reason);
static void (*destroy_region)(void *player);
static void (*prepare_region)(void *player, void *chunk_source);
static void *(*level_chunk_source)(void *level);
static void (*add_listener)(void *level, void *listener);
static void (*op_delete)(void *p);

static void *mover;        /* the player changing worlds: not told about themselves leaving or arriving */
static void *context;      /* the level whose players get "send to everyone"; NULL = the main world */
static int in_events;

static void *main_level(void) { return world_level(); }
static void *handler(void) { return world_handler(); }
static void set_handler_level(void *level) { if (handler()) *(void **)((char *)handler() + HANDLER_LEVEL) = level ? level : main_level(); }

/* The game collects block changes and entity moves in the handler and sends them as one batch to everyone
   (ServerNetworkHandler::sendAndClearBatchedPackets). Sent out whenever the world being worked on changes, each
   batch holds one world's changes and goes to that world's players. */
static void (*flush_batch)(void *handler);
static void switch_to(void *level) {
    if (level == main_level()) level = NULL;
    if (level == context) return;
    if (flush_batch && handler() && world_count() > 1) flush_batch(handler());
    context = level;
}
void worlds_context(void *level) { switch_to(level); }

int player_world(void *p) {
    int i = p ? world_index_of_level(*(void **)((char *)p + ENTITY_LEVEL)) : -1;
    return i < 0 ? 0 : i;
}

/* ---- finding players ---- */
static void *find_player(void *guid, void **level_out) {
    void *saved = handler() ? *(void **)((char *)handler() + HANDLER_LEVEL) : NULL;
    int i;
    for (i = 0; i < world_count(); i++) {
        void *level = world_level_at(i), *p;
        if (!level) continue;
        *(void **)((char *)handler() + HANDLER_LEVEL) = level;
        if ((p = get_player_orig(handler(), guid))) {
            *(void **)((char *)handler() + HANDLER_LEVEL) = saved;
            if (level_out) *level_out = level;
            return p;
        }
    }
    *(void **)((char *)handler() + HANDLER_LEVEL) = saved;
    return NULL;
}

static void *get_player_hook(void *h, void *guid) {
    void *level = NULL, *p;
    if (world_count() <= 1 || h != handler()) return get_player_orig(h, guid);
    p = find_player(guid, &level);
    if (in_events) {   /* while their packet is handled, the handler serves their world */
        switch_to(p ? level : NULL);
        set_handler_level(p ? level : NULL);
    }
    return p;
}

static void run_events_hook(void *raknet, void *callback) {
    in_events = 1;
    run_events_orig(raknet, callback);
    in_events = 0;
    if (world_count() > 1) { switch_to(NULL); set_handler_level(NULL); }
}

void worlds_events_done(void) { switch_to(NULL); set_handler_level(NULL); }

/* ---- send to everyone (in the world it happened in) ---- */
typedef struct { void *sender, *packet, *except; } fan_t;
static void fan_cb(void *p, void *ctx) {
    fan_t *f = ctx;
    void *guid = (char *)p + PLAYER_GUID_OFF;
    if (p == mover) return;
    if (f->except && !memcmp(guid, f->except, 8)) return;
    send_to(f->sender, guid, f->packet);
}
static int for_everyone(void *packet) {
    int id = ((int (*)(void *))(*(void ***)packet)[2])(packet);
    return id == TEXT_PACKET_ID;
}
static void send_all_hook(void *sender, void *packet) {
    fan_t f = {sender, packet, NULL};
    if (world_count() <= 1 || for_everyone(packet)) { send_all_orig(sender, packet); return; }
    players_in_level(context ? context : main_level(), fan_cb, &f);
}
static void send_except_hook(void *sender, void *guid, void *packet) {
    fan_t f = {sender, packet, guid};
    if (world_count() <= 1 || for_everyone(packet)) { send_except_orig(sender, guid, packet); return; }
    players_in_level(context ? context : main_level(), fan_cb, &f);
}

/* ---- the level's player set (std::unordered_set<Player*>) ---- */
typedef struct pnode { struct pnode *next; void *p; } pnode_t;
static void set_erase(void *level, void *p) {
    pnode_t **buckets = *(pnode_t ***)((char *)level + LEVEL_PLAYER_SET);
    unsigned n_b = *(unsigned *)((char *)level + LEVEL_PLAYER_SET + 4);
    pnode_t *bb = (pnode_t *)((char *)level + LEVEL_PLAYER_SET + 8);   /* before-begin: its next is the first node */
    unsigned *count = (unsigned *)((char *)level + LEVEL_PLAYER_SET + 12);
    unsigned bkt, nb;
    pnode_t *prev, *n;
    if (!n_b) return;
    bkt = (unsigned)(size_t)p % n_b;
    prev = buckets[bkt];
    if (!prev) return;
    for (n = prev->next; n && (unsigned)(size_t)n->p % n_b == bkt; prev = n, n = n->next)
        if (n->p == p) break;
    if (!n || n->p != p) return;
    if (prev == buckets[bkt]) {
        pnode_t *next = n->next;
        nb = next ? (unsigned)(size_t)next->p % n_b : 0;
        if (!next || nb != bkt) {
            if (next) buckets[nb] = buckets[bkt];
            if (buckets[bkt] == bb) bb->next = next;
            buckets[bkt] = NULL;
        }
    } else if (n->next) {
        nb = (unsigned)(size_t)n->next->p % n_b;
        if (nb != bkt) buckets[nb] = prev;
    }
    prev->next = n->next;
    op_delete(n);
    (*count)--;
}

/* run fn with the level's listeners (the network) not told */
static void quietly(void *level, void (*fn)(void *level, void *p), void *p) {
    void **begin = (void **)((char *)level + LEVEL_LISTENERS), *end = begin[1];
    begin[1] = begin[0];
    fn(level, p);
    begin[1] = end;
}
static void add_player(void *level, void *p) { ((void (*)(void *, void *))(*(void ***)level)[VT_ADD_PLAYER])(level, p); }
static void remove_entity(void *level, void *p) { ((void (*)(void *, void *))(*(void ***)level)[VT_REMOVE_ENTITY])(level, p); }

/* ---- telling a game to forget a world ---- */
static void put_long(unsigned char *b, unsigned long long v) { int i; for (i = 0; i < 8; i++) b[i] = (unsigned char)(v >> (56 - 8 * i)); }
typedef struct { void *viewer; } forget_t;
static void forget_player_cb(void *q, void *ctx) {
    forget_t *f = ctx;
    unsigned char b[17];
    if (q == f->viewer) return;
    b[0] = 0x89;   /* RemovePlayerPacket: entity id, client id */
    put_long(b + 1, player_entity_id(q));
    put_long(b + 9, player_entity_id(q));
    player_send_raw(f->viewer, b, 17);
}
static void forget_world(void *viewer, void *level) {
    forget_t f = {viewer};
    void **node;
    players_in_level(level, forget_player_cb, &f);
    for (node = *(void ***)((char *)level + LEVEL_ENTITY_MAP); node; node = (void **)node[0]) {
        unsigned char b[9];
        unsigned long long id;
        memcpy(&id, (char *)node + 4, 8);
        b[0] = 0x8b;   /* RemoveEntityPacket */
        put_long(b + 1, id);
        player_send_raw(viewer, b, 9);
    }
}
static void show_cb(void *q, void *ctx) { if (q != ctx) player_show_to(ctx, q); }

/* the move itself; quiet = they are leaving the server (no one is told) */
static void move_now(void *p, int world, float x, float y, float z, int quiet) {
    void *from = *(void **)((char *)p + ENTITY_LEVEL), *to = world_level_at(world);
    void *saved = context;
    if (!to || !from) return;
    if (from == to) { if (!quiet) player_teleport(p, x, y, z); return; }
    switch_to(from);
    mover = p;
    if (quiet) quietly(from, remove_entity, p); else remove_entity(from, p);   /* others there see them go */
    mover = NULL;
    set_erase(from, p);
    if (!quiet) forget_world(p, from);
    destroy_region(p);
    *(void **)((char *)p + ENTITY_LEVEL) = to;
    player_teleport(p, x, y, z);                   /* where they will be: the new region streams in around it */
    prepare_region(p, level_chunk_source(to));
    switch_to(to);
    mover = p;
    if (quiet) quietly(to, add_player, p); else add_player(to, p);   /* others there see them come */
    mover = NULL;
    if (!quiet) {
        unsigned char b[6];
        int t = ((int (*)(void *))game_sym("_ZNK5Level7getTimeEv"))(to);
        players_in_level(to, show_cb, p);
        b[0] = 0x86;   /* SetTimePacket: that world's time */
        b[1] = (unsigned char)(t >> 24); b[2] = (unsigned char)(t >> 16); b[3] = (unsigned char)(t >> 8); b[4] = (unsigned char)t;
        b[5] = world_time_stopped(world) ? 0x00 : 0x80;   /* its clock runs, or is stopped */
        player_send_raw(p, b, 6);
    }
    spawns_entered(p);   /* the game's respawn point: theirs if it is in this world, else this world's spawn */
    switch_to(saved);
}

/* Arriving at a placeholder height (an empty world doesn't know its ground yet): held up there until their
   chunks have streamed in, then put on the ground, as PocketMine's getSafeSpawn does. */
#define PLAYER_REGION_OFF 0x30
/* ground: the height last seen, same: ticks it stayed that way, landed: ticks since they were put down */
typedef struct { void *p; int x, z, ticks, ground, same, landed; } landing_t;
static landing_t landings[32];
static int n_landings;
static int ground_y(void *p, int x, int z) {
    void *region = *(void **)((char *)p + PLAYER_REGION_OFF);
    int y, d;
    for (y = 126; y > 0; y--) if (region_block(region, x, y, z, &d) != 0) return y + 1;
    return -1;   /* not streamed in yet */
}
static void land_later(void *p, float x, float z) {
    int i;
    for (i = 0; i < n_landings; i++) if (landings[i].p == p) break;
    if (i == n_landings) { if (n_landings >= 32) return; n_landings++; }
    landings[i].p = p; landings[i].x = (int)(x < 0 ? x - 1 : x); landings[i].z = (int)(z < 0 ? z - 1 : z); landings[i].ticks = 0; landings[i].ground = -1; landings[i].same = 0; landings[i].landed = -1;
}
/* a plugin's teleport to the top of the world (y 127+, "from the top" as the game does for spawns): put down on the ground */
void player_land_later(void *p, float x, float z) { land_later(p, x, z); }

/* moves wait for the end of the tick: the game may be walking a level's players when a plugin asks */
typedef struct { void *p; int world; float x, y, z; } move_t;
static move_t moves[64];
static int n_moves;
typedef struct { void *want; int found; } online_t;
static void online_cb(void *p, void *ctx) { if (p == ((online_t *)ctx)->want) ((online_t *)ctx)->found = 1; }

int player_move_world(void *p, int world, float x, float y, float z) {
    if (!p || !world_level_at(world)) return 0;
    if (world_level_at(world) == *(void **)((char *)p + ENTITY_LEVEL)) return player_teleport(p, x, y, z);
    if (n_moves >= 64) return 0;
    moves[n_moves].p = p; moves[n_moves].world = world;
    moves[n_moves].x = x; moves[n_moves].y = y; moves[n_moves].z = z;
    n_moves++;
    return 1;
}

/* moves happen at the end of the tick */
static void flush_moves(void) {
    int i;
    for (i = 0; i < n_moves; i++) {
        move_t *m = &moves[i];
        online_t o = {m->p, 0};
        players_each(online_cb, &o);
        if (!o.found) { moves[i--] = moves[--n_moves]; continue; }
        move_now(m->p, m->world, m->x, m->y, m->z, 0);
        if (m->y >= 127) land_later(m->p, m->x, m->z);
        moves[i--] = moves[--n_moves];
    }
}

/* A new world's terrain comes in over several ticks: the first column the game has may still get blocks on
   top. So they stay up at 127 until the ground height has not changed for a second, and for a few seconds after
   they are put down, blocks that appear where they stand lift them out again. */
#define LAND_STEADY 20
#define LAND_WATCH 100
static int solid_at(void *p, int x, int y, int z) {
    int d;
    return region_block(*(void **)((char *)p + PLAYER_REGION_OFF), x, y, z, &d) != 0;
}
static void check_landings(void) {
    int i;
    for (i = 0; i < n_landings; i++) {
        landing_t *l = &landings[i];
        online_t o = {l->p, 0};
        int y;
        players_each(online_cb, &o);
        if (!o.found) { landings[i--] = landings[--n_landings]; continue; }
        y = ground_y(l->p, l->x, l->z);
        if (l->landed >= 0) {   /* down already: watch where they stand */
            float pos[3];
            player_feet(l->p, pos);
            if (y > 0 && y > pos[1] && (solid_at(l->p, (int)floorf(pos[0]), (int)floorf(pos[1]), (int)floorf(pos[2])) ||
                                     solid_at(l->p, (int)floorf(pos[0]), (int)floorf(pos[1]) + 1, (int)floorf(pos[2]))) &&
                fabsf(pos[0] - (l->x + 0.5f)) < 1.0f && fabsf(pos[2] - (l->z + 0.5f)) < 1.0f)
                player_teleport(l->p, l->x + 0.5f, (float)y, l->z + 0.5f);
            if (++l->landed >= LAND_WATCH) landings[i--] = landings[--n_landings];
            continue;
        }
        if (y > 0 && y == l->ground) l->same++; else { l->ground = y; l->same = 0; }
        if (y > 0 && l->same >= LAND_STEADY) {
            player_teleport(l->p, l->x + 0.5f, (float)y, l->z + 0.5f);
            l->landed = 0;
            continue;
        }
        if (++l->ticks >= 400) { landings[i--] = landings[--n_landings]; continue; }   /* 20 s: give up */
        if (l->ticks % 5 == 0) player_teleport(l->p, l->x + 0.5f, 127.0f, l->z + 0.5f);   /* up there, not falling */
    }
}

/* leaving from another world: back to the main world's spawn first, so they are saved with the main world's
   players (and come back there), as the game's disconnect only looks in the main world */
static void disconnect_hook(void *h, void *guid, void *reason) {
    void *level = NULL, *p = world_count() > 1 && h == handler() ? find_player(guid, &level) : NULL;
    if (p && level != main_level()) {
        int sp[3];
        world_spawn(sp);
        move_now(p, 0, sp[0] + 0.5f, (float)sp[1], sp[2] + 0.5f, 1);
    }
    set_handler_level(NULL);
    disconnect_orig(h, guid, reason);
}

/* One entity-id count for every world (Level::getNewUniqueID is per level): a player who changes worlds must
   never meet a mob with their own id, or their game takes the mob for themselves. Each level's own counter is
   kept up to date too, so what it saves stays right. */
typedef struct { unsigned lo, hi; } unique_id_t;
static unsigned long long next_unique_id;
static unique_id_t new_unique_id(void *level) {
    unsigned long long *mine = (unsigned long long *)((char *)level + LEVEL_ID_COUNTER);
    unique_id_t r;
    if (*mine > next_unique_id) next_unique_id = *mine;
    *mine = ++next_unique_id;
    r.lo = (unsigned)next_unique_id;
    r.hi = (unsigned)(next_unique_id >> 32);
    return r;
}
static hook_t hook_unique_id;

/* Level+0x58: the PacketSender a level's players get their own packets through (chunks, in Player::tickWorld).
   A world loaded later has the sender of its own network instance, which nobody is connected to; it must
   use the main world's, the one the players' games talk to. */
#define LEVEL_PACKET_SENDER 0x58
void worlds_attach(void *level, int index) {
    void *main = main_level();
    (void)index;
    if (main && main != level) {
        *(void **)((char *)level + LEVEL_PACKET_SENDER) = *(void **)((char *)main + LEVEL_PACKET_SENDER);
    }
    if (handler()) add_listener(level, (char *)handler() + HANDLER_LISTENER);
}

void worlds_tick_end(void) { flush_moves(); check_landings(); }

void worlds_install(void) {
    *(void **)&destroy_region = game_sym("_ZN6Player13destroyRegionEv");
    *(void **)&prepare_region = game_sym("_ZN6Player13prepareRegionER11ChunkSource");
    *(void **)&level_chunk_source = game_sym("_ZNK5Level14getChunkSourceEv");
    *(void **)&add_listener = game_sym("_ZN5Level11addListenerEP13LevelListener");
    *(void **)&op_delete = game_sym("_ZdlPv");
    *(void **)&flush_batch = game_sym("_ZN20ServerNetworkHandler26sendAndClearBatchedPacketsEv");
    *(void **)&send_to = game_sym("_ZN18RakNetPacketSender4sendERKN6RakNet10RakNetGUIDERK6Packet");
    if (!destroy_region || !prepare_region || !level_chunk_source || !add_listener || !op_delete || !send_to) {
        log_err("More worlds won't work: the game file is missing what they need");
        return;
    }
    *(void **)&get_player_orig = hook_install_stub(game_sym("_ZN20ServerNetworkHandler9getPlayerERKN6RakNet10RakNetGUIDE"), (void *)get_player_hook);
    *(void **)&run_events_orig = hook_install_stub(game_sym("_ZN14RakNetInstance9runEventsEP16NetEventCallback"), (void *)run_events_hook);
    *(void **)&send_all_orig = hook_install_stub(game_sym("_ZN18RakNetPacketSender4sendERK6Packet"), (void *)send_all_hook);
    *(void **)&send_except_orig = hook_install_stub(game_sym("_ZN18RakNetPacketSender13sendBroadcastERKN6RakNet10RakNetGUIDERK6Packet"), (void *)send_except_hook);
    *(void **)&disconnect_orig = hook_install_stub(game_sym("_ZN20ServerNetworkHandler12onDisconnectERKN6RakNet10RakNetGUIDERKSs"), (void *)disconnect_hook);
    if (!hook_install(&hook_unique_id, game_sym("_ZN5Level14getNewUniqueIDEv"), (void *)new_unique_id))
        log_err("More worlds: could not share entity ids between worlds");
    if (!get_player_orig || !run_events_orig || !send_all_orig || !send_except_orig || !disconnect_orig)
        log_err("More worlds won't work: could not hook the network");
}
