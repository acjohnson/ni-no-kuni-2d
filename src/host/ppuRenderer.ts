/**
 * Project Hearth — Software Virtual PPU Renderer (320x224 Genesis / 256x224 SNES)
 *
 * Thin replaceable host renderer that consumes a pure PpuFramePacket from
 * HearthEngine and draws crisp nearest-neighbor 16-bit layers onto the canvas.
 */

import {
  BattleBiome,
  BattleEnemyState,
  DIR_DOWN,
  DIR_LEFT,
  DIR_RIGHT,
  DIR_UP,
  FP_ONE,
  LockKind,
  MAP_H,
  MAP_W,
  OamSprite,
  PartyMemberState,
  PpuFramePacket,
  T_FIREPLACE,
  T_LANTERN_POST,
  T_MTN_SKY,
  TILE_SIZE,
  VIEW_TILE_H,
  VIEW_TILE_W,
  WorldMapData,
} from '../core/types';
import {
  BATTLE_BG_ASSETS,
  BATTLE_BG_H,
  BATTLE_BG_TH,
  BATTLE_BG_TW,
  BATTLE_BG_W,
} from './battleBgData';
import { getLocalTileFlags, resolveChronoMeta } from './chronoTilesetData';
import { PixelAtlas } from './pixelAtlas';

export class SoftwarePpuRenderer {
  private scratchCanvas: HTMLCanvasElement;
  private scratchCtx: CanvasRenderingContext2D;
  private darkCanvas: HTMLCanvasElement;
  private darkCtx: CanvasRenderingContext2D;
  private battleBgCanvas: HTMLCanvasElement;
  private battleBgCtx: CanvasRenderingContext2D;
  private battleBgKey = '';

  constructor() {
    this.scratchCanvas = document.createElement('canvas');
    this.scratchCanvas.width = 48;
    this.scratchCanvas.height = 48;
    this.scratchCtx = this.scratchCanvas.getContext('2d')!;
    this.darkCanvas = document.createElement('canvas');
    this.darkCanvas.width = 320;
    this.darkCanvas.height = 224;
    this.darkCtx = this.darkCanvas.getContext('2d')!;
    this.battleBgCanvas = document.createElement('canvas');
    this.battleBgCanvas.width = BATTLE_BG_W;
    this.battleBgCanvas.height = BATTLE_BG_H;
    this.battleBgCtx = this.battleBgCanvas.getContext('2d')!;
  }

  public render(
    canvas: HTMLCanvasElement,
    packet: PpuFramePacket,
    map: WorldMapData,
    atlas: PixelAtlas,
    party: PartyMemberState[],
    hideOverworld = false
  ): void {
    if (canvas.width !== packet.width || canvas.height !== packet.height) {
      canvas.width = packet.width;
      canvas.height = packet.height;
    }

    atlas.setTerrainPalette(packet.terrainPalId, packet.todPhase, packet.hasOutdoorTod);

    const ctx = canvas.getContext('2d');
    if (!ctx) return;
    ctx.imageSmoothingEnabled = false;

    ctx.save();
    ctx.clearRect(0, 0, packet.width, packet.height);
    ctx.translate(packet.shakeX, packet.shakeY);

    if (
      packet.mode === 'INTRO' ||
      packet.mode === 'TITLE' ||
      packet.mode === 'CREDITS' ||
      (packet.mode === 'SAVE_MENU' && hideOverworld)
    ) {
      this.renderIntroScene(ctx, packet, atlas);
    } else if (
      packet.mode === 'BATTLE' ||
      packet.mode === 'BATTLE_VICTORY' ||
      packet.mode === 'BATTLE_DEFEAT'
    ) {
      this.renderBattleScene(ctx, packet, atlas, party);
    } else {
      this.renderOverworldScene(ctx, packet, map, atlas);
    }

    // White impact flash register (crunchy hitstop/crit feedback)
    if (packet.flashAlpha > 0.01) {
      ctx.fillStyle = `rgba(255, 250, 232, ${Math.min(0.65, packet.flashAlpha)})`;
      ctx.fillRect(-8, -8, packet.width + 16, packet.height + 16);
    }

    // Hardware-style scene crossfade veil (0..15)
    if (packet.fadeLevel > 0) {
      const alpha = Math.min(1, packet.fadeLevel / 15);
      ctx.fillStyle = `rgba(8, 7, 14, ${alpha.toFixed(3)})`;
      ctx.fillRect(-8, -8, packet.width + 16, packet.height + 16);
    }

    ctx.restore();
  }

  /* ========================================================================
   * OPENING CINEMA BACKDROP (Web renders full-HD painted plates in CinemaTheater)
   * ======================================================================== */
  private renderIntroScene(
    ctx: CanvasRenderingContext2D,
    packet: PpuFramePacket,
    _atlas: PixelAtlas
  ): void {
    ctx.fillStyle = '#08070F';
    ctx.fillRect(0, 0, packet.width, packet.height);
  }

