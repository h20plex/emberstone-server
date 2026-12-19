/*
    Linux / Windows differences, in one place.

    The server is written against POSIX (Linux). On Windows (mingw-w64) this
    header maps the few calls that differ; the bigger differences (crash
    reports, network addresses, the PHP process) have their own
    code in the files that use them, behind #ifdef _WIN32.
*/
#ifndef EMBERSTONE_COMPAT_H
#define EMBERSTONE_COMPAT_H

#ifdef _WIN32
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601            /* Windows 7 and newer */
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <io.h>
#include <direct.h>
#include <sys/stat.h>
#include <time.h>

#define mkdir(path, mode) mkdir(path)  /* Windows' mkdir takes no permissions */
#define lstat stat
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif
#ifndef PATH_MAX
#define PATH_MAX 260
#endif
#define sock_close closesocket
#define sock_errno_intr() (WSAGetLastError() == WSAEINTR)

static inline struct tm *nc_localtime_r(const time_t *t, struct tm *out) { return localtime_s(out, t) == 0 ? out : NULL; }
#define localtime_r nc_localtime_r

/* a full path for an existing file or folder (NULL if there's none), like POSIX realpath */
static inline char *nc_realpath(const char *path, char *out) {
    char *s;
    if (_access(path, 0) != 0 || !_fullpath(out, path, PATH_MAX)) return NULL;
    for (s = out; *s; s++) if (*s == '\\') *s = '/';
    return out;
}
#define realpath nc_realpath

#define NC_EXE_SUFFIX ".exe"
/* the game (Android i386) returns every struct through a hidden pointer and pops it itself;
   mingw returns small ones in registers. Mark game calls/hooks that return a struct with GAME_ABI
   (and build with -fpcc-struct-return) so both sides agree. */
#define GAME_ABI __attribute__((callee_pop_aggregate_return(1)))
char *strcasestr(const char *hay, const char *needle);   /* compat.c */

#else  /* Linux: nothing to map (each file includes the system headers it uses) */
#define sock_close close
#define sock_errno_intr() (errno == EINTR)
#define NC_EXE_SUFFIX ""
#define GAME_ABI
#endif

/* the path of this program itself; 1 = found */
int nc_exe_path(char *out, size_t size);
int nc_random(void *buf, size_t n);   /* secure random bytes; 0 if the system has none */
long nc_memory_kb(void);               /* memory this server uses, in KB (0 = unknown) */

#endif
