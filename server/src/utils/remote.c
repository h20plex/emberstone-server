/*
    Query and remote console (enable-query, enable-rcon), like PocketMine.

    Query: server-list sites and tools ask "who's on, what version?" with the
    GameSpy4 protocol (0xFE 0xFD ...) on the game's own UDP port. The game's
    network layer would treat those packets as junk, so its socket reads go
    through remote_recvfrom first, which answers them and hides them from
    the game. A tool must first get a token (handshake), so a faked sender
    address can't make the server send big replies to someone else.

    Rcon: the Source RCON protocol on a TCP port (rcon.port). A client logs
    in with rcon.password, then each command runs on the main thread like a
    console command, and what the console printed is sent back.
*/
#include "server.h"
#include <pthread.h>
#include <unistd.h>
#include <errno.h>
#ifndef _WIN32
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#endif

/* ---------------- query ---------------- */

#define QUERY_NAMES 64
static pthread_mutex_t qlock = PTHREAD_MUTEX_INITIALIZER;
static struct {
    char name[64], map[64];
    int online, max, port, whitelist;
    char names[QUERY_NAMES][32];
    int n;
} info;
static unsigned int token, last_token;
static long token_time;
static int game_fd = -1;     /* the game's own UDP socket, once found */

static void new_token(void) {
    unsigned int r = 0;
    if (!nc_random(&r, sizeof(r))) r = (unsigned int)(mono_ms() * 2654435761u);
    last_token = token;
    token = r & 0x7fffffff;
    token_time = mono_ms();
}

static void name_cb(void *p, void *ctx) {
    (void)ctx;
    if (info.n < QUERY_NAMES) snprintf(info.names[info.n++], sizeof(info.names[0]), "%s", player_name(p));
}

static void query_refresh(void) {
    pthread_mutex_lock(&qlock);
    snprintf(info.name, sizeof(info.name), "%s", props.server_name);
    snprintf(info.map, sizeof(info.map), "%s", props.level_name);
    info.max = props.max_players;
    info.port = props.port;
    info.whitelist = props.white_list;
    info.n = 0;
    players_each(name_cb, NULL);
    info.online = info.n;
    if (!token_time || mono_ms() - token_time > 30000) new_token();
    pthread_mutex_unlock(&qlock);
}

static size_t put(unsigned char *out, size_t o, size_t size, const char *s) {
    size_t n = strlen(s) + 1;   /* with its 0 */
    if (o + n > size) return o;
    memcpy(out + o, s, n);
    return o + n;
}

static int is_game_socket(int fd) {
    struct sockaddr_storage a;
    socklen_t al = sizeof(a);
    if (fd == game_fd) return 1;
    if (game_fd >= 0 || getsockname(fd, (struct sockaddr *)&a, &al) != 0) return 0;
    if ((a.ss_family == AF_INET && ntohs(((struct sockaddr_in *)&a)->sin_port) == props.port) ||
        (a.ss_family == AF_INET6 && ntohs(((struct sockaddr_in6 *)&a)->sin6_port) == props.port)) {
        game_fd = fd;
        return 1;
    }
    return 0;
}

