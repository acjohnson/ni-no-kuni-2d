#!/usr/bin/env python3
"""
Pre-bakes the deduplicated 192x128 (24x16 tile) 4bpp Evertale World Atlas
for BOTH Sega Genesis (packed 4bpp) and SNES (planar 4bpp):
  - engine/platform/atlas_gen_rom.h
  - engine/platform/atlas_snes_rom.h
  - engine/platform/atlas_snes_rom.asm

Eliminates ~750ms+ of runtime 68000 / 65816 pixel baking on Atlas open and
shrinks the Atlas VRAM footprint from 384 tiles to ~174 tiles so Genesis can
keep it disjoint from Alpine Parallax Vista and SNES can preload it in <2ms!
"""
import os
import re

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
DATA_C = os.path.join(ROOT, "engine", "core", "hearth_data.c")
OUT_GEN_H = os.path.join(ROOT, "engine", "platform", "atlas_gen_rom.h")
OUT_SNES_H = os.path.join(ROOT, "engine", "platform", "atlas_snes_rom.h")
OUT_SNES_ASM = os.path.join(ROOT, "engine", "platform", "atlas_snes_rom.asm")


def parse_globe_data():
    src = open(DATA_C, "r").read()
    m = re.search(
        r"GLOBE_MACRO_ROWS\[HEARTH_ATLAS_H\]\[HEARTH_ATLAS_W \+ 1\]\s*=\s*\{(.*?)\};",
        src,
        re.S,
    )
    if not m:
        raise RuntimeError("Could not find GLOBE_MACRO_ROWS in hearth_data.c")
    rows = re.findall(r'"([^"]+)"', m.group(1))
    assert len(rows) == 96 and all(len(r) == 128 for r in rows), "Expected 128x96 GLOBE_MACRO_ROWS"

    lm_m = re.search(
        r"HEARTH_GLOBE_LANDMARKS\[HEARTH_GLOBE_LANDMARK_COUNT\]\s*=\s*\{(.*?)\};",
        src,
        re.S,
    )
    if not lm_m:
        raise RuntimeError("Could not find HEARTH_GLOBE_LANDMARKS in hearth_data.c")
    lms = []
    for line in lm_m.group(1).splitlines():
        mm = re.search(r"\{\s*(\d+)u?,\s*(\d+)u?,.*?,\s*(\d+)u?,\s*\"", line)
        if mm:
            tx, ty, enterable = int(mm.group(1)), int(mm.group(2)), int(mm.group(3))
            lms.append(((tx * 3) >> 3, (ty * 171) >> 9, 13 if enterable else 14))
    assert len(lms) == 14, f"Expected 14 landmarks, got {len(lms)}"
    return rows, lms


def atlas_cell(rows, ax, ay):
    c = rows[ay % 96][ax & 127]
    if c == "~":
        return 0
    if c == "s":
        return 1
    if c == "r":
        return 2
    if c in "ghfm":
        return 3
    if c in "do":
        return 4
    if c == "p":
        return 5
    if c == "b":
        return (5 if ax < 48 else 4) if ay >= 62 else 3
    if c in "iI":
        return 6
    if c in "jJ":
        return 7
    if c in "vVl":
        return 8
    if c in "tT":
        return 9
    return 0


