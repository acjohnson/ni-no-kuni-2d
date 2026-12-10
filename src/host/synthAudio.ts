/**
 * Project Hearth — Remastered Orchestral & Acoustic Web Audio Engine
 *
 * Studio Ghibli / 16-bit JRPG symphonic remaster preserving 100% of the
 * original melodies, harmonies, and tempos while replacing 8-bit oscillators
 * with custom multi-harmonic PeriodicWave acoustic instruments, physical
 * breath/pluck/hammer transients, true stereo Concert Hall convolution reverb,
 * stereo orchestral soundstage panning, tuned timpani, and lookahead scheduling.
 *
 * Consumes pure BgmTrackId & SfxId commands emitted by the shared C99 core.
 */

import { BgmTrackId, GameMode, SfxId } from '../core/types';

export type { BgmTrackId };

const REST = 0;
const HOLD = 255;

const N = {
  C2: 36, Cs2: 37, D2: 38, Eb2: 39, E2: 40, F2: 41, Fs2: 42, G2: 43, Gs2: 44, A2: 45, Bb2: 46, B2: 47,
  C3: 48, Cs3: 49, D3: 50, Eb3: 51, E3: 52, F3: 53, Fs3: 54, G3: 55, Gs3: 56, A3: 57, Bb3: 58, B3: 59,
  C4: 60, Cs4: 61, D4: 62, Eb4: 63, E4: 64, F4: 65, Fs4: 66, G4: 67, Gs4: 68, A4: 69, Bb4: 70, B4: 71,
  C5: 72, Cs5: 73, D5: 74, Eb5: 75, E5: 76, F5: 77, Fs5: 78, G5: 79, Gs5: 80, A5: 81, Bb5: 82, B5: 83,
  C6: 84, D6: 86, E6: 88, F6: 89,
} as const;

type LeadInstrument =
  | 'FLUTE'
  | 'OBOE'
  | 'CELESTA_FLUTE'
  | 'EERIE_BOX'
  | 'LULLABY_CELESTA'
  | 'CLARINET_CELESTA'
  | 'HORN_STRINGS'
  | 'HEROIC_VIOLIN_BRASS'
  | 'BOSS_BRASS'
  | 'VICTORY_BRASS'
  | 'MARIMBA_FLUTE'
  | 'PAN_FLUTE_MARIMBA'
  | 'FROST_CELESTA'
  | 'GLASS_PIANO'
  | 'ROCK_GUITAR';

type ArpInstrument = 'PIANO_HARP' | 'HARP' | 'GUITAR' | 'STACCATO_PIANO' | 'EP_HARP';
type BassInstrument = 'CELLO_BASS' | 'PIZZ_BASS' | 'BOWED_CONTRABASS' | 'ORCH_LOW_BRASS';
type DrumKit = 'ORCH_SOFT' | 'ORCH_EPIC' | 'WOOD_FOLK' | 'WORLD_HAND' | 'SLEIGH_SOFT' | 'CAVERN' | 'VORTEX_WIND' | 'NONE';

interface TrackOrchestration {
  leadInst: LeadInstrument;
  arpInst: ArpInstrument;
  bassInst: BassInstrument;
  drumKit: DrumKit;
  meterSteps: number;      /* 6 for 6/8 waltzes, 8 for 4/4 suites */
  reverbWet: number;       /* 0.24..0.55 concert hall send */
  autoPad: boolean;        /* Sustain velvety string bed when track has no explicit counter */
  padDark?: boolean;       /* Darker cello/viola voicing for minor/eerie/boss scenes */
}

interface BgmTrackData {
  stepMs: number;
  orch: TrackOrchestration;
  lead: readonly number[];
  counter?: readonly number[];
  arp: readonly number[];
  bass: readonly number[];
  drum: readonly number[];
}

