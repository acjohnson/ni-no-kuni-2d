#!/usr/bin/env python3
"""
Project Hearth — Dual-Target Cinema CG Baker (Pier Solar Multi-Palette Edition)
Generates:
  1. engine/platform/cinema_cg_sdl2.h : 340x156 high-color RGB565 painted plates & portraits for SDL2 PC
  2. engine/platform/cinema_cg_rom.h  : 256x120 (32x15) multi-palette 4bpp Genesis plates (3 palettes = 45 colors)
                                        with H/V-flip tile deduplication + SNES extern declarations
  3. engine/platform/cinema_cg_snes.asm: 256x120 (32x15) multi-palette 4bpp SNES plates (4 palettes = 60 colors)
                                        packed into SUPERFREE LoROM banks with H/V-flip tile deduplication

Uses ImageMagick `convert` only at bake time; generated C/ASM outputs have zero runtime dependencies.
"""

import heapq
import math
import os
import struct
import subprocess
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
IMG_DIR = os.path.join(ROOT, "src", "assets", "images")
OUT_SDL2 = os.path.join(ROOT, "engine", "platform", "cinema_cg_sdl2.h")
OUT_ROM = os.path.join(ROOT, "engine", "platform", "cinema_cg_rom.h")
OUT_SNES_ASM = os.path.join(ROOT, "engine", "platform", "cinema_cg_snes.asm")

# High-color painted storybook plates preserved for Native PC (SDL2) & Web
SDL_PLATES = [
    ("ALDERBROOK_DUSK",      "cinema_ed_alderbrook.jpg"),
    ("HOLLOW_OAK_CHASE",     "cinema_ed_oak_chase_1796166094322.jpg"),
    ("EVERTALE_PANORAMA",    "cinema_ed_evertale_1796166096428.jpg"),
    ("SHADOW_GRANDMA",       "cinema_ed_shadow_a_1796166100862.jpg"),
    ("BEDROOM_COMFORT",      "cinema_ed_bedroom_1796166105795.jpg"),
    ("PIP_WINDOW",           "cinema_ed_pip_window_1796166107614.jpg"),
    ("ATTIC_KEEPSAKE",       "cg_attic_keepsake_1795315522510.jpg"),
    ("PIP_DREAM_RETURN",     "cg_pip_dream_return_gnome_1795450641504.jpg"),
    ("HOLLOW_OAK_AWAKENS",   "cg_hollow_oak_awakens_gnome_1795450642131.jpg"),
    ("EVERTALE_WORLD_VISTA", "cg_evertale_world_vista_1795319776319.jpg"),
    ("ALDER_GRAND_STATION",  "cg_alder_grand_station_1795877301364.jpg"),
    ("ALDER_GRAVEYARD",      "cg_alder_graveyard_1795877304785.jpg"),
    ("SILVERFALL_WOODS",     "cg_silverfall_woods_1795877303799.jpg"),
    ("WITCH_SWAMP_HUT",      "cg_witch_swamp_hut_1795877305901.jpg"),
    ("PORTAL_REACH",         "cinema_ed_oak_a.jpg"),
    ("PORTAL_STEP",          "cinema_ed_hand_a.jpg"),
    ("PORTAL_REACH_B",       "cinema_ed_oak_b.jpg"),
    ("PORTAL_STEP_B",        "cinema_ed_hand_b.jpg"),
    ("SHADOW_GRANDMA_B",     "cinema_ed_shadow_b_1796166103768.jpg"),
    ("PROLOGUE_TOWN",        "cinema_ed_town_life_1796175498792.jpg"),
    ("PROLOGUE_BAKERY",      "cinema_ed_bakery_1796175499719.jpg"),
    ("PROLOGUE_STREAM",      "cinema_ed_stream_1796175503150.jpg"),
    ("PROLOGUE_STATION",     "cinema_ed_grand_terminal_1796177194168.jpg"),
    ("TITLE_KEY_ART",        "title_key_art.jpg"),
]

# Dedicated Pier Solar-style crisp 16-bit pixel-art plates for SNES (60-color) & Genesis (45-color)
ROM_PLATES = [
    ("ALDERBROOK_DUSK",      "cinema_ed_alderbrook.jpg"),
    ("HOLLOW_OAK_CHASE",     "cinema_ed_oak_chase_1796166094322.jpg"),
    ("EVERTALE_PANORAMA",    "cinema_ed_evertale_1796166096428.jpg"),
    ("SHADOW_GRANDMA",       "cinema_ed_shadow_a_1796166100862.jpg"),
    ("BEDROOM_COMFORT",      "cinema_ed_bedroom_1796166105795.jpg"),
    ("PIP_WINDOW",           "cinema_ed_pip_window_1796166107614.jpg"),
    ("ATTIC_KEEPSAKE",       "pixel_cg_attic_1795404216431.jpg"),
    ("PIP_DREAM_RETURN",     "pixel_cg_pip_dream_sill_1795526954906.jpg"),
    ("HOLLOW_OAK_AWAKENS",   "pixel_cg_oak_wake_v2_1795404236718.jpg"),
    ("EVERTALE_WORLD_VISTA", "pixel_cg_world_vista_1795404215399.jpg"),
    ("ALDER_GRAND_STATION",  "cg_alder_grand_station_1795877301364.jpg"),
    ("ALDER_GRAVEYARD",      "cg_alder_graveyard_1795877304785.jpg"),
    ("SILVERFALL_WOODS",     "cg_silverfall_woods_1795877303799.jpg"),
    ("WITCH_SWAMP_HUT",      "cg_witch_swamp_hut_1795877305901.jpg"),
    ("PORTAL_REACH",         "cinema_ed_oak_a.jpg"),
    ("PORTAL_STEP",          "cinema_ed_hand_a.jpg"),
    ("PORTAL_REACH_B",       "cinema_ed_oak_b.jpg"),
    ("PORTAL_STEP_B",        "cinema_ed_hand_b.jpg"),
    ("SHADOW_GRANDMA_B",     "cinema_ed_shadow_b_1796166103768.jpg"),
    ("PROLOGUE_TOWN",        "cinema_ed_town_life_1796175498792.jpg"),
    ("PROLOGUE_BAKERY",      "cinema_ed_bakery_1796175499719.jpg"),
    ("PROLOGUE_STREAM",      "cinema_ed_stream_1796175503150.jpg"),
    ("PROLOGUE_STATION",     "cinema_ed_grand_terminal_1796177194168.jpg"),
    ("TITLE_KEY_ART",        "title_key_art.jpg"),
]

PORTRAITS = [
    ("ROWAN",        "portrait_rowan_1795315522922.jpg"),
    ("GRANDMA_MARA", "portrait_grandma_mara_1795315523861.jpg"),
    ("PIP",          "portrait_pip_gnome_1795404214797.jpg"),
    ("BARNABY",      "portrait_barnaby_1795315522478.jpg"),
    ("MAPLE",        "portrait_maple_1795315522927.jpg"),
    ("JASPER",       "portrait_jasper_1795315522636.jpg"),
    ("MIDO",         "portrait_mido_1795319777822.jpg"),
    ("TESSA",        "portrait_tessa_1795319779391.jpg"),
    ("CORIN",        "portrait_corin_1795319780579.jpg"),
    ("SENTINEL",     "portrait_sentinel_1795319781052.jpg"),
    ("ELDER_WREN",   "portrait_villager_elder_1794938563121.jpg"),
    ("MORWEN",       "portrait_morwen_1795877306773.jpg"),
    ("STERLING",     "portrait_sterling_1795877308311.jpg"),
    ("BRAMBLEKIT",   "portrait_fam_bramblekit.jpg"),
    ("LUMINA",       "portrait_fam_lumina.jpg"),
    ("EMBERFOX",     "portrait_fam_emberfox.jpg"),
    ("COGLING",      "portrait_fam_cogling.jpg"),
    ("FROSTPIN",     "portrait_fam_frostpin.jpg"),
    ("GLOOMCAP",     "portrait_fam_gloomcap.jpg"),
    ("THORNLING",    "portrait_fam_thornling.jpg"),
    ("DUSK_MOTH",    "portrait_fam_dusk_moth.jpg"),
    ("GUTTER_RAT",   "portrait_fam_gutter_rat.jpg"),
    ("MIRE_SLIME",   "portrait_fam_mire_slime.jpg"),
    ("BOAR_HALBERD", "portrait_fam_boar_halberd.jpg"),
    ("DUNE_SCORPION","portrait_fam_dune_scorpion.jpg"),
    ("CANOPY_MAW",   "portrait_fam_canopy_maw.jpg"),
    ("CORAL_SNAPPER","portrait_fam_coral_snapper.jpg"),
    ("FROST_YETI",   "portrait_fam_frost_yeti.jpg"),
    ("MAGMA_GOLEM",  "portrait_fam_magma_golem.jpg"),
    ("AETHER_DRONE", "portrait_fam_aether_drone.jpg"),
    ("TIDAL_SERPENT","portrait_fam_tidal_serpent.jpg"),
    ("ABYSSAL_KRAKEN","portrait_fam_abyssal_kraken.jpg"),
]

