import React, { useEffect, useMemo, useRef } from 'react';
import { X } from 'lucide-react';
import { UiSnapshot } from '../core/types';
import { MENU_ART_ICONS, MENU_ART_PALETTE } from '../host/menuArtData';
import portraitRowan from '../assets/images/portrait_rowan_1795315522922.jpg';
import portraitPip from '../assets/images/portrait_pip_gnome_1795404214797.jpg';
import portraitBramblekit from '../assets/images/portrait_fam_bramblekit.jpg';
import portraitLumina from '../assets/images/portrait_fam_lumina.jpg';
import portraitEmberfox from '../assets/images/portrait_fam_emberfox.jpg';
import portraitCogling from '../assets/images/portrait_fam_cogling.jpg';
import portraitFrostpin from '../assets/images/portrait_fam_frostpin.jpg';
import portraitGloomcap from '../assets/images/portrait_fam_gloomcap.jpg';
import portraitThornling from '../assets/images/portrait_fam_thornling.jpg';
import portraitDuskMoth from '../assets/images/portrait_fam_dusk_moth.jpg';
import portraitGutterRat from '../assets/images/portrait_fam_gutter_rat.jpg';
import portraitMireSlime from '../assets/images/portrait_fam_mire_slime.jpg';
import portraitBoarHalberd from '../assets/images/portrait_fam_boar_halberd.jpg';
import portraitDuneScorpion from '../assets/images/portrait_fam_dune_scorpion.jpg';
import portraitCanopyMaw from '../assets/images/portrait_fam_canopy_maw.jpg';
import portraitCoralSnapper from '../assets/images/portrait_fam_coral_snapper.jpg';
import portraitFrostYeti from '../assets/images/portrait_fam_frost_yeti.jpg';
import portraitMagmaGolem from '../assets/images/portrait_fam_magma_golem.jpg';
import portraitAetherDrone from '../assets/images/portrait_fam_aether_drone.jpg';
import portraitTidalSerpent from '../assets/images/portrait_fam_tidal_serpent.jpg';
import portraitAbyssalKraken from '../assets/images/portrait_fam_abyssal_kraken.jpg';

const PARTY_PORTRAITS: Record<string, string> = {
  hero: portraitRowan,
  familiar_bramble: portraitBramblekit,
  familiar_lumina: portraitLumina,
  familiar_emberfox: portraitEmberfox,
  fauna_robot: portraitCogling,
  fauna_penguin: portraitFrostpin,
  enemy_gloomcap: portraitGloomcap,
  enemy_thornling: portraitThornling,
  enemy_dusk_moth: portraitDuskMoth,
  enemy_rat: portraitGutterRat,
  enemy_slime: portraitMireSlime,
  enemy_boar: portraitBoarHalberd,
  enemy_scorpion: portraitDuneScorpion,
  enemy_jungle_plant: portraitCanopyMaw,
  enemy_coral_crab: portraitCoralSnapper,
  enemy_frost_yeti: portraitFrostYeti,
  enemy_magma_golem: portraitMagmaGolem,
  enemy_aether_drone: portraitAetherDrone,
  enemy_sea_serpent: portraitTidalSerpent,
  enemy_kraken: portraitAbyssalKraken,
};

const BESTIARY_PORTRAITS: Record<string, string> = {
  Bramblekit: portraitBramblekit,
  Lumina: portraitLumina,
  Emberfox: portraitEmberfox,
  Gloomcap: portraitGloomcap,
  Thornling: portraitThornling,
  'Dusk Moth': portraitDuskMoth,
  'Gutter Rat': portraitGutterRat,
  'Mire Slime': portraitMireSlime,
  'Boar Halberd': portraitBoarHalberd,
  'Dune Scorpion': portraitDuneScorpion,
  'Canopy Maw': portraitCanopyMaw,
  'Coral Snapper': portraitCoralSnapper,
  'Frost Yeti': portraitFrostYeti,
  'Magma Golem': portraitMagmaGolem,
  'Aether Drone': portraitAetherDrone,
  'Tidal Serpent': portraitTidalSerpent,
  'Abyssal Kraken': portraitAbyssalKraken,
};

interface PauseMenuModalProps {
  ui: UiSnapshot;
  onSelectTab: (tab: number) => void;
  onAction: (row: number) => void;
  onClose: () => void;
}

const TABS = [
  { id: 0, title: 'Party & Status', iconIdx: 0 },
  { id: 1, title: 'Items & Creel', iconIdx: 1 },
  { id: 2, title: 'Equipment', iconIdx: 2 },
  { id: 3, title: 'Spellbook', iconIdx: 3 },
  { id: 4, title: 'Heart Locket', iconIdx: 4 },
  { id: 5, title: 'Familiar Bestiary', iconIdx: 5 },
  { id: 6, title: 'Adventure Journal', iconIdx: 6 },
  { id: 7, title: 'System & Options', iconIdx: 7 },
] as const;

const PIP_QUIPS = [
  "Pick a companion to lead the vanguard in battle!",
  "Sun Tonics and Treats patch the whole party up!",
  "Rowan's gear sharpens his magic—familiars fight naturally!",
  "Your Wizard's Companion holds every spell you've mastered.",
  "The Heart Locket holds at most one piece of each Virtue!",
  "Serenade wild familiars in battle to fill the Bestiary!",
  "Track your main story goal and village favors here.",
  "Save on the World Map or at any Waystone in Story Mode!",
] as const;

const QUEST_STATUS_LABELS = ['Not Started', 'Active', 'Ready', 'Completed'] as const;
const QUEST_STATUS_STYLES = [
  'text-[#B6C2B2] border-[#526552] bg-[#263427]',
  'text-[#9CE0FA] border-[#4A87A8] bg-[#1E3B4A]',
  'text-[#FFF0A0] border-[#D8A848] bg-[#4A3918]',
  'text-[#B2F09C] border-[#5B9E52] bg-[#204224]',
] as const;