  /* ========================================================================
   * OVERWORLD VIRTUAL PPU PIPELINE (BG1 -> OAM -> BG2 -> FX -> PROMPTS)
   * ======================================================================== */
  private renderOverworldScene(
    ctx: CanvasRenderingContext2D,
    packet: PpuFramePacket,
    map: WorldMapData,
    atlas: PixelAtlas
  ): void {
    const { width, height, camX, camY, frameCount } = packet;
    const mapW = map.width || packet.mapW || MAP_W;
    const mapH = map.height || packet.mapH || MAP_H;
    const animTick = frameCount >> 4;

    const startCol = Math.max(0, Math.floor(camX / TILE_SIZE));
    const endCol = Math.min(mapW - 1, Math.ceil((camX + width) / TILE_SIZE));
    const startRow = Math.max(0, Math.floor(camY / TILE_SIZE));
    const endRow = Math.min(mapH - 1, Math.ceil((camY + height) / TILE_SIZE));

    // 0. Parallax Mountain / Castle Aurelia Vista
    if (packet.hasMountainVista) {
      this.renderMountainVista(ctx, packet);
    }

    // 1. BG1 Terrain & Architecture Plane (Unified Chrono/Mana Autotiling, Shorelines & Cast Shadows!)
    if (packet.isWorldMap) {
      // Real-time 24x18 toroidal sliding-window tile stream directly from C core!
      const vbg = packet.viewBg1;
      const vov = packet.viewBg2;
      for (let vy = 0; vy < VIEW_TILE_H; vy++) {
        const wy = packet.viewOriginY + vy;
        const sy = wy * TILE_SIZE - camY;
        const rowOff = vy * VIEW_TILE_W;
        const nRowOff = Math.max(0, vy - 1) * VIEW_TILE_W;
        const sRowOff = Math.min(VIEW_TILE_H - 1, vy + 1) * VIEW_TILE_W;
        for (let vx = 0; vx < VIEW_TILE_W; vx++) {
          const wx = packet.viewOriginX + vx;
          const sx = wx * TILE_SIZE - camX;
          const vxL = Math.max(0, vx - 1);
          const vxR = Math.min(VIEW_TILE_W - 1, vx + 1);
          const tileId = vbg[rowOff + vx];
          const tn = vbg[nRowOff + vx];
          const ts = vbg[sRowOff + vx];
          const tw = vbg[rowOff + vxL];
          const te = vbg[rowOff + vxR];
          const tnw = vbg[nRowOff + vxL];
          const tne = vbg[nRowOff + vxR];
          const tsw = vbg[sRowOff + vxL];
          const tse = vbg[sRowOff + vxR];
          const metaId = resolveChronoMeta(
            tileId,
            vov[rowOff + vx],
            tn,
            ts,
            tw,
            te,
            tnw,
            tne,
            tsw,
            tse,
            wx,
            wy,
            true
          );
          const img = atlas.getBg1Tile(metaId, animTick);
          ctx.drawImage(img, sx, sy, TILE_SIZE, TILE_SIZE);
        }
      }
    } else {
      const bg1 = map.bg1;
      const bg2 = map.bg2;
      for (let r = startRow; r <= endRow; r++) {
        const sy = r * TILE_SIZE - camY;
        const rowOff = r * mapW;
        const nRowOff = Math.max(0, r - 1) * mapW;
        const sRowOff = Math.min(mapH - 1, r + 1) * mapW;
        for (let c = startCol; c <= endCol; c++) {
          const sx = c * TILE_SIZE - camX;
          const tileId = bg1[rowOff + c];
          if (tileId === T_MTN_SKY && packet.hasMountainVista) continue;
          const cL = Math.max(0, c - 1);
          const cR = Math.min(mapW - 1, c + 1);
          const tn = bg1[nRowOff + c];
          const ts = bg1[sRowOff + c];
          const tw = bg1[rowOff + cL];
          const te = bg1[rowOff + cR];
          const tnw = bg1[nRowOff + cL];
          const tne = bg1[nRowOff + cR];
          const tsw = bg1[sRowOff + cL];
          const tse = bg1[sRowOff + cR];
          const metaId = resolveChronoMeta(
            tileId,
            bg2[rowOff + c],
            tn,
            ts,
            tw,
            te,
            tnw,
            tne,
            tsw,
            tse,
            c,
            r,
            getLocalTileFlags(bg1, c, r, mapW, mapH) |
              (packet.zoneId === 26 ? 8 : 0) |
              (packet.zoneId === 7 ? 16 : 0) |
              (packet.ch1Step >= 6 || packet.storyStage >= 2 ? 32 : 0) |
              (packet.zoneId === 24 && packet.ch1Step >= 6 && (packet.timeOfDay === 3 || packet.storyStage < 2) ? 64 : 0)
          );
          const img = atlas.getBg1Tile(metaId, animTick);
          ctx.drawImage(img, sx, sy, TILE_SIZE, TILE_SIZE);
        }
      }
    }

    // 1.5. World Map landmarks render natively via unified 16-bit Chrono metatiles & OAM across all 4 platforms!

    // 2. OAM Layer 0 & Layer 1 (Y-Sorted Actors, Props & Auras)
    for (const spr of packet.sprites) {
      if (spr.layer <= 1) {
        this.drawOamSprite(ctx, spr, atlas, frameCount);
      }
    }

    // 3. BG2 Foreground Overhead Plane (Tree Canopies, Roof Eaves, Shrine Arch!)
    if (packet.isWorldMap) {
      for (let vy = 0; vy < VIEW_TILE_H; vy++) {
        const sy = (packet.viewOriginY + vy) * TILE_SIZE - camY;
        const rowOff = vy * VIEW_TILE_W;
        for (let vx = 0; vx < VIEW_TILE_W; vx++) {
          const bg2Id = packet.viewBg2[rowOff + vx];
          if (bg2Id === 0) continue;
          const tileImg = atlas.getBg2Tile(bg2Id);
          if (tileImg) {
            ctx.drawImage(tileImg, (packet.viewOriginX + vx) * TILE_SIZE - camX, sy, TILE_SIZE, TILE_SIZE);
          }
        }
      }
    } else {
      for (let r = startRow; r <= endRow; r++) {
        const sy = r * TILE_SIZE - camY;
        const rowOff = r * mapW;
        for (let c = startCol; c <= endCol; c++) {
          const bg2Id = map.bg2[rowOff + c];
          if (bg2Id === 0) continue;
          const tileImg = atlas.getBg2Tile(bg2Id);
          if (tileImg) {
            ctx.drawImage(tileImg, c * TILE_SIZE - camX, sy, TILE_SIZE, TILE_SIZE);
          }
        }
      }
    }

    // 4. OAM Layer 2 (Windmill Blades, Emotes, Heart-Orb Transfer!)
    for (const spr of packet.sprites) {
      if (spr.layer === 2) {
        this.drawOamSprite(ctx, spr, atlas, frameCount);
      }
    }

    // 4.2. Crisp World-Map Landmark Signposts when Rowan approaches a settlement or ruin
    if (packet.isWorldMap && packet.mode === 'EXPLORE') {
      this.renderWorldLandmarkBanners(ctx, packet);
    }

    // 4.5. Directional 16-bit Fishing Rod + Rod-Tip Line to Bobber during MODE_FISHING
    if (packet.mode === 'FISHING' && packet.fishing.active) {
      const rx = Math.round(packet.heroWorldX - camX);
      const ry = Math.round(packet.heroWorldY - camY);
      const bx = Math.round(packet.fishing.bobberX - camX);
      const by = Math.round(packet.fishing.bobberY - camY - 2);
      const heroSpr = packet.sprites.find((s) => s.spriteId === 'hero');
      let dir = heroSpr?.dir;
      if (dir === undefined) {
        const dx = bx - rx;
        const dy = by - (ry - 10);
        dir = Math.abs(dx) >= Math.abs(dy) ? (dx >= 0 ? DIR_RIGHT : DIR_LEFT) : (dy >= 0 ? DIR_DOWN : DIR_UP);
      }

      let hx = rx + 4;
      let hy = ry - 10;
      let tx = rx + 5;
      let ty = ry - 25;
      if (dir === DIR_DOWN) {
        hx = rx + 4;
        hy = ry - 8;
        tx = rx + 6;
        ty = ry + 6;
      } else if (dir === DIR_LEFT) {
        hx = rx - 5;
        hy = ry - 9;
        tx = rx - 19;
        ty = ry - 17;
      } else if (dir === DIR_RIGHT) {
        hx = rx + 5;
        hy = ry - 9;
        tx = rx + 19;
        ty = ry - 17;
      }

      // Subtle rod flex during bite alert (phase 2) and reeling (phase 3)
      const phase = packet.fishing.phase;
      if (phase === 2 || phase === 3) {
        const tug = phase === 3 ? (((frameCount >> 2) & 1) ? 2 : 1) : (((frameCount >> 1) & 1) ? 2 : 0);
        tx += Math.sign(bx - tx) * tug;
        ty += Math.sign(by - ty) * tug;
      }

      ctx.save();
      // Fishing line anchored cleanly at the rod tip (taut while reeling, gently slack while waiting)
      const sag = phase === 3 ? 2 : 8;
      ctx.strokeStyle = 'rgba(232, 226, 208, 0.88)';
      ctx.lineWidth = 1;
      ctx.beginPath();
      ctx.moveTo(tx, ty);
      ctx.quadraticCurveTo(
        Math.round((tx + bx) * 0.5),
        Math.min(ty, by) - sag,
        bx,
        by
      );
      ctx.stroke();

      // Rod shadow/outline
      ctx.strokeStyle = '#2A1B12';
      ctx.lineWidth = 3;
      ctx.lineCap = 'round';
      ctx.beginPath();
      ctx.moveTo(hx, hy);
      ctx.lineTo(tx, ty);
      ctx.stroke();

      // Warm bamboo/cedar shaft
      ctx.strokeStyle = '#C48446';
      ctx.lineWidth = 1.5;
      ctx.beginPath();
      ctx.moveTo(hx, hy);
      ctx.lineTo(tx, ty);
      ctx.stroke();

      // Lighter tapered tip highlight
      const mx = Math.round((hx + tx) * 0.5);
      const my = Math.round((hy + ty) * 0.5);
      ctx.strokeStyle = '#E8B674';
      ctx.lineWidth = 1;
      ctx.beginPath();
      ctx.moveTo(mx, my);
      ctx.lineTo(tx, ty);
      ctx.stroke();

      // Cork handle & brass reel glint near Rowan's hand
      ctx.fillStyle = '#5E381E';
      ctx.fillRect(hx - 1, hy - 1, 3, 3);
      ctx.fillStyle = '#F2C94C';
      ctx.fillRect(hx + (dir === DIR_LEFT ? -2 : 1), hy, 2, 2);
      ctx.restore();
    }

    // 5. World-Space Particles & Living Chrono/Mana Biome Atmosphere (Sunbeams, Glow & Drifting Petals/Leaves!)
    this.renderParticles(ctx, packet, false);
    this.renderLivingAtmosphere(ctx, packet, map, startCol, endCol, startRow, endRow, mapW);

    // 5.5. Sunken Sewers & Smoothly-Fading Outdoor Night / World-Map Twilight Lighting Mask
    let darkAlpha = 0;
    let worldDuskAlpha = 0;
    if (packet.hasOutdoorTod) {
      const tp = packet.todPhase & 1023;
      const peakNight = packet.isWorldMap ? 0.36 : 0.52;
      if (tp >= 768 && tp <= 896) {
        darkAlpha = peakNight;
      } else if (tp > 576 && tp < 768) {
        darkAlpha = peakNight * ((tp - 576) / 192);
      } else if (tp > 896) {
        darkAlpha = peakNight * ((1024 - tp) / 128);
      }
      if (packet.isWorldMap) {
        // Gentle golden-hour amber veil unifies multi-tile landmarks & ships with sunset terrain
        if (tp > 352 && tp <= 512) {
          worldDuskAlpha = 0.13 * ((tp - 352) / 160);
        } else if (tp > 512 && tp < 672) {
          worldDuskAlpha = 0.13 * ((672 - tp) / 160);
        }
      }
    } else if (packet.zoneIsDark) {
      darkAlpha = 0.76;
    }
    if (worldDuskAlpha > 0.004) {
      ctx.fillStyle = `rgba(218, 108, 44, ${worldDuskAlpha.toFixed(3)})`;
      ctx.fillRect(0, 0, width, height);
    }
    if (darkAlpha > 0.005) {
      if (this.darkCanvas.width !== width || this.darkCanvas.height !== height) {
        this.darkCanvas.width = width;
        this.darkCanvas.height = height;
      }
      const dctx = this.darkCtx;
      dctx.globalCompositeOperation = 'source-over';
      dctx.clearRect(0, 0, width, height);
      dctx.fillStyle = packet.hasOutdoorTod
        ? `rgba(10, 16, 38, ${darkAlpha.toFixed(3)})`
        : `rgba(7, 11, 18, ${darkAlpha.toFixed(3)})`;
      dctx.fillRect(0, 0, width, height);

      const punchLight = (lx: number, ly: number, r: number) => {
        const g = dctx.createRadialGradient(lx, ly, r * 0.18, lx, ly, r);
        g.addColorStop(0, 'rgba(0, 0, 0, 1)');
        g.addColorStop(0.62, 'rgba(0, 0, 0, 0.72)');
        g.addColorStop(1, 'rgba(0, 0, 0, 0)');
        dctx.fillStyle = g;
        dctx.beginPath();
        dctx.arc(lx, ly, r, 0, Math.PI * 2);
        dctx.fill();
      };

      dctx.globalCompositeOperation = 'destination-out';
      const flicker = Math.sin(frameCount * 0.12) * 3;
      if (packet.isWorldMap) {
        const globePxW = packet.globeW * TILE_SIZE;
        const globePxH = packet.globeH * TILE_SIZE;
        const wrapDelta = (d: number, span: number) => {
          const half = span >> 1;
          return (((d + half) % span) + span) % span - half;
        };
        const hx = Math.round((width >> 1) + wrapDelta(packet.heroWorldX - (camX + (width >> 1)), globePxW));
        const hy = Math.round((height >> 1) + wrapDelta(packet.heroWorldY - (camY + (height >> 1)), globePxH));
        punchLight(hx, hy - 6, 56 + flicker);
        for (const lm of packet.landmarks) {
          const lx = Math.round((width >> 1) + wrapDelta(lm.tx * TILE_SIZE + 8 - (camX + (width >> 1)), globePxW));
          const ly = Math.round((height >> 1) + wrapDelta(lm.ty * TILE_SIZE + 8 - (camY + (height >> 1)), globePxH));
          if (lx >= -56 && lx <= width + 56 && ly >= -56 && ly <= height + 56) {
            punchLight(lx, ly - 4, 46 + flicker * 0.5);
          }
        }
      } else {
        punchLight(packet.heroWorldX - camX, packet.heroWorldY - camY - 6, 62 + flicker);
        for (let r = startRow; r <= endRow; r++) {
          const rowOff = r * mapW;
          for (let c = startCol; c <= endCol; c++) {
            if (map.bg1[rowOff + c] === T_LANTERN_POST) {
              punchLight(c * TILE_SIZE + 8 - camX, r * TILE_SIZE + 6 - camY, 48 + flicker * 0.6);
            }
          }
        }
        if (packet.zoneId === 7 && (packet.ch1Step >= 6 || packet.storyStage >= 2)) {
          punchLight(21 * TILE_SIZE + 8 - camX, 11 * TILE_SIZE - 4 - camY, 74 + flicker);
        }
      }
      dctx.globalCompositeOperation = 'source-over';
      ctx.drawImage(this.darkCanvas, 0, 0);
    }

    // 6. Floating World Pop-up Text
    this.renderFloatingTexts(ctx, packet, true);

    // 7. Debug Hitboxes (if toggled in Feel Tuner)
    for (const b of packet.debugBoxes) {
      ctx.strokeStyle = b.color;
      ctx.lineWidth = 1;
      ctx.strokeRect(b.x + 0.5, b.y + 0.5, b.w, b.h);
    }

    // 8. Contextual Crisp Pixel Interact Bubble
    if (packet.interactPrompt.active) {
      const bob = Math.round(Math.sin(frameCount * 0.14) * 1.5);
      const text = `[A] ${packet.interactPrompt.label}`;
      ctx.font = 'bold 8px monospace';
      const tw = Math.ceil(ctx.measureText(text).width) + 8;
      const bx = Math.max(4, Math.min(width - tw - 4, Math.round(packet.interactPrompt.x - tw / 2)));
      const by = Math.max(4, Math.round(packet.interactPrompt.y - 12 + bob));

      ctx.fillStyle = '#181E2E';
      ctx.fillRect(bx, by, tw, 12);
      ctx.strokeStyle = '#F5B841';
      ctx.lineWidth = 1;
      ctx.strokeRect(bx + 0.5, by + 0.5, tw - 1, 11);
      ctx.fillStyle = '#FFF6CC';
      ctx.textBaseline = 'top';
      ctx.fillText(text, bx + 4, by + 2);
    }

    // 9. Zone Title Ribbon on Area Entry
    if (packet.zoneBannerFrames > 0 && packet.mode === 'EXPLORE' && packet.zoneName) {
      ctx.font = 'bold 8px monospace';
      const label = packet.zoneName;
      const bw = Math.ceil(ctx.measureText(label).width) + 18;
      const bx = Math.round((width - bw) / 2);
      ctx.fillStyle = 'rgba(16, 18, 30, 0.88)';
      ctx.fillRect(bx, 6, bw, 14);
      ctx.strokeStyle = '#D4A454';
      ctx.lineWidth = 1;
      ctx.strokeRect(bx + 0.5, 6.5, bw - 1, 13);
      ctx.fillStyle = '#FFF3C4';
      ctx.textBaseline = 'top';
      ctx.fillText(label, bx + 9, 9);
    }
  }

