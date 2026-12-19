/*
    Inventory safety: "nothing from nothing".

    Mojang's 0.11.1 server believes whatever a player's game says is in its
    inventory, armor and open chest/furnace slots, and spawns any item the
    game says it dropped. A modified game could give itself anything.

    Every change a Survival player reports is counted per item over a short
    window. Honest play always balances: moving items (inventory <-> chest,
    armor) adds in one place what it takes from another; crafting takes the
    ingredients of a real recipe (checked against Mojang's own recipe list)
    and adds its result; dropping takes from the inventory. When a window
    ends with items that came from nowhere, every change in it is undone and
    the player's game is sent the real contents again.

    Creative players are not checked (they can take anything anyway).
*/
#include "server.h"
#include <strings.h>

#define ITEM_SIZE        0x10    /* ItemInstance: count byte at +0, aux short at +2 */
#define PLAYER_INVENTORY 0xca8
#define PLAYER_CONTAINER 0xc84   /* open chest/furnace menu: window id +4, type +8 */
#define PLAYER_GUID      0xc88
#define PLAYER_ABILITIES 0xc78   /* +3 = instant build (creative) */
#define HOTBAR_LINKS     9       /* inventory window slot s is container index s + 9 */
#define ARMOR_SLOTS      4
#define ANY_AUX          -1
#define QUIET_MS         500     /* a window ends after this long without changes */
#define LONGEST_MS       4000
#define MAX_GUARDED      32
#define MAX_BAL          48
#define MAX_UNDO         96
#define STRIKES_TO_KICK  5
#define STRIKE_MEMORY_MS 60000

enum { WHERE_INV, WHERE_ARMOR, WHERE_MENU };

typedef struct { int id, aux, n; } bal_t;
typedef struct { int where, index, window; unsigned char old[ITEM_SIZE]; } undo_t;
typedef struct {
    void *p;
    unsigned char guid[12];
    long first, last;
    bal_t bal[MAX_BAL];
    int nbal;
    undo_t undo[MAX_UNDO];
    int nundo, overflow;
    bal_t drops[8];
    int ndrops;
    long strike_time[STRIKES_TO_KICK];
    int nstrikes;
} guard_t;

static guard_t guards[MAX_GUARDED];

/* NC_GUARD_DEBUG=1 in the environment: log every reported slot */
static int debug_on(void) { static int on = -1; if (on < 0) on = getenv("NC_GUARD_DEBUG") != NULL; return on; }

/* the game's functions */
static int (*it_id)(const void *), (*it_aux)(const void *), (*it_null)(const void *), (*it_is_item)(const void *);
static int (*it_damageable)(const void *), (*it_max_stack)(const void *);
static void (*it_copy)(void *, const void *), (*it_make)(void *, int, int, int), (*it_empty)(void *);
static void *(*inv_get)(void *, int);
static void (*inv_remove)(void *, const void *);
static void *(*armor_get)(void *, int);
static void (*armor_set)(void *, int, const void *);
static void (*refresh_menu)(void *, void *, const void *);
static void *(*recipes_instance)(void);
static void (*game_delete)(void *);
static int ready = -1;

static int setup(void) {
    if (ready >= 0) return ready;
    it_id = (int (*)(const void *))game_sym("_ZNK12ItemInstance5getIdEv");
    it_aux = (int (*)(const void *))game_sym("_ZNK12ItemInstance11getAuxValueEv");
    it_null = (int (*)(const void *))game_sym("_ZNK12ItemInstance6isNullEv");
    it_is_item = (int (*)(const void *))game_sym("_ZN12ItemInstance6isItemEPKS_");
    it_damageable = (int (*)(const void *))game_sym("_ZNK12ItemInstance16isDamageableItemEv");
    it_max_stack = (int (*)(const void *))game_sym("_ZNK12ItemInstance15getMaxStackSizeEv");
    it_copy = (void (*)(void *, const void *))game_sym("_ZN12ItemInstanceC1ERKS_");
    it_make = (void (*)(void *, int, int, int))game_sym("_ZN12ItemInstanceC1Eiii");
    it_empty = (void (*)(void *))game_sym("_ZN12ItemInstanceC1Ev");
    inv_get = (void *(*)(void *, int))game_sym("_ZNK16FillingContainer7getItemEi");
    inv_remove = (void (*)(void *, const void *))game_sym("_ZN16FillingContainer14removeResourceERK12ItemInstance");
    armor_get = (void *(*)(void *, int))game_sym("_ZN6Player8getArmorEi");
    armor_set = (void (*)(void *, int, const void *))game_sym("_ZN6Player8setArmorEiPK12ItemInstance");
    refresh_menu = (void (*)(void *, void *, const void *))game_sym("_ZN12ServerPlayer16refreshContainerEP17BaseContainerMenuRKSt6vectorI12ItemInstanceSaIS3_EE");
    recipes_instance = (void *(*)(void))game_sym("_ZN7Recipes11getInstanceEv");
    game_delete = (void (*)(void *))game_sym("_ZdlPv");
    ready = it_id && it_aux && it_null && it_is_item && it_damageable && it_max_stack && it_copy && it_make &&
            it_empty && inv_get && inv_remove && armor_get && armor_set && refresh_menu && recipes_instance && game_delete;
    if (!ready) log_err("Inventory safety checks are OFF (game functions missing)");
    return ready;
}

