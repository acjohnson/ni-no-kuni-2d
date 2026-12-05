# Project Hearth (`v0.6.0`)

A handcrafted 16-bit fantasy JRPG built around a single portable, zero-allocation **ANSI C89/C99** deterministic simulation core (`engine/core/`) that compiles natively to **Super Nintendo (SNES)**, **Sega Genesis / Mega Drive**, **Native Desktop (Linux / macOS / Windows via SDL2)**, and **WebAssembly + React** in the browser.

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

- **Single Portable Core (`10,264` bytes RAM):** Strict ANSI C89 + C99 simulation with zero heap allocation, zero floating-point math (`16.8` fixed-point), and deterministic 16-bit Galois LFSR PRNG—fitting comfortably inside Genesis 64 KB RAM and SNES 128 KB WRAM.
- **Dual-World Story & Exploration:**
  - **29 Local Zones** across Alderbrook, Rowan's Cottage, Whispering Woods, Briarmire Swamp, Windmill Hamlet, Whiskerburgh, Sunken Sewers, Sunhill Market, and 8 enterable buildings.
  - **512×384 Toroidal Evertale Globe** spanning 7 continents with 112 roaming land/sea monsters, progressive travel tiers (Foot, Raft, Ship, Balloon, Airship), and an interactive World Atlas—streamed procedurally from ROM with zero extra map RAM.
  - **1,024-Step Outdoor Time-of-Day** color grading synchronized across Native PC, Web, SNES BGR555, and Genesis BGR333 palettes.
- **Tactical 16-Bit Combat & Minigames:**
  - Turn-based JRPG combat across **12 context-aware battle biomes** with Sea of Stars-inspired **Timed Hits**, **Parry Counters**, **Lock Break** elemental seals, **Spirit Limit Breaks**, boss encounters (Briar Warden, King Muckmaw, Lord Ironfang), and instant Familiar hot-swapping.
  - **8-Tab Pause Menu** (Party, Items, Equipment, Spellbook, Heart Locket, Bestiary, Quests, System), **3-Slot Persistent Save/Load** with checksum verification, shops, 6 side quests, and timed-reel fishing.
- **Cinematic Presentation & Hardware Audio:**
  - Animated Rayearth-inspired crest fly-in title sequence with flash reveal and custom orchestral audio across all four targets.
  - Hand-painted pixel-art cinema plates, Mode 7 / software-affine portal vortex, and native music & SFX drivers for **SNES SPC700 (BRR / `.it`)**, **Sega Genesis YM2612 6-Ch FM + SN76489 PSG**, **SDL2 PCM Synth**, and **Web Audio**.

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
