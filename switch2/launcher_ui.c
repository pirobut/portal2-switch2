// Pre-game menu drawing (see launcher_ui.h): dark gradient with two soft colour
// glows, a list of option cards with an animated highlight, a help panel and a
// "Jouer" button. Everything is drawn in software, 1280x720, antialiased.
#include "launcher_ui.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ft2build.h>
#include FT_FREETYPE_H

// Pixels are bytes R,G,B,A in memory: 0xAABBGGRR as a little-endian word.
#define RGB(r, g, b) (0xff000000u | (uint32_t)(b) << 16 | (uint32_t)(g) << 8 | (uint32_t)(r))

static FT_Library library;
static FT_Face faces[2];   // regular, bold
static uint32_t *background;

// ---- blending ----------------------------------------------------------------
static inline void blend(uint32_t *p, uint32_t color, float alpha) {
    if (alpha <= 0) return;
    if (alpha >= 1) { *p = color; return; }
    unsigned a = (unsigned)(alpha * 256), d = *p;
    unsigned r = ((color & 0xff) * a + (d & 0xff) * (256 - a)) >> 8;
    unsigned g = ((color >> 8 & 0xff) * a + (d >> 8 & 0xff) * (256 - a)) >> 8;
    unsigned b = ((color >> 16 & 0xff) * a + (d >> 16 & 0xff) * (256 - a)) >> 8;
    *p = 0xff000000u | b << 16 | g << 8 | r;
}
static uint32_t mix(uint32_t a, uint32_t b, float t) {
    uint32_t out = 0xff000000u;
    for (int s = 0; s < 24; s += 8)
        out |= (uint32_t)((a >> s & 0xff) * (1 - t) + (b >> s & 0xff) * t + 0.5f) << s;
    return out;
}
static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float ease(float t) { t = clampf(t, 0, 1); return 1 - (1 - t) * (1 - t) * (1 - t); }

// Rounded rectangle, antialiased corners; `right` colour for a horizontal gradient.
static void round_rect(uint32_t *px, int stride, float x, float y, float w, float h, float radius,
                       uint32_t left, uint32_t right, float alpha) {
    int x0 = (int)floorf(x), y0 = (int)floorf(y), x1 = (int)ceilf(x + w), y1 = (int)ceilf(y + h);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > UI_WIDTH) x1 = UI_WIDTH;
    if (y1 > UI_HEIGHT) y1 = UI_HEIGHT;
    for (int j = y0; j < y1; ++j)
        for (int i = x0; i < x1; ++i) {
            float cx = i + 0.5f, cy = j + 0.5f;
            float dx = fmaxf(fmaxf(x + radius - cx, cx - (x + w - radius)), 0);
            float dy = fmaxf(fmaxf(y + radius - cy, cy - (y + h - radius)), 0);
            float coverage = clampf(radius + 0.5f - sqrtf(dx * dx + dy * dy), 0, 1);
            // Edges without rounding: coverage of the partial border pixel.
            coverage *= clampf(cx + 0.5f - x, 0, 1) * clampf(x + w - cx + 0.5f, 0, 1);
            coverage *= clampf(cy + 0.5f - y, 0, 1) * clampf(y + h - cy + 0.5f, 0, 1);
            if (coverage <= 0) continue;
            uint32_t color = left == right ? left : mix(left, right, (cx - x) / w);
            blend(&px[j * stride + i], color, alpha * coverage);
        }
}