/** Renders one of our baked 16x16 Grandia x Lunar pixel-art icons at crisp nearest-neighbor scale */
const BakedMenuIcon: React.FC<{ iconIdx: number; size?: number; dimmed?: boolean }> = ({
  iconIdx,
  size = 32,
  dimmed = false,
}) => {
  const canvasRef = useRef<HTMLCanvasElement | null>(null);

  useEffect(() => {
    const cv = canvasRef.current;
    if (!cv) return;
    const ctx = cv.getContext('2d');
    if (!ctx) return;
    ctx.clearRect(0, 0, 16, 16);
    const pixels = MENU_ART_ICONS[iconIdx];
    if (!pixels) return;
    for (let y = 0; y < 16; y++) {
      for (let x = 0; x < 16; x++) {
        const ci = pixels[y * 16 + x];
        if (ci === 0) continue;
        ctx.fillStyle = MENU_ART_PALETTE[ci] ?? '#FFFFFF';
        ctx.fillRect(x, y, 1, 1);
      }
    }
  }, [iconIdx]);

  return (
    <canvas
      ref={canvasRef}
      width={16}
      height={16}
      style={{
        width: size,
        height: size,
        imageRendering: 'pixelated',
        filter: dimmed ? 'saturate(0.45) brightness(0.72)' : 'drop-shadow(0 1px 0 rgba(16,24,18,0.85))',
      }}
      className="shrink-0"
    />
  );
};

function formatPlayTime(mins: number): string {
  const h = Math.floor(mins / 60);
  const m = mins % 60;
  return `${h}h ${String(m).padStart(2, '0')}m`;
}

const GRANDIA_PANEL_STYLE: React.CSSProperties = {
  background:
    'radial-gradient(circle at 22% 18%, rgba(86, 118, 84, 0.42), transparent 55%), radial-gradient(circle at 80% 78%, rgba(34, 52, 36, 0.55), transparent 60%), linear-gradient(180deg, #3A503B 0%, #2D4030 55%, #273729 100%)',
  border: '2px solid #EFE0B8',
  boxShadow:
    'inset 0 0 0 2px #7B6036, inset 0 0 0 3px #1B261C, 0 3px 0 rgba(20, 32, 22, 0.65)',
  borderRadius: '4px',
};

const GRANDIA_CARD_STYLE: React.CSSProperties = {
  background:
    'linear-gradient(180deg, rgba(64, 88, 64, 0.92) 0%, rgba(44, 64, 46, 0.96) 100%)',
  border: '2px solid #DFC896',
  boxShadow: 'inset 0 0 0 1px #6E542E, 0 2px 0 rgba(18, 28, 20, 0.55)',
  borderRadius: '4px',
};

const GRANDIA_CARD_ACTIVE_STYLE: React.CSSProperties = {
  background:
    'linear-gradient(180deg, rgba(96, 118, 72, 0.96) 0%, rgba(62, 82, 48, 0.98) 100%)',
  border: '2px solid #FFF4C4',
  boxShadow: 'inset 0 0 0 1px #C89A3E, 0 0 12px rgba(248, 214, 118, 0.35), 0 2px 0 rgba(18, 28, 20, 0.65)',
  borderRadius: '4px',
};