static int present(const void *it) { return it && it_is_item(it) && !it_null(it); }
static int count_of(const void *it) { return present(it) ? *(const unsigned char *)it : 0; }
#define BUCKET 325
#define STEW   282
#define BOWL   281
static void key_of(const void *it, int *id, int *aux) {
    *id = it_id(it);
    /* tools wear down, buckets fill and empty: any aux */
    *aux = it_damageable(it) || *id == BUCKET ? ANY_AUX : it_aux(it);
}
static int creative(void *p) { return *((unsigned char *)p + PLAYER_ABILITIES + 3) != 0; }
static void *inventory(void *p) { return *(void **)((char *)p + PLAYER_INVENTORY); }
static int inv_size(void *inv) { return ((int (*)(void *))(*(void ***)inv)[6])(inv); }
static void inv_set(void *inv, int index, void *it) { ((void (*)(void *, int, void *))(*(void ***)inv)[3])(inv, index, it); }

/* an open menu's items: a std::vector<ItemInstance> the game allocated */
typedef struct { unsigned char *begin, *end, *cap; } item_vec_t;
static void menu_items(void *menu, item_vec_t *v) {
    v->begin = v->end = v->cap = NULL;
    ((void (*)(item_vec_t *, void *))(*(void ***)menu)[2])(v, menu);
}
static void menu_items_free(item_vec_t *v) { if (v->begin) game_delete(v->begin); }
static void menu_set(void *menu, int slot, void *it) { ((void (*)(void *, int, void *))(*(void ***)menu)[3])(menu, slot, it); }

static guard_t *guard_for(void *p, int make) {
    int i, free_slot = -1;
    for (i = 0; i < MAX_GUARDED; i++) {
        if (guards[i].p == p && !memcmp(guards[i].guid, (char *)p + PLAYER_GUID, 12)) return &guards[i];
        if (!guards[i].p && free_slot < 0) free_slot = i;
    }
    if (!make || free_slot < 0) return NULL;
    memset(&guards[free_slot], 0, sizeof(guard_t));
    guards[free_slot].p = p;
    memcpy(guards[free_slot].guid, (char *)p + PLAYER_GUID, 12);
    return &guards[free_slot];
}

static void bal_add(bal_t *list, int *n, int max, int id, int aux, int delta) {
    int i;
    if (!delta) return;
    for (i = 0; i < *n; i++) if (list[i].id == id && list[i].aux == aux) { list[i].n += delta; return; }
    if (*n >= max) return;
    list[*n].id = id; list[*n].aux = aux; list[*n].n = delta;
    (*n)++;
}

static void count_item(guard_t *g, const void *it, int sign) {
    int id, aux;
    if (!present(it)) return;
    key_of(it, &id, &aux);
    bal_add(g->bal, &g->nbal, MAX_BAL, id, aux, sign * count_of(it));
}

static void remember(guard_t *g, int where, int index, int window, const void *old) {
    undo_t *u;
    if (g->nundo >= MAX_UNDO) { g->overflow = 1; return; }
    u = &g->undo[g->nundo++];
    u->where = where; u->index = index; u->window = window;
    if (present(old)) it_copy(u->old, old);
    else it_empty(u->old);
}

static void touched(guard_t *g) {
    long now = mono_ms();
    if (!g->first) g->first = now;
    g->last = now;
}

/* A slot the player's game reports. Returns 1 to let it be stored, 0 to
   refuse it (the real contents are sent back). menu = their open menu. */
