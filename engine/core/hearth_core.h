/* ============================================================================
 * hearth_core.h — Project Hearth Platform-Agnostic 16-Bit Simulation Core
 *
 * Pure C99/C89. Zero dynamic allocation. Zero floating-point simulation math.
 * Pass a pointer to a static/stack HearthState (fits comfortably inside
 * Sega Genesis 64KB RAM and SNES 128KB WRAM!).
 * ============================================================================ */

#ifndef HEARTH_CORE_H
#define HEARTH_CORE_H

#include "hearth_data.h"
#include "hearth_prng.h"
#include "hearth_types.h"

typedef struct {
    /* World ROM/RAM Map Buffers (rebuilt in-place per active zone; up to 88x56!) */
    uint8_t map_bg1[HEARTH_MAX_MAP_CELLS];
    uint8_t map_bg2[HEARTH_MAX_MAP_CELLS];
    uint8_t map_col[HEARTH_MAX_MAP_CELLS];

    /* Tuning & Deterministic State */
    HearthTuning tuning;
    HearthPrng   prng;
    uint8_t      mode;
    uint32_t     frame_count;
    uint16_t     prev_pad;

    /* Multi-Zone World & Story Progression */
    uint8_t      zone_id;
    uint8_t      map_w;
    uint8_t      map_h;
    uint8_t      world_region_id; /* Active continent on 256x192 globe (0..6) */
    uint8_t      globe_enemy_region; /* Region currently owning active field_enemies[] */
    uint8_t      active_vehicle;  /* VEH_FOOT..VEH_SPACESHIP */
    uint8_t      vehicle_unlocked_mask; /* Bitmask of story-unlocked travel tiers */
    bool         atlas_open;      /* Toggleable World Atlas minimap overlay */
    uint8_t      atlas_cursor;    /* Selected continent index (0..6) for Designer Atlas warp */
    bool         deep_sea_hint_shown;
    bool         designer_sandbox;/* True when launched via Explore Evertale (Designer) */
    uint8_t      planks_found_mask; /* bits 0..2: 3 Sun-Cedar Driftwood Planks at Timber Pier */
    uint8_t      terrain_pal_id;
    uint8_t      bgm_id;
    uint8_t      time_of_day;     /* TOD_MORNING..TOD_NIGHT */
    uint16_t     tod_phase;       /* 0..1023 ultra-smooth time-of-day step (256 steps per quarter!) */
    uint8_t      day_subtick;     /* 0..55 frame counter per tod_phase step (~0.93s/step = ~16m/day) */
    bool         tod_locked;      /* True during story-locked scenes (e.g. Ch1 night Mido chase) */
    bool         zone_is_dark;
    bool         has_mountain_vista;
    bool         has_outdoor_tod;
    bool         is_world_map;
    uint8_t      zone_banner_frames;
    uint8_t      story_stage;
    uint8_t      ch1_step;        /* 0..8 Chapter 1 Alderbrook & Woods progression */
    uint8_t      ch2_step;        /* 0..7 Chapter 2 Evertale Globe, Sunhill & Raft Expedition */
    uint8_t      ch1_errands_mask;/* bit0=Maple Loaf, bit1=Barnaby Thermos, bit2=Jasper Met */
    uint8_t      woods_shrines_mask; /* bits 0..2: 3 lantern markers in Whispering Woods */
    uint8_t      alder_cg_seen_mask; /* bits 0..3: Station, Graveyard, Silverfall, Briarmire CGs */
    uint8_t      swamp_herbs_mask;   /* bits 0..2: 3 Glowing Moon-Reeds in Briarmire Swamp */
    bool         has_milo_bell;   /* Mido's heirloom brass bell & pressed oak leaf */
    uint8_t      map_revision;
    uint8_t      dirty_tx;        /* In-place single-tile edit X (e.g. shrine lantern lit) */
    uint8_t      dirty_ty;        /* In-place single-tile edit Y */
    bool         has_dirty_tile;  /* True when map_revision changed only 1 tile in-place */
    uint8_t      warp_fade;       /* 0..15 fade out/in on zone warp */
    uint8_t      nap_timer;       /* >0 during bed nap fade-out, lullaby jingle & fade-in */
    bool         warp_pending;
    uint8_t      warp_dst_zone;
    uint16_t     warp_dst_tx;
    uint16_t     warp_dst_ty;
    bool         flashback_triggered;

    /* Active Zone Interactive Props & Portals */
    HearthPortal    portals[HEARTH_MAX_PORTALS];
    HearthFishSpot  fish_spot;
    HearthChestProp chest;
    uint8_t         waystone_tx, waystone_ty;
    bool            has_waystone;
    uint8_t         sign_tx, sign_ty;
    bool            has_sign;
    bool            has_windmill;
    bool            has_locomotive;
    uint8_t         loco_tx, loco_ty;

    /* Hero Fixed-Point 16.8 State */
    fp16_t   hero_fx, hero_fy;
    fp16_t   hero_vx, hero_vy;
    uint8_t  hero_dir;
    uint16_t hero_anim_tick;
    uint8_t  hero_step_timer;
    bool     hero_dashing;
    bool     auto_dash;
    bool     dpad_sprint;
    uint8_t  dash_tap_timer;
    uint8_t  dpad_tap_timer;
    uint8_t  dpad_tap_mask;
    uint8_t  dpad_idle_frames;
    uint8_t  hero_pose;
    uint8_t  active_npc_slots;
    uint8_t  active_enemy_slots;
    uint8_t  active_portal_slots;
    uint8_t  hero_emote;
    uint8_t  hero_emote_frames;
    uint8_t  hero_safe_frames;

    /* Pip Breadcrumb Circular Trail */
    fp16_t   trail_x[HEARTH_TRAIL_LEN];
    fp16_t   trail_y[HEARTH_TRAIL_LEN];
    uint8_t  trail_head;
    fp16_t   pip_fx, pip_fy;
    uint8_t  pip_dir;
    uint8_t  pip_emote;
    uint8_t  pip_emote_frames;
    bool     pip_visible;
    int16_t  pip_hop_z_fp;       /* 16.8 vertical bounce height above floor (0 = grounded) */
    int16_t  pip_hop_vz_fp;      /* 16.8 vertical bounce velocity */
    uint8_t  pip_squash_frames;  /* crouched squash frames on takeoff/landing */
    uint8_t  pip_idle_hop_cd;    /* cheerful Mr. Drippy idle hop countdown */

    /* Camera & Screen Juice Registers */
    fp16_t   cam_fx, cam_fy;
    bool     cam_override;
    fp16_t   cam_start_fx, cam_start_fy;
    fp16_t   cam_target_fx, cam_target_fy;
    uint8_t  cam_pan_frame, cam_pan_dur;
    uint8_t  shake_intensity, shake_frames;
    uint8_t  hitstop_frames;
    uint8_t  flash_level;

    /* Party, Economy, Inventory & Heart Locket Flags */
    HearthPartyMember party[HEARTH_MAX_PARTY];
    uint8_t  party_count;
    uint8_t  active_slot;
    uint8_t  hero_level;
    uint16_t hero_exp;
    uint16_t exp_to_next;
    uint8_t  tamed_count;
    uint8_t  spirit_gauge;     /* 0..100 persistent FFVII-style Spirit Limit Break gauge */
    uint16_t guilders;
    uint8_t  potions;
    uint8_t  star_drops;
    uint8_t  snacks;
    uint8_t  babanas;
    uint8_t  lure_tier;
    uint8_t  fish_bag[HEARTH_FISH_SPECIES];
    uint16_t fish_total_caught;
    uint16_t chests_opened_mask;
    bool     flag_has_courage;
    bool     flag_guard_mended;
    bool     flag_chest_opened;
    bool     flag_elder_seen;
    bool     flag_boss_defeated;
    bool     flag_has_wand;
    bool     flag_has_familiar;      /* False until Rowan bonds first Familiar -> awakens overworld enemies */
    bool     flag_has_heart_vessel;  /* False until future Hearthglass Pendant arc -> hides Give/Take Heart */
    bool     flag_sewer_key;
    bool     flag_captain_mended;
    bool     flag_muckmaw_defeated;
    bool     flag_ironfang_defeated;
    /* Milestone 5 + Alderbrook Expansion: 6 Side Quests (0=Unstarted, 1=Active, 2=Item Ready, 3=Complete) */
    uint8_t  side_quests[6];     /* 0=Whistle, 1=Flour, 2=Tart, 3=MoonBrie, 4=Babanas, 5=MoonReeds */
    bool     has_master_lure;    /* Awarded by Whiskerburgh Moon-Brie quest (+7 fishing bar width!) */

    /* In-Game Menu, Rowan Equipment, Spellbook, Heart Locket, Bestiary & Options */
    HearthPauseMenuState menu;
    uint8_t  eq_wand;              /* 0..3 equipped Wand tier (Rowan only) */
    uint8_t  eq_cloak;             /* 0..3 equipped Cloak tier (Rowan only) */
    uint8_t  eq_charm;             /* 0..3 equipped Charm tier (Rowan only) */
    uint8_t  eq_wand_mask;         /* bits 0..3 owned Wands */
    uint8_t  eq_cloak_mask;        /* bits 0..3 owned Cloaks */
    uint8_t  eq_charm_mask;        /* bits 0..3 owned Charms */
    int8_t   eq_applied_atk;       /* currently applied bonus on party[0] */
    int8_t   eq_applied_def;
    int8_t   eq_applied_hp;
    int8_t   eq_applied_mp;
    uint16_t spells_unlocked_mask; /* bits 0..7 Rowan's Spellbook */
    uint8_t  heart_locket_mask;    /* bits 0..7 Ni no Kuni 1-piece-per-virtue Locket */
    uint16_t bestiary_caught_mask; /* bits 0..15 captured Familiar Bestiary */
    bool     opt_fast_text;        /* Options: Fast dialogue typewriter */
    bool     opt_relaxed_timing;   /* Options: Relaxed battle timing window */

    /* World Actors */
    HearthNpc        npcs[HEARTH_MAX_NPCS];
    HearthFieldEnemy field_enemies[HEARTH_MAX_FIELD_ENEMIES];
    HearthHeartOrb   heart_orb;
    uint8_t          mido_chase_stage; /* 0=Alderbrook, 1=Woods entry, 2=Woods gate wait, 3=Glade steps, 4=Waiting at Oak */
    uint8_t          mido_chase_wp;    /* Active waypoint during Ch1 night chase across Alderbrook/Woods/Glade */
    uint8_t          mido_chase_wait;  /* Brief glance-back / startup pause timer for running Mido */
    bool             mido_chasing;     /* True while Mido is actively scampering (fast trot + dust puffs) */

    /* Dialogue, Intro, Cutscene VM, Shop & Fishing */
    HearthDialogue          dialogue;
    HearthIntroState        intro;
    HearthShopState         shop;
    HearthFishingState      fishing;
    const HearthCutsceneOp *cs_script;
    uint16_t                cs_ip;
    uint16_t                cs_wait_frames;

    /* Combat State */
    HearthBattleState battle;

    /* Title, Credits & 3-Slot Persistent Save/Load State */
    uint8_t           title_phase;           /* 0=PRESS START, 1=Main Menu */
    uint8_t           title_cursor;          /* 0=Start New Game, 1=Load Game, 2=Explore Evertale, 3=Credits */
    uint8_t           title_intro_tick;      /* 0..HEARTH_TITLE_INTRO_DONE startup logo zoom/flash/chime */
    uint16_t          credits_scroll;        /* Smooth 60Hz credits scroll tick */
    uint16_t          play_frame_acc;        /* 0..59 frame counter */
    uint8_t           play_secs_rem;         /* 0..59 seconds within current minute */
    uint16_t          play_minutes;          /* Total story play time in minutes */
    HearthSaveSummary save_slots[HEARTH_SAVE_SLOTS];
    bool              save_menu_is_load;     /* true=Load Game, false=Save Game */
    uint8_t           save_menu_cursor;      /* 0..2 active slot cursor */
    uint8_t           save_menu_return_mode; /* MODE_TITLE or MODE_EXPLORE */
    uint8_t           save_menu_msg_frames;  /* Feedback toast timer */
    uint8_t           save_menu_msg_kind;    /* 0=none, 1=saved, 2=empty, 3=loaded, 4=error */
    uint8_t           save_req_kind;         /* One-shot host I/O handshake (SAVE_REQ_*) */
    uint8_t           save_req_slot;         /* Target slot 0..2 for host I/O */

    /* Fixed-Capacity FX Pools */
    HearthParticle  particles[HEARTH_MAX_PARTICLES];
    HearthFloatText ftexts[HEARTH_MAX_FTEXT];
    uint8_t         active_particles;
    uint8_t         active_ftexts;
    uint16_t        windmill_rot;

    /* Latest PPU Frame Output Packet */
    HearthPpuPacket ppu;
} HearthState;

