/* ============================================================================
 * hearth_core.c — Project Hearth 60Hz Fixed-Point 16-Bit Simulation Core
 *
 * Strictly portable ANSI C89 / C99 (-std=c89 -pedantic AND -std=c99 -pedantic).
 * Zero floating-point math, zero malloc, zero OS/graphics headers.
 * Compiles cleanly for Linux/Windows/macOS (GCC/MinGW/Clang),
 * Sega Genesis (SGDK / m68k-gcc), and Super Nintendo (PVSnesLib / 816-tcc).
 * ============================================================================ */

#include "hearth_core.h"

/* Choice Action IDs */
enum {
    ACT_CLOSE         = 0,
    ACT_TAKE_COURAGE  = 1,
    ACT_GIVE_COURAGE  = 2,
    ACT_REPLAY_INTRO  = 3,
    ACT_JUMP_BOSS     = 4,
    ACT_OPEN_SHOP_0   = 5,
    ACT_OPEN_SHOP_1   = 6,
    ACT_MEND_CAPTAIN  = 7,
    ACT_START_FISHING = 8,
    ACT_OPEN_SHOP_2   = 9,
    ACT_REST_BED      = 10,
    ACT_OPEN_SHOP_3        = 11,
    ACT_OPEN_SHOP_4        = 12,
    ACT_REPLAY_CG_STATION  = 13,
    ACT_REPLAY_CG_GRAVEYARD = 14,
    ACT_REPLAY_CG_SILVERFALL = 15,
    ACT_REPLAY_CG_SWAMP    = 16,
    ACT_OPEN_SAVE_MENU     = 17
};

/* Forward declarations */
static void build_ppu_packet(HearthState *st);
static void request_zone_warp(HearthState *st, uint8_t dst_zone, uint16_t tx, uint16_t ty);

/* On SNES (65816), direct static WRAM access avoids 24-bit far-pointer overhead (~6x faster).
 * All other targets dereference the passed HearthState* parameter identically. */
#if defined(HEARTH_TARGET_SNES)
#define HS           (g_hearth)
#define HP           (g_hearth.ppu)
#define OAM_AT(idx)  (g_hearth.ppu.oam[(idx)])
#define ST_UNUSED(s) ((void)(s))
#else
#define HS           (*st)
#define HP           (st->ppu)
#define OAM_AT(idx)  (p->oam[(idx)])
#define ST_UNUSED(s) ((void)0)
#endif

/* ============================================================================
 * INTERNAL INTEGER & TOROIDAL GLOBE MATH HELPERS
 * ============================================================================ */
#define GLOBE_PX_W  8192
#define GLOBE_PX_H  6144
#define GLOBE_FP_W  ((fp16_t)2097152L)
#define GLOBE_FP_H  ((fp16_t)1572864L)

static int16_t iclamp16(int16_t v, int16_t lo, int16_t hi) {
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

static uint16_t map_row_offset(uint16_t ty, uint8_t mw) {
    (void)mw;
    return (uint16_t)((ty << 5) + (ty << 3) + (ty << 2));
}

#define WRAP_GLOBE_PX_X(x) ((int16_t)((uint16_t)(x) & 8191u))
#define WRAP_DELTA_X(d)    ((int16_t)((((uint16_t)(d) + 4096u) & 8191u) - 4096u))
#define WRAP_GLOBE_FP_X(f) ((fp16_t)((uint32_t)(f) & (uint32_t)(GLOBE_FP_W - 1)))

static int16_t wrap_globe_px_y(int16_t y) {
    if (y < 0) {
        y = (int16_t)(y + GLOBE_PX_H);
        if (y < 0) y = (int16_t)(y + GLOBE_PX_H);
    } else if (y >= GLOBE_PX_H) {
        y = (int16_t)(y - GLOBE_PX_H);
        if (y >= GLOBE_PX_H) y = (int16_t)(y - GLOBE_PX_H);
    }
    return y;
}

static fp16_t wrap_globe_fp_y(fp16_t fy) {
    if (fy < 0) fy += GLOBE_FP_H;
    else if (fy >= GLOBE_FP_H) fy -= GLOBE_FP_H;
    return fy;
}

/* GLOBE_FP_H == 1572864 == 0x00180000: a single 16-bit high-word check proves 0 <= fy < GLOBE_FP_H! */
#define FAST_WRAP_GLOBE_FP_Y(fy_) \
    (((uint16_t)((uint32_t)(fy_) >> 16) < 24u) ? (fy_) : wrap_globe_fp_y(fy_))

static int16_t wrap_delta_y(int16_t dy) {
    if (dy > (GLOBE_PX_H >> 1)) dy = (int16_t)(dy - GLOBE_PX_H);
    else if (dy < -(GLOBE_PX_H >> 1)) dy = (int16_t)(dy + GLOBE_PX_H);
    return dy;
}

static int16_t world_dx(const HearthState *st, int16_t a, int16_t b) {
    int16_t d = (int16_t)(a - b);
    ST_UNUSED(st);
    return HS.is_world_map ? WRAP_DELTA_X(d) : d;
}

static int16_t world_dy(const HearthState *st, int16_t a, int16_t b) {
    int16_t d = (int16_t)(a - b);
    ST_UNUSED(st);
    return HS.is_world_map ? wrap_delta_y(d) : d;
}

/* Evertale World Map uses a single unified palette (ZPAL_EVERTALE_WORLD) across all 7 continents
 * so sailing/flying between islands never snaps screen colors mid-travel! */

static uint8_t region_to_bgm(uint8_t reg) {
    if (reg == REGION_DESERT)    return (uint8_t)BGM_DESERT;
    if (reg == REGION_PARADISE)  return (uint8_t)BGM_PARADISE;
    if (reg == REGION_FROSTMERE) return (uint8_t)BGM_FROST;
    if (reg == REGION_CANOPY)    return (uint8_t)BGM_JUNGLE;
    if (reg == REGION_VOLCANO)   return (uint8_t)BGM_VOLCANO;
    if (reg == REGION_AETHERIS)  return (uint8_t)BGM_TECH;
    return (uint8_t)BGM_HEARTLAND;
}

static uint16_t str_len16(const char *s) {
    uint16_t n = 0;
    if (!s) return 0;
    while (s[n] != '\0') n++;
    return n;
}

static int16_t sin_arc(uint16_t num, uint16_t den, int16_t peak) {
    uint16_t idx;
    if (den == 0u || num == 0u || num >= den) return 0;
    if (den == 32u) {
        idx = num;
    } else if (den == 16u) {
        idx = (uint16_t)(num << 1);
    } else if (num < 2048u) {
        idx = (uint16_t)((uint16_t)(num << 5) / den);
    } else {
        idx = (uint16_t)(((uint32_t)num * 32u) / (uint32_t)den);
    }
    if (idx >= 32u) return 0;
    if (peak >= -255 && peak <= 255) {
        return (int16_t)(((int16_t)HEARTH_SIN64[idx] * peak) >> 7);
    }
    return (int16_t)(((int32_t)HEARTH_SIN64[idx] * (int32_t)peak) >> 7);
}

static void push_sfx(HearthState *st, uint8_t sfx) {
    if (sfx == SFX_NONE) return;
    if (st->ppu.sfx_count < HEARTH_MAX_SFX_QUEUE) {
        st->ppu.sfx_queue[st->ppu.sfx_count++] = sfx;
    }
}

static void add_shake(HearthState *st, uint8_t intensity, uint8_t frames) {
    if (intensity > st->shake_intensity) st->shake_intensity = intensity;
    if (frames > st->shake_frames) st->shake_frames = frames;
}

static void set_hitstop(HearthState *st, uint8_t frames) {
    if (frames > st->hitstop_frames) st->hitstop_frames = frames;
}

static void get_ppu_dims(const HearthState *st, uint16_t *w, uint16_t *h, uint8_t *oam_lim) {
    if (st->tuning.ppu_mode == PPU_SNES_256x224) {
        *w = 256; *h = 224; *oam_lim = 64;
    } else {
        *w = 320; *h = 224; *oam_lim = 64;
    }
}

static void copy_str_safe(char *dst, uint16_t dst_cap, const char *src) {
    uint16_t i = 0;
    if (dst_cap == 0) return;
    if (src) {
        while ((uint16_t)(i + 1) < dst_cap && src[i] != '\0') {
            dst[i] = src[i];
            i++;
        }
    }
    dst[i] = '\0';
}

/* Format signed integer into tiny buffer without <stdio.h> */
static void fmt_int_text(char *buf, uint16_t cap, const char *prefix, int16_t val, const char *suffix) {
    char digits[12];
    int dlen = 0;
    int32_t v = val;
    bool neg = false;
    uint16_t pos = 0;

    if (v < 0) { neg = true; v = -v; }
    if (v == 0) {
        digits[dlen++] = '0';
    } else {
        while (v > 0 && dlen < 10) {
            digits[dlen++] = (char)('0' + (v % 10));
            v /= 10;
        }
    }
    if (prefix) {
        while (*prefix && pos + 1 < cap) buf[pos++] = *prefix++;
    }
    if (neg && pos + 1 < cap) buf[pos++] = '-';
    while (dlen > 0 && pos + 1 < cap) buf[pos++] = digits[--dlen];
    if (suffix) {
        while (*suffix && pos + 1 < cap) buf[pos++] = *suffix++;
    }
    buf[pos] = '\0';
}

/* ============================================================================
 * PARTICLE & FLOATING TEXT POOLS
 * ============================================================================ */
static void spawn_particle(
    HearthState *st, uint8_t kind, int16_t x, int16_t y,
    fp16_t vx, fp16_t vy, uint8_t life, uint8_t size,
    uint8_t pal_idx, uint8_t col_idx, bool screen_space
) {
    int i;
#if defined(HEARTH_TARGET_SNES)
    /* SNES hardware OAM only renders spark/ember bursts (kind 3/4, size >= 3) capped at 8 active
     * so 65816 particle physics never steals VBlank headroom during 60fps battles! */
    if ((kind != 3u && kind != 4u) || size < 3u) return;
    if (HS.active_particles >= 8u) return;
    ST_UNUSED(st);
    for (i = 0; i < 8; i++) {
        HearthParticle *p = &HS.particles[i];
        if (!p->active) {
            p->active = true;
            p->kind = kind;
            p->fx = TO_FP(x);
            p->fy = TO_FP(y);
            p->vx = vx;
            p->vy = vy;
            p->life = life;
            p->max_life = life;
            p->size = size;
            p->pal_idx = pal_idx;
            p->col_idx = col_idx;
            p->screen_space = screen_space;
            HS.active_particles++;
            return;
        }
    }
#else
    for (i = 0; i < HEARTH_MAX_PARTICLES; i++) {
        HearthParticle *p = &st->particles[i];
        if (!p->active) {
            p->active = true;
            p->kind = kind;
            p->fx = TO_FP(x);
            p->fy = TO_FP(y);
            p->vx = vx;
            p->vy = vy;
            p->life = life;
            p->max_life = life;
            p->size = size;
            p->pal_idx = pal_idx;
            p->col_idx = col_idx;
            p->screen_space = screen_space;
            st->active_particles++;
            return;
        }
    }
#endif
}

static void spawn_burst(
    HearthState *st, uint8_t kind, int16_t x, int16_t y,
    int count, uint8_t pal_idx, uint8_t col_idx, bool screen_space
) {
    int i;
    int max_cnt = count;
#if defined(HEARTH_TARGET_SNES)
    /* SNES hardware OAM only renders spark/ember bursts (kind 3/4), capped to 5 per burst for 60fps! */
    if (kind != 3u && kind != 4u) return;
    if (max_cnt > 5) max_cnt = 5;
#endif
    for (i = 0; i < max_cnt; i++) {
        fp16_t vx = hearth_prng_range(&st->prng, -340, 340);
        fp16_t vy = (kind == 5)
            ? hearth_prng_range(&st->prng, -240, -60)
            : hearth_prng_range(&st->prng, -360, 140);
        uint8_t life = (uint8_t)hearth_prng_range(&st->prng, 14, 24);
        uint8_t size = (kind == 3 || kind == 4) ? 3 : 2;
        spawn_particle(st, kind,
            (int16_t)(x + hearth_prng_range(&st->prng, -4, 4)),
            (int16_t)(y + hearth_prng_range(&st->prng, -4, 4)),
            vx, vy, life, size, pal_idx, col_idx, screen_space);
    }
}

static void spawn_ftext(
    HearthState *st, int16_t x, int16_t y, const char *text,
    uint8_t pal_idx, uint8_t col_idx, bool world_space
) {
#if defined(HEARTH_TARGET_SNES)
    (void)st; (void)x; (void)y; (void)text;
    (void)pal_idx; (void)col_idx; (void)world_space;
#else
    int i;
    for (i = 0; i < HEARTH_MAX_FTEXT; i++) {
        HearthFloatText *ft = &st->ftexts[i];
        if (!ft->active) {
            ft->active = true;
            ft->x = x;
            ft->y = y;
            ft->vy_fp = -260;
            copy_str_safe(ft->text, (uint16_t)sizeof(ft->text), text);
            ft->pal_idx = pal_idx;
            ft->col_idx = col_idx;
            ft->life = 44;
            ft->world_space = world_space;
            st->active_ftexts++;
            return;
        }
    }
#endif
}

static void step_fx_pools(HearthState *st) {
    int i;
    uint8_t rem;
    ST_UNUSED(st);
    if (HS.active_particles > 0) {
#if defined(HEARTH_TARGET_SNES)
        rem = HS.active_particles;
        for (i = 0; i < 8 && rem > 0; i++) {
            if (!HS.particles[i].active) continue;
            rem--;
            if (HS.particles[i].life <= 1u) {
                HS.particles[i].active = false;
                if (HS.active_particles > 0u) HS.active_particles--;
                continue;
            }
            HS.particles[i].life--;
            HS.particles[i].fx += HS.particles[i].vx;
            HS.particles[i].fy += HS.particles[i].vy;
            if (HS.particles[i].kind == 4u) {
                HS.particles[i].vy += 24;
            } else {
                HS.particles[i].vx -= (HS.particles[i].vx >> 4);
                HS.particles[i].vy -= (HS.particles[i].vy >> 4);
            }
        }
#else
        HearthParticle *p = HS.particles;
        rem = HS.active_particles;
        for (i = 0; i < HEARTH_MAX_PARTICLES && rem > 0; i++, p++) {
            if (!p->active) continue;
            rem--;
            if (p->life <= 1) {
                p->active = false;
                if (HS.active_particles > 0) HS.active_particles--;
                continue;
            }
            p->life--;
            p->fx += p->vx;
            p->fy += p->vy;
            if (p->kind == 1 || p->kind == 4) {
                p->vy += 22;
            } else if (p->kind == 3) {
                p->vx -= (p->vx >> 4) + (p->vx >> 6);
                p->vy -= (p->vy >> 4) + (p->vy >> 6);
            }
        }
#endif
    }
#if !defined(HEARTH_TARGET_SNES)
    if (st->active_ftexts > 0) {
        HearthFloatText *ft = st->ftexts;
        rem = st->active_ftexts;
        for (i = 0; i < HEARTH_MAX_FTEXT && rem > 0; i++, ft++) {
            if (!ft->active) continue;
            rem--;
            if (ft->life <= 1) {
                ft->active = false;
                if (st->active_ftexts > 0) st->active_ftexts--;
                continue;
            }
            ft->life--;
            ft->y = (int16_t)(ft->y + FROM_FP(ft->vy_fp));
            ft->vy_fp = (int16_t)(ft->vy_fp - (ft->vy_fp >> 4) - (ft->vy_fp >> 5));
        }
    }
#endif
}

/* ============================================================================
 * INITIALIZATION, PARTY & 5-ZONE WORLD BUILDERS
 * ============================================================================ */
void hearth_default_tuning(HearthTuning *t) {
    t->ppu_mode           = PPU_GENESIS_320x224;
    t->walk_speed_fp      = 384; /* 1.50 px/frame */
    t->dash_speed_fp      = 614; /* 2.40 px/frame */
    t->accel_fp           = 128;
    t->follow_dist_px     = 22;
    t->hitstop_normal_f   = 4;
    t->hitstop_crit_f     = 8;
    t->hitstop_parry_f    = 6;
    t->timed_hit_window_f = 15;
    t->parry_window_f     = 16;
    t->show_hitboxes      = false;
}

static const HearthPartyMember HEARTH_DEFAULT_PARTY[HEARTH_MAX_PARTY] = {
    { 0, "Rowan",      "Hearth Wand",  "Ember Lance",  "Mending Dew",
      SPR_HERO,             90,  90, 36, 36, 17,  9,
      LOCK_SWORD, MANIM_WAND_SLASH,    BVFX_STAFF_ARC,
      LOCK_SUN,   6, false, false, MANIM_STAR_VOLLEY,   BVFX_FLAME_WHEEL,
      LOCK_NONE,  7, true,  false, MANIM_HEAL_BLOOM,    BVFX_HEAL_BLOOM },
    { 1, "Bramblekit", "Acorn Rush",   "Solar Slam",   "Briar Spin",
      SPR_FAMILIAR_BRAMBLE, 102, 102, 28, 28, 20, 11,
      LOCK_SWORD, MANIM_SPIN_DASH,     BVFX_ACORN_SPIN,
      LOCK_SUN,   6, false, false, MANIM_METEOR_LEAP,   BVFX_SOLAR_METEOR,
      LOCK_SWORD, 5, false, true,  MANIM_CYCLONE_SWEEP, BVFX_ACORN_SPIN },
    { 2, "Lumina",     "Starlight",    "Prism Nova",   "Lumen Ray",
      SPR_FAMILIAR_LUMINA,  78,  78, 44, 44, 19,  8,
      LOCK_STAR,  MANIM_STAR_VOLLEY,   BVFX_STAR_BOLT,
      LOCK_STAR,  9, false, true,  MANIM_BEAM_NOVA,     BVFX_PRISM_NOVA,
      LOCK_SUN,   6, false, false, MANIM_BEAM_NOVA,     BVFX_LASER_BEAM },
    { 3, "Emberfox",   "Flame Pounce", "Pyro Wheel",   "Foxfire",
      SPR_EMBERFOX,         92,  92, 34, 34, 22,  9,
      LOCK_SWORD, MANIM_POUNCE_FLURRY, BVFX_FLAME_WHEEL,
      LOCK_SUN,   6, false, false, MANIM_METEOR_LEAP,   BVFX_FLAME_WHEEL,
      LOCK_STAR,  7, false, true,  MANIM_STAR_VOLLEY,   BVFX_SOLAR_METEOR },
    { 4, "Cogling",    "Piston Jab",   "Arc Cannon",   "Gyro Barrage",
      SPR_FAUNA_ROBOT,      112, 112, 30, 30, 21, 14,
      LOCK_SWORD, MANIM_POUNCE_FLURRY, BVFX_STAFF_ARC,
      LOCK_STAR,  7, false, false, MANIM_BEAM_NOVA,     BVFX_LASER_BEAM,
      LOCK_SUN,   8, false, true,  MANIM_CYCLONE_SWEEP, BVFX_SOLAR_METEOR },
    { 5, "Frostpin",   "Belly Slide",  "Glacier Drop", "Frost Mist",
      SPR_FAUNA_PENGUIN,    96,  96, 36, 36, 18, 12,
      LOCK_SWORD, MANIM_SPIN_DASH,     BVFX_FROST_SHARD,
      LOCK_STAR,  6, false, true,  MANIM_METEOR_LEAP,   BVFX_FROST_SHARD,
      LOCK_NONE,  7, true,  false, MANIM_HEAL_BLOOM,    BVFX_HEAL_BLOOM }
};

static void init_party(HearthState *st) {
    uint8_t i;
    for (i = 0u; i < 3u; i++) {
        st->party[i] = HEARTH_DEFAULT_PARTY[i];
    }
    st->party_count = 3u;
    st->active_slot = 1u;
    st->hero_level = 1u;
    st->hero_exp = 0u;
    st->exp_to_next = 60u;
    st->tamed_count = 0u;
    st->spirit_gauge = 0u;
    st->guilders = 45u;
    st->potions = 3u;
    st->star_drops = 1u;
    st->snacks = 0u;
    st->babanas = 0u;
    st->lure_tier = 0u;
    st->eq_wand = 0u;
    st->eq_cloak = 0u;
    st->eq_charm = 0u;
    st->eq_wand_mask = 1u;
    st->eq_cloak_mask = 1u;
    st->eq_charm_mask = 1u;
    st->eq_applied_atk = 0;
    st->eq_applied_def = 0;
    st->eq_applied_hp = 0;
    st->eq_applied_mp = 0;
    st->spells_unlocked_mask = 0u;
    st->heart_locket_mask = 0u;
    st->bestiary_caught_mask = 0u;
}

static void unlock_explore_familiars(HearthState *st) {
    uint8_t i;
    for (i = 0u; i < HEARTH_MAX_PARTY; i++) {
        st->party[i] = HEARTH_DEFAULT_PARTY[i];
        st->party[i].max_hp = (int16_t)(st->party[i].max_hp + 16);
        st->party[i].hp = st->party[i].max_hp;
        st->party[i].max_mp = (int16_t)(st->party[i].max_mp + 6);
        st->party[i].mp = st->party[i].max_mp;
        st->party[i].atk = (int16_t)(st->party[i].atk + 4);
        st->party[i].def = (int16_t)(st->party[i].def + 2);
    }
    st->party_count = HEARTH_MAX_PARTY;
    st->active_slot = 1u;
    st->hero_level = 8u;
    st->hero_exp = 0u;
    st->exp_to_next = 220u;
    st->tamed_count = 0u;
    if (st->potions < 5u) st->potions = 5u;
    if (st->snacks < 2u) st->snacks = 2u;
    if (st->guilders < 180u) st->guilders = 180u;
    st->eq_wand_mask = 0x07u;
    st->eq_cloak_mask = 0x07u;
    st->eq_charm_mask = 0x07u;
    st->eq_wand = 1u;
    st->eq_cloak = 1u;
    st->eq_charm = 1u;
    st->eq_applied_atk = 0;
    st->eq_applied_def = 0;
    st->eq_applied_hp = 0;
    st->eq_applied_mp = 0;
    hearth_apply_rowan_equip(st);
    st->spells_unlocked_mask = 0xFFu;
    st->bestiary_caught_mask |= 0x07u; /* Starter Bramblekit, Lumina & Emberfox */
}

static void snap_cam_to_hero(HearthState *st) {
    uint16_t w, h;
    uint8_t lim;
    int16_t max_x, max_y, tx, ty;
    int16_t mw, mh;
    get_ppu_dims(st, &w, &h, &lim);
    if (st->is_world_map) {
        tx = WRAP_GLOBE_PX_X((int16_t)(FP_PX(st->hero_fx) - (int16_t)(w >> 1)));
        ty = wrap_globe_px_y((int16_t)(FP_PX(st->hero_fy) - (int16_t)(h >> 1)));
        st->cam_fx = TO_FP(tx);
        st->cam_fy = TO_FP(ty);
        return;
    }
    mw = (int16_t)(st->map_w ? st->map_w : (uint8_t)HEARTH_MAP_W);
    mh = (int16_t)(st->map_h ? st->map_h : (uint8_t)HEARTH_MAP_H);
    max_x = (int16_t)(mw * HEARTH_TILE_SIZE - (int)w);
    max_y = (int16_t)(mh * HEARTH_TILE_SIZE - (int)h);
    tx = iclamp16((int16_t)(FP_PX(st->hero_fx) - (int16_t)(w >> 1)), 0, max_x);
    ty = iclamp16((int16_t)(FP_PX(st->hero_fy) - (int16_t)(h >> 1)), 0, max_y);
    st->cam_fx = TO_FP(tx);
    st->cam_fy = TO_FP(ty);
}

static void reset_trail_to_hero(HearthState *st) {
    int i;
    fp16_t px = st->hero_fx - TO_FP(16);
    fp16_t py = st->hero_fy - TO_FP(2);
    if (st->is_world_map) {
        px = WRAP_GLOBE_FP_X(px);
        py = wrap_globe_fp_y(py);
    }
    for (i = 0; i < HEARTH_TRAIL_LEN; i++) {
        st->trail_x[i] = px;
        st->trail_y[i] = py;
    }
    st->trail_head = 0;
    st->pip_fx = px;
    st->pip_fy = py;
    st->pip_dir = DIR_RIGHT;
    st->pip_hop_z_fp = 0;
    st->pip_hop_vz_fp = 0;
    st->pip_squash_frames = 0;
    st->pip_idle_hop_cd = 65;
}

static void set_field_enemy(
    HearthFieldEnemy *e, const char *name, uint8_t sprite_id, uint8_t preset,
    uint8_t biome, bool is_boss, int16_t tx, int16_t ty, uint8_t dir, uint8_t timer
) {
    fp16_t fx = TO_FP(tx * 16 + 8);
    fp16_t fy = TO_FP(ty * 16 + 8);
    e->name = name;
    e->sprite_id = sprite_id;
    e->preset = preset;
    e->biome = biome;
    e->is_boss = is_boss;
    e->is_aquatic = false;
    e->alive = true;
    e->home_fx = fx;
    e->home_fy = fy;
    e->fx = fx;
    e->fy = fy;
    e->vx = 0;
    e->vy = 0;
    e->dir = dir;
    e->alerted = false;
    e->alert_frames = 0;
    e->patrol_timer = timer;
    e->anim_frame = 0;
}

static void set_aquatic_enemy(
    HearthFieldEnemy *e, const char *name, uint8_t sprite_id, uint8_t preset,
    bool is_boss, int16_t tx, int16_t ty, uint8_t dir, uint8_t timer
) {
    set_field_enemy(e, name, sprite_id, preset, (uint8_t)BIOME_SEA, is_boss, tx, ty, dir, timer);
    e->is_aquatic = true;
}

static void set_npc(
    HearthNpc *n, uint8_t id, const char *name, uint8_t sprite_id,
    int16_t tx, int16_t ty, uint8_t dir, uint8_t aura
) {
    n->id = id;
    n->active = true;
    n->name = name;
    n->sprite_id = sprite_id;
    n->fx = TO_FP(tx * 16 + 8);
    n->fy = TO_FP(ty * 16 + 8);
    n->dir = dir;
    n->aura = aura;
    n->emote = 0;
    n->emote_frames = 0;
}

static void set_portal_rect(
    HearthPortal *pt, uint8_t tx, uint8_t ty, uint8_t tw, uint8_t th, uint8_t dst_zone,
    uint16_t dst_tx, uint16_t dst_ty, uint8_t req_stage, const char *label
) {
    pt->active = true;
    pt->tx = tx;
    pt->ty = ty;
    pt->tw = (tw > 0u) ? tw : 1u;
    pt->th = (th > 0u) ? th : 1u;
    pt->dst_zone = dst_zone;
    pt->dst_tx = dst_tx;
    pt->dst_ty = dst_ty;
    pt->req_stage = req_stage;
    pt->label = label;
}

static void set_portal(
    HearthPortal *pt, uint8_t tx, uint8_t ty, uint8_t dst_zone,
    uint16_t dst_tx, uint16_t dst_ty, uint8_t req_stage, const char *label
) {
    set_portal_rect(pt, tx, ty, 1u, 1u, dst_zone, dst_tx, dst_ty, req_stage, label);
}

static uint8_t tod_to_mountain_pal(uint8_t tod) {
    if (tod == TOD_MORNING) return (uint8_t)ZPAL_AUTUMN_MORNING;
    if (tod == TOD_DUSK)    return (uint8_t)ZPAL_AUTUMN_DUSK;
    if (tod == TOD_NIGHT)   return (uint8_t)ZPAL_AUTUMN_NIGHT;
    return (uint8_t)ZPAL_ALDERBROOK;
}

static bool tod_phase_is_dark(uint16_t tod_phase) {
    uint16_t tp = (uint16_t)(tod_phase & 1023u);
    return (tp >= 640u && tp <= 960u);
}

static void set_tod_phase_quarter(HearthState *st, uint8_t tod) {
    st->time_of_day = (uint8_t)(tod & 3u);
    st->tod_phase = (uint16_t)((uint16_t)st->time_of_day << 8);
    st->day_subtick = 0u;
}

void hearth_tod_grade_params(uint16_t tod_phase, HearthTodGrade *out) {
    /* Keyframes match ZPAL_AUTUMN_MORNING / ALDERBROOK / DUSK / NIGHT curves:
     *   0: Morning Dawn (Rose-Gold Mist)
     *   1: Afternoon    (100% Pure Daylight Identity)
     *   2: Dusk         (Copper-Amber Golden Sunset)
     *   3: Night        (Moonlit Indigo & Silver) */
    static const uint16_t MUL_R[4] = { 213u, 256u, 188u,  74u };
    static const uint16_t MUL_G[4] = { 205u, 256u, 158u,  84u };
    static const uint16_t MUL_B[4] = { 209u, 256u, 144u, 118u };
    static const uint16_t ADD_R[4] = {  49u,   0u,  59u,  12u };
    static const uint16_t ADD_G[4] = {  37u,   0u,  27u,  18u };
    static const uint16_t ADD_B[4] = {  32u,   0u,  16u,  36u };
    uint16_t eff = (uint16_t)(tod_phase & 1023u);
    uint8_t  seg = (uint8_t)((eff >> 8) & 3u);
    uint8_t  nxt = (uint8_t)((seg + 1u) & 3u);
    uint16_t frac = (uint16_t)(eff & 255u);
    uint16_t inv  = (uint16_t)(256u - frac);
    uint16_t a, b;

    if (frac == 0u) {
        out->mr  = MUL_R[seg];
        out->mg  = MUL_G[seg];
        out->mb  = MUL_B[seg];
        out->ar8 = (uint16_t)(ADD_R[seg] << 8);
        out->ag8 = (uint16_t)(ADD_G[seg] << 8);
        out->ab8 = (uint16_t)(ADD_B[seg] << 8);
        return;
    }

    /* 16-bit overflow-safe lerp (avoids 256u*256u == 0 wrap on 16-bit SNES 816-tcc!) */
    a = MUL_R[seg]; b = MUL_R[nxt];
    out->mr = (b >= a) ? (uint16_t)(a + (uint16_t)((((uint16_t)(b - a) * frac) + 128u) >> 8))
                       : (uint16_t)(a - (uint16_t)((((uint16_t)(a - b) * frac) + 128u) >> 8));
    a = MUL_G[seg]; b = MUL_G[nxt];
    out->mg = (b >= a) ? (uint16_t)(a + (uint16_t)((((uint16_t)(b - a) * frac) + 128u) >> 8))
                       : (uint16_t)(a - (uint16_t)((((uint16_t)(a - b) * frac) + 128u) >> 8));
    a = MUL_B[seg]; b = MUL_B[nxt];
    out->mb = (b >= a) ? (uint16_t)(a + (uint16_t)((((uint16_t)(b - a) * frac) + 128u) >> 8))
                       : (uint16_t)(a - (uint16_t)((((uint16_t)(a - b) * frac) + 128u) >> 8));
    out->ar8 = (uint16_t)(ADD_R[seg] * inv + ADD_R[nxt] * frac);
    out->ag8 = (uint16_t)(ADD_G[seg] * inv + ADD_G[nxt] * frac);
    out->ab8 = (uint16_t)(ADD_B[seg] * inv + ADD_B[nxt] * frac);
}

bool hearth_tod_is_emissive_4pal(uint8_t pal_id, uint8_t sub_pal, uint8_t idx) {
    /* Sub-palettes 2 (Arch) & 3 (Accent) indices 13..14 are warm lit windows, lanterns & beacons */
    if ((sub_pal == 2u || sub_pal == 3u) && (idx == 13u || idx == 14u)) return true;
    /* Unified World Map: keep Cinderpeak magma (4..5, 13..15) & Aetheris cyan conduits (8..9) glowing at night */
    if (pal_id == ZPAL_EVERTALE_WORLD && sub_pal == 3u) {
        if ((idx >= 4u && idx <= 5u) || (idx >= 8u && idx <= 9u) || (idx >= 13u && idx <= 15u)) return true;
    }
    /* Cinderpeak Volcano: keep molten magma & glowing vents blazing bright at dusk/night */
    if (pal_id == ZPAL_VOLCANO) {
        if (sub_pal == 0u && (idx == 12u || idx == 13u)) return true;
        if (sub_pal == 3u && ((idx >= 2u && idx <= 5u) || (idx >= 12u && idx <= 15u))) return true;
    }
    /* Aetheris Citadel: keep electric cyan power conduits & beacons glowing at night */
    if (pal_id == ZPAL_TECH) {
        if (sub_pal == 0u && idx == 13u) return true;
        if (sub_pal == 3u && (idx == 4u || idx == 5u)) return true;
    }
    /* Briarmire Swamp & Memorial Hill Graveyard: keep lanterns, runes & spectral wisps glowing */
    if (pal_id == ZPAL_SWAMP || pal_id == ZPAL_GRAVEYARD) {
        if (sub_pal == 3u && (idx >= 12u && idx <= 15u)) return true;
    }
    return false;
}

bool hearth_tod_is_emissive_gen(uint8_t pal_id, uint8_t gen_pal_slot, uint8_t idx) {
    if (gen_pal_slot == 0u) {
        if (idx == 13u) return true; /* Lit windows, lanterns & tech glow */
        if ((pal_id == ZPAL_VOLCANO || pal_id == ZPAL_TECH || pal_id == ZPAL_SWAMP || pal_id == ZPAL_GRAVEYARD) && idx == 15u) return true;
    } else {
        /* PAL3[1] & PAL3[15] double as HUD UI colors; PAL3[14] is warm lantern/emote gold */
        if (idx == 1u || idx == 14u || idx == 15u) return true;
        if (pal_id == ZPAL_VOLCANO && (idx >= 11u && idx <= 13u)) return true;
        if ((pal_id == ZPAL_TECH || pal_id == ZPAL_SWAMP || pal_id == ZPAL_GRAVEYARD) && idx == 13u) return true;
    }
    return false;
}

static void refresh_active_entity_slots(HearthState *st) {
    uint8_t i, n;
    n = 0u;
    for (i = 0u; i < (uint8_t)HEARTH_MAX_NPCS; i++) {
        if (st->npcs[i].active) n = (uint8_t)(i + 1u);
    }
    st->active_npc_slots = n;
    n = 0u;
    for (i = 0u; i < (uint8_t)HEARTH_MAX_FIELD_ENEMIES; i++) {
        if (st->field_enemies[i].alive) n = (uint8_t)(i + 1u);
    }
    st->active_enemy_slots = n;
    n = 0u;
    for (i = 0u; i < (uint8_t)HEARTH_MAX_PORTALS; i++) {
        if (st->portals[i].active) n = (uint8_t)(i + 1u);
    }
    st->active_portal_slots = n;
}

static void clear_zone_entities(HearthState *st) {
    int i;
    for (i = 0; i < HEARTH_MAX_NPCS; i++) st->npcs[i].active = false;
    for (i = 0; i < HEARTH_MAX_FIELD_ENEMIES; i++) st->field_enemies[i].alive = false;
    for (i = 0; i < HEARTH_MAX_PORTALS; i++) st->portals[i].active = false;
    st->active_npc_slots = 0u;
    st->active_enemy_slots = 0u;
    st->active_portal_slots = 0u;
    st->fish_spot.active = false;
    st->chest.active = false;
    st->has_waystone = false;
    st->has_sign = false;
    st->has_windmill = false;
    st->has_locomotive = false;
    st->has_mountain_vista = false;
    st->has_outdoor_tod = false;
    st->zone_is_dark = false;
    st->is_world_map = false;
}

static bool is_mara_asleep_upstairs(const HearthState *st) {
    ST_UNUSED(st);
    return (HS.ch1_step >= 6u && (HS.time_of_day == TOD_NIGHT || HS.story_stage < STORY_EVERTALE_AWAKENED));
}

static void populate_zone_rowan_home(HearthState *st) {
    st->terrain_pal_id = ZPAL_COTTAGE_INTERIOR;
    st->bgm_id = (st->time_of_day == TOD_NIGHT) ? (uint8_t)BGM_CINEMA_LULLABY : (uint8_t)BGM_ALDERBROOK;
    st->zone_is_dark = (st->time_of_day == TOD_NIGHT);
    st->pip_visible = false;

    if (!is_mara_asleep_upstairs(st)) {
        set_npc(&st->npcs[0], 0, "Grandma Mara", SPR_NPC_MARA, 19, 12, DIR_DOWN, AURA_NONE);
        if (st->time_of_day != TOD_NIGHT && st->ch1_step < 6u) {
            set_npc(&st->npcs[1], 1, "Mido", SPR_PET_MILO, 22, 11, DIR_LEFT, AURA_NONE);
        }
    }
    set_portal_rect(&st->portals[0], 20, 20, 2, 1, ZONE_ALDERBROOK,     11, 14, 0, "Step Outside");
    set_portal_rect(&st->portals[2], 29,  8, 1, 2, ZONE_ROWAN_UPSTAIRS, 27, 16, 0, "Go Upstairs");
}

static void populate_zone_rowan_upstairs(HearthState *st) {
    st->terrain_pal_id = ZPAL_COTTAGE_INTERIOR;
    st->bgm_id = (st->time_of_day == TOD_NIGHT) ? (uint8_t)BGM_CINEMA_LULLABY : (uint8_t)BGM_ALDERBROOK;
    st->zone_is_dark = (st->time_of_day == TOD_NIGHT);
    st->pip_visible = false;

    /* At night Grandma Mara sleeps tucked under the quilt in her bed at (15,11)-(15,12),
     * rendered directly via CM_BED_MARA_SLEEP and inspected via prop 36 (no standing NPC beside the bed!). */
    set_portal_rect(&st->portals[0], 28, 16, 1, 2, ZONE_ROWAN_HOME, 28, 9, 0, "Go Downstairs");
}

static void populate_zone_alderbrook(HearthState *st) {
    st->terrain_pal_id = tod_to_mountain_pal(st->time_of_day);
    st->bgm_id = (st->time_of_day == TOD_NIGHT) ? (uint8_t)BGM_CINEMA_LULLABY : (uint8_t)BGM_ALDERBROOK;
    st->zone_is_dark = tod_phase_is_dark(st->tod_phase);
    st->has_mountain_vista = true;
    st->has_outdoor_tod = true;
    st->has_locomotive = true;
    st->loco_tx = 20;
    st->loco_ty = 5;
    st->pip_visible = (st->ch2_step >= 3u || st->flag_has_familiar);
    st->has_waystone = true;
    st->waystone_tx = 16;
    st->waystone_ty = 14;
    st->has_sign = true;
    st->sign_tx = 18;
    st->sign_ty = 14;

    st->fish_spot.active = true;
    st->fish_spot.tx = 22;
    st->fish_spot.ty = 19;
    st->fish_spot.cast_dx = 0;
    st->fish_spot.cast_dy = 2;

    st->chest.active = true;
    st->chest.tx = 5;
    st->chest.ty = 24;
    st->chest.chest_bit = 4;
    st->chest.reward_kind = 0;

    if (st->time_of_day == TOD_NIGHT) {
        if (st->ch1_step == 6u && st->story_stage < STORY_EVERTALE_AWAKENED && st->mido_chase_stage == 0u) {
            set_npc(&st->npcs[0], 0, "Mido", SPR_PET_MILO, 15, 14, DIR_RIGHT, AURA_NONE);
            st->npcs[0].emote = (uint8_t)SPR_EMOTE_BANG;
            st->npcs[0].emote_frames = 36;
        }
    } else {
        set_npc(&st->npcs[0], 0, "Barnaby",     SPR_NPC_BARNABY, 13,  7, DIR_DOWN,  AURA_NONE);
        set_npc(&st->npcs[1], 1, "Baker Maple", SPR_NPC_MAPLE,   22, 13, DIR_DOWN,  AURA_NONE);
        set_npc(&st->npcs[2], 2, "Jasper",      SPR_NPC_JASPER,  13, 23, DIR_RIGHT, AURA_NONE);
        set_npc(&st->npcs[3], 3, "Mido",        SPR_PET_MILO,    12, 14, DIR_RIGHT, AURA_NONE);
    }

    set_portal(&st->portals[0], 11, 13, ZONE_ROWAN_HOME,       20, 19, 0, "Rowan's Cottage");
    set_portal_rect(&st->portals[1], 43,  9, 1, 2, ZONE_WHISPERING_WOODS,  2, 21, 0, "Whispering Woods");
    set_portal(&st->portals[2],  6,  9, ZONE_ALDER_DEPOT,      20, 19, 0, "Barnaby's Depot");
    set_portal(&st->portals[3], 24, 13, ZONE_ALDER_BAKERY,     20, 19, 0, "Maple's Bakery");
    set_portal(&st->portals[4], 31,  7, ZONE_ALDER_STATION,    21, 22, 0, "Grand Terminal");
    set_portal_rect(&st->portals[5],  0, 14, 1, 2, ZONE_ALDER_GRAVEYARD,  41, 14, 0, "Memorial Hill");
}

static void populate_zone_whispering_woods(HearthState *st) {
    static const uint8_t SHRINE_COORDS[3][2] = { { 12u, 17u }, { 26u, 15u }, { 33u, 9u } };
    uint8_t si;
    st->terrain_pal_id = tod_to_mountain_pal(st->time_of_day);
    st->bgm_id = (st->time_of_day == TOD_NIGHT) ? (uint8_t)BGM_CINEMA_LULLABY : (uint8_t)BGM_ALDERBROOK;
    st->zone_is_dark = tod_phase_is_dark(st->tod_phase);
    st->has_mountain_vista = true;
    st->has_outdoor_tod = true;
    st->pip_visible = (st->ch2_step >= 3u || st->flag_has_familiar);
    st->has_sign = true;
    st->sign_tx = 7;
    st->sign_ty = 20;

    /* Sync the 3 stone shrine lanterns: unlit dark iron until Rowan lights each one! */
    for (si = 0u; si < 3u; si++) {
        uint16_t sidx = (uint16_t)((uint16_t)SHRINE_COORDS[si][1] * (uint16_t)HEARTH_MAP_W + (uint16_t)SHRINE_COORDS[si][0]);
        st->map_bg1[sidx] = ((st->woods_shrines_mask & (uint8_t)(1u << si)) != 0u)
            ? (uint8_t)T_LANTERN_POST : (uint8_t)T_LANTERN_UNLIT;
    }

    st->chest.active = true;
    st->chest.tx = 38;
    st->chest.ty = 21;
    st->chest.chest_bit = 5;
    st->chest.reward_kind = 1;

    set_npc(&st->npcs[0], 0, "Jasper", SPR_NPC_JASPER, 12, 11, DIR_DOWN, AURA_NONE);
    if (st->ch1_step >= 6u && st->story_stage < STORY_EVERTALE_AWAKENED) {
        if (st->mido_chase_stage < 1u) st->mido_chase_stage = 1u;
        if (st->mido_chase_stage == 1u) {
            set_npc(&st->npcs[1], 1, "Mido", SPR_PET_MILO, 8, 21, DIR_RIGHT, AURA_NONE);
            st->npcs[1].emote = (uint8_t)SPR_EMOTE_BANG;
            st->npcs[1].emote_frames = 36;
        } else if (st->mido_chase_stage == 2u) {
            /* Already reached north shrine gate while waiting for the 3 lanterns: stay there! */
            set_npc(&st->npcs[1], 1, "Mido", SPR_PET_MILO, 35, 10, DIR_LEFT, AURA_NONE);
            st->mido_chase_wp = 7u;
            st->mido_chase_wait = 0u;
        }
    }

    set_portal_rect(&st->portals[0],  0, 20, 1, 3, ZONE_ALDERBROOK,   41,  9, 0, "To Alderbrook");
    set_portal_rect(&st->portals[1], 36,  4, 3, 1, ZONE_HOLLOW_GLADE, 21, 25, 0, "Hollow Glade");
    set_portal_rect(&st->portals[2], 43, 14, 1, 3, ZONE_DEEP_WOODS,    2, 15, 0, "Silverfall Woods");
}

static void populate_zone_alder_station(HearthState *st) {
    st->terrain_pal_id = ZPAL_COTTAGE_INTERIOR;
    st->bgm_id = BGM_ALDERBROOK;
    st->zone_is_dark = false;
    st->has_locomotive = true;
    st->loco_tx = 14;
    st->loco_ty = 6;
    st->pip_visible = (st->ch2_step >= 3u || st->flag_has_familiar);
    st->has_sign = true;
    st->sign_tx = 21;
    st->sign_ty = 15;

    set_npc(&st->npcs[0], 0, "Stationmaster Sterling", SPR_NPC_CORIN,     21, 12, DIR_DOWN,  AURA_NONE);
    set_npc(&st->npcs[1], 1, "Clerk Clara",            SPR_NPC_CLARA,      7, 16, DIR_RIGHT, AURA_NONE);
    set_npc(&st->npcs[2], 2, "Botanist Arthur",        SPR_NPC_TOWNSFOLK, 36, 16, DIR_LEFT,  AURA_NONE);
    set_npc(&st->npcs[3], 3, "Porter Hugo",            SPR_NPC_BARNABY,   14,  8, DIR_DOWN,  AURA_NONE);

    set_portal_rect(&st->portals[0], 20, 24, 3, 1, ZONE_ALDERBROOK, 31, 8, 0, "To Alderbrook");
}

static void populate_zone_alder_graveyard(HearthState *st) {
    st->terrain_pal_id = ZPAL_GRAVEYARD;
    st->bgm_id = BGM_CINEMA_LULLABY;
    st->zone_is_dark = tod_phase_is_dark(st->tod_phase);
    st->has_mountain_vista = true;
    st->has_outdoor_tod = true;
    st->pip_visible = (st->ch2_step >= 3u || st->flag_has_familiar);
    st->has_sign = true;
    st->sign_tx = 21;
    st->sign_ty = 7;

    set_npc(&st->npcs[0], 0, "Caretaker Oswin", SPR_NPC_ELDER, 24, 14, DIR_RIGHT, AURA_NONE);

    set_portal_rect(&st->portals[0], 43, 14, 1, 2, ZONE_ALDERBROOK, 2, 14, 0, "To Alderbrook");
}

static void populate_zone_deep_woods(HearthState *st) {
    st->terrain_pal_id = tod_to_mountain_pal(st->time_of_day);
    st->bgm_id = (st->time_of_day == TOD_NIGHT) ? (uint8_t)BGM_CINEMA_LULLABY : (uint8_t)BGM_ALDERBROOK;
    st->zone_is_dark = tod_phase_is_dark(st->tod_phase);
    st->has_mountain_vista = true;
    st->has_outdoor_tod = true;
    st->pip_visible = (st->ch2_step >= 3u || st->flag_has_familiar);
    st->has_sign = true;
    st->sign_tx = 6;
    st->sign_ty = 14;

    st->fish_spot.active = true;
    st->fish_spot.tx = 17;
    st->fish_spot.ty = 15;
    st->fish_spot.cast_dx = 0;
    st->fish_spot.cast_dy = -2;

    st->chest.active = true;
    st->chest.tx = 22;
    st->chest.ty = 6;
    st->chest.chest_bit = 6;
    st->chest.reward_kind = 2;

    set_npc(&st->npcs[0], 0, "Ranger Fern",    SPR_NPC_JASPER, 10, 16, DIR_RIGHT, AURA_NONE);
    set_npc(&st->npcs[1], 1, "Woodland Deer",  SPR_FAUNA_DEER, 13, 16, DIR_LEFT,  AURA_NONE);
    set_npc(&st->npcs[2], 2, "Woodland Fawn",  SPR_FAUNA_DEER, 31, 15, DIR_LEFT,  AURA_NONE);
    set_npc(&st->npcs[3], 3, "Waterfall Frog", SPR_FAUNA_FROG, 14, 16, DIR_RIGHT, AURA_NONE);

    set_portal_rect(&st->portals[0],  0, 14, 1, 3, ZONE_WHISPERING_WOODS, 41, 15, 0, "Whispering Woods");
    set_portal_rect(&st->portals[1], 43, 19, 1, 3, ZONE_MISTY_SWAMP,       2, 20, 0, "Briarmire Swamp");
}

static void populate_zone_misty_swamp(HearthState *st) {
    static const uint8_t REED_COORDS[3][2] = { { 9u, 8u }, { 19u, 22u }, { 36u, 21u } };
    uint8_t ri;
    st->terrain_pal_id = ZPAL_SWAMP;
    st->bgm_id = BGM_SEWERS;
    st->zone_is_dark = tod_phase_is_dark(st->tod_phase);
    st->has_outdoor_tod = true;
    st->pip_visible = (st->ch2_step >= 3u || st->flag_has_familiar);
    st->has_sign = true;
    st->sign_tx = 28;
    st->sign_ty = 11;

    /* Sync harvested Moon-Reed patches so picked reeds no longer glow */
    for (ri = 0u; ri < 3u; ri++) {
        if ((st->swamp_herbs_mask & (uint8_t)(1u << ri)) != 0u) {
            uint16_t ridx = (uint16_t)((uint16_t)REED_COORDS[ri][1] * (uint16_t)HEARTH_MAP_W + (uint16_t)REED_COORDS[ri][0]);
            st->map_bg1[ridx] = (uint8_t)T_DIRT;
        }
    }

    st->fish_spot.active = true;
    st->fish_spot.tx = 18;
    st->fish_spot.ty = 17;
    st->fish_spot.cast_dx = 0;
    st->fish_spot.cast_dy = -2;

    set_npc(&st->npcs[0], 0, "Swamp Frog",  SPR_FAUNA_FROG, 13,  6, DIR_LEFT,  AURA_NONE);
    set_npc(&st->npcs[1], 1, "Mud Toad",    SPR_FAUNA_FROG, 16, 20, DIR_RIGHT, AURA_NONE);
    set_npc(&st->npcs[2], 2, "Reed Hopper", SPR_FAUNA_FROG, 33, 21, DIR_RIGHT, AURA_NONE);
    set_npc(&st->npcs[3], 3, "Bog Frog",    SPR_FAUNA_FROG, 30, 12, DIR_DOWN,  AURA_NONE);

    set_portal_rect(&st->portals[0],  0, 19, 1, 3, ZONE_DEEP_WOODS,  41, 20, 0, "Silverfall Woods");
    set_portal(&st->portals[1], 32, 10, ZONE_WITCH_HOUSE, 20, 18, 0, "Morwen's Cottage");
}

static void populate_zone_witch_house(HearthState *st) {
    st->terrain_pal_id = ZPAL_COTTAGE_INTERIOR;
    st->bgm_id = BGM_SEWERS;
    st->zone_is_dark = true;
    st->pip_visible = false;
    st->has_sign = true;
    st->sign_tx = 26;
    st->sign_ty = 12;

    set_npc(&st->npcs[0], 0, "Witch Morwen", SPR_NPC_WITCH,  21, 13, DIR_DOWN,  AURA_NONE);
    set_npc(&st->npcs[1], 1, "Puddle",       SPR_FAUNA_FROG, 18, 14, DIR_RIGHT, AURA_NONE);

    set_portal_rect(&st->portals[0], 20, 20, 2, 1, ZONE_MISTY_SWAMP, 32, 11, 0, "Step Outside");
}

static void populate_zone_hollow_glade(HearthState *st) {
    st->terrain_pal_id = tod_to_mountain_pal(st->time_of_day);
    st->bgm_id = (st->time_of_day == TOD_NIGHT) ? (uint8_t)BGM_CINEMA_LULLABY : (uint8_t)BGM_ALDERBROOK;
    st->zone_is_dark = tod_phase_is_dark(st->tod_phase);
    st->has_mountain_vista = true;
    st->has_outdoor_tod = true;
    st->pip_visible = (st->ch2_step >= 3u || st->flag_has_familiar);

    if (st->ch1_step >= 6u && st->story_stage < STORY_EVERTALE_AWAKENED) {
        if (st->mido_chase_stage < 3u) st->mido_chase_stage = 3u;
        if (st->mido_chase_stage == 3u) {
            set_npc(&st->npcs[0], 0, "Mido", SPR_PET_MILO, 21, 20, DIR_UP, AURA_NONE);
            st->npcs[0].emote = (uint8_t)SPR_EMOTE_BANG;
            st->npcs[0].emote_frames = 32;
        } else {
            /* Already arrived beside the glowing Great Hollow Oak: wait there without replaying run-up! */
            set_npc(&st->npcs[0], 0, "Mido", SPR_PET_MILO, 19, 13, DIR_RIGHT, AURA_NONE);
            st->mido_chase_wp = 2u;
            st->mido_chase_wait = 0u;
        }
    }
    set_portal_rect(&st->portals[0], 20, 27, 3, 1, ZONE_WHISPERING_WOODS, 37, 6, 0, "Whispering Woods");
}

static void populate_globe_enemies_for_region(HearthState *st, uint8_t reg) {
    int i;
    for (i = 0; i < HEARTH_MAX_FIELD_ENEMIES; i++) st->field_enemies[i].alive = false;
    st->globe_enemy_region = reg;
    /* World Map stays 100% peaceful until Rowan bonds his first Familiar! */
    if (!st->flag_has_familiar) return;

    /* Each of the 7 continents hosts 10 roaming biome-unique land monsters + 6 roaming aquatic sea monsters! */
    if (reg == REGION_DESERT) {
        set_field_enemy(&st->field_enemies[0],    "Dune Scorpion",  SPR_ENEMY_SCORPION,    ENCOUNTER_DESERT_SCORPION, BIOME_DESERT,   false, 266, 308, DIR_LEFT,  18);
        set_field_enemy(&st->field_enemies[1],    "Sand Stinger",   SPR_ENEMY_SCORPION,    ENCOUNTER_DESERT_SCORPION, BIOME_DESERT,   false, 278, 310, DIR_DOWN,  34);
        set_field_enemy(&st->field_enemies[2],    "Dune Scorpion",  SPR_ENEMY_SCORPION,    ENCOUNTER_DESERT_SCORPION, BIOME_DESERT,   false, 252, 294, DIR_LEFT,  28);
        set_field_enemy(&st->field_enemies[3],    "Dune Scorpion",  SPR_ENEMY_SCORPION,    ENCOUNTER_DESERT_SCORPION, BIOME_DESERT,   false, 294, 296, DIR_DOWN,  52);
        set_field_enemy(&st->field_enemies[4],    "Sand Stinger",   SPR_ENEMY_SCORPION,    ENCOUNTER_DESERT_SCORPION, BIOME_DESERT,   false, 254, 328, DIR_RIGHT, 74);
        set_field_enemy(&st->field_enemies[5],    "Giant Sandworm", SPR_ENEMY_SANDWORM,    ENCOUNTER_SANDWORM_BOSS,   BIOME_DESERT,   true,  262, 320, DIR_RIGHT,  0);
        set_field_enemy(&st->field_enemies[6],    "Dune Scorpion",  SPR_ENEMY_SCORPION,    ENCOUNTER_DESERT_SCORPION, BIOME_DESERT,   false, 304, 324, DIR_LEFT,  40);
        set_field_enemy(&st->field_enemies[7],    "Sand Stinger",   SPR_ENEMY_SCORPION,    ENCOUNTER_DESERT_SCORPION, BIOME_DESERT,   false, 274, 296, DIR_UP,    62);
        set_field_enemy(&st->field_enemies[8],    "Dune Scorpion",  SPR_ENEMY_SCORPION,    ENCOUNTER_DESERT_SCORPION, BIOME_DESERT,   false, 286, 330, DIR_RIGHT, 46);
        set_field_enemy(&st->field_enemies[9],    "Sand Stinger",   SPR_ENEMY_SCORPION,    ENCOUNTER_DESERT_SCORPION, BIOME_DESERT,   false, 242, 312, DIR_DOWN,  84);
        set_aquatic_enemy(&st->field_enemies[10], "Coral Snapper",  SPR_ENEMY_CORAL_CRAB,  ENCOUNTER_CORAL_REEF,      false, 226, 286, DIR_DOWN,  32);
        set_aquatic_enemy(&st->field_enemies[11], "Tidal Serpent",  SPR_ENEMY_SEA_SERPENT, ENCOUNTER_SEA_SERPENT,     false, 222, 352, DIR_RIGHT, 58);
        set_aquatic_enemy(&st->field_enemies[12], "Abyssal Kraken", SPR_ENEMY_KRAKEN,      ENCOUNTER_KRAKEN_PACK,     false, 326, 312, DIR_LEFT,  80);
        set_aquatic_enemy(&st->field_enemies[13], "Tidal Serpent",  SPR_ENEMY_SEA_SERPENT, ENCOUNTER_SEA_SERPENT,     false, 264, 268, DIR_RIGHT, 44);
        set_aquatic_enemy(&st->field_enemies[14], "Abyssal Kraken", SPR_ENEMY_KRAKEN,      ENCOUNTER_KRAKEN_PACK,     false, 286, 356, DIR_LEFT,  68);
        set_aquatic_enemy(&st->field_enemies[15], "Coral Snapper",  SPR_ENEMY_CORAL_CRAB,  ENCOUNTER_CORAL_REEF,      false, 206, 308, DIR_UP,    24);
    } else if (reg == REGION_PARADISE) {
        set_field_enemy(&st->field_enemies[0],    "Coral Snapper",  SPR_ENEMY_CORAL_CRAB,  ENCOUNTER_CORAL_REEF,      BIOME_PARADISE, false,  96, 296, DIR_RIGHT, 20);
        set_field_enemy(&st->field_enemies[1],    "Reef Moth",      SPR_ENEMY_DUSK_MOTH,   ENCOUNTER_CORAL_REEF,      BIOME_PARADISE, false, 114, 302, DIR_LEFT,  38);
        set_field_enemy(&st->field_enemies[2],    "Coral Snapper",  SPR_ENEMY_CORAL_CRAB,  ENCOUNTER_CORAL_REEF,      BIOME_PARADISE, false,  72, 292, DIR_RIGHT, 26);
        set_field_enemy(&st->field_enemies[3],    "Coral Snapper",  SPR_ENEMY_CORAL_CRAB,  ENCOUNTER_CORAL_REEF,      BIOME_PARADISE, false, 126, 306, DIR_LEFT,  50);
        set_field_enemy(&st->field_enemies[4],    "Reef Moth",      SPR_ENEMY_DUSK_MOTH,   ENCOUNTER_CORAL_REEF,      BIOME_PARADISE, false,  84, 324, DIR_UP,    70);
        set_field_enemy(&st->field_enemies[5],    "Coral Snapper",  SPR_ENEMY_CORAL_CRAB,  ENCOUNTER_CORAL_REEF,      BIOME_PARADISE, false, 144, 284, DIR_DOWN,  42);
        set_field_enemy(&st->field_enemies[6],    "Lagoon Slime",   SPR_ENEMY_SLIME,       ENCOUNTER_CORAL_REEF,      BIOME_PARADISE, false, 118, 328, DIR_RIGHT, 64);
        set_field_enemy(&st->field_enemies[7],    "Lagoon Slime",   SPR_ENEMY_SLIME,       ENCOUNTER_CORAL_REEF,      BIOME_PARADISE, false,  98, 316, DIR_DOWN,  48);
        set_field_enemy(&st->field_enemies[8],    "Coral Snapper",  SPR_ENEMY_CORAL_CRAB,  ENCOUNTER_CORAL_REEF,      BIOME_PARADISE, false, 129, 284, DIR_LEFT,  60);
        set_field_enemy(&st->field_enemies[9],    "Reef Moth",      SPR_ENEMY_DUSK_MOTH,   ENCOUNTER_CORAL_REEF,      BIOME_PARADISE, false,  68, 298, DIR_UP,    82);
        set_aquatic_enemy(&st->field_enemies[10], "Tidal Serpent",  SPR_ENEMY_SEA_SERPENT, ENCOUNTER_SEA_SERPENT,     false, 108, 274, DIR_LEFT,  28);
        set_aquatic_enemy(&st->field_enemies[11], "Tidal Serpent",  SPR_ENEMY_SEA_SERPENT, ENCOUNTER_SEA_SERPENT,     false, 184, 310, DIR_DOWN,  54);
        set_aquatic_enemy(&st->field_enemies[12], "Abyssal Kraken", SPR_ENEMY_KRAKEN,      ENCOUNTER_KRAKEN_PACK,     false,  74, 348, DIR_RIGHT, 78);
        set_aquatic_enemy(&st->field_enemies[13], "Abyssal Kraken", SPR_ENEMY_KRAKEN,      ENCOUNTER_KRAKEN_PACK,     false,  12, 290, DIR_RIGHT, 36);
        set_aquatic_enemy(&st->field_enemies[14], "Coral Snapper",  SPR_ENEMY_CORAL_CRAB,  ENCOUNTER_CORAL_REEF,      false, 148, 336, DIR_LEFT,  62);
        set_aquatic_enemy(&st->field_enemies[15], "Tidal Serpent",  SPR_ENEMY_SEA_SERPENT, ENCOUNTER_SEA_SERPENT,     false,  78, 262, DIR_DOWN,  86);
    } else if (reg == REGION_FROSTMERE) {
        set_field_enemy(&st->field_enemies[0],    "Frost Yeti",     SPR_ENEMY_FROST_YETI,  ENCOUNTER_FROST_PACK,      BIOME_FROST,    false, 246,  48, DIR_RIGHT, 20);
        set_field_enemy(&st->field_enemies[1],    "Frostcap",       SPR_ENEMY_GLOOMCAP,    ENCOUNTER_FROST_PACK,      BIOME_FROST,    false, 268,  50, DIR_LEFT,  38);
        set_field_enemy(&st->field_enemies[2],    "Frost Yeti",     SPR_ENEMY_FROST_YETI,  ENCOUNTER_FROST_PACK,      BIOME_FROST,    false, 180,  48, DIR_RIGHT, 28);
        set_field_enemy(&st->field_enemies[3],    "Frost Yeti",     SPR_ENEMY_FROST_YETI,  ENCOUNTER_FROST_PACK,      BIOME_FROST,    false, 228,  44, DIR_LEFT,  50);
        set_field_enemy(&st->field_enemies[4],    "Frost Yeti",     SPR_ENEMY_FROST_YETI,  ENCOUNTER_FROST_PACK,      BIOME_FROST,    false, 288,  48, DIR_DOWN,  72);
        set_field_enemy(&st->field_enemies[5],    "Frostcap",       SPR_ENEMY_GLOOMCAP,    ENCOUNTER_FROST_PACK,      BIOME_FROST,    false, 336,  46, DIR_LEFT,  36);
        set_field_enemy(&st->field_enemies[6],    "Frost Yeti",     SPR_ENEMY_FROST_YETI,  ENCOUNTER_FROST_PACK,      BIOME_FROST,    false, 142,  56, DIR_RIGHT, 62);
        set_field_enemy(&st->field_enemies[7],    "Frostcap",       SPR_ENEMY_GLOOMCAP,    ENCOUNTER_FROST_PACK,      BIOME_FROST,    false, 210,  52, DIR_DOWN,  46);
        set_field_enemy(&st->field_enemies[8],    "Frost Yeti",     SPR_ENEMY_FROST_YETI,  ENCOUNTER_FROST_PACK,      BIOME_FROST,    false, 312,  50, DIR_UP,    66);
        set_field_enemy(&st->field_enemies[9],    "Frost Yeti",     SPR_ENEMY_FROST_YETI,  ENCOUNTER_FROST_PACK,      BIOME_FROST,    false, 254,  38, DIR_LEFT,  84);
        set_aquatic_enemy(&st->field_enemies[10], "Tidal Serpent",  SPR_ENEMY_SEA_SERPENT, ENCOUNTER_SEA_SERPENT,     false, 210,  72, DIR_RIGHT, 30);
        set_aquatic_enemy(&st->field_enemies[11], "Abyssal Kraken", SPR_ENEMY_KRAKEN,      ENCOUNTER_KRAKEN_PACK,     false, 274,  72, DIR_LEFT,  56);
        set_aquatic_enemy(&st->field_enemies[12], "Tidal Serpent",  SPR_ENEMY_SEA_SERPENT, ENCOUNTER_SEA_SERPENT,     false, 332,  70, DIR_DOWN,  80);
        set_aquatic_enemy(&st->field_enemies[13], "Abyssal Kraken", SPR_ENEMY_KRAKEN,      ENCOUNTER_KRAKEN_PACK,     false, 152,  74, DIR_RIGHT, 42);
        set_aquatic_enemy(&st->field_enemies[14], "Tidal Serpent",  SPR_ENEMY_SEA_SERPENT, ENCOUNTER_SEA_SERPENT,     false, 240,   6, DIR_LEFT,  64);
        set_aquatic_enemy(&st->field_enemies[15], "Abyssal Kraken", SPR_ENEMY_KRAKEN,      ENCOUNTER_KRAKEN_PACK,     false, 366,  65, DIR_UP,    88);
    } else if (reg == REGION_CANOPY) {
        set_field_enemy(&st->field_enemies[0],    "Canopy Maw",     SPR_ENEMY_JUNGLE_PLANT,ENCOUNTER_CANOPY_PACK,     BIOME_FOREST,   false, 416, 256, DIR_RIGHT, 18);
        set_field_enemy(&st->field_enemies[1],    "Jungle Moth",    SPR_ENEMY_DUSK_MOTH,   ENCOUNTER_CANOPY_PACK,     BIOME_FOREST,   false, 434, 260, DIR_LEFT,  36);
        set_field_enemy(&st->field_enemies[2],    "Canopy Maw",     SPR_ENEMY_JUNGLE_PLANT,ENCOUNTER_CANOPY_PACK,     BIOME_FOREST,   false, 388, 244, DIR_RIGHT, 28);
        set_field_enemy(&st->field_enemies[3],    "Canopy Maw",     SPR_ENEMY_JUNGLE_PLANT,ENCOUNTER_CANOPY_PACK,     BIOME_FOREST,   false, 446, 216, DIR_LEFT,  52);
        set_field_enemy(&st->field_enemies[4],    "Canopy Maw",     SPR_ENEMY_JUNGLE_PLANT,ENCOUNTER_CANOPY_PACK,     BIOME_FOREST,   false, 416, 288, DIR_UP,    74);
        set_field_enemy(&st->field_enemies[5],    "Jungle Moth",    SPR_ENEMY_DUSK_MOTH,   ENCOUNTER_CANOPY_PACK,     BIOME_FOREST,   false, 452, 268, DIR_LEFT,  40);
        set_field_enemy(&st->field_enemies[6],    "Canopy Maw",     SPR_ENEMY_JUNGLE_PLANT,ENCOUNTER_CANOPY_PACK,     BIOME_FOREST,   false, 416, 232, DIR_DOWN,  62);
        set_field_enemy(&st->field_enemies[7],    "Jungle Moth",    SPR_ENEMY_DUSK_MOTH,   ENCOUNTER_CANOPY_PACK,     BIOME_FOREST,   false, 400, 266, DIR_RIGHT, 48);
        set_field_enemy(&st->field_enemies[8],    "Canopy Maw",     SPR_ENEMY_JUNGLE_PLANT,ENCOUNTER_CANOPY_PACK,     BIOME_FOREST,   false, 440, 244, DIR_DOWN,  68);
        set_field_enemy(&st->field_enemies[9],    "Canopy Maw",     SPR_ENEMY_JUNGLE_PLANT,ENCOUNTER_CANOPY_PACK,     BIOME_FOREST,   false, 428, 280, DIR_LEFT,  84);
        set_aquatic_enemy(&st->field_enemies[10], "Tidal Serpent",  SPR_ENEMY_SEA_SERPENT, ENCOUNTER_SEA_SERPENT,     false, 356, 260, DIR_DOWN,  32);
        set_aquatic_enemy(&st->field_enemies[11], "Abyssal Kraken", SPR_ENEMY_KRAKEN,      ENCOUNTER_KRAKEN_PACK,     false, 478, 248, DIR_LEFT,  58);
        set_aquatic_enemy(&st->field_enemies[12], "Tidal Serpent",  SPR_ENEMY_SEA_SERPENT, ENCOUNTER_SEA_SERPENT,     false, 444, 316, DIR_RIGHT, 82);
        set_aquatic_enemy(&st->field_enemies[13], "Abyssal Kraken", SPR_ENEMY_KRAKEN,      ENCOUNTER_KRAKEN_PACK,     false, 376, 311, DIR_UP,    44);
        set_aquatic_enemy(&st->field_enemies[14], "Tidal Serpent",  SPR_ENEMY_SEA_SERPENT, ENCOUNTER_SEA_SERPENT,     false, 472, 202, DIR_DOWN,  66);
        set_aquatic_enemy(&st->field_enemies[15], "Coral Snapper",  SPR_ENEMY_CORAL_CRAB,  ENCOUNTER_CORAL_REEF,      false, 376, 212, DIR_RIGHT, 24);
    } else if (reg == REGION_VOLCANO) {
        set_field_enemy(&st->field_enemies[0],    "Magma Golem",    SPR_ENEMY_MAGMA_GOLEM, ENCOUNTER_VOLCANO_PACK,    BIOME_VOLCANO,  false,  60, 128, DIR_RIGHT, 20);
        set_field_enemy(&st->field_enemies[1],    "Cinder Guard",   SPR_ENEMY_BOAR,        ENCOUNTER_VOLCANO_PACK,    BIOME_VOLCANO,  false,  78, 132, DIR_LEFT,  36);
        set_field_enemy(&st->field_enemies[2],    "Magma Golem",    SPR_ENEMY_MAGMA_GOLEM, ENCOUNTER_VOLCANO_PACK,    BIOME_VOLCANO,  false,  44, 104, DIR_RIGHT, 28);
        set_field_enemy(&st->field_enemies[3],    "Magma Golem",    SPR_ENEMY_MAGMA_GOLEM, ENCOUNTER_VOLCANO_PACK,    BIOME_VOLCANO,  false,  82, 116, DIR_LEFT,  52);
        set_field_enemy(&st->field_enemies[4],    "Magma Golem",    SPR_ENEMY_MAGMA_GOLEM, ENCOUNTER_VOLCANO_PACK,    BIOME_VOLCANO,  false,  92, 148, DIR_DOWN,  74);
        set_field_enemy(&st->field_enemies[5],    "Cinder Guard",   SPR_ENEMY_BOAR,        ENCOUNTER_VOLCANO_PACK,    BIOME_VOLCANO,  false,  38, 158, DIR_RIGHT, 40);
        set_field_enemy(&st->field_enemies[6],    "Magma Golem",    SPR_ENEMY_MAGMA_GOLEM, ENCOUNTER_VOLCANO_PACK,    BIOME_VOLCANO,  false,  68, 152, DIR_UP,    64);
        set_field_enemy(&st->field_enemies[7],    "Cinder Guard",   SPR_ENEMY_BOAR,        ENCOUNTER_VOLCANO_PACK,    BIOME_VOLCANO,  false,  56, 114, DIR_DOWN,  48);
        set_field_enemy(&st->field_enemies[8],    "Magma Golem",    SPR_ENEMY_MAGMA_GOLEM, ENCOUNTER_VOLCANO_PACK,    BIOME_VOLCANO,  false,  86, 138, DIR_LEFT,  70);
        set_field_enemy(&st->field_enemies[9],    "Magma Golem",    SPR_ENEMY_MAGMA_GOLEM, ENCOUNTER_VOLCANO_PACK,    BIOME_VOLCANO,  false,  38, 132, DIR_RIGHT, 86);
        set_aquatic_enemy(&st->field_enemies[10], "Abyssal Kraken", SPR_ENEMY_KRAKEN,      ENCOUNTER_KRAKEN_PACK,     false, 114, 126, DIR_LEFT,  30);
        set_aquatic_enemy(&st->field_enemies[11], "Tidal Serpent",  SPR_ENEMY_SEA_SERPENT, ENCOUNTER_SEA_SERPENT,     false, 104, 174, DIR_RIGHT, 56);
        set_aquatic_enemy(&st->field_enemies[12], "Abyssal Kraken", SPR_ENEMY_KRAKEN,      ENCOUNTER_KRAKEN_PACK,     false,  10, 144, DIR_DOWN,  82);
        set_aquatic_enemy(&st->field_enemies[13], "Tidal Serpent",  SPR_ENEMY_SEA_SERPENT, ENCOUNTER_SEA_SERPENT,     false,  10,  94, DIR_RIGHT, 44);
        set_aquatic_enemy(&st->field_enemies[14], "Abyssal Kraken", SPR_ENEMY_KRAKEN,      ENCOUNTER_KRAKEN_PACK,     false,  64, 176, DIR_UP,    66);
        set_aquatic_enemy(&st->field_enemies[15], "Tidal Serpent",  SPR_ENEMY_SEA_SERPENT, ENCOUNTER_SEA_SERPENT,     false,  94,  92, DIR_LEFT,  22);
    } else if (reg == REGION_AETHERIS) {
        set_field_enemy(&st->field_enemies[0],    "Aether Drone",   SPR_ENEMY_AETHER_DRONE,ENCOUNTER_AETHER_PACK,     BIOME_BOARHOLD, false, 422, 128, DIR_RIGHT, 18);
        set_field_enemy(&st->field_enemies[1],    "Aether Drone",   SPR_ENEMY_AETHER_DRONE,ENCOUNTER_AETHER_PACK,     BIOME_BOARHOLD, false, 442, 132, DIR_LEFT,  36);
        set_field_enemy(&st->field_enemies[2],    "Aether Drone",   SPR_ENEMY_AETHER_DRONE,ENCOUNTER_AETHER_PACK,     BIOME_BOARHOLD, false, 396, 112, DIR_RIGHT, 28);
        set_field_enemy(&st->field_enemies[3],    "Aether Drone",   SPR_ENEMY_AETHER_DRONE,ENCOUNTER_AETHER_PACK,     BIOME_BOARHOLD, false, 464, 116, DIR_LEFT,  52);
        set_field_enemy(&st->field_enemies[4],    "Aether Drone",   SPR_ENEMY_AETHER_DRONE,ENCOUNTER_AETHER_PACK,     BIOME_BOARHOLD, false, 394, 132, DIR_DOWN,  74);
        set_field_enemy(&st->field_enemies[5],    "Aether Drone",   SPR_ENEMY_AETHER_DRONE,ENCOUNTER_AETHER_PACK,     BIOME_BOARHOLD, false, 462, 144, DIR_LEFT,  40);
        set_field_enemy(&st->field_enemies[6],    "Aether Drone",   SPR_ENEMY_AETHER_DRONE,ENCOUNTER_AETHER_PACK,     BIOME_BOARHOLD, false, 446, 162, DIR_UP,    62);
        set_field_enemy(&st->field_enemies[7],    "Aether Drone",   SPR_ENEMY_AETHER_DRONE,ENCOUNTER_AETHER_PACK,     BIOME_BOARHOLD, false, 402, 138, DIR_RIGHT, 48);
        set_field_enemy(&st->field_enemies[8],    "Aether Drone",   SPR_ENEMY_AETHER_DRONE,ENCOUNTER_AETHER_PACK,     BIOME_BOARHOLD, false, 434, 112, DIR_DOWN,  68);
        set_field_enemy(&st->field_enemies[9],    "Aether Drone",   SPR_ENEMY_AETHER_DRONE,ENCOUNTER_AETHER_PACK,     BIOME_BOARHOLD, false, 426, 158, DIR_LEFT,  84);
        set_aquatic_enemy(&st->field_enemies[10], "Tidal Serpent",  SPR_ENEMY_SEA_SERPENT, ENCOUNTER_SEA_SERPENT,     false, 372, 134, DIR_DOWN,  32);
        set_aquatic_enemy(&st->field_enemies[11], "Abyssal Kraken", SPR_ENEMY_KRAKEN,      ENCOUNTER_KRAKEN_PACK,     false, 412, 172, DIR_RIGHT, 58);
        set_aquatic_enemy(&st->field_enemies[12], "Tidal Serpent",  SPR_ENEMY_SEA_SERPENT, ENCOUNTER_SEA_SERPENT,     false, 496, 136, DIR_LEFT,  80);
        set_aquatic_enemy(&st->field_enemies[13], "Abyssal Kraken", SPR_ENEMY_KRAKEN,      ENCOUNTER_KRAKEN_PACK,     false, 374,  86, DIR_RIGHT, 44);
        set_aquatic_enemy(&st->field_enemies[14], "Tidal Serpent",  SPR_ENEMY_SEA_SERPENT, ENCOUNTER_SEA_SERPENT,     false, 476, 168, DIR_UP,    66);
        set_aquatic_enemy(&st->field_enemies[15], "Abyssal Kraken", SPR_ENEMY_KRAKEN,      ENCOUNTER_KRAKEN_PACK,     false, 484,  86, DIR_LEFT,  24);
    } else {
        set_field_enemy(&st->field_enemies[0],    "Gloomcap",       SPR_ENEMY_GLOOMCAP,    ENCOUNTER_MEADOW_PACK,     BIOME_MEADOW,   false, 198, 173, DIR_LEFT,  18);
        set_field_enemy(&st->field_enemies[1],    "Thornling",      SPR_ENEMY_THORNLING,   ENCOUNTER_GLADE_DUO,       BIOME_MEADOW,   false, 218, 168, DIR_DOWN,  34);
        set_field_enemy(&st->field_enemies[2],    "Dusk Moth",      SPR_ENEMY_DUSK_MOTH,   ENCOUNTER_GLADE_DUO,       BIOME_MEADOW,   false, 172, 179, DIR_RIGHT, 28);
        set_field_enemy(&st->field_enemies[3],    "Gloomcap",       SPR_ENEMY_GLOOMCAP,    ENCOUNTER_MEADOW_PACK,     BIOME_MEADOW,   false, 162, 186, DIR_UP,    50);
        set_field_enemy(&st->field_enemies[4],    "Boar Scout",     SPR_ENEMY_BOAR,        ENCOUNTER_BOAR_GUARD,      BIOME_MEADOW,   false, 204, 148, DIR_LEFT,  42);
        set_field_enemy(&st->field_enemies[5],    "Briar Imp",      SPR_ENEMY_THORNLING,   ENCOUNTER_MEADOW_PACK,     BIOME_MEADOW,   false, 186, 184, DIR_LEFT,  64);
        set_field_enemy(&st->field_enemies[6],    "Boar Scout",     SPR_ENEMY_BOAR,        ENCOUNTER_BOAR_GUARD,      BIOME_MEADOW,   false, 248, 180, DIR_RIGHT, 52);
        set_field_enemy(&st->field_enemies[7],    "Dusk Moth",      SPR_ENEMY_DUSK_MOTH,   ENCOUNTER_GLADE_DUO,       BIOME_MEADOW,   false, 274, 162, DIR_DOWN,  74);
        set_field_enemy(&st->field_enemies[8],    "Gloomcap",       SPR_ENEMY_GLOOMCAP,    ENCOUNTER_MEADOW_PACK,     BIOME_MEADOW,   false, 196, 206, DIR_RIGHT, 38);
        set_field_enemy(&st->field_enemies[9],    "Briar Imp",      SPR_ENEMY_THORNLING,   ENCOUNTER_MEADOW_PACK,     BIOME_MEADOW,   false, 224, 212, DIR_UP,    82);
        set_aquatic_enemy(&st->field_enemies[10], "Tidal Serpent",  SPR_ENEMY_SEA_SERPENT, ENCOUNTER_SEA_SERPENT,     false, 198, 236, DIR_RIGHT, 30);
        set_aquatic_enemy(&st->field_enemies[11], "Coral Snapper",  SPR_ENEMY_CORAL_CRAB,  ENCOUNTER_CORAL_REEF,      false, 238, 236, DIR_LEFT,  56);
        set_aquatic_enemy(&st->field_enemies[12], "Coral Snapper",  SPR_ENEMY_CORAL_CRAB,  ENCOUNTER_CORAL_REEF,      false, 214, 238, DIR_UP,    42);
        set_aquatic_enemy(&st->field_enemies[13], "Abyssal Kraken", SPR_ENEMY_KRAKEN,      ENCOUNTER_KRAKEN_PACK,     false, 132, 166, DIR_DOWN,  82);
        set_aquatic_enemy(&st->field_enemies[14], "Tidal Serpent",  SPR_ENEMY_SEA_SERPENT, ENCOUNTER_SEA_SERPENT,     false, 336, 160, DIR_LEFT,  64);
        set_aquatic_enemy(&st->field_enemies[15], "Coral Snapper",  SPR_ENEMY_CORAL_CRAB,  ENCOUNTER_CORAL_REEF,      false, 152, 134, DIR_RIGHT, 24);
    }
    refresh_active_entity_slots(st);
}

static uint16_t g_last_region_macro = 0xFFFFu;
#if defined(HEARTH_TARGET_SNES) || defined(SGDK_GCC)
static int16_t g_trig_cx = -1;
static int16_t g_trig_cy = -1;
static int16_t g_int_cx = -1;
static int16_t g_int_cy = -1;
static uint8_t g_int_dir = 255u;
static uint8_t g_int_rev = 255u;
static int16_t g_int_ox = 0;
static int16_t g_int_oy = 0;
static const char *g_int_lbl = NULL;
static int g_int_hit = -1;
#endif

static void update_globe_region_streaming(HearthState *st, bool show_banner) {
    uint16_t tx, ty, mkey;
    uint8_t reg;
    ST_UNUSED(st);
    if (!HS.is_world_map) return;
    tx = (uint16_t)((uint16_t)WRAP_GLOBE_PX_X(FP_PX(HS.hero_fx)) >> 4);
    ty = (uint16_t)((uint16_t)wrap_globe_px_y(FP_PX(HS.hero_fy)) >> 4);
    mkey = (uint16_t)(((ty >> 2) << 7) | (tx >> 2));
    if (mkey == g_last_region_macro) return;
    g_last_region_macro = mkey;
    reg = hearth_globe_region_at(tx, ty);
    if (reg != HS.world_region_id) {
        HS.world_region_id = reg;
        HS.bgm_id = region_to_bgm(reg);
        if (show_banner) HS.zone_banner_frames = 100;
        if (reg != HS.globe_enemy_region) {
            populate_globe_enemies_for_region(st, reg);
        }
    }
}

static void populate_zone_evertale_world(HearthState *st) {
    uint16_t tx = (uint16_t)((uint16_t)WRAP_GLOBE_PX_X(FP_PX(st->hero_fx)) >> 4);
    uint16_t ty = (uint16_t)((uint16_t)wrap_globe_px_y(FP_PX(st->hero_fy)) >> 4);
    uint8_t reg = hearth_globe_region_at(tx, ty);
    g_last_region_macro = (uint16_t)(((ty >> 2) << 7) | (tx >> 2));
    st->is_world_map = true;
    st->has_outdoor_tod = true;
    st->zone_is_dark = tod_phase_is_dark(st->tod_phase);
    st->has_windmill = true;
    st->world_region_id = reg;
    st->terrain_pal_id = (uint8_t)ZPAL_EVERTALE_WORLD;
    st->bgm_id = region_to_bgm(reg);
    st->pip_visible = (st->ch2_step >= 3u || st->flag_has_familiar);

    /* All 14 landmarks across 7 continents live in ROM table HEARTH_GLOBE_LANDMARKS[]! */
    populate_globe_enemies_for_region(st, reg);
}

static void populate_zone_timber_pier(HearthState *st) {
    st->terrain_pal_id = ZPAL_EVERTALE_WORLD;
    st->bgm_id = BGM_HAMLET;
    st->has_outdoor_tod = true;
    st->zone_is_dark = tod_phase_is_dark(st->tod_phase);
    st->pip_visible = (st->ch2_step >= 3u || st->flag_has_familiar);
    st->has_sign = true;
    st->sign_tx = 18;
    st->sign_ty = 8;

    st->chest.active = true;
    st->chest.tx = 35;
    st->chest.ty = 11;
    st->chest.chest_bit = 8;
    st->chest.reward_kind = 0;

    st->fish_spot.active = true;
    st->fish_spot.tx = 26;
    st->fish_spot.ty = 22;
    st->fish_spot.cast_dx = 2;
    st->fish_spot.cast_dy = 0;

    set_npc(&st->npcs[0], 0, "Shipwright Orin", SPR_NPC_SHIPWRIGHT, 21, 16, DIR_DOWN, AURA_NONE);
    set_npc(&st->npcs[1], 1, "Deckhand Kip",    SPR_NPC_TOWNSFOLK,  15, 11, DIR_RIGHT, AURA_NONE);

    set_portal_rect(&st->portals[0], 19, 0, 6, 1, ZONE_EVERTALE_WORLD, 218, 226, 0, "Evertale Globe");
}

static void populate_zone_coral_cove(HearthState *st) {
    st->terrain_pal_id = ZPAL_PARADISE;
    st->bgm_id = BGM_PARADISE;
    st->has_outdoor_tod = true;
    st->zone_is_dark = tod_phase_is_dark(st->tod_phase);
    st->pip_visible = (st->ch2_step >= 3u || st->flag_has_familiar);
    st->has_sign = true;
    st->sign_tx = 15;
    st->sign_ty = 16;

    st->chest.active = true;
    st->chest.tx = 8;
    st->chest.ty = 22;
    st->chest.chest_bit = 9;
    st->chest.reward_kind = 1;

    st->fish_spot.active = true;
    st->fish_spot.tx = 32;
    st->fish_spot.ty = 14;
    st->fish_spot.cast_dx = 2;
    st->fish_spot.cast_dy = 0;

    set_npc(&st->npcs[0], 0, "Capt. Barnacle", SPR_NPC_SHIPWRIGHT, 21, 13, DIR_DOWN, AURA_NONE);
    set_npc(&st->npcs[1], 1, "Diver Maya",     SPR_NPC_CLARA,      26, 15, DIR_LEFT, AURA_NONE);
    set_npc(&st->npcs[2], 2, "Reef Monkey",    SPR_FAUNA_MONKEY,   11, 18, DIR_RIGHT, AURA_NONE);

    set_portal_rect(&st->portals[0], 20, 0, 4, 1, ZONE_EVERTALE_WORLD, 104, 298, 0, "Evertale Globe");
}

static void populate_zone_babana_oasis(HearthState *st) {
    st->terrain_pal_id = ZPAL_DESERT;
    st->bgm_id = BGM_DESERT;
    st->has_outdoor_tod = true;
    st->zone_is_dark = tod_phase_is_dark(st->tod_phase);
    st->pip_visible = (st->ch2_step >= 3u || st->flag_has_familiar);
    st->has_waystone = true;
    st->waystone_tx = 21;
    st->waystone_ty = 15;
    st->has_sign = true;
    st->sign_tx = 18;
    st->sign_ty = 22;

    st->chest.active = true;
    st->chest.tx = 36;
    st->chest.ty = 12;
    st->chest.chest_bit = 10;
    st->chest.reward_kind = 2;

    set_npc(&st->npcs[0], 0, "Merchant Zari", SPR_NPC_TESSA,    12, 13, DIR_DOWN, AURA_NONE);
    set_npc(&st->npcs[1], 1, "Guide Farid",   SPR_NPC_CORIN,    27, 15, DIR_LEFT, AURA_NONE);
    set_npc(&st->npcs[2], 2, "Oasis Camel",   SPR_FAUNA_CAMEL,  15, 18, DIR_RIGHT, AURA_NONE);

    set_portal_rect(&st->portals[0], 19, 27, 6, 1, ZONE_EVERTALE_WORLD, 272, 314, 0, "Evertale Globe");
    set_portal(&st->portals[1],  9,  9, ZONE_BABANA_TENT,     20,  19, 0, "Babana Caravanserai");
}

static void populate_zone_sunhill_market(HearthState *st) {
    st->terrain_pal_id = ZPAL_SUNHILL_MARKET;
    st->bgm_id = BGM_HAMLET;
    st->has_mountain_vista = true;
    st->has_outdoor_tod = true;
    st->zone_is_dark = tod_phase_is_dark(st->tod_phase);
    st->pip_visible = (st->ch2_step >= 3u || st->flag_has_familiar);
    st->has_waystone = true;
    st->waystone_tx = 16;
    st->waystone_ty = 20;
    st->has_sign = true;
    st->sign_tx = 18;
    st->sign_ty = 21;

    st->chest.active = true;
    st->chest.tx = 36;
    st->chest.ty = 10;
    st->chest.chest_bit = 11;
    st->chest.reward_kind = 0;

    set_npc(&st->npcs[0], 0, "Tessa the Baker", SPR_NPC_TESSA,     13, 18, DIR_DOWN, AURA_NONE);
    set_npc(&st->npcs[1], 1, "Archivist Corin", SPR_NPC_CORIN,     29,  9, DIR_DOWN, AURA_NONE);
    set_npc(&st->npcs[2], 2, "Mido",            SPR_PET_MILO,      22, 11, DIR_DOWN, AURA_NONE);
    set_npc(&st->npcs[3], 3, "Market Florist",  SPR_NPC_TOWNSFOLK, 26, 18, DIR_LEFT, AURA_NONE);

    set_portal_rect(&st->portals[0], 19, 27, 6, 1, ZONE_EVERTALE_WORLD, 208, 170, 0, "Evertale Globe");
    set_portal(&st->portals[1], 11, 18, ZONE_SUNHILL_BAKERY,  20, 19, 0, "Tessa's Tea House");
    set_portal(&st->portals[2], 31,  9, ZONE_SUNHILL_ARCHIVE, 20, 19, 0, "Corin's Archive");
}

static void populate_zone_castle_gate(HearthState *st) {
    st->terrain_pal_id = ZPAL_SUNHILL_MARKET;
    st->bgm_id = BGM_HAMLET;
    st->has_mountain_vista = true;
    st->has_outdoor_tod = true;
    st->zone_is_dark = tod_phase_is_dark(st->tod_phase);
    st->pip_visible = (st->ch2_step >= 3u || st->flag_has_familiar);
    st->has_sign = true;
    st->sign_tx = 17;
    st->sign_ty = 23;

    set_npc(&st->npcs[0], 0, "Royal Sentinel", SPR_NPC_SENTINEL, 19, 11, DIR_DOWN, AURA_NONE);
    set_npc(&st->npcs[1], 1, "Royal Sentinel", SPR_NPC_SENTINEL, 24, 11, DIR_DOWN, AURA_NONE);

    set_portal_rect(&st->portals[0], 18, 27, 8, 1, ZONE_EVERTALE_WORLD, 208, 136, 0, "Evertale Globe");
}

static void populate_zone_bramble_edge(HearthState *st) {
    st->terrain_pal_id = ZPAL_HAMLET;
    st->bgm_id = BGM_HAMLET;
    st->has_outdoor_tod = true;
    st->zone_is_dark = tod_phase_is_dark(st->tod_phase);
    st->pip_visible = (st->ch2_step >= 3u || st->flag_has_familiar);
    st->has_sign = true;
    st->sign_tx = 12;
    st->sign_ty = 16;

    st->chest.active = true;
    st->chest.tx = 22;
    st->chest.ty = 18;
    st->chest.chest_bit = 7;
    st->chest.reward_kind = 1;

    set_npc(&st->npcs[0], 0, "Lantern Keeper", SPR_NPC_JASPER, 16, 13, DIR_DOWN, AURA_NONE);

    set_portal_rect(&st->portals[0], 0, 12, 1, 4, ZONE_EVERTALE_WORLD, 268, 182, 0, "Evertale Globe");
}

static void populate_zone_sunken_ruins(HearthState *st) {
    st->terrain_pal_id = ZPAL_HAMLET;
    st->bgm_id = BGM_HAMLET;
    st->has_outdoor_tod = true;
    st->zone_is_dark = tod_phase_is_dark(st->tod_phase);
    st->pip_visible = (st->ch2_step >= 3u || st->flag_has_familiar);
    st->has_sign = true;
    st->sign_tx = 11;
    st->sign_ty = 15;

    set_npc(&st->npcs[0], 0, "Antiquarian", SPR_NPC_ELDER, 21, 11, DIR_DOWN, AURA_NONE);

    set_portal_rect(&st->portals[0], 0, 11, 1, 4, ZONE_EVERTALE_WORLD, 264, 214, 0, "Evertale Globe");
}

static void populate_zone_hamlet(HearthState *st) {
    st->terrain_pal_id = ZPAL_HAMLET;
    st->bgm_id = BGM_HAMLET;
    st->has_windmill = true;

    if (st->story_stage == STORY_AGE5_FLASHBACK) {
        st->pip_visible = false;
        set_npc(&st->npcs[0], 0, "Mido", SPR_PET_MILO, 17, 13, DIR_RIGHT, AURA_NONE);
        set_npc(&st->npcs[1], 1, "Shadow Matron", SPR_NPC_SHADOW_GRAN, 22, 13, DIR_LEFT, AURA_NONE);
        st->npcs[1].active = false; /* Revealed by OP_SHOW_ACTOR during flashback */
        return;
    }

    st->has_outdoor_tod = true;
    st->zone_is_dark = tod_phase_is_dark(st->tod_phase);
    st->pip_visible = (st->ch2_step >= 3u || st->flag_has_familiar);
    st->has_waystone = true;
    st->waystone_tx = 8;
    st->waystone_ty = 17;
    st->has_sign = true;
    st->sign_tx = 16;
    st->sign_ty = 15;

    st->chest.active = true;
    st->chest.tx = 26;
    st->chest.ty = 6;
    st->chest.chest_bit = 0;
    st->chest.reward_kind = 0;

    st->fish_spot.active = true;
    st->fish_spot.tx = 19;
    st->fish_spot.ty = 18;
    st->fish_spot.cast_dx = 2;
    st->fish_spot.cast_dy = 0;

    set_npc(&st->npcs[0], 0, "Elder Wren", SPR_NPC_ELDER,  8, 11, DIR_DOWN, AURA_NONE);
    set_npc(&st->npcs[1], 1, "Clara",      SPR_NPC_CLARA, 13, 16, DIR_DOWN,
        st->flag_has_heart_vessel
            ? ((st->flag_has_courage || st->flag_guard_mended) ? AURA_MENDED : AURA_RADIANT_COURAGE)
            : AURA_NONE);
    set_npc(&st->npcs[2], 2, "Guard Bram", SPR_NPC_GUARD, 22, 13, DIR_LEFT,
        st->flag_has_heart_vessel
            ? (st->flag_guard_mended ? AURA_MENDED : AURA_HOLLOW_FEAR)
            : AURA_NONE);

    set_portal_rect(&st->portals[0],  0, 12, 1, 3, ZONE_EVERTALE_WORLD, 156, 178, 0, "Evertale Globe");
    set_portal(&st->portals[1],  6,  9, ZONE_HAMLET_MILL,    20, 19, 0, "Old Stone Windmill");
    set_portal(&st->portals[2], 13,  7, ZONE_ELDER_STUDY,    20, 19, 0, "Elder Wren's Study");

    if (st->flag_has_familiar) {
        set_field_enemy(&st->field_enemies[0], "Gloomcap",     SPR_ENEMY_GLOOMCAP,  ENCOUNTER_MEADOW_PACK, BIOME_MEADOW, false, 26, 15, DIR_LEFT, 30);
        set_field_enemy(&st->field_enemies[1], "Thornling",    SPR_ENEMY_THORNLING, ENCOUNTER_GLADE_DUO,   BIOME_MEADOW, false, 30, 10, DIR_DOWN, 55);
        set_field_enemy(&st->field_enemies[2], "Dusk Moth",    SPR_ENEMY_DUSK_MOTH, ENCOUNTER_GLADE_DUO,   BIOME_MEADOW, false, 31, 20, DIR_LEFT, 80);
        set_field_enemy(&st->field_enemies[3], "Briar Warden", SPR_BOSS_BRIAR,      ENCOUNTER_SHRINE_BOSS, BIOME_SHRINE, true,  38, 13, DIR_LEFT,  0);
        if (st->flag_boss_defeated) st->field_enemies[3].alive = false;
    }
}

static void populate_zone_whiskerburgh(HearthState *st) {
    st->terrain_pal_id = ZPAL_WHISKERBURGH;
    st->bgm_id = BGM_WHISKERBURGH;
    st->has_outdoor_tod = true;
    st->zone_is_dark = tod_phase_is_dark(st->tod_phase);
    st->pip_visible = (st->ch2_step >= 3u || st->flag_has_familiar);
    st->has_waystone = true;
    st->waystone_tx = 11;
    st->waystone_ty = 15;
    st->has_sign = true;
    st->sign_tx = 16;
    st->sign_ty = 13;

    st->chest.active = true;
    st->chest.tx = 35;
    st->chest.ty = 14;
    st->chest.chest_bit = 1;
    st->chest.reward_kind = 1;

    st->fish_spot.active = true;
    st->fish_spot.tx = 20;
    st->fish_spot.ty = 21;
    st->fish_spot.cast_dx = 0;
    st->fish_spot.cast_dy = 2;

    set_npc(&st->npcs[0], 0, "Mayor Brie",   SPR_NPC_MOUSE, 14,  9, DIR_DOWN, AURA_NONE);
    set_npc(&st->npcs[1], 1, "Barnaby Shop", SPR_NPC_MOUSE, 29,  9, DIR_DOWN, AURA_NONE);
    set_npc(&st->npcs[2], 2, "Angler Pippo", SPR_NPC_MOUSE, 22, 16, DIR_LEFT, AURA_NONE);

    set_portal_rect(&st->portals[0],  0, 12, 1, 3, ZONE_EVERTALE_WORLD, 284, 154, 0, "Evertale Globe");
    set_portal_rect(&st->portals[1], 21,  2, 2, 1, ZONE_SEWERS,          21, 23, STORY_SEWER_KEY, "Sunken Sewers");
    set_portal(&st->portals[2], 12,  8, ZONE_WHISKER_GUILD,   20, 19, 0, "Whisker Guildhall");
}

static void populate_zone_sewers(HearthState *st) {
    st->terrain_pal_id = ZPAL_SEWERS;
    st->bgm_id = BGM_SEWERS;
    st->zone_is_dark = true;
    st->pip_visible = true;
    st->has_waystone = true;
    st->waystone_tx = 23;
    st->waystone_ty = 21;
    st->has_sign = true;
    st->sign_tx = 20;
    st->sign_ty = 21;

    st->chest.active = true;
    st->chest.tx = 35;
    st->chest.ty = 20;
    st->chest.chest_bit = 2;
    st->chest.reward_kind = 2;

    st->fish_spot.active = true;
    st->fish_spot.tx = 10;
    st->fish_spot.ty = 20;
    st->fish_spot.cast_dx = 0;
    st->fish_spot.cast_dy = 2;

    set_portal_rect(&st->portals[0], 21, 25, 2, 1, ZONE_WHISKERBURGH, 21,  4, 0, "To Whiskerburgh");
    set_portal_rect(&st->portals[1], 21,  2, 2, 1, ZONE_BOARHOLD,     21, 23, STORY_MUCKMAW_DEFEATED, "Boarhold Sluice");

    set_field_enemy(&st->field_enemies[0], "Gutter Rat",   SPR_ENEMY_RAT,    ENCOUNTER_SEWER_PACK, BIOME_SEWER, false, 14, 11, DIR_RIGHT, 25);
    set_field_enemy(&st->field_enemies[1], "Mire Slime",   SPR_ENEMY_SLIME,  ENCOUNTER_SEWER_PACK, BIOME_SEWER, false, 29, 11, DIR_LEFT,  45);
    set_field_enemy(&st->field_enemies[2], "Sewer Rat",    SPR_ENEMY_RAT,    ENCOUNTER_SEWER_PACK, BIOME_SEWER, false, 15, 16, DIR_DOWN,  70);
    set_field_enemy(&st->field_enemies[3], "King Muckmaw", SPR_BOSS_MUCKMAW, ENCOUNTER_SEWER_BOSS, BIOME_SEWER, true,  21,  5, DIR_DOWN,   0);
    if (st->flag_muckmaw_defeated) st->field_enemies[3].alive = false;
}

static void populate_zone_boarhold(HearthState *st) {
    st->terrain_pal_id = ZPAL_BOARHOLD;
    st->bgm_id = BGM_BOARHOLD;
    st->has_outdoor_tod = true;
    st->zone_is_dark = tod_phase_is_dark(st->tod_phase);
    st->pip_visible = true;
    st->has_waystone = true;
    st->waystone_tx = 12;
    st->waystone_ty = 19;
    st->has_sign = true;
    st->sign_tx = 14;
    st->sign_ty = 15;

    st->chest.active = true;
    st->chest.tx = 7;
    st->chest.ty = 20;
    st->chest.chest_bit = 3;
    st->chest.reward_kind = 3;

    set_npc(&st->npcs[0], 0, "Merchant Porkins", SPR_NPC_PIG,  9,  9, DIR_DOWN, AURA_NONE);
    set_npc(&st->npcs[1], 1, "Captain Tusk",     SPR_NPC_PIG, 18,  9, DIR_DOWN,
        st->flag_has_heart_vessel
            ? (st->flag_captain_mended ? AURA_MENDED : AURA_HOLLOW_FEAR)
            : AURA_NONE);
    set_npc(&st->npcs[2], 2, "Squire Snout",     SPR_NPC_PIG, 24, 13, DIR_LEFT, AURA_NONE);

    set_portal_rect(&st->portals[0], 21, 25, 2, 1, ZONE_SEWERS, 21, 4, 0, "To Sewers");

    set_field_enemy(&st->field_enemies[0], "Boar Guard",    SPR_ENEMY_BOAR,    ENCOUNTER_BOAR_GUARD,    BIOME_BOARHOLD, false, 22, 17, DIR_LEFT, 35);
    set_field_enemy(&st->field_enemies[1], "Iron Halberd",  SPR_ENEMY_BOAR,    ENCOUNTER_BOAR_GUARD,    BIOME_BOARHOLD, false, 33, 10, DIR_DOWN, 60);
    set_field_enemy(&st->field_enemies[3], "Lord Ironfang", SPR_BOSS_IRONFANG, ENCOUNTER_IRONFANG_BOSS, BIOME_BOARHOLD, true,  37, 13, DIR_LEFT,  0);
    if (st->flag_ironfang_defeated) st->field_enemies[3].alive = false;
}

static void populate_zone_town_interior(HearthState *st, uint8_t zone_id) {
    uint8_t exit_zone = ZONE_ALDERBROOK;
    uint8_t ex = 6, ey = 10;

    st->terrain_pal_id = (zone_id == ZONE_BABANA_TENT) ? (uint8_t)ZPAL_DESERT : (uint8_t)ZPAL_COTTAGE_INTERIOR;
    st->pip_visible = (st->ch2_step >= 3u || st->flag_has_familiar);

    if (zone_id == ZONE_ALDER_DEPOT) {
        st->bgm_id = BGM_ALDERBROOK;
        exit_zone = ZONE_ALDERBROOK; ex = 6; ey = 10;
        set_npc(&st->npcs[0], 0, "Tinker Toby",    SPR_NPC_BARNABY,   16, 10, DIR_DOWN,  AURA_NONE);
        set_npc(&st->npcs[1], 1, "Clerk Pippa",    SPR_NPC_CLARA,     25, 12, DIR_LEFT,  AURA_NONE);
        set_npc(&st->npcs[2], 2, "Stoker Bram",    SPR_NPC_JASPER,    21, 15, DIR_UP,    AURA_NONE);
    } else if (zone_id == ZONE_ALDER_BAKERY) {
        st->bgm_id = BGM_ALDERBROOK;
        exit_zone = ZONE_ALDERBROOK; ex = 24; ey = 14;
        set_npc(&st->npcs[0], 0, "Kneader Rosie",  SPR_NPC_MAPLE,     17, 10, DIR_DOWN,  AURA_NONE);
        set_npc(&st->npcs[1], 1, "Grandpa Cider",  SPR_NPC_ELDER,     25, 15, DIR_LEFT,  AURA_NONE);
        set_npc(&st->npcs[2], 2, "Carver Finn",    SPR_NPC_TOWNSFOLK, 16, 16, DIR_RIGHT, AURA_NONE);
    } else if (zone_id == ZONE_HAMLET_MILL) {
        st->bgm_id = BGM_HAMLET;
        exit_zone = ZONE_HAMLET; ex = 6; ey = 10;
        set_npc(&st->npcs[0], 0, "Miller Grain",   SPR_NPC_BARNABY,   21, 10, DIR_DOWN,  AURA_NONE);
        set_npc(&st->npcs[1], 1, "Apprentice Fern",SPR_NPC_TOWNSFOLK, 16, 13, DIR_RIGHT, AURA_NONE);
        set_npc(&st->npcs[2], 2, "Scribe Whisker", SPR_NPC_MOUSE,     26, 14, DIR_LEFT,  AURA_NONE);
    } else if (zone_id == ZONE_ELDER_STUDY) {
        st->bgm_id = BGM_HAMLET;
        exit_zone = ZONE_HAMLET; ex = 13; ey = 8;
        set_npc(&st->npcs[0], 0, "Keeper Nessa",   SPR_NPC_MARA,      19, 11, DIR_DOWN,  AURA_NONE);
        set_npc(&st->npcs[1], 1, "Scholar Pippen", SPR_NPC_CORIN,     26, 12, DIR_LEFT,  AURA_NONE);
        set_npc(&st->npcs[2], 2, "Herb-Cat Moss",  SPR_PET_MILO,      16, 15, DIR_RIGHT, AURA_NONE);
    } else if (zone_id == ZONE_SUNHILL_BAKERY) {
        st->bgm_id = BGM_HAMLET;
        exit_zone = ZONE_SUNHILL_MARKET; ex = 11; ey = 19;
        set_npc(&st->npcs[0], 0, "Pastry Pipkin",  SPR_NPC_TESSA,     18, 10, DIR_DOWN,  AURA_NONE);
        set_npc(&st->npcs[1], 1, "Brewer Bramble", SPR_NPC_ELDER,     25, 15, DIR_LEFT,  AURA_NONE);
        set_npc(&st->npcs[2], 2, "Bard Lute",      SPR_NPC_TOWNSFOLK, 16, 16, DIR_RIGHT, AURA_NONE);
    } else if (zone_id == ZONE_SUNHILL_ARCHIVE) {
        st->bgm_id = BGM_HAMLET;
        exit_zone = ZONE_SUNHILL_MARKET; ex = 31; ey = 10;
        set_npc(&st->npcs[0], 0, "Mapper Lyra",    SPR_NPC_CLARA,     19, 11, DIR_DOWN,  AURA_NONE);
        set_npc(&st->npcs[1], 1, "Binder Orlo",    SPR_NPC_CORIN,     26, 11, DIR_LEFT,  AURA_NONE);
        set_npc(&st->npcs[2], 2, "Polisher Fynn",  SPR_NPC_TOWNSFOLK, 22, 15, DIR_UP,    AURA_NONE);
    } else if (zone_id == ZONE_WHISKER_GUILD) {
        st->bgm_id = BGM_WHISKERBURGH;
        exit_zone = ZONE_WHISKERBURGH; ex = 12; ey = 9;
        set_npc(&st->npcs[0], 0, "Master Gouda",   SPR_NPC_MOUSE,     21, 11, DIR_DOWN,  AURA_NONE);
        set_npc(&st->npcs[1], 1, "Tinker Nibbles", SPR_NPC_MOUSE,     16, 13, DIR_RIGHT, AURA_NONE);
        set_npc(&st->npcs[2], 2, "Tailor Velvet",  SPR_NPC_MOUSE,     26, 13, DIR_LEFT,  AURA_NONE);
    } else {
        st->bgm_id = BGM_DESERT;
        exit_zone = ZONE_BABANA_OASIS; ex = 9; ey = 10;
        set_npc(&st->npcs[0], 0, "Master Tariq",   SPR_NPC_SHIPWRIGHT,21, 10, DIR_DOWN,  AURA_NONE);
        set_npc(&st->npcs[1], 1, "Weaver Nadia",   SPR_NPC_TESSA,     16, 14, DIR_RIGHT, AURA_NONE);
        set_npc(&st->npcs[2], 2, "Dune-Bard Sami", SPR_NPC_CORIN,     26, 14, DIR_LEFT,  AURA_NONE);
    }

    set_portal_rect(&st->portals[0], 20, 20, 2, 1, exit_zone, ex, ey, 0, "Step Outside");
}

void hearth_enter_zone(HearthState *st, uint8_t zone_id, uint16_t tx, uint16_t ty) {
    if (zone_id >= ZONE_COUNT) zone_id = ZONE_EVERTALE_WORLD;
    st->zone_id = zone_id;
    st->has_dirty_tile = false;
#if defined(HEARTH_TARGET_SNES) || defined(SGDK_GCC)
    g_trig_cx = -1;
    g_trig_cy = -1;
    g_int_cx = -1;
    g_int_cy = -1;
    g_int_dir = 255u;
    g_int_rev = 255u;
    g_int_hit = -1;
#endif
    st->map_revision++;
    st->zone_banner_frames = 120;
    st->cam_override = false;
    st->atlas_open = false;
    st->hero_vx = 0;
    st->hero_vy = 0;
    if (zone_id == ZONE_EVERTALE_WORLD) {
        st->hero_fx = TO_FP((int16_t)((tx & 511u) * 16u + 8u));
        st->hero_fy = TO_FP((int16_t)((ty % HEARTH_GLOBE_H) * 16u + 8u));
    } else {
        st->hero_fx = TO_FP((int16_t)tx * 16 + 8);
        st->hero_fy = TO_FP((int16_t)ty * 16 + 8);
        st->active_vehicle = VEH_FOOT;
    }
    st->hero_safe_frames = 45;
    st->mido_chase_wp = 0u;
    st->mido_chase_wait = 22u;
    st->mido_chasing = false;

    clear_zone_entities(st);
    hearth_build_zone_map(zone_id, st->map_bg1, st->map_bg2, st->map_col, &st->map_w, &st->map_h);

    if (zone_id == ZONE_ALDERBROOK)            populate_zone_alderbrook(st);
    else if (zone_id == ZONE_ROWAN_HOME)       populate_zone_rowan_home(st);
    else if (zone_id == ZONE_ROWAN_UPSTAIRS)   populate_zone_rowan_upstairs(st);
    else if (zone_id == ZONE_WHISPERING_WOODS) populate_zone_whispering_woods(st);
    else if (zone_id == ZONE_HOLLOW_GLADE)     populate_zone_hollow_glade(st);
    else if (zone_id == ZONE_EVERTALE_WORLD)   populate_zone_evertale_world(st);
    else if (zone_id == ZONE_SUNHILL_MARKET)   populate_zone_sunhill_market(st);
    else if (zone_id == ZONE_CASTLE_GATE)      populate_zone_castle_gate(st);
    else if (zone_id == ZONE_BRAMBLE_EDGE)     populate_zone_bramble_edge(st);
    else if (zone_id == ZONE_SUNKEN_RUINS)     populate_zone_sunken_ruins(st);
    else if (zone_id == ZONE_TIMBER_PIER)      populate_zone_timber_pier(st);
    else if (zone_id == ZONE_CORAL_COVE)       populate_zone_coral_cove(st);
    else if (zone_id == ZONE_BABANA_OASIS)     populate_zone_babana_oasis(st);
    else if (zone_id == ZONE_WHISKERBURGH)     populate_zone_whiskerburgh(st);
    else if (zone_id == ZONE_SEWERS)           populate_zone_sewers(st);
    else if (zone_id == ZONE_BOARHOLD)         populate_zone_boarhold(st);
    else if (zone_id >= ZONE_ALDER_DEPOT && zone_id <= ZONE_BABANA_TENT)
                                               populate_zone_town_interior(st, zone_id);
    else if (zone_id == ZONE_ALDER_STATION)    populate_zone_alder_station(st);
    else if (zone_id == ZONE_ALDER_GRAVEYARD)  populate_zone_alder_graveyard(st);
    else if (zone_id == ZONE_DEEP_WOODS)       populate_zone_deep_woods(st);
    else if (zone_id == ZONE_MISTY_SWAMP)      populate_zone_misty_swamp(st);
    else if (zone_id == ZONE_WITCH_HOUSE)      populate_zone_witch_house(st);
    else                                       populate_zone_hamlet(st);

    refresh_active_entity_slots(st);
    reset_trail_to_hero(st);

    if (zone_id == ZONE_WHISPERING_WOODS && st->ch1_step == 6u) {
        st->ch1_step = 7u;
    }

    snap_cam_to_hero(st);
    build_ppu_packet(st);
}

void hearth_respawn_enemies(HearthState *st) {
    if (st->zone_id == ZONE_EVERTALE_WORLD && st->flag_has_familiar) {
        populate_globe_enemies_for_region(st, st->world_region_id);
    } else if (st->zone_id == ZONE_HAMLET && st->story_stage != STORY_AGE5_FLASHBACK && st->flag_has_familiar) {
        set_field_enemy(&st->field_enemies[0], "Gloomcap",     SPR_ENEMY_GLOOMCAP,  ENCOUNTER_MEADOW_PACK, BIOME_MEADOW, false, 26, 15, DIR_LEFT, 30);
        set_field_enemy(&st->field_enemies[1], "Thornling",    SPR_ENEMY_THORNLING, ENCOUNTER_GLADE_DUO,   BIOME_MEADOW, false, 30, 10, DIR_DOWN, 55);
        set_field_enemy(&st->field_enemies[2], "Dusk Moth",    SPR_ENEMY_DUSK_MOTH, ENCOUNTER_GLADE_DUO,   BIOME_MEADOW, false, 31, 20, DIR_LEFT, 80);
        set_field_enemy(&st->field_enemies[3], "Briar Warden", SPR_BOSS_BRIAR,      ENCOUNTER_SHRINE_BOSS, BIOME_SHRINE, true,  38, 13, DIR_LEFT,  0);
    } else if (st->zone_id == ZONE_SEWERS) {
        set_field_enemy(&st->field_enemies[0], "Gutter Rat",   SPR_ENEMY_RAT,    ENCOUNTER_SEWER_PACK, BIOME_SEWER, false, 14, 11, DIR_RIGHT, 25);
        set_field_enemy(&st->field_enemies[1], "Mire Slime",   SPR_ENEMY_SLIME,  ENCOUNTER_SEWER_PACK, BIOME_SEWER, false, 29, 11, DIR_LEFT,  45);
        set_field_enemy(&st->field_enemies[2], "Sewer Rat",    SPR_ENEMY_RAT,    ENCOUNTER_SEWER_PACK, BIOME_SEWER, false, 15, 16, DIR_DOWN,  70);
        set_field_enemy(&st->field_enemies[3], "King Muckmaw", SPR_BOSS_MUCKMAW, ENCOUNTER_SEWER_BOSS, BIOME_SEWER, true,  21,  5, DIR_DOWN,   0);
    } else if (st->zone_id == ZONE_BOARHOLD) {
        set_field_enemy(&st->field_enemies[0], "Boar Guard",    SPR_ENEMY_BOAR,    ENCOUNTER_BOAR_GUARD,    BIOME_BOARHOLD, false, 22, 17, DIR_LEFT, 35);
        set_field_enemy(&st->field_enemies[1], "Iron Halberd",  SPR_ENEMY_BOAR,    ENCOUNTER_BOAR_GUARD,    BIOME_BOARHOLD, false, 33, 10, DIR_DOWN, 60);
        set_field_enemy(&st->field_enemies[3], "Lord Ironfang", SPR_BOSS_IRONFANG, ENCOUNTER_IRONFANG_BOSS, BIOME_BOARHOLD, true,  37, 13, DIR_LEFT,  0);
    }
    refresh_active_entity_slots(st);
}

/* ============================================================================
 * 7-ACT OPENING CINEMA & MID-CHAPTER STORY CG DIRECTOR
 * ============================================================================ */
static const HearthCinemaBeat *get_cinema_script(uint8_t script_id, uint8_t *out_count) {
    if (script_id == 1u) { *out_count = (uint8_t)HEARTH_CG_ATTIC_COUNT;         return HEARTH_CG_ATTIC_SCRIPT; }
    if (script_id == 2u) { *out_count = (uint8_t)HEARTH_CG_DREAM_COUNT;         return HEARTH_CG_DREAM_SCRIPT; }
    if (script_id == 3u) { *out_count = (uint8_t)HEARTH_CG_OAK_COUNT;           return HEARTH_CG_OAK_SCRIPT; }
    if (script_id == 4u) { *out_count = (uint8_t)HEARTH_CG_WORLD_ARRIVAL_CNT;   return HEARTH_CG_WORLD_ARRIVAL_SCRIPT; }
    if (script_id == 5u) { *out_count = (uint8_t)HEARTH_CG_STATION_COUNT;       return HEARTH_CG_STATION_SCRIPT; }
    if (script_id == 6u) { *out_count = (uint8_t)HEARTH_CG_GRAVEYARD_COUNT;     return HEARTH_CG_GRAVEYARD_SCRIPT; }
    if (script_id == 7u) { *out_count = (uint8_t)HEARTH_CG_SILVERFALL_COUNT;    return HEARTH_CG_SILVERFALL_SCRIPT; }
    if (script_id == 8u) { *out_count = (uint8_t)HEARTH_CG_SWAMP_WITCH_COUNT;   return HEARTH_CG_SWAMP_WITCH_SCRIPT; }
    *out_count = (uint8_t)HEARTH_CINEMA_BEAT_COUNT;
    return HEARTH_CINEMA_SCRIPT;
}

static void apply_cinema_beat(HearthState *st, uint8_t beat_idx, bool plate_changed) {
    HearthIntroState *in = &st->intro;
    const HearthCinemaBeat *scr;
    const HearthCinemaBeat *b;
    uint8_t bcnt = 0u;
    scr = get_cinema_script(in->script_id, &bcnt);
    in->beat_count = bcnt;
    if (beat_idx >= bcnt) beat_idx = (uint8_t)(bcnt - 1u);
    b = &scr[beat_idx];
    in->beat = beat_idx;
    in->scene = b->plate_id;
    in->act_num = b->act_num;
    in->bgm_id = b->bgm_id;
    in->cam_mode = b->cam_mode;
    in->fx_mode = b->fx_mode;
    in->title = b->act_title;
    in->speaker = b->speaker;
    in->line1 = b->line1;
    in->line2 = b->line2;
    in->timer = 0;
    in->auto_hold = 0;
    in->chars = 0;
    if (plate_changed) {
        in->plate_timer = 0;
        in->fade = 15;
        in->fade_dir = 1u; /* Fade in smoothly from matte black */
        if (b->plate_id == CG_SHADOW_GRANDMA || b->plate_id == CG_SHADOW_GRANDMA_B) {
            st->shake_frames = 22;
            st->shake_intensity = 3;
            st->flash_level = (b->plate_id == CG_SHADOW_GRANDMA_B) ? 13 : 10;
            push_sfx(st, SFX_BATTLE_SWOOP);
        } else if (b->plate_id == CG_HOLLOW_OAK_AWAKENS || b->plate_id == CG_PORTAL_REACH) {
            st->flash_level = 6;
            push_sfx(st, SFX_HEART_GIVE);
        } else if (b->plate_id == CG_PORTAL_STEP) {
            st->flash_level = 7;
            push_sfx(st, SFX_VORTEX);
        } else if (b->plate_id == CG_PORTAL_VORTEX) {
            st->flash_level = 10;
            st->shake_frames = 18;
            st->shake_intensity = 2;
            push_sfx(st, SFX_VORTEX);
        }
    }
}

static void frame_title_camera(HearthState *st) {
    uint16_t w, h;
    uint8_t lim;
    int16_t tx, ty;
    int16_t mw = (int16_t)(st->map_w ? st->map_w : (uint8_t)HEARTH_MAP_W);
    int16_t mh = (int16_t)(st->map_h ? st->map_h : (uint8_t)HEARTH_MAP_H);
    get_ppu_dims(st, &w, &h, &lim);
    tx = iclamp16((int16_t)(18 * 16 - (int16_t)(w >> 1)), 0, (int16_t)(mw * 16 - (int)w));
    ty = iclamp16((int16_t)(9 * 16 - (int16_t)(h >> 1)), 0, (int16_t)(mh * 16 - (int)h));
    st->cam_fx = TO_FP(tx);
    st->cam_fy = TO_FP(ty);
}

static void launch_cinema_mode(HearthState *st, uint8_t script_id, bool launch_story) {
    st->mode = MODE_INTRO;
    st->battle.active = false;
    st->dialogue.active = false;
    st->shop.active = false;
    st->fishing.active = false;
    st->cam_override = false;
    st->intro.script_id = script_id;
    st->intro.auto_play = (script_id == 0u); /* Opening Cinema self-advances seamlessly like a 90s anime OP! */
    st->intro.launch_story = launch_story;
    st->intro.fade = 15;
    st->intro.fade_dir = 1u;
    apply_cinema_beat(st, 0u, true);
    if (script_id == 0u) frame_title_camera(st);
    build_ppu_packet(st);
}

static void finish_cinema_mode(HearthState *st, bool play_sfx) {
    uint8_t sid = st->intro.script_id;
    st->intro.fade = 0;
    st->intro.fade_dir = 0;
    if (sid == 1u) {
        /* Attic Keepsake CG finished -> Dusk settles, Milo's Bell found! */
        st->has_milo_bell = true;
        set_tod_phase_quarter(st, TOD_DUSK);
        st->tod_locked = false;
        if (st->ch1_step < 4u) st->ch1_step = 4u;
        st->mode = MODE_EXPLORE;
        st->warp_fade = 12;
        if (st->zone_id == ZONE_ROWAN_UPSTAIRS) populate_zone_rowan_upstairs(st);
        else populate_zone_rowan_home(st);
        if (play_sfx) push_sfx(st, SFX_CONFIRM);
        build_ppu_packet(st);
        return;
    }
    if (sid == 2u) {
        /* Pip Dream Return CG finished -> Moonlit Night awakens Rowan beside his bed (story-locked at Night!) */
        set_tod_phase_quarter(st, TOD_NIGHT);
        st->tod_locked = true;
        if (st->ch1_step < 6u) {
            st->ch1_step = 6u;
            st->mido_chase_stage = 0u;
        }
        st->mode = MODE_EXPLORE;
        hearth_enter_zone(st, ZONE_ROWAN_HOME, 16, 15);
        st->hero_dir = DIR_RIGHT;
        st->warp_fade = 14;
        if (play_sfx) push_sfx(st, SFX_CONFIRM);
        build_ppu_packet(st);
        return;
    }
    if (sid == 3u) {
        /* Hollow Oak Awakens CG -> Chain into the sweeping Evertale Continent Vista CG! */
        st->story_stage = STORY_EVERTALE_AWAKENED;
        st->ch1_step = 8u;
        st->tod_locked = false;
        hearth_start_story_cg(st, 4u);
        return;
    }
    if (sid == 4u) {
        /* Continent of Evertale Vista CG -> Step onto the peaceful Evertale Open World Map! */
        st->story_stage = STORY_EVERTALE_AWAKENED;
        st->ch1_step = 8u;
        st->ch2_step = 0u;
        set_tod_phase_quarter(st, TOD_MORNING);
        st->tod_locked = false;
        st->flag_has_wand = false;
        st->flag_has_familiar = false;
        st->flag_has_heart_vessel = false;
        st->pip_visible = false;
        st->mode = MODE_EXPLORE;
        hearth_enter_zone(st, ZONE_EVERTALE_WORLD, 146, 218);
        st->hero_dir = DIR_UP;
        st->warp_fade = 14;
        if (play_sfx) push_sfx(st, SFX_CONFIRM);
        build_ppu_packet(st);
        return;
    }
    if (sid >= 5u && sid <= 8u) {
        /* Alderbrook Expansion Painted Vista CG finished -> return smoothly to explore in current zone! */
        st->alder_cg_seen_mask |= (uint8_t)(1u << (sid - 5u));
        st->mode = MODE_EXPLORE;
        st->warp_fade = 12;
        if (play_sfx) push_sfx(st, SFX_CONFIRM);
        build_ppu_packet(st);
        return;
    }

    if (st->intro.launch_story) {
        /* Opening Cinema -> Chapter 1 Dawn inside Rowan & Grandma Mara's Cottage! */
        st->story_stage = STORY_AGE10_ALDERBROOK;
        set_tod_phase_quarter(st, TOD_MORNING);
        st->tod_locked = false;
        st->ch1_step = 0u;
        st->ch2_step = 0u;
        st->ch1_errands_mask = 0u;
        st->woods_shrines_mask = 0u;
        st->planks_found_mask = 0u;
        st->alder_cg_seen_mask = 0u;
        st->swamp_herbs_mask = 0u;
        st->active_vehicle = VEH_FOOT;
        st->vehicle_unlocked_mask = 0u;
        st->atlas_open = false;
        st->deep_sea_hint_shown = false;
        st->designer_sandbox = false;
        st->has_milo_bell = false;
        st->flag_has_wand = false;
        st->flag_has_familiar = false;
        st->flag_has_heart_vessel = false;
        st->flag_has_courage = false;
        st->flag_guard_mended = false;
        st->flag_sewer_key = false;
        st->flag_captain_mended = false;
        st->flag_muckmaw_defeated = false;
        st->flag_ironfang_defeated = false;
        st->flag_boss_defeated = false;
        st->flashback_triggered = true;
        st->mode = MODE_EXPLORE;
        st->intro.launch_story = false;
        hearth_enter_zone(st, ZONE_ROWAN_HOME, 16, 15);
        st->hero_dir = DIR_RIGHT;
        st->warp_fade = 14;
        if (play_sfx) push_sfx(st, SFX_CONFIRM);
        build_ppu_packet(st);
    } else {
        st->mode = MODE_TITLE;
        st->title_cursor = 0;
        st->title_intro_tick = (uint8_t)HEARTH_TITLE_INTRO_DONE;
        frame_title_camera(st);
        if (play_sfx) push_sfx(st, SFX_CONFIRM);
        build_ppu_packet(st);
    }
}

void hearth_start_intro(HearthState *st) {
    launch_cinema_mode(st, 0u, false);
}

void hearth_start_story_cg(HearthState *st, uint8_t script_id) {
    launch_cinema_mode(st, script_id, false);
}

void hearth_skip_intro(HearthState *st) {
    finish_cinema_mode(st, true);
}

void hearth_toggle_cinema_auto(HearthState *st) {
    st->intro.auto_play = !st->intro.auto_play;
    st->intro.auto_hold = 0;
    push_sfx(st, SFX_CURSOR);
}

static void request_cinema_advance(HearthState *st) {
    HearthIntroState *in = &HS.intro;
    uint8_t bcnt = 0u;
    const HearthCinemaBeat *scr = get_cinema_script(in->script_id, &bcnt);
    if ((uint8_t)(in->beat + 1u) < bcnt) {
        const HearthCinemaBeat *cur = &scr[in->beat];
        const HearthCinemaBeat *nxt = &scr[in->beat + 1u];
        if (cur->plate_id == (uint8_t)CG_SHADOW_GRANDMA && nxt->plate_id == (uint8_t)CG_SHADOW_GRANDMA_B) {
            /* Crisp anime lightning hard-cut into Shadow Grandma lunge cel (no fade-to-black lag!) */
            apply_cinema_beat(st, (uint8_t)(in->beat + 1u), false);
            in->plate_timer = 0;
            in->fade = 0u;
            in->fade_dir = 0u;
            HS.flash_level = 13;
            HS.shake_frames = 22;
            HS.shake_intensity = 3;
            push_sfx(st, SFX_BATTLE_SWOOP);
        } else if (cur->plate_id != nxt->plate_id || cur->act_num != nxt->act_num) {
            in->fade_dir = 2u;
        } else {
            apply_cinema_beat(st, (uint8_t)(in->beat + 1u), false);
        }
    } else {
        in->fade_dir = 2u;
    }
}

static void step_intro_cutscene(HearthState *st, uint16_t just_pressed) {
    HearthIntroState *in = &HS.intro;
    uint16_t total_chars;
    uint8_t bcnt = 0u;
    const HearthCinemaBeat *scr;
    const HearthCinemaBeat *cur_beat;

    if (just_pressed & PAD_START) {
        hearth_skip_intro(st);
        return;
    }
    if (just_pressed & PAD_Y) {
        hearth_toggle_cinema_auto(st);
    }

    in->timer++;
    in->plate_timer++;
    scr = get_cinema_script(in->script_id, &bcnt);

    /* Smooth fade-out transition between plates or at cinema end */
    if (in->fade_dir == 2u) {
        if ((in->timer & 1u) == 0u || (just_pressed & (PAD_A | PAD_B))) {
            if (in->fade < 15u) {
                in->fade++;
            } else {
                if ((uint8_t)(in->beat + 1u) < bcnt) {
                    apply_cinema_beat(st, (uint8_t)(in->beat + 1u), true);
                } else {
                    finish_cinema_mode(st, false);
                }
            }
        }
        return;
    }

    /* Smooth fade-in from matte black on new plate */
    if (in->fade_dir == 1u) {
        if ((in->timer & 1u) == 0u) {
            if (in->fade > 0u) in->fade--;
            else in->fade_dir = 0u;
        }
    } else {
        in->fade = 0u;
    }

    total_chars = (uint16_t)(str_len16(in->line1) + str_len16(in->line2));
    cur_beat = &scr[(in->beat < bcnt) ? in->beat : 0u];

    /* Dedicated full-screen 60fps Mode 7 First-Person Portal Warp sequence:
     *   Opening Intro (script_id == 0): Extended 3-phase ~18.0s (1080f) epic portal flight!
     *   Gameplay Awakening (script_id == 3): Brisk ~5.5s (330f) warp into Evertale! */
    if (in->scene == (uint8_t)CG_PORTAL_VORTEX) {
        uint16_t v_dur = (in->script_id == 0u) ? 1080u : 330u;
        if (in->script_id == 0u) {
            if (in->plate_timer == 200u || in->plate_timer == 420u ||
                in->plate_timer == 640u || in->plate_timer == 840u) {
                HS.flash_level = (in->plate_timer == 420u || in->plate_timer == 840u) ? 9 : 6;
                HS.shake_frames = 12;
                HS.shake_intensity = (in->plate_timer >= 640u) ? 2 : 1;
                push_sfx(st, SFX_VORTEX);
            } else if (in->plate_timer == 1040u) {
                HS.flash_level = 15;
                HS.shake_frames = 16;
                HS.shake_intensity = 2;
                push_sfx(st, SFX_VORTEX);
                push_sfx(st, SFX_HEART_GIVE);
            }
        } else {
            if (in->plate_timer == 140u) {
                HS.flash_level = 7;
                HS.shake_frames = 10;
                HS.shake_intensity = 1;
                push_sfx(st, SFX_VORTEX);
            } else if (in->plate_timer == 295u) {
                HS.flash_level = 15;
                HS.shake_frames = 12;
                HS.shake_intensity = 2;
                push_sfx(st, SFX_VORTEX);
                push_sfx(st, SFX_HEART_GIVE);
            }
        }
        if ((just_pressed & (PAD_A | PAD_B)) && in->plate_timer >= 36u) {
            push_sfx(st, SFX_CONFIRM);
            request_cinema_advance(st);
            return;
        }
        if (in->plate_timer >= v_dur) {
            request_cinema_advance(st);
        }
        return;
    }

    /* Auto-paced Emerald Dragon-style 2-cel anime Visual Scene (~1-minute full portal experience):
     *   Shot 1 (CG_PORTAL_REACH -> CG_PORTAL_REACH_B): ~14.5s (870f) — Eyes widen, scarf whips, Mido leaps!
     *   Shot 2 (CG_PORTAL_STEP  -> CG_PORTAL_STEP_B) : ~15.5s (930f) — Hand touches portal, light beams burst! */
    if (in->scene == (uint8_t)CG_PORTAL_REACH || in->scene == (uint8_t)CG_PORTAL_REACH_B) {
        if (in->fade <= 4u && in->chars < total_chars && ((in->timer & 1u) == 0u)) {
            in->chars++;
            if ((in->chars % 5u) == 0u) push_sfx(st, cur_beat->voice_sfx);
        }
        if (in->scene == (uint8_t)CG_PORTAL_REACH && in->plate_timer == 320u) {
            in->scene = (uint8_t)CG_PORTAL_REACH_B;
            HS.flash_level = 7;
            push_sfx(st, SFX_EMOTE);
        } else if (in->plate_timer == 580u) {
            HS.flash_level = 5;
            push_sfx(st, SFX_HEART_GIVE);
        }
        if (((just_pressed & (PAD_A | PAD_B)) && in->plate_timer >= 36u) || in->plate_timer >= 870u) {
            /* Crisp anime hard-cut straight into Shot 2 (hand close-up) with zero fade-to-black lag! */
            apply_cinema_beat(st, (uint8_t)(in->beat + 1u), false);
            in->plate_timer = 0;
            in->fade = 0u;
            in->fade_dir = 0u;
            HS.flash_level = 9;
            push_sfx(st, SFX_CONFIRM);
        }
        return;
    }
    if (in->scene == (uint8_t)CG_PORTAL_STEP || in->scene == (uint8_t)CG_PORTAL_STEP_B) {
        uint16_t swap_f = (in->script_id == 0u) ? 340u : 120u;
        uint16_t end_f  = (in->script_id == 0u) ? 930u : 280u;
        if (in->fade <= 4u && in->chars < total_chars && ((in->timer & 1u) == 0u)) {
            in->chars++;
            if ((in->chars % 5u) == 0u) push_sfx(st, cur_beat->voice_sfx);
        }
        if (in->scene == (uint8_t)CG_PORTAL_STEP && in->plate_timer == swap_f) {
            in->scene = (uint8_t)CG_PORTAL_STEP_B;
            HS.flash_level = 13;
            HS.shake_frames = 18;
            HS.shake_intensity = 2;
            push_sfx(st, SFX_HEART_GIVE);
        } else if (in->script_id == 0u && in->plate_timer == 640u) {
            HS.flash_level = 8;
            HS.shake_frames = 10;
            HS.shake_intensity = 1;
            push_sfx(st, SFX_VORTEX);
        } else if (in->plate_timer == (uint16_t)(end_f - 35u)) {
            HS.flash_level = 15;
            push_sfx(st, SFX_VORTEX);
        }
        if (((just_pressed & (PAD_A | PAD_B)) && in->plate_timer >= 36u) || in->plate_timer >= end_f) {
            request_cinema_advance(st);
        }
        return;
    }

    if (just_pressed & (PAD_A | PAD_B)) {
        if (in->fade > 3u) {
            in->fade = 0u;
            in->fade_dir = 0u;
        } else if (in->chars < total_chars) {
            in->chars = total_chars;
            in->auto_hold = 0;
            push_sfx(st, SFX_CURSOR);
        } else {
            push_sfx(st, SFX_CONFIRM);
            request_cinema_advance(st);
        }
        return;
    }

    /* Unhurried storybook typewriter once plate has mostly faded in */
    if (in->fade <= 4u && in->chars < total_chars && ((in->timer & 1u) == 0u)) {
        in->chars++;
        if ((in->chars % 5u) == 0u) {
            push_sfx(st, cur_beat->voice_sfx);
        }
    }

    /* Optional leisurely auto-advance mode (~4.0s reading hold after text completes) */
    if (in->auto_play && in->fade == 0u && in->chars >= total_chars) {
        in->auto_hold++;
        if (in->auto_hold >= 240u) {
            request_cinema_advance(st);
        }
    }
}

const char *hearth_get_objective_text(const HearthState *st) {
    if (st->story_stage < STORY_EVERTALE_AWAKENED) {
        if (st->ch1_step == 0u) return "Talk to Grandma Mara downstairs";
        if (st->ch1_step == 1u) return "Run Mara's errands for Maple and Barnaby";
        if (st->ch1_step == 2u) return "Head back to Grandma Mara";
        if (st->ch1_step == 3u) return "Check the cedar chest in the attic";
        if (st->ch1_step == 4u) return "Show the bell to Grandma Mara";
        if (st->ch1_step == 5u) return "Get some sleep";
        if (st->ch1_step == 6u) return "Follow Mido into Whispering Woods";
        if ((st->woods_shrines_mask & 7u) != 7u) return "Light the three trail lanterns";
        return "Go north to the Hollow Oak";
    }
    if (st->story_stage == STORY_EVERTALE_AWAKENED) {
        if (st->ch2_step == 0u) return "Ask around Sunhill for Mido";
        if (st->ch2_step == 1u) return "Find Archivist Corin on the upper terrace";
        if (st->ch2_step == 2u) return "Meet Mido by the fountain";
        if (!st->flag_has_familiar) return "Head east to Bramblewood Crossing";
        if ((st->vehicle_unlocked_mask & VEH_MASK_RAFT) == 0u) {
            if (st->ch2_step < 5u) return "Speak with Shipwright Orin at Timber Pier";
            return "Gather three cedar planks along the beach";
        }
        if (st->ch2_step < 7u) return "Cross the shallows toward Coral Cove and Babana";
        return "Search for word of an ocean-going ship";
    }
    if (st->story_stage == STORY_SEWER_KEY) return "Check the sewer grate north of Whiskerburgh";
    if (st->story_stage == STORY_MUCKMAW_DEFEATED) return "Cross into Boarhold Citadel";
    return "Follow the trail across Evertale";
}

void hearth_init(HearthState *st) {
    hearth_memset(st, 0, (uint16_t)sizeof(*st));
    hearth_default_tuning(&st->tuning);
    hearth_prng_seed(&st->prng, (uint16_t)0x5EEDu);
    init_party(st);

    /* Boot cleanly onto the Title Screen framed over redesigned Autumn Alderbrook */
    st->story_stage = STORY_AGE10_ALDERBROOK;
    set_tod_phase_quarter(st, TOD_AFTERNOON);
    st->tod_locked = false;
    st->flag_has_wand = false;
    g_last_region_macro = 0xFFFFu;
    hearth_enter_zone(st, ZONE_ALDERBROOK, 18, 14);
    st->zone_banner_frames = 0;
    st->mode = MODE_TITLE;
    st->title_phase = (uint8_t)TITLE_PHASE_PRESS_START;
    st->title_cursor = 0;
    st->title_intro_tick = 0u;
    st->credits_scroll = 0;
    st->intro.fade = 0;
    st->intro.fade_dir = 0;
    frame_title_camera(st);
    build_ppu_packet(st);
}

static uint32_t hearth_save_checksum(const HearthSaveSlot *slot) {
    const uint8_t *bytes = (const uint8_t *)slot;
    uint32_t h = 2166136261u;
    uint16_t i;
    /* Hash everything after magic/version/payload_bytes/checksum (offset 12..sizeof) */
    for (i = 12u; i < (uint16_t)sizeof(HearthSaveSlot); i++) {
        h ^= (uint32_t)bytes[i];
        h = (uint32_t)(h * 16777619u);
    }
    return h;
}

bool hearth_can_save_here(const HearthState *st) {
    if (st->designer_sandbox) return false;
    if (st->mode != MODE_EXPLORE && st->mode != MODE_SAVE_MENU && st->mode != MODE_PAUSE_MENU) return false;
    if (st->is_world_map) return true;
    return st->has_waystone;
}

bool hearth_can_save_menu_here(const HearthState *st) {
    return (!st->designer_sandbox && st->is_world_map);
}

static void mark_bestiary_sprite(HearthState *st, uint8_t sprite_id) {
    uint8_t i;
    for (i = 0u; i < (uint8_t)HEARTH_BESTIARY_COUNT; i++) {
        if (HEARTH_BESTIARY_TABLE[i].sprite_id == sprite_id) {
            st->bestiary_caught_mask |= (uint16_t)(1u << i);
            return;
        }
    }
}

static void sync_menu_progress(HearthState *st) {
    uint8_t i;
    st->eq_wand_mask |= 1u;
    st->eq_cloak_mask |= 1u;
    st->eq_charm_mask |= 1u;
    if (st->flag_has_wand || st->designer_sandbox) {
        st->spells_unlocked_mask |= (uint16_t)((1u << 0) | (1u << 1));
    }
    if (st->flag_has_heart_vessel) {
        st->spells_unlocked_mask |= (uint16_t)((1u << 2) | (1u << 3));
    }
    if (st->story_stage >= STORY_EVERTALE_AWAKENED || st->ch2_step >= 1u) {
        st->spells_unlocked_mask |= (uint16_t)((1u << 4) | (1u << 7));
    }
    if (st->hero_level >= 3u) st->spells_unlocked_mask |= (uint16_t)(1u << 5);
    if (st->hero_level >= 5u || st->flag_muckmaw_defeated) st->spells_unlocked_mask |= (uint16_t)(1u << 6);

    if (st->flag_has_courage) st->heart_locket_mask |= 1u;
    else st->heart_locket_mask = (uint8_t)(st->heart_locket_mask & (uint8_t)(~1u));

    if (st->flag_has_familiar) {
        for (i = 1u; i < st->party_count && i < (uint8_t)HEARTH_MAX_PARTY; i++) {
            mark_bestiary_sprite(st, st->party[i].sprite_id);
        }
    }
}

void hearth_apply_rowan_equip(HearthState *st) {
    uint8_t wi = (st->eq_wand < (uint8_t)HEARTH_EQUIP_TIERS) ? st->eq_wand : 0u;
    uint8_t ci = (st->eq_cloak < (uint8_t)HEARTH_EQUIP_TIERS) ? st->eq_cloak : 0u;
    uint8_t hi = (st->eq_charm < (uint8_t)HEARTH_EQUIP_TIERS) ? st->eq_charm : 0u;
    const HearthEquipInfo *w = &HEARTH_EQUIP_TABLE[wi];
    const HearthEquipInfo *c = &HEARTH_EQUIP_TABLE[4u + ci];
    const HearthEquipInfo *h = &HEARTH_EQUIP_TABLE[8u + hi];
    int8_t natk = (int8_t)(w->atk + c->atk + h->atk);
    int8_t ndef = (int8_t)(w->def + c->def + h->def);
    int8_t nhp  = (int8_t)(w->hp  + c->hp  + h->hp);
    int8_t nmp  = (int8_t)(w->mp  + c->mp  + h->mp);
    HearthPartyMember *r = &st->party[0];

    r->atk    = (int16_t)(r->atk    + (int16_t)(natk - st->eq_applied_atk));
    r->def    = (int16_t)(r->def    + (int16_t)(ndef - st->eq_applied_def));
    r->max_hp = (int16_t)(r->max_hp + (int16_t)(nhp  - st->eq_applied_hp));
    r->max_mp = (int16_t)(r->max_mp + (int16_t)(nmp  - st->eq_applied_mp));
    if (nhp > st->eq_applied_hp && r->hp > 0) r->hp = (int16_t)(r->hp + (int16_t)(nhp - st->eq_applied_hp));
    if (nmp > st->eq_applied_mp) r->mp = (int16_t)(r->mp + (int16_t)(nmp - st->eq_applied_mp));
    if (r->hp > r->max_hp) r->hp = r->max_hp;
    if (r->mp > r->max_mp) r->mp = r->max_mp;
    st->eq_applied_atk = natk;
    st->eq_applied_def = ndef;
    st->eq_applied_hp  = nhp;
    st->eq_applied_mp  = nmp;
}

void hearth_open_pause_menu(HearthState *st) {
    sync_menu_progress(st);
    st->atlas_open = false;
    st->dialogue.active = false;
    st->menu.msg_timer = 0u;
    st->menu.open_timer = 0u;
    st->menu.tab_timer = 0u;
    st->menu.anim_tick = 0u;
    st->menu.msg[0] = '\0';
    st->mode = MODE_PAUSE_MENU;
    push_sfx(st, SFX_CONFIRM);
    build_ppu_packet(st);
}

void hearth_close_pause_menu(HearthState *st) {
    st->menu.msg_timer = 0u;
    st->mode = MODE_EXPLORE;
    push_sfx(st, SFX_CANCEL);
    build_ppu_packet(st);
}

void hearth_save_pack(const HearthState *st, HearthSaveSlot *out_slot) {
    uint16_t flags = 0u;
    uint8_t i;
    hearth_memset(out_slot, 0, (uint16_t)sizeof(HearthSaveSlot));
    out_slot->magic = (uint32_t)HEARTH_SAVE_MAGIC;
    out_slot->version = (uint16_t)HEARTH_SAVE_VERSION;
    out_slot->payload_bytes = (uint16_t)sizeof(HearthSaveSlot);

    out_slot->zone_id = st->zone_id;
    out_slot->hero_dir = st->hero_dir;
    out_slot->hero_tx = (uint16_t)(FP_PX(st->hero_fx) >> 4);
    out_slot->hero_ty = (uint16_t)(FP_PX(st->hero_fy) >> 4);
    out_slot->world_region_id = st->world_region_id;
    out_slot->active_vehicle = st->active_vehicle;
    out_slot->vehicle_unlocked_mask = st->vehicle_unlocked_mask;
    out_slot->time_of_day = st->time_of_day;
    out_slot->tod_phase = st->tod_phase;
    out_slot->tod_locked = st->tod_locked ? 1u : 0u;
    out_slot->story_stage = st->story_stage;

    out_slot->ch1_step = st->ch1_step;
    out_slot->ch2_step = st->ch2_step;
    out_slot->ch1_errands_mask = st->ch1_errands_mask;
    out_slot->woods_shrines_mask = st->woods_shrines_mask;
    out_slot->alder_cg_seen_mask = st->alder_cg_seen_mask;
    out_slot->swamp_herbs_mask = st->swamp_herbs_mask;
    out_slot->mido_chase_stage = st->mido_chase_stage;
    out_slot->has_milo_bell = st->has_milo_bell ? 1u : 0u;
    out_slot->flashback_triggered = st->flashback_triggered ? 1u : 0u;
    out_slot->has_master_lure = st->has_master_lure ? 1u : 0u;

    if (st->flag_has_courage)       flags |= (uint16_t)(1u << 0);
    if (st->flag_guard_mended)      flags |= (uint16_t)(1u << 1);
    if (st->flag_chest_opened)      flags |= (uint16_t)(1u << 2);
    if (st->flag_elder_seen)        flags |= (uint16_t)(1u << 3);
    if (st->flag_boss_defeated)     flags |= (uint16_t)(1u << 4);
    if (st->flag_has_wand)          flags |= (uint16_t)(1u << 5);
    if (st->flag_has_familiar)      flags |= (uint16_t)(1u << 6);
    if (st->flag_has_heart_vessel)  flags |= (uint16_t)(1u << 7);
    if (st->flag_sewer_key)         flags |= (uint16_t)(1u << 8);
    if (st->flag_captain_mended)    flags |= (uint16_t)(1u << 9);
    if (st->flag_muckmaw_defeated)  flags |= (uint16_t)(1u << 10);
    if (st->flag_ironfang_defeated) flags |= (uint16_t)(1u << 11);
    out_slot->flags_bitmask = flags;
    out_slot->chests_opened_mask = st->chests_opened_mask;
    for (i = 0u; i < 6u; i++) out_slot->side_quests[i] = st->side_quests[i];

    out_slot->guilders = st->guilders;
    out_slot->hero_exp = st->hero_exp;
    out_slot->exp_to_next = st->exp_to_next;
    out_slot->play_minutes = st->play_minutes;
    out_slot->fish_total_caught = st->fish_total_caught;
    out_slot->hero_level = st->hero_level;
    out_slot->party_count = st->party_count;
    out_slot->active_slot = st->active_slot;
    out_slot->tamed_count = st->tamed_count;
    out_slot->potions = st->potions;
    out_slot->star_drops = st->star_drops;
    out_slot->snacks = st->snacks;
    out_slot->babanas = st->babanas;
    out_slot->lure_tier = st->lure_tier;
    out_slot->play_secs_rem = st->play_secs_rem;
    for (i = 0u; i < (uint8_t)HEARTH_FISH_SPECIES; i++) {
        out_slot->fish_bag[i] = st->fish_bag[i];
    }
    out_slot->eq_wand = st->eq_wand;
    out_slot->eq_cloak = st->eq_cloak;
    out_slot->eq_charm = st->eq_charm;
    out_slot->eq_wand_mask = (uint8_t)(st->eq_wand_mask | 1u);
    out_slot->eq_cloak_mask = (uint8_t)(st->eq_cloak_mask | 1u);
    out_slot->eq_charm_mask = (uint8_t)(st->eq_charm_mask | 1u);
    out_slot->heart_locket_mask = st->heart_locket_mask;
    out_slot->opt_flags = (uint8_t)((st->auto_dash ? 1u : 0u) |
                                    (st->opt_fast_text ? 2u : 0u) |
                                    (st->opt_relaxed_timing ? 4u : 0u));
    out_slot->spirit_gauge = st->spirit_gauge;
    out_slot->spells_unlocked_mask = st->spells_unlocked_mask;
    out_slot->bestiary_caught_mask = st->bestiary_caught_mask;
    for (i = 0u; i < (uint8_t)HEARTH_MAX_PARTY; i++) {
        out_slot->party[i].sprite_id = st->party[i].sprite_id;
        out_slot->party[i].hp = st->party[i].hp;
        out_slot->party[i].max_hp = st->party[i].max_hp;
        out_slot->party[i].mp = st->party[i].mp;
        out_slot->party[i].max_mp = st->party[i].max_mp;
        out_slot->party[i].atk = st->party[i].atk;
        out_slot->party[i].def = st->party[i].def;
    }
    out_slot->checksum = hearth_save_checksum(out_slot);
}

bool hearth_save_peek_summary(const HearthSaveSlot *slot, HearthSaveSummary *out_sum) {
    if (out_sum) {
        hearth_memset(out_sum, 0, (uint16_t)sizeof(HearthSaveSummary));
    }
    if (!slot) return false;
    if (slot->magic != (uint32_t)HEARTH_SAVE_MAGIC) return false;
    if (slot->version != (uint16_t)HEARTH_SAVE_VERSION) return false;
    if (slot->payload_bytes != (uint16_t)sizeof(HearthSaveSlot)) return false;
    if (slot->zone_id >= (uint8_t)ZONE_COUNT) return false;
    if (slot->checksum != hearth_save_checksum(slot)) return false;
    if (out_sum) {
        out_sum->valid = 1u;
        out_sum->zone_id = slot->zone_id;
        out_sum->hero_level = (slot->hero_level > 0u) ? slot->hero_level : 1u;
        out_sum->story_stage = slot->story_stage;
        out_sum->guilders = slot->guilders;
        out_sum->play_minutes = slot->play_minutes;
    }
    return true;
}

void hearth_save_set_summary(HearthState *st, uint8_t slot_idx, const HearthSaveSummary *sum) {
    if (slot_idx >= (uint8_t)HEARTH_SAVE_SLOTS) return;
    if (sum) {
        st->save_slots[slot_idx] = *sum;
    } else {
        hearth_memset(&st->save_slots[slot_idx], 0, (uint16_t)sizeof(HearthSaveSummary));
    }
}

bool hearth_save_unpack(HearthState *st, const HearthSaveSlot *slot) {
    uint8_t i, j, cnt;
    uint16_t flags;
    if (!hearth_save_peek_summary(slot, NULL)) return false;

    st->designer_sandbox = false;
    st->atlas_open = false;
    st->dialogue.active = false;
    st->battle.active = false;
    st->shop.active = false;
    st->fishing.active = false;
    st->cam_override = false;
    st->cs_script = NULL;
    st->intro.fade = 0u;
    st->intro.fade_dir = 0;

    st->world_region_id = (slot->world_region_id < (uint8_t)REGION_COUNT) ? slot->world_region_id : 0u;
    st->active_vehicle = (slot->active_vehicle <= (uint8_t)VEH_SPACESHIP) ? slot->active_vehicle : 0u;
    st->vehicle_unlocked_mask = slot->vehicle_unlocked_mask;
    st->time_of_day = (slot->time_of_day <= (uint8_t)TOD_NIGHT) ? slot->time_of_day : (uint8_t)TOD_MORNING;
    st->tod_phase = (uint16_t)(slot->tod_phase & 1023u);
    st->tod_locked = (slot->tod_locked != 0u);
    st->story_stage = slot->story_stage;

    st->ch1_step = slot->ch1_step;
    st->ch2_step = slot->ch2_step;
    st->ch1_errands_mask = slot->ch1_errands_mask;
    st->woods_shrines_mask = slot->woods_shrines_mask;
    st->alder_cg_seen_mask = slot->alder_cg_seen_mask;
    st->swamp_herbs_mask = slot->swamp_herbs_mask;
    st->mido_chase_stage = slot->mido_chase_stage;
    st->has_milo_bell = (slot->has_milo_bell != 0u);
    st->flashback_triggered = (slot->flashback_triggered != 0u);
    st->has_master_lure = (slot->has_master_lure != 0u);

    flags = slot->flags_bitmask;
    st->flag_has_courage       = ((flags & (uint16_t)(1u << 0))  != 0u);
    st->flag_guard_mended      = ((flags & (uint16_t)(1u << 1))  != 0u);
    st->flag_chest_opened      = ((flags & (uint16_t)(1u << 2))  != 0u);
    st->flag_elder_seen        = ((flags & (uint16_t)(1u << 3))  != 0u);
    st->flag_boss_defeated     = ((flags & (uint16_t)(1u << 4))  != 0u);
    st->flag_has_wand          = ((flags & (uint16_t)(1u << 5))  != 0u);
    st->flag_has_familiar      = ((flags & (uint16_t)(1u << 6))  != 0u);
    st->flag_has_heart_vessel  = ((flags & (uint16_t)(1u << 7))  != 0u);
    st->flag_sewer_key         = ((flags & (uint16_t)(1u << 8))  != 0u);
    st->flag_captain_mended    = ((flags & (uint16_t)(1u << 9))  != 0u);
    st->flag_muckmaw_defeated  = ((flags & (uint16_t)(1u << 10)) != 0u);
    st->flag_ironfang_defeated = ((flags & (uint16_t)(1u << 11)) != 0u);
    st->chests_opened_mask = slot->chests_opened_mask;
    for (i = 0u; i < 6u; i++) st->side_quests[i] = slot->side_quests[i];

    st->guilders = slot->guilders;
    st->hero_exp = slot->hero_exp;
    st->exp_to_next = (slot->exp_to_next > 0u) ? slot->exp_to_next : 60u;
    st->play_minutes = slot->play_minutes;
    st->play_secs_rem = (slot->play_secs_rem < 60u) ? slot->play_secs_rem : 0u;
    st->play_frame_acc = 0u;
    st->fish_total_caught = slot->fish_total_caught;
    st->hero_level = (slot->hero_level > 0u) ? slot->hero_level : 1u;
    st->tamed_count = slot->tamed_count;
    st->potions = slot->potions;
    st->star_drops = slot->star_drops;
    st->snacks = slot->snacks;
    st->babanas = slot->babanas;
    st->lure_tier = slot->lure_tier;
    for (i = 0u; i < (uint8_t)HEARTH_FISH_SPECIES; i++) {
        st->fish_bag[i] = slot->fish_bag[i];
    }
    st->eq_wand = (slot->eq_wand < (uint8_t)HEARTH_EQUIP_TIERS) ? slot->eq_wand : 0u;
    st->eq_cloak = (slot->eq_cloak < (uint8_t)HEARTH_EQUIP_TIERS) ? slot->eq_cloak : 0u;
    st->eq_charm = (slot->eq_charm < (uint8_t)HEARTH_EQUIP_TIERS) ? slot->eq_charm : 0u;
    st->eq_wand_mask = (uint8_t)(slot->eq_wand_mask | 1u);
    st->eq_cloak_mask = (uint8_t)(slot->eq_cloak_mask | 1u);
    st->eq_charm_mask = (uint8_t)(slot->eq_charm_mask | 1u);
    st->heart_locket_mask = slot->heart_locket_mask;
    st->spells_unlocked_mask = slot->spells_unlocked_mask;
    st->bestiary_caught_mask = slot->bestiary_caught_mask;
    st->spirit_gauge = (slot->spirit_gauge <= 100u) ? slot->spirit_gauge : 0u;
    st->auto_dash = ((slot->opt_flags & 1u) != 0u);
    st->opt_fast_text = ((slot->opt_flags & 2u) != 0u);
    st->opt_relaxed_timing = ((slot->opt_flags & 4u) != 0u);
    st->tuning.timed_hit_window_f = st->opt_relaxed_timing ? 18u : 12u;
    st->tuning.parry_window_f = st->opt_relaxed_timing ? 18u : 12u;
    {
        const HearthEquipInfo *w = &HEARTH_EQUIP_TABLE[st->eq_wand];
        const HearthEquipInfo *c = &HEARTH_EQUIP_TABLE[4u + st->eq_cloak];
        const HearthEquipInfo *h = &HEARTH_EQUIP_TABLE[8u + st->eq_charm];
        st->eq_applied_atk = (int8_t)(w->atk + c->atk + h->atk);
        st->eq_applied_def = (int8_t)(w->def + c->def + h->def);
        st->eq_applied_hp  = (int8_t)(w->hp  + c->hp  + h->hp);
        st->eq_applied_mp  = (int8_t)(w->mp  + c->mp  + h->mp);
    }

    cnt = slot->party_count;
    if (cnt == 0u || cnt > (uint8_t)HEARTH_MAX_PARTY) cnt = 3u;
    st->party_count = cnt;
    st->active_slot = (slot->active_slot < cnt) ? slot->active_slot : 0u;
    for (i = 0u; i < cnt; i++) {
        uint8_t sp = slot->party[i].sprite_id;
        uint8_t tmpl = (i < 6u) ? i : 0u;
        for (j = 0u; j < 6u; j++) {
            if (HEARTH_DEFAULT_PARTY[j].sprite_id == sp) {
                tmpl = j;
                break;
            }
        }
        st->party[i] = HEARTH_DEFAULT_PARTY[tmpl];
        st->party[i].slot = i;
        if (slot->party[i].max_hp > 0) {
            st->party[i].hp = slot->party[i].hp;
            st->party[i].max_hp = slot->party[i].max_hp;
            st->party[i].mp = slot->party[i].mp;
            st->party[i].max_mp = slot->party[i].max_mp;
            st->party[i].atk = slot->party[i].atk;
            st->party[i].def = slot->party[i].def;
        }
    }

    st->mode = MODE_EXPLORE;
    st->warp_pending = false;
    hearth_enter_zone(st, slot->zone_id, slot->hero_tx, slot->hero_ty);
    st->hero_dir = (slot->hero_dir <= (uint8_t)DIR_RIGHT) ? slot->hero_dir : (uint8_t)DIR_DOWN;
    st->warp_fade = 12u;
    push_sfx(st, SFX_CONFIRM);
    build_ppu_packet(st);
    return true;
}

void hearth_open_save_menu(HearthState *st, bool is_load, uint8_t return_mode) {
    uint8_t i;
    st->atlas_open = false;
    st->dialogue.active = false;
    st->save_menu_is_load = is_load;
    st->save_menu_return_mode = return_mode;
    st->save_menu_msg_frames = 0u;
    st->save_menu_msg_kind = 0u;
    st->save_menu_cursor = 0u;
    if (is_load) {
        /* Default cursor to first occupied slot when loading */
        for (i = 0u; i < (uint8_t)HEARTH_SAVE_SLOTS; i++) {
            if (st->save_slots[i].valid) {
                st->save_menu_cursor = i;
                break;
            }
        }
    }
    st->mode = MODE_SAVE_MENU;
    push_sfx(st, SFX_CONFIRM);
    build_ppu_packet(st);
}

void hearth_open_credits(HearthState *st) {
    st->mode = MODE_CREDITS;
    st->credits_scroll = 0u;
    st->atlas_open = false;
    st->dialogue.active = false;
    push_sfx(st, SFX_CONFIRM);
    build_ppu_packet(st);
}

void hearth_return_to_title(HearthState *st) {
    st->mode = MODE_TITLE;
    st->title_phase = (uint8_t)TITLE_PHASE_MENU;
    st->title_intro_tick = (uint8_t)HEARTH_TITLE_INTRO_DONE;
    st->atlas_open = false;
    st->dialogue.active = false;
    st->battle.active = false;
    st->shop.active = false;
    st->fishing.active = false;
    frame_title_camera(st);
    push_sfx(st, SFX_CANCEL);
    build_ppu_packet(st);
}

void hearth_reset_title_intro(HearthState *st) {
    if (st->mode == MODE_TITLE) {
        st->title_phase = (uint8_t)TITLE_PHASE_PRESS_START;
        st->title_intro_tick = 0u;
        build_ppu_packet(st);
    }
}

void hearth_heal_party(HearthState *st) {
    uint8_t i;
    uint8_t cnt = (st->party_count > 0u && st->party_count <= HEARTH_MAX_PARTY)
        ? st->party_count : 3u;
    for (i = 0u; i < cnt; i++) {
        st->party[i].hp = st->party[i].max_hp;
        st->party[i].mp = st->party[i].max_mp;
    }
    push_sfx(st, SFX_HEAL);
    spawn_burst(st, 5, FROM_FP(st->hero_fx), (int16_t)(FROM_FP(st->hero_fy) - 10), 12, 0, 4, false);
    spawn_ftext(st, FROM_FP(st->hero_fx), (int16_t)(FROM_FP(st->hero_fy) - 24), "Full Restore!", 0, 4, true);
}

void hearth_toggle_ppu_mode(HearthState *st) {
    st->tuning.ppu_mode = (st->tuning.ppu_mode == PPU_GENESIS_320x224)
        ? (uint8_t)PPU_SNES_256x224 : (uint8_t)PPU_GENESIS_320x224;
    if (st->mode == MODE_TITLE || st->mode == MODE_INTRO) frame_title_camera(st);
    else snap_cam_to_hero(st);
    build_ppu_packet(st);
}

void hearth_start_story(HearthState *st) {
    /* New Story launches the Illustrated Opening Cinema -> Rowan's Cottage Dawn! */
    st->story_stage = STORY_AGE10_ALDERBROOK;
    set_tod_phase_quarter(st, TOD_MORNING);
    st->tod_locked = false;
    st->ch1_step = 0u;
    st->mido_chase_stage = 0u;
    st->ch2_step = 0u;
    st->ch1_errands_mask = 0u;
    st->woods_shrines_mask = 0u;
    st->planks_found_mask = 0u;
    st->active_vehicle = VEH_FOOT;
    st->vehicle_unlocked_mask = 0u;
    st->atlas_open = false;
    st->deep_sea_hint_shown = false;
    st->designer_sandbox = false;
    st->has_milo_bell = false;
    st->flag_has_wand = false;
    st->flag_has_familiar = false;
    st->flag_has_heart_vessel = false;
    st->flag_has_courage = false;
    st->flag_guard_mended = false;
    st->flag_sewer_key = false;
    st->flag_captain_mended = false;
    st->flag_muckmaw_defeated = false;
    st->flag_ironfang_defeated = false;
    st->flag_boss_defeated = false;
    st->flashback_triggered = false;
    st->play_frame_acc = 0u;
    st->play_secs_rem = 0u;
    st->play_minutes = 0u;
    init_party(st);
    push_sfx(st, SFX_CONFIRM);
    launch_cinema_mode(st, 0u, true);
}

void hearth_start_sandbox(HearthState *st) {
#if HEARTH_DESIGNER_MODE
    /* Designer Mode: Jump straight onto the 512x384 Evertale Globe with 6 Familiars & travel tiers! */
    if (st->story_stage < STORY_EVERTALE_AWAKENED) {
        st->story_stage = STORY_EVERTALE_AWAKENED;
    }
    set_tod_phase_quarter(st, TOD_AFTERNOON);
    st->tod_locked = false;
    st->ch1_step = 8u;
    st->ch2_step = 6u;
    st->flag_has_wand = true;
    st->flag_has_familiar = true;
    st->flag_has_heart_vessel = false;
    st->pip_visible = true;
    st->designer_sandbox = true;
    unlock_explore_familiars(st);
    st->active_vehicle = VEH_FOOT;
    st->vehicle_unlocked_mask = (uint8_t)(VEH_MASK_RAFT | VEH_MASK_SHIP | VEH_MASK_BALLOON | VEH_MASK_AIRSHIP);
    st->atlas_open = false;
    st->mode = MODE_EXPLORE;
    st->intro.fade = 0;
    st->cam_override = false;
    st->dialogue.active = false;
    st->battle.active = false;
    st->shop.active = false;
    st->fishing.active = false;
    hearth_enter_zone(st, ZONE_EVERTALE_WORLD, 208, 170);
    st->hero_dir = DIR_DOWN;
    push_sfx(st, SFX_CONFIRM);
#else
    hearth_start_story(st);
#endif
}

bool hearth_zone_is_alderbrook(uint8_t zone_id) {
    return (zone_id == ZONE_ALDERBROOK ||
            zone_id == ZONE_ROWAN_HOME ||
            zone_id == ZONE_ROWAN_UPSTAIRS ||
            zone_id == ZONE_WHISPERING_WOODS ||
            zone_id == ZONE_HOLLOW_GLADE ||
            zone_id == ZONE_ALDER_DEPOT ||
            zone_id == ZONE_ALDER_BAKERY ||
            zone_id == ZONE_ALDER_STATION ||
            zone_id == ZONE_ALDER_GRAVEYARD ||
            zone_id == ZONE_DEEP_WOODS ||
            zone_id == ZONE_MISTY_SWAMP ||
            zone_id == ZONE_WITCH_HOUSE);
}

/* Map Rowan's live position inside any of the 12 Alderbrook Valley zones onto 128x96 atlas coordinates */
void hearth_alderbrook_map_pos(const HearthState *st, uint8_t *out_ax, uint8_t *out_ay) {
    int16_t htx, hty, mw, mh, rx, ry;
    uint8_t zid = st->zone_id;
    mw = (int16_t)(st->map_w ? st->map_w : (uint8_t)HEARTH_MAP_W);
    mh = (int16_t)(st->map_h ? st->map_h : (uint8_t)HEARTH_MAP_H);
    htx = (int16_t)(FP_PX(st->hero_fx) >> 4);
    hty = (int16_t)(FP_PX(st->hero_fy) >> 4);
    if (htx < 0) htx = 0; else if (htx >= mw) htx = (int16_t)(mw - 1);
    if (hty < 0) hty = 0; else if (hty >= mh) hty = (int16_t)(mh - 1);

    if (zid == ZONE_ALDER_GRAVEYARD) {
        rx = (int16_t)(10 + (htx * 14) / mw);
        ry = (int16_t)(48 + (hty * 18) / mh);
    } else if (zid == ZONE_ALDERBROOK) {
        rx = (int16_t)(28 + (htx * 26) / mw);
        ry = (int16_t)(46 + (hty * 24) / mh);
    } else if (zid == ZONE_ROWAN_HOME || zid == ZONE_ROWAN_UPSTAIRS) {
        rx = 36; ry = 55;
    } else if (zid == ZONE_ALDER_DEPOT) {
        rx = 31; ry = 52;
    } else if (zid == ZONE_ALDER_BAKERY) {
        rx = 43; ry = 55;
    } else if (zid == ZONE_ALDER_STATION) {
        rx = 48; ry = 46;
    } else if (zid == ZONE_WHISPERING_WOODS) {
        rx = (int16_t)(58 + (htx * 22) / mw);
        ry = (int16_t)(44 + (hty * 24) / mh);
    } else if (zid == ZONE_HOLLOW_GLADE) {
        rx = (int16_t)(66 + (htx * 14) / mw);
        ry = (int16_t)(18 + (hty * 14) / mh);
    } else if (zid == ZONE_DEEP_WOODS) {
        rx = (int16_t)(83 + (htx * 18) / mw);
        ry = (int16_t)(46 + (hty * 22) / mh);
    } else if (zid == ZONE_MISTY_SWAMP) {
        rx = (int16_t)(103 + (htx * 16) / mw);
        ry = (int16_t)(50 + (hty * 22) / mh);
    } else {
        /* ZONE_WITCH_HOUSE */
        rx = 114; ry = 56;
    }
    if (out_ax) *out_ax = (uint8_t)rx;
    if (out_ay) *out_ay = (uint8_t)ry;
}

void hearth_toggle_atlas(HearthState *st) {
    if (st->mode != MODE_EXPLORE || st->dialogue.active || st->warp_pending) return;
    st->atlas_open = !st->atlas_open;
    if (st->atlas_open) st->atlas_cursor = st->world_region_id;
    push_sfx(st, SFX_CURSOR);
    build_ppu_packet(st);
}

void hearth_designer_cycle_vehicle(HearthState *st) {
#if HEARTH_DESIGNER_MODE
    static const char *const veh_labels[5] = {
        "On Foot", "Cedar Raft", "Sailing Ship", "Hot Air Balloon", "Sky Airship"
    };
    if (!st->designer_sandbox || !st->is_world_map || st->mode != MODE_EXPLORE) return;
    st->active_vehicle = (uint8_t)((st->active_vehicle + 1u) % 5u);
    if (st->active_vehicle == VEH_RAFT)    st->vehicle_unlocked_mask |= (uint8_t)VEH_MASK_RAFT;
    if (st->active_vehicle == VEH_SHIP)    st->vehicle_unlocked_mask |= (uint8_t)(VEH_MASK_RAFT | VEH_MASK_SHIP);
    if (st->active_vehicle == VEH_BALLOON) st->vehicle_unlocked_mask |= (uint8_t)VEH_MASK_BALLOON;
    if (st->active_vehicle == VEH_AIRSHIP) st->vehicle_unlocked_mask |= (uint8_t)VEH_MASK_AIRSHIP;
    push_sfx(st, SFX_CONFIRM);
    spawn_ftext(st, FP_PX(st->hero_fx), (int16_t)(FP_PX(st->hero_fy) - 22),
        veh_labels[st->active_vehicle], 3, 11, true);
    build_ppu_packet(st);
#else
    (void)st;
#endif
}

void hearth_designer_warp_region(HearthState *st, uint8_t region_id) {
#if HEARTH_DESIGNER_MODE
    static const uint16_t rx[REGION_COUNT] = { 208u, 272u, 104u, 256u, 424u,  68u, 432u };
    static const uint16_t ry[REGION_COUNT] = { 170u, 314u, 298u,  50u, 258u, 130u, 130u };
    if (!st->designer_sandbox) return;
    if (region_id >= REGION_COUNT) region_id = REGION_HEARTLAND;
    st->atlas_open = false;
    st->mode = MODE_EXPLORE;
    st->dialogue.active = false;
    hearth_enter_zone(st, ZONE_EVERTALE_WORLD, rx[region_id], ry[region_id]);
    push_sfx(st, SFX_PORTAL);
#else
    (void)st; (void)region_id;
#endif
}

void hearth_start_cutscene(HearthState *st, const HearthCutsceneOp *script) {
    st->mode = MODE_CUTSCENE;
    st->intro.fade = 0;
    st->atlas_open = false;
    st->battle.active = false;
    st->dialogue.active = false;
    st->shop.active = false;
    st->fishing.active = false;
    st->cs_script = script;
    st->cs_ip = 0;
    st->cs_wait_frames = 0;
}

static void request_zone_warp(HearthState *st, uint8_t dst_zone, uint16_t tx, uint16_t ty) {
    st->warp_pending = true;
    st->warp_fade = 1;
    st->warp_dst_zone = dst_zone;
    st->warp_dst_tx = tx;
    st->warp_dst_ty = ty;
    push_sfx(st, SFX_PORTAL);
}

/* ============================================================================
 * COLLISION & FLUID 8-WAY CORNER-NUDGING PHYSICS (WITH TOROIDAL GLOBE & VEHICLES)
 * ============================================================================ */
static void open_dialogue(
    HearthState *st, const char *speaker, uint8_t voice, const char *text,
    uint8_t choice_count, const HearthChoice *choices
);

static uint8_t get_col_at_px(const HearthState *st, int16_t px, int16_t py) {
    uint16_t tx, ty;
    uint8_t mw, mh;
    ST_UNUSED(st);
    if (HS.is_world_map) {
        tx = (uint16_t)((uint16_t)WRAP_GLOBE_PX_X(px) >> 4);
        ty = (uint16_t)((uint16_t)wrap_globe_px_y(py) >> 4);
        return hearth_globe_col(tx, ty);
    }
    if (px < 0 || py < 0) return COL_SOLID;
    tx = (uint16_t)px >> 4;
    ty = (uint16_t)py >> 4;
    mw = HS.map_w ? HS.map_w : (uint8_t)HEARTH_MAP_W;
    mh = HS.map_h ? HS.map_h : (uint8_t)HEARTH_MAP_H;
    if (tx >= mw || ty >= mh) return COL_SOLID;
    return HS.map_col[map_row_offset(ty, mw) + tx];
}

static bool globe_col_blocked(const HearthState *st, uint8_t col) {
    ST_UNUSED(st);
    if (HS.active_vehicle >= VEH_BALLOON) return false;
    if (col == COL_WALKABLE || col == COL_TALL_GRASS) return false;
    if (col == COL_SHALLOW) {
        return ((HS.vehicle_unlocked_mask & VEH_MASK_RAFT) == 0u && HS.active_vehicle < VEH_RAFT);
    }
    if (col == COL_WATER) {
        return ((HS.vehicle_unlocked_mask & VEH_MASK_SHIP) == 0u && HS.active_vehicle < VEH_SHIP);
    }
    return true; /* COL_SOLID or COL_LAVA */
}

static bool collides_world_px(const HearthState *st, int16_t cx, int16_t cy) {
    uint16_t tx0, tx1, ty0, ty1, row0, row1, c;
    int16_t dx, dy, i;
    uint8_t mw, mh;
    bool block_shallow;
    ST_UNUSED(st);

    if (HS.is_world_map) {
        if (HS.active_vehicle >= VEH_BALLOON) return false;
        tx0 = (uint16_t)((uint16_t)WRAP_GLOBE_PX_X((int16_t)(cx - 5)) >> 4);
        tx1 = (uint16_t)((uint16_t)WRAP_GLOBE_PX_X((int16_t)(cx + 5)) >> 4);
        ty0 = (uint16_t)((uint16_t)wrap_globe_px_y((int16_t)(cy - 3)) >> 4);
        ty1 = (uint16_t)((uint16_t)wrap_globe_px_y((int16_t)(cy + 3)) >> 4);
        if (globe_col_blocked(st, hearth_globe_col(tx0, ty0))) return true;
        if (tx1 != tx0) {
            if (globe_col_blocked(st, hearth_globe_col(tx1, ty0))) return true;
        }
        if (ty1 != ty0) {
            if (globe_col_blocked(st, hearth_globe_col(tx0, ty1))) return true;
            if (tx1 != tx0) {
                if (globe_col_blocked(st, hearth_globe_col(tx1, ty1))) return true;
            }
        }
        return false;
    }

    if (cx < 5 || cy < 3) return true;
    tx0 = (uint16_t)(cx - 5) >> 4;
    tx1 = (uint16_t)(cx + 5) >> 4;
    ty0 = (uint16_t)(cy - 3) >> 4;
    ty1 = (uint16_t)(cy + 3) >> 4;
    mw = HS.map_w ? HS.map_w : (uint8_t)HEARTH_MAP_W;
    mh = HS.map_h ? HS.map_h : (uint8_t)HEARTH_MAP_H;
    if (tx1 >= mw || ty1 >= mh) return true;
    block_shallow = (HS.zone_id == ZONE_TIMBER_PIER || HS.zone_id == ZONE_CORAL_COVE);

    row0 = map_row_offset(ty0, mw);
    c = (uint16_t)HS.map_col[row0 + tx0];
    if (c == COL_SOLID || c == COL_WATER || c == COL_LAVA || (block_shallow && c == COL_SHALLOW)) return true;
    if (tx1 != tx0) {
        c = (uint16_t)HS.map_col[row0 + tx1];
        if (c == COL_SOLID || c == COL_WATER || c == COL_LAVA || (block_shallow && c == COL_SHALLOW)) return true;
    }
    if (ty1 != ty0) {
        row1 = map_row_offset(ty1, mw);
        c = (uint16_t)HS.map_col[row1 + tx0];
        if (c == COL_SOLID || c == COL_WATER || c == COL_LAVA || (block_shallow && c == COL_SHALLOW)) return true;
        if (tx1 != tx0) {
            c = (uint16_t)HS.map_col[row1 + tx1];
            if (c == COL_SOLID || c == COL_WATER || c == COL_LAVA || (block_shallow && c == COL_SHALLOW)) return true;
        }
    }

    {
        const HearthNpc *np = HS.npcs;
        int16_t ncnt = (int16_t)HS.active_npc_slots;
        for (i = 0; i < ncnt; i++, np++) {
            if (!np->active) continue;
            if (HS.mido_chasing && np->sprite_id == (uint8_t)SPR_PET_MILO) continue;
            dx = (int16_t)(cx - FP_PX(np->fx));
            if (dx > -12 && dx < 12) {
                dy = (int16_t)(cy - FP_PX(np->fy));
                if (dy > -10 && dy < 10) return true;
            }
        }
    }
    if (HS.has_waystone) {
        dx = (int16_t)(cx - ((int16_t)HS.waystone_tx * 16 + 8));
        if (dx > -11 && dx < 11) {
            dy = (int16_t)(cy - ((int16_t)HS.waystone_ty * 16 + 8));
            if (dy > -9 && dy < 9) return true;
        }
    }
    if (HS.chest.active) {
        dx = (int16_t)(cx - ((int16_t)HS.chest.tx * 16 + 8));
        if (dx > -10 && dx < 10) {
            dy = (int16_t)(cy - ((int16_t)HS.chest.ty * 16 + 8));
            if (dy > -8 && dy < 8) return true;
        }
    }
    return false;
}

static void step_hero_collide_xy(HearthState *st) {
    fp16_t nfx, nfy;
    int16_t hx, hy, nx, ny;
    bool hit_block = false;
    int16_t probe_x = 0, probe_y = 0;

    hx = FP_PX(HS.hero_fx);
    hy = FP_PX(HS.hero_fy);

    if (HS.hero_vx != 0) {
        nfx = HS.hero_fx + HS.hero_vx;
        if (HS.is_world_map) nfx = WRAP_GLOBE_FP_X(nfx);
        nx = FP_PX(nfx);
        if (!collides_world_px(st, nx, hy)) {
            HS.hero_fx = nfx;
            hx = nx;
        } else if (!collides_world_px(st, nx, (int16_t)(hy - 5))) {
            HS.hero_fy -= 192;
            if (HS.is_world_map) HS.hero_fy = FAST_WRAP_GLOBE_FP_Y(HS.hero_fy);
            hy = FP_PX(HS.hero_fy);
        } else if (!collides_world_px(st, nx, (int16_t)(hy + 5))) {
            HS.hero_fy += 192;
            if (HS.is_world_map) HS.hero_fy = FAST_WRAP_GLOBE_FP_Y(HS.hero_fy);
            hy = FP_PX(HS.hero_fy);
        } else {
            hit_block = true;
            probe_x = (int16_t)(nx + ((HS.hero_vx > 0) ? 6 : -6));
            probe_y = hy;
            HS.hero_vx = 0;
        }
    }
    if (HS.hero_vy != 0) {
        nfy = HS.hero_fy + HS.hero_vy;
        if (HS.is_world_map) nfy = FAST_WRAP_GLOBE_FP_Y(nfy);
        ny = FP_PX(nfy);
        if (!collides_world_px(st, hx, ny)) {
            HS.hero_fy = nfy;
            hy = ny;
        } else if (!collides_world_px(st, (int16_t)(hx - 5), ny)) {
            HS.hero_fx -= 192;
            if (HS.is_world_map) HS.hero_fx = WRAP_GLOBE_FP_X(HS.hero_fx);
            hx = FP_PX(HS.hero_fx);
        } else if (!collides_world_px(st, (int16_t)(hx + 5), ny)) {
            HS.hero_fx += 192;
            if (HS.is_world_map) HS.hero_fx = WRAP_GLOBE_FP_X(HS.hero_fx);
            hx = FP_PX(HS.hero_fx);
        } else {
            hit_block = true;
            probe_x = hx;
            probe_y = (int16_t)(ny + ((HS.hero_vy > 0) ? 5 : -5));
            HS.hero_vy = 0;
        }
    }

    if (HS.is_world_map && HS.active_vehicle < VEH_BALLOON &&
        (HS.active_vehicle != VEH_FOOT || (HS.vehicle_unlocked_mask & (VEH_MASK_RAFT | VEH_MASK_SHIP)) != 0u)) {
        uint8_t cur_col = get_col_at_px(st, hx, hy);
        if (cur_col == COL_WATER && (HS.vehicle_unlocked_mask & VEH_MASK_SHIP) != 0u) {
            HS.active_vehicle = VEH_SHIP;
        } else if (cur_col == COL_SHALLOW && (HS.vehicle_unlocked_mask & VEH_MASK_RAFT) != 0u) {
            if (HS.active_vehicle == VEH_FOOT) {
                HS.active_vehicle = VEH_RAFT;
                push_sfx(st, SFX_WATER_SPLASH);
            }
        } else if (cur_col == COL_WALKABLE || cur_col == COL_TALL_GRASS) {
            if (HS.active_vehicle == VEH_RAFT || HS.active_vehicle == VEH_SHIP) {
                HS.active_vehicle = VEH_FOOT;
            }
        }
        /* One-time Pip hint when nudging deep cobalt ocean on the Cedar Raft */
        if (hit_block && HS.active_vehicle == VEH_RAFT &&
            (HS.vehicle_unlocked_mask & VEH_MASK_SHIP) == 0u &&
            !HS.deep_sea_hint_shown &&
            get_col_at_px(st, probe_x, probe_y) == COL_WATER) {
            HS.deep_sea_hint_shown = true;
            open_dialogue(st, "Pip", SFX_TEXT_PIP,
                "Easy - that's open sea. A raft won't hold together past the shallows. We'll need a real ship for deep water.",
                0, NULL);
        }
    }
}

static void step_hero_trail_and_fx(HearthState *st) {
    int16_t dx, dy, hx, hy;
    uint16_t th, cadence, foot, next_head;

    HS.hero_anim_tick = (uint16_t)(HS.hero_anim_tick + (HS.hero_dashing ? 2 : 1));
    HS.hero_step_timer++;

    hx = FP_PX(HS.hero_fx);
    hy = FP_PX(HS.hero_fy);
    th = (uint16_t)HS.trail_head;
    dx = world_dx(st, hx, FP_PX(HS.trail_x[th]));
    dy = world_dy(st, hy, FP_PX(HS.trail_y[th]));
    if (dx <= -2 || dx >= 2 || dy <= -2 || dy >= 2) {
        next_head = (uint16_t)(th + 1u);
        if (next_head >= (uint16_t)HEARTH_TRAIL_LEN) next_head = 0u;
        HS.trail_head = (uint8_t)next_head;
        HS.trail_x[next_head] = HS.hero_fx;
        HS.trail_y[next_head] = HS.hero_fy;
    }

    cadence = HS.hero_dashing ? 10u : 16u;
    if ((uint16_t)HS.hero_step_timer >= cadence) {
        HS.hero_step_timer = 0;
        foot = (uint16_t)get_col_at_px(st, hx, hy);
        if (HS.is_world_map && HS.active_vehicle >= VEH_BALLOON) {
#if !defined(HEARTH_TARGET_SNES)
            spawn_burst(st, 0, hx, (int16_t)(hy + 6), 2, 0, 14, false);
#endif
        } else if (foot == (uint16_t)COL_TALL_GRASS) {
            push_sfx(st, SFX_GRASS_RUSTLE);
#if !defined(HEARTH_TARGET_SNES)
            spawn_burst(st, 1, hx, hy, 4, 0, 4, false);
#endif
        } else if (foot == (uint16_t)COL_SHALLOW || foot == (uint16_t)COL_WATER) {
            push_sfx(st, SFX_WATER_SPLASH);
#if !defined(HEARTH_TARGET_SNES)
            spawn_burst(st, 2, hx, hy, 4, 0, 14, false);
#endif
        } else {
            push_sfx(st, HS.hero_dashing ? (uint8_t)SFX_DASH : (uint8_t)SFX_STEP);
#if !defined(HEARTH_TARGET_SNES)
            if (HS.hero_dashing) spawn_burst(st, 0, hx, hy, 2, 0, 8, false);
#endif
        }
    }
}

static void step_hero_movement(HearthState *st, uint16_t pad) {
    int16_t ix = 0, iy = 0;
    int16_t max_spd, dspd, tvx, tvy, vx, vy, accel;

    if (pad & PAD_LEFT)  ix -= 1;
    if (pad & PAD_RIGHT) ix += 1;
    if (pad & PAD_UP)    iy -= 1;
    if (pad & PAD_DOWN)  iy += 1;

    if (ix != 0 || iy != 0) {
        HS.dpad_idle_frames = 0u;
    } else if (HS.dpad_sprint) {
        HS.dpad_idle_frames++;
        if (HS.dpad_idle_frames > 4u) {
            HS.dpad_sprint = false;
            HS.dpad_idle_frames = 0u;
        }
    }

    HS.hero_dashing = ((HS.auto_dash ? ((pad & PAD_B) == 0) : (((pad & PAD_B) != 0) || HS.dpad_sprint)) &&
                       (ix != 0 || iy != 0));
    max_spd = HS.hero_dashing ? HS.tuning.dash_speed_fp : HS.tuning.walk_speed_fp;
    if (HS.is_world_map && HS.active_vehicle == VEH_RAFT) {
        max_spd = (int16_t)(max_spd + (max_spd >> 3));
    } else if (HS.is_world_map && HS.active_vehicle >= VEH_SHIP) {
        max_spd = (int16_t)(max_spd + (max_spd >> 1));
    }

    if (ix != 0 && iy != 0) {
        dspd = (int16_t)((max_spd >> 1) + (max_spd >> 3) + (max_spd >> 4) + (max_spd >> 6) + (max_spd >> 8));
        tvx = (ix > 0) ? dspd : (int16_t)(-dspd);
        tvy = (iy > 0) ? dspd : (int16_t)(-dspd);
    } else {
        tvx = (ix == 0) ? (int16_t)0 : ((ix > 0) ? max_spd : (int16_t)(-max_spd));
        tvy = (iy == 0) ? (int16_t)0 : ((iy > 0) ? max_spd : (int16_t)(-max_spd));
    }

    accel = HS.tuning.accel_fp;
    vx = (int16_t)HS.hero_vx;
    if (vx != tvx) {
        if (vx < tvx) { vx = (int16_t)(vx + accel); if (vx > tvx) vx = tvx; }
        else          { vx = (int16_t)(vx - accel); if (vx < tvx) vx = tvx; }
        HS.hero_vx = vx;
    }
    vy = (int16_t)HS.hero_vy;
    if (vy != tvy) {
        if (vy < tvy) { vy = (int16_t)(vy + accel); if (vy > tvy) vy = tvy; }
        else          { vy = (int16_t)(vy - accel); if (vy < tvy) vy = tvy; }
        HS.hero_vy = vy;
    }

    if (ix != 0) {
        HS.hero_dir = (uint8_t)((ix < 0) ? DIR_LEFT : DIR_RIGHT);
    } else if (iy != 0) {
        HS.hero_dir = (uint8_t)((iy < 0) ? DIR_UP : DIR_DOWN);
    }

    if (vx != 0 || vy != 0) {
        step_hero_collide_xy(st);
        vx = (int16_t)HS.hero_vx;
        vy = (int16_t)HS.hero_vy;
    }

    if (vx < -24 || vx > 24 || vy < -24 || vy > 24) {
        step_hero_trail_and_fx(st);
    } else {
        HS.hero_anim_tick = 0;
        HS.hero_step_timer = 10;
    }
}

static void step_pip_follower(HearthState *st) {
    int16_t back = (int16_t)(HS.tuning.follow_dist_px >> 1);
    int16_t idx;
    fp16_t dx, dy;
    bool moving;
    ST_UNUSED(st);

    if (!HS.pip_visible) return;
    if (back < 4) back = 4;
    if (back > HEARTH_TRAIL_LEN - 2) back = HEARTH_TRAIL_LEN - 2;
    idx = (int16_t)((int16_t)HS.trail_head - back);
    if (idx < 0) idx = (int16_t)(idx + HEARTH_TRAIL_LEN);

    /* Wingless grounded garden-gnome Pip follows Rowan's footprints with playful Mr. Drippy hops! */
    dx = HS.trail_x[idx] - HS.pip_fx;
    dy = HS.trail_y[idx] - HS.pip_fy;
    if (HS.is_world_map) {
        if (dx > (GLOBE_FP_W >> 1)) dx -= GLOBE_FP_W;
        else if (dx < -(GLOBE_FP_W >> 1)) dx += GLOBE_FP_W;
        if (dy > (GLOBE_FP_H >> 1)) dy -= GLOBE_FP_H;
        else if (dy < -(GLOBE_FP_H >> 1)) dy += GLOBE_FP_H;
    }
    if (dx != 0) {
        if (dx >= -16384 && dx <= 16383) HS.pip_fx += (fp16_t)((int16_t)dx >> 3);
        else HS.pip_fx += dx >> 3;
    }
    if (dy != 0) {
        if (dy >= -16384 && dy <= 16383) HS.pip_fy += (fp16_t)((int16_t)dy >> 3);
        else HS.pip_fy += dy >> 3;
    }
    if (HS.is_world_map) {
        HS.pip_fx = WRAP_GLOBE_FP_X(HS.pip_fx);
        HS.pip_fy = FAST_WRAP_GLOBE_FP_Y(HS.pip_fy);
    }
    if (dx < -40 || dx > 40) HS.pip_dir = (uint8_t)((dx < 0) ? DIR_LEFT : DIR_RIGHT);

    if (HS.pip_squash_frames > 0u) HS.pip_squash_frames--;
    moving = (dx < -160 || dx > 160 || dy < -160 || dy > 160);

    if (HS.pip_hop_z_fp > 0 || HS.pip_hop_vz_fp > 0) {
        HS.pip_hop_z_fp = (int16_t)(HS.pip_hop_z_fp + HS.pip_hop_vz_fp);
        HS.pip_hop_vz_fp = (int16_t)(HS.pip_hop_vz_fp - 68);
        if (HS.pip_hop_z_fp <= 0) {
            HS.pip_hop_z_fp = 0;
            HS.pip_hop_vz_fp = 0;
            HS.pip_squash_frames = 7u;
            /* Playful little dust puff when Pip's stubby boots bounce off the ground */
            spawn_particle(st, 0, (int16_t)(FP_PX(HS.pip_fx) - 3), (int16_t)(FP_PX(HS.pip_fy) + 4),
                -60, -45, 11, 2, 0, 8, false);
            spawn_particle(st, 0, (int16_t)(FP_PX(HS.pip_fx) + 3), (int16_t)(FP_PX(HS.pip_fy) + 4),
                60, -45, 11, 2, 0, 8, false);
        }
    } else if (moving && HS.pip_squash_frames <= 1u) {
        /* Energetic traveling bounce! */
        HS.pip_hop_vz_fp = 520;
        HS.pip_hop_z_fp = 32;
        HS.pip_idle_hop_cd = 110u;
    } else {
        /* Cheerful occasional idle hop when standing beside Rowan */
        if (HS.pip_idle_hop_cd > 0u) {
            HS.pip_idle_hop_cd--;
        } else {
            HS.pip_hop_vz_fp = 380;
            HS.pip_hop_z_fp = 24;
            HS.pip_idle_hop_cd = 140u;
        }
    }
}

/* ============================================================================
 * TACTILE FAMILIAR COMBAT ENGINE (7 ENCOUNTERS + TIMED HITS + LOCK BREAKS)
 * ============================================================================ */
static uint8_t first_alive_enemy(const HearthBattleState *b) {
    uint8_t i;
    for (i = 0; i < b->enemy_count; i++) {
        if (b->enemies[i].alive) return i;
    }
    return 0;
}

static uint8_t enemy_tame_level_for(uint8_t sprite_id, bool is_boss) {
    if (is_boss) return 99u;
    switch (sprite_id) {
        case SPR_ENEMY_GLOOMCAP:
        case SPR_ENEMY_THORNLING:
        case SPR_ENEMY_DUSK_MOTH:
            return 1u;
        case SPR_ENEMY_RAT:
        case SPR_ENEMY_SLIME:
            return 2u;
        case SPR_ENEMY_BOAR:
        case SPR_ENEMY_SCORPION:
        case SPR_ENEMY_CORAL_CRAB:
            return 4u;
        case SPR_ENEMY_JUNGLE_PLANT:
        case SPR_ENEMY_FROST_YETI:
            return 6u;
        case SPR_ENEMY_SEA_SERPENT:
        case SPR_ENEMY_MAGMA_GOLEM:
        case SPR_ENEMY_AETHER_DRONE:
            return 8u;
        case SPR_ENEMY_KRAKEN:
            return 9u;
        default:
            return 3u;
    }
}

static void set_battle_enemy(
    HearthBattleEnemy *e, const char *name, const char *special, uint8_t sprite_id,
    int8_t field_idx, bool is_boss, int16_t hp, int16_t atk, int16_t def,
    int16_t home_x, int16_t home_y, int16_t start_x,
    uint8_t charge_turns, uint8_t max_charge, uint8_t lock_count,
    uint8_t l0, uint8_t l1, uint8_t l2
) {
    e->name = name;
    e->special_name = special;
    e->sprite_id = sprite_id;
    e->field_idx = field_idx;
    e->is_boss = is_boss;
    e->alive = true;
    e->staggered = false;
    e->tame_level = enemy_tame_level_for(sprite_id, is_boss);
    e->charmed = false;
    e->charm_turns = 0u;
    e->hp = hp;
    e->max_hp = hp;
    e->atk = atk;
    e->def = def;
    e->home_x = home_x;
    e->home_y = home_y;
    e->x = start_x;
    e->y = home_y;
    e->scale_x_fp = FP_ONE;
    e->scale_y_fp = FP_ONE;
    e->flash_frames = 0;
    e->hurt_frames = 0;
    e->dying_frames = 0;
    e->charge_turns = charge_turns;
    e->max_charge_turns = max_charge;
    e->lock_count = lock_count;
    e->locks[0] = l0; e->locks[1] = l1; e->locks[2] = l2;
    e->broken_locks[0] = false;
    e->broken_locks[1] = false;
    e->broken_locks[2] = false;
    e->rallied_ally = false;
    e->anim_frame = 0;
}

static void populate_battle_preset(HearthBattleState *b, uint8_t preset, int8_t field_idx, int16_t right_base) {
    if (preset == ENCOUNTER_SHRINE_BOSS) {
        b->enemy_count = 1;
        set_battle_enemy(&b->enemies[0], "Briar Warden", "Bramble Tempest", SPR_BOSS_BRIAR,
            field_idx, true, 235, 22, 5, right_base, 126, (int16_t)(right_base + 56),
            2, 2, 3, LOCK_SWORD, LOCK_SUN, LOCK_STAR);
        copy_str_safe(b->banner, sizeof(b->banner), "Shrine Guardian: Briar Warden!");
    } else if (preset == ENCOUNTER_SEWER_BOSS) {
        b->enemy_count = 1;
        set_battle_enemy(&b->enemies[0], "King Muckmaw", "Sludge Deluge", SPR_BOSS_MUCKMAW,
            field_idx, true, 260, 23, 5, right_base, 126, (int16_t)(right_base + 56),
            2, 2, 3, LOCK_SUN, LOCK_STAR, LOCK_SWORD);
        copy_str_safe(b->banner, sizeof(b->banner), "Sewer Mini-Boss: King Muckmaw!");
    } else if (preset == ENCOUNTER_IRONFANG_BOSS) {
        b->enemy_count = 1;
        set_battle_enemy(&b->enemies[0], "Lord Ironfang", "Tusk Cataclysm", SPR_BOSS_IRONFANG,
            field_idx, true, 305, 25, 6, right_base, 126, (int16_t)(right_base + 56),
            2, 2, 3, LOCK_SWORD, LOCK_SUN, LOCK_STAR);
        copy_str_safe(b->banner, sizeof(b->banner), "Citadel Boss: Lord Ironfang!");
    } else if (preset == ENCOUNTER_SEWER_PACK) {
        b->enemy_count = 2;
        set_battle_enemy(&b->enemies[0], "Gutter Rat", "Fang Flurry", SPR_ENEMY_RAT,
            field_idx, false, 100, 17, 3, (int16_t)(right_base - 14), 108, (int16_t)(right_base + 54),
            2, 2, 2, LOCK_SWORD, LOCK_SUN, LOCK_NONE);
        set_battle_enemy(&b->enemies[1], "Mire Slime", "Ooze Splash", SPR_ENEMY_SLIME,
            field_idx, false, 94, 16, 3, (int16_t)(right_base + 14), 142, (int16_t)(right_base + 74),
            1, 2, 1, LOCK_STAR, LOCK_NONE, LOCK_NONE);
        copy_str_safe(b->banner, sizeof(b->banner), "Sewer Ambush!");
    } else if (preset == ENCOUNTER_BOAR_GUARD) {
        b->enemy_count = 2;
        set_battle_enemy(&b->enemies[0], "Boar Halberd", "Iron Charge", SPR_ENEMY_BOAR,
            field_idx, false, 122, 19, 4, (int16_t)(right_base - 12), 110, (int16_t)(right_base + 54),
            2, 2, 2, LOCK_SWORD, LOCK_STAR, LOCK_NONE);
        set_battle_enemy(&b->enemies[1], "Mire Slime", "Ooze Splash", SPR_ENEMY_SLIME,
            field_idx, false, 98, 17, 3, (int16_t)(right_base + 16), 142, (int16_t)(right_base + 74),
            0, 2, 0, LOCK_NONE, LOCK_NONE, LOCK_NONE);
        copy_str_safe(b->banner, sizeof(b->banner), "Boarhold Sentinels!");
    } else if (preset == ENCOUNTER_GLADE_DUO) {
        b->enemy_count = 2;
        set_battle_enemy(&b->enemies[0], "Thornling", "Briar Flurry", SPR_ENEMY_THORNLING,
            field_idx, false, 98, 16, 3, (int16_t)(right_base - 14), 108, (int16_t)(right_base + 56),
            2, 2, 2, LOCK_SWORD, LOCK_SUN, LOCK_NONE);
        set_battle_enemy(&b->enemies[1], "Dusk Moth", "Hollow Dust", SPR_ENEMY_DUSK_MOTH,
            field_idx, false, 82, 15, 2, (int16_t)(right_base + 16), 142, (int16_t)(right_base + 76),
            1, 2, 1, LOCK_STAR, LOCK_NONE, LOCK_NONE);
        copy_str_safe(b->banner, sizeof(b->banner), "Glade Encounter!");
    } else if (preset == ENCOUNTER_SANDWORM_BOSS) {
        b->enemy_count = 1;
        set_battle_enemy(&b->enemies[0], "Giant Sandworm", "Dune Tremor", SPR_ENEMY_SANDWORM,
            field_idx, true, 270, 24, 5, right_base, 126, (int16_t)(right_base + 56),
            2, 2, 3, LOCK_SWORD, LOCK_SUN, LOCK_STAR);
        copy_str_safe(b->banner, sizeof(b->banner), "Desert Titan: Giant Sandworm!");
    } else if (preset == ENCOUNTER_DESERT_SCORPION) {
        b->enemy_count = 2;
        set_battle_enemy(&b->enemies[0], "Dune Scorpion", "Amber Sting", SPR_ENEMY_SCORPION,
            field_idx, false, 108, 18, 4, (int16_t)(right_base - 14), 108, (int16_t)(right_base + 54),
            2, 2, 2, LOCK_SWORD, LOCK_SUN, LOCK_NONE);
        set_battle_enemy(&b->enemies[1], "Sand Stinger", "Tail Sweep", SPR_ENEMY_SCORPION,
            field_idx, false, 94, 17, 3, (int16_t)(right_base + 16), 142, (int16_t)(right_base + 74),
            1, 2, 1, LOCK_STAR, LOCK_NONE, LOCK_NONE);
        copy_str_safe(b->banner, sizeof(b->banner), "Sands of Babana Ambush!");
    } else if (preset == ENCOUNTER_CORAL_REEF) {
        b->enemy_count = 2;
        set_battle_enemy(&b->enemies[0], "Coral Snapper", "Pincer Crush", SPR_ENEMY_CORAL_CRAB,
            field_idx, false, 106, 17, 4, (int16_t)(right_base - 14), 110, (int16_t)(right_base + 54),
            2, 2, 2, LOCK_SWORD, LOCK_STAR, LOCK_NONE);
        set_battle_enemy(&b->enemies[1], "Lagoon Crab", "Reef Surge", SPR_ENEMY_CORAL_CRAB,
            field_idx, false, 92, 16, 3, (int16_t)(right_base + 16), 142, (int16_t)(right_base + 74),
            1, 2, 1, LOCK_SUN, LOCK_NONE, LOCK_NONE);
        copy_str_safe(b->banner, sizeof(b->banner), "Suncrest Coral Ambush!");
    } else if (preset == ENCOUNTER_FROST_PACK) {
        b->enemy_count = 2;
        set_battle_enemy(&b->enemies[0], "Frost Yeti", "Glacier Slam", SPR_ENEMY_FROST_YETI,
            field_idx, false, 132, 20, 4, (int16_t)(right_base - 14), 108, (int16_t)(right_base + 54),
            2, 2, 2, LOCK_SUN, LOCK_SWORD, LOCK_NONE);
        set_battle_enemy(&b->enemies[1], "Ice Yeti", "Blizzard Roar", SPR_ENEMY_FROST_YETI,
            field_idx, false, 114, 18, 3, (int16_t)(right_base + 16), 142, (int16_t)(right_base + 74),
            1, 2, 1, LOCK_SUN, LOCK_NONE, LOCK_NONE);
        copy_str_safe(b->banner, sizeof(b->banner), "Frostmere Snow Ambush!");
    } else if (preset == ENCOUNTER_CANOPY_PACK) {
        b->enemy_count = 2;
        set_battle_enemy(&b->enemies[0], "Canopy Maw", "Vine Snap", SPR_ENEMY_JUNGLE_PLANT,
            field_idx, false, 118, 19, 4, (int16_t)(right_base - 14), 108, (int16_t)(right_base + 54),
            2, 2, 2, LOCK_SWORD, LOCK_SUN, LOCK_NONE);
        set_battle_enemy(&b->enemies[1], "Jungle Moth", "Spore Cloud", SPR_ENEMY_DUSK_MOTH,
            field_idx, false, 94, 17, 3, (int16_t)(right_base + 16), 142, (int16_t)(right_base + 74),
            1, 2, 1, LOCK_STAR, LOCK_NONE, LOCK_NONE);
        copy_str_safe(b->banner, sizeof(b->banner), "Canopy Wilds Ambush!");
    } else if (preset == ENCOUNTER_VOLCANO_PACK) {
        b->enemy_count = 2;
        set_battle_enemy(&b->enemies[0], "Magma Golem", "Molten Quake", SPR_ENEMY_MAGMA_GOLEM,
            field_idx, false, 144, 21, 5, (int16_t)(right_base - 14), 108, (int16_t)(right_base + 54),
            2, 2, 2, LOCK_STAR, LOCK_SWORD, LOCK_NONE);
        set_battle_enemy(&b->enemies[1], "Cinder Golem", "Lava Burst", SPR_ENEMY_MAGMA_GOLEM,
            field_idx, false, 126, 20, 4, (int16_t)(right_base + 16), 142, (int16_t)(right_base + 74),
            1, 2, 1, LOCK_STAR, LOCK_NONE, LOCK_NONE);
        copy_str_safe(b->banner, sizeof(b->banner), "Cinderpeak Caldera Clash!");
    } else if (preset == ENCOUNTER_AETHER_PACK) {
        b->enemy_count = 2;
        set_battle_enemy(&b->enemies[0], "Aether Drone", "Arc Beam", SPR_ENEMY_AETHER_DRONE,
            field_idx, false, 136, 21, 5, (int16_t)(right_base - 14), 108, (int16_t)(right_base + 54),
            2, 2, 2, LOCK_STAR, LOCK_SUN, LOCK_NONE);
        set_battle_enemy(&b->enemies[1], "Pulse Drone", "Ion Sweep", SPR_ENEMY_AETHER_DRONE,
            field_idx, false, 120, 19, 4, (int16_t)(right_base + 16), 142, (int16_t)(right_base + 74),
            1, 2, 1, LOCK_SWORD, LOCK_NONE, LOCK_NONE);
        copy_str_safe(b->banner, sizeof(b->banner), "Aetheris Defense Grid!");
    } else if (preset == ENCOUNTER_SEA_SERPENT) {
        b->enemy_count = 2;
        set_battle_enemy(&b->enemies[0], "Tidal Serpent", "Maelstrom Coil", SPR_ENEMY_SEA_SERPENT,
            field_idx, false, 128, 19, 4, (int16_t)(right_base - 14), 108, (int16_t)(right_base + 54),
            2, 2, 2, LOCK_SUN, LOCK_STAR, LOCK_NONE);
        set_battle_enemy(&b->enemies[1], "Coral Snapper", "Riptide Clamp", SPR_ENEMY_CORAL_CRAB,
            field_idx, false, 98, 17, 3, (int16_t)(right_base + 16), 142, (int16_t)(right_base + 74),
            1, 2, 1, LOCK_SWORD, LOCK_NONE, LOCK_NONE);
        copy_str_safe(b->banner, sizeof(b->banner), "Open Sea Ambush!");
    } else if (preset == ENCOUNTER_KRAKEN_PACK) {
        b->enemy_count = 2;
        set_battle_enemy(&b->enemies[0], "Abyssal Kraken", "Ink Tempest", SPR_ENEMY_KRAKEN,
            field_idx, false, 162, 22, 5, (int16_t)(right_base - 14), 108, (int16_t)(right_base + 54),
            2, 2, 3, LOCK_SWORD, LOCK_SUN, LOCK_STAR);
        set_battle_enemy(&b->enemies[1], "Tidal Serpent", "Wave Lash", SPR_ENEMY_SEA_SERPENT,
            field_idx, false, 118, 19, 4, (int16_t)(right_base + 16), 142, (int16_t)(right_base + 74),
            1, 2, 1, LOCK_STAR, LOCK_NONE, LOCK_NONE);
        copy_str_safe(b->banner, sizeof(b->banner), "Terror of the Deep!");
    } else {
        b->enemy_count = 2;
        set_battle_enemy(&b->enemies[0], "Gloomcap", "Spore Burst", SPR_ENEMY_GLOOMCAP,
            field_idx, false, 88, 15, 2, (int16_t)(right_base - 12), 112, (int16_t)(right_base + 52),
            2, 2, 2, LOCK_SUN, LOCK_STAR, LOCK_NONE);
        set_battle_enemy(&b->enemies[1], "Thornling", "Briar Flurry", SPR_ENEMY_THORNLING,
            field_idx, false, 92, 16, 3, (int16_t)(right_base + 14), 142, (int16_t)(right_base + 74),
            0, 2, 0, LOCK_NONE, LOCK_NONE, LOCK_NONE);
        copy_str_safe(b->banner, sizeof(b->banner), "Meadow Encounter!");
    }
}

uint8_t hearth_resolve_battle_biome(const HearthState *st) {
    uint8_t z = st->zone_id;
    if (z == ZONE_EVERTALE_WORLD) {
        uint16_t tx = (uint16_t)((uint16_t)WRAP_GLOBE_PX_X(FP_PX(st->hero_fx)) >> 4);
        uint16_t ty = (uint16_t)((uint16_t)wrap_globe_px_y(FP_PX(st->hero_fy)) >> 4);
        uint8_t bg1 = 0u, bg2 = 0u, col = 0u, reg = 0u;
        hearth_globe_cell(tx, ty, &bg1, &bg2, &col, &reg);
        if (st->active_vehicle == VEH_RAFT || st->active_vehicle == VEH_SHIP ||
            bg1 == T_WORLD_OCEAN || bg1 == T_WORLD_SHALLOW) {
            return (reg == REGION_PARADISE && bg1 == T_WORLD_SHALLOW)
                ? (uint8_t)BIOME_PARADISE : (uint8_t)BIOME_SEA;
        }
        if (bg1 == T_WORLD_SNOW || reg == REGION_FROSTMERE) return (uint8_t)BIOME_FROST;
        if (bg1 == T_WORLD_LAVA || reg == REGION_VOLCANO)   return (uint8_t)BIOME_VOLCANO;
        if (bg1 == T_WORLD_SAND || reg == REGION_DESERT)    return (uint8_t)BIOME_DESERT;
        if (bg1 == T_WORLD_BEACH || bg1 == T_WORLD_CORAL || reg == REGION_PARADISE) {
            return (uint8_t)BIOME_PARADISE;
        }
        if (bg1 == T_WORLD_FOREST || bg1 == T_WORLD_JUNGLE || reg == REGION_CANOPY) {
            return (uint8_t)BIOME_FOREST;
        }
        if (bg1 == T_WORLD_TECH || reg == REGION_AETHERIS)  return (uint8_t)BIOME_BOARHOLD;
        if (bg1 == T_WORLD_TOWN || bg1 == T_WORLD_CASTLE)   return (uint8_t)BIOME_TOWN;
        if (bg1 == T_WORLD_PEAK || bg1 == T_WORLD_RUINS)    return (uint8_t)BIOME_SHRINE;
        return (uint8_t)BIOME_MEADOW;
    }
    if (z == ZONE_ROWAN_HOME || z == ZONE_ROWAN_UPSTAIRS ||
        z == ZONE_ALDER_STATION || z == ZONE_WITCH_HOUSE ||
        (z >= ZONE_ALDER_DEPOT && z <= ZONE_BABANA_TENT)) {
        return (uint8_t)BIOME_INTERIOR;
    }
    if (z == ZONE_ALDERBROOK || z == ZONE_SUNHILL_MARKET ||
        z == ZONE_WHISKERBURGH || z == ZONE_CASTLE_GATE) {
        return (uint8_t)BIOME_TOWN;
    }
    if (z == ZONE_WHISPERING_WOODS || z == ZONE_BRAMBLE_EDGE || z == ZONE_DEEP_WOODS) {
        return (uint8_t)BIOME_FOREST;
    }
    if (z == ZONE_HOLLOW_GLADE || z == ZONE_ALDER_GRAVEYARD) return (uint8_t)BIOME_SHRINE;
    if (z == ZONE_SEWERS || z == ZONE_MISTY_SWAMP)           return (uint8_t)BIOME_SEWER;
    if (z == ZONE_BOARHOLD)     return (uint8_t)BIOME_BOARHOLD;
    if (z == ZONE_BABANA_OASIS) return (uint8_t)BIOME_DESERT;
    if (z == ZONE_CORAL_COVE || z == ZONE_TIMBER_PIER) return (uint8_t)BIOME_PARADISE;
    if (z == ZONE_SUNKEN_RUINS) return (uint8_t)BIOME_SEA;
    return (uint8_t)BIOME_MEADOW;
}

void hearth_start_battle(HearthState *st, uint8_t preset, uint8_t biome, int8_t field_idx) {
    uint16_t w, h;
    uint8_t lim;
    int16_t right_base, left_base;
    HearthBattleState *b;
    uint8_t i, pcnt;

    if (biome == (uint8_t)BIOME_AUTO || biome >= (uint8_t)BIOME_COUNT) {
        biome = hearth_resolve_battle_biome(st);
    }

    get_ppu_dims(st, &w, &h, &lim);
    right_base = (w == 256) ? 188 : 236;
    left_base  = (w == 256) ? 68  : 84;

    pcnt = (st->party_count > 0u && st->party_count <= HEARTH_MAX_PARTY) ? st->party_count : 3u;
    if (st->active_slot >= pcnt || st->party[st->active_slot].hp <= 0) {
        st->active_slot = 0u;
        for (i = 0u; i < pcnt; i++) {
            if (st->party[i].hp > 0) { st->active_slot = i; break; }
        }
    }

    b = &st->battle;
    hearth_memset(b, 0, (uint16_t)sizeof(*b));
    b->active = true;
    b->biome = biome;
    b->phase = BPHASE_INTRO;
    b->active_slot = st->active_slot;
    b->prev_slot = st->active_slot;
    b->swap_arc_fp = FP_ONE;
    b->hero_home_x = left_base;
    b->hero_home_y = 126;
    b->hero_x = (int16_t)(left_base - 54);
    b->hero_y = 126;
    b->return_start_x = left_base;
    b->return_start_y = 126;
    b->hero_scale_x_fp = FP_ONE;
    b->hero_scale_y_fp = FP_ONE;
    b->wizard_back_x = (int16_t)((left_base > 46) ? (left_base - 42) : 24);
    b->wizard_back_y = 130;
    b->field_enemy_idx = field_idx;
    b->encounter_preset = preset;
    b->is_boss_battle = (preset == ENCOUNTER_SHRINE_BOSS || preset == ENCOUNTER_SEWER_BOSS ||
                         preset == ENCOUNTER_IRONFANG_BOSS || preset == ENCOUNTER_SANDWORM_BOSS);

    if (field_idx < 0) {
        for (i = 0u; i < pcnt; i++) {
            st->party[i].hp = st->party[i].max_hp;
            st->party[i].mp = st->party[i].max_mp;
        }
        if (st->potions < 2u) st->potions = 2u;
    }

    populate_battle_preset(b, preset, field_idx, right_base);

    b->banner_frames = 60;
    st->dialogue.active = false;
    st->shop.active = false;
    st->fishing.active = false;
    st->mode = MODE_BATTLE;
    push_sfx(st, SFX_BATTLE_SWOOP);
    build_ppu_packet(st);
}

static void begin_enemy_turn(HearthBattleState *b) {
    b->enemy_turn_idx = 0;
    b->phase = BPHASE_ENEMY_SELECT;
    b->phase_timer = 0;
    b->turn_pause_frames = 22u;
    b->parry_counter_pending = false;
    b->ring.active = false;
    b->ring.is_serenade = false;
}

static void active_move_props(
    const HearthPartyMember *actor, uint8_t action,
    uint8_t *out_anim, uint8_t *out_vfx, uint8_t *out_kind,
    bool *out_is_heal, bool *out_is_aoe
) {
    if (action == 1u) {
        *out_anim = actor->skill_anim;
        *out_vfx = actor->skill_vfx;
        *out_kind = (actor->skill_kind != LOCK_NONE) ? actor->skill_kind : actor->basic_kind;
        *out_is_heal = actor->skill_is_heal;
        *out_is_aoe = actor->skill_is_aoe;
    } else if (action == 2u) {
        *out_anim = actor->skill2_anim;
        *out_vfx = actor->skill2_vfx;
        *out_kind = (actor->skill2_kind != LOCK_NONE) ? actor->skill2_kind : actor->basic_kind;
        *out_is_heal = actor->skill2_is_heal;
        *out_is_aoe = actor->skill2_is_aoe;
    } else {
        *out_anim = actor->basic_anim;
        *out_vfx = actor->basic_vfx;
        *out_kind = actor->basic_kind;
        *out_is_heal = false;
        *out_is_aoe = false;
    }
}

static void set_battle_vfx(
    HearthBattleState *b, uint8_t kind, uint16_t dur,
    int16_t x, int16_t y, int16_t tx, int16_t ty
) {
    b->vfx_kind = kind;
    b->vfx_timer = 0;
    b->vfx_dur = dur;
    b->vfx_x = x;
    b->vfx_y = y;
    b->vfx_tx = tx;
    b->vfx_ty = ty;
}

static void award_battle_victory(HearthState *st) {
    HearthBattleState *b = &st->battle;
    uint32_t exp_sum = 0u;
    uint32_t g_sum = 0u;
    uint8_t i, pcnt;

    for (i = 0u; i < b->enemy_count; i++) {
        exp_sum += (uint32_t)((b->enemies[i].max_hp * 5) / 8);
        g_sum += (uint32_t)((b->enemies[i].max_hp * 3) / 8);
    }
    if (b->is_boss_battle) {
        exp_sum += 55u;
        g_sum += 48u;
    }
    exp_sum += (uint32_t)(b->combos * 4u + b->locks_broken * 5u);
    g_sum += (uint32_t)(b->parries * 3u);
    if (exp_sum < 36u) exp_sum = 36u;
    if (g_sum < 22u) g_sum = 22u;

    b->exp_earned = (uint16_t)exp_sum;
    b->guilders_earned = (uint16_t)g_sum;
    st->guilders = (uint16_t)(st->guilders + b->guilders_earned);
    st->hero_exp = (uint16_t)(st->hero_exp + b->exp_earned);
    if (st->exp_to_next == 0u) st->exp_to_next = 60u;

    b->leveled_up = false;
    b->new_level = st->hero_level;
    pcnt = (st->party_count > 0u && st->party_count <= HEARTH_MAX_PARTY) ? st->party_count : 3u;
    while (st->hero_exp >= st->exp_to_next && st->hero_level < 30u) {
        st->hero_exp = (uint16_t)(st->hero_exp - st->exp_to_next);
        st->hero_level++;
        st->exp_to_next = (uint16_t)(45u + (uint16_t)st->hero_level * 22u);
        b->leveled_up = true;
        b->new_level = st->hero_level;
        for (i = 0u; i < pcnt; i++) {
            st->party[i].max_hp = (int16_t)(st->party[i].max_hp + 8);
            st->party[i].hp = st->party[i].max_hp;
            st->party[i].max_mp = (int16_t)(st->party[i].max_mp + 3);
            st->party[i].mp = st->party[i].max_mp;
            st->party[i].atk = (int16_t)(st->party[i].atk + 2);
            st->party[i].def = (int16_t)(st->party[i].def + 1);
        }
    }

    b->phase = BPHASE_VICTORY_POSE;
    b->phase_timer = 0;
    b->ring.active = false;
    b->ring.is_serenade = false;
    push_sfx(st, SFX_VICTORY_FANFARE);
    if (b->leveled_up) {
        copy_str_safe(b->banner, sizeof(b->banner), "LEVEL UP! Victory!");
    } else if (b->tamed_name != NULL) {
        copy_str_safe(b->banner, sizeof(b->banner), "Familiar Tamed! Victory!");
    } else {
        copy_str_safe(b->banner, sizeof(b->banner), "Victory!");
    }
    b->banner_frames = 90;
}

static void add_tamed_familiar(HearthState *st, const HearthBattleEnemy *e, bool perfect_sync) {
    HearthPartyMember m;
    uint8_t dst_slot;
    int16_t hp_base, mp_base, atk_base, def_base;

    hearth_memset(&m, 0, (uint16_t)sizeof(m));
    hp_base = (int16_t)(e->max_hp + 34 + (perfect_sync ? 10 : 0));
    if (hp_base > 160) hp_base = 160;
    mp_base = (int16_t)(30 + (perfect_sync ? 6 : 0));
    atk_base = (int16_t)(e->atk + 4 + (perfect_sync ? 3 : 0));
    def_base = (int16_t)(e->def + 7 + (perfect_sync ? 2 : 0));

    m.name = e->name;
    m.sprite_id = e->sprite_id;
    m.hp = hp_base; m.max_hp = hp_base;
    m.mp = mp_base; m.max_mp = mp_base;
    m.atk = atk_base; m.def = def_base;

    switch (e->sprite_id) {
        case SPR_ENEMY_FROST_YETI:
            m.basic_name = "Snow Clobber";  m.basic_kind = LOCK_SWORD; m.basic_anim = MANIM_POUNCE_FLURRY; m.basic_vfx = BVFX_FROST_SHARD;
            m.skill_name = "Glacier Slam";  m.skill_kind = LOCK_SUN;   m.skill_cost = 6; m.skill_is_heal = false; m.skill_is_aoe = false; m.skill_anim = MANIM_METEOR_LEAP;   m.skill_vfx = BVFX_FROST_SHARD;
            m.skill2_name = "Blizzard Roar"; m.skill2_kind = LOCK_STAR; m.skill2_cost = 7; m.skill2_is_heal = false; m.skill2_is_aoe = true; m.skill2_anim = MANIM_BEAM_NOVA;    m.skill2_vfx = BVFX_FROST_SHARD;
            break;
        case SPR_ENEMY_MAGMA_GOLEM:
            m.basic_name = "Basalt Fist";   m.basic_kind = LOCK_SWORD; m.basic_anim = MANIM_POUNCE_FLURRY; m.basic_vfx = BVFX_FLAME_WHEEL;
            m.skill_name = "Molten Quake";  m.skill_kind = LOCK_SUN;   m.skill_cost = 7; m.skill_is_heal = false; m.skill_is_aoe = true;  m.skill_anim = MANIM_METEOR_LEAP;   m.skill_vfx = BVFX_SOLAR_METEOR;
            m.skill2_name = "Lava Wheel";   m.skill2_kind = LOCK_STAR; m.skill2_cost = 6; m.skill2_is_heal = false; m.skill2_is_aoe = false; m.skill2_anim = MANIM_SPIN_DASH;    m.skill2_vfx = BVFX_FLAME_WHEEL;
            break;
        case SPR_ENEMY_AETHER_DRONE:
            m.basic_name = "Pulse Bolt";    m.basic_kind = LOCK_STAR;  m.basic_anim = MANIM_STAR_VOLLEY;   m.basic_vfx = BVFX_STAR_BOLT;
            m.skill_name = "Arc Beam";      m.skill_kind = LOCK_SUN;   m.skill_cost = 6; m.skill_is_heal = false; m.skill_is_aoe = false; m.skill_anim = MANIM_BEAM_NOVA;     m.skill_vfx = BVFX_LASER_BEAM;
            m.skill2_name = "Ion Sweep";    m.skill2_kind = LOCK_STAR; m.skill2_cost = 8; m.skill2_is_heal = false; m.skill2_is_aoe = true; m.skill2_anim = MANIM_CYCLONE_SWEEP; m.skill2_vfx = BVFX_PRISM_NOVA;
            break;
        case SPR_ENEMY_SEA_SERPENT:
        case SPR_ENEMY_KRAKEN:
            m.basic_name = "Tidal Lash";    m.basic_kind = LOCK_SWORD; m.basic_anim = MANIM_CYCLONE_SWEEP; m.basic_vfx = BVFX_FROST_SHARD;
            m.skill_name = "Abyssal Surge"; m.skill_kind = LOCK_STAR;  m.skill_cost = 7; m.skill_is_heal = false; m.skill_is_aoe = true;  m.skill_anim = MANIM_BEAM_NOVA;     m.skill_vfx = BVFX_PRISM_NOVA;
            m.skill2_name = "Sea Dew";      m.skill2_kind = LOCK_NONE; m.skill2_cost = 7; m.skill2_is_heal = true;  m.skill2_is_aoe = false; m.skill2_anim = MANIM_HEAL_BLOOM;   m.skill2_vfx = BVFX_HEAL_BLOOM;
            break;
        case SPR_ENEMY_CORAL_CRAB:
            m.basic_name = "Pincer Rush";   m.basic_kind = LOCK_SWORD; m.basic_anim = MANIM_SPIN_DASH;     m.basic_vfx = BVFX_STAFF_ARC;
            m.skill_name = "Reef Slam";     m.skill_kind = LOCK_SUN;   m.skill_cost = 6; m.skill_is_heal = false; m.skill_is_aoe = false; m.skill_anim = MANIM_METEOR_LEAP;   m.skill_vfx = BVFX_FROST_SHARD;
            m.skill2_name = "Shell Whirl";  m.skill2_kind = LOCK_STAR; m.skill2_cost = 6; m.skill2_is_heal = false; m.skill2_is_aoe = true; m.skill2_anim = MANIM_CYCLONE_SWEEP; m.skill2_vfx = BVFX_ACORN_SPIN;
            break;
        case SPR_ENEMY_SCORPION:
            m.basic_name = "Amber Sting";   m.basic_kind = LOCK_SWORD; m.basic_anim = MANIM_POUNCE_FLURRY; m.basic_vfx = BVFX_FLAME_WHEEL;
            m.skill_name = "Dune Meteor";   m.skill_kind = LOCK_SUN;   m.skill_cost = 6; m.skill_is_heal = false; m.skill_is_aoe = false; m.skill_anim = MANIM_METEOR_LEAP;   m.skill_vfx = BVFX_SOLAR_METEOR;
            m.skill2_name = "Sand Whirl";   m.skill2_kind = LOCK_STAR; m.skill2_cost = 6; m.skill2_is_heal = false; m.skill2_is_aoe = true; m.skill2_anim = MANIM_CYCLONE_SWEEP; m.skill2_vfx = BVFX_FLAME_WHEEL;
            break;
        case SPR_ENEMY_DUSK_MOTH:
            m.basic_name = "Wing Bolt";     m.basic_kind = LOCK_STAR;  m.basic_anim = MANIM_STAR_VOLLEY;   m.basic_vfx = BVFX_STAR_BOLT;
            m.skill_name = "Prism Dust";    m.skill_kind = LOCK_STAR;  m.skill_cost = 7; m.skill_is_heal = false; m.skill_is_aoe = true;  m.skill_anim = MANIM_BEAM_NOVA;     m.skill_vfx = BVFX_PRISM_NOVA;
            m.skill2_name = "Lunar Dew";    m.skill2_kind = LOCK_NONE; m.skill2_cost = 6; m.skill2_is_heal = true;  m.skill2_is_aoe = false; m.skill2_anim = MANIM_HEAL_BLOOM;   m.skill2_vfx = BVFX_HEAL_BLOOM;
            break;
        default:
            m.basic_name = "Wild Rush";     m.basic_kind = LOCK_SWORD; m.basic_anim = MANIM_SPIN_DASH;     m.basic_vfx = BVFX_ACORN_SPIN;
            m.skill_name = "Grove Slam";    m.skill_kind = LOCK_SUN;   m.skill_cost = 6; m.skill_is_heal = false; m.skill_is_aoe = false; m.skill_anim = MANIM_METEOR_LEAP;   m.skill_vfx = BVFX_SOLAR_METEOR;
            m.skill2_name = "Briar Whirl";  m.skill2_kind = LOCK_STAR; m.skill2_cost = 6; m.skill2_is_heal = false; m.skill2_is_aoe = true; m.skill2_anim = MANIM_CYCLONE_SWEEP; m.skill2_vfx = BVFX_STAR_BOLT;
            break;
    }

    if (st->party_count < HEARTH_MAX_PARTY) {
        dst_slot = st->party_count;
        st->party_count++;
    } else {
        dst_slot = (uint8_t)(HEARTH_MAX_PARTY - 1u);
    }
    m.slot = dst_slot;
    st->party[dst_slot] = m;
    st->tamed_count++;
    st->battle.tamed_name = e->name;
    mark_bestiary_sprite(st, e->sprite_id);
}

static bool any_enemy_charmed(const HearthBattleState *b) {
    uint8_t i;
    for (i = 0u; i < b->enemy_count; i++) {
        if (b->enemies[i].alive && b->enemies[i].charmed) return true;
    }
    return false;
}

static bool any_enemy_dying(const HearthBattleState *b) {
    uint8_t i;
    for (i = 0u; i < b->enemy_count; i++) {
        if (b->enemies[i].dying_frames > 0u) return true;
    }
    return false;
}

static void battle_kill_enemy(HearthState *st, HearthBattleEnemy *e) {
    e->hp = 0;
    e->alive = false;
    e->charmed = false;
    e->dying_frames = 26u;
    e->flash_frames = 10u;
    e->scale_x_fp = 320;
    e->scale_y_fp = 200;
    spawn_burst(st, 4, e->home_x, (int16_t)(e->home_y - 12), 14, 3, 4, true);
}

static void battle_add_spirit(HearthState *st, uint8_t amount) {
    uint8_t prev = HS.spirit_gauge;
    uint16_t next;
    if (amount == 0u || prev >= 100u) return;
    next = (uint16_t)((uint16_t)prev + (uint16_t)amount);
    if (next > 100u) next = 100u;
    HS.spirit_gauge = (uint8_t)next;
    if (prev < 100u && HS.spirit_gauge >= 100u) {
        push_sfx(st, SFX_HEART_GIVE);
        spawn_burst(st, 3, HS.battle.hero_home_x, (int16_t)(HS.battle.hero_home_y - 16), 14, 3, 11, true);
        spawn_ftext(st, HS.battle.hero_home_x, (int16_t)(HS.battle.hero_home_y - 44), "HEARTBURST!", 3, 11, false);
    }
}

static void battle_apply_subhit(HearthState *st, int16_t pct, bool is_aoe, bool can_kill) {
    HearthBattleState *b = &HS.battle;
    HearthPartyMember *actor = &HS.party[b->active_slot];
    uint8_t i;
    bool hit_any = false;

    for (i = 0u; i < b->enemy_count; i++) {
        HearthBattleEnemy *e;
        int16_t raw, dmg;
        char dtxt[16];
        if (!is_aoe && i != b->selected_enemy) continue;
        e = &b->enemies[i];
        if (!e->alive) continue;

        raw = (int16_t)(((int32_t)actor->atk * (int32_t)pct) / 100 - (e->def >> 1));
        dmg = (raw < 3) ? 3 : raw;
        if (!can_kill && e->hp <= dmg) {
            dmg = (e->hp > 1) ? (int16_t)(e->hp - 1) : 0;
        }
        if (dmg <= 0) continue;
        hit_any = true;
        e->hp = (e->hp > dmg) ? (int16_t)(e->hp - dmg) : 0;
        e->flash_frames = 5u;
        e->hurt_frames = 9u;
        e->scale_x_fp = 296;
        e->scale_y_fp = 216;
        e->x = (int16_t)(e->home_x + 4);
        spawn_burst(st, 3, e->home_x, (int16_t)(e->home_y - 12), 6, 3, 11, true);
        fmt_int_text(dtxt, sizeof(dtxt), "", dmg, "");
        spawn_ftext(st, (int16_t)(e->home_x + hearth_prng_range(&HS.prng, -7, 7)),
                    (int16_t)(e->home_y - 22), dtxt, 3, 12, false);
        if (can_kill && e->hp <= 0) {
            battle_kill_enemy(st, e);
        }
    }
    if (hit_any) {
        push_sfx(st, SFX_HIT_NORMAL);
        set_hitstop(st, 2u);
        add_shake(st, 2, 4);
    }
}

static void battle_boss_opener_hit(HearthState *st, const HearthBattleEnemy *e) {
    HearthBattleState *b = &HS.battle;
    HearthPartyMember *actor = &HS.party[b->active_slot];
    int16_t raw = (int16_t)(((int32_t)e->atk * 48) / 100 - (actor->def >> 1));
    int16_t dmg = (raw < 3) ? 3 : raw;
    char dtxt[16];
    if (b->hero_guarding) dmg = (int16_t)((dmg * 60) / 100);
    if (dmg < 2) dmg = 2;
    if (actor->hp <= dmg) dmg = (actor->hp > 1) ? (int16_t)(actor->hp - 1) : 0;
    if (dmg <= 0) return;

    actor->hp = (int16_t)(actor->hp - dmg);
    b->hero_flash_frames = 6u;
    b->hero_scale_x_fp = 290;
    b->hero_scale_y_fp = 224;
    push_sfx(st, SFX_HIT_NORMAL);
    set_hitstop(st, 2u);
    add_shake(st, 3, 6);
    spawn_burst(st, 3, b->hero_home_x, (int16_t)(b->hero_home_y - 12), 7, 3, 10, true);
    fmt_int_text(dtxt, sizeof(dtxt), "-", dmg, "");
    spawn_ftext(st, (int16_t)(b->hero_home_x - 8), (int16_t)(b->hero_home_y - 26), dtxt, 3, 10, false);
    battle_add_spirit(st, 4u);
}

static bool move_is_flurry(uint8_t anim) {
    return (anim == MANIM_STAR_VOLLEY || anim == MANIM_POUNCE_FLURRY ||
            anim == MANIM_CYCLONE_SWEEP || anim == MANIM_SPIN_DASH);
}

static void resolve_player_strike(HearthState *st, bool is_followup) {
    HearthBattleState *b = &st->battle;
    HearthPartyMember *actor = &st->party[b->active_slot];
    uint8_t anim, vfx, strike_kind;
    bool is_heal, is_aoe;
    bool is_perfect = (b->timed_result == 1u);
    bool is_good    = (b->timed_result == 2u);
    uint8_t i, li;

    active_move_props(actor, b->active_action, &anim, &vfx, &strike_kind, &is_heal, &is_aoe);
    (void)vfx;
    (void)is_heal;

    if (is_followup) {
        b->combos++;
        actor->mp = (int16_t)((actor->mp + 4 > actor->max_mp) ? actor->max_mp : actor->mp + 4);
        push_sfx(st, SFX_HIT_CRITICAL);
        set_hitstop(st, st->tuning.hitstop_crit_f);
        add_shake(st, 4, 10);
        st->flash_level = 6;
        spawn_ftext(st, b->hero_home_x, (int16_t)(b->hero_home_y - 34), "+4 MP", 3, 15, false);
    } else if (is_perfect) {
        push_sfx(st, SFX_HIT_CRITICAL);
        set_hitstop(st, st->tuning.hitstop_crit_f);
        add_shake(st, 3, 8);
        st->flash_level = 4;
        spawn_ftext(st, b->hero_x, (int16_t)(b->hero_y - 30), "Perfect!", 3, 11, false);
        battle_add_spirit(st, 6u);
    } else {
        push_sfx(st, SFX_HIT_NORMAL);
        set_hitstop(st, st->tuning.hitstop_normal_f);
        add_shake(st, 2, 5);
        battle_add_spirit(st, 3u);
    }

    for (i = 0; i < b->enemy_count; i++) {
        HearthBattleEnemy *e;
        int32_t mult;
        int16_t raw, dmg;
        char dmg_txt[16];
        int match;
        bool all_broken;
        bool can_charm;

        if (!is_aoe && i != b->selected_enemy) continue;
        e = &b->enemies[i];
        if (!e->alive) continue;

        mult = (b->active_action == 0u) ? 100 : (is_aoe ? 112 : 138);
        if (!is_followup && move_is_flurry(anim)) {
            /* Two 28% rhythmic sub-hits already landed during the lunge! */
            mult = (mult * 62) / 100;
        }
        if (is_followup) mult = (mult * 42) / 100;
        else if (is_good) mult = (mult * 114) / 100;
        if (!is_followup && b->guard_momentum > 0u) {
            mult = (mult * 130) / 100;
        }
        if (e->staggered) mult = (mult * 135) / 100;

        raw = (int16_t)((actor->atk * mult) / 100 - e->def + hearth_prng_range(&st->prng, -1, 2));
        dmg = (raw < 4) ? 4 : raw;
        e->hp = (e->hp > dmg) ? (int16_t)(e->hp - dmg) : 0;
        e->flash_frames = 10;
        e->hurt_frames = 18;
        e->scale_x_fp = 325;
        e->scale_y_fp = 195;
        e->x = (int16_t)(e->home_x + 8);

        spawn_burst(st, 3, e->home_x, (int16_t)(e->home_y - 12), (is_perfect || is_followup) ? 14 : 8,
                    3, (is_perfect || is_followup) ? 11 : 12, true);

        fmt_int_text(dmg_txt, sizeof(dmg_txt), "", dmg, is_followup ? "!" : "");
        spawn_ftext(st, (int16_t)(e->home_x + hearth_prng_range(&st->prng, -5, 5)),
                    (int16_t)(e->home_y - (is_followup ? 34 : 24)),
                    dmg_txt, 3, (is_followup || is_perfect) ? 11 : 12, false);

        if (e->charge_turns > 0 && e->lock_count > 0 && e->hp > 0) {
            match = -1;
            for (li = 0; li < e->lock_count; li++) {
                if (!e->broken_locks[li] && e->locks[li] == strike_kind) {
                    match = (int)li;
                    break;
                }
            }
            if (match >= 0) {
                e->broken_locks[match] = true;
                b->locks_broken++;
                spawn_burst(st, 4, e->home_x, (int16_t)(e->home_y - 34), 10, 0, 4, true);

                all_broken = true;
                for (li = 0; li < e->lock_count; li++) {
                    if (!e->broken_locks[li]) { all_broken = false; break; }
                }
                if (all_broken) {
                    e->charge_turns = 0;
                    e->lock_count = 0;
                    e->staggered = true;
                    push_sfx(st, SFX_LOCK_ALL_BREAK);
                    set_hitstop(st, (uint8_t)(st->tuning.hitstop_crit_f + 3));
                    add_shake(st, 5, 14);
                    spawn_ftext(st, e->home_x, (int16_t)(e->home_y - 44), "Shattered!", 0, 4, false);
                    battle_add_spirit(st, 12u);
                } else {
                    push_sfx(st, SFX_LOCK_BREAK);
                    spawn_ftext(st, e->home_x, (int16_t)(e->home_y - 40), "Lock Break!", 3, 15, false);
                    battle_add_spirit(st, 6u);
                }
            }
        }

        /* Ni no Kuni PS3-style Heart-Capture: Selective Smitten chance so taming feels special! */
        can_charm = (!e->is_boss && !e->charmed && st->hero_level >= e->tame_level && !any_enemy_charmed(b));
        if (can_charm && (e->hp <= 0 || (int32_t)e->hp * 100 <= (int32_t)e->max_hp * 35)) {
            int16_t chance;
            if (e->hp <= 0 && st->tamed_count == 0u) {
                chance = 65;
            } else if (e->hp <= 0) {
                chance = (is_perfect || is_followup) ? 48 : 34;
            } else {
                chance = (is_perfect || is_followup) ? 32 : 20;
            }
            if (hearth_prng_range(&st->prng, 1, 100) <= chance) {
                e->hp = 1;
                e->alive = true;
                e->charmed = true;
                e->charm_turns = 2u;
                e->staggered = true;
                e->charge_turns = 0u;
                e->lock_count = 0u;
                push_sfx(st, SFX_HEART_GIVE);
                spawn_burst(st, 5, e->home_x, (int16_t)(e->home_y - 24), 14, 3, 10, true);
                spawn_ftext(st, e->home_x, (int16_t)(e->home_y - 44), "Smitten!", 3, 10, false);
                copy_str_safe(b->banner, sizeof(b->banner), "Hearts! Use SERENADE to tame!");
                b->banner_frames = 90;
                continue;
            }
        }

        if (e->hp <= 0) {
            battle_kill_enemy(st, e);
        }
    }
    if (!is_followup && b->guard_momentum > 0u) {
        spawn_ftext(st, b->hero_home_x, (int16_t)(b->hero_home_y - 40), "Focus +30%!", 3, 15, false);
        b->guard_momentum = 0u;
    }
}

static void resolve_enemy_hit(HearthState *st, HearthBattleEnemy *e) {
    HearthBattleState *b = &st->battle;
    HearthPartyMember *actor = &st->party[b->active_slot];
    bool is_special = (e->charge_turns == 1);
    bool is_parried = (b->timed_result == 1);
    int32_t base = (e->atk * (is_special ? 155 : 100)) / 100 - (actor->def * 6) / 10;
    int16_t dmg = (int16_t)(base + hearth_prng_range(&st->prng, -1, 2));
    uint8_t sp_gain;
    char txt[16];

    if (dmg < 3) dmg = 3;
    if (b->hero_guarding) dmg = (int16_t)((dmg * 55) / 100);
    if (is_parried) {
        dmg = (int16_t)((dmg * 35) / 100);
        if (dmg < 1) dmg = 1;
        b->parries++;
        actor->mp = (int16_t)((actor->mp + 4 > actor->max_mp) ? actor->max_mp : actor->mp + 4);
        push_sfx(st, SFX_PARRY_CLANG);
        set_hitstop(st, (uint8_t)(st->tuning.hitstop_parry_f + 2));
        add_shake(st, 3, 8);
        spawn_burst(st, 3, b->hero_home_x, (int16_t)(b->hero_home_y - 12), 14, 3, 15, true);
        spawn_ftext(st, b->hero_home_x, (int16_t)(b->hero_home_y - 36), "Perfect Parry!", 3, 15, false);
        sp_gain = 10u;
    } else {
        int16_t sp_calc = (int16_t)((dmg * 2) / 3);
        if (sp_calc < 4) sp_calc = 4;
        if (sp_calc > 14) sp_calc = 14;
        sp_gain = (uint8_t)sp_calc;
        push_sfx(st, SFX_HURT);
        set_hitstop(st, st->tuning.hitstop_normal_f);
        add_shake(st, is_special ? 5 : 3, 9);
        spawn_burst(st, 3, b->hero_home_x, (int16_t)(b->hero_home_y - 12), 10, 3, 10, true);
    }

    fmt_int_text(txt, sizeof(txt), "-", dmg, "");
    spawn_ftext(st, (int16_t)(b->hero_home_x + 10), (int16_t)(b->hero_home_y - 22),
                txt, 3, is_parried ? 15 : 10, false);

    actor->hp = (actor->hp > dmg) ? (int16_t)(actor->hp - dmg) : 0;
    b->hero_flash_frames = 10;
    b->hero_scale_x_fp = 310;
    b->hero_scale_y_fp = 205;
    battle_add_spirit(st, sp_gain);
    if (is_parried && actor->hp > 0 && e->alive && !e->charmed) {
        b->parry_counter_pending = true;
    }
}

static void use_battle_item(HearthState *st) {
    HearthBattleState *b = &st->battle;
    uint8_t p_idx;
    uint8_t pcnt = (st->party_count > 0u && st->party_count <= HEARTH_MAX_PARTY) ? st->party_count : 3u;
    if (st->potions > 0) {
        st->potions--;
        for (p_idx = 0u; p_idx < pcnt; p_idx++) {
            st->party[p_idx].hp = (int16_t)((st->party[p_idx].hp + 45 > st->party[p_idx].max_hp) ? st->party[p_idx].max_hp : st->party[p_idx].hp + 45);
            st->party[p_idx].mp = (int16_t)((st->party[p_idx].mp + 10 > st->party[p_idx].max_mp) ? st->party[p_idx].max_mp : st->party[p_idx].mp + 10);
        }
        push_sfx(st, SFX_HEAL);
        spawn_burst(st, 5, b->hero_x, (int16_t)(b->hero_y - 10), 12, 0, 4, true);
        spawn_ftext(st, b->hero_x, (int16_t)(b->hero_y - 28), "Tonic +45 HP", 0, 4, false);
        begin_enemy_turn(b);
    } else if (st->snacks > 0) {
        st->snacks--;
        for (p_idx = 0u; p_idx < pcnt; p_idx++) {
            st->party[p_idx].hp = st->party[p_idx].max_hp;
            st->party[p_idx].mp = st->party[p_idx].max_mp;
        }
        push_sfx(st, SFX_HEAL);
        spawn_burst(st, 5, b->hero_x, (int16_t)(b->hero_y - 10), 14, 3, 11, true);
        spawn_ftext(st, b->hero_x, (int16_t)(b->hero_y - 28), "Snack Full!", 3, 11, false);
        begin_enemy_turn(b);
    } else if (st->babanas > 0) {
        st->babanas--;
        for (p_idx = 0u; p_idx < pcnt; p_idx++) {
            st->party[p_idx].hp = (int16_t)((st->party[p_idx].hp + 70 > st->party[p_idx].max_hp) ? st->party[p_idx].max_hp : st->party[p_idx].hp + 70);
            st->party[p_idx].mp = (int16_t)((st->party[p_idx].mp + 15 > st->party[p_idx].max_mp) ? st->party[p_idx].max_mp : st->party[p_idx].mp + 15);
        }
        push_sfx(st, SFX_HEAL);
        spawn_burst(st, 5, b->hero_x, (int16_t)(b->hero_y - 10), 14, 3, 11, true);
        spawn_ftext(st, b->hero_x, (int16_t)(b->hero_y - 28), "Babana +70!", 3, 11, false);
        begin_enemy_turn(b);
    } else if (st->star_drops > 0) {
        st->star_drops--;
        for (p_idx = 0u; p_idx < pcnt; p_idx++) {
            st->party[p_idx].mp = (int16_t)((st->party[p_idx].mp + 15 > st->party[p_idx].max_mp) ? st->party[p_idx].max_mp : st->party[p_idx].mp + 15);
        }
        push_sfx(st, SFX_HEAL);
        spawn_burst(st, 5, b->hero_x, (int16_t)(b->hero_y - 10), 10, 3, 15, true);
        spawn_ftext(st, b->hero_x, (int16_t)(b->hero_y - 28), "Star +15 MP", 3, 15, false);
        begin_enemy_turn(b);
    } else {
        push_sfx(st, SFX_CANCEL);
        spawn_ftext(st, b->hero_x, (int16_t)(b->hero_y - 26), "No Items!", 3, 10, false);
    }
}

static void step_battle_command(HearthState *st, uint16_t just_pressed) {
    HearthBattleState *b = &st->battle;
    HearthPartyMember *actor = &st->party[b->active_slot];
    uint8_t pcnt = (st->party_count > 0u && st->party_count <= HEARTH_MAX_PARTY) ? st->party_count : 3u;
    bool target_charmed;
    bool can_heartburst;
    uint8_t cmd_count;

    if (b->phase == BPHASE_SWAP_ARC) {
        const uint16_t dur = 24u;
        uint16_t prog = (uint16_t)((b->phase_timer * 342u) >> 5);
        if (prog > 256u) prog = 256u;
        b->swap_arc_fp = prog;
        if ((b->phase_timer & 1u) == 0u) {
            int16_t ax = (int16_t)(b->wizard_back_x + (((int32_t)(b->hero_home_x - b->wizard_back_x) * (int32_t)prog) >> 8));
            int16_t ay = (int16_t)(b->hero_home_y - sin_arc(b->phase_timer, dur, 34));
            spawn_particle(st, 3, ax, (int16_t)(ay - 10), 0, -40, 14, 2, 3, 15, true);
        }
        if (b->phase_timer >= dur) {
            b->hero_x = b->hero_home_x;
            b->hero_y = b->hero_home_y;
            b->hero_scale_x_fp = 345;
            b->hero_scale_y_fp = 185;
            b->hero_flash_frames = 5;
            spawn_burst(st, 3, b->hero_x, (int16_t)(b->hero_y - 4), 10, 3, 12, true);
            spawn_ftext(st, b->hero_x, (int16_t)(b->hero_y - 28), actor->name, 3, 11, false);
            b->phase = BPHASE_COMMAND;
            b->phase_timer = 0;
        }
        return;
    }

    if (!b->enemies[b->selected_enemy].alive) b->selected_enemy = first_alive_enemy(b);
    target_charmed = (b->enemies[b->selected_enemy].alive && b->enemies[b->selected_enemy].charmed);
    can_heartburst = (!target_charmed && HS.spirit_gauge >= 100u);
    cmd_count = (target_charmed || can_heartburst) ? 6u : 5u;
    if (b->selected_cmd >= cmd_count) b->selected_cmd = 0u;

    if (just_pressed & (PAD_L | PAD_R | PAD_B | PAD_START)) {
        uint8_t step_dir = (just_pressed & PAD_L) ? (uint8_t)(pcnt - 1u) : 1u;
        uint8_t step_i;
        for (step_i = 1u; step_i < pcnt; step_i++) {
            uint8_t next = (uint8_t)((b->active_slot + (uint8_t)(step_dir * step_i)) % pcnt);
            if (st->party[next].hp > 0 && next != b->active_slot) {
                b->prev_slot = b->active_slot;
                b->active_slot = next;
                st->active_slot = next;
                b->phase = BPHASE_SWAP_ARC;
                b->phase_timer = 0;
                b->swap_arc_fp = 0;
                b->hero_guarding = false;
                push_sfx(st, SFX_SUMMON_ARC);
                spawn_burst(st, 3, (int16_t)(b->wizard_back_x + 6), (int16_t)(b->wizard_back_y - 12), 10, 3, 11, true);
                return;
            }
        }
    }

    if (just_pressed & PAD_LEFT)  { b->selected_cmd = (uint8_t)((b->selected_cmd + cmd_count - 1u) % cmd_count); push_sfx(st, SFX_CURSOR); }
    if (just_pressed & PAD_RIGHT) { b->selected_cmd = (uint8_t)((b->selected_cmd + 1u) % cmd_count); push_sfx(st, SFX_CURSOR); }
    if ((just_pressed & (PAD_UP | PAD_DOWN)) && b->enemy_count > 1) {
        uint8_t other = (uint8_t)(1u - b->selected_enemy);
        if (b->enemies[other].alive) {
            b->selected_enemy = other;
            if (b->enemies[other].charmed) b->selected_cmd = 5u;
            else if (b->selected_cmd == 5u && HS.spirit_gauge < 100u) b->selected_cmd = 0u;
            push_sfx(st, SFX_CURSOR);
        }
    }

    if (just_pressed & PAD_A) {
        if (b->selected_cmd == 0u) {
            b->active_action = 0u;
            b->active_anim = actor->basic_anim;
            b->active_vfx = actor->basic_vfx;
            b->hero_guarding = false;
            b->phase = BPHASE_PLAYER_WINDUP;
            b->phase_timer = 0;
            b->timed_result = 0;
            b->timed_buffer = 0;
            push_sfx(st, SFX_CONFIRM);
            copy_str_safe(b->banner, sizeof(b->banner), actor->basic_name);
            b->banner_frames = 44;
        } else if (b->selected_cmd == 1u) {
            if (actor->mp < actor->skill_cost) {
                push_sfx(st, SFX_CANCEL);
                spawn_ftext(st, b->hero_x, (int16_t)(b->hero_y - 26), "Low MP!", 3, 10, false);
            } else {
                actor->mp = (int16_t)(actor->mp - actor->skill_cost);
                b->active_action = 1u;
                b->active_anim = actor->skill_anim;
                b->active_vfx = actor->skill_vfx;
                b->hero_guarding = false;
                b->phase = BPHASE_PLAYER_WINDUP;
                b->phase_timer = 0;
                b->timed_result = 0;
                b->timed_buffer = 0;
                push_sfx(st, SFX_SPELL_CAST);
                copy_str_safe(b->banner, sizeof(b->banner), actor->skill_name);
                b->banner_frames = 56;
            }
        } else if (b->selected_cmd == 2u) {
            if (actor->mp < actor->skill2_cost) {
                push_sfx(st, SFX_CANCEL);
                spawn_ftext(st, b->hero_x, (int16_t)(b->hero_y - 26), "Low MP!", 3, 10, false);
            } else {
                actor->mp = (int16_t)(actor->mp - actor->skill2_cost);
                b->active_action = 2u;
                b->active_anim = actor->skill2_anim;
                b->active_vfx = actor->skill2_vfx;
                b->hero_guarding = false;
                b->phase = BPHASE_PLAYER_WINDUP;
                b->phase_timer = 0;
                b->timed_result = 0;
                b->timed_buffer = 0;
                push_sfx(st, SFX_SPELL_CAST);
                copy_str_safe(b->banner, sizeof(b->banner), actor->skill2_name);
                b->banner_frames = 56;
            }
        } else if (b->selected_cmd == 3u) {
            b->hero_guarding = true;
            b->guard_momentum = 1u;
            actor->mp = (int16_t)((actor->mp + 6 > actor->max_mp) ? actor->max_mp : actor->mp + 6);
            push_sfx(st, SFX_PARRY_CLANG);
            spawn_burst(st, 3, b->hero_x, (int16_t)(b->hero_y - 12), 10, 3, 15, true);
            spawn_ftext(st, b->hero_x, (int16_t)(b->hero_y - 30), "Guard +6MP Focus!", 3, 15, false);
            copy_str_safe(b->banner, sizeof(b->banner), "Focused! Next strike +30%!");
            b->banner_frames = 46;
            battle_add_spirit(st, 5u);
            begin_enemy_turn(b);
        } else if (b->selected_cmd == 4u) {
            use_battle_item(st);
        } else if (b->selected_cmd == 5u && target_charmed) {
            HearthBattleEnemy *e = &b->enemies[b->selected_enemy];
            b->phase = BPHASE_SERENADE;
            b->phase_timer = 0;
            b->timed_result = 0;
            b->timed_buffer = 0;
            b->serenade_beats = 0u;
            b->serenade_beat_stage = 0u;
            b->serenade_used_snack = 0u;
            b->hero_guarding = false;
            push_sfx(st, SFX_HEART_TAKE);
            set_battle_vfx(b, BVFX_HEART_SERENADE, 68u,
                b->hero_home_x, (int16_t)(b->hero_home_y - 14),
                e->home_x, (int16_t)(e->home_y - 16));
            copy_str_safe(b->banner, sizeof(b->banner), "Serenade! Beat 1: Harmonize!");
            b->banner_frames = 46;
        } else if (b->selected_cmd == 5u && can_heartburst) {
            HS.spirit_gauge = 0u;
            b->phase = BPHASE_HEARTBURST;
            b->phase_timer = 0;
            b->timed_result = 0;
            b->timed_buffer = 0;
            b->hero_guarding = false;
            b->ring.active = false;
            b->ring.is_serenade = false;
            push_sfx(st, SFX_HEART_GIVE);
            HS.flash_level = 6;
            copy_str_safe(b->banner, sizeof(b->banner), "LIMIT BREAK: HEARTBURST!");
            b->banner_frames = 96;
        }
    }
}

static void position_battle_windup(HearthState *st, uint8_t anim, bool is_heal, uint16_t t, uint16_t dur) {
    HearthBattleState *b = &HS.battle;
    if (anim == MANIM_STAR_VOLLEY || anim == MANIM_BEAM_NOVA || anim == MANIM_HEAL_BLOOM) {
        /* Deliberate levitating spell chant with orbiting astral/emerald runes! */
        int16_t max_lift = (anim == MANIM_BEAM_NOVA) ? 26 : 20;
        int16_t lift = (int16_t)(((int32_t)t * (int32_t)max_lift) / (int32_t)dur);
        int16_t sway = (int16_t)((HEARTH_SIN64[(t * 3u) & 63u] * 6) >> 7);
        b->hero_x = (int16_t)(b->hero_home_x - 5 + sway);
        b->hero_y = (int16_t)(b->hero_home_y - lift);
        b->hero_scale_x_fp = 232;
        b->hero_scale_y_fp = 292;
        if ((t & 3u) == 0u) {
            int16_t ox = (int16_t)((HEARTH_SIN64[(t * 5u) & 63u] * 14) >> 7);
            int16_t oy = (int16_t)((HEARTH_SIN64[(t * 5u + 16u) & 63u] * 8) >> 7);
            uint8_t pk = is_heal ? 5u : 3u;
            uint8_t pp = is_heal ? 0u : 3u;
            uint8_t pc = is_heal ? 4u : 15u;
            spawn_particle(st, pk, (int16_t)(b->hero_x + ox), (int16_t)(b->hero_y - 12 + oy),
                0, -56, 14, 2, pp, pc, true);
        }
    } else if (anim == MANIM_METEOR_LEAP) {
        /* Two-beat coiled crouch + fiery updraft before launching skyward! */
        int16_t crouch;
        if (t < 18u) {
            crouch = (int16_t)(4 + (t >> 3));
            b->hero_scale_x_fp = 340;
            b->hero_scale_y_fp = 170;
        } else {
            crouch = (int16_t)(-10 - ((t - 18u) >> 1));
            b->hero_scale_x_fp = 215;
            b->hero_scale_y_fp = 310;
        }
        b->hero_x = (int16_t)(b->hero_home_x - (int16_t)(t >> 1));
        b->hero_y = (int16_t)(b->hero_home_y + crouch);
        if ((t & 3u) == 0u) {
            spawn_particle(st, 3, b->hero_x, (int16_t)(b->hero_y - 4),
                hearth_prng_range(&HS.prng, -90, 60), -120, 12, 2, 3, 11, true);
        }
    } else if (anim == MANIM_SPIN_DASH) {
        /* Two-pulse ground-revving windup kicking sparks behind! */
        int16_t rev = (int16_t)((t < 20u) ? (t * 3u >> 2) : 15u);
        b->hero_x = (int16_t)(b->hero_home_x - rev);
        b->hero_y = (int16_t)(b->hero_home_y + 2);
        if ((t & 4u) != 0u) { b->hero_scale_x_fp = 330; b->hero_scale_y_fp = 185; }
        else                { b->hero_scale_x_fp = 220; b->hero_scale_y_fp = 295; }
        if ((t & 3u) == 0u) {
            spawn_particle(st, 3, (int16_t)(b->hero_x - 4), (int16_t)(b->hero_y - 4),
                -125, -45, 12, 2, 3, 12, true);
        }
    } else if (anim == MANIM_CYCLONE_SWEEP) {
        /* Rising whirlwind charge with orbiting gale sparks! */
        int16_t whip = (int16_t)((HEARTH_SIN64[(t * 6u) & 63u] * 12) >> 7);
        b->hero_x = (int16_t)(b->hero_home_x + whip);
        b->hero_y = (int16_t)(b->hero_home_y - sin_arc(t, dur, 14));
        b->hero_scale_x_fp = ((t & 2u) != 0u) ? 315 : 210;
        b->hero_scale_y_fp = 240;
        if ((t & 3u) == 0u) {
            spawn_particle(st, 3, (int16_t)(b->hero_x - whip), (int16_t)(b->hero_y - 10),
                0, -70, 12, 2, 3, 15, true);
        }
    } else if (anim == MANIM_POUNCE_FLURRY) {
        /* Springy predator hop-back + low crouch ready to dart! */
        b->hero_x = (int16_t)(b->hero_home_x - sin_arc(t, dur, 18));
        if (t < 16u) {
            b->hero_y = (int16_t)(b->hero_home_y - sin_arc(t, 16u, 14));
            b->hero_scale_x_fp = 245;
            b->hero_scale_y_fp = 275;
        } else {
            b->hero_y = (int16_t)(b->hero_home_y + 3);
            b->hero_scale_x_fp = 325;
            b->hero_scale_y_fp = 190;
        }
    } else {
        /* MANIM_WAND_SLASH: heroic back-step, wand flourish & bright spark gather */
        b->hero_x = (int16_t)(b->hero_home_x - sin_arc(t, dur, 12));
        b->hero_y = (int16_t)(b->hero_home_y - sin_arc(t, dur, 8));
        if (t < 14u) { b->hero_scale_x_fp = 285; b->hero_scale_y_fp = 225; }
        else         { b->hero_scale_x_fp = 238; b->hero_scale_y_fp = 284; }
    }
}

static void step_battle_player_windup(HearthState *st) {
    HearthBattleState *b = &HS.battle;
    HearthPartyMember *actor = &HS.party[b->active_slot];
    HearthBattleEnemy *e = &b->enemies[b->selected_enemy];
    uint8_t anim, vfx, kind;
    bool is_heal, is_aoe;
    uint16_t dur = (b->active_action >= 1u) ? 40u : 30u;
    uint16_t t = b->phase_timer;

    active_move_props(actor, b->active_action, &anim, &vfx, &kind, &is_heal, &is_aoe);
    b->active_anim = anim;
    b->active_vfx = vfx;
    (void)kind;
    (void)is_aoe;

    /* Skill Callout Beat (frames 0..10): hold heroic stance + flash aura while banner locks in! */
    if (b->active_action >= 1u && t < 11u) {
        int16_t lift = (t < 6u) ? (int16_t)t : 6;
        b->hero_x = b->hero_home_x;
        b->hero_y = (int16_t)(b->hero_home_y - lift);
        b->hero_scale_x_fp = 236;
        b->hero_scale_y_fp = 286;
        if (t == 2u) {
            uint8_t pk = is_heal ? 5u : 3u;
            uint8_t pp = is_heal ? 0u : 3u;
            uint8_t pc = is_heal ? 4u : 11u;
            b->hero_flash_frames = 4u;
            spawn_burst(st, pk, b->hero_x, (int16_t)(b->hero_y - 12), 7, pp, pc, true);
        }
        return;
    }

    position_battle_windup(st, anim, is_heal, t, dur);

    if (t == 12u || t == 24u) {
        uint8_t cnt = (t == 24u) ? 8u : 5u;
        uint8_t pp = is_heal ? 0u : 3u;
        uint8_t pc = is_heal ? 4u : ((anim == MANIM_BEAM_NOVA) ? 15u : 11u);
        b->hero_flash_frames = 3;
        spawn_burst(st, 3, b->hero_x, (int16_t)(b->hero_y - 10), cnt, pp, pc, true);
        if (t == 24u && b->active_action >= 1u) push_sfx(st, SFX_CURSOR);
    }

    if (t >= dur) {
        b->phase = BPHASE_PLAYER_LUNGE;
        b->phase_timer = 0;
        b->timed_result = 0;
        b->timed_buffer = 0;
        if (is_heal) {
            set_battle_vfx(b, BVFX_HEAL_BLOOM, 48u,
                b->hero_home_x, (int16_t)(b->hero_home_y - 12),
                b->hero_home_x, (int16_t)(b->hero_home_y - 12));
        } else {
            set_battle_vfx(b, vfx, 48u,
                (int16_t)(b->hero_home_x + 12), (int16_t)(b->hero_home_y - 14),
                e->home_x, (int16_t)(e->home_y - 12));
        }
    }
}

static void position_battle_lunge(HearthState *st, uint8_t anim, uint8_t vfx) {
    HearthBattleState *b = &HS.battle;
    HearthBattleEnemy *e = &b->enemies[b->selected_enemy];
    int16_t dest_x, dest_y, arc_h = 0, extra_y = 0;
    uint16_t t = b->phase_timer;
    uint16_t prog = (uint16_t)((t * 171u) >> 5); /* Exact 0..256 over dur=48 (zero divisions!) */
    uint8_t pcol = 11u;

    if (prog > 256u) prog = 256u;
    if (vfx == BVFX_FROST_SHARD) pcol = 15u;
    else if (vfx == BVFX_FLAME_WHEEL) pcol = 10u;

    if (anim == MANIM_HEAL_BLOOM) {
        int16_t fx = (int16_t)((HEARTH_SIN64[(t * 2u) & 63u] * 9) >> 7);
        int16_t fy = (int16_t)((HEARTH_SIN64[(t * 4u) & 63u] * 6) >> 7);
        b->hero_x = (int16_t)(b->hero_home_x + fx);
        b->hero_y = (int16_t)(b->hero_home_y - 22 + fy);
        b->hero_scale_x_fp = 244;
        b->hero_scale_y_fp = 276;
        if ((t & 5u) == 0u) {
            spawn_particle(st, 5, (int16_t)(b->hero_x + fx), (int16_t)(b->hero_y - 4), 0, -48, 16, 2, 0, 4, true);
        }
        return;
    }

    if (anim == MANIM_STAR_VOLLEY) {
        /* Hovering spellcaster firing 3 staggered homing starlight bolts across the 48f lunge! */
        int16_t pulse = (int16_t)((HEARTH_SIN64[(t * 3u) & 63u] * 6) >> 7);
        b->hero_x = (int16_t)(b->hero_home_x + 10 - (pulse >> 1));
        b->hero_y = (int16_t)(b->hero_home_y - 22 - (int16_t)(HEARTH_SIN64[(t * 2u) & 63u] >> 4));
        b->hero_scale_x_fp = (t == 12u || t == 24u || t == 36u) ? 290 : 236;
        b->hero_scale_y_fp = (t == 12u || t == 24u || t == 36u) ? 230 : 284;
        if (t == 12u || t == 24u || t == 36u) {
            int16_t bx = (int16_t)(b->hero_x + (((int32_t)(e->home_x - b->hero_x) * (int32_t)prog) >> 8));
            int16_t by = (int16_t)(b->hero_y - 8 - sin_arc(t, 48u, 22));
            spawn_burst(st, 3, bx, by, 5, 3, pcol, true);
        }
        return;
    }

    if (anim == MANIM_BEAM_NOVA) {
        /* Sustained high-altitude sigil lock -> braced recoil blast! */
        int16_t recoil = (t < 18u) ? (int16_t)(t >> 2) : (int16_t)(4 - (int16_t)((t - 18u) >> 3));
        b->hero_x = (int16_t)(b->hero_home_x + recoil - 6);
        b->hero_y = (int16_t)(b->hero_home_y - 28 + ((t & 2u) ? 1 : -1));
        b->hero_scale_x_fp = (t < 24u) ? 225 : 305;
        b->hero_scale_y_fp = (t < 24u) ? 298 : 218;
        if ((t & 3u) == 0u) {
            int16_t bx = (int16_t)(b->hero_x + 12 + (((int32_t)(e->home_x - b->hero_x - 12) * (int32_t)prog) >> 8));
            spawn_particle(st, 3, bx, (int16_t)(b->hero_y - 4), 20, 0, 10, 3, 3, 15, true);
        }
        return;
    }

    dest_x = (int16_t)(e->home_x - 24);
    dest_y = e->home_y;
    if (anim == MANIM_METEOR_LEAP) {
        /* Soaring 88px sky-high meteor vault with dramatic apex hang -> blazing dive-bomb! */
        dest_x = (int16_t)(e->home_x - 16);
        arc_h = 88;
        if (t < 22u)      { b->hero_scale_x_fp = 212; b->hero_scale_y_fp = 315; }
        else if (t < 30u) { b->hero_scale_x_fp = 268; b->hero_scale_y_fp = 268; }
        else              { b->hero_scale_x_fp = 320; b->hero_scale_y_fp = 192; }
    } else if (anim == MANIM_SPIN_DASH) {
        /* Ground-hugging high-speed torpedo slide straight across the arena floor! */
        uint16_t u = (t < 38u) ? (uint16_t)(((uint32_t)prog * 276u) >> 8) : 256u;
        if (u > 256u) u = 256u;
        dest_x = (int16_t)(e->home_x - 18);
        b->hero_x = (int16_t)(b->hero_home_x + (((int32_t)(dest_x - b->hero_home_x) * (int32_t)u) >> 8));
        b->hero_y = (int16_t)(b->hero_home_y + (((int32_t)(dest_y - b->hero_home_y) * (int32_t)u) >> 8) + 2);
        if ((t & 2u) != 0u) { b->hero_scale_x_fp = 325; b->hero_scale_y_fp = 190; }
        else                { b->hero_scale_x_fp = 190; b->hero_scale_y_fp = 325; }
        if ((t & 3u) == 0u) {
            spawn_particle(st, 3, b->hero_x, (int16_t)(b->hero_y - 4), -65, -18, 12, 3, 3,
                (vfx == BVFX_FROST_SHARD) ? 15u : 12u, true);
        }
        return;
    } else if (anim == MANIM_CYCLONE_SWEEP) {
        /* Full-arena figure-8 tornado whipping +/-30px vertically across all enemies! */
        int16_t cyc_y = (int16_t)((HEARTH_SIN64[(t * 3u) & 63u] * 30) >> 7);
        int16_t cyc_x = (int16_t)((HEARTH_SIN64[(t * 6u) & 63u] * 16) >> 7);
        dest_x = (int16_t)(e->home_x - 10 + cyc_x);
        dest_y = (int16_t)(e->home_y + cyc_y);
        arc_h = 20;
        b->hero_scale_x_fp = ((t & 2u) != 0u) ? 320 : 210;
        b->hero_scale_y_fp = 250;
    } else if (anim == MANIM_POUNCE_FLURRY) {
        /* Triple-hop predator zig-zag darting past the enemy for a cross-up slash! */
        int16_t hop = HEARTH_SIN64[(t * 2u) & 63u];
        if (hop < 0) hop = (int16_t)(-hop);
        dest_x = (int16_t)(e->home_x + 22);
        arc_h = 0;
        extra_y = (int16_t)(-((hop * 30) >> 7));
        b->hero_scale_x_fp = 295;
        b->hero_scale_y_fp = 225;
        pcol = 10u;
    } else {
        /* MANIM_WAND_SLASH: brisk sprint -> high overhead leap-slash! */
        dest_x = (int16_t)(e->home_x - 26);
        arc_h = (t >= 24u) ? 28 : 10;
        b->hero_scale_x_fp = (t < 24u) ? 285 : 235;
        b->hero_scale_y_fp = (t < 24u) ? 230 : 284;
    }

    b->hero_x = (int16_t)(b->hero_home_x + (((int32_t)(dest_x - b->hero_home_x) * (int32_t)prog) >> 8));
    b->hero_y = (int16_t)(b->hero_home_y + (((int32_t)(dest_y - b->hero_home_y) * (int32_t)prog) >> 8)
        - sin_arc(t, 48u, arc_h) + extra_y);
    if ((t & 3u) == 0u) {
        spawn_particle(st, 3, b->hero_x, (int16_t)(b->hero_y - 8), -45, -10, 12, 3, 3, pcol, true);
    }
}

static void finish_battle_heal_bloom(HearthState *st) {
    HearthBattleState *b = &HS.battle;
    int16_t heal_amt = 38;
    uint8_t p_idx, pcnt, fpal = 0u, fcol = 4u, burst = 12u;
    const char *suffix = " HP!";
    char htxt[20];

    if (b->timed_result == 1u) {
        heal_amt = 56;
        fpal = 3u;
        fcol = 11u;
        burst = 20u;
        suffix = " Bloom!";
        b->combos++;
    } else if (b->timed_result == 2u) {
        heal_amt = 46;
    }

    pcnt = HS.party_count;
    if (pcnt == 0u || pcnt > HEARTH_MAX_PARTY) pcnt = 3u;
    for (p_idx = 0u; p_idx < pcnt; p_idx++) {
        int16_t nhp = (int16_t)(HS.party[p_idx].hp + heal_amt);
        if (nhp > HS.party[p_idx].max_hp) nhp = HS.party[p_idx].max_hp;
        HS.party[p_idx].hp = nhp;
        if (b->timed_result == 1u) {
            int16_t nmp = (int16_t)(HS.party[p_idx].mp + 4);
            if (nmp > HS.party[p_idx].max_mp) nmp = HS.party[p_idx].max_mp;
            HS.party[p_idx].mp = nmp;
        }
    }
    push_sfx(st, SFX_HEAL);
    set_battle_vfx(b, BVFX_HEAL_BLOOM, 16u,
        b->hero_home_x, (int16_t)(b->hero_home_y - 12),
        b->hero_home_x, (int16_t)(b->hero_home_y - 12));
    spawn_burst(st, 5, b->hero_home_x, (int16_t)(b->hero_home_y - 12), burst, 0, 4, true);
    fmt_int_text(htxt, sizeof(htxt), "+", heal_amt, suffix);
    spawn_ftext(st, b->hero_home_x, (int16_t)(b->hero_home_y - 32), htxt, fpal, fcol, false);
    b->return_start_x = b->hero_x;
    b->return_start_y = b->hero_y;
    b->ring.active = false;
    b->phase = BPHASE_PLAYER_RETURN;
    b->phase_timer = 0;
}

static void step_battle_player_lunge(HearthState *st) {
    HearthBattleState *b = &HS.battle;
    HearthPartyMember *actor = &HS.party[b->active_slot];
    HearthBattleEnemy *e = &b->enemies[b->selected_enemy];
    uint8_t anim, vfx, kind_unused;
    bool is_heal, is_aoe;
    const uint16_t dur = 48u;
    uint16_t win, sweet_start, prog, sweet_fp;

    active_move_props(actor, b->active_action, &anim, &vfx, &kind_unused, &is_heal, &is_aoe);
    (void)kind_unused;

    win = (HS.tuning.timed_hit_window_f < 8) ? 8u : (uint16_t)HS.tuning.timed_hit_window_f;
    sweet_start = (dur > win) ? (uint16_t)(dur - win) : 1u;

    position_battle_lunge(st, anim, vfx);

    /* Multi-hit flurry choreography: 2 rhythmic sub-hits before the main Timed-Hit finisher! */
    if (!is_heal && move_is_flurry(anim) && (b->phase_timer == 18u || b->phase_timer == 32u)) {
        battle_apply_subhit(st, 28, is_aoe, false);
    }

    b->ring.active = true;
    b->ring.is_parry = false;
    b->ring.is_serenade = false;
    if (is_heal || anim == MANIM_HEAL_BLOOM) {
        b->ring.x = b->hero_home_x;
        b->ring.y = (int16_t)(b->hero_home_y - 14);
    } else {
        b->ring.x = e->home_x;
        b->ring.y = (int16_t)(e->home_y - 14);
    }
    /* Zero-division fixed-point progress over dur=48: (t * 171) >> 5 == 0..256! */
    prog = (uint16_t)((b->phase_timer * 171u) >> 5);
    if (prog > 256u) prog = 256u;
    sweet_fp = (uint16_t)((sweet_start * 171u) >> 5);
    if (sweet_fp > 256u) sweet_fp = 256u;
    b->ring.progress_fp = prog;
    b->ring.sweet_start_fp = sweet_fp;
    b->ring.result = b->timed_result;

    if (b->timed_result == 0u && b->timed_buffer > 0u) {
        if (b->phase_timer >= sweet_start) {
            b->timed_result = 1u;
            b->ring.result = 1u;
            b->timed_buffer = 0u;
            b->hero_flash_frames = 5u;
            push_sfx(st, SFX_CURSOR);
            spawn_burst(st, 3, b->ring.x, b->ring.y, 6, 3, 11, true);
        } else if (b->phase_timer + 8u >= sweet_start) {
            b->timed_result = 2u;
            b->ring.result = 2u;
            b->timed_buffer = 0u;
            push_sfx(st, SFX_CURSOR);
        }
    }

    if (b->phase_timer >= dur) {
        if (is_heal || anim == MANIM_HEAL_BLOOM) {
            finish_battle_heal_bloom(st);
        } else {
            b->phase = BPHASE_PLAYER_IMPACT;
            b->phase_timer = 0;
            resolve_player_strike(st, false);
        }
    }
}

static void step_battle_player_aftermath(HearthState *st) {
    HearthBattleState *b = &HS.battle;
    uint8_t i;

    if (b->phase == BPHASE_PLAYER_IMPACT) {
        uint16_t late = (uint16_t)((HS.tuning.timed_hit_window_f >> 1) + 3u);
        bool any_un_charmed_alive;
        if (b->phase_timer <= late && b->timed_result == 0u && b->timed_buffer > 0u) {
            b->timed_result = 1u;
            b->ring.result = 1u;
            b->timed_buffer = 0u;
            b->hero_flash_frames = 5u;
            push_sfx(st, SFX_HIT_CRITICAL);
            spawn_ftext(st, b->hero_x, (int16_t)(b->hero_y - 32), "Perfect!", 3, 11, false);
        }
        /* Heavy meteor/beam moves land a crisp aftershock tremor! */
        if (b->phase_timer == 12u &&
            (b->active_anim == MANIM_METEOR_LEAP || b->active_anim == MANIM_BEAM_NOVA)) {
            uint8_t u1, u2, u3;
            bool u4, aoe_hit;
            active_move_props(&HS.party[b->active_slot], b->active_action, &u1, &u2, &u3, &u4, &aoe_hit);
            battle_apply_subhit(st, 26, aoe_hit, true);
        }
        if (b->phase_timer >= 28u) {
            b->ring.active = false;
            any_un_charmed_alive = false;
            for (i = 0u; i < b->enemy_count; i++) {
                if (b->enemies[i].alive && !b->enemies[i].charmed) any_un_charmed_alive = true;
            }
            if (b->timed_result == 1u && any_un_charmed_alive) {
                b->return_start_x = b->hero_x;
                b->return_start_y = b->hero_y;
                b->phase = BPHASE_PLAYER_FOLLOWUP;
                b->phase_timer = 0;
            } else {
                b->return_start_x = b->hero_x;
                b->return_start_y = b->hero_y;
                b->phase = BPHASE_PLAYER_RETURN;
                b->phase_timer = 0;
            }
        }
    } else if (b->phase == BPHASE_PLAYER_FOLLOWUP) {
        uint8_t ti = (b->enemies[b->selected_enemy].alive && !b->enemies[b->selected_enemy].charmed)
            ? b->selected_enemy : first_alive_enemy(b);
        HearthBattleEnemy *e = &b->enemies[ti];
        const uint16_t dur = 28u;
        uint8_t anim = b->active_anim;
        int16_t sx = b->return_start_x;
        int16_t sy = b->return_start_y;

        if (anim == MANIM_STAR_VOLLEY || anim == MANIM_BEAM_NOVA) {
            b->hero_x = (int16_t)(sx - sin_arc(b->phase_timer, dur, 14));
            b->hero_y = (int16_t)(sy - sin_arc(b->phase_timer, dur, 26));
            b->hero_scale_x_fp = (b->phase_timer < 14u) ? 230 : 290;
            b->hero_scale_y_fp = (b->phase_timer < 14u) ? 298 : 228;
        } else if (anim == MANIM_METEOR_LEAP || anim == MANIM_SPIN_DASH) {
            int16_t bounce = sin_arc(b->phase_timer, dur, 58);
            b->hero_x = (int16_t)(sx - sin_arc(b->phase_timer, dur, 20));
            b->hero_y = (int16_t)(sy - bounce);
            b->hero_scale_x_fp = ((b->phase_timer & 2u) != 0u) ? 318 : 208;
            b->hero_scale_y_fp = ((b->phase_timer & 2u) != 0u) ? 208 : 318;
        } else if (anim == MANIM_CYCLONE_SWEEP) {
            int16_t spin_x = (int16_t)((HEARTH_SIN64[(b->phase_timer * 6u) & 63u] * 24) >> 7);
            b->hero_x = (int16_t)(sx + spin_x);
            b->hero_y = (int16_t)(sy - sin_arc(b->phase_timer, dur, 40));
            b->hero_scale_x_fp = ((b->phase_timer & 2u) != 0u) ? 320 : 220;
            b->hero_scale_y_fp = 260;
        } else if (anim == MANIM_POUNCE_FLURRY) {
            b->hero_x = (int16_t)(sx - sin_arc(b->phase_timer, dur, 18) + ((b->phase_timer > 14u) ? 12 : 0));
            b->hero_y = (int16_t)(sy - sin_arc(b->phase_timer, dur, 44));
            b->hero_scale_x_fp = (b->phase_timer < 14u) ? 225 : 330;
            b->hero_scale_y_fp = (b->phase_timer < 14u) ? 295 : 195;
        } else {
            b->hero_x = (int16_t)(sx - sin_arc(b->phase_timer, dur, 26));
            b->hero_y = (int16_t)(sy - sin_arc(b->phase_timer, dur, 38));
            b->hero_scale_x_fp = (b->phase_timer < 14u) ? 235 : 322;
            b->hero_scale_y_fp = (b->phase_timer < 14u) ? 295 : 205;
        }

        if (b->phase_timer == 8u) {
            uint8_t fvfx = (b->active_vfx != BVFX_NONE) ? b->active_vfx : (uint8_t)BVFX_SOLAR_METEOR;
            b->hero_flash_frames = 5u;
            spawn_burst(st, 3, b->hero_x, (int16_t)(b->hero_y - 10), 8, 3, 11, true);
            set_battle_vfx(b, fvfx, 20u,
                b->hero_x, (int16_t)(b->hero_y - 10),
                e->home_x, (int16_t)(e->home_y - 12));
        }
        if (b->phase_timer == 17u) {
            b->selected_enemy = ti;
            resolve_player_strike(st, true);
        }
        if (b->phase_timer >= dur) {
            b->return_start_x = b->hero_x;
            b->return_start_y = b->hero_y;
            b->phase = BPHASE_PLAYER_RETURN;
            b->phase_timer = 0;
        }
    } else {
        /* Smooth exact parabolic hop back home (dur=24 -> zero-division (t*342)>>5 = 0..256!) */
        const uint16_t dur = 24u;
        bool all_dead;
        uint16_t prog = (uint16_t)((b->phase_timer * 342u) >> 5);
        if (prog > 256u) prog = 256u;
        b->hero_x = (int16_t)(b->return_start_x + (((int32_t)(b->hero_home_x - b->return_start_x) * (int32_t)prog) >> 8));
        b->hero_y = (int16_t)(b->return_start_y + (((int32_t)(b->hero_home_y - b->return_start_y) * (int32_t)prog) >> 8)
            - sin_arc(b->phase_timer, dur, 16));
        if (b->phase_timer >= dur) {
            b->hero_x = b->hero_home_x;
            b->hero_y = b->hero_home_y;
            b->ring.active = false;

            all_dead = true;
            for (i = 0u; i < b->enemy_count; i++) if (b->enemies[i].alive) all_dead = false;
            if (all_dead) {
                if (any_enemy_dying(b)) return;
                award_battle_victory(st);
            } else {
                begin_enemy_turn(b);
            }
        }
    }
}

static void step_battle_serenade(HearthState *st) {
    /* 2-Beat Musical Call-and-Response Serenade + 3-Heartbeat Suspense Wobble + Real Failure Risk!
     *   Stage 0 (0..32)  : Beat 1 — Melody Call from Hero (sweet window 20..30)
     *   Stage 1 (32..68) : Beat 2 — Heart Echo at Familiar (sweet window 52..62)
     *   Stage 2 (68..108): 3 Suspense Heartbeats -> Roll Capture Odds (can succeed OR fail!) */
    HearthBattleState *b = &HS.battle;
    HearthBattleEnemy *e = &b->enemies[b->selected_enemy];
    uint16_t t = b->phase_timer;
    uint8_t i;
    bool all_dead;

    if (t < 32u) {
        /* Beat 1: Expanding rose-gold harmony pulse from Hero -> Familiar */
        uint16_t prog = (uint16_t)(t << 3);
        b->serenade_beat_stage = 0u;
        b->hero_x = b->hero_home_x;
        b->hero_y = (int16_t)(b->hero_home_y - sin_arc(t, 32u, 14));
        b->hero_scale_x_fp = 244;
        b->hero_scale_y_fp = 272;
        e->scale_x_fp = ((t & 4u) != 0u) ? 270 : 244;
        e->scale_y_fp = ((t & 4u) != 0u) ? 244 : 270;

        if ((t & 3u) == 0u) {
            int16_t hx = (int16_t)(b->hero_home_x + (((int32_t)(e->home_x - b->hero_home_x) * (int32_t)t) >> 5));
            int16_t hy = (int16_t)(b->hero_home_y - 12 - sin_arc(t, 32u, 28));
            spawn_particle(st, 5, hx, hy, 0, -45, 16, 2, 3, 10, true);
        }

        b->ring.active = true;
        b->ring.is_parry = false;
        b->ring.is_serenade = true;
        b->ring.x = b->hero_home_x;
        b->ring.y = (int16_t)(b->hero_home_y - 16);
        b->ring.progress_fp = prog;
        b->ring.sweet_start_fp = 160u; /* frame 20..31 */
        b->ring.result = b->timed_result;

        if (b->timed_result == 0u && b->timed_buffer > 0u && t >= 20u) {
            b->timed_result = 1u;
            b->ring.result = 1u;
            b->timed_buffer = 0u;
            b->serenade_beats++;
            push_sfx(st, SFX_HEART_GIVE);
            spawn_burst(st, 5, b->hero_home_x, (int16_t)(b->hero_home_y - 16), 8, 3, 11, true);
            spawn_ftext(st, b->hero_home_x, (int16_t)(b->hero_home_y - 38), "Harmony I!", 3, 11, false);
            if (HS.snacks > 0u && b->serenade_used_snack == 0u) {
                HS.snacks--;
                b->serenade_used_snack = 1u;
                spawn_ftext(st, e->home_x, (int16_t)(e->home_y - 46), "Treat +14%!", 0, 4, false);
            }
        }
        if (t == 31u) {
            b->timed_result = 0u;
            b->timed_buffer = 0u;
            push_sfx(st, SFX_TEXT_PIP);
            copy_str_safe(b->banner, sizeof(b->banner), "Beat 2: Echo the Heart!");
            b->banner_frames = 40;
        }
        return;
    }

    if (t < 68u) {
        /* Beat 2: Familiar sings back — sync the Heart Echo! */
        uint16_t lt = (uint16_t)(t - 32u); /* 0..35 */
        uint16_t prog = (uint16_t)((lt * 228u) >> 5); /* 0..256 over 36f */
        if (prog > 256u) prog = 256u;
        b->serenade_beat_stage = 1u;
        b->hero_x = b->hero_home_x;
        b->hero_y = b->hero_home_y;
        e->y = (int16_t)(e->home_y - sin_arc(lt, 36u, 14));
        e->scale_x_fp = ((lt & 4u) != 0u) ? 280 : 236;
        e->scale_y_fp = ((lt & 4u) != 0u) ? 236 : 280;

        if ((lt & 3u) == 0u) {
            int16_t ox = (int16_t)((HEARTH_SIN64[(lt * 6u) & 63u] * 16) >> 7);
            int16_t oy = (int16_t)((HEARTH_SIN64[(lt * 6u + 16u) & 63u] * 10) >> 7);
            spawn_particle(st, 5, (int16_t)(e->home_x + ox), (int16_t)(e->home_y - 16 + oy), 0, -36, 16, 2, 3, 11, true);
        }

        b->ring.active = true;
        b->ring.is_parry = false;
        b->ring.is_serenade = true;
        b->ring.x = e->home_x;
        b->ring.y = (int16_t)(e->home_y - 16);
        b->ring.progress_fp = prog;
        b->ring.sweet_start_fp = 171u; /* lt 24..35 (frames 56..67) */
        b->ring.result = b->timed_result;

        if (b->timed_result == 0u && b->timed_buffer > 0u && lt >= 22u) {
            b->timed_result = 1u;
            b->ring.result = 1u;
            b->timed_buffer = 0u;
            b->serenade_beats++;
            push_sfx(st, SFX_HEART_GIVE);
            spawn_burst(st, 5, e->home_x, (int16_t)(e->home_y - 16), 12, 3, 10, true);
            spawn_ftext(st, e->home_x, (int16_t)(e->home_y - 44),
                (b->serenade_beats >= 2u) ? "Soul Sync!" : "Harmony II!", 3, 11, false);
        }
        if (t == 67u) {
            b->ring.active = false;
            b->ring.is_serenade = false;
            copy_str_safe(b->banner, sizeof(b->banner), "Listening to its heart...");
            b->banner_frames = 42;
        }
        return;
    }

    /* Stage 2 (frames 68..108): 3 suspenseful heartbeat wobbles before outcome! */
    b->serenade_beat_stage = 2u;
    b->ring.active = false;
    b->ring.is_serenade = false;
    b->hero_x = b->hero_home_x;
    b->hero_y = b->hero_home_y;
    {
        uint16_t wt = (uint16_t)(t - 68u); /* 0..40 */
        int16_t wob = (int16_t)((HEARTH_SIN64[(wt * 5u) & 63u] * 6) >> 7);
        e->x = (int16_t)(e->home_x + wob);
        e->y = (int16_t)(e->home_y - 10 - sin_arc(wt, 40u, 8));
        if (wt == 6u || wt == 18u || wt == 30u) {
            e->flash_frames = 3u;
            e->scale_x_fp = 295;
            e->scale_y_fp = 225;
            push_sfx(st, SFX_TEXT_HERO);
            spawn_burst(st, 5, e->home_x, (int16_t)(e->home_y - 18), 5, 3, 10, true);
        }
    }

    if (t >= 108u) {
        int16_t chance;
        int16_t roll;
        e->x = e->home_x;
        e->y = e->home_y;

        /* Base capture chance scales meaningfully with familiar rarity (tame_level) */
        if (e->tame_level <= 1u) chance = 38;
        else if (e->tame_level <= 3u) chance = 30;
        else if (e->tame_level <= 5u) chance = 22;
        else if (e->tame_level <= 7u) chance = 16;
        else chance = 12;

        /* Weakened HP bonus */
        if (e->hp <= 1 || (int32_t)e->hp * 100 <= (int32_t)e->max_hp * 15) chance = (int16_t)(chance + 20);
        else if ((int32_t)e->hp * 100 <= (int32_t)e->max_hp * 35) chance = (int16_t)(chance + 10);

        /* 2-Beat Musical Harmony Sync modifier */
        if (b->serenade_beats >= 2u) chance = (int16_t)(chance + 36);
        else if (b->serenade_beats == 1u) chance = (int16_t)(chance + 18);
        else chance = (int16_t)(chance - 15);

        /* Treat (Snack) bonus */
        if (b->serenade_used_snack) chance = (int16_t)(chance + 14);

        /* Encouraging floor on very first Story tame ONLY if player synced >=1 beat */
        if (HS.tamed_count == 0u && b->serenade_beats >= 1u && chance < 78) chance = 78;
        if (chance < 8) chance = 8;
        if (chance > 92) chance = 92;

        roll = hearth_prng_range(&HS.prng, 1, 100);
        if (roll <= chance) {
            bool perfect_sync = (b->serenade_beats >= 2u);
            add_tamed_familiar(st, e, perfect_sync);
            if (perfect_sync) b->combos++;
            e->alive = false;
            e->charmed = false;
            push_sfx(st, SFX_CHEST_OPEN);
            HS.flash_level = 6;
            spawn_burst(st, 5, e->home_x, (int16_t)(e->home_y - 16), 14, 3, 10, true);
            spawn_ftext(st, e->home_x, (int16_t)(e->home_y - 36), "Tamed!", 3, 11, false);
            copy_str_safe(b->banner, sizeof(b->banner), "Familiar joined your party!");
            b->banner_frames = 84;

            all_dead = true;
            for (i = 0u; i < b->enemy_count; i++) if (b->enemies[i].alive) all_dead = false;
            if (all_dead) {
                award_battle_victory(st);
            } else {
                b->selected_enemy = first_alive_enemy(b);
                b->selected_cmd = 0u;
                begin_enemy_turn(b);
            }
        } else {
            /* Serenade Failed! Hearts shatter and familiar resists! */
            push_sfx(st, SFX_CANCEL);
            add_shake(st, 3, 8);
            e->scale_x_fp = 320;
            e->scale_y_fp = 200;
            spawn_burst(st, 3, e->home_x, (int16_t)(e->home_y - 18), 10, 3, 12, true);
            if (b->serenade_beats == 0u) {
                e->charmed = false;
                e->staggered = false;
                e->charm_turns = 0u;
                spawn_ftext(st, e->home_x, (int16_t)(e->home_y - 36), "Broke Free!", 3, 10, false);
                copy_str_safe(b->banner, sizeof(b->banner), "Serenade failed! It broke free!");
            } else {
                e->charm_turns = 1u;
                spawn_ftext(st, e->home_x, (int16_t)(e->home_y - 36), "Resisted!", 3, 10, false);
                copy_str_safe(b->banner, sizeof(b->banner), "So close! It resisted the song!");
            }
            b->banner_frames = 72;
            b->selected_cmd = 0u;
            begin_enemy_turn(b);
        }
    }
}

static void step_battle_parry_counter(HearthState *st) {
    /* Exhilarating automatic Counter-Strike triggered immediately after a Perfect Parry! */
    HearthBattleState *b = &HS.battle;
    HearthPartyMember *actor = &HS.party[b->active_slot];
    HearthBattleEnemy *e = &b->enemies[b->enemy_turn_idx];
    uint16_t t = b->phase_timer;
    int16_t dest_x = (int16_t)(e->home_x - 22);
    uint8_t i, li;
    bool all_dead;

    if (t == 1u) {
        push_sfx(st, SFX_SUMMON_ARC);
        copy_str_safe(b->banner, sizeof(b->banner), "Counter-Strike!");
        b->banner_frames = 38;
        spawn_ftext(st, b->hero_home_x, (int16_t)(b->hero_home_y - 38), "Counter!", 3, 11, false);
        set_battle_vfx(b, actor->basic_vfx, 22u,
            (int16_t)(b->hero_home_x + 10), (int16_t)(b->hero_home_y - 12),
            e->home_x, (int16_t)(e->home_y - 12));
    }

    if (t <= 14u) {
        /* Crisp golden dash into the recoiling attacker (t = 0..14) */
        int16_t p = (int16_t)((t * 18u) > 256u ? 256u : (t * 18u));
        b->hero_x = (int16_t)(b->hero_home_x + (((int32_t)(dest_x - b->hero_home_x) * (int32_t)p) >> 8));
        b->hero_y = (int16_t)(b->hero_home_y + (((int32_t)(e->home_y - b->hero_home_y) * (int32_t)p) >> 8)
            - sin_arc(t, 14u, 18));
        b->hero_scale_x_fp = 305;
        b->hero_scale_y_fp = 220;
        if ((t & 1u) == 0u) {
            spawn_particle(st, 3, b->hero_x, (int16_t)(b->hero_y - 8), -50, -10, 10, 3, 3, 11, true);
        }
    } else if (t == 15u) {
        /* Heavy Counter Impact: ~75% basic strike damage + Lock Break check! */
        int16_t raw = (int16_t)(((int32_t)actor->atk * 78) / 100 - e->def + hearth_prng_range(&HS.prng, 0, 3));
        int16_t dmg = (raw < 5) ? 5 : raw;
        char dtxt[16];
        e->hp = (e->hp > dmg) ? (int16_t)(e->hp - dmg) : 0;
        e->flash_frames = 10;
        e->hurt_frames = 16;
        e->scale_x_fp = 335;
        e->scale_y_fp = 185;
        e->x = (int16_t)(e->home_x + 10);
        b->hero_flash_frames = 4u;
        b->combos++;
        push_sfx(st, SFX_HIT_CRITICAL);
        set_hitstop(st, HS.tuning.hitstop_crit_f);
        add_shake(st, 4, 10);
        HS.flash_level = 5;
        spawn_burst(st, 3, e->home_x, (int16_t)(e->home_y - 12), 14, 3, 11, true);
        fmt_int_text(dtxt, sizeof(dtxt), "", dmg, "!");
        spawn_ftext(st, e->home_x, (int16_t)(e->home_y - 32), dtxt, 3, 11, false);

        /* Bonus: Counter-Strike shatters one matching lock if enemy was charging! */
        if (e->charge_turns > 0 && e->lock_count > 0 && e->hp > 0) {
            for (li = 0u; li < e->lock_count; li++) {
                if (!e->broken_locks[li] && e->locks[li] == actor->basic_kind) {
                    bool all_broken = true;
                    uint8_t lj;
                    e->broken_locks[li] = true;
                    b->locks_broken++;
                    for (lj = 0u; lj < e->lock_count; lj++) {
                        if (!e->broken_locks[lj]) { all_broken = false; break; }
                    }
                    if (all_broken) {
                        e->charge_turns = 0;
                        e->lock_count = 0;
                        e->staggered = true;
                        push_sfx(st, SFX_LOCK_ALL_BREAK);
                        spawn_ftext(st, e->home_x, (int16_t)(e->home_y - 44), "Shattered!", 0, 4, false);
                    } else {
                        push_sfx(st, SFX_LOCK_BREAK);
                        spawn_ftext(st, e->home_x, (int16_t)(e->home_y - 42), "Lock Break!", 3, 15, false);
                    }
                    break;
                }
            }
        }
        if (e->hp <= 0) {
            battle_kill_enemy(st, e);
        }
        b->return_start_x = b->hero_x;
        b->return_start_y = b->hero_y;
    } else if (t >= 22u) {
        /* Crisp back-hop home (t = 22..38 -> 16f) */
        uint16_t rt = (uint16_t)(t - 22u);
        if (rt > 16u) rt = 16u;
        b->hero_x = (int16_t)(b->return_start_x + (((int16_t)(b->hero_home_x - b->return_start_x) * (int16_t)rt) >> 4));
        b->hero_y = (int16_t)(b->return_start_y + (((int16_t)(b->hero_home_y - b->return_start_y) * (int16_t)rt) >> 4)
            - sin_arc(rt, 16u, 18));
    }

    if (t >= 38u) {
        b->hero_x = b->hero_home_x;
        b->hero_y = b->hero_home_y;
        b->parry_counter_pending = false;
        e->x = e->home_x;
        e->y = e->home_y;
        if (e->charge_turns == 1) { e->charge_turns = 0; e->lock_count = 0; }

        all_dead = true;
        for (i = 0u; i < b->enemy_count; i++) if (b->enemies[i].alive) all_dead = false;
        if (all_dead) {
            if (any_enemy_dying(b)) return;
            award_battle_victory(st);
        } else {
            b->enemy_turn_idx++;
            b->phase = BPHASE_ENEMY_SELECT;
            b->phase_timer = 0;
            b->turn_pause_frames = 22u;
        }
    }
}

static void battle_heartburst_strike(HearthState *st, int16_t pct, bool is_finale) {
    HearthBattleState *b = &HS.battle;
    HearthPartyMember *actor = &HS.party[b->active_slot];
    uint8_t i, li, broken_here;
    bool all_broken;

    if (is_finale) {
        b->combos++;
        push_sfx(st, SFX_LOCK_ALL_BREAK);
        set_hitstop(st, (uint8_t)(HS.tuning.hitstop_crit_f + 3u));
        add_shake(st, 6, 14);
        HS.flash_level = 8;
    } else {
        push_sfx(st, SFX_HIT_CRITICAL);
        set_hitstop(st, 3u);
        add_shake(st, 3, 7);
        HS.flash_level = 4;
    }

    for (i = 0u; i < b->enemy_count; i++) {
        HearthBattleEnemy *e = &b->enemies[i];
        int16_t raw, dmg;
        char dtxt[16];
        if (!e->alive) continue;

        raw = (int16_t)(((int32_t)actor->atk * (int32_t)pct) / 100 - (e->def >> 1) + hearth_prng_range(&HS.prng, 0, 3));
        dmg = (raw < 6) ? 6 : raw;
        if (e->staggered) dmg = (int16_t)((dmg * 130) / 100);
        if (!is_finale && e->hp <= dmg) {
            dmg = (e->hp > 1) ? (int16_t)(e->hp - 1) : 1;
        }
        e->hp = (e->hp > dmg) ? (int16_t)(e->hp - dmg) : 0;
        e->flash_frames = is_finale ? 12u : 6u;
        e->hurt_frames = is_finale ? 20u : 10u;
        e->scale_x_fp = 340;
        e->scale_y_fp = 180;
        e->x = (int16_t)(e->home_x + (is_finale ? 12 : 6));
        spawn_burst(st, 3, e->home_x, (int16_t)(e->home_y - 12), is_finale ? 14 : 8, 3, 11, true);
        fmt_int_text(dtxt, sizeof(dtxt), "", dmg, is_finale ? "!" : "");
        spawn_ftext(st, (int16_t)(e->home_x + hearth_prng_range(&HS.prng, -6, 6)),
                    (int16_t)(e->home_y - (is_finale ? 36 : 24)), dtxt, 3, 11, false);

        /* Finale shatters up to 2 Spell Locks regardless of element! */
        if (is_finale && e->hp > 0 && e->charge_turns > 0 && e->lock_count > 0) {
            broken_here = 0u;
            for (li = 0u; li < e->lock_count && broken_here < 2u; li++) {
                if (!e->broken_locks[li]) {
                    e->broken_locks[li] = true;
                    b->locks_broken++;
                    broken_here++;
                }
            }
            if (broken_here > 0u) {
                all_broken = true;
                for (li = 0u; li < e->lock_count; li++) {
                    if (!e->broken_locks[li]) { all_broken = false; break; }
                }
                if (all_broken) {
                    e->charge_turns = 0;
                    e->lock_count = 0;
                    e->staggered = true;
                    spawn_ftext(st, e->home_x, (int16_t)(e->home_y - 46), "Shattered!", 0, 4, false);
                } else {
                    spawn_ftext(st, e->home_x, (int16_t)(e->home_y - 44), "Locks Cracked!", 3, 15, false);
                }
            }
        }
        if (e->hp <= 0) {
            battle_kill_enemy(st, e);
        }
    }
}

static void step_battle_heartburst(HearthState *st) {
    /* 2-Part FFVII-Style Limit Break Tag-Team Finisher (98 frames = 1.63s):
     *   0..38f : Rowan channels Heart-Bond into active Familiar (rising golden halo)
     *  38..80f : 3-Hit All-Enemy Tag-Team Barrage (t=48, 60, 72 finale shatters 2 locks!)
     *  80..98f : Crisp parabolic hop back home -> Dissolve check -> Victory / Enemy Turn */
    HearthBattleState *b = &HS.battle;
    uint16_t t = b->phase_timer;
    uint8_t ti = first_alive_enemy(b);
    int16_t tx = b->enemies[ti].home_x;
    int16_t ty = b->enemies[ti].home_y;
    uint8_t i;
    bool all_dead;

    if (t < 38u) {
        b->hero_x = (int16_t)(b->hero_home_x + (int16_t)(t >> 3));
        b->hero_y = (int16_t)(b->hero_home_y - sin_arc(t, 38u, 22));
        b->hero_scale_x_fp = ((t & 4u) != 0u) ? 236 : 276;
        b->hero_scale_y_fp = ((t & 4u) != 0u) ? 286 : 244;
        if ((t & 3u) == 0u) {
            int16_t ox = (int16_t)((HEARTH_SIN64[(t * 5u) & 63u] * 16) >> 7);
            spawn_particle(st, 5, (int16_t)(b->hero_x + ox), (int16_t)(b->hero_y - 10), 0, -56, 16, 2, 3, 11, true);
        }
        if (t == 12u) {
            b->hero_flash_frames = 5u;
            spawn_ftext(st, b->hero_home_x, (int16_t)(b->hero_home_y - 40), "Heart Bond!", 3, 11, false);
            spawn_burst(st, 5, b->hero_home_x, (int16_t)(b->hero_home_y - 16), 12, 3, 10, true);
        }
        if (t == 28u) {
            push_sfx(st, SFX_SUMMON_ARC);
            set_battle_vfx(b, BVFX_PRISM_NOVA, 48u, b->hero_x, (int16_t)(b->hero_y - 12), tx, (int16_t)(ty - 12));
        }
        return;
    }

    if (t < 80u) {
        uint16_t bt = (uint16_t)(t - 38u); /* 0..41 */
        int16_t dest_x = (int16_t)(tx - 20);
        uint16_t prog = (uint16_t)((bt < 12u) ? (bt * 21u) : 256u);
        int16_t sweep = (int16_t)((HEARTH_SIN64[(bt * 5u) & 63u] * 18) >> 7);
        if (prog > 256u) prog = 256u;
        b->hero_x = (int16_t)(b->hero_home_x + (((int32_t)(dest_x - b->hero_home_x) * (int32_t)prog) >> 8) + (sweep >> 1));
        b->hero_y = (int16_t)(b->hero_home_y + (((int32_t)(ty - b->hero_home_y) * (int32_t)prog) >> 8) - 10 + sweep);
        b->hero_scale_x_fp = ((bt & 2u) != 0u) ? 318 : 214;
        b->hero_scale_y_fp = ((bt & 2u) != 0u) ? 210 : 308;
        if ((bt & 2u) == 0u) {
            spawn_particle(st, 3, b->hero_x, (int16_t)(b->hero_y - 8), -40, -20, 12, 3, 3, 11, true);
        }
        if (t == 48u) {
            battle_heartburst_strike(st, 68, false);
        } else if (t == 60u) {
            battle_heartburst_strike(st, 78, false);
        } else if (t == 72u) {
            battle_heartburst_strike(st, 115, true);
            spawn_ftext(st, tx, (int16_t)(ty - 50), "HEARTBURST!", 3, 11, false);
        }
        if (t == 79u) {
            b->return_start_x = b->hero_x;
            b->return_start_y = b->hero_y;
        }
        return;
    }

    /* Parabolic return home (t = 80..98 -> 18f) */
    {
        uint16_t rt = (uint16_t)(t - 80u);
        uint16_t prog = (uint16_t)((rt * 14u) > 256u ? 256u : (rt * 14u));
        b->hero_x = (int16_t)(b->return_start_x + (((int32_t)(b->hero_home_x - b->return_start_x) * (int32_t)prog) >> 8));
        b->hero_y = (int16_t)(b->return_start_y + (((int32_t)(b->hero_home_y - b->return_start_y) * (int32_t)prog) >> 8)
            - sin_arc((rt > 18u) ? 18u : rt, 18u, 20));
    }

    if (t >= 98u) {
        b->hero_x = b->hero_home_x;
        b->hero_y = b->hero_home_y;
        all_dead = true;
        for (i = 0u; i < b->enemy_count; i++) if (b->enemies[i].alive) all_dead = false;
        if (all_dead) {
            if (any_enemy_dying(b)) return;
            award_battle_victory(st);
        } else {
            b->selected_enemy = first_alive_enemy(b);
            b->selected_cmd = 0u;
            begin_enemy_turn(b);
        }
    }
}

static bool enemy_is_ranged_caster(uint8_t sprite_id) {
    return (sprite_id == SPR_ENEMY_DUSK_MOTH || sprite_id == SPR_ENEMY_GLOOMCAP ||
            sprite_id == SPR_ENEMY_AETHER_DRONE || sprite_id == SPR_ENEMY_SLIME ||
            sprite_id == SPR_ENEMY_KRAKEN);
}

static uint8_t enemy_ranged_vfx(uint8_t sprite_id) {
    if (sprite_id == SPR_ENEMY_AETHER_DRONE) return (uint8_t)BVFX_LASER_BEAM;
    if (sprite_id == SPR_ENEMY_SLIME || sprite_id == SPR_ENEMY_KRAKEN) return (uint8_t)BVFX_FROST_SHARD;
    return (uint8_t)BVFX_STAR_BOLT;
}

static void step_battle_enemy_select(HearthState *st) {
    HearthBattleState *b = &HS.battle;
    HearthBattleEnemy *e;
    uint8_t i;

    /* Deliberate breathing beat between turns & after enemy status callouts! */
    if (b->turn_pause_frames > 0u) {
        b->turn_pause_frames--;
        return;
    }
    while (b->enemy_turn_idx < b->enemy_count && !b->enemies[b->enemy_turn_idx].alive) {
        b->enemy_turn_idx++;
    }
    if (b->enemy_turn_idx >= b->enemy_count) {
        b->phase = BPHASE_COMMAND;
        b->phase_timer = 0;
        b->hero_guarding = false;
        for (i = 0u; i < b->enemy_count; i++) {
            e = &b->enemies[i];
            if (!e->alive || e->charmed) continue;
            if (e->staggered) {
                e->staggered = false;
            } else if (e->charge_turns == 0 && hearth_prng_range(&HS.prng, 0, 2) == 0) {
                e->charge_turns = e->max_charge_turns;
                if (e->is_boss) {
                    e->lock_count = 3;
                    e->locks[0] = LOCK_SWORD; e->locks[1] = LOCK_SUN; e->locks[2] = LOCK_STAR;
                } else {
                    e->lock_count = 2;
                    e->locks[0] = LOCK_SWORD; e->locks[1] = LOCK_SUN;
                }
                e->broken_locks[0] = false;
                e->broken_locks[1] = false;
                e->broken_locks[2] = false;
            }
        }
        /* Auto-focus any charmed foe and highlight Serenade! so player notices immediately */
        for (i = 0u; i < b->enemy_count; i++) {
            if (b->enemies[i].alive && b->enemies[i].charmed) {
                b->selected_enemy = i;
                b->selected_cmd = 5u;
                break;
            }
        }
        return;
    }
    e = &b->enemies[b->enemy_turn_idx];
    if (e->charmed) {
        if (e->charm_turns > 0u) e->charm_turns--;
        if (e->charm_turns == 0u) {
            e->charmed = false;
            e->staggered = false;
            spawn_ftext(st, e->home_x, (int16_t)(e->home_y - 26), "Calmed down", 3, 12, false);
        } else {
            spawn_burst(st, 5, e->home_x, (int16_t)(e->home_y - 22), 6, 3, 10, true);
            spawn_ftext(st, e->home_x, (int16_t)(e->home_y - 30), "Lovestruck!", 3, 10, false);
        }
        b->enemy_turn_idx++;
        b->phase_timer = 0;
        b->turn_pause_frames = 28u;
        return;
    }
    if (e->staggered) {
        spawn_ftext(st, e->home_x, (int16_t)(e->home_y - 26), "Staggered!", 3, 11, false);
        b->enemy_turn_idx++;
        b->phase_timer = 0;
        b->turn_pause_frames = 28u;
        return;
    }
    if (e->charge_turns > 1) {
        e->charge_turns--;
        spawn_ftext(st, e->home_x, (int16_t)(e->home_y - 28), "Charging...", 3, 4, false);
        spawn_burst(st, 3, e->home_x, (int16_t)(e->home_y - 12), 6, 3, 4, true);
        b->enemy_turn_idx++;
        b->phase_timer = 0;
        b->turn_pause_frames = 28u;
        return;
    }
    /* Tactical Ally Synergy: once per fight, an uncharging foe may rally a badly hurt ally! */
    if (e->charge_turns == 0u && !e->rallied_ally && b->enemy_count > 1u) {
        uint8_t ally_i = (uint8_t)(1u - b->enemy_turn_idx);
        HearthBattleEnemy *ally = &b->enemies[ally_i];
        if (ally->alive && !ally->charmed && ally->hp * 2 < ally->max_hp &&
            hearth_prng_range(&HS.prng, 1, 100) <= 24) {
            int16_t heal = (int16_t)(ally->max_hp / 5);
            char rtxt[16];
            if (heal < 10) heal = 10;
            ally->hp = (int16_t)((ally->hp + heal > ally->max_hp) ? ally->max_hp : ally->hp + heal);
            e->rallied_ally = true;
            e->flash_frames = 5u;
            push_sfx(st, SFX_HEAL);
            spawn_burst(st, 5, ally->home_x, (int16_t)(ally->home_y - 12), 10, 0, 4, true);
            fmt_int_text(rtxt, sizeof(rtxt), "+", heal, " HP");
            spawn_ftext(st, ally->home_x, (int16_t)(ally->home_y - 30), rtxt, 0, 4, false);
            copy_str_safe(b->banner, sizeof(b->banner), "Enemy rallied its ally!");
            b->banner_frames = 44;
            b->enemy_turn_idx++;
            b->phase_timer = 0;
            b->turn_pause_frames = 30u;
            return;
        }
    }
    b->phase = BPHASE_ENEMY_TELEGRAPH;
    b->phase_timer = 0;
    b->timed_result = 0;
    b->timed_buffer = 0;
    b->parry_counter_pending = false;
    if (e->charge_turns == 1) {
        copy_str_safe(b->banner, sizeof(b->banner), e->special_name);
        b->banner_frames = 68;
    } else {
        copy_str_safe(b->banner, sizeof(b->banner), "Incoming! Ready Parry!");
        b->banner_frames = 44;
    }
}

static void step_battle_enemy(HearthState *st) {
    HearthBattleState *b = &HS.battle;
    HearthPartyMember *actor = &HS.party[b->active_slot];
    HearthBattleEnemy *e;

    if (b->phase == BPHASE_ENEMY_SELECT) {
        step_battle_enemy_select(st);
        return;
    }
    if (b->phase == BPHASE_ENEMY_TELEGRAPH) {
        uint16_t dur;
        int16_t jitter;
        bool ranged;
        e = &b->enemies[b->enemy_turn_idx];
        ranged = enemy_is_ranged_caster(e->sprite_id);
        dur = (e->charge_turns == 1) ? 52u : 30u;
        jitter = ((b->phase_timer > (dur >> 1)) && ((b->phase_timer & 2u) != 0u)) ? 2 : 0;
        if (ranged) {
            /* Levitating magical charge gather! */
            e->x = (int16_t)(e->home_x + jitter);
            e->y = (int16_t)(e->home_y - sin_arc(b->phase_timer, dur, 14));
            e->scale_x_fp = 236;
            e->scale_y_fp = 286;
        } else {
            e->x = (int16_t)(e->home_x + sin_arc(b->phase_timer, dur, 16) + jitter);
            e->y = (int16_t)(e->home_y - ((e->charge_turns == 1) ? sin_arc(b->phase_timer, dur, 12) : 0));
            e->scale_x_fp = 315;
            e->scale_y_fp = 195;
        }
        if (b->phase_timer == 8u || (dur == 52u && b->phase_timer == 28u)) {
            e->flash_frames = 4;
            spawn_burst(st, 3, (int16_t)(e->x - 6), (int16_t)(e->y - 14), 6, 3, (e->charge_turns == 1) ? 4 : 10, true);
            if (b->phase_timer == 8u) push_sfx(st, ranged ? SFX_SPELL_CAST : SFX_ENEMY_ALERT);
        }
        if (b->phase_timer >= dur) {
            uint8_t evfx = ranged ? enemy_ranged_vfx(e->sprite_id) : (uint8_t)BVFX_ENEMY_CLAW;
            b->phase = BPHASE_ENEMY_LUNGE;
            b->phase_timer = 0;
            b->timed_result = 0;
            b->timed_buffer = 0;
            set_battle_vfx(b, evfx, 48u, e->home_x, (int16_t)(e->home_y - 12), b->hero_home_x, (int16_t)(b->hero_home_y - 12));
        }
    } else if (b->phase == BPHASE_ENEMY_LUNGE) {
        const uint16_t dur = 48u;
        int16_t dest_x = (int16_t)(b->hero_home_x + 24);
        int16_t arc_h;
        uint16_t prog = (uint16_t)((b->phase_timer * 171u) >> 5);
        uint16_t win = (HS.tuning.parry_window_f < 8) ? 8u : (uint16_t)HS.tuning.parry_window_f;
        uint16_t sweet_start = (dur > win) ? (uint16_t)(dur - win) : 1u;
        uint16_t sweet_fp;
        bool ranged;
        e = &b->enemies[b->enemy_turn_idx];
        ranged = enemy_is_ranged_caster(e->sprite_id);
        if (prog > 256u) prog = 256u;
        sweet_fp = (uint16_t)((sweet_start * 171u) >> 5);
        if (sweet_fp > 256u) sweet_fp = 256u;

        if (ranged) {
            /* Ranged foes hover & cast a glowing energy projectile toward the hero! */
            int16_t px = (int16_t)(e->home_x + (((int32_t)(b->hero_home_x - e->home_x) * (int32_t)prog) >> 8));
            int16_t py = (int16_t)(e->home_y - 12 + (((int32_t)(b->hero_home_y - e->home_y) * (int32_t)prog) >> 8)
                - sin_arc(b->phase_timer, dur, 20));
            e->x = (int16_t)(e->home_x - sin_arc(b->phase_timer, dur, 10));
            e->y = (int16_t)(e->home_y - 10 + ((b->phase_timer & 4u) ? 1 : -1));
            if ((b->phase_timer & 3u) == 0u) {
                spawn_particle(st, 3, px, py, 20, -10, 12, 3, 3, 10, true);
            }
        } else {
            bool heavy = (e->is_boss || e->sprite_id == SPR_ENEMY_BOAR ||
                          e->sprite_id == SPR_ENEMY_FROST_YETI || e->sprite_id == SPR_ENEMY_MAGMA_GOLEM);
            arc_h = (e->charge_turns == 1 || heavy) ? 34 : 20;
            e->x = (int16_t)(e->home_x + (((int32_t)(dest_x - e->home_x) * (int32_t)prog) >> 8));
            e->y = (int16_t)(e->home_y + (((int32_t)(b->hero_home_y - e->home_y) * (int32_t)prog) >> 8)
                - sin_arc(b->phase_timer, dur, arc_h));
            if (heavy && (b->phase_timer & 3u) == 0u) {
                spawn_particle(st, 3, (int16_t)(e->x + 6), (int16_t)(e->y - 4), 45, -20, 10, 2, 3, 12, true);
            }
        }

        b->ring.active = true;
        b->ring.is_parry = true;
        b->ring.is_serenade = false;
        b->ring.x = b->hero_home_x;
        b->ring.y = (int16_t)(b->hero_home_y - 14);
        b->ring.progress_fp = prog;
        b->ring.sweet_start_fp = sweet_fp;
        b->ring.result = b->timed_result;

        if (b->timed_result == 0u && b->timed_buffer > 0u && b->phase_timer >= sweet_start) {
            b->timed_result = 1u;
            b->ring.result = 1u;
            b->timed_buffer = 0u;
            push_sfx(st, SFX_CURSOR);
        }

        /* Boss Charged Specials land a 2-hit combo: shockwave opener at t=24 + parryable heavy slam at t=48! */
        if (e->is_boss && e->charge_turns == 1 && b->phase_timer == 24u) {
            battle_boss_opener_hit(st, e);
        }

        if (b->phase_timer >= dur) {
            b->phase = BPHASE_ENEMY_IMPACT;
            b->phase_timer = 0;
            resolve_enemy_hit(st, e);
            if (b->timed_result == 1u) {
                set_battle_vfx(b, BVFX_GUARD_SHIELD, 20u, b->hero_home_x, (int16_t)(b->hero_home_y - 12), e->x, e->y);
                if (!ranged) e->x = (int16_t)(e->x + 18);
            }
        }
    } else if (b->phase == BPHASE_ENEMY_IMPACT) {
        if (b->phase_timer >= 26u) {
            e = &b->enemies[b->enemy_turn_idx];
            b->ring.active = false;
            if (b->parry_counter_pending && actor->hp > 0 && e->alive && !e->charmed) {
                e->x = e->home_x;
                e->y = e->home_y;
                b->phase = BPHASE_PARRY_COUNTER;
                b->phase_timer = 0;
            } else {
                b->return_start_x = e->x;
                b->return_start_y = e->y;
                b->phase = BPHASE_ENEMY_RETURN;
                b->phase_timer = 0;
            }
        }
    } else {
        const uint16_t dur = 24u;
        uint16_t prog = (uint16_t)((b->phase_timer * 342u) >> 5);
        int healthy;
        uint8_t p_idx;
        uint8_t pcnt = (HS.party_count > 0u && HS.party_count <= HEARTH_MAX_PARTY) ? HS.party_count : 3u;
        e = &b->enemies[b->enemy_turn_idx];
        if (prog > 256u) prog = 256u;
        e->x = (int16_t)(b->return_start_x + (((int32_t)(e->home_x - b->return_start_x) * (int32_t)prog) >> 8));
        e->y = (int16_t)(b->return_start_y + (((int32_t)(e->home_y - b->return_start_y) * (int32_t)prog) >> 8)
            - sin_arc(b->phase_timer, dur, 12));
        if (b->phase_timer >= dur) {
            e->x = e->home_x;
            e->y = e->home_y;
            if (e->charge_turns == 1) { e->charge_turns = 0; e->lock_count = 0; }

            if (actor->hp <= 0) {
                healthy = -1;
                for (p_idx = 0u; p_idx < pcnt; p_idx++) {
                    if (HS.party[p_idx].hp > 0) { healthy = (int)p_idx; break; }
                }
                if (healthy >= 0) {
                    b->active_slot = (uint8_t)healthy;
                    HS.active_slot = (uint8_t)healthy;
                    push_sfx(st, SFX_SUMMON_ARC);
                } else {
                    b->phase = BPHASE_DEFEAT_POSE;
                    b->phase_timer = 0;
                    return;
                }
            }
            b->enemy_turn_idx++;
            b->phase = BPHASE_ENEMY_SELECT;
            b->phase_timer = 0;
            b->turn_pause_frames = 22u;
        }
    }
}

static void step_battle(HearthState *st, uint16_t just_pressed) {
    HearthBattleState *b = &HS.battle;
    uint8_t i;

    if (!b->active) return;

    if (b->banner_frames > 0) b->banner_frames--;
    if (b->hero_flash_frames > 0) b->hero_flash_frames--;
    if (b->vfx_kind != BVFX_NONE) {
        b->vfx_timer++;
        if (b->vfx_timer >= b->vfx_dur) {
            b->vfx_kind = BVFX_NONE;
            b->vfx_timer = 0;
        }
    }
    b->hero_scale_x_fp = (int16_t)(b->hero_scale_x_fp + ((FP_ONE - b->hero_scale_x_fp) >> 2));
    b->hero_scale_y_fp = (int16_t)(b->hero_scale_y_fp + ((FP_ONE - b->hero_scale_y_fp) >> 2));

    for (i = 0; i < b->enemy_count; i++) {
        HearthBattleEnemy *e = &b->enemies[i];
        if (e->flash_frames > 0) e->flash_frames--;
        if (e->hurt_frames > 0) e->hurt_frames--;
        if (e->dying_frames > 0u) {
            e->dying_frames--;
            if ((e->dying_frames & 3u) == 0u) {
                spawn_particle(st, 4,
                    (int16_t)(e->home_x + hearth_prng_range(&HS.prng, -10, 10)),
                    (int16_t)(e->home_y - 12 + hearth_prng_range(&HS.prng, -8, 6)),
                    0, -52, 16, 2, 3, (e->dying_frames > 12u) ? 12 : 11, true);
            }
        }
        e->scale_x_fp = (int16_t)(e->scale_x_fp + ((FP_ONE - e->scale_x_fp) >> 2));
        e->scale_y_fp = (int16_t)(e->scale_y_fp + ((FP_ONE - e->scale_y_fp) >> 2));
        if (e->alive) {
            e->anim_frame++;
            if (e->charmed && ((((uint16_t)HS.frame_count) & 15u) == 0u)) {
                spawn_particle(st, 5, (int16_t)(e->x + hearth_prng_range(&HS.prng, -8, 8)),
                    (int16_t)(e->y - 22), 0, -40, 18, 2, 3, 10, true);
            }
        }
    }

    if (just_pressed & PAD_A) b->timed_buffer = 9;
    else if (b->timed_buffer > 0) b->timed_buffer--;

    b->phase_timer++;

    switch (b->phase) {
        case BPHASE_INTRO: {
            const uint16_t dur = 48u;
            uint16_t t = (b->phase_timer > dur) ? dur : b->phase_timer;
            uint16_t rem = (uint16_t)(dur - t);
            uint16_t rem_fp = (uint16_t)((rem * 171u) >> 5);
            if (rem_fp > 256u) rem_fp = 256u;
            b->hero_x = (int16_t)(b->hero_home_x - ((54 * (int32_t)rem_fp) >> 8));
            b->hero_y = (int16_t)(b->hero_home_y - sin_arc(t, dur, 18));
            for (i = 0; i < b->enemy_count; i++) {
                b->enemies[i].x = (int16_t)(b->enemies[i].home_x + ((56 * (int32_t)rem_fp) >> 8));
                b->enemies[i].y = (int16_t)(b->enemies[i].home_y - sin_arc(t, dur, 14));
            }
            if (b->phase_timer >= dur) {
                b->hero_x = b->hero_home_x;
                b->hero_y = b->hero_home_y;
                b->hero_scale_x_fp = 320;
                b->hero_scale_y_fp = 200;
                for (i = 0; i < b->enemy_count; i++) {
                    b->enemies[i].x = b->enemies[i].home_x;
                    b->enemies[i].y = b->enemies[i].home_y;
                }
                b->phase = BPHASE_COMMAND;
                b->phase_timer = 0;
                b->selected_enemy = first_alive_enemy(b);
            }
            break;
        }

        case BPHASE_COMMAND:
        case BPHASE_SWAP_ARC:
            step_battle_command(st, just_pressed);
            break;

        case BPHASE_PLAYER_WINDUP:
            step_battle_player_windup(st);
            break;

        case BPHASE_PLAYER_LUNGE:
            step_battle_player_lunge(st);
            break;

        case BPHASE_PLAYER_IMPACT:
        case BPHASE_PLAYER_FOLLOWUP:
        case BPHASE_PLAYER_RETURN:
            step_battle_player_aftermath(st);
            break;

        case BPHASE_SERENADE:
            step_battle_serenade(st);
            break;

        case BPHASE_PARRY_COUNTER:
            step_battle_parry_counter(st);
            break;

        case BPHASE_HEARTBURST:
            step_battle_heartburst(st);
            break;

        case BPHASE_ENEMY_SELECT:
        case BPHASE_ENEMY_TELEGRAPH:
        case BPHASE_ENEMY_LUNGE:
        case BPHASE_ENEMY_IMPACT:
        case BPHASE_ENEMY_RETURN:
            step_battle_enemy(st);
            break;

        case BPHASE_VICTORY_POSE: {
            if ((b->phase_timer & 15u) == 0u) {
                b->hero_scale_x_fp = 225;
                b->hero_scale_y_fp = 295;
            }
            if (b->phase_timer >= 72u) {
                if (b->field_enemy_idx >= 0 && b->field_enemy_idx < HEARTH_MAX_FIELD_ENEMIES) {
                    HS.field_enemies[(int)b->field_enemy_idx].alive = false;
                }
                if (b->encounter_preset == ENCOUNTER_SHRINE_BOSS) {
                    HS.flag_boss_defeated = true;
                } else if (b->encounter_preset == ENCOUNTER_SEWER_BOSS) {
                    HS.flag_muckmaw_defeated = true;
                    if (HS.story_stage < STORY_MUCKMAW_DEFEATED) HS.story_stage = STORY_MUCKMAW_DEFEATED;
                } else if (b->encounter_preset == ENCOUNTER_IRONFANG_BOSS) {
                    HS.flag_ironfang_defeated = true;
                    HS.story_stage = STORY_IRONFANG_DEFEATED;
                }
                HS.mode = MODE_BATTLE_VICTORY;
            }
            break;
        }

        case BPHASE_DEFEAT_POSE: {
            uint8_t p_idx;
            uint8_t pcnt = (HS.party_count > 0u && HS.party_count <= HEARTH_MAX_PARTY) ? HS.party_count : 3u;
            if (b->phase_timer >= 44u) {
                HS.spirit_gauge = 0u;
                for (p_idx = 0u; p_idx < pcnt; p_idx++) {
                    HS.party[p_idx].hp = HS.party[p_idx].max_hp;
                    HS.party[p_idx].mp = HS.party[p_idx].max_mp;
                }
                if (st->has_waystone) {
                    st->hero_fx = TO_FP((int16_t)st->waystone_tx * 16 + 8);
                    st->hero_fy = TO_FP((int16_t)(st->waystone_ty + 1) * 16 + 8);
                }
                snap_cam_to_hero(st);
                st->mode = MODE_BATTLE_DEFEAT;
            }
            break;
        }
    }
}

/* ============================================================================
 * MERCHANT SHOPS (MODE_SHOP: BUY ITEMS OR SELL CAUGHT FISH FOR GUILDERS)
 * ============================================================================ */
void hearth_open_shop(HearthState *st, uint8_t shop_id) {
    HearthShopState *sh = &st->shop;
    sh->active = true;
    sh->shop_id = shop_id;
    sh->tab = 0;
    sh->cursor = 0;
    sh->msg_timer = 90;
    if (shop_id == 4u) sh->title = "Zari's Golden Babana Stall";
    else if (shop_id == 3u) sh->title = "Tessa's Sunhill Bakery";
    else if (shop_id == 2u) sh->title = "Maple's Mountain Bakery";
    else if (shop_id == 1u) sh->title = "Porkins' Citadel Provisions";
    else sh->title = "Barnaby's Mouse Market";
    copy_str_safe(sh->msg, sizeof(sh->msg), "L/R: Switch Buy / Sell Fish  B: Exit");
    st->dialogue.active = false;
    st->mode = MODE_SHOP;
    push_sfx(st, SFX_CONFIRM);
}

static void shop_buy_item(HearthState *st, uint8_t idx) {
    const HearthShopItem *it;
    HearthShopState *sh = &st->shop;
    if (idx >= HEARTH_SHOP_ITEM_COUNT) return;
    it = &HEARTH_SHOP_ITEMS[idx];
    if (it->item_kind == 3u && st->lure_tier >= 1u) {
        copy_str_safe(sh->msg, sizeof(sh->msg), "You already own River Lure!");
        push_sfx(st, SFX_CANCEL);
        return;
    }
    if (it->item_kind == 4u && st->lure_tier >= 2u) {
        copy_str_safe(sh->msg, sizeof(sh->msg), "You already own Glow Lure!");
        push_sfx(st, SFX_CANCEL);
        return;
    }
    if ((it->item_kind == 6u && (st->eq_wand_mask & 2u) != 0u) ||
        (it->item_kind == 7u && (st->eq_cloak_mask & 2u) != 0u) ||
        (it->item_kind == 8u && (st->eq_charm_mask & 2u) != 0u)) {
        copy_str_safe(sh->msg, sizeof(sh->msg), "Rowan already owns that gear!");
        push_sfx(st, SFX_CANCEL);
        return;
    }
    if (st->guilders < it->price) {
        copy_str_safe(sh->msg, sizeof(sh->msg), "Not enough Guilders!");
        push_sfx(st, SFX_CANCEL);
        return;
    }
    st->guilders = (uint16_t)(st->guilders - it->price);
    if (it->item_kind == 0u) st->potions++;
    else if (it->item_kind == 1u) st->star_drops++;
    else if (it->item_kind == 2u) st->snacks++;
    else if (it->item_kind == 3u) st->lure_tier = 1;
    else if (it->item_kind == 4u) st->lure_tier = 2;
    else if (it->item_kind == 5u) st->babanas++;
    else if (it->item_kind == 6u) { st->eq_wand_mask |= 2u; if (st->eq_wand < 1u) { st->eq_wand = 1u; hearth_apply_rowan_equip(st); } }
    else if (it->item_kind == 7u) { st->eq_cloak_mask |= 2u; if (st->eq_cloak < 1u) { st->eq_cloak = 1u; hearth_apply_rowan_equip(st); } }
    else if (it->item_kind == 8u) { st->eq_charm_mask |= 2u; if (st->eq_charm < 1u) { st->eq_charm = 1u; hearth_apply_rowan_equip(st); } }

    copy_str_safe(sh->msg, sizeof(sh->msg), (it->item_kind >= 6u) ? "Equipped on Rowan!" : "Purchased! Thank you!");
    sh->msg_timer = 75;
    push_sfx(st, SFX_COIN);
}

/* ============================================================================
 * 8-TAB IN-GAME PAUSE MENU (MODE_PAUSE_MENU: SNES X / GENESIS C / PC ESC,I,C)
 * ============================================================================ */
static uint8_t pause_menu_row_count(const HearthState *st) {
    uint8_t tab = st->menu.tab;
    if (tab == PMENU_TAB_PARTY) {
        return (st->party_count > 0u && st->party_count <= (uint8_t)HEARTH_MAX_PARTY) ? st->party_count : 3u;
    }
    if (tab == PMENU_TAB_ITEMS)    return 4u;
    if (tab == PMENU_TAB_EQUIP)    return (uint8_t)HEARTH_EQUIP_SLOTS;
    if (tab == PMENU_TAB_SPELLS)   return (uint8_t)HEARTH_SPELL_COUNT;
    if (tab == PMENU_TAB_LOCKET)   return (uint8_t)HEARTH_VIRTUE_COUNT;
    if (tab == PMENU_TAB_BESTIARY) return (uint8_t)HEARTH_BESTIARY_COUNT;
    if (tab == PMENU_TAB_QUESTS)   return (uint8_t)HEARTH_QUEST_COUNT;
    return 6u; /* PMENU_TAB_SYSTEM */
}

static void pause_menu_heal_party(HearthState *st, int16_t hp_add, int16_t mp_add, bool full) {
    uint8_t i;
    uint8_t pcnt = (st->party_count > 0u && st->party_count <= (uint8_t)HEARTH_MAX_PARTY) ? st->party_count : 3u;
    for (i = 0u; i < pcnt; i++) {
        if (full) {
            st->party[i].hp = st->party[i].max_hp;
            st->party[i].mp = st->party[i].max_mp;
        } else {
            int16_t nhp = (int16_t)(st->party[i].hp + hp_add);
            int16_t nmp = (int16_t)(st->party[i].mp + mp_add);
            if (nhp > st->party[i].max_hp) nhp = st->party[i].max_hp;
            if (nmp > st->party[i].max_mp) nmp = st->party[i].max_mp;
            st->party[i].hp = nhp;
            st->party[i].mp = nmp;
        }
    }
}

static uint8_t next_owned_tier(uint8_t cur, uint8_t mask) {
    uint8_t k;
    for (k = 1u; k <= (uint8_t)HEARTH_EQUIP_TIERS; k++) {
        uint8_t cand = (uint8_t)((cur + k) % (uint8_t)HEARTH_EQUIP_TIERS);
        if ((mask & (uint8_t)(1u << cand)) != 0u) return cand;
    }
    return cur;
}

static void pause_menu_action_item_equip(HearthState *st) {
    HearthPauseMenuState *mn = &st->menu;
    uint8_t c = mn->cursor;
    if (mn->tab == PMENU_TAB_PARTY) {
        uint8_t pcnt = (st->party_count > 0u && st->party_count <= (uint8_t)HEARTH_MAX_PARTY) ? st->party_count : 3u;
        if (c < pcnt && st->party[c].hp > 0) {
            st->active_slot = c;
            copy_str_safe(mn->msg, sizeof(mn->msg), "Set as active battle lead!");
            mn->msg_timer = 65u;
            push_sfx(st, SFX_CONFIRM);
        } else {
            copy_str_safe(mn->msg, sizeof(mn->msg), "Cannot lead while KO'd!");
            mn->msg_timer = 55u;
            push_sfx(st, SFX_CANCEL);
        }
        return;
    }
    if (mn->tab == PMENU_TAB_ITEMS) {
        if (c == 0u && st->potions > 0u) {
            st->potions--;
            pause_menu_heal_party(st, 45, 10, false);
            copy_str_safe(mn->msg, sizeof(mn->msg), "Sun Tonic: Party +45HP +10MP!");
            mn->msg_timer = 75u;
            push_sfx(st, SFX_HEAL);
        } else if (c == 1u && st->star_drops > 0u) {
            st->star_drops--;
            pause_menu_heal_party(st, 0, 15, false);
            copy_str_safe(mn->msg, sizeof(mn->msg), "Star Drop: Party +15 MP!");
            mn->msg_timer = 75u;
            push_sfx(st, SFX_HEAL);
        } else if (c == 2u && st->snacks > 0u) {
            st->snacks--;
            pause_menu_heal_party(st, 0, 0, true);
            copy_str_safe(mn->msg, sizeof(mn->msg), "Treat Feast: Party Full HP/MP!");
            mn->msg_timer = 75u;
            push_sfx(st, SFX_HEAL);
        } else if (c == 3u && st->babanas > 0u) {
            st->babanas--;
            pause_menu_heal_party(st, 70, 15, false);
            copy_str_safe(mn->msg, sizeof(mn->msg), "Golden Babana: +70HP +15MP!");
            mn->msg_timer = 75u;
            push_sfx(st, SFX_HEAL);
        } else {
            copy_str_safe(mn->msg, sizeof(mn->msg), "None in pack!");
            mn->msg_timer = 55u;
            push_sfx(st, SFX_CANCEL);
        }
        return;
    }
    if (mn->tab == PMENU_TAB_EQUIP) {
        uint8_t nxt;
        if (c == 0u) {
            nxt = next_owned_tier(st->eq_wand, st->eq_wand_mask);
            if (nxt != st->eq_wand) {
                st->eq_wand = nxt;
                hearth_apply_rowan_equip(st);
                copy_str_safe(mn->msg, sizeof(mn->msg), HEARTH_EQUIP_TABLE[nxt].name);
                push_sfx(st, SFX_CONFIRM);
            } else {
                copy_str_safe(mn->msg, sizeof(mn->msg), "No other Wands owned yet!");
                push_sfx(st, SFX_CANCEL);
            }
        } else if (c == 1u) {
            nxt = next_owned_tier(st->eq_cloak, st->eq_cloak_mask);
            if (nxt != st->eq_cloak) {
                st->eq_cloak = nxt;
                hearth_apply_rowan_equip(st);
                copy_str_safe(mn->msg, sizeof(mn->msg), HEARTH_EQUIP_TABLE[4u + nxt].name);
                push_sfx(st, SFX_CONFIRM);
            } else {
                copy_str_safe(mn->msg, sizeof(mn->msg), "No other Cloaks owned yet!");
                push_sfx(st, SFX_CANCEL);
            }
        } else {
            nxt = next_owned_tier(st->eq_charm, st->eq_charm_mask);
            if (nxt != st->eq_charm) {
                st->eq_charm = nxt;
                hearth_apply_rowan_equip(st);
                copy_str_safe(mn->msg, sizeof(mn->msg), HEARTH_EQUIP_TABLE[8u + nxt].name);
                push_sfx(st, SFX_CONFIRM);
            } else {
                copy_str_safe(mn->msg, sizeof(mn->msg), "No other Charms owned yet!");
                push_sfx(st, SFX_CANCEL);
            }
        }
        mn->msg_timer = 65u;
    }
}

static void pause_menu_action_spell_sys(HearthState *st) {
    HearthPauseMenuState *mn = &st->menu;
    uint8_t c = mn->cursor;
    if (mn->tab == PMENU_TAB_SPELLS) {
        if ((st->spells_unlocked_mask & (uint16_t)(1u << c)) == 0u) {
            copy_str_safe(mn->msg, sizeof(mn->msg), "Spell not learned yet!");
            mn->msg_timer = 55u;
            push_sfx(st, SFX_CANCEL);
            return;
        }
        if (c == 1u) {
            /* Mending Dew: Field Heal! */
            if (st->party[0].mp < 7) {
                copy_str_safe(mn->msg, sizeof(mn->msg), "Rowan needs 7 MP!");
                push_sfx(st, SFX_CANCEL);
            } else {
                st->party[0].mp = (int16_t)(st->party[0].mp - 7);
                pause_menu_heal_party(st, 45, 0, false);
                copy_str_safe(mn->msg, sizeof(mn->msg), "Mending Dew: Party +45 HP!");
                push_sfx(st, SFX_HEAL);
            }
            mn->msg_timer = 75u;
            return;
        }
        if (c == 7u) {
            /* Waystone Recall: Warp to zone's Waystone */
            if (!st->has_waystone) {
                copy_str_safe(mn->msg, sizeof(mn->msg), "No Waystone in this area!");
                push_sfx(st, SFX_CANCEL);
            } else if (st->party[0].mp < 8) {
                copy_str_safe(mn->msg, sizeof(mn->msg), "Rowan needs 8 MP!");
                push_sfx(st, SFX_CANCEL);
            } else {
                st->party[0].mp = (int16_t)(st->party[0].mp - 8);
                st->hero_fx = TO_FP((int16_t)st->waystone_tx * 16 + 8);
                st->hero_fy = TO_FP((int16_t)(st->waystone_ty + 1) * 16 + 8);
                snap_cam_to_hero(st);
                st->mode = MODE_EXPLORE;
                push_sfx(st, SFX_PORTAL);
                spawn_burst(st, 3, FP_PX(st->hero_fx), FP_PX(st->hero_fy), 12, 3, 15, false);
                return;
            }
            mn->msg_timer = 70u;
            return;
        }
        copy_str_safe(mn->msg, sizeof(mn->msg), HEARTH_SPELL_TABLE[c].desc);
        mn->msg_timer = 65u;
        push_sfx(st, SFX_CURSOR);
        return;
    }
    if (mn->tab == PMENU_TAB_SYSTEM) {
        if (c == 0u) {
            if (hearth_can_save_menu_here(st)) {
                hearth_open_save_menu(st, false, (uint8_t)MODE_PAUSE_MENU);
            } else {
                copy_str_safe(mn->msg, sizeof(mn->msg),
                              st->designer_sandbox ? "Saving is for Story Mode only!"
                                                   : "Save on World Map or Waystone!");
                mn->msg_timer = 75u;
                push_sfx(st, SFX_CANCEL);
            }
        } else if (c == 1u) {
            hearth_open_save_menu(st, true, (uint8_t)MODE_PAUSE_MENU);
        } else if (c == 2u) {
            st->auto_dash = !st->auto_dash;
            copy_str_safe(mn->msg, sizeof(mn->msg), st->auto_dash ? "Auto-Run: ON" : "Auto-Run: OFF");
            mn->msg_timer = 55u;
            push_sfx(st, SFX_CONFIRM);
        } else if (c == 3u) {
            st->opt_relaxed_timing = !st->opt_relaxed_timing;
            st->tuning.timed_hit_window_f = st->opt_relaxed_timing ? 18u : 12u;
            st->tuning.parry_window_f = st->opt_relaxed_timing ? 18u : 12u;
            copy_str_safe(mn->msg, sizeof(mn->msg),
                st->opt_relaxed_timing ? "Timing: Relaxed (18f)" : "Timing: Standard (12f)");
            mn->msg_timer = 55u;
            push_sfx(st, SFX_CONFIRM);
        } else if (c == 4u) {
            st->opt_fast_text = !st->opt_fast_text;
            copy_str_safe(mn->msg, sizeof(mn->msg), st->opt_fast_text ? "Text Speed: Fast" : "Text Speed: Normal");
            mn->msg_timer = 55u;
            push_sfx(st, SFX_CONFIRM);
        } else {
            hearth_return_to_title(st);
        }
    }
}

static void step_pause_menu(HearthState *st, uint16_t just_pressed) {
    HearthPauseMenuState *mn = &st->menu;
    uint8_t rows = pause_menu_row_count(st);
    if (mn->msg_timer > 0u) mn->msg_timer--;
    if (mn->open_timer < 16u) mn->open_timer++;
    if (mn->tab_timer < 12u) mn->tab_timer++;
    mn->anim_tick++;
    if (rows == 0u) rows = 1u;
    if (mn->cursor >= rows) mn->cursor = 0u;

    if (just_pressed & (PAD_B | PAD_X)) {
        hearth_close_pause_menu(st);
        return;
    }
    if (just_pressed & (PAD_LEFT | PAD_L)) {
        mn->tab = (uint8_t)((mn->tab + (uint8_t)PMENU_TAB_COUNT - 1u) % (uint8_t)PMENU_TAB_COUNT);
        mn->cursor = 0u;
        mn->tab_timer = 0u;
        mn->msg_timer = 0u;
        push_sfx(st, SFX_CURSOR);
        return;
    }
    if (just_pressed & (PAD_RIGHT | PAD_R)) {
        mn->tab = (uint8_t)((mn->tab + 1u) % (uint8_t)PMENU_TAB_COUNT);
        mn->cursor = 0u;
        mn->tab_timer = 0u;
        mn->msg_timer = 0u;
        push_sfx(st, SFX_CURSOR);
        return;
    }
    if (just_pressed & PAD_UP) {
        mn->cursor = (uint8_t)((mn->cursor + rows - 1u) % rows);
        push_sfx(st, SFX_CURSOR);
    } else if (just_pressed & PAD_DOWN) {
        mn->cursor = (uint8_t)((mn->cursor + 1u) % rows);
        push_sfx(st, SFX_CURSOR);
    } else if (just_pressed & PAD_A) {
        if (mn->tab <= PMENU_TAB_EQUIP) {
            pause_menu_action_item_equip(st);
        } else if (mn->tab == PMENU_TAB_SPELLS || mn->tab == PMENU_TAB_SYSTEM) {
            pause_menu_action_spell_sys(st);
        } else {
            push_sfx(st, SFX_CURSOR);
        }
    }
}

static void shop_sell_fish(HearthState *st, uint8_t idx) {
    HearthShopState *sh = &st->shop;
    if (idx >= HEARTH_FISH_SPECIES) return;
    if (st->fish_bag[idx] == 0u) {
        copy_str_safe(sh->msg, sizeof(sh->msg), "None in your creel to sell!");
        push_sfx(st, SFX_CANCEL);
        return;
    }
    st->fish_bag[idx]--;
    st->guilders = (uint16_t)(st->guilders + HEARTH_FISH_TABLE[idx].sell_price);
    fmt_int_text(sh->msg, sizeof(sh->msg), "Sold for +", (int16_t)HEARTH_FISH_TABLE[idx].sell_price, "G!");
    sh->msg_timer = 75;
    push_sfx(st, SFX_COIN);
}

static void step_shop(HearthState *st, uint16_t just_pressed) {
    HearthShopState *sh = &st->shop;
    uint8_t max_rows = (sh->tab == 0u) ? (uint8_t)HEARTH_SHOP_ITEM_COUNT : (uint8_t)HEARTH_FISH_SPECIES;

    if (sh->msg_timer > 0) sh->msg_timer--;

    if (just_pressed & (PAD_B | PAD_START | PAD_X)) {
        sh->active = false;
        st->mode = MODE_EXPLORE;
        push_sfx(st, SFX_CANCEL);
        return;
    }
    if (just_pressed & (PAD_LEFT | PAD_RIGHT | PAD_L | PAD_R)) {
        sh->tab = (uint8_t)(sh->tab ^ 1u);
        sh->cursor = 0;
        push_sfx(st, SFX_CURSOR);
        return;
    }
    if (just_pressed & PAD_UP) {
        sh->cursor = (uint8_t)((sh->cursor + max_rows - 1u) % max_rows);
        push_sfx(st, SFX_CURSOR);
    } else if (just_pressed & PAD_DOWN) {
        sh->cursor = (uint8_t)((sh->cursor + 1u) % max_rows);
        push_sfx(st, SFX_CURSOR);
    } else if (just_pressed & PAD_A) {
        if (sh->tab == 0u) shop_buy_item(st, sh->cursor);
        else shop_sell_fish(st, sh->cursor);
    }
}

/* ============================================================================
 * ZELDA / SEA-OF-STARS TIMED-REEL FISHING MINIGAME (MODE_FISHING)
 * ============================================================================ */
static uint8_t roll_fish_species(HearthState *st) {
    int16_t r = hearth_prng_range(&st->prng, 0, 99);
    if (r < 7) return 5u; /* Sunken Boot */
    if (st->zone_id == ZONE_CORAL_COVE) return (uint8_t)((r < 72) ? 4u : 0u); /* Tropical Coral Snapper */
    if (st->lure_tier >= 1u && r >= 84) return 4u; /* Rare Coral Snapper */
    if (st->zone_id == ZONE_SEWERS) return (uint8_t)((r < 68) ? 3u : 4u); /* Sewer Glow-Eel */
    if (st->zone_id == ZONE_WHISKERBURGH) return (uint8_t)((r < 65) ? 2u : 1u); /* Whisker Perch */
    if (st->zone_id == ZONE_ALDERBROOK) return (uint8_t)((r < 72) ? 1u : 0u); /* Mountain Meadow Trout */
    return (uint8_t)((r < 55) ? 0u : 1u); /* Sun Carp or Meadow Trout */
}

void hearth_start_fishing(HearthState *st) {
    HearthFishingState *f = &st->fishing;
    if (!st->fish_spot.active) return;

    hearth_memset(f, 0, (uint16_t)sizeof(*f));
    f->active = true;
    f->phase = FISH_PHASE_CAST;
    f->timer = 0;
    f->bite_delay = (uint16_t)hearth_prng_range(&st->prng, 65, 145);
    f->bobber_x = (int16_t)(((int16_t)st->fish_spot.tx + (int16_t)st->fish_spot.cast_dx) * 16 + 8);
    f->bobber_y = (int16_t)(((int16_t)st->fish_spot.ty + (int16_t)st->fish_spot.cast_dy) * 16 + 8);
    f->fish_pos = 50;
    f->fish_vel = 1;
    f->bar_pos = 50;
    f->bar_half_w = (uint8_t)(15u + st->lure_tier * 4u + (st->has_master_lure ? 7u : 0u));
    if (f->bar_half_w > 30u) f->bar_half_w = 30u;
    f->progress = 26;
    f->tension = 18;
    f->species = roll_fish_species(st);
    f->weight_oz = (uint8_t)hearth_prng_range(&st->prng, 10, 48);

    if (st->fish_spot.cast_dx > 0)      st->hero_dir = (uint8_t)DIR_RIGHT;
    else if (st->fish_spot.cast_dx < 0) st->hero_dir = (uint8_t)DIR_LEFT;
    else if (st->fish_spot.cast_dy < 0) st->hero_dir = (uint8_t)DIR_UP;
    else                                st->hero_dir = (uint8_t)DIR_DOWN;
    st->dialogue.active = false;
    st->mode = MODE_FISHING;
    push_sfx(st, SFX_WATER_SPLASH);
}

static void step_fishing_reeling(HearthState *st, uint16_t pad_bits) {
    HearthFishingState *f = &st->fishing;
    uint8_t agil = HEARTH_FISH_TABLE[f->species].agility;
    int16_t diff;

    /* Move player's sweet-spot bar with Left/Right or hold A to pull right */
    if (pad_bits & PAD_LEFT) f->bar_pos -= 3;
    if (pad_bits & PAD_RIGHT) f->bar_pos += 3;
    if (pad_bits & PAD_A) {
        if ((pad_bits & (PAD_LEFT | PAD_RIGHT)) == 0u) f->bar_pos += 2;
        if ((f->timer & 7u) == 0u) push_sfx(st, SFX_FISH_REEL);
    } else if ((pad_bits & (PAD_LEFT | PAD_RIGHT)) == 0u) {
        f->bar_pos -= 1;
    }
    f->bar_pos = iclamp16(f->bar_pos, 12, 88);

    /* Fish darts playfully inside 10..90 */
    if ((f->timer % (uint16_t)(28u - agil * 4u)) == 0u) {
        int16_t spd = (int16_t)agil;
        f->fish_vel = (int8_t)hearth_prng_range(&st->prng, (int16_t)(-spd), spd);
        if (f->fish_vel == 0) f->fish_vel = (int8_t)((f->fish_pos > 50) ? -1 : 1);
    }
    f->fish_pos = (int16_t)(f->fish_pos + f->fish_vel);
    if (f->fish_pos < 10) { f->fish_pos = 10; f->fish_vel = (int8_t)(-f->fish_vel); }
    if (f->fish_pos > 90) { f->fish_pos = 90; f->fish_vel = (int8_t)(-f->fish_vel); }

    diff = (int16_t)(f->fish_pos - f->bar_pos);
    if (diff < 0) diff = (int16_t)(-diff);

    if (diff <= (int16_t)f->bar_half_w) {
        /* Inside sweet spot -> reel progress climbs & tension eases! */
        if ((f->timer & 1u) == 0u && f->progress < 100u) f->progress++;
        if ((pad_bits & PAD_A) && (f->timer % 3u) == 0u && f->progress < 100u) f->progress++;
        if (f->tension > 0u && (f->timer % 3u) == 0u) f->tension--;
    } else {
        /* Outside sweet spot -> tension rises */
        if ((f->timer & 1u) == 0u && f->tension < 100u) f->tension++;
        if (f->progress > 4u && (f->timer % 5u) == 0u) f->progress--;
    }

    if (f->progress >= 100u) {
        f->phase = FISH_PHASE_CAUGHT;
        f->timer = 0;
        if (st->fish_bag[f->species] < 99u) st->fish_bag[f->species]++;
        st->fish_total_caught++;
        push_sfx(st, SFX_FISH_CATCH);
        spawn_burst(st, 2, f->bobber_x, f->bobber_y, 12, 0, 14, false);
        spawn_ftext(st, FP_PX(st->hero_fx), (int16_t)(FP_PX(st->hero_fy) - 24), HEARTH_FISH_TABLE[f->species].name, 3, 11, true);
    } else if (f->tension >= 100u) {
        f->phase = FISH_PHASE_ESCAPED;
        f->timer = 0;
        push_sfx(st, SFX_CANCEL);
    }
}

static void step_fishing(HearthState *st, uint16_t pad_bits, uint16_t just_pressed) {
    HearthFishingState *f = &st->fishing;
    f->timer++;

    if (just_pressed & PAD_B) {
        f->active = false;
        st->mode = MODE_EXPLORE;
        push_sfx(st, SFX_CANCEL);
        return;
    }

    if (f->phase == FISH_PHASE_CAST) {
        if (f->timer >= 20u) {
            f->phase = FISH_PHASE_WAIT_BITE;
            f->timer = 0;
            spawn_burst(st, 2, f->bobber_x, f->bobber_y, 6, 0, 14, false);
        }
    } else if (f->phase == FISH_PHASE_WAIT_BITE) {
        if (f->timer >= f->bite_delay) {
            f->phase = FISH_PHASE_BITE_ALERT;
            f->timer = 0;
            push_sfx(st, SFX_FISH_BITE);
            add_shake(st, 2, 6);
        }
    } else if (f->phase == FISH_PHASE_BITE_ALERT) {
        if (just_pressed & PAD_A) {
            f->phase = FISH_PHASE_REELING;
            f->timer = 0;
            push_sfx(st, SFX_FISH_REEL);
        } else if (f->timer >= 54u) {
            f->phase = FISH_PHASE_ESCAPED;
            f->timer = 0;
            push_sfx(st, SFX_CANCEL);
        }
    } else if (f->phase == FISH_PHASE_REELING) {
        step_fishing_reeling(st, pad_bits);
    } else {
        /* CAUGHT or ESCAPED summary: A casts again, B exits */
        if (f->timer > 18u && (just_pressed & PAD_A)) {
            hearth_start_fishing(st);
        }
    }
}

/* ============================================================================
 * DIALOGUE, INTERACTION & BYTECODE CUTSCENE VM
 * ============================================================================ */
static uint8_t infer_portrait_id(const HearthState *st, const char *speaker) {
    const char *p;
    if (speaker == NULL) return (uint8_t)PORTRAIT_NONE;
    if (speaker[0] == '\0') return (uint8_t)PORTRAIT_NONE;
    /* Possessive prop headers (e.g. "Rowan's Bed", "Grandma Mara's Bed") do not show a speaker portrait */
    for (p = speaker; *p != '\0'; p++) {
        if (*p == '\'') return (uint8_t)PORTRAIT_NONE;
    }
    if ((speaker[0] == 'R' && speaker[1] == 'o' && speaker[2] == 'w') ||
        (speaker[0] == 'L' && speaker[1] == 'i' && speaker[2] == 't')) {
        return (uint8_t)PORTRAIT_ROWAN;
    }
    if (speaker[0] == 'G' && speaker[1] == 'r' && speaker[2] == 'a' &&
        speaker[3] == 'n' && speaker[4] == 'd' && speaker[5] == 'm') {
        return (uint8_t)PORTRAIT_MARA;
    }
    if (speaker[0] == 'P' && speaker[1] == 'i' && speaker[2] == 'p' &&
        (speaker[3] == '\0' || speaker[3] == ' ')) {
        return (uint8_t)PORTRAIT_PIP;
    }
    if ((speaker[0] == 'B' && speaker[1] == 'a' && speaker[2] == 'k') ||
        (speaker[0] == 'M' && speaker[1] == 'a' && speaker[2] == 'p' && speaker[3] == 'l')) {
        return (uint8_t)PORTRAIT_MAPLE;
    }
    if (speaker[0] == 'J' && speaker[1] == 'a' && speaker[2] == 's') {
        return (uint8_t)PORTRAIT_JASPER;
    }
    if (speaker[0] == 'M' && speaker[1] == 'i' && speaker[2] == 'd') {
        return (uint8_t)PORTRAIT_MIDO;
    }
    if (speaker[0] == 'T' && speaker[1] == 'e' && speaker[2] == 's') {
        return (uint8_t)PORTRAIT_TESSA;
    }
    if ((speaker[0] == 'A' && speaker[1] == 'r' && speaker[2] == 'c') ||
        (speaker[0] == 'C' && speaker[1] == 'o' && speaker[2] == 'r')) {
        return (uint8_t)PORTRAIT_CORIN;
    }
    if ((speaker[0] == 'R' && speaker[1] == 'o' && speaker[2] == 'y') ||
        (speaker[0] == 'S' && speaker[1] == 'e' && speaker[2] == 'n')) {
        return (uint8_t)PORTRAIT_SENTINEL;
    }
    if ((speaker[0] == 'E' && speaker[1] == 'l' && speaker[2] == 'd') ||
        (speaker[0] == 'W' && speaker[1] == 'r' && speaker[2] == 'e') ||
        (speaker[0] == 'C' && speaker[1] == 'a' && speaker[2] == 'r' && speaker[3] == 'e')) {
        return (uint8_t)PORTRAIT_ELDER;
    }
    if ((speaker[0] == 'W' && speaker[1] == 'i' && speaker[2] == 't') ||
        (speaker[0] == 'M' && speaker[1] == 'o' && speaker[2] == 'r')) {
        return (uint8_t)PORTRAIT_MORWEN;
    }
    if (speaker[0] == 'S' && speaker[1] == 't' && speaker[2] == 'a') {
        return (uint8_t)PORTRAIT_STERLING;
    }
    if (speaker[0] == 'R' && speaker[1] == 'a' && speaker[2] == 'n') {
        return (uint8_t)PORTRAIT_JASPER;
    }
    if (speaker[0] == 'P' && speaker[1] == 'o' && speaker[2] == 'r') {
        return (uint8_t)PORTRAIT_BARNABY;
    }
    if (speaker[0] == 'B' && speaker[1] == 'a' && speaker[2] == 'r' &&
        (st->zone_id == ZONE_ALDERBROOK || st->zone_id == ZONE_ROWAN_HOME ||
         st->zone_id == ZONE_ROWAN_UPSTAIRS || st->zone_id == ZONE_ALDER_STATION ||
         st->zone_id == ZONE_ALDER_DEPOT || st->zone_id == ZONE_WHISPERING_WOODS ||
         st->zone_id == ZONE_HOLLOW_GLADE)) {
        return (uint8_t)PORTRAIT_BARNABY;
    }
    return (uint8_t)PORTRAIT_NONE;
}

static void load_dialogue_page(HearthState *st, const char *text) {
    HearthDialogue *d = &st->dialogue;
    uint16_t len, limit, cut, i, sent_cut, space_cut;
    const char *nxt;

    if (!text) {
        d->full_text = "";
        d->next_text = NULL;
        d->full_len = 0;
        d->visible_chars = 0;
        d->finished = true;
        return;
    }
    while (*text == ' ') text++;
    len = str_len16(text);
    if (st->tuning.ppu_mode == PPU_SNES_256x224) {
        if (d->portrait_id != PORTRAIT_NONE) {
            limit = (d->choice_count > 0u) ? 52u : 62u;
        } else {
            limit = (d->choice_count > 0u) ? 68u : 74u;
        }
    } else {
        if (d->portrait_id != PORTRAIT_NONE) {
            limit = (d->choice_count > 0u) ? 74u : 84u;
        } else {
            limit = (d->choice_count > 0u) ? 88u : 96u;
        }
    }

    if (len <= limit) {
        d->full_text = text;
        d->full_len = len;
        d->next_text = NULL;
    } else {
        sent_cut = 0u;
        space_cut = 0u;
        for (i = 0u; i < limit; i++) {
            char c = text[i];
            if (c == ' ') space_cut = i;
            if ((c == '.' || c == '!' || c == '?') &&
                (text[i + 1u] == ' ' || text[i + 1u] == '\0') &&
                i >= (uint16_t)(limit >> 1)) {
                sent_cut = (uint16_t)(i + 1u);
            }
        }
        if (sent_cut > 0u)       cut = sent_cut;
        else if (space_cut > 0u) cut = space_cut;
        else                     cut = limit;

        nxt = text + cut;
        while (*nxt == ' ') nxt++;
        d->full_text = text;
        d->full_len = cut;
        d->next_text = (*nxt != '\0') ? nxt : NULL;
    }
    d->visible_chars = 0;
    d->finished = (d->full_len == 0u);
    d->pause_frames = 0;
}

static void open_dialogue(
    HearthState *st, const char *speaker, uint8_t voice, const char *text,
    uint8_t choice_count, const HearthChoice *choices
) {
    HearthDialogue *d = &st->dialogue;
    uint8_t i;
    uint8_t pid;
    /* Evaluate into a local before LHS struct store: avoids 816-tcc saveregging stack-offset bug! */
    pid = infer_portrait_id(st, speaker);
    d->active = true;
    d->speaker = speaker;
    d->voice_sfx = voice;
    d->portrait_id = pid;
    d->choice_count = choice_count;
    d->selected_choice = 0;
    for (i = 0; i < choice_count && i < HEARTH_MAX_CHOICES; i++) {
        d->choices[i] = choices[i];
    }
    load_dialogue_page(st, text);
}

static void confirm_dialogue_choice(HearthState *st) {
    uint8_t act = st->dialogue.choices[st->dialogue.selected_choice].action_id;
    st->dialogue.active = false;
    push_sfx(st, SFX_CONFIRM);
    if (act == ACT_TAKE_COURAGE && st->flag_has_heart_vessel)       hearth_start_cutscene(st, CUTSCENE_TAKE_COURAGE);
    else if (act == ACT_GIVE_COURAGE && st->flag_has_heart_vessel)  hearth_start_cutscene(st, CUTSCENE_GIVE_COURAGE);
    else if (act == ACT_REPLAY_INTRO)  hearth_start_cutscene(st, CUTSCENE_INTRO_DEMO);
    else if (act == ACT_JUMP_BOSS)     hearth_start_battle(st, ENCOUNTER_SHRINE_BOSS, BIOME_SHRINE, -1);
    else if (act == ACT_OPEN_SHOP_0)   hearth_open_shop(st, 0);
    else if (act == ACT_OPEN_SHOP_1)   hearth_open_shop(st, 1);
    else if (act == ACT_OPEN_SHOP_2)   hearth_open_shop(st, 2);
    else if (act == ACT_OPEN_SHOP_3)   hearth_open_shop(st, 3);
    else if (act == ACT_OPEN_SHOP_4)   hearth_open_shop(st, 4);
    else if (act == ACT_MEND_CAPTAIN && st->flag_has_heart_vessel)  hearth_start_cutscene(st, CUTSCENE_MEND_CAPTAIN);
    else if (act == ACT_START_FISHING) hearth_start_fishing(st);
    else if (act == ACT_REST_BED) {
        if (st->ch1_step == 5u) {
            hearth_start_story_cg(st, 2u);
        } else {
            st->nap_timer = 131u;
            st->warp_fade = 0u;
        }
    }
    else if (act == ACT_REPLAY_CG_STATION)    hearth_start_story_cg(st, 5u);
    else if (act == ACT_REPLAY_CG_GRAVEYARD)  hearth_start_story_cg(st, 6u);
    else if (act == ACT_REPLAY_CG_SILVERFALL) hearth_start_story_cg(st, 7u);
    else if (act == ACT_REPLAY_CG_SWAMP)      hearth_start_story_cg(st, 8u);
    else if (act == ACT_OPEN_SAVE_MENU)       hearth_open_save_menu(st, false, (uint8_t)MODE_EXPLORE);
}

static void step_dialogue(HearthState *st, uint16_t just_pressed) {
    HearthDialogue *d = &st->dialogue;
    char ch;
    if (!d->active) return;
    if (!d->finished) {
        if (just_pressed & (PAD_A | PAD_B)) {
            d->visible_chars = d->full_len;
            d->finished = true;
            return;
        }
        if (d->pause_frames > 0) { d->pause_frames--; return; }
        {
            uint8_t step_n = st->opt_fast_text ? 3u : 1u;
            uint8_t si;
            for (si = 0u; si < step_n && d->visible_chars < d->full_len; si++) {
                d->visible_chars++;
                ch = d->full_text[d->visible_chars - 1];
                if (ch == ',') { d->pause_frames = st->opt_fast_text ? 2u : 4u; break; }
                else if (ch == '.' || ch == '!' || ch == '?') { d->pause_frames = st->opt_fast_text ? 3u : 8u; break; }
                else if (si == 0u && (d->visible_chars % 3u) == 0u && ch != ' ') push_sfx(st, d->voice_sfx);
            }
        }
        if (d->visible_chars >= d->full_len) d->finished = true;
    } else if (d->next_text != NULL) {
        if (just_pressed & (PAD_A | PAD_B)) {
            push_sfx(st, SFX_CONFIRM);
            load_dialogue_page(st, d->next_text);
        }
    } else {
        if (d->choice_count > 0) {
            if (just_pressed & (PAD_UP | PAD_LEFT)) {
                d->selected_choice = (uint8_t)((d->selected_choice + d->choice_count - 1) % d->choice_count);
                push_sfx(st, SFX_CURSOR);
            } else if (just_pressed & (PAD_DOWN | PAD_RIGHT)) {
                d->selected_choice = (uint8_t)((d->selected_choice + 1) % d->choice_count);
                push_sfx(st, SFX_CURSOR);
            } else if (just_pressed & PAD_A) {
                confirm_dialogue_choice(st);
            } else if (just_pressed & PAD_B) {
                d->active = false;
                push_sfx(st, SFX_CANCEL);
            }
        } else if (just_pressed & (PAD_A | PAD_B)) {
            d->active = false;
            push_sfx(st, SFX_CONFIRM);
        }
    }
}

static void get_actor_px(const HearthState *st, int16_t actor_id, int16_t *ox, int16_t *oy) {
    int idx;
    if (actor_id == ACTOR_HERO) { *ox = FROM_FP(st->hero_fx); *oy = FROM_FP(st->hero_fy); return; }
    if (actor_id == ACTOR_PIP)  { *ox = FROM_FP(st->pip_fx);  *oy = FROM_FP(st->pip_fy);  return; }
    idx = actor_id - ACTOR_NPC0;
    if (idx >= 0 && idx < HEARTH_MAX_NPCS) {
        *ox = FROM_FP(st->npcs[idx].fx);
        *oy = FROM_FP(st->npcs[idx].fy);
        return;
    }
    *ox = FROM_FP(st->hero_fx); *oy = FROM_FP(st->hero_fy);
}

static void apply_cutscene_flag(HearthState *st, int16_t flag_id) {
    if (flag_id == FLAG_HAS_COURAGE) {
        st->flag_has_courage = true;
        st->npcs[1].aura = AURA_MENDED;
    } else if (flag_id == FLAG_GUARD_MENDED) {
        st->flag_guard_mended = true;
        st->flag_has_courage = false;
        st->potions++;
        st->guilders = (uint16_t)(st->guilders + 25u);
        st->npcs[2].aura = AURA_MENDED;
        spawn_ftext(st, FROM_FP(st->npcs[2].fx), (int16_t)(FROM_FP(st->npcs[2].fy) - 24), "Heart Mended!", 3, 11, true);
    } else if (flag_id == FLAG_ELDER_SEEN) {
        st->flag_elder_seen = true;
    } else if (flag_id == FLAG_FLASHBACK_DONE) {
        st->story_stage = STORY_AGE10_ALDERBROOK;
        st->flashback_triggered = true;
    } else if (flag_id == FLAG_WAND_RECEIVED) {
        st->flag_has_wand = true;
        st->pip_visible = true;
        if (st->story_stage < STORY_EVERTALE_AWAKENED) st->story_stage = STORY_EVERTALE_AWAKENED;
    } else if (flag_id == FLAG_SEWER_KEY) {
        st->flag_sewer_key = true;
        if (st->story_stage < STORY_SEWER_KEY) st->story_stage = STORY_SEWER_KEY;
    } else if (flag_id == FLAG_CAPTAIN_MENDED) {
        st->flag_captain_mended = true;
        st->flag_has_courage = false;
        st->npcs[1].aura = AURA_MENDED;
        st->guilders = (uint16_t)(st->guilders + 40u);
    } else if (flag_id == FLAG_MUCKMAW_DEFEATED) {
        st->flag_muckmaw_defeated = true;
        if (st->story_stage < STORY_MUCKMAW_DEFEATED) st->story_stage = STORY_MUCKMAW_DEFEATED;
    } else if (flag_id == FLAG_IRONFANG_DEFEATED) {
        st->flag_ironfang_defeated = true;
        st->story_stage = STORY_IRONFANG_DEFEATED;
    } else if (flag_id == FLAG_CH1_MARA_GREETED) {
        if (st->ch1_step < 1u) st->ch1_step = 1u;
    } else if (flag_id == FLAG_CH1_MAPLE_LOAF) {
        st->ch1_errands_mask |= 1u;
        st->guilders = (uint16_t)(st->guilders + 15u);
        if ((st->ch1_errands_mask & 3u) == 3u) {
            if (st->ch1_step < 2u) st->ch1_step = 2u;
        }
    } else if (flag_id == FLAG_CH1_BARNABY_THERMOS) {
        st->ch1_errands_mask |= 2u;
        if ((st->ch1_errands_mask & 3u) == 3u) {
            if (st->ch1_step < 2u) st->ch1_step = 2u;
        }
    } else if (flag_id == FLAG_CH1_JASPER_MET) {
        st->ch1_errands_mask |= 4u;
    } else if (flag_id == FLAG_CH1_DUSK_TEA) {
        if (st->ch1_step < 5u) st->ch1_step = 5u;
    } else if (flag_id == FLAG_CH2_TESSA_CLUE) {
        if (st->ch2_step < 1u) st->ch2_step = 1u;
    } else if (flag_id == FLAG_CH2_CORIN_HINTS) {
        if (st->ch2_step < 2u) st->ch2_step = 2u;
    } else if (flag_id == FLAG_CH2_MIDO_REUNION) {
        if (st->ch2_step < 3u) st->ch2_step = 3u;
        st->pip_visible = true;
    } else if (flag_id == FLAG_CH2_FIRST_FAMILIAR) {
        if (st->ch2_step < 4u) st->ch2_step = 4u;
        st->flag_has_familiar = true;
        st->flag_has_wand = true;
        st->pip_visible = true;
        if (st->zone_id == ZONE_EVERTALE_WORLD || st->zone_id == ZONE_HAMLET) {
            hearth_respawn_enemies(st);
        }
    } else if (flag_id == FLAG_CH2_ORIN_QUEST) {
        if (st->ch2_step < 5u) st->ch2_step = 5u;
    } else if (flag_id == FLAG_CH2_RAFT_BUILT) {
        if (st->ch2_step < 6u) st->ch2_step = 6u;
        st->vehicle_unlocked_mask |= (uint8_t)VEH_MASK_RAFT;
        spawn_ftext(st, FP_PX(st->hero_fx), (int16_t)(FP_PX(st->hero_fy) - 24), "Cedar Raft!", 3, 11, true);
    } else if (flag_id == FLAG_CH2_CORAL_MET) {
        if (st->ch2_step < 7u) st->ch2_step = 7u;
        st->guilders = (uint16_t)(st->guilders + 25u);
    } else if (flag_id == FLAG_CH2_BABANA_CLUE) {
        if (st->ch2_step < 7u) st->ch2_step = 7u;
        st->babanas++;
    }
}

static void step_cutscene(HearthState *st, uint16_t just_pressed) {
    if (st->heart_orb.active) {
        st->heart_orb.frame++;
        if (st->heart_orb.frame >= st->heart_orb.duration) {
            st->heart_orb.active = false;
            spawn_burst(st, 3, st->heart_orb.end_x, (int16_t)(st->heart_orb.end_y - 8), 14, 3, 11, false);
            st->flash_level = 6;
        }
    }
    if (st->dialogue.active) {
        step_dialogue(st, just_pressed);
        /* Immediately chain consecutive OP_SAY lines on the same tick so dialogue never blinks out for 1 frame! */
        if (st->dialogue.active) return;
    }
    if (st->cs_wait_frames > 0) { st->cs_wait_frames--; return; }
    if (!st->cs_script) { st->mode = MODE_EXPLORE; return; }

    for (;;) {
        const HearthCutsceneOp *op = &st->cs_script[st->cs_ip++];
        switch (op->op) {
            case OP_WAIT:
                st->cs_wait_frames = (uint16_t)op->a0;
                return;
            case OP_PAN_CAM: {
                uint16_t w, h;
                uint8_t lim;
                int16_t mx, my;
                int16_t mw = (int16_t)(st->map_w ? st->map_w : (uint8_t)HEARTH_MAP_W);
                int16_t mh = (int16_t)(st->map_h ? st->map_h : (uint8_t)HEARTH_MAP_H);
                get_ppu_dims(st, &w, &h, &lim);
                mx = (int16_t)(mw * 16 - (int)w);
                my = (int16_t)(mh * 16 - (int)h);
                st->cam_override = true;
                st->cam_start_fx = st->cam_fx;
                st->cam_start_fy = st->cam_fy;
                st->cam_target_fx = TO_FP(iclamp16((int16_t)(op->a0 * 16 - (int16_t)(w >> 1)), 0, mx));
                st->cam_target_fy = TO_FP(iclamp16((int16_t)(op->a1 * 16 - (int16_t)(h >> 1)), 0, my));
                st->cam_pan_frame = 0;
                st->cam_pan_dur = op->a2 ? op->a2 : 24;
                st->cs_wait_frames = st->cam_pan_dur;
                return;
            }
            case OP_CAM_FOLLOW: {
                uint16_t w, h;
                uint8_t lim;
                int16_t mx, my;
                int16_t mw = (int16_t)(st->map_w ? st->map_w : (uint8_t)HEARTH_MAP_W);
                int16_t mh = (int16_t)(st->map_h ? st->map_h : (uint8_t)HEARTH_MAP_H);
                get_ppu_dims(st, &w, &h, &lim);
                mx = (int16_t)(mw * 16 - (int)w);
                my = (int16_t)(mh * 16 - (int)h);
                st->cam_override = true;
                st->cam_start_fx = st->cam_fx;
                st->cam_start_fy = st->cam_fy;
                st->cam_target_fx = TO_FP(iclamp16((int16_t)(FROM_FP(st->hero_fx) - (int16_t)(w >> 1)), 0, mx));
                st->cam_target_fy = TO_FP(iclamp16((int16_t)(FROM_FP(st->hero_fy) - (int16_t)(h >> 1)), 0, my));
                st->cam_pan_frame = 0;
                st->cam_pan_dur = (op->a0 > 0) ? (uint8_t)op->a0 : 24;
                st->cs_wait_frames = st->cam_pan_dur;
                return;
            }
            case OP_FACE_ACTOR:
                if (op->a0 == ACTOR_HERO) st->hero_dir = (uint8_t)op->a1;
                else if (op->a0 == ACTOR_PIP) st->pip_dir = (uint8_t)op->a1;
                else if (op->a0 >= ACTOR_NPC0 && op->a0 < ACTOR_NPC0 + HEARTH_MAX_NPCS) {
                    st->npcs[op->a0 - ACTOR_NPC0].dir = (uint8_t)op->a1;
                }
                break;
            case OP_EMOTE:
                if (op->a0 == ACTOR_HERO) { st->hero_emote = (uint8_t)op->a1; st->hero_emote_frames = op->a2; }
                else if (op->a0 == ACTOR_PIP) { st->pip_emote = (uint8_t)op->a1; st->pip_emote_frames = op->a2; }
                else if (op->a0 >= ACTOR_NPC0 && op->a0 < ACTOR_NPC0 + HEARTH_MAX_NPCS) {
                    st->npcs[op->a0 - ACTOR_NPC0].emote = (uint8_t)op->a1;
                    st->npcs[op->a0 - ACTOR_NPC0].emote_frames = op->a2;
                }
                st->cs_wait_frames = 16;
                return;
            case OP_SFX:
                push_sfx(st, (uint8_t)op->a0);
                break;
            case OP_SHAKE:
                add_shake(st, (uint8_t)op->a0, (uint8_t)op->a1);
                break;
            case OP_HEART_ORB: {
                int16_t sx, sy, ex, ey;
                get_actor_px(st, op->a0, &sx, &sy);
                get_actor_px(st, op->a1, &ex, &ey);
                st->heart_orb.active = true;
                st->heart_orb.start_x = sx;
                st->heart_orb.start_y = (int16_t)(sy - 12);
                st->heart_orb.end_x = ex;
                st->heart_orb.end_y = (int16_t)(ey - 12);
                st->heart_orb.frame = 0;
                st->heart_orb.duration = op->a2 ? op->a2 : 40;
                st->cs_wait_frames = st->heart_orb.duration;
                return;
            }
            case OP_SET_FLAG:
                apply_cutscene_flag(st, op->a0);
                break;
            case OP_SET_PAL:
                st->terrain_pal_id = (uint8_t)op->a0;
                st->bgm_id = (uint8_t)op->a1;
                break;
            case OP_WARP_ZONE:
                hearth_enter_zone(st, (uint8_t)op->a0, (uint8_t)op->a1, op->a2);
                st->warp_fade = 15u;
                break;
            case OP_SHOW_ACTOR:
                if (op->a0 >= 0 && op->a0 < HEARTH_MAX_NPCS) {
                    if (op->a1 < 0) {
                        st->npcs[op->a0].active = false;
                    } else {
                        st->npcs[op->a0].active = true;
                        if ((uint8_t)(op->a0 + 1) > st->active_npc_slots) {
                            st->active_npc_slots = (uint8_t)(op->a0 + 1);
                        }
                        st->npcs[op->a0].fx = TO_FP(op->a1 * 16 + 8);
                        st->npcs[op->a0].fy = TO_FP((int16_t)op->a2 * 16 + 8);
                    }
                }
                break;
            case OP_SAY:
                open_dialogue(st, op->speaker ? op->speaker : "Pip", (uint8_t)op->a0, op->text ? op->text : "", 0, NULL);
                return;
            case OP_END:
            default:
                st->cam_override = false;
                st->mode = MODE_EXPLORE;
                return;
        }
    }
}

/* ============================================================================
 * ROAMING ENEMIES, PORTAL WARPS & MULTI-ZONE INTERACTABLES
 * ============================================================================ */
static void retarget_enemy_patrol(HearthState *st, HearthFieldEnemy *e) {
    int16_t hdx, hdy, pick;
    e->patrol_timer = (uint8_t)hearth_prng_range(&st->prng, 50, 105);
    hdx = world_dx(st, FP_PX(e->home_fx), FP_PX(e->fx));
    hdy = world_dy(st, FP_PX(e->home_fy), FP_PX(e->fy));
    if (hdx < -32 || hdx > 32 || hdy < -32 || hdy > 32) {
        e->vx = (hdx > 0) ? 85 : -85;
        e->vy = (hdy > 0) ? 85 : -85;
    } else {
        pick = hearth_prng_range(&st->prng, 0, 4);
        e->vx = (pick == 1) ? 80 : ((pick == 2) ? -80 : 0);
        e->vy = (pick == 3) ? 80 : ((pick == 4) ? -80 : 0);
    }
}

static void step_enemy_patrol(HearthState *st, HearthFieldEnemy *e) {
    fp16_t nfx, nfy;
    int16_t ox, oy, px, py;
    uint16_t c;

    e->alerted = false;
    if (e->is_boss) return;

    if (e->patrol_timer > 0) {
        e->patrol_timer--;
    } else {
        retarget_enemy_patrol(st, e);
    }
    if (e->vx == 0 && e->vy == 0) return;

    ox = FP_PX(e->fx);
    oy = FP_PX(e->fy);
    nfx = e->fx + e->vx;
    nfy = e->fy + e->vy;
    if (HS.is_world_map) {
        nfx = WRAP_GLOBE_FP_X(nfx);
        nfy = FAST_WRAP_GLOBE_FP_Y(nfy);
    }
    px = FP_PX(nfx);
    py = FP_PX(nfy);
    /* Fast path: stayed in the exact same 16x16 walkable tile -> skip globe/map lookup! */
    if ((px >> 4) == (ox >> 4) && (py >> 4) == (oy >> 4)) {
        e->fx = nfx;
        e->fy = nfy;
        return;
    }
    c = (uint16_t)get_col_at_px(st, px, py);
    if (e->is_aquatic ? (c == COL_WATER || c == COL_SHALLOW)
                      : (c == COL_WALKABLE || c == COL_TALL_GRASS)) {
        e->fx = nfx;
        e->fy = nfy;
    } else {
        e->vx = 0;
        e->vy = 0;
    }
}

static bool step_enemy_chase(HearthState *st, HearthFieldEnemy *e, int idx, int16_t dx, int16_t dy, int16_t ex, int16_t ey) {
    int16_t spd, adx, ady, doct;
    fp16_t nvx, nvy, nfx, nfy;
    uint16_t cx, cy;

    if (!e->alerted) {
        e->alerted = true;
        e->alert_frames = 28;
        push_sfx(st, SFX_ENEMY_ALERT);
    }
    spd = e->is_boss ? 140 : 200;
    if (dx > 2 || dx < -2) {
        if (dy > 2 || dy < -2) {
            int16_t dspd = (int16_t)((spd >> 1) + (spd >> 3) + (spd >> 4) + (spd >> 6) + (spd >> 8));
            nvx = (dx > 0) ? dspd : -dspd;
            nvy = (dy > 0) ? dspd : -dspd;
        } else {
            nvx = (dx > 0) ? spd : -spd;
            nvy = 0;
        }
    } else {
        nvx = 0;
        nvy = (dy > 2) ? spd : ((dy < -2) ? -spd : 0);
    }
    nfx = e->fx + nvx;
    nfy = e->fy + nvy;
    if (HS.is_world_map) {
        nfx = WRAP_GLOBE_FP_X(nfx);
        nfy = FAST_WRAP_GLOBE_FP_Y(nfy);
    }
    cx = (uint16_t)get_col_at_px(st, FP_PX(nfx), ey);
    cy = (uint16_t)get_col_at_px(st, ex, FP_PX(nfy));
    if (e->is_aquatic) {
        if (cx == COL_WATER || cx == COL_SHALLOW) e->fx = nfx;
        if (cy == COL_WATER || cy == COL_SHALLOW) e->fy = nfy;
    } else {
        if (cx == COL_WALKABLE || cx == COL_TALL_GRASS) e->fx = nfx;
        if (cy == COL_WALKABLE || cy == COL_TALL_GRASS) e->fy = nfy;
    }
    adx = (dx < 0) ? (int16_t)(-dx) : dx;
    ady = (dy < 0) ? (int16_t)(-dy) : dy;
    e->dir = (uint8_t)((adx > ady)
        ? ((dx < 0) ? DIR_LEFT : DIR_RIGHT)
        : ((dy < 0) ? DIR_UP : DIR_DOWN));

    doct = (adx > ady) ? (int16_t)(adx + (ady >> 1)) : (int16_t)(ady + (adx >> 1));
    if (doct < 16) {
        uint8_t resolved_biome = e->is_aquatic ? (uint8_t)BIOME_SEA
                               : (e->is_boss ? e->biome : (uint8_t)BIOME_AUTO);
        hearth_start_battle(st, e->preset, resolved_biome, (int8_t)idx);
        return true;
    }
    return false;
}

static void step_field_enemies(HearthState *st, bool can_engage) {
    int16_t hx, hy, i, ecnt;
    HearthFieldEnemy *e;
    uint16_t can_land_aggro, can_sea_aggro;
    bool globe;
#if defined(HEARTH_TARGET_SNES)
    uint16_t fc_odd;
    bool stagger_globe;
#endif
    if (HS.active_enemy_slots == 0u) return;
    hx = FP_PX(HS.hero_fx);
    hy = FP_PX(HS.hero_fy);
    ecnt = (int16_t)HS.active_enemy_slots;
    e = HS.field_enemies;
    can_land_aggro = (can_engage && HS.hero_safe_frames == 0 && HS.active_vehicle == VEH_FOOT) ? 1u : 0u;
    can_sea_aggro  = (can_engage && HS.hero_safe_frames == 0 &&
                      (HS.active_vehicle == VEH_RAFT || HS.active_vehicle == VEH_SHIP)) ? 1u : 0u;
    globe = HS.is_world_map;
#if defined(HEARTH_TARGET_SNES)
    fc_odd = (uint16_t)HS.frame_count & 1u;
    stagger_globe = (globe && HS.active_enemy_slots > 6u);
#endif

    for (i = 0; i < ecnt; i++, e++) {
        int16_t ex, ey, dx, dy, adx, ady, sight, doct;
        uint16_t check_aggro;

        if (!e->alive) continue;
        e->anim_frame++;
        if (e->alert_frames > 0) e->alert_frames--;
#if defined(HEARTH_TARGET_SNES)
        /* On SNES 3.58MHz 65816, stagger non-alerted globe patrol AI across odd/even frames (half CPU cost!) */
        if (stagger_globe && !e->alerted && (((uint16_t)i & 1u) != fc_odd)) continue;
#endif

        ex = FP_PX(e->fx);
        dx = globe ? WRAP_DELTA_X((int16_t)(hx - ex)) : (int16_t)(hx - ex);
#if defined(HEARTH_TARGET_SNES)
        if (dx < -160 || dx > 160) {
            e->alerted = false;
            continue;
        }
        ey = FP_PX(e->fy);
        dy = globe ? wrap_delta_y((int16_t)(hy - ey)) : (int16_t)(hy - ey);
        /* Skip patrol/collision AI for off-screen enemies (>32px past SNES 256x224 edge) */
        if (dy < -144 || dy > 144) {
            e->alerted = false;
            continue;
        }
#else
        if (dx < -208 || dx > 208) {
            e->alerted = false;
            continue;
        }
        ey = FP_PX(e->fy);
        dy = globe ? wrap_delta_y((int16_t)(hy - ey)) : (int16_t)(hy - ey);
        /* Skip patrol/collision AI for far off-screen enemies */
        if (dy < -184 || dy > 184) {
            e->alerted = false;
            continue;
        }
#endif
        check_aggro = e->is_aquatic ? can_sea_aggro : can_land_aggro;
        if (check_aggro) {
            sight = e->is_boss ? 52 : (e->is_aquatic ? 74 : 66);
            if (dx > -sight && dx < sight && dy > -sight && dy < sight) {
                adx = (dx < 0) ? (int16_t)(-dx) : dx;
                ady = (dy < 0) ? (int16_t)(-dy) : dy;
                doct = (adx > ady) ? (int16_t)(adx + (ady >> 1)) : (int16_t)(ady + (adx >> 1));
                if (doct < (e->is_boss ? 56 : (e->is_aquatic ? 78 : 71))) {
                    if (step_enemy_chase(st, e, (int)i, dx, dy, ex, ey)) {
                        return;
                    }
                    continue;
                }
            }
        }
        if (!e->is_boss) {
            step_enemy_patrol(st, e);
        } else {
            e->alerted = false;
        }
    }
}

static bool near_point_px(int16_t hx, int16_t hy, int16_t tx, int16_t ty, int16_t rad) {
    int16_t dx = (int16_t)(hx - tx);
    int16_t dy = (int16_t)(hy - ty);
    int16_t adx, ady, doct;
    if (dx <= -rad || dx >= rad || dy <= -rad || dy >= rad) return false;
    adx = (dx < 0) ? (int16_t)(-dx) : dx;
    ady = (dy < 0) ? (int16_t)(-dy) : dy;
    doct = (adx > ady) ? (int16_t)(adx + (ady >> 1)) : (int16_t)(ady + (adx >> 1));
    return (doct < (int16_t)(rad + 2));
}

static bool near_world_point_px(const HearthState *st, int16_t hx, int16_t hy, int16_t tx, int16_t ty, int16_t rad) {
    int16_t dx = world_dx(st, hx, tx);
    int16_t dy = world_dy(st, hy, ty);
    int16_t adx, ady, doct;
    if (dx <= -rad || dx >= rad || dy <= -rad || dy >= rad) return false;
    adx = (dx < 0) ? (int16_t)(-dx) : dx;
    ady = (dy < 0) ? (int16_t)(-dy) : dy;
    doct = (adx > ady) ? (int16_t)(adx + (ady >> 1)) : (int16_t)(ady + (adx >> 1));
    return (doct < (int16_t)(rad + 2));
}

static int find_ch1_prop_interactable(const HearthState *st, int16_t hx, int16_t hy, int16_t *ox, int16_t *oy, const char **olabel) {
    static const uint8_t s_tx[3] = { 12u, 26u, 33u };
    static const uint8_t s_ty[3] = { 17u, 15u,  9u };
    static const uint8_t p_tx[3] = {  8u, 15u, 34u };
    static const uint8_t p_ty[3] = { 15u, 16u, 15u };
    int16_t nx, ny, i;
    ST_UNUSED(st);

    if (HS.zone_id == ZONE_ROWAN_HOME) {
        nx = (int16_t)(14 * 16 + 8);
        ny = (int16_t)(15 * 16 + 12);
        if (near_point_px(hx, hy, nx, ny, 24)) {
            *ox = nx; *oy = (int16_t)(ny - 18); *olabel = (HS.ch1_step == 5u) ? "Sleep" : "Rowan's Bed";
            return 15;
        }
    } else if (HS.zone_id == ZONE_ROWAN_UPSTAIRS) {
        nx = (int16_t)(26 * 16 + 8);
        ny = (int16_t)(10 * 16 + 8);
        if (near_point_px(hx, hy, nx, ny, 24)) {
            *ox = nx; *oy = (int16_t)(ny - 18); *olabel = "Cedar Chest";
            return 14;
        }
        nx = (int16_t)(15 * 16 + 8);
        ny = (int16_t)(11 * 16 + 14);
        if (near_point_px(hx, hy, nx, ny, 26)) {
            *ox = nx; *oy = (int16_t)(ny - 20);
            *olabel = is_mara_asleep_upstairs(st) ? "Grandma Mara" : "Mara's Bed";
            return 36;
        }
    } else if (HS.zone_id == ZONE_WHISPERING_WOODS) {
        for (i = 0; i < 3; i++) {
            nx = (int16_t)((int16_t)s_tx[i] * 16 + 8);
            ny = (int16_t)((int16_t)s_ty[i] * 16 + 8);
            if (near_point_px(hx, hy, nx, ny, 24)) {
                *ox = nx; *oy = (int16_t)(ny - 20);
                *olabel = ((HS.woods_shrines_mask & (uint8_t)(1u << i)) != 0u) ? "Lit Lantern" : "Light Lantern";
                return 16 + (int)i;
            }
        }
    } else if (HS.zone_id == ZONE_HOLLOW_GLADE) {
        nx = (int16_t)(21 * 16 + 8);
        ny = (int16_t)(12 * 16 + 8);
        if (near_point_px(hx, hy, nx, ny, 26)) {
            *ox = nx; *oy = (int16_t)(ny - 22);
            *olabel = (HS.story_stage >= STORY_EVERTALE_AWAKENED) ? "Enter Evertale" : "Hollow Oak";
            return 19;
        }
    } else if (HS.zone_id == ZONE_BRAMBLE_EDGE) {
        nx = (int16_t)(31 * 16 + 8);
        ny = (int16_t)(14 * 16 + 8);
        if (near_point_px(hx, hy, nx, ny, 26)) {
            *ox = nx; *oy = (int16_t)(ny - 22);
            *olabel = HS.flag_has_familiar ? "Familiar Shrine" : "Touch Shrine";
            return 19;
        }
    } else if (HS.zone_id == ZONE_TIMBER_PIER && (HS.vehicle_unlocked_mask & VEH_MASK_RAFT) == 0u) {
        for (i = 0; i < 3; i++) {
            if ((HS.planks_found_mask & (uint8_t)(1u << i)) != 0u) continue;
            nx = (int16_t)((int16_t)p_tx[i] * 16 + 8);
            ny = (int16_t)((int16_t)p_ty[i] * 16 + 8);
            if (near_point_px(hx, hy, nx, ny, 24)) {
                *ox = nx; *oy = (int16_t)(ny - 18); *olabel = "Cedar Plank";
                return 30 + (int)i;
            }
        }
    } else if (HS.zone_id == ZONE_ALDERBROOK && HS.side_quests[0] == 1u) {
        nx = (int16_t)(10 * 16 + 8);
        ny = (int16_t)(23 * 16 + 8);
        if (near_point_px(hx, hy, nx, ny, 24)) {
            *ox = nx; *oy = (int16_t)(ny - 18); *olabel = "Brass Whistle";
            return 33;
        }
    } else if (HS.zone_id == ZONE_WHISKERBURGH && HS.side_quests[3] == 1u) {
        nx = (int16_t)(35 * 16 + 8);
        ny = (int16_t)(11 * 16 + 8);
        if (near_point_px(hx, hy, nx, ny, 24)) {
            *ox = nx; *oy = (int16_t)(ny - 18); *olabel = "Moon-Brie Wheel";
            return 34;
        }
    } else if (HS.zone_id == ZONE_BABANA_OASIS && HS.side_quests[4] == 1u) {
        nx = (int16_t)(33 * 16 + 8);
        ny = (int16_t)(18 * 16 + 8);
        if (near_point_px(hx, hy, nx, ny, 24)) {
            *ox = nx; *oy = (int16_t)(ny - 18); *olabel = "Golden Babana";
            return 35;
        }
    } else if (HS.zone_id == ZONE_MISTY_SWAMP && HS.side_quests[5] == 1u) {
        static const uint8_t r_tx[3] = { 9u, 19u, 36u };
        static const uint8_t r_ty[3] = { 8u, 22u, 21u };
        for (i = 0; i < 3; i++) {
            if ((HS.swamp_herbs_mask & (uint8_t)(1u << i)) != 0u) continue;
            nx = (int16_t)((int16_t)r_tx[i] * 16 + 8);
            ny = (int16_t)((int16_t)r_ty[i] * 16 + 8);
            if (near_point_px(hx, hy, nx, ny, 24)) {
                *ox = nx; *oy = (int16_t)(ny - 18); *olabel = "Moon-Reed";
                return 37 + (int)i;
            }
        }
    }
    return -1;
}

static int find_interactable(const HearthState *st, int16_t *ox, int16_t *oy, const char **olabel) {
    int16_t hx = FP_PX(HS.hero_fx);
    int16_t hy = FP_PX(HS.hero_fy);
    int16_t px = hx, py = hy, nx, ny;
    int16_t i;
    int ch1_hit;
    ST_UNUSED(st);

    if (HS.is_world_map) {
        const HearthGlobeLandmark *lm = HEARTH_GLOBE_LANDMARKS;
        uint8_t cur_reg = HS.world_region_id;
        for (i = 0; i < HEARTH_GLOBE_LANDMARK_COUNT; i++, lm++) {
            int16_t ddx;
            if (lm->region_id != cur_reg) continue;
            nx = (int16_t)(((int16_t)lm->tx << 4) + 8);
            ddx = WRAP_DELTA_X((int16_t)(hx - nx));
            if (ddx <= -24 || ddx >= 24) continue;
            ny = (int16_t)(((int16_t)lm->ty << 4) + 8);
            if (near_world_point_px(st, hx, hy, nx, ny, 24)) {
                *ox = nx; *oy = (int16_t)(ny - 20); *olabel = lm->name;
                return 40 + (int)i;
            }
        }
        return -1;
    }

    if (HS.hero_dir == DIR_UP) py -= 15;
    else if (HS.hero_dir == DIR_DOWN) py += 15;
    else if (HS.hero_dir == DIR_LEFT) px -= 15;
    else px += 15;

    {
        const HearthNpc *np = HS.npcs;
        int16_t ncnt = (int16_t)HS.active_npc_slots;
        for (i = 0; i < ncnt; i++, np++) {
            int16_t dxh, dyh;
            if (!np->active) continue;
            nx = FP_PX(np->fx);
            dxh = (int16_t)(hx - nx);
            if (dxh <= -38 || dxh >= 38) continue;
            ny = FP_PX(np->fy);
            dyh = (int16_t)(hy - ny);
            if (dyh <= -38 || dyh >= 38) continue;
            if (near_point_px(hx, hy, nx, ny, 22) || near_point_px(px, py, nx, ny, 19)) {
                *ox = nx; *oy = (int16_t)(ny - 24); *olabel = np->name;
                return (int)i;
            }
        }
    }
    ch1_hit = find_ch1_prop_interactable(st, hx, hy, ox, oy, olabel);
    if (ch1_hit >= 0) return ch1_hit;

    if (HS.has_waystone) {
        nx = (int16_t)((int16_t)HS.waystone_tx * 16 + 8);
        if (hx > (int16_t)(nx - 22) && hx < (int16_t)(nx + 22)) {
            ny = (int16_t)((int16_t)HS.waystone_ty * 16 + 8);
            if (near_point_px(hx, hy, nx, ny, 22)) {
                *ox = nx; *oy = (int16_t)(ny - 22); *olabel = "Waystone";
                return 10;
            }
        }
    }
    if (HS.chest.active && ((HS.chests_opened_mask & (uint16_t)(1u << HS.chest.chest_bit)) == 0u)) {
        nx = (int16_t)((int16_t)HS.chest.tx * 16 + 8);
        if (hx > (int16_t)(nx - 22) && hx < (int16_t)(nx + 22)) {
            ny = (int16_t)((int16_t)HS.chest.ty * 16 + 8);
            if (near_point_px(hx, hy, nx, ny, 22)) {
                *ox = nx; *oy = (int16_t)(ny - 18); *olabel = "Chest";
                return 11;
            }
        }
    }
    if (HS.has_sign) {
        nx = (int16_t)((int16_t)HS.sign_tx * 16 + 8);
        if (hx > (int16_t)(nx - 21) && hx < (int16_t)(nx + 21)) {
            ny = (int16_t)((int16_t)HS.sign_ty * 16 + 8);
            if (near_point_px(hx, hy, nx, ny, 21)) {
                *ox = nx; *oy = (int16_t)(ny - 18); *olabel = "Read Sign";
                return 12;
            }
        }
    }
    if (HS.fish_spot.active) {
        nx = (int16_t)((int16_t)HS.fish_spot.tx * 16 + 8);
        if (hx > (int16_t)(nx - 26) && hx < (int16_t)(nx + 26)) {
            ny = (int16_t)((int16_t)HS.fish_spot.ty * 16 + 8);
            if (near_point_px(hx, hy, nx, ny, 26)) {
                *ox = nx; *oy = (int16_t)(ny - 18); *olabel = "Fish Here";
                return 13;
            }
        }
    }
    {
        const HearthPortal *pt = HS.portals;
        int16_t pcnt = (int16_t)HS.active_portal_slots;
        for (i = 0; i < pcnt; i++, pt++) {
            int16_t x0, y0, x1, y1, cx, cy;
            uint8_t pw, ph;
            if (!pt->active) continue;
            pw = pt->tw ? pt->tw : 1u;
            x0 = (int16_t)((int16_t)pt->tx << 4);
            x1 = (int16_t)(x0 + ((int16_t)pw << 4) - 1);
            if (hx <= (int16_t)(x0 - 18) || hx >= (int16_t)(x1 + 18)) continue;
            ph = pt->th ? pt->th : 1u;
            y0 = (int16_t)((int16_t)pt->ty << 4);
            y1 = (int16_t)(y0 + ((int16_t)ph << 4) - 1);
            if (hy <= (int16_t)(y0 - 18) || hy >= (int16_t)(y1 + 18)) continue;
            cx = (hx < x0) ? x0 : ((hx > x1) ? x1 : hx);
            cy = (hy < y0) ? y0 : ((hy > y1) ? y1 : hy);
            if (near_point_px(hx, hy, cx, cy, 18)) {
                *ox = cx; *oy = (int16_t)(cy - 20); *olabel = pt->label;
                return 20 + (int)i;
            }
        }
    }
    return -1;
}

static void interact_chest(HearthState *st, int16_t ox, int16_t oy) {
    uint8_t rk = st->chest.reward_kind;
    st->chests_opened_mask |= (uint16_t)(1u << st->chest.chest_bit);
    if (st->chest.chest_bit == 0u) st->flag_chest_opened = true;
    push_sfx(st, SFX_CHEST_OPEN);
    spawn_burst(st, 3, ox, (int16_t)(oy + 10), 12, 3, 11, false);
    if (rk == 0u) {
        st->potions += 2;
        st->guilders = (uint16_t)(st->guilders + 25u);
        spawn_ftext(st, ox, oy, "+2 Tonics +25G", 3, 11, true);
        open_dialogue(st, "Treasure Chest", SFX_TEXT_HERO,
            "Found 2 Sun Tonics and 25 Guilders.", 0, NULL);
    } else if (rk == 1u) {
        st->star_drops += 2;
        st->guilders = (uint16_t)(st->guilders + 35u);
        spawn_ftext(st, ox, oy, "+2 Stars +35G", 3, 15, true);
        open_dialogue(st, "Treasure Chest", SFX_TEXT_HERO,
            "Found 2 Star Drops and 35 Guilders.", 0, NULL);
    } else if (rk == 2u) {
        st->snacks += 1;
        st->guilders = (uint16_t)(st->guilders + 50u);
        spawn_ftext(st, ox, oy, "+1 Snack +50G", 3, 11, true);
        open_dialogue(st, "Treasure Chest", SFX_TEXT_HERO,
            "Found a Courage Snack and 50 Guilders.", 0, NULL);
    } else {
        st->potions += 1;
        st->guilders = (uint16_t)(st->guilders + 90u);
        spawn_ftext(st, ox, oy, "+1 Tonic +90G", 3, 11, true);
        open_dialogue(st, "Treasure Chest", SFX_TEXT_HERO,
            "Found 90 Guilders and a Sun Tonic.", 0, NULL);
    }
}

static void interact_signpost(HearthState *st) {
    push_sfx(st, SFX_CONFIRM);
    if (st->zone_id == ZONE_ALDERBROOK) {
        open_dialogue(st, "Alderbrook Sign", SFX_TEXT_ELDER,
            "NORTH: Grand Terminal | WEST: Memorial Hill | EAST: Whispering Woods | SOUTH: Creek Pier.", 0, NULL);
    } else if (st->zone_id == ZONE_WHISPERING_WOODS) {
        open_dialogue(st, "Trail Marker", SFX_TEXT_ELDER,
            "NORTH: Hollow Glade | EAST: Silverfall Deepwood.", 0, NULL);
    } else if (st->zone_id == ZONE_ALDER_STATION) {
        open_dialogue(st, "Departure Board", SFX_TEXT_ELDER,
            "TRACK 1: Alpine Express (No. 7) - ON TIME | TRACK 2: Ridge Mail - DELAYED.", 0, NULL);
    } else if (st->zone_id == ZONE_ALDER_GRAVEYARD) {
        static const HearthChoice ceno_opts[2] = {
            { "Stay a Moment", ACT_REPLAY_CG_GRAVEYARD },
            { "Step Back",     ACT_CLOSE }
        };
        open_dialogue(st, "Cenotaph", SFX_TEXT_ELDER,
            "ELENA & THOMAS - Lost on the high pass, never forgotten.",
            2, ceno_opts);
    } else if (st->zone_id == ZONE_DEEP_WOODS) {
        open_dialogue(st, "Trail Post", SFX_TEXT_ELDER,
            "NORTH: Upper Bridges | EAST: Briarmire Swamp (Mind your footing).", 0, NULL);
    } else if (st->zone_id == ZONE_MISTY_SWAMP) {
        open_dialogue(st, "Crooked Sign", SFX_TEXT_ELDER,
            "Keep to the planks. No peddlers. - M.", 0, NULL);
    } else if (st->zone_id == ZONE_WITCH_HOUSE) {
        open_dialogue(st, "Open Ledger", SFX_TEXT_ELDER,
            "Three moon-reeds, cold well-water, pinch of salt. Boil until the smell clears the rafters.", 0, NULL);
    } else if (st->zone_id == ZONE_SUNHILL_MARKET) {
        open_dialogue(st, "Sunhill Sign", SFX_TEXT_ELDER,
            "WEST: Tessa's Bakery | UPPER TERRACE: Archive | NORTH: Castle Aurelia.", 0, NULL);
    } else if (st->zone_id == ZONE_CASTLE_GATE) {
        open_dialogue(st, "Gate Notice", SFX_TEXT_ELDER,
            "CASTLE AURELIA - Inner court closed without Royal Summons.", 0, NULL);
    } else if (st->zone_id == ZONE_BRAMBLE_EDGE) {
        open_dialogue(st, "Forest Post", SFX_TEXT_ELDER,
            "BRAMBLEWOOD CROSSING - Do not pass the east stones without a bonded familiar.", 0, NULL);
    } else if (st->zone_id == ZONE_SUNKEN_RUINS) {
        open_dialogue(st, "Weathered Stone", SFX_TEXT_ELDER,
            "Half the inscription has washed away. Only a compass rose remains.", 0, NULL);
    } else if (st->zone_id == ZONE_TIMBER_PIER) {
        open_dialogue(st, "Harbor Board", SFX_TEXT_ELDER,
            "ORIN'S YARD - Coastal shallows run southwest to Coral Cove and southeast to Babana.", 0, NULL);
    } else if (st->zone_id == ZONE_CORAL_COVE) {
        open_dialogue(st, "Cove Post", SFX_TEXT_ELDER,
            "CORAL COVE - Reef channel east to Babana; north to Heartland.", 0, NULL);
    } else if (st->zone_id == ZONE_BABANA_OASIS) {
        open_dialogue(st, "Oasis Stone", SFX_TEXT_ELDER,
            "BABANA OASIS - Water free to all travelers. Keep clear of the outer dunes after dark.", 0, NULL);
    } else if (st->zone_id == ZONE_WHISKERBURGH) {
        open_dialogue(st, "Market Sign", SFX_TEXT_ELDER,
            "NORTH: Old Drains | SOUTH: Canal Jetty | EAST: Barnaby's Stall.", 0, NULL);
    } else if (st->zone_id == ZONE_SEWERS) {
        open_dialogue(st, "Wall Marking", SFX_TEXT_ELDER,
            "WEST: Cistern | NORTH: Boarhold Sluice | SOUTH: Whiskerburgh.", 0, NULL);
    } else if (st->zone_id == ZONE_BOARHOLD) {
        open_dialogue(st, "Citadel Marker", SFX_TEXT_ELDER,
            "WEST: Provisions & Guard Post | EAST: Lord Ironfang's Hall.", 0, NULL);
    } else {
        open_dialogue(st, "Hamlet Sign", SFX_TEXT_ELDER,
            "WEST: Evertale Road | SOUTH: Creek Pier | EAST: Briar Shrine.", 0, NULL);
    }
}

static void interact_portal(HearthState *st, int pidx) {
    const HearthPortal *pt = &st->portals[pidx];
    if (st->zone_id == ZONE_WHISPERING_WOODS && pt->dst_zone == ZONE_HOLLOW_GLADE &&
        st->time_of_day == TOD_NIGHT && (st->woods_shrines_mask & 7u) != 7u) {
        push_sfx(st, SFX_CANCEL);
        open_dialogue(st, "Rowan", SFX_TEXT_HERO,
            "Can't see a yard ahead in this fog. I should light the three trail lanterns first.", 0, NULL);
        return;
    }
    if (pt->req_stage > 0u && st->story_stage < pt->req_stage) {
        push_sfx(st, SFX_CANCEL);
        if (pt->req_stage == STORY_SEWER_KEY) {
            open_dialogue(st, "Locked Grate", SFX_TEXT_PIP,
                "Bolted shut from the town side. Mayor Brie probably has the key.", 0, NULL);
        } else {
            open_dialogue(st, "Sealed Sluice", SFX_TEXT_PIP,
                "The sluice is jammed solid. Whatever's fouling the water upstream needs to be cleared first.", 0, NULL);
        }
        return;
    }
    request_zone_warp(st, pt->dst_zone, pt->dst_tx, pt->dst_ty);
}

static void interact_npc_hamlet(HearthState *st, int hit) {
    if (st->story_stage == STORY_AGE5_FLASHBACK && hit == 0) {
        st->flashback_triggered = true;
        hearth_start_cutscene(st, CUTSCENE_SHADOW_GRANDMA);
        return;
    }
    if (!st->flag_has_heart_vessel) {
        /* Early-game peaceful hamlet: zero Give/Take Heart prompts until Hearthglass Pendant */
        if (hit == 0) {
            open_dialogue(st, "Elder Wren", SFX_TEXT_ELDER,
                "A fox in a red scarf? Can't say I saw him, lad. Try Sunhill Market across the river - most strays end up near Tessa's ovens.", 0, NULL);
        } else if (hit == 1) {
            open_dialogue(st, "Clara", SFX_TEXT_PIP,
                "Nice bell. You're not from around here, are you? If you're asking after someone, try Sunhill Market to the east.", 0, NULL);
        } else {
            open_dialogue(st, "Guard Bram", SFX_TEXT_ELDER,
                "Quiet watch today. Stick to the road toward Sunhill if you don't know the country yet.", 0, NULL);
        }
        return;
    }
    if (hit == 0) {
        if (!st->flag_elder_seen) {
            hearth_start_cutscene(st, CUTSCENE_ELDER_TALK);
        } else {
            static const HearthChoice elder_opts[3] = {
                { "Survey the Hamlet",  ACT_REPLAY_INTRO },
                { "Challenge Shrine",   ACT_JUMP_BOSS },
                { "Leave",              ACT_CLOSE }
            };
            open_dialogue(st, "Elder Wren", SFX_TEXT_ELDER,
                "The wind's steadier today, though something still lingers east by the old shrine.",
                3, elder_opts);
        }
    } else if (hit == 1) {
        if (!st->flag_has_courage) {
            static const HearthChoice clara_opts[2] = {
                { "Take Courage", ACT_TAKE_COURAGE },
                { "Not Now",      ACT_CLOSE }
            };
            open_dialogue(st, "Clara", SFX_TEXT_PIP,
                "Bram's been sitting by that bridge half the morning, pale as chalk. Need some nerve to spare for him?",
                2, clara_opts);
        } else {
            open_dialogue(st, "Clara", SFX_TEXT_PIP,
                "You've still got my spare courage in that pendant. Don't let it go to waste.", 0, NULL);
        }
    } else if (hit == 2) {
        if (st->flag_guard_mended) {
            open_dialogue(st, "Guard Bram", SFX_TEXT_ELDER,
                "Much better. The east road to Whiskerburgh is clear as far as the shrine.", 0, NULL);
        } else if (st->flag_has_courage) {
            static const HearthChoice guard_opts[2] = {
                { "Give Courage", ACT_GIVE_COURAGE },
                { "Step Back",    ACT_CLOSE }
            };
            open_dialogue(st, "Guard Bram", SFX_TEXT_ELDER,
                "My legs just won't move since that mist rolled by... Wait. What's glowing in your hand?",
                2, guard_opts);
        } else {
            open_dialogue(st, "Guard Bram", SFX_TEXT_ELDER,
                "Sorry, kid. Can't get my knees to stop shaking. Ask Clara in the square - she's got twice the spine I do.", 0, NULL);
        }
    }
}

static void interact_npc_chapter1(HearthState *st, int hit) {
    if (st->zone_id == ZONE_ROWAN_HOME) {
        if (hit == 0) {
            if (st->ch1_step == 0u) {
                hearth_start_cutscene(st, CUTSCENE_CH1_MORNING_MARA);
            } else if (st->ch1_step == 1u) {
                open_dialogue(st, "Grandma Mara", SFX_TEXT_ELDER,
                    "Maple's waiting on us for the loaf, and Barnaby's tea won't stay hot forever.", 0, NULL);
            } else if (st->ch1_step == 2u) {
                st->ch1_step = 3u;
                open_dialogue(st, "Grandma Mara", SFX_TEXT_ELDER,
                    "Thanks, Rowan. Draft's picking up - could you grab my red shawl from the cedar chest up in the loft?", 0, NULL);
            } else if (st->ch1_step == 3u) {
                open_dialogue(st, "Grandma Mara", SFX_TEXT_ELDER,
                    "It's in the cedar chest up the stairs, Rowan.", 0, NULL);
            } else if (st->ch1_step == 4u) {
                hearth_start_cutscene(st, CUTSCENE_CH1_DUSK_TEA);
            } else if (st->ch1_step == 5u) {
                open_dialogue(st, "Grandma Mara", SFX_TEXT_ELDER,
                    "Go on to bed, dear. Things always look clearer in the morning.", 0, NULL);
            } else if (st->flag_ironfang_defeated) {
                open_dialogue(st, "Grandma Mara", SFX_TEXT_ELDER,
                    "You look worn out, Rowan. Come sit by the stove - I kept soup warm.", 0, NULL);
            } else if (st->story_stage >= STORY_EVERTALE_AWAKENED) {
                open_dialogue(st, "Grandma Mara", SFX_TEXT_ELDER,
                    "Good to have you under this roof again, even for an hour. Don't forget to take a coat when you head back out.", 0, NULL);
            } else {
                open_dialogue(st, "Grandma Mara", SFX_TEXT_ELDER,
                    "Grandma Mara is asleep in her chair.", 0, NULL);
            }
        } else {
            open_dialogue(st, "Mido", SFX_TEXT_PIP,
                "Mido thumps his tail once against the hearthstone and tucks his nose under a paw.", 0, NULL);
        }
    } else if (st->zone_id == ZONE_ROWAN_UPSTAIRS) {
        open_dialogue(st, "Grandma Mara", SFX_TEXT_ELDER,
            "Grandma Mara is fast asleep. Better not wake her.", 0, NULL);
    } else if (st->zone_id == ZONE_ALDERBROOK) {
        if (st->time_of_day == TOD_NIGHT) {
            open_dialogue(st, "Mido", SFX_TEXT_PIP,
                "Mido gives a low yip and trots toward the trail east of town, glancing back for Rowan.", 0, NULL);
        } else if (hit == 0) {
            if (st->ch1_step == 1u && (st->ch1_errands_mask & 2u) == 0u) {
                hearth_start_cutscene(st, CUTSCENE_CH1_BARNABY_THERMOS);
            } else if (st->flag_ironfang_defeated) {
                open_dialogue(st, "Barnaby", SFX_TEXT_ELDER,
                    "You're looking steadier on your feet every time you come home, Rowan. Sterling's been asking after you inside the hall.", 0, NULL);
            } else if (st->story_stage >= STORY_EVERTALE_AWAKENED) {
                open_dialogue(st, "Barnaby", SFX_TEXT_ELDER,
                    "Back in town already? Sterling's inside the terminal if you're looking for him.", 0, NULL);
            } else {
                open_dialogue(st, "Barnaby", SFX_TEXT_ELDER,
                    "Old No. 7's running sweet today. Don't stand too close to the valve when she vents.", 0, NULL);
            }
        } else if (hit == 1) {
            if (st->ch1_step == 1u && (st->ch1_errands_mask & 1u) == 0u) {
                hearth_start_cutscene(st, CUTSCENE_CH1_MAPLE_LOAF);
            } else {
                static const HearthChoice shop2_opts[2] = {
                    { "Browse Counter", ACT_OPEN_SHOP_2 },
                    { "Just Saying Hi", ACT_CLOSE }
                };
                open_dialogue(st, "Baker Maple", SFX_TEXT_PIP,
                    (st->story_stage >= STORY_EVERTALE_AWAKENED)
                        ? "Good timing - fresh batch just came out. Need supplies for the road, or anything to trade?"
                        : "Need anything from the counter, Rowan? Always buying fresh trout if you've been down by the creek.",
                    2, shop2_opts);
            }
        } else if (hit == 2) {
            st->ch1_errands_mask |= 4u;
            open_dialogue(st, "Jasper", SFX_TEXT_ELDER,
                (st->story_stage >= STORY_EVERTALE_AWAKENED)
                    ? "Water's running cold off the ridge. Fern mentioned something odd glowing down in the marsh past Silverfall."
                    : "Careful if you head east past the fork, boy. Rocks by Silverfall stay slick all autumn.", 0, NULL);
        } else {
            open_dialogue(st, "Mido", SFX_TEXT_PIP,
                "Mido pins a dry leaf under his paws, then looks up expecting a treat.", 0, NULL);
        }
    } else if (st->zone_id == ZONE_WHISPERING_WOODS) {
        if (hit == 0) {
            open_dialogue(st, "Jasper", SFX_TEXT_ELDER,
                (st->time_of_day == TOD_NIGHT)
                    ? "Out late, Rowan? Fog's thick up by the glade - light the three lanterns along the path if you're going up."
                    : "Stay on the marked trails, Rowan. The east fork drops down to Silverfall, and it's easy to lose the light down there.", 0, NULL);
        } else {
            open_dialogue(st, "Mido", SFX_TEXT_PIP,
                "Mido glances up the trail toward Hollow Glade, paws shifting eagerly.", 0, NULL);
        }
    } else if (st->zone_id == ZONE_HOLLOW_GLADE) {
        open_dialogue(st, "Mido", SFX_TEXT_PIP,
            "Mido sits by the roots, nudging Rowan's coat toward the hollow trunk.", 0, NULL);
    } else if (st->zone_id == ZONE_ALDER_STATION) {
        if (hit == 0) {
            static const HearthChoice sterling_opts[2] = {
                { "Remember the Station", ACT_REPLAY_CG_STATION },
                { "Move On",              ACT_CLOSE }
            };
            open_dialogue(st, "Stationmaster Sterling", SFX_TEXT_ELDER,
                (st->flag_ironfang_defeated)
                    ? "You've got your father's look about you, Rowan. Whenever you want a ticket over the pass, name the day."
                    : (st->story_stage >= STORY_EVERTALE_AWAKENED)
                        ? "Good to see you back under the clock, Rowan. Folks always ask why a mountain town needs a terminal this size - until the winter trains need shelter."
                        : "Morning, Rowan. My grandfather built this hall to outlast the mountain. So far, he's winning.",
                2, sterling_opts);
        } else if (hit == 1) {
            open_dialogue(st, "Clerk Clara", SFX_TEXT_PIP,
                (st->story_stage >= STORY_EVERTALE_AWAKENED)
                    ? "Your parents always asked for the same window seats on the October train. Funny the things you remember."
                    : "Track 1 boards in ten minutes. Keep your stub if you're riding past Cedar Pass.", 0, NULL);
        } else if (hit == 2) {
            open_dialogue(st, "Botanist Arthur", SFX_TEXT_ELDER,
                "I took two trains up here for a specimen that supposedly only grows in the marsh east of Silverfall. Nobody in town will guide me there, though.", 0, NULL);
        } else {
            open_dialogue(st, "Porter Hugo", SFX_TEXT_ELDER,
                "Cider crates, mail sacks, lamp oil... if it goes over the ridge, it goes through my back first.", 0, NULL);
        }
    } else if (st->zone_id == ZONE_ALDER_GRAVEYARD) {
        static const HearthChoice oswin_opts[2] = {
            { "Look Over the Valley", ACT_REPLAY_CG_GRAVEYARD },
            { "Leave",                ACT_CLOSE }
        };
        open_dialogue(st, "Caretaker Oswin", SFX_TEXT_ELDER,
            (st->flag_ironfang_defeated)
                ? "Cleared the leaves off Elena and Thomas's stone this morning. You've grown into someone they'd be proud of, Rowan."
                : (st->story_stage >= STORY_EVERTALE_AWAKENED)
                    ? "Your grandmother was up at dawn with fresh flowers. She didn't say much, just looked east for a while."
                    : "Quiet up here today, Rowan. Your parents' stone is on the upper terrace whenever you want a minute.",
            2, oswin_opts);
    } else if (st->zone_id == ZONE_DEEP_WOODS) {
        if (hit == 0) {
            static const HearthChoice fern_opts[2] = {
                { "Watch the Falls", ACT_REPLAY_CG_SILVERFALL },
                { "Keep Moving",     ACT_CLOSE }
            };
            open_dialogue(st, "Ranger Fern", SFX_TEXT_ELDER,
                (st->story_stage >= STORY_EVERTALE_AWAKENED)
                    ? "Back in the woods? Watch the east path - the marsh mist's been creeping higher all week, and Morwen's in a mood."
                    : "Watch your boots on the wet rock, Rowan. If you go east past the hollow, you'll hit Briarmire Swamp before you know it.",
                2, fern_opts);
        } else if (hit == 1 || hit == 2) {
            open_dialogue(st, (hit == 1) ? "Woodland Deer" : "Woodland Fawn", SFX_TEXT_PIP,
                "It watches Rowan for a beat, ears flicking, then goes back to grazing.", 0, NULL);
        } else {
            open_dialogue(st, "Waterfall Frog", SFX_TEXT_PIP,
                "A low croak answers the spray, then vanishes beneath a leaf.", 0, NULL);
        }
    } else if (st->zone_id == ZONE_MISTY_SWAMP) {
        if (hit == 0 || hit == 1) {
            open_dialogue(st, (hit == 0) ? "Swamp Frog" : "Mud Toad", SFX_TEXT_PIP,
                "It blinks once from the root and doesn't budge.", 0, NULL);
        } else {
            open_dialogue(st, (hit == 2) ? "Reed Hopper" : "Bog Frog", SFX_TEXT_PIP,
                "A dry croak echoes out over the reeds.", 0, NULL);
        }
    } else if (st->zone_id == ZONE_WITCH_HOUSE) {
        if (hit == 0) {
            if (st->side_quests[5] == 0u) {
                st->side_quests[5] = 1u;
                push_sfx(st, SFX_CONFIRM);
                open_dialogue(st, "Witch Morwen", SFX_TEXT_ELDER,
                    "Mara's boy, isn't it? If you're going to track mud onto my floor, make yourself useful. Bring me three moon-reeds from the islands outside and I'll pay you for the trouble.", 0, NULL);
            } else if (st->side_quests[5] == 1u) {
                open_dialogue(st, "Witch Morwen", SFX_TEXT_ELDER,
                    "Three moon-reeds, boy. They grow out on the dry patches past the mud. Watch your step.", 0, NULL);
            } else if (st->side_quests[5] == 2u) {
                st->side_quests[5] = 3u;
                st->guilders = (uint16_t)(st->guilders + 120u);
                if (st->star_drops < 98u) st->star_drops = (uint8_t)(st->star_drops + 2u);
                if (st->potions < 98u) st->potions = (uint8_t)(st->potions + 2u);
                push_sfx(st, SFX_VICTORY_FANFARE);
                spawn_burst(st, 3, FP_PX(st->hero_fx), FP_PX(st->hero_fy), 14, 3, 15, false);
                spawn_ftext(st, FP_PX(st->hero_fx), (int16_t)(FP_PX(st->hero_fy) - 22), "+120G +2 Stars!", 3, 15, true);
                open_dialogue(st, "Witch Morwen", SFX_TEXT_ELDER,
                    "Not bruised, either. Good hands. Here - 120 Guilders, two Star Drops, and two Tonics. Tell your grandmother I'm still alive.", 0, NULL);
            } else {
                static const HearthChoice morwen_opts[2] = {
                    { "Look Out Over the Bog", ACT_REPLAY_CG_SWAMP },
                    { "Leave",                 ACT_CLOSE }
                };
                open_dialogue(st, "Witch Morwen", SFX_TEXT_ELDER,
                    (st->flag_ironfang_defeated)
                        ? "You've got cold mist on your boots, boy - and not the kind from my bog. Glad Mara raised you stubborn."
                        : "Kettle's full and my feet are dry. Don't stay out in the marsh past dark.",
                    2, morwen_opts);
            }
        } else {
            open_dialogue(st, "Puddle", SFX_TEXT_PIP,
                "Puddle lets out one deep croak and stares straight through Rowan.", 0, NULL);
        }
    }
}

static void interact_npc_chapter2(HearthState *st, int hit) {
    if (st->zone_id == ZONE_SUNHILL_MARKET) {
        if (hit == 0) {
            if (st->ch2_step == 0u) {
                hearth_start_cutscene(st, CUTSCENE_CH2_SUNHILL_TESSA);
            } else {
                static const HearthChoice shop3_opts[2] = {
                    { "Browse Bakery", ACT_OPEN_SHOP_3 },
                    { "Not Today",     ACT_CLOSE }
                };
                open_dialogue(st, "Tessa the Baker", SFX_TEXT_PIP,
                    "Need travel supplies, or just here for the scones?",
                    2, shop3_opts);
            }
        } else if (hit == 1) {
            if (st->ch2_step < 2u) {
                hearth_start_cutscene(st, CUTSCENE_CH2_SUNHILL_CORIN);
            } else {
                open_dialogue(st, "Archivist Corin", SFX_TEXT_ELDER,
                    "If your parents left any mark further out, the coast ports or the southern caravan routes are where I'd ask.", 0, NULL);
            }
        } else if (hit == 2) {
            if (st->ch2_step < 3u) {
                hearth_start_cutscene(st, CUTSCENE_CH2_SUNHILL_REUNION);
            } else {
                open_dialogue(st, "Mido", SFX_TEXT_PIP,
                    "Mido drinks from the fountain basin, shaking drops off his whiskers.", 0, NULL);
            }
        } else {
            open_dialogue(st, "Market Florist", SFX_TEXT_PIP,
                "Castle's been quiet all week. Usually the couriers buy half my asters by noon.", 0, NULL);
        }
    } else if (st->zone_id == ZONE_CASTLE_GATE) {
        if (hit == 0) {
            if (st->side_quests[2] == 1u) {
                st->side_quests[2] = 3u;
                st->guilders = (uint16_t)(st->guilders + 50u);
                if (st->star_drops < 99u) st->star_drops++;
                push_sfx(st, SFX_VICTORY_FANFARE);
                spawn_ftext(st, FP_PX(st->hero_fx), (int16_t)(FP_PX(st->hero_fy) - 22), "+50G Star Drop!", 3, 11, true);
                open_dialogue(st, "Royal Sentinel", SFX_TEXT_ELDER,
                    "Still warm, too. Tell Tessa I owe her one. Here - 50 Guilders and a Star Drop for running it up the hill.", 0, NULL);
            } else if (st->side_quests[2] == 3u) {
                open_dialogue(st, "Royal Sentinel", SFX_TEXT_ELDER,
                    "Best shift I've had all month. Thanks again, kid.", 0, NULL);
            } else {
                open_dialogue(st, "Royal Sentinel", SFX_TEXT_ELDER,
                    "Sorry, lad. Inner court's sealed without a Royal Summons.", 0, NULL);
            }
        } else {
            open_dialogue(st, "Royal Sentinel", SFX_TEXT_ELDER,
                "Looking for someone? Try Archivist Corin down in Sunhill Market. Hardly a soul passes through without him noticing.", 0, NULL);
        }
    } else if (st->zone_id == ZONE_BRAMBLE_EDGE) {
        if (!st->flag_has_familiar) {
            open_dialogue(st, "Lantern Keeper", SFX_TEXT_ELDER,
                (st->ch2_step >= 3u)
                    ? "Step into the stone circle to the east and hold steady. If a familiar answers, you'll know."
                    : "Careful past these trees, kid. Wild creatures roam the brush, and you've got no familiar with you.", 0, NULL);
        } else {
            open_dialogue(st, "Lantern Keeper", SFX_TEXT_ELDER,
                "They settled right in beside you, didn't they? Keep your guard up once you leave the roads.", 0, NULL);
        }
    } else if (st->zone_id == ZONE_SUNKEN_RUINS) {
        open_dialogue(st, "Antiquarian", SFX_TEXT_ELDER,
            "That brass work on your bell... Corin up in Sunhill had a rubbing almost identical to it. Worth asking him.", 0, NULL);
    } else if (st->zone_id == ZONE_TIMBER_PIER) {
        if (hit == 0) {
            if ((st->vehicle_unlocked_mask & VEH_MASK_RAFT) != 0u) {
                open_dialogue(st, "Shipwright Orin", SFX_TEXT_ELDER,
                    "She'll carry you clean through the shallows. Stay clear of deep water and watch the reefs.", 0, NULL);
            } else if ((st->planks_found_mask & 7u) == 7u) {
                hearth_start_cutscene(st, CUTSCENE_CH2_ORIN_RAFT_BUILT);
            } else if (st->ch2_step < 5u) {
                hearth_start_cutscene(st, CUTSCENE_CH2_ORIN_START);
            } else {
                open_dialogue(st, "Shipwright Orin", SFX_TEXT_ELDER,
                    "Three cedar planks washed up along this stretch of beach. Bring them here when you've got them.", 0, NULL);
            }
        } else {
            open_dialogue(st, "Deckhand Kip", SFX_TEXT_PIP,
                "Tide's low enough to read the sandbars from shore. Follow the pale water if you don't want to scrape bottom.", 0, NULL);
        }
    } else if (st->zone_id == ZONE_CORAL_COVE) {
        if (hit == 0) {
            if (st->ch2_step < 7u) {
                hearth_start_cutscene(st, CUTSCENE_CH2_CORAL_BARNACLE);
            } else {
                open_dialogue(st, "Capt. Barnacle", SFX_TEXT_ELDER,
                    "East channel leads straight to Babana Oasis. If I ever get canvas for my mast, I'll take you further.", 0, NULL);
            }
        } else if (hit == 1) {
            open_dialogue(st, "Diver Maya", SFX_TEXT_PIP,
                "Current pulls hard past the reef. Ships bound for the northern ice or eastern islands always swing wide of this bay.", 0, NULL);
        } else {
            open_dialogue(st, "Reef Monkey", SFX_TEXT_PIP,
                "It chatters once, drops an empty shell at Rowan's feet, and scrambles back up.", 0, NULL);
        }
    } else if (st->zone_id == ZONE_BABANA_OASIS) {
        if (hit == 0) {
            static const HearthChoice shop4_opts[2] = {
                { "Browse Stall", ACT_OPEN_SHOP_4 },
                { "Move On",      ACT_CLOSE }
            };
            open_dialogue(st, "Merchant Zari", SFX_TEXT_PIP,
                "Cold fruit and road supplies. Buying fresh fish, too, if you brought any off the reef.",
                2, shop4_opts);
        } else if (hit == 1) {
            hearth_start_cutscene(st, CUTSCENE_CH2_BABANA_CLUE);
        } else {
            open_dialogue(st, "Oasis Camel", SFX_TEXT_ELDER,
                "It chews slowly in the shade, unbothered by the heat.", 0, NULL);
        }
    }
}

static void interact_npc_town_interior(HearthState *st, int hit) {
    if (st->zone_id == ZONE_ALDER_DEPOT) {
        if (hit == 0) {
            if (st->side_quests[0] == 0u) {
                st->side_quests[0] = 1u;
                push_sfx(st, SFX_EMOTE);
                open_dialogue(st, "Tinker Toby", SFX_TEXT_PIP,
                    "Rowan - thank goodness. I dropped Barnaby's spare whistle down by the creek boulders while polishing it. Grab it before he realizes?", 0, NULL);
            } else if (st->side_quests[0] == 1u) {
                open_dialogue(st, "Tinker Toby", SFX_TEXT_PIP,
                    "South of the western footbridge, right in the grass by the boulders. Barnaby'll have my ear if it's still missing by noon.", 0, NULL);
            } else if (st->side_quests[0] == 2u) {
                st->side_quests[0] = 3u;
                st->guilders = (uint16_t)(st->guilders + 35u);
                if (st->potions < 99u) st->potions++;
                push_sfx(st, SFX_VICTORY_FANFARE);
                spawn_ftext(st, FP_PX(st->hero_fx), (int16_t)(FP_PX(st->hero_fy) - 22), "+35G Tonic!", 3, 11, true);
                open_dialogue(st, "Tinker Toby", SFX_TEXT_PIP,
                    "You found it. Not even dented. Here - 35 Guilders and a Tonic, and we never speak of this again.", 0, NULL);
            } else {
                open_dialogue(st, "Tinker Toby", SFX_TEXT_PIP,
                    "Every valve tuned and accounted for. Barnaby didn't suspect a thing.", 0, NULL);
            }
        } else if (hit == 1) {
            open_dialogue(st, "Clerk Pippa", SFX_TEXT_PIP,
                "Six hundred tickets a month and I still know how every regular takes their tea. The 6:15 carries the ridge mail, too.", 0, NULL);
        } else {
            open_dialogue(st, "Stoker Bram", SFX_TEXT_ELDER,
                "Coal gets No. 7 moving, but cedar kindling's what gets her over the pass before frost hits.", 0, NULL);
        }
    } else if (st->zone_id == ZONE_ALDER_BAKERY) {
        if (hit == 0) {
            static const HearthChoice bak_opts[2] = {
                { "Browse Counter", ACT_OPEN_SHOP_2 },
                { "Leave",          ACT_CLOSE }
            };
            open_dialogue(st, "Kneader Rosie", SFX_TEXT_PIP,
                "Oven's been running since four. Need anything from the counter, Rowan?",
                2, bak_opts);
        } else if (hit == 1) {
            open_dialogue(st, "Grandpa Cider", SFX_TEXT_ELDER,
                "One jar of apple cider for one heel of rye. Maple and I haven't used coin between us in ten years.", 0, NULL);
        } else {
            open_dialogue(st, "Carver Finn", SFX_TEXT_ELDER,
                "I whittle while the dough rises. Cedar tells you what it wants to be if you don't rush the knife.", 0, NULL);
        }
    } else if (st->zone_id == ZONE_HAMLET_MILL) {
        if (hit == 0) {
            if (st->side_quests[1] == 0u) {
                st->side_quests[1] = 1u;
                push_sfx(st, SFX_EMOTE);
                open_dialogue(st, "Miller Grain", SFX_TEXT_ELDER,
                    "Mind your coat - flour gets everywhere in here. Any chance you could run this sack next door to Nessa at Elder Wren's study?", 0, NULL);
            } else if (st->side_quests[1] == 1u) {
                open_dialogue(st, "Miller Grain", SFX_TEXT_ELDER,
                    "Nessa's in the cottage just east of the mill. Don't let the sack get damp.", 0, NULL);
            } else {
                open_dialogue(st, "Miller Grain", SFX_TEXT_ELDER,
                    "Good wind today. Sails barely creak when the breeze holds steady.", 0, NULL);
            }
        } else if (hit == 1) {
            open_dialogue(st, "Apprentice Fern", SFX_TEXT_PIP,
                "Grain says you can tell the grind by the sound of the stones. Still just sounds like thunder to me.", 0, NULL);
        } else {
            open_dialogue(st, "Scribe Whisker", SFX_TEXT_PIP,
                "Whiskerburgh buys half its flour from this mill. Somebody has to make sure the sacks aren't short.", 0, NULL);
        }
    } else if (st->zone_id == ZONE_ELDER_STUDY) {
        if (hit == 0) {
            if (st->side_quests[1] == 1u) {
                st->side_quests[1] = 3u;
                st->guilders = (uint16_t)(st->guilders + 40u);
                if (st->snacks < 99u) st->snacks++;
                push_sfx(st, SFX_VICTORY_FANFARE);
                spawn_ftext(st, FP_PX(st->hero_fx), (int16_t)(FP_PX(st->hero_fy) - 22), "+40G Snack!", 3, 11, true);
                open_dialogue(st, "Keeper Nessa", SFX_TEXT_PIP,
                    "Thank you, dear. Grain always forgets his own deliveries. Take 40 Guilders and a Courage Snack for the walk.", 0, NULL);
            } else {
                open_dialogue(st, "Keeper Nessa", SFX_TEXT_PIP,
                    "Wren keeps setting teacups on top of the star-charts. Half my job is rescuing maps from ring stains.", 0, NULL);
            }
        } else if (hit == 1) {
            open_dialogue(st, "Scholar Pippen", SFX_TEXT_ELDER,
                "Lantern-sprites rarely travel with humans anymore. Whatever brought yours back to you, it wasn't chance.", 0, NULL);
        } else {
            open_dialogue(st, "Herb-Cat Moss", SFX_TEXT_PIP,
                "Moss purrs lazily on top of a warm stack of almanacs.", 0, NULL);
        }
    } else if (st->zone_id == ZONE_SUNHILL_BAKERY) {
        if (hit == 0) {
            if (st->side_quests[2] == 0u) {
                st->side_quests[2] = 1u;
                push_sfx(st, SFX_EMOTE);
                open_dialogue(st, "Pastry Pipkin", SFX_TEXT_PIP,
                    "Hey - could you do me a favor? Tessa baked a tart for the gate sentinel up at Castle Aurelia, and I can't leave the ovens.", 0, NULL);
            } else if (st->side_quests[2] == 1u) {
                open_dialogue(st, "Pastry Pipkin", SFX_TEXT_PIP,
                    "Just north up the stairs to Castle Aurelia Gate. Hand it to the sentinel on the left before it goes cold.", 0, NULL);
            } else {
                static const HearthChoice sun_opts[2] = {
                    { "Browse Counter", ACT_OPEN_SHOP_3 },
                    { "Leave",          ACT_CLOSE }
                };
                open_dialogue(st, "Pastry Pipkin", SFX_TEXT_PIP,
                    "Appreciate the run earlier. Need anything for your pack?",
                    2, sun_opts);
            }
        } else if (hit == 1) {
            open_dialogue(st, "Brewer Bramble", SFX_TEXT_ELDER,
                "Chamomile's ruined if you steep it past the third chime. People never believe me until they taste it bitter.", 0, NULL);
        } else {
            open_dialogue(st, "Bard Lute", SFX_TEXT_PIP,
                "Tessa pays a meat pie for every new verse. Keeps me honest, mostly.", 0, NULL);
        }
    } else if (st->zone_id == ZONE_SUNHILL_ARCHIVE) {
        if (hit == 0) {
            open_dialogue(st, "Mapper Lyra", SFX_TEXT_PIP,
                "Sail far enough in any direction and the currents loop you right back around. Took three lost ships to prove it.", 0, NULL);
        } else if (hit == 1) {
            open_dialogue(st, "Binder Orlo", SFX_TEXT_ELDER,
                "Waxed linen thread on every spine. Paper rots in coastal air if you cut corners.", 0, NULL);
        } else {
            open_dialogue(st, "Polisher Fynn", SFX_TEXT_PIP,
                "Corin's had me sorting the old traveler logs since you stopped by. He hasn't pulled those ledgers down in years.", 0, NULL);
        }
    } else if (st->zone_id == ZONE_WHISKER_GUILD) {
        if (hit == 0) {
            if (st->side_quests[3] == 0u) {
                st->side_quests[3] = 1u;
                push_sfx(st, SFX_EMOTE);
                open_dialogue(st, "Master Gouda", SFX_TEXT_PIP,
                    "Bad morning, traveler. A wheel of aged Moon-Brie rolled straight out the door toward the east cottages. Bring it back and my brass lure is yours.", 0, NULL);
            } else if (st->side_quests[3] == 1u) {
                open_dialogue(st, "Master Gouda", SFX_TEXT_PIP,
                    "Check the flower beds east of the square. A wheel that size can't roll far without snagging.", 0, NULL);
            } else if (st->side_quests[3] == 2u) {
                st->side_quests[3] = 3u;
                st->has_master_lure = true;
                st->guilders = (uint16_t)(st->guilders + 60u);
                push_sfx(st, SFX_VICTORY_FANFARE);
                spawn_ftext(st, FP_PX(st->hero_fx), (int16_t)(FP_PX(st->hero_fy) - 22), "Master Lure! +60G", 3, 11, true);
                open_dialogue(st, "Master Gouda", SFX_TEXT_PIP,
                    "Not a scratch on the rind. Good work. Take 60 Guilders and my Master Brass Lure - nothing in the water ignores it.", 0, NULL);
            } else {
                open_dialogue(st, "Master Gouda", SFX_TEXT_PIP,
                    "Good cheese wants a cool cellar and nobody leaning on the shelves.", 0, NULL);
            }
        } else if (hit == 1) {
            open_dialogue(st, "Tinker Nibbles", SFX_TEXT_PIP,
                "Fine gears, brass reels, pocket locks - if it clicks, we mend it here.", 0, NULL);
        } else {
            open_dialogue(st, "Tailor Velvet", SFX_TEXT_PIP,
                "Always stitch an inside pocket for rations. Never trust a journey that promises to be short.", 0, NULL);
        }
    } else {
        /* ZONE_BABANA_TENT: Golden Babana Caravanserai */
        if (hit == 0) {
            if (st->side_quests[4] == 0u) {
                st->side_quests[4] = 1u;
                push_sfx(st, SFX_EMOTE);
                open_dialogue(st, "Master Tariq", SFX_TEXT_ELDER,
                    "Sit in the shade a while, boy. We break camp at dusk and I'm still short one ripe Babana from the southeast palms. Mind fetching it?", 0, NULL);
            } else if (st->side_quests[4] == 1u) {
                open_dialogue(st, "Master Tariq", SFX_TEXT_ELDER,
                    "Beneath the southeast palms outside the tent. Pick the one that comes free without pulling.", 0, NULL);
            } else if (st->side_quests[4] == 2u) {
                st->side_quests[4] = 3u;
                st->guilders = (uint16_t)(st->guilders + 75u);
                st->babanas = (uint8_t)((st->babanas + 2u <= 99u) ? (st->babanas + 2u) : 99u);
                push_sfx(st, SFX_VICTORY_FANFARE);
                spawn_ftext(st, FP_PX(st->hero_fx), (int16_t)(FP_PX(st->hero_fy) - 22), "+75G +2 Babanas!", 3, 11, true);
                open_dialogue(st, "Master Tariq", SFX_TEXT_ELDER,
                    "Picked right on time. Take 75 Guilders and two Babanas for your pack. Travel well.", 0, NULL);
            } else {
                open_dialogue(st, "Master Tariq", SFX_TEXT_ELDER,
                    "The desert rewards patience and punishes hurry. Rest here whenever you pass through.", 0, NULL);
            }
        } else if (hit == 1) {
            open_dialogue(st, "Weaver Nadia", SFX_TEXT_PIP,
                "Saffron, mint, and pomegranate rind. Desert wool holds warmth better than most mountain folk expect.", 0, NULL);
        } else {
            open_dialogue(st, "Dune-Bard Sami", SFX_TEXT_ELDER,
                "Stay out past sundown and you'll hear the sand hum. Old travelers say the dunes keep every song ever sung on them.", 0, NULL);
        }
    }
}

static void interact_npc_other_zones(HearthState *st, int hit) {
    if (st->zone_id >= ZONE_ALDER_DEPOT && st->zone_id <= ZONE_BABANA_TENT) {
        interact_npc_town_interior(st, hit);
    } else if (st->zone_id == ZONE_ROWAN_HOME || st->zone_id == ZONE_ROWAN_UPSTAIRS ||
        st->zone_id == ZONE_ALDERBROOK ||
        st->zone_id == ZONE_WHISPERING_WOODS || st->zone_id == ZONE_HOLLOW_GLADE ||
        st->zone_id == ZONE_ALDER_STATION || st->zone_id == ZONE_ALDER_GRAVEYARD ||
        st->zone_id == ZONE_DEEP_WOODS || st->zone_id == ZONE_MISTY_SWAMP ||
        st->zone_id == ZONE_WITCH_HOUSE) {
        interact_npc_chapter1(st, hit);
    } else if (st->zone_id == ZONE_SUNHILL_MARKET || st->zone_id == ZONE_CASTLE_GATE ||
               st->zone_id == ZONE_BRAMBLE_EDGE || st->zone_id == ZONE_SUNKEN_RUINS ||
               st->zone_id == ZONE_TIMBER_PIER || st->zone_id == ZONE_CORAL_COVE ||
               st->zone_id == ZONE_BABANA_OASIS) {
        interact_npc_chapter2(st, hit);
    } else if (st->zone_id == ZONE_WHISKERBURGH) {
        if (hit == 0) {
            if (!st->flag_sewer_key) {
                hearth_start_cutscene(st, CUTSCENE_MAYOR_SEWER_KEY);
            } else {
                open_dialogue(st, "Mayor Brie", SFX_TEXT_PIP,
                    "Watch your step down in the drains. Whatever's blocking the sluice is keeping Boarhold cut off.", 0, NULL);
            }
        } else if (hit == 1) {
            static const HearthChoice shop0_opts[2] = {
                { "Browse Stall", ACT_OPEN_SHOP_0 },
                { "Move On",      ACT_CLOSE }
            };
            open_dialogue(st, "Barnaby", SFX_TEXT_PIP,
                "Tonics, lures, and fair coin for fresh fish. What'll it be?",
                2, shop0_opts);
        } else {
            open_dialogue(st, "Angler Pippo", SFX_TEXT_PIP,
                "Fish bite slow in the canal, but patience pays. Don't yank the line before they settle.", 0, NULL);
        }
    } else if (st->zone_id == ZONE_BOARHOLD) {
        if (hit == 0) {
            static const HearthChoice shop1_opts[2] = {
                { "Browse Goods", ACT_OPEN_SHOP_1 },
                { "Not Now",      ACT_CLOSE }
            };
            open_dialogue(st, "Merchant Porkins", SFX_TEXT_ELDER,
                "If you're crossing the moat to see Ironfang, don't go in with empty pockets.",
                2, shop1_opts);
        } else if (hit == 1) {
            if (!st->flag_has_heart_vessel) {
                open_dialogue(st, "Captain Tusk", SFX_TEXT_ELDER,
                    "Something's wrong with Lord Ironfang, and I haven't the nerve left to face him. Feels like the fight was drained right out of me.", 0, NULL);
            } else if (st->flag_captain_mended) {
                open_dialogue(st, "Captain Tusk", SFX_TEXT_ELDER,
                    "Ironfang's past the east bridge. Break his wards and bring him back to his senses.", 0, NULL);
            } else if (st->flag_has_courage) {
                static const HearthChoice cap_opts[2] = {
                    { "Give Courage", ACT_MEND_CAPTAIN },
                    { "Hold On",      ACT_CLOSE }
                };
                open_dialogue(st, "Captain Tusk", SFX_TEXT_ELDER,
                    "Never froze up before a fight in my life until that woman visited the keep... Wait. What's that pendant?",
                    2, cap_opts);
            } else {
                open_dialogue(st, "Captain Tusk", SFX_TEXT_ELDER,
                    "My nerve's gone. If you find anyone back in the hamlet with courage to spare, I could use it.", 0, NULL);
            }
        } else {
            open_dialogue(st, "Squire Snout", SFX_TEXT_ELDER,
                "Lord Ironfang barred the east hall three days ago. Won't let anyone near him.", 0, NULL);
        }
    }
}

static void interact_ch1_prop(HearthState *st, int hit, int16_t ox, int16_t oy) {
    if (hit == 14) {
        if (st->ch1_step == 3u) {
            hearth_start_story_cg(st, 1u);
        } else if (st->has_milo_bell) {
            open_dialogue(st, "Rowan", SFX_TEXT_HERO,
                "Just folded linens left inside.", 0, NULL);
        } else {
            open_dialogue(st, "Rowan", SFX_TEXT_HERO,
                "Grandma's cedar chest. Better ask before digging through it.", 0, NULL);
        }
    } else if (hit == 15) {
        if (st->ch1_step == 5u) {
            static const HearthChoice sleep_opts[2] = {
                { "Go to Sleep", ACT_REST_BED },
                { "Stay Up",     ACT_CLOSE }
            };
            open_dialogue(st, "Rowan", SFX_TEXT_HERO,
                "Been a long day. Turn in for the night?",
                2, sleep_opts);
        } else {
            static const HearthChoice rest_opts[2] = {
                { "Rest",          ACT_REST_BED },
                { "Not Tired Yet", ACT_CLOSE }
            };
            open_dialogue(st, "Rowan's Bed", SFX_TEXT_HERO,
                "Stop and catch your breath for a while?",
                2, rest_opts);
        }
    } else if (hit == 36) {
        if (is_mara_asleep_upstairs(st)) {
            open_dialogue(st, "Grandma Mara", SFX_TEXT_ELDER,
                "Grandma Mara is fast asleep in her bed. Better not wake her.", 0, NULL);
        } else {
            open_dialogue(st, "Grandma Mara's Bed", SFX_TEXT_HERO,
                "Always made with the corner folded just so.", 0, NULL);
        }
    } else if (hit >= 16 && hit <= 18) {
        static const uint8_t SHRINE_COORDS[3][2] = { { 12u, 17u }, { 26u, 15u }, { 33u, 9u } };
        uint8_t sidx_num = (uint8_t)(hit - 16);
        uint8_t bit = (uint8_t)(1u << sidx_num);
        if ((st->woods_shrines_mask & bit) == 0u) {
            uint16_t cell = (uint16_t)((uint16_t)SHRINE_COORDS[sidx_num][1] * (uint16_t)HEARTH_MAP_W + (uint16_t)SHRINE_COORDS[sidx_num][0]);
            st->woods_shrines_mask |= bit;
            st->map_bg1[cell] = (uint8_t)T_LANTERN_POST;
            st->dirty_tx = SHRINE_COORDS[sidx_num][0];
            st->dirty_ty = SHRINE_COORDS[sidx_num][1];
            st->has_dirty_tile = true;
            st->map_revision++;
            st->flash_level = 4u;
            push_sfx(st, SFX_HEART_GIVE);
            spawn_burst(st, 3, ox, (int16_t)(oy + 6), 10, 3, 11, false);
            spawn_ftext(st, ox, oy, "Lantern Lit!", 3, 11, true);
            if ((st->woods_shrines_mask & 7u) == 7u) {
                open_dialogue(st, "Rowan", SFX_TEXT_HERO,
                    "That's all three. The fog over the north pass is starting to clear.", 0, NULL);
            } else {
                open_dialogue(st, "Rowan", SFX_TEXT_HERO,
                    "The wick caught right away. That should cut through some of the fog.", 0, NULL);
            }
        } else {
            open_dialogue(st, "Stone Lantern", SFX_TEXT_ELDER,
                "The flame holds steady against the wind.", 0, NULL);
        }
    } else if (hit == 19) {
        if (st->zone_id == ZONE_BRAMBLE_EDGE) {
            if (st->flag_has_familiar) {
                hearth_heal_party(st);
                open_dialogue(st, "Boundary Stone", SFX_TEXT_PIP,
                    "A quiet warmth settles over the party. HP and MP restored.", 0, NULL);
            } else if (st->ch2_step >= 3u) {
                hearth_start_cutscene(st, CUTSCENE_CH2_BOND_FAMILIAR);
            } else {
                open_dialogue(st, "Boundary Stone", SFX_TEXT_HERO,
                    "Carved stone, warm to the touch. Feels like it's waiting for something.", 0, NULL);
            }
            return;
        }
        if (st->story_stage >= STORY_EVERTALE_AWAKENED) {
            request_zone_warp(st, ZONE_EVERTALE_WORLD, 146, 218);
        } else if (st->ch1_step >= 6u) {
            hearth_start_story_cg(st, 3u);
        } else {
            open_dialogue(st, "Rowan", SFX_TEXT_HERO,
                "I've walked past this tree a hundred times... so why does my chest tighten every time I look at it?", 0, NULL);
        }
    } else if (hit >= 30 && hit <= 32) {
        uint8_t bit = (uint8_t)(1u << (hit - 30));
        uint8_t cnt = 0u;
        st->planks_found_mask |= bit;
        if (st->ch2_step < 5u) st->ch2_step = 5u;
        if (st->planks_found_mask & 1u) cnt++;
        if (st->planks_found_mask & 2u) cnt++;
        if (st->planks_found_mask & 4u) cnt++;
        push_sfx(st, SFX_CHEST_OPEN);
        spawn_burst(st, 3, ox, (int16_t)(oy + 8), 10, 3, 11, false);
        if (cnt == 3u) {
            spawn_ftext(st, ox, oy, "3/3 Planks!", 3, 11, true);
            open_dialogue(st, "Rowan", SFX_TEXT_HERO,
                "That makes three. Orin should have enough for the raft now.", 0, NULL);
        } else if (cnt == 2u) {
            spawn_ftext(st, ox, oy, "2/3 Planks", 3, 11, true);
            open_dialogue(st, "Rowan", SFX_TEXT_HERO,
                "Good dry cedar. One more plank ought to do it.", 0, NULL);
        } else {
            spawn_ftext(st, ox, oy, "1/3 Planks", 3, 11, true);
            open_dialogue(st, "Rowan", SFX_TEXT_HERO,
                "Found a cedar plank. Two more along the beach.", 0, NULL);
        }
    } else if (hit == 33) {
        st->side_quests[0] = 2u;
        push_sfx(st, SFX_CHEST_OPEN);
        spawn_burst(st, 3, ox, (int16_t)(oy + 8), 10, 3, 11, false);
        spawn_ftext(st, ox, oy, "Brass Whistle!", 3, 11, true);
        open_dialogue(st, "Rowan", SFX_TEXT_HERO,
            "Barnaby's spare whistle. Better get it back to Toby at the depot.", 0, NULL);
    } else if (hit == 34) {
        st->side_quests[3] = 2u;
        push_sfx(st, SFX_CHEST_OPEN);
        spawn_burst(st, 3, ox, (int16_t)(oy + 8), 10, 3, 11, false);
        spawn_ftext(st, ox, oy, "Moon-Brie!", 3, 11, true);
        open_dialogue(st, "Rowan", SFX_TEXT_HERO,
            "Still wrapped in wax. Master Gouda will be relieved.", 0, NULL);
    } else if (hit == 35) {
        st->side_quests[4] = 2u;
        push_sfx(st, SFX_CHEST_OPEN);
        spawn_burst(st, 3, ox, (int16_t)(oy + 8), 10, 3, 11, false);
        spawn_ftext(st, ox, oy, "Oasis Babana!", 3, 11, true);
        open_dialogue(st, "Rowan", SFX_TEXT_HERO,
            "Came right off the stem. Let's bring it back to Tariq.", 0, NULL);
    } else if (hit >= 37 && hit <= 39) {
        static const uint8_t REED_COORDS[3][2] = { { 9u, 8u }, { 19u, 22u }, { 36u, 21u } };
        uint8_t ridx_num = (uint8_t)(hit - 37);
        uint8_t bit = (uint8_t)(1u << ridx_num);
        uint16_t cell = (uint16_t)((uint16_t)REED_COORDS[ridx_num][1] * (uint16_t)HEARTH_MAP_W + (uint16_t)REED_COORDS[ridx_num][0]);
        uint8_t cnt = 0u;
        st->swamp_herbs_mask |= bit;
        st->map_bg1[cell] = (uint8_t)T_DIRT;
        st->dirty_tx = REED_COORDS[ridx_num][0];
        st->dirty_ty = REED_COORDS[ridx_num][1];
        st->has_dirty_tile = true;
        st->map_revision++;
        if (st->swamp_herbs_mask & 1u) cnt++;
        if (st->swamp_herbs_mask & 2u) cnt++;
        if (st->swamp_herbs_mask & 4u) cnt++;
        push_sfx(st, SFX_HEART_GIVE);
        spawn_burst(st, 3, ox, (int16_t)(oy + 8), 10, 3, 15, false);
        if (cnt == 3u) {
            st->side_quests[5] = 2u;
            spawn_ftext(st, ox, oy, "3/3 Moon-Reeds!", 3, 15, true);
            open_dialogue(st, "Rowan", SFX_TEXT_HERO,
                "All three moon-reeds. Time to head back to Morwen's house.", 0, NULL);
        } else if (cnt == 2u) {
            spawn_ftext(st, ox, oy, "2/3 Moon-Reeds", 3, 15, true);
            open_dialogue(st, "Rowan", SFX_TEXT_HERO,
                "That's two. One more reed left out here.", 0, NULL);
        } else {
            spawn_ftext(st, ox, oy, "1/3 Moon-Reeds", 3, 15, true);
            open_dialogue(st, "Rowan", SFX_TEXT_HERO,
                "Cold to the touch, like river water. Two more to find.", 0, NULL);
        }
    }
}

static void interact_globe_landmark(HearthState *st, int lidx) {
    const HearthGlobeLandmark *lm;
    if (lidx < 0 || lidx >= HEARTH_GLOBE_LANDMARK_COUNT) return;
    lm = &HEARTH_GLOBE_LANDMARKS[lidx];
    if (lm->enterable && lm->dst_zone < ZONE_COUNT) {
        request_zone_warp(st, lm->dst_zone, lm->dst_tx, lm->dst_ty);
        return;
    }
    push_sfx(st, SFX_CONFIRM);
    if (lm->region_id == REGION_FROSTMERE) {
        open_dialogue(st, "Frostmere Harbor", SFX_TEXT_PIP,
            "Pack ice has locked the harbor gate shut. Without an icebreaker or a thaw, there's no way ashore.", 0, NULL);
    } else if (lm->region_id == REGION_CANOPY) {
        open_dialogue(st, "Canopy Lift", SFX_TEXT_PIP,
            "The rope lift into the boughs is hauled all the way up. Nobody's answering the bell from above.", 0, NULL);
    } else if (lm->region_id == REGION_VOLCANO) {
        open_dialogue(st, "Cinderpeak Gate", SFX_TEXT_ELDER,
            "Heat washes out of the caldera pass like an open furnace. Impossible to cross without a ward against the ash.", 0, NULL);
    } else {
        open_dialogue(st, "Aetheris Gate", SFX_TEXT_ELDER,
            "The sky-bridge is drawn up and the beacon stands dark. Whoever keeps the spires isn't receiving visitors.", 0, NULL);
    }
}

static void try_interact(HearthState *st) {
    int16_t ox = 0, oy = 0;
    const char *lbl = NULL;
    int hit = find_interactable(st, &ox, &oy, &lbl);
#if defined(HEARTH_TARGET_SNES) || defined(SGDK_GCC)
    g_int_cx = -1;
#endif
    if (hit < 0) return;

    if (hit == 10) {
        hearth_heal_party(st);
        if (!st->designer_sandbox) {
            static const HearthChoice ws_opts[2] = {
                { "Save Progress", ACT_OPEN_SAVE_MENU },
                { "Keep Traveling", ACT_CLOSE }
            };
            open_dialogue(st, "Waystone", SFX_TEXT_PIP,
                "Restored HP and MP. Record your journey at this Waystone?",
                2, ws_opts);
        } else {
            open_dialogue(st, "Waystone", SFX_TEXT_PIP,
                "Restored HP and MP.", 0, NULL);
        }
    } else if (hit == 11) {
        interact_chest(st, ox, oy);
    } else if (hit == 12) {
        interact_signpost(st);
    } else if (hit == 13) {
        static const HearthChoice fish_opts[2] = {
            { "Cast Line", ACT_START_FISHING },
            { "Leave",     ACT_CLOSE }
        };
        open_dialogue(st, "Fishing Pier", SFX_TEXT_PIP,
            "Water's calm here. Cast a line?",
            2, fish_opts);
    } else if ((hit >= 14 && hit <= 19) || (hit >= 30 && hit <= 39)) {
        interact_ch1_prop(st, hit, ox, oy);
    } else if (hit >= 20 && hit < 20 + HEARTH_MAX_PORTALS) {
        interact_portal(st, hit - 20);
    } else if (hit >= 40 && hit < 40 + HEARTH_GLOBE_LANDMARK_COUNT) {
        interact_globe_landmark(st, hit - 40);
    } else {
        if (hit >= 0 && hit < HEARTH_MAX_NPCS && st->npcs[hit].active) {
            int16_t dx = (int16_t)(FP_PX(st->hero_fx) - FP_PX(st->npcs[hit].fx));
            int16_t dy = (int16_t)(FP_PX(st->hero_fy) - FP_PX(st->npcs[hit].fy));
            int16_t adx = (dx < 0) ? (int16_t)(-dx) : dx;
            int16_t ady = (dy < 0) ? (int16_t)(-dy) : dy;
            uint8_t npc_face, hero_face;
            if (adx >= ady) {
                npc_face  = (dx >= 0) ? (uint8_t)DIR_RIGHT : (uint8_t)DIR_LEFT;
                hero_face = (dx >= 0) ? (uint8_t)DIR_LEFT  : (uint8_t)DIR_RIGHT;
            } else {
                npc_face  = (dy >= 0) ? (uint8_t)DIR_DOWN  : (uint8_t)DIR_UP;
                hero_face = (dy >= 0) ? (uint8_t)DIR_UP    : (uint8_t)DIR_DOWN;
            }
            st->hero_dir = hero_face;
            if (!(st->zone_id == ZONE_ROWAN_UPSTAIRS && hit == 0 && is_mara_asleep_upstairs(st))) {
                st->npcs[hit].dir = npc_face;
            }
        }
        if (st->zone_id == ZONE_HAMLET) {
            interact_npc_hamlet(st, hit);
        } else {
            interact_npc_other_zones(st, hit);
        }
    }
}

/* Dynamic Ch1 Night Chase: Mido scampers ahead along walkable paths across Alderbrook,
 * Whispering Woods, and Hollow Glade, pausing at glance-back checkpoints so Rowan sees him
 * running on every screen until they reunite beside the glowing Great Hollow Oak!
 * Uses flat 1D ROM tables + direct HS.npcs[slot] WRAM access + 16-bit pixel delta math
 * so WDC 65816 (SNES 816-tcc) never truncates 24-bit ROM pointers or mangles 32-bit args!
 *   action: 0=run-through, 1=glance-back wait until Rowan within 96px,
 *           2=zone-exit vanish into next screen, 3=final wait beside glowing Hollow Oak,
 *           4=wait until Rowan within 96px AND all 3 Whispering Woods lanterns lit */
static const uint8_t MIDO_ALDER_X[7]  = { 16u, 24u, 34u, 35u, 38u, 38u, 43u };
static const uint8_t MIDO_ALDER_Y[7]  = { 15u, 15u, 15u, 14u, 13u, 10u, 10u };
static const uint8_t MIDO_ALDER_A[7]  = {  0u,  1u,  0u,  0u,  1u,  0u,  2u };

static const uint8_t MIDO_WOODS_X[10] = { 14u, 14u, 23u, 25u, 28u, 29u, 35u, 35u, 37u, 37u };
static const uint8_t MIDO_WOODS_Y[10] = { 21u, 15u, 15u, 16u, 16u, 15u, 15u, 10u, 10u,  4u };
static const uint8_t MIDO_WOODS_A[10] = {  0u,  0u,  1u,  0u,  0u,  0u,  0u,  4u,  0u,  2u };

static const uint8_t MIDO_GLADE_X[2]  = { 21u, 19u };
static const uint8_t MIDO_GLADE_Y[2]  = { 15u, 13u };
static const uint8_t MIDO_GLADE_A[2]  = {  0u,  3u };

static void step_mido_arrive(HearthState *st, uint8_t slot, uint8_t act, uint8_t wp_count) {
    int16_t hdx, hdy;
    ST_UNUSED(st);

    if (act == 1u || act == 4u) {
        /* Remember that Mido already made it to the Whispering Woods shrine gate */
        if (act == 4u && HS.zone_id == ZONE_WHISPERING_WOODS && HS.mido_chase_stage < 2u) {
            HS.mido_chase_stage = 2u;
        }
        /* Glance back and wait faithfully until Rowan catches up into sight */
        hdx = (int16_t)(FP_PX(HS.hero_fx) - FP_PX(HS.npcs[slot].fx));
        hdy = (int16_t)(FP_PX(HS.hero_fy) - FP_PX(HS.npcs[slot].fy));
        if (hdx < 0) {
            HS.npcs[slot].dir = (uint8_t)DIR_LEFT;
            hdx = (int16_t)(-hdx);
        } else {
            HS.npcs[slot].dir = (uint8_t)DIR_RIGHT;
        }
        if (hdy < 0) hdy = (int16_t)(-hdy);
        if (hdx > 96 || hdy > 80) return;
        if (act == 4u && (HS.woods_shrines_mask & 7u) != 7u) return;
        HS.npcs[slot].emote = (uint8_t)SPR_EMOTE_BANG;
        HS.npcs[slot].emote_frames = 24;
        HS.mido_chase_wait = 12u;
        HS.mido_chase_wp++;
        return;
    }
    if (act == 2u) {
        /* Slipped cleanly into the next screen — mark this screen's chase leg complete! */
        if (HS.zone_id == ZONE_ALDERBROOK && HS.mido_chase_stage < 1u) {
            HS.mido_chase_stage = 1u;
        } else if (HS.zone_id == ZONE_WHISPERING_WOODS && HS.mido_chase_stage < 3u) {
            HS.mido_chase_stage = 3u;
        }
        spawn_burst(st, 0, FP_PX(HS.npcs[slot].fx), FP_PX(HS.npcs[slot].fy), 5, 0, 11, false);
        HS.npcs[slot].active = false;
        HS.mido_chase_wp = wp_count;
        return;
    }
    if (act == 3u) {
        /* Arrived beside the glowing Great Hollow Oak — face portal & wait happily! */
        if (HS.mido_chase_stage < 4u) HS.mido_chase_stage = 4u;
        HS.npcs[slot].dir = (uint8_t)DIR_RIGHT;
        HS.npcs[slot].emote = (uint8_t)SPR_EMOTE_HEART;
        HS.npcs[slot].emote_frames = 60;
        HS.mido_chase_wp = wp_count;
        return;
    }
    HS.mido_chase_wp++;
}

static bool step_mido_move_toward(HearthState *st, uint8_t slot, int16_t tx_px, int16_t ty_px) {
    int16_t mx, my, dx, dy, adx, ady, vx, vy;
    fp16_t nfx, nfy;
    ST_UNUSED(st);

    mx = FP_PX(HS.npcs[slot].fx);
    my = FP_PX(HS.npcs[slot].fy);
    dx = (int16_t)(tx_px - mx);
    dy = (int16_t)(ty_px - my);
    adx = (dx < 0) ? (int16_t)(-dx) : dx;
    ady = (dy < 0) ? (int16_t)(-dy) : dy;

    /* Arrived within 2 px of target waypoint -> snap cleanly onto waypoint center */
    if (adx <= 2 && ady <= 2) {
        HS.npcs[slot].fx = TO_FP(tx_px);
        HS.npcs[slot].fy = TO_FP(ty_px);
        return true;
    }

    HS.mido_chasing = true;
    vx = 0;
    vy = 0;
    /* ~1.81 px/frame (464 subpx) lively fox-kit trot (pure 16-bit velocity -> 816-tcc safe!) */
    if (adx >= ady) {
        if (dx < 0) {
            HS.npcs[slot].dir = (uint8_t)DIR_LEFT;
            vx = -464;
        } else {
            HS.npcs[slot].dir = (uint8_t)DIR_RIGHT;
            vx = 464;
        }
        if (ady > 0) {
            vy = (dy < 0) ? (int16_t)(-232) : (int16_t)232;
        }
    } else {
        if (dy < 0) {
            HS.npcs[slot].dir = (uint8_t)DIR_UP;
            vy = -464;
        } else {
            HS.npcs[slot].dir = (uint8_t)DIR_DOWN;
            vy = 464;
        }
        if (adx > 0) {
            vx = (dx < 0) ? (int16_t)(-232) : (int16_t)232;
        }
    }

    nfx = HS.npcs[slot].fx + (fp16_t)vx;
    nfy = HS.npcs[slot].fy + (fp16_t)vy;
    HS.npcs[slot].fx = nfx;
    HS.npcs[slot].fy = nfy;

#if !defined(HEARTH_TARGET_SNES)
    if ((HS.frame_count & 7u) == 0u) {
        spawn_particle(st, 0, FP_PX(HS.npcs[slot].fx), (int16_t)(FP_PX(HS.npcs[slot].fy) + 1),
            hearth_prng_range(&HS.prng, -16, 16), -14, 16, 2, 0, 11, false);
    }
#endif
    return false;
}

static void step_mido_chase(HearthState *st) {
    uint8_t wp_count, slot, wp, wtx, wty, act;
    int16_t tx_px, ty_px;

    ST_UNUSED(st);
    HS.mido_chasing = false;
    if (HS.mode != MODE_EXPLORE || HS.dialogue.active || HS.warp_pending) return;
    if (HS.ch1_step < 6u || HS.story_stage >= STORY_EVERTALE_AWAKENED) return;

    wp = HS.mido_chase_wp;
    if (HS.zone_id == ZONE_ALDERBROOK) {
        if (HS.ch1_step != 6u || wp >= 7u) return;
        wp_count = 7u;
        slot = 0u;
        wtx = MIDO_ALDER_X[wp];
        wty = MIDO_ALDER_Y[wp];
        act = MIDO_ALDER_A[wp];
    } else if (HS.zone_id == ZONE_WHISPERING_WOODS) {
        if (wp >= 10u) return;
        wp_count = 10u;
        slot = 1u;
        wtx = MIDO_WOODS_X[wp];
        wty = MIDO_WOODS_Y[wp];
        act = MIDO_WOODS_A[wp];
    } else if (HS.zone_id == ZONE_HOLLOW_GLADE) {
        if (wp >= 2u) return;
        wp_count = 2u;
        slot = 0u;
        wtx = MIDO_GLADE_X[wp];
        wty = MIDO_GLADE_Y[wp];
        act = MIDO_GLADE_A[wp];
    } else {
        return;
    }

    if (!HS.npcs[slot].active || HS.npcs[slot].sprite_id != (uint8_t)SPR_PET_MILO) return;

    if (HS.mido_chase_wait > 0u) {
        HS.mido_chase_wait--;
        /* Glance toward Rowan while pausing */
        if (FP_PX(HS.hero_fx) < FP_PX(HS.npcs[slot].fx)) HS.npcs[slot].dir = (uint8_t)DIR_LEFT;
        else HS.npcs[slot].dir = (uint8_t)DIR_RIGHT;
        return;
    }

    tx_px = (int16_t)((int16_t)wtx * 16 + 8);
    ty_px = (int16_t)((int16_t)wty * 16 + 8);

    if (step_mido_move_toward(st, slot, tx_px, ty_px)) {
        step_mido_arrive(st, slot, act, wp_count);
    }
}

static void check_globe_landmark_triggers(HearthState *st, int16_t hx, int16_t hy) {
    const HearthGlobeLandmark *lm;
    int16_t px, py, ddx;
    int i;
#if defined(HEARTH_TARGET_SNES) || defined(SGDK_GCC)
    int16_t c4x, c4y;
#endif
    ST_UNUSED(st);

    if (HS.active_vehicle >= VEH_BALLOON || HS.hero_safe_frames != 0) return;
    if (HS.hero_vx == 0 && HS.hero_vy == 0) return;

#if defined(HEARTH_TARGET_SNES) || defined(SGDK_GCC)
    c4x = (int16_t)(hx >> 2);
    c4y = (int16_t)(hy >> 2);
    if (c4x == g_trig_cx && c4y == g_trig_cy) return;
    g_trig_cx = c4x;
    g_trig_cy = c4y;
#endif

    lm = HEARTH_GLOBE_LANDMARKS;
    for (i = 0; i < HEARTH_GLOBE_LANDMARK_COUNT; i++, lm++) {
        if (!lm->enterable || lm->dst_zone >= ZONE_COUNT) continue;
        px = (int16_t)(((int16_t)lm->tx << 4) + 8);
        ddx = WRAP_DELTA_X((int16_t)(hx - px));
        if (ddx <= -12 || ddx >= 12) continue;
        py = (int16_t)(((int16_t)lm->ty << 4) + 8);
        if (near_world_point_px(st, hx, hy, px, py, 12)) {
            request_zone_warp(st, lm->dst_zone, lm->dst_tx, lm->dst_ty);
            return;
        }
    }
}

static void check_local_portal_triggers(HearthState *st, int16_t hx, int16_t hy) {
    const HearthPortal *pt;
    int16_t tw, th, x0, y0, x1, y1;
    uint8_t mw, north_bg1;
    int i, pcnt;
    ST_UNUSED(st);

    if (HS.hero_vx == 0 && HS.hero_vy == 0) return;
    pcnt = (int)HS.active_portal_slots;
    if (pcnt == 0) return;
    mw = HS.map_w ? HS.map_w : (uint8_t)HEARTH_MAP_W;
    /* Automatic walk-in portal transitions (full-width edge rects, doorways, stairs & archways) */
    pt = HS.portals;
    for (i = 0; i < pcnt; i++, pt++) {
        if (!pt->active) continue;
        tw = (pt->tw > 0u) ? (int16_t)pt->tw : (int16_t)1;
        th = (pt->th > 0u) ? (int16_t)pt->th : (int16_t)1;
        x0 = (int16_t)((int16_t)pt->tx << 4);
        y0 = (int16_t)((int16_t)pt->ty << 4);
        x1 = (int16_t)(x0 + (tw << 4));
        y1 = (int16_t)(y0 + (th << 4));
        /* Fast reject BEFORE map_bg1 lookup (avoids software multiply per portal every frame on 65816!) */
        if (hx < x0 || hx >= x1 || hy < y0 || hy >= y1) continue;
        /* Exterior building doorstep directly south of T_WALL_DOOR / T_WINDMILL_DOOR:
         * trigger cleanly on the upper doorway threshold so walking past on the street never sucks you in. */
        if (tw == 1 && th == 1 && pt->ty > 0u) {
            north_bg1 = HS.map_bg1[(uint16_t)(pt->ty - 1u) * (uint16_t)mw + (uint16_t)pt->tx];
            if (north_bg1 == (uint8_t)T_WALL_DOOR || north_bg1 == (uint8_t)T_WINDMILL_DOOR) {
                x0 = (int16_t)(x0 + 2);
                x1 = (int16_t)(x1 - 2);
                y1 = (int16_t)(y0 + 11);
                if (hx < x0 || hx >= x1 || hy >= y1) continue;
            }
        }
        if ((HS.zone_id == ZONE_WHISPERING_WOODS && pt->dst_zone == ZONE_HOLLOW_GLADE &&
             HS.time_of_day == TOD_NIGHT && (HS.woods_shrines_mask & 7u) != 7u) ||
            (pt->req_stage > 0u && HS.story_stage < pt->req_stage)) {
            HS.hero_fy = TO_FP((int16_t)(y1 + 8));
            interact_portal(st, i);
            return;
        }
        request_zone_warp(st, pt->dst_zone, pt->dst_tx, pt->dst_ty);
        return;
    }
}

static void check_explore_triggers(HearthState *st) {
    int16_t hx = FP_PX(HS.hero_fx);
    int16_t hy = FP_PX(HS.hero_fy);
    ST_UNUSED(st);

    /* Age-5 Flashback trigger: walking east toward Mido sparks Shadow Grandmother cutscene! */
    if (HS.zone_id == ZONE_HAMLET && HS.story_stage == STORY_AGE5_FLASHBACK && !HS.flashback_triggered) {
        if (hx >= 14 * 16) {
            HS.flashback_triggered = true;
            hearth_start_cutscene(st, CUTSCENE_SHADOW_GRANDMA);
            return;
        }
    }

    if (HS.is_world_map) {
        check_globe_landmark_triggers(st, hx, hy);
        return;
    }

    check_local_portal_triggers(st, hx, hy);
}

static bool step_zone_warp(HearthState *st) {
    if (!st->warp_pending) return false;
    if (st->warp_fade < 15u) {
        st->warp_fade = (uint8_t)(st->warp_fade + 2u);
        if (st->warp_fade > 15u) {
            st->warp_fade = 15u;
        }
    } else {
        /* Previous scene has already presented a full pure-black frame (fade=15): swap zones invisibly! */
        uint8_t prev_zone = st->zone_id;
        hearth_enter_zone(st, st->warp_dst_zone, st->warp_dst_tx, st->warp_dst_ty);
        if ((prev_zone == ZONE_ALDERBROOK || prev_zone == ZONE_HOLLOW_GLADE) &&
            st->zone_id == ZONE_HAMLET && !st->flag_has_wand) {
            st->warp_pending = false;
            st->warp_fade = 15u;
            hearth_start_cutscene(st, CUTSCENE_PIP_REUNION);
            return true;
        }
        /* First-visit full-screen painted CG vistas for expanded Alderbrook landmarks! */
        if (st->zone_id == ZONE_ALDER_STATION && (st->alder_cg_seen_mask & 1u) == 0u) {
            st->warp_pending = false;
            st->warp_fade = 0;
            hearth_start_story_cg(st, 5u);
            return true;
        }
        if (st->zone_id == ZONE_ALDER_GRAVEYARD && (st->alder_cg_seen_mask & 2u) == 0u) {
            st->warp_pending = false;
            st->warp_fade = 0;
            hearth_start_story_cg(st, 6u);
            return true;
        }
        if (st->zone_id == ZONE_DEEP_WOODS && (st->alder_cg_seen_mask & 4u) == 0u) {
            st->warp_pending = false;
            st->warp_fade = 0;
            hearth_start_story_cg(st, 7u);
            return true;
        }
        if (st->zone_id == ZONE_MISTY_SWAMP && (st->alder_cg_seen_mask & 8u) == 0u) {
            st->warp_pending = false;
            st->warp_fade = 0;
            hearth_start_story_cg(st, 8u);
            return true;
        }
        st->warp_pending = false;
    }
    return true;
}

/* Classic JRPG Bed Nap Sequence: smooth fade-to-black -> sleepy lullaby jingle -> full restore -> fade-in */
static void step_bed_nap(HearthState *st) {
    uint8_t i;
    uint8_t cnt;
    if (st->nap_timer == 0u) return;
    st->nap_timer--;
    if (st->nap_timer >= 116u) {
        st->warp_fade = (uint8_t)(131u - st->nap_timer); /* 1..15 smooth fade-out */
        if (st->nap_timer == 116u) {
            push_sfx(st, SFX_SLEEP_JINGLE);
        }
    } else if (st->nap_timer >= 16u) {
        st->warp_fade = 15u; /* 100 frames (1.67s) peaceful dark screen for lullaby */
    } else if (st->nap_timer == 15u) {
        cnt = (st->party_count > 0u && st->party_count <= HEARTH_MAX_PARTY)
            ? st->party_count : 3u;
        for (i = 0u; i < cnt; i++) {
            st->party[i].hp = st->party[i].max_hp;
            st->party[i].mp = st->party[i].max_mp;
        }
        st->warp_fade = 15u;
    } else if (st->nap_timer > 0u) {
        st->warp_fade = st->nap_timer; /* 14..1 smooth fade-in */
    } else {
        st->warp_fade = 0u;
        spawn_burst(st, 5, FROM_FP(st->hero_fx), (int16_t)(FROM_FP(st->hero_fy) - 10), 12, 0, 4, false);
        spawn_ftext(st, FROM_FP(st->hero_fx), (int16_t)(FROM_FP(st->hero_fy) - 24), "Rested! HP/MP Full", 0, 4, true);
    }
}

/* ============================================================================
 * CAMERA & PPU FRAME PACKET BUILDER
 * ============================================================================ */
static void step_camera_override(HearthState *st) {
    if (st->cam_pan_frame < st->cam_pan_dur) {
        st->cam_pan_frame++;
        st->cam_fx = st->cam_start_fx + ((st->cam_target_fx - st->cam_start_fx) * st->cam_pan_frame) / st->cam_pan_dur;
        st->cam_fy = st->cam_start_fy + ((st->cam_target_fy - st->cam_start_fy) * st->cam_pan_frame) / st->cam_pan_dur;
    }
}

static void step_camera(HearthState *st) {
    int16_t w, mx, my, tx, ty;
    int16_t mw, mh;
    fp16_t gx, gy, dx, dy;

    if (HS.cam_override) {
        step_camera_override(st);
        return;
    }
    w = (HS.tuning.ppu_mode == PPU_SNES_256x224) ? (int16_t)256 : (int16_t)320;
    if (HS.is_world_map) {
        gx = WRAP_GLOBE_FP_X(HS.hero_fx - TO_FP(w >> 1));
        gy = HS.hero_fy - TO_FP(112);
        gy = FAST_WRAP_GLOBE_FP_Y(gy);
        dx = gx - HS.cam_fx;
        if (dx > (GLOBE_FP_W >> 1)) dx -= GLOBE_FP_W;
        else if (dx < -(GLOBE_FP_W >> 1)) dx += GLOBE_FP_W;
        dy = gy - HS.cam_fy;
        if (dy > (GLOBE_FP_H >> 1)) dy -= GLOBE_FP_H;
        else if (dy < -(GLOBE_FP_H >> 1)) dy += GLOBE_FP_H;
        if (dx != 0) {
            if (dx >= -16384 && dx <= 16383) HS.cam_fx = WRAP_GLOBE_FP_X(HS.cam_fx + (fp16_t)((int16_t)dx >> 3));
            else HS.cam_fx = WRAP_GLOBE_FP_X(HS.cam_fx + (dx >> 3));
        }
        if (dy != 0) {
            fp16_t ncy = (dy >= -16384 && dy <= 16383)
                ? (HS.cam_fy + (fp16_t)((int16_t)dy >> 3))
                : (HS.cam_fy + (dy >> 3));
            HS.cam_fy = FAST_WRAP_GLOBE_FP_Y(ncy);
        }
        return;
    }
    mw = (int16_t)(HS.map_w ? HS.map_w : (uint8_t)HEARTH_MAP_W);
    mh = (int16_t)(HS.map_h ? HS.map_h : (uint8_t)HEARTH_MAP_H);
    mx = (int16_t)(mw * 16 - w);
    my = (int16_t)(mh * 16 - 224);
    tx = (int16_t)(FP_PX(HS.hero_fx) - (w >> 1));
    if (tx < 0) tx = 0; else if (tx > mx) tx = mx;
    ty = (int16_t)(FP_PX(HS.hero_fy) - 112);
    if (ty < 0) ty = 0; else if (ty > my) ty = my;

    if (tx != FP_PX(HS.cam_fx) || ((uint8_t)HS.cam_fx) != 0u) {
        gx = TO_FP(tx);
        dx = gx - HS.cam_fx;
        if (dx != 0) HS.cam_fx += dx >> 3;
    }
    if (ty != FP_PX(HS.cam_fy) || ((uint8_t)HS.cam_fy) != 0u) {
        gy = TO_FP(ty);
        dy = gy - HS.cam_fy;
        if (dy != 0) HS.cam_fy += dy >> 3;
    }
}

static void emit_oam(
    HearthPpuPacket *p, int16_t x, int16_t y, uint8_t sprite_id,
    uint8_t frame, uint8_t dir, uint8_t flags,
    int16_t sx_fp, int16_t sy_fp, uint8_t aura, uint8_t layer,
    int16_t sort_y, uint16_t rot_deg
) {
    uint16_t idx;
#if defined(HEARTH_TARGET_SNES)
    (void)p; (void)sx_fp; (void)sy_fp; (void)aura; (void)rot_deg;
    idx = (uint16_t)g_hearth.ppu.oam_count;
    if (idx >= HEARTH_MAX_OAM) return;
    g_hearth.ppu.oam_count = (uint8_t)(idx + 1u);
    g_hearth.ppu.oam[idx].x = x;
    g_hearth.ppu.oam[idx].y = y;
    g_hearth.ppu.oam[idx].sort_y = sort_y;
    g_hearth.ppu.oam[idx].sprite_id = sprite_id;
    g_hearth.ppu.oam[idx].flags = (uint8_t)(
        flags |
        (((uint8_t)(dir & 3u)) << OAM_FLAG_DIR_SHIFT) |
        ((frame & 1u) ? OAM_FLAG_STEP_BIT : 0u) |
        ((frame != 0u) ? OAM_FLAG_WALK_BIT : 0u) |
        ((layer >= 2u) ? OAM_FLAG_LAYER2 : 0u)
    );
#else
    HearthOamSprite *o;
    idx = (uint16_t)p->oam_count;
    if (idx >= HEARTH_MAX_OAM) return;
    o = &p->oam[p->oam_count++];
    o->x = x;
    o->y = y;
    o->sprite_id = sprite_id;
    o->frame = frame;
    o->dir = dir;
    o->flags = flags;
    o->scale_x_fp = sx_fp;
    o->scale_y_fp = sy_fp;
    o->aura = aura;
    o->layer = layer;
    o->sort_y = sort_y;
    o->rot_deg = rot_deg;
#endif
}

static void emit_oam_std(
    HearthPpuPacket *p, int16_t x, int16_t y, uint8_t sprite_id,
    uint8_t frame, uint8_t dir, uint8_t flags, uint8_t layer, int16_t sort_y
) {
    uint16_t idx;
#if defined(HEARTH_TARGET_SNES)
    (void)p;
    idx = (uint16_t)g_hearth.ppu.oam_count;
    if (idx >= HEARTH_MAX_OAM) return;
    g_hearth.ppu.oam_count = (uint8_t)(idx + 1u);
    g_hearth.ppu.oam[idx].x = x;
    g_hearth.ppu.oam[idx].y = y;
    g_hearth.ppu.oam[idx].sort_y = sort_y;
    g_hearth.ppu.oam[idx].sprite_id = sprite_id;
    g_hearth.ppu.oam[idx].flags = (uint8_t)(
        flags |
        (((uint8_t)(dir & 3u)) << OAM_FLAG_DIR_SHIFT) |
        ((frame & 1u) ? OAM_FLAG_STEP_BIT : 0u) |
        ((frame != 0u) ? OAM_FLAG_WALK_BIT : 0u) |
        ((layer >= 2u) ? OAM_FLAG_LAYER2 : 0u)
    );
#else
    HearthOamSprite *o;
    idx = (uint16_t)p->oam_count;
    if (idx >= HEARTH_MAX_OAM) return;
    o = &p->oam[p->oam_count++];
    o->x = x;
    o->y = y;
    o->sprite_id = sprite_id;
    o->frame = frame;
    o->dir = dir;
    o->flags = flags;
    o->scale_x_fp = FP_ONE;
    o->scale_y_fp = FP_ONE;
    o->aura = AURA_NONE;
    o->layer = layer;
    o->sort_y = sort_y;
    o->rot_deg = 0;
#endif
}

#if defined(HEARTH_TARGET_SNES)
#define OAM_SET_IDX(p, idx, vx, vy, vsid, vfr, vdir, vfl, vsx, vsy, vaura, vlay, vsort, vrot) \
    do { \
        g_hearth.ppu.oam[(idx)].x = (vx); \
        g_hearth.ppu.oam[(idx)].y = (vy); \
        g_hearth.ppu.oam[(idx)].sort_y = (vsort); \
        g_hearth.ppu.oam[(idx)].sprite_id = (vsid); \
        g_hearth.ppu.oam[(idx)].flags = (uint8_t)((vfl) | \
            (((uint8_t)((vdir) & 3u)) << OAM_FLAG_DIR_SHIFT) | \
            (((vfr) & 1u) ? OAM_FLAG_STEP_BIT : 0u) | \
            (((vfr) != 0u) ? OAM_FLAG_WALK_BIT : 0u) | \
            (((vlay) >= 2u) ? OAM_FLAG_LAYER2 : 0u)); \
    } while (0)
#else
#define OAM_SET_IDX(p, idx, vx, vy, vsid, vfr, vdir, vfl, vsx, vsy, vaura, vlay, vsort, vrot) \
    do { \
        HearthOamSprite *_o = &(p)->oam[(idx)]; \
        _o->x = (vx); _o->y = (vy); _o->sprite_id = (vsid); \
        _o->frame = (vfr); _o->dir = (vdir); _o->flags = (vfl); \
        _o->scale_x_fp = (vsx); _o->scale_y_fp = (vsy); \
        _o->aura = (vaura); _o->layer = (vlay); \
        _o->sort_y = (vsort); _o->rot_deg = (vrot); \
    } while (0)
#endif

/* Single-expansion Layer-1 OAM pusher: keeps 65816 (816-tcc) stack frames tiny in all explore builders. */
static uint16_t push_explore_oam(
    HearthPpuPacket *p, uint16_t cnt, int16_t x, int16_t y,
    uint8_t sid, uint8_t fr, uint8_t dir, uint8_t fl, uint8_t aura, int16_t sort_y
) {
#if defined(HEARTH_TARGET_SNES)
    (void)p;
    (void)aura;
#endif
    if (cnt >= HEARTH_MAX_OAM) return cnt;
    OAM_SET_IDX(p, cnt, x, y, sid, fr, dir, fl, FP_ONE, FP_ONE, aura, 1, sort_y, 0);
    return (uint16_t)(cnt + 1u);
}

static void sort_ppu_oam(HearthPpuPacket *p, int16_t sort_cnt) {
    int16_t i, j, kv;
    HearthOamSprite tmp;
#if defined(HEARTH_TARGET_SNES)
    (void)p;
#endif

    if (sort_cnt < 2) return;
    for (i = 1; i < sort_cnt; i++) {
        kv = OAM_AT(i).sort_y;
        if (OAM_AT(i - 1).sort_y <= kv) continue;
        tmp = OAM_AT(i);
        j = i;
        while (j > 0 && OAM_AT(j - 1).sort_y > kv) {
            OAM_AT(j) = OAM_AT(j - 1);
            j--;
        }
        OAM_AT(j) = tmp;
    }
}

static uint16_t build_explore_ppu_enemies(
    const HearthState *st, HearthPpuPacket *p, uint16_t cnt, int16_t cx, int16_t cy, int16_t max_sx
) {
    int16_t i, sx, sy, ey, ecnt;
    const HearthFieldEnemy *e;
    uint8_t fl;
    bool globe;
    ST_UNUSED(st);
    ecnt = (int16_t)HS.active_enemy_slots;
    if (ecnt == 0) return cnt;
    globe = HS.is_world_map;
    e = HS.field_enemies;
    for (i = 0; i < ecnt && cnt < HEARTH_MAX_OAM; i++, e++) {
        int16_t bob = 0;
        if (!e->alive) continue;
        sx = (int16_t)(FP_PX(e->fx) - cx);
        if (globe) sx = WRAP_DELTA_X(sx);
        if (sx < -24 || sx > max_sx) continue;
        ey = FP_PX(e->fy);
        sy = (int16_t)(ey - cy);
        if (globe) sy = wrap_delta_y(sy);
        if (sy < -24 || sy > 248) continue;
        if (e->is_aquatic) {
            bob = (int16_t)(HEARTH_SIN64[((e->anim_frame >> 2) + (uint16_t)(i * 11)) & 63u] >> 6);
            fl = (uint8_t)((e->dir == DIR_RIGHT) ? OAM_FLAG_FLIP_X : 0);
        } else {
            fl = (uint8_t)(OAM_FLAG_SHADOW | ((e->dir == DIR_RIGHT) ? OAM_FLAG_FLIP_X : 0));
        }
        cnt = push_explore_oam(p, cnt, sx, (int16_t)(sy + bob), e->sprite_id,
            (uint8_t)((e->anim_frame >> 4) & 1u), e->dir, fl, AURA_NONE, sy);
    }
    return cnt;
}

static uint16_t build_explore_ppu_globe(
    const HearthState *st, HearthPpuPacket *p, int16_t cx, int16_t cy, int16_t max_sx
) {
    static const uint8_t FAUNA_REG_START[REGION_COUNT] = { 0u, 0u, 4u,  8u, 14u, 22u, 18u };
    static const uint8_t FAUNA_REG_END[REGION_COUNT]   = { 0u, 4u, 8u, 14u, 18u, 24u, 22u };
    int16_t i, sx, sy, sv, bob;
    uint16_t fc16 = (uint16_t)HS.frame_count;
    uint16_t cnt = 0u;
    uint8_t cur_reg = HS.world_region_id;
    uint8_t f_start, f_end, fdir, ffl;
    const HearthGlobeFauna *fa;
    ST_UNUSED(st);

    /* Hollow Oak Gateway Arch at Heartland (146, 216) */
    if (cur_reg == REGION_HEARTLAND) {
        sx = WRAP_DELTA_X((int16_t)((146 * 16 + 8) - cx));
        if (sx >= -24 && sx <= max_sx) {
            sy = wrap_delta_y((int16_t)((216 * 16 + 10) - cy));
            if (sy >= -24 && sy <= 248) {
                cnt = push_explore_oam(p, cnt, sx, sy, SPR_HOLLOW_OAK,
                    (uint8_t)((fc16 >> 5) & 1u), DIR_DOWN, OAM_FLAG_SHADOW, AURA_NONE, (int16_t)(sy - 4));
            }
        }
    }

    /* Proximity-Streamed Biome Fauna (O(region_count) instead of scanning all 24!) */
    f_start = (cur_reg < REGION_COUNT) ? FAUNA_REG_START[cur_reg] : 0u;
    f_end   = (cur_reg < REGION_COUNT) ? FAUNA_REG_END[cur_reg]   : 0u;
    if (f_start < f_end) {
        fa = &HEARTH_GLOBE_FAUNA[f_start];
        for (i = (int16_t)f_start; i < (int16_t)f_end && cnt < (uint16_t)(HEARTH_MAX_OAM - 12); i++, fa++) {
            sx = WRAP_DELTA_X((int16_t)((((int16_t)fa->tx << 4) + 8) - cx));
            if (sx < -24 || sx > (int16_t)(max_sx + 4)) continue;
            sy = wrap_delta_y((int16_t)((((int16_t)fa->ty << 4) + 8) - cy));
            if (sy < -20 || sy > 244) continue;
            sv = (int16_t)HEARTH_SIN64[((fc16 >> 2) + fa->phase) & 63u];
            bob = (int16_t)((sv + (sv << 1)) >> 7);
            sx = (int16_t)(sx + bob);
            if (bob < 0) {
                fdir = (uint8_t)DIR_LEFT;
                ffl = (uint8_t)(OAM_FLAG_SHADOW | OAM_FLAG_FLIP_X);
            } else {
                fdir = (uint8_t)DIR_RIGHT;
                ffl = (uint8_t)OAM_FLAG_SHADOW;
            }
            cnt = push_explore_oam(p, cnt, sx, sy, fa->sprite_id,
                (uint8_t)(((fc16 + fa->phase) >> 4) & 1u), fdir, ffl, AURA_NONE, sy);
        }
    }

    return build_explore_ppu_enemies(st, p, cnt, cx, cy, max_sx);
}

static uint16_t build_explore_ppu_zone_props(
    const HearthState *st, HearthPpuPacket *p, uint16_t cnt, int16_t cx, int16_t cy, int16_t max_sx
) {
    static const uint8_t p_tx[3] = {  8u, 15u, 34u };
    static const uint8_t p_ty[3] = { 15u, 16u, 15u };
    int16_t i, sx, sy, qtx, qty;
    uint16_t fc16 = (uint16_t)HS.frame_count;
    uint8_t npc_f = (uint8_t)((fc16 >> 5) & 1u);
    uint8_t c_spr, c_fr;
    ST_UNUSED(st);

    /* 1. Treasure Chest (emits dedicated SPR_CHEST_OPEN when opened!) */
    if (HS.chest.active) {
        sx = (int16_t)((int16_t)HS.chest.tx * 16 + 8 - cx);
        sy = (int16_t)((int16_t)HS.chest.ty * 16 + 12 - cy);
        if (sx >= -24 && sx <= max_sx && sy >= -24 && sy <= 248) {
            if ((HS.chests_opened_mask & (uint16_t)(1u << HS.chest.chest_bit)) != 0u) {
                c_spr = (uint8_t)SPR_CHEST_OPEN;
                c_fr = 1u;
            } else {
                c_spr = (uint8_t)SPR_CHEST;
                c_fr = 0u;
            }
            cnt = push_explore_oam(p, cnt, sx, sy, c_spr, c_fr, DIR_DOWN, OAM_FLAG_SHADOW, AURA_NONE, sy);
        }
    }

    /* 1b. Driftwood Cedar Planks along Timber Pier beach (uncollected) */
    if (HS.zone_id == ZONE_TIMBER_PIER && (HS.vehicle_unlocked_mask & VEH_MASK_RAFT) == 0u) {
        for (i = 0; i < 3 && cnt < HEARTH_MAX_OAM; i++) {
            if ((HS.planks_found_mask & (uint8_t)(1u << i)) != 0u) continue;
            sx = (int16_t)((int16_t)p_tx[i] * 16 + 8 - cx);
            sy = (int16_t)((int16_t)p_ty[i] * 16 + 10 - cy);
            if (sx >= -24 && sx <= max_sx && sy >= -24 && sy <= 248) {
                cnt = push_explore_oam(p, cnt, sx, sy, SPR_RAFT, npc_f, DIR_DOWN, OAM_FLAG_SHADOW, AURA_NONE, sy);
            }
        }
    }

    /* 1c. Golden Babana Stall prop in Oasis of Babana */
    if (HS.zone_id == ZONE_BABANA_OASIS) {
        sx = (int16_t)(11 * 16 + 8 - cx);
        sy = (int16_t)(11 * 16 + 12 - cy);
        if (sx >= -24 && sx <= max_sx && sy >= -24 && sy <= 248) {
            cnt = push_explore_oam(p, cnt, sx, sy, SPR_BABANA_STALL, npc_f, DIR_DOWN, OAM_FLAG_SHADOW, AURA_NONE, sy);
        }
    }

    /* 1d. Sparkling Side-Quest Ground Pickups (Whistle / Moon-Brie / Oasis Babana) */
    qtx = -1;
    qty = -1;
    if (HS.zone_id == ZONE_ALDERBROOK && HS.side_quests[0] == 1u) { qtx = 10; qty = 23; }
    else if (HS.zone_id == ZONE_WHISKERBURGH && HS.side_quests[3] == 1u) { qtx = 35; qty = 11; }
    else if (HS.zone_id == ZONE_BABANA_OASIS && HS.side_quests[4] == 1u) { qtx = 33; qty = 18; }
    if (qtx >= 0) {
        sx = (int16_t)(qtx * 16 + 8 - cx);
        sy = (int16_t)(qty * 16 + 10 - cy);
        if (((fc16 >> 3) & 3u) == 1u) sy = (int16_t)(sy - 2);
        if (sx >= -24 && sx <= max_sx && sy >= -24 && sy <= 248) {
            cnt = push_explore_oam(p, cnt, sx, sy, SPR_EMOTE_SPARK, npc_f, DIR_DOWN, OAM_FLAG_SHADOW, AURA_NONE, sy);
        }
    }

    /* 2. Idling Steam Locomotive on Alderbrook Mountain Rail Shelf */
    if (HS.has_locomotive) {
        sx = (int16_t)((int16_t)HS.loco_tx * 16 + 8 - cx);
        sy = (int16_t)((int16_t)HS.loco_ty * 16 + 10 - cy);
        if (sx >= -32 && sx <= (int16_t)(max_sx + 16) && sy >= -24 && sy <= 248) {
            cnt = push_explore_oam(p, cnt, sx, sy, SPR_LOCOMOTIVE, npc_f, DIR_RIGHT, OAM_FLAG_SHADOW, AURA_NONE, sy);
        }
    }

    return cnt;
}

static uint16_t build_explore_ppu_npcs_and_misc(
    const HearthState *st, HearthPpuPacket *p, uint16_t cnt, int16_t cx, int16_t cy, int16_t max_sx
) {
    int16_t i, sx, sy, ny;
    uint16_t fc16 = (uint16_t)HS.frame_count;
    uint8_t npc_f = (uint8_t)((fc16 >> 5) & 1u);
    uint8_t nflags, nframe, naura;
    ST_UNUSED(st);

    /* 3. Active Zone NPCs (suppress heart-aura sparkles until Hearthglass Pendant!) */
    {
        const HearthNpc *np = HS.npcs;
        int16_t ncnt = (int16_t)HS.active_npc_slots;
        for (i = 0; i < ncnt && cnt < HEARTH_MAX_OAM; i++, np++) {
            if (!np->active) continue;
            sx = (int16_t)(FP_PX(np->fx) - cx);
            if (sx < -24 || sx > max_sx) continue;
            sy = (int16_t)(FP_PX(np->fy) - cy);
            if (sy < -24 || sy > 248) continue;
            nflags = (uint8_t)OAM_FLAG_SHADOW;
            nframe = npc_f;
            if (np->sprite_id == (uint8_t)SPR_PET_MILO) {
                if (np->dir == (uint8_t)DIR_LEFT) nflags = (uint8_t)(nflags | OAM_FLAG_FLIP_X);
                if (HS.mido_chasing) {
                    nframe = (uint8_t)((fc16 >> 2) & 3u);
                    nflags = (uint8_t)(nflags | OAM_FLAG_WALK_BIT);
                    if ((nframe & 1u) != 0u) sy = (int16_t)(sy - 2);
                }
            }
            naura = HS.flag_has_heart_vessel ? np->aura : (uint8_t)AURA_NONE;
            cnt = push_explore_oam(p, cnt, sx, sy, np->sprite_id, nframe, np->dir, nflags, naura, sy);
        }
    }

    /* 4. Waystone */
    if (HS.has_waystone) {
        sx = (int16_t)((int16_t)HS.waystone_tx * 16 + 8 - cx);
        sy = (int16_t)((int16_t)HS.waystone_ty * 16 + 12 - cy);
        if (sx >= -24 && sx <= max_sx && sy >= -24 && sy <= 248) {
            cnt = push_explore_oam(p, cnt, sx, sy, SPR_WAYSTONE,
                (uint8_t)((fc16 >> 4) & 3u), DIR_DOWN, OAM_FLAG_SHADOW, AURA_NONE, sy);
        }
    }

    /* 5. Fishing Bobber when active */
    if (HS.mode == MODE_FISHING && HS.fishing.active) {
        if (HS.fishing.phase == FISH_PHASE_BITE_ALERT) ny = 3;
        else ny = (int16_t)((HEARTH_SIN64[(fc16 >> 2) & 63u] * 2) >> 7);
        sx = (int16_t)(HS.fishing.bobber_x - cx);
        sy = (int16_t)(HS.fishing.bobber_y + ny - cy);
        cnt = push_explore_oam(p, cnt, sx, sy, SPR_BOBBER,
            (uint8_t)((fc16 >> 3) & 1u), DIR_DOWN, 0u, AURA_NONE, sy);
    }

    return cnt;
}

static uint16_t build_explore_ppu_props_and_actors(
    HearthState *st, HearthPpuPacket *p, int16_t cx, int16_t cy, int16_t max_sx
) {
    uint16_t cnt;
    ST_UNUSED(st);

    /* Fast path for 256x192 Evertale Toroidal Globe (zero NPCs/chests/waystones/locomotive!) */
    if (HS.is_world_map) {
        return build_explore_ppu_globe(st, p, cx, cy, max_sx);
    }

    cnt = build_explore_ppu_zone_props(st, p, 0u, cx, cy, max_sx);
    cnt = build_explore_ppu_npcs_and_misc(st, p, cnt, cx, cy, max_sx);
    return build_explore_ppu_enemies(st, p, cnt, cx, cy, max_sx);
}

static void emit_heart_orb_oam(const HearthState *st, HearthPpuPacket *p, uint16_t idx, int16_t cx, int16_t cy) {
    int16_t ox = (int16_t)(HS.heart_orb.start_x + ((HS.heart_orb.end_x - HS.heart_orb.start_x) * HS.heart_orb.frame) / HS.heart_orb.duration);
    int16_t oy = (int16_t)(HS.heart_orb.start_y + ((HS.heart_orb.end_y - HS.heart_orb.start_y) * HS.heart_orb.frame) / HS.heart_orb.duration - sin_arc(HS.heart_orb.frame, HS.heart_orb.duration, 32));
    ST_UNUSED(st);
#if defined(HEARTH_TARGET_SNES)
    (void)p;
#endif
    OAM_SET_IDX(p, idx, (int16_t)(ox - cx), (int16_t)(oy - cy), SPR_HEART_ORB,
        (uint8_t)((((uint16_t)HS.frame_count) >> 2) & 1u), DIR_DOWN, 0, FP_ONE, FP_ONE, AURA_NONE, 2, 3000, 0);
}

static void emit_emote_oam(HearthPpuPacket *p, uint16_t idx, int16_t x, int16_t y, uint8_t emote) {
#if defined(HEARTH_TARGET_SNES)
    (void)p;
#endif
    OAM_SET_IDX(p, idx, x, y, emote, 0, DIR_DOWN, 0, FP_ONE, FP_ONE, AURA_NONE, 2, 2500, 0);
}

static uint16_t build_explore_ppu_layer2(
    HearthState *st, HearthPpuPacket *p, uint16_t cnt, int16_t cx, int16_t cy,
    int16_t hsx, int16_t hsy, int16_t psx, int16_t psy, int16_t max_sx
) {
    int16_t i, sx, sy;
    uint16_t rot2;
    const HearthFieldEnemy *e = HS.field_enemies;
    ST_UNUSED(st);
#if defined(HEARTH_TARGET_SNES)
    (void)p;
#endif

    if (HS.has_windmill) {
        if (HS.zone_id == ZONE_EVERTALE_WORLD) {
            /* Dual stacked-blade central windmill at Windmill Hamlet (156, 173..175) across all 4 platforms */
            sx = world_dx(st, (int16_t)(156 * 16 + 8), cx);
            if (sx >= -24 && sx <= max_sx) {
                sy = world_dy(st, (int16_t)(173 * 16 + 14), cy);
                if (sy >= -24 && sy <= 248 && cnt < HEARTH_MAX_OAM) {
                    OAM_SET_IDX(p, cnt, sx, sy, SPR_WINDMILL_BLADES, 0, DIR_DOWN, 0, FP_ONE, FP_ONE, AURA_NONE, 2, 2000,
                        HS.windmill_rot);
                    cnt++;
                }
                sy = world_dy(st, (int16_t)(175 * 16 + 4), cy);
                if (sy >= -24 && sy <= 248 && cnt < HEARTH_MAX_OAM) {
                    rot2 = (uint16_t)(HS.windmill_rot + 22u);
                    if (rot2 >= 360u) rot2 = (uint16_t)(rot2 - 360u);
                    OAM_SET_IDX(p, cnt, sx, sy, SPR_WINDMILL_BLADES, 0, DIR_DOWN, 0, FP_ONE, FP_ONE, AURA_NONE, 2, 2000,
                        rot2);
                    cnt++;
                }
            }
        } else {
            sx = (int16_t)(6 * 16 + 8 - cx);
            sy = (int16_t)(5 * 16 + 8 - cy);
            if (sx >= -24 && sx <= max_sx && sy >= -24 && sy <= 248 && cnt < HEARTH_MAX_OAM) {
                OAM_SET_IDX(p, cnt, sx, sy, SPR_WINDMILL_BLADES, 0, DIR_DOWN, 0, FP_ONE, FP_ONE, AURA_NONE, 2, 2000,
                    HS.windmill_rot);
                cnt++;
            }
        }
    }

    if (!HS.is_world_map && HS.active_npc_slots > 0u) {
        const HearthNpc *np = HS.npcs;
        int16_t ncnt = (int16_t)HS.active_npc_slots;
        for (i = 0; i < ncnt && cnt < HEARTH_MAX_OAM; i++, np++) {
            if (np->active && np->emote_frames > 0 && np->emote != 0) {
                emit_emote_oam(p, cnt++, (int16_t)(FP_PX(np->fx) - cx),
                    (int16_t)(FP_PX(np->fy) - 25 - cy), np->emote);
            }
        }
    }
    if (HS.active_enemy_slots > 0u) {
        int16_t ecnt = (int16_t)HS.active_enemy_slots;
        for (i = 0; i < ecnt && cnt < HEARTH_MAX_OAM; i++, e++) {
            if (e->alert_frames > 0 && e->alive) {
                emit_emote_oam(p, cnt++, world_dx(st, FP_PX(e->fx), cx),
                    (int16_t)(world_dy(st, FP_PX(e->fy), cy) - 26), SPR_EMOTE_BANG);
            }
        }
    }
    if (HS.mode == MODE_FISHING && HS.fishing.phase == FISH_PHASE_BITE_ALERT && cnt < HEARTH_MAX_OAM) {
        emit_emote_oam(p, cnt++, (int16_t)(HS.fishing.bobber_x - cx), (int16_t)(HS.fishing.bobber_y - 18 - cy), SPR_EMOTE_BANG);
    }
    if (HS.hero_emote_frames > 0 && HS.hero_emote != 0 && cnt < HEARTH_MAX_OAM) {
        emit_emote_oam(p, cnt++, hsx, (int16_t)(hsy - 26), HS.hero_emote);
    }
    if (HS.pip_visible && HS.pip_emote_frames > 0 && HS.pip_emote != 0 && cnt < HEARTH_MAX_OAM) {
        emit_emote_oam(p, cnt++, psx, (int16_t)(psy - 24), HS.pip_emote);
    }
    if (HS.heart_orb.active && cnt < HEARTH_MAX_OAM) {
        emit_heart_orb_oam(st, p, cnt++, cx, cy);
    }

    return cnt;
}

uint8_t hearth_compute_hero_pose(const HearthState *st) {
    uint16_t fc16 = (uint16_t)HS.frame_count;
    ST_UNUSED(st);
    if (HS.mode == MODE_BATTLE || HS.mode == MODE_BATTLE_VICTORY || HS.mode == MODE_BATTLE_DEFEAT) {
        const HearthBattleState *b = &HS.battle;
        if (HS.mode == MODE_BATTLE_VICTORY || b->phase == BPHASE_VICTORY_POSE) {
            return (uint8_t)HERO_POSE_BTL_VICTORY;
        }
        if (b->phase == BPHASE_DEFEAT_POSE ||
            (b->hero_flash_frames > 0u && b->phase == BPHASE_ENEMY_IMPACT)) {
            return (uint8_t)HERO_POSE_BTL_HURT;
        }
        if (b->phase == BPHASE_SERENADE) {
            return (uint8_t)HERO_POSE_BTL_CAST;
        }
        if (b->phase == BPHASE_HEARTBURST) {
            return (b->phase_timer < 38u) ? (uint8_t)HERO_POSE_BTL_CAST : (uint8_t)HERO_POSE_BTL_ATTACK;
        }
        if (b->active_slot == 0u) {
            if (b->phase == BPHASE_PARRY_COUNTER) {
                return (uint8_t)HERO_POSE_BTL_ATTACK;
            }
            if (b->phase == BPHASE_PLAYER_WINDUP || b->phase == BPHASE_PLAYER_LUNGE ||
                b->phase == BPHASE_PLAYER_IMPACT || b->phase == BPHASE_PLAYER_FOLLOWUP) {
                if (b->active_action >= 1u || b->vfx_kind == BVFX_HEAL_BLOOM ||
                    b->vfx_kind == BVFX_SOLAR_METEOR || b->vfx_kind == BVFX_STAR_BOLT ||
                    b->vfx_kind == BVFX_PRISM_NOVA || b->vfx_kind == BVFX_FLAME_WHEEL ||
                    b->vfx_kind == BVFX_LASER_BEAM) {
                    return (uint8_t)HERO_POSE_BTL_CAST;
                }
                return (uint8_t)HERO_POSE_BTL_ATTACK;
            }
        }
        return (uint8_t)HERO_POSE_BTL_READY;
    }
    if (HS.hero_anim_tick == 0u) {
        if ((fc16 & 0xFFu) >= 248u) return (uint8_t)HERO_POSE_BLINK;
        return (uint8_t)HERO_POSE_IDLE;
    }
    if (HS.hero_dashing) {
        return (((HS.hero_anim_tick >> 2) & 1u) != 0u)
            ? (uint8_t)HERO_POSE_DASH_B
            : (uint8_t)HERO_POSE_DASH_A;
    }
    return (uint8_t)((HS.hero_anim_tick >> 3) & 3u);
}

static uint16_t emit_pip_explore_oam(
    const HearthState *st, HearthPpuPacket *p, uint16_t cnt, int16_t psx, int16_t psy
) {
    int16_t bob, psx_fp, psy_fp;
    uint8_t pframe, pfl;
    ST_UNUSED(st);
#if defined(HEARTH_TARGET_SNES)
    (void)p;
#endif
    if (!HS.pip_visible || cnt >= HEARTH_MAX_OAM) return cnt;
    psx_fp = FP_ONE;
    psy_fp = FP_ONE;
    pframe = 0u;
    bob = FROM_FP(HS.pip_hop_z_fp);
    if (bob < 0) bob = 0;
    if (HS.pip_squash_frames > 0u) {
        pframe = 2u;
        psx_fp = 292;
        psy_fp = 216;
    } else if (bob >= 2) {
        pframe = 1u;
        psx_fp = 232;
        psy_fp = 284;
    }
    pfl = (uint8_t)(OAM_FLAG_SHADOW | ((HS.pip_dir == DIR_LEFT) ? OAM_FLAG_FLIP_X : 0));
    OAM_SET_IDX(p, cnt, psx, (int16_t)(psy - bob), SPR_PIP,
        pframe, HS.pip_dir, pfl,
        psx_fp, psy_fp, AURA_NONE, 1, psy, 0);
    (void)psx_fp;
    (void)psy_fp;
    return (uint16_t)(cnt + 1u);
}

static void update_explore_interact_prompt(HearthState *st, int16_t cx, int16_t cy) {
#if defined(HEARTH_TARGET_SNES) || defined(SGDK_GCC)
    int16_t c4x, c4y;
    ST_UNUSED(st);

    if (HS.mode != MODE_EXPLORE || HS.dialogue.active || HS.atlas_open) return;

    c4x = (int16_t)(FP_PX(HS.hero_fx) >> 3);
    c4y = (int16_t)(FP_PX(HS.hero_fy) >> 3);
    if ((HS.mido_chasing || c4x != g_int_cx || c4y != g_int_cy ||
         HS.hero_dir != g_int_dir || HS.map_revision != g_int_rev) &&
        ((((uint8_t)HS.frame_count) & (HS.is_world_map ? 7u : 3u)) == 2u || HS.map_revision != g_int_rev)) {
        g_int_cx  = c4x;
        g_int_cy  = c4y;
        g_int_dir = HS.hero_dir;
        g_int_rev = HS.map_revision;
        g_int_hit = find_interactable(st, &g_int_ox, &g_int_oy, &g_int_lbl);
    }
    if (g_int_hit >= 0) {
        HP.interact_active = true;
        HP.interact_x = HS.is_world_map ? WRAP_DELTA_X((int16_t)(g_int_ox - cx)) : (int16_t)(g_int_ox - cx);
        HP.interact_y = HS.is_world_map ? wrap_delta_y((int16_t)(g_int_oy - cy)) : (int16_t)(g_int_oy - cy);
        HP.interact_label = g_int_lbl;
    }
#else
    int16_t ix = 0, iy = 0;
    const char *ilbl = NULL;
    ST_UNUSED(st);

    if (HS.mode != MODE_EXPLORE || HS.dialogue.active || HS.atlas_open) return;
    if (find_interactable(st, &ix, &iy, &ilbl) >= 0) {
        HP.interact_active = true;
        HP.interact_x = world_dx(st, ix, cx);
        HP.interact_y = world_dy(st, iy, cy);
        HP.interact_label = ilbl;
    }
#endif
}

static void build_explore_ppu_oam(HearthState *st, HearthPpuPacket *p) {
    int16_t cx = HP.cam_x, cy = HP.cam_y;
    int16_t max_sx = (int16_t)(HP.width + 24);
    int16_t hsx, hsy, psx, psy, raft_bob;
    uint16_t fc16 = (uint16_t)HS.frame_count;
    uint16_t cnt, layer1_cnt;
    uint8_t wf;

    cnt = build_explore_ppu_props_and_actors(st, p, cx, cy, max_sx);

    /* Hero (Rowan, Layer 1) + Active Vehicle Vessel on Globe */
    hsx = world_dx(st, FP_PX(HS.hero_fx), cx);
    hsy = world_dy(st, FP_PX(HS.hero_fy), cy);
    raft_bob = 0;
    if (HS.is_world_map && HS.active_vehicle >= VEH_RAFT) {
        raft_bob = (int16_t)((HEARTH_SIN64[(fc16 >> 2) & 63u] * 2) >> 7);
        if (HS.active_vehicle >= VEH_BALLOON) raft_bob = (int16_t)(raft_bob - 8);
        cnt = push_explore_oam(p, cnt, hsx, (int16_t)(hsy + 4 + raft_bob), SPR_RAFT,
            (uint8_t)((fc16 >> 4) & 1u), HS.hero_dir, OAM_FLAG_SHADOW, AURA_NONE, (int16_t)(hsy - 1));
    }
    wf = hearth_compute_hero_pose(st);
    HS.hero_pose = wf;
    if ((HS.hero_safe_frames == 0 || (HS.hero_safe_frames & 4u) == 0u) && cnt < HEARTH_MAX_OAM) {
        OAM_SET_IDX(p, cnt, hsx, (int16_t)(hsy + raft_bob), SPR_HERO, wf, HS.hero_dir, OAM_FLAG_SHADOW,
            HS.hero_dashing ? 264 : FP_ONE, HS.hero_dashing ? 250 : FP_ONE,
            AURA_NONE, 1, hsy, 0);
        cnt++;
    }

    /* Pip Grounded Bouncy Garden-Gnome Companion (Mr. Drippy squash-and-stretch hops!) */
    psx = world_dx(st, FP_PX(HS.pip_fx), cx);
    psy = world_dy(st, FP_PX(HS.pip_fy), cy);
    cnt = emit_pip_explore_oam(st, p, cnt, psx, psy);

    layer1_cnt = cnt;
    cnt = build_explore_ppu_layer2(st, p, cnt, cx, cy, hsx, hsy, psx, psy, max_sx);
    HP.oam_count = (uint8_t)cnt;
    sort_ppu_oam(p, (int16_t)layer1_cnt);
    update_explore_interact_prompt(st, cx, cy);
}

static void build_battle_ppu_oam(HearthState *st, HearthPpuPacket *p) {
    const HearthBattleState *b = &HS.battle;
    uint16_t fc16 = (uint16_t)HS.frame_count;
    uint8_t ei;
    uint8_t hpose = hearth_compute_hero_pose(st);
    HS.hero_pose = hpose;

    if (b->active_slot != 0) {
        int16_t wx = b->wizard_back_x;
        uint8_t wpose = (HS.mode == MODE_BATTLE_VICTORY || b->phase == BPHASE_VICTORY_POSE)
            ? (uint8_t)HERO_POSE_BTL_VICTORY
            : ((b->phase == BPHASE_SERENADE || b->phase == BPHASE_HEARTBURST)
                ? (uint8_t)HERO_POSE_BTL_CAST : (uint8_t)HERO_POSE_BTL_READY);
        if (b->phase == BPHASE_HEARTBURST && b->phase_timer < 42u) {
            wx = (int16_t)(wx + 12);
        }
        emit_oam_std(p, wx, b->wizard_back_y, SPR_HERO,
            wpose, DIR_RIGHT, OAM_FLAG_SHADOW, 1, b->wizard_back_y);
    }

    if (b->phase != BPHASE_SWAP_ARC) {
        const HearthPartyMember *actor = &HS.party[b->active_slot];
        uint8_t hflags = (uint8_t)(OAM_FLAG_SHADOW | ((b->hero_flash_frames > 0) ? OAM_FLAG_FLASH_WHITE : 0));
        uint8_t aframe;
        if (actor->sprite_id == SPR_HERO) {
            aframe = hpose;
        } else if ((b->phase >= BPHASE_PLAYER_WINDUP && b->phase <= BPHASE_PLAYER_RETURN) ||
                   b->phase == BPHASE_PARRY_COUNTER || b->phase == BPHASE_HEARTBURST) {
            aframe = (uint8_t)((fc16 >> 2) & 1u);
        } else {
            aframe = (uint8_t)((fc16 >> 4) & 1u);
        }
        /* Dynamic hardware H-flip for spinning dashes, tornado sweeps, sky flips, and cross-up strikes */
        if (b->phase == BPHASE_PLAYER_LUNGE) {
            if ((b->active_anim == MANIM_SPIN_DASH || b->active_anim == MANIM_CYCLONE_SWEEP) &&
                ((b->phase_timer & 2u) != 0u)) {
                hflags = (uint8_t)(hflags | OAM_FLAG_FLIP_X);
            } else if (b->active_anim == MANIM_METEOR_LEAP && b->phase_timer < 18u &&
                       ((b->phase_timer & 4u) != 0u)) {
                hflags = (uint8_t)(hflags | OAM_FLAG_FLIP_X);
            } else if (b->active_anim == MANIM_POUNCE_FLURRY &&
                       b->selected_enemy < b->enemy_count &&
                       b->hero_x > b->enemies[b->selected_enemy].home_x) {
                hflags = (uint8_t)(hflags | OAM_FLAG_FLIP_X);
            }
        } else if (b->phase == BPHASE_PLAYER_IMPACT) {
            if (b->active_anim == MANIM_POUNCE_FLURRY &&
                b->selected_enemy < b->enemy_count &&
                b->hero_x > b->enemies[b->selected_enemy].home_x) {
                hflags = (uint8_t)(hflags | OAM_FLAG_FLIP_X);
            }
        } else if (b->phase == BPHASE_PLAYER_FOLLOWUP) {
            if (b->phase_timer < 10u && ((b->phase_timer & 2u) != 0u)) {
                hflags = (uint8_t)(hflags | OAM_FLAG_FLIP_X);
            }
        }
        emit_oam(p, b->hero_x, b->hero_y, actor->sprite_id,
            aframe, DIR_RIGHT, hflags,
            b->hero_scale_x_fp, b->hero_scale_y_fp,
            b->hero_guarding ? AURA_RADIANT_COURAGE : AURA_NONE, 1, b->hero_y, 0);
    }

    for (ei = 0; ei < b->enemy_count; ei++) {
        const HearthBattleEnemy *e = &b->enemies[ei];
        uint8_t eflags;
        if (!e->alive) {
            /* Enemy Defeat Dissolve: shuddering white vaporize shimmer over 26 frames! */
            if (e->dying_frames > 0u && ((e->dying_frames & 2u) != 0u)) {
                uint8_t dt = (uint8_t)(26u - e->dying_frames);
                int16_t dx = (int16_t)(e->home_x + (((e->dying_frames & 4u) != 0u) ? 2 : -2));
                int16_t dy = (int16_t)(e->home_y - (int16_t)(dt >> 2));
                int16_t sx = (int16_t)(FP_ONE - (int16_t)(dt * 5));
                int16_t sy = (int16_t)(FP_ONE + (int16_t)(dt * 3));
                if (sx < 80) sx = 80;
                emit_oam(p, dx, dy, e->sprite_id, 0u, DIR_LEFT, OAM_FLAG_FLASH_WHITE,
                    sx, sy, AURA_NONE, 1, e->home_y, 0);
            }
            continue;
        }
        eflags = (uint8_t)(OAM_FLAG_SHADOW | ((e->flash_frames > 0) ? OAM_FLAG_FLASH_WHITE : 0));
        emit_oam(p, e->x, e->y, e->sprite_id,
            (uint8_t)((e->anim_frame >> 4) & 1u), DIR_LEFT, eflags,
            e->scale_x_fp, e->scale_y_fp,
            e->charmed ? AURA_RADIANT_COURAGE : (e->staggered ? AURA_HOLLOW_FEAR : AURA_NONE),
            1, e->y, 0);
        if (e->charmed) {
            int16_t hbob = (int16_t)((HEARTH_SIN64[(fc16 * 3u) & 63u] * 3) >> 7);
            emit_oam_std(p, e->x, (int16_t)(e->y - 26 + hbob), SPR_EMOTE_HEART,
                0u, DIR_DOWN, 0u, 2, (int16_t)(e->y + 12));
        }
    }

    sort_ppu_oam(p, (int16_t)HP.oam_count);
}

static void build_intro_ppu_oam(HearthState *st, HearthPpuPacket *p) {
    /* Painted anime CG plates fill the viewport across Web, SDL2, Genesis, and SNES;
       keep OAM clear during MODE_INTRO so sprites never obscure the artwork. */
    (void)st;
    (void)p;
}

static uint8_t resolve_active_bgm(const HearthState *st) {
    (void)st;
    if (HS.mode == MODE_INTRO) return HS.intro.bgm_id;
    if (HS.mode == MODE_TITLE || HS.mode == MODE_CREDITS) return (uint8_t)BGM_TITLE;
    if (HS.mode == MODE_SAVE_MENU && HS.save_menu_return_mode == (uint8_t)MODE_TITLE) return (uint8_t)BGM_TITLE;
    if (HS.mode == MODE_BATTLE) return HS.battle.is_boss_battle ? (uint8_t)BGM_BOSS : (uint8_t)BGM_BATTLE;
    if (HS.mode == MODE_BATTLE_VICTORY) return (uint8_t)BGM_VICTORY;
    return HS.bgm_id;
}

static void build_ppu_packet(HearthState *st) {
    HearthPpuPacket *p = &HS.ppu;

    HP.width = (HS.tuning.ppu_mode == PPU_SNES_256x224) ? (uint16_t)256 : (uint16_t)320;
    HP.height = 224;
    HP.oam_limit = 64;
    HP.frame_count = HS.frame_count;
    HP.mode = HS.mode;
    HP.zone_id = HS.zone_id;
    HP.map_w = HS.map_w ? HS.map_w : (uint8_t)HEARTH_MAP_W;
    HP.map_h = HS.map_h ? HS.map_h : (uint8_t)HEARTH_MAP_H;
    HP.globe_w = (uint16_t)HEARTH_GLOBE_W;
    HP.globe_h = (uint16_t)HEARTH_GLOBE_H;
    HP.world_region_id = HS.world_region_id;
    HP.active_vehicle = HS.active_vehicle;
    HP.vehicle_unlocked_mask = HS.vehicle_unlocked_mask;
    HP.atlas_open = HS.atlas_open;
    HP.designer_mode_enabled = (HEARTH_DESIGNER_MODE != 0);
    HP.show_version_enabled = (HEARTH_SHOW_VERSION != 0);
    HP.is_world_map = HS.is_world_map;
    HP.terrain_pal_id = HS.terrain_pal_id;
    HP.bgm_id = resolve_active_bgm(st);
    HP.time_of_day = HS.time_of_day;
    HP.tod_phase = HS.tod_phase;
    HP.zone_is_dark = HS.zone_is_dark;
    HP.has_mountain_vista = HS.has_mountain_vista;
    HP.has_outdoor_tod = HS.has_outdoor_tod;
    HP.zone_banner_frames = HS.zone_banner_frames;
    HP.zone_name = HS.is_world_map
        ? HEARTH_REGION_NAMES[(HS.world_region_id < REGION_COUNT) ? HS.world_region_id : 0u]
        : HEARTH_ZONE_NAMES[(HS.zone_id < ZONE_COUNT) ? HS.zone_id : 1u];
#if defined(HEARTH_TARGET_SNES)
    HP.objective_text = NULL;
#else
    HP.objective_text = hearth_get_objective_text(st);
#endif
    HP.cam_x = FP_PX(HS.cam_fx);
    HP.cam_y = FP_PX(HS.cam_fy);
    HP.shake_x = (HS.shake_frames > 0) ? (int8_t)hearth_prng_range(&HS.prng, -(int16_t)HS.shake_intensity, (int16_t)HS.shake_intensity) : 0;
    HP.shake_y = (HS.shake_frames > 0) ? (int8_t)hearth_prng_range(&HS.prng, -(int16_t)HS.shake_intensity, (int16_t)HS.shake_intensity) : 0;
    if (HS.mode == MODE_INTRO) HP.fade_level = HS.intro.fade;
    else HP.fade_level = HS.warp_fade;
    HP.flash_level = HS.flash_level;
    HP.title_intro_tick = HS.title_intro_tick;
    HP.hitstop_active = (HS.hitstop_frames > 0);
    HP.oam_count = 0;
    HP.interact_active = false;

    if (HS.mode == MODE_INTRO || HS.mode == MODE_TITLE || HS.mode == MODE_CREDITS ||
        HS.mode == MODE_PAUSE_MENU ||
        (HS.mode == MODE_SAVE_MENU && HS.save_menu_return_mode == (uint8_t)MODE_TITLE)) {
        build_intro_ppu_oam(st, p);
    } else if (HS.mode != MODE_BATTLE && HS.mode != MODE_BATTLE_VICTORY && HS.mode != MODE_BATTLE_DEFEAT) {
        build_explore_ppu_oam(st, p);
    } else {
        build_battle_ppu_oam(st, p);
    }
}

/* ============================================================================
 * MASTER 60Hz ENTRY POINT
 * ============================================================================ */
const HearthPpuPacket *hearth_step_60hz(HearthState *st, uint16_t pad_bits) {
    uint16_t just_pressed;
    int i;

    HP.sfx_count = 0;
    just_pressed = (uint16_t)(pad_bits & (uint16_t)(~HS.prev_pad));
    HS.prev_pad = pad_bits;
    HS.frame_count++;
    if ((((uint16_t)HS.frame_count) & 1u) != 0u) {
        HS.windmill_rot++;
        if (HS.windmill_rot >= 360u) HS.windmill_rot = 0u;
    }

    if (HS.shake_frames > 0) HS.shake_frames--;
    if (HS.flash_level > 0) HS.flash_level--;
    if (HS.zone_banner_frames > 0) HS.zone_banner_frames--;

    if (HS.hitstop_frames > 0) {
        HS.hitstop_frames--;
        build_ppu_packet(st);
        return &HP;
    }

    step_fx_pools(st);

    if (HS.hero_emote_frames > 0) HS.hero_emote_frames--; else HS.hero_emote = 0;
    if (HS.pip_emote_frames > 0) HS.pip_emote_frames--; else HS.pip_emote = 0;
    if (!HS.is_world_map && HS.active_npc_slots > 0u) {
        HearthNpc *np = HS.npcs;
        int ncnt = (int)HS.active_npc_slots;
        for (i = 0; i < ncnt; i++, np++) {
            if (np->emote_frames > 0) np->emote_frames--; else np->emote = 0;
        }
    }

    /* Smooth zone transition & bed nap fade-out / fade-in */
    if (HS.warp_pending) {
        step_zone_warp(st);
        build_ppu_packet(st);
        return &HP;
    } else if (HS.nap_timer > 0u) {
        step_bed_nap(st);
        build_ppu_packet(st);
        return &HP;
    } else if (HS.warp_fade > 0) {
        HS.warp_fade = (HS.warp_fade >= 2u) ? (uint8_t)(HS.warp_fade - 2u) : 0u;
    }

    /* Advance story play-time clock (60 frames = 1 sec -> minutes) */
    if (!HS.designer_sandbox &&
        (HS.mode == MODE_EXPLORE || HS.mode == MODE_CUTSCENE || HS.mode == MODE_BATTLE ||
         HS.mode == MODE_SHOP || HS.mode == MODE_FISHING)) {
        HS.play_frame_acc++;
        if (HS.play_frame_acc >= 60u) {
            HS.play_frame_acc = 0u;
            HS.play_secs_rem++;
            if (HS.play_secs_rem >= 60u) {
                HS.play_secs_rem = 0u;
                if (HS.play_minutes < 5999u) HS.play_minutes++;
            }
        }
    }

    switch (HS.mode) {
        case MODE_INTRO:
            step_intro_cutscene(st, just_pressed);
            break;

        case MODE_TITLE: {
            frame_title_camera(st);

            if (HS.title_intro_tick < (uint8_t)HEARTH_TITLE_INTRO_DONE) {
                if (HS.title_intro_tick == 0u) {
                    push_sfx(st, SFX_TITLE_WHOOSH);
                }
                HS.title_intro_tick++;
                if (HS.title_intro_tick == (uint8_t)HEARTH_TITLE_INTRO_CHIME) {
                    push_sfx(st, SFX_TITLE_CHIME);
                }
                if ((just_pressed & (PAD_A | PAD_START | PAD_B)) && HS.title_intro_tick >= 12u) {
                    HS.title_intro_tick = (uint8_t)HEARTH_TITLE_INTRO_DONE;
                    HS.title_phase = (uint8_t)TITLE_PHASE_PRESS_START;
                }
                break;
            }

            if (HS.title_phase == (uint8_t)TITLE_PHASE_PRESS_START) {
                if (just_pressed & (PAD_A | PAD_START)) {
                    HS.title_phase = (uint8_t)TITLE_PHASE_MENU;
                    HS.title_cursor = 0u;
                    push_sfx(st, SFX_CONFIRM);
                }
                break;
            }

            if (just_pressed & PAD_B) {
                HS.title_phase = (uint8_t)TITLE_PHASE_PRESS_START;
                push_sfx(st, SFX_CANCEL);
                break;
            }
#if HEARTH_DESIGNER_MODE
            /* 0=Start New Game, 1=Load Game, 2=Explore Evertale, 3=Credits */
            if (just_pressed & (PAD_UP | PAD_LEFT)) {
                HS.title_cursor = (uint8_t)((HS.title_cursor + 3u) & 3u);
                push_sfx(st, SFX_CURSOR);
            } else if (just_pressed & (PAD_DOWN | PAD_RIGHT)) {
                HS.title_cursor = (uint8_t)((HS.title_cursor + 1u) & 3u);
                push_sfx(st, SFX_CURSOR);
            } else if (just_pressed & (PAD_A | PAD_START)) {
                if (HS.title_cursor == 0u) hearth_start_story(st);
                else if (HS.title_cursor == 1u) hearth_open_save_menu(st, true, (uint8_t)MODE_TITLE);
                else if (HS.title_cursor == 2u) hearth_start_sandbox(st);
                else hearth_open_credits(st);
            }
#else
            /* 0=Start New Game, 1=Load Game, 2=Credits */
            if (HS.title_cursor > 2u) HS.title_cursor = 0u;
            if (just_pressed & (PAD_UP | PAD_LEFT)) {
                HS.title_cursor = (uint8_t)((HS.title_cursor + 2u) % 3u);
                push_sfx(st, SFX_CURSOR);
            } else if (just_pressed & (PAD_DOWN | PAD_RIGHT)) {
                HS.title_cursor = (uint8_t)((HS.title_cursor + 1u) % 3u);
                push_sfx(st, SFX_CURSOR);
            } else if (just_pressed & (PAD_A | PAD_START)) {
                if (HS.title_cursor == 0u) hearth_start_story(st);
                else if (HS.title_cursor == 1u) hearth_open_save_menu(st, true, (uint8_t)MODE_TITLE);
                else hearth_open_credits(st);
            }
#endif
            break;
        }

        case MODE_SAVE_MENU: {
            if (HS.save_menu_msg_frames > 0u) {
                HS.save_menu_msg_frames--;
                if (HS.save_menu_msg_frames == 0u) {
                    HS.save_menu_msg_kind = 0u;
                    if (!HS.save_menu_is_load) {
                        HS.mode = HS.save_menu_return_mode;
                        break;
                    }
                }
            }
            if (just_pressed & (PAD_UP | PAD_LEFT)) {
                HS.save_menu_cursor = (uint8_t)((HS.save_menu_cursor + (uint8_t)HEARTH_SAVE_SLOTS - 1u) % (uint8_t)HEARTH_SAVE_SLOTS);
                push_sfx(st, SFX_CURSOR);
            } else if (just_pressed & (PAD_DOWN | PAD_RIGHT)) {
                HS.save_menu_cursor = (uint8_t)((HS.save_menu_cursor + 1u) % (uint8_t)HEARTH_SAVE_SLOTS);
                push_sfx(st, SFX_CURSOR);
            } else if (just_pressed & (PAD_B | PAD_X)) {
                HS.mode = HS.save_menu_return_mode;
                HS.save_menu_msg_frames = 0u;
                HS.save_menu_msg_kind = 0u;
                push_sfx(st, SFX_CANCEL);
            } else if (just_pressed & (PAD_A | PAD_START)) {
                uint8_t sl = HS.save_menu_cursor;
                if (sl < (uint8_t)HEARTH_SAVE_SLOTS) {
                    if (HS.save_menu_is_load) {
                        if (HS.save_slots[sl].valid) {
                            HS.save_req_kind = (uint8_t)SAVE_REQ_LOAD;
                            HS.save_req_slot = sl;
                            HS.save_menu_msg_kind = 3u;
                            HS.save_menu_msg_frames = 20u;
                            push_sfx(st, SFX_CONFIRM);
                        } else {
                            HS.save_menu_msg_kind = 2u; /* Empty slot */
                            HS.save_menu_msg_frames = 45u;
                            push_sfx(st, SFX_CANCEL);
                        }
                    } else {
                        /* Record live summary immediately & signal host to persist packed HearthSaveSlot */
                        HS.save_slots[sl].valid = 1u;
                        HS.save_slots[sl].zone_id = HS.zone_id;
                        HS.save_slots[sl].hero_level = (HS.hero_level > 0u) ? HS.hero_level : 1u;
                        HS.save_slots[sl].story_stage = HS.story_stage;
                        HS.save_slots[sl].guilders = HS.guilders;
                        HS.save_slots[sl].play_minutes = HS.play_minutes;
                        HS.save_req_kind = (uint8_t)SAVE_REQ_WRITE;
                        HS.save_req_slot = sl;
                        HS.save_menu_msg_kind = 1u; /* Saved! */
                        HS.save_menu_msg_frames = 48u;
                        push_sfx(st, SFX_HEAL);
                    }
                }
            }
            break;
        }

        case MODE_CREDITS: {
            uint16_t spd = ((pad_bits & (PAD_DOWN | PAD_A)) != 0u) ? 3u : 1u;
            HS.credits_scroll = (uint16_t)(HS.credits_scroll + spd);
            if (HS.credits_scroll > 1400u || (just_pressed & (PAD_B | PAD_START | PAD_X))) {
                hearth_return_to_title(st);
            }
            break;
        }

        case MODE_EXPLORE: {
            if (HS.hero_safe_frames > 0) HS.hero_safe_frames--;
            if (HS.dialogue.active) {
                step_dialogue(st, just_pressed);
            } else if (HS.atlas_open) {
                if (just_pressed & (PAD_SELECT | PAD_B | PAD_START)) {
                    HS.atlas_open = false;
                    push_sfx(st, SFX_CANCEL);
                } else if (just_pressed & PAD_X) {
                    hearth_open_pause_menu(st);
                    break;
                } else if (!HS.designer_sandbox && HS.is_world_map && (just_pressed & (PAD_Y | PAD_A))) {
                    /* World Map Story Mode Save (disabled in towns & dungeons away from Waystones!) */
                    hearth_open_save_menu(st, false, (uint8_t)MODE_EXPLORE);
                }
#if HEARTH_DESIGNER_MODE
                else if (HS.designer_sandbox) {
                    if (just_pressed & PAD_LEFT) {
                        HS.atlas_cursor = (uint8_t)((HS.atlas_cursor + REGION_COUNT - 1u) % REGION_COUNT);
                        push_sfx(st, SFX_CURSOR);
                    } else if (just_pressed & PAD_RIGHT) {
                        HS.atlas_cursor = (uint8_t)((HS.atlas_cursor + 1u) % REGION_COUNT);
                        push_sfx(st, SFX_CURSOR);
                    } else if (just_pressed & PAD_A) {
                        hearth_designer_warp_region(st, HS.atlas_cursor);
                    } else if ((just_pressed & (PAD_UP | PAD_DOWN | PAD_Y | PAD_L | PAD_R)) && HS.is_world_map) {
                        hearth_designer_cycle_vehicle(st);
                    }
                }
#endif
            } else {
                if (just_pressed & (PAD_SELECT | PAD_START)) {
                    HS.atlas_open = true;
                    HS.atlas_cursor = HS.world_region_id;
                    push_sfx(st, SFX_CURSOR);
                    break;
                }
                if (just_pressed & PAD_X) {
                    hearth_open_pause_menu(st);
                    break;
                }
                /* Classic JRPG Sprint Toggle & Double-Tap Dash (2-key 8-way diagonal running on any keyboard/pad!) */
                if (HS.dash_tap_timer > 0u) HS.dash_tap_timer--;
                if (HS.dpad_tap_timer > 0u) HS.dpad_tap_timer--;
                {
                    uint16_t dpad_now  = (uint16_t)(pad_bits & (PAD_UP | PAD_DOWN | PAD_LEFT | PAD_RIGHT));
                    uint16_t dpad_edge = (uint16_t)(just_pressed & (PAD_UP | PAD_DOWN | PAD_LEFT | PAD_RIGHT));
                    uint16_t dpad_held = (uint16_t)((pad_bits & (uint16_t)(~just_pressed)) & (PAD_UP | PAD_DOWN | PAD_LEFT | PAD_RIGHT));
                    if (dpad_edge != 0u && dpad_held == 0u) {
                        if (HS.dpad_tap_timer > 0u && ((uint8_t)dpad_edge & HS.dpad_tap_mask) != 0u) {
                            HS.dpad_sprint = true;
                            HS.dpad_tap_timer = 0u;
                            HS.dpad_idle_frames = 0u;
                        } else {
                            HS.dpad_tap_mask  = (uint8_t)dpad_now;
                            HS.dpad_tap_timer = 14u;
                        }
                    }
                }
                if (just_pressed & PAD_B) {
                    if (HS.dash_tap_timer > 0u) {
                        HS.auto_dash = !HS.auto_dash;
                        HS.dpad_sprint = false;
                        HS.dash_tap_timer = 0u;
                        push_sfx(st, SFX_CURSOR);
                        spawn_ftext(st, FP_PX(HS.hero_fx), (int16_t)(FP_PX(HS.hero_fy) - 22),
                            HS.auto_dash ? "AUTO-RUN ON" : "AUTO-RUN OFF", 3, 11, false);
                    } else {
                        HS.dash_tap_timer = 18u;
                    }
                } else if ((pad_bits & PAD_B) != 0u && HS.dash_tap_timer > 0u && HS.dash_tap_timer <= 10u) {
                    /* Holding B >= 8 frames is a normal hold-dash, not a tap -> disarm double-tap window */
                    HS.dash_tap_timer = 0u;
                }
                if (just_pressed & PAD_Y) {
#if HEARTH_DESIGNER_MODE
                    if (HS.designer_sandbox && HS.is_world_map) {
                        hearth_designer_cycle_vehicle(st);
                    } else
#endif
                    {
                        HS.auto_dash = !HS.auto_dash;
                        HS.dpad_sprint = false;
                        HS.dash_tap_timer = 0u;
                        push_sfx(st, SFX_CURSOR);
                        spawn_ftext(st, FP_PX(HS.hero_fx), (int16_t)(FP_PX(HS.hero_fy) - 22),
                            HS.auto_dash ? "AUTO-RUN ON" : "AUTO-RUN OFF", 3, 11, false);
                    }
                }
                step_hero_movement(st, pad_bits);
                if (HS.is_world_map) update_globe_region_streaming(st, true);
                step_pip_follower(st);
                step_mido_chase(st);
                step_field_enemies(st, true);
                if (HS.mode == MODE_EXPLORE) check_explore_triggers(st);
                if (HS.mode == MODE_EXPLORE && !HS.warp_pending && !HS.dialogue.active) {
                    if (just_pressed & PAD_A) try_interact(st);
                    if (just_pressed & (PAD_L | PAD_R)) {
                        uint8_t pcnt = (HS.party_count > 0u && HS.party_count <= HEARTH_MAX_PARTY) ? HS.party_count : 3u;
                        if (just_pressed & PAD_L) {
                            HS.active_slot = (HS.active_slot == 0u) ? (uint8_t)(pcnt - 1u) : (uint8_t)(HS.active_slot - 1u);
                        } else {
                            HS.active_slot = (uint8_t)(HS.active_slot + 1u);
                            if (HS.active_slot >= pcnt) HS.active_slot = 0u;
                        }
                        push_sfx(st, SFX_CURSOR);
                    }
                    /* Shared 1024-step outdoor day/night cycle across World Map & all outdoor towns/villages
                     * (56 frames/step = ~16m full cycle). Paused indoors or when HS.tod_locked is true. */
                    if (HS.has_outdoor_tod && !HS.tod_locked) {
                        HS.day_subtick++;
                        if (HS.day_subtick >= 56u) {
                            HS.day_subtick = 0u;
                            HS.tod_phase = (uint16_t)((HS.tod_phase + 1u) & 1023u);
                            HS.time_of_day = (uint8_t)(HS.tod_phase >> 8);
                            if (HS.zone_id == ZONE_ALDERBROOK ||
                                HS.zone_id == ZONE_WHISPERING_WOODS ||
                                HS.zone_id == ZONE_HOLLOW_GLADE ||
                                HS.zone_id == ZONE_DEEP_WOODS) {
                                HS.terrain_pal_id = tod_to_mountain_pal(HS.time_of_day);
                            }
                            HS.zone_is_dark = tod_phase_is_dark(HS.tod_phase);
                        }
                    }
                }
            }
#if !defined(HEARTH_TARGET_SNES)
            if (HS.zone_id == ZONE_HOLLOW_GLADE &&
                (HS.ch1_step >= 6u || HS.story_stage >= STORY_EVERTALE_AWAKENED) &&
                ((HS.frame_count & 15u) == 0u)) {
                /* Warm golden fireflies drifting gently out of the glowing Great Hollow Oak portal */
                int16_t px = (int16_t)(21 * 16 + 8 + hearth_prng_range(&HS.prng, -28, 28));
                int16_t py = (int16_t)(11 * 16 + hearth_prng_range(&HS.prng, -18, 12));
                spawn_particle(st, 3, px, py, hearth_prng_range(&HS.prng, -12, 12),
                    hearth_prng_range(&HS.prng, -24, -8), 58, 2, 3, 14, false);
            } else if (HS.zone_id == ZONE_ALDER_GRAVEYARD && ((HS.frame_count & 15u) == 0u)) {
                /* Drifting spectral graveyard will-o'-wisps & creeping cold ground mist */
                int16_t px = (int16_t)(FP_PX(HS.cam_fx) + hearth_prng_range(&HS.prng, 16, 304));
                int16_t py = (int16_t)(FP_PX(HS.cam_fy) + hearth_prng_range(&HS.prng, 48, 212));
                if ((HS.frame_count & 16u) == 0u) {
                    spawn_particle(st, 3, px, py, hearth_prng_range(&HS.prng, -14, 14),
                        hearth_prng_range(&HS.prng, -22, -6), 60, 2, 3, 15, false);
                } else {
                    spawn_particle(st, 0, px, py, hearth_prng_range(&HS.prng, -22, -8),
                        hearth_prng_range(&HS.prng, -4, 4), 52, 2, 0, 14, false);
                }
            } else if (HS.zone_id == ZONE_MISTY_SWAMP && ((HS.frame_count & 15u) == 0u)) {
                /* Swamp fireflies & rising bubbling-mud ripples */
                int16_t px = (int16_t)(FP_PX(HS.cam_fx) + hearth_prng_range(&HS.prng, 16, 304));
                int16_t py = (int16_t)(FP_PX(HS.cam_fy) + hearth_prng_range(&HS.prng, 28, 200));
                if ((HS.frame_count & 16u) == 0u) {
                    spawn_particle(st, 3, px, py, hearth_prng_range(&HS.prng, -18, 18),
                        hearth_prng_range(&HS.prng, -26, -8), 52, 2, 3, 15, false);
                } else {
                    spawn_particle(st, 0, px, py, hearth_prng_range(&HS.prng, -6, 6),
                        hearth_prng_range(&HS.prng, -20, -10), 26, 2, 0, 12, false);
                }
            } else if (HS.zone_id == ZONE_DEEP_WOODS && ((HS.frame_count & 15u) == 0u)) {
                /* Twin Silverfall waterfall mist sparkles + autumn leaves */
                if ((HS.frame_count & 16u) == 0u) {
                    int16_t wx = ((HS.frame_count & 32u) == 0u) ? 280 : 440;
                    int16_t wy = (int16_t)(13 * 16 + hearth_prng_range(&HS.prng, -12, 16));
                    spawn_particle(st, 3, (int16_t)(wx + hearth_prng_range(&HS.prng, -20, 20)), wy,
                        hearth_prng_range(&HS.prng, -18, 18), hearth_prng_range(&HS.prng, -34, -14),
                        34, 2, 3, 12, false);
                } else {
                    int16_t px = (int16_t)(FP_PX(HS.cam_fx) + hearth_prng_range(&HS.prng, 16, 304));
                    int16_t py = (int16_t)(FP_PX(HS.cam_fy) + hearth_prng_range(&HS.prng, 40, 200));
                    spawn_particle(st, 0, px, py, hearth_prng_range(&HS.prng, -40, -14),
                        hearth_prng_range(&HS.prng, 28, 60), 58, 2, 0, 5, false);
                }
            } else if (HS.has_mountain_vista && ((HS.frame_count & 31u) == 0u)) {
                int16_t px = (int16_t)(FP_PX(HS.cam_fx) + hearth_prng_range(&HS.prng, 16, 304));
                int16_t py = (int16_t)(FP_PX(HS.cam_fy) + hearth_prng_range(&HS.prng, 40, 200));
                if (HS.time_of_day == TOD_NIGHT) {
                    spawn_particle(st, 3, px, py, hearth_prng_range(&HS.prng, -24, 24),
                        hearth_prng_range(&HS.prng, -32, -8), 54, 2, 0, 8, false);
                } else {
                    spawn_particle(st, 0, px, py, hearth_prng_range(&HS.prng, -42, -14),
                        hearth_prng_range(&HS.prng, 28, 62), 60, 2, 0,
                        ((HS.frame_count & 32u) != 0u) ? 15 : 5, false);
                }
            } else if (HS.is_world_map && ((HS.frame_count & 15u) == 0u)) {
                int16_t sx_p = hearth_prng_range(&HS.prng, 16, 304);
                int16_t sy_p = hearth_prng_range(&HS.prng, 16, 204);
                if (HS.world_region_id == REGION_FROSTMERE) {
                    spawn_particle(st, 0, sx_p, sy_p, hearth_prng_range(&HS.prng, -28, 12),
                        hearth_prng_range(&HS.prng, 34, 64), 48, 2, 3, 12, true);
                } else if (HS.world_region_id == REGION_VOLCANO) {
                    spawn_particle(st, 3, sx_p, sy_p, hearth_prng_range(&HS.prng, -20, 20),
                        hearth_prng_range(&HS.prng, -56, -24), 40, 2, 3, 10, true);
                } else if (HS.world_region_id == REGION_AETHERIS) {
                    spawn_particle(st, 3, sx_p, sy_p, hearth_prng_range(&HS.prng, -16, 16),
                        hearth_prng_range(&HS.prng, -32, 16), 36, 2, 3, 15, true);
                } else if (HS.world_region_id == REGION_DESERT) {
                    spawn_particle(st, 0, sx_p, sy_p, hearth_prng_range(&HS.prng, 38, 72),
                        hearth_prng_range(&HS.prng, -10, 14), 34, 2, 3, 11, true);
                }
            }
#endif
            /* Subtle, wide fishing-spot water ripples spread across the front of the platform */
            if (HS.fish_spot.active && !HS.is_world_map) {
                uint16_t fphase = (uint16_t)(HS.frame_count & 127u);
                if (fphase == 0u || fphase == 58u) {
                    int16_t fx = (int16_t)(((int16_t)HS.fish_spot.tx + (int16_t)HS.fish_spot.cast_dx) * 16 + 8);
                    int16_t fy = (int16_t)(((int16_t)HS.fish_spot.ty + (int16_t)HS.fish_spot.cast_dy) * 16 + 8);
                    int16_t spread = (fphase == 0u) ? -10 : 10;
                    int16_t wobble = (int16_t)(((HS.frame_count >> 7) & 1u) ? 3 : -3);
                    if (HS.fish_spot.cast_dx != 0) {
                        fx = (int16_t)(fx + wobble);
                        fy = (int16_t)(fy + spread);
                    } else {
                        fx = (int16_t)(fx + spread);
                        fy = (int16_t)(fy + wobble);
                    }
                    if (fphase == 0u) {
                        /* Slow wide ripple ring + single subtle skimming surface glint (SNES/Genesis visible) */
                        spawn_particle(st, 2, fx, fy, 0, 0, 56, 3, 1, 14, false);
                        spawn_particle(st, 3, fx, fy, (int16_t)((wobble > 0) ? 55 : -55), 0, 20, 3, 1, 14, false);
                    } else {
                        /* Offset gentle secondary ripple ring on opposite side of the fishing zone */
                        spawn_particle(st, 2, fx, fy, 0, 0, 52, 3, 3, 15, false);
                    }
                }
            }
            step_camera(st);
            break;
        }

        case MODE_CUTSCENE:
            step_pip_follower(st);
            step_cutscene(st, just_pressed);
            step_camera(st);
            break;

        case MODE_SHOP:
            step_shop(st, just_pressed);
            break;

        case MODE_PAUSE_MENU:
            step_pause_menu(st, just_pressed);
            break;

        case MODE_FISHING:
            step_fishing(st, pad_bits, just_pressed);
            step_camera(st);
            break;

        case MODE_BATTLE:
            step_battle(st, just_pressed);
            break;

        case MODE_BATTLE_VICTORY:
        case MODE_BATTLE_DEFEAT:
            if (just_pressed & (PAD_A | PAD_START)) {
                bool won_ironfang = (HS.mode == MODE_BATTLE_VICTORY && HS.battle.encounter_preset == ENCOUNTER_IRONFANG_BOSS);
                HS.battle.active = false;
                HS.hero_safe_frames = 90;
                push_sfx(st, SFX_CONFIRM);
                if (won_ironfang) {
                    hearth_start_cutscene(st, CUTSCENE_IRONFANG_VICTORY);
                } else {
                    HS.mode = MODE_EXPLORE;
                }
            } else if (just_pressed & PAD_B) {
                hearth_start_battle(st, HS.battle.encounter_preset, HS.battle.biome, -1);
            }
            break;
    }

    build_ppu_packet(st);
    return &HP;
}
