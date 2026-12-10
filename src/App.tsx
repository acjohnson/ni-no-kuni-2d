import React, { useCallback, useEffect, useRef, useState } from 'react';
import {
  Award,
  ChevronRight,
  Coins,
  Compass,
  Fish,
  FolderOpen,
  Heart,
  Map as MapIcon,
  Play,
  RotateCcw,
  Save,
  Ship,
  ShoppingBag,
  Sliders,
  Sparkles,
  Volume2,
  VolumeX,
  X,
} from 'lucide-react';
import titleBgClean from './assets/images/title_bg_pip_v2_1796880093556.jpg';
import titleLogoCrest from './assets/images/title_logo_crest.png';
import { BattleHudOverlay } from './components/BattleHudOverlay';
import { CinemaTheater } from './components/CinemaTheater';
import { ControlsModal } from './components/ControlsModal';
import { EngineWorkbench } from './components/EngineWorkbench';
import { PortraitFrame } from './components/PortraitFrame';
import { WorldAtlasModal } from './components/WorldAtlasModal';
import { PauseMenuModal } from './components/PauseMenuModal';
import {
  CutsceneOpExport,
  EncounterPreset,
  EngineTuning,
  FamiliarSlot,
  HEARTH_VERSION,
  TITLE_INTRO_CHIME,
  TITLE_INTRO_DONE,
  TITLE_INTRO_FLASH_END,
  TITLE_INTRO_FLASH_HOLD,
  TITLE_INTRO_FLASH_PEAK,
  TITLE_INTRO_FLASH_START,
  TITLE_INTRO_ZOOM_END,
  UiSnapshot,
  VEHICLE_NAMES,
} from './core/types';
import { RetroInputAdapter } from './host/inputAdapter';
import { PixelAtlas } from './host/pixelAtlas';
import { SoftwarePpuRenderer } from './host/ppuRenderer';
import { RetroSynthAudio } from './host/synthAudio';
import { WasmHearthEngine } from './host/wasmEngine';

const FISH_SPECIES_PALETTES: Record<number, { fin: string; body: string; hi: string; belly: string; cream: string; gill: string }> = {
  0: { fin: '#D45224', body: '#F49A2C', hi: '#FFE078', belly: '#FFD868', cream: '#FFF8CC', gill: '#B8441C' },
  1: { fin: '#287C64', body: '#42AE82', hi: '#9AF0C4', belly: '#E8D8B0', cream: '#FFF8E8', gill: '#1E5E4C' },
  2: { fin: '#C03048', body: '#F0606C', hi: '#FFB4AC', belly: '#FFD488', cream: '#FFF2D4', gill: '#9C243C' },
  3: { fin: '#1A788C', body: '#2EC4C8', hi: '#A4FFF0', belly: '#9CF078', cream: '#E4FFCC', gill: '#14586A' },
  4: { fin: '#E0382C', body: '#FFC428', hi: '#FFF288', belly: '#FFE87C', cream: '#FFFFFF', gill: '#C86818' },
  5: { fin: '#5A3E28', body: '#7A5438', hi: '#A87C54', belly: '#463020', cream: '#689454', gill: '#48301E' },
};

function PixelFishSprite({
  facingLeft = false,
  species = 0,
  caughtTrophy = false,
  className = 'h-7 w-7',
}: {
  facingLeft?: boolean;
  species?: number;
  caughtTrophy?: boolean;
  className?: string;
}) {
  const pal = FISH_SPECIES_PALETTES[caughtTrophy ? (species % 6) : 0] ?? FISH_SPECIES_PALETTES[0];
  if (caughtTrophy && species === 5) {
    return (
      <svg
        viewBox="0 0 16 16"
        shapeRendering="crispEdges"
        className={className}
        aria-hidden="true"
      >
        <rect x="4" y="1" width="7" height="1" fill="#141828" />
        <rect x="4" y="2" width="1" height="9" fill="#141828" />
        <rect x="10" y="2" width="1" height="5" fill="#141828" />
        <rect x="5" y="2" width="5" height="1" fill={pal.hi} />
        <rect x="5" y="3" width="5" height="5" fill={pal.body} />
        <rect x="6" y="4" width="1" height="1" fill={pal.gill} />
        <rect x="6" y="6" width="1" height="1" fill={pal.gill} />
        <rect x="11" y="7" width="3" height="1" fill="#141828" />
        <rect x="5" y="8" width="9" height="2" fill={pal.body} />
        <rect x="14" y="8" width="1" height="3" fill="#141828" />
        <rect x="3" y="9" width="1" height="3" fill="#141828" />
        <rect x="4" y="10" width="10" height="1" fill={pal.belly} />
        <rect x="3" y="11" width="12" height="1" fill="#141828" />
        <rect x="4" y="12" width="2" height="1" fill={pal.cream} />
        <rect x="10" y="12" width="4" height="1" fill="#141828" />
      </svg>
    );
  }
  return (
    <svg
      viewBox="0 0 16 16"
      shapeRendering="crispEdges"
      className={className}
      style={{ transform: facingLeft ? 'scaleX(-1)' : undefined }}
      aria-hidden="true"
    >
      {/* Outline */}
      <rect x="6" y="1" width="4" height="1" fill="#141828" />
      <rect x="5" y="2" width="6" height="1" fill="#141828" />
      <rect x="1" y="3" width="2" height="1" fill="#141828" />
      <rect x="5" y="3" width="7" height="1" fill="#141828" />
      <rect x="0" y="4" width="14" height="2" fill="#141828" />
      <rect x="1" y="6" width="14" height="4" fill="#141828" />
      <rect x="0" y="10" width="14" height="2" fill="#141828" />
      <rect x="1" y="12" width="2" height="1" fill="#141828" />
      <rect x="6" y="12" width="6" height="1" fill="#141828" />
      <rect x="7" y="13" width="4" height="1" fill="#141828" />
      {/* Fins */}
      <rect x="6" y="2" width="4" height="1" fill={pal.fin} />
      <rect x="1" y="4" width="2" height="2" fill={pal.fin} />
      <rect x="1" y="5" width="3" height="1" fill={pal.fin} />
      <rect x="2" y="6" width="2" height="1" fill={pal.fin} />
      <rect x="3" y="7" width="1" height="2" fill={pal.fin} />
      <rect x="2" y="9" width="2" height="1" fill={pal.fin} />
      <rect x="1" y="10" width="3" height="1" fill={pal.fin} />
      <rect x="1" y="11" width="2" height="1" fill={pal.fin} />
      <rect x="8" y="12" width="2" height="1" fill={pal.fin} />
      {/* Body & dorsal highlight */}
      <rect x="6" y="3" width="4" height="1" fill={pal.body} />
      <rect x="5" y="4" width="7" height="2" fill={pal.body} />
      <rect x="6" y="4" width="4" height="2" fill={pal.hi} />
      <rect x="4" y="6" width="10" height="3" fill={pal.body} />
      <rect x="4" y="9" width="9" height="1" fill={pal.body} />
      <rect x="5" y="10" width="7" height="2" fill={pal.body} />
      {/* Golden belly & cream shimmer */}
      <rect x="6" y="9" width="4" height="3" fill={pal.belly} />
      <rect x="7" y="10" width="2" height="1" fill={pal.cream} />
      {/* Gill arc & eye glint */}
      <rect x="9" y="6" width="1" height="3" fill={pal.gill} />
      <rect x="11" y="6" width="1" height="1" fill="#101420" />
      <rect x="12" y="6" width="1" height="1" fill="#FFFFFF" />
    </svg>
  );
}