const BGM_TRACKS: Record<BgmTrackId, BgmTrackData> = {
  /* ==========================================================================
   * "STEAM & PINE" — Alderbrook Mountain Rail Town Overture & Title Suite
   * 6/8 nostalgic Hisaishi-style waltz in F major (A -> A' -> Dm Bridge -> Soaring Coda)
   * ========================================================================== */
  ALDERBROOK: {
    stepMs: 255,
    orch: {
      leadInst: 'FLUTE',
      arpInst: 'PIANO_HARP',
      bassInst: 'CELLO_BASS',
      drumKit: 'ORCH_SOFT',
      meterSteps: 6,
      reverbWet: 0.38,
      autoPad: false,
    },
    lead: [
      /* A Section: Warm sunset over the rail trestle (F -> Am -> Bb -> C) */
      N.C5, HOLD, N.A4, N.F4, HOLD, N.G4,
      N.A4, HOLD, N.C5, N.E5, HOLD, N.D5,
      N.D5, HOLD, N.C5, N.Bb4, HOLD, N.A4,
      N.G4, HOLD, HOLD, HOLD, N.A4, N.Bb4,

      /* A' Section: Remembering Grandma's hearth (F -> Dm -> Gm7 -> C7) */
      N.C5, HOLD, N.A4, N.F4, HOLD, N.C5,
      N.D5, HOLD, N.F5, N.E5, HOLD, N.D5,
      N.C5, HOLD, N.A4, N.G4, HOLD, N.A4,
      N.F4, HOLD, HOLD, HOLD, REST, N.A4,

      /* B Section (Wistful Bridge): Mist on the pines, parents' memory (Dm -> Bb -> Gm -> A7) */
      N.D5, HOLD, N.E5, N.F5, HOLD, N.E5,
      N.D5, HOLD, N.C5, N.Bb4, HOLD, N.A4,
      N.G4, HOLD, N.A4, N.Bb4, HOLD, N.D5,
      N.Cs5, HOLD, HOLD, N.A4, N.C5, N.E5,

      /* Coda: Dawn train whistle & hope (Bb -> F/A -> Gm7 -> C9 -> F) */
      N.F5, HOLD, N.E5, N.D5, HOLD, N.C5,
      N.C5, HOLD, N.A4, N.F4, HOLD, N.A4,
      N.Bb4, N.C5, N.D5, N.C5, HOLD, N.G4,
      N.A4, HOLD, N.F4, N.F4, HOLD, REST,
    ],
    counter: [
      REST, REST, REST, N.A3, HOLD, N.Bb3,
      N.C4, HOLD, N.E4, N.G4, HOLD, N.F4,
      N.F4, HOLD, N.E4, N.D4, HOLD, N.C4,
      N.E4, HOLD, N.D4, N.C4, HOLD, REST,

      REST, REST, REST, N.A3, HOLD, N.F4,
      N.F4, HOLD, N.A4, N.G4, HOLD, N.F4,
      N.E4, HOLD, N.C4, N.Bb3, HOLD, N.C4,
      N.A3, HOLD, HOLD, REST, REST, REST,

      N.F4, HOLD, N.G4, N.A4, HOLD, N.G4,
      N.F4, HOLD, N.E4, N.D4, HOLD, N.F4,
      N.D4, HOLD, N.E4, N.F4, HOLD, N.G4,
      N.E4, HOLD, HOLD, N.E4, HOLD, N.G4,

      N.A4, HOLD, N.G4, N.F4, HOLD, N.E4,
      N.F4, HOLD, N.C4, N.A3, HOLD, N.C4,
      N.D4, HOLD, N.F4, N.E4, HOLD, N.Bb3,
      N.C4, HOLD, N.A3, N.A3, HOLD, REST,
    ],
    arp: [
      N.F3, N.A3, N.C4, N.F4, N.C4, N.A3,
      N.A3, N.C4, N.E4, N.A4, N.E4, N.C4,
      N.Bb3, N.D4, N.F4, N.Bb4, N.F4, N.D4,
      N.C4, N.E4, N.G4, N.Bb4, N.G4, N.E4,

      N.F3, N.A3, N.C4, N.F4, N.C4, N.A3,
      N.D3, N.A3, N.D4, N.F4, N.D4, N.A3,
      N.G3, N.Bb3, N.D4, N.C4, N.E4, N.G4,
      N.F3, N.A3, N.C4, N.F4, N.C4, N.A3,

      N.D3, N.F3, N.A3, N.D4, N.A3, N.F3,
      N.Bb2, N.F3, N.Bb3, N.D4, N.Bb3, N.F3,
      N.G3, N.Bb3, N.D4, N.G4, N.D4, N.Bb3,
      N.A3, N.Cs4, N.E4, N.A4, N.E4, N.Cs4,

      N.Bb3, N.D4, N.F4, N.Bb4, N.F4, N.D4,
      N.A3, N.C4, N.F4, N.A4, N.F4, N.C4,
      N.G3, N.Bb3, N.D4, N.C4, N.E4, N.Bb4,
      N.F3, N.A3, N.C4, N.F4, N.A4, N.C5,
    ],
    bass: [
      N.F2, HOLD, HOLD, N.C3, HOLD, REST,
      N.A2, HOLD, HOLD, N.E3, HOLD, REST,
      N.Bb2, HOLD, HOLD, N.F3, HOLD, REST,
      N.C3, HOLD, HOLD, N.G2, HOLD, REST,

      N.F2, HOLD, HOLD, N.C3, HOLD, REST,
      N.D2, HOLD, HOLD, N.A2, HOLD, REST,
      N.G2, HOLD, N.D3, N.C3, HOLD, N.G2,
      N.F2, HOLD, HOLD, N.C3, HOLD, REST,

      N.D2, HOLD, HOLD, N.A2, HOLD, REST,
      N.Bb2, HOLD, HOLD, N.F2, HOLD, REST,
      N.G2, HOLD, HOLD, N.D3, HOLD, REST,
      N.A2, HOLD, HOLD, N.E3, HOLD, REST,

      N.Bb2, HOLD, HOLD, N.F3, HOLD, REST,
      N.A2, HOLD, HOLD, N.C3, HOLD, REST,
      N.G2, HOLD, N.D3, N.C3, HOLD, N.G2,
      N.F2, HOLD, HOLD, N.F2, HOLD, REST,
    ],
    drum: [
      3, 0, 0, 1, 0, 0,  3, 0, 0, 1, 0, 0,
      3, 0, 0, 1, 0, 0,  3, 0, 1, 0, 1, 0,
      3, 0, 0, 1, 0, 0,  3, 0, 0, 1, 0, 0,
      3, 0, 0, 3, 0, 1,  3, 0, 0, 0, 0, 0,
      3, 0, 0, 1, 0, 0,  3, 0, 0, 1, 0, 0,
      3, 0, 0, 1, 0, 0,  3, 0, 1, 2, 0, 1,
      3, 0, 0, 1, 0, 0,  3, 0, 0, 1, 0, 0,
      3, 0, 0, 3, 0, 1,  3, 0, 0, 0, 0, 0,
    ],
  },

  /* ==========================================================================
   * "BEYOND THE HOLLOW OAK" — Heroic 90s Anime JRPG Opening Anthem (D Major)
   * Breathing mid-upbeat Emerald Dragon / Lunar adventure groove (172ms/step):
   * soaring violin-brass lead, sparkling harp arpeggios, bouncy bass & rock drums
   * ========================================================================== */
  CINEMA_WONDER: {
    stepMs: 172,
    orch: {
      leadInst: 'HEROIC_VIOLIN_BRASS',
      arpInst: 'HARP',
      bassInst: 'ORCH_LOW_BRASS',
      drumKit: 'ORCH_EPIC',
      meterSteps: 8,
      reverbWet: 0.34,
      autoPad: true,
    },
    lead: [
      N.D5, HOLD, N.Fs5, N.A5, N.B5, HOLD, N.A5, N.Fs5,
      N.E5, HOLD, N.D5, N.B4, N.A4, HOLD, N.B4, N.D5,
      N.G5, HOLD, N.Fs5, N.E5, N.Fs5, HOLD, N.A5, HOLD,
      N.G5, N.Fs5, N.E5, N.D5, N.E5, HOLD, N.Fs5, N.G5,

      N.A5, HOLD, HOLD, N.Fs5, N.B5, HOLD, N.A5, N.G5,
      N.A5, HOLD, N.Fs5, N.E5, N.D5, HOLD, N.B4, N.D5,
      N.G5, HOLD, N.A5, N.B5, N.A5, HOLD, N.G5, N.Fs5,
      N.E5, HOLD, N.Fs5, N.E5, N.D5, HOLD, HOLD, REST,
    ],
    counter: [
      N.Fs4, HOLD, N.A4, N.D5, N.E5, HOLD, N.Cs5, N.A4,
      N.B4, HOLD, N.Fs4, N.D4, N.Cs4, HOLD, N.Fs4, N.A4,
      N.B4, HOLD, N.D5, N.B4, N.A4, HOLD, N.D5, HOLD,
      N.E5, HOLD, N.B4, N.G4, N.Cs5, HOLD, N.D5, N.E5,

      N.Fs5, HOLD, HOLD, N.D5, N.G5, HOLD, N.D5, N.B4,
      N.E5, HOLD, N.Cs5, N.A4, N.Fs4, HOLD, N.D4, N.Fs4,
      N.B4, HOLD, N.D5, N.G5, N.E5, HOLD, N.Cs5, N.A4,
      N.Cs5, HOLD, N.A4, N.G4, N.Fs4, HOLD, HOLD, REST,
    ],
    arp: [
      N.D4, N.Fs4, N.A4, N.D5, N.A3, N.Cs4, N.E4, N.A4,
      N.B3, N.D4, N.Fs4, N.B4, N.Fs3, N.A3, N.Cs4, N.Fs4,
      N.G3, N.B3, N.D4, N.G4, N.D4, N.Fs4, N.A4, N.D5,
      N.E3, N.G3, N.B3, N.E4, N.A3, N.Cs4, N.E4, N.G4,

      N.D4, N.Fs4, N.A4, N.D5, N.G3, N.B3, N.D4, N.G4,
      N.A3, N.Cs4, N.E4, N.A4, N.B3, N.D4, N.Fs4, N.B4,
      N.G3, N.B3, N.D4, N.G4, N.A3, N.Cs4, N.E4, N.A4,
      N.A3, N.Cs4, N.E4, N.G4, N.D4, N.Fs4, N.A4, N.D5,
    ],
    bass: [
      N.D2, HOLD, N.D3, N.A2, N.Cs2, HOLD, N.A2, N.Cs3,
      N.B2, HOLD, N.Fs2, N.B2, N.Fs2, HOLD, N.Cs3, N.Fs2,
      N.G2, HOLD, N.G3, N.D2, N.Fs2, HOLD, N.D3, N.Fs2,
      N.E2, HOLD, N.B2, N.G2, N.A2, HOLD, N.E2, N.A2,

      N.D2, HOLD, N.D3, N.A2, N.G2, HOLD, N.G3, N.D2,
      N.A2, HOLD, N.E2, N.A2, N.B2, HOLD, N.Fs2, N.B2,
      N.G2, HOLD, N.D2, N.G2, N.A2, HOLD, N.E2, N.A2,
      N.A2, N.G2, N.Fs2, N.E2, N.D2, HOLD, N.A2, REST,
    ],
    drum: [
      3, 1, 2, 1, 3, 1, 2, 1,  3, 1, 2, 1, 3, 1, 2, 1,
      3, 1, 2, 1, 3, 3, 2, 1,  3, 1, 2, 1, 3, 2, 2, 1,
      3, 1, 2, 1, 3, 3, 2, 1,  3, 1, 2, 1, 3, 1, 2, 1,
      3, 1, 2, 1, 3, 3, 2, 1,  3, 1, 2, 2, 3, 0, 1, 0,
    ],
  },

  /* ==========================================================================
   * "ECLIPSE OF SHADOW GRANDMA" — 16-Bit Electric Rock Guitar Villain Anthem
   * Screaming C-minor tube-overdriven lead guitar, gothic staccato piano & rock drums
   * ========================================================================== */
  SHADOW: {
    stepMs: 162,
    orch: {
      leadInst: 'ROCK_GUITAR',
      arpInst: 'STACCATO_PIANO',
      bassInst: 'ORCH_LOW_BRASS',
      drumKit: 'ORCH_EPIC',
      meterSteps: 8,
      reverbWet: 0.36,
      autoPad: false,
      padDark: true,
    },
    lead: [
      N.C5, HOLD, N.Eb5, N.D5, N.C5, HOLD, N.B4, N.G4,
      N.C5, HOLD, N.Eb5, N.F5, N.G5, HOLD, HOLD, REST,
      N.G5, HOLD, N.Fs5, N.F5, N.Eb5, HOLD, N.D5, N.C5,
      N.B4, HOLD, N.D5, N.F5, N.G5, HOLD, N.D5, N.B4,

      N.C6, HOLD, N.B5, N.G5, N.Gs5, HOLD, N.G5, N.Eb5,
      N.F5, HOLD, N.Eb5, N.D5, N.G5, HOLD, HOLD, REST,
      N.Gs5, HOLD, N.G5, N.F5, N.Eb5, N.D5, N.C5, N.B4,
      N.C5, HOLD, N.G4, N.B4, N.C5, HOLD, HOLD, REST,
    ],
    counter: [
      N.G4, HOLD, N.C5, N.B4, N.G4, HOLD, N.F4, N.D4,
      N.Eb4, HOLD, N.Gs4, N.C5, N.B4, HOLD, HOLD, REST,
      N.Eb5, HOLD, N.D5, N.C5, N.Gs4, HOLD, N.F4, N.Eb4,
      N.D4, HOLD, N.G4, N.B4, N.D5, HOLD, N.B4, N.G4,

      N.G5, HOLD, N.F5, N.D5, N.Eb5, HOLD, N.C5, N.Gs4,
      N.C5, HOLD, N.Gs4, N.F4, N.D5, HOLD, HOLD, REST,
      N.Eb5, HOLD, N.D5, N.C5, N.B4, HOLD, N.G4, N.F4,
      N.Eb4, HOLD, N.D4, N.F4, N.Eb4, HOLD, HOLD, REST,
    ],
    arp: [
      N.C4, N.G4, N.Eb4, N.G4, N.C4, N.G4, N.B3, N.G4,
      N.Gs3, N.Eb4, N.C4, N.Eb4, N.G3, N.D4, N.B3, N.D4,
      N.C4, N.G4, N.Eb4, N.Fs4, N.F3, N.C4, N.Gs3, N.C4,
      N.G3, N.D4, N.B3, N.F4, N.G3, N.D4, N.B3, N.D4,

      N.C4, N.G4, N.Eb4, N.G4, N.Gs3, N.Eb4, N.C4, N.Eb4,
      N.F3, N.C4, N.Gs3, N.C4, N.G3, N.D4, N.B3, N.F4,
      N.Gs3, N.Eb4, N.F3, N.C4, N.G3, N.D4, N.B3, N.D4,
      N.C4, N.G4, N.Eb4, N.G4, N.C4, HOLD, REST, REST,
    ],
    bass: [
      N.C2, N.C2, N.C3, N.C2, N.C2, N.C2, N.B2, N.G2,
      N.Gs2, N.Gs2, N.Eb2, N.Gs2, N.G2, N.G2, N.D2, N.G2,
      N.C2, N.C2, N.C3, N.C2, N.F2, N.F2, N.C3, N.F2,
      N.G2, N.G2, N.D2, N.F2, N.G2, N.G2, N.B2, N.G2,

      N.C2, N.C2, N.C3, N.C2, N.Gs2, N.Gs2, N.Eb2, N.Gs2,
      N.F2, N.F2, N.C3, N.F2, N.G2, N.G2, N.D2, N.G2,
      N.Gs2, N.Gs2, N.F2, N.F2, N.G2, N.G2, N.B2, N.G2,
      N.C2, N.C2, N.G2, N.B2, N.C2, HOLD, REST, REST,
    ],
    drum: [
      3, 1, 2, 1, 3, 3, 2, 1,  3, 1, 2, 1, 3, 2, 2, 1,
      3, 1, 2, 1, 3, 3, 2, 1,  3, 1, 2, 2, 3, 2, 3, 2,
      3, 3, 2, 1, 3, 1, 2, 3,  3, 3, 2, 1, 3, 2, 2, 1,
      3, 1, 2, 1, 3, 3, 2, 2,  3, 2, 3, 2, 3, 0, 0, 0,
    ],
  },

  /* ==========================================================================
   * "LANTERN LULLABY" — Acts V & VI (Grandma Mara's Comfort & Pip at the Window)
   * Tender D Major / B Minor cradle melody on soft celesta, felt piano, and flute
   * ========================================================================== */
  CINEMA_LULLABY: {
    stepMs: 280,
    orch: {
      leadInst: 'LULLABY_CELESTA',
      arpInst: 'PIANO_HARP',
      bassInst: 'CELLO_BASS',
      drumKit: 'NONE',
      meterSteps: 8,
      reverbWet: 0.44,
      autoPad: false,
    },
    lead: [
      N.Fs4, HOLD, N.A4, N.D5, N.Cs5, HOLD, N.A4, HOLD,
      N.B4, HOLD, N.D5, N.B4, N.A4, HOLD, HOLD, REST,
      N.G4, HOLD, N.B4, N.D5, N.Cs5, HOLD, N.B4, N.A4,
      N.E4, HOLD, N.Fs4, N.G4, N.A4, HOLD, HOLD, REST,

      N.D5, HOLD, N.E5, N.Fs5, N.E5, HOLD, N.D5, N.Cs5,
      N.B4, HOLD, N.Cs5, N.D5, N.A4, HOLD, HOLD, REST,
      N.B4, HOLD, N.G4, N.A4, N.Fs4, HOLD, N.E4, N.D4,
      N.E4, HOLD, N.Cs4, N.E4, N.D4, HOLD, HOLD, REST,
    ],
    counter: [
      REST, REST, N.Fs4, HOLD, N.A4, HOLD, N.Fs4, HOLD,
      N.G4, HOLD, N.B4, HOLD, N.Fs4, HOLD, HOLD, REST,
      N.D4, HOLD, N.G4, HOLD, N.E4, HOLD, N.G4, N.Fs4,
      N.Cs4, HOLD, N.D4, N.E4, N.E4, HOLD, HOLD, REST,

      N.Fs4, HOLD, N.B4, HOLD, N.A4, HOLD, N.Fs4, HOLD,
      N.G4, HOLD, N.A4, N.B4, N.Fs4, HOLD, HOLD, REST,
      N.G4, HOLD, N.E4, HOLD, N.D4, HOLD, N.B3, HOLD,
      N.Cs4, HOLD, N.A3, HOLD, N.A3, HOLD, HOLD, REST,
    ],
    arp: [
      N.D3, N.A3, N.D4, N.Fs4, N.Fs3, N.Cs4, N.Fs4, N.A4,
      N.G3, N.D4, N.G4, N.B4, N.D3, N.A3, N.D4, N.Fs4,
      N.G3, N.D4, N.G4, N.B4, N.A3, N.E4, N.A4, N.Cs5,
      N.E3, N.B3, N.E4, N.G4, N.A3, N.E4, N.A4, N.G4,

      N.B3, N.Fs4, N.B4, N.D5, N.Fs3, N.Cs4, N.Fs4, N.A4,
      N.G3, N.D4, N.G4, N.B4, N.D3, N.A3, N.D4, N.Fs4,
      N.G3, N.D4, N.G4, N.B4, N.D3, N.A3, N.D4, N.Fs4,
      N.A3, N.E4, N.G4, N.Cs5, N.D3, N.A3, N.D4, N.Fs4,
    ],
    bass: [
      N.D2, HOLD, HOLD, HOLD, N.Fs2, HOLD, HOLD, HOLD,
      N.G2, HOLD, HOLD, HOLD, N.D2, HOLD, HOLD, HOLD,
      N.G2, HOLD, HOLD, HOLD, N.A2, HOLD, HOLD, HOLD,
      N.E2, HOLD, HOLD, HOLD, N.A2, HOLD, HOLD, HOLD,

      N.B2, HOLD, HOLD, HOLD, N.Fs2, HOLD, HOLD, HOLD,
      N.G2, HOLD, HOLD, HOLD, N.D2, HOLD, HOLD, HOLD,
      N.G2, HOLD, HOLD, HOLD, N.D2, HOLD, HOLD, HOLD,
      N.A2, HOLD, HOLD, HOLD, N.D2, HOLD, HOLD, REST,
    ],
    drum: [
      0, 0, 0, 0, 0, 0, 0, 0,  0, 0, 0, 0, 0, 0, 0, 0,
      0, 0, 0, 0, 0, 0, 0, 0,  0, 0, 0, 0, 0, 0, 0, 0,
      0, 0, 0, 0, 0, 0, 0, 0,  0, 0, 0, 0, 0, 0, 0, 0,
      0, 0, 0, 0, 0, 0, 0, 0,  0, 0, 0, 0, 0, 0, 0, 0,
    ],
  },

  HAMLET: {
    stepMs: 235,
    orch: {
      leadInst: 'FLUTE',
      arpInst: 'GUITAR',
      bassInst: 'CELLO_BASS',
      drumKit: 'WOOD_FOLK',
      meterSteps: 6,
      reverbWet: 0.34,
      autoPad: true,
    },
    lead: [
      N.G4, N.B4, N.D5, HOLD, N.E5, N.D5,
      N.B4, HOLD, N.G4, HOLD, N.A4, N.B4,
      N.C5, HOLD, N.E5, N.D5, N.C5, N.B4,
      N.A4, HOLD, HOLD, HOLD, N.B4, N.C5,
      N.D5, HOLD, N.G5, N.Fs5, N.E5, N.D5,
      N.B4, HOLD, N.E5, N.D5, N.C5, N.B4,
      N.A4, N.B4, N.C5, N.D5, N.B4, N.A4,
      N.G4, HOLD, HOLD, HOLD, REST, REST,
    ],
    arp: [
      N.G3, N.B3, N.D4, N.G4, N.D4, N.B3,
      N.E3, N.G3, N.B3, N.E4, N.B3, N.G3,
      N.C4, N.E4, N.G4, N.E4, N.C4, N.G3,
      N.D3, N.Fs3, N.A3, N.D4, N.C4, N.A3,
      N.B3, N.D4, N.Fs4, N.D4, N.B3, N.Fs3,
      N.E3, N.G3, N.B3, N.E4, N.B3, N.G3,
      N.A3, N.C4, N.E4, N.D4, N.Fs4, N.C4,
      N.G3, N.B3, N.D4, N.G4, N.D4, N.B3,
    ],
    bass: [
      N.G2, HOLD, N.D3, REST, N.D3, REST,
      N.E2, HOLD, N.B2, REST, N.B2, REST,
      N.C3, HOLD, N.G3, REST, N.G3, REST,
      N.D2, HOLD, N.A2, REST, N.A2, REST,
      N.B2, HOLD, N.Fs3, REST, N.Fs3, REST,
      N.E2, HOLD, N.B2, REST, N.B2, REST,
      N.A2, HOLD, N.E3, N.D2, HOLD, N.A2,
      N.G2, HOLD, N.D3, N.G2, HOLD, REST,
    ],
    drum: [
      3, 0, 1, 0, 1, 0,  3, 0, 1, 0, 1, 0,
      3, 0, 1, 0, 1, 0,  3, 0, 1, 0, 1, 0,
      3, 0, 1, 0, 1, 0,  3, 0, 1, 0, 1, 0,
      3, 0, 1, 3, 0, 1,  3, 0, 1, 0, 0, 0,
    ],
  },

  WHISKERBURGH: {
    stepMs: 185,
    orch: {
      leadInst: 'CLARINET_CELESTA',
      arpInst: 'GUITAR',
      bassInst: 'PIZZ_BASS',
      drumKit: 'WOOD_FOLK',
      meterSteps: 8,
      reverbWet: 0.28,
      autoPad: true,
    },
    lead: [
      N.F4, N.A4, N.C5, N.A4, N.D5, N.C5, N.Bb4, N.A4,
      N.G4, N.Bb4, N.D5, N.C5, N.A4, HOLD, N.F4, REST,
      N.C5, N.D5, N.F5, N.E5, N.D5, N.C5, N.Bb4, N.G4,
      N.A4, N.C5, N.Bb4, N.G4, N.F4, HOLD, REST, REST,
    ],
    arp: [
      N.F3, N.A3, N.C4, N.A3, N.Bb3, N.D4, N.F4, N.D4,
      N.C4, N.E4, N.G4, N.E4, N.F3, N.A3, N.C4, N.A3,
      N.A3, N.C4, N.F4, N.C4, N.Bb3, N.D4, N.G4, N.D4,
      N.C4, N.E4, N.G4, N.E4, N.F3, N.A3, N.C4, N.F4,
    ],
    bass: [
      N.F2, N.C3, N.F2, N.C3, N.Bb2, N.F3, N.Bb2, N.F2,
      N.C3, N.G2, N.C3, N.G2, N.F2, N.C3, N.F2, REST,
      N.F2, N.C3, N.A2, N.C3, N.Bb2, N.F3, N.G2, N.D3,
      N.C3, N.G2, N.C3, N.G2, N.F2, HOLD, REST, REST,
    ],
    drum: [
      3, 1, 2, 1, 3, 1, 2, 1,  3, 1, 2, 1, 3, 1, 2, 0,
      3, 1, 2, 1, 3, 1, 2, 1,  3, 1, 2, 1, 3, 2, 1, 0,
    ],
  },

  SEWERS: {
    stepMs: 235,
    orch: {
      leadInst: 'OBOE',
      arpInst: 'HARP',
      bassInst: 'BOWED_CONTRABASS',
      drumKit: 'CAVERN',
      meterSteps: 8,
      reverbWet: 0.54,
      autoPad: true,
      padDark: true,
    },
    lead: [
      N.E4, REST, N.G4, REST, N.Fs4, N.E4, N.B3, HOLD,
      N.C4, REST, N.B3, REST, N.A3, HOLD, REST, REST,
      N.E4, N.Fs4, N.G4, REST, N.A4, N.G4, N.Fs4, HOLD,
      N.D4, REST, N.Fs4, N.E4, N.E4, HOLD, REST, REST,
    ],
    arp: [
      N.E3, N.B3, N.G3, N.B3, N.E3, N.B3, N.Fs3, N.B3,
      N.C3, N.G3, N.E3, N.G3, N.B2, N.Fs3, N.D3, N.Fs3,
      N.E3, N.B3, N.G3, N.B3, N.A2, N.E3, N.C3, N.E3,
      N.B2, N.Fs3, N.Eb3, N.Fs3, N.E3, N.B3, N.G3, REST,
    ],
    bass: [
      N.E2, REST, REST, N.E2, N.G2, REST, N.Fs2, REST,
      N.C2, REST, REST, N.C2, N.B2, REST, N.B2, REST,
      N.E2, REST, N.G2, REST, N.A2, REST, N.Fs2, REST,
      N.B2, REST, N.B2, REST, N.E2, HOLD, REST, REST,
    ],
    drum: [
      3, 0, 0, 1, 0, 0, 2, 0,  3, 0, 0, 1, 0, 0, 1, 0,
      3, 0, 1, 0, 0, 0, 2, 0,  3, 0, 1, 0, 3, 0, 0, 0,
    ],
  },

  BOARHOLD: {
    stepMs: 175,
    orch: {
      leadInst: 'HORN_STRINGS',
      arpInst: 'STACCATO_PIANO',
      bassInst: 'ORCH_LOW_BRASS',
      drumKit: 'ORCH_EPIC',
      meterSteps: 8,
      reverbWet: 0.36,
      autoPad: true,
      padDark: true,
    },
    lead: [
      N.G4, HOLD, N.G4, N.A4, N.Bb4, HOLD, N.A4, N.G4,
      N.F4, HOLD, N.G4, N.A4, N.D4, HOLD, REST, N.D4,
      N.Bb4, HOLD, N.C5, N.D5, N.C5, N.Bb4, N.A4, N.G4,
      N.A4, HOLD, N.Fs4, N.A4, N.G4, HOLD, REST, REST,
    ],
    arp: [
      N.G3, N.Bb3, N.D4, N.Bb3, N.G3, N.Bb3, N.D4, N.Bb3,
      N.F3, N.A3, N.C4, N.A3, N.D3, N.Fs3, N.A3, N.Fs3,
      N.Eb3, N.G3, N.Bb3, N.G3, N.C3, N.Eb3, N.G3, N.Eb3,
      N.D3, N.Fs3, N.A3, N.Fs3, N.G3, N.Bb3, N.D4, N.G3,
    ],
    bass: [
      N.G2, N.G2, N.D2, N.G2, N.G2, N.G2, N.F2, N.G2,
      N.F2, N.F2, N.C2, N.F2, N.D2, N.D2, N.A2, N.D2,
      N.Eb2, N.Eb2, N.Bb2, N.Eb2, N.C2, N.C2, N.G2, N.C2,
      N.D2, N.D2, N.D2, N.D2, N.G2, HOLD, N.D2, N.G2,
    ],
    drum: [
      3, 1, 2, 3, 3, 1, 2, 1,  3, 1, 2, 3, 3, 2, 2, 1,
      3, 1, 2, 3, 3, 1, 2, 1,  3, 2, 2, 2, 3, 1, 2, 2,
    ],
  },

  BATTLE: {
    stepMs: 152,
    orch: {
      leadInst: 'HEROIC_VIOLIN_BRASS',
      arpInst: 'STACCATO_PIANO',
      bassInst: 'ORCH_LOW_BRASS',
      drumKit: 'ORCH_EPIC',
      meterSteps: 8,
      reverbWet: 0.28,
      autoPad: true,
    },
    lead: [
      N.A4, HOLD, N.C5, N.E5, N.A5, HOLD, N.G5, N.E5,
      N.D5, N.E5, N.F5, N.E5, N.D5, N.C5, N.B4, HOLD,
      N.C5, HOLD, N.E5, N.G5, N.C6, HOLD, N.B5, N.G5,
      N.A5, N.G5, N.E5, N.D5, N.E5, HOLD, REST, N.E5,
      N.F5, HOLD, N.E5, N.D5, N.C5, HOLD, N.D5, N.E5,
      N.G5, HOLD, N.F5, N.E5, N.D5, HOLD, N.C5, N.B4,
      N.A4, N.C5, N.E5, N.A5, N.Gs5, N.E5, N.B4, N.Gs5,
      N.A5, HOLD, N.E5, N.C5, N.A4, HOLD, REST, REST,
    ],
    arp: [
      N.A3, N.E4, N.C4, N.E4, N.A3, N.E4, N.C4, N.E4,
      N.G3, N.D4, N.B3, N.D4, N.G3, N.D4, N.B3, N.D4,
      N.C4, N.G4, N.E4, N.G4, N.C4, N.G4, N.E4, N.G4,
      N.E3, N.B3, N.Gs3, N.B3, N.E3, N.B3, N.E4, N.B3,
      N.F3, N.C4, N.A3, N.C4, N.C4, N.G4, N.E4, N.G4,
      N.G3, N.D4, N.B3, N.D4, N.D3, N.A3, N.F3, N.A3,
      N.A3, N.E4, N.C4, N.E4, N.E3, N.B3, N.Gs3, N.B3,
      N.A3, N.E4, N.C4, N.E4, N.A3, N.C4, N.E4, N.G4,
    ],
    bass: [
      N.A2, N.A2, N.A3, N.A2, N.A2, N.A2, N.G2, N.A2,
      N.G2, N.G2, N.G3, N.G2, N.G2, N.G2, N.F2, N.G2,
      N.C3, N.C3, N.C4, N.C3, N.C3, N.C3, N.B2, N.C3,
      N.E2, N.E2, N.E3, N.E2, N.E2, N.Fs2, N.G2, N.Gs2,
      N.F2, N.F2, N.F3, N.F2, N.C3, N.C3, N.C4, N.C3,
      N.G2, N.G2, N.G3, N.G2, N.D2, N.D2, N.D3, N.D2,
      N.A2, N.A2, N.A3, N.A2, N.E2, N.E2, N.E3, N.E2,
      N.A2, N.A2, N.E2, N.G2, N.A2, HOLD, REST, N.E2,
    ],
    drum: [
      3, 1, 2, 1, 3, 3, 2, 1,  3, 1, 2, 1, 3, 1, 2, 2,
      3, 1, 2, 1, 3, 3, 2, 1,  3, 1, 2, 1, 3, 2, 2, 1,
      3, 1, 2, 1, 3, 3, 2, 1,  3, 1, 2, 1, 3, 1, 2, 1,
      3, 1, 2, 1, 3, 3, 2, 1,  3, 2, 3, 2, 3, 0, 2, 2,
    ],
  },

  BOSS: {
    stepMs: 138,
    orch: {
      leadInst: 'BOSS_BRASS',
      arpInst: 'STACCATO_PIANO',
      bassInst: 'ORCH_LOW_BRASS',
      drumKit: 'ORCH_EPIC',
      meterSteps: 8,
      reverbWet: 0.34,
      autoPad: true,
      padDark: true,
    },
    lead: [
      N.D5, HOLD, N.Eb5, N.D5, N.C5, N.Bb4, N.A4, HOLD,
      N.D5, N.F5, N.A5, HOLD, N.G5, N.F5, N.E5, HOLD,
      N.F5, HOLD, N.G5, N.F5, N.E5, N.D5, N.Cs5, HOLD,
      N.A4, N.Cs5, N.E5, N.G5, N.F5, N.E5, N.D5, HOLD,
      N.Bb5, HOLD, N.A5, N.G5, N.F5, HOLD, N.G5, N.A5,
      N.G5, HOLD, N.F5, N.E5, N.D5, HOLD, N.E5, N.F5,
      N.E5, N.F5, N.G5, N.A5, N.Bb5, N.A5, N.G5, N.E5,
      N.A5, HOLD, HOLD, N.G5, N.F5, N.E5, N.D5, HOLD,
    ],
    arp: [
      N.D4, N.A3, N.F4, N.A3, N.D4, N.A3, N.Eb4, N.A3,
      N.D4, N.A3, N.F4, N.A3, N.C4, N.G3, N.E4, N.G3,
      N.Bb3, N.F3, N.D4, N.F3, N.A3, N.E3, N.Cs4, N.E3,
      N.A3, N.E3, N.Cs4, N.E3, N.D4, N.A3, N.F4, N.A3,
      N.Bb3, N.F4, N.D4, N.F4, N.F3, N.C4, N.A3, N.C4,
      N.G3, N.D4, N.Bb3, N.D4, N.D4, N.A3, N.F4, N.A3,
      N.C4, N.G4, N.E4, N.G4, N.A3, N.E4, N.Cs4, N.E4,
      N.A3, N.Cs4, N.E4, N.G4, N.F4, N.E4, N.D4, N.A3,
    ],
    bass: [
      N.D2, N.D2, N.D3, N.D2, N.Eb2, N.D2, N.C2, N.D2,
      N.D2, N.D2, N.D3, N.D2, N.C2, N.C2, N.C3, N.C2,
      N.Bb2, N.Bb2, N.Bb2, N.A2, N.A2, N.A2, N.A3, N.A2,
      N.A2, N.G2, N.F2, N.E2, N.D2, N.D2, N.A2, N.D2,
      N.Bb2, N.Bb2, N.Bb2, N.Bb2, N.F2, N.F2, N.F3, N.F2,
      N.G2, N.G2, N.G3, N.G2, N.D2, N.D2, N.D3, N.D2,
      N.C3, N.C3, N.C3, N.C3, N.A2, N.A2, N.A3, N.A2,
      N.A2, N.A2, N.A2, N.G2, N.F2, N.E2, N.D2, N.A2,
    ],
    drum: [
      3, 3, 2, 1, 3, 1, 2, 3,  3, 3, 2, 1, 3, 2, 2, 2,
      3, 3, 2, 1, 3, 1, 2, 3,  3, 1, 2, 1, 3, 2, 3, 2,
      3, 3, 2, 1, 3, 1, 2, 3,  3, 3, 2, 1, 3, 2, 2, 1,
      3, 1, 2, 1, 3, 3, 2, 2,  3, 2, 3, 2, 2, 2, 3, 2,
    ],
  },

  VICTORY: {
    stepMs: 165,
    orch: {
      leadInst: 'VICTORY_BRASS',
      arpInst: 'PIANO_HARP',
      bassInst: 'PIZZ_BASS',
      drumKit: 'ORCH_EPIC',
      meterSteps: 8,
      reverbWet: 0.34,
      autoPad: true,
    },
    lead: [
      N.C5, N.C5, N.C5, HOLD, N.C5, HOLD, N.G4, N.A4,
      N.B4, HOLD, N.C5, HOLD, N.D5, N.E5, N.G5, HOLD,
      N.E5, N.C5, N.D5, N.E5, N.F5, HOLD, N.E5, N.D5,
      N.C5, HOLD, N.E5, N.G5, N.C6, HOLD, HOLD, REST,
    ],
    arp: [
      N.C4, N.E4, N.G4, N.E4, N.C4, N.E4, N.G4, N.E4,
      N.G3, N.B3, N.D4, N.B3, N.G3, N.B3, N.D4, N.B3,
      N.A3, N.C4, N.E4, N.C4, N.F3, N.A3, N.C4, N.A3,
      N.G3, N.C4, N.E4, N.G4, N.C5, N.G4, N.E4, N.C4,
    ],
    bass: [
      N.C3, REST, N.G2, REST, N.C3, REST, N.G2, REST,
      N.G2, REST, N.D3, REST, N.G2, REST, N.B2, REST,
      N.A2, REST, N.E3, REST, N.F2, REST, N.C3, REST,
      N.G2, REST, N.G2, REST, N.C3, HOLD, N.G2, N.C3,
    ],
    drum: [
      3, 2, 2, 1, 3, 1, 2, 1,  3, 1, 2, 1, 3, 2, 2, 1,
      3, 1, 2, 1, 3, 1, 2, 1,  3, 1, 2, 2, 3, 1, 2, 1,
    ],
  },

  /* ==========================================================================
   * "CARAVAN OF BABANA" — Sands of Babana Desert (D Hijaz / Phrygian Dominant)
   * ========================================================================== */
  DESERT: {
    stepMs: 215,
    orch: {
      leadInst: 'OBOE',
      arpInst: 'GUITAR',
      bassInst: 'CELLO_BASS',
      drumKit: 'WORLD_HAND',
      meterSteps: 8,
      reverbWet: 0.34,
      autoPad: true,
    },
    lead: [
      N.D5, HOLD, N.Eb5, N.Fs5, N.G5, HOLD, N.Fs5, N.Eb5,
      N.D5, HOLD, N.A4, HOLD, N.Bb4, N.A4, N.G4, N.Fs4,
      N.D5, HOLD, N.Fs5, N.A5, N.Bb5, HOLD, N.A5, N.G5,
      N.Fs5, HOLD, N.Eb5, N.D5, N.D5, HOLD, REST, REST,
    ],
    arp: [
      N.D4, N.A4, N.Fs4, N.A4, N.D4, N.A4, N.Eb4, N.G4,
      N.D4, N.A4, N.Fs4, N.A4, N.G3, N.Bb3, N.D4, N.Fs4,
      N.D4, N.A4, N.Fs4, N.D5, N.G4, N.Bb4, N.D5, N.G4,
      N.A3, N.Eb4, N.Fs4, N.A4, N.D4, N.A4, N.D4, REST,
    ],
    bass: [
      N.D2, REST, N.A2, N.D2, N.D2, REST, N.G2, REST,
      N.D2, REST, N.A2, REST, N.G2, REST, N.A2, REST,
      N.D2, REST, N.A2, N.D2, N.G2, REST, N.Bb2, REST,
      N.A2, REST, N.A2, REST, N.D2, HOLD, N.A2, REST,
    ],
    drum: [
      3, 1, 2, 1, 3, 2, 1, 2,  3, 1, 2, 1, 3, 2, 2, 1,
      3, 1, 2, 1, 3, 2, 1, 2,  3, 1, 2, 1, 3, 1, 2, 1,
    ],
  },

  /* ==========================================================================
   * "CORAL TIDE BREEZE" — Suncrest Paradise Archipelago (C Lydian Tropical)
   * ========================================================================== */
  PARADISE: {
    stepMs: 205,
    orch: {
      leadInst: 'MARIMBA_FLUTE',
      arpInst: 'GUITAR',
      bassInst: 'PIZZ_BASS',
      drumKit: 'WORLD_HAND',
      meterSteps: 8,
      reverbWet: 0.32,
      autoPad: true,
    },
    lead: [
      N.E5, HOLD, N.G5, N.A5, N.G5, HOLD, N.E5, N.D5,
      N.C5, HOLD, N.E5, N.G5, N.Fs5, HOLD, N.D5, REST,
      N.E5, HOLD, N.G5, N.B5, N.A5, HOLD, N.G5, N.E5,
      N.D5, N.E5, N.G5, N.E5, N.C5, HOLD, REST, REST,
    ],
    arp: [
      N.C4, N.G4, N.E4, N.B4, N.C4, N.G4, N.E4, N.G4,
      N.A3, N.E4, N.C4, N.E4, N.D4, N.Fs4, N.A4, N.Fs4,
      N.C4, N.G4, N.E4, N.B4, N.F4, N.A4, N.C5, N.A4,
      N.G3, N.D4, N.B4, N.G4, N.C4, N.E4, N.G4, N.C5,
    ],
    bass: [
      N.C3, REST, N.G2, N.C3, N.C3, REST, N.G2, REST,
      N.A2, REST, N.E3, REST, N.D3, REST, N.A2, REST,
      N.C3, REST, N.G2, N.C3, N.F2, REST, N.C3, REST,
      N.G2, REST, N.D3, REST, N.C3, HOLD, N.G2, REST,
    ],
    drum: [
      3, 1, 1, 2, 1, 3, 2, 1,  3, 1, 1, 2, 1, 3, 2, 1,
      3, 1, 1, 2, 1, 3, 2, 1,  3, 1, 2, 1, 3, 1, 2, 1,
    ],
  },

  /* ==========================================================================
   * "NOEL OF FROSTMERE" — Frostmere North Winter Wonderland (G Major Music Box)
   * ========================================================================== */
  FROST: {
    stepMs: 240,
    orch: {
      leadInst: 'FROST_CELESTA',
      arpInst: 'HARP',
      bassInst: 'CELLO_BASS',
      drumKit: 'SLEIGH_SOFT',
      meterSteps: 8,
      reverbWet: 0.48,
      autoPad: true,
    },
    lead: [
      N.D5, HOLD, N.G5, N.Fs5, N.E5, HOLD, N.D5, REST,
      N.B4, HOLD, N.C5, N.D5, N.E5, HOLD, N.D5, REST,
      N.G5, HOLD, N.A5, N.B5, N.A5, HOLD, N.G5, N.Fs5,
      N.E5, HOLD, N.Fs5, N.A5, N.G5, HOLD, REST, REST,
    ],
    arp: [
      N.G4, N.B4, N.D5, N.B4, N.C4, N.E4, N.G4, N.E4,
      N.G4, N.B4, N.D5, N.B4, N.D4, N.Fs4, N.A4, N.Fs4,
      N.E4, N.G4, N.B4, N.G4, N.C4, N.E4, N.G4, N.E4,
      N.D4, N.Fs4, N.A4, N.C5, N.G4, N.B4, N.D5, N.G5,
    ],
    bass: [
      N.G2, HOLD, N.D3, REST, N.C3, HOLD, N.G2, REST,
      N.G2, HOLD, N.D3, REST, N.D2, HOLD, N.A2, REST,
      N.E2, HOLD, N.B2, REST, N.C3, HOLD, N.G2, REST,
      N.D2, HOLD, N.A2, REST, N.G2, HOLD, N.D3, REST,
    ],
    drum: [
      1, 0, 1, 0, 1, 0, 1, 0,  1, 0, 1, 0, 1, 0, 1, 0,
      1, 0, 1, 0, 1, 0, 1, 0,  1, 0, 1, 0, 1, 0, 1, 0,
    ],
  },

  /* ==========================================================================
   * "CANOPY DRUMS" — Canopy Wilds Amazon Rainforest (E Dorian Syncopated)
   * ========================================================================== */
  JUNGLE: {
    stepMs: 190,
    orch: {
      leadInst: 'PAN_FLUTE_MARIMBA',
      arpInst: 'GUITAR',
      bassInst: 'PIZZ_BASS',
      drumKit: 'WORLD_HAND',
      meterSteps: 8,
      reverbWet: 0.30,
      autoPad: true,
    },
    lead: [
      N.E5, REST, N.G5, N.A5, N.B5, HOLD, N.A5, N.G5,
      N.Fs5, REST, N.E5, N.D5, N.E5, HOLD, REST, N.B4,
      N.E5, REST, N.G5, N.B5, N.Cs5, HOLD, N.B5, N.A5,
      N.G5, N.Fs5, N.E5, N.D5, N.E5, HOLD, REST, REST,
    ],
    arp: [
      N.E4, N.B4, N.G4, N.D5, N.E4, N.B4, N.G4, N.B4,
      N.A3, N.E4, N.Cs4, N.E4, N.D4, N.A4, N.Fs4, N.A4,
      N.E4, N.B4, N.G4, N.D5, N.A4, N.Cs5, N.E5, N.Cs5,
      N.D4, N.A4, N.Fs4, N.D4, N.E4, N.G4, N.B4, N.E5,
    ],
    bass: [
      N.E2, REST, N.B2, N.E2, N.E2, REST, N.D2, REST,
      N.A2, REST, N.E2, REST, N.D2, REST, N.A2, REST,
      N.E2, REST, N.B2, N.E2, N.A2, REST, N.E3, REST,
      N.D2, REST, N.A2, REST, N.E2, HOLD, N.B2, REST,
    ],
    drum: [
      3, 2, 1, 3, 2, 1, 3, 2,  3, 1, 2, 3, 1, 2, 2, 1,
      3, 2, 1, 3, 2, 1, 3, 2,  3, 1, 2, 2, 3, 2, 1, 2,
    ],
  },

  /* ==========================================================================
   * "FORGE OF CINDERPEAK" — Cinderpeak Caldera Volcano (C Minor Driving Brass)
   * ========================================================================== */
  VOLCANO: {
    stepMs: 175,
    orch: {
      leadInst: 'HORN_STRINGS',
      arpInst: 'STACCATO_PIANO',
      bassInst: 'ORCH_LOW_BRASS',
      drumKit: 'ORCH_EPIC',
      meterSteps: 8,
      reverbWet: 0.38,
      autoPad: true,
      padDark: true,
    },
    lead: [
      N.C5, HOLD, N.G4, N.Gs4, N.G4, HOLD, N.F4, N.Eb4,
      N.D4, HOLD, N.G4, N.B4, N.C5, HOLD, REST, REST,
      N.Eb5, HOLD, N.D5, N.C5, N.B4, HOLD, N.G4, N.F4,
      N.Eb4, N.D4, N.C4, N.B3, N.C4, HOLD, REST, REST,
    ],
    arp: [
      N.C4, N.Eb4, N.G4, N.C5, N.Gs3, N.C4, N.Eb4, N.Gs4,
      N.G3, N.B3, N.D4, N.G4, N.C4, N.Eb4, N.G4, N.Eb4,
      N.F3, N.Gs3, N.C4, N.F4, N.G3, N.B3, N.D4, N.G4,
      N.Gs3, N.C4, N.Eb4, N.G3, N.C4, N.G3, N.Eb4, N.C4,
    ],
    bass: [
      N.C2, N.C2, N.G2, N.C2, N.Gs2, N.Gs2, N.Eb2, N.Gs2,
      N.G2, N.G2, N.D2, N.G2, N.C2, N.C2, N.G2, N.C2,
      N.F2, N.F2, N.C2, N.F2, N.G2, N.G2, N.D2, N.G2,
      N.Gs2, N.G2, N.F2, N.G2, N.C2, HOLD, N.G2, N.C2,
    ],
    drum: [
      3, 1, 3, 2, 3, 1, 2, 2,  3, 1, 3, 2, 3, 2, 2, 1,
      3, 1, 3, 2, 3, 1, 2, 2,  3, 2, 3, 2, 3, 1, 2, 2,
    ],
  },

  /* ==========================================================================
   * "AETHERIS SPIRE" — Aetheris Citadel High-Tech Realm (A Minor Glass Chamber)
   * ========================================================================== */
  TECH: {
    stepMs: 160,
    orch: {
      leadInst: 'GLASS_PIANO',
      arpInst: 'EP_HARP',
      bassInst: 'BOWED_CONTRABASS',
      drumKit: 'ORCH_SOFT',
      meterSteps: 8,
      reverbWet: 0.42,
      autoPad: true,
    },
    lead: [
      N.A5, REST, N.E5, N.C5, N.B5, REST, N.G5, N.E5,
      N.F5, REST, N.C5, N.A4, N.E5, HOLD, REST, REST,
      N.A5, N.G5, N.E5, N.C5, N.D5, N.F5, N.A5, N.G5,
      N.E5, REST, N.B4, N.Gs4, N.A4, HOLD, REST, REST,
    ],
    arp: [
      N.A4, N.C5, N.E5, N.A5, N.G4, N.B4, N.D5, N.G5,
      N.F4, N.A4, N.C5, N.F5, N.E4, N.Gs4, N.B4, N.E5,
      N.A4, N.C5, N.E5, N.A5, N.D4, N.F4, N.A4, N.D5,
      N.E4, N.Gs4, N.B4, N.E5, N.A4, N.E5, N.C5, N.A4,
    ],
    bass: [
      N.A2, N.A2, N.E3, N.A2, N.G2, N.G2, N.D3, N.G2,
      N.F2, N.F2, N.C3, N.F2, N.E2, N.E2, N.B2, N.E2,
      N.A2, N.A2, N.E3, N.A2, N.D2, N.D2, N.A2, N.D2,
      N.E2, N.E2, N.B2, N.E2, N.A2, HOLD, N.E2, N.A2,
    ],
    drum: [
      3, 1, 2, 1, 3, 1, 2, 1,  3, 1, 2, 1, 3, 1, 2, 2,
      3, 1, 2, 1, 3, 1, 2, 1,  3, 1, 2, 2, 3, 1, 2, 1,
    ],
  },

  /* ==========================================================================
   * "MEADOWS OF EVERTALE" — Emerald Heartland Overworld Theme (C Major)
   * Gentle, sunlit 16-bit JRPG pastoral stroll (225ms/step): singing flute &
   * celesta melody, airy harp arpeggios, warm bowed cello, and whisper-soft brush
   * ========================================================================== */
  HEARTLAND: {
    stepMs: 225,
    orch: {
      leadInst: 'CELESTA_FLUTE',
      arpInst: 'HARP',
      bassInst: 'CELLO_BASS',
      drumKit: 'ORCH_SOFT',
      meterSteps: 8,
      reverbWet: 0.42,
      autoPad: true,
    },
    lead: [
      N.E5, HOLD, N.G5, N.A5, N.G5, HOLD, N.E5, N.D5,
      N.D5, HOLD, N.B4, N.G4, N.A4, HOLD, N.B4, HOLD,
      N.C5, HOLD, N.E5, N.G5, N.E5, HOLD, N.C5, N.B4,
      N.A4, HOLD, N.C5, N.D5, N.D5, HOLD, HOLD, REST,

      N.F5, HOLD, N.E5, N.D5, N.C5, HOLD, N.A4, N.C5,
      N.B4, HOLD, N.D5, N.E5, N.C5, HOLD, N.A4, HOLD,
      N.D5, HOLD, N.E5, N.F5, N.E5, HOLD, N.D5, N.B4,
      N.C5, HOLD, HOLD, HOLD, N.G4, HOLD, REST, REST,
    ],
    counter: [
      N.C5, HOLD, N.E5, N.F5, N.E5, HOLD, N.C5, N.B4,
      N.B4, HOLD, N.G4, N.D4, N.E4, HOLD, N.G4, HOLD,
      N.A4, HOLD, N.C5, N.E5, N.C5, HOLD, N.A4, N.G4,
      N.F4, HOLD, N.A4, N.B4, N.B4, HOLD, HOLD, REST,

      N.A4, HOLD, N.C5, N.B4, N.A4, HOLD, N.F4, N.A4,
      N.G4, HOLD, N.B4, N.C5, N.A4, HOLD, N.E4, HOLD,
      N.F4, HOLD, N.A4, N.C5, N.B4, HOLD, N.G4, N.F4,
      N.E4, HOLD, HOLD, HOLD, N.E4, HOLD, REST, REST,
    ],
    arp: [
      N.C4, N.E4, N.G4, N.C5, N.G4, N.E4, N.C4, N.G4,
      N.B3, N.D4, N.G4, N.B4, N.G4, N.D4, N.B3, N.G4,
      N.A3, N.C4, N.E4, N.A4, N.G4, N.E4, N.C4, N.E4,
      N.F3, N.A3, N.C4, N.F4, N.G3, N.B3, N.D4, N.G4,

      N.F3, N.A3, N.C4, N.E4, N.C4, N.A3, N.F3, N.C4,
      N.E3, N.G3, N.B3, N.E4, N.A3, N.C4, N.E4, N.A4,
      N.D3, N.F3, N.A3, N.D4, N.G3, N.B3, N.D4, N.F4,
      N.C4, N.E4, N.G4, N.D5, N.C5, N.G4, N.E4, N.C4,
    ],
    bass: [
      N.C3, HOLD, HOLD, N.G2, N.C3, HOLD, N.G2, REST,
      N.B2, HOLD, HOLD, N.G2, N.B2, HOLD, N.G2, REST,
      N.A2, HOLD, HOLD, N.E3, N.A2, HOLD, N.E2, REST,
      N.F2, HOLD, N.C3, HOLD, N.G2, HOLD, N.D3, REST,

      N.F2, HOLD, HOLD, N.C3, N.F2, HOLD, N.C3, REST,
      N.E2, HOLD, N.B2, HOLD, N.A2, HOLD, N.E3, REST,
      N.D2, HOLD, N.A2, HOLD, N.G2, HOLD, N.D3, REST,
      N.C3, HOLD, N.G2, HOLD, N.C2, HOLD, REST, REST,
    ],
    drum: [
      3, 0, 0, 1, 0, 0, 1, 0,  0, 0, 0, 1, 0, 0, 1, 0,
      3, 0, 0, 1, 0, 0, 1, 0,  0, 0, 1, 0, 0, 0, 1, 0,
      3, 0, 0, 1, 0, 0, 1, 0,  0, 0, 0, 1, 0, 0, 1, 0,
      3, 0, 0, 1, 0, 0, 1, 0,  3, 0, 0, 0, 0, 0, 0, 0,
    ],
  },

  /* ==========================================================================
   * "STILLNESS OF ALDERBROOK" — Serene Slow Melodic Opening Prologue (D Major)
   * Unhurried, heartfelt small-town morning (285ms/step, zero drums): delicate
   * celesta-piano notes, warm flute counter-melody, soft harp & bowed cello
   * ========================================================================== */
  PROLOGUE: {
    stepMs: 285,
    orch: {
      leadInst: 'LULLABY_CELESTA',
      arpInst: 'PIANO_HARP',
      bassInst: 'CELLO_BASS',
      drumKit: 'NONE',
      meterSteps: 8,
      reverbWet: 0.48,
      autoPad: true,
    },
    lead: [
      N.A4, HOLD, HOLD, N.Fs4, N.A4, HOLD, N.D5, HOLD,
      N.Cs5, HOLD, HOLD, N.B4, N.A4, HOLD, N.Fs4, REST,
      N.G4, HOLD, N.B4, N.D5, N.Cs5, HOLD, N.B4, N.A4,
      N.E4, HOLD, HOLD, N.Fs4, N.E4, HOLD, REST, REST,

      N.Fs5, HOLD, HOLD, N.E5, N.D5, HOLD, N.A4, HOLD,
      N.B4, HOLD, N.D5, N.Fs5, N.E5, HOLD, N.D5, REST,
      N.E5, HOLD, N.D5, N.B4, N.Cs5, HOLD, N.A4, N.B4,
      N.D5, HOLD, HOLD, HOLD, N.A4, HOLD, REST, REST,
    ],
    counter: [
      N.Fs4, HOLD, HOLD, N.D4, N.Fs4, HOLD, N.A4, HOLD,
      N.A4, HOLD, HOLD, N.Fs4, N.Fs4, HOLD, N.D4, REST,
      N.D4, HOLD, N.G4, N.B4, N.A4, HOLD, N.G4, N.Fs4,
      N.Cs4, HOLD, HOLD, N.D4, N.Cs4, HOLD, REST, REST,

      N.A4, HOLD, HOLD, N.Cs5, N.A4, HOLD, N.Fs4, HOLD,
      N.G4, HOLD, N.B4, N.D5, N.Cs5, HOLD, N.B4, REST,
      N.G4, HOLD, N.B4, N.G4, N.A4, HOLD, N.E4, N.G4,
      N.Fs4, HOLD, HOLD, HOLD, N.Fs4, HOLD, REST, REST,
    ],
    arp: [
      N.D4, REST, N.A4, REST, N.Fs4, REST, N.A4, REST,
      N.B3, REST, N.Fs4, REST, N.D4, REST, N.Fs4, REST,
      N.G3, REST, N.D4, REST, N.B3, REST, N.D4, REST,
      N.A3, REST, N.E4, REST, N.Cs4, REST, N.E4, REST,

      N.D4, REST, N.A4, REST, N.Fs4, REST, N.D5, REST,
      N.G3, REST, N.D4, REST, N.B3, REST, N.G4, REST,
      N.E3, REST, N.B3, REST, N.A3, REST, N.E4, REST,
      N.D4, REST, N.Fs4, REST, N.A4, REST, N.Fs4, REST,
    ],
    bass: [
      N.D2, HOLD, HOLD, HOLD, N.A2, HOLD, HOLD, REST,
      N.B2, HOLD, HOLD, HOLD, N.Fs2, HOLD, HOLD, REST,
      N.G2, HOLD, HOLD, HOLD, N.D2, HOLD, HOLD, REST,
      N.A2, HOLD, HOLD, HOLD, N.E2, HOLD, HOLD, REST,

      N.D2, HOLD, HOLD, HOLD, N.Fs2, HOLD, HOLD, REST,
      N.G2, HOLD, HOLD, HOLD, N.B2, HOLD, HOLD, REST,
      N.E2, HOLD, HOLD, HOLD, N.A2, HOLD, HOLD, REST,
      N.D2, HOLD, HOLD, HOLD, N.A2, HOLD, REST, REST,
    ],
    drum: [
      0, 0, 0, 0, 0, 0, 0, 0,  0, 0, 0, 0, 0, 0, 0, 0,
      0, 0, 0, 0, 0, 0, 0, 0,  0, 0, 0, 0, 0, 0, 0, 0,
      0, 0, 0, 0, 0, 0, 0, 0,  0, 0, 0, 0, 0, 0, 0, 0,
      0, 0, 0, 0, 0, 0, 0, 0,  0, 0, 0, 0, 0, 0, 0, 0,
    ],
  },

  /* ==========================================================================
   * "ASTRAL RIFT" — First-Person Mode 7 Portal Vortex Theme (D Lydian Spiral)
   * Fast hypnotic 110ms/step spinning arpeggios, modulating Doppler spiral lead,
   * deep pulsing warp bass, and stereo-swept rushing astral wind gusts
   * ========================================================================== */
  VORTEX: {
    stepMs: 110,
    orch: {
      leadInst: 'LULLABY_CELESTA',
      arpInst: 'PIANO_HARP',
      bassInst: 'CELLO_BASS',
      drumKit: 'VORTEX_WIND',
      meterSteps: 8,
      reverbWet: 0.62,
      autoPad: true,
    },
    lead: [
      N.D5, N.E5, N.Fs5, N.A5, N.B5, N.A5, N.Fs5, N.E5,
      N.E5, N.Fs5, N.A5, N.B5, N.D6, N.B5, N.A5, N.Fs5,
      N.E5, N.Fs5, N.Gs5, N.B5, N.D6, N.B5, N.Gs5, N.Fs5,
      N.Fs5, N.Gs5, N.A5, N.B5, N.C6, N.B5, N.A5, N.Gs5,

      N.G5, N.A5, N.B5, N.D6, N.C6, N.B5, N.A5, N.G5,
      N.A5, N.B5, N.C6, N.D6, N.C6, N.B5, N.A5, N.Fs5,
      N.D6, N.B5, N.A5, N.Fs5, N.D6, N.B5, N.A5, N.E5,
      N.D6, HOLD, N.C6, N.B5, N.A5, N.Fs5, N.E5, N.D5,
    ],
    counter: [
      N.A4, HOLD, N.D5, HOLD, N.E5, HOLD, N.Fs5, HOLD,
      N.A4, HOLD, N.E5, HOLD, N.Fs5, HOLD, N.A5, HOLD,
      N.B4, HOLD, N.E5, HOLD, N.Gs5, HOLD, N.B5, HOLD,
      N.Cs5, HOLD, N.Fs5, HOLD, N.A5, HOLD, N.B5, HOLD,

      N.D5, HOLD, N.G5, HOLD, N.A5, HOLD, N.B5, HOLD,
      N.E5, HOLD, N.A5, HOLD, N.B5, HOLD, N.C6, HOLD,
      N.Fs5, HOLD, N.B5, HOLD, N.E5, HOLD, N.A5, HOLD,
      N.D5, HOLD, N.G5, HOLD, N.A5, HOLD, N.E5, HOLD,
    ],
    arp: [
      N.D4, N.A4, N.E5, N.A4, N.D4, N.A4, N.Fs5, N.A4,
      N.D4, N.A4, N.E5, N.A4, N.Fs4, N.A4, N.E5, N.A4,
      N.E4, N.B4, N.Fs5, N.B4, N.E4, N.B4, N.Gs5, N.B4,
      N.Fs4, N.Cs5, N.Gs5, N.Cs5, N.Fs4, N.C5, N.A5, N.C5,

      N.G4, N.D5, N.A5, N.D5, N.G4, N.D5, N.B5, N.D5,
      N.A4, N.E5, N.B5, N.E5, N.A4, N.E5, N.C6, N.E5,
      N.B4, N.Fs5, N.D6, N.Fs5, N.A4, N.E5, N.C6, N.E5,
      N.G4, N.D5, N.B5, N.D5, N.A4, N.E5, N.A5, N.E5,
    ],
    bass: [
      N.D2, HOLD, N.D3, HOLD, N.D2, HOLD, N.A2, HOLD,
      N.D2, HOLD, N.D3, HOLD, N.D2, HOLD, N.A2, HOLD,
      N.E2, HOLD, N.E3, HOLD, N.E2, HOLD, N.B2, HOLD,
      N.Fs2, HOLD, N.Fs3, HOLD, N.Fs2, HOLD, N.Cs3, HOLD,

      N.G2, HOLD, N.G3, HOLD, N.G2, HOLD, N.D3, HOLD,
      N.A2, HOLD, N.A3, HOLD, N.A2, HOLD, N.E3, HOLD,
      N.B2, HOLD, N.Fs3, HOLD, N.A2, HOLD, N.E3, HOLD,
      N.G2, HOLD, N.D3, HOLD, N.A2, HOLD, N.E3, N.A2,
    ],
    drum: [
      3, 1, 0, 1, 2, 1, 0, 1,  3, 1, 0, 1, 2, 1, 0, 1,
      3, 1, 0, 1, 2, 1, 0, 1,  3, 1, 0, 1, 2, 1, 2, 1,
      3, 1, 0, 1, 2, 1, 0, 1,  3, 1, 0, 1, 2, 1, 0, 1,
      3, 1, 2, 1, 3, 1, 2, 1,  3, 2, 1, 2, 3, 2, 2, 1,
    ],
  },

  /* ==========================================================================
   * "OVERTURE OF TWO WORLDS" — Majestic Whimsical & Epic Main Title Overture (D Major)
   * Stately 245ms/step (~61 BPM half / 122 BPM quarter) Studio Ghibli / 16-bit JRPG anthem:
   * soaring brass/violin melody, warm counter-melody, sweeping harp, deep brass bass,
   * bVI -> bVII -> I heroic climax (Bb -> C -> D6), & bittersweet G -> Gm -> D resolution
   * ========================================================================== */
  TITLE: {
    stepMs: 245,
    orch: {
      leadInst: 'HEROIC_VIOLIN_BRASS',
      arpInst: 'HARP',
      bassInst: 'ORCH_LOW_BRASS',
      drumKit: 'ORCH_EPIC',
      meterSteps: 8,
      reverbWet: 0.44,
      autoPad: true,
    },
    lead: [
      /* Bars 1-2: Awakening Fanfare (D -> A/C# -> Bm7) */
      N.A4, HOLD, N.D5, HOLD, N.Fs5, HOLD, HOLD, N.E5,
      N.D5, HOLD, HOLD, N.A4, N.B4,  HOLD, N.Cs5, N.D5,
      /* Bars 3-4: Whimsical Storybook Wonder (G -> D/F# -> Em7 -> A7) */
      N.G5, HOLD, HOLD, N.Fs5, N.E5,  N.D5, N.Fs5, HOLD,
      N.E5, HOLD, HOLD, N.D5,  N.Cs5, HOLD, N.A4,  HOLD,
      /* Bars 5-6: Main Theme Soars an Octave Higher (D -> F#m -> G -> A) */
      N.A4,  HOLD, N.D5, HOLD, N.A5, HOLD, HOLD, N.G5,
      N.Fs5, HOLD, N.G5, N.A5, N.B5, HOLD, N.A5, N.G5,
      /* Bars 7-8: Playful Lyrical Turn & Dominant Swell (Bm -> F#m -> G -> A7) */
      N.Fs5, HOLD, HOLD, N.D5,  N.E5, N.Fs5, N.G5, HOLD,
      N.A5,  HOLD, N.G5, N.Fs5, N.E5, HOLD,  HOLD, HOLD,
      /* Bars 9-10: Epic Heroic Climax bVI -> bVII -> I (Bb -> C -> D -> Bm) */
      N.Bb5, HOLD, HOLD, N.A5,  N.G5, HOLD, N.F5, N.G5,
      N.A5,  HOLD, HOLD, N.Fs5, N.D6, HOLD, HOLD, HOLD,
      /* Bars 11-12: Ghibli IV -> iv -> I Resolution (G -> Gm -> D/A -> A7 -> D) */
      N.B5,  HOLD, N.A5, N.G5, N.Bb5, HOLD, N.A5, N.G5,
      N.Fs5, HOLD, N.E5, HOLD, N.D5,  HOLD, HOLD, HOLD,
    ],
    counter: [
      N.Fs4, HOLD, N.A4,  HOLD,  N.D5,  HOLD, HOLD,  N.Cs5,
      N.B4,  HOLD, HOLD,  N.Fs4, N.G4,  HOLD, N.A4,  N.B4,
      N.D5,  HOLD, HOLD,  N.D5,  N.Cs5, N.B4, N.D5,  HOLD,
      N.B4,  HOLD, HOLD,  N.B4,  N.A4,  HOLD, N.E4,  HOLD,

      N.Fs4, HOLD, N.A4,  HOLD,  N.Fs5, HOLD, HOLD,  N.E5,
      N.D5,  HOLD, N.E5,  N.Fs5, N.G5,  HOLD, N.Fs5, N.E5,
      N.D5,  HOLD, HOLD,  N.B4,  N.Cs5, N.D5, N.E5,  HOLD,
      N.Fs5, HOLD, N.E5,  N.D5,  N.Cs5, HOLD, HOLD,  HOLD,

      N.F5,  HOLD, HOLD,  N.F5,  N.E5,  HOLD, N.D5,  N.E5,
      N.Fs5, HOLD, HOLD,  N.D5,  N.A5,  HOLD, HOLD,  HOLD,
      N.G5,  HOLD, N.Fs5, N.D5,  N.G5,  HOLD, N.F5,  N.D5,
      N.D5,  HOLD, N.Cs5, HOLD,  N.A4,  HOLD, HOLD,  HOLD,
    ],
    arp: [
      N.D3,  N.A3,  N.D4,  N.Fs4, N.A4,  N.Fs4, N.D4,  N.A3,
      N.Cs3, N.A3,  N.E4,  N.A4,  N.B3,  N.D4,  N.Fs4, N.B4,
      N.G3,  N.B3,  N.D4,  N.G4,  N.D3,  N.Fs3, N.A3,  N.D4,
      N.E3,  N.G3,  N.B3,  N.E4,  N.A3,  N.Cs4, N.E4,  N.A4,

      N.D3,  N.Fs3, N.A3,  N.D4,  N.Fs3, N.A3,  N.Cs4, N.Fs4,
      N.G3,  N.B3,  N.D4,  N.G4,  N.A3,  N.Cs4, N.E4,  N.A4,
      N.B3,  N.D4,  N.Fs4, N.B4,  N.Fs3, N.A3,  N.Cs4, N.Fs4,
      N.G3,  N.B3,  N.D4,  N.G4,  N.A3,  N.Cs4, N.E4,  N.G4,

      N.Bb3, N.D4,  N.F4,  N.Bb4, N.C4,  N.E4,  N.G4,  N.C5,
      N.D4,  N.Fs4, N.A4,  N.D5,  N.B3,  N.D4,  N.Fs4, N.B4,
      N.G3,  N.B3,  N.D4,  N.G4,  N.G3,  N.Bb3, N.D4,  N.G4,
      N.D3,  N.A3,  N.A3,  N.Cs4, N.D3,  N.Fs3, N.A3,  N.D4,
    ],
    bass: [
      N.D2,  HOLD, HOLD,  HOLD,  N.A2,  HOLD, HOLD,  HOLD,
      N.Cs2, HOLD, HOLD,  HOLD,  N.B2,  HOLD, HOLD,  HOLD,
      N.G2,  HOLD, HOLD,  HOLD,  N.Fs2, HOLD, HOLD,  HOLD,
      N.E2,  HOLD, HOLD,  HOLD,  N.A2,  HOLD, N.E2,  HOLD,

      N.D2,  HOLD, N.A2,  N.D2,  N.Fs2, HOLD, N.Cs3, N.Fs2,
      N.G2,  HOLD, N.D3,  N.G2,  N.A2,  HOLD, N.E3,  N.A2,
      N.B2,  HOLD, N.Fs2, N.B2,  N.Fs2, HOLD, N.Cs3, N.Fs2,
      N.G2,  HOLD, N.D3,  N.G2,  N.A2,  HOLD, N.E2,  N.A2,

      N.Bb2, HOLD, N.F2,  N.Bb2, N.C3,  HOLD, N.G2,  N.C3,
      N.D2,  HOLD, N.A2,  N.D2,  N.B2,  HOLD, N.Fs2, N.B2,
      N.G2,  HOLD, N.D3,  N.G2,  N.G2,  HOLD, N.D3,  N.G2,
      N.A2,  HOLD, N.E3,  N.A2,  N.D2,  HOLD, HOLD,  HOLD,
    ],
    drum: [
      3, 0, 0, 0, 0, 0, 1, 0,  3, 0, 0, 0, 2, 0, 1, 0,
      3, 0, 0, 1, 2, 0, 1, 0,  3, 0, 0, 1, 2, 0, 2, 1,
      3, 0, 1, 0, 2, 0, 1, 3,  3, 0, 1, 0, 2, 0, 3, 2,
      3, 0, 1, 0, 2, 0, 1, 0,  3, 0, 1, 3, 2, 2, 3, 2,
      3, 0, 3, 1, 2, 0, 3, 1,  3, 0, 3, 1, 2, 0, 2, 1,
      3, 0, 1, 0, 2, 0, 1, 0,  3, 0, 2, 0, 3, 0, 0, 0,
    ],
  },
};

