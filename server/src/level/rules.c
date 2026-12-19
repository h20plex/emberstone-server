/* World rules from server.properties: difficulty, natural mob spawning, pvp. */
#include "server.h"
#include "plugins.h"
#include <ninecraft/android/android_string.h>

/* ---- spawn-mobs / spawn-animals ----
   Natural spawning asks MobFactory::popCapAllows(player, what, ...) before
   each group. Entity type ids carry their family in the high byte: the 0x800
   bit means monster (zombie 0xb20, creeper 0xb21, ...). Spawn eggs and
   spawners don't ask, so they keep working. */
typedef struct { int unknown; int entity_type; } mob_spawner_data_t;
typedef int (*pop_cap_allows_t)(void *factory, void *player, const mob_spawner_data_t *what, int surface);

static hook_t hook_pop_cap;
static pop_cap_allows_t pop_cap_allows;

static int pop_cap_hook(void *factory, void *player, const mob_spawner_data_t *what, int surface) {
    int monster = (what->entity_type & 0x800) != 0;
    int allowed;
    if (monster ? !props.spawn_mobs : !props.spawn_animals) return 0;
    hook_set(&hook_pop_cap, 0);
    allowed = pop_cap_allows(factory, player, what, surface);
    hook_set(&hook_pop_cap, 1);
    return allowed;
}

/* ---- pvp ----
   Player::hurt(source, damage). An EntityDamageSource's vtable slot 3 says
   "hit by an entity" (attacker at +8), slot 2 says "hit by something an
   entity shot or threw" (the shooter at +0xc). */
#define ENTITY_TYPE_PLAYER   0x13f
#define VT_ENTITY_TYPE_ID    77
#define DS_IS_CHILD_SOURCE   2
#define DS_IS_ENTITY_SOURCE  3

typedef int (*player_hurt_t)(void *victim, void *source, int damage);
static hook_t hook_player_hurt;
static player_hurt_t player_hurt;

static void *damage_attacker(void *source) {
    void **vt = *(void ***)source;
    if (((int (*)(void *))vt[DS_IS_CHILD_SOURCE])(source) & 0xff) return *(void **)((char *)source + 0xc);
    if (((int (*)(void *))vt[DS_IS_ENTITY_SOURCE])(source) & 0xff) return *(void **)((char *)source + 0x8);
    return NULL;
}

static int is_player_entity(void *e) {
    return e && ((int (*)(void *))(*(void ***)e)[VT_ENTITY_TYPE_ID])(e) == ENTITY_TYPE_PLAYER;
}

/* the game's damage cause (EntityDamageSource +4: 5 = fall, ...) as
   PocketMine numbers it: one lower, 0 contact .. 13 magic; else 14 custom */
#define DS_CAUSE 4
static int pm_cause(void *source) {
    int c = source ? *(int *)((char *)source + DS_CAUSE) : 0;
    return c >= 1 && c <= 14 ? c - 1 : 14;
}

/* Player::die: PocketMine's PlayerDeathEvent ("cause killer"); a plugin
   that empties the drops ("nodrops") means the inventory is not dropped */
typedef void (*player_die_t)(void *player, void *source);
static hook_t hook_player_die;

/* Death messages: the game builds them with <source>::getDeathMessage(name, entity) (four kinds of source).
   A plugin's PlayerDeathEvent::setDeathMessage() is put in their place while that player's death runs. */
/* what getDeathMessage returns (through memory): the message key ("death.attack.fall") and its parameters
   (std::vector<std::string>: the names). The client translates the key; a key it doesn't know is shown as it is. */
typedef struct { char *key; void *params_begin, *params_end, *params_cap; } gstr_t;
typedef gstr_t (*death_msg_t)(void *source, void *name, void *entity);
static death_msg_t death_msg_orig[4];
static char death_msg[256];
static int death_msg_on;   /* 1 = replace with death_msg ("" = no message) */

static gstr_t death_msg_any(int k, void *source, void *name, void *entity) {
    gstr_t r = death_msg_orig[k](source, name, entity);
    if (death_msg_on) android_string_equ((android_string_t *)&r.key, death_msg[0] ? death_msg : " ");
    return r;
}
static gstr_t death_msg_0(void *s, void *n, void *e) { return death_msg_any(0, s, n, e); }
static gstr_t death_msg_1(void *s, void *n, void *e) { return death_msg_any(1, s, n, e); }
static gstr_t death_msg_2(void *s, void *n, void *e) { return death_msg_any(2, s, n, e); }
static gstr_t death_msg_3(void *s, void *n, void *e) { return death_msg_any(3, s, n, e); }

static void player_die_hook(void *p, void *source) {
    /* plugins answer "<drops: 0 normal, 1 none, 2 keep them><message changed 0/1><message>" */
    char ev[96], out[300];
    int keep = 0;
    void *killer = source ? damage_attacker(source) : NULL;
    snprintf(ev, sizeof(ev), "%d %s", pm_cause(source), killer && killer != p && is_player_entity(killer) ? player_name(killer) : "");
    death_msg_on = 0;
    if (plugins_event_ex("death", player_name(p), ev, out, sizeof(out)) == 2 && strlen(out) >= 2) {
        if (out[0] == '1') player_inventory_clear(p);
        if (out[0] == '2') { keep = 1; player_inventory_keep(p); player_inventory_clear(p); }
        if (out[1] == '1') { snprintf(death_msg, sizeof(death_msg), "%s", out + 2); death_msg_on = 1; }
    }
    hook_set(&hook_player_die, 0);
    ((player_die_t)hook_player_die.target)(p, source);
    hook_set(&hook_player_die, 1);
    death_msg_on = 0;
    if (keep) player_inventory_give_back(p);
}

