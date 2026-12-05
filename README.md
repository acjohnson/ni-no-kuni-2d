# Project Hearth (`v0.6.0`)

A cozy, heartfelt 16-bit fantasy JRPG inspired by the golden era of console RPGs and storybook adventures. Step into the autumn mountain town of **Alderbrook**, cross through a swirling portal into the magical realm of **Evertale**, and journey across two intertwined worlds—playable natively on **Desktop (Linux / macOS / Windows)**, in your **Browser**, and on real **Super Nintendo (SNES)** and **Sega Genesis** hardware.

<p align="center">
  <img src="docs/screenshots/01_title_screen.png" alt="Project Hearth Title Screen" width="640" />
</p>

---

## Current Status & Screenshots

### Native Desktop (`320×224`, SDL2 Software PPU)

All screenshots below are captured directly from the current `v0.6.0` engine (`2×` nearest-neighbor upscale).

| Illustrated Story Cinema | Story Dialogue & Portraits |
| :---: | :---: |
| ![Illustrated Story Cinema](docs/screenshots/06_illustrated_cinema.png) | ![Story Dialogue & Portraits](docs/screenshots/03_dialogue_portrait.png) |
| *Hand-painted opening storybook CGs with animated leaves & captions.* | *Cozy interiors, bytecode cutscenes, and dedicated character portraits.* |

| Alderbrook Village Exploration | Turn-Based Familiar Combat |
| :---: | :---: |
| ![Alderbrook Village Exploration](docs/screenshots/02_alderbrook_town.png) | ![Turn-Based Familiar Combat](docs/screenshots/04_turn_based_battle.png) |
| *Fluid 8-way movement, bouncing companion Pip, bridges, and dynamic time-of-day.* | *Timed hits, parry counters, Lock Break weaknesses, Spirit Limit Break, and free Familiar hot-swap.* |

| 8-Tab In-Game Menu |
| :---: |
| ![8-Tab In-Game Menu](docs/screenshots/05_pause_menu.png) |
| *Party & Familiar portraits, items, Rowan equipment, spellbook, Heart Locket, bestiary, quests, and system options.* |

### Retro Console Builds (SNES & Sega Genesis)

Captured directly from compiled `v0.6.0` ROMs running on **Snes9x** (`build/snes/hearth.sfc`, `256×224` Mode 1 PPU) and **PicoDrive** (`build/genesis/hearth.bin`, `320×224` VDP H40).

| Super Nintendo (`256×224` Mode 1) | Sega Genesis (`320×224` VDP) |
| :---: | :---: |
| ![SNES Title Screen](docs/screenshots/snes_title.png) | ![Sega Genesis Title Screen](docs/screenshots/genesis_title.png) |
| *SNES Title Screen — Split-world key art, animated crest reveal & 4-option menu.* | *Sega Genesis Title Screen — Full 320×224 H40 key art, palette effects & menu.* |
| ![SNES Desert Boss Battle](docs/screenshots/snes_battle.png) | ![Sega Genesis Desert Boss Battle](docs/screenshots/genesis_battle.png) |
| *SNES Battle — Desert Titan: Giant Sandworm in Sands of Babana (SPC700 audio).* | *Sega Genesis Battle — Desert Titan: Giant Sandworm (YM2612 FM + PSG audio).* |
| ![SNES Evertale Exploration](docs/screenshots/snes_evertale.png) | ![Sega Genesis World Atlas](docs/screenshots/genesis_atlas.png) |
| *SNES Overworld — Streaming Evertale globe exploration in Emerald Heartland.* | *Sega Genesis World Atlas — 7-continent fast-travel map & vessel selector.* |

---

## Highlights & Features

