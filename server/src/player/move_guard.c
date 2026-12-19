/*
    Movement, reach and mining checks.

    Mojang's 0.11.1 server puts players wherever their game says they are
    (MovePlayerPacket), lets them break, place and hit up to 12 blocks away,
    and takes any block break the moment the game reports it. Cheats that
    use this: speed, fly, teleport, walking through walls, long reach,
    instant mining.

    - Moves: a jump of more than 10 blocks in one message, more than 10
      blocks a second on foot (20 flying in Creative), floating in the air
      in Survival, or standing inside solid blocks puts the player back
      where they last were allowed to be.
    - Reach: break/place 7 blocks (Creative 12), hit 6 blocks (Creative 8).
    - Mining: a block must take as long as the game itself says it takes
      for that block and tool (with room for lag), counted from when the
      player started hitting it.
    Things the server moves players for (teleports, respawning, joining)
    give a short grace time. NC_GUARD_DEBUG=1 logs what is measured.
*/
#include "server.h"
#include <math.h>
#include "../plugin/plugins.h"

#define ENTITY_POS        0x18    /* x, y (eyes), z */
#define ENTITY_HEIGHT     0xa8    /* eyes above feet */
#define PLAYER_ABILITIES  0xc78   /* invulnerable, flying, mayfly, instabuild */
#define PLAYER_GUID       0xc88
#define MOVE_POS          0x18    /* MovePlayerPacket: x, y (eyes), z */
#define MOVE_ON_GROUND    0x31    /* "I'm on the ground": the game uses it for fall damage */
#define ACTION_POS        0x10    /* PlayerActionPacket: x, y, z, face, then the action at +0x20 */
#define ACTION_TYPE       0x20
#define ACTION_START_BREAK 0
#define ACTION_RESPAWN    7
#define INTERACT_ACTION   0xd     /* InteractPacket: 2 = attack */
#define INTERACT_TARGET   0x10
#define INTERACT_ATTACK   2
#define MAX_TRACKED       32

#define MAX_STEP          10.0f   /* blocks in one move message */
#define MAX_SPEED_WALK    8.0f    /* blocks a second, averaged over a second (walking is ~4.3) */
#define MAX_SPEED_FLY     20.0f
#define AIR_MS            2500    /* hanging in the air this long, not falling */
#define REACH_BLOCK       7.0f
#define REACH_BLOCK_CREATIVE 12.0f
#define REACH_HIT         6.0f
#define REACH_HIT_CREATIVE 8.0f
#define BREAK_SLACK       0.6f    /* a break may take this share of the real time (lag) */
#define GRACE_MS          3000
#define STRIKES_TO_KICK   10
#define STRIKE_MEMORY_MS  30000

typedef struct {
    void *p;
    unsigned char guid[12];
    float ok[3];            /* last allowed feet position */
    float ground[3];        /* last position standing on something */
    float win_start[3];
    long win_time;
    float win_dist;
    long air_since;
    float air_y;
    long grace_until;
    int break_pos[3];
    long break_time;
    long last_break;        /* holding the button: the next block starts when one breaks */
    long strike_time[STRIKES_TO_KICK];
    int nstrikes;
} track_t;

static track_t tracks[MAX_TRACKED];
typedef void (*handle_packet_t)(void *handler, void *guid, void *packet);
static hook_t hook_move, hook_action, hook_interact;

static int debug_on(void) { static int on = -1; if (on < 0) on = getenv("NC_GUARD_DEBUG") != NULL; return on; }
static int ability(void *p, int i) { return *((unsigned char *)p + PLAYER_ABILITIES + i) != 0; }
static int creative(void *p) { return ability(p, 3); }
static int may_fly(void *p) { return ability(p, 2); }

static void feet_of(void *p, float out[3]) {
    float *pos = (float *)((char *)p + ENTITY_POS);
    out[0] = pos[0]; out[1] = pos[1] - *(float *)((char *)p + ENTITY_HEIGHT); out[2] = pos[2];
}

