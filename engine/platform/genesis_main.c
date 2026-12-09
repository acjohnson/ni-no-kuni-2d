/* ============================================================================
 * genesis_main.c — Project Hearth Sega Genesis / Mega Drive Host (SGDK v2.11)
 *
 * Full playable 16-bit Sega Genesis VDP + Hardware SAT + SN76489 PSG host:
 *   - Procedural 4bpp VRAM terrain metatiles (BG_A ground + BG_B canopies)
 *   - Procedural 4bpp 16x16 hardware sprites (column-major 2x2 SAT entries)
 *   - True 64x64 hardware plane scrolling with incremental tile streaming
 *   - Non-scrolling Hardware WINDOW plane for Title, HUD, Dialogue & Battle UI
 *   - Decaying 4-channel SN76489 PSG driver (Pastoral/Battle BGM + crisp SFX)
 *
 * Build via top-level Makefile (implicit Docker SGDK v2.11):
 *   make genesis   -> build/genesis/hearth.bin (and out/rom.bin)
 * ============================================================================ */

#include <genesis.h>
#include "hearth_core.h"
#include "cinema_cg_rom.h"
#define HEARTH_USE_PREBAKED_ROWAN 1
#include "hearth_hero24.h"
#include "rowan_gen_rom.h"
#define HEARTH_INCLUDE_GENESIS_TERRAIN 1
#include "hearth_terrain_rom.h"
#define HEARTH_INCLUDE_GENESIS_BATTLE_BG 1
#include "battle_bg_rom.h"
#include "atlas_gen_rom.h"
#include "menu_art_rom.h"
#include "genesis_audio.h"

/* Placed statically in Sega Genesis 64KB 68000 Work RAM (zero malloc!) */
static HearthState g_hearth;
static HearthSaveSlot g_gen_save_buf;
static HearthSaveSummary g_gen_save_sum;
static u8 g_boot_stage = 0u;

#define GEN_SRAM_SLOT_STRIDE 256u

static void gen_sram_read_slot(u8 slot, HearthSaveSlot *out) {
    u8 *dst = (u8 *)out;
    u32 base = (u32)slot * GEN_SRAM_SLOT_STRIDE;
    SYS_disableInts();
    /* Leave SRAM read-only enabled (0x03 at $A130F1): ROM is <2MB so $200000 never overlaps ROM,
     * keeping write-protect active while ensuring emulators/MiSTer keep sram.on=1 for .srm flush! */
    SRAM_enableRO();
    for (u16 i = 0u; i < (u16)sizeof(HearthSaveSlot); i++) {
        dst[i] = SRAM_readByte(base + (u32)i);
    }
    SYS_enableInts();
}

static void gen_sram_write_slot(u8 slot, const HearthSaveSlot *in) {
    const u8 *src = (const u8 *)in;
    u32 base = (u32)slot * GEN_SRAM_SLOT_STRIDE;
    SYS_disableInts();
    SRAM_enable();
    for (u16 i = 0u; i < (u16)sizeof(HearthSaveSlot); i++) {
        SRAM_writeByte(base + (u32)i, src[i]);
    }
    SRAM_enableRO();
    SYS_enableInts();
}

static void gen_sram_load_all(void) {
    for (u8 slot = 0u; slot < (u8)HEARTH_SAVE_SLOTS; slot++) {
        gen_sram_read_slot(slot, &g_gen_save_buf);
        hearth_save_peek_summary(&g_gen_save_buf, &g_gen_save_sum);
        hearth_save_set_summary(&g_hearth, slot, &g_gen_save_sum);
    }
}

static void gen_service_save_req(void) {
    if (g_hearth.save_req_kind == (u8)SAVE_REQ_NONE) return;
    u8 req  = g_hearth.save_req_kind;
    u8 slot = g_hearth.save_req_slot;
    g_hearth.save_req_kind = (u8)SAVE_REQ_NONE;
    if (slot >= (u8)HEARTH_SAVE_SLOTS) return;
    if (req == (u8)SAVE_REQ_WRITE) {
        hearth_save_pack(&g_hearth, &g_gen_save_buf);
        gen_sram_write_slot(slot, &g_gen_save_buf);
        hearth_save_peek_summary(&g_gen_save_buf, &g_gen_save_sum);
        hearth_save_set_summary(&g_hearth, slot, &g_gen_save_sum);
    } else if (req == (u8)SAVE_REQ_LOAD) {
        gen_sram_read_slot(slot, &g_gen_save_buf);
        if (!hearth_save_unpack(&g_hearth, &g_gen_save_buf)) {
            g_hearth.save_menu_msg_kind   = 4u;
            g_hearth.save_menu_msg_frames = 90u;
        }
    }
}

static void upload_palettes_to_cram(void);
static void upload_zone_pal0_to_cram(u8 pal_id, u8 terrain_pal3, u16 tod_phase, u8 has_outdoor_tod, TransferMethod tm);

/* ============================================================================
 * VRAM TILE INDEX ALLOCATION (Strictly below SGDK 64x64 HSCROLL=1344 & SAT=1376!)
 *   Chrono/Mana 4bpp BG terrain (<=535t + 1 atmosphere mote): 16..551  (536 tiles)
 *   UI boxes + fishing gauge + battle lock badges:            552..575 (24 tiles)
 *   16x16 Hardware Sprites (61 slots x 4 tiles):              576..819 (244 tiles)
 *   Opaque 5x7 ASCII Font (64 glyphs):                        820..883 (64 tiles)
 *   Shared Full-Screen/Vista Block (mutually exclusive):      884..1243 (360 tiles)
 *     - Boot Splashes (40t) / Battle BG (360t) / Cinema CG upper (<=264t)
 *     - Disjoint Alpine Vista (176t: 884..1059) + World Atlas (184t: 1060..1243)
 *   Tall 16x24 Sprites (Rowan + 13 Adult NPCs x 6):           1244..1327 (84 tiles)
 *   32x32 Dialogue Portrait (16 tiles, strictly < 1344!):     1328..1343 (16 tiles)
 * ============================================================================ */
/* Pin strictly to tile 16 (0x0200) independent of SGDK LEGACY_FONT_LOCATION so tiles
 * 16..1343 (0x0200..0xA7FF) NEVER overlap 64x64 HSCROLL (0xA800 = 1344) or SAT (0xAC00 = 1376)! */
#define VRAM_BG_BASE       16u
#define VRAM_BG_CAPACITY   536u
#define VRAM_BG_MOTE_TILE  ((u16)(VRAM_BG_BASE + GEN_CHRONO_TILE_COUNT))
#define VRAM_UI_BASE       ((u16)(VRAM_BG_BASE + VRAM_BG_CAPACITY))
#define VRAM_SPR_BASE      ((u16)(VRAM_UI_BASE + 24u))
#define VRAM_FONT_BASE     ((u16)(VRAM_SPR_BASE + 244u))
/* Reclaim dead 16x16 slots for tall-only NPCs (31..35 = 20t, 37..39 = 12t) for lowercase ASCII 96..126! */
#define VRAM_FONT_EXT_A    ((u16)(VRAM_SPR_BASE + SPR_NPC_TOWNSFOLK * 4u)) /* 20 tiles: ASCII 96..115 ('`'..'s') */
#define VRAM_FONT_EXT_B    ((u16)(VRAM_SPR_BASE + SPR_NPC_TESSA * 4u))     /* 11 tiles: ASCII 116..126 ('t'..'~') */
#define VRAM_CG_BASE          ((u16)(VRAM_FONT_BASE + 64u))  /* 884..1243 (360 tiles): CG upper / Battle / Vista / Atlas / Menu */
#define VRAM_VISTA_BASE       VRAM_CG_BASE                   /* 884..1059 (176 tiles: Alpine Parallax Vista = 163 tiles) */
#define VRAM_ATLAS_BASE       VRAM_CG_BASE                   /* 884..1102 (219 tiles: 512x384 Organic ROM Evertale Atlas) */
#define VRAM_MENU_BASE        VRAM_CG_BASE                   /* 884..940  (57 tiles: Grandia x Lunar Menu Icons & Brass Chrome) */
#define VRAM_MENU_CHROME      ((u16)(VRAM_MENU_BASE + MENU_ART_CHROME_BASE))
#define VRAM_MENU_WM_BASE     ((u16)(VRAM_MENU_BASE + MENU_ART_TILE_COUNT)) /* 941..1008 (68t: Diagonal PROJECT HEARTH watermark) */
#define VRAM_MENU_FONT        ((u16)(VRAM_CG_BASE + 264u))   /* 1148..1242 (95t: Transparent drop-shadow Pause Menu ASCII font) */
#define VRAM_ALDER_ATLAS_BASE ((u16)(VRAM_CG_BASE + 176u))   /* 1060..1243 (184 tiles: 181-tile Alderbrook Atlas, DISJOINT from Vista!) */
#define VRAM_TALL_SPR_BASE    ((u16)(VRAM_CG_BASE + 360u))
#define VRAM_PORTRAIT_BASE ((u16)(VRAM_TALL_SPR_BASE + 84u)) /* 1328..1343: 16 tiles (32x32 PAL0/PAL1 dialogue & menu portrait) */

/* Nestable VDP bulk-upload guard: blanks active display (keeping VDP VInt bit 5 enabled!)
 * so CPU tile/plane/CRAM uploads run at full VDP FIFO bandwidth with zero partial-frame flash,
 * while SGDK's _VINT + gen_vint_psg_cb (which never touch VDP control/data ports) keep the
 * 60.00Hz YM2612 + PSG sequencer ticking uninterrupted across every zone/house/cutscene load! */
#define GEN_VDP_WINDOW_ADDR 0xB000u
#define GEN_VDP_BGB_ADDR    0xC000u
#define GEN_VDP_BGA_ADDR    0xE000u

static u8 g_vdp_bulk_depth = 0u;
static volatile u8 g_port_hint_active = 0u; /* 0=off, 1=Dialogue PAL0@line159, 2=PauseMenu PAL1@line175, 3=Dialogue H-INT 1-frame warm-up */
static u8 g_port_hint_pid = 0u;
static u16 g_port_pal_out[16];
static volatile u8 g_port_pend_dirty  = 0u;
static volatile u8 g_port_pend_enable = 0u;
static volatile u8 g_port_pend_pid    = 0u;
static u16 g_port_pal_pend[16];
static volatile u8 g_win_vpos_pend    = 0u; /* 0=none, 1=Top3, 2=Bot8 */
static u16 g_ui_stage[28u * 64u];           /* 3.5KB WRAM staging buffer for atomic VBlank BG_A/WINDOW DMA */
static void gen_set_portrait_hint(u8 enable, u8 pid);
static void gen_stage_portrait_hint(u8 enable, u8 pid);

static volatile u8 g_title_hint_active = 0u;
static volatile u8 g_title_hint_px = 0u;
static volatile u8 g_title_hint_cur = 0u;
static volatile u8 g_title_hint_stage = 0u;
static u16 g_title_r1_on  = 0x8174u;
static u16 g_title_r1_off = 0x8134u;
static void gen_set_title_curtain_hint(u8 px);

static void gen_vdp_begin_bulk(void) {
    if (g_vdp_bulk_depth == 0u) {
        g_port_pend_dirty = 0u;
        g_win_vpos_pend = 0u;
        if (g_port_hint_active) {
            gen_set_portrait_hint(0u, 0u);
        }
        if (g_title_hint_active) {
            gen_set_title_curtain_hint(0u);
        }
        VDP_waitDMACompletion();
        VDP_setEnable(FALSE);
        VDP_setAutoInc(2);
    }
    g_vdp_bulk_depth++;
}

static void gen_vdp_end_bulk(void) {
    if (g_vdp_bulk_depth > 0u) {
        g_vdp_bulk_depth--;
        if (g_vdp_bulk_depth == 0u) {
            VDP_waitDMACompletion();
            VDP_setAutoInc(2);
            VDP_setEnable(TRUE);
        }
    }
}

static u8 g_bgb_meta_used[32][4];

static void gen_clear_plane(VDPPlane plane) {
    VDP_clearPlane(plane, TRUE);
    VDP_setAutoInc(2);
    if (plane == BG_B) {
        hearth_memset(g_bgb_meta_used, 0, sizeof(g_bgb_meta_used));
    }
}

/* Master 64-color BGR333 CRAM target & smooth hardware fade engine.
 * All gameplay palette writes update g_cram_target[] and emit fade-scaled
 * colors from g_cram_out[] (static DMA-safe buffer) so entering/exiting homes,
 * zones, battles, and cinema scenes fades smoothly to/from pure black with zero
 * visible mis-scrolled tiles, stale sprites, or VRAM reload artifacts! */
static u16 g_cram_target[64];
static u16 g_cram_out[64];
static u8  g_fade_level = 15u;       /* 0 = full bright .. 15 = pure black */
static u8  g_cram_dirty_black = 1u;  /* 1 = force CRAM flush even at fade 15 */
static u8  g_gen_local_fade = 0u;    /* Host-side smooth fade-in for non-portal transitions */
static u8  g_gen_cram_white_lock = 0u; /* 1 = hold live CRAM at pure white 0x0EEE during Title zoom handoff */

static u8 gen_fade_to_bright8(u8 fade) {
    if (fade >= 15u) return 0u;
    if (fade == 0u) return 8u;
    return (u8)(((u16)(15u - fade) * 8u + 7u) / 15u);
}

static u16 gen_scale_bgr333(u16 bgr, u8 bright8) {
    if (bright8 >= 8u) return bgr;
    if (bright8 == 0u) return 0u;
    {
        u16 r = (u16)((((bgr >> 1) & 7u) * (u16)bright8 + 3u) >> 3);
        u16 g = (u16)((((bgr >> 5) & 7u) * (u16)bright8 + 3u) >> 3);
        u16 b = (u16)((((bgr >> 9) & 7u) * (u16)bright8 + 3u) >> 3);
        if (r > 7u) r = 7u;
        if (g > 7u) g = 7u;
        if (b > 7u) b = 7u;
        return (u16)((b << 9) | (g << 5) | (r << 1));
    }
}

static void gen_set_cram_target(u16 start, const u16 *src, u16 count, TransferMethod tm) {
    u8 bright = gen_fade_to_bright8(g_fade_level);
    if ((u16)(start + count) > 64u) return;
    for (u16 i = 0u; i < count; i++) {
        u16 c = src[i];
        g_cram_target[start + i] = c;
        g_cram_out[start + i] = g_gen_cram_white_lock ? 0x0EEEu : gen_scale_bgr333(c, bright);
    }
    if (!g_gen_cram_white_lock && bright == 0u && !g_cram_dirty_black && tm == DMA_QUEUE) {
        return;
    }
    PAL_setColors(start, &g_cram_out[start], count, tm);
}

static void gen_apply_fade_level(u8 fade, TransferMethod tm) {
    u8 bright;
    if (fade > 15u) fade = 15u;
    if (fade == g_fade_level && !(fade == 15u && g_cram_dirty_black)) return;
    g_fade_level = fade;
    bright = gen_fade_to_bright8(fade);
    for (u16 i = 0u; i < 64u; i++) {
        g_cram_out[i] = gen_scale_bgr333(g_cram_target[i], bright);
    }
    if (g_port_hint_active && g_port_hint_pid >= 1u && g_port_hint_pid <= ROM_PORTRAIT_COUNT) {
        const uint16_t *psrc = GEN_PORTRAIT_PALS[g_port_hint_pid - 1u];
        for (u16 i = 0u; i < 16u; i++) {
            g_port_pal_out[i] = gen_scale_bgr333(psrc[i], bright);
        }
    }
    if (g_port_pend_dirty && g_port_pend_enable && g_port_pend_pid >= 1u && g_port_pend_pid <= ROM_PORTRAIT_COUNT) {
        const uint16_t *psrc = GEN_PORTRAIT_PALS[g_port_pend_pid - 1u];
        for (u16 i = 0u; i < 16u; i++) {
            g_port_pal_pend[i] = gen_scale_bgr333(psrc[i], bright);
        }
    }
    if (g_port_hint_active == 2u || (g_port_pend_dirty && g_port_pend_enable == 2u)) {
        PAL_setColors(0, g_cram_out, 16, tm);
        PAL_setColors(32, &g_cram_out[32], 32, tm);
    } else {
        PAL_setColors(0, g_cram_out, 64, tm);
    }
    g_cram_dirty_black = 0u;
}

/* Zero-CRAM-dot scanline-159 H-INT raster PAL0 split for full 15-color Genesis dialogue portraits:
 *   - Scanlines   0..159: PAL0 holds active zone terrain (restored every VBlank in gen_vint_main_cb)
 *   - Scanlines 160..223: Opaque WINDOW dialogue box covers BG_A/BG_B (PAL0 completely unused until
 *                         row 22 = scanline 176!). H-INT writes PAL0[1..8] in HBlank 159 and
 *                         PAL0[9..15] in HBlank 160 -> 0 CRAM dots, full dedicated 15-color portraits! */
HINTERRUPT_CALLBACK gen_portrait_hint_cb(void) {
    u8 vc;
    u8 mode = g_port_hint_active;
    if ((mode != 1u && mode != 3u) || g_vdp_bulk_depth != 0u) return;
    vc = GET_VCOUNTER;
    if (vc < 140u || vc >= 210u) return; /* Reject any spurious VBlank / top-of-frame H-INT latch! */
    {
        vu32 *pctrl = (vu32 *)VDP_CTRL_PORT;
        vu16 *pdata = (vu16 *)VDP_DATA_PORT;
        *(vu16 *)VDP_CTRL_PORT = 0x8F02u;
        if (mode == 3u) {
            /* 1-frame warm-up on Explore -> Dialogue entry:
             * Pulse unused transparent slot PAL3[0] (CRAM[48], never backdrop) during HBlank 159
             * so hardware H-INT and emulator mid-frame CRAM pipelines lock into per-scanline mode
             * with zero visible pixel changes and zero 1-frame playfield flash! */
            *pctrl = VDP_WRITE_CRAM_ADDR(96);
            *pdata = (u16)(g_cram_out[48] ^ 0x0002u);
            return;
        }
        {
            const u16 *src = &g_port_pal_out[1];
            u16 guard;
            *pctrl = VDP_WRITE_CRAM_ADDR(2);
            *pdata = src[0]; *pdata = src[1]; *pdata = src[2]; *pdata = src[3];
            *pdata = src[4]; *pdata = src[5]; *pdata = src[6]; *pdata = src[7];
            guard = 96u;
            while (guard-- && GET_VDP_STATUS(VDP_HBLANK_FLAG)) {}
            guard = 192u;
            while (guard-- && !GET_VDP_STATUS(VDP_HBLANK_FLAG)) {}
            *pctrl = VDP_WRITE_CRAM_ADDR(18);
            *pdata = src[8];  *pdata = src[9];  *pdata = src[10]; *pdata = src[11];
            *pdata = src[12]; *pdata = src[13]; *pdata = src[14];
        }
    }
}

/* Zero-CRAM-dot scanline-175 H-INT raster PAL1 split for full 15-color Pause Menu portraits:
 *   - Scanlines   0..175: PAL1 holds the active character/familiar's 15-color painted portrait palette
 *                         (loaded during VBlank in gen_vint_main_cb)
 *   - Scanlines 176..223: H-INT restores Pip's sprite PAL1 in HBlank 175 & 176 -> 0 CRAM dots,
 *                         full 15-color portraits up top AND full-color hopping Pip in the footer! */
HINTERRUPT_CALLBACK gen_pause_port_hint_cb(void) {
    u8 vc;
    if (g_port_hint_active != 2u || g_vdp_bulk_depth != 0u) return;
    vc = GET_VCOUNTER;
    if (vc < 160u || vc >= 215u) return; /* Reject any spurious VBlank / top-of-frame H-INT latch! */
    {
        vu32 *pctrl = (vu32 *)VDP_CTRL_PORT;
        vu16 *pdata = (vu16 *)VDP_DATA_PORT;
        const u16 *src = &g_cram_out[17];
        u16 guard;
        *(vu16 *)VDP_CTRL_PORT = 0x8F02u;
        *pctrl = VDP_WRITE_CRAM_ADDR(34);
        *pdata = src[0]; *pdata = src[1]; *pdata = src[2]; *pdata = src[3];
        *pdata = src[4]; *pdata = src[5]; *pdata = src[6]; *pdata = src[7];
        guard = 96u;
        while (guard-- && GET_VDP_STATUS(VDP_HBLANK_FLAG)) {}
        guard = 192u;
        while (guard-- && !GET_VDP_STATUS(VDP_HBLANK_FLAG)) {}
        *pctrl = VDP_WRITE_CRAM_ADDR(50);
        *pdata = src[8];  *pdata = src[9];  *pdata = src[10]; *pdata = src[11];
        *pdata = src[12]; *pdata = src[13]; *pdata = src[14];
    }
}

/* 3-H-Int-per-frame pixel-exact Title Screen letterbox curtain (1..32 px top & bottom):
 *   VBlank : Display OFF (PAL0[0] pure black), Reg 10 = c - 1
 *   HInt #1 (end of line c - 1)   : Display ON, preload Reg 10 = 223 - 3*c
 *   HInt #2 (end of line 2*c - 1) : VDP reloaded 223 - 3*c; preload Reg 10 = 255
 *   HInt #3 (end of line 223 - c) : Display OFF for symmetric bottom black bar! */
HINTERRUPT_CALLBACK gen_title_curtain_hint_cb(void) {
    if (!g_title_hint_active || g_vdp_bulk_depth != 0u) return;
    {
        u8 st = g_title_hint_stage;
        if (st == 0u) {
            u8 c = g_title_hint_cur;
            u8 n1 = (u8)(223u - (u8)(c + c + c));
            *(vu16 *)VDP_CTRL_PORT = g_title_r1_on;
            *(vu16 *)VDP_CTRL_PORT = (u16)(0x8A00u | (u16)n1);
            g_title_hint_stage = 1u;
        } else if (st == 1u) {
            *(vu16 *)VDP_CTRL_PORT = 0x8AFFu;
            g_title_hint_stage = 2u;
        } else if (st == 2u) {
            *(vu16 *)VDP_CTRL_PORT = g_title_r1_off;
            g_title_hint_stage = 3u;
        }
    }
}

/* Runs exclusively inside SYS_doVBlankProcess() right after DMA_flushQueue() (still in VBlank,
 * before scanline 0) -> mathematically guarantees portrait palette, H-INT, and WINDOW VPos latch
 * on the EXACT SAME VBlank as DMA_QUEUE portrait tiles & BG_A/WINDOW tilemap uploads! */
static void gen_vblank_latch_cb(void) {
    if (g_vdp_bulk_depth != 0u) return;
    if (g_port_pend_dirty || g_win_vpos_pend != 0u) {
        vu32 *pctrl = (vu32 *)VDP_CTRL_PORT;
        vu16 *pdata = (vu16 *)VDP_DATA_PORT;
        SYS_disableInts();
        *(vu16 *)VDP_CTRL_PORT = 0x8F02u;
        if (g_win_vpos_pend != 0u) {
            u8 wp = g_win_vpos_pend;
            g_win_vpos_pend = 0u;
            if (wp == 1u) {
                VDP_setWindowHPos(FALSE, 0);
                VDP_setWindowOnTop(3);
            } else if (wp == 2u) {
                VDP_setWindowHPos(FALSE, 0);
                VDP_setWindowOnBottom(8);
            }
            *(vu16 *)VDP_CTRL_PORT = 0x8F02u;
        }
        if (g_port_pend_dirty) {
            u8 want_en = g_port_pend_enable;
            u8 want_pid = g_port_pend_pid;
            if (want_en != 0u && want_pid >= 1u && want_pid <= ROM_PORTRAIT_COUNT) {
                u8 prev = g_port_hint_active;
                u8 same_hint_hw = (u8)((prev == want_en ||
                                        ((prev == 1u || prev == 3u) && (want_en == 1u || want_en == 3u))) ? 1u : 0u);
                if (prev != 0u && !same_hint_hw) {
                    VDP_setHInterrupt(FALSE);
                    if (prev == 2u) {
                        *pctrl = VDP_WRITE_CRAM_ADDR(34);
                        for (u16 i = 1u; i < 16u; i++) *pdata = g_cram_out[16u + i];
                    } else {
                        *pctrl = VDP_WRITE_CRAM_ADDR(2);
                        for (u16 i = 1u; i < 16u; i++) *pdata = g_cram_out[i];
                    }
                    if (prev == 3u) {
                        *pctrl = VDP_WRITE_CRAM_ADDR(96);
                        *pdata = g_cram_out[48];
                    }
                }
                for (u16 i = 0u; i < 16u; i++) {
                    g_port_pal_out[i] = g_port_pal_pend[i];
                }
                g_port_hint_pid = want_pid;
                if (!same_hint_hw) {
                    if (want_en == 2u) {
                        VDP_setHIntCounter(175u);
                        SYS_setHIntCallback(gen_pause_port_hint_cb);
                    } else {
                        VDP_setHIntCounter(159u);
                        SYS_setHIntCallback(gen_portrait_hint_cb);
                    }
                    g_port_hint_active = want_en;
                    VDP_setHInterrupt(TRUE);
                } else {
                    g_port_hint_active = want_en;
                }
                if (want_en == 2u) {
                    *pctrl = VDP_WRITE_CRAM_ADDR(34);
                    for (u16 i = 1u; i < 16u; i++) *pdata = g_port_pal_out[i];
                } else {
                    *pctrl = VDP_WRITE_CRAM_ADDR(2);
                    for (u16 i = 1u; i < 16u; i++) *pdata = g_cram_out[i];
                    if (prev == 3u) {
                        *pctrl = VDP_WRITE_CRAM_ADDR(96);
                        *pdata = g_cram_out[48];
                    }
                }
            } else if (g_port_hint_active != 0u) {
                u8 prev = g_port_hint_active;
                VDP_setHInterrupt(FALSE);
                SYS_setHIntCallback(NULL);
                VDP_setHIntCounter(255u);
                g_port_hint_active = 0u;
                g_port_hint_pid = 0u;
                if (prev == 2u) {
                    *pctrl = VDP_WRITE_CRAM_ADDR(34);
                    for (u16 i = 1u; i < 16u; i++) *pdata = g_cram_out[16u + i];
                } else {
                    *pctrl = VDP_WRITE_CRAM_ADDR(2);
                    for (u16 i = 1u; i < 16u; i++) *pdata = g_cram_out[i];
                    if (prev == 3u) {
                        *pctrl = VDP_WRITE_CRAM_ADDR(96);
                        *pdata = g_cram_out[48];
                    }
                }
            }
            g_port_pend_dirty = 0u;
        }
        *(vu16 *)VDP_CTRL_PORT = 0x8F02u;
        SYS_enableInts();
    }
}

static void gen_vint_main_cb(void) {
    if (g_vdp_bulk_depth == 0u) {
        if (g_port_hint_active == 1u) {
            vu32 *pctrl = (vu32 *)VDP_CTRL_PORT;
            vu16 *pdata = (vu16 *)VDP_DATA_PORT;
            const u16 *src = &g_cram_out[1];
            *(vu16 *)VDP_CTRL_PORT = 0x8F02u;
            *pctrl = VDP_WRITE_CRAM_ADDR(2);
            for (u16 i = 0u; i < 15u; i++) {
                *pdata = src[i];
            }
        } else if (g_port_hint_active == 3u) {
            vu32 *pctrl = (vu32 *)VDP_CTRL_PORT;
            vu16 *pdata = (vu16 *)VDP_DATA_PORT;
            *(vu16 *)VDP_CTRL_PORT = 0x8F02u;
            *pctrl = VDP_WRITE_CRAM_ADDR(96);
            *pdata = g_cram_out[48];
        } else if (g_port_hint_active == 2u) {
            vu32 *pctrl = (vu32 *)VDP_CTRL_PORT;
            vu16 *pdata = (vu16 *)VDP_DATA_PORT;
            const u16 *src = &g_port_pal_out[1];
            *(vu16 *)VDP_CTRL_PORT = 0x8F02u;
            *pctrl = VDP_WRITE_CRAM_ADDR(34);
            for (u16 i = 0u; i < 15u; i++) {
                *pdata = src[i];
            }
        } else if (g_title_hint_active && g_title_hint_px > 0u) {
            u8 c = g_title_hint_px;
            g_title_hint_cur = c;
            g_title_hint_stage = 0u;
            *(vu16 *)VDP_CTRL_PORT = g_title_r1_off;
            *(vu16 *)VDP_CTRL_PORT = (u16)(0x8A00u | (u16)(c - 1u));
        }
        *(vu16 *)VDP_CTRL_PORT = 0x8F02u;
    }
    gen_vint_psg_cb();
}

static void gen_set_title_curtain_hint(u8 px) {
    if (px > 32u) px = 32u;
    if (px > 0u && g_vdp_bulk_depth == 0u) {
        if (g_port_hint_active) {
            gen_set_portrait_hint(0u, 0u);
        }
        if (!g_title_hint_active) {
            u8 r1 = VDP_getReg(1);
            SYS_disableInts();
            g_title_r1_on  = (u16)(0x8100u | (u16)(r1 | 0x40u));
            g_title_r1_off = (u16)(0x8100u | (u16)(r1 & (u8)~0x40u));
            g_title_hint_px = px;
            g_title_hint_cur = px;
            g_title_hint_stage = 3u;
            VDP_setHIntCounter((u8)(px - 1u));
            SYS_setHIntCallback(gen_title_curtain_hint_cb);
            g_title_hint_active = 1u;
            VDP_setHInterrupt(TRUE);
            SYS_enableInts();
        } else {
            g_title_hint_px = px;
        }
    } else {
        if (g_title_hint_active) {
            SYS_disableInts();
            g_title_hint_active = 0u;
            g_title_hint_px = 0u;
            g_title_hint_stage = 3u;
            VDP_setHInterrupt(FALSE);
            SYS_setHIntCallback(NULL);
            VDP_setHIntCounter(255u);
            *(vu16 *)VDP_CTRL_PORT = g_title_r1_on;
            VDP_setAutoInc(2);
            SYS_enableInts();
        } else {
            g_title_hint_px = 0u;
        }
    }
}

/* enable: 0=off, 1=Dialogue PAL0@line159, 2=PauseMenu PAL1@line175 */
static void gen_set_portrait_hint(u8 enable, u8 pid) {
    if (enable && g_vdp_bulk_depth == 0u && pid >= 1u && pid <= ROM_PORTRAIT_COUNT) {
        u8 bright = gen_fade_to_bright8(g_fade_level);
        const uint16_t *psrc = GEN_PORTRAIT_PALS[pid - 1u];
        if (g_port_hint_active != enable || g_port_hint_pid != pid) {
            SYS_disableInts();
            if (g_port_hint_active != 0u && g_port_hint_active != enable) {
                VDP_setHInterrupt(FALSE);
                if (g_port_hint_active == 2u) {
                    PAL_setColors(17, &g_cram_out[17], 15, CPU);
                } else {
                    PAL_setColors(1, &g_cram_out[1], 15, CPU);
                }
            }
            for (u16 i = 0u; i < 16u; i++) {
                g_port_pal_out[i] = gen_scale_bgr333(psrc[i], bright);
            }
            g_port_hint_pid = pid;
            if (g_port_hint_active != enable) {
                if (enable == 2u) {
                    VDP_setHIntCounter(175u);
                    SYS_setHIntCallback(gen_pause_port_hint_cb);
                } else {
                    VDP_setHIntCounter(159u);
                    SYS_setHIntCallback(gen_portrait_hint_cb);
                }
                g_port_hint_active = enable;
                VDP_setHInterrupt(TRUE);
            }
            if (enable == 2u) {
                /* Immediately prime PAL1 for the top half so frame 0 has zero 1-frame palette pop */
                PAL_setColors(17, &g_port_pal_out[1], 15, CPU);
            }
            VDP_setAutoInc(2);
            SYS_enableInts();
        }
    } else if (g_port_hint_active) {
        u8 prev = g_port_hint_active;
        SYS_disableInts();
        VDP_setHInterrupt(FALSE);
        SYS_setHIntCallback(NULL);
        VDP_setHIntCounter(255u);
        g_port_hint_active = 0u;
        g_port_hint_pid = 0u;
        if (prev == 2u) {
            PAL_setColors(17, &g_cram_out[17], 15, CPU);
        } else {
            PAL_setColors(1, &g_cram_out[1], 15, CPU);
            if (prev == 3u) {
                PAL_setColors(48, &g_cram_out[48], 1, CPU);
            }
        }
        VDP_setAutoInc(2);
        SYS_enableInts();
    }
}

/* Stage a portrait H-INT + palette transition to latch atomically inside the next VBlank
 * (gen_vint_main_cb) in exact lockstep with DMA_QUEUE portrait tile & tilemap uploads!
 * Zero mid-frame VDP/CRAM writes, zero missed H-INTs, zero 1-frame wrong-palette portraits. */
static void gen_stage_portrait_hint(u8 enable, u8 pid) {
    if (enable && pid >= 1u && pid <= ROM_PORTRAIT_COUNT) {
        u16 tmp[16];
        u8 bright = gen_fade_to_bright8(g_fade_level);
        const uint16_t *psrc = GEN_PORTRAIT_PALS[pid - 1u];
        if (!g_port_pend_dirty && g_port_hint_active == enable && g_port_hint_pid == pid) {
            return;
        }
        for (u16 i = 0u; i < 16u; i++) {
            tmp[i] = gen_scale_bgr333(psrc[i], bright);
        }
        SYS_disableInts();
        for (u16 i = 0u; i < 16u; i++) {
            g_port_pal_pend[i] = tmp[i];
        }
        g_port_pend_enable = enable;
        g_port_pend_pid = pid;
        g_port_pend_dirty = 1u;
        SYS_enableInts();
    } else if (g_port_hint_active != 0u || g_port_pend_dirty) {
        SYS_disableInts();
        g_port_pend_enable = 0u;
        g_port_pend_pid = 0u;
        g_port_pend_dirty = 1u;
        SYS_enableInts();
    }
}

static void gen_fade_out_now(void) {
    /* Smoothly fade the currently displayed VDP image to 100% pure black across VBlanks
     * BEFORE mutating VRAM, tilemaps, scroll registers, or Hardware SAT sprites! */
    if (g_fade_level >= 15u && !g_cram_dirty_black) return;
    {
        u8 f = g_fade_level;
        while (f < 15u) {
            f = (u8)((f + 2u >= 15u) ? 15u : (f + 2u));
            gen_apply_fade_level(f, DMA_QUEUE);
            SYS_doVBlankProcess();
        }
        if (g_cram_dirty_black) {
            gen_apply_fade_level(15u, DMA_QUEUE);
            SYS_doVBlankProcess();
        }
    }
}

#define GEN_ATLAS_TW    24u
#define GEN_ATLAS_TH    16u

/* UI Box & Pixel-Art Minigame/Battle Tile IDs (offsets from VRAM_UI_BASE, 22 < 32) */
enum {
    GUI_FILL = 0,
    GUI_TOP,
    GUI_BOT,
    GUI_LEFT,
    GUI_RIGHT,
    GUI_TL,
    GUI_TR,
    GUI_BL,
    GUI_BR,
    GUI_FISH_CAP_L,
    GUI_FISH_CAP_R,
    GUI_FISH_WATER,
    GUI_FISH_ZONE_L,
    GUI_FISH_ZONE_M,
    GUI_FISH_ZONE_R,
    GUI_BAR_BG,
    GUI_BAR_GRN,
    GUI_BAR_RED,
    GUI_LOCK_SWORD,
    GUI_LOCK_SUN,
    GUI_LOCK_STAR,
    GUI_LOCK_BROKEN,
    GUI_PORTAL_STAR  /* Delicate 8x8 glowing golden/cream portal sparkle (PAL2) */
};

/* Sprite VRAM Slots (52 core sprites + 9 host internal slots = 61 x 4 = 244 tiles) */
#define SPR_TIMED_RING_SLOT    52u
#define SPR_WINDMILL_TR_SLOT   53u /* Top-Right 16x16 quadrant for full 32x32 spinning windmill blades */
#define SPR_EMBERFOX_SLOT      54u /* Bespoke Elemental Fire-Fox Familiar (PAL1, unique from Mido) */
#define SPR_BATTLE_VFX_SLOT    55u
#define SPR_ATLAS_HERO_SLOT    56u
#define SPR_ATLAS_RETICLE_SLOT 57u
#define SPR_FISH_ICON_SLOT     58u
#define SPR_PIP_HOP_SLOT       59u
#define SPR_PIP_SQUASH_SLOT    60u

/* ============================================================================
 * 1. COMPACT 5x8 FULL ASCII FONT (ASCII 32..126 incl. lowercase) -> OPAQUE 4bpp
 * ============================================================================ */
static const u8 GEN_FONT_5X8[95][8] = {
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00}, /* ' ' */
    {0x04,0x04,0x04,0x04,0x04,0x00,0x04,0x00}, /* '!' */
    {0x0A,0x0A,0x00,0x00,0x00,0x00,0x00,0x00}, /* '"' */
    {0x0A,0x1F,0x0A,0x0A,0x1F,0x0A,0x00,0x00}, /* '#' */
    {0x04,0x0F,0x14,0x0E,0x05,0x1E,0x04,0x00}, /* '$' */
    {0x18,0x19,0x02,0x04,0x08,0x13,0x03,0x00}, /* '%' */
    {0x0C,0x12,0x14,0x08,0x15,0x12,0x0D,0x00}, /* '&' */
    {0x04,0x04,0x00,0x00,0x00,0x00,0x00,0x00}, /* ''' */
    {0x02,0x04,0x08,0x08,0x08,0x04,0x02,0x00}, /* '(' */
    {0x08,0x04,0x02,0x02,0x02,0x04,0x08,0x00}, /* ')' */
    {0x00,0x0A,0x04,0x1F,0x04,0x0A,0x00,0x00}, /* '*' */
    {0x00,0x04,0x04,0x1F,0x04,0x04,0x00,0x00}, /* '+' */
    {0x00,0x00,0x00,0x00,0x00,0x04,0x04,0x08}, /* ',' */
    {0x00,0x00,0x00,0x1F,0x00,0x00,0x00,0x00}, /* '-' */
    {0x00,0x00,0x00,0x00,0x00,0x00,0x04,0x00}, /* '.' */
    {0x01,0x01,0x02,0x04,0x08,0x10,0x10,0x00}, /* '/' */
    {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E,0x00}, /* '0' */
    {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E,0x00}, /* '1' */
    {0x0E,0x11,0x01,0x06,0x08,0x10,0x1F,0x00}, /* '2' */
    {0x0E,0x11,0x01,0x06,0x01,0x11,0x0E,0x00}, /* '3' */
    {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02,0x00}, /* '4' */
    {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E,0x00}, /* '5' */
    {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E,0x00}, /* '6' */
    {0x1F,0x01,0x02,0x04,0x08,0x08,0x08,0x00}, /* '7' */
    {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E,0x00}, /* '8' */
    {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C,0x00}, /* '9' */
    {0x00,0x04,0x00,0x00,0x00,0x04,0x00,0x00}, /* ':' */
    {0x00,0x04,0x00,0x00,0x00,0x04,0x04,0x08}, /* ';' */
    {0x02,0x04,0x08,0x10,0x08,0x04,0x02,0x00}, /* '<' */
    {0x00,0x00,0x1F,0x00,0x1F,0x00,0x00,0x00}, /* '=' */
    {0x08,0x04,0x02,0x01,0x02,0x04,0x08,0x00}, /* '>' */
    {0x0E,0x11,0x01,0x02,0x04,0x00,0x04,0x00}, /* '?' */
    {0x0E,0x11,0x17,0x15,0x17,0x10,0x0E,0x00}, /* '@' */
    {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11,0x00}, /* 'A' */
    {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E,0x00}, /* 'B' */
    {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E,0x00}, /* 'C' */
    {0x1C,0x12,0x11,0x11,0x11,0x12,0x1C,0x00}, /* 'D' */
    {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F,0x00}, /* 'E' */
    {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10,0x00}, /* 'F' */
    {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F,0x00}, /* 'G' */
    {0x11,0x11,0x11,0x1F,0x11,0x11,0x11,0x00}, /* 'H' */
    {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E,0x00}, /* 'I' */
    {0x07,0x02,0x02,0x02,0x12,0x12,0x0C,0x00}, /* 'J' */
    {0x11,0x12,0x14,0x18,0x14,0x12,0x11,0x00}, /* 'K' */
    {0x10,0x10,0x10,0x10,0x10,0x10,0x1F,0x00}, /* 'L' */
    {0x11,0x1B,0x15,0x15,0x11,0x11,0x11,0x00}, /* 'M' */
    {0x11,0x19,0x15,0x13,0x11,0x11,0x11,0x00}, /* 'N' */
    {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E,0x00}, /* 'O' */
    {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10,0x00}, /* 'P' */
    {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D,0x00}, /* 'Q' */
    {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11,0x00}, /* 'R' */
    {0x0E,0x11,0x10,0x0E,0x01,0x11,0x0E,0x00}, /* 'S' */
    {0x1F,0x04,0x04,0x04,0x04,0x04,0x04,0x00}, /* 'T' */
    {0x11,0x11,0x11,0x11,0x11,0x11,0x0E,0x00}, /* 'U' */
    {0x11,0x11,0x11,0x11,0x11,0x0A,0x04,0x00}, /* 'V' */
    {0x11,0x11,0x11,0x15,0x15,0x1B,0x11,0x00}, /* 'W' */
    {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11,0x00}, /* 'X' */
    {0x11,0x11,0x0A,0x04,0x04,0x04,0x04,0x00}, /* 'Y' */
    {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F,0x00}, /* 'Z' */
    {0x0E,0x08,0x08,0x08,0x08,0x08,0x0E,0x00}, /* '[' */
    {0x10,0x10,0x08,0x04,0x02,0x01,0x01,0x00}, /* '\' */
    {0x0E,0x02,0x02,0x02,0x02,0x02,0x0E,0x00}, /* ']' */
    {0x04,0x0A,0x11,0x00,0x00,0x00,0x00,0x00}, /* '^' */
    {0x00,0x00,0x00,0x00,0x00,0x00,0x1F,0x00}, /* '_' */
    {0x08,0x04,0x00,0x00,0x00,0x00,0x00,0x00}, /* '`' */
    {0x00,0x00,0x0E,0x01,0x0F,0x11,0x0F,0x00}, /* 'a' */
    {0x10,0x10,0x1E,0x11,0x11,0x11,0x1E,0x00}, /* 'b' */
    {0x00,0x00,0x0E,0x10,0x10,0x10,0x0E,0x00}, /* 'c' */
    {0x01,0x01,0x0F,0x11,0x11,0x11,0x0F,0x00}, /* 'd' */
    {0x00,0x00,0x0E,0x11,0x1F,0x10,0x0E,0x00}, /* 'e' */
    {0x06,0x08,0x1E,0x08,0x08,0x08,0x08,0x00}, /* 'f' */
    {0x00,0x00,0x0F,0x11,0x11,0x0F,0x01,0x0E}, /* 'g' */
    {0x10,0x10,0x1E,0x11,0x11,0x11,0x11,0x00}, /* 'h' */
    {0x04,0x00,0x0C,0x04,0x04,0x04,0x0E,0x00}, /* 'i' */
    {0x02,0x00,0x06,0x02,0x02,0x02,0x12,0x0C}, /* 'j' */
    {0x10,0x10,0x12,0x14,0x18,0x14,0x12,0x00}, /* 'k' */
    {0x0C,0x04,0x04,0x04,0x04,0x04,0x0E,0x00}, /* 'l' */
    {0x00,0x00,0x1A,0x15,0x15,0x15,0x11,0x00}, /* 'm' */
    {0x00,0x00,0x1E,0x11,0x11,0x11,0x11,0x00}, /* 'n' */
    {0x00,0x00,0x0E,0x11,0x11,0x11,0x0E,0x00}, /* 'o' */
    {0x00,0x00,0x1E,0x11,0x11,0x1E,0x10,0x10}, /* 'p' */
    {0x00,0x00,0x0F,0x11,0x11,0x0F,0x01,0x01}, /* 'q' */
    {0x00,0x00,0x16,0x19,0x10,0x10,0x10,0x00}, /* 'r' */
    {0x00,0x00,0x0F,0x10,0x0E,0x01,0x1E,0x00}, /* 's' */
    {0x08,0x08,0x1E,0x08,0x08,0x09,0x06,0x00}, /* 't' */
    {0x00,0x00,0x11,0x11,0x11,0x11,0x0F,0x00}, /* 'u' */
    {0x00,0x00,0x11,0x11,0x11,0x0A,0x04,0x00}, /* 'v' */
    {0x00,0x00,0x11,0x15,0x15,0x15,0x0A,0x00}, /* 'w' */
    {0x00,0x00,0x11,0x0A,0x04,0x0A,0x11,0x00}, /* 'x' */
    {0x00,0x00,0x11,0x11,0x11,0x0F,0x01,0x0E}, /* 'y' */
    {0x00,0x00,0x1F,0x02,0x04,0x08,0x1F,0x00}, /* 'z' */
    {0x02,0x04,0x04,0x08,0x04,0x04,0x02,0x00}, /* '{' */
    {0x04,0x04,0x04,0x04,0x04,0x04,0x04,0x00}, /* '|' */
    {0x08,0x04,0x04,0x02,0x04,0x04,0x08,0x00}, /* '}' */
    {0x00,0x00,0x08,0x15,0x02,0x00,0x00,0x00}  /* '~' */
};

/* ============================================================================
 * 2. 4bpp PACKED GENESIS TILE & 16x16 SPRITE BAKER
 * ============================================================================ */
static u8 g_pix8[64];
static u8 g_pix16[256];

/* 128KB-boundary-safe VBlank DMA_QUEUE ROM & staged WRAM tile uploaders:
 *  - Every tile upload uses the hardware-proven DMA_QUEUE + SYS_doVBlankProcess() path.
 *  - Never crosses a 68000 0x20000 DMA bank wrap; straddling tiles copy via WRAM g_dma_edge.
 *  - Caps each VBlank burst at <= 64 ROM tiles (2,048 B) or <= 32 staged tiles (1,024 B). */
static u32 g_dma_edge[4][8];
static u8  g_dma_edge_slot = 0u;
static u32 g_dma_stage[32u * 8u];
static u16 g_dma_stage_base = 0u;
static u16 g_dma_stage_cnt  = 0u;

static void gen_queue_rom_tiles_dma(const u32 *src, u16 dst_tile, u16 count) {
    while (count > 0u) {
        u32 bank_off = (u32)((unsigned long)src & 0x1FFFFUL);
        u32 rem_bytes = 0x20000u - bank_off;
        u16 safe_tiles = (u16)(rem_bytes >> 5);
        if (safe_tiles == 0u) {
            /* Single 32-byte tile straddles a 128KB ROM boundary -> copy to WRAM staging slot */
            u32 *slot = g_dma_edge[g_dma_edge_slot & 3u];
            g_dma_edge_slot++;
            for (u16 k = 0u; k < 8u; k++) slot[k] = src[k];
            VDP_loadTileData(slot, dst_tile, 1u, DMA_QUEUE);
            src += 8u;
            dst_tile++;
            count--;
        } else {
            u16 chunk = (count < safe_tiles) ? count : safe_tiles;
            VDP_loadTileData(src, dst_tile, chunk, DMA_QUEUE);
            src += (u32)chunk * 8u;
            dst_tile = (u16)(dst_tile + chunk);
            count = (u16)(count - chunk);
        }
    }
}

static void gen_upload_rom_tiles_dma(const u32 *src, u16 dst_tile, u16 count) {
    /* Must ONLY be called with interrupts enabled (g_vdp_bulk_depth == 0)! */
    while (count > 0u) {
        u16 chunk = (count > 64u) ? 64u : count;
        gen_queue_rom_tiles_dma(src, dst_tile, chunk);
        SYS_doVBlankProcess();
        src += (u32)chunk * 8u;
        dst_tile = (u16)(dst_tile + chunk);
        count = (u16)(count - chunk);
    }
}

/* 128KB-boundary-safe immediate bulk ROM tile DMA for display-blanked transitions
 * (e.g. peak-white Title handoff while CRAM[0]=0x0EEE -> uploads all 640 tiles in ~5ms = 0 dropped frames!). */
static void gen_upload_rom_tiles_bulk(const u32 *src, u16 dst_tile, u16 count) {
    while (count > 0u) {
        u32 bank_off = (u32)((unsigned long)src & 0x1FFFFUL);
        u32 rem_bytes = 0x20000u - bank_off;
        u16 safe_tiles = (u16)(rem_bytes >> 5);
        if (safe_tiles == 0u) {
            VDP_loadTileData(src, dst_tile, 1u, CPU);
            src += 8u;
            dst_tile++;
            count--;
        } else {
            u16 chunk = (count < safe_tiles) ? count : safe_tiles;
            VDP_loadTileData(src, dst_tile, chunk, DMA);
            src += (u32)chunk * 8u;
            dst_tile = (u16)(dst_tile + chunk);
            count = (u16)(count - chunk);
        }
    }
}

static void gen_dma_stage_flush(void) {
    if (g_dma_stage_cnt > 0u) {
        VDP_loadTileData(g_dma_stage, g_dma_stage_base, g_dma_stage_cnt, DMA_QUEUE);
        SYS_doVBlankProcess();
        g_dma_stage_cnt = 0u;
    }
}

static void gen_dma_stage_push(u16 dst_tile, const u32 *tiles_u32, u16 count) {
    /* Must ONLY be called with interrupts enabled (g_vdp_bulk_depth == 0)! */
    while (count > 0u) {
        u16 chunk = (count > 32u) ? 32u : count;
        if (g_dma_stage_cnt > 0u &&
            ((u16)(g_dma_stage_base + g_dma_stage_cnt) != dst_tile ||
             (u16)(g_dma_stage_cnt + chunk) > 32u)) {
            gen_dma_stage_flush();
        }
        if (g_dma_stage_cnt == 0u) {
            g_dma_stage_base = dst_tile;
        }
        {
            u32 *dst_p = &g_dma_stage[(u32)g_dma_stage_cnt * 8u];
            u32 words = (u32)chunk * 8u;
            for (u32 wi = 0u; wi < words; wi++) dst_p[wi] = tiles_u32[wi];
        }
        g_dma_stage_cnt = (u16)(g_dma_stage_cnt + chunk);
        tiles_u32 += (u32)chunk * 8u;
        dst_tile = (u16)(dst_tile + chunk);
        count = (u16)(count - chunk);
        if (g_dma_stage_cnt >= 32u) {
            gen_dma_stage_flush();
        }
    }
}

static void pack_pix8_to_buf(u32 dst[8]) {
    for (u16 y = 0; y < 8; y++) {
        u32 row = 0;
        for (u16 x = 0; x < 8; x++) {
            row = (row << 4) | (u32)(g_pix8[y * 8 + x] & 0x0Fu);
        }
        dst[y] = row;
    }
}

static void upload_pix8_to_vram(u16 tile_idx) {
    u32 tile[8];
    pack_pix8_to_buf(tile);
    gen_dma_stage_push(tile_idx, tile, 1u);
}

/* Genesis 2x2 (16x16) hardware sprites are COLUMN-MAJOR: TL, BL, TR, BR */
static void pack_pix16_sprite_to_buf(u32 dst[32]) {
    static const u8 ox[4] = { 0, 0, 8, 8 };
    static const u8 oy[4] = { 0, 8, 0, 8 };
    for (u16 t = 0; t < 4; t++) {
        for (u16 y = 0; y < 8; y++) {
            u32 row = 0;
            for (u16 x = 0; x < 8; x++) {
                u8 c = g_pix16[(oy[t] + y) * 16 + (ox[t] + x)] & 0x0Fu;
                row = (row << 4) | (u32)c;
            }
            dst[t * 8u + y] = row;
        }
    }
}

static void upload_pix16_sprite_to_vram(u16 base_tile) {
    u32 tiles[32];
    pack_pix16_sprite_to_buf(tiles);
    gen_dma_stage_push(base_tile, tiles, 4u);
}

/* Genesis 2x3 (16x24) tall hardware sprites are COLUMN-MAJOR:
 * Tile 0=(0,0), Tile 1=(0,8), Tile 2=(0,16), Tile 3=(8,0), Tile 4=(8,8), Tile 5=(8,16) */
static u8  g_pix24[384];
static u8  g_last_rowan_key = 0xFFu;

static u8 gen_rowan_pose_idx(u8 dir, u8 pose) {
    static const u8 DIR_BASE[4] = { 0u, 7u, 14u, 21u };
    if (pose >= HERO_POSE_BTL_READY) {
        u8 bp = (u8)(pose - HERO_POSE_BTL_READY);
        return (u8)(28u + ((bp < 5u) ? bp : 0u));
    }
    return (u8)(DIR_BASE[dir & 3u] + pose);
}

static void pack_pix16x24_sprite_to_buf(const u8 *src384, u32 dst[48]) {
    static const u8 ox[6] = { 0, 0, 0, 8, 8, 8 };
    static const u8 oy[6] = { 0, 8, 16, 0, 8, 16 };
    for (u16 t = 0; t < 6u; t++) {
        for (u16 y = 0; y < 8u; y++) {
            u32 row = 0;
            for (u16 x = 0; x < 8u; x++) {
                u8 c = src384[(u16)(oy[t] + y) * 16u + (u16)(ox[t] + x)] & 0x0Fu;
                row = (row << 4) | (u32)c;
            }
            dst[t * 8u + y] = row;
        }
    }
}

/* Map tall 16x24 character sprite_ids to VRAM_TALL_SPR_BASE slots 0..13 (0xFF = standard 16x16) */
static u8 genesis_tall_slot(u8 sprite_id) {
    switch (sprite_id) {
        case SPR_HERO:            return 0u;
        case SPR_NPC_MARA:        return 1u;
        case SPR_NPC_ELDER:       return 2u;
        case SPR_NPC_CLARA:       return 3u;
        case SPR_NPC_GUARD:       return 4u;
        case SPR_NPC_BARNABY:     return 5u;
        case SPR_NPC_MAPLE:       return 6u;
        case SPR_NPC_JASPER:      return 7u;
        case SPR_NPC_TESSA:       return 8u;
        case SPR_NPC_CORIN:       return 9u;
        case SPR_NPC_SENTINEL:    return 10u;
        case SPR_NPC_TOWNSFOLK:   return 11u;
        case SPR_NPC_SHADOW_GRAN: return 12u;
        case SPR_NPC_SHIPWRIGHT:  return 13u;
        default:                  return 0xFFu;
    }
}

/* Persistent RAM buffer for rotating 16x16 windmill blades (Chrono terrain anim streams from ROM!) */
static u32 g_anim_windmill[4][64]; /* 4 frames x (4 TL + 4 TR tiles) -> full 32x32 wheel via 180-deg HV-flip */
static u8  g_last_env_frame = 255;

static void p8_fill(u8 col) {
    hearth_memset(g_pix8, col, 64);
}

static void p8_rect(u8 x, u8 y, u8 w, u8 h, u8 col) {
    for (u8 py = y; py < y + h && py < 8; py++) {
        for (u8 px = x; px < x + w && px < 8; px++) {
            g_pix8[py * 8 + px] = col;
        }
    }
}

static void p16_clear(void) {
    hearth_memset(g_pix16, 0, 256);
}

static void p16_rect(u8 x, u8 y, u8 w, u8 h, u8 col) {
    for (u8 py = y; py < y + h && py < 16; py++) {
        for (u8 px = x; px < x + w && px < 16; px++) {
            g_pix16[py * 16 + px] = col;
        }
    }
}

static void p16_art(const char *art) {
    u16 i;
    for (i = 0u; i < 256u; i++) {
        char ch = art[i];
        u8 v = 0u;
        if (ch >= '1' && ch <= '9') {
            v = (u8)(ch - '0');
        } else if (ch >= 'a' && ch <= 'f') {
            v = (u8)(10 + (ch - 'a'));
        }
        g_pix16[i] = v;
    }
}

static void bake_bg_terrain_tiles(void) {
    /* 128KB-boundary-safe VBlank DMA_QUEUE upload of all 399 pre-baked Chrono/Mana 4bpp tiles */
    gen_dma_stage_flush();
    gen_upload_rom_tiles_dma(GEN_CHRONO_TILES, VRAM_BG_BASE, GEN_CHRONO_TILE_COUNT);

    /* Crisp 8x8 organic drifting petal / maple leaf / firefly mote for hardware SAT atmosphere */
    p8_fill(0);
    g_pix8[2 * 8 + 3] = 14; g_pix8[2 * 8 + 4] = 15;
    g_pix8[3 * 8 + 2] = 14; g_pix8[3 * 8 + 3] = 15; g_pix8[3 * 8 + 4] = 15; g_pix8[3 * 8 + 5] = 13;
    g_pix8[4 * 8 + 2] = 13; g_pix8[4 * 8 + 3] = 14; g_pix8[4 * 8 + 4] = 14;
    g_pix8[5 * 8 + 3] = 12;
    upload_pix8_to_vram(VRAM_BG_MOTE_TILE);
    gen_dma_stage_flush();
}

static void bake_ui_and_font_tiles(void) {
    /* UI Box Tiles (PAL2: 1=dark slate, 7=gold, 15=warm cream) */
    p8_fill(1); upload_pix8_to_vram(VRAM_UI_BASE + GUI_FILL);
    p8_fill(1); p8_rect(0, 0, 8, 1, 7); p8_rect(0, 1, 8, 1, 15); upload_pix8_to_vram(VRAM_UI_BASE + GUI_TOP);
    p8_fill(1); p8_rect(0, 7, 8, 1, 7); p8_rect(0, 6, 8, 1, 15); upload_pix8_to_vram(VRAM_UI_BASE + GUI_BOT);
    p8_fill(1); p8_rect(0, 0, 1, 8, 7); p8_rect(1, 0, 1, 8, 15); upload_pix8_to_vram(VRAM_UI_BASE + GUI_LEFT);
    p8_fill(1); p8_rect(7, 0, 1, 8, 7); p8_rect(6, 0, 1, 8, 15); upload_pix8_to_vram(VRAM_UI_BASE + GUI_RIGHT);
    p8_fill(1); p8_rect(0, 0, 8, 2, 7); p8_rect(0, 0, 2, 8, 7); p8_rect(1, 1, 7, 1, 15); p8_rect(1, 1, 1, 7, 15);
    upload_pix8_to_vram(VRAM_UI_BASE + GUI_TL);
    p8_fill(1); p8_rect(0, 0, 8, 2, 7); p8_rect(6, 0, 2, 8, 7); p8_rect(0, 1, 7, 1, 15); p8_rect(6, 1, 1, 7, 15);
    upload_pix8_to_vram(VRAM_UI_BASE + GUI_TR);
    p8_fill(1); p8_rect(0, 6, 8, 2, 7); p8_rect(0, 0, 2, 8, 7); p8_rect(1, 6, 7, 1, 15); p8_rect(1, 0, 1, 7, 15);
    upload_pix8_to_vram(VRAM_UI_BASE + GUI_BL);
    p8_fill(1); p8_rect(0, 6, 8, 2, 7); p8_rect(6, 0, 2, 8, 7); p8_rect(0, 6, 7, 1, 15); p8_rect(6, 0, 1, 7, 15);
    upload_pix8_to_vram(VRAM_UI_BASE + GUI_BR);

    /* True 4bpp Pixel-Art Fishing Gauge, Progress/Tension Bars & Battle Lock Icons */
    /* GUI_FISH_CAP_L (PAL2: dark slate 1, bronze 6, gold 7, cream 15, ocean 8) */
    p8_fill(1);
    p8_rect(2, 0, 6, 8, 6); p8_rect(3, 1, 5, 6, 7); p8_rect(4, 2, 4, 4, 8);
    g_pix8[1*8+3] = 15; g_pix8[1*8+4] = 15;
    upload_pix8_to_vram(VRAM_UI_BASE + GUI_FISH_CAP_L);

    /* GUI_FISH_CAP_R (PAL2) */
    p8_fill(1);
    p8_rect(0, 0, 6, 8, 6); p8_rect(0, 1, 5, 6, 7); p8_rect(0, 2, 4, 4, 8);
    g_pix8[1*8+4] = 15; g_pix8[1*8+3] = 15;
    upload_pix8_to_vram(VRAM_UI_BASE + GUI_FISH_CAP_R);

    /* GUI_FISH_WATER (PAL2: framed azure water trough with shimmer highlights) */
    p8_fill(8);
    p8_rect(0, 0, 8, 1, 6); p8_rect(0, 7, 8, 1, 6);
    p8_rect(0, 1, 8, 1, 1); p8_rect(0, 6, 8, 1, 1);
    p8_rect(1, 2, 3, 1, 9); p8_rect(5, 4, 3, 1, 9);
    g_pix8[2*8+2] = 15;
    upload_pix8_to_vram(VRAM_UI_BASE + GUI_FISH_WATER);

    /* GUI_FISH_ZONE_L / M / R (PAL3: glowing emerald catch zone with golden rim) */
    p8_fill(7);
    p8_rect(0, 0, 8, 1, 11); p8_rect(0, 7, 8, 1, 11);
    p8_rect(0, 1, 1, 6, 12); p8_rect(1, 1, 7, 1, 8); p8_rect(1, 6, 7, 1, 6);
    p8_rect(2, 2, 5, 2, 8);
    upload_pix8_to_vram(VRAM_UI_BASE + GUI_FISH_ZONE_L);

    p8_fill(7);
    p8_rect(0, 0, 8, 1, 11); p8_rect(0, 7, 8, 1, 11);
    p8_rect(0, 1, 8, 1, 8);  p8_rect(0, 6, 8, 1, 6);
    p8_rect(1, 2, 6, 2, 8);  p8_rect(3, 3, 2, 1, 12);
    upload_pix8_to_vram(VRAM_UI_BASE + GUI_FISH_ZONE_M);

    p8_fill(7);
    p8_rect(0, 0, 8, 1, 11); p8_rect(0, 7, 8, 1, 11);
    p8_rect(7, 1, 1, 6, 12); p8_rect(0, 1, 7, 1, 8); p8_rect(0, 6, 7, 1, 6);
    p8_rect(1, 2, 5, 2, 8);
    upload_pix8_to_vram(VRAM_UI_BASE + GUI_FISH_ZONE_R);

    /* GUI_BAR_BG (PAL2: recessed dark slate bar track) */
    p8_fill(1);
    p8_rect(0, 1, 8, 6, 11); p8_rect(0, 2, 8, 4, 1);
    upload_pix8_to_vram(VRAM_UI_BASE + GUI_BAR_BG);

    /* GUI_BAR_GRN (PAL3: glossy emerald catch progress segment) */
    p8_fill(1);
    p8_rect(0, 1, 8, 6, 6); p8_rect(0, 2, 8, 4, 7); p8_rect(0, 2, 7, 1, 8);
    g_pix8[2*8+1] = 12; g_pix8[2*8+2] = 12;
    upload_pix8_to_vram(VRAM_UI_BASE + GUI_BAR_GRN);

    /* GUI_BAR_RED (PAL3: glossy crimson tension meter segment) */
    p8_fill(1);
    p8_rect(0, 1, 8, 6, 9); p8_rect(0, 2, 8, 4, 10); p8_rect(0, 2, 7, 1, 11);
    g_pix8[2*8+1] = 12; g_pix8[2*8+2] = 12;
    upload_pix8_to_vram(VRAM_UI_BASE + GUI_BAR_RED);

    /* GUI_LOCK_SWORD (PAL2: 8x8 steel blade & golden hilt badge) */
    p8_fill(1);
    p8_rect(0, 0, 8, 1, 6); p8_rect(0, 7, 8, 1, 6);
    p8_rect(0, 0, 1, 8, 6); p8_rect(7, 0, 1, 8, 6);
    g_pix8[1*8+6] = 15; g_pix8[2*8+5] = 4; g_pix8[3*8+4] = 4; g_pix8[4*8+3] = 5;
    g_pix8[3*8+2] = 7;  g_pix8[4*8+2] = 7; g_pix8[5*8+3] = 7; g_pix8[5*8+4] = 7;
    g_pix8[6*8+1] = 7;  g_pix8[5*8+2] = 11;
    upload_pix8_to_vram(VRAM_UI_BASE + GUI_LOCK_SWORD);

    /* GUI_LOCK_SUN (PAL3: 8x8 radiant solar emblem badge) */
    p8_fill(1);
    p8_rect(0, 0, 8, 1, 9); p8_rect(0, 7, 8, 1, 9);
    p8_rect(0, 0, 1, 8, 9); p8_rect(7, 0, 1, 8, 9);
    p8_rect(3, 3, 2, 2, 12);
    g_pix8[1*8+3] = 11; g_pix8[1*8+4] = 11; g_pix8[6*8+3] = 11; g_pix8[6*8+4] = 11;
    g_pix8[3*8+1] = 11; g_pix8[4*8+1] = 11; g_pix8[3*8+6] = 11; g_pix8[4*8+6] = 11;
    g_pix8[2*8+2] = 10; g_pix8[2*8+5] = 10; g_pix8[5*8+2] = 10; g_pix8[5*8+5] = 10;
    upload_pix8_to_vram(VRAM_UI_BASE + GUI_LOCK_SUN);

    /* GUI_LOCK_STAR (PAL3: 8x8 arcane cyan starlight emblem badge) */
    p8_fill(1);
    p8_rect(0, 0, 8, 1, 13); p8_rect(0, 7, 8, 1, 13);
    p8_rect(0, 0, 1, 8, 13); p8_rect(7, 0, 1, 8, 13);
    p8_rect(3, 1, 2, 6, 15); p8_rect(1, 3, 6, 2, 15);
    p8_rect(3, 3, 2, 2, 12);
    upload_pix8_to_vram(VRAM_UI_BASE + GUI_LOCK_STAR);

    /* GUI_LOCK_BROKEN (PAL2: dimmed shattered lock socket) */
    p8_fill(1);
    p8_rect(0, 0, 8, 1, 11); p8_rect(0, 7, 8, 1, 11);
    p8_rect(0, 0, 1, 8, 11); p8_rect(7, 0, 1, 8, 11);
    g_pix8[2*8+2] = 5; g_pix8[3*8+3] = 5; g_pix8[4*8+4] = 5; g_pix8[5*8+5] = 5;
    g_pix8[2*8+5] = 5; g_pix8[5*8+2] = 5;
    upload_pix8_to_vram(VRAM_UI_BASE + GUI_LOCK_BROKEN);

    /* GUI_PORTAL_STAR (PAL2: delicate transparent 8x8 luminous golden/cream portal star sparkle) */
    p8_fill(0);
    g_pix8[1*8+3] = 7;  g_pix8[6*8+3] = 7;
    g_pix8[3*8+1] = 7;  g_pix8[3*8+6] = 7;
    g_pix8[2*8+3] = 7;  g_pix8[5*8+3] = 7;
    g_pix8[3*8+2] = 7;  g_pix8[3*8+5] = 7;
    g_pix8[2*8+2] = 7;  g_pix8[4*8+4] = 7;
    g_pix8[3*8+3] = 15; g_pix8[3*8+4] = 15; g_pix8[4*8+3] = 15;
    upload_pix8_to_vram(VRAM_UI_BASE + GUI_PORTAL_STAR);

    /* Fast direct-packed 8x8 full ASCII Font (ASCII 32..126, bg=1 dark slate, fg=15 warm cream) */
    for (u16 ch = 0u; ch < 95u; ch++) {
        u32 tile[8];
        u16 dst_tile;
        for (u8 y = 0u; y < 8u; y++) {
            u8 bits = GEN_FONT_5X8[ch][y];
            u32 row = 0x11111111u;
            if (bits & 0x10u) row |= 0x0E000000u;
            if (bits & 0x08u) row |= 0x00E00000u;
            if (bits & 0x04u) row |= 0x000E0000u;
            if (bits & 0x02u) row |= 0x0000E000u;
            if (bits & 0x01u) row |= 0x00000E00u;
            tile[y] = row;
        }
        if (ch < 64u) dst_tile = (u16)(VRAM_FONT_BASE + ch);
        else if (ch < 84u) dst_tile = (u16)(VRAM_FONT_EXT_A + (u16)(ch - 64u));
        else dst_tile = (u16)(VRAM_FONT_EXT_B + (u16)(ch - 84u));
        gen_dma_stage_push(dst_tile, tile, 1u);
    }
    gen_dma_stage_flush();

    /* Sweeping 4bpp Alpine Parallax Vista tiles are baked dynamically into VRAM_VISTA_BASE
     * whenever entering exploration after boot or after an illustrated cinema sequence. */
}

/* Dedicated 16-Color Full-Color World Atlas Palette (Loaded into PAL0 while Atlas is open; 0 = VDP transparent) */
static const uint32_t ATLAS_PAL_RGB[16] = {
    0x000000u, /* 0: VDP Transparent (unused in Atlas bitmap) */
    0x161322u, /* 1: Coastline / Pin Dark Shadow */
    0x1F4C82u, /* 2: Deep Cobalt Ocean (cell 0) */
    0x3EB4CCu, /* 3: Turquoise Shallows / Raft Channel (cell 1) */
    0xE87EA8u, /* 4: Coral Reef Shoals (cell 2) */
    0x5EA84Eu, /* 5: Evertale Heartland (cell 3) */
    0xE4BC62u, /* 6: Sands of Babana (cell 4) */
    0x56C49Au, /* 7: Suncrest Paradise (cell 5) */
    0xE6F0FCu, /* 8: Frostmere North (cell 6) */
    0x226E3Au, /* 9: Canopy Wilds (cell 7) */
    0xD44824u, /* 10: Cinderpeak Caldera (cell 8) */
    0x4898C8u, /* 11: Aetheris Citadel (cell 9) */
    0xC8963Eu, /* 12: Gilded Bronze Map Frame */
    0xFFF1A8u, /* 13: Golden Enterable Town/Port Pin */
    0x74D8F5u, /* 14: Sky Cyan Landmark Vista Pin */
    0x2B629Cu  /* 15: Subtle Ocean Graticule Line */
};

static u8 g_atlas_baked = 0u;
static u8 g_alder_atlas_baked = 0u;
static u8 g_vista_vram_dirty = 1u;
static u8 g_vista_has_castle = 255u;
static u8 g_terrain_vram_dirty = 0u;
static u8 g_gen_world_mons = 0u; /* 0 = Base Town/Dungeon slots, 1 = 7 Continent & Ocean Monsters */

/* Instant ROM DMA upload of the pre-baked deduplicated 4bpp World or Alderbrook Atlas.
 * Alderbrook Atlas (181 tiles) lives at VRAM_ALDER_ATLAS_BASE (1060..1240), 100% DISJOINT
 * from Alpine Parallax Vista (884..1059) -> 0ms instant open AND close with zero Vista re-bake! */
static void bake_genesis_atlas_bitmap(u8 is_alder) {
    if (is_alder) {
        gen_upload_rom_tiles_dma(GEN_ALDER_ATLAS_TILES, VRAM_ALDER_ATLAS_BASE, GEN_ALDER_ATLAS_TILE_COUNT);
        g_alder_atlas_baked = 1u;
        g_atlas_baked = 0u; /* 1060..1240 overlaps tail of 219-tile Evertale Atlas (884..1102) */
    } else {
        gen_upload_rom_tiles_dma(GEN_ATLAS_TILES, VRAM_ATLAS_BASE, GEN_ATLAS_TILE_COUNT);
        g_atlas_baked = 1u;
        g_alder_atlas_baked = 0u;
        g_vista_vram_dirty = 1u;
    }
}

/* Zero-VRAM-overhead dynamic bank swap for 7 unused World Map slots (10,22,24,27,28,30,36)
 * <-> 7 uniquely designed Continent & Ocean Monsters. Must run with g_vdp_bulk_depth == 0! */
static void gen_sync_world_monster_bank(u8 world_bank) {
    if (world_bank == g_gen_world_mons) return;
    g_gen_world_mons = world_bank;
    if (world_bank) {
        /* Slot 10: SPR_ENEMY_CORAL_CRAB (Reef Crab - PAL3) */
        p16_art(
            ".111........111."
            "1ab11......11ba1"
            "1aac1..11..1caa1"
            ".1a1111111111a1."
            "..111c1aa1c111.."
            "..19aaaaaaaa91.."
            ".19aaabbbbaaa91."
            ".19aaaccccaaa91."
            "119aaaaaaaaaa911"
            "1a199aaaaaa991a1"
            "11.1999999991.11"
            ".11.11111111.11."
            "1a1.1a1..1a1.1a1"
            "11..11....11..11"
            "................"
            "................");
        upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_BOSS_BRIAR * 4u);

        /* Slot 22: SPR_ENEMY_FROST_YETI (Frost Yeti - PAL1) */
        p16_art(
            "..11........11.."
            ".1cd11111111dc1."
            "..11deeeeeed11.."
            "..1deeeeeeeed1.."
            ".1de1b1dd1b1ed1."
            ".1de111dd111ed1."
            "1ddeee1111eeedd1"
            "1deeeeeccdeeeed1"
            "1dee1dddddd1eed1"
            "11de1dddddd1ed11"
            ".11d1deeeed1d11."
            "..11deeeeeed11.."
            "..1de111111ed1.."
            "..1dc1....1cd1.."
            "..1111....1111.."
            "................");
        upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_NPC_SHADOW_GRAN * 4u);

        /* Slot 24: SPR_ENEMY_JUNGLE_PLANT (Canopy Maw - PAL3) */
        p16_art(
            "...1111111111..."
            "..19aaaaaaaa91.."
            ".19aa111111aa91."
            ".19a1c1cc1c1a91."
            "19aa11999911aa91"
            "19a1b9aaaa9b1a91"
            ".19a1c1cc1c1a91."
            ".119aa1111aa911."
            "..116788887611.."
            ".16781677618761."
            "16781.1671.18761"
            ".111..1671..111."
            ".....167761....."
            "...1167777611..."
            "..166666666661.."
            "..111111111111..");
        upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_ENEMY_RAT * 4u);

        /* Slot 27: SPR_ENEMY_MAGMA_GOLEM (Magma Golem - PAL3) */
        p16_art(
            "....11111111...."
            "...1deeeeeed1..."
            "..1de1b11b1ed1.."
            ".11de1c11c1ed11."
            "1de1ddaaaaadd1ed"
            "1de1d9abbba9d1ed"
            "1dd1d9abcca9d1dd"
            "1dd1dd9aaa9dd1dd"
            "111.1ddddddd1.11"
            "1e1.1de9a9ed1.1e"
            "1d1..1deeed1..1d"
            "111..1d111d1..11"
            "....1dd1.1dd1..."
            "...1ddd1.1ddd1.."
            "...1111...1111.."
            "................");
        upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_BOSS_MUCKMAW * 4u);

        /* Slot 28: SPR_ENEMY_AETHER_DRONE (Aether Drone - PAL1) */
        p16_art(
            "......1111......"
            ".....1abba1....."
            "..11.111111.11.."
            ".1ab1cccccc1ba1."
            "1ab1ccddddcc1ba1"
            "1a1cdd1ee1ddc1a1"
            "1a1cd1eeee1dc1a1"
            "1a1cdd1ee1ddc1a1"
            "1ab1ccddddcc1ba1"
            ".1ab1cccccc1ba1."
            "..11.11aa11.11.."
            ".....11dd11....."
            "....1d1ee1d1...."
            ".....1.11.1....."
            "................"
            "................");
        upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_BOSS_IRONFANG * 4u);

        /* Slot 30: SPR_ENEMY_SEA_SERPENT (Tidal Serpent - PAL1) */
        p16_art(
            "......11111....."
            ".....1ee1cc1...."
            "....1ddcccc11..."
            "...1dd1b1cccd1.."
            "...1dc111ccdd1.."
            "....111677cc1..."
            ".....16777cc1..."
            "..11167777c1...."
            ".1cc67711671...."
            "1cc6771..1761..."
            "1d6771....17611."
            ".11761..11167dc1"
            "..1ee111ee111ee1"
            ".1dddeeeddddeed1"
            "..111111111111.."
            "................");
        upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_BOBBER * 4u);

        /* Slot 36: SPR_ENEMY_KRAKEN (Abyssal Kraken - PAL3) */
        p16_art(
            "....11111111...."
            "...1233443321..."
            "..12344ff44321.."
            "..123344443321.."
            "..122333333221.."
            "..121bc22cb121.."
            "..121112211121.."
            "...1223333221..."
            ".11123211232111."
            "1342212332122431"
            "1211212112121121"
            "11.13121.121311."
            "...1211...1121.."
            "..1311.....1131."
            "..11.........11."
            "................");
        upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_LOCOMOTIVE * 4u);
    } else {
        /* Restore original Town/Dungeon sprites into slots 10, 24, 27, 28, 30, 36
         * (Slot 22 Shadow Gran renders from VRAM_TALL_SPR_BASE on Genesis!) */
        p16_clear();
        p16_rect(1, 1, 14, 14, 2); p16_rect(2, 2, 12, 11, 6);
        p16_rect(3, 1, 2, 3, 10); p16_rect(11, 1, 2, 3, 10);
        p16_rect(4, 5, 3, 2, 11); p16_rect(9, 5, 3, 2, 11);
        p16_rect(4, 9, 8, 2, 10);
        upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_BOSS_BRIAR * 4u);

        p16_art(
            "................"
            "................"
            "................"
            "....111........."
            "...1da11111....."
            "..11dddeeeed11.."
            ".11d1aeeeeeeed1."
            "1a11deeeeeeeed1."
            ".111ddeddddded11"
            "...11dd1111dd1a1"
            "....1d1....1d1a1"
            "....111....1111."
            "................"
            "................"
            "................"
            "................");
        upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_ENEMY_RAT * 4u);

        p16_art(
            "....11.11.11...."
            "....1c1bc1c1...."
            "....1bbbbbb1...."
            "..111111111111.."
            ".17888777776661."
            "178c877777766661"
            "1771cb1771bc1661"
            "1771111771111661"
            "1677777777776661"
            "1671111111111661"
            "1671c1c11c1c1661"
            "1661111111111661"
            "1666677777666661"
            "1666666666666661"
            ".11666666666611."
            "..111111111111..");
        upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_BOSS_MUCKMAW * 4u);

        p16_art(
            ".11..........11."
            "1cc1.111111.1cc1"
            ".1c11deeeed11c1."
            "..11dd2222dd11.."
            "..1dd111111dd1.."
            "..1d1a1221a1d1.."
            ".1c1122222211c1."
            ".1cc11111111cc1."
            ".19aa1deed1aa91."
            "19aaa1d99d1aaa91"
            "19aa91deed19aa91"
            "19aa91d22d19aa91"
            ".19991111119991."
            "..11d11..11d11.."
            "...1dd1..1dd1..."
            "...1111..1111...");
        upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_BOSS_IRONFANG * 4u);

        p16_clear();
        p16_rect(7, 2, 2, 3, 11);
        p16_rect(5, 5, 6, 3, 9);
        p16_rect(5, 8, 6, 3, 14);
        p16_rect(3, 11, 10, 1, 13);
        upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_BOBBER * 4u);

        p16_clear();
        p16_rect(2, 1, 3, 4, 5); p16_rect(1, 1, 5, 1, 7);
        p16_rect(1, 5, 9, 7, 5); p16_rect(5, 3, 3, 2, 7);
        p16_rect(10, 2, 5, 10, 10); p16_rect(11, 4, 3, 3, 15);
        p16_rect(0, 9, 2, 4, 4);
        p16_rect(2, 12, 3, 3, 10); p16_rect(6, 12, 3, 3, 10); p16_rect(11, 12, 3, 3, 10);
        p16_rect(2, 13, 12, 1, 7);
        upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_LOCOMOTIVE * 4u);
    }
    gen_dma_stage_flush();
}

static void bake_all_sprites(void) {
    /* 0: SPR_HERO (Rowan facing DOWN idle - PAL1: forest tunic, red scarf, chestnut hair) */
    p16_clear();
    p16_rect(4, 1, 8, 4, 4); p16_rect(5, 1, 6, 2, 5);      /* Hair */
    p16_rect(4, 4, 8, 4, 2); g_pix16[5*16+6]=1; g_pix16[5*16+9]=1; /* Face & eyes */
    p16_rect(4, 8, 8, 2, 9); p16_rect(3, 9, 2, 3, 8);      /* Red scarf */
    p16_rect(3, 10, 10, 4, 6); p16_rect(5, 10, 6, 3, 7);   /* Green tunic + sleeves */
    g_pix16[12*16+3]=2; g_pix16[12*16+12]=2;               /* Hands */
    p16_rect(5, 14, 2, 2, 4); p16_rect(9, 14, 2, 2, 4);    /* Boots */
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_HERO * 4);

    /* 1: SPR_PIP (Petite ~11x13 Wingless Garden-Gnome Pip — Pose 0: Grounded Idle - PAL1) */
    hearth_bake_pip_16x16(g_pix16, 0u);
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_PIP * 4);

    /* 2: SPR_FAMILIAR_BRAMBLE (Acorn Knight - PAL1) */
    p16_clear();
    p16_rect(4, 2, 8, 4, 5); p16_rect(7, 0, 2, 2, 4);      /* Acorn cap */
    p16_rect(4, 6, 8, 6, 7); p16_rect(5, 7, 6, 4, 11);     /* Body */
    g_pix16[7*16+6]=1; g_pix16[7*16+9]=1;
    p16_rect(12, 6, 2, 6, 10);                             /* Shield/blade */
    p16_rect(5, 12, 2, 3, 4); p16_rect(9, 12, 2, 3, 4);
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_FAMILIAR_BRAMBLE * 4);

    /* 3: SPR_FAMILIAR_LUMINA (Starlight Spirit - PAL1) */
    p16_clear();
    p16_rect(6, 2, 4, 10, 13); p16_rect(3, 5, 10, 4, 13);
    p16_rect(5, 4, 6, 6, 14); p16_rect(6, 5, 4, 4, 11);
    g_pix16[6*16+6]=12; g_pix16[6*16+9]=12;
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_FAMILIAR_LUMINA * 4);

    /* 4: SPR_NPC_ELDER (Elder Wren - PAL2, clear face & eyes!) */
    p16_clear();
    p16_rect(4, 1, 8, 3, 15); p16_rect(5, 1, 6, 1, 4);     /* Silver hair crown */
    p16_rect(4, 4, 8, 4, 2);                               /* Warm face */
    g_pix16[4*16+5]=15; g_pix16[4*16+6]=15;                /* Silver brows */
    g_pix16[4*16+9]=15; g_pix16[4*16+10]=15;
    g_pix16[5*16+6]=1; g_pix16[5*16+9]=1;                  /* Crisp dark eyes */
    p16_rect(5, 7, 6, 3, 15); p16_rect(6, 9, 4, 2, 4);     /* White wizard beard */
    p16_rect(4, 10, 8, 5, 8); p16_rect(5, 11, 6, 4, 9);    /* Blue robe */
    p16_rect(12, 3, 2, 12, 11); p16_rect(12, 2, 2, 2, 7);  /* Staff & gold orb */
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_NPC_ELDER * 4);

    /* 5: SPR_NPC_CLARA (Clara with golden courage apron - PAL2) */
    p16_clear();
    p16_rect(4, 1, 8, 4, 7); p16_rect(5, 4, 6, 3, 2);
    g_pix16[5*16+6]=1; g_pix16[5*16+9]=1;
    p16_rect(4, 8, 8, 6, 10); p16_rect(6, 9, 4, 5, 15);    /* Rose dress & apron */
    p16_rect(5, 14, 2, 2, 11); p16_rect(9, 14, 2, 2, 11);
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_NPC_CLARA * 4);

    /* 6: SPR_NPC_GUARD (Guard Bram - PAL2) */
    p16_clear();
    p16_rect(4, 1, 8, 4, 5); p16_rect(5, 2, 6, 2, 4);      /* Steel helm */
    p16_rect(5, 5, 6, 3, 2); g_pix16[6*16+6]=1; g_pix16[6*16+9]=1;
    p16_rect(4, 8, 8, 6, 8); p16_rect(5, 9, 6, 3, 4);      /* Armor */
    p16_rect(12, 2, 2, 13, 5);                             /* Spear */
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_NPC_GUARD * 4);

    /* 7: SPR_ENEMY_GLOOMCAP (Purple Mushroom - PAL3) */
    p16_clear();
    p16_rect(2, 3, 12, 5, 3); p16_rect(4, 2, 8, 4, 4);
    p16_rect(4, 4, 2, 2, 12); p16_rect(10, 4, 2, 2, 12);   /* Cap spots */
    p16_rect(5, 8, 6, 6, 5); g_pix16[10*16+6]=10; g_pix16[10*16+9]=10;
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_ENEMY_GLOOMCAP * 4);

    /* 8: SPR_ENEMY_THORNLING (Briar Imp - PAL3) */
    p16_clear();
    p16_rect(3, 3, 10, 8, 6); p16_rect(5, 4, 6, 6, 7);
    p16_rect(2, 2, 2, 3, 8); p16_rect(12, 2, 2, 3, 8);
    g_pix16[6*16+6]=11; g_pix16[6*16+9]=11;                /* Glowing eyes */
    p16_rect(5, 11, 2, 4, 6); p16_rect(9, 11, 2, 4, 6);
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_ENEMY_THORNLING * 4);

    /* 9: SPR_ENEMY_DUSK_MOTH (Dusk Moth - PAL3) */
    p16_clear();
    p16_rect(1, 3, 5, 8, 3); p16_rect(10, 3, 5, 8, 3);
    p16_rect(2, 4, 3, 5, 15); p16_rect(11, 4, 3, 5, 15);
    p16_rect(6, 4, 4, 9, 2); g_pix16[5*16+7]=11; g_pix16[5*16+8]=11;
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_ENEMY_DUSK_MOTH * 4);

    /* 10: SPR_BOSS_BRIAR (Briar Warden Boss - PAL3) */
    p16_clear();
    p16_rect(1, 1, 14, 14, 2); p16_rect(2, 2, 12, 11, 6);
    p16_rect(3, 1, 2, 3, 10); p16_rect(11, 1, 2, 3, 10);   /* Crown horns */
    p16_rect(4, 5, 3, 2, 11); p16_rect(9, 5, 3, 2, 11);    /* Fiery eyes */
    p16_rect(4, 9, 8, 2, 10);                              /* Maw */
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_BOSS_BRIAR * 4);

    /* 11: SPR_WINDMILL_BLADES (PAL2) */
    p16_clear();
    p16_rect(7, 0, 2, 16, 12); p16_rect(0, 7, 16, 2, 12);
    p16_rect(6, 6, 4, 4, 7);
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_WINDMILL_BLADES * 4);

    /* 12: SPR_WAYSTONE (PAL2) */
    p16_clear();
    p16_rect(4, 2, 8, 12, 5); p16_rect(5, 3, 6, 10, 4);
    p16_rect(6, 5, 4, 5, 9); p16_rect(7, 6, 2, 3, 15);
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_WAYSTONE * 4);

    /* 13: SPR_CHEST (PAL2) */
    p16_clear();
    p16_rect(2, 5, 12, 9, 11); p16_rect(3, 6, 10, 7, 12);
    p16_rect(2, 8, 12, 2, 7); p16_rect(7, 8, 2, 3, 15);
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_CHEST * 4);

    /* 14..17: Emotes (!, Heart, ?, Spark) (PAL1 — always resident, never overwritten by zone terrain!) */
    p16_clear();
    p16_rect(3, 1, 10, 12, 1); p16_rect(4, 2, 8, 10, 11); p16_rect(4, 10, 8, 2, 10);
    p16_rect(7, 3, 2, 5, 9); p16_rect(7, 9, 2, 2, 8);
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_EMOTE_BANG * 4);

    /* 15: SPR_EMOTE_HEART — vivid scarlet/crimson heart with dark outline & bright glint (PAL1) */
    p16_clear();
    p16_rect(3, 2, 4, 5, 1); p16_rect(9, 2, 4, 5, 1);
    p16_rect(2, 3, 12, 4, 1); p16_rect(3, 7, 10, 2, 1);
    p16_rect(4, 9, 8, 2, 1); p16_rect(5, 11, 6, 1, 1);
    p16_rect(6, 12, 4, 1, 1); p16_rect(7, 13, 2, 1, 1);
    p16_rect(3, 3, 4, 4, 9); p16_rect(9, 3, 4, 4, 9);
    p16_rect(4, 4, 8, 4, 9); p16_rect(4, 7, 8, 2, 9);
    p16_rect(5, 9, 6, 2, 9); p16_rect(6, 11, 4, 1, 9); p16_rect(7, 12, 2, 1, 9);
    g_pix16[3*16+7] = 1; g_pix16[3*16+8] = 1;
    p16_rect(11, 4, 2, 3, 8); p16_rect(10, 7, 2, 2, 8);
    p16_rect(9, 9, 2, 2, 8); p16_rect(8, 11, 2, 1, 8); g_pix16[12*16+8] = 8;
    g_pix16[4*16+4] = 14; g_pix16[4*16+5] = 14; g_pix16[5*16+4] = 14;
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_EMOTE_HEART * 4);

    /* 16: SPR_EMOTE_QUESTION (PAL1) */
    p16_clear();
    p16_rect(4, 2, 8, 4, 1); p16_rect(8, 5, 4, 4, 1); p16_rect(6, 6, 4, 4, 1); p16_rect(6, 10, 4, 4, 1);
    p16_rect(5, 3, 6, 2, 11); p16_rect(9, 5, 2, 3, 10); p16_rect(7, 7, 2, 2, 11); p16_rect(7, 11, 2, 2, 11);
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_EMOTE_QUESTION * 4);

    /* 17: SPR_EMOTE_SPARK (PAL1) */
    p16_clear();
    p16_rect(7, 2, 2, 12, 10); p16_rect(2, 7, 12, 2, 10);
    p16_rect(5, 5, 6, 6, 11); p16_rect(6, 6, 4, 4, 14);
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_EMOTE_SPARK * 4);

    /* 18: SPR_HEART_ORB (Golden Courage Orb - PAL1) */
    p16_clear();
    p16_rect(4, 4, 8, 8, 10); p16_rect(5, 5, 6, 6, 11);
    p16_rect(7, 2, 2, 12, 11); p16_rect(2, 7, 12, 2, 11);
    p16_rect(6, 6, 4, 4, 14);
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_HEART_ORB * 4);

    /* 19: SPR_CHEST_OPEN (Opened Treasure Chest with flipped lid & empty interior - PAL2) */
    p16_clear();
    p16_rect(2, 2, 12, 4, 11); p16_rect(3, 3, 10, 2, 12);  /* Flipped-back lid */
    p16_rect(2, 5, 12, 1, 7);                              /* Brass rim */
    p16_rect(3, 6, 10, 3, 1);                              /* Dark hollow interior */
    p16_rect(2, 9, 12, 5, 11); p16_rect(3, 10, 10, 3, 12); /* Lower chest front */
    p16_rect(2, 9, 12, 1, 7); p16_rect(7, 9, 2, 2, 15);    /* Open brass clasp */
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_CHEST_OPEN * 4);

    /* 20: SPR_NPC_MOUSE (Whiskerburgh Anthropomorphic Mouse - PAL2) */
    p16_clear();
    p16_rect(2, 1, 4, 4, 4); p16_rect(10, 1, 4, 4, 4);     /* Round mouse ears */
    p16_rect(3, 2, 2, 2, 10); p16_rect(11, 2, 2, 2, 10);   /* Pink inner ears */
    p16_rect(4, 4, 8, 4, 15); p16_rect(5, 6, 6, 2, 2);     /* Snout & cheeks */
    g_pix16[5*16+6]=1; g_pix16[5*16+9]=1; g_pix16[7*16+7]=10; g_pix16[7*16+8]=10;
    p16_rect(4, 8, 8, 6, 8); p16_rect(5, 9, 6, 4, 7);      /* Market vest */
    p16_rect(5, 14, 2, 2, 11); p16_rect(9, 14, 2, 2, 11);
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_NPC_MOUSE * 4);

    /* 21: SPR_NPC_PIG (Boarhold Anthropomorphic Pig - PAL2) */
    p16_clear();
    p16_rect(3, 1, 3, 3, 10); p16_rect(10, 1, 3, 3, 10);   /* Pig ears */
    p16_rect(4, 3, 8, 5, 10); p16_rect(5, 5, 6, 3, 2);     /* Face & snout */
    g_pix16[4*16+6]=1; g_pix16[4*16+9]=1;                  /* Eyes */
    g_pix16[6*16+7]=1; g_pix16[6*16+8]=1;                  /* Snout nostrils */
    p16_rect(3, 8, 10, 6, 5); p16_rect(5, 9, 6, 4, 7);     /* Apron / jerkin */
    p16_rect(4, 14, 3, 2, 11); p16_rect(9, 14, 3, 2, 11);
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_NPC_PIG * 4);

    /* 22: SPR_NPC_SHADOW_GRAN (Twisted Shadow of Grandmother - PAL3) */
    p16_clear();
    p16_rect(3, 1, 10, 6, 2); p16_rect(4, 2, 8, 4, 3);     /* Dark violet hood */
    p16_rect(5, 4, 6, 3, 1);                               /* Hollow shadowed face */
    g_pix16[5*16+6]=11; g_pix16[5*16+9]=11;                /* Uncanny glowing eyes */
    p16_rect(3, 7, 10, 8, 2); p16_rect(5, 8, 6, 6, 3);     /* Tattered cloak */
    p16_rect(2, 12, 2, 3, 4); p16_rect(12, 12, 2, 3, 4);   /* Shadow wisps */
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_NPC_SHADOW_GRAN * 4);

    /* 23: SPR_PET_MILO (Mido — Amber Mountain Fox-Kit with Crimson Scarf & Bell - PAL1) */
    p16_clear();
    p16_rect(4, 1, 2, 3, 4); p16_rect(10, 1, 2, 3, 4);     /* Pointed dark-tipped fox ears */
    p16_rect(5, 3, 6, 5, 10); p16_rect(6, 5, 4, 3, 14);    /* Amber fox head + cream snout */
    g_pix16[5*16+6]=1; g_pix16[5*16+9]=1; g_pix16[7*16+7]=1;
    p16_rect(4, 8, 8, 2, 9); g_pix16[9*16+7]=11; g_pix16[9*16+8]=11; /* Crimson scarf & brass bell */
    p16_rect(4, 10, 8, 4, 10); p16_rect(6, 10, 4, 3, 14);  /* Body & cream chest */
    p16_rect(12, 7, 3, 4, 10); p16_rect(13, 6, 2, 2, 14);  /* Bushy cream-tipped fox tail */
    p16_rect(5, 14, 2, 2, 4); p16_rect(9, 14, 2, 2, 4);    /* Dark fox paws */
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_PET_MILO * 4);

    /* 24: SPR_ENEMY_RAT (Gutter Rat - PAL3) */
    p16_art(
        "................"
        "................"
        "................"
        "....111........."
        "...1da11111....."
        "..11dddeeeed11.."
        ".11d1aeeeeeeed1."
        "1a11deeeeeeeed1."
        ".111ddeddddded11"
        "...11dd1111dd1a1"
        "....1d1....1d1a1"
        "....111....1111."
        "................"
        "................"
        "................"
        "................");
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_ENEMY_RAT * 4);

    /* 25: SPR_ENEMY_SLIME (Mire Slime - PAL3) */
    p16_art(
        "................"
        "................"
        ".....111111....."
        "...1178887711..."
        "..178cc8877761.."
        ".178c8877777661."
        ".17777777776661."
        ".1771b1771b1661."
        "1777111771116661"
        "1777777777766661"
        "1677711111166661"
        "1667777777666661"
        "1666666666666661"
        ".11666666666611."
        "..111111111111.."
        "................");
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_ENEMY_SLIME * 4);

    /* 26: SPR_ENEMY_BOAR (Boar Halberdier - PAL3) */
    p16_art(
        "......1111...11."
        "....11a99a1.1ee1"
        "...1deeeee1.1ed1"
        "...1d1111d1.11e1"
        "...13344331..1d1"
        "..13b3443b31.1d1"
        "..1c333333c1.1d1"
        "..11c1111c11.1d1"
        "..19aa99aa9111d1"
        ".19a9deed9a911d1"
        ".19a9deed9a911d1"
        "..1199999911.1d1"
        "...1d1111d1..1d1"
        "...1d1..1d1..1d1"
        "...111..111..111"
        "................");
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_ENEMY_BOAR * 4);

    /* 27: SPR_BOSS_MUCKMAW (King Muckmaw Sewer Boss - PAL3) */
    p16_art(
        "....11.11.11...."
        "....1c1bc1c1...."
        "....1bbbbbb1...."
        "..111111111111.."
        ".17888777776661."
        "178c877777766661"
        "1771cb1771bc1661"
        "1771111771111661"
        "1677777777776661"
        "1671111111111661"
        "1671c1c11c1c1661"
        "1661111111111661"
        "1666677777666661"
        "1666666666666661"
        ".11666666666611."
        "..111111111111..");
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_BOSS_MUCKMAW * 4);

    /* 28: SPR_BOSS_IRONFANG (Lord Ironfang Arc Boss - PAL3) */
    p16_art(
        ".11..........11."
        "1cc1.111111.1cc1"
        ".1c11deeeed11c1."
        "..11dd2222dd11.."
        "..1dd111111dd1.."
        "..1d1a1221a1d1.."
        ".1c1122222211c1."
        ".1cc11111111cc1."
        ".19aa1deed1aa91."
        "19aaa1d99d1aaa91"
        "19aa91deed19aa91"
        "19aa91d22d19aa91"
        ".19991111119991."
        "..11d11..11d11.."
        "...1dd1..1dd1..."
        "...1111..1111...");
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_BOSS_IRONFANG * 4);

    /* 29: SPR_HOLLOW_OAK (Miniature Gnarled Ancient Hollow Oak Tree Gate - PAL2) */
    p16_art(
        "....11111111...."
        "..116788887611.."
        ".16788777788761."
        "1677778888777761"
        "1667766776677661"
        ".16666666666661."
        "..111b6666b111.."
        "...1bbccccbb1..."
        "...1bc1111cb1..."
        "..1bbc1991cbb1.."
        "..1bc19ff91cb1.."
        "..1bc19ff91cb1.."
        ".1bbc19ff91cbb1."
        "1bbb11999911bbb1"
        "1bb1..1111..1bb1"
        ".11..........11.");
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_HOLLOW_OAK * 4);

    /* 30: SPR_BOBBER (Fishing Bobber - PAL1) */
    p16_clear();
    p16_rect(7, 2, 2, 3, 11);                              /* Tip stem */
    p16_rect(5, 5, 6, 3, 9);                               /* Red top half */
    p16_rect(5, 8, 6, 3, 14);                              /* White bottom half */
    p16_rect(3, 11, 10, 1, 13);                            /* Water ripple */
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_BOBBER * 4);

    /* Slots 31..35 (Townsfolk, Mara, Barnaby, Maple, Jasper) always render as 16x24 tall sprites
     * from VRAM_TALL_SPR_BASE; their 20 unused 16x16 tiles hold lowercase ASCII 96..115 (VRAM_FONT_EXT_A). */

    /* 36: SPR_LOCOMOTIVE (Alderbrook Mountain Steam Engine - PAL2) */
    p16_clear();
    p16_rect(2, 1, 3, 4, 5); p16_rect(1, 1, 5, 1, 7);       /* Smokestack & brass lip */
    p16_rect(1, 5, 9, 7, 5); p16_rect(5, 3, 3, 2, 7);       /* Iron boiler & brass dome */
    p16_rect(10, 2, 5, 10, 10); p16_rect(11, 4, 3, 3, 15);  /* Cab & glowing window */
    p16_rect(0, 9, 2, 4, 4);                                /* Cowcatcher */
    p16_rect(2, 12, 3, 3, 10); p16_rect(6, 12, 3, 3, 10); p16_rect(11, 12, 3, 3, 10);
    p16_rect(2, 13, 12, 1, 7);                              /* Coupling rod */
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_LOCOMOTIVE * 4);

    /* Slots 37..39 (Tessa, Corin, Sentinel) always render as 16x24 tall sprites from VRAM_TALL_SPR_BASE;
     * their 12 unused 16x16 tiles hold lowercase ASCII 116..126 (VRAM_FONT_EXT_B). */

    /* 40: SPR_RAFT (Cedar Log Raft - PAL1) */
    p16_clear();
    p16_rect(1, 3, 14, 10, 4); p16_rect(2, 4, 12, 8, 5);
    p16_rect(1, 6, 14, 1, 10); p16_rect(1, 10, 14, 1, 10);
    p16_rect(4, 3, 1, 10, 1);  p16_rect(8, 3, 1, 10, 1); p16_rect(11, 3, 1, 10, 1);
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_RAFT * 4);

    /* 41: SPR_ENEMY_SCORPION (Dune Scorpion - PAL3) */
    p16_art(
        "......1111......"
        ".....1cb1a1....."
        ".....11..191...."
        "..........1a1..."
        ".111......19a1.."
        "1a1.1.....1a91.."
        "1aa111111119a1.."
        ".119a1b1aa9aa1.."
        "..1a9aaa9aaa91.."
        "..119999999911.."
        "...1a11911a11a1."
        "..11.11.11.11.1."
        ".11..1..1...11.."
        "................"
        "................"
        "................");
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_ENEMY_SCORPION * 4);

    /* 42: SPR_ENEMY_SANDWORM (Giant Sandworm - PAL3) */
    p16_art(
        "....11111111...."
        "..11aabbbbaa11.."
        ".1ab11111111ba1."
        "1aa1c11cc11c1aa1"
        "1a911111111119a1"
        "1ab1c111111c1ba1"
        "1a911c1cc1c119a1"
        ".1aa11111111aa1."
        ".199aaaaaaaa991."
        "..119999999911.."
        ".1aabbbbbbbbaa1."
        "1a99aaaaaaaa99a1"
        "1999999999999991"
        ".11aabbbbbbaa11."
        "..119999999911.."
        "...1111111111...");
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_ENEMY_SANDWORM * 4);

    /* 43: SPR_FAUNA_CAMEL (Desert Camel - PAL2) */
    p16_art(
        "................"
        ".....1111....11."
        "....177761..1771"
        "...177a7761.1711"
        "..177aaa77611761"
        ".17777777777761."
        "16777777777761.."
        "1166777777661..."
        "..1666666661...."
        "..1166116611...."
        "...161..161....."
        "...161..161....."
        "...161..161....."
        "...1b1..1b1....."
        "...111..111....."
        "................");
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_FAUNA_CAMEL * 4);

    /* 44: SPR_FAUNA_PENGUIN (Frostmere Penguin - PAL2) */
    p16_art(
        "................"
        ".....111111....."
        "....18888881...."
        "...188f18f181..."
        "...1881177181..."
        "...1888777881..."
        "..18814ff41881.."
        ".18814ffff41881."
        ".18114ffff41181."
        ".11.14ffff41.11."
        "....14ffff41...."
        "....184ff481...."
        "....11888811...."
        "...1771111771..."
        "...1111..1111..."
        "................");
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_FAUNA_PENGUIN * 4);

    /* 45: SPR_FAUNA_MONKEY (Canopy Monkey - PAL2) */
    p16_art(
        "................"
        "....1111111....."
        ".111bcbbbcb111.."
        "12b1b22b22b1b21."
        "11b121222121b11."
        "..11222322211..."
        "...112222211..11"
        "...1bcbbbcb1.1b1"
        "..1b2c222c2b11b1"
        "..1b1b222b1b111."
        "..11.1bbb1.11..."
        ".....1b1b1......"
        "....1b1.1b1....."
        "....121.121....."
        "....111.111....."
        "................");
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_FAUNA_MONKEY * 4);

    /* 46: SPR_FAUNA_ROBOT (Aetheris Automaton - PAL2) */
    p16_art(
        ".......11......."
        "......1771......"
        ".......11......."
        "...1111111111..."
        "..145555555541.."
        "..1419f99f9141.."
        "..141999999141.."
        "...1111111111..."
        ".11145555554111."
        "1541459ff9541451"
        "1511459999541151"
        ".11.14555541.11."
        "....11111111...."
        "....15411451...."
        "....14411441...."
        "....11111111....");
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_FAUNA_ROBOT * 4);

    /* 47: SPR_NPC_SHIPWRIGHT (Shipwright Orin - PAL2) */
    p16_clear();
    p16_rect(3, 1, 10, 3, 8);  p16_rect(4, 4, 8, 4, 2);
    g_pix16[5*16+6]=1; g_pix16[5*16+9]=1;
    p16_rect(4, 7, 8, 2, 11);
    p16_rect(3, 9, 10, 5, 9);  p16_rect(5, 9, 6, 5, 11);
    p16_rect(5, 14, 2, 2, 4);  p16_rect(9, 14, 2, 2, 4);
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_NPC_SHIPWRIGHT * 4);

    /* 48: SPR_BABANA_STALL (Golden Babana Stall - PAL2) */
    p16_clear();
    p16_rect(1, 1, 14, 4, 7);  p16_rect(2, 2, 12, 2, 10);
    p16_rect(2, 5, 2, 10, 11); p16_rect(12, 5, 2, 10, 11);
    p16_rect(1, 9, 14, 5, 11); p16_rect(4, 7, 8, 3, 7);
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_BABANA_STALL * 4);

    /* 49: SPR_NPC_WITCH (Witch Morwen - pointed hat, violet cloak, gold buckle - PAL2) */
    p16_art(
        "......111......."
        ".....18851......"
        "....1885581....."
        "...185577581...."
        ".11188877888111."
        "1888888888888881"
        ".111f222222f111."
        "...1f212212f1..."
        "...1f222222f1..."
        "..188557755881.."
        ".18858877885881."
        ".18588555588581."
        ".18585555558581."
        "..188885588881.."
        "...1881..1881..."
        "...1111..1111...");
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_NPC_WITCH * 4);

    /* 50: SPR_FAUNA_FROG (Swamp Frog / Puddle - bright emerald & gold eyes - PAL1) */
    p16_art(
        "................"
        "................"
        "................"
        "...111....111..."
        "..17b111111b71.."
        "..171f7777f171.."
        ".16777777777761."
        ".16677777777661."
        "1666772222776661"
        "1676622222266761"
        "1666622222266661"
        ".16666222266661."
        ".16166666666161."
        "1771161111611771"
        "111..11..11..111"
        "................");
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_FAUNA_FROG * 4);

    /* 51: SPR_FAUNA_DEER (Woodland Stag / Deer with antlers - PAL2) */
    p16_art(
        "..1.1....1.1...."
        "...1b1..1b1....."
        "....1b11b1......"
        "...1bb77bb1....."
        "..1b1b77b1b1...."
        "..1bb7777bb1...."
        "...11777711111.."
        "....177777777b1."
        "...1777777777bb1"
        "...1772222777bb1"
        "...177777777711."
        "....171..171...."
        "....1b1..1b1...."
        "....1b1..1b1...."
        "....181..181...."
        "....111..111....");
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_FAUNA_DEER * 4);

    /* 52: Timed-Hit / Parry Ring Marker (PAL3) */
    p16_clear();
    p16_rect(3, 1, 10, 2, 11); p16_rect(3, 13, 10, 2, 11);
    p16_rect(1, 3, 2, 10, 11); p16_rect(13, 3, 2, 10, 11);
    p16_rect(6, 6, 4, 4, 15);
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_TIMED_RING_SLOT * 4);

    /* 54: SPR_EMBERFOX_SLOT (Bespoke Elemental Fire-Fox Familiar — Blazing Tail, Flame Mane, Soot Paws - PAL1) */
    p16_art(
        "..11......11...."
        ".1bb1....1ba11.."
        "1b9a11..189ab1.."
        "1989b1..1899911."
        "1889a1.1889b991."
        ".189a1.189991e1."
        "..189111ab99991."
        "..18998abb98811."
        "...1889ab9981..."
        "...188999881...."
        "...188888881...."
        "...181111181...."
        "..1f81...18f1..."
        "..1ff1...1ff1..."
        "..1111...1111..."
        "................");
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_EMBERFOX_SLOT * 4);

    /* 55: SPR_BATTLE_VFX_SLOT (Star / Solar / Slash Choreography Burst - PAL3) */
    p16_clear();
    p16_rect(7, 0, 2, 16, 11); p16_rect(0, 7, 16, 2, 11);
    p16_rect(3, 3, 10, 10, 15);
    p16_rect(5, 5, 6, 6, 12);
    p16_rect(2, 2, 2, 2, 10); p16_rect(12, 2, 2, 2, 10);
    p16_rect(2, 12, 2, 2, 10); p16_rect(12, 12, 2, 2, 10);
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_BATTLE_VFX_SLOT * 4);

    /* 56: SPR_ATLAS_HERO_SLOT (Blinking Compass Beacon for Rowan on World Atlas - PAL1/PAL3) */
    p16_clear();
    p16_rect(7, 2, 2, 12, 1);  p16_rect(2, 7, 12, 2, 1);
    p16_rect(4, 4, 8, 8, 1);   p16_rect(5, 5, 6, 6, 9);
    p16_rect(6, 6, 4, 4, 11);  g_pix16[7*16+7] = 14; g_pix16[7*16+8] = 14;
    g_pix16[3*16+7] = 11; g_pix16[3*16+8] = 11;
    g_pix16[12*16+7] = 11; g_pix16[12*16+8] = 11;
    g_pix16[7*16+3] = 11; g_pix16[8*16+3] = 11;
    g_pix16[7*16+12] = 11; g_pix16[8*16+12] = 11;
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_ATLAS_HERO_SLOT * 4);

    /* 57: SPR_ATLAS_RETICLE_SLOT (Designer Continent Warp Reticle Corners - PAL3/PAL1) */
    p16_clear();
    p16_rect(1, 1, 5, 2, 11);  p16_rect(1, 1, 2, 5, 11);
    p16_rect(10, 1, 5, 2, 11); p16_rect(13, 1, 2, 5, 11);
    p16_rect(1, 13, 5, 2, 11); p16_rect(1, 10, 2, 5, 11);
    p16_rect(10, 13, 5, 2, 11); p16_rect(13, 10, 2, 5, 11);
    g_pix16[2*16+2] = 15; g_pix16[2*16+13] = 15;
    g_pix16[13*16+2] = 15; g_pix16[13*16+13] = 15;
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_ATLAS_RETICLE_SLOT * 4);

    /* 58: SPR_FISH_ICON_SLOT (16x16 Storybook Swimming & Trophy Fish facing RIGHT - PAL1) */
    p16_clear();
    p16_rect(1, 5, 3, 6, 12);  g_pix16[4*16+1] = 13; g_pix16[11*16+1] = 13; /* Forked tail fin */
    g_pix16[7*16+1] = 0;       g_pix16[8*16+1] = 0;
    p16_rect(4, 4, 8, 8, 13);  p16_rect(5, 3, 6, 10, 13);                   /* Shimmering body */
    p16_rect(6, 2, 4, 2, 12);                                               /* Dorsal fin */
    p16_rect(12, 5, 3, 6, 13); p16_rect(14, 6, 2, 4, 14);                   /* Nose & snout */
    p16_rect(6, 5, 6, 2, 14);                                               /* Silver dorsal highlight */
    p16_rect(5, 9, 7, 3, 10);  p16_rect(6, 10, 5, 2, 11);                   /* Golden belly */
    p16_rect(7, 12, 3, 2, 9);                                               /* Ventral fin */
    g_pix16[6*16+12] = 1;      g_pix16[6*16+13] = 14;                       /* Eye & glint */
    g_pix16[7*16+10] = 12;     g_pix16[8*16+10] = 12;                       /* Gill arc */
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_FISH_ICON_SLOT * 4);

    /* 59 & 60: Petite ~11x13 Wingless Garden-Gnome Pip Hop & Landing Squash (PAL1) */
    hearth_bake_pip_16x16(g_pix16, 1u);
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_PIP_HOP_SLOT * 4);
    hearth_bake_pip_16x16(g_pix16, 2u);
    upload_pix16_sprite_to_vram(VRAM_SPR_BASE + SPR_PIP_SQUASH_SLOT * 4);

    /* Tall 16x24 Hardware Sprites (SPRITE_SIZE(2,3), 6 column-major tiles each):
     * Slot 0 = Rowan (dynamically updated via VBlank DMA_QUEUE on pose change),
     * Slots 1..13 = Grandma Mara + 12 key adult NPCs! */
    {
        static const u8 TALL_NPCS[13] = {
            SPR_NPC_MARA, SPR_NPC_ELDER, SPR_NPC_CLARA, SPR_NPC_GUARD,
            SPR_NPC_BARNABY, SPR_NPC_MAPLE, SPR_NPC_JASPER, SPR_NPC_TESSA,
            SPR_NPC_CORIN, SPR_NPC_SENTINEL, SPR_NPC_TOWNSFOLK,
            SPR_NPC_SHADOW_GRAN, SPR_NPC_SHIPWRIGHT
        };
        u32 tmp_tiles[48];
        gen_dma_stage_flush();
        gen_upload_rom_tiles_dma(ROWAN_GEN_TILES[0], VRAM_TALL_SPR_BASE, 6u);
        g_last_rowan_key = 0u;

        for (u8 i = 0; i < 13u; i++) {
            hearth_bake_npc_16x24(g_pix24, TALL_NPCS[i], 0u);
            pack_pix16x24_sprite_to_buf(g_pix24, tmp_tiles);
            gen_dma_stage_push((u16)(VRAM_TALL_SPR_BASE + (u16)(i + 1u) * 6u), tmp_tiles, 6u);
        }
        gen_dma_stage_flush();
    }
}

static u8 gen_wm_blade_col(s16 along, s16 perp) {
    if (along < 4 || along > 30) return 0u;
    if (along >= 29 && perp >= -2 && perp <= 9) return 1u;
    if (perp >= -3 && perp <= -2 && along <= 29) return 1u;
    if (perp >= -1 && perp <= 1) {
        if (perp == 1 && along < 9) return 1u;
        return (perp == 0) ? 12u : 11u;
    }
    if (along >= 9 && along <= 28 && perp >= 2 && perp <= 9) {
        if (perp >= 8) return 1u;
        if (along <= 10 || along >= 27) return 11u;
        if ((along >= 15 && along <= 16) || (along >= 21 && along <= 22) || (perp == 5)) return 12u;
        return (perp <= 4) ? 4u : 15u;
    }
    return 0u;
}

/* Pre-bake 4 smooth rotational frames for full 32x32 lattice-sail windmill blades (TL + TR; BL/BR via HV-flip) */
static void bake_env_anim_frames(void) {
    for (u8 f = 0; f < 4u; f++) {
        u8 a = (u8)(f << 2);
        s16 ca = (s16)HEARTH_SIN64[(a + 16u) & 63u];
        s16 sa = (s16)HEARTH_SIN64[a & 63u];
        for (u8 q = 0u; q < 2u; q++) {
            u8 x_off = (u8)(q << 4);
            p16_clear();
            for (u8 py = 0u; py < 16u; py++) {
                s16 dy = (s16)(((s16)py << 1) - 31);
                for (u8 lx = 0u; lx < 16u; lx++) {
                    s16 px = (s16)(x_off + lx);
                    s16 dx = (s16)((px << 1) - 31);
                    s16 r2 = (s16)(dx * dx + dy * dy);
                    u8 c;
                    if (r2 <= 18) c = 7u;
                    else if (r2 <= 36) c = 6u;
                    else if (r2 <= 52) c = 1u;
                    else {
                        s16 u = (s16)((dx * ca + dy * sa) >> 7);
                        s16 v = (s16)((-dx * sa + dy * ca) >> 7);
                        s16 a1 = (u >= 0) ? u : (s16)(-u);
                        s16 p1 = (u >= 0) ? v : (s16)(-v);
                        s16 a2 = (v >= 0) ? v : (s16)(-v);
                        s16 p2 = (v >= 0) ? (s16)(-u) : u;
                        u8 c2;
                        c = gen_wm_blade_col(a1, p1);
                        c2 = gen_wm_blade_col(a2, p2);
                        if (c2 != 0u && (c == 0u || c == 1u)) c = c2;
                    }
                    g_pix16[(u16)((u16)py * 16u + (u16)lx)] = c;
                }
            }
            pack_pix16_sprite_to_buf(g_anim_windmill[f] + (q ? 32u : 0u));
        }
    }
    gen_dma_stage_push((u16)(VRAM_SPR_BASE + SPR_WINDMILL_BLADES * 4u), g_anim_windmill[0], 4u);
    gen_dma_stage_push((u16)(VRAM_SPR_BASE + SPR_WINDMILL_TR_SLOT * 4u), g_anim_windmill[0] + 32u, 4u);
    gen_dma_stage_flush();
}

static void tick_env_animations(u32 frame_count) {
    u8 af = (u8)((frame_count >> 3) & 3u); /* Smooth ~7.5 Hz environmental cycle */
    if (af == g_last_env_frame) return;
    g_last_env_frame = af;

    /* Stream 30 animated Chrono water/flower/grass/rune/shoreline tiles (960 B) + 8 windmill tiles (256 B) */
    gen_queue_rom_tiles_dma((const u32 *)GEN_CHRONO_ANIM[af], (u16)(VRAM_BG_BASE + 1u), GEN_CHRONO_ANIM_COUNT);
    VDP_loadTileData(g_anim_windmill[af],       VRAM_SPR_BASE + SPR_WINDMILL_BLADES * 4u,  4, DMA_QUEUE);
    VDP_loadTileData(g_anim_windmill[af] + 32u, VRAM_SPR_BASE + SPR_WINDMILL_TR_SLOT * 4u, 4, DMA_QUEUE);
}

/* ============================================================================
 * 3. CHRONO/MANA 188-METATILE AUTOTILER, PAL3 PARALLAX VISTA & 64x64 STREAMING
 * ============================================================================ */
static u8  g_gen_bg_meta[HEARTH_MAX_MAP_CELLS];
static u16 g_vista_map[8][32];

static void bake_genesis_zone_metas(void) {
    if (g_hearth.is_world_map) return;
    u16 mw = (u16)(g_hearth.map_w ? g_hearth.map_w : HEARTH_MAP_W);
    u16 mh = (u16)(g_hearth.map_h ? g_hearth.map_h : HEARTH_MAP_H);
    /* O(1) lazy cache invalidation (~0.02ms!): resolve cells on demand only as they enter viewport! */
    hearth_memset(g_gen_bg_meta, 0xFF, (size_t)mw * (size_t)mh);
}

static u8 gen_get_local_meta(u16 mx, u16 my, u16 idx, u16 mw, u16 mh) {
    u8 m = g_gen_bg_meta[idx];
    if (m != 0xFFu) return m;
    const u8 *p1 = g_hearth.map_bg1;
    const u8 *p2 = g_hearth.map_bg2;
    u8 t   = p1[idx];
    u8 ov  = p2[idx];
    u16 row_off = (u16)(idx - mx);
    u16 n_off = (my > 0u) ? (u16)(row_off - mw) : row_off;
    u16 s_off = ((u16)(my + 1u) < mh) ? (u16)(row_off + mw) : row_off;
    u16 mx_l = (mx > 0u) ? (u16)(mx - 1u) : mx;
    u16 mx_r = ((u16)(mx + 1u) < mw) ? (u16)(mx + 1u) : mx;
    u8 flags = (t == (u8)T_WATER || t == (u8)T_FORD || t == (u8)T_RAPIDS || t == (u8)T_BRIDGE)
        ? hearth_local_tile_flags(p1, mx, my, mw, mh) : 0u;
    if (g_hearth.zone_id == (u8)ZONE_ALDER_GRAVEYARD) flags |= 8u;
    if (g_hearth.zone_id == (u8)ZONE_HOLLOW_GLADE) {
        flags |= 16u;
        if (g_hearth.ch1_step >= 6u || g_hearth.story_stage >= (u8)STORY_EVERTALE_AWAKENED) flags |= 32u;
    }
    if (g_hearth.zone_id == (u8)ZONE_ROWAN_UPSTAIRS && g_hearth.ch1_step >= 6u &&
        (g_hearth.time_of_day == (u8)TOD_NIGHT || g_hearth.story_stage < (u8)STORY_EVERTALE_AWAKENED)) {
        flags |= 64u;
    }
    m = hearth_resolve_chrono_meta(
        t, ov,
        p1[(u16)(n_off + mx)], p1[(u16)(s_off + mx)],
        p1[(u16)(row_off + mx_l)], p1[(u16)(row_off + mx_r)],
        p1[(u16)(n_off + mx_l)], p1[(u16)(n_off + mx_r)],
        p1[(u16)(s_off + mx_l)], p1[(u16)(s_off + mx_r)],
        mx, my, flags);
    g_gen_bg_meta[idx] = m;
    return m;
}

static inline u16 gen_meta_attr(u16 raw) {
    return (u16)(raw + VRAM_BG_BASE);
}

/* Sweeping continuous 256px-wide alpine mountain skyline height & slope (1:1 parity with SNES) */
static u8 gen_vista_mtn_y(u16 px, u8 *out_lit) {
    static const u16 KNOT_X[12] = {
        0u, 22u, 48u, 76u, 102u, 130u, 158u, 180u, 206u, 228u, 244u, 256u
    };
    static const u8 KNOT_Y[12] = {
        38u, 26u, 14u, 32u, 22u, 8u, 30u, 18u, 36u, 20u, 32u, 38u
    };
    u16 x8 = (u16)(px & 255u);
    u8 k;
    for (k = 0u; k < 11u; k++) {
        if (x8 < KNOT_X[k + 1u]) break;
    }
    u16 x0 = KNOT_X[k], x1 = KNOT_X[k + 1u];
    u8 y0 = KNOT_Y[k], y1 = KNOT_Y[k + 1u];
    u16 dx = (u16)(x1 - x0);
    if (dx == 0u) dx = 1u;
    s16 dy = (s16)y1 - (s16)y0;
    *out_lit = (dy < 0) ? 1u : 0u;
    return (u8)((s16)y0 + (((s16)(x8 - x0) * dy) / (s16)dx));
}

static u8 gen_vista_pine_y(u16 px) {
    u8 base = (u8)(50u + (((px >> 3) + (px >> 4)) & 3u));
    u8 tree = (u8)(px & 7u);
    u8 spire = (tree == 3u || tree == 4u) ? 5u
             : ((tree == 2u || tree == 5u) ? 3u
             : ((tree == 1u || tree == 6u) ? 1u : 0u));
    u8 vary = (u8)(((px * 5u) >> 3) & 3u);
    return (u8)(base - spire - vary);
}

static u8 gen_want_vista_castle(void) {
    return (u8)((g_hearth.zone_id == ZONE_SUNHILL_MARKET ||
                 g_hearth.zone_id == ZONE_CASTLE_GATE) ? 1u : 0u);
}

/* Distant Castle Aurelia 3-tower royal silhouette for Sunhill Market & Castle Gate BG_B parallax (PAL3) */
static u8 gen_vista_castle_px(u16 px, u16 py) {
    s16 dx, adx, hw, tdx, atdx;
    if (px < 152u || px > 216u || py < 14u || py > 52u) return 0u;
    dx = (s16)px - 184;
    adx = (dx < 0) ? (s16)(-dx) : dx;

    /* Central Keep royal crimson pennant & golden finial (py 14..16) */
    if (py <= 16u) {
        if (dx == 0) return 14u;
        if (py <= 15u && dx >= 1 && dx <= 6) return 13u;
        return 0u;
    }
    /* Central Keep pitched royal cobalt spire (py 17..25) */
    if (py <= 25u && adx <= 10) {
        hw = (s16)(2 + ((s16)py - 17));
        if (adx <= hw) {
            if (adx == hw) return 1u;
            return (dx < 0) ? 3u : 2u;
        }
    }
    /* Central Keep gleaming white-marble tower (py 26..52, adx <= 9) */
    if (py >= 26u && adx <= 9) {
        if (adx == 9) return 1u;
        if (py == 26u) return 1u;
        if (py >= 43u && adx <= 3) return 1u; /* Arched portcullis gate */
        if (py >= 30u && py <= 35u && (adx == 4 || adx == 5)) return 1u; /* Keep lancet windows */
        if (py >= 28u && py <= 30u && adx <= 1) return 14u; /* Golden sun crest */
        return (dx > 3) ? 8u : ((dx < -3) ? 5u : 9u);
    }
    /* Flanking West & East Watchtowers centered at dx = +/-22 */
    tdx = (s16)(adx - 22);
    atdx = (tdx < 0) ? (s16)(-tdx) : tdx;
    if (py >= 20u && py <= 21u && atdx == 0) return 14u;
    if (py >= 22u && py <= 29u && atdx <= 6) {
        hw = (s16)(1 + ((((s16)py - 22) * 5) / 7));
        if (atdx <= hw) {
            if (atdx == hw) return 1u;
            return (tdx < 0) ? 3u : 2u;
        }
    }
    if (py >= 30u && atdx <= 5) {
        if (atdx == 5 || py == 30u) return 1u;
        if (py >= 34u && py <= 38u && atdx <= 1) return 1u;
        return (tdx > 1) ? 8u : ((tdx < -1) ? 5u : 9u);
    }
    /* Crenellated white-marble curtain walls connecting towers to keep (py 36..52) */
    if (py >= 36u && adx >= 9 && adx <= 22) {
        if (py <= 37u) {
            return ((adx & 3) <= 1) ? 5u : 0u;
        }
        if (py == 38u) return 5u;
        return (py == 39u) ? 9u : 8u;
    }
    return 0u;
}

/* Bake full-resolution 256x64px (32x8 tiles) 4bpp Alpine Parallax Vista into VRAM_VISTA_BASE!
 * Uses PAL3 Chrono sky/snow/rock indices (2..4 sky, 5 snow/clouds, 6..9 rock, 1/10 foothills)
 * so the skyline shifts seamlessly across Morning, Afternoon, Dusk & Night! */
static void bake_genesis_parallax_vista(u8 with_castle) {
    static u8 mtn_y_lut[256];
    static u8 mtn_lit_lut[256];
    static u8 pine_y_lut[256];

    for (u16 px = 0u; px < 256u; px++) {
        u8 lit = 0u;
        mtn_y_lut[px]  = gen_vista_mtn_y(px, &lit);
        mtn_lit_lut[px] = lit;
        pine_y_lut[px] = gen_vista_pine_y(px);
    }

    /* Shared tiles 0..3: Zenith sky (2), Mid sky (3), Dithered gradient (2/3), Deep foothill (10/6) */
    p8_fill(2u); upload_pix8_to_vram((u16)(VRAM_VISTA_BASE + 0u));
    p8_fill(3u); upload_pix8_to_vram((u16)(VRAM_VISTA_BASE + 1u));
    for (u16 ly = 0u; ly < 8u; ly++) {
        for (u16 lx = 0u; lx < 8u; lx++) {
            g_pix8[ly * 8u + lx] = (ly < 3u) ? 2u : ((ly >= 5u) ? 3u : ((((lx + ly) & 1u) == 0u) ? 2u : 3u));
        }
    }
    upload_pix8_to_vram((u16)(VRAM_VISTA_BASE + 2u));
    p8_fill(10u); p8_rect(1, 1, 2, 2, 6); p8_rect(5, 4, 2, 2, 6);
    upload_pix8_to_vram((u16)(VRAM_VISTA_BASE + 3u));

    u16 next_t = 4u;
    for (u16 ty = 0u; ty < 8u; ty++) {
        u16 py0 = (u16)(ty << 3);
        u16 py1 = (u16)(py0 + 7u);
        for (u16 tx = 0u; tx < 32u; tx++) {
            u16 px0 = (u16)(tx << 3);
            u8 has_mtn = 0u, has_pine = 0u, has_cloud = 0u, has_castle = 0u, all_pine = 1u;
            if (with_castle && px0 + 7u >= 152u && px0 <= 216u && py1 >= 14u && py0 <= 52u) {
                has_castle = 1u;
            }
            for (u16 lx = 0u; lx < 8u; lx++) {
                u16 px = (u16)(px0 + lx);
                u8 my = mtn_y_lut[px];
                u8 pine_y = pine_y_lut[px];
                if (py1 >= (u16)pine_y) has_pine = 1u;
                if (py0 < (u16)pine_y) {
                    all_pine = 0u;
                    if (py1 >= (u16)my) has_mtn = 1u;
                    if (ty <= 1u && ((px >= 14u && px <= 46u) || (!with_castle && px >= 166u && px <= 198u))) {
                        u16 cx = (px < 100u) ? (u16)(px - 14u) : (u16)(px - 166u);
                        u8 top_c = (cx >= 10u && cx <= 22u) ? 6u : ((cx >= 4u && cx <= 28u) ? 9u : 11u);
                        if (py1 >= (u16)top_c && py0 <= 13u && (u16)top_c < (u16)my) has_cloud = 1u;
                    }
                }
            }

            if (all_pine) {
                g_vista_map[ty][tx] = (u16)(VRAM_VISTA_BASE + 3u);
            } else if (!has_mtn && !has_pine && !has_cloud && !has_castle) {
                u16 st = (ty == 0u) ? 0u : ((ty == 1u) ? 2u : 1u);
                g_vista_map[ty][tx] = (u16)(VRAM_VISTA_BASE + st);
            } else {
                for (u16 ly = 0u; ly < 8u; ly++) {
                    u16 py = (u16)(py0 + ly);
                    for (u16 lx = 0u; lx < 8u; lx++) {
                        u16 px = (u16)(px0 + lx);
                        u8 my = mtn_y_lut[px];
                        u8 lit = mtn_lit_lut[px];
                        u8 pine_y = pine_y_lut[px];
                        u8 col;
                        u8 cc = (has_castle && py < (u16)pine_y) ? gen_vista_castle_px(px, py) : 0u;
                        if (py >= (u16)pine_y) {
                            col = (py <= (u16)(pine_y + 2u) && ((px & 7u) <= 3u)) ? 6u : 10u;
                        } else if (cc != 0u) {
                            col = cc;
                        } else if (py >= (u16)my) {
                            u8 snow_d = (u8)(py - (u16)my);
                            if (lit) {
                                u8 snow_lim = (u8)(8u + (((px * 3u) >> 2) & 3u));
                                if (snow_d < snow_lim) col = 5u;
                                else if (snow_d < (u8)(snow_lim + 4u)) col = 9u;
                                else if (snow_d < (u8)(snow_lim + 16u)) col = 8u;
                                else col = ((((px * 3u + py * 5u) & 7u) == 0u) ? 8u : 7u);
                            } else {
                                u8 rim_lim = (u8)(3u + ((px >> 1) & 1u));
                                if (snow_d < rim_lim) col = 9u;
                                else if (snow_d < 8u && (((px + py) & 3u) == 0u)) col = 7u;
                                else col = 6u;
                            }
                        } else {
                            /* Smooth Chrono alpine sky gradient + billowy sunlit clouds */
                            col = (py < 11u) ? 2u
                                : ((py < 13u) ? ((((px + py) & 1u) == 0u) ? 2u : 3u)
                                : ((py < 24u) ? 3u : ((((px + py) & 1u) == 0u) ? 3u : 4u)));
                            if (py >= 5u && py <= 14u &&
                                ((px >= 14u && px <= 46u) || (!with_castle && px >= 166u && px <= 198u))) {
                                u16 cx = (px < 100u) ? (u16)(px - 14u) : (u16)(px - 166u);
                                u8 top_c = (cx >= 10u && cx <= 22u) ? 6u : ((cx >= 4u && cx <= 28u) ? 9u : 11u);
                                if (py >= (u16)top_c && py <= 13u) col = (py >= 12u) ? 9u : 5u;
                            }
                        }
                        g_pix8[ly * 8u + lx] = col;
                    }
                }
                if (next_t < 176u) {
                    upload_pix8_to_vram((u16)(VRAM_VISTA_BASE + next_t));
                    g_vista_map[ty][tx] = (u16)(VRAM_VISTA_BASE + next_t);
                    next_t++;
                } else {
                    g_vista_map[ty][tx] = (u16)(VRAM_VISTA_BASE + 1u);
                }
            }
        }
    }
    gen_dma_stage_flush();
    g_vista_vram_dirty = 0u;
    g_vista_has_castle = with_castle;
    g_atlas_baked = 0u; /* Shares VRAM_CG_BASE (884..1243) with 219-tile World Atlas -> reload lazily on Atlas open */
}

static void draw_genesis_parallax_vista(void) {
    /* Stamp seamless 64x64 sweeping 4bpp alpine skyline onto BG_B (PAL3) via proven VDP_setTileMapXY
     * (Callers ensure bake_genesis_parallax_vista() has already completed outside bulk lock!) */
    VDP_setAutoInc(2);
    for (u16 y = 0u; y < 8u; y++) {
        for (u16 x = 0u; x < 32u; x++) {
            u16 attr = TILE_ATTR_FULL(PAL3, 0, 0, 0, g_vista_map[y][x]);
            VDP_setTileMapXY(BG_B, attr, x, y);
            VDP_setTileMapXY(BG_B, attr, (u16)(x + 32u), y);
        }
    }
    VDP_fillTileMapRect(BG_B, TILE_ATTR_FULL(PAL3, 0, 0, 0, (u16)(VRAM_VISTA_BASE + 3u)), 0, 8, 64, 56);
}

/* 32x32 toroidal WRAM cache for Evertale World Map cells & resolved metatiles:
 * eliminates 8x redundant hearth_globe_cell() & autotiler lookups per scrolled metatile! */
static u8  g_globe_bg1[32][32];
static u8  g_globe_bg2[32][32];
static u16 g_globe_tag[32][32];
static u8  g_globe_meta[32][32];
static u16 g_globe_mtag[32][32];

static void gen_invalidate_globe_cache(void) {
    hearth_memset(g_globe_tag, 0xFF, sizeof(g_globe_tag));
    hearth_memset(g_globe_mtag, 0xFF, sizeof(g_globe_mtag));
}

static inline void gen_globe_cell_cached(u16 wx, u16 wy, u8 *out_bg1, u8 *out_bg2) {
    u16 cx = (u16)(wx & 31u);
    u16 cy = (u16)(wy & 31u);
    u16 tag = (u16)(((wx >> 5) << 8) | (wy >> 5));
    if (g_globe_tag[cy][cx] != tag) {
        u8 b1 = 0u, b2 = 0u;
        hearth_globe_cell(wx, wy, &b1, &b2, NULL, NULL);
        g_globe_bg1[cy][cx] = b1;
        g_globe_bg2[cy][cx] = b2;
        g_globe_tag[cy][cx] = tag;
    }
    if (out_bg1) *out_bg1 = g_globe_bg1[cy][cx];
    if (out_bg2) *out_bg2 = g_globe_bg2[cy][cx];
}

/* Direct 32-bit VDP 2x2 metatile pair writer for locked 64x64 BG_A (0xE000) / BG_B (0xC000).
 * Caller guarantees autoInc == 2 and even tx0/ty0 in 0..62 (10x faster than 4x VDP_setTileMapXY). */
static inline void gen_write_plane_meta_fast(u16 plane_base, u16 tx0, u16 ty0,
                                             u16 tl, u16 tr, u16 bl, u16 br) {
    vu32 *plctrl = (vu32 *)VDP_CTRL_PORT;
    vu32 *pldata = (vu32 *)VDP_DATA_PORT;
    u16 addr0 = (u16)(plane_base + (ty0 << 7) + (tx0 << 1));
    u16 addr1 = (u16)(addr0 + 128u);
    *plctrl = ((u32)(0x4000u | (addr0 & 0x3FFFu)) << 16) | 3u;
    *pldata = ((u32)tl << 16) | (u32)tr;
    *plctrl = ((u32)(0x4000u | (addr1 & 0x3FFFu)) << 16) | 3u;
    *pldata = ((u32)bl << 16) | (u32)br;
}

static void resolve_metatile_attrs(s16 mx, s16 my, u8 use_parallax,
                                   u16 *a_tl, u16 *a_tr, u16 *a_bl, u16 *a_br,
                                   u16 *b_tl, u16 *b_tr, u16 *b_bl, u16 *b_br) {
    u16 emp = gen_meta_attr(GEN_META_TL[CM_EMPTY]);

    if (g_hearth.is_world_map) {
        u16 wx = (u16)((u16)mx & 511u);
        s16 wy_s = my;
        u8 bg1, bg2, m1;
        u16 cx, cy, tag;
        while (wy_s < 0) wy_s = (s16)(wy_s + HEARTH_GLOBE_H);
        while (wy_s >= HEARTH_GLOBE_H) wy_s = (s16)(wy_s - HEARTH_GLOBE_H);
        u16 wy = (u16)wy_s;
        cx = (u16)(wx & 31u);
        cy = (u16)(wy & 31u);
        tag = (u16)(((wx >> 5) << 8) | (wy >> 5));
        if (g_globe_mtag[cy][cx] == tag) {
            m1  = g_globe_meta[cy][cx];
            bg2 = g_globe_bg2[cy][cx];
        } else {
            gen_globe_cell_cached(wx, wy, &bg1, &bg2);
            if (bg1 == (u8)T_WORLD_OCEAN || bg1 == (u8)T_WORLD_SHALLOW ||
                bg1 == (u8)T_WORLD_CORAL || bg1 == (u8)T_WORLD_BEACH ||
                bg1 == (u8)T_WORLD_SAND || bg1 == (u8)T_WATER ||
                bg1 == (u8)T_FORD || bg1 == (u8)T_PALM_TREE ||
                bg1 == (u8)T_DOCK_PIER || bg1 == (u8)T_BOULDER ||
                bg1 == (u8)T_WORLD_PEAK || bg1 == (u8)T_LANTERN_POST ||
                bg1 == (u8)T_FLOWER_BED) {
                u16 wx_w = (u16)((wx - 1u) & 511u);
                u16 wx_e = (u16)((wx + 1u) & 511u);
                u16 wy_n = (wy == 0u) ? (u16)(HEARTH_GLOBE_H - 1u) : (u16)(wy - 1u);
                u16 wy_d = ((u16)(wy + 1u) >= (u16)HEARTH_GLOBE_H) ? 0u : (u16)(wy + 1u);
                u8 tn, ts, tw, te, tnw, tne, tsw, tse;
                gen_globe_cell_cached(wx, wy_n, &tn, NULL);
                gen_globe_cell_cached(wx, wy_d, &ts, NULL);
                gen_globe_cell_cached(wx_w, wy, &tw, NULL);
                gen_globe_cell_cached(wx_e, wy, &te, NULL);
                gen_globe_cell_cached(wx_w, wy_n, &tnw, NULL);
                gen_globe_cell_cached(wx_e, wy_n, &tne, NULL);
                gen_globe_cell_cached(wx_w, wy_d, &tsw, NULL);
                gen_globe_cell_cached(wx_e, wy_d, &tse, NULL);
                if (bg1 == (u8)T_WORLD_OCEAN &&
                    tn == (u8)T_WORLD_OCEAN && ts == (u8)T_WORLD_OCEAN &&
                    tw == (u8)T_WORLD_OCEAN && te == (u8)T_WORLD_OCEAN &&
                    tnw == (u8)T_WORLD_OCEAN && tne == (u8)T_WORLD_OCEAN &&
                    tsw == (u8)T_WORLD_OCEAN && tse == (u8)T_WORLD_OCEAN) {
                    u8 v = (u8)(((wx * 3u + wy * 5u) ^ (wx >> 1)) & 1u);
                    m1 = v ? (u8)CM_OCEAN_V1 : (u8)T_WORLD_OCEAN;
                } else if (bg1 == (u8)T_WORLD_SHALLOW &&
                    (tn == (u8)T_WORLD_SHALLOW || tn == (u8)T_WORLD_OCEAN) &&
                    (ts == (u8)T_WORLD_SHALLOW || ts == (u8)T_WORLD_OCEAN) &&
                    (tw == (u8)T_WORLD_SHALLOW || tw == (u8)T_WORLD_OCEAN) &&
                    (te == (u8)T_WORLD_SHALLOW || te == (u8)T_WORLD_OCEAN) &&
                    (tnw == (u8)T_WORLD_SHALLOW || tnw == (u8)T_WORLD_OCEAN) &&
                    (tne == (u8)T_WORLD_SHALLOW || tne == (u8)T_WORLD_OCEAN) &&
                    (tsw == (u8)T_WORLD_SHALLOW || tsw == (u8)T_WORLD_OCEAN) &&
                    (tse == (u8)T_WORLD_SHALLOW || tse == (u8)T_WORLD_OCEAN)) {
                    m1 = (u8)T_WORLD_SHALLOW;
                } else {
                    m1 = hearth_resolve_chrono_meta(bg1, bg2, tn, ts, tw, te,
                                                    tnw, tne, tsw, tse, wx, wy, 1u);
                }
            } else {
                /* Fast inline world-map spatial variant (exact match with hearth_resolve_chrono_meta is_world=1) */
                u8 v = (u8)(((wx * 3u + wy * 5u) ^ (wx >> 1)) & 3u);
                if (bg1 == (u8)T_GRASS && v > 0u) m1 = (u8)(CM_GRASS_V1 + (v - 1u));
                else if (bg1 == (u8)T_WORLD_SNOW && (v & 1u)) m1 = (u8)CM_SNOW_V1;
                else if (bg1 == (u8)T_WORLD_JUNGLE && (v & 1u)) m1 = (u8)CM_JUNGLE_V1;
                else if (bg1 == (u8)T_LANTERN_UNLIT) m1 = (u8)CM_LAMP_UNLIT;
                else m1 = (bg1 < 63u) ? bg1 : (u8)T_GRASS;
            }
            g_globe_meta[cy][cx] = m1;
            g_globe_mtag[cy][cx] = tag;
        }
        *a_tl = gen_meta_attr(GEN_META_TL[m1]);
        *a_tr = gen_meta_attr(GEN_META_TR[m1]);
        *a_bl = gen_meta_attr(GEN_META_BL[m1]);
        *a_br = gen_meta_attr(GEN_META_BR[m1]);
        if (bg2 != 0u && bg2 <= (u8)O_OAK_TOP) {
            u8 mo = (u8)(CM_OV_CANOPY_TL + (bg2 - 1u));
            *b_tl = gen_meta_attr(GEN_META_TL[mo]);
            *b_tr = gen_meta_attr(GEN_META_TR[mo]);
            *b_bl = gen_meta_attr(GEN_META_BL[mo]);
            *b_br = gen_meta_attr(GEN_META_BR[mo]);
        } else {
            *b_tl = emp; *b_tr = emp; *b_bl = emp; *b_br = emp;
        }
    } else {
        s16 mw = (s16)(g_hearth.map_w ? g_hearth.map_w : HEARTH_MAP_W);
        s16 mh = (s16)(g_hearth.map_h ? g_hearth.map_h : HEARTH_MAP_H);
        if (mx < 0 || my < 0 || mx >= mw || my >= mh) {
            u8 em = (use_parallax && my < 4) ? (u8)CM_EMPTY : (u8)T_BUSH;
            *a_tl = gen_meta_attr(GEN_META_TL[em]);
            *a_tr = gen_meta_attr(GEN_META_TR[em]);
            *a_bl = gen_meta_attr(GEN_META_BL[em]);
            *a_br = gen_meta_attr(GEN_META_BR[em]);
            *b_tl = emp; *b_tr = emp; *b_bl = emp; *b_br = emp;
        } else {
            u16 idx = (u16)(my * mw + mx);
            u8 bg1 = g_hearth.map_bg1[idx];
            u8 bg2 = g_hearth.map_bg2[idx];
            u8 m1  = g_gen_bg_meta[idx];
            if (m1 == 0xFFu) m1 = gen_get_local_meta((u16)mx, (u16)my, idx, (u16)mw, (u16)mh);
            if (use_parallax) {
                /* BG_B holds 60fps sweeping alpine mountains; BG_A renders foreground & canopies */
                if (bg1 == (u8)T_MTN_SKY) {
                    if (bg2 != 0u && bg2 <= (u8)O_OAK_TOP) {
                        u8 mo = (u8)(CM_OV_CANOPY_TL + (bg2 - 1u));
                        *a_tl = gen_meta_attr(GEN_META_TL[mo]);
                        *a_tr = gen_meta_attr(GEN_META_TR[mo]);
                        *a_bl = gen_meta_attr(GEN_META_BL[mo]);
                        *a_br = gen_meta_attr(GEN_META_BR[mo]);
                    } else {
                        *a_tl = emp; *a_tr = emp; *a_bl = emp; *a_br = emp;
                    }
                } else if (bg2 != 0u && bg2 <= (u8)O_OAK_TOP) {
                    u8 mo = (u8)(CM_OPQ_CANOPY_TL + (bg2 - 1u));
                    *a_tl = gen_meta_attr(GEN_META_TL[mo]);
                    *a_tr = gen_meta_attr(GEN_META_TR[mo]);
                    *a_bl = gen_meta_attr(GEN_META_BL[mo]);
                    *a_br = gen_meta_attr(GEN_META_BR[mo]);
                } else {
                    *a_tl = gen_meta_attr(GEN_META_TL[m1]);
                    *a_tr = gen_meta_attr(GEN_META_TR[m1]);
                    *a_bl = gen_meta_attr(GEN_META_BL[m1]);
                    *a_br = gen_meta_attr(GEN_META_BR[m1]);
                }
                *b_tl = 0u; *b_tr = 0u; *b_bl = 0u; *b_br = 0u;
            } else {
                *a_tl = gen_meta_attr(GEN_META_TL[m1]);
                *a_tr = gen_meta_attr(GEN_META_TR[m1]);
                *a_bl = gen_meta_attr(GEN_META_BL[m1]);
                *a_br = gen_meta_attr(GEN_META_BR[m1]);
                if (bg2 != 0u && bg2 <= (u8)O_OAK_TOP) {
                    u8 mo = (u8)(CM_OV_CANOPY_TL + (bg2 - 1u));
                    *b_tl = gen_meta_attr(GEN_META_TL[mo]);
                    *b_tr = gen_meta_attr(GEN_META_TR[mo]);
                    *b_bl = gen_meta_attr(GEN_META_BL[mo]);
                    *b_br = gen_meta_attr(GEN_META_BR[mo]);
                } else {
                    *b_tl = emp; *b_tr = emp; *b_bl = emp; *b_br = emp;
                }
            }
        }
    }
}

static void write_metatile(s16 mx, s16 my) {
    u16 a_tl, a_tr, a_bl, a_br;
    u16 emp = gen_meta_attr(GEN_META_TL[CM_EMPTY]);
    u16 b_tl = emp, b_tr = emp, b_bl = emp, b_br = emp;
    u8 use_parallax = (!g_hearth.is_world_map && g_hearth.ppu.has_mountain_vista) ? 1u : 0u;
    resolve_metatile_attrs(mx, my, use_parallax, &a_tl, &a_tr, &a_bl, &a_br, &b_tl, &b_tr, &b_bl, &b_br);
    u16 tx0 = (u16)((mx * 2) & 63);
    u16 ty0 = (u16)((my * 2) & 63);
    gen_write_plane_meta_fast(0xE000u, tx0, ty0, a_tl, a_tr, a_bl, a_br);
    if (!use_parallax) {
        u8 b_has = (b_tl != emp || b_tr != emp || b_bl != emp || b_br != emp) ? 1u : 0u;
        u8 bx = (u8)((tx0 >> 1) & 31u);
        u8 by = (u8)((ty0 >> 1) & 31u);
        u8 mask = (u8)(1u << (bx & 7u));
        u8 was_used = (g_bgb_meta_used[by][bx >> 3] & mask) ? 1u : 0u;
        if (b_has) {
            gen_write_plane_meta_fast(0xC000u, tx0, ty0, b_tl, b_tr, b_bl, b_br);
            g_bgb_meta_used[by][bx >> 3] |= mask;
        } else if (was_used) {
            gen_write_plane_meta_fast(0xC000u, tx0, ty0, emp, emp, emp, emp);
            g_bgb_meta_used[by][bx >> 3] &= (u8)(~mask);
        }
    }
}

static s16 g_last_cam_mx = -999;
static s16 g_last_cam_my = -999;
static u8  g_stream_pend_kind = 0u; /* 0=none, 1=col 2nd half, 2=row 2nd half */
static s16 g_stream_pend_coord = 0;
static s16 g_stream_pend_start = 0;
static u8  g_stream_pend_cnt = 0u;
static u8  g_last_scene_mode = 255;
static u8  g_last_intro_scene = 255;
static u8  g_last_battle_biome = 255;
static u8  g_last_battle_tod = 255;
static u8  g_last_pal_id = 255;
static u8  g_last_pal3_mode = 255;
static u16 g_last_tod_phase = 0xFFFFu;
static u8  g_last_outdoor_tod = 255;
static u8  g_last_portrait_id = 0;
static u8  g_last_map_rev = 255;
static u8  g_last_zone_id = 255;
static u8  g_cinema_pals_active = 0;
static u16 g_prev_cram0[16];
static u16 g_prev_cram3[16];
static u8  g_prev_cram_valid = 0;

static void patch_genesis_single_tile(u16 mx, u16 my) {
    u16 mw, mh, row_off, n_off, s_off, mx_l, mx_r, idx;
    const u8 *p1;
    const u8 *p2;
    if (g_hearth.is_world_map) return;
    mw = (u16)(g_hearth.map_w ? g_hearth.map_w : HEARTH_MAP_W);
    mh = (u16)(g_hearth.map_h ? g_hearth.map_h : HEARTH_MAP_H);
    if (mx >= mw || my >= mh) return;
    p1 = g_hearth.map_bg1;
    p2 = g_hearth.map_bg2;
    row_off = (u16)(my * mw);
    n_off = (my > 0u) ? (u16)((my - 1u) * mw) : row_off;
    s_off = ((u16)(my + 1u) < mh) ? (u16)((my + 1u) * mw) : row_off;
    mx_l = (mx > 0u) ? (u16)(mx - 1u) : mx;
    mx_r = ((u16)(mx + 1u) < mw) ? (u16)(mx + 1u) : mx;
    idx = (u16)(row_off + mx);
    g_gen_bg_meta[idx] = hearth_resolve_chrono_meta(
        p1[idx], p2[idx],
        p1[(u16)(n_off + mx)], p1[(u16)(s_off + mx)],
        p1[(u16)(row_off + mx_l)], p1[(u16)(row_off + mx_r)],
        p1[(u16)(n_off + mx_l)], p1[(u16)(n_off + mx_r)],
        p1[(u16)(s_off + mx_l)], p1[(u16)(s_off + mx_r)],
        mx, my, (u8)(hearth_local_tile_flags(p1, mx, my, mw, mh) |
                     ((g_hearth.zone_id == (u8)ZONE_ALDER_GRAVEYARD) ? 8u : 0u) |
                     ((g_hearth.zone_id == (u8)ZONE_HOLLOW_GLADE) ? 16u : 0u) |
                     ((g_hearth.ch1_step >= 6u || g_hearth.story_stage >= (u8)STORY_EVERTALE_AWAKENED) ? 32u : 0u) |
                     ((g_hearth.zone_id == (u8)ZONE_ROWAN_UPSTAIRS && g_hearth.ch1_step >= 6u &&
                       (g_hearth.time_of_day == (u8)TOD_NIGHT || g_hearth.story_stage < (u8)STORY_EVERTALE_AWAKENED)) ? 64u : 0u)));
    VDP_setAutoInc(2);
    write_metatile((s16)mx, (s16)my);
}

static void draw_full_world_viewport(s16 cam_x, s16 cam_y) {
    s16 mx0 = (s16)((cam_x >> 4) - 2);
    s16 my0 = (s16)((cam_y >> 4) - 2);
    u8 use_parallax = (!g_hearth.is_world_map && g_hearth.ppu.has_mountain_vista) ? 1u : 0u;
    u16 emp = gen_meta_attr(GEN_META_TL[CM_EMPTY]);

    if (use_parallax) {
        draw_genesis_parallax_vista();
    } else {
        gen_clear_plane(BG_B);
    }
    VDP_setAutoInc(2);
    for (s16 dy = 0; dy < 18; dy++) {
        s16 my = (s16)(my0 + dy);
        u16 ty0 = (u16)((my * 2) & 63);
        for (s16 dx = 0; dx < 24; dx++) {
            s16 mx = (s16)(mx0 + dx);
            u16 tx0 = (u16)((mx * 2) & 63);
            u16 a_tl, a_tr, a_bl, a_br;
            u16 b_tl = emp, b_tr = emp, b_bl = emp, b_br = emp;
            resolve_metatile_attrs(mx, my, use_parallax,
                &a_tl, &a_tr, &a_bl, &a_br,
                &b_tl, &b_tr, &b_bl, &b_br);
            gen_write_plane_meta_fast(0xE000u, tx0, ty0, a_tl, a_tr, a_bl, a_br);
            if (!use_parallax && (b_tl != emp || b_tr != emp || b_bl != emp || b_br != emp)) {
                u8 bx = (u8)((tx0 >> 1) & 31u);
                u8 by = (u8)((ty0 >> 1) & 31u);
                gen_write_plane_meta_fast(0xC000u, tx0, ty0, b_tl, b_tr, b_bl, b_br);
                g_bgb_meta_used[by][bx >> 3] |= (u8)(1u << (bx & 7u));
            }
        }
    }
    g_last_cam_mx = (s16)(cam_x >> 4);
    g_last_cam_my = (s16)(cam_y >> 4);
    g_stream_pend_kind = 0u;
}

static void stream_world_viewport(s16 cam_x, s16 cam_y) {
    s16 cmx = (s16)(cam_x >> 4);
    s16 cmy = (s16)(cam_y >> 4);
    s16 dx_cam = (s16)(cmx - g_last_cam_mx);
    s16 dy_cam = (s16)(cmy - g_last_cam_my);
    if (g_hearth.is_world_map) {
        /* Keep toroidal 256x192 globe seam crossings incremental (zero full-redraw flash!) */
        if (dx_cam > (s16)(HEARTH_GLOBE_W / 2)) dx_cam = (s16)(dx_cam - HEARTH_GLOBE_W);
        else if (dx_cam < -(s16)(HEARTH_GLOBE_W / 2)) dx_cam = (s16)(dx_cam + HEARTH_GLOBE_W);
        if (dy_cam > (s16)(HEARTH_GLOBE_H / 2)) dy_cam = (s16)(dy_cam - HEARTH_GLOBE_H);
        else if (dy_cam < -(s16)(HEARTH_GLOBE_H / 2)) dy_cam = (s16)(dy_cam + HEARTH_GLOBE_H);
    }
    if (dx_cam > 3 || dx_cam < -3 || dy_cam > 3 || dy_cam < -3) {
        if (g_fade_level >= 15u) {
            gen_vdp_begin_bulk();
            draw_full_world_viewport(cam_x, cam_y);
            gen_vdp_end_bulk();
        } else {
            VDP_waitDMACompletion();
            draw_full_world_viewport(cam_x, cam_y);
            VDP_setAutoInc(2);
        }
        return;
    }
    /* Finish second half of a split column/row first (<= 11 metatiles, still >= 13px offscreen) */
    if (g_stream_pend_kind != 0u) {
        VDP_setAutoInc(2);
        if (g_stream_pend_kind == 1u) {
            for (u8 i = 0u; i < g_stream_pend_cnt; i++) {
                write_metatile(g_stream_pend_coord, (s16)(g_stream_pend_start + (s16)i));
            }
        } else {
            for (u8 i = 0u; i < g_stream_pend_cnt; i++) {
                write_metatile((s16)(g_stream_pend_start + (s16)i), g_stream_pend_coord);
            }
        }
        g_stream_pend_kind = 0u;
        if (dx_cam >= -1 && dx_cam <= 1 && dy_cam >= -1 && dy_cam <= 1) return;
    }
    if (dx_cam == 0 && dy_cam == 0) return;
    VDP_setAutoInc(2);
    /* Split single-tile column (9+8) and row (12+11) streams across 2 consecutive frames so
     * peak 68000 scroll work stays <= 12 metatiles/frame -> locked 60.0fps even on diagonal dash! */
    if (dx_cam == 1 || dx_cam == -1) {
        s16 col_x;
        if (dx_cam > 0) {
            g_last_cam_mx++;
            if (g_hearth.is_world_map && g_last_cam_mx >= HEARTH_GLOBE_W) g_last_cam_mx = (s16)(g_last_cam_mx - HEARTH_GLOBE_W);
            col_x = (s16)(g_last_cam_mx + 21);
        } else {
            g_last_cam_mx--;
            if (g_hearth.is_world_map && g_last_cam_mx < 0) g_last_cam_mx = (s16)(g_last_cam_mx + HEARTH_GLOBE_W);
            col_x = (s16)(g_last_cam_mx - 1);
        }
        for (s16 dy = -1; dy < 8; dy++) write_metatile(col_x, (s16)(g_last_cam_my + dy));
        g_stream_pend_kind  = 1u;
        g_stream_pend_coord = col_x;
        g_stream_pend_start = (s16)(g_last_cam_my + 8);
        g_stream_pend_cnt   = 8u; /* dy = 8..15 */
        return;
    }
    if (dx_cam != 0) {
        while (dx_cam > 0) {
            g_last_cam_mx++;
            if (g_hearth.is_world_map && g_last_cam_mx >= HEARTH_GLOBE_W) g_last_cam_mx = (s16)(g_last_cam_mx - HEARTH_GLOBE_W);
            dx_cam--;
            for (s16 dy = -1; dy <= 15; dy++) write_metatile((s16)(g_last_cam_mx + 21), (s16)(g_last_cam_my + dy));
        }
        while (dx_cam < 0) {
            g_last_cam_mx--;
            if (g_hearth.is_world_map && g_last_cam_mx < 0) g_last_cam_mx = (s16)(g_last_cam_mx + HEARTH_GLOBE_W);
            dx_cam++;
            for (s16 dy = -1; dy <= 15; dy++) write_metatile((s16)(g_last_cam_mx - 1), (s16)(g_last_cam_my + dy));
        }
    }
    if (dy_cam == 1 || dy_cam == -1) {
        s16 row_y;
        if (dy_cam > 0) {
            g_last_cam_my++;
            if (g_hearth.is_world_map && g_last_cam_my >= HEARTH_GLOBE_H) g_last_cam_my = (s16)(g_last_cam_my - HEARTH_GLOBE_H);
            row_y = (s16)(g_last_cam_my + 15);
        } else {
            g_last_cam_my--;
            if (g_hearth.is_world_map && g_last_cam_my < 0) g_last_cam_my = (s16)(g_last_cam_my + HEARTH_GLOBE_H);
            row_y = (s16)(g_last_cam_my - 1);
        }
        for (s16 dx = -1; dx < 11; dx++) write_metatile((s16)(g_last_cam_mx + dx), row_y);
        g_stream_pend_kind  = 2u;
        g_stream_pend_coord = row_y;
        g_stream_pend_start = (s16)(g_last_cam_mx + 11);
        g_stream_pend_cnt   = 11u; /* dx = 11..21 */
        return;
    }
    while (dy_cam > 0) {
        g_last_cam_my++;
        if (g_hearth.is_world_map && g_last_cam_my >= HEARTH_GLOBE_H) g_last_cam_my = (s16)(g_last_cam_my - HEARTH_GLOBE_H);
        dy_cam--;
        for (s16 dx = -1; dx <= 21; dx++) write_metatile((s16)(g_last_cam_mx + dx), (s16)(g_last_cam_my + 15));
    }
    while (dy_cam < 0) {
        g_last_cam_my--;
        if (g_hearth.is_world_map && g_last_cam_my < 0) g_last_cam_my = (s16)(g_last_cam_my + HEARTH_GLOBE_H);
        dy_cam++;
        for (s16 dx = -1; dx <= 21; dx++) write_metatile((s16)(g_last_cam_mx + dx), (s16)(g_last_cam_my - 1));
    }
}

static void draw_battle_backdrop(u8 biome, u8 tod) {
    /* Must ONLY be called outside bulk lock (g_vdp_bulk_depth == 0) so DMA_QUEUE flushes cleanly! */
    static u16 cram3[16];
    u8 b = (biome < BATTLE_BG_COUNT) ? biome : 0u;
    u8 t = (tod < 4u) ? tod : 1u;
    const u16 *mp = BATTLE_GEN_MAP_PTRS[b];

    gen_vdp_begin_bulk();
    gen_clear_plane(BG_B);
    gen_clear_plane(BG_A);
    gen_vdp_end_bulk();

    /* 128KB-boundary-safe VBlank DMA_QUEUE upload of 3/4 Isometric Battle Stage (<= 360 tiles) */
    g_vista_vram_dirty = 1u; /* Shares 360-tile block with Vista/Atlas/CG -> re-bake on demand */
    g_atlas_baked = 0u;
    g_alder_atlas_baked = 0u;
    gen_upload_rom_tiles_dma(BATTLE_GEN_TILE_PTRS[b], VRAM_CG_BASE, BATTLE_GEN_TILE_COUNTS[b]);

    gen_vdp_begin_bulk();
    /* Load 15-color RGB333 (biome, ToD) palette into PAL0; restore PAL3 Enemy/VFX colors (PAL1/PAL2 untouched!) */
    for (u16 c = 0u; c < 16u; c++) {
        cram3[c] = hearth_rgb_to_genesis_bgr333(HEARTH_PALETTES_RGB[3][c]);
    }
    gen_set_cram_target(0,  BATTLE_GEN_PAL0[b][t], 16, CPU);
    gen_set_cram_target(48, cram3, 16, CPU);
    g_last_pal_id = 255u;
    g_last_pal3_mode = 255u;

    /* Map full 40x20 hand-pixelated 3/4 isometric battle stage onto BG_A rows 0..19 (y=0..159) */
    for (u16 ty = 0u; ty < BATTLE_BG_GEN_TH; ty++) {
        for (u16 tx = 0u; tx < BATTLE_BG_GEN_TW; tx++) {
            u16 w = mp[(u16)(ty * BATTLE_BG_GEN_TW + tx)];
            u16 vf = (u16)((w >> 12) & 1u);
            u16 hf = (u16)((w >> 11) & 1u);
            u16 tid = (u16)(w & 0x07FFu);
            VDP_setTileMapXY(BG_A,
                             TILE_ATTR_FULL(PAL0, 0, vf, hf, (u16)(VRAM_CG_BASE + tid)),
                             tx, ty);
        }
    }

    VDP_setHorizontalScrollVSync(BG_A, 0);
    VDP_setVerticalScrollVSync(BG_A, 0);
    VDP_setHorizontalScrollVSync(BG_B, 0);
    VDP_setVerticalScrollVSync(BG_B, 0);
    gen_vdp_end_bulk();
}

/* ============================================================================
 * 5b. SEGA GENESIS 60FPS PSEUDO-MODE-7 FIRST-PERSON PORTAL TELEPORT VORTEX
 *     (64x64 Radial-Spiral BG_A Tunnel + Counter-Drifting BG_B Starfield +
 *      60fps CRAM Color Cycling + 24 Radial Zooming Hardware SAT Star Streaks!)
 * ============================================================================ */
static const u16 GEN_VORTEX_RAMP[14] = {
    /* BGR333 (0x0BGR, even nibbles): 14-step emerald-cyan-gold spiral (index 15 stays blazing white-gold!) */
    0x0420u, 0x0640u, 0x0860u, 0x0A82u, 0x0CA4u, 0x0EC6u, 0x0EE8u,
    0x0CECu, 0x08EEu, 0x04EEu, 0x02CEu, 0x04AEu, 0x066Cu, 0x0844u
};

static void tick_genesis_mode7_vortex(u16 pt) {
    u16 vpal[16];
    u16 v_dur = (g_hearth.intro.script_id == 0u) ? 1080u : 330u;
    u16 bloom_start = (u16)(v_dur - 110u);
    u16 rot_step = (u16)((pt >> 1) + ((pt > 360u) ? ((pt - 360u) >> 2) : 0u) + ((pt > 760u) ? ((pt - 760u) >> 1) : 0u));
    u8 rot = (u8)(rot_step % 14u);
    u8 bloom = (pt > bloom_start) ? (u8)((pt - bloom_start) / 14u) : 0u;
    if (bloom > 7u) bloom = 7u;

    vpal[0] = 0x0200u;
    for (u8 i = 0u; i < 14u; i++) {
        u16 c = GEN_VORTEX_RAMP[(u8)((i + rot) % 14u)];
        if (bloom > 0u) {
            u16 r = (u16)(((c >> 1) & 7u) + bloom);
            u16 g = (u16)(((c >> 5) & 7u) + bloom);
            u16 b = (u16)(((c >> 9) & 7u) + ((bloom * 3u) >> 2));
            if (r > 7u) r = 7u;
            if (g > 7u) g = 7u;
            if (b > 7u) b = 7u;
            c = (u16)((b << 9) | (g << 5) | (r << 1));
        }
        vpal[1u + i] = c;
    }
    vpal[15] = 0x0CEEu; /* Permanent blazing white-gold core & starlight */
    if (bloom > 0u) {
        u16 r = bloom, g = bloom, b = (u16)((bloom * 3u) >> 2);
        vpal[0] = (u16)((b << 9) | (g << 5) | (r << 1));
        vpal[15] = 0x0EEEu;
    }
    gen_set_cram_target(0, vpal, 16, DMA_QUEUE);
}

static void draw_genesis_mode7_vortex(void) {
    /* Bake 15 luminous 4bpp astral spiral tiles (VRAM_BG_BASE + 0..14) + 1 starfield tile (+15) */
    g_terrain_vram_dirty = 1u;
    g_vista_vram_dirty = 1u;
    g_atlas_baked = 0u;
    g_alder_atlas_baked = 0u;
    g_cinema_pals_active = 1u;

    for (u16 t = 0u; t < 15u; t++) {
        u32 tile[8];
        for (u8 y = 0u; y < 8u; y++) {
            u32 row = 0u;
            for (u8 x = 0u; x < 8u; x++) {
                u8 c;
                if (t == 0u) {
                    /* Permanent blazing white-gold vanishing-point core */
                    c = 15u;
                } else {
                    c = (u8)(1u + (((t - 1u) + ((x + y) >> 2)) % 14u));
                    if ((t & 3u) == 0u && x == 3u && y == 3u) c = 15u;
                }
                row = (row << 4) | (u32)(c & 0x0Fu);
            }
            tile[y] = row;
        }
        gen_dma_stage_push((u16)(VRAM_BG_BASE + t), tile, 1u);
    }
    /* Tile 15: Starfield overlay speck tile for counter-drifting BG_B parallax */
    {
        u32 stile[8] = {
            0x00000000u, 0x00F00000u, 0x00000000u, 0x00000000u,
            0x000000F0u, 0x00000000u, 0x00000000u, 0x00000000u
        };
        gen_dma_stage_push((u16)(VRAM_BG_BASE + 15u), stile, 1u);
    }
    gen_dma_stage_flush();

    gen_vdp_begin_bulk();
    gen_clear_plane(BG_B);
    gen_clear_plane(BG_A);
    /* Restore PAL1 (Hero/Spark gold-cyan sprite palette) so radial SAT starlight sprites glow crisply! */
    upload_palettes_to_cram();
    {
        u16 init_pal[16];
        init_pal[0] = 0x0200u;
        for (u8 i = 0u; i < 14u; i++) init_pal[1u + i] = GEN_VORTEX_RAMP[i];
        init_pal[15] = 0x0CEEu;
        gen_set_cram_target(0, init_pal, 16, CPU);
    }

    /* Stamp 64x64 seamless swirling radial-spiral vortex centered at (20, 14) on BG_A */
    for (u16 ty = 0u; ty < 64u; ty++) {
        s16 dy = (s16)ty - 14;
        if (dy > 32) dy = (s16)(dy - 64);
        s16 ady = (dy < 0) ? (s16)(-dy) : dy;
        for (u16 tx = 0u; tx < 64u; tx++) {
            s16 dx = (s16)tx - 20;
            if (dx > 32) dx = (s16)(dx - 64);
            s16 adx = (dx < 0) ? (s16)(-dx) : dx;
            s16 r = (adx > ady) ? (s16)(adx + (ady >> 1)) : (s16)(ady + (adx >> 1));
            u16 tid;
            if (r < 3) {
                tid = 0u;
            } else {
                u8 ang;
                if (adx >= ady) ang = ((ady << 1) < adx) ? 0u : 1u;
                else ang = ((adx << 1) < ady) ? 3u : 2u;
                if (dx < 0 && dy >= 0) ang = (u8)(7u - ang);
                else if (dx < 0 && dy < 0) ang = (u8)(8u + ang);
                else if (dx >= 0 && dy < 0) ang = (u8)(15u - ang);
                tid = (u16)(1u + (((u16)r + (u16)ang) % 14u));
            }
            VDP_setTileMapXY(BG_A, TILE_ATTR_FULL(PAL0, 0, 0, 0, (u16)(VRAM_BG_BASE + tid)), tx, ty);
            if (((tx * 7u + ty * 13u) & 7u) == 0u) {
                VDP_setTileMapXY(BG_B, TILE_ATTR_FULL(PAL0, 1, 0, 0, (u16)(VRAM_BG_BASE + 15u)), tx, ty);
            }
        }
    }
    VDP_setHorizontalScrollVSync(BG_A, 0);
    VDP_setVerticalScrollVSync(BG_A, 0);
    VDP_setHorizontalScrollVSync(BG_B, 0);
    VDP_setVerticalScrollVSync(BG_B, 0);
    gen_vdp_end_bulk();
}

static void draw_intro_backdrop(u8 scene) {
    /* Must ONLY be called outside bulk lock (g_vdp_bulk_depth == 0) so DMA_QUEUE flushes cleanly!
     * CG_PORTAL_VORTEX and CG_TITLE_ROM_PLATE both equal 23; only run the Mode 7 vortex in MODE_INTRO! */
    if (g_hearth.mode == MODE_INTRO && scene == (u8)CG_PORTAL_VORTEX) {
        draw_genesis_mode7_vortex();
        return;
    }
    u8 p = (scene < CINEMA_ROM_PLATE_COUNT) ? scene : 0u;
    const uint16_t *mp = CINEMA_ROM_MAP_PTRS[p];
    const uint32_t *tp = CINEMA_GEN_TILE_PTRS[p];
    u16 cnt = CINEMA_ROM_TILE_COUNTS[p];
    u16 bank0 = (cnt > VRAM_BG_CAPACITY) ? VRAM_BG_CAPACITY : cnt;

    gen_vdp_begin_bulk();
    gen_clear_plane(BG_B);
    gen_clear_plane(BG_A);
    gen_vdp_end_bulk();

    /* Full-bleed 320x160 (40x20 = <=800 lossless tiles) across two disjoint idle VRAM banks:
     *   Tiles   0..535 -> VRAM_BG_BASE (16..551, re-baked via VBlank ROM DMA upon exiting cinema)
     *   Tiles 536..799 -> VRAM_CG_BASE (884..1147, shared with Vista/Atlas/Battle)
     * Leaves UI (552..575), 16x16 Sprites (576..819), Font (820..883), and Tall Sprites untouched! */
    g_terrain_vram_dirty = 1u;
    g_vista_vram_dirty = 1u;
    g_atlas_baked = 0u;
    g_alder_atlas_baked = 0u;
    gen_upload_rom_tiles_dma(tp, VRAM_BG_BASE, bank0);
    if (cnt > VRAM_BG_CAPACITY) {
        gen_upload_rom_tiles_dma(tp + (u32)VRAM_BG_CAPACITY * 8u, VRAM_CG_BASE, (u16)(cnt - VRAM_BG_CAPACITY));
    }

    gen_vdp_begin_bulk();
    /* Pier Solar-style 45-color multi-palette Cinema CG (PAL0 + PAL1 + PAL3; PAL2 stays WINDOW UI!) */
    gen_set_cram_target(0,  CINEMA_ROM_PALS[p][0], 16, CPU);
    gen_set_cram_target(16, CINEMA_ROM_PALS[p][1], 16, CPU);
    gen_set_cram_target(48, CINEMA_ROM_PALS[p][2], 16, CPU);
    g_cinema_pals_active = 1u;

    /* Stamp full-bleed 40x28 (320x224 px) on Title Screen for dynamic un-crop, or 40x20 in Cinema */
    {
        u8 is_title_art = (u8)((g_hearth.mode != MODE_INTRO && p == (u8)CG_TITLE_ROM_PLATE) ? 1u : 0u);
        u16 map_tw = is_title_art ? (u16)TITLE_ROM_TW : (u16)CINEMA_ROM_TW;
        u16 map_th = is_title_art ? (u16)TITLE_ROM_TH : (u16)CINEMA_ROM_TH;
        for (u16 ty = 0u; ty < map_th; ty++) {
            for (u16 tx = 0u; tx < map_tw; tx++) {
                u16 w = mp[(u16)(ty * map_tw + tx)];
                u16 pal_slot = (u16)((w >> 13) & 3u);
                u16 vf = (u16)((w >> 12) & 1u);
                u16 hf = (u16)((w >> 11) & 1u);
                u16 tid = (u16)(w & 0x07FFu);
                u16 vram_tid = (tid < VRAM_BG_CAPACITY) ? (u16)(VRAM_BG_BASE + tid)
                                                        : (u16)(VRAM_CG_BASE + (u16)(tid - VRAM_BG_CAPACITY));
                u16 attr = (u16)TILE_ATTR_FULL(pal_slot, 0, vf, hf, vram_tid);
                VDP_setTileMapXY(BG_A, attr, tx, ty);
                if (is_title_art) {
                    if (ty == 0u) {
                        VDP_setTileMapXY(BG_A, attr, tx, 30u);
                        VDP_setTileMapXY(BG_A, attr, tx, 31u);
                    } else if (ty == (u16)(map_th - 1u)) {
                        VDP_setTileMapXY(BG_A, attr, tx, 28u);
                        VDP_setTileMapXY(BG_A, attr, tx, 29u);
                    }
                }
            }
        }
    }

    VDP_setHorizontalScrollVSync(BG_A, 0);
    VDP_setVerticalScrollVSync(BG_A, 0);
    VDP_setHorizontalScrollVSync(BG_B, 0);
    VDP_setVerticalScrollVSync(BG_B, 0);
    gen_vdp_end_bulk();
}

/* ============================================================================
 * 4. NON-SCROLLING HARDWARE WINDOW HUD, DIALOGUE & BATTLE UI
 * ============================================================================ */
static void win_fill_box(u16 x, u16 y, u16 w, u16 h) {
    VDP_fillTileMapRect(WINDOW, TILE_ATTR_FULL(PAL2, 1, 0, 0, VRAM_UI_BASE + GUI_FILL), x, y, w, h);
    if (w < 2 || h < 2) return;
    VDP_fillTileMapRect(WINDOW, TILE_ATTR_FULL(PAL2, 1, 0, 0, VRAM_UI_BASE + GUI_TOP),  (u16)(x + 1), y, (u16)(w - 2), 1);
    VDP_fillTileMapRect(WINDOW, TILE_ATTR_FULL(PAL2, 1, 0, 0, VRAM_UI_BASE + GUI_BOT),  (u16)(x + 1), (u16)(y + h - 1), (u16)(w - 2), 1);
    VDP_fillTileMapRect(WINDOW, TILE_ATTR_FULL(PAL2, 1, 0, 0, VRAM_UI_BASE + GUI_LEFT), x, (u16)(y + 1), 1, (u16)(h - 2));
    VDP_fillTileMapRect(WINDOW, TILE_ATTR_FULL(PAL2, 1, 0, 0, VRAM_UI_BASE + GUI_RIGHT),(u16)(x + w - 1), (u16)(y + 1), 1, (u16)(h - 2));
    VDP_setTileMapXY(WINDOW, TILE_ATTR_FULL(PAL2, 1, 0, 0, VRAM_UI_BASE + GUI_TL), x, y);
    VDP_setTileMapXY(WINDOW, TILE_ATTR_FULL(PAL2, 1, 0, 0, VRAM_UI_BASE + GUI_TR), (u16)(x + w - 1), y);
    VDP_setTileMapXY(WINDOW, TILE_ATTR_FULL(PAL2, 1, 0, 0, VRAM_UI_BASE + GUI_BL), x, (u16)(y + h - 1));
    VDP_setTileMapXY(WINDOW, TILE_ATTR_FULL(PAL2, 1, 0, 0, VRAM_UI_BASE + GUI_BR), (u16)(x + w - 1), (u16)(y + h - 1));
}

static void win_text_n(u16 x, u16 y, u16 pal, const char *s, u16 max_chars) {
    if (!s) return;
    for (u16 i = 0; i < max_chars && s[i] != '\0' && (x + i) < 40u; i++) {
        u8 c = (u8)s[i];
        u16 tid;
        if (c < 32u || c > 126u) c = 32u;
        if (c < 96u) tid = (u16)(VRAM_FONT_BASE + (u16)(c - 32u));
        else if (c < 116u) tid = (u16)(VRAM_FONT_EXT_A + (u16)(c - 96u));
        else tid = (u16)(VRAM_FONT_EXT_B + (u16)(c - 116u));
        VDP_setTileMapXY(WINDOW, TILE_ATTR_FULL(pal, 1, 0, 0, tid), (u16)(x + i), y);
    }
}

static void win_text(u16 x, u16 y, u16 pal, const char *s) {
    win_text_n(x, y, pal, s, 40u);
}

static void append_str(char *dst, u16 *pos, u16 cap, const char *src) {
    if (!src) return;
    while (*src && (u16)(*pos + 1u) < cap) dst[(*pos)++] = *src++;
    dst[*pos] = '\0';
}

static void append_int(char *dst, u16 *pos, u16 cap, s16 val) {
    char tmp[8];
    u16 n = 0;
    s32 v = val;
    if (v < 0) {
        if ((u16)(*pos + 1u) < cap) dst[(*pos)++] = '-';
        v = -v;
    }
    if (v == 0) tmp[n++] = '0';
    else { while (v > 0 && n < 7u) { tmp[n++] = (char)('0' + (v % 10)); v /= 10; } }
    while (n > 0 && (u16)(*pos + 1u) < cap) dst[(*pos)++] = tmp[--n];
    dst[*pos] = '\0';
}

static u8  g_win_layout = 255;
static u16 g_hud_tick = 0;
static u16 g_last_title_sig = 0xFFFFu;
static u16 g_last_save_sig = 0xFFFFu;
static u16 g_last_credits_sig = 0xFFFFu;
static u16 g_last_pmenu_sig = 0xFFFFu;
static u16 g_last_atlas_sig = 0xFFFFu;
static char g_last_hud_line[40];

static u8  g_gen_title_phase = 255u;
static u8  g_gen_title_glyphs_baked = 0u; /* 0=none, 1=Stage0 Press Start+particles, 2=Stage1 cursor+stars+ver */
static u8  g_gen_title_curtain_px = 32u;
static u8  g_gen_title_reveal_bloom = 0u;
static u8  g_gen_title_bloom_active = 0u;
static s16 g_gen_title_bga_vofs = 0;
static s16 g_gen_title_cur_y = 160;
static u8  g_gen_title_menu_drawn = 0u;
static u8  g_gen_title_ps_drawn = 0u;
static u8  g_gen_title_zoom_active = 0u; /* 1 = 30fps double-buffered BG_A crest zoom + white ramp active */
static u8  g_gen_title_zoom_page = 0u;   /* 0 = Page 0 (rows 4..23), 1 = Page 1 (rows 36..55) */
static u8  g_gen_title_flash_w = 0u;     /* 0..7 pure-white RGB333 additive flash intensity */

static void bgb_fill_box(u16 x, u16 y, u16 w, u16 h) {
    VDP_fillTileMapRect(BG_B, TILE_ATTR_FULL(PAL2, 1, 0, 0, VRAM_UI_BASE + GUI_FILL), x, y, w, h);
    if (w < 2u || h < 2u) return;
    VDP_fillTileMapRect(BG_B, TILE_ATTR_FULL(PAL2, 1, 0, 0, VRAM_UI_BASE + GUI_TOP),   (u16)(x + 1u), y, (u16)(w - 2u), 1u);
    VDP_fillTileMapRect(BG_B, TILE_ATTR_FULL(PAL2, 1, 0, 0, VRAM_UI_BASE + GUI_BOT),   (u16)(x + 1u), (u16)(y + h - 1u), (u16)(w - 2u), 1u);
    VDP_fillTileMapRect(BG_B, TILE_ATTR_FULL(PAL2, 1, 0, 0, VRAM_UI_BASE + GUI_LEFT),  x, (u16)(y + 1u), 1u, (u16)(h - 2u));
    VDP_fillTileMapRect(BG_B, TILE_ATTR_FULL(PAL2, 1, 0, 0, VRAM_UI_BASE + GUI_RIGHT), (u16)(x + w - 1u), (u16)(y + 1u), 1u, (u16)(h - 2u));
    VDP_setTileMapXY(BG_B, TILE_ATTR_FULL(PAL2, 1, 0, 0, VRAM_UI_BASE + GUI_TL), x, y);
    VDP_setTileMapXY(BG_B, TILE_ATTR_FULL(PAL2, 1, 0, 0, VRAM_UI_BASE + GUI_TR), (u16)(x + w - 1u), y);
    VDP_setTileMapXY(BG_B, TILE_ATTR_FULL(PAL2, 1, 0, 0, VRAM_UI_BASE + GUI_BL), x, (u16)(y + h - 1u));
    VDP_setTileMapXY(BG_B, TILE_ATTR_FULL(PAL2, 1, 0, 0, VRAM_UI_BASE + GUI_BR), (u16)(x + w - 1u), (u16)(y + h - 1u));
}

static void bgb_text_n(u16 x, u16 y, u16 pal, const char *s, u16 max_chars) {
    if (!s) return;
    for (u16 i = 0u; i < max_chars && s[i] != '\0' && (x + i) < 40u; i++) {
        u8 c = (u8)s[i];
        u16 tid;
        if (c < 32u || c > 126u) c = 32u;
        if (c < 96u) tid = (u16)(VRAM_FONT_BASE + (u16)(c - 32u));
        else if (c < 116u) tid = (u16)(VRAM_FONT_EXT_A + (u16)(c - 96u));
        else tid = (u16)(VRAM_FONT_EXT_B + (u16)(c - 116u));
        VDP_setTileMapXY(BG_B, TILE_ATTR_FULL(pal, 1, 0, 0, tid), (u16)(x + i), y);
    }
}

static void bgb_text(u16 x, u16 y, u16 pal, const char *s) {
    bgb_text_n(x, y, pal, s, 40u);
}

static void gen_clear_title_bgb_rect(u16 x, u16 y, u16 w, u16 h) {
    u8 lock = (u8)((g_title_hint_active && g_vdp_bulk_depth == 0u) ? 1u : 0u);
    if (lock) SYS_disableInts();
    for (u16 ty = 0u; ty < h; ty++) {
        for (u16 tx = 0u; tx < w; tx++) {
            VDP_setTileMapXY(BG_B, 0u, (u16)(x + tx), (u16)(y + ty));
        }
    }
    if (lock) SYS_enableInts();
}

static u16 g_gen_title_pal2_base[16];
static u8  g_gen_title_pal2_valid = 0u;

static void upload_genesis_title_pal2(u8 is_menu) {
    static u16 cram2[16];
    for (u16 c = 0u; c < 16u; c++) {
        cram2[c] = hearth_rgb_to_genesis_bgr333(HEARTH_PALETTES_RGB[2][c]);
    }
    cram2[6]  = 0x0020u; /* Deep forest-ink outline for gliding gilded cursor */
    cram2[8]  = 0x026Eu; /* Warm autumn amber-orange leaf fill */
    cram2[9]  = 0x002Cu; /* Deep crimson-rust autumn leaf shade */
    cram2[10] = 0x06E8u; /* Radiant emerald-gold Hollow Oak spirit mote */
    cram2[11] = 0x0EC8u; /* Cool cerulean-silver twilight sky starlight */
    if (is_menu) {
        cram2[1]  = 0x0242u; /* Grandia mossy pine fill (matches Pause Menu) */
        cram2[5]  = 0x0AA8u; /* Subtle muted slate-cream for corner version string */
        cram2[7]  = 0x04CEu; /* Antique gilded brass trim & gliding cursor arrow */
        cram2[15] = 0x0CEEu; /* Warm storybook cream text & sparkle core */
    } else {
        cram2[1]  = 0x0202u; /* Deep ink drop-shadow for floating Press Start */
        cram2[7]  = 0x04CEu; /* Radiant gold bright pulse beat */
        cram2[15] = 0x0CEEu; /* Warm cream soft pulse beat */
    }
    for (u16 c = 0u; c < 16u; c++) {
        g_gen_title_pal2_base[c] = cram2[c];
    }
    g_gen_title_pal2_valid = 1u;
    gen_set_cram_target(32, cram2, 16, (g_vdp_bulk_depth > 0u) ? CPU : DMA_QUEUE);
}

static void pack_gen_glyph_tile(u32 out_tile[8], u8 ch, u8 fg, u8 bg, u8 shadow_col) {
    u8 pix[64];
    u8 fi = (ch >= 32u && ch <= 126u) ? (u8)(ch - 32u) : 0u;
    for (u8 i = 0u; i < 64u; i++) pix[i] = bg;
    if (shadow_col != 0u) {
        for (u8 gy = 0u; gy < 8u; gy++) {
            u8 b5 = (u8)(GEN_FONT_5X8[fi][gy] & 0x1Fu);
            for (u8 gx = 0u; gx < 5u; gx++) {
                if (b5 & (u8)(16u >> gx)) {
                    u8 px = (u8)(gx + 1u);
                    if (px + 1u < 8u) pix[(u8)((gy << 3) + px + 1u)] = shadow_col;
                    if (gy + 1u < 8u) {
                        pix[(u8)(((gy + 1u) << 3) + px)] = shadow_col;
                        if (px + 1u < 8u) pix[(u8)(((gy + 1u) << 3) + px + 1u)] = shadow_col;
                    }
                }
            }
        }
    }
    for (u8 gy = 0u; gy < 8u; gy++) {
        u8 b5 = (u8)(GEN_FONT_5X8[fi][gy] & 0x1Fu);
        for (u8 gx = 0u; gx < 5u; gx++) {
            if (b5 & (u8)(16u >> gx)) {
                pix[(u8)((gy << 3) + gx + 1u)] = fg;
            }
        }
    }
    for (u8 gy = 0u; gy < 8u; gy++) {
        u32 row = 0u;
        for (u8 gx = 0u; gx < 8u; gx++) {
            row = (row << 4) | (u32)(pix[(u8)((gy << 3) + gx)] & 0x0Fu);
        }
        out_tile[gy] = row;
    }
}

static void bake_genesis_title_glyphs(u8 stage) {
    static const u8 PS_GLYPHS[7] = { 'P', 'r', 'e', 's', 'S', 't', 'a' };
    /* Crisp 8x8 antique gilded pointer arrow (6=dark outline, 7=gold, F=cream bevel) */
    static const u32 CURSOR_TILE[8] = {
        0x06600000u, 0x06F60000u, 0x06F76000u, 0x06777600u,
        0x06777600u, 0x06776000u, 0x06760000u, 0x06600000u
    };
    /* Delicate 3x3 twilight sky star (B=cerulean-silver cross, F=bright cream core) */
    static const u32 SKY_STAR_TILE[8] = {
        0x00000000u, 0x00000000u, 0x000B0000u, 0x00BFB000u,
        0x000B0000u, 0x00000000u, 0x00000000u, 0x00000000u
    };
    /* Fluttering 6x5 Alderbrook autumn leaf (7=gold tip, 8=amber, 9=crimson-rust) */
    static const u32 LEAF_TILE[8] = {
        0x00000000u, 0x00007700u, 0x00078800u, 0x00889000u,
        0x00990000u, 0x09000000u, 0x00000000u, 0x00000000u
    };
    /* Radiant 5x5 Hollow Oak spirit mote (A=emerald-gold aura, F=cream core) */
    static const u32 SPARK_TILE[8] = {
        0x00000000u, 0x000A0000u, 0x00AFA000u, 0x0AFFFA00u,
        0x00AFA000u, 0x000A0000u, 0x00000000u, 0x00000000u
    };
    static u32 tiles[16][8];
    if (g_gen_title_glyphs_baked == stage) return;
    g_last_portrait_id = 0u; /* Invalidate dialogue portrait tile cache at VRAM_PORTRAIT_BASE */
    if (g_vdp_bulk_depth == 0u) VDP_waitDMACompletion();
    if (stage == 1u) {
        for (u8 gi = 0u; gi < 7u; gi++) {
            pack_gen_glyph_tile(tiles[gi],      PS_GLYPHS[gi],  7u, 0u, 1u); /* Gold + ink shadow */
            pack_gen_glyph_tile(tiles[gi + 7u], PS_GLYPHS[gi], 15u, 0u, 1u); /* Cream + ink shadow */
        }
    } else {
        /* Tiles 0..7: transparent-bg version string; Tile 8: gliding gilded cursor; Tile 9: sky star */
        const char *ver = HEARTH_VERSION_STR;
        u8 ended = 0u;
        for (u8 i = 0u; i < 8u; i++) {
            if (!ended && ver[i] == '\0') ended = 1u;
            pack_gen_glyph_tile(tiles[i], ended ? (u8)' ' : (u8)ver[i], 5u, 0u, 0u);
        }
        for (u8 r = 0u; r < 8u; r++) {
            tiles[8][r] = CURSOR_TILE[r];
            tiles[9][r] = SKY_STAR_TILE[r];
            tiles[10][r] = 0u;
            tiles[11][r] = 0u;
            tiles[12][r] = 0u;
            tiles[13][r] = 0u;
        }
    }
    for (u8 r = 0u; r < 8u; r++) {
        tiles[14][r] = LEAF_TILE[r];
        tiles[15][r] = SPARK_TILE[r];
    }
    VDP_loadTileData(&tiles[0][0], VRAM_PORTRAIT_BASE, 16u, CPU);
    if (g_vdp_bulk_depth == 0u) VDP_setAutoInc(2);
    g_gen_title_glyphs_baked = stage;
}

static void gen_apply_title_bloom(u8 bloom) {
    static u16 pal_tmp[16];
    u8 p;
    u16 add_r = (u16)((bloom >= 8u) ? 2u : (bloom >= 3u ? 1u : 0u));
    u16 add_g = (u16)((bloom >= 9u) ? 2u : (bloom >= 4u ? 1u : 0u));
    u16 add_b = (u16)((bloom >= 10u) ? 1u : 0u);
    static const u16 PAL_OFF[3] = { 0u, 16u, 48u };
    for (p = 0u; p < 3u; p++) {
        const uint16_t *src = CINEMA_ROM_PALS[CG_TITLE_ROM_PLATE][p];
        for (u16 i = 0u; i < 16u; i++) {
            u16 c = src[i];
            if (p == 0u && i == 0u) {
                pal_tmp[i] = 0x0000u; /* Pure black curtain backdrop */
            } else if (bloom == 0u) {
                pal_tmp[i] = c;
            } else {
                u16 r = (u16)(((c >> 1) & 7u) + add_r);
                u16 g = (u16)(((c >> 5) & 7u) + add_g);
                u16 b = (u16)(((c >> 9) & 7u) + add_b);
                if (r > 7u) r = 7u;
                if (g > 7u) g = 7u;
                if (b > 7u) b = 7u;
                pal_tmp[i] = (u16)((b << 9) | (g << 5) | (r << 1));
            }
        }
        gen_set_cram_target(PAL_OFF[p], pal_tmp, 16u, DMA_QUEUE);
    }
    g_gen_title_bloom_active = (bloom > 0u) ? 1u : 0u;
}

static void gen_apply_title_white_flash(u8 white_lvl, TransferMethod tm) {
    static const u16 PAL_OFF[3] = { 0u, 16u, 48u };
    static u16 pal_tmp[16];
    u16 wcol = (u16)(((u16)white_lvl << 9) | ((u16)white_lvl << 5) | ((u16)white_lvl << 1));
    for (u8 p = 0u; p < 3u; p++) {
        const uint16_t *src = CINEMA_ROM_PALS[CG_TITLE_ROM_PLATE][p];
        for (u16 i = 0u; i < 16u; i++) {
            u16 c = src[i];
            if (p == 0u && i == 0u) {
                pal_tmp[i] = wcol; /* Backdrop & H-Int curtains flash pure white -> pure black! */
            } else if (white_lvl == 0u) {
                pal_tmp[i] = c;
            } else {
                u16 r = (u16)(((c >> 1) & 7u) + (u16)white_lvl);
                u16 g = (u16)(((c >> 5) & 7u) + (u16)white_lvl);
                u16 b = (u16)(((c >> 9) & 7u) + (u16)white_lvl);
                if (r > 7u) r = 7u;
                if (g > 7u) g = 7u;
                if (b > 7u) b = 7u;
                pal_tmp[i] = (u16)((b << 9) | (g << 5) | (r << 1));
            }
        }
        gen_set_cram_target(PAL_OFF[p], pal_tmp, 16u, tm);
    }
    /* Also fade PAL2 (Press Start shadow/gold, falling leaves, spirit motes, menu chrome) cleanly from pure white! */
    if (g_gen_title_pal2_valid) {
        for (u16 i = 0u; i < 16u; i++) {
            u16 c = g_gen_title_pal2_base[i];
            if (white_lvl == 0u) {
                pal_tmp[i] = c;
            } else {
                u16 r = (u16)(((c >> 1) & 7u) + (u16)white_lvl);
                u16 g = (u16)(((c >> 5) & 7u) + (u16)white_lvl);
                u16 b = (u16)(((c >> 9) & 7u) + (u16)white_lvl);
                if (r > 7u) r = 7u;
                if (g > 7u) g = 7u;
                if (b > 7u) b = 7u;
                pal_tmp[i] = (u16)((b << 9) | (g << 5) | (r << 1));
            }
        }
        gen_set_cram_target(32u, pal_tmp, 16u, tm);
    }
}

/* Full-Screen 320x224 (40x28) Uncropped Hardware-DMA 13-Step Title Logo Fly-In!
 * Streams pre-baked deduplicated 4bpp ROM frames (<= 359 unique tiles/step, matching Native PC
 * SCALE_STEPS & CYT_STEPS, resting pixel-locked on CG_TITLE_ROM_PLATE at 136x73 centered 160,69)
 * into alternating double-buffered VRAM pages (Page 0 = VRAM_BG_BASE / BG_A rows 0..27,
 * Page 1 = VRAM_CG_BASE / BG_A rows 32..59). Uses <= 3.77 KB VBlank DMA/frame (<53% NTSC budget)
 * and <2% M68000 CPU at locked 60.00fps with ZERO cropping and ZERO audio stutter! */
static u8  g_gen_title_zoom_step = 0u; /* Currently displayed staggered step (0..12) */
static u8  g_gen_zoom_frame = 0u;      /* Monotonic sub-frame counter (0..47) -> never skips sub 0! */

static void gen_apply_logo_white_flash(u8 white_lvl, TransferMethod tm) {
    static u16 pal_tmp[16];
    u16 wcol = (u16)(((u16)white_lvl << 9) | ((u16)white_lvl << 5) | ((u16)white_lvl << 1));
    for (u16 i = 0u; i < 16u; i++) {
        u16 c = GEN_LOGO_PAL[i];
        if (i == 0u) {
            pal_tmp[i] = wcol; /* Pure black backdrop -> blinding pure white 0x0EEE! */
        } else if (white_lvl == 0u) {
            pal_tmp[i] = c;
        } else {
            u16 r = (u16)(((c >> 1) & 7u) + (u16)white_lvl);
            u16 g = (u16)(((c >> 5) & 7u) + (u16)white_lvl);
            u16 b = (u16)(((c >> 9) & 7u) + (u16)white_lvl);
            if (r > 7u) r = 7u;
            if (g > 7u) g = 7u;
            if (b > 7u) b = 7u;
            pal_tmp[i] = (u16)((b << 9) | (g << 5) | (r << 1));
        }
    }
    gen_set_cram_target(0u, pal_tmp, 16u, tm);
}

static void gen_enter_title_zoom(void) {
    static const u32 GEN_BLANK_TILE[8] = { 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u };
    const uint16_t *mp0 = GEN_LOGO_STEP_MAP_PTRS[0];
    u16 cnt0 = GEN_LOGO_STEP_TILES_CNT[0];

    g_gen_title_zoom_active = 1u;
    g_gen_title_zoom_page = 0u;
    g_gen_title_zoom_step = 0u;
    g_gen_zoom_frame = 0u;
    g_gen_title_flash_w = 0u;
    g_gen_title_curtain_px = 0u;
    g_gen_title_reveal_bloom = 0u;
    g_gen_title_bloom_active = 0u;
    g_gen_title_bga_vofs = 0;
    g_gen_title_cur_y = 160;
    g_gen_title_menu_drawn = 0u;
    g_gen_title_ps_drawn = 0u;
    g_terrain_vram_dirty = 1u;
    g_vista_vram_dirty = 1u;
    g_cinema_pals_active = 1u;
    gen_set_title_curtain_hint(0u);
    gen_audio_pause_bgm();

    gen_vdp_begin_bulk();
    upload_palettes_to_cram();
    gen_clear_plane(BG_B);
    gen_clear_plane(BG_A);
    gen_clear_plane(WINDOW);
    VDP_setWindowHPos(FALSE, 0);
    VDP_setWindowVPos(FALSE, 0);
    g_win_layout = 255u;
    VDP_setBackgroundColor(0); /* PAL0[0] pure black backdrop */
    VDP_setSpriteFull(0, -32, -32, SPRITE_SIZE(1, 1), 0, 0);
    VDP_updateSprites(1, CPU);

    /* Upload dedicated blank transparent Tile 0 for both VRAM pages (16 and 884) */
    VDP_loadTileData(GEN_BLANK_TILE, VRAM_BG_BASE, 1u, CPU);
    VDP_loadTileData(GEN_BLANK_TILE, VRAM_CG_BASE, 1u, CPU);

    /* Upload Step 0 (4.20x full-screen 320x224 close-up) into Page 0 while display is blanked */
    if (cnt0 > 0u) {
        VDP_loadTileData(GEN_LOGO_STEP_TILE_PTRS[0], (u16)(VRAM_BG_BASE + 1u), cnt0, CPU);
    }
    hearth_memset(g_ui_stage, 0, (u32)(28u * 64u * sizeof(u16)));
    for (u16 ry = 0u; ry < GEN_LOGO_MAP_TH; ry++) {
        u16 *dst = &g_ui_stage[ry << 6];
        const uint16_t *src = &mp0[ry * GEN_LOGO_MAP_TW];
        for (u16 tx = 0u; tx < GEN_LOGO_MAP_TW; tx++) {
            dst[tx] = (u16)(src[tx] + VRAM_BG_BASE);
        }
    }
    VDP_setTileMapData(GEN_VDP_BGA_ADDR, g_ui_stage, 0u, (u16)(28u * 64u), 2u, CPU);
    /* Pre-zero cols 40..63 in the 7-row DMA staging slice once for fast streaming below */
    hearth_memset(g_ui_stage, 0, (u32)(7u * 64u * sizeof(u16)));

    g_fade_level = 0u;
    g_gen_local_fade = 0u;
    g_cram_dirty_black = 0u;
    gen_apply_logo_white_flash(0u, CPU);
    VDP_setHorizontalScroll(BG_A, 0);
    VDP_setVerticalScroll(BG_A, 0);
    VDP_setHorizontalScrollVSync(BG_A, 0);
    VDP_setVerticalScrollVSync(BG_A, 0);
    VDP_setHorizontalScrollVSync(BG_B, 0);
    VDP_setVerticalScrollVSync(BG_B, 0);
    gen_vdp_end_bulk();
}

static void gen_step_title_zoom_frame(u8 tick) {
    /* Stream all 12 staggered steps (48 monotonic sub-frames 0..47) into the off-screen VRAM page:
     *   - <= 90 unique tiles (<= 2,880 B) + 7 tilemap rows (896 B) = <= 3,776 B VBlank DMA/frame!
     *   - Sub-frame 3 atomically flips VScroll (0 <-> 256) on the exact VBlank completion finishes! */
    if (g_gen_zoom_frame < 48u) {
        u8 next_step = (u8)((g_gen_zoom_frame >> 2) + 1u);
        u8 sub = (u8)(g_gen_zoom_frame & 3u);
        u8 dst_page = (u8)(next_step & 1u);
        u16 vram_base = dst_page ? VRAM_CG_BASE : VRAM_BG_BASE;
        u16 tot = GEN_LOGO_STEP_TILES_CNT[next_step];
        u16 t0 = (u16)(((u32)tot * (u32)sub) >> 2);
        u16 t1 = (u16)(((u32)tot * (u32)(sub + 1u)) >> 2);
        u16 cnt = (u16)(t1 - t0);
        u16 row0 = (u16)((u16)sub * 7u);
        const uint16_t *mp = GEN_LOGO_STEP_MAP_PTRS[next_step];

        if (cnt > 0u) {
            gen_queue_rom_tiles_dma(GEN_LOGO_STEP_TILE_PTRS[next_step] + ((u32)t0 << 3),
                                    (u16)(vram_base + 1u + t0), cnt);
        }
        for (u16 tr = 0u; tr < 7u; tr++) {
            u16 *dst = &g_ui_stage[tr << 6];
            const uint16_t *src = &mp[(u16)((row0 + tr) * GEN_LOGO_MAP_TW)];
            for (u16 tx = 0u; tx < GEN_LOGO_MAP_TW; tx++) {
                dst[tx] = (u16)(src[tx] + vram_base);
            }
        }
        VDP_setTileMapData(GEN_VDP_BGA_ADDR, g_ui_stage,
                           (u16)(((u16)(dst_page ? 32u : 0u) + row0) << 6),
                           (u16)(7u * 64u), 2u, DMA_QUEUE);

        if (sub == 3u) {
            g_gen_title_zoom_page = dst_page;
            g_gen_title_zoom_step = next_step;
        }
        g_gen_zoom_frame++;
    }
    VDP_setHorizontalScrollVSync(BG_A, 0);
    VDP_setVerticalScrollVSync(BG_A, g_gen_title_zoom_page ? 256 : 0);
    VDP_setHorizontalScrollVSync(BG_B, 0);
    VDP_setVerticalScrollVSync(BG_B, 0);

    if (tick >= (u8)HEARTH_TITLE_INTRO_FLASH_START) {
        u8 wl = (tick >= 67u) ? 7u : (u8)((((u16)(tick - (u8)HEARTH_TITLE_INTRO_FLASH_START) * 7u) + 4u) / 9u);
        if (wl != g_gen_title_flash_w) {
            g_gen_title_flash_w = wl;
            gen_apply_logo_white_flash(wl, DMA_QUEUE);
        }
    }
}

static void gen_step_title_anim(void) {
    u8 want_curtain = (u8)((g_hearth.mode == MODE_TITLE &&
                            g_hearth.title_phase == (u8)TITLE_PHASE_PRESS_START) ? 32u : 0u);
    if (g_hearth.mode == MODE_TITLE && g_hearth.title_intro_tick < (u8)HEARTH_TITLE_INTRO_FLASH_END) {
        u8 wl = (g_hearth.title_intro_tick < (u8)HEARTH_TITLE_INTRO_FLASH_HOLD)
              ? 7u
              : (u8)((((u16)((u8)HEARTH_TITLE_INTRO_FLASH_END - g_hearth.title_intro_tick) * 7u) + 8u) >> 4);
        if (wl > 7u) wl = 7u;
        if (wl != g_gen_title_flash_w) {
            g_gen_title_flash_w = wl;
            gen_apply_title_white_flash(wl, DMA_QUEUE);
        }
    } else if (g_gen_title_flash_w != 0u) {
        g_gen_title_flash_w = 0u;
        gen_apply_title_white_flash(0u, DMA_QUEUE);
    }

    if (g_gen_title_curtain_px > want_curtain) {
        u8 step = (g_gen_title_curtain_px > 16u) ? 3u : (g_gen_title_curtain_px > 4u ? 2u : 1u);
        g_gen_title_curtain_px = (g_gen_title_curtain_px > step)
                                 ? (u8)(g_gen_title_curtain_px - step) : 0u;
    } else if (g_gen_title_curtain_px < want_curtain) {
        u8 step = (g_gen_title_curtain_px < 16u) ? 3u : (g_gen_title_curtain_px < 28u ? 2u : 1u);
        u8 next_c = (u8)(g_gen_title_curtain_px + step);
        g_gen_title_curtain_px = (next_c > want_curtain) ? want_curtain : next_c;
    }

    gen_set_title_curtain_hint(g_gen_title_curtain_px);

    if (g_gen_title_reveal_bloom > 0u) {
        gen_apply_title_bloom(g_gen_title_reveal_bloom);
        g_gen_title_reveal_bloom--;
    } else if (g_gen_title_bloom_active) {
        gen_apply_title_bloom(0u);
    }

    /* Subtle upward reveal lift as black bars open + dreamy 1px vertical breathing on Stage 1 */
    if (want_curtain == 0u) {
        if (g_gen_title_curtain_px > 0u) {
            g_gen_title_bga_vofs = (s16)(-((s16)(g_gen_title_curtain_px + 4u) >> 3));
        } else if (g_hearth.mode == MODE_TITLE) {
            g_gen_title_bga_vofs = (s16)(HEARTH_SIN64[(g_hearth.frame_count >> 2) & 63u] >> 6);
        } else {
            g_gen_title_bga_vofs = 0;
        }
    } else {
        g_gen_title_bga_vofs = 0;
    }

    /* Smoothly glide Stage 1 gilded SAT cursor between options at 60fps */
    {
        s16 target_y = (s16)(160 + (s16)g_hearth.title_cursor * 8);
        s16 dy = (s16)(target_y - g_gen_title_cur_y);
        if (dy > 0) {
            s16 st = (dy > 6) ? 3 : ((dy > 2) ? 2 : 1);
            g_gen_title_cur_y = (s16)(g_gen_title_cur_y + st);
        } else if (dy < 0) {
            s16 ady = (s16)(-dy);
            s16 st = (ady > 6) ? 3 : ((ady > 2) ? 2 : 1);
            g_gen_title_cur_y = (s16)(g_gen_title_cur_y - st);
        }
    }
}

static void draw_genesis_title_cursor(void) {
#if HEARTH_DESIGNER_MODE
    static const char * const opts[4] = {
        "Start New Game  ",
        "Load Game       ",
        "Explore Evertale",
        "Credits         "
    };
    u8 cnt = 4u;
#else
    static const char * const opts[3] = {
        "Start New Game  ",
        "Load Game       ",
        "Credits         "
    };
    u8 cnt = 3u;
#endif
    static const u8 PS_SEQ[11] = { 0u, 1u, 2u, 3u, 3u, 255u, 4u, 5u, 6u, 1u, 5u };
    u8 phase = g_hearth.title_phase;

    if (phase != g_gen_title_phase) {
        g_gen_title_phase = phase;
        if (phase == (u8)TITLE_PHASE_PRESS_START) {
            if (g_gen_title_menu_drawn) {
                gen_clear_title_bgb_rect(9u, 19u, 22u, (u16)(cnt + 2u));
                gen_clear_title_bgb_rect(31u, 26u, 9u, 1u);
                g_gen_title_menu_drawn = 0u;
            }
            g_gen_title_ps_drawn = 0u;
            upload_genesis_title_pal2(0u);
            if (!g_title_hint_active) {
                bake_genesis_title_glyphs(1u);
            }
        } else {
            if (g_gen_title_ps_drawn) {
                gen_clear_title_bgb_rect(14u, 14u, 11u, 1u);
                g_gen_title_ps_drawn = 0u;
            }
            g_gen_title_menu_drawn = 0u;
            upload_genesis_title_pal2(1u);
            if (g_gen_title_curtain_px > 0u) {
                g_gen_title_reveal_bloom = 12u;
            }
            g_gen_title_cur_y = (s16)(160 + (s16)g_hearth.title_cursor * 8);
        }
    }

    if (phase == (u8)TITLE_PHASE_PRESS_START) {
        if (g_hearth.title_intro_tick >= (u8)HEARTH_TITLE_INTRO_CHIME && g_gen_title_curtain_px >= 24u) {
            static u16 g_ps_row_buf[11];
            u8 pulse = (u8)((g_hearth.frame_count >> 4) & 1u);
            u16 base_t = (u16)(VRAM_PORTRAIT_BASE + (pulse ? 7u : 0u));
            if (g_gen_title_glyphs_baked != 1u && !g_title_hint_active) {
                bake_genesis_title_glyphs(1u);
            }
            for (u16 i = 0u; i < 11u; i++) {
                u8 gi = PS_SEQ[i];
                g_ps_row_buf[i] = (gi == 255u) ? (u16)0u : (u16)TILE_ATTR_FULL(PAL2, 1, 0, 0, (u16)(base_t + gi));
            }
            if (g_vdp_bulk_depth > 0u) {
                VDP_setTileMapData(GEN_VDP_BGB_ADDR, g_ps_row_buf, (u16)(14u * 64u + 14u), 11u, 2u, CPU);
            } else {
                /* Atomic 22-byte VBlank DMA_QUEUE -> ZERO SYS_disableInts(), ZERO Title H-Int flicker! */
                VDP_setTileMapData(GEN_VDP_BGB_ADDR, g_ps_row_buf, (u16)(14u * 64u + 14u), 11u, 2u, DMA_QUEUE);
            }
            g_gen_title_ps_drawn = 1u;
        }
    } else if (g_gen_title_curtain_px == 0u) {
        if (!g_gen_title_menu_drawn) {
            bake_genesis_title_glyphs(2u);
            bgb_fill_box(9u, 19u, 22u, (u16)(cnt + 2u));
            for (u8 i = 0u; i < cnt; i++) {
                u16 y = (u16)(20u + i);
                bgb_text(13u, y, PAL2, opts[i]);
            }
#if HEARTH_SHOW_VERSION
            {
                const char *ver = HEARTH_VERSION_STR;
                u16 vlen = 0u;
                while (ver[vlen] != '\0' && vlen < 8u) vlen++;
                for (u16 k = 0u; k < vlen; k++) {
                    VDP_setTileMapXY(BG_B,
                                     TILE_ATTR_FULL(PAL2, 1, 0, 0, (u16)(VRAM_PORTRAIT_BASE + k)),
                                     (u16)(39u - vlen + k), 26u);
                }
            }
#endif
            g_gen_title_menu_drawn = 1u;
        }
    }
    g_last_title_sig = (u16)(((u16)phase << 8) |
                             ((u16)g_hearth.title_cursor << 4) |
                             ((g_hearth.title_intro_tick >= (u8)HEARTH_TITLE_INTRO_CHIME) ? 8u : 0u) |
                             ((g_gen_title_curtain_px == 0u) ? 4u : 0u) |
                             ((g_gen_title_curtain_px >= 24u) ? 2u : 0u) |
                             ((phase == (u8)TITLE_PHASE_PRESS_START) ? ((g_hearth.frame_count >> 4) & 1u) : 0u));
}

static void draw_genesis_save_menu(void) {
    char line[40];
    u16 pos;
    u16 hi_pal = g_cinema_pals_active ? PAL2 : PAL3;

    VDP_fillTileMapRect(WINDOW, TILE_ATTR_FULL(PAL2, 1, 0, 0, VRAM_UI_BASE + GUI_FILL), 1, 21, 38, 6);
    win_text(15, 21, hi_pal,
             g_hearth.save_menu_is_load ? "Load Game" : "Save Game");

    for (u8 s = 0u; s < (u8)HEARTH_SAVE_SLOTS; s++) {
        const HearthSaveSummary *sm = &g_hearth.save_slots[s];
        u8 sel = (s == g_hearth.save_menu_cursor) ? 1u : 0u;
        u16 pal = sel ? hi_pal : PAL2;
        pos = 0u;
        append_str(line, &pos, sizeof(line), sel ? "> " : "  ");
        append_int(line, &pos, sizeof(line), (s16)(s + 1u));
        append_str(line, &pos, sizeof(line), ". ");
        if (sm->valid) {
            const char *zname = HEARTH_ZONE_NAMES[(sm->zone_id < ZONE_COUNT) ? sm->zone_id : 0u];
            u8 k = 0u;
            while (zname[k] != '\0' && k < 14u && (u16)(pos + 1u) < sizeof(line)) {
                line[pos++] = zname[k++];
            }
            while (k < 14u && (u16)(pos + 1u) < sizeof(line)) {
                line[pos++] = ' ';
                k++;
            }
            line[pos] = '\0';
            append_str(line, &pos, sizeof(line), "Lv");
            append_int(line, &pos, sizeof(line), (s16)sm->hero_level);
            append_str(line, &pos, sizeof(line), " ");
            append_int(line, &pos, sizeof(line), (s16)sm->guilders);
            append_str(line, &pos, sizeof(line), "G ");
            {
                u16 mins = sm->play_minutes;
                u16 hrs = (u16)(mins / 60u);
                u16 rem = (u16)(mins % 60u);
                if (hrs < 10u) append_str(line, &pos, sizeof(line), "0");
                append_int(line, &pos, sizeof(line), (s16)hrs);
                append_str(line, &pos, sizeof(line), ":");
                if (rem < 10u) append_str(line, &pos, sizeof(line), "0");
                append_int(line, &pos, sizeof(line), (s16)rem);
            }
        } else {
            append_str(line, &pos, sizeof(line), "--- Empty Slot ---");
        }
        win_text_n(2, (u16)(22u + s), pal, line, 36u);
    }

    if (g_hearth.save_menu_msg_frames > 0u) {
        if (g_hearth.save_menu_msg_kind == 1u) {
            pos = 0u;
            append_str(line, &pos, sizeof(line), "Saved to Slot ");
            append_int(line, &pos, sizeof(line), (s16)(g_hearth.save_menu_cursor + 1u));
            append_str(line, &pos, sizeof(line), "!");
            win_text_n(11, 26, hi_pal, line, 24u);
        } else if (g_hearth.save_menu_msg_kind == 2u) {
            win_text(12, 26, hi_pal, "Slot is empty!");
        } else {
            win_text(10, 26, hi_pal, "Save data invalid!");
        }
    }
    g_last_save_sig = (u16)(((u16)g_hearth.save_menu_cursor << 8) ^
                            ((u16)(g_hearth.save_menu_is_load ? 1u : 0u) << 10) ^
                            ((u16)g_hearth.save_menu_msg_kind << 12) ^
                            ((g_hearth.save_menu_msg_frames > 0u) ? 0x4000u : 0u) ^
                            g_hearth.save_slots[0].guilders ^
                            (u16)(g_hearth.save_slots[1].guilders << 1) ^
                            (u16)(g_hearth.save_slots[2].guilders << 2));
}

static void draw_genesis_credits(void) {
    static const char * const CREDITS_LINES[18] = {
        "         Project Hearth             ",
        "      Tales of Two Worlds           ",
        "                                    ",
        "   Engine & Portable ANSI C Core    ",
        "      Hearthworks Interactive       ",
        "                                    ",
        "   Sega Genesis YM2612 / VDP Host   ",
        "   SNES Mode 1 / SPC700 Host        ",
        "   Desktop SDL2 & Web WASM Studio   ",
        "                                    ",
        "      16-Bit Art & Cutscenes        ",
        "     Emerald Dragon Inspired        ",
        "                                    ",
        "      Original 21-Track OST         ",
        "     Overture of Two Worlds         ",
        "                                    ",
        "     Thank you for playing!         ",
        "                                    "
    };
    u16 base = (u16)((g_hearth.credits_scroll >> 5) % 18u);
    VDP_fillTileMapRect(WINDOW, TILE_ATTR_FULL(PAL2, 1, 0, 0, VRAM_UI_BASE + GUI_FILL), 1, 21, 38, 6);
    win_text(9, 21, PAL2, "Project Hearth Credits");
    for (u8 r = 0u; r < 4u; r++) {
        u16 idx = (u16)((base + r) % 18u);
        win_text_n(2, (u16)(22u + r), PAL2, CREDITS_LINES[idx], 36u);
    }
    g_last_credits_sig = base;
}

static u16 compute_genesis_pmenu_sig(void) {
    const HearthPauseMenuState *mn = &g_hearth.menu;
    return (u16)(((u16)mn->tab << 8) ^ ((u16)mn->cursor << 2) ^
                 ((mn->msg_timer > 0u) ? 0x4000u : 0u) ^
                 ((u16)g_hearth.active_slot << 11) ^
                 (u16)g_hearth.potions ^ (u16)(g_hearth.eq_wand << 5) ^
                 (u16)(g_hearth.eq_cloak << 6) ^ (u16)(g_hearth.eq_charm << 7) ^
                 (g_hearth.auto_dash ? 0x1000u : 0u) ^
                 (g_hearth.opt_fast_text ? 0x2000u : 0u) ^
                 (g_hearth.opt_relaxed_timing ? 0x8000u : 0u) ^
                 (u16)g_hearth.party[0].hp ^ (u16)(g_hearth.party[0].mp << 3));
}

static u8 gen_party_portrait_id(u8 sprite_id) {
    if (sprite_id == SPR_FAMILIAR_BRAMBLE)   return (u8)PORTRAIT_BRAMBLE;
    if (sprite_id == SPR_FAMILIAR_LUMINA)    return (u8)PORTRAIT_LUMINA;
    if (sprite_id == SPR_EMBERFOX)           return (u8)PORTRAIT_EMBERFOX;
    if (sprite_id == SPR_FAUNA_ROBOT)        return (u8)PORTRAIT_COGLING;
    if (sprite_id == SPR_FAUNA_PENGUIN)      return (u8)PORTRAIT_FROSTPIN;
    if (sprite_id == SPR_ENEMY_GLOOMCAP)     return (u8)PORTRAIT_GLOOMCAP;
    if (sprite_id == SPR_ENEMY_THORNLING)    return (u8)PORTRAIT_THORNLING;
    if (sprite_id == SPR_ENEMY_DUSK_MOTH)    return (u8)PORTRAIT_DUSK_MOTH;
    if (sprite_id == SPR_ENEMY_RAT)          return (u8)PORTRAIT_GUTTER_RAT;
    if (sprite_id == SPR_ENEMY_SLIME)        return (u8)PORTRAIT_MIRE_SLIME;
    if (sprite_id == SPR_ENEMY_BOAR)         return (u8)PORTRAIT_BOAR;
    if (sprite_id == SPR_ENEMY_SCORPION)     return (u8)PORTRAIT_SCORPION;
    if (sprite_id == SPR_ENEMY_JUNGLE_PLANT) return (u8)PORTRAIT_CANOPY_MAW;
    if (sprite_id == SPR_ENEMY_CORAL_CRAB)   return (u8)PORTRAIT_CORAL_SNAPPER;
    if (sprite_id == SPR_ENEMY_FROST_YETI)   return (u8)PORTRAIT_FROST_YETI;
    if (sprite_id == SPR_ENEMY_MAGMA_GOLEM)  return (u8)PORTRAIT_MAGMA_GOLEM;
    if (sprite_id == SPR_ENEMY_AETHER_DRONE) return (u8)PORTRAIT_AETHER_DRONE;
    if (sprite_id == SPR_ENEMY_SEA_SERPENT)  return (u8)PORTRAIT_TIDAL_SERPENT;
    if (sprite_id == SPR_ENEMY_KRAKEN)       return (u8)PORTRAIT_ABYSSAL_KRAKEN;
    return (u8)PORTRAIT_ROWAN;
}

/* Bake 95 transparent-bg 1px-drop-shadowed ASCII 32..126 glyphs into VRAM_MENU_FONT (1148..1242)
 * so Pause Menu text floats crisply over the diagonally scrolling PROJECT HEARTH watermark! */
static void bake_genesis_menu_font(void) {
    for (u16 ch = 0u; ch < 95u; ch++) {
        u32 tile[8];
        for (u8 y = 0u; y < 8u; y++) {
            u8 cur_b = GEN_FONT_5X8[ch][y];
            u8 prv_b = (y > 0u) ? GEN_FONT_5X8[ch][y - 1u] : 0u;
            u8 fg = (u8)((cur_b & 0x1Fu) << 2);
            u8 sh = (u8)((((prv_b & 0x1Fu) << 2) | ((prv_b & 0x1Fu) << 1) | ((cur_b & 0x1Fu) << 1)) & (u8)(~fg));
            u32 row = 0u;
            for (u8 x = 0u; x < 8u; x++) {
                u8 bit = (u8)(0x80u >> x);
                u32 nib = (fg & bit) ? 15u : ((sh & bit) ? 1u : 0u);
                row = (row << 4) | nib;
            }
            tile[y] = row;
        }
        VDP_loadTileData(tile, (u16)(VRAM_MENU_FONT + ch), 1u, CPU);
    }
}

/* Fill the entire 64x64 BG_B scroll plane with the seamless brick-staggered 128x128
 * diagonal embossed "PROJECT HEARTH" logo watermark (prio=0 behind BG_A prio=1 chrome!). */
static void draw_genesis_pause_watermark_bgb(void) {
    u16 row_buf[64];
    for (u16 y = 0u; y < 64u; y++) {
        u16 wy = (u16)(y & 15u);
        u16 row_half = (u16)(wy & 7u);
        u16 shift_x = (wy >= 8u) ? 8u : 0u;
        const uint8_t *mrow = &MENU_WM_MAP[row_half * 16u];
        for (u16 x = 0u; x < 64u; x++) {
            u16 tid = (u16)(VRAM_MENU_WM_BASE + (u16)mrow[(x + shift_x) & 15u]);
            row_buf[x] = TILE_ATTR_FULL(PAL0, 0, 0, 0, tid);
        }
        VDP_setTileMapDataRow(BG_B, row_buf, y, 0u, 64u, CPU);
    }
}

static void pmenu_stage_fill_rect(u16 x, u16 y, u16 w, u16 h, u16 attr) {
    for (u16 ry = 0u; ry < h; ry++) {
        u16 *dst = &g_ui_stage[((y + ry) << 6) + x];
        for (u16 rx = 0u; rx < w; rx++) {
            dst[rx] = attr;
        }
    }
}

static void pmenu_draw_grandia_box(u16 x, u16 y, u16 w, u16 h) {
    u16 fill_a = 0u; /* Transparent tile 0 lets BG_B diagonal PROJECT HEARTH watermark glide smoothly behind! */
    u16 top_a  = TILE_ATTR_FULL(PAL0, 1, 0, 0, VRAM_MENU_CHROME + 1u);
    u16 bot_a  = TILE_ATTR_FULL(PAL0, 1, 0, 0, VRAM_MENU_CHROME + 2u);
    u16 l_a    = TILE_ATTR_FULL(PAL0, 1, 0, 0, VRAM_MENU_CHROME + 3u);
    u16 r_a    = TILE_ATTR_FULL(PAL0, 1, 0, 0, VRAM_MENU_CHROME + 4u);
    pmenu_stage_fill_rect(x, y, w, h, fill_a);
    pmenu_stage_fill_rect((u16)(x + 1u), y, (u16)(w - 2u), 1u, top_a);
    pmenu_stage_fill_rect((u16)(x + 1u), (u16)(y + h - 1u), (u16)(w - 2u), 1u, bot_a);
    pmenu_stage_fill_rect(x, (u16)(y + 1u), 1u, (u16)(h - 2u), l_a);
    pmenu_stage_fill_rect((u16)(x + w - 1u), (u16)(y + 1u), 1u, (u16)(h - 2u), r_a);
    g_ui_stage[(y << 6) + x] = TILE_ATTR_FULL(PAL0, 1, 0, 0, VRAM_MENU_CHROME + 5u);
    g_ui_stage[(y << 6) + (u16)(x + w - 1u)] = TILE_ATTR_FULL(PAL0, 1, 0, 0, VRAM_MENU_CHROME + 6u);
    g_ui_stage[((u16)(y + h - 1u) << 6) + x] = TILE_ATTR_FULL(PAL0, 1, 0, 0, VRAM_MENU_CHROME + 7u);
    g_ui_stage[((u16)(y + h - 1u) << 6) + (u16)(x + w - 1u)] = TILE_ATTR_FULL(PAL0, 1, 0, 0, VRAM_MENU_CHROME + 8u);
}

static void pmenu_draw_icon(u16 col, u16 row, u8 icon_id) {
    u16 b = (u16)(VRAM_MENU_BASE + ((u16)icon_id << 2));
    u16 o0 = (u16)((row << 6) + col);
    g_ui_stage[o0]             = TILE_ATTR_FULL(PAL0, 1, 0, 0, (u16)(b + 0u));
    g_ui_stage[(u16)(o0 + 1u)] = TILE_ATTR_FULL(PAL0, 1, 0, 0, (u16)(b + 1u));
    g_ui_stage[(u16)(o0 + 64u)]= TILE_ATTR_FULL(PAL0, 1, 0, 0, (u16)(b + 2u));
    g_ui_stage[(u16)(o0 + 65u)]= TILE_ATTR_FULL(PAL0, 1, 0, 0, (u16)(b + 3u));
}

static void pmenu_text_n(u16 x, u16 y, u16 pal, const char *s, u16 max_chars) {
    u16 *dst;
    if (!s || y >= 28u) return;
    dst = &g_ui_stage[(y << 6) + x];
    for (u16 i = 0u; i < max_chars && s[i] != '\0' && (x + i) < 40u; i++) {
        u8 c = (u8)s[i];
        if (c < 32u || c > 126u) c = 32u;
        if (c == 32u) {
            dst[i] = 0u;
        } else {
            u16 tid = (u16)(VRAM_MENU_FONT + (u16)(c - 32u));
            dst[i] = TILE_ATTR_FULL(pal, 1, 0, 0, tid);
        }
    }
}

static void pmenu_text(u16 x, u16 y, u16 pal, const char *s) {
    pmenu_text_n(x, y, pal, s, 40u);
}

static void pmenu_draw_portrait(u16 col, u16 row) {
    for (u16 py = 0u; py < 4u; py++) {
        u16 *dst = &g_ui_stage[((row + py) << 6) + col];
        for (u16 px = 0u; px < 4u; px++) {
            u16 pt = (u16)(VRAM_PORTRAIT_BASE + (py << 2) + px);
            dst[px] = TILE_ATTR_FULL(PAL1, 1, 0, 0, pt);
        }
    }
}

static void upload_genesis_menu_pals(u8 active) {
    static u16 cram2[16];
    static u16 cram3[16];
    for (u16 c = 0u; c < 16u; c++) {
        cram2[c] = hearth_rgb_to_genesis_bgr333(HEARTH_PALETTES_RGB[2][c]);
        cram3[c] = hearth_rgb_to_genesis_bgr333(HEARTH_PALETTES_RGB[3][c]);
    }
    if (active) {
        gen_set_cram_target(0, MENU_ART_PAL_GEN, 16, CPU);
        g_last_pal_id = 255u;
        g_prev_cram_valid = 0u;
        cram2[1]  = 0x0020u; /* Crisp deep pine ink 1px drop shadow behind transparent menu glyphs */
        cram2[15] = 0x0CEEu; /* Warm cream text */
        cram3[1]  = 0x0020u; /* Crisp deep pine ink 1px drop shadow */
        cram3[15] = 0x06EEu; /* Radiant gold highlight text */
        gen_set_cram_target(32, cram2, 16, CPU);
        gen_set_cram_target(48, cram3, 16, CPU);
    } else {
        gen_set_cram_target(32, cram2, 16, CPU);
        /* Never clobber Title / Cinema Plate 23's PAL3 when returning to Title Screen! */
        if (!g_cinema_pals_active) {
            gen_set_cram_target(48, cram3, 16, CPU);
        }
    }
}

static void pad_line_to(char *buf, u16 *pos, u16 max_len, u16 target) {
    while (*pos < target && (u16)(*pos + 1u) < max_len) {
        buf[(*pos)++] = ' ';
    }
    buf[*pos] = '\0';
}

static void pmenu_wrap2(u16 col, u16 row, u16 pal, const char *s, u16 w) {
    u16 n = 0u, cut = 0u;
    if (s == NULL) return;
    while (s[n] != '\0' && n < w) {
        if (s[n] == ' ') cut = n;
        n++;
    }
    if (s[n] != '\0' && cut > 0u) n = cut;
    pmenu_text_n(col, row, pal, s, n);
    if (s[n] != '\0') {
        if (s[n] == ' ') n++;
        pmenu_text_n(col, (u16)(row + 1u), pal, s + n, w);
    }
}

static u8 g_gen_pmenu_port_pid = 0u;

static void draw_genesis_pause_menu(void) {
    static const char * const TAB_TITLES[8] = {
        "Party & Status", "Items & Creel", "Equipment", "Spellbook",
        "Heart Locket", "Familiar Bestiary", "Adventure Journal", "System & Options"
    };
    static const char * const PIP_QUIPS[8] = {
        "Everyone's raring to go!",
        "Tonics, treats & fishing creel!",
        "Rowan's gear shines bright!",
        "Cast field spells from here!",
        "One piece per Virtue in Locket!",
        "Serenade foes to unlock entries!",
        "Check quests & story notes!",
        "Save on the World Map anytime!"
    };
    static const char * const INM[4]  = { "Sun Tonic", "Star Drop", "Familiar Treat", "Golden Babana" };
    static const char * const SL[3]   = { "Wand: ", "Cloak: ", "Charm: " };
    static const char * const QB[4]   = { "Open", "Active", "Ready", "Done" };
    const HearthPauseMenuState *mn = &g_hearth.menu;
    char line[40];
    u16 pos;
    u8 tab = (mn->tab < (u8)PMENU_TAB_COUNT) ? mn->tab : 0u;
    u8 cur = mn->cursor;
    u8 want_pid = 0u;

    /* Resolve active 32x32 Studio Ghibli painted portrait for Party / Equip / discovered Bestiary */
    if (tab == PMENU_TAB_PARTY) {
        u8 pcnt = g_hearth.party_count;
        if (pcnt == 0u || pcnt > HEARTH_MAX_PARTY) pcnt = 3u;
        want_pid = gen_party_portrait_id(g_hearth.party[(cur < pcnt) ? cur : 0u].sprite_id);
    } else if (tab == PMENU_TAB_EQUIP) {
        want_pid = (u8)PORTRAIT_ROWAN;
    } else if (tab == PMENU_TAB_BESTIARY) {
        if (cur < (u8)HEARTH_BESTIARY_COUNT && ((g_hearth.bestiary_caught_mask & (u16)(1u << cur)) != 0u)) {
            want_pid = gen_party_portrait_id(HEARTH_BESTIARY_TABLE[cur].sprite_id);
        }
    }
    g_gen_pmenu_port_pid = want_pid;

    /* Build complete 40x27 transparent BG_A stage in WRAM (zero mid-frame VDP writes or flicker!) */
    hearth_memset(g_ui_stage, 0, 27u * 64u * sizeof(u16));
    pmenu_draw_grandia_box(0, 5, 40, 18);
    pmenu_draw_grandia_box(0, 23, 40, 4);

    /* Top Ribbon: All 8 baked 16x16 pixel-art icons (active icon pops UP 1 tile!) */
    for (u8 t = 0u; t < 8u; t++) {
        u16 col = (u16)(2u + (u16)t * 4u);
        pmenu_draw_icon(col, (t == tab) ? 1u : 2u, t);
    }

    /* Grandia top-right Level & Guilders badge */
    pos = 0;
    append_str(line, &pos, sizeof(line), "Lv.");
    append_int(line, &pos, sizeof(line), (s16)g_hearth.hero_level);
    pmenu_text_n(34u, 1u, PAL2, line, 6u);
    pos = 0;
    append_int(line, &pos, sizeof(line), (s16)g_hearth.guilders);
    append_str(line, &pos, sizeof(line), "G");
    pmenu_text_n(34u, 2u, PAL3, line, 6u);

    /* Full unabbreviated Title-Case heading directly under the icon ribbon */
    pmenu_text_n(2u, 4u, PAL3, TAB_TITLES[tab], 36u);

    if (tab == PMENU_TAB_PARTY) {
        u8 pcnt = g_hearth.party_count;
        if (pcnt == 0u || pcnt > HEARTH_MAX_PARTY) pcnt = 3u;
        const HearthPartyMember *selm = &g_hearth.party[(cur < pcnt) ? cur : 0u];
        pmenu_draw_portrait(2u, 6u);
        pos = 0;
        append_str(line, &pos, sizeof(line), selm->name);
        append_str(line, &pos, sizeof(line), "  Level ");
        append_int(line, &pos, sizeof(line), (s16)g_hearth.hero_level);
        pmenu_text_n(7u, 6u, PAL3, line, 31u);
        pos = 0;
        append_str(line, &pos, sizeof(line), "Exp ");
        append_int(line, &pos, sizeof(line), (s16)g_hearth.hero_exp);
        append_str(line, &pos, sizeof(line), "/");
        append_int(line, &pos, sizeof(line), (s16)g_hearth.exp_to_next);
        append_str(line, &pos, sizeof(line), "  Spirit ");
        append_int(line, &pos, sizeof(line), (s16)g_hearth.spirit_gauge);
        append_str(line, &pos, sizeof(line), "%");
        pmenu_text_n(7u, 7u, PAL2, line, 31u);
        pos = 0;
        append_str(line, &pos, sizeof(line), "Attack ");
        append_int(line, &pos, sizeof(line), selm->atk);
        append_str(line, &pos, sizeof(line), "  Defense ");
        append_int(line, &pos, sizeof(line), selm->def);
        pmenu_text_n(7u, 8u, PAL2, line, 31u);
        pmenu_text(7u, 9u, PAL3, "Press A to set Field Leader");
        {
            u8 step = (pcnt <= 3u) ? 3u : ((pcnt <= 5u) ? 2u : 1u);
            u8 y0 = (pcnt <= 5u) ? 12u : 13u;
            for (u8 i = 0u; i < pcnt; i++) {
                const HearthPartyMember *m = &g_hearth.party[i];
                pos = 0;
                append_str(line, &pos, sizeof(line), (cur == i) ? ">" : " ");
                append_str(line, &pos, sizeof(line), m->name);
                if (g_hearth.active_slot == i) append_str(line, &pos, sizeof(line), " *");
                pad_line_to(line, &pos, sizeof(line), 15u);
                append_str(line, &pos, sizeof(line), "HP ");
                append_int(line, &pos, sizeof(line), m->hp);
                append_str(line, &pos, sizeof(line), "/");
                append_int(line, &pos, sizeof(line), m->max_hp);
                pad_line_to(line, &pos, sizeof(line), 27u);
                append_str(line, &pos, sizeof(line), "MP ");
                append_int(line, &pos, sizeof(line), m->mp);
                pmenu_text_n(2u, (u16)(y0 + (u16)i * step), (cur == i) ? PAL3 : PAL2, line, 36u);
            }
        }
    } else if (tab == PMENU_TAB_ITEMS) {
        u8 q[4] = { g_hearth.potions, g_hearth.star_drops, g_hearth.snacks, g_hearth.babanas };
        pmenu_text(2u, 6u, PAL3, "Field Supplies (Press A to Use)");
        for (u8 i = 0u; i < 4u; i++) {
            pos = 0;
            append_str(line, &pos, sizeof(line), (cur == i) ? ">" : " ");
            append_str(line, &pos, sizeof(line), INM[i]);
            pad_line_to(line, &pos, sizeof(line), 20u);
            append_str(line, &pos, sizeof(line), "x");
            append_int(line, &pos, sizeof(line), (s16)q[i]);
            pmenu_text_n(2u, (u16)(8u + i * 2u), (cur == i) ? PAL3 : PAL2, line, 36u);
        }
        pmenu_text(2u, 17u, PAL3, "Key Items & Fishing Creel");
        pos = 0;
        append_str(line, &pos, sizeof(line), "Keys: ");
        if (g_hearth.flag_has_wand) append_str(line, &pos, sizeof(line), "Wand  ");
        if (g_hearth.has_milo_bell) append_str(line, &pos, sizeof(line), "Bell  ");
        if (g_hearth.flag_sewer_key) append_str(line, &pos, sizeof(line), "Sewer Key");
        if (!g_hearth.flag_has_wand && !g_hearth.has_milo_bell && !g_hearth.flag_sewer_key) append_str(line, &pos, sizeof(line), "None");
        pmenu_text_n(2u, 18u, PAL2, line, 36u);
        pos = 0;
        append_str(line, &pos, sizeof(line), "Fishing Lure: Tier ");
        append_int(line, &pos, sizeof(line), (s16)g_hearth.lure_tier);
        pmenu_text_n(2u, 19u, PAL2, line, 36u);
        pos = 0;
        append_str(line, &pos, sizeof(line), "Fish Caught: ");
        append_int(line, &pos, sizeof(line), (s16)g_hearth.fish_total_caught);
        pmenu_text_n(2u, 20u, PAL2, line, 36u);
    } else if (tab == PMENU_TAB_EQUIP) {
        u8 tr[3] = { g_hearth.eq_wand, g_hearth.eq_cloak, g_hearth.eq_charm };
        pmenu_draw_portrait(2u, 6u);
        pmenu_text(7u, 6u, PAL3, "Rowan's Outfit");
        pos = 0;
        append_str(line, &pos, sizeof(line), "Attack ");
        append_int(line, &pos, sizeof(line), g_hearth.party[0].atk);
        append_str(line, &pos, sizeof(line), "   Defense ");
        append_int(line, &pos, sizeof(line), g_hearth.party[0].def);
        pmenu_text_n(7u, 7u, PAL2, line, 31u);
        pos = 0;
        append_str(line, &pos, sizeof(line), "Max HP ");
        append_int(line, &pos, sizeof(line), g_hearth.party[0].max_hp);
        append_str(line, &pos, sizeof(line), "   Max MP ");
        append_int(line, &pos, sizeof(line), g_hearth.party[0].max_mp);
        pmenu_text_n(7u, 8u, PAL2, line, 31u);
        pmenu_text(7u, 9u, PAL2, "Rowan wears all gear");
        for (u8 i = 0u; i < 3u; i++) {
            const HearthEquipInfo *eq = &HEARTH_EQUIP_TABLE[i * 4u + (tr[i] < 4u ? tr[i] : 0u)];
            pmenu_draw_icon(2u, (u16)(11u + i * 3u), (u8)(8u + i));
            pos = 0;
            append_str(line, &pos, sizeof(line), (cur == i) ? ">" : " ");
            append_str(line, &pos, sizeof(line), SL[i]);
            append_str(line, &pos, sizeof(line), eq->name);
            pmenu_text_n(5u, (u16)(11u + i * 3u), (cur == i) ? PAL3 : PAL2, line, 33u);
            pmenu_text_n(6u, (u16)(12u + i * 3u), PAL2, eq->desc, 32u);
        }
    } else if (tab == PMENU_TAB_SPELLS) {
        pos = 0;
        append_str(line, &pos, sizeof(line), "Rowan MP ");
        append_int(line, &pos, sizeof(line), g_hearth.party[0].mp);
        append_str(line, &pos, sizeof(line), "/");
        append_int(line, &pos, sizeof(line), g_hearth.party[0].max_mp);
        append_str(line, &pos, sizeof(line), "   Press A to Cast");
        pmenu_text_n(2u, 6u, PAL3, line, 36u);
        for (u8 i = 0u; i < (u8)HEARTH_SPELL_COUNT; i++) {
            u8 unl = (u8)(((g_hearth.spells_unlocked_mask & (u16)(1u << i)) != 0u) ? 1u : 0u);
            pos = 0;
            append_str(line, &pos, sizeof(line), (cur == i) ? ">" : " ");
            if (unl) {
                append_str(line, &pos, sizeof(line), HEARTH_SPELL_TABLE[i].name);
                pad_line_to(line, &pos, sizeof(line), 24u);
                if (HEARTH_SPELL_TABLE[i].mp_cost > 0u) {
                    append_int(line, &pos, sizeof(line), (s16)HEARTH_SPELL_TABLE[i].mp_cost);
                    append_str(line, &pos, sizeof(line), " MP");
                } else {
                    append_str(line, &pos, sizeof(line), "Story");
                }
            } else {
                append_str(line, &pos, sizeof(line), "Unknown Spell");
            }
            pmenu_text_n(2u, (u16)(8u + i), (cur == i) ? PAL3 : PAL2, line, 36u);
        }
        if (cur < (u8)HEARTH_SPELL_COUNT && ((g_hearth.spells_unlocked_mask & (u16)(1u << cur)) != 0u)) {
            pmenu_text_n(2u, 17u, PAL3, HEARTH_SPELL_TABLE[cur].name, 36u);
            pmenu_wrap2(2u, 18u, PAL2, HEARTH_SPELL_TABLE[cur].desc, 36u);
        } else {
            pmenu_text(2u, 18u, PAL2, "Advance story to unlock this spell.");
        }
    } else if (tab == PMENU_TAB_LOCKET) {
        u8 total = 0u;
        for (u8 i = 0u; i < (u8)HEARTH_VIRTUE_COUNT; i++) {
            if ((g_hearth.heart_locket_mask & (u8)(1u << i)) != 0u) total++;
        }
        pmenu_draw_icon(35u, 6u, 11u);
        pos = 0;
        append_str(line, &pos, sizeof(line), "Heart Locket: ");
        append_int(line, &pos, sizeof(line), (s16)total);
        append_str(line, &pos, sizeof(line), "/8 Virtues Held");
        pmenu_text_n(2u, 6u, PAL3, line, 32u);
        pmenu_text(2u, 7u, PAL2, "Holds at most 1 piece per Virtue");
        for (u8 i = 0u; i < (u8)HEARTH_VIRTUE_COUNT; i++) {
            u8 held = (u8)(((g_hearth.heart_locket_mask & (u8)(1u << i)) != 0u) ? 1u : 0u);
            pos = 0;
            append_str(line, &pos, sizeof(line), (cur == i) ? ">" : " ");
            append_str(line, &pos, sizeof(line), HEARTH_VIRTUE_TABLE[i].name);
            pad_line_to(line, &pos, sizeof(line), 20u);
            append_str(line, &pos, sizeof(line), held ? "Held (1/1)" : "Empty");
            pmenu_text_n(2u, (u16)(9u + i), (cur == i || held) ? PAL3 : PAL2, line, 36u);
        }
        if (cur < (u8)HEARTH_VIRTUE_COUNT) {
            pmenu_wrap2(2u, 18u, PAL2, HEARTH_VIRTUE_TABLE[cur].desc, 36u);
        }
    } else if (tab == PMENU_TAB_BESTIARY) {
        u8 total = 0u;
        for (u8 i = 0u; i < (u8)HEARTH_BESTIARY_COUNT; i++) {
            if ((g_hearth.bestiary_caught_mask & (u16)(1u << i)) != 0u) total++;
        }
        pos = 0;
        append_str(line, &pos, sizeof(line), "Discovered: ");
        append_int(line, &pos, sizeof(line), (s16)total);
        append_str(line, &pos, sizeof(line), "/16 Familiars");
        pmenu_text_n(2u, 6u, PAL3, line, 36u);
        u8 start = (cur >= 5u) ? (u8)(cur - 4u) : 0u;
        if (start > 10u) start = 10u;
        for (u8 r = 0u; r < 6u; r++) {
            u8 idx = (u8)(start + r);
            u8 unl = (u8)(((g_hearth.bestiary_caught_mask & (u16)(1u << idx)) != 0u) ? 1u : 0u);
            pos = 0;
            append_str(line, &pos, sizeof(line), (cur == idx) ? ">" : " ");
            append_int(line, &pos, sizeof(line), (s16)(idx + 1u));
            append_str(line, &pos, sizeof(line), ". ");
            if (unl) {
                append_str(line, &pos, sizeof(line), HEARTH_BESTIARY_TABLE[idx].name);
                pad_line_to(line, &pos, sizeof(line), 20u);
                append_str(line, &pos, sizeof(line), HEARTH_BESTIARY_TABLE[idx].habitat);
            } else {
                append_str(line, &pos, sizeof(line), "Undiscovered Familiar");
            }
            pmenu_text_n(2u, (u16)(8u + r), (cur == idx) ? PAL3 : PAL2, line, 36u);
        }
        if (cur < (u8)HEARTH_BESTIARY_COUNT && ((g_hearth.bestiary_caught_mask & (u16)(1u << cur)) != 0u)) {
            pmenu_draw_portrait(2u, 16u);
            pos = 0;
            append_str(line, &pos, sizeof(line), HEARTH_BESTIARY_TABLE[cur].name);
            pmenu_text_n(7u, 16u, PAL3, line, 31u);
            pos = 0;
            append_str(line, &pos, sizeof(line), "Habitat: ");
            append_str(line, &pos, sizeof(line), HEARTH_BESTIARY_TABLE[cur].habitat);
            pmenu_text_n(7u, 17u, PAL2, line, 31u);
            pos = 0;
            append_str(line, &pos, sizeof(line), "HP ");
            append_int(line, &pos, sizeof(line), (s16)HEARTH_BESTIARY_TABLE[cur].base_hp);
            append_str(line, &pos, sizeof(line), "  Atk ");
            append_int(line, &pos, sizeof(line), (s16)HEARTH_BESTIARY_TABLE[cur].base_atk);
            append_str(line, &pos, sizeof(line), "  Def ");
            append_int(line, &pos, sizeof(line), (s16)HEARTH_BESTIARY_TABLE[cur].base_def);
            pmenu_text_n(7u, 19u, PAL2, line, 31u);
        } else {
            pmenu_text(2u, 16u, PAL2, "Serenade this familiar to record it.");
        }
    } else if (tab == PMENU_TAB_QUESTS) {
        pmenu_text(2u, 6u, PAL3, "Story Objective");
        pmenu_wrap2(2u, 7u, PAL2, hearth_get_objective_text(&g_hearth), 36u);
        for (u8 i = 0u; i < (u8)HEARTH_QUEST_COUNT; i++) {
            u8 qs = (g_hearth.side_quests[i] < 4u) ? g_hearth.side_quests[i] : 0u;
            pos = 0;
            append_str(line, &pos, sizeof(line), (cur == i) ? ">" : " ");
            append_str(line, &pos, sizeof(line), HEARTH_QUEST_TABLE[i].name);
            pad_line_to(line, &pos, sizeof(line), 28u);
            append_str(line, &pos, sizeof(line), QB[qs]);
            pmenu_text_n(2u, (u16)(10u + i), (cur == i) ? PAL3 : PAL2, line, 36u);
        }
        if (cur < (u8)HEARTH_QUEST_COUNT) {
            pmenu_text_n(2u, 17u, PAL3, HEARTH_QUEST_TABLE[cur].giver, 36u);
            pmenu_wrap2(2u, 18u, PAL2, HEARTH_QUEST_TABLE[cur].hint, 36u);
        }
    } else {
        u8 can_sv = hearth_can_save_menu_here(&g_hearth) ? 1u : 0u;
        for (u8 i = 0u; i < 6u; i++) {
            pos = 0;
            append_str(line, &pos, sizeof(line), (cur == i) ? ">" : " ");
            if (i == 0u) {
                append_str(line, &pos, sizeof(line),
                           can_sv ? "Save Journey (Ready)"
                                  : (g_hearth.designer_sandbox ? "Save Journey (Story Mode Only)"
                                                               : "Save Journey (World Map Only)"));
            } else if (i == 1u) append_str(line, &pos, sizeof(line), "Load Journey (3 Slots)");
            else if (i == 2u)   append_str(line, &pos, sizeof(line), g_hearth.auto_dash ? "Auto-Run: On" : "Auto-Run: Off");
            else if (i == 3u)   append_str(line, &pos, sizeof(line), g_hearth.opt_relaxed_timing ? "Battle Timing: Relaxed" : "Battle Timing: Standard");
            else if (i == 4u)   append_str(line, &pos, sizeof(line), g_hearth.opt_fast_text ? "Text Speed: Fast" : "Text Speed: Normal");
            else                append_str(line, &pos, sizeof(line), "Return to Title");
            pmenu_text_n(2u, (u16)(7u + i * 2u), (cur == i) ? PAL3 : PAL2, line, 36u);
        }
    }

    /* Lunar Companion Bar (cols 1..3 hold live animated hopping Pip SAT sprite!) */
    if (mn->msg_timer > 0u && mn->msg[0] != '\0') {
        pmenu_text_n(5u, 24u, PAL3, mn->msg, 33u);
    } else {
        pmenu_text_n(5u, 24u, PAL2, PIP_QUIPS[tab], 33u);
    }
    pmenu_text(5u, 25u, PAL3, "L/R:Tab U/D:Pick A:Act C/B:Exit");
    g_last_pmenu_sig = compute_genesis_pmenu_sig();

    /* Atomically upload staged BG_A + portrait tiles + VBlank-latched PAL1 portrait palette */
    if (g_vdp_bulk_depth > 0u) {
        VDP_setTileMapData(GEN_VDP_BGA_ADDR, g_ui_stage, 0u, 27u * 64u, 2u, CPU);
        if (want_pid >= 1u && want_pid <= ROM_PORTRAIT_COUNT && want_pid != g_last_portrait_id) {
            g_last_portrait_id = want_pid;
            g_gen_title_glyphs_baked = 0u;
            VDP_loadTileData(GEN_PORTRAIT_TILES[want_pid - 1u], VRAM_PORTRAIT_BASE, ROM_PORTRAIT_TILES, CPU);
        }
        VDP_setAutoInc(2);
    } else {
        VDP_setTileMapData(GEN_VDP_BGA_ADDR, g_ui_stage, 0u, 27u * 64u, 2u, DMA_QUEUE);
        if (want_pid >= 1u && want_pid <= ROM_PORTRAIT_COUNT && want_pid != g_last_portrait_id) {
            g_last_portrait_id = want_pid;
            g_gen_title_glyphs_baked = 0u;
            gen_queue_rom_tiles_dma((const u32 *)GEN_PORTRAIT_TILES[want_pid - 1u], VRAM_PORTRAIT_BASE, ROM_PORTRAIT_TILES);
        }
        gen_stage_portrait_hint((want_pid != 0u) ? 2u : 0u, want_pid);
    }
}

static void draw_genesis_atlas_footer(void) {
    static const char *VEH_LBL[6] = { "Foot", "Raft", "Ship", "Balloon", "Airship", "Starship" };
    char line[40];
    u16 pos;

    VDP_fillTileMapRect(WINDOW, TILE_ATTR_FULL(PAL2, 1, 0, 0, VRAM_UI_BASE + GUI_FILL), 2, 21, 36, 5);
#if HEARTH_DESIGNER_MODE
    if (g_hearth.designer_sandbox) {
        pos = 0;
        append_str(line, &pos, sizeof(line), "< ");
        append_str(line, &pos, sizeof(line), HEARTH_REGION_NAMES[g_hearth.atlas_cursor % REGION_COUNT]);
        append_str(line, &pos, sizeof(line), " >  ");
        append_str(line, &pos, sizeof(line), VEH_LBL[g_hearth.active_vehicle < 6u ? g_hearth.active_vehicle : 0u]);
        win_text_n(3, 21, PAL3, line, 34u);
        win_text(3, 23, PAL2, "L/R:Region  A:Warp  U/D:Vessel");
        win_text(3, 25, PAL3, "Start / B : Close Atlas");
    } else
#endif
    {
        pos = 0;
        append_str(line, &pos, sizeof(line), HEARTH_REGION_NAMES[g_hearth.world_region_id % REGION_COUNT]);
        append_str(line, &pos, sizeof(line), " - ");
        append_str(line, &pos, sizeof(line), VEH_LBL[g_hearth.active_vehicle < 6u ? g_hearth.active_vehicle : 0u]);
        win_text_n(3, 21, PAL3, line, 34u);
        win_text(3, 23, PAL2, g_hearth.is_world_map ? "A/C:Save Game   Gold:Town/Port" : "Gold:Port/Town  Cyan:Landmark");
        win_text(3, 25, PAL3, "Start / B : Close Atlas");
    }
    g_last_atlas_sig = (u16)(((u16)g_hearth.atlas_cursor << 8) | g_hearth.active_vehicle);
}

static void upload_atlas_pal0_to_cram(TransferMethod tm) {
    static u16 cram[16];
    for (u16 c = 0; c < 16u; c++) {
        cram[c] = hearth_rgb_to_genesis_bgr333(ATLAS_PAL_RGB[c]);
    }
    gen_set_cram_target(0, cram, 16, tm);
    g_last_pal_id = 255u;    /* Force zone terrain PAL0 restore immediately when Atlas closes */
    g_prev_cram_valid = 0u;  /* Invalidate CRAM shadow cache so upload_zone_pal0_to_cram NEVER skips PAL0! */
}

static void draw_genesis_atlas_window(void) {
    u16 tile_idx = 0u;
    u8 is_alder = hearth_zone_is_alderbrook(g_hearth.zone_id) ? 1u : 0u;
    const u8 *amap = is_alder ? GEN_ALDER_ATLAS_MAP : GEN_ATLAS_MAP;
    /* Callers invoke inside gen_vdp_begin_bulk()/gen_vdp_end_bulk() with Atlas tiles already in VRAM! */

    VDP_setWindowHPos(FALSE, 0);
    VDP_setWindowFullScreen();
    /* Fill full 40x28 WINDOW plane with opaque dark slate so BG_A/BG_B never bleed on screen edges! */
    VDP_fillTileMapRect(WINDOW, TILE_ATTR_FULL(PAL2, 1, 0, 0, VRAM_UI_BASE + GUI_FILL), 0, 0, 40, 28);
    win_fill_box(1, 0, 38, 27);

    upload_atlas_pal0_to_cram(CPU);
    win_text(is_alder ? 8 : 10, 1, PAL3,
             is_alder ? "Alderbrook Valley Atlas" : "Evertale World Atlas");

    u16 abase = is_alder ? VRAM_ALDER_ATLAS_BASE : VRAM_ATLAS_BASE;
    /* Stamp deduplicated 24x16 (192x128 px) 4bpp Pixel-Art Atlas centered at cols 8..31, rows 3..18 */
    for (u16 ry = 0u; ry < GEN_ATLAS_TH; ry++) {
        for (u16 rx = 0u; rx < GEN_ATLAS_TW; rx++) {
            VDP_setTileMapXY(WINDOW,
                TILE_ATTR_FULL(PAL0, 1, 0, 0, (u16)(abase + amap[tile_idx])),
                (u16)(8u + rx), (u16)(3u + ry));
            tile_idx++;
        }
    }

    if (is_alder) {
        char line[40];
        u16 pos = 0;
        VDP_fillTileMapRect(WINDOW, TILE_ATTR_FULL(PAL2, 1, 0, 0, VRAM_UI_BASE + GUI_FILL), 2, 21, 36, 5);
        append_str(line, &pos, sizeof(line), g_hearth.ppu.zone_name ? g_hearth.ppu.zone_name : "Alderbrook");
        append_str(line, &pos, sizeof(line), " - Foot");
        win_text_n(3, 21, PAL3, line, 34u);
        win_text(3, 23, PAL2, "Gold:Town/Place  Cyan:Landmark");
        win_text(3, 25, PAL3, "Start / B : Close Atlas");
        g_last_atlas_sig = (u16)(((u16)g_hearth.atlas_cursor << 8) | g_hearth.active_vehicle);
        return;
    }

    draw_genesis_atlas_footer();
}

static u16 g_last_dlg_sig = 0xFFFFu;
static const char *g_last_dlg_ptr = NULL;

static void win_stage_fill_box(u16 y_base, u16 x, u16 y, u16 w, u16 h) {
    u16 fill_a  = TILE_ATTR_FULL(PAL2, 1, 0, 0, VRAM_UI_BASE + GUI_FILL);
    u16 top_a   = TILE_ATTR_FULL(PAL2, 1, 0, 0, VRAM_UI_BASE + GUI_TOP);
    u16 bot_a   = TILE_ATTR_FULL(PAL2, 1, 0, 0, VRAM_UI_BASE + GUI_BOT);
    u16 left_a  = TILE_ATTR_FULL(PAL2, 1, 0, 0, VRAM_UI_BASE + GUI_LEFT);
    u16 right_a = TILE_ATTR_FULL(PAL2, 1, 0, 0, VRAM_UI_BASE + GUI_RIGHT);
    for (u16 ry = 0u; ry < h; ry++) {
        u16 *dst = &g_ui_stage[((u16)(y + ry - y_base) << 6) + x];
        for (u16 rx = 0u; rx < w; rx++) {
            dst[rx] = fill_a;
        }
    }
    if (w < 2u || h < 2u) return;
    {
        u16 *top_row = &g_ui_stage[((u16)(y - y_base) << 6) + x];
        u16 *bot_row = &g_ui_stage[((u16)(y + h - 1u - y_base) << 6) + x];
        for (u16 rx = 1u; rx < (u16)(w - 1u); rx++) {
            top_row[rx] = top_a;
            bot_row[rx] = bot_a;
        }
        top_row[0] = TILE_ATTR_FULL(PAL2, 1, 0, 0, VRAM_UI_BASE + GUI_TL);
        top_row[(u16)(w - 1u)] = TILE_ATTR_FULL(PAL2, 1, 0, 0, VRAM_UI_BASE + GUI_TR);
        bot_row[0] = TILE_ATTR_FULL(PAL2, 1, 0, 0, VRAM_UI_BASE + GUI_BL);
        bot_row[(u16)(w - 1u)] = TILE_ATTR_FULL(PAL2, 1, 0, 0, VRAM_UI_BASE + GUI_BR);
        for (u16 ry = 1u; ry < (u16)(h - 1u); ry++) {
            u16 *row = &g_ui_stage[((u16)(y + ry - y_base) << 6) + x];
            row[0] = left_a;
            row[(u16)(w - 1u)] = right_a;
        }
    }
}

static void win_stage_text_n(u16 y_base, u16 x, u16 y, u16 pal, const char *s, u16 max_chars) {
    u16 *dst;
    if (!s || y < y_base) return;
    dst = &g_ui_stage[((u16)(y - y_base) << 6) + x];
    for (u16 i = 0u; i < max_chars && s[i] != '\0' && (x + i) < 40u; i++) {
        u8 c = (u8)s[i];
        u16 tid;
        if (c < 32u || c > 126u) c = 32u;
        if (c < 96u) tid = (u16)(VRAM_FONT_BASE + (u16)(c - 32u));
        else if (c < 116u) tid = (u16)(VRAM_FONT_EXT_A + (u16)(c - 96u));
        else tid = (u16)(VRAM_FONT_EXT_B + (u16)(c - 116u));
        dst[i] = TILE_ATTR_FULL(pal, 1, 0, 0, tid);
    }
}

static void win_stage_text(u16 y_base, u16 x, u16 y, u16 pal, const char *s) {
    win_stage_text_n(y_base, x, y, pal, s, 40u);
}

static void draw_genesis_top_hud_staged(const HearthPpuPacket *ppu) {
    char line[40];
    u16 pos = 0u;
    const HearthPartyMember *m = &g_hearth.party[g_hearth.active_slot];
    u16 fill_a = TILE_ATTR_FULL(PAL2, 1, 0, 0, VRAM_UI_BASE + GUI_FILL);
    u16 bot_a  = TILE_ATTR_FULL(PAL2, 1, 0, 0, VRAM_UI_BASE + GUI_BOT);
    hearth_memset(g_ui_stage, 0, 3u * 64u * sizeof(u16));
    for (u16 rx = 0u; rx < 40u; rx++) {
        g_ui_stage[rx] = fill_a;
        g_ui_stage[64u + rx] = fill_a;
        g_ui_stage[128u + rx] = bot_a;
    }
    append_str(line, &pos, sizeof(line), "HP:");
    append_int(line, &pos, sizeof(line), m->hp);
    append_str(line, &pos, sizeof(line), " MP:");
    append_int(line, &pos, sizeof(line), m->mp);
    append_str(line, &pos, sizeof(line), " ");
    append_int(line, &pos, sizeof(line), (s16)g_hearth.guilders);
    append_str(line, &pos, sizeof(line), "G");
    if (ppu->interact_active && ppu->interact_label) {
        append_str(line, &pos, sizeof(line), " [A]");
        append_str(line, &pos, sizeof(line), ppu->interact_label);
    } else if (ppu->zone_name) {
        append_str(line, &pos, sizeof(line), " ");
        append_str(line, &pos, sizeof(line), ppu->zone_name);
    }
    while (pos < 38u) line[pos++] = ' ';
    line[pos] = '\0';
    for (u16 k = 0u; k <= 38u; k++) g_last_hud_line[k] = line[k];
    win_stage_text_n(0u, 1u, 1u, PAL2, line, 38u);
    VDP_setTileMapData(GEN_VDP_WINDOW_ADDR, g_ui_stage, 0u, 3u * 64u, 2u, DMA_QUEUE);
}

static void draw_genesis_dialogue_staged(u8 force_now) {
    const HearthDialogue *d = &g_hearth.dialogue;
    bool show_choices = (d->finished && d->next_text == NULL && d->choice_count > 0);
    u8 pid = d->portrait_id;
    bool has_port = (pid >= 1u && pid <= ROM_PORTRAIT_COUNT);
    /* When initiating dialogue live from Explore (H-INT transitioning 0 -> active), run a
     * 1-frame warm-up (mode 3u): DMA portrait tiles invisibly & fire one invisible HBlank
     * CRAM pulse at scanline 159 so hardware H-INT and emulator mid-frame CRAM pipelines
     * lock cleanly into per-scanline mode before revealing the PAL0 portrait on frame 1! */
    u8 port_warmup = (u8)((has_port && g_vdp_bulk_depth == 0u &&
                           g_port_hint_active != 1u && g_port_hint_active != 3u) ? 1u : 0u);
    u8 port_reveal = (u8)((has_port && g_vdp_bulk_depth == 0u &&
                           g_port_hint_active == 3u) ? 1u : 0u);
    u16 tx0 = has_port ? 7u : 2u;
    u16 max_cols = has_port ? 31u : 36u;
    u16 dsig = (u16)((d->visible_chars << 4) ^ ((u16)d->selected_choice << 8) ^
                     d->full_len ^ ((u16)pid << 10) ^
                     (d->finished ? 0x4000u : 0u) ^
                     ((d->next_text != NULL) ? 0x2000u : 0u) ^
                     ((u16)d->choice_count << 2) ^
                     (port_warmup ? 0x8000u : 0u));
    u8 urgent = (u8)((force_now || port_warmup || port_reveal ||
                      d->full_text != g_last_dlg_ptr ||
                      (has_port && pid != g_last_portrait_id) ||
                      d->finished || g_last_dlg_sig == 0xFFFFu) ? 1u : 0u);
    if (!force_now && !port_reveal && dsig == g_last_dlg_sig && d->full_text == g_last_dlg_ptr) {
        return;
    }
    if (!urgent && (g_hud_tick & 3u) != 0u) {
        g_hud_tick++;
        return;
    }
    g_hud_tick++;
    g_last_dlg_sig = dsig;
    g_last_dlg_ptr = d->full_text;

    /* Build complete 8-row WINDOW dialogue box (rows 20..27) in WRAM -> 0 mid-frame VDP flicker! */
    hearth_memset(g_ui_stage, 0, 8u * 64u * sizeof(u16));
    win_stage_fill_box(20u, 0u, 20u, 40u, 8u);
    if (has_port && !port_warmup) {
        for (u16 py = 0u; py < 4u; py++) {
            u16 *dst = &g_ui_stage[((u16)(2u + py) << 6) + 2u];
            for (u16 px = 0u; px < 4u; px++) {
                u16 pt = (u16)(VRAM_PORTRAIT_BASE + (py << 2) + px);
                dst[px] = TILE_ATTR_FULL(PAL0, 1, 0, 0, pt);
            }
        }
    }
    win_stage_text(20u, tx0, 21u, PAL3, d->speaker ? d->speaker : "...");
    if (d->full_text) {
        u16 vis = d->visible_chars;
        u16 start = 0u;
        u16 max_row = show_choices ? 23u : 25u;
        for (u16 row = 22u; row <= max_row && start < vis; row++) {
            while (start < vis && d->full_text[start] == ' ') start++;
            if (start >= vis) break;
            u16 take = 0u;
            u16 last_sp = 0u;
            while ((u16)(start + take) < vis && take < max_cols && d->full_text[start + take] != '\0') {
                if (d->full_text[start + take] == ' ') last_sp = take;
                take++;
            }
            if (take == max_cols && (u16)(start + take) < vis &&
                d->full_text[start + take] != ' ' && d->full_text[start + take] != '\0' && last_sp > 0u) {
                take = last_sp;
            }
            win_stage_text_n(20u, tx0, row, PAL2, d->full_text + start, take);
            start = (u16)(start + take);
        }
    }
    if (show_choices) {
        for (u8 c = 0u; c < d->choice_count && c < 3u; c++) {
            win_stage_text(20u, tx0, (u16)(24u + c), (c == d->selected_choice) ? PAL3 : PAL2,
                (c == d->selected_choice) ? ">" : " ");
            win_stage_text(20u, (u16)(tx0 + 2u), (u16)(24u + c), (c == d->selected_choice) ? PAL3 : PAL2, d->choices[c].label);
        }
    } else if (d->finished) {
        win_stage_text(20u, 28u, 26u, PAL3, (d->next_text != NULL) ? "[A] More" : "[A] Next");
    }

    /* Atomically upload dialogue WINDOW rows 20..27 + portrait tiles + VBlank-latched H-INT PAL0 split */
    if (g_vdp_bulk_depth > 0u) {
        VDP_setTileMapData(GEN_VDP_WINDOW_ADDR, g_ui_stage, 20u * 64u, 8u * 64u, 2u, CPU);
        if (has_port && pid != g_last_portrait_id) {
            g_last_portrait_id = pid;
            g_gen_title_glyphs_baked = 0u;
            VDP_loadTileData(GEN_PORTRAIT_TILES[pid - 1u], VRAM_PORTRAIT_BASE, ROM_PORTRAIT_TILES, CPU);
        }
        VDP_setAutoInc(2);
    } else {
        VDP_setTileMapData(GEN_VDP_WINDOW_ADDR, g_ui_stage, 20u * 64u, 8u * 64u, 2u, DMA_QUEUE);
        if (has_port && pid != g_last_portrait_id) {
            g_last_portrait_id = pid;
            g_gen_title_glyphs_baked = 0u;
            gen_queue_rom_tiles_dma((const u32 *)GEN_PORTRAIT_TILES[pid - 1u], VRAM_PORTRAIT_BASE, ROM_PORTRAIT_TILES);
        }
    }
    gen_stage_portrait_hint(has_port ? (port_warmup ? 3u : 1u) : 0u, has_port ? pid : 0u);
}

static void update_window_ui(const HearthPpuPacket *ppu) {
    u8 want_layout = 0;
    if (g_hearth.atlas_open) want_layout = 7;
    else if (g_hearth.mode == MODE_INTRO && g_hearth.intro.scene == (u8)CG_PORTAL_VORTEX) want_layout = 8;
    else if (g_hearth.mode == MODE_INTRO) want_layout = 4;
    else if (g_hearth.mode == MODE_TITLE) want_layout = 1;
    else if (g_hearth.mode == MODE_SAVE_MENU) want_layout = 9;
    else if (g_hearth.mode == MODE_CREDITS) want_layout = 10;
    else if (g_hearth.mode == MODE_PAUSE_MENU) want_layout = 11;
    else if (g_hearth.mode == MODE_SHOP) want_layout = 5;
    else if (g_hearth.mode == MODE_FISHING) want_layout = 6;
    else if (g_hearth.mode == MODE_BATTLE || g_hearth.mode == MODE_BATTLE_VICTORY || g_hearth.mode == MODE_BATTLE_DEFEAT) want_layout = 3;
    else if (g_hearth.dialogue.active) want_layout = 2;
    else want_layout = 0;

    if (want_layout != g_win_layout) {
        u8 prev_layout = g_win_layout;
        u8 masked = (g_vdp_bulk_depth == 0u) ? 1u : 0u;
        /* Live explore <-> dialogue transitions: swap WINDOW + portrait tiles + H-INT atomically
         * at the next VBlank via WRAM staging + DMA_QUEUE -> zero mid-frame clear or flash! */
        if (g_vdp_bulk_depth == 0u && prev_layout == 0u && want_layout == 2u) {
            g_win_layout = 2u;
            g_last_dlg_sig = 0xFFFFu;
            g_last_dlg_ptr = NULL;
            g_hud_tick = 0u;
            g_win_vpos_pend = 2u;
            draw_genesis_dialogue_staged(1u);
            return;
        }
        if (g_vdp_bulk_depth == 0u && prev_layout == 2u && want_layout == 0u) {
            g_win_layout = 0u;
            g_last_dlg_sig = 0xFFFFu;
            g_last_dlg_ptr = NULL;
            g_last_hud_line[0] = '\0';
            g_hud_tick = 0u;
            g_win_vpos_pend = 1u;
            draw_genesis_top_hud_staged(ppu);
            gen_stage_portrait_hint(0u, 0u);
            return;
        }
        g_win_vpos_pend = 0u;
        if (g_port_hint_active || g_port_pend_dirty) {
            g_port_pend_dirty = 0u;
            gen_set_portrait_hint(0u, 0u);
        }
        g_win_layout = want_layout;
        g_last_title_sig = 0xFFFFu;
        g_last_save_sig = 0xFFFFu;
        g_last_credits_sig = 0xFFFFu;
        g_last_pmenu_sig = 0xFFFFu;
        g_last_atlas_sig = 0xFFFFu;
        g_last_dlg_sig = 0xFFFFu;
        g_last_dlg_ptr = NULL;
        g_last_hud_line[0] = '\0';
        if (want_layout == 7) {
            gen_vdp_begin_bulk();
            draw_genesis_atlas_window();
            gen_vdp_end_bulk();
            return;
        }
        if (want_layout == 11) {
            /* Entering Grandia x Lunar Pause Menu:
             *   - BG_B (prio 0): Seamless 64x64 hardware-scrolling diagonal PROJECT HEARTH watermark
             *   - BG_A (prio 1): Fixed brass frames, transparent icons, shadowed font & 32x32 PAL1 portrait */
            gen_vdp_begin_bulk();
            VDP_loadTileData(MENU_ART_GEN_TILES, VRAM_MENU_BASE, MENU_ART_TILE_COUNT, CPU);
            VDP_loadTileData(MENU_WM_GEN_TILES, VRAM_MENU_WM_BASE, MENU_WM_TILE_COUNT, CPU);
            bake_genesis_menu_font();
            g_atlas_baked = 0u;
            g_alder_atlas_baked = 0u;
            g_vista_vram_dirty = 1u;
            upload_genesis_menu_pals(1u);
            VDP_setBackgroundColor(2); /* PAL0[2]: Rich Sage-Moss base backdrop */
            VDP_setWindowHPos(FALSE, 0);
            VDP_setWindowVPos(FALSE, 0);
            gen_clear_plane(WINDOW);
            gen_clear_plane(BG_A);
            draw_genesis_pause_watermark_bgb();
            draw_genesis_pause_menu();
            if (g_gen_pmenu_port_pid >= 1u && g_gen_pmenu_port_pid <= ROM_PORTRAIT_COUNT) {
                /* Pre-prime PAL1 while display is still OFF so frame 0 has exact portrait colors */
                u8 bright = gen_fade_to_bright8(g_fade_level);
                const uint16_t *psrc = GEN_PORTRAIT_PALS[g_gen_pmenu_port_pid - 1u];
                for (u16 i = 0u; i < 16u; i++) {
                    g_port_pal_out[i] = gen_scale_bgr333(psrc[i], bright);
                }
                PAL_setColors(17, &g_port_pal_out[1], 15, CPU);
            }
            VDP_setHorizontalScroll(BG_A, 0);
            VDP_setVerticalScroll(BG_A, 0);
            VDP_setHorizontalScroll(BG_B, 0);
            VDP_setVerticalScroll(BG_B, 0);
            VDP_setAutoInc(2);
            gen_vdp_end_bulk();
            if (g_gen_pmenu_port_pid != 0u) {
                gen_set_portrait_hint(2u, g_gen_pmenu_port_pid);
            }
            g_hud_tick = 0;
            return;
        }
        if (prev_layout == 7u || prev_layout == 11u) {
            /* Closing Atlas or Pause Menu: atomically restore zone PAL0 + normal UI PAL2/PAL3 + world planes! */
            u8 want_tpal3 = (g_hearth.mode == MODE_EXPLORE ||
                             g_hearth.mode == MODE_CUTSCENE || g_hearth.mode == MODE_SHOP ||
                             g_hearth.mode == MODE_PAUSE_MENU || g_hearth.mode == MODE_FISHING ||
                             (g_hearth.mode == MODE_SAVE_MENU && g_hearth.save_menu_return_mode != (u8)MODE_TITLE)) ? 1u : 0u;
            if (prev_layout == 11u && g_hearth.mode != MODE_TITLE && !g_hearth.is_world_map &&
                ppu->has_mountain_vista && (g_vista_vram_dirty || g_vista_has_castle != gen_want_vista_castle())) {
                bake_genesis_parallax_vista(gen_want_vista_castle());
            }
            gen_vdp_begin_bulk();
            if (prev_layout == 11u) {
                VDP_setBackgroundColor(33);
                upload_genesis_menu_pals(0u);
            }
            if (g_hearth.mode != MODE_TITLE) {
                upload_zone_pal0_to_cram(ppu->terrain_pal_id, want_tpal3, ppu->tod_phase,
                                         ppu->has_outdoor_tod ? 1u : 0u, CPU);
                if (prev_layout == 11u) {
                    gen_clear_plane(BG_A);
                    gen_clear_plane(BG_B);
                    draw_full_world_viewport(ppu->cam_x, ppu->cam_y);
                    VDP_setHorizontalScroll(BG_A, (s16)(-(ppu->cam_x - ppu->shake_x)));
                    VDP_setVerticalScroll(BG_A,   (s16)( (ppu->cam_y - ppu->shake_y)));
                    if (!g_hearth.is_world_map && ppu->has_mountain_vista) {
                        VDP_setHorizontalScroll(BG_B, (s16)(-((ppu->cam_x >> 2) - ppu->shake_x)));
                        VDP_setVerticalScroll(BG_B,   (s16)( ((ppu->cam_y >> 3) - ppu->shake_y)));
                    } else {
                        VDP_setHorizontalScroll(BG_B, (s16)(-(ppu->cam_x - ppu->shake_x)));
                        VDP_setVerticalScroll(BG_B,   (s16)( (ppu->cam_y - ppu->shake_y)));
                    }
                }
            }
        } else if (masked) {
            VDP_waitDMACompletion();
        }
        if (want_layout != 1u && g_title_hint_active) {
            gen_set_title_curtain_hint(0u);
        }
        if (prev_layout == 1u) {
            gen_clear_plane(BG_B);
            g_gen_title_menu_drawn = 0u;
            g_gen_title_ps_drawn = 0u;
            if (want_layout != 9u && want_layout != 10u) {
                upload_genesis_menu_pals(0u);
            }
        }
        gen_clear_plane(WINDOW);
        VDP_setWindowHPos(FALSE, 0);
        if (want_layout == 1) {
            /* Disable bottom WINDOW completely; floating Press Start & Grandia menu draw cleanly on BG_B! */
            VDP_setWindowVPos(FALSE, 0);
            g_gen_title_phase = 255u;
            g_gen_title_menu_drawn = 0u;
            g_gen_title_ps_drawn = 0u;
            draw_genesis_title_cursor();
        } else if (want_layout == 9) {
            if (g_hearth.save_menu_return_mode == (u8)MODE_TITLE) {
                upload_genesis_title_pal2(1u);
            }
            VDP_setWindowOnBottom(8);
            win_fill_box(0, 20, 40, 8);
            draw_genesis_save_menu();
        } else if (want_layout == 10) {
            upload_genesis_title_pal2(1u);
            VDP_setWindowOnBottom(8);
            win_fill_box(0, 20, 40, 8);
            draw_genesis_credits();
        } else if (want_layout == 8) {
            VDP_setWindowVPos(FALSE, 0);
        } else if (want_layout == 0) {
            /* 3-row (24px) top HUD: Row 0 = 8px NTSC/CRT overscan buffer, Row 1 = text, Row 2 = gold trim */
            VDP_setWindowOnTop(3);
            VDP_fillTileMapRect(WINDOW, TILE_ATTR_FULL(PAL2, 1, 0, 0, VRAM_UI_BASE + GUI_FILL), 0, 0, 40, 2);
            VDP_fillTileMapRect(WINDOW, TILE_ATTR_FULL(PAL2, 1, 0, 0, VRAM_UI_BASE + GUI_BOT),  0, 2, 40, 1);
        } else {
            VDP_setWindowOnBottom(8);
            win_fill_box(0, 20, 40, 8);
        }
        VDP_setAutoInc(2);
        if (prev_layout == 7u || prev_layout == 11u) {
            gen_vdp_end_bulk();
        }
        g_hud_tick = 0;
    }

    if (want_layout == 8) return;
    if (want_layout == 7) {
        if (hearth_zone_is_alderbrook(g_hearth.zone_id)) return;
        u16 asig = (u16)(((u16)g_hearth.atlas_cursor << 8) | g_hearth.active_vehicle);
        if (asig != g_last_atlas_sig) {
            draw_genesis_atlas_footer();
        }
        return;
    }
    if (want_layout == 1) {
        u16 tsig = (u16)(((u16)g_hearth.title_phase << 8) |
                         ((u16)g_hearth.title_cursor << 4) |
                         ((g_gen_title_curtain_px == 0u) ? 4u : 0u) |
                         ((g_gen_title_curtain_px >= 24u) ? 2u : 0u) |
                         ((g_hearth.title_phase == (u8)TITLE_PHASE_PRESS_START) ? ((g_hearth.frame_count >> 4) & 1u) : 0u));
        if (tsig != g_last_title_sig) {
            draw_genesis_title_cursor();
        }
        return;
    }
    if (want_layout == 9) {
        u16 ssig = (u16)(((u16)g_hearth.save_menu_cursor << 8) ^
                         ((u16)(g_hearth.save_menu_is_load ? 1u : 0u) << 10) ^
                         ((u16)g_hearth.save_menu_msg_kind << 12) ^
                         ((g_hearth.save_menu_msg_frames > 0u) ? 0x4000u : 0u) ^
                         g_hearth.save_slots[0].guilders ^
                         (u16)(g_hearth.save_slots[1].guilders << 1) ^
                         (u16)(g_hearth.save_slots[2].guilders << 2));
        if (ssig != g_last_save_sig) {
            draw_genesis_save_menu();
        }
        return;
    }
    if (want_layout == 10) {
        u16 csig = (u16)((g_hearth.credits_scroll >> 5) % 18u);
        if (csig != g_last_credits_sig) {
            draw_genesis_credits();
        }
        return;
    }
    if (want_layout == 11) {
        u16 psig = compute_genesis_pmenu_sig();
        if (psig != g_last_pmenu_sig) {
            draw_genesis_pause_menu();
        }
        return;
    }
    if (want_layout == 2) {
        draw_genesis_dialogue_staged(0u);
        return;
    }

    /* Throttle text redraws to ~15Hz (30Hz during active fishing reel for smooth emerald catch zone) */
    {
        u8 tmask = (want_layout == 6 && g_hearth.fishing.phase == FISH_PHASE_REELING) ? 1u : 3u;
        if ((g_hud_tick & tmask) != 0u) {
            g_hud_tick++;
            return;
        }
        g_hud_tick++;
    }

    if (want_layout == 4) {
        /* Illustrated Opening Cinema Narrative Box */
        const HearthIntroState *in = &g_hearth.intro;
        char buf[128];
        u16 total = 0u, vis, start = 0u;
        const char *s;
        const char *hdr = (in->speaker && in->speaker[0] != '\0')
                        ? in->speaker
                        : (in->title ? in->title : "Prologue");
        VDP_fillTileMapRect(WINDOW, TILE_ATTR_FULL(PAL2, 1, 0, 0, VRAM_UI_BASE + GUI_FILL), 1, 21, 38, 6);
        /* Keep Cinema narrative strictly on PAL2 so PAL0/PAL1/PAL3 dedicate 45 colors to the CG plate */
        win_text_n(2, 21, PAL2, hdr, 36u);
        if (in->line1) {
            s = in->line1;
            while (*s && total < 125u) buf[total++] = *s++;
        }
        if (in->line2 && total < 125u) {
            if (total > 0u) buf[total++] = ' ';
            s = in->line2;
            while (*s && total < 126u) buf[total++] = *s++;
        }
        buf[total] = '\0';
        vis = (in->chars > total) ? total : in->chars;
        for (u16 row = 22u; row <= 24u && start < vis; row++) {
            u16 end, cut;
            while (start < vis && buf[start] == ' ') start++;
            if (start >= vis) break;
            end = (u16)(start + 36u);
            if (end >= vis) {
                cut = vis;
            } else {
                cut = end;
                while (cut > start && buf[cut] != ' ') cut--;
                if (cut == start) cut = end;
            }
            win_text_n(2, row, PAL2, buf + start, (u16)(cut - start));
            start = cut;
        }
        win_text(2, 26, PAL2,
                 in->auto_play ? "A:Next   Y:Auto:On    Start:Skip  "
                               : "A:Next   Y:Auto:Off   Start:Skip  ");
    } else if (want_layout == 0) {
        char line[40];
        u16 pos = 0;
        const HearthPartyMember *m = &g_hearth.party[g_hearth.active_slot];
        append_str(line, &pos, sizeof(line), "HP:");
        append_int(line, &pos, sizeof(line), m->hp);
        append_str(line, &pos, sizeof(line), " MP:");
        append_int(line, &pos, sizeof(line), m->mp);
        append_str(line, &pos, sizeof(line), " ");
        append_int(line, &pos, sizeof(line), (s16)g_hearth.guilders);
        append_str(line, &pos, sizeof(line), "G");
        if (ppu->interact_active && ppu->interact_label) {
            append_str(line, &pos, sizeof(line), " [A]");
            append_str(line, &pos, sizeof(line), ppu->interact_label);
        } else if (ppu->zone_name) {
            append_str(line, &pos, sizeof(line), " ");
            append_str(line, &pos, sizeof(line), ppu->zone_name);
        }
        while (pos < 38u) line[pos++] = ' ';
        line[pos] = '\0';
        {
            u8 diff = 0u;
            for (u16 k = 0u; k <= 38u; k++) {
                if (line[k] != g_last_hud_line[k]) {
                    diff = 1u;
                    break;
                }
            }
            if (diff) {
                for (u16 k = 0u; k <= 38u; k++) g_last_hud_line[k] = line[k];
                win_text_n(1, 1, PAL2, line, 38u);
            }
        }
    } else if (want_layout == 3) {
        const HearthBattleState *b = &g_hearth.battle;
        u8 pcnt = g_hearth.party_count;
        if (pcnt == 0u) pcnt = 1u;
        if (pcnt > HEARTH_MAX_PARTY) pcnt = HEARTH_MAX_PARTY;
        u8 aslot = (b->active_slot < pcnt) ? b->active_slot : 0u;
        const HearthPartyMember *pm = &g_hearth.party[aslot];
        char line[40];
        u16 pos;

        VDP_fillTileMapRect(WINDOW, TILE_ATTR_FULL(PAL2, 1, 0, 0, VRAM_UI_BASE + GUI_FILL), 1, 21, 38, 6);
        if (g_hearth.mode == MODE_BATTLE_VICTORY) {
            pos = 0;
            if (b->leveled_up) {
                append_str(line, &pos, sizeof(line), "VICTORY! LEVEL UP -> Hero Lv.");
                append_int(line, &pos, sizeof(line), (s16)b->new_level);
                append_str(line, &pos, sizeof(line), "!");
            } else {
                append_str(line, &pos, sizeof(line), "VICTORY!   Hero Lv.");
                append_int(line, &pos, sizeof(line), (s16)g_hearth.hero_level);
            }
            win_text_n(3, 21, PAL3, line, 35u);

            pos = 0;
            append_str(line, &pos, sizeof(line), "EXP +");
            append_int(line, &pos, sizeof(line), (s16)b->exp_earned);
            append_str(line, &pos, sizeof(line), "   GOLD +");
            append_int(line, &pos, sizeof(line), (s16)b->guilders_earned);
            append_str(line, &pos, sizeof(line), "G  (");
            append_int(line, &pos, sizeof(line), (s16)g_hearth.hero_exp);
            append_str(line, &pos, sizeof(line), "/");
            append_int(line, &pos, sizeof(line), (s16)g_hearth.exp_to_next);
            append_str(line, &pos, sizeof(line), ")");
            win_text_n(3, 22, PAL2, line, 35u);

            pos = 0;
            append_str(line, &pos, sizeof(line), "Hits:");
            append_int(line, &pos, sizeof(line), (s16)b->combos);
            append_str(line, &pos, sizeof(line), "  Parries:");
            append_int(line, &pos, sizeof(line), (s16)b->parries);
            append_str(line, &pos, sizeof(line), "  Locks:");
            append_int(line, &pos, sizeof(line), (s16)b->locks_broken);
            win_text_n(3, 23, PAL2, line, 35u);

            if (b->tamed_name != NULL) {
                pos = 0;
                append_str(line, &pos, sizeof(line), "Tamed ");
                append_str(line, &pos, sizeof(line), b->tamed_name);
                append_str(line, &pos, sizeof(line), "! Joined party!");
                win_text_n(3, 24, PAL3, line, 35u);
            }
            win_text(6, 26, PAL3, "Press A or Start to return");
            return;
        }
        if (g_hearth.mode == MODE_BATTLE_DEFEAT) {
            win_text(9, 22, PAL3, "Retreating to Waystone");
            win_text(7, 24, PAL2, "Press A or Start to continue");
            return;
        }

        /* Row 21: Active Fighter, Slot Index (1/N), HP/MP & Hero Level */
        pos = 0;
        append_str(line, &pos, sizeof(line), pm->name);
        append_str(line, &pos, sizeof(line), " ");
        append_int(line, &pos, sizeof(line), (s16)(aslot + 1u));
        append_str(line, &pos, sizeof(line), "/");
        append_int(line, &pos, sizeof(line), (s16)pcnt);
        append_str(line, &pos, sizeof(line), " HP:");
        append_int(line, &pos, sizeof(line), pm->hp);
        append_str(line, &pos, sizeof(line), "/");
        append_int(line, &pos, sizeof(line), pm->max_hp);
        append_str(line, &pos, sizeof(line), " M:");
        append_int(line, &pos, sizeof(line), pm->mp);
        append_str(line, &pos, sizeof(line), " Lv");
        append_int(line, &pos, sizeof(line), (s16)g_hearth.hero_level);
        win_text_n(2, 21, PAL2, line, 36u);

        /* Row 22: Selected Enemy HP, Charmed Status & Spell Lock Badges */
        u8 can_ser = 0u;
        if (b->selected_enemy < b->enemy_count) {
            const HearthBattleEnemy *e = &b->enemies[b->selected_enemy];
            if (e->alive && e->charmed) can_ser = 1u;
            pos = 0;
            append_str(line, &pos, sizeof(line), "Tgt:");
            append_str(line, &pos, sizeof(line), e->name);
            append_str(line, &pos, sizeof(line), " HP:");
            append_int(line, &pos, sizeof(line), e->hp);
            if (can_ser) {
                append_str(line, &pos, sizeof(line), " SMITTEN!");
                win_text_n(2, 22, PAL3, line, 36u);
            } else {
                win_text_n(2, 22, PAL3, line, 28u);
                if (e->lock_count > 0) {
                    u16 lx = (u16)(3u + pos);
                    if (lx > 33u) lx = 33u;
                    for (u8 l = 0; l < e->lock_count && (u16)(lx + l) < 38u; l++) {
                        u16 ltile, lpal;
                        if (e->broken_locks[l]) {
                            ltile = GUI_LOCK_BROKEN; lpal = PAL2;
                        } else if (e->locks[l] == LOCK_SWORD) {
                            ltile = GUI_LOCK_SWORD;  lpal = PAL2;
                        } else if (e->locks[l] == LOCK_SUN) {
                            ltile = GUI_LOCK_SUN;    lpal = PAL3;
                        } else {
                            ltile = GUI_LOCK_STAR;   lpal = PAL3;
                        }
                        VDP_setTileMapXY(WINDOW,
                            TILE_ATTR_FULL(lpal, 1, 0, 0, (u16)(VRAM_UI_BASE + ltile)),
                            (u16)(lx + l), 22u);
                    }
                }
            }
        }

        /* Rows 23-25: Timed-Hit/Parry/Serenade Callout, Banner, or 5/6-Move Menu */
        if (b->ring.active) {
            u16 rpal = ((g_hearth.frame_count & 4u) != 0u) ? PAL3 : PAL2;
            win_text(4, 24, rpal, b->ring.is_serenade
                ? ((b->serenade_beat_stage == 0u)
                    ? ">>> Beat 1: Press A HARMONIZE! <<<"
                    : ">>> Beat 2: Press A ECHO HEART! <<<")
                : (b->ring.is_parry
                    ? ">>> Press A now to parry! <<<"
                    : ">>> Press A for timed hit! <<<"));
        } else if (b->banner_frames > 0 && b->banner[0] != '\0') {
            win_text_n(3, 24, PAL3, b->banner, 34u);
        } else {
            char opt[20];
            u8 can_hb = (u8)((!can_ser && g_hearth.spirit_gauge >= 100u) ? 1u : 0u);
            u8 cmd_cnt = (can_ser || can_hb) ? 6u : 5u;
            for (u8 c = 0; c < cmd_cnt; c++) {
                u16 cx = (u16)(2u + (c & 1u) * 19u);
                u16 cy = (u16)(23u + (c >> 1));
                u16 cpal = (c == b->selected_cmd || c == 5u) ? PAL3 : PAL2;
                pos = 0;
                if (c == 0u) {
                    append_str(opt, &pos, sizeof(opt), pm->basic_name);
                } else if (c == 1u) {
                    append_str(opt, &pos, sizeof(opt), pm->skill_name);
                    append_str(opt, &pos, sizeof(opt), " ");
                    append_int(opt, &pos, sizeof(opt), (s16)pm->skill_cost);
                    append_str(opt, &pos, sizeof(opt), "M");
                } else if (c == 2u) {
                    append_str(opt, &pos, sizeof(opt), pm->skill2_name);
                    append_str(opt, &pos, sizeof(opt), " ");
                    append_int(opt, &pos, sizeof(opt), (s16)pm->skill2_cost);
                    append_str(opt, &pos, sizeof(opt), "M");
                } else if (c == 3u) {
                    append_str(opt, &pos, sizeof(opt), "Guard +6MP");
                } else if (c == 4u) {
                    append_str(opt, &pos, sizeof(opt), "Tonic x");
                    append_int(opt, &pos, sizeof(opt), (s16)g_hearth.potions);
                } else if (can_hb) {
                    append_str(opt, &pos, sizeof(opt), "Heartburst!");
                } else {
                    append_str(opt, &pos, sizeof(opt), "Serenade!");
                }
                win_text(cx, cy, cpal, (c == b->selected_cmd) ? ">" : " ");
                win_text_n((u16)(cx + 1u), cy, cpal, opt, 17u);
            }
        }
        pos = 0;
        if (g_hearth.spirit_gauge >= 100u) {
            append_str(line, &pos, sizeof(line), "SP:MAX!  A:Act  B/X/Z:Swap");
            win_text_n(2, 26, PAL3, line, 36u);
        } else {
            append_str(line, &pos, sizeof(line), "SP:");
            append_str(line, &pos, sizeof(line), (g_hearth.spirit_gauge >= 33u) ? "*" : ".");
            append_str(line, &pos, sizeof(line), (g_hearth.spirit_gauge >= 66u) ? "*" : ".");
            append_str(line, &pos, sizeof(line), ".  A:Act  B/X/Z:Swap");
            win_text_n(2, 26, PAL2, line, 36u);
        }
    } else if (want_layout == 5) {
        /* Interactive Merchant Shop (Buy Supplies / Sell Caught Fish) */
        const HearthShopState *sh = &g_hearth.shop;
        char line[40];
        u16 pos = 0;
        u8 count = (sh->tab == 0u) ? (u8)HEARTH_SHOP_ITEM_COUNT : (u8)HEARTH_FISH_SPECIES;
        u8 start = (sh->cursor >= 3u) ? (u8)(sh->cursor - 2u) : 0u;

        VDP_fillTileMapRect(WINDOW, TILE_ATTR_FULL(PAL2, 1, 0, 0, VRAM_UI_BASE + GUI_FILL), 1, 21, 38, 6);
        append_str(line, &pos, sizeof(line), sh->tab == 0u ? "[Buy] Sell  " : " Buy [Sell] ");
        append_int(line, &pos, sizeof(line), (s16)g_hearth.guilders);
        append_str(line, &pos, sizeof(line), "G");
        win_text_n(2, 21, PAL3, line, 36u);

        for (u8 r = 0; r < 3u && (u8)(start + r) < count; r++) {
            u8 idx = (u8)(start + r);
            u16 pal = (idx == sh->cursor) ? PAL3 : PAL2;
            pos = 0;
            append_str(line, &pos, sizeof(line), (idx == sh->cursor) ? ">" : " ");
            if (sh->tab == 0u) {
                append_str(line, &pos, sizeof(line), HEARTH_SHOP_ITEMS[idx].name);
                append_str(line, &pos, sizeof(line), " - ");
                append_int(line, &pos, sizeof(line), (s16)HEARTH_SHOP_ITEMS[idx].price);
                append_str(line, &pos, sizeof(line), "G");
            } else {
                append_str(line, &pos, sizeof(line), HEARTH_FISH_TABLE[idx].name);
                append_str(line, &pos, sizeof(line), " x");
                append_int(line, &pos, sizeof(line), (s16)g_hearth.fish_bag[idx]);
                append_str(line, &pos, sizeof(line), " (");
                append_int(line, &pos, sizeof(line), (s16)HEARTH_FISH_TABLE[idx].sell_price);
                append_str(line, &pos, sizeof(line), "G)");
            }
            win_text_n(2, (u16)(22u + r), pal, line, 36u);
        }
        if (sh->msg_timer > 0u && sh->msg[0] != '\0') {
            win_text_n(2, 25, PAL3, sh->msg, 36u);
        } else {
            win_text(2, 25, PAL2, "L/R:Tab  U/D:Pick  A:Buy/Sell  B:Out");
        }
        win_text(2, 26, PAL2, sh->title ? sh->title : "Evertale Market");
    } else if (want_layout == 6) {
        /* Zelda / Sea-of-Stars Timed-Reel Fishing Gauge */
        const HearthFishingState *fs = &g_hearth.fishing;
        char line[40];
        u16 pos = 0;
        VDP_fillTileMapRect(WINDOW, TILE_ATTR_FULL(PAL2, 1, 0, 0, VRAM_UI_BASE + GUI_FILL), 1, 21, 38, 6);
        if (fs->phase == FISH_PHASE_CAST || fs->phase == FISH_PHASE_WAIT_BITE) {
            win_text(2, 21, PAL3, "Fishing Pier - Wait for a bite...");
            win_text(2, 23, PAL2, "Watch the bobber! Press A on splash");
            win_text(2, 26, PAL2, "B:Pack up rod");
        } else if (fs->phase == FISH_PHASE_BITE_ALERT) {
            u16 bpal = ((g_hearth.frame_count & 4u) != 0u) ? PAL3 : PAL2;
            win_text(6, 22, bpal, ">>> Bite! Press A to hook! <<<");
            win_text(2, 26, PAL2, "Hold A to reel once hooked!");
        } else if (fs->phase == FISH_PHASE_REELING) {
            u8 bi = (u8)((fs->bar_pos * 24u) / 100u);
            u8 bw = (u8)((fs->bar_half_w * 24u) / 100u);
            u8 lo, hi, pfill, tfill;
            if (bw < 2u) bw = 2u;
            lo = (bi > bw) ? (u8)(bi - bw) : 0u;
            hi = (u8)(bi + bw);
            if (hi > 23u) hi = 23u;

            win_text(2, 21, PAL3, "Reeling! Hold A to raise zone");

            /* True 4bpp Pixel-Art Water Trough & Glowing Emerald Catch Zone (Row 23, cols 7..32) */
            VDP_setTileMapXY(WINDOW, TILE_ATTR_FULL(PAL2, 1, 0, 0, VRAM_UI_BASE + GUI_FISH_CAP_L), 7, 23);
            for (u8 k = 0; k < 24u; k++) {
                u16 tile, pal;
                if (k >= lo && k <= hi) {
                    tile = (k == lo) ? GUI_FISH_ZONE_L : ((k == hi) ? GUI_FISH_ZONE_R : GUI_FISH_ZONE_M);
                    pal = PAL3;
                } else {
                    tile = GUI_FISH_WATER;
                    pal = PAL2;
                }
                VDP_setTileMapXY(WINDOW, TILE_ATTR_FULL(pal, 1, 0, 0, (u16)(VRAM_UI_BASE + tile)), (u16)(8u + k), 23);
            }
            VDP_setTileMapXY(WINDOW, TILE_ATTR_FULL(PAL2, 1, 0, 0, VRAM_UI_BASE + GUI_FISH_CAP_R), 32, 23);

            /* True 4bpp Pixel-Art Catch Progress & Line Tension Bars (Row 25) */
            pfill = (u8)((fs->progress * 10u) / 100u);
            tfill = (u8)((fs->tension  * 10u) / 100u);
            if (fs->progress > 0u && pfill == 0u) pfill = 1u;
            if (fs->tension  > 0u && tfill == 0u) tfill = 1u;
            win_text(2, 25, PAL2, "Catch");
            for (u8 k = 0; k < 10u; k++) {
                u8 filled = (k < pfill) ? 1u : 0u;
                VDP_setTileMapXY(WINDOW,
                    TILE_ATTR_FULL(filled ? PAL3 : PAL2, 1, 0, 0, VRAM_UI_BASE + (filled ? GUI_BAR_GRN : GUI_BAR_BG)),
                    (u16)(8u + k), 25);
            }
            win_text(20, 25, PAL2, "Tens");
            for (u8 k = 0; k < 10u; k++) {
                u8 filled = (k < tfill) ? 1u : 0u;
                VDP_setTileMapXY(WINDOW,
                    TILE_ATTR_FULL(filled ? PAL3 : PAL2, 1, 0, 0, VRAM_UI_BASE + (filled ? GUI_BAR_RED : GUI_BAR_BG)),
                    (u16)(25u + k), 25);
            }
            win_text(2, 26, PAL2, "Keep fish in green zone   B:Release");
        } else if (fs->phase == FISH_PHASE_CAUGHT) {
            append_str(line, &pos, sizeof(line), "Caught: ");
            append_str(line, &pos, sizeof(line), HEARTH_FISH_TABLE[fs->species % HEARTH_FISH_SPECIES].name);
            append_str(line, &pos, sizeof(line), " (");
            append_int(line, &pos, sizeof(line), (s16)fs->weight_oz);
            append_str(line, &pos, sizeof(line), " OZ)");
            win_text_n(6, 22, PAL3, line, 32u);
            win_text(6, 24, PAL2, "Sell it at Whiskerburgh Market!");
            win_text(2, 26, PAL3, "A:Continue");
        } else {
            win_text(6, 22, PAL3, "The line snapped! It got away.");
            win_text(2, 26, PAL2, "A:Try Again");
        }
    }
}

/* ============================================================================
 * 5. HARDWARE SPRITE TABLE (SAT) UPLOAD
 * ============================================================================ */
static u8 gen_world_mon_slot(u8 spr_id) {
    switch (spr_id) {
        case SPR_ENEMY_CORAL_CRAB:   return SPR_BOSS_BRIAR;
        case SPR_ENEMY_FROST_YETI:   return SPR_NPC_SHADOW_GRAN;
        case SPR_ENEMY_JUNGLE_PLANT: return SPR_ENEMY_RAT;
        case SPR_ENEMY_MAGMA_GOLEM:  return SPR_BOSS_MUCKMAW;
        case SPR_ENEMY_AETHER_DRONE: return SPR_BOSS_IRONFANG;
        case SPR_ENEMY_SEA_SERPENT:  return SPR_BOBBER;
        case SPR_ENEMY_KRAKEN:       return SPR_LOCOMOTIVE;
        case SPR_EMBERFOX:           return SPR_EMBERFOX_SLOT;
        default:                     return spr_id;
    }
}

static u16 sprite_palette(u8 spr_id) {
    if (spr_id <= SPR_FAMILIAR_LUMINA || spr_id == SPR_PET_MILO || spr_id == SPR_EMBERFOX ||
        spr_id == SPR_BOBBER || spr_id == SPR_RAFT || spr_id == SPR_FAUNA_FROG ||
        spr_id == SPR_ENEMY_FROST_YETI || spr_id == SPR_ENEMY_AETHER_DRONE ||
        spr_id == SPR_ENEMY_SEA_SERPENT ||
        (spr_id >= SPR_EMOTE_BANG && spr_id <= SPR_HEART_ORB)) return PAL1;
    if (spr_id <= SPR_NPC_GUARD || spr_id == SPR_WINDMILL_BLADES || spr_id == SPR_WAYSTONE ||
        spr_id == SPR_CHEST || spr_id == SPR_CHEST_OPEN || spr_id == SPR_NPC_MOUSE ||
        spr_id == SPR_NPC_PIG || spr_id == SPR_HOLLOW_OAK || spr_id == SPR_NPC_TOWNSFOLK ||
        (spr_id >= SPR_NPC_MARA && spr_id <= SPR_NPC_SENTINEL) ||
        (spr_id >= SPR_FAUNA_CAMEL && spr_id <= SPR_BABANA_STALL) ||
        spr_id == SPR_NPC_WITCH || spr_id == SPR_FAUNA_DEER) return PAL2;
    return PAL3;
}

static void render_sprites(const HearthPpuPacket *ppu) {
    u16 count = 0;

    if (g_hearth.mode == MODE_TITLE || g_hearth.mode == MODE_CREDITS ||
        (g_hearth.mode == MODE_SAVE_MENU && g_hearth.save_menu_return_mode == (u8)MODE_TITLE)) {
        if (g_hearth.mode == MODE_TITLE && g_hearth.title_intro_tick < (u8)HEARTH_TITLE_INTRO_CHIME) {
            VDP_setSpriteFull(0, -32, -32, SPRITE_SIZE(1, 1), 0, 0);
            VDP_updateSprites(1, DMA_QUEUE);
            return;
        }
        /* 60fps Split-World Title Screen Hardware SAT Layer:
         *   - Smoothly gliding, horizontally bobbing gilded brass cursor on Stage 1
         *   - 5 fluttering autumn leaves (Alderbrook left)
         *   - 5 rising golden-emerald Hollow Oak fissure sparks (center rift)
         *   - 5 floating Evertale sun-motes (right harbor & castle)
         *   - 3 twinkling twilight & sky stars in the newly un-cropped upper sky!
         * All ambient sprites clip strictly inside [curtain+4 .. 212-curtain] -> 0 stray sprites in black bars! */
        static const u16 LEAF_X[5]  = { 18u, 46u, 76u, 102u, 126u };
        static const u16 LEAF_Y[5]  = { 14u, 62u, 36u, 98u,  132u };
        static const u16 RIFT_X[5]  = { 144u, 152u, 160u, 168u, 174u };
        static const u16 RIFT_Y[5]  = { 18u,  54u,  92u,  126u, 158u };
        static const u16 MOTE_X[5]  = { 196u, 224u, 252u, 278u, 302u };
        static const u16 MOTE_Y[5]  = { 44u,  86u,  60u,  118u, 146u };
        static const u16 STAR_X[3]  = { 28u,  92u,  244u };
        static const u16 STAR_Y[3]  = { 8u,   15u,  10u };
        u16 fc = (u16)g_hearth.frame_count;
        s16 min_y = (s16)(g_gen_title_curtain_px + 4u);
        s16 max_y = (s16)(212u - g_gen_title_curtain_px);
        u8 show_menu = (u8)((g_hearth.mode == MODE_TITLE &&
                             g_hearth.title_phase != (u8)TITLE_PHASE_PRESS_START &&
                             g_gen_title_menu_drawn) ? 1u : 0u);

        if (show_menu) {
            s16 bob = (s16)((HEARTH_SIN64[(fc * 3u) & 63u] * 2) >> 7);
            VDP_setSpriteFull(count, (s16)(88 + bob), g_gen_title_cur_y, SPRITE_SIZE(1, 1),
                              TILE_ATTR_FULL(PAL2, 1, 0, 0, (u16)(VRAM_PORTRAIT_BASE + 8u)),
                              (u8)(count + 1u));
            count++;
        }

        /* 1. Alderbrook Left: 5 fluttering autumn leaves */
        for (u8 k = 0u; k < 5u; k++) {
            s16 sway = (s16)((HEARTH_SIN64[((fc >> 1) + (u16)(k * 13u)) & 63u] * 10) >> 7);
            s16 sx = (s16)((LEAF_X[k] + (fc >> 3) + (u16)(sway + 12)) % 136u);
            s16 sy = (s16)((LEAF_Y[k] + (fc >> 2) + (u16)(k * 11u)) % 196u);
            u16 hf = (u16)(((fc >> 4) + k) & 1u);
            if (sy < min_y || sy > max_y) continue;
            if (show_menu && sx >= 66 && sx <= 250 && sy >= 146 && sy <= 204) continue;
            VDP_setSpriteFull(count, sx, sy, SPRITE_SIZE(1, 1),
                              TILE_ATTR_FULL(PAL2, 1, 0, hf, (u16)(VRAM_PORTRAIT_BASE + 14u)),
                              (u8)(count + 1u));
            count++;
        }

        /* 2. Center Hollow Oak Fissure: 5 rising emerald-gold spirit sparks */
        for (u8 k = 0u; k < 5u; k++) {
            u16 tw = (u16)((fc + (u16)(k * 19u)) & 31u);
            s16 spiral = (s16)((HEARTH_SIN64[((fc >> 1) + (u16)(k * 11u)) & 63u] * 6) >> 7);
            s16 sx = (s16)((s16)RIFT_X[k] + spiral);
            s16 sy = (s16)(184 - (s16)((RIFT_Y[k] + (fc >> 1) + (u16)(k * 7u)) % 156u));
            if (tw >= 24u || sy < min_y || sy > max_y) continue;
            if (show_menu && sx >= 66 && sx <= 250 && sy >= 146 && sy <= 204) continue;
            VDP_setSpriteFull(count, sx, sy, SPRITE_SIZE(1, 1),
                              TILE_ATTR_FULL(PAL2, 1, 0, 0, (u16)(VRAM_PORTRAIT_BASE + 15u)),
                              (u8)(count + 1u));
            count++;
        }

        /* 3. Evertale Right: 5 drifting sunlit magic motes */
        for (u8 k = 0u; k < 5u; k++) {
            u16 tw = (u16)((fc + (u16)(k * 23u)) & 31u);
            s16 bob_y = (s16)((HEARTH_SIN64[((fc >> 2) + (u16)(k * 15u)) & 63u] * 8) >> 7);
            s16 sx = (s16)(186 + (s16)((MOTE_X[k] - 186u + (fc >> 2)) % 124u));
            s16 sy = (s16)((s16)MOTE_Y[k] + bob_y);
            if (tw >= 23u || sy < min_y || sy > max_y) continue;
            if (show_menu && sx >= 66 && sx <= 250 && sy >= 146 && sy <= 204) continue;
            VDP_setSpriteFull(count, sx, sy, SPRITE_SIZE(1, 1),
                              TILE_ATTR_FULL(PAL2, 1, 0, 0, (u16)(VRAM_PORTRAIT_BASE + 15u)),
                              (u8)(count + 1u));
            count++;
        }

        /* 4. Un-cropped Upper Twilight & Cloud Sky: 3 twinkling stars (Stage 1 reveal!) */
        if (g_gen_title_glyphs_baked == 2u && g_gen_title_curtain_px <= 14u) {
            for (u8 k = 0u; k < 3u; k++) {
                u16 tw = (u16)((fc + (u16)(k * 21u)) & 31u);
                s16 sx = (s16)STAR_X[k];
                s16 sy = (s16)STAR_Y[k];
                if (tw >= 20u || sy < min_y || sy > max_y) continue;
                VDP_setSpriteFull(count, sx, sy, SPRITE_SIZE(1, 1),
                                  TILE_ATTR_FULL(PAL2, 1, 0, 0, (u16)(VRAM_PORTRAIT_BASE + 9u)),
                                  (u8)(count + 1u));
                count++;
            }
        }

        if (count == 0u) {
            VDP_setSpriteFull(0, -32, -32, SPRITE_SIZE(1, 1), 0, 0);
            VDP_updateSprites(1, DMA_QUEUE);
        } else {
            VDP_setSpriteLink((u16)(count - 1u), 0);
            VDP_updateSprites(count, DMA_QUEUE);
        }
        return;
    }

    if (g_hearth.mode == MODE_INTRO) {
        if (g_hearth.intro.scene == (u8)CG_PORTAL_VORTEX) {
            /* 24 radial rushing starlight SAT sprites bursting from the first-person vanishing point! */
            u16 pt = g_hearth.intro.plate_timer;
            s16 cx = (s16)(152 + ((HEARTH_SIN64[(pt >> 1) & 63u] * 12) >> 7));
            s16 cy = (s16)(104 + ((HEARTH_SIN64[((pt >> 1) + 16u) & 63u] * 9) >> 7));
            for (u16 k = 0u; k < 24u; k++) {
                u8 a = (u8)((k * 5u + (pt >> 1)) & 63u);
                u16 ph = (u16)((pt * 4u + k * 17u) & 127u);
                s16 rad = (s16)(8 + ((ph * ph) >> 7));
                s16 sx = (s16)(cx + ((HEARTH_SIN64[(a + 16u) & 63u] * rad) >> 7));
                s16 sy = (s16)(cy + ((HEARTH_SIN64[a] * rad) >> 7));
                if (sx < -16 || sx >= 320 || sy < -16 || sy >= 224) continue;
                u16 stid = ((k & 1u) == 0u) ? (VRAM_SPR_BASE + SPR_EMOTE_SPARK * 4u)
                                            : (VRAM_SPR_BASE + SPR_HEART_ORB * 4u);
                VDP_setSpriteFull(count, sx, sy, SPRITE_SIZE(2, 2),
                    TILE_ATTR_FULL(PAL1, 1, 0, 0, stid), (u8)(count + 1u));
                count++;
            }
        } else if (g_hearth.intro.fx_mode == CIN_FX_PORTAL_TOUCH ||
                   g_hearth.intro.fx_mode == CIN_FX_PORTAL_STEP) {
            /* Keep Emerald Dragon-style 90s cel-shaded anime Visual Scene plates 100% crisp & unobstructed */
        }
        if (count == 0u) {
            VDP_setSpriteFull(0, -32, -32, SPRITE_SIZE(2, 2), 0, 0);
            VDP_updateSprites(1, DMA_QUEUE);
        } else {
            VDP_setSpriteLink(count - 1u, 0);
            VDP_updateSprites(count, DMA_QUEUE);
        }
        return;
    }

    /* Grandia x Lunar Pause Menu: Live animated hopping Pip sprite in footer bar!
     * (32x32 painted character/familiar portraits render cleanly on BG_A PAL1 via scanline-175 H-INT!) */
    if (g_hearth.mode == MODE_PAUSE_MENU) {
        u8 hop = (u8)((g_hearth.menu.anim_tick >> 2) & 7u);
        s16 py = (s16)(190 - ((hop == 2u || hop == 3u) ? 4 : ((hop == 1u || hop == 4u) ? 2 : 0)));
        u16 pslot = (hop == 2u || hop == 3u) ? 59u : ((hop == 0u || hop == 5u) ? 60u : (u16)SPR_PIP);
        VDP_setSpriteFull(count, 12, py, SPRITE_SIZE(2, 2),
            TILE_ATTR_FULL(PAL1, 1, 0, 0, (u16)(VRAM_SPR_BASE + pslot * 4u)), (u8)(count + 1u));
        count++;
        VDP_setSpriteLink((u16)(count - 1u), 0);
        VDP_updateSprites(count, DMA_QUEUE);
        return;
    }

    /* 60fps Hardware Sprites floating over the 192x128 Pixel-Art World / Alderbrook Atlas */
    if (g_hearth.atlas_open) {
        if (hearth_zone_is_alderbrook(g_hearth.zone_id)) {
            uint8_t hax = 36u, hay = 55u;
            hearth_alderbrook_map_pos(&g_hearth, &hax, &hay);
            s16 hx = (s16)(56 + (s16)(((u16)hax * 3u) >> 1));
            s16 hy = (s16)(16 + (s16)(((u16)hay * 171u) >> 7));
            u16 hpal = ((g_hearth.frame_count & 8u) != 0u) ? PAL3 : PAL1;
            VDP_setSpriteFull(count, hx, hy, SPRITE_SIZE(2, 2),
                TILE_ATTR_FULL(hpal, 1, 0, 0, VRAM_SPR_BASE + SPR_ATLAS_HERO_SLOT * 4u),
                (u8)(count + 1u));
            count++;
            VDP_setSpriteFull(count, -32, -32, SPRITE_SIZE(1, 1), 0, 0);
            VDP_updateSprites((u16)(count + 1u), DMA_QUEUE);
            return;
        }
        u16 htx = (u16)((u16)(FP_PX(g_hearth.hero_fx) >> 4) & 511u);
        s16 hty_s = (s16)(FP_PX(g_hearth.hero_fy) >> 4);
        while (hty_s < 0) hty_s = (s16)(hty_s + HEARTH_GLOBE_H);
        while (hty_s >= HEARTH_GLOBE_H) hty_s = (s16)(hty_s - HEARTH_GLOBE_H);
        s16 hx = (s16)(56 + (s16)(((htx * 3u) >> 3)));
        s16 hy = (s16)(16 + (s16)(((u16)hty_s * 171u) >> 9));
        u16 hpal = ((g_hearth.frame_count & 8u) != 0u) ? PAL3 : PAL1;
        VDP_setSpriteFull(count, hx, hy, SPRITE_SIZE(2, 2),
            TILE_ATTR_FULL(hpal, 1, 0, 0, VRAM_SPR_BASE + SPR_ATLAS_HERO_SLOT * 4u),
            (u8)(count + 1u));
        count++;

#if HEARTH_DESIGNER_MODE
        if (g_hearth.designer_sandbox) {
            static const u16 WARP_RX[REGION_COUNT] = { 208u, 272u, 104u, 256u, 424u,  68u, 432u };
            static const u16 WARP_RY[REGION_COUNT] = { 170u, 314u, 298u,  50u, 258u, 130u, 130u };
            u8 cid = (g_hearth.atlas_cursor < REGION_COUNT) ? g_hearth.atlas_cursor : 0u;
            s16 wx = (s16)(56 + (s16)((WARP_RX[cid] * 3u) >> 3));
            s16 wy = (s16)(16 + (s16)((WARP_RY[cid] * 171u) >> 9));
            u16 wpal = ((g_hearth.frame_count & 8u) != 0u) ? PAL1 : PAL3;
            VDP_setSpriteFull(count, wx, wy, SPRITE_SIZE(2, 2),
                TILE_ATTR_FULL(wpal, 1, 0, 0, VRAM_SPR_BASE + SPR_ATLAS_RETICLE_SLOT * 4u),
                (u8)(count + 1u));
            count++;
        }
#endif
        VDP_setSpriteFull(count, -32, -32, SPRITE_SIZE(1, 1), 0, 0);
        VDP_updateSprites((u16)(count + 1u), DMA_QUEUE);
        return;
    }

    /* Hardware SAT Spark Burst Particles (Lamp Ignition, Chests, Heart Mending) — crisp 8x8 embers! */
    if (g_hearth.active_particles > 0u) {
        u8 burst_drawn = 0u;
        for (u16 pi = 0u; pi < HEARTH_MAX_PARTICLES && burst_drawn < 8u && count < 56u; pi++) {
            const HearthParticle *p = &g_hearth.particles[pi];
            s16 px, py;
            u8 hf, vf;
            u16 ppal;
            if (!p->active) continue;
            if ((p->kind != 3u && p->kind != 4u) || p->size < 3u) continue;
            px = (s16)(FROM_FP(p->fx) + (p->screen_space ? ppu->shake_x : (s16)(-ppu->cam_x + ppu->shake_x)) - 4);
            py = (s16)(FROM_FP(p->fy) + (p->screen_space ? ppu->shake_y : (s16)(-ppu->cam_y + ppu->shake_y)) - 4);
            if (px < -8 || px >= 320 || py < -8 || py >= 224) continue;
            if (g_win_layout >= 2u && py >= 148) continue;
            if (g_win_layout == 0u && py < 24) continue;
            hf = (u8)(((g_hearth.frame_count >> 2) + pi) & 1u);
            vf = (u8)(((g_hearth.frame_count >> 3) + pi) & 1u);
            if ((p->pal_idx == 1u && p->col_idx == 14u) ||
                (p->pal_idx == 3u && p->col_idx == 15u)) {
                ppal = PAL3; /* Crisp aqua/silver-blue water splash droplet */
            } else {
                ppal = (((g_hearth.frame_count >> 1) + pi) & 1u) ? PAL3 : PAL1;
            }
            VDP_setSpriteFull(count, px, py, SPRITE_SIZE(1, 1),
                TILE_ATTR_FULL(ppal, 1, vf, hf, VRAM_BG_MOTE_TILE),
                (u8)(count + 1u));
            count++;
            burst_drawn++;
        }
    }

    /* Reverse iterate ppu->oam: Genesis SAT draws LOWER sprite indices IN FRONT of higher indices! */
    for (s16 ri = (s16)ppu->oam_count - 1; ri >= 0 && count < 58u; ri--) {
        const HearthOamSprite *o = &ppu->oam[ri];
        u8 tslot = genesis_tall_slot(o->sprite_id);
        s16 sx = (s16)(o->x - 8 + ppu->shake_x);
        s16 sy;
        u16 pal, tile;
        u8 flip_x;

        pal = sprite_palette(o->sprite_id);
        flip_x = (o->flags & OAM_FLAG_FLIP_X) ? 1u : 0u;

        if (tslot != 0xFFu) {
            /* Tall 16x24 JRPG character sprite (SPRITE_SIZE(2, 3), feet anchored at o->y) */
            sy = (s16)(o->y - 24 + ppu->shake_y);
            if (sx < -16 || sx >= 320 || sy < -24 || sy >= 224) continue;
            if (g_win_layout >= 2u && sy >= 140) continue;
            if (g_win_layout == 0u && sy < 0) continue;

            if (o->sprite_id == SPR_HERO) {
                u8 pose = (o->frame <= HERO_POSE_BTL_VICTORY) ? o->frame : hearth_compute_hero_pose(&g_hearth);
                u8 rkey = (u8)(((o->dir & 3u) << 4) | (pose & 0x0Fu));
                if (rkey != g_last_rowan_key) {
                    u8 pidx = gen_rowan_pose_idx(o->dir, pose);
                    g_last_rowan_key = rkey;
                    gen_queue_rom_tiles_dma(ROWAN_GEN_TILES[pidx], VRAM_TALL_SPR_BASE, 6u);
                }
                flip_x = (g_hearth.mode == MODE_BATTLE && (o->flags & OAM_FLAG_FLIP_X)) ? 1u : 0u;
            }
            tile = (u16)(VRAM_TALL_SPR_BASE + (u16)tslot * 6u);
            VDP_setSpriteFull(count, sx, sy, SPRITE_SIZE(2, 3),
                TILE_ATTR_FULL(pal, 0, 0, flip_x, tile), (u8)(count + 1u));
            count++;
        } else if (o->sprite_id == SPR_WINDMILL_BLADES) {
            /* Full 32x32 spinning windmill wheel (4 x 16x16 quadrants via exact 180-deg HV-flip symmetry) */
            s16 cx = (s16)(o->x + ppu->shake_x);
            s16 cy = (s16)(o->y + ppu->shake_y);
            u16 tl_t = (u16)(VRAM_SPR_BASE + SPR_WINDMILL_BLADES * 4u);
            u16 tr_t = (u16)(VRAM_SPR_BASE + SPR_WINDMILL_TR_SLOT * 4u);
            static const s8 QDX[4] = { -16, 0, -16, 0 };
            static const s8 QDY[4] = { -16, -16, 0, 0 };
            for (u8 q = 0u; q < 4u && count < 60u; q++) {
                s16 qx = (s16)(cx + QDX[q]);
                s16 qy = (s16)(cy + QDY[q]);
                u8 hv = (u8)((q >= 2u) ? 1u : 0u);
                u16 qt = ((q == 0u || q == 3u) ? tl_t : tr_t);
                if (qx < -16 || qx >= 320 || qy < -16 || qy >= 224) continue;
                if (g_win_layout >= 2u && qy >= 148) continue;
                /* HUD Window plane has prio=1, so prio=0 windmill quads hardware-clip cleanly behind top HUD! */
                VDP_setSpriteFull(count, qx, qy, SPRITE_SIZE(2, 2),
                    TILE_ATTR_FULL(pal, 0, hv, hv, qt), (u8)(count + 1u));
                count++;
            }
        } else {
            sy = (s16)(o->y - ((o->layer == 2) ? 8 : 16) + ppu->shake_y);
            if (sx < -16 || sx >= 320 || sy < -16 || sy >= 224) continue;
            /* Keep sprites behind bottom dialogue/battle/intro/shop/fishing window */
            if (g_win_layout >= 2u && sy >= 148) continue;
            if (g_win_layout == 0u && sy < 8) continue;

            if (o->sprite_id == SPR_PIP) {
                u8 pslot = (o->frame == 1u) ? SPR_PIP_HOP_SLOT
                         : ((o->frame == 2u) ? SPR_PIP_SQUASH_SLOT : SPR_PIP);
                tile = (u16)(VRAM_SPR_BASE + (u16)pslot * 4u);
            } else {
                tile = (u16)(VRAM_SPR_BASE + (u16)gen_world_mon_slot(o->sprite_id) * 4u);
            }
            VDP_setSpriteFull(count, sx, sy, SPRITE_SIZE(2, 2),
                TILE_ATTR_FULL(pal, 0, 0, flip_x, tile), (u8)(count + 1u));
            count++;
        }
    }

    /* Battle Choreography VFX Multi-Sprite Formations (100% parity across all 12 BVFX_*) */
    if (g_hearth.mode == MODE_BATTLE && g_hearth.battle.vfx_kind != BVFX_NONE && count < 54u) {
        const HearthBattleState *b = &g_hearth.battle;
        u8 vk = b->vfx_kind;
        u16 dur = b->vfx_dur;
        u16 prog;
        u16 fc16 = (u16)g_hearth.frame_count;
        u8 vflip = (u8)((fc16 >> 1) & 1u);
        u8 hflip = (u8)((fc16 >> 2) & 1u);
        s16 dx = (s16)(b->vfx_tx - b->vfx_x);
        s16 dy = (s16)(b->vfx_ty - b->vfx_y);
        u16 t_burst = (u16)(VRAM_SPR_BASE + SPR_BATTLE_VFX_SLOT * 4u);
        u16 t_ring  = (u16)(VRAM_SPR_BASE + SPR_TIMED_RING_SLOT * 4u);
        u16 t_orb   = (u16)(VRAM_SPR_BASE + SPR_HEART_ORB * 4u);
        u16 t_heart = (u16)(VRAM_SPR_BASE + SPR_EMOTE_HEART * 4u);
        u16 t_spark = (u16)(VRAM_SPR_BASE + SPR_EMOTE_SPARK * 4u);
        u16 vpal = (vk == BVFX_HEART_SERENADE) ? PAL1
                 : ((vk == BVFX_STAR_BOLT || vk == BVFX_PRISM_NOVA ||
                     vk == BVFX_FROST_SHARD || vk == BVFX_LASER_BEAM ||
                     vk == BVFX_GUARD_SHIELD) ? PAL2 : PAL3);

        if (dur >= 64u) prog = (u16)(b->vfx_timer >> 2);
        else if (dur >= 44u) prog = (u16)((b->vfx_timer * 11u) >> 5);
        else if (dur >= 32u) prog = (u16)(b->vfx_timer >> 1);
        else if (dur >= 16u) prog = b->vfx_timer;
        else prog = (u16)(b->vfx_timer << 1);
        if (prog > 16u) prog = 16u;

        #define PUSH_GEN_BFX(bx_, by_, bsz_, bpal_, bvf_, bhf_, btile_) do { \
            if (count < 58u && (bx_) >= -16 && (bx_) < 320 && (by_) >= -16 && (by_) < 152) { \
                VDP_setSpriteFull(count, (bx_), (by_), (bsz_), \
                    TILE_ATTR_FULL((bpal_), 1, (bvf_), (bhf_), (btile_)), (u8)(count + 1u)); \
                count++; \
            } \
        } while (0)

        if (vk == BVFX_SOLAR_METEOR) {
            /* Blazing meteor plummeting straight down from top of sky onto target! */
            s16 mx = (s16)(b->vfx_tx - 8);
            s16 my = (s16)(4 + (((b->vfx_ty - 14) * (s16)prog) >> 4) - 8);
            PUSH_GEN_BFX(mx, my, SPRITE_SIZE(2, 2), PAL3, vflip, hflip, t_orb);
            PUSH_GEN_BFX(mx, (s16)(my - 6), SPRITE_SIZE(2, 2), PAL3, (u8)(vflip ^ 1u), hflip, t_burst);
            PUSH_GEN_BFX((s16)(mx + 2), (s16)(my - 18), SPRITE_SIZE(1, 1), PAL3, 0, 0, VRAM_BG_MOTE_TILE);
            PUSH_GEN_BFX((s16)(mx + 9), (s16)(my - 26), SPRITE_SIZE(1, 1), PAL3, 1, 1, VRAM_BG_MOTE_TILE);
        } else if (vk == BVFX_LASER_BEAM) {
            /* Full 5-segment horizontal energy beam stretching across the arena! */
            PUSH_GEN_BFX((s16)(b->vfx_x - 8), (s16)(b->vfx_y - 12), SPRITE_SIZE(2, 2), PAL2, 0, 0, t_ring);
            for (u8 k = 1u; k <= 4u; k++) {
                u16 seg = (u16)(k << 2);
                if (seg <= (u16)(prog + 4u)) {
                    s16 lx = (s16)(b->vfx_x + ((dx * (s16)seg) >> 4) - 8);
                    s16 ly = (s16)(b->vfx_y + ((dy * (s16)seg) >> 4) - 12);
                    PUSH_GEN_BFX(lx, ly, SPRITE_SIZE(2, 2), PAL2, (u8)(vflip ^ (k & 1u)), hflip, t_burst);
                }
            }
        } else if (vk == BVFX_PRISM_NOVA) {
            /* 4-way expanding diamond shockwave exploding outward from target! */
            s16 dist = (s16)(prog << 1);
            s16 cx = (s16)(b->vfx_tx - 8);
            s16 cy = (s16)(b->vfx_ty - 14);
            PUSH_GEN_BFX(cx, (s16)(cy - dist), SPRITE_SIZE(2, 2), PAL2, vflip, hflip, t_burst);
            PUSH_GEN_BFX(cx, (s16)(cy + dist), SPRITE_SIZE(2, 2), PAL2, (u8)(vflip ^ 1u), hflip, t_burst);
            PUSH_GEN_BFX((s16)(cx - dist), cy, SPRITE_SIZE(2, 2), PAL2, vflip, (u8)(hflip ^ 1u), t_burst);
            PUSH_GEN_BFX((s16)(cx + dist), cy, SPRITE_SIZE(2, 2), PAL2, (u8)(vflip ^ 1u), (u8)(hflip ^ 1u), t_burst);
            if (prog < 10u) PUSH_GEN_BFX(cx, cy, SPRITE_SIZE(2, 2), PAL2, 0, 0, t_ring);
        } else if (vk == BVFX_FLAME_WHEEL || vk == BVFX_ACORN_SPIN) {
            /* 4 orbiting fireballs / whirling leaves revolving around dashing attacker! */
            u16 ot = (vk == BVFX_FLAME_WHEEL) ? t_orb : t_burst;
            u16 op = (vk == BVFX_FLAME_WHEEL) ? PAL3 : PAL1;
            s16 cx = (s16)(b->hero_x - 8);
            s16 cy = (s16)(b->hero_y - 16);
            for (u8 k = 0u; k < 4u; k++) {
                u16 ang = (u16)(((fc16 << 2) + ((u16)k << 4)) & 63u);
                s16 ox = (s16)((((s16)HEARTH_SIN64[(ang + 16u) & 63u]) * 18) >> 7);
                s16 oy = (s16)((((s16)HEARTH_SIN64[ang]) * 14) >> 7);
                if ((k & 1u) == 0u) {
                    PUSH_GEN_BFX((s16)(cx + ox), (s16)(cy + oy), SPRITE_SIZE(2, 2), op, vflip, hflip, ot);
                } else {
                    PUSH_GEN_BFX((s16)(cx + 4 + ox), (s16)(cy + 4 + oy), SPRITE_SIZE(1, 1), op, 0, 0, VRAM_BG_MOTE_TILE);
                }
            }
        } else if (vk == BVFX_FROST_SHARD) {
            /* 3 diagonal icicle spears raining from the upper sky onto the target! */
            for (u8 k = 0u; k < 3u; k++) {
                s16 p = (s16)prog - (s16)(k << 1);
                if (p < 0) p = 0;
                s16 fx = (s16)(b->vfx_tx - 38 + (p << 1) + (s16)(k * 10));
                s16 fy = (s16)(b->vfx_ty - 58 + (p * 3) - (s16)(k * 6));
                PUSH_GEN_BFX(fx, fy, (k == 0u) ? SPRITE_SIZE(2, 2) : SPRITE_SIZE(1, 1),
                    PAL2, vflip, hflip, (k == 0u) ? t_burst : VRAM_BG_MOTE_TILE);
            }
        } else if (vk == BVFX_STAR_BOLT) {
            /* 3 staggered homing star bolts weaving in a sine-wave ribbon! */
            for (u8 k = 0u; k < 3u; k++) {
                s16 p = (s16)prog - (s16)(k * 3);
                if (p < 0) continue;
                s16 oy = (s16)((((s16)HEARTH_SIN64[((u16)p << 2) & 63u]) * 18) >> 7);
                s16 sx = (s16)(b->vfx_x + ((dx * p) >> 4) - 8);
                s16 sy = (s16)(b->vfx_y + ((dy * p) >> 4) - 16 - oy);
                PUSH_GEN_BFX(sx, sy, (k == 0u) ? SPRITE_SIZE(2, 2) : SPRITE_SIZE(1, 1),
                    PAL2, vflip, hflip, (k == 0u) ? t_burst : VRAM_BG_MOTE_TILE);
            }
        } else if (vk == BVFX_HEAL_BLOOM) {
            /* Rising golden/emerald blossom spiral + blessing halo around caster! */
            s16 cx = (s16)(b->vfx_x - 8);
            s16 cy = (s16)(b->vfx_y - 14);
            PUSH_GEN_BFX(cx, (s16)(cy - (s16)(prog >> 1)), SPRITE_SIZE(2, 2), PAL1, 0, 0, t_ring);
            for (u8 k = 0u; k < 3u; k++) {
                u16 ang = (u16)(((fc16 << 1) + (u16)(k * 21u)) & 63u);
                s16 ox = (s16)((((s16)HEARTH_SIN64[ang]) * 16) >> 7);
                PUSH_GEN_BFX((s16)(cx + 4 + ox), (s16)(cy + 6 - (s16)(prog << 1) - (s16)(k << 2)),
                    SPRITE_SIZE(1, 1), PAL1, 0, 0, VRAM_BG_MOTE_TILE);
            }
        } else if (vk == BVFX_HEART_SERENADE) {
            /* 3 floating hearts drifting in a musical wave from hero to enemy! */
            for (u8 k = 0u; k < 3u; k++) {
                s16 p = (s16)prog - (s16)(k * 3);
                if (p < 0) continue;
                s16 oy = (s16)((((s16)HEARTH_SIN64[((u16)p << 1) & 31u]) * 24) >> 7);
                s16 sx = (s16)(b->vfx_x + ((dx * p) >> 4) - 8);
                s16 sy = (s16)(b->vfx_y + ((dy * p) >> 4) - 16 - oy);
                PUSH_GEN_BFX(sx, sy, SPRITE_SIZE(2, 2), PAL1, 0, 0, t_heart);
            }
        } else if (vk == BVFX_GUARD_SHIELD) {
            /* Expanding cyan barrier ring in front of hero */
            s16 gx = (s16)(b->vfx_x - 4);
            s16 gy = (s16)(b->vfx_y - 16);
            PUSH_GEN_BFX(gx, gy, SPRITE_SIZE(2, 2), PAL2, 0, 0, t_ring);
            PUSH_GEN_BFX((s16)(gx + 6), (s16)(gy - (s16)(prog >> 1)), SPRITE_SIZE(2, 2), PAL2, vflip, hflip, t_burst);
            PUSH_GEN_BFX((s16)(gx + 6), (s16)(gy + (s16)(prog >> 1)), SPRITE_SIZE(2, 2), PAL2, (u8)(vflip ^ 1u), hflip, t_burst);
        } else {
            /* BVFX_STAFF_ARC / BVFX_ENEMY_CLAW: 3-point curved impact slash right at target! */
            if (prog >= 6u) {
                s16 p = (s16)(prog - 6u);
                s16 sx = (s16)(b->vfx_tx - 10 + (p >> 1));
                s16 sy = (s16)(b->vfx_ty - 26 + (p << 1));
                PUSH_GEN_BFX(sx, sy, SPRITE_SIZE(2, 2), vpal, vflip, hflip, t_burst);
                PUSH_GEN_BFX((s16)(sx - 8), (s16)(sy + 6), SPRITE_SIZE(2, 2), vpal, (u8)(vflip ^ 1u), hflip, t_burst);
                PUSH_GEN_BFX((s16)(sx + 6), (s16)(sy - 6), SPRITE_SIZE(2, 2), vpal, 0, 0, t_spark);
            }
        }

        #undef PUSH_GEN_BFX
    }

    /* Battle Converging Timed-Hit / Parry Ring OR Expanding Serenade Musical Heart Wave */
    if (g_hearth.mode == MODE_BATTLE && g_hearth.battle.ring.active && count < 60u) {
        u16 prog = g_hearth.battle.ring.progress_fp;
        u16 rem = (prog < 256u) ? (u16)(256u - prog) : 0u;
        s16 spread = g_hearth.battle.ring.is_serenade ? (s16)(4 + (s16)(prog >> 3)) : (s16)(rem >> 3);
        s16 rx = (s16)(g_hearth.battle.ring.x - 8);
        s16 ry = (s16)(g_hearth.battle.ring.y - 16);
        u8 in_sweet = (prog >= g_hearth.battle.ring.sweet_start_fp) ? 1u : 0u;
        u16 rpal = g_hearth.battle.ring.is_serenade ? (in_sweet ? PAL3 : PAL1)
                 : (in_sweet ? (((g_hearth.frame_count & 2u) != 0u) ? PAL3 : PAL1)
                             : (g_hearth.battle.ring.is_parry ? PAL2 : PAL3));
        u16 rtile = g_hearth.battle.ring.is_serenade
                  ? (u16)(VRAM_SPR_BASE + SPR_EMOTE_HEART * 4u)
                  : (u16)(VRAM_SPR_BASE + SPR_TIMED_RING_SLOT * 4u);
        u16 wtile = g_hearth.battle.ring.is_serenade
                  ? (u16)(VRAM_SPR_BASE + SPR_EMOTE_HEART * 4u)
                  : (u16)(VRAM_SPR_BASE + SPR_BATTLE_VFX_SLOT * 4u);
        VDP_setSpriteFull(count, rx, ry, SPRITE_SIZE(2, 2),
            TILE_ATTR_FULL(rpal, 1, 0, 0, rtile),
            (u8)(count + 1u));
        count++;
        if (spread > 2 && count < 61u) {
            VDP_setSpriteFull(count, (s16)(rx - spread), ry, SPRITE_SIZE(2, 2),
                TILE_ATTR_FULL(rpal, 1, 0, 0, wtile),
                (u8)(count + 1u));
            count++;
            if (count < 62u) {
                VDP_setSpriteFull(count, (s16)(rx + spread), ry, SPRITE_SIZE(2, 2),
                    TILE_ATTR_FULL(rpal, 1, 0, 1, wtile),
                    (u8)(count + 1u));
                count++;
            }
        }
    }

    /* 60fps Pixel-Art Swimming / Trophy Fish Hardware Sprite over WINDOW Fishing Gauge */
    if (g_hearth.mode == MODE_FISHING && count < 63u) {
        if (g_hearth.fishing.phase == FISH_PHASE_REELING) {
            s16 fx = (s16)(56 + (s16)(((u16)g_hearth.fishing.fish_pos * 192u) / 100u));
            u8 fflip = (g_hearth.fishing.fish_vel < 0) ? 1u : 0u;
            VDP_setSpriteFull(count, fx, 180, SPRITE_SIZE(2, 2),
                TILE_ATTR_FULL(PAL1, 1, 0, fflip, VRAM_SPR_BASE + SPR_FISH_ICON_SLOT * 4u),
                (u8)(count + 1u));
            count++;
        } else if (g_hearth.fishing.phase == FISH_PHASE_CAUGHT) {
            s16 fy = (s16)(174 + (((g_hearth.frame_count & 16u) != 0u) ? 1 : 0));
            VDP_setSpriteFull(count, 20, fy, SPRITE_SIZE(2, 2),
                TILE_ATTR_FULL(PAL1, 1, 0, 0, VRAM_SPR_BASE + SPR_FISH_ICON_SLOT * 4u),
                (u8)(count + 1u));
            count++;
        }
    }

    /* 60fps Living Biome Atmosphere Hardware Motes (Petals, Leaves, Embers, Snow, Fireflies) */
    if ((g_hearth.mode == MODE_EXPLORE && !g_hearth.atlas_open && g_win_layout == 0u &&
         ppu->terrain_pal_id != ZPAL_COTTAGE_INTERIOR &&
         ppu->terrain_pal_id != ZPAL_SEWERS &&
         ppu->terrain_pal_id != ZPAL_BOARHOLD) ||
        g_hearth.mode == MODE_BATTLE) {
        static const u16 MOTE_SEED_X[6] = { 28u, 86u, 148u, 206u, 264u, 304u };
        static const u16 MOTE_SEED_Y[6] = { 22u, 74u, 118u, 46u, 152u, 186u };
        u16 fc = (u16)g_hearth.frame_count;
        if (g_hearth.mode == MODE_BATTLE) {
            u8 bb = g_hearth.battle.biome;
            u8 rises = (bb == BIOME_VOLCANO || bb == BIOME_BOARHOLD) ? 1u : 0u;
            u8 bobs  = (bb == BIOME_SHRINE || bb == BIOME_FOREST || bb == BIOME_SEWER ||
                        g_hearth.time_of_day == TOD_NIGHT) ? 1u : 0u;
            u16 mpal = (bb == BIOME_VOLCANO || bb == BIOME_BOARHOLD || bb == BIOME_DESERT) ? PAL3 : PAL1;
            for (u8 k = 0u; k < 6u && count < 68u; k++) {
                u16 drift_x = (u16)(MOTE_SEED_X[k] + (fc >> 1) + ((u16)k * 19u));
                s16 px = (s16)(drift_x & 0x1FFu);
                s16 py;
                if (bobs) {
                    py = (s16)(12 + (s16)((MOTE_SEED_Y[k] + (((fc >> 2) + k * 5u) & 15u)) & 127u));
                } else if (rises) {
                    py = (s16)(142 - (s16)((MOTE_SEED_Y[k] + (fc >> 2) + ((u16)k * 13u)) & 127u));
                } else {
                    py = (s16)(8 + (s16)((MOTE_SEED_Y[k] + (fc >> 2) + ((u16)k * 13u)) & 127u));
                }
                if (px >= 320) px = (s16)(px - 320);
                if (px >= 0 && px < 312 && py >= 8 && py < 148) {
                    u8 hf = (u8)(((fc >> 4) + k) & 1u);
                    VDP_setSpriteFull(count, px, py, SPRITE_SIZE(1, 1),
                        TILE_ATTR_FULL(mpal, 1, 0, hf, VRAM_BG_MOTE_TILE), (u8)(count + 1u));
                    count++;
                }
            }
        } else {
            u8 is_night = (ppu->terrain_pal_id == ZPAL_AUTUMN_NIGHT ||
                           ppu->terrain_pal_id == ZPAL_SHADOW ||
                           ppu->terrain_pal_id == ZPAL_GRAVEYARD) ? 1u : 0u;
            u16 mpal = (ppu->terrain_pal_id == ZPAL_ALDERBROOK || ppu->terrain_pal_id == ZPAL_AUTUMN_DUSK ||
                        ppu->terrain_pal_id == ZPAL_VOLCANO) ? PAL0 : PAL3;
            for (u8 k = 0u; k < 6u && count < 68u; k++) {
                u16 drift_x = (u16)(MOTE_SEED_X[k] + (fc >> 1) + ((u16)k * 17u));
                u16 drift_y = is_night
                    ? (u16)(MOTE_SEED_Y[k] + (((fc >> 2) + k * 5u) & 15u))
                    : (u16)(MOTE_SEED_Y[k] + (fc >> 2) + ((u16)k * 13u));
                s16 px = (s16)((drift_x - (u16)(ppu->cam_x >> 1)) & 0x1FFu);
                s16 py = (s16)(24 + (s16)((drift_y - (u16)(ppu->cam_y >> 1)) & 255u));
                if (px >= 320) px = (s16)(px - 320);
                if (py >= 216) py = (s16)(py - 192);
                if (px >= 0 && px < 312 && py >= 24 && py < 216) {
                    u8 hf = (u8)(((fc >> 4) + k) & 1u);
                    VDP_setSpriteFull(count, px, py, SPRITE_SIZE(1, 1),
                        TILE_ATTR_FULL(mpal, 1, 0, hf, VRAM_BG_MOTE_TILE), (u8)(count + 1u));
                    count++;
                }
            }
        }
    }

    if (count == 0) {
        VDP_setSpriteFull(0, -32, -32, SPRITE_SIZE(2, 2), 0, 0);
        VDP_updateSprites(1, DMA_QUEUE);
    } else {
        /* Terminate hardware SAT chain cleanly and flush atomically during VBlank */
        VDP_setSpriteFull(count, -32, -32, SPRITE_SIZE(1, 1), 0, 0);
        VDP_updateSprites((u16)(count + 1u), DMA_QUEUE);
    }
}

/* Section 6 (Remastered YM2612 6-Ch Stereo FM + SN76489 PSG Audio Engine)
 * lives in engine/platform/genesis_audio.h (included at top of file). */

/* ============================================================================
 * 7. INPUT & MAIN LOOP
 * ============================================================================ */
static uint16_t read_genesis_pad(void) {
    u16 raw = JOY_readJoypad(JOY_1);
    uint16_t bits = 0;

    if (raw & BUTTON_UP)    bits |= PAD_UP;
    if (raw & BUTTON_DOWN)  bits |= PAD_DOWN;
    if (raw & BUTTON_LEFT)  bits |= PAD_LEFT;
    if (raw & BUTTON_RIGHT) bits |= PAD_RIGHT;
    if (raw & BUTTON_A)     bits |= PAD_A;
    if (raw & BUTTON_B)     bits |= PAD_B;
    if (raw & BUTTON_C)     bits |= PAD_X;      /* Genesis C = In-Game Menu (works on 3-btn & 6-btn!) */
    if (raw & BUTTON_X)     bits |= PAD_L;      /* 6-Button Pad L Hot-Swap */
    if (raw & BUTTON_Z)     bits |= PAD_R;      /* 6-Button Pad R Hot-Swap */
    if (raw & BUTTON_Y)     bits |= PAD_Y;
    if (raw & BUTTON_START) bits |= PAD_START;
    if (raw & BUTTON_MODE)  bits |= PAD_SELECT;
    return bits;
}

static u16 gen_lerp_bgr333(u16 c0, u16 c1, u16 frac256, u16 bias) {
    u16 r0 = (u16)((c0 >> 1) & 7u), g0 = (u16)((c0 >> 5) & 7u), b0 = (u16)((c0 >> 9) & 7u);
    u16 r1 = (u16)((c1 >> 1) & 7u), g1 = (u16)((c1 >> 5) & 7u), b1 = (u16)((c1 >> 9) & 7u);
    u16 inv = (u16)(256u - frac256);
    u16 r = (u16)((r0 * inv + r1 * frac256 + bias) >> 8);
    u16 g = (u16)((g0 * inv + g1 * frac256 + bias) >> 8);
    u16 b = (u16)((b0 * inv + b1 * frac256 + bias) >> 8);
    if (r > 7u) r = 7u;
    if (g > 7u) g = 7u;
    if (b > 7u) b = 7u;
    return (u16)((b << 9) | (g << 5) | (r << 1));
}

static u8 gen_dac_quant(u16 v) {
    /* Midpoints between real Sega Genesis VDP DAC levels {0, 49, 82, 115, 138, 172, 206, 238} */
    static const u8 GEN_DAC_THRESH[7] = { 25u, 66u, 99u, 127u, 155u, 189u, 222u };
    u8 idx = 0u;
    while (idx < 7u && v >= GEN_DAC_THRESH[idx]) idx++;
    return idx;
}

static u16 gen_grade_bgr333(u16 c, const HearthTodGrade *gr) {
    /* Real YM7101 / PicoDrive VDP non-linear DAC levels for 3-bit channels 0..7.
     * Grading in DAC-voltage space with a shadow-preserving additive floor prevents
     * Morning/Dusk haze (ADD=+49/+59) from lifting dark shadows by +1..2 full Genesis
     * steps and washing out the entire palette, while keeping Night moonlight & Dusk warm! */
    static const u8 GEN_DAC_LVL[8] = { 0u, 49u, 82u, 115u, 138u, 172u, 206u, 238u };
    u16 r0 = (u16)((c >> 1) & 7u), g0 = (u16)((c >> 5) & 7u), b0 = (u16)((c >> 9) & 7u);
    u16 nfloor = (gr->mr < 256u) ? (u16)(256u - gr->mr) : 0u;
    u16 vr = GEN_DAC_LVL[r0], vg = GEN_DAC_LVL[g0], vb = GEN_DAC_LVL[b0];
    u16 wr = (vr + nfloor < 256u) ? (u16)(vr + nfloor) : 256u;
    u16 wg = (vg + nfloor < 256u) ? (u16)(vg + nfloor) : 256u;
    u16 wb = (vb + nfloor < 256u) ? (u16)(vb + nfloor) : 256u;
    u16 out_r = (u16)(((vr * gr->mr + 128u) >> 8) + (((gr->ar8 >> 8) * wr + 128u) >> 8));
    u16 out_g = (u16)(((vg * gr->mg + 128u) >> 8) + (((gr->ag8 >> 8) * wg + 128u) >> 8));
    u16 out_b = (u16)(((vb * gr->mb + 128u) >> 8) + (((gr->ab8 >> 8) * wb + 128u) >> 8));
    u16 r = gen_dac_quant((out_r < 255u) ? out_r : 255u);
    u16 g = gen_dac_quant((out_g < 255u) ? out_g : 255u);
    u16 b = gen_dac_quant((out_b < 255u) ? out_b : 255u);
    /* Prevent 3-bit BGR333 quantization from inventing false magenta/pink (r>g && b>g)
     * on non-purple stone, turf, or earth under subtle rose-gold Morning grading. */
    if (g0 >= r0 || g0 >= b0) {
        u16 mn = (r < b) ? r : b;
        if (g < mn) g = mn;
    }
    return (u16)((b << 9) | (g << 5) | (r << 1));
}

static void upload_zone_pal0_to_cram(u8 pal_id, u8 terrain_pal3, u16 tod_phase, u8 has_outdoor_tod, TransferMethod tm) {
    static u16 cram0[16];
    static u16 cram3[16];
    static const u8 TOD_KEYS[4] = {
        ZPAL_AUTUMN_MORNING, ZPAL_ALDERBROOK, ZPAL_AUTUMN_DUSK, ZPAL_AUTUMN_NIGHT
    };
    HearthTodGrade gr;
    u8 pid = (pal_id < ZPAL_COUNT) ? pal_id : 0u;
    u8 autumn_blend = (u8)((has_outdoor_tod &&
        (pid == ZPAL_AUTUMN_MORNING || pid == ZPAL_ALDERBROOK ||
         pid == ZPAL_AUTUMN_DUSK || pid == ZPAL_AUTUMN_NIGHT)) ? 1u : 0u);
    u8 grade_tod = (u8)((has_outdoor_tod && !autumn_blend) ? 1u : 0u);
    u16 eff_phase = (u16)(tod_phase & 1023u);
    u8 seg = (u8)((eff_phase >> 8) & 3u);
    u16 frac = (u16)(eff_phase & 255u);
    u8 pA = TOD_KEYS[seg];
    u8 pB = TOD_KEYS[(seg + 1u) & 3u];
    u8 changed0 = 0u;
    u8 changed3 = 0u;
    if (grade_tod) {
        hearth_tod_grade_params(eff_phase, &gr);
    }
    for (u16 c = 0u; c < 16u; c++) {
        if (autumn_blend && frac > 0u) {
            /* Stagger per-entry BGR333 thresholds across 0..255 with a shared RGB bias
             * so palette entries drift smoothly without splitting neutral greys into pink/cyan! */
            u16 b0 = (u16)((c * 97u + 64u) & 255u);
            u16 b3 = (u16)((c * 97u + 160u) & 255u);
            cram0[c] = gen_lerp_bgr333(GEN_CHRONO_PALS[pA][0][c], GEN_CHRONO_PALS[pB][0][c], frac, b0);
            cram3[c] = terrain_pal3
                ? ((c == 1u || c == 15u) ? GEN_CHRONO_PALS[pA][1][c]
                   : gen_lerp_bgr333(GEN_CHRONO_PALS[pA][1][c], GEN_CHRONO_PALS[pB][1][c], frac, b3))
                : hearth_rgb_to_genesis_bgr333(HEARTH_PALETTES_RGB[3][c]);
        } else if (grade_tod) {
            cram0[c] = (c == 0u || hearth_tod_is_emissive_gen(pid, 0u, (u8)c))
                ? GEN_CHRONO_PALS[pid][0][c]
                : gen_grade_bgr333(GEN_CHRONO_PALS[pid][0][c], &gr);
            cram3[c] = terrain_pal3
                ? ((c == 0u || hearth_tod_is_emissive_gen(pid, 1u, (u8)c))
                    ? GEN_CHRONO_PALS[pid][1][c]
                    : gen_grade_bgr333(GEN_CHRONO_PALS[pid][1][c], &gr))
                : hearth_rgb_to_genesis_bgr333(HEARTH_PALETTES_RGB[3][c]);
        } else {
            u8 use_p = autumn_blend ? pA : pid;
            cram0[c] = GEN_CHRONO_PALS[use_p][0][c];
            cram3[c] = terrain_pal3
                ? GEN_CHRONO_PALS[use_p][1][c]
                : hearth_rgb_to_genesis_bgr333(HEARTH_PALETTES_RGB[3][c]);
        }
        if (!g_prev_cram_valid || cram0[c] != g_prev_cram0[c]) changed0 = 1u;
        if (!g_prev_cram_valid || cram3[c] != g_prev_cram3[c]) changed3 = 1u;
    }
    if (tm == CPU || changed0) {
        gen_set_cram_target(0, cram0, 16, tm);
        for (u16 c = 0u; c < 16u; c++) g_prev_cram0[c] = cram0[c];
    }
    if (tm == CPU || changed3) {
        gen_set_cram_target(48, cram3, 16, tm);
        for (u16 c = 0u; c < 16u; c++) g_prev_cram3[c] = cram3[c];
    }
    g_prev_cram_valid = 1u;
    g_last_pal_id = pid;
    g_last_pal3_mode = terrain_pal3;
    g_last_tod_phase = eff_phase;
    g_last_outdoor_tod = has_outdoor_tod ? 1u : 0u;
}

static void upload_palettes_to_cram(void) {
    u16 cram[16];
    for (u16 p = 0u; p < 4u; p++) {
        for (u16 c = 0u; c < 16u; c++) {
            cram[c] = hearth_rgb_to_genesis_bgr333(HEARTH_PALETTES_RGB[p][c]);
        }
        gen_set_cram_target((u16)(p * 16u), cram, 16, CPU);
    }
    g_last_pal_id = 255u;
    g_last_pal3_mode = 255u;
    g_last_tod_phase = 0xFFFFu;
    g_last_outdoor_tod = 255u;
    g_prev_cram_valid = 0u;
}

/* ============================================================================
 * 7.5 RETRO SEGA GENESIS BOOT SPLASH SCREENS & STAGED COLD BOOT
 *     - Reuses temporary tiles at VRAM_ATLAS_BASE (overwritten on first Atlas open)
 *     - First visible splash appears in < 25ms after power-on!
 *     - Stages heavy terrain & sprite VRAM baking in the dark beats between splashes
 * ============================================================================ */
#define VRAM_SPLASH_STAR0   ((u16)(VRAM_CG_BASE + 0u))
#define VRAM_SPLASH_STAR1   ((u16)(VRAM_CG_BASE + 1u))
#define VRAM_SPLASH_RULE    ((u16)(VRAM_CG_BASE + 2u))
#define VRAM_SPLASH_CORNER  ((u16)(VRAM_CG_BASE + 3u))
#define VRAM_SPLASH_ART0    ((u16)(VRAM_CG_BASE + 4u))
#define VRAM_SPLASH_ART1    ((u16)(VRAM_CG_BASE + 24u))

static u8 g_splash_buf[48u * 32u];

static void gen_run_boot_stage(u8 target_stage) {
    if (target_stage >= 1u && g_boot_stage < 1u) {
        bake_bg_terrain_tiles();
        g_boot_stage = 1u;
    }
    if (target_stage >= 2u && g_boot_stage < 2u) {
        bake_all_sprites();
        bake_env_anim_frames();
        g_boot_stage = 2u;
    }
}

static void gsp_clear(u8 w, u8 h) {
    hearth_memset(g_splash_buf, 0, (size_t)w * (size_t)h);
}

static void gsp_px(u8 bw, u8 bh, s16 x, s16 y, u8 col) {
    if (x >= 0 && y >= 0 && x < (s16)bw && y < (s16)bh) {
        g_splash_buf[(u16)y * (u16)bw + (u16)x] = col;
    }
}

static void gsp_rect(u8 bw, u8 bh, s16 x, s16 y, s16 w, s16 h, u8 col) {
    for (s16 py = y; py < y + h; py++) {
        if (py < 0 || py >= (s16)bh) continue;
        for (s16 px = x; px < x + w; px++) {
            if (px < 0 || px >= (s16)bw) continue;
            g_splash_buf[(u16)py * (u16)bw + (u16)px] = col;
        }
    }
}

static void gen_upload_splash_rect(u8 bw, u8 tw, u8 th, u16 dst_tile) {
    u16 tid = dst_tile;
    for (u8 ty = 0u; ty < th; ty++) {
        for (u8 tx = 0u; tx < tw; tx++) {
            u32 tile[8];
            for (u8 ly = 0u; ly < 8u; ly++) {
                u32 row = 0u;
                u16 base = (u16)((ty * 8u + ly) * bw + tx * 8u);
                for (u8 lx = 0u; lx < 8u; lx++) {
                    row = (row << 4) | (u32)(g_splash_buf[base + lx] & 0x0Fu);
                }
                tile[ly] = row;
            }
            gen_dma_stage_push(tid, tile, 1u);
            tid++;
        }
    }
    gen_dma_stage_flush();
}

static void gen_stamp_splash_rect(u16 x, u16 y, u8 tw, u8 th, u16 src_tile) {
    u16 tid = src_tile;
    for (u8 ty = 0u; ty < th; ty++) {
        for (u8 tx = 0u; tx < tw; tx++) {
            VDP_setTileMapXY(WINDOW, TILE_ATTR_FULL(PAL0, 1, 0, 0, tid),
                             (u16)(x + tx), (u16)(y + ty));
            tid++;
        }
    }
}

static void bake_gen_splash_decor_tiles(void) {
    /* Soft glint star */
    p8_fill(0);
    g_pix8[3*8+3] = 14; g_pix8[3*8+4] = 14; g_pix8[4*8+3] = 14; g_pix8[4*8+4] = 14;
    g_pix8[2*8+3] = 10; g_pix8[5*8+4] = 10; g_pix8[3*8+2] = 10; g_pix8[4*8+5] = 10;
    upload_pix8_to_vram(VRAM_SPLASH_STAR0);

    /* Bright 4-point cross star */
    p8_fill(0);
    p8_rect(3, 1, 2, 6, 13); p8_rect(1, 3, 6, 2, 13);
    p8_rect(3, 3, 2, 2, 15);
    g_pix8[0*8+3] = 10; g_pix8[7*8+4] = 10; g_pix8[3*8+0] = 10; g_pix8[4*8+7] = 10;
    upload_pix8_to_vram(VRAM_SPLASH_STAR1);

    /* Decorative gilded hairline divider */
    p8_fill(0);
    p8_rect(0, 3, 8, 1, 10); p8_rect(0, 4, 8, 1, 13);
    upload_pix8_to_vram(VRAM_SPLASH_RULE);

    /* Storybook filigree corner bracket (top-left; H/V flipped for TR/BL/BR) */
    p8_fill(0);
    p8_rect(1, 1, 7, 1, 13); p8_rect(1, 1, 1, 7, 13);
    p8_rect(2, 2, 6, 1, 10); p8_rect(2, 2, 1, 6, 10);
    g_pix8[1*8+1] = 15; g_pix8[3*8+3] = 14; g_pix8[3*8+4] = 10; g_pix8[4*8+3] = 10;
    upload_pix8_to_vram(VRAM_SPLASH_CORNER);
    gen_dma_stage_flush();
}

/* Splash 1 Emblem: 48x24 (6x3 tile) Metallic Cobalt & Chrome "16-BIT" Hardware Badge */
static void bake_gen_splash1_badge(void) {
    /* Bold 5x7 pixel glyph rows for '1','6','-','B','I','T' inside the badge */
    static const u8 B16_GLYPH[6][7] = {
        {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E}, /* 1 */
        {0x0E,0x10,0x1E,0x11,0x11,0x11,0x0E}, /* 6 */
        {0x00,0x00,0x00,0x1E,0x00,0x00,0x00}, /* - */
        {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E}, /* B */
        {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E}, /* I */
        {0x1F,0x04,0x04,0x04,0x04,0x04,0x04}  /* T */
    };
    static const u8 B16_X[6] = { 6u, 13u, 19u, 25u, 32u, 37u };

    gsp_clear(48u, 24u);
    /* Chamfered outer chrome housing */
    gsp_rect(48u, 24u, 3, 1, 42, 22, 2);
    gsp_rect(48u, 24u, 2, 2, 44, 20, 2);
    gsp_rect(48u, 24u, 1, 4, 46, 16, 2);
    /* Chrome bevel rim (top bright, bottom steel) */
    gsp_rect(48u, 24u, 3, 2, 42, 1, 13);
    gsp_rect(48u, 24u, 2, 3, 44, 1, 11);
    gsp_rect(48u, 24u, 3, 21, 42, 1, 4);
    gsp_rect(48u, 24u, 2, 20, 44, 1, 5);
    gsp_rect(48u, 24u, 2, 4, 1, 16, 11);
    gsp_rect(48u, 24u, 45, 4, 1, 16, 5);
    /* Deep cobalt-sapphire metallic face */
    gsp_rect(48u, 24u, 3, 4, 42, 16, 3);
    gsp_rect(48u, 24u, 4, 5, 40, 6, 4);
    gsp_rect(48u, 24u, 4, 11, 40, 4, 6);
    gsp_rect(48u, 24u, 4, 15, 40, 4, 3);
    /* Electric cyan racing stripes */
    gsp_rect(48u, 24u, 4, 5, 40, 1, 8);
    gsp_rect(48u, 24u, 4, 18, 40, 1, 7);
    /* Diagonal chrome gloss highlight bands */
    for (s16 y = 5; y < 18; y++) {
        s16 sx = (s16)(11 + (18 - y));
        gsp_px(48u, 24u, sx,     y, 7);
        gsp_px(48u, 24u, sx + 1, y, 8);
        gsp_px(48u, 24u, sx + 18, y, 7);
    }

    /* Sculpted "16-BIT" text with dark drop shadow + brushed metallic gradient */
    for (u8 g = 0u; g < 6u; g++) {
        for (u8 gy = 0u; gy < 7u; gy++) {
            u8 bits = B16_GLYPH[g][gy];
            for (u8 gx = 0u; gx < 5u; gx++) {
                if (bits & (1u << (4u - gx))) {
                    s16 px = (s16)(B16_X[g] + gx);
                    s16 py = (s16)(8u + gy);
                    u8 col = (gy < 2u) ? 15u : ((gy < 4u) ? 12u : ((gy < 6u) ? 11u : 9u));
                    gsp_px(48u, 24u, px + 1, py + 1, 2u);
                    gsp_px(48u, 24u, px,     py,     col);
                }
            }
        }
    }

    gen_upload_splash_rect(48u, 6u, 3u, VRAM_SPLASH_ART0);
}

/* Splash 2 Emblem: 32x32 (4x4 tile) Wrought-Iron Hearth Lantern (2 flickering flame frames) */
static void bake_gen_splash2_lantern(u8 frame, u16 dst_tile) {
    gsp_clear(32u, 32u);
    /* Soft warm amber lantern halo */
    gsp_rect(32u, 32u, 9,  8,  14, 16, 2);
    gsp_rect(32u, 32u, 7,  10, 18, 12, 2);
    gsp_rect(32u, 32u, 11, 10, 10, 12, 3);
    /* Top ring & wrought-iron hanging loop */
    gsp_rect(32u, 32u, 14, 1, 4, 1, 11);
    gsp_rect(32u, 32u, 13, 2, 1, 2, 9);
    gsp_rect(32u, 32u, 18, 2, 1, 2, 9);
    gsp_rect(32u, 32u, 14, 3, 4, 1, 8);
    /* Stepped iron hood & brass finial */
    gsp_rect(32u, 32u, 12, 4, 8, 2, 8);
    gsp_rect(32u, 32u, 13, 4, 4, 1, 11);
    gsp_rect(32u, 32u, 9,  6, 14, 2, 7);
    gsp_rect(32u, 32u, 10, 6, 8, 1, 10);
    gsp_rect(32u, 32u, 7,  8, 18, 2, 8);
    gsp_rect(32u, 32u, 8,  8, 12, 1, 11);
    /* Glass lantern chamber */
    gsp_rect(32u, 32u, 10, 10, 12, 14, 4);
    gsp_rect(32u, 32u, 11, 11, 10, 12, 5);
    /* Animated golden hearth flame */
    if (frame == 0u) {
        gsp_rect(32u, 32u, 15, 11, 2, 2, 12);
        gsp_rect(32u, 32u, 14, 13, 4, 3, 13);
        gsp_rect(32u, 32u, 13, 16, 6, 4, 14);
        gsp_rect(32u, 32u, 14, 17, 4, 3, 15);
        gsp_rect(32u, 32u, 14, 20, 4, 2, 13);
    } else {
        gsp_rect(32u, 32u, 14, 10, 2, 2, 12);
        gsp_rect(32u, 32u, 14, 12, 4, 3, 13);
        gsp_rect(32u, 32u, 13, 15, 6, 5, 14);
        gsp_rect(32u, 32u, 15, 16, 3, 4, 15);
        gsp_rect(32u, 32u, 14, 20, 4, 2, 12);
    }
    /* Wrought-iron side pillars & glass specular shine */
    gsp_rect(32u, 32u, 9,  10, 2, 14, 8);
    gsp_rect(32u, 32u, 21, 10, 2, 14, 7);
    gsp_px(32u, 32u, 10, 11, 11); gsp_px(32u, 32u, 10, 12, 11);
    gsp_px(32u, 32u, 12, 12, 15); gsp_px(32u, 32u, 12, 13, 14);
    /* Stepped iron pedestal base */
    gsp_rect(32u, 32u, 8,  24, 16, 2, 8);
    gsp_rect(32u, 32u, 9,  24, 10, 1, 11);
    gsp_rect(32u, 32u, 7,  26, 18, 2, 7);
    gsp_rect(32u, 32u, 9,  28, 14, 2, 6);
    gsp_rect(32u, 32u, 11, 28, 8,  1, 9);

    gen_upload_splash_rect(32u, 4u, 4u, dst_tile);
}

/* Splash 3 Emblem: 32x32 (4x4 tile) Gilded Ruby Heart-Ember & Twin Oak-Leaf Laurel Crest */
static void bake_gen_splash3_crest(void) {
    gsp_clear(32u, 32u);
    /* Twin emerald oak-leaf laurel arcs */
    for (s16 a = 0; a < 9; a++) {
        s16 lx = (s16)(4 + ((a < 4) ? (3 - a) : (a - 4)));
        s16 ly = (s16)(8 + a * 2);
        s16 rx = (s16)(27 - lx);
        gsp_rect(32u, 32u, lx,     ly, 3, 2, 3);
        gsp_px(32u, 32u,   lx + 1, ly, 4);
        gsp_rect(32u, 32u, rx - 2, ly, 3, 2, 3);
        gsp_px(32u, 32u,   rx - 1, ly, 4);
    }
    /* Golden ribbon tie at bottom */
    gsp_rect(32u, 32u, 11, 26, 10, 2, 10);
    gsp_rect(32u, 32u, 13, 25, 6,  2, 13);
    gsp_rect(32u, 32u, 15, 25, 2,  1, 15);
    /* Radiant golden top crown spark */
    gsp_rect(32u, 32u, 15, 2, 2, 5, 13);
    gsp_rect(32u, 32u, 13, 4, 6, 1, 13);
    gsp_rect(32u, 32u, 15, 3, 2, 2, 15);
    /* Gilded bezel around central Heart-Ember */
    gsp_rect(32u, 32u, 10, 8,  5,  3, 10);
    gsp_rect(32u, 32u, 17, 8,  5,  3, 10);
    gsp_rect(32u, 32u, 9,  10, 14, 6, 10);
    gsp_rect(32u, 32u, 10, 16, 12, 3, 10);
    gsp_rect(32u, 32u, 12, 19, 8,  2, 10);
    gsp_rect(32u, 32u, 14, 21, 4,  2, 10);
    gsp_rect(32u, 32u, 15, 23, 2,  1, 13);
    /* Faceted ruby crimson Heart-Ember core */
    gsp_rect(32u, 32u, 11, 9,  4,  3, 6);
    gsp_rect(32u, 32u, 17, 9,  4,  3, 6);
    gsp_rect(32u, 32u, 10, 11, 12, 5, 7);
    gsp_rect(32u, 32u, 11, 16, 10, 2, 6);
    gsp_rect(32u, 32u, 13, 18, 6,  2, 6);
    gsp_rect(32u, 32u, 15, 20, 2,  2, 5);
    /* Glowing inner ember heart + white gem glint */
    gsp_rect(32u, 32u, 12, 11, 3, 3, 8);
    gsp_rect(32u, 32u, 14, 13, 4, 3, 13);
    gsp_rect(32u, 32u, 15, 13, 2, 2, 15);
    gsp_px(32u, 32u, 12, 10, 15);
    gsp_px(32u, 32u, 13, 11, 14);

    gen_upload_splash_rect(32u, 4u, 4u, VRAM_SPLASH_ART0);
}

static void gen_splash_upload_pals_scaled(const u32 pal0[16], const u32 pal2[16], const u32 pal3[16], u8 level) {
    /* Persistent WRAM buffers required by SGDK DMA_QUEUE (stack buffers corrupt during VBlank!) */
    static u16 c0[16];
    static u16 c2[16];
    static u16 c3[16];
    for (u16 i = 0u; i < 16u; i++) {
        u32 rgb0 = pal0[i];
        u32 rgb2 = pal2[i];
        u32 rgb3 = pal3[i];
        if (level < 8u) {
            u32 r0 = (((rgb0 >> 16) & 0xFFu) * level) >> 3;
            u32 g0 = (((rgb0 >> 8)  & 0xFFu) * level) >> 3;
            u32 b0 = (( rgb0        & 0xFFu) * level) >> 3;
            u32 r2 = (((rgb2 >> 16) & 0xFFu) * level) >> 3;
            u32 g2 = (((rgb2 >> 8)  & 0xFFu) * level) >> 3;
            u32 b2 = (( rgb2        & 0xFFu) * level) >> 3;
            u32 r3 = (((rgb3 >> 16) & 0xFFu) * level) >> 3;
            u32 g3 = (((rgb3 >> 8)  & 0xFFu) * level) >> 3;
            u32 b3 = (( rgb3        & 0xFFu) * level) >> 3;
            rgb0 = (r0 << 16) | (g0 << 8) | b0;
            rgb2 = (r2 << 16) | (g2 << 8) | b2;
            rgb3 = (r3 << 16) | (g3 << 8) | b3;
        }
        c0[i] = hearth_rgb_to_genesis_bgr333(rgb0);
        c2[i] = hearth_rgb_to_genesis_bgr333(rgb2);
        c3[i] = hearth_rgb_to_genesis_bgr333(rgb3);
    }
    PAL_setColors(0,  c0, 16, DMA_QUEUE);
    PAL_setColors(32, c2, 16, DMA_QUEUE);
    PAL_setColors(48, c3, 16, DMA_QUEUE);
}

static void gen_splash_stamp_rule(u16 x, u16 y, u16 len) {
    for (u16 i = 0u; i < len; i++) {
        VDP_setTileMapXY(WINDOW, TILE_ATTR_FULL(PAL0, 1, 0, 0, VRAM_SPLASH_RULE),
                         (u16)(x + i), y);
    }
}

static void gen_splash_stamp_corners(u16 x0, u16 y0, u16 x1, u16 y1) {
    VDP_setTileMapXY(WINDOW, TILE_ATTR_FULL(PAL0, 1, 0, 0, VRAM_SPLASH_CORNER), x0, y0);
    VDP_setTileMapXY(WINDOW, TILE_ATTR_FULL(PAL0, 1, 0, 1, VRAM_SPLASH_CORNER), x1, y0);
    VDP_setTileMapXY(WINDOW, TILE_ATTR_FULL(PAL0, 1, 1, 0, VRAM_SPLASH_CORNER), x0, y1);
    VDP_setTileMapXY(WINDOW, TILE_ATTR_FULL(PAL0, 1, 1, 1, VRAM_SPLASH_CORNER), x1, y1);
}

static void run_genesis_boot_splashes(void) {
    static const u32 PAL_S1_ART[16] = {
        0x040814u, 0x040814u, 0x0E162Cu, 0x162C66u,
        0x224AA0u, 0x4C5C78u, 0x2862C8u, 0x3C9CE8u,
        0x7CE4FFu, 0x7A8CA8u, 0x5278B0u, 0xB8C8E0u,
        0xDCE8F8u, 0x8CC8FFu, 0xA8E0FFu, 0xFFFFFFu
    };
    static const u32 PAL_S1_TXT2[16] = {
        0x040814u, 0x040814u, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0xD8E8FCu
    };
    static const u32 PAL_S1_TXT3[16] = {
        0x040814u, 0x040814u, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0x7EE6FFu
    };

    static const u32 PAL_S2_ART[16] = {
        0x0A0810u, 0x0A0810u, 0x24160Eu, 0x422410u,
        0x582E12u, 0x783C14u, 0x262432u, 0x3A3848u,
        0x525064u, 0x706C82u, 0x9C7A46u, 0xC4B49Au,
        0xE86820u, 0xF8AE34u, 0xFFE27Au, 0xFFFBE0u
    };
    static const u32 PAL_S2_TXT2[16] = {
        0x0A0810u, 0x0A0810u, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0xF2E6D0u
    };
    static const u32 PAL_S2_TXT3[16] = {
        0x0A0810u, 0x0A0810u, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0xFFD060u
    };

    static const u32 PAL_S3_ART[16] = {
        0x0C0914u, 0x0C0914u, 0x1A3C26u, 0x2C7440u,
        0x58B464u, 0x6C1420u, 0xB42030u, 0xE23844u,
        0xFF7C64u, 0x8A6428u, 0xC8943Cu, 0xE0B858u,
        0xF2CE6Eu, 0xFFE488u, 0xFFF2B8u, 0xFFFFFFu
    };
    static const u32 PAL_S3_TXT2[16] = {
        0x0C0914u, 0x0C0914u, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0xF8EEDCu
    };
    static const u32 PAL_S3_TXT3[16] = {
        0x0C0914u, 0x0C0914u, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0xFFE27Au
    };

    u16 prev_pad = read_genesis_pad();
    u8 skipped = 0u;

    gen_vdp_begin_bulk();
    {
        u16 black[16];
        for (u16 i = 0u; i < 16u; i++) black[i] = 0u;
        PAL_setColors(0,  black, 16, CPU);
        PAL_setColors(32, black, 16, CPU);
        PAL_setColors(48, black, 16, CPU);
    }
    VDP_setBackgroundColor(0); /* PAL0[0] = dynamic splash backdrop */
    gen_clear_plane(BG_A);
    gen_clear_plane(BG_B);
    gen_clear_plane(WINDOW);
    VDP_setWindowHPos(FALSE, 0);
    VDP_setWindowFullScreen();
    gen_vdp_end_bulk();

    /* Upload splash decor tiles via VBlank DMA_QUEUE while CRAM is black */
    bake_gen_splash_decor_tiles();
    g_psg_vint_mode = 1u; /* VInt decays splash PSG chimes cleanly at 60Hz */

    for (u8 sp = 0u; sp < 3u && !skipped; sp++) {
        const u32 *p0 = (sp == 0u) ? PAL_S1_ART  : ((sp == 1u) ? PAL_S2_ART  : PAL_S3_ART);
        const u32 *p2 = (sp == 0u) ? PAL_S1_TXT2 : ((sp == 1u) ? PAL_S2_TXT2 : PAL_S3_TXT2);
        const u32 *p3 = (sp == 0u) ? PAL_S1_TXT3 : ((sp == 1u) ? PAL_S2_TXT3 : PAL_S3_TXT3);
        u16 total_frames = (sp == 0u) ? 112u : ((sp == 1u) ? 116u : 122u);

        /* Upload next splash emblem tiles via VBlank DMA_QUEUE while CRAM is black */
        if (sp == 0u) {
            bake_gen_splash1_badge();
        } else if (sp == 1u) {
            bake_gen_splash2_lantern(0u, VRAM_SPLASH_ART0);
            bake_gen_splash2_lantern(1u, VRAM_SPLASH_ART1);
        } else {
            bake_gen_splash3_crest();
        }

        /* Stamp next splash tilemap while CRAM is black & interrupts masked (zero flicker) */
        gen_vdp_begin_bulk();
        gen_clear_plane(WINDOW);
        if (sp == 0u) {
            gen_stamp_splash_rect(17u, 6u, 6u, 3u, VRAM_SPLASH_ART0);
            gen_splash_stamp_rule(9u, 11u, 22u);
            win_text(10u, 13u, PAL3, "Mega 16-Bit Edition");
            win_text(7u,  16u, PAL2, "High-Definition 320x224 VDP");
            win_text(6u,  18u, PAL2, "68000 CPU * SN76489 PSG Audio");
            win_text(10u, 24u, PAL2, "Press Start to Skip");
        } else if (sp == 1u) {
            gen_stamp_splash_rect(18u, 5u, 4u, 4u, VRAM_SPLASH_ART0);
            gen_splash_stamp_rule(8u, 11u, 24u);
            win_text(8u,  13u, PAL3, "Hearthworks Interactive");
            win_text(7u,  16u, PAL2, "16-Bit Storybook RPG Engine");
            win_text(14u, 18u, PAL2, "Build " HEARTH_VERSION_STR);
            win_text(10u, 24u, PAL2, "Press Start to Skip");
        } else {
            gen_splash_stamp_corners(4u, 3u, 35u, 22u);
            gen_stamp_splash_rect(18u, 5u, 4u, 4u, VRAM_SPLASH_ART0);
            gen_splash_stamp_rule(9u, 11u, 22u);
            win_text(13u, 13u, PAL3, "Project Hearth");
            win_text(5u,  16u, PAL2, "Tales of Alderbrook & Evertale");
            win_text(6u,  18u, PAL2, "A Handcrafted 16-Bit Journey");
            win_text(10u, 24u, PAL2, "Press Start to Skip");
        }
        gen_vdp_end_bulk();

        for (u16 f = 0u; f < total_frames; f++) {
            u16 pad = read_genesis_pad();
            u16 edge = (u16)(pad & (u16)(~prev_pad));
            prev_pad = pad;
            if (edge & (PAD_START | PAD_A | PAD_B)) {
                skipped = 1u;
                break;
            }

            /* Smooth 8-step hardware CRAM fade-in & fade-out */
            u8 lvl = 8u;
            if (f < 16u) {
                lvl = (u8)((f >> 1) + 1u);
                if (lvl > 8u) lvl = 8u;
            } else if (f >= (u16)(total_frames - 16u)) {
                u16 rem = (u16)(total_frames - 1u - f);
                lvl = (u8)(rem >> 1);
            }

            if (sp == 0u && lvl == 8u) {
                /* Classic Mega Drive chrome metallic sheen sweep across badge highlight indices */
                if ((f & 3u) == 0u) {
                    u32 p0_anim[16];
                    u8 phase = (u8)((f >> 2) & 7u);
                    for (u16 i = 0u; i < 16u; i++) p0_anim[i] = p0[i];
                    if (phase == 1u)      { p0_anim[11] = 0xFFFFFFu; p0_anim[8] = 0xB8F8FFu; }
                    else if (phase == 2u) { p0_anim[12] = 0xFFFFFFu; p0_anim[13] = 0xE8F8FFu; }
                    else if (phase == 3u) { p0_anim[7]  = 0x7CE4FFu; }
                    gen_splash_upload_pals_scaled(p0_anim, p2, p3, 8u);
                }
            } else if (f < 18u || f >= (u16)(total_frames - 17u)) {
                gen_splash_upload_pals_scaled(p0, p2, p3, lvl);
            }

            /* Twinkling stars / flickering lantern animation */
            if (sp == 0u) {
                if ((f & 15u) == 0u) {
                    u16 stA = ((f & 16u) != 0u) ? VRAM_SPLASH_STAR1 : VRAM_SPLASH_STAR0;
                    u16 stB = ((f & 16u) == 0u) ? VRAM_SPLASH_STAR1 : VRAM_SPLASH_STAR0;
                    VDP_setTileMapXY(WINDOW, TILE_ATTR_FULL(PAL0, 1, 0, 0, stA), 14u, 6u);
                    VDP_setTileMapXY(WINDOW, TILE_ATTR_FULL(PAL0, 1, 0, 0, stB), 25u, 8u);
                    VDP_setTileMapXY(WINDOW, TILE_ATTR_FULL(PAL0, 1, 0, 0, stB), 13u, 9u);
                    VDP_setTileMapXY(WINDOW, TILE_ATTR_FULL(PAL0, 1, 0, 0, stA), 26u, 5u);
                }
                /* Iconic bright 16-bit 4-note major arpeggio chime */
                if (f == 12u) psg_trigger_tone(0, 523u, 6, 4);
                if (f == 18u) psg_trigger_tone(1, 659u, 6, 4);
                if (f == 24u) psg_trigger_tone(2, 784u, 5, 5);
                if (f == 30u) psg_trigger_tone(0, 1047u, 5, 7);
            } else if (sp == 1u) {
                if ((f & 7u) == 0u) {
                    u16 ltile = ((f & 8u) != 0u) ? VRAM_SPLASH_ART1 : VRAM_SPLASH_ART0;
                    gen_stamp_splash_rect(18u, 5u, 4u, 4u, ltile);
                }
                /* Warm Hearth Lantern acoustic bell triad */
                if (f == 14u) psg_trigger_tone(0, 440u, 7, 5);
                if (f == 22u) psg_trigger_tone(1, 554u, 7, 5);
                if (f == 30u) psg_trigger_tone(2, 659u, 6, 6);
            } else {
                if ((f & 15u) == 0u) {
                    u16 stA = ((f & 16u) != 0u) ? VRAM_SPLASH_STAR1 : VRAM_SPLASH_STAR0;
                    u16 stB = ((f & 16u) == 0u) ? VRAM_SPLASH_STAR1 : VRAM_SPLASH_STAR0;
                    VDP_setTileMapXY(WINDOW, TILE_ATTR_FULL(PAL0, 1, 0, 0, stA), 15u, 5u);
                    VDP_setTileMapXY(WINDOW, TILE_ATTR_FULL(PAL0, 1, 0, 0, stB), 24u, 8u);
                }
                /* Storybook harp ascending sparkle */
                if (f == 12u) psg_trigger_tone(0, 392u, 7, 5);
                if (f == 19u) psg_trigger_tone(1, 494u, 7, 5);
                if (f == 26u) psg_trigger_tone(2, 587u, 6, 6);
                if (f == 33u) psg_trigger_tone(0, 784u, 6, 7);
            }

            SYS_doVBlankProcess();
        }

        /* Ensure screen is completely dark before staging the next VRAM DMA_QUEUE upload */
        gen_splash_upload_pals_scaled(p0, p2, p3, 0u);
        SYS_doVBlankProcess();

        /* Hide terrain & sprite DMA_QUEUE uploads cleanly inside the dark beats between splashes!
         * Interrupts & display remain ENABLED so SYS_doVBlankProcess() flushes every DMA chunk! */
        if (!skipped) {
            if (sp == 0u) {
                gen_run_boot_stage(1u); /* 399 Chrono terrain tiles + mote (7 VBlank frames) */
            } else if (sp == 1u) {
                gen_run_boot_stage(2u); /* Hardware sprites + env animations (11 VBlank frames) */
            }
        }
    }

    /* Silence splash PSG chimes & finish any remaining boot DMA stages if user skipped early */
    SYS_disableInts();
    g_psg_vint_mode = 0u;
    PSG_reset();
    for (u8 ch = 0u; ch < 4u; ch++) {
        g_psg_env[ch] = PSG_ENVELOPE_MIN;
        g_psg_cnt[ch] = 0u;
    }
    g_fm_track_id = 255u;
    SYS_enableInts();

    gen_run_boot_stage(2u);

    gen_vdp_begin_bulk();
    gen_clear_plane(WINDOW);
    g_win_layout = 255u;
    g_vista_vram_dirty = 1u; /* Splash artwork shared VRAM_VISTA_BASE -> always re-bake vista! */
    gen_vdp_end_bulk();
}

static void gen_reset_host_state(void) {
    /* SGDK's soft-reset entry (_reset_entry, hard_reset == FALSE) clears VDP VRAM via
     * VDP_init() WITHOUT re-initializing .bss/.data in 68000 WRAM. Explicitly reset every
     * mutable host cache/flag so RetroArch Restart, console RESET, and flashcart warm boots
     * always re-bake terrain tiles, sprites, atlas, and VDP/PSG state cleanly! */
    g_boot_stage = 0u;
    g_vdp_bulk_depth = 0u;
    g_port_hint_active = 0u;
    g_port_hint_pid = 0u;
    VDP_setHInterrupt(FALSE);
    SYS_setHIntCallback(NULL);
    hearth_memset(g_bgb_meta_used, 0, sizeof(g_bgb_meta_used));
    g_dma_edge_slot = 0u;
    g_dma_stage_base = 0u;
    g_dma_stage_cnt = 0u;
    g_last_rowan_key = 0xFFu;
    g_last_env_frame = 255u;
    g_atlas_baked = 0u;
    g_alder_atlas_baked = 0u;
    g_vista_vram_dirty = 1u;
    g_vista_has_castle = 255u;
    g_terrain_vram_dirty = 0u;
    gen_invalidate_globe_cache();
    g_last_cam_mx = -999;
    g_last_cam_my = -999;
    g_stream_pend_kind = 0u;
    g_stream_pend_coord = 0;
    g_stream_pend_start = 0;
    g_stream_pend_cnt = 0u;
    g_last_scene_mode = 255u;
    g_last_intro_scene = 255u;
    g_last_battle_biome = 255u;
    g_last_battle_tod = 255u;
    g_last_pal_id = 255u;
    g_last_pal3_mode = 255u;
    g_last_tod_phase = 0xFFFFu;
    g_last_outdoor_tod = 255u;
    g_last_portrait_id = 0u;
    g_last_map_rev = 255u;
    g_last_zone_id = 255u;
    g_cinema_pals_active = 0u;
    g_prev_cram_valid = 0u;
    hearth_memset(g_cram_target, 0, sizeof(g_cram_target));
    hearth_memset(g_cram_out, 0, sizeof(g_cram_out));
    g_fade_level = 15u;
    g_cram_dirty_black = 1u;
    g_gen_local_fade = 0u;
    g_gen_cram_white_lock = 0u;
    g_gen_title_phase = 255u;
    g_gen_title_glyphs_baked = 0u;
    g_gen_title_curtain_px = 32u;
    g_gen_title_reveal_bloom = 0u;
    g_gen_title_bloom_active = 0u;
    g_gen_title_bga_vofs = 0;
    g_gen_title_cur_y = 160;
    g_gen_title_menu_drawn = 0u;
    g_gen_title_ps_drawn = 0u;
    g_gen_title_pal2_valid = 0u;
    g_title_hint_active = 0u;
    g_title_hint_px = 0u;
    g_title_hint_cur = 0u;
    g_title_hint_stage = 0u;
    g_gen_title_zoom_active = 0u;
    g_gen_title_zoom_page = 0u;
    g_gen_title_zoom_step = 0u;
    g_gen_zoom_frame = 0u;
    g_gen_title_flash_w = 0u;
    g_win_layout = 255u;
    g_hud_tick = 0u;
    g_last_title_sig = 0xFFFFu;
    g_last_save_sig = 0xFFFFu;
    g_last_credits_sig = 0xFFFFu;
    g_last_atlas_sig = 0xFFFFu;
    g_last_dlg_sig = 0xFFFFu;
    g_last_dlg_ptr = NULL;
    g_port_pend_dirty = 0u;
    g_port_pend_enable = 0u;
    g_port_pend_pid = 0u;
    g_win_vpos_pend = 0u;
    g_last_hud_line[0] = '\0';
    g_psg_env[0] = PSG_ENVELOPE_MIN;
    g_psg_env[1] = PSG_ENVELOPE_MIN;
    g_psg_env[2] = PSG_ENVELOPE_MIN;
    g_psg_env[3] = PSG_ENVELOPE_MIN;
    g_psg_decay[0] = 4u;
    g_psg_decay[1] = 4u;
    g_psg_decay[2] = 2u;
    g_psg_decay[3] = 2u;
    g_psg_step[0] = 1u;
    g_psg_step[1] = 1u;
    g_psg_step[2] = 1u;
    g_psg_step[3] = 1u;
    g_psg_cnt[0] = 0u;
    g_psg_cnt[1] = 0u;
    g_psg_cnt[2] = 0u;
    g_psg_cnt[3] = 0u;
    g_psg_thud_hz = 0u;
    g_psg_thud_drop = 0u;
    g_psg_vortex_left = 0u;
    g_psg_title_whoosh_left = 0u;
    g_psg_ui_sfx_kind = 0u;
    g_psg_ui_sfx_tick = 0u;
    g_psg_last_nf = 255u;
    g_fm_main_busy = 0u;
    g_fm_ens_stage = 0u;
    g_fm_track_id = 255u;
    g_fm_step_idx = 0u;
    g_fm_ms3_acc = 0u;
    g_fm_echo_midi = GFM_REST;
    g_fm_timp_sweep = 0u;
    g_psg_vint_mode = 0u;
    g_psg_bgm_id = 0u;
}

int main(bool hard_reset) {
    (void)hard_reset;

    SYS_setVIntCallback(NULL);
    SYS_setVBlankCallback(NULL);
    gen_reset_host_state();
    DMA_clearQueue();

    /* Halt Z80 bus contention before initializing SN76489 PSG + Yamaha YM2612 FM hardware! */
    Z80_loadDriver(Z80_DRIVER_NULL, TRUE);
    PSG_reset();
    gen_audio_init_fm();
    SYS_setVIntCallback(gen_vint_main_cb);
    SYS_setVBlankCallback(gen_vblank_latch_cb);
    VDP_setScreenWidth320();
    VDP_setScreenHeight224();
    /* Explicitly lock 64x64 VDP table map (0xA800..0xFFFF) disjoint from tiles 16..1311 (0x0200..0xA3FF) */
    VDP_setPlaneSize(64, 64, TRUE);
    VDP_setHScrollTableAddress(0xA800);
    VDP_setSpriteListAddress(0xAC00);
    VDP_setWindowAddress(0xB000);
    VDP_setBGBAddress(0xC000);
    VDP_setBGAAddress(0xE000);
    VDP_setScrollingMode(HSCROLL_PLANE, VSCROLL_PLANE);
    VDP_resetSprites();

    /* Black CRAM cleanly before uploading UI + Font via VBlank DMA_QUEUE (~50ms) */
    gen_vdp_begin_bulk();
    {
        u16 black[16];
        for (u16 i = 0u; i < 16u; i++) black[i] = 0u;
        PAL_setColors(0,  black, 16, CPU);
        PAL_setColors(16, black, 16, CPU);
        PAL_setColors(32, black, 16, CPU);
        PAL_setColors(48, black, 16, CPU);
    }
    gen_clear_plane(BG_A);
    gen_clear_plane(BG_B);
    gen_clear_plane(WINDOW);
    gen_vdp_end_bulk();

    bake_ui_and_font_tiles();

    run_genesis_boot_splashes();

    /* Boot splashes end on pure black: lock CRAM fade at 15u so Title/Intro planes,
     * scroll offsets, and SAT sprites latch completely invisibly before smooth fade-in! */
    hearth_memset(g_cram_target, 0, sizeof(g_cram_target));
    hearth_memset(g_cram_out, 0, sizeof(g_cram_out));
    g_fade_level = 15u;
    g_cram_dirty_black = 1u;
    g_gen_local_fade = 0u;

    hearth_init(&g_hearth);
    gen_sram_load_all();
    gen_invalidate_globe_cache();
    g_hearth.tuning.ppu_mode = PPU_GENESIS_320x224;
    {
        /* Seed prev_pad so skipping boot splashes never leaks a button edge into Title/Opening Cinema */
        uint16_t init_pad = read_genesis_pad();
        g_hearth.prev_pad = init_pad;
        const HearthPpuPacket *boot_ppu = hearth_step_60hz(&g_hearth, init_pad);
        u8 boot_tpal3 = (g_hearth.mode == MODE_EXPLORE ||
                         g_hearth.mode == MODE_CUTSCENE || g_hearth.mode == MODE_SHOP ||
                         g_hearth.mode == MODE_FISHING) ? 1u : 0u;
        g_last_map_rev = g_hearth.map_revision;
        g_last_zone_id = g_hearth.zone_id;
        bake_genesis_zone_metas();
        gen_sync_world_monster_bank((u8)(g_hearth.zone_id == ZONE_EVERTALE_WORLD ? 1u : 0u));

        /* Pre-bake vista outside bulk lock if starting on an alpine exterior */
        if (g_hearth.mode != MODE_INTRO && g_hearth.mode != MODE_TITLE && !g_hearth.is_world_map &&
            boot_ppu->has_mountain_vista && (g_vista_vram_dirty || g_vista_has_castle != gen_want_vista_castle())) {
            bake_genesis_parallax_vista(gen_want_vista_castle());
        }

        if (g_hearth.mode == MODE_INTRO) {
            g_last_scene_mode = 2u;
            g_last_intro_scene = g_hearth.intro.scene;
            gen_vdp_begin_bulk();
            upload_palettes_to_cram();
            VDP_setBackgroundColor(33); /* PAL2[1] warm slate backdrop */
            gen_vdp_end_bulk();
            draw_intro_backdrop(g_hearth.intro.scene);
            gen_vdp_begin_bulk();
            update_window_ui(boot_ppu);
            gen_vdp_end_bulk();
        } else if (g_hearth.mode == MODE_TITLE && g_hearth.title_intro_tick < (u8)HEARTH_TITLE_INTRO_FLASH_PEAK) {
            /* Boot straight into 30fps double-buffered PROJECT HEARTH Crest Zoom-Back! */
            g_last_scene_mode = 3u;
            g_last_intro_scene = 255u;
            gen_enter_title_zoom();
            for (uint8_t si = 0u; si < boot_ppu->sfx_count; si++) {
                play_genesis_sfx(boot_ppu->sfx_queue[si]);
            }
            g_psg_bgm_id = boot_ppu->bgm_id;
            g_psg_vint_mode = 1u; /* Keep BGM silent until tick 120 while SFX decay runs at 60Hz! */
            SYS_doVBlankProcess();
        } else if (g_hearth.mode == MODE_TITLE) {
            /* Full-screen 320x224 45-color Split-World Title Key Art (Plate 23) framed by 32px H-Int curtains! */
            g_last_scene_mode = 3u;
            g_last_intro_scene = 255u;
            g_gen_title_curtain_px = 32u;
            g_gen_title_reveal_bloom = 0u;
            g_gen_title_bloom_active = 0u;
            g_gen_title_bga_vofs = 0;
            g_gen_title_cur_y = 160;
            g_gen_title_menu_drawn = 0u;
            g_gen_title_ps_drawn = 0u;
            gen_vdp_begin_bulk();
            upload_palettes_to_cram();
            VDP_setBackgroundColor(0); /* PAL0[0] pure black letterbox backdrop */
            gen_vdp_end_bulk();
            draw_intro_backdrop((u8)CG_TITLE_ROM_PLATE);
            gen_vdp_begin_bulk();
            update_window_ui(boot_ppu);
            gen_vdp_end_bulk();
            gen_set_title_curtain_hint(g_gen_title_curtain_px);
        } else {
            /* Atomic boot-to-title VDP setup: CRAM target, vista, viewport, scroll & WINDOW UI */
            gen_vdp_begin_bulk();
            upload_palettes_to_cram();
            VDP_setBackgroundColor(33); /* PAL2[1] warm slate backdrop */
            upload_zone_pal0_to_cram(boot_ppu->terrain_pal_id, boot_tpal3, boot_ppu->tod_phase,
                                     boot_ppu->has_outdoor_tod ? 1u : 0u, CPU);
            g_last_scene_mode = 0u;
            gen_clear_plane(BG_A);
            draw_full_world_viewport(boot_ppu->cam_x, boot_ppu->cam_y);
            VDP_setHorizontalScrollVSync(BG_A, (s16)(-boot_ppu->cam_x));
            VDP_setVerticalScrollVSync(BG_A,   (s16)( boot_ppu->cam_y));
            if (!g_hearth.is_world_map && boot_ppu->has_mountain_vista) {
                VDP_setHorizontalScrollVSync(BG_B, (s16)(-(boot_ppu->cam_x >> 2)));
                VDP_setVerticalScrollVSync(BG_B,   (s16)( (boot_ppu->cam_y >> 3)));
            } else {
                VDP_setHorizontalScrollVSync(BG_B, (s16)(-boot_ppu->cam_x));
                VDP_setVerticalScrollVSync(BG_B,   (s16)( boot_ppu->cam_y));
            }
            update_window_ui(boot_ppu);
            gen_vdp_end_bulk();
        }

        if (!g_gen_title_zoom_active) {
            render_sprites(boot_ppu);
            gen_apply_fade_level(15u, DMA_QUEUE);
            g_psg_bgm_id = boot_ppu->bgm_id;
            g_psg_vint_mode = 2u; /* Enable hardware-locked 60.00Hz VInt BGM & SFX decay */
            SYS_doVBlankProcess();
            g_gen_local_fade = 13u; /* Smoothly fade Title/Intro in from pure black on frame 1 */
        }
    }

    while (TRUE) {
        uint16_t pad = read_genesis_pad();
        const HearthPpuPacket *ppu = hearth_step_60hz(&g_hearth, pad);
        if (g_hearth.save_req_kind != (u8)SAVE_REQ_NONE) {
            gen_service_save_req();
            ppu = &g_hearth.ppu;
        }
        u8 scene_mode = (g_hearth.mode == MODE_INTRO) ? 2u
                      : (g_hearth.mode == MODE_TITLE || g_hearth.mode == MODE_CREDITS ||
                         (g_hearth.mode == MODE_SAVE_MENU && g_hearth.save_menu_return_mode == (u8)MODE_TITLE)) ? 3u
                      : (g_hearth.mode == MODE_BATTLE ||
                         g_hearth.mode == MODE_BATTLE_VICTORY ||
                         g_hearth.mode == MODE_BATTLE_DEFEAT) ? 1u : 0u;
        u8 map_changed = (g_hearth.map_revision != g_last_map_rev) ? 1u : 0u;
        u8 want_tpal3 = ((g_hearth.mode == MODE_EXPLORE ||
                          g_hearth.mode == MODE_CUTSCENE || g_hearth.mode == MODE_SHOP ||
                          g_hearth.mode == MODE_PAUSE_MENU || g_hearth.mode == MODE_FISHING ||
                          (g_hearth.mode == MODE_SAVE_MENU && g_hearth.save_menu_return_mode != (u8)MODE_TITLE)) &&
                         !g_hearth.atlas_open) ? 1u : 0u;
        u8 did_scene_transition = 0u;
        u8 did_full_transition = 0u;

        /* 1. Handle full scene/map transitions FIRST (fade to pure black -> VRAM DMA -> atomic bulk!) */
        if (scene_mode != g_last_scene_mode || map_changed ||
            (scene_mode == 2u && g_hearth.intro.scene != g_last_intro_scene) ||
            (scene_mode == 1u && (g_hearth.battle.biome != g_last_battle_biome ||
                                  g_hearth.time_of_day != g_last_battle_tod))) {
            u8 prev_scene = g_last_scene_mode;
            u8 prev_intro = g_last_intro_scene;
            u8 same_zone_edit = (u8)((map_changed && prev_scene == 0u && scene_mode == 0u &&
                                      g_hearth.zone_id == g_last_zone_id &&
                                      !g_hearth.is_world_map && g_win_layout != 7u) ? 1u : 0u);
            u8 is_anime_cel_swap = (u8)((prev_scene == 2u && scene_mode == 2u && !map_changed &&
                                         ((prev_intro == (u8)CG_PORTAL_REACH && g_hearth.intro.scene == (u8)CG_PORTAL_REACH_B) ||
                                          (prev_intro == (u8)CG_PORTAL_REACH_B && g_hearth.intro.scene == (u8)CG_PORTAL_STEP) ||
                                          (prev_intro == (u8)CG_PORTAL_STEP && g_hearth.intro.scene == (u8)CG_PORTAL_STEP_B) ||
                                          (prev_intro == (u8)CG_SHADOW_GRANDMA && g_hearth.intro.scene == (u8)CG_SHADOW_GRANDMA_B))) ? 1u : 0u);
            g_last_scene_mode = scene_mode;
            g_last_intro_scene = g_hearth.intro.scene;
            g_last_map_rev = g_hearth.map_revision;
            g_last_zone_id = g_hearth.zone_id;
            did_scene_transition = 1u;

            if (!same_zone_edit) {
                if (is_anime_cel_swap) {
                    /* Snappy Emerald Dragon-style anime cel cut: white-gold or violet lightning flash masks the 4-VBlank tile swap! */
                    u16 flash_pal[16];
                    u16 flash_col = (g_hearth.intro.scene == (u8)CG_SHADOW_GRANDMA_B) ? 0x0E8Eu : 0x0CEEu;
                    for (u8 fi = 0u; fi < 16u; fi++) flash_pal[fi] = flash_col;
                    VDP_setBackgroundColor(1);
                    PAL_setColors(0, flash_pal, 16, DMA_QUEUE);
                    PAL_setColors(16, flash_pal, 16, DMA_QUEUE);
                    PAL_setColors(48, flash_pal, 16, DMA_QUEUE);
                    SYS_doVBlankProcess();
                    g_gen_local_fade = 0u;
                } else {
                    did_full_transition = 1u;
                    /* Play immediate UI feedback SFX (e.g. pressing Start on Title New Game) BEFORE the fade-out! */
                    for (uint8_t si = 0u; si < ppu->sfx_count; si++) {
                        uint8_t s = ppu->sfx_queue[si];
                        if (s == SFX_CONFIRM || s == SFX_CURSOR || s == SFX_CANCEL) {
                            play_genesis_sfx(s);
                        }
                    }
                    /* Guarantee 100% pure-black CRAM BEFORE touching any VRAM, planes, scroll, or SAT!
                     * Portal warps & natural cinema beats are already at fade=15 (0 extra frames);
                     * direct switches (Title/Battle/Atlas/Skip) smoothly fade the old screen to black! */
                    gen_fade_out_now();
                }

                /* Keep 60Hz YM2612 BGM playing seamlessly across doors, area transitions & cutscene slides
                 * (heavy VRAM transfers already stream via VBlank DMA_QUEUE with VInt enabled!). */
                g_psg_bgm_id = ppu->bgm_id;
            }

            if (map_changed && !(same_zone_edit && g_hearth.has_dirty_tile)) {
                gen_invalidate_globe_cache();
                bake_genesis_zone_metas();
            }
            if (!same_zone_edit && scene_mode == 0u) {
                gen_sync_world_monster_bank((u8)(g_hearth.zone_id == ZONE_EVERTALE_WORLD ? 1u : 0u));
            } else if (scene_mode == 1u) {
                u8 bi, want_world_mons = 0u, need_local_slot = 0u;
                for (bi = 0u; bi < g_hearth.battle.enemy_count; bi++) {
                    u8 es = g_hearth.battle.enemies[bi].sprite_id;
                    if (es >= SPR_ENEMY_CORAL_CRAB && es <= SPR_ENEMY_KRAKEN) want_world_mons = 1u;
                    if (es == SPR_BOSS_BRIAR || es == SPR_NPC_SHADOW_GRAN || es == SPR_ENEMY_RAT ||
                        es == SPR_BOSS_MUCKMAW || es == SPR_BOSS_IRONFANG) need_local_slot = 1u;
                }
                for (bi = 0u; bi < g_hearth.party_count && bi < HEARTH_MAX_PARTY; bi++) {
                    u8 ps = g_hearth.party[bi].sprite_id;
                    if (ps >= SPR_ENEMY_CORAL_CRAB && ps <= SPR_ENEMY_KRAKEN) want_world_mons = 1u;
                }
                if (need_local_slot) want_world_mons = 0u;
                gen_sync_world_monster_bank(want_world_mons);
            }
            if ((prev_scene != 0u && scene_mode != prev_scene) ||
                (scene_mode != 2u && scene_mode != 3u && g_terrain_vram_dirty)) {
                /* Clear visible planes, WINDOW & SAT sprites BEFORE any multi-VBlank VRAM DMA
                 * (terrain/vista/battle reload) so overwritten CG/Battle tiles never show as artifacts! */
                gen_vdp_begin_bulk();
                gen_clear_plane(BG_A);
                gen_clear_plane(BG_B);
                gen_clear_plane(WINDOW);
                g_win_layout = 255u;
                VDP_setSpriteFull(0, -32, -32, SPRITE_SIZE(1, 1), 0, 0);
                VDP_updateSprites(1, CPU);
                gen_vdp_end_bulk();
            }
            if (scene_mode != 2u && scene_mode != 3u && g_terrain_vram_dirty) {
                bake_bg_terrain_tiles();
                g_terrain_vram_dirty = 0u;
            }
            if (scene_mode == 2u) {
                g_last_pal_id = 255u; /* Force zone PAL0+PAL3 restore upon leaving cinema */
                g_last_pal3_mode = 255u;
                g_prev_cram_valid = 0u;
                draw_intro_backdrop(g_hearth.intro.scene);
                gen_vdp_begin_bulk();
                if (is_anime_cel_swap) {
                    VDP_setBackgroundColor(32); /* Restore matte navy backdrop after white-gold cel-swap flash */
                } else {
                    VDP_setBackgroundColor(33);
                }
                VDP_setSpriteFull(0, -32, -32, SPRITE_SIZE(1, 1), 0, 0);
                VDP_updateSprites(1, CPU);
                update_window_ui(ppu);
                gen_vdp_end_bulk();
            } else if (scene_mode == 3u) {
                g_last_pal_id = 255u;
                g_last_pal3_mode = 255u;
                g_prev_cram_valid = 0u;
                g_gen_title_curtain_px = (u8)((g_hearth.mode == MODE_TITLE &&
                                               g_hearth.title_phase == (u8)TITLE_PHASE_PRESS_START) ? 32u : 0u);
                g_gen_title_reveal_bloom = 0u;
                g_gen_title_bloom_active = 0u;
                g_gen_title_bga_vofs = 0;
                g_gen_title_cur_y = (s16)(160 + (s16)g_hearth.title_cursor * 8);
                g_gen_title_menu_drawn = 0u;
                g_gen_title_ps_drawn = 0u;
                draw_intro_backdrop((u8)CG_TITLE_ROM_PLATE);
                gen_vdp_begin_bulk();
                VDP_setBackgroundColor(0); /* PAL0[0] pure black letterbox backdrop */
                VDP_setSpriteFull(0, -32, -32, SPRITE_SIZE(1, 1), 0, 0);
                VDP_updateSprites(1, CPU);
                update_window_ui(ppu);
                gen_vdp_end_bulk();
                gen_set_title_curtain_hint(g_gen_title_curtain_px);
            } else if (scene_mode == 1u) {
                g_last_battle_biome = g_hearth.battle.biome;
                g_last_battle_tod   = g_hearth.time_of_day;
                if (g_cinema_pals_active) {
                    gen_vdp_begin_bulk();
                    upload_palettes_to_cram();
                    g_cinema_pals_active = 0u;
                    gen_vdp_end_bulk();
                }
                draw_battle_backdrop(g_hearth.battle.biome, g_hearth.time_of_day);
                gen_vdp_begin_bulk();
                VDP_setBackgroundColor(33);
                VDP_setSpriteFull(0, -32, -32, SPRITE_SIZE(1, 1), 0, 0);
                VDP_updateSprites(1, CPU);
                update_window_ui(ppu);
                gen_vdp_end_bulk();
            } else if (same_zone_edit && g_hearth.has_dirty_tile) {
                /* O(1) zero-pause single-tile patch (fluid 60fps shrine lantern ignition!) */
                patch_genesis_single_tile((u16)g_hearth.dirty_tx, (u16)g_hearth.dirty_ty);
                g_hearth.has_dirty_tile = false;
            } else if (same_zone_edit) {
                /* Seamless in-place tile update (VInt stays unmasked -> zero audio stutter!) */
                VDP_waitDMACompletion();
                draw_full_world_viewport(ppu->cam_x, ppu->cam_y);
                VDP_setAutoInc(2);
            } else {
                if (!g_hearth.is_world_map && ppu->has_mountain_vista &&
                    (g_vista_vram_dirty || g_vista_has_castle != gen_want_vista_castle())) {
                    bake_genesis_parallax_vista(gen_want_vista_castle());
                }
                gen_vdp_begin_bulk();
                if (hearth_zone_is_alderbrook(g_hearth.zone_id) && !g_alder_atlas_baked) {
                    /* Pre-load 181-tile Alderbrook Atlas into disjoint VRAM 1060..1240 while display is blanked! */
                    VDP_loadTileData(GEN_ALDER_ATLAS_TILES, VRAM_ALDER_ATLAS_BASE, GEN_ALDER_ATLAS_TILE_COUNT, CPU);
                    g_alder_atlas_baked = 1u;
                    g_atlas_baked = 0u;
                }
                if (g_cinema_pals_active) {
                    upload_palettes_to_cram();
                    g_cinema_pals_active = 0u;
                }
                VDP_setBackgroundColor(33);
                upload_zone_pal0_to_cram(ppu->terrain_pal_id, want_tpal3, ppu->tod_phase,
                                         ppu->has_outdoor_tod ? 1u : 0u, CPU);
                if (prev_scene != 0u) {
                    gen_clear_plane(BG_A);
                }
                VDP_setSpriteFull(0, -32, -32, SPRITE_SIZE(1, 1), 0, 0);
                VDP_updateSprites(1, CPU);
                draw_full_world_viewport(ppu->cam_x, ppu->cam_y);
                g_last_env_frame = 255u;
                update_window_ui(ppu);
                gen_vdp_end_bulk();
            }
        }

        /* 2. Fast ROM DMA reload of World / Alderbrook Atlas only if evicted from VRAM */
        if (g_hearth.atlas_open) {
            if (hearth_zone_is_alderbrook(g_hearth.zone_id)) {
                if (!g_alder_atlas_baked) {
                    bake_genesis_atlas_bitmap(1u);
                }
            } else if (!g_atlas_baked) {
                if (!g_hearth.is_world_map && ppu->has_mountain_vista) {
                    gen_vdp_begin_bulk();
                    VDP_fillTileMapRect(WINDOW, TILE_ATTR_FULL(PAL2, 1, 0, 0, VRAM_UI_BASE + GUI_FILL), 0, 0, 40, 28);
                    VDP_setWindowHPos(FALSE, 0);
                    VDP_setWindowFullScreen();
                    gen_vdp_end_bulk();
                }
                bake_genesis_atlas_bitmap(0u);
            }
        }

        /* 2b. Restore Alpine Parallax Vista tiles outside bulk lock if World Atlas or Pause Menu just closed */
        if (!did_scene_transition && scene_mode == 0u && !g_hearth.atlas_open &&
            g_hearth.mode != MODE_PAUSE_MENU &&
            (g_vista_vram_dirty || g_vista_has_castle != gen_want_vista_castle()) &&
            !g_hearth.is_world_map && ppu->has_mountain_vista) {
            if (g_win_layout == 7u || g_win_layout == 11u) {
                gen_vdp_begin_bulk();
                VDP_fillTileMapRect(WINDOW, TILE_ATTR_FULL(PAL2, 1, 0, 0, VRAM_UI_BASE + GUI_FILL), 8, 3, 24, 16);
                gen_vdp_end_bulk();
            }
            bake_genesis_parallax_vista(gen_want_vista_castle());
            gen_vdp_begin_bulk();
            draw_genesis_parallax_vista();
            gen_vdp_end_bulk();
        }

        /* 3. Incremental VBlank DMA_QUEUE palette updates (smooth 1024-step outdoor TOD / atlas close) */
        if (scene_mode == 0u && !g_hearth.atlas_open && g_hearth.mode != MODE_PAUSE_MENU &&
            (ppu->terrain_pal_id != g_last_pal_id || want_tpal3 != g_last_pal3_mode ||
             (ppu->has_outdoor_tod ? 1u : 0u) != g_last_outdoor_tod ||
             (ppu->has_outdoor_tod && ppu->tod_phase != g_last_tod_phase))) {
            upload_zone_pal0_to_cram(ppu->terrain_pal_id, want_tpal3, ppu->tod_phase,
                                     ppu->has_outdoor_tod ? 1u : 0u, DMA_QUEUE);
        }

        /* 4. Per-frame incremental scrolling, environmental animations & VSync scroll latch */
        if (scene_mode == 0u) {
            if (g_hearth.mode == MODE_PAUSE_MENU) {
                /* 60fps silky-smooth diagonal hardware parallax scroll of the PROJECT HEARTH watermark on BG_B */
                u16 mt = g_hearth.menu.anim_tick;
                VDP_setHorizontalScrollVSync(BG_A, 0);
                VDP_setVerticalScrollVSync(BG_A,   0);
                VDP_setHorizontalScrollVSync(BG_B, (s16)(mt >> 1));
                VDP_setVerticalScrollVSync(BG_B,   (s16)(-(s16)((mt * 3u) >> 3)));
            } else {
                stream_world_viewport(ppu->cam_x, ppu->cam_y);
                if (g_hearth.mode != MODE_TITLE && !g_hearth.atlas_open) {
                    tick_env_animations(g_hearth.frame_count);
                }
                /* VSync scroll updates latch atomically in VBlank -> 0% screen tearing */
                VDP_setHorizontalScrollVSync(BG_A, (s16)(-(ppu->cam_x - ppu->shake_x)));
                VDP_setVerticalScrollVSync(BG_A,   (s16)( (ppu->cam_y - ppu->shake_y)));
                if (!g_hearth.is_world_map && ppu->has_mountain_vista) {
                    /* True 60fps Hardware Parallax Alpine Mountain Vista on BG_B */
                    VDP_setHorizontalScrollVSync(BG_B, (s16)(-((ppu->cam_x >> 2) - ppu->shake_x)));
                    VDP_setVerticalScrollVSync(BG_B,   (s16)( ((ppu->cam_y >> 3) - ppu->shake_y)));
                } else {
                    VDP_setHorizontalScrollVSync(BG_B, (s16)(-(ppu->cam_x - ppu->shake_x)));
                    VDP_setVerticalScrollVSync(BG_B,   (s16)( (ppu->cam_y - ppu->shake_y)));
                }
            }
        } else if (scene_mode == 2u) {
            if (g_hearth.intro.scene == (u8)CG_PORTAL_VORTEX) {
                u16 pt = g_hearth.intro.plate_timer;
                s16 sway_x = (s16)((HEARTH_SIN64[(pt >> 1) & 63u] * 14) >> 7);
                s16 sway_y = (s16)((HEARTH_SIN64[((pt >> 1) + 16u) & 63u] * 10) >> 7);
                tick_genesis_mode7_vortex(pt);
                VDP_setHorizontalScrollVSync(BG_A, (s16)(sway_x + ppu->shake_x));
                VDP_setVerticalScrollVSync(BG_A,   (s16)(sway_y + ppu->shake_y));
                VDP_setHorizontalScrollVSync(BG_B, (s16)(-(s16)(pt * 3u)));
                VDP_setVerticalScrollVSync(BG_B,   (s16)( (s16)(pt * 2u)));
            } else {
                VDP_setHorizontalScrollVSync(BG_A, (s16)ppu->shake_x);
                VDP_setVerticalScrollVSync(BG_A,   (s16)ppu->shake_y);
            }
        } else if (scene_mode == 3u) {
            if (g_gen_title_zoom_active) {
                if (g_hearth.mode == MODE_TITLE &&
                    g_hearth.title_intro_tick < (u8)HEARTH_TITLE_INTRO_FLASH_PEAK) {
                    gen_step_title_zoom_frame(g_hearth.title_intro_tick);
                } else {
                    /* Single-frame peak-white bulk handoff (~7ms while Display OFF shows solid 0x0EEE CRAM[0]!):
                     * Eliminates the 11-frame blocking DMA hitch, double Display OFF/ON toggle, and mid-frame flicker! */
                    u8 keep_w = (u8)((g_hearth.mode == MODE_TITLE &&
                                      g_hearth.title_intro_tick < (u8)HEARTH_TITLE_INTRO_FLASH_END) ? 1u : 0u);
                    const uint16_t *mp = CINEMA_ROM_MAP_PTRS[CG_TITLE_ROM_PLATE];
                    const uint32_t *tp = CINEMA_GEN_TILE_PTRS[CG_TITLE_ROM_PLATE];
                    u16 cnt = CINEMA_ROM_TILE_COUNTS[CG_TITLE_ROM_PLATE];
                    u16 bank0 = (cnt > VRAM_BG_CAPACITY) ? VRAM_BG_CAPACITY : cnt;

                    if (keep_w) {
                        static const u16 WHITE_PAL16[16] = {
                            0x0EEEu,0x0EEEu,0x0EEEu,0x0EEEu,0x0EEEu,0x0EEEu,0x0EEEu,0x0EEEu,
                            0x0EEEu,0x0EEEu,0x0EEEu,0x0EEEu,0x0EEEu,0x0EEEu,0x0EEEu,0x0EEEu
                        };
                        g_gen_cram_white_lock = 1u;
                        PAL_setColors(0,  WHITE_PAL16, 16, DMA_QUEUE);
                        PAL_setColors(16, WHITE_PAL16, 16, DMA_QUEUE);
                        PAL_setColors(32, WHITE_PAL16, 16, DMA_QUEUE);
                        PAL_setColors(48, WHITE_PAL16, 16, DMA_QUEUE);
                        SYS_doVBlankProcess();
                    }
                    g_gen_title_curtain_px = (u8)((g_hearth.mode == MODE_TITLE &&
                                                   g_hearth.title_phase == (u8)TITLE_PHASE_PRESS_START) ? 32u : 0u);
                    g_gen_title_reveal_bloom = 0u;
                    g_gen_title_bloom_active = 0u;
                    g_gen_title_bga_vofs = 0;
                    g_gen_title_cur_y = (s16)(160 + (s16)g_hearth.title_cursor * 8);
                    g_gen_title_menu_drawn = 0u;
                    g_gen_title_ps_drawn = 0u;
                    g_gen_title_phase = 255u;
                    g_win_layout = 255u;
                    g_terrain_vram_dirty = 1u;
                    g_vista_vram_dirty = 1u;
                    g_atlas_baked = 0u;
                    g_alder_atlas_baked = 0u;
                    g_cinema_pals_active = 1u;

                    gen_vdp_begin_bulk();
                    gen_clear_plane(BG_B);
                    gen_clear_plane(BG_A);
                    gen_upload_rom_tiles_bulk(tp, VRAM_BG_BASE, bank0);
                    if (cnt > VRAM_BG_CAPACITY) {
                        gen_upload_rom_tiles_bulk(tp + (u32)VRAM_BG_CAPACITY * 8u, VRAM_CG_BASE,
                                                  (u16)(cnt - VRAM_BG_CAPACITY));
                    }
                    gen_set_cram_target(0,  CINEMA_ROM_PALS[CG_TITLE_ROM_PLATE][0], 16, CPU);
                    gen_set_cram_target(16, CINEMA_ROM_PALS[CG_TITLE_ROM_PLATE][1], 16, CPU);
                    gen_set_cram_target(48, CINEMA_ROM_PALS[CG_TITLE_ROM_PLATE][2], 16, CPU);
                    hearth_memset(g_ui_stage, 0, sizeof(g_ui_stage));
                    for (u16 ty = 0u; ty < (u16)TITLE_ROM_TH; ty++) {
                        u16 *dst = &g_ui_stage[ty << 6];
                        for (u16 tx = 0u; tx < (u16)TITLE_ROM_TW; tx++) {
                            u16 w = mp[(u16)(ty * (u16)TITLE_ROM_TW + tx)];
                            u16 pal_slot = (u16)((w >> 13) & 3u);
                            u16 vf = (u16)((w >> 12) & 1u);
                            u16 hf = (u16)((w >> 11) & 1u);
                            u16 tid = (u16)(w & 0x07FFu);
                            u16 vram_tid = (tid < VRAM_BG_CAPACITY)
                                ? (u16)(VRAM_BG_BASE + tid)
                                : (u16)(VRAM_CG_BASE + (u16)(tid - VRAM_BG_CAPACITY));
                            dst[tx] = (u16)TILE_ATTR_FULL(pal_slot, 0, vf, hf, vram_tid);
                        }
                    }
                    VDP_setTileMapData(GEN_VDP_BGA_ADDR, g_ui_stage, 0u, (u16)(28u * 64u), 2u, CPU);
                    VDP_setTileMapData(GEN_VDP_BGA_ADDR, &g_ui_stage[27u << 6], (u16)(28u * 64u), 64u, 2u, CPU);
                    VDP_setTileMapData(GEN_VDP_BGA_ADDR, &g_ui_stage[27u << 6], (u16)(29u * 64u), 64u, 2u, CPU);
                    VDP_setTileMapData(GEN_VDP_BGA_ADDR, &g_ui_stage[0u],       (u16)(30u * 64u), 64u, 2u, CPU);
                    VDP_setTileMapData(GEN_VDP_BGA_ADDR, &g_ui_stage[0u],       (u16)(31u * 64u), 64u, 2u, CPU);
                    VDP_setBackgroundColor(0);
                    VDP_setHorizontalScroll(BG_A, 0);
                    VDP_setVerticalScroll(BG_A, 0);
                    VDP_setHorizontalScrollVSync(BG_A, 0);
                    VDP_setVerticalScrollVSync(BG_A, 0);
                    VDP_setHorizontalScrollVSync(BG_B, 0);
                    VDP_setVerticalScrollVSync(BG_B, 0);
                    VDP_setSpriteFull(0, -32, -32, SPRITE_SIZE(1, 1), 0, 0);
                    VDP_updateSprites(1, CPU);
                    update_window_ui(ppu);
                    gen_vdp_end_bulk();

                    g_gen_cram_white_lock = 0u;
                    g_gen_title_zoom_active = 0u;
                    g_gen_title_flash_w = keep_w ? 7u : 0u;
                    if (!keep_w) {
                        gen_apply_title_white_flash(0u, DMA_QUEUE);
                    }
                    gen_set_title_curtain_hint(g_gen_title_curtain_px);
                }
            } else {
                if (!did_scene_transition) {
                    update_window_ui(ppu);
                    gen_step_title_anim();
                    if (g_gen_title_curtain_px == 0u && !g_gen_title_menu_drawn &&
                        g_hearth.mode == MODE_TITLE &&
                        g_hearth.title_phase != (u8)TITLE_PHASE_PRESS_START) {
                        update_window_ui(ppu);
                    }
                }
                VDP_setHorizontalScrollVSync(BG_A, (s16)ppu->shake_x);
                VDP_setVerticalScrollVSync(BG_A,   (s16)(ppu->shake_y + g_gen_title_bga_vofs));
                VDP_setHorizontalScrollVSync(BG_B, 0);
                VDP_setVerticalScrollVSync(BG_B,   0);
            }
        } else {
            if (g_title_hint_active) {
                gen_set_title_curtain_hint(0u);
            }
            VDP_setHorizontalScrollVSync(BG_A, (s16)ppu->shake_x);
            VDP_setVerticalScrollVSync(BG_A,   (s16)ppu->shake_y);
            VDP_setHorizontalScrollVSync(BG_B, 0);
            VDP_setVerticalScrollVSync(BG_B,   0);
        }

        if (!did_scene_transition && scene_mode != 3u) {
            update_window_ui(ppu);
        }
        if (!g_gen_title_zoom_active) {
            render_sprites(ppu);
        }

        /* 5. Hardware CRAM Fade-to-Black / Fade-from-Black synchronization */
        if (did_full_transition) {
            /* Hold pure-black CRAM across this transition VBlank so VSync scroll, SAT sprites,
             * and animated VRAM tiles latch completely invisibly before fading in next frame! */
            if (ppu->fade_level < 13u) {
                g_gen_local_fade = 13u;
            }
            gen_apply_fade_level(15u, DMA_QUEUE);
        } else if (!g_gen_title_zoom_active) {
            u8 eff_fade = (ppu->fade_level > g_gen_local_fade) ? ppu->fade_level : g_gen_local_fade;
            gen_apply_fade_level(eff_fade, DMA_QUEUE);
            if (g_gen_local_fade > 0u) {
                g_gen_local_fade = (g_gen_local_fade >= 2u) ? (u8)(g_gen_local_fade - 2u) : 0u;
            }
        }

        for (uint8_t i = 0; i < ppu->sfx_count; i++) {
            uint8_t s = ppu->sfx_queue[i];
            if (did_full_transition && (s == SFX_CONFIRM || s == SFX_CURSOR || s == SFX_CANCEL)) {
                continue;
            }
            play_genesis_sfx(s);
        }
        g_psg_bgm_id = ppu->bgm_id;
        if (g_hearth.mode == MODE_TITLE && g_hearth.title_intro_tick < (u8)HEARTH_TITLE_INTRO_DONE) {
            g_psg_vint_mode = 1u; /* Keep Title BGM silent during Rayearth-style crest zoom & chime! */
        } else {
            g_psg_vint_mode = 2u;
        }

        SYS_doVBlankProcess();
    }

    return 0;
}
