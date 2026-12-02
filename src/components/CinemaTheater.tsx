import React, { useEffect, useRef, useState } from 'react';
import { IntroState } from '../core/types';
import cgAlderbrookDusk from '../assets/images/cinema_ed_alderbrook.jpg';
import cgHollowOakChase from '../assets/images/cinema_ed_oak_chase_1796166094322.jpg';
import cgEvertaleVista from '../assets/images/cinema_ed_evertale_1796166096428.jpg';
import cgShadowGrandma from '../assets/images/cinema_ed_shadow_a_1796166100862.jpg';
import cgBedroomComfort from '../assets/images/cinema_ed_bedroom_1796166105795.jpg';
import cgPipWindow from '../assets/images/cinema_ed_pip_window_1796166107614.jpg';
import cgAtticKeepsake from '../assets/images/cg_attic_keepsake_1795315522510.jpg';
import cgPipDreamReturn from '../assets/images/cg_pip_dream_return_gnome_1795450641504.jpg';
import cgHollowOakAwakens from '../assets/images/cg_hollow_oak_awakens_gnome_1795450642131.jpg';
import cgEvertaleWorldVista from '../assets/images/cg_evertale_world_vista_1795319776319.jpg';
import cgAlderGrandStation from '../assets/images/cg_alder_grand_station_1795877301364.jpg';
import cgAlderGraveyard from '../assets/images/cg_alder_graveyard_1795877304785.jpg';
import cgSilverfallWoods from '../assets/images/cg_silverfall_woods_1795877303799.jpg';
import cgWitchSwampHut from '../assets/images/cg_witch_swamp_hut_1795877305901.jpg';
import cgPortalReach from '../assets/images/cinema_ed_oak_a.jpg';
import cgPortalStep from '../assets/images/cinema_ed_hand_a.jpg';
import cgPortalReachB from '../assets/images/cinema_ed_oak_b.jpg';
import cgPortalStepB from '../assets/images/cinema_ed_hand_b.jpg';
import cgShadowGrandmaB from '../assets/images/cinema_ed_shadow_b_1796166103768.jpg';
import cgPrologueTown from '../assets/images/cinema_ed_town_life_1796175498792.jpg';
import cgPrologueBakery from '../assets/images/cinema_ed_bakery_1796175499719.jpg';
import cgPrologueStream from '../assets/images/cinema_ed_stream_1796175503150.jpg';
import cgPrologueStation from '../assets/images/cinema_ed_grand_terminal_1796177194168.jpg';

const CG_PORTAL_REACH = 14;
const CG_PORTAL_STEP = 15;
const CG_PORTAL_REACH_B = 16;
const CG_PORTAL_STEP_B = 17;
const CG_SHADOW_GRANDMA_B = 18;
const CG_PROLOGUE_TOWN = 19;
const CG_PROLOGUE_BAKERY = 20;
const CG_PROLOGUE_STREAM = 21;
const CG_PROLOGUE_STATION = 22;
const CG_PORTAL_VORTEX = 23;