  /* ========================================================================
   * LIVING CHRONO/MANA BIOME ATMOSPHERE: SUNBEAMS, WARM LANTERN GLOW & PARTICLES
   * ======================================================================== */
  private renderLivingAtmosphere(
    ctx: CanvasRenderingContext2D,
    packet: PpuFramePacket,
    map: WorldMapData,
    startCol: number,
    endCol: number,
    startRow: number,
    endRow: number,
    mapW: number
  ): void {
    const { width, height, camX, camY, frameCount, terrainPalId, isWorldMap, zoneIsDark, hasOutdoorTod, timeOfDay } = packet;
    ctx.save();

    // 1. Diagonal Dappled Sunbeams / Interior Window Light Shafts (not in sewers or pitch dark)
    if (!zoneIsDark && terrainPalId !== 3 && terrainPalId !== 5) {
      let beamCol = 'rgba(255, 244, 186, 0.085)';
      if (terrainPalId === 9) beamCol = 'rgba(255, 232, 164, 0.09)'; // Warm cottage window shafts
      else if (hasOutdoorTod && timeOfDay === 0) beamCol = 'rgba(255, 212, 184, 0.095)'; // Dawn rose-gold
      else if (hasOutdoorTod && timeOfDay === 2) beamCol = 'rgba(255, 168, 102, 0.095)'; // Copper dusk
      else if (terrainPalId === 6) beamCol = 'rgba(255, 212, 184, 0.095)';
      else if (terrainPalId === 7) beamCol = 'rgba(255, 168, 102, 0.095)';
      else if (terrainPalId === 8) beamCol = 'rgba(156, 204, 255, 0.065)';
      else if (terrainPalId === 14) beamCol = 'rgba(218, 244, 255, 0.075)'; // Frost sparkle rays
      else if (terrainPalId === 19) beamCol = 'rgba(168, 202, 232, 0.055)'; // Cool silver cemetery moonlight shafts

      const drift = Math.sin(frameCount * 0.012) * 8;
      ctx.fillStyle = beamCol;
      const beamCount = isWorldMap ? 3 : 4;
      for (let i = 0; i < beamCount; i++) {
        const bx = ((i * 92 + 28 - Math.floor(camX * 0.25) + drift) % (width + 80)) - 30;
        const bw = 22 + (i & 1) * 14;
        ctx.beginPath();
        ctx.moveTo(bx, 0);
        ctx.lineTo(bx + bw, 0);
        ctx.lineTo(bx + bw + 54, height);
        ctx.lineTo(bx + 54, height);
        ctx.closePath();
        ctx.fill();
      }
    }

    // 1b. Low Creeping Graveyard Ground Fog Ribbons (Memorial Hill Cemetery)
    if (terrainPalId === 19 && !isWorldMap) {
      for (let i = 0; i < 5; i++) {
        const fx =
          (((i * 98 + frameCount * (0.22 + (i & 1) * 0.14) - camX * 0.45) % (width + 140)) + (width + 140)) %
            (width + 140) -
          90;
        const fy = 56 + i * 36 + Math.sin(frameCount * 0.018 + i * 1.4) * 5 - ((camY * 0.2) % 18);
        const fg = ctx.createLinearGradient(fx, fy, fx + 124, fy);
        fg.addColorStop(0, 'rgba(182, 206, 228, 0)');
        fg.addColorStop(0.5, 'rgba(182, 206, 228, 0.14)');
        fg.addColorStop(1, 'rgba(182, 206, 228, 0)');
        ctx.fillStyle = fg;
        ctx.fillRect(fx, fy, 124, 14);
      }
    }

    // 2. Warm Glowing Lantern & Cozy Fireplace Halos (especially atmospheric at dusk/night/interiors!)
    if (!isWorldMap) {
      const flicker = Math.sin(frameCount * 0.14) * 2.5;
      const haloAlpha =
        zoneIsDark || (hasOutdoorTod && timeOfDay >= 2) || terrainPalId === 7 || terrainPalId === 8 || terrainPalId === 9 || terrainPalId === 19
          ? 0.22
          : 0.11;
      for (let r = startRow; r <= endRow; r++) {
        const rowOff = r * mapW;
        for (let c = startCol; c <= endCol; c++) {
          const tid = map.bg1[rowOff + c];
          if (tid === T_LANTERN_POST || tid === T_FIREPLACE) {
            const lx = c * TILE_SIZE + 8 - camX;
            const ly = r * TILE_SIZE + (tid === T_FIREPLACE ? 10 : 5) - camY;
            const rad = (tid === T_FIREPLACE ? 32 : 24) + flicker;
            const g = ctx.createRadialGradient(lx, ly, 2, lx, ly, rad);
            g.addColorStop(0, `rgba(255, 236, 150, ${(haloAlpha * 1.45).toFixed(3)})`);
            g.addColorStop(0.55, `rgba(255, 174, 72, ${(haloAlpha * 0.7).toFixed(3)})`);
            g.addColorStop(1, 'rgba(255, 140, 40, 0)');
            ctx.fillStyle = g;
            ctx.fillRect(lx - rad, ly - rad, rad * 2, rad * 2);
          }
        }
      }
      if (packet.zoneId === 7 && (packet.ch1Step >= 6 || packet.storyStage >= 2)) {
        const px = 21 * TILE_SIZE + 8 - camX;
        const py = 11 * TILE_SIZE - 2 - camY;
        const prad = 44 + flicker * 1.4;
        const pg = ctx.createRadialGradient(px, py, 3, px, py, prad);
        pg.addColorStop(0, `rgba(255, 244, 184, ${(haloAlpha * 1.9).toFixed(3)})`);
        pg.addColorStop(0.5, `rgba(255, 196, 86, ${(haloAlpha * 0.95).toFixed(3)})`);
        pg.addColorStop(1, 'rgba(255, 152, 48, 0)');
        ctx.fillStyle = pg;
        ctx.fillRect(px - prad, py - prad, prad * 2, prad * 2);
      }
    }

    // 3. Biome-Specific Drifting 16-Bit Pixel Particles (Leaves, Petals, Fireflies, Snow, Embers, Wisps!)
    const isSnow = terrainPalId === 14;
    const isVolcano = terrainPalId === 16;
    const isAutumn = terrainPalId === 1 || terrainPalId === 6;
    const isGraveyard = terrainPalId === 19;
    const isFirefly =
      !isSnow &&
      !isVolcano &&
      (terrainPalId === 7 || terrainPalId === 8 || terrainPalId === 3 || terrainPalId === 5 || isGraveyard || zoneIsDark);
    const isInterior = terrainPalId === 9;
    const count = isInterior ? 8 : 14;

    for (let i = 0; i < count; i++) {
      const seed = (i * 73 + 19) & 255;
      let px: number;
      let py: number;
      if (isFirefly) {
        const pulse = Math.sin(frameCount * 0.08 + i * 1.7);
        if (pulse < -0.25) continue;
        px = (((seed * 7 + Math.sin(frameCount * 0.025 + i) * 18 - camX * 0.6) % width) + width) % width;
        py = (((seed * 5 + Math.cos(frameCount * 0.032 + i * 1.3) * 14 - camY * 0.6) % height) + height) % height;
        ctx.fillStyle = isGraveyard
          ? pulse > 0.35
            ? 'rgba(186, 240, 255, 0.9)'
            : 'rgba(126, 198, 224, 0.55)'
          : pulse > 0.35
            ? 'rgba(255, 246, 168, 0.95)'
            : 'rgba(244, 198, 76, 0.65)';
        ctx.fillRect(Math.round(px), Math.round(py), 2, 2);
      } else if (isVolcano) {
        px = (((seed * 9 + Math.sin(frameCount * 0.05 + i) * 10 - camX * 0.4) % width) + width) % width;
        py = (((seed * 5 - frameCount * (0.45 + (i & 3) * 0.14) - camY * 0.4) % height) + height) % height;
        ctx.fillStyle = (i & 1) ? '#FF9A34' : '#FFE468';
        ctx.fillRect(Math.round(px), Math.round(py), 2, 1);
      } else if (isSnow) {
        px = (((seed * 9 + frameCount * 0.25 + Math.sin(frameCount * 0.04 + i) * 8 - camX * 0.4) % width) + width) % width;
        py = (((seed * 5 + frameCount * (0.42 + (i & 3) * 0.1) - camY * 0.4) % height) + height) % height;
        ctx.fillStyle = (i & 1) ? '#FFFFFF' : '#C8ECFF';
        ctx.fillRect(Math.round(px), Math.round(py), 2, 2);
      } else if (isAutumn) {
        px = (((seed * 9 + frameCount * (0.35 + (i & 1) * 0.15) + Math.sin(frameCount * 0.05 + i) * 10 - camX * 0.5) % width) + width) % width;
        py = (((seed * 5 + frameCount * (0.32 + (i & 3) * 0.08) - camY * 0.5) % height) + height) % height;
        const flip = ((frameCount >> 4) + i) & 1;
        ctx.fillStyle = (i % 3 === 0) ? '#D8402C' : (i % 3 === 1 ? '#F29A34' : '#F8CE52');
        ctx.fillRect(Math.round(px), Math.round(py), flip ? 3 : 2, flip ? 2 : 3);
      } else {
        // Sunlit floating petals & golden pollen motes (Hamlet, Sunhill Market, Paradise, Interior, Globe)
        px = (((seed * 9 + frameCount * 0.22 + Math.sin(frameCount * 0.04 + i) * 9 - camX * 0.45) % width) + width) % width;
        py = (((seed * 5 + frameCount * (isInterior ? 0.12 : 0.22 + (i & 3) * 0.05) - camY * 0.45) % height) + height) % height;
        ctx.fillStyle = isInterior
          ? 'rgba(255, 240, 184, 0.55)'
          : (i & 1)
            ? 'rgba(255, 250, 232, 0.85)'
            : 'rgba(255, 224, 128, 0.75)';
        ctx.fillRect(Math.round(px), Math.round(py), 2, 1);
      }
    }

    ctx.restore();
  }

