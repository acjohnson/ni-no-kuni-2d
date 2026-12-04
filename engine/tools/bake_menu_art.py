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
# Matches warm antique brass, sunlit parchment, mottled sage-moss, ruby/rose heart, azure crystal, oak brown.
# Indices 1..4 are tuned to give 4 distinct 9-bit Genesis BGR333 sage-moss shades for the embossed watermark.
MENU_PALETTE = [
    0x000000,  # 0: Transparent
    0x18281A,  # 1: Deep Pine Ink / Outline / Subtle Emboss Groove (Gen 0x0020)
    0x2C4630,  # 2: Rich Sage-Moss Base (Gen 0x0242)
    0x3A5E42,  # 3: Soft Raised Sage Logo Fill (Gen 0x0462)
    0x4E7252,  # 4: Sunlit Sage Emboss Highlight Rim (Gen 0x0464)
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

# Dedicated 4-color 2bpp SNES BG2 Embossed Sage-Moss Watermark Palette (15-bit BGR555)
SNES_WM_PALETTE = [
    0x2E4532,  # 0: Rich Sage-Moss Tapestry Base (also CGRAM 0 backdrop)
    0x203324,  # 1: Subtle Carved Emboss Shadow Groove
    0x38553D,  # 2: Soft Raised Embossed Logo Fill
    0x4B6F50,  # 3: Crisp Sunlit Emboss Highlight Rim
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

# 9 x 8x8 Grandia Antique Brass 3D Bevel Frame Chrome Tiles (transparent inner edges so
# the hardware-scrolling diagonal "PROJECT HEARTH" watermark glides smoothly underneath!)
CHROME_8X8 = [
    # 0: Transparent Interior Fill (lets scrolling diagonal watermark show seamlessly!)
    [
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
    ],
    # 1: Top Brass Bevel Border
    [
        "kkkkkkkk",
        "pppppppp",
        "gggggggg",
        "oooooooo",
        "bbbbbbbb",
        "kkkkkkkk",
        "........",
        "........",
    ],
    # 2: Bottom Brass Bevel Border
    [
        "........",
        "........",
        "kkkkkkkk",
        "pppppppp",
        "gggggggg",
        "oooooooo",
        "bbbbbbbb",
        "kkkkkkkk",
    ],
    # 3: Left Brass Bevel Border
    [
        "kpgobk..",
        "kpgobk..",
        "kpgobk..",
        "kpgobk..",
        "kpgobk..",
        "kpgobk..",
        "kpgobk..",
        "kpgobk..",
    ],
    # 4: Right Brass Bevel Border
    [
        "..kpgobk",
        "..kpgobk",
        "..kpgobk",
        "..kpgobk",
        "..kpgobk",
        "..kpgobk",
        "..kpgobk",
        "..kpgobk",
    ],
    # 5: Top-Left Ornate Brass Corner
    [
        "kkkkkkkk",
        "kppppppp",
        "kpgggggg",
        "kpgooooo",
        "kpgobbbb",
        "kpgobkkk",
        "kpgobk..",
        "kpgobk..",
    ],
    # 6: Top-Right Ornate Brass Corner
    [
        "kkkkkkkk",
        "pppppppk",
        "ggggggbk",
        "ooooobgk",
        "bbbbogpk",
        "kkkbogpk",
        "..kpgobk",
        "..kpgobk",
    ],
    # 7: Bottom-Left Ornate Brass Corner
    [
        "kpgobk..",
        "kpgobk..",
        "kpgobkkk",
        "kpgobppp",
        "kpgooggg",
        "kpgobooo",
        "kbbbbbbb",
        "kkkkkkkk",
    ],
    # 8: Bottom-Right Ornate Brass Corner
    [
        "..kpgobk",
        "..kpgobk",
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


def encode_snes_2bpp(tile8):
    """Encode 8x8 pixel indices (0..3) into 16 bytes SNES 2bpp planar format (for BG2)."""
    b = bytearray(16)
    for y in range(8):
        p0 = p1 = 0
        for x in range(8):
            c = tile8[y][x] & 3
            bit = 7 - x
            if c & 1: p0 |= (1 << bit)
            if c & 2: p1 |= (1 << bit)
        b[y * 2 + 0] = p0
        b[y * 2 + 1] = p1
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


def bake_diagonal_watermark():
    """
    Pre-bake a 4x-supersampled (512x256 -> 128x64 half-brick -> 128x128 seamless toroidal)
    diagonally-tilted embossed "PROJECT HEARTH" + Hearth Crest watermark wallpaper!
    Returns:
      - wm_tiles_2bpp: list of unique 8x8 tiles with indices 0..3 (0=base, 1=shadow, 2=fill, 3=highlight)
      - wm_map_16x8:   128 tile indices (16 cols x 8 rows); rows 8..15 wrap via (col + 8) & 15!
    """
    import subprocess
    import tempfile

    FONT_PATH = "/usr/share/fonts/truetype/dejavu/DejaVuSerif-Bold.ttf"
    W, H = 128, 64
    SCALE = 4
    SW, SH = W * SCALE, H * SCALE  # 512 x 256

    # Render a single crisp rotated "PROJECT HEARTH" serif crest badge on a 512x256 supersampled canvas,
    # then composite toroidally across all brick-staggered lattice neighbors (128,0) and (64,64) so
    # edges wrap with 100.00% mathematical perfection!
    with tempfile.TemporaryDirectory() as tmpd:
        stamp_png = os.path.join(tmpd, "stamp.png")
        torus_raw = os.path.join(tmpd, "torus.gray")

        # 1. Draw the crisp 4x supersampled "PROJECT HEARTH" emblem + filigree rule + diamond stars
        #    onto a transparent 640x320 canvas and rotate by -18 degrees with Lanczos filtering.
        cmd_stamp = [
            "convert", "-size", "640x320", "xc:black",
            "-fill", "white", "-stroke", "none",
            "-font", FONT_PATH, "-gravity", "Center",
            # Small tracked "PROJECT" above
            "-pointsize", "42", "-kerning", "10",
            "-annotate", "+0-44", "PROJECT",
            # Grand bold "HEARTH" centerpiece
            "-pointsize", "82", "-kerning", "4",
            "-annotate", "+0+24", "HEARTH",
            # Subtle storybook crest rule + twin diamonds under HEARTH
            "-draw", "rectangle 152,226 488,233",
            "-draw", "polygon 124,229 134,219 144,229 134,239",
            "-draw", "polygon 496,229 506,219 516,229 506,239",
            # Subtle twin diamonds flanking PROJECT
            "-draw", "polygon 160,116 170,106 180,116 170,126",
            "-draw", "polygon 460,116 470,106 480,116 470,126",
            "-background", "black", "-filter", "Lanczos",
            "-distort", "SRT", "-18",
            "-gravity", "Center", "-crop", "640x320+0+0", "+repage",
            stamp_png,
        ]
        subprocess.run(cmd_stamp, check=True)

        # 2. Composite toroidally on the brick-staggered lattice v1=(512,0), v2=(256,256)
        #    using Screen/Lighten blend onto a 512x256 grayscale heightmap, then Lanczos downsample to 128x64!
        cmd_torus = ["convert", "-size", f"{SW}x{SH}", "xc:black"]
        # Stamp center in 512x256 is (256, 128); stamp image is 640x320 (offset -64, -32)
        for ky in (-1, 0, 1):
            for kx in (-1, 0, 1):
                ox = kx * SW + ky * (SW // 2) + (SW - 640) // 2
                oy = ky * SH + (SH - 320) // 2
                geom = f"{ox:+d}{oy:+d}"
                cmd_torus += [stamp_png, "-geometry", geom, "-compose", "Lighten", "-composite"]
        cmd_torus += [
            "-filter", "Lanczos", "-resize", f"{W}x{H}!",
            "-colorspace", "Gray", "-depth", "8",
            f"gray:{torus_raw}",
        ]
        subprocess.run(cmd_torus, check=True)

        with open(torus_raw, "rb") as rf:
            gray = rf.read()
        assert len(gray) == W * H, f"Expected {W * H} gray bytes, got {len(gray)}"

    # Convert grayscale mask (0..255) into a 4-shade embossed 3D relief grid (128x64):
    #   0 = Base Sage-Moss
    #   1 = Carved Shadow Groove (1px below-right of raised strokes)
    #   2 = Soft Raised Logo Body
    #   3 = Crisp Lit Emboss Highlight Rim (top-left edge of raised strokes)
    def sample(x, y):
        # Toroidal brick-staggered wrap: shifting y by +/-64 shifts x by +/-64!
        wy = y
        wx = x
        while wy < 0:
            wy += H
            wx -= W // 2
        while wy >= H:
            wy -= H
            wx += W // 2
        wx %= W
        return gray[wy * W + wx] / 255.0

    grid = [[0] * W for _ in range(H)]
    for y in range(H):
        for x in range(W):
            c = sample(x, y)
            tl = sample(x - 1, y - 1)
            br = sample(x + 1, y + 1)
            # Directional emboss bevel from top-left light source
            bevel = (c - br) * 0.65 + (tl - c) * -0.45
            if c >= 0.46:
                if tl < 0.34 or (c - tl) > 0.24:
                    grid[y][x] = 3  # Crisp top-left highlight bevel
                elif br < 0.30 and (c - br) > 0.26:
                    grid[y][x] = 1  # Subtle bottom-right inner bevel shade
                else:
                    grid[y][x] = 2  # Raised satin letter fill
            elif tl >= 0.44:
                grid[y][x] = 1  # Crisp 1px carved drop-shadow groove below-right
            elif c >= 0.24 and bevel > 0.08:
                grid[y][x] = 3  # Soft anti-aliased serif highlight tip
            elif c >= 0.26:
                grid[y][x] = 2  # Soft anti-aliased serif shoulder
            else:
                grid[y][x] = 0  # Clean sage-moss tapestry base

    # Slice into 16x8 = 128 tiles and deduplicate exact matches (tile 0 is guaranteed solid base 0)
    solid_zero = tuple([0] * 64)
    tile_to_id = {solid_zero: 0}
    wm_tiles = [[[0] * 8 for _ in range(8)]]
    wm_map = []
    for ty in range(H // 8):
        for tx in range(W // 8):
            sub = [[grid[ty * 8 + py][tx * 8 + px] for px in range(8)] for py in range(8)]
            key = tuple(v for row in sub for v in row)
            tid = tile_to_id.get(key)
            if tid is None:
                tid = len(wm_tiles)
                tile_to_id[key] = tid
                wm_tiles.append(sub)
            wm_map.append(tid)

    assert len(wm_tiles) <= 128, f"Watermark tile count {len(wm_tiles)} exceeds 128!"
    return wm_tiles, wm_map, grid


def main():
    parsed_icons = [(name, parse_grid(rows, 16, 16)) for name, rows in ICONS_16X16]
    parsed_chrome = [parse_grid(rows, 8, 8) for rows in CHROME_8X8]

    # Build flat 8x8 tile list for SNES BG0 & Genesis BG_A:
    # 0..47  = 12 icons x 4 sub-tiles (TL, TR, BL, BR) with TRANSPARENT index 0 exterior
    #          so the diagonally scrolling "PROJECT HEARTH" wallpaper glides cleanly behind them!
    # 48..56 = 9 chrome tiles (Transparent Fill, Top, Bot, Left, Right, TL, TR, BL, BR)
    all_tiles = []
    for _, grid in parsed_icons:
        for ty in (0, 8):
            for tx in (0, 8):
                sub = [
                    [grid[ty + y][tx + x] for x in range(8)]
                    for y in range(8)
                ]
                all_tiles.append(sub)
    for ch in parsed_chrome:
        all_tiles.append(ch)

    assert len(all_tiles) == 57

    # Bake the seamless 128x128 (brick-staggered 16x8) diagonal "PROJECT HEARTH" embossed watermark!
    wm_tiles_2bpp, wm_map_16x8, _wm_grid = bake_diagonal_watermark()
    # Map 2bpp watermark shades (0=base, 1=shadow, 2=fill, 3=highlight) -> Genesis MENU_PALETTE indices:
    #   0 -> 2 (Rich Sage-Moss Base, 0x0242)
    #   1 -> 1 (Deep Pine Carved Groove, 0x0020)
    #   2 -> 2 (Clean Embossed Relief Interior, 0x0242 — zero 9-bit teal cast!)
    #   3 -> 4 (Sunlit Sage Emboss Highlight Rim, 0x0464)
    GEN_WM_MAP = (2, 1, 2, 4)
    wm_tiles_gen = [
        [[GEN_WM_MAP[px] for px in row] for row in tile]
        for tile in wm_tiles_2bpp
    ]
    wm_count = len(wm_tiles_2bpp)

    # 1. Emit engine/platform/menu_art_rom.h (for SDL2 & Genesis)
    rom_h_path = os.path.join(ROOT, "engine", "platform", "menu_art_rom.h")
    with open(rom_h_path, "w") as f:
        f.write("/* AUTO-GENERATED by engine/tools/bake_menu_art.py — DO NOT HAND-EDIT */\n")
        f.write("#ifndef HEARTH_MENU_ART_ROM_H\n#define HEARTH_MENU_ART_ROM_H\n\n")
        f.write("#if !defined(SGDK_GCC) && !defined(HEARTH_TARGET_SNES)\n#include <stdint.h>\n#endif\n\n")
        f.write("#define MENU_ART_ICON_COUNT   12u\n")
        f.write("#define MENU_ART_CHROME_BASE  48u\n")
        f.write("#define MENU_ART_TILE_COUNT   57u\n")
        f.write(f"#define MENU_WM_TILE_COUNT    {wm_count}u\n")
        f.write(f"#define MENU_WM_SNES_BYTES    {wm_count * 16}u\n")
        f.write("#define MENU_WM_MAP_W         16u\n")
        f.write("#define MENU_WM_MAP_H         8u\n\n")

        f.write("#if !defined(HEARTH_TARGET_SNES)\n")
        f.write("static const uint32_t MENU_ART_PAL_RGB[16] = {\n    ")
        f.write(", ".join(f"0x{c:06X}u" for c in MENU_PALETTE))
        f.write("\n};\n\n")

        f.write("static const uint16_t MENU_ART_PAL_GEN[16] = {\n    ")
        f.write(", ".join(f"0x{rgb_to_bgr333(c):04X}u" for c in MENU_PALETTE))
        f.write("\n};\n")
        f.write("#endif\n\n")

        f.write("/* 16x8 brick-staggered seamless 128x128 diagonal PROJECT HEARTH watermark tilemap */\n")
        f.write("static const uint8_t MENU_WM_MAP[128] = {\n")
        for r in range(8):
            seg = wm_map_16x8[r * 16 : (r + 1) * 16]
            f.write("    " + ", ".join(f"{v:3d}u" for v in seg) + ("," if r < 7 else "") + "\n")
        f.write("};\n\n")

        f.write("#if defined(SGDK_GCC)\n")
        f.write("static const uint32_t MENU_ART_GEN_TILES[57 * 8] = {\n")
        for idx, tile in enumerate(all_tiles):
            ws = encode_gen_4bpp(tile)
            f.write("    " + ", ".join(f"0x{w:08X}u" for w in ws) + ("," if idx < 56 else "") + "\n")
        f.write("};\n\n")

        f.write(f"static const uint32_t MENU_WM_GEN_TILES[{wm_count} * 8] = {{\n")
        for idx, tile in enumerate(wm_tiles_gen):
            ws = encode_gen_4bpp(tile)
            f.write("    " + ", ".join(f"0x{w:08X}u" for w in ws) + ("," if idx < wm_count - 1 else "") + "\n")
        f.write("};\n")
        f.write("#elif !defined(HEARTH_TARGET_SNES)\n")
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
        f.write("    .dw " + ", ".join(f"${w:04x}" for w in pwords[8:]) + "\n\n")
        f.write(f"; {wm_count} deduplicated 2bpp 8x8 tiles for SNES BG2 scrolling diagonal PROJECT HEARTH watermark\n")
        f.write("snes_menu_wm_tiles:\n")
        for idx, tile in enumerate(wm_tiles_2bpp):
            raw = encode_snes_2bpp(tile)
            f.write("    .db " + ", ".join(f"${b:02x}" for b in raw) + "\n")
        f.write("snes_menu_wm_tiles_end:\n\n")
        f.write("snes_menu_wm_pal:\n")
        wm_pwords = [rgb_to_bgr555(c) for c in SNES_WM_PALETTE]
        f.write("    .dw " + ", ".join(f"${w:04x}" for w in wm_pwords) + "\n")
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

    print(
        f"Baked 57 menu tiles ({57 * 32}B) + {wm_count} diagonal PROJECT HEARTH watermark tiles "
        f"(SNES 2bpp {wm_count * 16}B / Genesis 4bpp {wm_count * 32}B) -> {rom_h_path}, {snes_asm_path}, {ts_path}"
    )


if __name__ == "__main__":
    main()