const CG_PLATES: readonly { src: string; alt: string; fallbackBg: string }[] = [
  {
    src: cgAlderbrookDusk,
    alt: 'Alderbrook mountain rail town at golden dusk',
    fallbackBg: 'linear-gradient(180deg, #1b2242 0%, #5c3f57 55%, #232d2b 100%)',
  },
  {
    src: cgHollowOakChase,
    alt: 'Young Rowan chasing Mido toward the glowing Hollow Oak in Whispering Woods',
    fallbackBg: 'linear-gradient(180deg, #122126 0%, #1d3c34 55%, #3c4d2c 100%)',
  },
  {
    src: cgEvertaleVista,
    alt: 'Sunlit storybook valley of Evertale with windmills and floating paper lanterns',
    fallbackBg: 'linear-gradient(180deg, #27588c 0%, #63a4c7 50%, #4d7b46 100%)',
  },
  {
    src: cgShadowGrandma,
    alt: 'Shadow Grandma emerging beneath a violet eclipse in Evertale',
    fallbackBg: 'linear-gradient(180deg, #130b24 0%, #37154a 55%, #190d26 100%)',
  },
  {
    src: cgBedroomComfort,
    alt: 'Grandma Mara comforting young Rowan in his warm timber bedroom',
    fallbackBg: 'linear-gradient(180deg, #261914 0%, #5e3b24 55%, #231610 100%)',
  },
  {
    src: cgPipWindow,
    alt: 'Pip the lantern sprite glowing outside Rowan’s frosted bedroom window at midnight',
    fallbackBg: 'linear-gradient(180deg, #0d1633 0%, #1d3566 55%, #121c33 100%)',
  },
  {
    src: cgAtticKeepsake,
    alt: 'Rowan opening Grandma Mara’s cedar attic chest to discover Mido’s brass bell and a pressed golden oak leaf',
    fallbackBg: 'linear-gradient(180deg, #2b1d14 0%, #6a4424 52%, #241812 100%)',
  },
  {
    src: cgPipDreamReturn,
    alt: 'Pip the glowing lantern sprite calling out to Rowan in a moonlit mountain dream above autumn ridges',
    fallbackBg: 'linear-gradient(180deg, #0b1430 0%, #1f3d73 55%, #131c36 100%)',
  },
  {
    src: cgHollowOakAwakens,
    alt: 'Rowan and Mido standing before the colossal Hollow Oak as a golden doorway into Evertale opens',
    fallbackBg: 'linear-gradient(180deg, #13212c 0%, #403628 52%, #1d2a20 100%)',
  },
  {
    src: cgEvertaleWorldVista,
    alt: 'Sweeping sunlit panorama of the Evertale Continent with hilltop Sunhill Market, white spires of Castle Aurelia, and winding rivers',
    fallbackBg: 'linear-gradient(180deg, #1d5794 0%, #6eb5d8 48%, #4b8644 100%)',
  },
  {
    src: cgAlderGrandStation,
    alt: 'Alderbrook Grand Terminal with soaring timber-and-marble vaults, golden sunbeams, four-faced brass clock, and idling mountain steam locomotive',
    fallbackBg: 'linear-gradient(180deg, #2b2218 0%, #6a4c2d 52%, #241d16 100%)',
  },
  {
    src: cgAlderGraveyard,
    alt: 'Peaceful autumn Memorial Hill graveyard overlooking snow-capped alpine peaks, mossy stone headstones, and a flower-ringed cenotaph',
    fallbackBg: 'linear-gradient(180deg, #273352 0%, #7d5342 52%, #272420 100%)',
  },
  {
    src: cgSilverfallWoods,
    alt: 'Expansive Silverfall Deepwood alpine forest with twin cascading waterfalls, timber bridges, woodland deer, and glowing autumn sunbeams',
    fallbackBg: 'linear-gradient(180deg, #1b3838 0%, #3a6e54 52%, #1d2d22 100%)',
  },
  {
    src: cgWitchSwampHut,
    alt: 'Mysterious Briarmire Swamp at twilight with cattails, bubbling mud pools, glowing fireflies, and Witch Morwen’s creaky stilt-house cottage',
    fallbackBg: 'linear-gradient(180deg, #141c2c 0%, #264742 52%, #121c18 100%)',
  },
  {
    src: cgPortalReach,
    alt: '90s pixel-art anime Visual Scene: Young Rowan and Mido approaching the blazing golden Hollow Oak portal',
    fallbackBg: 'linear-gradient(180deg, #0d2224 0%, #264838 52%, #18221e 100%)',
  },
  {
    src: cgPortalStep,
    alt: '90s pixel-art anime close-up: Young Rowan reaching his bare hand toward the shimmering golden-cyan portal wall',
    fallbackBg: 'linear-gradient(180deg, #0e1828 0%, #2a5248 52%, #141c24 100%)',
  },
  {
    src: cgPortalReachB,
    alt: '90s pixel-art anime cel: Rowan’s eyes widen in sparkling awe as his red scarf whips and Mido leaps into the portal',
    fallbackBg: 'linear-gradient(180deg, #0d2224 0%, #3a6042 52%, #18221e 100%)',
  },
  {
    src: cgPortalStepB,
    alt: '90s pixel-art anime impact cel: Rowan’s fingertips touch the portal, bursting with concentric ripples and blazing light beams',
    fallbackBg: 'linear-gradient(180deg, #122836 0%, #589c88 52%, #1c2c34 100%)',
  },
  {
    src: cgShadowGrandmaB,
    alt: '90s pixel-art anime impact cel: Shadow Grandma lunging forward with violet lightning beneath the eclipse',
    fallbackBg: 'linear-gradient(180deg, #16092a 0%, #4d1768 52%, #140822 100%)',
  },
  {
    src: cgPrologueTown,
    alt: 'Serene autumn morning along Alderbrook cobblestone main street with townspeople chatting beneath snowy peaks',
    fallbackBg: 'linear-gradient(180deg, #749cb8 0%, #d8b58a 52%, #4a3b2c 100%)',
  },
  {
    src: cgPrologueBakery,
    alt: 'Maple smiling at Alderbrook village bakery doorway holding a warm steaming loaf beside the glowing hearth',
    fallbackBg: 'linear-gradient(180deg, #6e4e34 0%, #c88c4a 52%, #3a2618 100%)',
  },
  {
    src: cgPrologueStream,
    alt: 'Jasper sitting peacefully on a timber pier fishing in Alderbrook clear turquoise mountain stream',
    fallbackBg: 'linear-gradient(180deg, #7cb4cc 0%, #4d9cb0 55%, #1d4e5c 100%)',
  },
  {
    src: cgPrologueStation,
    alt: 'Alderbrook Grand Terminal station plaza at golden late afternoon with its copper clock tower, glowing arched windows, and Stationmaster Barnaby checking his pocket watch',
    fallbackBg: 'linear-gradient(180deg, #5d7c98 0%, #c89462 52%, #2c2420 100%)',
  },
];

interface CinemaTheaterProps {
  intro: IntroState;
  fadeLevel: number;
  flashAlpha: number;
  onAdvance: () => void;
  onToggleAuto: () => void;
  onSkip: () => void;
}