int inv_guard_slot(void *p, int window, int slot, void *item) {
    guard_t *g;
    void *old = NULL, *menu;
    item_vec_t v = {0};
    int index = slot, where;
    if (!p || !setup()) return 1;
    menu = *(void **)((char *)p + PLAYER_CONTAINER);
    /* slot numbers come from the player: out of range would write outside the game's arrays */
    if (window == 0) {
        where = WHERE_INV;
        index = slot + HOTBAR_LINKS;
        if (slot < 0 || index >= inv_size(inventory(p))) { player_send_inventory(p); return 0; }
    } else if (window == 0x78) {
        where = WHERE_ARMOR;
        if (slot < 0 || slot >= ARMOR_SLOTS) { player_send_inventory(p); return 0; }
    } else {
        where = WHERE_MENU;
        if (!menu || *(int *)((char *)menu + 4) != window) return 0;
        menu_items(menu, &v);
        if (slot < 0 || v.begin + (slot + 1) * ITEM_SIZE > v.end) { menu_items_free(&v); return 0; }
    }
    if (where == WHERE_INV) old = inv_get(inventory(p), index);
    else if (where == WHERE_ARMOR) old = armor_get(p, slot);
    else old = v.begin + slot * ITEM_SIZE;
    if (debug_on()) log_line("[guard] %s win %d slot %d: %d:%d x%d -> %d:%d x%d", player_name(p), window, slot,
                             present(old) ? it_id(old) : 0, present(old) ? it_aux(old) : 0, count_of(old),
                             present(item) ? it_id(item) : 0, present(item) ? it_aux(item) : 0, count_of(item));
    if (count_of(old) == count_of(item) && present(old) == present(item) &&
        (!present(old) || (it_id(old) == it_id(item) && it_aux(old) == it_aux(item)))) {
        menu_items_free(&v);
        return 1;   /* an echo of what the server already has */
    }
    if (present(item) && (count_of(item) < 1 || count_of(item) > it_max_stack(item))) {
        menu_items_free(&v);
        if (!creative(p)) {
            log_warn("Refused %s's oversized stack (%d of item %d)", player_name(p), count_of(item), it_id(item));
            player_send_inventory(p);
            return 0;
        }
        return 1;
    }
    if (creative(p)) { menu_items_free(&v); return 1; }
    g = guard_for(p, 1);
    if (!g) { menu_items_free(&v); return 1; }
    remember(g, where, where == WHERE_ARMOR ? slot : index, window, old);
    count_item(g, old, -1);
    count_item(g, item, +1);
    menu_items_free(&v);
    touched(g);
    return 1;
}

/* how many of an item the player has in the server's copy of the inventory */
static int inventory_count(void *p, int id, int aux) {
    void *inv = inventory(p);
    int i, n = 0, size = inv_size(inv), iid, iaux;
    for (i = HOTBAR_LINKS; i < size; i++) {
        void *it = inv_get(inv, i);
        if (!present(it)) continue;
        key_of(it, &iid, &iaux);
        if (iid == id && iaux == aux) n += count_of(it);
    }
    return n;
}

/* In 0.11.1 the server never puts items into a player's inventory itself
   (ServerPlayer is "remote", Inventory::add does nothing): it tells the
   player's game it picked something up and the game reports the new slot.
   Player::take(entity, count) is that moment: the items are credited. */
#define ENTITY_ITEM   64
#define ENTITY_ARROW  80
#define ARROW_ITEM    262
#define ITEM_ENTITY_ITEM 0x140   /* ItemEntity: its ItemInstance */
#define VT_ENTITY_TYPE   77
typedef void (*take_t)(void *player, void *entity, int count);
static hook_t hook_take;

static void take_hook(void *p, void *e, int count) {
    if (p && gamemode_special(p) == 3) return;   /* spectators pick nothing up */
    if (p && e && setup()) {
        int type = ((int (*)(void *))(*(void ***)e)[VT_ENTITY_TYPE])(e);
        guard_t *g = creative(p) ? NULL : guard_for(p, 1);
        if (g && type == ENTITY_ITEM && present((char *)e + ITEM_ENTITY_ITEM)) {
            int id, aux;
            key_of((char *)e + ITEM_ENTITY_ITEM, &id, &aux);
            bal_add(g->bal, &g->nbal, MAX_BAL, id, aux, -count_of((char *)e + ITEM_ENTITY_ITEM));
            touched(g);
        } else if (g && type == ENTITY_ARROW) {
            bal_add(g->bal, &g->nbal, MAX_BAL, ARROW_ITEM, 0, -1);
            touched(g);
        }
    }
    hook_set(&hook_take, 0);
    ((take_t)hook_take.target)(p, e, count);
    hook_set(&hook_take, 1);
}

