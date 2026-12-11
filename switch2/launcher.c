// Pre-game menu: language, mod from sdmc:/switch/portal2/mods/<dir>/gameinfo.txt,
// resolution, subtitles, frame limit, portal depth, FPS counter, CPU boost, menu at startup (always 4 cores). Drawn by
// launcher_ui.c into a libnx framebuffer (closed before the game's SDL/EGL takes
// the same window). Choices are kept in launcher.cfg next to the NRO.
#include <dirent.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/iosupport.h>
#include <sys/stat.h>
#include <switch.h>
#include "launcher.h"
#include "launcher_ui.h"
#include "launcher_text.h"

#define ROOT "/switch/portal2"
#define CONFIG ROOT "/launcher.cfg"

// fd 1 is stdout.log after main's freopen (fds are reused): console text goes
// straight to the console device (the error screen of main_switch.c).
void switch_console_printf(const char *format, ...) {
    char text[1024];
    va_list args;
    va_start(args, format);
    int n = vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    const devoptab_t *console = devoptab_list[STD_OUT];   // set by consoleInit
    if (n > 0 && console && console->write_r)
        console->write_r(_REENT, NULL, text, n < (int)sizeof(text) ? (size_t)n : sizeof(text) - 1);
}

// Steam language names (Source's -language and portal2_<name> folders), shown in their own language
// (in English for scripts the menu font, DejaVu Sans, cannot draw).
static const char *const languages[][2] = {
    {"english", "English"}, {"french", "Français"}, {"german", "Deutsch"}, {"spanish", "Español"},
    {"italian", "Italiano"}, {"portuguese", "Português"}, {"brazilian", "Português (Brasil)"},
    {"russian", "Русский"}, {"polish", "Polski"}, {"czech", "Čeština"}, {"dutch", "Nederlands"},
    {"danish", "Dansk"}, {"finnish", "Suomi"}, {"norwegian", "Norsk"}, {"swedish", "Svenska"},
    {"hungarian", "Magyar"}, {"romanian", "Română"}, {"turkish", "Türkçe"}, {"japanese", "Japanese"},
    {"koreana", "Korean"}, {"schinese", "Chinese (Simplified)"}, {"tchinese", "Chinese (Traditional)"},
    {"thai", "Thai"},
};
static const int resolutions[][2] = {{1920, 1080}, {1600, 900}, {1280, 720}};
static const char *const resolution_names[] = {"1920 × 1080", "1600 × 900", "1280 × 720"};
// Frame limit: 0 = the game decides, -1 = none, else images per second (P2_FPS_LIMIT).
static const int limits[] = {0, 30, 60, 80, 90, 120, -1};
enum { LANGUAGES = sizeof(languages) / sizeof(*languages), MAX_MODS = 32 };
enum { O_LANGUAGE, O_MOD, O_RESOLUTION, O_SUBTITLES, O_LIMIT, O_PORTALS, O_CORES, O_FPS, O_BOOST, O_MENU, OPTIONS };

static char mod_dirs[MAX_MODS + 1][64], mod_names[MAX_MODS + 1][64];
static int mod_count;
// Current choice of each option (index into its list).
static int value[OPTIONS] = {0, 0, 0, 1, 0, 0, 1, 1, 2, 1};   // O_CORES always 1 (4 cores): faster on Switch 2
// Rows shown in the menu (O_CORES hidden; launcher_text.h keeps its texts at their option index).
static const int rows[] = {O_LANGUAGE, O_MOD, O_RESOLUTION, O_SUBTITLES, O_LIMIT, O_PORTALS, O_FPS, O_BOOST, O_MENU};
enum { ROWS = sizeof(rows) / sizeof(*rows) };
static int count_of(int option) {
    static const int counts[OPTIONS] = {LANGUAGES, 0, 3, 3, sizeof(limits) / sizeof(*limits), 2, 2, 2, 3, 2};
    return option == O_MOD ? mod_count : counts[option];
}

