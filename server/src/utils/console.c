/*
    The server window.

    Only server messages show here, with the time and colors. Everything the
    game's own code prints goes to .engine/engine.log instead, and every
    server message is added to server.log (like PocketMine). Typed lines are
    read on their own thread and handed to the main loop.
*/
#include "server.h"
#include <pthread.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <iphlpapi.h>
#else
#include <ifaddrs.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <net/if.h>
#endif

static FILE *out = NULL;    /* the real terminal */
static FILE *logf = NULL;   /* server.log */
static int color = 0;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

static FILE *con(void) { return out ? out : stdout; }

/* rcon: lines printed by the main thread while a command runs are also kept here */
static char *cap_buf;
static size_t cap_size, cap_len;
static pthread_t cap_thread;
static void cap_add(const char *r) {   /* call with lock held; drops the window's color codes */
    if (!cap_buf || !pthread_equal(cap_thread, pthread_self())) return;
    for (; *r && cap_len + 1 < cap_size; r++) {
        if (*r == '\033') { while (*r && *r != 'm') r++; if (!*r) break; continue; }
        cap_buf[cap_len++] = *r;
    }
    cap_buf[cap_len] = '\0';
}
void console_capture(char *buf, size_t size) {
    pthread_mutex_lock(&lock);
    cap_buf = buf; cap_size = size; cap_len = 0;
    if (buf && size) buf[0] = '\0';
    cap_thread = pthread_self();
    pthread_mutex_unlock(&lock);
}

#ifdef _WIN32
/* wine's console says yes to colours and UTF-8 but shows neither */
static int under_wine(void) {
    HMODULE nt = GetModuleHandleA("ntdll.dll");
    return nt && GetProcAddress(nt, "wine_get_version") != NULL;
}
#endif

void console_setup(const char *home) {
    char dir[1100], path[1200];
    int fd, saved;
    snprintf(dir, sizeof(dir), "%s/.engine", home);
    mkdir_p(dir);
    fflush(stdout);
    saved = dup(1);
    if (saved >= 0) out = fdopen(saved, "w");
    if (!out) out = stdout;
    color = isatty(fileno(out)) && !getenv("NO_COLOR");
#ifdef _WIN32
    {   /* Windows 10+ consoles show colors once asked to; older ones don't */
        HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
        DWORD mode;
        if (color && !(GetConsoleMode(h, &mode) && SetConsoleMode(h, mode | 0x0004 /* VIRTUAL_TERMINAL_PROCESSING */))) color = 0;
        if (under_wine()) color = 0;
    }
#endif
    migrate_logs(home);   /* old logs/ folder -> server.log */
    snprintf(path, sizeof(path), "%s/server.log", home);
    logf = fopen(path, "a");
    snprintf(path, sizeof(path), "%s/engine.log", dir);
    fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0 && out != stdout) { dup2(fd, 1); close(fd); }
#ifdef _WIN32
    setvbuf(stdout, NULL, _IONBF, 0);   /* Windows has no line buffering (and refuses _IOLBF with size 0) */
#else
    setvbuf(stdout, NULL, _IOLBF, 0);
#endif
}

/* the server window itself (stdout goes to .engine/engine.log: the game's own output) */
FILE *console_window(void) { return out ? out : stdout; }
int console_color(void) { return color; }
int console_utf8(void) {
#ifdef _WIN32
    return GetConsoleOutputCP() == CP_UTF8 && !under_wine();
#else
    return 1;
#endif
}

/* kind: 0 normal, 1 good (green), 2 warn (yellow), 3 error (red), 4 chat (cyan) */
static void write_line(int kind, const char *raw) {
    static const char *colors[] = {"", "\033[32m", "\033[33m", "\033[31m", "\033[36m"};
    char text[2048];
    size_t o = 0;
    for (; *raw && o < sizeof(text) - 1; raw++) {   /* game color codes (section sign + one letter) aren't for the window */
        if ((unsigned char)raw[0] == 0xc2 && (unsigned char)raw[1] == 0xa7) { raw += raw[2] ? 2 : 1; continue; }
        text[o++] = *raw;
    }
    text[o] = '\0';
    time_t t = time(NULL);
    struct tm tmv;
    char ts[16], day[16];
    localtime_r(&t, &tmv);
    strftime(ts, sizeof(ts), "%H:%M:%S", &tmv);
    strftime(day, sizeof(day), "%Y-%m-%d", &tmv);
    pthread_mutex_lock(&lock);
    if (color) fprintf(con(), "\033[90m%s\033[0m %s%s\033[0m\n", ts, colors[kind], text);
    else fprintf(con(), "[%s] %s\n", ts, text);
    fflush(con());
    if (logf) { fprintf(logf, "[%s %s] %s\n", day, ts, text); fflush(logf); }
    crash_note_line(ts, text);
    cap_add(text);
    cap_add("\n");
    pthread_mutex_unlock(&lock);
}

#define LOGGER(fn, kind) void fn(const char *fmt, ...) { \
    char buf[2048]; va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof(buf), fmt, ap); va_end(ap); \
    write_line(kind, buf); }
LOGGER(log_line, 0)
LOGGER(log_good, 1)
LOGGER(log_warn, 2)
LOGGER(log_err, 3)
LOGGER(log_chat, 4)

void console_raw(const char *fmt, ...) {
    va_list ap;
    char text[2048];
    va_start(ap, fmt);
    vsnprintf(text, sizeof(text), fmt, ap);
    va_end(ap);
    pthread_mutex_lock(&lock);
    fputs(text, con());
    fflush(con());
    cap_add(text);   /* rcon */
    pthread_mutex_unlock(&lock);
}

