#pragma once
// Pre-game menu (switch2/launcher.c, drawn by launcher_ui.c).
typedef struct {
    char language[32];   // Steam name: english, french...
    char game[128];      // -game: "portal2" or ROOT/mods/<dir>
    int width, height;   // -w / -h
    int subtitles;       // 0 off, 1 dialogue (cc_subtitles 1), 2 everything (closecaption)
    int limit;           // images/s cap: 0 the game decides, -1 none (P2_FPS_LIMIT, sdl_video.c)
    int fps;             // P2_FPS
    int queue_off;       // 1: one core, +mat_queue_mode 0 (no queued material system thread)
    int portal_depth;    // r_portal_stencil_depth (portals seen through portals), -1 = the game's
} LaunchChoice;
// 0: launch with *choice; -1: the player quit (+).
int switch_launcher(LaunchChoice *choice);
// printf onto the libnx text console (after consoleInit), whatever fd 1 now is.
void switch_console_printf(const char *format, ...) __attribute__((format(printf, 1, 2)));