SDL_W, SDL_H = 340, 156
TITLE_SDL_W, TITLE_SDL_H = 340, 224
PORT_W, PORT_H = 40, 40
ROM_W, ROM_H = 256, 120   # SNES cinema: 32 x 15 tiles of 8x8 = 480 map entries
ROM_TW, ROM_TH = ROM_W // 8, ROM_H // 8
GEN_W, GEN_H = 320, 160   # Genesis cinema: full-bleed 40 x 20 tiles of 8x8 = 800 map entries (above WINDOW box!)
GEN_TW, GEN_TH = GEN_W // 8, GEN_H // 8
TITLE_SNES_W, TITLE_SNES_H = 256, 224  # SNES Title: full-screen 32 x 28 = 896 map entries (unsquished 4:3!)
TITLE_SNES_TW, TITLE_SNES_TH = TITLE_SNES_W // 8, TITLE_SNES_H // 8
TITLE_GEN_W, TITLE_GEN_H = 320, 224    # Genesis Title: full-screen 40 x 28 = 1120 map entries (dynamic un-crop!)
TITLE_GEN_TW, TITLE_GEN_TH = TITLE_GEN_W // 8, TITLE_GEN_H // 8
ROM_PORT_W, ROM_PORT_H = 32, 32  # 4 x 4 tiles of 8x8 = 16 tiles per character portrait!
MAX_SNES_TILES = 480      # Zero lossy tile merging for cinema plates! Fits cleanly in SNES BG1 (512 slots)
MAX_SNES_TITLE_TILES = 896  # 100% LOSSLESS full-screen 256x224 SNES Title Art (BG1 at 0x3000..0x67FF = 896 tiles!)
MAX_GEN_TILES = 880       # Fits in Genesis VRAM_BG_BASE(536) + VRAM_CG_BASE(360) = 896 slots
MAX_GEN_TITLE_TILES = 1120  # 100% LOSSLESS full-screen 320x224 Genesis Title Art (4 non-font VRAM banks = 1189 slots!)
SNES_CG_TILE_BASE = 0     # Loaded at VRAM_BG1_GFX + 0 (0x3000 for Title, 0x4000 for Cinema)

# Exact HEARTH_PALETTES_RGB[1] (Hero/Warm palette — permanently in GEN PAL1)
ROM_PORTRAIT_PAL1 = [
    (0x00, 0x00, 0x00), (0x1F, 0x17, 0x1A), (0xF5, 0xD2, 0xB2), (0xD4, 0x9C, 0x76),
    (0x6B, 0x3E, 0x26), (0x9C, 0x61, 0x3B), (0x2F, 0x6E, 0x49), (0x4F, 0xA1, 0x67),
    (0xB8, 0x43, 0x33), (0xE8, 0x6A, 0x4A), (0xE8, 0xB4, 0x3C), (0xFF, 0xF1, 0xA8),
    (0x3B, 0x59, 0x98), (0x67, 0xB7, 0xE8), (0xDD, 0xF5, 0xFF), (0x4A, 0x36, 0x2C),
]

# Exact HEARTH_PALETTES_RGB[2] (Villagers & UI palette — permanently in GEN PAL2)
ROM_PORTRAIT_PAL2 = [
    (0x00, 0x00, 0x00), (0x1D, 0x1B, 0x22), (0xF3, 0xD1, 0xB0), (0xCE, 0x98, 0x74),
    (0xE6, 0xE2, 0xD8), (0xA5, 0xA2, 0x9E), (0xC4, 0x85, 0x2D), (0xE8, 0xB8, 0x52),
    (0x38, 0x58, 0x88), (0x5C, 0x84, 0xB8), (0xC4, 0x5A, 0x6E), (0x68, 0x43, 0x2E),
    (0xA8, 0x72, 0x48), (0x52, 0x38, 0x6E), (0x9E, 0x76, 0xCC), (0xF4, 0xE7, 0xC8),
]

# Genesis CRAM slots assigned to multi-palette cinema plates (PAL2 reserved for crisp WINDOW text)
GEN_PAL_SLOTS = (0, 1, 3)

# Gentle 2x2 ordered Bayer offsets (smooth 16-bit shading without harsh checkerboard patterns)
BAYER_2X2_SNES = (
    (-3,  1),
    ( 2, -2),
)
BAYER_2X2_GEN = (
    (-5,  2),
    ( 4, -3),
)


def read_rgb(path, w, h, crisp_16bit=False):
    cmd = ["convert", path]
    if crisp_16bit:
        # Mild contrast & saturation boost tailored for 16-bit CRT/RGB333/RGB555 vibrancy
        cmd += ["-filter", "Lanczos", "-resize", f"{w}x{h}^", "-gravity", "center", "-extent", f"{w}x{h}",
                "-modulate", "102,112,100", "-unsharp", "0x0.7+0.6+0.02"]
    else:
        cmd += ["-resize", f"{w}x{h}^", "-gravity", "center", "-extent", f"{w}x{h}"]
    cmd += ["-depth", "8", "rgb:-"]
    raw = subprocess.check_output(cmd)
    assert len(raw) == w * h * 3, f"Expected {w*h*3} bytes, got {len(raw)}"
    return raw


def rgb888_to_rgb565(r, g, b):
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)


def rgb888_to_bgr555(r, g, b):
    return ((b >> 3) << 10) | ((g >> 3) << 5) | (r >> 3)


def rgb888_to_bgr333(r, g, b):
    return (((b >> 5) & 7) << 9) | (((g >> 5) & 7) << 5) | (((r >> 5) & 7) << 1)


def snap_rgb(r, g, b, bits):
    """Snap 8-bit RGB to target hardware channel depth (5 for SNES, 3 for Genesis)."""
    if bits == 5:
        r5 = r >> 3; g5 = g >> 3; b5 = b >> 3
        return ((r5 << 3) | (r5 >> 2), (g5 << 3) | (g5 >> 2), (b5 << 3) | (b5 >> 2))
    r3 = r >> 5; g3 = g >> 5; b3 = b >> 5
    return (r3 * 36, g3 * 36, b3 * 36)


def color_dist2(c1, c2):
    dr = c1[0] - c2[0]
    dg = c1[1] - c2[1]
    db = c1[2] - c2[2]
    # Perceptual RGB weighting (human eye is most sensitive to green, then red, then blue)
    return dr * dr * 3 + dg * dg * 6 + db * db * 2


def portrait_color_dist2(c1, c2):
    """
    Hue- & skin-tone-preserving perceptual color distance for 32x32 dialogue portraits.
    Strongly penalizes false hue shifts (e.g., neutral dark shadows snapping to purple/lavender)
    while preserving natural warm skin, hair, and clothing ramps.
    """
    r1, g1, b1 = c1
    r2, g2, b2 = c2
    rmean = (r1 + r2) >> 1
    dr = r1 - r2
    dg = g1 - g2
    db = b1 - b2
    base = (((512 + rmean) * dr * dr) >> 8) + 4 * dg * dg + (((767 - rmean) * db * db) >> 8)
    # Chroma-difference terms (r-g, b-g, r-b) prevent warm/neutral pixels snapping to purple!
    d_rg = (r1 - g1) - (r2 - g2)
    d_bg = (b1 - g1) - (b2 - g2)
    d_rb = (r1 - b1) - (r2 - b2)
    chroma = (d_rg * d_rg + d_bg * d_bg + d_rb * d_rb) * 2
    return base + chroma


def median_cut_palette(color_counts, max_colors, bits):
    """Build up to max_colors opaque palette entries (indices 1..15) via weighted median cut."""
    if not color_counts:
        return [(11, 13, 20)] * (max_colors + 1)

    items = list(color_counts.items())  # [((r,g,b), count), ...]
    boxes = [items]

    while len(boxes) < max_colors:
        # Pick box with largest weighted color spread that has >1 unique color
        best_i = -1
        best_score = -1
        best_ch = 0
        for idx, box in enumerate(boxes):
            if len(box) <= 1:
                continue
            rmin = gmin = bmin = 255
            rmax = gmax = bmax = 0
            tot = 0
            for (r, g, b), cnt in box:
                if r < rmin: rmin = r
                if r > rmax: rmax = r
                if g < gmin: gmin = g
                if g > gmax: gmax = g
                if b < bmin: bmin = b
                if b > bmax: bmax = b
                tot += cnt
            dr = (rmax - rmin) * 3
            dg = (gmax - gmin) * 6
            db = (bmax - bmin) * 2
            span = max(dr, dg, db)
            score = span * (tot ** 0.5)
            if score > best_score:
                best_score = score
                best_i = idx
                best_ch = 1 if dg >= dr and dg >= db else (0 if dr >= db else 2)
        if best_i < 0 or best_score <= 0:
            break
        box = boxes.pop(best_i)
        box.sort(key=lambda it: it[0][best_ch])
        half = sum(cnt for _, cnt in box) / 2.0
        acc = 0
        split = 1
        for k, (_, cnt) in enumerate(box):
            acc += cnt
            if acc >= half and k + 1 < len(box):
                split = k + 1
                break
        boxes.append(box[:split])
        boxes.append(box[split:])

    pal = [(11, 13, 20)]  # Index 0 reserved for matte backdrop
    used = set()
    for box in boxes:
        rs = gs = bs = tot = 0
        for (r, g, b), cnt in box:
            rs += r * cnt; gs += g * cnt; bs += b * cnt; tot += cnt
        if tot == 0:
            c = (11, 13, 20)
        else:
            c = snap_rgb(int(round(rs / tot)), int(round(gs / tot)), int(round(bs / tot)), bits)
        if c not in used:
            used.add(c)
            pal.append(c)
    # Fill any spare slots with highest-count uncovered colors
    if len(pal) < max_colors + 1:
        for rgb, _cnt in sorted(items, key=lambda it: -it[1]):
            if rgb not in used:
                used.add(rgb)
                pal.append(rgb)
                if len(pal) == max_colors + 1:
                    break
    while len(pal) < max_colors + 1:
        pal.append((11, 13, 20))
    return pal[:max_colors + 1]


