/*
    Per-player survival/creative.

    0.11.1 keeps one game mode for the whole world. The server asks its
    GameMode object isCreativeType / isSurvivalType / initAbilities; those
    three vtable slots are replaced so they answer for the player whose
    join or packet is being handled right now (the "actor"). The join
    message, block drops and abilities then follow each player's own mode.

    Each player's mode is saved in players/<name>.json ("gamemode"); players
    without one use the world's mode. A connected player is switched live
    with a lone StartGamePacket (gamemode_apply), as PocketMine did; sending
    the whole join data again crashes 0.11.1 clients.
*/
#include "server.h"
#include "plugins.h"
#include <strings.h>
#include <dirent.h>

#define VPTR_IS_CREATIVE     16
#define VPTR_IS_SURVIVAL     17
#define VPTR_INIT_ABILITIES  18
#define PLAYER_ABILITIES     0xc78   /* invulnerable, flying, mayfly, instabuild */
#define MAX_MODES            256

typedef int (*gm_bool_t)(void *gm);
typedef void (*gm_abilities_t)(void *gm, unsigned char *abilities);
typedef void (*send_level_data_t)(void *handler, void *player, void *guid);
typedef void (*handle_packet_t)(void *handler, void *guid, void *packet);

static struct { char name[32]; int creative; } modes[MAX_MODES];
static int n_modes = 0;
static void *actor = NULL;

static gm_bool_t orig_is_creative[2], orig_is_survival[2];
static gm_abilities_t orig_init_abilities[2];
static void **gm_vtables[2];   /* SurvivalMode, CreativeMode */
static hook_t hook_send_level_data, hook_remove_block, hook_use_item, hook_set_slot, hook_equipment;

/* After a live switch the 0.11.1 client empties its hotbar and reports the
   empty slots back; for a moment those reports are ignored so the server's
   copy (sent back to it) wins. */
#define SWITCH_QUIET_MS 1500
static struct { void *player; long until; } quiet[16];

static void quiet_start(void *p) {
    int i, pick = 0;
    for (i = 0; i < 16; i++) {
        if (quiet[i].player == p || quiet[i].until < mono_ms()) { pick = i; break; }
    }
    quiet[pick].player = p;
    quiet[pick].until = mono_ms() + SWITCH_QUIET_MS;
}

static int quiet_now(void *p) {
    int i;
    for (i = 0; i < 16; i++) if (p && quiet[i].player == p && quiet[i].until >= mono_ms()) return 1;
    return 0;
}

/* each player's mode is the "gamemode" line of players/<name>.json */
static void save_one(const char *name, int creative) {
    char path[1200], tmp[1220], line[512];
    const char *mode = creative ? "creative" : "survival";
    FILE *in, *out;
    int done = 0;
    if (!player_file(path, sizeof(path), name)) return;
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    out = fopen(tmp, "w");
    if (!out) { log_err("Could not write %s", path); return; }
    in = fopen(path, "r");
    if (in) {
        while (fgets(line, sizeof(line), in)) {
            if (strstr(line, "\"gamemode\"")) {
                fprintf(out, "  \"gamemode\": \"%s\"%s\n", mode, strchr(strstr(line, "\"gamemode\"") + 10, ',') ? "," : "");
                done = 1;
            } else if (!done && line[0] == '}') {
                fprintf(out, ",\n  \"gamemode\": \"%s\"\n}\n", mode);   /* older file without the line */
                done = 1;
            } else {
                fputs(line, out);
            }
        }
        fclose(in);
    }
    if (!done) fprintf(out, "{\n  \"name\": \"%s\",\n  \"gamemode\": \"%s\"\n}\n", name, mode);
    fclose(out);
    rename(tmp, path);
}

/* "key": "value" from one line of a player file */
static int json_text(const char *line, const char *key, char *out, size_t size) {
    const char *p = strstr(line, key), *e;
    if (!p) return 0;
    p = strchr(p + strlen(key), ':');
    if (!p || !(p = strchr(p, '"')) || !(e = strchr(++p, '"'))) return 0;
    snprintf(out, size, "%.*s", (int)(e - p), p);
    return 1;
}

