/*
    Emberstone Server - standalone server software for Minecraft PE 0.11.1.

    It runs Mojang's own game code (libminecraftpe.so) with no window, no
    graphics and no game client: only the world, the network server and our
    server features. Source folders (laid out like PocketMine's):

      main.c                    start-up, the 20 ticks/second loop, shutdown
      engine/platform.c         answers the game's phone/screen questions headlessly
      engine/game.c             loading the game file + world, players, items
      utils/console.c           the server window: colors, server.log, typed commands
      utils/properties.c        server.properties
      utils/migrate.c           moves old server folders to the current layout
      permission/permissions.c  ops.txt (names, like PocketMine), emberstone.yml everyone-commands
      permission/access.c       white-list, bans (checked at login)
      level/protect.c           spawn-protection
      level/rules.c             world rules: difficulty, mob spawning, pvp
      player/players.c          join/leave tracking, players/<name>.json
      player/gamemode.c         per-player survival/creative
      command/commands.c        chat hook and every command
      plugin/plugins.c          Lua plugin system (plugin_bootstrap.lua)
      plugin/plugin_host.c      what plugins are allowed to do

    Server folder:
      server.properties  emberstone.yml  ops.txt  white-list.txt
      banned-players.txt  banned-ips.txt  server.log
      worlds/  players/  plugins/  (.engine/ = the game's own files)
*/
#ifndef EMBERSTONE_SERVER_H
#define EMBERSTONE_SERVER_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdint.h>
#include <time.h>
#include "utils/compat.h"
#include <ninecraft/android/android_string.h>

#define SERVER_VERSION "1.0.1"
#define MAX_PLAYERS_LIMIT 64

/* ---- main.c ---- */
const char *server_home(void);       /* folder with server.properties, worlds, ... */
const char *server_game_dir(void);   /* folder with lib/ and assets/ */
void server_request_stop(void);
void home_file(char *out, size_t size, const char *name);
void mkdir_p(const char *path);
int  apk_setup(const char *home, char *game, size_t size);   /* utils/apk.c */
int  game_file_genuine(const char *dir);                      /* is its libminecraftpe.so Mojang's original? */
int  setup_ask_apk(const char *home, char *game, size_t size); /* utils/setup.c */
int  game_version_ok(void);
void migrate_logs(const char *home);   /* utils/migrate.c */
void migrate_files(void);
long mono_ms(void);