def alderbrook_cell(mx, my):
    """Exact mirror of hearth_alderbrook_atlas_cell() in engine/core/hearth_data.c."""
    a1 = abs(mx - 22)
    a2 = abs(mx - 54)
    a3 = abs(mx - 102)
    peak = 0
    if a1 < 22 and (22 - a1) > peak:
        peak = 22 - a1
    if a2 < 16 and (16 - a2) > peak:
        peak = 16 - a2
    if a3 < 24 and (24 - a3) > peak:
        peak = 24 - a3
    ridge_y = 15 + (peak >> 1)
    snow_y = ridge_y - 6
    if mx < 10:
        ridge_y += (10 - mx) * 2
    if mx > 118:
        ridge_y += (mx - 118) * 2

    dx, dy = mx - 73, my - 25
    dist2 = dx * dx + dy * dy
    if dist2 <= 125:
        if dist2 <= 12:
            return 4
        if dist2 <= 62:
            return 3
        if my >= 31 and 72 <= mx <= 74:
            return 4
        return 7

    south_y = 82
    if mx < 14:
        south_y -= (14 - mx)
    if mx > 114:
        south_y -= (mx - 114)
    if my < snow_y and 10 <= mx <= 118:
        return 6
    if my < ridge_y or my > south_y or mx < 5 or mx > 122:
        return 0

    if 90 <= mx <= 93 and 16 <= my <= 54:
        return 1
    dx, dy = mx - 92, my - 54
    if dx * dx + dy * dy <= 20:
        return 1

    rail_y = 43 + (3 if mx > 30 else int((mx - 30) / 8))
    if 7 <= mx <= 50 and rail_y <= my <= rail_y + 1:
        return 9

    if mx < 56:
        river_y = 67 + int(((mx - 36) * (mx - 36)) / 240)
    elif mx < 92:
        river_y = 67 - int(((mx - 56) * 13) / 36)
    else:
        river_y = 54 + int(((mx - 92) * 10) / 24)
    if 12 <= mx <= 116 and river_y - 2 <= my <= river_y + 2:
        if (31 <= mx <= 33) or (45 <= mx <= 47):
            return 4
        return 1

    road_y = 57 + (1 if 30 <= mx <= 52 else 0)
    if 14 <= mx <= 114 and road_y - 1 <= my <= road_y + 1:
        return 4
    if 33 <= my <= 57:
        tx = 72 + (1 if my < 45 else 0)
        if tx - 1 <= mx <= tx + 1:
            return 4
    if 46 <= mx <= 49 and 47 <= my <= 58:
        return 4

    if 44 <= mx <= 52 and 44 <= my <= 48:
        return 8
    if 29 <= mx <= 33 and 50 <= my <= 53:
        return 8
    if 34 <= mx <= 38 and 53 <= my <= 56:
        return 8
    if 41 <= mx <= 45 and 53 <= my <= 56:
        return 8
    if 112 <= mx <= 117 and 54 <= my <= 57:
        return 8

    dx, dy = mx - 17, my - 57
    if dx * dx + dy * dy * 2 <= 140:
        return 4
    if dx * dx + dy * dy * 2 <= 210:
        return 3

    dx, dy = mx - 41, my - 58
    if dx * dx + dy * dy * 2 <= 430:
        return 3

    dx, dy = mx - 107, my - 65
    if dx * dx + dy * dy * 2 <= 135:
        return 1
    dx, dy = mx - 114, my - 69
    if dx * dx + dy * dy * 2 <= 90:
        return 1
    dx, dy = mx - 102, my - 54
    if dx * dx + dy * dy * 2 <= 55:
        return 1

    return 7


# 7 Alderbrook Valley Landmark Pins: (ax, ay, enterable) in 128x96 atlas coordinates
ALDER_LANDMARKS = [
    (17, 57, 1),  # Memorial Hill
    (36, 55, 1),  # Alderbrook Town / Rowan's Cottage
    (48, 46, 1),  # Alderbrook Grand Terminal
    (70, 57, 0),  # Whispering Woods
    (73, 25, 1),  # Hollow Glade
    (92, 54, 0),  # Silverfall Falls
    (114, 56, 1), # Briarmire Swamp / Morwen's Hut
]


