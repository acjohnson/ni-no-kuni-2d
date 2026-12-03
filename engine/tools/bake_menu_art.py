#!/usr/bin/env python3
"""
Project Hearth — Grandia x Lunar Storybook Menu Art Baker

Bakes a shared 16-bit Menu Art Pack (56 8x8 4bpp tiles = 1,792 bytes!) across ALL 4 targets:
  - 8 x 16x16 Tab Icons (32 tiles): Party, Items, Equipment, Spellbook, Locket, Bestiary, Journal, System
  - 4 x 16x16 Item/Gear/Locket Emblems (16 tiles): Wand, Cloak, Charm, Heart Crystal
  - 8 x 8x8 Grandia Textured Brass-Bevel & Mottled-Moss Chrome Tiles (8 tiles):
      Fill (mottled moss tapestry), Top, Bot, Left, Right, TL, TR, BL, BR -> wait: 9 chrome tiles -> 57 tiles!
  Outputs:
    - engine/platform/menu_art_rom.h     (RGB palette + SDL2 RGBA indices + Genesis 4bpp tiles)
    - engine/platform/menu_art_snes.asm  (SNES 4bpp planar tiles + BGR555 palette)
    - src/host/menuArtData.ts            (TypeScript pixel arrays & palette for Web Canvas/Img icons)
"""
import os

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

# Shared 16-color Grandia x Lunar Storybook UI Palette (0 = transparent)
# Matches warm antique brass, sunlit parchment, mottled sage-moss, ruby/rose heart, azure crystal, oak brown
MENU_PALETTE = [
    0x000000,  # 0: Transparent
    0x1B261C,  # 1: Deep Pine Ink / Outline
    0x2E4030,  # 2: Mottled Moss Panel Dark
    0x394F3A,  # 3: Mottled Moss Panel Mid
    0x496548,  # 4: Sage Tapestry Highlight
    0x6E5332,  # 5: Antique Bronze / Leather Dark
    0xA88248,  # 6: Warm Brass / Oak Mid
    0xDFBD72,  # 7: Sunlit Gold / Brass Rim
    0xFAF0CF,  # 8: Parchment Ivory Highlight
    0x3C6DA8,  # 9: Azure Magic / Sapphire Dark
    0x6DC2EB,  # 10: Sky Crystal / Mana Cyan
    0x9D2F45,  # 11: Ruby Crimson / Heart Shade
    0xEC5E7E,  # 12: Rose Heart / Gem Bright
    0x4B8B46,  # 13: Emerald Leaf / Tonic Green
    0x8BD26B,  # 14: Bright Clover / Spark
    0xFFFFFF,  # 15: Pure Specular White
]

CHAR_TO_IDX = {
    '.': 0,
    'k': 1,  # Deep Ink Outline
    'd': 2,  # Moss Dark
    'm': 3,  # Moss Mid
    's': 4,  # Sage Light
    'b': 5,  # Bronze / Leather
    'o': 6,  # Oak / Brass Mid
    'g': 7,  # Gold Rim
    'p': 8,  # Parchment Ivory
    'u': 9,  # Sapphire Blue
    'c': 10, # Cyan Crystal
    'r': 11, # Ruby Dark
    'h': 12, # Rose Heart
    'e': 13, # Emerald Green
    'l': 14, # Bright Leaf
    'w': 15, # Pure White
}