  /* ========================================================================
   * PARALLAX SNOW-DUSTED ALPINE MOUNTAIN VISTA (Morning / Afternoon / Dusk / Night)
   * ======================================================================== */
  private renderMountainVista(ctx: CanvasRenderingContext2D, packet: PpuFramePacket): void {
    const { width, camX, camY, frameCount, timeOfDay, todPhase } = packet;
    const horizonH = Math.min(packet.height, Math.max(88, 128 - Math.floor(camY * 0.25)));
    const phase = todPhase & 1023;
    const seg = (phase >> 8) & 3;
    const segN = (seg + 1) & 3;
    const frac = phase & 255;

    const lerpHex = (ha: string, hb: string): string => {
      const a = parseInt(ha.slice(1), 16);
      const b = parseInt(hb.slice(1), 16);
      const inv = 256 - frac;
      const r = (((a >> 16) & 255) * inv + ((b >> 16) & 255) * frac + 128) >> 8;
      const g = (((a >> 8) & 255) * inv + ((b >> 8) & 255) * frac + 128) >> 8;
      const bl = ((a & 255) * inv + (b & 255) * frac + 128) >> 8;
      return `rgb(${r},${g},${bl})`;
    };

    // 1. Ultra-Smooth 1024-Step Time-of-Day Sky Gradient Bands
    const skyPalettes: readonly (readonly string[])[] = [
      ['#3A5C88', '#6B8EB5', '#B9978A', '#ECC89E'], // 0 = Morning Rose-Gold Dawn
      ['#2E649E', '#528EC4', '#86B8DF', '#D6E2E8'], // 1 = Crisp Autumn Afternoon
      ['#2B204A', '#6A3656', '#C25F4A', '#EEA05B'], // 2 = Copper-Amber Dusk
      ['#0B1228', '#142042', '#1D315C', '#2A4370'], // 3 = Moonlit Indigo Night
    ];
    const bandH = Math.ceil(horizonH / 4);
    for (let i = 0; i < 4; i++) {
      ctx.fillStyle = lerpHex(skyPalettes[seg][i], skyPalettes[segN][i]);
      ctx.fillRect(0, i * bandH, width, bandH + 1);
    }

    // 2. Celestial Body / Drifting Autumn Clouds
    if (timeOfDay === 3 || phase >= 672) {
      // Twinkling alpine stars + harvest crescent moon
      ctx.fillStyle = '#E8F0FF';
      for (let i = 0; i < 20; i++) {
        const sx = (i * 47 + 13) % width;
        const sy = (i * 19 + 5) % Math.max(24, horizonH - 28);
        if (((frameCount >> 4) + i) % 5 !== 0) {
          ctx.fillRect(sx, sy, 1, 1);
        }
      }
      ctx.fillStyle = '#FFF5D0';
      ctx.fillRect(width - 54, 12, 12, 12);
      ctx.fillRect(width - 52, 10, 8, 16);
      ctx.fillStyle = lerpHex(skyPalettes[seg][1], skyPalettes[segN][1]);
      ctx.fillRect(width - 49, 11, 7, 10);
    } else {
      const cloudKeys = ['#FBE3C6', '#F4F7FA', '#F6B882', '#7084A6'] as const;
      ctx.fillStyle = lerpHex(cloudKeys[seg], cloudKeys[segN]);
      for (let i = 0; i < 4; i++) {
        const cx = (((i * 98 + Math.floor(frameCount * 0.08) - Math.floor(camX * 0.06)) % (width + 64)) + (width + 64)) % (width + 64) - 32;
        const cy = 9 + (i & 1) * 11;
        ctx.fillRect(cx, cy, 30, 5);
        ctx.fillRect(cx + 6, cy - 3, 18, 4);
      }
    }

    // 3. Far Snow-Dusted Alpine Peaks (Parallax 0.14x)
    const farPeakKeys = ['#5E6B8A', '#586E8C', '#543554', '#1F2D4E'] as const;
    const snowCapKeys = ['#FBEAD6', '#F2F6FA', '#F4C6A0', '#B4C6E6'] as const;
    const farPeakCol = lerpHex(farPeakKeys[seg], farPeakKeys[segN]);
    const snowCapCol = lerpHex(snowCapKeys[seg], snowCapKeys[segN]);
    const farScroll = Math.floor(camX * 0.14);
    for (let x = 0; x < width; x += 4) {
      const wx = x + farScroll;
      const ridge =
        Math.abs(((wx % 96) + 96) % 96 - 48) * 0.65 +
        Math.abs((((wx + 34) % 64) + 64) % 64 - 32) * 0.45;
      const peakY = Math.max(12, Math.round(24 + ridge * 0.72));
      ctx.fillStyle = farPeakCol;
      ctx.fillRect(x, peakY, 4, horizonH - peakY + 8);
      if (peakY < 42) {
        ctx.fillStyle = snowCapCol;
        ctx.fillRect(x, peakY, 4, Math.min(10, 42 - peakY));
      }
    }

    // 4. Midground Ridge — Evertale Sunlit Castle Aurelia Skyline vs. Alderbrook Autumn Foothills
    const isEvertaleVista = packet.zoneId === 9 || packet.zoneId === 10;
    const midColKeys = isEvertaleVista
      ? (['#6C986E', '#4A8E54', '#6E5A44', '#1E3C4C'] as const)
      : (['#3E5448', '#355444', '#4A2B36', '#15243A'] as const);
    const midMapleKeys = isEvertaleVista
      ? (['#88B682', '#6AB868', '#866C4E', '#2A4E5E'] as const)
      : (['#B8663A', '#B84A32', '#A64A32', '#3B2846'] as const);
    const midCol = lerpHex(midColKeys[seg], midColKeys[segN]);
    const midMaple = lerpHex(midMapleKeys[seg], midMapleKeys[segN]);
    const midScroll = Math.floor(camX * 0.28);
    for (let x = 0; x < width; x += 4) {
      const wx = x + midScroll;
      const hill = Math.round(Math.sin(wx * 0.025) * 8 + Math.cos(wx * 0.052) * 4);
      const hy = Math.max(38, (isEvertaleVista ? 58 : 56) + hill);
      ctx.fillStyle = midCol;
      ctx.fillRect(x, hy, 4, horizonH - hy + 8);
      if (((wx >> 3) & 3) === 1) {
        ctx.fillStyle = midMaple;
        ctx.fillRect(x, hy + 2, 4, 6);
      }
    }

    // 5. Distant Gleaming Castle Aurelia Spire Silhouette above Sunhill Market & Castle Gate
    if (isEvertaleVista) {
      const cx = Math.round(width * 0.5 - (camX - 180) * 0.12);
      const cy = 22;
      const wallKeys = ['#EADCD8', '#DCE6F2', '#DC9E82', '#4C5E84'] as const;
      const hiKeys = ['#FCF2EA', '#F7FAFF', '#F2B896', '#667CA8'] as const;
      const roofKeys = ['#5676B0', '#3874B8', '#5E4B78', '#223A68'] as const;
      ctx.fillStyle = lerpHex(wallKeys[seg], wallKeys[segN]);
      ctx.fillRect(cx - 32, cy + 20, 64, 24);
      ctx.fillRect(cx - 10, cy + 8, 20, 34);
      ctx.fillRect(cx - 28, cy + 14, 12, 26);
      ctx.fillRect(cx + 16, cy + 14, 12, 26);
      ctx.fillStyle = lerpHex(hiKeys[seg], hiKeys[segN]);
      ctx.fillRect(cx - 8, cy + 10, 6, 30);
      ctx.fillRect(cx - 26, cy + 16, 4, 22);
      ctx.fillRect(cx + 18, cy + 16, 4, 22);
      // Azure conical turrets & gold pennants
      ctx.fillStyle = lerpHex(roofKeys[seg], roofKeys[segN]);
      ctx.fillRect(cx - 12, cy + 4, 24, 5);
      ctx.fillRect(cx - 8, cy, 16, 5);
      ctx.fillRect(cx - 4, cy - 4, 8, 5);
      ctx.fillRect(cx - 30, cy + 10, 16, 5);
      ctx.fillRect(cx - 26, cy + 6, 8, 5);
      ctx.fillRect(cx + 14, cy + 10, 16, 5);
      ctx.fillRect(cx + 18, cy + 6, 8, 5);
      const wave = (frameCount >> 4) & 1;
      ctx.fillStyle = '#F5C45A';
      ctx.fillRect(cx - 1, cy - 8, 6 + wave, 3);
      ctx.fillRect(cx - 23, cy + 2, 5, 2);
      ctx.fillRect(cx + 21, cy + 2, 5, 2);
    }
  }

  private renderWorldLandmarkBanners(ctx: CanvasRenderingContext2D, packet: PpuFramePacket): void {
    const { width, height, camX, camY, heroWorldX, heroWorldY } = packet;
    const globePxW = packet.globeW * TILE_SIZE;
    const globePxH = packet.globeH * TILE_SIZE;
    const wrapDelta = (d: number, span: number) => {
      const half = span >> 1;
      return ((d + half) % span + span) % span - half;
    };

    ctx.font = 'bold 8px monospace';
    ctx.textBaseline = 'top';
    for (let li = 0; li < packet.landmarks.length; li++) {
      const lm = packet.landmarks[li];
      const lx = lm.tx * TILE_SIZE + 8;
      const ly = lm.ty * TILE_SIZE + 8;
      const dx = Math.abs(wrapDelta(heroWorldX - lx, globePxW));
      const dy = Math.abs(wrapDelta(heroWorldY - ly, globePxH));
      if (packet.interactPrompt.active && dx * dx + dy * dy < 40 * 40) continue;
      if (dx + dy > 118) continue;
      const label = lm.name;
      const tw = Math.ceil(ctx.measureText(label).width) + 10;
      const lift = li === 3 ? 74 : (li === 1 ? 66 : (li === 2 || li === 6 ? 58 : 42));
      const screenX = (width >> 1) + wrapDelta(lx - (camX + (width >> 1)), globePxW);
      const screenY = (height >> 1) + wrapDelta(ly - (camY + (height >> 1)), globePxH);
      const sx = Math.max(4, Math.min(width - tw - 4, Math.round(screenX - tw / 2)));
      const sy = Math.max(18, Math.min(height - 16, Math.round(screenY - lift)));
      ctx.fillStyle = 'rgba(18, 22, 34, 0.88)';
      ctx.fillRect(sx, sy, tw, 12);
      ctx.strokeStyle = lm.enterable ? '#E8BE5E' : '#6CC8E8';
      ctx.lineWidth = 1;
      ctx.strokeRect(sx + 0.5, sy + 0.5, tw - 1, 11);
      ctx.fillStyle = lm.enterable ? '#FFF5D0' : '#D8F2FF';
      ctx.fillText(label, sx + 5, sy + 2);
    }
  }

  /* ========================================================================
   * IN-PLACE SEAMLESS 16-BIT BATTLE ARENA PIPELINE
   * ======================================================================== */
  private ensureBattleBgDecoded(biome: BattleBiome, tod: number): void {
    const clampedTod = Math.max(0, Math.min(3, tod | 0));
    const key = `${biome}_${clampedTod}`;
    if (this.battleBgKey === key) return;
    this.battleBgKey = key;

    const asset = BATTLE_BG_ASSETS[biome] ?? BATTLE_BG_ASSETS.MEADOW;
    const rawTilesStr = atob(asset.tilesB64);
    const rawMapStr = atob(asset.mapB64);
    const palsHex = asset.palettes[clampedTod] ?? asset.palettes[1];

    // Pre-parse 4 x 16 RGB palettes once per scene/ToD switch
    const palRgb = new Uint8Array(4 * 16 * 3);
    for (let p = 0; p < 4; p++) {
      for (let c = 0; c < 16; c++) {
        const hex = palsHex[p][c];
        const off = (p * 16 + c) * 3;
        palRgb[off] = parseInt(hex.slice(1, 3), 16);
        palRgb[off + 1] = parseInt(hex.slice(3, 5), 16);
        palRgb[off + 2] = parseInt(hex.slice(5, 7), 16);
      }
    }

    const img = this.battleBgCtx.createImageData(BATTLE_BG_W, BATTLE_BG_H);
    const out = img.data;
    for (let ty = 0; ty < BATTLE_BG_TH; ty++) {
      for (let tx = 0; tx < BATTLE_BG_TW; tx++) {
        const mi = (ty * BATTLE_BG_TW + tx) * 2;
        const w = rawMapStr.charCodeAt(mi) | (rawMapStr.charCodeAt(mi + 1) << 8);
        const tid = w & 0x0fff;
        const pal = (w >> 12) & 3;
        const hf = (w >> 14) & 1;
        const vf = (w >> 15) & 1;
        const tBase = tid * 32;
        for (let ly = 0; ly < 8; ly++) {
          const sy = vf ? 7 - ly : ly;
          const rowOut = ((ty * 8 + ly) * BATTLE_BG_W + tx * 8) * 4;
          for (let lx = 0; lx < 8; lx++) {
            const sx = hf ? 7 - lx : lx;
            const b = rawTilesStr.charCodeAt(tBase + sy * 4 + (sx >> 1));
            const ci = (sx & 1) === 0 ? (b >> 4) & 0x0f : b & 0x0f;
            const po = (pal * 16 + ci) * 3;
            const doff = rowOut + lx * 4;
            out[doff] = palRgb[po];
            out[doff + 1] = palRgb[po + 1];
            out[doff + 2] = palRgb[po + 2];
            out[doff + 3] = 255;
          }
        }
      }
    }
    this.battleBgCtx.putImageData(img, 0, 0);
  }

