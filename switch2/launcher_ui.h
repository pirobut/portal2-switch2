#pragma once
// Drawing of the pre-game menu (switch2/launcher_ui.c): software rendering into a
// 32-bit RGBA buffer (byte order R,G,B,A) with FreeType text. No libnx here, so
// tools/launcher_preview.c renders the same screens on the host.
#include <stdint.h>

enum { UI_WIDTH = 1280, UI_HEIGHT = 720, UI_MAX_ROWS = 10 };

typedef struct {
    const char *label, *value;
    float changed;      // 0..1 since the value last changed (1 = settled)
    int direction;      // -1 / +1: side the new value slides in from
} UiRow;

typedef struct {
    UiRow rows[UI_MAX_ROWS];
    int count;
    float selection;    // animated row index of the highlight
    int selected;
    const char *help_title, *help_body, *help_note;   // right panel; note in accent colour
    float time;         // seconds, for the gentle pulses
    float fade;         // 0 = black, 1 = fully shown
    const char *play, *hints[3];   // button and control hints (choose, change, quit); NULL = French
} UiView;

// Fonts: regular and bold TrueType files. 0 on success.
int ui_init(const char *regular, const char *bold);
void ui_render(uint32_t *pixels, int stride, const UiView *view);   // stride in pixels
void ui_exit(void);
// Fonts only (ui_init loads them too); 0 on success, nothing done if already loaded.
int ui_fonts(const char *regular, const char *bold);
// FPS counter image, w x h RGBA with alpha (bytes R,G,B,A), rows top to bottom. Glyphs stay inside
// for h >= 44 and w >= 150.
void ui_fps_badge(uint32_t *pixels, int w, int h, int fps);

// Loading screen card (gl.c, Switch): spinner, title, shader count and progress bar, drawn into a
// UI_LOADING_W x UI_LOADING_H RGBA image with alpha (rows top to bottom). Needs ui_fonts first.
enum { UI_LOADING_W = 880, UI_LOADING_H = 150 };
typedef struct {
    const char *language;   // Steam language name (P2_LANGUAGE) for the texts; NULL = English
    unsigned done, total;   // shaders compiled during this load / expected (0 = unknown: moving bar)
    float seconds;          // since the load started
    float time;             // animation clock, seconds
} UiLoading;
void ui_loading_panel(uint32_t *pixels, const UiLoading *state);