// Soft glow (falls off with the square of the distance) or thin ring.
static void glow(uint32_t *px, int stride, float cx, float cy, float radius, uint32_t color, float alpha) {
    for (int j = (int)fmaxf(cy - radius, 0); j < (int)fminf(cy + radius, UI_HEIGHT); ++j)
        for (int i = (int)fmaxf(cx - radius, 0); i < (int)fminf(cx + radius, UI_WIDTH); ++i) {
            float d = hypotf(i + 0.5f - cx, j + 0.5f - cy) / radius;
            if (d < 1) blend(&px[j * stride + i], color, alpha * (1 - d) * (1 - d));
        }
}
static void ring(uint32_t *px, int stride, float cx, float cy, float rx, float ry, float width, uint32_t color,
                 float alpha) {
    for (int j = (int)fmaxf(cy - ry - width, 0); j < (int)fminf(cy + ry + width, UI_HEIGHT); ++j)
        for (int i = (int)fmaxf(cx - rx - width, 0); i < (int)fminf(cx + rx + width, UI_WIDTH); ++i) {
            float nx = (i + 0.5f - cx) / rx, ny = (j + 0.5f - cy) / ry, n = sqrtf(nx * nx + ny * ny);
            float distance = fabsf(n - 1) * fminf(rx, ry);   // pixels from the ellipse (approximation)
            float coverage = clampf(width / 2 + 0.5f - distance, 0, 1);
            if (coverage > 0) blend(&px[j * stride + i], color, alpha * coverage);
        }
}

// ---- text --------------------------------------------------------------------
typedef struct { uint32_t code; uint16_t size; uint8_t bold, used; int w, h, left, top, advance; uint8_t *bits; } Glyph;
enum { CACHE = 2048 };
static Glyph cache[CACHE];

static uint32_t next_code(const char **s) {
    const unsigned char *p = (const unsigned char *)*s;
    uint32_t c = *p++;
    int extra = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0;
    if (extra) c &= 0x3f >> extra;
    while (extra-- && (*p & 0xc0) == 0x80) c = c << 6 | (*p++ & 0x3f);
    *s = (const char *)p;
    return c;
}

static const Glyph *glyph(uint32_t code, int size, int bold) {
    unsigned h = (code * 2654435761u ^ (unsigned)size * 40503u ^ (unsigned)bold) % CACHE;
    for (unsigned n = 0; n < CACHE; ++n, h = (h + 1) % CACHE) {
        Glyph *g = &cache[h];
        if (g->used && g->code == code && g->size == size && g->bold == bold) return g;
        if (g->used) continue;
        FT_Face face = faces[bold];
        FT_Set_Pixel_Sizes(face, 0, (FT_UInt)size);
        if (FT_Load_Char(face, code, FT_LOAD_RENDER | FT_LOAD_TARGET_LIGHT)) return NULL;
        FT_Bitmap *b = &face->glyph->bitmap;
        *g = (Glyph){code, (uint16_t)size, (uint8_t)bold, 1, (int)b->width, (int)b->rows, face->glyph->bitmap_left,
                     face->glyph->bitmap_top, (int)(face->glyph->advance.x >> 6), NULL};
        if (g->w && g->h && (g->bits = malloc((size_t)g->w * g->h)))
            for (int r = 0; r < g->h; ++r) memcpy(g->bits + r * g->w, b->buffer + r * b->pitch, (size_t)g->w);
        return g;
    }
    return NULL;   // cache full: the character is skipped
}

static int text_width(const char *s, int size, int bold) {
    int w = 0;
    while (s && *s) { const Glyph *g = glyph(next_code(&s), size, bold); if (g) w += g->advance; }
    return w;
}

// Draws at baseline y; returns the advance.
static int text(uint32_t *px, int stride, int x, int y, const char *s, int size, int bold, uint32_t color, float alpha) {
    int start = x;
    while (s && *s) {
        const Glyph *g = glyph(next_code(&s), size, bold);
        if (!g) continue;
        for (int r = 0; r < g->h; ++r) {
            int py = y - g->top + r;
            if (py < 0 || py >= UI_HEIGHT) continue;
            for (int c = 0; c < g->w; ++c) {
                int pxx = x + g->left + c;
                if (pxx >= 0 && pxx < UI_WIDTH && g->bits[r * g->w + c])
                    blend(&px[py * stride + pxx], color, alpha * g->bits[r * g->w + c] / 255.0f);
            }
        }
        x += g->advance;
    }
    return x - start;
}