# 12 x 16x16 Handcrafted 16-bit Pixel-Art Icons (Grandia / Lunar style!)
ICONS_16X16 = [
    # 0: Party (Heroic Golden Crest & Twin Shields / Companion Ribbon)
    (
        "party",
        [
            "....kkkkkkkk....",
            "...kggppppggk...",
            "..kgpggggggpgk..",
            ".kgpgoooooogpgk.",
            ".kgpoouuuuoopgk.",
            ".kgpouccccuopgk.",
            ".kgpoucwwcuopgk.",
            ".kgpouccccuopgk.",
            "..kgpouuuoopgk..",
            "..kgpobrrbogpk..",
            "...kgprhhropk...",
            "...kkgprhrgkk...",
            "....kkgrrgkk....",
            ".....kkgokk.....",
            "......kkkk......",
            "................",
        ],
    ),
    # 1: Items (Classic Grandia/Lunar Leather Adventurer Satchel with Potion)
    (
        "items",
        [
            ".....kkkkkk.....",
            "....kooggook....",
            "...koggppggok...",
            "....kkbbbbkk....",
            "...kbbboobbbk...",
            "..kbboooooobbk..",
            ".kbbooggppgobkk.",
            ".kboogpwwpgobek.",
            ".kbooggppgoblek.",
            ".kbboooooobblek.",
            ".kbbbooooobbeek.",
            "..kbbboooobbbk..",
            "..kbbbbbbbbbbk..",
            "...kbbbbbbbbk...",
            "....kkkkkkkk....",
            "................",
        ],
    ),
    # 2: Equipment (Crossed Starwood Wand & Ranger Cloak Shield)
    (
        "equip",
        [
            "...........kkk..",
            "..........kccwk.",
            ".........kccwck.",
            "..kkkkk..kguuk..",
            ".keeeeek.kgok...",
            ".kelpplekgoK....".replace("K", "k"),
            "keelpppleok.....",
            "keeleeelek......",
            "keeeeoeek.......",
            "keeeogek........",
            ".keogek.........",
            "..kggk..........",
            ".kbbk...........",
            ".kbk............",
            "..k.............",
            "................",
        ],
    ),
    # 3: Spellbook (Wizard's Companion Open Grimoire with Glowing Rune)
    (
        "spells",
        [
            "................",
            "..kkkk....kkkk..",
            ".kppppk..kppppk.",
            "kppccppkkppggppk",
            "kpcpwcppppgpgppk",
            "kppccppkkppggppk",
            "kppppppkkppppppk",
            "kppuuppkkppoookk",
            "kppppppkkppppppk",
            "kppccppkkppggppk",
            "kppppppkkppppppk",
            "kboooooKKooooobk".replace("K", "k"),
            ".kbbbbkkkkbbbbk.",
            "..kkkk....kkkk..",
            "................",
            "................",
        ],
    ),
    # 4: Heart Locket (Golden Hearthglass Pendant with Glowing Rose Gem)
    (
        "locket",
        [
            "......kkkk......",
            ".....kgppgk.....",
            "......kggk......",
            "..kkkkkggkkkkk..",
            ".kgggppggppgggk.",
            "kggpprhhhhrrpggk",
            "kgprhhwwhhhhrpgk",
            "kgprhhwhhhhhrpgk",
            "kgprhhhhhhhhpgk.".replace("k.", "kk"),
            ".kgprhhhhhhrpgk.",
            "..kgprhhhhropk..",
            "...kgprhhrgpk...",
            "....kgprrgpk....",
            ".....kgppgk.....",
            "......kkkk......",
            "................",
        ],
    ),
    # 5: Bestiary (Tamed Familiar Compendium Tome with Golden Paw Emblem)
    (
        "bestiary",
        [
            "...kkkkkkkkkk...",
            "..kbbggggggbbk..",
            ".kboooooooooobk.",
            ".kboppgkkgppobk.",
            ".kbopkggkpgkobk.",
            ".kbooggkkggoobk.",
            ".kbooggggggoobk.",
            ".kboogpwwpgoobk.",
            ".kboogppppgoobk.",
            ".kbooggggggoobk.",
            ".kboooooooooobk.",
            ".kbbbbbbbbbbbbk.",
            "..kppppppppppk..",
            "..kbbbbbbbbbbk..",
            "...kkkkkkkkkk...",
            "................",
        ],
    ),
    # 6: Journal (Wax-Sealed Adventure Scroll & Feather Quill)
    (
        "quests",
        [
            "..........kkk...",
            "....kkkkkkpwk...",
            "...kppppppwwk...",
            "..kppoooookck...",
            "..kppppppkcck...",
            "..kppooookck....",
            "..kppppppkk.....",
            "..kppooooppk....",
            "..kpppppppk.....",
            "..kpporrppk.....",
            "..kpprhhrpk.....",
            "..kpporrppk.....",
            "...kppppppk.....",
            "....kkkkkk......",
            "................",
            "................",
        ],
    ),
    # 7: System (Antique Brass Compass & Settings Gear)
    (
        "system",
        [
            "......kkkk......",
            ".....kggggk.....",
            "..kkkgoooogkkk..",
            ".kgggoouuuoogggk",
            ".kgooucccccuoogk",
            "..kouccwrrccuok.",
            ".kgoocwwrrccoogk",
            ".kgoocrrwwccoogk",
            "..kouccrrwccuok.",
            ".kgooucccccuoogk",
            ".kgggoouuuoogggk",
            "..kkkgoooogkkk..",
            ".....kggggk.....",
            "......kkkk......",
            "................",
            "................",
        ],
    ),
    # 8: Emblem — Wand
    (
        "emblem_wand",
        [
            "..........kkk...",
            ".........kccwk..",
            "........kcwwwck.",
            "........kccwcck.",
            ".........kgggk..",
            "........kgppgk..",
            ".......kgoook...",
            "......kgoook....",
            ".....kgoook.....",
            "....kboook......",
            "...kboobk.......",
            "..kboobk........",
            ".kbbbbk.........",
            ".kbbbk..........",
            "..kkk...........",
            "................",
        ],
    ),
    # 9: Emblem — Cloak
    (
        "emblem_cloak",
        [
            ".....kkkkkk.....",
            "....kggppggk....",
            "...kgeeeeeegk...",
            "..kgeeelleeeek..",
            "..keellllleeeek.",
            ".keeellllleeeek.",
            ".keeeeelleeeeek.",
            ".keeeeeeeeeeeek.",
            ".keeeseeeeeseek.",
            ".keeeekeeekeeek.",
            ".keedekeeekdeek.",
            "..kddkeeeeekdk..",
            "..kddkeeeeekdk..",
            "...kk.kkkkk.kk..",
            "................",
            "................",
        ],
    ),
    # 10: Emblem — Charm Ring
    (
        "emblem_charm",
        [
            ".....kkkkkk.....",
            "....kccwwcck....",
            "...kccwwwwcck...",
            "....kcuuuuck....",
            "...kkggppggkk...",
            "..kggppggppggk..",
            ".kgppk....kppgk.",
            ".kgpk......kpgk.",
            ".kgpk......kpgk.",
            ".kgok......kogk.",
            ".kgook....koogk.",
            "..kgoookkooogk..",
            "...kgoooooogk...",
            "....kkkkkkkk....",
            "................",
            "................",
        ],
    ),
    # 11: Emblem — Glowing Heart Crystal
    (
        "emblem_heart",
        [
            "................",
            "..kkkk....kkkk..",
            ".krrrrk..krrrrk.",
            "krhhhhhkkhhhhhrk",
            "krhhwwhhhhhhhhrk",
            "krhhwphhhhhhhhrk",
            "krhhhhhhhhhhhhrk",
            ".krhhhhhhhhhhrk.",
            "..krhhhhhhhhrk..",
            "...krhhhhhhrk...",
            "....krhhhhrk....",
            ".....krhhrk.....",
            "......krrk......",
            ".......kk.......",
            "................",
            "................",
        ],
    ),
]