function midiToHz(midi: number): number {
  return 440 * Math.pow(2, (midi - 69) / 12);
}

interface AcousticWaveBank {
  flute: PeriodicWave;
  oboe: PeriodicWave;
  clarinet: PeriodicWave;
  strings: PeriodicWave;
  brass: PeriodicWave;
  piano: PeriodicWave;
  harp: PeriodicWave;
  guitar: PeriodicWave;
  celesta: PeriodicWave;
  marimba: PeriodicWave;
  bass: PeriodicWave;
}

export class RetroSynthAudio {
  private ctx: AudioContext | null = null;
  private masterBus: GainNode | null = null;
  private musicBus: GainNode | null = null;
  private reverbSend: GainNode | null = null;
  private waves: AcousticWaveBank | null = null;
  private noiseBuf: AudioBuffer | null = null;

  private muted = false;
  private bgmEnabled = true;
  private bgmSuspended = true;
  private bgmTimer: number | null = null;
  private bgmStep = 0;
  private nextStepTime = 0;
  private lastBassHz = 73.4;
  private currentTrack: BgmTrackId = 'TITLE';
  private guitarDriveCurve: Float32Array<ArrayBuffer> | null = null;

  public isMuted(): boolean {
    return this.muted;
  }

  public isBgmEnabled(): boolean {
    return this.bgmEnabled;
  }