  private renderBattleAtmosphere(
    ctx: CanvasRenderingContext2D,
    biome: BattleBiome,
    tod: number,
    width: number,
    frameCount: number
  ): void {
    // Live 60fps biome-specific 16-bit ambient particles & subtle specular shimmer (y=0..158)
    const count = 14;
    for (let i = 0; i < count; i++) {
      const s1 = (i * 53 + 17) & 255;
      const s2 = (i * 97 + 41) & 255;

      if (biome === 'FROST') {
        // Gently swaying falling snowflakes
        const px = (s1 * 2 + Math.floor(Math.sin(frameCount * 0.04 + i) * 7) + (frameCount >> 2)) % width;
        const py = (s2 + (frameCount >> 1) + i * 11) % 154;
        ctx.fillStyle = (i & 1) === 0 ? '#F4FCFF' : '#B8E4FA';
        ctx.fillRect(px < 0 ? px + width : px, py, (i % 3 === 0) ? 2 : 1, 1);
      } else if (biome === 'VOLCANO' || biome === 'BOARHOLD' || biome === 'INTERIOR') {
        // Rising glowing embers / fireplace sparks
        const maxCount = biome === 'INTERIOR' ? 6 : count;
        if (i >= maxCount) continue;
        const baseX = biome === 'INTERIOR'
          ? (width >> 1) - 14 + (s1 % 28)
          : (s1 * 2 + Math.floor(Math.sin(frameCount * 0.06 + i) * 6)) % width;
        const py = biome === 'INTERIOR'
          ? 84 - ((frameCount + s2) % 34)
          : 152 - ((frameCount + s2) % 148);
        const bright = ((frameCount >> 2) + i) & 1;
        ctx.fillStyle = bright ? '#FFE278' : '#F4762C';
        ctx.fillRect(baseX < 0 ? baseX + width : baseX, py, 2, 2);
      } else if (biome === 'SHRINE') {
        // Rising luminous cyan waystone spirit wisps
        const px = (s1 * 2 + Math.floor(Math.sin(frameCount * 0.04 + i) * 8)) % width;
        const py = 146 - (((frameCount >> 1) + s2) % 120);
        if (((frameCount + i * 13) & 31) < 22) {
          ctx.fillStyle = (i & 1) === 0 ? '#9CF8FF' : '#4CC8E8';
          ctx.fillRect(px < 0 ? px + width : px, py, 2, 2);
        }
      } else if (biome === 'SEWER') {
        // Dripping water beads + emerald canal sparkle
        if (i < 6) {
          const px = 20 + ((s1 * 3) % Math.max(1, width - 40));
          const py = 24 + ((frameCount * 2 + s2) % 74);
          ctx.fillStyle = '#7CE4C8';
          ctx.fillRect(px, py, 1, 3);
        } else {
          const px = (s1 * 2 + (frameCount >> 1)) % width;
          const py = 89 + (i % 9);
          if (((frameCount >> 3) + i) & 1) {
            ctx.fillStyle = '#8CF2D4';
            ctx.fillRect(px, py, 4, 1);
          }
        }
      } else if (biome === 'DESERT') {
        // Wind-blown golden sand streaks
        const px = (s1 * 3 + frameCount * 2) % width;
        const py = 74 + (s2 % 78);
        ctx.fillStyle = tod === 3 ? '#7B8CB2' : '#FCE4A2';
        ctx.fillRect(px, py, 4, 1);
      } else if (biome === 'SEA' || biome === 'PARADISE') {
        // Sunlit/moonlit water specular glints & sea spray
        const px = (s1 * 2 + (frameCount >> 2)) % width;
        const py = (biome === 'SEA' ? 66 : 60) + (s2 % 34);
        if (((frameCount >> 3) + i) % 3 === 0) {
          ctx.fillStyle = tod === 3 ? '#A8D4FA' : '#FFFFFF';
          ctx.fillRect(px, py, 4, 1);
        }
      } else if (biome === 'FOREST') {
        // Falling autumn/emerald canopy leaves
        const px = (s1 * 2 + Math.floor(Math.sin(frameCount * 0.05 + i) * 9) + (frameCount >> 2)) % width;
        const py = (s2 + (frameCount >> 1)) % 148;
        ctx.fillStyle = tod === 3 ? '#7CE8A8' : (i & 1 ? '#F2A444' : '#7EC864');
        ctx.fillRect(px < 0 ? px + width : px, py, 2, 2);
      } else if (biome === 'TOWN') {
        // Warm floating lantern motes / dusk fireflies
        const px = (s1 * 2 + Math.floor(Math.sin(frameCount * 0.03 + i) * 6)) % width;
        const py = 46 + ((s2 + (frameCount >> 2)) % 100);
        if (tod >= 2 || (i & 1) === 0) {
          ctx.fillStyle = tod >= 2 ? '#FFE478' : '#FFF4C8';
          ctx.fillRect(px < 0 ? px + width : px, py, 2, 1);
        }
      } else {
        // MEADOW: Drifting wildflower petals (or glowing fireflies at night!)
        const px = (s1 * 2 + (frameCount >> 1) + Math.floor(Math.sin(frameCount * 0.04 + i) * 5)) % width;
        const py = (s2 + (frameCount >> 2)) % 146;
        if (tod === 3) {
          if (((frameCount + i * 17) & 31) < 18) {
            ctx.fillStyle = '#E8FF88';
            ctx.fillRect(px < 0 ? px + width : px, py, 2, 2);
          }
        } else {
          ctx.fillStyle = (i & 1) === 0 ? '#FFF6D6' : '#F6A8B0';
          ctx.fillRect(px < 0 ? px + width : px, py, 2, 1);
        }
      }
    }
  }

