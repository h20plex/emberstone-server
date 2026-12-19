/*
    First-launch game setup from the owner's own APK.

    Emberstone Server never ships Mojang's files. Whoever runs a server gives it
    their own Minecraft PE 0.11.1 APK (x86); the server unpacks what it needs
    (lib/x86/libminecraftpe.so and assets/) into .engine/game/.

    The game file is program code that runs on the owner's computer, so it must
    be Mojang's own and untouched. Every APK carries a list of its files with a
    fingerprint (SHA-1) of each, signed by Mojang (META-INF/MANIFEST.MF). We know
    the fingerprint of the genuine list for 0.11.1 x86 (from an APK whose Mojang
    signature was checked), so: the APK's list must be exactly that one, and every
    file we unpack must match its line in it. A changed file, or a changed list,
    is refused. On every start the game file is checked again.
*/
#include "server.h"
#include <dirent.h>
#include <sys/stat.h>
#include <zlib.h>
#include <strings.h>
#include <time.h>

#define ZIP_EOCD     0x06054b50
#define ZIP_CENTRAL  0x02014b50
#define ZIP_LOCAL    0x04034b50
#define LIB_ENTRY    "lib/x86/libminecraftpe.so"
#define MANIFEST     "META-INF/MANIFEST.MF"

/* Minecraft PE 0.11.1 (version code 780110102), x86, signed by Mojang AB
   (certificate SHA-256 31:BE:40:09:6F:93:1C:D7:F1:1D:5E:26:2D:2B:2C:43:7C:44:38:5F:B4:EC:BC:10:13:D9:5A:74:35:81:6F:9C) */
#define GENUINE_MANIFEST_SHA1 "OA57AFByh7qruETzdPw35pW6QrI="
#define GENUINE_LIB_SHA1      "gkKAF3frrp0LUKl1I4u9vdGH8Jw="

int nc_sha1(const unsigned char *m, size_t len, unsigned char *out);   /* plugin/lua_lib.c */

static char why[300];   /* the reason the last APK was refused */
const char *apk_why(void) { return why; }

static unsigned rd16(const unsigned char *p) { return p[0] | p[1] << 8; }
static unsigned rd32(const unsigned char *p) { return p[0] | p[1] << 8 | p[2] << 16 | (unsigned)p[3] << 24; }