void inv_guard_install(void) {
    if (!setup()) return;
    if (!hook_install(&hook_take, game_sym("_ZN6Player4takeEP6Entityi"), (void *)take_hook)) {
        log_err("Inventory safety checks can't see item pickups: they are OFF");
        ready = 0;   /* without pickups every honest pickup would look like a cheat */
    }
}

/* DropItemPacket: the game says it threw an item out. Allowed when the
   player has it (or just reported taking it out of the inventory). */
int inv_guard_drop(void *p, void *item) {
    guard_t *g;
    int id, aux, have, i, n;
    if (!p || !setup() || !present(item)) return 1;
    if (gamemode_special(p) == 3) return 0;   /* spectators drop nothing */
    if (count_of(item) > it_max_stack(item)) return creative(p);
    if (creative(p)) return 1;
    key_of(item, &id, &aux);
    n = count_of(item);
    g = guard_for(p, 1);
    /* the server's inventory already lost what the game reported taking out;
       those are "in hand" (negative), drops not yet backed are positive */
    have = inventory_count(p, id, aux);
    if (g) for (i = 0; i < g->nbal; i++) if (g->bal[i].id == id && g->bal[i].aux == aux) have -= g->bal[i].n;
    if (have < n) {
        log_warn("Refused %s dropping %d of item %d they don't have", player_name(p), n, id);
        player_send_inventory(p);
        return 0;
    }
    if (g) {
        bal_add(g->bal, &g->nbal, MAX_BAL, id, aux, n);
        bal_add(g->drops, &g->ndrops, 8, id, aux, n);
        touched(g);
    }
    return 1;
}

/* ---- crafting: does a real recipe explain the extra items? ----
   Recipes::getInstance() starts with std::vector<Recipe*>. A recipe's
   ingredients are an ItemPack (vtable slot 3): a std::map<int key, int
   count>, key = id * 512 + aux, or id * 512 - 1 for "any aux". Its results
   are a std::vector<ItemInstance> (vtable slot 7). */
typedef struct { int id, aux, n; } need_t;

static void pack_walk(void *node, need_t *out, int *n, int max) {
    int key, count;
    if (!node) return;
    pack_walk(*(void **)((char *)node + 0x8), out, n, max);
    key = *(int *)((char *)node + 0x10);
    count = *(int *)((char *)node + 0x14);
    if (*n < max) {
        if ((key + 1) % 512 == 0) { out[*n].id = (key + 1) / 512; out[*n].aux = ANY_AUX; }
        else { out[*n].id = key / 512; out[*n].aux = key % 512; }
        out[*n].n = count;
        (*n)++;
    }
    pack_walk(*(void **)((char *)node + 0xc), out, n, max);
}

/* how many of the window's missing (negative) items match an ingredient */
static int missing_for(guard_t *g, int id, int aux) {
    int i, n = 0;
    for (i = 0; i < g->nbal; i++)
        if (g->bal[i].id == id && g->bal[i].n < 0 && (aux == ANY_AUX || g->bal[i].aux == aux || g->bal[i].aux == ANY_AUX))
            n += -g->bal[i].n;
    return n;
}

static void use_missing(guard_t *g, int id, int aux, int want) {
    int i;
    for (i = 0; i < g->nbal && want > 0; i++) {
        if (g->bal[i].id != id || g->bal[i].n >= 0) continue;
        if (!(aux == ANY_AUX || g->bal[i].aux == aux || g->bal[i].aux == ANY_AUX)) continue;
        {
            int take = -g->bal[i].n < want ? -g->bal[i].n : want;
            g->bal[i].n += take;
            want -= take;
        }
    }
}

/* try to explain extra[k] by crafting it; 1 = explained */
static int explain_by_recipe(guard_t *g, bal_t *extra) {
    void **list = (void **)recipes_instance();
    void **r, **end;
    if (!list) return 0;
    end = (void **)list[1];
    for (r = (void **)list[0]; r < end; r++) {
        void *recipe = *r, *pack;
        item_vec_t *results;
        need_t need[12];
        int nneed = 0, i, times, per, ok = 1, rid, raux;
        if (!recipe) continue;
        results = ((item_vec_t *(*)(void *))(*(void ***)recipe)[7])(recipe);
        if (!results || results->begin >= results->end) continue;
        if (!present(results->begin)) continue;
        key_of(results->begin, &rid, &raux);
        if (rid != extra->id || (raux != extra->aux && raux != ANY_AUX && extra->aux != ANY_AUX)) continue;
        per = count_of(results->begin);
        if (per < 1 || extra->n % per) continue;
        times = extra->n / per;
        pack = ((void *(*)(void *))(*(void ***)recipe)[3])(recipe);
        pack_walk(*(void **)((char *)pack + 0x8), need, &nneed, 12);
        if (!nneed) continue;
        for (i = 0; i < nneed && ok; i++) if (missing_for(g, need[i].id, need[i].aux) < need[i].n * times) ok = 0;
        if (!ok) continue;
        for (i = 0; i < nneed; i++) {
            use_missing(g, need[i].id, need[i].aux, need[i].n * times);
            if (need[i].id == 325 && need[i].aux != 0)   /* milk/water bucket: the empty bucket comes back */
                bal_add(g->bal, &g->nbal, MAX_BAL, 325, 0, -need[i].n * times);
        }
        extra->n = 0;
        return 1;
    }
    return 0;
}