void gamemode_load(void) {
    char dir[1100], path[1400], line[512], name[32], mode[32];
    DIR *d;
    struct dirent *e;
    n_modes = 0;
    home_file(dir, sizeof(dir), "players");
    d = opendir(dir);
    if (!d) return;
    while ((e = readdir(d)) && n_modes < MAX_MODES) {
        FILE *f;
        size_t len = strlen(e->d_name);
        if (len < 6 || strcmp(e->d_name + len - 5, ".json")) continue;
        snprintf(path, sizeof(path), "%s/%s", dir, e->d_name);
        if (!(f = fopen(path, "r"))) continue;
        name[0] = mode[0] = '\0';
        while (fgets(line, sizeof(line), f)) {
            if (!name[0]) json_text(line, "\"name\"", name, sizeof(name));
            json_text(line, "\"gamemode\"", mode, sizeof(mode));
        }
        fclose(f);
        if (!name[0] || (strcasecmp(mode, "creative") && strcasecmp(mode, "survival"))) continue;
        snprintf(modes[n_modes].name, sizeof(modes[0].name), "%s", name);
        modes[n_modes].creative = !strcasecmp(mode, "creative");
        n_modes++;
    }
    closedir(d);
}

/* the player's own mode, ignoring force-gamemode: -1 = none (world default) */
int gamemode_stored(const char *name) {
    int i;
    for (i = 0; i < n_modes; i++) if (!strcasecmp(modes[i].name, name)) return modes[i].creative;
    return -1;
}

/* PocketMine's Adventure (2) and Spectator (3), set by plugins and not
   saved. 0.11.1 only has Survival and Creative: a spectator's game runs
   Creative (so they fly) but they may not build, hit, drop, pick up or move
   items; an adventurer's game runs Survival but they may not build. */
static struct { char name[32]; int mode; } special[32];

int gamemode_special_of_name(const char *name) {
    int i;
    for (i = 0; i < 32; i++) if (special[i].mode && !strcasecmp(special[i].name, name)) return special[i].mode;
    return 0;
}
int gamemode_special(void *p) { return p ? gamemode_special_of_name(player_name(p)) : 0; }

void gamemode_set_special(const char *name, int mode) {
    int i, free_i = -1;
    for (i = 0; i < 32; i++) {
        if (special[i].mode && !strcasecmp(special[i].name, name)) { special[i].mode = mode; return; }
        if (!special[i].mode && free_i < 0) free_i = i;
    }
    if (mode && free_i >= 0) {
        snprintf(special[free_i].name, sizeof(special[free_i].name), "%s", name);
        special[free_i].mode = mode;
    }
}

int gamemode_of_name(const char *name) {
    int i, sp = gamemode_special_of_name(name);
    if (sp) return sp == 3 ? 1 : 0;
    if (props.force_gamemode) return props.gamemode;   /* everyone: the server's mode */
    for (i = 0; i < n_modes; i++) if (!strcasecmp(modes[i].name, name)) return modes[i].creative;
    return -1;
}

int gamemode_of(void *p) { return p ? gamemode_of_name(player_name(p)) : -1; }

void gamemode_set(const char *name, int creative) {
    int i;
    for (i = 0; i < n_modes; i++) if (!strcasecmp(modes[i].name, name)) break;
    if (i == n_modes) {
        if (n_modes >= MAX_MODES) return;
        n_modes++;
    }
    snprintf(modes[i].name, sizeof(modes[i].name), "%s", name);
    modes[i].creative = creative;
    save_one(modes[i].name, creative);
}

static void set_abilities(unsigned char *ab, int creative);

/* switch a connected player's mode live (no rejoin), like PocketMine */
int gamemode_apply(void *p) {
    int m = gamemode_of(p);
    char text[96];
    if (m < 0) return 0;
    if (!player_send_game_type(p, m)) {   /* should not happen: fall back to a rejoin */
        snprintf(text, sizeof(text), "Your game mode is now %s. Rejoin the server.", m ? "Creative" : "Survival");
        player_kick(p, text);
        return 1;
    }
    set_abilities((unsigned char *)p + PLAYER_ABILITIES, m);   /* the server's copy */
    move_guard_grace(p);   /* leaving Creative mid-air: they fall, not "fly" */
    quiet_start(p);
    player_fill_hotbar(p);
    player_send_inventory(p);   /* their own items back in the hotbar */
    {
        static const char *names[4] = {"Survival", "Creative", "Adventure", "Spectator"};
        int sp = gamemode_special(p);
        snprintf(text, sizeof(text), "\xc2\xa7" "eYour game mode has been changed to %s Mode.", names[sp ? sp : m]);
    }
    player_message(p, text);
    return 1;
}

/* ---- the game's GameMode, answering per player ---- */
static int which(void *gm) { return *(void ***)gm == gm_vtables[1] ? 1 : 0; }