def bake_gen_grid(cell_fn, lms, px_ax, px_grat, max_tiles=255, use_graticule=True):
    uniq = {}
    tiles = []
    tmap = []

    for ty in range(16):
        ty0 = ty * 8
        for tx in range(24):
            tx0 = tx * 8
            words = []
            for ly in range(8):
                py = ty0 + ly
                ay = (py * 3) >> 2
                ay_n = ((max(py - 1, 0)) * 3) >> 2
                ay_s = ((min(py + 1, 127)) * 3) >> 2
                py_grat = 1 if (use_graticule and py in (32, 64, 96)) else 0
                py_even = 1 if (py & 1) == 0 else 0
                w = 0
                for lx in range(8):
                    px = tx0 + lx
                    ax = px_ax[px]
                    cell = cell_fn(ax, ay)
                    col = (cell if cell < 10 else 0) + 2
                    if use_graticule and cell == 0 and ((px_grat[px] and py_even) or (py_grat and ((px & 1) == 0))):
                        col = 15
                    if cell >= 3:
                        if ay_s != ay and cell_fn(ax, ay_s) < 3:
                            col = 1
                    elif cell < 3 and ay_n != ay and cell_fn(ax, ay_n) >= 3:
                        col = 1
                    for lpx, lpy, lcol in lms:
                        dx, dy = px - lpx, py - lpy
                        if -2 <= dx <= 2 and -2 <= dy <= 2:
                            if -1 <= dx <= 1 and -1 <= dy <= 1:
                                col = lcol
                            elif (dx not in (-2, 2)) or (dy not in (-2, 2)):
                                col = 1
                    if px in (0, 191) or py in (0, 127):
                        col = 12
                    w = (w << 4) | (col & 0x0F)
                words.append(w)
            key = tuple(words)
            if key not in uniq:
                uniq[key] = len(tiles)
                tiles.append(words)
            tmap.append(uniq[key])

    assert len(tiles) <= max_tiles, f"Atlas tile count {len(tiles)} exceeds {max_tiles}-tile budget"
    return tiles, tmap


def bake_snes_grid(cell_fn, snes_lms, px_ax, use_graticule=True):
    snes_uniq = {}
    snes_tiles = []
    snes_map = []
    for ty in range(16):
        gy0 = ty * 8
        for tx in range(24):
            gx0 = tx * 8
            pix = []
            for py in range(8):
                gy = gy0 + py
                ay = (gy * 3) >> 2
                ay_s = ((min(gy + 1, 127)) * 3) >> 2
                for px in range(8):
                    gx = gx0 + px
                    ax = px_ax[gx]
                    if gx in (0, 191) or gy in (0, 127):
                        col = 6  # Gilded bronze outer map border
                    else:
                        cell = cell_fn(ax, ay)
                        col = cell + 2
                        if cell >= 3 and ay_s != ay and cell_fn(ax, ay_s) < 3:
                            col = 1
                        elif use_graticule and cell == 0:
                            if ((gx in (48, 96, 144)) and ((gy & 1) == 0)) or (
                                (gy in (32, 64, 96)) and ((gx & 1) == 0)
                            ):
                                col = 11
                        for lpx, lpy, lcol in snes_lms:
                            dx, dy = gx - lpx, gy - lpy
                            if -2 <= dx <= 2 and -2 <= dy <= 2:
                                if -1 <= dx <= 1 and -1 <= dy <= 1:
                                    col = 15 if (dx == 0 and dy == 0) else lcol
                                elif (dx not in (-2, 2)) or (dy not in (-2, 2)):
                                    col = 1
                    pix.append(col & 0x0F)
            b32 = bytearray(32)
            for row_i in range(8):
                p0 = p1 = p2 = p3 = 0
                for col_i in range(8):
                    c = pix[row_i * 8 + col_i]
                    bit = 7 - col_i
                    if c & 1: p0 |= (1 << bit)
                    if c & 2: p1 |= (1 << bit)
                    if c & 4: p2 |= (1 << bit)
                    if c & 8: p3 |= (1 << bit)
                b32[row_i * 2] = p0
                b32[row_i * 2 + 1] = p1
                b32[16 + row_i * 2] = p2
                b32[16 + row_i * 2 + 1] = p3
            key = bytes(b32)
            if key not in snes_uniq:
                snes_uniq[key] = len(snes_tiles)
                snes_tiles.append(key)
            snes_map.append(snes_uniq[key])

    assert len(snes_tiles) <= 255, f"SNES Atlas tile count {len(snes_tiles)} exceeds u8 map"
    return snes_tiles, snes_map


