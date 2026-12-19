/* When the server program itself crashes (a bug in Emberstone or the game, not a plugin error: those are
   caught and logged), say so in the window and write crashes/crash-<date>.txt: what happened, where
   (the calls that led there), which plugins were loaded and the last lines of the log.

   This runs inside the crashed program, so it only uses what was prepared beforehand: its own stack,
   fixed buffers and plain write() calls. The world is not saved here (saving a broken program could
   damage it): the last autosave is what is kept. */
#define _GNU_SOURCE
#include "server.h"
#include <signal.h>
#include <fcntl.h>
#include <unistd.h>
#include <time.h>
#include <sys/stat.h>
#ifndef _WIN32
#include <execinfo.h>
#include <sys/syscall.h>
#endif

#define LAST_LINES 30
#define LINE_LEN   240
static char last[LAST_LINES][LINE_LEN];
static int n_last;                     /* lines written so far (the ring holds the last LAST_LINES) */
static char plugin_list[1024] = "(not loaded yet)";
static char crash_dir[1100];
#ifndef _WIN32
static char stack_mem[65536];
#endif
static int main_tid;

/* every log line passes here (console.c) */
void crash_note_line(const char *ts, const char *text) {
    snprintf(last[n_last % LAST_LINES], LINE_LEN, "[%s] %s", ts, text);
    n_last++;
}

void crash_set_plugins(const char *list) {
    snprintf(plugin_list, sizeof(plugin_list), "%s", list && *list ? list : "(none)");
}

static void put(int fd, const char *s) { if (fd >= 0 && s) { ssize_t r = write(fd, s, strlen(s)); (void)r; } }

static void write_tail(int fd) {
    int i;
    put(fd, "\nLast lines of the log:\n");
    for (i = n_last > LAST_LINES ? n_last - LAST_LINES : 0; i < n_last; i++) {
        put(fd, "  ");
        put(fd, last[i % LAST_LINES]);
        put(fd, "\n");
    }
    put(fd, "\nThe world was not saved after the crash: the last autosave is kept.\n"
            "Please send this file with a few words about what was happening.\n");
}

static void tell_window(const char *what, const char *path, int ok) {
    int win = fileno(console_window());
    put(win, "\n\033[1;31m  X The server crashed: ");
    put(win, what);
    put(win, "\033[0m\n  A crash report was written to:\n    ");
    put(win, ok ? path : "(could not write the crash report)");
    put(win, "\n  The world is as it was at the last autosave. Start the server again to go on.\n\n");
}

static int open_report(char *path, size_t size, char *stamp, size_t ssize) {
    time_t now = time(NULL);
    struct tm tmv;
    localtime_r(&now, &tmv);
    strftime(stamp, ssize, "%Y-%m-%d_%H.%M.%S", &tmv);
    snprintf(path, size, "%s/crash-%s.txt", crash_dir, stamp);
    mkdir(crash_dir, 0755);
    return open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
}

#ifdef _WIN32
/* ---- Windows: the "unhandled exception" filter ---- */
static const char *exception_name(DWORD code) {
    switch (code) {
    case EXCEPTION_ACCESS_VIOLATION:    return "access violation (read or wrote memory it shouldn't)";
    case EXCEPTION_STACK_OVERFLOW:      return "stack overflow (calls went too deep)";
    case EXCEPTION_INT_DIVIDE_BY_ZERO:  return "division by zero";
    case EXCEPTION_ILLEGAL_INSTRUCTION: return "bad instruction";
    case EXCEPTION_PRIV_INSTRUCTION:    return "bad instruction";
    }
    return "a fatal error";
}