static track_t *track_for(void *p) {
    int i, free_slot = -1;
    for (i = 0; i < MAX_TRACKED; i++) {
        if (tracks[i].p == p && !memcmp(tracks[i].guid, (char *)p + PLAYER_GUID, 12)) return &tracks[i];
        if (free_slot < 0 && (!tracks[i].p || player_from_guid(tracks[i].guid) != tracks[i].p)) free_slot = i;
    }
    if (free_slot < 0) return NULL;
    memset(&tracks[free_slot], 0, sizeof(track_t));
    tracks[free_slot].p = p;
    memcpy(tracks[free_slot].guid, (char *)p + PLAYER_GUID, 12);
    feet_of(p, tracks[free_slot].ok);
    memcpy(tracks[free_slot].ground, tracks[free_slot].ok, sizeof(float) * 3);
    tracks[free_slot].grace_until = mono_ms() + GRACE_MS;   /* just joined */
    return &tracks[free_slot];
}

/* the server itself moved them (teleport, respawn): don't judge the jump */
void move_guard_grace(void *p) {
    track_t *t = p ? track_for(p) : NULL;
    if (!t) return;
    t->grace_until = mono_ms() + GRACE_MS;
    t->air_since = 0;
    t->win_time = 0;
}

/* the server moved them (feet position): later moves count from there, as in
   PocketMine; else the first move after a teleport looks like the teleport itself */
void move_guard_teleported(void *p, float x, float y, float z) {
    track_t *t = p ? track_for(p) : NULL;
    if (!t) return;
    move_guard_grace(p);
    t->ok[0] = x; t->ok[1] = y; t->ok[2] = z;
    memcpy(t->ground, t->ok, sizeof(t->ok));
}

static void strike(track_t *t, const char *what) {
    long now = mono_ms();
    int k, recent = 0;
    log_warn("%s: %s", player_name(t->p), what);
    if (t->nstrikes < STRIKES_TO_KICK) t->strike_time[t->nstrikes++] = now;
    else { memmove(t->strike_time, t->strike_time + 1, sizeof(long) * (STRIKES_TO_KICK - 1)); t->strike_time[STRIKES_TO_KICK - 1] = now; }
    for (k = 0; k < t->nstrikes; k++) if (now - t->strike_time[k] < STRIKE_MEMORY_MS) recent++;
    if (recent >= STRIKES_TO_KICK) {
        log_warn("Kicked %s: moving or breaking in ways the game doesn't allow", player_name(t->p));
        player_kick(t->p, "Kicked: moving or breaking in ways the game doesn't allow");
        t->nstrikes = 0;
    }
}

/* blocks: 0 = nothing to stand on or be inside */
static int block(void *p, float x, float y, float z) {
    int data;
    return block_at(p, (int)floorf(x), (int)floorf(y), (int)floorf(z), &data);
}

/* anything under the feet (or a liquid, ladder, vine or cobweb around them) holds a player up */
static int held_up(void *p, const float f[3]) {
    static const float dx[] = {0, -0.3f, 0.3f, -0.3f, 0.3f}, dz[] = {0, -0.3f, -0.3f, 0.3f, 0.3f};
    int i, at;
    for (i = 0; i < 5; i++) {
        if (block(p, f[0] + dx[i], f[1] - 0.6f, f[2] + dz[i])) return 1;   /* fences stick up 1.5 */
        if (block(p, f[0] + dx[i], f[1] - 0.05f, f[2] + dz[i])) return 1;
    }
    for (i = 0; i < 2; i++) {
        at = block(p, f[0], f[1] + i, f[2]);
        if ((at >= 8 && at <= 11) || at == 30 || at == 65 || at == 106) return 1;
    }
    return 0;
}

/* full solid cubes only: being inside one means walking through walls */
static int solid_cube(int id) {
    static const unsigned char ids[] = {1,2,3,4,5,7,12,13,14,15,16,17,19,21,22,24,35,41,42,43,45,46,47,48,
                                        49,56,57,73,74,80,82,87,98,112,155,159,162,170,172,173,174,0};
    int i;
    for (i = 0; ids[i]; i++) if (ids[i] == id) return 1;
    return 0;
}