- **A Tale of Two Worlds:** Begin your journey in the quiet autumn valley of **Alderbrook** before following your lantern-bearing companion **Mido** into **Evertale**—a vibrant fantasy realm of sunlit meadows, bustling port towns, whispering forests, haunted swamps, and sun-scorched deserts.
- **Active Turn-Based Combat & Familiars:** Classic 16-bit battles with a hands-on twist. Land **Timed Hits** for bonus damage, **Parry** incoming strikes, shatter enemy **Elemental Locks** to cancel devastating spells, unleash **Spirit Limit Breaks**, and **hot-swap Familiars** like *Bramblekit* and *Emberfox* on the fly with zero turn penalty.
- **Epic Bosses & Roaming Monsters:** Face memorable guardians like the **Briar Warden**, **King Muckmaw**, the **Giant Sandworm**, and **Lord Ironfang**, or dodge and engage creatures roaming across land and sea.
- **Sail, Soar & Explore a Massive Seamless Globe:** Roam an impressively sized, wrap-around **512×384 toroidal globe** (nearly 200,000 seamless tiles) spanning seven distinct continents on the **Evertale World Atlas**—streamed live even on real 16-bit SNES and Genesis hardware. Unlock new ways to travel—from **Foot** and **Raft** to **Sailing Ship**, **Hot-Air Balloon**, and **Airship**—while watching the world shift organically from golden sunrise to starlit night.
- **The Heart Locket & Cozy Side Activities:** Mend brokenhearted townsfolk by gathering and sharing **Virtues** with your **Heart Locket**, take on local errands and side quests, gear up at village shops, reel in catches along mountain creeks in the **Fishing** minigame, and fill out your illustrated **Bestiary**.
- **Storybook Art & Classic 16-Bit Music:** Hand-painted illustrated cutscenes, expressive character portraits, an animated crest title sequence, and a full original soundtrack arranged natively for every platform—including real **SNES SPC700** and **Sega Genesis FM + PSG** sound chips.
- **Play Anywhere—Even on 1990s Consoles:** Powered by a single portable C core, the exact same adventure runs natively on modern PCs, right in the browser, and as authentic playable ROMs on **Super Nintendo** and **Sega Genesis** hardware (with 3-slot persistent saves).

---

## Multi-Platform Targets

| Target | Resolution | Video Pipeline | Audio Engine | Build Command | Artifact |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **Native Desktop** | `320×224` / `256×224` | Pure SDL2 software PPU + optional CRT scanlines | Built-in C99 wavetable PCM synth | `make` / `make windows` | `build/<os>/hearth` |
| **Sega Genesis** | `320×224` | SGDK VDP (`BG_A`/`BG_B`/`WINDOW`), Hardware SAT, H-Int raster splits | 6-Ch YM2612 Stereo FM + SN76489 PSG | `make genesis` | `build/genesis/hearth.bin` |
| **Super Nintendo** | `256×224` | PVSnesLib Mode 1 / Mode 7 PPU + FastROM DMA | SPC700 BRR soundbank (`gen_snes_audio.c`) | `make snes` | `build/snes/hearth.sfc` |
| **Web Studio** | `320×224` / `256×224` | Freestanding `wasm32` core + HTML5 Canvas PPU + React 19 UI | Web Audio synth | `make web` / `make web-run` | `dist/` + `public/hearth_core.wasm` |

---

## Quick Start & Build Commands

### Prerequisites (Ubuntu / Debian)
```bash
make deps-ubuntu   # Installs build-essential, libsdl2-dev, pkg-config, curl, unzip, mingw-w64
```

### Build & Run
```bash
# Native Desktop (Linux / macOS)
make run

# Cross-compile Windows x64 (auto-fetches MinGW SDL2 into .toolchains/)
make windows

# Sega Genesis ROM (uses Docker SGDK v2.11 or local $GDK)
make genesis

# Super Nintendo ROM (auto-fetches PVSnesLib into .toolchains/pvsneslib/)
make snes

# WebAssembly Core + Browser Dev Server (http://localhost:5173; override with WEB_PORT=3000)
make web-run

# Production Web Bundle
make web

# Story-Only Release Build (disables Designer / Explore Evertale sandbox)
make DESIGNER_MODE=0
```

> See [`README_NATIVE.md`](README_NATIVE.md) for detailed OS setup notes and hotkeys.

---

## Testing & Verification

```bash
# Unified fast verification suite:
#   1. Strict ANSI C89 & C99 core tests (sizeof(HearthState) < 32 KB, gameplay, saves, combat)
#   2. SNES audio & Impulse Tracker soundbank verification
#   3. 7-pass World, Autotile, Collision, Portal, Seam & Console Hardware Audit
#   4. WASM build, WASM <-> TypeScript ABI parity, tsc --noEmit, and Node WASM smoke check
make test

# Full multi-platform release verification (Desktop + SNES + Genesis + Web + headless libretro smoke tests)
make test-full

# Individual suites
make core-test
make map-audit
make web-lint
make console-test   # Pass REQUIRE_CORES=1 to fail if libretro snes9x/picodrive cores are absent
```