export const PauseMenuModal: React.FC<PauseMenuModalProps> = ({
  ui,
  onSelectTab,
  onAction,
  onClose,
}) => {
  const pm = ui.pauseMenu;
  const tab = Math.min(7, Math.max(0, pm.tab));
  const cursor = pm.cursor;
  const rowan = ui.party[0];

  const openPct = Math.min(1, pm.openTimer / 10);
  const tabPct = Math.min(1, pm.tabTimer / 8);
  const pipBob = Math.round(Math.sin(pm.animTick * 0.14) * 2.5);
  const bgShift = (pm.animTick * 0.35) % 160;

  const caughtCount = useMemo(
    () =>
      ui.bestiaryCatalog.reduce(
        (acc, _, idx) => acc + ((pm.bestiaryCaughtMask & (1 << idx)) !== 0 ? 1 : 0),
        0
      ),
    [ui.bestiaryCatalog, pm.bestiaryCaughtMask]
  );
  const virtueCount = useMemo(
    () =>
      ui.virtueCatalog.reduce(
        (acc, _, idx) => acc + ((pm.heartLocketMask & (1 << idx)) !== 0 ? 1 : 0),
        0
      ),
    [ui.virtueCatalog, pm.heartLocketMask]
  );

  const activeTabMeta = TABS[tab] ?? TABS[0];
  const pipSpeech = pm.msgTimer > 0 && pm.msg ? pm.msg : PIP_QUIPS[tab];
  const stageRef = useRef<HTMLDivElement | null>(null);

  useEffect(() => {
    const el = stageRef.current?.querySelector<HTMLElement>('[data-menu-selected="true"]');
    if (el) el.scrollIntoView({ block: 'nearest' });
  }, [tab, cursor]);

  return (
    <div
      className="absolute inset-0 z-30 flex items-center justify-center overflow-hidden p-2.5 sm:p-3.5"
      style={{
        backgroundColor: '#4B7A54',
        opacity: 0.25 + openPct * 0.75,
        transition: 'opacity 120ms ease-out',
      }}
    >
      {/* Grandia-Style Gently Scrolling Embossed "HEARTH" Watermark Wallpaper */}
      <div
        aria-hidden="true"
        className="pointer-events-none absolute inset-0 overflow-hidden opacity-25"
        style={{
          backgroundImage: `url("data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' width='180' height='96' viewBox='0 0 180 96'%3E%3Ctext x='10' y='44' font-family='Georgia,serif' font-weight='700' font-size='26' letter-spacing='3' fill='none' stroke='%2329492F' stroke-width='2.2'%3EHEARTH%3C/text%3E%3Ctext x='9' y='43' font-family='Georgia,serif' font-weight='700' font-size='26' letter-spacing='3' fill='none' stroke='%2378A97F' stroke-width='1'%3EHEARTH%3C/text%3E%3Ctext x='64' y='88' font-family='Georgia,serif' font-weight='700' font-size='22' letter-spacing='3' fill='none' stroke='%2329492F' stroke-width='2'%3EEVERTALE%3C/text%3E%3C/svg%3E")`,
          backgroundPosition: `${bgShift}px ${bgShift * 0.6}px`,
        }}
      />

      {/* Main Grandia x Lunar Menu Stage */}
      <div
        className="relative z-10 flex h-full max-h-[550px] w-full max-w-[820px] flex-col gap-2"
        style={{
          transform: `translateY(${Math.round((1 - openPct) * 10)}px) scale(${0.97 + openPct * 0.03})`,
        }}
      >
        {/* TOP ROW: Grandia Icon Ribbon + Active Full Title-Case Heading + Guilders */}
        <div className="flex flex-wrap items-start justify-between gap-2 px-1">
          <div className="flex flex-col gap-1">
            {/* 8 Hand-Crafted 16x16 Pixel-Art Tab Icons (Zero Abbreviations!) */}
            <div className="flex items-center gap-1.5">
              {TABS.map((t) => {
                const active = tab === t.id;
                const popY = active ? -3 - Math.round((1 - tabPct) * 4) : 0;
                return (
                  <button
                    key={t.id}
                    type="button"
                    title={t.title}
                    onClick={() => onSelectTab(t.id)}
                    style={{
                      transform: `translateY(${popY}px)`,
                      background: active
                        ? 'linear-gradient(180deg, #FFF5D0 0%, #E7C068 55%, #B78436 100%)'
                        : 'linear-gradient(180deg, #3A5940 0%, #2B4230 100%)',
                      border: active ? '2px solid #FFFBE8' : '2px solid #293F2D',
                      boxShadow: active
                        ? '0 0 10px rgba(255, 232, 138, 0.55), 0 3px 0 #1B281D'
                        : 'inset 0 1px 0 rgba(255,255,255,0.12), 0 2px 0 #1E3122',
                    }}
                    className="flex h-9 w-9 items-center justify-center rounded-[4px] transition-transform duration-150 hover:brightness-110"
                  >
                    <BakedMenuIcon iconIdx={t.iconIdx} size={26} dimmed={!active} />
                  </button>
                );
              })}
            </div>

            {/* Full, Unabbreviated Title-Case Storybook Heading */}
            <div
              className="flex items-baseline gap-3 pl-0.5"
              style={{
                transform: `translateX(${Math.round((1 - tabPct) * 8)}px)`,
                opacity: 0.4 + tabPct * 0.6,
              }}
            >
              <h2
                className="text-xl font-bold tracking-wide text-[#FFFBF0]"
                style={{
                  fontFamily: 'Georgia, "Palatino Linotype", "Book Antiqua", serif',
                  textShadow: '0 2px 0 #1B2B1E, 0 0 8px rgba(26, 44, 30, 0.5)',
                }}
              >
                {activeTabMeta.title}
              </h2>
              <span
                className="text-xs font-medium text-[#E5F2D9]"
                style={{
                  fontFamily: 'Georgia, serif',
                  textShadow: '0 1px 0 #1B2B1E',
                }}
              >
                {ui.zoneLabel}
              </span>
            </div>
          </div>

          {/* Right Header: Grandia-Style Guilders Readout + Play Time + Close */}
          <div className="flex items-start gap-3">
            <div className="text-right">
              <div
                className="text-[11px] font-bold tracking-wide text-[#FCE074]"
                style={{
                  fontFamily: 'Georgia, serif',
                  textShadow: '0 1.5px 0 #1A241B',
                }}
              >
                Guilders
              </div>
              <div
                className="text-2xl font-bold leading-none text-[#FFFDF4] tabular-nums"
                style={{
                  fontFamily: 'Georgia, serif',
                  textShadow: '0 2px 0 #1B2B1E',
                }}
              >
                {ui.guilders}
              </div>
              <div
                className="mt-0.5 text-[10px] text-[#DCECD2] tabular-nums"
                style={{ textShadow: '0 1px 0 #1B2B1E' }}
              >
                Level {ui.heroLevel} · {formatPlayTime(pm.playMinutes)}
              </div>
            </div>
            <button
              type="button"
              onClick={onClose}
              title="Close Menu (Esc)"
              className="mt-0.5 flex h-8 w-8 items-center justify-center rounded border-2 border-[#EFE0B8] bg-[#2D4331] text-[#FFF6DC] shadow hover:bg-[#3F5C44]"
            >
              <X className="h-4 w-4" />
            </button>
          </div>
        </div>

        {/* CENTER CONTENT STAGE (Textured Moss-Tapestry & Antique Brass Frame) */}
        <div
          ref={stageRef}
          className="flex-1 overflow-y-auto p-2.5"
          style={{
            ...GRANDIA_PANEL_STYLE,
            opacity: 0.45 + tabPct * 0.55,
            transform: `translateY(${Math.round((1 - tabPct) * 5)}px)`,
          }}
        >
          {/* TAB 0: PARTY & STATUS (Grandia Portrait Character Cards!) */}
          {tab === 0 && (
            <div className="space-y-1.5">
              <div className="flex flex-wrap items-center justify-between gap-2 px-1 text-xs text-[#E8F0DC]">
                <span style={{ fontFamily: 'Georgia, serif' }}>
                  Select a party member to lead the vanguard in battle
                </span>
                <span className="font-semibold text-[#FCE284] tabular-nums">
                  Experience {ui.heroExp} / {ui.expToNext} · Spirit Gauge {ui.spiritGauge}%
                </span>
              </div>

              <div className="grid grid-cols-1 gap-1.5 sm:grid-cols-2">
                {ui.party.map((m, idx) => {
                  const isSel = cursor === idx;
                  const isLead = ui.activeSlot === idx;
                  const hpPct = Math.round((m.hp / Math.max(1, m.maxHp)) * 100);
                  const mpPct = Math.round((m.mp / Math.max(1, m.maxMp)) * 100);
                  return (
                    <button
                      key={m.id}
                      type="button"
                      data-menu-selected={isSel ? 'true' : undefined}
                      onClick={() => onAction(idx)}
                      style={isSel ? GRANDIA_CARD_ACTIVE_STYLE : GRANDIA_CARD_STYLE}
                      className="flex items-stretch gap-2 p-1.5 text-left transition-transform duration-100 hover:brightness-105"
                    >
                      {/* Portrait / Emblem Frame with Grandia-style Name & Level Overlay */}
                      <div className="relative h-16 w-16 shrink-0 overflow-hidden rounded-[3px] border-2 border-[#C8AE76] bg-[#254032]">
                        {PARTY_PORTRAITS[m.spriteId] ? (
                          <img
                            src={PARTY_PORTRAITS[m.spriteId]}
                            alt={m.name}
                            className="h-full w-full object-cover"
                          />
                        ) : (
                          <div className="flex h-full w-full flex-col items-center justify-center bg-gradient-to-b from-[#3E6A52] to-[#23392A]">
                            <BakedMenuIcon iconIdx={5} size={32} />
                            <span className="text-[8px] font-semibold text-[#E8F2DA]">
                              {m.sign}
                            </span>
                          </div>
                        )}
                        <div
                          className="absolute inset-x-0 top-0 bg-gradient-to-b from-[#131E15]/85 to-transparent px-1 py-0.5 text-[10px] font-bold text-[#FFFDF4]"
                          style={{ fontFamily: 'Georgia, serif', textShadow: '0 1px 1px #000' }}
                        >
                          {m.name}
                        </div>
                        <div
                          className="absolute inset-x-0 bottom-0 flex items-baseline justify-between bg-gradient-to-t from-[#131E15]/90 to-transparent px-1 py-0.5"
                          style={{ textShadow: '0 1px 1px #000' }}
                        >
                          <span className="text-[8px] font-bold text-[#FCE074]">Lv</span>
                          <span className="text-xs font-bold leading-none text-white tabular-nums">
                            {ui.heroLevel}
                          </span>
                        </div>
                      </div>

                      {/* Stats & Skills Readout */}
                      <div className="flex min-w-0 flex-1 flex-col justify-between">
                        <div className="flex items-center justify-between gap-1">
                          <span
                            className="truncate text-xs font-bold text-[#FFF8E2]"
                            style={{ fontFamily: 'Georgia, serif', textShadow: '0 1px 0 #182219' }}
                          >
                            {isSel ? '▸ ' : ''}
                            {m.name}
                          </span>
                          <span
                            className={`rounded px-1.5 py-0.5 text-[10px] font-semibold ${
                              isLead
                                ? 'border border-[#FCE074] bg-[#5C4418] text-[#FFF2B2]'
                                : 'border border-[#5A7058] bg-[#243426] text-[#C8DAC2]'
                            }`}
                          >
                            {isLead ? 'Active Lead' : m.hp > 0 ? 'Good' : 'Fallen'}
                          </span>
                        </div>

                        <div className="space-y-1 text-[11px] tabular-nums">
                          <div>
                            <div className="flex justify-between">
                              <span className="font-bold text-[#FCE074]">HP</span>
                              <span className="font-semibold text-[#FFFDF4]">
                                {m.hp} / {m.maxHp}
                              </span>
                            </div>
                            <div className="mt-0.5 h-1.5 overflow-hidden rounded-sm bg-[#1A261C] p-[1px]">
                              <div
                                className="h-full rounded-sm bg-gradient-to-r from-[#5AB85C] to-[#98E27E]"
                                style={{ width: `${hpPct}%` }}
                              />
                            </div>
                          </div>
                          <div>
                            <div className="flex justify-between">
                              <span className="font-bold text-[#8EDAF6]">MP</span>
                              <span className="font-semibold text-[#FFFDF4]">
                                {m.mp} / {m.maxMp}
                              </span>
                            </div>
                            <div className="mt-0.5 h-1.5 overflow-hidden rounded-sm bg-[#1A261C] p-[1px]">
                              <div
                                className="h-full rounded-sm bg-gradient-to-r from-[#4292D0] to-[#7CD8F8]"
                                style={{ width: `${mpPct}%` }}
                              />
                            </div>
                          </div>
                        </div>

                        <div className="flex items-center justify-between gap-2 text-[10px] text-[#DAE6D2]">
                          <span>
                            Attack <b className="text-[#FCE074]">{m.atk}</b> · Defense{' '}
                            <b className="text-[#9CE0FA]">{m.def}</b>
                          </span>
                          <span className="truncate text-[#C4D6BC]">{m.skillName}</span>
                        </div>
                      </div>
                    </button>
                  );
                })}
              </div>
            </div>
          )}

          {/* TAB 1: ITEMS & FISHING CREEL */}
          {tab === 1 && (
            <div className="grid grid-cols-1 gap-3 sm:grid-cols-12">
              <div className="space-y-2 sm:col-span-7">
                <div className="px-0.5 text-xs font-semibold text-[#FCE074]" style={{ fontFamily: 'Georgia, serif' }}>
                  Consumables — Select to use on your party
                </div>
                {[
                  { name: 'Sun Tonic', qty: ui.potions, desc: 'Restores 45 HP and 10 MP to the whole party' },
                  { name: 'Star Drop', qty: ui.starDrops, desc: 'Restores 15 MP to every party member' },
                  { name: 'Familiar Treat', qty: ui.snacks, desc: 'Full HP & MP feast (also boosts Serenade by +14%)' },
                  { name: 'Golden Babana', qty: ui.babanas, desc: 'Sweet oasis fruit restoring 70 HP and 15 MP' },
                ].map((it, idx) => {
                  const isSel = cursor === idx;
                  return (
                    <button
                      key={it.name}
                      type="button"
                      onClick={() => onAction(idx)}
                      style={isSel ? GRANDIA_CARD_ACTIVE_STYLE : GRANDIA_CARD_STYLE}
                      className="flex w-full items-center justify-between gap-2.5 px-3 py-2 text-left"
                    >
                      <div className="flex items-center gap-2.5 min-w-0">
                        <BakedMenuIcon iconIdx={1} size={24} dimmed={it.qty <= 0} />
                        <div className="min-w-0">
                          <div className="text-sm font-bold text-[#FFFBF0]" style={{ fontFamily: 'Georgia, serif' }}>
                            {isSel ? '▸ ' : ''}
                            {it.name}
                          </div>
                          <div className="text-[11px] text-[#D2E2CC]">{it.desc}</div>
                        </div>
                      </div>
                      <span
                        className={`shrink-0 text-sm font-bold tabular-nums ${
                          it.qty > 0 ? 'text-[#FCE074]' : 'text-[#8C9E8C]'
                        }`}
                      >
                        ×{it.qty}
                      </span>
                    </button>
                  );
                })}
              </div>

              <div style={GRANDIA_CARD_STYLE} className="space-y-2 p-3 sm:col-span-5">
                <div className="text-sm font-bold text-[#FCE074]" style={{ fontFamily: 'Georgia, serif' }}>
                  Key Items & Fishing Creel
                </div>
                <div className="space-y-1.5 text-xs text-[#EAF2E2]">
                  <div className="flex justify-between">
                    <span className="text-[#C2D4BC]">Hollow Oak Wand</span>
                    <span className="font-semibold">{ui.hasWand ? 'Awakened' : 'Not Found'}</span>
                  </div>
                  <div className="flex justify-between">
                    <span className="text-[#C2D4BC]">Mido&apos;s Brass Bell</span>
                    <span className="font-semibold">{ui.hasMiloBell ? 'Carried' : '—'}</span>
                  </div>
                  <div className="flex justify-between">
                    <span className="text-[#C2D4BC]">Mouse Guild Key</span>
                    <span className="font-semibold">{ui.hasSewerKey ? 'Carried' : '—'}</span>
                  </div>
                  <div className="flex justify-between">
                    <span className="text-[#C2D4BC]">Fishing Lure</span>
                    <span className="font-semibold text-[#9CE0FA]">
                      {ui.lureTier === 2 ? 'Glow Lure' : ui.lureTier === 1 ? 'River Lure' : 'Basic Bobber'}
                    </span>
                  </div>
                </div>
                <div className="border-t border-[#556B52] pt-2">
                  <div className="mb-1 text-xs font-semibold text-[#FCE074]">
                    Caught Fish ({ui.fishTotalCaught} total)
                  </div>
                  <div className="grid grid-cols-2 gap-1 text-[11px]">
                    {ui.fishCatalog.map((f, fi) => (
                      <div key={f.name} className="flex justify-between text-[#DCE8D4]">
                        <span className="truncate">{f.name}</span>
                        <span className="font-semibold tabular-nums text-[#FCE074]">
                          ×{ui.fishBag[fi] ?? 0}
                        </span>
                      </div>
                    ))}
                  </div>
                </div>
              </div>
            </div>
          )}

          {/* TAB 2: ROWAN'S EQUIPMENT (Grandia Portrait + Gear Slots!) */}
          {tab === 2 && (
            <div className="grid grid-cols-1 gap-3 sm:grid-cols-12">
              <div style={GRANDIA_CARD_STYLE} className="flex flex-col items-center gap-2 p-3 sm:col-span-4">
                <div className="relative h-24 w-24 overflow-hidden rounded border-2 border-[#EFE0B8]">
                  <img src={portraitRowan} alt="Rowan" className="h-full w-full object-cover" />
                  <div className="absolute inset-x-0 bottom-0 bg-[#142016]/85 px-2 py-0.5 text-center text-xs font-bold text-[#FCE074]">
                    Rowan · Level {ui.heroLevel}
                  </div>
                </div>
                {rowan && (
                  <div className="grid w-full grid-cols-2 gap-1.5 text-xs tabular-nums">
                    <div className="rounded bg-[#223224] px-2 py-1 text-center">
                      <div className="text-[10px] text-[#B4C8B0]">Max HP</div>
                      <div className="font-bold text-[#9CE688]">{rowan.maxHp}</div>
                    </div>
                    <div className="rounded bg-[#223224] px-2 py-1 text-center">
                      <div className="text-[10px] text-[#B4C8B0]">Max MP</div>
                      <div className="font-bold text-[#8EDAF6]">{rowan.maxMp}</div>
                    </div>
                    <div className="rounded bg-[#223224] px-2 py-1 text-center">
                      <div className="text-[10px] text-[#B4C8B0]">Attack</div>
                      <div className="font-bold text-[#FCE074]">{rowan.atk}</div>
                    </div>
                    <div className="rounded bg-[#223224] px-2 py-1 text-center">
                      <div className="text-[10px] text-[#B4C8B0]">Defense</div>
                      <div className="font-bold text-[#9CE0FA]">{rowan.def}</div>
                    </div>
                  </div>
                )}
                <p className="text-center text-[10px] text-[#C8DAC2]">
                  Familiars fight with their innate species strengths.
                </p>
              </div>

              <div className="space-y-2 sm:col-span-8">
                {[
                  { slotName: 'Wand', slotIdx: 0, iconIdx: 8, tier: pm.eqWand, mask: pm.eqWandMask },
                  { slotName: 'Cloak', slotIdx: 1, iconIdx: 9, tier: pm.eqCloak, mask: pm.eqCloakMask },
                  { slotName: 'Charm', slotIdx: 2, iconIdx: 10, tier: pm.eqCharm, mask: pm.eqCharmMask },
                ].map((s) => {
                  const isSel = cursor === s.slotIdx;
                  const equipped = ui.equipCatalog[s.slotIdx * 4 + s.tier];
                  const ownedCount = [0, 1, 2, 3].filter((t) => (s.mask & (1 << t)) !== 0).length;
                  return (
                    <button
                      key={s.slotName}
                      type="button"
                      onClick={() => onAction(s.slotIdx)}
                      style={isSel ? GRANDIA_CARD_ACTIVE_STYLE : GRANDIA_CARD_STYLE}
                      className="flex w-full items-center justify-between gap-3 px-3 py-2.5 text-left"
                    >
                      <div className="flex items-center gap-3 min-w-0">
                        <div className="flex h-10 w-10 shrink-0 items-center justify-center rounded border border-[#A88C54] bg-[#223224]">
                          <BakedMenuIcon iconIdx={s.iconIdx} size={28} />
                        </div>
                        <div className="min-w-0">
                          <div className="text-[11px] font-bold text-[#FCE074]">
                            {isSel ? '▸ ' : ''}
                            {s.slotName}
                          </div>
                          <div className="text-sm font-bold text-[#FFFBF0]" style={{ fontFamily: 'Georgia, serif' }}>
                            {equipped?.name ?? 'None'}
                          </div>
                          <div className="text-[11px] text-[#CFE0C8]">{equipped?.desc}</div>
                        </div>
                      </div>
                      <div className="text-right text-xs shrink-0">
                        <div className="font-semibold text-[#9CE688] tabular-nums">
                          {equipped && equipped.atk > 0 ? `+${equipped.atk} Attack ` : ''}
                          {equipped && equipped.def > 0 ? `+${equipped.def} Defense ` : ''}
                          {equipped && equipped.hp > 0 ? `+${equipped.hp} HP ` : ''}
                          {equipped && equipped.mp > 0 ? `+${equipped.mp} MP` : ''}
                          {equipped &&
                          equipped.atk === 0 &&
                          equipped.def === 0 &&
                          equipped.hp === 0 &&
                          equipped.mp === 0
                            ? 'Starter Gear'
                            : ''}
                        </div>
                        <div className="mt-0.5 text-[10px] text-[#C6D6BE]">
                          Owned {ownedCount} of 4 · Select to swap
                        </div>
                      </div>
                    </button>
                  );
                })}
              </div>
            </div>
          )}

          {/* TAB 3: WIZARD'S COMPANION SPELLBOOK */}
          {tab === 3 && (
            <div className="space-y-2.5">
              <div className="flex items-center justify-between px-0.5 text-xs text-[#E8F0DC]">
                <span style={{ fontFamily: 'Georgia, serif' }}>
                  Rowan&apos;s Wizard&apos;s Companion — Field spells can be cast right here
                </span>
                {rowan && (
                  <span className="font-bold text-[#8EDAF6] tabular-nums">
                    Rowan MP: {rowan.mp} / {rowan.maxMp}
                  </span>
                )}
              </div>
              <div className="grid grid-cols-1 gap-2 sm:grid-cols-2">
                {ui.spellCatalog.map((sp, idx) => {
                  const unlocked = (pm.spellsUnlockedMask & (1 << idx)) !== 0;
                  const isSel = cursor === idx;
                  const canCastHere = unlocked && (idx === 1 || idx === 7);
                  return (
                    <button
                      key={sp.name}
                      type="button"
                      onClick={() => onAction(idx)}
                      style={isSel ? GRANDIA_CARD_ACTIVE_STYLE : GRANDIA_CARD_STYLE}
                      className={`flex items-center justify-between gap-2.5 px-3 py-2 text-left ${
                        !unlocked ? 'opacity-60' : ''
                      }`}
                    >
                      <div className="flex items-center gap-2.5 min-w-0">
                        <BakedMenuIcon iconIdx={3} size={24} dimmed={!unlocked} />
                        <div className="min-w-0">
                          <div className="text-sm font-bold text-[#FFFBF0]" style={{ fontFamily: 'Georgia, serif' }}>
                            {isSel ? '▸ ' : ''}
                            {unlocked ? sp.name : 'Unlearned Spell'}
                          </div>
                          <div className="truncate text-[11px] text-[#CFE0C8]">
                            {unlocked ? sp.desc : 'Discover this page along your journey'}
                          </div>
                        </div>
                      </div>
                      <div className="text-right shrink-0">
                        <div className="text-xs font-bold text-[#8EDAF6] tabular-nums">
                          {unlocked && sp.mpCost > 0 ? `${sp.mpCost} MP` : unlocked ? 'Story' : 'Locked'}
                        </div>
                        {canCastHere && (
                          <div className="text-[10px] font-semibold text-[#9CE688]">Castable</div>
                        )}
                      </div>
                    </button>
                  );
                })}
              </div>
            </div>
          )}

          {/* TAB 4: NI NO KUNI HEART LOCKET */}
          {tab === 4 && (
            <div className="space-y-2.5">
              <div className="flex flex-wrap items-center justify-between gap-2 px-0.5 text-xs">
                <span className="text-[#FFD8E6]" style={{ fontFamily: 'Georgia, serif' }}>
                  Hearthglass Locket — Carries at most one piece of each virtue at a time
                </span>
                <span className="font-bold text-[#FCE074] tabular-nums">
                  {virtueCount} of {ui.virtueCatalog.length} Virtues Held
                </span>
              </div>
              <div className="grid grid-cols-2 gap-2 sm:grid-cols-4">
                {ui.virtueCatalog.map((v, idx) => {
                  const held = (pm.heartLocketMask & (1 << idx)) !== 0;
                  const isSel = cursor === idx;
                  return (
                    <button
                      key={v.name}
                      type="button"
                      data-menu-selected={isSel ? 'true' : undefined}
                      onClick={() => onAction(idx)}
                      style={
                        held
                          ? {
                              background: 'linear-gradient(180deg, #622D48 0%, #441D32 100%)',
                              border: isSel ? '2px solid #FFF4C4' : '2px solid #FFB2CE',
                              boxShadow: '0 0 10px rgba(255, 140, 182, 0.35), 0 2px 0 #1E141C',
                              borderRadius: '4px',
                            }
                          : isSel
                            ? GRANDIA_CARD_ACTIVE_STYLE
                            : GRANDIA_CARD_STYLE
                      }
                      className={`flex flex-col items-start gap-1.5 p-2.5 text-left ${!held && !isSel ? 'opacity-80' : ''}`}
                    >
                      <div className="flex w-full items-center justify-between gap-1">
                        <span className="text-xs font-bold text-[#FFFBF0]" style={{ fontFamily: 'Georgia, serif' }}>
                          {isSel ? '▸ ' : ''}
                          {v.name}
                        </span>
                        <BakedMenuIcon iconIdx={11} size={20} dimmed={!held} />
                      </div>
                      <span className="text-[10px] leading-snug text-[#DCE6D6]">{v.desc}</span>
                      <span
                        className={`mt-auto text-[10px] font-semibold ${
                          held ? 'text-[#FFE894]' : 'text-[#A2B4A0]'
                        }`}
                      >
                        {held ? '1 of 1 Held' : 'Empty Socket'}
                      </span>
                    </button>
                  );
                })}
              </div>
            </div>
          )}

          {/* TAB 5: FAMILIAR BESTIARY */}
          {tab === 5 && (
            <div className="space-y-2.5">
              <div className="flex items-center justify-between px-0.5 text-xs">
                <span className="text-[#E8F0DC]" style={{ fontFamily: 'Georgia, serif' }}>
                  Capture familiars in battle to record their entries
                </span>
                <span className="font-bold text-[#FCE074] tabular-nums">
                  {caughtCount} of {ui.bestiaryCatalog.length} Discovered
                </span>
              </div>
              <div className="grid grid-cols-1 gap-2 sm:grid-cols-2">
                {ui.bestiaryCatalog.map((b, idx) => {
                  const caught = (pm.bestiaryCaughtMask & (1 << idx)) !== 0;
                  const isSel = cursor === idx;
                  return (
                    <button
                      key={b.name}
                      type="button"
                      data-menu-selected={isSel ? 'true' : undefined}
                      onClick={() => onAction(idx)}
                      style={isSel ? GRANDIA_CARD_ACTIVE_STYLE : GRANDIA_CARD_STYLE}
                      className={`flex items-center justify-between gap-2 px-3 py-1.5 text-left ${
                        !caught && !isSel ? 'opacity-65' : ''
                      }`}
                    >
                      <div className="flex items-center gap-2 min-w-0">
                        {caught && BESTIARY_PORTRAITS[b.name] ? (
                          <img
                            src={BESTIARY_PORTRAITS[b.name]}
                            alt={b.name}
                            className="h-7 w-7 shrink-0 rounded-[3px] border border-[#C8AE76] object-cover"
                          />
                        ) : (
                          <BakedMenuIcon iconIdx={5} size={22} dimmed={!caught} />
                        )}
                        <div className="min-w-0">
                          <div className="text-xs font-bold text-[#FFFBF0]" style={{ fontFamily: 'Georgia, serif' }}>
                            #{String(idx + 1).padStart(2, '0')} {caught ? b.name : 'Unknown Familiar'}
                          </div>
                          <div className="truncate text-[10px] text-[#CFE0C8]">
                            {caught ? `${b.habitat} · Sign: ${b.sign}` : 'Serenade and capture to unlock'}
                          </div>
                        </div>
                      </div>
                      <div className="text-right text-[11px] tabular-nums shrink-0">
                        {caught ? (
                          <span className="font-semibold text-[#FCE074]">
                            HP {b.baseHp} · Atk {b.baseAtk}
                          </span>
                        ) : (
                          <span className="text-[#9CB09A]">???</span>
                        )}
                      </div>
                    </button>
                  );
                })}
              </div>
            </div>
          )}

          {/* TAB 6: ADVENTURE JOURNAL & QUESTS */}
          {tab === 6 && (
            <div className="space-y-1.5">
              <div
                style={{
                  background: 'linear-gradient(180deg, #564528 0%, #3E311B 100%)',
                  border: '2px solid #F2D896',
                  borderRadius: '4px',
                }}
                className="px-3 py-1.5"
              >
                <div className="text-[10px] font-bold text-[#FCE074]" style={{ fontFamily: 'Georgia, serif' }}>
                  Current Main Story Objective
                </div>
                <div className="text-xs font-bold text-[#FFFBF0]" style={{ fontFamily: 'Georgia, serif' }}>
                  {ui.objectiveLabel}
                </div>
              </div>
              <div className="space-y-1">
                {ui.questCatalog.map((q, idx) => {
                  const st = Math.min(3, Math.max(0, pm.sideQuests[idx] ?? 0));
                  const isSel = cursor === idx;
                  return (
                    <button
                      key={q.name}
                      type="button"
                      data-menu-selected={isSel ? 'true' : undefined}
                      onClick={() => onAction(idx)}
                      style={isSel ? GRANDIA_CARD_ACTIVE_STYLE : GRANDIA_CARD_STYLE}
                      className="flex w-full items-center justify-between gap-2 px-2.5 py-1.5 text-left"
                    >
                      <div className="min-w-0">
                        <div className="text-xs font-bold text-[#FFFBF0]" style={{ fontFamily: 'Georgia, serif' }}>
                          {isSel ? '▸ ' : ''}
                          {q.name} <span className="font-normal text-[#C6D8C0]">— {q.giver}</span>
                        </div>
                        <div className="truncate text-[10px] text-[#D2E2CC]">{q.hint}</div>
                      </div>
                      <span
                        className={`shrink-0 rounded border px-2 py-0.5 text-[10px] font-semibold ${QUEST_STATUS_STYLES[st]}`}
                      >
                        {QUEST_STATUS_LABELS[st]}
                      </span>
                    </button>
                  );
                })}
              </div>
            </div>
          )}

          {/* TAB 7: SYSTEM & OPTIONS */}
          {tab === 7 && (
            <div className="space-y-1.5">
              {[
                {
                  label: 'Save Journey',
                  value: pm.canSaveInMenu
                    ? 'Available'
                    : ui.designerSandbox
                      ? 'Story Mode Only'
                      : 'World Map Only',
                  desc: pm.canSaveInMenu
                    ? 'Record your progress to one of three save slots'
                    : ui.designerSandbox
                      ? 'Saving is reserved for Story Mode so sandbox runs never overwrite saves'
                      : 'Travel out to the World Map (or visit a Waystone) to save',
                  disabled: !pm.canSaveInMenu,
                },
                {
                  label: 'Load Journey',
                  value: '3 Save Slots',
                  desc: 'Resume from any saved slot',
                  disabled: false,
                },
                {
                  label: 'Auto-Run',
                  value: pm.autoDash ? 'On' : 'Off',
                  desc: 'Sprint naturally while exploring (hold B to walk)',
                  disabled: false,
                },
                {
                  label: 'Battle Timing Window',
                  value: pm.optRelaxedTiming ? 'Relaxed (18 frames)' : 'Standard (12 frames)',
                  desc: 'Adjust Timed Strike and Parry sweet-spot forgiveness',
                  disabled: false,
                },
                {
                  label: 'Dialogue Text Speed',
                  value: pm.optFastText ? 'Fast' : 'Normal',
                  desc: 'Switch between classic storybook pacing and rapid text',
                  disabled: false,
                },
                {
                  label: 'Return to Title Screen',
                  value: 'Title',
                  desc: 'Leave this session and return to the Title Screen',
                  disabled: false,
                },
              ].map((opt, idx) => {
                const isSel = cursor === idx;
                return (
                  <button
                    key={opt.label}
                    type="button"
                    data-menu-selected={isSel ? 'true' : undefined}
                    onClick={() => onAction(idx)}
                    style={isSel ? GRANDIA_CARD_ACTIVE_STYLE : GRANDIA_CARD_STYLE}
                    className={`flex w-full items-center justify-between gap-2 px-3 py-1.5 text-left ${
                      opt.disabled ? 'opacity-65' : ''
                    }`}
                  >
                    <div className="min-w-0">
                      <div className="text-xs font-bold text-[#FFFBF0]" style={{ fontFamily: 'Georgia, serif' }}>
                        {isSel ? '▸ ' : ''}
                        {opt.label}
                      </div>
                      <div className="text-[10px] text-[#CFE0C8]">{opt.desc}</div>
                    </div>
                    <span
                      className={`shrink-0 text-xs font-bold ${
                        opt.disabled ? 'text-[#A6B6A2]' : 'text-[#FCE074]'
                      }`}
                    >
                      {opt.value}
                    </span>
                  </button>
                );
              })}
            </div>
          )}
        </div>

        {/* BOTTOM LUNAR-STYLE ANIMATED PIP COMPANION & SPEECH RIBBON */}
        <div
          style={GRANDIA_PANEL_STYLE}
          className="flex items-center justify-between gap-3 px-3 py-1.5"
        >
          <div className="flex items-center gap-2.5 min-w-0">
            <div
              style={{ transform: `translateY(${pipBob}px)` }}
              className="h-10 w-10 shrink-0 overflow-hidden rounded-full border-2 border-[#EFE0B8] bg-[#243928] shadow"
            >
              <img src={portraitPip} alt="Pip" className="h-full w-full object-cover" />
            </div>
            <div className="min-w-0">
              <div className="text-[10px] font-bold text-[#FCE074]" style={{ fontFamily: 'Georgia, serif' }}>
                Pip
              </div>
              <div className="truncate text-xs text-[#FFFBF0]" style={{ fontFamily: 'Georgia, serif' }}>
                {pipSpeech}
              </div>
            </div>
          </div>
          <div className="hidden shrink-0 text-right text-[10px] text-[#D2E4CC] sm:block">
            Left / Right: Switch Icon · Space: Select · Esc: Close
          </div>
        </div>
      </div>
    </div>
  );
};