/* ---- console.c ---- */
void console_setup(const char *home);     /* before anything prints */
void console_banner(void);
void console_start_input(void);
int  console_pop(char *out, size_t size); /* a line typed in the window */
void log_line(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void log_good(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void log_warn(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void log_err(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void log_chat(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void console_raw(const char *fmt, ...) __attribute__((format(printf, 1, 2)));   /* no time stamp */
void console_help_title(const char *title);
void console_help_row(const char *cmd, const char *what);
void console_lan_addresses(int port);

/* ---- platform.c ---- */
void platform_link_setup(void);
void *platform_create(void (*app_platform_ctor)(void *));   /* returns the AppPlatform */

/* ---- game.c ---- */
int   game_load(void);                    /* 0 = ok */
void *game_sym(const char *name);
struct timespec;
int   game_nanosleep(const struct timespec *want, struct timespec *left);
void  game_background_work(void);         /* chunk loading etc., every loop */

typedef struct { void *target; unsigned char orig[5], jump[5]; } hook_t;
int  hook_install(hook_t *h, void *target, void *fn);
void hook_set(hook_t *h, int on);         /* 0 = call the original */
void *hook_install_stub(void *target, void *fn);   /* stays hooked; returns the original to call (thread-safe) */
void patch_bytes(void *addr, const void *bytes, size_t size, int executable);

int   world_start(const char *folder, const char *name, int seed, int creative, int port, int max_players);
void  world_tick(void);
void  world_edits_tick(void);                     /* plugin block changes waiting for their chunk */
int   world_grow_tree(int x, int y, int z, int kind);
int   world_hold_teleport(void *p, int world, int cross, float x, float y, float z, int look, float yaw, float pitch);
void  world_save(void);
void  world_close(void);
void *world_level(void);
void *world_handler(void);                /* ServerNetworkHandler */
/* more worlds (engine/game.c + level/worlds.c); index 0 = the main world */
#define MAX_WORLDS 32
int   world_count(void);
void *world_level_at(int i);
const char *world_folder_at(int i);
int   world_find(const char *folder);             /* index or -1 */
int   world_index_of_level(void *level);
int   world_load(const char *folder, int create, int seed, int generator);   /* index or -1 */
int   world_load_gen(const char *folder, int create, int seed, int generator, const char *cls, const char *options);

/* ---- generate.c: void worlds and plugins' world generators ---- */
enum { GEN_VOID = 3, GEN_PLUGIN = 4 };
/* lua_gen.c: world generators in Lua plugins */
void lua_gen_register(const char *name, const char *path);
void lua_gen_clear(void);
void lua_gen_started(void);
int  lua_gen_chunk(const char *name, int seed, const char *options, int cx, int cz, unsigned char *ids, unsigned char *data);
void generate_install(void);
int  generate_prepare(const char *folder, int create, int kind, int seed, const char *cls, const char *options);
void generate_done(void);
void generate_forget(void *level);
const char *generate_kind_of(void *level);       /* NULL = the game's own; "void"; or the plugin's class */
void generate_socket_path(char *out, size_t size);
int   players_in_level(void *level, void (*fn)(void *p, void *ctx), void *ctx);
void  worlds_install(void);
void  worlds_attach(void *level, int index);
void  worlds_context(void *level);                /* broadcasts go to this level's players (NULL = main) */
void  worlds_events_done(void);
void  worlds_tick_end(void);                  /* queued world moves happen here */
int   player_world(void *p);                      /* index of the world they are in */
int   player_move_world(void *p, int world, float x, float y, float z);
void  player_land_later(void *p, float x, float z);   /* after a teleport to y 127+: down onto the ground */
int   world_creative(void);               /* the world's own mode */
void  world_set_creative(int creative);   /* for after a restart */
int   world_time(void);
void  world_set_time(int t);
void  world_set_name(const char *name);

const char *player_name(void *p);
int   players_each(void (*fn)(void *p, void *ctx), void *ctx);   /* returns count */
int   players_online(void);
int   player_in_world(void *p);
void *player_find(const char *name);      /* exact, or a unique start */
void *player_from_guid(void *guid);
void *player_guid(void *p);
void  player_feet(void *p, float out[3]);
unsigned long long player_entity_id(void *p);
int   player_send_packet(void *p, void *pk);   /* a game-made Packet */
int   player_allow_flight(void *p, int on);   /* Abilities may fly, told to their game */
int   player_may_fly(void *p);
int   player_send_raw(void *p, const unsigned char *data, int len);   /* wire format, id first */
int  player_set_skin(void *p, int slim, const unsigned char *data, int len);   /* 8192 or 16384 RGBA bytes */
const unsigned char *player_skin(void *p, int *len, int *slim);
void  player_facing(void *p, float *yaw, float *pitch);   /* degrees */
int   player_health(void *p);
int   player_send_game_type(void *p, int creative);
/* player/inventory_guard.c: "nothing from nothing" for Survival inventories */
int   inv_guard_slot(void *p, int window, int slot, void *item);   /* 1 = store it */
int   inv_guard_drop(void *p, void *item);                         /* 1 = allow */
void  inv_guard_tick(void);
void  inv_guard_install(void);
/* player/move_guard.c: movement, reach and mining checks */
void  move_guard_install(void);
void  move_guard_grace(void *p);                     /* the server moved them */
/* drops.c: what broken blocks drop (BlockBreakEvent getDrops / setDrops) */
void  drops_install(void);
int   drops_preview(void *p, int x, int y, int z, int id, int data, char *out, size_t size);
void  drops_skip(int on);
int   drops_game_decides(int id);
void  drops_drop(void *p, int x, int y, int z, const char *list);
int   item_exists(int id, int aux);
/* spawns.c: each player's own respawn point (Player::setSpawn, /spawnpoint, beds) */
void  spawns_install(void);
int   player_spawn_get(const char *name, char *world, size_t size, int *x, int *y, int *z);
void  player_spawn_set(const char *name, const char *world, int x, int y, int z, int bed);   /* world NULL: none */
int   player_spawn_line(const char *name, char *out, size_t size);
void  spawns_entered(void *p);          /* joined, or moved into a world */
void  spawns_before_respawn(void *p);
void  spawns_after_respawn(void *p);
void move_guard_teleported(void *p, float x, float y, float z);   /* feet */
int   move_guard_reach(void *p, int x, int y, int z); /* 1 = allowed */
int   move_guard_break(void *p, int x, int y, int z); /* 1 = allowed */
void  packet_guard_install(void);   /* player/packet_guard.c */
void  packet_guard_started_using(void *p);   /* eating timer */
void  player_fill_hotbar(void *p);    /* live mode switch, no rejoin */
void  player_send_inventory(void *p);                     /* fix their screen after a refused action */                             /* 0-20 */
int   player_teleport(void *p, float x, float y, float z);
int   player_teleport_look(void *p, float x, float y, float z, float yaw, float pitch);
int   player_show_to(void *viewer, void *target);
int   entity_fire_ticks(void *e);
void  entity_set_fire_ticks(void *e, int ticks);
int   player_hurt_by_plugin(void *p, int damage, int pm_cause);  /* level/rules.c */          /* AddPlayer of target, to viewer only */
void  player_message(void *p, const char *text);
void  player_kick(void *p, const char *reason);
int   player_ip(void *p, char *out, size_t size);        /* "1.2.3.4"; 0 if unknown */
void  connection_kick(void *guid, const char *reason);   /* before they have a player */
int   connection_ip(void *guid, char *out, size_t size);
int   player_give(void *p, int id, int count, int aux);   /* how many given */
int   item_lookup(const char *name, int *id, int *aux);
int   item_describe(int id, int aux, char *name, size_t size, int *max_stack);   /* the game's name, stack size; 0 = no such item */
int   item_exists(int id, int aux);
void  broadcast(const char *text);
void  broadcast_raw(const char *text);
void  broadcast_chat(const char *name, const char *text);   /* "<name> text" */   /* no "<Server>" in front */
int   world_seed(void);
int   world_set_spawn(int x, int y, int z);
int   world_set_spawn_of(int world, int x, int y, int z);
int   world_unload(int world);   /* players go to the main world, then it is saved and closed */
int   world_day_cycle(int on);                 /* time start / stop */
int   world_day_cycle_of(int w, int on);
int   world_time_stopped(int w);
int   world_shown_time(int w);
int   player_set_spawn(void *p, int x, int y, int z);
int   player_kill(void *p);
int   player_set_health(void *p, int h);
int   effect_lookup(const char *text, const char **name);   /* id, or -1 */
int   player_effect(void *p, int id, int ticks, int amplifier);
int   player_clear_effects(void *p);
int   entity_set_name_tag(void *e, const char *name);
int   entity_data_byte(void *e, int id);              /* synched data byte, -1 if none */
int   entity_set_data_byte(void *e, int id, int value);

/* main.c: for /status, /timings, /save-on|off */
extern int autosave_on;
typedef struct { long ticks, slow; double world_ms, plugin_ms, max_ms; long since; } tick_stats_t;
extern tick_stats_t tick_stats;
extern long server_started;
extern double ticks_per_second;
/* every entity (mobs, items, arrows, players...): type = game entity type id;
   0x800 bit = monster, 0x1000 = animal, 0x2000 = water animal */
int   entities_each(void (*fn)(void *e, int type, void *ctx), void *ctx);
int   entities_counted(void);           /* the game's own count, for checking */

/* ---- properties.c ---- */
typedef struct {
    char server_name[64];
    int  port;
    int  max_players;
    char level_name[64];
    char level_seed[64];
    int  gamemode;          /* for new worlds */
    int  level_type;        /* new worlds: 0 old (limited), 1 infinite, 2 flat */
    int  difficulty;        /* 0 peaceful, 1 easy, 2 normal, 3 hard */
    int  spawn_mobs;        /* monsters spawn by themselves */
    int  spawn_animals;     /* animals spawn by themselves */
    int  white_list;        /* only white-list.txt names (and ops) may join */
    int  pvp;               /* players can hurt each other */
    int  spawn_protection;  /* blocks around spawn only ops can change; 0 = off */
    int  force_gamemode;    /* everyone joins in `gamemode`, ignoring their own modes */
    char plugins[64];       /* which plugins load: both, lua, php or none */
    int  allow_flight;      /* Survival players may fly */
    char join_message[256]; /* told to each player who joins */
    int  enable_query;      /* GameSpy4 query on the game port */
    int  enable_rcon;       /* remote console (TCP) */
    int  rcon_port;
    char rcon_password[64];
} properties_t;
extern properties_t props;
void properties_load(void);
void properties_save(void);             /* after a command changed props */
int  properties_set(const char *key, const char *val);   /* 1 done, 0 kept (not used), -1 bad value */
int  properties_get(const char *key, char *out, size_t size);
int  seed_from_text(const char *s);
FILE *console_window(void);
int console_color(void);   /* the window shows colours */
int console_utf8(void);    /* the window shows UTF-8 characters (box lines, arrows) */
/* crash.c: a report when the server program itself crashes */
void crash_install(const char *home);
void crash_note_line(const char *ts, const char *text);
void crash_set_plugins(const char *list);
int  setup_first_run(char *op_name, size_t op_size);
uintptr_t game_base(void);               /* game.c: the game file's place in memory */
size_t game_size(void);
/* remote.c: query (server-list tools) + rcon (remote console) */
void remote_start(void);                 /* after the world is up */
void remote_tick(void);                  /* main loop: runs rcon commands, refreshes query info */
void remote_stop(void);
long remote_recvfrom(int fd, void *buf, size_t len, int flags, void *from, void *fromlen);   /* the game's socket reads */
/* console.c: what the console prints while a command runs (rcon replies) */
void console_capture(char *buf, size_t size);   /* buf NULL = stop */   /* utils/setup.c: 1 = asked and saved */

/* ---- permissions.c ---- */
void permissions_load(void);
int  op_find(const char *name);
int  op_add(const char *name);
int  op_remove(const char *name);
int  op_count(void);
const char *op_name(int i);
int  is_op(void *p);                            /* NULL (console) = yes */
int  may_use(void *p, const char *cmd);         /* has emberstone.command.<cmd> */
int  has_permission(void *p, const char *node); /* NULL (console) = yes; else what a plugin set, else the default */
void permissions_set_player(const char *player, const char *list);   /* "node=1 node=0 ..."; "*" = forget all */
int  permission_nodes(char *out, size_t size);  /* "node\tdefault" ... (default "true" / "op") */
const char *allowed_list(void);

/* ---- access.c: whitelist + bans ---- */
void access_load(void);
void access_install(void);
int  access_command(void *sender, int argc, char **argv, const char *rest);   /* 1 = handled */
int  access_list_text(const char *which, char *out, size_t size);           /* "whitelist", "bans", "ipbans" */

/* ---- protect.c: spawn-protection ---- */
int  protect_denies(void *p, int x, int y, int z);   /* 1 = not allowed to change this block */
void protect_resend(void *p, int x, int y, int z);   /* undo what their screen shows */
void protect_tell(void *p);
void protect_describe(void);           /* start-up log line */
int  block_at(void *p, int x, int y, int z, int *data);   /* block id near a player */
int  world_spawn(int out[3]);
int  world_spawn_of(int world, int out[3]);
int  region_block(void *region, int x, int y, int z, int *data);
extern int plugin_world;                 /* the world a plugin call is about (0 = main) */
void *world_region(int w);
void player_set_look(void *p, float yaw, float pitch);
void *plugin_region(void);
int  world_time_of(int world);
void world_set_time_of(int world, int t);

/* ---- players.c ---- */
void players_update(void);              /* every second: joins, leaves, files */
void players_save_all(int online);

/* ---- commands.c ---- */
void commands_install(void);
void command_run(void *sender, const char *text);   /* sender NULL = console */
void command_release(const char *name);             /* a plugin's command takes this name over */
int  commands_list(char *out, size_t size);
int  command_count(void);
const char *command_name(int i);
void reply(void *p, const char *fmt, ...) __attribute__((format(printf, 2, 3)));

/* ---- gamemode.c ---- */
void gamemode_install(void);
void gamemode_load(void);
int  gamemode_of(void *p);              /* 1 creative, 0 survival, -1 world's */
int  gamemode_of_name(const char *name);
int  gamemode_stored(const char *name);  /* own mode, ignoring force-gamemode; -1 none */
int  player_file(char *out, size_t size, const char *player);   /* players/<name>.json */
void gamemode_set(const char *name, int creative);
int  gamemode_apply(void *p);           /* asks them to rejoin; 1 if done */
int  gamemode_special(void *p);         /* 2 adventure, 3 spectator (plugins), else 0 */
int  gamemode_special_of_name(const char *name);
void gamemode_set_special(const char *name, int mode);   /* 0 clears */
/* engine/plugin_api.c: what plugins change */
void plugin_api_install(void);
int  world_set_block(int x, int y, int z, int id, int data);
int  world_block(int x, int y, int z, int *data);
void *player_any(void);                 /* someone online (their view of the world), or NULL */
int  block_light_at(void *p, int x, int y, int z, int sky);   /* 0-15, sky or block light */
int  player_slot_get(void *p, int slot, int *id, int *count, int *aux);   /* PocketMine slots 0-35 */
int  player_slot_set(void *p, int slot, int id, int count, int aux);      /* id 0 = empty */
int  player_hand(void *p, int *id, int *count, int *aux);
int  item_info(const void *item, int *id, int *count, int *aux);           /* 0 if empty */
int  player_armor_set(void *p, int slot, int id, int aux);                /* 0 helmet .. 3 boots */
int  player_armor_get(void *p, int slot, int *id, int *aux);
void player_inventory_clear(void *p);
int   player_held_index(void *p);           /* hotbar place 0-8 */
void  player_set_held_index(void *p, int i);
void  player_inventory_keep(void *p);       /* before a death that keeps items: put them aside */
void  player_inventory_give_back(void *p);  /* ... and after it */
int  sign_get_text(int x, int y, int z, char lines[4][128]);
int  sign_set_text(int x, int y, int z, const char *const lines[4]);
int  world_chunk_ready(int w, int x, int z);
void entity_feet(void *e, float out[3]);   /* loaded? (else it is asked for) */

/* ---- mobs.c: the game's own creatures for plugins ---- */
unsigned long long mob_spawn(int w, int type, float x, float y, float z, float yaw, float pitch);   /* id or 0 */
void *mob_find(int w, unsigned long long id);
int  entity_type_of(void *e);
int  mob_health(void *e);
void mob_set_health(void *e, int h);
void mob_move(void *e, float x, float y, float z, float yaw, float pitch);
void mob_remove(void *e);
unsigned long long mob_move_world(void *e, int w, float x, float y, float z, float yaw, float pitch);   /* new id or 0 */
int  mob_hurt(void *e, int damage, int pm_cause);
int  mobs_list(int w, char *out, size_t size);

int  sign_text_queued(int x, int y, int z, const char *const lines[4]);   /* after the plugin's queued blocks */
int  signs_list(char *out, size_t size);
void chests_install(void);
int  chest_slot_set(int x, int y, int z, int half, int slot, int id, int count, int aux);
int  chest_items(int x, int y, int z, int half, char *out, size_t size);   /* size or -1 */
int  chests_list(char *out, size_t size);

/* ---- rules.c: world rules from server.properties ---- */
void rules_install(void);               /* after game_load */
void updates_install(void);             /* after game_load: BlockUpdateEvent */
void rules_world_ready(void);           /* after world_start */
const char *difficulty_name(int d);
int  difficulty_parse(const char *s);  /* -1 if not a difficulty */
void rules_set_difficulty(int d);
void rules_report_mobs(void *sender);

/* ---- plugin_host.c ---- */
void plugins_begin(void);

#endif
