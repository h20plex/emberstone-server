/* First start: a short setup in the server window (name, mode, plugins...), saved to server.properties.
   Only when there is no server.properties yet and someone is at the keyboard (a terminal); otherwise
   the defaults are used as before. --no-setup skips it. */
#include "server.h"
#include <unistd.h>
#include <strings.h>
#include <ctype.h>
#include <stdarg.h>

#define C_RESET "\033[0m"
#define C_DIM   "\033[90m"
#define C_GREEN "\033[1;32m"
#define C_CYAN  "\033[1;36m"
#define C_YEL   "\033[1;33m"
#define C_BOLD  "\033[1m"
#define C_RED   "\033[1;31m"

#define STEPS 8
static int step;

/* the setup screen: colours only where the window shows them, plain characters where it can't show UTF-8 */
static void out(const char *fmt, ...) {
    static const char *plain[][2] = {
        {"\xe2\x95\x90", "="}, {"\xe2\x95\x91", "|"}, {"\xe2\x95\x94", "+"}, {"\xe2\x95\x97", "+"},
        {"\xe2\x95\x9a", "+"}, {"\xe2\x95\x9d", "+"}, {"\xc2\xb7", "-"}, {"\xe2\x80\xba", ">"},
        {"\xe2\x9c\x94", "OK"}, {"\xe2\x9c\x96", "X"}, {"\xe2\x96\xa0", "#"}, {"\xe2\x96\xa1", "."}};
    char buf[4096], res[4096];
    const char *s;
    size_t o = 0, i;
    int color = console_color(), utf8 = console_utf8();
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    for (s = buf; *s && o < sizeof(res) - 4; ) {
        if (*s == '\033' && !color) {   /* skip the colour code */
            s++;
            if (*s == '[') { s++; while (*s && !((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z'))) s++; if (*s) s++; }
            continue;
        }
        if ((unsigned char)*s >= 0x80 && !utf8) {
            for (i = 0; i < sizeof(plain) / sizeof(plain[0]); i++)
                if (!strncmp(s, plain[i][0], strlen(plain[i][0]))) break;
            if (i < sizeof(plain) / sizeof(plain[0])) {
                size_t k = strlen(plain[i][1]);
                if (o + k >= sizeof(res)) break;
                memcpy(res + o, plain[i][1], k); o += k; s += strlen(plain[i][0]);
                continue;
            }
        }
        res[o++] = *s++;
    }
    res[o] = '\0';
    fputs(res, console_window());
    fflush(console_window());
}

static void header(void) {
    out("\033[2J\033[H");   /* a clean window */
    out("\n");
    out("   " C_GREEN "╔══════════════════════════════════════════════════╗" C_RESET "\n");
    out("   " C_GREEN "║" C_RESET "   " C_BOLD "E M B E R S T O N E   S E R V E R" C_RESET "   " C_DIM "%-8s" C_RESET "   " C_GREEN "║" C_RESET "\n", SERVER_VERSION);
    out("   " C_GREEN "║" C_RESET "   " C_DIM "first start · let's set up your server" C_RESET "         " C_GREEN "║" C_RESET "\n");
    out("   " C_GREEN "╚══════════════════════════════════════════════════╝" C_RESET "\n\n");
}

/* the step's title with a progress bar */
static void title(const char *what, const char *help) {
    int i;
    step++;
    out("\n   " C_DIM "[" C_RESET);
    for (i = 1; i <= STEPS; i++) out(i < step ? C_GREEN "■" C_RESET : i == step ? C_YEL "■" C_RESET : C_DIM "□" C_RESET);
    out(C_DIM "]  step %d of %d" C_RESET "\n", step, STEPS);
    out("   " C_CYAN "%s" C_RESET "\n", what);
    if (help && *help) out("   " C_DIM "%s" C_RESET "\n", help);
}

/* one line typed; Enter alone gives the default. 0 = input closed */
static int ask_line(const char *def, char *ans, size_t size) {
    char line[256];
    out("   " C_YEL "›" C_RESET " " C_DIM "(%s)" C_RESET " ", def && *def ? def : "empty");
    if (!fgets(line, sizeof(line), stdin)) return 0;
    line[strcspn(line, "\r\n")] = '\0';
    {
        char *s = line, *e;
        while (*s == ' ') s++;
        e = s + strlen(s);
        while (e > s && e[-1] == ' ') *--e = '\0';
        snprintf(ans, size, "%s", *s ? s : (def ? def : ""));
    }
    return 1;
}

/* a numbered choice: index of the chosen one */
static int ask_choice(const char *const *names, const char *const *notes, int n, int def) {
    char ans[64], d[8];
    int i;
    for (i = 0; i < n; i++)
        out("     %s%d%s  %-12s %s%s%s\n", i == def ? C_GREEN : C_BOLD, i + 1, C_RESET, names[i], C_DIM, notes[i], C_RESET);
    snprintf(d, sizeof(d), "%d", def + 1);
    for (;;) {
        if (!ask_line(d, ans, sizeof(ans))) return def;
        if (isdigit((unsigned char)ans[0]) && atoi(ans) >= 1 && atoi(ans) <= n) return atoi(ans) - 1;
        for (i = 0; i < n; i++) if (!strcasecmp(ans, names[i])) return i;
        out("   " C_RED "Type a number from 1 to %d." C_RESET "\n", n);
    }
}

static int ask_number(int def, int lo, int hi) {
    char ans[64], d[16];
    snprintf(d, sizeof(d), "%d", def);
    for (;;) {
        char *end;
        long v;
        if (!ask_line(d, ans, sizeof(ans))) return def;
        v = strtol(ans, &end, 10);
        if (!*end && v >= lo && v <= hi) return (int)v;
        out("   " C_RED "A number from %d to %d, please." C_RESET "\n", lo, hi);
    }
}

static int ask_yes(int def) {
    static const char *const names[] = {"yes", "no"};
    static const char *const notes[] = {"", ""};
    return ask_choice(names, notes, 2, def ? 0 : 1) == 0;
}

/* name: letters, digits and _ (as the game allows), 3-16 long; empty = none */
static int good_player_name(const char *s) {
    size_t n = strlen(s), i;
    if (n == 0) return 1;
    if (n < 3 || n > 16) return 0;
    for (i = 0; i < n; i++) if (!isalnum((unsigned char)s[i]) && s[i] != '_') return 0;
    return 1;
}

/* 1 = asked (props filled in and saved); op_name gets the admin's name ("" none) */
int setup_first_run(char *op_name, size_t op_size) {
    static const char *const modes[] = {"survival", "creative"};
    static const char *const mode_notes[] = {"gather, build, survive", "fly and build with everything"};
    static const char *const diffs[] = {"peaceful", "easy", "normal", "hard"};
    static const char *const diff_notes[] = {"no monsters", "", "", "monsters hit hardest"};
    static const char *const langs[] = {"both", "lua", "php", "none"};
    static const char *const lang_notes[] = {"Lua plugins and PocketMine plugins (recommended)",
                                             "only Lua plugins (plugins/*.lua, folders with main.lua)",
                                             "only PocketMine plugins (PHP, API 1.x; needs PHP in bin/)",
                                             "no plugins at all"};
    char ans[128];
    int i;
    op_name[0] = '\0';
    if (!isatty(0) || !isatty(fileno(console_window()))) return 0;
    step = 0;
    header();
    out("   Welcome! A few questions and your server is ready.\n");
    out("   " C_DIM "Press Enter to keep the suggestion in brackets. Change anything later in server.properties." C_RESET "\n");

    title("What is your server called?", "Players see this name in their world list.");
    if (!ask_line(props.server_name, ans, sizeof(ans))) return 0;
    snprintf(props.server_name, sizeof(props.server_name), "%s", ans);

    title("How do players play?", NULL);
    props.gamemode = ask_choice(modes, mode_notes, 2, props.gamemode);

    title("How hard is it?", NULL);
    props.difficulty = ask_choice(diffs, diff_notes, 4, props.difficulty);

    title("Which plugins should it run?", "Write plugins in Lua, use PocketMine ones (PHP), or both side by side.");
    for (i = 0; i < 4 && strcasecmp(props.plugins, langs[i]); i++) {}
    snprintf(props.plugins, sizeof(props.plugins), "%s", langs[ask_choice(langs, lang_notes, 4, i < 4 ? i : 0)]);

    title("How many players at once?", "Each player needs some memory and upload speed; 5-10 suits a home connection.");
    props.max_players = ask_number(props.max_players, 1, MAX_PLAYERS_LIMIT);

    title("Can players hurt each other (PvP)?", NULL);
    props.pvp = ask_yes(props.pvp);

    title("Only let in players you list (white-list)?", "Add names later with: whitelist add <name>");
    props.white_list = ask_yes(props.white_list);

    title("Who runs the server (gets op)?", "Your name in Minecraft. Ops can use every command. Empty for nobody yet.");
    for (;;) {
        if (!ask_line("", ans, sizeof(ans))) break;
        if (good_player_name(ans)) { snprintf(op_name, op_size, "%s", ans); break; }
        out("   " C_RED "3 to 16 letters, digits or _." C_RESET "\n");
    }

    properties_save();
    out("\n   " C_GREEN "✔ All set!" C_RESET "  " C_BOLD "%s" C_RESET C_DIM " · %s · %s · plugins: %s · up to %d players" C_RESET "\n",
        props.server_name, modes[props.gamemode], diffs[props.difficulty], props.plugins, props.max_players);
    if (op_name[0]) out("   " C_DIM "%s will be op." C_RESET "\n", op_name);
    out("   " C_DIM "Saved in server.properties. Starting...\n" C_RESET "\n");
    return 1;
}

/* ---- no game yet: ask for the owner's APK ---- */

/* a path typed or dropped into the window: 'quoted', "quoted", file://..., back\ slashed */
static void clean_path(char *s) {
    char t[1024];
    size_t i, o = 0, n;
    char *p = s;
    while (*p == ' ') p++;
    n = strlen(p);
    while (n && (p[n - 1] == ' ' || p[n - 1] == '\n' || p[n - 1] == '\r')) p[--n] = '\0';
    if (n >= 2 && (p[0] == '\'' || p[0] == '"') && p[n - 1] == p[0]) { p[n - 1] = '\0'; p++; }
    if (!strncmp(p, "file://", 7)) p += 7;
    for (i = 0; p[i] && o < sizeof(t) - 1; i++) {
#ifdef _WIN32   /* Windows paths are C:\folder\file: backslashes stay, and a dragged file comes in quotes */
        t[o++] = p[i];
        continue;
#endif
        if (p[i] == '\\' && p[i + 1]) i++;                       /* back\ slash */
        else if (p[i] == '%' && isxdigit((unsigned char)p[i + 1]) && isxdigit((unsigned char)p[i + 2])) {   /* %20 */
            char hx[3] = {p[i + 1], p[i + 2], 0};
            t[o++] = (char)strtol(hx, NULL, 16);
            i += 2;
            continue;
        }
        t[o++] = p[i];
    }
    t[o] = '\0';
    if (t[0] == '~' && t[1] == '/' && getenv("HOME")) snprintf(s, 1024, "%s%s", getenv("HOME"), t + 1);
    else snprintf(s, 1024, "%s", t);
}

int apk_find(const char *dir, char *out, size_t size);
int apk_install(const char *apk, const char *home, char *game, size_t size);
const char *apk_why(void);

/* 1 = the game is unpacked into game; 0 = no terminal, or they gave up */
int setup_ask_apk(const char *home, char *game, size_t size) {
    char found[4][1100], line[1024];
    const char *dirs[4];
    char dl[1024] = "", desk[1024] = "";
    int n = 0, i;
    const char *user = getenv("HOME") ? getenv("HOME") : getenv("USERPROFILE");   /* Windows: USERPROFILE */
    if (!isatty(0) || !isatty(fileno(console_window()))) return 0;
    if (user) {
        snprintf(dl, sizeof(dl), "%s/Downloads", user);
        snprintf(desk, sizeof(desk), "%s/Desktop", user);
    }
    dirs[0] = home; dirs[1] = dl; dirs[2] = desk; dirs[3] = user ? user : "";
    for (i = 0; i < 4; i++) if (dirs[i][0] && apk_find(dirs[i], found[n], sizeof(found[n]))) n++;
    header();
    out("   " C_CYAN "First, the game" C_RESET "\n");
    out("   Emberstone Server runs Mojang's real Minecraft PE 0.11.1, from " C_BOLD "your own copy" C_RESET ".\n");
    out("   It needs the " C_BOLD "x86" C_RESET " APK of Minecraft PE 0.11.1 (not the phone / ARM one).\n");
    out("   " C_DIM "It is checked against Mojang's signature: a changed or unofficial copy is refused," C_RESET "\n");
    out("   " C_DIM "because the game file is code that runs on this computer." C_RESET "\n\n");
    out("   " C_DIM "We check what we can, but it can't remove every risk: use a copy you own, and do your" C_RESET "\n");
    out("   " C_DIM "own due diligence on the game and every plugin you add (see SAFETY.md)." C_RESET "\n\n");
    out("   " C_DIM "You can also put the APK in this folder and start again:" C_RESET "\n   " C_YEL "%s/" C_RESET "\n", home);
    for (;;) {
        out("\n");
        if (n) {
            out("   Found:\n");
            for (i = 0; i < n; i++) out("     " C_GREEN "%d" C_RESET "  %s\n", i + 1, found[i]);
            out("   Type its number, drag another APK into this window, or type its path. " C_DIM "(q to quit)" C_RESET "\n");
        } else {
            out("   Drag your APK into this window, or type where it is. " C_DIM "(q to quit)" C_RESET "\n");
        }
        out("   " C_YEL "›" C_RESET " ");
        if (!fgets(line, sizeof(line), stdin)) return 0;
        clean_path(line);
        if (!line[0]) { if (n == 1) snprintf(line, sizeof(line), "%s", found[0]); else continue; }
        if (!strcasecmp(line, "q") || !strcasecmp(line, "quit")) return 0;
        if (isdigit((unsigned char)line[0]) && !line[1] && atoi(line) >= 1 && atoi(line) <= n)
            snprintf(line, sizeof(line), "%s", found[atoi(line) - 1]);
        if (access(line, R_OK) != 0) { out("   " C_RED "✖ There's no file at %s" C_RESET "\n", line); continue; }
        out("   " C_DIM "Checking it..." C_RESET "\n");
        if (apk_install(line, home, game, size)) {
            out("   " C_GREEN "✔ Mojang's original Minecraft PE 0.11.1 (x86). The game is ready." C_RESET "\n");
            out("   " C_DIM "The APK isn't needed any more: the server keeps its own copy in .engine/game/" C_RESET "\n");
            out("\n   Press Enter to set up your server...");
            if (!fgets(line, sizeof(line), stdin)) return 1;
            return 1;
        }
        out("   " C_RED "✖ Can't use it: %s." C_RESET "\n", apk_why());
    }
}
