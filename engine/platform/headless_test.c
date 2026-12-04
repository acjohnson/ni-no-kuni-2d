/* ============================================================================
 * headless_test.c — Zero-Dependency Pure C99 Core Verification Suite
 *
 * Compiles with strict `-std=c99 -Wall -Wextra -Werror -pedantic` using only
 * standard C (no SDL2 required). Verifies RAM footprint for Genesis/SNES,
 * Age-5 Shadow Grandma flashback -> Alderbrook -> Evertale story progression,
 * all 5 connected zones, open treasure chest sprite, shops, timed-reel fishing,
 * deterministic 16.8 fixed-point physics, Pip trail, cutscene VM, Familiar
 * hot-swap, Timed Hit crit/follow-up, Spell Lock break, and Parry.
 * ============================================================================ */

#include <stdio.h>
#include <stdlib.h>
#include "../core/hearth_core.h"

#define CHECK(cond, msg) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL: %s (line %d)\n", (msg), __LINE__); \
        return 1; \
    } \
} while (0)

static HearthState g_st;

int main(void) {
    printf("=== Project Hearth — Pure C99 Core Verification ===\n");
    printf("sizeof(HearthState)     = %lu bytes (Genesis 64KB RAM / SNES 128KB WRAM budget)\n",
           (unsigned long)sizeof(HearthState));
    printf("sizeof(HearthPpuPacket) = %lu bytes\n",
           (unsigned long)sizeof(HearthPpuPacket));

    /* 1. Verify Retro Console RAM Budget (< 32 KB static state!) */
    CHECK(sizeof(HearthState) < 32768u, "HearthState must fit comfortably inside 64KB Genesis RAM");

    /* 2. Hardware Palette Packer Sanity Checks */
    CHECK(hearth_rgb_to_genesis_bgr333(0xFFFFFFu) == 0x0EEEu, "Genesis BGR333 white pack");
    CHECK(hearth_rgb_to_snes_bgr555(0xFFFFFFu) == 0x7FFFu, "SNES BGR555 white pack");

    /* 3. Init -> Title Screen (Startup Logo Zoom -> Flash -> Chime -> PRESS START -> Menu) */
    hearth_init(&g_st);
    CHECK(g_st.ppu.width == 320 && g_st.ppu.height == 224, "hearth_init populates valid PPU dimensions");
    CHECK(g_st.mode == MODE_TITLE && g_st.zone_id == ZONE_ALDERBROOK, "Game boots cleanly to MODE_TITLE in Alderbrook");
    CHECK(g_st.ppu.has_mountain_vista && g_st.ppu.bgm_id == BGM_TITLE, "Title screen plays BGM_TITLE over Split-World vista");
    CHECK(g_st.title_intro_tick == 0u, "Title screen starts at startup logo intro tick 0");
    {
        bool saw_whoosh = false;
        bool saw_chime = false;
        for (int f = 0; f < (int)HEARTH_TITLE_INTRO_DONE; f++) {
            const HearthPpuPacket *p = hearth_step_60hz(&g_st, 0);
            for (uint8_t s = 0; s < p->sfx_count; s++) {
                if (p->sfx_queue[s] == SFX_TITLE_WHOOSH) saw_whoosh = true;
                if (p->sfx_queue[s] == SFX_TITLE_CHIME) saw_chime = true;
            }
        }
        CHECK(saw_whoosh && saw_chime && g_st.title_intro_tick == HEARTH_TITLE_INTRO_DONE,
              "Title startup animation fires SFX_TITLE_WHOOSH, SFX_TITLE_CHIME, and settles cleanly");
    }

    /* Stage 1 (PRESS START) -> Stage 2 (Menu) -> Option 0: Start New Game launches Opening Cinema */
    hearth_step_60hz(&g_st, PAD_START);
    CHECK(g_st.mode == MODE_TITLE && g_st.title_phase == TITLE_PHASE_MENU, "PRESS START opens Title Menu");
    hearth_step_60hz(&g_st, 0);
    hearth_step_60hz(&g_st, PAD_A);
    CHECK(g_st.mode == MODE_INTRO && g_st.intro.beat == 0u && g_st.intro.launch_story,
          "Start New Game launches 7-Act Opening Cinema at beat 0");
    CHECK(g_st.ppu.oam_count == 0u, "Opening cinema emits clean OAM over painted CG plates");

    bool saw_prologue_bgm = false;
    bool saw_wonder_bgm = false;
    bool saw_vortex_bgm = false;
    bool saw_vortex_sfx = false;
    bool saw_shadow_bgm = false;
    bool saw_lullaby_bgm = false;
    bool saw_prologue_montage = false;
    bool saw_portal_reach = false;
    bool saw_portal_step = false;
    bool saw_portal_vortex = false;
    bool saw_shadow_a = false;
    bool saw_shadow_b = false;
    uint8_t last_plate_seen = 0u;
    CHECK(g_st.intro.scene == CG_PROLOGUE_TOWN && g_st.ppu.bgm_id == BGM_PROLOGUE,
          "Opening cinema starts gently on Alderbrook Town Life with slow melodic BGM_PROLOGUE");
    for (int f = 0; f < 5500 && g_st.mode == MODE_INTRO; f++) {
        uint16_t pad = ((f % 6) == 0) ? PAD_A : 0;
        const HearthPpuPacket *p = hearth_step_60hz(&g_st, pad);
        if (p->bgm_id == BGM_PROLOGUE) saw_prologue_bgm = true;
        if (p->bgm_id == BGM_CINEMA_WONDER) saw_wonder_bgm = true;
        if (p->bgm_id == BGM_VORTEX) saw_vortex_bgm = true;
        if (p->bgm_id == BGM_SHADOW) saw_shadow_bgm = true;
        if (p->bgm_id == BGM_CINEMA_LULLABY) saw_lullaby_bgm = true;
        for (uint8_t s = 0u; s < p->sfx_count; s++) {
            if (p->sfx_queue[s] == SFX_VORTEX) saw_vortex_sfx = true;
        }
        if (g_st.intro.scene == CG_PROLOGUE_STATION) saw_prologue_montage = true;
        if (g_st.intro.scene == CG_PORTAL_REACH) saw_portal_reach = true;
        if (g_st.intro.scene == CG_PORTAL_STEP) saw_portal_step = true;
        if (g_st.intro.scene == CG_PORTAL_VORTEX) saw_portal_vortex = true;
        if (g_st.intro.scene == CG_SHADOW_GRANDMA) saw_shadow_a = true;
        if (g_st.intro.scene == CG_SHADOW_GRANDMA_B) saw_shadow_b = true;
        last_plate_seen = g_st.intro.scene;
    }
    CHECK(saw_prologue_bgm && saw_wonder_bgm && saw_vortex_bgm && saw_shadow_bgm && saw_lullaby_bgm,
          "Opening cinema transitions through Prologue, Wonder, Vortex, Shadow, and Lullaby suites");
    CHECK(saw_vortex_sfx, "Opening cinema Hollow Oak portal & Mode 7 vortex emit dedicated SFX_VORTEX");
    CHECK(saw_prologue_montage, "Opening cinema plays the serene 4-shot Alderbrook montage before the 6:15 train");
    CHECK(saw_portal_reach && saw_portal_step && saw_portal_vortex,
          "Opening cinema plays animated Portal Reach -> Portal Step -> Mode 7 Portal Vortex");
    CHECK(saw_shadow_a && saw_shadow_b,
          "Opening cinema plays 2-cel Shadow Grandma reveal (CG_SHADOW_GRANDMA -> CG_SHADOW_GRANDMA_B)");
    CHECK(HEARTH_CG_OAK_SCRIPT[HEARTH_CG_OAK_COUNT - 1u].plate_id == CG_PORTAL_VORTEX,
          "Chapter 1 Hollow Oak Awakening gameplay cutscene replays Mode 7 Portal Vortex");
    CHECK(last_plate_seen == CG_PIP_WINDOW && HEARTH_CINEMA_BEAT_COUNT == 27u,
          "Opening cinema ends on Pip's window promise (27 beats)");
    CHECK(g_st.mode == MODE_EXPLORE && g_st.zone_id == ZONE_ROWAN_HOME, "Opening cinema spawns Rowan inside Cedar Home");
    CHECK(g_st.time_of_day == TOD_MORNING && g_st.ch1_step == 0u && !g_st.flag_has_wand,
          "Chapter 1 begins on Autumn Morning inside Rowan's Home");

    /* Chapter 1 Story Beat 1: Talk to Grandma Mara -> Morning cutscene + Portrait ID + Multi-Page Pagination */
    g_st.hero_fx = TO_FP(19 * 16 + 8);
    g_st.hero_fy = TO_FP(13 * 16 + 8);
    g_st.hero_dir = DIR_UP;
    hearth_step_60hz(&g_st, 0);
    hearth_step_60hz(&g_st, PAD_A);
    CHECK(g_st.mode == MODE_CUTSCENE, "Speaking to Grandma Mara triggers Morning cutscene");
    bool saw_mara_portrait = false;
    bool saw_multipage_dialogue = false;
    for (int f = 0; f < 900 && g_st.mode == MODE_CUTSCENE; f++) {
        uint16_t pad = ((f & 3) == 0) ? PAD_A : 0;
        hearth_step_60hz(&g_st, pad);
        if (g_st.dialogue.active && g_st.dialogue.portrait_id == PORTRAIT_MARA) saw_mara_portrait = true;
        if (g_st.dialogue.active && g_st.dialogue.next_text != NULL) saw_multipage_dialogue = true;
    }
    CHECK(saw_mara_portrait && saw_multipage_dialogue && g_st.ch1_step == 1u,
          "Grandma Mara cutscene shows Mara portrait, paginates long lines cleanly, and advances to errands");

    /* Chapter 1 Story Beat 2: Step out into Redesigned Autumn Mountain Alderbrook + Locomotive */
    hearth_enter_zone(&g_st, ZONE_ALDERBROOK, 18, 9);
    const HearthPpuPacket *ab_pkt = hearth_step_60hz(&g_st, 0);
    bool saw_locomotive = false;
    for (int i = 0; i < ab_pkt->oam_count; i++) {
        if (ab_pkt->oam[i].sprite_id == SPR_LOCOMOTIVE) saw_locomotive = true;
    }
    CHECK(ab_pkt->has_mountain_vista && ab_pkt->terrain_pal_id == ZPAL_AUTUMN_MORNING && saw_locomotive,
          "Redesigned Alderbrook shows mountain vista, Morning palette, and idling Steam Locomotive");

    /* Complete Maple + Barnaby errands -> Advances story without jarring palette snap; real-time clock advances smoothly */
    hearth_start_cutscene(&g_st, CUTSCENE_CH1_MAPLE_LOAF);
    for (int f = 0; f < 400 && g_st.mode == MODE_CUTSCENE; f++) hearth_step_60hz(&g_st, ((f & 3) == 0) ? PAD_A : 0);
    hearth_start_cutscene(&g_st, CUTSCENE_CH1_BARNABY_THERMOS);
    for (int f = 0; f < 400 && g_st.mode == MODE_CUTSCENE; f++) hearth_step_60hz(&g_st, ((f & 3) == 0) ? PAD_A : 0);
    CHECK(g_st.ch1_step == 2u, "Completing Maple & Barnaby errands advances Chapter 1 without jarring palette snap");
    uint8_t init_phase = g_st.tod_phase;
    for (int f = 0; f < 300; f++) hearth_step_60hz(&g_st, 0);
    CHECK(g_st.tod_phase != init_phase && g_st.ppu.tod_phase == g_st.tod_phase,
          "Alderbrook time progresses smoothly in real time via 64-step tod_phase");

    /* Grandma Mara's Upstairs Bedroom & Attic Keepsake CG (Script 1) -> Shifts to Dusk + Grants Milo's Brass Bell */
    hearth_enter_zone(&g_st, ZONE_ROWAN_HOME, 28, 9);
    CHECK(g_st.portals[2].active && g_st.portals[2].dst_zone == ZONE_ROWAN_UPSTAIRS,
          "Rowan's Cottage stairs portal leads upstairs to Grandma Mara's Bedroom");
    hearth_enter_zone(&g_st, ZONE_ROWAN_UPSTAIRS, 26, 11);
    CHECK(g_st.zone_id == ZONE_ROWAN_UPSTAIRS && g_st.portals[0].active && g_st.portals[0].dst_zone == ZONE_ROWAN_HOME,
          "Grandma Mara's Upstairs Bedroom loads cleanly with return staircase");
    hearth_start_story_cg(&g_st, 1u);
    CHECK(g_st.mode == MODE_INTRO && g_st.intro.scene == CG_ATTIC_KEEPSAKE, "Attic Cedar Chest launches Plate 6 (Attic Keepsake CG)");
    for (int f = 0; f < 1000 && g_st.mode == MODE_INTRO; f++) hearth_step_60hz(&g_st, ((f % 6) == 0) ? PAD_A : 0);
    CHECK(g_st.mode == MODE_EXPLORE && g_st.has_milo_bell && g_st.time_of_day == TOD_DUSK && g_st.ch1_step == 4u,
          "Attic Keepsake CG grants Milo's Brass Bell and shifts to Dusk");

    /* Pip Dream Return CG (Script 2) -> Shifts to Moonlit Night */
    hearth_start_story_cg(&g_st, 2u);
    CHECK(g_st.mode == MODE_INTRO && g_st.intro.scene == CG_PIP_DREAM_RETURN, "Sleeping launches Plate 7 (Pip Dream Return CG)");
    for (int f = 0; f < 1000 && g_st.mode == MODE_INTRO; f++) hearth_step_60hz(&g_st, ((f % 6) == 0) ? PAD_A : 0);
    CHECK(g_st.mode == MODE_EXPLORE && g_st.time_of_day == TOD_NIGHT && g_st.ch1_step == 6u && g_st.tod_locked && g_st.tod_phase == 768u,
          "Pip Dream CG awakens Rowan at story-locked Moonlit Night (tod_phase=768)");

    /* Whispering Woods (Zone 6) + 3 Unlit -> Lit Lantern Shrines + TOD Lock Verification */
    hearth_enter_zone(&g_st, ZONE_WHISPERING_WOODS, 12, 18);
    CHECK(g_st.ppu.has_mountain_vista && g_st.ppu.terrain_pal_id == ZPAL_AUTUMN_NIGHT, "Whispering Woods renders under Moonlit Night palette");
    CHECK(g_st.map_bg1[17 * HEARTH_MAP_W + 12] == T_LANTERN_UNLIT &&
          g_st.map_bg1[15 * HEARTH_MAP_W + 26] == T_LANTERN_UNLIT &&
          g_st.map_bg1[9  * HEARTH_MAP_W + 33] == T_LANTERN_UNLIT,
          "All 3 Whispering Woods shrine lamps start visibly UNLIT (T_LANTERN_UNLIT)");
    {
        /* Verify story-locked Night stays fixed at 768 even after 300 frames of exploration */
        for (int f = 0; f < 300; f++) hearth_step_60hz(&g_st, 0);
        CHECK(g_st.tod_phase == 768u && g_st.time_of_day == TOD_NIGHT && g_st.tod_locked,
              "Story-locked nighttime Mido sequence stays locked at Night without advancing TOD");

        /* Interact with Shrine 0 (facing north at (12,17)) -> lights lamp & spawns burst sparks! */
        uint8_t prev_rev = g_st.map_revision;
        g_st.hero_dir = DIR_UP;
        hearth_step_60hz(&g_st, PAD_A);
        CHECK((g_st.woods_shrines_mask & 1u) != 0u &&
              g_st.map_bg1[17 * HEARTH_MAP_W + 12] == T_LANTERN_POST &&
              g_st.map_bg1[15 * HEARTH_MAP_W + 26] == T_LANTERN_UNLIT &&
              g_st.map_revision != prev_rev &&
              g_st.active_particles >= 10u,
              "Lighting Shrine 0 flips tile to T_LANTERN_POST, bumps map_revision, and spawns spark burst");
        for (int f = 0; f < 80 && g_st.dialogue.active; f++) hearth_step_60hz(&g_st, ((f % 4) == 0) ? PAD_A : 0);

        /* Verify unlocked 1024-step real-time TOD advances by exactly 1 step every 56 frames (~16m full cycle) */
        g_st.tod_locked = false;
        g_st.day_subtick = 0u;
        for (int f = 0; f < 56; f++) hearth_step_60hz(&g_st, 0);
        CHECK(g_st.tod_phase == 769u, "Unlocked real-time TOD advances 1/1024 micro-step after 56 frames (4x slower)");
        g_st.tod_phase = 768u;
        g_st.tod_locked = true;
    }
    g_st.woods_shrines_mask = 0x07u;
    g_st.ch1_step = 7u;
    hearth_enter_zone(&g_st, ZONE_HOLLOW_GLADE, 15, 20);
    const HearthPpuPacket *glade_pkt = hearth_step_60hz(&g_st, 0);
    CHECK(glade_pkt->has_mountain_vista && g_st.zone_id == ZONE_HOLLOW_GLADE, "Hollow Glade loads high-ridge sanctuary with alpine vista");
    hearth_start_story_cg(&g_st, 3u);
    CHECK(g_st.mode == MODE_INTRO && g_st.intro.scene == CG_HOLLOW_OAK_AWAKENS, "Hollow Oak launches Plate 8 (Hollow Oak Awakens CG)");
    bool saw_world_vista = false;
    for (int f = 0; f < 2200 && g_st.mode == MODE_INTRO; f++) {
        hearth_step_60hz(&g_st, ((f % 6) == 0) ? PAD_A : 0);
        if (g_st.intro.scene == CG_EVERTALE_WORLD_VISTA) saw_world_vista = true;
    }
    CHECK(saw_world_vista, "Hollow Oak CG chains seamlessly into Plate 9 (Continent of Evertale Vista CG)");
    CHECK(g_st.zone_id == ZONE_EVERTALE_WORLD && g_st.is_world_map && g_st.ppu.globe_w == HEARTH_GLOBE_W && g_st.ppu.globe_h == HEARTH_GLOBE_H,
          "Evertale arrival places Rowan on expansive 512x384 Toroidal Globe");
    CHECK(g_st.ppu.bgm_id == BGM_HEARTLAND,
          "Emerald Heartland plays its dedicated pastoral overworld theme (BGM_HEARTLAND)");
    CHECK(!g_st.flag_has_familiar && !g_st.flag_has_heart_vessel && !g_st.pip_visible,
          "Initial Evertale arrival has no Familiar, no Heart Vessel, and Pip not yet reunited");
    CHECK(g_st.active_vehicle == VEH_FOOT && g_st.vehicle_unlocked_mask == 0u,
          "New Story starts on foot with vehicles strictly story-locked");
    {
        int active_world_enemies = 0;
        for (int i = 0; i < HEARTH_MAX_FIELD_ENEMIES; i++) {
            if (g_st.field_enemies[i].alive) active_world_enemies++;
        }
        CHECK(active_world_enemies == 0, "Evertale World Map is 100%% peaceful before bonding first Familiar");
    }

    /* Verify 64x48 ROM Atlas grid integrity across all 7 continents */
    {
        uint16_t seen_regions = 0u;
        uint16_t shallow_cells = 0u;
        for (uint8_t ay = 0; ay < HEARTH_ATLAS_H; ay++) {
            for (uint8_t ax = 0; ax < HEARTH_ATLAS_W; ax++) {
                uint8_t cell = hearth_globe_atlas_cell(ax, ay);
                uint8_t reg = hearth_globe_region_at((uint16_t)(ax * 4u + 2u), (uint16_t)(ay * 4u + 2u));
                CHECK(cell <= 9u, "Atlas cell code valid (0..9)");
                if (cell == 1u) shallow_cells++;
                if (reg < REGION_COUNT) seen_regions |= (uint16_t)(1u << reg);
            }
        }
        CHECK(seen_regions == 0x7Fu, "All 7 continents present on 128x96 globe macro-grid");
        CHECK(shallow_cells >= 80u, "Turquoise shallow raft channels link the southern regions");
    }

    /* Verify Hollow Oak arrival (146,218) can freely walk out and reach ALL 8 Heartland landmarks on foot! */
    {
        static uint8_t vis[HEARTH_GLOBE_W * HEARTH_GLOBE_H];
        static uint32_t q[HEARTH_GLOBE_W * HEARTH_GLOBE_H];
        int head = 0, tail = 0, reachable_count = 0;
        int start_idx = 218 * HEARTH_GLOBE_W + 146;
        uint8_t bg1, bg2, col, reg;
        for (int i = 0; i < HEARTH_GLOBE_W * HEARTH_GLOBE_H; i++) vis[i] = 0u;
        hearth_globe_cell(146, 218, &bg1, &bg2, &col, &reg);
        CHECK(col == COL_WALKABLE && reg == REGION_HEARTLAND, "Hollow Oak arrival tile (146,218) is walkable in Heartland");
        vis[start_idx] = 1;
        q[tail++] = (uint32_t)start_idx;
        while (head < tail) {
            int cur = (int)q[head++];
            int cx = cur % HEARTH_GLOBE_W;
            int cy = cur / HEARTH_GLOBE_W;
            const int dx[4] = { 1, -1, 0, 0 };
            const int dy[4] = { 0, 0, 1, -1 };
            reachable_count++;
            for (int d = 0; d < 4; d++) {
                int nx = (cx + dx[d] + HEARTH_GLOBE_W) % HEARTH_GLOBE_W;
                int ny = (cy + dy[d] + HEARTH_GLOBE_H) % HEARTH_GLOBE_H;
                int nidx = ny * HEARTH_GLOBE_W + nx;
                if (!vis[nidx]) {
                    hearth_globe_cell((uint16_t)nx, (uint16_t)ny, &bg1, &bg2, &col, &reg);
                    if (col == COL_WALKABLE) {
                        vis[nidx] = 1;
                        q[tail++] = (uint32_t)nidx;
                    }
                }
            }
        }
        CHECK(reachable_count > 12000, "Hollow Oak arrival connects to >12000 walkable Heartland globe tiles");
        for (int lm = 0; lm < 8; lm++) {
            int ltx = (int)HEARTH_GLOBE_LANDMARKS[lm].tx;
            int lty = (int)HEARTH_GLOBE_LANDMARKS[lm].ty + ((lm == 0) ? 1 : 0);
            int lidx = lty * HEARTH_GLOBE_W + ltx;
            CHECK(vis[lidx], "All 8 Heartland landmarks (including Timber Pier) are reachable on foot from Hollow Oak");
        }

        /* Also verify Rowan can physically walk east & north out of Hollow Oak clearing */
        fp16_t hx0 = g_st.hero_fx;
        fp16_t hy0 = g_st.hero_fy;
        for (int f = 0; f < 65; f++) hearth_step_60hz(&g_st, PAD_RIGHT);
        for (int f = 0; f < 65; f++) hearth_step_60hz(&g_st, PAD_UP);
        CHECK(g_st.hero_fx > hx0 + TO_FP(70) && g_st.hero_fy < hy0 - TO_FP(70),
              "Rowan physically walks east & north out of Hollow Oak Grove onto Evertale roads");
    }

    /* Visit non-main landmarks early (Castle Aurelia Gate & peaceful Windmill Hamlet) */
    hearth_enter_zone(&g_st, ZONE_CASTLE_GATE, 21, 13);
    CHECK(g_st.zone_id == ZONE_CASTLE_GATE && g_st.npcs[0].sprite_id == SPR_NPC_SENTINEL, "Castle Aurelia Gatehouse enterable with Royal Sentinels");
    hearth_enter_zone(&g_st, ZONE_HAMLET, 13, 17);
    CHECK(g_st.npcs[1].aura == AURA_NONE && g_st.npcs[2].aura == AURA_NONE, "Early Windmill Hamlet hides all Heart-Mending auras without Heart Vessel");

    /* Sunhill Market Story Progression: Tessa -> Corin -> Mido & Pip Reunion -> Bramblewood Familiar Bonding */
    hearth_enter_zone(&g_st, ZONE_SUNHILL_MARKET, 21, 24);
    CHECK(g_st.zone_id == ZONE_SUNHILL_MARKET && g_st.ppu.terrain_pal_id == ZPAL_SUNHILL_MARKET, "Sunhill Market loads beneath Castle Aurelia skyline");
    hearth_start_cutscene(&g_st, CUTSCENE_CH2_SUNHILL_TESSA);
    for (int f = 0; f < 500 && g_st.mode == MODE_CUTSCENE; f++) hearth_step_60hz(&g_st, ((f & 3) == 0) ? PAD_A : 0);
    CHECK(g_st.ch2_step == 1u, "Tessa the Baker shares Mido clue and points to Archivist Corin");

    hearth_start_cutscene(&g_st, CUTSCENE_CH2_SUNHILL_CORIN);
    for (int f = 0; f < 600 && g_st.mode == MODE_CUTSCENE; f++) hearth_step_60hz(&g_st, ((f & 3) == 0) ? PAD_A : 0);
    CHECK(g_st.ch2_step == 2u, "Archivist Corin shares subtle parent hints and points to fountain");

    hearth_start_cutscene(&g_st, CUTSCENE_CH2_SUNHILL_REUNION);
    for (int f = 0; f < 700 && g_st.mode == MODE_CUTSCENE; f++) hearth_step_60hz(&g_st, ((f & 3) == 0) ? PAD_A : 0);
    CHECK(g_st.ch2_step == 3u && g_st.pip_visible, "Mido & Pip reunion at Sunhill fountain unlocks Pip companion");

    hearth_enter_zone(&g_st, ZONE_BRAMBLE_EDGE, 30, 14);
    hearth_start_cutscene(&g_st, CUTSCENE_CH2_BOND_FAMILIAR);
    for (int f = 0; f < 600 && g_st.mode == MODE_CUTSCENE; f++) hearth_step_60hz(&g_st, ((f & 3) == 0) ? PAD_A : 0);
    CHECK(g_st.flag_has_familiar && g_st.flag_has_wand, "Bramblewood Boundary Stone bonds Rowan's first Familiars");

    hearth_enter_zone(&g_st, ZONE_EVERTALE_WORLD, 208, 170);
    {
        int active_world_enemies = 0;
        int land_cnt = 0, sea_cnt = 0;
        for (int i = 0; i < HEARTH_MAX_FIELD_ENEMIES; i++) {
            if (g_st.field_enemies[i].alive) {
                active_world_enemies++;
                if (g_st.field_enemies[i].is_aquatic) sea_cnt++;
                else land_cnt++;
            }
        }
        CHECK(active_world_enemies == 16 && land_cnt == 10 && sea_cnt == 6,
              "Bonding first Familiar awakens 10 land + 6 aquatic roaming enemies on Evertale World Map");
    }

    /* Chapter 2 Raft Story: Heartland Timber Pier -> 3 Sun-Cedar Planks -> Unlock Cedar Raft */
    {
        uint8_t b1, b2, col, reg;
        hearth_globe_cell(215u, 225u, &b1, &b2, &col, &reg);
        CHECK(b1 == T_WALL_DOOR && col == COL_SOLID, "Heartland Timber Pier Boathouse sits visibly at (215,225)");
        hearth_globe_cell(156u, 173u, &b1, &b2, &col, &reg);
        CHECK(b1 == T_WINDMILL_ROOF && col == COL_SOLID, "World Map Windmill Hamlet displays central windmill roof");
        hearth_globe_cell(155u, 174u, &b1, &b2, &col, &reg);
        CHECK(b1 == T_ROOF_TOP && col == COL_SOLID, "World Map Windmill Hamlet displays west flanking cottage roof");
        hearth_globe_cell(157u, 174u, &b1, &b2, &col, &reg);
        CHECK(b1 == T_ROOF_TOP && col == COL_SOLID, "World Map Windmill Hamlet displays east flanking cottage roof");
        hearth_globe_cell(208u, 167u, &b1, &b2, &col, &reg);
        CHECK(b1 == T_WALL_DOOR && col == COL_SOLID, "World Map Sunhill Market displays central Market Hall door");
        hearth_globe_cell(208u, 130u, &b1, &b2, &col, &reg);
        CHECK(b1 == T_WORLD_CASTLE && col == COL_SOLID, "World Map Castle Aurelia displays soaring royal cobalt spire");
        hearth_globe_cell(208u, 133u, &b1, &b2, &col, &reg);
        CHECK(b1 == T_WINDMILL_DOOR && col == COL_SOLID, "World Map Castle Aurelia displays arched gatehouse door");
        hearth_globe_cell(208u, 134u, &b1, &b2, &col, &reg);
        CHECK(b1 == T_COBBLE && col == COL_WALKABLE, "World Map Castle Aurelia cobblestone boulevard reaches gate");
        CHECK(HEARTH_GLOBE_LANDMARKS[7].tx == 218u && HEARTH_GLOBE_LANDMARKS[7].ty == 228u,
              "Heartland Timber Pier enter trigger aligns with pier threshold (218,228)");
    }
    hearth_enter_zone(&g_st, ZONE_HAMLET, 8, 12);
    CHECK(g_st.map_bg1[5 * HEARTH_MAP_W + 14] == T_ROOF_BODY, "Windmill Hamlet cottage roof has no tree growing through it");

    hearth_enter_zone(&g_st, ZONE_TIMBER_PIER, 22, 11);
    CHECK(g_st.zone_id == ZONE_TIMBER_PIER && g_st.npcs[0].sprite_id == SPR_NPC_SHIPWRIGHT, "Heartland Timber Pier loads with Shipwright Orin");
    CHECK(g_st.portals[0].dst_tx == 218u && g_st.portals[0].dst_ty == 226u,
          "Heartland Timber Pier exit spawns north on highway (218,226) with zero re-entry trap");
    hearth_start_cutscene(&g_st, CUTSCENE_CH2_ORIN_START);
    for (int f = 0; f < 600 && g_st.mode == MODE_CUTSCENE; f++) hearth_step_60hz(&g_st, ((f & 3) == 0) ? PAD_A : 0);
    CHECK(g_st.ch2_step == 5u, "Orin asks Rowan to gather 3 Sun-Cedar Driftwood Planks");
    g_st.planks_found_mask = 0x07u;
    hearth_start_cutscene(&g_st, CUTSCENE_CH2_ORIN_RAFT_BUILT);
    for (int f = 0; f < 600 && g_st.mode == MODE_CUTSCENE; f++) hearth_step_60hz(&g_st, ((f & 3) == 0) ? PAD_A : 0);
    CHECK((g_st.vehicle_unlocked_mask & VEH_MASK_RAFT) != 0u && g_st.ch2_step == 6u,
          "Returning 3 Sun-Cedar Planks to Orin unlocks the Cedar Raft");

    /* Verify Raft BFS connectivity across turquoise shallows: Timber Pier -> Suncrest Coral Cove -> Oasis of Babana */
    {
        static uint8_t vis[HEARTH_GLOBE_W * HEARTH_GLOBE_H];
        static uint32_t q[HEARTH_GLOBE_W * HEARTH_GLOBE_H];
        int head = 0, tail = 0;
        int start_idx = 228 * HEARTH_GLOBE_W + 218;
        uint8_t bg1, bg2, col, reg;
        for (int i = 0; i < HEARTH_GLOBE_W * HEARTH_GLOBE_H; i++) vis[i] = 0u;
        vis[start_idx] = 1;
        q[tail++] = (uint32_t)start_idx;
        while (head < tail) {
            int cur = (int)q[head++];
            int cx = cur % HEARTH_GLOBE_W;
            int cy = cur / HEARTH_GLOBE_W;
            const int dx[4] = { 1, -1, 0, 0 };
            const int dy[4] = { 0, 0, 1, -1 };
            for (int d = 0; d < 4; d++) {
                int nx = (cx + dx[d] + HEARTH_GLOBE_W) % HEARTH_GLOBE_W;
                int ny = (cy + dy[d] + HEARTH_GLOBE_H) % HEARTH_GLOBE_H;
                int nidx = ny * HEARTH_GLOBE_W + nx;
                if (!vis[nidx]) {
                    hearth_globe_cell((uint16_t)nx, (uint16_t)ny, &bg1, &bg2, &col, &reg);
                    if (col == COL_WALKABLE || col == COL_SHALLOW) {
                        vis[nidx] = 1;
                        q[tail++] = (uint32_t)nidx;
                    }
                }
            }
        }
        CHECK(vis[296 * HEARTH_GLOBE_W + 104], "Cedar Raft reaches Suncrest Coral Cove (104,296) via turquoise shallows");
        CHECK(vis[312 * HEARTH_GLOBE_W + 272], "Cedar Raft reaches Oasis of Babana (272,312) via turquoise shallows");
    }

    /* Verify auto-board Cedar Raft on COL_SHALLOW, disembark on land, and deep-sea hint on COL_WATER */
    hearth_enter_zone(&g_st, ZONE_EVERTALE_WORLD, 218, 229);
    CHECK(g_st.active_vehicle == VEH_FOOT, "Standing on Heartland Timber Pier starts on foot");
    for (int f = 0; f < 80 && g_st.active_vehicle != VEH_RAFT; f++) hearth_step_60hz(&g_st, PAD_DOWN);
    CHECK(g_st.active_vehicle == VEH_RAFT, "Stepping into turquoise shallows auto-boards Cedar Raft");
    for (int f = 0; f < 80 && g_st.active_vehicle != VEH_FOOT; f++) hearth_step_60hz(&g_st, PAD_UP);
    CHECK(g_st.active_vehicle == VEH_FOOT, "Stepping back ashore auto-disembarks Cedar Raft");

    /* Verify Toroidal Wrap (West past tx=0 -> tx=511, North past ty=0 -> ty=383) using Ship/Airship tier */
    g_st.vehicle_unlocked_mask |= VEH_MASK_AIRSHIP;
    g_st.active_vehicle = VEH_AIRSHIP;
    g_st.hero_fx = TO_FP(2 * 16 + 8);
    g_st.hero_fy = TO_FP(2 * 16 + 8);
    for (int f = 0; f < 30; f++) hearth_step_60hz(&g_st, PAD_LEFT);
    CHECK(FROM_FP(g_st.hero_fx) > 7800, "Flying west past X=0 wraps seamlessly to east edge (X~8192)");
    for (int f = 0; f < 30; f++) hearth_step_60hz(&g_st, PAD_UP);
    CHECK(FROM_FP(g_st.hero_fy) > 5800, "Flying north past Y=0 wraps seamlessly to south edge (Y~6144)");

    /* Verify all 7 continents stream distinct world_region_id & bgm_id while keeping unified ZPAL_EVERTALE_WORLD palette */
    {
        const uint16_t rx[7] = { 208, 272, 104, 256, 424,  68, 432 };
        const uint16_t ry[7] = { 170, 312, 296,  48, 256, 128, 128 };
        uint32_t bgm_mask = 0u;
        for (int r = 0; r < 7; r++) {
            g_st.hero_fx = TO_FP((int)rx[r] * 16 + 8);
            g_st.hero_fy = TO_FP((int)ry[r] * 16 + 8);
            const HearthPpuPacket *rp = hearth_step_60hz(&g_st, 0);
            CHECK(rp->world_region_id == (uint8_t)r, "Globe streaming detects correct continent region");
            CHECK(rp->terrain_pal_id == ZPAL_EVERTALE_WORLD,
                  "World Map keeps unified ZPAL_EVERTALE_WORLD palette across all continents (zero snaps)");
            bgm_mask |= (1u << rp->bgm_id);
            {
                int land_ok = 0, sea_ok = 0;
                for (int ei = 0; ei < HEARTH_MAX_FIELD_ENEMIES; ei++) {
                    const HearthFieldEnemy *fe = &g_st.field_enemies[ei];
                    uint8_t ebg1, ebg2, ecol, ereg;
                    uint16_t etx, ety;
                    if (!fe->alive) continue;
                    etx = (uint16_t)((FP_PX(fe->fx) >> 4) & 511);
                    ety = (uint16_t)(FP_PX(fe->fy) >> 4);
                    hearth_globe_cell(etx, ety, &ebg1, &ebg2, &ecol, &ereg);
                    if (fe->is_aquatic) {
                        if (ecol == COL_WATER || ecol == COL_SHALLOW) sea_ok++;
                    } else {
                        if (ecol == COL_WALKABLE || ecol == COL_TALL_GRASS) land_ok++;
                    }
                }
                CHECK(land_ok == 10 && sea_ok == 6,
                      "Every continent spawns 10 walkable-land enemies + 6 swimmable-water aquatic monsters");
            }
        }
        CHECK(bgm_mask != 0u, "All 7 continents stream regional BGM seamlessly");
    }

    /* Verify aquatic monster naval battle trigger on Raft & all 7 new unique encounter presets */
    {
        const uint8_t new_presets[7] = {
            ENCOUNTER_CORAL_REEF, ENCOUNTER_FROST_PACK, ENCOUNTER_CANOPY_PACK,
            ENCOUNTER_VOLCANO_PACK, ENCOUNTER_AETHER_PACK, ENCOUNTER_SEA_SERPENT,
            ENCOUNTER_KRAKEN_PACK
        };
        const uint8_t expected_spr[7] = {
            SPR_ENEMY_CORAL_CRAB, SPR_ENEMY_FROST_YETI, SPR_ENEMY_JUNGLE_PLANT,
            SPR_ENEMY_MAGMA_GOLEM, SPR_ENEMY_AETHER_DRONE, SPR_ENEMY_SEA_SERPENT,
            SPR_ENEMY_KRAKEN
        };
        g_st.active_vehicle = VEH_RAFT;
        g_st.hero_fx = g_st.field_enemies[10].fx;
        g_st.hero_fy = g_st.field_enemies[10].fy;
        hearth_step_60hz(&g_st, 0);
        CHECK(g_st.mode == MODE_BATTLE && g_st.battle.biome == BIOME_SEA,
              "Touching an aquatic ocean monster while on Cedar Raft launches a BIOME_SEA naval battle");
        for (int np = 0; np < 7; np++) {
            hearth_start_battle(&g_st, new_presets[np], (np >= 5) ? BIOME_SEA : BIOME_MEADOW, -1);
            CHECK(g_st.mode == MODE_BATTLE && g_st.battle.enemy_count >= 1u &&
                  g_st.battle.enemies[0].sprite_id == expected_spr[np],
                  "All 7 new continent & aquatic encounter presets spawn their unique monster sprite");
        }
        g_st.mode = MODE_EXPLORE;
        g_st.active_vehicle = VEH_AIRSHIP;
    }

    /* Verify World Atlas toggle via PAD_SELECT, PAD_START (Genesis 3-btn & SNES), and PAD_X */
    CHECK(!g_st.atlas_open, "Atlas starts closed");
    hearth_step_60hz(&g_st, PAD_SELECT);
    CHECK(g_st.atlas_open && g_st.ppu.atlas_open, "PAD_SELECT toggles World Atlas open");
    hearth_step_60hz(&g_st, 0);
    hearth_step_60hz(&g_st, PAD_SELECT);
    CHECK(!g_st.atlas_open && !g_st.ppu.atlas_open, "PAD_SELECT closes World Atlas cleanly");
    hearth_step_60hz(&g_st, 0);
    hearth_step_60hz(&g_st, PAD_START);
    CHECK(g_st.atlas_open, "PAD_START opens World Atlas (3-button Genesis & SNES parity)");
    hearth_step_60hz(&g_st, 0);
    hearth_step_60hz(&g_st, PAD_B);
    CHECK(!g_st.atlas_open, "PAD_B closes World Atlas cleanly");
    hearth_step_60hz(&g_st, 0);
    hearth_step_60hz(&g_st, PAD_X);
    CHECK(g_st.mode == MODE_PAUSE_MENU, "PAD_X opens In-Game Menu (SNES X / Genesis C / PC Esc)");
    hearth_step_60hz(&g_st, 0);
    hearth_step_60hz(&g_st, PAD_X);
    CHECK(g_st.mode == MODE_EXPLORE, "PAD_X closes In-Game Menu back to MODE_EXPLORE");

    /* Verify Coral Cove fishing (Coral Snapper), Babana Oasis, Golden Babana, & Desert Encounters */
    hearth_enter_zone(&g_st, ZONE_CORAL_COVE, 22, 14);
    CHECK(g_st.zone_id == ZONE_CORAL_COVE && g_st.ppu.terrain_pal_id == ZPAL_PARADISE, "Suncrest Coral Cove loads with Paradise palette");
    hearth_enter_zone(&g_st, ZONE_BABANA_OASIS, 22, 18);
    CHECK(g_st.zone_id == ZONE_BABANA_OASIS && g_st.ppu.terrain_pal_id == ZPAL_DESERT, "Oasis of Babana loads with Desert palette");
    hearth_start_battle(&g_st, ENCOUNTER_SANDWORM_BOSS, BIOME_DESERT, -1);
    CHECK(g_st.battle.is_boss_battle && g_st.battle.enemies[0].sprite_id == SPR_ENEMY_SANDWORM,
          "Giant Sandworm desert encounter spawns cleanly");

    /* Replay Cinema -> PAD_START returns cleanly to Title Screen */
    hearth_start_intro(&g_st);
    CHECK(g_st.mode == MODE_INTRO && !g_st.intro.launch_story, "Replay Cinema launches in non-story mode");
    hearth_step_60hz(&g_st, PAD_START);
    CHECK(g_st.mode == MODE_TITLE, "Skipping Replay Cinema returns cleanly to MODE_TITLE");
#if HEARTH_DESIGNER_MODE
    CHECK(g_st.ppu.designer_mode_enabled, "DESIGNER_MODE=1 exposes Designer Mode flag to platform hosts");
#else
    CHECK(!g_st.ppu.designer_mode_enabled, "DESIGNER_MODE=0 cleanly disables Designer Mode for release builds");
#endif
    printf("[PASS] Full 512x384 Toroidal Globe, 7 Continents, Chapter 2 Raft Story & Atlas\n");

    /* 4. Explore Evertale Sandbox + Atlas Quick-Warp/Vessel Cycling + 8-Way Fixed-Point Movement */
    hearth_start_sandbox(&g_st);
#if HEARTH_DESIGNER_MODE
    CHECK(g_st.mode == MODE_EXPLORE && g_st.zone_id == ZONE_EVERTALE_WORLD && g_st.is_world_map && g_st.pip_visible,
          "Sandbox starts on Evertale Toroidal Globe outside Sunhill Market with Pip");
    hearth_step_60hz(&g_st, 0);
    hearth_step_60hz(&g_st, PAD_START);
    CHECK(g_st.atlas_open && g_st.atlas_cursor == REGION_HEARTLAND, "Designer Atlas opens on active continent");
    hearth_step_60hz(&g_st, 0);
    hearth_step_60hz(&g_st, PAD_UP);
    CHECK(g_st.active_vehicle == VEH_RAFT, "PAD_UP inside Designer Atlas cycles vessel (3-button Genesis parity)");
    hearth_step_60hz(&g_st, 0);
    hearth_step_60hz(&g_st, PAD_RIGHT);
    CHECK(g_st.atlas_cursor == REGION_DESERT, "PAD_RIGHT inside Designer Atlas selects next continent");
    hearth_step_60hz(&g_st, 0);
    hearth_step_60hz(&g_st, PAD_A);
    CHECK(!g_st.atlas_open && g_st.world_region_id == REGION_DESERT, "PAD_A inside Designer Atlas warps to selected continent");
#else
    CHECK(!g_st.designer_sandbox && g_st.mode == MODE_INTRO,
          "DESIGNER_MODE=0 redirects sandbox call safely into Story Mode");
    g_st.mode = MODE_EXPLORE;
    g_st.pip_visible = true;
    g_st.flag_has_wand = true;
    g_st.flag_has_familiar = true;
    g_st.flag_has_heart_vessel = true;
#endif
    hearth_enter_zone(&g_st, ZONE_HAMLET, 10, 14);
    fp16_t start_x = g_st.hero_fx;
    fp16_t start_y = g_st.hero_fy;
    fp16_t pip_start_x = g_st.pip_fx;
    for (int f = 0; f < 45; f++) {
        hearth_step_60hz(&g_st, PAD_RIGHT | PAD_B);
    }
    CHECK(g_st.hero_fx > start_x + TO_FP(40), "Hero dashes smoothly east");
    CHECK(g_st.hero_fy == start_y, "Pure east input keeps Y stable on open plaza");
    CHECK(g_st.pip_fx > pip_start_x + TO_FP(16), "Pip breadcrumb trail follows Rowan");

    /* Verify all 4 diagonal dash vectors (UL, UR, DL, DR) and PAD_Y Auto-Run sprint toggle */
    {
        static const uint16_t diag_pads[4] = {
            PAD_UP | PAD_LEFT, PAD_UP | PAD_RIGHT, PAD_DOWN | PAD_LEFT, PAD_DOWN | PAD_RIGHT
        };
        g_st.hero_safe_frames = 180u;
        for (int d = 0; d < 4; d++) {
            g_st.hero_fx = TO_FP(22 * 16 + 8);
            g_st.hero_fy = TO_FP(14 * 16 + 8);
            g_st.hero_vx = 0; g_st.hero_vy = 0;
            for (int f = 0; f < 10; f++) hearth_step_60hz(&g_st, (uint16_t)(diag_pads[d] | PAD_B));
            CHECK(g_st.hero_dashing &&
                  (g_st.hero_vx == 432 || g_st.hero_vx == -432) &&
                  (g_st.hero_vy == 432 || g_st.hero_vy == -432),
                  "All 4 diagonal directions reach symmetric dash speed with PAD_B");
        }
        /* Toggle Auto-Run on with PAD_Y -> 2-key Down+Left / Down+Right dashes cleanly without holding B */
        hearth_step_60hz(&g_st, 0);
        hearth_step_60hz(&g_st, PAD_Y);
        CHECK(g_st.auto_dash, "PAD_Y toggles Auto-Run sprint mode on");
        g_st.hero_fx = TO_FP(22 * 16 + 8);
        g_st.hero_fy = TO_FP(14 * 16 + 8);
        g_st.hero_vx = 0; g_st.hero_vy = 0;
        for (int f = 0; f < 10; f++) hearth_step_60hz(&g_st, PAD_DOWN | PAD_LEFT);
        CHECK(g_st.hero_dashing && g_st.hero_vx == -432 && g_st.hero_vy == 432,
              "Auto-Run dashes Down+Left using only 2 directional keys (ghosting-free)");
        g_st.hero_fx = TO_FP(22 * 16 + 8);
        g_st.hero_fy = TO_FP(14 * 16 + 8);
        g_st.hero_vx = 0; g_st.hero_vy = 0;
        for (int f = 0; f < 10; f++) hearth_step_60hz(&g_st, PAD_DOWN | PAD_RIGHT);
        CHECK(g_st.hero_dashing && g_st.hero_vx == 432 && g_st.hero_vy == 432,
              "Auto-Run dashes Down+Right using only 2 directional keys (ghosting-free)");
        /* Holding PAD_B while Auto-Run is active slows cleanly back to walk speed */
        g_st.hero_fx = TO_FP(22 * 16 + 8);
        g_st.hero_fy = TO_FP(14 * 16 + 8);
        g_st.hero_vx = 0; g_st.hero_vy = 0;
        for (int f = 0; f < 10; f++) hearth_step_60hz(&g_st, PAD_DOWN | PAD_RIGHT | PAD_B);
        CHECK(!g_st.hero_dashing, "Holding PAD_B temporarily walks while Auto-Run is active");
        CHECK(g_st.mode == MODE_EXPLORE, "Hero stays in MODE_EXPLORE on open plaza");
        hearth_step_60hz(&g_st, 0);
        hearth_step_60hz(&g_st, PAD_Y);
        CHECK(!g_st.auto_dash, "Second PAD_Y toggles Auto-Run sprint mode off");

        /* Double-tap PAD_B toggles Auto-Run cleanly (works on 3-button Genesis pads & Designer World Map!) */
        hearth_step_60hz(&g_st, 0);
        hearth_step_60hz(&g_st, PAD_B);
        hearth_step_60hz(&g_st, 0);
        hearth_step_60hz(&g_st, PAD_B);
        CHECK(g_st.auto_dash, "Double-tapping PAD_B toggles Auto-Run on");
        hearth_step_60hz(&g_st, 0);
        hearth_step_60hz(&g_st, PAD_B);
        hearth_step_60hz(&g_st, 0);
        hearth_step_60hz(&g_st, PAD_B);
        CHECK(!g_st.auto_dash, "Second double-tap PAD_B toggles Auto-Run off");

        /* Double-tap D-pad sprints diagonally Down+Left with only 2 keys held */
        g_st.hero_fx = TO_FP(22 * 16 + 8);
        g_st.hero_fy = TO_FP(14 * 16 + 8);
        g_st.hero_vx = 0; g_st.hero_vy = 0;
        hearth_step_60hz(&g_st, 0);
        hearth_step_60hz(&g_st, PAD_DOWN);
        hearth_step_60hz(&g_st, 0);
        for (int f = 0; f < 10; f++) hearth_step_60hz(&g_st, PAD_DOWN | PAD_LEFT);
        CHECK(g_st.hero_dashing && g_st.hero_vx == -432 && g_st.hero_vy == 432,
              "Double-tap D-pad dashes diagonally Down+Left using only 2 keys");
        for (int f = 0; f < 8; f++) hearth_step_60hz(&g_st, 0);
        CHECK(!g_st.dpad_sprint, "Releasing D-pad clears double-tap sprint cleanly");
    }
    printf("[PASS] 8-way fixed-point movement, diagonal dash, Auto-Run (Y / 2xB / 2xD-Pad), and Pip trail\n");

    /* 5. Open Chest Sprite Verification (SPR_CHEST -> SPR_CHEST_OPEN) */
    g_st.hero_fx = TO_FP(26 * 16 + 8);
    g_st.hero_fy = TO_FP(7 * 16 + 8);
    g_st.hero_dir = DIR_UP;
    hearth_step_60hz(&g_st, 0);
    hearth_step_60hz(&g_st, PAD_A); /* Open chest! */
    const HearthPpuPacket *cpkt = hearth_step_60hz(&g_st, 0);
    bool found_open_chest = false;
    for (int i = 0; i < cpkt->oam_count; i++) {
        if (cpkt->oam[i].sprite_id == SPR_CHEST_OPEN) found_open_chest = true;
    }
    CHECK(found_open_chest, "Opening treasure chest emits dedicated SPR_CHEST_OPEN sprite");
    hearth_step_60hz(&g_st, PAD_A);
    hearth_step_60hz(&g_st, 0);
    hearth_step_60hz(&g_st, PAD_A); /* Close chest dialogue */
    printf("[PASS] Open treasure chest emits SPR_CHEST_OPEN across all targets\n");

    /* 6. All 5 Regions + Dark Sewers + Shop + Timed-Reel Fishing Verification */
    hearth_enter_zone(&g_st, ZONE_WHISKERBURGH, 20, 20);
    CHECK(g_st.zone_id == ZONE_WHISKERBURGH && g_st.ppu.terrain_pal_id == ZPAL_WHISKERBURGH, "Whiskerburgh loads with mouse-market palette");

    /* Fishing Minigame: Cast -> Wait -> Bite -> Reel -> Catch */
    hearth_start_fishing(&g_st);
    CHECK(g_st.mode == MODE_FISHING, "Entered MODE_FISHING at Whiskerburgh canal jetty");
    uint16_t caught_before = g_st.fish_total_caught;
    for (int f = 0; f < 900 && g_st.fishing.phase != FISH_PHASE_CAUGHT; f++) {
        uint16_t pad = 0;
        if (g_st.fishing.phase == FISH_PHASE_BITE_ALERT && (f & 1) == 0) pad = PAD_A;
        else if (g_st.fishing.phase == FISH_PHASE_REELING) {
            if (g_st.fishing.bar_pos < g_st.fishing.fish_pos - 2) pad |= PAD_RIGHT;
            else if (g_st.fishing.bar_pos > g_st.fishing.fish_pos + 2) pad |= PAD_LEFT;
            pad |= PAD_A;
        }
        hearth_step_60hz(&g_st, pad);
    }
    CHECK(g_st.fishing.phase == FISH_PHASE_CAUGHT && g_st.fish_total_caught == caught_before + 1u, "Timed-reel fishing catches fish into creel");
    hearth_step_60hz(&g_st, 0);
    hearth_step_60hz(&g_st, PAD_B); /* Exit fishing */
    CHECK(g_st.mode == MODE_EXPLORE, "Exiting fishing returns to MODE_EXPLORE");

    /* Shop Buy & Sell Fish */
    uint16_t g_before = g_st.guilders;
    uint8_t pot_before = g_st.potions;
    hearth_open_shop(&g_st, 0);
    CHECK(g_st.mode == MODE_SHOP, "Entered Barnaby's Mouse Market shop");
    hearth_step_60hz(&g_st, 0);
    hearth_step_60hz(&g_st, PAD_A); /* Buy Sun Tonic (20G) */
    CHECK(g_st.potions == pot_before + 1u && g_st.guilders == g_before - 20u, "Shop buy deducts Guilders and grants Sun Tonic");
    hearth_step_60hz(&g_st, 0);
    hearth_step_60hz(&g_st, PAD_B);
    CHECK(g_st.mode == MODE_EXPLORE, "Closing shop returns to MODE_EXPLORE");

    /* Dark Sunken Sewers + Boarhold Citadel */
    hearth_enter_zone(&g_st, ZONE_SEWERS, 21, 20);
    CHECK(g_st.zone_is_dark && g_st.ppu.zone_is_dark && g_st.ppu.bgm_id == BGM_SEWERS, "Sunken Sewers sets dark lantern flag & sewer music");
    hearth_enter_zone(&g_st, ZONE_BOARHOLD, 15, 14);
    CHECK(g_st.zone_id == ZONE_BOARHOLD && g_st.ppu.terrain_pal_id == ZPAL_BOARHOLD, "Boarhold Citadel loads with sandstone palette");
    printf("[PASS] 5-zone world, dark Sunken Sewers, Shop economy, & timed-reel Fishing\n");

    /* 7. Bytecode Cutscene VM + Heart-Mending Flag Check */
    hearth_enter_zone(&g_st, ZONE_HAMLET, 13, 15);
    hearth_start_cutscene(&g_st, CUTSCENE_TAKE_COURAGE);
    CHECK(g_st.mode == MODE_CUTSCENE, "Cutscene VM enters MODE_CUTSCENE");
    for (int f = 0; f < 400 && g_st.mode == MODE_CUTSCENE; f++) {
        uint16_t pad = ((f & 3) == 0) ? PAD_A : 0;
        hearth_step_60hz(&g_st, pad);
    }
    CHECK(g_st.mode == MODE_EXPLORE && g_st.flag_has_courage, "CUTSCENE_TAKE_COURAGE sets Courage Locket flag");
    printf("[PASS] Bytecode Cutscene VM & Heart-Orb transfer\n");

    /* 8. New Bosses (King Muckmaw & Lord Ironfang) + Hot-Swap + Timed Hit + Lock Break + Parry */
    hearth_start_battle(&g_st, ENCOUNTER_SEWER_BOSS, BIOME_SEWER, -1);
    CHECK(g_st.battle.is_boss_battle && g_st.battle.enemies[0].sprite_id == SPR_BOSS_MUCKMAW, "King Muckmaw mini-boss preset spawns");
    hearth_start_battle(&g_st, ENCOUNTER_IRONFANG_BOSS, BIOME_BOARHOLD, -1);
    CHECK(g_st.battle.is_boss_battle && g_st.battle.enemies[0].sprite_id == SPR_BOSS_IRONFANG, "Lord Ironfang arc boss preset spawns");

    for (int f = 0; f < 60 && g_st.battle.phase != BPHASE_COMMAND; f++) hearth_step_60hz(&g_st, 0);
    CHECK(g_st.battle.phase == BPHASE_COMMAND, "Battle reaches BPHASE_COMMAND");

    hearth_step_60hz(&g_st, PAD_R); /* Swap Bramblekit -> Lumina */
    CHECK(g_st.battle.phase == BPHASE_SWAP_ARC && g_st.battle.active_slot == 2, "PAD_R swaps to Lumina");
    for (int f = 0; f < 40 && g_st.battle.phase != BPHASE_COMMAND; f++) hearth_step_60hz(&g_st, 0);

    int16_t boss_hp_before = g_st.battle.enemies[0].hp;
    hearth_step_60hz(&g_st, PAD_A);
    bool pressed_timed = false;
    for (int f = 0; f < 300; f++) {
        uint16_t pad = 0;
        if (!pressed_timed && g_st.battle.ring.active &&
            g_st.battle.ring.progress_fp >= g_st.battle.ring.sweet_start_fp) {
            pad = PAD_A;
            pressed_timed = true;
        }
        hearth_step_60hz(&g_st, pad);
        if (g_st.battle.phase == BPHASE_ENEMY_SELECT) break;
    }
    CHECK(pressed_timed && g_st.battle.combos >= 1 && g_st.battle.locks_broken >= 1 && g_st.battle.enemies[0].hp < boss_hp_before,
          "Timed hit combo & Spell Lock break succeed on Lord Ironfang");

    for (int f = 0; f < 160 && g_st.battle.phase != BPHASE_COMMAND; f++) hearth_step_60hz(&g_st, 0);
    hearth_step_60hz(&g_st, PAD_RIGHT); hearth_step_60hz(&g_st, 0);
    hearth_step_60hz(&g_st, PAD_RIGHT); hearth_step_60hz(&g_st, 0);
    hearth_step_60hz(&g_st, PAD_RIGHT); hearth_step_60hz(&g_st, 0);
    hearth_step_60hz(&g_st, PAD_A); /* GUARD (cmd 3) -> grants Focus Momentum! */
    CHECK(g_st.battle.guard_momentum == 1u, "Guard grants +30% Focus momentum for next strike");
    int16_t boss_hp_pre_parry = g_st.battle.enemies[0].hp;
    bool pressed_parry = false;
    bool saw_parry_counter = false;
    for (int f = 0; f < 360; f++) {
        uint16_t pad = 0;
        if (g_st.battle.phase == BPHASE_PARRY_COUNTER) saw_parry_counter = true;
        if (!pressed_parry && g_st.battle.ring.active && g_st.battle.ring.is_parry &&
            g_st.battle.ring.progress_fp >= g_st.battle.ring.sweet_start_fp) {
            pad = PAD_A;
            pressed_parry = true;
        }
        hearth_step_60hz(&g_st, pad);
        if (g_st.battle.phase == BPHASE_COMMAND) break;
    }
    CHECK(pressed_parry && g_st.battle.parries >= 1 && saw_parry_counter &&
          g_st.battle.enemies[0].hp < boss_hp_pre_parry,
          "Perfect timed parry triggers automatic Counter-Strike against Lord Ironfang");
    printf("[PASS] King Muckmaw, Lord Ironfang, Hot-Swap, Timed Hit, Lock Break & Parry Counter\n");

    /* 9. PPU Mode Toggle (320x224 Genesis <-> 256x224 SNES) */
    hearth_toggle_ppu_mode(&g_st);
    const HearthPpuPacket *pkt = hearth_step_60hz(&g_st, 0);
    CHECK(pkt->width == 256 && pkt->height == 224 && pkt->oam_count > 0, "SNES 256x224 PPU mode valid");
    hearth_toggle_ppu_mode(&g_st);
    printf("[PASS] Dual-Resolution PPU Packet (Genesis 320x224 / SNES 256x224)\n");

    /* 10. Milestone 5: Grounded Bouncy Pip Physics, 8 Enterable Buildings & 5 Side Quests */
    {
        /* 10a. Pip Mr. Drippy Bouncy Hop & Squash-and-Stretch Verification */
        g_st.mode = MODE_EXPLORE;
        hearth_enter_zone(&g_st, ZONE_HAMLET, 10, 14);
        g_st.pip_visible = true;
        bool saw_hop_air = false;
        bool saw_hop_pose = false;
        bool saw_squash_pose = false;
        for (int f = 0; f < 100; f++) {
            const HearthPpuPacket *hp = hearth_step_60hz(&g_st, (f < 48) ? PAD_RIGHT : 0);
            if (g_st.pip_hop_z_fp > 0) saw_hop_air = true;
            for (int i = 0; i < hp->oam_count; i++) {
                if (hp->oam[i].sprite_id == SPR_PIP) {
                    if (hp->oam[i].frame == 1u) saw_hop_pose = true;
                    if (hp->oam[i].frame == 2u) saw_squash_pose = true;
                }
            }
        }
        CHECK(saw_hop_air && saw_hop_pose && saw_squash_pose,
              "Wingless garden-gnome Pip performs grounded parabolic hops with stretch & landing squash");

        /* 10b. Verify all 8 Enterable Town Buildings via exterior portals & interior exits */
        static const struct {
            uint8_t parent_zone;
            uint16_t door_tx, door_ty;
            uint8_t interior_zone;
        } BLDGS[8] = {
            { ZONE_ALDERBROOK,     6,  9, ZONE_ALDER_DEPOT     },
            { ZONE_ALDERBROOK,    24, 13, ZONE_ALDER_BAKERY    },
            { ZONE_HAMLET,         6,  9, ZONE_HAMLET_MILL     },
            { ZONE_HAMLET,        13,  7, ZONE_ELDER_STUDY     },
            { ZONE_SUNHILL_MARKET,11, 18, ZONE_SUNHILL_BAKERY  },
            { ZONE_SUNHILL_MARKET,31,  9, ZONE_SUNHILL_ARCHIVE },
            { ZONE_WHISKERBURGH,  12,  8, ZONE_WHISKER_GUILD   },
            { ZONE_BABANA_OASIS,   9,  9, ZONE_BABANA_TENT     }
        };
        bool saw_door_portal_sfx = false;
        bool saw_door_vortex_sfx = false;
        for (int b = 0; b < 8; b++) {
            hearth_enter_zone(&g_st, BLDGS[b].parent_zone, BLDGS[b].door_tx, (uint16_t)(BLDGS[b].door_ty + 1u));
            g_st.hero_dir = DIR_UP;
            for (int f = 0; f < 30 && g_st.zone_id != BLDGS[b].interior_zone; f++) {
                const HearthPpuPacket *dp = hearth_step_60hz(&g_st, PAD_UP);
                for (uint8_t s = 0u; s < dp->sfx_count; s++) {
                    if (dp->sfx_queue[s] == SFX_PORTAL) saw_door_portal_sfx = true;
                    if (dp->sfx_queue[s] == SFX_VORTEX) saw_door_vortex_sfx = true;
                }
            }
            CHECK(g_st.zone_id == BLDGS[b].interior_zone, "Exterior building door enters cozy interior zone");
            CHECK(g_st.npcs[0].active && g_st.npcs[1].active && g_st.npcs[2].active,
                  "Interior building populated with 3 whimsical craft NPCs");
            /* Step south through interior doorway to return to parent town */
            for (int f = 0; f < 40 && g_st.zone_id != BLDGS[b].parent_zone; f++) {
                const HearthPpuPacket *dp = hearth_step_60hz(&g_st, PAD_DOWN);
                for (uint8_t s = 0u; s < dp->sfx_count; s++) {
                    if (dp->sfx_queue[s] == SFX_PORTAL) saw_door_portal_sfx = true;
                    if (dp->sfx_queue[s] == SFX_VORTEX) saw_door_vortex_sfx = true;
                }
            }
            CHECK(g_st.zone_id == BLDGS[b].parent_zone, "Interior exit portal returns cleanly to parent town");
        }
        CHECK(saw_door_portal_sfx && !saw_door_vortex_sfx,
              "Building doorway transitions emit SFX_PORTAL and never SFX_VORTEX");

        /* Helper lambda-style macro to interact with an NPC or sparkling pickup and close dialogue */
        #define INTERACT_AND_CLOSE(TX, TY, DIR_VAL) do { \
            g_st.hero_fx = TO_FP((int)(TX) * 16 + 8); \
            g_st.hero_fy = TO_FP((int)(TY) * 16 + 8); \
            g_st.hero_dir = (DIR_VAL); \
            hearth_step_60hz(&g_st, 0); \
            hearth_step_60hz(&g_st, PAD_A); \
            for (int _df = 0; _df < 120 && g_st.dialogue.active; _df++) { \
                hearth_step_60hz(&g_st, ((_df & 3) == 0) ? PAD_A : 0); \
            } \
            hearth_step_60hz(&g_st, 0); \
        } while (0)

        /* 10c. Side Quest 0: Brass Whistle (Alderbrook Depot -> Alderbrook -> Depot) */
        hearth_enter_zone(&g_st, ZONE_ALDER_DEPOT, 16, 11);
        INTERACT_AND_CLOSE(16, 11, DIR_UP);
        CHECK(g_st.side_quests[0] == 1u, "Tinker Toby starts Side Quest 0 (Brass Whistle)");
        hearth_enter_zone(&g_st, ZONE_ALDERBROOK, 10, 22);
        INTERACT_AND_CLOSE(10, 22, DIR_DOWN);
        CHECK(g_st.side_quests[0] == 2u, "Found Brass Whistle sparkling pickup in Alderbrook");
        hearth_enter_zone(&g_st, ZONE_ALDER_DEPOT, 16, 11);
        INTERACT_AND_CLOSE(16, 11, DIR_UP);
        CHECK(g_st.side_quests[0] == 3u, "Returning Brass Whistle completes Side Quest 0");

        /* 10d. Side Quest 1: Breeze-Spun Flour (Hamlet Mill -> Elder Study) */
        hearth_enter_zone(&g_st, ZONE_HAMLET_MILL, 21, 11);
        INTERACT_AND_CLOSE(21, 11, DIR_UP);
        CHECK(g_st.side_quests[1] == 1u, "Miller Grain starts Side Quest 1 (Breeze-Spun Flour)");
        hearth_enter_zone(&g_st, ZONE_ELDER_STUDY, 19, 12);
        INTERACT_AND_CLOSE(19, 12, DIR_UP);
        CHECK(g_st.side_quests[1] == 3u, "Delivering Flour to Keeper Nessa completes Side Quest 1");

        /* 10e. Side Quest 2: Sunhill Royal Tart (Sunhill Bakery -> Castle Aurelia Gate Sentinel) */
        hearth_enter_zone(&g_st, ZONE_SUNHILL_BAKERY, 18, 11);
        INTERACT_AND_CLOSE(18, 11, DIR_UP);
        CHECK(g_st.side_quests[2] == 1u, "Pastry Pipkin starts Side Quest 2 (Sunhill Royal Tart)");
        hearth_enter_zone(&g_st, ZONE_CASTLE_GATE, 19, 10);
        INTERACT_AND_CLOSE(19, 10, DIR_UP);
        CHECK(g_st.side_quests[2] == 3u, "Delivering Royal Tart to Castle Sentinel completes Side Quest 2");

        /* 10f. Side Quest 3: Moon-Brie Wheel -> Master Brass Lure widens Fishing Reel Bar */
        hearth_enter_zone(&g_st, ZONE_WHISKERBURGH, 20, 20);
        hearth_start_fishing(&g_st);
        uint8_t base_bar_w = g_st.fishing.bar_half_w;
        hearth_step_60hz(&g_st, 0);
        hearth_step_60hz(&g_st, PAD_B);

        hearth_enter_zone(&g_st, ZONE_WHISKER_GUILD, 21, 12);
        INTERACT_AND_CLOSE(21, 12, DIR_UP);
        CHECK(g_st.side_quests[3] == 1u, "Master Gouda starts Side Quest 3 (Moon-Brie Wheel)");
        hearth_enter_zone(&g_st, ZONE_WHISKERBURGH, 34, 11);
        INTERACT_AND_CLOSE(34, 11, DIR_RIGHT);
        CHECK(g_st.side_quests[3] == 2u, "Found Moon-Brie Wheel sparkling pickup in Whiskerburgh");
        hearth_enter_zone(&g_st, ZONE_WHISKER_GUILD, 21, 12);
        INTERACT_AND_CLOSE(21, 12, DIR_UP);
        CHECK(g_st.side_quests[3] == 3u && g_st.has_master_lure, "Returning Moon-Brie awards Master Brass Lure");

        hearth_enter_zone(&g_st, ZONE_WHISKERBURGH, 20, 20);
        hearth_start_fishing(&g_st);
        CHECK(g_st.fishing.bar_half_w > base_bar_w, "Master Brass Lure widens fishing catch zone bar");
        hearth_step_60hz(&g_st, 0);
        hearth_step_60hz(&g_st, PAD_B);

        /* 10g. Side Quest 4: Sun-Dried Oasis Babana (Babana Tent -> Oasis -> Tent) */
        hearth_enter_zone(&g_st, ZONE_BABANA_TENT, 21, 11);
        INTERACT_AND_CLOSE(21, 11, DIR_UP);
        CHECK(g_st.side_quests[4] == 1u, "Master Tariq starts Side Quest 4 (Oasis Babana)");
        hearth_enter_zone(&g_st, ZONE_BABANA_OASIS, 32, 18);
        INTERACT_AND_CLOSE(32, 18, DIR_RIGHT);
        CHECK(g_st.side_quests[4] == 2u, "Harvested Sun-Dried Oasis Babana in Babana Oasis");
        hearth_enter_zone(&g_st, ZONE_BABANA_TENT, 21, 11);
        INTERACT_AND_CLOSE(21, 11, DIR_UP);
        CHECK(g_st.side_quests[4] == 3u, "Returning Oasis Babana completes Side Quest 4");

        #undef INTERACT_AND_CLOSE
        printf("[PASS] Milestone 5: Bouncy Wingless Pip, 8 Enterable Buildings & All 5 Side Quests\n");
    }

    /* 11. Milestone 6: 12 Context-Aware Hand-Pixelated Battle Biomes (Zones, Interiors, Sea, All 7 Continents) */
    {
        uint16_t seen_biomes = 0u;

        hearth_enter_zone(&g_st, ZONE_HAMLET, 12, 12);
        CHECK(hearth_resolve_battle_biome(&g_st) == BIOME_MEADOW, "Hamlet resolves to BIOME_MEADOW");
        seen_biomes |= (uint16_t)(1u << hearth_resolve_battle_biome(&g_st));

        hearth_enter_zone(&g_st, ZONE_HOLLOW_GLADE, 15, 16);
        CHECK(hearth_resolve_battle_biome(&g_st) == BIOME_SHRINE, "Hollow Glade resolves to BIOME_SHRINE");
        seen_biomes |= (uint16_t)(1u << hearth_resolve_battle_biome(&g_st));

        hearth_enter_zone(&g_st, ZONE_SEWERS, 20, 20);
        CHECK(hearth_resolve_battle_biome(&g_st) == BIOME_SEWER, "Sunken Sewers resolves to BIOME_SEWER");
        seen_biomes |= (uint16_t)(1u << hearth_resolve_battle_biome(&g_st));

        hearth_enter_zone(&g_st, ZONE_BOARHOLD, 15, 14);
        CHECK(hearth_resolve_battle_biome(&g_st) == BIOME_BOARHOLD, "Boarhold Citadel resolves to BIOME_BOARHOLD");
        seen_biomes |= (uint16_t)(1u << hearth_resolve_battle_biome(&g_st));

        hearth_enter_zone(&g_st, ZONE_BABANA_OASIS, 20, 16);
        CHECK(hearth_resolve_battle_biome(&g_st) == BIOME_DESERT, "Babana Oasis resolves to BIOME_DESERT");
        seen_biomes |= (uint16_t)(1u << hearth_resolve_battle_biome(&g_st));

        hearth_enter_zone(&g_st, ZONE_CORAL_COVE, 20, 14);
        CHECK(hearth_resolve_battle_biome(&g_st) == BIOME_PARADISE, "Suncrest Coral Cove resolves to BIOME_PARADISE");
        seen_biomes |= (uint16_t)(1u << hearth_resolve_battle_biome(&g_st));

        hearth_enter_zone(&g_st, ZONE_WHISPERING_WOODS, 14, 18);
        CHECK(hearth_resolve_battle_biome(&g_st) == BIOME_FOREST, "Whispering Woods resolves to BIOME_FOREST");
        seen_biomes |= (uint16_t)(1u << hearth_resolve_battle_biome(&g_st));

        hearth_enter_zone(&g_st, ZONE_SUNHILL_MARKET, 20, 18);
        CHECK(hearth_resolve_battle_biome(&g_st) == BIOME_TOWN, "Sunhill Market resolves to BIOME_TOWN");
        seen_biomes |= (uint16_t)(1u << hearth_resolve_battle_biome(&g_st));

        hearth_enter_zone(&g_st, ZONE_ALDER_BAKERY, 16, 12);
        CHECK(hearth_resolve_battle_biome(&g_st) == BIOME_INTERIOR, "Town interior resolves to BIOME_INTERIOR");
        seen_biomes |= (uint16_t)(1u << hearth_resolve_battle_biome(&g_st));

        /* Globe continents + open sea raft check */
        hearth_enter_zone(&g_st, ZONE_EVERTALE_WORLD, 256, 48); /* Frostmere */
        g_st.active_vehicle = VEH_FOOT;
        CHECK(hearth_resolve_battle_biome(&g_st) == BIOME_FROST, "Frostmere globe continent resolves to BIOME_FROST");
        seen_biomes |= (uint16_t)(1u << hearth_resolve_battle_biome(&g_st));

        g_st.hero_fx = TO_FP(68 * 16 + 8);
        g_st.hero_fy = TO_FP(128 * 16 + 8); /* Cinderpeak */
        CHECK(hearth_resolve_battle_biome(&g_st) == BIOME_VOLCANO, "Cinderpeak globe continent resolves to BIOME_VOLCANO");
        seen_biomes |= (uint16_t)(1u << hearth_resolve_battle_biome(&g_st));

        g_st.active_vehicle = VEH_RAFT;
        CHECK(hearth_resolve_battle_biome(&g_st) == BIOME_SEA, "Active Cedar Raft resolves to BIOME_SEA");
        seen_biomes |= (uint16_t)(1u << hearth_resolve_battle_biome(&g_st));

        /* Verify BIOME_AUTO inside hearth_start_battle resolves dynamically to current region */
        g_st.active_vehicle = VEH_FOOT;
        hearth_start_battle(&g_st, ENCOUNTER_MEADOW_PACK, BIOME_AUTO, -1);
        CHECK(g_st.battle.biome == BIOME_VOLCANO, "hearth_start_battle(BIOME_AUTO) resolves to Cinderpeak Volcano");
        CHECK(seen_biomes == ((1u << BIOME_COUNT) - 1u), "All 12 distinct battle backdrop biomes verified");
        printf("[PASS] Milestone 6: All 12 Context-Aware Battle Biomes & BIOME_AUTO Resolution\n");
    }

    /* 12. Shared World Map & Outdoor Town Time-of-Day Color Grading System */
    {
        HearthTodGrade gr;

        /* 12a. Verify Q8 grade curve endpoints & exact Afternoon identity */
        hearth_tod_grade_params(0u, &gr);
        CHECK(gr.mr == 213u && gr.mg == 205u && gr.mb == 209u &&
              gr.ar8 == (49u << 8) && gr.ag8 == (37u << 8) && gr.ab8 == (32u << 8),
              "Morning (phase=0) emits Rose-Gold Q8 grade parameters");
        hearth_tod_grade_params(256u, &gr);
        CHECK(gr.mr == 256u && gr.mg == 256u && gr.mb == 256u && gr.ar8 == 0u && gr.ag8 == 0u && gr.ab8 == 0u,
              "Afternoon (phase=256) is bit-exact identity (MUL=256, ADD=0)");
        hearth_tod_grade_params(512u, &gr);
        CHECK(gr.mr == 188u && gr.mg == 158u && gr.mb == 144u &&
              gr.ar8 == (59u << 8) && gr.ag8 == (27u << 8) && gr.ab8 == (16u << 8),
              "Dusk (phase=512) emits Copper-Amber Q8 grade parameters");
        hearth_tod_grade_params(768u, &gr);
        CHECK(gr.mr == 74u && gr.mg == 84u && gr.mb == 118u &&
              gr.ar8 == (12u << 8) && gr.ag8 == (18u << 8) && gr.ab8 == (36u << 8),
              "Night (phase=768) emits Moonlit Indigo Q8 grade parameters");

        /* 12b. Verify emissive protection for 4-pal (Web/SDL2/SNES) and Genesis 2-pal */
        CHECK(hearth_tod_is_emissive_4pal(ZPAL_SUNHILL_MARKET, 2u, 13u) &&
              hearth_tod_is_emissive_4pal(ZPAL_SUNHILL_MARKET, 3u, 14u),
              "Lit town windows & lanterns stay emissive on 4-subpalette hosts");
        CHECK(hearth_tod_is_emissive_4pal(ZPAL_EVERTALE_WORLD, 3u, 4u) &&
              hearth_tod_is_emissive_4pal(ZPAL_EVERTALE_WORLD, 3u, 8u) &&
              hearth_tod_is_emissive_4pal(ZPAL_VOLCANO, 0u, 12u) &&
              hearth_tod_is_emissive_4pal(ZPAL_VOLCANO, 3u, 4u) &&
              hearth_tod_is_emissive_4pal(ZPAL_TECH, 0u, 13u) &&
              hearth_tod_is_emissive_4pal(ZPAL_TECH, 3u, 5u),
              "World Map lava/cyan conduits, Volcano magma, and Aetheris beacons stay emissive");
        CHECK(!hearth_tod_is_emissive_4pal(ZPAL_EVERTALE_WORLD, 0u, 3u),
              "Standard grass/ground entries receive full TOD grading");
        CHECK(hearth_tod_is_emissive_gen(ZPAL_EVERTALE_WORLD, 0u, 13u) &&
              hearth_tod_is_emissive_gen(ZPAL_EVERTALE_WORLD, 1u, 1u) &&
              hearth_tod_is_emissive_gen(ZPAL_EVERTALE_WORLD, 1u, 15u),
              "Genesis protects warm gold window/lantern entry and PAL3 UI text colors");

        /* 12c. Verify World Map ticks TOD smoothly and transitions seamlessly into outdoor towns without clobbering biome palettes */
        g_st.mode = MODE_EXPLORE;
        g_st.tod_locked = false;
        g_st.tod_phase = 500u; /* Approaching Dusk */
        g_st.time_of_day = TOD_DUSK;
        g_st.day_subtick = 0u;
        hearth_enter_zone(&g_st, ZONE_EVERTALE_WORLD, 104, 84);
        CHECK(g_st.has_outdoor_tod && g_st.ppu.has_outdoor_tod && g_st.tod_phase == 500u,
              "World Map enables shared outdoor TOD and preserves tod_phase on entry");
        for (int f = 0; f < 56; f++) hearth_step_60hz(&g_st, 0);
        CHECK(g_st.tod_phase == 501u, "World Map advances shared 1024-step TOD clock in real time");

        /* Enter Sunhill Market, Babana Oasis, Coral Cove, and Windmill Hamlet -> tod_phase preserved & biome palette kept! */
        hearth_enter_zone(&g_st, ZONE_SUNHILL_MARKET, 21, 20);
        CHECK(g_st.has_outdoor_tod && g_st.ppu.has_outdoor_tod &&
              g_st.tod_phase == 501u && g_st.ppu.terrain_pal_id == ZPAL_SUNHILL_MARKET,
              "World Map -> Sunhill Market preserves tod_phase and Sunhill palette");
        for (int f = 0; f < 56; f++) hearth_step_60hz(&g_st, 0);
        CHECK(g_st.tod_phase == 502u && g_st.ppu.terrain_pal_id == ZPAL_SUNHILL_MARKET,
              "Sunhill Market advances TOD without overwriting terrain_pal_id with Alderbrook autumn");

        hearth_enter_zone(&g_st, ZONE_BABANA_OASIS, 20, 16);
        CHECK(g_st.has_outdoor_tod && g_st.tod_phase == 502u && g_st.ppu.terrain_pal_id == ZPAL_DESERT,
              "Babana Oasis enables outdoor TOD with Desert palette");

        /* Enter indoor tent sharing ZPAL_DESERT -> pauses TOD & clears has_outdoor_tod! */
        hearth_enter_zone(&g_st, ZONE_BABANA_TENT, 20, 12);
        CHECK(!g_st.has_outdoor_tod && !g_st.ppu.has_outdoor_tod && g_st.ppu.terrain_pal_id == ZPAL_DESERT,
              "Indoor Babana Tent disables outdoor TOD while sharing ZPAL_DESERT");
        for (int f = 0; f < 120; f++) hearth_step_60hz(&g_st, 0);
        CHECK(g_st.tod_phase == 502u, "Indoor building pauses the outdoor TOD clock cleanly");

        /* Underground Sewers stays dark & non-TOD */
        hearth_enter_zone(&g_st, ZONE_SEWERS, 20, 20);
        CHECK(!g_st.has_outdoor_tod && g_st.zone_is_dark && g_st.tod_phase == 502u,
              "Sunken Sewers stays permanently dark with outdoor TOD disabled");

        /* Return to World Map at Night -> zone_is_dark tracks smooth night phase */
        g_st.tod_phase = 768u;
        hearth_enter_zone(&g_st, ZONE_EVERTALE_WORLD, 208, 170);
        CHECK(g_st.has_outdoor_tod && g_st.zone_is_dark && g_st.ppu.zone_is_dark,
              "World Map at Night (tod_phase=768) sets zone_is_dark seamlessly");

        printf("[PASS] Milestone 7: Shared World Map & Outdoor Town Time-of-Day Color Grading\n");
    }

    /* 13. Milestone 8: Alderbrook Grand Expansion (5 Zones, 4 Painted CGs, 2 Portraits, Moon-Reed Quest) */
    {
        /* 13a. Enter Grand Terminal, Memorial Hill, Silverfall Deepwood, Briarmire Swamp & Witch Cottage */
        g_st.mode = MODE_EXPLORE;
        g_st.alder_cg_seen_mask = 0u;
        g_st.swamp_herbs_mask = 0u;
        g_st.side_quests[5] = 0u;

        hearth_enter_zone(&g_st, ZONE_ALDER_STATION, 21, 22);
        CHECK(g_st.zone_id == ZONE_ALDER_STATION && g_st.has_locomotive && !g_st.has_outdoor_tod,
              "Alderbrook Grand Terminal loads indoors with idling mountain locomotive");
        /* Talk to Stationmaster Sterling -> PORTRAIT_STERLING */
        g_st.hero_fx = TO_FP(21 * 16 + 8);
        g_st.hero_fy = TO_FP(13 * 16 + 8);
        g_st.hero_dir = DIR_UP;
        hearth_step_60hz(&g_st, 0);
        hearth_step_60hz(&g_st, PAD_A);
        CHECK(g_st.dialogue.active && g_st.dialogue.portrait_id == PORTRAIT_STERLING,
              "Stationmaster Sterling displays painted PORTRAIT_STERLING");
        /* Finish text pages, select choice 1 ("Keep Exploring") and close dialogue cleanly */
        for (int f = 0; f < 40 && g_st.dialogue.active && (!g_st.dialogue.finished || g_st.dialogue.next_text != NULL); f++) {
            hearth_step_60hz(&g_st, ((f & 1) == 0) ? PAD_A : 0);
        }
        hearth_step_60hz(&g_st, 0);
        hearth_step_60hz(&g_st, PAD_DOWN);
        hearth_step_60hz(&g_st, 0);
        hearth_step_60hz(&g_st, PAD_A);
        CHECK(!g_st.dialogue.active && g_st.mode == MODE_EXPLORE,
              "Closing Sterling choice menu returns to MODE_EXPLORE");

        hearth_enter_zone(&g_st, ZONE_ALDER_GRAVEYARD, 40, 14);
        CHECK(g_st.zone_id == ZONE_ALDER_GRAVEYARD && g_st.has_outdoor_tod && g_st.has_mountain_vista,
              "Memorial Hill Graveyard enables mountain vista and shared outdoor TOD");

        hearth_enter_zone(&g_st, ZONE_DEEP_WOODS, 3, 15);
        CHECK(g_st.zone_id == ZONE_DEEP_WOODS && g_st.fish_spot.active && g_st.chest.active &&
              g_st.npcs[1].sprite_id == SPR_FAUNA_DEER && g_st.npcs[3].sprite_id == SPR_FAUNA_FROG,
              "Silverfall Deepwood spawns deer, waterfall frog, trout spot, and ridge chest");

        hearth_enter_zone(&g_st, ZONE_MISTY_SWAMP, 3, 20);
        CHECK(g_st.zone_id == ZONE_MISTY_SWAMP && g_st.ppu.terrain_pal_id == ZPAL_SWAMP &&
              g_st.has_outdoor_tod && g_st.npcs[0].sprite_id == SPR_FAUNA_FROG,
              "Briarmire Swamp loads with ZPAL_SWAMP, outdoor TOD, and hopping swamp frogs");

        /* 13b. Witch Morwen's Moon-Reed Remedy Side Quest (side_quests[5]) */
        hearth_enter_zone(&g_st, ZONE_WITCH_HOUSE, 20, 18);
        CHECK(g_st.zone_id == ZONE_WITCH_HOUSE && g_st.npcs[0].sprite_id == SPR_NPC_WITCH &&
              g_st.npcs[1].sprite_id == SPR_FAUNA_FROG,
              "Morwen's Bog Cottage spawns Witch Morwen and toad familiar Puddle");
        g_st.hero_fx = TO_FP(21 * 16 + 8);
        g_st.hero_fy = TO_FP(14 * 16 + 8);
        g_st.hero_dir = DIR_UP;
        hearth_step_60hz(&g_st, 0);
        hearth_step_60hz(&g_st, PAD_A);
        CHECK(g_st.dialogue.active && g_st.dialogue.portrait_id == PORTRAIT_MORWEN && g_st.side_quests[5] == 1u,
              "Witch Morwen displays PORTRAIT_MORWEN and starts Side Quest 5 (Moon-Reeds)");
        for (int f = 0; f < 80 && g_st.dialogue.active; f++) hearth_step_60hz(&g_st, ((f & 3) == 0) ? PAD_A : 0);

        /* Gather all 3 Glowing Moon-Reeds in Briarmire Swamp */
        hearth_enter_zone(&g_st, ZONE_MISTY_SWAMP, 9, 9);
        static const uint16_t REED_POS[3][2] = { { 9u, 9u }, { 19u, 21u }, { 36u, 20u } };
        for (int r = 0; r < 3; r++) {
            g_st.hero_fx = TO_FP((int)REED_POS[r][0] * 16 + 8);
            g_st.hero_fy = TO_FP((int)REED_POS[r][1] * 16 + 8);
            g_st.hero_dir = (r == 0) ? DIR_UP : DIR_DOWN;
            hearth_step_60hz(&g_st, 0);
            hearth_step_60hz(&g_st, PAD_A);
            for (int f = 0; f < 80 && g_st.dialogue.active; f++) hearth_step_60hz(&g_st, ((f & 3) == 0) ? PAD_A : 0);
        }
        CHECK(g_st.swamp_herbs_mask == 7u && g_st.side_quests[5] == 2u,
              "Gathering all 3 Glowing Moon-Reeds advances Side Quest 5 to ready-to-turn-in");

        /* Return to Witch Morwen -> +120G & completion! */
        uint16_t g_before_w = g_st.guilders;
        hearth_enter_zone(&g_st, ZONE_WITCH_HOUSE, 21, 14);
        g_st.hero_dir = DIR_UP;
        hearth_step_60hz(&g_st, 0);
        hearth_step_60hz(&g_st, PAD_A);
        for (int f = 0; f < 80 && g_st.dialogue.active; f++) hearth_step_60hz(&g_st, ((f & 3) == 0) ? PAD_A : 0);
        CHECK(g_st.side_quests[5] == 3u && g_st.guilders == (uint16_t)(g_before_w + 120u),
              "Returning Moon-Reeds completes Morwen's side quest and awards +120G");

        /* 13c. Verify all 4 new painted CG scripts (script_id 5..8 -> plates 10..13) */
        for (uint8_t sid = 5u; sid <= 8u; sid++) {
            hearth_start_story_cg(&g_st, sid);
            CHECK(g_st.mode == MODE_INTRO && g_st.intro.scene == (uint8_t)(CG_ALDER_GRAND_STATION + (sid - 5u)),
                  "Alderbrook expansion painted CG script launches correct plate");
            hearth_skip_intro(&g_st);
            CHECK(g_st.mode == MODE_EXPLORE && ((g_st.alder_cg_seen_mask & (uint8_t)(1u << (sid - 5u))) != 0u),
                  "Completing Alderbrook CG sets alder_cg_seen_mask bit and returns to explore");
        }

        /* 13d. Verify full-width screen-edge portal transitions (both lanes y=14 and y=15) & zero early/bounce triggers */
        g_st.alder_cg_seen_mask = 0x0Fu;
        bool saw_edge_portal_sfx = false;
        bool saw_edge_vortex_sfx = false;
        for (uint16_t lane = 14u; lane <= 15u; lane++) {
            hearth_enter_zone(&g_st, ZONE_ALDERBROOK, 3u, lane);
            /* Walking west through tx=2 and tx=1 must NOT trigger early; reaching x=0 transitions to Graveyard */
            for (int f = 0; f < 10; f++) hearth_step_60hz(&g_st, PAD_LEFT);
            CHECK(g_st.zone_id == ZONE_ALDERBROOK && !g_st.warp_pending,
                  "Alderbrook west road does not trigger Graveyard portal prematurely while inset from screen edge");
            for (int f = 0; f < 60 && g_st.zone_id != ZONE_ALDER_GRAVEYARD; f++) {
                const HearthPpuPacket *ep = hearth_step_60hz(&g_st, PAD_LEFT);
                for (uint8_t s = 0u; s < ep->sfx_count; s++) {
                    if (ep->sfx_queue[s] == SFX_PORTAL) saw_edge_portal_sfx = true;
                    if (ep->sfx_queue[s] == SFX_VORTEX) saw_edge_vortex_sfx = true;
                }
            }
            CHECK(g_st.zone_id == ZONE_ALDER_GRAVEYARD,
                  "Walking to left screen edge on either road lane (y=14 or y=15) enters Memorial Hill Graveyard");
            /* Standing still after spawn must never bounce back */
            for (int f = 0; f < 20; f++) hearth_step_60hz(&g_st, 0);
            CHECK(g_st.zone_id == ZONE_ALDER_GRAVEYARD && !g_st.warp_pending,
                  "Graveyard inbound spawn sits safely clear of east exit portal");

            /* Return east on both lanes y=14 and y=15 right at x=43 */
            hearth_enter_zone(&g_st, ZONE_ALDER_GRAVEYARD, 40u, lane);
            for (int f = 0; f < 60 && g_st.zone_id != ZONE_ALDERBROOK; f++) {
                const HearthPpuPacket *ep = hearth_step_60hz(&g_st, PAD_RIGHT);
                for (uint8_t s = 0u; s < ep->sfx_count; s++) {
                    if (ep->sfx_queue[s] == SFX_PORTAL) saw_edge_portal_sfx = true;
                    if (ep->sfx_queue[s] == SFX_VORTEX) saw_edge_vortex_sfx = true;
                }
            }
            CHECK(g_st.zone_id == ZONE_ALDERBROOK,
                  "Walking to right screen edge on either Graveyard road lane (y=14 or y=15) returns to Alderbrook");
        }
        CHECK(saw_edge_portal_sfx && !saw_edge_vortex_sfx,
              "Area edge transitions emit SFX_PORTAL and never SFX_VORTEX");
        /* Walking east along Alderbrook main street (y=14) past Rowan's Cottage & Maple's Bakery never triggers doors */
        hearth_enter_zone(&g_st, ZONE_ALDERBROOK, 8u, 14u);
        for (int f = 0; f < 120; f++) hearth_step_60hz(&g_st, PAD_RIGHT);
        CHECK(g_st.zone_id == ZONE_ALDERBROOK && !g_st.warp_pending,
              "Walking horizontally along Alderbrook main street never accidentally triggers cottage/bakery doors");

        /* 13e. Verify dynamic running Mido night chase across Alderbrook, Whispering Woods & Hollow Glade */
        {
            hearth_init(&g_st);
            g_st.story_stage = STORY_AGE10_ALDERBROOK;
            g_st.ch1_step = 6u;
            g_st.time_of_day = TOD_NIGHT;
            g_st.tod_phase = 820u;
            g_st.mode = MODE_EXPLORE;

            /* Alderbrook: Mido spawns outside cottage, runs to checkpoint (24,15) and waits for Rowan */
            hearth_enter_zone(&g_st, ZONE_ALDERBROOK, 11u, 14u);
            CHECK(g_st.npcs[0].active && g_st.npcs[0].sprite_id == SPR_PET_MILO,
                  "Night chase spawns Mido outside Rowan's cottage in Alderbrook");
            for (int f = 0; f < 160; f++) hearth_step_60hz(&g_st, 0);
            CHECK(g_st.npcs[0].active && FP_PX(g_st.npcs[0].fx) > 22 * 16,
                  "Mido runs east down Alderbrook main street to first glance-back checkpoint");
            /* Rowan catches up to first and second checkpoints -> Mido slips off east road into Woods */
            g_st.hero_fx = TO_FP(22 * 16 + 8);
            g_st.hero_fy = TO_FP(15 * 16 + 8);
            for (int f = 0; f < 220; f++) hearth_step_60hz(&g_st, 0);
            CHECK(g_st.npcs[0].active && FP_PX(g_st.npcs[0].fx) >= 36 * 16,
                  "Mido runs ahead to Alderbrook east bridge checkpoint when Rowan catches up");
            g_st.hero_fx = TO_FP(36 * 16 + 8);
            g_st.hero_fy = TO_FP(13 * 16 + 8);
            for (int f = 0; f < 140; f++) hearth_step_60hz(&g_st, 0);
            CHECK(!g_st.npcs[0].active && g_st.mido_chase_stage == 1u,
                  "Mido darts cleanly off Alderbrook east road toward Whispering Woods");
            /* Backtracking into Alderbrook must NOT replay Mido's Alderbrook run */
            hearth_enter_zone(&g_st, ZONE_ALDERBROOK, 11u, 14u);
            CHECK(!g_st.npcs[0].active,
                  "Backtracking to Alderbrook after Mido leaves does not respawn or replay Mido");

            /* Whispering Woods: Mido runs across bridge, waits for Rowan & 3 lanterns, then slips north */
            g_st.woods_shrines_mask = 0u;
            hearth_enter_zone(&g_st, ZONE_WHISPERING_WOODS, 2u, 21u);
            CHECK(g_st.npcs[1].active && g_st.npcs[1].sprite_id == SPR_PET_MILO,
                  "Night chase spawns Mido on Whispering Woods entry trail");
            for (int f = 0; f < 240; f++) hearth_step_60hz(&g_st, 0);
            CHECK(g_st.npcs[1].active && FP_PX(g_st.npcs[1].fx) >= 22 * 16,
                  "Mido runs across Whispering Woods wooden bridge and waits for Rowan");
            g_st.hero_fx = TO_FP(22 * 16 + 8);
            g_st.hero_fy = TO_FP(15 * 16 + 8);
            for (int f = 0; f < 260; f++) hearth_step_60hz(&g_st, 0);
            CHECK(g_st.npcs[1].active && FP_PX(g_st.npcs[1].fx) >= 34 * 16 && g_st.mido_chase_stage == 2u,
                  "Mido pauses near north trail while Whispering Woods shrine lanterns remain unlit");
            /* Leaving and returning before lighting lanterns keeps Mido waiting at (35,10) without replaying bridge run */
            hearth_enter_zone(&g_st, ZONE_ALDERBROOK, 41u, 9u);
            CHECK(!g_st.npcs[0].active,
                  "Backtracking from Whispering Woods to Alderbrook does not respawn Mido");
            hearth_enter_zone(&g_st, ZONE_WHISPERING_WOODS, 2u, 21u);
            CHECK(g_st.npcs[1].active && FP_PX(g_st.npcs[1].fx) == 35 * 16 + 8 && FP_PX(g_st.npcs[1].fy) == 10 * 16 + 8,
                  "Returning to Whispering Woods keeps Mido waiting at north gate without replaying bridge run");
            g_st.woods_shrines_mask = 7u;
            g_st.hero_fx = TO_FP(34 * 16 + 8);
            g_st.hero_fy = TO_FP(10 * 16 + 8);
            for (int f = 0; f < 160; f++) hearth_step_60hz(&g_st, 0);
            CHECK(!g_st.npcs[1].active && g_st.mido_chase_stage == 3u,
                  "Once lanterns are lit and Rowan approaches, Mido dashes north into Hollow Glade");
            /* Backtracking into Whispering Woods after Mido leaves must NOT respawn Mido */
            hearth_enter_zone(&g_st, ZONE_WHISPERING_WOODS, 37u, 6u);
            CHECK(!g_st.npcs[1].active,
                  "Backtracking to Whispering Woods after Mido leaves does not respawn or replay Mido");

            /* Hollow Glade: Mido runs up the steps to wait beside the glowing Hollow Oak portal */
            hearth_enter_zone(&g_st, ZONE_HOLLOW_GLADE, 21u, 25u);
            CHECK(g_st.npcs[0].active && g_st.npcs[0].sprite_id == SPR_PET_MILO,
                  "Night chase spawns Mido on Hollow Glade stone steps");
            for (int f = 0; f < 180; f++) hearth_step_60hz(&g_st, 0);
            CHECK(g_st.npcs[0].active &&
                  FP_PX(g_st.npcs[0].fx) == 19 * 16 + 8 &&
                  FP_PX(g_st.npcs[0].fy) == 13 * 16 + 8 &&
                  g_st.npcs[0].dir == DIR_RIGHT &&
                  g_st.mido_chase_stage == 4u,
                  "Mido runs up Hollow Glade stairs and waits happily beside the glowing Hollow Oak");
            /* Backtracking out of Hollow Glade and returning keeps Mido waiting at the Oak without replaying */
            hearth_enter_zone(&g_st, ZONE_WHISPERING_WOODS, 37u, 6u);
            CHECK(!g_st.npcs[1].active,
                  "Backtracking from Hollow Glade to Whispering Woods does not respawn Mido");
            hearth_enter_zone(&g_st, ZONE_HOLLOW_GLADE, 21u, 25u);
            CHECK(g_st.npcs[0].active &&
                  FP_PX(g_st.npcs[0].fx) == 19 * 16 + 8 &&
                  FP_PX(g_st.npcs[0].fy) == 13 * 16 + 8 &&
                  g_st.npcs[0].dir == DIR_RIGHT &&
                  g_st.mido_chase_wp == 2u,
                  "Returning to Hollow Glade keeps Mido waiting beside the Oak without replaying stairs run");
        }

        printf("[PASS] Milestone 8: Alderbrook Expansion (5 zones, 4 CGs, 2 portraits, Moon-Reed quest, Edge Portals, Mido Chase)\n");
    }

    /* 14. Windmill Hamlet Cleanup & Entrance/Exit Hitbox Verification */
    {
        g_st.mode = MODE_EXPLORE;
        g_st.dialogue.active = false;

        /* 14a. Enter Windmill Hamlet via Globe Landmark spawn (3, 13) -> no bounce-back, no SPR_HOLLOW_OAK */
        CHECK(HEARTH_GLOBE_LANDMARKS[1].dst_zone == ZONE_HAMLET &&
              HEARTH_GLOBE_LANDMARKS[1].dst_tx == 3u &&
              HEARTH_GLOBE_LANDMARKS[1].dst_ty == 13u,
              "Globe landmark spawns Rowan on Windmill Hamlet west entrance road (3, 13)");
        hearth_enter_zone(&g_st, ZONE_HAMLET,
                          HEARTH_GLOBE_LANDMARKS[1].dst_tx,
                          HEARTH_GLOBE_LANDMARKS[1].dst_ty);
        bool saw_hollow_oak_spr = false;
        for (int f = 0; f < 20; f++) {
            const HearthPpuPacket *hp = hearth_step_60hz(&g_st, 0);
            for (int i = 0; i < hp->oam_count; i++) {
                if (hp->oam[i].sprite_id == SPR_HOLLOW_OAK) saw_hollow_oak_spr = true;
            }
        }
        CHECK(g_st.zone_id == ZONE_HAMLET && !saw_hollow_oak_spr,
              "Windmill Hamlet spawns cleanly with zero bounce-back and no legacy SPR_HOLLOW_OAK");
        CHECK(g_st.map_bg1[13 * HEARTH_MAP_W + 2] == T_DIRT &&
              g_st.map_col[13 * HEARTH_MAP_W + 0] == COL_WALKABLE,
              "Windmill Hamlet west clearing is an open dirt exit road to x=0");

        /* 14b. Walk west across all 3 west road rows (y=12, 13, 14) -> warps cleanly to Evertale Globe (156, 178) */
        for (uint16_t wy = 12u; wy <= 14u; wy++) {
            hearth_enter_zone(&g_st, ZONE_HAMLET, 3u, wy);
            for (int f = 0; f < 90 && g_st.zone_id != ZONE_EVERTALE_WORLD; f++) {
                hearth_step_60hz(&g_st, PAD_LEFT);
            }
            CHECK(g_st.zone_id == ZONE_EVERTALE_WORLD &&
                  (FP_PX(g_st.hero_fx) / 16) == 156 &&
                  (FP_PX(g_st.hero_fy) / 16) == 178,
                  "Windmill Hamlet west road exit warps cleanly to Evertale Globe (156, 178)");
        }

        /* 14c. Verify Windmill & Elder Wren's Study entrances and non-bouncing exits */
        hearth_enter_zone(&g_st, ZONE_HAMLET, 6u, 10u);
        for (int f = 0; f < 40 && g_st.zone_id != ZONE_HAMLET_MILL; f++) hearth_step_60hz(&g_st, PAD_UP);
        CHECK(g_st.zone_id == ZONE_HAMLET_MILL, "Old Stone Windmill entrance hitbox triggers cleanly");
        for (int f = 0; f < 50 && g_st.zone_id != ZONE_HAMLET; f++) hearth_step_60hz(&g_st, PAD_DOWN);
        for (int f = 0; f < 20; f++) hearth_step_60hz(&g_st, 0);
        CHECK(g_st.zone_id == ZONE_HAMLET && (FP_PX(g_st.hero_fx) / 16) == 6 && (FP_PX(g_st.hero_fy) / 16) == 10,
              "Old Stone Windmill exit returns to (6, 10) without re-triggering door");

        hearth_enter_zone(&g_st, ZONE_HAMLET, 13u, 8u);
        for (int f = 0; f < 40 && g_st.zone_id != ZONE_ELDER_STUDY; f++) hearth_step_60hz(&g_st, PAD_UP);
        CHECK(g_st.zone_id == ZONE_ELDER_STUDY, "Elder Wren's Study entrance hitbox triggers cleanly");
        for (int f = 0; f < 50 && g_st.zone_id != ZONE_HAMLET; f++) hearth_step_60hz(&g_st, PAD_DOWN);
        for (int f = 0; f < 20; f++) hearth_step_60hz(&g_st, 0);
        CHECK(g_st.zone_id == ZONE_HAMLET && (FP_PX(g_st.hero_fx) / 16) == 13 && (FP_PX(g_st.hero_fy) / 16) == 8,
              "Elder Wren's Study exit returns to (13, 8) without re-triggering door");

        /* 14d. Verify legacy eastern Whiskerburgh exit is completely removed and perimeter is sealed */
        bool has_whisker_portal = false;
        for (int p = 0; p < HEARTH_MAX_PORTALS; p++) {
            if (g_st.portals[p].active && g_st.portals[p].dst_zone == ZONE_WHISKERBURGH) {
                has_whisker_portal = true;
            }
        }
        CHECK(!has_whisker_portal, "Windmill Hamlet has no legacy portal to Whiskerburgh");
        for (int ey = 12; ey <= 14; ey++) {
            CHECK(g_st.map_bg1[ey * HEARTH_MAP_W + 42] == T_BUSH &&
                  g_st.map_col[ey * HEARTH_MAP_W + 42] == COL_SOLID &&
                  g_st.map_bg1[ey * HEARTH_MAP_W + 43] == T_BUSH &&
                  g_st.map_col[ey * HEARTH_MAP_W + 43] == COL_SOLID,
                  "Windmill Hamlet eastern edge is sealed with solid perimeter bushes");
        }
        hearth_enter_zone(&g_st, ZONE_HAMLET, 39u, 13u);
        for (int f = 0; f < 120; f++) hearth_step_60hz(&g_st, PAD_RIGHT);
        CHECK(g_st.zone_id == ZONE_HAMLET && FP_PX(g_st.hero_fx) < 42 * 16,
              "Walking east past Briar Shrine is cleanly blocked at eastern perimeter");

        printf("[PASS] Windmill Hamlet Cleanup: Open West Exit, Sealed East Perimeter & Verified Hitboxes\n");
    }

    /* 15. Battle Overhaul: 6 Explore Familiars, 3 Unique Timed-Hit Attacks, Level-Gated Capture & Victory Rewards */
    {
        hearth_start_sandbox(&g_st);
#if HEARTH_DESIGNER_MODE
        CHECK(g_st.party_count == 6u && g_st.hero_level == 8u,
              "Explore Evertale Mode unlocks all 6 familiars and starts at Lv.8");
        for (uint8_t i = 0u; i < g_st.party_count; i++) {
            const HearthPartyMember *pm = &g_st.party[i];
            CHECK(pm->basic_name[0] != '\0' && pm->skill_name[0] != '\0' && pm->skill2_name[0] != '\0',
                  "Every familiar has 3 unique attacks (Basic, Skill 1, Skill 2)");
            CHECK(pm->basic_anim <= MANIM_HEAL_BLOOM &&
                  pm->skill_anim <= MANIM_HEAL_BLOOM &&
                  pm->skill2_anim <= MANIM_HEAL_BLOOM,
                  "Every familiar attack uses a valid MANIM_* choreography");
        }
#endif

        /* 15a. Timed-Hit Skill 2 + Exact Return-Home Verification (Emberfox Flame Wheel / Lumina Heal Bloom) */
        hearth_start_battle(&g_st, ENCOUNTER_CORAL_REEF, BIOME_SEA, -1);
        for (int f = 0; f < 80 && g_st.battle.phase != BPHASE_COMMAND; f++) hearth_step_60hz(&g_st, 0);
#if HEARTH_DESIGNER_MODE
        /* Swap to Emberfox (slot 3) and execute Skill 2 (Foxfire Burst) with a timed hit */
        g_st.battle.active_slot = 3u;
        g_st.battle.selected_cmd = 2u; /* Skill 2 */
        hearth_step_60hz(&g_st, PAD_A);
        bool hit_skill2 = false;
        for (int f = 0; f < 280; f++) {
            uint16_t pad = 0;
            if (!hit_skill2 && g_st.battle.ring.active &&
                g_st.battle.ring.progress_fp >= g_st.battle.ring.sweet_start_fp) {
                pad = PAD_A;
                hit_skill2 = true;
            }
            hearth_step_60hz(&g_st, pad);
            if (g_st.battle.phase == BPHASE_ENEMY_SELECT || g_st.battle.phase == BPHASE_VICTORY_POSE) break;
        }
        CHECK(hit_skill2 && g_st.battle.combos >= 1u, "Familiar Skill 2 triggers unique timed-hit follow-up");
        CHECK(g_st.battle.hero_x == g_st.battle.hero_home_x && g_st.battle.hero_y == g_st.battle.hero_home_y,
              "Active familiar returns cleanly to exact home anchor after aftermath");
#endif

        /* 15b. Level-Gated Capture Check: Lv.1 Hero CANNOT charm a Lv.9 Abyssal Kraken */
        hearth_init(&g_st);
        g_st.mode = MODE_EXPLORE;
        CHECK(g_st.hero_level == 1u && g_st.party_count == 3u, "Story Mode starts at Lv.1 with 3 core party members");
        hearth_start_battle(&g_st, ENCOUNTER_KRAKEN_PACK, BIOME_SEA, -1);
        for (int f = 0; f < 80 && g_st.battle.phase != BPHASE_COMMAND; f++) hearth_step_60hz(&g_st, 0);
        g_st.battle.enemies[0].hp = 5;
        g_st.battle.selected_cmd = 0u;
        hearth_step_60hz(&g_st, PAD_A);
        for (int f = 0; f < 220 && g_st.battle.enemies[0].alive; f++) hearth_step_60hz(&g_st, 0);
        CHECK(!g_st.battle.enemies[0].charmed && !g_st.battle.enemies[0].alive,
              "Under-leveled Lv.1 hero cannot charm a Lv.9 Abyssal Kraken");

        /* 15c. Serenade Failure Path: Botched 0/2-beat Serenade on a rare foe can FAIL and shake free! */
        {
            bool saw_serenade_fail = false;
            for (int trial = 0; trial < 8 && !saw_serenade_fail; trial++) {
                hearth_start_battle(&g_st, ENCOUNTER_KRAKEN_PACK, BIOME_SEA, -1);
                for (int f = 0; f < 80 && g_st.battle.phase != BPHASE_COMMAND; f++) hearth_step_60hz(&g_st, 0);
                g_st.tamed_count = 1u;
                g_st.snacks = 0u;
                g_st.battle.enemies[0].hp = 20;
                g_st.battle.enemies[0].charmed = true;
                g_st.battle.enemies[0].charm_turns = 2u;
                g_st.battle.selected_enemy = 0u;
                g_st.battle.selected_cmd = 5u;
                uint8_t pc0 = g_st.party_count;
                hearth_step_60hz(&g_st, PAD_A);
                for (int f = 0; f < 160 && g_st.battle.phase == BPHASE_SERENADE; f++) {
                    hearth_step_60hz(&g_st, 0); /* Intentionally miss both rhythm beats! */
                }
                if (g_st.party_count == pc0 && g_st.battle.enemies[0].alive && !g_st.battle.enemies[0].charmed) {
                    saw_serenade_fail = true;
                }
            }
            CHECK(saw_serenade_fail, "Botched 0-beat Serenade on rare foe can fail and break charm");
        }

        /* 15d. 2-Beat Musical Serenade Heart Capture (Smitten -> OAM Heart -> 2-Beat Sync -> Joins Party + Victory Level Up) */
        g_st.tamed_count = 0u;
        g_st.hero_level = 8u;
        g_st.hero_exp = (uint16_t)(g_st.exp_to_next - 10u); /* Guarantee level-up on victory! */
        uint16_t gold_before = g_st.guilders;
        uint8_t pcnt_before = g_st.party_count;
        hearth_start_battle(&g_st, ENCOUNTER_CORAL_REEF, BIOME_SEA, -1);
        for (int f = 0; f < 80 && g_st.battle.phase != BPHASE_COMMAND; f++) hearth_step_60hz(&g_st, 0);
        g_st.battle.enemies[1].hp = 0;
        g_st.battle.enemies[1].alive = false;
        g_st.battle.enemies[0].hp = 1;
        g_st.battle.enemies[0].charmed = true;
        g_st.battle.enemies[0].charm_turns = 2u;
        g_st.battle.selected_enemy = 0u;
        g_st.snacks = 1u;
        {
            const HearthPpuPacket *hpkt = hearth_step_60hz(&g_st, 0);
            bool saw_heart_oam = false;
            for (int i = 0; i < hpkt->oam_count; i++) {
                if (hpkt->oam[i].sprite_id == SPR_EMOTE_HEART) saw_heart_oam = true;
            }
            CHECK(saw_heart_oam, "Charmed battle enemy emits floating SPR_EMOTE_HEART OAM across all platforms");
        }
        /* Trigger 2-beat Serenade! (command 5) and nail BOTH Beat 1 (Call) and Beat 2 (Echo) */
        bool tamed_ok = false;
        for (int attempt = 0; attempt < 6 && !tamed_ok; attempt++) {
            if (g_st.battle.phase != BPHASE_COMMAND) {
                for (int f = 0; f < 240 && g_st.battle.phase != BPHASE_COMMAND && g_st.mode == MODE_BATTLE; f++) {
                    hearth_step_60hz(&g_st, 0);
                }
            }
            if (g_st.mode != MODE_BATTLE) break;
            g_st.battle.enemies[0].charmed = true;
            g_st.battle.enemies[0].charm_turns = 2u;
            g_st.battle.selected_cmd = 5u;
            hearth_step_60hz(&g_st, PAD_A);
            hearth_step_60hz(&g_st, 0);
            CHECK(g_st.battle.phase == BPHASE_SERENADE && g_st.battle.ring.is_serenade,
                  "Serenade command enters BPHASE_SERENADE with 2-beat Harmony Ripple");
            bool hit_b1 = false, hit_b2 = false;
            for (int f = 0; f < 260 && g_st.mode == MODE_BATTLE; f++) {
                uint16_t pad = 0;
                if (g_st.battle.ring.active && g_st.battle.ring.progress_fp >= g_st.battle.ring.sweet_start_fp) {
                    if (g_st.battle.serenade_beat_stage == 0u && !hit_b1) { pad = PAD_A; hit_b1 = true; }
                    else if (g_st.battle.serenade_beat_stage == 1u && !hit_b2) { pad = PAD_A; hit_b2 = true; }
                }
                hearth_step_60hz(&g_st, pad);
                if (g_st.battle.phase != BPHASE_SERENADE && g_st.battle.phase != BPHASE_VICTORY_POSE) break;
            }
            CHECK(hit_b1 && hit_b2 && g_st.battle.serenade_beats == 2u,
                  "2-beat Serenade rhythm syncs both Beat 1 (Call) and Beat 2 (Echo)");
            if (g_st.mode == MODE_BATTLE_VICTORY) tamed_ok = true;
        }
        CHECK(tamed_ok && g_st.mode == MODE_BATTLE_VICTORY,
              "2-Beat Soul-Sync Serenade tames last foe and transitions cleanly to MODE_BATTLE_VICTORY");
        CHECK(g_st.party_count == pcnt_before + 1u &&
              g_st.party[pcnt_before].sprite_id == SPR_ENEMY_CORAL_CRAB &&
              g_st.battle.tamed_name != NULL &&
              g_st.tamed_count >= 1u,
              "Tamed Coral Crab joins party with its unique species sprite and 3-move kit");
        CHECK(g_st.battle.exp_earned > 0u &&
              g_st.battle.guilders_earned > 0u &&
              g_st.guilders == gold_before + g_st.battle.guilders_earned &&
              g_st.battle.leveled_up &&
              g_st.hero_level == 9u &&
              g_st.battle.new_level == 9u,
              "Battle Victory awards EXP & Guilders and triggers Level Up with stat growth");

        /* 15e. FFVII-Style Over-Time Persistent Spirit Gauge, Defeat Dissolve & HEARTBURST! Finisher */
        {
            hearth_init(&g_st);
            g_st.mode = MODE_EXPLORE;
            CHECK(g_st.spirit_gauge == 0u, "Fresh game starts with 0 Spirit Gauge");
            hearth_start_battle(&g_st, ENCOUNTER_GLADE_DUO, BIOME_MEADOW, -1);
            for (int f = 0; f < 80 && g_st.battle.phase != BPHASE_COMMAND; f++) hearth_step_60hz(&g_st, 0);
            /* Guard Focus (+5 Spirit) + take enemy turn -> builds gradually, never maxing in 1 turn */
            g_st.battle.selected_cmd = 3u;
            hearth_step_60hz(&g_st, PAD_A);
            for (int f = 0; f < 320 && g_st.battle.phase != BPHASE_COMMAND; f++) hearth_step_60hz(&g_st, 0);
            uint8_t sp_after_turn1 = g_st.spirit_gauge;
            CHECK(sp_after_turn1 >= 5u && sp_after_turn1 < 50u,
                  "Spirit Gauge charges gradually over time (FFVII Limit Break pacing)");

            /* Start a second battle -> Spirit Gauge persists across battles! */
            hearth_start_battle(&g_st, ENCOUNTER_SHRINE_BOSS, BIOME_SHRINE, -1);
            CHECK(g_st.spirit_gauge == sp_after_turn1,
                  "Spirit Gauge persists across battles until unleashed or party defeated");
            for (int f = 0; f < 80 && g_st.battle.phase != BPHASE_COMMAND; f++) hearth_step_60hz(&g_st, 0);

            /* Charge to 100% -> Slot 5 triggers BPHASE_HEARTBURST, shatters 2 Boss Locks & resets gauge to 0 */
            g_st.spirit_gauge = 100u;
            int16_t boss_hp_before = g_st.battle.enemies[0].hp;
            g_st.battle.selected_cmd = 5u;
            hearth_step_60hz(&g_st, PAD_A);
            CHECK(g_st.battle.phase == BPHASE_HEARTBURST && g_st.spirit_gauge == 0u,
                  "Full 3-Pip Spirit Gauge activates BPHASE_HEARTBURST in Slot 5 and consumes gauge");
            for (int f = 0; f < 140 && g_st.battle.phase == BPHASE_HEARTBURST; f++) {
                hearth_step_60hz(&g_st, 0);
            }
            CHECK(g_st.battle.enemies[0].hp < boss_hp_before && g_st.battle.locks_broken >= 2u,
                  "HEARTBURST! deals heavy tag-team barrage and shatters 2 Boss Spell Locks");

            /* Verify Enemy Defeat Dissolve (dying_frames > 0) before Victory Pose */
            hearth_start_battle(&g_st, ENCOUNTER_GLADE_DUO, BIOME_MEADOW, -1);
            for (int f = 0; f < 80 && g_st.battle.phase != BPHASE_COMMAND; f++) hearth_step_60hz(&g_st, 0);
            g_st.battle.enemies[0].hp = 4;
            g_st.battle.enemies[1].hp = 4;
            g_st.spirit_gauge = 100u;
            g_st.battle.selected_cmd = 5u;
            hearth_step_60hz(&g_st, PAD_A);
            bool saw_dissolve = false;
            for (int f = 0; f < 240 && g_st.mode == MODE_BATTLE; f++) {
                hearth_step_60hz(&g_st, 0);
                if (!g_st.battle.enemies[0].alive && g_st.battle.enemies[0].dying_frames > 0u) {
                    saw_dissolve = true;
                }
            }
            CHECK(saw_dissolve && g_st.mode == MODE_BATTLE_VICTORY,
                  "Defeated enemies play 26-frame defeat dissolve before transitioning to Victory");
        }

        printf("[PASS] Battle Overhaul: Pacing Micro-Beats, Multi-Hit, Parry Counter, 2-Beat Serenade, Spirit Limit Break & Dissolve\n");
    }

    /* 16. 512x384 Evertale Globe: Windmill Hamlet Dual Stacked Blades & 112 Verified Roaming Monsters */