// "game" "Name" in gameinfo.txt, else the folder name.
static void mod_title(const char *dir, char *out, size_t size) {
    char path[256], line[256];
    snprintf(out, size, "%s", dir);
    snprintf(path, sizeof(path), ROOT "/mods/%s/gameinfo.txt", dir);
    FILE *file = fopen(path, "r");
    if (!file) return;
    while (fgets(line, sizeof(line), file)) {
        char *p = line + strspn(line, " \t\"");
        if (strncasecmp(p, "game", 4) || (p[4] != '"' && p[4] != ' ' && p[4] != '\t')) continue;
        char *open = strchr(p + 4, '"'), *close = open ? strchr(open + 1, '"') : NULL;
        if (open && close && close > open + 1) snprintf(out, size, "%.*s", (int)(close - open - 1), open + 1);
        break;
    }
    fclose(file);
}

static void scan_mods(void) {
    snprintf(mod_names[0], sizeof(*mod_names), "%s", "Aucun (Portal 2)");
    mod_count = 1;
    mkdir(ROOT "/mods", 0755);
    DIR *dir = opendir(ROOT "/mods");
    if (!dir) return;
    struct dirent *entry;
    while ((entry = readdir(dir)) && mod_count <= MAX_MODS) {
        char path[256];
        struct stat st;
        if (entry->d_name[0] == '.' || strlen(entry->d_name) >= sizeof(*mod_dirs)) continue;
        snprintf(path, sizeof(path), ROOT "/mods/%s/gameinfo.txt", entry->d_name);
        if (stat(path, &st)) continue;
        snprintf(mod_dirs[mod_count], sizeof(*mod_dirs), "%s", entry->d_name);
        mod_title(entry->d_name, mod_names[mod_count], sizeof(*mod_names));
        ++mod_count;
    }
    closedir(dir);
}

static int has_voices(const char *language) {
    char path[128];
    struct stat st;
    snprintf(path, sizeof(path), ROOT "/game/portal2_%s", language);
    return !strcmp(language, "english") || (!stat(path, &st) && S_ISDIR(st.st_mode));
}

static void load(void) {
    FILE *file = fopen(CONFIG, "r");
    if (!file) return;
    char line[128];
    while (fgets(line, sizeof(line), file)) {
        line[strcspn(line, "\r\n")] = 0;
        char *v = strchr(line, '=');
        if (!v) continue;
        *v++ = 0;
        int n = atoi(v);
        if (!strcmp(line, "language")) {
            for (int i = 0; i < LANGUAGES; ++i) if (!strcmp(v, languages[i][0])) value[O_LANGUAGE] = i;
        } else if (!strcmp(line, "mod")) {
            for (int i = 1; i < mod_count; ++i) if (!strcmp(v, mod_dirs[i])) value[O_MOD] = i;
        } else if (!strcmp(line, "resolution")) {
            for (int i = 0; i < 3; ++i) if (resolutions[i][1] == n) value[O_RESOLUTION] = i;
        } else if (!strcmp(line, "subtitles") && n >= 0 && n < 3) value[O_SUBTITLES] = n;
        else if (!strcmp(line, "limit")) {
            for (int i = 0; i < (int)(sizeof(limits) / sizeof(*limits)); ++i) if (limits[i] == n) value[O_LIMIT] = i;
        }
        else if (!strcmp(line, "fps")) value[O_FPS] = n != 0;
        else if (!strcmp(line, "cpu_boost") && n >= 0 && n < 3) value[O_BOOST] = n;   // not "boost": old saves predate "Tout le jeu"
        else if (!strcmp(line, "portal_depth") && (n == 1 || n == 2)) value[O_PORTALS] = n - 1;
        else if (!strcmp(line, "menu")) value[O_MENU] = n != 0;
    }
    fclose(file);
}

static void save(void) {
    FILE *file = fopen(CONFIG, "w");
    if (!file) return;
    fprintf(file, "language=%s\nmod=%s\nresolution=%d\nsubtitles=%d\nlimit=%d\nportal_depth=%d\nfps=%d\ncpu_boost=%d\nmenu=%d\n",
            languages[value[O_LANGUAGE]][0], mod_dirs[value[O_MOD]], resolutions[value[O_RESOLUTION]][1],
            value[O_SUBTITLES], limits[value[O_LIMIT]], value[O_PORTALS] + 1, value[O_FPS], value[O_BOOST], value[O_MENU]);
    fclose(file);
}