/* 1 = it was a query packet (answered or dropped) */
static int query_packet(int fd, const unsigned char *in, long len, const struct sockaddr *from, socklen_t fromlen) {
    unsigned char out[2048];
    size_t o = 0;
    char num[16];
    int i;
    if (len < 7 || in[0] != 0xfe || in[1] != 0xfd) return 0;
    if (!props.enable_query || !is_game_socket(fd)) return 0;
    out[o++] = in[2];
    memcpy(out + o, in + 3, 4); o += 4;            /* session id, as sent */
    pthread_mutex_lock(&qlock);
    if (in[2] == 0x09) {                           /* handshake: here's a token */
        snprintf(num, sizeof(num), "%u", token);
        o = put(out, o, sizeof(out), num);
    } else if (in[2] == 0x00 && len >= 11) {       /* stats */
        unsigned int t = ((unsigned int)in[7] << 24) | ((unsigned int)in[8] << 16) | ((unsigned int)in[9] << 8) | in[10];
        if (t != token && t != last_token) { pthread_mutex_unlock(&qlock); return 1; }
        if (len >= 15) {                           /* full stats (4 padding bytes) */
            static const unsigned char head[] = {'s','p','l','i','t','n','u','m',0,0x80,0};
            static const unsigned char players_head[] = {0,1,'p','l','a','y','e','r','_',0,0};
            char v[96];
            memcpy(out + o, head, sizeof(head)); o += sizeof(head);
            o = put(out, o, sizeof(out), "hostname");   o = put(out, o, sizeof(out), info.name);
            o = put(out, o, sizeof(out), "gametype");   o = put(out, o, sizeof(out), "SMP");
            o = put(out, o, sizeof(out), "game_id");    o = put(out, o, sizeof(out), "MINECRAFTPE");
            o = put(out, o, sizeof(out), "version");    o = put(out, o, sizeof(out), "0.11.1");
            snprintf(v, sizeof(v), "Emberstone Server %s", SERVER_VERSION);
            o = put(out, o, sizeof(out), "server_engine"); o = put(out, o, sizeof(out), v);
            o = put(out, o, sizeof(out), "plugins");    o = put(out, o, sizeof(out), v);
            o = put(out, o, sizeof(out), "map");        o = put(out, o, sizeof(out), info.map);
            snprintf(num, sizeof(num), "%d", info.online);
            o = put(out, o, sizeof(out), "numplayers"); o = put(out, o, sizeof(out), num);
            snprintf(num, sizeof(num), "%d", info.max);
            o = put(out, o, sizeof(out), "maxplayers"); o = put(out, o, sizeof(out), num);
            o = put(out, o, sizeof(out), "whitelist");  o = put(out, o, sizeof(out), info.whitelist ? "on" : "off");
            o = put(out, o, sizeof(out), "hostip");     o = put(out, o, sizeof(out), "0.0.0.0");
            snprintf(num, sizeof(num), "%d", info.port);
            o = put(out, o, sizeof(out), "hostport");   o = put(out, o, sizeof(out), num);
            if (o + sizeof(players_head) < sizeof(out)) { memcpy(out + o, players_head, sizeof(players_head)); o += sizeof(players_head); }
            for (i = 0; i < info.n; i++) o = put(out, o, sizeof(out), info.names[i]);
            if (o < sizeof(out)) out[o++] = 0;
        } else {                                   /* short stats */
            o = put(out, o, sizeof(out), info.name);
            o = put(out, o, sizeof(out), "SMP");
            o = put(out, o, sizeof(out), info.map);
            snprintf(num, sizeof(num), "%d", info.online); o = put(out, o, sizeof(out), num);
            snprintf(num, sizeof(num), "%d", info.max);    o = put(out, o, sizeof(out), num);
            out[o++] = (unsigned char)(info.port & 0xff);  /* little-endian here, as in the protocol */
            out[o++] = (unsigned char)(info.port >> 8);
            o = put(out, o, sizeof(out), "0.0.0.0");
        }
    } else {
        pthread_mutex_unlock(&qlock);
        return 1;
    }
    pthread_mutex_unlock(&qlock);
    sendto(fd, (const char *)out, (int)o, 0, from, fromlen);
    return 1;
}

/* every socket read the game makes comes here (the game's own recvfrom import) */
long remote_recvfrom(int fd, void *buf, size_t len, int flags, void *from, void *fromlen) {
    extern long android_recvfrom(int, void *, size_t, int, struct sockaddr *, int *);
    for (;;) {
        struct sockaddr_storage a;
        int al = sizeof(a);
        long n = android_recvfrom(fd, buf, len, flags, (struct sockaddr *)&a, &al);
        if (n >= 7 && props.enable_query && query_packet(fd, buf, n, (struct sockaddr *)&a, (socklen_t)al)) continue;
        if (from && fromlen) {
            int want = *(int *)fromlen;
            memcpy(from, &a, (size_t)(al < want ? al : want));
            *(int *)fromlen = al;
        }
        return n;
    }
}

/* ---------------- rcon ---------------- */

#define RCON_CLIENTS 4
#define RCON_MAX_BODY 4096
#define RCON_OUT 16384

typedef struct {
    char cmd[512];
    char out[RCON_OUT];
    int pending, done;
} rcon_job_t;

