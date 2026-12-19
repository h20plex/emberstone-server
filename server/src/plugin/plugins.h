#ifndef EMBERSTONE_SERVER_PLUGINS_H
#define EMBERSTONE_SERVER_PLUGINS_H

#include <stddef.h>

/* What plugins may do on the server; filled in by plugin_host.c.
   Players are passed as game pointers, looked up by name each call. */
typedef struct {
    void (*log)(const char *text);
    void (*broadcast)(const char *text);
    void *(*find)(const char *name);          /* exact name or unique start */
    const char *(*name)(void *player);
    int (*count)(void);
    void *(*at)(int index);
    void (*msg)(void *player, const char *text);
    int (*tp)(void *player, float x, float y, float z);   /* y = feet */
    int (*pos)(void *player, float *out);                 /* feet */
    int (*give)(void *player, const char *item, int count);
    void (*kick)(void *player, const char *reason);
    int (*is_op)(void *player);
    int (*mode)(void *player);                /* 1 creative, 0 survival */
    int (*set_mode)(void *player, int creative);
    long (*get_time)(void);
    void (*set_time)(long time);
} plugin_host_t;

void plugins_start(const plugin_host_t *host, const char *home);
void plugins_stop(void);                       /* saves data, "disable" event */
void plugins_reload(void);
void plugins_save(void);                       /* write every plugin's data now */
void plugins_tick(void);                       /* 20 times a second */

/* events: return 0 if a plugin cancelled it */
int plugins_event(const char *event, const char *player_name, const char *text);
void plugins_languages(const char *which);   /* "both", "lua", "php" or "none": before plugins start */

/* commands: permission 0 = everyone, 1 = op, -1 = not a plugin command */
int plugins_command_permission(const char *name);
int plugins_command(void *sender, const char *name, const char *argline);
void plugins_help(int is_op, void (*line)(void *ctx, const char *text), void *ctx);
void plugins_help_for(void *sender, void (*line)(void *ctx, const char *text), void *ctx);   /* what they may use */
void plugins_list(char *out, int size);

int plugins_chat(const char *player_name, const char *msg, char *out, size_t size);
int plugins_listen(const char *event);   /* a Lua or PocketMine plugin wants it */
int plugins_event_ex(const char *event, const char *player_name, const char *text, char *out, size_t size);

/* pocketmine.c: PocketMine (PHP) plugins in their own process */
void pm_start(const char *home);
void pm_stop(void);
void pm_reload(void);
void pm_tick(void);
void pm_after(void);   /* runs what Lua plugins queued (commands, inventories) */
int  pm_event(const char *event, const char *player, const char *text, char *out, size_t size);
int  pm_listens(const char *event);   /* a PocketMine plugin wants "move", "respawn" or "packet" */
int  pm_command_permission(const char *name);
int  pm_generate(const char *folder, int seed, const char *generator);
int  pm_command(void *sender, const char *name, const char *args);
void pm_help(int op, void (*line)(void *ctx, const char *text), void *ctx);
void pm_help_for(void *sender, void (*line)(void *ctx, const char *text), void *ctx);
void pm_list(char *out, int size);

/* plugin_host.c */
void plugins_help_console(void);
void plugins_help_player(void *player, int is_op);

#endif