def extract_rgb_tiles(raw, w, h):
    """Split w x h RGB buffer into (w/8)*(h/8) tiles, each a list of 64 (r,g,b) tuples."""
    tw, th = w // 8, h // 8
    tiles = []
    for ty in range(th):
        for tx in range(tw):
            t = []
            for py in range(8):
                base = ((ty * 8 + py) * w + tx * 8) * 3
                for px in range(8):
                    o = base + px * 3
                    t.append((raw[o], raw[o + 1], raw[o + 2]))
            tiles.append(t)
    return tiles


def tile_feature(tile):
    """Compact 6D color signature per tile for deterministic k-means++ palette clustering."""
    rs = gs = bs = 0
    best_sat = -1
    sr = sg = sb = 0
    for r, g, b in tile:
        rs += r; gs += g; bs += b
        sat = max(r, g, b) - min(r, g, b)
        if sat > best_sat:
            best_sat = sat; sr = r; sg = g; sb = b
    return (rs >> 6, gs >> 6, bs >> 6, sr, sg, sb)


def feat_dist2(a, b):
    return (
        (a[0] - b[0]) ** 2 * 3 + (a[1] - b[1]) ** 2 * 6 + (a[2] - b[2]) ** 2 * 2 +
        (a[3] - b[3]) ** 2 * 2 + (a[4] - b[4]) ** 2 * 3 + (a[5] - b[5]) ** 2
    )


def flip_tile_h(t):
    out = bytearray(64)
    for y in range(8):
        ro = y * 8
        for x in range(8):
            out[ro + (7 - x)] = t[ro + x]
    return bytes(out)


def flip_tile_v(t):
    out = bytearray(64)
    for y in range(8):
        ro_src = y * 8
        ro_dst = (7 - y) * 8
        out[ro_dst:ro_dst + 8] = t[ro_src:ro_src + 8]
    return bytes(out)


def tile_mse(t1, t2, pal):
    err = 0
    for i in range(64):
        c1 = pal[t1[i]]
        c2 = pal[t2[i]]
        err += color_dist2(c1, c2)
    return err