static LONG WINAPI on_crash(EXCEPTION_POINTERS *ep) {
    static volatile LONG in_crash;
    char path[1300], buf[512], stamp[32];
    void *calls[62];
    DWORD code = ep && ep->ExceptionRecord ? ep->ExceptionRecord->ExceptionCode : 0;
    int fd, n, i, tid = (int)GetCurrentThreadId();
    if (InterlockedIncrement(&in_crash) > 1) return EXCEPTION_EXECUTE_HANDLER;
    fd = open_report(path, sizeof(path), stamp, sizeof(stamp));
    snprintf(buf, sizeof(buf), "Emberstone Server %s crashed (%s)\n", SERVER_VERSION, stamp);
    put(fd, buf);
    snprintf(buf, sizeof(buf), "Error: %s (0x%08lx) at address %p\nThread: %s (%d)\n\n", exception_name(code),
             (unsigned long)code, ep && ep->ExceptionRecord ? ep->ExceptionRecord->ExceptionAddress : NULL,
             tid == main_tid ? "main (the game tick)" : "another thread (chunks, network or plugins)", tid);
    put(fd, buf);
    put(fd, "Plugins loaded:\n  ");
    put(fd, plugin_list);
    put(fd, "\n\nWhere it happened (most recent call first; game offsets match `nm libminecraftpe.so`):\n");
    n = 0;
    if (ep && ep->ContextRecord) {   /* the crashed code's own stack: follow the saved frame pointers */
        DWORD *frame = (DWORD *)ep->ContextRecord->Ebp;
        calls[n++] = (void *)ep->ContextRecord->Eip;
        while (n < 62 && frame && !((uintptr_t)frame & 3) && !IsBadReadPtr(frame, 8)) {
            DWORD *next = (DWORD *)frame[0];
            if (!frame[1]) break;
            calls[n++] = (void *)frame[1];
            if (next <= frame) break;
            frame = next;
        }
    }
    for (i = 0; i < n; i++) {
        uintptr_t a = (uintptr_t)calls[i], gb = game_base();
        if (gb && a >= gb && a < gb + game_size()) {
            snprintf(buf, sizeof(buf), "  %p  libminecraftpe.so+0x%lx\n", calls[i], (unsigned long)(a - gb));
            put(fd, buf);
            continue;
        }
    {
        HMODULE mod = NULL;
        char name[MAX_PATH] = "?", *base;
        if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               (LPCSTR)calls[i], &mod) && mod) GetModuleFileNameA(mod, name, sizeof(name));
        base = strrchr(name, '\\');
        snprintf(buf, sizeof(buf), "  %p  %s+0x%lx\n", calls[i], mod ? (base ? base + 1 : name) : "(game file)",
                 mod ? (unsigned long)((char *)calls[i] - (char *)mod) : 0UL);
        put(fd, buf);
    }
    }
    if (ep && ep->ContextRecord && game_base()) {   /* frame pointers aren't always kept: also list game
                                                        addresses found on the stack (likely callers) */
        DWORD *sp = (DWORD *)ep->ContextRecord->Esp;
        uintptr_t gb = game_base();
        int found = 0;
        put(fd, "\nTop of the stack:\n");
        for (i = 0; i < 12 && !IsBadReadPtr(sp + i, 4); i++) {
            HMODULE mod = NULL;
            char name[MAX_PATH] = "", *base;
            if (sp[i] >= gb && sp[i] < gb + game_size()) snprintf(name, sizeof(name), "libminecraftpe.so+0x%lx", (unsigned long)(sp[i] - gb));
            else if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)(uintptr_t)sp[i], &mod) && mod) {
                char full[MAX_PATH];
                GetModuleFileNameA(mod, full, sizeof(full));
                base = strrchr(full, '\\');
                snprintf(name, sizeof(name), "%s+0x%lx", base ? base + 1 : full, (unsigned long)(sp[i] - (uintptr_t)mod));
            }
            snprintf(buf, sizeof(buf), "  [esp+0x%02x] %08lx %s\n", i * 4, (unsigned long)sp[i], name);
            put(fd, buf);
        }
        if (!IsBadReadPtr((void *)ep->ContextRecord->Eip, 16)) {
            unsigned char *c = (unsigned char *)ep->ContextRecord->Eip;
            snprintf(buf, sizeof(buf), "Bytes at the crash: %02x %02x %02x %02x %02x %02x %02x %02x\n", c[0], c[1], c[2], c[3], c[4], c[5], c[6], c[7]);
            put(fd, buf);
        }
        put(fd, "\nGame addresses on the stack (likely callers, nearest first):\n");
        for (i = 0; i < 2048 && found < 24 && !IsBadReadPtr(sp + i, 4); i++) {
            if (sp[i] >= gb && sp[i] < gb + game_size()) {
                snprintf(buf, sizeof(buf), "  [esp+0x%x]  libminecraftpe.so+0x%lx\n", i * 4, (unsigned long)(sp[i] - gb));
                put(fd, buf);
                found++;
            }
        }
        snprintf(buf, sizeof(buf), "\nRegisters: eax %08lx ebx %08lx ecx %08lx edx %08lx esi %08lx edi %08lx ebp %08lx esp %08lx\n",
                 ep->ContextRecord->Eax, ep->ContextRecord->Ebx, ep->ContextRecord->Ecx, ep->ContextRecord->Edx,
                 ep->ContextRecord->Esi, ep->ContextRecord->Edi, ep->ContextRecord->Ebp, ep->ContextRecord->Esp);
        put(fd, buf);
    }
    write_tail(fd);
    if (fd >= 0) close(fd);
    tell_window(exception_name(code), path, fd >= 0);
    return EXCEPTION_EXECUTE_HANDLER;   /* end the program */
}