// Word-wrapped paragraph; returns the y after the last line. '\n' forces a break.
static int paragraph(uint32_t *px, int stride, int x, int y, int width, const char *s, int size, uint32_t color,
                     float alpha) {
    char line[256] = "";
    int line_height = size * 3 / 2;
    while (s && *s) {
        const char *word_end = s + strcspn(s, " \n");
        char candidate[256];
        snprintf(candidate, sizeof(candidate), "%s%s%.*s", line, *line ? " " : "", (int)(word_end - s), s);
        if (*line && text_width(candidate, size, 0) > width) {
            text(px, stride, x, y, line, size, 0, color, alpha);
            y += line_height;
            snprintf(line, sizeof(line), "%.*s", (int)(word_end - s), s);
        } else snprintf(line, sizeof(line), "%s", candidate);
        s = word_end;
        if (*s == '\n') { text(px, stride, x, y, line, size, 0, color, alpha); y += line_height; *line = 0; }
        if (*s) ++s;
    }
    if (*line) { text(px, stride, x, y, line, size, 0, color, alpha); y += line_height; }
    return y;
}

// Button hint: light disc with a letter, then the action.
static int hint(uint32_t *px, int stride, int x, int y, const char *key, const char *action) {
    int kw = text_width(key, 17, 1), d = 30, w = kw + 14 > d ? kw + 14 : d;
    round_rect(px, stride, x, y - 22, w, d, d / 2.0f, RGB(226, 232, 240), RGB(226, 232, 240), 1);
    text(px, stride, x + (w - kw) / 2, y - 1, key, 17, 1, RGB(14, 18, 26), 1);
    return w + 10 + text(px, stride, x + w + 10, y, action, 19, 0, RGB(170, 180, 196), 1) + 34;
}

// ---- screen ------------------------------------------------------------------
enum { LIST_X = 80, LIST_Y = 180, LIST_W = 640, ROW_H = 40, ROW_GAP = 4, PANEL_X = 770, PANEL_W = 430 };
static const uint32_t BLUE = RGB(77, 163, 255), ORANGE = RGB(255, 154, 46), WHITE = RGB(240, 244, 250);

static void draw_background(uint32_t *px) {
    for (int j = 0; j < UI_HEIGHT; ++j) {
        uint32_t row = mix(RGB(16, 22, 34), RGB(6, 8, 13), j / (float)UI_HEIGHT);
        for (int i = 0; i < UI_WIDTH; ++i) px[j * UI_WIDTH + i] = row;
    }
    glow(px, UI_WIDTH, 1120, 110, 520, RGB(40, 120, 255), 0.22f);
    glow(px, UI_WIDTH, 1230, 700, 420, RGB(255, 120, 20), 0.16f);
    glow(px, UI_WIDTH, 120, 40, 360, RGB(60, 90, 160), 0.10f);
    ring(px, UI_WIDTH, 1150, 150, 118, 170, 6, BLUE, 0.28f);
    ring(px, UI_WIDTH, 1238, 470, 62, 92, 5, ORANGE, 0.24f);
}

int ui_fonts(const char *regular, const char *bold) {
    if (library) return 0;
    if (FT_Init_FreeType(&library)) return -1;
    if (FT_New_Face(library, regular, 0, &faces[0])) { FT_Done_FreeType(library); library = NULL; return -1; }
    if (FT_New_Face(library, bold, 0, &faces[1])) faces[1] = faces[0];
    return 0;
}

int ui_init(const char *regular, const char *bold) {
    if (ui_fonts(regular, bold)) return -1;
    background = malloc(sizeof(uint32_t) * UI_WIDTH * UI_HEIGHT);
    if (!background) return -1;
    draw_background(background);
    return 0;
}

void ui_exit(void) {
    for (int i = 0; i < CACHE; ++i) free(cache[i].bits);
    memset(cache, 0, sizeof(cache));
    if (faces[1] != faces[0]) FT_Done_Face(faces[1]);
    FT_Done_Face(faces[0]);
    FT_Done_FreeType(library);
    library = NULL;
    free(background);
    background = NULL;
}