#if defined(HEARTH_TARGET_SNES)
/* Single static Bank $7E WRAM instance for zero-overhead direct 65816 addressing */
extern HearthState g_hearth;
#endif

/* Initialize engine state & world (zero malloc) */
void hearth_init(HearthState *st);

/* Reset tuning registers to default feel */
void hearth_default_tuning(HearthTuning *t);

/* Step deterministic 60Hz simulation by 1 frame using 12-bit pad bitmask */
const HearthPpuPacket *hearth_step_60hz(HearthState *st, uint16_t pad_bits);

/* Direct Mode Launchers & Utility Hooks */
void hearth_start_intro(HearthState *st);
void hearth_start_story_cg(HearthState *st, uint8_t script_id);
void hearth_skip_intro(HearthState *st);
void hearth_toggle_cinema_auto(HearthState *st);
void hearth_start_story(HearthState *st);
void hearth_start_sandbox(HearthState *st);
void hearth_open_save_menu(HearthState *st, bool is_load, uint8_t return_mode);
void hearth_open_pause_menu(HearthState *st);
void hearth_close_pause_menu(HearthState *st);
void hearth_apply_rowan_equip(HearthState *st);
bool hearth_can_save_menu_here(const HearthState *st);
void hearth_open_credits(HearthState *st);
void hearth_return_to_title(HearthState *st);
void hearth_reset_title_intro(HearthState *st);
bool hearth_can_save_here(const HearthState *st);
void hearth_save_pack(const HearthState *st, HearthSaveSlot *out_slot);
bool hearth_save_unpack(HearthState *st, const HearthSaveSlot *slot);
bool hearth_save_peek_summary(const HearthSaveSlot *slot, HearthSaveSummary *out_sum);
void hearth_save_set_summary(HearthState *st, uint8_t slot_idx, const HearthSaveSummary *sum);
const char *hearth_get_objective_text(const HearthState *st);
void hearth_enter_zone(HearthState *st, uint8_t zone_id, uint16_t tx, uint16_t ty);
void hearth_toggle_atlas(HearthState *st);
void hearth_designer_cycle_vehicle(HearthState *st);
void hearth_designer_warp_region(HearthState *st, uint8_t region_id);
void hearth_start_cutscene(HearthState *st, const HearthCutsceneOp *script);
uint8_t hearth_resolve_battle_biome(const HearthState *st);
void hearth_start_battle(HearthState *st, uint8_t preset, uint8_t biome, int8_t field_idx);
void hearth_open_shop(HearthState *st, uint8_t shop_id);
void hearth_start_fishing(HearthState *st);
void hearth_respawn_enemies(HearthState *st);
void hearth_heal_party(HearthState *st);
void hearth_toggle_ppu_mode(HearthState *st);
uint8_t hearth_compute_hero_pose(const HearthState *st);
bool hearth_zone_is_alderbrook(uint8_t zone_id);
void hearth_alderbrook_map_pos(const HearthState *st, uint8_t *out_ax, uint8_t *out_ay);

/* Shared Runtime Outdoor Time-of-Day Color Grading (SNES / Genesis / SDL2 / WASM parity) */
void hearth_tod_grade_params(uint16_t tod_phase, HearthTodGrade *out);
bool hearth_tod_is_emissive_4pal(uint8_t pal_id, uint8_t sub_pal, uint8_t idx);
bool hearth_tod_is_emissive_gen(uint8_t pal_id, uint8_t gen_pal_slot, uint8_t idx);

#endif /* HEARTH_CORE_H */