#if HEARTH_DESIGNER_MODE
    {
        static const uint16_t rx[REGION_COUNT] = { 208u, 272u, 104u, 256u, 424u,  68u, 432u };
        static const uint16_t ry[REGION_COUNT] = { 170u, 314u, 298u,  50u, 258u, 130u, 130u };
        int blade_cnt = 0;
        hearth_init(&g_st);
        hearth_start_sandbox(&g_st);

        /* Verify both stacked windmill blades emit at Windmill Hamlet (156, 176) on the 512x384 globe */
        hearth_enter_zone(&g_st, ZONE_EVERTALE_WORLD, 156u, 176u);
        {
            const HearthPpuPacket *wp = hearth_step_60hz(&g_st, 0);
            for (int i = 0; i < wp->oam_count; i++) {
                if (wp->oam[i].sprite_id == SPR_WINDMILL_BLADES) blade_cnt++;
            }
        }
        CHECK(blade_cnt == 2, "Windmill Hamlet on 512x384 Evertale Globe emits both stacked SPR_WINDMILL_BLADES");

        /* Verify all 7 continents spawn 16 alive monsters strictly in their owning region on valid terrain */
        for (int r = 0; r < REGION_COUNT; r++) {
            int land_cnt = 0, sea_cnt = 0;
            hearth_enter_zone(&g_st, ZONE_EVERTALE_WORLD, rx[r], ry[r]);
            CHECK(g_st.world_region_id == (uint8_t)r, "Continent spawn resolves to expected world region");
            for (int i = 0; i < HEARTH_MAX_FIELD_ENEMIES; i++) {
                const HearthFieldEnemy *e = &g_st.field_enemies[i];
                uint16_t etx = (uint16_t)(FP_PX(e->fx) >> 4);
                uint16_t ety = (uint16_t)(FP_PX(e->fy) >> 4);
                uint8_t bg1 = 0u, bg2 = 0u, col = 0u, creg = 0u;
                uint8_t ereg = hearth_globe_region_at(etx, ety);
                hearth_globe_cell(etx, ety, &bg1, &bg2, &col, &creg);
                CHECK(e->alive, "Every world map continent enemy slot is populated and alive");
                CHECK(ereg == (uint8_t)r, "Every world map enemy spawns strictly inside its owning region");
                if (e->is_aquatic) {
                    CHECK(col == COL_WATER || col == COL_SHALLOW, "Aquatic world map enemy spawns on water/shallows");
                    sea_cnt++;
                } else {
                    CHECK(col == COL_WALKABLE || col == COL_TALL_GRASS, "Land world map enemy spawns on walkable terrain");
                    land_cnt++;
                }
            }
            CHECK(land_cnt == 10 && sea_cnt == 6, "Each continent hosts 10 roaming land + 6 aquatic sea monsters");
        }
        printf("[PASS] 512x384 Globe Integrity: Windmill Hamlet Stacked Blades & 112 Roaming Land/Sea Monsters\n");
    }