static void undo_all(guard_t *g) {
    void *p = g->p, *menu = *(void **)((char *)p + PLAYER_CONTAINER);
    int i, menu_changed = 0;
    for (i = g->nundo - 1; i >= 0; i--) {
        undo_t *u = &g->undo[i];
        unsigned char copy[ITEM_SIZE];
        it_copy(copy, u->old);
        if (u->where == WHERE_INV) inv_set(inventory(p), u->index, copy);
        else if (u->where == WHERE_ARMOR) armor_set(p, u->index, copy);
        else if (menu && *(int *)((char *)menu + 4) == u->window) { menu_set(menu, u->index, copy); menu_changed = 1; }
    }
    /* items dropped with nothing taken from the inventory: take them now */
    for (i = 0; i < g->ndrops; i++) {
        int j, left = g->drops[i].n;
        for (j = 0; j < g->nbal; j++)
            if (g->bal[j].id == g->drops[i].id && g->bal[j].aux == g->drops[i].aux && g->bal[j].n > 0) {
                unsigned char it[ITEM_SIZE];
                int n = g->bal[j].n < left ? g->bal[j].n : left;
                it_make(it, g->drops[i].id, n, g->drops[i].aux == ANY_AUX ? 0 : g->drops[i].aux);
                inv_remove(inventory(p), it);
            }
    }
    player_send_inventory(p);
    if (menu_changed || menu) {
        item_vec_t v;
        menu_items(menu, &v);
        refresh_menu(p, menu, &v);
        menu_items_free(&v);
    }
}

static void end_window(guard_t *g) {
    int i, bad = -1;
    for (i = 0; i < g->nbal; i++)   /* eating stew leaves the bowl */
        if (g->bal[i].id == STEW && g->bal[i].n < 0) bal_add(g->bal, &g->nbal, MAX_BAL, BOWL, 0, g->bal[i].n);
    for (i = 0; i < g->nbal; i++) if (g->bal[i].n > 0) explain_by_recipe(g, &g->bal[i]);
    for (i = 0; i < g->nbal; i++) if (g->bal[i].n > 0) { bad = i; break; }
    if (bad >= 0 || g->overflow) {
        long now = mono_ms();
        int k, recent = 0;
        if (bad >= 0) log_warn("%s's inventory gained %d of item %d:%d from nowhere: undone",
                               player_name(g->p), g->bal[bad].n, g->bal[bad].id, g->bal[bad].aux);
        else log_warn("%s changed too many slots at once: undone", player_name(g->p));
        undo_all(g);
        if (g->nstrikes < STRIKES_TO_KICK) g->strike_time[g->nstrikes++] = now;
        else { memmove(g->strike_time, g->strike_time + 1, sizeof(long) * (STRIKES_TO_KICK - 1)); g->strike_time[STRIKES_TO_KICK - 1] = now; }
        for (k = 0; k < g->nstrikes; k++) if (now - g->strike_time[k] < STRIKE_MEMORY_MS) recent++;
        if (recent >= STRIKES_TO_KICK) {
            log_warn("Kicked %s: inventory changes that aren't possible in the game", player_name(g->p));
            player_kick(g->p, "Kicked: inventory changes that aren't possible in the game");
            g->nstrikes = 0;
        }
    }
    g->first = g->last = 0;
    g->nbal = g->nundo = g->ndrops = g->overflow = 0;
}

/* every tick: close finished windows; forget players who left */
void inv_guard_tick(void) {
    long now = mono_ms();
    int i;
    if (ready != 1) return;
    for (i = 0; i < MAX_GUARDED; i++) {
        guard_t *g = &guards[i];
        if (!g->p) continue;
        if (player_from_guid(g->guid) != g->p) { g->p = NULL; continue; }
        if (g->first && (now - g->last >= QUIET_MS || now - g->first >= LONGEST_MS)) end_window(g);
    }
}
