import React, { useEffect, useRef } from 'react';
import { Compass, Navigation, Save, Ship, X } from 'lucide-react';
import { ATLAS_H, ATLAS_W, GlobeLandmark, VEHICLE_NAMES } from '../core/types';

interface WorldAtlasModalProps {
  open: boolean;
  atlasCells: Uint8Array;
  landmarks: readonly GlobeLandmark[];
  regionNames: readonly string[];
  zoneId: number;
  zoneName: string;
  worldRegionId: number;
  worldRegionName: string;
  activeVehicle: number;
  heroTx: number;
  heroTy: number;
  globeW: number;
  globeH: number;
  designerAllowed: boolean;
  designerSandbox: boolean;
  canSaveHere?: boolean;
  onClose: () => void;
  onCycleVehicle: () => void;
  onWarpRegion: (regionId: number) => void;
  onOpenSaveMenu?: () => void;
}

const ALDERBROOK_ZONES = new Set([0, 5, 6, 7, 16, 17, 24, 25, 26, 27, 28, 29]);

const ALDER_LEGEND_ITEMS: readonly { label: string; color: string }[] = [
  { label: 'Alpine Peaks', color: '#E8F4FA' },
  { label: 'Alderbrook Meadow', color: '#4F9C4C' },
  { label: 'Pine Woods', color: '#1E5C32' },
  { label: 'Valley Road', color: '#E0B05C' },
  { label: 'River & Swamp', color: '#2FA4B8' },
  { label: 'Town Roofs', color: '#B83C24' },
  { label: 'Railway', color: '#74A4C8' },
];

const ALDER_PINS: readonly { ax: number; ay: number; enterable: boolean }[] = [
  { ax: 17, ay: 57, enterable: true },
  { ax: 36, ay: 55, enterable: true },
  { ax: 48, ay: 46, enterable: true },
  { ax: 70, ay: 57, enterable: false },
  { ax: 73, ay: 25, enterable: true },
  { ax: 92, ay: 54, enterable: false },
  { ax: 114, ay: 56, enterable: true },
];

function alderbrookAtlasCell(mx: number, my: number): number {
  const a1 = Math.abs(mx - 22);
  const a2 = Math.abs(mx - 54);
  const a3 = Math.abs(mx - 102);
  let peak = 0;
  if (a1 < 22 && 22 - a1 > peak) peak = 22 - a1;
  if (a2 < 16 && 16 - a2 > peak) peak = 16 - a2;
  if (a3 < 24 && 24 - a3 > peak) peak = 24 - a3;
  let ridgeY = 15 + (peak >> 1);
  const snowY = ridgeY - 6;
  if (mx < 10) ridgeY += (10 - mx) * 2;
  if (mx > 118) ridgeY += (mx - 118) * 2;

  let dx = mx - 73;
  let dy = my - 25;
  const dist2 = dx * dx + dy * dy;
  if (dist2 <= 125) {
    if (dist2 <= 12) return 4;
    if (dist2 <= 62) return 3;
    if (my >= 31 && mx >= 72 && mx <= 74) return 4;
    return 7;
  }

  let southY = 82;
  if (mx < 14) southY -= 14 - mx;
  if (mx > 114) southY -= mx - 114;
  if (my < snowY && mx >= 10 && mx <= 118) return 6;
  if (my < ridgeY || my > southY || mx < 5 || mx > 122) return 0;

  if (mx >= 90 && mx <= 93 && my >= 16 && my <= 54) return 1;
  dx = mx - 92;
  dy = my - 54;
  if (dx * dx + dy * dy <= 20) return 1;

  const railY = 43 + (mx > 30 ? 3 : Math.trunc((mx - 30) / 8));
  if (mx >= 7 && mx <= 50 && my >= railY && my <= railY + 1) return 9;

  let riverY: number;
  if (mx < 56) {
    riverY = 67 + Math.trunc(((mx - 36) * (mx - 36)) / 240);
  } else if (mx < 92) {
    riverY = 67 - Math.trunc(((mx - 56) * 13) / 36);
  } else {
    riverY = 54 + Math.trunc(((mx - 92) * 10) / 24);
  }
  if (mx >= 12 && mx <= 116 && my >= riverY - 2 && my <= riverY + 2) {
    if ((mx >= 31 && mx <= 33) || (mx >= 45 && mx <= 47)) return 4;
    return 1;
  }

  const roadY = 57 + (mx >= 30 && mx <= 52 ? 1 : 0);
  if (mx >= 14 && mx <= 114 && my >= roadY - 1 && my <= roadY + 1) return 4;
  if (my >= 33 && my <= 57) {
    const tx = 72 + (my < 45 ? 1 : 0);
    if (mx >= tx - 1 && mx <= tx + 1) return 4;
  }
  if (mx >= 46 && mx <= 49 && my >= 47 && my <= 58) return 4;

  if (mx >= 44 && mx <= 52 && my >= 44 && my <= 48) return 8;
  if (mx >= 29 && mx <= 33 && my >= 50 && my <= 53) return 8;
  if (mx >= 34 && mx <= 38 && my >= 53 && my <= 56) return 8;
  if (mx >= 41 && mx <= 45 && my >= 53 && my <= 56) return 8;
  if (mx >= 112 && mx <= 117 && my >= 54 && my <= 57) return 8;

  dx = mx - 17;
  dy = my - 57;
  if (dx * dx + dy * dy * 2 <= 140) return 4;
  if (dx * dx + dy * dy * 2 <= 210) return 3;

  dx = mx - 41;
  dy = my - 58;
  if (dx * dx + dy * dy * 2 <= 430) return 3;

  dx = mx - 107;
  dy = my - 65;
  if (dx * dx + dy * dy * 2 <= 135) return 1;
  dx = mx - 114;
  dy = my - 69;
  if (dx * dx + dy * dy * 2 <= 90) return 1;
  dx = mx - 102;
  dy = my - 54;
  if (dx * dx + dy * dy * 2 <= 55) return 1;

  return 7;
}