void crash_install(const char *home) {
    snprintf(crash_dir, sizeof(crash_dir), "%s/crashes", home);
    main_tid = (int)GetCurrentThreadId();
    { const char *nr = getenv("NC_NO_CRASH_REPORT"); if (!nr || !*nr) SetUnhandledExceptionFilter(on_crash); }   /* set: let a debugger see it */
}

#else
static const char *signal_name(int sig) {
    switch (sig) {
    case SIGSEGV: return "SIGSEGV (read or wrote memory it shouldn't)";
    case SIGBUS:  return "SIGBUS (bad memory access)";
    case SIGFPE:  return "SIGFPE (bad arithmetic, e.g. division by zero)";
    case SIGILL:  return "SIGILL (bad instruction)";
    case SIGABRT: return "SIGABRT (the program stopped itself: a failed check)";
    }
    return "a fatal signal";
}

static void on_crash(int sig, siginfo_t *info, void *ctx) {
    static volatile int in_crash;
    char path[1300], buf[512], stamp[32];
    void *calls[64];
    int fd, n, i = 0, win = 0, tid = (int)syscall(SYS_gettid);
    (void)ctx;
    if (in_crash++) _exit(128 + sig);   /* crashed while reporting: just stop */
    fd = open_report(path, sizeof(path), stamp, sizeof(stamp));

    snprintf(buf, sizeof(buf), "Emberstone Server %s crashed (%s)\n", SERVER_VERSION, stamp);
    put(fd, buf);
    snprintf(buf, sizeof(buf), "Signal: %s at address %p\nThread: %s (%d)\n\n", signal_name(sig), info ? info->si_addr : NULL,
             tid == main_tid ? "main (the game tick)" : "another thread (chunks, network or plugins)", tid);
    put(fd, buf);
    put(fd, "Plugins loaded:\n  ");
    put(fd, plugin_list);
    put(fd, "\n\nWhere it happened (most recent call first):\n");
    n = backtrace(calls, 64);
    backtrace_symbols_fd(calls, n, fd);
    write_tail(fd);
    if (fd >= 0) close(fd);
    tell_window(signal_name(sig), path, fd >= 0);
    (void)win; (void)i;

    signal(sig, SIG_DFL);   /* end as a crash (exit code, core dump if enabled) */
    raise(sig);
}

void crash_install(const char *home) {
    static const int sigs[] = {SIGSEGV, SIGBUS, SIGFPE, SIGILL, SIGABRT};
    struct sigaction sa;
    stack_t st;
    void *warm[2];
    size_t i;
    snprintf(crash_dir, sizeof(crash_dir), "%s/crashes", home);
    main_tid = (int)syscall(SYS_gettid);
    backtrace(warm, 2);   /* loads what backtrace needs now, not during a crash */
    st.ss_sp = stack_mem;
    st.ss_size = sizeof(stack_mem);
    st.ss_flags = 0;
    sigaltstack(&st, NULL);   /* a crash from a full stack still gets reported */
    memset(&sa, 0, sizeof(sa));
    sa.sa_sigaction = on_crash;
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigemptyset(&sa.sa_mask);
    for (i = 0; i < sizeof(sigs) / sizeof(sigs[0]); i++) sigaction(sigs[i], &sa, NULL);
}
#endif