static void sha1_b64(const unsigned char *m, size_t len, char out[32]) {
    static const char T[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    unsigned char d[21] = {0};
    int i, o = 0;
    nc_sha1(m, len, d);
    for (i = 0; i < 21; i += 3) {
        unsigned v = d[i] << 16 | d[i + 1] << 8 | d[i + 2];
        out[o++] = T[v >> 18 & 63]; out[o++] = T[v >> 12 & 63];
        out[o++] = T[v >> 6 & 63];  out[o++] = T[v & 63];
    }
    out[27] = '=';   /* 20 bytes: 27 characters and one '=' */
    out[28] = '\0';
}

static int wanted(const char *name) {
    if (strstr(name, "..") || name[0] == '/') return 0;   /* never write outside the folder */
    return !strcmp(name, LIB_ENTRY) || (!strncmp(name, "assets/", 7) && name[strlen(name) - 1] != '/');
}

static void mkdirs_for(const char *path) {
    char tmp[1400], *s;
    snprintf(tmp, sizeof(tmp), "%s", path);
    for (s = tmp + 1; *s; s++) if (*s == '/') { *s = '\0'; mkdir(tmp, 0755); *s = '/'; }
}

/* one entry into memory: stored (0) or deflated (8). The caller frees it. */
static unsigned char *read_entry(FILE *f, long local_off, unsigned method, unsigned long csize, unsigned long usize) {
    unsigned char h[30], *in, *out;
    int ok = 0;
    if (fseek(f, local_off, SEEK_SET) || fread(h, 1, 30, f) != 30 || rd32(h) != ZIP_LOCAL) return NULL;
    if (fseek(f, local_off + 30 + rd16(h + 26) + rd16(h + 28), SEEK_SET)) return NULL;
    if (!(in = malloc(csize ? csize : 1))) return NULL;
    if (!(out = malloc(usize ? usize : 1))) { free(in); return NULL; }
    if (fread(in, 1, csize, f) == csize) {
        if (method == 0 && csize == usize) { memcpy(out, in, usize); ok = 1; }
        else if (method == 8) {
            z_stream z;
            memset(&z, 0, sizeof(z));
            if (inflateInit2(&z, -MAX_WBITS) == Z_OK) {
                z.next_in = in; z.avail_in = (uInt)csize;
                z.next_out = out; z.avail_out = (uInt)usize;
                ok = inflate(&z, Z_FINISH) == Z_STREAM_END && z.total_out == usize;
                inflateEnd(&z);
            }
        }
    }
    free(in);
    if (!ok) { free(out); return NULL; }
    return out;
}

/* the SHA-1 the manifest gives for `name` (lines are wrapped at 72 bytes, continued after a space) */
static int manifest_digest(const char *mf, const char *name, char out[32]) {
    const char *p = mf;
    char cur[1200];
    while ((p = strstr(p, "Name: "))) {
        size_t n = 0;
        p += 6;
        for (;;) {   /* the name, joining wrapped lines */
            while (*p && *p != '\r' && *p != '\n' && n < sizeof(cur) - 1) cur[n++] = *p++;
            if (*p == '\r') p++;
            if (*p == '\n') p++;
            if (*p == ' ') { p++; continue; }
            break;
        }
        cur[n] = '\0';
        if (strcmp(cur, name)) continue;
        if (strncmp(p, "SHA1-Digest: ", 13)) return 0;
        p += 13;
        for (n = 0; p[n] && p[n] != '\r' && p[n] != '\n' && n < 31; n++) out[n] = p[n];
        out[n] = '\0';
        return 1;
    }
    return 0;
}

#define REFUSE(...) do { snprintf(why, sizeof(why), __VA_ARGS__); goto fail; } while (0)

/* checks the APK and unpacks it into dest. 1 = done; 0 = refused (apk_why() says why) */
static int unpack_apk(const char *apk, const char *dest) {
    unsigned char buf[65557], *e = NULL, ch[46], *data = NULL;
    char name[1024], out[1400], got_sum[32], want_sum[32], *mf = NULL;
    FILE *f = fopen(apk, "rb");
    long size, start, cd_off, pos;
    unsigned n, i, got = 0, has_lib = 0, has_arm = 0;
    size_t len;
    why[0] = '\0';
    if (!f) { snprintf(why, sizeof(why), "can't open that file"); return 0; }
    fseek(f, 0, SEEK_END);
    size = ftell(f);
    start = size > (long)sizeof(buf) ? size - (long)sizeof(buf) : 0;
    fseek(f, start, SEEK_SET);
    len = fread(buf, 1, sizeof(buf), f);
    for (i = (unsigned)(len >= 22 ? len - 22 : 0) + 1; i-- > 0;) if (rd32(buf + i) == ZIP_EOCD) { e = buf + i; break; }
    if (!e) REFUSE("it isn't an APK file");
    n = rd16(e + 10);
    cd_off = (long)rd32(e + 16);
    /* first pass: x86 code? and the signed file list */
    for (pos = cd_off, i = 0; i < n; i++) {
        unsigned nl, xl, cl;
        if (fseek(f, pos, SEEK_SET) || fread(ch, 1, 46, f) != 46 || rd32(ch) != ZIP_CENTRAL) break;
        nl = rd16(ch + 28); xl = rd16(ch + 30); cl = rd16(ch + 32);
        if (nl < sizeof(name) && fread(name, 1, nl, f) == nl) {
            name[nl] = '\0';
            if (!strcmp(name, LIB_ENTRY)) has_lib = 1;
            if (!strncmp(name, "lib/armeabi", 11)) has_arm = 1;
            if (!strcmp(name, MANIFEST) && !mf) {
                unsigned long us = rd32(ch + 24);
                mf = (char *)read_entry(f, (long)rd32(ch + 42), rd16(ch + 10), rd32(ch + 20), us);
                if (mf) {
                    sha1_b64((unsigned char *)mf, us, got_sum);
                    { char *t = realloc(mf, us + 1); if (t) { mf = t; mf[us] = '\0'; } else { free(mf); mf = NULL; } }
                }
            }
        }
        pos += 46 + nl + xl + cl;
    }
    if (!has_lib) {
        if (has_arm) REFUSE("this is the phone (ARM) version. Emberstone Server needs the x86 version of Minecraft PE 0.11.1");
        REFUSE("there is no x86 Minecraft PE game inside it");
    }
    if (!mf) REFUSE("it has no Mojang signature (META-INF/MANIFEST.MF): it was rebuilt or changed by someone");
    if (strcmp(got_sum, GENUINE_MANIFEST_SHA1))
        REFUSE("it isn't Mojang's original Minecraft PE 0.11.1 x86 (its signed file list is different): a changed copy, or another version");
    log_line("Its file list is Mojang's signed one for 0.11.1 (x86). Checking and unpacking each file (first start only)...");
    for (pos = cd_off, i = 0; i < n; i++) {
        unsigned nl, xl, cl, method;
        unsigned long csize, usize, loff;
        FILE *o;
        if (fseek(f, pos, SEEK_SET) || fread(ch, 1, 46, f) != 46 || rd32(ch) != ZIP_CENTRAL) break;
        method = rd16(ch + 10); csize = rd32(ch + 20); usize = rd32(ch + 24);
        nl = rd16(ch + 28); xl = rd16(ch + 30); cl = rd16(ch + 32); loff = rd32(ch + 42);
        pos += 46 + nl + xl + cl;
        if (nl >= sizeof(name) || fread(name, 1, nl, f) != nl) continue;
        name[nl] = '\0';
        if (!wanted(name)) continue;
        if (!manifest_digest(mf, name, want_sum)) REFUSE("%s isn't in Mojang's signed file list: something was added", name);
        if (!(data = read_entry(f, (long)loff, method, csize, usize))) REFUSE("%s is damaged and can't be unpacked", name);
        sha1_b64(data, usize, got_sum);
        if (strcmp(got_sum, want_sum)) REFUSE("%s was changed after Mojang signed it", name);
        snprintf(out, sizeof(out), "%s/%s", dest, name);
        mkdirs_for(out);
        if (!(o = fopen(out, "wb")) || fwrite(data, 1, usize, o) != usize) { if (o) fclose(o); REFUSE("could not write %s (is the disk full?)", out); }
        fclose(o);
        free(data);
        data = NULL;
        got++;
    }
    fclose(f);
    free(mf);
    log_good("Unpacked %u game files into .engine/game/ (every one matches Mojang's signature)", got);
    return 1;
fail:
    free(data);
    free(mf);
    fclose(f);
    return 0;
}

/* unpack into .engine/game.new, then put it in place: a failed or half-done unpack is never used */
int apk_install(const char *apk, const char *home, char *game, size_t size) {
    char dest[1200], tmp[1200], old[1300];
    snprintf(dest, sizeof(dest), "%s/.engine/game", home);
    snprintf(tmp, sizeof(tmp), "%s/.engine/game.new", home);
    mkdir_p(tmp);
    if (!unpack_apk(apk, tmp)) return 0;
    if (access(dest, F_OK) == 0) {   /* an old copy that didn't pass the check: keep it aside, don't delete */
        snprintf(old, sizeof(old), "%s/.engine/game.old-%ld", home, (long)time(NULL));
        rename(dest, old);
    }
    if (rename(tmp, dest) != 0) { snprintf(why, sizeof(why), "could not move the game into %s", dest); return 0; }
    snprintf(game, size, "%s", dest);
    return 1;
}

/* the first *.apk in a folder ("" if none) */
int apk_find(const char *dir, char *out, size_t size) {
    DIR *d;
    struct dirent *ent;
    out[0] = '\0';
    if (!(d = opendir(dir))) return 0;
    while ((ent = readdir(d))) {
        size_t l = strlen(ent->d_name);
        if (l > 4 && !strcasecmp(ent->d_name + l - 4, ".apk")) { snprintf(out, size, "%s/%s", dir, ent->d_name); break; }
    }
    closedir(d);
    return out[0] != '\0';
}

/* Finds the game for this server folder: .engine/game/ if it was unpacked
   before, otherwise the first *.apk in the server folder. */
int apk_setup(const char *home, char *game, size_t size) {
    char dest[1200], lib[1300], apk[1400];
    snprintf(dest, sizeof(dest), "%s/.engine/game", home);
    snprintf(lib, sizeof(lib), "%s/%s", dest, LIB_ENTRY);
    if (access(lib, R_OK) == 0) {
        if (game_file_genuine(dest)) { snprintf(game, size, "%s", dest); return 1; }
        log_err("The game file in .engine/game/ isn't Mojang's original any more (it was changed), so it isn't used.");
    }
    if (!apk_find(home, apk, sizeof(apk))) return 0;
    if (apk_install(apk, home, game, size)) return 1;
    log_err("Can't use %s: %s.", strrchr(apk, '/') + 1, why);
    return 0;
}

/* is <dir>/lib/x86/libminecraftpe.so exactly Mojang's? (checked on every start) */
int game_file_genuine(const char *dir) {
    char path[1300], sum[32];
    unsigned char *data;
    long n;
    FILE *f;
    snprintf(path, sizeof(path), "%s/%s", dir, LIB_ENTRY);
    if (!(f = fopen(path, "rb"))) return 0;
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n <= 0 || !(data = malloc((size_t)n))) { fclose(f); return 0; }
    if (fread(data, 1, (size_t)n, f) != (size_t)n) { free(data); fclose(f); return 0; }
    fclose(f);
    sha1_b64(data, (size_t)n, sum);
    free(data);
    return !strcmp(sum, GENUINE_LIB_SHA1);
}

/* after loading: is this really 0.11.1? */
int game_version_ok(void) {
    const int *major = (const int *)game_sym("_ZN15SharedConstants12MajorVersionE");
    const int *minor = (const int *)game_sym("_ZN15SharedConstants12MinorVersionE");
    const int *patch = (const int *)game_sym("_ZN15SharedConstants12PatchVersionE");
    if (!major || !minor || !patch) { log_err("This libminecraftpe.so is not Minecraft PE 0.11.1"); return 0; }
    if (*major != 0 || *minor != 11 || *patch != 1) {
        log_err("This is Minecraft PE %d.%d.%d. Emberstone Server only runs 0.11.1.", *major, *minor, *patch);
        return 0;
    }
    return 1;
}