function alderbrookHeroPos(zoneId: number, heroTx: number, heroTy: number): [number, number] {
  const tx = Math.max(0, Math.min(43, heroTx));
  const ty = Math.max(0, Math.min(27, heroTy));
  if (zoneId === 26) return [10 + Math.round((tx * 14) / 44), 48 + Math.round((ty * 18) / 28)];
  if (zoneId === 0) return [28 + Math.round((tx * 26) / 44), 46 + Math.round((ty * 24) / 28)];
  if (zoneId === 5 || zoneId === 24) return [36, 55];
  if (zoneId === 16) return [31, 52];
  if (zoneId === 17) return [43, 55];
  if (zoneId === 25) return [48, 46];
  if (zoneId === 6) return [58 + Math.round((tx * 22) / 44), 44 + Math.round((ty * 24) / 28)];
  if (zoneId === 7) return [66 + Math.round((tx * 14) / 44), 18 + Math.round((ty * 14) / 28)];
  if (zoneId === 27) return [83 + Math.round((tx * 18) / 44), 46 + Math.round((ty * 22) / 28)];
  if (zoneId === 28) return [103 + Math.round((tx * 16) / 44), 50 + Math.round((ty * 22) / 28)];
  return [114, 56];
}

const ATLAS_PALETTE: readonly string[] = [
  '#143A64', // 0: Deep Cobalt Ocean
  '#2FA4B8', // 1: Turquoise Shallows (Raftable)
  '#5AD4C8', // 2: Coral Reef Shoals (Raftable)
  '#4F9C4C', // 3: Emerald Heartland
  '#E0B05C', // 4: Sands of Babana
  '#F2D680', // 5: Suncrest Paradise
  '#E8F4FA', // 6: Frostmere North
  '#1E5C32', // 7: Canopy Wilds
  '#B83C24', // 8: Cinderpeak Caldera
  '#74A4C8', // 9: Aetheris Citadel
];