# 9 x 8x8 Grandia Textured Moss-Tapestry & Antique Brass 3D Bevel Frame Chrome Tiles
CHROME_8X8 = [
    # 0: Mottled Sage-Moss Tapestry Interior Fill
    [
        "mdmmmdms",
        "mmmsmmmd",
        "dmmmdmmm",
        "mmmdmmsm",
        "smdmmmmd",
        "mmmdmmms",
        "mdmmmsmm",
        "mmmsmdmm",
    ],
    # 1: Top Brass Bevel Border
    [
        "kkkkkkkk",
        "pppppppp",
        "gggggggg",
        "oooooooo",
        "bbbbbbbb",
        "kkkkkkkk",
        "mdmmmdms",
        "mmmsmmmd",
    ],
    # 2: Bottom Brass Bevel Border
    [
        "mdmmmdms",
        "mmmsmmmd",
        "kkkkkkkk",
        "pppppppp",
        "gggggggg",
        "oooooooo",
        "bbbbbbbb",
        "kkkkkkkk",
    ],
    # 3: Left Brass Bevel Border
    [
        "kpgobkmd",
        "kpgobkmm",
        "kpgobkdm",
        "kpgobkmm",
        "kpgobksm",
        "kpgobkmm",
        "kpgobkmd",
        "kpgobkmm",
    ],
    # 4: Right Brass Bevel Border
    [
        "mdkpgobk",
        "mmkpgobk",
        "dmkpgobk",
        "mmkpgobk",
        "smkpgobk",
        "mmkpgobk",
        "mdkpgobk",
        "mmkpgobk",
    ],
    # 5: Top-Left Ornate Brass Corner
    [
        "kkkkkkkk",
        "kppppppp",
        "kpgggggg",
        "kpgooooo",
        "kpgobbbb",
        "kpgobkkk",
        "kpgobkmd",
        "kpgobkmm",
    ],
    # 6: Top-Right Ornate Brass Corner
    [
        "kkkkkkkk",
        "pppppppk",
        "ggggggbk",
        "ooooobgk",
        "bbbbogpk",
        "kkkbogpk",
        "mdkpgobk",
        "mmkpgobk",
    ],
    # 7: Bottom-Left Ornate Brass Corner
    [
        "kpgobkmd",
        "kpgobkmm",
        "kpgobkkk",
        "kpgobppp",
        "kpgooggg",
        "kpgobooo",
        "kbbbbbbb",
        "kkkkkkkk",
    ],
    # 8: Bottom-Right Ornate Brass Corner
    [
        "mdkpgobk",
        "mmkpgobk",
        "kkkbogpk",
        "pppbogpk",
        "ggggogpk",
        "oooobgpk",
        "bbbbbbbk",
        "kkkkkkkk",
    ],
]