export default function App() {
  const canvasRef = useRef<HTMLCanvasElement | null>(null);
  const engineRef = useRef<WasmHearthEngine | null>(null);
  const atlasRef = useRef<PixelAtlas | null>(null);
  const cutsceneOpsRef = useRef<CutsceneOpExport[]>([]);
  const rendererRef = useRef<SoftwarePpuRenderer | null>(null);
  const inputRef = useRef<RetroInputAdapter | null>(null);
  const audioRef = useRef<RetroSynthAudio | null>(null);

  if (!rendererRef.current) rendererRef.current = new SoftwarePpuRenderer();
  if (!inputRef.current) inputRef.current = new RetroInputAdapter();
  if (!audioRef.current) audioRef.current = new RetroSynthAudio();

  const [ui, setUi] = useState<UiSnapshot | null>(null);
  const [loadError, setLoadError] = useState<string | null>(null);
  const [workbenchOpen, setWorkbenchOpen] = useState(false);
  const [controlsOpen, setControlsOpen] = useState(false);
  const [crtEnabled, setCrtEnabled] = useState(true);
  const [muted, setMuted] = useState(false);
  const [splashStage, setSplashStage] = useState<0 | 1 | 2>(0);
  const [splashVisible, setSplashVisible] = useState(false);
  const [titleVisible, setTitleVisible] = useState(false);
  const splashStageRef = useRef<0 | 1 | 2>(0);
  const prevFishPosRef = useRef<number>(50);
  const fishFacingLeftRef = useRef<boolean>(false);

  const skipSplash = useCallback(() => {
    if (splashStageRef.current < 2) {
      splashStageRef.current = 2;
      setSplashStage(2);
      engineRef.current?.resetTitleIntro();
      const audio = audioRef.current;
      if (audio) {
        audio.setBgmSuspended(true);
        audio.unlock();
      }
    }
  }, []);

  useEffect(() => {
    const audio = audioRef.current;
    if (splashStage === 2) {
      engineRef.current?.resetTitleIntro();
      setTitleVisible(true);
      if (audio) {
        audio.setBgmSuspended(true);
        audio.unlock();
      }
      return;
    }
    const stage: 0 | 1 = splashStage;
    audio?.setBgmSuspended(true);
    setSplashVisible(false);
    const fadeIn = window.setTimeout(() => {
      setSplashVisible(true);
      audio?.playBootChime(stage);
    }, 80);
    const fadeOut = window.setTimeout(() => {
      setSplashVisible(false);
    }, 2850);
    const nextCard = window.setTimeout(() => {
      const next = (splashStage + 1) as 1 | 2;
      splashStageRef.current = next;
      setSplashStage(next);
    }, 3450);
    return () => {
      window.clearTimeout(fadeIn);
      window.clearTimeout(fadeOut);
      window.clearTimeout(nextCard);
    };
  }, [splashStage]);

  const unlockAudio = useCallback(() => {
    audioRef.current?.unlock();
  }, []);

  const syncAfterUiAction = useCallback(() => {
    const engine = engineRef.current;
    const audio = audioRef.current;
    if (!engine) return;
    if (audio) {
      const pendingSfx = engine.consumePendingSfx();
      if (pendingSfx.length > 0) {
        audio.processQueue(pendingSfx);
      }
    }
    setUi(engine.getUiSnapshot());
  }, []);

  /* Load WebAssembly C99 Core & Run Fixed-Timestep 60Hz Engine Loop */
  useEffect(() => {
    const renderer = rendererRef.current!;
    const input = inputRef.current!;
    const audio = audioRef.current!;

    input.attach();

    let cancelled = false;
    let rafId = 0;

    const onGlobalKey = (e: KeyboardEvent) => {
      if (e.code === 'Tab') {
        e.preventDefault();
        setWorkbenchOpen((prev) => !prev);
      }
      if (splashStageRef.current < 2) {
        splashStageRef.current = 2;
        setSplashStage(2);
        engineRef.current?.resetTitleIntro();
        audio.setBgmSuspended(true);
      }
      audio.unlock();
    };
    const onGlobalGesture = () => {
      audio.unlock();
    };
    window.addEventListener('keydown', onGlobalKey);
    window.addEventListener('pointerdown', onGlobalGesture, { passive: true });
    window.addEventListener('touchstart', onGlobalGesture, { passive: true });

    WasmHearthEngine.create('/hearth_core.wasm')
      .then((engine) => {
        if (cancelled) return;
        engineRef.current = engine;
        atlasRef.current = new PixelAtlas(engine.palettes, engine.zonePalettes);
        cutsceneOpsRef.current = engine.getCutsceneIntroOps();
        setUi(engine.getUiSnapshot());

        const atlas = atlasRef.current;
        let lastTime = performance.now();
        let accumulator = 0;
        const STEP_MS = 1000 / 60;
        let frameSinceSync = 0;

        const tick = (now: number) => {
          const elapsed = Math.min(64, now - lastTime);
          lastTime = now;
          accumulator += elapsed;

          let latestPacket = null;
          let steps = 0;
          while (accumulator >= STEP_MS && steps < 4) {
            const padBits =
              splashStageRef.current < 2 ? 0 : input.poll(engine.getEscapeContextBit());
            latestPacket = engine.step(padBits);
            if (splashStageRef.current >= 2) {
              const titleIntroHoldingBgm =
                latestPacket.mode === 'TITLE' &&
                engine.getUiSnapshot().titleIntroTick < TITLE_INTRO_DONE;
              audio.setBgmSuspended(titleIntroHoldingBgm);
              if (!titleIntroHoldingBgm) {
                audio.setTrack(latestPacket.bgmId);
              }
              if (latestPacket.sfxQueue.length > 0) {
                audio.processQueue(latestPacket.sfxQueue);
              }
            }
            accumulator -= STEP_MS;
            steps++;
          }

          if (latestPacket && canvasRef.current) {
            const renderSnap = engine.getUiSnapshot();
            renderer.render(
              canvasRef.current,
              latestPacket,
              engine.map,
              atlas,
              renderSnap.party,
              renderSnap.saveMenu.returnMode === 'TITLE'
            );
          }

          frameSinceSync += steps;
          if (
            frameSinceSync >= 3 ||
            (latestPacket &&
              (latestPacket.mode === 'INTRO' ||
                latestPacket.mode === 'FISHING' ||
                latestPacket.mode === 'TITLE' ||
                latestPacket.mode === 'SAVE_MENU' ||
                latestPacket.mode === 'CREDITS'))
          ) {
            frameSinceSync = 0;
            const snap = engine.getUiSnapshot();
            if (snap.fishing.active && snap.fishing.phase === 3) {
              if (snap.fishing.fishPos < prevFishPosRef.current) {
                fishFacingLeftRef.current = true;
              } else if (snap.fishing.fishPos > prevFishPosRef.current) {
                fishFacingLeftRef.current = false;
              }
              prevFishPosRef.current = snap.fishing.fishPos;
            }
            setUi(snap);
          }

          rafId = window.requestAnimationFrame(tick);
        };

        rafId = window.requestAnimationFrame(tick);
      })
      .catch((err) => {
        if (!cancelled) {
          setLoadError(err instanceof Error ? err.message : 'Failed to load WebAssembly core');
        }
      });

    return () => {
      cancelled = true;
      window.cancelAnimationFrame(rafId);
      window.removeEventListener('keydown', onGlobalKey);
      window.removeEventListener('pointerdown', onGlobalGesture);
      window.removeEventListener('touchstart', onGlobalGesture);
      input.detach();
      audio.dispose();
    };
  }, []);

  const blurFocus = () => {
    (document.activeElement as HTMLElement | null)?.blur?.();
  };

  const handleStartStory = () => {
    if (!engineRef.current) return;
    blurFocus();
    unlockAudio();
    engineRef.current.startStory();
    syncAfterUiAction();
  };

  const handleStartSandbox = () => {
    if (!engineRef.current) return;
    blurFocus();
    unlockAudio();
    engineRef.current.startSandbox();
    syncAfterUiAction();
  };

  const handleStartIntro = () => {
    if (!engineRef.current) return;
    blurFocus();
    unlockAudio();
    engineRef.current.startIntro();
    syncAfterUiAction();
  };

  const handleSkipIntro = () => {
    if (!engineRef.current) return;
    blurFocus();
    unlockAudio();
    engineRef.current.skipIntro();
    syncAfterUiAction();
  };

  const handleToggleCinemaAuto = () => {
    if (!engineRef.current) return;
    blurFocus();
    unlockAudio();
    engineRef.current.toggleCinemaAuto();
    syncAfterUiAction();
  };

  const handleJumpBattle = (preset: EncounterPreset = 'SHRINE_BOSS') => {
    if (!engineRef.current) return;
    blurFocus();
    unlockAudio();
    engineRef.current.startQuickBattle(preset);
    syncAfterUiAction();
  };

  const handleToggleMute = () => {
    unlockAudio();
    const next = !muted;
    setMuted(next);
    audioRef.current!.setMuted(next);
  };

  const handleUpdateTuning = (partial: Partial<EngineTuning>) => {
    if (!engineRef.current) return;
    engineRef.current.setTuning(partial);
    syncAfterUiAction();
  };

  const handleCanvasClick = () => {
    if (!engineRef.current) return;
    unlockAudio();
    engineRef.current.uiTriggerTimedTap();
    syncAfterUiAction();
  };

  const handleBattleCommand = (cmdIdx: number) => {
    if (!engineRef.current) return;
    unlockAudio();
    engineRef.current.uiBattleCommand(cmdIdx);
    syncAfterUiAction();
  };

  const handleSwapFamiliar = (slot: FamiliarSlot) => {
    if (!engineRef.current) return;
    unlockAudio();
    engineRef.current.uiBattleSwapFamiliar(slot);
    syncAfterUiAction();
  };

  const handleSelectEnemy = (idx: number) => {
    if (!engineRef.current) return;
    unlockAudio();
    engineRef.current.uiBattleSelectEnemy(idx);
    syncAfterUiAction();
  };

  const handleSelectChoice = (idx: number) => {
    if (!engineRef.current) return;
    unlockAudio();
    engineRef.current.uiSelectDialogueChoice(idx);
    syncAfterUiAction();
  };

  const handleShopTab = (tab: number) => {
    if (!engineRef.current) return;
    unlockAudio();
    engineRef.current.uiShopTab(tab);
    syncAfterUiAction();
  };

  const handleShopSelect = (idx: number) => {
    if (!engineRef.current) return;
    unlockAudio();
    engineRef.current.uiShopSelect(idx);
    syncAfterUiAction();
  };

  const handleShopClose = () => {
    if (!engineRef.current) return;
    unlockAudio();
    engineRef.current.uiShopClose();
    syncAfterUiAction();
  };

  const handleToggleAtlas = () => {
    if (!engineRef.current) return;
    blurFocus();
    unlockAudio();
    engineRef.current.toggleAtlas();
    syncAfterUiAction();
  };

  const handleDesignerCycleVehicle = () => {
    if (!engineRef.current) return;
    blurFocus();
    unlockAudio();
    engineRef.current.designerCycleVehicle();
    syncAfterUiAction();
  };

  const handleDesignerWarpRegion = (regionId: number) => {
    if (!engineRef.current) return;
    blurFocus();
    unlockAudio();
    engineRef.current.designerWarpRegion(regionId);
    syncAfterUiAction();
  };

  const handlePressStart = () => {
    if (!engineRef.current) return;
    blurFocus();
    unlockAudio();
    engineRef.current.uiPressStart();
    syncAfterUiAction();
  };

  const handleOpenLoadMenu = () => {
    if (!engineRef.current) return;
    blurFocus();
    unlockAudio();
    engineRef.current.uiOpenSaveMenu(true, 0);
    syncAfterUiAction();
  };

  const handleOpenSaveMenu = () => {
    if (!engineRef.current) return;
    blurFocus();
    unlockAudio();
    engineRef.current.uiOpenSaveMenu(false, 1);
    syncAfterUiAction();
  };

  const handleOpenCredits = () => {
    if (!engineRef.current) return;
    blurFocus();
    unlockAudio();
    engineRef.current.uiOpenCredits();
    syncAfterUiAction();
  };

  const handleSaveSlotAction = (slot: number) => {
    if (!engineRef.current) return;
    blurFocus();
    unlockAudio();
    engineRef.current.uiSaveSlotAction(slot);
    syncAfterUiAction();
  };

  const handleSaveMenuClose = () => {
    if (!engineRef.current) return;
    blurFocus();
    unlockAudio();
    engineRef.current.uiSaveMenuClose();
    syncAfterUiAction();
  };

  const isSnes = ui?.tuning.ppuMode === 'SNES_256x224';
  const activeMember = ui ? ui.party[ui.activeSlot] : null;
  const designerAllowed =
    import.meta.env.VITE_DESIGNER_MODE !== '0' && (ui?.designerModeEnabled ?? true);
  const showVersion =
    import.meta.env.VITE_SHOW_VERSION !== '0' && (ui?.showVersionEnabled ?? true);
  const vesselLabel = VEHICLE_NAMES[ui?.activeVehicle ?? 0] ?? 'On Foot';

  return (
    <div className="flex h-screen w-screen flex-col overflow-hidden bg-[#11131A] text-[#ECE7DC]">
      {/* Strict 3-Zone Top Bar Contract */}
      <header className="flex h-13 shrink-0 items-center justify-between gap-8 border-b border-[#232838] bg-[#141721] px-6">
        {/* Zone 1: Clean Single-Line Wordmark */}
        <button
          type="button"
          onClick={() => {
            if (!engineRef.current) return;
            engineRef.current.returnToTitle();
            syncAfterUiAction();
          }}
          className="font-display text-lg font-semibold tracking-tight text-[#F6F1E6] whitespace-nowrap shrink-0 hover:text-[#F5B841] transition-colors"
        >
          Project Hearth
        </button>

        {/* Zone 2: 5 Clean Single-Line Nav Actions */}
        <nav className="hidden md:flex items-center gap-6 text-xs font-medium text-[#A4ADBF]">
          <button
            type="button"
            onClick={handleStartStory}
            className="whitespace-nowrap shrink-0 transition-colors hover:text-[#F6F1E6]"
          >
            New Story
          </button>
          {designerAllowed && (
            <button
              type="button"
              onClick={handleStartSandbox}
              className="whitespace-nowrap shrink-0 transition-colors hover:text-[#F6F1E6]"
            >
              Explore
            </button>
          )}
          {ui?.mode === 'EXPLORE' && (
            <button
              type="button"
              onClick={handleToggleAtlas}
              className="flex items-center gap-1 whitespace-nowrap shrink-0 transition-colors hover:text-[#F6F1E6]"
            >
              <MapIcon className="h-3.5 w-3.5 text-[#F5C45A]" />
              World Atlas
            </button>
          )}
          <button
            type="button"
            onClick={() => handleJumpBattle('SHRINE_BOSS')}
            className="whitespace-nowrap shrink-0 transition-colors hover:text-[#F6F1E6]"
          >
            Battle Arena
          </button>
          <button
            type="button"
            onClick={handleStartIntro}
            className="whitespace-nowrap shrink-0 transition-colors hover:text-[#F6F1E6]"
          >
            Opening Intro
          </button>
          <button
            type="button"
            onClick={() => setControlsOpen(true)}
            className="whitespace-nowrap shrink-0 transition-colors hover:text-[#F6F1E6]"
          >
            Controls
          </button>
          <button
            type="button"
            onClick={handleToggleMute}
            className="flex items-center gap-1.5 whitespace-nowrap shrink-0 transition-colors hover:text-[#F6F1E6]"
          >
            {muted ? <VolumeX className="h-3.5 w-3.5" /> : <Volume2 className="h-3.5 w-3.5" />}
            {muted ? 'Muted' : 'Audio On'}
          </button>
        </nav>

        {/* Zone 3: Single Primary Action */}
        <div className="flex items-center shrink-0">
          <button
            type="button"
            onClick={() => setWorkbenchOpen((v) => !v)}
            className={`flex items-center gap-2 rounded-md border px-3.5 py-1.5 text-xs font-semibold whitespace-nowrap shrink-0 transition-colors ${
              workbenchOpen
                ? 'border-[#D4942A] bg-[#D4942A] text-[#141721]'
                : 'border-[#31384D] bg-[#1C2130] text-[#F6F1E6] hover:border-[#D4942A]'
            }`}
          >
            <Sliders className="h-3.5 w-3.5" />
            Engine Workbench
          </button>
        </div>
      </header>

      {/* Main Theater + Optional Collapsible Workbench Drawer */}
      <div className="flex min-h-0 flex-1 overflow-hidden">
        <main className="flex min-w-0 flex-1 flex-col items-center justify-between overflow-hidden bg-[#0E1017]">
          {/* Centered 16-Bit Virtual PPU Monitor */}
          <div className="relative flex min-h-0 w-full flex-1 items-center justify-center p-3 sm:p-5">
            <div
              className={`relative flex max-h-full max-w-full items-center justify-center overflow-hidden rounded-lg border-2 border-[#2A3042] bg-[#0A0C12] shadow-2xl ${
                isSnes ? 'aspect-[256/224]' : 'aspect-[320/224]'
              }`}
              style={{ height: '100%', width: 'auto' }}
            >
              {/* Nearest-Neighbor Virtual PPU Canvas */}
              <canvas
                ref={canvasRef}
                width={isSnes ? 256 : 320}
                height={224}
                onClick={handleCanvasClick}
                className="pixelated h-full w-full cursor-pointer select-none object-contain"
              />

              {/* Subtle Optional CRT Scanline Phosphor Mask */}
              {crtEnabled && (
                <div className="crt-scanlines pointer-events-none absolute inset-0 opacity-65" />
              )}

              {/* Loading / Error State */}
              {!ui && (
                <div className="absolute inset-0 flex items-center justify-center bg-[#0E1017]/90 px-6 text-center font-mono text-xs text-[#AEB6C8]">
                  {loadError ? `Error: ${loadError}` : 'Initializing C99 WebAssembly Core...'}
                </div>
              )}

              {/* 7-ACT ILLUSTRATED OPENING CINEMA THEATER */}
              {ui?.mode === 'INTRO' && (
                <CinemaTheater
                  intro={ui.intro}
                  fadeLevel={ui.fadeLevel}
                  flashAlpha={ui.flashAlpha}
                  onAdvance={handleCanvasClick}
                  onToggleAuto={handleToggleCinemaAuto}
                  onSkip={handleSkipIntro}
                />
              )}

              {/* ANIMATED BOOT SPLASH LEAD-IN (Stately 3.45s/card with smooth fades, skippable by click or any key) */}
              {ui && splashStage < 2 && (
                <button
                  type="button"
                  onClick={() => {
                    unlockAudio();
                    skipSplash();
                  }}
                  className="absolute inset-0 z-30 flex flex-col items-center justify-center bg-[#06050C] px-6 text-center"
                >
                  <div
                    className={`absolute inset-0 flex flex-col items-center justify-center px-6 transition-opacity duration-500 ${
                      splashVisible ? 'opacity-100' : 'opacity-0'
                    }`}
                    style={{
                      background:
                        splashStage === 0
                          ? 'radial-gradient(circle at 50% 42%, #2B1F3A 0%, #141020 68%, #0B0812 100%)'
                          : 'radial-gradient(circle at 50% 42%, #193832 0%, #0E1D1C 68%, #081210 100%)',
                    }}
                  >
                    {splashStage === 0 ? (
                      <div className="flex flex-col items-center">
                        <div className="relative flex h-16 w-16 items-center justify-center rounded-full border-2 border-[#F0C060] bg-[#221A30] shadow-[0_0_28px_rgba(255,180,56,0.45)]">
                          <Sparkles className="h-8 w-8 animate-pulse text-[#FFE478]" />
                        </div>
                        <p className="mt-4 font-pixel-title text-sm tracking-widest text-[#FFE078] sm:text-base">
                          HEARTHWORKS INTERACTIVE
                        </p>
                        <div className="my-2.5 h-px w-44 bg-gradient-to-r from-transparent via-[#F0C060] to-transparent" />
                        <p className="font-pixel text-[11px] text-[#F6ECD4]">
                          16-Bit Storybook RPG Engine
                        </p>
                        <p className="mt-1 font-pixel text-[10px] text-[#7CE0F8]">
                          Build {HEARTH_VERSION}
                        </p>
                      </div>
                    ) : (
                      <div className="flex flex-col items-center">
                        <div className="relative flex h-16 w-16 items-center justify-center rounded-full border-2 border-[#E8B854] bg-[#162C28] shadow-[0_0_28px_rgba(232,68,82,0.45)]">
                          <Heart className="h-8 w-8 animate-pulse fill-[#E84452] text-[#FF9468]" />
                        </div>
                        <p className="mt-4 font-pixel-title text-base tracking-wider text-[#FFE884] sm:text-lg">
                          PROJECT HEARTH
                        </p>
                        <div className="my-2.5 h-px w-48 bg-gradient-to-r from-transparent via-[#E8B854] to-transparent" />
                        <p className="font-pixel text-[11px] text-[#F8EED8]">
                          Tales of Alderbrook &amp; Evertale
                        </p>
                        <p className="mt-1 font-pixel text-[10px] text-[#7CE4F8]">
                          A Handcrafted 16-Bit Journey
                        </p>
                      </div>
                    )}
                    <span className="absolute bottom-3 font-pixel text-[9px] tracking-wider text-[#ABA494]/75">
                      Click or Press Any Key to Skip
                    </span>
                  </div>
                </button>
              )}

              {/* OVERHAULED ILLUSTRATED SPLIT-WORLD TITLE SCREEN (Smooth 60fps Rayearth Crest Fly-In + White Flash + Split-World Particles) */}
              {ui?.mode === 'TITLE' && splashStage >= 2 && (() => {
                const SCALE_STEPS = [4.20, 3.55, 2.98, 2.50, 2.10, 1.77, 1.50, 1.29, 1.14, 1.04, 0.95, 1.03, 1.00];
                const CYT_STEPS   = [0.000, 0.078, 0.176, 0.297, 0.430, 0.570, 0.703, 0.820, 0.914, 0.977, 1.016, 0.992, 1.000];
                const itick = ui.titleIntroTick;
                const inIntroZoom = itick < TITLE_INTRO_FLASH_PEAK;
                let logoScale = 1;
                let logoCyPct = 24.87;
                if (inIntroZoom && itick < TITLE_INTRO_ZOOM_END) {
                  const pos = itick / 4;
                  const i0 = Math.min(12, Math.floor(pos));
                  const i1 = Math.min(12, i0 + 1);
                  const f = pos - i0;
                  const s = f * f * (3 - 2 * f); /* Smoothstep between 60fps keyframes */
                  logoScale = SCALE_STEPS[i0] + (SCALE_STEPS[i1] - SCALE_STEPS[i0]) * s;
                  const cyt = CYT_STEPS[i0] + (CYT_STEPS[i1] - CYT_STEPS[i0]) * s;
                  logoCyPct = 50 - (50 - 24.87) * cyt;
                }
                const flashOpacity =
                  itick < TITLE_INTRO_FLASH_START || itick >= TITLE_INTRO_FLASH_END
                    ? 0
                    : itick < TITLE_INTRO_FLASH_PEAK
                      ? (itick - TITLE_INTRO_FLASH_START) / (TITLE_INTRO_FLASH_PEAK - TITLE_INTRO_FLASH_START)
                      : itick < TITLE_INTRO_FLASH_HOLD
                        ? 1
                        : (TITLE_INTRO_FLASH_END - itick) / (TITLE_INTRO_FLASH_END - TITLE_INTRO_FLASH_HOLD);
                const chimeRevealed = itick >= TITLE_INTRO_CHIME;
                const kenBurnsActive = itick >= TITLE_INTRO_FLASH_END;
                return (
                <div
                  className="absolute inset-0 overflow-hidden bg-black select-none"
                  onClick={itick < TITLE_INTRO_DONE ? handlePressStart : undefined}
                >
                  <div
                    className={`absolute inset-0 transition-opacity duration-300 ${
                      titleVisible ? 'opacity-100' : 'opacity-0'
                    }`}
                  >
                    {/* Shared World + Crest Plane: Pre-mounted from tick 0 so GPU decoding never hitches at peak white,
                        and centered Ken Burns breathes both art & crest together with zero off-center snap */}
                    <div
                      className={`absolute inset-0 ${kenBurnsActive ? 'title-ken-burns' : ''}`}
                      style={{ willChange: 'transform' }}
                    >
                      <img
                        src={titleBgClean}
                        alt="Alderbrook autumn valley meeting Evertale's emerald islands"
                        referrerPolicy="no-referrer"
                        decoding="sync"
                        className={`pixelated absolute inset-0 h-full w-full object-cover object-center ${
                          inIntroZoom ? 'opacity-0' : 'opacity-100'
                        }`}
                      />

                      {/* Separated PROJECT HEARTH Logo + Flame Shield: Smooth 60fps Fly-In -> Resting Crest over Hollow Oak */}
                      <img
                        src={titleLogoCrest}
                        alt="Project Hearth"
                        referrerPolicy="no-referrer"
                        decoding="sync"
                        className="pointer-events-none absolute left-1/2 z-[2] w-[43%] max-w-none select-none"
                        style={{
                          top: `${logoCyPct.toFixed(3)}%`,
                          transform: `translate3d(-50%, -50%, 0) scale(${logoScale.toFixed(4)})`,
                          transformOrigin: '50% 50%',
                          willChange: 'transform',
                        }}
                      />
                    </div>

                    {/* Soft Breathing Emerald-Gold Glow along the Central Oak Portal Fissure */}
                    {chimeRevealed && (
                      <div
                        className="title-portal-glow pointer-events-none absolute left-1/2 top-[44%] h-[42%] w-[18%] -translate-x-1/2 -translate-y-1/2 rounded-full blur-2xl"
                        style={{
                          background:
                            'radial-gradient(ellipse at center, rgba(164, 255, 198, 0.72) 0%, rgba(248, 224, 134, 0.32) 48%, transparent 78%)',
                        }}
                      />
                    )}

                    {/* Subtle bottom vignette scrim only on Stage 1 Menu (Stage 0 Press Start keeps artwork 100% pure!) */}
                    {ui.titlePhase !== 0 && (
                      <div
                        className="pointer-events-none absolute inset-x-0 bottom-0 h-[44%]"
                        style={{
                          background:
                            'linear-gradient(to top, rgba(16, 24, 18, 0.56) 0%, rgba(16, 24, 18, 0.18) 60%, transparent 100%)',
                        }}
                      />
                    )}

                    {/* 14 Animated Split-World Particles: Reveal on Celestial Chime (tick 104) */}
                    {chimeRevealed && (
                      <div className="pointer-events-none absolute inset-0 overflow-hidden">
                        {[0, 1, 2, 3, 4, 5, 6].map((i) => (
                          <span
                            key={`title-leaf-${i}`}
                            className="title-leaf-drift absolute"
                            style={{
                              left: `${-2 + i * 7.2}%`,
                              top: `${6 + ((i * 17) % 48)}%`,
                              width: i % 2 === 0 ? '8px' : '7px',
                              height: i % 2 === 0 ? '5px' : '4px',
                              borderRadius: '65% 25% 65% 25%',
                              background:
                                i % 2 === 0
                                  ? 'linear-gradient(135deg, #FFE48A 0%, #F5B841 48%, #C96A1E 100%)'
                                  : 'linear-gradient(135deg, #FFBE78 0%, #E86A38 52%, #A6331C 100%)',
                              boxShadow: '0 0 6px rgba(245, 168, 56, 0.55)',
                              animationDuration: `${7.2 + (i % 4) * 1.4}s`,
                              animationDelay: `${-(i * 1.35)}s`,
                            }}
                          />
                        ))}
                        {[0, 1, 2, 3, 4, 5, 6].map((k) => (
                          <span
                            key={`title-mote-${k}`}
                            className="title-mote-float absolute rounded-full"
                            style={{
                              left: `${48 + k * 7.4}%`,
                              top: `${32 + ((k * 13) % 52)}%`,
                              width: k % 2 === 0 ? '6px' : '5px',
                              height: k % 2 === 0 ? '6px' : '5px',
                              backgroundColor: k % 2 === 0 ? '#7CF8C8' : '#FFF1A8',
                              boxShadow:
                                k % 2 === 0
                                  ? '0 0 10px 3px rgba(124, 248, 200, 0.85), inset 0 0 2px #FFFFFF'
                                  : '0 0 10px 3px rgba(255, 241, 168, 0.85), inset 0 0 2px #FFFFFF',
                              animationDuration: `${5.4 + (k % 3) * 1.5}s`,
                              animationDelay: `${-(k * 1.1)}s`,
                            }}
                          />
                        ))}
                      </div>
                    )}

                    {/* Luminous Pure-White Flash Overlay (ticks 58..92) */}
                    {flashOpacity > 0 && (
                      <div
                        className="pointer-events-none absolute inset-0 z-20 bg-white"
                        style={{ opacity: flashOpacity }}
                      />
                    )}

                    {/* Two-Stage Title Overlay: Stage 0 = Unboxed Iconic Pulsating "Press Start" (reveals at tick 104), Stage 1 = Cohesive Grandia Menu */}
                    {ui.titlePhase === 0 ? (
                    chimeRevealed ? (
                    <div className="relative z-10 flex h-full flex-col items-center justify-center px-4 pt-[12%] text-center">
                      <button
                        type="button"
                        onClick={handlePressStart}
                        className="font-pixel animate-pulse cursor-pointer bg-transparent px-2 py-1 text-base font-bold tracking-[0.1em] text-[#FFF6CC] transition-transform hover:scale-105 focus:outline-none sm:text-lg"
                        style={{
                          textShadow:
                            '0 2px 0 #14101C, 2px 0 0 #14101C, -2px 0 0 #14101C, 0 -1px 0 #14101C, 0 0 14px rgba(18, 14, 24, 0.95), 0 0 24px rgba(248, 214, 118, 0.55)',
                        }}
                      >
                        Press Start
                      </button>
                    </div>
                    ) : null
                  ) : (
                    <>
                      <div className="relative z-10 flex h-full flex-col items-center justify-end px-4 pb-5 text-center sm:pb-6">
                        <div
                          className="w-full max-w-[248px] px-3 py-2.5 sm:max-w-[272px] sm:px-3.5 sm:py-3"
                          style={{
                            background:
                              'radial-gradient(circle at 22% 18%, rgba(86, 118, 84, 0.42), transparent 55%), radial-gradient(circle at 80% 78%, rgba(34, 52, 36, 0.55), transparent 60%), linear-gradient(180deg, rgba(58, 80, 59, 0.95) 0%, rgba(45, 64, 48, 0.96) 55%, rgba(39, 55, 41, 0.97) 100%)',
                            border: '2px solid #EFE0B8',
                            boxShadow:
                              'inset 0 0 0 2px #7B6036, inset 0 0 0 3px #1B261C, 0 6px 20px rgba(10, 16, 12, 0.72)',
                            borderRadius: '4px',
                          }}
                        >
                          <div className="flex flex-col gap-1.5">
                            {(
                              [
                                {
                                  label: 'Start New Game',
                                  icon: <Play className="h-3.5 w-3.5 fill-current" />,
                                  action: handleStartStory,
                                },
                                {
                                  label: 'Load Game',
                                  icon: <FolderOpen className="h-3.5 w-3.5 text-[#9CE0FA]" />,
                                  action: handleOpenLoadMenu,
                                },
                                ...(designerAllowed
                                  ? [
                                      {
                                        label: 'Explore Evertale',
                                        icon: <Compass className="h-3.5 w-3.5 text-[#FFE082]" />,
                                        action: handleStartSandbox,
                                      },
                                    ]
                                  : []),
                                {
                                  label: 'Credits',
                                  icon: <Award className="h-3.5 w-3.5 text-[#B2F09C]" />,
                                  action: handleOpenCredits,
                                },
                              ] as const
                            ).map((item, idx) => {
                              const selected = ui.titleCursor === idx;
                              return (
                                <button
                                  key={item.label}
                                  type="button"
                                  onClick={item.action}
                                  className={`font-pixel flex w-full items-center justify-between px-3 py-1.5 text-left text-xs transition-all ${
                                    selected
                                      ? 'font-bold text-[#FFF6C8]'
                                      : 'text-[#F2E9D4] hover:text-[#FFF4CC]'
                                  }`}
                                  style={
                                    selected
                                      ? {
                                          background:
                                            'linear-gradient(180deg, rgba(96, 118, 72, 0.96) 0%, rgba(62, 82, 48, 0.98) 100%)',
                                          border: '2px solid #FFF4C4',
                                          boxShadow:
                                            'inset 0 0 0 1px #C89A3E, 0 0 10px rgba(248, 214, 118, 0.35)',
                                          borderRadius: '4px',
                                        }
                                      : {
                                          background:
                                            'linear-gradient(180deg, rgba(64, 88, 64, 0.85) 0%, rgba(44, 64, 46, 0.92) 100%)',
                                          border: '2px solid #B59F72',
                                          boxShadow: 'inset 0 0 0 1px #554224',
                                          borderRadius: '4px',
                                        }
                                  }
                                >
                                  <span className="flex items-center gap-2">
                                    {item.icon}
                                    {item.label}
                                  </span>
                                  {selected && <ChevronRight className="h-3.5 w-3.5 text-[#FFF4C4]" />}
                                </button>
                              );
                            })}
                          </div>
                        </div>
                      </div>
                      {showVersion && (
                        <span
                          className="pointer-events-none absolute right-2 bottom-1.5 z-10 font-pixel text-[9px] tracking-wider text-[#F2EAD8]/75"
                          style={{ textShadow: '0 1px 2px rgba(10, 14, 12, 0.95)' }}
                        >
                          {HEARTH_VERSION}
                        </span>
                      )}
                    </>
                  )}
                  </div>
                </div>
                );
              })()}

              {/* 3-SLOT SAVE / LOAD GAME OVERLAY */}
              {ui?.mode === 'SAVE_MENU' && (
                <div
                  className={`absolute inset-0 z-20 flex items-center justify-center px-4 py-3 ${
                    ui.saveMenu.returnMode === 'TITLE' ? 'bg-[#0A0914]' : 'bg-[#0A0914]/82'
                  }`}
                >
                  {ui.saveMenu.returnMode === 'TITLE' && (
                    <img
                      src={titleBgClean}
                      alt=""
                      referrerPolicy="no-referrer"
                      className="pixelated title-ken-burns pointer-events-none absolute inset-0 h-full w-full object-cover opacity-35"
                    />
                  )}
                  <div className="rpg-window relative z-10 w-full max-w-md px-4 py-3.5 text-left shadow-2xl">
                    <div className="flex items-center justify-between border-b border-[#3F3528] pb-2">
                      <div className="flex items-center gap-2">
                        {ui.saveMenu.isLoad ? (
                          <FolderOpen className="h-4 w-4 text-[#6CC8E8]" />
                        ) : (
                          <Save className="h-4 w-4 text-[#F5C45A]" />
                        )}
                        <h2 className="font-pixel-title text-xs text-[#FFF4CC] sm:text-sm">
                          {ui.saveMenu.isLoad ? 'Load Adventure' : 'Save Progress'}
                        </h2>
                      </div>
                      <button
                        type="button"
                        onClick={handleSaveMenuClose}
                        className="rpg-slot p-1 text-[#CFC8B8] hover:text-[#FFF6DC]"
                        aria-label="Close Save Menu"
                      >
                        <X className="h-3.5 w-3.5" />
                      </button>
                    </div>

                    <div className="mt-3 flex flex-col gap-2">
                      {ui.saveSlots.map((slot, idx) => {
                        const selected = ui.saveMenu.cursor === idx;
                        const hrs = Math.floor(slot.playMinutes / 60);
                        const mins = slot.playMinutes % 60;
                        const timeStr = `${String(hrs).padStart(2, '0')}:${String(mins).padStart(2, '0')}`;
                        return (
                          <button
                            key={`save-slot-${idx}`}
                            type="button"
                            onClick={() => handleSaveSlotAction(idx)}
                            className={`flex w-full items-center justify-between px-3 py-2 text-left transition-colors ${
                              selected
                                ? 'rpg-slot-active border-2 border-[#F5D07A] bg-[#2D2442]'
                                : 'rpg-slot hover:border-[#D4A454]'
                            }`}
                          >
                            <div className="min-w-0">
                              <div className="flex items-center gap-2 font-pixel text-xs font-bold text-[#FFF6DC]">
                                <span className="text-[#F5C45A]">Slot {idx + 1}</span>
                                <span className="truncate">
                                  {slot.valid ? slot.zoneName : '--- Empty Slot ---'}
                                </span>
                              </div>
                              {slot.valid && (
                                <div className="mt-1 flex items-center gap-3 font-pixel text-[10px] text-[#9AD8F4] tabular-nums">
                                  <span className="text-[#7BC472]">Lv.{slot.heroLevel}</span>
                                  <span className="text-[#F5C45A]">{slot.guilders}G</span>
                                  <span>Time {timeStr}</span>
                                </div>
                              )}
                            </div>
                            <span className="shrink-0 font-pixel text-[10px] font-bold text-[#F5D07A]">
                              {ui.saveMenu.isLoad ? (slot.valid ? 'Load' : 'Empty') : 'Save'}
                            </span>
                          </button>
                        );
                      })}
                    </div>

                    <div className="mt-2.5 flex items-center justify-between border-t border-[#3F3528] pt-2 font-pixel text-[10px]">
                      {ui.saveMenu.msgFrames > 0 ? (
                        <span
                          className={
                            ui.saveMenu.msgKind === 1 ? 'font-bold text-[#7BC472]' : 'text-[#FFB488]'
                          }
                        >
                          {ui.saveMenu.msgKind === 1
                            ? `Saved to Slot ${ui.saveMenu.cursor + 1}!`
                            : ui.saveMenu.msgKind === 2
                              ? 'That slot is empty!'
                              : 'Save data could not be loaded.'}
                        </span>
                      ) : (
                        <span className="text-[#ABA494]">
                          Up/Down: Slot · Space/Click: {ui.saveMenu.isLoad ? 'Load' : 'Save'}
                        </span>
                      )}
                      <button
                        type="button"
                        onClick={handleSaveMenuClose}
                        className="text-[#8EC8E8] hover:text-[#FFF4CC]"
                      >
                        [Esc] Back
                      </button>
                    </div>
                  </div>
                </div>
              )}

              {/* SCROLLING CREDITS SCREEN */}
              {ui?.mode === 'CREDITS' && (
                <div className="absolute inset-0 z-20 flex flex-col items-center justify-center overflow-hidden bg-[#0A0914] px-5 py-4 text-center">
                  <img
                    src={titleBgClean}
                    alt=""
                    referrerPolicy="no-referrer"
                    className="pixelated title-ken-burns pointer-events-none absolute inset-0 h-full w-full object-cover opacity-35"
                  />
                  <div className="rpg-window relative z-10 flex h-full max-h-[88%] w-full max-w-md flex-col items-center justify-between px-5 py-4">
                    <h2 className="font-pixel-title text-sm text-[#FFF4CC]">
                      Project Hearth Credits
                    </h2>
                    <div className="my-3 flex flex-1 flex-col items-center justify-center gap-2 overflow-hidden font-pixel text-xs text-[#ECE4D2]">
                      <p className="font-bold text-[#F5C45A]">Hearthworks Interactive</p>
                      <p className="text-[11px] text-[#CFC8B8]">
                        Portable Zero-Allocation ANSI C Core
                      </p>
                      <p className="mt-1 font-bold text-[#6CC8E8]">Multi-Platform 16-Bit Hosts</p>
                      <p className="text-[10px] text-[#CFC8B8]">
                        Super Nintendo · Sega Genesis · Native SDL2 · WebAssembly
                      </p>
                      <p className="mt-1 font-bold text-[#A8E88C]">Original 21-Track Soundtrack</p>
                      <p className="text-[10px] text-[#CFC8B8]">
                        &ldquo;Overture of Two Worlds&rdquo; · Emerald Dragon Inspired Cinema
                      </p>
                      <p className="mt-2 font-bold text-[#FFF4CC]">Thank you for playing!</p>
                    </div>
                    <button
                      type="button"
                      onClick={handleSaveMenuClose}
                      className="rpg-slot font-pixel px-4 py-1.5 text-xs text-[#FFF4CC] hover:border-[#F5D07A]"
                    >
                      Return to Title [Esc]
                    </button>
                  </div>
                </div>
              )}

              {/* QUIET UNBOXED STORY WHISPER (Chapter 1 Time-of-Day & Current Beat) */}
              {ui && ui.mode === 'EXPLORE' && !ui.dialogue.active && ui.objectiveLabel && (
                <div className="pointer-events-none absolute top-2.5 left-3 z-10 max-w-[78%] select-none">
                  <p
                    className="font-pixel text-[9px] tracking-[0.06em] text-[#FAF1DC] sm:text-[10px]"
                    style={{ textShadow: '0 1px 3px rgba(8, 10, 18, 0.95), 0 0 8px rgba(8, 10, 18, 0.85)' }}
                  >
                    <span className="text-[#F5C96A]">{ui.timeOfDayLabel}</span>
                    <span className="mx-1.5 text-[#C4B596]">·</span>
                    <span>{ui.objectiveLabel}</span>
                  </p>
                </div>
              )}

              {/* COHESIVE 16-BIT STORYBOOK DIALOGUE OVERLAY */}
              {ui && ui.dialogue.active && (ui.mode === 'EXPLORE' || ui.mode === 'CUTSCENE') && (
                <div
                  className="rpg-window absolute inset-x-3 bottom-2.5 z-20 px-3.5 py-3 sm:inset-x-4 sm:bottom-3.5"
                  onClick={handleCanvasClick}
                >
                  <div className="flex items-start gap-3">
                    <PortraitFrame
                      key={`${ui.dialogue.portrait}_${ui.dialogue.portraitId}`}
                      portrait={ui.dialogue.portrait}
                      portraitId={ui.dialogue.portraitId}
                      speaker={ui.dialogue.speaker}
                    />
                    <div className="min-w-0 flex-1">
                      <div className="flex items-center justify-between gap-2 border-b border-[#3F3528] pb-1">
                        <span className="font-pixel text-xs font-bold tracking-wide text-[#F3C86A]">
                          {ui.dialogue.speaker}
                        </span>
                        <span className="font-pixel text-[10px] text-[#9E9584]">
                          {ui.dialogue.finishedTyping ? '[Space / Click]' : '...'}
                        </span>
                      </div>
                      <p className="mt-1.5 font-pixel text-xs leading-relaxed text-[#F2EBDC] sm:text-[13px]">
                        {ui.dialogue.fullText.slice(0, ui.dialogue.visibleChars)}
                      </p>

                      {ui.dialogue.finishedTyping && ui.dialogue.choices.length > 0 && (
                        <div className="mt-2.5 flex flex-col gap-1.5">
                          {ui.dialogue.choices.map((ch, idx) => (
                            <button
                              key={`${ch.actionId}_${idx}`}
                              type="button"
                              onClick={(e) => {
                                e.stopPropagation();
                                handleSelectChoice(idx);
                              }}
                              className={`font-pixel flex items-center gap-1.5 px-2.5 py-1.5 text-left text-[11px] transition-colors ${
                                ui.dialogue.selectedChoice === idx
                                  ? 'rpg-slot-active text-[#FFF4CF]'
                                  : 'rpg-slot text-[#CEC6B5] hover:border-[#B89152]'
                              }`}
                            >
                              <ChevronRight className="h-3 w-3 shrink-0 text-[#F3C86A]" />
                              <span>{ch.label}</span>
                            </button>
                          ))}
                        </div>
                      )}
                    </div>
                  </div>
                </div>
              )}

              {/* SHOP OVERLAY (BUY SUPPLIES / SELL FISH) */}
              {ui && ui.mode === 'SHOP' && ui.shop.active && (
                <div className="absolute inset-0 z-25 flex items-center justify-center bg-[#0A0C14]/72 p-3">
                  <div className="rpg-window flex max-h-full w-full max-w-md flex-col p-3.5">
                    <div className="flex items-center justify-between gap-2 border-b border-[#3F3528] pb-2">
                      <div className="flex items-center gap-2">
                        <ShoppingBag className="h-4 w-4 text-[#F3C86A]" />
                        <span className="font-pixel text-xs font-bold text-[#FFF3C8]">
                          {ui.shop.title}
                        </span>
                      </div>
                      <div className="flex items-center gap-3">
                        <span className="flex items-center gap-1 font-pixel text-xs font-bold text-[#F5C45A] tabular-nums">
                          <Coins className="h-3.5 w-3.5" />
                          {ui.guilders}G
                        </span>
                        <button
                          type="button"
                          onClick={handleShopClose}
                          className="rpg-slot p-1 text-[#CFC8B8] hover:text-[#FFF6DC]"
                          aria-label="Close Shop"
                        >
                          <X className="h-3.5 w-3.5" />
                        </button>
                      </div>
                    </div>

                    <div className="mt-2.5 flex gap-2">
                      <button
                        type="button"
                        onClick={() => handleShopTab(0)}
                        className={`font-pixel flex-1 py-1 text-[10px] ${
                          ui.shop.tab === 0 ? 'rpg-slot-active text-[#FFF4CF]' : 'rpg-slot text-[#B8B0A0]'
                        }`}
                      >
                        Buy Supplies
                      </button>
                      <button
                        type="button"
                        onClick={() => handleShopTab(1)}
                        className={`font-pixel flex-1 py-1 text-[11px] ${
                          ui.shop.tab === 1 ? 'rpg-slot-active text-[#FFF4CF]' : 'rpg-slot text-[#B8B0A0]'
                        }`}
                      >
                        Sell Fish ({ui.fishBag.reduce((a, b) => a + b, 0)})
                      </button>
                    </div>

                    <div className="mt-2.5 flex flex-col gap-1.5 overflow-y-auto">
                      {ui.shop.tab === 0
                        ? ui.shopCatalog.map((item, idx) => {
                            const owned =
                              idx === 0
                                ? ui.potions
                                : idx === 1
                                  ? ui.starDrops
                                  : idx === 2
                                    ? ui.snacks
                                    : idx === 3
                                      ? ui.lureTier
                                      : idx === 4
                                        ? ui.hasSewerKey
                                          ? 1
                                          : 0
                                        : ui.babanas;
                            const active = ui.shop.cursor === idx;
                            return (
                              <button
                                key={item.name}
                                type="button"
                                onClick={() => handleShopSelect(idx)}
                                className={`font-pixel flex items-center justify-between gap-2 px-2.5 py-1.5 text-left text-[11px] ${
                                  active ? 'rpg-slot-active text-[#FFF4CF]' : 'rpg-slot text-[#D6CEBC]'
                                }`}
                              >
                                <div className="min-w-0">
                                  <div className="truncate font-bold">{item.name}</div>
                                  <div className="truncate text-[9px] text-[#A8A08E]">{item.desc}</div>
                                </div>
                                <div className="shrink-0 text-right tabular-nums">
                                  <div className="text-[#F5C45A]">{item.price}G</div>
                                  <div className="text-[10px] text-[#8EC8E8]">Own: {owned}</div>
                                </div>
                              </button>
                            );
                          })
                        : ui.fishCatalog.map((fish, idx) => {
                            const qty = ui.fishBag[idx] ?? 0;
                            const active = ui.shop.cursor === idx;
                            return (
                              <button
                                key={fish.name}
                                type="button"
                                onClick={() => handleShopSelect(idx)}
                                className={`font-pixel flex items-center justify-between gap-2 px-2.5 py-1.5 text-left text-[11px] ${
                                  active ? 'rpg-slot-active text-[#FFF4CF]' : 'rpg-slot text-[#D6CEBC]'
                                }`}
                              >
                                <span className="truncate font-bold">{fish.name}</span>
                                <span className="shrink-0 tabular-nums text-[#F5C45A]">
                                  x{qty} · +{fish.sellPrice}G
                                </span>
                              </button>
                            );
                          })}
                    </div>

                    <div className="mt-2.5 flex items-center justify-between border-t border-[#3F3528] pt-2 font-pixel text-[10px]">
                      <span className="truncate text-[#8EC8E8]">
                        {ui.shop.msgTimer > 0 && ui.shop.msg
                          ? ui.shop.msg
                          : 'Arrows: Move · Space/Click: Trade · Esc: Exit'}
                      </span>
                    </div>
                  </div>
                </div>
              )}

              {/* TIMED-REEL FISHING OVERLAY */}
              {ui && ui.mode === 'FISHING' && ui.fishing.active && (
                <div className="rpg-window absolute inset-x-3 bottom-2.5 z-20 px-3.5 py-2.5 sm:inset-x-4 sm:bottom-3.5">
                  <div className="flex items-center justify-between gap-2 border-b border-[#3F3528] pb-1">
                    <span className="flex items-center gap-1.5 font-pixel text-xs font-bold text-[#6CC8E8]">
                      <Fish className="h-3.5 w-3.5" />
                      Fishing · {ui.zoneLabel}
                    </span>
                    <span className="font-pixel text-[10px] text-[#CFC8B8]">
                      [Space/Hold]: Reel · [Esc]: Cancel
                    </span>
                  </div>

                  {ui.fishing.phase <= 1 && (
                    <p className="mt-2 text-center font-pixel text-xs text-[#E8DFC8]">
                      Watch the bobber... wait for a splash!
                    </p>
                  )}

                  {ui.fishing.phase === 2 && (
                    <p className="mt-2 animate-pulse text-center font-pixel text-xs font-bold text-[#FFF1A8]">
                      Bite! Press [Space] or click now to hook!
                    </p>
                  )}

                  {ui.fishing.phase === 3 && (() => {
                    const barLeft = Math.max(0, Math.min(100, ui.fishing.barPos - ui.fishing.barHalfW));
                    const barRight = Math.max(0, Math.min(100, ui.fishing.barPos + ui.fishing.barHalfW));
                    const inZone = Math.abs(ui.fishing.fishPos - ui.fishing.barPos) <= ui.fishing.barHalfW;
                    const fishPct = Math.max(4, Math.min(96, ui.fishing.fishPos));
                    const progPct = Math.max(0, Math.min(100, ui.fishing.progress));
                    const tensPct = Math.max(0, Math.min(100, ui.fishing.tension));
                    return (
                      <div className="mt-2 space-y-2">
                        {/* Brass-Capped Shimmering Water Trough, Glowing Emerald Zone & Swimming Pixel Fish */}
                        <div className="relative flex h-7 w-full items-center">
                          <div className="h-6 w-2 shrink-0 rounded-l border-2 border-[#8E5A28] bg-[#E6B648]" />
                          <div className="relative h-6 flex-1 overflow-visible border-y-2 border-[#8E5A28] bg-gradient-to-b from-[#164A78] via-[#226CA4] to-[#143E68]">
                            {/* Catch zone */}
                            <div
                              className={`absolute -top-0.5 -bottom-0.5 border-x-2 border-y transition-colors ${
                                inZone
                                  ? 'border-[#FFF2B0] bg-[#46D478]/80 shadow-[0_0_8px_rgba(116,244,160,0.65)]'
                                  : 'border-[#E6B848] bg-[#2EA85C]/70'
                              }`}
                              style={{
                                left: `${barLeft}%`,
                                width: `${Math.max(8, barRight - barLeft)}%`,
                              }}
                            />
                            {/* Animated 16x16 Swimming Pixel Fish */}
                            <div
                              className="pointer-events-none absolute top-1/2 -translate-x-1/2 -translate-y-1/2 drop-shadow-[0_1px_2px_rgba(0,0,0,0.85)]"
                              style={{ left: `${fishPct}%` }}
                            >
                              <PixelFishSprite
                                facingLeft={fishFacingLeftRef.current}
                                species={ui.fishing.species}
                                className="h-7 w-7"
                              />
                            </div>
                          </div>
                          <div className="h-6 w-2 shrink-0 rounded-r border-2 border-[#8E5A28] bg-[#E6B648]" />
                        </div>
                        <div className="grid grid-cols-2 gap-3 font-pixel text-[11px]">
                          <div>
                            <div className="flex justify-between text-[#8AE098]">
                              <span>Catch Progress</span>
                              <span>{progPct}%</span>
                            </div>
                            <div className="mt-0.5 h-2 w-full border border-[#4A687C] bg-[#141E28]">
                              <div
                                className="h-full bg-[#52CC74]"
                                style={{ width: `${progPct}%` }}
                              />
                            </div>
                          </div>
                          <div>
                            <div className="flex justify-between text-[#F08870]">
                              <span>Line Tension</span>
                              <span>{tensPct}%</span>
                            </div>
                            <div className="mt-0.5 h-2 w-full border border-[#6A5848] bg-[#281620]">
                              <div
                                className={`h-full ${tensPct > 70 ? 'bg-[#EE4848]' : 'bg-[#F0A838]'}`}
                                style={{ width: `${tensPct}%` }}
                              />
                            </div>
                          </div>
                        </div>
                      </div>
                    );
                  })()}

                  {ui.fishing.phase === 4 && (
                    <div className="mt-2 flex items-center justify-between gap-2 font-pixel text-xs">
                      <span className="flex items-center gap-2 font-bold text-[#FFF1A8]">
                        <span className="inline-flex h-8 w-8 items-center justify-center rounded-full border border-[#E6B848] bg-[#162236]">
                          <PixelFishSprite
                            species={ui.fishing.species}
                            caughtTrophy
                            className="h-6 w-6"
                          />
                        </span>
                        Caught {ui.fishCatalog[ui.fishing.species]?.name ?? 'Fish'} ({ui.fishing.weightOz} oz · +{ui.fishCatalog[ui.fishing.species]?.sellPrice ?? 15}G)
                      </span>
                      <span className="text-[11px] text-[#8EC8E8]">[Space] Continue</span>
                    </div>
                  )}

                  {ui.fishing.phase === 5 && (
                    <div className="mt-2 flex items-center justify-between gap-2 font-pixel text-xs">
                      <span className="text-[#E07070]">The line snapped! It got away!</span>
                      <span className="text-[11px] text-[#8EC8E8]">[Space] Try Again</span>
                    </div>
                  )}
                </div>
              )}

              {/* BATTLE VICTORY / DEFEAT SUMMARY MODAL */}
              {ui && (ui.mode === 'BATTLE_VICTORY' || ui.mode === 'BATTLE_DEFEAT') && (
                <div className="absolute inset-0 z-30 flex items-center justify-center bg-[#0C0E16]/78 p-4">
                  <div className="rpg-window w-full max-w-sm p-5 text-center">
                    <h2 className="font-pixel-title text-base text-[#FFF5D4]">
                      {ui.mode === 'BATTLE_VICTORY' ? 'Victory!' : 'Recovered'}
                    </h2>

                    {ui.mode === 'BATTLE_VICTORY' ? (
                      <>
                        {ui.battleStats.leveledUp && (
                          <div className="mt-2 border border-[#F5D07A] bg-[#3A2B12] px-2.5 py-1 font-pixel text-xs font-bold text-[#FFF1A8]">
                            LEVEL UP! Hero reached Lv.{ui.battleStats.newLevel}!
                          </div>
                        )}
                        {ui.battleStats.tamedName && (
                          <div className="mt-2 border border-[#FF6B9D] bg-[#341628] px-2.5 py-1 font-pixel text-xs font-bold text-[#FFB8D2]">
                            Tamed {ui.battleStats.tamedName}! Joined your party!
                          </div>
                        )}
                        <div className="rpg-slot mt-3 grid grid-cols-2 gap-2 p-2.5 font-pixel text-xs tabular-nums">
                          <div>
                            <div className="text-[10px] text-[#9E9584]">EXP Earned</div>
                            <div className="mt-0.5 text-sm font-bold text-[#7BC472]">
                              +{ui.battleStats.expEarned} EXP
                            </div>
                          </div>
                          <div>
                            <div className="text-[10px] text-[#9E9584]">Guilders</div>
                            <div className="mt-0.5 text-sm font-bold text-[#F5C45A]">
                              +{ui.battleStats.guildersEarned}G
                            </div>
                          </div>
                        </div>
                        <p className="mt-1.5 font-pixel text-[10px] text-[#A89E8A] tabular-nums">
                          Lv.{ui.heroLevel} · {ui.heroExp}/{ui.expToNext} EXP · Party {ui.party.length}/6
                        </p>
                        <div className="rpg-slot mt-2.5 grid grid-cols-3 gap-2 p-2 font-pixel text-[11px] tabular-nums">
                          <div>
                            <div className="text-[#9E9584]">Timed Hits</div>
                            <div className="mt-0.5 text-sm font-bold text-[#F5C45A]">
                              {ui.battleStats.combos}
                            </div>
                          </div>
                          <div>
                            <div className="text-[#9E9584]">Parries</div>
                            <div className="mt-0.5 text-sm font-bold text-[#6CC8E8]">
                              {ui.battleStats.parries}
                            </div>
                          </div>
                          <div>
                            <div className="text-[#9E9584]">Locks</div>
                            <div className="mt-0.5 text-sm font-bold text-[#7BC472]">
                              {ui.battleStats.locksBroken}
                            </div>
                          </div>
                        </div>
                      </>
                    ) : (
                      <p className="mt-2 font-pixel text-xs text-[#B8B0A0]">
                        Restored at the Waystone.
                      </p>
                    )}

                    <div className="mt-4 flex items-center justify-center gap-2.5">
                      <button
                        type="button"
                        onClick={() => {
                          engineRef.current?.uiFinishBattleSummary(false);
                          syncAfterUiAction();
                        }}
                        className="font-pixel border-2 border-[#F5D07A] bg-[#C98E32] px-3.5 py-1.5 text-xs font-bold text-[#14121A] whitespace-nowrap hover:bg-[#E2A84A]"
                      >
                        Continue
                      </button>
                      <button
                        type="button"
                        onClick={() => {
                          engineRef.current?.uiFinishBattleSummary(true);
                          syncAfterUiAction();
                        }}
                        className="rpg-slot font-pixel flex items-center gap-1.5 px-3 py-1.5 text-xs text-[#ECE4D2] whitespace-nowrap hover:border-[#D4A454]"
                      >
                        <RotateCcw className="h-3 w-3" />
                        Rematch
                      </button>
                    </div>
                  </div>
                </div>
              )}
              {/* 8-TAB IN-GAME PAUSE MENU (Esc / I / C / SNES X / Genesis C) */}
              {ui?.mode === 'PAUSE_MENU' && (
                <PauseMenuModal
                  ui={ui}
                  onSelectTab={(tab) => {
                    engineRef.current?.uiMenuTab(tab);
                    syncAfterUiAction();
                  }}
                  onAction={(row) => {
                    engineRef.current?.uiMenuAction(row);
                    syncAfterUiAction();
                  }}
                  onClose={() => {
                    engineRef.current?.uiMenuClose();
                    syncAfterUiAction();
                  }}
                />
              )}
              {/* TOGGLEABLE TOROIDAL WORLD ATLAS MINIMAP */}
              {ui && (
                <WorldAtlasModal
                  open={ui.atlasOpen}
                  atlasCells={ui.atlasCells}
                  landmarks={ui.landmarks}
                  regionNames={ui.regionNames}
                  zoneId={ui.zoneId}
                  zoneName={ui.zoneLabel}
                  worldRegionId={ui.worldRegionId}
                  worldRegionName={ui.worldRegionName}
                  activeVehicle={ui.activeVehicle}
                  heroTx={ui.heroTx}
                  heroTy={ui.heroTy}
                  globeW={ui.globeW}
                  globeH={ui.globeH}
                  designerAllowed={designerAllowed}
                  designerSandbox={ui.designerSandbox}
                  canSaveHere={ui.canSaveHere}
                  onClose={handleToggleAtlas}
                  onCycleVehicle={handleDesignerCycleVehicle}
                  onWarpRegion={handleDesignerWarpRegion}
                  onOpenSaveMenu={handleOpenSaveMenu}
                />
              )}
            </div>
          </div>

          {/* BOTTOM CONTEXT BAR: Seamless swap between Battle HUD and Clean Exploration Strip */}
          {ui?.mode === 'BATTLE' ? (
            <BattleHudOverlay
              party={ui.party}
              activeSlot={ui.activeSlot}
              heroLevel={ui.heroLevel}
              potions={ui.potions}
              spiritGauge={ui.spiritGauge}
              phase={ui.battlePhase}
              selectedCommand={ui.battleSelectedCommand}
              timedRingActive={ui.timedRingActive}
              timedRingKind={ui.timedRingKind}
              enemies={ui.battleEnemies}
              selectedEnemy={ui.battleSelectedEnemy}
              onCommand={handleBattleCommand}
              onSwapFamiliar={handleSwapFamiliar}
              onSelectEnemy={handleSelectEnemy}
              onTimedTap={handleCanvasClick}
            />
          ) : (
            <footer className="flex w-full shrink-0 flex-wrap items-center justify-between gap-4 border-t border-[#232838] bg-[#141721] px-6 py-2.5 text-xs text-[#AEB6C8]">
              <div className="flex flex-wrap items-center gap-3 min-w-0">
                <span className="flex items-center gap-1.5 font-medium text-[#F6F1E6] whitespace-nowrap">
                  <Compass className="h-3.5 w-3.5 text-[#F5B841]" />
                  {ui?.isWorldMap ? ui.worldRegionName : (ui?.zoneLabel ?? 'Alderbrook')}
                </span>
                {ui?.isWorldMap && (
                  <>
                    <span aria-hidden="true" className="text-[#4B546B]">
                      ·
                    </span>
                    <span className="flex items-center gap-1 text-[#6CC8E8] whitespace-nowrap">
                      <Ship className="h-3.5 w-3.5" />
                      {vesselLabel}
                    </span>
                    {designerAllowed && ui.designerSandbox && (
                      <button
                        type="button"
                        onClick={handleDesignerCycleVehicle}
                        className="rounded border border-[#31384D] bg-[#1C2130] px-2 py-0.5 text-[10px] font-semibold text-[#F5C45A] whitespace-nowrap hover:border-[#F5C45A]"
                      >
                        Cycle Vessel
                      </button>
                    )}
                    <button
                      type="button"
                      onClick={handleToggleAtlas}
                      className="rounded border border-[#31384D] bg-[#1C2130] px-2 py-0.5 text-[10px] font-semibold text-[#ECE7DC] whitespace-nowrap hover:border-[#6CC8E8]"
                    >
                      Atlas (M)
                    </button>
                  </>
                )}
                {ui && ui.mode === 'EXPLORE' && (
                  <button
                    type="button"
                    onClick={() => {
                      engineRef.current?.togglePauseMenu();
                      syncAfterUiAction();
                    }}
                    className="rounded border border-[#31384D] bg-[#1C2130] px-2 py-0.5 text-[10px] font-semibold text-[#F5C45A] whitespace-nowrap hover:border-[#F5C45A]"
                  >
                    Menu (I)
                  </button>
                )}
                {ui && (
                  <>
                    <span aria-hidden="true" className="text-[#4B546B]">
                      ·
                    </span>
                    <span className="text-[#E6C57A] whitespace-nowrap">{ui.timeOfDayLabel}</span>
                  </>
                )}
                <span aria-hidden="true" className="text-[#4B546B]">
                  ·
                </span>
                <span className="truncate text-[#C7CFDF]">
                  {ui?.objectiveLabel ?? 'Loading C99 WebAssembly engine...'}
                </span>
              </div>

              {ui && activeMember && (
                <div className="flex flex-wrap items-center gap-4 font-mono text-[11px] tabular-nums">
                  <span className="font-semibold text-[#7BC472] whitespace-nowrap">
                    Lv.{ui.heroLevel}
                  </span>
                  <span aria-hidden="true" className="text-[#4B546B]">
                    /
                  </span>
                  <span className="flex items-center gap-1 font-semibold text-[#F5C45A] whitespace-nowrap">
                    <Coins className="h-3.5 w-3.5" />
                    {ui.guilders}G
                  </span>
                  {ui.hasHeartVessel && (
                    <>
                      <span aria-hidden="true" className="text-[#4B546B]">
                        /
                      </span>
                      <span className="flex items-center gap-1.5 whitespace-nowrap">
                        <Heart
                          className={`h-3.5 w-3.5 ${
                            ui.locket.hasCourage
                              ? 'text-[#F5B841] fill-[#F5B841]'
                              : ui.locket.guardMended
                                ? 'text-[#74B461] fill-[#74B461]'
                                : 'text-[#6A738A]'
                          }`}
                        />
                        {ui.locket.hasCourage
                          ? 'Hearthglass: Courage'
                          : ui.locket.guardMended
                            ? 'Bram Mended'
                            : 'Hearthglass: Empty'}
                      </span>
                    </>
                  )}
                  <span aria-hidden="true" className="text-[#4B546B]">
                    /
                  </span>
                  <span className="text-[#E6E0D4] whitespace-nowrap">
                    Lead: {activeMember.name} ({activeMember.hp}/{activeMember.maxHp} HP)
                  </span>
                  <span aria-hidden="true" className="text-[#4B546B]">
                    /
                  </span>
                  <span className="text-[#8E98B0] whitespace-nowrap">
                    {isSnes ? '256x224 SNES' : '320x224 Genesis'} · Tab: Workbench
                  </span>
                </div>
              )}
            </footer>
          )}
        </main>

        {/* Optional Collapsible Engine Workbench (Feel Tuner, PNG Swapper, C99 Exporter) */}
        {ui && atlasRef.current && engineRef.current && (
          <EngineWorkbench
            open={workbenchOpen}
            onClose={() => setWorkbenchOpen(false)}
            tuning={ui.tuning}
            onUpdateTuning={handleUpdateTuning}
            crtEnabled={crtEnabled}
            onToggleCrt={() => setCrtEnabled((v) => !v)}
            oamCount={ui.oamCount}
            oamLimit={ui.oamLimit}
            playerTileX={ui.playerTileX}
            playerTileY={ui.playerTileY}
            activeEnemyCount={ui.activeEnemyCount}
            onRespawnEnemies={() => {
              engineRef.current?.respawnFieldEnemies();
              syncAfterUiAction();
            }}
            onHealParty={() => {
              unlockAudio();
              engineRef.current?.healPartyFull();
              syncAfterUiAction();
            }}
            onJumpBattle={(preset) => handleJumpBattle(preset)}
            atlas={atlasRef.current}
            mapData={engineRef.current.map}
            palettes={engineRef.current.palettes}
            cutsceneOps={cutsceneOpsRef.current}
          />
        )}
      </div>

      <ControlsModal open={controlsOpen} onClose={() => setControlsOpen(false)} />
    </div>
  );
}