static pthread_mutex_t rlock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t rdone = PTHREAD_COND_INITIALIZER;
static rcon_job_t *jobs[RCON_CLIENTS];
static int listen_fd = -1, clients;
static volatile int rcon_running;

static int read_all(int fd, void *buf, size_t n) {
    size_t got = 0;
    while (got < n) {
        int r = (int)recv(fd, (char *)buf + got, (int)(n - got), 0);
        if (r <= 0) { if (r < 0 && sock_errno_intr()) continue; return 0; }
        got += (size_t)r;
    }
    return 1;
}

static int send_packet(int fd, int id, int type, const char *body, size_t blen) {
    unsigned char head[12];
    int size = (int)(blen + 10);
    unsigned char tail[2] = {0, 0};
    head[0] = size & 0xff; head[1] = (size >> 8) & 0xff; head[2] = (size >> 16) & 0xff; head[3] = (size >> 24) & 0xff;
    head[4] = id & 0xff;   head[5] = (id >> 8) & 0xff;   head[6] = (id >> 16) & 0xff;   head[7] = (id >> 24) & 0xff;
    head[8] = type & 0xff; head[9] = 0; head[10] = 0; head[11] = 0;
    return send(fd, (const char *)head, sizeof(head), MSG_NOSIGNAL) == sizeof(head) &&
           (!blen || send(fd, body, blen, MSG_NOSIGNAL) == (ssize_t)blen) &&
           send(fd, (const char *)tail, 2, MSG_NOSIGNAL) == 2;
}

static int same_password(const char *a, const char *b) {   /* takes the same time wherever they differ */
    size_t la = strlen(a), lb = strlen(b), i;
    unsigned char diff = (unsigned char)(la != lb);
    for (i = 0; i < la; i++) diff |= (unsigned char)(a[i] ^ b[i % (lb ? lb : 1)]);
    return !diff && lb > 0;
}

typedef struct { int fd; char ip[64]; } client_t;

static void *client_thread(void *arg) {
    client_t c = *(client_t *)arg;
    rcon_job_t *job = calloc(1, sizeof(rcon_job_t));
    int authed = 0, slot = -1, i;
    free(arg);
    pthread_mutex_lock(&rlock);
    for (i = 0; i < RCON_CLIENTS; i++) if (!jobs[i]) { jobs[i] = job; slot = i; break; }
    pthread_mutex_unlock(&rlock);
    while (job && slot >= 0 && rcon_running) {
        unsigned char head[12];
        char body[RCON_MAX_BODY + 2];
        int size, id, type;
        if (!read_all(c.fd, head, 4)) break;
        size = head[0] | (head[1] << 8) | (head[2] << 16) | (head[3] << 24);
        if (size < 10 || size > RCON_MAX_BODY + 10) break;
        if (!read_all(c.fd, head + 4, 8) || !read_all(c.fd, body, (size_t)size - 8)) break;
        id = head[4] | (head[5] << 8) | (head[6] << 16) | (head[7] << 24);
        type = head[8] | (head[9] << 8) | (head[10] << 16) | (head[11] << 24);
        body[size - 8] = '\0';
        if (type == 3) {                                   /* log in */
            if (same_password(body, props.rcon_password)) {
                authed = 1;
                log_good("Remote console: %s logged in", c.ip);
                send_packet(c.fd, id, 2, NULL, 0);
            } else {
                log_warn("Remote console: wrong password from %s", c.ip);
                sleep(2);                                  /* slows password guessing */
                send_packet(c.fd, -1, 2, NULL, 0);
                break;
            }
        } else if (type == 2 && authed) {                  /* run a command */
            size_t len, off = 0;
            pthread_mutex_lock(&rlock);
            snprintf(job->cmd, sizeof(job->cmd), "%s", body);
            job->out[0] = '\0';
            job->done = 0;
            job->pending = 1;
            while (!job->done && rcon_running) pthread_cond_wait(&rdone, &rlock);
            pthread_mutex_unlock(&rlock);
            len = strlen(job->out);
            do {                                           /* long replies in parts */
                size_t part = len - off > RCON_MAX_BODY ? RCON_MAX_BODY : len - off;
                if (!send_packet(c.fd, id, 0, job->out + off, part)) break;
                off += part;
            } while (off < len);
        } else {
            break;                                         /* not logged in, or unknown */
        }
    }
    if (authed) log_line("Remote console: %s left", c.ip);
    sock_close(c.fd);
    pthread_mutex_lock(&rlock);
    if (slot >= 0) jobs[slot] = NULL;
    clients--;
    pthread_mutex_unlock(&rlock);
    free(job);
    return NULL;
}