def parse_grid(rows, w, h):
    assert len(rows) == h, f"Expected {h} rows, got {len(rows)}"
    out = []
    for r in rows:
        assert len(r) == w, f"Expected width {w}, got {len(r)} in {r!r}"
        out.append([CHAR_TO_IDX[ch] for ch in r])
    return out


def encode_snes_4bpp(tile8):
    """Encode 8x8 pixel indices into 32 bytes SNES 4bpp planar format."""
    b = bytearray(32)
    for y in range(8):
        p0 = p1 = p2 = p3 = 0
        for x in range(8):
            c = tile8[y][x] & 15
            bit = 7 - x
            if c & 1: p0 |= (1 << bit)
            if c & 2: p1 |= (1 << bit)
            if c & 4: p2 |= (1 << bit)
            if c & 8: p3 |= (1 << bit)
        b[y * 2 + 0] = p0
        b[y * 2 + 1] = p1
        b[16 + y * 2 + 0] = p2
        b[16 + y * 2 + 1] = p3
    return bytes(b)


def encode_gen_4bpp(tile8):
    """Encode 8x8 pixel indices into 8 u32 words (big-endian nibble-packed Genesis VDP format)."""
    words = []
    for y in range(8):
        w = 0
        for x in range(8):
            w = (w << 4) | (tile8[y][x] & 15)
        words.append(w)
    return words


def rgb_to_bgr555(rgb):
    r = ((rgb >> 16) & 0xFF) >> 3
    g = ((rgb >> 8) & 0xFF) >> 3
    b = (rgb & 0xFF) >> 3
    return (b << 10) | (g << 5) | r


def rgb_to_bgr333(rgb):
    r = ((rgb >> 16) & 0xFF) >> 5
    g = ((rgb >> 8) & 0xFF) >> 5
    b = (rgb & 0xFF) >> 5
    return (b << 9) | (g << 5) | (r << 1)


