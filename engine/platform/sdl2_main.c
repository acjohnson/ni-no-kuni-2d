/* ============================================================================
 * sdl2_main.c — Project Hearth Native Desktop Host (Linux / Windows / macOS)
 *
 * Pure C99 + SDL2 ONLY (zero SDL_ttf, SDL_image, or SDL_mixer dependencies!).
 * Features:
 *   - Integer-scaled 16-bit virtual PPU (320x224 Genesis / 256x224 SNES)
 *   - Built-in 16x16 pixel-art tile & sprite software renderer using the
 *     exact 4x16 master palettes from engine/core/hearth_data.c
 *   - Crisp embedded 5x7 bitmap font (no external font files required)
 *   - Built-in 8-channel 16-bit retro PCM synthesizer (Square / Tri / Noise)
 *   - Keyboard + automatic SDL_GameController hot-plug support
 *   - Exact 60Hz deterministic simulation accumulator
 *
 * Build on Ubuntu Noble amd64:
 *   sudo apt install build-essential libsdl2-dev
 *   make run
 * ============================================================================ */

#define SDL_MAIN_HANDLED
#include <SDL2/SDL.h>

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../core/hearth_core.h"
#include "pixel_art_data.h"
#include "cinema_cg_sdl2.h"
#include "menu_art_rom.h"
#include "hearth_hero24.h"
#define HEARTH_INCLUDE_SDL2_TERRAIN 1
#include "hearth_terrain_rom.h"
#define HEARTH_INCLUDE_SDL2_BATTLE_BG 1
#include "battle_bg_rom.h"

/* ============================================================================
 * 1. VIRTUAL PPU FRAMEBUFFER & PIXEL HELPERS
 * ============================================================================ */
#define FB_MAX_W 320
#define FB_MAX_H 224

static uint32_t g_fb[FB_MAX_W * FB_MAX_H];
static uint32_t g_battle_bg_fb[320 * 160];
static uint8_t  g_battle_bg_cached_biome = 255u;
static uint8_t  g_battle_bg_cached_tod   = 255u;
static uint32_t g_pal_argb[4][16];
static uint32_t g_chrono_pal_argb[4][16];
static int8_t   g_chrono_anim_lut[CHRONO_META_COUNT];
static HearthState g_state;

static bool g_scanlines = false;
static bool g_muted     = false;
static bool g_fullscreen = false;
static uint16_t g_ppu_w = 320;
static uint16_t g_ppu_h = 224;

static inline uint32_t rgb_to_argb(uint32_t rgb) {
    return 0xFF000000u | (rgb & 0x00FFFFFFu);
}

static inline uint32_t pal_col(uint8_t pal, uint8_t idx) {
    return g_pal_argb[pal & 3u][idx & 15u];
}

static uint8_t  g_last_terrain_pal = 255u;
static uint16_t g_last_tod_phase   = 0xFFFFu;
static bool     g_last_outdoor_tod = false;

static inline uint32_t lerp_rgb888(uint32_t a, uint32_t b, uint16_t t256) {
    uint32_t inv = (uint32_t)(256u - t256);
    uint32_t r = (((a >> 16) & 0xFFu) * inv + ((b >> 16) & 0xFFu) * t256 + 128u) >> 8;
    uint32_t g = (((a >> 8)  & 0xFFu) * inv + ((b >> 8)  & 0xFFu) * t256 + 128u) >> 8;
    uint32_t bl = ((a & 0xFFu) * inv + (b & 0xFFu) * t256 + 128u) >> 8;
    return (r << 16) | (g << 8) | bl;
}

static inline uint32_t grade_rgb888(uint32_t rgb, const HearthTodGrade *gr) {
    uint32_t r = (((rgb >> 16) & 0xFFu) * (uint32_t)gr->mr + (uint32_t)gr->ar8 + 128u) >> 8;
    uint32_t g = (((rgb >> 8)  & 0xFFu) * (uint32_t)gr->mg + (uint32_t)gr->ag8 + 128u) >> 8;
    uint32_t b = ((rgb         & 0xFFu) * (uint32_t)gr->mb + (uint32_t)gr->ab8 + 128u) >> 8;
    if (r > 255u) r = 255u;
    if (g > 255u) g = 255u;
    if (b > 255u) b = 255u;
    return (r << 16) | (g << 8) | b;
}

static void apply_zone_palette(uint8_t pal_id, uint16_t tod_phase, bool has_outdoor_tod) {
    static const uint8_t TOD_KEYS[4] = {
        ZPAL_AUTUMN_MORNING, ZPAL_ALDERBROOK, ZPAL_AUTUMN_DUSK, ZPAL_AUTUMN_NIGHT
    };
    if (pal_id >= ZPAL_COUNT) pal_id = 0;
    bool is_autumn_blend = has_outdoor_tod && (
        pal_id == ZPAL_AUTUMN_MORNING || pal_id == ZPAL_ALDERBROOK ||
        pal_id == ZPAL_AUTUMN_DUSK    || pal_id == ZPAL_AUTUMN_NIGHT
    );
    uint16_t eff_phase = has_outdoor_tod ? (uint16_t)(tod_phase & 1023u) : 0u;
    if (g_last_terrain_pal == pal_id && g_last_tod_phase == eff_phase && g_last_outdoor_tod == has_outdoor_tod) return;
    g_last_terrain_pal = pal_id;
    g_last_tod_phase   = eff_phase;
    g_last_outdoor_tod = has_outdoor_tod;

    if (is_autumn_blend) {
        uint8_t  seg  = (uint8_t)((eff_phase >> 8) & 3u);
        uint16_t frac = (uint16_t)(eff_phase & 255u);
        uint8_t  pA   = TOD_KEYS[seg];
        uint8_t  pB   = TOD_KEYS[(seg + 1u) & 3u];
        for (int i = 0; i < 16; i++) {
            uint32_t rgb = lerp_rgb888(HEARTH_ZONE_PALETTES_RGB[pA][i], HEARTH_ZONE_PALETTES_RGB[pB][i], frac);
            g_pal_argb[0][i] = (i == 0) ? 0u : rgb_to_argb(rgb);
        }
        for (int p = 0; p < 4; p++) {
            for (int i = 0; i < 16; i++) {
                uint32_t rgb = lerp_rgb888(SDL_CHRONO_PALS[pA][p][i], SDL_CHRONO_PALS[pB][p][i], frac);
                g_chrono_pal_argb[p][i] = (i == 0) ? 0u : rgb_to_argb(rgb);
            }
        }
    } else if (has_outdoor_tod) {
        HearthTodGrade gr;
        hearth_tod_grade_params(eff_phase, &gr);
        for (int i = 0; i < 16; i++) {
            uint32_t base = HEARTH_ZONE_PALETTES_RGB[pal_id][i];
            uint32_t rgb = (i == 0 || (pal_id == ZPAL_VOLCANO && (i == 12 || i == 13)))
                ? base : grade_rgb888(base, &gr);
            g_pal_argb[0][i] = (i == 0) ? 0u : rgb_to_argb(rgb);
        }
        for (int p = 0; p < 4; p++) {
            for (int i = 0; i < 16; i++) {
                uint32_t base = SDL_CHRONO_PALS[pal_id][p][i];
                uint32_t rgb = (i == 0 || hearth_tod_is_emissive_4pal(pal_id, (uint8_t)p, (uint8_t)i))
                    ? base : grade_rgb888(base, &gr);
                g_chrono_pal_argb[p][i] = (i == 0) ? 0u : rgb_to_argb(rgb);
            }
        }
    } else {
        for (int i = 0; i < 16; i++) {
            g_pal_argb[0][i] = (i == 0) ? 0u : rgb_to_argb(HEARTH_ZONE_PALETTES_RGB[pal_id][i]);
        }
        for (int p = 0; p < 4; p++) {
            for (int i = 0; i < 16; i++) {
                g_chrono_pal_argb[p][i] = (i == 0) ? 0u : rgb_to_argb(SDL_CHRONO_PALS[pal_id][p][i]);
            }
        }
    }
}

static void init_palettes(void) {
    for (int p = 0; p < 4; p++) {
        for (int i = 0; i < 16; i++) {
            g_pal_argb[p][i] = (i == 0) ? 0u : rgb_to_argb(HEARTH_PALETTES_RGB[p][i]);
        }
    }
    for (unsigned m = 0; m < CHRONO_META_COUNT; m++) {
        g_chrono_anim_lut[m] = -1;
    }
    for (unsigned ai = 0; ai < SDL_CHRONO_ANIM_META_COUNT; ai++) {
        uint8_t mid = SDL_CHRONO_ANIM_IDS[ai];
#if CHRONO_META_COUNT < 256u
        if (mid < CHRONO_META_COUNT)
#endif
        {
            g_chrono_anim_lut[mid] = (int8_t)ai;
        }
    }
    g_last_terrain_pal = 255u;
    g_last_tod_phase   = 0xFFFFu;
    apply_zone_palette(0, 0, false);
}

static inline void put_px(int x, int y, uint32_t col) {
    if ((unsigned)x < (unsigned)g_ppu_w && (unsigned)y < (unsigned)g_ppu_h) {
        g_fb[y * FB_MAX_W + x] = col;
    }
}

static inline void put_px_blend(int x, int y, uint32_t col, uint8_t alpha) {
    if ((unsigned)x >= (unsigned)g_ppu_w || (unsigned)y >= (unsigned)g_ppu_h) return;
    uint32_t dst = g_fb[y * FB_MAX_W + x];
    uint32_t inv = (uint32_t)(255u - alpha);
    uint32_t sr = (col >> 16) & 0xFFu, sg = (col >> 8) & 0xFFu, sb = col & 0xFFu;
    uint32_t dr = (dst >> 16) & 0xFFu, dg = (dst >> 8) & 0xFFu, db = dst & 0xFFu;
    uint32_t r = (sr * alpha + dr * inv) >> 8;
    uint32_t g = (sg * alpha + dg * inv) >> 8;
    uint32_t b = (sb * alpha + db * inv) >> 8;
    g_fb[y * FB_MAX_W + x] = 0xFF000000u | (r << 16) | (g << 8) | b;
}

static void fill_rect_px(int x, int y, int w, int h, uint32_t col) {
    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = x + w > (int)g_ppu_w ? (int)g_ppu_w : x + w;
    int y1 = y + h > (int)g_ppu_h ? (int)g_ppu_h : y + h;
    for (int py = y0; py < y1; py++) {
        uint32_t *row = &g_fb[py * FB_MAX_W];
        for (int px = x0; px < x1; px++) {
            row[px] = col;
        }
    }
}

static void fill_rect_alpha(int x, int y, int w, int h, uint32_t col, uint8_t alpha) {
    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = x + w > (int)g_ppu_w ? (int)g_ppu_w : x + w;
    int y1 = y + h > (int)g_ppu_h ? (int)g_ppu_h : y + h;
    for (int py = y0; py < y1; py++) {
        for (int px = x0; px < x1; px++) {
            put_px_blend(px, py, col, alpha);
        }
    }
}

static void draw_rect_outline(int x, int y, int w, int h, uint32_t col) {
    fill_rect_px(x, y, w, 1, col);
    fill_rect_px(x, y + h - 1, w, 1, col);
    fill_rect_px(x, y, 1, h, col);
    fill_rect_px(x + w - 1, y, 1, h, col);
}

static void draw_circle_outline(int cx, int cy, int r, uint32_t col) {
    if (r <= 0) return;
    int x = r, y = 0, err = 1 - x;
    while (x >= y) {
        put_px(cx + x, cy + y, col); put_px(cx + y, cy + x, col);
        put_px(cx - y, cy + x, col); put_px(cx - x, cy + y, col);
        put_px(cx - x, cy - y, col); put_px(cx - y, cy - x, col);
        put_px(cx + y, cy - x, col); put_px(cx + x, cy - y, col);
        y++;
        if (err < 0) {
            err += 2 * y + 1;
        } else {
            x--;
            err += 2 * (y - x + 1);
        }
    }
}

static void fill_ellipse_alpha(int cx, int cy, int rx, int ry, uint32_t col, uint8_t alpha) {
    if (rx <= 0 || ry <= 0) return;
    int rx2 = rx * rx, ry2 = ry * ry;
    for (int dy = -ry; dy <= ry; dy++) {
        for (int dx = -rx; dx <= rx; dx++) {
            if (dx * dx * ry2 + dy * dy * rx2 <= rx2 * ry2) {
                put_px_blend(cx + dx, cy + dy, col, alpha);
            }
        }
    }
}

static void draw_line_px(int x0, int y0, int x1, int y1, uint32_t col) {
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        put_px(x0, y0, col);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

/* ============================================================================
 * 2. EMBEDDED 5x8 CRISP 16-BIT BITMAP FONT (Full ASCII 32..126 incl. lowercase)
 * ============================================================================ */
static const uint8_t FONT_5X8[95][8] = {
    /* 32 ' ' */ {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00},
    /* 33 '!' */ {0x04,0x04,0x04,0x04,0x04,0x00,0x04,0x00},
    /* 34 '"' */ {0x0A,0x0A,0x00,0x00,0x00,0x00,0x00,0x00},
    /* 35 '#' */ {0x0A,0x1F,0x0A,0x0A,0x1F,0x0A,0x00,0x00},
    /* 36 '$' */ {0x04,0x0F,0x14,0x0E,0x05,0x1E,0x04,0x00},
    /* 37 '%' */ {0x18,0x19,0x02,0x04,0x08,0x13,0x03,0x00},
    /* 38 '&' */ {0x0C,0x12,0x14,0x08,0x15,0x12,0x0D,0x00},
    /* 39 ''' */ {0x04,0x04,0x00,0x00,0x00,0x00,0x00,0x00},
    /* 40 '(' */ {0x02,0x04,0x08,0x08,0x08,0x04,0x02,0x00},
    /* 41 ')' */ {0x08,0x04,0x02,0x02,0x02,0x04,0x08,0x00},
    /* 42 '*' */ {0x00,0x0A,0x04,0x1F,0x04,0x0A,0x00,0x00},
    /* 43 '+' */ {0x00,0x04,0x04,0x1F,0x04,0x04,0x00,0x00},
    /* 44 ',' */ {0x00,0x00,0x00,0x00,0x00,0x04,0x04,0x08},
    /* 45 '-' */ {0x00,0x00,0x00,0x1F,0x00,0x00,0x00,0x00},
    /* 46 '.' */ {0x00,0x00,0x00,0x00,0x00,0x00,0x04,0x00},
    /* 47 '/' */ {0x01,0x01,0x02,0x04,0x08,0x10,0x10,0x00},
    /* 48 '0' */ {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E,0x00},
    /* 49 '1' */ {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E,0x00},
    /* 50 '2' */ {0x0E,0x11,0x01,0x06,0x08,0x10,0x1F,0x00},
    /* 51 '3' */ {0x0E,0x11,0x01,0x06,0x01,0x11,0x0E,0x00},
    /* 52 '4' */ {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02,0x00},
    /* 53 '5' */ {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E,0x00},
    /* 54 '6' */ {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E,0x00},
    /* 55 '7' */ {0x1F,0x01,0x02,0x04,0x08,0x08,0x08,0x00},
    /* 56 '8' */ {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E,0x00},
    /* 57 '9' */ {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C,0x00},
    /* 58 ':' */ {0x00,0x04,0x00,0x00,0x00,0x04,0x00,0x00},
    /* 59 ';' */ {0x00,0x04,0x00,0x00,0x00,0x04,0x04,0x08},
    /* 60 '<' */ {0x02,0x04,0x08,0x10,0x08,0x04,0x02,0x00},
    /* 61 '=' */ {0x00,0x00,0x1F,0x00,0x1F,0x00,0x00,0x00},
    /* 62 '>' */ {0x08,0x04,0x02,0x01,0x02,0x04,0x08,0x00},
    /* 63 '?' */ {0x0E,0x11,0x01,0x02,0x04,0x00,0x04,0x00},
    /* 64 '@' */ {0x0E,0x11,0x17,0x15,0x17,0x10,0x0E,0x00},
    /* 65 'A' */ {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11,0x00},
    /* 66 'B' */ {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E,0x00},
    /* 67 'C' */ {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E,0x00},
    /* 68 'D' */ {0x1C,0x12,0x11,0x11,0x11,0x12,0x1C,0x00},
    /* 69 'E' */ {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F,0x00},
    /* 70 'F' */ {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10,0x00},
    /* 71 'G' */ {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F,0x00},
    /* 72 'H' */ {0x11,0x11,0x11,0x1F,0x11,0x11,0x11,0x00},
    /* 73 'I' */ {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E,0x00},
    /* 74 'J' */ {0x07,0x02,0x02,0x02,0x12,0x12,0x0C,0x00},
    /* 75 'K' */ {0x11,0x12,0x14,0x18,0x14,0x12,0x11,0x00},
    /* 76 'L' */ {0x10,0x10,0x10,0x10,0x10,0x10,0x1F,0x00},
    /* 77 'M' */ {0x11,0x1B,0x15,0x15,0x11,0x11,0x11,0x00},
    /* 78 'N' */ {0x11,0x19,0x15,0x13,0x11,0x11,0x11,0x00},
    /* 79 'O' */ {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E,0x00},
    /* 80 'P' */ {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10,0x00},
    /* 81 'Q' */ {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D,0x00},
    /* 82 'R' */ {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11,0x00},
    /* 83 'S' */ {0x0E,0x11,0x10,0x0E,0x01,0x11,0x0E,0x00},
    /* 84 'T' */ {0x1F,0x04,0x04,0x04,0x04,0x04,0x04,0x00},
    /* 85 'U' */ {0x11,0x11,0x11,0x11,0x11,0x11,0x0E,0x00},
    /* 86 'V' */ {0x11,0x11,0x11,0x11,0x11,0x0A,0x04,0x00},
    /* 87 'W' */ {0x11,0x11,0x11,0x15,0x15,0x1B,0x11,0x00},
    /* 88 'X' */ {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11,0x00},
    /* 89 'Y' */ {0x11,0x11,0x0A,0x04,0x04,0x04,0x04,0x00},
    /* 90 'Z' */ {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F,0x00},
    /* 91 '[' */ {0x0E,0x08,0x08,0x08,0x08,0x08,0x0E,0x00},
    /* 92 '\' */ {0x10,0x10,0x08,0x04,0x02,0x01,0x01,0x00},
    /* 93 ']' */ {0x0E,0x02,0x02,0x02,0x02,0x02,0x0E,0x00},
    /* 94 '^' */ {0x04,0x0A,0x11,0x00,0x00,0x00,0x00,0x00},
    /* 95 '_' */ {0x00,0x00,0x00,0x00,0x00,0x00,0x1F,0x00},
    /* 96 '`' */ {0x08,0x04,0x00,0x00,0x00,0x00,0x00,0x00},
    /* 97 'a' */ {0x00,0x00,0x0E,0x01,0x0F,0x11,0x0F,0x00},
    /* 98 'b' */ {0x10,0x10,0x1E,0x11,0x11,0x11,0x1E,0x00},
    /* 99 'c' */ {0x00,0x00,0x0E,0x10,0x10,0x10,0x0E,0x00},
    /* 100 'd'*/ {0x01,0x01,0x0F,0x11,0x11,0x11,0x0F,0x00},
    /* 101 'e'*/ {0x00,0x00,0x0E,0x11,0x1F,0x10,0x0E,0x00},
    /* 102 'f'*/ {0x06,0x08,0x1E,0x08,0x08,0x08,0x08,0x00},
    /* 103 'g'*/ {0x00,0x00,0x0F,0x11,0x11,0x0F,0x01,0x0E},
    /* 104 'h'*/ {0x10,0x10,0x1E,0x11,0x11,0x11,0x11,0x00},
    /* 105 'i'*/ {0x04,0x00,0x0C,0x04,0x04,0x04,0x0E,0x00},
    /* 106 'j'*/ {0x02,0x00,0x06,0x02,0x02,0x02,0x12,0x0C},
    /* 107 'k'*/ {0x10,0x10,0x12,0x14,0x18,0x14,0x12,0x00},
    /* 108 'l'*/ {0x0C,0x04,0x04,0x04,0x04,0x04,0x0E,0x00},
    /* 109 'm'*/ {0x00,0x00,0x1A,0x15,0x15,0x15,0x11,0x00},
    /* 110 'n'*/ {0x00,0x00,0x1E,0x11,0x11,0x11,0x11,0x00},
    /* 111 'o'*/ {0x00,0x00,0x0E,0x11,0x11,0x11,0x0E,0x00},
    /* 112 'p'*/ {0x00,0x00,0x1E,0x11,0x11,0x1E,0x10,0x10},
    /* 113 'q'*/ {0x00,0x00,0x0F,0x11,0x11,0x0F,0x01,0x01},
    /* 114 'r'*/ {0x00,0x00,0x16,0x19,0x10,0x10,0x10,0x00},
    /* 115 's'*/ {0x00,0x00,0x0F,0x10,0x0E,0x01,0x1E,0x00},
    /* 116 't'*/ {0x08,0x08,0x1E,0x08,0x08,0x09,0x06,0x00},
    /* 117 'u'*/ {0x00,0x00,0x11,0x11,0x11,0x11,0x0F,0x00},
    /* 118 'v'*/ {0x00,0x00,0x11,0x11,0x11,0x0A,0x04,0x00},
    /* 119 'w'*/ {0x00,0x00,0x11,0x15,0x15,0x15,0x0A,0x00},
    /* 120 'x'*/ {0x00,0x00,0x11,0x0A,0x04,0x0A,0x11,0x00},
    /* 121 'y'*/ {0x00,0x00,0x11,0x11,0x11,0x0F,0x01,0x0E},
    /* 122 'z'*/ {0x00,0x00,0x1F,0x02,0x04,0x08,0x1F,0x00},
    /* 123 '{'*/ {0x02,0x04,0x04,0x08,0x04,0x04,0x02,0x00},
    /* 124 '|'*/ {0x04,0x04,0x04,0x04,0x04,0x04,0x04,0x00},
    /* 125 '}'*/ {0x08,0x04,0x04,0x02,0x04,0x04,0x08,0x00},
    /* 126 '~'*/ {0x00,0x00,0x08,0x15,0x02,0x00,0x00,0x00}
};

static void draw_char(int x, int y, char c, uint32_t col, int scale) {
    if (c < 32 || c > 126) c = '?';
    const uint8_t *rows = FONT_5X8[c - 32];
    for (int ry = 0; ry < 8; ry++) {
        uint8_t bits = rows[ry];
        for (int rx = 0; rx < 5; rx++) {
            if (bits & (1u << (4 - rx))) {
                if (scale <= 1) {
                    put_px(x + rx, y + ry, col);
                } else {
                    fill_rect_px(x + rx * scale, y + ry * scale, scale, scale, col);
                }
            }
        }
    }
}

static void draw_text_n(int x, int y, const char *s, size_t max_chars, uint32_t col, bool shadow) {
    if (!s) return;
    int cx = x;
    for (size_t i = 0; i < max_chars && s[i] != '\0'; i++) {
        if (shadow) draw_char(cx + 1, y + 1, s[i], 0xFF14101Au, 1);
        draw_char(cx, y, s[i], col, 1);
        cx += 6;
    }
}

static void draw_text(int x, int y, const char *s, uint32_t col, bool shadow) {
    if (!s) return;
    draw_text_n(x, y, s, strlen(s), col, shadow);
}

static void draw_text_centered(int cx, int y, const char *s, uint32_t col, bool shadow) {
    if (!s) return;
    int w = (int)strlen(s) * 6 - 1;
    draw_text(cx - w / 2, y, s, col, shadow);
}

static void draw_text_scaled_centered(int cx, int y, const char *s, uint32_t col, int scale) {
    if (!s) return;
    size_t len = strlen(s);
    int w = (int)len * 6 * scale - scale;
    int x = cx - w / 2;
    for (size_t i = 0; i < len; i++) {
        draw_char(x + 1, y + 1, s[i], 0xFF120F18u, scale);
        draw_char(x, y, s[i], col, scale);
        x += 6 * scale;
    }
}

static int count_wrapped_lines(int max_w, const char *s, size_t max_chars) {
    if (!s || max_chars == 0) return 1;
    int max_cols = max_w / 6;
    if (max_cols < 8) max_cols = 8;
    size_t pos = 0;
    int lines = 0;
    while (pos < max_chars && s[pos] != '\0' && lines < 6) {
        while (pos < max_chars && s[pos] == ' ') pos++;
        if (pos >= max_chars || s[pos] == '\0') break;
        size_t take = 0;
        size_t last_space = 0;
        while (pos + take < max_chars && s[pos + take] != '\0' && (int)take < max_cols) {
            if (s[pos + take] == ' ') last_space = take;
            take++;
        }
        if ((int)take == max_cols && pos + take < max_chars && s[pos + take] != ' ' && s[pos + take] != '\0' && last_space > 0) {
            take = last_space;
        }
        pos += take;
        lines++;
    }
    return (lines < 1) ? 1 : lines;
}

static void draw_text_wrapped(int x, int y, int max_w, const char *s, size_t visible_chars, uint32_t col) {
    if (!s) return;
    int max_cols = max_w / 6;
    if (max_cols < 8) max_cols = 8;
    size_t pos = 0;
    int cy = y;
    int line_num = 0;
    while (pos < visible_chars && s[pos] != '\0' && line_num < 6) {
        while (pos < visible_chars && s[pos] == ' ') pos++;
        if (pos >= visible_chars || s[pos] == '\0') break;
        size_t take = 0;
        size_t last_space = 0;
        while (pos + take < visible_chars && s[pos + take] != '\0' && (int)take < max_cols) {
            if (s[pos + take] == ' ') last_space = take;
            take++;
        }
        if ((int)take == max_cols && pos + take < visible_chars && s[pos + take] != ' ' && s[pos + take] != '\0' && last_space > 0) {
            take = last_space;
        }
        draw_text_n(x, cy, s + pos, take, col, true);
        pos += take;
        cy += 10;
        line_num++;
    }
}

/* ============================================================================
 * 3. RETRO 8-VOICE 16-BIT PCM AUDIO SYNTHESIZER (SDL2 Audio Callback)
 * ============================================================================ */
#define SYNTH_SAMPLE_RATE 44100
#define SYNTH_MAX_VOICES  8

typedef enum {
    WAVE_SQUARE50 = 0,
    WAVE_SQUARE25 = 1,
    WAVE_TRIANGLE = 2,
    WAVE_NOISE         = 3,
    WAVE_SINE_SOFT     = 4,
    WAVE_VORTEX_SWIRL  = 5,
    WAVE_VORTEX_WHOOSH = 6
} SynthWave;

typedef struct {
    bool      active;
    uint8_t   wave;
    uint32_t  phase_acc;
    uint32_t  phase_inc;
    int32_t   phase_slide;
    int32_t   samples_left;
    int32_t   total_samples;
    int32_t   volume;      /* 0..8192 */
    int32_t   lp_state;    /* 1-pole low-pass smoother for soft organic noise SFX */
    int32_t   last_out;    /* last output sample for zero-pop voice steal */
    int32_t   click_dc;    /* exponential de-click offset */
    uint16_t  lfsr;
} SynthVoice;

static SynthVoice g_voices[SYNTH_MAX_VOICES];
static SDL_AudioDeviceID g_audio_dev = 0;

/* ----------------------------------------------------------------------------
 * 9-Track Procedural 16-Bit JRPG BGM Sequencer (Matches HearthBgmId 0..8)
 * ---------------------------------------------------------------------------- */

#define BGM_REST 0u
#define BGM_HOLD 255u

/* Integer Hz frequencies for MIDI notes 36 (C2) .. 95 (B6) */
static const uint16_t BGM_NOTE_HZ[60] = {
    /* C2..B2 */  65,  69,  73,  78,  82,  87,  93,  98, 104, 110, 117, 123,
    /* C3..B3 */ 131, 139, 147, 156, 165, 175, 185, 196, 208, 220, 233, 247,
    /* C4..B4 */ 262, 277, 294, 311, 330, 349, 370, 392, 415, 440, 466, 494,
    /* C5..B5 */ 523, 554, 587, 622, 659, 698, 740, 784, 831, 880, 932, 988,
    /* C6..B6 */1047,1109,1175,1245,1319,1397,1480,1568,1661,1760,1865,1976
};

/* MIDI note shorthand constants */
enum {
    N_C2=36, N_Cs2=37, N_D2=38, N_Eb2=39, N_E2=40, N_F2=41, N_Fs2=42, N_G2=43, N_Gs2=44, N_A2=45, N_Bb2=46, N_B2=47,
    N_C3=48, N_Cs3=49, N_D3=50, N_Eb3=51, N_E3=52, N_F3=53, N_Fs3=54, N_G3=55, N_Gs3=56, N_A3=57, N_Bb3=58, N_B3=59,
    N_C4=60, N_Cs4=61, N_D4=62, N_Eb4=63, N_E4=64, N_F4=65, N_Fs4=66, N_G4=67, N_Gs4=68, N_A4=69, N_Bb4=70, N_B4=71,
    N_C5=72, N_Cs5=73, N_D5=74, N_Eb5=75, N_E5=76, N_F5=77, N_Fs5=78, N_G5=79, N_Gs5=80, N_A5=81, N_Bb5=82, N_B5=83,
    N_C6=84, N_D6=86
};

typedef struct {
    uint8_t  length;
    uint16_t step_ms;
    const uint8_t *lead;
    const uint8_t *arp;
    const uint8_t *bass;
    const uint8_t *drum; /* 0=none, 1=soft brush/hat, 2=snare, 3=kick */
} BgmTrack;

/* Track 0: Windmill Hamlet — Warm 3/4 Pastoral Waltz (48 eighth-note steps = 8 measures) */
static const uint8_t HAMLET_LEAD[48] = {
    N_G4, N_B4, N_D5, BGM_HOLD, N_E5, N_D5,
    N_B4, BGM_HOLD, N_G4, BGM_HOLD, N_A4, N_B4,
    N_C5, BGM_HOLD, N_E5, N_D5, N_C5, N_B4,
    N_A4, BGM_HOLD, BGM_HOLD, BGM_HOLD, N_B4, N_C5,
    N_D5, BGM_HOLD, N_G5, N_Fs5, N_E5, N_D5,
    N_B4, BGM_HOLD, N_E5, N_D5, N_C5, N_B4,
    N_A4, N_B4, N_C5, N_D5, N_B4, N_A4,
    N_G4, BGM_HOLD, BGM_HOLD, BGM_HOLD, BGM_REST, BGM_REST
};
static const uint8_t HAMLET_ARP[48] = {
    N_G3, N_B3, N_D4, N_G4, N_D4, N_B3,
    N_E3, N_G3, N_B3, N_E4, N_B3, N_G3,
    N_C4, N_E4, N_G4, N_E4, N_C4, N_G3,
    N_D3, N_Fs3, N_A3, N_D4, N_C4, N_A3,
    N_B3, N_D4, N_Fs4, N_D4, N_B3, N_Fs3,
    N_E3, N_G3, N_B3, N_E4, N_B3, N_G3,
    N_A3, N_C4, N_E4, N_D4, N_Fs4, N_C4,
    N_G3, N_B3, N_D4, N_G4, N_D4, N_B3
};
static const uint8_t HAMLET_BASS[48] = {
    N_G2, BGM_HOLD, N_D3, BGM_REST, N_D3, BGM_REST,
    N_E2, BGM_HOLD, N_B2, BGM_REST, N_B2, BGM_REST,
    N_C3, BGM_HOLD, N_G3, BGM_REST, N_G3, BGM_REST,
    N_D2, BGM_HOLD, N_A2, BGM_REST, N_A2, BGM_REST,
    N_B2, BGM_HOLD, N_Fs3, BGM_REST, N_Fs3, BGM_REST,
    N_E2, BGM_HOLD, N_B2, BGM_REST, N_B2, BGM_REST,
    N_A2, BGM_HOLD, N_E3, N_D2, BGM_HOLD, N_A2,
    N_G2, BGM_HOLD, N_D3, N_G2, BGM_HOLD, BGM_REST
};
static const uint8_t HAMLET_DRUM[48] = {
    3, 0, 1, 0, 1, 0,  3, 0, 1, 0, 1, 0,
    3, 0, 1, 0, 1, 0,  3, 0, 1, 0, 1, 0,
    3, 0, 1, 0, 1, 0,  3, 0, 1, 0, 1, 0,
    3, 0, 1, 3, 0, 1,  3, 0, 1, 0, 0, 0
};

/* Track 1: Whispering Meadow Battle — Heroic 4/4 JRPG Battle (64 16th-note/8th steps) */
static const uint8_t BATTLE_LEAD[64] = {
    N_A4, BGM_HOLD, N_C5, N_E5, N_A5, BGM_HOLD, N_G5, N_E5,
    N_D5, N_E5, N_F5, N_E5, N_D5, N_C5, N_B4, BGM_HOLD,
    N_C5, BGM_HOLD, N_E5, N_G5, N_C6, BGM_HOLD, N_B5, N_G5,
    N_A5, N_G5, N_E5, N_D5, N_E5, BGM_HOLD, BGM_REST, N_E5,
    N_F5, BGM_HOLD, N_E5, N_D5, N_C5, BGM_HOLD, N_D5, N_E5,
    N_G5, BGM_HOLD, N_F5, N_E5, N_D5, BGM_HOLD, N_C5, N_B4,
    N_A4, N_C5, N_E5, N_A5, N_Gs5, N_E5, N_B4, N_Gs5,
    N_A5, BGM_HOLD, N_E5, N_C5, N_A4, BGM_HOLD, BGM_REST, BGM_REST
};
static const uint8_t BATTLE_ARP[64] = {
    N_A3, N_E4, N_C4, N_E4, N_A3, N_E4, N_C4, N_E4,
    N_G3, N_D4, N_B3, N_D4, N_G3, N_D4, N_B3, N_D4,
    N_C4, N_G4, N_E4, N_G4, N_C4, N_G4, N_E4, N_G4,
    N_E3, N_B3, N_Gs3, N_B3, N_E3, N_B3, N_E4, N_B3,
    N_F3, N_C4, N_A3, N_C4, N_C4, N_G4, N_E4, N_G4,
    N_G3, N_D4, N_B3, N_D4, N_D3, N_A3, N_F3, N_A3,
    N_A3, N_E4, N_C4, N_E4, N_E3, N_B3, N_Gs3, N_B3,
    N_A3, N_E4, N_C4, N_E4, N_A3, N_C4, N_E4, N_G4
};
static const uint8_t BATTLE_BASS[64] = {
    N_A2, N_A2, N_A3, N_A2, N_A2, N_A2, N_G2, N_A2,
    N_G2, N_G2, N_G3, N_G2, N_G2, N_G2, N_F2, N_G2,
    N_C3, N_C3, N_C4, N_C3, N_C3, N_C3, N_B2, N_C3,
    N_E2, N_E2, N_E3, N_E2, N_E2, N_Fs2, N_G2, N_Gs2,
    N_F2, N_F2, N_F3, N_F2, N_C3, N_C3, N_C4, N_C3,
    N_G2, N_G2, N_G3, N_G2, N_D2, N_D2, N_D3, N_D2,
    N_A2, N_A2, N_A3, N_A2, N_E2, N_E2, N_E3, N_E2,
    N_A2, N_A2, N_E2, N_G2, N_A2, BGM_HOLD, BGM_REST, N_E2
};
static const uint8_t BATTLE_DRUM[64] = {
    3, 1, 2, 1, 3, 3, 2, 1,  3, 1, 2, 1, 3, 1, 2, 2,
    3, 1, 2, 1, 3, 3, 2, 1,  3, 1, 2, 1, 3, 2, 2, 1,
    3, 1, 2, 1, 3, 3, 2, 1,  3, 1, 2, 1, 3, 1, 2, 1,
    3, 1, 2, 1, 3, 3, 2, 1,  3, 2, 3, 2, 3, 0, 2, 2
};

/* Track 2: Briar Warden Boss — Dramatic 4/4 D-Minor Boss Theme */
static const uint8_t BOSS_LEAD[64] = {
    N_D5, BGM_HOLD, N_Eb5, N_D5, N_C5, N_Bb4, N_A4, BGM_HOLD,
    N_D5, N_F5, N_A5, BGM_HOLD, N_G5, N_F5, N_E5, BGM_HOLD,
    N_F5, BGM_HOLD, N_G5, N_F5, N_E5, N_D5, N_Cs5, BGM_HOLD,
    N_A4, N_Cs5, N_E5, N_G5, N_F5, N_E5, N_D5, BGM_HOLD,
    N_Bb5, BGM_HOLD, N_A5, N_G5, N_F5, BGM_HOLD, N_G5, N_A5,
    N_G5, BGM_HOLD, N_F5, N_E5, N_D5, BGM_HOLD, N_E5, N_F5,
    N_E5, N_F5, N_G5, N_A5, N_Bb5, N_A5, N_G5, N_E5,
    N_A5, BGM_HOLD, BGM_HOLD, N_G5, N_F5, N_E5, N_D5, BGM_HOLD
};
static const uint8_t BOSS_ARP[64] = {
    N_D4, N_A3, N_F4, N_A3, N_D4, N_A3, N_Eb4, N_A3,
    N_D4, N_A3, N_F4, N_A3, N_C4, N_G3, N_E4, N_G3,
    N_Bb3, N_F3, N_D4, N_F3, N_A3, N_E3, N_Cs4, N_E3,
    N_A3, N_E3, N_Cs4, N_E3, N_D4, N_A3, N_F4, N_A3,
    N_Bb3, N_F4, N_D4, N_F4, N_F3, N_C4, N_A3, N_C4,
    N_G3, N_D4, N_Bb3, N_D4, N_D4, N_A3, N_F4, N_A3,
    N_C4, N_G4, N_E4, N_G4, N_A3, N_E4, N_Cs4, N_E4,
    N_A3, N_Cs4, N_E4, N_G4, N_F4, N_E4, N_D4, N_A3
};
static const uint8_t BOSS_BASS[64] = {
    N_D2, N_D2, N_D3, N_D2, N_Eb2, N_D2, N_C2, N_D2,
    N_D2, N_D2, N_D3, N_D2, N_C2, N_C2, N_C3, N_C2,
    N_Bb2, N_Bb2, N_Bb2, N_A2, N_A2, N_A2, N_A3, N_A2,
    N_A2, N_G2, N_F2, N_E2, N_D2, N_D2, N_A2, N_D2,
    N_Bb2, N_Bb2, N_Bb2, N_Bb2, N_F2, N_F2, N_F3, N_F2,
    N_G2, N_G2, N_G3, N_G2, N_D2, N_D2, N_D3, N_D2,
    N_C3, N_C3, N_C3, N_C3, N_A2, N_A2, N_A3, N_A2,
    N_A2, N_A2, N_A2, N_G2, N_F2, N_E2, N_D2, N_A2
};
static const uint8_t BOSS_DRUM[64] = {
    3, 3, 2, 1, 3, 1, 2, 3,  3, 3, 2, 1, 3, 2, 2, 2,
    3, 3, 2, 1, 3, 1, 2, 3,  3, 1, 2, 1, 3, 2, 3, 2,
    3, 3, 2, 1, 3, 1, 2, 3,  3, 3, 2, 1, 3, 2, 2, 1,
    3, 1, 2, 1, 3, 3, 2, 2,  3, 2, 3, 2, 2, 2, 3, 2
};

/* Track 3: Victory Fanfare — Bright C Major Celebration */
static const uint8_t VICTORY_LEAD[32] = {
    N_C5, N_C5, N_C5, BGM_HOLD, N_C5, BGM_HOLD, N_G4, N_A4,
    N_B4, BGM_HOLD, N_C5, BGM_HOLD, N_D5, N_E5, N_G5, BGM_HOLD,
    N_E5, N_C5, N_D5, N_E5, N_F5, BGM_HOLD, N_E5, N_D5,
    N_C5, BGM_HOLD, N_E5, N_G5, N_C6, BGM_HOLD, BGM_HOLD, BGM_REST
};
static const uint8_t VICTORY_ARP[32] = {
    N_C4, N_E4, N_G4, N_E4, N_C4, N_E4, N_G4, N_E4,
    N_G3, N_B3, N_D4, N_B3, N_G3, N_B3, N_D4, N_B3,
    N_A3, N_C4, N_E4, N_C4, N_F3, N_A3, N_C4, N_A3,
    N_G3, N_C4, N_E4, N_G4, N_C5, N_G4, N_E4, N_C4
};
static const uint8_t VICTORY_BASS[32] = {
    N_C3, BGM_REST, N_G2, BGM_REST, N_C3, BGM_REST, N_G2, BGM_REST,
    N_G2, BGM_REST, N_D3, BGM_REST, N_G2, BGM_REST, N_B2, BGM_REST,
    N_A2, BGM_REST, N_E3, BGM_REST, N_F2, BGM_REST, N_C3, BGM_REST,
    N_G2, BGM_REST, N_G2, BGM_REST, N_C3, BGM_HOLD, N_G2, N_C3
};
static const uint8_t VICTORY_DRUM[32] = {
    3, 2, 2, 1, 3, 1, 2, 1,  3, 1, 2, 1, 3, 2, 2, 1,
    3, 1, 2, 1, 3, 1, 2, 1,  3, 1, 2, 2, 3, 1, 2, 1
};

/* Track 1: Alderbrook Overture — "Steam & Pine" (96 steps, 6/8 Waltz, C Major -> Am -> F -> G) */
static const uint8_t ALDER_LEAD[96] = {
    /* Section A: Mountain Dusk Waltz */
    N_E4, BGM_HOLD, N_G4, N_C5, BGM_HOLD, N_B4,
    N_A4, BGM_HOLD, N_G4, N_E4, BGM_HOLD, BGM_REST,
    N_F4, BGM_HOLD, N_A4, N_G4, BGM_HOLD, N_F4,
    N_E4, BGM_HOLD, N_D4, N_C4, BGM_HOLD, BGM_REST,
    N_E4, BGM_HOLD, N_G4, N_C5, BGM_HOLD, N_D5,
    N_E5, BGM_HOLD, N_D5, N_C5, BGM_HOLD, N_A4,
    N_G4, BGM_HOLD, N_A4, N_B4, BGM_HOLD, N_D5,
    N_C5, BGM_HOLD, BGM_HOLD, BGM_HOLD, BGM_REST, BGM_REST,
    /* Section B: Distant Steam Whistle & Warm Hearth Swell */
    N_A4, BGM_HOLD, N_C5, N_E5, BGM_HOLD, N_D5,
    N_C5, BGM_HOLD, N_B4, N_A4, BGM_HOLD, N_G4,
    N_F4, BGM_HOLD, N_A4, N_C5, BGM_HOLD, N_B4,
    N_A4, BGM_HOLD, N_G4, N_E4, BGM_HOLD, BGM_REST,
    N_D5, BGM_HOLD, N_E5, N_F5, BGM_HOLD, N_E5,
    N_D5, BGM_HOLD, N_C5, N_B4, BGM_HOLD, N_A4,
    N_G4, BGM_HOLD, N_B4, N_D5, BGM_HOLD, N_B4,
    N_C5, BGM_HOLD, BGM_HOLD, BGM_HOLD, BGM_REST, BGM_REST
};
static const uint8_t ALDER_ARP[96] = {
    N_C4, N_E4, N_G4, N_E4, N_G4, N_C5,  N_A3, N_C4, N_E4, N_C4, N_E4, N_A4,
    N_F3, N_A3, N_C4, N_A3, N_C4, N_F4,  N_G3, N_B3, N_D4, N_G3, N_C4, N_E4,
    N_C4, N_E4, N_G4, N_E4, N_G4, N_C5,  N_A3, N_C4, N_E4, N_F3, N_A3, N_C4,
    N_G3, N_B3, N_D4, N_G3, N_B3, N_F4,  N_C4, N_E4, N_G4, N_E4, N_C4, N_G3,
    N_A3, N_C4, N_E4, N_A4, N_E4, N_C4,  N_E3, N_G3, N_B3, N_E4, N_B3, N_G3,
    N_F3, N_A3, N_C4, N_F4, N_C4, N_A3,  N_C4, N_E4, N_G4, N_E4, N_C4, N_G3,
    N_D3, N_F3, N_A3, N_D4, N_A3, N_F3,  N_F3, N_A3, N_C4, N_A3, N_F3, N_C4,
    N_G3, N_B3, N_D4, N_G4, N_D4, N_B3,  N_C4, N_E4, N_G4, N_C5, N_G4, N_E4
};
static const uint8_t ALDER_BASS[96] = {
    N_C3, BGM_HOLD, N_G2, BGM_REST, N_G2, BGM_REST,  N_A2, BGM_HOLD, N_E3, BGM_REST, N_E3, BGM_REST,
    N_F2, BGM_HOLD, N_C3, BGM_REST, N_C3, BGM_REST,  N_G2, BGM_HOLD, N_D3, N_C3, BGM_HOLD, BGM_REST,
    N_C3, BGM_HOLD, N_G2, BGM_REST, N_G2, BGM_REST,  N_A2, BGM_HOLD, N_E3, N_F2, BGM_HOLD, N_C3,
    N_G2, BGM_HOLD, N_D3, BGM_REST, N_G2, BGM_REST,  N_C3, BGM_HOLD, N_G2, N_C3, BGM_HOLD, BGM_REST,
    N_A2, BGM_HOLD, N_E3, BGM_REST, N_E3, BGM_REST,  N_E2, BGM_HOLD, N_B2, BGM_REST, N_B2, BGM_REST,
    N_F2, BGM_HOLD, N_C3, BGM_REST, N_C3, BGM_REST,  N_C3, BGM_HOLD, N_G2, BGM_REST, N_G2, BGM_REST,
    N_D2, BGM_HOLD, N_A2, BGM_REST, N_A2, BGM_REST,  N_F2, BGM_HOLD, N_C3, BGM_REST, N_C3, BGM_REST,
    N_G2, BGM_HOLD, N_D3, BGM_REST, N_G2, BGM_REST,  N_C3, BGM_HOLD, N_G2, N_C3, BGM_HOLD, BGM_REST
};
static const uint8_t ALDER_DRUM[96] = {
    3, 0, 1, 0, 1, 0,  3, 0, 1, 0, 1, 0,  3, 0, 1, 0, 1, 0,  3, 0, 1, 0, 0, 0,
    3, 0, 1, 0, 1, 0,  3, 0, 1, 3, 0, 1,  3, 0, 1, 0, 1, 0,  3, 0, 1, 0, 0, 0,
    3, 0, 1, 0, 1, 0,  3, 0, 1, 0, 1, 0,  3, 0, 1, 0, 1, 0,  3, 0, 1, 0, 1, 0,
    3, 0, 1, 0, 1, 0,  3, 0, 1, 0, 1, 0,  3, 0, 1, 0, 1, 0,  3, 0, 0, 0, 0, 0
};

/* Track 2: Whiskerburgh — Jaunty Mouse Market Jig (32 steps, F Major) */
static const uint8_t WHISK_LEAD[32] = {
    N_F4, N_A4, N_C5, N_A4, N_D5, N_C5, N_Bb4, N_A4,
    N_G4, N_Bb4, N_D5, N_C5, N_A4, BGM_HOLD, N_F4, BGM_REST,
    N_C5, N_D5, N_F5, N_E5, N_D5, N_C5, N_Bb4, N_G4,
    N_A4, N_C5, N_Bb4, N_G4, N_F4, BGM_HOLD, BGM_REST, BGM_REST
};
static const uint8_t WHISK_ARP[32] = {
    N_F3, N_A3, N_C4, N_A3, N_Bb3, N_D4, N_F4, N_D4,
    N_C4, N_E4, N_G4, N_E4, N_F3, N_A3, N_C4, N_A3,
    N_A3, N_C4, N_F4, N_C4, N_Bb3, N_D4, N_G4, N_D4,
    N_C4, N_E4, N_G4, N_E4, N_F3, N_A3, N_C4, N_F4
};
static const uint8_t WHISK_BASS[32] = {
    N_F2, N_C3, N_F2, N_C3, N_Bb2, N_F3, N_Bb2, N_F2,
    N_C3, N_G2, N_C3, N_G2, N_F2, N_C3, N_F2, BGM_REST,
    N_F2, N_C3, N_A2, N_C3, N_Bb2, N_F3, N_G2, N_D3,
    N_C3, N_G2, N_C3, N_G2, N_F2, BGM_HOLD, BGM_REST, BGM_REST
};
static const uint8_t WHISK_DRUM[32] = {
    3, 1, 2, 1, 3, 1, 2, 1,  3, 1, 2, 1, 3, 1, 2, 0,
    3, 1, 2, 1, 3, 1, 2, 1,  3, 1, 2, 1, 3, 2, 1, 0
};

/* Track 3: Sunken Sewers — Mysterious Eerie Minor Pluck (32 steps, E Minor) */
static const uint8_t SEWER_LEAD[32] = {
    N_E4, BGM_REST, N_G4, BGM_REST, N_Fs4, N_E4, N_B3, BGM_HOLD,
    N_C4, BGM_REST, N_B3, BGM_REST, N_A3, BGM_HOLD, BGM_REST, BGM_REST,
    N_E4, N_Fs4, N_G4, BGM_REST, N_A4, N_G4, N_Fs4, BGM_HOLD,
    N_D4, BGM_REST, N_Fs4, N_E4, N_E4, BGM_HOLD, BGM_REST, BGM_REST
};
static const uint8_t SEWER_ARP[32] = {
    N_E3, N_B3, N_G3, N_B3, N_E3, N_B3, N_Fs3, N_B3,
    N_C3, N_G3, N_E3, N_G3, N_B2, N_Fs3, N_D3, N_Fs3,
    N_E3, N_B3, N_G3, N_B3, N_A2, N_E3, N_C3, N_E3,
    N_B2, N_Fs3, N_Eb3, N_Fs3, N_E3, N_B3, N_G3, BGM_REST
};
static const uint8_t SEWER_BASS[32] = {
    N_E2, BGM_REST, BGM_REST, N_E2, N_G2, BGM_REST, N_Fs2, BGM_REST,
    N_C2, BGM_REST, BGM_REST, N_C2, N_B2, BGM_REST, N_B2, BGM_REST,
    N_E2, BGM_REST, N_G2, BGM_REST, N_A2, BGM_REST, N_Fs2, BGM_REST,
    N_B2, BGM_REST, N_B2, BGM_REST, N_E2, BGM_HOLD, BGM_REST, BGM_REST
};
static const uint8_t SEWER_DRUM[32] = {
    3, 0, 0, 1, 0, 0, 2, 0,  3, 0, 0, 1, 0, 0, 1, 0,
    3, 0, 1, 0, 0, 0, 2, 0,  3, 0, 1, 0, 3, 0, 0, 0
};

/* Track 4: Boarhold Citadel — Brassy Iron March (32 steps, G Minor) */
static const uint8_t BOAR_LEAD[32] = {
    N_G4, BGM_HOLD, N_G4, N_A4, N_Bb4, BGM_HOLD, N_A4, N_G4,
    N_F4, BGM_HOLD, N_G4, N_A4, N_D4, BGM_HOLD, BGM_REST, N_D4,
    N_Bb4, BGM_HOLD, N_C5, N_D5, N_C5, N_Bb4, N_A4, N_G4,
    N_A4, BGM_HOLD, N_Fs4, N_A4, N_G4, BGM_HOLD, BGM_REST, BGM_REST
};
static const uint8_t BOAR_ARP[32] = {
    N_G3, N_Bb3, N_D4, N_Bb3, N_G3, N_Bb3, N_D4, N_Bb3,
    N_F3, N_A3, N_C4, N_A3, N_D3, N_Fs3, N_A3, N_Fs3,
    N_Eb3, N_G3, N_Bb3, N_G3, N_C3, N_Eb3, N_G3, N_Eb3,
    N_D3, N_Fs3, N_A3, N_Fs3, N_G3, N_Bb3, N_D4, N_G3
};
static const uint8_t BOAR_BASS[32] = {
    N_G2, N_G2, N_D2, N_G2, N_G2, N_G2, N_F2, N_G2,
    N_F2, N_F2, N_C2, N_F2, N_D2, N_D2, N_A2, N_D2,
    N_Eb2, N_Eb2, N_Bb2, N_Eb2, N_C2, N_C2, N_G2, N_C2,
    N_D2, N_D2, N_D2, N_D2, N_G2, BGM_HOLD, N_D2, N_G2
};
static const uint8_t BOAR_DRUM[32] = {
    3, 1, 2, 3, 3, 1, 2, 1,  3, 1, 2, 3, 3, 2, 2, 1,
    3, 1, 2, 3, 3, 1, 2, 1,  3, 2, 2, 2, 3, 1, 2, 2
};

/* Track 5: "Eclipse of Shadow Grandma" — 16-Bit Electric Rock Guitar Villain Anthem (64 steps, C Minor, 162ms) */
static const uint8_t SHADOW_LEAD[64] = {
    N_C5, BGM_HOLD, N_Eb5, N_D5, N_C5, BGM_HOLD, N_B4, N_G4,
    N_C5, BGM_HOLD, N_Eb5, N_F5, N_G5, BGM_HOLD, BGM_HOLD, BGM_REST,
    N_G5, BGM_HOLD, N_Fs5, N_F5, N_Eb5, BGM_HOLD, N_D5, N_C5,
    N_B4, BGM_HOLD, N_D5, N_F5, N_G5, BGM_HOLD, N_D5, N_B4,
    N_C6, BGM_HOLD, N_B5, N_G5, N_Gs5, BGM_HOLD, N_G5, N_Eb5,
    N_F5, BGM_HOLD, N_Eb5, N_D5, N_G5, BGM_HOLD, BGM_HOLD, BGM_REST,
    N_Gs5, BGM_HOLD, N_G5, N_F5, N_Eb5, N_D5, N_C5, N_B4,
    N_C5, BGM_HOLD, N_G4, N_B4, N_C5, BGM_HOLD, BGM_HOLD, BGM_REST
};
static const uint8_t SHADOW_ARP[64] = {
    N_C4, N_G4, N_Eb4, N_G4, N_C4, N_G4, N_B3, N_G4,
    N_Gs3, N_Eb4, N_C4, N_Eb4, N_G3, N_D4, N_B3, N_D4,
    N_C4, N_G4, N_Eb4, N_Fs4, N_F3, N_C4, N_Gs3, N_C4,
    N_G3, N_D4, N_B3, N_F4, N_G3, N_D4, N_B3, N_D4,
    N_C4, N_G4, N_Eb4, N_G4, N_Gs3, N_Eb4, N_C4, N_Eb4,
    N_F3, N_C4, N_Gs3, N_C4, N_G3, N_D4, N_B3, N_F4,
    N_Gs3, N_Eb4, N_F3, N_C4, N_G3, N_D4, N_B3, N_D4,
    N_C4, N_G4, N_Eb4, N_G4, N_C4, BGM_HOLD, BGM_REST, BGM_REST
};
static const uint8_t SHADOW_BASS[64] = {
    N_C2, N_C2, N_C3, N_C2, N_C2, N_C2, N_B2, N_G2,
    N_Gs2, N_Gs2, N_Eb2, N_Gs2, N_G2, N_G2, N_D2, N_G2,
    N_C2, N_C2, N_C3, N_C2, N_F2, N_F2, N_C3, N_F2,
    N_G2, N_G2, N_D2, N_F2, N_G2, N_G2, N_B2, N_G2,
    N_C2, N_C2, N_C3, N_C2, N_Gs2, N_Gs2, N_Eb2, N_Gs2,
    N_F2, N_F2, N_C3, N_F2, N_G2, N_G2, N_D2, N_G2,
    N_Gs2, N_Gs2, N_F2, N_F2, N_G2, N_G2, N_B2, N_G2,
    N_C2, N_C2, N_G2, N_B2, N_C2, BGM_HOLD, BGM_REST, BGM_REST
};
static const uint8_t SHADOW_DRUM[64] = {
    3, 1, 2, 1, 3, 3, 2, 1,  3, 1, 2, 1, 3, 2, 2, 1,
    3, 1, 2, 1, 3, 3, 2, 1,  3, 1, 2, 2, 3, 2, 3, 2,
    3, 3, 2, 1, 3, 1, 2, 3,  3, 3, 2, 1, 3, 2, 2, 1,
    3, 1, 2, 1, 3, 3, 2, 2,  3, 2, 3, 2, 3, 0, 0, 0
};

/* Track 9: "Beyond the Hollow Oak" — Heroic 90s Anime JRPG Opening Anthem (64 steps, D Major, 172ms) */
static const uint8_t WONDER_LEAD[64] = {
    N_D5, BGM_HOLD, N_Fs5, N_A5, N_B5, BGM_HOLD, N_A5, N_Fs5,
    N_E5, BGM_HOLD, N_D5, N_B4, N_A4, BGM_HOLD, N_B4, N_D5,
    N_G5, BGM_HOLD, N_Fs5, N_E5, N_Fs5, BGM_HOLD, N_A5, BGM_HOLD,
    N_G5, N_Fs5, N_E5, N_D5, N_E5, BGM_HOLD, N_Fs5, N_G5,
    N_A5, BGM_HOLD, BGM_HOLD, N_Fs5, N_B5, BGM_HOLD, N_A5, N_G5,
    N_A5, BGM_HOLD, N_Fs5, N_E5, N_D5, BGM_HOLD, N_B4, N_D5,
    N_G5, BGM_HOLD, N_A5, N_B5, N_A5, BGM_HOLD, N_G5, N_Fs5,
    N_E5, BGM_HOLD, N_Fs5, N_E5, N_D5, BGM_HOLD, BGM_HOLD, BGM_REST
};
static const uint8_t WONDER_ARP[64] = {
    N_D4, N_Fs4, N_A4, N_D5, N_A3, N_Cs4, N_E4, N_A4,
    N_B3, N_D4, N_Fs4, N_B4, N_Fs3, N_A3, N_Cs4, N_Fs4,
    N_G3, N_B3, N_D4, N_G4, N_D4, N_Fs4, N_A4, N_D5,
    N_E3, N_G3, N_B3, N_E4, N_A3, N_Cs4, N_E4, N_G4,
    N_D4, N_Fs4, N_A4, N_D5, N_G3, N_B3, N_D4, N_G4,
    N_A3, N_Cs4, N_E4, N_A4, N_B3, N_D4, N_Fs4, N_B4,
    N_G3, N_B3, N_D4, N_G4, N_A3, N_Cs4, N_E4, N_A4,
    N_A3, N_Cs4, N_E4, N_G4, N_D4, N_Fs4, N_A4, N_D5
};
static const uint8_t WONDER_BASS[64] = {
    N_D2, BGM_HOLD, N_D3, N_A2, N_Cs2, BGM_HOLD, N_A2, N_Cs3,
    N_B2, BGM_HOLD, N_Fs2, N_B2, N_Fs2, BGM_HOLD, N_Cs3, N_Fs2,
    N_G2, BGM_HOLD, N_G3, N_D2, N_Fs2, BGM_HOLD, N_D3, N_Fs2,
    N_E2, BGM_HOLD, N_B2, N_G2, N_A2, BGM_HOLD, N_E2, N_A2,
    N_D2, BGM_HOLD, N_D3, N_A2, N_G2, BGM_HOLD, N_G3, N_D2,
    N_A2, BGM_HOLD, N_E2, N_A2, N_B2, BGM_HOLD, N_Fs2, N_B2,
    N_G2, BGM_HOLD, N_D2, N_G2, N_A2, BGM_HOLD, N_E2, N_A2,
    N_A2, N_G2, N_Fs2, N_E2, N_D2, BGM_HOLD, N_A2, BGM_REST
};
static const uint8_t WONDER_DRUM[64] = {
    3, 1, 2, 1, 3, 1, 2, 1,  3, 1, 2, 1, 3, 1, 2, 1,
    3, 1, 2, 1, 3, 3, 2, 1,  3, 1, 2, 1, 3, 2, 2, 1,
    3, 1, 2, 1, 3, 3, 2, 1,  3, 1, 2, 1, 3, 1, 2, 1,
    3, 1, 2, 1, 3, 3, 2, 1,  3, 1, 2, 2, 3, 0, 1, 0
};

/* Track 10: "Lantern Lullaby" — Grandma's Comfort & Pip's Window (64 steps, F Major) */
static const uint8_t LULLABY_LEAD[64] = {
    N_A4, BGM_HOLD, N_C5, BGM_HOLD, N_D5, BGM_HOLD, N_C5, N_A4,
    N_G4, BGM_HOLD, N_A4, BGM_HOLD, N_F4, BGM_HOLD, BGM_REST, BGM_REST,
    N_Bb4, BGM_HOLD, N_D5, BGM_HOLD, N_C5, BGM_HOLD, N_A4, N_G4,
    N_A4, BGM_HOLD, BGM_HOLD, BGM_HOLD, BGM_REST, BGM_REST, N_G4, N_A4,
    N_C5, BGM_HOLD, N_F5, BGM_HOLD, N_E5, BGM_HOLD, N_D5, N_C5,
    N_D5, BGM_HOLD, N_C5, N_A4, N_G4, BGM_HOLD, BGM_REST, N_G4,
    N_A4, BGM_HOLD, N_Bb4, N_A4, N_G4, BGM_HOLD, N_E4, N_G4,
    N_F4, BGM_HOLD, BGM_HOLD, BGM_HOLD, BGM_REST, BGM_REST, BGM_REST, BGM_REST
};
static const uint8_t LULLABY_ARP[64] = {
    N_F3, N_A3, N_C4, N_F4, N_Bb3, N_D4, N_F4, N_D4,
    N_C4, N_E4, N_G4, N_E4, N_F3, N_A3, N_C4, N_A3,
    N_Bb3, N_D4, N_F4, N_D4, N_A3, N_C4, N_F4, N_C4,
    N_D3, N_F3, N_A3, N_D4, N_C4, N_E4, N_G4, N_C4,
    N_F3, N_A3, N_C4, N_F4, N_C4, N_E4, N_G4, N_E4,
    N_Bb3, N_D4, N_F4, N_D4, N_C4, N_E4, N_G4, N_E4,
    N_D3, N_F3, N_A3, N_D4, N_C4, N_E4, N_G4, N_Bb4,
    N_F3, N_A3, N_C4, N_F4, N_C4, N_A3, N_F3, BGM_REST
};
static const uint8_t LULLABY_BASS[64] = {
    N_F2, BGM_HOLD, BGM_HOLD, BGM_HOLD, N_Bb2, BGM_HOLD, BGM_HOLD, BGM_HOLD,
    N_C3, BGM_HOLD, BGM_HOLD, BGM_HOLD, N_F2, BGM_HOLD, BGM_HOLD, BGM_HOLD,
    N_Bb2, BGM_HOLD, BGM_HOLD, BGM_HOLD, N_A2, BGM_HOLD, BGM_HOLD, BGM_HOLD,
    N_D2, BGM_HOLD, BGM_HOLD, BGM_HOLD, N_C3, BGM_HOLD, BGM_HOLD, BGM_HOLD,
    N_F2, BGM_HOLD, BGM_HOLD, BGM_HOLD, N_C3, BGM_HOLD, BGM_HOLD, BGM_HOLD,
    N_Bb2, BGM_HOLD, BGM_HOLD, BGM_HOLD, N_C3, BGM_HOLD, BGM_HOLD, BGM_HOLD,
    N_D2, BGM_HOLD, BGM_HOLD, BGM_HOLD, N_C3, BGM_HOLD, BGM_HOLD, BGM_HOLD,
    N_F2, BGM_HOLD, BGM_HOLD, BGM_HOLD, BGM_REST, BGM_REST, BGM_REST, BGM_REST
};
static const uint8_t LULLABY_DRUM[64] = {
    0, 0, 1, 0, 0, 0, 0, 0,  0, 0, 1, 0, 0, 0, 0, 0,
    0, 0, 1, 0, 0, 0, 0, 0,  0, 0, 1, 0, 0, 0, 0, 0,
    3, 0, 1, 0, 0, 0, 1, 0,  3, 0, 1, 0, 0, 0, 1, 0,
    3, 0, 1, 0, 0, 0, 1, 0,  0, 0, 0, 0, 0, 0, 0, 0
};

/* 11: BGM_DESERT — Sands of Babana (D Phrygian caravan sway, 32 steps) */
static const uint8_t DESERT_LEAD[32] = {
    N_D4, N_E4, N_F4, BGM_HOLD, N_A4, N_G4, N_F4, N_E4,
    N_D4, BGM_HOLD, N_C4, N_D4, N_E4, BGM_HOLD, BGM_REST, N_E4,
    N_F4, N_G4, N_A4, BGM_HOLD, N_Bb4, N_A4, N_G4, N_F4,
    N_E4, N_F4, N_E4, N_D4, N_D4, BGM_HOLD, BGM_REST, BGM_REST
};
static const uint8_t DESERT_ARP[32] = {
    N_D3, N_A3, N_F3, N_A3, N_D3, N_A3, N_F3, N_A3,
    N_D3, N_A3, N_E3, N_A3, N_C4, N_A3, N_E3, N_A3,
    N_F3, N_C4, N_A3, N_C4, N_Bb3, N_F4, N_D4, N_F4,
    N_A3, N_E4, N_C4, N_E4, N_D3, N_A3, N_F3, N_A3
};
static const uint8_t DESERT_BASS[32] = {
    N_D2, BGM_HOLD, N_A2, BGM_REST, N_D2, BGM_HOLD, N_A2, BGM_REST,
    N_D2, BGM_HOLD, N_A2, BGM_REST, N_C3, BGM_HOLD, N_A2, BGM_REST,
    N_F2, BGM_HOLD, N_C3, BGM_REST, N_Bb2, BGM_HOLD, N_F2, BGM_REST,
    N_A2, BGM_HOLD, N_E2, BGM_REST, N_D2, BGM_HOLD, N_A2, BGM_REST
};
static const uint8_t DESERT_DRUM[32] = {
    3, 0, 1, 2, 3, 0, 1, 0,  3, 0, 1, 2, 3, 1, 2, 1,
    3, 0, 1, 2, 3, 0, 1, 0,  3, 1, 2, 1, 3, 0, 1, 0
};

/* 12: BGM_PARADISE — Suncrest Coral Reefs (breezy C major island calypso, 32 steps) */
static const uint8_t PARADISE_LEAD[32] = {
    N_E4, N_G4, N_C5, BGM_HOLD, N_B4, N_A4, N_G4, BGM_REST,
    N_F4, N_A4, N_D5, BGM_HOLD, N_C5, N_B4, N_A4, N_G4,
    N_E4, N_G4, N_C5, N_D5, N_E5, BGM_HOLD, N_D5, N_C5,
    N_A4, N_B4, N_C5, BGM_HOLD, N_G4, BGM_HOLD, BGM_REST, BGM_REST
};
static const uint8_t PARADISE_ARP[32] = {
    N_C4, N_E4, N_G4, N_E4, N_C4, N_E4, N_G4, N_E4,
    N_F3, N_A3, N_C4, N_A3, N_G3, N_B3, N_D4, N_B3,
    N_C4, N_E4, N_G4, N_E4, N_A3, N_C4, N_E4, N_C4,
    N_F3, N_A3, N_G3, N_B3, N_C4, N_E4, N_G4, N_E4
};
static const uint8_t PARADISE_BASS[32] = {
    N_C3, BGM_REST, N_G2, BGM_HOLD, N_C3, BGM_REST, N_G2, BGM_HOLD,
    N_F2, BGM_REST, N_C3, BGM_HOLD, N_G2, BGM_REST, N_D3, BGM_HOLD,
    N_C3, BGM_REST, N_G2, BGM_HOLD, N_A2, BGM_REST, N_E3, BGM_HOLD,
    N_F2, BGM_REST, N_G2, BGM_HOLD, N_C3, BGM_HOLD, BGM_REST, BGM_REST
};
static const uint8_t PARADISE_DRUM[32] = {
    3, 0, 1, 0, 2, 0, 1, 1,  3, 0, 1, 0, 2, 0, 1, 0,
    3, 0, 1, 0, 2, 0, 1, 1,  3, 0, 2, 1, 3, 0, 1, 0
};

/* 13: BGM_FROST — Frostmere North (festive sparkling winter chimes, 32 steps) */
static const uint8_t FROST_LEAD[32] = {
    N_G4, BGM_HOLD, N_C5, N_B4, N_A4, BGM_HOLD, N_G4, BGM_REST,
    N_F4, N_G4, N_A4, N_C5, N_B4, BGM_HOLD, N_G4, BGM_REST,
    N_E5, BGM_HOLD, N_D5, N_C5, N_A4, BGM_HOLD, N_F4, N_A4,
    N_G4, N_C5, N_B4, N_D5, N_C5, BGM_HOLD, BGM_REST, BGM_REST
};
static const uint8_t FROST_ARP[32] = {
    N_C4, N_G4, N_E4, N_G4, N_A3, N_E4, N_C4, N_E4,
    N_F3, N_C4, N_A3, N_C4, N_G3, N_D4, N_B3, N_D4,
    N_C4, N_G4, N_E4, N_G4, N_F3, N_C4, N_A3, N_C4,
    N_G3, N_D4, N_G3, N_B3, N_C4, N_E4, N_G4, N_C5
};
static const uint8_t FROST_BASS[32] = {
    N_C3, BGM_HOLD, BGM_HOLD, BGM_REST, N_A2, BGM_HOLD, BGM_HOLD, BGM_REST,
    N_F2, BGM_HOLD, BGM_HOLD, BGM_REST, N_G2, BGM_HOLD, BGM_HOLD, BGM_REST,
    N_C3, BGM_HOLD, BGM_HOLD, BGM_REST, N_F2, BGM_HOLD, BGM_HOLD, BGM_REST,
    N_G2, BGM_HOLD, N_G2, BGM_HOLD, N_C3, BGM_HOLD, BGM_REST, BGM_REST
};
static const uint8_t FROST_DRUM[32] = {
    0, 0, 1, 0, 0, 0, 1, 0,  0, 0, 1, 0, 0, 0, 1, 0,
    3, 0, 1, 0, 0, 0, 1, 0,  3, 0, 1, 0, 1, 0, 0, 0
};

/* 14: BGM_JUNGLE — Canopy Wilds (bouncy pentatonic rainforest groove, 32 steps) */
static const uint8_t JUNGLE_LEAD[32] = {
    N_A4, N_C5, N_D5, BGM_REST, N_E5, N_D5, N_C5, N_A4,
    N_G4, N_A4, N_C5, BGM_HOLD, N_A4, BGM_REST, N_G4, N_E4,
    N_A4, N_C5, N_D5, N_E5, N_G5, BGM_HOLD, N_E5, N_D5,
    N_C5, N_D5, N_C5, N_A4, N_A4, BGM_HOLD, BGM_REST, BGM_REST
};
static const uint8_t JUNGLE_ARP[32] = {
    N_A3, N_E4, N_C4, N_E4, N_D4, N_A3, N_C4, N_E4,
    N_G3, N_D4, N_B3, N_D4, N_A3, N_E4, N_C4, N_A3,
    N_A3, N_E4, N_C4, N_E4, N_C4, N_G4, N_E4, N_G4,
    N_G3, N_D4, N_E3, N_B3, N_A3, N_C4, N_E4, N_A3
};
static const uint8_t JUNGLE_BASS[32] = {
    N_A2, BGM_REST, N_E2, N_A2, N_D2, BGM_REST, N_A2, N_D2,
    N_G2, BGM_REST, N_D2, N_G2, N_A2, BGM_REST, N_E2, N_G2,
    N_A2, BGM_REST, N_E2, N_A2, N_C3, BGM_REST, N_G2, N_C3,
    N_G2, BGM_REST, N_E2, N_G2, N_A2, BGM_HOLD, BGM_REST, BGM_REST
};
static const uint8_t JUNGLE_DRUM[32] = {
    3, 1, 2, 1, 3, 2, 1, 1,  3, 1, 2, 3, 3, 1, 2, 1,
    3, 1, 2, 1, 3, 2, 1, 1,  3, 2, 2, 1, 3, 1, 2, 0
};

/* 15: BGM_VOLCANO — Cinderpeak Caldera (heavy volcanic march, 32 steps) */
static const uint8_t VOLCANO_LEAD[32] = {
    N_D4, BGM_HOLD, N_F4, N_E4, N_D4, BGM_HOLD, N_A3, BGM_REST,
    N_Bb3, BGM_HOLD, N_C4, N_D4, N_E4, BGM_HOLD, BGM_REST, BGM_REST,
    N_F4, BGM_HOLD, N_G4, N_F4, N_E4, BGM_HOLD, N_D4, N_C4,
    N_D4, N_E4, N_F4, N_E4, N_D4, BGM_HOLD, BGM_REST, BGM_REST
};
static const uint8_t VOLCANO_ARP[32] = {
    N_D3, N_A3, N_D3, N_A3, N_D3, N_F3, N_A3, N_F3,
    N_Bb2, N_F3, N_Bb2, N_F3, N_A2, N_E3, N_A2, N_E3,
    N_D3, N_A3, N_F3, N_A3, N_C3, N_G3, N_E3, N_G3,
    N_Bb2, N_F3, N_A2, N_E3, N_D3, N_A3, N_D3, BGM_REST
};
static const uint8_t VOLCANO_BASS[32] = {
    N_D2, N_D2, N_A2, N_D2, N_D2, N_D2, N_F2, N_D2,
    N_Bb2, N_Bb2, N_F2, N_Bb2, N_A2, N_A2, N_E2, N_A2,
    N_D2, N_D2, N_F2, N_D2, N_C3, N_C3, N_G2, N_C3,
    N_Bb2, N_Bb2, N_A2, N_A2, N_D2, BGM_HOLD, N_A2, N_D2
};
static const uint8_t VOLCANO_DRUM[32] = {
    3, 0, 2, 3, 3, 0, 2, 1,  3, 0, 2, 3, 3, 2, 2, 1,
    3, 0, 2, 3, 3, 0, 2, 1,  3, 2, 3, 2, 3, 0, 2, 2
};

/* 16: BGM_TECH — Aetheris Citadel (crystalline sci-fi synth pulse, 32 steps) */
static const uint8_t TECH_LEAD[32] = {
    N_E5, BGM_REST, N_B4, N_E5, N_G5, BGM_HOLD, N_F5, N_E5,
    N_D5, BGM_REST, N_A4, N_D5, N_E5, BGM_HOLD, BGM_REST, BGM_REST,
    N_C5, N_E5, N_G5, N_A5, N_G5, BGM_HOLD, N_E5, N_D5,
    N_E5, N_G5, N_F5, N_D5, N_E5, BGM_HOLD, BGM_REST, BGM_REST
};
static const uint8_t TECH_ARP[32] = {
    N_E4, N_B4, N_E4, N_G4, N_E4, N_B4, N_G4, N_B4,
    N_D4, N_A4, N_D4, N_F4, N_E4, N_B4, N_G4, N_B4,
    N_C4, N_G4, N_E4, N_G4, N_D4, N_A4, N_F4, N_A4,
    N_E4, N_B4, N_D4, N_A4, N_E4, N_G4, N_B4, N_E5
};
static const uint8_t TECH_BASS[32] = {
    N_E2, N_E3, N_E2, N_E3, N_E2, N_E3, N_G2, N_E2,
    N_D2, N_D3, N_D2, N_D3, N_E2, N_E3, N_B2, N_E2,
    N_C3, N_C3, N_G2, N_C3, N_D2, N_D3, N_A2, N_D2,
    N_E2, N_E3, N_D2, N_D3, N_E2, BGM_HOLD, N_B2, N_E2
};
static const uint8_t TECH_DRUM[32] = {
    3, 1, 1, 2, 3, 1, 1, 2,  3, 1, 1, 2, 3, 1, 2, 1,
    3, 1, 1, 2, 3, 1, 1, 2,  3, 1, 2, 1, 3, 1, 2, 1
};

/* 17: BGM_HEARTLAND — "Meadows of Evertale" Pastoral Overworld Theme (C Major, 64 steps, 225ms) */
static const uint8_t HEARTLAND_LEAD[64] = {
    N_E5, BGM_HOLD, N_G5, N_A5, N_G5, BGM_HOLD, N_E5, N_D5,
    N_D5, BGM_HOLD, N_B4, N_G4, N_A4, BGM_HOLD, N_B4, BGM_HOLD,
    N_C5, BGM_HOLD, N_E5, N_G5, N_E5, BGM_HOLD, N_C5, N_B4,
    N_A4, BGM_HOLD, N_C5, N_D5, N_D5, BGM_HOLD, BGM_HOLD, BGM_REST,

    N_F5, BGM_HOLD, N_E5, N_D5, N_C5, BGM_HOLD, N_A4, N_C5,
    N_B4, BGM_HOLD, N_D5, N_E5, N_C5, BGM_HOLD, N_A4, BGM_HOLD,
    N_D5, BGM_HOLD, N_E5, N_F5, N_E5, BGM_HOLD, N_D5, N_B4,
    N_C5, BGM_HOLD, BGM_HOLD, BGM_HOLD, N_G4, BGM_HOLD, BGM_REST, BGM_REST
};
static const uint8_t HEARTLAND_ARP[64] = {
    N_C4, N_E4, N_G4, N_C5, N_G4, N_E4, N_C4, N_G4,
    N_B3, N_D4, N_G4, N_B4, N_G4, N_D4, N_B3, N_G4,
    N_A3, N_C4, N_E4, N_A4, N_G4, N_E4, N_C4, N_E4,
    N_F3, N_A3, N_C4, N_F4, N_G3, N_B3, N_D4, N_G4,

    N_F3, N_A3, N_C4, N_E4, N_C4, N_A3, N_F3, N_C4,
    N_E3, N_G3, N_B3, N_E4, N_A3, N_C4, N_E4, N_A4,
    N_D3, N_F3, N_A3, N_D4, N_G3, N_B3, N_D4, N_F4,
    N_C4, N_E4, N_G4, N_D5, N_C5, N_G4, N_E4, N_C4
};
static const uint8_t HEARTLAND_BASS[64] = {
    N_C3, BGM_HOLD, BGM_HOLD, N_G2, N_C3, BGM_HOLD, N_G2, BGM_REST,
    N_B2, BGM_HOLD, BGM_HOLD, N_G2, N_B2, BGM_HOLD, N_G2, BGM_REST,
    N_A2, BGM_HOLD, BGM_HOLD, N_E3, N_A2, BGM_HOLD, N_E2, BGM_REST,
    N_F2, BGM_HOLD, N_C3, BGM_HOLD, N_G2, BGM_HOLD, N_D3, BGM_REST,

    N_F2, BGM_HOLD, BGM_HOLD, N_C3, N_F2, BGM_HOLD, N_C3, BGM_REST,
    N_E2, BGM_HOLD, N_B2, BGM_HOLD, N_A2, BGM_HOLD, N_E3, BGM_REST,
    N_D2, BGM_HOLD, N_A2, BGM_HOLD, N_G2, BGM_HOLD, N_D3, BGM_REST,
    N_C3, BGM_HOLD, N_G2, BGM_HOLD, N_C2, BGM_HOLD, BGM_REST, BGM_REST
};
static const uint8_t HEARTLAND_DRUM[64] = {
    3, 0, 0, 1, 0, 0, 1, 0,  0, 0, 0, 1, 0, 0, 1, 0,
    3, 0, 0, 1, 0, 0, 1, 0,  0, 0, 1, 0, 0, 0, 1, 0,
    3, 0, 0, 1, 0, 0, 1, 0,  0, 0, 0, 1, 0, 0, 1, 0,
    3, 0, 0, 1, 0, 0, 1, 0,  3, 0, 0, 0, 0, 0, 0, 0
};

/* 18: BGM_PROLOGUE — "Stillness of Alderbrook" Slow Melodic Opening (D Major, 64 steps, 285ms) */
static const uint8_t PROLOGUE_LEAD[64] = {
    N_A4, BGM_HOLD, BGM_HOLD, N_Fs4, N_A4, BGM_HOLD, N_D5, BGM_HOLD,
    N_Cs5, BGM_HOLD, BGM_HOLD, N_B4, N_A4, BGM_HOLD, N_Fs4, BGM_REST,
    N_G4, BGM_HOLD, N_B4, N_D5, N_Cs5, BGM_HOLD, N_B4, N_A4,
    N_E4, BGM_HOLD, BGM_HOLD, N_Fs4, N_E4, BGM_HOLD, BGM_REST, BGM_REST,

    N_Fs5, BGM_HOLD, BGM_HOLD, N_E5, N_D5, BGM_HOLD, N_A4, BGM_HOLD,
    N_B4, BGM_HOLD, N_D5, N_Fs5, N_E5, BGM_HOLD, N_D5, BGM_REST,
    N_E5, BGM_HOLD, N_D5, N_B4, N_Cs5, BGM_HOLD, N_A4, N_B4,
    N_D5, BGM_HOLD, BGM_HOLD, BGM_HOLD, N_A4, BGM_HOLD, BGM_REST, BGM_REST
};
static const uint8_t PROLOGUE_ARP[64] = {
    N_D4, BGM_REST, N_A4, BGM_REST, N_Fs4, BGM_REST, N_A4, BGM_REST,
    N_B3, BGM_REST, N_Fs4, BGM_REST, N_D4, BGM_REST, N_Fs4, BGM_REST,
    N_G3, BGM_REST, N_D4, BGM_REST, N_B3, BGM_REST, N_D4, BGM_REST,
    N_A3, BGM_REST, N_E4, BGM_REST, N_Cs4, BGM_REST, N_E4, BGM_REST,

    N_D4, BGM_REST, N_A4, BGM_REST, N_Fs4, BGM_REST, N_D5, BGM_REST,
    N_G3, BGM_REST, N_D4, BGM_REST, N_B3, BGM_REST, N_G4, BGM_REST,
    N_E3, BGM_REST, N_B3, BGM_REST, N_A3, BGM_REST, N_E4, BGM_REST,
    N_D4, BGM_REST, N_Fs4, BGM_REST, N_A4, BGM_REST, N_Fs4, BGM_REST
};
static const uint8_t PROLOGUE_BASS[64] = {
    N_D2, BGM_HOLD, BGM_HOLD, BGM_HOLD, N_A2, BGM_HOLD, BGM_HOLD, BGM_REST,
    N_B2, BGM_HOLD, BGM_HOLD, BGM_HOLD, N_Fs2, BGM_HOLD, BGM_HOLD, BGM_REST,
    N_G2, BGM_HOLD, BGM_HOLD, BGM_HOLD, N_D2, BGM_HOLD, BGM_HOLD, BGM_REST,
    N_A2, BGM_HOLD, BGM_HOLD, BGM_HOLD, N_E2, BGM_HOLD, BGM_HOLD, BGM_REST,

    N_D2, BGM_HOLD, BGM_HOLD, BGM_HOLD, N_Fs2, BGM_HOLD, BGM_HOLD, BGM_REST,
    N_G2, BGM_HOLD, BGM_HOLD, BGM_HOLD, N_B2, BGM_HOLD, BGM_HOLD, BGM_REST,
    N_E2, BGM_HOLD, BGM_HOLD, BGM_HOLD, N_A2, BGM_HOLD, BGM_HOLD, BGM_REST,
    N_D2, BGM_HOLD, BGM_HOLD, BGM_HOLD, N_A2, BGM_HOLD, BGM_REST, BGM_REST
};
static const uint8_t PROLOGUE_DRUM[64] = {
    0, 0, 0, 0, 0, 0, 0, 0,  0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0,  0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0,  0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0,  0, 0, 0, 0, 0, 0, 0, 0
};

/* 19: BGM_VORTEX — "Astral Rift" First-Person Mode 7 Portal Vortex (D Lydian Spiral, 64 steps, 110ms) */
static const uint8_t VORTEX_LEAD[64] = {
    N_D5, N_E5, N_Fs5, N_A5, N_B5, N_A5, N_Fs5, N_E5,
    N_E5, N_Fs5, N_A5, N_B5, N_D6, N_B5, N_A5, N_Fs5,
    N_E5, N_Fs5, N_Gs5, N_B5, N_D6, N_B5, N_Gs5, N_Fs5,
    N_Fs5, N_Gs5, N_A5, N_B5, N_C6, N_B5, N_A5, N_Gs5,

    N_G5, N_A5, N_B5, N_D6, N_C6, N_B5, N_A5, N_G5,
    N_A5, N_B5, N_C6, N_D6, N_C6, N_B5, N_A5, N_Fs5,
    N_D6, N_B5, N_A5, N_Fs5, N_D6, N_B5, N_A5, N_E5,
    N_D6, BGM_HOLD, N_C6, N_B5, N_A5, N_Fs5, N_E5, N_D5
};
static const uint8_t VORTEX_ARP[64] = {
    N_D4, N_A4, N_E5, N_A4, N_D4, N_A4, N_Fs5, N_A4,
    N_D4, N_A4, N_E5, N_A4, N_Fs4, N_A4, N_E5, N_A4,
    N_E4, N_B4, N_Fs5, N_B4, N_E4, N_B4, N_Gs5, N_B4,
    N_Fs4, N_Cs5, N_Gs5, N_Cs5, N_Fs4, N_C5, N_A5, N_C5,

    N_G4, N_D5, N_A5, N_D5, N_G4, N_D5, N_B5, N_D5,
    N_A4, N_E5, N_B5, N_E5, N_A4, N_E5, N_C6, N_E5,
    N_B4, N_Fs5, N_D6, N_Fs5, N_A4, N_E5, N_C6, N_E5,
    N_G4, N_D5, N_B5, N_D5, N_A4, N_E5, N_A5, N_E5
};
static const uint8_t VORTEX_BASS[64] = {
    N_D2, BGM_HOLD, N_D3, BGM_HOLD, N_D2, BGM_HOLD, N_A2, BGM_HOLD,
    N_D2, BGM_HOLD, N_D3, BGM_HOLD, N_D2, BGM_HOLD, N_A2, BGM_HOLD,
    N_E2, BGM_HOLD, N_E3, BGM_HOLD, N_E2, BGM_HOLD, N_B2, BGM_HOLD,
    N_Fs2, BGM_HOLD, N_Fs3, BGM_HOLD, N_Fs2, BGM_HOLD, N_Cs3, BGM_HOLD,

    N_G2, BGM_HOLD, N_G3, BGM_HOLD, N_G2, BGM_HOLD, N_D3, BGM_HOLD,
    N_A2, BGM_HOLD, N_A3, BGM_HOLD, N_A2, BGM_HOLD, N_E3, BGM_HOLD,
    N_B2, BGM_HOLD, N_Fs3, BGM_HOLD, N_A2, BGM_HOLD, N_E3, BGM_HOLD,
    N_G2, BGM_HOLD, N_D3, BGM_HOLD, N_A2, BGM_HOLD, N_E3, N_A2
};
static const uint8_t VORTEX_DRUM[64] = {
    3, 1, 0, 1, 2, 1, 0, 1,  3, 1, 0, 1, 2, 1, 0, 1,
    3, 1, 0, 1, 2, 1, 0, 1,  3, 1, 0, 1, 2, 1, 2, 1,
    3, 1, 0, 1, 2, 1, 0, 1,  3, 1, 0, 1, 2, 1, 0, 1,
    3, 1, 2, 1, 3, 1, 2, 1,  3, 2, 1, 2, 3, 2, 2, 1
};

/* 20: BGM_TITLE — "Overture of Two Worlds" Majestic Whimsical & Epic Overture (D Major, 96 steps, 245ms) */
static const uint8_t TITLE_LEAD[96] = {
    /* Bars 1-2: Awakening Fanfare (D -> A/C# -> Bm7) */
    N_A4, BGM_HOLD, N_D5, BGM_HOLD, N_Fs5, BGM_HOLD, BGM_HOLD, N_E5,
    N_D5, BGM_HOLD, BGM_HOLD, N_A4, N_B4,  BGM_HOLD, N_Cs5,    N_D5,
    /* Bars 3-4: Whimsical Storybook Wonder (G -> D/F# -> Em7 -> A7) */
    N_G5, BGM_HOLD, BGM_HOLD, N_Fs5, N_E5,  N_D5,     N_Fs5,    BGM_HOLD,
    N_E5, BGM_HOLD, BGM_HOLD, N_D5,  N_Cs5, BGM_HOLD, N_A4,     BGM_HOLD,
    /* Bars 5-6: Main Theme Soars an Octave Higher (D -> F#m -> G -> A) */
    N_A4,  BGM_HOLD, N_D5,  BGM_HOLD, N_A5, BGM_HOLD, BGM_HOLD, N_G5,
    N_Fs5, BGM_HOLD, N_G5,  N_A5,     N_B5, BGM_HOLD, N_A5,     N_G5,
    /* Bars 7-8: Playful Lyrical Turn & Dominant Swell (Bm -> F#m -> G -> A7) */
    N_Fs5, BGM_HOLD, BGM_HOLD, N_D5,  N_E5, N_Fs5,    N_G5,     BGM_HOLD,
    N_A5,  BGM_HOLD, N_G5,     N_Fs5, N_E5, BGM_HOLD, BGM_HOLD, BGM_HOLD,
    /* Bars 9-10: Epic Heroic Climax bVI -> bVII -> I (Bb -> C -> D -> Bm) */
    N_Bb5, BGM_HOLD, BGM_HOLD, N_A5,  N_G5, BGM_HOLD, N_F5,     N_G5,
    N_A5,  BGM_HOLD, BGM_HOLD, N_Fs5, N_D6, BGM_HOLD, BGM_HOLD, BGM_HOLD,
    /* Bars 11-12: Ghibli IV -> iv -> I Resolution (G -> Gm -> D/A -> A7 -> D) */
    N_B5,  BGM_HOLD, N_A5,     N_G5,  N_Bb5, BGM_HOLD, N_A5,    N_G5,
    N_Fs5, BGM_HOLD, N_E5,     BGM_HOLD, N_D5, BGM_HOLD, BGM_HOLD, BGM_HOLD
};
static const uint8_t TITLE_ARP[96] = {
    N_D3,  N_A3,  N_D4,  N_Fs4, N_A4,  N_Fs4, N_D4,  N_A3,
    N_Cs3, N_A3,  N_E4,  N_A4,  N_B3,  N_D4,  N_Fs4, N_B4,
    N_G3,  N_B3,  N_D4,  N_G4,  N_D3,  N_Fs3, N_A3,  N_D4,
    N_E3,  N_G3,  N_B3,  N_E4,  N_A3,  N_Cs4, N_E4,  N_A4,
    N_D3,  N_Fs3, N_A3,  N_D4,  N_Fs3, N_A3,  N_Cs4, N_Fs4,
    N_G3,  N_B3,  N_D4,  N_G4,  N_A3,  N_Cs4, N_E4,  N_A4,
    N_B3,  N_D4,  N_Fs4, N_B4,  N_Fs3, N_A3,  N_Cs4, N_Fs4,
    N_G3,  N_B3,  N_D4,  N_G4,  N_A3,  N_Cs4, N_E4,  N_G4,
    N_Bb3, N_D4,  N_F4,  N_Bb4, N_C4,  N_E4,  N_G4,  N_C5,
    N_D4,  N_Fs4, N_A4,  N_D5,  N_B3,  N_D4,  N_Fs4, N_B4,
    N_G3,  N_B3,  N_D4,  N_G4,  N_G3,  N_Bb3, N_D4,  N_G4,
    N_D3,  N_A3,  N_A3,  N_Cs4, N_D3,  N_Fs3, N_A3,  N_D4
};
static const uint8_t TITLE_BASS[96] = {
    N_D2,  BGM_HOLD, BGM_HOLD, BGM_HOLD, N_A2,  BGM_HOLD, BGM_HOLD, BGM_HOLD,
    N_Cs2, BGM_HOLD, BGM_HOLD, BGM_HOLD, N_B2,  BGM_HOLD, BGM_HOLD, BGM_HOLD,
    N_G2,  BGM_HOLD, BGM_HOLD, BGM_HOLD, N_Fs2, BGM_HOLD, BGM_HOLD, BGM_HOLD,
    N_E2,  BGM_HOLD, BGM_HOLD, BGM_HOLD, N_A2,  BGM_HOLD, N_E2,     BGM_HOLD,
    N_D2,  BGM_HOLD, N_A2,     N_D2,     N_Fs2, BGM_HOLD, N_Cs3,    N_Fs2,
    N_G2,  BGM_HOLD, N_D3,     N_G2,     N_A2,  BGM_HOLD, N_E3,     N_A2,
    N_B2,  BGM_HOLD, N_Fs2,    N_B2,     N_Fs2, BGM_HOLD, N_Cs3,    N_Fs2,
    N_G2,  BGM_HOLD, N_D3,     N_G2,     N_A2,  BGM_HOLD, N_E2,     N_A2,
    N_Bb2, BGM_HOLD, N_F2,     N_Bb2,    N_C3,  BGM_HOLD, N_G2,     N_C3,
    N_D2,  BGM_HOLD, N_A2,     N_D2,     N_B2,  BGM_HOLD, N_Fs2,    N_B2,
    N_G2,  BGM_HOLD, N_D3,     N_G2,     N_G2,  BGM_HOLD, N_D3,     N_G2,
    N_A2,  BGM_HOLD, N_E3,     N_A2,     N_D2,  BGM_HOLD, BGM_HOLD, BGM_HOLD
};
static const uint8_t TITLE_DRUM[96] = {
    3, 0, 0, 0, 0, 0, 1, 0,  3, 0, 0, 0, 2, 0, 1, 0,
    3, 0, 0, 1, 2, 0, 1, 0,  3, 0, 0, 1, 2, 0, 2, 1,
    3, 0, 1, 0, 2, 0, 1, 3,  3, 0, 1, 0, 2, 0, 3, 2,
    3, 0, 1, 0, 2, 0, 1, 0,  3, 0, 1, 3, 2, 2, 3, 2,
    3, 0, 3, 1, 2, 0, 3, 1,  3, 0, 3, 1, 2, 0, 2, 1,
    3, 0, 1, 0, 2, 0, 1, 0,  3, 0, 2, 0, 3, 0, 0, 0
};

static const BgmTrack BGM_TRACKS[BGM_COUNT] = {
    /* 0: BGM_HAMLET         */ { 48, 240, HAMLET_LEAD,    HAMLET_ARP,    HAMLET_BASS,    HAMLET_DRUM    },
    /* 1: BGM_ALDERBROOK     */ { 96, 245, ALDER_LEAD,     ALDER_ARP,     ALDER_BASS,     ALDER_DRUM     },
    /* 2: BGM_WHISKERBURGH   */ { 32, 185, WHISK_LEAD,     WHISK_ARP,     WHISK_BASS,     WHISK_DRUM     },
    /* 3: BGM_SEWERS         */ { 32, 235, SEWER_LEAD,     SEWER_ARP,     SEWER_BASS,     SEWER_DRUM     },
    /* 4: BGM_BOARHOLD       */ { 32, 175, BOAR_LEAD,      BOAR_ARP,      BOAR_BASS,      BOAR_DRUM      },
    /* 5: BGM_SHADOW         */ { 64, 162, SHADOW_LEAD,    SHADOW_ARP,    SHADOW_BASS,    SHADOW_DRUM    },
    /* 6: BGM_BATTLE         */ { 64, 155, BATTLE_LEAD,    BATTLE_ARP,    BATTLE_BASS,    BATTLE_DRUM    },
    /* 7: BGM_BOSS           */ { 64, 140, BOSS_LEAD,      BOSS_ARP,      BOSS_BASS,      BOSS_DRUM      },
    /* 8: BGM_VICTORY        */ { 32, 165, VICTORY_LEAD,   VICTORY_ARP,   VICTORY_BASS,   VICTORY_DRUM   },
    /* 9: BGM_CINEMA_WONDER  */ { 64, 172, WONDER_LEAD,    WONDER_ARP,    WONDER_BASS,    WONDER_DRUM    },
    /* 10: BGM_CINEMA_LULLABY*/ { 64, 270, LULLABY_LEAD,   LULLABY_ARP,   LULLABY_BASS,   LULLABY_DRUM   },
    /* 11: BGM_DESERT        */ { 32, 195, DESERT_LEAD,    DESERT_ARP,    DESERT_BASS,    DESERT_DRUM    },
    /* 12: BGM_PARADISE      */ { 32, 185, PARADISE_LEAD,  PARADISE_ARP,  PARADISE_BASS,  PARADISE_DRUM  },
    /* 13: BGM_FROST         */ { 32, 225, FROST_LEAD,     FROST_ARP,     FROST_BASS,     FROST_DRUM     },
    /* 14: BGM_JUNGLE        */ { 32, 170, JUNGLE_LEAD,    JUNGLE_ARP,    JUNGLE_BASS,    JUNGLE_DRUM    },
    /* 15: BGM_VOLCANO       */ { 32, 180, VOLCANO_LEAD,   VOLCANO_ARP,   VOLCANO_BASS,   VOLCANO_DRUM   },
    /* 16: BGM_TECH          */ { 32, 160, TECH_LEAD,      TECH_ARP,      TECH_BASS,      TECH_DRUM      },
    /* 17: BGM_HEARTLAND     */ { 64, 225, HEARTLAND_LEAD, HEARTLAND_ARP, HEARTLAND_BASS, HEARTLAND_DRUM },
    /* 18: BGM_PROLOGUE      */ { 64, 285, PROLOGUE_LEAD,  PROLOGUE_ARP,  PROLOGUE_BASS,  PROLOGUE_DRUM  },
    /* 19: BGM_VORTEX        */ { 64, 110, VORTEX_LEAD,    VORTEX_ARP,    VORTEX_BASS,    VORTEX_DRUM    },
    /* 20: BGM_TITLE         */ { 96, 245, TITLE_LEAD,     TITLE_ARP,     TITLE_BASS,     TITLE_DRUM     }
};

/* ----------------------------------------------------------------------------
 * Orchestral Wavetable & Concert Hall Reverb Engine (Zero external deps / -lm)
 * ---------------------------------------------------------------------------- */
enum {
    BGM_INST_FLUTE = 0,
    BGM_INST_OBOE,
    BGM_INST_STRINGS,
    BGM_INST_BRASS,
    BGM_INST_HARP,
    BGM_INST_PIANO,
    BGM_INST_CELESTA,
    BGM_INST_MARIMBA,
    BGM_INST_CELLO_BASS,
    BGM_INST_SINE,
    BGM_INST_GUITAR,
    BGM_INST_COUNT
};

static int16_t g_bgm_wt[BGM_INST_COUNT][256];
static bool    g_bgm_wt_ready = false;

static double sdl_fast_sin(double x) {
    const double PI = 3.14159265358979323846;
    const double TWO_PI = 6.28318530717958647692;
    while (x > PI)  x -= TWO_PI;
    while (x < -PI) x += TWO_PI;
    double x2 = x * x;
    return x * (1.0 - x2 * (1.0 / 6.0
                  - x2 * (1.0 / 120.0
                  - x2 * (1.0 / 5040.0
                  - x2 * (1.0 / 362880.0)))));
}

static void bgm_build_wavetable(int inst, const double *harm, int nharm) {
    const double TWO_PI = 6.28318530717958647692;
    double buf[256];
    double peak = 0.001;
    for (int i = 0; i < 256; i++) {
        double t = (double)i / 256.0;
        double v = 0.0;
        for (int h = 0; h < nharm; h++) {
            v += harm[h] * sdl_fast_sin(TWO_PI * (double)(h + 1) * t);
        }
        buf[i] = v;
        double av = (v < 0.0) ? -v : v;
        if (av > peak) peak = av;
    }
    double scale = 31000.0 / peak;
    for (int i = 0; i < 256; i++) {
        double s = buf[i] * scale;
        if (s > 32000.0) s = 32000.0;
        if (s < -32000.0) s = -32000.0;
        g_bgm_wt[inst][i] = (int16_t)s;
    }
}

static void bgm_init_wavetables(void) {
    if (g_bgm_wt_ready) return;
    static const double H_FLUTE[]   = { 1.00, 0.30, 0.11, 0.04, 0.015 };
    static const double H_OBOE[]    = { 0.52, 0.92, 0.86, 0.62, 0.36, 0.18, 0.08 };
    static const double H_STRINGS[] = { 1.00, 0.72, 0.50, 0.36, 0.25, 0.18, 0.12, 0.08, 0.05 };
    static const double H_BRASS[]   = { 0.84, 0.96, 0.78, 0.56, 0.38, 0.24, 0.14, 0.08 };
    static const double H_HARP[]    = { 1.00, 0.48, 0.24, 0.12, 0.06, 0.03 };
    static const double H_PIANO[]   = { 1.00, 0.58, 0.34, 0.20, 0.12, 0.07, 0.04 };
    static const double H_CELESTA[] = { 1.00, 0.20, 0.08, 0.28, 0.04, 0.12 };
    static const double H_MARIMBA[] = { 1.00, 0.06, 0.02, 0.26, 0.01 };
    static const double H_CELLO[]   = { 1.00, 0.64, 0.36, 0.18, 0.09, 0.04 };
    static const double H_SINE[]    = { 1.00 };

    bgm_build_wavetable(BGM_INST_FLUTE,      H_FLUTE,   5);
    bgm_build_wavetable(BGM_INST_OBOE,       H_OBOE,    7);
    bgm_build_wavetable(BGM_INST_STRINGS,    H_STRINGS, 9);
    bgm_build_wavetable(BGM_INST_BRASS,      H_BRASS,   8);
    bgm_build_wavetable(BGM_INST_HARP,       H_HARP,    6);
    bgm_build_wavetable(BGM_INST_PIANO,      H_PIANO,   7);
    bgm_build_wavetable(BGM_INST_CELESTA,    H_CELESTA, 6);
    bgm_build_wavetable(BGM_INST_MARIMBA,    H_MARIMBA, 5);
    bgm_build_wavetable(BGM_INST_CELLO_BASS, H_CELLO,   6);
    bgm_build_wavetable(BGM_INST_SINE,       H_SINE,    1);

    /* Tube-overdriven 16-bit electric rock guitar wavetable (soft-clipped rich harmonics) */
    {
        const double TWO_PI = 6.28318530717958647692;
        double gbuf[256];
        double gpeak = 0.001;
        for (int i = 0; i < 256; i++) {
            double t = (double)i / 256.0;
            double raw = 1.00 * sdl_fast_sin(TWO_PI * 1.0 * t)
                       + 0.72 * sdl_fast_sin(TWO_PI * 2.0 * t)
                       + 0.68 * sdl_fast_sin(TWO_PI * 3.0 * t)
                       + 0.42 * sdl_fast_sin(TWO_PI * 4.0 * t)
                       + 0.36 * sdl_fast_sin(TWO_PI * 5.0 * t)
                       + 0.20 * sdl_fast_sin(TWO_PI * 6.0 * t)
                       + 0.16 * sdl_fast_sin(TWO_PI * 7.0 * t);
            double x = raw * 2.6;
            double x2 = x * x;
            /* Smooth tube saturation: x / (1 + |x| * 0.55) with harmonic crunch */
            double sat = x * (27.0 + x2) / (27.0 + 9.0 * x2);
            if (sat > 1.0) sat = 1.0;
            if (sat < -1.0) sat = -1.0;
            gbuf[i] = sat;
            double av = (sat < 0.0) ? -sat : sat;
            if (av > gpeak) gpeak = av;
        }
        double gscale = 31000.0 / gpeak;
        for (int i = 0; i < 256; i++) {
            double s = gbuf[i] * gscale;
            if (s > 32000.0) s = 32000.0;
            if (s < -32000.0) s = -32000.0;
            g_bgm_wt[BGM_INST_GUITAR][i] = (int16_t)s;
        }
    }
    g_bgm_wt_ready = true;
}

typedef struct {
    uint8_t  inst;
    uint8_t  drum_kind;    /* 0=melodic, 1=brush, 2=snare, 3=timpani */
    bool     chorus;       /* dual detuned voice for strings/brass/pad */
    bool     vibrato;      /* expressive delayed vibrato */
    uint32_t phase_acc;
    uint32_t phase_acc2;
    uint32_t phase_inc;
    uint32_t target_inc;   /* timpani/snare shell settle pitch */
    int32_t  base_vol;
    int32_t  atk_fp;       /* 0..65536 smooth acoustic attack */
    int32_t  atk_step;
    int32_t  env_fp;       /* 0..65536 sustain/decay */
    int32_t  decay_fp;
    int32_t  lp_state;     /* 1-pole lowpass state */
    int32_t  lp_alpha;     /* 16..256 dynamic cutoff (bright attack -> warm sustain) */
    int32_t  lp_min;       /* warm resting cutoff */
    int32_t  last_out;     /* previous sample output for zero-pop note retriggering */
    int32_t  click_dc;     /* smooth exponential de-click tail across note retriggers */
    uint32_t note_age;     /* samples elapsed since note-on (for delayed vibrato) */
    bool     gate;
    uint16_t lfsr;
} BgmChannel;

typedef struct {
    uint8_t    track_id;
    uint8_t    step_idx;
    int32_t    samples_to_next;
    uint32_t   vib_phase;
    uint16_t   last_bass_hz;
    uint8_t    reverb_wet;  /* 0..255 */
    uint8_t    bar_len;     /* 6 for 3/4 & 6/8 waltz, 4 for 4/4 */
    BgmChannel ch[5];       /* 0=lead, 1=arp/harp, 2=cello bass, 3=percussion, 4=string pad */
} BgmSequencer;

#define BGM_REV_LEN  8192u
#define BGM_REV_MASK (BGM_REV_LEN - 1u)
static int16_t  g_bgm_rev[BGM_REV_LEN];
static uint32_t g_bgm_rev_idx = 0;
static int32_t  g_bgm_rev_lp  = 0;

static BgmSequencer g_bgm;

static uint32_t bgm_midi_to_inc(uint8_t midi) {
    if (midi < 36u || midi >= 96u) return 0u;
    uint32_t hz = BGM_NOTE_HZ[midi - 36u];
    return (uint32_t)(((uint64_t)hz << 32) / SYNTH_SAMPLE_RATE);
}

static void bgm_apply_track_ensemble(uint8_t track_id) {
    /* Defaults: Pastoral Chamber Orchestra (Flute, Harp, Cello, Timpani, Warm Strings Pad) */
    g_bgm.ch[0].inst    = BGM_INST_FLUTE;
    g_bgm.ch[0].chorus  = false;
    g_bgm.ch[0].vibrato = true;
    g_bgm.ch[1].inst    = BGM_INST_HARP;
    g_bgm.ch[1].chorus  = false;
    g_bgm.ch[1].vibrato = false;
    g_bgm.ch[2].inst    = BGM_INST_CELLO_BASS;
    g_bgm.ch[2].chorus  = false;
    g_bgm.ch[2].vibrato = false;
    g_bgm.ch[3].inst    = BGM_INST_SINE;
    g_bgm.ch[4].inst    = BGM_INST_STRINGS;
    g_bgm.ch[4].chorus  = true;
    g_bgm.ch[4].vibrato = true;
    g_bgm.reverb_wet    = 92;
    g_bgm.bar_len       = 4;

    switch (track_id) {
        case BGM_ALDERBROOK:
            g_bgm.ch[0].inst = BGM_INST_FLUTE;
            g_bgm.ch[1].inst = BGM_INST_PIANO;
            g_bgm.reverb_wet = 104;
            g_bgm.bar_len    = 6;
            break;
        case BGM_HAMLET:
            g_bgm.ch[0].inst = BGM_INST_FLUTE;
            g_bgm.ch[1].inst = BGM_INST_HARP;
            g_bgm.reverb_wet = 98;
            g_bgm.bar_len    = 6;
            break;
        case BGM_CINEMA_WONDER:
            g_bgm.ch[0].inst    = BGM_INST_BRASS;
            g_bgm.ch[0].chorus  = true;
            g_bgm.ch[0].vibrato = true;
            g_bgm.ch[1].inst    = BGM_INST_HARP;
            g_bgm.reverb_wet    = 86;
            break;
        case BGM_CINEMA_LULLABY:
            g_bgm.ch[0].inst = BGM_INST_CELESTA;
            g_bgm.ch[0].vibrato = false;
            g_bgm.ch[1].inst = BGM_INST_PIANO;
            g_bgm.reverb_wet = 118;
            break;
        case BGM_SHADOW:
            g_bgm.ch[0].inst    = BGM_INST_GUITAR;
            g_bgm.ch[0].chorus  = true;
            g_bgm.ch[0].vibrato = true;
            g_bgm.ch[1].inst    = BGM_INST_PIANO;
            g_bgm.ch[4].inst    = BGM_INST_STRINGS;
            g_bgm.reverb_wet    = 96;
            break;
        case BGM_SEWERS:
            g_bgm.ch[0].inst = BGM_INST_FLUTE;
            g_bgm.ch[1].inst = BGM_INST_HARP;
            g_bgm.reverb_wet = 120;
            break;
        case BGM_WHISKERBURGH:
            g_bgm.ch[0].inst = BGM_INST_OBOE;
            g_bgm.ch[1].inst = BGM_INST_HARP;
            g_bgm.reverb_wet = 82;
            break;
        case BGM_BATTLE:
            g_bgm.ch[0].inst   = BGM_INST_STRINGS;
            g_bgm.ch[0].chorus = true;
            g_bgm.ch[1].inst   = BGM_INST_PIANO;
            g_bgm.ch[4].inst   = BGM_INST_BRASS;
            g_bgm.reverb_wet   = 76;
            break;
        case BGM_BOSS:
        case BGM_BOARHOLD:
        case BGM_VOLCANO:
            g_bgm.ch[0].inst   = BGM_INST_BRASS;
            g_bgm.ch[0].chorus = true;
            g_bgm.ch[1].inst   = BGM_INST_STRINGS;
            g_bgm.ch[4].inst   = BGM_INST_STRINGS;
            g_bgm.reverb_wet   = 88;
            break;
        case BGM_VICTORY:
            g_bgm.ch[0].inst   = BGM_INST_BRASS;
            g_bgm.ch[0].chorus = true;
            g_bgm.ch[1].inst   = BGM_INST_HARP;
            g_bgm.reverb_wet   = 96;
            break;
        case BGM_DESERT:
            g_bgm.ch[0].inst = BGM_INST_OBOE;
            g_bgm.ch[1].inst = BGM_INST_HARP;
            g_bgm.reverb_wet = 94;
            break;
        case BGM_PARADISE:
            g_bgm.ch[0].inst    = BGM_INST_MARIMBA;
            g_bgm.ch[0].vibrato = false;
            g_bgm.ch[1].inst    = BGM_INST_HARP;
            g_bgm.reverb_wet    = 96;
            break;
        case BGM_FROST:
            g_bgm.ch[0].inst    = BGM_INST_CELESTA;
            g_bgm.ch[0].vibrato = false;
            g_bgm.ch[1].inst    = BGM_INST_HARP;
            g_bgm.reverb_wet    = 118;
            break;
        case BGM_JUNGLE:
            g_bgm.ch[0].inst    = BGM_INST_MARIMBA;
            g_bgm.ch[0].vibrato = false;
            g_bgm.ch[1].inst    = BGM_INST_FLUTE;
            g_bgm.reverb_wet    = 90;
            break;
        case BGM_TECH:
            g_bgm.ch[0].inst   = BGM_INST_PIANO;
            g_bgm.ch[0].vibrato = false;
            g_bgm.ch[1].inst   = BGM_INST_CELESTA;
            g_bgm.reverb_wet   = 84;
            break;
        case BGM_HEARTLAND:
            g_bgm.ch[0].inst   = BGM_INST_FLUTE;
            g_bgm.ch[1].inst   = BGM_INST_HARP;
            g_bgm.reverb_wet   = 108;
            break;
        case BGM_PROLOGUE:
            g_bgm.ch[0].inst    = BGM_INST_CELESTA;
            g_bgm.ch[0].vibrato = false;
            g_bgm.ch[1].inst    = BGM_INST_PIANO;
            g_bgm.reverb_wet    = 122;
            break;
        case BGM_VORTEX:
            g_bgm.ch[0].inst    = BGM_INST_CELESTA;
            g_bgm.ch[0].vibrato = true;
            g_bgm.ch[0].chorus  = true;
            g_bgm.ch[1].inst    = BGM_INST_HARP;
            g_bgm.reverb_wet    = 160;
            break;
        case BGM_TITLE:
            g_bgm.ch[0].inst    = BGM_INST_BRASS;
            g_bgm.ch[0].chorus  = true;
            g_bgm.ch[0].vibrato = true;
            g_bgm.ch[1].inst    = BGM_INST_HARP;
            g_bgm.ch[4].inst    = BGM_INST_STRINGS;
            g_bgm.reverb_wet    = 134;
            break;
        default:
            break;
    }
}

static void bgm_init(void) {
    bgm_init_wavetables();
    memset(&g_bgm, 0, sizeof(g_bgm));
    memset(g_bgm_rev, 0, sizeof(g_bgm_rev));
    g_bgm_rev_idx = 0;
    g_bgm_rev_lp  = 0;
    g_bgm.track_id = BGM_ALDERBROOK;
    g_bgm.step_idx = 0;
    g_bgm.samples_to_next = 0;
    g_bgm.last_bass_hz = 98;
    g_bgm.ch[3].lfsr = 0xBEEFu;
    bgm_apply_track_ensemble(BGM_ALDERBROOK);
}

static void bgm_set_track(uint8_t track_id) {
    if (track_id >= BGM_COUNT || g_bgm.track_id == track_id) return;
    if (g_audio_dev != 0) SDL_LockAudioDevice(g_audio_dev);
    g_bgm.track_id = track_id;
    g_bgm.step_idx = 0;
    g_bgm.samples_to_next = 0;
    for (int i = 0; i < 5; i++) {
        g_bgm.ch[i].click_dc += g_bgm.ch[i].last_out;
        g_bgm.ch[i].last_out  = 0;
        g_bgm.ch[i].gate      = false;
        g_bgm.ch[i].env_fp    = 0;
        g_bgm.ch[i].atk_fp    = 0;
        g_bgm.ch[i].lp_state  = 0;
    }
    bgm_apply_track_ensemble(track_id);
    if (g_audio_dev != 0) SDL_UnlockAudioDevice(g_audio_dev);
}

static void bgm_trigger_step(void) {
    const BgmTrack *tr = &BGM_TRACKS[g_bgm.track_id];
    uint8_t s = g_bgm.step_idx;
    bool pastoral = (g_bgm.track_id == BGM_HAMLET || g_bgm.track_id == BGM_ALDERBROOK ||
                     g_bgm.track_id == BGM_CINEMA_LULLABY || g_bgm.track_id == BGM_FROST ||
                     g_bgm.track_id == BGM_PARADISE || g_bgm.track_id == BGM_SEWERS ||
                     g_bgm.track_id == BGM_HEARTLAND || g_bgm.track_id == BGM_PROLOGUE);
    uint8_t bar_len = g_bgm.bar_len ? g_bgm.bar_len : 4u;
    bool downbeat = ((s % bar_len) == 0u);
    int32_t dyn_num = downbeat ? 106 : 96; /* subtle natural phrasing accent */

    /* Ch 0: Solo Lead */
    uint8_t n0 = tr->lead[s];
    if (n0 == BGM_REST) {
        g_bgm.ch[0].gate = false;
    } else if (n0 != BGM_HOLD) {
        BgmChannel *c0 = &g_bgm.ch[0];
        c0->click_dc += c0->last_out;
        c0->last_out  = 0;
        c0->phase_inc = bgm_midi_to_inc(n0);
        c0->base_vol  = ((pastoral ? 2050 : 1850) * dyn_num) / 100;
        c0->env_fp    = 65536;
        c0->atk_fp    = 0;
        c0->note_age  = 0;
        if (c0->inst == BGM_INST_FLUTE || c0->inst == BGM_INST_OBOE) {
            c0->atk_step = 42;  /* ~35ms smooth breath onset */
            c0->decay_fp = pastoral ? 2 : 3;
            c0->lp_alpha = 135;
            c0->lp_min   = 96;
        } else if (c0->inst == BGM_INST_STRINGS || c0->inst == BGM_INST_BRASS) {
            c0->atk_step = (c0->inst == BGM_INST_STRINGS) ? 38 : 68;
            c0->decay_fp = 3;
            c0->lp_alpha = (c0->inst == BGM_INST_BRASS) ? 148 : 132;
            c0->lp_min   = 78;
        } else if (c0->inst == BGM_INST_GUITAR) {
            c0->atk_step = 340; /* punchy electric guitar pick attack */
            c0->decay_fp = 2;   /* singing high-gain sustain */
            c0->lp_alpha = 212; /* bright amp presence bite */
            c0->lp_min   = 138;
        } else { /* Celesta / Marimba / Piano */
            c0->atk_step = 260; /* crisp acoustic mallet/hammer */
            c0->decay_fp = (c0->inst == BGM_INST_MARIMBA) ? 11 : 6;
            c0->lp_alpha = 185;
            c0->lp_min   = 72;
        }
        c0->gate = true;
    }

    /* Ch 1: Harp / Piano / Accompaniment */
    uint8_t n1 = tr->arp[s];
    if (n1 == BGM_REST) {
        g_bgm.ch[1].gate = false;
    } else if (n1 != BGM_HOLD) {
        BgmChannel *c1 = &g_bgm.ch[1];
        c1->click_dc += c1->last_out;
        c1->last_out  = 0;
        c1->phase_inc = bgm_midi_to_inc(n1);
        c1->base_vol  = ((pastoral ? 1020 : 940) * dyn_num) / 100;
        c1->env_fp    = 65536;
        c1->atk_fp    = 0;
        c1->atk_step  = 240; /* crisp pluck / felt hammer without click */
        c1->decay_fp  = pastoral ? 6 : 8;
        c1->lp_alpha  = 168; /* bright pluck attack -> warms into wood resonance */
        c1->lp_min    = 58;
        c1->note_age  = 0;
        c1->gate      = true;
    }

    /* Ch 2: Bowed Cello / Upright Acoustic Bass */
    uint8_t n2 = tr->bass[s];
    if (n2 == BGM_REST) {
        g_bgm.ch[2].gate = false;
    } else if (n2 != BGM_HOLD) {
        BgmChannel *c2 = &g_bgm.ch[2];
        c2->click_dc += c2->last_out;
        c2->last_out  = 0;
        if (n2 >= 36u && n2 < 96u) {
            uint16_t bhz = BGM_NOTE_HZ[n2 - 36u];
            if (bhz < 62u) bhz = (uint16_t)(bhz * 2u);
            if (bhz > 135u) bhz = (uint16_t)(bhz / 2u);
            g_bgm.last_bass_hz = bhz;
        }
        c2->phase_inc = bgm_midi_to_inc(n2);
        c2->base_vol  = pastoral ? 1950 : 2100;
        c2->env_fp    = 65536;
        c2->atk_fp    = 0;
        c2->atk_step  = pastoral ? 55 : 130;
        c2->decay_fp  = pastoral ? 3 : 6;
        c2->lp_alpha  = 86;  /* rich woody low end, zero buzz */
        c2->lp_min    = 44;
        c2->note_age  = 0;
        c2->gate      = true;
    }

    /* Ch 4: Automatic Velvety Orchestral String/Horn Pad on Bar Downbeats */
    if (downbeat && n1 >= 36u && n1 < 96u) {
        BgmChannel *c4 = &g_bgm.ch[4];
        c4->click_dc += c4->last_out;
        c4->last_out  = 0;
        uint8_t pad_midi = n1;
        while (pad_midi < 55u) pad_midi = (uint8_t)(pad_midi + 12u);
        while (pad_midi > 74u) pad_midi = (uint8_t)(pad_midi - 12u);
        c4->phase_inc = bgm_midi_to_inc(pad_midi);
        c4->base_vol  = pastoral ? 780 : 880;
        c4->env_fp    = 65536;
        c4->atk_fp    = 0;
        c4->atk_step  = 14;  /* ~105ms lush orchestral bow swell */
        c4->decay_fp  = 1;   /* gentle sustain across the bar */
        c4->lp_alpha  = 64;  /* warm velvety concert hall pad */
        c4->lp_min    = 48;
        c4->note_age  = 0;
        c4->gate      = true;
    } else if (n1 == BGM_REST && n0 == BGM_REST) {
        g_bgm.ch[4].gate = false;
    }

    /* Ch 3: Acoustic Orchestral Percussion (Tuned Timpani / Concert Snare / Soft Brush) */
    uint8_t d = tr->drum[s];
    if (d != 0u) {
        BgmChannel *c3 = &g_bgm.ch[3];
        c3->click_dc += c3->last_out;
        c3->last_out  = 0;
        c3->drum_kind = d;
        c3->env_fp    = 65536;
        c3->atk_fp    = 0;
        c3->note_age  = 0;
        c3->gate      = true;
        if (d == 3u) { /* Tuned Orchestral Timpani pitched to active bass tonic */
            uint32_t target_hz = g_bgm.last_bass_hz ? g_bgm.last_bass_hz : 92u;
            uint32_t start_hz  = (target_hz * 132u) / 100u;
            c3->phase_inc  = (uint32_t)(((uint64_t)start_hz << 32) / SYNTH_SAMPLE_RATE);
            c3->target_inc = (uint32_t)(((uint64_t)target_hz << 32) / SYNTH_SAMPLE_RATE);
            c3->base_vol   = pastoral ? 1150 : 1850;
            c3->atk_step   = 480; /* soft felt mallet bloom */
            c3->decay_fp   = pastoral ? 9 : 13;
            c3->lp_alpha   = 58;
            c3->lp_min     = 34;
        } else if (d == 2u) { /* Concert Snare (wood shell + filtered wire rattle) */
            c3->phase_inc  = (uint32_t)(((uint64_t)195u << 32) / SYNTH_SAMPLE_RATE);
            c3->target_inc = (uint32_t)(((uint64_t)130u << 32) / SYNTH_SAMPLE_RATE);
            c3->base_vol   = pastoral ? 760 : 1120;
            c3->atk_step   = 900;
            c3->decay_fp   = 18;
            c3->lp_alpha   = 112;
            c3->lp_min     = 64;
        } else { /* Silky Brushed Cymbal / Shaker */
            c3->phase_inc  = (uint32_t)(((uint64_t)5400u << 32) / SYNTH_SAMPLE_RATE);
            c3->target_inc = c3->phase_inc;
            c3->base_vol   = pastoral ? 340 : 480;
            c3->atk_step   = 520;
            c3->decay_fp   = 28;
            c3->lp_alpha   = 82;
            c3->lp_min     = 82;
        }
    }

    g_bgm.step_idx = (uint8_t)((s + 1u) % tr->length);
    g_bgm.samples_to_next = (int32_t)(((uint32_t)tr->step_ms * SYNTH_SAMPLE_RATE) / 1000u);
}

static void synth_push_note(uint8_t wave, uint32_t freq_hz, int32_t slide_hz_per_sec, uint32_t ms, int32_t vol) {
    if (g_audio_dev == 0 || g_muted) return;
    int slot = -1;
    for (int i = 0; i < SYNTH_MAX_VOICES; i++) {
        if (!g_voices[i].active) { slot = i; break; }
    }
    if (slot < 0) slot = 0;

    SynthVoice *v = &g_voices[slot];
    if (v->active) {
        v->click_dc += v->last_out;
    }
    v->active        = true;
    v->wave          = wave;
    v->phase_acc     = 0;
    v->phase_inc     = (uint32_t)(((uint64_t)freq_hz << 32) / SYNTH_SAMPLE_RATE);
    v->phase_slide   = (int32_t)(((int64_t)slide_hz_per_sec << 32) / ((int64_t)SYNTH_SAMPLE_RATE * SYNTH_SAMPLE_RATE));
    v->total_samples = (int32_t)((ms * SYNTH_SAMPLE_RATE) / 1000u);
    v->samples_left  = v->total_samples;
    v->volume        = vol;
    v->lp_state      = 0;
    v->last_out      = 0;
    v->lfsr          = 0xACE1u;
}

static void synth_play_splash_chime(int step) {
    if (g_audio_dev == 0 || g_muted) return;
    SDL_LockAudioDevice(g_audio_dev);
    /* Warm crystalline celesta/harp console boot chimes (zero pitch-slide harshness!) */
    switch (step) {
        case 0: /* Splash 1 note 1: F4 pad + F5 celesta bell */
            synth_push_note(WAVE_SINE_SOFT, 349, 0, 720, 1450);
            synth_push_note(WAVE_TRIANGLE,  698, 0, 420, 1350);
            break;
        case 1: /* Splash 1 note 2: A5 shimmer */
            synth_push_note(WAVE_SINE_SOFT, 880, 0, 460, 1400);
            synth_push_note(WAVE_TRIANGLE,  440, 0, 520,  950);
            break;
        case 2: /* Splash 1 note 3: C6 shimmer */
            synth_push_note(WAVE_SINE_SOFT, 1047, 0, 520, 1350);
            break;
        case 3: /* Splash 1 apex: F6 crystal bell + warm C5/A4 harmony */
            synth_push_note(WAVE_SINE_SOFT, 1397, 0, 760, 1250);
            synth_push_note(WAVE_TRIANGLE,   523, 0, 680, 1100);
            break;
        case 4: /* Splash 2 note 1: Deep resonant D3/A3 hearth fifth bloom (leads into D Major Overture!) */
            synth_push_note(WAVE_SINE_SOFT, 294, 0, 920, 1650);
            synth_push_note(WAVE_TRIANGLE,  440, 0, 860, 1300);
            break;
        case 5: /* Splash 2 note 2: F#5 warm chime */
            synth_push_note(WAVE_SINE_SOFT, 740, 0, 620, 1450);
            break;
        case 6: /* Splash 2 apex: A5 + D6 glowing storybook chord */
            synth_push_note(WAVE_SINE_SOFT,  880, 0, 820, 1350);
            synth_push_note(WAVE_SINE_SOFT, 1175, 0, 900, 1250);
            synth_push_note(WAVE_TRIANGLE,   587, 0, 780, 1050);
            break;
        default:
            break;
    }
    SDL_UnlockAudioDevice(g_audio_dev);
}

static uint8_t  g_title_sfx_mode = 0u;
static uint32_t g_title_sfx_pos  = 0u;
static uint32_t g_title_sfx_len  = 0u;
static int32_t  g_title_sfx_lp   = 0;
static int32_t  g_title_sfx_hp   = 0;
static uint16_t g_title_sfx_lfsr = 0xACE1u;
static uint32_t g_title_sfx_ph[18];

static void synth_play_sfx(uint8_t sfx) {
    if (g_audio_dev == 0 || g_muted || sfx == SFX_NONE) return;
    SDL_LockAudioDevice(g_audio_dev);
    switch (sfx) {
        case SFX_STEP:
            /* Zero-click warm cushioned boot thud (pure zero-phase sine + heavily filtered earth brush) */
            synth_push_note(WAVE_SINE_SOFT, 132, -1100, 48, 1250);
            synth_push_note(WAVE_NOISE,    2800, -4000, 34,  480);
            break;
        case SFX_GRASS_RUSTLE:
            synth_push_note(WAVE_SINE_SOFT, 125, -1000, 42,  820);
            synth_push_note(WAVE_NOISE,    3200, -4500, 52, 1050);
            break;
        case SFX_WATER_SPLASH:
            synth_push_note(WAVE_NOISE,    2400,  1800, 75, 1600);
            synth_push_note(WAVE_SINE_SOFT, 480,  -800, 60, 1200);
            break;
        case SFX_DASH:
            /* Brisk running footstep: warm zero-click downward thud + soft earth brush */
            synth_push_note(WAVE_SINE_SOFT, 175, -1500, 52, 1550);
            synth_push_note(WAVE_NOISE,    3200, -5000, 46,  820);
            break;
        case SFX_CURSOR:
            synth_push_note(WAVE_SQUARE25, 660, 0, 28, 2200);
            break;
        case SFX_CONFIRM:
            synth_push_note(WAVE_SQUARE25, 587, 600, 55, 2400);
            synth_push_note(WAVE_TRIANGLE, 880, 200, 85, 2200);
            break;
        case SFX_CANCEL:
            synth_push_note(WAVE_SQUARE50, 390, -1200, 80, 2200);
            break;
        case SFX_TEXT_HERO:
            synth_push_note(WAVE_TRIANGLE, 420, 40, 24, 1800);
            break;
        case SFX_TEXT_PIP:
            synth_push_note(WAVE_SQUARE25, 760, 280, 26, 1700);
            break;
        case SFX_TEXT_ELDER:
            synth_push_note(WAVE_TRIANGLE, 260, -40, 28, 2000);
            break;
        case SFX_EMOTE:
            synth_push_note(WAVE_SQUARE25, 740, 2200, 75, 2200);
            break;
        case SFX_ENEMY_ALERT:
            synth_push_note(WAVE_SQUARE50, 310, 1600, 120, 2800);
            break;
        case SFX_BATTLE_SWOOP:
            synth_push_note(WAVE_SQUARE50, 220, 900, 220, 2600);
            synth_push_note(WAVE_NOISE, 600, 1400, 180, 1800);
            break;
        case SFX_SUMMON_ARC:
            synth_push_note(WAVE_TRIANGLE, 440, 1800, 160, 3000);
            synth_push_note(WAVE_SQUARE25, 660, 1400, 140, 2000);
            break;
        case SFX_HIT_NORMAL:
            synth_push_note(WAVE_NOISE, 420, -1400, 70, 3200);
            synth_push_note(WAVE_SQUARE50, 210, -900, 65, 2800);
            break;
        case SFX_HIT_CRITICAL:
            synth_push_note(WAVE_NOISE, 580, -1800, 110, 3800);
            synth_push_note(WAVE_SQUARE25, 523, 1800, 130, 3200);
            synth_push_note(WAVE_TRIANGLE, 784, 1200, 150, 2800);
            break;
        case SFX_PARRY_CLANG:
            synth_push_note(WAVE_SQUARE25, 1175, -400, 110, 3200);
            synth_push_note(WAVE_SQUARE50, 1760, -600, 90, 2600);
            break;
        case SFX_LOCK_BREAK:
            synth_push_note(WAVE_SQUARE25, 988, 1200, 110, 3000);
            synth_push_note(WAVE_NOISE, 1800, -2400, 80, 2400);
            break;
        case SFX_LOCK_ALL_BREAK:
            synth_push_note(WAVE_SQUARE25, 659, 1600, 180, 3200);
            synth_push_note(WAVE_TRIANGLE, 988, 1200, 220, 3000);
            synth_push_note(WAVE_NOISE, 2200, -3000, 140, 2600);
            break;
        case SFX_SPELL_CAST:
            synth_push_note(WAVE_TRIANGLE, 520, 1400, 180, 2800);
            synth_push_note(WAVE_SQUARE25, 780, 900, 140, 2000);
            break;
        case SFX_HEAL:
            synth_push_note(WAVE_TRIANGLE, 523, 700, 200, 2800);
            synth_push_note(WAVE_SQUARE25, 659, 800, 180, 1800);
            break;
        case SFX_HEART_TAKE:
            synth_push_note(WAVE_TRIANGLE, 494, 900, 240, 2800);
            synth_push_note(WAVE_SQUARE25, 740, 600, 200, 1800);
            break;
        case SFX_HEART_GIVE:
            synth_push_note(WAVE_TRIANGLE, 587, 1100, 260, 3000);
            synth_push_note(WAVE_SQUARE25, 880, 800, 220, 2000);
            break;
        case SFX_CHEST_OPEN:
            synth_push_note(WAVE_SQUARE25, 523, 1200, 220, 2800);
            synth_push_note(WAVE_TRIANGLE, 784, 900, 240, 2600);
            break;
        case SFX_VICTORY_FANFARE:
            synth_push_note(WAVE_SQUARE25, 523, 350, 260, 2800);
            synth_push_note(WAVE_TRIANGLE, 659, 450, 320, 2800);
            synth_push_note(WAVE_SQUARE50, 784, 520, 380, 2200);
            break;
        case SFX_HURT:
            synth_push_note(WAVE_SQUARE50, 190, -700, 110, 3200);
            synth_push_note(WAVE_NOISE, 320, -900, 95, 2800);
            break;
        case SFX_COIN:
            synth_push_note(WAVE_SQUARE25, 988, 1200, 65, 2400);
            synth_push_note(WAVE_TRIANGLE, 1319, 200, 95, 2200);
            break;
        case SFX_FISH_BITE:
            synth_push_note(WAVE_SQUARE25, 880, 1600, 85, 2800);
            synth_push_note(WAVE_NOISE, 1100, -1400, 70, 2100);
            break;
        case SFX_FISH_REEL:
            synth_push_note(WAVE_SQUARE25, 520, 400, 30, 1400);
            break;
        case SFX_FISH_CATCH:
            synth_push_note(WAVE_SQUARE25, 587, 900, 160, 2600);
            synth_push_note(WAVE_TRIANGLE, 880, 800, 220, 2600);
            break;
        case SFX_PORTAL:
            synth_push_note(WAVE_TRIANGLE,  440, 1400, 130, 2200);
            synth_push_note(WAVE_SINE_SOFT, 660, 1200, 150, 1800);
            break;
        case SFX_VORTEX:
            /* Multi-layer 1.0s Swirling Portal Vortex: rushing swept wind tunnel + dual spinning Doppler LFO tones */
            synth_push_note(WAVE_VORTEX_WHOOSH, 240,  1800, 960, 3400);
            synth_push_note(WAVE_VORTEX_SWIRL,  175,   740, 920, 2900);
            synth_push_note(WAVE_VORTEX_SWIRL,  262,  1120, 840, 2100);
            break;
        case SFX_TITLE_WHOOSH:
            /* Launch epic 1.48s 3-Act Heroic JRPG Crest Reveal (44.1kHz orchestral synth + chamber reverb) */
            g_title_sfx_mode = 1u;
            g_title_sfx_pos = 0u;
            g_title_sfx_len = (uint32_t)(SYNTH_SAMPLE_RATE * 148u / 100u);
            g_title_sfx_lp = 0;
            g_title_sfx_hp = 0;
            g_title_sfx_lfsr = 0xACE1u;
            memset(g_title_sfx_ph, 0, sizeof(g_title_sfx_ph));
            break;
        case SFX_TITLE_CHIME:
            /* Lush rolled celestial G4-C5-G5-C6-G6 celesta-bell chord bathed in concert hall reverb */
            g_title_sfx_mode = 2u;
            g_title_sfx_pos = 0u;
            g_title_sfx_len = (uint32_t)(SYNTH_SAMPLE_RATE * 145u / 100u);
            memset(g_title_sfx_ph, 0, sizeof(g_title_sfx_ph));
            break;
        case SFX_SLEEP_JINGLE:
            /* Cozy 1.55s JRPG bed nap music-box celesta + harp lullaby bathed in concert hall reverb */
            g_title_sfx_mode = 3u;
            g_title_sfx_pos = 0u;
            g_title_sfx_len = (uint32_t)(SYNTH_SAMPLE_RATE * 155u / 100u);
            memset(g_title_sfx_ph, 0, sizeof(g_title_sfx_ph));
            break;
        default:
            break;
    }
    SDL_UnlockAudioDevice(g_audio_dev);
}

static bool g_bgm_paused = false;

static int32_t title_wt_sample(int inst, uint32_t ph) {
    uint32_t idx = (ph >> 24) & 255u;
    uint32_t frac = (ph >> 16) & 255u;
    int32_t s0 = g_bgm_wt[inst][idx];
    int32_t s1 = g_bgm_wt[inst][(idx + 1u) & 255u];
    return s0 + (((s1 - s0) * (int32_t)frac) >> 8);
}

static int32_t synth_step_title_cinematic(void) {
    if (g_title_sfx_mode == 0u || g_title_sfx_pos >= g_title_sfx_len) {
        g_title_sfx_mode = 0u;
        return 0;
    }
    const uint32_t pos = g_title_sfx_pos++;
    const double sr = (double)SYNTH_SAMPLE_RATE;
    const double t = (double)pos / sr;
    const double two32_sr = 4294967296.0 / sr;
    double out = 0.0;

    if (g_title_sfx_mode == 1u) {
        /* Act 1 (0.000..0.667s): Seismic sub-bass riser + sweeping wind rush + rising heroic strings/brass fifths + golden harp sparkle
         * Act 2 (0.667..1.480s): Thunderous timpani slam + orchestral crash cymbal + radiant 8-voice C-major brass & bell fanfare */
        const double t_imp = 0.667;
        const double dur = 1.480;

        /* 1. Sweeping turbulent astral wind rush + Act 2 crash cymbal */
        uint16_t bit = (uint16_t)(((g_title_sfx_lfsr >> 0) ^ (g_title_sfx_lfsr >> 2) ^
                                   (g_title_sfx_lfsr >> 3) ^ (g_title_sfx_lfsr >> 5)) & 1u);
        g_title_sfx_lfsr = (uint16_t)((g_title_sfx_lfsr >> 1) | (bit << 15));
        int32_t nraw = (int32_t)(g_title_sfx_lfsr & 0x7FFFu) - 16384;

        double w_prog = (t < t_imp) ? (t / t_imp) : (1.0 - (t - t_imp) / 0.45);
        if (w_prog < 0.0) w_prog = 0.0;
        int32_t w_alpha = (int32_t)(10.0 + 135.0 * (w_prog * w_prog));
        if (w_alpha > 200) w_alpha = 200;
        g_title_sfx_lp += ((nraw - g_title_sfx_lp) * w_alpha) >> 8;
        int32_t w_bp = g_title_sfx_lp - g_title_sfx_hp;
        g_title_sfx_hp += ((g_title_sfx_lp - g_title_sfx_hp) * 14) >> 8;
        double w_env = (t < 0.14) ? (t / 0.14) : (t < t_imp ? (0.55 + 0.45 * (t / t_imp)) : w_prog * w_prog);
        out += (double)w_bp * (0.28 * w_env);

        /* 2. Act 1 Seismic sub-bass riser (55 -> 130.81Hz) + rising strings/brass fifths */
        if (t < t_imp + 0.24) {
            double u = (t < t_imp) ? (t / t_imp) : 1.0;
            double u2 = u * u;
            double r_env = (t < 0.16) ? (t / 0.16) : (t < t_imp ? (0.48 + 0.52 * u) : (1.0 - (t - t_imp) / 0.24));
            if (r_env < 0.0) r_env = 0.0;
            static const double SW_F0[4] = {  55.00,  98.00, 146.83, 196.00 };
            static const double SW_F1[4] = { 130.81, 130.81, 196.00, 261.63 };
            static const double SW_G[4]  = {  0.22,   0.13,   0.12,   0.12  };
            for (int k = 0; k < 4; k++) {
                double f = SW_F0[k] + (SW_F1[k] - SW_F0[k]) * u2;
                g_title_sfx_ph[k] += (uint32_t)(f * two32_sr);
                int inst = (k == 0) ? BGM_INST_SINE : BGM_INST_STRINGS;
                out += (double)title_wt_sample(inst, g_title_sfx_ph[k]) * (SW_G[k] * r_env);
            }
        }

        /* 3. Act 1 Sparkling Golden Harp/Celesta Ascent (C5-D5-E5-G5-B5-C6) */
        static const double ARP_F[6] = { 523.25, 587.33, 659.25, 783.99, 987.77, 1046.50 };
        for (int k = 0; k < 6; k++) {
            double dt = t - (0.06 + (double)k * 0.092);
            if (dt >= 0.0 && dt < 0.52) {
                double e = (dt < 0.008) ? (dt / 0.008) : (1.0 - dt / 0.52);
                e *= e;
                g_title_sfx_ph[4 + k] += (uint32_t)(ARP_F[k] * two32_sr);
                int inst = (k & 1) ? BGM_INST_CELESTA : BGM_INST_HARP;
                out += (double)title_wt_sample(inst, g_title_sfx_ph[4 + k]) * (0.11 * e);
            }
        }

        /* 4. Act 2 (t >= 0.667s): Thunderous Timpani Slam + Crash Cymbal + Heroic C-Major Brass/Bell Fanfare! */
        if (t >= t_imp) {
            double dt = t - t_imp;
            double rem = 1.0 - (dt / (dur - t_imp));
            if (rem < 0.0) rem = 0.0;

            /* Thunderous timpani kettle pitch drop (124Hz -> 43.65Hz) */
            if (dt < 0.72) {
                double tu = dt / 0.28;
                if (tu > 1.0) tu = 1.0;
                double tf = 43.65 + (124.0 - 43.65) * (1.0 - tu) * (1.0 - tu);
                double te = (dt < 0.005) ? (dt / 0.005) : (1.0 - dt / 0.72);
                te *= te;
                g_title_sfx_ph[10] += (uint32_t)(tf * two32_sr);
                out += (double)title_wt_sample(BGM_INST_SINE, g_title_sfx_ph[10]) * (0.36 * te);
            }

            /* Shimmering high-passed crash cymbal burst */
            double cr_env = (dt < 0.008) ? (dt / 0.008) : (rem * rem);
            int32_t cym = nraw - g_title_sfx_lp;
            out += (double)cym * (0.18 * cr_env);

            /* Radiant 6-voice C-Major Brass & Bell Fanfare Bloom */
            static const double FAN_F[6] = { 130.81, 196.00, 261.63, 329.63, 392.00, 523.25 };
            static const double FAN_G[6] = {  0.15,   0.13,   0.14,   0.11,   0.13,   0.13  };
            double f_atk = (dt < 0.036) ? (dt / 0.036) : 1.0;
            double f_env = f_atk * rem * (0.35 + 0.65 * rem);
            for (int k = 0; k < 6; k++) {
                g_title_sfx_ph[11 + k] += (uint32_t)(FAN_F[k] * two32_sr);
                int inst = (k >= 4) ? BGM_INST_CELESTA : BGM_INST_BRASS;
                out += (double)title_wt_sample(inst, g_title_sfx_ph[11 + k]) * (FAN_G[k] * f_env);
            }
        }
    } else if (g_title_sfx_mode == 2u) {
        /* Lush Rolled Crystalline G4-C5-G5-C6-G6 Celesta-Bell Chord */
        static const double CH_F[5] = { 392.00, 523.25, 783.99, 1046.50, 1567.98 };
        static const double CH_G[5] = {  0.14,   0.16,   0.18,    0.15,    0.11  };
        for (int k = 0; k < 5; k++) {
            double dt = t - (double)k * 0.022;
            if (dt >= 0.0 && dt < 1.35) {
                double rem = 1.0 - dt / 1.35;
                double atk = (dt < 0.006) ? (dt / 0.006) : 1.0;
                double env_b = atk * rem * rem;
                double env_p = (dt < 0.34) ? (atk * (1.0 - dt / 0.34) * (1.0 - dt / 0.34)) : 0.0;
                g_title_sfx_ph[k] += (uint32_t)(CH_F[k] * two32_sr);
                g_title_sfx_ph[5 + k] += (uint32_t)(CH_F[k] * ((k < 3) ? 2.756 : 2.0) * two32_sr);
                out += (double)title_wt_sample(BGM_INST_CELESTA, g_title_sfx_ph[k]) * (CH_G[k] * env_b);
                out += (double)title_wt_sample(BGM_INST_SINE, g_title_sfx_ph[5 + k]) * (CH_G[k] * 0.36 * env_p);
            }
        }
    } else if (g_title_sfx_mode == 3u) {
        /* Cozy JRPG Bed Nap Lullaby: celesta music-box (E5->G5->C6->B5->A5->G5->E5) + soft harp (C4->E4->F4->C5) */
        static const double MEL_F[7] = { 659.25, 783.99, 1046.50, 987.77, 880.00, 783.99, 659.25 };
        static const double MEL_T[7] = { 0.00,   0.19,   0.38,    0.59,   0.79,   1.00,   1.20   };
        static const double MEL_D[7] = { 0.34,   0.34,   0.40,    0.36,   0.36,   0.36,   0.36   };
        static const double HRM_F[4] = { 261.63, 329.63, 349.23,  523.25 };
        static const double HRM_T[4] = { 0.00,   0.38,   0.79,    1.20   };
        static const double HRM_D[4] = { 0.48,   0.48,   0.48,    0.36   };
        for (int k = 0; k < 7; k++) {
            double dt = t - MEL_T[k];
            if (dt >= 0.0 && dt < MEL_D[k]) {
                double rem = 1.0 - dt / MEL_D[k];
                double atk = (dt < 0.006) ? (dt / 0.006) : 1.0;
                double env = atk * rem * rem;
                g_title_sfx_ph[k] += (uint32_t)(MEL_F[k] * two32_sr);
                out += (double)title_wt_sample(BGM_INST_CELESTA, g_title_sfx_ph[k]) * (0.34 * env);
            }
        }
        for (int k = 0; k < 4; k++) {
            double dt = t - HRM_T[k];
            if (dt >= 0.0 && dt < HRM_D[k]) {
                double rem = 1.0 - dt / HRM_D[k];
                double atk = (dt < 0.010) ? (dt / 0.010) : 1.0;
                double env = atk * rem * rem;
                g_title_sfx_ph[7 + k] += (uint32_t)(HRM_F[k] * two32_sr);
                out += (double)title_wt_sample(BGM_INST_HARP, g_title_sfx_ph[7 + k]) * (0.20 * env);
            }
        }
    }

    int32_t s = (int32_t)out;
    if (s > 24000) s = 24000;
    if (s < -24000) s = -24000;
    return s;
}

static void SDLCALL synth_audio_callback(void *userdata, Uint8 *stream, int len) {
    (void)userdata;
    int16_t *out = (int16_t *)stream;
    int samples = len / (int)sizeof(int16_t);

    for (int s = 0; s < samples; s++) {
        int32_t mix = 0;

        /* 1. Orchestral Background Music Sequencer (5 Acoustic Voices + Chamber Reverb) */
        if (!g_muted && !g_bgm_paused) {
            if (g_bgm.samples_to_next <= 0) {
                bgm_trigger_step();
            }
            g_bgm.samples_to_next--;
            g_bgm.vib_phase += 515000u; /* ~5.3Hz natural instrumental vibrato @ 44.1kHz */

            int32_t bgm_mix = 0;
            for (int c = 0; c < 5; c++) {
                BgmChannel *ch = &g_bgm.ch[c];
                if (ch->click_dc != 0) {
                    int32_t step_dc = (ch->click_dc >> 6);
                    if (step_dc == 0) step_dc = (ch->click_dc > 0) ? 1 : -1;
                    ch->click_dc -= step_dc;
                    bgm_mix += ch->click_dc;
                }
                if (ch->env_fp <= 0) {
                    ch->last_out = 0;
                    continue;
                }

                ch->note_age++;
                if (ch->atk_fp < 65536) {
                    ch->atk_fp += ch->atk_step;
                    if (ch->atk_fp > 65536) ch->atk_fp = 65536;
                }

                int32_t raw = 0;
                if (c == 3) {
                    /* Orchestral Percussion */
                    if (ch->drum_kind == 3u) {
                        /* Tuned Timpani: kettle pitch glides gently to bass tonic */
                        if (ch->phase_inc > ch->target_inc) {
                            uint32_t diff = ch->phase_inc - ch->target_inc;
                            ch->phase_inc -= (diff >> 10) + 60u;
                            if (ch->phase_inc < ch->target_inc) ch->phase_inc = ch->target_inc;
                        }
                        ch->phase_acc += ch->phase_inc;
                        uint32_t idx = ch->phase_acc >> 24;
                        uint32_t frac = (ch->phase_acc >> 16) & 255u;
                        const int16_t *wt = g_bgm_wt[BGM_INST_CELLO_BASS];
                        int32_t s0 = wt[idx];
                        int32_t s1 = wt[(idx + 1u) & 255u];
                        raw = s0 + (((s1 - s0) * (int32_t)frac) >> 8);
                    } else if (ch->drum_kind == 2u) {
                        /* Concert Snare: warm wooden shell + filtered snare wire rattle */
                        if (ch->phase_inc > ch->target_inc) {
                            ch->phase_inc -= 1400u;
                        }
                        ch->phase_acc += ch->phase_inc;
                        uint32_t idx = ch->phase_acc >> 24;
                        int32_t shell = g_bgm_wt[BGM_INST_FLUTE][idx];
                        /* Advance LFSR every sample for silky wire texture */
                        uint16_t bit = (uint16_t)(((ch->lfsr >> 0) ^ (ch->lfsr >> 2) ^ (ch->lfsr >> 3) ^ (ch->lfsr >> 5)) & 1u);
                        ch->lfsr = (uint16_t)((ch->lfsr >> 1) | (bit << 15));
                        int32_t wire = ((int32_t)(ch->lfsr & 0x7FFFu) - 16384);
                        raw = (shell * 4 + wire * 6) / 10;
                    } else {
                        /* Brushed Cymbal / Shaker: high-passed soft noise */
                        uint16_t bit = (uint16_t)(((ch->lfsr >> 0) ^ (ch->lfsr >> 2) ^ (ch->lfsr >> 3) ^ (ch->lfsr >> 5)) & 1u);
                        ch->lfsr = (uint16_t)((ch->lfsr >> 1) | (bit << 15));
                        int32_t n = ((int32_t)(ch->lfsr & 0x7FFFu) - 16384);
                        int32_t hp = n - ch->lp_state;
                        ch->lp_state += ((n - ch->lp_state) * 80) >> 8;
                        raw = hp;
                    }
                } else {
                    /* Melodic Acoustic Wavetable Voice */
                    uint32_t inc = ch->phase_inc;
                    if (ch->vibrato && ch->note_age > 3600u) {
                        /* Smooth delayed vibrato bloom (~80ms delay -> full depth by 220ms) */
                        uint32_t ramp = ch->note_age - 3600u;
                        if (ramp > 6000u) ramp = 6000u;
                        int32_t vib = HEARTH_SIN64[(g_bgm.vib_phase >> 26) & 63u];
                        int64_t depth = ((int64_t)inc * vib * (int64_t)ramp) / (6000LL * 22000LL);
                        inc = (uint32_t)((int64_t)inc + depth);
                    }
                    ch->phase_acc += inc;
                    const int16_t *wt = g_bgm_wt[ch->inst];
                    uint32_t idx  = ch->phase_acc >> 24;
                    uint32_t frac = (ch->phase_acc >> 16) & 255u;
                    int32_t s0 = wt[idx];
                    int32_t s1 = wt[(idx + 1u) & 255u];
                    raw = s0 + (((s1 - s0) * (int32_t)frac) >> 8);

                    if (ch->chorus) {
                        /* Dual-oscillator ensemble detune (+0.32%) for lush strings & brass */
                        uint32_t inc2 = inc + (inc >> 8) - (inc >> 10);
                        ch->phase_acc2 += inc2;
                        uint32_t idx2  = ch->phase_acc2 >> 24;
                        uint32_t frac2 = (ch->phase_acc2 >> 16) & 255u;
                        int32_t b0 = wt[idx2];
                        int32_t b1 = wt[(idx2 + 1u) & 255u];
                        int32_t raw2 = b0 + (((b1 - b0) * (int32_t)frac2) >> 8);
                        raw = (raw + raw2) >> 1;
                    }
                }

                /* Dynamic 1-pole acoustic body lowpass filter (warm sustain) */
                int32_t filtered;
                if (c == 3 && ch->drum_kind == 1u) {
                    filtered = raw; /* already high-passed brush */
                } else {
                    ch->lp_state += ((raw - ch->lp_state) * ch->lp_alpha) >> 8;
                    filtered = ch->lp_state;
                    if (ch->lp_alpha > ch->lp_min && (ch->note_age & 63u) == 0u) {
                        ch->lp_alpha--;
                    }
                }

                int32_t env = (int32_t)((((int64_t)ch->base_vol * ch->env_fp) >> 16) * ch->atk_fp >> 16);
                int32_t ch_out = (int32_t)(((int64_t)filtered * env) >> 15);
                ch->last_out = ch_out;
                bgm_mix += ch_out;

                ch->env_fp -= ch->gate ? ch->decay_fp : (ch->decay_fp * 4 + 28);
                if (ch->env_fp < 0) ch->env_fp = 0;
            }

            /* Mix any active Title Intro / Bed Nap Lullaby Voice into the same Concert Hall Reverb */
            if (g_title_sfx_mode == 3u) {
                bgm_mix = (bgm_mix * 3) >> 4; /* Gently duck room BGM (~18%) while sleep lullaby plays */
            }
            int32_t ts = (g_title_sfx_mode != 0u) ? synth_step_title_cinematic() : 0;

            /* Warm Wooden Concert Hall Chamber Reverb (3 prime taps + lowpass damping) */
            int32_t t1 = g_bgm_rev[(g_bgm_rev_idx - 1487u) & BGM_REV_MASK];
            int32_t t2 = g_bgm_rev[(g_bgm_rev_idx - 3167u) & BGM_REV_MASK];
            int32_t t3 = g_bgm_rev[(g_bgm_rev_idx - 5927u) & BGM_REV_MASK];
            int32_t hall = (t1 * 4 + t2 * 3 + t3 * 3) / 10;
            g_bgm_rev_lp += ((hall - g_bgm_rev_lp) * 76) >> 8;

            int32_t fb = bgm_mix + ts + ((g_bgm_rev_lp * 102) >> 8);
            if (fb > 30000) fb = 30000;
            if (fb < -30000) fb = -30000;
            g_bgm_rev[g_bgm_rev_idx] = (int16_t)fb;
            g_bgm_rev_idx = (g_bgm_rev_idx + 1u) & BGM_REV_MASK;

            mix += bgm_mix + ts + ((g_bgm_rev_lp * (int32_t)g_bgm.reverb_wet) >> 8);
        } else if (!g_muted && g_title_sfx_mode != 0u) {
            /* 1b. Epic Title Intro Cinematic Voice while BGM is paused (bathed in Concert Hall Chamber Reverb!) */
            int32_t ts = synth_step_title_cinematic();
            int32_t t1 = g_bgm_rev[(g_bgm_rev_idx - 1487u) & BGM_REV_MASK];
            int32_t t2 = g_bgm_rev[(g_bgm_rev_idx - 3167u) & BGM_REV_MASK];
            int32_t t3 = g_bgm_rev[(g_bgm_rev_idx - 5927u) & BGM_REV_MASK];
            int32_t hall = (t1 * 4 + t2 * 3 + t3 * 3) / 10;
            g_bgm_rev_lp += ((hall - g_bgm_rev_lp) * 84) >> 8;
            int32_t fb = ts + ((g_bgm_rev_lp * 118) >> 8);
            if (fb > 30000) fb = 30000;
            if (fb < -30000) fb = -30000;
            g_bgm_rev[g_bgm_rev_idx] = (int16_t)fb;
            g_bgm_rev_idx = (g_bgm_rev_idx + 1u) & BGM_REV_MASK;
            mix += ts + ((g_bgm_rev_lp * 135) >> 8);
        }

        /* 2. Foreground Sound Effects (8 Voices) */
        for (int i = 0; i < SYNTH_MAX_VOICES; i++) {
            SynthVoice *v = &g_voices[i];
            if (v->click_dc != 0) {
                int32_t step_dc = (v->click_dc >> 6);
                if (step_dc == 0) step_dc = (v->click_dc > 0) ? 1 : -1;
                v->click_dc -= step_dc;
                mix += v->click_dc;
            }
            if (!v->active) continue;
            if (v->samples_left <= 0) {
                v->click_dc += v->last_out;
                v->last_out = 0;
                v->active = false;
                continue;
            }
            uint32_t prev = v->phase_acc;
            v->phase_acc += v->phase_inc;
            int64_t next_inc = (int64_t)v->phase_inc + (int64_t)v->phase_slide;
            if (next_inc < 10000) next_inc = 10000;
            v->phase_inc = (uint32_t)next_inc;

            int32_t env = (v->volume * v->samples_left) / (v->total_samples > 0 ? v->total_samples : 1);
            /* Smooth attack ramp (5ms on soft sine/noise, 2ms on crisp retro UI tones) */
            int32_t elapsed = v->total_samples - v->samples_left;
            int32_t atk_smp = (v->wave == WAVE_SINE_SOFT || v->wave == WAVE_NOISE) ? 220 : 88;
            if (elapsed < atk_smp) {
                env = (env * elapsed) / atk_smp;
            }
            int32_t sample = 0;
            uint32_t top = v->phase_acc >> 24;

            if (v->wave == WAVE_VORTEX_SWIRL) {
                /* Swirling Doppler Vortex Tone: bell-shaped swell + 13.5Hz circular pitch warble! */
                int32_t total = (v->total_samples > 0) ? v->total_samples : 1;
                int32_t prog = (int32_t)(((int64_t)elapsed * 256) / total); /* 0..256 */
                int32_t bell = (prog < 128) ? (prog * 2) : ((256 - prog) * 2);
                if (bell > 256) bell = 256;
                uint32_t lfo_idx = (uint32_t)(((uint64_t)elapsed * 14u * 256u) / SYNTH_SAMPLE_RATE) & 255u;
                int32_t lfo_val = g_bgm_wt[BGM_INST_SINE][lfo_idx]; /* -32767..32767 */
                int64_t mod_inc = (int64_t)v->phase_inc + (((int64_t)v->phase_inc * lfo_val) >> 17);
                if (mod_inc < 10000) mod_inc = 10000;
                v->phase_acc = prev + (uint32_t)mod_inc;
                uint32_t st = v->phase_acc >> 24;
                int32_t sw = g_bgm_wt[BGM_INST_SINE][st] + (g_bgm_wt[BGM_INST_SINE][(st * 2u) & 255u] >> 2);
                int32_t venv = (v->volume * bell) >> 8;
                sample = (int32_t)(((int64_t)sw * venv) >> 15);
            } else if (v->wave == WAVE_VORTEX_WHOOSH) {
                /* Rushing Swept Wind Tunnel: continuous LFSR noise with rising-and-falling cutoff & bell swell! */
                int32_t total = (v->total_samples > 0) ? v->total_samples : 1;
                int32_t prog = (int32_t)(((int64_t)elapsed * 256) / total); /* 0..256 */
                int32_t bell = (prog < 140) ? ((prog * 256) / 140) : (((256 - prog) * 256) / 116);
                if (bell < 0) bell = 0;
                if (bell > 256) bell = 256;
                uint16_t bit = (uint16_t)(((v->lfsr >> 0) ^ (v->lfsr >> 2) ^ (v->lfsr >> 3) ^ (v->lfsr >> 5)) & 1u);
                v->lfsr = (uint16_t)((v->lfsr >> 1) | (bit << 15));
                int32_t raw_n = (int32_t)(((int32_t)(v->lfsr & 0x7FFFu) - 16384) * ((v->volume * bell) >> 8)) >> 14;
                /* Sweep filter cutoff from 14 -> 110 -> 18 across the whoosh for dramatic wind rush */
                int32_t alpha = 14 + ((bell * 96) >> 8);
                v->lp_state += ((raw_n - v->lp_state) * alpha) >> 8;
                /* Subtle 12Hz rushing turbulence tremolo */
                uint32_t tr_idx = (uint32_t)(((uint64_t)elapsed * 12u * 256u) / SYNTH_SAMPLE_RATE) & 255u;
                int32_t tr_mul = 216 + (g_bgm_wt[BGM_INST_SINE][tr_idx] >> 10);
                sample = (v->lp_state * tr_mul) >> 8;
            } else if (v->wave == WAVE_SQUARE50) {
                sample = (top < 128u) ? env : -env;
            } else if (v->wave == WAVE_SQUARE25) {
                sample = (top < 64u) ? env : -env;
            } else if (v->wave == WAVE_TRIANGLE) {
                int32_t tri = (top < 128u) ? (int32_t)top * 2 - 128 : (int32_t)(255u - top) * 2 - 128;
                sample = (tri * env) >> 7;
            } else if (v->wave == WAVE_SINE_SOFT) {
                /* Zero-crossing smooth sine + quadratic tail: 100% click-free warm thud! */
                int32_t qenv = (env * v->samples_left) / (v->total_samples > 0 ? v->total_samples : 1);
                int32_t s0 = g_bgm_wt[BGM_INST_SINE][top];
                int32_t s1 = g_bgm_wt[BGM_INST_SINE][(top + 1u) & 255u];
                uint32_t frac = (v->phase_acc >> 16) & 255u;
                int32_t sw = s0 + (((s1 - s0) * (int32_t)frac) >> 8);
                sample = (int32_t)(((int64_t)sw * qenv) >> 15);
            } else {
                /* Smooth continuous LFSR + warm low-pass (~500Hz): soft natural scuff/rustle, ZERO click! */
                if (v->phase_acc < prev || v->phase_inc >= (uint32_t)(((uint64_t)2000u << 32) / SYNTH_SAMPLE_RATE)) {
                    uint16_t bit = (uint16_t)(((v->lfsr >> 0) ^ (v->lfsr >> 2) ^ (v->lfsr >> 3) ^ (v->lfsr >> 5)) & 1u);
                    v->lfsr = (uint16_t)((v->lfsr >> 1) | (bit << 15));
                }
                int32_t raw_n = (int32_t)(((int32_t)(v->lfsr & 0x7FFFu) - 16384) * env) >> 14;
                v->lp_state += ((raw_n - v->lp_state) * 20) >> 8;
                sample = v->lp_state;
            }
            v->last_out = sample;
            mix += sample;
            v->samples_left--;
        }
        if (mix > 32767) mix = 32767;
        if (mix < -32768) mix = -32768;
        out[s] = (int16_t)mix;
    }
}

/* ============================================================================
 * 4. UNIFIED 60-COLOR CHRONO/MANA 16x16 SOFTWARE PPU TILE RENDERER
 *    Decodes pre-baked 4-subpalette pixel-art metatiles (BG1 + BG2 canopies)
 *    and renders living biome atmosphere (sunbeams, lantern halos, particles).
 * ============================================================================ */
static void draw_chrono_meta16(int sx, int sy, uint8_t meta_id, uint8_t anim_frame) {
#if CHRONO_META_COUNT < 256u
    if (meta_id >= CHRONO_META_COUNT) meta_id = T_GRASS;
#endif
    if (sx <= -16 || sy <= -16 || sx >= (int)g_ppu_w || sy >= (int)g_ppu_h) return;

    int8_t aslot = g_chrono_anim_lut[meta_id];
    const uint8_t *src = (aslot >= 0)
        ? SDL_CHRONO_ANIM_PX[(uint8_t)aslot][anim_frame & 3u]
        : SDL_CHRONO_PX[meta_id];
    const uint8_t *qpal = SDL_CHRONO_QPAL[meta_id];

    int y0 = (sy < 0) ? -sy : 0;
    int y1 = (sy + 16 > (int)g_ppu_h) ? ((int)g_ppu_h - sy) : 16;
    int x0 = (sx < 0) ? -sx : 0;
    int x1 = (sx + 16 > (int)g_ppu_w) ? ((int)g_ppu_w - sx) : 16;

    for (int ly = y0; ly < y1; ly++) {
        int qrow = (ly >= 8) ? 2 : 0;
        const uint32_t *pal_l = g_chrono_pal_argb[qpal[qrow]];
        const uint32_t *pal_r = g_chrono_pal_argb[qpal[qrow + 1]];
        const uint8_t *srow = src + ly * 8;
        uint32_t *drow = &g_fb[(sy + ly) * FB_MAX_W + sx];
        for (int lx = x0; lx < x1; lx++) {
            uint8_t byte_v = srow[lx >> 1];
            uint8_t cidx = (lx & 1) ? (byte_v & 15u) : ((byte_v >> 4) & 15u);
            if (cidx != 0u) {
                drow[lx] = (lx < 8) ? pal_l[cidx] : pal_r[cidx];
            }
        }
    }
}

static inline int atmos_tri_wave(int phase, int amp) {
    int p = phase & 255;
    int t = (p < 128) ? (p - 64) : (192 - p);
    return (t * amp) / 64;
}

static void render_sdl2_living_atmosphere(const HearthState *st, const HearthPpuPacket *ppu,
                                          int cam_x, int cam_y,
                                          int tx0, int ty0, int tx1, int ty1, int mw) {
    int w = (int)g_ppu_w;
    int h = (int)g_ppu_h;
    uint32_t fc = ppu->frame_count;
    uint8_t pal_id = ppu->terrain_pal_id;

    /* 1. Diagonal Dappled Sunbeams / Interior Window Light Shafts */
    if (!ppu->zone_is_dark && pal_id != 3u && pal_id != 5u) {
        uint32_t beam_col = 0xFFFFF4BAu;
        uint8_t beam_a = 22u;
        if (pal_id == 9u)                                    { beam_col = 0xFFFFE8A4u; beam_a = 23u; } /* Cottage window shafts */
        else if (ppu->has_outdoor_tod && ppu->time_of_day == 0u) { beam_col = 0xFFFFD4B8u; beam_a = 24u; } /* Dawn rose-gold */
        else if (ppu->has_outdoor_tod && ppu->time_of_day == 2u) { beam_col = 0xFFFFA866u; beam_a = 24u; } /* Copper dusk */
        else if (pal_id == 6u)                               { beam_col = 0xFFFFD4B8u; beam_a = 24u; }
        else if (pal_id == 7u)                               { beam_col = 0xFFFFA866u; beam_a = 24u; }
        else if (pal_id == 8u)                               { beam_col = 0xFF9CCCFFu; beam_a = 17u; }
        else if (pal_id == 14u)                              { beam_col = 0xFFDAF4FFu; beam_a = 19u; } /* Frost sparkle rays */

        int drift = atmos_tri_wave((int)(fc >> 1), 8);
        int beam_count = st->is_world_map ? 3 : 4;
        int span_w = w + 80;
        for (int i = 0; i < beam_count; i++) {
            int raw_x = i * 92 + 28 - (cam_x >> 2) + drift;
            int bx = ((raw_x % span_w) + span_w) % span_w - 30;
            int bw = 22 + (i & 1) * 14;
            for (int py = 0; py < h; py++) {
                int sl = (py * 54) / h;
                int x_start = bx + sl;
                int x_end = x_start + bw;
                if (x_start < 0) x_start = 0;
                if (x_end > w) x_end = w;
                for (int px = x_start; px < x_end; px++) {
                    put_px_blend(px, py, beam_col, beam_a);
                }
            }
        }
    }

    /* 2. Warm Glowing Lantern & Cozy Fireplace Halos */
    if (!st->is_world_map) {
        int flick = atmos_tri_wave((int)(fc * 3u), 3);
        bool dim_scene = ppu->zone_is_dark || (ppu->has_outdoor_tod && ppu->time_of_day >= 2u) ||
                         pal_id == 7u || pal_id == 8u || pal_id == 9u;
        uint8_t outer_a = dim_scene ? 34u : 18u;
        uint8_t inner_a = dim_scene ? 64u : 32u;
        for (int ty = ty0; ty <= ty1; ty++) {
            int row_off = ty * mw;
            for (int tx = tx0; tx <= tx1; tx++) {
                uint8_t tid = st->map_bg1[row_off + tx];
                if (tid == T_LANTERN_POST || tid == T_FIREPLACE) {
                    int lx = tx * HEARTH_TILE_SIZE + 8 - cam_x;
                    int ly = ty * HEARTH_TILE_SIZE + ((tid == T_FIREPLACE) ? 10 : 5) - cam_y;
                    int rad = ((tid == T_FIREPLACE) ? 28 : 22) + flick;
                    fill_ellipse_alpha(lx, ly, rad, rad, 0xFFFFAE48u, outer_a);
                    fill_ellipse_alpha(lx, ly, rad / 2, rad / 2, 0xFFFFEC96u, inner_a);
                }
            }
        }
    }

    /* 3. Biome-Specific Drifting 16-Bit Pixel Particles (Leaves, Petals, Fireflies, Snow, Embers) */
    bool is_snow     = (pal_id == 14u);
    bool is_volcano  = (pal_id == 16u);
    bool is_autumn   = (pal_id == 1u || pal_id == 6u);
    bool is_firefly  = (!is_snow && !is_volcano &&
                        (pal_id == 7u || pal_id == 8u || pal_id == 3u || pal_id == 5u || ppu->zone_is_dark));
    bool is_interior = (pal_id == 9u);
    int pcount = is_interior ? 8 : 14;

    for (int i = 0; i < pcount; i++) {
        int seed = (i * 73 + 19) & 255;
        int px, py;
        if (is_firefly) {
            int pulse = atmos_tri_wave((int)(fc * 2u) + i * 43, 100);
            if (pulse < -25) continue;
            int wx = seed * 7 + atmos_tri_wave((int)fc + i * 31, 18) - (cam_x * 3) / 5;
            int wy = seed * 5 + atmos_tri_wave((int)fc + i * 47 + 64, 14) - (cam_y * 3) / 5;
            px = ((wx % w) + w) % w;
            py = ((wy % h) + h) % h;
            fill_rect_alpha(px, py, 2, 2, (pulse > 35) ? 0xFFFFF6A8u : 0xFFF4C64Cu,
                            (pulse > 35) ? 235u : 165u);
        } else if (is_volcano) {
            int wx = seed * 9 + atmos_tri_wave((int)(fc * 2u) + i * 29, 10) - (cam_x * 2) / 5;
            int wy = seed * 5 - (int)((fc * (uint32_t)(5 + (i & 3))) >> 3) - (cam_y * 2) / 5;
            px = ((wx % w) + w) % w;
            py = ((wy % h) + h) % h;
            fill_rect_px(px, py, 2, 1, (i & 1) ? 0xFFFF9A34u : 0xFFFFE468u);
        } else if (is_snow) {
            int wx = seed * 9 + (int)(fc >> 2) + atmos_tri_wave((int)fc + i * 23, 8) - (cam_x * 2) / 5;
            int wy = seed * 5 + (int)((fc * (uint32_t)(4 + (i & 3))) >> 3) - (cam_y * 2) / 5;
            px = ((wx % w) + w) % w;
            py = ((wy % h) + h) % h;
            fill_rect_px(px, py, 2, 2, (i & 1) ? 0xFFFFFFFFu : 0xFFC8ECFFu);
        } else if (is_autumn) {
            int wx = seed * 9 + (int)((fc * (uint32_t)(3 + (i & 1))) >> 3)
                     + atmos_tri_wave((int)(fc * 2u) + i * 19, 10) - (cam_x >> 1);
            int wy = seed * 5 + (int)((fc * (uint32_t)(3 + (i & 3))) >> 3) - (cam_y >> 1);
            px = ((wx % w) + w) % w;
            py = ((wy % h) + h) % h;
            int flip = ((int)(fc >> 4) + i) & 1;
            uint32_t lcol = (i % 3 == 0) ? 0xFFD8402Cu : ((i % 3 == 1) ? 0xFFF29A34u : 0xFFF8CE52u);
            fill_rect_px(px, py, flip ? 3 : 2, flip ? 2 : 3, lcol);
        } else if (is_interior) {
            int wx = seed * 7 + atmos_tri_wave((int)(fc >> 1) + i * 37, 12) - (cam_x >> 2);
            int wy = seed * 5 + (int)(fc >> 3) - (cam_y >> 2);
            px = ((wx % w) + w) % w;
            py = ((wy % h) + h) % h;
            put_px_blend(px, py, 0xFFFFF0B8u, 150u);
        } else {
            /* Sunlit meadow blossom petals & golden pollen */
            int wx = seed * 9 + (int)(fc >> 2) + atmos_tri_wave((int)fc + i * 27, 9) - (cam_x >> 1);
            int wy = seed * 5 + (int)((fc * (uint32_t)(2 + (i & 1))) >> 3) - (cam_y >> 1);
            px = ((wx % w) + w) % w;
            py = ((wy % h) + h) % h;
            uint32_t pcol = (i % 3 == 0) ? 0xFFFFF4DCu : ((i % 3 == 1) ? 0xFFFFCBE0u : 0xFFFCEB8Bu);
            fill_rect_alpha(px, py, 2, 1, pcol, 200u);
        }
    }
}

/* ============================================================================
 * 5. SOFTWARE OAM SPRITE RENDERER (16-Bit Characters, Familiars, Boss & Props)
 * ============================================================================ */
static void spr_box(int ox, int oy, int rx, int ry, int rw, int rh,
                    uint32_t col, bool flip_x, bool flash_white,
                    int16_t sx_fp, int16_t sy_fp) {
    uint32_t c = flash_white ? 0xFFFFFFFFu : col;
    int px0 = flip_x ? -(rx + rw) : rx;
    int px1 = px0 + rw;
    int x0 = ox + ((px0 * sx_fp) >> 8);
    int x1 = ox + ((px1 * sx_fp) >> 8);
    int y0 = oy + ((ry * sy_fp) >> 8);
    int y1 = oy + (((ry + rh) * sy_fp) >> 8);
    if (x1 <= x0) x1 = x0 + 1;
    if (y1 <= y0) y1 = y0 + 1;
    fill_rect_px(x0, y0, x1 - x0, y1 - y0, c);
}

static inline uint8_t hex_char_to_idx(char ch) {
    if (ch >= '1' && ch <= '9') return (uint8_t)(ch - '0');
    if (ch >= 'a' && ch <= 'f') return (uint8_t)(10 + (ch - 'a'));
    if (ch >= 'A' && ch <= 'F') return (uint8_t)(10 + (ch - 'A'));
    return 0u;
}

static void draw_pixel_art(const char *const *rows, int nrows, int ox, int oy,
                           int anchor_x, int anchor_y, uint8_t pal_idx,
                           bool flip_x, bool flash_white,
                           int16_t sx_fp, int16_t sy_fp) {
    if (nrows <= 0 || !rows[0]) return;
    int ncols = (int)strlen(rows[0]);
    for (int r = 0; r < nrows; r++) {
        const char *line = rows[r];
        for (int c = 0; c < ncols; c++) {
            uint8_t idx = hex_char_to_idx(line[c]);
            if (idx == 0u) continue;
            uint32_t col = flash_white ? 0xFFFFFFFFu : pal_col(pal_idx, idx);
            int rx = flip_x ? (anchor_x - 1 - c) : (c - anchor_x);
            int ry = r - anchor_y;
            if (sx_fp == FP_ONE && sy_fp == FP_ONE) {
                put_px(ox + rx, oy + ry, col);
            } else {
                int x0 = ox + ((rx * sx_fp) >> 8);
                int x1 = ox + (((rx + 1) * sx_fp) >> 8);
                int y0 = oy + ((ry * sy_fp) >> 8);
                int y1 = oy + (((ry + 1) * sy_fp) >> 8);
                if (x1 <= x0) x1 = x0 + 1;
                if (y1 <= y0) y1 = y0 + 1;
                fill_rect_px(x0, y0, x1 - x0, y1 - y0, col);
            }
        }
    }
}

static void draw_indexed_buf(const uint8_t *buf, int bw, int bh,
                             int ox, int oy, int anchor_x, int anchor_y,
                             uint8_t pal_idx, bool flip_x, bool flash_white,
                             int16_t sx_fp, int16_t sy_fp) {
    for (int y = 0; y < bh; y++) {
        int ry = y - anchor_y;
        int y0 = oy + ((ry * sy_fp) >> 8);
        int y1 = oy + (((ry + 1) * sy_fp) >> 8);
        if (y1 <= y0) y1 = y0 + 1;
        for (int x = 0; x < bw; x++) {
            uint8_t idx = buf[y * bw + x];
            if (idx == 0u) continue;
            uint32_t col = flash_white ? 0xFFFFFFFFu : pal_col(pal_idx, idx);
            int rx = flip_x ? (anchor_x - 1 - x) : (x - anchor_x);
            int x0 = ox + ((rx * sx_fp) >> 8);
            int x1 = ox + (((rx + 1) * sx_fp) >> 8);
            if (x1 <= x0) x1 = x0 + 1;
            fill_rect_px(x0, y0, x1 - x0, y1 - y0, col);
        }
    }
}

static void draw_oam_sprite(const HearthOamSprite *o, int ox, int oy, uint32_t frame) {
    bool flip  = (o->flags & OAM_FLAG_FLIP_X) != 0;
    bool flash = (o->flags & OAM_FLAG_FLASH_WHITE) != 0;
    int16_t sx = o->scale_x_fp ? o->scale_x_fp : FP_ONE;
    int16_t sy = o->scale_y_fp ? o->scale_y_fp : FP_ONE;

    if ((o->flags & OAM_FLAG_SHADOW) && o->sprite_id != SPR_RAFT) {
        int r = (o->sprite_id == SPR_LOCOMOTIVE) ? 22
              : (o->sprite_id == SPR_BOSS_BRIAR || o->sprite_id == SPR_BOSS_MUCKMAW || o->sprite_id == SPR_BOSS_IRONFANG || o->sprite_id == SPR_ENEMY_SANDWORM) ? 15
              : (o->sprite_id == SPR_HOLLOW_OAK) ? 12
              : (o->sprite_id == SPR_PIP || o->sprite_id == SPR_PET_MILO || o->sprite_id == SPR_BOBBER) ? 4 : 6;
        int sh_y = (o->sprite_id == SPR_PIP) ? ((int)o->sort_y + 1) : (oy + 1);
        fill_ellipse_alpha(ox, sh_y, r, 3, 0xFF10141Au, 115);
    }

    /* Heart-Mending Aura Rings */
    if (o->aura == AURA_RADIANT_COURAGE) {
        int pulse = 10 + (((int)frame >> 3) & 3);
        draw_circle_outline(ox, oy - 7, pulse, pal_col(1, 10));
        draw_circle_outline(ox, oy - 7, pulse - 2, pal_col(1, 11));
    } else if (o->aura == AURA_HOLLOW_FEAR) {
        int pulse = 9 + (((int)frame >> 4) & 2);
        draw_circle_outline(ox, oy - 7, pulse, pal_col(3, 3));
    }

    int step = (int)(o->frame & 3u);
    int bob = (step == 1 || step == 3) ? -1 : 0;

    switch (o->sprite_id) {
        case SPR_HERO: {
            /* Expressive 16x24 JRPG Hero Rowan (4 dirs x 12 poses: walk, blink, dash, battle!) */
            static uint8_t s_hero_buf[384];
            hearth_bake_rowan_16x24(s_hero_buf, o->dir, o->frame);
            draw_indexed_buf(s_hero_buf, 16, 24, ox, oy, 8, 24, 1, false, flash, sx, sy);
            break;
        }
        case SPR_PIP: {
            /* Petite ~11x13 Bouncy Garden-Gnome Pip (zero wings, Oliver & Mr. Drippy scale!) */
            static uint8_t s_pip_buf[256];
            hearth_bake_pip_16x16(s_pip_buf, o->frame);
            fill_ellipse_alpha(ox, oy - 4, 7, 6, pal_col(1, 10), 42);
            draw_indexed_buf(s_pip_buf, 16, 16, ox, oy, 8, 16, 1, flip, flash, sx, sy);
            break;
        }
        case SPR_FAMILIAR_BRAMBLE: {
            draw_pixel_art(BRAMBLE_ART, 13, ox, oy + bob, 10, 13, 1, flip, flash, sx, sy);
            break;
        }
        case SPR_FAMILIAR_LUMINA: {
            int fy = -3 + (HEARTH_SIN64[(frame >> 1) & 63u] >> 6);
            fill_ellipse_alpha(ox, oy + fy - 6, 9, 6, pal_col(1, 13), 48);
            draw_pixel_art(LUMINA_ART, 12, ox, oy + fy, 10, 12, 1, flip, flash, sx, sy);
            break;
        }
        case SPR_NPC_ELDER:
        case SPR_NPC_CLARA:
        case SPR_NPC_GUARD:
        case SPR_NPC_TOWNSFOLK:
        case SPR_NPC_MARA:
        case SPR_NPC_BARNABY:
        case SPR_NPC_MAPLE:
        case SPR_NPC_JASPER:
        case SPR_NPC_TESSA:
        case SPR_NPC_CORIN:
        case SPR_NPC_SENTINEL:
        case SPR_NPC_SHIPWRIGHT: {
            /* Tall 16x24 Adult Cast (Grandma Mara, Elder Wren, Clara, Guard Bram & Townsfolk) */
            static uint8_t s_npc_buf[384];
            hearth_bake_npc_16x24(s_npc_buf, o->sprite_id, (uint8_t)((frame >> 4) & 1u));
            draw_indexed_buf(s_npc_buf, 16, 24, ox, oy, 8, 24, 2, flip, flash, sx, sy);
            break;
        }
        case SPR_ENEMY_GLOOMCAP: {
            draw_pixel_art(GLOOMCAP_ART, 11, ox, oy + bob, 10, 11, 3, flip, flash, sx, sy);
            break;
        }
        case SPR_ENEMY_THORNLING: {
            draw_pixel_art(THORNLING_ART, 11, ox, oy + bob, 10, 11, 3, flip, flash, sx, sy);
            break;
        }
        case SPR_ENEMY_DUSK_MOTH: {
            int fy = -4 + (HEARTH_SIN64[(frame >> 1) & 63u] >> 5);
            const char *const *mf = ((frame >> 2) & 1u) ? DUSK_MOTH_F1 : DUSK_MOTH_F0;
            draw_pixel_art(mf, 7, ox, oy + fy, 11, 7, 3, flip, flash, sx, sy);
            break;
        }
        case SPR_BOSS_BRIAR: {
            int b = ((frame >> 4) & 1u) ? -1 : 0;
            draw_pixel_art(BOSS_BRIAR_ART, 21, ox, oy + b, 16, 21, 3, flip, flash, sx, sy);
            /* Pulsing heart rune core */
            if ((frame >> 3) & 1u) {
                fill_ellipse_alpha(ox, oy - 9 + b, 5, 4, pal_col(3, 15), 110);
            }
            break;
        }
        case SPR_WINDMILL_BLADES: {
            int ang = (int)((o->rot_deg * 64u) / 360u) & 63;
            for (int arm = 0; arm < 4; arm++) {
                int a = (ang + arm * 16) & 63;
                int ca = HEARTH_SIN64[(a + 16) & 63];
                int sa = HEARTH_SIN64[a];
                int ex = ox + (ca * 22) / 127;
                int ey = oy + (sa * 22) / 127;
                draw_line_px(ox, oy, ex, ey, pal_col(0, 6));
                draw_line_px(ox + 1, oy, ex + 1, ey, pal_col(0, 8));
                int px = ox + (ca * 14) / 127 - (sa * 5) / 127;
                int py = oy + (sa * 14) / 127 + (ca * 5) / 127;
                int mx = ox + (ca * 8) / 127 - (sa * 4) / 127;
                int my = oy + (sa * 8) / 127 + (ca * 4) / 127;
                draw_line_px(px, py, ex, ey, pal_col(2, 15));
                draw_line_px(mx, my, px, py, pal_col(2, 14));
            }
            fill_rect_px(ox - 2, oy - 2, 5, 5, pal_col(0, 6));
            fill_rect_px(ox - 1, oy - 1, 3, 3, pal_col(1, 10));
            break;
        }
        case SPR_WAYSTONE: {
            int fy = (HEARTH_SIN64[(frame >> 2) & 63u] >> 6);
            spr_box(ox, oy, -5, -7, 10, 7, pal_col(0, 10), flip, flash, sx, sy);
            spr_box(ox, oy, -4, -6,  8, 5, pal_col(0, 11), flip, flash, sx, sy);
            fill_ellipse_alpha(ox, oy - 13 + fy, 7, 7, pal_col(3, 15), 70);
            draw_pixel_art(WAYSTONE_CRYSTAL, 9, ox, oy - 8 + fy, 8, 9, 3, flip, flash, sx, sy);
            break;
        }
        case SPR_CHEST: {
            const char *const *ch = (o->frame > 0) ? CHEST_OPEN : CHEST_CLOSED;
            draw_pixel_art(ch, 10, ox, oy, 8, 10, 2, flip, flash, sx, sy);
            break;
        }
        case SPR_EMOTE_BANG:
        case SPR_EMOTE_HEART:
        case SPR_EMOTE_QUESTION: {
            fill_rect_px(ox - 6, oy - 12, 12, 11, 0xFFFFF8E8u);
            draw_rect_outline(ox - 6, oy - 12, 12, 11, 0xFF1F171Au);
            const char *sym = (o->sprite_id == SPR_EMOTE_BANG) ? "!"
                            : (o->sprite_id == SPR_EMOTE_HEART) ? "+" : "?";
            uint32_t col = (o->sprite_id == SPR_EMOTE_HEART) ? 0xFFE04E4Eu : 0xFFE8A020u;
            draw_text(ox - 2, oy - 10, sym, col, false);
            break;
        }
        case SPR_EMOTE_SPARK: {
            int sy_c = oy - 6;
            int big = (((int)frame >> 3) & 1) == 0;
            int arm = big ? 4 : 3;
            fill_ellipse_alpha(ox, sy_c, arm + 1, arm + 1, 0xFFF5B841u, 72);
            draw_line_px(ox - arm, sy_c, ox + arm, sy_c, 0xFFF7C948u);
            draw_line_px(ox, sy_c - arm, ox, sy_c + arm, 0xFFF7C948u);
            if (!big) {
                put_px(ox - 2, sy_c - 2, 0xFFE8A020u);
                put_px(ox + 2, sy_c - 2, 0xFFE8A020u);
                put_px(ox - 2, sy_c + 2, 0xFFE8A020u);
                put_px(ox + 2, sy_c + 2, 0xFFE8A020u);
            }
            fill_rect_px(ox - 1, sy_c - 1, 3, 3, 0xFFFFF2A6u);
            put_px(ox, sy_c, 0xFFFFFFFFu);
            break;
        }
        case SPR_HEART_ORB: {
            int pulse = 6 + (((int)frame >> 3) & 2);
            fill_ellipse_alpha(ox, oy, pulse + 2, pulse + 2, pal_col(1, 10), 100);
            fill_ellipse_alpha(ox, oy, pulse, pulse, pal_col(1, 11), 165);
            fill_rect_px(ox - 2, oy - 2, 4, 4, 0xFFFFFFFFu);
            break;
        }
        case SPR_CHEST_OPEN: {
            draw_pixel_art(CHEST_OPEN, 10, ox, oy, 8, 10, 2, flip, flash, sx, sy);
            break;
        }
        case SPR_NPC_MOUSE: {
            /* Anthropomorphic Mouse Folk (round pink-lined ears, whiskered snout, tailored vest) */
            spr_box(ox, oy, -7, -15, 5, 5, 0xFF9EA2B0u, flip, flash, sx, sy);
            spr_box(ox, oy, -6, -14, 3, 3, 0xFFE8A4B4u, flip, flash, sx, sy);
            spr_box(ox, oy,  2, -15, 5, 5, 0xFF9EA2B0u, flip, flash, sx, sy);
            spr_box(ox, oy,  3, -14, 3, 3, 0xFFE8A4B4u, flip, flash, sx, sy);
            spr_box(ox, oy, -4, -12, 8, 6, 0xFFC2C6D2u, flip, flash, sx, sy);
            spr_box(ox, oy, -2, -10, 1, 2, 0xFF18141Cu, flip, flash, sx, sy);
            spr_box(ox, oy,  1, -10, 1, 2, 0xFF18141Cu, flip, flash, sx, sy);
            spr_box(ox, oy, -1,  -8, 2, 1, 0xFFE87E94u, flip, flash, sx, sy);
            spr_box(ox, oy, -5,  -6, 10, 5, 0xFFB84C3Eu, flip, flash, sx, sy);
            spr_box(ox, oy, -2,  -6,  4, 4, 0xFFF5D88Cu, flip, flash, sx, sy);
            spr_box(ox, oy, -4,  -1,  3, 2, 0xFF523426u, flip, flash, sx, sy);
            spr_box(ox, oy,  1,  -1,  3, 2, 0xFF523426u, flip, flash, sx, sy);
            break;
        }
        case SPR_NPC_PIG: {
            /* Anthropomorphic Pig Knight / Merchant (pink snout, sturdy iron breastplate & tunic) */
            spr_box(ox, oy, -6, -15, 3, 3, 0xFFE698A2u, flip, flash, sx, sy);
            spr_box(ox, oy,  3, -15, 3, 3, 0xFFE698A2u, flip, flash, sx, sy);
            spr_box(ox, oy, -5, -13, 10, 7, 0xFFF4B6B8u, flip, flash, sx, sy);
            spr_box(ox, oy, -3, -11, 1, 2, 0xFF18141Cu, flip, flash, sx, sy);
            spr_box(ox, oy,  2, -11, 1, 2, 0xFF18141Cu, flip, flash, sx, sy);
            spr_box(ox, oy, -2,  -9, 4, 3, 0xFFE07C8Cu, flip, flash, sx, sy);
            spr_box(ox, oy, -1,  -8, 1, 1, 0xFF58222Cu, flip, flash, sx, sy);
            spr_box(ox, oy,  1,  -8, 1, 1, 0xFF58222Cu, flip, flash, sx, sy);
            spr_box(ox, oy, -6,  -6, 12, 6, 0xFF6A7084u, flip, flash, sx, sy);
            spr_box(ox, oy, -4,  -5,  8, 2, 0xFFE8B84Cu, flip, flash, sx, sy);
            spr_box(ox, oy, -5,   0,  4, 2, 0xFF3E2620u, flip, flash, sx, sy);
            spr_box(ox, oy,  1,   0,  4, 2, 0xFF3E2620u, flip, flash, sx, sy);
            break;
        }
        case SPR_NPC_SHADOW_GRAN: {
            /* Tall 16x24 Shadow Grandma — Dark Hooded Cloak, Silver Bun & Glowing Lavender Eyes */
            static uint8_t s_sg_buf[384];
            int sw = ((frame >> 4) & 1u) ? -1 : 0;
            fill_ellipse_alpha(ox, oy - 11 + sw, 11, 12, 0xFF4C2278u, 70);
            hearth_bake_npc_16x24(s_sg_buf, SPR_NPC_SHADOW_GRAN, 0u);
            draw_indexed_buf(s_sg_buf, 16, 24, ox, oy + sw, 8, 24, 3, flip, flash, sx, sy);
            break;
        }
        case SPR_PET_MILO: {
            /* Mido — Amber Mountain Fox-Kit with Pointed Dark-Tipped Ears, Crimson Scarf & Brass Bell */
            int hb = ((frame >> 3) & 1u) ? -1 : 0;
            /* Bushy cream-tipped fox tail */
            spr_box(ox, oy + hb, -8, -8, 4, 3, 0xFFD86C28u, flip, flash, sx, sy);
            spr_box(ox, oy + hb, -9, -9, 3, 2, 0xFFFBF3E4u, flip, flash, sx, sy);
            /* Body & cream chest tuft */
            spr_box(ox, oy + hb, -4, -7, 8, 5, 0xFFE47B32u, flip, flash, sx, sy);
            spr_box(ox, oy + hb,  1, -6, 3, 3, 0xFFFBF3E4u, flip, flash, sx, sy);
            /* Fox head + pointed dark-tipped ears */
            spr_box(ox, oy + hb,  1, -11, 6, 5, 0xFFE88238u, flip, flash, sx, sy);
            spr_box(ox, oy + hb,  1, -14, 2, 3, 0xFFC2521Cu, flip, flash, sx, sy);
            spr_box(ox, oy + hb,  5, -14, 2, 3, 0xFFC2521Cu, flip, flash, sx, sy);
            spr_box(ox, oy + hb,  1, -14, 2, 1, 0xFF3A2018u, flip, flash, sx, sy);
            spr_box(ox, oy + hb,  5, -14, 2, 1, 0xFF3A2018u, flip, flash, sx, sy);
            spr_box(ox, oy + hb,  3,  -9, 3, 2, 0xFFFBF3E4u, flip, flash, sx, sy);
            spr_box(ox, oy + hb,  4, -10, 1, 1, 0xFF18141Cu, flip, flash, sx, sy);
            spr_box(ox, oy + hb,  6,  -9, 1, 1, 0xFF18141Cu, flip, flash, sx, sy);
            /* Crimson scarf & bright brass collar bell */
            spr_box(ox, oy + hb,  0,  -7, 5, 2, 0xFFC8343Cu, flip, flash, sx, sy);
            spr_box(ox, oy + hb,  2,  -6, 2, 2, 0xFFFFE066u, flip, flash, sx, sy);
            /* Dark fox paws */
            spr_box(ox, oy,      -3,  -2, 2, 2, 0xFF4A2416u, flip, flash, sx, sy);
            spr_box(ox, oy,       2,  -2, 2, 2, 0xFF4A2416u, flip, flash, sx, sy);
            break;
        }
        case SPR_ENEMY_RAT: {
            const char *const *rf = ((frame >> 3) & 1u) ? RAT_F1 : RAT_F0;
            draw_pixel_art(rf, 13, ox, oy + bob, 10, 12, 3, flip, flash, sx, sy);
            break;
        }
        case SPR_ENEMY_SLIME: {
            const char *const *sf = ((frame >> 3) & 1u) ? SLIME_F1 : SLIME_F0;
            draw_pixel_art(sf, 13, ox, oy, 9, 12, 3, flip, flash, sx, sy);
            break;
        }
        case SPR_ENEMY_BOAR: {
            draw_pixel_art(BOAR_F0, 20, ox, oy + bob, 11, 20, 3, flip, flash, sx, sy);
            break;
        }
        case SPR_BOSS_MUCKMAW: {
            int b = ((frame >> 3) & 1u) ? -1 : 0;
            draw_pixel_art(BOSS_MUCKMAW_F0, 24, ox, oy + b, 16, 23, 3, flip, flash, sx, sy);
            break;
        }
        case SPR_BOSS_IRONFANG: {
            int b = ((frame >> 4) & 1u) ? -1 : 0;
            draw_pixel_art(BOSS_IRONFANG_F0, 26, ox, oy + b, 16, 25, 3, flip, flash, sx, sy);
            break;
        }
        case SPR_HOLLOW_OAK: {
            /* Miniature Great Hollow Oak Gateway (Windmill Hamlet & Evertale Globe — gnarled roots, lush crown, glowing arch) */
            int pulse = ((int)frame >> 4) & 1;
            /* Sprawling flared buttress roots & cast ground shadow */
            fill_ellipse_alpha(ox, oy + 1, 18, 5, 0xFF1A281Cu, 150);
            spr_box(ox, oy, -16, -4, 32, 5, 0xFF281A14u, flip, flash, sx, sy);
            spr_box(ox, oy, -15, -3,  7, 3, 0xFF6B4228u, flip, flash, sx, sy);
            spr_box(ox, oy,   8, -3,  7, 3, 0xFF6B4228u, flip, flash, sx, sy);
            /* Colossal gnarled furrowed trunk & branching shoulders */
            spr_box(ox, oy, -12, -19, 24, 18, 0xFF281A14u, flip, flash, sx, sy);
            spr_box(ox, oy, -11, -18, 22, 16, 0xFF5A3722u, flip, flash, sx, sy);
            spr_box(ox, oy,  -9, -18,  4, 15, 0xFF7E4F30u, flip, flash, sx, sy);
            spr_box(ox, oy,   5, -18,  4, 15, 0xFF7E4F30u, flip, flash, sx, sy);
            spr_box(ox, oy, -10, -17,  2, 13, 0xFFA67248u, flip, flash, sx, sy);
            spr_box(ox, oy,   7, -17,  2, 13, 0xFFA67248u, flip, flash, sx, sy);
            /* Tall pointed luminous hollow archway (NO face!) */
            fill_ellipse_alpha(ox, oy - 7, 6, 8, 0xFF1B1418u, 255);
            fill_ellipse_alpha(ox, oy - 7, 5 + pulse, 7, 0xFFF4B844u, 200);
            fill_ellipse_alpha(ox, oy - 7, 3, 5, 0xFFFFF4C0u, 245);
            /* Multi-tiered billowing ancient oak canopy crown */
            fill_ellipse_alpha(ox - 11, oy - 21,  9, 7, 0xFF1B3324u, 255);
            fill_ellipse_alpha(ox + 11, oy - 21,  9, 7, 0xFF1B3324u, 255);
            fill_ellipse_alpha(ox,      oy - 25, 16, 9, 0xFF1B3324u, 255);
            fill_ellipse_alpha(ox - 10, oy - 22,  8, 6, 0xFF346A3Eu, 255);
            fill_ellipse_alpha(ox + 10, oy - 22,  8, 6, 0xFF346A3Eu, 255);
            fill_ellipse_alpha(ox,      oy - 26, 15, 8, 0xFF3E7C44u, 255);
            fill_ellipse_alpha(ox - 7,  oy - 25,  7, 5, 0xFF64A452u, 255);
            fill_ellipse_alpha(ox + 7,  oy - 25,  7, 5, 0xFF64A452u, 255);
            fill_ellipse_alpha(ox,      oy - 29, 10, 5, 0xFF88C464u, 255);
            fill_ellipse_alpha(ox - 2,  oy - 31,  5, 2, 0xFFC2E682u, 255);
            break;
        }
        case SPR_BOBBER: {
            /* Fishing Bobber (red/white float + water ripples) */
            int boby = ((frame >> 3) & 1u) ? 1 : 0;
            draw_circle_outline(ox, oy + boby, 6 + (((int)frame >> 3) & 3), 0xFF9AD8F4u);
            fill_rect_px(ox - 2, oy - 4 + boby, 4, 3, 0xFFE84848u);
            fill_rect_px(ox - 2, oy - 1 + boby, 4, 2, 0xFFFFF8E8u);
            break;
        }
        /* Tall 16x24 Alderbrook NPCs (Townsfolk, Mara, Barnaby, Maple, Jasper) handled above */
        case SPR_LOCOMOTIVE: {
            /* Alderbrook Mountain Steam Locomotive (48x28 idling brass & iron engine) */
            int chug = ((frame >> 4) & 1u) ? -1 : 0;
            /* Animated chimney steam plume */
            int puff = (int)((frame >> 2) & 7u);
            fill_ellipse_alpha(ox - 16 - (puff >> 1), oy - 26 - puff, 4 + (puff >> 2), 3, 0xFFEAF0F6u, (uint8_t)(175 - puff * 16));
            fill_ellipse_alpha(ox - 14, oy - 23 - (puff >> 1), 3, 2, 0xFFFFFFFFu, 190);
            /* Iron cowcatcher & smokestack */
            spr_box(ox, oy + chug, -24,  -7,  6,  6, 0xFF3A3E4Au, flip, flash, sx, sy);
            spr_box(ox, oy + chug, -19, -22,  5,  8, 0xFF2C303Cu, flip, flash, sx, sy);
            spr_box(ox, oy + chug, -20, -23,  7,  2, 0xFFE8B84Cu, flip, flash, sx, sy);
            /* Main dark-emerald & iron boiler with brass bands */
            spr_box(ox, oy + chug, -20, -15, 26, 10, 0xFF283E3Au, flip, flash, sx, sy);
            spr_box(ox, oy + chug, -18, -14, 22,  3, 0xFF3E5E54u, flip, flash, sx, sy);
            spr_box(ox, oy + chug, -11, -18,  6,  4, 0xFFE8B84Cu, flip, flash, sx, sy); /* Brass dome */
            spr_box(ox, oy + chug,  -2, -15,  2, 10, 0xFFE8B84Cu, flip, flash, sx, sy);
            /* Warm lit engineer's cab */
            spr_box(ox, oy + chug,   6, -21, 16, 16, 0xFF6A2E34u, flip, flash, sx, sy);
            spr_box(ox, oy + chug,   4, -23, 20,  3, 0xFF262A34u, flip, flash, sx, sy);
            spr_box(ox, oy + chug,  10, -18,  8,  6, 0xFFFFE498u, flip, flash, sx, sy);
            /* Warm headlamp glow */
            fill_ellipse_alpha(ox - 22, oy - 12 + chug, 5, 4, 0xFFFFE898u, 110);
            spr_box(ox, oy + chug, -22, -13,  2,  3, 0xFFFFF8D0u, flip, flash, sx, sy);
            /* Crimson iron spoked wheels & brass rod */
            for (int wx = -16; wx <= 16; wx += 10) {
                spr_box(ox, oy, wx - 3, -6, 6, 6, 0xFF9E3438u, flip, flash, sx, sy);
                spr_box(ox, oy, wx - 1, -4, 2, 2, 0xFFE8B84Cu, flip, flash, sx, sy);
            }
            spr_box(ox, oy, -16, -4 + (chug ? 1 : 0), 32, 2, 0xFFD4DCE6u, flip, flash, sx, sy);
            break;
        }
        /* Tall 16x24 Sunhill NPCs (Tessa, Corin, Sentinel) handled above */
        case SPR_RAFT: {
            /* Sun-Cedar Raft + Animated Turquoise Water Wake */
            int wake = (int)((frame >> 3) & 3u);
            draw_circle_outline(ox, oy - 1, 9 + wake, 0xFFA8F2FCu);
            spr_box(ox, oy, -9, -6, 18, 9, 0xFF5C361Cu, flip, flash, sx, sy);
            spr_box(ox, oy, -8, -5, 16, 2, 0xFFB07242u, flip, flash, sx, sy);
            spr_box(ox, oy, -8, -2, 16, 2, 0xFFA06436u, flip, flash, sx, sy);
            spr_box(ox, oy, -8,  1, 16, 2, 0xFFB07242u, flip, flash, sx, sy);
            spr_box(ox, oy, -5, -6,  2, 9, 0xFFE6C88Au, flip, flash, sx, sy);
            spr_box(ox, oy,  3, -6,  2, 9, 0xFFE6C88Au, flip, flash, sx, sy);
            break;
        }
        case SPR_ENEMY_SCORPION: {
            /* Dune Scorpion — Detailed Dark-Outlined Carapace, Snapping Claws, 4 Leg Pairs & Venom Stinger */
            const char *const *sf = ((frame >> 3) & 1u) ? SCORPION_F1 : SCORPION_F0;
            draw_pixel_art(sf, 16, ox, oy + bob, 11, 16, 3, flip, flash, sx, sy);
            break;
        }
        case SPR_ENEMY_SANDWORM: {
            /* Giant Desert Sandworm — Coiled Armored Leviathan Boss with Fanged Maw */
            int sw = ((frame >> 3) & 1u) ? -1 : 0;
            const char *const *wf = ((frame >> 3) & 1u) ? SANDWORM_F1 : SANDWORM_F0;
            draw_pixel_art(wf, 24, ox, oy + sw, 16, 24, 3, flip, flash, sx, sy);
            break;
        }
        case SPR_FAUNA_CAMEL: {
            /* Sands of Babana Caravan Camel — Dark-Outlined 2-Frame Pixel Art */
            const char *const *cf = ((frame >> 4) & 1u) ? CAMEL_F1 : CAMEL_F0;
            draw_pixel_art(cf, 16, ox, oy, 10, 16, 2, flip, flash, sx, sy);
            break;
        }
        case SPR_FAUNA_PENGUIN: {
            /* Frostmere North Festive Penguin with Crimson Scarf */
            const char *const *pf = ((frame >> 4) & 1u) ? PENGUIN_F1 : PENGUIN_F0;
            draw_pixel_art(pf, 16, ox, oy, 7, 16, 2, flip, flash, sx, sy);
            break;
        }
        case SPR_FAUNA_MONKEY: {
            /* Canopy Wilds Golden-Tailed Monkey */
            const char *const *mf = ((frame >> 3) & 1u) ? MONKEY_F1 : MONKEY_F0;
            draw_pixel_art(mf, 16, ox, oy, 9, 15, 2, flip, flash, sx, sy);
            break;
        }
        case SPR_FAUNA_ROBOT: {
            /* Aetheris Citadel Hover-Automaton with Glowing Cyan Visor & Thruster */
            int hv = ((frame >> 3) & 1u) ? -2 : -1;
            const char *const *rf = ((frame >> 3) & 1u) ? ROBOT_F1 : ROBOT_F0;
            fill_ellipse_alpha(ox, oy - 1, 5, 2, 0xFF4AF2FFu, 110);
            draw_pixel_art(rf, 18, ox, oy + hv, 8, 17, 2, flip, flash, sx, sy);
            break;
        }
        /* Tall 16x24 Shipwright Orin handled above */
        case SPR_BABANA_STALL: {
            /* Golden Babana Desert Market Stall with Striped Canopy */
            spr_box(ox, oy, -11, -16, 22,  5, 0xFFE4503Cu, flip, flash, sx, sy);
            spr_box(ox, oy,  -7, -16,  4,  5, 0xFFFFF0C4u, flip, flash, sx, sy);
            spr_box(ox, oy,   3, -16,  4,  5, 0xFFFFF0C4u, flip, flash, sx, sy);
            spr_box(ox, oy, -10, -11,  2, 11, 0xFF7C4E2Cu, flip, flash, sx, sy);
            spr_box(ox, oy,   8, -11,  2, 11, 0xFF7C4E2Cu, flip, flash, sx, sy);
            spr_box(ox, oy, -10,  -6, 20,  6, 0xFF9C663Au, flip, flash, sx, sy);
            /* Pyramid of bright golden Babanas! */
            spr_box(ox, oy,  -6,  -9, 12,  3, 0xFFFFD838u, flip, flash, sx, sy);
            spr_box(ox, oy,  -3, -11,  6,  2, 0xFFFFF07Cu, flip, flash, sx, sy);
            break;
        }
        case SPR_NPC_WITCH: {
            /* Witch Morwen: Tall Pointed Bog-Hat, Violet Mantle, Silver Hair & Lantern Charm */
            int wbob = ((frame >> 4) & 1u) ? -1 : 0;
            /* Wide-brimmed pointed witch hat */
            spr_box(ox, oy, -3, -24 + wbob,  6, 4, 0xFF281C3Cu, flip, flash, sx, sy);
            spr_box(ox, oy, -5, -20 + wbob, 10, 3, 0xFF3E295Eu, flip, flash, sx, sy);
            spr_box(ox, oy, -8, -17 + wbob, 16, 2, 0xFF281C3Cu, flip, flash, sx, sy);
            spr_box(ox, oy, -4, -18 + wbob,  8, 1, 0xFFDCA638u, flip, flash, sx, sy);
            /* Face & silver hair wisps */
            spr_box(ox, oy, -5, -15 + wbob, 10, 4, 0xFFD8DAE6u, flip, flash, sx, sy);
            spr_box(ox, oy, -3, -15 + wbob,  6, 4, 0xFFF2D2B4u, flip, flash, sx, sy);
            spr_box(ox, oy, -2, -14 + wbob,  1, 1, 0xFF2A1838u, flip, flash, sx, sy);
            spr_box(ox, oy,  1, -14 + wbob,  1, 1, 0xFF2A1838u, flip, flash, sx, sy);
            /* Flowing dark-plum bog cloak & gold clasp */
            spr_box(ox, oy, -6, -11 + wbob, 12, 9, 0xFF422866u, flip, flash, sx, sy);
            spr_box(ox, oy, -4, -10 + wbob,  8, 7, 0xFF5D3A8Au, flip, flash, sx, sy);
            spr_box(ox, oy, -1, -10 + wbob,  2, 2, 0xFFFFD848u, flip, flash, sx, sy);
            /* Boots */
            spr_box(ox, oy, -4,  -2, 3, 2, 0xFF23192Au, flip, flash, sx, sy);
            spr_box(ox, oy,  1,  -2, 3, 2, 0xFF23192Au, flip, flash, sx, sy);
            break;
        }
        case SPR_FAUNA_FROG: {
            /* Bright Emerald Swamp Frog / Bog Toad with Hopping Animation & Gold Eyes */
            int hop = ((frame >> 3) & 3u) == 1u ? -3 : 0;
            spr_box(ox, oy, -6,  -5 + hop, 12, 4, 0xFF2D8C42u, flip, flash, sx, sy);
            spr_box(ox, oy, -5,  -8 + hop, 10, 4, 0xFF4AC458u, flip, flash, sx, sy);
            spr_box(ox, oy, -3,  -4 + hop,  6, 3, 0xFFD8F0A8u, flip, flash, sx, sy);
            /* Bulging golden frog eyes */
            spr_box(ox, oy, -4, -10 + hop,  3, 3, 0xFF3AAE4Eu, flip, flash, sx, sy);
            spr_box(ox, oy,  1, -10 + hop,  3, 3, 0xFF3AAE4Eu, flip, flash, sx, sy);
            spr_box(ox, oy, -3,  -9 + hop,  2, 2, 0xFFFFE448u, flip, flash, sx, sy);
            spr_box(ox, oy,  2,  -9 + hop,  2, 2, 0xFFFFE448u, flip, flash, sx, sy);
            /* Hind webbed feet */
            spr_box(ox, oy, -7,  -2 + hop,  3, 2, 0xFF206830u, flip, flash, sx, sy);
            spr_box(ox, oy,  4,  -2 + hop,  3, 2, 0xFF206830u, flip, flash, sx, sy);
            break;
        }
        case SPR_FAUNA_DEER: {
            /* Gentle Woodland Deer with Branched Antlers & White Tail Tuft */
            int dstep = ((frame >> 4) & 1u) ? 1 : 0;
            /* Antlers */
            spr_box(ox, oy, -7, -18, 2, 4, 0xFF6B4828u, flip, flash, sx, sy);
            spr_box(ox, oy, -9, -17, 2, 2, 0xFF6B4828u, flip, flash, sx, sy);
            spr_box(ox, oy, -3, -18, 2, 4, 0xFF6B4828u, flip, flash, sx, sy);
            /* Head & ear */
            spr_box(ox, oy, -8, -14, 6, 4, 0xFFC88648u, flip, flash, sx, sy);
            spr_box(ox, oy, -7, -13, 1, 1, 0xFF1A1410u, flip, flash, sx, sy);
            /* Body, pale belly & white tail */
            spr_box(ox, oy, -5, -10, 12, 6, 0xFFB87438u, flip, flash, sx, sy);
            spr_box(ox, oy, -3,  -6,  8, 2, 0xFFF2DEC0u, flip, flash, sx, sy);
            spr_box(ox, oy,  7, -10,  2, 3, 0xFFFFF8E8u, flip, flash, sx, sy);
            /* Slender legs & dark hooves */
            spr_box(ox, oy, -4,  -4, 2, 4 - dstep, 0xFF965A28u, flip, flash, sx, sy);
            spr_box(ox, oy,  4,  -4, 2, 3 + dstep, 0xFF965A28u, flip, flash, sx, sy);
            break;
        }
        case SPR_ENEMY_CORAL_CRAB: {
            /* Suncrest Coral Snapper: Crimson-Coral Carapace, Raised Twin Claws & Stalked Gold Eyes */
            int snap = ((frame >> 3) & 1u) ? 1 : 0;
            spr_box(ox, oy, -9, -15 - snap,  5, 5, 0xFFE84C3Du, flip, flash, sx, sy);
            spr_box(ox, oy,  4, -15 - snap,  5, 5, 0xFFE84C3Du, flip, flash, sx, sy);
            spr_box(ox, oy, -8, -14 - snap,  2, 2, 0xFFFF9A7Cu, flip, flash, sx, sy);
            spr_box(ox, oy,  6, -14 - snap,  2, 2, 0xFFFF9A7Cu, flip, flash, sx, sy);
            spr_box(ox, oy, -4, -14,  2, 3, 0xFFFFE05Cu, flip, flash, sx, sy);
            spr_box(ox, oy,  2, -14,  2, 3, 0xFFFFE05Cu, flip, flash, sx, sy);
            spr_box(ox, oy, -7, -11, 14, 7, 0xFFD93B32u, flip, flash, sx, sy);
            spr_box(ox, oy, -5, -10, 10, 3, 0xFFFF7A60u, flip, flash, sx, sy);
            spr_box(ox, oy, -8,  -4 + snap,  2, 4, 0xFFB02826u, flip, flash, sx, sy);
            spr_box(ox, oy, -4,  -4 - snap,  2, 4, 0xFFB02826u, flip, flash, sx, sy);
            spr_box(ox, oy,  2,  -4 + snap,  2, 4, 0xFFB02826u, flip, flash, sx, sy);
            spr_box(ox, oy,  6,  -4 - snap,  2, 4, 0xFFB02826u, flip, flash, sx, sy);
            break;
        }
        case SPR_ENEMY_FROST_YETI: {
            /* Frostmere North Frost Yeti: Shaggy Snow-White Fur, Glacier Horns & Glowing Cyan Eyes */
            int ybob = ((frame >> 3) & 1u) ? 1 : 0;
            spr_box(ox, oy, -7, -21 + ybob,  3, 3, 0xFF84DCFFu, flip, flash, sx, sy);
            spr_box(ox, oy,  4, -21 + ybob,  3, 3, 0xFF84DCFFu, flip, flash, sx, sy);
            spr_box(ox, oy, -6, -19 + ybob, 12, 14, 0xFFC8E6F8u, flip, flash, sx, sy);
            spr_box(ox, oy, -5, -18 + ybob, 10,  7, 0xFFF4FBFFu, flip, flash, sx, sy);
            spr_box(ox, oy, -4, -16 + ybob,  8,  5, 0xFF4B6B94u, flip, flash, sx, sy);
            spr_box(ox, oy, -3, -15 + ybob,  2,  2, 0xFF5AF0FFu, flip, flash, sx, sy);
            spr_box(ox, oy,  1, -15 + ybob,  2,  2, 0xFF5AF0FFu, flip, flash, sx, sy);
            spr_box(ox, oy, -9, -13 - ybob,  3,  8, 0xFFDCEFF9u, flip, flash, sx, sy);
            spr_box(ox, oy,  6, -13 + ybob,  3,  8, 0xFFDCEFF9u, flip, flash, sx, sy);
            spr_box(ox, oy, -5,  -5,  4, 5 - ybob, 0xFF9BC2DEu, flip, flash, sx, sy);
            spr_box(ox, oy,  1,  -5,  4, 4 + ybob, 0xFF9BC2DEu, flip, flash, sx, sy);
            break;
        }
        case SPR_ENEMY_JUNGLE_PLANT: {
            /* Canopy Wilds Canopy Maw: Snapping Crimson-Spotted Blossom & Emerald Vine Fronds */
            int jaw = ((frame >> 3) & 1u) ? 2 : 0;
            spr_box(ox, oy, -6, -20, 12, 8 + jaw, 0xFFC9283Eu, flip, flash, sx, sy);
            spr_box(ox, oy, -5, -19, 10, 3,       0xFFFF5C6Cu, flip, flash, sx, sy);
            spr_box(ox, oy, -5, -18,  2, 2,       0xFFFFD95Au, flip, flash, sx, sy);
            spr_box(ox, oy,  3, -18,  2, 2,       0xFFFFD95Au, flip, flash, sx, sy);
            spr_box(ox, oy, -5, -15, 10, 3 + jaw, 0xFF380D1Cu, flip, flash, sx, sy);
            spr_box(ox, oy, -4, -15,  2, 2,       0xFFFFFDF4u, flip, flash, sx, sy);
            spr_box(ox, oy,  2, -15,  2, 2,       0xFFFFFDF4u, flip, flash, sx, sy);
            spr_box(ox, oy, -2, -11 + jaw, 4, 9 - jaw, 0xFF2CA048u, flip, flash, sx, sy);
            spr_box(ox, oy, -8,  -7,  6, 3,       0xFF42C45Au, flip, flash, sx, sy);
            spr_box(ox, oy,  2,  -7,  6, 3,       0xFF42C45Au, flip, flash, sx, sy);
            spr_box(ox, oy, -5,  -3, 10, 3,       0xFF286C34u, flip, flash, sx, sy);
            break;
        }
        case SPR_ENEMY_MAGMA_GOLEM: {
            /* Cinderpeak Magma Golem: Basalt Titan with Blazing Lava Fissures */
            int gp = ((frame >> 3) & 1u);
            uint32_t lava_c = gp ? 0xFFFF6A1Au : 0xFFE83B14u;
            uint32_t core_c = gp ? 0xFFFFF078u : 0xFFFFB830u;
            spr_box(ox, oy, -7, -20, 14, 15, 0xFF4A424Cu, flip, flash, sx, sy);
            spr_box(ox, oy, -6, -19, 12,  4, 0xFF6C626Eu, flip, flash, sx, sy);
            spr_box(ox, oy, -10,-14,  3, 10, 0xFF4A424Cu, flip, flash, sx, sy);
            spr_box(ox, oy,  7, -14,  3, 10, 0xFF4A424Cu, flip, flash, sx, sy);
            spr_box(ox, oy, -4, -13,  8,  5, lava_c,      flip, flash, sx, sy);
            spr_box(ox, oy, -2, -12,  4,  3, core_c,      flip, flash, sx, sy);
            spr_box(ox, oy, -4, -17,  2,  2, 0xFFFFF078u, flip, flash, sx, sy);
            spr_box(ox, oy,  2, -17,  2,  2, 0xFFFFF078u, flip, flash, sx, sy);
            spr_box(ox, oy, -6,  -5,  4,  5, 0xFF3B343Eu, flip, flash, sx, sy);
            spr_box(ox, oy,  2,  -5,  4,  5, 0xFF3B343Eu, flip, flash, sx, sy);
            break;
        }
        case SPR_ENEMY_AETHER_DRONE: {
            /* Aetheris Citadel Aether Drone: Hovering Chrome Sentry with Cyan Plasma Wings */
            int hv = ((frame >> 3) & 1u) ? -2 : -1;
            spr_box(ox, oy, -9, -15 + hv,  4, 8, 0xFF5278A8u, flip, flash, sx, sy);
            spr_box(ox, oy,  5, -15 + hv,  4, 8, 0xFF5278A8u, flip, flash, sx, sy);
            spr_box(ox, oy, -8, -13 + hv,  2, 3, 0xFF4AF2FFu, flip, flash, sx, sy);
            spr_box(ox, oy,  6, -13 + hv,  2, 3, 0xFF4AF2FFu, flip, flash, sx, sy);
            spr_box(ox, oy, -5, -17 + hv, 10, 11, 0xFFDCE4F0u, flip, flash, sx, sy);
            spr_box(ox, oy, -4, -16 + hv,  8,  3, 0xFFFFFFFFu, flip, flash, sx, sy);
            spr_box(ox, oy, -4, -13 + hv,  8,  4, 0xFF182236u, flip, flash, sx, sy);
            spr_box(ox, oy, -3, -12 + hv,  6,  2, 0xFF4AF2FFu, flip, flash, sx, sy);
            spr_box(ox, oy, -3,  -5 + hv,  6,  2, 0xFF8CFFFFu, flip, flash, sx, sy);
            break;
        }
        case SPR_ENEMY_SEA_SERPENT: {
            /* Evertale Ocean Tidal Serpent: Coiled Azure Leviathan Surging from Seafoam */
            int sw = ((frame >> 3) & 1u) ? 1 : 0;
            spr_box(ox, oy, -3, -20 + sw,  5, 3, 0xFFFFD24Cu, flip, flash, sx, sy);
            spr_box(ox, oy, -8, -17 + sw, 10, 6, 0xFF2078B8u, flip, flash, sx, sy);
            spr_box(ox, oy, -7, -17 + sw,  8, 2, 0xFF48C4DCu, flip, flash, sx, sy);
            spr_box(ox, oy, -6, -15 + sw,  2, 2, 0xFFFFE448u, flip, flash, sx, sy);
            spr_box(ox, oy, -3, -12 + sw,  6, 9, 0xFF2078B8u, flip, flash, sx, sy);
            spr_box(ox, oy, -2, -11 + sw,  2, 6, 0xFFF6DF8Cu, flip, flash, sx, sy);
            spr_box(ox, oy,  2,  -9 - sw,  7, 6, 0xFF2A8CCCu, flip, flash, sx, sy);
            spr_box(ox, oy, -9,  -4,      18, 3, 0xFF5AE0F0u, flip, flash, sx, sy);
            spr_box(ox, oy, -7 + sw, -4,   6, 2, 0xFFFFFFFFu, flip, flash, sx, sy);
            spr_box(ox, oy,  2 - sw, -4,   6, 2, 0xFFFFFFFFu, flip, flash, sx, sy);
            break;
        }
        case SPR_ENEMY_KRAKEN: {
            /* Deep Ocean Abyssal Kraken: Crimson-Violet Crown, Glowing Eyes & Writhing Tentacles */
            int kw = ((frame >> 3) & 1u) ? 1 : 0;
            spr_box(ox, oy, -6, -21 + kw, 12, 10, 0xFF7E2868u, flip, flash, sx, sy);
            spr_box(ox, oy, -5, -20 + kw, 10,  4, 0xFFC8447Eu, flip, flash, sx, sy);
            spr_box(ox, oy, -4, -14 + kw,  2,  2, 0xFFFFE248u, flip, flash, sx, sy);
            spr_box(ox, oy,  2, -14 + kw,  2,  2, 0xFFFFE248u, flip, flash, sx, sy);
            spr_box(ox, oy, -10,-12 - kw,  4,  9, 0xFF9E3272u, flip, flash, sx, sy);
            spr_box(ox, oy,  6, -12 + kw,  4,  9, 0xFF9E3272u, flip, flash, sx, sy);
            spr_box(ox, oy, -5, -11,       3,  8, 0xFF9E3272u, flip, flash, sx, sy);
            spr_box(ox, oy,  2, -11,       3,  8, 0xFF9E3272u, flip, flash, sx, sy);
            spr_box(ox, oy, -9,  -4,      18,  3, 0xFF5AD8F0u, flip, flash, sx, sy);
            spr_box(ox, oy, -7 + kw, -4,   5,  2, 0xFFFFFFFFu, flip, flash, sx, sy);
            spr_box(ox, oy,  2 - kw, -4,   6,  2, 0xFFFFFFFFu, flip, flash, sx, sy);
            break;
        }
        case SPR_EMBERFOX: {
            /* Bespoke Elemental Fire-Fox Familiar: Blazing Flickering Tail, Flame-Tipped Ears, Golden Mane & Soot Paws */
            static const char *const EMBERFOX_F0[16] = {
                "..11......11....",
                ".1bb1....1ba11..",
                "1b9a11..189ab1..",
                "1989b1..1899911.",
                "1889a1.1889b991.",
                ".189a1.189991e1.",
                "..189111ab99991.",
                "..18998abb98811.",
                "...1889ab9981...",
                "...188999881....",
                "...188888881....",
                "...181111181....",
                "..1f81...18f1...",
                "..1ff1...1ff1...",
                "..1111...1111...",
                "................"
            };
            static const char *const EMBERFOX_F1[16] = {
                ".11........11...",
                "1bb11....1ba11..",
                "1a9b11..189ab1..",
                "198aa1..1899911.",
                "1889b1.1889b991.",
                ".18991.189991e1.",
                "..189111bb99991.",
                "..18998aab98811.",
                "...1889bb9981...",
                "...188999881....",
                "...188888881....",
                "..18111111181...",
                "..1f81....18f1..",
                "..1ff1....1ff1..",
                "..1111....1111..",
                "................"
            };
            const char *const *ef = (((frame >> 3) & 1u) != 0u) ? EMBERFOX_F1 : EMBERFOX_F0;
            fill_ellipse_alpha(ox - 2, oy - 9, 10, 8, 0xFFFF8230u, 52);
            draw_pixel_art(ef, 16, ox, oy, 8, 15, 1, flip, flash, sx, sy);
            break;
        }
        default:
            break;
    }
}

/* ============================================================================
 * 6. EMERALD DRAGON RETRO INTRO, BATTLE ARENA, DIALOGUE, TITLE & HUD OVERLAYS
 * ============================================================================ */
static inline uint32_t rgb565_to_argb(uint16_t px) {
    uint32_t r = ((uint32_t)(px >> 11) & 31u);
    uint32_t g = ((uint32_t)(px >> 5)  & 63u);
    uint32_t b = ((uint32_t)px         & 31u);
    r = (r << 3) | (r >> 2);
    g = (g << 2) | (g >> 4);
    b = (b << 3) | (b >> 2);
    return 0xFF000000u | (r << 16) | (g << 8) | b;
}

/* Fast integer sqrt & 64-step octant atan2 for pure-C99 60fps Mode 7 Portal Vortex (zero -lm!) */
static int sdl_isqrt(int n) {
    int r = 0, bit = 1 << 14;
    if (n <= 0) return 0;
    while (bit > n) bit >>= 2;
    while (bit != 0) {
        if (n >= r + bit) { n -= r + bit; r = (r >> 1) + bit; }
        else r >>= 1;
        bit >>= 2;
    }
    return r;
}

static int sdl_atan64(int dy, int dx) {
    int ax = (dx < 0) ? -dx : dx;
    int ay = (dy < 0) ? -dy : dy;
    int a;
    if (ax == 0 && ay == 0) return 0;
    if (ax >= ay) {
        a = (ay * 8) / (ax ? ax : 1);
    } else {
        a = 16 - (ax * 8) / (ay ? ay : 1);
    }
    if (dx < 0 && dy >= 0) a = 32 - a;
    else if (dx < 0 && dy < 0) a = 32 + a;
    else if (dx >= 0 && dy < 0) a = (64 - a) & 63;
    return a & 63;
}

/* 60fps Full-Screen First-Person Mode 7 Portal Teleport Vortex (Golden-Emerald-Cyan Astral Tunnel) */
static void render_sdl_mode7_portal_vortex(const HearthState *st, const HearthPpuPacket *ppu) {
    int w = (int)g_ppu_w;
    int h = (int)g_ppu_h;
    int t = (int)st->intro.plate_timer;
    int v_dur = (st->intro.script_id == 0u) ? 1080 : 330;
    int bloom_start = v_dur - 110;
    int sway_x = (t > 360) ? 20 : 14;
    int sway_y = (t > 360) ? 14 : 10;
    int cx = w / 2 + (HEARTH_SIN64[(t >> 1) & 63] * sway_x) / 127;
    int cy = h / 2 + (HEARTH_SIN64[((t >> 1) + 16) & 63] * sway_y) / 127;
    /* 3-phase safe accelerating spin & forward rush (pull-in -> astral cruise -> hyper-warp) */
    int spin = t * 2 + (t > 360 ? (t - 360) : 0) + (t > 760 ? (t - 760) * 2 : 0);
    int rush = t * 4 + (t > 360 ? (t - 360) * 2 : 0) + (t > 760 ? (t - 760) * 3 : 0);
    /* Radiant 16-entry astral portal gradient (deep emerald-indigo -> celestial cyan -> warm gold -> white-gold core) */
    static const uint32_t VORTEX_PAL[16] = {
        0xFF0A1628u, 0xFF102A42u, 0xFF164A5Cu, 0xFF1E7478u,
        0xFF2EA494u, 0xFF56CCA4u, 0xFF8CE6B4u, 0xFFC8F6C6u,
        0xFFFFF8D8u, 0xFFFFEA98u, 0xFFF5C854u, 0xFFE29C38u,
        0xFFB8743Cu, 0xFF5C8AB4u, 0xFF2E5488u, 0xFF162C56u
    };
    /* Intensifying golden-white bloom over final ~1.8s as Rowan emerges into Evertale */
    int exit_bloom = (t > bloom_start) ? (((t - bloom_start) * 26) / 11) : 0;
    if (exit_bloom > 255) exit_bloom = 255;

    for (int y = 0; y < h; y++) {
        int dy = y - cy;
        uint32_t *drow = &g_fb[y * FB_MAX_W];
        for (int x = 0; x < w; x++) {
            int dx = x - cx;
            int r2 = dx * dx + dy * dy;
            int r = sdl_isqrt(r2);
            int ang = sdl_atan64(dy, dx); /* 0..63 */
            /* Mode 7 perspective depth + twisting spiral arms */
            int inv_z = 2200 / (r + 10);
            int u = (ang * 4 + (inv_z >> 1) + (spin >> 1)) & 255;
            int v = (inv_z * 2 + rush) & 255;

            /* Procedural Mode-7 astral ribbon + checkerboard-glow tile pattern */
            int band = ((u >> 4) + (v >> 4)) & 15;
            int ribbon = (HEARTH_SIN64[(u >> 2) & 63] + HEARTH_SIN64[(v >> 2) & 63]) >> 5; /* -8..+8 */
            int idx = (band + ribbon + (t >> 3)) & 15;
            uint32_t col = VORTEX_PAL[idx];

            /* Glowing core light at vanishing point + crisp outer astral vignette */
            int cr = (int)((col >> 16) & 0xFFu);
            int cg = (int)((col >> 8)  & 0xFFu);
            int cb = (int)(col         & 0xFFu);
            if (r < 42) {
                int glow = (42 - r) * 5;
                cr += glow; cg += glow; cb += (glow * 3) >> 2;
            }
            if (exit_bloom > 0) {
                cr += exit_bloom;
                cg += (exit_bloom * 15) >> 4;
                cb += (exit_bloom * 11) >> 4;
            }
            if (cr > 255) cr = 255;
            if (cg > 255) cg = 255;
            if (cb > 255) cb = 255;
            drow[x] = 0xFF000000u | ((uint32_t)cr << 16) | ((uint32_t)cg << 8) | (uint32_t)cb;
        }
    }

    /* 36 radial rushing starlight streaks & golden oak leaves streaming from the vanishing point */
    for (int i = 0; i < 36; i++) {
        int a = (i * 7 + (t >> 1)) & 63;
        int phase = (t * 5 + i * 19) & 127;
        int rad = 6 + ((phase * phase) >> 6);
        int rad2 = rad + 6 + (phase >> 4);
        int ca = HEARTH_SIN64[(a + 16) & 63];
        int sa = HEARTH_SIN64[a];
        int x0 = cx + (ca * rad) / 127;
        int y0 = cy + (sa * rad) / 127;
        int x1 = cx + (ca * rad2) / 127;
        int y1 = cy + (sa * rad2) / 127;
        uint32_t scol = ((i & 2) == 0) ? 0xFFFFF4B8u : 0xFF96F6E8u;
        draw_line_px(x0, y0, x1, y1, scol);
        put_px_blend(x1, y1, 0xFFFFFFFFu, 220);
    }
    (void)ppu;
}

static void render_intro_scene(const HearthState *st, const HearthPpuPacket *ppu) {
    int w = (int)g_ppu_w;
    int h = (int)g_ppu_h;
    uint32_t f = ppu->frame_count;
    int pt = (int)st->intro.plate_timer;

    /* Dedicated Full-Screen 60fps Mode 7 First-Person Portal Warp */
    if (st->intro.scene == CG_PORTAL_VORTEX) {
        render_sdl_mode7_portal_vortex(st, ppu);
        return;
    }

    uint8_t plate = (st->intro.scene < CINEMA_SDL_PLATE_COUNT) ? st->intro.scene : 0u;
    if (pt > 720) pt = 720;

    /* 1. Full-Color Painted Anime CG Plate with smooth Ken Burns camera pan */
    int view_y0 = 18;
    int view_h  = 134;
    int max_pan_x = CINEMA_SDL_W - w;
    if (max_pan_x < 0) max_pan_x = 0;
    int max_pan_y = CINEMA_SDL_H - view_h;
    if (max_pan_y < 0) max_pan_y = 0;

    int pan_x = max_pan_x / 2;
    int pan_y = max_pan_y / 2;
    int prog = (pt * 256) / 720; /* 0..256 */

    bool is_ed_cel = (st->intro.scene == (uint8_t)CG_PORTAL_REACH ||
                      st->intro.scene == (uint8_t)CG_PORTAL_REACH_B ||
                      st->intro.scene == (uint8_t)CG_PORTAL_STEP ||
                      st->intro.scene == (uint8_t)CG_PORTAL_STEP_B);
    if (is_ed_cel) {
        /* Lock camera steadily so Emerald Dragon 1A->1B and 2A->2B cel swaps register pixel-for-pixel! */
        pan_x = max_pan_x / 2;
        pan_y = max_pan_y / 2;
    } else switch (st->intro.cam_mode) {
        case CIN_CAM_PAN_RIGHT:
            pan_x = (max_pan_x * prog) >> 8;
            pan_y = max_pan_y / 2;
            break;
        case CIN_CAM_PAN_LEFT:
            pan_x = max_pan_x - ((max_pan_x * prog) >> 8);
            pan_y = max_pan_y / 2;
            break;
        case CIN_CAM_ZOOM_IN:
            pan_x = max_pan_x / 2;
            pan_y = (max_pan_y * (256 - prog)) >> 8;
            break;
        case CIN_CAM_SHAKE_FLASH:
            pan_x = max_pan_x / 2 + ppu->shake_x;
            pan_y = max_pan_y / 2 + ppu->shake_y;
            break;
        case CIN_CAM_STILL_DAWN:
        default:
            pan_x = max_pan_x / 2;
            pan_y = max_pan_y / 2;
            break;
    }
    if (pan_x < 0) pan_x = 0;
    if (pan_x > max_pan_x) pan_x = max_pan_x;
    if (pan_y < 0) pan_y = 0;
    if (pan_y > max_pan_y) pan_y = max_pan_y;

    const uint16_t *src = CINEMA_SDL_PLATES[plate];
    bool dawn_wash = (st->intro.cam_mode == CIN_CAM_STILL_DAWN);
    for (int y = 0; y < view_h; y++) {
        int sy = pan_y + y;
        if (sy >= CINEMA_SDL_H) sy = CINEMA_SDL_H - 1;
        const uint16_t *srow = &src[sy * CINEMA_SDL_W + pan_x];
        uint32_t *drow = &g_fb[(view_y0 + y) * FB_MAX_W];
        for (int x = 0; x < w; x++) {
            uint32_t col = rgb565_to_argb(srow[x]);
            if (dawn_wash) {
                uint32_t r = ((col >> 16) & 0xFFu) + 26u;
                uint32_t g = ((col >> 8)  & 0xFFu) + 14u;
                uint32_t b = (col         & 0xFFu);
                if (r > 255u) r = 255u;
                if (g > 255u) g = 255u;
                b = (b * 7u) >> 3;
                col = 0xFF000000u | (r << 16) | (g << 8) | b;
            }
            drow[x] = col;
        }
    }

    /* 2. Atmospheric Cinema Particles & Animated Portal Touch/Step FX */
    uint8_t fx = st->intro.fx_mode;
    if (fx == CIN_FX_PORTAL_TOUCH) {
        /* Emerald Dragon-style Shot 1A->1B: pulsing golden portal rays + sweeping diagonal light beams on 1B! */
        int rx = (w * 80) / 100;
        if (st->intro.scene == (uint8_t)CG_PORTAL_REACH_B) {
            /* Crisp sweeping diagonal white-gold anime light beams fanning out of the Hollow Oak */
            for (int b = 0; b < 3; b++) {
                int sweep = ((int)(f * 2u) + b * 42) % 120;
                int y_off = view_y0 + 8 + ((b * 38 + sweep) % (view_h - 16));
                for (int x = 0; x < w; x++) {
                    int dy = y_off + ((x - rx) * (b - 1)) / 6;
                    if (dy >= view_y0 && dy < view_y0 + view_h - 2) {
                        put_px_blend(x, dy,     0xFFFFF8D0u, 72);
                        put_px_blend(x, dy + 1, 0xFF98F6FFu, 48);
                    }
                }
            }
        }
        /* Warm shimmering starlight glints drifting out of the golden archway */
        for (int i = 0; i < 18; i++) {
            int px = rx - 28 + ((i * 23 + (HEARTH_SIN64[((int)(f >> 2) + i * 5) & 63] >> 4)) % 56);
            int py = view_y0 + ((view_h - (((i * 19 + (int)(f >> 1)) % view_h))) % view_h);
            put_px_blend(px, py, (i & 1) ? 0xFFFFF4B8u : 0xFF88F6FFu, 210);
            put_px_blend(px + 1, py, 0xFFFFFFFFu, 110);
        }
    } else if (fx == CIN_FX_PORTAL_STEP) {
        /* Emerald Dragon-style Shot 2A->2B: fingertip portal ripples & blazing diagonal light shafts on 2B! */
        int rx = (w * 32) / 100;
        int ry = view_y0 + (view_h * 54) / 100;
        if (st->intro.scene == (uint8_t)CG_PORTAL_STEP_B) {
            /* Expanding concentric white-gold & cyan impact rings right from Rowan's fingertip */
            for (int ring = 0; ring < 3; ring++) {
                int r = ((int)(f * 2u) + ring * 20) % 60;
                uint8_t al = (uint8_t)(r < 46 ? (220 - r * 4) : 40);
                uint32_t rcol = (ring & 1) ? 0xFF88F8FFu : 0xFFFFF8C8u;
                for (int a = 0; a < 64; a += 2) {
                    int px = rx + (HEARTH_SIN64[(a + 16) & 63] * (r * 3 / 4)) / 127;
                    int py = ry + (HEARTH_SIN64[a] * r) / 127;
                    if (px >= 0 && px < w && py >= view_y0 && py < view_y0 + view_h) {
                        put_px_blend(px, py, rcol, al);
                    }
                }
            }
            /* Blazing Emerald Dragon diagonal white-gold & electric-cyan light beams sweeping across Rowan! */
            int phase = (int)(f * 3u) & 63;
            for (int b = 0; b < 4; b++) {
                int slope = (b == 0) ? -3 : (b == 1) ? -1 : (b == 2) ? 2 : 4;
                int shift = ((phase + b * 17) & 31) - 16;
                uint32_t bcol = ((b & 1) == 0) ? 0xFFFFFAE0u : 0xFF7CF8FFu;
                for (int x = rx; x < w; x++) {
                    int dy = ry + ((x - rx) * slope) / 7 + shift;
                    if (dy >= view_y0 + 1 && dy < view_y0 + view_h - 2) {
                        put_px_blend(x, dy - 1, bcol, 55);
                        put_px_blend(x, dy,     0xFFFFFFFFu, 110);
                        put_px_blend(x, dy + 1, bcol, 65);
                    }
                }
            }
        }
        /* Crisp cyan-gold stardust sparks around the shimmering portal curtain */
        for (int i = 0; i < 20; i++) {
            int a = (i * 7 + (int)f) & 63;
            int rad = 10 + (((i * 9 + (int)(f >> 1)) & 47));
            int px = rx + (HEARTH_SIN64[(a + 16) & 63] * (rad * 2 / 3)) / 127;
            int py = ry + (HEARTH_SIN64[a] * rad) / 127;
            uint32_t scol = ((i & 1) == 0) ? 0xFF88F6FFu : 0xFFFFF0A0u;
            if (px >= 0 && px < w && py >= view_y0 && py < view_y0 + view_h) {
                put_px_blend(px, py, scol, 225);
                put_px_blend(px + 1, py, 0xFFFFFFFFu, 130);
            }
        }
    } else {
        uint32_t pcol = (fx == CIN_FX_VIOLET_STORM)      ? 0xFFB888E8u
                      : (fx == CIN_FX_MOON_FIREFLIES)    ? 0xFFAEEBFFu
                      : (fx == CIN_FX_FOREST_POLLEN)     ? 0xFFFFE59Au
                      : (fx == CIN_FX_EVERTALE_LANTERNS) ? 0xFFFFD878u
                      : 0xFFE8DCC8u;
        int pcount = (fx == CIN_FX_VIOLET_STORM) ? 26 : 18;
        if (fx == CIN_FX_VIOLET_STORM && st->intro.scene == (uint8_t)CG_SHADOW_GRANDMA_B) {
            /* Crackling diagonal magenta-violet anime lightning arcs synced to the rock guitar climax */
            int ox = (w * 34) / 100;
            int oy = view_y0 + (view_h * 56) / 100;
            for (int b = 0; b < 3; b++) {
                int jitter = ((int)(f * 5u) + b * 23) & 31;
                if (jitter < 14) {
                    int slope = (b == 0) ? -4 : (b == 1) ? -1 : 3;
                    uint32_t lcol = (b == 1) ? 0xFFF2D6FFu : 0xFFD06EFFu;
                    for (int x = 0; x < w; x++) {
                        int dy = oy + ((x - ox) * slope) / 7 + ((HEARTH_SIN64[(x + (int)(f * 3u) + b * 19) & 63]) >> 5);
                        if (dy >= view_y0 + 1 && dy < view_y0 + view_h - 2) {
                            put_px_blend(x, dy,     0xFFFFFFFFu, 120);
                            put_px_blend(x, dy - 1, lcol, 65);
                            put_px_blend(x, dy + 1, lcol, 65);
                        }
                    }
                }
            }
        }
        if (st->intro.scene == (uint8_t)CG_PROLOGUE_TOWN) {
            /* Gentle autumn maple leaves tumbling slowly across Alderbrook main street */
            for (int i = 0; i < 14; i++) {
                int lx = (i * 29 + (int)(f >> 1) + (HEARTH_SIN64[((int)(f >> 2) + i * 7) & 63] >> 4)) % w;
                int ly = view_y0 + ((i * 19 + (int)(f >> 2)) % view_h);
                uint32_t lcol = ((i & 1) == 0) ? 0xFFE85A38u : 0xFFF5B842u;
                put_px_blend(lx, ly, lcol, 220);
                put_px_blend(lx + 1, ly, lcol, 190);
                put_px_blend(lx, ly + 1, 0xFFB83424u, 150);
            }
        } else if (st->intro.scene == (uint8_t)CG_PROLOGUE_BAKERY) {
            /* Soft fragrant bread steam wisps rising from Maple's warm loaf & hearth */
            int bx = (w * 45) / 100;
            int by = view_y0 + (view_h * 56) / 100;
            for (int i = 0; i < 12; i++) {
                int rise = ((int)(f >> 1) + i * 9) % 42;
                int sx = bx + ((i % 3) - 1) * 5 + (HEARTH_SIN64[(rise * 2 + i * 11) & 63] >> 5);
                int sy = by - rise;
                uint8_t al = (uint8_t)(rise < 32 ? (150 - rise * 4) : 20);
                if (sy >= view_y0 && sy < view_y0 + view_h) {
                    put_px_blend(sx, sy, 0xFFFFF4DCu, al);
                    put_px_blend(sx + 1, sy, 0xFFFFE8B8u, (uint8_t)(al >> 1));
                }
            }
        } else if (st->intro.scene == (uint8_t)CG_PROLOGUE_STREAM) {
            /* Expanding concentric creek ripples around Jasper's bobber + shimmering water glints */
            int bx = (w * 36) / 100;
            int by = view_y0 + (view_h * 84) / 100;
            for (int ring = 0; ring < 3; ring++) {
                int r = ((int)(f >> 1) + ring * 10) % 30;
                uint8_t al = (uint8_t)(r < 24 ? (160 - r * 6) : 16);
                for (int a = 0; a < 64; a += 4) {
                    int px = bx + (HEARTH_SIN64[(a + 16) & 63] * r) / 127;
                    int py = by + (HEARTH_SIN64[a] * (r / 3)) / 127;
                    if (px >= 0 && px < w && py >= view_y0 && py < view_y0 + view_h) {
                        put_px_blend(px, py, 0xFFD8FFFFu, al);
                    }
                }
            }
            for (int i = 0; i < 14; i++) {
                int gx = ((i * 27 + (int)(f >> 2)) % w);
                int gy = view_y0 + (view_h * 66) / 100 + ((i * 7) % ((view_h * 30) / 100));
                if (((f + (uint32_t)(i * 13)) & 31u) < 12u) {
                    put_px_blend(gx, gy, 0xFFFFFFFFu, 190);
                    put_px_blend(gx + 1, gy, 0xFFA8F4FFu, 110);
                }
            }
        } else if (st->intro.scene == (uint8_t)CG_PROLOGUE_STATION) {
            /* Warm breathing halos over Grand Terminal's left street lamp & right wall lantern */
            static const int LAMP_XP[2] = { 18, 77 };
            static const int LAMP_YP[2] = { 24, 41 };
            static const int LAMP_R[2]  = { 15, 11 };
            for (int li = 0; li < 2; li++) {
                int lx = (w * LAMP_XP[li]) / 100;
                int ly = view_y0 + (view_h * LAMP_YP[li]) / 100;
                int pulse = LAMP_R[li] + (HEARTH_SIN64[((int)(f >> 2) + li * 20) & 63] >> 5);
                for (int dy = -pulse; dy <= pulse; dy++) {
                    for (int dx = -pulse; dx <= pulse; dx++) {
                        int d2 = dx * dx + dy * dy;
                        if (d2 < pulse * pulse) {
                            uint8_t al = (uint8_t)(48 - (d2 * 46) / (pulse * pulse));
                            put_px_blend(lx + dx, ly + dy, 0xFFFFD878u, al);
                        }
                    }
                }
            }
        }
        for (int i = 0; i < pcount; i++) {
            int px, py;
            if (fx == CIN_FX_VIOLET_STORM) {
                px = ((i * 37 + (int)(f >> 1)) % w);
                py = view_y0 + ((view_h - (((i * 23 + (int)f) % view_h))) % view_h);
            } else if (fx == CIN_FX_STEAM_DUSK || fx == CIN_FX_EVERTALE_LANTERNS) {
                px = ((i * 43 + (int)(f >> 2)) % w);
                py = view_y0 + ((view_h - (((i * 19 + (int)(f >> 1)) % view_h))) % view_h);
            } else {
                px = ((i * 53 + (int)(f >> 2)) % w);
                py = view_y0 + ((i * 29 + (HEARTH_SIN64[((int)(f >> 2) + i * 5) & 63] >> 4) + view_h) % view_h);
            }
            put_px_blend(px, py, pcol, 190);
            if ((i & 3) == 0) {
                put_px_blend(px + 1, py, pcol, 110);
                put_px_blend(px, py + 1, pcol, 110);
            }
        }
    }

    /* Subtle top & bottom vignette seam into letterbox bars */
    fill_rect_alpha(0, view_y0, w, 6, 0xFF08070Fu, 130);
    fill_rect_alpha(0, view_y0 + view_h - 8, w, 8, 0xFF08070Fu, 150);

    /* 3. Top Cinema Letterbox Bar: Act Title + 7 Act Notches + AUTO Indicator */
    fill_rect_px(0, 0, w, view_y0, 0xFF090810u);
    fill_rect_px(0, view_y0 - 1, w, 1, 0xFF9E7B42u);
    if (st->intro.title && st->intro.title[0] != '\0') {
        draw_text(8, 5, st->intro.title, 0xFFFFF1A8u, true);
    }
    int total_pips = (st->intro.script_id > 0 && st->intro.beat_count > 0) ? (int)st->intro.beat_count : 7;
    if (total_pips > 8) total_pips = 8;
    int cur_pip = (st->intro.script_id > 0) ? ((int)st->intro.beat + 1) : (int)st->intro.act_num;
    int pip_x0 = w - (total_pips * 8 + 6);
    for (int i = 0; i < total_pips; i++) {
        int act_idx = i + 1;
        uint32_t col = (act_idx == cur_pip) ? 0xFFFFE59Au
                     : (act_idx < cur_pip)  ? 0xFF8C7244u : 0xFF332D42u;
        fill_rect_px(pip_x0 + i * 8, 6, (act_idx == cur_pip) ? 6 : 4, 4, col);
    }

    /* 4. Bottom Illustrated Narrative Bar: Speaker Nameplate + 2-line Typewriter + Controls */
    int ny = view_y0 + view_h;
    fill_rect_px(0, ny, w, h - ny, 0xFF0A0912u);
    fill_rect_px(0, ny, w, 1, 0xFF9E7B42u);

    if (st->intro.speaker && st->intro.speaker[0] != '\0') {
        draw_text(10, ny + 6, st->intro.speaker, 0xFFFFD878u, true);
    }

    int total_vis = (int)st->intro.chars;
    const char *l1 = st->intro.line1 ? st->intro.line1 : "";
    const char *l2 = st->intro.line2 ? st->intro.line2 : "";
    int len1 = (int)strlen(l1);
    int v1 = (total_vis < len1) ? total_vis : len1;
    int v2 = (total_vis > len1) ? (total_vis - len1) : 0;

    char b1[96], b2[96];
    if (v1 > 90) v1 = 90;
    if (v2 > 90) v2 = 90;
    memcpy(b1, l1, (size_t)v1); b1[v1] = '\0';
    memcpy(b2, l2, (size_t)v2); b2[v2] = '\0';

    int text_y = (st->intro.speaker && st->intro.speaker[0] != '\0') ? (ny + 18) : (ny + 12);
    draw_text_centered(w / 2, text_y,      b1, 0xFFF7F0DCu, true);
    draw_text_centered(w / 2, text_y + 13, b2, 0xFFEADAB8u, true);

    draw_text(8, h - 12,
        st->intro.auto_play ? "[Space/A] Next  [Y] Auto: On" : "[Space/A] Next  [Y] Auto: Off",
        0xFF9AD8F4u, false);
    draw_text(w - 74, h - 12, "[Esc] Skip", 0xFFC8BA9Au, false);
}

static void render_battle_vfx(const HearthState *st, const HearthPpuPacket *ppu) {
    if (st->battle.vfx_kind == BVFX_NONE || st->battle.vfx_dur == 0) return;
    int sx = st->battle.vfx_x + ppu->shake_x;
    int sy = st->battle.vfx_y + ppu->shake_y;
    int tx = st->battle.vfx_tx + ppu->shake_x;
    int ty = st->battle.vfx_ty + ppu->shake_y;
    int dur = (int)st->battle.vfx_dur;
    int elap = (int)st->battle.vfx_timer;
    if (elap < 0) elap = 0;
    int p = (dur > 0) ? (elap * 256) / dur : 256;
    if (p > 256) p = 256;

    int hx = st->battle.hero_x + ppu->shake_x;
    int hy = st->battle.hero_y - 12 + ppu->shake_y;

    switch (st->battle.vfx_kind) {
        case BVFX_STAFF_ARC: {
            if (p >= 96) {
                int sp = p - 96;
                int cx = tx - 8 + (sp >> 4);
                int cy = ty - 14 + (sp >> 3);
                draw_line_px(cx - 14, cy - 12, cx + 10, cy + 12, 0xFFFFF6CCu);
                draw_line_px(cx - 11, cy - 14, cx + 13, cy + 10, 0xFFF5B841u);
                draw_line_px(cx - 16, cy - 8, cx + 6, cy + 14, 0xFFFFE082u);
                draw_circle_outline(tx, ty - 6, 8 + (sp >> 4), 0xFFFFE082u);
            }
            break;
        }
        case BVFX_ACORN_SPIN: {
            draw_circle_outline(hx, hy, 16, 0xFF8CD674u);
            draw_circle_outline(hx, hy, 11, 0xFFFFF1A8u);
            for (int k = 0; k < 4; k++) {
                int ang = (int)(((st->frame_count << 2) + (uint32_t)(k << 4)) & 63u);
                int ox = (HEARTH_SIN64[(ang + 16) & 63] * 18) >> 7;
                int oy = (HEARTH_SIN64[ang] * 13) >> 7;
                fill_rect_px(hx + ox - 3, hy + oy - 2, 6, 4, (k & 1) ? 0xFFFFF1A8u : 0xFF8CD674u);
                draw_line_px(hx + ox - 4, hy + oy, hx + ox + 4, hy + oy, 0xFFF5B841u);
            }
            break;
        }
        case BVFX_SOLAR_METEOR: {
            /* Blazing meteor plummeting straight down from the top of the sky onto target! */
            int mx = tx;
            int my = 6 + (((ty - 6) * p) >> 8);
            for (int t = 1; t <= 4; t++) {
                int ty_off = my - t * 9;
                int rad = 12 - t * 2;
                if (rad > 1) fill_ellipse_alpha(mx + ((t & 1) ? -2 : 2), ty_off, rad, rad + 3, 0xFFE86A4Au, (uint8_t)(120 - t * 22));
            }
            fill_ellipse_alpha(mx, my, 15, 15, 0xFFE86A4Au, 130);
            fill_ellipse_alpha(mx, my, 9, 9, 0xFFFFE066u, 210);
            draw_circle_outline(mx, my, 17 + ((elap >> 1) & 3), 0xFFFFF6CCu);
            if (p > 185) {
                int shock = (p - 185) >> 1;
                draw_circle_outline(tx, ty, shock + 6, 0xFFFFE066u);
                draw_circle_outline(tx, ty, shock + 12, 0xFFE86A4Au);
            }
            break;
        }
        case BVFX_STAR_BOLT: {
            /* 3 staggered homing star bolts weaving in a sine-wave ribbon! */
            for (int k = 0; k < 3; k++) {
                int kp = p - k * 34;
                if (kp < 0) continue;
                int cx = sx + (((tx - sx) * kp) >> 8);
                int cy = sy + (((ty - sy) * kp) >> 8) - ((HEARTH_SIN64[(kp >> 2) & 63] * 18) >> 7);
                int r = (k == 0) ? 9 : 6;
                fill_ellipse_alpha(cx, cy, r, r, 0xFF5AD2F4u, (uint8_t)(150 - k * 30));
                fill_rect_px(cx - 2, cy - 2, 5, 5, 0xFFFFFFFFu);
                draw_line_px(cx - r, cy, cx + r, cy, 0xFFFFF6CCu);
                draw_line_px(cx, cy - r, cx, cy + r, 0xFFFFF6CCu);
            }
            break;
        }
        case BVFX_PRISM_NOVA: {
            /* 4-way expanding diamond shockwave + crystal crossburst from target! */
            int r1 = 6 + ((p * 34) >> 8);
            int r2 = 4 + ((p * 20) >> 8);
            fill_ellipse_alpha(tx, ty, r2, r2, 0xFF5AD2F4u, 90);
            draw_circle_outline(tx, ty, r1, 0xFFFFF1A8u);
            draw_line_px(tx, ty - r1, tx + r1, ty, 0xFF9AD8F4u);
            draw_line_px(tx + r1, ty, tx, ty + r1, 0xFF9AD8F4u);
            draw_line_px(tx, ty + r1, tx - r1, ty, 0xFF9AD8F4u);
            draw_line_px(tx - r1, ty, tx, ty - r1, 0xFF9AD8F4u);
            fill_rect_px(tx - 3, ty - r1 - 3, 6, 6, 0xFFFFF6CCu);
            fill_rect_px(tx - 3, ty + r1 - 3, 6, 6, 0xFFFFF6CCu);
            fill_rect_px(tx - r1 - 3, ty - 3, 6, 6, 0xFFFFF6CCu);
            fill_rect_px(tx + r1 - 3, ty - 3, 6, 6, 0xFFFFF6CCu);
            break;
        }
        case BVFX_ENEMY_CLAW: {
            int cx = sx + (((tx - sx) * p) >> 8);
            int cy = sy + (((ty - sy) * p) >> 8);
            for (int k = -1; k <= 1; k++) {
                draw_line_px(cx - 10, cy - 8 + k * 4, cx + 10, cy + 8 + k * 4, 0xFFE85272u);
            }
            break;
        }
        case BVFX_GUARD_SHIELD: {
            int r = 14 + ((p * 10) >> 8);
            fill_ellipse_alpha(sx, sy, r - 2, r, 0xFF5AD2F4u, 80);
            draw_circle_outline(sx, sy, r, 0xFFFFFFFFu);
            draw_circle_outline(sx, sy, r - 3, 0xFF5AD2F4u);
            break;
        }
        case BVFX_HEAL_BLOOM: {
            int r = 10 + ((p * 18) >> 8);
            fill_ellipse_alpha(sx, sy, r, r / 2 + 4, 0xFF74D680u, 75);
            draw_circle_outline(sx, sy - (elap >> 1), r / 2 + 4, 0xFFFFF1A8u);
            for (int k = 0; k < 4; k++) {
                int ang = (int)(((st->frame_count << 1) + (uint32_t)(k << 4)) & 63u);
                int ox = (HEARTH_SIN64[ang] * 16) >> 7;
                int oy = sy + 6 - (p >> 3) - k * 4;
                fill_rect_px(sx + ox - 2, oy - 2, 4, 4, (k & 1) ? 0xFFFFF1A8u : 0xFF74D680u);
            }
            break;
        }
        case BVFX_FLAME_WHEEL: {
            /* 4 blazing fireballs orbiting rapidly around the dashing attacker! */
            draw_circle_outline(hx, hy, 18, 0xFFFF9F38u);
            for (int k = 0; k < 4; k++) {
                int ang = (int)(((st->frame_count << 2) + (uint32_t)(k << 4)) & 63u);
                int ox = (HEARTH_SIN64[(ang + 16) & 63] * 19) >> 7;
                int oy = (HEARTH_SIN64[ang] * 14) >> 7;
                fill_ellipse_alpha(hx + ox, hy + oy, 7, 7, 0xFFF25C2Au, 150);
                fill_rect_px(hx + ox - 2, hy + oy - 2, 5, 5, 0xFFFFF4B8u);
            }
            break;
        }
        case BVFX_FROST_SHARD: {
            /* 3 diagonal icicle spears raining from the upper sky onto target! */
            for (int k = 0; k < 3; k++) {
                int kp = p - k * 28;
                if (kp < 0) kp = 0;
                int fx = tx - 44 + ((kp * 44) >> 8) + (k - 1) * 11;
                int fy = ty - 62 + ((kp * 62) >> 8) - k * 6;
                draw_line_px(fx - 5, fy - 7, fx + 5, fy + 7, 0xFF8CF2FFu);
                draw_line_px(fx - 4, fy - 7, fx + 6, fy + 7, 0xFFFFFFFFu);
                fill_rect_px(fx - 2, fy - 2, 5, 5, 0xFFB8FAFFu);
            }
            if (p > 180) {
                draw_circle_outline(tx, ty, 6 + ((p - 180) >> 1), 0xFFB8FAFFu);
            }
            break;
        }
        case BVFX_LASER_BEAM: {
            int cx = sx + (((tx - sx) * p) >> 8);
            int cy = sy + (((ty - sy) * p) >> 8);
            draw_circle_outline(sx, sy, 8 + ((elap >> 1) & 3), 0xFF5AD2F4u);
            draw_line_px(sx, sy - 3, cx, cy - 3, 0xFF5AD2F4u);
            draw_line_px(sx, sy + 3, cx, cy + 3, 0xFF5AD2F4u);
            draw_line_px(sx, sy - 1, cx, cy - 1, 0xFFFFF6CCu);
            draw_line_px(sx, sy,     cx, cy,     0xFFFFFFFFu);
            draw_line_px(sx, sy + 1, cx, cy + 1, 0xFFFFF6CCu);
            fill_ellipse_alpha(cx, cy, 9, 9, 0xFF5AD2F4u, 165);
            fill_rect_px(cx - 3, cy - 3, 6, 6, 0xFFFFFFFFu);
            break;
        }
        case BVFX_HEART_SERENADE: {
            for (int k = 0; k < 3; k++) {
                int kp = p - k * 28;
                if (kp < 0) continue;
                if (kp > 256) kp = 256;
                int hx2 = sx + (((tx - sx) * kp) >> 8);
                int hy2 = sy + (((ty - sy) * kp) >> 8) - ((HEARTH_SIN64[(kp >> 3) & 31] * 24) >> 7) + ((k - 1) * 5);
                uint32_t hc = (k == 1) ? 0xFFFFF1A8u : 0xFFFF6B9Du;
                fill_rect_px(hx2 - 3, hy2 - 2, 3, 3, hc);
                fill_rect_px(hx2 + 1, hy2 - 2, 3, 3, hc);
                fill_rect_px(hx2 - 2, hy2, 5, 2, hc);
                fill_rect_px(hx2 - 1, hy2 + 2, 3, 1, hc);
            }
            if (p > 140) {
                draw_circle_outline(tx, ty - 6, 8 + ((p - 140) >> 2), 0xFFFF6B9Du);
            }
            break;
        }
        default:
            break;
    }
}

static void ensure_sdl2_battle_bg_decoded(uint8_t biome, uint8_t tod) {
    uint8_t b = (biome < BATTLE_BG_COUNT) ? biome : 0u;
    uint8_t t = (tod < 4u) ? tod : 1u;
    if (g_battle_bg_cached_biome == b && g_battle_bg_cached_tod == t) return;
    g_battle_bg_cached_biome = b;
    g_battle_bg_cached_tod = t;

    const uint8_t  *tiles = BATTLE_HI_TILE_PTRS[b];
    const uint16_t *map   = BATTLE_HI_MAP_PTRS[b];

    for (uint32_t ty = 0u; ty < BATTLE_BG_GEN_TH; ty++) {
        for (uint32_t tx = 0u; tx < BATTLE_BG_GEN_TW; tx++) {
            uint16_t w = map[ty * BATTLE_BG_GEN_TW + tx];
            uint32_t tid = (uint32_t)(w & 0x0FFFu);
            uint32_t pal = (uint32_t)((w >> 12) & 3u);
            uint32_t hf  = (uint32_t)((w >> 14) & 1u);
            uint32_t vf  = (uint32_t)((w >> 15) & 1u);
            const uint8_t *tptr = tiles + tid * 32u;
            const uint32_t *palp = BATTLE_HI_PALS[b][t][pal];
            for (uint32_t ly = 0u; ly < 8u; ly++) {
                uint32_t sy = vf ? (7u - ly) : ly;
                uint32_t *dst = g_battle_bg_fb + (ty * 8u + ly) * 320u + tx * 8u;
                for (uint32_t lx = 0u; lx < 8u; lx++) {
                    uint32_t sx = hf ? (7u - lx) : lx;
                    uint8_t byte = tptr[sy * 4u + (sx >> 1)];
                    uint8_t ci = ((sx & 1u) == 0u) ? (uint8_t)((byte >> 4) & 0x0Fu) : (uint8_t)(byte & 0x0Fu);
                    dst[lx] = palp[ci];
                }
            }
        }
    }
}

static void render_sdl2_battle_atmosphere(uint8_t biome, uint8_t tod, int w, uint32_t fc) {
    for (int i = 0; i < 14; i++) {
        int s1 = (i * 53 + 17) & 255;
        int s2 = (i * 97 + 41) & 255;
        int sw = (int)HEARTH_SIN64[((int)(fc >> 2) + i * 7) & 63] >> 4;

        if (biome == BIOME_FROST) {
            int px = (s1 * 2 + sw + (int)(fc >> 2)) % w;
            int py = (s2 + (int)(fc >> 1) + i * 11) % 154;
            if (px < 0) px += w;
            fill_rect_px(px, py, (i % 3 == 0) ? 2 : 1, 1, (i & 1) ? 0xFFB8E4FAu : 0xFFF4FCFFu);
        } else if (biome == BIOME_VOLCANO || biome == BIOME_BOARHOLD || biome == BIOME_INTERIOR) {
            if (biome == BIOME_INTERIOR && i >= 6) continue;
            int px = (biome == BIOME_INTERIOR) ? ((w >> 1) - 14 + (s1 % 28)) : ((s1 * 2 + sw) % w);
            int py = (biome == BIOME_INTERIOR) ? (84 - (int)((fc + (uint32_t)s2) % 34u))
                                               : (152 - (int)((fc + (uint32_t)s2) % 148u));
            if (px < 0) px += w;
            fill_rect_px(px, py, 2, 2, (((fc >> 2) + (uint32_t)i) & 1u) ? 0xFFFFE278u : 0xFFF4762Cu);
        } else if (biome == BIOME_SHRINE) {
            if (((fc + (uint32_t)(i * 13)) & 31u) < 22u) {
                int px = (s1 * 2 + sw) % w;
                int py = 146 - (int)(((fc >> 1) + (uint32_t)s2) % 120u);
                if (px < 0) px += w;
                fill_rect_px(px, py, 2, 2, (i & 1) ? 0xFF4CC8E8u : 0xFF9CF8FFu);
            }
        } else if (biome == BIOME_SEWER) {
            if (i < 6) {
                int px = 20 + ((s1 * 3) % (w - 40));
                int py = 24 + (int)((fc * 2u + (uint32_t)s2) % 74u);
                fill_rect_px(px, py, 1, 3, 0xFF7CE4C8u);
            } else if (((fc >> 3) + (uint32_t)i) & 1u) {
                int px = (s1 * 2 + (int)(fc >> 1)) % w;
                int py = 89 + (i % 9);
                fill_rect_px(px, py, 4, 1, 0xFF8CF2D4u);
            }
        } else if (biome == BIOME_DESERT) {
            int px = (s1 * 3 + (int)(fc * 2u)) % w;
            int py = 74 + (s2 % 78);
            fill_rect_px(px, py, 4, 1, (tod == 3u) ? 0xFF7B8CB2u : 0xFFFCE4A2u);
        } else if (biome == BIOME_SEA || biome == BIOME_PARADISE) {
            if ((((fc >> 3) + (uint32_t)i) % 3u) == 0u) {
                int px = (s1 * 2 + (int)(fc >> 2)) % w;
                int py = ((biome == BIOME_SEA) ? 66 : 60) + (s2 % 34);
                fill_rect_px(px, py, 4, 1, (tod == 3u) ? 0xFFA8D4FAu : 0xFFFFFFFFu);
            }
        } else if (biome == BIOME_FOREST) {
            int px = (s1 * 2 + sw + (int)(fc >> 2)) % w;
            int py = (s2 + (int)(fc >> 1)) % 148;
            if (px < 0) px += w;
            fill_rect_px(px, py, 2, 2, (tod == 3u) ? 0xFF7CE8A8u : ((i & 1) ? 0xFFF2A444u : 0xFF7EC864u));
        } else if (biome == BIOME_TOWN) {
            if (tod >= 2u || (i & 1) == 0) {
                int px = (s1 * 2 + sw) % w;
                int py = 46 + (int)(((uint32_t)s2 + (fc >> 2)) % 100u);
                if (px < 0) px += w;
                fill_rect_px(px, py, 2, 1, (tod >= 2u) ? 0xFFFFE478u : 0xFFFFF4C8u);
            }
        } else {
            int px = (s1 * 2 + (int)(fc >> 1) + sw) % w;
            int py = (s2 + (int)(fc >> 2)) % 146;
            if (px < 0) px += w;
            if (tod == 3u) {
                if (((fc + (uint32_t)(i * 17)) & 31u) < 18u) fill_rect_px(px, py, 2, 2, 0xFFE8FF88u);
            } else {
                fill_rect_px(px, py, 2, 1, (i & 1) ? 0xFFF6A8B0u : 0xFFFFF6D6u);
            }
        }
    }
}

static void render_battle_scene(const HearthState *st, const HearthPpuPacket *ppu) {
    int w = (int)g_ppu_w;
    int h = (int)g_ppu_h;
    uint8_t biome = st->battle.biome;
    uint8_t tod   = st->time_of_day;
    int src_x0 = (w < 320) ? ((320 - w) >> 1) : 0;

    /* 1. Hand-Pixelated 60-Color 16-Bit 3/4 Isometric Battle Stage (rows 0..159) */
    ensure_sdl2_battle_bg_decoded(biome, tod);
    for (int y = 0; y < 160 && y < h; y++) {
        memcpy(&g_fb[y * FB_MAX_W], &g_battle_bg_fb[y * 320 + src_x0], (size_t)w * sizeof(uint32_t));
    }
    if (h > 160) {
        fill_rect_px(0, 160, w, h - 160, 0xFF0D101Au);
    }

    /* 2. Dynamic Biome Ambient Particles & Atmospheric Shimmer */
    render_sdl2_battle_atmosphere(biome, tod, w, ppu->frame_count);


    /* Ni No Kuni Soul-Arc Swap Beam */
    if (st->battle.phase == BPHASE_SWAP_ARC) {
        int t = (int)st->battle.swap_arc_fp;
        int sx = st->battle.wizard_back_x + ppu->shake_x;
        int sy = st->battle.wizard_back_y - 10 + ppu->shake_y;
        int ex = st->battle.hero_home_x + ppu->shake_x;
        int ey = st->battle.hero_home_y - 10 + ppu->shake_y;
        int orb_x = sx + (((ex - sx) * t) >> 8);
        int orb_y = sy + (((ey - sy) * t) >> 8) - ((HEARTH_SIN64[(t >> 3) & 31] * 26) >> 7);
        draw_line_px(sx, sy, orb_x, orb_y, pal_col(1, 11));
        fill_ellipse_alpha(orb_x, orb_y, 7, 7, pal_col(1, 10), 180);
        fill_rect_px(orb_x - 3, orb_y - 3, 6, 6, 0xFFFFFFFFu);
    }

    /* Draw Y-sorted OAM battle sprites */
    for (uint8_t i = 0; i < ppu->oam_count; i++) {
        const HearthOamSprite *o = &ppu->oam[i];
        draw_oam_sprite(o, o->x + ppu->shake_x, o->y + ppu->shake_y, ppu->frame_count);
    }

    /* Sea-of-Stars Choreographed Battle VFX */
    render_battle_vfx(st, ppu);

    /* Enemy HP bars, Charmed Aura, Target Arrow, and Spell Lock Badges */
    for (uint8_t i = 0; i < st->battle.enemy_count; i++) {
        const HearthBattleEnemy *e = &st->battle.enemies[i];
        if (!e->alive) continue;
        int ex = e->x + ppu->shake_x;
        int ey = e->y + ppu->shake_y - (e->is_boss ? 36 : 22);

        if (e->charmed) {
            int pulse = ((ppu->frame_count >> 3) & 1u) ? 16 : 14;
            draw_circle_outline(ex, e->y + ppu->shake_y - 10, pulse, 0xFFFF6B9Du);
            draw_text_centered(ex, e->y + ppu->shake_y + 6, "SMITTEN!", 0xFFFF9EC2u, true);
        }

        /* Target selector chevron */
        if (st->battle.phase == BPHASE_COMMAND && st->battle.selected_enemy == i) {
            int bounce = ((ppu->frame_count >> 3) & 1u) ? -2 : 0;
            draw_text_centered(ex, ey - 20 + bounce, "V", e->charmed ? 0xFFFF6B9Du : 0xFFFFF1A8u, true);
        }

        /* HP Bar */
        int bw = e->is_boss ? 44 : 28;
        int bx = ex - bw / 2;
        fill_rect_px(bx - 1, ey - 1, bw + 2, 5, 0xFF14101Au);
        int fill = (e->max_hp > 0) ? (bw * e->hp) / e->max_hp : 0;
        if (fill < 0) fill = 0;
        fill_rect_px(bx, ey, fill, 3, e->charmed ? 0xFFFF6B9Du : (e->staggered ? 0xFFF5B841u : 0xFFE04E4Eu));

        /* Spell Locks Row */
        if (e->lock_count > 0 && !e->charmed) {
            int row_w = e->lock_count * 10 + 10;
            int lx = ex - row_w / 2;
            int ly = ey - 11;
            char tbuf[4];
            tbuf[0] = (char)('0' + (e->charge_turns % 10));
            tbuf[1] = '\0';
            fill_rect_px(lx - 1, ly - 1, 9, 9, 0xFF191421u);
            draw_text(lx + 1, ly, tbuf, (e->charge_turns <= 1) ? 0xFFFF5555u : 0xFFFFF1A8u, false);
            lx += 11;
            for (uint8_t k = 0; k < e->lock_count; k++) {
                uint32_t lcol = (e->locks[k] == LOCK_SWORD) ? 0xFFF5B841u
                              : (e->locks[k] == LOCK_SUN)   ? 0xFFE86A4Au : 0xFF5AD2F4u;
                const char *ch = (e->locks[k] == LOCK_SWORD) ? "S"
                               : (e->locks[k] == LOCK_SUN)   ? "O" : "*";
                if (e->broken_locks[k]) {
                    fill_rect_px(lx, ly, 8, 8, 0xFF282430u);
                    draw_rect_outline(lx, ly, 8, 8, 0xFF555060u);
                } else {
                    fill_rect_px(lx, ly, 8, 8, 0xFF1B1726u);
                    draw_rect_outline(lx, ly, 8, 8, lcol);
                    draw_text(lx + 2, ly + 1, ch, lcol, false);
                }
                lx += 10;
            }
        }
    }

    /* Timed Hit / Parry Converging Ring  OR  Expanding Musical Serenade Harmony Ripple! */
    if (st->battle.ring.active) {
        int rx = st->battle.ring.x + ppu->shake_x;
        int ry = st->battle.ring.y + ppu->shake_y;
        bool is_serenade = st->battle.ring.is_serenade;
        bool is_parry = st->battle.ring.is_parry;
        bool in_sweet = st->battle.ring.progress_fp >= st->battle.ring.sweet_start_fp;

        if (is_serenade) {
            /* Expanding musical rose-gold Harmony Ripple (distinct from shrinking combat rings!) */
            int wave_r = 6 + ((int)st->battle.ring.progress_fp * 20) / 256;
            uint32_t halo_col = in_sweet ? 0xFFFFE478u : 0xFFFF8CB6u;
            uint32_t wave_col = (st->battle.ring.result == 1u) ? 0xFFFFFFFFu : (in_sweet ? 0xFFFFF4C8u : 0xFFFF6B9Du);
            if (in_sweet) {
                fill_ellipse_alpha(rx, ry, 24, 24, 0xFFFF6B9Du, 52);
            }
            draw_circle_outline(rx, ry, 24, halo_col);
            draw_circle_outline(rx, ry, wave_r, wave_col);
            if (wave_r > 4) draw_circle_outline(rx, ry, wave_r - 2, 0xFFFFC2D8u);
            /* Twin orbiting musical sparkles on the expanding wave */
            {
                uint32_t ang = (st->frame_count * 3u) & 63u;
                int sx1 = rx + ((HEARTH_SIN64[(ang + 16u) & 63u] * wave_r) >> 7);
                int sy1 = ry + ((HEARTH_SIN64[ang] * wave_r) >> 7);
                int sx2 = rx - ((HEARTH_SIN64[(ang + 16u) & 63u] * wave_r) >> 7);
                int sy2 = ry - ((HEARTH_SIN64[ang] * wave_r) >> 7);
                fill_rect_px(sx1 - 1, sy1 - 1, 3, 3, 0xFFFFF4B8u);
                fill_rect_px(sx2 - 1, sy2 - 1, 3, 3, 0xFFFFC2D8u);
            }
            if (in_sweet && st->battle.ring.result == 0u) {
                const char *scue = (st->battle.serenade_beat_stage == 0u)
                    ? ">> [Space] HARMONIZE! <<"
                    : ">> [Space] ECHO HEART! <<";
                draw_text_centered(rx, ry - 30, scue, 0xFFFFE884u, true);
            } else if (st->battle.ring.result == 0u) {
                const char *swait = (st->battle.serenade_beat_stage == 0u) ? "Beat 1: Call..." : "Beat 2: Echo...";
                draw_text_centered(rx, ry - 30, swait, 0xFFFFC2D8u, true);
            }
        } else {
            int rem = 256 - (int)st->battle.ring.progress_fp;
            if (rem < 0) rem = 0;
            int outer_r = 10 + (rem * 28) / 256;
            uint32_t base_col = is_parry ? 0xFF5AD2F4u : 0xFFF5B841u;
            uint32_t ring_col = in_sweet ? 0xFFFFF1A8u : base_col;
            if (in_sweet) {
                fill_ellipse_alpha(rx, ry, 12, 12, base_col, 85);
            }
            draw_circle_outline(rx, ry, 10, in_sweet ? 0xFFFFFFFFu : base_col);
            draw_circle_outline(rx, ry, outer_r, ring_col);
            draw_circle_outline(rx, ry, outer_r - 1, ring_col);
            if (in_sweet) {
                const char *cue = is_parry ? ">> [Space] Parry! <<" : ">> [Space] Strike! <<";
                draw_text_centered(rx, ry - 22, cue, 0xFFFFF1A8u, true);
            } else {
                const char *wait_cue = is_parry ? "Wait to Parry..." : "Time [Space]...";
                draw_text_centered(rx, ry - 22, wait_cue, 0xFF9AD8F4u, true);
            }
        }
    }

    /* Top Action Banner */
    if (st->battle.banner_frames > 0 && st->battle.banner[0] != '\0') {
        fill_rect_alpha(w / 2 - 104, 6, 208, 14, 0xFF14111Du, 215);
        draw_rect_outline(w / 2 - 104, 6, 208, 14, 0xFFE8B43Cu);
        draw_text_centered(w / 2, 10, st->battle.banner, 0xFFFFF6CCu, true);
    }

    /* Bottom Classic 16-Bit JRPG Battle HUD Bar (supports 6 familiars + 3 attacks + Serenade!) */
    int hud_y = h - 68;
    fill_rect_alpha(4, hud_y, w - 8, 64, 0xFF161322u, 240);
    draw_rect_outline(4, hud_y, w - 8, 64, 0xFFE8B852u);
    draw_rect_outline(5, hud_y + 1, w - 10, 62, 0xFF5C4A28u);

    uint8_t pcnt = st->party_count;
    if (pcnt == 0u) pcnt = 1u;
    if (pcnt > HEARTH_MAX_PARTY) pcnt = HEARTH_MAX_PARTY;
    uint8_t aslot = (st->battle.active_slot < pcnt) ? st->battle.active_slot : 0u;
    const HearthPartyMember *act_pm = &st->party[aslot];
    bool can_serenade = (st->battle.selected_enemy < st->battle.enemy_count &&
                         st->battle.enemies[st->battle.selected_enemy].alive &&
                         st->battle.enemies[st->battle.selected_enemy].charmed);
    bool can_heartburst = (!can_serenade && st->spirit_gauge >= 100u);

    char hdr_left[36];
    snprintf(hdr_left, sizeof(hdr_left), "Lv.%u [Q/E] Swap (%u/%u)",
             (unsigned)st->hero_level, (unsigned)(aslot + 1u), (unsigned)pcnt);
    draw_text(8, hud_y + 3, hdr_left, 0xFF9AD8F4u, false);

    /* 3-Pip FFVII-Style Spirit Limit Break Bar (persists across battles!) */
    {
        int spx = w - 102;
        int spy = hud_y + 3;
        bool sp_full = (st->spirit_gauge >= 100u);
        draw_text(spx, spy, sp_full ? "LIMIT!" : "SP", sp_full ? 0xFFFFE878u : 0xFFE8B852u, false);
        int bar_x = spx + (sp_full ? 34 : 16);
        for (int pip = 0; pip < 3; pip++) {
            int px = bar_x + pip * 19;
            int p_start = pip * 33;
            int p_span = (pip == 2) ? 34 : 33;
            int rem = (int)st->spirit_gauge - p_start;
            int pw = (rem <= 0) ? 0 : ((rem >= p_span) ? 15 : (rem * 15) / p_span);
            fill_rect_px(px, spy, 17, 7, 0xFF0C0E16u);
            draw_rect_outline(px, spy, 17, 7, sp_full ? 0xFFFFF1A8u : 0xFF7A6338u);
            if (pw > 0) {
                uint32_t col = sp_full ? (((st->frame_count & 8u) != 0u) ? 0xFFFFFFFFu : 0xFFFFE36Eu)
                             : ((pw >= 15) ? 0xFFF5B841u : 0xFFC48A28u);
                fill_rect_px(px + 1, spy + 1, pw, 5, col);
            }
        }
    }

    /* 2x3 Command Grid: Basic, Skill 1, Skill 2 / Guard, Tonic, Serenade! or Heartburst! */
    int cmd_count = (can_serenade || can_heartburst) ? 6 : 5;
    int tab_w = (w - 16) / 3;
    for (int i = 0; i < cmd_count; i++) {
        int col = i % 3;
        int row = i / 3;
        int tx = 8 + col * tab_w;
        int ty = hud_y + 12 + row * 12;
        bool sel = (st->battle.selected_cmd == (uint8_t)i);
        bool is_ser = (i == 5 && can_serenade);
        bool is_hb  = (i == 5 && can_heartburst);
        uint32_t bg = (sel && st->battle.phase == BPHASE_COMMAND)
                    ? (is_ser ? 0xFF5A2244u : (is_hb ? 0xFF5A4218u : 0xFF3A2E58u))
                    : (is_ser ? 0xFF3A182Cu : (is_hb ? 0xFF3A2A10u : 0xFF211C31u));
        uint32_t bd = (sel && st->battle.phase == BPHASE_COMMAND)
                    ? (is_ser ? 0xFFFF8CB6u : (is_hb ? 0xFFFFF49Cu : 0xFFFFF1A8u))
                    : (is_ser ? 0xFFD45082u : (is_hb ? 0xFFE8B852u : 0xFF4A4262u));
        fill_rect_px(tx, ty, tab_w - 3, 11, bg);
        draw_rect_outline(tx, ty, tab_w - 3, 11, bd);

        char label[24];
        if (i == 0) {
            snprintf(label, sizeof(label), "%s%.10s", sel ? ">" : "", act_pm->basic_name);
        } else if (i == 1) {
            snprintf(label, sizeof(label), "%s%.8s %u", sel ? ">" : "", act_pm->skill_name, (unsigned)act_pm->skill_cost);
        } else if (i == 2) {
            snprintf(label, sizeof(label), "%s%.8s %u", sel ? ">" : "", act_pm->skill2_name, (unsigned)act_pm->skill2_cost);
        } else if (i == 3) {
            snprintf(label, sizeof(label), "%sGUARD", sel ? ">" : "");
        } else if (i == 4) {
            snprintf(label, sizeof(label), "%sTONIC:%u", sel ? ">" : "", (unsigned)st->potions);
        } else if (is_hb) {
            snprintf(label, sizeof(label), "%sHEARTBURST!", sel ? ">" : "");
        } else {
            snprintf(label, sizeof(label), "%sSERENADE!", sel ? ">" : "");
        }
        draw_text_centered(tx + (tab_w - 3) / 2, ty + 2, label,
                           is_ser ? 0xFFFFC2D8u : (is_hb ? 0xFFFFF09Cu : (sel ? 0xFFFFF1A8u : 0xFFD0CCC4u)), false);
    }

    /* Bottom Row inside HUD: Active 3-card page of Party / Familiars (supports all 6!) */
    int page_start = (aslot >= 3u) ? 3 : 0;
    int card_w = (w - 16) / 3;
    for (int k = 0; k < 3; k++) {
        int i = page_start + k;
        if (i >= (int)pcnt) break;
        const HearthPartyMember *pm = &st->party[i];
        int cx = 8 + k * card_w;
        int cy = hud_y + 37;
        bool active = (aslot == (uint8_t)i);
        fill_rect_px(cx, cy, card_w - 3, 24, active ? 0xFF2B2446u : 0xFF1D192Bu);
        draw_rect_outline(cx, cy, card_w - 3, 24, active ? 0xFFF5B841u : 0xFF4C4562u);

        char hdr[18];
        snprintf(hdr, sizeof(hdr), "%s%.9s", active ? "*" : "", pm->name);
        draw_text(cx + 3, cy + 2, hdr, active ? 0xFFFFF1A8u : 0xFFD0CCC4u, false);

        char hpbuf[32];
        snprintf(hpbuf, sizeof(hpbuf), "H%d/%d M%d", pm->hp, pm->max_hp, pm->mp);
        draw_text(cx + 3, cy + 10, hpbuf, 0xFFA8D678u, false);

        int bar_w = card_w - 9;
        int hfill = (pm->max_hp > 0) ? (bar_w * pm->hp) / pm->max_hp : 0;
        int mfill = (pm->max_mp > 0) ? (bar_w * pm->mp) / pm->max_mp : 0;
        fill_rect_px(cx + 3, cy + 18, bar_w, 2, 0xFF2E1A22u);
        fill_rect_px(cx + 3, cy + 18, hfill, 2, 0xFF74B461u);
        fill_rect_px(cx + 3, cy + 21, bar_w, 2, 0xFF1A2438u);
        fill_rect_px(cx + 3, cy + 21, mfill, 2, 0xFF5AD2F4u);
    }
}

static void render_particles_and_text(const HearthState *st, const HearthPpuPacket *ppu) {
    /* Particles */
    for (int i = 0; i < HEARTH_MAX_PARTICLES; i++) {
        const HearthParticle *p = &st->particles[i];
        if (!p->active) continue;
        int x = FROM_FP(p->fx) + (p->screen_space ? ppu->shake_x : -ppu->cam_x + ppu->shake_x);
        int y = FROM_FP(p->fy) + (p->screen_space ? ppu->shake_y : -ppu->cam_y + ppu->shake_y);
        uint32_t col = pal_col(p->pal_idx, p->col_idx);
        if (p->kind == 2) {
            int max_l = p->max_life > 0 ? (int)p->max_life : 1;
            int prog = max_l - (int)p->life;
            int rx = 3 + (prog * 11) / max_l;
            int ry = 1 + (prog * 5) / max_l;
            int env = (prog < max_l / 3) ? (prog * 3) : ((max_l - prog) * 3) / 2;
            int ai = (env * 140) / max_l;
            uint8_t a = (uint8_t)(ai > 140 ? 140 : (ai < 0 ? 0 : ai));
            for (int deg = 0; deg < 64; deg += 2) {
                int ox = (HEARTH_SIN64[(deg + 16) & 63] * rx) >> 7;
                int oy = (HEARTH_SIN64[deg & 63] * ry) >> 7;
                put_px_blend(x + ox, y + oy, col, a);
            }
        } else if (!p->screen_space && p->kind == 3 && p->vy == 0 &&
                   ((p->pal_idx == 1 && p->col_idx == 14) || (p->pal_idx == 3 && p->col_idx == 15))) {
            put_px_blend(x - 1, y, col, 130);
            put_px_blend(x,     y, col, 165);
            put_px_blend(x + 1, y, col, 130);
        } else {
            fill_rect_px(x, y, p->size, p->size, col);
        }
    }

    /* Floating Popups */
    for (int i = 0; i < HEARTH_MAX_FTEXT; i++) {
        const HearthFloatText *ft = &st->ftexts[i];
        if (!ft->active) continue;
        int x = ft->x + (ft->world_space ? -ppu->cam_x : 0) + ppu->shake_x;
        int y = ft->y + (ft->world_space ? -ppu->cam_y : 0) + ppu->shake_y;
        draw_text_centered(x, y, ft->text, pal_col(ft->pal_idx, ft->col_idx), true);
    }
}

static void render_dialogue_overlay(const HearthState *st) {
    if (!st->dialogue.active) return;
    int w = (int)g_ppu_w;
    int h = (int)g_ppu_h;
    bool show_choices = (st->dialogue.finished && st->dialogue.next_text == NULL && st->dialogue.choice_count > 0);
    int choice_rows = show_choices ? (int)st->dialogue.choice_count : 0;
    int bx = 8, bw = w - 16;
    int est_text_w = (st->dialogue.portrait_id >= 1 && st->dialogue.portrait_id <= CINEMA_SDL_PORTRAIT_COUNT)
                   ? (bw - 54) : (bw - 43);
    int text_lines = count_wrapped_lines(est_text_w, st->dialogue.full_text, st->dialogue.full_len);
    int text_h = 18 + text_lines * 10;
    if (text_h < 48) text_h = 48;
    int bh = text_h + choice_rows * 13;
    if (bh > h - 26) bh = h - 26;
    int by = h - bh - 6;

    fill_rect_alpha(bx, by, bw, bh, 0xFF171423u, 240);
    draw_rect_outline(bx, by, bw, bh, 0xFFE8B852u);
    draw_rect_outline(bx + 1, by + 1, bw - 2, bh - 2, 0xFF544324u);

    /* Speaker Nameplate */
    if (st->dialogue.speaker && st->dialogue.speaker[0] != '\0') {
        int nw = (int)strlen(st->dialogue.speaker) * 6 + 10;
        fill_rect_px(bx + 6, by - 11, nw, 12, 0xFF28203Cu);
        draw_rect_outline(bx + 6, by - 11, nw, 12, 0xFFE8B852u);
        draw_text(bx + 11, by - 8, st->dialogue.speaker, 0xFFFFF1A8u, true);
    }

    /* Painted 40x40 Character Bust Portrait (Chapter 1) or Evertale Pixel Portrait Fallback */
    int text_x = bx + 8;
    int text_w = bw - 16;
    if (st->dialogue.portrait_id >= 1 && st->dialogue.portrait_id <= CINEMA_SDL_PORTRAIT_COUNT) {
        const uint16_t *psrc = CINEMA_SDL_PORTRAITS[st->dialogue.portrait_id - 1];
        int px = bx + 6;
        int py = by + 6;
        int psize = 34;
        fill_rect_px(px - 1, py - 1, psize + 2, psize + 2, 0xFF1F192Eu);
        draw_rect_outline(px - 1, py - 1, psize + 2, psize + 2, 0xFFE8B852u);
        for (int dy = 0; dy < psize; dy++) {
            int sy = (dy * CINEMA_SDL_PORT_H) / psize;
            const uint16_t *srow = &psrc[sy * CINEMA_SDL_PORT_W];
            for (int dx = 0; dx < psize; dx++) {
                int sx = (dx * CINEMA_SDL_PORT_W) / psize;
                put_px(px + dx, py + dy, rgb565_to_argb(srow[sx]));
            }
        }
        text_x = bx + 46;
        text_w = bw - 54;
    } else {
        const char *spk = st->dialogue.speaker;
        int portrait_id = 0;
        if (spk && spk[0] != '\0') {
            if (strstr(spk, "Rowan")) portrait_id = 1;
            else if (strstr(spk, "Pip")) portrait_id = 2;
            else if (strstr(spk, "Elder") || strstr(spk, "Wren")) portrait_id = 3;
            else if (strstr(spk, "Clara")) portrait_id = 4;
            else if (strstr(spk, "Guard") || strstr(spk, "Bram")) portrait_id = 5;
        }
        if (portrait_id != 0) {
            int px = bx + 6;
            int py = by + 7;
            fill_rect_px(px, py, 24, 24, 0xFF231D36u);
            draw_rect_outline(px, py, 24, 24, 0xFF8B6A36u);
            int cx = px + 12;
            int cy = py + 21;
            switch (portrait_id) {
                case 1:
                    draw_pixel_art(HERO_BODY, 7, cx, cy, 8, 9, 1, false, false, FP_ONE, FP_ONE);
                    draw_pixel_art(HERO_HEAD_DOWN, 7, cx, cy, 8, 16, 1, false, false, FP_ONE, FP_ONE);
                    break;
                case 2:
                    draw_pixel_art(PIP_FRAME0, 16, cx, cy - 1, 8, 16, 1, false, false, FP_ONE, FP_ONE);
                    break;
                case 3:
                    draw_pixel_art(NPC_ELDER_ART, 12, cx, cy - 2, 8, 12, 2, false, false, FP_ONE, FP_ONE);
                    break;
                case 4:
                    draw_pixel_art(NPC_CLARA_ART, 12, cx, cy - 2, 8, 12, 2, false, false, FP_ONE, FP_ONE);
                    break;
                case 5:
                    draw_pixel_art(NPC_GUARD_ART, 12, cx, cy - 2, 8, 12, 2, false, false, FP_ONE, FP_ONE);
                    break;
                default:
                    break;
            }
            text_x = bx + 35;
            text_w = bw - 43;
        }
    }

    draw_text_wrapped(text_x, by + 7, text_w, st->dialogue.full_text, st->dialogue.visible_chars, 0xFFF4EEDCu);

    if (st->dialogue.finished) {
        if (show_choices) {
            /* Stack choices vertically (full-width rows) so long labels NEVER overlap! */
            int cy = by + bh - choice_rows * 13 - 4;
            for (uint8_t i = 0; i < st->dialogue.choice_count; i++) {
                bool sel = (st->dialogue.selected_choice == i);
                int row_y = cy + (int)i * 13;
                if (sel) {
                    fill_rect_px(bx + 6, row_y - 2, bw - 12, 11, 0xFF33294Eu);
                    draw_rect_outline(bx + 6, row_y - 2, bw - 12, 11, 0xFFF5B841u);
                    draw_text(bx + 10, row_y, ">", 0xFFFFF1A8u, true);
                }
                draw_text(bx + 18, row_y, st->dialogue.choices[i].label, sel ? 0xFFFFF1A8u : 0xFFB8B2C4u, true);
            }
        } else if ((st->frame_count >> 4) & 1u) {
            const char *cue = (st->dialogue.next_text != NULL) ? "[A] More" : "[A]";
            int cw = (int)strlen(cue) * 6 + 6;
            draw_text(bx + bw - cw, by + bh - 11, cue, 0xFFF5B841u, true);
        }
    }
}

static void render_shop_overlay(const HearthState *st) {
    if (st->mode != MODE_SHOP || !st->shop.active) return;
    int w = (int)g_ppu_w;
    int h = (int)g_ppu_h;
    int bx = 14, by = 16, bw = w - 28, bh = h - 32;
    char buf[64];

    fill_rect_alpha(bx, by, bw, bh, 0xFF161322u, 242);
    draw_rect_outline(bx, by, bw, bh, 0xFFE8B852u);
    draw_rect_outline(bx + 1, by + 1, bw - 2, bh - 2, 0xFF5C4A28u);

    draw_text(bx + 8, by + 7, st->shop.title ? st->shop.title : "Evertale Shop", 0xFFFFF1A8u, true);
    snprintf(buf, sizeof(buf), "%uG", (unsigned)st->guilders);
    draw_text(bx + bw - (int)strlen(buf) * 6 - 8, by + 7, buf, 0xFFF5B841u, true);

    /* Tabs: BUY / SELL FISH */
    int tw = (bw - 20) / 2;
    fill_rect_px(bx + 8, by + 19, tw, 12, st->shop.tab == 0 ? 0xFF3A2E58u : 0xFF211C31u);
    draw_rect_outline(bx + 8, by + 19, tw, 12, st->shop.tab == 0 ? 0xFFFFF1A8u : 0xFF4A4262u);
    draw_text_centered(bx + 8 + tw / 2, by + 22, "Buy Supplies", st->shop.tab == 0 ? 0xFFFFF1A8u : 0xFFB0AAB8u, false);

    fill_rect_px(bx + 12 + tw, by + 19, tw, 12, st->shop.tab == 1 ? 0xFF3A2E58u : 0xFF211C31u);
    draw_rect_outline(bx + 12 + tw, by + 19, tw, 12, st->shop.tab == 1 ? 0xFFFFF1A8u : 0xFF4A4262u);
    draw_text_centered(bx + 12 + tw + tw / 2, by + 22, "Sell Fish", st->shop.tab == 1 ? 0xFFFFF1A8u : 0xFFB0AAB8u, false);

    int rows = (st->shop.tab == 0) ? HEARTH_SHOP_ITEM_COUNT : HEARTH_FISH_SPECIES;
    int vis = (rows > 6) ? 6 : rows;
    int start_row = (st->shop.cursor >= 6) ? (int)st->shop.cursor - 5 : 0;
    if (start_row + vis > rows) start_row = rows - vis;
    if (start_row < 0) start_row = 0;
    for (int k = 0; k < vis; k++) {
        int i = start_row + k;
        int ry = by + 36 + k * 16;
        bool sel = (st->shop.cursor == (uint8_t)i);
        if (sel) {
            fill_rect_px(bx + 8, ry - 2, bw - 16, 14, 0xFF2D2548u);
            draw_rect_outline(bx + 8, ry - 2, bw - 16, 14, 0xFFF5B841u);
            draw_text(bx + 11, ry + 1, ">", 0xFFFFF1A8u, false);
        }
        if (st->shop.tab == 0) {
            const HearthShopItem *it = &HEARTH_SHOP_ITEMS[i];
            draw_text(bx + 20, ry + 1, it->name, sel ? 0xFFFFF1A8u : 0xFFE6E0D4u, false);
            snprintf(buf, sizeof(buf), "%uG", (unsigned)it->price);
            draw_text(bx + bw - (int)strlen(buf) * 6 - 12, ry + 1, buf, 0xFFF5B841u, false);
        } else {
            const HearthFishInfo *fi = &HEARTH_FISH_TABLE[i];
            uint8_t qty = st->fish_bag[i];
            snprintf(buf, sizeof(buf), "%.14s X%u", fi->name, (unsigned)qty);
            draw_text(bx + 20, ry + 1, buf, qty > 0 ? (sel ? 0xFFFFF1A8u : 0xFFA8D678u) : 0xFF706B7Cu, false);
            snprintf(buf, sizeof(buf), "+%uG", (unsigned)fi->sell_price);
            draw_text(bx + bw - (int)strlen(buf) * 6 - 12, ry + 1, buf, qty > 0 ? 0xFFF5B841u : 0xFF605B6Cu, false);
        }
    }

    /* Footer feedback / item description */
    int fy = by + bh - 32;
    fill_rect_px(bx + 8, fy, bw - 16, 14, 0xFF221D34u);
    if (st->shop.msg_timer > 0 && st->shop.msg[0] != '\0') {
        draw_text_centered(w / 2, fy + 4, st->shop.msg, 0xFFA8D678u, false);
    } else if (st->shop.tab == 0 && st->shop.cursor < HEARTH_SHOP_ITEM_COUNT) {
        draw_text_centered(w / 2, fy + 4, HEARTH_SHOP_ITEMS[st->shop.cursor].desc, 0xFF9AD8F4u, false);
    } else {
        draw_text_centered(w / 2, fy + 4, "Sell caught fish for Guilders", 0xFF9AD8F4u, false);
    }
    draw_text_centered(w / 2, by + bh - 14, "[A/D] Tab  [W/S] Pick  [Space] Deal  [X] Exit", 0xFFD0C4A8u, false);
}

static void draw_menu_icon16(int x, int y, uint8_t icon_idx, bool dimmed) {
    if (icon_idx >= MENU_ART_ICON_COUNT) return;
    const uint8_t *px = MENU_ART_ICONS_16X16[icon_idx];
    for (int dy = 0; dy < 16; dy++) {
        for (int dx = 0; dx < 16; dx++) {
            uint8_t ci = px[dy * 16 + dx];
            if (ci == 0u) continue;
            uint32_t rgb = MENU_ART_PAL_RGB[ci];
            if (dimmed) {
                uint32_t r = (((rgb >> 16) & 0xFFu) * 145u) >> 8;
                uint32_t g = (((rgb >> 8)  & 0xFFu) * 155u) >> 8;
                uint32_t b = ((rgb         & 0xFFu) * 145u) >> 8;
                rgb = (r << 16) | (g << 8) | b;
            }
            put_px(x + dx, y + dy, 0xFF000000u | rgb);
        }
    }
}

static void draw_grandia_panel(int x, int y, int bw, int bh, bool active, bool rose_tint) {
    /* Grandia-inspired mottled sage-moss tapestry interior + antique brass 3D bevel frame */
    uint32_t base_a = rose_tint ? 0xFF4F223Au : (active ? 0xFF4B623Cu : 0xFF334734u);
    uint32_t base_b = rose_tint ? 0xFF3F1A2Eu : (active ? 0xFF3D5232u : 0xFF2B3D2Cu);
    uint32_t base_c = rose_tint ? 0xFF5C2944u : (active ? 0xFF567044u : 0xFF3D543Du);
    for (int dy = 2; dy < bh - 2; dy++) {
        int py = y + dy;
        for (int dx = 2; dx < bw - 2; dx++) {
            int px = x + dx;
            uint32_t hsh = (uint32_t)(((px * 37) ^ (py * 91) ^ ((px >> 2) * 17)) & 7);
            uint32_t col = (hsh == 0u) ? base_c : ((hsh < 3u) ? base_b : base_a);
            put_px(px, py, col);
        }
    }
    /* Soft drop shadow */
    fill_rect_alpha(x + 2, y + bh, bw, 2, 0xFF101A12u, 150);
    fill_rect_alpha(x + bw, y + 2, 2, bh, 0xFF101A12u, 130);
    /* Outer dark pine ink, bright parchment-brass bevel, warm bronze inner groove */
    draw_rect_outline(x, y, bw, bh, 0xFF1A251Bu);
    draw_rect_outline(x + 1, y + 1, bw - 2, bh - 2,
                      rose_tint ? 0xFFFFB4CEu : (active ? 0xFFFFF4C2u : 0xFFEAD9ADu));
    draw_rect_outline(x + 2, y + 2, bw - 4, bh - 4,
                      rose_tint ? 0xFF9C4668u : (active ? 0xFFC6983Eu : 0xFF7D6238u));
}

static uint8_t sdl_party_portrait_id(uint8_t sprite_id) {
    if (sprite_id == SPR_HERO)               return (uint8_t)PORTRAIT_ROWAN;
    if (sprite_id == SPR_FAMILIAR_BRAMBLE)   return (uint8_t)PORTRAIT_BRAMBLE;
    if (sprite_id == SPR_FAMILIAR_LUMINA)    return (uint8_t)PORTRAIT_LUMINA;
    if (sprite_id == SPR_EMBERFOX)           return (uint8_t)PORTRAIT_EMBERFOX;
    if (sprite_id == SPR_FAUNA_ROBOT)        return (uint8_t)PORTRAIT_COGLING;
    if (sprite_id == SPR_FAUNA_PENGUIN)      return (uint8_t)PORTRAIT_FROSTPIN;
    if (sprite_id == SPR_ENEMY_GLOOMCAP)     return (uint8_t)PORTRAIT_GLOOMCAP;
    if (sprite_id == SPR_ENEMY_THORNLING)    return (uint8_t)PORTRAIT_THORNLING;
    if (sprite_id == SPR_ENEMY_DUSK_MOTH)    return (uint8_t)PORTRAIT_DUSK_MOTH;
    if (sprite_id == SPR_ENEMY_RAT)          return (uint8_t)PORTRAIT_GUTTER_RAT;
    if (sprite_id == SPR_ENEMY_SLIME)        return (uint8_t)PORTRAIT_MIRE_SLIME;
    if (sprite_id == SPR_ENEMY_BOAR)         return (uint8_t)PORTRAIT_BOAR;
    if (sprite_id == SPR_ENEMY_SCORPION)     return (uint8_t)PORTRAIT_SCORPION;
    if (sprite_id == SPR_ENEMY_JUNGLE_PLANT) return (uint8_t)PORTRAIT_CANOPY_MAW;
    if (sprite_id == SPR_ENEMY_CORAL_CRAB)   return (uint8_t)PORTRAIT_CORAL_SNAPPER;
    if (sprite_id == SPR_ENEMY_FROST_YETI)   return (uint8_t)PORTRAIT_FROST_YETI;
    if (sprite_id == SPR_ENEMY_MAGMA_GOLEM)  return (uint8_t)PORTRAIT_MAGMA_GOLEM;
    if (sprite_id == SPR_ENEMY_AETHER_DRONE) return (uint8_t)PORTRAIT_AETHER_DRONE;
    if (sprite_id == SPR_ENEMY_SEA_SERPENT)  return (uint8_t)PORTRAIT_TIDAL_SERPENT;
    if (sprite_id == SPR_ENEMY_KRAKEN)       return (uint8_t)PORTRAIT_ABYSSAL_KRAKEN;
    return (uint8_t)PORTRAIT_NONE;
}

static void draw_sdl_portrait_box(int x, int y, int size, uint8_t pid) {
    draw_rect_outline(x - 1, y - 1, size + 2, size + 2, 0xFFDFC48Cu);
    if (pid < 1u || pid > CINEMA_SDL_PORTRAIT_COUNT) {
        fill_rect_px(x, y, size, size, 0xFF284232u);
        return;
    }
    const uint16_t *psrc = CINEMA_SDL_PORTRAITS[pid - 1u];
    for (int dy = 0; dy < size; dy++) {
        int sy = (dy * CINEMA_SDL_PORT_H) / size;
        const uint16_t *srow = &psrc[sy * CINEMA_SDL_PORT_W];
        for (int dx = 0; dx < size; dx++) {
            int sx = (dx * CINEMA_SDL_PORT_W) / size;
            put_px(x + dx, y + dy, rgb565_to_argb(srow[sx]));
        }
    }
}

static void render_pause_menu_overlay(const HearthState *st) {
    static const char * const TAB_TITLES[PMENU_TAB_COUNT] = {
        "Party & Status", "Items & Creel", "Equipment", "Spellbook",
        "Heart Locket", "Familiar Bestiary", "Adventure Journal", "System & Options"
    };
    static const char * const PIP_QUIPS[PMENU_TAB_COUNT] = {
        "Pick a friend to lead in battle!",
        "Tonics & treats patch the whole party!",
        "New gear sharpens Rowan's magic!",
        "Cast Field spells right from your book!",
        "Holds only 1 crystal of each virtue!",
        "Serenade wild foes to fill the Bestiary!",
        "Check here for village quests & hints!",
        "Save on the World Map or a Waystone!"
    };
    static const char * const QST_BADGE[4] = { "Not Started", "Active", "Ready", "Completed" };
    if (st->mode != MODE_PAUSE_MENU) return;

    int w = (int)g_ppu_w, h = (int)g_ppu_h;
    const HearthPauseMenuState *mn = &st->menu;
    uint8_t tab = (mn->tab < (uint8_t)PMENU_TAB_COUNT) ? mn->tab : 0u;
    uint8_t cur = mn->cursor;
    int open_off = (mn->open_timer < 12u) ? (int)(12u - mn->open_timer) : 0;
    int tab_off  = (mn->tab_timer < 8u)   ? (int)(8u - mn->tab_timer)   : 0;
    int pip_bob  = (int)((HEARTH_SIN64[(mn->anim_tick * 2u) & 63u] * 2) >> 7);

    /* 1. Full-Viewport Grandia Sage-Meadow Backdrop with Soft Shadowless Embossed "HEARTH" Watermark */
    fill_rect_px(0, 0, w, h, 0xFF4B7A54u);
    {
        static const char *WM = "HEARTH";
        int sx = (int)((mn->anim_tick >> 1) % 96u);
        int sy = (int)((mn->anim_tick >> 2) % 44u);
        for (int wy = -44 + sy; wy < h + 44; wy += 44) {
            for (int wx = -96 + sx; wx < w + 96; wx += 96) {
                int ox = wx + (((wy / 44) & 1) ? 48 : 0);
                for (int ci = 0; WM[ci] != '\0'; ci++) {
                    const uint8_t *g = FONT_5X8[(unsigned char)WM[ci] - 32];
                    int gx = ox + ci * 12;
                    for (int row = 0; row < 8; row++) {
                        uint8_t bits = g[row];
                        for (int col = 0; col < 5; col++) {
                            if (bits & (0x10u >> col)) {
                                fill_rect_px(gx + col * 2 + 1, wy + row * 2 + 1, 2, 2, 0xFF406B48u);
                                fill_rect_px(gx + col * 2,     wy + row * 2,     2, 2, 0xFF56885Fu);
                            }
                        }
                    }
                }
            }
        }
    }

    /* 2. Top-Left Grandia/Lunar 8-Icon Ribbon (Zero Abbreviations!) + Full Title-Case Heading */
    for (int t = 0; t < (int)PMENU_TAB_COUNT; t++) {
        bool act = ((uint8_t)t == tab);
        int ix = 8 + t * 20;
        int iy = 6 - (act ? (2 + (tab_off >> 1)) : 0);
        fill_rect_px(ix, iy, 18, 18, act ? 0xFFEAC56Bu : 0xFF35543Bu);
        draw_rect_outline(ix, iy, 18, 18, act ? 0xFFFFFBE6u : 0xFF253B29u);
        draw_menu_icon16(ix + 1, iy + 1, (uint8_t)t, !act);
    }

    /* Full unabbreviated Title-Case heading gliding cleanly under the icons */
    draw_text(9 + tab_off, 28, TAB_TITLES[tab], 0xFF1A261Bu, false);
    draw_text(8 + tab_off, 27, TAB_TITLES[tab], 0xFFFFFBE8u, false);

    /* Top-Right Grandia Guilders Counter */
    {
        char gbuf[32];
        draw_text(w - 58, 5, "Guilders", 0xFFFCE074u, true);
        snprintf(gbuf, sizeof(gbuf), "%u", (unsigned)st->guilders);
        draw_text(w - (int)strlen(gbuf) * 6 - 10, 15, gbuf, 0xFFFFFDF0u, true);
        snprintf(gbuf, sizeof(gbuf), "Lv.%u %u:%02u",
                 (unsigned)st->hero_level, (unsigned)(st->play_minutes / 60u), (unsigned)(st->play_minutes % 60u));
        draw_text(w - (int)strlen(gbuf) * 6 - 10, 26, gbuf, 0xFFDCECD0u, true);
    }

    /* 3. Center Textured Moss-Tapestry Brass Stage */
    int bx = 6, by = 38 + (open_off >> 1), bw = w - 12, bh = h - 70;
    draw_grandia_panel(bx, by, bw, bh, false, false);

    int cy0 = by + 6 + (tab_off >> 1);
    char line[72];

    if (tab == PMENU_TAB_PARTY) {
        uint8_t pcnt = (st->party_count > 0u && st->party_count <= HEARTH_MAX_PARTY) ? st->party_count : 3u;
        int cw = (bw - 16) / 2;
        bool compact = (pcnt > 4u);
        int card_h = compact ? 42 : 62;
        int card_step = compact ? 44 : 66;
        int psize = compact ? 30 : 36;
        snprintf(line, sizeof(line), "Exp %u/%u   Spirit %u%%   Press Space: Set Lead",
                 (unsigned)st->hero_exp, (unsigned)st->exp_to_next, (unsigned)st->spirit_gauge);
        draw_text(bx + 8, cy0, line, 0xFFFCE074u, true);
        for (uint8_t idx = 0u; idx < pcnt && idx < 6u; idx++) {
            const HearthPartyMember *m = &st->party[idx];
            int col = (int)(idx & 1u);
            int row = (int)(idx >> 1);
            int cx = bx + 6 + col * (cw + 4);
            int cy = cy0 + 11 + row * card_step;
            bool sel = (cur == idx);
            bool lead = (st->active_slot == idx);
            draw_grandia_panel(cx, cy, cw, card_h, sel, false);

            /* Left Portrait / Crest Box with Grandia Level badge */
            {
                uint8_t ppid = sdl_party_portrait_id(m->sprite_id);
                if (ppid != (uint8_t)PORTRAIT_NONE) {
                    draw_sdl_portrait_box(cx + 5, cy + 5, psize, ppid);
                } else {
                    fill_rect_px(cx + 5, cy + 5, psize, psize, 0xFF243B2Bu);
                    draw_rect_outline(cx + 4, cy + 4, psize + 2, psize + 2, 0xFFDFC48Cu);
                    draw_menu_icon16(cx + 5 + (psize - 16) / 2, cy + 5 + (psize - 22) / 2, 5u, false);
                }
            }
            snprintf(line, sizeof(line), "Lv%u", (unsigned)st->hero_level);
            fill_rect_alpha(cx + 5, cy + 5 + psize - 9, psize, 9, 0xFF101A12u, 205);
            draw_text(cx + 7, cy + 5 + psize - 8, line, 0xFFFCE074u, false);

            /* Right Grandia Stats Block */
            int sx = cx + psize + 9;
            snprintf(line, sizeof(line), "%s%.10s%s", sel ? ">" : "", m->name, lead ? "*" : "");
            draw_text(sx, cy + 4, line, lead ? 0xFFFFF09Au : (sel ? 0xFFFFFBE6u : 0xFFF2EAD6u), true);
            snprintf(line, sizeof(line), "HP %3d/%3d", (int)m->hp, (int)m->max_hp);
            draw_text(sx, cy + (compact ? 14 : 16), line, 0xFF9CE688u, true);
            snprintf(line, sizeof(line), "MP %3d/%3d", (int)m->mp, (int)m->max_mp);
            draw_text(sx, cy + (compact ? 23 : 25), line, 0xFF8EDAF6u, true);
            snprintf(line, sizeof(line), "Atk %d Def %d", (int)m->atk, (int)m->def);
            draw_text(sx, cy + (compact ? 32 : 34), line, 0xFFFCE074u, true);
            if (!compact) {
                draw_text(cx + 6, cy + 47, lead ? "Active Lead" : (m->hp > 0 ? "Status: Good" : "Status: KO"),
                          lead ? 0xFFFFF09Au : 0xFFD8E6D0u, true);
            }
        }
    } else if (tab == PMENU_TAB_ITEMS) {
        static const char * const INAMES[4] = { "Sun Tonic", "Star Drop", "Familiar Treat", "Golden Babana" };
        static const char * const IDESCS[4] = {
            "Party +45 HP, +10 MP", "Party +15 MP", "Full HP/MP + Serenade", "Party +70 HP, +15 MP"
        };
        uint8_t qtys[4] = { st->potions, st->star_drops, st->snacks, st->babanas };
        for (int i = 0; i < 4; i++) {
            int ry = cy0 + 2 + i * 26;
            bool sel = (cur == (uint8_t)i);
            draw_grandia_panel(bx + 6, ry, bw - 12, 24, sel, false);
            draw_menu_icon16(bx + 10, ry + 4, 1u, qtys[i] == 0u);
            snprintf(line, sizeof(line), "%s%-16s x%u", sel ? ">" : " ", INAMES[i], (unsigned)qtys[i]);
            draw_text(bx + 30, ry + 4, line, sel ? 0xFFFFFBE6u : 0xFFF2EAD6u, true);
            draw_text(bx + 36, ry + 13, IDESCS[i], 0xFFD0E2C8u, false);
        }
        int ky = cy0 + 110;
        snprintf(line, sizeof(line), "Key Items: Wand:%s  Bell:%s  Key:%s  Lure:T%u",
                 st->flag_has_wand ? "Yes" : "No", st->has_milo_bell ? "Yes" : "No",
                 st->flag_sewer_key ? "Yes" : "No", (unsigned)st->lure_tier);
        draw_text(bx + 8, ky, line, 0xFFFCE074u, true);
        snprintf(line, sizeof(line), "Creel: %u caught (Carp %u, Trout %u, Snap %u, Koi %u)",
                 (unsigned)st->fish_total_caught, (unsigned)st->fish_bag[0], (unsigned)st->fish_bag[1],
                 (unsigned)st->fish_bag[2], (unsigned)st->fish_bag[4]);
        draw_text(bx + 8, ky + 12, line, 0xFFDCECD2u, true);
    } else if (tab == PMENU_TAB_EQUIP) {
        static const char * const SNAMES[3] = { "Wand", "Cloak", "Charm" };
        uint8_t tiers[3] = { st->eq_wand, st->eq_cloak, st->eq_charm };
        uint8_t masks[3] = { st->eq_wand_mask, st->eq_cloak_mask, st->eq_charm_mask };
        /* Left Rowan Portrait & Stats Card (Grandia Status Style!) */
        draw_grandia_panel(bx + 6, cy0 + 2, 92, 134, false, false);
        draw_sdl_portrait_box(bx + 26, cy0 + 8, 52, PORTRAIT_ROWAN);
        draw_text_centered(bx + 52, cy0 + 65, "Rowan", 0xFFFFFBE6u, true);
        snprintf(line, sizeof(line), "Max HP %d", (int)st->party[0].max_hp);
        draw_text(bx + 14, cy0 + 78, line, 0xFF9CE688u, true);
        snprintf(line, sizeof(line), "Max MP %d", (int)st->party[0].max_mp);
        draw_text(bx + 14, cy0 + 89, line, 0xFF8EDAF6u, true);
        snprintf(line, sizeof(line), "Attack %d", (int)st->party[0].atk);
        draw_text(bx + 14, cy0 + 100, line, 0xFFFCE074u, true);
        snprintf(line, sizeof(line), "Defense %d", (int)st->party[0].def);
        draw_text(bx + 14, cy0 + 111, line, 0xFF9CE0FAu, true);

        /* Right 3 Equipment Slots with Baked 16x16 Wand / Cloak / Charm Icons */
        int rx = bx + 102, rw = bw - 108;
        for (int i = 0; i < 3; i++) {
            const HearthEquipInfo *eq = &HEARTH_EQUIP_TABLE[i * 4 + (tiers[i] < 4u ? tiers[i] : 0u)];
            int ry = cy0 + 2 + i * 45;
            bool sel = (cur == (uint8_t)i);
            int owned = ((masks[i] & 1u) ? 1 : 0) + ((masks[i] & 2u) ? 1 : 0) +
                        ((masks[i] & 4u) ? 1 : 0) + ((masks[i] & 8u) ? 1 : 0);
            draw_grandia_panel(rx, ry, rw, 42, sel, false);
            draw_menu_icon16(rx + 6, ry + 12, (uint8_t)(8u + i), false);
            snprintf(line, sizeof(line), "%s%s: %s", sel ? ">" : "", SNAMES[i], eq->name);
            draw_text(rx + 26, ry + 5, line, sel ? 0xFFFFFBE6u : 0xFFF2EAD6u, true);
            draw_text(rx + 26, ry + 16, eq->desc, 0xFFD0E2C8u, false);
            snprintf(line, sizeof(line), "Atk+%d Def+%d HP+%d MP+%d (%d/4)",
                     (int)eq->atk, (int)eq->def, (int)eq->hp, (int)eq->mp, owned);
            draw_text(rx + 26, ry + 27, line, 0xFF9CE688u, false);
        }
    } else if (tab == PMENU_TAB_SPELLS) {
        snprintf(line, sizeof(line), "Rowan MP %d/%d   Press Space to cast Field spells",
                 (int)st->party[0].mp, (int)st->party[0].max_mp);
        draw_text(bx + 8, cy0, line, 0xFF8EDAF6u, true);
        int cw = (bw - 16) / 2;
        for (uint8_t i = 0u; i < (uint8_t)HEARTH_SPELL_COUNT; i++) {
            bool unl = ((st->spells_unlocked_mask & (uint16_t)(1u << i)) != 0u);
            const HearthSpellInfo *sp = &HEARTH_SPELL_TABLE[i];
            int col = (int)(i & 1u);
            int row = (int)(i >> 1);
            int sx = bx + 6 + col * (cw + 4);
            int sy = cy0 + 12 + row * 31;
            bool sel = (cur == i);
            draw_grandia_panel(sx, sy, cw, 28, sel, false);
            draw_menu_icon16(sx + 5, sy + 6, 3u, !unl);
            if (unl) {
                snprintf(line, sizeof(line), "%s%.18s", sel ? ">" : "", sp->name);
                draw_text(sx + 24, sy + 5, line, sel ? 0xFFFFFBE6u : 0xFFF2EAD6u, true);
                snprintf(line, sizeof(line), "%u MP%s", (unsigned)sp->mp_cost,
                         (i == 1u || i == 7u) ? " - Cast" : "");
                draw_text(sx + 24, sy + 15, sp->mp_cost > 0u ? line : "Story Magic", 0xFF8EDAF6u, false);
            } else {
                draw_text(sx + 24, sy + 9, "Unlearned Spell", 0xFFA2B4A0u, false);
            }
        }
    } else if (tab == PMENU_TAB_LOCKET) {
        int held_cnt = 0;
        for (int i = 0; i < (int)HEARTH_VIRTUE_COUNT; i++) {
            if ((st->heart_locket_mask & (uint8_t)(1u << i)) != 0u) held_cnt++;
        }
        snprintf(line, sizeof(line), "Heart Locket: %d/8 Virtues Held (Max 1 each)", held_cnt);
        draw_text(bx + 8, cy0, line, 0xFFFFD4E4u, true);
        int cw = (bw - 16) / 2;
        for (int i = 0; i < (int)HEARTH_VIRTUE_COUNT; i++) {
            int col = i & 1;
            int row = i >> 1;
            int vx = bx + 6 + col * (cw + 4);
            int vy = cy0 + 12 + row * 31;
            bool held = ((st->heart_locket_mask & (uint8_t)(1u << i)) != 0u);
            bool sel = (cur == (uint8_t)i);
            draw_grandia_panel(vx, vy, cw, 28, sel, held);
            draw_menu_icon16(vx + 5, vy + 6, 11u, !held);
            snprintf(line, sizeof(line), "%s%s", sel ? ">" : "", HEARTH_VIRTUE_TABLE[i].name);
            draw_text(vx + 24, vy + 5, line, held ? 0xFFFFF2F6u : 0xFFE6E0D0u, true);
            draw_text(vx + 24, vy + 15, held ? "1 of 1 Held" : "Empty Socket",
                      held ? 0xFFFFE68Cu : 0xFFA8BAA4u, false);
        }
    } else if (tab == PMENU_TAB_BESTIARY) {
        int caught = 0;
        for (int i = 0; i < (int)HEARTH_BESTIARY_COUNT; i++) {
            if ((st->bestiary_caught_mask & (uint16_t)(1u << i)) != 0u) caught++;
        }
        snprintf(line, sizeof(line), "Discovered: %d of %u Familiars", caught, (unsigned)HEARTH_BESTIARY_COUNT);
        draw_text(bx + 8, cy0, line, 0xFFFCE074u, true);
        int start = (cur >= 5u) ? (int)cur - 4 : 0;
        if (start > (int)HEARTH_BESTIARY_COUNT - 6) start = (int)HEARTH_BESTIARY_COUNT - 6;
        for (int r = 0; r < 6; r++) {
            int idx = start + r;
            bool unl = ((st->bestiary_caught_mask & (uint16_t)(1u << idx)) != 0u);
            const HearthBestiaryInfo *be = &HEARTH_BESTIARY_TABLE[idx];
            int ry = cy0 + 12 + r * 21;
            bool sel = (cur == (uint8_t)idx);
            draw_grandia_panel(bx + 6, ry, bw - 12, 19, sel, false);
            if (unl) {
                uint8_t bpid = sdl_party_portrait_id(be->sprite_id);
                if (bpid != (uint8_t)PORTRAIT_NONE) {
                    draw_sdl_portrait_box(bx + 10, ry + 2, 15, bpid);
                } else {
                    draw_menu_icon16(bx + 10, ry + 2, 5u, false);
                }
                snprintf(line, sizeof(line), "%s#%02d %-12s %-14s H%u A%u",
                         sel ? ">" : " ", idx + 1, be->name, be->habitat,
                         (unsigned)be->base_hp, (unsigned)be->base_atk);
                draw_text(bx + 29, ry + 6, line, sel ? 0xFFFFFBE6u : 0xFFF2EAD6u, true);
            } else {
                draw_menu_icon16(bx + 10, ry + 2, 5u, true);
                snprintf(line, sizeof(line), "%s#%02d Unknown Familiar (Capture to unlock)", sel ? ">" : " ", idx + 1);
                draw_text(bx + 29, ry + 6, line, 0xFFA8BAA4u, false);
            }
        }
    } else if (tab == PMENU_TAB_QUESTS) {
        draw_grandia_panel(bx + 6, cy0, bw - 12, 24, true, false);
        draw_text(bx + 12, cy0 + 4, "Current Objective:", 0xFFFCE074u, true);
        draw_text(bx + 12, cy0 + 13, hearth_get_objective_text(st), 0xFFFFFBE8u, false);
        for (int i = 0; i < (int)HEARTH_QUEST_COUNT; i++) {
            uint8_t qs = st->side_quests[i] < 4u ? st->side_quests[i] : 0u;
            int ry = cy0 + 27 + i * 19;
            bool sel = (cur == (uint8_t)i);
            draw_grandia_panel(bx + 6, ry, bw - 12, 17, sel, false);
            snprintf(line, sizeof(line), "%s%-24s [%s]", sel ? ">" : " ", HEARTH_QUEST_TABLE[i].name, QST_BADGE[qs]);
            draw_text(bx + 10, ry + 5, line, sel ? 0xFFFFFBE6u : 0xFFF2EAD6u, true);
        }
    } else {
        bool can_save = hearth_can_save_menu_here(st);
        const char *labels[6] = {
            "Save Journey", "Load Journey", "Auto-Run", "Battle Timing", "Dialogue Text Speed", "Return to Title"
        };
        const char *vals[6] = {
            can_save ? "Available" : (st->designer_sandbox ? "Story Mode Only" : "World Map Only"),
            "3 Slots",
            st->auto_dash ? "On" : "Off",
            st->opt_relaxed_timing ? "Relaxed" : "Standard",
            st->opt_fast_text ? "Fast" : "Normal",
            "Title"
        };
        for (int i = 0; i < 6; i++) {
            int ry = cy0 + 2 + i * 22;
            bool sel = (cur == (uint8_t)i);
            bool dim = (i == 0 && !can_save);
            draw_grandia_panel(bx + 6, ry, bw - 12, 20, sel, false);
            snprintf(line, sizeof(line), "%s%s", sel ? ">" : " ", labels[i]);
            draw_text(bx + 12, ry + 6, line, dim ? 0xFFA2B2A0u : (sel ? 0xFFFFFBE6u : 0xFFF2EAD6u), true);
            draw_text(bx + bw - (int)strlen(vals[i]) * 6 - 14, ry + 6, vals[i],
                      dim ? 0xFFA2B2A0u : 0xFFFCE074u, true);
        }
    }

    /* 4. Bottom Lunar-Style Animated Pip Companion Bar & Reactive Quip */
    int py = h - 29;
    draw_grandia_panel(6, py, w - 12, 24, false, false);
    draw_sdl_portrait_box(12, py + 2 + pip_bob, 20, PORTRAIT_PIP);
    draw_text(37, py + 4, "Pip:", 0xFFFCE074u, true);
    draw_text(37, py + 13, (mn->msg_timer > 0u && mn->msg[0] != '\0') ? mn->msg : PIP_QUIPS[tab],
              0xFFFFFBE8u, false);
}

static void draw_fishing_fish_sprite(int cx, int cy, bool flip_x, uint8_t species,
                                     bool caught_trophy, uint32_t frame) {
    /* 16x16 Storybook Swimming & Trophy Fish facing RIGHT (matches SNES/Genesis SPR_FISH_ICON_SLOT) */
    static const char * const FISH_ART[16] = {
        "................",
        "......oooo......",
        ".....otttto.....",
        ".oo..obbbboo....",
        "ottoobhhhhbboo..",
        "otttbbhhhhbbboo.",
        ".ottbbbbbkbewbo.",
        "..otbbbbbkbbbbo.",
        "..otbbbbbkbbbbo.",
        ".ottbbggggbbboo.",
        "otttbggccggboo..",
        "ottoobggggboo...",
        ".oo...oottoo....",
        ".......oooo.....",
        "................",
        "................"
    };
    static const char * const BOOT_ART[16] = {
        "................",
        "....ooooooo.....",
        "....ohhhhho.....",
        "....obbbbbo.....",
        "....obkbbbo.....",
        "....obbbbbo.....",
        "....obkbbbo.....",
        "....obbbbbooo...",
        "....obbbbbbbbo..",
        "...oobbbbbbbbbo.",
        "...obggggggggbo.",
        "...oooooooooooo.",
        "....oo....oooo..",
        "................",
        "................",
        "................"
    };
    uint32_t c_out = 0xFF141828u;
    uint32_t c_fin = 0xFFD45224u;
    uint32_t c_bdy = 0xFFF49A2Cu;
    uint32_t c_hil = 0xFFFFE078u;
    uint32_t c_bel = 0xFFFFD868u;
    uint32_t c_crm = 0xFFFFF8CCu;
    uint32_t c_gil = 0xFFB8441Cu;
    bool is_boot = (caught_trophy && species == 5u);
    int wag = (!caught_trophy && (((frame >> 3) & 1u) != 0u)) ? 1 : 0;
    const char * const *art = is_boot ? BOOT_ART : FISH_ART;

    if (caught_trophy) {
        switch (species) {
            case 0u: /* Sun Carp: warm tangerine & gold */
                c_fin = 0xFFD45224u; c_bdy = 0xFFF49A2Cu; c_hil = 0xFFFFE078u;
                c_bel = 0xFFFFD868u; c_crm = 0xFFFFF8CCu; c_gil = 0xFFB8441Cu;
                break;
            case 1u: /* Meadow Trout: emerald-teal & silver */
                c_fin = 0xFF287C64u; c_bdy = 0xFF42AE82u; c_hil = 0xFF9AF0C4u;
                c_bel = 0xFFE8D8B0u; c_crm = 0xFFFFF8E8u; c_gil = 0xFF1E5E4Cu;
                break;
            case 2u: /* Coral Snapper: bright coral-rose & gold */
                c_fin = 0xFFC03048u; c_bdy = 0xFFF0606Cu; c_hil = 0xFFFFB4ACu;
                c_bel = 0xFFFFD488u; c_crm = 0xFFFFF2D4u; c_gil = 0xFF9C243Cu;
                break;
            case 3u: /* Sewer Glow-Eel: luminous cyan & lime */
                c_fin = 0xFF1A788Cu; c_bdy = 0xFF2EC4C8u; c_hil = 0xFFA4FFF0u;
                c_bel = 0xFF9CF078u; c_crm = 0xFFE4FFCCu; c_gil = 0xFF14586Au;
                break;
            case 4u: /* Golden Koi: radiant royal gold & crimson fins */
                c_fin = 0xFFE0382Cu; c_bdy = 0xFFFFC428u; c_hil = 0xFFFFF288u;
                c_bel = 0xFFFFE87Cu; c_crm = 0xFFFFFFFFu; c_gil = 0xFFC86818u;
                break;
            default: /* Sunken Boot: mossy worn leather */
                c_fin = 0xFF5A3E28u; c_bdy = 0xFF7A5438u; c_hil = 0xFFA87C54u;
                c_bel = 0xFF463020u; c_crm = 0xFF689454u; c_gil = 0xFF48301Eu;
                break;
        }
    }

    for (int py = 0; py < 16; py++) {
        for (int px = 0; px < 16; px++) {
            char ch = art[py][px];
            uint32_t col = 0u;
            if (ch == '.') continue;
            switch (ch) {
                case 'o': col = c_out; break;
                case 't': col = c_fin; break;
                case 'b': col = c_bdy; break;
                case 'h': col = c_hil; break;
                case 'g': col = c_bel; break;
                case 'c': col = c_crm; break;
                case 'k': col = c_gil; break;
                case 'e': col = 0xFF101420u; break;
                case 'w': col = 0xFFFFFFFFu; break;
                default:  continue;
            }
            int dx = flip_x ? (15 - px) : px;
            int dy = py + ((px <= 3 && !is_boot) ? ((py < 8) ? wag : -wag) : 0);
            put_px(cx - 8 + dx, cy - 8 + dy, col);
        }
    }
}

static void render_fishing_overlay(const HearthState *st, const HearthPpuPacket *ppu) {
    if (st->mode != MODE_FISHING || !st->fishing.active) return;
    int w = (int)g_ppu_w;
    int h = (int)g_ppu_h;
    const HearthFishingState *f = &st->fishing;
    char buf[64];

    /* Directional 16-bit fishing rod + rod-tip line to bobber */
    int rx = FROM_FP(st->hero_fx) - ppu->cam_x + ppu->shake_x;
    int ry = FROM_FP(st->hero_fy) - ppu->cam_y + ppu->shake_y;
    int bx = f->bobber_x - ppu->cam_x + ppu->shake_x;
    int by = f->bobber_y - ppu->cam_y - 2 + ppu->shake_y;
    int rod_hx = rx + 4, rod_hy = ry - 10;
    int rod_tx = rx + 5, rod_ty = ry - 25;
    if (st->hero_dir == DIR_DOWN) {
        rod_hx = rx + 4; rod_hy = ry - 8;
        rod_tx = rx + 6; rod_ty = ry + 6;
    } else if (st->hero_dir == DIR_LEFT) {
        rod_hx = rx - 5;  rod_hy = ry - 9;
        rod_tx = rx - 19; rod_ty = ry - 17;
    } else if (st->hero_dir == DIR_RIGHT) {
        rod_hx = rx + 5;  rod_hy = ry - 9;
        rod_tx = rx + 19; rod_ty = ry - 17;
    }
    if (f->phase == FISH_PHASE_BITE_ALERT || f->phase == FISH_PHASE_REELING) {
        int tug = (f->phase == FISH_PHASE_REELING)
            ? (((st->frame_count >> 2) & 1u) ? 2 : 1)
            : (((st->frame_count >> 1) & 1u) ? 2 : 0);
        rod_tx += (bx > rod_tx) ? tug : ((bx < rod_tx) ? -tug : 0);
        rod_ty += (by > rod_ty) ? tug : ((by < rod_ty) ? -tug : 0);
    }
    draw_line_px(rod_tx, rod_ty, bx, by, 0xFFE8E2D0u);
    draw_line_px(rod_hx, rod_hy + 1, rod_tx, rod_ty + 1, 0xFF2A1B12u);
    draw_line_px(rod_hx, rod_hy - 1, rod_tx, rod_ty - 1, 0xFF2A1B12u);
    draw_line_px(rod_hx, rod_hy, rod_tx, rod_ty, 0xFFC48446u);
    draw_line_px((rod_hx + rod_tx) / 2, (rod_hy + rod_ty) / 2, rod_tx, rod_ty, 0xFFE8B674u);
    fill_rect_px(rod_hx - 1, rod_hy - 1, 3, 3, 0xFF5E381Eu);
    fill_rect_px(rod_hx + ((st->hero_dir == DIR_LEFT) ? -2 : 1), rod_hy, 2, 2, 0xFFF2C94Cu);

    int gh = 54;
    int gy = h - gh - 6;
    int gw = w - 24;
    int gx = 12;
    fill_rect_alpha(gx, gy, gw, gh, 0xFF121828u, 236);
    draw_rect_outline(gx, gy, gw, gh, 0xFFC8A054u);
    draw_rect_outline(gx + 1, gy + 1, gw - 2, gh - 2, 0xFF42688Eu);

    if (f->phase == FISH_PHASE_CAST || f->phase == FISH_PHASE_WAIT_BITE) {
        draw_text_centered(w / 2, gy + 10, "Fishing Pier - Wait for bite...", 0xFFFFF1A8u, true);
        draw_text_centered(w / 2, gy + 24, "Watch bobber! [Space] on splash", 0xFF9AD8F4u, false);
        draw_text_centered(w / 2, gy + 38, "[X/Esc] Leave Pier", 0xFFD0C4A8u, false);
    } else if (f->phase == FISH_PHASE_BITE_ALERT) {
        uint32_t alert_col = ((st->frame_count & 4u) != 0u) ? 0xFFFFF1A8u : 0xFF6CE4FFu;
        draw_text_centered(w / 2, gy + 12, ">> Bite! Press [Space/A] now! <<", alert_col, true);
        draw_text_centered(w / 2, gy + 30, "Hold [Space] or [A/D] to reel!", 0xFFF5B841u, false);
    } else if (f->phase == FISH_PHASE_REELING) {
        /* SNES/Genesis-Parity Shimmering Water Trough, Brass Endcaps & Swimming 16x16 Fish */
        int cap_w   = 6;
        int track_x = gx + 12 + cap_w;
        int track_y = gy + 10;
        int track_w = gw - 24 - cap_w * 2;
        int track_h = 12;
        if (track_w < 24) track_w = 24;

        /* Brass Rounded Left & Right Endcaps (matches GUI_FISH_CAP_L / GUI_FISH_CAP_R) */
        fill_rect_px(track_x - cap_w, track_y - 1, cap_w, track_h + 2, 0xFF141826u);
        fill_rect_px(track_x - cap_w + 1, track_y, cap_w - 1, track_h, 0xFF8E5A28u);
        fill_rect_px(track_x - cap_w + 2, track_y + 1, cap_w - 2, track_h - 2, 0xFFE6B648u);
        fill_rect_px(track_x - cap_w + 3, track_y + 3, cap_w - 3, track_h - 6, 0xFF1B5A8Cu);
        put_px(track_x - cap_w + 2, track_y + 2, 0xFFFFF4C8u);

        fill_rect_px(track_x + track_w, track_y - 1, cap_w, track_h + 2, 0xFF141826u);
        fill_rect_px(track_x + track_w, track_y, cap_w - 1, track_h, 0xFF8E5A28u);
        fill_rect_px(track_x + track_w, track_y + 1, cap_w - 2, track_h - 2, 0xFFE6B648u);
        fill_rect_px(track_x + track_w, track_y + 3, cap_w - 3, track_h - 6, 0xFF1B5A8Cu);
        put_px(track_x + track_w + cap_w - 3, track_y + 2, 0xFFFFF4C8u);

        /* Framed Azure Water Trough with Animated Shimmer Highlights */
        fill_rect_px(track_x, track_y - 1, track_w, 1, 0xFF8E5A28u);
        fill_rect_px(track_x, track_y + track_h, track_w, 1, 0xFF8E5A28u);
        fill_rect_px(track_x, track_y, track_w, 1, 0xFF102034u);
        fill_rect_px(track_x, track_y + track_h - 1, track_w, 1, 0xFF102034u);
        fill_rect_px(track_x, track_y + 1, track_w, track_h - 2, 0xFF1A5488u);
        fill_rect_px(track_x, track_y + 2, track_w, 4, 0xFF266CA4u);
        for (int wx = 0; wx < track_w - 6; wx += 14) {
            int shift = (int)((st->frame_count >> 2) % 14u);
            int sx_wave = track_x + ((wx + shift) % (track_w - 4));
            fill_rect_px(sx_wave, track_y + 3, 4, 1, 0xFF5EC2EEu);
            put_px(sx_wave + 1, track_y + 3, 0xFFD8F6FFu);
            int sx_wave2 = track_x + ((wx + 7 + (14 - shift)) % (track_w - 4));
            fill_rect_px(sx_wave2, track_y + 7, 3, 1, 0xFF429CD0u);
        }

        /* Glowing Emerald Catch Zone with Golden Rim (pulses brighter while fish is hooked inside!) */
        int b0 = f->bar_pos - f->bar_half_w;
        int b1 = f->bar_pos + f->bar_half_w;
        if (b0 < 0) b0 = 0;
        if (b1 > 100) b1 = 100;
        int sx0 = track_x + (b0 * track_w) / 100;
        int sw  = ((b1 - b0) * track_w) / 100;
        if (sw < 10) sw = 10;
        int diff = f->fish_pos - f->bar_pos;
        if (diff < 0) diff = -diff;
        bool in_zone = (diff <= (int)f->bar_half_w);

        fill_rect_px(sx0, track_y - 1, sw, 1, in_zone ? 0xFFFFEC84u : 0xFFE6B848u);
        fill_rect_px(sx0, track_y + track_h, sw, 1, in_zone ? 0xFFFFEC84u : 0xFFE6B848u);
        fill_rect_px(sx0, track_y, sw, track_h, in_zone ? 0xFF34B868u : 0xFF2A9456u);
        fill_rect_px(sx0 + 1, track_y + 1, sw - 2, track_h - 3, in_zone ? 0xFF56DC86u : 0xFF44BC72u);
        fill_rect_px(sx0 + 2, track_y + 2, sw - 4, 2, in_zone ? 0xFFA4F8BCu : 0xFF7CE8A0u);
        /* Crisp side end-brackets */
        fill_rect_px(sx0, track_y, 2, track_h, 0xFFFFF2B0u);
        fill_rect_px(sx0 + sw - 2, track_y, 2, track_h, 0xFFFFF2B0u);

        /* Animated 16x16 Swimming Pixel-Art Fish Sprite moving back and forth across trough! */
        int fish_cx = track_x + 8 + ((f->fish_pos * (track_w - 16)) / 100);
        int fish_bob = (HEARTH_SIN64[(st->frame_count >> 1) & 63u] >= 0) ? 0 : -1;
        int fish_cy = track_y + (track_h / 2) + fish_bob;
        bool fish_left = (f->fish_vel < 0);

        /* Subtle splash bubbles trailing behind the swimming fish tail */
        int bub_dir = fish_left ? 1 : -1;
        int bub_off = (int)((st->frame_count >> 2) & 3u);
        put_px(fish_cx + bub_dir * (9 + bub_off), fish_cy - 1, 0xFFD8F6FFu);
        put_px(fish_cx + bub_dir * (11 + (bub_off >> 1)), fish_cy + 2, 0xFF88DCFFu);

        draw_fishing_fish_sprite(fish_cx, fish_cy, fish_left, f->species, false, st->frame_count);

        /* Framed Catch Progress & Line Tension Meters */
        int bar_x  = gx + 12;
        int bar_w  = gw - 24;
        int half_w = (bar_w - 12) / 2;
        int row_y  = gy + 28;

        draw_text(bar_x, row_y, "Catch", 0xFFA8E88Cu, false);
        int pbx = bar_x + 34;
        int pbw = half_w - 34;
        fill_rect_px(pbx, row_y + 1, pbw, 6, 0xFF141E28u);
        draw_rect_outline(pbx, row_y + 1, pbw, 6, 0xFF4A687Cu);
        int pfill = ((pbw - 2) * (int)f->progress) / 100;
        if (pfill > 0) {
            fill_rect_px(pbx + 1, row_y + 2, pfill, 4, 0xFF52CC74u);
            fill_rect_px(pbx + 1, row_y + 2, pfill, 1, 0xFFA8F6B4u);
        }

        int tx = bar_x + half_w + 12;
        bool high_tens = (f->tension > 70u);
        draw_text(tx, row_y, "Tens", high_tens ? 0xFFFF6464u : 0xFFF5B841u, false);
        int tbx = tx + 30;
        int tbw = half_w - 30;
        fill_rect_px(tbx, row_y + 1, tbw, 6, 0xFF281620u);
        draw_rect_outline(tbx, row_y + 1, tbw, 6, high_tens ? 0xFFFF6868u : 0xFF6A5848u);
        int tfill = ((tbw - 2) * (int)f->tension) / 100;
        if (tfill > 0) {
            fill_rect_px(tbx + 1, row_y + 2, tfill, 4, high_tens ? 0xFFEE4848u : 0xFFF0A838u);
            fill_rect_px(tbx + 1, row_y + 2, tfill, 1, high_tens ? 0xFFFFA8A8u : 0xFFFFE494u);
        }

        draw_text_centered(w / 2, gy + 41, "Keep fish in green zone  [X] Quit", 0xFF9AD8F4u, false);
    } else if (f->phase == FISH_PHASE_CAUGHT) {
        const HearthFishInfo *fi = &HEARTH_FISH_TABLE[f->species % HEARTH_FISH_SPECIES];
        int trophy_x = gx + 26;
        int trophy_y = gy + (gh / 2) + ((HEARTH_SIN64[(st->frame_count >> 2) & 63u] >= 0) ? -1 : 1);
        draw_circle_outline(trophy_x, gy + gh / 2, 12, 0xFFE6B848u);
        draw_fishing_fish_sprite(trophy_x, trophy_y, false, f->species, true, st->frame_count);

        snprintf(buf, sizeof(buf), "CAUGHT %s! (%u OZ)", fi->name, (unsigned)f->weight_oz);
        draw_text_centered(w / 2 + 12, gy + 12, buf, 0xFFFFF1A8u, true);
        snprintf(buf, sizeof(buf), "SELLS %uG  [SPACE] CAST  [X] EXIT", (unsigned)fi->sell_price);
        draw_text_centered(w / 2 + 12, gy + 30, buf, 0xFFA8E88Cu, false);
    } else {
        draw_text_centered(w / 2, gy + 14, "Line snapped! It got away...", 0xFFFF8888u, true);
        draw_text_centered(w / 2, gy + 32, "[Space] Try Again   [X] Exit", 0xFFD0C4A8u, false);
    }
}

static void render_mountain_vista(const HearthState *st, const HearthPpuPacket *ppu, int cam_x) {
    static const uint32_t SKY_KEY[4][6] = {
        /* 0: Morning */
        { 0x5A7CA8u, 0x9EB4CEu, 0xF2C8A0u, 0x586884u, 0xF6EDE6u, 0x6A4842u },
        /* 1: Afternoon */
        { 0x4882B8u, 0x82B2D8u, 0xDCE6ECu, 0x566E8Cu, 0xF4F6FAu, 0x584C3Cu },
        /* 2: Dusk */
        { 0x2E2A52u, 0x8E4A5Cu, 0xF29C58u, 0x423254u, 0xF8D0B4u, 0x4C2A32u },
        /* 3: Night */
        { 0x0E1228u, 0x1A2246u, 0x2C3A64u, 0x202A48u, 0xC4D4EEu, 0x161E34u }
    };
    int w = (int)g_ppu_w;
    int vista_h = 96;
    uint8_t  tod   = ppu->time_of_day;
    uint16_t phase = (uint16_t)(ppu->tod_phase & 1023u);
    uint8_t  seg   = (uint8_t)((phase >> 8) & 3u);
    uint16_t frac  = (uint16_t)(phase & 255u);
    uint8_t  seg_n = (uint8_t)((seg + 1u) & 3u);
    uint32_t sky_top    = rgb_to_argb(lerp_rgb888(SKY_KEY[seg][0], SKY_KEY[seg_n][0], frac));
    uint32_t sky_mid    = rgb_to_argb(lerp_rgb888(SKY_KEY[seg][1], SKY_KEY[seg_n][1], frac));
    uint32_t sky_hor    = rgb_to_argb(lerp_rgb888(SKY_KEY[seg][2], SKY_KEY[seg_n][2], frac));
    uint32_t far_mtn    = rgb_to_argb(lerp_rgb888(SKY_KEY[seg][3], SKY_KEY[seg_n][3], frac));
    uint32_t snow_cap   = rgb_to_argb(lerp_rgb888(SKY_KEY[seg][4], SKY_KEY[seg_n][4], frac));
    uint32_t near_ridge = rgb_to_argb(lerp_rgb888(SKY_KEY[seg][5], SKY_KEY[seg_n][5], frac));

    for (int y = 0; y < vista_h; y++) {
        uint32_t c = (y < 28) ? sky_top : (y < 58) ? sky_mid : sky_hor;
        fill_rect_px(0, y, w, 1, c);
    }

    /* Stars & Crescent Moon at Night, or Drifting High Clouds by Day */
    if (tod == TOD_NIGHT || phase >= 672u) {
        for (int i = 0; i < 24; i++) {
            int sx = (i * 41 + 13) % w;
            int sy = 4 + ((i * 19) % 44);
            uint32_t sc = (((ppu->frame_count >> 4) + (uint32_t)i) & 3u) == 0u ? 0xFFFFFFFFu : 0xFFAEC4EEu;
            put_px(sx, sy, sc);
        }
        fill_ellipse_alpha(w - 48, 22, 11, 11, 0xFF9AC0F8u, 50);
        fill_ellipse_alpha(w - 48, 22, 7, 7, 0xFFF6F2DCu, 255);
        fill_ellipse_alpha(w - 45, 20, 6, 6, sky_top, 255);
    } else {
        int drift = (int)((ppu->frame_count >> 3) & 511u);
        uint32_t cld_a = rgb_to_argb(lerp_rgb888(
            (seg == 2u) ? 0xF4B484u : 0xF8F4ECu,
            (seg_n == 2u) ? 0xF4B484u : 0xF8F4ECu, frac));
        uint32_t cld_b = rgb_to_argb(lerp_rgb888(
            (seg == 2u) ? 0xF8CCA0u : 0xFFFFFFu,
            (seg_n == 2u) ? 0xF8CCA0u : 0xFFFFFFu, frac));
        for (int i = 0; i < 4; i++) {
            int cx = ((i * 96 + drift - (cam_x >> 3)) % (w + 64)) - 32;
            int cy = 12 + (i & 1) * 14;
            fill_ellipse_alpha(cx, cy, 20, 5, cld_a, 150);
            fill_ellipse_alpha(cx + 12, cy - 2, 12, 4, cld_b, 175);
        }
    }

    /* Far Parallax Snow-Dusted Alpine Peaks (0.25x scroll) */
    int p1 = cam_x >> 2;
    for (int x = 0; x < w; x++) {
        int wx = x + p1;
        int peak = 46 - abs(((wx % 88) + 88) % 88 - 44) * 3 / 5
                      - abs((((wx + 37) % 120) + 120) % 120 - 60) / 3;
        if (peak < 14) peak = 14;
        fill_rect_px(x, peak, 1, vista_h - peak, far_mtn);
        if (peak < 32) {
            int snow_h = (34 - peak) / 2;
            if (snow_h > 10) snow_h = 10;
            fill_rect_px(x, peak, 1, snow_h, snow_cap);
        }
    }

    /* Castle Aurelia Distant Ivory Spires above Sunhill Market & Castle Gate */
    if (st->zone_id == ZONE_SUNHILL_MARKET || st->zone_id == ZONE_CASTLE_GATE) {
        HearthTodGrade cgr;
        hearth_tod_grade_params(phase, &cgr);
        int cx = w / 2 - (cam_x >> 3) + 18;
        int cy = 44;
        fill_rect_px(cx - 26, cy, 52, 28, rgb_to_argb(grade_rgb888(0xD8D0C2u, &cgr)));
        fill_rect_px(cx - 24, cy + 2, 48, 26, rgb_to_argb(grade_rgb888(0xEDE6D8u, &cgr)));
        fill_rect_px(cx - 28, cy - 12, 10, 40, rgb_to_argb(grade_rgb888(0xE2DACCu, &cgr)));
        fill_rect_px(cx + 18, cy - 12, 10, 40, rgb_to_argb(grade_rgb888(0xE2DACCu, &cgr)));
        fill_rect_px(cx - 9, cy - 22, 18, 50, rgb_to_argb(grade_rgb888(0xF4EFE2u, &cgr)));
        fill_rect_px(cx - 29, cy - 18, 12, 6, rgb_to_argb(grade_rgb888(0x3E68A6u, &cgr)));
        fill_rect_px(cx + 17, cy - 18, 12, 6, rgb_to_argb(grade_rgb888(0x3E68A6u, &cgr)));
        fill_rect_px(cx - 10, cy - 30, 20, 8, rgb_to_argb(grade_rgb888(0x2D5594u, &cgr)));
        fill_rect_px(cx - 1, cy - 36, 2, 6, 0xFFF5B841u);
        fill_rect_px(cx + 1, cy - 35, 5, 3, rgb_to_argb(grade_rgb888(0xE04C4Cu, &cgr)));
    }

    /* Mid Parallax Autumn Maple & Pine Foothill Ridge (0.45x scroll) */
    int p2 = (cam_x * 9) >> 4;
    for (int x = 0; x < w; x++) {
        int wx = x + p2;
        int ridge = 66 + (HEARTH_SIN64[(wx >> 2) & 63] >> 4) + (HEARTH_SIN64[((wx >> 3) + 17) & 63] >> 5);
        if (ridge < 46) ridge = 46;
        if (ridge < vista_h) {
            fill_rect_px(x, ridge, 1, vista_h - ridge, near_ridge);
            if (((wx >> 2) & 3) == 0 && ridge + 2 < vista_h) {
                put_px(x, ridge + 1, (tod == TOD_NIGHT) ? 0xFF283A52u : 0xFFC85838u);
            }
        }
    }
}

/* Signed shortest toroidal delta across a wrapped world axis */
static int wrap_delta(int a, int b, int period) {
    int d = a - b;
    int half = period / 2;
    while (d >  half) d -= period;
    while (d < -half) d += period;
    return d;
}

static void render_sdl_world_banners(const HearthState *st, const HearthPpuPacket *ppu, int cam_x, int cam_y) {
    int w = (int)g_ppu_w;
    int h = (int)g_ppu_h;
    int gw_px = HEARTH_GLOBE_W * HEARTH_TILE_SIZE;
    int gh_px = HEARTH_GLOBE_H * HEARTH_TILE_SIZE;
    int hx = FROM_FP(st->hero_fx);
    int hy = FROM_FP(st->hero_fy);
    for (uint8_t i = 0; i < HEARTH_GLOBE_LANDMARK_COUNT; i++) {
        const HearthGlobeLandmark *lm = &HEARTH_GLOBE_LANDMARKS[i];
        int lx = (int)lm->tx * 16 + 8;
        int ly = (int)lm->ty * 16 + 8;
        int dx = wrap_delta(hx, lx, gw_px);
        int dy = wrap_delta(hy, ly, gh_px);
        int d2 = dx * dx + dy * dy;
        /* Avoid stacking a duplicate static landmark title directly on top of the active [A] prompt */
        if (ppu && ppu->interact_active && d2 < 40 * 40) continue;
        if (d2 < 92 * 92) {
            int lift = (i == 3u) ? 74 : ((i == 1u) ? 66 : ((i == 2u || i == 6u) ? 58 : 42));
            int sx = w / 2 + wrap_delta(lx, cam_x + w / 2, gw_px);
            int sy = h / 2 + wrap_delta(ly, cam_y + h / 2, gh_px) - lift;
            if (sy < 22) sy = 22;
            int bw = (int)strlen(lm->name) * 6 + 10;
            fill_rect_alpha(sx - bw / 2, sy - 5, bw, 11, 0xFF141120u, 215);
            draw_rect_outline(sx - bw / 2, sy - 5, bw, 11, 0xFFE8B852u);
            draw_text_centered(sx, sy - 3, lm->name, 0xFFFFF1A8u, false);
        }
    }
}

/* World Atlas Minimap Overlay (64x48 Toroidal Macro-Biome Map + 14 Landmark Pins) */
static void render_world_atlas_overlay(const HearthState *st) {
    static const uint32_t ATLAS_COLORS[10] = {
        0xFF1F4C82u, /* 0: Deep Ocean / Alpine Ridge */
        0xFF3EB4CCu, /* 1: Turquoise Shallows / Valley River */
        0xFFE87EA8u, /* 2: Coral Reef Shoals */
        0xFF5EA84Eu, /* 3: Emerald Heartland / Valley Meadow */
        0xFFE4BC62u, /* 4: Sands of Babana / Valley Road & Hill */
        0xFF56C49Au, /* 5: Suncrest Paradise */
        0xFFE6F0FCu, /* 6: Frostmere North / Snow Peaks */
        0xFF226E3Au, /* 7: Canopy Wilds / Deep Pine Forest */
        0xFFD44824u, /* 8: Cinderpeak / Terracotta Roofs */
        0xFF4898C8u  /* 9: Aetheris / Mountain Railway */
    };
    static const char *VEH_LABELS[6] = {
        "On Foot", "Cedar Raft", "Ship", "Balloon", "Airship", "Spaceship"
    };
    static const uint16_t WARP_RX[REGION_COUNT] = { 208u, 272u, 104u, 256u, 424u,  68u, 432u };
    static const uint16_t WARP_RY[REGION_COUNT] = { 170u, 314u, 298u,  50u, 258u, 130u, 130u };
    bool is_alder = hearth_zone_is_alderbrook(st->zone_id);
    int w = (int)g_ppu_w;
    int h = (int)g_ppu_h;
    /* Crisp 192x144 (exact 1.5x of 128x96) fits cleanly inside both 256x224 and 320x224 */
    int map_w = (HEARTH_ATLAS_W * 3) / 2;
    int map_h = (HEARTH_ATLAS_H * 3) / 2;
#if HEARTH_DESIGNER_MODE
    bool show_designer = (st->designer_sandbox && !is_alder);
#else
    bool show_designer = false;
#endif
    int extra_h = show_designer ? 54 : 44;
    int bx = (w - (map_w + 24)) / 2;
    int by = (h - (map_h + extra_h)) / 2;
    int bw = map_w + 24;
    int bh = map_h + extra_h;
    int mx0 = bx + 12;
    int my0 = by + 18;

    fill_rect_alpha(0, 0, w, h, 0xFF0A0C16u, 185);
    fill_rect_alpha(bx, by, bw, bh, 0xFF161322u, 245);
    draw_rect_outline(bx, by, bw, bh, 0xFFE8B852u);
    draw_rect_outline(bx + 1, by + 1, bw - 2, bh - 2, 0xFF5C4A28u);

    if (is_alder) {
        static const struct { uint8_t ax, ay, enterable; } ALDER_PINS[7] = {
            {  17u, 57u, 1u }, /* Memorial Hill */
            {  36u, 55u, 1u }, /* Alderbrook Town */
            {  48u, 46u, 1u }, /* Grand Terminal */
            {  70u, 57u, 0u }, /* Whispering Woods */
            {  73u, 25u, 1u }, /* Hollow Glade */
            {  92u, 54u, 0u }, /* Silverfall Falls */
            { 114u, 56u, 1u }  /* Briarmire Swamp / Morwen's Hut */
        };
        uint8_t hax = 36u, hay = 55u;
        const char *zname = st->ppu.zone_name ? st->ppu.zone_name : "Alderbrook";
        draw_text(bx + 8, by + 5, "Alderbrook Atlas", 0xFFFFF1A8u, true);
        draw_text(bx + bw - (int)strlen(zname) * 6 - 8, by + 5, zname, 0xFF9AD8F4u, false);

        for (int py = 0; py < map_h; py++) {
            uint8_t ay = (uint8_t)((py * 2) / 3);
            for (int px = 0; px < map_w; px++) {
                uint8_t ax = (uint8_t)((px * 2) / 3);
                uint8_t cell = hearth_alderbrook_atlas_cell(ax, ay);
                fill_rect_px(mx0 + px, my0 + py, 1, 1, ATLAS_COLORS[(cell < 10u) ? cell : 0u]);
            }
        }
        draw_rect_outline(mx0 - 1, my0 - 1, map_w + 2, map_h + 2, 0xFF9E8248u);

        for (int i = 0; i < 7; i++) {
            int lx = mx0 + ((int)ALDER_PINS[i].ax * map_w) / HEARTH_ATLAS_W;
            int ly = my0 + ((int)ALDER_PINS[i].ay * map_h) / HEARTH_ATLAS_H;
            fill_rect_px(lx - 1, ly - 1, 3, 3, ALDER_PINS[i].enterable ? 0xFFFFF1A8u : 0xFF74D8F5u);
        }

        hearth_alderbrook_map_pos(st, &hax, &hay);
        int px = mx0 + ((int)hax * map_w) / HEARTH_ATLAS_W;
        int py = my0 + ((int)hay * map_h) / HEARTH_ATLAS_H;
        uint32_t hc = ((st->frame_count >> 3) & 1u) ? 0xFFFFFFFFu : 0xFFFF4A4Au;
        fill_rect_px(px - 2, py - 2, 5, 5, 0xFF14101Cu);
        fill_rect_px(px - 1, py - 1, 3, 3, hc);

        draw_text_centered(w / 2, by + bh - 14, "TRAVEL: On Foot   [M / ESC / B] CLOSE", 0xFFD8D0C0u, false);
        return;
    }

    draw_text(bx + 8, by + 5, "Evertale World Atlas", 0xFFFFF1A8u, true);
    const char *reg = (st->world_region_id < REGION_COUNT) ? HEARTH_REGION_NAMES[st->world_region_id] : "Evertale";
    draw_text(bx + bw - (int)strlen(reg) * 6 - 8, by + 5, reg, 0xFF9AD8F4u, false);

    /* 128x96 ROM Biome Grid sampled crisply to 192x144 */
    for (int py = 0; py < map_h; py++) {
        uint8_t ay = (uint8_t)((py * 2) / 3);
        for (int px = 0; px < map_w; px++) {
            uint8_t ax = (uint8_t)((px * 2) / 3);
            uint8_t cell = hearth_globe_atlas_cell(ax, ay);
            uint32_t c = ATLAS_COLORS[(cell < 10u) ? cell : 0u];
            fill_rect_px(mx0 + px, my0 + py, 1, 1, c);
        }
    }
    draw_rect_outline(mx0 - 1, my0 - 1, map_w + 2, map_h + 2, 0xFF9E8248u);

    /* 14 Landmark Pins */
    for (uint8_t i = 0; i < HEARTH_GLOBE_LANDMARK_COUNT; i++) {
        const HearthGlobeLandmark *lm = &HEARTH_GLOBE_LANDMARKS[i];
        int lx = mx0 + ((int)lm->tx * map_w) / HEARTH_GLOBE_W;
        int ly = my0 + ((int)lm->ty * map_h) / HEARTH_GLOBE_H;
        fill_rect_px(lx - 1, ly - 1, 3, 3, lm->enterable ? 0xFFFFF1A8u : 0xFFE8A048u);
    }

    /* Designer Mode Selected Continent Warp Reticle */
    if (show_designer) {
        uint8_t cid = (st->atlas_cursor < REGION_COUNT) ? st->atlas_cursor : 0u;
        int wx = mx0 + ((int)WARP_RX[cid] * map_w) / HEARTH_GLOBE_W;
        int wy = my0 + ((int)WARP_RY[cid] * map_h) / HEARTH_GLOBE_H;
        uint32_t rc = ((st->frame_count >> 3) & 1u) ? 0xFFFFF1A8u : 0xFF66E2FFu;
        draw_rect_outline(wx - 4, wy - 4, 9, 9, rc);
    }

    /* Blinking Live Hero Marker */
    int htx = ((FROM_FP(st->hero_fx) / HEARTH_TILE_SIZE) % HEARTH_GLOBE_W + HEARTH_GLOBE_W) % HEARTH_GLOBE_W;
    int hty = ((FROM_FP(st->hero_fy) / HEARTH_TILE_SIZE) % HEARTH_GLOBE_H + HEARTH_GLOBE_H) % HEARTH_GLOBE_H;
    int px = mx0 + (htx * map_w) / HEARTH_GLOBE_W;
    int py = my0 + (hty * map_h) / HEARTH_GLOBE_H;
    uint32_t hc = ((st->frame_count >> 3) & 1u) ? 0xFFFFFFFFu : 0xFFFF4A4Au;
    fill_rect_px(px - 2, py - 2, 5, 5, 0xFF14101Cu);
    fill_rect_px(px - 1, py - 1, 3, 3, hc);

    char foot[72];
    const char *vname = (st->active_vehicle < 6u) ? VEH_LABELS[st->active_vehicle] : "On Foot";
    if (show_designer) {
        uint8_t cid = (st->atlas_cursor < REGION_COUNT) ? st->atlas_cursor : 0u;
        snprintf(foot, sizeof(foot), "WARP: < %s >  [SPACE] GO", HEARTH_REGION_NAMES[cid]);
        draw_text_centered(w / 2, by + bh - 23, foot, 0xFFFFF1A8u, false);
        snprintf(foot, sizeof(foot), "VESSEL: %s [UP/DN]  [M/ESC] CLOSE", vname);
        draw_text_centered(w / 2, by + bh - 12, foot, 0xFF9AD8F4u, false);
    } else {
        if (st->is_world_map) {
            snprintf(foot, sizeof(foot), "TRAVEL: %s  [SPACE/Y] SAVE  [M/ESC] CLOSE", vname);
        } else {
            snprintf(foot, sizeof(foot), "TRAVEL: %s   [M / ESC / B] CLOSE", vname);
        }
        draw_text_centered(w / 2, by + bh - 14, foot, 0xFFFFF1A8u, false);
    }
}

/* ============================================================================
 * 6b. BOOT SPLASH, ILLUSTRATED SPLIT-WORLD TITLE, 3-SLOT SAVE MENU & CREDITS
 * ============================================================================ */
#define SDL_SPLASH_CARD_FRAMES  210
#define SDL_SPLASH_TOTAL_FRAMES (SDL_SPLASH_CARD_FRAMES * 2)

static void render_sdl_boot_splash(int frame) {
    int w = (int)g_ppu_w;
    int h = (int)g_ppu_h;
    int cx = w / 2;
    int sp = (frame < SDL_SPLASH_CARD_FRAMES) ? 0 : 1;
    int lf = (sp == 0) ? frame : (frame - SDL_SPLASH_CARD_FRAMES);
    int fade = 0;
    /* Smooth 0.55s fade-in, 2.35s animated showcase, 0.60s fade-out */
    if (lf < 32) fade = ((32 - lf) * 255) / 32;
    else if (lf > 174) fade = ((lf - 174) * 255) / 36;
    if (fade > 255) fade = 255;

    if (sp == 0) {
        /* Splash 1: Hearthworks Interactive — Wrought-Iron Lantern & Flickering Flame */
        fill_rect_px(0, 0, w, h, 0xFF141020u);
        int halo = 46 + ((HEARTH_SIN64[(frame >> 2) & 63u] * 5) >> 7);
        fill_ellipse_alpha(cx, 72, halo, halo, 0xFFFFA838u, (uint8_t)(28 + (((frame >> 3) & 3) * 4)));
        /* Lantern frame */
        fill_rect_px(cx - 10, 44, 20, 3, 0xFF6E5C7Au);
        fill_rect_px(cx - 6,  40, 12, 4, 0xFFB88642u);
        fill_rect_px(cx - 14, 47, 28, 3, 0xFFF0C060u);
        fill_rect_px(cx - 12, 50, 24, 28, 0xFF98361Cu);
        fill_rect_px(cx - 10, 52, 20, 24, 0xFFE46824u);
        fill_rect_px(cx - 8,  54, 16, 20, 0xFFFFB438u);
        fill_rect_px(cx - 13, 50, 3,  28, 0xFF3E3450u);
        fill_rect_px(cx + 10, 50, 3,  28, 0xFF3E3450u);
        fill_rect_px(cx - 15, 78, 30, 4,  0xFF524662u);
        fill_rect_px(cx - 13, 78, 26, 1,  0xFFF0C060u);
        /* Flickering flame core */
        int fx = cx + (((frame >> 4) & 1) ? 1 : 0);
        fill_ellipse_alpha(fx, 68, 6, 8, 0xFFFFE878u, 255);
        fill_ellipse_alpha(fx, 67, 3, 5, 0xFFFFFDF0u, 255);
        /* Rising warm lantern embers */
        for (int e = 0; e < 6; e++) {
            int ey = 66 - ((lf + e * 29) % 52);
            int ex = cx + ((HEARTH_SIN64[((lf >> 2) + e * 13) & 63u] * 18) >> 7);
            put_px(ex, ey, (e & 1) ? 0xFFFFE884u : 0xFFFF9840u);
        }
        /* Gilded divider */
        fill_rect_px(cx - 72, 114, 144, 1, 0xFFF0C060u);
        fill_rect_px(cx - 64, 116, 128, 1, 0xFF5A4868u);
        draw_text_centered(cx, 96,  "HEARTHWORKS INTERACTIVE", 0xFFFFE078u, true);
        draw_text_centered(cx, 126, "16-Bit Storybook RPG Engine", 0xFFF6ECD4u, false);
        draw_text_centered(cx, 140, "Build " HEARTH_VERSION_STR, 0xFF7CE0F8u, false);
    } else {
        /* Splash 2: Project Hearth — Ruby Heart-Ember & Emerald Oak Laurel */
        fill_rect_px(0, 0, w, h, 0xFF0E1D1Cu);
        int halo = 44 + ((HEARTH_SIN64[(frame >> 2) & 63u] * 6) >> 7);
        fill_ellipse_alpha(cx, 68, halo, halo, 0xFFE84452u, (uint8_t)(24 + (((frame >> 3) & 3) * 4)));
        /* Emerald laurel & golden halo */
        fill_ellipse_alpha(cx, 66, 20, 20, 0xFFE8B854u, 220);
        fill_ellipse_alpha(cx, 66, 17, 17, 0xFF142824u, 255);
        fill_ellipse_alpha(cx - 14, 78, 9, 6, 0xFF2E8C54u, 255);
        fill_ellipse_alpha(cx + 14, 78, 9, 6, 0xFF2E8C54u, 255);
        fill_ellipse_alpha(cx - 15, 76, 5, 3, 0xFF64CC74u, 255);
        fill_ellipse_alpha(cx + 15, 76, 5, 3, 0xFF64CC74u, 255);
        /* Ruby Heart-Ember */
        fill_ellipse_alpha(cx - 5, 62, 6, 6, 0xFFE84452u, 255);
        fill_ellipse_alpha(cx + 5, 62, 6, 6, 0xFFE84452u, 255);
        fill_rect_px(cx - 10, 64, 20, 5, 0xFFE84452u);
        fill_rect_px(cx - 7,  69, 14, 4, 0xFFE84452u);
        fill_rect_px(cx - 4,  73, 8,  3, 0xFF9C2434u);
        fill_rect_px(cx - 6,  59, 3,  3, 0xFFFFFFFFu);
        fill_rect_px(cx - 72, 114, 144, 1, 0xFFE8B854u);
        draw_text_scaled_centered(cx, 92, "PROJECT HEARTH", 0xFFFFE884u, 2);
        draw_text_centered(cx, 126, "Tales of Alderbrook & Evertale", 0xFFF8EED8u, false);
        draw_text_centered(cx, 140, "A Handcrafted 16-Bit Journey", 0xFF7CE4F8u, false);
    }

    /* Twinkling corner stars */
    for (int i = 0; i < 8; i++) {
        int sx = 24 + ((i * 47 + (sp * 19)) % (w - 48));
        int sy = 18 + ((i * 29) % 74);
        bool bright = (((frame >> 4) + i) & 3) == 0;
        put_px(sx, sy, bright ? 0xFFFFFFFFu : 0xFFAEC8E8u);
        if (bright) {
            put_px(sx - 1, sy, 0xFFE8D084u);
            put_px(sx + 1, sy, 0xFFE8D084u);
            put_px(sx, sy - 1, 0xFFE8D084u);
            put_px(sx, sy + 1, 0xFFE8D084u);
        }
    }
    draw_text_centered(cx, h - 18, "Press Any Button to Skip", 0xFF78829Au, false);

    if (fade > 0) {
        fill_rect_alpha(0, 0, w, h, 0xFF06050Cu, (uint8_t)fade);
    }
}

static void blit_sdl_title_logo(int w, int h, double cx, double cy, double dst_w, double dst_h) {
    int x0 = (int)(cx - dst_w * 0.5);
    int y0 = (int)(cy - dst_h * 0.5);
    int x1 = (int)(cx + dst_w * 0.5);
    int y1 = (int)(cy + dst_h * 0.5);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > w) x1 = w;
    if (y1 > h) y1 = h;
    double inv_w = (double)CINEMA_SDL_TITLE_LOGO_W / dst_w;
    double inv_h = (double)CINEMA_SDL_TITLE_LOGO_H / dst_h;
    double left = cx - dst_w * 0.5;
    double top  = cy - dst_h * 0.5;

    for (int y = y0; y < y1; y++) {
        int sy = (int)(((double)y + 0.5 - top) * inv_h);
        if (sy < 0 || sy >= CINEMA_SDL_TITLE_LOGO_H) continue;
        const uint16_t *lrgb = &CINEMA_SDL_TITLE_LOGO_RGB[sy * CINEMA_SDL_TITLE_LOGO_W];
        const uint8_t  *la   = &CINEMA_SDL_TITLE_LOGO_A[sy * CINEMA_SDL_TITLE_LOGO_W];
        uint32_t *drow = &g_fb[y * FB_MAX_W];
        for (int x = x0; x < x1; x++) {
            int sx = (int)(((double)x + 0.5 - left) * inv_w);
            if (sx < 0 || sx >= CINEMA_SDL_TITLE_LOGO_W) continue;
            uint8_t a = la[sx];
            if (a == 0u) continue;
            uint32_t sc = rgb565_to_argb(lrgb[sx]);
            if (a >= 250u) {
                drow[x] = sc;
            } else {
                uint32_t dc = drow[x];
                uint32_t ia = (uint32_t)(255u - a);
                uint32_t r = ((((sc >> 16) & 0xFFu) * a) + (((dc >> 16) & 0xFFu) * ia)) >> 8;
                uint32_t g = ((((sc >> 8)  & 0xFFu) * a) + (((dc >> 8)  & 0xFFu) * ia)) >> 8;
                uint32_t b = ((( sc        & 0xFFu) * a) + (( dc        & 0xFFu) * ia)) >> 8;
                drow[x] = 0xFF000000u | (r << 16) | (g << 8) | b;
            }
        }
    }
}

static void render_title_key_art_backdrop(const HearthState *st) {
    static const double SCALE_STEPS[13] = {
        4.20, 3.55, 2.98, 2.50, 2.10, 1.77, 1.50,
        1.29, 1.14, 1.04, 0.95, 1.03, 1.00
    };
    static const double CYT_STEPS[13] = {
        0.000, 0.078, 0.176, 0.297, 0.430, 0.570, 0.703,
        0.820, 0.914, 0.977, 1.016, 0.992, 1.000
    };
    int w = (int)g_ppu_w;
    int h = (int)g_ppu_h;
    uint32_t fc = st->frame_count;
    const uint16_t *src = CINEMA_SDL_TITLE_BG;
    bool in_zoom = (st->mode == MODE_TITLE && st->title_intro_tick < HEARTH_TITLE_INTRO_FLASH_PEAK);
    double base_logo_w = (w >= 300) ? 173.0 : 146.0;
    double base_logo_h = base_logo_w * ((double)CINEMA_SDL_TITLE_LOGO_H / (double)CINEMA_SDL_TITLE_LOGO_W);
    double rest_cy = (double)h * 0.249;

    if (in_zoom) {
        /* 12-step staggered Rayearth Saturn fly-in (4 frames/step = 15fps): ONLY the Logo + Flame Shield over black! */
        uint8_t step = (st->title_intro_tick >= HEARTH_TITLE_INTRO_ZOOM_END)
                     ? 12u
                     : (uint8_t)(st->title_intro_tick >> 2);
        if (step > 12u) step = 12u;
        double sc = SCALE_STEPS[step];
        double cyt = CYT_STEPS[step];
        double cur_cy = ((double)h * 0.5) - (((double)h * 0.5 - rest_cy) * cyt);

        for (int y = 0; y < h; y++) {
            uint32_t *drow = &g_fb[y * FB_MAX_W];
            for (int x = 0; x < w; x++) {
                drow[x] = 0xFF000000u;
            }
        }
        blit_sdl_title_logo(w, h, (double)w * 0.5, cur_cy, base_logo_w * sc, base_logo_h * sc);
    } else {
        /* Clean logo-free 340x224 painted dual-world scene with gentle Ken Burns pan + separated floating crest */
        int max_px = CINEMA_SDL_TITLE_W - w;
        if (max_px < 0) max_px = 0;
        int pan_x = (max_px / 2) + ((HEARTH_SIN64[(fc >> 3) & 63u] * (max_px / 2)) >> 7);
        if (pan_x < 0) pan_x = 0;
        if (pan_x > max_px) pan_x = max_px;

        for (int y = 0; y < h; y++) {
            int sy = (y < CINEMA_SDL_TITLE_H) ? y : (CINEMA_SDL_TITLE_H - 1);
            const uint16_t *srow = &src[sy * CINEMA_SDL_TITLE_W + pan_x];
            uint32_t *drow = &g_fb[y * FB_MAX_W];
            for (int x = 0; x < w; x++) {
                drow[x] = rgb565_to_argb(srow[x]);
            }
        }
        blit_sdl_title_logo(w, h, (double)w * 0.5, rest_cy, base_logo_w, base_logo_h);
    }

    /* Keep Stage 0 (Press Start) painted artwork 100% pure & unobstructed; add soft scrim only for Stage 1+ */
    if (st->mode != MODE_TITLE || st->title_phase != TITLE_PHASE_PRESS_START) {
        for (int y = h - 96; y < h; y++) {
            int d = y - (h - 96);
            uint8_t a = (uint8_t)((d * 135) / 96);
            fill_rect_alpha(0, y, w, 1, 0xFF101812u, a);
        }
    }

    /* Animated autumn leaves (left / Alderbrook) & glowing emerald/gold motes (right / Evertale) */
    if (st->mode != MODE_TITLE || st->title_intro_tick >= HEARTH_TITLE_INTRO_CHIME) {
        for (int i = 0; i < 14; i++) {
            if (i < 7) {
                int lx = ((i * 29 + (int)(fc >> 1)) % (w / 2 + 24)) - 12;
                int ly = ((i * 37 + (int)((fc >> 2) * (1 + (i & 1)))) % (h - 28)) + 14;
                int sway = HEARTH_SIN64[((fc >> 2) + (uint32_t)(i * 11)) & 63u] >> 5;
                uint32_t lcol = (i & 1) ? 0xFFE86A38u : 0xFFF5B841u;
                fill_rect_px(lx + sway, ly, 3, 2, lcol);
                put_px(lx + sway + 1, ly, 0xFFFFE898u);
            } else {
                int k = i - 7;
                if (((fc + (uint32_t)(k * 19)) & 31u) >= 24u) continue;
                int rx = (w / 2 - 12) + ((k * 31 + (int)(fc >> 2)) % (w / 2 + 12));
                int ry = 18 + ((k * 29 + (int)(fc >> 3)) % (h - 46));
                int bob = HEARTH_SIN64[((fc >> 2) + (uint32_t)(k * 9)) & 63u] >> 5;
                uint32_t mcol = (k & 1) ? 0xFF7CF8C8u : 0xFFFFF1A8u;
                fill_ellipse_alpha(rx, ry + bob, 3, 3, mcol, 90);
                fill_rect_px(rx - 1, ry + bob - 1, 2, 2, mcol);
                put_px(rx, ry + bob, 0xFFFFFFFFu);
            }
        }
    }

    /* Luminous pure-white flash peaking at ticks 68..75 and fading cleanly into vibrant painted artwork */
    if (st->mode == MODE_TITLE &&
        st->title_intro_tick >= HEARTH_TITLE_INTRO_FLASH_START &&
        st->title_intro_tick < HEARTH_TITLE_INTRO_FLASH_END) {
        uint8_t wa = 255u;
        if (st->title_intro_tick < HEARTH_TITLE_INTRO_FLASH_PEAK) {
            wa = (uint8_t)(((uint32_t)(st->title_intro_tick - HEARTH_TITLE_INTRO_FLASH_START) * 255u) /
                           (uint32_t)(HEARTH_TITLE_INTRO_FLASH_PEAK - HEARTH_TITLE_INTRO_FLASH_START));
        } else if (st->title_intro_tick >= HEARTH_TITLE_INTRO_FLASH_HOLD) {
            wa = (uint8_t)(((uint32_t)(HEARTH_TITLE_INTRO_FLASH_END - st->title_intro_tick) * 255u) /
                           (uint32_t)(HEARTH_TITLE_INTRO_FLASH_END - HEARTH_TITLE_INTRO_FLASH_HOLD));
        }
        if (wa > 0u) {
            fill_rect_alpha(0, 0, w, h, 0xFFFFFFFFu, wa);
        }
    }
}

static void render_sdl_save_menu_overlay(const HearthState *st) {
    int w = (int)g_ppu_w;
    int h = (int)g_ppu_h;
    int bw = (w >= 300) ? 268 : 236;
    int bh = 166;
    int bx = (w - bw) / 2;
    int by = (h - bh) / 2;

    fill_rect_alpha(0, 0, w, h, 0xFF0A100Cu, 155);
    draw_grandia_panel(bx, by, bw, bh, true, false);

    draw_text_centered(w / 2, by + 9,
                       st->save_menu_is_load ? "Load Adventure" : "Save Progress",
                       0xFFFFF4C2u, true);
    draw_text_centered(w / 2, by + 20, "Select one of 3 Save Slots", 0xFF9AD8F4u, false);

    for (uint8_t s = 0; s < HEARTH_SAVE_SLOTS; s++) {
        const HearthSaveSummary *sm = &st->save_slots[s];
        bool sel = (st->save_menu_cursor == s);
        int sy = by + 34 + (int)s * 34;
        int sx = bx + 10;
        int sw = bw - 20;
        draw_grandia_panel(sx, sy, sw, 29, sel, false);

        char hdr[48], sub[64];
        if (sm->valid) {
            const char *zname = HEARTH_ZONE_NAMES[(sm->zone_id < ZONE_COUNT) ? sm->zone_id : 0u];
            snprintf(hdr, sizeof(hdr), "%sSlot %u  %s", sel ? "> " : "  ", (unsigned)(s + 1u), zname);
            snprintf(sub, sizeof(sub), "  Lv.%u   %uG   Time %02u:%02u",
                     (unsigned)sm->hero_level, (unsigned)sm->guilders,
                     (unsigned)(sm->play_minutes / 60u), (unsigned)(sm->play_minutes % 60u));
            draw_text(sx + 6, sy + 5, hdr, sel ? 0xFFFFF1A8u : 0xFFE8E2D4u, true);
            draw_text(sx + 6, sy + 16, sub, sel ? 0xFFA8F0B4u : 0xFF9AD8F4u, false);
        } else {
            snprintf(hdr, sizeof(hdr), "%sSlot %u  --- Empty Slot ---", sel ? "> " : "  ", (unsigned)(s + 1u));
            draw_text(sx + 6, sy + 10, hdr, sel ? 0xFFFFF1A8u : 0xFFA4B8A4u, false);
        }
    }

    if (st->save_menu_msg_frames > 0u) {
        char msg[48];
        if (st->save_menu_msg_kind == 1u) {
            snprintf(msg, sizeof(msg), "Saved to Slot %u!", (unsigned)(st->save_menu_cursor + 1u));
            draw_text_centered(w / 2, by + bh - 26, msg, 0xFFA8F0B4u, true);
        } else if (st->save_menu_msg_kind == 2u) {
            draw_text_centered(w / 2, by + bh - 26, "That slot is empty!", 0xFFFFB088u, true);
        } else {
            draw_text_centered(w / 2, by + bh - 26, "Save file could not be read.", 0xFFFF8888u, true);
        }
    }
    draw_text_centered(w / 2, by + bh - 13,
                       st->save_menu_is_load ? "[Space/Enter] Load   [X/Esc] Back"
                                             : "[Space/Enter] Save   [X/Esc] Back",
                       0xFFE6DEC8u, false);
}

static void render_sdl_credits_overlay(const HearthState *st) {
    static const char * const CREDITS[18] = {
        "Project Hearth",
        "Tales of Alderbrook & Evertale",
        "",
        "Engine & Portable ANSI C Core",
        "Hearthworks Interactive",
        "",
        "Multi-Platform 16-Bit Hosts",
        "Super Nintendo (Mode 1 / SPC700)",
        "Sega Genesis (VDP / YM2612 FM)",
        "Native Desktop (SDL2 Software PPU)",
        "WebAssembly + React Studio",
        "",
        "16-Bit Art & Cinema Direction",
        "Emerald Dragon & Chrono Inspired",
        "",
        "Original 21-Track Soundtrack",
        "Overture of Two Worlds",
        "Thank you for playing!"
    };
    int w = (int)g_ppu_w;
    int h = (int)g_ppu_h;
    int bx = 18;
    int by = 22;
    int bw = w - 36;
    int bh = h - 46;

    draw_grandia_panel(bx, by, bw, bh, true, false);
    draw_text_centered(w / 2, by + 8, "Credits", 0xFFFFF4C2u, true);

    int scroll_px = (int)((st->credits_scroll >> 1) % 340u);
    int y0 = by + bh - 20 - scroll_px;
    for (int i = 0; i < 18; i++) {
        int ly = y0 + i * 14;
        if (ly >= by + 22 && ly <= by + bh - 22 && CREDITS[i][0] != '\0') {
            uint32_t col = (i == 0 || i == 3 || i == 6 || i == 12 || i == 15 || i == 17)
                         ? 0xFFFFE884u : 0xFFF2EAD6u;
            draw_text_centered(w / 2, ly, CREDITS[i], col, (i == 0 || i == 17));
        }
    }
    draw_text_centered(w / 2, h - 15, "[Esc / X / Start] Return to Title", 0xFF9AD8F4u, true);
}

/* ============================================================================
 * 6c. CROSS-PLATFORM BINARY SAVE FILE PERSISTENCE (3 SLOTS)
 * ============================================================================ */
static HearthSaveSlot g_sdl_saves[HEARTH_SAVE_SLOTS];

static void sdl_build_save_path(char *out, size_t cap) {
    char *pref = SDL_GetPrefPath("Hearthworks", "ProjectHearth");
    if (pref != NULL) {
        snprintf(out, cap, "%shearth_saves.sav", pref);
        SDL_free(pref);
    } else {
        snprintf(out, cap, "hearth_saves.sav");
    }
}

static void sdl_save_load_all(HearthState *st) {
    char path[512];
    sdl_build_save_path(path, sizeof(path));
    memset(g_sdl_saves, 0, sizeof(g_sdl_saves));
    FILE *fp = fopen(path, "rb");
    if (fp != NULL) {
        size_t got = fread(g_sdl_saves, sizeof(HearthSaveSlot), HEARTH_SAVE_SLOTS, fp);
        (void)got;
        fclose(fp);
    }
    for (uint8_t s = 0; s < HEARTH_SAVE_SLOTS; s++) {
        HearthSaveSummary sum;
        hearth_save_peek_summary(&g_sdl_saves[s], &sum);
        hearth_save_set_summary(st, s, &sum);
    }
}

static void sdl_service_save_req(HearthState *st) {
    if (st->save_req_kind == SAVE_REQ_NONE) return;
    uint8_t req  = st->save_req_kind;
    uint8_t slot = st->save_req_slot;
    st->save_req_kind = SAVE_REQ_NONE;
    if (slot >= HEARTH_SAVE_SLOTS) return;
    if (req == SAVE_REQ_WRITE) {
        char path[512];
        hearth_save_pack(st, &g_sdl_saves[slot]);
        sdl_build_save_path(path, sizeof(path));
        FILE *fp = fopen(path, "wb");
        if (fp != NULL) {
            fwrite(g_sdl_saves, sizeof(HearthSaveSlot), HEARTH_SAVE_SLOTS, fp);
            fclose(fp);
        }
        HearthSaveSummary sum;
        hearth_save_peek_summary(&g_sdl_saves[slot], &sum);
        hearth_save_set_summary(st, slot, &sum);
    } else if (req == SAVE_REQ_LOAD) {
        if (!hearth_save_unpack(st, &g_sdl_saves[slot])) {
            st->save_menu_msg_kind   = 4u;
            st->save_menu_msg_frames = 90u;
        }
    }
}

static void render_frame(const HearthState *st, const HearthPpuPacket *ppu) {
    g_ppu_w = ppu->width;
    g_ppu_h = ppu->height;
    int w = (int)g_ppu_w;
    int h = (int)g_ppu_h;

    apply_zone_palette(ppu->terrain_pal_id, ppu->tod_phase, ppu->has_outdoor_tod);

    if (st->mode == MODE_INTRO) {
        render_intro_scene(st, ppu);
        render_particles_and_text(st, ppu);
    } else if (st->mode == MODE_TITLE || st->mode == MODE_CREDITS ||
               (st->mode == MODE_SAVE_MENU && st->save_menu_return_mode == MODE_TITLE)) {
        render_title_key_art_backdrop(st);
    } else if (st->mode == MODE_BATTLE || st->mode == MODE_BATTLE_VICTORY || st->mode == MODE_BATTLE_DEFEAT) {
        render_battle_scene(st, ppu);
        render_particles_and_text(st, ppu);
    } else {
        /* Overworld / Title / Cutscene Tilemap Renderer */
        int cam_x = ppu->cam_x - ppu->shake_x;
        int cam_y = ppu->cam_y - ppu->shake_y;
        int mw = st->map_w ? (int)st->map_w : HEARTH_MAP_W;
        int mh = st->map_h ? (int)st->map_h : HEARTH_MAP_H;

        if (ppu->has_mountain_vista) {
            render_mountain_vista(st, ppu, cam_x);
        }

        int tx0 = ((cam_x >= 0) ? (cam_x / HEARTH_TILE_SIZE) : ((cam_x - 15) / HEARTH_TILE_SIZE)) - 1;
        int ty0 = ((cam_y >= 0) ? (cam_y / HEARTH_TILE_SIZE) : ((cam_y - 15) / HEARTH_TILE_SIZE)) - 1;
        int tx1 = ((cam_x + w) >= 0 ? ((cam_x + w) / HEARTH_TILE_SIZE) : (((cam_x + w) - 15) / HEARTH_TILE_SIZE)) + 1;
        int ty1 = ((cam_y + h) >= 0 ? ((cam_y + h) / HEARTH_TILE_SIZE) : (((cam_y + h) - 15) / HEARTH_TILE_SIZE)) + 1;
        if (!st->is_world_map) {
            if (tx0 < 0) tx0 = 0;
            if (ty0 < 0) ty0 = 0;
            if (tx1 >= mw) tx1 = mw - 1;
            if (ty1 >= mh) ty1 = mh - 1;
        }

        /* Layer 1: BG1 Ground & Architecture (Unified 60-Color Chrono/Mana Autotiled PPU) */
        uint8_t anim_f = (uint8_t)((ppu->frame_count >> 4) & 3u);
        for (int ty = ty0; ty <= ty1; ty++) {
            for (int tx = tx0; tx <= tx1; tx++) {
                uint8_t tile, ov_here = 0u, tn, ts, tw, te, tnw, tne, tsw, tse;
                uint16_t mx_u, my_u;
                if (st->is_world_map) {
                    mx_u = (uint16_t)(tx & (HEARTH_GLOBE_W - 1));
                    my_u = (uint16_t)(((ty % HEARTH_GLOBE_H) + HEARTH_GLOBE_H) % HEARTH_GLOBE_H);
                    uint16_t mx_w = (uint16_t)((mx_u - 1u) & (HEARTH_GLOBE_W - 1u));
                    uint16_t mx_e = (uint16_t)((mx_u + 1u) & (HEARTH_GLOBE_W - 1u));
                    uint16_t my_n = (uint16_t)((my_u + HEARTH_GLOBE_H - 1u) % HEARTH_GLOBE_H);
                    uint16_t my_s = (uint16_t)((my_u + 1u) % HEARTH_GLOBE_H);
                    hearth_globe_cell(mx_u, my_u, &tile, &ov_here, NULL, NULL);
                    hearth_globe_cell(mx_u, my_n, &tn, NULL, NULL, NULL);
                    hearth_globe_cell(mx_u, my_s, &ts, NULL, NULL, NULL);
                    hearth_globe_cell(mx_w, my_u, &tw, NULL, NULL, NULL);
                    hearth_globe_cell(mx_e, my_u, &te, NULL, NULL, NULL);
                    hearth_globe_cell(mx_w, my_n, &tnw, NULL, NULL, NULL);
                    hearth_globe_cell(mx_e, my_n, &tne, NULL, NULL, NULL);
                    hearth_globe_cell(mx_w, my_s, &tsw, NULL, NULL, NULL);
                    hearth_globe_cell(mx_e, my_s, &tse, NULL, NULL, NULL);
                } else {
                    int tx_l = (tx > 0)      ? (tx - 1) : tx;
                    int tx_r = (tx + 1 < mw) ? (tx + 1) : tx;
                    int ty_u = (ty > 0)      ? (ty - 1) : ty;
                    int ty_d = (ty + 1 < mh) ? (ty + 1) : ty;
                    mx_u = (uint16_t)tx;
                    my_u = (uint16_t)ty;
                    tile = st->map_bg1[ty * mw + tx];
                    if (tile == T_MTN_SKY && ppu->has_mountain_vista) continue;
                    ov_here = st->map_bg2[ty * mw + tx];
                    tn  = st->map_bg1[ty_u * mw + tx];
                    ts  = st->map_bg1[ty_d * mw + tx];
                    tw  = st->map_bg1[ty * mw + tx_l];
                    te  = st->map_bg1[ty * mw + tx_r];
                    tnw = st->map_bg1[ty_u * mw + tx_l];
                    tne = st->map_bg1[ty_u * mw + tx_r];
                    tsw = st->map_bg1[ty_d * mw + tx_l];
                    tse = st->map_bg1[ty_d * mw + tx_r];
                }
                uint8_t meta_flags = st->is_world_map
                    ? 1u
                    : (uint8_t)(hearth_local_tile_flags(st->map_bg1, mx_u, my_u, (uint16_t)mw, (uint16_t)mh) |
                                ((st->zone_id == ZONE_ALDER_GRAVEYARD) ? 8u : 0u) |
                                ((st->zone_id == ZONE_HOLLOW_GLADE) ? 16u : 0u) |
                                ((st->ch1_step >= 6u || st->story_stage >= STORY_EVERTALE_AWAKENED) ? 32u : 0u) |
                                ((st->zone_id == ZONE_ROWAN_UPSTAIRS && st->ch1_step >= 6u &&
                                  (st->time_of_day == TOD_NIGHT || st->story_stage < STORY_EVERTALE_AWAKENED)) ? 64u : 0u));
                uint8_t meta = hearth_resolve_chrono_meta(tile, ov_here, tn, ts, tw, te,
                                                          tnw, tne, tsw, tse,
                                                          mx_u, my_u, meta_flags);
                draw_chrono_meta16(tx * HEARTH_TILE_SIZE - cam_x,
                                   ty * HEARTH_TILE_SIZE - cam_y, meta, anim_f);
            }
        }

        /* World Map landmarks render natively via unified 16-bit Chrono metatiles & OAM across all 4 platforms! */

        /* Layer 2: Y-Sorted OAM Sprites (o->x, o->y are already screen-relative from hearth_core.c) */
        for (uint8_t i = 0; i < ppu->oam_count; i++) {
            const HearthOamSprite *o = &ppu->oam[i];
            if (o->layer <= 1) {
                draw_oam_sprite(o, o->x + ppu->shake_x, o->y + ppu->shake_y, ppu->frame_count);
            }
        }

        /* Layer 3: BG2 Overhead Tree Canopies & Roof Eaves (Unified 60-Color Chrono/Mana) */
        for (int ty = ty0; ty <= ty1; ty++) {
            for (int tx = tx0; tx <= tx1; tx++) {
                uint8_t ov;
                if (st->is_world_map) {
                    uint16_t wx = (uint16_t)(tx & (HEARTH_GLOBE_W - 1));
                    uint16_t wy = (uint16_t)(((ty % HEARTH_GLOBE_H) + HEARTH_GLOBE_H) % HEARTH_GLOBE_H);
                    hearth_globe_cell(wx, wy, NULL, &ov, NULL, NULL);
                } else {
                    ov = st->map_bg2[ty * mw + tx];
                }
                if (ov != O_NONE && ov <= O_OAK_TOP) {
                    draw_chrono_meta16(tx * HEARTH_TILE_SIZE - cam_x,
                                       ty * HEARTH_TILE_SIZE - cam_y,
                                       (uint8_t)(CM_OV_CANOPY_TL + (ov - 1u)), 0u);
                }
            }
        }

        /* Layer 4: Overhead FX OAM (Windmill sails, emotes, Heart Orb) */
        for (uint8_t i = 0; i < ppu->oam_count; i++) {
            const HearthOamSprite *o = &ppu->oam[i];
            if (o->layer >= 2) {
                draw_oam_sprite(o, o->x + ppu->shake_x, o->y + ppu->shake_y, ppu->frame_count);
            }
        }

        /* Layer 4.5: Living Chrono/Mana Biome Atmosphere (Sunbeams, Lantern Halos, Drifting Particles) */
        render_sdl2_living_atmosphere(st, ppu, cam_x, cam_y, tx0, ty0, tx1, ty1, mw);

        if (st->is_world_map && st->mode == MODE_EXPLORE) {
            render_sdl_world_banners(st, ppu, cam_x, cam_y);
        }

        /* Optional Debug Hitbox Overlay (F6) */
        if (st->tuning.show_hitboxes) {
            int hx = FROM_FP(st->hero_fx) - cam_x;
            int hy = FROM_FP(st->hero_fy) - cam_y;
            draw_rect_outline(hx - 5, hy - 7, 10, 8, 0xFF5AD2F4u);
        }

        /* Lantern Lighting Mask (Deep Sewer Darkness vs Smoothly-Fading Outdoor/World-Map Night) */
        int dark_strength = 0; /* 0..256 */
        uint8_t world_dusk_a = 0u;
        if (st->mode == MODE_EXPLORE || st->mode == MODE_CUTSCENE || st->mode == MODE_FISHING) {
            if (ppu->has_outdoor_tod) {
                uint16_t tp = (uint16_t)(ppu->tod_phase & 1023u);
                if (tp >= 768u && tp <= 896u) {
                    dark_strength = 256;
                } else if (tp > 576u && tp < 768u) {
                    dark_strength = (int)(((uint32_t)(tp - 576u) * 256u) / 192u);
                } else if (tp > 896u) {
                    dark_strength = (int)(((uint32_t)(1024u - tp) * 256u) / 128u);
                }
                if (st->is_world_map) {
                    if (tp > 352u && tp <= 512u) {
                        world_dusk_a = (uint8_t)(((uint32_t)(tp - 352u) * 32u) / 160u);
                    } else if (tp > 512u && tp < 672u) {
                        world_dusk_a = (uint8_t)(((uint32_t)(672u - tp) * 32u) / 160u);
                    }
                }
            } else if (ppu->zone_is_dark) {
                dark_strength = 256;
            }
        }
        if (world_dusk_a > 0u) {
            fill_rect_alpha(0, 0, w, h, 0xFFDA6C2Cu, world_dusk_a);
        }
        /* Spooky low creeping graveyard mist ribbons & subtle twilight lantern pools */
        if (st->zone_id == ZONE_ALDER_GRAVEYARD) {
            for (int mi = 0; mi < 4; mi++) {
                int fog_x = ((mi * 112 + (int)(ppu->frame_count >> 2) * (1 + (mi & 1)) - (cam_x >> 1)) % (w + 140)) - 90;
                int fog_y = 66 + mi * 40 - ((cam_y >> 2) & 15);
                fill_rect_alpha(fog_x, fog_y, 118, 12, 0xFF9EB4CCu, 22);
                fill_rect_alpha(fog_x + 14, fog_y + 3, 88, 6, 0xFFC6D8EAu, 18);
            }
            if (dark_strength < 72) dark_strength = 72;
        }
        if (dark_strength > 0) {
            int lhx, lhy;
            int base_min = st->is_world_map ? 156 : (ppu->has_outdoor_tod ? 116 : 56);
            int min_scale = 255 - (((255 - base_min) * dark_strength) >> 8);
            int blue_boost = ((ppu->has_outdoor_tod ? 36 : 18) * dark_strength) >> 8;
            int span = 255 - min_scale;
            int lx[16], ly[16], lcnt = 0;
            if (st->is_world_map) {
                int gw_px = HEARTH_GLOBE_W * HEARTH_TILE_SIZE;
                int gh_px = HEARTH_GLOBE_H * HEARTH_TILE_SIZE;
                lhx = w / 2 + wrap_delta(FROM_FP(st->hero_fx), cam_x + w / 2, gw_px);
                lhy = h / 2 + wrap_delta(FROM_FP(st->hero_fy), cam_y + h / 2, gh_px) - 6;
                for (uint8_t idx = 0; idx < HEARTH_GLOBE_LANDMARK_COUNT && lcnt < 16; idx++) {
                    const HearthGlobeLandmark *lm = &HEARTH_GLOBE_LANDMARKS[idx];
                    int sx = w / 2 + wrap_delta((int)lm->tx * 16 + 8, cam_x + w / 2, gw_px);
                    int sy = h / 2 + wrap_delta((int)lm->ty * 16 + 8, cam_y + h / 2, gh_px) - 4;
                    if (sx >= -56 && sx <= w + 56 && sy >= -56 && sy <= h + 56) {
                        lx[lcnt] = sx;
                        ly[lcnt] = sy;
                        lcnt++;
                    }
                }
            } else {
                lhx = FROM_FP(st->hero_fx) - cam_x;
                lhy = FROM_FP(st->hero_fy) - cam_y - 6;
                for (int ty = ty0; ty <= ty1 && lcnt < 16; ty++) {
                    for (int tx = tx0; tx <= tx1 && lcnt < 16; tx++) {
                        if (st->map_bg1[ty * mw + tx] == T_LANTERN_POST) {
                            lx[lcnt] = tx * HEARTH_TILE_SIZE + 8 - cam_x;
                            ly[lcnt] = ty * HEARTH_TILE_SIZE + 4 - cam_y;
                            lcnt++;
                        }
                    }
                }
                if (st->zone_id == ZONE_HOLLOW_GLADE &&
                    (st->ch1_step >= 6u || st->story_stage >= STORY_EVERTALE_AWAKENED) &&
                    lcnt < 16) {
                    lx[lcnt] = 21 * HEARTH_TILE_SIZE + 8 - cam_x;
                    ly[lcnt] = 11 * HEARTH_TILE_SIZE - 4 - cam_y;
                    lcnt++;
                }
            }
            for (int py = 0; py < h; py++) {
                uint32_t *row = &g_fb[py * FB_MAX_W];
                for (int px = 0; px < w; px++) {
                    int dx = px - lhx, dy = py - lhy;
                    int d2 = dx * dx + dy * dy;
                    for (int k = 0; k < lcnt; k++) {
                        int kdx = px - lx[k], kdy = py - ly[k];
                        int kd2 = kdx * kdx + kdy * kdy;
                        if (kd2 < d2) d2 = kd2;
                    }
                    if (d2 > 2200) {
                        int scale = (d2 > 7600) ? min_scale : (255 - ((d2 - 2200) * span) / 5400);
                        uint32_t c = row[px];
                        uint32_t r = (((c >> 16) & 0xFFu) * (uint32_t)scale) >> 8;
                        uint32_t g = (((c >> 8)  & 0xFFu) * (uint32_t)scale) >> 8;
                        uint32_t b = ((c         & 0xFFu) * (uint32_t)(scale + blue_boost > 255 ? 255 : scale + blue_boost)) >> 8;
                        row[px] = 0xFF000000u | (r << 16) | (g << 8) | b;
                    }
                }
            }
        }

        render_particles_and_text(st, ppu);

        /* Contextual [A] Interact Prompt (already screen-relative) */
        if (ppu->interact_active && ppu->interact_label && st->mode == MODE_EXPLORE) {
            char prompt_buf[80];
            snprintf(prompt_buf, sizeof(prompt_buf), "[A] %s", ppu->interact_label);
            int ix = ppu->interact_x + ppu->shake_x;
            int iy = ppu->interact_y + ppu->shake_y;
            int lw = (int)strlen(prompt_buf) * 6 + 10;
            fill_rect_alpha(ix - lw / 2, iy - 5, lw, 11, 0xFF161220u, 220);
            draw_rect_outline(ix - lw / 2, iy - 5, lw, 11, 0xFFF5B841u);
            draw_text_centered(ix, iy - 3, prompt_buf, 0xFFFFF6CCu, false);
        }

        /* Minimal Overworld Top Status Ribbon */
        if (st->mode == MODE_EXPLORE) {
            fill_rect_alpha(4, 4, w - 8, 12, 0xFF14111Du, 195);
            char hud[64];
            if (st->is_world_map) {
                const char *vtag = (st->active_vehicle == VEH_RAFT) ? "Raft"
                                 : (st->active_vehicle == VEH_SHIP) ? "Ship"
                                 : (st->active_vehicle == VEH_BALLOON) ? "Balloon"
                                 : (st->active_vehicle == VEH_AIRSHIP) ? "Airship"
                                 : (st->active_vehicle == VEH_SPACESHIP) ? "Starship" : "Foot";
                snprintf(hud, sizeof(hud), "%s  %uG  [M] Atlas", vtag, (unsigned)st->guilders);
            } else if (ppu->objective_text && ppu->objective_text[0] != '\0' &&
                (st->zone_id == ZONE_ROWAN_HOME || st->zone_id == ZONE_ALDERBROOK ||
                 st->zone_id == ZONE_WHISPERING_WOODS || st->zone_id == ZONE_HOLLOW_GLADE ||
                 st->zone_id == ZONE_ALDER_STATION || st->zone_id == ZONE_ALDER_GRAVEYARD ||
                 st->zone_id == ZONE_DEEP_WOODS || st->zone_id == ZONE_MISTY_SWAMP ||
                 st->zone_id == ZONE_WITCH_HOUSE)) {
                const char *tod_lbl = HEARTH_TOD_NAMES[ppu->time_of_day & 3u];
                snprintf(hud, sizeof(hud), "%s - %.26s", tod_lbl, ppu->objective_text);
            } else {
                snprintf(hud, sizeof(hud), "HP %d/%d MP %d %uG",
                         st->party[0].hp, st->party[0].max_hp,
                         st->party[0].mp, (unsigned)st->guilders);
            }
            const char *zn = (st->is_world_map && st->world_region_id < REGION_COUNT)
                           ? HEARTH_REGION_NAMES[st->world_region_id]
                           : (ppu->zone_name ? ppu->zone_name : "Evertale");
            int zw = (int)strlen(zn) * 6;
            int max_chars = (w - zw - 22) / 6;
            if (max_chars < 0) max_chars = 0;
            if (max_chars < (int)sizeof(hud) && (int)strlen(hud) > max_chars) {
                hud[max_chars] = '\0';
            }
            draw_text(8, 7, hud, 0xFFF4EEDCu, false);
            draw_text(w - zw - 8, 7, zn, 0xFFFFF1A8u, false);
        }

        /* Zone / Continent Arrival Title Ribbon */
        if (ppu->zone_banner_frames > 0 && ppu->zone_name && st->mode == MODE_EXPLORE) {
            int bw2 = (int)strlen(ppu->zone_name) * 6 + 24;
            fill_rect_alpha(w / 2 - bw2 / 2, 22, bw2, 16, 0xFF14111Du, 224);
            draw_rect_outline(w / 2 - bw2 / 2, 22, bw2, 16, 0xFFE8B852u);
            draw_text_centered(w / 2, 27, ppu->zone_name, 0xFFFFF1A8u, true);
        }
    }

    /* Shop, Pause Menu & Fishing Minigame Overlays */
    render_shop_overlay(st);
    render_pause_menu_overlay(st);
    render_fishing_overlay(st, ppu);

    /* World Atlas Minimap Overlay */
    if (st->atlas_open && st->mode == MODE_EXPLORE) {
        render_world_atlas_overlay(st);
    }

    /* Dialogue Box */
    render_dialogue_overlay(st);

    /* Title Overlay (Painted Split-World Key Art has the gilded PROJECT HEARTH logo built in!) */
    if (st->mode == MODE_TITLE) {
        if (st->title_phase == TITLE_PHASE_PRESS_START) {
            if (st->title_intro_tick >= HEARTH_TITLE_INTRO_CHIME) {
                /* Iconic unboxed pulsating "Press Start" floating cleanly at vertical middle over the artwork */
                int wave = 128 + (int)HEARTH_SIN64[(st->frame_count >> 1) & 63u]; /* 1..255 */
                uint32_t r = (uint32_t)(198 + ((57 * wave) >> 8));
                uint32_t g = (uint32_t)(164 + ((82 * wave) >> 8));
                uint32_t b = (uint32_t)(96  + ((108 * wave) >> 8));
                uint32_t col = 0xFF000000u | (r << 16) | (g << 8) | b;
                int py = h / 2 + 12;
                /* Crisp 4-way dark ink outline so "Press Start" pops effortlessly with zero text box */
                draw_text_centered(w / 2 - 1, py,     "Press Start", 0xFF14101Cu, false);
                draw_text_centered(w / 2 + 1, py,     "Press Start", 0xFF14101Cu, false);
                draw_text_centered(w / 2,     py - 1, "Press Start", 0xFF14101Cu, false);
                draw_text_centered(w / 2,     py + 1, "Press Start", 0xFF14101Cu, false);
                draw_text_centered(w / 2,     py,     "Press Start", col,         true);
            }
        } else {
#if HEARTH_DESIGNER_MODE
            static const char *OPTS[4] = {
                "Start New Game",
                "Load Game",
                "Explore Evertale",
                "Credits"
            };
            const int opt_cnt = 4;
#else
            static const char *OPTS[3] = {
                "Start New Game",
                "Load Game",
                "Credits"
            };
            const int opt_cnt = 3;
#endif
            int row_h = 16;
            int box_w = 152;
            int box_h = opt_cnt * row_h + 14;
            int bx = (w - box_w) / 2;
            int by = h - box_h - 10;
            /* Cohesive Grandia x Lunar mossy-pine gilded frame matching the in-game Main Menu */
            draw_grandia_panel(bx, by, box_w, box_h, true, false);
            for (int i = 0; i < opt_cnt; i++) {
                bool sel = (st->title_cursor == (uint8_t)i);
                int ry = by + 7 + i * row_h;
                if (sel) {
                    draw_grandia_panel(bx + 6, ry - 1, box_w - 12, 14, true, false);
                    draw_text(bx + 12, ry + 2, ">", 0xFFFFF4C2u, true);
                }
                draw_text_centered(w / 2 + 3, ry + 2, OPTS[i], sel ? 0xFFFFF4C2u : 0xFFF2EAD6u, true);
            }
#if HEARTH_SHOW_VERSION
            draw_text(w - 38, h - 10, HEARTH_VERSION_STR, 0xFFC4CEC4u, true);
#endif
        }
    }

    if (st->mode == MODE_SAVE_MENU) {
        render_sdl_save_menu_overlay(st);
    } else if (st->mode == MODE_CREDITS) {
        render_sdl_credits_overlay(st);
    }

    /* Battle Victory / Defeat Banners */
    if (st->mode == MODE_BATTLE_VICTORY || st->mode == MODE_BATTLE_DEFEAT) {
        bool won = (st->mode == MODE_BATTLE_VICTORY);
        int box_h = (won && (st->battle.leveled_up || st->battle.tamed_name != NULL)) ? 98 : 76;
        int by = 36;
        fill_rect_alpha(w / 2 - 104, by, 208, box_h, 0xFF161322u, 240);
        draw_rect_outline(w / 2 - 104, by, 208, box_h, won ? 0xFFF5B841u : 0xFFE04E4Eu);
        draw_text_centered(w / 2, by + 8, won ? "Victory!" : "Defeated...", won ? 0xFFFFF1A8u : 0xFFFF8888u, true);
        int ry = by + 22;
        if (won) {
            char stats[56];
            snprintf(stats, sizeof(stats), "EXP +%u   GOLD +%uG   Lv.%u",
                     (unsigned)st->battle.exp_earned, (unsigned)st->battle.guilders_earned, (unsigned)st->hero_level);
            draw_text_centered(w / 2, ry, stats, 0xFFA8D678u, true);
            ry += 12;
            snprintf(stats, sizeof(stats), "HITS:%u  PARRIES:%u  LOCKS:%u",
                     (unsigned)st->battle.combos, (unsigned)st->battle.parries, (unsigned)st->battle.locks_broken);
            draw_text_centered(w / 2, ry, stats, 0xFF9AD8F4u, true);
            ry += 12;
            if (st->battle.leveled_up) {
                snprintf(stats, sizeof(stats), "LEVEL UP! Hero reached Lv.%u!", (unsigned)st->battle.new_level);
                draw_text_centered(w / 2, ry, stats, 0xFFFFF1A8u, true);
                ry += 12;
            }
            if (st->battle.tamed_name != NULL) {
                snprintf(stats, sizeof(stats), "Tamed %s! Joined party!", st->battle.tamed_name);
                draw_text_centered(w / 2, ry, stats, 0xFFFF9EC2u, true);
                ry += 12;
            }
        } else {
            draw_text_centered(w / 2, ry + 6, "Restored at the Waystone.", 0xFFC8C0B4u, true);
        }
        draw_text_centered(w / 2, by + box_h - 14, "Press [Space / A] to continue", 0xFFFFF6CCu, true);
    }

    /* Hitstop / Critical White Screen Flash */
    if (ppu->flash_level > 0) {
        uint8_t a = (uint8_t)(ppu->flash_level * 12u);
        fill_rect_alpha(0, 0, w, h, 0xFFFFFFFFu, a);
    }

    /* Intro / Scene Crossfade Black Veil */
    if (ppu->fade_level > 0) {
        uint8_t a = (uint8_t)((ppu->fade_level >= 15u) ? 255u : (ppu->fade_level * 17u));
        fill_rect_alpha(0, 0, w, h, 0xFF06050Cu, a);
    }

    /* Optional Toggleable CRT Scanlines (F2) */
    if (g_scanlines) {
        for (int y = 1; y < h; y += 2) {
            uint32_t *row = &g_fb[y * FB_MAX_W];
            for (int x = 0; x < w; x++) {
                uint32_t c = row[x];
                uint32_t r = ((c >> 16) & 0xFFu) * 3u >> 2;
                uint32_t g = ((c >> 8)  & 0xFFu) * 3u >> 2;
                uint32_t b = (c         & 0xFFu) * 3u >> 2;
                row[x] = 0xFF000000u | (r << 16) | (g << 8) | b;
            }
        }
    }
}

/* ============================================================================
 * 7. KEYBOARD + GAMEPAD INPUT ADAPTER -> 12-BIT RETRO PAD BITMASK
 * ============================================================================ */
static uint16_t poll_pad_bits(SDL_GameController *pad, const HearthState *st, bool in_splash) {
    static uint16_t esc_latched_bit = 0u;
    static bool esc_prev = false;
    const Uint8 *k = SDL_GetKeyboardState(NULL);
    uint16_t b = 0;

    if (k[SDL_SCANCODE_W] || k[SDL_SCANCODE_UP])    b |= PAD_UP;
    if (k[SDL_SCANCODE_S] || k[SDL_SCANCODE_DOWN])  b |= PAD_DOWN;
    if (k[SDL_SCANCODE_A] || k[SDL_SCANCODE_LEFT])  b |= PAD_LEFT;
    if (k[SDL_SCANCODE_D] || k[SDL_SCANCODE_RIGHT]) b |= PAD_RIGHT;
    if (k[SDL_SCANCODE_Z] || k[SDL_SCANCODE_SPACE] || k[SDL_SCANCODE_RETURN] || k[SDL_SCANCODE_J]) b |= PAD_A;
    if (k[SDL_SCANCODE_X] || k[SDL_SCANCODE_LSHIFT] || k[SDL_SCANCODE_RSHIFT] || k[SDL_SCANCODE_K]) b |= PAD_B;
    /* Dedicated Adventure Menu keys: Tab, I, C, P */
    if (k[SDL_SCANCODE_TAB] || k[SDL_SCANCODE_I] || k[SDL_SCANCODE_C] || k[SDL_SCANCODE_P]) b |= PAD_X;
    if (k[SDL_SCANCODE_V] || k[SDL_SCANCODE_Y]) b |= PAD_Y;
    if (k[SDL_SCANCODE_Q] || k[SDL_SCANCODE_LEFTBRACKET])  b |= PAD_L;
    if (k[SDL_SCANCODE_E] || k[SDL_SCANCODE_RIGHTBRACKET]) b |= PAD_R;
    /* Dedicated World Atlas / Map key: M */
    if (k[SDL_SCANCODE_M]) b |= PAD_START;
    if (k[SDL_SCANCODE_BACKSPACE]) b |= PAD_SELECT;

    /* Context-smart latched Esc:
     *   - Splash / Intro Cinema -> PAD_START (skips immediately)
     *   - Free Exploration      -> PAD_X     (opens Adventure Menu)
     *   - Submenus / Modals     -> PAD_B     (Back / Cancel / Close)
     * Latched on key-down so holding Esc across a mode transition never double-fires. */
    {
        bool esc_now = (k[SDL_SCANCODE_ESCAPE] != 0);
        if (!esc_now) {
            esc_latched_bit = 0u;
        } else if (!esc_prev) {
            if (in_splash || st->mode == MODE_INTRO) {
                esc_latched_bit = PAD_START;
            } else if (st->mode == MODE_EXPLORE && !st->dialogue.active && !st->atlas_open) {
                esc_latched_bit = PAD_X;
            } else {
                esc_latched_bit = PAD_B;
            }
        }
        esc_prev = esc_now;
        b |= esc_latched_bit;
    }

    if (pad && SDL_GameControllerGetAttached(pad)) {
        if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_DPAD_UP))    b |= PAD_UP;
        if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_DPAD_DOWN))  b |= PAD_DOWN;
        if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_DPAD_LEFT))  b |= PAD_LEFT;
        if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) b |= PAD_RIGHT;
        int16_t lx = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTX);
        int16_t ly = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTY);
        if (ly < -12000) b |= PAD_UP;
        if (ly >  12000) b |= PAD_DOWN;
        if (lx < -12000) b |= PAD_LEFT;
        if (lx >  12000) b |= PAD_RIGHT;
        if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_A)) b |= PAD_A;
        if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_B)) b |= PAD_B;
        if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_X)) b |= PAD_X;
        if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_Y)) b |= PAD_Y;
        if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_LEFTSHOULDER))  b |= PAD_L;
        if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER)) b |= PAD_R;
        if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_START)) b |= PAD_START;
        if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_BACK))  b |= PAD_SELECT;
    }

    return b;
}

/* ============================================================================
 * 8. MAIN ENTRY POINT (60Hz FIXED TIMESTEP LOOP)
 * ============================================================================ */
int main(int argc, char **argv) {
    (void)argc;
    (void)argv;

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) != 0) {
        fprintf(stderr, "SDL_Init error: %s\n", SDL_GetError());
        return 1;
    }

    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0"); /* Crisp nearest-neighbor pixels */

    SDL_Window *win = SDL_CreateWindow(
        "Project Hearth - Native C99 16-Bit JRPG Engine",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        960, 672,
        SDL_WINDOW_RESIZABLE | SDL_WINDOW_SHOWN
    );
    if (!win) {
        fprintf(stderr, "SDL_CreateWindow error: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }

    SDL_Renderer *ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!ren) {
        ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
    }
    if (!ren) {
        fprintf(stderr, "SDL_CreateRenderer error: %s\n", SDL_GetError());
        SDL_DestroyWindow(win);
        SDL_Quit();
        return 1;
    }

    SDL_Texture *tex = SDL_CreateTexture(
        ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, FB_MAX_W, FB_MAX_H
    );

    /* Initialize palettes, wavetables, save slots, and BGM state BEFORE starting the SDL2 audio thread! */
    init_palettes();
    bgm_init();
    hearth_init(&g_state);
    sdl_save_load_all(&g_state);
    g_bgm_paused = true; /* Hold Title Overture until boot splash finishes! */

    /* Open Retro 16-Bit PCM Audio Device */
    SDL_AudioSpec want;
    memset(&want, 0, sizeof(want));
    want.freq     = SYNTH_SAMPLE_RATE;
    want.format   = AUDIO_S16SYS;
    want.channels = 1;
    want.samples  = 1024;
    want.callback = synth_audio_callback;
    g_audio_dev = SDL_OpenAudioDevice(NULL, 0, &want, NULL, 0);
    if (g_audio_dev != 0) {
        SDL_PauseAudioDevice(g_audio_dev, 0);
    }

    /* Detect first connected gamepad */
    SDL_GameController *pad = NULL;
    for (int i = 0; i < SDL_NumJoysticks(); i++) {
        if (SDL_IsGameController(i)) {
            pad = SDL_GameControllerOpen(i);
            if (pad) break;
        }
    }

    printf("Project Hearth (Native C99/SDL2) — Core RAM Footprint: %lu bytes\n",
           (unsigned long)sizeof(HearthState));
    printf("Controls: WASD/Arrows Move | Space/Z Act/Timed Hit | Shift Dash | M World Atlas | Q/E Hot-Swap Familiar\n");
    printf("Hotkeys:  F1 PPU (320x224/256x224) | F2 CRT Scanlines | F3 Shrine Boss | F4 Intro | F5 Heal | F7 Mute | F11 Fullscreen\n");

    const uint64_t freq = SDL_GetPerformanceFrequency();
    const uint64_t step_ticks = (freq >= 60u) ? (freq / 60u) : 1u;
    uint64_t prev_ticks = SDL_GetPerformanceCounter();
    uint64_t acc_ticks  = 0;

    bool running = true;
    int splash_frame = 0;
    uint16_t splash_prev_pad = 0;
    const HearthPpuPacket *ppu = hearth_step_60hz(&g_state, 0);

    while (running) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) {
                running = false;
            } else if (ev.type == SDL_CONTROLLERDEVICEADDED && !pad) {
                if (SDL_IsGameController(ev.cdevice.which)) {
                    pad = SDL_GameControllerOpen(ev.cdevice.which);
                }
            } else if (ev.type == SDL_CONTROLLERDEVICEREMOVED && pad) {
                if (ev.cdevice.which == SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pad))) {
                    SDL_GameControllerClose(pad);
                    pad = NULL;
                }
            } else if (ev.type == SDL_KEYDOWN && !ev.key.repeat) {
                switch (ev.key.keysym.sym) {
                    case SDLK_F1:
                        hearth_toggle_ppu_mode(&g_state);
                        break;
                    case SDLK_F2:
                        g_scanlines = !g_scanlines;
                        break;
                    case SDLK_F3:
                        hearth_start_battle(&g_state, ENCOUNTER_SHRINE_BOSS, BIOME_SHRINE, -1);
                        break;
                    case SDLK_F4:
                        hearth_start_intro(&g_state);
                        break;
                    case SDLK_F5:
                        hearth_heal_party(&g_state);
                        hearth_respawn_enemies(&g_state);
                        break;
                    case SDLK_F6:
                        g_state.tuning.show_hitboxes = !g_state.tuning.show_hitboxes;
                        break;
                    case SDLK_F7:
                        g_muted = !g_muted;
                        break;
                    case SDLK_F11:
                        g_fullscreen = !g_fullscreen;
                        SDL_SetWindowFullscreen(win, g_fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
                        break;
                    default:
                        break;
                }
            }
        }

        uint64_t now = SDL_GetPerformanceCounter();
        uint64_t delta = now - prev_ticks;
        prev_ticks = now;
        if (delta > freq / 10u) delta = freq / 10u; /* Clamp spiral of death */
        acc_ticks += delta;

        int steps = 0;
        while (acc_ticks >= step_ticks && steps < 4) {
            uint16_t bits = poll_pad_bits(pad, &g_state, splash_frame < SDL_SPLASH_TOTAL_FRAMES);
            if (splash_frame < SDL_SPLASH_TOTAL_FRAMES) {
                /* Stately musical boot chimes timed with each splash card reveal */
                if (splash_frame == 20) synth_play_splash_chime(0);
                else if (splash_frame == 30) synth_play_splash_chime(1);
                else if (splash_frame == 40) synth_play_splash_chime(2);
                else if (splash_frame == 52) synth_play_splash_chime(3);
                else if (splash_frame == SDL_SPLASH_CARD_FRAMES + 20) synth_play_splash_chime(4);
                else if (splash_frame == SDL_SPLASH_CARD_FRAMES + 34) synth_play_splash_chime(5);
                else if (splash_frame == SDL_SPLASH_CARD_FRAMES + 48) synth_play_splash_chime(6);

                if (splash_frame >= 18 && ((bits & (uint16_t)(~splash_prev_pad)) & (PAD_A | PAD_B | PAD_START))) {
                    splash_frame = SDL_SPLASH_TOTAL_FRAMES;
                } else {
                    splash_frame++;
                }
                splash_prev_pad = bits;
                if (splash_frame >= SDL_SPLASH_TOTAL_FRAMES) {
                    hearth_reset_title_intro(&g_state);
                    g_state.prev_pad = bits;
                    g_bgm_paused = (g_state.mode == MODE_TITLE &&
                                    g_state.title_intro_tick < HEARTH_TITLE_INTRO_DONE);
                    bgm_set_track(ppu->bgm_id);
                }
            } else {
                ppu = hearth_step_60hz(&g_state, bits);
                if (g_state.save_req_kind != SAVE_REQ_NONE) {
                    sdl_service_save_req(&g_state);
                    ppu = &g_state.ppu;
                }
                for (uint8_t i = 0; i < ppu->sfx_count; i++) {
                    synth_play_sfx(ppu->sfx_queue[i]);
                }
                g_bgm_paused = (g_state.mode == MODE_TITLE &&
                                g_state.title_intro_tick < HEARTH_TITLE_INTRO_DONE);
                bgm_set_track(ppu->bgm_id);
            }
            acc_ticks -= step_ticks;
            steps++;
        }

        if (splash_frame < SDL_SPLASH_TOTAL_FRAMES) {
            g_ppu_w = ppu->width;
            g_ppu_h = ppu->height;
            render_sdl_boot_splash(splash_frame);
        } else {
            render_frame(&g_state, ppu);
        }

        SDL_UpdateTexture(tex, NULL, g_fb, FB_MAX_W * (int)sizeof(uint32_t));
        SDL_SetRenderDrawColor(ren, 12, 10, 18, 255);
        SDL_RenderClear(ren);

        /* Preserve exact aspect ratio inside window */
        int win_w = 0, win_h = 0;
        SDL_GetRendererOutputSize(ren, &win_w, &win_h);
        int pw = (ppu->width  > 0) ? (int)ppu->width  : 320;
        int ph = (ppu->height > 0) ? (int)ppu->height : 224;
        SDL_Rect src = { 0, 0, pw, ph };

        int scale_x = win_w / pw;
        int scale_y = win_h / ph;
        int int_scale = (scale_x < scale_y) ? scale_x : scale_y;
        SDL_Rect dst;
        if (int_scale >= 1) {
            dst.w = pw * int_scale;
            dst.h = ph * int_scale;
        } else {
            dst.w = win_w;
            dst.h = win_h;
        }
        dst.x = (win_w - dst.w) / 2;
        dst.y = (win_h - dst.h) / 2;

        SDL_RenderCopy(ren, tex, &src, &dst);
        SDL_RenderPresent(ren);
        SDL_Delay(1);
    }

    if (pad) SDL_GameControllerClose(pad);
    if (g_audio_dev != 0) SDL_CloseAudioDevice(g_audio_dev);
    SDL_DestroyTexture(tex);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}