void console_help_title(const char *t) {
    if (color) console_raw("  \033[32m%s\033[0m\n", t);
    else console_raw("  %s\n", t);
}

void console_help_row(const char *cmd, const char *what) {
    if (color) console_raw("    \033[1m%-44s\033[0m \033[90m%s\033[0m\n", cmd, what);
    else console_raw("    %-44s %s\n", cmd, what);
}

void console_banner(void) {
    if (color) {
        console_raw("\033]0;Emberstone Server\007");   /* window title */
        console_raw("\n  \033[1;32mEmberstone Server %s\033[0m  \033[90mfor Minecraft PE 0.11.1\033[0m\n"
                    "  \033[90mType\033[0m help \033[90mfor commands,\033[0m stop \033[90mto save and quit,\033[0m credits \033[90mfor thanks.\033[0m\n"
                    "  \033[90mNot an official Minecraft product. Not approved by or associated with Mojang or Microsoft.\033[0m\n\n",
                    SERVER_VERSION);
    } else {
        console_raw("\n  Emberstone Server %s for Minecraft PE 0.11.1\n  Type help for commands, stop to save and quit, credits for thanks.\n"
                    "  Not an official Minecraft product. Not approved by or associated with Mojang or Microsoft.\n\n",
                    SERVER_VERSION);
    }
    if (logf) fprintf(logf, "Emberstone Server %s for MCPE 0.11.1\n", SERVER_VERSION);
}

/* the addresses people on the same Wi-Fi can type in */
void console_lan_addresses(int port) {
    char list[256] = "";
#ifdef _WIN32
    ULONG size = 16384;
    IP_ADAPTER_ADDRESSES *all = malloc(size), *a;
    if (all && GetAdaptersAddresses(AF_INET, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER, NULL, all, &size) == ERROR_BUFFER_OVERFLOW) {
        free(all);
        all = malloc(size);
    }
    if (all && GetAdaptersAddresses(AF_INET, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER, NULL, all, &size) == NO_ERROR) {
        for (a = all; a; a = a->Next) {
            IP_ADAPTER_UNICAST_ADDRESS *u;
            if (a->OperStatus != IfOperStatusUp || a->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
            for (u = a->FirstUnicastAddress; u; u = u->Next) {
                char ip[INET_ADDRSTRLEN];
                if (u->Address.lpSockaddr->sa_family != AF_INET) continue;
                inet_ntop(AF_INET, &((struct sockaddr_in *)u->Address.lpSockaddr)->sin_addr, ip, sizeof(ip));
                if (!strncmp(ip, "169.254.", 8)) continue;   /* no network yet */
                if (list[0]) strncat(list, ", ", sizeof(list) - strlen(list) - 1);
                strncat(list, ip, sizeof(list) - strlen(list) - 1);
            }
        }
    }
    free(all);
#else
    struct ifaddrs *ifs, *i;
    if (getifaddrs(&ifs) != 0) return;
    for (i = ifs; i; i = i->ifa_next) {
        char ip[INET_ADDRSTRLEN];
        if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET) continue;
        if (i->ifa_flags & IFF_LOOPBACK) continue;
        if (!strncmp(i->ifa_name, "docker", 6) || !strncmp(i->ifa_name, "br-", 3) ||
            !strncmp(i->ifa_name, "veth", 4) || !strncmp(i->ifa_name, "virbr", 5)) continue;
        inet_ntop(AF_INET, &((struct sockaddr_in *)i->ifa_addr)->sin_addr, ip, sizeof(ip));
        if (list[0]) strncat(list, ", ", sizeof(list) - strlen(list) - 1);
        strncat(list, ip, sizeof(list) - strlen(list) - 1);
    }
    freeifaddrs(ifs);
#endif
    if (!list[0]) return;
    log_good("Players on your Wi-Fi see it in their world list, or add it by address:");
    log_line("  %s  port %d", list, port);
}

/* ---- typed commands ---- */
#define QUEUE_SIZE 32
static char queue[QUEUE_SIZE][256];
static int q_head = 0, q_tail = 0;
static pthread_mutex_t q_lock = PTHREAD_MUTEX_INITIALIZER;

static void *input_thread(void *arg) {
    char line[256];
    (void)arg;
    while (fgets(line, sizeof(line), stdin)) {
        size_t n = strlen(line);
        while (n && (line[n - 1] == '\n' || line[n - 1] == '\r')) line[--n] = '\0';
        if (!n) continue;
        if (logf) { pthread_mutex_lock(&lock); fprintf(logf, "> %s\n", line); fflush(logf); pthread_mutex_unlock(&lock); }
        pthread_mutex_lock(&q_lock);
        if ((q_tail + 1) % QUEUE_SIZE != q_head) {
            snprintf(queue[q_tail], sizeof(queue[0]), "%s", line);
            q_tail = (q_tail + 1) % QUEUE_SIZE;
        }
        pthread_mutex_unlock(&q_lock);
    }
    return NULL;
}

void console_start_input(void) {
    pthread_t th;
    pthread_create(&th, NULL, input_thread, NULL);
    pthread_detach(th);
}

int console_pop(char *dst, size_t size) {
    int got = 0;
    pthread_mutex_lock(&q_lock);
    if (q_head != q_tail) {
        snprintf(dst, size, "%s", queue[q_head]);
        q_head = (q_head + 1) % QUEUE_SIZE;
        got = 1;
    }
    pthread_mutex_unlock(&q_lock);
    return got;
}