// Menu texts follow the Language option; English for languages without their own block.
static const MenuText *menu_text(void) {
    const char *language = languages[value[O_LANGUAGE]][0];
    if (!strcmp(language, "brazilian")) language = "portuguese";
    for (size_t i = 0; i < sizeof(menu_texts) / sizeof(*menu_texts); ++i)
        if (!strcmp(language, menu_texts[i].language)) return &menu_texts[i];
    return &menu_texts[0];
}

static const char *value_name(int option) {
    const MenuText *t = menu_text();
    static char limit[16];   // only the frame-limit row uses it
    int v = value[option];
    switch (option) {
    case O_LANGUAGE: return languages[v][1];
    case O_MOD: return v ? mod_names[v] : t->no_mod;
    case O_RESOLUTION: return resolution_names[v];
    case O_SUBTITLES: return t->subtitles[v];
    case O_LIMIT:
        if (!limits[v]) return t->limit_auto;
        if (limits[v] < 0) return t->limit_none;
        snprintf(limit, sizeof(limit), "%d FPS", limits[v]);
        return limit;
    case O_BOOST: return t->boost[v];
    case O_PORTALS: return t->depth[v];
    default: return t->shown[v];
    }
}

static void help(int option, const char **body, const char **note) {
    const MenuText *t = menu_text();
    static char text[256];
    *body = t->body[option];
    *note = t->note[option];
    if (option == O_LANGUAGE) {
        const char *language = languages[value[option]][0];
        if (has_voices(language)) snprintf(text, sizeof(text), "%s", t->voices_ok);
        else snprintf(text, sizeof(text), t->voices_missing, language);
        *note = text;
    } else if (option == O_MOD) {
        if (mod_count > 1) snprintf(text, sizeof(text), t->mods_found, mod_count - 1);
        else snprintf(text, sizeof(text), "%s", t->mods_none);
        *note = text;
    }
}

static double seconds(void) { return (double)armGetSystemTick() / (double)armGetSystemTickFreq(); }

// Shows the menu; 0 = play, -1 = quit.
static int run_menu(PadState *pad) {
    Framebuffer fb;
    if (ui_init(ROOT "/fonts/DejaVuSans.ttf", ROOT "/fonts/DejaVuSans-Bold.ttf")) return 0;   // no fonts: just play
    if (R_FAILED(framebufferCreate(&fb, nwindowGetDefault(), UI_WIDTH, UI_HEIGHT, PIXEL_FORMAT_RGBA_8888, 2))) {
        ui_exit();
        return 0;
    }
    framebufferMakeLinear(&fb);
    UiView view = {.count = ROWS};
    double start = seconds(), last = start, changed[OPTIONS], held_since = 0, next_repeat = 0, leaving = 0;
    int direction[OPTIONS] = {0}, row = 0, result = 0;
    for (int i = 0; i < OPTIONS; ++i) changed[i] = -1;
    while (appletMainLoop()) {
        double now = seconds(), dt = now - last;
        last = now;
        padUpdate(pad);
        u64 down = padGetButtonsDown(pad), held = padGetButtons(pad);
        // Held stick/d-pad: repeat after 0.35 s, then every 0.11 s.
        u64 dirs = held & (HidNpadButton_AnyUp | HidNpadButton_AnyDown | HidNpadButton_AnyLeft | HidNpadButton_AnyRight);
        if (!dirs) held_since = 0;
        else if (!held_since) held_since = now, next_repeat = now + 0.35;
        else if (now >= next_repeat) down |= dirs, next_repeat = now + 0.11;
        if (!leaving) {
            if (down & HidNpadButton_Plus) leaving = now, result = -1;
            if (down & HidNpadButton_A) leaving = now, result = 0;
            if (down & HidNpadButton_AnyDown) row = (row + 1) % ROWS;
            if (down & HidNpadButton_AnyUp) row = (row + ROWS - 1) % ROWS;
            int step = (down & HidNpadButton_AnyRight) ? 1 : (down & HidNpadButton_AnyLeft) ? -1 : 0;
            int o = rows[row];
            if (step && count_of(o) > 1) {
                value[o] = (value[o] + step + count_of(o)) % count_of(o);
                changed[o] = now, direction[o] = step;
            }
        }
        // Highlight glides to the row (exponential approach, frame-rate independent).
        view.selection += (row - view.selection) * (float)(1 - exp(-dt * 16));
        view.selected = row;
        const MenuText *t = menu_text();
        for (int i = 0; i < ROWS; ++i) {
            int o = rows[i];
            view.rows[i] = (UiRow){t->labels[o], value_name(o), changed[o] < 0 ? 1 : (float)((now - changed[o]) / 0.22),
                                   direction[o]};
        }
        view.help_title = t->labels[rows[row]];
        view.play = t->play, view.hints[0] = t->choose, view.hints[1] = t->change, view.hints[2] = t->quit;
        help(rows[row], &view.help_body, &view.help_note);
        view.time = (float)(now - start);
        view.fade = leaving ? (float)(1 - (now - leaving) / 0.3) : (float)((now - start) / 0.35);
        u32 stride;
        uint32_t *pixels = framebufferBegin(&fb, &stride);
        ui_render(pixels, (int)(stride / 4), &view);
        framebufferEnd(&fb);
        if (leaving && now - leaving > 0.32) break;
    }
    framebufferClose(&fb);
    ui_exit();
    return result;
}