const LEGEND_ITEMS: readonly { label: string; color: string }[] = [
  { label: 'Heartland', color: '#4F9C4C' },
  { label: 'Raft Shallows', color: '#2FA4B8' },
  { label: 'Sands of Babana', color: '#E0B05C' },
  { label: 'Suncrest', color: '#F2D680' },
  { label: 'Frostmere', color: '#E8F4FA' },
  { label: 'Canopy Wilds', color: '#1E5C32' },
  { label: 'Cinderpeak', color: '#B83C24' },
  { label: 'Aetheris', color: '#74A4C8' },
];

export const WorldAtlasModal: React.FC<WorldAtlasModalProps> = ({
  open,
  atlasCells,
  landmarks,
  regionNames,
  zoneId,
  zoneName,
  worldRegionId,
  worldRegionName,
  activeVehicle,
  heroTx,
  heroTy,
  globeW,
  globeH,
  designerAllowed,
  designerSandbox,
  canSaveHere = false,
  onClose,
  onCycleVehicle,
  onWarpRegion,
  onOpenSaveMenu,
}) => {
  const canvasRef = useRef<HTMLCanvasElement | null>(null);
  const isAlderbrook = ALDERBROOK_ZONES.has(zoneId);

  useEffect(() => {
    if (!open) return;
    const canvas = canvasRef.current;
    if (!canvas) return;
    const ctx = canvas.getContext('2d');
    if (!ctx) return;
    ctx.imageSmoothingEnabled = false;

    const scale = 2;
    const w = ATLAS_W * scale;
    const h = ATLAS_H * scale;
    if (canvas.width !== w || canvas.height !== h) {
      canvas.width = w;
      canvas.height = h;
    }

    if (isAlderbrook) {
      // 1. Paint 128x96 Alderbrook Valley regional atlas using the exact same ATLAS_PALETTE
      for (let y = 0; y < ATLAS_H; y++) {
        for (let x = 0; x < ATLAS_W; x++) {
          const cell = alderbrookAtlasCell(x, y);
          ctx.fillStyle = ATLAS_PALETTE[cell] ?? '#143A64';
          ctx.fillRect(x * scale, y * scale, scale, scale);
        }
      }
      // 2. Subtle graticule lines matching Evertale World Atlas
      ctx.strokeStyle = 'rgba(255, 255, 255, 0.08)';
      ctx.lineWidth = 1;
      for (let gx = 32; gx < ATLAS_W; gx += 32) {
        ctx.beginPath();
        ctx.moveTo(gx * scale + 0.5, 0);
        ctx.lineTo(gx * scale + 0.5, h);
        ctx.stroke();
      }
      for (let gy = 24; gy < ATLAS_H; gy += 24) {
        ctx.beginPath();
        ctx.moveTo(0, gy * scale + 0.5);
        ctx.lineTo(w, gy * scale + 0.5);
        ctx.stroke();
      }
      // 3. Draw 7 clean landmark pins matching Evertale World Atlas (gold = enterable, cyan = vista)
      for (const p of ALDER_PINS) {
        const lx = p.ax * scale;
        const ly = p.ay * scale;
        ctx.fillStyle = '#121520';
        ctx.fillRect(lx - 3, ly - 3, 6, 6);
        ctx.fillStyle = p.enterable ? '#F5C45A' : '#74D8F5';
        ctx.fillRect(lx - 2, ly - 2, 4, 4);
      }
      // 4. Draw live hero position beacon inside Alderbrook Valley
      const [hax, hay] = alderbrookHeroPos(zoneId, heroTx, heroTy);
      const hx = hax * scale;
      const hy = hay * scale;
      ctx.strokeStyle = '#FFFFFF';
      ctx.lineWidth = 1.5;
      ctx.strokeRect(hx - 4.5, hy - 4.5, 9, 9);
      ctx.fillStyle = '#FF4D4D';
      ctx.fillRect(hx - 2, hy - 2, 4, 4);
      return;
    }

    // 1. Paint 128x96 toroidal macro-biome globe cells
    for (let y = 0; y < ATLAS_H; y++) {
      const rowOff = y * ATLAS_W;
      for (let x = 0; x < ATLAS_W; x++) {
        const cell = atlasCells[rowOff + x] ?? 0;
        ctx.fillStyle = ATLAS_PALETTE[cell] ?? '#143A64';
        ctx.fillRect(x * scale, y * scale, scale, scale);
      }
    }

    // 2. Subtle graticule lines emphasizing full toroidal wrap (E-W & N-S)
    ctx.strokeStyle = 'rgba(255, 255, 255, 0.08)';
    ctx.lineWidth = 1;
    for (let gx = 32; gx < ATLAS_W; gx += 32) {
      ctx.beginPath();
      ctx.moveTo(gx * scale + 0.5, 0);
      ctx.lineTo(gx * scale + 0.5, h);
      ctx.stroke();
    }
    for (let gy = 24; gy < ATLAS_H; gy += 24) {
      ctx.beginPath();
      ctx.moveTo(0, gy * scale + 0.5);
      ctx.lineTo(w, gy * scale + 0.5);
      ctx.stroke();
    }

    // 3. Draw 14 continent landmark pins
    for (const lm of landmarks) {
      const lx = Math.round((lm.tx / globeW) * w);
      const ly = Math.round((lm.ty / globeH) * h);
      ctx.fillStyle = '#121520';
      ctx.fillRect(lx - 3, ly - 3, 6, 6);
      ctx.fillStyle = lm.enterable ? '#F5C45A' : '#74D8F5';
      ctx.fillRect(lx - 2, ly - 2, 4, 4);
    }

    // 4. Draw live hero position beacon
    const hx = Math.round(((heroTx % globeW + globeW) % globeW / globeW) * w);
    const hy = Math.round(((heroTy % globeH + globeH) % globeH / globeH) * h);
    ctx.strokeStyle = '#FFFFFF';
    ctx.lineWidth = 1.5;
    ctx.strokeRect(hx - 4.5, hy - 4.5, 9, 9);
    ctx.fillStyle = '#FF4D4D';
    ctx.fillRect(hx - 2, hy - 2, 4, 4);
  }, [open, isAlderbrook, zoneId, atlasCells, landmarks, heroTx, heroTy, globeW, globeH]);

  if (!open) return null;

  const vesselLabel = VEHICLE_NAMES[activeVehicle] ?? 'On Foot';
  const activeLegend = isAlderbrook ? ALDER_LEGEND_ITEMS : LEGEND_ITEMS;

  return (
    <div
      className="absolute inset-0 z-30 flex items-center justify-center bg-[#090B12]/82 p-3"
      onClick={onClose}
    >
      <div
        className="rpg-window flex max-h-full w-full max-w-lg flex-col p-3.5 text-[#ECE7DC]"
        onClick={(e) => e.stopPropagation()}
      >
        {/* Header */}
        <div className="flex items-center justify-between gap-2 border-b border-[#3F3528] pb-2">
          <div className="flex items-center gap-2 min-w-0">
            <Compass className="h-4 w-4 shrink-0 text-[#F5C45A]" />
            <div className="min-w-0">
              <div className="truncate font-pixel text-xs font-bold text-[#FFF3C8]">
                {isAlderbrook
                  ? `Alderbrook Valley Atlas · ${zoneName}`
                  : `Evertale World Atlas · ${worldRegionName}`}
              </div>
              <div className="font-pixel text-[10px] text-[#A8A08E]">
                {isAlderbrook
                  ? `Alderbrook Mountain Valley · Travel: On Foot · Pos (${heroTx},${heroTy})`
                  : `Toroidal Globe (${globeW}x${globeH}) · Vessel: ${vesselLabel} · Pos (${heroTx},${heroTy})`}
              </div>
            </div>
          </div>
          <button
            type="button"
            onClick={onClose}
            className="rpg-slot p-1 text-[#CFC8B8] hover:text-[#FFF6DC]"
            aria-label="Close World Atlas"
          >
            <X className="h-3.5 w-3.5" />
          </button>
        </div>

        {/* Crisp Pixel Atlas Canvas */}
        <div className="mt-2.5 flex flex-col items-center">
          <div className="relative border-2 border-[#6E552E] bg-[#0B1C34] p-0.5 shadow-inner">
            <canvas
              ref={canvasRef}
              width={ATLAS_W * 2}
              height={ATLAS_H * 2}
              className="pixelated block h-auto w-full max-w-[320px]"
            />
          </div>

          {/* Compact Biome & Pin Legend */}
          <div className="mt-2 flex flex-wrap items-center justify-center gap-x-3 gap-y-1 font-pixel text-[9px] text-[#CFC8B8]">
            {activeLegend.map((item) => (
              <span key={item.label} className="flex items-center gap-1 whitespace-nowrap">
                <span
                  className="inline-block h-2 w-2 border border-[#14121A]"
                  style={{ backgroundColor: item.color }}
                />
                {item.label}
              </span>
            ))}
          </div>
          <div className="mt-1 flex flex-wrap items-center justify-center gap-x-4 font-pixel text-[9px] text-[#9E9584]">
            <span className="flex items-center gap-1">
              <span className="inline-block h-2 w-2 bg-[#F5C45A]" />{' '}
              {isAlderbrook ? 'Town / Landmark' : 'Enterable Port / Town'}
            </span>
            <span className="flex items-center gap-1">
              <span className="inline-block h-2 w-2 bg-[#74D8F5]" />{' '}
              {isAlderbrook ? 'Forest / Trail' : 'Frontier Vista'}
            </span>
            <span className="flex items-center gap-1">
              <span className="inline-block h-2 w-2 border border-white bg-[#FF4D4D]" /> Rowan
            </span>
          </div>
        </div>

        {/* Compile-Time Designer Mode Continent Quick-Jump & Vessel Switcher */}
        {!isAlderbrook && designerAllowed && designerSandbox && (
          <div className="mt-2.5 border-t border-[#3F3528] pt-2">
            <div className="flex items-center justify-between gap-2">
              <span className="flex items-center gap-1 font-pixel text-[10px] font-bold text-[#F5C45A]">
                <Navigation className="h-3 w-3" />
                Designer Globe Warp
              </span>
              <button
                type="button"
                onClick={onCycleVehicle}
                className="rpg-slot font-pixel flex items-center gap-1 px-2 py-0.5 text-[10px] text-[#FFF3C8] hover:border-[#F5C45A]"
              >
                <Ship className="h-3 w-3 text-[#6CC8E8]" />
                Cycle Vessel ({vesselLabel})
              </button>
            </div>
            <div className="mt-1.5 flex flex-wrap gap-1.5">
              {regionNames.map((name, idx) => (
                <button
                  key={name}
                  type="button"
                  onClick={() => onWarpRegion(idx)}
                  className={`font-pixel px-2 py-1 text-[10px] whitespace-nowrap transition-colors ${
                    worldRegionId === idx
                      ? 'rpg-slot-active text-[#FFF4CF]'
                      : 'rpg-slot text-[#CFC8B8] hover:border-[#D4A454]'
                  }`}
                >
                  {name}
                </button>
              ))}
            </div>
          </div>
        )}

        <div className="mt-2.5 flex items-center justify-between gap-2 border-t border-[#3F3528] pt-1.5 font-pixel text-[10px] text-[#8EC8E8]">
          <span>
            {isAlderbrook
              ? 'North: Hollow Glade · West: Memorial Hill · East: Woods → Silverfall → Briarmire'
              : 'Wrap-around globe · Sail shallows on raft to reach Suncrest & Babana'}
          </span>
          <div className="flex shrink-0 items-center gap-2">
            {!isAlderbrook && !designerSandbox && canSaveHere && onOpenSaveMenu && (
              <button
                type="button"
                onClick={onOpenSaveMenu}
                className="font-pixel flex items-center gap-1 border border-[#F5D07A] bg-[#C98E32] px-2.5 py-0.5 text-[10px] font-bold text-[#14121A] whitespace-nowrap hover:bg-[#E2A84A]"
              >
                <Save className="h-3 w-3" />
                Save Game (A)
              </button>
            )}
            <span className="shrink-0 text-[#ABA494]">[M / Esc]: Close</span>
          </div>
        </div>
      </div>
    </div>
  );
};