  private renderBattleScene(
    ctx: CanvasRenderingContext2D,
    packet: PpuFramePacket,
    atlas: PixelAtlas,
    party: PartyMemberState[]
  ): void {
    const { width, height, frameCount, battle, timeOfDay } = packet;
    const biome = battle.biome;

    // 1. Hand-Pixelated 60-Color 16-Bit 3/4 Isometric Battle Stage (rows 0..159)
    this.ensureBattleBgDecoded(biome, timeOfDay);
    const srcX = width < BATTLE_BG_W ? (BATTLE_BG_W - width) >> 1 : 0;
    ctx.drawImage(this.battleBgCanvas, srcX, 0, width, BATTLE_BG_H, 0, 0, width, BATTLE_BG_H);

    // Grounded dark framing beneath stage (behind bottom command box rows 160..height)
    if (height > BATTLE_BG_H) {
      ctx.fillStyle = '#0D101A';
      ctx.fillRect(0, BATTLE_BG_H, width, height - BATTLE_BG_H);
    }

    // 2. Dynamic Biome Ambient Particles & Atmospheric Shimmer
    this.renderBattleAtmosphere(ctx, biome, timeOfDay, width, frameCount);


    // 3. Draw Rowan in Rear Support Stance when a Familiar is active!
    if (battle.activeSlot !== 0) {
      const rowanImg = atlas.getSprite('hero', 3, (frameCount >> 5) & 1);
      this.drawShadow(ctx, battle.wizardBackX, battle.wizardBackY, 14);
      ctx.drawImage(
        rowanImg,
        Math.round(battle.wizardBackX - rowanImg.width / 2),
        Math.round(battle.wizardBackY - rowanImg.height + 2)
      );
      // Pip hopping cheerfully on the ground behind Rowan (Mr. Drippy style)!
      const hopPhase = (frameCount % 44) / 44;
      const pipHop = hopPhase < 0.36 ? Math.round(Math.sin((hopPhase / 0.36) * Math.PI) * 6) : 0;
      const pipFrame = hopPhase >= 0.36 && hopPhase < 0.48 ? 2 : pipHop >= 2 ? 1 : 0;
      const pipImg = atlas.getSprite('pip', 3, pipFrame);
      this.drawShadow(ctx, battle.wizardBackX - 16, battle.wizardBackY + 1, 10);
      ctx.drawImage(
        pipImg,
        Math.round(battle.wizardBackX - 24),
        Math.round(battle.wizardBackY - 14 - pipHop)
      );
    }

    // 4. Soul-Arc Light Ribbon during Ni No Kuni Familiar Hot-Swap!
    if (battle.phase === 'SWAP_ARC') {
      const t = battle.swapArcProgress;
      ctx.save();
      ctx.strokeStyle = '#F5B841';
      ctx.lineWidth = 2;
      ctx.beginPath();
      ctx.moveTo(battle.wizardBackX + 4, battle.wizardBackY - 12);
      const midX = (battle.wizardBackX + battle.heroX) * 0.5;
      const midY = Math.min(battle.wizardBackY, battle.heroY) - 42;
      ctx.quadraticCurveTo(midX, midY, battle.heroX, battle.heroY - 12);
      ctx.stroke();

      // Luminous traveling soul-orb along the quadratic curve
      const inv = 1 - t;
      const orbX = inv * inv * (battle.wizardBackX + 4) + 2 * inv * t * midX + t * t * battle.heroX;
      const orbY = inv * inv * (battle.wizardBackY - 12) + 2 * inv * t * midY + t * t * (battle.heroY - 12);
      ctx.fillStyle = '#FFF6CC';
      ctx.fillRect(Math.round(orbX - 4), Math.round(orbY - 4), 8, 8);
      ctx.fillStyle = '#5AD2F4';
      ctx.fillRect(Math.round(orbX - 2), Math.round(orbY - 2), 4, 4);
      ctx.restore();
    }

    // 5. Active Frontline Party Combatant (Hero or Familiar)
    const activeMember = party[battle.activeSlot] ?? party[0];
    if (battle.phase !== 'SWAP_ARC' || battle.swapArcProgress > 0.72) {
      const sprImg = atlas.getSprite(
        activeMember.spriteId,
        activeMember.slot === 0 ? 3 : 0,
        (frameCount >> 4) & 1
      );
      this.drawShadow(ctx, battle.heroX, battle.heroY, 18);

      // Guarding aura shield ring
      if (battle.heroGuarding) {
        ctx.strokeStyle = '#5AD2F4';
        ctx.lineWidth = 1;
        ctx.beginPath();
        ctx.ellipse(battle.heroX, battle.heroY - 10, 14, 15, 0, 0, Math.PI * 2);
        ctx.stroke();
      }

      this.drawScaledSprite(
        ctx,
        sprImg,
        battle.heroX,
        battle.heroY,
        battle.heroScaleXFp,
        battle.heroScaleYFp,
        false,
        battle.heroFlashFrames > 0
      );
    }

    // 6. Living Enemies + Target Reticle + Spell Locks
    battle.enemies.forEach((enemy, idx) => {
      if (!enemy.alive) return;
      this.drawBattleEnemy(
        ctx,
        enemy,
        idx === battle.selectedEnemy && battle.phase === 'COMMAND',
        atlas,
        frameCount
      );
    });

    // 6.5. Sea-of-Stars Choreographed Attack & Parry VFX
    this.renderBattleVfx(ctx, packet);

    // 7. Battle Screen-Space Particles
    this.renderParticles(ctx, packet, true);

    // 8. Diegetic Sea of Stars-Style Timed Hit / Parry Ring OR Expanding Serenade Harmony Ripple!
    if (battle.timedRing.active) {
      const tr = battle.timedRing;
      const isParry = tr.kind === 'PARRY';
      const isSerenade = tr.kind === 'SERENADE';
      const inSweet = tr.progress >= tr.sweetStart && tr.progress <= tr.sweetEnd;

      ctx.save();
      if (isSerenade) {
        /* Expanding rose-gold Harmony Ripple + orbiting musical sparkles (distinct from combat rings!) */
        const targetR = 23;
        const waveR = Math.max(5, Math.round(5 + Math.min(1.05, tr.progress) * (targetR - 4)));
        if (inSweet || tr.result === 'PERFECT') {
          ctx.fillStyle = tr.result === 'PERFECT' ? 'rgba(255, 244, 196, 0.34)' : 'rgba(255, 107, 157, 0.22)';
          ctx.beginPath();
          ctx.arc(tr.x, tr.y, targetR, 0, Math.PI * 2);
          ctx.fill();
        }
        ctx.strokeStyle = inSweet ? '#FFE478' : '#FF8CB6';
        ctx.lineWidth = 1.5;
        ctx.setLineDash([3, 3]);
        ctx.beginPath();
        ctx.arc(tr.x, tr.y, targetR, 0, Math.PI * 2);
        ctx.stroke();
        ctx.setLineDash([]);

        ctx.strokeStyle = tr.result === 'PERFECT' ? '#FFFFFF' : inSweet ? '#FFF4C8' : '#FF6B9D';
        ctx.lineWidth = inSweet || tr.result === 'PERFECT' ? 2.5 : 1.75;
        ctx.beginPath();
        ctx.arc(tr.x, tr.y, waveR, 0, Math.PI * 2);
        ctx.stroke();

        const ang = frameCount * 0.16;
        const sx1 = tr.x + Math.cos(ang) * waveR;
        const sy1 = tr.y + Math.sin(ang) * waveR;
        const sx2 = tr.x - Math.cos(ang) * waveR;
        const sy2 = tr.y - Math.sin(ang) * waveR;
        ctx.fillStyle = '#FFF4B8';
        ctx.fillRect(Math.round(sx1 - 1.5), Math.round(sy1 - 1.5), 3, 3);
        ctx.fillStyle = '#FFC2D8';
        ctx.fillRect(Math.round(sx2 - 1.5), Math.round(sy2 - 1.5), 3, 3);

        if (inSweet && tr.result === 'NONE') {
          ctx.font = 'bold 8px monospace';
          const cue = battle.bannerText.includes('Beat 2') ? 'ECHO HEART!' : 'HARMONIZE!';
          const cw = ctx.measureText(cue).width;
          ctx.fillStyle = '#141824';
          ctx.fillRect(Math.round(tr.x - cw / 2 - 4), Math.round(tr.y - 32), Math.ceil(cw + 8), 11);
          ctx.strokeStyle = '#FFE478';
          ctx.lineWidth = 1;
          ctx.strokeRect(Math.round(tr.x - cw / 2 - 4) + 0.5, Math.round(tr.y - 32) + 0.5, Math.ceil(cw + 7), 10);
          ctx.fillStyle = '#FFF4C8';
          ctx.textBaseline = 'top';
          ctx.fillText(cue, Math.round(tr.x - cw / 2), Math.round(tr.y - 30));
        }
      } else {
        const baseR = 10;
        const shrinkR = Math.max(baseR - 2, Math.round(baseR + (1 - Math.min(1.06, tr.progress)) * 26));
        const accentColor = isParry ? '#5AD2F4' : '#F5B841';
        const sweetColor = isParry ? '#5AD2F4' : '#FFF1A8';
        const dimColor = isParry ? '#3B82B8' : '#D4942A';

        if (inSweet || tr.result === 'PERFECT') {
          ctx.fillStyle =
            tr.result === 'PERFECT'
              ? 'rgba(255, 255, 255, 0.42)'
              : isParry
                ? 'rgba(90, 210, 244, 0.25)'
                : 'rgba(245, 184, 65, 0.28)';
          ctx.beginPath();
          ctx.arc(tr.x, tr.y, baseR + (tr.result === 'PERFECT' ? 5 : 2), 0, Math.PI * 2);
          ctx.fill();
        }
        // Target inner anchor circle
        ctx.strokeStyle = accentColor;
        ctx.lineWidth = 1.5;
        ctx.beginPath();
        ctx.arc(tr.x, tr.y, baseR, 0, Math.PI * 2);
        ctx.stroke();

        // Contracting timing ring (blazes bright inside sweet spot!)
        ctx.strokeStyle = tr.result === 'PERFECT' ? '#FFFFFF' : inSweet ? sweetColor : dimColor;
        ctx.lineWidth = inSweet || tr.result === 'PERFECT' ? 2.5 : 1.5;
        ctx.beginPath();
        ctx.arc(tr.x, tr.y, shrinkR, 0, Math.PI * 2);
        ctx.stroke();

        // Micro cue prompt when inside sweet spot
        if (inSweet && tr.result === 'NONE') {
          ctx.font = 'bold 8px monospace';
          const cue = isParry ? 'PARRY!' : 'STRIKE!';
          const cw = ctx.measureText(cue).width;
          ctx.fillStyle = '#141824';
          ctx.fillRect(Math.round(tr.x - cw / 2 - 4), Math.round(tr.y - 24), Math.ceil(cw + 8), 11);
          ctx.strokeStyle = sweetColor;
          ctx.lineWidth = 1;
          ctx.strokeRect(Math.round(tr.x - cw / 2 - 4) + 0.5, Math.round(tr.y - 24) + 0.5, Math.ceil(cw + 7), 10);
          ctx.fillStyle = sweetColor;
          ctx.textBaseline = 'top';
          ctx.fillText(cue, Math.round(tr.x - cw / 2), Math.round(tr.y - 22));
        }
      }
      ctx.restore();
    }

    // 9. Floating Damage / Critical / Lock-Break Numbers
    this.renderFloatingTexts(ctx, packet, false);

    // 10. Top Center Crisp Pixel Banner (e.g. "SOLAR SLAM!" / "BRIAR WARDEN!")
    if (battle.bannerFrames > 0 && battle.bannerText) {
      ctx.font = 'bold 8px monospace';
      const bw = Math.ceil(ctx.measureText(battle.bannerText).width) + 16;
      const bx = Math.round((width - bw) / 2);
      ctx.fillStyle = 'rgba(20, 24, 38, 0.92)';
      ctx.fillRect(bx, 6, bw, 14);
      ctx.strokeStyle = '#F5B841';
      ctx.lineWidth = 1;
      ctx.strokeRect(bx + 0.5, 6.5, bw - 1, 13);
      ctx.fillStyle = '#FFF6CC';
      ctx.textBaseline = 'top';
      ctx.fillText(battle.bannerText, bx + 8, 9);
    }
  }