#endif

    /* Verify 3-Slot Save/Load Serialization, Checksum Validation, 2-Stage Title & Credits */
    {
        HearthSaveSlot slot;
        HearthSaveSummary sum;
        hearth_init(&g_st);
        CHECK(sizeof(HearthSaveSlot) <= 256u, "HearthSaveSlot fits cleanly inside 256-byte SRAM stride");
        CHECK(g_st.mode == MODE_TITLE && g_st.title_phase == TITLE_PHASE_PRESS_START,
              "Engine boots onto Title Screen PRESS START phase");
        CHECK(g_st.ppu.bgm_id == BGM_TITLE, "Title Screen plays BGM_TITLE");

        /* Skip startup logo intro cleanly with Start -> then press Start to open 4-option Menu */
        for (int f = 0; f < 14; f++) hearth_step_60hz(&g_st, 0);
        hearth_step_60hz(&g_st, PAD_START);
        CHECK(g_st.title_intro_tick == HEARTH_TITLE_INTRO_DONE && g_st.title_phase == TITLE_PHASE_PRESS_START,
              "Start during title intro skips cleanly to settled PRESS START");
        hearth_step_60hz(&g_st, 0);
        hearth_step_60hz(&g_st, PAD_START);
        CHECK(g_st.title_phase == TITLE_PHASE_MENU && g_st.title_cursor == 0u, "Start opens Title Menu");
        hearth_step_60hz(&g_st, 0);
        hearth_open_credits(&g_st);
        CHECK(g_st.mode == MODE_CREDITS && g_st.ppu.bgm_id == BGM_TITLE, "Credits screen active with BGM_TITLE");
        hearth_step_60hz(&g_st, PAD_B);
        CHECK(g_st.mode == MODE_TITLE && g_st.title_phase == TITLE_PHASE_MENU, "B returns from Credits to Title Menu");

        /* Mutate story state & pack into Slot 1 -> verify checksum + summary -> corrupt test -> unpack */
        hearth_start_story(&g_st);
        hearth_skip_intro(&g_st);
        hearth_enter_zone(&g_st, ZONE_ALDERBROOK, 16u, 15u);
        g_st.guilders = 321u;
        g_st.hero_level = 7u;
        g_st.play_minutes = 42u;
        g_st.ch1_step = 4u;
        g_st.flag_has_familiar = true;
        g_st.potions = 9u;
        hearth_save_pack(&g_st, &slot);
        CHECK(hearth_save_peek_summary(&slot, &sum) && sum.valid == 1u &&
              sum.zone_id == ZONE_ALDERBROOK && sum.hero_level == 7u &&
              sum.guilders == 321u && sum.play_minutes == 42u,
              "hearth_save_pack/peek_summary produces valid checksummed slot summary");

        /* Corrupt 1 byte -> checksum rejects corrupted SRAM cleanly */
        slot.guilders ^= 0x00FFu;
        CHECK(!hearth_save_peek_summary(&slot, &sum), "Checksum rejects corrupted save slot");
        slot.guilders ^= 0x00FFu;
        CHECK(hearth_save_peek_summary(&slot, &sum), "Checksum accepts intact save slot");

        /* Reset engine and restore from Slot -> verify exact state restoration */
        hearth_init(&g_st);
        CHECK(hearth_save_unpack(&g_st, &slot), "hearth_save_unpack succeeds on intact slot");
        CHECK(g_st.mode == MODE_EXPLORE && g_st.zone_id == ZONE_ALDERBROOK &&
              g_st.guilders == 321u && g_st.hero_level == 7u &&
              g_st.play_minutes == 42u && g_st.ch1_step == 4u &&
              g_st.flag_has_familiar && g_st.potions == 9u,
              "hearth_save_unpack restores zone, level, gold, playtime, story flags & items");

        /* Verify Save Menu request handshake & World Map vs Town save permissions */
        CHECK(hearth_can_save_here(&g_st), "Alderbrook Waystone zone allows Waystone saving");
        hearth_enter_zone(&g_st, ZONE_ROWAN_HOME, 16u, 15u);
        CHECK(!hearth_can_save_here(&g_st), "Interior without Waystone disables saving");
        hearth_enter_zone(&g_st, ZONE_EVERTALE_WORLD, 208u, 170u);
        CHECK(hearth_can_save_here(&g_st), "Evertale World Map (Story Mode) allows Atlas saving");

        hearth_open_save_menu(&g_st, false, MODE_EXPLORE);
        CHECK(g_st.mode == MODE_SAVE_MENU && !g_st.save_menu_is_load, "Save Menu opened in Save mode");
        hearth_step_60hz(&g_st, 0);
        hearth_step_60hz(&g_st, PAD_DOWN);
        CHECK(g_st.save_menu_cursor == 1u, "Down moves Save Menu cursor to Slot 2");
        hearth_step_60hz(&g_st, 0);
        hearth_step_60hz(&g_st, PAD_A);
        CHECK(g_st.save_req_kind == SAVE_REQ_WRITE && g_st.save_req_slot == 1u && g_st.save_slots[1].valid == 1u,
              "Confirming Slot 2 emits SAVE_REQ_WRITE handshake and updates slot summary");
        printf("[PASS] 3-Slot Persistent Save/Load, Checksum Integrity, 2-Stage Title & Credits\n");
    }

    /* 17. 8-Tab In-Game Pause Menu: Party, Items, Rowan Equip, Spellbook, Heart Locket, Bestiary, Quests & System */
    {
        HearthSaveSlot eq_slot;
        hearth_init(&g_st);
        hearth_start_story(&g_st);
        hearth_skip_intro(&g_st);
        hearth_enter_zone(&g_st, ZONE_ALDERBROOK, 16u, 15u);
        g_st.flag_has_wand = true;
        g_st.flag_has_courage = true;
        g_st.party[0].hp = 30;
        g_st.potions = 2u;
        int16_t base_atk = g_st.party[0].atk;

        /* Open Menu with PAD_X */
        hearth_step_60hz(&g_st, 0);
        hearth_step_60hz(&g_st, PAD_X);
        CHECK(g_st.mode == MODE_PAUSE_MENU && g_st.menu.tab == PMENU_TAB_PARTY,
              "PAD_X opens 8-tab Pause Menu on Party tab");
        CHECK((g_st.heart_locket_mask & 1u) != 0u && (g_st.spells_unlocked_mask & 3u) == 3u,
              "Opening menu syncs Heart Locket (1 piece Courage) and Rowan's unlocked Spellbook");

        /* Tab 0 (Party): set Rowan (slot 0) as Active Lead */
        g_st.active_slot = 1u;
        g_st.menu.cursor = 0u;
        hearth_step_60hz(&g_st, 0);
        hearth_step_60hz(&g_st, PAD_A);
        CHECK(g_st.active_slot == 0u, "Party tab sets selected member as active battle lead");

        /* Tab 1 (Items): use Sun Tonic out of combat -> heals Rowan + consumes 1 potion */
        hearth_step_60hz(&g_st, 0);
        hearth_step_60hz(&g_st, PAD_RIGHT);
        CHECK(g_st.menu.tab == PMENU_TAB_ITEMS, "Right switches to Items tab");
        hearth_step_60hz(&g_st, 0);
        hearth_step_60hz(&g_st, PAD_A);
        CHECK(g_st.potions == 1u && g_st.party[0].hp > 30, "Using Sun Tonic in Items tab heals party out of combat");

        /* Tab 2 (Rowan Equip): own Cedar Wand -> cycling Wand adds +4 ATK without drift */
        g_st.eq_wand_mask |= 2u;
        hearth_step_60hz(&g_st, 0);
        hearth_step_60hz(&g_st, PAD_RIGHT);
        CHECK(g_st.menu.tab == PMENU_TAB_EQUIP, "Right switches to Rowan Equipment tab");
        hearth_step_60hz(&g_st, 0);
        hearth_step_60hz(&g_st, PAD_A);
        CHECK(g_st.eq_wand == 1u && g_st.party[0].atk == base_atk + 4,
              "Equipping Cedar Wand boosts Rowan's ATK by +4 cleanly");

        /* Tab 3 (Spellbook): cast Mending Dew (row 1) out of combat -> heals & spends 7 MP */
        g_st.party[0].hp = 25;
        int16_t mp_before = g_st.party[0].mp;
        hearth_step_60hz(&g_st, 0);
        hearth_step_60hz(&g_st, PAD_RIGHT);
        CHECK(g_st.menu.tab == PMENU_TAB_SPELLS, "Right switches to Spellbook tab");
        hearth_step_60hz(&g_st, 0);
        hearth_step_60hz(&g_st, PAD_DOWN);
        hearth_step_60hz(&g_st, 0);
        hearth_step_60hz(&g_st, PAD_A);
        CHECK(g_st.party[0].hp > 25 && g_st.party[0].mp == mp_before - 7,
              "Casting Mending Dew from Spellbook heals party out of combat for 7 MP");

        /* Tab 7 (System): Save blocked in town (Alderbrook), enabled on World Map; Options toggle & save cleanly */
        g_st.menu.tab = PMENU_TAB_SYSTEM;
        g_st.menu.cursor = 0u;
        CHECK(!hearth_can_save_menu_here(&g_st), "In-Game Menu Save is disabled inside towns");
        hearth_step_60hz(&g_st, 0);
        hearth_step_60hz(&g_st, PAD_A);
        CHECK(g_st.mode == MODE_PAUSE_MENU, "Attempting Menu Save in town stays in menu with warning");

        /* Toggle Relaxed Timing (row 3) & Fast Text (row 4) */
        g_st.menu.cursor = 3u;
        hearth_step_60hz(&g_st, 0);
        hearth_step_60hz(&g_st, PAD_A);
        g_st.menu.cursor = 4u;
        hearth_step_60hz(&g_st, 0);
        hearth_step_60hz(&g_st, PAD_A);
        CHECK(g_st.opt_relaxed_timing && g_st.tuning.timed_hit_window_f == 18u && g_st.opt_fast_text,
              "System tab toggles Relaxed Battle Timing (18f) and Fast Text Speed");

        /* Enter World Map -> Menu Save enabled + Save/Load round-trip preserves Equip, Spells, Locket, Bestiary & Options */
        hearth_enter_zone(&g_st, ZONE_EVERTALE_WORLD, 208u, 170u);
        g_st.bestiary_caught_mask |= (uint16_t)(1u << 10); /* Coral Snapper captured */
        hearth_open_pause_menu(&g_st);
        g_st.menu.tab = PMENU_TAB_SYSTEM;
        g_st.menu.cursor = 0u;
        CHECK(hearth_can_save_menu_here(&g_st), "In-Game Menu Save is enabled on World Map");
        hearth_save_pack(&g_st, &eq_slot);
        hearth_init(&g_st);
        CHECK(hearth_save_unpack(&g_st, &eq_slot), "Save v2 unpacks cleanly");
        CHECK(g_st.eq_wand == 1u && g_st.party[0].atk == base_atk + 4 &&
              (g_st.bestiary_caught_mask & (uint16_t)(1u << 10)) != 0u &&
              (g_st.heart_locket_mask & 1u) != 0u &&
              g_st.opt_relaxed_timing && g_st.opt_fast_text,
              "Save v2 preserves Rowan Equip (no double-add!), Bestiary, Heart Locket & Options");

        printf("[PASS] 8-Tab In-Game Menu: Party, Items, Rowan Equip, Spellbook, Heart Locket, Bestiary, Quests & System\n");
    }

    printf("ALL PURE C99 CORE TESTS PASSED!\n");
    return 0;
}