  public setMuted(m: boolean): void {
    this.muted = m;
    if (this.masterBus && this.ctx) {
      this.masterBus.gain.setTargetAtTime(m ? 0.0001 : 0.94, this.ctx.currentTime, 0.03);
    }
    if (m) this.stopBgmLoop();
    else this.startBgmLoop();
  }

  public setBgmEnabled(enabled: boolean): void {
    this.bgmEnabled = enabled;
    if (!enabled) this.stopBgmLoop();
    else if (!this.muted) this.startBgmLoop();
  }

  private buildWave(ctx: AudioContext, harmonics: number[]): PeriodicWave {
    const real = new Float32Array(harmonics.length + 1);
    const imag = new Float32Array(harmonics.length + 1);
    for (let i = 0; i < harmonics.length; i++) {
      imag[i + 1] = harmonics[i];
    }
    return ctx.createPeriodicWave(real, imag, { disableNormalization: false });
  }

  /* Procedurally synthesize a warm 2.1s wooden stereo Concert Hall Impulse Response */
  private createConcertHallIR(ctx: AudioContext): AudioBuffer {
    const sr = ctx.sampleRate;
    const duration = 2.1;
    const len = Math.floor(sr * duration);
    const ir = ctx.createBuffer(2, len, sr);

    const earlyTaps: [number, number, number][] = [
      [0.011, 0.42, 0.28],
      [0.019, 0.26, 0.38],
      [0.029, 0.31, 0.22],
      [0.041, 0.21, 0.29],
      [0.057, 0.24, 0.18],
      [0.076, 0.16, 0.21],
    ];

    let seed = 0x51a7c3d9;
    const rand = () => {
      seed = (Math.imul(seed, 1664525) + 1013904223) | 0;
      return ((seed >>> 16) / 32768) - 1;
    };

    for (let ch = 0; ch < 2; ch++) {
      const data = ir.getChannelData(ch);
      for (const [sec, gL, gR] of earlyTaps) {
        const idx = Math.min(len - 1, Math.floor(sec * sr));
        data[idx] += (ch === 0 ? gL : gR) * (ch === 0 ? 1 : -1);
      }

      /* Smooth frequency-damped diffuse stereo reverb tail (wooden hall air absorption) */
      let lp1 = 0;
      let lp2 = 0;
      const preDelay = Math.floor(0.024 * sr);
      for (let i = preDelay; i < len; i++) {
        const t = (i - preDelay) / (len - preDelay);
        const attack = Math.min(1, (i - preDelay) / (0.04 * sr));
        const env = attack * Math.pow(1 - t, 2.35) * 0.22;
        const n = rand();
        /* Progressively darken tail as reverb ages */
        const coeff = 0.28 - t * 0.18;
        lp1 += coeff * (n - lp1);
        lp2 += (coeff * 0.72) * (lp1 - lp2);
        data[i] += lp2 * env;
      }
    }
    return ir;
  }

  private createCachedNoiseBuffer(ctx: AudioContext): AudioBuffer {
    const sr = ctx.sampleRate;
    const len = Math.floor(sr * 0.6);
    const buf = ctx.createBuffer(1, len, sr);
    const data = buf.getChannelData(0);
    let seed = 0x2468ace1;
    for (let i = 0; i < len; i++) {
      seed = (Math.imul(seed, 1664525) + 1013904223) | 0;
      data[i] = ((seed >>> 16) / 32768) - 1;
    }
    return buf;
  }