  private renderBattleVfx(ctx: CanvasRenderingContext2D, packet: PpuFramePacket): void {
    const v = packet.battle.vfx;
    if (v.kind === 'NONE' || v.dur <= 0) return;
    // v.timer counts UP from 0 -> v.dur in engine/core/hearth_core.c
    const p = Math.max(0, Math.min(1, v.timer / v.dur));
    const cx = v.x + (v.tx - v.x) * p;
    const cy = v.y + (v.ty - v.y) * p;
    const actorOam = packet.sprites.find(
      (o) => o.dir === 3 && (packet.battle.activeSlot === 0 || o.spriteId !== 'hero'),
    );
    const hx = actorOam ? actorOam.x : cx;
    const hy = actorOam ? actorOam.y - 12 : cy;

    ctx.save();
    switch (v.kind) {
      case 'STAFF_ARC': {
        if (p >= 0.35) {
          const sp = (p - 0.35) / 0.65;
          ctx.strokeStyle = '#FFF6CC';
          ctx.lineWidth = 2.5;
          ctx.beginPath();
          ctx.arc(v.tx - 4, v.ty - 4, 12 + sp * 10, -Math.PI * 0.8 + sp * 0.5, Math.PI * 0.25 + sp * 0.5);
          ctx.stroke();
          ctx.strokeStyle = '#F5B841';
          ctx.lineWidth = 1.5;
          ctx.beginPath();
          ctx.arc(v.tx - 4, v.ty - 4, 8 + sp * 7, -Math.PI * 0.65 + sp * 0.5, Math.PI * 0.35 + sp * 0.5);
          ctx.stroke();
        }
        break;
      }
      case 'ACORN_SPIN': {
        const ang = packet.frameCount * 0.38;
        ctx.strokeStyle = '#8CD674';
        ctx.lineWidth = 2;
        ctx.beginPath();
        ctx.arc(hx, hy, 16, ang, ang + Math.PI * 1.5);
        ctx.stroke();
        for (let k = 0; k < 4; k++) {
          const a = ang + (k * Math.PI) / 2;
          const ox = hx + Math.cos(a) * 18;
          const oy = hy + Math.sin(a) * 13;
          ctx.fillStyle = k % 2 === 0 ? '#8CD674' : '#FFF1A8';
          ctx.fillRect(Math.round(ox - 3), Math.round(oy - 2), 6, 4);
        }
        break;
      }
      case 'SOLAR_METEOR': {
        // Blazing meteor plummeting straight down from the top of the sky onto target!
        const mx = v.tx;
        const my = 6 + (v.ty - 6) * p;
        for (let t = 1; t <= 4; t++) {
          ctx.fillStyle = `rgba(232, 106, 74, ${(0.45 - t * 0.08).toFixed(2)})`;
          ctx.beginPath();
          ctx.ellipse(
            mx + (t % 2 === 0 ? 2 : -2),
            my - t * 9,
            Math.max(2, 13 - t * 2),
            Math.max(3, 15 - t * 2),
            0,
            0,
            Math.PI * 2,
          );
          ctx.fill();
        }
        ctx.fillStyle = 'rgba(232, 106, 74, 0.55)';
        ctx.beginPath();
        ctx.arc(mx, my, 15, 0, Math.PI * 2);
        ctx.fill();
        ctx.fillStyle = '#FFE066';
        ctx.beginPath();
        ctx.arc(mx, my, 9, 0, Math.PI * 2);
        ctx.fill();
        ctx.strokeStyle = '#FFF6CC';
        ctx.lineWidth = 1.5;
        ctx.beginPath();
        ctx.arc(mx, my, 17 + (packet.frameCount & 3), 0, Math.PI * 2);
        ctx.stroke();
        if (p > 0.72) {
          const shock = (p - 0.72) * 135;
          ctx.strokeStyle = '#FFE066';
          ctx.lineWidth = 2;
          ctx.beginPath();
          ctx.ellipse(v.tx, v.ty + 4, shock + 6, shock * 0.45 + 3, 0, 0, Math.PI * 2);
          ctx.stroke();
        }
        break;
      }
      case 'STAR_BOLT': {
        // 3 staggered homing star bolts weaving in a sine-wave ribbon!
        for (let k = 0; k < 3; k++) {
          const kp = p - k * 0.14;
          if (kp < 0) continue;
          const bx = v.x + (v.tx - v.x) * kp;
          const by = v.y + (v.ty - v.y) * kp - Math.sin(kp * Math.PI * 2) * 18;
          const r = k === 0 ? 9 : 6;
          ctx.fillStyle = `rgba(90, 210, 244, ${(0.5 - k * 0.1).toFixed(2)})`;
          ctx.beginPath();
          ctx.arc(bx, by, r, 0, Math.PI * 2);
          ctx.fill();
          ctx.fillStyle = '#FFFFFF';
          ctx.fillRect(Math.round(bx - 2), Math.round(by - 2), 5, 5);
          ctx.strokeStyle = '#FFF6CC';
          ctx.lineWidth = 1;
          ctx.beginPath();
          ctx.moveTo(bx - r, by);
          ctx.lineTo(bx + r, by);
          ctx.moveTo(bx, by - r);
          ctx.lineTo(bx, by + r);
          ctx.stroke();
        }
        break;
      }
      case 'PRISM_NOVA': {
        // 4-way expanding diamond shockwave + crystal nodes!
        const r1 = 6 + p * 34;
        const r2 = 4 + p * 20;
        ctx.fillStyle = `rgba(90, 210, 244, ${(0.38 * (1 - p)).toFixed(2)})`;
        ctx.beginPath();
        ctx.arc(v.tx, v.ty, r2, 0, Math.PI * 2);
        ctx.fill();
        ctx.strokeStyle = '#FFF1A8';
        ctx.lineWidth = 1.5;
        ctx.beginPath();
        ctx.moveTo(v.tx, v.ty - r1);
        ctx.lineTo(v.tx + r1, v.ty);
        ctx.lineTo(v.tx, v.ty + r1);
        ctx.lineTo(v.tx - r1, v.ty);
        ctx.closePath();
        ctx.stroke();
        ctx.fillStyle = '#FFF6CC';
        ctx.fillRect(Math.round(v.tx - 3), Math.round(v.ty - r1 - 3), 6, 6);
        ctx.fillRect(Math.round(v.tx - 3), Math.round(v.ty + r1 - 3), 6, 6);
        ctx.fillRect(Math.round(v.tx - r1 - 3), Math.round(v.ty - 3), 6, 6);
        ctx.fillRect(Math.round(v.tx + r1 - 3), Math.round(v.ty - 3), 6, 6);
        break;
      }
      case 'ENEMY_CLAW': {
        ctx.strokeStyle = '#E85272';
        ctx.lineWidth = 2;
        for (let k = -1; k <= 1; k++) {
          ctx.beginPath();
          ctx.moveTo(cx - 10, cy - 8 + k * 4);
          ctx.lineTo(cx + 10, cy + 8 + k * 4);
          ctx.stroke();
        }
        break;
      }
      case 'GUARD_SHIELD': {
        const r = 14 + p * 10;
        ctx.fillStyle = `rgba(90, 210, 244, ${(0.38 * (1 - p * 0.5)).toFixed(2)})`;
        ctx.beginPath();
        ctx.ellipse(v.x, v.y, r - 2, r + 2, 0, 0, Math.PI * 2);
        ctx.fill();
        ctx.strokeStyle = '#FFFFFF';
        ctx.lineWidth = 2;
        ctx.beginPath();
        ctx.ellipse(v.x, v.y, r, r + 3, 0, 0, Math.PI * 2);
        ctx.stroke();
        break;
      }
      case 'HEAL_BLOOM': {
        const r = 10 + p * 20;
        ctx.fillStyle = `rgba(116, 214, 128, ${(0.32 * (1 - p)).toFixed(2)})`;
        ctx.beginPath();
        ctx.ellipse(v.x, v.y, r, r * 0.55, 0, 0, Math.PI * 2);
        ctx.fill();
        ctx.strokeStyle = '#FFF1A8';
        ctx.lineWidth = 1.5;
        ctx.beginPath();
        ctx.ellipse(v.x, v.y - p * 18, r * 0.7, r * 0.35, 0, 0, Math.PI * 2);
        ctx.stroke();
        for (let k = 0; k < 4; k++) {
          const a = packet.frameCount * 0.2 + (k * Math.PI) / 2;
          const ox = v.x + Math.sin(a) * 16;
          const oy = v.y + 6 - p * 32 - k * 4;
          ctx.fillStyle = k % 2 === 0 ? '#74D680' : '#FFF1A8';
          ctx.fillRect(Math.round(ox - 2), Math.round(oy - 2), 4, 4);
        }
        break;
      }
      case 'FLAME_WHEEL': {
        // 4 blazing fireballs orbiting rapidly around the dashing attacker!
        const rot = packet.frameCount * 0.42;
        ctx.strokeStyle = '#FF9F38';
        ctx.lineWidth = 2;
        ctx.beginPath();
        ctx.ellipse(hx, hy, 19, 14, 0, 0, Math.PI * 2);
        ctx.stroke();
        for (let k = 0; k < 4; k++) {
          const a = rot + (k * Math.PI) / 2;
          const ox = hx + Math.cos(a) * 19;
          const oy = hy + Math.sin(a) * 14;
          ctx.fillStyle = 'rgba(242, 92, 42, 0.65)';
          ctx.beginPath();
          ctx.arc(ox, oy, 7, 0, Math.PI * 2);
          ctx.fill();
          ctx.fillStyle = '#FFF4B8';
          ctx.fillRect(Math.round(ox - 2), Math.round(oy - 2), 5, 5);
        }
        break;
      }
      case 'FROST_SHARD': {
        // 3 diagonal icicle spears raining from the upper sky onto target!
        for (let k = 0; k < 3; k++) {
          const kp = Math.max(0, Math.min(1, p * 1.15 - k * 0.11));
          const sx = v.tx - 44 + kp * 44 + (k - 1) * 11;
          const sy = v.ty - 62 + kp * 62 - k * 6;
          ctx.fillStyle = '#8CF2FF';
          ctx.beginPath();
          ctx.moveTo(sx + 5, sy + 7);
          ctx.lineTo(sx + 1, sy - 3);
          ctx.lineTo(sx - 5, sy - 7);
          ctx.lineTo(sx - 2, sy + 2);
          ctx.closePath();
          ctx.fill();
          ctx.fillStyle = '#FFFFFF';
          ctx.fillRect(Math.round(sx - 1), Math.round(sy - 1), 3, 3);
        }
        if (p > 0.7) {
          const burst = (p - 0.7) * 72;
          ctx.strokeStyle = '#B8FAFF';
          ctx.lineWidth = 1.5;
          ctx.beginPath();
          ctx.arc(v.tx, v.ty, 6 + burst, 0, Math.PI * 2);
          ctx.stroke();
        }
        break;
      }
      case 'LASER_BEAM': {
        const beamW = p < 0.2 ? 3 : p < 0.8 ? 8 : 4;
        ctx.strokeStyle = '#5AD2F4';
        ctx.lineWidth = 2;
        ctx.beginPath();
        ctx.arc(v.x, v.y, 8 + (packet.frameCount & 3), 0, Math.PI * 2);
        ctx.stroke();
        ctx.strokeStyle = 'rgba(90, 210, 244, 0.55)';
        ctx.lineWidth = beamW + 4;
        ctx.beginPath();
        ctx.moveTo(v.x, v.y);
        ctx.lineTo(cx, cy);
        ctx.stroke();
        ctx.strokeStyle = '#FFF6CC';
        ctx.lineWidth = beamW;
        ctx.beginPath();
        ctx.moveTo(v.x, v.y);
        ctx.lineTo(cx, cy);
        ctx.stroke();
        ctx.fillStyle = '#FFFFFF';
        ctx.beginPath();
        ctx.arc(cx, cy, 4 + beamW * 0.7, 0, Math.PI * 2);
        ctx.fill();
        break;
      }
      case 'HEART_SERENADE': {
        for (let k = 0; k < 3; k++) {
          const kp = p * 1.2 - k * 0.14;
          if (kp < 0) continue;
          const ck = Math.min(1, kp);
          const hx2 = v.x + (v.tx - v.x) * ck;
          const hy2 =
            v.y + (v.ty - v.y) * ck - Math.sin(ck * Math.PI) * 26 + Math.sin(ck * Math.PI * 4 + k * 2) * 6;
          this.drawPixelHeart(ctx, Math.round(hx2), Math.round(hy2), k === 1 ? '#FFF1A8' : '#FF6B9D');
        }
        if (p > 0.55) {
          const r = 8 + (p - 0.55) * 44;
          ctx.strokeStyle = `rgba(255, 107, 157, ${(1 - (p - 0.55) * 1.8).toFixed(2)})`;
          ctx.lineWidth = 1.5;
          ctx.beginPath();
          ctx.arc(v.tx, v.ty - 6, r, 0, Math.PI * 2);
          ctx.stroke();
        }
        break;
      }
      default:
        break;
    }
    ctx.restore();
  }

  private drawPixelHeart(ctx: CanvasRenderingContext2D, cx: number, cy: number, color: string): void {
    ctx.fillStyle = '#18101C';
    ctx.fillRect(cx - 5, cy - 3, 10, 5);
    ctx.fillRect(cx - 3, cy + 2, 6, 2);
    ctx.fillStyle = color;
    ctx.fillRect(cx - 4, cy - 3, 3, 3);
    ctx.fillRect(cx + 1, cy - 3, 3, 3);
    ctx.fillRect(cx - 3, cy - 1, 6, 3);
    ctx.fillRect(cx - 2, cy + 2, 4, 1);
    ctx.fillRect(cx - 1, cy + 3, 2, 1);
    ctx.fillStyle = '#FFE4EE';
    ctx.fillRect(cx - 3, cy - 2, 1, 1);
  }

  private drawBattleEnemy(
    ctx: CanvasRenderingContext2D,
    enemy: BattleEnemyState,
    isTargeted: boolean,
    atlas: PixelAtlas,
    frameCount: number
  ): void {
    const sprImg = atlas.getSprite(enemy.spriteId, 0, (enemy.animFrame >> 4) & 1);
    const shadowW = enemy.isBoss ? 30 : 18;
    this.drawShadow(ctx, enemy.x, enemy.y, shadowW);

    // Charmed (Tameable!) pink heart aura
    if (enemy.charmed) {
      const pulse = 1 + Math.sin(frameCount * 0.16) * 2;
      ctx.save();
      ctx.strokeStyle = 'rgba(255, 107, 157, 0.85)';
      ctx.lineWidth = 1.5;
      ctx.beginPath();
      ctx.ellipse(enemy.x, enemy.y - 10, 14 + pulse, 15 + pulse, 0, 0, Math.PI * 2);
      ctx.stroke();
      ctx.restore();
    }

    const recoilX = enemy.hurtFrames > 0 ? ((enemy.hurtFrames & 2) ? 2 : -2) : 0;
    this.drawScaledSprite(
      ctx,
      sprImg,
      enemy.x + recoilX,
      enemy.y,
      enemy.scaleXFp,
      enemy.scaleYFp,
      false,
      enemy.flashFrames > 0
    );

    const topY = enemy.y - sprImg.height - 4;

    // Compact enemy HP bar
    const barW = enemy.isBoss ? 36 : 24;
    const barX = Math.round(enemy.x - barW / 2);
    const hpRatio = Math.max(0, enemy.hp / enemy.maxHp);
    ctx.fillStyle = '#181C28';
    ctx.fillRect(barX - 1, enemy.y + 4, barW + 2, 5);
    ctx.fillStyle = enemy.charmed ? '#FF6B9D' : enemy.staggered ? '#F5B841' : '#E04E4E';
    ctx.fillRect(barX, enemy.y + 5, Math.round(barW * hpRatio), 3);

    // Floating Ni no Kuni Heart & "SMITTEN!" tag above charmed foes
    if (enemy.charmed) {
      const hBob = Math.round(Math.sin(frameCount * 0.18) * 2);
      this.drawPixelHeart(ctx, Math.round(enemy.x), Math.round(topY - 7 + hBob), '#FF6B9D');
      ctx.font = 'bold 7px monospace';
      const tag = 'SMITTEN!';
      const tw = ctx.measureText(tag).width;
      ctx.fillStyle = '#241222';
      ctx.fillRect(Math.round(enemy.x - tw / 2 - 2), Math.round(enemy.y + 10), Math.ceil(tw + 4), 9);
      ctx.fillStyle = '#FF9EC2';
      ctx.textBaseline = 'top';
      ctx.fillText(tag, Math.round(enemy.x - tw / 2), Math.round(enemy.y + 11));
    }

    // Crisp Target Selector Pointer
    if (isTargeted) {
      const bob = Math.round(Math.sin(frameCount * 0.2) * 2);
      const py = topY - (enemy.locks.length > 0 || enemy.charmed ? 16 : 4) + bob;
      ctx.fillStyle = '#181C28';
      ctx.fillRect(enemy.x - 4, py - 4, 8, 6);
      ctx.fillStyle = enemy.charmed ? '#FF6B9D' : '#F5B841';
      ctx.fillRect(enemy.x - 3, py - 3, 6, 2);
      ctx.fillRect(enemy.x - 2, py - 1, 4, 2);
      ctx.fillRect(enemy.x - 1, py + 1, 2, 1);
    }

    // Sea of Stars-Style Spell Lock Icons above charging enemies!
    if (enemy.chargeTurns > 0 && enemy.locks.length > 0 && !enemy.charmed) {
      const lockSpacing = 12;
      const totalW = enemy.locks.length * lockSpacing;
      const startX = Math.round(enemy.x - totalW / 2 + 1);
      const ly = topY - 10;

      // Countdown turns pip
      ctx.fillStyle = '#191421';
      ctx.fillRect(startX - 11, ly, 10, 10);
      ctx.fillStyle = '#E04E4E';
      ctx.font = 'bold 8px monospace';
      ctx.textBaseline = 'top';
      ctx.fillText(String(enemy.chargeTurns), startX - 8, ly + 1);

      enemy.locks.forEach((lk, i) => {
        const lx = startX + i * lockSpacing;
        const broken = enemy.brokenLocks[i];
        this.drawLockIcon(ctx, lx, ly, lk, broken);
      });
    }
  }