---

## Architecture

```text
engine/
├── core/                  # Pure ANSI C89/C99 deterministic 60Hz simulation (zero OS/alloc/float)
│   ├── hearth_types.h     # 16.8 fixed-point math, PAD_* bitmasks, enums & PPU packet structs
│   ├── hearth_prng.h      # Deterministic 16-bit Galois LFSR PRNG
│   ├── hearth_data.h/.c   # Palettes, 64 BG1 tiles, 29 zone builders, 512x384 globe streamer, scripts
│   └── hearth_core.h/.c   # HearthState (10,264 B) & hearth_step_60hz() -> HearthPpuPacket
├── platform/              # Thin OS & retro hardware renderers, audio drivers, baked ROM tables
│   ├── sdl2_main.c        # Native Linux/macOS/Windows host (pure SDL2 + software PPU + PCM synth)
│   ├── genesis_main.c     # Sega Genesis host (SGDK VDP, Hardware SAT, H-Int effects)
│   ├── genesis_audio.h    # 6-channel YM2612 stereo FM + SN76489 PSG music & SFX engine
│   ├── snes_main.c        # SNES host (PVSnesLib Mode 1/7 PPU, SPC700 BRR audio)
│   ├── wasm_bridge.c      # Freestanding wasm32 bridge -> public/hearth_core.wasm
│   └── headless_test.c    # Zero-dependency C89/C99 core test suite
└── tools/                 # Python & C asset bakers, SNES .it audio generator, 7-pass map auditor
src/
├── core/types.ts          # C99-mirrored TypeScript types & constants (zero DOM/React)
├── host/                  # Browser host: wasmEngine.ts, ppuRenderer.ts, inputAdapter.ts, synthAudio.ts
├── components/            # React 19 + Tailwind v4 studio overlays & modals
└── App.tsx                # Loads /hearth_core.wasm and drives the 60Hz Canvas PPU loop
docs/
└── screenshots/           # Current v0.6.0 pixel-perfect captures
```

Every platform host feeds a 12-bit gamepad bitmask (`PAD_UP`..`PAD_SELECT`) into `hearth_step_60hz(&state, pad)` at 60 Hz and renders the returned `HearthPpuPacket` using its native video and audio hardware.

---

## Controls

| Action | Keyboard | Gamepad |
| :--- | :--- | :--- |
| Move (8-way + corner slide) | `WASD` / `Arrow Keys` | D-Pad / Left Stick |
| Confirm / Interact / Timed Hit / Parry | `Space` / `Z` / `Enter` | `A` / `B` (South) |
| Dash / Cancel | `Shift` / `X` | `B` / `A` (East) |
| Pause / 8-Tab In-Game Menu | `Esc` / `I` / `Tab` | `Start` / `X` |
| World Atlas Map | `M` | `Select` |
| Hot-Swap Familiar (Free Action in Battle) | `Q` / `E` or `[` / `]` | `L` / `R` |
| Toggle PPU Aspect (`320×224` / `256×224`) | `F1` | — |
| Toggle CRT Scanlines / Mute / Fullscreen | `F2` / `F7` / `F11` | — |

---

## Asset Pipeline

Source art, tilesets, battle backgrounds, cinema CGs, and hero sprites are compiled into synchronized ROM/C/TypeScript tables across all four targets via `engine/tools/`:

- `python3 engine/tools/bake_chrono_tileset.py` — Terrain tilesets & palettes (C, SNES ASM, TS)
- `python3 engine/tools/bake_battle_bgs.py` — 12-biome battle backgrounds
- `python3 engine/tools/bake_cinema_cg.py` — Illustrated story CGs, portraits, and split-layer Title art
- `cc -std=c99 -O2 -Iengine/core engine/tools/bake_rowan_rom.c -o /tmp/bake_rowan_rom && /tmp/bake_rowan_rom` — Hero sprite sheets for SNES & Genesis

See [`AGENTS.md`](AGENTS.md) for full engineering conventions, hardware budgets, and release workflows.