static int plugin_hurting;   /* the damage comes from a plugin's attack(): it already fired the event */

static int player_hurt_hook(void *victim, void *source, int damage) {
    int r;
    if (!plugin_hurting) {
        void *attacker = source ? damage_attacker(source) : NULL;
        char ev[96], out[32];
        int r2;
        if (!props.pvp && attacker && attacker != victim && is_player_entity(attacker)) return 0;   /* no player-vs-player damage */
        /* plugins: "damage cause attacker-name-or-empty" ; may cancel or change the damage */
        snprintf(ev, sizeof(ev), "%d %d %s", damage, pm_cause(source), attacker && attacker != victim && is_player_entity(attacker) ? player_name(attacker) : "");
        r2 = plugins_event_ex("damage", player_name(victim), ev, out, sizeof(out));
        if (!r2) return 0;
        if (r2 == 2) { damage = atoi(out); if (damage <= 0) return 0; }
    }
    hook_set(&hook_player_hurt, 0);
    r = player_hurt(victim, source, damage);
    hook_set(&hook_player_hurt, 1);
    return r;
}

/* Entity::attack() from a plugin: the game's own Player::hurt with a plain damage source of that cause
   (armor, the red flash, the sound and death all stay the game's). pm_cause is PocketMine's number. */
int player_hurt_by_plugin(void *p, int damage, int pm_cause_id) {
    struct { void **vt; int cause; } src;   /* EntityDamageSource: vtable + cause, as the game builds it (lavaHurt) */
    void **vt = (void **)game_sym("_ZTV18EntityDamageSource");
    int r;
    if (!p || !vt || damage <= 0) return 0;
    src.vt = vt + 2;
    src.cause = pm_cause_id >= 0 && pm_cause_id <= 13 ? pm_cause_id + 1 : 0;
    plugin_hurting = 1;
    r = player_hurt_hook(p, &src, damage);
    plugin_hurting = 0;
    return r;
}

void rules_install(void) {
    player_hurt = (player_hurt_t)game_sym("_ZN6Player4hurtER18EntityDamageSourcei");
    if (!player_hurt || !hook_install(&hook_player_hurt, (void *)player_hurt, (void *)player_hurt_hook))
        log_warn("Could not hook player damage: pvp=false won't work");
    if (!hook_install(&hook_player_die, game_sym("_ZN6Player3dieER18EntityDamageSource"), (void *)player_die_hook))
        log_warn("Could not hook player deaths: plugins won't hear about them");
    {
        static const char *names[4] = {"_ZN18EntityDamageSource15getDeathMessageESsP6Entity", "_ZN24EntityDamageByTileSource15getDeathMessageESsP6Entity",
                                       "_ZN26EntityDamageByEntitySource15getDeathMessageESsP6Entity", "_ZN31EntityDamageByChildEntitySource15getDeathMessageESsP6Entity"};
        static void *fns[4] = {(void *)death_msg_0, (void *)death_msg_1, (void *)death_msg_2, (void *)death_msg_3};
        int i;
        for (i = 0; i < 4; i++)
            if (!(*(void **)&death_msg_orig[i] = hook_install_stub(game_sym(names[i]), fns[i])))
                log_warn("Could not hook death messages: plugins can't change them");
    }

    pop_cap_allows = (pop_cap_allows_t)game_sym("_ZNK10MobFactory12popCapAllowsER6PlayerRK14MobSpawnerDatab");
    if (!pop_cap_allows || !hook_install(&hook_pop_cap, (void *)pop_cap_allows, (void *)pop_cap_hook))
        log_warn("Could not hook mob spawning: spawn-mobs/spawn-animals won't work");
}

/* ---- difficulty ----
   ServerLevel::setDifficulty stores it and tells every player; peaceful
   also clears monsters. */
void rules_set_difficulty(int d) {
    void (*set_difficulty)(void *level, int d) =
        (void (*)(void *, int))game_sym("_ZN11ServerLevel13setDifficultyEi");
    props.difficulty = d;
    if (set_difficulty && world_level()) set_difficulty(world_level(), d);
}

void rules_world_ready(void) {
    rules_set_difficulty(props.difficulty);
    log_line("Difficulty %s; monsters %s, animals %s spawn by themselves.", difficulty_name(props.difficulty),
             props.spawn_mobs ? "do" : "don't", props.spawn_animals ? "do" : "don't");
    protect_describe();
}

/* ---- mobs: what lives in the loaded part of the world ---- */
typedef struct { int monsters, animals, water, items, players, other; } mob_count_t;

static void count_one(void *e, int type, void *ctx) {
    mob_count_t *c = ctx;
    (void)e;
    if (type == ENTITY_TYPE_PLAYER) c->players++;
    else if (type == 64) c->items++;              /* dropped item */
    else if (type & 0x800) c->monsters++;
    else if (type & 0x2000) c->water++;
    else if (type & 0x1000 || (type & 0x100)) c->animals++;   /* animals, villagers, bats */
    else c->other++;
}

void rules_report_mobs(void *sender) {
    mob_count_t c = {0};
    int n = entities_each(count_one, &c);
    reply(sender, "%d monsters, %d animals, %d water mobs, %d dropped items, %d players, %d other (%d total)",
          c.monsters, c.animals, c.water, c.items, c.players, c.other, n);
}