  private initAudioGraph(ctx: AudioContext): void {
    const comp = ctx.createDynamicsCompressor();
    comp.threshold.value = -13;
    comp.knee.value = 18;
    comp.ratio.value = 3.2;
    comp.attack.value = 0.012;
    comp.release.value = 0.22;

    /* Warm acoustic mastering EQ: rich wooden body, silky air, tame digital harshness */
    const lowWarm = ctx.createBiquadFilter();
    lowWarm.type = 'lowshelf';
    lowWarm.frequency.value = 160;
    lowWarm.gain.value = 2.2;

    const airSilk = ctx.createBiquadFilter();
    airSilk.type = 'peaking';
    airSilk.frequency.value = 3800;
    airSilk.Q.value = 0.9;
    airSilk.gain.value = 1.4;

    const topSmooth = ctx.createBiquadFilter();
    topSmooth.type = 'lowpass';
    topSmooth.frequency.value = 11500;
    topSmooth.Q.value = 0.6;

    const master = ctx.createGain();
    master.gain.value = this.muted ? 0.0001 : 0.94;

    const musicBus = ctx.createGain();
    musicBus.gain.value = 1.0;

    musicBus.connect(lowWarm);
    lowWarm.connect(airSilk);
    airSilk.connect(topSmooth);
    topSmooth.connect(master);
    master.connect(comp);
    comp.connect(ctx.destination);

    /* True stereo Concert Hall Convolver Reverb Bus */
    const revSend = ctx.createGain();
    revSend.gain.value = BGM_TRACKS[this.currentTrack].orch.reverbWet;

    const revHighPass = ctx.createBiquadFilter();
    revHighPass.type = 'highpass';
    revHighPass.frequency.value = 185; /* Keep hall reverb clear & never muddy */

    const convolver = ctx.createConvolver();
    convolver.buffer = this.createConcertHallIR(ctx);

    const revLowPass = ctx.createBiquadFilter();
    revLowPass.type = 'lowpass';
    revLowPass.frequency.value = 5200;

    revSend.connect(revHighPass);
    revHighPass.connect(convolver);
    convolver.connect(revLowPass);
    revLowPass.connect(musicBus);

    this.waves = {
      flute:    this.buildWave(ctx, [1.0, 0.34, 0.11, 0.04, 0.014, 0.005]),
      oboe:     this.buildWave(ctx, [0.62, 1.0, 0.84, 0.56, 0.38, 0.25, 0.15, 0.08, 0.04]),
      clarinet: this.buildWave(ctx, [1.0, 0.12, 0.68, 0.10, 0.36, 0.06, 0.16, 0.04, 0.06]),
      strings:  this.buildWave(ctx, [1.0, 0.72, 0.55, 0.42, 0.31, 0.23, 0.17, 0.12, 0.085, 0.06, 0.04, 0.025]),
      brass:    this.buildWave(ctx, [0.82, 1.0, 0.88, 0.72, 0.58, 0.44, 0.31, 0.21, 0.13, 0.075, 0.04]),
      piano:    this.buildWave(ctx, [1.0, 0.56, 0.35, 0.22, 0.15, 0.10, 0.068, 0.045, 0.028, 0.016]),
      harp:     this.buildWave(ctx, [1.0, 0.46, 0.24, 0.14, 0.08, 0.042, 0.02]),
      guitar:   this.buildWave(ctx, [1.0, 0.68, 0.42, 0.26, 0.15, 0.09, 0.048, 0.025]),
      celesta:  this.buildWave(ctx, [1.0, 0.26, 0.08, 0.04, 0.015]),
      marimba:  this.buildWave(ctx, [1.0, 0.07, 0.02, 0.28, 0.015]),
      bass:     this.buildWave(ctx, [1.0, 0.54, 0.26, 0.12, 0.055, 0.024]),
    };

    this.noiseBuf = this.createCachedNoiseBuffer(ctx);
    const curve = new Float32Array(256);
    for (let i = 0; i < 256; i++) {
      const x = (i * 2) / 255 - 1;
      const d = x * 5.2;
      curve[i] = Math.tanh(d);
    }
    this.guitarDriveCurve = curve;
    this.masterBus = master;
    this.musicBus = musicBus;
    this.reverbSend = revSend;
  }

  private ensureContext(): AudioContext | null {
    if (!this.ctx && typeof window !== 'undefined') {
      const AudioCtx =
        window.AudioContext ||
        (window as unknown as { webkitAudioContext: typeof AudioContext }).webkitAudioContext;
      if (AudioCtx) {
        const ctx = new AudioCtx();
        this.ctx = ctx;
        this.initAudioGraph(ctx);
        ctx.addEventListener('statechange', () => {
          if (
            this.ctx === ctx &&
            ctx.state === 'running' &&
            !this.muted &&
            this.bgmEnabled &&
            !this.bgmSuspended
          ) {
            this.nextStepTime = ctx.currentTime + 0.03;
            this.startBgmLoop();
          }
        });
      }
    }
    return this.ctx;
  }

  public setBgmSuspended(suspended: boolean): void {
    if (this.bgmSuspended === suspended) return;
    this.bgmSuspended = suspended;
    if (suspended) {
      this.stopBgmLoop();
      return;
    }
    if (!this.muted && this.bgmEnabled) {
      const ctx = this.ensureContext();
      if (ctx) {
        if (ctx.state === 'suspended') {
          ctx.resume().catch(() => {});
        }
        if (ctx.state === 'running') {
          this.nextStepTime = ctx.currentTime + 0.03;
        }
        this.startBgmLoop();
      }
    }
  }

  public playBootChime(stage: 0 | 1): void {
    if (this.muted) return;
    const ctx = this.ensureContext();
    if (!ctx || !this.waves) return;
    if (ctx.state === 'suspended') {
      ctx.resume().catch(() => {});
      return;
    }
    if (ctx.state !== 'running') return;
    const waves = this.waves;
    const t0 = ctx.currentTime + 0.03;

    const chimeNote = (
      midi: number,
      delay: number,
      dur: number,
      vol: number,
      wave: PeriodicWave,
      pan: number
    ) => {
      const start = t0 + delay;
      const osc = ctx.createOscillator();
      osc.setPeriodicWave(wave);
      osc.frequency.setValueAtTime(midiToHz(midi), start);
      const lp = ctx.createBiquadFilter();
      lp.type = 'lowpass';
      lp.frequency.setValueAtTime(4800, start);
      lp.frequency.exponentialRampToValueAtTime(1600, start + dur);
      const out = this.createVoiceOutput(ctx, pan, 0.52);
      out.input.gain.setValueAtTime(0.0001, start);
      out.input.gain.linearRampToValueAtTime(vol, start + 0.018);
      out.input.gain.exponentialRampToValueAtTime(0.0001, start + dur);
      osc.connect(lp);
      lp.connect(out.input);
      osc.start(start);
      osc.stop(start + dur + 0.05);
    };

    if (stage === 0) {
      /* Splash 1: Hearthworks Interactive — Sparkling celesta/harp cascade + warm pad bloom */
      chimeNote(N.F3, 0.0, 1.5, 0.09, waves.strings, -0.15);
      chimeNote(N.C4, 0.04, 1.45, 0.08, waves.strings, 0.15);
      chimeNote(N.F5, 0.0, 0.9, 0.12, waves.celesta, -0.25);
      chimeNote(N.A5, 0.16, 0.95, 0.12, waves.celesta, 0.0);
      chimeNote(N.C6, 0.32, 1.05, 0.13, waves.celesta, 0.25);
      chimeNote(N.F6, 0.5, 1.4, 0.13, waves.celesta, 0.0);
      chimeNote(N.A4, 0.5, 1.25, 0.08, waves.harp, -0.1);
    } else {
      /* Splash 2: Project Hearth — Resonant D-Major Hearth-Ember chord segueing into Title Overture */
      chimeNote(N.D3, 0.0, 1.9, 0.12, waves.strings, -0.2);
      chimeNote(N.A3, 0.06, 1.85, 0.10, waves.strings, 0.2);
      chimeNote(N.D4, 0.04, 1.2, 0.11, waves.harp, -0.3);
      chimeNote(N.Fs4, 0.18, 1.2, 0.11, waves.harp, -0.1);
      chimeNote(N.A4, 0.32, 1.3, 0.12, waves.harp, 0.1);
      chimeNote(N.D5, 0.46, 1.45, 0.13, waves.celesta, 0.25);
      chimeNote(N.Fs5, 0.62, 1.6, 0.13, waves.celesta, -0.1);
      chimeNote(N.A5, 0.78, 1.75, 0.12, waves.celesta, 0.15);
    }
  }

  public unlock(): void {
    const ctx = this.ensureContext();
    if (!ctx) return;
    if (ctx.state === 'suspended') {
      ctx
        .resume()
        .then(() => {
          if (!this.muted && this.bgmEnabled && !this.bgmSuspended && ctx.state === 'running') {
            this.nextStepTime = ctx.currentTime + 0.03;
            this.startBgmLoop();
          }
        })
        .catch(() => {});
    }
    if (!this.muted && this.bgmEnabled && !this.bgmSuspended) {
      this.startBgmLoop();
    }
  }

  public setTrack(want: BgmTrackId): void {
    if (this.currentTrack !== want) {
      this.currentTrack = want;
      this.bgmStep = 0;
      if (this.ctx && this.reverbSend) {
        const wet = BGM_TRACKS[want].orch.reverbWet;
        this.reverbSend.gain.setTargetAtTime(wet, this.ctx.currentTime, 0.18);
      }
      if (this.ctx) {
        this.nextStepTime = this.ctx.currentTime + 0.05;
      }
    }
  }

  public setMusicMode(mode: GameMode, isBossBattle = false): void {
    let want: BgmTrackId = 'ALDERBROOK';
    if (mode === 'BATTLE') {
      want = isBossBattle ? 'BOSS' : 'BATTLE';
    } else if (mode === 'BATTLE_VICTORY') {
      want = 'VICTORY';
    } else if (mode === 'EXPLORE') {
      want = 'HAMLET';
    }
    this.setTrack(want);
  }

  public processQueue(queue: SfxId[]): void {
    if (this.muted || queue.length === 0) return;
    if (!this.ctx || this.ctx.state !== 'running') return;
    for (const sfx of queue) {
      this.playSfx(sfx);
    }
  }

  /* Helper: route a voice cleanly into dry stereo stage + hall reverb bus */
  private createVoiceOutput(
    ctx: AudioContext,
    pan: number,
    revSendLevel: number
  ): { input: GainNode; panner: AudioNode } {
    const gain = ctx.createGain();
    let outNode: AudioNode = gain;
    if (typeof ctx.createStereoPanner === 'function') {
      const panner = ctx.createStereoPanner();
      panner.pan.value = pan;
      gain.connect(panner);
      outNode = panner;
    }
    if (this.musicBus) outNode.connect(this.musicBus);
    if (this.reverbSend && revSendLevel > 0.001) {
      const send = ctx.createGain();
      send.gain.value = revSendLevel;
      outNode.connect(send);
      send.connect(this.reverbSend);
    }
    return { input: gain, panner: outNode };
  }

  /* Brief filtered breath / bow / pluck transient using cached noise buffer */
  private triggerAcousticTransient(
    t0: number,
    centerHz: number,
    q: number,
    dur: number,
    vol: number,
    pan: number,
    revSend: number
  ): void {
    if (!this.ctx || !this.noiseBuf || !this.musicBus) return;
    const src = this.ctx.createBufferSource();
    src.buffer = this.noiseBuf;
    const offset = (t0 * 1.73) % 0.25;

    const bp = this.ctx.createBiquadFilter();
    bp.type = 'bandpass';
    bp.frequency.setValueAtTime(Math.min(7500, Math.max(180, centerHz)), t0);
    bp.Q.value = q;

    const { input: gain } = this.createVoiceOutput(this.ctx, pan, revSend);
    gain.gain.setValueAtTime(0.0001, t0);
    gain.gain.linearRampToValueAtTime(vol, t0 + Math.min(0.008, dur * 0.28));
    gain.gain.exponentialRampToValueAtTime(0.0001, t0 + dur);

    src.connect(bp);
    bp.connect(gain);
    src.start(t0, offset, dur + 0.02);
  }

  /* ==========================================================================
   * INSTRUMENT VOICES — Real Acoustic / Orchestral Timbres
   * ========================================================================== */

  private playWoodwind(
    t0: number,
    hz: number,
    dur: number,
    kind: 'FLUTE' | 'OBOE' | 'CLARINET',
    vel: number,
    pan: number
  ): void {
    if (!this.ctx || !this.waves) return;
    const ctx = this.ctx;
    const osc = ctx.createOscillator();
    osc.setPeriodicWave(
      kind === 'OBOE' ? this.waves.oboe : kind === 'CLARINET' ? this.waves.clarinet : this.waves.flute
    );
    osc.frequency.setValueAtTime(hz, t0);

    /* Subtle natural human pitch glide-in on onset + delayed singing vibrato */
    osc.frequency.setValueAtTime(hz * 0.994, t0);
    osc.frequency.exponentialRampToValueAtTime(hz, t0 + 0.032);

    const vib = ctx.createOscillator();
    const vibGain = ctx.createGain();
    vib.type = 'sine';
    vib.frequency.setValueAtTime(kind === 'OBOE' ? 5.6 : 5.1, t0);
    vibGain.gain.setValueAtTime(0.001, t0);
    const vibStart = t0 + Math.min(0.14, dur * 0.35);
    const vibDepth = kind === 'OBOE' ? hz * 0.0072 : kind === 'CLARINET' ? hz * 0.0038 : hz * 0.0058;
    vibGain.gain.setValueAtTime(0.001, vibStart);
    vibGain.gain.linearRampToValueAtTime(vibDepth, t0 + Math.min(0.38, dur * 0.85));
    vib.connect(vibGain);
    vibGain.connect(osc.frequency);

    /* Woodwind acoustic formant body filter */
    const formant = ctx.createBiquadFilter();
    formant.type = 'peaking';
    formant.frequency.value = kind === 'OBOE' ? 1250 : kind === 'CLARINET' ? 920 : 1650;
    formant.Q.value = kind === 'OBOE' ? 2.4 : 1.1;
    formant.gain.value = kind === 'OBOE' ? 5.5 : 2.0;

    const lp = ctx.createBiquadFilter();
    lp.type = 'lowpass';
    lp.frequency.setValueAtTime(kind === 'OBOE' ? 3200 : kind === 'CLARINET' ? 2400 : 3400, t0);

    const { input: gain } = this.createVoiceOutput(ctx, pan, 0.72);
    const peak = (kind === 'OBOE' ? 0.064 : kind === 'CLARINET' ? 0.068 : 0.082) * vel;
    const atk = Math.min(kind === 'FLUTE' ? 0.055 : 0.038, dur * 0.25);
    const rel = 0.16;

    gain.gain.setValueAtTime(0.0001, t0);
    gain.gain.linearRampToValueAtTime(peak, t0 + atk);
    gain.gain.linearRampToValueAtTime(peak * 0.92, t0 + Math.max(atk + 0.02, dur * 0.65));
    gain.gain.exponentialRampToValueAtTime(0.0001, t0 + dur + rel);

    osc.connect(formant);
    formant.connect(lp);
    lp.connect(gain);

    osc.start(t0);
    vib.start(t0);
    osc.stop(t0 + dur + rel + 0.04);
    vib.stop(t0 + dur + rel + 0.04);

    /* Soft air-chiff breath transient for realistic concert flute */
    if (kind === 'FLUTE') {
      this.triggerAcousticTransient(t0, Math.min(4800, hz * 2.5), 2.8, 0.045, 0.015 * vel, pan, 0.45);
    }
  }

  private playCelestaOrBell(
    t0: number,
    hz: number,
    dur: number,
    mode: 'CELESTA' | 'MUSIC_BOX' | 'FROST_BELL',
    vel: number,
    pan: number
  ): void {
    if (!this.ctx || !this.waves) return;
    const ctx = this.ctx;

    const body = ctx.createOscillator();
    body.setPeriodicWave(this.waves.celesta);
    body.frequency.setValueAtTime(hz, t0);

    const shimmer = ctx.createOscillator();
    shimmer.type = 'sine';
    const ratio = mode === 'MUSIC_BOX' ? 2.985 : mode === 'FROST_BELL' ? 4.008 : 2.756;
    shimmer.frequency.setValueAtTime(hz * ratio, t0);

    const shimGain = ctx.createGain();
    const shimLevel = mode === 'MUSIC_BOX' ? 0.22 : mode === 'FROST_BELL' ? 0.26 : 0.16;
    shimGain.gain.setValueAtTime(shimLevel, t0);
    shimGain.gain.exponentialRampToValueAtTime(0.001, t0 + Math.min(0.32, dur * 0.65 + 0.12));

    const lp = ctx.createBiquadFilter();
    lp.type = 'lowpass';
    lp.frequency.setValueAtTime(mode === 'MUSIC_BOX' ? 4400 : 6200, t0);
    lp.frequency.exponentialRampToValueAtTime(1600, t0 + dur + 0.5);

    const { input: gain } = this.createVoiceOutput(ctx, pan, 0.85);
    const tail = Math.max(mode === 'MUSIC_BOX' ? 0.72 : 0.56, dur * 1.35);
    const peak = (mode === 'MUSIC_BOX' ? 0.068 : 0.074) * vel;

    gain.gain.setValueAtTime(0.0001, t0);
    gain.gain.linearRampToValueAtTime(peak, t0 + 0.006);
    gain.gain.exponentialRampToValueAtTime(peak * 0.34, t0 + tail * 0.38);
    gain.gain.exponentialRampToValueAtTime(0.0001, t0 + tail);

    body.connect(lp);
    shimmer.connect(shimGain);
    shimGain.connect(lp);
    lp.connect(gain);

    body.start(t0);
    shimmer.start(t0);
    body.stop(t0 + tail + 0.04);
    shimmer.stop(t0 + tail + 0.04);

    /* Delicate felt-mallet strike click */
    this.triggerAcousticTransient(t0, Math.min(5800, hz * 3.2), 3.2, 0.016, 0.014 * vel, pan, 0.3);
  }

  private playMarimba(t0: number, hz: number, dur: number, vel: number, pan: number): void {
    if (!this.ctx || !this.waves) return;
    const ctx = this.ctx;

    const bar = ctx.createOscillator();
    bar.setPeriodicWave(this.waves.marimba);
    bar.frequency.setValueAtTime(hz, t0);

    const lp = ctx.createBiquadFilter();
    lp.type = 'lowpass';
    lp.frequency.setValueAtTime(Math.min(5200, hz * 5.2), t0);
    lp.frequency.exponentialRampToValueAtTime(Math.max(480, hz * 1.6), t0 + Math.min(0.28, dur + 0.14));

    const { input: gain } = this.createVoiceOutput(ctx, pan, 0.52);
    const tail = Math.max(0.34, Math.min(0.68, dur * 1.15));
    const peak = 0.088 * vel;

    gain.gain.setValueAtTime(0.0001, t0);
    gain.gain.linearRampToValueAtTime(peak, t0 + 0.005);
    gain.gain.exponentialRampToValueAtTime(0.0001, t0 + tail);

    bar.connect(lp);
    lp.connect(gain);

    bar.start(t0);
    bar.stop(t0 + tail + 0.03);

    /* Warm rosewood mallet knock */
    this.triggerAcousticTransient(t0, Math.min(3400, hz * 2.2), 2.5, 0.015, 0.022 * vel, pan, 0.25);
  }

