/*
    Safety checks on messages from players that Mojang's 0.11.1 server
    trusted completely (it was made for LAN play with friends):

    - DropItemPacket: the server spawned any item the game said it dropped.
      Now only items the player really has (inventory_guard.c).
    - TileEntityDataPacket (sign text): any sign anywhere could be rewritten,
      with text of any length (huge text can freeze other players' games).
      Now: only near the player, outside protected areas, short lines.
    - PlayerArmorEquipmentPacket: what others see someone wearing came from
      that player's own game. Now it is always their real armor.
*/
#include "server.h"
#include "../plugin/plugins.h"
#include <math.h>

typedef void (*handle_packet_t)(void *handler, void *guid, void *packet);
static hook_t hook_drop, hook_sign, hook_armor;

#define DROP_ITEM          0x1c   /* DropItemPacket: ItemInstance */
#define SIGN_POS           0x10   /* TileEntityDataPacket: TilePos x, y, z */
#define SIGN_NBT           0x1c   /* CompoundTag */
#define ARMOR_SLOTS_AT     0x18   /* PlayerArmorEquipmentPacket: 4 bytes, item id - 256 */
#define SIGN_REACH         8.0f
#define SIGN_LINE_MAX      64

static hook_t hook_event;
#define EVENT_ID        0x18   /* EntityEventPacket: the event */
#define EVENT_ATE       9      /* "finished eating": the server completes the food */
#define EAT_MS          1200   /* eating takes 1.6 s; room for lag */

/* when each player last started using an item in the air (eating) */
static struct { void *p; long at; } eating[32];

void packet_guard_started_using(void *p) {
    int i, pick = 0;
    for (i = 0; i < 32; i++) if (eating[i].p == p || !eating[i].p || mono_ms() - eating[i].at > 60000) { pick = i; break; }
    eating[pick].p = p;
    eating[pick].at = mono_ms();
}

static long eating_for(void *p) {
    int i;
    for (i = 0; i < 32; i++) if (eating[i].p == p) return mono_ms() - eating[i].at;
    return -1;
}

static void call_orig(hook_t *h, void *handler, void *guid, void *packet) {
    hook_set(h, 0);
    ((handle_packet_t)h->target)(handler, guid, packet);
    hook_set(h, 1);
}

static void drop_hook(void *handler, void *guid, void *packet) {
    void *p = player_from_guid(guid);
    if (p) {   /* plugins: "drop id aux count" (PlayerDropItemEvent, InventoryTransactionEvent) */
        int id, count, aux;
        char ev[48];
        if (item_info((char *)packet + DROP_ITEM, &id, &count, &aux)) {
            snprintf(ev, sizeof(ev), "%d %d %d", id, aux, count);
            if (!plugins_event("drop", player_name(p), ev)) {
                if (getenv("NC_GUARD_DEBUG")) log_line("[drop] plugins refused %s dropping %s", player_name(p), ev);
                player_send_inventory(p);
                return;
            }
        }
    }
    if (p && !inv_guard_drop(p, (char *)packet + DROP_ITEM)) return;
    call_orig(&hook_drop, handler, guid, packet);
}