static void set_back(track_t *t, const float to[3], const char *why) {
    player_teleport(t->p, to[0], to[1], to[2]);
    t->grace_until = mono_ms() + 500;
    t->win_time = 0;
    t->air_since = 0;
    strike(t, why);
}

static void move_hook(void *handler, void *guid, void *packet) {
    void *p = player_from_guid(guid);
    if (debug_on()) { const float *m = (const float *)((char *)packet + MOVE_POS); log_line("[move] packet from %s: %.1f %.1f %.1f", p ? player_name(p) : "?", m[0], m[1], m[2]); }
    track_t *t = p ? track_for(p) : NULL;
    long now = mono_ms();
    static int (*riding)(void *);
    if (!riding) riding = (int (*)(void *))game_sym("_ZNK6Entity8isRidingEv");
    if (t && player_health(p) > 0 && !(riding && riding(p))) {   /* minecarts, pigs and boats move them */
        const float *m = (const float *)((char *)packet + MOVE_POS);
        float to[3], from[3], dx, dz, dy, step;
        memcpy(from, t->ok, sizeof(from));
        to[0] = m[0]; to[1] = m[1] - *(float *)((char *)p + ENTITY_HEIGHT); to[2] = m[2];
        dx = to[0] - t->ok[0]; dy = to[1] - t->ok[1]; dz = to[2] - t->ok[2];
        step = sqrtf(dx * dx + dz * dz);
        /* no-fall hack: the game always says "on the ground", so falls never hurt.
           The server decides from the blocks under them instead. */
        if (isfinite(to[0]) && isfinite(to[1]) && isfinite(to[2]) && !may_fly(p) && !props.allow_flight) {
            unsigned char *g = (unsigned char *)packet + MOVE_ON_GROUND, ours = (unsigned char)held_up(p, to);
            if (debug_on() && *g != ours) log_line("[move] %s says on ground %d, server says %d", player_name(p), *g, ours);
            *g = ours;
        }
        if (now < t->grace_until || !isfinite(to[0]) || !isfinite(to[1]) || !isfinite(to[2])) {
            if (!isfinite(to[0]) || !isfinite(to[1]) || !isfinite(to[2])) return;   /* NaN positions crash games */
            memcpy(t->ok, to, sizeof(to));
            memcpy(t->ground, to, sizeof(to));
        } else {
            if (step > MAX_STEP || dy > MAX_STEP) {
                if (debug_on()) log_line("[move] %s step %.1f up %.1f", player_name(p), step, dy);
                set_back(t, t->ok, "moved too far at once (teleport hack?)");
                return;
            }
            /* average speed over about a second */
            if (!t->win_time) { t->win_time = now; t->win_dist = 0; memcpy(t->win_start, t->ok, sizeof(to)); }
            t->win_dist += step;
            if (now - t->win_time >= 1000) {
                float speed = t->win_dist * 1000.0f / (float)(now - t->win_time);
                float limit = creative(p) || may_fly(p) || props.allow_flight ? MAX_SPEED_FLY : MAX_SPEED_WALK;
                if (debug_on()) log_line("[move] %s %.1f blocks/s", player_name(p), speed);
                t->win_time = 0;
                if (speed > limit) {
                    char why[96];
                    snprintf(why, sizeof(why), "moving %.1f blocks a second (speed hack?)", speed);
                    set_back(t, t->win_start, why);
                    return;
                }
            }
            /* inside solid blocks (feet and head) */
            if (solid_cube(block(p, to[0], to[1] + 0.1f, to[2])) && solid_cube(block(p, to[0], to[1] + 1.5f, to[2])) &&
                !(solid_cube(block(p, t->ok[0], t->ok[1] + 0.1f, t->ok[2])))) {
                set_back(t, t->ok, "walking through blocks (noclip hack?)");
                return;
            }
            /* floating in Survival (allow-flight=true lets them) */
            if (!may_fly(p) && !props.allow_flight) {
                if (held_up(p, to)) { t->air_since = 0; memcpy(t->ground, to, sizeof(to)); }
                else if (!t->air_since) { t->air_since = now; t->air_y = to[1]; }
                else if (to[1] < t->air_y - 1.0f) { t->air_since = now; t->air_y = to[1]; }   /* falling: fine */
                else if (now - t->air_since > AIR_MS) {
                    set_back(t, t->ground, "floating in the air (fly hack?)");
                    return;
                }
            }
            memcpy(t->ok, to, sizeof(to));
        }
        if (plugins_listen("move")) {   /* PocketMine's PlayerMoveEvent */
            const float *rot = (const float *)((char *)packet + 0x24);   /* pitch, yaw */
            char ev[200];
            snprintf(ev, sizeof(ev), "%.3f %.3f %.3f %.3f %.3f %.3f %.1f %.1f",
                     from[0], from[1], from[2], to[0], to[1], to[2], rot[1], rot[0]);
            if (!plugins_event("move", player_name(p), ev)) {   /* cancelled: back where they were */
                memcpy(t->ok, from, sizeof(from));
                player_teleport(p, from[0], from[1], from[2]);
                return;
            }
        }
    }
    hook_set(&hook_move, 0);
    ((handle_packet_t)hook_move.target)(handler, guid, packet);
    hook_set(&hook_move, 1);
}