static void *listen_thread(void *arg) {
    (void)arg;
    while (rcon_running) {
        struct sockaddr_storage a;
        socklen_t al = sizeof(a);
        int fd = accept(listen_fd, (struct sockaddr *)&a, &al);
        client_t *c;
        pthread_t t;
        if (fd < 0) { if (sock_errno_intr()) continue; if (!rcon_running) break; usleep(100000); continue; }
        pthread_mutex_lock(&rlock);
        if (clients >= RCON_CLIENTS) { pthread_mutex_unlock(&rlock); sock_close(fd); continue; }
        clients++;
        pthread_mutex_unlock(&rlock);
        c = calloc(1, sizeof(client_t));
        c->fd = fd;
        if (a.ss_family == AF_INET) inet_ntop(AF_INET, &((struct sockaddr_in *)&a)->sin_addr, c->ip, sizeof(c->ip));
        else snprintf(c->ip, sizeof(c->ip), "?");
        if (pthread_create(&t, NULL, client_thread, c) == 0) pthread_detach(t);
        else { sock_close(fd); free(c); pthread_mutex_lock(&rlock); clients--; pthread_mutex_unlock(&rlock); }
    }
    return NULL;
}

/* ---------------- both ---------------- */

void remote_start(void) {
    if (props.enable_query) {
        query_refresh();
        log_line("Query is on (port %d): server-list tools can see the name, players and version", props.port);
    }
    if (props.enable_rcon) {
        struct sockaddr_in a;
        int one = 1;
        pthread_t t;
        listen_fd = socket(AF_INET, SOCK_STREAM, 0);
        memset(&a, 0, sizeof(a));
        a.sin_family = AF_INET;
        a.sin_port = htons((unsigned short)props.rcon_port);
        if (listen_fd >= 0) setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR, (const char *)&one, sizeof(one));
        if (listen_fd < 0 || bind(listen_fd, (struct sockaddr *)&a, sizeof(a)) < 0 || listen(listen_fd, 4) < 0) {
            log_err("Remote console: TCP port %d is in use, so it is off", props.rcon_port);
            if (listen_fd >= 0) sock_close(listen_fd);
            listen_fd = -1;
            return;
        }
        rcon_running = 1;
        if (pthread_create(&t, NULL, listen_thread, NULL) != 0) { rcon_running = 0; sock_close(listen_fd); listen_fd = -1; return; }
        pthread_detach(t);
        log_line("Remote console is on (TCP port %d). Keep rcon.password secret.", props.rcon_port);
    }
}

void remote_tick(void) {
    static long last;
    int i;
    if (props.enable_query && mono_ms() - last >= 1000) { last = mono_ms(); query_refresh(); }
    if (!rcon_running) return;
    for (i = 0; i < RCON_CLIENTS; i++) {
        rcon_job_t *job;
        char cmd[512];
        pthread_mutex_lock(&rlock);
        job = jobs[i];
        if (!job || !job->pending) { pthread_mutex_unlock(&rlock); continue; }
        job->pending = 0;
        snprintf(cmd, sizeof(cmd), "%s", job->cmd);
        pthread_mutex_unlock(&rlock);
        log_line("Remote console ran: %s", cmd);
        console_capture(job->out, sizeof(job->out));   /* the job stays: its client waits for done */
        command_run(NULL, cmd);
        console_capture(NULL, 0);
        pthread_mutex_lock(&rlock);
        job->done = 1;
        pthread_cond_broadcast(&rdone);
        pthread_mutex_unlock(&rlock);
    }
}

void remote_stop(void) {
    if (!rcon_running) return;
    pthread_mutex_lock(&rlock);
    rcon_running = 0;
    pthread_cond_broadcast(&rdone);
    pthread_mutex_unlock(&rlock);
    if (listen_fd >= 0) { shutdown(listen_fd, 2); sock_close(listen_fd); listen_fd = -1; }
}