static int gm_is_creative(void *gm) {
    int m = gamemode_of(actor);
    return m >= 0 ? m : orig_is_creative[which(gm)](gm);
}
static int gm_is_survival(void *gm) {
    int m = gamemode_of(actor);
    return m >= 0 ? !m : orig_is_survival[which(gm)](gm);
}
static void set_abilities(unsigned char *ab, int creative) {
    ab[0] = (unsigned char)creative;   /* invulnerable */
    if (!creative) ab[1] = 0;          /* flying */
    ab[2] = (unsigned char)creative;   /* may fly */
    ab[3] = (unsigned char)creative;   /* instant build */
}
static void gm_init_abilities(void *gm, unsigned char *abilities) {
    int m = gamemode_of(actor);   /* only the player being handled: during
                                     construction the name isn't readable */
    if (m >= 0) set_abilities(abilities, m);
    else orig_init_abilities[which(gm)](gm, abilities);
}

static void send_level_data_hook(void *handler, void *player, void *guid) {
    void *prev = actor;
    int m = gamemode_of(player);
    actor = player;
    if (m >= 0) set_abilities((unsigned char *)player + PLAYER_ABILITIES, m);
    hook_set(&hook_send_level_data, 0);
    ((send_level_data_t)hook_send_level_data.target)(handler, player, guid);
    hook_set(&hook_send_level_data, 1);
    actor = prev;
}

/* RemoveBlockPacket: block position at +0x18 */
static void remove_block_hook(void *handler, void *guid, void *packet) {
    void *prev = actor;
    const int *pos = (const int *)((char *)packet + 0x18);
    void *p = player_from_guid(guid);
    if (p && gamemode_special(p)) {   /* adventure, spectator */
        protect_resend(p, pos[0], pos[1], pos[2]);
        return;
    }
    if (p && !move_guard_break(p, pos[0], pos[1], pos[2])) {   /* reach, mining speed */
        protect_resend(p, pos[0], pos[1], pos[2]);
        return;
    }
    if (p && protect_denies(p, pos[0], pos[1], pos[2])) {
        protect_resend(p, pos[0], pos[1], pos[2]);
        protect_tell(p);
        return;
    }
    if (p) {   /* plugins: "x y z id data", then the drops ("id:aux:count ...") on the next line */
        char ev[600], out[512], drops[400];
        int data, id = block_at(p, pos[0], pos[1], pos[2], &data), r, known;
        known = drops_preview(p, pos[0], pos[1], pos[2], id, data, drops, sizeof(drops));
        snprintf(ev, sizeof(ev), "%d %d %d %d %d\n%s", pos[0], pos[1], pos[2], id, data, known ? drops : "?");
        out[0] = '\0';
        r = plugins_event_ex("break", player_name(p), ev, out, sizeof(out));
        if (!r) { protect_resend(p, pos[0], pos[1], pos[2]); return; }
        if (r != 2 && known && !drops_game_decides(id)) snprintf(out, sizeof(out), "drops %s", drops);   /* what they saw drops */
        if ((r == 2 || (known && !drops_game_decides(id))) && !strncmp(out, "drops", 5)) {   /* the event's list drops */
            int after_data;
            actor = p;
            drops_skip(1);
            hook_set(&hook_remove_block, 0);
            ((handle_packet_t)hook_remove_block.target)(handler, guid, packet);
            hook_set(&hook_remove_block, 1);
            drops_skip(0);
            actor = prev;
            if (block_at(p, pos[0], pos[1], pos[2], &after_data) != id || after_data != data)   /* it did break */
                drops_drop(p, pos[0], pos[1], pos[2], out + 5 + (out[5] == ' '));
            return;
        }
    }
    actor = p;
    hook_set(&hook_remove_block, 0);
    ((handle_packet_t)hook_remove_block.target)(handler, guid, packet);
    hook_set(&hook_remove_block, 1);
    actor = prev;
}

/* UseItemPacket: clicked block at +0x10, face at +0x1c (-1 = used in the
   air, like eating); a placed block goes next to the clicked one */