static void action_hook(void *handler, void *guid, void *packet) {
    void *p = player_from_guid(guid);
    const int *a = (const int *)((char *)packet + ACTION_POS);
    int action = *(int *)((char *)packet + ACTION_TYPE);
    track_t *t = p ? track_for(p) : NULL;
    if (debug_on() && p) log_line("[action] %s %d at %d %d %d", player_name(p), action, a[0], a[1], a[2]);
    if (t && action == ACTION_START_BREAK) {
        char ev[64];
        t->break_pos[0] = a[0]; t->break_pos[1] = a[1]; t->break_pos[2] = a[2];
        t->break_time = mono_ms();
        snprintf(ev, sizeof(ev), "%d %d %d %d", a[0], a[1], a[2], a[3]);
        plugins_event("touch", player_name(p), ev);   /* PocketMine: LEFT_CLICK_BLOCK */
    }
    if (t && action == ACTION_RESPAWN) move_guard_grace(p);
    if (p && action == ACTION_RESPAWN) spawns_before_respawn(p);
    hook_set(&hook_action, 0);
    ((handle_packet_t)hook_action.target)(handler, guid, packet);
    hook_set(&hook_action, 1);
    if (p && action == ACTION_RESPAWN) spawns_after_respawn(p);   /* their own point + PlayerRespawnEvent */
}

static float eye_distance(void *p, float x, float y, float z) {
    float *e = (float *)((char *)p + ENTITY_POS);
    float dx = x - e[0], dy = y - e[1], dz = z - e[2];
    return sqrtf(dx * dx + dy * dy + dz * dz);
}

/* placing or using on a block: 1 = allowed */
int move_guard_reach(void *p, int x, int y, int z) {
    track_t *t = p ? track_for(p) : NULL;
    float d = eye_distance(p, x + 0.5f, y + 0.5f, z + 0.5f);
    if (!t || d <= (creative(p) ? REACH_BLOCK_CREATIVE : REACH_BLOCK)) return 1;
    {
        char why[80];
        snprintf(why, sizeof(why), "reached a block %.1f blocks away (reach hack?)", d);
        strike(t, why);
    }
    return 0;
}

