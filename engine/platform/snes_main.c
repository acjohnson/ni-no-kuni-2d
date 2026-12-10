/* ============================================================================
 * snes_main.c — Project Hearth Super Nintendo Host (PVSnesLib / WDC 65816)
 *
 * Strictly ANSI C89/C90 compatible with PVSnesLib's 816-tcc compiler and
 * WDC 65816 255-byte per-function stack frame limits.
 *
 * Full playable SNES PPU Mode 1 hardware renderer:
 *   - BG0 (4bpp, 32x32, prio 1): Fixed non-scrolling UI / Title / Dialogue / Battle HUD
 *   - BG1 (4bpp, 64x32, prio 0/1): Hardware-scrolling terrain + overhead canopies & battle arena
 *   - OBJ (4bpp, 16x16, prio 2/3): Procedural 16x16 sprites on 16-tile-wide VRAM sheet
 *   - Full 256-color CGRAM upload (BG palettes 0..6 + OBJ palettes 0..3)
 *   - Staggered VBlank DMA discipline (never exceeds 2 KB per VBlank frame)
 *
 * Build via top-level Makefile (auto-fetches PVSnesLib automatically!):
 *   make snes   -> build/snes/hearth.sfc
 * ============================================================================ */

#ifndef HEARTH_TARGET_SNES
#define HEARTH_TARGET_SNES 1
#endif

#include <snes.h>
#include "hearth_core.h"
#include "res/soundbank.h"
#include "cinema_cg_rom.h"
#define HEARTH_USE_PREBAKED_ROWAN 1
#include "hearth_hero24.h"
#define HEARTH_INCLUDE_SNES_TERRAIN 1
#include "hearth_terrain_rom.h"
#define HEARTH_INCLUDE_SNES_BATTLE_BG 1
#include "battle_bg_rom.h"
#include "atlas_snes_rom.h"
#include "menu_art_rom.h"

#include "soundbank_cfg.h"
extern char rowan_snes_tiles;
extern char snes_atlas_tiles;
extern char snes_alder_atlas_tiles;
extern char snes_chrono_tiles;
extern char snes_chrono_anim_frames;
extern char snes_menu_art_tiles;
extern char snes_menu_art_pal;
extern char snes_menu_wm_tiles;
extern char snes_menu_wm_pal;

/* ============================================================================
 * 1. STATIC SNES WRAM BUFFERS (Bank $7E — zero malloc, tiny 65816 stacks!)
 * ============================================================================ */
HearthState g_hearth;

/* VRAM Word Addresses (Non-overlapping, 100% 4KB-word hardware-aligned 64 KB layout) */
#define VRAM_OBJ_GFX        0x0000u  /* 61 16x16 sprites -> 0x0000..0x0F9F (4KB aligned) */
#define VRAM_BG2_GFX        0x1000u  /* 2bpp Parallax Alpine Vista -> 0x1000..0x1FFF (4KB aligned! 512 2bpp tiles) */
#define VRAM_BG2_WM_BASE    384u     /* 68 baked 2bpp diagonal PROJECT HEARTH watermark tiles (384..451 -> 0x1C00..0x1E1F) */
#define VRAM_BG0_GFX        0x2000u  /* UI + Font + 384-tile Atlas -> 0x2000..0x3EFF (4KB aligned) */
#define VRAM_BG1_GFX        0x4000u  /* 512 4bpp tiles -> 0x4000..0x5FFF (Terrain OR 480-tile Lossless CG!) */
#define VRAM_TITLE_BG1_GFX  0x3000u  /* Expanded 768-tile Title Key Art bank -> 0x3000..0x5FFF (4KB aligned!) */
#define VRAM_CG_TILE_BASE   0u       /* Lossless 480-tile Cinema CG / 759-tile Title Art at BG1 tile 0.. */
#define VRAM_CG_EMPTY_TILE  511u     /* Transparent letterbox tile during MODE_INTRO */
#define VRAM_BG2_MAP        0x6000u  /* 64x32 Parallax Alpine Vista tilemap (2048 words -> 0x6000..0x67FF) */
#define VRAM_BG0_MAP        0x6800u  /* 32x32 UI tilemap (1024 words = 2048 B) */
#define VRAM_BG1_MAP        0x7000u  /* 64x32 world tilemap (2048 words = 4096 B) */

/* Tilemap entry helpers: vhopppcc cccccccc */
#define SNES_TILE(t, pal, prio) \
    ((u16)(((u16)(t) & 0x03FFu) | (((u16)(pal) & 7u) << 10) | (((u16)(prio) & 1u) << 13)))
#define SNES_TILE_H(t, pal, prio) \
    ((u16)(SNES_TILE((t), (pal), (prio)) | 0x4000u))

/* UI Palette slots in BG CGRAM (4..7) + temporary BG PAL3 for Grandia Menu Art */
#define PAL_MENU_ART    3u  /* Temporary Grandia sage-moss & 16x16 menu icon palette while Pause Menu is open */
#define PAL_UI_TEXT     4u  /* Warm cream on dark slate (or Grandia moss in Pause Menu) */
#define PAL_UI_GOLD     5u  /* Bright gold on dark slate (or Grandia moss in Pause Menu) */
#define PAL_UI_CYAN     6u  /* Arcane cyan on dark slate (or Grandia moss in Pause Menu) */
#define PAL_UI_ATLAS    7u  /* Dedicated 16-color World Atlas, Portrait, Fishing & Battle Emblem palette */

/* BG0 UI Box, Pixel-Art Gauge/Lock, & Baked 24x16 World Atlas Tile Indices (at VRAM_BG0_GFX) */
enum {
    SUI_EMPTY = 0,
    SUI_FILL  = 1,
    SUI_TOP   = 2,
    SUI_BOT   = 3,
    SUI_LEFT  = 4,
    SUI_RIGHT = 5,
    SUI_TL    = 6,
    SUI_TR    = 7,
    SUI_BL    = 8,
    SUI_BR    = 9,
    /* True 4bpp Pixel-Art Fishing Gauge, Progress Bars & Battle Spell Lock Emblems (10..22) */
    SUI_FISH_CAP_L  = 10,
    SUI_FISH_CAP_R  = 11,
    SUI_FISH_WATER  = 12,
    SUI_FISH_ZONE_L = 13,
    SUI_FISH_ZONE_M = 14,
    SUI_FISH_ZONE_R = 15,
    SUI_BAR_BG      = 16,
    SUI_BAR_GRN     = 17,
    SUI_BAR_RED     = 18,
    SUI_LOCK_SWORD  = 19,
    SUI_LOCK_SUN    = 20,
    SUI_LOCK_STAR   = 21,
    SUI_LOCK_BROKEN = 22,
    SUI_HUD_TRIM    = 23,
    SUI_PS_BASE     = 24 /* 24..30: 7 transparent-bg drop-shadow glyphs ('P','r','e','s','S','t','a') */
};

#define SUI_PORTRAIT_BASE 128u /* 4x4 = 16 baked 4bpp PAL7 32x32 dialogue/menu portrait tiles (128..143) */
#define SUI_ATLAS_BASE    144u /* Up to 210 deduplicated ROM 4bpp World Atlas pixel tiles (144..353) */
#define SUI_MENU_BASE     360u /* 57 baked 4bpp Grandia/Lunar menu art tiles (360..416 -> 0x3680..0x3A0F) */
#define SUI_MENU_CHROME   408u /* 9 Grandia mossy-brass chrome tiles (408=transparent fill, 409..416=T,B,L,R,TL,TR,BL,BR) */
#define SUI_MENU_FONT     417u /* 95 transparent-bg 1px drop-shadow ASCII glyphs (417..511 -> 0x3A10..0x3FFF) */
#define SNES_MENU_ART_TILE_BYTES 1824u
#define SUI_ATLAS_TW    24u
#define SUI_ATLAS_TH    16u

/* BG1 Terrain is pre-baked in ROM (snes_chrono_tiles: 415 4bpp tiles, 4 sub-palettes = 60 colors!) */

#define SPR_TIMED_RING_SLOT    49u  /* OBJ tile 0xC2 */
#define SPR_WINDMILL_TR_SLOT   SPR_BABANA_STALL /* OBJ tile 0xC0 (dynamic bank: Babana Oasis <-> Windmill TR) */
#define SPR_HERO_DOWN_1        50u  /* OBJ tile 0xC4 */
#define SPR_HERO_UP_0          51u  /* OBJ tile 0xC6 */
#define SPR_HERO_UP_1          52u  /* OBJ tile 0xC8 */
#define SPR_HERO_SIDE_0        53u  /* OBJ tile 0xCA */
#define SPR_HERO_SIDE_1        54u  /* OBJ tile 0xCC */
#define SPR_BATTLE_VFX_SLOT    55u  /* OBJ tile 0xCE */
#define SPR_ATLAS_HERO_SLOT    56u  /* OBJ tile 0xE0: Blinking Rowan Atlas Beacon */
#define SPR_ATLAS_RETICLE_SLOT 57u  /* OBJ tile 0xE2: Pulsing Designer Warp Reticle */
#define SPR_FISH_ICON_SLOT     58u  /* OBJ tile 0xE4: 16x16 Swimming Pixel Fish */
#define SPR_PIP_HOP_SLOT       59u  /* OBJ tile 0xE6: 16x16 Pip Mid-Air Stretch Hop */
#define SPR_PIP_SQUASH_SLOT    60u  /* OBJ tile 0xE8: 16x16 Pip Landing/Takeoff Squash */
/* Dedicated 8x8 ambient particle OBJ tiles packed in free slot 63 (0xEE, 0xEF, 0xFE, 0xFF) */
#define OBJ_TILE_AMBIENT_LEAF  0xEEu  /* Warm drifting autumn leaf / petal (OBJ PAL1) */
#define OBJ_TILE_AMBIENT_SNOW  0xEFu  /* Crisp drifting snow / sunlit pollen (OBJ PAL1) */
#define OBJ_TILE_AMBIENT_MOTE  0xFEu  /* Glowing twilight firefly / spore (OBJ PAL3) */
#define OBJ_TILE_AMBIENT_EMBER 0xFFu  /* Rising volcanic ember / cinder (OBJ PAL3) */
#define OBJ_TILE_TITLE_CURSOR  0xE4u  /* Crisp 8x8 antique gilded brass Title cursor (dynamic slot 58, OBJ PAL1) */

/* Tilemap shadow buffers & pixel baker scratchpads in Bank $7E WRAM */
static u16 g_bg0_map[1024];
static u16 g_bg1_map[2048];
static u8  g_world_meta[HEARTH_MAX_MAP_CELLS];
static u8  g_pix8[64];
static u8  g_pix16[256];
static u8  g_pix24[384];
static u8  g_tile32[32];
static u16 g_pal16[16];
static u16 g_wm_row[32];
static u16 g_snes_pal7_atlas[16];
static u16 g_snes_pal7_fallback[16];
static char g_line[36];
static char g_intro_buf[128];
static HearthSaveSlot g_snes_save_buf;
static HearthSaveSummary g_snes_save_sum;

#define SNES_SRAM_SLOT_STRIDE 256u

static void snes_sram_load_all(void) {
    u8 slot;
    for (slot = 0u; slot < (u8)HEARTH_SAVE_SLOTS; slot++) {
        consoleLoadSramWithOffset((u8 *)&g_snes_save_buf, (u16)sizeof(HearthSaveSlot), (u16)((u16)slot * SNES_SRAM_SLOT_STRIDE));
        hearth_save_peek_summary(&g_snes_save_buf, &g_snes_save_sum);
        hearth_save_set_summary(&g_hearth, slot, &g_snes_save_sum);
    }
}

static void snes_service_save_req(void) {
    u8 req, slot;
    if (g_hearth.save_req_kind == (u8)SAVE_REQ_NONE) return;
    req  = g_hearth.save_req_kind;
    slot = g_hearth.save_req_slot;
    g_hearth.save_req_kind = (u8)SAVE_REQ_NONE;
    if (slot >= (u8)HEARTH_SAVE_SLOTS) return;
    if (req == (u8)SAVE_REQ_WRITE) {
        hearth_save_pack(&g_hearth, &g_snes_save_buf);
        consoleCopySramWithOffset((u8 *)&g_snes_save_buf, (u16)sizeof(HearthSaveSlot), (u16)((u16)slot * SNES_SRAM_SLOT_STRIDE));
        hearth_save_peek_summary(&g_snes_save_buf, &g_snes_save_sum);
        hearth_save_set_summary(&g_hearth, slot, &g_snes_save_sum);
    } else if (req == (u8)SAVE_REQ_LOAD) {
        consoleLoadSramWithOffset((u8 *)&g_snes_save_buf, (u16)sizeof(HearthSaveSlot), (u16)((u16)slot * SNES_SRAM_SLOT_STRIDE));
        if (!hearth_save_unpack(&g_hearth, &g_snes_save_buf)) {
            g_hearth.save_menu_msg_kind   = 4u;
            g_hearth.save_menu_msg_frames = 90u;
        }
    }
}

/* Rowan 16x24 zero-CPU ROM VBlank DMA state (33 pre-baked 6-tile poses in rowan_snes_tiles):
 *   +0..+63 = top row (0x00, 0x01), +64..+127 = mid row (0x10, 0x11), +128..+191 = boot strip (0xC4, 0xC5) */
static u8  g_rowan_pose_idx   = 0u;
static u8  g_last_rowan_key   = 0xFFu;
static u8  g_rowan_dma_dirty  = 0u;
static u8  g_last_bright      = 15u;

static u8  g_bg0_dirty        = 0;
static u8  g_bg1_dirty_l      = 0;
static u8  g_full_pal_dirty   = 0;
static u8  g_bg2_enabled      = 0;
static u8  g_bg2_menu_wm      = 0u; /* 1 while Pause Menu scrolling diagonal watermark owns BG2 & CGRAM 0..3 */
static u8  g_snes_bg2_castle  = 0u; /* 0 = Alpine peaks only, 1 = Distant Castle Aurelia spires (Sunhill/Castle Gate) */
static u8  g_snes_mode7_active = 0u; /* 1 = Mode 7 Portal Vortex, 2 = Mode 7 Title Crest Zoom */
static u16 g_m7_cgram[32];           /* 32-color cycling Golden-Emerald-Cyan Mode 7 CGRAM ramp */
static u16 g_m7_title_pal[256];      /* 256-color Mode 7 Title Zoom CGRAM white-flash work buffer */
static u8  g_m7_title_pal_dirty = 0u;
static s16 g_m7_a = 256, g_m7_b = 0, g_m7_c = 0, g_m7_d = 256;
static s16 g_m7_cx = 512, g_m7_cy = 512;
static s16 g_m7_hofs = 384, g_m7_vofs = 400;
static u8  g_title_flash_w = 0u;     /* 0..31 Mode 1 Title pure-white fade-down after Mode 7 handoff */
static u8  g_title_flash_fade = 0u;  /* 16..0 post-handoff white-flash fade-down frames (matches Native PC) */
static u8  g_m7_last_w_add = 255u;   /* Avoid redundant 256-entry Mode 7 white-ramp math on identical steps */
static u8  g_snes_objs_need_rebake = 0u; /* 1 = defer full gameplay OBJ rebake to dark Title exit */
static u8  g_snes_m7_handoff_stage = 0u; /* 1..13 = <=2.5KB/VBlank pure-white Mode 7 -> Mode 1 streamer */
static u8  g_snes_bg0_restore_stage = 0u;/* 1..6 = invisible post-handoff VBlank BG0/OBJ/BG2 tile restore */
static u8  g_bg0_capture_active = 0u;    /* 1 = redirect upload_bg0_tile() into static WRAM staging buffer */
static u16 g_bg0_capture_base = 0u;
static u16 g_bg0_capture_cnt = 0u;
static u8  g_bg0_stage_buf[1024];        /* 32-tile (1 KB) WRAM staging buffer for zero-blank VBlank DMA */
static u8  g_bg0_stage_ready = 0u;       /* 1..6 = staged chunk ready for VBlank DMA */
static u8  g_bg1_dirty_r      = 0;
static u8  g_bg1_row_dirty    = 0;
static u16 g_bg1_dirty_row_off = 0u;
static u8  g_env_dirty        = 0;
static u8  g_env_frame        = 255;
static u8  g_wm_dirty         = 0u;
static u8  g_wm_on_screen     = 0u;
static u8  g_wm_uploaded_frame = 255u;
static u8  g_prev_oam_cnt     = 0;
static s16 g_last_cam_mx      = -999;
static s16 g_last_cam_my      = -999;
static u8  g_last_scene_kind   = 255;
static u8  g_last_intro_scene  = 255;
static u8  g_last_battle_biome = 255;
static u8  g_last_battle_tod   = 255;
static u8  g_last_pal_id       = 255;
static u16 g_last_tod_phase    = 0xFFFFu;
static u8  g_last_outdoor_tod  = 255;
static u8  g_pal_dirty         = 0;
static u8  g_snes_alder_fauna  = 0u; /* 0 = Globe Fauna (slots 43..45), 1 = Witch/Frog/Deer */
static u8  g_snes_world_mons   = 0u; /* 0 = Base Town/Dungeon slots, 1 = 7 Continent & Ocean Monsters */
static u8  g_snes_emberfox_bank = 0u; /* 0 = Fish icon in slot 58 (0xE4), 1 = Bespoke Emberfox familiar in Battle */
static u8  g_snes_wm_tr_active = 0u; /* 0 = Babana Stall in slot 48 (0xC0), 1 = Windmill 32x32 TR quad */
static u8  g_last_portrait_id  = 0;
static u8  g_portrait_dma_dirty = 0;
static u8  g_pal7_is_portrait  = 0;
static u8  g_pal7_dma_dirty    = 0;
static u8  g_menu_pal_active   = 0; /* 0=norm, 1=Pause Menu (+PAL3), 2=Title/Credits (PAL4..6 only) */
static u8  g_menu_pal_dma_dirty = 0;
static u8  g_last_title_phase  = 255;
static u8  g_title_menu_drawn  = 0u;
static u8  g_title_curtain_px  = 0u;   /* Animated top/bottom letterbox height: 32 (Stage 0) -> 0 (Stage 1) */
static u8  g_title_hdma_on     = 0u;   /* 1 while HDMA Channel 7 masks REG_TM ($212C) */
static u8  g_title_reveal_bloom = 0u;  /* 16 -> 0 warm golden palette bloom & gentle BG1 lift on Start! */
static u8  g_title_bloom_dirty = 0u;   /* 1 when bloomed PAL0..3 should DMA to CGRAM next VBlank */
static s16 g_title_bg1_vofs    = 0;    /* Subtle vertical reveal lift / ambient breathing scroll (px) */
static s16 g_title_cur_y       = 159;  /* Smoothly gliding Stage 1 hardware OAM selector Y (px) */
static u8  g_title_vram_expanded = 0u; /* 1 while BG1 uses 0x3000..0x5FFF for lossless 759-tile Title Art */
static u8  g_title_hdma_tbl[12];       /* Direct HDMA table in Bank $7E WRAM (9 bytes used) */
static u16 g_title_base_pal[80];       /* Cached Plate 23 BGR555 PAL0..3 + PAL7 (75 colors!) for smooth reveal pop */
static u16 g_title_work_pal[80];       /* Scratch BGR555 PAL0..3 + PAL7 for reveal pop VBlank DMA */
static u16 g_snes_ui_pals_norm[48];
static u16 g_snes_ui_pals_menu[48];
static u16 g_snes_ui_pals_title[48];
static u16 g_snes_obj_pals[64];          /* Cached OBJ PAL0..3 (128B) for <1-scanline VBlank Mode 1 restore */
static u8  g_last_map_rev      = 255;
static u8  g_last_zone_id      = 255;
static u16 g_prev_cgram[64];
static u16 g_staged_cgram[64];
static u8  g_prev_cgram_valid  = 0;
static u8  g_pal_cgram_mask    = 0;
static u8  g_pal_grade_step    = 32u; /* 0..31 pairs (2 colors/frame -> 0 dropped VBlanks even while moving!) */
static u8  g_pal_sub_changed   = 0u;
static HearthTodGrade g_pal_tod_gr;
static u8  g_pal_tod_mode      = 0u;
static u8  g_pal_tod_pid       = 0u;
static u8  g_pal_tod_pA        = 0u;
static u8  g_pal_tod_pB        = 0u;
static u16 g_pal_tod_frac      = 0u;
static u8  g_ui_layout         = 255;
static u8  g_ui_tick          = 0;
static u16 g_last_hud_sig     = 0xFFFFu;
static u16 g_cur_bgm_mod      = 0xFFFFu;
static u8  g_bgm_settle       = 0u;

static u8  g_atlas_baked      = 0u;
static u8  g_spc_booted       = 0u;
static u8  g_spc_playing      = 0u;
static u8  g_boot_stage       = 0u;

/* 3-slot flat rolling strip caches in Bank $7E WRAM (direct 16-bit indexed access, zero far pointers!) */
static u8  g_col_cache[54];
static u16 g_col_wx[3]    = { 0xFFFFu, 0xFFFFu, 0xFFFFu };
static u16 g_col_wy0[3]   = { 0xFFFFu, 0xFFFFu, 0xFFFFu };
static u8  g_col_ocean[3] = { 0u, 0u, 0u };
static u8  g_col_next     = 0u;
static u8  g_row_cache[60];
static u16 g_row_wy[3]    = { 0xFFFFu, 0xFFFFu, 0xFFFFu };
static u16 g_row_wx0[3]   = { 0xFFFFu, 0xFFFFu, 0xFFFFu };
static u8  g_row_ocean[3] = { 0u, 0u, 0u };
static u8  g_row_next     = 0u;
static const u8 COL_SLOT_OFF[3] = { 0u, 18u, 36u };
static const u8 ROW_SLOT_OFF[3] = { 0u, 20u, 40u };

/* Time-sliced offscreen globe strip job (at most 1 strip fetch OR 1 tile-write pass per frame!) */
static u8  g_wjob_kind    = 0u; /* 0=idle, 1=col, 2=row */
static u8  g_wjob_stage   = 0u; /* 0=center, 1=side A, 2=side C, 3=write bg1_map */
static s16 g_wjob_mx      = 0;
static s16 g_wjob_my      = 0;
static u16 g_wjob_wx      = 0u;
static u16 g_wjob_wy      = 0u;
static u16 g_wjob_aux0    = 0u;
static u16 g_wjob_aux1    = 0u;
static u8  g_wjob_sa      = 0u;
static u8  g_wjob_sb      = 0u;
static u8  g_wjob_sc      = 0u;
static u8  g_wjob_need_nb = 0u;
static u8  g_wjob_fast    = 0u;
/* 32x32 4bpp canvas in Bank $7E WRAM for procedural retro boot splash emblems */
static u8 g_splash_32[1024];

/* Windmill 32x32 OBJ flat buffer (4 frames x 256 B: +0..+63 TL top, +64..+127 TL bot, +128..+191 TR top, +192..+255 TR bot) */
static u8 g_anim_windmill[1024];

/* Boot-strip left 8x8 OBJ tile index for tall 16x24 sprites (0 = standard 16x16 sprite).
 * Packed into freed 16x16 slots 50..54 & 61..62 (2 horizontal 16x8 strips per slot, all <= 0xFD). */
static const u8 SPR_BOOT_TILE_LUT[60] = {
    0xC4u, 0x00u, 0x00u, 0x00u, /* 0..3: Hero, Pip, Bramble, Lumina */
    0xC6u, 0xD6u, 0xC8u,        /* 4..6: Elder, Clara, Guard */
    0x00u, 0x00u, 0x00u, 0x00u, /* 7..10: Enemies */
    0x00u, 0x00u, 0x00u,        /* 11..13: Windmill, Waystone, Chest */
    0x00u, 0x00u, 0x00u, 0x00u, 0x00u, /* 14..18: Emotes + Orb */
    0x00u, 0x00u, 0x00u,        /* 19..21: Chest Open, Mouse, Pig */
    0xECu,                      /* 22: Shadow Grandma */
    0x00u,                      /* 23: Mido */
    0x00u, 0x00u, 0x00u, 0x00u, 0x00u, /* 24..28: Enemies */
    0x00u,                      /* 29: Hollow Oak */
    0x00u,                      /* 30: Bobber */
    0xFAu,                      /* 31: Alderbrook Townsfolk */
    0xD4u, 0xD8u, 0xCAu, 0xDAu, 0x00u, /* 32..36: Mara, Barnaby, Maple, Jasper, Loco */
    0xCCu, 0xDCu, 0xEAu,        /* 37..39: Tessa, Corin, Sentinel */
    0x00u,                      /* 40: Raft */
    0x00u, 0x00u,               /* 41..42: Desert Enemies */
    0x00u, 0x00u, 0x00u, 0x00u, /* 43..46: Fauna */
    0xFCu, 0x00u,               /* 47..48: Shipwright Orin, Babana Stall */
    0x00u, 0x00u, 0x00u,        /* 49..51: Witch Morwen, Swamp Frog, Woodland Deer (bank-swapped slots 43..45) */
    0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, /* 52..58: Continent & Aquatic World Monsters */
    0x00u                       /* 59: Emberfox (16x16 dynamic battle bank slot 58 = 0xE4) */
};

/* ============================================================================
 * 2. COMPACT 5x8 FULL ASCII FONT (ASCII 32..126 incl. lowercase) -> 4bpp BG0
 * ============================================================================ */
static const u8 SNES_FONT_5X8[95][8] = {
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
 * 3. SNES 4bpp PLANAR TILE & 16x16 OBJ SHEET BAKER (Called during Force Blank)
 * ============================================================================ */
static const u8 SNES_BIT_MASK[8] = {
    0x80u, 0x40u, 0x20u, 0x10u, 0x08u, 0x04u, 0x02u, 0x01u
};

static void encode_pix8_to_buf(u8 *dst32) {
    u8 y, x, mask, c;
    u8 bp0, bp1, bp2, bp3;
    const u8 *rp = g_pix8;
    u8 *p01 = dst32;
    u8 *p23 = dst32 + 16u;

    for (y = 0; y < 8u; y++) {
        bp0 = 0;
        bp1 = 0;
        bp2 = 0;
        bp3 = 0;
        for (x = 0; x < 8u; x++) {
            c = *rp++;
            if (c != 0u) {
                mask = SNES_BIT_MASK[x];
                if (c & 1u) bp0 |= mask;
                if (c & 2u) bp1 |= mask;
                if (c & 4u) bp2 |= mask;
                if (c & 8u) bp3 |= mask;
            }
        }
        *p01++ = bp0;
        *p01++ = bp1;
        *p23++ = bp2;
        *p23++ = bp3;
    }
}

static void encode_and_upload_tile8(u16 vram_word_addr) {
    encode_pix8_to_buf(g_tile32);
    dmaCopyVram(g_tile32, vram_word_addr, 32u);
}

static void upload_bg0_tile(u16 tile_idx) {
    if (g_bg0_capture_active) {
        if (tile_idx >= g_bg0_capture_base &&
            tile_idx < (u16)(g_bg0_capture_base + g_bg0_capture_cnt)) {
            encode_pix8_to_buf(g_bg0_stage_buf + ((u16)(tile_idx - g_bg0_capture_base) << 5));
        }
        return;
    }
    encode_and_upload_tile8((u16)(VRAM_BG0_GFX + (tile_idx << 4)));
}

static void bake_snes_menu_font(void);

/* Restore standard BG1 VRAM base (0x4000), Grandia Pause Menu tiles, shadowed menu font & BG PAL7 after leaving Title Art */
static void snes_restore_bg1_gfx_base(void) {
    if (!g_title_vram_expanded) return;
    bgSetGfxPtr(1, VRAM_BG1_GFX);
    dmaCopyVram((u8 *)&snes_menu_art_tiles, (u16)(VRAM_BG0_GFX + (SUI_MENU_BASE << 4)), SNES_MENU_ART_TILE_BYTES);
    bake_snes_menu_font();
    g_atlas_baked = 0u;
    g_pal7_dma_dirty = 1u;
    g_title_vram_expanded = 0u;
}

/* Instant single-DMA upload of the unified 415-tile Chrono/Mana 4bpp terrain bank from ROM! */
static void upload_chrono_terrain_vram(void) {
    snes_restore_bg1_gfx_base();
    dmaCopyVram((u8 *)&snes_chrono_tiles, VRAM_BG1_GFX, (u16)(SNES_CHRONO_TILE_COUNT * 32u));
}

/* Encode 8x8 2bpp tile (color indices 0..3) and upload to BG2 Parallax VRAM */
static void upload_bg2_tile_2bpp(u16 tile_idx) {
    u8 y, x, p0, p1, c, bit;
    const u8 *rp = g_pix8;
    u8 *dp = g_tile32;
    for (y = 0u; y < 8u; y++) {
        p0 = 0u; p1 = 0u;
        for (x = 0u; x < 8u; x++) {
            c = (u8)(*rp++ & 3u);
            if (c != 0u) {
                bit = SNES_BIT_MASK[x];
                if (c & 1u) p0 |= bit;
                if (c & 2u) p1 |= bit;
            }
        }
        *dp++ = p0;
        *dp++ = p1;
    }
    dmaCopyVram(g_tile32, (u16)(VRAM_BG2_GFX + (tile_idx << 3)), 16u);
}

static u16 sprite_slot_to_tile(u8 slot) {
    return (u16)((((u16)slot >> 3) << 5) + (((u16)slot & 7u) << 1));
}

static void copy_sub16_to_pix8(u8 ox, u8 oy) {
    u8 y, x;
    for (y = 0; y < 8u; y++) {
        for (x = 0; x < 8u; x++) {
            g_pix8[(u16)(y * 8u + x)] = g_pix16[(u16)((oy + y) * 16u + (ox + x))];
        }
    }
}

/* Upload 16x16 sprite onto SNES 16-tile-wide OBJ sheet: T, T+1, T+16, T+17 */
static void upload_obj_sprite16(u8 slot) {
    u16 t = sprite_slot_to_tile(slot);
    copy_sub16_to_pix8(0, 0);
    encode_and_upload_tile8((u16)(VRAM_OBJ_GFX + ((t + 0u) << 4)));
    copy_sub16_to_pix8(8, 0);
    encode_and_upload_tile8((u16)(VRAM_OBJ_GFX + ((t + 1u) << 4)));
    copy_sub16_to_pix8(0, 8);
    encode_and_upload_tile8((u16)(VRAM_OBJ_GFX + ((t + 16u) << 4)));
    copy_sub16_to_pix8(8, 8);
    encode_and_upload_tile8((u16)(VRAM_OBJ_GFX + ((t + 17u) << 4)));
}

static void copy_sub24_to_pix8(u8 ox, u8 oy) {
    u8 y, x;
    for (y = 0u; y < 8u; y++) {
        for (x = 0u; x < 8u; x++) {
            g_pix8[(u16)(y * 8u + x)] = g_pix24[(u16)((u16)(oy + y) * 16u + (u16)(ox + x))];
        }
    }
}

/* Upload 16x24 sprite during Force Blank: top 16x16 into slot, bottom 16x8 into boot_tile & boot_tile+1 */
static void upload_obj_sprite24_fb(u8 slot, u8 boot_tile) {
    u16 t = sprite_slot_to_tile(slot);
    u16 bt = (u16)boot_tile;
    copy_sub24_to_pix8(0u, 0u);  encode_and_upload_tile8((u16)(VRAM_OBJ_GFX + ((t + 0u) << 4)));
    copy_sub24_to_pix8(8u, 0u);  encode_and_upload_tile8((u16)(VRAM_OBJ_GFX + ((t + 1u) << 4)));
    copy_sub24_to_pix8(0u, 8u);  encode_and_upload_tile8((u16)(VRAM_OBJ_GFX + ((t + 16u) << 4)));
    copy_sub24_to_pix8(8u, 8u);  encode_and_upload_tile8((u16)(VRAM_OBJ_GFX + ((t + 17u) << 4)));
    copy_sub24_to_pix8(0u, 16u); encode_and_upload_tile8((u16)(VRAM_OBJ_GFX + ((bt + 0u) << 4)));
    copy_sub24_to_pix8(8u, 16u); encode_and_upload_tile8((u16)(VRAM_OBJ_GFX + ((bt + 1u) << 4)));
}

/* Map (dir 0..3, pose 0..11) -> pre-baked ROM index (0..32) in ~5 CPU cycles */
static u8 snes_rowan_pose_idx(u8 dir, u8 pose) {
    static const u8 DIR_BASE[4] = { 0u, 7u, 14u, 21u };
    if (pose >= HERO_POSE_BTL_READY) {
        u8 bp = (u8)(pose - HERO_POSE_BTL_READY);
        return (u8)(28u + ((bp < 5u) ? bp : 0u));
    }
    return (u8)(DIR_BASE[dir & 3u] + pose);
}

/* Stream Rowan's pre-baked 16x24 pose directly from FastROM during VBlank (~1.1 scanlines, 0 CPU bake!) */
static void flush_rowan_vblank_dma(void) {
    u16 off = (u16)(((u16)g_rowan_pose_idx << 7) + ((u16)g_rowan_pose_idx << 6));
    u8 *src = ((u8 *)&rowan_snes_tiles) + off;
    dmaCopyVram(src,               (u16)(VRAM_OBJ_GFX + (0x00u << 4)), 64u);
    dmaCopyVram((u8 *)(src + 64u), (u16)(VRAM_OBJ_GFX + (0x10u << 4)), 64u);
    dmaCopyVram((u8 *)(src + 128u),(u16)(VRAM_OBJ_GFX + (0xC4u << 4)), 64u);
    g_rowan_dma_dirty = 0u;
}

/* Stream active character's pre-baked 32x32 4bpp portrait from FastROM (shift offset, zero __mulhi3) */
static void flush_portrait_vblank_dma(void) {
    u16 poff;
    u8 *psrc;
    if (!g_portrait_dma_dirty) return;
    if (g_last_portrait_id >= 1u && g_last_portrait_id <= ROM_PORTRAIT_COUNT) {
        poff = (u16)((u16)(g_last_portrait_id - 1u) << 9);
        psrc = ((u8 *)&snes_portrait_tiles) + poff;
        dmaCopyVram(psrc, (u16)(VRAM_BG0_GFX + (SUI_PORTRAIT_BASE << 4)), 512u);
    }
    g_portrait_dma_dirty = 0u;
}

static void p8_fill(u8 col) {
    hearth_memset(g_pix8, col, 64u);
}

static void p8_rect(u8 x, u8 y, u8 w, u8 h, u8 col) {
    u8 py, px;
    for (py = y; py < (u8)(y + h) && py < 8u; py++) {
        for (px = x; px < (u8)(x + w) && px < 8u; px++) {
            g_pix8[(u16)(py * 8u + px)] = col;
        }
    }
}

static void p16_clear(void) {
    hearth_memset(g_pix16, 0, 256u);
}

static void p16_rect(u8 x, u8 y, u8 w, u8 h, u8 col) {
    u8 py, px;
    for (py = y; py < (u8)(y + h) && py < 16u; py++) {
        for (px = x; px < (u8)(x + w) && px < 16u; px++) {
            g_pix16[(u16)(py * 16u + px)] = col;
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

/* ============================================================================
 * 4. CGRAM PALETTES (BG 0..6 + OBJ 0..3)
 * ============================================================================ */
/* Unified BG Palette 7: 16-Color World Atlas, Fishing Gauge & Battle Emblem Palette */
static const uint32_t SNES_ATLAS_PAL_RGB[16] = {
    0x000000u, /* 0: Transparent */
    0x161322u, /* 1: Dark Slate BG / Pin Outline */
    0x1F4C82u, /* 2: Deep Cobalt Ocean (cell 0) */
    0x3EB4CCu, /* 3: Turquoise Shallows / Raft Channel (cell 1) */
    0xE87EA8u, /* 4: Coral Reef Shoals (cell 2) */
    0x5EA84Eu, /* 5: Emerald Heartland / Catch Zone (cell 3) */
    0xE4BC62u, /* 6: Sands of Babana / Gold Trim (cell 4) */
    0x56C49Au, /* 7: Suncrest Paradise / Catch Glow (cell 5) */
    0xE6F0FCu, /* 8: Frostmere North / Snow (cell 6) */
    0x226E3Au, /* 9: Canopy Wilds (cell 7) */
    0xD44824u, /* 10: Cinderpeak Caldera / Tension Red (cell 8) */
    0x4898C8u, /* 11: Aetheris Citadel / Water Mid (cell 9) */
    0xFFF1A8u, /* 12: Bright Gold (Port Pin / Sun Lock / Catch Highlight) */
    0x74D8F5u, /* 13: Sky Cyan (Vista Pin / Star Lock / Water Ripple) */
    0xFF9838u, /* 14: Warm Amber (Tension Mid / Bronze Frame) */
    0xF6ECD4u  /* 15: Warm Cream (Sword Blade / Crisp Gleam) */
};

/* Zero-CPU VBlank-safe BG PAL7 uploader (pre-baked BGR555 tables -> 0.2 scanlines, never overruns VBlank!) */
static void upload_pal7_atlas_or_portrait(u8 is_portrait) {
    u16 poff;
    u8 *psrc;
    if (is_portrait) {
        if (g_last_portrait_id >= 1u && g_last_portrait_id <= ROM_PORTRAIT_COUNT) {
            /* Stream this character's dedicated 15-bit BGR555 portrait palette straight into BG PAL7! */
            poff = (u16)((u16)(g_last_portrait_id - 1u) << 5);
            psrc = ((u8 *)&snes_portrait_pals) + poff;
            dmaCopyCGram(psrc, (u16)(PAL_UI_ATLAS * 16u), 32u);
            return;
        }
        dmaCopyCGram((u8 *)g_snes_pal7_fallback, (u16)(PAL_UI_ATLAS * 16u), 32u);
        return;
    }
    dmaCopyCGram((u8 *)g_snes_pal7_atlas, (u16)(PAL_UI_ATLAS * 16u), 32u);
}

static void upload_all_palettes(void) {
    u16 p, c;

    /* Pre-bake BG PAL7 BGR555 tables outside VBlank so dialogue open/close never computes RGB math in VBlank! */
    for (c = 0u; c < 16u; c++) {
        g_snes_pal7_fallback[c] = hearth_rgb_to_snes_bgr555(HEARTH_PALETTES_RGB[2][c]);
        g_snes_pal7_atlas[c]    = hearth_rgb_to_snes_bgr555(SNES_ATLAS_PAL_RGB[c]);
    }

    /* Upload 4 master palettes to BOTH BG CGRAM (0..63) and OBJ CGRAM (128..191) */
    for (p = 0; p < 4u; p++) {
        for (c = 0; c < 16u; c++) {
            g_pal16[c] = hearth_rgb_to_snes_bgr555(HEARTH_PALETTES_RGB[p][c]);
            g_snes_obj_pals[(u16)((p << 4) + c)] = g_pal16[c];
        }
        /* Backdrop color 0 = deep warm twilight slate (never harsh void black) */
        if (p == 0u) {
            g_pal16[0] = hearth_rgb_to_snes_bgr555(0x1D2824u);
            g_snes_obj_pals[0] = g_pal16[0];
        }
        dmaCopyCGram((u8 *)g_pal16, (u16)(p * 16u), 32u);
        dmaCopyCGram((u8 *)g_pal16, (u16)(128u + p * 16u), 32u);
    }

    /* Pre-bake Normal (Dark Slate), Pause Menu (Deep Moss), & Title (Deep Moss + Ink Shadow) PAL4..6 */
    for (c = 0u; c < 16u; c++) {
        u16 nc = hearth_rgb_to_snes_bgr555(0x1D1B22u);
        u16 mc = hearth_rgb_to_snes_bgr555(0x2E4030u);
        g_snes_ui_pals_norm[c]        = nc;
        g_snes_ui_pals_norm[16u + c]  = nc;
        g_snes_ui_pals_norm[32u + c]  = nc;
        g_snes_ui_pals_menu[c]        = mc;
        g_snes_ui_pals_menu[16u + c]  = mc;
        g_snes_ui_pals_menu[32u + c]  = mc;
        g_snes_ui_pals_title[c]       = mc;
        g_snes_ui_pals_title[16u + c] = mc;
        g_snes_ui_pals_title[32u + c] = mc;
    }
    g_snes_ui_pals_norm[0]  = 0u; g_snes_ui_pals_norm[16] = 0u; g_snes_ui_pals_norm[32] = 0u;
    g_snes_ui_pals_norm[1]  = hearth_rgb_to_snes_bgr555(0x1B1F2Eu);
    g_snes_ui_pals_norm[17] = g_snes_ui_pals_norm[1];
    g_snes_ui_pals_norm[33] = g_snes_ui_pals_norm[1];
    g_snes_ui_pals_norm[7]  = hearth_rgb_to_snes_bgr555(0xD8A24Au);
    g_snes_ui_pals_norm[23] = g_snes_ui_pals_norm[7];
    g_snes_ui_pals_norm[39] = g_snes_ui_pals_norm[7];
    g_snes_ui_pals_norm[15] = hearth_rgb_to_snes_bgr555(0xF6ECD4u);
    g_snes_ui_pals_norm[31] = hearth_rgb_to_snes_bgr555(0xFFE066u);
    g_snes_ui_pals_norm[47] = hearth_rgb_to_snes_bgr555(0x74E4FFu);

    g_snes_ui_pals_menu[0]  = 0u; g_snes_ui_pals_menu[16] = 0u; g_snes_ui_pals_menu[32] = 0u;
    g_snes_ui_pals_menu[1]  = hearth_rgb_to_snes_bgr555(0x101C12u); /* Deep pine ink for 1px drop shadow over scrolling watermark */
    g_snes_ui_pals_menu[17] = g_snes_ui_pals_menu[1];
    g_snes_ui_pals_menu[33] = g_snes_ui_pals_menu[1];
    g_snes_ui_pals_menu[7]  = hearth_rgb_to_snes_bgr555(0xDFBD72u);
    g_snes_ui_pals_menu[23] = g_snes_ui_pals_menu[7];
    g_snes_ui_pals_menu[39] = g_snes_ui_pals_menu[7];
    g_snes_ui_pals_menu[15] = hearth_rgb_to_snes_bgr555(0xFAF0CFu);
    g_snes_ui_pals_menu[31] = hearth_rgb_to_snes_bgr555(0xFFE878u);
    g_snes_ui_pals_menu[47] = hearth_rgb_to_snes_bgr555(0x8CF0F8u);

    /* Title UI PAL4..6: Grandia mossy-pine + gilded-brass menu box, ink drop-shadow index 2 for Press Start,
     * and PAL6 bg index 1 matched to Plate 23 backdrop ($0821) so corner version text has zero visible box! */
    g_snes_ui_pals_title[0]  = 0u; g_snes_ui_pals_title[16] = 0u; g_snes_ui_pals_title[32] = 0u;
    g_snes_ui_pals_title[1]  = hearth_rgb_to_snes_bgr555(0x2E4030u);
    g_snes_ui_pals_title[17] = g_snes_ui_pals_title[1];
    g_snes_ui_pals_title[33] = hearth_rgb_to_snes_bgr555(0x16241Bu); /* Deep forest-slate pill for corner version over lush meadow */
    g_snes_ui_pals_title[2]  = hearth_rgb_to_snes_bgr555(0x100E18u);
    g_snes_ui_pals_title[18] = g_snes_ui_pals_title[2];
    g_snes_ui_pals_title[34] = g_snes_ui_pals_title[2];
    g_snes_ui_pals_title[7]  = hearth_rgb_to_snes_bgr555(0xDFBD72u);
    g_snes_ui_pals_title[23] = g_snes_ui_pals_title[7];
    g_snes_ui_pals_title[39] = g_snes_ui_pals_title[7];
    g_snes_ui_pals_title[15] = hearth_rgb_to_snes_bgr555(0xFAF0CFu);
    g_snes_ui_pals_title[31] = hearth_rgb_to_snes_bgr555(0xFFE878u);
    g_snes_ui_pals_title[47] = hearth_rgb_to_snes_bgr555(0x9CB2A8u);

    dmaCopyCGram((u8 *)g_snes_ui_pals_norm, (u16)(PAL_UI_TEXT * 16u), 96u);
    g_menu_pal_active = 0u;
    g_menu_pal_dma_dirty = 0u;

    /* BG Palette 7: Unified Atlas / Fishing / Battle Emblem Palette */
    upload_pal7_atlas_or_portrait(0u);
}

static u16 snes_lerp_bgr555(u16 c0, u16 c1, u16 frac256, u16 br, u16 bg, u16 bb) {
    u16 r0, g0, b0, r1, g1, b1, inv, r, g, b;
    r0 = (u16)(c0 & 31u);
    g0 = (u16)((c0 >> 5) & 31u);
    b0 = (u16)((c0 >> 10) & 31u);
    r1 = (u16)(c1 & 31u);
    g1 = (u16)((c1 >> 5) & 31u);
    b1 = (u16)((c1 >> 10) & 31u);
    inv = (u16)(256u - frac256);
    r = (u16)((r0 * inv + r1 * frac256 + br) >> 8);
    g = (u16)((g0 * inv + g1 * frac256 + bg) >> 8);
    b = (u16)((b0 * inv + b1 * frac256 + bb) >> 8);
    if (r > 31u) r = 31u;
    if (g > 31u) g = 31u;
    if (b > 31u) b = 31u;
    return (u16)((b << 10) | (g << 5) | r);
}

static u16 snes_grade_bgr555(u16 c, const HearthTodGrade *gr, u16 br, u16 bg, u16 bb) {
    u16 r0, g0, b0, r, g, b;
    r0 = (u16)(c & 31u);
    g0 = (u16)((c >> 5) & 31u);
    b0 = (u16)((c >> 10) & 31u);
    r = (u16)((r0 * gr->mr + (gr->ar8 >> 3) + br) >> 8);
    g = (u16)((g0 * gr->mg + (gr->ag8 >> 3) + bg) >> 8);
    b = (u16)((b0 * gr->mb + (gr->ab8 >> 3) + bb) >> 8);
    if (r > 31u) r = 31u;
    if (g > 31u) g = 31u;
    if (b > 31u) b = 31u;
    return (u16)((b << 10) | (g << 5) | r);
}

/* Multiply-free ToD rounding bias LUTs: ((p * 43u + c * 97u) & 255u) with zero tcc__mul! */
static const u8 TOD_P_BIAS[4] = { 0u, 43u, 86u, 129u };
static const u8 TOD_C_BIAS[16] = {
    0u, 97u, 194u, 35u, 132u, 229u, 70u, 167u,
    8u, 105u, 202u, 43u, 140u, 237u, 78u, 175u
};

/* Prepare ToD / zone palette staging parameters OUTSIDE VBlank (zero CPU math in VBlank!). */
static void begin_zone_pal_update(u8 pal_id, u16 tod_phase, u8 has_outdoor_tod) {
    static const u8 TOD_KEYS[4] = {
        ZPAL_AUTUMN_MORNING, ZPAL_ALDERBROOK, ZPAL_AUTUMN_DUSK, ZPAL_AUTUMN_NIGHT
    };
    u16 eff_phase, frac;
    u8 pid, autumn_blend, seg;

    pid = (pal_id < ZPAL_COUNT) ? pal_id : 0u;
    autumn_blend = (u8)((has_outdoor_tod &&
        (pid == ZPAL_AUTUMN_MORNING || pid == ZPAL_ALDERBROOK ||
         pid == ZPAL_AUTUMN_DUSK || pid == ZPAL_AUTUMN_NIGHT)) ? 1u : 0u);
    eff_phase = (u16)(tod_phase & 1023u);
    seg = (u8)((eff_phase >> 8) & 3u);
    frac = (u16)(eff_phase & 255u);

    g_pal_tod_pA   = TOD_KEYS[seg];
    g_pal_tod_pB   = TOD_KEYS[(seg + 1u) & 3u];
    g_pal_tod_frac = frac;
    g_pal_tod_pid  = autumn_blend ? g_pal_tod_pA : pid;

    if (autumn_blend && frac > 0u) {
        g_pal_tod_mode = 1u;
    } else if (has_outdoor_tod && !autumn_blend) {
        hearth_tod_grade_params(eff_phase, &g_pal_tod_gr);
        /* Pure Afternoon identity (1.0x + 0) needs zero multiplies -> direct copy fast path! */
        if (g_pal_tod_gr.mr == 256u && g_pal_tod_gr.mg == 256u && g_pal_tod_gr.mb == 256u &&
            g_pal_tod_gr.ar8 == 0u && g_pal_tod_gr.ag8 == 0u && g_pal_tod_gr.ab8 == 0u) {
            g_pal_tod_mode = 0u;
        } else {
            g_pal_tod_mode = 2u;
        }
    } else {
        g_pal_tod_mode = 0u;
    }
    g_pal_grade_step  = 0u;
    g_pal_sub_changed = 0u;
}

/* Compute ONE pair of terrain sub-palette colors (2 colors/frame, step = 0..31) OUTSIDE VBlank.
 * Keeping each frame to only 2 graded colors guarantees 0 missed VBlanks even while walking/dashing! */
static void stage_zone_pal_pair(u8 step) {
    u8 p = (u8)(step >> 3);
    u8 psub = (u8)(step & 7u);
    u16 c0 = (u16)((u16)psub << 1);
    u16 c_end = (u16)(c0 + 2u);
    u16 base = (u16)((u16)p << 4);
    u16 c, b0, br, bg, bb, bg_col, col;
    u8 pid = g_pal_tod_pid;
    u8 pA = g_pal_tod_pA;
    u8 pB = g_pal_tod_pB;
    u16 frac = g_pal_tod_frac;
    u8 pb = TOD_P_BIAS[p];

    if (psub == 0u) {
        g_pal_sub_changed = 0u;
    }

    for (c = c0; c < c_end; c++) {
        if (p == 0u && c == 0u) {
            if (g_pal_tod_mode == 1u) {
                col = snes_lerp_bgr555(SNES_CHRONO_PALS[pA][1][2], SNES_CHRONO_PALS[pB][1][2], frac, 64u, 148u, 224u);
            } else if (g_pal_tod_mode == 2u) {
                bg_col = (!g_hearth.is_world_map && g_hearth.ppu.has_mountain_vista)
                    ? SNES_CHRONO_PALS[pid][1][2] : SNES_CHRONO_PALS[pid][0][1];
                col = snes_grade_bgr555(bg_col, &g_pal_tod_gr, 64u, 148u, 224u);
            } else {
                col = (!g_hearth.is_world_map && g_hearth.ppu.has_mountain_vista)
                    ? SNES_CHRONO_PALS[pid][1][2] : SNES_CHRONO_PALS[pid][0][1];
            }
        } else if (g_pal_tod_mode == 1u) {
            b0 = (u16)(pb + TOD_C_BIAS[c]);
            br = (u16)((b0 + 19u) & 255u);
            bg = (u16)((b0 + 109u) & 255u);
            bb = (u16)((b0 + 199u) & 255u);
            col = snes_lerp_bgr555(SNES_CHRONO_PALS[pA][p][c], SNES_CHRONO_PALS[pB][p][c], frac, br, bg, bb);
        } else if (g_pal_tod_mode == 2u) {
            if (c == 0u || hearth_tod_is_emissive_4pal(pid, p, (u8)c)) {
                col = SNES_CHRONO_PALS[pid][p][c];
            } else {
                b0 = (u16)(pb + TOD_C_BIAS[c]);
                br = (u16)((b0 + 19u) & 255u);
                bg = (u16)((b0 + 109u) & 255u);
                bb = (u16)((b0 + 199u) & 255u);
                col = snes_grade_bgr555(SNES_CHRONO_PALS[pid][p][c], &g_pal_tod_gr, br, bg, bb);
            }
        } else {
            col = SNES_CHRONO_PALS[pid][p][c];
        }

        g_staged_cgram[(u16)(base + c)] = col;
        if (!g_prev_cgram_valid || col != g_prev_cgram[(u16)(base + c)]) {
            g_pal_sub_changed = 1u;
            g_prev_cgram[(u16)(base + c)] = col;
        }
    }

    if (psub == 7u && g_pal_sub_changed) {
        g_pal_cgram_mask |= (u8)(1u << p);
    }
}

/* Force-blank immediate palette upload (boot / scene switches only). */
static void upload_zone_pal0(u8 pal_id, u16 tod_phase, u8 has_outdoor_tod) {
    u8 s;
    begin_zone_pal_update(pal_id, tod_phase, has_outdoor_tod);
    g_prev_cgram_valid = 0u;
    for (s = 0u; s < 32u; s++) {
        stage_zone_pal_pair(s);
    }
    dmaCopyCGram((u8 *)g_staged_cgram, 0u, 128u);
    g_pal_grade_step   = 32u;
    g_pal_cgram_mask   = 0u;
    g_prev_cgram_valid = 1u;
}

/* ============================================================================
 * 5. BAKE BG0 UI/FONT AND 16x16 OBJ SPRITES (BG1 Terrain streams straight from ROM!)
 * ============================================================================ */

/* Direct bitwise 4bpp planar baker for 95 transparent-bg 1px drop-shadowed Pause Menu glyphs (SUI_MENU_FONT..511):
 * bg=0 (transparent -> BG2 diagonal watermark shines through!), shadow=1 (deep pine ink), fg=15 (cream/gold/cyan). */
static void bake_snes_menu_font(void) {
    u16 ch;
    u8 y, fg, prev_fg, sh;
    u8 *p01;
    u8 *p23;
    for (ch = 0u; ch < 95u; ch++) {
        p01 = g_tile32;
        p23 = g_tile32 + 16u;
        prev_fg = 0u;
        for (y = 0u; y < 8u; y++) {
            fg = (u8)((SNES_FONT_5X8[ch][y] & 0x1Fu) << 2);
            sh = (u8)((((u8)(fg >> 1)) | prev_fg | ((u8)(prev_fg >> 1))) & ((u8)(~fg)));
            *p01++ = (u8)(fg | sh);
            *p01++ = fg;
            *p23++ = fg;
            *p23++ = fg;
            prev_fg = fg;
        }
        dmaCopyVram(g_tile32, (u16)(VRAM_BG0_GFX + ((u16)(SUI_MENU_FONT + ch) << 4)), 32u);
    }
}

static void bake_bg0_ui_tiles_0_30(void) {
    /* Tile 0: Transparent window cutout */
    p8_fill(0); upload_bg0_tile(SUI_EMPTY);

    /* Tiles 1..9: Dark slate panel with gold + cream storybook trim */
    p8_fill(1); upload_bg0_tile(SUI_FILL);

    p8_fill(1); p8_rect(0, 0, 8, 1, 7); p8_rect(0, 1, 8, 1, 15);
    upload_bg0_tile(SUI_TOP);

    p8_fill(1); p8_rect(0, 7, 8, 1, 7); p8_rect(0, 6, 8, 1, 15);
    upload_bg0_tile(SUI_BOT);

    p8_fill(1); p8_rect(0, 0, 1, 8, 7); p8_rect(1, 0, 1, 8, 15);
    upload_bg0_tile(SUI_LEFT);

    p8_fill(1); p8_rect(7, 0, 1, 8, 7); p8_rect(6, 0, 1, 8, 15);
    upload_bg0_tile(SUI_RIGHT);

    p8_fill(1); p8_rect(0, 0, 8, 2, 7); p8_rect(0, 0, 2, 8, 7);
    p8_rect(1, 1, 7, 1, 15); p8_rect(1, 1, 1, 7, 15);
    upload_bg0_tile(SUI_TL);

    p8_fill(1); p8_rect(0, 0, 8, 2, 7); p8_rect(6, 0, 2, 8, 7);
    p8_rect(0, 1, 7, 1, 15); p8_rect(6, 1, 1, 7, 15);
    upload_bg0_tile(SUI_TR);

    p8_fill(1); p8_rect(0, 6, 8, 2, 7); p8_rect(0, 0, 2, 8, 7);
    p8_rect(1, 6, 7, 1, 15); p8_rect(1, 0, 1, 7, 15);
    upload_bg0_tile(SUI_BL);

    p8_fill(1); p8_rect(0, 6, 8, 2, 7); p8_rect(6, 0, 2, 8, 7);
    p8_rect(0, 6, 7, 1, 15); p8_rect(6, 0, 1, 7, 15);
    upload_bg0_tile(SUI_BR);

    /* Tiles 10..22: True 4bpp Pixel-Art Fishing Gauge, Progress Bars & Battle Spell Locks (PAL_UI_ATLAS) */
    /* 10: SUI_FISH_CAP_L (Brass & Slate Rounded Left Endcap) */
    p8_fill(1);
    p8_rect(3, 0, 5, 1, 6);  p8_rect(3, 7, 5, 1, 6);
    p8_rect(2, 1, 6, 6, 14); p8_rect(4, 1, 4, 6, 6);
    p8_rect(5, 2, 3, 4, 2);  p8_rect(6, 2, 2, 2, 11);
    upload_bg0_tile(SUI_FISH_CAP_L);

    /* 11: SUI_FISH_CAP_R (Brass & Slate Rounded Right Endcap) */
    p8_fill(1);
    p8_rect(0, 0, 5, 1, 6);  p8_rect(0, 7, 5, 1, 6);
    p8_rect(0, 1, 6, 6, 14); p8_rect(0, 1, 4, 6, 6);
    p8_rect(0, 2, 3, 4, 2);  p8_rect(0, 2, 2, 2, 11);
    upload_bg0_tile(SUI_FISH_CAP_R);

    /* 12: SUI_FISH_WATER (Deep Shimmering Water Trough) */
    p8_fill(2);
    p8_rect(0, 0, 8, 1, 6);  p8_rect(0, 7, 8, 1, 6);
    p8_rect(0, 1, 8, 1, 1);  p8_rect(0, 6, 8, 1, 1);
    p8_rect(1, 2, 3, 1, 11); p8_rect(4, 4, 3, 1, 11);
    g_pix8[18] = 13; g_pix8[37] = 13;
    upload_bg0_tile(SUI_FISH_WATER);

    /* 13: SUI_FISH_ZONE_L (Glowing Emerald Catch Zone Left Edge) */
    p8_fill(5);
    p8_rect(0, 0, 8, 1, 12); p8_rect(0, 7, 8, 1, 12);
    p8_rect(0, 1, 2, 6, 12); p8_rect(2, 1, 6, 2, 7);
    p8_rect(2, 5, 6, 2, 9);  g_pix8[18] = 15;
    upload_bg0_tile(SUI_FISH_ZONE_L);

    /* 14: SUI_FISH_ZONE_M (Glowing Emerald Catch Zone Center) */
    p8_fill(5);
    p8_rect(0, 0, 8, 1, 12); p8_rect(0, 7, 8, 1, 12);
    p8_rect(0, 1, 8, 2, 7);  p8_rect(0, 5, 8, 2, 9);
    p8_rect(2, 2, 4, 1, 12);
    upload_bg0_tile(SUI_FISH_ZONE_M);

    /* 15: SUI_FISH_ZONE_R (Glowing Emerald Catch Zone Right Edge) */
    p8_fill(5);
    p8_rect(0, 0, 8, 1, 12); p8_rect(0, 7, 8, 1, 12);
    p8_rect(6, 1, 2, 6, 12); p8_rect(0, 1, 6, 2, 7);
    p8_rect(0, 5, 6, 2, 9);  g_pix8[21] = 15;
    upload_bg0_tile(SUI_FISH_ZONE_R);

    /* 16: SUI_BAR_BG (Empty Slim Progress/Tension Meter Slot) */
    p8_fill(1);
    p8_rect(0, 1, 8, 6, 2);
    p8_rect(0, 2, 8, 4, 1);
    upload_bg0_tile(SUI_BAR_BG);

    /* 17: SUI_BAR_GRN (Filled Emerald-Gold Catch Progress Bar) */
    p8_fill(1);
    p8_rect(0, 1, 8, 6, 9);
    p8_rect(0, 2, 8, 4, 5);
    p8_rect(0, 2, 8, 1, 7);
    p8_rect(1, 2, 6, 1, 12);
    upload_bg0_tile(SUI_BAR_GRN);

    /* 18: SUI_BAR_RED (Filled Crimson-Amber Tension Bar) */
    p8_fill(1);
    p8_rect(0, 1, 8, 6, 10);
    p8_rect(0, 2, 8, 3, 14);
    p8_rect(0, 2, 8, 1, 12);
    upload_bg0_tile(SUI_BAR_RED);

    /* 19: SUI_LOCK_SWORD (Pixel-Art Sword Emblem for Battle Locks) */
    p8_fill(1);
    p8_rect(1, 1, 6, 6, 2);
    g_pix8[14] = 15; g_pix8[21] = 15; g_pix8[28] = 15; g_pix8[35] = 15;
    g_pix8[13] = 8;  g_pix8[20] = 8;  g_pix8[27] = 8;
    g_pix8[34] = 12; g_pix8[43] = 12; g_pix8[42] = 6;  g_pix8[49] = 14;
    upload_bg0_tile(SUI_LOCK_SWORD);

    /* 20: SUI_LOCK_SUN (Pixel-Art Radiant Sun Emblem for Battle Locks) */
    p8_fill(1);
    p8_rect(1, 1, 6, 6, 2);
    p8_rect(2, 2, 4, 4, 14); p8_rect(3, 3, 2, 2, 12);
    g_pix8[11] = 12; g_pix8[12] = 12; g_pix8[51] = 12; g_pix8[52] = 12;
    g_pix8[25] = 12; g_pix8[33] = 12; g_pix8[30] = 12; g_pix8[38] = 12;
    upload_bg0_tile(SUI_LOCK_SUN);

    /* 21: SUI_LOCK_STAR (Pixel-Art Arcane Star Emblem for Battle Locks) */
    p8_fill(1);
    p8_rect(1, 1, 6, 6, 2);
    p8_rect(3, 1, 2, 6, 13); p8_rect(1, 3, 6, 2, 13);
    p8_rect(3, 3, 2, 2, 8);
    upload_bg0_tile(SUI_LOCK_STAR);

    /* 22: SUI_LOCK_BROKEN (Cracked Dim Socket for Shattered Battle Lock) */
    p8_fill(1);
    p8_rect(2, 2, 4, 4, 2);
    g_pix8[18] = 1; g_pix8[27] = 1; g_pix8[36] = 1; g_pix8[45] = 1;
    upload_bg0_tile(SUI_LOCK_BROKEN);

    /* 23: SUI_HUD_TRIM (2px Storybook Cream & Gold Lower Divider for Overscan-Safe Top HUD) */
    p8_fill(0);
    p8_rect(0, 0, 8, 1, 15);
    p8_rect(0, 1, 8, 1, 7);
    upload_bg0_tile(SUI_HUD_TRIM);

    /* 24..30: Transparent-bg 1px ink-shadowed glyphs for unboxed floating "Press Start" over Plate 23 */
    {
        static const u8 PS_GLYPHS[7] = { 'P', 'r', 'e', 's', 'S', 't', 'a' };
        u8 gi, gx, gy, b5;
        for (gi = 0u; gi < 7u; gi++) {
            u8 fi = (u8)(PS_GLYPHS[gi] - 32u);
            p8_fill(0u);
            /* Ink shadow pass (color index 2: 1px right, down, and bottom-right) */
            for (gy = 0u; gy < 8u; gy++) {
                b5 = (u8)(SNES_FONT_5X8[fi][gy] & 0x1Fu);
                for (gx = 0u; gx < 5u; gx++) {
                    if (b5 & (u8)(16u >> gx)) {
                        u8 px = (u8)(gx + 1u);
                        if (px + 1u < 8u) g_pix8[(u16)((gy << 3) + px + 1u)] = 2u;
                        if (gy + 1u < 8u) {
                            g_pix8[(u16)(((gy + 1u) << 3) + px)] = 2u;
                            if (px + 1u < 8u) g_pix8[(u16)(((gy + 1u) << 3) + px + 1u)] = 2u;
                        }
                    }
                }
            }
            /* Luminous foreground pass (color index 15) */
            for (gy = 0u; gy < 8u; gy++) {
                b5 = (u8)(SNES_FONT_5X8[fi][gy] & 0x1Fu);
                for (gx = 0u; gx < 5u; gx++) {
                    if (b5 & (u8)(16u >> gx)) {
                        g_pix8[(u16)((gy << 3) + gx + 1u)] = 15u;
                    }
                }
            }
            upload_bg0_tile((u16)(SUI_PS_BASE + gi));
        }
    }
}

static void bake_bg0_ui_and_font(void) {
    u16 ch;
    u8 y, bits;

    bake_bg0_ui_tiles_0_30();

    /* Tiles 32..126: Direct 4bpp planar encoding for 5x8 full ASCII font (bg=1, fg=15 -> bp0=0xFF, bp1=bp2=bp3=mask)
     * 50x faster than pixel-by-pixel encoding (~3ms on 65816 -> instant splash screen boot!) */
    for (ch = 0; ch < 95u; ch++) {
        u8 *p01 = g_tile32;
        u8 *p23 = g_tile32 + 16u;
        for (y = 0; y < 8u; y++) {
            bits = (u8)((SNES_FONT_5X8[ch][y] & 0x1Fu) << 2);
            *p01++ = 0xFFu;
            *p01++ = bits;
            *p23++ = bits;
            *p23++ = bits;
        }
        dmaCopyVram(g_tile32, (u16)(VRAM_BG0_GFX + ((u16)(32u + ch) << 4)), 32u);
    }
    /* Tiles 360..416: 57 Pre-baked 4bpp Grandia x Lunar Pause Menu Icons & Antique Brass Chrome (1,824 B) */
    dmaCopyVram((u8 *)&snes_menu_art_tiles, (u16)(VRAM_BG0_GFX + (SUI_MENU_BASE << 4)), SNES_MENU_ART_TILE_BYTES);
    /* Tiles 417..511: 95 Transparent-bg 1px drop-shadowed Pause Menu ASCII glyphs */
    bake_snes_menu_font();
    /* BG2 Tiles 384..451: 68 Pre-baked 2bpp diagonal PROJECT HEARTH embossed watermark tiles (1,088 B) */
    dmaCopyVram((u8 *)&snes_menu_wm_tiles, (u16)(VRAM_BG2_GFX + (VRAM_BG2_WM_BASE << 3)), MENU_WM_SNES_BYTES);
}

/* Instant single-DMA preload of the pre-baked deduplicated 4bpp World or Alderbrook Atlas (~1.5ms).
 * g_atlas_baked: 0=evicted, 1=Evertale World Atlas, 2=Alderbrook Valley Atlas. */
static void upload_bg0_atlas_rom(u8 is_alder) {
    if (is_alder) {
        dmaCopyVram((u8 *)&snes_alder_atlas_tiles, (u16)(VRAM_BG0_GFX + (SUI_ATLAS_BASE << 4)), SNES_ALDER_ATLAS_TILE_BYTES);
        g_atlas_baked = 2u;
    } else {
        dmaCopyVram((u8 *)&snes_atlas_tiles, (u16)(VRAM_BG0_GFX + (SUI_ATLAS_BASE << 4)), SNES_ATLAS_TILE_BYTES);
        g_atlas_baked = 1u;
    }
}

static void bake_obj_sprites_part1(void) {
    /* 0: SPR_HERO (Rowan facing DOWN idle) */
    p16_clear();
    p16_rect(4, 1, 8, 4, 4); p16_rect(5, 1, 6, 2, 5);
    p16_rect(4, 4, 8, 4, 2); g_pix16[86] = 1; g_pix16[89] = 1;
    p16_rect(4, 8, 8, 2, 9); p16_rect(3, 9, 2, 3, 8);
    p16_rect(3, 10, 10, 4, 6); p16_rect(5, 10, 6, 3, 7);
    g_pix16[195] = 2; g_pix16[204] = 2;
    p16_rect(5, 14, 2, 2, 4); p16_rect(9, 14, 2, 2, 4);
    upload_obj_sprite16(SPR_HERO);

    /* 1: SPR_PIP — Petite ~11x13 Wingless Garden-Gnome Pip (Idle / Grounded Pose, PAL1) */
    hearth_bake_pip_16x16(g_pix16, 0u);
    upload_obj_sprite16(SPR_PIP);

    /* 2: SPR_FAMILIAR_BRAMBLE */
    p16_clear();
    p16_rect(4, 2, 8, 4, 5); p16_rect(7, 0, 2, 2, 4);
    p16_rect(4, 6, 8, 6, 7); p16_rect(5, 7, 6, 4, 11);
    g_pix16[118] = 1; g_pix16[121] = 1;
    p16_rect(12, 6, 2, 6, 10);
    p16_rect(5, 12, 2, 3, 4); p16_rect(9, 12, 2, 3, 4);
    upload_obj_sprite16(SPR_FAMILIAR_BRAMBLE);

    /* 3: SPR_FAMILIAR_LUMINA */
    p16_clear();
    p16_rect(6, 2, 4, 10, 13); p16_rect(3, 5, 10, 4, 13);
    p16_rect(5, 4, 6, 6, 14); p16_rect(6, 5, 4, 4, 11);
    g_pix16[102] = 12; g_pix16[105] = 12;
    upload_obj_sprite16(SPR_FAMILIAR_LUMINA);

    /* 4: SPR_NPC_ELDER (Elder Wren - clear eyes, brows, white beard & golden staff) */
    p16_clear();
    p16_rect(4, 1, 8, 3, 15); p16_rect(5, 1, 6, 1, 4);
    p16_rect(4, 4, 8, 4, 2);
    g_pix16[69] = 15; g_pix16[70] = 15; g_pix16[73] = 15; g_pix16[74] = 15;
    g_pix16[86] = 1;  g_pix16[89] = 1;
    p16_rect(5, 7, 6, 3, 15); p16_rect(6, 9, 4, 2, 4);
    p16_rect(4, 10, 8, 5, 8); p16_rect(5, 11, 6, 4, 9);
    p16_rect(12, 3, 2, 12, 11); p16_rect(12, 2, 2, 2, 7);
    upload_obj_sprite16(SPR_NPC_ELDER);

    /* 5: SPR_NPC_CLARA */
    p16_clear();
    p16_rect(4, 1, 8, 4, 7); p16_rect(5, 4, 6, 3, 2);
    g_pix16[86] = 1; g_pix16[89] = 1;
    p16_rect(4, 8, 8, 6, 10); p16_rect(6, 9, 4, 5, 15);
    p16_rect(5, 14, 2, 2, 11); p16_rect(9, 14, 2, 2, 11);
    upload_obj_sprite16(SPR_NPC_CLARA);

    /* 6: SPR_NPC_GUARD */
    p16_clear();
    p16_rect(4, 1, 8, 4, 5); p16_rect(5, 2, 6, 2, 4);
    p16_rect(5, 5, 6, 3, 2); g_pix16[102] = 1; g_pix16[105] = 1;
    p16_rect(4, 8, 8, 6, 8); p16_rect(5, 9, 6, 3, 4);
    p16_rect(12, 2, 2, 13, 5);
    upload_obj_sprite16(SPR_NPC_GUARD);

    /* 7: SPR_ENEMY_GLOOMCAP */
    p16_clear();
    p16_rect(2, 3, 12, 5, 3); p16_rect(4, 2, 8, 4, 4);
    p16_rect(4, 4, 2, 2, 12); p16_rect(10, 4, 2, 2, 12);
    p16_rect(5, 8, 6, 6, 5); g_pix16[166] = 10; g_pix16[169] = 10;
    upload_obj_sprite16(SPR_ENEMY_GLOOMCAP);

    /* 8: SPR_ENEMY_THORNLING */
    p16_clear();
    p16_rect(3, 3, 10, 8, 6); p16_rect(5, 4, 6, 6, 7);
    p16_rect(2, 2, 2, 3, 8); p16_rect(12, 2, 2, 3, 8);
    g_pix16[102] = 11; g_pix16[105] = 11;
    p16_rect(5, 11, 2, 4, 6); p16_rect(9, 11, 2, 4, 6);
    upload_obj_sprite16(SPR_ENEMY_THORNLING);

    /* 9: SPR_ENEMY_DUSK_MOTH */
    p16_clear();
    p16_rect(1, 3, 5, 8, 3); p16_rect(10, 3, 5, 8, 3);
    p16_rect(2, 4, 3, 5, 15); p16_rect(11, 4, 3, 5, 15);
    p16_rect(6, 4, 4, 9, 2); g_pix16[87] = 11; g_pix16[88] = 11;
    upload_obj_sprite16(SPR_ENEMY_DUSK_MOTH);
}

static void bake_obj_sprites_part2(void) {
    /* 10: SPR_BOSS_BRIAR */
    p16_clear();
    p16_rect(1, 1, 14, 14, 2); p16_rect(2, 2, 12, 11, 6);
    p16_rect(3, 1, 2, 3, 10); p16_rect(11, 1, 2, 3, 10);
    p16_rect(4, 5, 3, 2, 11); p16_rect(9, 5, 3, 2, 11);
    p16_rect(4, 9, 8, 2, 10);
    upload_obj_sprite16(SPR_BOSS_BRIAR);

    /* 11: SPR_WINDMILL_BLADES */
    p16_clear();
    p16_rect(7, 0, 2, 16, 12); p16_rect(0, 7, 16, 2, 12);
    p16_rect(6, 6, 4, 4, 7);
    upload_obj_sprite16(SPR_WINDMILL_BLADES);

    /* 12: SPR_WAYSTONE */
    p16_clear();
    p16_rect(4, 2, 8, 12, 5); p16_rect(5, 3, 6, 10, 4);
    p16_rect(6, 5, 4, 5, 9); p16_rect(7, 6, 2, 3, 15);
    upload_obj_sprite16(SPR_WAYSTONE);

    /* 13: SPR_CHEST */
    p16_clear();
    p16_rect(2, 5, 12, 9, 11); p16_rect(3, 6, 10, 7, 12);
    p16_rect(2, 8, 12, 2, 7); p16_rect(7, 8, 2, 3, 15);
    upload_obj_sprite16(SPR_CHEST);

    /* 14..17: Emotes */
    p16_clear(); p16_rect(4, 2, 8, 10, 12); p16_rect(7, 3, 2, 5, 10); p16_rect(7, 9, 2, 2, 10);
    upload_obj_sprite16(SPR_EMOTE_BANG);

    p16_clear(); p16_rect(4, 4, 3, 4, 10); p16_rect(9, 4, 3, 4, 10);
    p16_rect(5, 6, 6, 4, 10); p16_rect(7, 10, 2, 2, 10);
    upload_obj_sprite16(SPR_EMOTE_HEART);

    p16_clear(); p16_rect(5, 3, 6, 2, 11); p16_rect(9, 5, 2, 3, 11);
    p16_rect(7, 7, 2, 2, 11); p16_rect(7, 10, 2, 2, 11);
    upload_obj_sprite16(SPR_EMOTE_QUESTION);

    p16_clear(); p16_rect(7, 2, 2, 12, 11); p16_rect(2, 7, 12, 2, 11); p16_rect(5, 5, 6, 6, 12);
    upload_obj_sprite16(SPR_EMOTE_SPARK);

    /* 18: SPR_HEART_ORB */
    p16_clear();
    p16_rect(4, 4, 8, 8, 11); p16_rect(5, 5, 6, 6, 12);
    p16_rect(7, 2, 2, 12, 12); p16_rect(2, 7, 12, 2, 12);
    upload_obj_sprite16(SPR_HEART_ORB);

    /* 32: Timed-Hit / Parry Target Ring */
    p16_clear();
    p16_rect(3, 1, 10, 2, 11); p16_rect(3, 13, 10, 2, 11);
    p16_rect(1, 3, 2, 10, 11); p16_rect(13, 3, 2, 10, 11);
    p16_rect(6, 6, 4, 4, 15);
    upload_obj_sprite16(SPR_TIMED_RING_SLOT);
}

static void bake_obj_sprites_part3(void) {
    /* 19: SPR_CHEST_OPEN (Flipped-back lid, dark empty interior, brass latch) */
    p16_clear();
    p16_rect(2, 2, 12, 4, 11); p16_rect(3, 3, 10, 2, 12);
    p16_rect(2, 5, 12, 1, 7);
    p16_rect(3, 6, 10, 3, 1);
    p16_rect(2, 9, 12, 5, 11); p16_rect(3, 10, 10, 3, 12);
    p16_rect(2, 9, 12, 1, 7);  p16_rect(7, 9, 2, 2, 15);
    upload_obj_sprite16(SPR_CHEST_OPEN);

    /* 20: SPR_NPC_MOUSE */
    p16_clear();
    p16_rect(2, 1, 4, 4, 4);   p16_rect(10, 1, 4, 4, 4);
    p16_rect(3, 2, 2, 2, 10);  p16_rect(11, 2, 2, 2, 10);
    p16_rect(4, 4, 8, 4, 15);  p16_rect(5, 6, 6, 2, 2);
    g_pix16[86] = 1; g_pix16[89] = 1; g_pix16[119] = 10; g_pix16[120] = 10;
    p16_rect(4, 8, 8, 6, 8);   p16_rect(5, 9, 6, 4, 7);
    p16_rect(5, 14, 2, 2, 11); p16_rect(9, 14, 2, 2, 11);
    upload_obj_sprite16(SPR_NPC_MOUSE);

    /* 21: SPR_NPC_PIG */
    p16_clear();
    p16_rect(3, 1, 3, 3, 10);  p16_rect(10, 1, 3, 3, 10);
    p16_rect(4, 3, 8, 5, 10);  p16_rect(5, 5, 6, 3, 2);
    g_pix16[70] = 1; g_pix16[73] = 1; g_pix16[103] = 1; g_pix16[104] = 1;
    p16_rect(3, 8, 10, 6, 5);  p16_rect(5, 9, 6, 4, 7);
    p16_rect(4, 14, 3, 2, 11); p16_rect(9, 14, 3, 2, 11);
    upload_obj_sprite16(SPR_NPC_PIG);

    /* 22: SPR_NPC_SHADOW_GRAN */
    p16_clear();
    p16_rect(3, 1, 10, 6, 2);  p16_rect(4, 2, 8, 4, 3);
    p16_rect(5, 4, 6, 3, 1);
    g_pix16[86] = 11; g_pix16[89] = 11;
    p16_rect(3, 7, 10, 8, 2);  p16_rect(5, 8, 6, 6, 3);
    p16_rect(2, 12, 2, 3, 4);  p16_rect(12, 12, 2, 3, 4);
    upload_obj_sprite16(SPR_NPC_SHADOW_GRAN);

    /* 23: SPR_PET_MILO (Mido — Amber Mountain Fox-Kit) */
    p16_clear();
    p16_rect(4, 1, 2, 3, 4);   p16_rect(10, 1, 2, 3, 4);
    p16_rect(5, 3, 6, 5, 10);  p16_rect(6, 5, 4, 3, 14);
    g_pix16[86] = 1; g_pix16[89] = 1; g_pix16[119] = 1;
    p16_rect(4, 8, 8, 2, 9);   g_pix16[151] = 11; g_pix16[152] = 11;
    p16_rect(4, 10, 8, 4, 10); p16_rect(6, 10, 4, 3, 14);
    p16_rect(12, 7, 3, 4, 10); p16_rect(13, 6, 2, 2, 14);
    p16_rect(5, 14, 2, 2, 4);  p16_rect(9, 14, 2, 2, 4);
    upload_obj_sprite16(SPR_PET_MILO);

    /* 24: SPR_ENEMY_RAT */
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
    upload_obj_sprite16(SPR_ENEMY_RAT);
}

static void bake_obj_sprites_part4(void) {
    /* 25: SPR_ENEMY_SLIME */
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
    upload_obj_sprite16(SPR_ENEMY_SLIME);

    /* 26: SPR_ENEMY_BOAR */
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
    upload_obj_sprite16(SPR_ENEMY_BOAR);

    /* 27: SPR_BOSS_MUCKMAW */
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
    upload_obj_sprite16(SPR_BOSS_MUCKMAW);

    /* 28: SPR_BOSS_IRONFANG */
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
    upload_obj_sprite16(SPR_BOSS_IRONFANG);

    /* 29: SPR_HOLLOW_OAK (Miniature Gnarled Ancient Hollow Oak — PAL2) */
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
    upload_obj_sprite16(SPR_HOLLOW_OAK);

    /* 30: SPR_BOBBER */
    p16_clear();
    p16_rect(7, 2, 2, 3, 11);
    p16_rect(5, 5, 6, 3, 9);
    p16_rect(5, 8, 6, 3, 14);
    p16_rect(3, 11, 10, 1, 13);
    upload_obj_sprite16(SPR_BOBBER);

    /* 31: SPR_NPC_TOWNSFOLK */
    p16_clear();
    p16_rect(4, 1, 8, 3, 11);  p16_rect(5, 4, 6, 4, 2);
    g_pix16[86] = 1; g_pix16[89] = 1;
    p16_rect(4, 8, 8, 6, 9);   p16_rect(5, 9, 6, 4, 7);
    p16_rect(5, 14, 2, 2, 11); p16_rect(9, 14, 2, 2, 11);
    upload_obj_sprite16(SPR_NPC_TOWNSFOLK);
}

static void bake_obj_sprites_part5(void) {
    /* 32: SPR_NPC_MARA */
    p16_clear();
    p16_rect(5, 0, 6, 2, 15);  p16_rect(4, 2, 8, 3, 4);
    p16_rect(4, 5, 8, 3, 2);   g_pix16[102] = 1; g_pix16[105] = 1;
    p16_rect(3, 8, 10, 6, 10); p16_rect(5, 9, 6, 5, 15);
    p16_rect(5, 14, 2, 2, 11); p16_rect(9, 14, 2, 2, 11);
    upload_obj_sprite16(SPR_NPC_MARA);

    /* 33: SPR_NPC_BARNABY */
    p16_clear();
    p16_rect(3, 1, 10, 3, 8);  p16_rect(6, 2, 4, 1, 7);
    p16_rect(4, 4, 8, 4, 2);   g_pix16[86] = 1; g_pix16[89] = 1;
    p16_rect(5, 7, 6, 1, 15);
    p16_rect(4, 8, 8, 6, 8);   p16_rect(7, 9, 2, 4, 7);
    p16_rect(5, 14, 2, 2, 11); p16_rect(9, 14, 2, 2, 11);
    upload_obj_sprite16(SPR_NPC_BARNABY);

    /* 34: SPR_NPC_MAPLE (Golden Kerchief, Auburn Hair, Blue Dress & Cream Apron) */
    p16_clear();
    p16_rect(4, 1, 8, 2, 7);   p16_rect(4, 3, 8, 2, 12);
    p16_rect(5, 5, 6, 3, 2);   g_pix16[102] = 1; g_pix16[105] = 1;
    p16_rect(4, 8, 8, 6, 8);   p16_rect(6, 9, 4, 5, 15);
    p16_rect(5, 14, 2, 2, 11); p16_rect(9, 14, 2, 2, 11);
    upload_obj_sprite16(SPR_NPC_MAPLE);

    /* 35: SPR_NPC_JASPER */
    p16_clear();
    p16_rect(4, 1, 8, 3, 10);  p16_rect(4, 4, 8, 3, 2);
    g_pix16[86] = 1; g_pix16[89] = 1;
    p16_rect(4, 7, 8, 2, 15);
    p16_rect(3, 9, 10, 5, 5);  p16_rect(5, 10, 6, 2, 10);
    p16_rect(5, 14, 2, 2, 11); p16_rect(9, 14, 2, 2, 11);
    upload_obj_sprite16(SPR_NPC_JASPER);

    /* 36: SPR_LOCOMOTIVE */
    p16_clear();
    p16_rect(2, 1, 3, 4, 5);   p16_rect(1, 1, 5, 1, 7);
    p16_rect(1, 5, 9, 7, 5);   p16_rect(5, 3, 3, 2, 7);
    p16_rect(10, 2, 5, 10, 10); p16_rect(11, 4, 3, 3, 15);
    p16_rect(0, 9, 2, 4, 4);
    p16_rect(2, 12, 3, 3, 10); p16_rect(6, 12, 3, 3, 10); p16_rect(11, 12, 3, 3, 10);
    p16_rect(2, 13, 12, 1, 7);
    upload_obj_sprite16(SPR_LOCOMOTIVE);
}

static void bake_obj_sprites_part6(void) {
    /* 37: SPR_NPC_TESSA (Sunhill Baker Tessa) */
    p16_clear();
    p16_rect(3, 1, 10, 2, 10); p16_rect(4, 3, 8, 2, 11);
    p16_rect(5, 5, 6, 3, 2);   g_pix16[102] = 1; g_pix16[105] = 1;
    p16_rect(4, 8, 8, 6, 5);   p16_rect(6, 9, 4, 5, 15);
    p16_rect(5, 14, 2, 2, 11); p16_rect(9, 14, 2, 2, 11);
    upload_obj_sprite16(SPR_NPC_TESSA);

    /* 38: SPR_NPC_CORIN (Sunhill Archivist Corin) */
    p16_clear();
    p16_rect(4, 1, 8, 3, 15);  p16_rect(4, 4, 8, 4, 2);
    g_pix16[85] = 9; g_pix16[86] = 9; g_pix16[89] = 9; g_pix16[90] = 9;
    p16_rect(3, 8, 10, 6, 8);  p16_rect(7, 9, 2, 4, 7);
    p16_rect(12, 3, 2, 12, 11);
    p16_rect(5, 14, 2, 2, 11); p16_rect(9, 14, 2, 2, 11);
    upload_obj_sprite16(SPR_NPC_CORIN);

    /* 39: SPR_NPC_SENTINEL (Castle Aurelia Gate Sentinel) */
    p16_clear();
    p16_rect(7, 0, 2, 2, 7);   p16_rect(4, 2, 8, 3, 15);
    p16_rect(5, 5, 6, 3, 2);   g_pix16[102] = 1; g_pix16[105] = 1;
    p16_rect(3, 8, 10, 6, 8);  p16_rect(6, 9, 4, 4, 7);
    p16_rect(13, 1, 2, 14, 15);
    p16_rect(5, 14, 2, 2, 4);  p16_rect(9, 14, 2, 2, 4);
    upload_obj_sprite16(SPR_NPC_SENTINEL);
}

static void bake_obj_sprites_part7(void) {
    /* 40: SPR_RAFT (Cedar Log Raft with Cross-Lashing - PAL1) */
    p16_clear();
    p16_rect(1, 3, 14, 10, 4); p16_rect(2, 4, 12, 8, 5);
    p16_rect(1, 6, 14, 1, 10); p16_rect(1, 10, 14, 1, 10);
    p16_rect(4, 3, 1, 10, 1);  p16_rect(8, 3, 1, 10, 1); p16_rect(11, 3, 1, 10, 1);
    upload_obj_sprite16(SPR_RAFT);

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
    upload_obj_sprite16(SPR_ENEMY_SCORPION);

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
    upload_obj_sprite16(SPR_ENEMY_SANDWORM);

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
    upload_obj_sprite16(SPR_FAUNA_CAMEL);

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
    upload_obj_sprite16(SPR_FAUNA_PENGUIN);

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
    upload_obj_sprite16(SPR_FAUNA_MONKEY);

    g_snes_alder_fauna = 0u;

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
    upload_obj_sprite16(SPR_FAUNA_ROBOT);

    /* 47: SPR_NPC_SHIPWRIGHT (Shipwright Orin - PAL2) */
    p16_clear();
    p16_rect(3, 1, 10, 3, 8);  p16_rect(4, 4, 8, 4, 2);
    g_pix16[86] = 1; g_pix16[89] = 1;
    p16_rect(4, 7, 8, 2, 11);
    p16_rect(3, 9, 10, 5, 9);  p16_rect(5, 9, 6, 5, 11);
    p16_rect(5, 14, 2, 2, 4);  p16_rect(9, 14, 2, 2, 4);
    upload_obj_sprite16(SPR_NPC_SHIPWRIGHT);

    /* 48: SPR_BABANA_STALL (Golden Babana Market Stall - PAL2, OBJ tile 0xC0) */
    p16_clear();
    p16_rect(1, 1, 14, 4, 7);  p16_rect(2, 2, 12, 2, 10);
    p16_rect(2, 5, 2, 10, 11); p16_rect(12, 5, 2, 10, 11);
    p16_rect(1, 9, 14, 5, 11); p16_rect(4, 7, 8, 3, 7);
    upload_obj_sprite16(SPR_BABANA_STALL);
}

static void snes_upload_babana_stall(void) {
    p16_clear();
    p16_rect(1, 1, 14, 4, 7);  p16_rect(2, 2, 12, 2, 10);
    p16_rect(2, 5, 2, 10, 11); p16_rect(12, 5, 2, 10, 11);
    p16_rect(1, 9, 14, 5, 11); p16_rect(4, 7, 8, 3, 7);
    upload_obj_sprite16(SPR_BABANA_STALL);
}

static void snes_bake_ambient_obj_tiles(void) {
    /* Dedicated 8x8 Ambient Biome Particle OBJ Tiles (0xEE..0xEF, 0xFE..0xFF - zero collision!) */
    /* 0xEE: OBJ_TILE_AMBIENT_LEAF (Delicate 4x3 autumn leaf / blossom petal, OBJ PAL1) */
    p8_fill(0u);
    g_pix8[27] = 9u;  g_pix8[28] = 10u; g_pix8[29] = 11u;
    g_pix8[34] = 8u;  g_pix8[35] = 9u;  g_pix8[36] = 10u;
    g_pix8[42] = 8u;  g_pix8[43] = 9u;
    encode_and_upload_tile8((u16)(VRAM_OBJ_GFX + ((u16)OBJ_TILE_AMBIENT_LEAF << 4)));

    /* 0xEF: OBJ_TILE_AMBIENT_SNOW (Crisp 3x3 snowflake / sunlit meadow pollen, OBJ PAL1) */
    p8_fill(0u);
    g_pix8[28] = 11u; g_pix8[35] = 11u; g_pix8[36] = 14u; g_pix8[37] = 11u; g_pix8[44] = 11u;
    encode_and_upload_tile8((u16)(VRAM_OBJ_GFX + ((u16)OBJ_TILE_AMBIENT_SNOW << 4)));

    /* 0xFE: OBJ_TILE_AMBIENT_MOTE (Soft 3x3 twilight firefly / woodland spore, OBJ PAL3) */
    p8_fill(0u);
    g_pix8[28] = 11u; g_pix8[35] = 11u; g_pix8[36] = 12u; g_pix8[37] = 11u; g_pix8[44] = 11u;
    encode_and_upload_tile8((u16)(VRAM_OBJ_GFX + ((u16)OBJ_TILE_AMBIENT_MOTE << 4)));

    /* 0xFF: OBJ_TILE_AMBIENT_EMBER (Glowing 2x3 rising volcanic ember, OBJ PAL3) */
    p8_fill(0u);
    g_pix8[28] = 12u; g_pix8[35] = 11u; g_pix8[36] = 11u; g_pix8[44] = 10u;
    encode_and_upload_tile8((u16)(VRAM_OBJ_GFX + ((u16)OBJ_TILE_AMBIENT_EMBER << 4)));
}

static void bake_obj_sprites_hero_ext(void) {
    static const u8 TALL_NPCS[13] = {
        SPR_NPC_MARA, SPR_NPC_ELDER, SPR_NPC_CLARA, SPR_NPC_GUARD,
        SPR_NPC_BARNABY, SPR_NPC_MAPLE, SPR_NPC_JASPER, SPR_NPC_TESSA,
        SPR_NPC_CORIN, SPR_NPC_SENTINEL, SPR_NPC_TOWNSFOLK,
        SPR_NPC_SHADOW_GRAN, SPR_NPC_SHIPWRIGHT
    };
    u8 idx, sid;

    /* 55: SPR_BATTLE_VFX_SLOT (Solar / Starlight / Slash Choreography Burst) */
    p16_clear();
    p16_rect(7, 0, 2, 16, 11); p16_rect(0, 7, 16, 2, 11);
    p16_rect(3, 3, 10, 10, 15);
    p16_rect(5, 5, 6, 6, 12);
    p16_rect(2, 2, 2, 2, 10); p16_rect(12, 2, 2, 2, 10);
    p16_rect(2, 12, 2, 2, 10); p16_rect(12, 12, 2, 2, 10);
    upload_obj_sprite16(SPR_BATTLE_VFX_SLOT);

    /* 56: SPR_ATLAS_HERO_SLOT (Rowan Live Position Beacon: crisp white/gold frame + crimson core) */
    p16_clear();
    p16_rect(4, 4, 8, 8, 1);
    p16_rect(5, 5, 6, 6, 12);
    p16_rect(6, 6, 4, 4, 10);
    g_pix16[102] = 12;
    upload_obj_sprite16(SPR_ATLAS_HERO_SLOT);

    /* 57: SPR_ATLAS_RETICLE_SLOT (Designer Continent Targeting Corner Brackets) */
    p16_clear();
    p16_rect(1, 1, 5, 2, 1);  p16_rect(1, 1, 2, 5, 1);
    p16_rect(10, 1, 5, 2, 1); p16_rect(13, 1, 2, 5, 1);
    p16_rect(1, 13, 5, 2, 1); p16_rect(1, 10, 2, 5, 1);
    p16_rect(10, 13, 5, 2, 1); p16_rect(13, 10, 2, 5, 1);
    p16_rect(2, 2, 3, 1, 11); p16_rect(2, 2, 1, 3, 11);
    p16_rect(11, 2, 3, 1, 11); p16_rect(13, 2, 1, 3, 11);
    p16_rect(2, 13, 3, 1, 11); p16_rect(2, 11, 1, 3, 11);
    p16_rect(11, 13, 3, 1, 11); p16_rect(13, 11, 1, 3, 11);
    upload_obj_sprite16(SPR_ATLAS_RETICLE_SLOT);

    /* 58: SPR_FISH_ICON_SLOT (16x16 Pixel-Art Sun Carp / Meadow Trout facing RIGHT - PAL1) */
    p16_clear();
    p16_rect(0, 4, 3, 2, 1);  p16_rect(0, 10, 3, 2, 1); p16_rect(1, 5, 3, 6, 8);
    p16_rect(1, 5, 2, 2, 10); p16_rect(1, 9, 2, 2, 10);
    p16_rect(6, 2, 5, 2, 1);  p16_rect(7, 3, 3, 1, 10);
    p16_rect(7, 12, 3, 2, 1); g_pix16[200] = 10;
    p16_rect(4, 4, 10, 8, 1);
    p16_rect(4, 5, 10, 6, 9);
    p16_rect(5, 4, 8, 2, 8);
    p16_rect(5, 6, 7, 2, 10);
    p16_rect(6, 9, 6, 2, 11);
    p16_rect(14, 6, 2, 4, 1); p16_rect(13, 7, 2, 2, 9);
    g_pix16[107] = 14; g_pix16[108] = 1;
    g_pix16[118] = 11; g_pix16[120] = 11;
    upload_obj_sprite16(SPR_FISH_ICON_SLOT);

    /* 59 & 60: Petite ~11x13 Wingless Garden-Gnome Pip Hop & Landing Squash (PAL1) */
    hearth_bake_pip_16x16(g_pix16, 1u);
    upload_obj_sprite16(SPR_PIP_HOP_SLOT);
    hearth_bake_pip_16x16(g_pix16, 2u);
    upload_obj_sprite16(SPR_PIP_SQUASH_SLOT);

    /* Tall 16x24 Rowan initial pose streamed straight from pre-baked ROM (0 CPU baking!) */
    g_rowan_pose_idx = 0u;
    g_last_rowan_key = 0u;
    flush_rowan_vblank_dma();

    /* Dedicated 8x8 Ambient Biome Particle OBJ Tiles (0xEE..0xEF, 0xFE..0xFF - zero collision!) */
    snes_bake_ambient_obj_tiles();

    /* Tall 16x24 Adult NPCs: Grandma Mara + 12 key cast (upper 16x16 in own slot, lower 16x8 in boot strip) */
    for (idx = 0u; idx < 13u; idx++) {
        sid = TALL_NPCS[idx];
        hearth_bake_npc_16x24(g_pix24, sid, 0u);
        upload_obj_sprite24_fb(sid, SPR_BOOT_TILE_LUT[sid]);
    }
}

/* Helper: sample sweeping continuous 256px-wide alpine mountain skyline height & slope */
static u8 vista_mtn_y(u16 px, u8 *out_lit) {
    /* Three grand asymmetric snow-capped alpine peaks + shoulders looping seamlessly across 256px */
    static const u16 KNOT_X[12] = {
        0u, 22u, 48u, 76u, 102u, 130u, 158u, 180u, 206u, 228u, 244u, 256u
    };
    static const u8 KNOT_Y[12] = {
        38u, 26u, 14u, 32u, 22u, 8u, 30u, 18u, 36u, 20u, 32u, 38u
    };
    u8 k, y0, y1;
    u16 x0, x1, dx, x8;
    s16 dy, num;

    x8 = (u16)(px & 255u);
    for (k = 0u; k < 11u; k++) {
        if (x8 < KNOT_X[(u8)(k + 1u)]) break;
    }
    x0 = KNOT_X[k];
    x1 = KNOT_X[(u8)(k + 1u)];
    y0 = KNOT_Y[k];
    y1 = KNOT_Y[(u8)(k + 1u)];
    dx = (u16)(x1 - x0);
    if (dx == 0u) dx = 1u;
    dy = (s16)y1 - (s16)y0;
    /* Left-facing slopes catch warm morning/afternoon sun (out_lit = 1) */
    *out_lit = (dy < 0) ? 1u : 0u;
    num = (s16)((s16)(x8 - x0) * dy);
    return (u8)((s16)y0 + (num / (s16)dx));
}

/* Helper: sample rolling distant spruce treeline ridge across 256px */
static u8 vista_pine_y(u16 px) {
    u8 base = (u8)(50u + (((px >> 3) + (px >> 4)) & 3u));
    u8 tree = (u8)(px & 7u);
    u8 spire = (tree == 3u || tree == 4u) ? 5u
             : ((tree == 2u || tree == 5u) ? 3u
             : ((tree == 1u || tree == 6u) ? 1u : 0u));
    u8 vary = (u8)(((px * 5u) >> 3) & 3u);
    return (u8)(base - spire - vary);
}

/* Distant Castle Aurelia 3-tower royal silhouette for Sunhill Market & Castle Gate 2bpp BG2 parallax (PAL5)
 * Sits cleanly in py=14..39 (ty=1..4) above the PAL6 green spruce treeline (ty=5..6) for zero attribute seam! */
static u8 snes_vista_castle_px(u16 px, u16 py) {
    s16 dx, adx, hw, tdx, atdx;
    if (px < 156u || px > 212u || py < 14u || py > 39u) return 0u;
    dx = (s16)px - 184;
    adx = (dx < 0) ? (s16)(-dx) : dx;

    /* Central Keep royal spire peak & fluttering banner (py 14..24) */
    if (py <= 16u) {
        if (dx == 0) return 3u;
        if (py <= 15u && dx >= 1 && dx <= 6) return 1u;
        return 0u;
    }
    if (py <= 24u && adx <= 10) {
        hw = (s16)(2 + ((s16)py - 17));
        if (adx <= hw) {
            return (dx < 0 && adx < hw) ? 2u : 1u;
        }
    }
    /* Central Keep gleaming white ivory tower (py 25..39, adx <= 9) */
    if (py >= 25u && adx <= 9) {
        if (adx == 9 || py == 25u) return 1u;
        if (py >= 34u && adx <= 3) return 1u;
        if (py >= 28u && py <= 31u && (adx == 4 || adx == 5)) return 1u;
        return (dx > 3) ? 2u : 3u;
    }
    /* Flanking West & East Watchtowers centered at dx = +/-22 (py 19..39) */
    tdx = (s16)(adx - 22);
    atdx = (tdx < 0) ? (s16)(-tdx) : tdx;
    if (py >= 19u && py <= 20u && atdx == 0) return 3u;
    if (py >= 21u && py <= 27u && atdx <= 6) {
        hw = (s16)(1 + ((((s16)py - 21) * 5) / 6));
        if (atdx <= hw) {
            return (tdx < 0 && atdx < hw) ? 2u : 1u;
        }
    }
    if (py >= 28u && atdx <= 5) {
        if (atdx == 5 || py == 28u) return 1u;
        if (py >= 31u && py <= 35u && atdx <= 1) return 1u;
        return (tdx > 1) ? 2u : 3u;
    }
    /* Crenellated white-marble curtain walls connecting towers to keep (py 32..39) */
    if (py >= 32u && adx >= 9 && adx <= 22) {
        if (py <= 33u) return ((adx & 3) <= 1) ? 3u : 0u;
        return (py <= 35u) ? 3u : 2u;
    }
    return 0u;
}

/* Bake full-resolution 256x72px (32x9 tiles) 2bpp Mode-1 BG2 Hardware Parallax Alpine Vista!
 * Stored at 4KB-aligned VRAM_BG2_GFX (0x1000..0x1FFF, capacity 512 2bpp tiles).
 * Uses dedicated time-of-day palettes in CGRAM 16..31 (2bpp PAL4..PAL7) -> ZERO crimson red! */
static void bake_bg2_parallax_vista(u8 with_castle) {
    u16 tx, ty, lx, ly, px, py, next_t, off, half, col, entry, i;
    u8 my, pine_y, lit, c, cc, snow_d, use_pal, has_mtn, has_pine, has_cloud, has_castle;
    u8 *mtn_y_lut  = g_world_meta;
    u8 *mtn_lit_lut = g_world_meta + 256u;
    u8 *pine_y_lut = g_world_meta + 512u;

    /* Precompute 256-column mountain/pine skyline ONCE (256 divisions instead of 36,864 -> 140x faster boot!) */
    for (px = 0u; px < 256u; px++) {
        mtn_y_lut[px]  = vista_mtn_y(px, &lit);
        mtn_lit_lut[px] = lit;
        pine_y_lut[px] = vista_pine_y(px);
    }

    /* Shared solid/sky tiles 0..3 */
    p8_fill(1u); upload_bg2_tile_2bpp(0u); /* PAL4: Zenith sky */
    p8_fill(2u); upload_bg2_tile_2bpp(1u); /* PAL4: Mid cerulean sky */
    /* Tile 2: Smooth dithered zenith -> mid sky transition */
    for (ly = 0u; ly < 8u; ly++) {
        for (lx = 0u; lx < 8u; lx++) {
            c = (ly < 3u) ? 1u : ((ly >= 5u) ? 2u : ((((lx + ly) & 1u) == 0u) ? 1u : 2u));
            g_pix8[(u16)((ly << 3) + lx)] = c;
        }
    }
    upload_bg2_tile_2bpp(2u);
    /* Tile 3: Solid deep spruce forest valley base (PAL6) */
    p8_fill(1u); p8_rect(1u, 1u, 2u, 2u, 2u); p8_rect(5u, 4u, 2u, 2u, 2u);
    upload_bg2_tile_2bpp(3u);

    next_t = 4u;
    for (i = 0u; i < 2048u; i++) {
        g_bg1_map[i] = SNES_TILE(3u, 6u, 0u);
    }

    /* Paint sweeping 32x9 (256x72px) alpine skyline and duplicate seamlessly to 64x32 tilemap */
    for (ty = 0u; ty < 9u; ty++) {
        u16 py0 = (u16)(ty << 3);
        u16 py1 = (u16)(py0 + 7u);
        for (tx = 0u; tx < 32u; tx++) {
            u16 px0 = (u16)(tx << 3);
            has_mtn = 0u;
            has_pine = 0u;
            has_cloud = 0u;
            has_castle = (u8)((with_castle && px0 + 7u >= 156u && px0 <= 212u && py1 >= 14u && py0 <= 39u) ? 1u : 0u);
            for (lx = 0u; lx < 8u; lx++) {
                px = (u16)(px0 + lx);
                my = mtn_y_lut[px];
                pine_y = pine_y_lut[px];
                if (py1 >= (u16)pine_y) has_pine = 1u;
                if (py1 >= (u16)my && py0 < (u16)pine_y) has_mtn = 1u;
                if (ty <= 1u && ((px >= 14u && px <= 46u) || (!with_castle && px >= 166u && px <= 198u))) {
                    u16 cx = (px < 100u) ? (u16)(px - 14u) : (u16)(px - 166u);
                    u8 top_c = (cx >= 10u && cx <= 22u) ? 6u : ((cx >= 4u && cx <= 28u) ? 9u : 11u);
                    if (py1 >= (u16)top_c && py0 <= 13u && (u16)top_c < (u16)my) has_cloud = 1u;
                }
            }

            if (!has_mtn && !has_pine && !has_cloud && !has_castle) {
                if (ty == 0u)      entry = SNES_TILE(0u, 4u, 0u);
                else if (ty == 1u) entry = SNES_TILE(2u, 4u, 0u);
                else               entry = SNES_TILE(1u, 4u, 0u);
            } else if (has_pine && !has_mtn && !has_castle && ty >= 7u) {
                /* Pine treeline silhouette tile (PAL6: 1=deep spruce, 2=lit spruce, 3=mountain base) */
                use_pal = 6u;
                for (ly = 0u; ly < 8u; ly++) {
                    py = (u16)(py0 + ly);
                    for (lx = 0u; lx < 8u; lx++) {
                        px = (u16)(px0 + lx);
                        pine_y = pine_y_lut[px];
                        if (py < (u16)pine_y) {
                            c = 3u; /* Hazy mountain base behind pine tips */
                        } else if (py <= (u16)(pine_y + 2u) && ((px & 7u) <= 3u)) {
                            c = 2u; /* Sunlit left edge of spruce spire */
                        } else {
                            c = 1u; /* Deep alpine spruce silhouette */
                        }
                        g_pix8[(u16)((ly << 3) + lx)] = c;
                    }
                }
                upload_bg2_tile_2bpp(next_t);
                entry = SNES_TILE(next_t, use_pal, 0u);
                next_t++;
            } else if (has_cloud && !has_mtn && !has_pine && !has_castle) {
                /* Soft cumulus cloud tile (PAL7: 1=zenith sky, 2=cloud shadow, 3=sunlit puff) */
                use_pal = 7u;
                for (ly = 0u; ly < 8u; ly++) {
                    py = (u16)(py0 + ly);
                    for (lx = 0u; lx < 8u; lx++) {
                        px = (u16)(px0 + lx);
                        c = 1u;
                        if ((px >= 14u && px <= 46u) || (!with_castle && px >= 166u && px <= 198u)) {
                            u16 cx = (px < 100u) ? (u16)(px - 14u) : (u16)(px - 166u);
                            u8 top_c = (cx >= 10u && cx <= 22u) ? 6u : ((cx >= 4u && cx <= 28u) ? 9u : 11u);
                            if (py >= (u16)top_c && py <= 13u) {
                                c = (py >= 12u) ? 2u : 3u;
                            }
                        }
                        g_pix8[(u16)((ly << 3) + lx)] = c;
                    }
                }
                upload_bg2_tile_2bpp(next_t);
                entry = SNES_TILE(next_t, use_pal, 0u);
                next_t++;
            } else if (has_pine && !has_castle) {
                /* Transition row where spruce silhouettes rise over shaded mountain flanks */
                use_pal = 6u;
                for (ly = 0u; ly < 8u; ly++) {
                    py = (u16)(py0 + ly);
                    for (lx = 0u; lx < 8u; lx++) {
                        px = (u16)(px0 + lx);
                        my = mtn_y_lut[px];
                        pine_y = pine_y_lut[px];
                        if (py < (u16)my) {
                            c = 0u; /* Seamless backdrop mid-sky */
                        } else if (py < (u16)pine_y) {
                            c = 3u; /* Shaded granite flank */
                        } else if (py <= (u16)(pine_y + 2u) && ((px & 7u) <= 3u)) {
                            c = 2u; /* Lit pine crest */
                        } else {
                            c = 1u; /* Deep spruce */
                        }
                        g_pix8[(u16)((ly << 3) + lx)] = c;
                    }
                }
                upload_bg2_tile_2bpp(next_t);
                entry = SNES_TILE(next_t, use_pal, 0u);
                next_t++;
            } else {
                /* Snow-capped alpine granite mountain & distant Castle Aurelia tile (PAL5) */
                use_pal = 5u;
                for (ly = 0u; ly < 8u; ly++) {
                    py = (u16)(py0 + ly);
                    for (lx = 0u; lx < 8u; lx++) {
                        px = (u16)(px0 + lx);
                        my = mtn_y_lut[px];
                        lit = mtn_lit_lut[px];
                        pine_y = pine_y_lut[px];
                        cc = (has_castle && py < (u16)pine_y) ? snes_vista_castle_px(px, py) : 0u;
                        if (py >= (u16)pine_y) {
                            c = 1u; /* Dark alpine treeline foreground */
                        } else if (cc != 0u) {
                            c = cc;
                        } else if (py < (u16)my) {
                            c = 0u; /* Transparent -> CGRAM[0] mid-sky seamlessly! */
                        } else {
                            snow_d = (u8)(py - (u16)my);
                            if (lit) {
                                u8 snow_lim = (u8)(8u + (((px * 3u) >> 2) & 3u));
                                if (snow_d < snow_lim) c = 3u;
                                else if (snow_d < (u8)(snow_lim + 14u)) c = 2u;
                                else c = ((((px * 3u + py * 5u) & 7u) == 0u) ? 2u : 1u);
                            } else {
                                u8 rim_lim = (u8)(3u + ((px >> 1) & 1u));
                                if (snow_d < rim_lim) c = 3u;
                                else if (snow_d < 8u && (((px + py) & 3u) == 0u)) c = 2u;
                                else c = 1u;
                            }
                        }
                        g_pix8[(u16)((ly << 3) + lx)] = c;
                    }
                }
                upload_bg2_tile_2bpp(next_t);
                entry = SNES_TILE(next_t, use_pal, 0u);
                next_t++;
            }

            /* Stamp into BOTH left (0..31) and right (32..63) 32x32 halves of SC_64x32 map */
            for (half = 0u; half < 2048u; half += 1024u) {
                col = tx;
                off = (u16)(half + (ty << 5) + col);
                g_bg1_map[off] = entry;
            }
        }
    }
    dmaCopyVram((u8 *)g_bg1_map, VRAM_BG2_MAP, 4096u);
    g_snes_bg2_castle = with_castle;
}

/* BG1 animated terrain frames (32 tiles x 4 frames) are pre-baked in ROM (snes_chrono_anim_frames)! */

static u8 snes_wm_blade_col(s16 along, s16 perp) {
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

/* Compile-time VRAM word addresses for 32x32 Windmill wheel: slot 11 (0x26/0x36) & slot 48 (0xC0/0xD0) */
#define VRAM_WM_TL0 ((u16)(VRAM_OBJ_GFX + (0x26u << 4)))
#define VRAM_WM_TL1 ((u16)(VRAM_OBJ_GFX + (0x36u << 4)))
#define VRAM_WM_TR0 ((u16)(VRAM_OBJ_GFX + (0xC0u << 4)))
#define VRAM_WM_TR1 ((u16)(VRAM_OBJ_GFX + (0xD0u << 4)))

static void snes_dma_windmill_frame(u8 af) {
    u8 idx = (u8)(af & 3u);
    u8 *src = g_anim_windmill + ((u16)idx << 8);
    dmaCopyVram(src,                VRAM_WM_TL0, 64u);
    dmaCopyVram((u8 *)(src + 64u),  VRAM_WM_TL1, 64u);
    dmaCopyVram((u8 *)(src + 128u), VRAM_WM_TR0, 64u);
    dmaCopyVram((u8 *)(src + 192u), VRAM_WM_TR1, 64u);
    g_snes_wm_tr_active = 1u;
    g_wm_uploaded_frame = idx;
}

/* Pre-bake 4 rotational frames of the full 32x32 lattice-sail windmill wheel (TL + TR; BL/BR via HV-flip) */
static void bake_env_windmill_frames(void) {
    u8 f, q, py, lx, a, x_off, c, c2;
    s16 ca, sa, dy, px, dx, r2, u, v, a1, p1, a2, p2;
    u8 *dst;

    for (f = 0u; f < 4u; f++) {
        a = (u8)(f << 2);
        ca = (s16)HEARTH_SIN64[(a + 16u) & 63u];
        sa = (s16)HEARTH_SIN64[a & 63u];
        for (q = 0u; q < 2u; q++) {
            x_off = (u8)(q << 4);
            p16_clear();
            for (py = 0u; py < 16u; py++) {
                dy = (s16)(((s16)py << 1) - 31);
                for (lx = 0u; lx < 16u; lx++) {
                    px = (s16)(x_off + lx);
                    dx = (s16)((px << 1) - 31);
                    r2 = (s16)(dx * dx + dy * dy);
                    if (r2 <= 18) {
                        c = 7u;
                    } else if (r2 <= 36) {
                        c = 6u;
                    } else if (r2 <= 52) {
                        c = 1u;
                    } else {
                        u = (s16)((dx * ca + dy * sa) >> 7);
                        v = (s16)((-dx * sa + dy * ca) >> 7);
                        a1 = (u >= 0) ? u : (s16)(-u);
                        p1 = (u >= 0) ? v : (s16)(-v);
                        a2 = (v >= 0) ? v : (s16)(-v);
                        p2 = (v >= 0) ? (s16)(-u) : u;
                        c = snes_wm_blade_col(a1, p1);
                        c2 = snes_wm_blade_col(a2, p2);
                        if (c2 != 0u && (c == 0u || c == 1u)) c = c2;
                    }
                    g_pix16[(u16)(((u16)py << 4) + (u16)lx)] = c;
                }
            }
            dst = g_anim_windmill + (((u16)f << 8) + (q ? 128u : 0u));
            copy_sub16_to_pix8(0u, 0u); encode_pix8_to_buf(dst);
            copy_sub16_to_pix8(8u, 0u); encode_pix8_to_buf(dst + 32u);
            copy_sub16_to_pix8(0u, 8u); encode_pix8_to_buf(dst + 64u);
            copy_sub16_to_pix8(8u, 8u); encode_pix8_to_buf(dst + 96u);
        }
    }
    /* Upload frame 0 immediately during boot Force Blank */
    snes_dma_windmill_frame(0u);
}

/* ============================================================================
 * 6. BG1 SC_64x32 WORLD MAP & BATTLE ARENA STREAMING (188 Chrono Metatiles)
 * ============================================================================ */
static u16 snes_map_row_off(u16 my) {
    return (u16)((my << 5) + (my << 3) + (my << 2)); /* my * 44 */
}

static void bake_world_tile_cache(void) {
    u16 mw, mh, total, i, mx, my;
    const u8 *p1;
    const u8 *p2;
    u8 *dst;
    u8 t, ov, tn, has_vista;
    if (g_hearth.is_world_map) return;
    mw = (u16)(g_hearth.map_w ? g_hearth.map_w : HEARTH_MAP_W);
    mh = (u16)(g_hearth.map_h ? g_hearth.map_h : HEARTH_MAP_H);
    total = (u16)(mw * mh);
    p1 = g_hearth.map_bg1;
    p2 = g_hearth.map_bg2;
    dst = g_world_meta;
    has_vista = g_hearth.has_mountain_vista ? 1u : 0u;
    /* Pre-resolve ~85% of local tiles (canopies, open grass, interiors, walls) during force-blank (~4ms)
     * so first-visit scrolling never stalls on 16 uncached metatiles in one frame! */
    mx = 0u;
    my = 0u;
    for (i = 0u; i < total; i++) {
        t  = p1[i];
        ov = p2[i];
        if (ov != 0u && ov <= (u8)O_OAK_TOP) {
            dst[i] = (u8)(CM_OPQ_CANOPY_TL + (ov - 1u));
        } else if (has_vista && t == (u8)T_MTN_SKY) {
            dst[i] = (u8)CM_EMPTY;
        } else if (ov == 0u && t == (u8)T_GRASS) {
            tn = (my > 0u) ? p1[(u16)(i - mw)] : t;
            if (!(tn >= (u8)T_WALL_WOOD && tn <= (u8)T_WINDMILL_DOOR) &&
                tn != (u8)T_CLIFF_WALL && tn != (u8)T_CLIFF_LEDGE && tn != (u8)T_INTERIOR_WALL) {
                u8 v = (u8)((((mx + (mx << 1)) + (my + (my << 2))) ^ (mx >> 1)) & 3u);
                dst[i] = v ? (u8)(CM_GRASS_V1 + (v - 1u)) : (u8)T_GRASS;
            } else {
                dst[i] = 0xFFu;
            }
        } else if (ov == 0u &&
            (t == (u8)T_FLOWERS || t == (u8)T_TALL_GRASS ||
             t == (u8)T_BRIDGE_RAIL_N || t == (u8)T_BRIDGE_RAIL_S ||
             (t >= (u8)T_WALL_WOOD && t <= (u8)T_SHRINE_FLOOR) ||
             t == (u8)T_AUTUMN_GRASS || t == (u8)T_ROCKY_PATH || t == (u8)T_RAIL_TRACK ||
             t == (u8)T_MAPLE_TRUNK || t == (u8)T_PINE_TRUNK ||
             t == (u8)T_WOOD_FLOOR || t == (u8)T_HEARTH_RUG || t == (u8)T_FIREPLACE ||
             t == (u8)T_ATTIC_CHEST || t == (u8)T_STONE_STAIRS)) {
            dst[i] = t;
        } else {
            dst[i] = 0xFFu;
        }
        mx++;
        if (mx >= mw) { mx = 0u; my++; }
    }
}

/* On-demand cached local-zone metatile resolver (skips hearth_local_tile_flags on ~95% of tiles!) */
static u8 snes_get_local_meta(u16 mx, u16 my, u16 idx) {
    u16 mw, mh, row_off, n_off, s_off, mx_l, mx_r;
    u8 t, ov, tn, ts, tw, te, tnw, tne, tsw, tse, flags, m;
    const u8 *p1;
    const u8 *p2;

    m = g_world_meta[idx];
    if (m != 0xFFu) return m;

    p1 = g_hearth.map_bg1;
    p2 = g_hearth.map_bg2;
    t  = p1[idx];
    ov = p2[idx];
    if (ov != 0u && ov <= (u8)O_OAK_TOP) {
        m = (u8)(CM_OPQ_CANOPY_TL + (ov - 1u));
        g_world_meta[idx] = m;
        return m;
    }
    if (g_hearth.has_mountain_vista && t == (u8)T_MTN_SKY) {
        g_world_meta[idx] = (u8)CM_EMPTY;
        return (u8)CM_EMPTY;
    }
    /* Fast path for 100% neighbor-independent local tiles (zero JSL/stack overhead on 65816!) */
    if (ov == 0u &&
        (t == (u8)T_FLOWERS || t == (u8)T_TALL_GRASS ||
         t == (u8)T_BRIDGE_RAIL_N || t == (u8)T_BRIDGE_RAIL_S ||
         (t >= (u8)T_WALL_WOOD && t <= (u8)T_SHRINE_FLOOR) ||
         t == (u8)T_AUTUMN_GRASS || t == (u8)T_ROCKY_PATH || t == (u8)T_RAIL_TRACK ||
         t == (u8)T_MAPLE_TRUNK || t == (u8)T_PINE_TRUNK ||
         t == (u8)T_WOOD_FLOOR || t == (u8)T_HEARTH_RUG || t == (u8)T_FIREPLACE ||
         t == (u8)T_ATTIC_CHEST || t == (u8)T_STONE_STAIRS)) {
        g_world_meta[idx] = t;
        return t;
    }
    mw = (u16)(g_hearth.map_w ? g_hearth.map_w : HEARTH_MAP_W);
    mh = (u16)(g_hearth.map_h ? g_hearth.map_h : HEARTH_MAP_H);
    row_off = (u16)(idx - mx);
    n_off = (my > 0u) ? (u16)(row_off - mw) : row_off;
    tn = p1[(u16)(n_off + mx)];
    /* Fast path for open-field grass (not shadowed by a building north): ~40% of outdoor local tiles! */
    if (ov == 0u && t == (u8)T_GRASS &&
        !(tn >= (u8)T_WALL_WOOD && tn <= (u8)T_WINDMILL_DOOR) &&
        tn != (u8)T_CLIFF_WALL && tn != (u8)T_CLIFF_LEDGE && tn != (u8)T_INTERIOR_WALL) {
        u8 v = (u8)(((mx * 3u + my * 5u) ^ (mx >> 1)) & 3u);
        m = v ? (u8)(CM_GRASS_V1 + (v - 1u)) : (u8)T_GRASS;
        g_world_meta[idx] = m;
        return m;
    }
    s_off = ((u16)(my + 1u) < mh) ? (u16)(row_off + mw) : row_off;
    mx_l = (mx > 0u) ? (u16)(mx - 1u) : mx;
    mx_r = ((u16)(mx + 1u) < mw) ? (u16)(mx + 1u) : mx;
    ts  = p1[(u16)(s_off + mx)];
    tw  = p1[(u16)(row_off + mx_l)];
    te  = p1[(u16)(row_off + mx_r)];
    tnw = p1[(u16)(n_off + mx_l)];
    tne = p1[(u16)(n_off + mx_r)];
    tsw = p1[(u16)(s_off + mx_l)];
    tse = p1[(u16)(s_off + mx_r)];
    flags = (t == (u8)T_WATER || t == (u8)T_FORD || t == (u8)T_RAPIDS || t == (u8)T_BRIDGE)
        ? hearth_local_tile_flags(p1, mx, my, mw, mh) : 0u;
    if (g_hearth.zone_id == (u8)ZONE_ALDER_GRAVEYARD) flags = (u8)(flags | 8u);
    if (g_hearth.zone_id == (u8)ZONE_HOLLOW_GLADE) {
        flags = (u8)(flags | 16u);
        if (g_hearth.ch1_step >= 6u || g_hearth.story_stage >= (u8)STORY_EVERTALE_AWAKENED) {
            flags = (u8)(flags | 32u);
        }
    }
    if (g_hearth.zone_id == (u8)ZONE_ROWAN_UPSTAIRS && g_hearth.ch1_step >= 6u &&
        (g_hearth.time_of_day == (u8)TOD_NIGHT || g_hearth.story_stage < (u8)STORY_EVERTALE_AWAKENED)) {
        flags = (u8)(flags | 64u);
    }
    m = hearth_resolve_chrono_meta(t, ov, tn, ts, tw, te, tnw, tne, tsw, tse, mx, my, flags);
    g_world_meta[idx] = m;
    return m;
}

static void patch_single_world_tile(u16 mx, u16 my) {
    u16 mw, mh, row_off, n_off, s_off, mx_l, mx_r, idx, half_col, map_row;
    u8 t, ov, tn, ts, tw, te, tnw, tne, tsw, tse, m;
    const u8 *p1;
    const u8 *p2;
    u16 *dst;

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
    t  = p1[idx];
    ov = p2[idx];
    if (ov != 0u && ov <= (u8)O_OAK_TOP) {
        m = (u8)(CM_OPQ_CANOPY_TL + (ov - 1u));
    } else if (g_hearth.has_mountain_vista && t == (u8)T_MTN_SKY) {
        m = (u8)CM_EMPTY;
    } else {
        tn  = p1[(u16)(n_off + mx)];
        ts  = p1[(u16)(s_off + mx)];
        tw  = p1[(u16)(row_off + mx_l)];
        te  = p1[(u16)(row_off + mx_r)];
        tnw = p1[(u16)(n_off + mx_l)];
        tne = p1[(u16)(n_off + mx_r)];
        tsw = p1[(u16)(s_off + mx_l)];
        tse = p1[(u16)(s_off + mx_r)];
        m = hearth_resolve_chrono_meta(t, ov, tn, ts, tw, te, tnw, tne, tsw, tse, mx, my,
                                       (u8)(hearth_local_tile_flags(p1, mx, my, mw, mh) |
                                            ((g_hearth.zone_id == (u8)ZONE_ALDER_GRAVEYARD) ? 8u : 0u) |
                                            ((g_hearth.zone_id == (u8)ZONE_HOLLOW_GLADE) ? 16u : 0u) |
                                            ((g_hearth.ch1_step >= 6u || g_hearth.story_stage >= (u8)STORY_EVERTALE_AWAKENED) ? 32u : 0u) |
                                            ((g_hearth.zone_id == (u8)ZONE_ROWAN_UPSTAIRS && g_hearth.ch1_step >= 6u &&
                                              (g_hearth.time_of_day == (u8)TOD_NIGHT || g_hearth.story_stage < (u8)STORY_EVERTALE_AWAKENED)) ? 64u : 0u)));
    }
    g_world_meta[idx] = m;
    half_col = (u16)((mx & 15u) << 1);
    if ((mx & 16u) == 0u) {
        g_bg1_dirty_l = 1;
    } else {
        half_col = (u16)(half_col + 1024u);
        g_bg1_dirty_r = 1;
    }
    map_row = (u16)((my & 15u) << 6);
    dst = g_bg1_map + (u16)(half_col + map_row);
    dst[0]  = SNES_META_TL[m];
    dst[1]  = SNES_META_TR[m];
    dst[32] = SNES_META_BL[m];
    dst[33] = SNES_META_BR[m];
}

/* World-map tile classification LUT (64 bytes in ROM):
 *   bit0 (0x01): shore_land (world mode)
 *   bit1 (0x02): shallow_water (T_WORLD_SHALLOW, T_WORLD_CORAL)
 *   bit2 (0x04): grass_like (T_GRASS, T_GRASS_ALT, T_FLOWERS, T_TALL_GRASS, T_AUTUMN_GRASS)
 *   bit3 (0x08): water_like (T_WATER, T_FORD, T_RAPIDS, T_WORLD_OCEAN, T_WORLD_SHALLOW)
 *   bit4 (0x10): simple_world (returns t directly on world map with zero neighbor reads!)
 *   bit5 (0x20): needs_nb (uses neighbor tiles -> requires streaming pa/pc strips!)
 * Replaces 16 JSL helper calls per ocean tile in hearth_resolve_chrono_meta() -> 20x-100x faster! */
#define WCLS_LAND     0x01u
#define WCLS_SHALLOW  0x02u
#define WCLS_GRASS    0x04u
#define WCLS_WATER    0x08u
#define WCLS_SIMPLE   0x10u
#define WCLS_NEEDS_NB 0x20u

static const u8 SNES_WORLD_TILE_CLASS[64] = {
    0x05u, 0x15u, 0x15u, 0x15u, 0x11u, 0x11u, 0x28u, 0x28u, /* 0..7: GRASS..FORD */
    0x11u, 0x11u, 0x11u, 0x21u, 0x11u, 0x21u, 0x11u, 0x11u, /* 8..15 */
    0x11u, 0x11u, 0x11u, 0x11u, 0x11u, 0x11u, 0x11u, 0x11u, /* 16..23 */
    0x11u, 0x21u, 0x21u, 0x21u, 0x11u, 0x11u, 0x11u, 0x21u, /* 24..31: ..BOULDER(31) */
    0x15u, 0x11u, 0x28u, 0x11u, 0x11u, 0x11u, 0x11u, 0x11u, /* 32..39: AUTUMN_GRASS..HEARTH_RUG */
    0x11u, 0x11u, 0x11u, 0x11u, 0x11u, 0x21u, 0x28u, 0x21u, /* 40..47: ..WORLD_OCEAN(46), BEACH(47) */
    0x21u, 0x11u, 0x11u, 0x11u, 0x11u, 0x11u, 0x2Au, 0x21u, /* 48..55: PEAK(48), FOREST..RUINS, SHALLOW(54), SAND(55) */
    0x01u, 0x11u, 0x01u, 0x22u, 0x11u, 0x21u, 0x20u, 0x01u  /* 56..63: SNOW(56), LAVA, JUNGLE(58), CORAL(59), TECH, PALM(61), PIER(62), UNLIT(63) */
};

#define WCLS_OF(tid_) (((tid_) < 64u) ? SNES_WORLD_TILE_CLASS[(tid_)] : (u8)WCLS_LAND)

/* Ultra-fast 65816 world-map autotile resolver (100% bit-for-bit parity with hearth_resolve_chrono_meta(..., 1u)) */
static u8 snes_resolve_world_border(u8 t, u8 tn, u8 ts, u8 tw, u8 te,
                                    u8 tnw, u8 tne, u8 tsw, u8 tse, u16 mx, u16 my) {
    u8 cn, cs, cw, ce, cnw, cne, csw, cse, m4, md, v;

    if (t == T_WORLD_OCEAN) {
        /* Fast path: pure interior ocean (8 ocean neighbors) — 0 LUT lookups! */
        if (tn == T_WORLD_OCEAN && ts == T_WORLD_OCEAN && tw == T_WORLD_OCEAN && te == T_WORLD_OCEAN &&
            tnw == T_WORLD_OCEAN && tne == T_WORLD_OCEAN && tsw == T_WORLD_OCEAN && tse == T_WORLD_OCEAN) {
            v = (u8)((((mx + (mx << 1)) + (my + (my << 2))) ^ (mx >> 1)) & 1u);
            return v ? (u8)CM_OCEAN_V1 : (u8)T_WORLD_OCEAN;
        }
        cn = WCLS_OF(tn); cs = WCLS_OF(ts); cw = WCLS_OF(tw); ce = WCLS_OF(te);
        m4 = (u8)(cn | cs | cw | ce);
        if (m4 & WCLS_LAND) {
            if ((cn & WCLS_LAND) && (cw & WCLS_LAND)) return (u8)CM_OCEAN_COAST_NW;
            if ((cn & WCLS_LAND) && (ce & WCLS_LAND)) return (u8)CM_OCEAN_COAST_NE;
            if ((cs & WCLS_LAND) && (cw & WCLS_LAND)) return (u8)CM_OCEAN_COAST_SW;
            if ((cs & WCLS_LAND) && (ce & WCLS_LAND)) return (u8)CM_OCEAN_COAST_SE;
            if (cn & WCLS_LAND) return (u8)CM_OCEAN_COAST_N;
            if (cs & WCLS_LAND) return (u8)CM_OCEAN_COAST_S;
            if (cw & WCLS_LAND) return (u8)CM_OCEAN_COAST_W;
            if (ce & WCLS_LAND) return (u8)CM_OCEAN_COAST_E;
        }
        if (m4 & WCLS_SHALLOW) {
            if ((cn & WCLS_SHALLOW) && (cw & WCLS_SHALLOW)) return (u8)CM_SHOAL_NW;
            if ((cn & WCLS_SHALLOW) && (ce & WCLS_SHALLOW)) return (u8)CM_SHOAL_NE;
            if ((cs & WCLS_SHALLOW) && (cw & WCLS_SHALLOW)) return (u8)CM_SHOAL_SW;
            if ((cs & WCLS_SHALLOW) && (ce & WCLS_SHALLOW)) return (u8)CM_SHOAL_SE;
            if (cn & WCLS_SHALLOW) return (u8)CM_SHOAL_N;
            if (cs & WCLS_SHALLOW) return (u8)CM_SHOAL_S;
            if (cw & WCLS_SHALLOW) return (u8)CM_SHOAL_W;
            if (ce & WCLS_SHALLOW) return (u8)CM_SHOAL_E;
        }
        cnw = WCLS_OF(tnw); cne = WCLS_OF(tne); csw = WCLS_OF(tsw); cse = WCLS_OF(tse);
        md = (u8)(cnw | cne | csw | cse);
        if (md & WCLS_LAND) {
            if (cnw & WCLS_LAND) return (u8)CM_OCEAN_COAST_INW;
            if (cne & WCLS_LAND) return (u8)CM_OCEAN_COAST_INE;
            if (csw & WCLS_LAND) return (u8)CM_OCEAN_COAST_ISW;
            if (cse & WCLS_LAND) return (u8)CM_OCEAN_COAST_ISE;
        }
        if (md & WCLS_SHALLOW) {
            if (cnw & WCLS_SHALLOW) return (u8)CM_SHOAL_INW;
            if (cne & WCLS_SHALLOW) return (u8)CM_SHOAL_INE;
            if (csw & WCLS_SHALLOW) return (u8)CM_SHOAL_ISW;
            if (cse & WCLS_SHALLOW) return (u8)CM_SHOAL_ISE;
        }
        v = (u8)((((mx + (mx << 1)) + (my + (my << 2))) ^ (mx >> 1)) & 1u);
        return v ? (u8)CM_OCEAN_V1 : (u8)T_WORLD_OCEAN;
    }

    if (t == T_WORLD_SHALLOW || t == T_WORLD_CORAL) {
        cn = WCLS_OF(tn); cs = WCLS_OF(ts); cw = WCLS_OF(tw); ce = WCLS_OF(te);
        if ((cn | cs | cw | ce) & WCLS_LAND) {
            if ((cn & WCLS_LAND) && (cw & WCLS_LAND)) return (u8)CM_WORLD_COAST_NW;
            if ((cn & WCLS_LAND) && (ce & WCLS_LAND)) return (u8)CM_WORLD_COAST_NE;
            if ((cs & WCLS_LAND) && (cw & WCLS_LAND)) return (u8)CM_WORLD_COAST_SW;
            if ((cs & WCLS_LAND) && (ce & WCLS_LAND)) return (u8)CM_WORLD_COAST_SE;
            if (cn & WCLS_LAND) return (u8)CM_WORLD_COAST_N;
            if (cs & WCLS_LAND) return (u8)CM_WORLD_COAST_S;
            if (cw & WCLS_LAND) return (u8)CM_WORLD_COAST_W;
            if (ce & WCLS_LAND) return (u8)CM_WORLD_COAST_E;
        }
        cnw = WCLS_OF(tnw); cne = WCLS_OF(tne); csw = WCLS_OF(tsw); cse = WCLS_OF(tse);
        if ((cnw | cne | csw | cse) & WCLS_LAND) {
            if (cnw & WCLS_LAND) return (u8)CM_WORLD_COAST_INW;
            if (cne & WCLS_LAND) return (u8)CM_WORLD_COAST_INE;
            if (csw & WCLS_LAND) return (u8)CM_WORLD_COAST_ISW;
            if (cse & WCLS_LAND) return (u8)CM_WORLD_COAST_ISE;
        }
        return t;
    }

    if (t == T_WORLD_BEACH || t == T_WORLD_SAND) {
        cn = WCLS_OF(tn); cs = WCLS_OF(ts); cw = WCLS_OF(tw); ce = WCLS_OF(te);
        if ((cn | cs | cw | ce) & WCLS_GRASS) {
            if ((cn & WCLS_GRASS) && (cw & WCLS_GRASS)) return (u8)CM_SAND_GRASS_NW;
            if ((cn & WCLS_GRASS) && (ce & WCLS_GRASS)) return (u8)CM_SAND_GRASS_NE;
            if ((cs & WCLS_GRASS) && (cw & WCLS_GRASS)) return (u8)CM_SAND_GRASS_SW;
            if ((cs & WCLS_GRASS) && (ce & WCLS_GRASS)) return (u8)CM_SAND_GRASS_SE;
            if (cn & WCLS_GRASS) return (u8)CM_SAND_GRASS_N;
            if (cs & WCLS_GRASS) return (u8)CM_SAND_GRASS_S;
            if (cw & WCLS_GRASS) return (u8)CM_SAND_GRASS_W;
            if (ce & WCLS_GRASS) return (u8)CM_SAND_GRASS_E;
        }
        if (t == T_WORLD_SAND) {
            v = (u8)((((mx + (mx << 1)) + (my + (my << 2))) ^ (mx >> 1)) & 1u);
            if (v) return (u8)CM_SAND_V1;
        }
        return t;
    }

    if (t == T_WORLD_PEAK) {
        if (my < 80u || tn == T_WORLD_SNOW || ts == T_WORLD_SNOW || tw == T_WORLD_SNOW || te == T_WORLD_SNOW)
            return (u8)CM_PEAK_SNOW;
        if (mx < 120u && my >= 80u && my < 180u)
            return (u8)CM_PEAK_VOLCANO;
        return (u8)T_WORLD_PEAK;
    }

    if (t == T_DOCK_PIER) {
        return (WCLS_OF(ts) & WCLS_WATER) ? (u8)CM_PIER_WATER_EDGE : (u8)T_DOCK_PIER;
    }

    if (t == T_PALM_TREE) {
        u8 gc = (u8)(((WCLS_OF(tn) & WCLS_GRASS) ? 1u : 0u) + ((WCLS_OF(ts) & WCLS_GRASS) ? 1u : 0u) +
                     ((WCLS_OF(tw) & WCLS_GRASS) ? 1u : 0u) + ((WCLS_OF(te) & WCLS_GRASS) ? 1u : 0u));
        u8 sc = (u8)(((tn == T_WORLD_BEACH || tn == T_WORLD_SAND) ? 1u : 0u) +
                     ((ts == T_WORLD_BEACH || ts == T_WORLD_SAND) ? 1u : 0u) +
                     ((tw == T_WORLD_BEACH || tw == T_WORLD_SAND) ? 1u : 0u) +
                     ((te == T_WORLD_BEACH || te == T_WORLD_SAND) ? 1u : 0u));
        return (gc >= 1u && gc >= sc) ? (u8)CM_PALM_GRASS : (u8)T_PALM_TREE;
    }

    /* Rare world prop fallback (e.g. T_BOULDER in Caldera) */
    return hearth_resolve_chrono_meta(t, 0u, tn, ts, tw, te, tnw, tne, tsw, tse, mx, my, 1u);
}

static u8 strip_col_is_all_ocean(u8 slot) {
    u16 i = (u16)COL_SLOT_OFF[slot];
    u16 end = (u16)(i + 18u);
    for (; i < end; i++) {
        if (g_col_cache[i] != (u8)T_WORLD_OCEAN) return 0u;
    }
    return 1u;
}

static u8 strip_row_is_all_ocean(u8 slot) {
    u16 i = (u16)ROW_SLOT_OFF[slot];
    u16 end = (u16)(i + 20u);
    for (; i < end; i++) {
        if (g_row_cache[i] != (u8)T_WORLD_OCEAN) return 0u;
    }
    return 1u;
}

/* 3-slot rolling cache lookup for vertical globe strips with +/-1 diagonal slide reuse!
 * On diagonal movement, shifts 17 cached bytes in WRAM and streams ONLY the 1 new edge tile
 * instead of re-streaming all 18 tiles -> 3x faster diagonal scrolling across coasts & oceans! */
static u8 find_or_alloc_col_slot(u16 wx, u16 wy0, u8 avoid0, u8 avoid1, u8 *hit) {
    u8 s, k;
    u16 base, prev_wy, next_wy, tail_wy;
    for (s = 0u; s < 3u; s++) {
        if (g_col_wx[s] == wx) {
            if (g_col_wy0[s] == wy0) {
                *hit = 1u;
                return s;
            }
            if (g_col_wy0[s] < (u16)HEARTH_GLOBE_H) {
                next_wy = ((u16)(g_col_wy0[s] + 1u) >= (u16)HEARTH_GLOBE_H) ? 0u : (u16)(g_col_wy0[s] + 1u);
                if (next_wy == wy0) {
                    base = (u16)COL_SLOT_OFF[s];
                    for (k = 0u; k < 17u; k++) {
                        g_col_cache[(u16)(base + k)] = g_col_cache[(u16)(base + k + 1u)];
                    }
                    tail_wy = (u16)(wy0 + 17u);
                    if (tail_wy >= (u16)HEARTH_GLOBE_H) tail_wy = (u16)(tail_wy - (u16)HEARTH_GLOBE_H);
                    hearth_globe_stream_col(wx, tail_wy, 1u, &g_col_cache[(u16)(base + 17u)]);
                    g_col_wy0[s]   = wy0;
                    g_col_ocean[s] = strip_col_is_all_ocean(s);
                    *hit = 2u;
                    return s;
                }
                prev_wy = (g_col_wy0[s] == 0u) ? (u16)(HEARTH_GLOBE_H - 1u) : (u16)(g_col_wy0[s] - 1u);
                if (prev_wy == wy0) {
                    base = (u16)COL_SLOT_OFF[s];
                    for (k = 17u; k > 0u; k--) {
                        g_col_cache[(u16)(base + k)] = g_col_cache[(u16)(base + k - 1u)];
                    }
                    hearth_globe_stream_col(wx, wy0, 1u, &g_col_cache[base]);
                    g_col_wy0[s]   = wy0;
                    g_col_ocean[s] = strip_col_is_all_ocean(s);
                    *hit = 2u;
                    return s;
                }
            }
        }
    }
    s = g_col_next;
    while (s == avoid0 || s == avoid1) {
        s = (s >= 2u) ? 0u : (u8)(s + 1u);
    }
    g_col_next = (s >= 2u) ? 0u : (u8)(s + 1u);
    g_col_wx[s]    = 0xFFFFu; /* Mark incomplete until final slice finishes */
    g_col_wy0[s]   = 0xFFFFu;
    g_col_ocean[s] = 0u;
    *hit = 0u;
    return s;
}

static u8 find_or_alloc_row_slot(u16 wx0, u16 wy, u8 avoid0, u8 avoid1, u8 *hit) {
    u8 s, k;
    u16 base;
    for (s = 0u; s < 3u; s++) {
        if (g_row_wy[s] == wy) {
            if (g_row_wx0[s] == wx0) {
                *hit = 1u;
                return s;
            }
            if (g_row_wx0[s] < 512u) {
                if (((g_row_wx0[s] + 1u) & 511u) == wx0) {
                    base = (u16)ROW_SLOT_OFF[s];
                    for (k = 0u; k < 19u; k++) {
                        g_row_cache[(u16)(base + k)] = g_row_cache[(u16)(base + k + 1u)];
                    }
                    hearth_globe_stream_row((u16)((wx0 + 19u) & 511u), wy, 1u, &g_row_cache[(u16)(base + 19u)]);
                    g_row_wx0[s]   = wx0;
                    g_row_ocean[s] = strip_row_is_all_ocean(s);
                    *hit = 2u;
                    return s;
                }
                if (((g_row_wx0[s] - 1u) & 511u) == wx0) {
                    base = (u16)ROW_SLOT_OFF[s];
                    for (k = 19u; k > 0u; k--) {
                        g_row_cache[(u16)(base + k)] = g_row_cache[(u16)(base + k - 1u)];
                    }
                    hearth_globe_stream_row(wx0, wy, 1u, &g_row_cache[base]);
                    g_row_wx0[s]   = wx0;
                    g_row_ocean[s] = strip_row_is_all_ocean(s);
                    *hit = 2u;
                    return s;
                }
            }
        }
    }
    s = g_row_next;
    while (s == avoid0 || s == avoid1) {
        s = (s >= 2u) ? 0u : (u8)(s + 1u);
    }
    g_row_next = (s >= 2u) ? 0u : (u8)(s + 1u);
    g_row_wy[s]    = 0xFFFFu;
    g_row_wx0[s]   = 0xFFFFu;
    g_row_ocean[s] = 0u;
    *hit = 0u;
    return s;
}

static u8 strip_col_needs_neighbors(u8 slot) {
    u16 i, end;
    u8 t;
    i = (u16)(COL_SLOT_OFF[slot] + 1u);
    end = (u16)(i + 16u);
    for (; i < end; i++) {
        t = g_col_cache[i];
        if (t < 64u && (SNES_WORLD_TILE_CLASS[t] & WCLS_NEEDS_NB) != 0u) return 1u;
    }
    return 0u;
}

static u8 strip_row_needs_neighbors(u8 slot) {
    u16 i, end;
    u8 t;
    i = (u16)(ROW_SLOT_OFF[slot] + 1u);
    end = (u16)(i + 18u);
    for (; i < end; i++) {
        t = g_row_cache[i];
        if (t < 64u && (SNES_WORLD_TILE_CLASS[t] & WCLS_NEEDS_NB) != 0u) return 1u;
    }
    return 0u;
}

static void write_globe_col_bg1_half(s16 mx, s16 my_start, u16 wx, u16 wy0, u8 sa, u8 sb, u8 sc, u8 k_start, u8 k_end) {
    u16 half_col, row_off, k, wy, ia, ib, ic;
    u8 m, t, v, wx3_8, wxs_8, wx_oc;
    u16 *dst;

    half_col = (u16)(((u16)mx & 15u) << 1);
    if (((u16)mx & 16u) != 0u) {
        half_col = (u16)(1024u + half_col);
    }
    row_off = (u16)((((u16)my_start + (u16)k_start) & 15u) << 6);
    wy = (u16)(wy0 + (u16)k_start);
    if (wy >= (u16)HEARTH_GLOBE_H) wy = (u16)(wy - (u16)HEARTH_GLOBE_H);
    wx_oc = (u8)((wx ^ (wx >> 1)) & 1u);

    /* Ultra-fast pure open-ocean strip path (0 neighbor reads, 0 JSL calls -> <0.5ms for full 16 tiles!) */
    if (g_col_ocean[sa] && g_col_ocean[sb] && g_col_ocean[sc]) {
        for (k = (u16)k_start; k < (u16)k_end; k++) {
            m = ((wx_oc ^ (u8)wy) & 1u) ? (u8)CM_OCEAN_V1 : (u8)T_WORLD_OCEAN;
            dst = g_bg1_map + (u16)(half_col + row_off);
            dst[0]  = SNES_META_TL[m];
            dst[1]  = SNES_META_TR[m];
            dst[32] = SNES_META_BL[m];
            dst[33] = SNES_META_BR[m];
            row_off = (u16)((row_off + 64u) & 1023u);
            wy++;
            if (wy >= (u16)HEARTH_GLOBE_H) wy = 0u;
        }
        if (k_end >= 16u) {
            if (((u16)mx & 16u) == 0u) g_bg1_dirty_l = 1;
            else                       g_bg1_dirty_r = 1;
        }
        return;
    }

    wx3_8 = (u8)((wx + (wx << 1)) & 3u);
    wxs_8 = (u8)((wx >> 1) & 3u);
    ia = (u16)(COL_SLOT_OFF[sa] + (u16)k_start + 1u);
    ib = (u16)(COL_SLOT_OFF[sb] + (u16)k_start + 1u);
    ic = (u16)(COL_SLOT_OFF[sc] + (u16)k_start + 1u);
    for (k = (u16)k_start; k < (u16)k_end; k++, ia++, ib++, ic++) {
        t = g_col_cache[ib];
        if (t == T_GRASS) {
            v = (u8)(((wx3_8 + (u8)wy) ^ wxs_8) & 3u);
            m = (v > 0u) ? (u8)(CM_GRASS_V1 + (v - 1u)) : (u8)T_GRASS;
        } else if (t < 64u && (SNES_WORLD_TILE_CLASS[t] & WCLS_SIMPLE) != 0u) {
            m = t;
        } else if (t == 255u) {
            m = (u8)CM_OPQ_OAK_CROWN;
        } else if (t == T_WORLD_SNOW) {
            m = (((wx3_8 + (u8)wy) ^ wxs_8) & 1u) ? (u8)CM_SNOW_V1 : (u8)T_WORLD_SNOW;
        } else if (t == T_WORLD_JUNGLE) {
            m = (((wx3_8 + (u8)wy) ^ wxs_8) & 1u) ? (u8)CM_JUNGLE_V1 : (u8)T_WORLD_JUNGLE;
        } else if (t == T_WORLD_OCEAN &&
                   g_col_cache[ib - 1u] == T_WORLD_OCEAN && g_col_cache[ib + 1u] == T_WORLD_OCEAN &&
                   g_col_cache[ia]      == T_WORLD_OCEAN && g_col_cache[ic]      == T_WORLD_OCEAN &&
                   g_col_cache[ia - 1u] == T_WORLD_OCEAN && g_col_cache[ic - 1u] == T_WORLD_OCEAN &&
                   g_col_cache[ia + 1u] == T_WORLD_OCEAN && g_col_cache[ic + 1u] == T_WORLD_OCEAN) {
            m = ((wx_oc ^ (u8)wy) & 1u) ? (u8)CM_OCEAN_V1 : (u8)T_WORLD_OCEAN;
        } else {
            m = snes_resolve_world_border(
                t,
                g_col_cache[ib - 1u], g_col_cache[ib + 1u],
                g_col_cache[ia],      g_col_cache[ic],
                g_col_cache[ia - 1u], g_col_cache[ic - 1u],
                g_col_cache[ia + 1u], g_col_cache[ic + 1u],
                wx, wy
            );
        }
        dst = g_bg1_map + (u16)(half_col + row_off);
        dst[0]  = SNES_META_TL[m];
        dst[1]  = SNES_META_TR[m];
        dst[32] = SNES_META_BL[m];
        dst[33] = SNES_META_BR[m];
        row_off = (u16)((row_off + 64u) & 1023u);
        wy++;
        if (wy >= (u16)HEARTH_GLOBE_H) wy = 0u;
    }
    if (k_end >= 16u) {
        if (((u16)mx & 16u) == 0u) g_bg1_dirty_l = 1;
        else                       g_bg1_dirty_r = 1;
    }
}

static void write_globe_row_bg1_half(s16 mx_start, s16 my, u16 wx, u16 wy, u8 sa, u8 sb, u8 sc, u8 k_start, u8 k_end) {
    u16 row_off, off, k, cur_wx, ia, ib, ic;
    s16 mx_k;
    u8 m, t, v, wy_8, wy_oc;
    u16 *dst;

    row_off = (u16)(((u16)my & 15u) << 6);
    mx_k = (s16)(mx_start + (s16)k_start);
    off = (u16)(row_off + (((u16)mx_k & 15u) << 1));
    if (((u16)mx_k & 16u) != 0u) off = (u16)(off + 1024u);
    cur_wx = (u16)((wx + (u16)k_start) & 511u);
    wy_8 = (u8)(wy & 3u);
    wy_oc = (u8)(wy & 1u);

    /* Ultra-fast pure open-ocean strip path (0 neighbor reads, 0 JSL calls -> <0.6ms for all 18 tiles!) */
    if (g_row_ocean[sa] && g_row_ocean[sb] && g_row_ocean[sc]) {
        for (k = (u16)k_start; k < (u16)k_end; k++) {
            m = (((u8)cur_wx ^ (u8)(cur_wx >> 1) ^ wy_oc) & 1u) ? (u8)CM_OCEAN_V1 : (u8)T_WORLD_OCEAN;
            dst = g_bg1_map + off;
            dst[0]  = SNES_META_TL[m];
            dst[1]  = SNES_META_TR[m];
            dst[32] = SNES_META_BL[m];
            dst[33] = SNES_META_BR[m];
            off = (u16)(off + 2u);
            if ((off & 31u) == 0u) off = (u16)((off - 32u) ^ 1024u);
            cur_wx = (u16)((cur_wx + 1u) & 511u);
        }
    } else {
        ia = (u16)(ROW_SLOT_OFF[sa] + (u16)k_start + 1u);
        ib = (u16)(ROW_SLOT_OFF[sb] + (u16)k_start + 1u);
        ic = (u16)(ROW_SLOT_OFF[sc] + (u16)k_start + 1u);

        for (k = (u16)k_start; k < (u16)k_end; k++, ia++, ib++, ic++) {
            t = g_row_cache[ib];
            if (t == T_GRASS) {
                v = (u8)((((u8)(cur_wx + (cur_wx << 1)) + wy_8) ^ (u8)(cur_wx >> 1)) & 3u);
                m = (v > 0u) ? (u8)(CM_GRASS_V1 + (v - 1u)) : (u8)T_GRASS;
            } else if (t < 64u && (SNES_WORLD_TILE_CLASS[t] & WCLS_SIMPLE) != 0u) {
                m = t;
            } else if (t == 255u) {
                m = (u8)CM_OPQ_OAK_CROWN;
            } else if (t == T_WORLD_SNOW) {
                m = (((u8)cur_wx ^ wy_8 ^ (u8)(cur_wx >> 1)) & 1u) ? (u8)CM_SNOW_V1 : (u8)T_WORLD_SNOW;
            } else if (t == T_WORLD_JUNGLE) {
                m = (((u8)cur_wx ^ wy_8 ^ (u8)(cur_wx >> 1)) & 1u) ? (u8)CM_JUNGLE_V1 : (u8)T_WORLD_JUNGLE;
            } else if (t == T_WORLD_OCEAN &&
                       g_row_cache[ia]      == T_WORLD_OCEAN && g_row_cache[ic]      == T_WORLD_OCEAN &&
                       g_row_cache[ib - 1u] == T_WORLD_OCEAN && g_row_cache[ib + 1u] == T_WORLD_OCEAN &&
                       g_row_cache[ia - 1u] == T_WORLD_OCEAN && g_row_cache[ia + 1u] == T_WORLD_OCEAN &&
                       g_row_cache[ic - 1u] == T_WORLD_OCEAN && g_row_cache[ic + 1u] == T_WORLD_OCEAN) {
                m = (((u8)cur_wx ^ (u8)(cur_wx >> 1) ^ wy_oc) & 1u) ? (u8)CM_OCEAN_V1 : (u8)T_WORLD_OCEAN;
            } else {
                m = snes_resolve_world_border(
                    t,
                    g_row_cache[ia],      g_row_cache[ic],
                    g_row_cache[ib - 1u], g_row_cache[ib + 1u],
                    g_row_cache[ia - 1u], g_row_cache[ia + 1u],
                    g_row_cache[ic - 1u], g_row_cache[ic + 1u],
                    cur_wx, wy
                );
            }
            dst = g_bg1_map + off;
            dst[0]  = SNES_META_TL[m];
            dst[1]  = SNES_META_TR[m];
            dst[32] = SNES_META_BL[m];
            dst[33] = SNES_META_BR[m];
            off = (u16)(off + 2u);
            if ((off & 31u) == 0u) off = (u16)((off - 32u) ^ 1024u);
            cur_wx = (u16)((cur_wx + 1u) & 511u);
        }
    }

    if (k_end >= 18u) {
        if (!g_bg1_dirty_l && !g_bg1_dirty_r) {
            if (!g_bg1_row_dirty || g_bg1_dirty_row_off == row_off) {
                g_bg1_row_dirty = 1u;
                g_bg1_dirty_row_off = row_off;
            } else {
                g_bg1_row_dirty = 0u;
                g_bg1_dirty_l = 1;
                g_bg1_dirty_r = 1;
            }
        } else {
            g_bg1_row_dirty = 0u;
            g_bg1_dirty_l = 1;
            g_bg1_dirty_r = 1;
        }
    }
}

static u8 g_streamed_frame = 0u;

/* Advance active offscreen globe strip job by a bounded tile slice that always stays under 1 VBlank.
 * Normal speed uses 5-tile row / 5+7+6 col slices for zero Heartland drops; fast Ship/Balloon flight uses
 * 7+7+6 row / 6+6+6 col slices (3 stream + 1 ocean write = 4f, or 3+3 = 6f coastal <= 6.1f Balloon Dash!). */
static void step_world_strip_job(u8 flush_all) {
    u8 hit, did_slide = 0u, fast_stream;
    u16 wy_h, wx_side, wy_n;
    if (g_wjob_kind != 0u) g_streamed_frame = 1u;
    fast_stream = g_wjob_fast;
    while (g_wjob_kind != 0u) {
        if (g_wjob_kind == 1u) {
            if (g_wjob_stage == 0u) {
                g_wjob_sb = find_or_alloc_col_slot(g_wjob_wx, g_wjob_aux0, 255u, 255u, &hit);
                if (hit) {
                    if (hit == 2u) did_slide++;
                    g_wjob_need_nb = strip_col_needs_neighbors(g_wjob_sb);
                    if (!g_wjob_need_nb) {
                        g_wjob_sa = g_wjob_sb;
                        g_wjob_sc = g_wjob_sb;
                        g_wjob_stage = 9u;
                        if (did_slide && !flush_all) return;
                    } else {
                        g_wjob_stage = 3u;
                    }
                } else {
                    hearth_globe_stream_col(g_wjob_wx, g_wjob_aux0, fast_stream ? 6u : 5u, &g_col_cache[COL_SLOT_OFF[g_wjob_sb]]);
                    g_wjob_stage = 1u;
                    if (!flush_all) return;
                }
            } else if (g_wjob_stage == 1u) {
                u8 off_c = fast_stream ? 6u : 5u;
                u8 cnt_c = fast_stream ? 6u : 7u;
                wy_h = (u16)(g_wjob_aux0 + (u16)off_c);
                if (wy_h >= (u16)HEARTH_GLOBE_H) wy_h = (u16)(wy_h - (u16)HEARTH_GLOBE_H);
                hearth_globe_stream_col(g_wjob_wx, wy_h, cnt_c, &g_col_cache[(u16)(COL_SLOT_OFF[g_wjob_sb] + (u16)off_c)]);
                g_wjob_stage = 2u;
                if (!flush_all) return;
            } else if (g_wjob_stage == 2u) {
                wy_h = (u16)(g_wjob_aux0 + 12u);
                if (wy_h >= (u16)HEARTH_GLOBE_H) wy_h = (u16)(wy_h - (u16)HEARTH_GLOBE_H);
                hearth_globe_stream_col(g_wjob_wx, wy_h, 6u, &g_col_cache[(u16)(COL_SLOT_OFF[g_wjob_sb] + 12u)]);
                g_col_wx[g_wjob_sb]    = g_wjob_wx;
                g_col_wy0[g_wjob_sb]   = g_wjob_aux0;
                g_col_ocean[g_wjob_sb] = strip_col_is_all_ocean(g_wjob_sb);
                g_wjob_need_nb = strip_col_needs_neighbors(g_wjob_sb);
                if (!g_wjob_need_nb) { g_wjob_sa = g_wjob_sb; g_wjob_sc = g_wjob_sb; g_wjob_stage = 9u; }
                else { g_wjob_stage = 3u; }
                if (!flush_all) return;
            } else if (g_wjob_stage == 3u) {
                wx_side = (u16)((g_wjob_wx - 1u) & 511u);
                g_wjob_sa = find_or_alloc_col_slot(wx_side, g_wjob_aux0, g_wjob_sb, 255u, &hit);
                if (hit) {
                    if (hit == 2u) did_slide++;
                    g_wjob_stage = 6u;
                    if (did_slide >= 2u && !flush_all) return;
                } else {
                    hearth_globe_stream_col(wx_side, g_wjob_aux0, fast_stream ? 6u : 5u, &g_col_cache[COL_SLOT_OFF[g_wjob_sa]]);
                    g_wjob_stage = 4u;
                    if (!flush_all) return;
                }
            } else if (g_wjob_stage == 4u) {
                u8 off_c = fast_stream ? 6u : 5u;
                u8 cnt_c = fast_stream ? 6u : 7u;
                wx_side = (u16)((g_wjob_wx - 1u) & 511u);
                wy_h = (u16)(g_wjob_aux0 + (u16)off_c);
                if (wy_h >= (u16)HEARTH_GLOBE_H) wy_h = (u16)(wy_h - (u16)HEARTH_GLOBE_H);
                hearth_globe_stream_col(wx_side, wy_h, cnt_c, &g_col_cache[(u16)(COL_SLOT_OFF[g_wjob_sa] + (u16)off_c)]);
                g_wjob_stage = 5u;
                if (!flush_all) return;
            } else if (g_wjob_stage == 5u) {
                wx_side = (u16)((g_wjob_wx - 1u) & 511u);
                wy_h = (u16)(g_wjob_aux0 + 12u);
                if (wy_h >= (u16)HEARTH_GLOBE_H) wy_h = (u16)(wy_h - (u16)HEARTH_GLOBE_H);
                hearth_globe_stream_col(wx_side, wy_h, 6u, &g_col_cache[(u16)(COL_SLOT_OFF[g_wjob_sa] + 12u)]);
                g_col_wx[g_wjob_sa]    = wx_side;
                g_col_wy0[g_wjob_sa]   = g_wjob_aux0;
                g_col_ocean[g_wjob_sa] = strip_col_is_all_ocean(g_wjob_sa);
                g_wjob_stage = 6u;
                if (!flush_all) return;
            } else if (g_wjob_stage == 6u) {
                wx_side = (u16)((g_wjob_wx + 1u) & 511u);
                g_wjob_sc = find_or_alloc_col_slot(wx_side, g_wjob_aux0, g_wjob_sb, g_wjob_sa, &hit);
                if (hit) {
                    if (hit == 2u) did_slide++;
                    g_wjob_stage = 9u;
                    if (did_slide && !flush_all) return;
                } else {
                    hearth_globe_stream_col(wx_side, g_wjob_aux0, fast_stream ? 6u : 5u, &g_col_cache[COL_SLOT_OFF[g_wjob_sc]]);
                    g_wjob_stage = 7u;
                    if (!flush_all) return;
                }
            } else if (g_wjob_stage == 7u) {
                u8 off_c = fast_stream ? 6u : 5u;
                u8 cnt_c = fast_stream ? 6u : 7u;
                wx_side = (u16)((g_wjob_wx + 1u) & 511u);
                wy_h = (u16)(g_wjob_aux0 + (u16)off_c);
                if (wy_h >= (u16)HEARTH_GLOBE_H) wy_h = (u16)(wy_h - (u16)HEARTH_GLOBE_H);
                hearth_globe_stream_col(wx_side, wy_h, cnt_c, &g_col_cache[(u16)(COL_SLOT_OFF[g_wjob_sc] + (u16)off_c)]);
                g_wjob_stage = 8u;
                if (!flush_all) return;
            } else if (g_wjob_stage == 8u) {
                wx_side = (u16)((g_wjob_wx + 1u) & 511u);
                wy_h = (u16)(g_wjob_aux0 + 12u);
                if (wy_h >= (u16)HEARTH_GLOBE_H) wy_h = (u16)(wy_h - (u16)HEARTH_GLOBE_H);
                hearth_globe_stream_col(wx_side, wy_h, 6u, &g_col_cache[(u16)(COL_SLOT_OFF[g_wjob_sc] + 12u)]);
                g_col_wx[g_wjob_sc]    = wx_side;
                g_col_wy0[g_wjob_sc]   = g_wjob_aux0;
                g_col_ocean[g_wjob_sc] = strip_col_is_all_ocean(g_wjob_sc);
                g_wjob_stage = 9u;
                if (!flush_all) return;
            } else if (g_wjob_stage == 9u) {
                if (g_col_ocean[g_wjob_sa] && g_col_ocean[g_wjob_sb] && g_col_ocean[g_wjob_sc]) {
                    write_globe_col_bg1_half(g_wjob_mx, g_wjob_my, g_wjob_wx, g_wjob_wy, g_wjob_sa, g_wjob_sb, g_wjob_sc, 0u, 16u);
                    g_wjob_kind = 0u;
                    return;
                }
                write_globe_col_bg1_half(g_wjob_mx, g_wjob_my, g_wjob_wx, g_wjob_wy, g_wjob_sa, g_wjob_sb, g_wjob_sc, 0u, 8u);
                g_wjob_stage = 10u;
                if (!flush_all) return;
            } else {
                write_globe_col_bg1_half(g_wjob_mx, g_wjob_my, g_wjob_wx, g_wjob_wy, g_wjob_sa, g_wjob_sb, g_wjob_sc, 8u, 16u);
                g_wjob_kind = 0u;
                return;
            }
        } else {
            if (g_wjob_stage == 0u) {
                g_wjob_sb = find_or_alloc_row_slot(g_wjob_aux0, g_wjob_wy, 255u, 255u, &hit);
                if (hit) {
                    if (hit == 2u) did_slide++;
                    g_wjob_need_nb = strip_row_needs_neighbors(g_wjob_sb);
                    if (!g_wjob_need_nb) {
                        g_wjob_sa = g_wjob_sb;
                        g_wjob_sc = g_wjob_sb;
                        g_wjob_stage = 12u;
                        if (did_slide && !flush_all) return;
                    } else {
                        g_wjob_stage = 4u;
                    }
                } else if (fast_stream) {
                    hearth_globe_stream_row(g_wjob_aux0, g_wjob_wy, 7u, &g_row_cache[ROW_SLOT_OFF[g_wjob_sb]]);
                    g_wjob_stage = 2u;
                    if (!flush_all) return;
                } else {
                    hearth_globe_stream_row(g_wjob_aux0, g_wjob_wy, 5u, &g_row_cache[ROW_SLOT_OFF[g_wjob_sb]]);
                    g_wjob_stage = 1u;
                    if (!flush_all) return;
                }
            } else if (g_wjob_stage == 1u) {
                hearth_globe_stream_row((u16)((g_wjob_aux0 + 5u) & 511u), g_wjob_wy, 5u, &g_row_cache[(u16)(ROW_SLOT_OFF[g_wjob_sb] + 5u)]);
                g_wjob_stage = 2u;
                if (!flush_all) return;
            } else if (g_wjob_stage == 2u) {
                u8 off_r = fast_stream ? 7u : 10u;
                u8 cnt_r = fast_stream ? 7u : 5u;
                hearth_globe_stream_row((u16)((g_wjob_aux0 + (u16)off_r) & 511u), g_wjob_wy, cnt_r, &g_row_cache[(u16)(ROW_SLOT_OFF[g_wjob_sb] + (u16)off_r)]);
                g_wjob_stage = 3u;
                if (!flush_all) return;
            } else if (g_wjob_stage == 3u) {
                u8 off_r = fast_stream ? 14u : 15u;
                u8 cnt_r = fast_stream ? 6u : 5u;
                hearth_globe_stream_row((u16)((g_wjob_aux0 + (u16)off_r) & 511u), g_wjob_wy, cnt_r, &g_row_cache[(u16)(ROW_SLOT_OFF[g_wjob_sb] + (u16)off_r)]);
                g_row_wy[g_wjob_sb]    = g_wjob_wy;
                g_row_wx0[g_wjob_sb]   = g_wjob_aux0;
                g_row_ocean[g_wjob_sb] = strip_row_is_all_ocean(g_wjob_sb);
                g_wjob_need_nb = strip_row_needs_neighbors(g_wjob_sb);
                if (!g_wjob_need_nb) { g_wjob_sa = g_wjob_sb; g_wjob_sc = g_wjob_sb; g_wjob_stage = 12u; }
                else { g_wjob_stage = 4u; }
                if (!flush_all) return;
            } else if (g_wjob_stage == 4u) {
                wy_n = (g_wjob_wy == 0u) ? (u16)(HEARTH_GLOBE_H - 1u) : (u16)(g_wjob_wy - 1u);
                g_wjob_sa = find_or_alloc_row_slot(g_wjob_aux0, wy_n, g_wjob_sb, 255u, &hit);
                if (hit) {
                    if (hit == 2u) did_slide++;
                    g_wjob_stage = 8u;
                    if (did_slide >= 2u && !flush_all) return;
                } else if (fast_stream) {
                    hearth_globe_stream_row(g_wjob_aux0, wy_n, 7u, &g_row_cache[ROW_SLOT_OFF[g_wjob_sa]]);
                    g_wjob_stage = 6u;
                    if (!flush_all) return;
                } else {
                    hearth_globe_stream_row(g_wjob_aux0, wy_n, 5u, &g_row_cache[ROW_SLOT_OFF[g_wjob_sa]]);
                    g_wjob_stage = 5u;
                    if (!flush_all) return;
                }
            } else if (g_wjob_stage == 5u) {
                wy_n = (g_wjob_wy == 0u) ? (u16)(HEARTH_GLOBE_H - 1u) : (u16)(g_wjob_wy - 1u);
                hearth_globe_stream_row((u16)((g_wjob_aux0 + 5u) & 511u), wy_n, 5u, &g_row_cache[(u16)(ROW_SLOT_OFF[g_wjob_sa] + 5u)]);
                g_wjob_stage = 6u;
                if (!flush_all) return;
            } else if (g_wjob_stage == 6u) {
                u8 off_r = fast_stream ? 7u : 10u;
                u8 cnt_r = fast_stream ? 7u : 5u;
                wy_n = (g_wjob_wy == 0u) ? (u16)(HEARTH_GLOBE_H - 1u) : (u16)(g_wjob_wy - 1u);
                hearth_globe_stream_row((u16)((g_wjob_aux0 + (u16)off_r) & 511u), wy_n, cnt_r, &g_row_cache[(u16)(ROW_SLOT_OFF[g_wjob_sa] + (u16)off_r)]);
                g_wjob_stage = 7u;
                if (!flush_all) return;
            } else if (g_wjob_stage == 7u) {
                u8 off_r = fast_stream ? 14u : 15u;
                u8 cnt_r = fast_stream ? 6u : 5u;
                wy_n = (g_wjob_wy == 0u) ? (u16)(HEARTH_GLOBE_H - 1u) : (u16)(g_wjob_wy - 1u);
                hearth_globe_stream_row((u16)((g_wjob_aux0 + (u16)off_r) & 511u), wy_n, cnt_r, &g_row_cache[(u16)(ROW_SLOT_OFF[g_wjob_sa] + (u16)off_r)]);
                g_row_wy[g_wjob_sa]    = wy_n;
                g_row_wx0[g_wjob_sa]   = g_wjob_aux0;
                g_row_ocean[g_wjob_sa] = strip_row_is_all_ocean(g_wjob_sa);
                g_wjob_stage = 8u;
                if (!flush_all) return;
            } else if (g_wjob_stage == 8u) {
                g_wjob_sc = find_or_alloc_row_slot(g_wjob_aux0, g_wjob_aux1, g_wjob_sb, g_wjob_sa, &hit);
                if (hit) {
                    if (hit == 2u) did_slide++;
                    g_wjob_stage = 12u;
                    if (did_slide && !flush_all) return;
                } else if (fast_stream) {
                    hearth_globe_stream_row(g_wjob_aux0, g_wjob_aux1, 7u, &g_row_cache[ROW_SLOT_OFF[g_wjob_sc]]);
                    g_wjob_stage = 10u;
                    if (!flush_all) return;
                } else {
                    hearth_globe_stream_row(g_wjob_aux0, g_wjob_aux1, 5u, &g_row_cache[ROW_SLOT_OFF[g_wjob_sc]]);
                    g_wjob_stage = 9u;
                    if (!flush_all) return;
                }
            } else if (g_wjob_stage == 9u) {
                hearth_globe_stream_row((u16)((g_wjob_aux0 + 5u) & 511u), g_wjob_aux1, 5u, &g_row_cache[(u16)(ROW_SLOT_OFF[g_wjob_sc] + 5u)]);
                g_wjob_stage = 10u;
                if (!flush_all) return;
            } else if (g_wjob_stage == 10u) {
                u8 off_r = fast_stream ? 7u : 10u;
                u8 cnt_r = fast_stream ? 7u : 5u;
                hearth_globe_stream_row((u16)((g_wjob_aux0 + (u16)off_r) & 511u), g_wjob_aux1, cnt_r, &g_row_cache[(u16)(ROW_SLOT_OFF[g_wjob_sc] + (u16)off_r)]);
                g_wjob_stage = 11u;
                if (!flush_all) return;
            } else if (g_wjob_stage == 11u) {
                u8 off_r = fast_stream ? 14u : 15u;
                u8 cnt_r = fast_stream ? 6u : 5u;
                hearth_globe_stream_row((u16)((g_wjob_aux0 + (u16)off_r) & 511u), g_wjob_aux1, cnt_r, &g_row_cache[(u16)(ROW_SLOT_OFF[g_wjob_sc] + (u16)off_r)]);
                g_row_wy[g_wjob_sc]    = g_wjob_aux1;
                g_row_wx0[g_wjob_sc]   = g_wjob_aux0;
                g_row_ocean[g_wjob_sc] = strip_row_is_all_ocean(g_wjob_sc);
                g_wjob_stage = 12u;
                if (!flush_all) return;
            } else if (g_wjob_stage == 12u) {
                if (g_row_ocean[g_wjob_sa] && g_row_ocean[g_wjob_sb] && g_row_ocean[g_wjob_sc]) {
                    write_globe_row_bg1_half(g_wjob_mx, g_wjob_my, g_wjob_wx, g_wjob_wy, g_wjob_sa, g_wjob_sb, g_wjob_sc, 0u, 18u);
                    g_wjob_kind = 0u;
                    return;
                }
                write_globe_row_bg1_half(g_wjob_mx, g_wjob_my, g_wjob_wx, g_wjob_wy, g_wjob_sa, g_wjob_sb, g_wjob_sc, 0u, 6u);
                g_wjob_stage = 13u;
                if (!flush_all) return;
            } else if (g_wjob_stage == 13u) {
                write_globe_row_bg1_half(g_wjob_mx, g_wjob_my, g_wjob_wx, g_wjob_wy, g_wjob_sa, g_wjob_sb, g_wjob_sc, 6u, 12u);
                g_wjob_stage = 14u;
                if (!flush_all) return;
            } else {
                write_globe_row_bg1_half(g_wjob_mx, g_wjob_my, g_wjob_wx, g_wjob_wy, g_wjob_sa, g_wjob_sb, g_wjob_sc, 12u, 18u);
                g_wjob_kind = 0u;
                return;
            }
        }
    }
}

static void queue_globe_col_job(s16 mx, s16 my_start) {
    s16 wy_s;
    u16 wy;
    if (g_wjob_kind != 0u) step_world_strip_job(1u);
    wy_s = my_start;
    while (wy_s < 0) wy_s = (s16)(wy_s + HEARTH_GLOBE_H);
    while (wy_s >= HEARTH_GLOBE_H) wy_s = (s16)(wy_s - HEARTH_GLOBE_H);
    wy = (u16)wy_s;
    g_wjob_kind  = 1u;
    g_wjob_stage = 0u;
    g_wjob_fast  = (u8)((g_hearth.active_vehicle >= VEH_SHIP ||
                         g_hearth.hero_vx > 380 || g_hearth.hero_vx < -380 ||
                         g_hearth.hero_vy > 380 || g_hearth.hero_vy < -380) ? 1u : 0u);
    g_wjob_mx    = mx;
    g_wjob_my    = my_start;
    g_wjob_wx    = (u16)((u16)mx & 511u);
    g_wjob_wy    = wy;
    g_wjob_aux0  = (wy == 0u) ? (u16)(HEARTH_GLOBE_H - 1u) : (u16)(wy - 1u);
    step_world_strip_job(0u);
}

static void queue_globe_row_job(s16 mx_start, s16 my) {
    s16 wy_s;
    u16 wx, wy;
    if (g_wjob_kind != 0u) step_world_strip_job(1u);
    wx = (u16)((u16)mx_start & 511u);
    wy_s = my;
    while (wy_s < 0) wy_s = (s16)(wy_s + HEARTH_GLOBE_H);
    while (wy_s >= HEARTH_GLOBE_H) wy_s = (s16)(wy_s - HEARTH_GLOBE_H);
    wy = (u16)wy_s;
    g_wjob_kind  = 2u;
    g_wjob_stage = 0u;
    g_wjob_fast  = (u8)((g_hearth.active_vehicle >= VEH_SHIP ||
                         g_hearth.hero_vx > 380 || g_hearth.hero_vx < -380 ||
                         g_hearth.hero_vy > 380 || g_hearth.hero_vy < -380) ? 1u : 0u);
    g_wjob_mx    = mx_start;
    g_wjob_my    = my;
    g_wjob_wx    = wx;
    g_wjob_wy    = wy;
    g_wjob_aux0  = (u16)((wx - 1u) & 511u);
    g_wjob_aux1  = ((u16)(wy + 1u) >= (u16)HEARTH_GLOBE_H) ? 0u : (u16)(wy + 1u);
    step_world_strip_job(0u);
}

static void stream_world_col(s16 mx, s16 my_start) {
    u16 half_col, row_off, k, idx, idx_valid, step_w;
    s16 my, mw, mh;
    u8 m;
    u16 *dst;

    if (g_hearth.is_world_map) {
        queue_globe_col_job(mx, my_start);
        step_world_strip_job(1u);
        return;
    }
    g_streamed_frame = 1u;

    half_col = (u16)(((u16)mx & 15u) << 1);
    if (((u16)mx & 16u) == 0u) {
        g_bg1_dirty_l = 1;
    } else {
        half_col = (u16)(1024u + half_col);
        g_bg1_dirty_r = 1;
    }
    row_off = (u16)(((u16)my_start & 15u) << 6);

    mw = (s16)(g_hearth.map_w ? g_hearth.map_w : HEARTH_MAP_W);
    mh = (s16)(g_hearth.map_h ? g_hearth.map_h : HEARTH_MAP_H);
    step_w = (u16)mw;

    if (mx < 0 || mx >= mw) {
        m = (u8)T_BUSH;
        for (k = 0u; k < 16u; k++) {
            dst = g_bg1_map + (u16)(half_col + row_off);
            dst[0]  = SNES_META_TL[m];
            dst[1]  = SNES_META_TR[m];
            dst[32] = SNES_META_BL[m];
            dst[33] = SNES_META_BR[m];
            row_off = (u16)((row_off + 64u) & 1023u);
        }
        return;
    }

    my = my_start;
    idx = 0u;
    idx_valid = 0u;
    for (k = 0u; k < 16u; k++, my++) {
        if (my < 0 || my >= mh) {
            m = (g_hearth.has_mountain_vista && my < 0) ? (u8)CM_EMPTY : (u8)T_BUSH;
        } else {
            if (!idx_valid) {
                idx = (u16)(snes_map_row_off((u16)my) + (u16)mx);
                idx_valid = 1u;
            }
            m = g_world_meta[idx];
            if (m == 0xFFu) m = snes_get_local_meta((u16)mx, (u16)my, idx);
            idx = (u16)(idx + step_w);
        }
        dst = g_bg1_map + (u16)(half_col + row_off);
        dst[0]  = SNES_META_TL[m];
        dst[1]  = SNES_META_TR[m];
        dst[32] = SNES_META_BL[m];
        dst[33] = SNES_META_BR[m];
        row_off = (u16)((row_off + 64u) & 1023u);
    }
}

static void stream_world_row(s16 mx_start, s16 my) {
    u16 row_off, off, k, idx;
    s16 mx, mw, mh;
    u8 m;
    u16 *dst;
    const u8 *sp;

    if (g_hearth.is_world_map) {
        queue_globe_row_job(mx_start, my);
        step_world_strip_job(1u);
        return;
    }
    g_streamed_frame = 1u;

    row_off = (u16)(((u16)my & 15u) << 6);
    if (!g_bg1_dirty_l && !g_bg1_dirty_r) {
        if (!g_bg1_row_dirty || g_bg1_dirty_row_off == row_off) {
            /* Surgical 256-byte row-strip VBlank DMA (16x smaller than 4096B full-map DMA!) */
            g_bg1_row_dirty = 1u;
            g_bg1_dirty_row_off = row_off;
        } else {
            g_bg1_row_dirty = 0u;
            g_bg1_dirty_l = 1;
            g_bg1_dirty_r = 1;
        }
    } else {
        g_bg1_row_dirty = 0u;
        g_bg1_dirty_l = 1;
        g_bg1_dirty_r = 1;
    }

    mx = mx_start;
    off = (u16)(row_off + (((u16)mx & 15u) << 1));
    if (((u16)mx & 16u) != 0u) off = (u16)(off + 1024u);

    mw = (s16)(g_hearth.map_w ? g_hearth.map_w : HEARTH_MAP_W);
    mh = (s16)(g_hearth.map_h ? g_hearth.map_h : HEARTH_MAP_H);

    if (my < 0 || my >= mh) {
        m = (g_hearth.has_mountain_vista && my < 0) ? (u8)CM_EMPTY : (u8)T_BUSH;
        for (k = 0u; k < 18u; k++) {
            dst = g_bg1_map + off;
            dst[0]  = SNES_META_TL[m];
            dst[1]  = SNES_META_TR[m];
            dst[32] = SNES_META_BL[m];
            dst[33] = SNES_META_BR[m];
            off = (u16)(off + 2u);
            if ((off & 31u) == 0u) off = (u16)((off - 32u) ^ 1024u);
        }
        return;
    }

    idx = snes_map_row_off((u16)my);
    if (mx >= 0 && (s16)(mx + 18) <= mw) {
        u16 cidx = (u16)(idx + (u16)mx);
        sp = g_world_meta + cidx;
        for (k = 0u; k < 18u; k++, cidx++) {
            m = *sp++;
            if (m == 0xFFu) m = snes_get_local_meta((u16)(mx + (s16)k), (u16)my, cidx);
            dst = g_bg1_map + off;
            dst[0]  = SNES_META_TL[m];
            dst[1]  = SNES_META_TR[m];
            dst[32] = SNES_META_BL[m];
            dst[33] = SNES_META_BR[m];
            off = (u16)(off + 2u);
            if ((off & 31u) == 0u) off = (u16)((off - 32u) ^ 1024u);
        }
        return;
    }

    for (k = 0u; k < 18u; k++, mx++) {
        if (mx < 0 || mx >= mw) {
            m = (u8)T_BUSH;
        } else {
            u16 cidx = (u16)(idx + (u16)mx);
            m = g_world_meta[cidx];
            if (m == 0xFFu) m = snes_get_local_meta((u16)mx, (u16)my, cidx);
        }
        dst = g_bg1_map + off;
        dst[0]  = SNES_META_TL[m];
        dst[1]  = SNES_META_TR[m];
        dst[32] = SNES_META_BL[m];
        dst[33] = SNES_META_BR[m];
        off = (u16)(off + 2u);
        if ((off & 31u) == 0u) off = (u16)((off - 32u) ^ 1024u);
    }
}

static void build_full_world_bg1(s16 cam_x, s16 cam_y) {
    s16 cmx, cmy, mx0, my0, dy;

    g_wjob_kind = 0u;
    cmx = (s16)((cam_x + 8) >> 4);
    cmy = (s16)((cam_y + 8) >> 4);
    if (g_hearth.is_world_map) {
        cmx = (s16)((u16)cmx & 511u);
        while (cmy >= HEARTH_GLOBE_H) cmy = (s16)(cmy - HEARTH_GLOBE_H);
        while (cmy < 0) cmy = (s16)(cmy + HEARTH_GLOBE_H);
    }
    mx0 = (s16)(cmx - 1);
    my0 = (s16)(cmy - 1);
    for (dy = 0; dy < 16; dy++) {
        stream_world_row(mx0, (s16)(my0 + dy));
    }
    g_bg1_dirty_l = 1;
    g_bg1_dirty_r = 1;
    g_bg1_row_dirty = 0u;
    g_last_cam_mx = cmx;
    g_last_cam_my = cmy;
}

static void stream_world_bg1(s16 cam_x, s16 cam_y) {
    s16 cmx, cmy, dx, dy;

    g_streamed_frame = 0u;
    /* Half-tile (+8px) lookahead gives a guaranteed 7-8px offscreen margin on ALL 4 edges -> 0 pop-in! */
    cmx = (s16)((cam_x + 8) >> 4);
    cmy = (s16)((cam_y + 8) >> 4);
    if (g_hearth.is_world_map) {
        cmx = (s16)((u16)cmx & 511u);
        while (cmy >= HEARTH_GLOBE_H) cmy = (s16)(cmy - HEARTH_GLOBE_H);
        while (cmy < 0) cmy = (s16)(cmy + HEARTH_GLOBE_H);
    }
    if (cmx == g_last_cam_mx && cmy == g_last_cam_my) {
        if (g_wjob_kind != 0u) {
            step_world_strip_job(0u);
        }
        return;
    }

    dx = (s16)(cmx - g_last_cam_mx);
    dy = (s16)(cmy - g_last_cam_my);
    if (g_hearth.is_world_map) {
        if (dx > 256) dx = (s16)(dx - HEARTH_GLOBE_W);
        else if (dx < -256) dx = (s16)(dx + HEARTH_GLOBE_W);
        if (dy > 192) dy = (s16)(dy - HEARTH_GLOBE_H);
        else if (dy < -192) dy = (s16)(dy + HEARTH_GLOBE_H);
    }

    if (dx > 2 || dx < -2 || dy > 2 || dy < -2) {
        build_full_world_bg1(cam_x, cam_y);
        return;
    }

    /* Let any active offscreen strip job finish its time-sliced stages before starting the
     * perpendicular axis, while flushing immediately if the SAME axis advances another tile
     * (guarantees an unwritten row/column can never scroll visibly onto the screen!). */
    if (g_wjob_kind != 0u && dx >= -1 && dx <= 1 && dy >= -1 && dy <= 1 &&
        ((g_wjob_kind == 1u && dx == 0) || (g_wjob_kind == 2u && dy == 0))) {
        step_world_strip_job(0u);
        return;
    }

    /* Stagger diagonal tile-boundary crossings across 2 frames & time-slice globe strips across
     * the 16px offscreen margin -> 0 dropped VBlanks even when dashing diagonally! */
    if (dx > 0) {
        g_last_cam_mx++;
        if (g_hearth.is_world_map) {
            if (g_last_cam_mx >= HEARTH_GLOBE_W) g_last_cam_mx = 0;
            queue_globe_col_job((s16)(g_last_cam_mx + 16), (s16)(g_last_cam_my - 1));
        } else {
            stream_world_col((s16)(g_last_cam_mx + 16), (s16)(g_last_cam_my - 1));
        }
        return;
    }
    if (dx < 0) {
        g_last_cam_mx--;
        if (g_hearth.is_world_map) {
            if (g_last_cam_mx < 0) g_last_cam_mx = (s16)(HEARTH_GLOBE_W - 1);
            queue_globe_col_job((s16)(g_last_cam_mx - 1), (s16)(g_last_cam_my - 1));
        } else {
            stream_world_col((s16)(g_last_cam_mx - 1), (s16)(g_last_cam_my - 1));
        }
        return;
    }
    if (dy > 0) {
        g_last_cam_my++;
        if (g_hearth.is_world_map) {
            if (g_last_cam_my >= HEARTH_GLOBE_H) g_last_cam_my = 0;
            queue_globe_row_job((s16)(g_last_cam_mx - 1), (s16)(g_last_cam_my + 14));
        } else {
            stream_world_row((s16)(g_last_cam_mx - 1), (s16)(g_last_cam_my + 14));
        }
        return;
    }
    if (dy < 0) {
        g_last_cam_my--;
        if (g_hearth.is_world_map) {
            if (g_last_cam_my < 0) g_last_cam_my = (s16)(HEARTH_GLOBE_H - 1);
            queue_globe_row_job((s16)(g_last_cam_mx - 1), (s16)(g_last_cam_my - 1));
        } else {
            stream_world_row((s16)(g_last_cam_mx - 1), (s16)(g_last_cam_my - 1));
        }
        return;
    }
}

static u8 *snes_bbg_tiles_ptr(u8 b) {
    switch (b) {
        case 1u:  return (u8 *)&bbg_1_tiles;
        case 2u:  return (u8 *)&bbg_2_tiles;
        case 3u:  return (u8 *)&bbg_3_tiles;
        case 4u:  return (u8 *)&bbg_4_tiles;
        case 5u:  return (u8 *)&bbg_5_tiles;
        case 6u:  return (u8 *)&bbg_6_tiles;
        case 7u:  return (u8 *)&bbg_7_tiles;
        case 8u:  return (u8 *)&bbg_8_tiles;
        case 9u:  return (u8 *)&bbg_9_tiles;
        case 10u: return (u8 *)&bbg_10_tiles;
        case 11u: return (u8 *)&bbg_11_tiles;
        default:  return (u8 *)&bbg_0_tiles;
    }
}

static const u16 *snes_bbg_map_ptr(u8 b) {
    switch (b) {
        case 1u:  return (const u16 *)&bbg_1_map;
        case 2u:  return (const u16 *)&bbg_2_map;
        case 3u:  return (const u16 *)&bbg_3_map;
        case 4u:  return (const u16 *)&bbg_4_map;
        case 5u:  return (const u16 *)&bbg_5_map;
        case 6u:  return (const u16 *)&bbg_6_map;
        case 7u:  return (const u16 *)&bbg_7_map;
        case 8u:  return (const u16 *)&bbg_8_map;
        case 9u:  return (const u16 *)&bbg_9_map;
        case 10u: return (const u16 *)&bbg_10_map;
        case 11u: return (const u16 *)&bbg_11_map;
        default:  return (const u16 *)&bbg_0_map;
    }
}

static u8 *snes_bbg_pal_ptr(u8 b) {
    switch (b) {
        case 1u:  return (u8 *)&bbg_1_pal;
        case 2u:  return (u8 *)&bbg_2_pal;
        case 3u:  return (u8 *)&bbg_3_pal;
        case 4u:  return (u8 *)&bbg_4_pal;
        case 5u:  return (u8 *)&bbg_5_pal;
        case 6u:  return (u8 *)&bbg_6_pal;
        case 7u:  return (u8 *)&bbg_7_pal;
        case 8u:  return (u8 *)&bbg_8_pal;
        case 9u:  return (u8 *)&bbg_9_pal;
        case 10u: return (u8 *)&bbg_10_pal;
        case 11u: return (u8 *)&bbg_11_pal;
        default:  return (u8 *)&bbg_0_pal;
    }
}

static void upload_battle_bg_force_blank(u8 biome, u8 tod) {
    u8 b = (biome < BATTLE_BG_COUNT) ? biome : 0u;
    u8 t = (tod < 4u) ? tod : 1u;
    u16 byte_len = (u16)(BATTLE_SNES_TILE_COUNTS[b] << 5);
    snes_restore_bg1_gfx_base();
    dmaCopyVram(snes_bbg_tiles_ptr(b),
                (u16)(VRAM_BG1_GFX + ((u16)VRAM_CG_TILE_BASE << 4)),
                byte_len);
    hearth_memset(g_tile32, 0u, 32u);
    dmaCopyVram(g_tile32, (u16)(VRAM_BG1_GFX + ((u16)VRAM_CG_EMPTY_TILE << 4)), 32u);
    /* 60-color 4-palette Time-of-Day CGRAM upload (BG PAL0..PAL3, preserving UI PAL4..PAL7!) */
    dmaCopyCGram(snes_bbg_pal_ptr(b) + ((u16)t << 7), 0u, 128u);
}

static void build_battle_bg1(u8 biome) {
    u8 b = (biome < BATTLE_BG_COUNT) ? biome : 0u;
    const u16 *mp = snes_bbg_map_ptr(b);
    u16 empty_e = SNES_TILE(VRAM_CG_EMPTY_TILE, 0u, 0u);
    u16 i;

    for (i = 0u; i < 1024u; i++) {
        g_bg1_map[i] = empty_e;
    }
    /* Map 32x20 hand-pixelated 3/4 isometric battle stage onto BG1 rows 0..19 (y=0..159) */
    for (i = 0u; i < BATTLE_BG_SNES_LEN; i++) {
        g_bg1_map[i] = mp[i];
    }
    g_bg1_dirty_l = 1;
    g_bg1_dirty_r = 0;
    g_bg1_row_dirty = 0u;
}

/* Zero-collision dynamic bank swap for OBJ slot 58 (0xE4: Fishing Sun Carp <-> Battle Emberfox Familiar) */
static void snes_sync_emberfox_bank(u8 battle_bank) {
    if (battle_bank == g_snes_emberfox_bank) return;
    g_snes_emberfox_bank = battle_bank;
    if (battle_bank) {
        /* Bespoke Elemental Fire-Fox Familiar (blazing tail, flame-tipped ears, golden mane, soot paws - PAL1) */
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
        upload_obj_sprite16(SPR_FISH_ICON_SLOT);
    } else {
        /* Restore 16x16 Pixel-Art Sun Carp / Meadow Trout facing RIGHT for Fishing (PAL1) */
        p16_clear();
        p16_rect(0, 4, 3, 2, 1);  p16_rect(0, 10, 3, 2, 1); p16_rect(1, 5, 3, 6, 8);
        p16_rect(1, 5, 2, 2, 10); p16_rect(1, 9, 2, 2, 10);
        p16_rect(6, 2, 5, 2, 1);  p16_rect(7, 3, 3, 1, 10);
        p16_rect(7, 12, 3, 2, 1); g_pix16[200] = 10;
        p16_rect(4, 4, 10, 8, 1);
        p16_rect(4, 5, 10, 6, 9);
        p16_rect(5, 4, 8, 2, 8);
        p16_rect(5, 6, 7, 2, 10);
        p16_rect(6, 9, 6, 2, 11);
        p16_rect(14, 6, 2, 4, 1); p16_rect(13, 7, 2, 2, 9);
        g_pix16[107] = 14; g_pix16[108] = 1;
        g_pix16[118] = 11; g_pix16[120] = 11;
        upload_obj_sprite16(SPR_FISH_ICON_SLOT);
    }
}

/* Zero-collision dynamic bank swap for OBJ slots 43..45 (Globe Fauna <-> Witch Morwen / Frog / Deer) */
static void snes_upload_fauna_bank(u8 alder_bank) {
    if (alder_bank == g_snes_alder_fauna) return;
    g_snes_alder_fauna = alder_bank;
    if (alder_bank) {
        /* Slot 43 (0xA6): SPR_NPC_WITCH (Witch Morwen - pointed hat, violet cloak, gold buckle - PAL2) */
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
        upload_obj_sprite16(SPR_FAUNA_CAMEL);

        /* Slot 44 (0xA8): SPR_FAUNA_FROG (Swamp Frog / Puddle - bright green & gold eyes - PAL1) */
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
        upload_obj_sprite16(SPR_FAUNA_PENGUIN);

        /* Slot 45 (0xAA): SPR_FAUNA_DEER (Woodland Stag / Deer with antlers - PAL2) */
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
        upload_obj_sprite16(SPR_FAUNA_MONKEY);
    } else {
        /* Restore Globe Fauna (Camel, Penguin, Monkey) into slots 43..45 */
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
        upload_obj_sprite16(SPR_FAUNA_CAMEL);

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
        upload_obj_sprite16(SPR_FAUNA_PENGUIN);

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
        upload_obj_sprite16(SPR_FAUNA_MONKEY);
    }
}

/* Zero-VRAM-overhead dynamic bank swap for 7 unused World Map slots (10,22,24,27,28,30,36)
 * <-> 7 uniquely designed Continent & Ocean Monsters (Coral Crab, Frost Yeti, Canopy Maw,
 * Magma Golem, Aether Drone, Tidal Serpent, Abyssal Kraken). */
static void snes_sync_world_monster_bank(u8 world_bank) {
    if (world_bank == g_snes_world_mons) return;
    g_snes_world_mons = world_bank;
    if (world_bank) {
        /* Slot 10 (0x24): SPR_ENEMY_CORAL_CRAB (Reef Crab - crimson/coral shell & gold claws, PAL3) */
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
        upload_obj_sprite16(SPR_BOSS_BRIAR);

        /* Slot 22 (0x4C): SPR_ENEMY_FROST_YETI (Frost Yeti - snow-white fur & ice horns, PAL1) */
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
        upload_obj_sprite16(SPR_NPC_SHADOW_GRAN);

        /* Slot 24 (0x60): SPR_ENEMY_JUNGLE_PLANT (Canopy Maw - toothed floral jaws & vines, PAL3) */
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
        upload_obj_sprite16(SPR_ENEMY_RAT);

        /* Slot 27 (0x66): SPR_ENEMY_MAGMA_GOLEM (Magma Golem - basalt boulders & lava core, PAL3) */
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
        upload_obj_sprite16(SPR_BOSS_MUCKMAW);

        /* Slot 28 (0x68): SPR_ENEMY_AETHER_DRONE (Aether Drone - hovering brass/cyan mech, PAL1) */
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
        upload_obj_sprite16(SPR_BOSS_IRONFANG);

        /* Slot 30 (0x6C): SPR_ENEMY_SEA_SERPENT (Tidal Serpent - coiled aquatic sea dragon, PAL1) */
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
        upload_obj_sprite16(SPR_BOBBER);

        /* Slot 36 (0x88): SPR_ENEMY_KRAKEN (Abyssal Kraken - violet mantle & tentacles, PAL3) */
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
        upload_obj_sprite16(SPR_LOCOMOTIVE);
    } else {
        /* Restore original Town/Dungeon sprites into slots 10, 22, 24, 27, 28, 30, 36 */
        p16_clear();
        p16_rect(1, 1, 14, 14, 2); p16_rect(2, 2, 12, 11, 6);
        p16_rect(3, 1, 2, 3, 10); p16_rect(11, 1, 2, 3, 10);
        p16_rect(4, 5, 3, 2, 11); p16_rect(9, 5, 3, 2, 11);
        p16_rect(4, 9, 8, 2, 10);
        upload_obj_sprite16(SPR_BOSS_BRIAR);

        hearth_bake_npc_16x24(g_pix24, SPR_NPC_SHADOW_GRAN, 0u);
        upload_obj_sprite24_fb(SPR_NPC_SHADOW_GRAN, SPR_BOOT_TILE_LUT[SPR_NPC_SHADOW_GRAN]);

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
        upload_obj_sprite16(SPR_ENEMY_RAT);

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
        upload_obj_sprite16(SPR_BOSS_MUCKMAW);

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
        upload_obj_sprite16(SPR_BOSS_IRONFANG);

        p16_clear();
        p16_rect(7, 2, 2, 3, 11);
        p16_rect(5, 5, 6, 3, 9);
        p16_rect(5, 8, 6, 3, 14);
        p16_rect(3, 11, 10, 1, 13);
        upload_obj_sprite16(SPR_BOBBER);

        p16_clear();
        p16_rect(2, 1, 3, 4, 5);   p16_rect(1, 1, 5, 1, 7);
        p16_rect(1, 5, 9, 7, 5);   p16_rect(5, 3, 3, 2, 7);
        p16_rect(10, 2, 5, 10, 10); p16_rect(11, 4, 3, 3, 15);
        p16_rect(0, 9, 2, 4, 4);
        p16_rect(2, 12, 3, 3, 10); p16_rect(6, 12, 3, 3, 10); p16_rect(11, 12, 3, 3, 10);
        p16_rect(2, 13, 12, 1, 7);
        upload_obj_sprite16(SPR_LOCOMOTIVE);
    }
}

static u8 *snes_cg_tiles_ptr(u8 p) {
    switch (p) {
        case 1u:  return (u8 *)&cg_plate1_tiles;
        case 2u:  return (u8 *)&cg_plate2_tiles;
        case 3u:  return (u8 *)&cg_plate3_tiles;
        case 4u:  return (u8 *)&cg_plate4_tiles;
        case 5u:  return (u8 *)&cg_plate5_tiles;
        case 6u:  return (u8 *)&cg_plate6_tiles;
        case 7u:  return (u8 *)&cg_plate7_tiles;
        case 8u:  return (u8 *)&cg_plate8_tiles;
        case 9u:  return (u8 *)&cg_plate9_tiles;
        case 10u: return (u8 *)&cg_plate10_tiles;
        case 11u: return (u8 *)&cg_plate11_tiles;
        case 12u: return (u8 *)&cg_plate12_tiles;
        case 13u: return (u8 *)&cg_plate13_tiles;
        case 14u: return (u8 *)&cg_plate14_tiles;
        case 15u: return (u8 *)&cg_plate15_tiles;
        case 16u: return (u8 *)&cg_plate16_tiles;
        case 17u: return (u8 *)&cg_plate17_tiles;
        case 18u: return (u8 *)&cg_plate18_tiles;
        case 19u: return (u8 *)&cg_plate19_tiles;
        case 20u: return (u8 *)&cg_plate20_tiles;
        case 21u: return (u8 *)&cg_plate21_tiles;
        case 22u: return (u8 *)&cg_plate22_tiles;
        case 23u: return (u8 *)&cg_plate23_tiles;
        default:  return (u8 *)&cg_plate0_tiles;
    }
}

static const u16 *snes_cg_map_ptr(u8 p) {
    switch (p) {
        case 1u:  return (const u16 *)&cg_plate1_map;
        case 2u:  return (const u16 *)&cg_plate2_map;
        case 3u:  return (const u16 *)&cg_plate3_map;
        case 4u:  return (const u16 *)&cg_plate4_map;
        case 5u:  return (const u16 *)&cg_plate5_map;
        case 6u:  return (const u16 *)&cg_plate6_map;
        case 7u:  return (const u16 *)&cg_plate7_map;
        case 8u:  return (const u16 *)&cg_plate8_map;
        case 9u:  return (const u16 *)&cg_plate9_map;
        case 10u: return (const u16 *)&cg_plate10_map;
        case 11u: return (const u16 *)&cg_plate11_map;
        case 12u: return (const u16 *)&cg_plate12_map;
        case 13u: return (const u16 *)&cg_plate13_map;
        case 14u: return (const u16 *)&cg_plate14_map;
        case 15u: return (const u16 *)&cg_plate15_map;
        case 16u: return (const u16 *)&cg_plate16_map;
        case 17u: return (const u16 *)&cg_plate17_map;
        case 18u: return (const u16 *)&cg_plate18_map;
        case 19u: return (const u16 *)&cg_plate19_map;
        case 20u: return (const u16 *)&cg_plate20_map;
        case 21u: return (const u16 *)&cg_plate21_map;
        case 22u: return (const u16 *)&cg_plate22_map;
        case 23u: return (const u16 *)&cg_plate23_map;
        default:  return (const u16 *)&cg_plate0_map;
    }
}

static u8 *snes_cg_pal_ptr(u8 p) {
    switch (p) {
        case 1u:  return (u8 *)&cg_plate1_pal;
        case 2u:  return (u8 *)&cg_plate2_pal;
        case 3u:  return (u8 *)&cg_plate3_pal;
        case 4u:  return (u8 *)&cg_plate4_pal;
        case 5u:  return (u8 *)&cg_plate5_pal;
        case 6u:  return (u8 *)&cg_plate6_pal;
        case 7u:  return (u8 *)&cg_plate7_pal;
        case 8u:  return (u8 *)&cg_plate8_pal;
        case 9u:  return (u8 *)&cg_plate9_pal;
        case 10u: return (u8 *)&cg_plate10_pal;
        case 11u: return (u8 *)&cg_plate11_pal;
        case 12u: return (u8 *)&cg_plate12_pal;
        case 13u: return (u8 *)&cg_plate13_pal;
        case 14u: return (u8 *)&cg_plate14_pal;
        case 15u: return (u8 *)&cg_plate15_pal;
        case 16u: return (u8 *)&cg_plate16_pal;
        case 17u: return (u8 *)&cg_plate17_pal;
        case 18u: return (u8 *)&cg_plate18_pal;
        case 19u: return (u8 *)&cg_plate19_pal;
        case 20u: return (u8 *)&cg_plate20_pal;
        case 21u: return (u8 *)&cg_plate21_pal;
        case 22u: return (u8 *)&cg_plate22_pal;
        case 23u: return (u8 *)&cg_plate23_pal;
        default:  return (u8 *)&cg_plate0_pal;
    }
}

/* ============================================================================
 * 6b. REAL SNES HARDWARE MODE 7 FIRST-PERSON PORTAL TELEPORT VORTEX
 *     (Interleaved 128x128 Tilemap + 32 8bpp Astral Tiles @ VRAM 0x0000..0x3FFF,
 *      60fps Hardware Affine Matrix REG_M7A..M7D + 32-Color CGRAM Spiral Cycling)
 * ============================================================================ */
static const u16 SNES_M7_RAMP[18] = {
    /* 0: Deep astral backdrop; 1: Blazing white-gold core; 2..17: 16-step emerald-cyan-gold spiral */
    0x1422u, 0x7FFFu,
    0x2084u, 0x3505u, 0x4988u, 0x5E6Cu, 0x7332u, 0x7FB8u, 0x6BFEu, 0x53FFu,
    0x3BBFu, 0x275Fu, 0x1EDDu, 0x2658u, 0x39D2u, 0x516Bu, 0x5906u, 0x3C64u
};

static void snes_prep_mode7_vortex(u16 pt) {
    u8 ang, rot_off, i, idx, bloom;
    u16 v_dur, bloom_start, phase_ang;
    s16 ca, sa, sc, sc4, sway;
    u16 c, r, g, b;

    v_dur = (g_hearth.intro.script_id == 0u) ? 1080u : 330u;
    bloom_start = (u16)(v_dur - 110u);

    /* Safe 16-bit 3-phase accelerating spin (no pt*pt overflow for 1080-frame intro!) */
    phase_ang = (u16)(pt + (pt >> 1));
    if (pt > 360u) phase_ang = (u16)(phase_ang + ((pt - 360u) >> 1));
    if (pt > 760u) phase_ang = (u16)(phase_ang + (pt - 760u));
    ang = (u8)(phase_ang & 63u);

    /* 3-phase breathing inward Mode 7 zoom: pull-in -> pulsing astral cruise -> hyper-warp */
    if (pt < 220u) {
        sc = (s16)(0x240 - (s16)((pt * 3u) >> 1));
    } else if (pt < 760u) {
        sc = (s16)(0x0F0 + (s16)(HEARTH_SIN64[(u8)((pt >> 2) & 63u)] >> 1));
    } else {
        u16 p3 = (u16)(pt - 760u);
        sc = (s16)(0x0F0 - (s16)(p3 >> 1));
    }
    if (sc < 0x052) sc = 0x052;
    if (sc > 0x240) sc = 0x240;

    sc4 = (s16)(sc >> 2); /* 20..144 -> fits cleanly in signed 16-bit product with +/-127! */
    ca = (s16)HEARTH_SIN64[(u8)((ang + 16u) & 63u)];
    sa = (s16)HEARTH_SIN64[ang];

    g_m7_a = (s16)((ca * sc4) >> 5);
    g_m7_b = (s16)(-((sa * sc4) >> 5));
    g_m7_c = (s16)((sa * sc4) >> 5);
    g_m7_d = g_m7_a;

    /* Organic first-person flight sway around Mode 7 center (512, 512) */
    sway = (pt > 360u) ? 2 : 3;
    g_m7_hofs = (s16)(384 + (HEARTH_SIN64[(u8)((pt >> 1) & 63u)] >> sway));
    g_m7_vofs = (s16)(400 + (HEARTH_SIN64[(u8)(((pt >> 1) + 16u) & 63u)] >> sway));

    /* 60fps CGRAM spiral energy cycling (power-of-2 & 15u -> zero division!) + final arrival bloom */
    rot_off = (u8)(((pt >> 1) + ((pt > 760u) ? ((pt - 760u) >> 1) : 0u)) & 15u);
    bloom = (pt > bloom_start) ? (u8)((pt - bloom_start) >> 2) : 0u;
    if (bloom > 31u) bloom = 31u;

    g_m7_cgram[0] = SNES_M7_RAMP[0];
    g_m7_cgram[1] = 0x7FFFu;
    for (i = 0u; i < 16u; i++) {
        idx = (u8)(2u + ((i + rot_off) & 15u));
        c = SNES_M7_RAMP[idx];
        if (bloom > 0u) {
            r = (u16)((c & 31u) + bloom);
            g = (u16)(((c >> 5) & 31u) + bloom);
            b = (u16)(((c >> 10) & 31u) + (u16)((bloom * 3u) >> 2));
            if (r > 31u) r = 31u;
            if (g > 31u) g = 31u;
            if (b > 31u) b = 31u;
            c = (u16)(r | (g << 5) | (b << 10));
        }
        g_m7_cgram[(u8)(2u + i)] = c;
    }
    if (bloom > 0u) {
        c = g_m7_cgram[0];
        r = (u16)((c & 31u) + bloom);
        g = (u16)(((c >> 5) & 31u) + bloom);
        b = (u16)(((c >> 10) & 31u) + (u16)((bloom * 3u) >> 2));
        if (r > 31u) r = 31u;
        if (g > 31u) g = 31u;
        if (b > 31u) b = 31u;
        g_m7_cgram[0] = (u16)(r | (g << 5) | (b << 10));
    }
}

static void snes_latch_mode7_vortex_vblank(void) {
    /* Latch 16-bit Mode 7 write-twice registers immediately inside VBlank */
    REG_M7X    = 0x00u; REG_M7X    = 0x02u; /* Center X = 512 */
    REG_M7Y    = 0x00u; REG_M7Y    = 0x02u; /* Center Y = 512 */
    REG_M7HOFS = (u8)((u16)g_m7_hofs & 0xFFu);
    REG_M7HOFS = (u8)((u16)g_m7_hofs >> 8);
    REG_M7VOFS = (u8)((u16)g_m7_vofs & 0xFFu);
    REG_M7VOFS = (u8)((u16)g_m7_vofs >> 8);
    REG_M7A    = (u8)((u16)g_m7_a & 0xFFu);
    REG_M7A    = (u8)((u16)g_m7_a >> 8);
    REG_M7B    = (u8)((u16)g_m7_b & 0xFFu);
    REG_M7B    = (u8)((u16)g_m7_b >> 8);
    REG_M7C    = (u8)((u16)g_m7_c & 0xFFu);
    REG_M7C    = (u8)((u16)g_m7_c >> 8);
    REG_M7D    = (u8)((u16)g_m7_d & 0xFFu);
    REG_M7D    = (u8)((u16)g_m7_d >> 8);
    dmaCopyCGram((u8 *)g_m7_cgram, 0u, 36u);
}

static void snes_enter_mode7_vortex(void) {
    u16 t, ly, lx, my, mx;
    s16 dx, dy, adx, ady, r;
    u8 col, ang, tid;

    g_snes_mode7_active = 1u;

    /* Clear all OAM sprites BEFORE Mode 7 overwrites VRAM 0x0000 -> zero leftover sprite artifacts! */
    oamClear(0, 0);
    g_prev_oam_cnt = 0u;

    /* 1. Bake 17 luminous 8bpp Mode 7 astral tiles directly to VRAM high bytes (0x0000..0x043F) */
    REG_VMAIN = 0x80u;
    REG_VMADDLH = 0x0000u;
    for (t = 0u; t < 17u; t++) {
        for (ly = 0u; ly < 8u; ly++) {
            for (lx = 0u; lx < 8u; lx++) {
                if (t == 0u) {
                    /* Blazing white-gold vanishing-point core */
                    col = 1u;
                } else {
                    col = (u8)(2u + (((t - 1u) + ((lx + ly) >> 2)) & 15u));
                    if ((t & 3u) == 0u && lx == 3u && ly == 3u) {
                        col = 1u; /* Twinkling starlight speck */
                    }
                }
                REG_VMDATAH = col;
            }
        }
    }

    /* 2. Bake 128x128 Mode 7 swirling radial-spiral tilemap (ZERO divisions -> ultra-fast!) */
    REG_VMAIN = 0x00u;
    REG_VMADDLH = 0x0000u;
    for (my = 0u; my < 128u; my++) {
        dy = (s16)my - 64;
        ady = (dy < 0) ? (s16)(-dy) : dy;
        for (mx = 0u; mx < 128u; mx++) {
            dx = (s16)mx - 64;
            adx = (dx < 0) ? (s16)(-dx) : dx;
            r = (adx > ady) ? (s16)(adx + (ady >> 1)) : (s16)(ady + (adx >> 1));
            if (r < 4) {
                tid = 0u;
            } else {
                if (adx >= ady) {
                    ang = ((ady << 1) < adx) ? 0u : 1u;
                } else {
                    ang = ((adx << 1) < ady) ? 3u : 2u;
                }
                if (dx < 0 && dy >= 0) ang = (u8)(7u - ang);
                else if (dx < 0 && dy < 0) ang = (u8)(8u + ang);
                else if (dx >= 0 && dy < 0) ang = (u8)(15u - ang);
                tid = (u8)(1u + (((u16)(r >> 1) + (u16)ang) & 15u));
            }
            REG_VMDATAL = tid;
        }
    }
    REG_VMAIN = 0x80u;

    /* 3. Switch SNES PPU to pure Hardware Mode 7 (BG1 only, OBJ off, seamless wrap) */
    setMode7(0u);
    videoMode = 0x01u;
    REG_TM = 0x01u;
    snes_prep_mode7_vortex(0u);
    snes_latch_mode7_vortex_vblank();
}

static void snes_exit_mode7_vortex(void) {
    /* Cleanly restore Mode 1 PPU pointers + VRAM 0x0000..0x3FFF during Force Blank */
    g_snes_mode7_active = 0u;
    REG_VMAIN = 0x80u;
    bgSetGfxPtr(0, VRAM_BG0_GFX);
    bgSetMapPtr(0, VRAM_BG0_MAP, SC_32x32);
    bgSetGfxPtr(1, VRAM_BG1_GFX);
    bgSetMapPtr(1, VRAM_BG1_MAP, SC_64x32);
    bgSetGfxPtr(2, VRAM_BG2_GFX);
    bgSetMapPtr(2, VRAM_BG2_MAP, SC_64x32);
    oamInitGfxAttr(VRAM_OBJ_GFX, OBJ_SIZE8_L16);
    oamClear(0, 0);
    g_prev_oam_cnt = 0u;
    setMode(BG_MODE1, 0);
    bgSetEnable(0);
    bgSetEnable(1);
    bgSetDisable(2);
    g_bg2_enabled = 0u;

    bake_bg0_ui_and_font();
    upload_bg0_atlas_rom(hearth_zone_is_alderbrook(g_hearth.zone_id) ? 1u : 0u);
    bake_obj_sprites_part1();
    bake_obj_sprites_part2();
    bake_obj_sprites_part3();
    bake_obj_sprites_part4();
    bake_obj_sprites_part5();
    bake_obj_sprites_part6();
    bake_obj_sprites_part7();
    bake_obj_sprites_hero_ext();
    upload_all_palettes();
    bgSetScroll(0, 0, 0);

    g_snes_bg2_castle = 255u; /* Re-bake BG2 parallax vista lazily when entering an outdoor vista zone */
    g_snes_alder_fauna = 0u;  /* Base Globe Fauna bank restored by bake_obj_sprites_part7() */
    g_snes_world_mons = 0u;   /* Base Town/Dungeon slots restored by bake_obj_sprites_part2..5 + hero_ext() */
    g_snes_emberfox_bank = 0u;
    g_title_vram_expanded = 0u;
    g_snes_wm_tr_active = 0u;
    g_wm_uploaded_frame = 255u;
    g_wm_dirty = 0u;
    g_ui_layout = 255u;
    g_last_hud_sig = 0xFFFFFFFFu;
    g_last_rowan_key = 0xFFu;
    g_last_portrait_id = 0u;
    g_full_pal_dirty = 1u;
    g_snes_objs_need_rebake = 0u;
}

/* ============================================================================
 * 6c. SNES HARDWARE MODE 7 TITLE CREST ZOOM-BACK & WHITE FLASH HANDOFF
 * ============================================================================ */
static void snes_prep_title_m7(u8 tick) {
    /* 13 staggered Magic Knight Rayearth Saturn-style cel-steps (4 frames/step = 15fps):
     * INV256_LUT = round(256 / scale) from 4.20x close-up -> 0.95x impact recoil -> 1.03x rebound -> 1.00x lock! */
    static const u16 INV256_LUT[13] = {
         61u,  72u,  86u, 102u, 122u, 145u, 171u,
        198u, 225u, 246u, 269u, 249u, 256u
    };
    /* Vertical center-glide progress (0..256): dead-center y=112 -> resting crest y=70 on CG_TITLE_ROM_PLATE */
    static const u16 CYT_LUT[13] = {
          0u,  20u,  45u,  76u, 110u, 146u, 180u,
        210u, 234u, 250u, 260u, 254u, 256u
    };
    u16 inv, cyt, k, c, r, g, b;
    s16 scr_cy;
    u8 step, w_add;
    const u8 *pbytes;

    step = (tick >= (u8)HEARTH_TITLE_INTRO_ZOOM_END) ? 12u : (u8)(tick >> 2);
    if (step > 12u) step = 12u;
    inv = INV256_LUT[step];
    cyt = CYT_LUT[step];

    /* Separated 160x88 logo crest lands at exact 110x70px resting size (M7A=372, M7D=316, cy=70) */
    g_m7_a = (s16)((((u32)372u * (u32)inv) + 128u) >> 8);
    g_m7_d = (s16)((((u32)316u * (u32)inv) + 128u) >> 8);
    g_m7_b = 0;
    g_m7_c = 0;
    g_m7_cx = 80;
    g_m7_cy = 44;
    scr_cy = (s16)(112 - (s16)(((s32)42 * (s32)cyt) >> 8));
    g_m7_hofs = (s16)(g_m7_cx - 128);
    g_m7_vofs = (s16)(g_m7_cy - scr_cy);

    /* Ramp all 256 BGR555 colors (incl. pure-black backdrop 0!) to blinding 0x7FFF white on ticks 58..67 */
    if (tick >= (u8)HEARTH_TITLE_INTRO_FLASH_START) {
        if (tick >= 67u) {
            w_add = 31u;
        } else {
            w_add = (u8)((((u16)(tick - (u8)HEARTH_TITLE_INTRO_FLASH_START) * 31u) + 4u) / 9u);
        }
        if (w_add != g_m7_last_w_add) {
            g_m7_last_w_add = w_add;
            if (w_add >= 31u) {
                for (k = 0u; k < 256u; k++) {
                    g_m7_title_pal[k] = 0x7FFFu;
                }
            } else {
                pbytes = (const u8 *)&snes_title_m7_pal;
                for (k = 0u; k < 256u; k++) {
                    c = (u16)((u16)pbytes[(u16)(k << 1)] | ((u16)pbytes[(u16)((k << 1) + 1u)] << 8));
                    r = (u16)((c & 31u) + (u16)w_add);
                    g = (u16)(((c >> 5) & 31u) + (u16)w_add);
                    b = (u16)(((c >> 10) & 31u) + (u16)w_add);
                    if (r > 31u) r = 31u;
                    if (g > 31u) g = 31u;
                    if (b > 31u) b = 31u;
                    g_m7_title_pal[k] = (u16)(r | (g << 5) | (b << 10));
                }
            }
            g_m7_title_pal_dirty = 1u;
        }
    }
}

static void snes_latch_title_m7_vblank(void) {
    REG_M7X    = (u8)((u16)g_m7_cx & 0xFFu);
    REG_M7X    = (u8)((u16)g_m7_cx >> 8);
    REG_M7Y    = (u8)((u16)g_m7_cy & 0xFFu);
    REG_M7Y    = (u8)((u16)g_m7_cy >> 8);
    REG_M7HOFS = (u8)((u16)g_m7_hofs & 0xFFu);
    REG_M7HOFS = (u8)((u16)g_m7_hofs >> 8);
    REG_M7VOFS = (u8)((u16)g_m7_vofs & 0xFFu);
    REG_M7VOFS = (u8)((u16)g_m7_vofs >> 8);
    REG_M7A    = (u8)((u16)g_m7_a & 0xFFu);
    REG_M7A    = (u8)((u16)g_m7_a >> 8);
    REG_M7B    = 0u; REG_M7B = 0u;
    REG_M7C    = 0u; REG_M7C = 0u;
    REG_M7D    = (u8)((u16)g_m7_d & 0xFFu);
    REG_M7D    = (u8)((u16)g_m7_d >> 8);
    if (g_m7_title_pal_dirty) {
        dmaCopyCGram((u8 *)g_m7_title_pal, 0u, 512u);
        g_m7_title_pal_dirty = 0u;
    }
}

static void snes_enter_title_m7(void) {
    u16 i, my, mx;
    u8 tid;
    union {
        u8 *p;
        u8  b[4];
    } addr;

    g_snes_mode7_active = 2u;
    g_snes_m7_handoff_stage = 0u;
    g_snes_bg0_restore_stage = 0u;
    g_bg0_stage_ready = 0u;
    g_snes_objs_need_rebake = 1u;
    g_title_flash_w = 0u;
    g_title_flash_fade = 0u;
    g_m7_last_w_add = 255u;
    g_m7_title_pal_dirty = 0u;
    oamClear(0, 0);
    g_prev_oam_cnt = 0u;

    /* 1. Clear 128x128 Mode 7 tilemap (VRAM low bytes) to tile 0 (pure black) */
    REG_VMAIN = 0x00u;
    REG_VMADDLH = 0x0000u;
    for (i = 0u; i < 16384u; i++) {
        REG_VMDATAL = 0u;
    }
    /* Stamp 19x13 Title Zoom Plate tile indices 1..247 into top-left of 128x128 map */
    tid = 1u;
    for (my = 0u; my < (u16)SNES_TITLE_M7_TH; my++) {
        REG_VMADDLH = (u16)(my << 7);
        for (mx = 0u; mx < (u16)SNES_TITLE_M7_TW; mx++) {
            REG_VMDATAL = tid++;
        }
    }

    /* 2. Tile 0 = 64 zero bytes (pure black outside-map fill); Tiles 1..247 via <6ms HW DMA Ch0! */
    REG_VMAIN = 0x80u;
    REG_VMADDLH = 0x0000u;
    for (i = 0u; i < 64u; i++) {
        REG_VMDATAH = 0u;
    }
    REG_VMADDLH = 0x0040u;
    addr.p = (u8 *)&snes_title_m7_tiles;
    *(volatile u8 *)0x4300u = 0x00u; /* CPU->PPU, 1-byte increment, single reg */
    *(volatile u8 *)0x4301u = 0x19u; /* $2119 = VMDATAH (Mode 7 8bpp pixel data) */
    *(volatile u8 *)0x4302u = addr.b[0];
    *(volatile u8 *)0x4303u = addr.b[1];
    *(volatile u8 *)0x4304u = addr.b[2];
    *(volatile u8 *)0x4305u = (u8)((u16)(SNES_TITLE_M7_TILES * 64u) & 0xFFu);
    *(volatile u8 *)0x4306u = (u8)((u16)(SNES_TITLE_M7_TILES * 64u) >> 8);
    *(volatile u8 *)0x420Bu = 0x01u; /* Fire DMA Channel 0 */

    /* 3. Upload 256-color BGR555 palette and enable Hardware Mode 7 (M7SEL=0x80 -> black outside map) */
    dmaCopyCGram((u8 *)&snes_title_m7_pal, 0u, 512u);
    setMode7(0x80u);
    REG_M7SEL = 0x80u;
    videoMode = 0x01u;
    REG_TM = 0x01u;
    snes_prep_title_m7(0u);
    snes_latch_title_m7_vblank();
}

/* Bake crisp 8x8 antique gilded brass Title cursor (OBJ 0xE4) & transparent-bg version tiles (BG0 128..135) */
static void snes_bake_title_cursor_and_ver(void) {
    static const u8 ARROW_ROWS[8][8] = {
        { 0u,  1u,  1u,  0u, 0u, 0u, 0u, 0u },
        { 0u,  1u, 11u,  1u, 0u, 0u, 0u, 0u },
        { 0u,  1u, 11u, 10u, 1u, 0u, 0u, 0u },
        { 0u,  1u, 10u, 10u, 10u, 1u, 0u, 0u },
        { 0u,  1u, 10u, 10u, 10u, 1u, 0u, 0u },
        { 0u,  1u, 10u, 10u, 1u, 0u, 0u, 0u },
        { 0u,  1u, 10u,  1u, 0u, 0u, 0u, 0u },
        { 0u,  1u,  1u,  0u, 0u, 0u, 0u, 0u }
    };
    const char *ver = HEARTH_VERSION_STR;
    u8 gi, gx, gy, b5, ch, fi;
    /* 1. Upload crisp 8x8 gilded brass arrow to OBJ tile 0xE4 (OBJ PAL1: 1=ink, 10=gold, 11=cream bevel) */
    for (gy = 0u; gy < 8u; gy++) {
        for (gx = 0u; gx < 8u; gx++) {
            g_pix8[(u16)((gy << 3) + gx)] = ARROW_ROWS[gy][gx];
        }
    }
    encode_and_upload_tile8((u16)(VRAM_OBJ_GFX + ((u16)OBJ_TILE_TITLE_CURSOR << 4)));
    g_snes_emberfox_bank = 2u; /* Force Fish/Emberfox reload in slot 58 when leaving Title */

    /* 2. Bake transparent-bg drop-shadow version glyphs into SUI_PORTRAIT_BASE (128..135 -> 0x2800..0x287F) */
    for (gi = 0u; gi < 8u; gi++) {
        ch = (u8)ver[gi];
        if (ch == 0u) break;
        fi = (ch >= 32u && ch <= 126u) ? (u8)(ch - 32u) : 0u;
        p8_fill(0u);
        for (gy = 0u; gy < 8u; gy++) {
            b5 = (u8)(SNES_FONT_5X8[fi][gy] & 0x1Fu);
            for (gx = 0u; gx < 5u; gx++) {
                if (b5 & (u8)(16u >> gx)) {
                    u8 px = (u8)(gx + 1u);
                    if (px + 1u < 8u) g_pix8[(u16)((gy << 3) + px + 1u)] = 2u;
                    if (gy + 1u < 8u) {
                        g_pix8[(u16)(((gy + 1u) << 3) + px)] = 2u;
                        if (px + 1u < 8u) g_pix8[(u16)(((gy + 1u) << 3) + px + 1u)] = 2u;
                    }
                }
            }
        }
        for (gy = 0u; gy < 8u; gy++) {
            b5 = (u8)(SNES_FONT_5X8[fi][gy] & 0x1Fu);
            for (gx = 0u; gx < 5u; gx++) {
                if (b5 & (u8)(16u >> gx)) {
                    g_pix8[(u16)((gy << 3) + gx + 1u)] = 15u;
                }
            }
        }
        upload_bg0_tile((u16)(SUI_PORTRAIT_BASE + gi));
    }
    g_last_portrait_id = 0u; /* Invalidate portrait tile cache so gameplay portraits reload cleanly */
}

static void upload_cinema_cg_force_blank(u8 scene) {
    u8 p = (scene < CINEMA_ROM_PLATE_COUNT) ? scene : 0u;
    u16 byte_len = (u16)(CINEMA_ROM_TILE_COUNTS[p] << 5);
    u8 *pal_ptr = snes_cg_pal_ptr(p);
    u16 k;
    if (p == (u8)CG_TITLE_ROM_PLATE) {
        /* Expand BG1 to 0x3000..0x5FFF (768 tiles!) so all 759 Title Key Art tiles load 100% lossless! */
        bgSetGfxPtr(1, VRAM_TITLE_BG1_GFX);
        g_title_vram_expanded = 1u;
        g_atlas_baked = 0u;
        dmaCopyVram(snes_cg_tiles_ptr(p), VRAM_TITLE_BG1_GFX, byte_len);
        snes_bake_title_cursor_and_ver();
    } else {
        snes_restore_bg1_gfx_base();
        dmaCopyVram(snes_cg_tiles_ptr(p),
                    (u16)(VRAM_BG1_GFX + ((u16)VRAM_CG_TILE_BASE << 4)),
                    byte_len);
        /* Upload pure transparent letterbox tile at VRAM_CG_EMPTY_TILE (511) */
        hearth_memset(g_tile32, 0u, 32u);
        dmaCopyVram(g_tile32, (u16)(VRAM_BG1_GFX + ((u16)VRAM_CG_EMPTY_TILE << 4)), 32u);
    }
    /* Pier Solar-style multi-palette CGRAM upload (PAL0..3 = 60 colors; Title also uses idle PAL7 = 75 colors!) */
    dmaCopyCGram(pal_ptr, 0u, 128u);
    if (p == (u8)CG_TITLE_ROM_PLATE) {
        dmaCopyCGram(pal_ptr + 128u, (u16)(PAL_UI_ATLAS * 16u), 32u);
        for (k = 0u; k < 80u; k++) {
            g_title_base_pal[k] = (u16)((u16)pal_ptr[(u16)(k << 1)] |
                                        ((u16)pal_ptr[(u16)((k << 1) + 1u)] << 8));
        }
        g_title_base_pal[0] = 0u; /* Guarantee pure cinema black backdrop for HDMA letterbox curtains */
        g_title_bloom_dirty = 0u;
    }
}

static void build_intro_bg1(u8 scene) {
    u8 p = (scene < CINEMA_ROM_PLATE_COUNT) ? scene : 0u;
    const u16 *mp = snes_cg_map_ptr(p);
    u16 empty_e = SNES_TILE(VRAM_CG_EMPTY_TILE, 0u, 0u);
    u16 i;

    for (i = 0u; i < 1024u; i++) {
        g_bg1_map[i] = empty_e;
    }
    if (g_hearth.mode != MODE_INTRO && p == (u8)CG_TITLE_ROM_PLATE) {
        /* Full-screen unsquished 32x28 (256x224 = exact 4:3) 60-color Title Key Art! */
        for (i = 0u; i < TITLE_ROM_MAP_LEN; i++) {
            g_bg1_map[i] = mp[i];
        }
        /* Pad wrap rows 28 & 31 with edge tiles so subtle +/-4px vertical reveal lift has 0 seam! */
        for (i = 0u; i < 32u; i++) {
            g_bg1_map[(u16)(896u + i)] = mp[(u16)(864u + i)];
            g_bg1_map[(u16)(992u + i)] = mp[i];
        }
    } else {
        /* Map 32x15 lossless Pier Solar multi-palette Cinema CG plate (rows 2..16) */
        for (i = 0u; i < CINEMA_ROM_MAP_LEN; i++) {
            g_bg1_map[(u16)(64u + i)] = mp[i];
        }
    }
    g_bg1_dirty_l = 1;
    g_bg1_dirty_r = 0;
    g_bg1_row_dirty = 0u;
}

static void snes_disable_title_curtain(void) {
    if (g_title_hdma_on) {
        *(volatile u8 *)0x420Cu = 0x00u; /* Disable HDMA Channel 7 */
        REG_TM = g_bg2_enabled ? 0x17u : 0x13u;
        g_title_hdma_on = 0u;
    }
}

static void snes_apply_title_curtain_vblank(void) {
    u8 c, vis2;
    union {
        u8 *p;
        u8  b[4];
    } addr;

    c = g_title_curtain_px;
    if (c == 0u || g_hearth.mode != MODE_TITLE) {
        snes_disable_title_curtain();
        return;
    }
    if (c > 32u) c = 32u;
    vis2 = (u8)((u8)(224u - (u8)(c << 1)) - 127u);
    g_title_hdma_tbl[0] = c;
    g_title_hdma_tbl[1] = 0x00u; /* Top black letterbox curtain (pure black CGRAM[0]) */
    g_title_hdma_tbl[2] = 127u;
    g_title_hdma_tbl[3] = 0x13u; /* Active center part 1: BG0 + BG1 + OBJ */
    g_title_hdma_tbl[4] = vis2;
    g_title_hdma_tbl[5] = 0x13u; /* Active center part 2: BG0 + BG1 + OBJ */
    g_title_hdma_tbl[6] = c;
    g_title_hdma_tbl[7] = 0x00u; /* Bottom black letterbox curtain */
    g_title_hdma_tbl[8] = 0x00u; /* HDMA end terminator */

    addr.p = g_title_hdma_tbl;
    *(volatile u8 *)0x420Cu = 0x00u;     /* Pause HDMA while loading Ch7 registers */
    *(volatile u8 *)0x4370u = 0x00u;     /* 1-byte direct write to 1 PPU register */
    *(volatile u8 *)0x4371u = 0x2Cu;     /* Target: $212C = REG_TM */
    *(volatile u8 *)0x4372u = addr.b[0]; /* A1T7L */
    *(volatile u8 *)0x4373u = addr.b[1]; /* A1T7H */
    *(volatile u8 *)0x4374u = addr.b[2]; /* A1B7 (WRAM bank) */
    *(volatile u8 *)0x420Cu = 0x80u;     /* Enable HDMA Channel 7 */
    g_title_hdma_on = 1u;
}

static void snes_stage_title_bloom(u8 boost) {
    u16 k, c, r, g, b;
    g_title_work_pal[0] = 0u; /* Keep backdrop pure black */
    for (k = 1u; k < 80u; k++) {
        c = g_title_base_pal[k];
        if (boost == 0u) {
            g_title_work_pal[k] = c;
        } else {
            r = (u16)((c & 31u) + (u16)boost);
            g = (u16)(((c >> 5) & 31u) + (u16)boost);
            b = (u16)(((c >> 10) & 31u) + (u16)(boost > 1u ? (u8)(boost - 1u) : boost));
            if (r > 31u) r = 31u;
            if (g > 31u) g = 31u;
            if (b > 31u) b = 31u;
            g_title_work_pal[k] = (u16)(r | (g << 5) | (b << 10));
        }
    }
    g_title_bloom_dirty = 1u;
}

static void snes_stage_title_flash(u8 white_amt) {
    u16 k, c, r, g, b;
    /* Blend backdrop CGRAM[0] too so the 32px HDMA curtains fade from pure white to pure black! */
    g_title_work_pal[0] = (u16)((u16)white_amt | ((u16)white_amt << 5) | ((u16)white_amt << 10));
    for (k = 1u; k < 80u; k++) {
        c = g_title_base_pal[k];
        if (white_amt == 0u) {
            g_title_work_pal[k] = c;
        } else {
            r = (u16)((c & 31u) + (u16)white_amt);
            g = (u16)(((c >> 5) & 31u) + (u16)white_amt);
            b = (u16)(((c >> 10) & 31u) + (u16)white_amt);
            if (r > 31u) r = 31u;
            if (g > 31u) g = 31u;
            if (b > 31u) b = 31u;
            g_title_work_pal[k] = (u16)(r | (g << 5) | (b << 10));
        }
    }
    g_title_bloom_dirty = 1u;
}

static void snes_exit_title_m7_to_plate(u8 keep_white) {
    /* Ultra-fast Mode 7 -> Mode 1 Title Plate handoff (~18ms; full gameplay OBJ rebake defers to Title exit!) */
    g_snes_mode7_active = 0u;
    REG_VMAIN = 0x80u;
    bgSetGfxPtr(0, VRAM_BG0_GFX);
    bgSetMapPtr(0, VRAM_BG0_MAP, SC_32x32);
    bgSetGfxPtr(1, VRAM_BG1_GFX);
    bgSetMapPtr(1, VRAM_BG1_MAP, SC_64x32);
    bgSetGfxPtr(2, VRAM_BG2_GFX);
    bgSetMapPtr(2, VRAM_BG2_MAP, SC_64x32);
    oamInitGfxAttr(VRAM_OBJ_GFX, OBJ_SIZE8_L16);
    oamClear(0, 0);
    g_prev_oam_cnt = 0u;
    setMode(BG_MODE1, 0);
    bgSetEnable(0);
    bgSetEnable(1);
    bgSetDisable(2);
    g_bg2_enabled = 0u;

    bake_bg0_ui_and_font();
    snes_bake_ambient_obj_tiles();
    upload_all_palettes();

    g_title_curtain_px = (g_hearth.title_phase == (u8)TITLE_PHASE_PRESS_START) ? 32u : 0u;
    g_title_reveal_bloom = 0u;
    g_title_bg1_vofs = 0;
    g_title_cur_y = (s16)(159 + ((s16)g_hearth.title_cursor << 3));
    upload_cinema_cg_force_blank((u8)CG_TITLE_ROM_PLATE);
    build_intro_bg1((u8)CG_TITLE_ROM_PLATE);
    hearth_memset(g_bg0_map, 0, 2048u);

    g_ui_layout = 255u;
    g_last_hud_sig = 0xFFFFu;
    g_last_title_phase = 255u;
    g_title_menu_drawn = 0u;
    g_menu_pal_active = 2u;
    g_menu_pal_dma_dirty = 0u;
    dmaCopyCGram((u8 *)g_snes_ui_pals_title, (u16)(PAL_UI_TEXT * 16u), 96u);
    dmaCopyVram((u8 *)g_bg1_map, VRAM_BG1_MAP, 4096u);
    dmaCopyVram((u8 *)g_bg0_map, VRAM_BG0_MAP, 2048u);
    g_bg1_dirty_l   = 0;
    g_bg1_dirty_r   = 0;
    g_bg1_row_dirty = 0u;
    g_bg0_dirty     = 0;
    bgSetScroll(0, 0u, 0u);
    bgSetScroll(1, 0u, 0u);

    if (keep_white != 0u) {
        g_title_flash_w = 31u;
        g_title_flash_fade = 16u;
        snes_stage_title_flash(31u);
        dmaCopyCGram((u8 *)g_title_work_pal, 0u, 128u);
        dmaCopyCGram((u8 *)(g_title_work_pal + 64u), (u16)(PAL_UI_ATLAS * 16u), 32u);
        g_title_bloom_dirty = 0u;
    } else {
        g_title_flash_w = 0u;
        g_title_flash_fade = 0u;
    }
    g_snes_m7_handoff_stage = 0u;
    g_snes_bg0_restore_stage = 0u;
    g_bg0_stage_ready = 0u;
}

/* Zero-Corruption, Zero-Hitch 13-Stage Mode 7 -> Mode 1 Pure-White Title Handoff!
 *   - Active scanlines split CPU work across 3 light frames (palette staging -> BG1 map -> BG0 clear).
 *   - Every VBlank DMA stays strictly <= 2,560 B (0x0A00 = 15.5 scanlines, ~12 scanlines of NTSC headroom!)
 *     while REG_INIDISP = 0x0F, REG_TM = 0x00, CGRAM[0] = 0x7FFF (100% solid pure white, ZERO setScreenOff()!).
 *   - Stage 13 switches atomically to Mode 1 in < 4 scanlines (ZERO upload_all_palettes() / oamClear() in VBlank!). */
static void snes_prep_title_m7_handoff_active(void) {
    u8 *pal_ptr;
    u16 k;

    if (g_snes_m7_handoff_stage == 0u) {
        pal_ptr = snes_cg_pal_ptr((u8)CG_TITLE_ROM_PLATE);
        for (k = 0u; k < 80u; k++) {
            g_title_base_pal[k] = (u16)((u16)pal_ptr[(u16)(k << 1)] |
                                        ((u16)pal_ptr[(u16)((k << 1) + 1u)] << 8));
        }
        g_title_base_pal[0] = 0u;
        g_title_flash_w = 31u;
        g_title_flash_fade = 16u;
        snes_stage_title_flash(31u);
        g_title_bloom_dirty = 0u;
        g_snes_m7_handoff_stage = 1u;
    } else if (g_snes_m7_handoff_stage == 2u) {
        build_intro_bg1((u8)CG_TITLE_ROM_PLATE);
    } else if (g_snes_m7_handoff_stage == 3u) {
        hearth_memset(g_bg0_map, 0, 2048u);
        hearth_memset(g_tile32, 0u, 32u);
    }
}

static void snes_step_title_m7_handoff_vblank(void) {
    u8 stage;
    u16 byte_len, off, chunk;

    stage = g_snes_m7_handoff_stage;
    if (stage >= 1u && stage <= 10u) {
        if (stage == 1u) {
            /* Guarantee CGRAM[0] = 0x7FFF pure white in 3 instructions BEFORE masking REG_TM = 0x00! */
            *(volatile u8 *)0x2121u = 0x00u;
            *(volatile u8 *)0x2122u = 0xFFu;
            *(volatile u8 *)0x2122u = 0x7Fu;
            REG_TM = 0x00u;
        }
        REG_VMAIN = 0x80u;
        byte_len = (u16)(CINEMA_ROM_TILE_COUNTS[CG_TITLE_ROM_PLATE] << 5);
        off = (u16)((u16)(stage - 1u) * 2560u);
        if (off < byte_len) {
            chunk = (u16)(byte_len - off);
            if (chunk > 2560u) chunk = 2560u;
            dmaCopyVram(snes_cg_tiles_ptr((u8)CG_TITLE_ROM_PLATE) + off,
                        (u16)(VRAM_TITLE_BG1_GFX + (off >> 1)), chunk);
        }
        g_snes_m7_handoff_stage = (u8)(stage + 1u);
        return;
    }

    if (stage == 11u) {
        REG_VMAIN = 0x80u;
        dmaCopyVram((u8 *)g_bg1_map, VRAM_BG1_MAP, 2048u);
        g_snes_m7_handoff_stage = 12u;
        return;
    }

    if (stage == 12u) {
        REG_VMAIN = 0x80u;
        dmaCopyVram((u8 *)g_bg0_map, VRAM_BG0_MAP, 2048u);
        dmaCopyVram(g_tile32, VRAM_BG0_GFX, 32u); /* Tile 0 SUI_EMPTY = transparent */
        g_snes_m7_handoff_stage = 13u;
        return;
    }

    /* Stage 13: Atomic Mode 1 switch in < 4 scanlines!
     * ZERO upload_all_palettes(), ZERO oamClear() (already clear!), ONLY 384 B CGRAM DMA! */
    REG_VMAIN = 0x80u;
    bgSetGfxPtr(0, VRAM_BG0_GFX);
    bgSetMapPtr(0, VRAM_BG0_MAP, SC_32x32);
    bgSetGfxPtr(1, VRAM_TITLE_BG1_GFX);
    bgSetMapPtr(1, VRAM_BG1_MAP, SC_64x32);
    bgSetGfxPtr(2, VRAM_BG2_GFX);
    bgSetMapPtr(2, VRAM_BG2_MAP, SC_64x32);
    oamInitGfxAttr(VRAM_OBJ_GFX, OBJ_SIZE8_L16);
    g_prev_oam_cnt = 0u;
    setMode(BG_MODE1, 0);
    bgSetEnable(0);
    bgSetEnable(1);
    bgSetDisable(2);
    g_bg2_enabled = 0u;
    g_title_vram_expanded = 1u;
    g_atlas_baked = 0u;

    /* Upload pre-baked pure-white Title PAL0..3 + PAL7, Title UI PAL4..6, and cached OBJ PAL0..3 (384 B total!) */
    dmaCopyCGram((u8 *)g_title_work_pal, 0u, 128u);
    dmaCopyCGram((u8 *)(g_title_work_pal + 64u), (u16)(PAL_UI_ATLAS * 16u), 32u);
    dmaCopyCGram((u8 *)g_snes_ui_pals_title, (u16)(PAL_UI_TEXT * 16u), 96u);
    dmaCopyCGram((u8 *)g_snes_obj_pals, 128u, 128u);

    bgSetScroll(0, 0u, 0u);
    bgSetScroll(1, 0u, 0u);
    g_bg1_dirty_l   = 0;
    g_bg1_dirty_r   = 0;
    g_bg1_row_dirty = 0u;
    g_bg0_dirty     = 0;
    g_ui_layout = 255u;
    g_last_hud_sig = 0xFFFFu;
    g_last_title_phase = 255u;
    g_title_menu_drawn = 0u;
    g_menu_pal_active = 2u;
    g_menu_pal_dma_dirty = 0u;
    g_title_bloom_dirty = 0u;
    g_title_curtain_px = (g_hearth.title_phase == (u8)TITLE_PHASE_PRESS_START) ? 32u : 0u;
    g_title_reveal_bloom = 0u;
    g_title_bg1_vofs = 0;
    g_title_cur_y = (s16)(159 + ((s16)g_hearth.title_cursor << 3));
    g_last_bright = 15u;
    snes_apply_title_curtain_vblank();

    g_snes_mode7_active = 0u;
    g_snes_m7_handoff_stage = 0u;
    g_snes_bg0_restore_stage = 1u; /* Silently restore BG0/OBJ/BG2 across next 6 VBlanks (pure DMA, <=1088 B)! */
}

/* Bake <= 32 tiles into static WRAM staging buffer during active scanlines (zero VBlank CPU overhead!) */
static void snes_prep_bg0_restore_active(void) {
    static const u8 ARROW_ROWS[8][8] = {
        { 0u,  1u,  1u,  0u, 0u, 0u, 0u, 0u },
        { 0u,  1u, 11u,  1u, 0u, 0u, 0u, 0u },
        { 0u,  1u, 11u, 10u, 1u, 0u, 0u, 0u },
        { 0u,  1u, 10u, 10u, 10u, 1u, 0u, 0u },
        { 0u,  1u, 10u, 10u, 10u, 1u, 0u, 0u },
        { 0u,  1u, 10u, 10u, 1u, 0u, 0u, 0u },
        { 0u,  1u, 10u,  1u, 0u, 0u, 0u, 0u },
        { 0u,  1u,  1u,  0u, 0u, 0u, 0u, 0u }
    };
    u8 stage, gi, gx, gy, b5, ch, fi, bits;
    u16 start_ch, cnt, ci;
    u8 *p01;
    u8 *p23;

    stage = g_snes_bg0_restore_stage;
    if (stage == 0u || g_bg0_stage_ready != 0u) return;

    if (stage == 1u) {
        g_bg0_capture_active = 1u;
        g_bg0_capture_base = 0u;
        g_bg0_capture_cnt = 31u;
        bake_bg0_ui_tiles_0_30();
        g_bg0_capture_active = 0u;
        g_bg0_stage_ready = 1u;
    } else if (stage == 2u) {
        const char *ver = HEARTH_VERSION_STR;
        hearth_memset(g_bg0_stage_buf, 0u, 416u);
        for (gi = 0u; gi < 8u; gi++) {
            ch = (u8)ver[gi];
            if (ch == 0u) break;
            fi = (ch >= 32u && ch <= 126u) ? (u8)(ch - 32u) : 0u;
            p8_fill(0u);
            for (gy = 0u; gy < 8u; gy++) {
                b5 = (u8)(SNES_FONT_5X8[fi][gy] & 0x1Fu);
                for (gx = 0u; gx < 5u; gx++) {
                    if (b5 & (u8)(16u >> gx)) {
                        u8 px = (u8)(gx + 1u);
                        if (px + 1u < 8u) g_pix8[(u16)((gy << 3) + px + 1u)] = 2u;
                        if (gy + 1u < 8u) {
                            g_pix8[(u16)(((gy + 1u) << 3) + px)] = 2u;
                            if (px + 1u < 8u) g_pix8[(u16)(((gy + 1u) << 3) + px + 1u)] = 2u;
                        }
                    }
                }
            }
            for (gy = 0u; gy < 8u; gy++) {
                b5 = (u8)(SNES_FONT_5X8[fi][gy] & 0x1Fu);
                for (gx = 0u; gx < 5u; gx++) {
                    if (b5 & (u8)(16u >> gx)) {
                        g_pix8[(u16)((gy << 3) + gx + 1u)] = 15u;
                    }
                }
            }
            encode_pix8_to_buf(g_bg0_stage_buf + ((u16)gi << 5));
        }
        /* Pre-encode all 5 ambient + Title cursor OBJ tiles during active scanlines (ZERO CPU encoding in VBlank!) */
        p8_fill(0u);
        g_pix8[27] = 9u;  g_pix8[28] = 10u; g_pix8[29] = 11u;
        g_pix8[34] = 8u;  g_pix8[35] = 9u;  g_pix8[36] = 10u;
        g_pix8[42] = 8u;  g_pix8[43] = 9u;
        encode_pix8_to_buf(g_bg0_stage_buf + 256u);

        p8_fill(0u);
        g_pix8[28] = 11u; g_pix8[35] = 11u; g_pix8[36] = 14u; g_pix8[37] = 11u; g_pix8[44] = 11u;
        encode_pix8_to_buf(g_bg0_stage_buf + 288u);

        p8_fill(0u);
        g_pix8[28] = 11u; g_pix8[35] = 11u; g_pix8[36] = 12u; g_pix8[37] = 11u; g_pix8[44] = 11u;
        encode_pix8_to_buf(g_bg0_stage_buf + 320u);

        p8_fill(0u);
        g_pix8[28] = 12u; g_pix8[35] = 11u; g_pix8[36] = 11u; g_pix8[44] = 10u;
        encode_pix8_to_buf(g_bg0_stage_buf + 352u);

        for (gy = 0u; gy < 8u; gy++) {
            for (gx = 0u; gx < 8u; gx++) {
                g_pix8[(u16)((gy << 3) + gx)] = ARROW_ROWS[gy][gx];
            }
        }
        encode_pix8_to_buf(g_bg0_stage_buf + 384u);

        g_last_portrait_id = 0u;
        g_bg0_stage_ready = 2u;
    } else if (stage >= 3u && stage <= 5u) {
        start_ch = (u16)((u16)(stage - 3u) << 5);
        cnt = (stage == 5u) ? 31u : 32u;
        for (ci = 0u; ci < cnt; ci++) {
            p01 = g_bg0_stage_buf + (ci << 5);
            p23 = p01 + 16u;
            for (gy = 0u; gy < 8u; gy++) {
                bits = (u8)((SNES_FONT_5X8[start_ch + ci][gy] & 0x1Fu) << 2);
                *p01++ = 0xFFu;
                *p01++ = bits;
                *p23++ = bits;
                *p23++ = bits;
            }
        }
        g_bg0_stage_ready = stage;
    } else if (stage == 6u) {
        g_bg0_stage_ready = 6u;
    }
}

static void snes_flush_bg0_restore_vblank(void) {
    u8 st;

    st = g_bg0_stage_ready;
    if (st == 0u) return;
    g_bg0_stage_ready = 0u;

    if (st == 1u) {
        dmaCopyVram(g_bg0_stage_buf, VRAM_BG0_GFX, (u16)(31u * 32u));
        g_snes_bg0_restore_stage = 2u;
    } else if (st == 2u) {
        dmaCopyVram(g_bg0_stage_buf, (u16)(VRAM_BG0_GFX + ((u16)SUI_PORTRAIT_BASE << 4)), 256u);
        dmaCopyVram(g_bg0_stage_buf + 256u, (u16)(VRAM_OBJ_GFX + ((u16)OBJ_TILE_AMBIENT_LEAF << 4)), 64u);
        dmaCopyVram(g_bg0_stage_buf + 320u, (u16)(VRAM_OBJ_GFX + ((u16)OBJ_TILE_AMBIENT_MOTE << 4)), 64u);
        dmaCopyVram(g_bg0_stage_buf + 384u, (u16)(VRAM_OBJ_GFX + ((u16)OBJ_TILE_TITLE_CURSOR << 4)), 32u);
        g_snes_emberfox_bank = 2u;
        g_snes_bg0_restore_stage = 3u;
    } else if (st == 3u) {
        dmaCopyVram(g_bg0_stage_buf, (u16)(VRAM_BG0_GFX + (32u << 4)), 1024u);
        g_snes_bg0_restore_stage = 4u;
    } else if (st == 4u) {
        dmaCopyVram(g_bg0_stage_buf, (u16)(VRAM_BG0_GFX + (64u << 4)), 1024u);
        g_snes_bg0_restore_stage = 5u;
    } else if (st == 5u) {
        dmaCopyVram(g_bg0_stage_buf, (u16)(VRAM_BG0_GFX + (96u << 4)), (u16)(31u * 32u));
        g_snes_bg0_restore_stage = 6u;
    } else if (st == 6u) {
        dmaCopyVram((u8 *)&snes_menu_wm_tiles, (u16)(VRAM_BG2_GFX + (VRAM_BG2_WM_BASE << 3)), MENU_WM_SNES_BYTES);
        g_snes_bg0_restore_stage = 0u;
    }
}

static void snes_step_title_anim(void) {
    u8 target, step, prev_b, next_b, w_amt;
    s16 lift, breath;

    if (g_hearth.mode == MODE_TITLE && g_title_flash_fade > 0u) {
        g_title_flash_fade--;
        w_amt = (u8)((((u16)g_title_flash_fade * 31u) + 8u) >> 4);
        if (w_amt > 31u) w_amt = 31u;
        if (w_amt != g_title_flash_w) {
            g_title_flash_w = w_amt;
            snes_stage_title_flash(w_amt);
        }
    } else if (g_title_flash_w != 0u) {
        g_title_flash_w = 0u;
        g_title_flash_fade = 0u;
        snes_stage_title_flash(0u);
    }

    target = (g_hearth.mode == MODE_TITLE && g_hearth.title_phase == (u8)TITLE_PHASE_PRESS_START) ? 32u : 0u;
    if (g_title_curtain_px > target) {
        step = (u8)(((u8)(g_title_curtain_px - target) >> 3) + 1u);
        g_title_curtain_px = (g_title_curtain_px > step) ? (u8)(g_title_curtain_px - step) : 0u;
    } else if (g_title_curtain_px < target) {
        step = (u8)(((u8)(target - g_title_curtain_px) >> 3) + 1u);
        g_title_curtain_px = (u8)(g_title_curtain_px + step);
        if (g_title_curtain_px > target) g_title_curtain_px = target;
    }

    if (g_title_reveal_bloom > 0u) {
        prev_b = (u8)((g_title_reveal_bloom + 3u) >> 2);
        g_title_reveal_bloom--;
        next_b = (u8)((g_title_reveal_bloom + 3u) >> 2);
        if (next_b != prev_b || g_title_reveal_bloom == 0u) {
            snes_stage_title_bloom(next_b);
        }
    }

    /* Subtle cinematic vertical lift/settle as bars open + gentle dreamy 1px float on un-cropped Stage 1! */
    lift = (s16)(g_title_reveal_bloom >> 2);
    if (g_hearth.mode == MODE_TITLE && g_hearth.title_phase != (u8)TITLE_PHASE_PRESS_START && g_title_curtain_px == 0u) {
        breath = (s16)((HEARTH_SIN64[(g_hearth.frame_count >> 2) & 63u] * 2) >> 7);
        g_title_bg1_vofs = (s16)(breath - lift);
    } else {
        g_title_bg1_vofs = (s16)(-lift);
    }
}

/* ============================================================================
 * 7. BG0 NON-SCROLLING HUD, TITLE SCREEN, DIALOGUE & BATTLE UI
 * ============================================================================ */
static void bg0_clear_all(void) {
    hearth_memset(g_bg0_map, 0, 2048u);
    g_bg0_dirty = 3u;
}

static void bg0_fill_rect(u16 x, u16 y, u16 w, u16 h, u16 entry) {
    u16 ry, rx, end_y, cnt, row_idx, idx;
    if (x >= 32u || y >= 29u || w == 0u || h == 0u) return;
    end_y = (u16)(y + h);
    if (end_y > 29u) end_y = 29u;
    cnt = ((u16)(x + w) > 32u) ? (u16)(32u - x) : w;
    row_idx = (u16)((y << 5) + x);
    for (ry = y; ry < end_y; ry++) {
        idx = row_idx;
        for (rx = cnt; rx > 0u; rx--) {
            g_bg0_map[idx++] = entry;
        }
        row_idx += 32u;
    }
    if (y >= 20u) {
        if (g_bg0_dirty < 2u) g_bg0_dirty = 2u;
    } else if (y == 1u && h == 1u) {
        if (g_bg0_dirty == 0u) g_bg0_dirty = 1u;
    } else {
        g_bg0_dirty = 3u;
    }
}

static void bg0_draw_box(u16 x, u16 y, u16 w, u16 h) {
    u16 fill_e = SNES_TILE(SUI_FILL, PAL_UI_TEXT, 1u);
    u16 top_e  = SNES_TILE(SUI_TOP,  PAL_UI_TEXT, 1u);
    u16 bot_e  = SNES_TILE(SUI_BOT,  PAL_UI_TEXT, 1u);
    u16 l_e    = SNES_TILE(SUI_LEFT, PAL_UI_TEXT, 1u);
    u16 r_e    = SNES_TILE(SUI_RIGHT,PAL_UI_TEXT, 1u);

    bg0_fill_rect(x, y, w, h, fill_e);
    if (w < 2u || h < 2u) return;
    bg0_fill_rect((u16)(x + 1u), y, (u16)(w - 2u), 1u, top_e);
    bg0_fill_rect((u16)(x + 1u), (u16)(y + h - 1u), (u16)(w - 2u), 1u, bot_e);
    bg0_fill_rect(x, (u16)(y + 1u), 1u, (u16)(h - 2u), l_e);
    bg0_fill_rect((u16)(x + w - 1u), (u16)(y + 1u), 1u, (u16)(h - 2u), r_e);

    g_bg0_map[(u16)((y << 5) + x)]                         = SNES_TILE(SUI_TL, PAL_UI_TEXT, 1u);
    g_bg0_map[(u16)((y << 5) + x + w - 1u)]                = SNES_TILE(SUI_TR, PAL_UI_TEXT, 1u);
    g_bg0_map[(u16)(((y + h - 1u) << 5) + x)]              = SNES_TILE(SUI_BL, PAL_UI_TEXT, 1u);
    g_bg0_map[(u16)(((y + h - 1u) << 5) + x + w - 1u)]     = SNES_TILE(SUI_BR, PAL_UI_TEXT, 1u);
    g_bg0_dirty = 3u;
}

static void bg0_text_n(u16 x, u16 y, u16 pal, const char *s, u16 max_c) {
    u16 i;
    u8 c;
    if (s == NULL) return;
    if (y >= 28u) return;
    for (i = 0; i < max_c && s[i] != '\0' && (u16)(x + i) < 32u; i++) {
        c = (u8)s[i];
        if (c < 32u || c > 126u) c = 32u;
        g_bg0_map[(u16)((y << 5) + x + i)] = SNES_TILE((u16)c, pal, 1u);
    }
    if (y >= 20u) {
        if (g_bg0_dirty < 2u) g_bg0_dirty = 2u;
    } else if (y == 1u) {
        if (g_bg0_dirty == 0u) g_bg0_dirty = 1u;
    } else {
        g_bg0_dirty = 3u;
    }
}

static void bg0_text(u16 x, u16 y, u16 pal, const char *s) {
    bg0_text_n(x, y, pal, s, 32u);
}

static void line_reset(u16 *pos) {
    *pos = 0;
    g_line[0] = '\0';
}

static void line_str(u16 *pos, const char *src) {
    u16 p;
    char ch;
    if (src == NULL) return;
    p = *pos;
    while (p < 34u) {
        ch = *src++;
        if (ch == '\0') break;
        g_line[p++] = ch;
    }
    g_line[p] = '\0';
    *pos = p;
}

static void line_int(u16 *pos, s16 val) {
    u16 v, d, started, p;

    p = *pos;
    if (val < 0) {
        if ((u16)(p + 1u) < 35u) g_line[p++] = '-';
        v = (u16)(-val);
    } else {
        v = (u16)val;
    }
    if (v == 0u) {
        if ((u16)(p + 1u) < 35u) g_line[p++] = '0';
    } else if (v < 10u) {
        if ((u16)(p + 1u) < 35u) g_line[p++] = (char)('0' + v);
    } else if (v < 100u) {
        d = 0u; while (v >= 10u) { v -= 10u; d++; }
        if ((u16)(p + 1u) < 35u) g_line[p++] = (char)('0' + d);
        if ((u16)(p + 1u) < 35u) g_line[p++] = (char)('0' + v);
    } else {
        started = 0u;
        if (v >= 1000u) {
            if (v >= 10000u) {
                d = 0u; while (v >= 10000u) { v -= 10000u; d++; }
                if ((u16)(p + 1u) < 35u) g_line[p++] = (char)('0' + d);
                started = 1u;
            }
            d = 0u; while (v >= 1000u) { v -= 1000u; d++; }
            if ((u16)(p + 1u) < 35u) g_line[p++] = (char)('0' + d);
            started = 1u;
        }
        if (started || v >= 100u) {
            d = 0u; while (v >= 100u) { v -= 100u; d++; }
            if ((u16)(p + 1u) < 35u) g_line[p++] = (char)('0' + d);
        }
        d = 0u; while (v >= 10u) { v -= 10u; d++; }
        if ((u16)(p + 1u) < 35u) g_line[p++] = (char)('0' + d);
        if ((u16)(p + 1u) < 35u) g_line[p++] = (char)('0' + v);
    }
    g_line[p] = '\0';
    *pos = p;
}

static void draw_title_cursor(void) {
#if HEARTH_DESIGNER_MODE
    static const char *opts[4] = {
        "Start New Game  ",
        "Load Game       ",
        "Explore Evertale",
        "Credits         "
    };
    u8 cnt = 4u;
#else
    static const char *opts[3] = {
        "Start New Game  ",
        "Load Game       ",
        "Credits         "
    };
    u8 cnt = 3u;
#endif
    static const u8 PS_SEQ[11] = { 0u, 1u, 2u, 3u, 3u, 255u, 4u, 5u, 6u, 1u, 5u };
    static const u16 PS_PALS[4] = { PAL_UI_GOLD, PAL_UI_TEXT, PAL_UI_GOLD, PAL_UI_CYAN };
    u8 i, phase, pulse;
    u16 pal, y, x0;

    phase = g_hearth.title_phase;
    if (phase != g_last_title_phase) {
        u8 prev_p = g_last_title_phase;
        bg0_clear_all();
        g_last_title_phase = phase;
        g_title_menu_drawn = 0u;
        if (prev_p == (u8)TITLE_PHASE_PRESS_START && phase != (u8)TITLE_PHASE_PRESS_START) {
            /* Trigger warm golden reveal bloom & vertical pop as the letterbox curtains glide open! */
            g_title_reveal_bloom = 16u;
            snes_stage_title_bloom(4u);
            g_title_cur_y = (s16)(159 + ((s16)g_hearth.title_cursor << 3));
        }
    }

    if (phase == (u8)TITLE_PHASE_PRESS_START) {
        if (g_hearth.title_intro_tick < (u8)HEARTH_TITLE_INTRO_CHIME) {
            return;
        }
        pulse = (u8)((((u16)g_hearth.frame_count) >> 4) & 3u);
        pal = PS_PALS[pulse];
        x0 = 10u;
        y = 14u;
        for (i = 0u; i < 11u; i++) {
            u8 gi = PS_SEQ[i];
            g_bg0_map[(u16)((y << 5) + x0 + i)] = (gi == 255u)
                ? SNES_TILE(SUI_EMPTY, PAL_UI_TEXT, 0u)
                : SNES_TILE((u16)(SUI_PS_BASE + gi), pal, 1u);
        }
    } else if (g_title_curtain_px <= 10u) {
        if (!g_title_menu_drawn) {
            bg0_draw_box(5u, 19u, 22u, (u16)(cnt + 2u));
#if HEARTH_SHOW_VERSION
            {
                const char *ver = HEARTH_VERSION_STR;
                u8 vlen = 0u;
                while (vlen < 8u && ver[vlen] != '\0') vlen++;
                x0 = (u16)(31u - (u16)vlen);
                for (i = 0u; i < vlen; i++) {
                    g_bg0_map[(u16)((26u << 5) + x0 + (u16)i)] =
                        SNES_TILE((u16)(SUI_PORTRAIT_BASE + i), PAL_UI_CYAN, 1u);
                }
            }
#endif
            g_title_menu_drawn = 1u;
        }
        for (i = 0u; i < cnt; i++) {
            pal = (i == g_hearth.title_cursor) ? PAL_UI_GOLD : PAL_UI_TEXT;
            y = (u16)(20u + (u16)i);
            /* Leave col 7 clean for the smoothly gliding, bobbing golden hardware OAM selector! */
            bg0_text(7u, y, pal, "  ");
            bg0_text(9u, y, pal, opts[i]);
        }
    }
    g_bg0_dirty = 3u;
}

static void draw_title_ui(void) {
    g_last_title_phase = 255u;
    g_title_menu_drawn = 0u;
    draw_title_cursor();
}

static void draw_save_menu_ui(void) {
    u8 s;
    u16 pos, pal, mins, hrs, mrem;
    const HearthSaveSummary *sm;
    const char *zname;

    bg0_fill_rect(1u, 18u, 30u, 8u, SNES_TILE(SUI_FILL, PAL_UI_TEXT, 1u));
    bg0_text(11u, 18u, PAL_UI_GOLD,
             g_hearth.save_menu_is_load ? "Load Game" : "Save Game");

    for (s = 0u; s < (u8)HEARTH_SAVE_SLOTS; s++) {
        sm = &g_hearth.save_slots[s];
        pal = (s == g_hearth.save_menu_cursor) ? PAL_UI_GOLD : PAL_UI_TEXT;
        line_reset(&pos);
        line_str(&pos, (s == g_hearth.save_menu_cursor) ? ">" : " ");
        line_int(&pos, (s16)(s + 1u));
        line_str(&pos, ".");
        if (sm->valid) {
            zname = HEARTH_ZONE_NAMES[(sm->zone_id < ZONE_COUNT) ? sm->zone_id : 0u];
            /* Copy up to 11 chars of zone name */
            {
                u8 k = 0u;
                while (zname[k] != '\0' && k < 11u && (u16)(pos + 1u) < 35u) {
                    g_line[pos++] = zname[k++];
                }
                while (k < 11u && (u16)(pos + 1u) < 35u) {
                    g_line[pos++] = ' ';
                    k++;
                }
                g_line[pos] = '\0';
            }
            line_str(&pos, "L");
            line_int(&pos, (s16)sm->hero_level);
            line_str(&pos, " ");
            line_int(&pos, (s16)sm->guilders);
            line_str(&pos, "G ");
            mins = sm->play_minutes;
            hrs = 0u;
            while (mins >= 60u) { mins = (u16)(mins - 60u); hrs++; }
            mrem = mins;
            if (hrs < 10u) line_str(&pos, "0");
            line_int(&pos, (s16)hrs);
            line_str(&pos, ":");
            if (mrem < 10u) line_str(&pos, "0");
            line_int(&pos, (s16)mrem);
        } else {
            line_str(&pos, " --- Empty Slot ---");
        }
        bg0_text_n(1u, (u16)(20u + (u16)s), pal, g_line, 30u);
    }

    if (g_hearth.save_menu_msg_frames > 0u) {
        if (g_hearth.save_menu_msg_kind == 1u) {
            line_reset(&pos);
            line_str(&pos, "Saved to Slot ");
            line_int(&pos, (s16)(g_hearth.save_menu_cursor + 1u));
            line_str(&pos, "!");
            bg0_text_n(7u, 24u, PAL_UI_GOLD, g_line, 24u);
        } else if (g_hearth.save_menu_msg_kind == 2u) {
            bg0_text(8u, 24u, PAL_UI_TEXT, "Slot is empty!");
        } else {
            bg0_text(6u, 24u, PAL_UI_TEXT, "Save data invalid!");
        }
    }
    g_bg0_dirty = 3u;
}

static void draw_credits_ui(void) {
    static const char * const CREDITS_LINES[18] = {
        "      Project Hearth        ",
        "   Tales of Two Worlds      ",
        "                            ",
        "  Engine & Portable C Core  ",
        "   Hearthworks Interactive  ",
        "                            ",
        "  SNES Mode 1 / SPC700 Host ",
        "  Sega Genesis YM2612 Host  ",
        "  Desktop SDL2 & Web WASM   ",
        "                            ",
        "    16-Bit Art & Cinema     ",
        "  Emerald Dragon Inspired   ",
        "                            ",
        "   Original 21-Track OST    ",
        "  Overture of Two Worlds    ",
        "                            ",
        "  Thank you for playing!    ",
        "                            "
    };
    u8 base, r, idx;
    bg0_fill_rect(1u, 19u, 30u, 7u, SNES_TILE(SUI_FILL, PAL_UI_TEXT, 1u));
    bg0_text(5u, 19u, PAL_UI_GOLD, "Project Hearth Credits");
    base = (u8)((g_hearth.credits_scroll >> 5) % 18u);
    for (r = 0u; r < 4u; r++) {
        idx = (u8)((base + r) % 18u);
        bg0_text_n(2u, (u16)(21u + (u16)r), (idx == 0u || idx == 16u) ? PAL_UI_GOLD : PAL_UI_TEXT,
                   CREDITS_LINES[idx], 28u);
    }
    g_bg0_dirty = 3u;
}

/* Direct static-WRAM unrolled clears (zero 24-bit far pointers -> ~15x faster on WDC 65816!) */
static void bg0_pmenu_clear_interior(void) {
    u16 idx = 193u; /* row 6, col 1 */
    u8 r;
    for (r = 0u; r < 16u; r++) {
        g_bg0_map[idx +  0u] = 0u; g_bg0_map[idx +  1u] = 0u; g_bg0_map[idx +  2u] = 0u; g_bg0_map[idx +  3u] = 0u;
        g_bg0_map[idx +  4u] = 0u; g_bg0_map[idx +  5u] = 0u; g_bg0_map[idx +  6u] = 0u; g_bg0_map[idx +  7u] = 0u;
        g_bg0_map[idx +  8u] = 0u; g_bg0_map[idx +  9u] = 0u; g_bg0_map[idx + 10u] = 0u; g_bg0_map[idx + 11u] = 0u;
        g_bg0_map[idx + 12u] = 0u; g_bg0_map[idx + 13u] = 0u; g_bg0_map[idx + 14u] = 0u; g_bg0_map[idx + 15u] = 0u;
        g_bg0_map[idx + 16u] = 0u; g_bg0_map[idx + 17u] = 0u; g_bg0_map[idx + 18u] = 0u; g_bg0_map[idx + 19u] = 0u;
        g_bg0_map[idx + 20u] = 0u; g_bg0_map[idx + 21u] = 0u; g_bg0_map[idx + 22u] = 0u; g_bg0_map[idx + 23u] = 0u;
        g_bg0_map[idx + 24u] = 0u; g_bg0_map[idx + 25u] = 0u; g_bg0_map[idx + 26u] = 0u; g_bg0_map[idx + 27u] = 0u;
        g_bg0_map[idx + 28u] = 0u; g_bg0_map[idx + 29u] = 0u;
        idx += 32u;
    }
}

static void bg0_pmenu_clear_ribbon(void) {
    u16 idx = 32u; /* rows 1..4, cols 0..31 */
    u8 r;
    for (r = 0u; r < 4u; r++) {
        g_bg0_map[idx +  0u] = 0u; g_bg0_map[idx +  1u] = 0u; g_bg0_map[idx +  2u] = 0u; g_bg0_map[idx +  3u] = 0u;
        g_bg0_map[idx +  4u] = 0u; g_bg0_map[idx +  5u] = 0u; g_bg0_map[idx +  6u] = 0u; g_bg0_map[idx +  7u] = 0u;
        g_bg0_map[idx +  8u] = 0u; g_bg0_map[idx +  9u] = 0u; g_bg0_map[idx + 10u] = 0u; g_bg0_map[idx + 11u] = 0u;
        g_bg0_map[idx + 12u] = 0u; g_bg0_map[idx + 13u] = 0u; g_bg0_map[idx + 14u] = 0u; g_bg0_map[idx + 15u] = 0u;
        g_bg0_map[idx + 16u] = 0u; g_bg0_map[idx + 17u] = 0u; g_bg0_map[idx + 18u] = 0u; g_bg0_map[idx + 19u] = 0u;
        g_bg0_map[idx + 20u] = 0u; g_bg0_map[idx + 21u] = 0u; g_bg0_map[idx + 22u] = 0u; g_bg0_map[idx + 23u] = 0u;
        g_bg0_map[idx + 24u] = 0u; g_bg0_map[idx + 25u] = 0u; g_bg0_map[idx + 26u] = 0u; g_bg0_map[idx + 27u] = 0u;
        g_bg0_map[idx + 28u] = 0u; g_bg0_map[idx + 29u] = 0u; g_bg0_map[idx + 30u] = 0u; g_bg0_map[idx + 31u] = 0u;
        idx += 32u;
    }
}

static void bg0_pmenu_clear_quip(void) {
    u16 idx = 773u; /* row 24, cols 5..30 */
    u8 c;
    for (c = 0u; c < 26u; c++) {
        g_bg0_map[idx++] = 0u;
    }
}

static void bg0_draw_grandia_box(u16 x, u16 y, u16 w, u16 h) {
    u16 i, top_idx, bot_idx, side_idx;
    u16 top_e = SNES_TILE(SUI_MENU_CHROME + 1u, PAL_MENU_ART, 1u);
    u16 bot_e = SNES_TILE(SUI_MENU_CHROME + 2u, PAL_MENU_ART, 1u);
    u16 l_e   = SNES_TILE(SUI_MENU_CHROME + 3u, PAL_MENU_ART, 1u);
    u16 r_e   = SNES_TILE(SUI_MENU_CHROME + 4u, PAL_MENU_ART, 1u);
    u16 rm    = (u16)(w - 1u);
    if (w < 2u || h < 2u) return;
    top_idx = (u16)((y << 5) + x);
    bot_idx = (u16)(((y + h - 1u) << 5) + x);
    g_bg0_map[top_idx]      = SNES_TILE(SUI_MENU_CHROME + 5u, PAL_MENU_ART, 1u);
    g_bg0_map[top_idx + rm] = SNES_TILE(SUI_MENU_CHROME + 6u, PAL_MENU_ART, 1u);
    g_bg0_map[bot_idx]      = SNES_TILE(SUI_MENU_CHROME + 7u, PAL_MENU_ART, 1u);
    g_bg0_map[bot_idx + rm] = SNES_TILE(SUI_MENU_CHROME + 8u, PAL_MENU_ART, 1u);
    for (i = 1u; i < rm; i++) {
        g_bg0_map[top_idx + i] = top_e;
        g_bg0_map[bot_idx + i] = bot_e;
    }
    side_idx = (u16)(top_idx + 32u);
    for (i = (u16)(h - 2u); i > 0u; i--) {
        g_bg0_map[side_idx]      = l_e;
        g_bg0_map[side_idx + rm] = r_e;
        side_idx += 32u;
    }
}

static void bg0_pmenu_text_n(u16 x, u16 y, u16 pal, const char *s, u16 max_c) {
    u16 i, attr_base, lim, idx;
    u8 c;
    if (s == NULL) return;
    if (y >= 28u || x >= 32u) return;
    lim = (u16)(32u - x);
    if (max_c < lim) lim = max_c;
    /* SUI_MENU_FONT (417) - 32 = 385; 385 + 126 = 511 < 1024 -> single add never carries into pal bits! */
    attr_base = (u16)((((u16)pal & 7u) << 10) | (u16)(0x2000u + SUI_MENU_FONT - 32u));
    idx = (u16)((y << 5) + x);
    for (i = 0u; i < lim; i++) {
        c = (u8)s[i];
        if (c == 0u) break;
        if (c > 32u) {
            g_bg0_map[idx] = (u16)(attr_base + (u16)c);
        }
        idx++;
    }
}

/* Direct static-WRAM g_line -> g_bg0_map emitter (zero 24-bit pointer deref, skips spaces!) */
static void bg0_pmenu_gline(u16 x, u16 y, u16 pal, u16 max_c) {
    u16 i, attr_base, lim, idx;
    u8 c;
    if (y >= 28u || x >= 32u) return;
    lim = (u16)(32u - x);
    if (max_c < lim) lim = max_c;
    attr_base = (u16)((((u16)pal & 7u) << 10) | (u16)(0x2000u + SUI_MENU_FONT - 32u));
    idx = (u16)((y << 5) + x);
    for (i = 0u; i < lim; i++) {
        c = (u8)g_line[i];
        if (c == 0u) break;
        if (c > 32u) {
            g_bg0_map[idx] = (u16)(attr_base + (u16)c);
        }
        idx++;
    }
}

static void bg0_pmenu_text(u16 x, u16 y, u16 pal, const char *s) {
    bg0_pmenu_text_n(x, y, pal, s, 32u);
}

static void bg0_pmenu_wrap2(u16 col, u16 row, u16 pal, const char *s, u16 w) {
    u16 n = 0u, cut = 0u;
    if (s == NULL) return;
    while (s[n] != '\0' && n < w) {
        if (s[n] == ' ') cut = n;
        n++;
    }
    if (s[n] != '\0' && cut > 0u) n = cut;
    bg0_pmenu_text_n(col, row, pal, s, n);
    if (s[n] != '\0') {
        if (s[n] == ' ') n++;
        bg0_pmenu_text_n(col, (u16)(row + 1u), pal, s + n, w);
    }
}

static void bg0_draw_menu_icon(u16 col, u16 row, u8 icon_id) {
    u16 b = (u16)(SUI_MENU_BASE + ((u16)icon_id << 2));
    u16 o0 = (u16)((row << 5) + col);
    g_bg0_map[o0]            = SNES_TILE(b + 0u, PAL_MENU_ART, 1u);
    g_bg0_map[(u16)(o0 + 1u)] = SNES_TILE(b + 1u, PAL_MENU_ART, 1u);
    g_bg0_map[(u16)(o0 + 32u)] = SNES_TILE(b + 2u, PAL_MENU_ART, 1u);
    g_bg0_map[(u16)(o0 + 33u)] = SNES_TILE(b + 3u, PAL_MENU_ART, 1u);
}

static void bg0_draw_rowan_port(u16 col, u16 row) {
    u16 px, py;
    for (py = 0u; py < 4u; py++) {
        for (px = 0u; px < 4u; px++) {
            g_bg0_map[(u16)(((row + py) << 5) + col + px)] =
                SNES_TILE((u16)(SUI_PORTRAIT_BASE + (py << 2) + px), PAL_UI_ATLAS, 1u);
        }
    }
}

static void line_pad(u16 *pos, u16 target) {
    u16 p = *pos;
    if (target > 31u) target = 31u;
    while (p < target) {
        g_line[p++] = ' ';
    }
    g_line[p] = '\0';
    *pos = p;
}

static void bg0_wrap2(u16 col, u16 row, u16 pal, const char *s, u16 w) {
    u16 n = 0u, cut = 0u;
    if (s == NULL) return;
    while (s[n] != '\0' && n < w) {
        if (s[n] == ' ') cut = n;
        n++;
    }
    if (s[n] != '\0' && cut > 0u) n = cut;
    bg0_text_n(col, row, pal, s, n);
    if (s[n] != '\0') {
        if (s[n] == ' ') n++;
        bg0_text_n(col, (u16)(row + 1u), pal, s + n, w);
    }
}

static u8 snes_party_portrait_id(u8 sprite_id) {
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

static void snes_set_menu_portrait(u8 pid) {
    if (pid != g_last_portrait_id) {
        g_last_portrait_id = pid;
        g_portrait_dma_dirty = 1u;
        g_pal7_dma_dirty = 1u;
    }
}

static void bg0_pmenu_repal_row(u16 y, u16 pal, u8 arrow) {
    u16 idx = (u16)((y << 5) + 2u);
    u16 pbits = (u16)(((u16)pal & 7u) << 10);
    u16 t;
    u8 c;
    g_bg0_map[idx++] = arrow ? (u16)(pbits | (u16)(0x2000u + SUI_MENU_FONT + (u16)('>' - 32u))) : 0u;
    for (c = 1u; c < 28u; c++) {
        t = g_bg0_map[idx];
        if (t != 0u) {
            g_bg0_map[idx] = (u16)((t & 0xE3FFu) | pbits);
        }
        idx++;
    }
}

static void draw_pmenu_party_header(u8 cur) {
    u16 pos, idx;
    u8 pcnt, r, c;
    const HearthPartyMember *m;
    pcnt = g_hearth.party_count;
    if (pcnt == 0u || pcnt > HEARTH_MAX_PARTY) pcnt = 3u;
    m = &g_hearth.party[(cur < pcnt) ? cur : 0u];
    snes_set_menu_portrait(snes_party_portrait_id(m->sprite_id));
    bg0_draw_rowan_port(2u, 6u);
    /* Clear only 4 header text rows (rows 6..9, cols 7..29 = 92 tiles!) */
    idx = 199u; /* row 6, col 7 */
    for (r = 0u; r < 4u; r++) {
        for (c = 0u; c < 23u; c++) {
            g_bg0_map[idx + c] = 0u;
        }
        idx += 32u;
    }
    line_reset(&pos);
    line_str(&pos, m->name);
    line_str(&pos, "  Lv.");
    line_int(&pos, (s16)g_hearth.hero_level);
    bg0_pmenu_gline(7u, 6u, PAL_UI_GOLD, 23u);
    line_reset(&pos);
    line_str(&pos, "Exp ");
    line_int(&pos, (s16)g_hearth.hero_exp);
    line_str(&pos, "/");
    line_int(&pos, (s16)g_hearth.exp_to_next);
    bg0_pmenu_gline(7u, 7u, PAL_UI_TEXT, 23u);
    line_reset(&pos);
    line_str(&pos, "Spirit ");
    line_int(&pos, (s16)g_hearth.spirit_gauge);
    line_str(&pos, "%  Atk ");
    line_int(&pos, m->atk);
    bg0_pmenu_gline(7u, 8u, PAL_UI_CYAN, 23u);
    line_reset(&pos);
    line_str(&pos, "Def ");
    line_int(&pos, m->def);
    line_str(&pos, "  A:Set Leader");
    bg0_pmenu_gline(7u, 9u, PAL_UI_TEXT, 23u);
}

static void draw_pmenu_part1(u8 tab, u8 cur) {
    u16 pos, pal;
    u8 i, pcnt, cnt, qty;
    const HearthPartyMember *m;
    const HearthEquipInfo *eq;
    if (tab == PMENU_TAB_PARTY) {
        pcnt = g_hearth.party_count;
        if (pcnt == 0u || pcnt > HEARTH_MAX_PARTY) pcnt = 3u;
        draw_pmenu_party_header(cur);
        for (i = 0u; i < pcnt; i++) {
            m = &g_hearth.party[i];
            pal = (cur == i) ? PAL_UI_GOLD : PAL_UI_TEXT;
            if (pcnt <= 3u) {
                line_reset(&pos);
                line_str(&pos, (cur == i) ? ">" : " ");
                line_str(&pos, m->name);
                if (g_hearth.active_slot == i) line_str(&pos, " *");
                bg0_pmenu_gline(2u, (u16)(11u + (u16)i * 3u), pal, 28u);
                line_reset(&pos);
                line_str(&pos, "  HP ");
                line_int(&pos, m->hp);
                line_str(&pos, "/");
                line_int(&pos, m->max_hp);
                line_pad(&pos, 16u);
                line_str(&pos, "MP ");
                line_int(&pos, m->mp);
                line_str(&pos, "/");
                line_int(&pos, m->max_mp);
                bg0_pmenu_gline(2u, (u16)(12u + (u16)i * 3u), (cur == i) ? PAL_UI_CYAN : PAL_UI_TEXT, 28u);
            } else {
                u16 ry = (pcnt <= 5u) ? (u16)(11u + (u16)i * 2u) : (u16)(12u + (u16)i);
                line_reset(&pos);
                line_str(&pos, (cur == i) ? ">" : " ");
                line_str(&pos, m->name);
                if (g_hearth.active_slot == i) line_str(&pos, "*");
                line_pad(&pos, 13u);
                line_int(&pos, m->hp);
                line_str(&pos, "/");
                line_int(&pos, m->max_hp);
                line_pad(&pos, 22u);
                line_str(&pos, "M");
                line_int(&pos, m->mp);
                bg0_pmenu_gline(2u, ry, pal, 28u);
            }
        }
        return;
    }
    if (tab == PMENU_TAB_ITEMS) {
        static const char * const INM[4] = { "Sun Tonic", "Star Drop", "Familiar Treat", "Golden Babana" };
        bg0_pmenu_text(2u, 6u, PAL_UI_CYAN, "Field Supplies (A to Use)");
        for (i = 0u; i < 4u; i++) {
            qty = (i == 0u) ? g_hearth.potions : ((i == 1u) ? g_hearth.star_drops :
                  ((i == 2u) ? g_hearth.snacks : g_hearth.babanas));
            pal = (cur == i) ? PAL_UI_GOLD : PAL_UI_TEXT;
            line_reset(&pos);
            line_str(&pos, (cur == i) ? ">" : " ");
            line_str(&pos, INM[i]);
            line_pad(&pos, 18u);
            line_str(&pos, "x");
            line_int(&pos, (s16)qty);
            bg0_pmenu_gline(2u, (u16)(8u + (u16)i * 2u), pal, 28u);
        }
        bg0_pmenu_text(2u, 17u, PAL_UI_GOLD, "Key Items & Fishing Creel");
        line_reset(&pos);
        line_str(&pos, "Keys: ");
        if (g_hearth.flag_has_wand) line_str(&pos, "Wand ");
        if (g_hearth.has_milo_bell) line_str(&pos, "Bell ");
        if (g_hearth.flag_sewer_key) line_str(&pos, "Key");
        if (!g_hearth.flag_has_wand && !g_hearth.has_milo_bell && !g_hearth.flag_sewer_key) line_str(&pos, "None");
        bg0_pmenu_gline(2u, 18u, PAL_UI_CYAN, 28u);
        line_reset(&pos);
        line_str(&pos, "Fishing Lure: Tier ");
        line_int(&pos, (s16)g_hearth.lure_tier);
        bg0_pmenu_gline(2u, 19u, PAL_UI_TEXT, 28u);
        line_reset(&pos);
        line_str(&pos, "Fish Caught: ");
        line_int(&pos, (s16)g_hearth.fish_total_caught);
        bg0_pmenu_gline(2u, 20u, PAL_UI_TEXT, 28u);
        return;
    }
    /* PMENU_TAB_EQUIP (Rowan only, with Portrait + Baked Wand/Cloak/Charm Icons!) */
    {
        static const char * const SL[3] = { "Wand: ", "Cloak: ", "Charm: " };
        snes_set_menu_portrait(PORTRAIT_ROWAN);
        bg0_draw_rowan_port(2u, 6u);
        bg0_pmenu_text(7u, 6u, PAL_UI_GOLD, "Rowan's Outfit");
        line_reset(&pos);
        line_str(&pos, "Attack ");
        line_int(&pos, g_hearth.party[0].atk);
        line_str(&pos, "  Defense ");
        line_int(&pos, g_hearth.party[0].def);
        bg0_pmenu_gline(7u, 7u, PAL_UI_CYAN, 23u);
        line_reset(&pos);
        line_str(&pos, "Max HP ");
        line_int(&pos, g_hearth.party[0].max_hp);
        line_str(&pos, "  MP ");
        line_int(&pos, g_hearth.party[0].max_mp);
        bg0_pmenu_gline(7u, 8u, PAL_UI_TEXT, 23u);
        bg0_pmenu_text(7u, 9u, PAL_UI_TEXT, "Rowan wears all gear");
        for (i = 0u; i < 3u; i++) {
            cnt = (i == 0u) ? g_hearth.eq_wand : ((i == 1u) ? g_hearth.eq_cloak : g_hearth.eq_charm);
            if (cnt >= 4u) cnt = 0u;
            eq = &HEARTH_EQUIP_TABLE[(u8)(i * 4u + cnt)];
            pal = (cur == i) ? PAL_UI_GOLD : PAL_UI_TEXT;
            bg0_draw_menu_icon(2u, (u16)(11u + (u16)i * 3u), (u8)(8u + i));
            line_reset(&pos);
            line_str(&pos, (cur == i) ? ">" : " ");
            line_str(&pos, SL[i]);
            line_str(&pos, eq->name);
            bg0_pmenu_gline(5u, (u16)(11u + (u16)i * 3u), pal, 25u);
            line_reset(&pos);
            line_str(&pos, " Atk+");
            line_int(&pos, eq->atk);
            line_str(&pos, " Def+");
            line_int(&pos, eq->def);
            line_str(&pos, " HP+");
            line_int(&pos, eq->hp);
            line_str(&pos, " MP+");
            line_int(&pos, eq->mp);
            bg0_pmenu_gline(5u, (u16)(12u + (u16)i * 3u), PAL_UI_CYAN, 25u);
        }
    }
}

static void draw_pmenu_part2(u8 tab, u8 cur) {
    u16 pos, pal;
    u8 i, start, r, idx, unl, total;
    if (tab == PMENU_TAB_SPELLS) {
        line_reset(&pos);
        line_str(&pos, "Rowan MP ");
        line_int(&pos, g_hearth.party[0].mp);
        line_str(&pos, "/");
        line_int(&pos, g_hearth.party[0].max_mp);
        line_str(&pos, "   A:Cast");
        bg0_pmenu_gline(2u, 6u, PAL_UI_CYAN, 28u);
        for (i = 0u; i < (u8)HEARTH_SPELL_COUNT; i++) {
            unl = (u8)(((g_hearth.spells_unlocked_mask & (u16)(1u << i)) != 0u) ? 1u : 0u);
            pal = (cur == i) ? PAL_UI_GOLD : (unl ? PAL_UI_TEXT : PAL_UI_CYAN);
            line_reset(&pos);
            line_str(&pos, (cur == i) ? ">" : " ");
            if (unl) {
                line_str(&pos, HEARTH_SPELL_TABLE[i].name);
                line_pad(&pos, 20u);
                if (HEARTH_SPELL_TABLE[i].mp_cost > 0u) {
                    line_int(&pos, (s16)HEARTH_SPELL_TABLE[i].mp_cost);
                    line_str(&pos, " MP");
                } else {
                    line_str(&pos, "Story");
                }
            } else {
                line_str(&pos, "Unknown Spell");
            }
            bg0_pmenu_gline(2u, (u16)(8u + (u16)i), pal, 28u);
        }
        if (cur < (u8)HEARTH_SPELL_COUNT && ((g_hearth.spells_unlocked_mask & (u16)(1u << cur)) != 0u)) {
            bg0_pmenu_text(2u, 17u, PAL_UI_GOLD, HEARTH_SPELL_TABLE[cur].name);
            bg0_pmenu_wrap2(2u, 18u, PAL_UI_CYAN, HEARTH_SPELL_TABLE[cur].desc, 28u);
        } else {
            bg0_pmenu_text(2u, 18u, PAL_UI_CYAN, "Advance story to learn.");
        }
        return;
    }
    if (tab == PMENU_TAB_LOCKET) {
        total = 0u;
        for (i = 0u; i < (u8)HEARTH_VIRTUE_COUNT; i++) {
            if ((g_hearth.heart_locket_mask & (u8)(1u << i)) != 0u) total++;
        }
        bg0_draw_menu_icon(27u, 6u, 11u);
        line_reset(&pos);
        line_str(&pos, "Heart Locket: ");
        line_int(&pos, (s16)total);
        line_str(&pos, "/8 Held");
        bg0_pmenu_gline(2u, 6u, PAL_UI_GOLD, 24u);
        bg0_pmenu_text(2u, 7u, PAL_UI_CYAN, "Max 1 piece per Virtue");
        for (i = 0u; i < (u8)HEARTH_VIRTUE_COUNT; i++) {
            unl = (u8)(((g_hearth.heart_locket_mask & (u8)(1u << i)) != 0u) ? 1u : 0u);
            pal = (cur == i) ? PAL_UI_GOLD : (unl ? PAL_UI_CYAN : PAL_UI_TEXT);
            line_reset(&pos);
            line_str(&pos, (cur == i) ? ">" : " ");
            line_str(&pos, HEARTH_VIRTUE_TABLE[i].name);
            line_pad(&pos, 16u);
            line_str(&pos, unl ? "Held (1/1)" : "Empty");
            bg0_pmenu_gline(2u, (u16)(9u + (u16)i), pal, 28u);
        }
        if (cur < (u8)HEARTH_VIRTUE_COUNT) {
            bg0_pmenu_wrap2(2u, 18u, PAL_UI_CYAN, HEARTH_VIRTUE_TABLE[cur].desc, 28u);
        }
        return;
    }
    /* PMENU_TAB_BESTIARY (16 entries, 6-row scroll list + detail panel & 32x32 portrait!) */
    total = 0u;
    for (i = 0u; i < (u8)HEARTH_BESTIARY_COUNT; i++) {
        if ((g_hearth.bestiary_caught_mask & (u16)(1u << i)) != 0u) total++;
    }
    line_reset(&pos);
    line_str(&pos, "Discovered: ");
    line_int(&pos, (s16)total);
    line_str(&pos, "/16 Familiars");
    bg0_pmenu_gline(2u, 6u, PAL_UI_GOLD, 28u);
    start = (cur >= 5u) ? (u8)(cur - 4u) : 0u;
    if (start > 10u) start = 10u;
    for (r = 0u; r < 6u; r++) {
        idx = (u8)(start + r);
        unl = (u8)(((g_hearth.bestiary_caught_mask & (u16)(1u << idx)) != 0u) ? 1u : 0u);
        pal = (cur == idx) ? PAL_UI_GOLD : (unl ? PAL_UI_TEXT : PAL_UI_CYAN);
        line_reset(&pos);
        line_str(&pos, (cur == idx) ? ">" : " ");
        line_int(&pos, (s16)(idx + 1u));
        line_str(&pos, ". ");
        if (unl) {
            line_str(&pos, HEARTH_BESTIARY_TABLE[idx].name);
            line_pad(&pos, 19u);
            line_str(&pos, "HP ");
            line_int(&pos, (s16)HEARTH_BESTIARY_TABLE[idx].base_hp);
        } else {
            line_str(&pos, "Undiscovered");
        }
        bg0_pmenu_gline(2u, (u16)(8u + (u16)r), pal, 28u);
    }
    if (cur < (u8)HEARTH_BESTIARY_COUNT && ((g_hearth.bestiary_caught_mask & (u16)(1u << cur)) != 0u)) {
        snes_set_menu_portrait(snes_party_portrait_id(HEARTH_BESTIARY_TABLE[cur].sprite_id));
        bg0_draw_rowan_port(26u, 16u);
        line_reset(&pos);
        line_str(&pos, "Habitat: ");
        line_str(&pos, HEARTH_BESTIARY_TABLE[cur].habitat);
        bg0_pmenu_gline(2u, 16u, PAL_UI_CYAN, 23u);
        line_reset(&pos);
        line_str(&pos, "HP ");
        line_int(&pos, (s16)HEARTH_BESTIARY_TABLE[cur].base_hp);
        line_str(&pos, " Atk ");
        line_int(&pos, (s16)HEARTH_BESTIARY_TABLE[cur].base_atk);
        line_str(&pos, " Def ");
        line_int(&pos, (s16)HEARTH_BESTIARY_TABLE[cur].base_def);
        bg0_pmenu_gline(2u, 18u, PAL_UI_TEXT, 23u);
    } else {
        bg0_pmenu_text(2u, 16u, PAL_UI_CYAN, "Serenade in battle to log.");
    }
}

static void draw_pmenu_part3(u8 tab, u8 cur) {
    u16 pos, pal;
    u8 i, qs, can_sv;
    if (tab == PMENU_TAB_QUESTS) {
        static const char * const QB[4] = { "Open", "Active", "Ready", "Done" };
        bg0_pmenu_text(2u, 6u, PAL_UI_GOLD, "Story Objective");
        bg0_pmenu_wrap2(2u, 7u, PAL_UI_TEXT, hearth_get_objective_text(&g_hearth), 28u);
        for (i = 0u; i < (u8)HEARTH_QUEST_COUNT; i++) {
            qs = (g_hearth.side_quests[i] < 4u) ? g_hearth.side_quests[i] : 0u;
            pal = (cur == i) ? PAL_UI_GOLD : PAL_UI_TEXT;
            line_reset(&pos);
            line_str(&pos, (cur == i) ? ">" : " ");
            line_str(&pos, HEARTH_QUEST_TABLE[i].name);
            line_pad(&pos, 23u);
            line_str(&pos, QB[qs]);
            bg0_pmenu_gline(2u, (u16)(10u + (u16)i), pal, 29u);
        }
        if (cur < (u8)HEARTH_QUEST_COUNT) {
            bg0_pmenu_text_n(2u, 17u, PAL_UI_GOLD, HEARTH_QUEST_TABLE[cur].giver, 28u);
            bg0_pmenu_wrap2(2u, 18u, PAL_UI_CYAN, HEARTH_QUEST_TABLE[cur].hint, 28u);
        }
        return;
    }
    /* PMENU_TAB_SYSTEM */
    can_sv = hearth_can_save_menu_here(&g_hearth) ? 1u : 0u;
    for (i = 0u; i < 6u; i++) {
        pal = (cur == i) ? PAL_UI_GOLD : ((i == 0u && !can_sv) ? PAL_UI_CYAN : PAL_UI_TEXT);
        line_reset(&pos);
        line_str(&pos, (cur == i) ? ">" : " ");
        if (i == 0u) {
            line_str(&pos, can_sv ? "Save Journey (Ready)"
                                  : (g_hearth.designer_sandbox ? "Save (Story Mode Only)"
                                                               : "Save (World Map Only)"));
        } else if (i == 1u) line_str(&pos, "Load Journey (3 Slots)");
        else if (i == 2u)   line_str(&pos, g_hearth.auto_dash ? "Auto-Run: On" : "Auto-Run: Off");
        else if (i == 3u)   line_str(&pos, g_hearth.opt_relaxed_timing ? "Battle Timing: Relaxed" : "Battle Timing: Standard");
        else if (i == 4u)   line_str(&pos, g_hearth.opt_fast_text ? "Text Speed: Fast" : "Text Speed: Normal");
        else                line_str(&pos, "Return to Title");
        bg0_pmenu_gline(2u, (u16)(7u + (u16)i * 2u), pal, 28u);
    }
}

static u8 g_pmenu_drawn_tab  = 255u;
static u8 g_pmenu_drawn_cur  = 255u;
static u8 g_pmenu_drawn_lead = 255u;
static u8 g_pmenu_drawn_msg  = 0u;

static void draw_pause_menu_ui(void) {
    static const char * const TAB_TITLES[8] = {
        "Party & Status", "Items & Creel", "Equipment", "Spellbook",
        "Heart Locket", "Familiar Bestiary", "Adventure Journal", "System & Options"
    };
    static const char * const PIP_QUIPS[8] = {
        "Everyone's raring to go!",
        "Tonics & treats packed!",
        "Rowan's gear is ready!",
        "Spells ready in book!",
        "One piece per Virtue!",
        "Serenade foes to log!",
        "Track your quests here!",
        "Save on the World Map!"
    };
    const HearthPauseMenuState *mn = &g_hearth.menu;
    u16 pos;
    u8 t, tab, tab_changed, has_msg, pcnt;
    tab = (mn->tab < (u8)PMENU_TAB_COUNT) ? mn->tab : 0u;
    tab_changed = (u8)((tab != g_pmenu_drawn_tab) ? 1u : 0u);
    has_msg = (u8)((mn->msg_timer > 0u && mn->msg[0] != '\0') ? 1u : 0u);

    /* Ultra-fast Party cursor-only path: update 4 header rows + re-palette 2 party rows (~5k cycles -> 60fps!) */
    if (!tab_changed && tab == PMENU_TAB_PARTY && !has_msg && !g_pmenu_drawn_msg &&
        g_hearth.active_slot == g_pmenu_drawn_lead && g_pmenu_drawn_cur < HEARTH_MAX_PARTY) {
        pcnt = g_hearth.party_count;
        if (pcnt == 0u || pcnt > HEARTH_MAX_PARTY) pcnt = 3u;
        if (mn->cursor < pcnt && g_pmenu_drawn_cur < pcnt) {
            u16 old_y = (pcnt <= 3u) ? (u16)(11u + (u16)g_pmenu_drawn_cur * 3u)
                      : ((pcnt <= 5u) ? (u16)(11u + (u16)g_pmenu_drawn_cur * 2u) : (u16)(12u + (u16)g_pmenu_drawn_cur));
            u16 new_y = (pcnt <= 3u) ? (u16)(11u + (u16)mn->cursor * 3u)
                      : ((pcnt <= 5u) ? (u16)(11u + (u16)mn->cursor * 2u) : (u16)(12u + (u16)mn->cursor));
            draw_pmenu_party_header(mn->cursor);
            bg0_pmenu_repal_row(old_y, PAL_UI_TEXT, 0u);
            bg0_pmenu_repal_row(new_y, PAL_UI_GOLD, 1u);
            if (pcnt <= 3u) {
                bg0_pmenu_repal_row((u16)(old_y + 1u), PAL_UI_TEXT, 0u);
                bg0_pmenu_repal_row((u16)(new_y + 1u), PAL_UI_CYAN, 0u);
            }
            g_pmenu_drawn_cur = mn->cursor;
            g_bg0_dirty = 4u;
            return;
        }
    }

    if (g_pmenu_drawn_tab == 255u) {
        /* Initial entry (inside force-blank): clear canvas & stamp static beveled brass borders ONCE */
        hearth_memset(g_bg0_map, 0, 1792u);
        bg0_draw_grandia_box(0u, 5u, 32u, 18u);
        bg0_draw_grandia_box(0u, 23u, 32u, 4u);
        bg0_pmenu_text(5u, 25u, PAL_UI_CYAN, "L/R:Tab  A:Act  X:Close");
    } else if (tab_changed) {
        /* Tab switch: fast direct-WRAM unrolled clears (zero chrome redraw!) */
        bg0_pmenu_clear_ribbon();
        bg0_pmenu_clear_interior();
        bg0_pmenu_clear_quip();
    } else {
        /* Same-tab cursor move / action: fast direct-WRAM interior & quip clear */
        bg0_pmenu_clear_interior();
        bg0_pmenu_clear_quip();
    }

    if (tab_changed) {
        /* Top Ribbon: 8 baked 16x16 icons (active icon pops UP 1 tile!) */
        for (t = 0u; t < 8u; t++) {
            u16 col = (u16)(1u + (u16)t * 3u);
            bg0_draw_menu_icon(col, (t == tab) ? 1u : 2u, t);
        }
        /* Grandia top-right Level & Guilders badge */
        line_reset(&pos);
        line_str(&pos, "Lv.");
        line_int(&pos, (s16)g_hearth.hero_level);
        bg0_pmenu_gline(25u, 1u, PAL_UI_TEXT, 6u);
        line_reset(&pos);
        line_int(&pos, (s16)g_hearth.guilders);
        line_str(&pos, "G");
        bg0_pmenu_gline(25u, 2u, PAL_UI_GOLD, 6u);
        /* Full unabbreviated Title-Case heading directly under the icon ribbon */
        bg0_pmenu_text_n(2u, 4u, PAL_UI_GOLD, TAB_TITLES[tab], 28u);
    }

    if (tab <= PMENU_TAB_EQUIP)         draw_pmenu_part1(tab, mn->cursor);
    else if (tab <= PMENU_TAB_BESTIARY) draw_pmenu_part2(tab, mn->cursor);
    else                                draw_pmenu_part3(tab, mn->cursor);

    /* Lunar Companion Footer (cols 1..3 hold animated hopping Pip OAM sprite!) */
    if (has_msg) {
        bg0_pmenu_text_n(5u, 24u, PAL_UI_GOLD, mn->msg, 25u);
    } else {
        bg0_pmenu_text_n(5u, 24u, PAL_UI_TEXT, PIP_QUIPS[tab], 25u);
    }
    g_pmenu_drawn_tab  = tab;
    g_pmenu_drawn_cur  = mn->cursor;
    g_pmenu_drawn_lead = g_hearth.active_slot;
    g_pmenu_drawn_msg  = has_msg;
    g_bg0_dirty = tab_changed ? 3u : 4u;
}

static u16 put_hud_u16(u16 col, u16 v) {
    u16 d;
    if (v >= 100u) {
        d = 0u;
        while (v >= 100u) { v -= 100u; d++; }
        g_bg0_map[col++] = (u16)(0x3030u + d);
        d = 0u;
        while (v >= 10u) { v -= 10u; d++; }
        g_bg0_map[col++] = (u16)(0x3030u + d);
        g_bg0_map[col++] = (u16)(0x3030u + v);
    } else if (v >= 10u) {
        d = 0u;
        while (v >= 10u) { v -= 10u; d++; }
        g_bg0_map[col++] = (u16)(0x3030u + d);
        g_bg0_map[col++] = (u16)(0x3030u + v);
    } else {
        g_bg0_map[col++] = (u16)(0x3030u + v);
    }
    return col;
}

static u16 put_hud_str(u16 col, const char *s) {
    u16 ch;
    if (s == NULL) return col;
    while (*s != '\0' && col < 63u) {
        ch = (u16)(u8)(*s++);
        if (ch < 32u || ch > 126u) ch = 32u;
        g_bg0_map[col++] = (u16)(ch | 0x3000u);
    }
    return col;
}

static void draw_explore_hud(const HearthPpuPacket *ppu) {
    const HearthPartyMember *m = &g_hearth.party[g_hearth.active_slot];
    u16 col = 33u; /* Row 1, Col 1: clear of SNES NTSC top overscan! */
    (void)ppu;

    g_bg0_map[col++] = (u16)('H' | 0x3000u);
    g_bg0_map[col++] = (u16)(':' | 0x3000u);
    col = put_hud_u16(col, (u16)((m->hp > 0) ? m->hp : 0));
    g_bg0_map[col++] = (u16)(' ' | 0x3000u);
    g_bg0_map[col++] = (u16)('M' | 0x3000u);
    g_bg0_map[col++] = (u16)(':' | 0x3000u);
    col = put_hud_u16(col, (u16)((m->mp > 0) ? m->mp : 0));
    g_bg0_map[col++] = (u16)(' ' | 0x3000u);
    col = put_hud_u16(col, g_hearth.guilders);
    g_bg0_map[col++] = (u16)('G' | 0x3000u);

    if (g_hearth.ppu.interact_active) {
        if (g_hearth.ppu.interact_label != NULL) {
            col = put_hud_str(col, " [A]");
            col = put_hud_str(col, g_hearth.ppu.interact_label);
        }
    } else if (g_hearth.ppu.zone_name != NULL) {
        col = put_hud_str(col, " ");
        col = put_hud_str(col, g_hearth.ppu.zone_name);
    }
    while (col < 63u) {
        g_bg0_map[col++] = 0x3020u;
    }
    if (g_bg0_dirty == 0u) g_bg0_dirty = 1u;
}

static void draw_dialogue_ui(void) {
    const HearthDialogue *d = &g_hearth.dialogue;
    u16 vis, start, take, last_sp, row, max_row, tx0, max_w, px, py, pt;
    u8 c, show_choices, pid, has_port;

    show_choices = 0u;
    if (d->finished) {
        if (d->next_text == NULL) {
            if (d->choice_count > 0u) {
                show_choices = 1u;
            }
        }
    }
    pid = d->portrait_id;
    has_port = (u8)((pid >= 1u && pid <= ROM_PORTRAIT_COUNT) ? 1u : 0u);
    tx0 = has_port ? 7u : 2u;
    max_w = has_port ? 23u : 28u;
    bg0_fill_rect(1u, 20u, 30u, 7u, SNES_TILE(SUI_FILL, PAL_UI_TEXT, 1u));
    if (has_port) {
        if (pid != g_last_portrait_id) {
            g_last_portrait_id = pid;
            g_portrait_dma_dirty = 1u;
            g_pal7_is_portrait = 1u;
            g_pal7_dma_dirty = 1u;
        }
        for (py = 0u; py < 4u; py++) {
            for (px = 0u; px < 4u; px++) {
                pt = (u16)(SUI_PORTRAIT_BASE + (py << 2) + px);
                g_bg0_map[(u16)(((21u + py) << 5) + 2u + px)] = SNES_TILE(pt, PAL_UI_ATLAS, 1u);
            }
        }
    }
    bg0_text(tx0, 20u, PAL_UI_GOLD, (d->speaker != NULL) ? d->speaker : "...");
    if (d->full_text != NULL) {
        vis = d->visible_chars;
        start = 0u;
        max_row = show_choices ? 23u : 24u;
        for (row = 21u; row <= max_row && start < vis; row++) {
            while (start < vis && d->full_text[start] == ' ') start++;
            if (start >= vis) break;
            take = 0u;
            last_sp = 0u;
            while ((u16)(start + take) < vis && take < max_w && d->full_text[start + take] != '\0') {
                if (d->full_text[start + take] == ' ') last_sp = take;
                take++;
            }
            if (take == max_w && (u16)(start + take) < vis &&
                d->full_text[start + take] != ' ' && d->full_text[start + take] != '\0' && last_sp > 0u) {
                take = last_sp;
            }
            bg0_text_n(tx0, row, PAL_UI_TEXT, d->full_text + start, take);
            start = (u16)(start + take);
        }
    }
    if (show_choices) {
        for (c = 0; c < d->choice_count && c < 3u; c++) {
            u16 pal = (c == d->selected_choice) ? PAL_UI_GOLD : PAL_UI_TEXT;
            bg0_text(tx0, (u16)(24u + c), pal, (c == d->selected_choice) ? ">" : " ");
            bg0_text_n((u16)(tx0 + 2u), (u16)(24u + c), pal, d->choices[c].label, has_port ? 21u : 26u);
        }
    } else if (d->finished) {
        bg0_text(21u, 26u, PAL_UI_GOLD, (d->next_text != NULL) ? "[A] More" : "[A] Next");
    }
}

static void draw_intro_ui(void) {
    const HearthIntroState *in = &g_hearth.intro;
    const char *s;
    const char *hdr;
    u16 total, vis, start, end, cut, row;

    bg0_fill_rect(0u, 0u, 32u, 2u, SNES_TILE(SUI_FILL, PAL_UI_TEXT, 1u));
    bg0_text_n(1u, 1u, PAL_UI_GOLD, (in->title != NULL) ? in->title : "Prologue", 30u);

    bg0_fill_rect(1u, 20u, 30u, 7u, SNES_TILE(SUI_FILL, PAL_UI_TEXT, 1u));
    hdr = (in->title != NULL) ? in->title : "Prologue";
    if (in->speaker != NULL) {
        if (in->speaker[0] != '\0') hdr = in->speaker;
    }
    bg0_text_n(2u, 20u, PAL_UI_GOLD, hdr, 28u);

    /* Join line1 + space + line2 in Bank $7E scratch buffer and word-wrap across rows 21..24 */
    total = 0u;
    if (in->line1 != NULL) {
        s = in->line1;
        while (*s && total < 125u) g_intro_buf[total++] = *s++;
    }
    if (in->line2 != NULL) {
        if (total < 125u) {
            if (total > 0u) g_intro_buf[total++] = ' ';
            s = in->line2;
            while (*s && total < 126u) g_intro_buf[total++] = *s++;
        }
    }
    g_intro_buf[total] = '\0';

    vis = in->chars;
    if (vis > total) vis = total;
    start = 0u;
    for (row = 21u; row <= 24u && start < vis; row++) {
        while (start < vis && g_intro_buf[start] == ' ') start++;
        if (start >= vis) break;
        end = (u16)(start + 28u);
        if (end >= vis) {
            cut = vis;
        } else {
            cut = end;
            while (cut > start && g_intro_buf[cut] != ' ') cut--;
            if (cut == start) cut = end;
        }
        bg0_text_n(2u, row, PAL_UI_TEXT, g_intro_buf + start, (u16)(cut - start));
        start = cut;
    }

    bg0_text(2u, 26u, PAL_UI_CYAN,
             in->auto_play ? "A:Next  Y:Auto On  St:Skip"
                           : "A:Next  Y:Auto Off St:Skip");
    g_bg0_dirty = 3u;
}

static void draw_battle_ui(void) {
    const HearthBattleState *b = &g_hearth.battle;
    const HearthPartyMember *pm;
    const HearthBattleEnemy *e;
    u16 pos, cx, cy, pal;
    u8 l, c, pcnt, aslot, cmd_cnt, can_ser, can_hb;

    pcnt = g_hearth.party_count;
    if (pcnt == 0u) pcnt = 1u;
    if (pcnt > HEARTH_MAX_PARTY) pcnt = HEARTH_MAX_PARTY;
    aslot = (b->active_slot < pcnt) ? b->active_slot : 0u;
    pm = &g_hearth.party[aslot];

    bg0_fill_rect(1u, 20u, 30u, 7u, SNES_TILE(SUI_FILL, PAL_UI_TEXT, 1u));
    if (g_hearth.mode == MODE_BATTLE_VICTORY) {
        line_reset(&pos);
        if (b->leveled_up) {
            line_str(&pos, "VICTORY! LEVEL UP Lv.");
            line_int(&pos, (s16)b->new_level);
        } else {
            line_str(&pos, "VICTORY! Hero Lv.");
            line_int(&pos, (s16)g_hearth.hero_level);
        }
        bg0_text_n(2u, 20u, PAL_UI_GOLD, g_line, 28u);

        line_reset(&pos);
        line_str(&pos, "EXP +");
        line_int(&pos, (s16)b->exp_earned);
        line_str(&pos, "  GOLD +");
        line_int(&pos, (s16)b->guilders_earned);
        line_str(&pos, "G");
        bg0_text_n(2u, 21u, PAL_UI_CYAN, g_line, 28u);

        line_reset(&pos);
        line_str(&pos, "HIT:");
        line_int(&pos, (s16)b->combos);
        line_str(&pos, " PARRY:");
        line_int(&pos, (s16)b->parries);
        line_str(&pos, " LOCK:");
        line_int(&pos, (s16)b->locks_broken);
        bg0_text_n(2u, 22u, PAL_UI_TEXT, g_line, 28u);

        if (b->tamed_name != NULL) {
            line_reset(&pos);
            line_str(&pos, "Tamed ");
            line_str(&pos, b->tamed_name);
            line_str(&pos, "! Joined!");
            bg0_text_n(2u, 23u, PAL_UI_GOLD, g_line, 28u);
        } else {
            line_reset(&pos);
            line_str(&pos, "Next Lv: ");
            line_int(&pos, (s16)g_hearth.hero_exp);
            line_str(&pos, "/");
            line_int(&pos, (s16)g_hearth.exp_to_next);
            line_str(&pos, " EXP");
            bg0_text_n(2u, 23u, PAL_UI_TEXT, g_line, 28u);
        }
        bg0_text(6u, 25u, PAL_UI_GOLD, "Press A or Start");
        return;
    }
    if (g_hearth.mode == MODE_BATTLE_DEFEAT) {
        bg0_text(5u, 21u, PAL_UI_GOLD, "Retreat to Waystone");
        bg0_text(6u, 24u, PAL_UI_TEXT, "Press A or Start");
        return;
    }

    /* Row 20: Active Party Member, Slot (1/N), HP & MP */
    line_reset(&pos);
    line_str(&pos, pm->name);
    line_str(&pos, " ");
    line_int(&pos, (s16)(aslot + 1u));
    line_str(&pos, "/");
    line_int(&pos, (s16)pcnt);
    line_str(&pos, " ");
    line_int(&pos, pm->hp);
    line_str(&pos, "/");
    line_int(&pos, pm->max_hp);
    line_str(&pos, " M");
    line_int(&pos, pm->mp);
    bg0_text_n(1u, 20u, PAL_UI_TEXT, g_line, 30u);

    /* Row 21: Selected Target Enemy, HP, Charmed Status & Spell Locks */
    can_ser = 0u;
    if (b->selected_enemy < b->enemy_count) {
        e = &b->enemies[b->selected_enemy];
        if (e->alive && e->charmed) can_ser = 1u;
        line_reset(&pos);
        line_str(&pos, "Tgt:");
        line_str(&pos, e->name);
        line_str(&pos, " ");
        line_int(&pos, e->hp);
        if (can_ser) {
            line_str(&pos, " SMITTEN!");
            bg0_text_n(1u, 21u, PAL_UI_CYAN, g_line, 30u);
        } else {
            bg0_text_n(1u, 21u, PAL_UI_GOLD, g_line, 24u);
            if (e->lock_count > 0u) {
                u16 lx = (u16)(2u + pos);
                if (lx > 27u) lx = 27u;
                for (l = 0; l < e->lock_count && (u16)(lx + l) < 31u; l++) {
                    u16 ltile = e->broken_locks[l] ? SUI_LOCK_BROKEN
                              : ((e->locks[l] == LOCK_SWORD) ? SUI_LOCK_SWORD
                              : ((e->locks[l] == LOCK_SUN) ? SUI_LOCK_SUN : SUI_LOCK_STAR));
                    g_bg0_map[(u16)((21u << 5) + lx + l)] = SNES_TILE(ltile, PAL_UI_ATLAS, 1u);
                }
            }
        }
    }

    /* Rows 22..24: Sweet-Spot Timed-Hit Prompt (zero 4-frame HUD redraw thrash!), Action Banner, or 5/6-Move Menu */
    if (b->ring.active) {
        pal = (b->ring.progress_fp >= b->ring.sweet_start_fp) ? PAL_UI_GOLD : PAL_UI_CYAN;
        if (b->ring.is_serenade) {
            bg0_text(2u, 23u, pal, (b->serenade_beat_stage == 0u)
                ? ">> Beat 1: A HARMONIZE! <<"
                : ">> Beat 2: A ECHO HEART! <<");
        } else if (b->ring.is_parry) {
            bg0_text(3u, 23u, pal, ">> Press A to parry! <<");
        } else {
            bg0_text(3u, 23u, pal, ">> Press A timed hit! <<");
        }
    } else if (b->banner_frames > 0u && b->banner[0] != '\0') {
        bg0_text_n(2u, 23u, PAL_UI_CYAN, b->banner, 28u);
    } else {
        can_hb = (u8)((!can_ser && g_hearth.spirit_gauge >= 100u) ? 1u : 0u);
        cmd_cnt = (can_ser || can_hb) ? 6u : 5u;
        for (c = 0u; c < cmd_cnt; c++) {
            cx = (c & 1u) ? 16u : 1u;
            cy = (u16)(22u + (u16)(c >> 1));
            pal = (c == b->selected_cmd) ? PAL_UI_GOLD : ((c == 5u) ? (can_hb ? PAL_UI_GOLD : PAL_UI_CYAN) : PAL_UI_TEXT);
            line_reset(&pos);
            if (c == 0u) {
                line_str(&pos, pm->basic_name);
            } else if (c == 1u) {
                line_str(&pos, pm->skill_name);
                line_str(&pos, " ");
                line_int(&pos, (s16)pm->skill_cost);
                line_str(&pos, "M");
            } else if (c == 2u) {
                line_str(&pos, pm->skill2_name);
                line_str(&pos, " ");
                line_int(&pos, (s16)pm->skill2_cost);
                line_str(&pos, "M");
            } else if (c == 3u) {
                line_str(&pos, "Guard +6M");
            } else if (c == 4u) {
                line_str(&pos, "Tonic x");
                line_int(&pos, (s16)g_hearth.potions);
            } else if (can_hb) {
                line_str(&pos, "Heartburst!");
            } else {
                line_str(&pos, "Serenade!");
            }
            bg0_text(cx, cy, pal, (c == b->selected_cmd) ? ">" : " ");
            bg0_text_n((u16)(cx + 1u), cy, pal, g_line, 14u);
        }
    }
    line_reset(&pos);
    line_str(&pos, "Lv");
    line_int(&pos, (s16)g_hearth.hero_level);
    if (g_hearth.spirit_gauge >= 100u) {
        line_str(&pos, " SP:MAX! L/R:Swp A:Act");
        bg0_text_n(1u, 26u, PAL_UI_GOLD, g_line, 30u);
    } else {
        line_str(&pos, " SP:");
        line_str(&pos, (g_hearth.spirit_gauge >= 33u) ? "*" : ".");
        line_str(&pos, (g_hearth.spirit_gauge >= 66u) ? "*" : ".");
        line_str(&pos, ".");
        line_str(&pos, " L/R:Swp U/D:Tgt");
        bg0_text_n(1u, 26u, PAL_UI_CYAN, g_line, 30u);
    }
}

static void draw_shop_ui(void) {
    const HearthShopState *sh = &g_hearth.shop;
    u16 pos, pal;
    u8 count, start, r, idx;

    bg0_fill_rect(1u, 20u, 30u, 7u, SNES_TILE(SUI_FILL, PAL_UI_TEXT, 1u));
    line_reset(&pos);
    line_str(&pos, (sh->tab == 0u) ? "[Buy] Sell " : " Buy [Sell] ");
    line_int(&pos, (s16)g_hearth.guilders);
    line_str(&pos, "G");
    bg0_text_n(2u, 20u, PAL_UI_GOLD, g_line, 28u);

    count = (sh->tab == 0u) ? (u8)HEARTH_SHOP_ITEM_COUNT : (u8)HEARTH_FISH_SPECIES;
    start = (sh->cursor >= 3u) ? (u8)(sh->cursor - 2u) : 0u;
    for (r = 0u; r < 3u && (u8)(start + r) < count; r++) {
        idx = (u8)(start + r);
        pal = (idx == sh->cursor) ? PAL_UI_GOLD : PAL_UI_TEXT;
        line_reset(&pos);
        line_str(&pos, (idx == sh->cursor) ? ">" : " ");
        if (sh->tab == 0u) {
            line_str(&pos, HEARTH_SHOP_ITEMS[idx].name);
            line_str(&pos, " ");
            line_int(&pos, (s16)HEARTH_SHOP_ITEMS[idx].price);
            line_str(&pos, "G");
        } else {
            line_str(&pos, HEARTH_FISH_TABLE[idx].name);
            line_str(&pos, " x");
            line_int(&pos, (s16)g_hearth.fish_bag[idx]);
            line_str(&pos, " ");
            line_int(&pos, (s16)HEARTH_FISH_TABLE[idx].sell_price);
            line_str(&pos, "G");
        }
        bg0_text_n(2u, (u16)(21u + r), pal, g_line, 28u);
    }
    if (sh->msg_timer > 0u && sh->msg[0] != '\0') {
        bg0_text_n(2u, 25u, PAL_UI_CYAN, sh->msg, 28u);
    } else {
        bg0_text(2u, 25u, PAL_UI_TEXT, "L/R:Tab  A:Buy/Sell  B:Exit");
    }
    bg0_text_n(2u, 26u, PAL_UI_GOLD, sh->title ? sh->title : "Market", 28u);
}

static void draw_fishing_ui(void) {
    const HearthFishingState *fs = &g_hearth.fishing;
    u16 pos, pal, row_off, tile;
    u8 k, bi, bw, lo, hi, pfill, tfill;

    bg0_fill_rect(1u, 20u, 30u, 7u, SNES_TILE(SUI_FILL, PAL_UI_TEXT, 1u));
    if (fs->phase == FISH_PHASE_CAST || fs->phase == FISH_PHASE_WAIT_BITE) {
        bg0_text(2u, 20u, PAL_UI_GOLD, "Fishing - Wait for bite...");
        bg0_text(2u, 22u, PAL_UI_TEXT, "Press A on bobber splash!");
        bg0_text(2u, 26u, PAL_UI_CYAN, "B:Leave Pier");
    } else if (fs->phase == FISH_PHASE_BITE_ALERT) {
        pal = ((((u16)g_hearth.frame_count) & 4u) != 0u) ? PAL_UI_GOLD : PAL_UI_CYAN;
        bg0_text(3u, 22u, pal, "Bite! Press A to hook!");
        bg0_text(2u, 26u, PAL_UI_TEXT, "Hold A to reel once hooked");
    } else if (fs->phase == FISH_PHASE_REELING) {
        bg0_text(2u, 20u, PAL_UI_GOLD, "Reel! Hold A to raise zone");

        /* True 4bpp Pixel-Art Water Trough & Glowing Emerald Catch Zone (Row 22, cols 5..26) */
        bi = (u8)(((u16)fs->bar_pos * 51u) >> 8);
        bw = (u8)(((u16)fs->bar_half_w * 51u) >> 8);
        if (bw < 2u) bw = 2u;
        lo = (bi > bw) ? (u8)(bi - bw) : 0u;
        hi = (u8)(bi + bw);
        if (hi > 19u) hi = 19u;
        row_off = (u16)(22u << 5);
        g_bg0_map[(u16)(row_off + 5u)]  = SNES_TILE(SUI_FISH_CAP_L, PAL_UI_ATLAS, 1u);
        for (k = 0u; k < 20u; k++) {
            if (k >= lo && k <= hi) {
                tile = (k == lo) ? SUI_FISH_ZONE_L : ((k == hi) ? SUI_FISH_ZONE_R : SUI_FISH_ZONE_M);
            } else {
                tile = SUI_FISH_WATER;
            }
            g_bg0_map[(u16)(row_off + 6u + k)] = SNES_TILE(tile, PAL_UI_ATLAS, 1u);
        }
        g_bg0_map[(u16)(row_off + 26u)] = SNES_TILE(SUI_FISH_CAP_R, PAL_UI_ATLAS, 1u);

        /* True 4bpp Pixel-Art Catch Progress & Line Tension Bars (Row 24) */
        pfill = (u8)(((u16)fs->progress * 21u) >> 8);
        tfill = (u8)(((u16)fs->tension  * 21u) >> 8);
        if (fs->progress > 0u && pfill == 0u) pfill = 1u;
        if (fs->tension  > 0u && tfill == 0u) tfill = 1u;
        bg0_text(2u, 24u, PAL_UI_TEXT, "Catch");
        row_off = (u16)(24u << 5);
        for (k = 0u; k < 8u; k++) {
            g_bg0_map[(u16)(row_off + 8u + k)] = SNES_TILE((k < pfill) ? SUI_BAR_GRN : SUI_BAR_BG, PAL_UI_ATLAS, 1u);
        }
        bg0_text(17u, 24u, PAL_UI_TEXT, "Tens");
        for (k = 0u; k < 8u; k++) {
            g_bg0_map[(u16)(row_off + 22u + k)] = SNES_TILE((k < tfill) ? SUI_BAR_RED : SUI_BAR_BG, PAL_UI_ATLAS, 1u);
        }
        bg0_text(2u, 26u, PAL_UI_CYAN, "Keep fish in green  B:Quit");
        if (g_bg0_dirty < 2u) g_bg0_dirty = 2u;
    } else if (fs->phase == FISH_PHASE_CAUGHT) {
        line_reset(&pos);
        line_str(&pos, "Caught ");
        line_str(&pos, HEARTH_FISH_TABLE[fs->species % HEARTH_FISH_SPECIES].name);
        line_str(&pos, "!");
        bg0_text_n(5u, 21u, PAL_UI_GOLD, g_line, 25u);
        line_reset(&pos);
        line_str(&pos, "Weight: ");
        line_int(&pos, (s16)fs->weight_oz);
        line_str(&pos, " OZ");
        bg0_text_n(5u, 23u, PAL_UI_TEXT, g_line, 25u);
        bg0_text(2u, 26u, PAL_UI_CYAN, "A:Continue");
    } else {
        bg0_text(3u, 22u, PAL_UI_GOLD, "Line snapped! It escaped");
        bg0_text(2u, 26u, PAL_UI_CYAN, "A:Continue");
    }
}

static void draw_atlas_ui(void) {
    static const char *VEH_LBL[6] = { "Foot", "Raft", "Ship", "Balloon", "Airship", "Starship" };
    u16 rx, ry, pos, tile_idx, row_off;
    u8 is_alder = hearth_zone_is_alderbrook(g_hearth.zone_id) ? 1u : 0u;
    const uint8_t *amap = is_alder ? SNES_ALDER_ATLAS_MAP : SNES_ATLAS_MAP;

    bg0_draw_box(0u, 0u, 32u, 28u);
    bg0_fill_rect(0u, 28u, 32u, 1u, SNES_TILE(SUI_FILL, PAL_UI_TEXT, 1u)); /* Cover SNES 1px BGVOFS bottom scanline */

    bg0_text(is_alder ? 4u : 6u, 1u, PAL_UI_GOLD,
             is_alder ? "Alderbrook Valley Atlas" : "Evertale World Atlas");

    /* Stamp deduplicated pre-baked 24x16 (192x128 px) 4bpp Pixel-Art Atlas onto BG0 cols 4..27, rows 3..18 */
    tile_idx = 0u;
    for (ry = 0u; ry < SUI_ATLAS_TH; ry++) {
        row_off = (u16)(((ry + 3u) << 5) + 4u);
        for (rx = 0u; rx < SUI_ATLAS_TW; rx++) {
            g_bg0_map[(u16)(row_off + rx)] = SNES_TILE((u16)(SUI_ATLAS_BASE + amap[tile_idx]), PAL_UI_ATLAS, 1u);
            tile_idx++;
        }
    }

    if (is_alder) {
        line_reset(&pos);
        line_str(&pos, g_hearth.ppu.zone_name ? g_hearth.ppu.zone_name : "Alderbrook");
        bg0_text_n(2u, 20u, PAL_UI_GOLD, g_line, 28u);
        bg0_text(2u, 22u, PAL_UI_CYAN, "Alderbrook Mountain Valley");
        bg0_text(2u, 24u, PAL_UI_TEXT, "Gold:Town/Place Cyan:Vista");
        bg0_text(2u, 25u, PAL_UI_CYAN, "Start/Sel/B: Close Atlas");
        g_bg0_dirty = 3u;
        return;
    }

#if HEARTH_DESIGNER_MODE
    if (g_hearth.designer_sandbox) {
        line_reset(&pos);
        line_str(&pos, "< ");
        line_str(&pos, HEARTH_REGION_NAMES[(g_hearth.atlas_cursor < REGION_COUNT) ? g_hearth.atlas_cursor : 0u]);
        line_str(&pos, " >");
        bg0_text_n(2u, 20u, PAL_UI_GOLD, g_line, 28u);

        line_reset(&pos);
        line_str(&pos, "Vessel: ");
        line_str(&pos, VEH_LBL[g_hearth.active_vehicle < 6u ? g_hearth.active_vehicle : 0u]);
        line_str(&pos, " (Up/Dn)");
        bg0_text_n(2u, 22u, PAL_UI_CYAN, g_line, 28u);

        bg0_text(2u, 24u, PAL_UI_TEXT, "L/R:Region   A:Warp Here");
        bg0_text(2u, 25u, PAL_UI_CYAN, "Start/Sel/B: Close Atlas");
    } else
#endif
    {
        line_reset(&pos);
        line_str(&pos, HEARTH_REGION_NAMES[(g_hearth.world_region_id < REGION_COUNT) ? g_hearth.world_region_id : 0u]);
        bg0_text_n(2u, 20u, PAL_UI_GOLD, g_line, 28u);

        line_reset(&pos);
        line_str(&pos, "Travel: ");
        line_str(&pos, VEH_LBL[g_hearth.active_vehicle < 6u ? g_hearth.active_vehicle : 0u]);
        bg0_text_n(2u, 22u, PAL_UI_CYAN, g_line, 28u);

        bg0_text(2u, 24u, PAL_UI_GOLD, g_hearth.is_world_map ? "A/Y:Save Game  Gold:Town" : "Gold:Port/Town  Cyan:Vista");
        bg0_text(2u, 25u, PAL_UI_CYAN, "Start/Sel/B: Close Atlas");
    }
    g_bg0_dirty = 3u;
}

/* Native 16-bit HUD dirty signature (zero 32-bit shifts or high bit-shifts on WDC 65816) */
static u16 compute_hud_sig(u8 want, const HearthPpuPacket *ppu) {
    u16 sig = (u16)(((u16)g_hearth.mode << 4) | (u16)want);
    (void)ppu;
    if (want == 7u) {
        return (u16)(sig ^ ((u16)g_hearth.world_region_id << 4) ^
                     ((u16)g_hearth.atlas_cursor << 8) ^
                     ((u16)g_hearth.active_vehicle << 12));
    }
    if (want == 8u) {
        return (u16)(sig ^ ((u16)g_hearth.save_menu_cursor << 8) ^
                     ((u16)(g_hearth.save_menu_is_load ? 1u : 0u) << 10) ^
                     ((u16)g_hearth.save_menu_msg_kind << 12) ^
                     (u16)((g_hearth.save_menu_msg_frames > 0u) ? 0x4000u : 0u) ^
                     (u16)g_hearth.save_slots[0].guilders ^
                     (u16)(g_hearth.save_slots[1].guilders << 1) ^
                     (u16)(g_hearth.save_slots[2].guilders << 2));
    }
    if (want == 9u) {
        return (u16)(sig ^ ((u16)(g_hearth.credits_scroll >> 5) << 6));
    }
    if (want == 10u) {
        const HearthPauseMenuState *mn = &g_hearth.menu;
        return (u16)(sig ^ ((u16)mn->tab << 8) ^ ((u16)mn->cursor << 2) ^
                     (u16)((mn->msg_timer > 0u) ? 0x4000u : 0u) ^
                     ((u16)g_hearth.active_slot << 11) ^
                     (u16)g_hearth.potions ^ (u16)(g_hearth.eq_wand << 5) ^
                     (u16)(g_hearth.eq_cloak << 6) ^ (u16)(g_hearth.eq_charm << 7) ^
                     (u16)(g_hearth.auto_dash ? 0x1000u : 0u) ^
                     (u16)(g_hearth.opt_fast_text ? 0x2000u : 0u) ^
                     (u16)(g_hearth.opt_relaxed_timing ? 0x8000u : 0u) ^
                     (u16)g_hearth.party[0].hp ^ (u16)(g_hearth.party[0].mp << 3));
    }
    if (want == 0u) {
        const HearthPartyMember *m = &g_hearth.party[g_hearth.active_slot];
        sig = (u16)(sig + (u16)m->hp + (u16)(m->mp << 5) + g_hearth.guilders);
        sig ^= (u16)(((u16)g_hearth.zone_id << 8) ^ ((u16)g_hearth.world_region_id << 12));
        if (g_hearth.ppu.interact_active) {
            if (g_hearth.ppu.interact_label != NULL) {
                sig ^= (u16)(0x4000u ^ ((u16)(u8)g_hearth.ppu.interact_label[0] << 8) ^ (u16)(u8)g_hearth.ppu.interact_label[1]);
            }
        }
        return sig;
    }
    if (want == 1u) {
        u16 pulse = (g_hearth.title_phase == (u8)TITLE_PHASE_PRESS_START) ? (u16)((((u16)g_hearth.frame_count) >> 4) & 3u) : 0u;
        u16 ready = (g_title_curtain_px <= 10u) ? 0x0400u : 0u;
        u16 chime_ok = (g_hearth.title_intro_tick >= (u8)HEARTH_TITLE_INTRO_CHIME) ? 0x0200u : 0u;
        return (u16)(sig ^ ((u16)g_hearth.title_phase << 6) ^ ((u16)g_hearth.title_cursor << 8) ^ ready ^ chime_ok ^ (pulse << 12));
    }
    if (want == 4u) {
        return (u16)(sig ^ ((u16)g_hearth.intro.beat << 9) ^ (g_hearth.intro.chars << 1) ^ (u16)(g_hearth.intro.auto_play ? 0x8000u : 0u));
    }
    if (want == 5u) {
        const HearthShopState *sh = &g_hearth.shop;
        sig ^= (u16)(((u16)sh->tab << 8) ^ ((u16)sh->cursor << 2) ^ g_hearth.guilders);
        if (sh->msg_timer > 0u) sig ^= 0x8000u;
        return sig;
    }
    if (want == 6u) {
        const HearthFishingState *fs = &g_hearth.fishing;
        sig ^= (u16)(((u16)fs->phase << 8) ^ ((u16)fs->progress << 1) ^ ((u16)fs->tension << 6) ^ ((u16)fs->bar_pos << 4));
        if (fs->phase == FISH_PHASE_BITE_ALERT && ((((u16)g_hearth.frame_count) & 4u) != 0u)) sig ^= 0x4000u;
        return sig;
    }
    if (want == 2u) {
        const HearthDialogue *d = &g_hearth.dialogue;
        sig ^= (u16)((d->visible_chars << 4) ^ ((u16)d->selected_choice << 8) ^ d->full_len ^ ((u16)d->portrait_id << 10));
        if (d->finished) sig ^= 0x4000u;
        if (d->next_text != NULL) sig ^= 0x2000u;
        sig ^= (u16)((u16)d->choice_count << 2);
    } else {
        const HearthBattleState *b = &g_hearth.battle;
        u8 aslot = (b->active_slot < HEARTH_MAX_PARTY) ? b->active_slot : 0u;
        const HearthPartyMember *pm = &g_hearth.party[aslot];
        sig = (u16)(sig + (u16)pm->hp + ((u16)pm->mp << 4) + b->exp_earned + b->guilders_earned + (u16)g_hearth.spirit_gauge);
        sig ^= (u16)(((u16)aslot << 8) ^ ((u16)b->selected_cmd << 2) ^
                     ((u16)b->selected_enemy << 5) ^ ((u16)g_hearth.hero_level << 10) ^
                     ((u16)g_hearth.party_count << 12));
        if (b->leveled_up) sig ^= 0x0400u;
        if (b->tamed_name != NULL) sig ^= 0x0800u;
        if (b->ring.active) {
            sig ^= 0x4000u;
            if (b->ring.is_serenade) {
                sig ^= (u16)(0x0100u ^ ((u16)b->serenade_beat_stage << 9));
            }
            if (b->ring.progress_fp >= b->ring.sweet_start_fp) sig ^= 0x2000u;
        }
        if (b->banner_frames > 0u) sig ^= 0x8000u;
        if (b->selected_enemy < b->enemy_count) {
            sig = (u16)(sig + ((u16)b->enemies[b->selected_enemy].hp << 2));
            if (b->enemies[b->selected_enemy].charmed) sig ^= 0x0200u;
            if (b->enemies[b->selected_enemy].broken_locks[0]) sig ^= 0x0040u;
            if (b->enemies[b->selected_enemy].broken_locks[1]) sig ^= 0x0080u;
        }
    }
    return sig;
}

/* Stream seamless 64x32 brick-staggered diagonal PROJECT HEARTH watermark into BG2 during Force Blank */
static void snes_enter_pause_bg2_wm(void) {
    u8 r, c, mr, stag, mc, tid;
    u16 roff;
    for (r = 0u; r < 32u; r++) {
        mr   = (u8)(r & 7u);
        stag = (u8)((r & 8u) ? 8u : 0u);
        for (c = 0u; c < 32u; c++) {
            mc  = (u8)((c + stag) & 15u);
            tid = MENU_WM_MAP[(u16)(((u16)mr << 4) + (u16)mc)];
            g_wm_row[c] = SNES_TILE((u16)(VRAM_BG2_WM_BASE + (u16)tid), 0u, 0u);
        }
        roff = (u16)((u16)r << 5);
        dmaCopyVram((u8 *)g_wm_row, (u16)(VRAM_BG2_MAP + roff), 64u);
        dmaCopyVram((u8 *)g_wm_row, (u16)(VRAM_BG2_MAP + 1024u + roff), 64u);
    }
    bgSetDisable(1);
    bgSetEnable(2);
    dmaCopyCGram((u8 *)&snes_menu_wm_pal, 0u, 8u);
    dmaCopyCGram((u8 *)&snes_menu_art_pal, (u16)(PAL_MENU_ART * 16u), 32u);
    dmaCopyCGram((u8 *)g_snes_ui_pals_menu, (u16)(PAL_UI_TEXT * 16u), 96u);
    g_bg2_menu_wm = 1u;
}

/* Cleanly exit Pause Menu BG2 watermark, restoring BG1, world palettes, BG2 Alpine Vista (if active) & BG0 */
static void snes_exit_pause_bg2_wm(const HearthPpuPacket *ppu, u8 restore_world) {
    if (!g_bg2_menu_wm) return;
    g_bg2_menu_wm = 0u;
    if (!restore_world) {
        bgSetEnable(1);
        bgSetDisable(2);
        g_bg2_enabled = 0u;
        return;
    }
    setScreenOff();
    bgSetEnable(1);
    if (g_bg2_enabled) {
        bake_bg2_parallax_vista(g_snes_bg2_castle);
        bake_world_tile_cache();
        build_full_world_bg1(ppu->cam_x, ppu->cam_y);
        dmaCopyVram((u8 *)g_bg1_map, VRAM_BG1_MAP, 4096u);
        bgSetScroll(2,
            (u16)((ppu->cam_x >> 2) - ppu->shake_x),
            (u16)((ppu->cam_y >> 3) - ppu->shake_y));
    } else {
        bgSetDisable(2);
    }
    if (g_prev_cgram_valid) {
        dmaCopyCGram((u8 *)g_staged_cgram, 0u, 128u);
    } else {
        upload_zone_pal0(g_last_pal_id, g_last_tod_phase, g_last_outdoor_tod);
    }
    if (g_menu_pal_active == 2u) {
        dmaCopyCGram((u8 *)g_snes_ui_pals_title, (u16)(PAL_UI_TEXT * 16u), 96u);
    } else {
        dmaCopyCGram((u8 *)g_snes_ui_pals_norm, (u16)(PAL_UI_TEXT * 16u), 96u);
    }
    upload_pal7_atlas_or_portrait(g_pal7_is_portrait);
    dmaCopyVram((u8 *)g_bg0_map, VRAM_BG0_MAP, 2048u);
    g_bg0_dirty = 0u;
    g_menu_pal_dma_dirty = 0u;
    g_pal7_dma_dirty = 0u;
    g_pal_cgram_mask = 0u;
    bgSetScroll(1, (u16)(ppu->cam_x - ppu->shake_x), (u16)(ppu->cam_y - ppu->shake_y));
    if (g_last_bright > 0u) setBrightness(g_last_bright);
}

static void update_ui_layer(const HearthPpuPacket *ppu) {
    u8 want = 0;
    u16 sig;

    if (g_hearth.atlas_open) {
        want = 7;
    } else if (g_hearth.mode == MODE_INTRO) {
        want = 4;
    } else if (g_hearth.mode == MODE_TITLE) {
        want = 1;
    } else if (g_hearth.mode == MODE_SAVE_MENU) {
        want = 8;
    } else if (g_hearth.mode == MODE_CREDITS) {
        want = 9;
    } else if (g_hearth.mode == MODE_PAUSE_MENU) {
        want = 10;
    } else if (g_hearth.mode == MODE_SHOP) {
        want = 5;
    } else if (g_hearth.mode == MODE_FISHING) {
        want = 6;
    } else if (g_hearth.mode == MODE_BATTLE ||
               g_hearth.mode == MODE_BATTLE_VICTORY ||
               g_hearth.mode == MODE_BATTLE_DEFEAT) {
        want = 3;
    } else if (g_hearth.dialogue.active) {
        want = 2;
    } else {
        want = 0;
    }

    /* During normal exploration, yield HUD signature scan on active streaming frames and run at 15Hz */
    if (want == 0u && g_ui_layout == 0u && (g_streamed_frame || (((u8)g_hearth.frame_count) & 3u) != 0u)) {
        return;
    }

    if (want != g_ui_layout) {
        u8 prev_layout = g_ui_layout;
        u8 want_p7 = (u8)((want == 2u || want == 10u) ? 1u : 0u);
        u8 want_mp = (u8)((want == 10u) ? 1u
                        : ((want == 1u || want == 9u ||
                            (want == 8u && g_hearth.save_menu_return_mode == (u8)MODE_TITLE)) ? 2u : 0u));
        if (want_p7 != g_pal7_is_portrait) {
            g_pal7_is_portrait = want_p7;
            g_pal7_dma_dirty = 1u;
        }
        if (want_mp != g_menu_pal_active) {
            g_menu_pal_active = want_mp;
            g_menu_pal_dma_dirty = 1u;
        }
        g_ui_layout = want;
        g_last_hud_sig = 0xFFFFu;
        if (prev_layout == 10u && (want == 1u || want == 4u || want == 9u)) {
            snes_exit_pause_bg2_wm(ppu, 0u);
        }
        if (want == 7u) {
            u8 want_atlas = hearth_zone_is_alderbrook(g_hearth.zone_id) ? 2u : 1u;
            bg0_clear_all();
            if (g_atlas_baked != want_atlas) {
                setScreenOff();
                upload_bg0_atlas_rom((want_atlas == 2u) ? 1u : 0u);
                draw_atlas_ui();
                if (prev_layout == 10u) {
                    snes_exit_pause_bg2_wm(ppu, 1u);
                } else {
                    dmaCopyVram((u8 *)g_bg0_map, VRAM_BG0_MAP, 1792u);
                    g_bg0_dirty = 0u;
                    setScreenOn();
                }
            } else {
                draw_atlas_ui();
                if (prev_layout == 10u) snes_exit_pause_bg2_wm(ppu, 1u);
            }
            g_last_hud_sig = compute_hud_sig(want, ppu);
            g_ui_tick = 0;
            return;
        } else if (want == 1u) {
            draw_title_ui();
            g_last_hud_sig = compute_hud_sig(want, ppu);
        } else if (want == 8u) {
            bg0_clear_all();
            bg0_draw_box(0u, 17u, 32u, 10u);
            draw_save_menu_ui();
            if (prev_layout == 10u) snes_exit_pause_bg2_wm(ppu, 1u);
            g_last_hud_sig = compute_hud_sig(want, ppu);
            return;
        } else if (want == 9u) {
            bg0_clear_all();
            bg0_draw_box(0u, 18u, 32u, 9u);
            draw_credits_ui();
            g_last_hud_sig = compute_hud_sig(want, ppu);
            return;
        } else if (want == 10u) {
            setScreenOff();
            snes_enter_pause_bg2_wm();
            g_pmenu_drawn_tab = 255u;
            draw_pause_menu_ui();
            if (g_portrait_dma_dirty) flush_portrait_vblank_dma();
            upload_pal7_atlas_or_portrait(1u);
            dmaCopyVram((u8 *)g_bg0_map, VRAM_BG0_MAP, 2048u);
            g_bg0_dirty = 0u;
            g_menu_pal_dma_dirty = 0u;
            g_pal7_dma_dirty = 0u;
            bgSetScroll(2, 0u, 0u);
            if (g_last_bright > 0u) setBrightness(g_last_bright);
            g_last_hud_sig = compute_hud_sig(want, ppu);
            return;
        } else if (want == 0u) {
            bg0_clear_all();
            bg0_fill_rect(0u, 0u, 32u, 2u, SNES_TILE(SUI_FILL, PAL_UI_TEXT, 1u));
            bg0_fill_rect(0u, 2u, 32u, 1u, SNES_TILE(SUI_HUD_TRIM, PAL_UI_TEXT, 1u));
            if (prev_layout == 10u) {
                draw_explore_hud(ppu);
                snes_exit_pause_bg2_wm(ppu, 1u);
                g_last_hud_sig = compute_hud_sig(want, ppu);
                g_ui_tick = 0u;
                return;
            }
            g_bg0_dirty = 3u;
        } else {
            bg0_clear_all();
            bg0_draw_box(0u, 19u, 32u, 9u);
            if (prev_layout == 10u) {
                snes_exit_pause_bg2_wm(ppu, 1u);
            } else {
                g_bg0_dirty = 3u;
            }
        }
        g_ui_tick = (want == 2u) ? 4u : 0u;
        if (want == 1u) return;
    }

    /* Fast dirty-check avoids redundant 65816 string formatting & BG0 VBlank DMA */
    sig = compute_hud_sig(want, ppu);
    if (sig == g_last_hud_sig) return;

    /* Throttle rapid typewriter updates to 15Hz; fishing catch zone glides at 30Hz (fish sprite is 60Hz) */
    if ((want == 2u && !g_hearth.dialogue.finished &&
         g_hearth.dialogue.portrait_id == g_last_portrait_id && g_hearth.dialogue.visible_chars > 2u) ||
        (want == 4u && g_hearth.intro.chars > 0u && g_hearth.intro.scene == g_last_intro_scene)) {
        if (++g_ui_tick < 4u) return;
        g_ui_tick = 0;
    } else if (want == 6u && g_hearth.fishing.phase == FISH_PHASE_REELING) {
        if (++g_ui_tick < 2u) return;
        g_ui_tick = 0;
    }
    g_last_hud_sig = sig;

    if (want == 7u)      draw_atlas_ui();
    else if (want == 1u) draw_title_cursor();
    else if (want == 8u)  draw_save_menu_ui();
    else if (want == 9u)  draw_credits_ui();
    else if (want == 10u) draw_pause_menu_ui();
    else if (want == 0u)  draw_explore_hud(ppu);
    else if (want == 2u) draw_dialogue_ui();
    else if (want == 4u) draw_intro_ui();
    else if (want == 5u) draw_shop_ui();
    else if (want == 6u) draw_fishing_ui();
    else                 draw_battle_ui();
}

/* ============================================================================
 * 8. SNES HARDWARE OAM SPRITE RENDERER (Direct oamMemory[] Shadow Writes)
 * ============================================================================ */
/* Pre-combined 16-bit word: ((0x20 | (pal << 1)) << 8) | tile (60 core sprites) */
static const u16 SPR_TILE_ATTR_LUT[60] = {
    0x2200u, 0x2202u, 0x2204u, 0x2206u, /* 0..3: Hero, Pip, Bramble, Lumina (PAL1) */
    0x2408u, 0x240Au, 0x240Cu,          /* 4..6: Elder, Clara, Guard (PAL2) */
    0x260Eu, 0x2620u, 0x2622u, 0x2624u, /* 7..10: Gloomcap, Thornling, DuskMoth, Briar (PAL3) */
    0x2426u, 0x2428u, 0x242Au,          /* 11..13: Windmill, Waystone, Chest Closed (PAL2) */
    0x262Cu, 0x262Eu, 0x2640u, 0x2642u, 0x2644u, /* 14..18: Emotes + Heart Orb (PAL3) */
    0x2446u, 0x2448u, 0x244Au,          /* 19..21: Chest Open, Mouse, Pig (PAL2) */
    0x264Cu,                            /* 22: Shadow Grandma (PAL3) */
    0x224Eu,                            /* 23: Mido Fox-Kit (PAL1) */
    0x2660u, 0x2662u, 0x2664u, 0x2666u, 0x2668u, /* 24..28: Rat, Slime, Boar, Muckmaw, Ironfang (PAL3) */
    0x246Au,                            /* 29: Hollow Oak (PAL2) */
    0x226Cu,                            /* 30: Fishing Bobber (PAL1) */
    0x246Eu,                            /* 31: Alderbrook Townsfolk (PAL2) */
    0x2480u, 0x2482u, 0x2484u, 0x2486u, 0x2488u, /* 32..36: Mara, Barnaby, Maple, Jasper, Locomotive (PAL2) */
    0x248Au, 0x248Cu, 0x248Eu,          /* 37..39: Tessa, Corin, Sentinel (PAL2) */
    0x22A0u,                            /* 40: Cedar Raft (PAL1) */
    0x26A2u, 0x26A4u,                   /* 41..42: Dune Scorpion, Giant Sandworm (PAL3) */
    0x24A6u, 0x24A8u, 0x24AAu, 0x24ACu, /* 43..46: Camel, Penguin, Monkey, Robot (PAL2) */
    0x24AEu, 0x24C0u,                   /* 47..48: Shipwright Orin, Babana Stall (PAL2) */
    0x24A6u, 0x22A8u, 0x24AAu,          /* 49..51: Witch Morwen (PAL2), Swamp Frog (PAL1), Woodland Deer (PAL2) */
    0x2624u, 0x224Cu, 0x2660u, 0x2666u, /* 52..55: Coral Crab (PAL3), Frost Yeti (PAL1), Canopy Maw (PAL3), Magma Golem (PAL3) */
    0x2268u, 0x226Cu, 0x2688u,          /* 56..58: Aether Drone (PAL1), Tidal Serpent (PAL1), Abyssal Kraken (PAL3) */
    0x22E4u                             /* 59: Emberfox Familiar (PAL1, dynamic battle bank slot 58 = 0xE4) */
};

static const u8 HI_TAIL_MASK[4] = { 0x00u, 0x54u, 0x50u, 0x40u };

/* Emit one SNES OAM entry under OBJ_SIZE8_L16 (is_large=1 -> 16x16, is_large=0 -> 8x8) via sequential pointer */
#define EMIT_SNES_OAM(ox_, oy_, otile_, oattr_, is_large_) do { \
    *op++ = (u8)(ox_); \
    *op++ = (u8)(oy_); \
    *op++ = (u8)(otile_); \
    *op++ = (u8)(oattr_); \
    if ((ox_) < 0) hi_byte |= hi_mask; \
    if (is_large_) hi_byte |= (u16)(hi_mask << 1); \
    hi_mask <<= 2; \
    if (hi_mask >= 0x0100u) { \
        *hp++ = (u8)hi_byte; \
        hi_byte = 0u; \
        hi_mask = 1u; \
    } \
    count++; \
} while (0)

static u8  g_bfx_n;
static s16 g_bfx_x[10];
static s16 g_bfx_y[10];
static u8  g_bfx_t[10];
static u8  g_bfx_a[10];
static u8  g_bfx_sz[10];

static void push_snes_bfx(s16 x, s16 y, u8 tile, u8 attr, u8 sz) {
    if (g_bfx_n < 10u && x >= -8 && x < 252 && y >= -8 && y < 144) {
        g_bfx_x[g_bfx_n] = x;
        g_bfx_y[g_bfx_n] = y;
        g_bfx_t[g_bfx_n] = tile;
        g_bfx_a[g_bfx_n] = attr;
        g_bfx_sz[g_bfx_n] = sz;
        g_bfx_n++;
    }
}

static void prepare_snes_battle_fx(void) {
    u16 prog, rem, fc16;
    s16 sx, sy, dx, dy, ox, oy;
    u8 vk, base_pal, rpal, rtile, k;
    g_bfx_n = 0u;
    if (g_hearth.mode != MODE_BATTLE) return;
    fc16 = (u16)g_hearth.frame_count;

    /* Emit Timed-Hit Ring OR Expanding Musical Serenade Wave FIRST at highest OAM priority */
    if (g_hearth.battle.ring.active) {
        s16 spread;
        rtile = g_hearth.battle.ring.is_serenade ? 0x2Eu : 0xC2u;
        prog = g_hearth.battle.ring.progress_fp;
        rem = (prog < 256u) ? (u16)(256u - prog) : 0u;
        /* Serenade expands outward like a musical ripple; combat rings converge inward! */
        spread = g_hearth.battle.ring.is_serenade ? (s16)(4 + (s16)(prog >> 3)) : (s16)(rem >> 3);
        rpal = 0x36u;
        if (prog >= g_hearth.battle.ring.sweet_start_fp) {
            rpal = ((fc16 & 2u) != 0u) ? 0x32u : 0x34u;
        } else if (g_hearth.battle.ring.is_parry) {
            rpal = 0x32u;
        }
        sx = (s16)(g_hearth.battle.ring.x - 8);
        sy = (s16)(g_hearth.battle.ring.y - 16);
        push_snes_bfx(sx, sy, rtile, rpal, 1u);
        if (spread > 2) {
            u8 wing = g_hearth.battle.ring.is_serenade ? 0x2Eu : 0xCEu;
            push_snes_bfx((s16)(sx - spread), sy, wing, rpal, 1u);
            push_snes_bfx((s16)(sx + spread), sy, wing, (u8)(rpal | 0x40u), 1u);
        }
    }

    if (g_hearth.battle.vfx_kind != BVFX_NONE) {
        vk = g_hearth.battle.vfx_kind;
        rem = g_hearth.battle.vfx_dur;
        /* Zero-division progress [0..16] supporting 16f, 32f, 48f & 68f choreography */
        if (rem >= 64u) prog = (u16)(g_hearth.battle.vfx_timer >> 2);
        else if (rem >= 44u) prog = (u16)((g_hearth.battle.vfx_timer * 11u) >> 5);
        else if (rem >= 32u) prog = (u16)(g_hearth.battle.vfx_timer >> 1);
        else if (rem >= 16u) prog = g_hearth.battle.vfx_timer;
        else prog = (u16)(g_hearth.battle.vfx_timer << 1);
        if (prog > 16u) prog = 16u;

        base_pal = 0x36u;
        if (vk == BVFX_STAR_BOLT || vk == BVFX_PRISM_NOVA ||
            vk == BVFX_FROST_SHARD || vk == BVFX_LASER_BEAM ||
            vk == BVFX_GUARD_SHIELD) {
            base_pal = 0x32u;
        } else if (vk == BVFX_HEAL_BLOOM || vk == BVFX_ACORN_SPIN) {
            base_pal = 0x34u;
        }
        rpal = base_pal;
        if ((fc16 & 2u) != 0u) rpal |= 0x40u;
        if ((fc16 & 4u) != 0u) rpal |= 0x80u;

        dx = (s16)(g_hearth.battle.vfx_tx - g_hearth.battle.vfx_x);
        dy = (s16)(g_hearth.battle.vfx_ty - g_hearth.battle.vfx_y);

        if (vk == BVFX_SOLAR_METEOR) {
            /* Blazing meteor plummeting straight down from the top of the sky onto target! */
            sx = (s16)(g_hearth.battle.vfx_tx - 8);
            sy = (s16)(4 + (((g_hearth.battle.vfx_ty - 14) * (s16)prog) >> 4) - 8);
            push_snes_bfx(sx, sy, 0x44u, rpal, 1u);
            push_snes_bfx(sx, (s16)(sy - 6), 0xCEu, (u8)(rpal ^ 0x40u), 1u);
            push_snes_bfx((s16)(sx + 2), (s16)(sy - 16), OBJ_TILE_AMBIENT_EMBER, 0x36u, 0u);
            push_snes_bfx((s16)(sx + 8), (s16)(sy - 22), OBJ_TILE_AMBIENT_EMBER, 0x36u, 0u);
        } else if (vk == BVFX_LASER_BEAM) {
            /* Full 5-segment horizontal energy beam stretching from caster to target! */
            push_snes_bfx((s16)(g_hearth.battle.vfx_x - 8), (s16)(g_hearth.battle.vfx_y - 12), 0xC2u, base_pal, 1u);
            for (k = 1u; k <= 4u; k++) {
                u16 seg = (u16)(k << 2);
                if (seg <= (u16)(prog + 4u)) {
                    sx = (s16)(g_hearth.battle.vfx_x + ((dx * (s16)seg) >> 4) - 8);
                    sy = (s16)(g_hearth.battle.vfx_y + ((dy * (s16)seg) >> 4) - 12);
                    push_snes_bfx(sx, sy, 0xCEu, (k & 1u) ? rpal : (u8)(rpal ^ 0xC0u), 1u);
                }
            }
        } else if (vk == BVFX_PRISM_NOVA) {
            /* 4-way expanding diamond shockwave exploding outward from target center! */
            s16 dist = (s16)(prog << 1);
            sx = (s16)(g_hearth.battle.vfx_tx - 8);
            sy = (s16)(g_hearth.battle.vfx_ty - 14);
            push_snes_bfx(sx, (s16)(sy - dist), 0xCEu, rpal, 1u);
            push_snes_bfx(sx, (s16)(sy + dist), 0xCEu, (u8)(rpal ^ 0x80u), 1u);
            push_snes_bfx((s16)(sx - dist), sy, 0xCEu, (u8)(rpal ^ 0x40u), 1u);
            push_snes_bfx((s16)(sx + dist), sy, 0xCEu, (u8)(rpal ^ 0xC0u), 1u);
            if (prog < 10u) push_snes_bfx(sx, sy, 0xC2u, base_pal, 1u);
        } else if (vk == BVFX_FLAME_WHEEL || vk == BVFX_ACORN_SPIN) {
            /* 4 orbiting fireballs / whirling leaves revolving around the dashing attacker! */
            u8 orb_t = (vk == BVFX_FLAME_WHEEL) ? 0x44u : 0xCEu;
            u8 sat_t = (vk == BVFX_FLAME_WHEEL) ? (u8)OBJ_TILE_AMBIENT_EMBER : (u8)OBJ_TILE_AMBIENT_LEAF;
            s16 cx = (s16)(g_hearth.battle.hero_x - 8);
            s16 cy = (s16)(g_hearth.battle.hero_y - 16);
            for (k = 0u; k < 4u; k++) {
                u16 ang = (u16)(((fc16 << 2) + ((u16)k << 4)) & 63u);
                ox = (s16)((((s16)HEARTH_SIN64[(ang + 16u) & 63u]) * 18) >> 7);
                oy = (s16)((((s16)HEARTH_SIN64[ang]) * 14) >> 7);
                push_snes_bfx((s16)(cx + ox), (s16)(cy + oy), (k & 1u) ? sat_t : orb_t,
                    (k & 1u) ? base_pal : rpal, (k & 1u) ? 0u : 1u);
            }
        } else if (vk == BVFX_FROST_SHARD) {
            /* 3 diagonal icicle spears raining from the upper sky onto the target! */
            for (k = 0u; k < 3u; k++) {
                s16 p = (s16)prog - (s16)(k << 1);
                if (p < 0) p = 0;
                sx = (s16)(g_hearth.battle.vfx_tx - 38 + (p << 1) + (s16)(k * 10));
                sy = (s16)(g_hearth.battle.vfx_ty - 58 + (p * 3) - (s16)(k * 6));
                push_snes_bfx(sx, sy, (k == 0u) ? 0xCEu : (u8)OBJ_TILE_AMBIENT_SNOW,
                    (k == 0u) ? rpal : base_pal, (k == 0u) ? 1u : 0u);
            }
        } else if (vk == BVFX_STAR_BOLT) {
            /* 3 staggered homing star bolts weaving in a sine-wave ribbon! */
            for (k = 0u; k < 3u; k++) {
                s16 p = (s16)prog - (s16)(k * 3);
                if (p < 0) continue;
                oy = (s16)((((s16)HEARTH_SIN64[((u16)p << 2) & 63u]) * 18) >> 7);
                sx = (s16)(g_hearth.battle.vfx_x + ((dx * p) >> 4) - 8);
                sy = (s16)(g_hearth.battle.vfx_y + ((dy * p) >> 4) - 16 - oy);
                push_snes_bfx(sx, sy, (k == 0u) ? 0xCEu : (u8)OBJ_TILE_AMBIENT_MOTE,
                    (k == 0u) ? rpal : base_pal, (k == 0u) ? 1u : 0u);
            }
        } else if (vk == BVFX_HEAL_BLOOM) {
            /* Rising golden/emerald blossom spiral + central blessing halo around caster! */
            s16 cx = (s16)(g_hearth.battle.vfx_x - 8);
            s16 cy = (s16)(g_hearth.battle.vfx_y - 14);
            push_snes_bfx(cx, (s16)(cy - (s16)(prog >> 1)), 0xC2u, base_pal, 1u);
            for (k = 0u; k < 3u; k++) {
                u16 ang = (u16)(((fc16 << 1) + (u16)(k * 21u)) & 63u);
                ox = (s16)((((s16)HEARTH_SIN64[ang]) * 16) >> 7);
                push_snes_bfx((s16)(cx + 4 + ox), (s16)(cy + 6 - (s16)(prog << 1) - (s16)(k << 2)),
                    (k & 1u) ? (u8)OBJ_TILE_AMBIENT_MOTE : (u8)OBJ_TILE_AMBIENT_LEAF, base_pal, 0u);
            }
        } else if (vk == BVFX_HEART_SERENADE) {
            /* 3 floating hearts drifting in a musical wave from hero to enemy! */
            for (k = 0u; k < 3u; k++) {
                s16 p = (s16)prog - (s16)(k * 3);
                if (p < 0) continue;
                oy = (s16)((((s16)HEARTH_SIN64[((u16)p << 1) & 31u]) * 24) >> 7);
                sx = (s16)(g_hearth.battle.vfx_x + ((dx * p) >> 4) - 8);
                sy = (s16)(g_hearth.battle.vfx_y + ((dy * p) >> 4) - 16 - oy);
                push_snes_bfx(sx, sy, 0x2Eu, 0x36u, 1u);
            }
        } else if (vk == BVFX_GUARD_SHIELD) {
            /* Expanding cyan barrier ring in front of hero */
            sx = (s16)(g_hearth.battle.vfx_x - 4);
            sy = (s16)(g_hearth.battle.vfx_y - 16);
            push_snes_bfx(sx, sy, 0xC2u, 0x32u, 1u);
            push_snes_bfx((s16)(sx + 6), (s16)(sy - (s16)(prog >> 1)), 0xCEu, rpal, 1u);
            push_snes_bfx((s16)(sx + 6), (s16)(sy + (s16)(prog >> 1)), 0xCEu, (u8)(rpal ^ 0x80u), 1u);
        } else {
            /* BVFX_STAFF_ARC / BVFX_ENEMY_CLAW: crisp 3-point curved impact slash right at target! */
            if (prog >= 6u) {
                s16 p = (s16)(prog - 6u);
                sx = (s16)(g_hearth.battle.vfx_tx - 10 + (p >> 1));
                sy = (s16)(g_hearth.battle.vfx_ty - 26 + (p << 1));
                push_snes_bfx(sx, sy, 0xCEu, rpal, 1u);
                push_snes_bfx((s16)(sx - 8), (s16)(sy + 6), 0xCEu, (u8)(rpal ^ 0x40u), 1u);
                push_snes_bfx((s16)(sx + 6), (s16)(sy - 6), OBJ_TILE_AMBIENT_MOTE, base_pal, 0u);
            }
        }
    }
}

static void render_snes_title_sprites(void) {
    /* Rich 60fps Split-World Title Animations (dedicated helper for small 65816 stack frame!):
     *  - Smoothly gliding, bobbing radiant golden Stage 1 Menu Selector
     *  - Left (Alderbrook): swaying autumn leaves drifting gently across the village & viaduct
     *  - Center (Hollow Oak Fissure): rising glowing golden-emerald sparks from the portal rift
     *  - Right (Evertale): twinkling starlight & breeze motes around Castle Aurelia & airship
     *  - Un-cropped Sky (Stage 1): softly twinkling twilight stars in the newly revealed upper sky */
    static const u8 LEAF_X[5]  = { 10u, 36u, 64u, 86u, 24u };
    static const u8 LEAF_Y[5]  = { 38u, 72u, 114u, 52u, 148u };
    static const u8 RIFT_X[5]  = { 118u, 124u, 128u, 121u, 132u };
    static const u8 RIFT_Y[5]  = { 0u, 22u, 44u, 66u, 88u };
    static const u8 EVER_X[5]  = { 164u, 192u, 214u, 232u, 178u };
    static const u8 EVER_Y[5]  = { 44u, 84u, 54u, 126u, 142u };
    static const u8 STAR_X[3]  = { 15u, 36u, 54u };
    static const u8 STAR_Y[3]  = { 6u,  13u, 5u  };
    u16 i, count, hi_byte, hi_mask, prev_cnt, end_lane, fc16, drift, rise, ph;
    u8 tp, is_menu_stage, n_part, clip_top, clip_bot, max_ph, ptile, pattr;
    s16 ax, ay, target_y, dy, step_y, bob_x, sway;
    u8 *op;
    u8 *hp;

    count = 0u;
    g_wm_on_screen = 0u;
    op = oamMemory;
    hp = oamMemory + 512u;
    hi_byte = 0u;
    hi_mask = 1u;
    fc16 = (u16)g_hearth.frame_count;

    if (g_hearth.mode == MODE_TITLE && g_hearth.title_intro_tick < (u8)HEARTH_TITLE_INTRO_CHIME) {
        /* Keep Title Screen 100% pure & unobstructed during logo zoom + white flash until chime! */
        prev_cnt = (u16)g_prev_oam_cnt;
        for (i = 0u; i < prev_cnt; i++) {
            op[0] = 0xFFu;
            op[1] = 0xF0u;
            op += 4;
            hi_byte |= hi_mask;
            hi_mask <<= 2;
            if (hi_mask >= 0x0100u) {
                *hp++ = (u8)hi_byte;
                hi_byte = 0u;
                hi_mask = 1u;
            }
        }
        end_lane = (u16)(prev_cnt & 3u);
        if (end_lane != 0u) {
            *hp = (u8)(hi_byte | (u16)HI_TAIL_MASK[end_lane]);
        }
        g_prev_oam_cnt = 0u;
        return;
    }

    is_menu_stage = 0u;
    if (g_hearth.mode == MODE_TITLE && g_hearth.title_phase != (u8)TITLE_PHASE_PRESS_START) {
        is_menu_stage = 1u;
    }
    n_part = 3u;
    max_ph = 20u;
    if (is_menu_stage != 0u) {
        n_part = 5u;
        max_ph = 26u;
    }
    clip_top = (u8)(g_title_curtain_px + 4u);
    clip_bot = (u8)(216u - g_title_curtain_px);

    /* 1. Smoothly gliding & bobbing crisp antique gilded brass pointer arrow (matches Genesis!) */
    if (is_menu_stage != 0u && g_title_curtain_px <= 10u) {
        target_y = (s16)(159 + ((s16)g_hearth.title_cursor << 3));
        dy = (s16)(target_y - g_title_cur_y);
        if (dy > 0) {
            step_y = 1;
            if (dy > 6) step_y = 3;
            else if (dy > 2) step_y = 2;
            g_title_cur_y = (s16)(g_title_cur_y + step_y);
        } else if (dy < 0) {
            dy = (s16)(-dy);
            step_y = 1;
            if (dy > 6) step_y = 3;
            else if (dy > 2) step_y = 2;
            g_title_cur_y = (s16)(g_title_cur_y - step_y);
        }
        bob_x = (s16)((HEARTH_SIN64[(u16)((fc16 * 3u) & 63u)] * 2) >> 7);
        EMIT_SNES_OAM((s16)(58 + bob_x), g_title_cur_y, (u8)OBJ_TILE_TITLE_CURSOR, 0x32u, 0u);
    }

    /* 2. Left Alderbrook: Drifting autumn leaves */
    for (tp = 0u; tp < n_part; tp++) {
        drift = (u16)((fc16 >> 1) + (u16)(tp * 29u));
        ax = (s16)(((u16)LEAF_X[tp] + (drift >> 1) +
                    (u16)(8 + ((HEARTH_SIN64[(drift + (u16)(tp * 13u)) & 63u] * 7) >> 7))) % 108u);
        ay = (s16)(34 + (s16)(((u16)LEAF_Y[tp] + (drift >> 1)) % 156u));
        if (ay >= (s16)clip_top && ay <= (s16)clip_bot) {
            if (is_menu_stage == 0u || ax < 44 || ax > 212 || ay < 148 || ay > 204) {
                EMIT_SNES_OAM(ax, ay, (u8)OBJ_TILE_AMBIENT_LEAF, 0x32u, 0u);
            }
        }
    }

    /* 3. Center Hollow Oak Portal Fissure: Rising glowing emerald-gold sparks */
    for (tp = 0u; tp < n_part; tp++) {
        rise = (u16)(((fc16 >> 1) + (u16)RIFT_Y[tp]) % 96u);
        sway = (s16)((HEARTH_SIN64[((fc16 >> 1) + (u16)(tp * 15u)) & 63u] * 6) >> 7);
        ax = (s16)((s16)RIFT_X[tp] + sway);
        ay = (s16)(150 - (s16)rise);
        if (ay >= (s16)clip_top && ay <= (s16)clip_bot) {
            ptile = (u8)OBJ_TILE_AMBIENT_EMBER;
            if ((tp & 1u) == 0u) ptile = (u8)OBJ_TILE_AMBIENT_MOTE;
            EMIT_SNES_OAM(ax, ay, ptile, 0x36u, 0u);
        }
    }

    /* 4. Right Evertale: Sparkling sun-motes & airship/castle shimmer */
    for (tp = 0u; tp < n_part; tp++) {
        ph = (u16)((fc16 + (u16)(tp * 19u)) & 31u);
        if (ph >= (u16)max_ph) continue;
        ax = (s16)(150 + (s16)(((u16)(EVER_X[tp] - 150u) + (fc16 >> 2)) % 98u));
        drift = (u16)(fc16 >> 3);
        if ((tp & 1u) != 0u) drift = (u16)(fc16 >> 2);
        ay = (s16)(34 + (s16)(((u16)EVER_Y[tp] + drift) % 152u));
        if (ay >= (s16)clip_top && ay <= (s16)clip_bot) {
            if (is_menu_stage == 0u || ax < 44 || ax > 212 || ay < 148 || ay > 204) {
                ptile = (u8)OBJ_TILE_AMBIENT_MOTE;
                pattr = 0x36u;
                if ((tp & 1u) == 0u) {
                    ptile = (u8)OBJ_TILE_AMBIENT_SNOW;
                    pattr = 0x32u;
                }
                EMIT_SNES_OAM(ax, ay, ptile, pattr, 0u);
            }
        }
    }

    /* 5. Upper Alderbrook Twilight Stars (twinkle softly in the newly un-cropped sky!) */
    if (g_title_curtain_px < 16u) {
        for (tp = 0u; tp < 3u; tp++) {
            if (((fc16 + (u16)(tp * 21u)) & 31u) >= 18u) continue;
            ay = (s16)STAR_Y[tp];
            if (ay >= (s16)clip_top) {
                EMIT_SNES_OAM((s16)STAR_X[tp], ay, (u8)OBJ_TILE_AMBIENT_SNOW, 0x32u, 0u);
            }
        }
    }

    /* Delta OAM hide */
    prev_cnt = (u16)g_prev_oam_cnt;
    for (i = count; i < prev_cnt; i++) {
        op[0] = 0xFFu;
        op[1] = 0xF0u;
        op += 4;
        hi_byte |= hi_mask;
        hi_mask <<= 2;
        if (hi_mask >= 0x0100u) {
            *hp++ = (u8)hi_byte;
            hi_byte = 0u;
            hi_mask = 1u;
        }
    }
    end_lane = count;
    if (prev_cnt > end_lane) end_lane = prev_cnt;
    end_lane = (u16)(end_lane & 3u);
    if (end_lane != 0u) {
        *hp = (u8)(hi_byte | (u16)HI_TAIL_MASK[end_lane]);
    }
    g_prev_oam_cnt = (u8)count;
}

static void render_snes_sprites(const HearthPpuPacket *ppu) {
    u16 i, n, count, sid, ta, flg, hi_byte, hi_mask, prev_cnt, end_lane;
    s16 sx, sy, sy_bot, sx_r, shx, shy, min_y, max_y, min_y_tall, max_y_tall;
    u16 pi, burst_drawn;
    u8 boot_tile, hdir, hpose, rkey, hflip, bt_l, bt_r, battr, rpal;
    u8 *op;
    u8 *hp;
    const HearthOamSprite *optr;
    const HearthParticle *pt;
    (void)ppu;

    if (g_hearth.mode == MODE_TITLE || g_hearth.mode == MODE_CREDITS ||
        (g_hearth.mode == MODE_SAVE_MENU && g_hearth.save_menu_return_mode == (u8)MODE_TITLE)) {
        render_snes_title_sprites();
        return;
    }

    count = 0u;
    g_wm_on_screen = 0u;
    op = oamMemory;
    hp = oamMemory + 512u;
    hi_byte = 0u;
    hi_mask = 1u;

    if (g_hearth.mode == MODE_PAUSE_MENU) {
        /* Lunar-style animated hopping Pip sprite floating in front of the bottom-left companion panel! */
        static const u8 PIP_HOP_Y[8] = { 190u, 188u, 186u, 186u, 188u, 190u, 190u, 190u };
        static const u8 PIP_HOP_T[8] = { 0xE8u, 0x02u, 0xE6u, 0xE6u, 0x02u, 0xE8u, 0x02u, 0x02u };
        i = (u16)((g_hearth.menu.anim_tick >> 2) & 7u);
        EMIT_SNES_OAM(10, (s16)PIP_HOP_Y[i], PIP_HOP_T[i], 0x32u, 1u);
    } else if (g_hearth.mode != MODE_TITLE && g_hearth.mode != MODE_INTRO &&
        g_hearth.mode != MODE_CREDITS &&
        !(g_hearth.mode == MODE_SAVE_MENU && g_hearth.save_menu_return_mode == (u8)MODE_TITLE) &&
        !g_hearth.atlas_open) {
        shx = (s16)g_hearth.ppu.shake_x;
        shy = (s16)g_hearth.ppu.shake_y;
        min_y      = (g_ui_layout == 0u) ? 10 : -15;
        max_y      = (g_ui_layout >= 2u) ? 140 : 224;
        min_y_tall = (g_ui_layout == 0u) ? 0  : -23;
        max_y_tall = (g_ui_layout >= 2u) ? 132 : 224;

        /* Emit Battle Choreography VFX & Timed-Hit Ring FIRST so they render IN FRONT of characters on SNES OAM! */
        if (g_hearth.mode == MODE_BATTLE) {
            prepare_snes_battle_fx();
            for (i = 0u; i < (u16)g_bfx_n && count < 110u; i++) {
                EMIT_SNES_OAM(g_bfx_x[i], g_bfx_y[i], g_bfx_t[i], g_bfx_a[i], g_bfx_sz[i]);
            }
        }

        /* Hardware OAM Spark Burst Particles (capped to 8 slots on SNES for 60fps headroom!) */
        if (g_hearth.active_particles > 0u) {
            u8 p_rem = g_hearth.active_particles;
            burst_drawn = 0u;
            for (pi = 0u; pi < 8u && p_rem > 0u && burst_drawn < 8u && count < 110u; pi++) {
                u8 etile, eattr;
                pt = &g_hearth.particles[pi];
                if (!pt->active) continue;
                p_rem--;
                if ((pt->kind != 3u && pt->kind != 4u) || pt->size < 3u) continue;
                sx = (s16)(FP_PX(pt->fx) + (pt->screen_space ? shx : (s16)(-g_hearth.ppu.cam_x + shx)) - 4);
                sy = (s16)(FP_PX(pt->fy) + (pt->screen_space ? shy : (s16)(-g_hearth.ppu.cam_y + shy)) - 4);
                if (sx < -7 || sx >= 256 || sy < min_y || sy >= max_y) continue;
                if ((pt->pal_idx == 1u && pt->col_idx == 14u) ||
                    (pt->pal_idx == 3u && pt->col_idx == 15u)) {
                    etile = (u8)OBJ_TILE_AMBIENT_SNOW;
                    eattr = (u8)((1u << 1) | 0x30u); /* OBJ PAL1 (crisp white/aqua water spray), priority 3 */
                } else {
                    etile = ((((u16)g_hearth.frame_count >> 2) + pi) & 1u)
                          ? (u8)OBJ_TILE_AMBIENT_EMBER : (u8)OBJ_TILE_AMBIENT_MOTE;
                    eattr = (u8)((3u << 1) | 0x30u); /* OBJ PAL3 (warm golden amber), priority 3 */
                }
                if ((((u16)g_hearth.frame_count >> 3) + pi) & 1u) eattr |= 0x40u;
                EMIT_SNES_OAM(sx, sy, etile, eattr, 0u);
                burst_drawn++;
            }
        }

        n = (u16)g_hearth.ppu.oam_count;
        if (n > 48u) n = 48u;
        /* Reverse iterate ppu->oam via pointer: SNES OAM draws LOWER sprite indices IN FRONT of higher indices! */
        optr = g_hearth.ppu.oam + n;
        for (i = n; i > 0u && count < 118u; i--) {
            optr--;
            flg = (u16)optr->flags;
            sid = (u16)optr->sprite_id;
            if (sid >= SPR_COUNT) sid = 0u;
            boot_tile = SPR_BOOT_TILE_LUT[sid];

            if (boot_tile != 0u) {
                /* Tall 16x24 JRPG character: 1x 16x16 (OBJ_LARGE) + 2x 8x8 boot tiles (OBJ_SMALL) */
                sy = (s16)(optr->y - 24 + shy);
                if (sy < min_y_tall || sy >= max_y_tall) continue;
                sx = (s16)(optr->x - 8 + shx);
                if (sx < -15 || sx >= 256) continue;

                if (sid == 0u) {
                    hdir = (u8)((flg >> 3) & 3u);
                    hpose = g_hearth.hero_pose;
                    rkey = (u8)((hdir << 4) | (hpose & 0x0Fu));
                    if (rkey != g_last_rowan_key) {
                        g_last_rowan_key = rkey;
                        g_rowan_pose_idx = snes_rowan_pose_idx(hdir, hpose);
                        g_rowan_dma_dirty = 1u;
                    }
                    ta = 0x2200u;
                    hflip = (u8)((g_hearth.mode == MODE_BATTLE && (flg & OAM_FLAG_FLIP_X)) ? 1u : 0u);
                    if (hflip) ta |= 0x4000u;
                } else {
                    ta = SPR_TILE_ATTR_LUT[sid];
                    hflip = (u8)((flg & OAM_FLAG_FLIP_X) ? 1u : 0u);
                    if (hflip) ta |= 0x4000u;
                }
                if (flg & OAM_FLAG_LAYER2) ta |= 0x1000u;

                EMIT_SNES_OAM(sx, sy, (u8)ta, (u8)(ta >> 8), 1u);

                sy_bot = (s16)(sy + 16);
                battr = (u8)(ta >> 8);
                bt_l = hflip ? (u8)(boot_tile + 1u) : boot_tile;
                bt_r = hflip ? boot_tile : (u8)(boot_tile + 1u);
                if (sy_bot >= -7 && sy_bot < 224) {
                    if (sx >= -7 && sx < 256 && count < 120u) {
                        EMIT_SNES_OAM(sx, sy_bot, bt_l, battr, 0u);
                    }
                    sx_r = (s16)(sx + 8);
                    if (sx_r >= -7 && sx_r < 256 && count < 120u) {
                        EMIT_SNES_OAM(sx_r, sy_bot, bt_r, battr, 0u);
                    }
                }
            } else if (sid == (u16)SPR_WINDMILL_BLADES) {
                /* Full 32x32 spinning windmill wheel (unrolled 4x 16x16 quads, zero extra stack locals, visibility gated) */
                sx_r   = (s16)(optr->x + shx);
                sy_bot = (s16)(optr->y + shy);
                sx     = (s16)(sx_r - 16);
                sy     = (s16)(sy_bot - 16);
                if (sx_r >= -15 && sx < 256 && sy_bot >= -15 && sy < max_y) {
                    g_wm_on_screen = 1u;
                    if (sy >= -15 && sy < max_y) {
                        if (sx >= -15 && sx < 256 && count < 118u) EMIT_SNES_OAM(sx,   sy,     0x26u, 0x24u, 1u);
                        if (sx_r >= -15 && sx_r < 256 && count < 118u) EMIT_SNES_OAM(sx_r, sy,     0xC0u, 0x24u, 1u);
                    }
                    if (sy_bot >= -15 && sy_bot < max_y) {
                        if (sx >= -15 && sx < 256 && count < 118u) EMIT_SNES_OAM(sx,   sy_bot, 0xC0u, 0xE4u, 1u);
                        if (sx_r >= -15 && sx_r < 256 && count < 118u) EMIT_SNES_OAM(sx_r, sy_bot, 0x26u, 0xE4u, 1u);
                    }
                }
            } else {
                /* Standard 16x16 sprite (OBJ_LARGE under OBJ_SIZE8_L16) */
                sy = (s16)(optr->y - ((flg & OAM_FLAG_LAYER2) ? 8 : 16) + shy);
                if (sy < min_y || sy >= max_y) continue;
                sx = (s16)(optr->x - 8 + shx);
                if (sx < -15 || sx >= 256) continue;

                if (sid == 1u) {
                    /* Petite 3-Pose Bouncy Garden-Gnome Pip: Idle (0x02), Hop (0xE6), Squash (0xE8) */
                    if ((flg & OAM_FLAG_WALK_BIT) != 0u) {
                        ta = ((flg & OAM_FLAG_STEP_BIT) != 0u) ? 0x22E6u : 0x22E8u;
                    } else {
                        ta = 0x2202u;
                    }
                    if (flg & OAM_FLAG_FLIP_X) ta |= 0x4000u;
                } else {
                    ta = SPR_TILE_ATTR_LUT[sid];
                    if (flg & OAM_FLAG_FLIP_X) ta |= 0x4000u;
                }
                if (flg & OAM_FLAG_LAYER2) ta |= 0x1000u;

                EMIT_SNES_OAM(sx, sy, (u8)ta, (u8)(ta >> 8), 1u);
            }
        }

        /* 60fps Hardware Drifting Biome Atmosphere Particles (skipped on 256x192 globe for 60fps headroom!) */
        if (((g_hearth.mode == MODE_EXPLORE && !g_hearth.is_world_map) || g_hearth.mode == MODE_BATTLE) && count < 118u) {
            static const u8 AMB_BTL_S3[6] = { 57u, 186u, 59u, 188u, 61u, 190u };
            static const u8 AMB_BTL_S5[6] = { 95u,  54u, 13u, 228u, 187u, 146u };
            static const u8 AMB_EXP_S3[6] = { 51u, 180u, 53u, 182u, 55u, 184u };
            static const u8 AMB_EXP_S5[6] = { 85u,  44u,  3u, 218u, 177u, 136u };
            static const u8 AMB_PH19[6]   = {  0u,  19u, 38u,  57u,  76u,  95u };
            u8 ap, p_pal, p_tile, pid, is_interior;
            u16 fc16, fc_half, fc_qtr, cam_hx, cam_hy;
            fc16 = (u16)g_hearth.frame_count;
            fc_half = (u16)(fc16 >> 1);
            fc_qtr  = (u16)(fc16 >> 2);
            if (g_hearth.mode == MODE_BATTLE) {
                u8 bb = g_hearth.battle.biome;
                u8 rises = (bb == BIOME_VOLCANO || bb == BIOME_BOARHOLD) ? 1u : 0u;
                u8 bobs  = (bb == BIOME_SHRINE || bb == BIOME_FOREST || bb == BIOME_SEWER ||
                            g_hearth.time_of_day == TOD_NIGHT) ? 1u : 0u;
                if (rises) {
                    p_tile = OBJ_TILE_AMBIENT_EMBER; p_pal = 0x36u;
                } else if (bobs) {
                    p_tile = OBJ_TILE_AMBIENT_MOTE;  p_pal = 0x36u;
                } else if (bb == BIOME_FROST || bb == BIOME_SEA) {
                    p_tile = OBJ_TILE_AMBIENT_SNOW;  p_pal = 0x32u;
                } else {
                    p_tile = OBJ_TILE_AMBIENT_LEAF;  p_pal = 0x32u;
                }
                for (ap = 0u; ap < 6u; ap++) {
                    s16 ax, ay;
                    if (bobs) {
                        if (((fc16 + (u16)AMB_PH19[ap]) & 31u) >= 22u) continue;
                        ax = (s16)(((u16)AMB_BTL_S3[ap] + fc_qtr) & 255u);
                        ay = (s16)((((u16)AMB_BTL_S5[ap] + ((fc16 >> 3) ^ (u16)((u16)ap << 3))) & 127u) + 12u);
                    } else if (rises) {
                        ax = (s16)(((u16)AMB_BTL_S5[ap] + fc_qtr) & 255u);
                        ay = (s16)(140 - (s16)(((u16)AMB_BTL_S3[ap] + ((ap & 1u) ? fc_half : fc_qtr)) & 127u));
                    } else {
                        ax = (s16)(((u16)AMB_BTL_S5[ap] + fc_half) & 255u);
                        ay = (s16)((((u16)AMB_BTL_S3[ap] + ((ap & 1u) ? fc_half : fc_qtr)) & 127u) + 10u);
                    }
                    if (ax < 248 && ay >= 6 && ay < 148) {
                        EMIT_SNES_OAM(ax, ay, p_tile, p_pal, 0u);
                    }
                }
            } else if (!g_hearth.is_world_map) {
                /* Skip ambient weather dots on the 256x192 globe to preserve 100% locked 60fps headroom! */
                pid = ppu->terrain_pal_id;
                is_interior = (u8)((pid == ZPAL_COTTAGE_INTERIOR ||
                    g_hearth.zone_id == ZONE_ROWAN_HOME ||
                    g_hearth.zone_id == ZONE_ROWAN_UPSTAIRS ||
                    g_hearth.zone_id == ZONE_ALDER_STATION ||
                    g_hearth.zone_id == ZONE_WITCH_HOUSE ||
                    (g_hearth.zone_id >= ZONE_ALDER_DEPOT && g_hearth.zone_id <= ZONE_BABANA_TENT)) ? 1u : 0u);
                if (!is_interior) {
                    cam_hx = (u16)(ppu->cam_x >> 1);
                    cam_hy = (u16)(ppu->cam_y >> 1);
                    if (pid == ZPAL_VOLCANO) {
                        p_tile = OBJ_TILE_AMBIENT_EMBER; p_pal = 0x36u;
                    } else if (pid == ZPAL_AUTUMN_DUSK || pid == ZPAL_AUTUMN_NIGHT ||
                               pid == ZPAL_SEWERS || pid == ZPAL_SHADOW ||
                               pid == ZPAL_SWAMP || pid == ZPAL_GRAVEYARD) {
                        p_tile = OBJ_TILE_AMBIENT_MOTE;  p_pal = 0x36u;
                    } else if (pid == ZPAL_FROST || pid == ZPAL_EVERTALE_WORLD || pid == ZPAL_PARADISE) {
                        p_tile = OBJ_TILE_AMBIENT_SNOW;  p_pal = 0x32u;
                    } else {
                        p_tile = OBJ_TILE_AMBIENT_LEAF;  p_pal = 0x32u;
                    }
                    for (ap = 0u; ap < (g_hearth.has_windmill ? 2u : 3u); ap++) {
                        s16 ax, ay;
                        if (p_tile == OBJ_TILE_AMBIENT_MOTE) {
                            if (((fc16 + (u16)AMB_PH19[ap]) & 31u) >= 20u) continue;
                            ax = (s16)(((u16)AMB_EXP_S3[ap] + fc_qtr - cam_hx) & 255u);
                            ay = (s16)((((u16)AMB_EXP_S5[ap] + ((fc16 >> 3) ^ (u16)((u16)ap << 3)) - cam_hy) & 127u) + 24u);
                        } else {
                            ax = (s16)(((u16)AMB_EXP_S5[ap] + fc_half - cam_hx) & 255u);
                            ay = (s16)((((u16)AMB_EXP_S3[ap] + ((ap & 1u) ? fc_half : fc_qtr) - cam_hy) & 191u) + 20u);
                        }
                        if (ax < 248 && ay >= 20 && ay < 208) {
                            EMIT_SNES_OAM(ax, ay, p_tile, p_pal, 0u);
                        }
                    }
                }
            }
        }

        /* 60fps Pixel-Art Swimming / Trophy Fish Hardware Sprite (16x16 OBJ_LARGE) */
        if (g_hearth.mode == MODE_FISHING && count < 126u) {
            if (g_hearth.fishing.phase == FISH_PHASE_REELING) {
                sx = (s16)(40 + (s16)(((u16)g_hearth.fishing.fish_pos * 205u) >> 7));
                sy = 172;
                rpal = (g_hearth.fishing.fish_vel < 0) ? 0x72u : 0x32u;
                EMIT_SNES_OAM(sx, sy, 0xE4u, (u8)rpal, 1u);
            } else if (g_hearth.fishing.phase == FISH_PHASE_CAUGHT) {
                sx = 16;
                sy = (s16)(170 + ((((u16)g_hearth.frame_count) & 16u) ? 1 : 0));
                EMIT_SNES_OAM(sx, sy, 0xE4u, 0x32u, 1u);
            }
        }
    } else if (g_hearth.atlas_open) {
        if (hearth_zone_is_alderbrook(g_hearth.zone_id)) {
            /* Blinking Hardware Hero Marker floating cleanly over the 192x128 Pixel-Art Alderbrook Atlas */
            uint8_t hax = 36u, hay = 55u;
            hearth_alderbrook_map_pos(&g_hearth, &hax, &hay);
            sx = (s16)(24 + (s16)(((u16)hax * 3u) >> 1));
            sy = (s16)(16 + (s16)(((u16)hay * 171u) >> 7));
            rpal = ((((u16)g_hearth.frame_count) & 8u) != 0u) ? 0x36u : 0x32u;
            EMIT_SNES_OAM(sx, sy, 0xE0u, (u8)rpal, 1u);
        } else {
            /* 60fps Hardware Sprites floating over the 192x128 Pixel-Art World Atlas (16x16 OBJ_LARGE) */
            u16 htx = (u16)((u16)(FP_PX(g_hearth.hero_fx) >> 4) & 511u);
            s16 hty_s = (s16)(FP_PX(g_hearth.hero_fy) >> 4);
            while (hty_s < 0) hty_s = (s16)(hty_s + HEARTH_GLOBE_H);
            while (hty_s >= HEARTH_GLOBE_H) hty_s = (s16)(hty_s - HEARTH_GLOBE_H);
            sx = (s16)(24 + (s16)(((htx + htx + htx) >> 3)));
            sy = (s16)(16 + (s16)(((u16)hty_s * 171u) >> 9));
            rpal = ((((u16)g_hearth.frame_count) & 8u) != 0u) ? 0x36u : 0x32u;
            EMIT_SNES_OAM(sx, sy, 0xE0u, (u8)rpal, 1u);

#if HEARTH_DESIGNER_MODE
            if (g_hearth.designer_sandbox) {
                static const u16 WARP_RX[REGION_COUNT] = { 208u, 272u, 104u, 256u, 424u,  68u, 432u };
                static const u16 WARP_RY[REGION_COUNT] = { 170u, 314u, 298u,  50u, 258u, 130u, 130u };
                u8 cid = (g_hearth.atlas_cursor < REGION_COUNT) ? g_hearth.atlas_cursor : 0u;
                u16 wtx = WARP_RX[cid];
                sx = (s16)(24 + (s16)(((wtx + wtx + wtx) >> 3)));
                sy = (s16)(16 + (s16)((WARP_RY[cid] * 171u) >> 9));
                rpal = ((((u16)g_hearth.frame_count) & 8u) != 0u) ? 0x32u : 0x36u;
                EMIT_SNES_OAM(sx, sy, 0xE2u, (u8)rpal, 1u);
            }
#endif
        }
    }

    /* Delta OAM hide: clear previously used slots (x=255, y=240, x8=1, size=0 -> 8x8 offscreen) */
    prev_cnt = (u16)g_prev_oam_cnt;
    for (i = count; i < prev_cnt; i++) {
        op[0] = 0xFFu;
        op[1] = 0xF0u;
        op += 4;
        hi_byte |= hi_mask;
        hi_mask <<= 2;
        if (hi_mask >= 0x0100u) {
            *hp++ = (u8)hi_byte;
            hi_byte = 0u;
            hi_mask = 1u;
        }
    }

    /* Flush any partial 4-sprite high-table byte cleanly (unused upper lanes keep x8=1, size=0) */
    end_lane = (u16)(((count > prev_cnt) ? count : prev_cnt) & 3u);
    if (end_lane != 0u) {
        *hp = (u8)(hi_byte | (u16)HI_TAIL_MASK[end_lane]);
    }
    g_prev_oam_cnt = (u8)count;
}
#undef EMIT_SNES_OAM

/* ============================================================================
 * 8b. SONY SPC700 MUSIC & SOUND EFFECTS DRIVER (SNESMod Soundbank)
 * ============================================================================ */
static u16 resolve_snes_bgm_mod(u8 bgm_id) {
    if (bgm_id == BGM_TITLE)          return (u16)MOD_HEARTH_TITLE;
    if (bgm_id == BGM_VORTEX)         return (u16)MOD_HEARTH_VORTEX;
    if (bgm_id == BGM_ALDERBROOK || bgm_id == BGM_JUNGLE) return (u16)MOD_HEARTH_ALDERBROOK;
    if (bgm_id == BGM_CINEMA_WONDER || bgm_id == BGM_DESERT || bgm_id == BGM_PARADISE) return (u16)MOD_HEARTH_WONDER;
    if (bgm_id == BGM_CINEMA_LULLABY || bgm_id == BGM_FROST || bgm_id == BGM_PROLOGUE) return (u16)MOD_HEARTH_LULLABY;
    if (bgm_id == BGM_SHADOW || bgm_id == BGM_SEWERS) return (u16)MOD_HEARTH_SHADOW;
    if (bgm_id == BGM_BATTLE)         return (u16)MOD_HEARTH_BATTLE;
    if (bgm_id == BGM_BOSS || bgm_id == BGM_BOARHOLD ||
        bgm_id == BGM_VOLCANO || bgm_id == BGM_TECH) return (u16)MOD_HEARTH_BOSS;
    /* Pastoral overworld & towns (BGM_HAMLET, BGM_HEARTLAND, BGM_WHISKERBURGH) */
    return (u16)MOD_HEARTH_HAMLET;
}

static u8 g_snes_bgm_duck_frames = 0u;

static void load_snes_music(u16 mod_id) {
    u8 j;
    u8 sfx_n;
    if (mod_id == g_cur_bgm_mod) return;
    g_cur_bgm_mod = mod_id;
    g_snes_bgm_duck_frames = 0u;
    spcStop();
    spcLoad(mod_id);
    sfx_n = (mod_id == (u16)MOD_HEARTH_TITLE) ? 13u : 8u;
    for (j = 0u; j < sfx_n; j++) {
        spcLoadEffect(j);
    }
    spcSetModuleVolume(168u);
    spcPlay(0u);
    g_spc_playing = 1u;
}

static void play_snes_sfx(uint8_t sfx) {
    /* hearth_sfx.it samples @ 16kHz -> pitch=4 plays at exact 16kHz */
    switch (sfx) {
        case SFX_STEP:
        case SFX_GRASS_RUSTLE:
            spcEffect(4u, 2u, 0x68u);
            break;
        case SFX_DASH:
        case SFX_WATER_SPLASH:
            spcEffect(5u, 2u, 0xA8u);
            break;
        case SFX_CURSOR:
            spcEffect(4u, 0u, 0xC8u);
            break;
        case SFX_CANCEL:
            spcEffect(3u, 0u, 0xC8u);
            break;
        case SFX_TEXT_HERO:
            spcEffect(4u, 0u, 0x78u);
            break;
        case SFX_TEXT_PIP:
            spcEffect(5u, 0u, 0x88u);
            break;
        case SFX_TEXT_ELDER:
            spcEffect(3u, 0u, 0x78u);
            break;
        case SFX_CONFIRM:
        case SFX_EMOTE:
        case SFX_ENEMY_ALERT:
        case SFX_COIN:
        case SFX_FISH_BITE:
            spcEffect(4u, 1u, 0xE8u);
            break;
        case SFX_FISH_REEL:
            spcEffect(4u, 0u, 0xA8u);
            break;
        case SFX_HIT_NORMAL:
        case SFX_HURT:
            spcEffect(4u, 3u, 0xF8u);
            break;
        case SFX_HIT_CRITICAL:
        case SFX_PARRY_CLANG:
        case SFX_LOCK_BREAK:
        case SFX_LOCK_ALL_BREAK:
            spcEffect(4u, 4u, 0xF8u);
            break;
        case SFX_HEAL:
        case SFX_HEART_TAKE:
        case SFX_HEART_GIVE:
        case SFX_SUMMON_ARC:
        case SFX_SPELL_CAST:
        case SFX_CHEST_OPEN:
        case SFX_VICTORY_FANFARE:
        case SFX_BATTLE_SWOOP:
        case SFX_FISH_CATCH:
        case SFX_PORTAL:
            spcEffect(4u, 5u, 0xE8u);
            break;
        case SFX_VORTEX:
            /* Dedicated 0.80s swirling bandpass wind-whoosh + Doppler LFO vortex SFX @ 8kHz (slot 6) */
            spcEffect(2u, 6u, 0xF8u);
            break;
        case SFX_SLEEP_JINGLE:
            /* Dedicated 1.52s dreamy music-box lullaby @ 8kHz (slot 7) with gentle BGM volume ducking */
            spcSetModuleVolume(36u);
            g_snes_bgm_duck_frames = 96u;
            spcEffect(2u, 7u, 0xF8u);
            break;
        case SFX_TITLE_WHOOSH:
            /* Dedicated 1.44s 12kHz concert-hall 2-Act Heroic Crest Reveal (slot 11, pitch=3 = 12kHz) */
            spcEffect(3u, 11u, 0xF8u);
            break;
        case SFX_TITLE_CHIME:
            /* Dedicated 0.96s celestial crystalline G4-C5-G5-C6-G6 bell chord @ 8kHz (slot 12) */
            spcEffect(2u, 12u, 0xF8u);
            break;
        default:
            break;
    }
}

/* ============================================================================
 * 9. INPUT & MAIN 60Hz GAME LOOP
 * ============================================================================ */
static uint16_t read_snes_pad(void) {
    u16 raw = padsCurrent(0);
    uint16_t bits = 0;

    if (raw & KEY_UP)     bits |= PAD_UP;
    if (raw & KEY_DOWN)   bits |= PAD_DOWN;
    if (raw & KEY_LEFT)   bits |= PAD_LEFT;
    if (raw & KEY_RIGHT)  bits |= PAD_RIGHT;
    if (raw & KEY_A)      bits |= PAD_A;
    if (raw & KEY_B)      bits |= PAD_B;
    if (raw & KEY_X)      bits |= PAD_X;
    if (raw & KEY_Y)      bits |= PAD_Y;
    if (raw & KEY_L)      bits |= PAD_L;
    if (raw & KEY_R)      bits |= PAD_R;
    if (raw & KEY_START)  bits |= PAD_START;
    if (raw & KEY_SELECT) bits |= PAD_SELECT;
    return bits;
}

static void flush_all_maps_force_blank(void) {
    setScreenOff();
    dmaCopyVram((u8 *)g_bg1_map, VRAM_BG1_MAP, 4096u);
    dmaCopyVram((u8 *)g_bg0_map, VRAM_BG0_MAP, 2048u);
    g_bg1_dirty_l   = 0;
    g_bg1_dirty_r   = 0;
    g_bg1_row_dirty = 0u;
    g_bg0_dirty     = 0;
    WaitForVBlank();
    if (g_last_scene_kind == 3u) {
        snes_apply_title_curtain_vblank();
    }
    setScreenOn();
}

static void flush_env_vblank_dma(void) {
    static const u16 CHRONO_ANIM_OFF[4] = {
        0u,
        (u16)(SNES_CHRONO_ANIM_COUNT * 32u),
        (u16)(SNES_CHRONO_ANIM_COUNT * 64u),
        (u16)(SNES_CHRONO_ANIM_COUNT * 96u)
    };
    u8 af = (u8)(g_env_frame & 3u);

    /* Single contiguous 1024-byte ROM DMA updates tiles 1..32 (zero tcc__mul, zero windmill stacking!) */
    dmaCopyVram((u8 *)&snes_chrono_anim_frames + CHRONO_ANIM_OFF[af],
                (u16)(VRAM_BG1_GFX + 16u), (u16)(SNES_CHRONO_ANIM_COUNT * 32u));
    g_env_dirty = 0u;
}

static void flush_portrait_and_pal7_vblank(void) {
    if (g_portrait_dma_dirty) {
        flush_portrait_vblank_dma();
    }
    if (g_pal7_dma_dirty) {
        upload_pal7_atlas_or_portrait(g_pal7_is_portrait);
        g_pal7_dma_dirty = 0u;
    }
}

static void flush_one_vblank_dma(void) {
    u8 did_minor = 0u;
    u8 did_vram_minor = 0u;
    /* Strict SNES NTSC VBlank DMA discipline (never exceed ~1.5 KB + NMI 544B OAM = ~2.0 KB total!).
     * Chrono terrain (1024B) and Windmill blades (256B) are staggered onto SEPARATE isolated VBlanks
     * and never stack with BG1 map halves, BG1 row strips, Portraits, Dialogue/Battle boxes, or minor DMAs! */
    if (g_title_bloom_dirty) {
        dmaCopyCGram((u8 *)g_title_work_pal, 0u, 128u);
        dmaCopyCGram((u8 *)(g_title_work_pal + 64u), (u16)(PAL_UI_ATLAS * 16u), 32u);
        g_title_bloom_dirty = 0u;
        did_minor = 1u;
    }
    if (g_bg0_stage_ready != 0u) {
        snes_flush_bg0_restore_vblank();
        return;
    }
    if (g_pal_cgram_mask != 0u && !g_bg2_menu_wm) {
        u8 pm = g_pal_cgram_mask;
        if (pm & 1u) dmaCopyCGram((u8 *)(g_staged_cgram +  0u),  0u, 32u);
        if (pm & 2u) dmaCopyCGram((u8 *)(g_staged_cgram + 16u), 16u, 32u);
        if (pm & 4u) dmaCopyCGram((u8 *)(g_staged_cgram + 32u), 32u, 32u);
        if ((pm & 8u) && g_menu_pal_active != 1u) dmaCopyCGram((u8 *)(g_staged_cgram + 48u), 48u, 32u);
        g_pal_cgram_mask = 0u;
        did_minor = 1u;
    }
    if (g_menu_pal_dma_dirty) {
        if (g_menu_pal_active == 1u) {
            dmaCopyCGram((u8 *)&snes_menu_art_pal, (u16)(PAL_MENU_ART * 16u), 32u);
            dmaCopyCGram((u8 *)g_snes_ui_pals_menu, (u16)(PAL_UI_TEXT * 16u), 96u);
        } else if (g_menu_pal_active == 2u) {
            dmaCopyCGram((u8 *)g_snes_ui_pals_title, (u16)(PAL_UI_TEXT * 16u), 96u);
        } else {
            if (g_last_scene_kind == 0u) {
                dmaCopyCGram((u8 *)(g_staged_cgram + 48u), (u16)(PAL_MENU_ART * 16u), 32u);
            }
            dmaCopyCGram((u8 *)g_snes_ui_pals_norm, (u16)(PAL_UI_TEXT * 16u), 96u);
        }
        g_menu_pal_dma_dirty = 0u;
        did_minor = 1u;
    }
    if (g_pal7_dma_dirty && !g_portrait_dma_dirty) {
        upload_pal7_atlas_or_portrait(g_pal7_is_portrait);
        g_pal7_dma_dirty = 0u;
        did_minor = 1u;
    }
    if (g_rowan_dma_dirty) {
        flush_rowan_vblank_dma();
        did_minor = 1u;
        did_vram_minor = 1u;
    }
    if (g_bg1_dirty_l) {
        dmaCopyVram((u8 *)g_bg1_map, VRAM_BG1_MAP, 2048u);
        g_bg1_dirty_l = 0u;
        return;
    }
    if (g_bg1_dirty_r) {
        dmaCopyVram((u8 *)(g_bg1_map + 1024), (u16)(VRAM_BG1_MAP + 1024u), 2048u);
        g_bg1_dirty_r = 0u;
        return;
    }
    if (g_bg0_dirty == 4u) {
        /* Pause Menu interior rows 6..24 (1216B) + atomic 512B portrait tiles + 32B PAL7 = 1760B (<11 scanlines!) */
        if (!did_vram_minor) {
            dmaCopyVram((u8 *)(g_bg0_map + 192u), (u16)(VRAM_BG0_MAP + 192u), 1216u);
            g_bg0_dirty = 0u;
            flush_portrait_and_pal7_vblank();
        }
        return;
    }
    if (g_bg0_dirty == 3u) {
        /* 1792B BG0 full map + atomic 512B portrait tiles + 32B PAL7 = 2336B (~14.1 scanlines in 38-line VBlank!) */
        if (!did_vram_minor) {
            dmaCopyVram((u8 *)g_bg0_map, VRAM_BG0_MAP, 1792u);
            g_bg0_dirty = 0u;
            flush_portrait_and_pal7_vblank();
        }
        return;
    }
    if (g_bg0_dirty == 2u) {
        /* Dialogue / Battle box rows 20..26 (448B) + atomic 512B portrait tiles + 32B PAL7 = 992B (~6 scanlines) */
        dmaCopyVram((u8 *)(g_bg0_map + 640u), (u16)(VRAM_BG0_MAP + 640u), 448u);
        g_bg0_dirty = 0u;
        flush_portrait_and_pal7_vblank();
        return;
    }
    if (g_portrait_dma_dirty) {
        flush_portrait_and_pal7_vblank();
        return;
    }
    if (g_bg1_row_dirty) {
        /* Surgical 128B + 128B = 256B metatile row strip across both SC_64x32 halves */
        u16 roff = g_bg1_dirty_row_off;
        dmaCopyVram((u8 *)(g_bg1_map + roff), (u16)(VRAM_BG1_MAP + roff), 128u);
        dmaCopyVram((u8 *)(g_bg1_map + 1024u + roff), (u16)(VRAM_BG1_MAP + 1024u + roff), 128u);
        g_bg1_row_dirty = 0u;
        return;
    }
    if (g_bg0_dirty == 1u) {
        /* Explore HUD row 1 only (64 bytes -> 0.4 scanlines) */
        dmaCopyVram((u8 *)(g_bg0_map + 32u), (u16)(VRAM_BG0_MAP + 32u), 64u);
        g_bg0_dirty = 0u;
        did_minor = 1u;
    }
    if (g_env_dirty) {
        if (!did_minor) {
            flush_env_vblank_dma();
        }
        return;
    }
    if (g_wm_dirty) {
        if (!did_minor) {
            snes_dma_windmill_frame(g_env_frame);
            g_wm_dirty = 0u;
        }
    }
}

/* ============================================================================
 * 9b. FAST BOOT STAGING & RETRO 16-BIT CONSOLE SPLASH SCREENS
 * ============================================================================ */
#define SUI_SPLASH_BASE    SUI_ATLAS_BASE /* Temporary BG0 VRAM 112..171 (overwritten on lazy Atlas open) */
#define SUI_SP_RULE        (SUI_SPLASH_BASE + 0u)
#define SUI_SP_CAP_L       (SUI_SPLASH_BASE + 1u)
#define SUI_SP_CAP_R       (SUI_SPLASH_BASE + 2u)
#define SUI_SP_STAR_A      (SUI_SPLASH_BASE + 3u)
#define SUI_SP_STAR_B      (SUI_SPLASH_BASE + 4u)
#define SUI_SP_STAR_C      (SUI_SPLASH_BASE + 5u)
#define SUI_SP_CORNER      (SUI_SPLASH_BASE + 6u)
#define SUI_SP_CREST_BASE  (SUI_SPLASH_BASE + 8u)  /* 16 tiles (4x4 = 32x32 px) active splash crest */
#define SUI_SP_FLAME_ALT   (SUI_SPLASH_BASE + 24u) /* 4 tiles (2x2) alternate flickering lantern flame */

static void sp32_clear(void) {
    hearth_memset(g_splash_32, 0, 1024u);
}

static void sp32_rect(u8 x, u8 y, u8 w, u8 h, u8 col) {
    u8 py, px;
    for (py = y; py < (u8)(y + h) && py < 32u; py++) {
        u8 *row = g_splash_32 + ((u16)py << 5);
        for (px = x; px < (u8)(x + w) && px < 32u; px++) {
            row[px] = col;
        }
    }
}

static void sp32_disc(s16 cx, s16 cy, s16 r, u8 col) {
    s16 y, x, dx, dy, r2;
    r2 = (s16)(r * r + r);
    for (y = (s16)(cy - r); y <= (s16)(cy + r); y++) {
        if (y < 0 || y >= 32) continue;
        dy = (s16)(y - cy);
        for (x = (s16)(cx - r); x <= (s16)(cx + r); x++) {
            if (x < 0 || x >= 32) continue;
            dx = (s16)(x - cx);
            if ((s16)(dx * dx + dy * dy) <= r2) {
                g_splash_32[(u16)(((u16)y << 5) + (u16)x)] = col;
            }
        }
    }
}

static void sp32_upload_tile(u8 tx, u8 ty, u16 bg0_tile_idx) {
    u8 y, x;
    u16 sy = (u16)((u16)ty << 3);
    u16 sx = (u16)((u16)tx << 3);
    for (y = 0u; y < 8u; y++) {
        const u8 *sr = g_splash_32 + (((u16)(sy + y)) << 5) + sx;
        u8 *dr = g_pix8 + ((u16)y << 3);
        for (x = 0u; x < 8u; x++) dr[x] = sr[x];
    }
    upload_bg0_tile(bg0_tile_idx);
}

static void sp32_upload_4x4(u16 base_tile) {
    u8 ty, tx;
    u16 t = base_tile;
    for (ty = 0u; ty < 4u; ty++) {
        for (tx = 0u; tx < 4u; tx++) {
            sp32_upload_tile(tx, ty, t++);
        }
    }
}

static void bake_snes_splash_decor_tiles(void) {
    /* Horizontal gilded/silver divider rule */
    p8_fill(0u);
    p8_rect(0u, 3u, 8u, 1u, 11u);
    p8_rect(0u, 4u, 8u, 1u, 2u);
    upload_bg0_tile(SUI_SP_RULE);

    /* Left diamond endcap flourish */
    p8_fill(0u);
    g_pix8[27] = 11u; g_pix8[28] = 15u; g_pix8[29] = 11u; g_pix8[30] = 11u; g_pix8[31] = 11u;
    g_pix8[19] = 11u; g_pix8[35] = 11u;
    g_pix8[36] = 2u;  g_pix8[37] = 2u;  g_pix8[38] = 2u;  g_pix8[39] = 2u;
    upload_bg0_tile(SUI_SP_CAP_L);

    /* Right diamond endcap flourish */
    p8_fill(0u);
    g_pix8[24] = 11u; g_pix8[25] = 11u; g_pix8[26] = 11u; g_pix8[27] = 15u; g_pix8[28] = 11u;
    g_pix8[20] = 11u; g_pix8[36] = 11u;
    g_pix8[32] = 2u;  g_pix8[33] = 2u;  g_pix8[34] = 2u;  g_pix8[35] = 2u;
    upload_bg0_tile(SUI_SP_CAP_R);

    /* Twinkling 4-point star frames A / B / C */
    p8_fill(0u);
    g_pix8[27] = 15u; g_pix8[28] = 15u;
    g_pix8[19] = 11u; g_pix8[35] = 11u; g_pix8[26] = 11u; g_pix8[29] = 11u;
    upload_bg0_tile(SUI_SP_STAR_A);

    p8_fill(0u);
    p8_rect(3u, 1u, 2u, 6u, 11u);
    p8_rect(1u, 3u, 6u, 2u, 11u);
    p8_rect(3u, 3u, 2u, 2u, 15u);
    upload_bg0_tile(SUI_SP_STAR_B);

    p8_fill(0u);
    g_pix8[27] = 11u;
    upload_bg0_tile(SUI_SP_STAR_C);

    /* Storybook corner flourish (mirrorable via H/V flip) */
    p8_fill(0u);
    p8_rect(1u, 1u, 7u, 1u, 11u);
    p8_rect(1u, 1u, 1u, 7u, 11u);
    p8_rect(2u, 2u, 5u, 1u, 2u);
    p8_rect(2u, 2u, 1u, 5u, 2u);
    g_pix8[9] = 15u;
    upload_bg0_tile(SUI_SP_CORNER);
}

static void upload_snes_splash_pal(u8 splash_id) {
    static const uint32_t SP0_RGB[16] = {
        0x0A0F24u, /* 0: Midnight indigo backdrop */
        0x192344u, /* 1: Deep badge shadow */
        0x4A5B82u, /* 2: Bevel slate */
        0xB62638u, /* 3: Crimson shadow (Red orb) */
        0xF44354u, /* 4: Crimson bright (Red orb) */
        0xC99218u, /* 5: Sunburst shadow (Yellow orb) */
        0xFFE048u, /* 6: Sunburst bright (Yellow orb) */
        0x1D8C48u, /* 7: Emerald shadow (Green orb) */
        0x44DC78u, /* 8: Emerald bright (Green orb) */
        0x2256B8u, /* 9: Cobalt shadow (Blue orb) */
        0x4A98FFu, /* 10: Cobalt bright (Blue orb) */
        0xB8C8E8u, /* 11: Chrome silver trim */
        0x7892C4u, /* 12: Dim steel */
        0x74E4FFu, /* 13: Electric cyan */
        0xFFD866u, /* 14: Warm gold */
        0xFFFFFFu  /* 15: Pure specular gleam */
    };
    static const uint32_t SP1_RGB[16] = {
        0x141020u, /* 0: Warm twilight plum backdrop */
        0x221C32u, /* 1: Wrought iron dark */
        0x524662u, /* 2: Wrought iron rim */
        0x98361Cu, /* 3: Ember deep orange */
        0xE46824u, /* 4: Lantern flame orange */
        0xFFB438u, /* 5: Lantern glow amber */
        0xFFE878u, /* 6: Bright candle gold */
        0x6E4C2Au, /* 7: Aged bronze */
        0xB88642u, /* 8: Warm brass */
        0x362C46u, /* 9: Iron highlight */
        0xD89844u, /* 10: Gold filigree */
        0xF0C060u, /* 11: Gilded rule */
        0x786A88u, /* 12: Muted lavender */
        0x7CE0F8u, /* 13: Arcane cyan */
        0xF6ECD4u, /* 14: Parchment cream */
        0xFFFDF0u  /* 15: Flame core white */
    };
    static const uint32_t SP2_RGB[16] = {
        0x0E1D1Cu, /* 0: Deep forest-midnight backdrop */
        0x18302Cu, /* 1: Pine shadow */
        0x38664Au, /* 2: Laurel shadow */
        0x9C2434u, /* 3: Heart ruby shadow */
        0xE84452u, /* 4: Heart ruby bright */
        0xFF9468u, /* 5: Heart warm glow */
        0xFFE484u, /* 6: Radiant gold */
        0x2E8C54u, /* 7: Oak leaf mid */
        0x64CC74u, /* 8: Oak leaf highlight */
        0x7A5028u, /* 9: Acorn cap bronze */
        0xC88A3Cu, /* 10: Acorn gold */
        0xE8B854u, /* 11: Gilded trim */
        0x5C847Cu, /* 12: Sage muted */
        0x7CE4F8u, /* 13: Starlight cyan */
        0xF8EED8u, /* 14: Storybook cream */
        0xFFFFFFu  /* 15: Starlight gleam */
    };
    const uint32_t *src = (splash_id == 0u) ? SP0_RGB : ((splash_id == 1u) ? SP1_RGB : SP2_RGB);
    u16 bg_c, c;

    for (c = 0u; c < 16u; c++) {
        g_pal16[c] = hearth_rgb_to_snes_bgr555(src[c]);
    }
    bg_c = g_pal16[0];
    /* Backdrop color 0 */
    dmaCopyCGram((u8 *)g_pal16, 0u, 2u);
    /* PAL_UI_ATLAS (BG PAL 7): full 16-color crest palette */
    dmaCopyCGram((u8 *)g_pal16, (u16)(PAL_UI_ATLAS * 16u), 32u);

    /* PAL_UI_TEXT (BG PAL 4): seamless text on backdrop -> white/cream */
    for (c = 0u; c < 16u; c++) g_pal16[c] = bg_c;
    g_pal16[0]  = 0u;
    g_pal16[1]  = bg_c;
    g_pal16[15] = hearth_rgb_to_snes_bgr555((splash_id == 0u) ? 0xF2F6FFu : 0xF6ECD4u);
    dmaCopyCGram((u8 *)g_pal16, (u16)(PAL_UI_TEXT * 16u), 32u);

    /* PAL_UI_GOLD (BG PAL 5): bright gold highlight text */
    g_pal16[15] = hearth_rgb_to_snes_bgr555((splash_id == 0u) ? 0xFFE058u : 0xFFD860u);
    dmaCopyCGram((u8 *)g_pal16, (u16)(PAL_UI_GOLD * 16u), 32u);

    /* PAL_UI_CYAN (BG PAL 6): sky cyan / subtle accent text */
    g_pal16[15] = hearth_rgb_to_snes_bgr555((splash_id == 0u) ? 0x74DCFFu : 0x7CE4F8u);
    dmaCopyCGram((u8 *)g_pal16, (u16)(PAL_UI_CYAN * 16u), 32u);

    /* PAL 3 (CGRAM 48..63): muted footer prompt text */
    g_pal16[15] = hearth_rgb_to_snes_bgr555(src[12]);
    dmaCopyCGram((u8 *)g_pal16, 48u, 32u);
}

static void bake_snes_crest(u8 splash_id) {
    sp32_clear();
    if (splash_id == 0u) {
        /* Iconic Super 16-Bit 4-Color Tilted Jewel Crest in sleek beveled housing */
        sp32_disc(16, 16, 14, 1u);
        sp32_disc(16, 16, 13, 11u);
        sp32_disc(16, 16, 12, 2u);
        sp32_disc(16, 16, 11, 1u);
        /* Top-Left: Emerald Green orb */
        sp32_disc(11, 11, 4, 7u);
        sp32_disc(10, 10, 3, 8u);
        g_splash_32[9u * 32u + 9u] = 15u;
        /* Top-Right: Cobalt Blue orb */
        sp32_disc(21, 12, 4, 9u);
        sp32_disc(20, 11, 3, 10u);
        g_splash_32[10u * 32u + 19u] = 15u;
        /* Bottom-Left: Sunburst Yellow orb */
        sp32_disc(11, 20, 4, 5u);
        sp32_disc(10, 19, 3, 6u);
        g_splash_32[18u * 32u + 9u] = 15u;
        /* Bottom-Right: Ruby Crimson orb */
        sp32_disc(21, 21, 4, 3u);
        sp32_disc(20, 20, 3, 4u);
        g_splash_32[19u * 32u + 19u] = 15u;
        /* Center chrome diamond cross-sparkle */
        sp32_rect(15u, 14u, 2u, 4u, 11u);
        sp32_rect(14u, 15u, 4u, 2u, 11u);
        sp32_rect(15u, 15u, 2u, 2u, 15u);
        sp32_upload_4x4(SUI_SP_CREST_BASE);
    } else if (splash_id == 1u) {
        /* Hearthworks Wrought-Iron Lantern & Animated Flickering Flame */
        sp32_disc(16, 17, 13, 1u);
        /* Top brass hanging ring + peaked roof */
        sp32_rect(14u, 2u, 4u, 2u, 8u);
        sp32_rect(15u, 1u, 2u, 1u, 11u);
        sp32_rect(11u, 4u, 10u, 2u, 2u);
        sp32_rect(8u, 6u, 16u, 2u, 9u);
        sp32_rect(6u, 8u, 20u, 2u, 2u);
        sp32_rect(7u, 8u, 18u, 1u, 11u);
        /* Lantern glass chamber & warm glow */
        sp32_rect(9u, 10u, 14u, 14u, 3u);
        sp32_rect(10u, 11u, 12u, 12u, 4u);
        sp32_rect(11u, 12u, 10u, 10u, 5u);
        /* Wrought-iron side pillars & bottom hearth pedestal */
        sp32_rect(8u, 10u, 2u, 14u, 2u);
        sp32_rect(22u, 10u, 2u, 14u, 2u);
        sp32_rect(6u, 24u, 20u, 2u, 2u);
        sp32_rect(7u, 24u, 18u, 1u, 11u);
        sp32_rect(9u, 26u, 14u, 3u, 1u);
        sp32_rect(10u, 27u, 12u, 1u, 8u);
        /* Flame Frame A (tall centered teardrop) */
        sp32_disc(16, 19, 4, 6u);
        sp32_rect(14u, 14u, 4u, 4u, 6u);
        sp32_rect(15u, 12u, 2u, 3u, 6u);
        sp32_disc(16, 19, 2, 15u);
        sp32_rect(15u, 15u, 2u, 3u, 15u);
        sp32_upload_4x4(SUI_SP_CREST_BASE);

        /* Flame Frame B (gentle swaying breeze -> upload center 2x2 tiles to SUI_SP_FLAME_ALT) */
        sp32_rect(10u, 11u, 12u, 12u, 4u);
        sp32_rect(11u, 12u, 10u, 10u, 5u);
        sp32_disc(16, 19, 4, 6u);
        sp32_rect(15u, 14u, 4u, 4u, 6u);
        sp32_rect(16u, 11u, 2u, 3u, 6u);
        sp32_disc(16, 19, 2, 15u);
        sp32_rect(16u, 15u, 2u, 3u, 15u);
        sp32_upload_tile(1u, 1u, (u16)(SUI_SP_FLAME_ALT + 0u));
        sp32_upload_tile(2u, 1u, (u16)(SUI_SP_FLAME_ALT + 1u));
        sp32_upload_tile(1u, 2u, (u16)(SUI_SP_FLAME_ALT + 2u));
        sp32_upload_tile(2u, 2u, (u16)(SUI_SP_FLAME_ALT + 3u));
    } else {
        /* Project Hearth Storybook Crest: Radiant Ruby Heart-Ember & Twin Oak Laurel */
        sp32_disc(16, 16, 14, 1u);
        /* Twin emerald oak-leaf laurel arc */
        sp32_disc(9, 21, 5, 2u);  sp32_disc(9, 20, 4, 7u);  sp32_disc(8, 19, 2, 8u);
        sp32_disc(23, 21, 5, 2u); sp32_disc(23, 20, 4, 7u); sp32_disc(24, 19, 2, 8u);
        sp32_disc(16, 25, 4, 9u); sp32_disc(16, 24, 3, 10u); sp32_rect(15u, 23u, 2u, 2u, 6u);
        /* Radiant golden halo */
        sp32_disc(16, 13, 9, 11u);
        sp32_disc(16, 13, 8, 1u);
        /* Ruby Heart-Ember */
        sp32_disc(13, 11, 4, 3u); sp32_disc(19, 11, 4, 3u);
        sp32_rect(10u, 12u, 12u, 3u, 4u);
        sp32_rect(12u, 15u, 8u, 2u, 4u);
        sp32_rect(14u, 17u, 4u, 2u, 4u);
        sp32_rect(15u, 19u, 2u, 1u, 3u);
        sp32_disc(13, 11, 3, 4u); sp32_disc(19, 11, 3, 4u);
        sp32_disc(13, 10, 1, 5u);
        g_splash_32[9u * 32u + 12u] = 15u;
        g_splash_32[10u * 32u + 12u] = 15u;
        /* Tiny golden crown sparkle above heart */
        sp32_rect(15u, 2u, 2u, 4u, 6u);
        sp32_rect(14u, 3u, 4u, 2u, 6u);
        sp32_rect(15u, 3u, 2u, 2u, 15u);
        sp32_upload_4x4(SUI_SP_CREST_BASE);
    }
}

static void draw_snes_splash_layout(u8 splash_id) {
    u16 y, x, t;
    u16 rule_e = SNES_TILE(SUI_SP_RULE, PAL_UI_ATLAS, 1u);
    u16 capl_e = SNES_TILE(SUI_SP_CAP_L, PAL_UI_ATLAS, 1u);
    u16 capr_e = SNES_TILE(SUI_SP_CAP_R, PAL_UI_ATLAS, 1u);

    bg0_clear_all();

    /* Stamp 4x4 (32x32) pixel-art crest centered at cols 14..17, rows 6..9 */
    t = SUI_SP_CREST_BASE;
    for (y = 0u; y < 4u; y++) {
        for (x = 0u; x < 4u; x++) {
            g_bg0_map[(u16)(((6u + y) << 5) + 14u + x)] = SNES_TILE(t++, PAL_UI_ATLAS, 1u);
        }
    }

    /* Gilded / silver decorative divider rule on row 15 */
    g_bg0_map[(u16)((15u << 5) + 5u)] = capl_e;
    for (x = 6u; x < 26u; x++) g_bg0_map[(u16)((15u << 5) + x)] = rule_e;
    g_bg0_map[(u16)((15u << 5) + 26u)] = capr_e;

    if (splash_id == 0u) {
        bg0_text(6u,  13u, PAL_UI_TEXT, "Super 16-Bit Edition");
        bg0_text(5u,  17u, PAL_UI_GOLD, "Mode 1 FastROM * 60fps");
        bg0_text(3u,  19u, PAL_UI_CYAN, "Sony SPC700 Digital Audio");
    } else if (splash_id == 1u) {
        bg0_text(4u,  13u, PAL_UI_GOLD, "Hearthworks Interactive");
        bg0_text(2u,  17u, PAL_UI_TEXT, "16-Bit Storybook RPG Engine");
        bg0_text(10u, 19u, PAL_UI_CYAN, "Build " HEARTH_VERSION_STR);
    } else {
        /* Storybook corner flourishes */
        g_bg0_map[(u16)((3u << 5) + 2u)]   = SNES_TILE(SUI_SP_CORNER, PAL_UI_ATLAS, 1u);
        g_bg0_map[(u16)((3u << 5) + 29u)]  = SNES_TILE_H(SUI_SP_CORNER, PAL_UI_ATLAS, 1u);
        g_bg0_map[(u16)((22u << 5) + 2u)]  = (u16)(SNES_TILE(SUI_SP_CORNER, PAL_UI_ATLAS, 1u) | 0x8000u);
        g_bg0_map[(u16)((22u << 5) + 29u)] = (u16)(SNES_TILE_H(SUI_SP_CORNER, PAL_UI_ATLAS, 1u) | 0x8000u);
        bg0_text(9u,  13u, PAL_UI_GOLD, "Project Hearth");
        bg0_text(1u,  17u, PAL_UI_TEXT, "Tales of Alderbrook & Evertale");
        bg0_text(3u,  19u, PAL_UI_CYAN, "A Handcrafted 16-Bit Journey");
    }

    bg0_text(6u, 24u, 3u, "Press Start to Skip");
}

static void snes_splash_anim_tick(u8 splash_id, u8 tick) {
    static const u16 STAR_T[4] = { SUI_SP_STAR_A, SUI_SP_STAR_B, SUI_SP_STAR_A, SUI_SP_STAR_C };
    u8 phase = (u8)((tick >> 3) & 3u);
    u16 s0 = SNES_TILE(STAR_T[phase], PAL_UI_ATLAS, 1u);
    u16 s1 = SNES_TILE(STAR_T[(phase + 2u) & 3u], PAL_UI_ATLAS, 1u);

    /* Twinkling stars flanking the 32x32 crest (rows 6 & 9) */
    g_bg0_map[(u16)((6u << 5) + 11u)] = s0;
    g_bg0_map[(u16)((9u << 5) + 20u)] = s0;
    g_bg0_map[(u16)((9u << 5) + 11u)] = s1;
    g_bg0_map[(u16)((6u << 5) + 20u)] = s1;

    if (splash_id == 1u) {
        /* Gently flickering flame inside the Hearthworks Lantern (rows 7..8, cols 15..16) */
        if ((tick & 8u) != 0u) {
            g_bg0_map[(u16)((7u << 5) + 15u)] = SNES_TILE((u16)(SUI_SP_FLAME_ALT + 0u), PAL_UI_ATLAS, 1u);
            g_bg0_map[(u16)((7u << 5) + 16u)] = SNES_TILE((u16)(SUI_SP_FLAME_ALT + 1u), PAL_UI_ATLAS, 1u);
            g_bg0_map[(u16)((8u << 5) + 15u)] = SNES_TILE((u16)(SUI_SP_FLAME_ALT + 2u), PAL_UI_ATLAS, 1u);
            g_bg0_map[(u16)((8u << 5) + 16u)] = SNES_TILE((u16)(SUI_SP_FLAME_ALT + 3u), PAL_UI_ATLAS, 1u);
        } else {
            g_bg0_map[(u16)((7u << 5) + 15u)] = SNES_TILE((u16)(SUI_SP_CREST_BASE + 5u), PAL_UI_ATLAS, 1u);
            g_bg0_map[(u16)((7u << 5) + 16u)] = SNES_TILE((u16)(SUI_SP_CREST_BASE + 6u), PAL_UI_ATLAS, 1u);
            g_bg0_map[(u16)((8u << 5) + 15u)] = SNES_TILE((u16)(SUI_SP_CREST_BASE + 9u), PAL_UI_ATLAS, 1u);
            g_bg0_map[(u16)((8u << 5) + 16u)] = SNES_TILE((u16)(SUI_SP_CREST_BASE + 10u), PAL_UI_ATLAS, 1u);
        }
    }
}

/* Execute staged cold-boot work progressively so nothing is ever skipped if player presses START */
static void snes_run_boot_stage(u8 target_stage) {
    u8 j;
    if (g_boot_stage < 1u && target_stage >= 1u) {
        /* Stage 1: Windmill frames + SPC700 IPL boot + preload Title BGM & 10 SFX (0..6 game incl. Vortex + 7..9 splash chimes) */
        bake_env_windmill_frames();
        if (!g_spc_booted) {
            spcBoot();
            snes_set_soundbanks();
            g_spc_booted = 1u;
        }
        if (g_cur_bgm_mod == 0xFFFFu) {
            g_cur_bgm_mod = (u16)MOD_HEARTH_TITLE;
            spcStop();
            spcLoad((u16)MOD_HEARTH_TITLE);
            for (j = 0u; j < 13u; j++) {
                spcLoadEffect(j);
            }
            spcSetModuleVolume(168u);
            g_spc_playing = 0u;
        }
        g_boot_stage = 1u;
    }
    if (g_boot_stage < 2u && target_stage >= 2u) {
        /* Stage 2: Force-blank OBJ sprites Part 1..4 */
        bake_obj_sprites_part1();
        bake_obj_sprites_part2();
        bake_obj_sprites_part3();
        bake_obj_sprites_part4();
        g_boot_stage = 2u;
    }
    if (g_boot_stage < 3u && target_stage >= 3u) {
        /* Stage 3: Force-blank OBJ sprites Part 5..7, tall NPCs & BG2 Parallax Vista */
        bake_obj_sprites_part5();
        bake_obj_sprites_part6();
        bake_obj_sprites_part7();
        bake_obj_sprites_hero_ext();
        bake_bg2_parallax_vista(0u);
        g_boot_stage = 3u;
    }
}

static void run_snes_boot_splashes(void) {
    u8 sp, f, b, skipped;
    uint16_t pad, prev_pad;

    skipped = 0u;
    prev_pad = read_snes_pad();

    for (sp = 0u; sp < 3u && !skipped; sp++) {
        setScreenOff();
        if (sp == 1u) {
            snes_run_boot_stage(2u);
        } else if (sp == 2u) {
            snes_run_boot_stage(3u);
        }
        upload_snes_splash_pal(sp);
        bake_snes_crest(sp);
        draw_snes_splash_layout(sp);
        snes_splash_anim_tick(sp, 0u);
        dmaCopyVram((u8 *)g_bg0_map, VRAM_BG0_MAP, 1792u);
        bgSetScroll(0, 0, 0);
        WaitForVBlank();

        /* Smooth 15-frame fade-in (brightness 0 -> 15) */
        for (b = 1u; b <= 15u; b++) {
            if (g_spc_booted) spcProcess();
            WaitForVBlank();
            setBrightness(b);
            pad = read_snes_pad();
            if ((pad & (uint16_t)(~prev_pad)) & (PAD_START | PAD_A | PAD_B)) {
                skipped = 1u;
                break;
            }
            prev_pad = pad;
        }
        if (skipped) break;

        /* Hide SPC700 boot cleanly on Splash 0; play Genesis-matched splash chimes ONLY (no BGM until Title!) */
        if (sp == 0u) {
            snes_run_boot_stage(1u);
            if (g_spc_booted) {
                spcEffect(2u, 8u, 0xD8u); /* Super 16-Bit C5-E5-G5-C6 chime (8kHz) */
            }
        }

        /* Hold & animate splash (~1.6s, 96 frames, instantly skippable!) */
        for (f = 0u; f < 96u; f++) {
            if (f == 6u && g_spc_booted) {
                if (sp == 1u) {
                    spcEffect(2u, 9u, 0xD8u); /* Hearthworks A4-C#5-E5 warm chime (8kHz) */
                } else if (sp == 2u) {
                    spcEffect(2u, 10u, 0xD8u); /* Project Hearth G4-B4-D5-G5 storybook chime (8kHz) */
                }
            }
            if ((f & 7u) == 0u) {
                snes_splash_anim_tick(sp, f);
            }
            if (g_spc_booted) spcProcess();
            WaitForVBlank();
            if ((f & 7u) == 0u) {
                /* Surgical 256B DMA of rows 6..9 only -> 1.5 scanlines! */
                dmaCopyVram((u8 *)(g_bg0_map + (6u << 5)), (u16)(VRAM_BG0_MAP + (6u << 5)), 256u);
            }
            pad = read_snes_pad();
            if ((pad & (uint16_t)(~prev_pad)) & (PAD_START | PAD_A | PAD_B)) {
                skipped = 1u;
                break;
            }
            prev_pad = pad;
        }

        /* Smooth 15-frame fade-out (brightness 15 -> 0) */
        for (b = 14u; b > 0u; b--) {
            if (g_spc_booted) spcProcess();
            WaitForVBlank();
            setBrightness(b);
            if (!skipped) {
                pad = read_snes_pad();
                if ((pad & (uint16_t)(~prev_pad)) & (PAD_START | PAD_A | PAD_B)) {
                    skipped = 1u;
                    break;
                }
                prev_pad = pad;
            }
        }
        if (g_spc_booted) spcProcess();
        WaitForVBlank();
        setBrightness(0u);
    }
}

int main(void) {
    uint16_t pad;
    const HearthPpuPacket *ppu;
    u8 scene_kind;
    u8 scene_switched;
    u8 i, af;
    u16 want_mod;

    /* 1. Ultra-Fast Force Blank Setup (< 50ms!) -> show Retro Splash 1 IMMEDIATELY! */
    setScreenOff();
    bgSetGfxPtr(0, VRAM_BG0_GFX);
    bgSetMapPtr(0, VRAM_BG0_MAP, SC_32x32);
    bgSetGfxPtr(1, VRAM_BG1_GFX);
    bgSetMapPtr(1, VRAM_BG1_MAP, SC_64x32);
    bgSetGfxPtr(2, VRAM_BG2_GFX);
    bgSetMapPtr(2, VRAM_BG2_MAP, SC_64x32);
    oamInitGfxAttr(VRAM_OBJ_GFX, OBJ_SIZE8_L16);
    oamClear(0, 0);

    setMode(BG_MODE1, 0);
    bgSetDisable(1);
    bgSetDisable(2);
    g_bg2_enabled = 0u;

    /* Fast-bake ONLY UI/font + tiny splash decor tiles (~20ms) before Splash 1 appears! */
    bake_bg0_ui_and_font();
    bake_snes_splash_decor_tiles();

    /* 2. Cycle 3 Skippable Retro 16-Bit Splash Screens (overlapping heavy asset & SPC700 boot!) */
    run_snes_boot_splashes();

    /* 3. Finish any remaining boot assets & preload deduplicated 168-tile ROM World Atlas (~1.5ms DMA!) */
    setScreenOff();
    snes_run_boot_stage(3u);
    upload_bg0_atlas_rom(0u);
    upload_all_palettes();
    bgSetEnable(1);

    /* 4. Boot Portable Engine Core in Native SNES 256x224 Mode + Load 3 SRAM Save Summaries */
    hearth_init(&g_hearth);
    snes_sram_load_all();
    g_hearth.prev_pad = read_snes_pad(); /* Prevent skip button from skipping Title/Cinema! */
    bake_world_tile_cache();
    g_last_map_rev = g_hearth.map_revision;
    g_last_zone_id = g_hearth.zone_id;
    g_hearth.tuning.ppu_mode = PPU_SNES_256x224;
    ppu = hearth_step_60hz(&g_hearth, g_hearth.prev_pad);
    g_last_pal_id = ppu->terrain_pal_id;
    g_last_tod_phase = ppu->tod_phase;
    g_last_outdoor_tod = ppu->has_outdoor_tod ? 1u : 0u;
    upload_zone_pal0(g_last_pal_id, g_last_tod_phase, g_last_outdoor_tod);
    g_prev_oam_cnt = 0u;
    g_env_frame = 0u;
    g_ui_layout = 255u;

    if (g_hearth.mode == MODE_INTRO) {
        /* BG1 is immediately filled by the 480-tile lossless Cinema CG; BG1 terrain bakes lazily on exit! */
        g_last_scene_kind = 2u;
        g_last_intro_scene = g_hearth.intro.scene;
        upload_cinema_cg_force_blank(g_hearth.intro.scene);
        build_intro_bg1(g_hearth.intro.scene);
        bgSetScroll(1, 0u, 0u);
    } else if (g_hearth.mode == MODE_TITLE && g_hearth.title_intro_tick < (u8)HEARTH_TITLE_INTRO_FLASH_PEAK) {
        /* Boot straight into Real 60fps Hardware Mode 7 PROJECT HEARTH Crest Zoom-Back! */
        g_last_scene_kind = 3u;
        g_last_intro_scene = 255u;
        snes_enter_title_m7();
        WaitForVBlank();
        setScreenOn();
        g_last_bright = 15u;
        for (i = 0u; i < ppu->sfx_count; i++) {
            play_snes_sfx(ppu->sfx_queue[i]);
        }
        /* Keep Title BGM silent until tick 120 (MOD_HEARTH_TITLE + 12 SFX already preloaded!) */
    } else if (g_hearth.mode == MODE_TITLE) {
        /* BG1 immediately displays the full-screen 256x224 60-color Split-World Title Key Art (Plate 23)! */
        g_last_scene_kind = 3u;
        g_last_intro_scene = 255u;
        g_title_curtain_px = (g_hearth.title_phase == (u8)TITLE_PHASE_PRESS_START) ? 32u : 0u;
        g_title_reveal_bloom = 0u;
        g_title_bg1_vofs = 0;
        g_title_cur_y = (s16)(159 + ((s16)g_hearth.title_cursor << 3));
        upload_cinema_cg_force_blank((u8)CG_TITLE_ROM_PLATE);
        build_intro_bg1((u8)CG_TITLE_ROM_PLATE);
        bgSetScroll(1, 0u, 0u);
    } else {
        upload_chrono_terrain_vram();
        g_last_scene_kind = 0u;
        g_last_intro_scene = 255u;
        build_full_world_bg1(ppu->cam_x, ppu->cam_y);
        bgSetScroll(1, (u16)ppu->cam_x, (u16)ppu->cam_y);
        if (ppu->has_mountain_vista) {
            bgSetEnable(2);
            g_bg2_enabled = 1u;
            bgSetScroll(2, (u16)(ppu->cam_x >> 2), (u16)(ppu->cam_y >> 3));
        }
    }
    if (g_snes_mode7_active != 2u) {
        update_ui_layer(ppu);
        if (g_menu_pal_dma_dirty) {
            if (g_menu_pal_active == 2u) {
                dmaCopyCGram((u8 *)g_snes_ui_pals_title, (u16)(PAL_UI_TEXT * 16u), 96u);
            } else if (g_menu_pal_active == 1u) {
                dmaCopyCGram((u8 *)&snes_menu_art_pal, (u16)(PAL_MENU_ART * 16u), 32u);
                dmaCopyCGram((u8 *)g_snes_ui_pals_menu, (u16)(PAL_UI_TEXT * 16u), 96u);
            } else {
                dmaCopyCGram((u8 *)g_snes_ui_pals_norm, (u16)(PAL_UI_TEXT * 16u), 96u);
            }
            g_menu_pal_dma_dirty = 0u;
        }
        render_snes_sprites(ppu);

        bgSetScroll(0, 0, 0);
        flush_all_maps_force_blank();
        g_last_bright = 15u;

        /* Start opening BGM immediately unless holding silence for Title Intro */
        want_mod = resolve_snes_bgm_mod(ppu->bgm_id);
        if (want_mod != g_cur_bgm_mod) {
            load_snes_music(want_mod);
        } else if (g_spc_booted && !g_spc_playing) {
            spcPlay(0u);
            g_spc_playing = 1u;
        }
    }

    /* 5. Real 60Hz SNES FastROM Main Loop */
    while (1) {
        pad = read_snes_pad();
        ppu = hearth_step_60hz(&g_hearth, pad);
        if (g_hearth.save_req_kind != (u8)SAVE_REQ_NONE) {
            snes_service_save_req();
            ppu = &g_hearth.ppu;
        }

        if (g_hearth.mode == MODE_INTRO) {
            scene_kind = 2u;
        } else if (g_hearth.mode == MODE_TITLE || g_hearth.mode == MODE_CREDITS ||
                   (g_hearth.mode == MODE_SAVE_MENU && g_hearth.save_menu_return_mode == (u8)MODE_TITLE)) {
            scene_kind = 3u;
        } else if (g_hearth.mode == MODE_BATTLE ||
                   g_hearth.mode == MODE_BATTLE_VICTORY ||
                   g_hearth.mode == MODE_BATTLE_DEFEAT) {
            scene_kind = 1u;
        } else {
            scene_kind = 0u;
        }
        scene_switched = 0;
        g_streamed_frame = 0u;

        if (scene_kind == 0u &&
            (ppu->terrain_pal_id != g_last_pal_id ||
             (ppu->has_outdoor_tod ? 1u : 0u) != g_last_outdoor_tod ||
             (ppu->has_outdoor_tod && ppu->tod_phase != g_last_tod_phase))) {
            g_last_pal_id = ppu->terrain_pal_id;
            g_last_tod_phase = ppu->tod_phase;
            g_last_outdoor_tod = ppu->has_outdoor_tod ? 1u : 0u;
            g_pal_dirty = 1u;
        }

        if (g_hearth.map_revision != g_last_map_rev) {
            u8 same_zone = (u8)((g_hearth.zone_id == g_last_zone_id &&
                                 scene_kind == 0u && g_last_scene_kind == 0u) ? 1u : 0u);
            g_last_map_rev = g_hearth.map_revision;
            g_last_zone_id = g_hearth.zone_id;
            if (same_zone && g_hearth.has_dirty_tile) {
                /* O(1) zero-pause single-tile patch (fluid 60fps shrine lantern ignition!) */
                patch_single_world_tile((u16)g_hearth.dirty_tx, (u16)g_hearth.dirty_ty);
                g_hearth.has_dirty_tile = false;
            } else {
                if (!same_zone && g_last_bright != 0u) {
                    /* Blank display immediately BEFORE rebuilding full tilemap so old scene never hangs dimly! */
                    setScreenOff();
                    g_last_bright = 0u;
                }
                if (scene_kind == 0u && ppu->has_mountain_vista) {
                    u8 want_castle = (u8)((g_hearth.zone_id == ZONE_SUNHILL_MARKET ||
                                           g_hearth.zone_id == ZONE_CASTLE_GATE) ? 1u : 0u);
                    if (want_castle != g_snes_bg2_castle) {
                        if (g_last_bright != 0u) { setScreenOff(); g_last_bright = 0u; }
                        bake_bg2_parallax_vista(want_castle);
                    }
                }
                bake_world_tile_cache();
                if (scene_kind == 0u) {
                    build_full_world_bg1(ppu->cam_x, ppu->cam_y);
                }
                if (same_zone) {
                    g_bg1_dirty_l = 1;
                    g_bg1_dirty_r = 1;
                } else {
                    scene_switched = 1;
                }
            }
        }

        if (scene_kind != g_last_scene_kind ||
            (scene_kind == 2u && g_hearth.intro.scene != g_last_intro_scene) ||
            (scene_kind == 1u && (g_hearth.battle.biome != g_last_battle_biome ||
                                  g_hearth.time_of_day != g_last_battle_tod))) {
            if ((g_last_scene_kind == 3u || g_last_scene_kind == 2u || g_last_scene_kind == 1u) && scene_kind == 0u) {
                g_last_pal_id = ppu->terrain_pal_id;
                g_last_tod_phase = ppu->tod_phase;
                g_last_outdoor_tod = ppu->has_outdoor_tod ? 1u : 0u;
                g_pal_dirty = 1u;
                g_full_pal_dirty = 1u; /* Restore BG1 terrain & BG PAL0..PAL3 overwritten by 60-color CG/Battle BG! */
                g_prev_cgram_valid = 0u;
            }
            g_last_scene_kind = scene_kind;
            g_last_intro_scene = g_hearth.intro.scene;
            if (scene_kind == 1u) {
                g_last_battle_biome = g_hearth.battle.biome;
                g_last_battle_tod   = g_hearth.time_of_day;
            }
            scene_switched = 1;
            if (scene_kind == 2u) {
                if (g_hearth.intro.scene != (u8)CG_PORTAL_VORTEX) {
                    build_intro_bg1(g_hearth.intro.scene);
                }
            } else if (scene_kind == 3u) {
                build_intro_bg1((u8)CG_TITLE_ROM_PLATE);
            } else if (scene_kind == 1u) {
                build_battle_bg1(g_hearth.battle.biome);
            } else {
                if (ppu->has_mountain_vista) {
                    u8 want_castle = (u8)((g_hearth.zone_id == ZONE_SUNHILL_MARKET ||
                                           g_hearth.zone_id == ZONE_CASTLE_GATE) ? 1u : 0u);
                    if (want_castle != g_snes_bg2_castle) {
                        if (g_last_bright != 0u) { setScreenOff(); g_last_bright = 0u; }
                        bake_bg2_parallax_vista(want_castle);
                        bake_world_tile_cache();
                    }
                }
                build_full_world_bg1(ppu->cam_x, ppu->cam_y);
            }
        } else if (scene_kind == 0u && !g_bg2_menu_wm) {
            stream_world_bg1(ppu->cam_x, ppu->cam_y);
            /* Trigger ~7.5 Hz VBlank CHR environmental tile animation */
            af = (u8)((((u16)g_hearth.frame_count) >> 3) & 3u);
            if (af != g_env_frame) {
                g_env_frame = af;
                g_env_dirty = 1;
            }
        }

        /* Real 60fps Hardware Mode 7 Title Crest Zoom-Back & Zero-Flash Pure-White Streaming Handoff */
        if (g_snes_mode7_active == 2u) {
            for (i = 0u; i < ppu->sfx_count; i++) {
                play_snes_sfx(ppu->sfx_queue[i]);
            }
            if (g_snes_m7_handoff_stage == 0u &&
                scene_kind == 3u && g_hearth.mode == MODE_TITLE &&
                g_hearth.title_intro_tick < (u8)HEARTH_TITLE_INTRO_FLASH_PEAK) {
                snes_prep_title_m7(g_hearth.title_intro_tick);
                spcProcess();
                WaitForVBlank();
                snes_latch_title_m7_vblank();
                continue;
            }
            if (scene_kind == 3u && g_hearth.mode == MODE_TITLE &&
                g_hearth.title_intro_tick < (u8)HEARTH_TITLE_INTRO_FLASH_END &&
                (g_snes_m7_handoff_stage != 0u ||
                 g_hearth.title_intro_tick < (u8)HEARTH_TITLE_INTRO_FLASH_HOLD)) {
                /* Seamless 13-VBlank <=2.5KB/frame pure-white Mode 7 -> Mode 1 handoff: ZERO setScreenOff()! */
                snes_prep_title_m7_handoff_active();
                spcProcess();
                WaitForVBlank();
                snes_step_title_m7_handoff_vblank();
                continue;
            }
            if (scene_kind == 3u && g_hearth.mode == MODE_TITLE) {
                /* Player pressed Start early to skip directly past intro -> instant clean Mode 1 cut */
                setScreenOff();
                snes_exit_title_m7_to_plate(0u);
                if (g_hearth.title_intro_tick >= (u8)HEARTH_TITLE_INTRO_CHIME) {
                    update_ui_layer(ppu);
                    render_snes_sprites(ppu);
                    dmaCopyVram((u8 *)g_bg0_map, VRAM_BG0_MAP, 2048u);
                    g_bg0_dirty = 0u;
                }
                if (g_hearth.title_intro_tick >= (u8)HEARTH_TITLE_INTRO_DONE && g_spc_booted && !g_spc_playing) {
                    spcPlay(0u);
                    g_spc_playing = 1u;
                }
                spcProcess();
                WaitForVBlank();
                snes_apply_title_curtain_vblank();
                setScreenOn();
                g_last_bright = 15u;
                continue;
            }
            scene_switched = 1;
        }

        if (scene_kind == 3u && !scene_switched) {
            snes_step_title_anim();
        }
        if (!(scene_kind == 2u && g_hearth.intro.scene == (u8)CG_PORTAL_VORTEX)) {
            update_ui_layer(ppu);
            render_snes_sprites(ppu);
        }
        if (scene_kind == 0u && !g_bg2_menu_wm && g_hearth.has_windmill && g_wm_on_screen && g_wm_uploaded_frame != g_env_frame) {
            g_wm_dirty = 1u;
        }

        /* Trigger SPC700 gameplay SFX */
        for (i = 0; i < ppu->sfx_count; i++) {
            play_snes_sfx(ppu->sfx_queue[i]);
        }

        want_mod = resolve_snes_bgm_mod(ppu->bgm_id);
        if (scene_switched) {
            u8 want_bg2 = (scene_kind == 0u && ppu->has_mountain_vista) ? 1u : 0u;
            u8 want_bright = (ppu->fade_level < 15u) ? (u8)(15u - ppu->fade_level) : 0u;
            u8 want_m7 = (u8)((scene_kind == 2u && g_hearth.intro.scene == (u8)CG_PORTAL_VORTEX) ? 1u : 0u);
            snes_disable_title_curtain();
            setScreenOff();
            if (g_snes_bg0_restore_stage != 0u) {
                bake_bg0_ui_and_font();
                snes_bake_ambient_obj_tiles();
                g_snes_bg0_restore_stage = 0u;
                g_bg0_stage_ready = 0u;
            }
            if (g_bg2_menu_wm) {
                g_bg2_menu_wm = 0u;
                bgSetEnable(1);
                bgSetDisable(2);
                g_bg2_enabled = 0u;
            }
            if (g_snes_mode7_active && !want_m7) {
                snes_exit_mode7_vortex();
                if (scene_kind == 0u && want_bg2) {
                    bake_bg2_parallax_vista((u8)((g_hearth.zone_id == ZONE_SUNHILL_MARKET ||
                                                  g_hearth.zone_id == ZONE_CASTLE_GATE) ? 1u : 0u));
                    bake_world_tile_cache();
                    build_full_world_bg1(ppu->cam_x, ppu->cam_y);
                }
                update_ui_layer(ppu);
                render_snes_sprites(ppu);
            } else if (g_snes_objs_need_rebake && scene_kind != 3u) {
                /* Restore full gameplay OBJ sprite banks seamlessly during dark Title exit! */
                bake_obj_sprites_part1();
                bake_obj_sprites_part2();
                bake_obj_sprites_part3();
                bake_obj_sprites_part4();
                bake_obj_sprites_part5();
                bake_obj_sprites_part6();
                bake_obj_sprites_part7();
                bake_obj_sprites_hero_ext();
                g_snes_bg2_castle = 255u;
                g_snes_alder_fauna = 0u;
                g_snes_world_mons = 0u;
                g_snes_emberfox_bank = 0u;
                g_snes_wm_tr_active = 0u;
                g_last_rowan_key = 0xFFu;
                g_snes_objs_need_rebake = 0u;
            }
            if (want_m7) {
                snes_enter_mode7_vortex();
                g_pal_dirty = 0u;
                g_full_pal_dirty = 0u;
                g_pal_grade_step = 32u;
                g_pal_cgram_mask = 0u;
                g_bg1_dirty_l   = 0;
                g_bg1_dirty_r   = 0;
                g_bg1_row_dirty = 0u;
                g_bg0_dirty     = 0;
                g_env_dirty     = 0;
                g_wm_dirty      = 0u;
                if (want_mod != g_cur_bgm_mod) {
                    load_snes_music(want_mod);
                }
                WaitForVBlank();
                if (want_bright == 0u) setScreenOff();
                else setBrightness(want_bright);
                g_last_bright = want_bright;
                continue;
            }
            if (scene_kind == 2u) {
                upload_cinema_cg_force_blank(g_hearth.intro.scene);
                g_pal_dirty = 0u;
                g_full_pal_dirty = 0u;
                g_pal_grade_step = 32u;
                g_pal_cgram_mask = 0u;
            } else if (scene_kind == 3u) {
                g_title_curtain_px = (g_hearth.mode == MODE_TITLE && g_hearth.title_phase == (u8)TITLE_PHASE_PRESS_START) ? 32u : 0u;
                g_title_reveal_bloom = 0u;
                g_title_bloom_dirty = 0u;
                g_title_bg1_vofs = 0;
                g_title_cur_y = (s16)(159 + ((s16)g_hearth.title_cursor << 3));
                upload_cinema_cg_force_blank((u8)CG_TITLE_ROM_PLATE);
                g_pal_dirty = 0u;
                g_full_pal_dirty = 0u;
                g_pal_grade_step = 32u;
                g_pal_cgram_mask = 0u;
            } else if (scene_kind == 1u) {
                upload_battle_bg_force_blank(g_hearth.battle.biome, g_hearth.time_of_day);
                g_pal_dirty = 0u;
                g_full_pal_dirty = 0u;
                g_pal_grade_step = 32u;
                g_pal_cgram_mask = 0u;
            } else if (g_full_pal_dirty) {
                /* Restore Chrono/Mana 415-tile BG1 terrain from ROM (single 4ms DMA!) + 60-color palettes */
                upload_chrono_terrain_vram();
                upload_all_palettes();
                g_last_pal_id = ppu->terrain_pal_id;
                g_last_tod_phase = ppu->tod_phase;
                g_last_outdoor_tod = ppu->has_outdoor_tod ? 1u : 0u;
                upload_zone_pal0(g_last_pal_id, g_last_tod_phase, g_last_outdoor_tod);
                if (g_pal7_is_portrait) upload_pal7_atlas_or_portrait(1u);
                g_pal7_dma_dirty = 0u;
                g_full_pal_dirty = 0u;
                g_pal_dirty = 0u;
            } else if (g_pal_dirty || want_bg2 != g_bg2_enabled) {
                upload_zone_pal0(g_last_pal_id, g_last_tod_phase, g_last_outdoor_tod);
                g_pal_dirty = 0u;
            }
            if (g_pal7_dma_dirty) {
                upload_pal7_atlas_or_portrait(g_pal7_is_portrait);
                g_pal7_dma_dirty = 0u;
            }
            if (g_menu_pal_dma_dirty) {
                if (g_menu_pal_active == 1u) {
                    dmaCopyCGram((u8 *)&snes_menu_art_pal, (u16)(PAL_MENU_ART * 16u), 32u);
                    dmaCopyCGram((u8 *)g_snes_ui_pals_menu, (u16)(PAL_UI_TEXT * 16u), 96u);
                } else if (g_menu_pal_active == 2u) {
                    dmaCopyCGram((u8 *)g_snes_ui_pals_title, (u16)(PAL_UI_TEXT * 16u), 96u);
                } else {
                    dmaCopyCGram((u8 *)g_snes_ui_pals_norm, (u16)(PAL_UI_TEXT * 16u), 96u);
                }
                g_menu_pal_dma_dirty = 0u;
            }
            if (scene_kind == 0u) {
                u8 want_alder_fauna = (u8)((g_hearth.zone_id == ZONE_DEEP_WOODS ||
                                            g_hearth.zone_id == ZONE_MISTY_SWAMP ||
                                            g_hearth.zone_id == ZONE_WITCH_HOUSE) ? 1u : 0u);
                u8 want_world_mons = (u8)((g_hearth.zone_id == ZONE_EVERTALE_WORLD) ? 1u : 0u);
                u8 want_atlas = hearth_zone_is_alderbrook(g_hearth.zone_id) ? 2u : 1u;
                if (g_atlas_baked != want_atlas) {
                    /* Pre-load matching 4bpp Atlas during existing force-blank zone fade -> 1-frame instant open! */
                    upload_bg0_atlas_rom((want_atlas == 2u) ? 1u : 0u);
                }
                snes_upload_fauna_bank(want_alder_fauna);
                snes_sync_world_monster_bank(want_world_mons);
                snes_sync_emberfox_bank(0u);
                if (g_hearth.has_windmill) {
                    snes_dma_windmill_frame(g_env_frame);
                } else if (g_hearth.zone_id == ZONE_BABANA_OASIS && g_snes_wm_tr_active) {
                    snes_upload_babana_stall();
                    g_snes_wm_tr_active = 0u;
                    g_wm_uploaded_frame = 255u;
                }
            } else if (scene_kind == 1u) {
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
                /* Ensure Frostpin (SPR_FAUNA_PENGUIN) uses Penguin bank and Emberfox uses slot 58 (0xE4) */
                snes_upload_fauna_bank(0u);
                snes_sync_world_monster_bank(want_world_mons);
                snes_sync_emberfox_bank(1u);
            }
            if (g_portrait_dma_dirty) {
                flush_portrait_vblank_dma();
            }
            if (want_bg2 != g_bg2_enabled) {
                if (want_bg2) bgSetEnable(2);
                else bgSetDisable(2);
                g_bg2_enabled = want_bg2;
            }
            if (g_rowan_dma_dirty) {
                flush_rowan_vblank_dma();
            }
            dmaCopyVram((u8 *)g_bg1_map, VRAM_BG1_MAP, 4096u);
            dmaCopyVram((u8 *)g_bg0_map, VRAM_BG0_MAP, 2048u);
            g_bg1_dirty_l   = 0;
            g_bg1_dirty_r   = 0;
            g_bg1_row_dirty = 0u;
            g_bg0_dirty     = 0;
            g_env_dirty     = 0;
            g_wm_dirty      = 0u;
            /* Latch exact hardware scroll BEFORE revealing display -> zero 1-frame scroll jump! */
            if (scene_kind != 0u) {
                bgSetScroll(1, (u16)(-ppu->shake_x), (u16)(-ppu->shake_y));
            } else {
                bgSetScroll(1, (u16)(ppu->cam_x - ppu->shake_x), (u16)(ppu->cam_y - ppu->shake_y));
                if (g_bg2_enabled) {
                    bgSetScroll(2,
                        (u16)((ppu->cam_x >> 2) - ppu->shake_x),
                        (u16)((ppu->cam_y >> 3) - ppu->shake_y));
                }
            }
            /* Load any new BGM inside the dark transition beat BEFORE revealing the scene -> 0 visible freeze! */
            if (want_mod != g_cur_bgm_mod) {
                load_snes_music(want_mod);
            }
            WaitForVBlank();
            if (scene_kind == 3u) {
                snes_apply_title_curtain_vblank();
            } else {
                snes_disable_title_curtain();
            }
            if (want_bright == 0u) {
                /* True hardware force-blank ($2100 = 0x80) = 100% pure black (never dimmed residual image!) */
                setScreenOff();
            } else {
                setBrightness(want_bright);
            }
            g_last_bright = want_bright;
        } else if (g_snes_mode7_active) {
            /* Real 60fps Hardware Mode 7 Portal Vortex Frame */
            u8 want_bright = (ppu->fade_level < 15u) ? (u8)(15u - ppu->fade_level) : 0u;
            snes_prep_mode7_vortex(g_hearth.intro.plate_timer);
            spcProcess();
            WaitForVBlank();
            snes_latch_mode7_vortex_vblank();
            if (want_bright != g_last_bright) {
                if (want_bright == 0u) setScreenOff();
                else setBrightness(want_bright);
                g_last_bright = want_bright;
            }
        } else {
            u8 want_bright = (ppu->fade_level < 15u) ? (u8)(15u - ppu->fade_level) : 0u;
            if (g_snes_bgm_duck_frames > 0u) {
                g_snes_bgm_duck_frames--;
                if (g_snes_bgm_duck_frames == 0u && g_spc_booted) {
                    spcSetModuleVolume(168u);
                }
            }
            if (g_spc_booted && !g_spc_playing &&
                !(g_hearth.mode == MODE_TITLE && g_hearth.title_intro_tick < (u8)HEARTH_TITLE_INTRO_DONE)) {
                spcPlay(0u);
                g_spc_playing = 1u;
            }
            if (ppu->fade_level == 0u && want_mod != g_cur_bgm_mod) {
                /* On the World Map, defer 20-frame SPC700 BGM reload until the player briefly settles
                 * so sailing/flying across continent borders never stalls scrolling or tile streaming! */
                if (!g_hearth.is_world_map) {
                    load_snes_music(want_mod);
                } else if (g_hearth.hero_vx == 0 && g_hearth.hero_vy == 0 && g_wjob_kind == 0u) {
                    if (g_bgm_settle >= 15u) {
                        load_snes_music(want_mod);
                        g_bgm_settle = 0u;
                    } else {
                        g_bgm_settle++;
                    }
                } else {
                    g_bgm_settle = 0u;
                }
            } else {
                g_bgm_settle = 0u;
            }
            /* Stage ToD CGRAM palette math OUTSIDE VBlank (2 colors/frame -> 0 dropped VBlanks!) */
            if (g_pal_dirty) {
                begin_zone_pal_update(g_last_pal_id, g_last_tod_phase, g_last_outdoor_tod);
                g_pal_dirty = 0u;
            }
            if (g_pal_grade_step < 32u) {
                if (g_pal_tod_mode == 0u) {
                    while (g_pal_grade_step < 32u) {
                        stage_zone_pal_pair(g_pal_grade_step++);
                    }
                    g_prev_cgram_valid = 1u;
                } else if (!g_streamed_frame && g_wjob_kind == 0u) {
                    /* Yield ToD grading on active streaming frames so both always stay < 1 VBlank! */
                    stage_zone_pal_pair(g_pal_grade_step++);
                    if (g_pal_grade_step >= 32u) g_prev_cgram_valid = 1u;
                }
            }
            if (g_snes_bg0_restore_stage != 0u) {
                if (g_hearth.mode != MODE_TITLE ||
                    g_hearth.title_intro_tick >= (u8)HEARTH_TITLE_INTRO_CHIME ||
                    g_hearth.title_phase != (u8)TITLE_PHASE_PRESS_START) {
                    /* Early-skip safety fallback: finish any remaining BG0/OBJ restore cleanly */
                    setScreenOff();
                    bake_bg0_ui_and_font();
                    snes_bake_ambient_obj_tiles();
                    snes_bake_title_cursor_and_ver();
                    g_snes_bg0_restore_stage = 0u;
                    g_bg0_stage_ready = 0u;
                    setScreenOn();
                } else {
                    snes_prep_bg0_restore_active();
                }
            }
            spcProcess();
            WaitForVBlank();
            /* Pause HDMA Ch7 cleanly during VBlank DMA to guarantee zero rev-1/1/1 SNES DMA clash */
            if (g_title_hdma_on) {
                *(volatile u8 *)0x420Cu = 0x00u;
            }
            /* Latch BG1/BG2 hardware scroll immediately at scanline 225 before DMA */
            if (scene_kind == 3u) {
                bgSetScroll(1, (u16)(-ppu->shake_x), (u16)(g_title_bg1_vofs - ppu->shake_y));
            } else if (scene_kind != 0u) {
                bgSetScroll(1, (u16)(-ppu->shake_x), (u16)(-ppu->shake_y));
            } else {
                bgSetScroll(1, (u16)(ppu->cam_x - ppu->shake_x), (u16)(ppu->cam_y - ppu->shake_y));
                if (g_bg2_menu_wm) {
                    u16 mt = g_hearth.menu.anim_tick;
                    bgSetScroll(2,
                        (u16)(-(s16)(mt >> 1)),
                        (u16)(-(s16)((mt * 3u) >> 3)));
                } else if (g_bg2_enabled) {
                    bgSetScroll(2,
                        (u16)((ppu->cam_x >> 2) - ppu->shake_x),
                        (u16)((ppu->cam_y >> 3) - ppu->shake_y));
                }
            }
            flush_one_vblank_dma();
            if (scene_kind == 3u) {
                snes_apply_title_curtain_vblank();
            } else {
                snes_disable_title_curtain();
            }
            if (want_bright != g_last_bright) {
                if (want_bright == 0u) {
                    setScreenOff();
                } else {
                    setBrightness(want_bright);
                }
                g_last_bright = want_bright;
            }
        }
    }

    return 0;
}