  private playStringEnsemble(
    t0: number,
    hz: number,
    dur: number,
    vel: number,
    pan: number,
    brightnessHz: number,
    attackSec = 0.075,
    soloLead = false
  ): void {
    if (!this.ctx || !this.waves) return;
    const ctx = this.ctx;

    /* 3-voice detuned orchestral string chorus (Violins I / II / Violas) */
    const detunes = soloLead ? [-3.5, 0, 3.5] : [-6.5, 0, 6.5];
    const body = ctx.createBiquadFilter();
    body.type = 'peaking';
    body.frequency.value = 460; /* Warm wooden violin/cello body resonance */
    body.Q.value = 1.0;
    body.gain.value = 3.6;

    const lp = ctx.createBiquadFilter();
    lp.type = 'lowpass';
    lp.frequency.setValueAtTime(brightnessHz * 0.72, t0);
    lp.frequency.linearRampToValueAtTime(brightnessHz, t0 + Math.min(0.12, dur * 0.4));
    lp.frequency.linearRampToValueAtTime(brightnessHz * 0.8, t0 + dur + 0.16);

    const { input: gain } = this.createVoiceOutput(ctx, pan, soloLead ? 0.74 : 0.88);
    const peak = (soloLead ? 0.052 : 0.032) * vel;
    const atk = Math.min(attackSec, dur * 0.42);
    const rel = soloLead ? 0.18 : 0.34;

    gain.gain.setValueAtTime(0.0001, t0);
    gain.gain.linearRampToValueAtTime(peak, t0 + atk);
    gain.gain.setValueAtTime(peak * 0.9, t0 + Math.max(atk, dur * 0.78));
    gain.gain.exponentialRampToValueAtTime(0.0001, t0 + dur + rel);

    const vib = ctx.createOscillator();
    const vibGain = ctx.createGain();
    vib.type = 'sine';
    vib.frequency.value = soloLead ? 5.5 : 4.8;
    vibGain.gain.setValueAtTime(0.001, t0);
    vibGain.gain.linearRampToValueAtTime(hz * (soloLead ? 0.0055 : 0.0032), t0 + Math.min(0.28, dur * 0.7));
    vib.connect(vibGain);

    for (let i = 0; i < detunes.length; i++) {
      const osc = ctx.createOscillator();
      osc.setPeriodicWave(this.waves.strings);
      osc.frequency.setValueAtTime(hz, t0);
      osc.detune.setValueAtTime(detunes[i], t0);
      if (i === 1) vibGain.connect(osc.frequency);
      osc.connect(body);
      osc.start(t0);
      osc.stop(t0 + dur + rel + 0.05);
    }

    body.connect(lp);
    lp.connect(gain);
    vib.start(t0);
    vib.stop(t0 + dur + rel + 0.05);
  }

  private playOrchestralBrass(
    t0: number,
    hz: number,
    dur: number,
    vel: number,
    pan: number,
    bright: boolean
  ): void {
    if (!this.ctx || !this.waves) return;
    const ctx = this.ctx;

    /* Dual unison French horn / trumpet ensemble with classic acoustic brass filter bloom */
    const lp = ctx.createBiquadFilter();
    lp.type = 'lowpass';
    lp.Q.value = 1.4;
    const startCut = bright ? 950 : 620;
    const peakCut = bright ? 3600 : 2300;
    const holdCut = bright ? 2250 : 1550;
    lp.frequency.setValueAtTime(startCut, t0);
    lp.frequency.exponentialRampToValueAtTime(peakCut, t0 + Math.min(0.055, dur * 0.3));
    lp.frequency.exponentialRampToValueAtTime(holdCut, t0 + Math.max(0.09, dur * 0.85));

    const { input: gain } = this.createVoiceOutput(ctx, pan, 0.65);
    const peak = (bright ? 0.058 : 0.064) * vel;
    const atk = Math.min(0.032, dur * 0.22);
    const rel = 0.14;

    gain.gain.setValueAtTime(0.0001, t0);
    gain.gain.linearRampToValueAtTime(peak, t0 + atk);
    gain.gain.linearRampToValueAtTime(peak * 0.84, t0 + Math.max(atk + 0.02, dur * 0.75));
    gain.gain.exponentialRampToValueAtTime(0.0001, t0 + dur + rel);

    const detunes = [-4.0, 4.0];
    for (const d of detunes) {
      const osc = ctx.createOscillator();
      osc.setPeriodicWave(this.waves.brass);
      osc.frequency.setValueAtTime(hz, t0);
      osc.detune.setValueAtTime(d, t0);
      osc.connect(lp);
      osc.start(t0);
      osc.stop(t0 + dur + rel + 0.04);
    }

    lp.connect(gain);
  }

  private playRockGuitar(
    t0: number,
    hz: number,
    dur: number,
    vel: number,
    pan: number
  ): void {
    if (!this.ctx || !this.waves) return;
    const ctx = this.ctx;

    /* Dual detuned electric guitar pickups -> tube overdrive -> 4x12 cab EQ */
    const shaper = ctx.createWaveShaper();
    if (this.guitarDriveCurve) {
      shaper.curve = this.guitarDriveCurve;
    }
    shaper.oversample = '2x';

    const cabMid = ctx.createBiquadFilter();
    cabMid.type = 'peaking';
    cabMid.frequency.value = 1480;
    cabMid.Q.value = 1.25;
    cabMid.gain.value = 5.2;

    const cabLp = ctx.createBiquadFilter();
    cabLp.type = 'lowpass';
    cabLp.Q.value = 1.1;
    cabLp.frequency.setValueAtTime(4200, t0);
    cabLp.frequency.exponentialRampToValueAtTime(2850, t0 + Math.max(0.12, dur));

    const { input: gain } = this.createVoiceOutput(ctx, pan, 0.56);
    const peak = 0.056 * vel;
    const atk = 0.006;
    const rel = 0.14;

    gain.gain.setValueAtTime(0.0001, t0);
    gain.gain.linearRampToValueAtTime(peak, t0 + atk);
    gain.gain.setValueAtTime(peak * 0.88, t0 + Math.max(atk + 0.02, dur * 0.84));
    gain.gain.exponentialRampToValueAtTime(0.0001, t0 + dur + rel);

    const vib = ctx.createOscillator();
    const vibGain = ctx.createGain();
    vib.type = 'sine';
    vib.frequency.value = 6.0;
    vibGain.gain.setValueAtTime(0.001, t0);
    vibGain.gain.linearRampToValueAtTime(hz * 0.0075, t0 + Math.min(0.22, dur * 0.65));
    vib.connect(vibGain);

    const detunes = [-6.5, 6.5];
    for (let i = 0; i < detunes.length; i++) {
      const osc = ctx.createOscillator();
      osc.type = 'sawtooth';
      osc.frequency.setValueAtTime(hz, t0);
      osc.detune.setValueAtTime(detunes[i], t0);
      vibGain.connect(osc.frequency);
      osc.connect(shaper);
      osc.start(t0);
      osc.stop(t0 + dur + rel + 0.04);
    }

    /* Subtle power-fifth grit an octave below for authentic 90s JRPG boss-rock weight */
    const fifth = ctx.createOscillator();
    const fifthGain = ctx.createGain();
    fifth.type = 'sawtooth';
    fifth.frequency.setValueAtTime(hz * 0.74915, t0); /* lower 4th = inverted power-5th */
    fifthGain.gain.value = 0.24;
    fifth.connect(fifthGain);
    fifthGain.connect(shaper);
    fifth.start(t0);
    fifth.stop(t0 + dur + rel + 0.04);

    shaper.connect(cabMid);
    cabMid.connect(cabLp);
    cabLp.connect(gain);

    vib.start(t0);
    vib.stop(t0 + dur + rel + 0.04);

    /* Crisp guitar pick attack */
    this.triggerAcousticTransient(t0, 3100, 1.8, 0.014, 0.015 * vel, pan, 0.2);
  }

  private playPianoOrHarp(
    t0: number,
    hz: number,
    dur: number,
    kind: ArpInstrument,
    vel: number,
    pan: number
  ): void {
    if (!this.ctx || !this.waves) return;
    const ctx = this.ctx;

    const isPiano = kind === 'PIANO_HARP' || kind === 'STACCATO_PIANO';
    const isGuitar = kind === 'GUITAR';
    const isEp = kind === 'EP_HARP';

    const osc1 = ctx.createOscillator();
    osc1.setPeriodicWave(
      isPiano ? this.waves.piano : isGuitar ? this.waves.guitar : isEp ? this.waves.celesta : this.waves.harp
    );
    osc1.frequency.setValueAtTime(hz, t0);

    const osc2 = ctx.createOscillator();
    osc2.setPeriodicWave(isPiano ? this.waves.piano : this.waves.harp);
    osc2.frequency.setValueAtTime(isEp ? hz * 2 : hz, t0);
    osc2.detune.setValueAtTime(isPiano ? 2.4 : 1.5, t0);

    const g2 = ctx.createGain();
    g2.gain.value = isEp ? 0.22 : isPiano ? 0.55 : 0.35;

    const lp = ctx.createBiquadFilter();
    lp.type = 'lowpass';
    const brightStart = kind === 'STACCATO_PIANO' ? 3600 : isGuitar ? 2800 : isPiano ? 3200 : 2500;
    const warmEnd = kind === 'STACCATO_PIANO' ? 750 : 540;
    const tail = kind === 'STACCATO_PIANO' ? Math.max(0.24, dur * 1.15) : Math.max(0.46, dur * 1.75);

    lp.frequency.setValueAtTime(brightStart, t0);
    lp.frequency.exponentialRampToValueAtTime(warmEnd, t0 + tail);

    const { input: gain } = this.createVoiceOutput(ctx, pan, kind === 'STACCATO_PIANO' ? 0.42 : 0.72);
    const peak = (kind === 'STACCATO_PIANO' ? 0.044 : isGuitar ? 0.052 : 0.050) * vel;

    gain.gain.setValueAtTime(0.0001, t0);
    gain.gain.linearRampToValueAtTime(peak, t0 + 0.005);
    gain.gain.exponentialRampToValueAtTime(peak * 0.38, t0 + tail * 0.32);
    gain.gain.exponentialRampToValueAtTime(0.0001, t0 + tail);

    osc1.connect(lp);
    osc2.connect(g2);
    g2.connect(lp);
    lp.connect(gain);

    osc1.start(t0);
    osc2.start(t0);
    osc1.stop(t0 + tail + 0.03);
    osc2.stop(t0 + tail + 0.03);

    /* Crisp fingernail pluck or felt hammer thump */
    this.triggerAcousticTransient(
      t0,
      isPiano ? 1800 : 2900,
      2.0,
      0.014,
      (isPiano ? 0.011 : 0.013) * vel,
      pan,
      0.2
    );
  }

  private playBassVoice(
    t0: number,
    hz: number,
    dur: number,
    kind: BassInstrument,
    vel: number
  ): void {
    if (!this.ctx || !this.waves) return;
    const ctx = this.ctx;

    const osc = ctx.createOscillator();
    osc.setPeriodicWave(
      kind === 'ORCH_LOW_BRASS' ? this.waves.brass : kind === 'BOWED_CONTRABASS' ? this.waves.strings : this.waves.bass
    );
    osc.frequency.setValueAtTime(hz, t0);

    const sub = ctx.createOscillator();
    sub.type = 'sine';
    sub.frequency.setValueAtTime(hz, t0);

    const subGain = ctx.createGain();
    subGain.gain.value = 0.55;

    const body = ctx.createBiquadFilter();
    body.type = 'peaking';
    body.frequency.value = 135;
    body.Q.value = 1.0;
    body.gain.value = 3.0;

    const lp = ctx.createBiquadFilter();
    lp.type = 'lowpass';
    const startCut = kind === 'ORCH_LOW_BRASS' ? 880 : kind === 'PIZZ_BASS' ? 760 : 540;
    const endCut = kind === 'ORCH_LOW_BRASS' ? 420 : 280;
    lp.frequency.setValueAtTime(startCut, t0);
    lp.frequency.exponentialRampToValueAtTime(endCut, t0 + Math.max(0.18, dur));

    const { input: gain } = this.createVoiceOutput(ctx, 0.0, kind === 'BOWED_CONTRABASS' ? 0.42 : 0.22);
    const isPizz = kind === 'PIZZ_BASS';
    const tail = isPizz ? Math.min(0.45, dur * 1.1) : dur + 0.16;
    const atk = isPizz ? 0.008 : kind === 'ORCH_LOW_BRASS' ? 0.018 : 0.048;
    const peak = (kind === 'ORCH_LOW_BRASS' ? 0.088 : 0.082) * vel;

    gain.gain.setValueAtTime(0.0001, t0);
    gain.gain.linearRampToValueAtTime(peak, t0 + atk);
    gain.gain.exponentialRampToValueAtTime(0.0001, t0 + tail);

    osc.connect(body);
    sub.connect(subGain);
    subGain.connect(body);
    body.connect(lp);
    lp.connect(gain);

    osc.start(t0);
    sub.start(t0);
    osc.stop(t0 + tail + 0.04);
    sub.stop(t0 + tail + 0.04);
  }

  /* ==========================================================================
   * ACOUSTIC ORCHESTRAL & WORLD PERCUSSION (No harsh 8-bit white-noise clicks!)
   * ========================================================================== */
  private playPercussion(t0: number, drum: number, kit: DrumKit, vel: number): void {
    if (!this.ctx || !this.musicBus || kit === 'NONE') return;
    const ctx = this.ctx;

    if (kit === 'VORTEX_WIND') {
      if (drum === 3) {
        /* Deep spatial warp pulse + rising sub-whoosh */
        const baseHz = Math.max(58, Math.min(115, this.lastBassHz));
        const osc = ctx.createOscillator();
        osc.type = 'sine';
        osc.frequency.setValueAtTime(baseHz * 1.35, t0);
        osc.frequency.exponentialRampToValueAtTime(baseHz * 0.85, t0 + 0.16);
        const { input: g } = this.createVoiceOutput(ctx, 0, 0.55);
        g.gain.setValueAtTime(0.0001, t0);
        g.gain.linearRampToValueAtTime(0.085 * vel, t0 + 0.015);
        g.gain.exponentialRampToValueAtTime(0.0001, t0 + 0.2);
        osc.connect(g);
        osc.start(t0);
        osc.stop(t0 + 0.22);
      }
      if (this.noiseBuf) {
        const src = ctx.createBufferSource();
        src.buffer = this.noiseBuf;
        const bp = ctx.createBiquadFilter();
        bp.type = 'bandpass';
        bp.Q.value = drum === 2 ? 3.2 : 2.2;
        const fStart = drum === 2 ? 340 : drum === 3 ? 210 : 1400;
        const fEnd   = drum === 2 ? 2100 : drum === 3 ? 820 : 2800;
        const dur    = drum === 2 ? 0.24 : drum === 3 ? 0.18 : 0.12;
        bp.frequency.setValueAtTime(fStart, t0);
        bp.frequency.exponentialRampToValueAtTime(fEnd, t0 + dur * 0.65);
        bp.frequency.exponentialRampToValueAtTime(fStart * 1.2, t0 + dur);
        const pan = drum === 2 ? ((this.bgmStep & 4) ? -0.35 : 0.35) : ((this.bgmStep & 2) ? 0.22 : -0.22);
        const { input: ng } = this.createVoiceOutput(ctx, pan, 0.7);
        const peak = (drum === 2 ? 0.048 : drum === 3 ? 0.036 : 0.018) * vel;
        ng.gain.setValueAtTime(0.0001, t0);
        ng.gain.linearRampToValueAtTime(peak, t0 + dur * 0.35);
        ng.gain.exponentialRampToValueAtTime(0.0001, t0 + dur);
        src.connect(bp);
        bp.connect(ng);
        src.start(t0, (t0 * 2.13) % 0.35, dur + 0.03);
      }
      return;
    }

    if (drum === 3) {
      /* Tuned Orchestral Timpani or Warm Acoustic Frame/Hand Drum */
      const isEpic = kit === 'ORCH_EPIC';
      const isWorld = kit === 'WORLD_HAND' || kit === 'WOOD_FOLK';
      const baseHz = isWorld
        ? (kit === 'WORLD_HAND' ? 112 : 98)
        : Math.max(65, Math.min(138, this.lastBassHz));

      const osc = ctx.createOscillator();
      osc.type = 'sine';
      osc.frequency.setValueAtTime(baseHz * 1.48, t0);
      osc.frequency.exponentialRampToValueAtTime(baseHz, t0 + 0.048);

      const overtone = ctx.createOscillator();
      overtone.type = 'triangle';
      overtone.frequency.setValueAtTime(baseHz * 1.505, t0); /* Timpani kettle 5th overtone */
      const otGain = ctx.createGain();
      otGain.gain.value = 0.24;

      const lp = ctx.createBiquadFilter();
      lp.type = 'lowpass';
      lp.frequency.setValueAtTime(isEpic ? 520 : 360, t0);

      const { input: gain } = this.createVoiceOutput(ctx, -0.06, kit === 'CAVERN' ? 0.72 : 0.44);
      const decay = isEpic ? 0.28 : kit === 'CAVERN' ? 0.36 : 0.19;
      const peak = (isEpic ? 0.105 : isWorld ? 0.068 : 0.056) * vel;

      gain.gain.setValueAtTime(0.0001, t0);
      gain.gain.linearRampToValueAtTime(peak, t0 + 0.006);
      gain.gain.exponentialRampToValueAtTime(0.0001, t0 + decay);

      osc.connect(lp);
      overtone.connect(otGain);
      otGain.connect(lp);
      lp.connect(gain);

      osc.start(t0);
      overtone.start(t0);
      osc.stop(t0 + decay + 0.03);
      overtone.stop(t0 + decay + 0.03);

      /* Felt mallet thud */
      this.triggerAcousticTransient(t0, 420, 1.4, 0.025, peak * 0.24, -0.06, 0.2);
      return;
    }

    if (drum === 2) {
      /* Concert Snare (wood shell + snare wire) OR Darbuka/Woodblock rim */
      if (kit === 'WORLD_HAND' || kit === 'WOOD_FOLK') {
        const osc = ctx.createOscillator();
        osc.type = 'triangle';
        const toneHz = kit === 'WORLD_HAND' ? 320 : 540;
        osc.frequency.setValueAtTime(toneHz * 1.18, t0);
        osc.frequency.exponentialRampToValueAtTime(toneHz, t0 + 0.028);

        const { input: gain } = this.createVoiceOutput(ctx, 0.14, 0.35);
        const peak = 0.048 * vel;
        gain.gain.setValueAtTime(0.0001, t0);
        gain.gain.linearRampToValueAtTime(peak, t0 + 0.003);
        gain.gain.exponentialRampToValueAtTime(0.0001, t0 + 0.075);

        osc.connect(gain);
        osc.start(t0);
        osc.stop(t0 + 0.09);
        this.triggerAcousticTransient(t0, 2200, 2.2, 0.038, 0.016 * vel, 0.14, 0.25);
        return;
      }

      const isEpic = kit === 'ORCH_EPIC';
      const shell = ctx.createOscillator();
      shell.type = 'triangle';
      shell.frequency.setValueAtTime(215, t0);
      shell.frequency.exponentialRampToValueAtTime(148, t0 + 0.045);

      const { input: sGain } = this.createVoiceOutput(ctx, 0.12, 0.45);
      const sPeak = (isEpic ? 0.056 : 0.028) * vel;
      sGain.gain.setValueAtTime(0.0001, t0);
      sGain.gain.linearRampToValueAtTime(sPeak, t0 + 0.003);
      sGain.gain.exponentialRampToValueAtTime(0.0001, t0 + 0.085);

      shell.connect(sGain);
      shell.start(t0);
      shell.stop(t0 + 0.1);

      /* Taut concert snare wire rattle */
      this.triggerAcousticTransient(
        t0,
        isEpic ? 2700 : 2100,
        1.2,
        isEpic ? 0.11 : 0.075,
        (isEpic ? 0.042 : 0.018) * vel,
        0.12,
        0.52
      );
      return;
    }

    if (drum === 1) {
      /* Sleigh bells (Frost), Warm Shaker (World/Folk), or Silky Brushed Cymbal */
      if (kit === 'SLEIGH_SOFT') {
        const bellFreqs = [2793, 3520, 4434];
        for (let i = 0; i < bellFreqs.length; i++) {
          const osc = ctx.createOscillator();
          osc.type = 'sine';
          osc.frequency.setValueAtTime(bellFreqs[i], t0 + i * 0.005);
          const { input: g } = this.createVoiceOutput(ctx, 0.22 - i * 0.12, 0.65);
          g.gain.setValueAtTime(0.0001, t0 + i * 0.005);
          g.gain.linearRampToValueAtTime(0.009 * vel, t0 + i * 0.005 + 0.005);
          g.gain.exponentialRampToValueAtTime(0.0001, t0 + i * 0.005 + 0.11);
          osc.connect(g);
          osc.start(t0 + i * 0.005);
          osc.stop(t0 + i * 0.005 + 0.13);
        }
        return;
      }

      const isEpic = kit === 'ORCH_EPIC';
      this.triggerAcousticTransient(
        t0,
        kit === 'WORLD_HAND' ? 4600 : 5400,
        kit === 'WORLD_HAND' ? 2.6 : 1.8,
        kit === 'WORLD_HAND' ? 0.042 : isEpic ? 0.055 : 0.068,
        (isEpic ? 0.018 : 0.011) * vel,
        0.18,
        0.48
      );
    }
  }