  private drawLockIcon(
    ctx: CanvasRenderingContext2D,
    x: number,
    y: number,
    kind: LockKind,
    broken: boolean
  ): void {
    ctx.fillStyle = broken ? 'rgba(28, 32, 46, 0.5)' : '#1C2234';
    ctx.fillRect(x, y, 10, 10);
    ctx.strokeStyle = broken
      ? '#475066'
      : kind === 'SWORD'
        ? '#E8DEC8'
        : kind === 'SUN'
          ? '#F5B841'
          : '#5AD2F4';
    ctx.lineWidth = 1;
    ctx.strokeRect(x + 0.5, y + 0.5, 9, 9);

    if (broken) {
      ctx.fillStyle = '#525C73';
      ctx.fillRect(x + 2, y + 4, 6, 1);
      return;
    }

    if (kind === 'SWORD') {
      ctx.fillStyle = '#EAE0C8';
      ctx.fillRect(x + 6, y + 2, 2, 2);
      ctx.fillRect(x + 5, y + 3, 2, 2);
      ctx.fillRect(x + 4, y + 4, 2, 2);
      ctx.fillStyle = '#E04E4E';
      ctx.fillRect(x + 2, y + 6, 3, 2);
    } else if (kind === 'SUN') {
      ctx.fillStyle = '#F5B841';
      ctx.fillRect(x + 3, y + 3, 4, 4);
      ctx.fillStyle = '#FFF6CC';
      ctx.fillRect(x + 4, y + 4, 2, 2);
      ctx.fillRect(x + 4, y + 1, 2, 1);
      ctx.fillRect(x + 4, y + 8, 2, 1);
      ctx.fillRect(x + 1, y + 4, 1, 2);
      ctx.fillRect(x + 8, y + 4, 1, 2);
    } else {
      ctx.fillStyle = '#5AD2F4';
      ctx.fillRect(x + 4, y + 2, 2, 6);
      ctx.fillRect(x + 2, y + 4, 6, 2);
      ctx.fillStyle = '#FFFFFF';
      ctx.fillRect(x + 4, y + 4, 2, 2);
    }
  }

  /* ========================================================================
   * OAM SPRITE & PARTICLE HELPERS
   * ======================================================================== */
  private drawShadow(ctx: CanvasRenderingContext2D, cx: number, cy: number, w: number): void {
    ctx.fillStyle = 'rgba(18, 22, 32, 0.36)';
    ctx.fillRect(Math.round(cx - w / 2), Math.round(cy - 2), w, 4);
    ctx.fillRect(Math.round(cx - w / 2 + 2), Math.round(cy - 3), w - 4, 6);
  }

  private drawOamSprite(
    ctx: CanvasRenderingContext2D,
    spr: OamSprite,
    atlas: PixelAtlas,
    frameCount: number
  ): void {
    const img = atlas.getSprite(spr.spriteId, spr.dir, spr.frame);

    // Radiant or Hollow ground aura ring for Heart-Mending NPCs!
    if (spr.aura === 'RADIANT_COURAGE' || spr.aura === 'HOLLOW_FEAR' || spr.aura === 'MENDED') {
      const pulse = Math.sin(frameCount * 0.1) * 1.5;
      ctx.save();
      ctx.strokeStyle =
        spr.aura === 'HOLLOW_FEAR'
          ? 'rgba(158, 118, 204, 0.85)'
          : spr.aura === 'RADIANT_COURAGE'
            ? 'rgba(245, 184, 65, 0.9)'
            : 'rgba(116, 180, 97, 0.55)';
      ctx.lineWidth = 1;
      ctx.beginPath();
      ctx.ellipse(spr.x, spr.y - 1, 10 + pulse, 5 + pulse * 0.5, 0, 0, Math.PI * 2);
      ctx.stroke();
      ctx.restore();
    }

    if (spr.shadow) {
      const sw =
        spr.spriteId === 'boss_briar_warden' ||
        spr.spriteId === 'boss_muckmaw' ||
        spr.spriteId === 'boss_ironfang'
          ? 24
          : spr.spriteId === 'hollow_oak'
            ? 20
            : spr.spriteId === 'pip' || spr.spriteId === 'pet_milo' || spr.spriteId === 'bobber'
              ? 8
              : 12;
      const shadowY = spr.spriteId === 'pip' ? spr.sortY : spr.y;
      this.drawShadow(ctx, spr.x, shadowY, sw);
    }

    if (spr.spriteId === 'pip') {
      ctx.save();
      ctx.fillStyle = 'rgba(255, 224, 128, 0.22)';
      ctx.beginPath();
      ctx.ellipse(spr.x, spr.y - 4, 7, 6, 0, 0, Math.PI * 2);
      ctx.fill();
      ctx.restore();
    } else if (spr.spriteId === 'familiar_emberfox') {
      ctx.save();
      ctx.fillStyle = 'rgba(255, 130, 48, 0.22)';
      ctx.beginPath();
      ctx.ellipse(spr.x - 2, spr.y - 9, 10, 8, 0, 0, Math.PI * 2);
      ctx.fill();
      ctx.restore();
    }

    if (spr.rotationDeg !== 0) {
      ctx.save();
      ctx.translate(spr.x, spr.y);
      ctx.rotate((spr.rotationDeg * Math.PI) / 180);
      ctx.drawImage(img, -Math.round(img.width / 2), -Math.round(img.height / 2));
      ctx.restore();
      return;
    }

    this.drawScaledSprite(
      ctx,
      img,
      spr.x,
      spr.y,
      spr.scaleXFp,
      spr.scaleYFp,
      spr.flipX,
      spr.flashWhite
    );
  }

  private drawScaledSprite(
    ctx: CanvasRenderingContext2D,
    img: HTMLCanvasElement | HTMLImageElement,
    anchorX: number,
    anchorY: number,
    scaleXFp: number,
    scaleYFp: number,
    flipX: boolean,
    flashWhite: boolean
  ): void {
    const w = img.width || 16;
    const h = img.height || 16;
    const drawW = Math.max(4, Math.round((w * scaleXFp) / FP_ONE));
    const drawH = Math.max(4, Math.round((h * scaleYFp) / FP_ONE));

    let source: HTMLCanvasElement | HTMLImageElement = img;
    if (flashWhite) {
      // Crisp 16-bit hit-flash silhouette!
      const sw = Math.min(48, w);
      const sh = Math.min(48, h);
      this.scratchCtx.clearRect(0, 0, 48, 48);
      this.scratchCtx.globalCompositeOperation = 'source-over';
      this.scratchCtx.drawImage(img, 0, 0, sw, sh);
      this.scratchCtx.globalCompositeOperation = 'source-in';
      this.scratchCtx.fillStyle = '#FFFFFF';
      this.scratchCtx.fillRect(0, 0, sw, sh);
      this.scratchCtx.globalCompositeOperation = 'source-over';
      source = this.scratchCanvas;
    }

    ctx.save();
    ctx.translate(Math.round(anchorX), Math.round(anchorY));
    if (flipX) ctx.scale(-1, 1);
    if (flashWhite) {
      ctx.drawImage(source, 0, 0, Math.min(48, w), Math.min(48, h), -Math.round(drawW / 2), -drawH + 2, drawW, drawH);
    } else {
      ctx.drawImage(source, -Math.round(drawW / 2), -drawH + 2, drawW, drawH);
    }
    ctx.restore();
  }

  private renderParticles(
    ctx: CanvasRenderingContext2D,
    packet: PpuFramePacket,
    battleOnly: boolean
  ): void {
    for (const p of packet.particles) {
      if (!p.active) continue;
      if (p.screenSpace !== battleOnly) continue;

      const px = (p.fx >> 8) - (battleOnly ? 0 : packet.camX);
      const py = (p.fy >> 8) - (battleOnly ? 0 : packet.camY);
      const alpha = Math.min(1, p.life / Math.max(1, p.maxLife * 0.45));

      ctx.save();
      if (p.kind === 'RIPPLE') {
        const prog = 1 - p.life / Math.max(1, p.maxLife);
        const rx = 3 + prog * 11;
        const ry = 1.5 + prog * 4.5;
        const fade = Math.sin(Math.min(1, prog) * Math.PI);
        ctx.globalAlpha = Math.max(0, Math.min(0.55, fade * 0.62));
        ctx.strokeStyle = p.color;
        ctx.lineWidth = 1;
        ctx.beginPath();
        ctx.ellipse(px, py, rx, ry, 0, 0, Math.PI * 2);
        ctx.stroke();
      } else if (!battleOnly && p.kind === 'SPARK_GOLD' && p.vy === 0 && (p.color === '#DDF5FF' || p.color === '#5AD2F4')) {
        ctx.globalAlpha = alpha * 0.55;
        ctx.fillStyle = p.color;
        ctx.fillRect(px - 1, py, 3, 1);
      } else {
        ctx.globalAlpha = alpha;
        ctx.fillStyle = p.color;
        ctx.fillRect(px, py, p.size, p.size);
      }
      ctx.restore();
    }
  }

  private renderFloatingTexts(
    ctx: CanvasRenderingContext2D,
    packet: PpuFramePacket,
    worldOffset: boolean
  ): void {
    ctx.save();
    ctx.textBaseline = 'top';
    for (const ft of packet.floatingTexts) {
      if (!ft.active) continue;
      const sx = Math.round(ft.x - (worldOffset ? packet.camX : 0));
      const sy = Math.round(ft.y - (worldOffset ? packet.camY : 0));
      const fontSize = ft.scale > 1.1 ? 10 : 8;
      ctx.font = `bold ${fontSize}px monospace`;
      const tw = ctx.measureText(ft.text).width;
      const dx = Math.round(sx - tw / 2);

      // Crisp 1px pixel outline for instant legibility
      ctx.fillStyle = '#11131A';
      ctx.fillText(ft.text, dx - 1, sy);
      ctx.fillText(ft.text, dx + 1, sy);
      ctx.fillText(ft.text, dx, sy - 1);
      ctx.fillText(ft.text, dx, sy + 1);
      ctx.fillStyle = ft.color;
      ctx.fillText(ft.text, dx, sy);
    }
    ctx.restore();
  }
}
