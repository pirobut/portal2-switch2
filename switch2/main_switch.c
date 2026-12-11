// Switch 2 entry point (modeled on ios/main_ios.c): confines the file system
// to sdmc:/switch/portal2 before anything else, then calls the runtime's main
// (src/main.c, compiled with -Dmain=p2_main) with this SD card layout:
//
//   sdmc:/switch/portal2/
//     portal2.nro   this program
//     game/         the Portal 2 copy (portal2/, *.vpk ...)        --game-dir
//     linux/        the Linux build's binaries                      --linux-root
//     prep/         images of tools/gameprep.py                     --images
//     userdata/     every write of the game (created)               --user-dir
//     fonts/        fonts indexed by runtime/ios/fontconfig_min.c
//     launch.args   optional: extra game arguments, one per line, # comments
//     launcher.cfg  choices of the pre-game menu (switch2/launcher.c)
//     mods/<dir>/   mods with their gameinfo.txt, offered by the menu
//     stderr.log, stdout.log, blocked.log (sdmc_guard.c)
#include <dlfcn.h>   // switch2/compat: RT_STATIC_LIBRARY
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/iosupport.h>
#include <sys/stat.h>
#include <unistd.h>
#include <switch.h>
#include <SDL2/SDL.h>
#include "hostmem.h"
#include "launcher.h"
#include "switch_extras.h"
#include "sdmc_guard.h"

int p2_main(int argc, char **argv);

// Device-less, as the game sees paths (sdmc_guard.c's getcwd/realpath).
#define ROOT "/switch/portal2"
enum { MAX_ARGUMENTS = 256 };
static char *arguments[MAX_ARGUMENTS];
static int count;

static void push(const char *value) {
    if (count < MAX_ARGUMENTS - 1) arguments[count++] = strdup(value);
}

static int read_launch_file(const char *path) {
    FILE *file = fopen(path, "r");
    if (!file) return 0;
    char line[1024];
    while (fgets(line, sizeof(line), file)) {
        line[strcspn(line, "\r\n")] = 0;
        char *word = line + strspn(line, " \t");
        if (*word && *word != '#') push(word);
    }
    fclose(file);
    return 1;
}

// env.txt next to the NRO: NAME=value per line, # comments; the diagnostics
// of docs/usage.md (P2_SDL_TRACE=1, P2_TRACE_FILES=/ ...), read before anything.
static void read_env_file(const char *path) {
    FILE *file = fopen(path, "r");
    if (!file) return;
    char line[1024];
    while (fgets(line, sizeof(line), file)) {
        line[strcspn(line, "\r\n")] = 0;
        char *name = line + strspn(line, " \t"), *value = strchr(name, '=');
        if (!*name || *name == '#' || !value) continue;
        *value++ = 0;
        setenv(name, value, 1);
        fprintf(stderr, "[switch] env %s=%s\n", name, value);
    }
    fclose(file);
}

static void push_folder(const char *option, const char *folder, int create) {
    char path[256];
    struct stat st;
    snprintf(path, sizeof(path), ROOT "/%s", folder);
    if (create) mkdir(path, 0755);
    if (stat(path, &st) || !S_ISDIR(st.st_mode)) {
        fprintf(stderr, "[switch] %s missing: %s not passed\n", path, option);
        return;
    }
    push(option);
    push(path);
}

// libnx calls this on every exit path: hand the heap back to the loader as it
// was (switch2/hostmem.c), or hbloader faults on return.
void userAppExit(void) {
    hostmem_exit();
}

// fd 2 stays on libnx's stderr device after freopen (fds 0-2 are never
// reused): Rust panics (OunceVK's NAK), perror-less write(2, ...) callers and
// the like went nowhere. Point that device at stderr.log too.
static ssize_t stderr_log_write(struct _reent *r, void *fd, const char *data, size_t length) {
    (void)r, (void)fd;
    return write(fileno(stderr), data, length);
}
static const devoptab_t stderr_log = {.name = "stderrlog", .write_r = stderr_log_write};

// "Problem with your game copy" on screen (libnx text console), then waits for
// + : files missing before launch, or an engine fatal error (Sys_Error, exit
// status 100, process.c), almost always bad game data. stdout/stderr were
// reopened on log files: written through switch_console_printf (launcher.c).
void switch_game_error_screen(const char *missing) {
    const char *detail = missing ? missing : "Le jeu s'est arrete sur une erreur fatale (souvent un fichier abime).";
    fprintf(stderr, "[switch] souci avec la copie du jeu : %s%s\n", missing ? "manquant ou vide : " : "", detail);
    SDL_Quit();   // gives the screen back if the game had it (no-op before)
    consoleInit(NULL);
    switch_console_printf("\n\n  Il y a un souci avec la copie de ton jeu.\n\n  %s%s\n\n"
               "  Recopie le dossier switch/portal2 sur la carte SD, puis relance.\n"
               "  Details : sdmc:/switch/portal2/stderr.log\n\n  Appuie sur + pour quitter.\n",
            missing ? "Fichier manquant ou vide : " : "", detail);
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);
    while (appletMainLoop()) {
        padUpdate(&pad);
        if (padGetButtonsDown(&pad) & HidNpadButton_Plus) break;
        consoleUpdate(NULL);
    }
    consoleExit(NULL);
}