  /* Dispatch lead instrument ensemble for the current track */
  private playLeadEnsemble(t0: number, hz: number, dur: number, inst: LeadInstrument, vel: number): void {
    switch (inst) {
      case 'FLUTE':
        this.playWoodwind(t0, hz, dur, 'FLUTE', vel, -0.14);
        break;
      case 'OBOE':
        this.playWoodwind(t0, hz, dur, 'OBOE', vel, -0.12);
        break;
      case 'CELESTA_FLUTE':
        this.playCelestaOrBell(t0, hz, dur, 'CELESTA', vel * 0.72, 0.16);
        this.playWoodwind(t0, hz, dur, 'FLUTE', vel * 0.78, -0.16);
        break;
      case 'EERIE_BOX':
        this.playCelestaOrBell(t0, hz, dur, 'MUSIC_BOX', vel * 0.85, 0.12);
        if (dur >= 0.4) {
          this.playWoodwind(t0, hz * 0.5, dur, 'OBOE', vel * 0.34, -0.22);
        }
        break;
      case 'LULLABY_CELESTA':
        this.playCelestaOrBell(t0, hz, dur, 'CELESTA', vel * 0.65, 0.14);
        this.playWoodwind(t0, hz, dur, 'FLUTE', vel * 0.68, -0.14);
        break;
      case 'CLARINET_CELESTA':
        this.playWoodwind(t0, hz, dur, 'CLARINET', vel * 0.85, -0.12);
        this.playCelestaOrBell(t0, hz * 2, dur * 0.7, 'CELESTA', vel * 0.24, 0.22);
        break;
      case 'HORN_STRINGS':
        this.playOrchestralBrass(t0, hz, dur, vel * 0.85, -0.18, false);
        this.playStringEnsemble(t0, hz, dur, vel * 0.75, 0.18, 2200, 0.055, true);
        break;
      case 'HEROIC_VIOLIN_BRASS':
        /* Lush Solo Violin + Heroic French Horn blend — replaces raw 8-bit battle square wave! */
        this.playStringEnsemble(t0, hz, dur, vel * 0.96, -0.18, 2900, 0.028, true);
        this.playOrchestralBrass(t0, hz * 0.5, dur, vel * 0.54, 0.2, true);
        break;
      case 'BOSS_BRASS':
        /* Dramatic full orchestral brass + dark violin lead */
        this.playOrchestralBrass(t0, hz, dur, vel * 0.92, -0.16, true);
        this.playStringEnsemble(t0, hz, dur, vel * 0.68, 0.2, 2600, 0.025, true);
        break;
      case 'VICTORY_BRASS':
        this.playOrchestralBrass(t0, hz, dur, vel * 0.82, -0.12, true);
        this.playCelestaOrBell(t0, hz, dur, 'CELESTA', vel * 0.45, 0.2);
        break;
      case 'MARIMBA_FLUTE':
        this.playMarimba(t0, hz, dur, vel * 0.86, 0.16);
        this.playWoodwind(t0, hz, dur, 'FLUTE', vel * 0.54, -0.18);
        break;
      case 'PAN_FLUTE_MARIMBA':
        this.playWoodwind(t0, hz, dur, 'FLUTE', vel * 0.82, -0.14);
        this.playMarimba(t0, hz, dur * 0.8, vel * 0.55, 0.18);
        break;
      case 'FROST_CELESTA':
        this.playCelestaOrBell(t0, hz, dur, 'FROST_BELL', vel * 0.86, 0.1);
        this.playStringEnsemble(t0, hz * 0.5, dur, vel * 0.36, -0.22, 1800, 0.09, false);
        break;
      case 'GLASS_PIANO':
        this.playPianoOrHarp(t0, hz, dur, 'PIANO_HARP', vel * 0.92, -0.1);
        this.playCelestaOrBell(t0, hz, dur, 'CELESTA', vel * 0.42, 0.18);
        break;
      case 'ROCK_GUITAR':
        this.playRockGuitar(t0, hz, dur, vel * 1.0, -0.1);
        break;
    }
  }

  /* Automatically voice a warm orchestral string bed from the track's own chord notes */
  private playAutoChordPad(t0: number, track: BgmTrackData, idx: number, stepSec: number): void {
    const span = track.orch.meterSteps === 6 ? 6 : 4;
    if (idx % span !== 0) return;

    /* Collect up to 2 distinct harmonic chord tones from the upcoming bar's arp notes */
    const chordNotes: number[] = [];
    for (let k = 0; k < span; k++) {
      const n = track.arp[(idx + k) % track.arp.length];
      if (n !== REST && n !== HOLD) {
        let voiced = n;
        while (voiced > 69) voiced -= 12;
        while (voiced < 52) voiced += 12;
        if (!chordNotes.includes(voiced)) {
          chordNotes.push(voiced);
          if (chordNotes.length >= 2) break;
        }
      }
    }

    const padDur = stepSec * span * 0.94;
    const cut = track.orch.padDark ? 1150 : 1550;
    const vel = track.orch.padDark ? 0.62 : 0.56;
    for (let i = 0; i < chordNotes.length; i++) {
      const pan = i === 0 ? -0.34 : 0.34;
      this.playStringEnsemble(t0, midiToHz(chordNotes[i]), padDur, vel, pan, cut, 0.12, false);
    }
  }

  private scheduleBgmStep(t0: number): void {
    if (this.muted || !this.bgmEnabled || !this.ctx || this.ctx.state !== 'running') return;

    const cur = BGM_TRACKS[this.currentTrack];
    const stepSec = cur.stepMs / 1000;
    const idx = this.bgmStep % cur.lead.length;
    const meter = cur.orch.meterSteps;
    const beatPos = idx % meter;

    /* Gentle natural orchestral phrasing dynamics (downbeat warmth, smooth ripple) */
    const beatVel = beatPos === 0 ? 1.0 : beatPos === Math.floor(meter / 2) ? 0.91 : 0.83;

    /* Track current bass root for tuned orchestral timpani */
    const bassNote = cur.bass[idx];
    if (bassNote !== REST && bassNote !== HOLD) {
      const bassHz = midiToHz(bassNote);
      this.lastBassHz = bassHz;
      const dur = Math.min(1.8, this.countHold(cur.bass, idx) * stepSec * 0.95);
      this.playBassVoice(t0, bassHz, dur, cur.orch.bassInst, beatVel);
    }

    /* Lead melody ensemble */
    const leadNote = cur.lead[idx];
    if (leadNote !== REST && leadNote !== HOLD) {
      const holdSteps = this.countHold(cur.lead, idx);
      const dur = Math.min(1.9, holdSteps * stepSec * 0.96);
      const exprVel = holdSteps >= 2 ? Math.min(1.06, beatVel + 0.08) : beatVel;
      this.playLeadEnsemble(t0, midiToHz(leadNote), dur, cur.orch.leadInst, exprVel);
    }

    /* Explicit orchestral string counter-melody OR automatic warm harmonic string bed */
    if (cur.counter) {
      const cNote = cur.counter[idx];
      if (cNote !== REST && cNote !== HOLD) {
        const dur = Math.min(1.9, this.countHold(cur.counter, idx) * stepSec * 0.96);
        this.playStringEnsemble(
          t0,
          midiToHz(cNote),
          dur,
          beatVel * 0.95,
          -0.28,
          cur.orch.padDark ? 1200 : 1650,
          0.085,
          false
        );
      }
    } else if (cur.orch.autoPad) {
      this.playAutoChordPad(t0, cur, idx, stepSec);
    }

    /* Plucked harp / piano / nylon guitar arpeggio (panned gracefully right) */
    const arpNote = cur.arp[idx];
    if (arpNote !== REST && arpNote !== HOLD) {
      const arpVel = beatPos === 0 ? 0.96 : 0.78 + ((idx % 3) * 0.05);
      this.playPianoOrHarp(t0, midiToHz(arpNote), stepSec * 0.98, cur.orch.arpInst, arpVel, 0.26);
    }

    /* Acoustic orchestral / world percussion */
    const drum = cur.drum[idx];
    if (drum > 0) {
      this.playPercussion(t0, drum, cur.orch.drumKit, beatVel);
    }

    this.bgmStep++;
  }

  /* ==========================================================================
   * GAMEPLAY SFX SYNTHESIZER (Warm acoustic polish, zero GC allocation)
   * ========================================================================== */
  private tone(
    freq: number,
    endFreq: number,
    dur: number,
    type: OscillatorType,
    vol: number,
    delay = 0
  ): void {
    if (!this.ctx || !this.masterBus || this.muted) return;
    const t0 = this.ctx.currentTime + delay;
    const osc = this.ctx.createOscillator();
    const gain = this.ctx.createGain();
    const filter = this.ctx.createBiquadFilter();

    osc.type = type;
    osc.frequency.setValueAtTime(Math.max(40, freq), t0);
    if (endFreq !== freq) {
      osc.frequency.exponentialRampToValueAtTime(Math.max(40, endFreq), t0 + dur);
    }

    filter.type = 'lowpass';
    filter.frequency.setValueAtTime(type === 'square' || type === 'sawtooth' ? 2200 : 4800, t0);

    gain.gain.setValueAtTime(0.0001, t0);
    gain.gain.linearRampToValueAtTime(vol, t0 + 0.008);
    gain.gain.exponentialRampToValueAtTime(0.0001, t0 + dur);

    osc.connect(filter);
    filter.connect(gain);
    gain.connect(this.masterBus);

    osc.start(t0);
    osc.stop(t0 + dur + 0.02);
  }

  private noiseBurst(dur: number, cutoff: number, vol: number, delay = 0): void {
    if (!this.ctx || !this.masterBus || !this.noiseBuf || this.muted) return;
    const t0 = this.ctx.currentTime + delay;
    const src = this.ctx.createBufferSource();
    src.buffer = this.noiseBuf;

    const filter = this.ctx.createBiquadFilter();
    filter.type = 'bandpass';
    filter.frequency.setValueAtTime(cutoff, t0);

    const gain = this.ctx.createGain();
    gain.gain.setValueAtTime(vol, t0);
    gain.gain.exponentialRampToValueAtTime(0.0001, t0 + dur);

    src.connect(filter);
    filter.connect(gain);
    gain.connect(this.masterBus);

    src.start(t0, (t0 * 1.37) % 0.2, dur + 0.02);
  }

  private playSfx(sfx: SfxId): void {
    switch (sfx) {
      case SfxId.STEP:
        this.tone(130, 82, 0.045, 'triangle', 0.06);
        break;
      case SfxId.DASH:
        this.noiseBurst(0.06, 950, 0.05);
        this.tone(190, 110, 0.05, 'triangle', 0.07);
        break;
      case SfxId.GRASS_RUSTLE:
        this.noiseBurst(0.075, 2100, 0.055);
        break;
      case SfxId.WATER_SPLASH:
        this.noiseBurst(0.09, 1500, 0.06);
        this.tone(420, 680, 0.06, 'sine', 0.05);
        break;
      case SfxId.CURSOR:
        this.tone(540, 660, 0.045, 'triangle', 0.075);
        break;
      case SfxId.CONFIRM:
        this.tone(523, 784, 0.075, 'triangle', 0.09);
        this.tone(784, 1046, 0.08, 'sine', 0.065, 0.045);
        break;
      case SfxId.CANCEL:
        this.tone(330, 210, 0.09, 'triangle', 0.085);
        break;
      case SfxId.TEXT_HERO:
        this.tone(440, 460, 0.028, 'triangle', 0.042);
        break;
      case SfxId.TEXT_PIP:
        this.tone(720, 790, 0.032, 'sine', 0.048);
        break;
      case SfxId.TEXT_ELDER:
        this.tone(260, 240, 0.032, 'triangle', 0.045);
        break;
      case SfxId.EMOTE:
        this.tone(587, 880, 0.09, 'triangle', 0.09);
        break;
      case SfxId.ENEMY_ALERT:
        this.tone(620, 920, 0.08, 'triangle', 0.08);
        this.tone(920, 1180, 0.1, 'sine', 0.07, 0.06);
        break;
      case SfxId.BATTLE_SWOOP:
        this.tone(220, 660, 0.24, 'sawtooth', 0.06);
        this.tone(330, 880, 0.24, 'triangle', 0.08, 0.06);
        break;
      case SfxId.SUMMON_ARC:
        this.tone(523.25, 523.25, 0.12, 'triangle', 0.11, 0);
        this.tone(659.25, 659.25, 0.12, 'triangle', 0.11, 0.045);
        this.tone(783.99, 783.99, 0.14, 'sine', 0.12, 0.09);
        this.tone(1046.5, 1174.6, 0.18, 'sine', 0.1, 0.13);
        break;
      case SfxId.HIT_NORMAL:
        this.noiseBurst(0.07, 700, 0.14);
        this.tone(180, 68, 0.11, 'triangle', 0.12);
        break;
      case SfxId.HIT_CRITICAL:
        this.noiseBurst(0.09, 1100, 0.18);
        this.tone(240, 80, 0.13, 'sawtooth', 0.12);
        this.tone(880, 1318, 0.15, 'triangle', 0.13, 0.02);
        this.tone(1318, 1760, 0.18, 'sine', 0.1, 0.06);
        break;
      case SfxId.PARRY_CLANG:
        this.tone(1240, 1860, 0.12, 'triangle', 0.11);
        this.tone(1860, 2480, 0.16, 'sine', 0.09, 0.025);
        break;
      case SfxId.LOCK_BREAK:
        this.tone(740, 1100, 0.11, 'triangle', 0.11);
        this.tone(1100, 1480, 0.14, 'sine', 0.1, 0.05);
        break;
      case SfxId.LOCK_ALL_BREAK:
        this.noiseBurst(0.12, 2400, 0.16);
        this.tone(523, 1046, 0.14, 'triangle', 0.11, 0);
        this.tone(784, 1568, 0.18, 'triangle', 0.12, 0.06);
        this.tone(1046, 2093, 0.25, 'sine', 0.12, 0.12);
        break;
      case SfxId.SPELL_CAST:
        this.tone(440, 880, 0.18, 'sine', 0.09);
        this.tone(660, 1174, 0.2, 'triangle', 0.08, 0.05);
        break;
      case SfxId.HEAL:
        this.tone(523, 523, 0.12, 'sine', 0.09, 0);
        this.tone(659, 659, 0.14, 'sine', 0.09, 0.07);
        this.tone(784, 1046, 0.22, 'sine', 0.1, 0.14);
        break;
      case SfxId.HEART_TAKE:
      case SfxId.HEART_GIVE: {
        const notes = sfx === SfxId.HEART_TAKE ? [392, 493.9, 587.3, 784, 987.8] : [523.3, 659.3, 784, 1046.5, 1318.5];
        notes.forEach((n, i) => {
          this.tone(n, n, 0.24, 'sine', 0.09, i * 0.075);
          this.tone(n * 0.5, n * 0.5, 0.24, 'triangle', 0.05, i * 0.075);
        });
        break;
      }
      case SfxId.CHEST_OPEN:
        this.tone(523, 523, 0.1, 'triangle', 0.1, 0);
        this.tone(659, 659, 0.1, 'triangle', 0.1, 0.08);
        this.tone(784, 784, 0.12, 'triangle', 0.1, 0.16);
        this.tone(1046, 1046, 0.28, 'sine', 0.12, 0.24);
        break;
      case SfxId.VICTORY_FANFARE:
        [523.25, 659.25, 783.99, 1046.5, 783.99, 1046.5].forEach((n, i) => {
          const delay = i < 4 ? i * 0.09 : 0.38 + (i - 4) * 0.12;
          this.tone(n, n, i === 5 ? 0.42 : 0.14, 'triangle', 0.1, delay);
        });
        break;
      case SfxId.HURT:
        this.tone(170, 75, 0.14, 'sawtooth', 0.11);
        this.noiseBurst(0.08, 520, 0.11);
        break;
      case SfxId.COIN:
        this.tone(988, 988, 0.06, 'triangle', 0.1, 0);
        this.tone(1319, 1319, 0.12, 'sine', 0.1, 0.055);
        break;
      case SfxId.FISH_BITE:
        this.tone(880, 1320, 0.08, 'triangle', 0.09);
        this.noiseBurst(0.07, 1400, 0.08);
        break;
      case SfxId.FISH_REEL:
        this.tone(480, 620, 0.03, 'triangle', 0.06);
        break;
      case SfxId.FISH_CATCH:
        this.tone(587, 587, 0.1, 'triangle', 0.1, 0);
        this.tone(740, 740, 0.1, 'triangle', 0.1, 0.075);
        this.tone(880, 1175, 0.24, 'sine', 0.11, 0.15);
        break;
      case SfxId.PORTAL:
        this.tone(440, 660, 0.14, 'triangle', 0.08);
        this.tone(660, 880, 0.16, 'sine', 0.06, 0.06);
        break;
      case SfxId.VORTEX:
        this.playPortalVortexSfx();
        break;
      case SfxId.TITLE_WHOOSH:
        this.playTitleWhooshSfx();
        break;
      case SfxId.TITLE_CHIME:
        this.playTitleChimeSfx();
        break;
      case SfxId.SLEEP_JINGLE:
        this.playSleepJingleSfx();
        break;
    }
  }

  /* Multi-layered 1.15s Swirling Portal Vortex SFX:
   *  1) Bandpass-swept rushing astral wind whoosh (180 -> 2600 -> 380 Hz)
   *  2) Dual spinning Doppler LFO-warbled oscillators (13.5 Hz circular whirl!)
   *  3) Shimmering harmonic crystal overtone crest */
  private playPortalVortexSfx(): void {
    if (!this.ctx || !this.masterBus || this.muted) return;
    const ctx = this.ctx;
    const t0 = ctx.currentTime;
    const dur = 1.12;

    /* 1. Rushing resonant wind-tunnel whoosh */
    if (this.noiseBuf) {
      const src = ctx.createBufferSource();
      src.buffer = this.noiseBuf;
      src.loop = true;

      const bp = ctx.createBiquadFilter();
      bp.type = 'bandpass';
      bp.Q.value = 3.6;
      bp.frequency.setValueAtTime(180, t0);
      bp.frequency.exponentialRampToValueAtTime(2600, t0 + dur * 0.56);
      bp.frequency.exponentialRampToValueAtTime(380, t0 + dur);

      const nGain = ctx.createGain();
      nGain.gain.setValueAtTime(0.0001, t0);
      nGain.gain.linearRampToValueAtTime(0.16, t0 + 0.18);
      nGain.gain.linearRampToValueAtTime(0.14, t0 + dur * 0.62);
      nGain.gain.exponentialRampToValueAtTime(0.0001, t0 + dur);

      src.connect(bp);
      bp.connect(nGain);
      nGain.connect(this.masterBus);
      src.start(t0, (t0 * 1.91) % 0.4);
      src.stop(t0 + dur + 0.04);
    }

    /* 2. Dual spinning Doppler vortex tones modulated by a 13.5Hz circular LFO */
    const lfo = ctx.createOscillator();
    lfo.type = 'sine';
    lfo.frequency.setValueAtTime(11.5, t0);
    lfo.frequency.linearRampToValueAtTime(17.5, t0 + dur * 0.65);
    lfo.frequency.linearRampToValueAtTime(10.0, t0 + dur);

    const layers: readonly { f0: number; fPeak: number; fEnd: number; type: OscillatorType; vol: number; lfoDepth: number }[] = [
      { f0: 165, fPeak: 820,  fEnd: 310, type: 'sine',     vol: 0.11, lfoDepth: 58 },
      { f0: 248, fPeak: 1230, fEnd: 465, type: 'triangle', vol: 0.065, lfoDepth: 88 },
    ];
    for (const ly of layers) {
      const osc = ctx.createOscillator();
      osc.type = ly.type;
      osc.frequency.setValueAtTime(ly.f0, t0);
      osc.frequency.exponentialRampToValueAtTime(ly.fPeak, t0 + dur * 0.58);
      osc.frequency.exponentialRampToValueAtTime(ly.fEnd, t0 + dur);

      const lfoGain = ctx.createGain();
      lfoGain.gain.setValueAtTime(ly.lfoDepth * 0.45, t0);
      lfoGain.gain.linearRampToValueAtTime(ly.lfoDepth, t0 + dur * 0.58);
      lfoGain.gain.linearRampToValueAtTime(ly.lfoDepth * 0.35, t0 + dur);
      lfo.connect(lfoGain);
      lfoGain.connect(osc.frequency);

      const lp = ctx.createBiquadFilter();
      lp.type = 'lowpass';
      lp.frequency.setValueAtTime(3400, t0);

      const g = ctx.createGain();
      g.gain.setValueAtTime(0.0001, t0);
      g.gain.linearRampToValueAtTime(ly.vol, t0 + 0.14);
      g.gain.linearRampToValueAtTime(ly.vol * 0.9, t0 + dur * 0.6);
      g.gain.exponentialRampToValueAtTime(0.0001, t0 + dur);

      osc.connect(lp);
      lp.connect(g);
      g.connect(this.masterBus);
      osc.start(t0);
      osc.stop(t0 + dur + 0.04);
    }
    lfo.start(t0);
    lfo.stop(t0 + dur + 0.04);

    /* 3. Sparkling astral crystal overtone bloom at vortex apex */
    this.tone(880, 1760, 0.42, 'sine', 0.055, 0.24);
    this.tone(1319, 1976, 0.38, 'sine', 0.04, 0.36);
  }