/* breaking a block: 1 = allowed */
int move_guard_break(void *p, int x, int y, int z) {
    static float (*progress)(void *tile, void *player);
    static void **tiles;
    track_t *t = p ? track_for(p) : NULL;
    int data, id;
    if (!t) return 1;
    if (!move_guard_reach(p, x, y, z)) return 0;
    if (creative(p)) return 1;
    if (!progress) {
        progress = (float (*)(void *, void *))game_sym("_ZN4Tile18getDestroyProgressEP6Player");
        tiles = (void **)game_sym("_ZN4Tile5tilesE");
    }
    id = block_at(p, x, y, z, &data);
    if (progress && tiles && id > 0 && id < 256 && tiles[id]) {
        float per_tick = progress(tiles[id], p);
        long need_ms = per_tick >= 1.0f ? 0 : per_tick <= 0.0f ? -1 : (long)(ceilf(1.0f / per_tick) * 50.0f * BREAK_SLACK);
        long now = mono_ms(), started = 0, took;
        if (t->break_pos[0] == x && t->break_pos[1] == y && t->break_pos[2] == z && t->break_time) started = t->break_time;
        if (t->last_break > started) started = t->last_break;   /* kept holding after the last block */
        took = started ? now - started : 0;
        if (debug_on()) log_line("[break] %s block %d: needs %ld ms, took %ld ms", player_name(p), id, need_ms, took);
        if (need_ms < 0) { strike(t, "broke an unbreakable block"); return 0; }
        if (took + 150 < need_ms) {   /* 150 ms for lag */
            char why[96];
            snprintf(why, sizeof(why), "broke block %d in %ld ms, it takes %ld (fast-break hack?)", id, took, need_ms);
            strike(t, why);
            return 0;
        }
    }
    t->break_time = 0;
    t->last_break = mono_ms();
    return 1;
}

static void interact_hook(void *handler, void *guid, void *packet) {
    static void *(*get_entity)(void *level, unsigned int lo, unsigned int hi, int);
    void *p = player_from_guid(guid);
    unsigned char action = *((unsigned char *)packet + INTERACT_ACTION);
    if (debug_on() && p) log_line("[interact] %s action %d target %llu (plugins listening: %d)", player_name(p), action,
        ((unsigned long long)((const unsigned int *)((char *)packet + INTERACT_TARGET))[1] << 32) | ((const unsigned int *)((char *)packet + INTERACT_TARGET))[0], pm_listens("packet"));
    if (p && plugins_listen("packet")) {   /* DataPacketReceiveEvent (InteractPacket): NPC plugins */
        const unsigned int *id = (const unsigned int *)((char *)packet + INTERACT_TARGET);
        char ev[80];
        snprintf(ev, sizeof(ev), "interact %d %lld", action, (long long) (((unsigned long long)id[1] << 32) | id[0]));
        if (!plugins_event("packet", player_name(p), ev)) return;
    }
    if (p && action == INTERACT_ATTACK && gamemode_special(p) == 3) return;   /* spectators */
    if (p && action == INTERACT_ATTACK) {
        const unsigned int *id = (const unsigned int *)((char *)packet + INTERACT_TARGET);
        void *target;
        if (!get_entity) get_entity = (void *(*)(void *, unsigned int, unsigned int, int))game_sym("_ZN5Level9getEntityE14EntityUniqueIDb");
        target = get_entity && world_level() ? get_entity(world_level(), id[0], id[1], 0) : NULL;
        if (target) {
            float *e = (float *)((char *)target + ENTITY_POS);
            float d = eye_distance(p, e[0], e[1], e[2]);
            track_t *t = track_for(p);
            if (t && d > (creative(p) ? REACH_HIT_CREATIVE : REACH_HIT)) {
                char why[80];
                snprintf(why, sizeof(why), "hit something %.1f blocks away (reach hack?)", d);
                strike(t, why);
                return;
            }
        }
    }
    hook_set(&hook_interact, 0);
    ((handle_packet_t)hook_interact.target)(handler, guid, packet);
    hook_set(&hook_interact, 1);
}

void move_guard_install(void) {
    if (!hook_install(&hook_move, game_sym("_ZN20ServerNetworkHandler6handleERKN6RakNet10RakNetGUIDEP16MovePlayerPacket"), (void *)move_hook) ||
        !hook_install(&hook_action, game_sym("_ZN20ServerNetworkHandler6handleERKN6RakNet10RakNetGUIDEP18PlayerActionPacket"), (void *)action_hook) ||
        !hook_install(&hook_interact, game_sym("_ZN20ServerNetworkHandler6handleERKN6RakNet10RakNetGUIDEP14InteractPacket"), (void *)interact_hook))
        log_err("Some movement/reach checks are off (handler not found)");
}