void ui_render(uint32_t *px, int stride, const UiView *v) {
    for (int j = 0; j < UI_HEIGHT; ++j) memcpy(px + j * stride, background + j * UI_WIDTH, UI_WIDTH * 4);

    // Title.
    text(px, stride, LIST_X - 3, 116, "PORTAL 2", 64, 1, WHITE, 1);
    round_rect(px, stride, LIST_X, 136, 46, 4, 2, BLUE, ORANGE, 1);
    text(px, stride, LIST_X + 60, 143, "Nintendo Switch 2", 19, 0, RGB(140, 152, 172), 1);

    // Option cards, then the moving highlight under the selected one.
    for (int r = 0; r < v->count; ++r)
        round_rect(px, stride, LIST_X, LIST_Y + r * (ROW_H + ROW_GAP), LIST_W, ROW_H, 12, WHITE, WHITE, 0.045f);
    float hy = LIST_Y + v->selection * (ROW_H + ROW_GAP);
    round_rect(px, stride, LIST_X, hy, LIST_W, ROW_H, 12, RGB(42, 110, 220), RGB(30, 60, 120), 0.55f);
    round_rect(px, stride, LIST_X, hy + 10, 4, ROW_H - 20, 2, BLUE, BLUE, 1);
    for (int r = 0; r < v->count; ++r) {
        const UiRow *row = &v->rows[r];
        int y = LIST_Y + r * (ROW_H + ROW_GAP), base = y + ROW_H / 2 + 8, selected = r == v->selected;
        text(px, stride, LIST_X + 26, base, row->label, 22, 0, selected ? WHITE : RGB(190, 200, 216), 1);
        float t = ease(row->changed);
        int value_w = text_width(row->value, 22, 1), right = LIST_X + LIST_W - (selected ? 50 : 26);
        int vx = right - value_w + (int)((1 - t) * 18 * row->direction);
        text(px, stride, vx, base, row->value, 22, 1, selected ? WHITE : RGB(214, 222, 234), 0.25f + 0.75f * t);
        if (selected) {
            text(px, stride, right - value_w - 30, base, "\xe2\x97\x80", 15, 0, BLUE, 1);   // ◀
            text(px, stride, right + 14, base, "\xe2\x96\xb6", 15, 0, BLUE, 1);              // ▶
        }
    }

    // Help panel for the selected option.
    int panel_y = LIST_Y, panel_h = 424;   // down to above the JOUER button
    round_rect(px, stride, PANEL_X, panel_y, PANEL_W, panel_h, 16, RGB(255, 255, 255), RGB(255, 255, 255), 0.05f);
    text(px, stride, PANEL_X + 28, panel_y + 50, v->help_title, 26, 1, WHITE, 1);
    round_rect(px, stride, PANEL_X + 28, panel_y + 66, 34, 3, 1.5f, BLUE, BLUE, 1);
    int y = paragraph(px, stride, PANEL_X + 28, panel_y + 104, PANEL_W - 56, v->help_body, 19, RGB(176, 186, 202), 1);
    if (v->help_note && *v->help_note)
        paragraph(px, stride, PANEL_X + 28, y + 8, PANEL_W - 56, v->help_note, 19, ORANGE, 1);

    // Play button with a slow glow.
    float pulse = 0.5f + 0.5f * sinf(v->time * 2.4f);
    int bx = PANEL_X + PANEL_W - 250, by = 616, bw = 250, bh = 66;
    round_rect(px, stride, bx - 6, by - 6, bw + 12, bh + 12, 39, ORANGE, ORANGE, 0.10f + 0.12f * pulse);
    round_rect(px, stride, bx, by, bw, bh, 33, RGB(255, 170, 60), RGB(255, 122, 26), 1);
    round_rect(px, stride, bx + 18, by + 17, 32, 32, 16, RGB(24, 16, 8), RGB(24, 16, 8), 0.9f);
    int aw = text_width("A", 18, 1);
    text(px, stride, bx + 34 - aw / 2, by + 40, "A", 18, 1, RGB(255, 170, 60), 1);
    text(px, stride, bx + 70, by + 44, v->play ? v->play : "JOUER", 28, 1, RGB(26, 16, 6), 1);

    // Controls.
    int x = LIST_X, fy = 664;
    x += hint(px, stride, x, fy, "\xe2\x86\x95", v->hints[0] ? v->hints[0] : "Choisir");    // ↕
    x += hint(px, stride, x, fy, "\xe2\x86\x94", v->hints[1] ? v->hints[1] : "Modifier");   // ↔
    hint(px, stride, x, fy, "+", v->hints[2] ? v->hints[2] : "Quitter");

    if (v->fade < 1) {   // fade from/to black
        unsigned a = (unsigned)(clampf(v->fade, 0, 1) * 256);
        for (int j = 0; j < UI_HEIGHT; ++j)
            for (uint32_t *p = px + j * stride, *end = p + UI_WIDTH; p < end; ++p) {
                uint32_t d = *p;
                *p = 0xff000000u | ((d >> 16 & 0xff) * a >> 8) << 16 | ((d >> 8 & 0xff) * a >> 8) << 8 | ((d & 0xff) * a >> 8);
            }
    }
}