  /* Epic 1.32s 3-Act Heroic JRPG Crest Reveal:
   *  Act 1 (0.00..0.67s): Seismic sub-bass riser + wide stereo astral wind rush +
   *                       rising heroic brass/strings fifths + sparkling golden harp cascade
   *  Act 2 (0.67s tick 40): Thunderous timpani slam + orchestral crash cymbal +
   *                         radiant C-major brass & celesta fanfare blooming into peak white */
  private playTitleWhooshSfx(): void {
    if (!this.ctx || !this.masterBus || this.muted) return;
    const ctx = this.ctx;
    const waves = this.waves;
    const t0 = ctx.currentTime + 0.01;
    const tImpact = t0 + 0.667; /* Exact tick 40 crest recoil impact */
    const tEnd = t0 + 1.48;

    const connectOut = (node: AudioNode, pan: number, revAmount: number) => {
      let outNode: AudioNode = node;
      if (typeof ctx.createStereoPanner === 'function') {
        const p = ctx.createStereoPanner();
        p.pan.value = pan;
        node.connect(p);
        outNode = p;
      }
      outNode.connect(this.masterBus!);
      if (this.reverbSend && revAmount > 0.001) {
        const s = ctx.createGain();
        s.gain.value = revAmount;
        outNode.connect(s);
        s.connect(this.reverbSend);
      }
    };

    /* 1. Wide Stereo Astral Wind / Energy Rush sweeping up into crest impact */
    if (this.noiseBuf) {
      for (const side of [-0.55, 0.55]) {
        const src = ctx.createBufferSource();
        src.buffer = this.noiseBuf;
        src.loop = true;

        const bp = ctx.createBiquadFilter();
        bp.type = 'bandpass';
        bp.Q.value = 2.1;
        bp.frequency.setValueAtTime(115, t0);
        bp.frequency.exponentialRampToValueAtTime(3400, tImpact);
        bp.frequency.exponentialRampToValueAtTime(520, tImpact + 0.42);

        const g = ctx.createGain();
        g.gain.setValueAtTime(0.0001, t0);
        g.gain.linearRampToValueAtTime(0.11, t0 + 0.16);
        g.gain.exponentialRampToValueAtTime(0.24, tImpact);
        g.gain.exponentialRampToValueAtTime(0.0001, tImpact + 0.46);

        src.connect(bp);
        bp.connect(g);
        connectOut(g, side, 0.65);
        src.start(t0, ((t0 + (side > 0 ? 0.23 : 0.0)) * 1.37) % 0.4);
        src.stop(tImpact + 0.5);
      }

      /* Act 2: Shimmering Orchestral Crash Cymbal at exact impact */
      const crash = ctx.createBufferSource();
      crash.buffer = this.noiseBuf;
      crash.loop = true;
      const hp = ctx.createBiquadFilter();
      hp.type = 'highpass';
      hp.frequency.setValueAtTime(2800, tImpact);
      hp.frequency.exponentialRampToValueAtTime(5200, tEnd);
      const cg = ctx.createGain();
      cg.gain.setValueAtTime(0.0001, tImpact);
      cg.gain.linearRampToValueAtTime(0.21, tImpact + 0.012);
      cg.gain.exponentialRampToValueAtTime(0.055, tImpact + 0.28);
      cg.gain.exponentialRampToValueAtTime(0.0001, tEnd);
      crash.connect(hp);
      hp.connect(cg);
      connectOut(cg, 0, 0.85);
      crash.start(tImpact, 0.11);
      crash.stop(tEnd + 0.05);
    }

    /* 2. Deep Seismic Sub-Bass Riser (A1 55Hz -> C3 130.8Hz) */
    {
      const sub = ctx.createOscillator();
      sub.type = 'sine';
      sub.frequency.setValueAtTime(55.0, t0);
      sub.frequency.exponentialRampToValueAtTime(130.81, tImpact);
      const sg = ctx.createGain();
      sg.gain.setValueAtTime(0.0001, t0);
      sg.gain.linearRampToValueAtTime(0.18, t0 + 0.18);
      sg.gain.linearRampToValueAtTime(0.26, tImpact);
      sg.gain.exponentialRampToValueAtTime(0.0001, tImpact + 0.18);
      sub.connect(sg);
      connectOut(sg, 0, 0.25);
      sub.start(t0);
      sub.stop(tImpact + 0.22);
    }

    /* 3. Rising Heroic Strings & Horns Swell (G2-D3-G3 gliding to C3-G3-C4) */
    const swellNotes: readonly { f0: number; f1: number; vol: number; pan: number }[] = [
      { f0: 98.00,  f1: 130.81, vol: 0.095, pan: -0.35 },
      { f0: 146.83, f1: 196.00, vol: 0.085, pan:  0.35 },
      { f0: 196.00, f1: 261.63, vol: 0.090, pan: -0.15 },
      { f0: 293.66, f1: 392.00, vol: 0.075, pan:  0.15 },
    ];
    for (const s of swellNotes) {
      const osc = ctx.createOscillator();
      if (waves) osc.setPeriodicWave(waves.strings);
      else osc.type = 'sawtooth';
      osc.frequency.setValueAtTime(s.f0, t0);
      osc.frequency.exponentialRampToValueAtTime(s.f1, tImpact);

      const lp = ctx.createBiquadFilter();
      lp.type = 'lowpass';
      lp.frequency.setValueAtTime(420, t0);
      lp.frequency.exponentialRampToValueAtTime(3200, tImpact);

      const g = ctx.createGain();
      g.gain.setValueAtTime(0.0001, t0);
      g.gain.linearRampToValueAtTime(s.vol * 0.45, t0 + 0.22);
      g.gain.exponentialRampToValueAtTime(s.vol, tImpact);
      g.gain.exponentialRampToValueAtTime(0.0001, tImpact + 0.25);

      osc.connect(lp);
      lp.connect(g);
      connectOut(g, s.pan, 0.72);
      osc.start(t0);
      osc.stop(tImpact + 0.28);
    }

    /* 4. Sparkling Golden Harp & Celesta Ascent (C5-D5-E5-G5-B5-C6) */
    const arpFreqs = [523.25, 587.33, 659.25, 783.99, 987.77, 1046.50, 1318.51];
    arpFreqs.forEach((freq, idx) => {
      const start = t0 + 0.06 + idx * 0.082;
      const osc = ctx.createOscillator();
      if (waves) osc.setPeriodicWave(idx % 2 === 0 ? waves.harp : waves.celesta);
      else osc.type = 'triangle';
      osc.frequency.setValueAtTime(freq, start);

      const g = ctx.createGain();
      g.gain.setValueAtTime(0.0001, start);
      g.gain.linearRampToValueAtTime(0.075 + idx * 0.006, start + 0.01);
      g.gain.exponentialRampToValueAtTime(0.0001, start + 0.52);

      osc.connect(g);
      connectOut(g, (idx - 3) * 0.18, 0.8);
      osc.start(start);
      osc.stop(start + 0.56);
    });

    /* 5. Act 2 (0.667s): Thunderous Orchestral Timpani / Taiko Impact Boom */
    {
      const timp = ctx.createOscillator();
      timp.type = 'sine';
      timp.frequency.setValueAtTime(124.0, tImpact);
      timp.frequency.exponentialRampToValueAtTime(43.65, tImpact + 0.28);
      const tg = ctx.createGain();
      tg.gain.setValueAtTime(0.0001, tImpact);
      tg.gain.linearRampToValueAtTime(0.36, tImpact + 0.007);
      tg.gain.exponentialRampToValueAtTime(0.09, tImpact + 0.22);
      tg.gain.exponentialRampToValueAtTime(0.0001, tImpact + 0.72);
      timp.connect(tg);
      connectOut(tg, 0, 0.55);
      timp.start(tImpact);
      timp.stop(tImpact + 0.76);

      /* Punchy drumhead transient click */
      const punch = ctx.createOscillator();
      punch.type = 'triangle';
      punch.frequency.setValueAtTime(220.0, tImpact);
      punch.frequency.exponentialRampToValueAtTime(68.0, tImpact + 0.055);
      const pg = ctx.createGain();
      pg.gain.setValueAtTime(0.0001, tImpact);
      pg.gain.linearRampToValueAtTime(0.22, tImpact + 0.004);
      pg.gain.exponentialRampToValueAtTime(0.0001, tImpact + 0.075);
      punch.connect(pg);
      connectOut(pg, 0, 0.3);
      punch.start(tImpact);
      punch.stop(tImpact + 0.09);
    }

    /* 6. Act 2 (0.667s): Radiant Heroic C-Major Brass & Bell Fanfare Bloom */
    const fanfare: readonly { freq: number; vol: number; pan: number; bell: boolean }[] = [
      { freq: 130.81, vol: 0.13, pan: -0.35, bell: false }, /* C3 */
      { freq: 196.00, vol: 0.11, pan:  0.35, bell: false }, /* G3 */
      { freq: 261.63, vol: 0.12, pan: -0.22, bell: false }, /* C4 */
      { freq: 329.63, vol: 0.10, pan:  0.22, bell: false }, /* E4 */
      { freq: 392.00, vol: 0.11, pan: -0.10, bell: false }, /* G4 */
      { freq: 523.25, vol: 0.11, pan:  0.10, bell: true  }, /* C5 */
      { freq: 783.99, vol: 0.07, pan:  0.42, bell: true  }, /* G5 */
      { freq: 1046.5, vol: 0.06, pan: -0.42, bell: true  }, /* C6 */
    ];
    for (const f of fanfare) {
      const osc = ctx.createOscillator();
      if (waves) osc.setPeriodicWave(f.bell ? waves.celesta : waves.brass);
      else osc.type = f.bell ? 'triangle' : 'sawtooth';
      osc.frequency.setValueAtTime(f.freq, tImpact);

      const lp = ctx.createBiquadFilter();
      lp.type = 'lowpass';
      lp.frequency.setValueAtTime(f.bell ? 6200 : 1200, tImpact);
      lp.frequency.exponentialRampToValueAtTime(f.bell ? 4600 : 3800, tImpact + 0.14);
      lp.frequency.exponentialRampToValueAtTime(f.bell ? 2400 : 1850, tEnd);

      const g = ctx.createGain();
      g.gain.setValueAtTime(0.0001, tImpact);
      g.gain.linearRampToValueAtTime(f.vol, tImpact + (f.bell ? 0.014 : 0.048));
      g.gain.linearRampToValueAtTime(f.vol * 0.82, tImpact + 0.36);
      g.gain.exponentialRampToValueAtTime(0.0001, tEnd);

      osc.connect(lp);
      lp.connect(g);
      connectOut(g, f.pan, 0.85);
      osc.start(tImpact);
      osc.stop(tEnd + 0.06);
    }
  }

  /* Lush Rolled Celestial Crystalline G4-C5-G5-C6-G6 Harp-Bell Chord on "Press Start" reveal */
  private playTitleChimeSfx(): void {
    if (!this.ctx || !this.masterBus || this.muted) return;
    const ctx = this.ctx;
    const waves = this.waves;
    const t0 = ctx.currentTime + 0.008;
    const notes: readonly { freq: number; delay: number; vol: number; dur: number; pan: number; pingRatio: number }[] = [
      { freq: 392.00,  delay: 0.000, vol: 0.105, dur: 1.55, pan: -0.40, pingRatio: 2.756 }, /* G4 */
      { freq: 523.25,  delay: 0.022, vol: 0.120, dur: 1.55, pan: -0.20, pingRatio: 2.756 }, /* C5 */
      { freq: 783.99,  delay: 0.044, vol: 0.130, dur: 1.48, pan:  0.00, pingRatio: 2.756 }, /* G5 */
      { freq: 1046.50, delay: 0.066, vol: 0.115, dur: 1.38, pan:  0.22, pingRatio: 2.0   }, /* C6 */
      { freq: 1567.98, delay: 0.088, vol: 0.085, dur: 1.25, pan:  0.42, pingRatio: 2.0   }, /* G6 */
    ];

    for (const n of notes) {
      const start = t0 + n.delay;
      const osc = ctx.createOscillator();
      if (waves) osc.setPeriodicWave(waves.celesta);
      else osc.type = 'sine';
      osc.frequency.setValueAtTime(n.freq, start);

      const g = ctx.createGain();
      g.gain.setValueAtTime(0.0001, start);
      g.gain.linearRampToValueAtTime(n.vol, start + 0.008);
      g.gain.exponentialRampToValueAtTime(0.0001, start + n.dur);

      let outNode: AudioNode = g;
      if (typeof ctx.createStereoPanner === 'function') {
        const p = ctx.createStereoPanner();
        p.pan.value = n.pan;
        g.connect(p);
        outNode = p;
      }
      osc.connect(g);
      outNode.connect(this.masterBus);
      if (this.reverbSend) outNode.connect(this.reverbSend);
      osc.start(start);
      osc.stop(start + n.dur + 0.05);

      /* Glassy crystal bell shimmer overtone */
      const ov = ctx.createOscillator();
      ov.type = 'sine';
      ov.frequency.setValueAtTime(n.freq * n.pingRatio, start);
      const og = ctx.createGain();
      og.gain.setValueAtTime(0.0001, start);
      og.gain.linearRampToValueAtTime(n.vol * 0.38, start + 0.005);
      og.gain.exponentialRampToValueAtTime(0.0001, start + 0.42);

      ov.connect(og);
      og.connect(this.masterBus);
      if (this.reverbSend) og.connect(this.reverbSend);
      ov.start(start);
      ov.stop(start + 0.46);
    }
  }

  /* Cozy 1.55s JRPG Bed Nap Lullaby:
   * Dreamy music-box celesta (E5->G5->C6->B5->A5->G5->E5) over warm soft harp (C4->E4->F4->C5)
   * with smooth BGM ducking during the dark screen! */
  private playSleepJingleSfx(): void {
    if (!this.ctx || !this.masterBus || this.muted) return;
    const ctx = this.ctx;
    const waves = this.waves;
    const t0 = ctx.currentTime + 0.01;

    if (this.musicBus) {
      const mg = this.musicBus.gain;
      mg.cancelScheduledValues(t0);
      mg.setValueAtTime(mg.value, t0);
      mg.linearRampToValueAtTime(0.14, t0 + 0.12);
      mg.setValueAtTime(0.14, t0 + 1.48);
      mg.linearRampToValueAtTime(1.0, t0 + 1.85);
    }

    const melody: readonly { freq: number; at: number; dur: number }[] = [
      { freq: 659.25,  at: 0.00, dur: 0.36 }, /* E5 */
      { freq: 783.99,  at: 0.19, dur: 0.36 }, /* G5 */
      { freq: 1046.50, at: 0.38, dur: 0.42 }, /* C6 */
      { freq: 987.77,  at: 0.59, dur: 0.38 }, /* B5 */
      { freq: 880.00,  at: 0.79, dur: 0.38 }, /* A5 */
      { freq: 783.99,  at: 1.00, dur: 0.38 }, /* G5 */
      { freq: 659.25,  at: 1.20, dur: 0.46 }, /* E5 */
    ];
    for (const n of melody) {
      const start = t0 + n.at;
      const osc = ctx.createOscillator();
      if (waves) osc.setPeriodicWave(waves.celesta);
      else osc.type = 'sine';
      osc.frequency.setValueAtTime(n.freq, start);

      const g = ctx.createGain();
      g.gain.setValueAtTime(0.0001, start);
      g.gain.linearRampToValueAtTime(0.15, start + 0.008);
      g.gain.exponentialRampToValueAtTime(0.0001, start + n.dur);

      osc.connect(g);
      g.connect(this.masterBus);
      if (this.reverbSend) g.connect(this.reverbSend);
      osc.start(start);
      osc.stop(start + n.dur + 0.04);
    }

    const harmony: readonly { freq: number; at: number; dur: number }[] = [
      { freq: 261.63, at: 0.00, dur: 0.48 }, /* C4 */
      { freq: 329.63, at: 0.38, dur: 0.48 }, /* E4 */
      { freq: 349.23, at: 0.79, dur: 0.48 }, /* F4 */
      { freq: 523.25, at: 1.20, dur: 0.46 }, /* C5 */
    ];
    for (const h of harmony) {
      const start = t0 + h.at;
      const osc = ctx.createOscillator();
      if (waves) osc.setPeriodicWave(waves.harp);
      else osc.type = 'triangle';
      osc.frequency.setValueAtTime(h.freq, start);

      const g = ctx.createGain();
      g.gain.setValueAtTime(0.0001, start);
      g.gain.linearRampToValueAtTime(0.085, start + 0.012);
      g.gain.exponentialRampToValueAtTime(0.0001, start + h.dur);

      osc.connect(g);
      g.connect(this.masterBus);
      if (this.reverbSend) g.connect(this.reverbSend);
      osc.start(start);
      osc.stop(start + h.dur + 0.04);
    }
  }

  private countHold(seq: readonly number[], idx: number): number {
    let holdSteps = 1;
    while (idx + holdSteps < seq.length && seq[idx + holdSteps] === HOLD) {
      holdSteps++;
    }
    return holdSteps;
  }

  private startBgmLoop(): void {
    if (this.bgmTimer !== null) return;
    if (this.ctx) {
      this.nextStepTime = this.ctx.currentTime + 0.04;
    }

    /* High-precision Web Audio lookahead scheduler (eliminates setInterval jitter) */
    const LOOKAHEAD_SEC = 0.11;
    this.bgmTimer = window.setInterval(() => {
      if (this.muted || !this.bgmEnabled || this.bgmSuspended || !this.ctx || this.ctx.state !== 'running') return;
      const now = this.ctx.currentTime;
      if (this.nextStepTime < now - 0.15) {
        this.nextStepTime = now + 0.02;
      }
      while (this.nextStepTime < now + LOOKAHEAD_SEC) {
        const cur = BGM_TRACKS[this.currentTrack];
        this.scheduleBgmStep(this.nextStepTime);
        this.nextStepTime += cur.stepMs / 1000;
      }
    }, 25);
  }

  private stopBgmLoop(): void {
    if (this.bgmTimer !== null) {
      window.clearInterval(this.bgmTimer);
      this.bgmTimer = null;
    }
  }

  public dispose(): void {
    this.stopBgmLoop();
    if (this.ctx) {
      this.ctx.close().catch(() => {});
      this.ctx = null;
      this.masterBus = null;
      this.musicBus = null;
      this.reverbSend = null;
      this.waves = null;
      this.noiseBuf = null;
    }
  }
}