def bake():
    rows, lms = parse_globe_data()
    # Exact 192x128 -> 128x96 mapping: ax = (px * 2) // 3, ay = (py * 3) >> 2
    px_ax = [(px * 2) // 3 for px in range(192)]
    px_grat = [1 if px in (48, 96, 144) else 0 for px in range(192)]

    # Genesis Evertale World Atlas + Disjoint Alderbrook Valley Atlas (<= 184 tiles at 1060..1243!)
    tiles, tmap = bake_gen_grid(lambda ax, ay: atlas_cell(rows, ax, ay), lms, px_ax, px_grat, max_tiles=255, use_graticule=True)
    alder_gen_lms = [((ax * 3) >> 1, (ay * 4) // 3, 13 if ent else 14) for ax, ay, ent in ALDER_LANDMARKS]
    alder_tiles, alder_tmap = bake_gen_grid(alderbrook_cell, alder_gen_lms, px_ax, px_grat, max_tiles=184, use_graticule=False)

    lines = [
        "/* Auto-generated by engine/tools/bake_atlas_rom.py — DO NOT EDIT */",
        "/* Deduplicated 192x128 (24x16) 4bpp Evertale World & Alderbrook Valley Atlases for Sega Genesis ROM */",
        "#ifndef HEARTH_ATLAS_GEN_ROM_H",
        "#define HEARTH_ATLAS_GEN_ROM_H",
        "",
        f"#define GEN_ATLAS_TILE_COUNT {len(tiles)}u",
        "",
        f"static const u32 GEN_ATLAS_TILES[{len(tiles) * 8}u] = {{",
    ]
    for i, w8 in enumerate(tiles):
        sep = "," if i + 1 < len(tiles) else ""
        row_str = ", ".join(f"0x{w:08X}u" for w in w8)
        lines.append(f"    {row_str}{sep}")
    lines.append("};")
    lines.append("")
    lines.append("static const u8 GEN_ATLAS_MAP[384u] = {")
    for r in range(16):
        chunk = tmap[r * 24 : (r + 1) * 24]
        sep = "," if r < 15 else ""
        lines.append("    " + ", ".join(f"{v:3d}u" for v in chunk) + sep)
    lines.append("};")
    lines.append("")
    lines.append(f"#define GEN_ALDER_ATLAS_TILE_COUNT {len(alder_tiles)}u")
    lines.append("")
    lines.append(f"static const u32 GEN_ALDER_ATLAS_TILES[{len(alder_tiles) * 8}u] = {{")
    for i, w8 in enumerate(alder_tiles):
        sep = "," if i + 1 < len(alder_tiles) else ""
        row_str = ", ".join(f"0x{w:08X}u" for w in w8)
        lines.append(f"    {row_str}{sep}")
    lines.append("};")
    lines.append("")
    lines.append("static const u8 GEN_ALDER_ATLAS_MAP[384u] = {")
    for r in range(16):
        chunk = alder_tmap[r * 24 : (r + 1) * 24]
        sep = "," if r < 15 else ""
        lines.append("    " + ", ".join(f"{v:3d}u" for v in chunk) + sep)
    lines.append("};")
    lines.append("")
    lines.append("#endif /* HEARTH_ATLAS_GEN_ROM_H */")
    lines.append("")

    with open(OUT_GEN_H, "w") as f:
        f.write("\n".join(lines))
    print(f"[OK] Baked Genesis World Atlas: {len(tiles)} tiles ({len(tiles)*32} B) | Alderbrook Atlas: {len(alder_tiles)} tiles ({len(alder_tiles)*32} B) -> {OUT_GEN_H}")

    # --- SNES 4bpp Planar World Atlas + Alderbrook Valley Atlas ---
    snes_lms = []
    src = open(DATA_C, "r").read()
    lm_m = re.search(
        r"HEARTH_GLOBE_LANDMARKS\[HEARTH_GLOBE_LANDMARK_COUNT\]\s*=\s*\{(.*?)\};",
        src,
        re.S,
    )
    for line in lm_m.group(1).splitlines():
        mm = re.search(r"\{\s*(\d+)u?,\s*(\d+)u?,.*?,\s*(\d+)u?,\s*\"", line)
        if mm:
            tx, ty, enterable = int(mm.group(1)), int(mm.group(2)), int(mm.group(3))
            lpx = (tx * 3) >> 3
            lpy = (ty * 171) >> 9
            snes_lms.append((lpx, lpy, 12 if enterable else 13))
    assert len(snes_lms) == 14

    snes_tiles, snes_map = bake_snes_grid(lambda ax, ay: atlas_cell(rows, ax, ay), snes_lms, px_ax, use_graticule=True)
    alder_snes_lms = [((ax * 3) >> 1, (ay * 4) // 3, 12 if ent else 13) for ax, ay, ent in ALDER_LANDMARKS]
    alder_snes_tiles, alder_snes_map = bake_snes_grid(alderbrook_cell, alder_snes_lms, px_ax, use_graticule=False)

    sh_lines = [
        "/* Auto-generated by engine/tools/bake_atlas_rom.py — DO NOT EDIT */",
        "/* Deduplicated 192x128 (24x16) 4bpp Evertale World & Alderbrook Valley Atlas maps for SNES ROM */",
        "#ifndef HEARTH_ATLAS_SNES_ROM_H",
        "#define HEARTH_ATLAS_SNES_ROM_H",
        "",
        f"#define SNES_ATLAS_TILE_COUNT {len(snes_tiles)}u",
        f"#define SNES_ATLAS_TILE_BYTES {len(snes_tiles) * 32}u",
        "",
        "static const uint8_t SNES_ATLAS_MAP[384u] = {",
    ]
    for r in range(16):
        chunk = snes_map[r * 24 : (r + 1) * 24]
        sep = "," if r < 15 else ""
        sh_lines.append("    " + ", ".join(f"{v:3d}u" for v in chunk) + sep)
    sh_lines.append("};")
    sh_lines.append("")
    sh_lines.append(f"#define SNES_ALDER_ATLAS_TILE_COUNT {len(alder_snes_tiles)}u")
    sh_lines.append(f"#define SNES_ALDER_ATLAS_TILE_BYTES {len(alder_snes_tiles) * 32}u")
    sh_lines.append("")
    sh_lines.append("static const uint8_t SNES_ALDER_ATLAS_MAP[384u] = {")
    for r in range(16):
        chunk = alder_snes_map[r * 24 : (r + 1) * 24]
        sep = "," if r < 15 else ""
        sh_lines.append("    " + ", ".join(f"{v:3d}u" for v in chunk) + sep)
    sh_lines.append("};")
    sh_lines.append("")
    sh_lines.append("#endif /* HEARTH_ATLAS_SNES_ROM_H */")
    sh_lines.append("")
    with open(OUT_SNES_H, "w") as f:
        f.write("\n".join(sh_lines))

    asm_lines = [
        "; Auto-generated by engine/tools/bake_atlas_rom.py — DO NOT EDIT",
        f"; Pre-baked deduplicated 4bpp SNES planar World ({len(snes_tiles)}t) & Alderbrook ({len(alder_snes_tiles)}t) Atlases",
        "",
        '.section ".rodata_atlas" superfree',
        "",
        "snes_atlas_tiles:",
    ]
    for ti, b32 in enumerate(snes_tiles):
        asm_lines.append(f"; Tile {ti}")
        asm_lines.append(".db " + ",".join(f"${v:02X}" for v in b32[:16]))
        asm_lines.append(".db " + ",".join(f"${v:02X}" for v in b32[16:]))
    asm_lines.append("snes_atlas_tiles_end:")
    asm_lines.append("")
    asm_lines.append(".ends")
    asm_lines.append("")
    asm_lines.append('.section ".rodata_alder_atlas" superfree')
    asm_lines.append("")
    asm_lines.append("snes_alder_atlas_tiles:")
    for ti, b32 in enumerate(alder_snes_tiles):
        asm_lines.append(f"; Alder Tile {ti}")
        asm_lines.append(".db " + ",".join(f"${v:02X}" for v in b32[:16]))
        asm_lines.append(".db " + ",".join(f"${v:02X}" for v in b32[16:]))
    asm_lines.append("snes_alder_atlas_tiles_end:")
    asm_lines.append("")
    asm_lines.append(".ends")
    asm_lines.append("")
    with open(OUT_SNES_ASM, "w") as f:
        f.write("\n".join(asm_lines))
    print(f"[OK] Baked SNES World Atlas: {len(snes_tiles)} tiles ({len(snes_tiles)*32} B) | Alderbrook Atlas: {len(alder_snes_tiles)} tiles ({len(alder_snes_tiles)*32} B) -> {OUT_SNES_ASM}")


if __name__ == "__main__":
    bake()
