/* Block updates (PocketMine's BlockUpdateEvent).
   The game does two kinds, and both pass through one function each:
     TileSource::_neighborChanged(pos, from, id)  a block reacts to a neighbour changing (sand falls, torches drop...)
     TileTickingQueue::add(source, pos, id, delay) a block asks to be updated later (water and lava flowing, crops...)
   A plugin that cancels the event stops that one update; everything else stays the game's own.
   Plugins are only asked while one listens, since these happen very often. */
#include "../server.h"
#include "../plugin/plugins.h"
#include <stdio.h>
#include <pthread.h>

static pthread_t main_thread;   /* plugins run on the server's own thread; chunk building elsewhere isn't asked */

static void (*neighbor_orig)(void *source, const int *pos, const int *from, unsigned int id);
static void (*queue_orig)(void *queue, void *source, const int *pos, unsigned int id, int delay);
typedef struct { unsigned char id, data; } full_tile_t;   /* FullTile, as level/protect.c */
static full_tile_t (GAME_ABI *get_tile)(void *source, const int *pos);

static int ask(void *source, const int *pos) {
    char ev[64];
    full_tile_t t;
    if (!plugins_listen("blockupdate") || !source || !pthread_equal(pthread_self(), main_thread)) return 1;
    t = get_tile(source, pos);
    if (!t.id) return 1;
    snprintf(ev, sizeof(ev), "%d %d %d %d %d", pos[0], pos[1], pos[2], t.id, t.data);
    return plugins_event("blockupdate", NULL, ev);   /* Lua and PocketMine plugins */
}

static void neighbor_hook(void *source, const int *pos, const int *from, unsigned int id) {
    if (ask(source, pos)) neighbor_orig(source, pos, from, id);
}

static void queue_hook(void *queue, void *source, const int *pos, unsigned int id, int delay) {
    if (ask(source, pos)) queue_orig(queue, source, pos, id, delay);
}

void updates_install(void) {
    main_thread = pthread_self();
    get_tile = (void *)game_sym("_ZN10TileSource14getTileAndDataERK7TilePos");
    *(void **)&neighbor_orig = hook_install_stub(game_sym("_ZN10TileSource16_neighborChangedERK7TilePosS2_6TileID"), (void *)neighbor_hook);
    *(void **)&queue_orig = hook_install_stub(game_sym("_ZN16TileTickingQueue3addEP10TileSourceRK7TilePos6TileIDi"), (void *)queue_hook);
    if (!get_tile || !neighbor_orig || !queue_orig)
        log_warn("Could not hook block updates: plugins won't hear BlockUpdateEvent");
}
