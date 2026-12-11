// Host preview of the Switch pre-game menu (switch2/launcher_ui.c) as a PPM image:
//   cc -O2 -Iswitch2 $(pkg-config --cflags freetype2) tools/launcher_preview.c switch2/launcher_ui.c \
//      $(pkg-config --libs freetype2) -lm -o build/launcher_preview && build/launcher_preview out.ppm <fonts dir>
#include <stdio.h>
#include <stdlib.h>
#include "launcher_ui.h"

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: %s out.ppm fonts_dir [selected]\n", argv[0]); return 2; }
    char regular[512], bold[512];
    snprintf(regular, sizeof(regular), "%s/DejaVuSans.ttf", argv[2]);
    snprintf(bold, sizeof(bold), "%s/DejaVuSans-Bold.ttf", argv[2]);
    if (ui_init(regular, bold)) { fprintf(stderr, "fonts?\n"); return 1; }
    UiView v = {
        .rows = {{"Langue", "Français", 1, 1}, {"Mod", "Aucun (Portal 2)", 1, 1}, {"Résolution", "1920 × 1080", 1, 1},
                 {"Sous-titres", "Dialogues", 1, 1}, {"Limite d'images", "60 FPS", 1, 1},
                 {"Portails dans portails", "1 niveau (fluide)", 1, 1}, {"Cœurs du processeur", "1 (conseillé)", 1, 1},
                 {"Compteur FPS", "Affiché", 1, 1}, {"Boost processeur", "Tout le jeu", 1, 1}, {"Menu au démarrage", "Affiché", 1, 1}},
        .count = 10, .selected = argc > 3 ? atoi(argv[3]) : 0, .time = 0.6f, .fade = 1,
        .help_title = "Cœurs du processeur",
        .help_body = "1 : conseillé. 4 : expérimental, répartit le jeu sur plusieurs cœurs ; gain d'images par seconde quasi nul mesuré sur Switch 2.",
        .help_note = "4 est expérimental : en cas de plantage ou de bug d'affichage, reviens à 1.",
    };
    v.selection = (float)v.selected;
    static uint32_t px[UI_WIDTH * UI_HEIGHT];
    ui_render(px, UI_WIDTH, &v);
    FILE *f = fopen(argv[1], "wb");
    fprintf(f, "P6\n%d %d\n255\n", UI_WIDTH, UI_HEIGHT);
    for (int i = 0; i < UI_WIDTH * UI_HEIGHT; ++i) { unsigned char rgb[3] = {px[i] & 0xff, px[i] >> 8 & 0xff, px[i] >> 16 & 0xff}; fwrite(rgb, 3, 1, f); }
    fclose(f);
    // FPS badges (48 / 60 / 22) over a mid-grey sample, as a second image next to the first.
    static uint32_t badge[156 * 48];
    char badges[512];
    snprintf(badges, sizeof(badges), "%s.badges.ppm", argv[1]);
    f = fopen(badges, "wb");
    fprintf(f, "P6\n%d %d\n255\n", 156 * 3 + 40, 68);
    static unsigned char out[(156 * 3 + 40) * 68 * 3];
    for (int i = 0; i < (int)sizeof(out); ++i) out[i] = (unsigned char)(90 + (i / 3 % (156 * 3 + 40)) / 6);
    int values[3] = {48, 60, 22};
    for (int b = 0; b < 3; ++b) {
        ui_fps_badge(badge, 156, 48, values[b]);
        for (int j = 0; j < 48; ++j) for (int i = 0; i < 156; ++i) {
            uint32_t p = badge[j * 156 + i]; float a = (p >> 24) / 255.0f;
            unsigned char *o = &out[((j + 10) * (156 * 3 + 40) + 10 + b * 166 + i) * 3];
            for (int c = 0; c < 3; ++c) o[c] = (unsigned char)((p >> (8 * c) & 0xff) * a + o[c] * (1 - a));
        }
    }
    fwrite(out, sizeof(out), 1, f);
    fclose(f);
    // Loading cards (known total, unknown total, no shader) over a dimmed sample, stacked.
    enum { LW = UI_LOADING_W + 80, LH = (UI_LOADING_H + 30) * 3 + 30 };
    static uint32_t card[UI_LOADING_W * UI_LOADING_H];
    static unsigned char scene[LW * LH * 3];
    for (int i = 0; i < LW * LH * 3; ++i) scene[i] = (unsigned char)((60 + (i / 3 % LW) / 8 + (i / 3 / LW) / 10) * 0.55f);
    UiLoading states[3] = {{"french", 1523, 4115, 7.4f, 0.8f}, {"german", 212, 0, 3.1f, 1.9f}, {"english", 0, 0, 1.2f, 2.6f}};
    for (int k = 0; k < 3; ++k) {
        ui_loading_panel(card, &states[k]);
        for (int j = 0; j < UI_LOADING_H; ++j) for (int i = 0; i < UI_LOADING_W; ++i) {
            uint32_t p = card[j * UI_LOADING_W + i]; float a = (p >> 24) / 255.0f;
            unsigned char *o = &scene[((j + 30 + k * (UI_LOADING_H + 30)) * LW + 40 + i) * 3];
            for (int c = 0; c < 3; ++c) o[c] = (unsigned char)((p >> (8 * c) & 0xff) * a + o[c] * (1 - a));
        }
    }
    snprintf(badges, sizeof(badges), "%s.loading.ppm", argv[1]);
    f = fopen(badges, "wb");
    fprintf(f, "P6\n%d %d\n255\n", LW, LH);
    fwrite(scene, sizeof(scene), 1, f);
    fclose(f);
    ui_exit();
    return 0;
}