export const CinemaTheater: React.FC<CinemaTheaterProps> = ({
  intro,
  fadeLevel,
  flashAlpha,
  onAdvance,
  onToggleAuto,
  onSkip,
}) => {
  const fxCanvasRef = useRef<HTMLCanvasElement | null>(null);
  const vortexCanvasRef = useRef<HTMLCanvasElement | null>(null);
  const fxModeRef = useRef<number>(intro.fxMode);
  const sceneRef = useRef<number>(intro.scene);
  const plateTimerRef = useRef<number>(intro.plateTimer);
  const scriptIdRef = useRef<number>(intro.scriptId);
  const isVortex = intro.scene === CG_PORTAL_VORTEX;
  const isAnimeCel =
    intro.scene === CG_PORTAL_REACH ||
    intro.scene === CG_PORTAL_REACH_B ||
    intro.scene === CG_PORTAL_STEP ||
    intro.scene === CG_PORTAL_STEP_B;
  fxModeRef.current = intro.fxMode;
  sceneRef.current = intro.scene;
  plateTimerRef.current = intro.plateTimer;
  scriptIdRef.current = intro.scriptId;
  const [failedPlateIdx, setFailedPlateIdx] = useState<number | null>(null);

  /* Dedicated 60fps First-Person Mode 7 Portal Teleport Vortex Renderer */
  useEffect(() => {
    if (!isVortex) return;
    const canvas = vortexCanvasRef.current;
    if (!canvas) return;
    const ctx = canvas.getContext('2d');
    if (!ctx) return;

    const W = canvas.width;
    const H = canvas.height;
    const imgData = ctx.createImageData(W, H);
    const data = imgData.data;
    const VORTEX_PAL: readonly [number, number, number][] = [
      [0x0A, 0x16, 0x28], [0x10, 0x2A, 0x42], [0x16, 0x4A, 0x5C], [0x1E, 0x74, 0x78],
      [0x2E, 0xA4, 0x94], [0x56, 0xCC, 0xA4], [0x8C, 0xE6, 0xB4], [0xC8, 0xF6, 0xC6],
      [0xFF, 0xF8, 0xD8], [0xFF, 0xEA, 0x98], [0xF5, 0xC8, 0x54], [0xE2, 0x9C, 0x38],
      [0xB8, 0x74, 0x3C], [0x5C, 0x8A, 0xB4], [0x2E, 0x54, 0x88], [0x16, 0x2C, 0x56],
    ];

    let rafId = 0;
    const drawVortex = () => {
      const t = plateTimerRef.current;
      const vDur = scriptIdRef.current === 0 ? 1080 : 330;
      const bloomStart = vDur - 110;
      const swayX = t > 360 ? 20 : 14;
      const swayY = t > 360 ? 14 : 10;
      const cx = W * 0.5 + Math.sin(t * 0.045) * swayX;
      const cy = H * 0.5 + Math.cos(t * 0.045) * swayY;
      const spin = t * 2.0 + (t > 360 ? (t - 360) * 1.0 : 0) + (t > 760 ? (t - 760) * 2.0 : 0);
      const rush = t * 4.0 + (t > 360 ? (t - 360) * 2.0 : 0) + (t > 760 ? (t - 760) * 3.0 : 0);
      const exitBloom = t > bloomStart ? Math.min(255, ((t - bloomStart) * 255) / 108) : 0;

      let p = 0;
      for (let y = 0; y < H; y++) {
        const dy = y - cy;
        for (let x = 0; x < W; x++) {
          const dx = x - cx;
          const r = Math.sqrt(dx * dx + dy * dy);
          const ang = ((Math.atan2(dy, dx) + Math.PI) * 32) / Math.PI; /* 0..64 */
          const invZ = 2200 / (r + 10);
          const u = (ang * 4 + invZ * 0.5 + spin * 0.5) & 255;
          const v = (invZ * 2 + rush) & 255;
          const band = ((u >> 4) + (v >> 4)) & 15;
          const ribbon = Math.round(
            (Math.sin((u * Math.PI) / 128) + Math.sin((v * Math.PI) / 128)) * 4
          );
          const idx = (band + ribbon + (t >> 3)) & 15;
          const rgb = VORTEX_PAL[idx];
          let cr = rgb[0];
          let cg = rgb[1];
          let cb = rgb[2];
          if (r < 42) {
            const glow = (42 - r) * 5;
            cr += glow;
            cg += glow;
            cb += glow * 0.75;
          }
          if (exitBloom > 0) {
            cr += exitBloom;
            cg += exitBloom * 0.94;
            cb += exitBloom * 0.7;
          }
          data[p++] = cr > 255 ? 255 : cr;
          data[p++] = cg > 255 ? 255 : cg;
          data[p++] = cb > 255 ? 255 : cb;
          data[p++] = 255;
        }
      }
      ctx.putImageData(imgData, 0, 0);

      /* 40 radial starlight streaks rushing past Rowan's first-person viewpoint */
      ctx.lineWidth = 1.5;
      for (let i = 0; i < 40; i++) {
        const a = ((i * 7 + t * 0.5) * Math.PI) / 32;
        const phase = (t * 5 + i * 19) & 127;
        const rad = 6 + (phase * phase) / 64;
        const rad2 = rad + 8 + phase * 0.12;
        const ca = Math.cos(a);
        const sa = Math.sin(a);
        ctx.strokeStyle = i % 2 === 0 ? 'rgba(255, 244, 184, 0.85)' : 'rgba(150, 246, 232, 0.85)';
        ctx.beginPath();
        ctx.moveTo(cx + ca * rad, cy + sa * rad);
        ctx.lineTo(cx + ca * rad2, cy + sa * rad2);
        ctx.stroke();
      }
      rafId = window.requestAnimationFrame(drawVortex);
    };

    rafId = window.requestAnimationFrame(drawVortex);
    return () => window.cancelAnimationFrame(rafId);
  }, [isVortex]);

  /* Lightweight 60fps atmospheric particle canvas layered over the painted CG plate */
  useEffect(() => {
    const canvas = fxCanvasRef.current;
    if (!canvas) return;
    const ctx = canvas.getContext('2d');
    if (!ctx) return;

    const particles = Array.from({ length: 34 }, (_, i) => ({
      x: ((i * 73) % 640),
      y: ((i * 41) % 300),
      r: 1.2 + (i % 4) * 0.7,
      vx: ((i % 5) - 2) * 0.16,
      vy: -0.18 - (i % 4) * 0.12,
      phase: i * 0.7,
    }));

    let rafId = 0;
    let tick = 0;
    const draw = () => {
      tick++;
      const w = canvas.width;
      const h = canvas.height;
      ctx.clearRect(0, 0, w, h);
      const mode = fxModeRef.current;

      for (const p of particles) {
        if (mode === 0) {
          /* Steam wisps & warm twilight dust motes */
          p.x = (p.x + 0.25 + p.vx * 0.5 + w) % w;
          p.y = (p.y + p.vy * 0.75 + h) % h;
          const a = 0.16 + 0.12 * Math.sin(tick * 0.03 + p.phase);
          ctx.fillStyle = `rgba(255, 224, 178, ${a.toFixed(3)})`;
          ctx.beginPath();
          ctx.arc(p.x, p.y, p.r * 1.4, 0, Math.PI * 2);
          ctx.fill();
        } else if (mode === 1) {
          /* Golden Whispering Woods pollen */
          p.x = (p.x + Math.sin(tick * 0.02 + p.phase) * 0.35 + w) % w;
          p.y = (p.y + p.vy * 0.55 + h) % h;
          const a = 0.28 + 0.22 * Math.sin(tick * 0.05 + p.phase);
          ctx.fillStyle = `rgba(255, 240, 155, ${a.toFixed(3)})`;
          ctx.beginPath();
          ctx.arc(p.x, p.y, p.r, 0, Math.PI * 2);
          ctx.fill();
        } else if (mode === 2) {
          /* Floating sunlit Evertale lantern embers */
          p.x = (p.x + Math.sin(tick * 0.018 + p.phase) * 0.4 + 0.15 + w) % w;
          p.y = (p.y - 0.32 - (p.r * 0.08) + h) % h;
          const a = 0.35 + 0.25 * Math.sin(tick * 0.06 + p.phase);
          ctx.fillStyle = `rgba(255, 212, 118, ${a.toFixed(3)})`;
          ctx.beginPath();
          ctx.arc(p.x, p.y, p.r * 1.25, 0, Math.PI * 2);
          ctx.fill();
        } else if (mode === 3) {
          /* Violet eclipse storm sparks */
          p.x = (p.x - 0.85 + p.vx + w) % w;
          p.y = (p.y + 0.45 + p.vy * 0.4 + h) % h;
          const a = 0.28 + 0.22 * Math.sin(tick * 0.09 + p.phase);
          ctx.fillStyle = `rgba(196, 116, 255, ${a.toFixed(3)})`;
          ctx.beginPath();
          ctx.arc(p.x, p.y, p.r * 1.1, 0, Math.PI * 2);
          ctx.fill();
        } else if (mode === 5) {
          /* Portal Touch: warm rising golden pollen motes */
          p.x = w * 0.5 + Math.sin(tick * 0.03 + p.phase) * 95;
          p.y = (p.y - 0.55 - p.r * 0.1 + h) % h;
          const a = 0.4 + 0.35 * Math.sin(tick * 0.08 + p.phase);
          ctx.fillStyle = `rgba(255, 242, 168, ${a.toFixed(3)})`;
          ctx.beginPath();
          ctx.arc(p.x, p.y, p.r * 1.4, 0, Math.PI * 2);
          ctx.fill();
        } else if (mode === 6) {
          /* Portal Step: swirling cyan-gold stardust ribbons orbiting doorway */
          const ang = tick * 0.055 + p.phase * 2.1;
          const rad = 28 + ((p.x * 0.35 + 140 - ((tick * 1.4) % 140)) % 140);
          const sx = w * 0.5 + Math.cos(ang) * rad * 1.35;
          const sy = h * 0.48 + Math.sin(ang) * rad * 0.85;
          const a = 0.45 + 0.4 * Math.sin(tick * 0.09 + p.phase);
          ctx.fillStyle = p.phase % 2 > 1 ? `rgba(136, 246, 232, ${a.toFixed(3)})` : `rgba(255, 236, 152, ${a.toFixed(3)})`;
          ctx.beginPath();
          ctx.arc(sx, sy, p.r * 1.5, 0, Math.PI * 2);
          ctx.fill();
        } else {
          /* Midnight moonlit fireflies (Pip's window) */
          p.x = (p.x + Math.sin(tick * 0.025 + p.phase) * 0.45 + w) % w;
          p.y = (p.y + Math.cos(tick * 0.02 + p.phase) * 0.28 + h) % h;
          const a = 0.25 + 0.4 * Math.max(0, Math.sin(tick * 0.055 + p.phase));
          ctx.fillStyle = `rgba(255, 241, 168, ${a.toFixed(3)})`;
          ctx.beginPath();
          ctx.arc(p.x, p.y, p.r * 1.35, 0, Math.PI * 2);
          ctx.fill();
        }
      }

      /* Emerald Dragon-style Visual Scene light beams & fingertip impact ripples */
      const curScene = sceneRef.current;
      if (mode === 5) {
        const rx = w * 0.8;
        const ry = h * 0.52;
        if (curScene === CG_PORTAL_REACH_B) {
          /* Sweeping diagonal anime light shafts streaming out of the Hollow Oak */
          for (let b = 0; b < 3; b++) {
            const sweep = ((tick * 2.2 + b * 65) % 190) - 60;
            const grad = ctx.createLinearGradient(rx, ry, 0, ry + sweep);
            grad.addColorStop(0, 'rgba(255, 252, 224, 0.34)');
            grad.addColorStop(0.5, 'rgba(136, 246, 255, 0.16)');
            grad.addColorStop(1, 'rgba(0, 0, 0, 0)');
            ctx.strokeStyle = grad;
            ctx.lineWidth = 10 + (b % 2) * 6;
            ctx.beginPath();
            ctx.moveTo(rx, ry - 20 + b * 22);
            ctx.lineTo(0, ry + sweep + (b - 1) * 55);
            ctx.stroke();
          }
        }
      } else if (mode === 6) {
        const rx = w * 0.32;
        const ry = h * 0.54;
        if (curScene === CG_PORTAL_STEP_B) {
          /* Expanding concentric white-gold & cyan impact ripples right from Rowan's fingertip */
          for (let ring = 0; ring < 3; ring++) {
            const rad = (tick * 2.1 + ring * 38) % 114;
            const alpha = Math.max(0, 0.78 * (1 - rad / 114));
            ctx.strokeStyle =
              ring % 2 === 0
                ? `rgba(255, 250, 210, ${alpha.toFixed(3)})`
                : `rgba(128, 248, 255, ${alpha.toFixed(3)})`;
            ctx.lineWidth = 2.6;
            ctx.beginPath();
            ctx.ellipse(rx, ry, rad * 0.78, rad, 0, 0, Math.PI * 2);
            ctx.stroke();
          }
          /* Blazing Emerald Dragon diagonal anime light beams radiating across Rowan */
          for (let b = 0; b < 4; b++) {
            const shift = Math.sin(tick * 0.14 + b * 1.4) * 18;
            const slopeY = (b - 1.5) * 95 + shift;
            ctx.strokeStyle = b % 2 === 0 ? 'rgba(255, 252, 224, 0.36)' : 'rgba(120, 248, 255, 0.28)';
            ctx.lineWidth = 7 + (b % 2) * 5;
            ctx.beginPath();
            ctx.moveTo(rx, ry);
            ctx.lineTo(w, ry + slopeY);
            ctx.stroke();
          }
        }
      } else if (mode === 3 && curScene === CG_SHADOW_GRANDMA_B) {
        /* Crackling electric magenta-violet anime lightning bolts pulsing over Shadow Grandma's lunge cel */
        const ox = w * 0.34;
        const oy = h * 0.56;
        for (let b = 0; b < 3; b++) {
          const jitter = (tick * 5 + b * 23) & 31;
          if (jitter < 14) {
            ctx.strokeStyle = b === 1 ? 'rgba(255, 232, 255, 0.55)' : 'rgba(216, 114, 255, 0.42)';
            ctx.lineWidth = b === 1 ? 3.5 : 5.5;
            ctx.beginPath();
            ctx.moveTo(ox, oy);
            const targetY = oy + (b - 1) * 115 + Math.sin(tick * 0.35 + b) * 24;
            ctx.lineTo(w * 0.65, (oy + targetY) * 0.5 + (b % 2 === 0 ? -14 : 14));
            ctx.lineTo(w, targetY);
            ctx.stroke();
          }
        }
      } else if (curScene === CG_PROLOGUE_TOWN) {
        /* Drifting crimson & golden autumn maple leaves + soft curling chimney smoke over Alderbrook */
        for (let i = 0; i < 14; i++) {
          const lx = ((i * 53 + tick * 0.55 + Math.sin(tick * 0.025 + i) * 22) % (w + 24)) - 12;
          const ly = ((i * 29 + tick * 0.42) % (h + 16)) - 8;
          const rot = tick * 0.04 + i * 1.1;
          ctx.save();
          ctx.translate(lx, ly);
          ctx.rotate(rot);
          ctx.fillStyle = i % 2 === 0 ? 'rgba(232, 82, 48, 0.78)' : 'rgba(246, 186, 66, 0.82)';
          ctx.beginPath();
          ctx.ellipse(0, 0, 4.5, 2.3, 0, 0, Math.PI * 2);
          ctx.fill();
          ctx.restore();
        }
        /* Gentle curling white chimney smoke from village rooftops */
        for (let c = 0; c < 2; c++) {
          const cx = c === 0 ? w * 0.12 : w * 0.78;
          const cy = c === 0 ? h * 0.2 : h * 0.34;
          for (let s = 0; s < 5; s++) {
            const prog = ((tick * 0.006 + s * 0.2 + c * 0.35) % 1);
            const sx = cx + prog * 26 + Math.sin(tick * 0.03 + s) * 4;
            const sy = cy - prog * 54;
            const rad = 5 + prog * 11;
            const al = Math.sin(prog * Math.PI) * 0.24;
            ctx.fillStyle = `rgba(245, 248, 255, ${al.toFixed(3)})`;
            ctx.beginPath();
            ctx.arc(sx, sy, rad, 0, Math.PI * 2);
            ctx.fill();
          }
        }
      } else if (curScene === CG_PROLOGUE_BAKERY) {
        /* Warm rising bread-steam curls above Maple's fresh sourdough loaf & glowing oven */
        const bx = w * 0.45;
        const by = h * 0.56;
        for (let s = 0; s < 8; s++) {
          const prog = ((tick * 0.008 + s * 0.125) % 1);
          const sx = bx + ((s % 3) - 1) * 10 + Math.sin(tick * 0.045 + s * 1.3) * 6;
          const sy = by - prog * 72;
          const rad = 3.5 + prog * 8.5;
          const al = Math.sin(prog * Math.PI) * 0.3;
          ctx.fillStyle = `rgba(255, 246, 224, ${al.toFixed(3)})`;
          ctx.beginPath();
          ctx.arc(sx, sy, rad, 0, Math.PI * 2);
          ctx.fill();
        }
        /* Soft breathing warm hearth glow over the bakery window */
        const gRad = 68 + Math.sin(tick * 0.05) * 8;
        const grad = ctx.createRadialGradient(w * 0.18, h * 0.52, 4, w * 0.18, h * 0.52, gRad);
        grad.addColorStop(0, 'rgba(255, 198, 96, 0.20)');
        grad.addColorStop(1, 'rgba(255, 160, 64, 0)');
        ctx.fillStyle = grad;
        ctx.fillRect(0, 0, w, h);
      } else if (curScene === CG_PROLOGUE_STREAM) {
        /* Expanding concentric turquoise ripples around Jasper's floating bobber */
        const bx = w * 0.36;
        const by = h * 0.87;
        for (let ring = 0; ring < 3; ring++) {
          const prog = ((tick * 0.011 + ring * 0.33) % 1);
          const rx = 6 + prog * 46;
          const ry = 2.5 + prog * 14;
          const al = (1 - prog) * 0.55;
          ctx.strokeStyle = `rgba(220, 252, 255, ${al.toFixed(3)})`;
          ctx.lineWidth = 1.6;
          ctx.beginPath();
          ctx.ellipse(bx, by, rx, ry, 0, 0, Math.PI * 2);
          ctx.stroke();
        }
        /* Glittering sunlight sparkles dancing across the clear mountain creek */
        for (let i = 0; i < 18; i++) {
          const gx = ((i * 41 + tick * 0.25) % w);
          const gy = h * 0.65 + ((i * 19) % (h * 0.3));
          const tw = Math.max(0, Math.sin(tick * 0.08 + i * 2.1));
          if (tw > 0.35) {
            ctx.fillStyle = `rgba(240, 255, 255, ${(tw * 0.7).toFixed(3)})`;
            ctx.fillRect(gx - 2, gy, 5, 1.3);
            ctx.fillRect(gx, gy - 1.5, 1.3, 4);
          }
        }
      } else if (curScene === CG_PROLOGUE_STATION) {
        /* Warm breathing glow over Grand Terminal's left street lamp, right wall lantern & brass clock face */
        const lamps = [
          { x: w * 0.18, y: h * 0.24, base: 56, phase: 0, alpha: 0.34 },
          { x: w * 0.77, y: h * 0.41, base: 42, phase: 1.4, alpha: 0.30 },
          { x: w * 0.535, y: h * 0.34, base: 48, phase: 2.6, alpha: 0.22 },
        ];
        for (const lm of lamps) {
          const lRad = lm.base + Math.sin(tick * 0.045 + lm.phase) * 6;
          const grad = ctx.createRadialGradient(lm.x, lm.y, 4, lm.x, lm.y, lRad);
          grad.addColorStop(0, `rgba(255, 224, 132, ${lm.alpha.toFixed(2)})`);
          grad.addColorStop(0.55, 'rgba(255, 184, 88, 0.11)');
          grad.addColorStop(1, 'rgba(255, 160, 64, 0)');
          ctx.fillStyle = grad;
          ctx.fillRect(lm.x - lRad, lm.y - lRad, lRad * 2, lRad * 2);
        }
      }

      rafId = window.requestAnimationFrame(draw);
    };

    rafId = window.requestAnimationFrame(draw);
    return () => window.cancelAnimationFrame(rafId);
  }, [isVortex]);

  const plateIdx = Math.max(0, Math.min(CG_PLATES.length - 1, intro.scene));
  const plate = CG_PLATES[plateIdx];

  /* Slow, graceful Ken Burns camera motion driven deterministically by plateTimer (0..1200+) */
  const t = Math.min(1, intro.plateTimer / 900);
  let scale = 1.04;
  let tx = 0;
  let ty = 0;
  if (isAnimeCel) {
    /* Lock framing steadily so Emerald Dragon 1A->1B and 2A->2B cel swaps register pixel-for-pixel! */
    scale = 1.0;
    tx = 0;
    ty = 0;
  } else if (intro.camMode === 0) {
    /* CIN_CAM_PAN_RIGHT */
    scale = 1.07 + t * 0.03;
    tx = -2.8 + t * 5.6;
    ty = 0.5 - t * 1.0;
  } else if (intro.camMode === 1) {
    /* CIN_CAM_ZOOM_IN */
    scale = 1.02 + t * 0.09;
    tx = 0;
    ty = -t * 1.5;
  } else if (intro.camMode === 2) {
    /* CIN_CAM_PAN_LEFT */
    scale = 1.07 + t * 0.03;
    tx = 2.6 - t * 5.2;
    ty = 0;
  } else if (intro.camMode === 3) {
    /* CIN_CAM_SHAKE_FLASH: creeping dread zoom */
    scale = 1.04 + t * 0.08;
    tx = 0;
    ty = -0.8;
  } else {
    /* CIN_CAM_STILL_DAWN: gentle pull-out at dawn */
    scale = 1.09 - t * 0.05;
    tx = 0;
    ty = 0;
  }

  const isDawnReprise = intro.camMode === 4;
  const isEclipse = intro.camMode === 3;
  const fullL1 = intro.line1 || '';
  const fullL2 = intro.line2 || '';
  const totalChars = fullL1.length + fullL2.length;
  const vis = intro.chars;
  const shownL1 = fullL1.slice(0, Math.min(vis, fullL1.length));
  const shownL2 = vis > fullL1.length ? fullL2.slice(0, vis - fullL1.length) : '';
  const finishedTyping = vis >= totalChars && fadeLevel <= 2;

  const spk = intro.speaker.toLowerCase();
  const speakerColor =
    spk === 'shadow grandma'
      ? 'text-[#D896FF]'
      : spk === 'pip'
        ? 'text-[#FFE680]'
        : spk === 'grandma mara'
          ? 'text-[#F6C87A]'
          : 'text-[#8CD9FF]';

  if (isVortex) {
    return (
      <div
        className="absolute inset-0 z-20 flex flex-col bg-[#08070F] select-none overflow-hidden"
        onClick={onAdvance}
      >
        <canvas
          ref={vortexCanvasRef}
          width={320}
          height={224}
          className="pixelated h-full w-full object-cover"
        />
        {flashAlpha > 0.01 && (
          <div
            className="pointer-events-none absolute inset-0"
            style={{ backgroundColor: `rgba(255, 250, 224, ${flashAlpha.toFixed(3)})` }}
          />
        )}
        {fadeLevel > 0 && (
          <div
            className="pointer-events-none absolute inset-0 bg-[#07060C]"
            style={{ opacity: Math.min(1, fadeLevel / 15) }}
          />
        )}
      </div>
    );
  }

  return (
    <div
      className="absolute inset-0 z-20 flex flex-col bg-[#08070F] select-none overflow-hidden"
      onClick={onAdvance}
    >
      {/* TOP LETTERBOX BAR: Scene Title + Progress Markers + Controls */}
      <div className="flex shrink-0 items-center justify-between border-b border-[#6E552E]/70 bg-[#0C0A14] px-3.5 py-2 sm:px-5">
        <div className="flex items-center gap-3 min-w-0">
          <span className="font-pixel text-[11px] tracking-[0.06em] text-[#F5D688] truncate sm:text-xs">
            {intro.title || (intro.scriptId === 0 ? 'Prologue' : 'Story Scene')}
          </span>
          {intro.scriptId === 0 ? (
            <div className="hidden items-center gap-1 sm:flex" aria-label={`Scene ${intro.actNum} of 7`}>
              {[1, 2, 3, 4, 5, 6, 7].map((sceneIdx) => (
                <span
                  key={sceneIdx}
                  className={
                    sceneIdx === intro.actNum
                      ? 'h-1.5 w-4 bg-[#F5D688] transition-all duration-300'
                      : sceneIdx < intro.actNum
                        ? 'h-1.5 w-1.5 bg-[#8E7342]'
                        : 'h-1.5 w-1.5 bg-[#312B3D]'
                  }
                />
              ))}
            </div>
          ) : (
            <div className="hidden items-center gap-1 sm:flex" aria-label={`Beat ${intro.beat + 1} of ${intro.beatCount}`}>
              {Array.from({ length: Math.min(8, intro.beatCount) }, (_, idx) => (
                <span
                  key={idx}
                  className={
                    idx === intro.beat
                      ? 'h-1.5 w-4 bg-[#F5D688] transition-all duration-300'
                      : idx < intro.beat
                        ? 'h-1.5 w-1.5 bg-[#8E7342]'
                        : 'h-1.5 w-1.5 bg-[#312B3D]'
                  }
                />
              ))}
            </div>
          )}
        </div>

        <div className="flex items-center gap-2 shrink-0">
          <button
            type="button"
            onClick={(e) => {
              e.stopPropagation();
              onToggleAuto();
            }}
            className={`font-pixel border px-2 py-0.5 text-[10px] tracking-wide transition-colors ${
              intro.autoPlay
                ? 'border-[#F5D688] bg-[#3A2E1B] text-[#FFF3C4]'
                : 'border-[#3E374C] bg-[#161322] text-[#9E98AD] hover:border-[#78688F] hover:text-[#E8E2F4]'
            }`}
          >
            Auto: {intro.autoPlay ? 'On' : 'Off'}
          </button>
          <button
            type="button"
            onClick={(e) => {
              e.stopPropagation();
              onSkip();
            }}
            className="font-pixel border border-[#4D3D24] bg-[#171320] px-2 py-0.5 text-[10px] tracking-wide text-[#E6C57A] transition-colors hover:border-[#F5D688] hover:text-[#FFF6DC]"
          >
            Skip &gt;&gt;
          </button>
        </div>
      </div>

      {/* CENTER PAINTED ANIME CG VIEWPORT */}
      <div
        className="relative flex-1 overflow-hidden"
        style={{ background: plate.fallbackBg }}
      >
        {failedPlateIdx !== plateIdx && (
          <img
            key={plateIdx}
            src={plate.src}
            alt={plate.alt}
            referrerPolicy="no-referrer"
            draggable={false}
            onError={() => setFailedPlateIdx(plateIdx)}
            className="h-full w-full object-cover will-change-transform"
            style={{
              transform: `scale(${scale.toFixed(4)}) translate(${tx.toFixed(2)}%, ${ty.toFixed(2)}%)`,
              filter: isDawnReprise
                ? 'brightness(1.12) saturate(1.15) hue-rotate(-8deg)'
                : isEclipse
                  ? 'contrast(1.08) saturate(1.12)'
                  : 'none',
            }}
          />
        )}

        {/* Atmospheric particles layer */}
        <canvas
          ref={fxCanvasRef}
          width={640}
          height={300}
          className="pointer-events-none absolute inset-0 h-full w-full"
        />

        {/* Subtle cinematic vignette framing */}
        <div
          className="pointer-events-none absolute inset-0"
          style={{
            boxShadow: 'inset 0 0 42px rgba(6, 5, 12, 0.72)',
          }}
        />

        {/* Dramatic white/violet lightning flash */}
        {flashAlpha > 0.01 && (
          <div
            className="pointer-events-none absolute inset-0"
            style={{
              backgroundColor: isEclipse
                ? `rgba(218, 165, 255, ${(flashAlpha * 0.75).toFixed(3)})`
                : `rgba(255, 250, 232, ${flashAlpha.toFixed(3)})`,
            }}
          />
        )}

        {/* Hardware-synchronized plate crossfade veil (0..15) */}
        {fadeLevel > 0 && (
          <div
            className="pointer-events-none absolute inset-0 bg-[#07060C]"
            style={{ opacity: Math.min(1, fadeLevel / 15) }}
          />
        )}
      </div>

      {/* BOTTOM STORYBOOK NARRATIVE BAR */}
      <div className="shrink-0 border-t border-[#8B6B38] bg-[#0D0B15] px-4 py-3 sm:px-6 sm:py-3.5">
        <div className="mx-auto flex max-w-2xl flex-col justify-between min-h-[72px] sm:min-h-[82px]">
          <div className="flex items-center justify-between gap-2 pb-1">
            {intro.speaker ? (
              <span className={`font-pixel text-xs font-bold tracking-wide ${speakerColor}`}>
                {intro.speaker}
              </span>
            ) : (
              <span className="font-pixel text-[10px] tracking-wide text-[#8E836D]">
                {intro.scriptId === 0 ? 'Prologue' : 'Story Scene'} · {intro.beat + 1} / {intro.beatCount}
              </span>
            )}
            <span className="font-pixel text-[10px] tracking-wide text-[#8CC4E6]">
              {finishedTyping ? '[Space / Click] Next' : '...'}
            </span>
          </div>

          <div
            className={`space-y-1 text-[13px] leading-relaxed sm:text-[15px] ${
              intro.speaker
                ? 'font-sans font-medium text-[#FAF3E3]'
                : 'font-serif italic text-[#EFE4CB]'
            }`}
          >
            <p className="min-h-[1.4em]">{shownL1}</p>
            <p className="min-h-[1.4em] text-[#E3D5B7]">{shownL2}</p>
          </div>
        </div>
      </div>
    </div>
  );
};