// First launch (no launcher.cfg yet): the console's language; load() then applies the saved one.
static void system_language(void) {
    static const char *const steam[] = {
        [SetLanguage_JA] = "japanese", [SetLanguage_ENUS] = "english", [SetLanguage_FR] = "french",
        [SetLanguage_DE] = "german", [SetLanguage_IT] = "italian", [SetLanguage_ES] = "spanish",
        [SetLanguage_ZHCN] = "schinese", [SetLanguage_KO] = "koreana", [SetLanguage_NL] = "dutch",
        [SetLanguage_PT] = "portuguese", [SetLanguage_RU] = "russian", [SetLanguage_ZHTW] = "tchinese",
        [SetLanguage_ENGB] = "english", [SetLanguage_FRCA] = "french", [SetLanguage_ES419] = "spanish",
        [SetLanguage_ZHHANS] = "schinese", [SetLanguage_ZHHANT] = "tchinese", [SetLanguage_PTBR] = "brazilian"};
    u64 code = 0;
    SetLanguage language;
    if (R_FAILED(setInitialize())) return;
    if (R_SUCCEEDED(setGetSystemLanguage(&code)) && R_SUCCEEDED(setMakeLanguage(code, &language))
        && (unsigned)language < sizeof(steam) / sizeof(*steam) && steam[language])
        for (int i = 0; i < LANGUAGES; ++i)
            if (!strcmp(steam[language], languages[i][0])) value[O_LANGUAGE] = i;
    setExit();
}

int switch_launcher(LaunchChoice *choice) {
    scan_mods();
    system_language();
    load();
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);
    padUpdate(&pad);
    svcSleepThread(30000000);   // first HID sample
    padUpdate(&pad);
    if (value[O_MENU] || (padGetButtons(&pad) & HidNpadButton_Minus)) {
        if (run_menu(&pad)) return -1;
        save();
    }
    snprintf(choice->language, sizeof(choice->language), "%s", languages[value[O_LANGUAGE]][0]);
    if (value[O_MOD]) snprintf(choice->game, sizeof(choice->game), ROOT "/mods/%s", mod_dirs[value[O_MOD]]);
    else snprintf(choice->game, sizeof(choice->game), "portal2");
    choice->width = resolutions[value[O_RESOLUTION]][0];
    choice->height = resolutions[value[O_RESOLUTION]][1];
    choice->subtitles = value[O_SUBTITLES];
    choice->limit = limits[value[O_LIMIT]];
    choice->fps = value[O_FPS];
    choice->portal_depth = value[O_PORTALS] + 1;
    choice->queue_off = 0;                       // 4 cores: queued material system thread
    setenv("P2_GUEST_PARALLEL", "1", 1);         // runtime/scheduler.c
    setenv("P2_CPU_BOOST", value[O_BOOST] == 2 ? "2" : value[O_BOOST] ? "1" : "0", 1);   // switch_extras.c
    return 0;
}