static void sign_hook(void *handler, void *guid, void *packet) {
    static const char *(*get_string)(void *tag, void *key);
    static const char *keys[4] = {"Text1", "Text2", "Text3", "Text4"};
    void *p = player_from_guid(guid);
    const int *pos = (const int *)((char *)packet + SIGN_POS);
    float f[3], dx, dy, dz;
    int i;
    if (!p) return;
    player_feet(p, f);
    dx = pos[0] + 0.5f - f[0]; dy = pos[1] + 0.5f - (f[1] + 1.0f); dz = pos[2] + 0.5f - f[2];
    if (sqrtf(dx * dx + dy * dy + dz * dz) > SIGN_REACH) {
        log_warn("Refused %s editing a sign %.0f blocks away", player_name(p), sqrtf(dx * dx + dy * dy + dz * dz));
        return;
    }
    if (protect_denies(p, pos[0], pos[1], pos[2])) { protect_tell(p); return; }
    if (!get_string) get_string = (const char *(*)(void *, void *))game_sym("_ZNK11CompoundTag9getStringERKSs");
    if (gamemode_special(p)) return;   /* adventure, spectator */
    {
        char ev[4 * (SIGN_LINE_MAX + 1) + 64], out[4 * 200];
        int o, r;
        o = snprintf(ev, sizeof(ev), "%d %d %d", pos[0], pos[1], pos[2]);
        for (i = 0; i < 4; i++) {
            android_string_t key;
            const char *line = NULL;
            if (get_string) {
                android_string_cstr(&key, (char *)keys[i]);
                line = get_string((char *)packet + SIGN_NBT, &key);
                android_string_destroy(&key);
                line = line ? *(const char **)line : NULL;
            }
            if (line && strlen(line) > SIGN_LINE_MAX) {
                log_warn("Refused %s's sign text (a line of %u characters)", player_name(p), (unsigned)strlen(line));
                return;
            }
            o += snprintf(ev + o, sizeof(ev) - (size_t)o, "\n%s", line ? line : "");
        }
        /* plugins (SignChangeEvent): may refuse the text or change it */
        r = plugins_event_ex("sign", player_name(p), ev, out, sizeof(out));
        if (getenv("NC_GUARD_DEBUG")) log_line("[sign] plugins said %d: %s", r, r == 2 ? out : "");
        if (!r) {   /* refused: everyone's screen back to the sign as it was */
            char old[4][128];
            const char *lines[4] = {old[0], old[1], old[2], old[3]};
            if (sign_get_text(pos[0], pos[1], pos[2], old)) sign_set_text(pos[0], pos[1], pos[2], lines);
            return;
        }
        call_orig(&hook_sign, handler, guid, packet);
        if (r == 2) {   /* the plugin's lines: "l1\nl2\nl3\nl4" */
            char *lines[4] = {out, NULL, NULL, NULL}, *c = out;
            for (i = 1; i < 4; i++) {
                c = c ? strchr(c, '\n') : NULL;
                if (c) *c++ = '\0';
                lines[i] = c ? c : (char *)"";
            }
            sign_set_text(pos[0], pos[1], pos[2], (const char *const *)lines);
        }
    }
}

static void armor_hook(void *handler, void *guid, void *packet) {
    static void *(*armor_get)(void *, int);
    static int (*it_id)(const void *), (*it_null)(const void *), (*it_is_item)(const void *);
    void *p = player_from_guid(guid);
    unsigned char *slots = (unsigned char *)packet + ARMOR_SLOTS_AT;
    int i;
    if (!p) return;
    if (!armor_get) {
        armor_get = (void *(*)(void *, int))game_sym("_ZN6Player8getArmorEi");
        it_id = (int (*)(const void *))game_sym("_ZNK12ItemInstance5getIdEv");
        it_null = (int (*)(const void *))game_sym("_ZNK12ItemInstance6isNullEv");
        it_is_item = (int (*)(const void *))game_sym("_ZN12ItemInstance6isItemEPKS_");
    }
    if (!armor_get || !it_id || !it_null || !it_is_item) return;
    for (i = 0; i < 4; i++) {   /* show their real armor, whatever their game said */
        void *it = armor_get(p, i);
        slots[i] = it && it_is_item(it) && !it_null(it) ? (unsigned char)(it_id(it) - 256) : 0;
    }
    call_orig(&hook_armor, handler, guid, packet);
}

/* EntityEventPacket: players only send "finished eating"; it must have
   taken the time eating takes (else: instant healing from a food stack) */
static void event_hook(void *handler, void *guid, void *packet) {
    void *p = player_from_guid(guid);
    unsigned char ev = *((unsigned char *)packet + EVENT_ID);
    long t;
    if (!p) return;
    if (ev != EVENT_ATE) {
        if (getenv("NC_GUARD_DEBUG")) log_line("[event] %s sent event %d (ignored)", player_name(p), ev);
        return;
    }
    t = eating_for(p);
    if (t < EAT_MS) {
        if (t < 0) log_warn("Refused %s finishing food they never started eating (fast-eat hack?)", player_name(p));
        else log_warn("Refused %s finishing food after %ld ms (fast-eat hack?)", player_name(p), t);
        player_send_inventory(p);
        return;
    }
    call_orig(&hook_event, handler, guid, packet);
    packet_guard_started_using(p);   /* the next bite starts now */
}

void packet_guard_install(void) {
    if (!hook_install(&hook_drop, game_sym("_ZN20ServerNetworkHandler6handleERKN6RakNet10RakNetGUIDEP14DropItemPacket"), (void *)drop_hook) ||
        !hook_install(&hook_sign, game_sym("_ZN20ServerNetworkHandler6handleERKN6RakNet10RakNetGUIDEP20TileEntityDataPacket"), (void *)sign_hook) ||
        !hook_install(&hook_event, game_sym("_ZN20ServerNetworkHandler6handleERKN6RakNet10RakNetGUIDEP17EntityEventPacket"), (void *)event_hook) ||
        !hook_install(&hook_armor, game_sym("_ZN20ServerNetworkHandler6handleERKN6RakNet10RakNetGUIDEP26PlayerArmorEquipmentPacket"), (void *)armor_hook))
        log_err("Some player-message safety checks are off (handler not found)");
}