static void use_item_hook(void *handler, void *guid, void *packet) {
    static const int side[6][3] = {{0,-1,0}, {0,1,0}, {0,0,-1}, {0,0,1}, {-1,0,0}, {1,0,0}};
    void *prev = actor;
    const int *pos = (const int *)((char *)packet + 0x10);
    int face = *(signed char *)((char *)packet + 0x1c);
    void *p = player_from_guid(guid);
    if (p && (face < 0 || face >= 6)) {   /* used in the air: eating, bows; plugins: "use" */
        int id, count, aux;
        char ev[64];
        player_hand(p, &id, &count, &aux);
        snprintf(ev, sizeof(ev), "%d %d %d", id, aux, count);
        if (!plugins_event("use", player_name(p), ev) || gamemode_special(p) == 3) {
            player_send_inventory(p);
            return;
        }
        packet_guard_started_using(p);
    }
    if (p && face >= 0 && face < 6) {
        int nx = pos[0] + side[face][0], ny = pos[1] + side[face][1], nz = pos[2] + side[face][2];
        if (!move_guard_reach(p, pos[0], pos[1], pos[2])) {
            protect_resend(p, pos[0], pos[1], pos[2]);
            protect_resend(p, nx, ny, nz);
            player_send_inventory(p);
            return;
        }
        {   /* plugins: "x y z face clicked-id placed-x placed-y placed-z [1 = already refused]".
               Spawn protection refuses the click but plugins still hear it, already
               cancelled, as PocketMine does: that's how join signs near spawn work. */
            char ev[128];
            int data, id = block_at(p, pos[0], pos[1], pos[2], &data);
            int denied = protect_denies(p, pos[0], pos[1], pos[2]) || protect_denies(p, nx, ny, nz);
            snprintf(ev, sizeof(ev), "%d %d %d %d %d %d %d %d%s", pos[0], pos[1], pos[2], face, id, nx, ny, nz, denied ? " 1" : "");
            if (!plugins_event("place", player_name(p), ev) || denied || gamemode_special(p)) {
                protect_resend(p, pos[0], pos[1], pos[2]);
                protect_resend(p, nx, ny, nz);
                player_send_inventory(p);   /* their screen already used up the item */
                if (denied && id != 63 && id != 68) protect_tell(p);   /* signs: a plugin's join sign, most likely */
                return;
            }
        }
    }
    actor = p;
    hook_set(&hook_use_item, 0);
    ((handle_packet_t)hook_use_item.target)(handler, guid, packet);
    hook_set(&hook_use_item, 1);
    actor = prev;
}

/* ContainerSetSlotPacket: window +0xe, slot +0x10, ItemInstance +0x14.
   A player's open container (PLAYER_CONTAINER) has its window id at +4, its
   type at +8 (0 = chest) and setItem(slot, item) in vtable slot 3. */
#define PLAYER_CONTAINER 0xc84
static void set_slot_hook(void *handler, void *guid, void *packet) {
    static int (*is_item)(const void *);
    static void (*set_null)(void *);
    unsigned char *pk = (unsigned char *)packet;
    unsigned char window = pk[0xe];
    void *item = pk + 0x14, *p = player_from_guid(guid);
    if (!is_item) {
        is_item = (int (*)(const void *))game_sym("_ZN12ItemInstance6isItemEPKS_");
        set_null = (void (*)(void *))game_sym("_ZN12ItemInstance7setNullEv");
    }
    if (!is_item(item)) set_null(item);
    if (quiet_now(p)) return;
    if (gamemode_special(p) == 3) {   /* spectators keep what the server gave them */
        static long last;
        if (mono_ms() - last > 300) { last = mono_ms(); player_send_inventory(p); }
        return;
    }
    if (!inv_guard_slot(p, window, *(short *)(pk + 0x10), item)) return;   /* inventory safety */
    if (p && window != 0 && window != 0x78) {
        /* Mojang's chest branch stores the item, then calls the app object
           (Minecraft*), which a server doesn't have: it crashed the server.
           Chests are stored here; other containers go to Mojang's code. */
        void *menu = *(void **)((char *)p + PLAYER_CONTAINER);
        if (!menu || *(int *)((char *)menu + 4) != window) return;   /* not the open one */
        if (*(int *)((char *)menu + 8) == 0) {
            ((void (*)(void *, int, void *))(*(void ***)menu)[3])(menu, *(short *)(pk + 0x10), item);
            return;
        }
    }
    hook_set(&hook_set_slot, 0);
    ((handle_packet_t)hook_set_slot.target)(handler, guid, packet);
    hook_set(&hook_set_slot, 1);
}

static void equipment_hook(void *handler, void *guid, void *packet) {
    void *p = player_from_guid(guid);
    if (quiet_now(p)) return;
    if (p) {   /* PlayerItemHeldEvent: item id (+0x18), aux (+0x1a), inventory slot (+0x1c), hotbar slot (+0x1d) */
        const unsigned char *b = (const unsigned char *)packet;
        char ev[48];
        snprintf(ev, sizeof(ev), "%u %u %u %u", *(const unsigned short *)(b + 0x18), *(const unsigned short *)(b + 0x1a), b[0x1c], b[0x1d]);
        if (!plugins_event("held", player_name(p), ev)) { player_send_inventory(p); return; }
    }
    hook_set(&hook_equipment, 0);
    ((handle_packet_t)hook_equipment.target)(handler, guid, packet);
    hook_set(&hook_equipment, 1);
}