def quantize_plate_multipal(raw, w, h, num_pals, bits, max_tiles, tile_weights=None, black_backdrop=False, hue_aware=False):
    """
    Pier Solar-style multi-palette quantizer:
      1. K-means++ clusters tiles into `num_pals` color groups.
      2. Weighted median cut generates a hardware-snapped 15-color palette per group.
      3. Iterative refinement passes assign each tile to its lowest-MSE palette and rebuild palettes.
      4. Clean ordered-Bayer quantization encodes each tile with zero muddy Floyd-Steinberg grain.
      5. Lossless H/V-flip-aware deduplication (+ importance-weighted perceptual merge ONLY if > max_tiles).
    """
    dist_fn = portrait_color_dist2 if hue_aware else color_dist2
    rgb_tiles = extract_rgb_tiles(raw, w, h)
    snapped_tiles = [
        [snap_rgb(r, g, b, bits) for (r, g, b) in t]
        for t in rgb_tiles
    ]
    feats = [tile_feature(t) for t in rgb_tiles]

    # Deterministic farthest-point k-means++ initialization
    centers = [feats[0]]
    while len(centers) < num_pals:
        best_idx = 0
        best_d = -1
        for i, f in enumerate(feats):
            d = min(feat_dist2(f, c) for c in centers)
            if d > best_d:
                best_d = d
                best_idx = i
        centers.append(feats[best_idx])

    assign = [0] * len(rgb_tiles)
    for _ in range(10):
        for i, f in enumerate(feats):
            best_c = 0
            best_d = feat_dist2(f, centers[0])
            for c_idx in range(1, num_pals):
                d = feat_dist2(f, centers[c_idx])
                if d < best_d:
                    best_d = d
                    best_c = c_idx
            assign[i] = best_c
        for c_idx in range(num_pals):
            members = [feats[i] for i, a in enumerate(assign) if a == c_idx]
            if members:
                n = len(members)
                centers[c_idx] = tuple(sum(m[k] for m in members) // n for k in range(6))

    # Iterative palette optimization (8..10 passes: build 15-color palettes -> reassign tiles by perceptual MSE)
    pals = None
    for _pass in range(10 if hue_aware else 8):
        pals = []
        for p in range(num_pals):
            counts = {}
            for ti, a in enumerate(assign):
                if a != p:
                    continue
                for rgb in snapped_tiles[ti]:
                    counts[rgb] = counts.get(rgb, 0) + 1
            pal = median_cut_palette(counts, 15, bits)
            # 2 passes of weighted k-means refinement on the 15 opaque colors to minimize perceptual MSE
            if len(counts) > 15:
                centers_rgb = list(pal[1:16])
                for _km in range(3 if hue_aware else 2):
                    sums = [[0, 0, 0, 0] for _ in range(15)]
                    for rgb, cnt in counts.items():
                        bi = 0
                        bd = dist_fn(rgb, centers_rgb[0])
                        for ci in range(1, 15):
                            d = dist_fn(rgb, centers_rgb[ci])
                            if d < bd:
                                bd = d
                                bi = ci
                        s = sums[bi]
                        s[0] += rgb[0] * cnt
                        s[1] += rgb[1] * cnt
                        s[2] += rgb[2] * cnt
                        s[3] += cnt
                    for ci in range(15):
                        s = sums[ci]
                        if s[3] > 0:
                            centers_rgb[ci] = snap_rgb(
                                int(round(s[0] / s[3])),
                                int(round(s[1] / s[3])),
                                int(round(s[2] / s[3])),
                                bits,
                            )
                pal = [(0, 0, 0) if black_backdrop else (11, 13, 20)] + centers_rgb
            elif black_backdrop:
                pal[0] = (0, 0, 0)
            pals.append(pal)

        # Build fast lookup cache per palette: snapped_rgb -> (pal_idx, dist2)
        caches = []
        for p in range(num_pals):
            pal = pals[p]
            cache = {}
            for ti in range(len(snapped_tiles)):
                for rgb in snapped_tiles[ti]:
                    if rgb not in cache:
                        bi = 1
                        bd = dist_fn(rgb, pal[1])
                        for pi in range(2, 16):
                            d = dist_fn(rgb, pal[pi])
                            if d < bd:
                                bd = d
                                bi = pi
                        cache[rgb] = (bi, bd)
            caches.append(cache)

        # Reassign each tile to the palette with minimum total perceptual pixel error
        changed = 0
        for ti, st in enumerate(snapped_tiles):
            best_p = 0
            best_err = 1 << 60
            for p in range(num_pals):
                cache = caches[p]
                e = 0
                for rgb in st:
                    e += cache[rgb][1]
                if e < best_err:
                    best_err = e
                    best_p = p
            if assign[ti] != best_p:
                assign[ti] = best_p
                changed += 1
        if changed == 0:
            break

    # Final tile encoding with gentle 2x2 ordered Bayer dithering (clean Pier Solar shading)
    bayer = BAYER_2X2_SNES if bits == 5 else BAYER_2X2_GEN
    encoded_tiles = []
    total_mse = 0
    for ti, t in enumerate(rgb_tiles):
        p = assign[ti]
        pal = pals[p]
        buf = bytearray(64)
        for py in range(8):
            brow = bayer[py & 1]
            ro = py * 8
            for px in range(8):
                r, g, b = t[ro + px]
                off = brow[px & 1]
                rr = max(0, min(255, r + off))
                gg = max(0, min(255, g + off))
                bb = max(0, min(255, b + off))
                target = (rr, gg, bb)
                bi = 1
                bd = dist_fn(target, pal[1])
                for pi in range(2, 16):
                    d = dist_fn(target, pal[pi])
                    if d < bd:
                        bd = d
                        bi = pi
                buf[ro + px] = bi
                total_mse += color_dist2((r, g, b), pal[bi])
        encoded_tiles.append(bytes(buf))

    # Exact + H/V-flip deduplication, followed by importance-weighted perceptual tile merging ONLY if > max_tiles
    unique_tiles = []
    unique_pals = []
    unique_weights = []
    tile_lookup = {}  # (bytes, pal_id) -> (tid, hflip, vflip)
    tilemap = []      # [(tid, pal_id, hflip, vflip), ...]

    for ti, raw_t in enumerate(encoded_tiles):
        p = assign[ti]
        wt = tile_weights[ti] if tile_weights is not None else 1.0
        hit = tile_lookup.get((raw_t, p))
        if hit is not None:
            tid, hf, vf = hit
            unique_weights[tid] += wt
            tilemap.append((tid, p, hf, vf))
        else:
            tid = len(unique_tiles)
            unique_tiles.append(raw_t)
            unique_pals.append(p)
            unique_weights.append(wt)
            th = flip_tile_h(raw_t)
            tv = flip_tile_v(raw_t)
            thv = flip_tile_v(th)
            tile_lookup[(raw_t, p)] = (tid, 0, 0)
            tile_lookup.setdefault((th, p), (tid, 1, 0))
            tile_lookup.setdefault((tv, p), (tid, 0, 1))
            tile_lookup.setdefault((thv, p), (tid, 1, 1))
            tilemap.append((tid, p, 0, 0))

    if len(unique_tiles) > max_tiles:
        # Perceptual importance-weighted tile merger (same palette, all 4 H/V flip orientations)
        # Merges smooth sky/grass/extension tiles first while preserving logo, Rowan, Pip, village & castle!
        n_orig = len(unique_tiles)
        # Precompute RGB pixels for each tile (64 tuples) and a fast 2x2 quadrant average descriptor
        rgb_cache = []
        quad_cache = []
        for tid in range(n_orig):
            pal = pals[unique_pals[tid]]
            t = unique_tiles[tid]
            pxs = [pal[c] for c in t]
            rgb_cache.append(pxs)
            q = []
            for qy in (0, 4):
                for qx in (0, 4):
                    sr = sg = sb = 0
                    for py in range(qy, qy + 4):
                        ro = py * 8 + qx
                        for px in range(4):
                            r, g, b = pxs[ro + px]
                            sr += r; sg += g; sb += b
                    q.extend((sr >> 4, sg >> 4, sb >> 4))
            quad_cache.append(tuple(q))

        def tile_pair_best_err(i, j):
            """Minimum RGB perceptual MSE between tile i and tile j across 4 flip orientations (hf, vf)."""
            pi = rgb_cache[i]
            pj = rgb_cache[j]
            best_e = 1 << 60
            best_f = (0, 0)
            for vf in (0, 1):
                for hf in (0, 1):
                    e = 0
                    for y in range(8):
                        sy = (7 - y) if vf else y
                        ro_i = y * 8
                        ro_j = sy * 8
                        for x in range(8):
                            sx = (7 - x) if hf else x
                            r1, g1, b1 = pi[ro_i + x]
                            r2, g2, b2 = pj[ro_j + sx]
                            dr = r1 - r2
                            dg = g1 - g2
                            db = b1 - b2
                            e += dr * dr * 3 + dg * dg * 6 + db * db * 2
                        if e >= best_e:
                            break
                    if e < best_e:
                        best_e = e
                        best_f = (hf, vf)
            return best_e, best_f[0], best_f[1]

        def quad_dist(qa, qb):
            # Minimum 2x2 quadrant distance across 4 flips for fast candidate pruning
            best = 1 << 60
            for perm in ((0, 1, 2, 3), (1, 0, 3, 2), (2, 3, 0, 1), (3, 2, 1, 0)):
                s = 0
                for k in range(4):
                    a0 = k * 3
                    b0 = perm[k] * 3
                    dr = qa[a0] - qb[b0]
                    dg = qa[a0 + 1] - qb[b0 + 1]
                    db = qa[a0 + 2] - qb[b0 + 2]
                    s += dr * dr * 3 + dg * dg * 6 + db * db * 2
                if s < best:
                    best = s
            return best

        # Group tile indices by palette
        by_pal = [[] for _ in range(num_pals)]
        for tid in range(n_orig):
            by_pal[unique_pals[tid]].append(tid)

        # Build min-heap of top candidate merge pairs per tile
        heap = []
        for p_list in by_pal:
            m = len(p_list)
            for a_idx in range(m):
                i = p_list[a_idx]
                qi = quad_cache[i]
                wi = unique_weights[i]
                # Find 18 nearest candidates by fast 2x2 quadrant distance
                cands = []
                for b_idx in range(a_idx + 1, m):
                    j = p_list[b_idx]
                    qd = quad_dist(qi, quad_cache[j])
                    cands.append((qd, j))
                cands.sort()
                for _qd, j in cands[:18]:
                    err, hf, vf = tile_pair_best_err(i, j)
                    # Weight by the smaller tile's importance so high-priority tiles stay untouched!
                    cost = err * min(wi, unique_weights[j])
                    heapq.heappush(heap, (cost, i, j, hf, vf))

        # Union-find / redirect mapping: alive[tid] = True until merged into a keeper
        alive = [True] * n_orig
        # parent[tid] = (target_tid, xor_hf, xor_vf)
        redirect = [(tid, 0, 0) for tid in range(n_orig)]
        alive_count = n_orig

        def resolve(tid):
            hf = vf = 0
            cur = tid
            while redirect[cur][0] != cur:
                nxt, dh, dv = redirect[cur]
                hf ^= dh
                vf ^= dv
                cur = nxt
            return cur, hf, vf

        while alive_count > max_tiles and heap:
            cost, i, j, hf, vf = heapq.heappop(heap)
            if not alive[i] or not alive[j]:
                continue
            # Keep the higher-importance tile (drop the lower-importance one into it)
            if unique_weights[i] >= unique_weights[j]:
                keep, drop = i, j
                # tile_pair_best_err(i, j) matched pi[x,y] ~= pj[flip(x,y)], so drop ~= flip(keep)
                dh, dv = hf, vf
            else:
                keep, drop = j, i
                dh, dv = hf, vf
            alive[drop] = False
            redirect[drop] = (keep, dh, dv)
            unique_weights[keep] += unique_weights[drop]
            alive_count -= 1

        # Compact surviving tiles and remap tilemap
        old_to_new = {}
        new_unique = []
        for tid in range(n_orig):
            if alive[tid]:
                old_to_new[tid] = len(new_unique)
                new_unique.append(unique_tiles[tid])
        new_tilemap = []
        for tid, p, hf, vf in tilemap:
            rtid, dh, dv = resolve(tid)
            new_tilemap.append((old_to_new[rtid], p, hf ^ dh, vf ^ dv))
        unique_tiles = new_unique
        tilemap = new_tilemap

    assert len(unique_tiles) <= max_tiles, f"Unexpected tile count {len(unique_tiles)} > {max_tiles}"
    avg_err = (total_mse / (w * h * 11.0)) ** 0.5
    return pals, unique_tiles, tilemap, avg_err


def pack_genesis_tile(tile_64):
    """8x8 4bpp packed nibbles -> 32 bytes (big-endian u32 rows for SGDK)."""
    out = bytearray(32)
    for y in range(8):
        for x in range(0, 8, 2):
            p0 = tile_64[y * 8 + x] & 0x0F
            p1 = tile_64[y * 8 + x + 1] & 0x0F
            out[y * 4 + (x >> 1)] = (p0 << 4) | p1
    return out


def pack_snes_tile(tile_64):
    """8x8 4bpp planar -> 32 bytes (planes 0/1 interleaved first 16B, planes 2/3 next 16B)."""
    out = bytearray(32)
    for y in range(8):
        bp0 = bp1 = bp2 = bp3 = 0
        for x in range(8):
            c = tile_64[y * 8 + x] & 0x0F
            bit = 7 - x
            if c & 1: bp0 |= (1 << bit)
            if c & 2: bp1 |= (1 << bit)
            if c & 4: bp2 |= (1 << bit)
            if c & 8: bp3 |= (1 << bit)
        out[y * 2 + 0] = bp0
        out[y * 2 + 1] = bp1
        out[16 + y * 2 + 0] = bp2
        out[16 + y * 2 + 1] = bp3
    return out


def build_sdl2_header():
    print(f"Baking {len(SDL_PLATES)} painted RGB565 plates ({SDL_W}x{SDL_H}) + {len(PORTRAITS)} portraits -> {OUT_SDL2}")
    with open(OUT_SDL2, "w") as f:
        f.write("/* Auto-generated by engine/tools/bake_cinema_cg.py — DO NOT EDIT */\n")
        f.write("#ifndef HEARTH_CINEMA_CG_SDL2_H\n#define HEARTH_CINEMA_CG_SDL2_H\n\n")
        f.write("#include <stdint.h>\n\n")
        f.write(f"#define CINEMA_SDL_PLATE_COUNT {len(SDL_PLATES)}\n")
        f.write(f"#define CINEMA_SDL_W {SDL_W}\n")
        f.write(f"#define CINEMA_SDL_H {SDL_H}\n\n")
        f.write(f"static const uint16_t CINEMA_SDL_PLATES[{len(SDL_PLATES)}][{SDL_W * SDL_H}] = {{\n")
        for idx, (name, fname) in enumerate(SDL_PLATES):
            raw = read_rgb(os.path.join(IMG_DIR, fname), SDL_W, SDL_H, crisp_16bit=False)
            f.write(f"    /* {idx}: {name} */\n    {{\n")
            vals = [rgb888_to_rgb565(raw[i], raw[i + 1], raw[i + 2]) for i in range(0, len(raw), 3)]
            for row in range(0, len(vals), 16):
                f.write("        " + ",".join(f"0x{v:04X}" for v in vals[row:row + 16]) + ",\n")
            f.write("    },\n")
        f.write("};\n\n")
        f.write(f"/* Aspect-accurate full-height {TITLE_SDL_W}x{TITLE_SDL_H} RGB565 Title Key Art (zero vertical stretch!) */\n")
        f.write(f"#define CINEMA_SDL_TITLE_W {TITLE_SDL_W}\n")
        f.write(f"#define CINEMA_SDL_TITLE_H {TITLE_SDL_H}\n")
        f.write(f"static const uint16_t CINEMA_SDL_TITLE_BG[{TITLE_SDL_W * TITLE_SDL_H}] = {{\n")
        title_raw = read_rgb(os.path.join(IMG_DIR, "title_key_art.jpg"), TITLE_SDL_W, TITLE_SDL_H, crisp_16bit=False)
        title_vals = [rgb888_to_rgb565(title_raw[i], title_raw[i + 1], title_raw[i + 2]) for i in range(0, len(title_raw), 3)]
        for row in range(0, len(title_vals), 16):
            f.write("    " + ",".join(f"0x{v:04X}" for v in title_vals[row:row + 16]) + ",\n")
        f.write("};\n\n")
        f.write(f"#define CINEMA_SDL_PORTRAIT_COUNT {len(PORTRAITS)}\n")
        f.write(f"#define CINEMA_SDL_PORT_W {PORT_W}\n")
        f.write(f"#define CINEMA_SDL_PORT_H {PORT_H}\n\n")
        f.write(f"static const uint16_t CINEMA_SDL_PORTRAITS[{len(PORTRAITS)}][{PORT_W * PORT_H}] = {{\n")
        for idx, (name, fname) in enumerate(PORTRAITS):
            raw = read_rgb(os.path.join(IMG_DIR, fname), PORT_W, PORT_H, crisp_16bit=False)
            f.write(f"    /* {idx}: {name} */\n    {{\n")
            vals = [rgb888_to_rgb565(raw[i], raw[i + 1], raw[i + 2]) for i in range(0, len(raw), 3)]
            for row in range(0, len(vals), 16):
                f.write("        " + ",".join(f"0x{v:04X}" for v in vals[row:row + 16]) + ",\n")
            f.write("    },\n")
        f.write("};\n\n#endif /* HEARTH_CINEMA_CG_SDL2_H */\n")


def compose_fullscreen_title_rgb(img_path, out_w, out_h=224):
    """
    Compose an unsquished full-screen 224px-tall Title Key Art canvas for SNES (256x224) & Genesis (320x224):
      - Both SNES (256x224 @ 8:7 PAR) and Genesis (320x224 @ 32:35 PAR) display at exact 4:3!
      - Framing title_key_art.jpg (1376x768 = 1.79:1) at out_w x 168 (centered y=28..195) preserves its exact
        natural proportions (~1.78:1 on 4:3 CRT — ZERO squish on SNES or Genesis!) while keeping 100% of
        Alderbrook village, Castle Aurelia, Rowan & Pip, and the gilded PROJECT HEARTH crest visible.
      - Top 28px (y=0..27) seamlessly extends the starry twilight sky, portal aura, and billowing cumulus clouds.
      - Bottom 28px (y=196..223) seamlessly extends the lush shadowed grassy hillside beneath Rowan & Pip so
        dynamically un-cropping the 32px letterbox curtains on Stage 0 -> Stage 1 reveals full painted art!
    """
    art_h = 168
    top_pad = (out_h - art_h) // 2  # 28
    bot_pad = out_h - art_h - top_pad  # 28

    art_raw = subprocess.check_output([
        "convert", img_path,
        "-filter", "Lanczos", "-resize", f"{out_w}x{art_h}!",
        "-modulate", "102,114,100", "-unsharp", "0x0.65+0.55+0.02",
        "-depth", "8", "rgb:-",
    ])
    # Convert to 2D float RGB grid for seamless painterly vertical extension
    art = []
    for y in range(art_h):
        row = []
        base = y * out_w * 3
        for x in range(out_w):
            o = base + x * 3
            row.append((float(art_raw[o]), float(art_raw[o + 1]), float(art_raw[o + 2])))
        art.append(row)

    def hblur(row, rad):
        if rad <= 0:
            return list(row)
        n = len(row)
        out = [None] * n
        for x in range(n):
            x0 = max(0, x - rad)
            x1 = min(n - 1, x + rad)
            cnt = float(x1 - x0 + 1)
            sr = sg = sb = 0.0
            for xi in range(x0, x1 + 1):
                r, g, b = row[xi]
                sr += r; sg += g; sb += b
            out[x] = (sr / cnt, sg / cnt, sb / cnt)
        return out

    # Prepare clean top-edge seed (average rows 0..3) and clean bottom-edge seed (rows art_h-5..art_h-1)
    top_seed = []
    for x in range(out_w):
        sr = sg = sb = 0.0
        for sy in range(4):
            r, g, b = art[sy][x]
            sr += r; sg += g; sb += b
        top_seed.append((sr * 0.25, sg * 0.25, sb * 0.25))

    # For bottom seed, bridge across Rowan's boots (nx in 0.31..0.41) with smooth neighboring grass/path + soft cast shadow
    bot_seed = []
    bx0 = int(round(out_w * 0.30))
    bx1 = int(round(out_w * 0.42))
    for x in range(out_w):
        sr = sg = sb = 0.0
        for sy in range(art_h - 4, art_h):
            r, g, b = art[sy][x]
            sr += r; sg += g; sb += b
        bot_seed.append((sr * 0.25, sg * 0.25, sb * 0.25))
    left_g = bot_seed[max(0, bx0 - 2)]
    right_g = bot_seed[min(out_w - 1, bx1 + 2)]
    for x in range(bx0, bx1 + 1):
        t = (x - bx0) / float(max(1, bx1 - bx0))
        # Blend original seam lightly with clean grass bridge so boot edge softly becomes a cast shadow
        br = left_g[0] * (1.0 - t) + right_g[0] * t
        bg = left_g[1] * (1.0 - t) + right_g[1] * t
        bb = left_g[2] * (1.0 - t) + right_g[2] * t
        or_, og_, ob_ = bot_seed[x]
        bot_seed[x] = (or_ * 0.30 + br * 0.62, og_ * 0.30 + bg * 0.62, ob_ * 0.30 + bb * 0.62)

    canvas = [[(0.0, 0.0, 0.0)] * out_w for _ in range(out_h)]
    # Copy core artwork into y = top_pad .. top_pad + art_h - 1
    for y in range(art_h):
        canvas[top_pad + y] = list(art[y])

    # Paint seamless Top 28px extension (y = top_pad - 1 down to 0)
    # Rapidly crossfade from seam colors into a clean painterly twilight-to-day split sky
    # so swirling portal smoke and right-side cumulus clouds taper naturally instead of streaking vertically!
    for d in range(1, top_pad + 1):
        y = top_pad - d
        t = d / float(top_pad)  # 0..1 going upward
        sm = t * t * (3.0 - 2.0 * t)  # smoothstep
        rad = int(2 + t * 18)
        bl = hblur(top_seed, rad)
        for x in range(out_w):
            nx = x / float(out_w)
            r, g, b = bl[x]
            # Target painterly sky color along the split-world horizon (Alderbrook twilight -> Mystic teal -> Evertale sky)
            if nx < 0.40:
                # Deep Alderbrook twilight indigo-violet sky
                u = nx / 0.40
                tr = 30.0 + 10.0 * u - 12.0 * t
                tg = 26.0 + 10.0 * u - 10.0 * t
                tb = 84.0 + 12.0 * u - 26.0 * t
            elif nx < 0.66:
                # Smooth twilight-indigo to mystic emerald-teal bridge above the Hollow Oak crest
                u = (nx - 0.40) / 0.26
                us = u * u * (3.0 - 2.0 * u)
                tr = (40.0 - 12.0 * t) * (1.0 - us) + (42.0 - 8.0 * t) * us
                tg = (36.0 - 10.0 * t) * (1.0 - us) + (116.0 - 14.0 * t) * us
                tb = (96.0 - 26.0 * t) * (1.0 - us) + (148.0 - 18.0 * t) * us
            else:
                # Vivid Evertale cerulean sky; cumulus peak at nx=0.88 domes off cleanly into blue sky
                u = (nx - 0.66) / 0.34
                us = u * u * (3.0 - 2.0 * u)
                sky_r = (42.0 - 8.0 * t) * (1.0 - us) + (68.0 - 18.0 * t) * us
                sky_g = (116.0 - 14.0 * t) * (1.0 - us) + (168.0 - 22.0 * t) * us
                sky_b = (148.0 - 18.0 * t) * (1.0 - us) + (236.0 - 14.0 * t) * us
                # Soft rounded cumulus cloud cap near nx=0.88..0.96 fading gently into blue sky by t=0.65
                cdx = (nx - 0.89) / 0.09
                cdy = t / 0.58
                cd2 = cdx * cdx + cdy * cdy
                if cd2 < 1.0:
                    cw = (1.0 - cd2) * (1.0 - cd2) * 0.85
                    tr = sky_r * (1.0 - cw) + 246.0 * cw
                    tg = sky_g * (1.0 - cw) + 242.0 * cw
                    tb = sky_b * (1.0 - cw) + 230.0 * cw
                else:
                    tr, tg, tb = sky_r, sky_g, sky_b
            # Blend rapidly away from raw seam edge (sm^0.75) to kill vertical chimneys while keeping seam 100% smooth
            mix = min(1.0, (sm ** 0.72) * 0.96 + 0.08 * t)
            r = r * (1.0 - mix) + tr * mix
            g = g * (1.0 - mix) + tg * mix
            b = b * (1.0 - mix) + tb * mix
            canvas[y][x] = (
                max(0.0, min(255.0, r)),
                max(0.0, min(255.0, g)),
                max(0.0, min(255.0, b)),
            )

    # Add 5 subtle twilight stars in the upper-left Alderbrook dusk sky (revealed when curtains open!)
    stars = [(0.06, 6), (0.14, 13), (0.21, 5), (0.27, 15), (0.10, 19)]
    for sx_n, sy in stars:
        sx = int(round(sx_n * out_w))
        if 1 <= sx < out_w - 1 and 1 <= sy < top_pad - 3:
            canvas[sy][sx] = (248.0, 240.0, 210.0)
            for ox, oy in ((-1, 0), (1, 0), (0, -1), (0, 1)):
                cr, cg, cb = canvas[sy + oy][sx + ox]
                canvas[sy + oy][sx + ox] = (min(255.0, cr + 34.0), min(255.0, cg + 34.0), min(255.0, cb + 40.0))

    # Paint seamless Bottom 28px extension (y = top_pad + art_h .. out_h - 1)
    for d in range(1, bot_pad + 1):
        y = top_pad + art_h - 1 + d
        t = d / float(bot_pad)  # 0..1 going downward
        sm = t * t * (3.0 - 2.0 * t)
        rad = int(2 + t * 16)
        bl = hblur(bot_seed, rad)
        for x in range(out_w):
            nx = x / float(out_w)
            r, g, b = bl[x]
            # Lush deep shadowed emerald/autumn hillside framing the bottom Grandia menu cleanly
            if nx < 0.28:
                u = nx / 0.28
                tr = 38.0 - 12.0 * t - 8.0 * u
                tg = 46.0 - 14.0 * t + 10.0 * u
                tb = 28.0 - 8.0 * t + 4.0 * u
            elif nx < 0.65:
                tr = 28.0 - 10.0 * t
                tg = 58.0 - 20.0 * t
                tb = 34.0 - 10.0 * t
            else:
                tr = 20.0 - 6.0 * t
                tg = 54.0 - 18.0 * t
                tb = 38.0 - 12.0 * t
            mix = min(1.0, (sm ** 0.80) * 0.88 + 0.06 * t)
            r = r * (1.0 - mix) + tr * mix
            g = g * (1.0 - mix) + tg * mix
            b = b * (1.0 - mix) + tb * mix
            contour = math.sin(nx * 9.0 - t * 1.8) * 3.5 * (0.25 + 0.75 * t)
            canvas[y][x] = (
                max(0.0, min(255.0, r + contour * 0.6)),
                max(0.0, min(255.0, g + contour)),
                max(0.0, min(255.0, b + contour * 0.5)),
            )

    # Smooth 3px seam feather right at y=top_pad and y=top_pad+art_h-1 so the join is completely invisible
    for seam_y in (top_pad - 1, top_pad, top_pad + art_h - 1, top_pad + art_h):
        for x in range(out_w):
            r0, g0, b0 = canvas[seam_y - 1][x]
            r1, g1, b1 = canvas[seam_y][x]
            r2, g2, b2 = canvas[seam_y + 1][x]
            canvas[seam_y][x] = (r0 * 0.25 + r1 * 0.50 + r2 * 0.25,
                                 g0 * 0.25 + g1 * 0.50 + g2 * 0.25,
                                 b0 * 0.25 + b1 * 0.50 + b2 * 0.25)

    out = bytearray(out_w * out_h * 3)
    idx = 0
    for y in range(out_h):
        row = canvas[y]
        for x in range(out_w):
            r, g, b = row[x]
            out[idx] = int(round(r))
            out[idx + 1] = int(round(g))
            out[idx + 2] = int(round(b))
            idx += 3
    return bytes(out)


def build_title_tile_weights(tw, th):
    """Importance weights per 8x8 tile for full-screen 224px Title Art:
    keeps PROJECT HEARTH logo, Rowan & Pip, oak portal, village & castle razor-sharp while merging smooth sky/grass."""
    weights = []
    for ty in range(th):
        ny = (ty + 0.5) / float(th)
        for tx in range(tw):
            nx = (tx + 0.5) / float(tw)
            w = 1.4
            if ty < 3 or ty >= th - 3:
                w = 0.55  # Extended twilight sky & shadowed meadow merge first
            if 0.25 <= nx <= 0.75 and 0.12 <= ny <= 0.44:
                w = max(w, 9.5)  # Gilded PROJECT HEARTH crest & letters
            if 0.24 <= nx <= 0.54 and 0.46 <= ny <= 0.88:
                w = max(w, 8.5)  # Rowan & Pip
            if 0.42 <= nx <= 0.58 and 0.36 <= ny <= 0.78:
                w = max(w, 6.0)  # Glowing Hollow Oak fissure
            if nx <= 0.28 and 0.40 <= ny <= 0.85:
                w = max(w, 5.0)  # Alderbrook village cottages & bridge
            if nx >= 0.72 and 0.26 <= ny <= 0.78:
                w = max(w, 5.0)  # Castle Aurelia, bay & hot-air balloon
            weights.append(w)
    return weights


def build_rom_headers():
    print(f"Baking {len(ROM_PLATES)} Pier Solar-style multi-palette ROM plates (SNES {ROM_W}x{ROM_H} / GEN {GEN_W}x{GEN_H}; Title full 224px!)")
    snes_baked = []
    gen_baked = []

    for idx, (name, fname) in enumerate(ROM_PLATES):
        img_path = os.path.join(IMG_DIR, fname)
        if name == "TITLE_KEY_ART":
            # Full-screen 224px 100% LOSSLESS unsquished Title Key Art on BOTH SNES (256x224) & Genesis (320x224)!
            raw_snes = compose_fullscreen_title_rgb(img_path, TITLE_SNES_W, TITLE_SNES_H)
            s_weights = build_title_tile_weights(TITLE_SNES_TW, TITLE_SNES_TH)
            s_pals, s_tiles, s_map, s_err = quantize_plate_multipal(
                raw_snes, TITLE_SNES_W, TITLE_SNES_H,
                num_pals=4, bits=5, max_tiles=MAX_SNES_TITLE_TILES,
                tile_weights=s_weights, black_backdrop=True, hue_aware=True,
            )
            s_pals_bgr = [[rgb888_to_bgr555(*c) for c in pal] for pal in s_pals]
            snes_baked.append((idx, name, s_tiles, s_map, s_pals_bgr))

            raw_gen = compose_fullscreen_title_rgb(img_path, TITLE_GEN_W, TITLE_GEN_H)
            g_weights = build_title_tile_weights(TITLE_GEN_TW, TITLE_GEN_TH)
            g_pals, g_tiles, g_map, g_err = quantize_plate_multipal(
                raw_gen, TITLE_GEN_W, TITLE_GEN_H,
                num_pals=3, bits=3, max_tiles=MAX_GEN_TITLE_TILES,
                tile_weights=g_weights, black_backdrop=True, hue_aware=True,
            )
            g_pals_bgr = [[rgb888_to_bgr333(*c) for c in pal] for pal in g_pals]
            gen_baked.append((idx, name, g_tiles, g_map, g_pals_bgr))
        else:
            raw_snes = read_rgb(img_path, ROM_W, ROM_H, crisp_16bit=True)
            # SNES: 256x120 (32x15), 4 independent palettes (60 colors, BGR555)
            s_pals, s_tiles, s_map, s_err = quantize_plate_multipal(raw_snes, ROM_W, ROM_H, num_pals=4, bits=5, max_tiles=MAX_SNES_TILES)
            s_pals_bgr = [[rgb888_to_bgr555(*c) for c in pal] for pal in s_pals]
            snes_baked.append((idx, name, s_tiles, s_map, s_pals_bgr))

            # Genesis: full-bleed 320x160 (40x20), 3 independent palettes (45 colors, BGR333 -> PAL0, PAL1, PAL3; PAL2 stays UI!)
            raw_gen = read_rgb(img_path, GEN_W, GEN_H, crisp_16bit=True)
            g_pals, g_tiles, g_map, g_err = quantize_plate_multipal(raw_gen, GEN_W, GEN_H, num_pals=3, bits=3, max_tiles=MAX_GEN_TILES)
            g_pals_bgr = [[rgb888_to_bgr333(*c) for c in pal] for pal in g_pals]
            gen_baked.append((idx, name, g_tiles, g_map, g_pals_bgr))

        print(f"  Plate {idx:2d} ({name:20s}): SNES={len(s_tiles):3d}t/60c (rms={s_err:.1f}) | GEN={len(g_tiles):3d}t/45c (rms={g_err:.1f})")

    # Quantize all character dialogue portraits at 32x32 (16 8x8 tiles each):
    #  - SNES:    Dedicated per-character 15-color 15-bit BGR555 palette in CGRAM PAL7!
    #  - Genesis: Dual-palette PAL1 + PAL2 per-8x8-tile selection (30 simultaneous CRAM colors)
    #             with hue-preserving perceptual matching (no purple shadow artifacts!).
    PORT_BAYER_SNES = ((-2, 1), (1, -1))
    PORT_BAYER_GEN  = ((-2, 1), (2, -2))

    def bake_snes_portrait_32x32(raw):
        # Collect interior pixels (2..29 x 2..29) for custom 12-color median-cut palette (+ 3 frame colors)
        counts = {}
        for y in range(2, ROM_PORT_H - 2):
            for x in range(2, ROM_PORT_W - 2):
                o = (y * ROM_PORT_W + x) * 3
                rgb = snap_rgb(raw[o], raw[o + 1], raw[o + 2], 5)
                # Slightly emphasize center face pixels (6..25) so skin/eyes get crisp dedicated ramps
                w = 3 if (6 <= x < 26 and 5 <= y < 25) else 1
                counts[rgb] = counts.get(rgb, 0) + w
        # Reserve 0=transparent, 1=dark frame (#1D1B22), 2=bronze frame (#C4852D), 3=gold frame (#E8B852)
        mc = median_cut_palette(counts, 12, 5)[1:13]
        pal = [
            (0x00, 0x00, 0x00),
            snap_rgb(0x1D, 0x1B, 0x22, 5),
            snap_rgb(0xC4, 0x85, 0x2D, 5),
            snap_rgb(0xE8, 0xB8, 0x52, 5),
        ] + mc
        while len(pal) < 16:
            pal.append(pal[-1])

        # 3 rounds of weighted k-means refinement on slots 4..15 for razor-accurate face & hair colors
        pts = []
        for y in range(2, ROM_PORT_H - 2):
            for x in range(2, ROM_PORT_W - 2):
                o = (y * ROM_PORT_W + x) * 3
                w = 3 if (6 <= x < 26 and 5 <= y < 25) else 1
                pts.append(((raw[o], raw[o + 1], raw[o + 2]), w))
        for _ in range(3):
            sums = [[0, 0, 0, 0] for _ in range(16)]
            for rgb, w in pts:
                best_i = 1
                best_d = 1 << 30
                for ci in range(1, 16):
                    d = portrait_color_dist2(rgb, pal[ci])
                    if d < best_d:
                        best_d = d
                        best_i = ci
                sums[best_i][0] += rgb[0] * w
                sums[best_i][1] += rgb[1] * w
                sums[best_i][2] += rgb[2] * w
                sums[best_i][3] += w
            for ci in range(4, 16):
                if sums[ci][3] > 0:
                    wt = sums[ci][3]
                    pal[ci] = snap_rgb(int(round(sums[ci][0] / wt)),
                                       int(round(sums[ci][1] / wt)),
                                       int(round(sums[ci][2] / wt)), 5)

        idx_img = [1] * (ROM_PORT_W * ROM_PORT_H)
        for y in range(ROM_PORT_H):
            for x in range(ROM_PORT_W):
                if x == 0 or x == ROM_PORT_W - 1 or y == 0 or y == ROM_PORT_H - 1:
                    idx_img[y * ROM_PORT_W + x] = 2 if ((x + y) & 1) == 0 else 3
                    continue
                if x == 1 or x == ROM_PORT_W - 2 or y == 1 or y == ROM_PORT_H - 2:
                    idx_img[y * ROM_PORT_W + x] = 1
                    continue
                o = (y * ROM_PORT_W + x) * 3
                d = PORT_BAYER_SNES[y & 1][x & 1]
                rgb = (
                    max(0, min(255, raw[o] + d)),
                    max(0, min(255, raw[o + 1] + d)),
                    max(0, min(255, raw[o + 2] + d)),
                )
                best_i = 1
                best_d = 1 << 30
                for ci in range(1, 16):
                    dist = portrait_color_dist2(rgb, pal[ci])
                    if dist < best_d:
                        best_d = dist
                        best_i = ci
                idx_img[y * ROM_PORT_W + x] = best_i

        tiles16 = []
        for ty in range(4):
            for tx in range(4):
                t = bytearray(64)
                for py in range(8):
                    ro = (ty * 8 + py) * ROM_PORT_W + tx * 8
                    t[py * 8:py * 8 + 8] = idx_img[ro:ro + 8]
                tiles16.append(bytes(t))
        pal_bgr555 = [rgb888_to_bgr555(*c) for c in pal]
        return tiles16, pal_bgr555

    def bake_gen_portrait_32x32(raw):
        """Dedicated per-character 15-color 9-bit BGR333 portrait palette + 4x4 tiles for Genesis H-INT PAL0 split!
        Uses the exact same face-weighted median-cut + 3-round k-means quantizer as SNES portraits,
        snapped cleanly to Genesis BGR333 hardware levels (0..7 -> 0..255) so every character keeps
        vivid hair, skin tones, clothing, and crisp dark outlines instead of collapsing into PAL2 brown."""
        counts = {}
        for y in range(2, ROM_PORT_H - 2):
            for x in range(2, ROM_PORT_W - 2):
                o = (y * ROM_PORT_W + x) * 3
                rgb = snap_rgb(raw[o], raw[o + 1], raw[o + 2], 3)
                w = 3 if (6 <= x < 26 and 5 <= y < 25) else 1
                counts[rgb] = counts.get(rgb, 0) + w
        # Reserve 0=transparent, 1=dark frame (#1D1B22 -> deep slate), 2=bronze frame, 3=gold frame
        mc = median_cut_palette(counts, 12, 3)[1:13]
        pal = [
            (0x00, 0x00, 0x00),
            snap_rgb(0x1D, 0x1B, 0x22, 3),
            snap_rgb(0xC4, 0x85, 0x2D, 3),
            snap_rgb(0xE8, 0xB8, 0x52, 3),
        ] + mc
        while len(pal) < 16:
            pal.append(pal[-1])

        pts = []
        for y in range(2, ROM_PORT_H - 2):
            for x in range(2, ROM_PORT_W - 2):
                o = (y * ROM_PORT_W + x) * 3
                w = 3 if (6 <= x < 26 and 5 <= y < 25) else 1
                pts.append(((raw[o], raw[o + 1], raw[o + 2]), w))
        for _ in range(3):
            sums = [[0, 0, 0, 0] for _ in range(16)]
            for rgb, w in pts:
                best_i = 1
                best_d = 1 << 30
                for ci in range(1, 16):
                    d = portrait_color_dist2(rgb, pal[ci])
                    if d < best_d:
                        best_d = d
                        best_i = ci
                sums[best_i][0] += rgb[0] * w
                sums[best_i][1] += rgb[1] * w
                sums[best_i][2] += rgb[2] * w
                sums[best_i][3] += w
            for ci in range(4, 16):
                if sums[ci][3] > 0:
                    wt = sums[ci][3]
                    pal[ci] = snap_rgb(int(round(sums[ci][0] / wt)),
                                       int(round(sums[ci][1] / wt)),
                                       int(round(sums[ci][2] / wt)), 3)

        idx_img = [1] * (ROM_PORT_W * ROM_PORT_H)
        for y in range(ROM_PORT_H):
            for x in range(ROM_PORT_W):
                if x == 0 or x == ROM_PORT_W - 1 or y == 0 or y == ROM_PORT_H - 1:
                    idx_img[y * ROM_PORT_W + x] = 2 if ((x + y) & 1) == 0 else 3
                    continue
                if x == 1 or x == ROM_PORT_W - 2 or y == 1 or y == ROM_PORT_H - 2:
                    idx_img[y * ROM_PORT_W + x] = 1
                    continue
                o = (y * ROM_PORT_W + x) * 3
                d = PORT_BAYER_GEN[y & 1][x & 1]
                rgb = (
                    max(0, min(255, raw[o] + d)),
                    max(0, min(255, raw[o + 1] + d)),
                    max(0, min(255, raw[o + 2] + d)),
                )
                best_i = 1
                best_d = 1 << 30
                for ci in range(1, 16):
                    dist = portrait_color_dist2(rgb, pal[ci])
                    if dist < best_d:
                        best_d = dist
                        best_i = ci
                idx_img[y * ROM_PORT_W + x] = best_i

        tiles16 = []
        for ty in range(4):
            for tx in range(4):
                t = bytearray(64)
                for py in range(8):
                    ro = (ty * 8 + py) * ROM_PORT_W + tx * 8
                    t[py * 8:py * 8 + 8] = idx_img[ro:ro + 8]
                tiles16.append(bytes(t))
        pal_bgr333 = [rgb888_to_bgr333(*c) for c in pal]
        return tiles16, pal_bgr333

    snes_portraits = []
    gen_portraits = []
    for idx, (name, fname) in enumerate(PORTRAITS):
        # Clean Lanczos portrait downsample (no oversaturated unsharp halos on faces!)
        raw = read_rgb(os.path.join(IMG_DIR, fname), ROM_PORT_W, ROM_PORT_H, crisp_16bit=False)
        s_tiles16, s_pal_bgr = bake_snes_portrait_32x32(raw)
        g_tiles16, g_pal_bgr = bake_gen_portrait_32x32(raw)
        snes_portraits.append((idx, name, s_tiles16, s_pal_bgr))
        gen_portraits.append((idx, name, g_tiles16, g_pal_bgr))
    print(f"  Baked {len(PORTRAITS)} 32x32 dialogue portraits (SNES per-char BGR555 PAL7 + Genesis dual PAL1/PAL2)!")

    # 1. Write C header: SNES externs + tile counts; Genesis 3-palette arrays + pre-encoded map attr words
    with open(OUT_ROM, "w") as f:
        f.write("/* Auto-generated by engine/tools/bake_cinema_cg.py — DO NOT EDIT */\n")
        f.write("/* Pier Solar-style Multi-Palette 16-bit Cinema CGs (SNES: 60-col / Genesis: 45-col) */\n")
        f.write("#ifndef HEARTH_CINEMA_CG_ROM_H\n#define HEARTH_CINEMA_CG_ROM_H\n\n")
        f.write("#include \"hearth_types.h\"\n\n")
        f.write(f"#define CINEMA_ROM_PLATE_COUNT {len(ROM_PLATES)}\n")
        f.write("#define CINEMA_SNES_PAL_COUNT 4u\n")
        f.write("#define CINEMA_GEN_PAL_COUNT 3u\n")
        f.write(f"#define ROM_PORTRAIT_COUNT {len(PORTRAITS)}u\n")
        f.write("#define ROM_PORTRAIT_TILES 16u\n\n")

        f.write("#if defined(HEARTH_TARGET_SNES)\n")
        f.write(f"#define CINEMA_ROM_TW {ROM_TW}\n")
        f.write(f"#define CINEMA_ROM_TH {ROM_TH}\n")
        f.write(f"#define CINEMA_ROM_MAP_LEN {ROM_TW * ROM_TH}\n")
        f.write(f"#define TITLE_ROM_TW {TITLE_SNES_TW}\n")
        f.write(f"#define TITLE_ROM_TH {TITLE_SNES_TH}\n")
        f.write(f"#define TITLE_ROM_MAP_LEN {TITLE_SNES_TW * TITLE_SNES_TH}\n")
        f.write("static const uint16_t CINEMA_ROM_TILE_COUNTS[CINEMA_ROM_PLATE_COUNT] = {\n    ")
        f.write(", ".join(f"{len(b[2])}u" for b in snes_baked))
        f.write("\n};\n\n")
        f.write("/* SNES places each 60-color plate in its own SUPERFREE LoROM bank (cinema_cg_snes.asm) */\n")
        for idx, name, _tiles, _map, _pals in snes_baked:
            f.write(f"extern char cg_plate{idx}_tiles, cg_plate{idx}_map, cg_plate{idx}_pal; /* {name} */\n")
        f.write("extern char snes_portrait_tiles; /* 11 x 16 4bpp 32x32 character portraits (5632 B) */\n")
        f.write("extern char snes_portrait_pals;  /* 11 x 16 BGR555 per-character CGRAM PAL7 palettes (352 B) */\n")
        f.write("#else\n\n")
        f.write(f"#define CINEMA_ROM_TW {GEN_TW}\n")
        f.write(f"#define CINEMA_ROM_TH {GEN_TH}\n")
        f.write(f"#define CINEMA_ROM_MAP_LEN {GEN_TW * GEN_TH}\n")
        f.write(f"#define TITLE_ROM_TW {TITLE_GEN_TW}\n")
        f.write(f"#define TITLE_ROM_TH {TITLE_GEN_TH}\n")
        f.write(f"#define TITLE_ROM_MAP_LEN {TITLE_GEN_TW * TITLE_GEN_TH}\n\n")

        f.write("static const uint16_t CINEMA_ROM_TILE_COUNTS[CINEMA_ROM_PLATE_COUNT] = {\n    ")
        f.write(", ".join(f"{len(b[2])}u" for b in gen_baked))
        f.write("\n};\n\n")

        for idx, name, tiles, tilemap, _pals in gen_baked:
            f.write(f"/* Plate {idx}: {name} (45 colors across PAL0/PAL1/PAL3, H/V-flip encoded) */\n")
            # Encode Genesis attr bits: bits 14..13 = PAL slot (0,1,3), bit 12 = VFLIP, bit 11 = HFLIP, bits 10..0 = tid
            enc_map = []
            for tid, p, hf, vf in tilemap:
                pal_slot = GEN_PAL_SLOTS[p]
                word = (pal_slot << 13) | (vf << 12) | (hf << 11) | (tid & 0x07FF)
                enc_map.append(word)
            map_len_macro = "TITLE_ROM_MAP_LEN" if name == "TITLE_KEY_ART" else "CINEMA_ROM_MAP_LEN"
            f.write(f"static const uint16_t CINEMA_ROM_MAP_{idx}[{map_len_macro}] = {{\n")
            for r in range(0, len(enc_map), 16):
                f.write("    " + ",".join(f"0x{v:04X}u" for v in enc_map[r:r + 16]) + ",\n")
            f.write("};\n\n")

            f.write(f"static const uint32_t CINEMA_GEN_TILES_{idx}[{len(tiles) * 8}] = {{\n")
            for t in tiles:
                packed = pack_genesis_tile(t)
                u32s = struct.unpack(">8I", packed)
                f.write("    " + ",".join(f"0x{v:08X}u" for v in u32s) + ",\n")
            f.write("};\n\n")

        f.write("/* 3 x 16-color BGR333 palettes per plate -> loaded into CRAM PAL0, PAL1, PAL3 */\n")
        f.write("static const uint16_t CINEMA_ROM_PALS[CINEMA_ROM_PLATE_COUNT][3][16] = {\n")
        for _idx, name, _tiles, _map, pals_bgr in gen_baked:
            f.write(f"    /* {name} */\n    {{\n")
            for p in range(3):
                f.write("        {" + ",".join(f"0x{v:04X}u" for v in pals_bgr[p]) + "},\n")
            f.write("    },\n")
        f.write("};\n")
        f.write("static const uint32_t * const CINEMA_GEN_TILE_PTRS[CINEMA_ROM_PLATE_COUNT] = {\n")
        for idx in range(len(ROM_PLATES)):
            f.write(f"    CINEMA_GEN_TILES_{idx},\n")
        f.write("};\n")
        f.write("static const uint16_t * const CINEMA_ROM_MAP_PTRS[CINEMA_ROM_PLATE_COUNT] = {\n")
        for idx in range(len(ROM_PLATES)):
            f.write(f"    CINEMA_ROM_MAP_{idx},\n")
        f.write("};\n\n")
        f.write(f"/* {len(gen_portraits)} x 32x32 (16 8x8 tiles = 128 u32s) dedicated 15-color BGR333 portraits for Genesis H-INT PAL0 split */\n")
        f.write("static const uint16_t GEN_PORTRAIT_PALS[ROM_PORTRAIT_COUNT][16] = {\n")
        for idx, name, _tiles16, pal_bgr in gen_portraits:
            f.write(f"    /* {idx}: {name} */ {{" + ",".join(f"0x{v:04X}u" for v in pal_bgr) + "},\n")
        f.write("};\n")
        f.write("static const uint32_t GEN_PORTRAIT_TILES[ROM_PORTRAIT_COUNT][128] = {\n")
        for idx, name, tiles16, _pal_bgr in gen_portraits:
            f.write(f"    /* {idx}: {name} */\n    {{\n")
            for t in tiles16:
                packed = pack_genesis_tile(t)
                u32s = struct.unpack(">8I", packed)
                f.write("        " + ",".join(f"0x{v:08X}u" for v in u32s) + ",\n")
            f.write("    },\n")
        f.write("};\n")
        f.write("#endif /* HEARTH_TARGET_SNES */\n\n")
        f.write("#endif /* HEARTH_CINEMA_CG_ROM_H */\n")

    # 2. Write WLA-DX assembly file for SNES (each 60-color plate in its own SUPERFREE LoROM bank)
    with open(OUT_SNES_ASM, "w") as f:
        f.write("; Auto-generated by engine/tools/bake_cinema_cg.py — DO NOT EDIT\n")
        f.write("; Pier Solar-style 60-color (4-palette) SNES 4bpp Cinema CG plates in SUPERFREE LoROM banks\n\n")
        f.write('.include "hdr.asm"\n\n')
        for idx, name, tiles, tilemap, pals_bgr in snes_baked:
            total_bytes = len(tiles) * 32 + len(tilemap) * 2 + 128
            f.write(f'; --- Plate {idx}: {name} ({len(tiles)} tiles, 4 palettes = 60 colors, {total_bytes} bytes) ---\n')
            f.write(f'.section ".rodata_cg{idx}" superfree\n\n')
            f.write(f'cg_plate{idx}_tiles:\n')
            for t in tiles:
                packed = pack_snes_tile(t)
                f.write('.db ' + ','.join(f'${b:02X}' for b in packed[:16]) + '\n')
                f.write('.db ' + ','.join(f'${b:02X}' for b in packed[16:]) + '\n')
            f.write(f'\ncg_plate{idx}_map:\n')
            # Pre-encoded SNES BG1 tilemap words: bit15=VFLIP, bit14=HFLIP, bit12..10=PAL(0..3), bit9..0=TILE
            snes_words = [
                (vf << 15) | (hf << 14) | (p << 10) | ((SNES_CG_TILE_BASE + tid) & 0x03FF)
                for (tid, p, hf, vf) in tilemap
            ]
            for r in range(0, len(snes_words), 8):
                chunk = snes_words[r:r + 8]
                f.write('.dw ' + ','.join(f'${w:04X}' for w in chunk) + '\n')
            f.write(f'\ncg_plate{idx}_pal:\n')
            for p in range(4):
                f.write('.dw ' + ','.join(f'${v:04X}' for v in pals_bgr[p][:8]) + '\n')
                f.write('.dw ' + ','.join(f'${v:04X}' for v in pals_bgr[p][8:]) + '\n')
            f.write('.ends\n\n')

        f.write(f'; --- {len(snes_portraits)} x 32x32 Per-Character BGR555 Dialogue Portraits ({len(snes_portraits) * 16} 4bpp tiles = {len(snes_portraits) * 512} bytes + {len(snes_portraits) * 32} B palettes) ---\n')
        f.write('.section ".rodata_portraits" superfree\n\n')
        f.write('snes_portrait_tiles:\n')
        for idx, name, tiles16, _pal_bgr in snes_portraits:
            f.write(f'; Portrait {idx}: {name}\n')
            for t in tiles16:
                packed = pack_snes_tile(t)
                f.write('.db ' + ','.join(f'${b:02X}' for b in packed[:16]) + '\n')
                f.write('.db ' + ','.join(f'${b:02X}' for b in packed[16:]) + '\n')
        f.write('snes_portrait_tiles_end:\n\n')
        f.write('snes_portrait_pals:\n')
        for idx, name, _tiles16, pal_bgr in snes_portraits:
            f.write(f'; Portrait {idx} Palette: {name}\n')
            f.write('.dw ' + ','.join(f'${v:04X}' for v in pal_bgr[:8]) + '\n')
            f.write('.dw ' + ','.join(f'${v:04X}' for v in pal_bgr[8:]) + '\n')
        f.write('.ends\n\n')


if __name__ == "__main__":
    if "--rom-only" not in sys.argv:
        build_sdl2_header()
    if "--sdl-only" not in sys.argv:
        build_rom_headers()
    print("Done baking cinema CG & portrait assets!")
