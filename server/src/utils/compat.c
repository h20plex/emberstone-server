/* Linux / Windows differences: the bits that need more than a #define (see compat.h) */
#define _CRT_RAND_S   /* Windows: rand_s(), the system's secure random numbers */
#include "server.h"
#include "compat.h"

#ifdef _WIN32
#include <ctype.h>
#include <psapi.h>

char *strcasestr(const char *hay, const char *needle) {
    size_t n = strlen(needle);
    if (!n) return (char *)hay;
    for (; *hay; hay++) if (!_strnicmp(hay, needle, n)) return (char *)hay;
    return NULL;
}

int nc_exe_path(char *out, size_t size) {
    DWORD n = GetModuleFileNameA(NULL, out, (DWORD)size);
    char *s;
    if (!n || n >= size) return 0;
    for (s = out; *s; s++) if (*s == '\\') *s = '/';
    return 1;
}

int nc_random(void *buf, size_t n) {
    unsigned char *b = (unsigned char *)buf;
    unsigned int r;
    size_t i;
    for (i = 0; i < n; i++) {
        if (rand_s(&r) != 0) return 0;
        b[i] = (unsigned char)r;
    }
    return 1;
}

long nc_memory_kb(void) {
    PROCESS_MEMORY_COUNTERS pmc;
    return GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc)) ? (long)(pmc.WorkingSetSize / 1024) : 0;
}

#else
#include <unistd.h>

int nc_exe_path(char *out, size_t size) {
    ssize_t n = readlink("/proc/self/exe", out, size - 1);
    if (n <= 0) return 0;
    out[n] = '\0';
    return 1;
}

int nc_random(void *buf, size_t n) {
    FILE *u = fopen("/dev/urandom", "rb");
    int ok = u && fread(buf, 1, n, u) == n;
    if (u) fclose(u);
    return ok;
}

long nc_memory_kb(void) {
    char line[256];
    long kb = 0;
    FILE *f = fopen("/proc/self/status", "r");
    if (!f) return 0;
    while (fgets(line, sizeof(line), f)) if (!strncmp(line, "VmRSS:", 6)) kb = atol(line + 6);
    fclose(f);
    return kb;
}
#endif