void gamemode_install(void) {
    static const char *vt_names[2] = {"_ZTV12SurvivalMode", "_ZTV12CreativeMode"};
    int i;
    for (i = 0; i < 2; i++) {
        void **vt = (void **)game_sym(vt_names[i]);
        void *fns[3];
        if (!vt) { log_err("Per-player game modes are off (game mode tables missing)"); return; }
        gm_vtables[i] = vt + 2;
        orig_is_creative[i] = (gm_bool_t)gm_vtables[i][VPTR_IS_CREATIVE];
        orig_is_survival[i] = (gm_bool_t)gm_vtables[i][VPTR_IS_SURVIVAL];
        orig_init_abilities[i] = (gm_abilities_t)gm_vtables[i][VPTR_INIT_ABILITIES];
        fns[0] = (void *)gm_is_creative;
        fns[1] = (void *)gm_is_survival;
        fns[2] = (void *)gm_init_abilities;
        patch_bytes(&gm_vtables[i][VPTR_IS_CREATIVE], fns, sizeof(fns), 0);
    }
    hook_install(&hook_send_level_data, game_sym("_ZN20ServerNetworkHandler14_sendLevelDataEP6PlayerRKN6RakNet10RakNetGUIDE"), (void *)send_level_data_hook);
    hook_install(&hook_remove_block, game_sym("_ZN20ServerNetworkHandler6handleERKN6RakNet10RakNetGUIDEP17RemoveBlockPacket"), (void *)remove_block_hook);
    hook_install(&hook_set_slot, game_sym("_ZN20ServerNetworkHandler6handleERKN6RakNet10RakNetGUIDEP22ContainerSetSlotPacket"), (void *)set_slot_hook);
    hook_install(&hook_equipment, game_sym("_ZN20ServerNetworkHandler6handleERKN6RakNet10RakNetGUIDEP21PlayerEquipmentPacket"), (void *)equipment_hook);
    hook_install(&hook_use_item, game_sym("_ZN20ServerNetworkHandler6handleERKN6RakNet10RakNetGUIDEP13UseItemPacket"), (void *)use_item_hook);
}

/* ---- flying outside Creative (PocketMine's Player::setAllowFlight) ----
   The game's Abilities "may fly": the player's game starts flying on a double jump. Told with the
   AdventureSettingsPacket the game sends when someone joins (ServerNetworkHandler::_sendLevelData), its flags
   made the same way: the level's settings, then may fly (0x80) and +0xc7c (0x100). */
#define ABILITIES        0xc78   /* invulnerable, flying, mayfly, instabuild, +4 */
#define ENTITY_LEVEL     0x38
#define LEVEL_ADVENTURE  0x0d    /* AdventureSettings, 7 bytes */
#define ADVENTURE_FLAGS  0x10    /* AdventureSettingsPacket: int */
int player_allow_flight(void *p, int on) {
    static void (*packet_ctor)(void *);
    static void **vt;
    unsigned char *a = (unsigned char *)p + ABILITIES, *s, pk[0x40];
    void *level;
    unsigned flags;
    if (!p) return 0;
    if (!packet_ctor) {
        packet_ctor = (void (*)(void *))game_sym("_ZN6PacketC2Ev");
        vt = (void **)game_sym("_ZTV23AdventureSettingsPacket");
    }
    a[2] = on ? 1 : 0;
    if (!on) a[1] = 0;   /* not flying any more */
    level = *(void **)((char *)p + ENTITY_LEVEL);
    if (!packet_ctor || !vt || !level) return 0;
    s = (unsigned char *)level + LEVEL_ADVENTURE;
    flags = (s[4] ? 0x1 : 0) | (s[1] ? 0x2 : 0) | (s[2] ? 0x4 : 0) | (s[3] ? 0x8 : 0) | (s[0] ? 0 : 0x10)
          | (s[5] ? 0x20 : 0) | (s[6] ? 0x40 : 0) | (a[2] ? 0x80 : 0) | (a[4] ? 0x100 : 0);
    memset(pk, 0, sizeof(pk));
    packet_ctor(pk);
    *(void ***)pk = vt + 2;
    memcpy(pk + ADVENTURE_FLAGS, &flags, 4);
    return player_send_packet(p, pk);
}
int player_may_fly(void *p) { return p && *((unsigned char *)p + ABILITIES + 2); }