// What the game cannot start without, under ROOT (files must not be empty).
static const char *missing_game_file(void) {
    static const char *const required[] = {
        "game/portal2/gameinfo.txt", "game/portal2/pak01_dir.vpk", "game/portal2/pak01_000.vpk",
        "game/platform", "game/bin", "linux/bin", "prep/layout.json", "prep/launcher.so", "prep/engine.so",
    };
    for (size_t i = 0; i < sizeof(required) / sizeof(*required); ++i) {
        char path[256];
        struct stat st;
        snprintf(path, sizeof(path), ROOT "/%s", required[i]);
        if (stat(path, &st) || (S_ISREG(st.st_mode) && st.st_size == 0)) return required[i];
    }
    return NULL;
}

// libnx's main thread has ~1 MiB of stack (hbloader's NPDM); the recompiled
// engine plus Mesa's shader compiler overflow it on the first frame, and kaiHEN
// reports no exception. Run the game on a thread with a Linux-like big stack.
enum { GAME_STACK = 64 << 20 };
static int game_status;
static void *game_thread(void *unused) {
    (void)unused;
    switch_set_main_thread();   // SDL video/GL shims require "the main thread" (sdl_video.c)
    game_status = p2_main(count, arguments);
    return NULL;
}

int main(int argc, char **argv) {
    if (sdmc_guard_init()) return 1;   // nothing runs before the guard
    if (freopen(SDMC_GUARD_ROOT "/stderr.log", "w", stderr)) setvbuf(stderr, NULL, _IONBF, 0);
    if (freopen(SDMC_GUARD_ROOT "/stdout.log", "w", stdout)) setvbuf(stdout, NULL, _IOLBF, 0);
    if (fileno(stderr) != STDERR_FILENO) devoptab_list[STD_ERR] = &stderr_log;
    FILE *blocked = fopen(SDMC_GUARD_ROOT "/blocked.log", "w");   // this launch only (the guard appends)
    if (blocked) fclose(blocked);
    fprintf(stderr, "[switch] host heap %#llx (loader override %d)\n",
            (unsigned long long)hostmem_heap.size, hostmem_heap.override);
    {   // memory left for the guest window, and why the loader's heap was or was not shrunk
        u64 total = 0, used = 0, alias = 0, system_resource = 0;
        svcGetInfo(&system_resource, InfoType_SystemResourceSizeTotal, CUR_PROCESS_HANDLE, 0);   // 0: no svcMapPhysicalMemory
        svcGetInfo(&total, InfoType_TotalMemorySize, CUR_PROCESS_HANDLE, 0);
        svcGetInfo(&used, InfoType_UsedMemorySize, CUR_PROCESS_HANDLE, 0);
        svcGetInfo(&alias, InfoType_AliasRegionSize, CUR_PROCESS_HANDLE, 0);
        fprintf(stderr, "[switch] mémoire : totale %#llx, utilisée %#llx, région alias %#llx, ressource système %#llx ; tas du lanceur %#llx+%#llx, "
                "bloc haut type %#x %#llx+%#llx (rc %#x), base %#llx (rc %#x), réduction rc %#x\n",
                (unsigned long long)total, (unsigned long long)used, (unsigned long long)alias, (unsigned long long)system_resource,
                (unsigned long long)hostmem_heap.override_address, (unsigned long long)hostmem_heap.override_size,
                (unsigned)hostmem_heap.block_type, (unsigned long long)hostmem_heap.block_address,
                (unsigned long long)hostmem_heap.block_size, (unsigned)hostmem_heap.query_rc,
                (unsigned long long)hostmem_heap.heap_base, (unsigned)hostmem_heap.base_rc, (unsigned)hostmem_heap.set_rc);
        if (hostmem_heap.heap_window)
            fprintf(stderr, "[switch] fenêtre invitée dans le tas du lanceur : %#llx+4 Go (portal2_donk)\n",
                    (unsigned long long)hostmem_heap.heap_window);
    }
    // The game and the renderer run on this thread (game threads get 16 MiB, threads.c).
    fprintf(stderr, "[switch] main thread stack %#zx\n", threadGetSelf()->stack_sz);
    // Offline: the iOS Steam stub, linked in, behind the static dlsym table.
    setenv("P2_STEAM_API_DYLIB", RT_STATIC_LIBRARY, 1);
    setenv("SteamAppId", "620", 0);
    setenv("SteamGameId", "620", 0);
    setenv("P2_FONT_DIRS", ROOT "/fonts", 0);
    // Mesa's shader cache defaults to sdmc:/config/ouncevk, outside the guard.
    setenv("MESA_SHADER_CACHE_DIR", SDMC_GUARD_ROOT "/cache/mesa", 0);
    read_env_file(SDMC_GUARD_ROOT "/env.txt");
    const char *missing = missing_game_file();
    if (missing) {
        switch_game_error_screen(missing);
        return 1;
    }

    push(argc > 0 ? argv[0] : "portal2");
    push_folder("--game-dir", "game", 0);
    push_folder("--linux-root", "linux", 0);
    push_folder("--images", "prep", 0);
    push_folder("--user-dir", "userdata", 1);
    // Pre-game menu (P2_LAUNCHER=0 in env.txt skips it: Portal 2, English, 1080p).
    LaunchChoice choice = {.language = "english", .game = "portal2", .width = 1920, .height = 1080,
                           .subtitles = -1, .portal_depth = -1};
    const char *menu = getenv("P2_LAUNCHER");
    if ((!menu || strcmp(menu, "0")) && switch_launcher(&choice)) return 0;
    fprintf(stderr, "[switch] lanceur : jeu %s, langue %s, %dx%d, sous-titres %d, limite %d, fps %d\n", choice.game,
            choice.language, choice.width, choice.height, choice.subtitles, choice.limit, choice.fps);
    fprintf(stderr, "[switch] boost processeur : mode %s\n", getenv("P2_CPU_BOOST") ? getenv("P2_CPU_BOOST") : "1 (défaut)");
    switch_extras_start();   // boost processeur pendant les chargements
    setenv("P2_LANGUAGE", choice.language, 1);   // Steam stub (runtime/ios/steam_stub.c)
    if (choice.fps) setenv("P2_FPS", "1", 1);   // runtime/fps_overlay.c
    char limit[16];
    snprintf(limit, sizeof(limit), "%d", choice.limit);
    if (choice.limit) setenv("P2_FPS_LIMIT", choice.limit < 0 ? "off" : limit, 1);   // runtime/sdl_video.c
    char width[16], height[16];
    snprintf(width, sizeof(width), "%d", choice.width);
    snprintf(height, sizeof(height), "%d", choice.height);
    push("--");
    // Source takes the first occurrence of an option: launch.args only adds to these.
    // -noip: no IP sockets (sdmc_guard refuses them); without it a 2-player map (coop split screen)
    // ends in Sys_Error "Couldn't allocate any server IP port". Split screen stays on loopback.
    const char *const options[] = {"-game", choice.game, "-language", choice.language, "-novid", "-noip", "-fullscreen",
                                   "-w", width, "-h", height};
    for (size_t i = 0; i < sizeof(options) / sizeof(*options); ++i) push(options[i]);
    // Subtitles: console variables run after the game's config (+cvar value).
    if (choice.subtitles >= 0) {
        push("+closecaption"), push(choice.subtitles ? "1" : "0");
        if (choice.subtitles) push("+cc_subtitles"), push(choice.subtitles == 1 ? "1" : "0");
    }
    // Each portal level redraws the scene: 2 (PC default) = up to 5 views, 1 = up to 3.
    char portal_depth[4];
    snprintf(portal_depth, sizeof(portal_depth), "%d", choice.portal_depth);
    if (choice.portal_depth >= 0) push("+r_portal_stencil_depth"), push(portal_depth);
    // One core (no P2_GUEST_PARALLEL): guest threads take turns, the queued material system only adds hand-offs.
    if (choice.queue_off) push("+mat_queue_mode"), push("0");
    read_launch_file(ROOT "/launch.args");
    for (int i = 1; i < argc; ++i) push(argv[i]);
    arguments[count] = NULL;
    fprintf(stderr, "[switch] %d arguments:", count);
    for (int i = 0; i < count; ++i) fprintf(stderr, " %s", arguments[i]);
    fputc('\n', stderr);
    pthread_attr_t attr;
    pthread_t thread;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, GAME_STACK);
    int error = pthread_create(&thread, &attr, game_thread, NULL);
    pthread_attr_destroy(&attr);
    if (error) {
        fprintf(stderr, "[switch] game thread (%d MiB stack): error %d\n", GAME_STACK >> 20, error);
        return 1;
    }
    pthread_join(thread, NULL);
    return game_status;
}