// FPS badge: translucent dark pill (alpha in the image), coloured dot, number and "FPS".
void ui_fps_badge(uint32_t *px, int w, int h, int fps) {
    for (int j = 0; j < h; ++j)
        for (int i = 0; i < w; ++i) {
            float r = h / 2.0f, cx = i + 0.5f, cy = j + 0.5f;
            float dx = fmaxf(fmaxf(r - cx, cx - (w - r)), 0), dy = fmaxf(fmaxf(r - cy, cy - (h - r)), 0);
            float coverage = clampf(r + 0.5f - sqrtf(dx * dx + dy * dy), 0, 1);
            px[j * w + i] = (uint32_t)(coverage * 0.72f * 255) << 24 | 0x00160e0au;   // RGB(10, 14, 22)
        }
    uint32_t dot = fps >= 55 ? RGB(74, 222, 128) : fps >= 30 ? RGB(250, 204, 21) : RGB(248, 113, 113);
    float r = 6, cx = h / 2.0f + 2, cy = h / 2.0f;
    for (int j = (int)(cy - r - 1); j <= (int)(cy + r + 1); ++j)
        for (int i = (int)(cx - r - 1); i <= (int)(cx + r + 1); ++i) {
            float coverage = clampf(r + 0.5f - hypotf(i + 0.5f - cx, j + 0.5f - cy), 0, 1);
            if (coverage > 0) blend(&px[j * w + i], dot, coverage);
        }
    char number[16];
    snprintf(number, sizeof(number), "%d", fps < 0 ? 0 : fps > 999 ? 999 : fps);
    int x = (int)(cx + r + 10), base = h / 2 + 11;
    x += text(px, w, x, base, number, 30, 1, RGB(244, 247, 252), 1);
    text(px, w, x + 6, base, "FPS", 15, 1, RGB(150, 162, 182), 1);
}

// ---- loading screen ----------------------------------------------------------
static const struct { const char *language, *title, *shaders, *data; } loading_text[] = {
    {"english", "Loading", "Preparing shaders", "Reading game data"},
    {"french", "Chargement", "Préparation des shaders", "Lecture des données"},
    {"spanish", "Cargando", "Preparando shaders", "Leyendo datos"},
    {"german", "Wird geladen", "Shader werden vorbereitet", "Spieldaten werden gelesen"},
    {"italian", "Caricamento", "Preparazione degli shader", "Lettura dei dati"},
    {"portuguese", "Carregando", "Preparando shaders", "Lendo dados"},
    {"brazilian", "Carregando", "Preparando shaders", "Lendo dados"},
};

// Spinner: faint full ring plus a comet arc (bright head, fading tail) turning with `time`.
static void spinner(uint32_t *px, int stride, float cx, float cy, float r, float width, float time) {
    const float tau = 6.2831853f, arc = 4.4f, head = fmodf(time * 5.0f, tau);
    for (int j = (int)(cy - r - width); j <= (int)(cy + r + width); ++j)
        for (int i = (int)(cx - r - width); i <= (int)(cx + r + width); ++i) {
            float dx = i + 0.5f - cx, dy = j + 0.5f - cy;
            float coverage = clampf(width / 2 + 0.5f - fabsf(hypotf(dx, dy) - r), 0, 1);
            if (coverage <= 0) continue;
            blend(&px[j * stride + i], WHITE, 0.08f * coverage);
            float behind = fmodf(head - atan2f(dy, dx) + 2 * tau, tau);   // 0 at the head
            if (behind < arc) {
                float t = 1 - behind / arc;
                blend(&px[j * stride + i], mix(BLUE, RGB(150, 230, 255), t * t), coverage * t * sqrtf(t));
            }
        }
}