def main():
    parsed_icons = [(name, parse_grid(rows, 16, 16)) for name, rows in ICONS_16X16]
    parsed_chrome = [parse_grid(rows, 8, 8) for rows in CHROME_8X8]

    # Build flat 8x8 tile list for SNES BG0 & Genesis WINDOW:
    # 0..47  = 12 icons x 4 sub-tiles (TL, TR, BL, BR), composited opaquely onto
    #          the mottled sage-moss fill (CHROME_8X8[0]) so SNES BG1 world terrain
    #          never bleeds through transparent index 0 behind the icons!
    # 48..56 = 9 chrome tiles (Fill, Top, Bot, Left, Right, TL, TR, BL, BR)
    moss_tile = parsed_chrome[0]
    all_tiles = []
    for _, grid in parsed_icons:
        for ty in (0, 8):
            for tx in (0, 8):
                sub = [
                    [
                        grid[ty + y][tx + x] if grid[ty + y][tx + x] != 0 else moss_tile[y][x]
                        for x in range(8)
                    ]
                    for y in range(8)
                ]
                all_tiles.append(sub)
    for ch in parsed_chrome:
        all_tiles.append(ch)

    assert len(all_tiles) == 57

    # 1. Emit engine/platform/menu_art_rom.h (for SDL2 & Genesis)
    rom_h_path = os.path.join(ROOT, "engine", "platform", "menu_art_rom.h")
    with open(rom_h_path, "w") as f:
        f.write("/* AUTO-GENERATED by engine/tools/bake_menu_art.py — DO NOT HAND-EDIT */\n")
        f.write("#ifndef HEARTH_MENU_ART_ROM_H\n#define HEARTH_MENU_ART_ROM_H\n\n")
        f.write("#if !defined(SGDK_GCC) && !defined(HEARTH_TARGET_SNES)\n#include <stdint.h>\n#endif\n\n")
        f.write("#define MENU_ART_ICON_COUNT   12u\n")
        f.write("#define MENU_ART_CHROME_BASE  48u\n")
        f.write("#define MENU_ART_TILE_COUNT   57u\n\n")

        f.write("static const uint32_t MENU_ART_PAL_RGB[16] = {\n    ")
        f.write(", ".join(f"0x{c:06X}u" for c in MENU_PALETTE))
        f.write("\n};\n\n")

        f.write("static const uint16_t MENU_ART_PAL_GEN[16] = {\n    ")
        f.write(", ".join(f"0x{rgb_to_bgr333(c):04X}u" for c in MENU_PALETTE))
        f.write("\n};\n\n")

        f.write("#if defined(SGDK_GCC)\n")
        f.write("static const uint32_t MENU_ART_GEN_TILES[57 * 8] = {\n")
        for idx, tile in enumerate(all_tiles):
            ws = encode_gen_4bpp(tile)
            f.write("    " + ", ".join(f"0x{w:08X}u" for w in ws) + ("," if idx < 56 else "") + "\n")
        f.write("};\n")
        f.write("#else\n")
        f.write("static const uint8_t MENU_ART_ICONS_16X16[12][256] = {\n")
        for idx, (name, grid) in enumerate(parsed_icons):
            flat = [px for row in grid for px in row]
            f.write(f"    {{ /* {idx}: {name} */\n")
            for r in range(16):
                seg = flat[r * 16 : (r + 1) * 16]
                f.write("        " + ", ".join(f"{v:2d}u" for v in seg) + ("," if r < 15 else "") + "\n")
            f.write("    }" + ("," if idx < len(parsed_icons) - 1 else "") + "\n")
        f.write("};\n")
        f.write("#endif\n\n")
        f.write("#endif /* HEARTH_MENU_ART_ROM_H */\n")

    # 2. Emit engine/platform/menu_art_snes.asm (for SNES PVSnesLib)
    snes_asm_path = os.path.join(ROOT, "engine", "platform", "menu_art_snes.asm")
    with open(snes_asm_path, "w") as f:
        f.write("; AUTO-GENERATED by engine/tools/bake_menu_art.py — DO NOT HAND-EDIT\n")
        f.write("; Appended after cinema_cg_snes.asm (which includes hdr.asm) into data.asm\n\n")
        f.write('.section ".rodata_menu_art" superfree\n\n')
        f.write("snes_menu_art_tiles:\n")
        for idx, tile in enumerate(all_tiles):
            raw = encode_snes_4bpp(tile)
            for off in range(0, 32, 16):
                chunk = raw[off : off + 16]
                f.write("    .db " + ", ".join(f"${b:02x}" for b in chunk) + "\n")
        f.write("snes_menu_art_tiles_end:\n\n")
        f.write("snes_menu_art_pal:\n")
        pwords = [rgb_to_bgr555(c) for c in MENU_PALETTE]
        f.write("    .dw " + ", ".join(f"${w:04x}" for w in pwords[:8]) + "\n")
        f.write("    .dw " + ", ".join(f"${w:04x}" for w in pwords[8:]) + "\n")
        f.write(".ends\n")

    # 3. Emit src/host/menuArtData.ts (for Web React Grandia/Lunar Menu)
    ts_path = os.path.join(ROOT, "src", "host", "menuArtData.ts")
    with open(ts_path, "w") as f:
        f.write("// AUTO-GENERATED by engine/tools/bake_menu_art.py — DO NOT HAND-EDIT\n")
        f.write("export const MENU_ART_PALETTE: readonly string[] = [\n  ")
        f.write(", ".join(f"'#{c:06X}'" for c in MENU_PALETTE))
        f.write(",\n];\n\n")
        f.write("export const MENU_ART_ICONS: readonly (readonly number[])[] = [\n")
        for idx, (name, grid) in enumerate(parsed_icons):
            flat = [px for row in grid for px in row]
            f.write(f"  // {idx}: {name}\n  [")
            f.write(",".join(str(v) for v in flat))
            f.write("],\n")
        f.write("];\n")

    print(f"Baked 57 Grandia x Lunar menu tiles ({57 * 32} bytes) -> {rom_h_path}, {snes_asm_path}, {ts_path}")


if __name__ == "__main__":
    main()