void ui_loading_panel(uint32_t *px, const UiLoading *s) {
    enum { W = UI_LOADING_W, H = UI_LOADING_H, TEXT_X = 146, RIGHT = W - 38 };
    static uint32_t *card;
    if (!card && (card = malloc(sizeof(uint32_t) * W * H)))   // rounded card, corner coverage in the alpha
        for (int j = 0; j < H; ++j)
            for (int i = 0; i < W; ++i) {
                float r = 26, cx = i + 0.5f, cy = j + 0.5f;
                float dx = fmaxf(fmaxf(r - cx, cx - (W - r)), 0), dy = fmaxf(fmaxf(r - cy, cy - (H - r)), 0);
                float coverage = clampf(r + 0.5f - sqrtf(dx * dx + dy * dy), 0, 1);
                card[j * W + i] = (uint32_t)(coverage * 255) << 24 | 0x00170f0bu;   // RGB(11, 15, 23); opaque: blend() writes alpha 1
            }
    if (card) memcpy(px, card, sizeof(uint32_t) * W * H);
    else memset(px, 0, sizeof(uint32_t) * W * H);

    int lang = 0;
    for (unsigned i = 0; s->language && i < sizeof(loading_text) / sizeof(*loading_text); ++i)
        if (!strcmp(s->language, loading_text[i].language)) lang = (int)i;
    round_rect(px, W, 30, 0, W - 60, 3, 1.5f, BLUE, ORANGE, 0.95f);   // Aperture blue → orange edge
    spinner(px, W, 80, H / 2.0f, 34, 7, s->time);

    char line[128], right[32];
    int known = s->total && s->done <= s->total;
    float progress = known ? (float)s->done / (float)s->total : 0;
    text(px, W, TEXT_X, 62, loading_text[lang].title, 32, 1, WHITE, 1);
    if (known) {
        snprintf(right, sizeof(right), "%d %%", (int)(progress * 100));
        text(px, W, RIGHT - text_width(right, 28, 1), 62, right, 28, 1, RGB(120, 196, 255), 1);
    }
    if (s->done && known) snprintf(line, sizeof(line), "%s  \xc2\xb7  %u / %u", loading_text[lang].shaders, s->done, s->total);
    else if (s->done) snprintf(line, sizeof(line), "%s  \xc2\xb7  %u", loading_text[lang].shaders, s->done);
    else snprintf(line, sizeof(line), "%s", loading_text[lang].data);
    text(px, W, TEXT_X, 98, line, 20, 0, RGB(158, 170, 190), 1);
    snprintf(right, sizeof(right), "%d s", (int)s->seconds);
    text(px, W, RIGHT - text_width(right, 20, 0), 98, right, 20, 0, RGB(110, 122, 142), 1);

    // Bar: track, then the filled part (or a gliding segment when the total is unknown) with a sheen.
    float bx = TEXT_X, by = 116, bw = RIGHT - TEXT_X, bh = 10;
    round_rect(px, W, bx, by, bw, bh, bh / 2, WHITE, WHITE, 0.08f);
    float fx = bx, fw = bw * progress;
    if (!known) {
        fw = bw * 0.26f;
        fx = bx + (bw - fw) * (0.5f + 0.5f * sinf(s->time * 2.2f));
    }
    if (fw >= 1) {
        fw = fmaxf(fw, bh);
        round_rect(px, W, fx, by, fw, bh, bh / 2, RGB(48, 132, 255), RGB(110, 226, 255), 1);
        float sheen = fx + fmodf(s->time * 260, fw + 120) - 60;   // soft light sweeping along the fill
        for (int j = (int)by; j < (int)(by + bh); ++j)
            for (int i = (int)fmaxf(fx, sheen - 60); i < (int)fminf(fx + fw, sheen + 60); ++i)
                blend(&px[j * W + i], WHITE, 0.35f * (1 - fabsf(i + 0.5f - sheen) / 60));
        glow(px, W, fx + fw, by + bh / 2, 22, RGB(110, 226, 255), 0.35f);
    }
}
