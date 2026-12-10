/* ============================================================================
 * genesis_audio.h — Remastered 16-Bit Yamaha YM2612 FM + SN76489 PSG Audio Engine
 *
 * Ports all 17 full orchestral BGM arrangements from the PC/Web remaster onto
 * the Sega Genesis's native 6-channel stereo 4-operator Yamaha YM2612 FM synth:
 *   FM Ch 0 (Part 0, Ch 0): Solo Lead (Flute/Oboe/Celesta/Strings/Brass/Marimba/Piano + LFO vibrato)
 *   FM Ch 1 (Part 0, Ch 1): Harp / Felt Piano / Accompaniment Arpeggio (stereo Left-leaning)
 *   FM Ch 2 (Part 0, Ch 2): Bowed Cello / Upright Acoustic Bass (centered low end)
 *   FM Ch 3 (Part 1, Ch 0): Lush Orchestral String / Warm Horn Pad (bar downbeat swell)
 *   FM Ch 4 (Part 1, Ch 1): Stereo Concert-Hall Echo of Lead (pastoral) / Detuned Chorus Double (battle)
 *   FM Ch 5 (Part 1, Ch 2): Tuned Orchestral Timpani (pitch-swept to bass tonic) & Concert Snare body
 *   PSG Ch 2 & Ch 3       : Crisp Gameplay SFX + whisper-soft snare wire / brush hi-hat accent
 *
 * Driven directly from the 60.00Hz hardware VInt callback with sub-frame exact BPM
 * accumulation and Z80 bus protection around every YM2612 access.
 * ============================================================================ */
#ifndef HEARTH_GENESIS_AUDIO_H
#define HEARTH_GENESIS_AUDIO_H

#include <genesis.h>
#include "hearth_types.h"

/* ============================================================================
 * 1. MIDI NOTE DEFINITIONS & EXACT NTSC YM2612 F-NUMBER TABLE (7.670454 MHz)
 * ============================================================================ */
#define GFM_REST 0u
#define GFM_HOLD 255u

enum {
    GN_C2=36, GN_Cs2=37, GN_D2=38, GN_Eb2=39, GN_E2=40, GN_F2=41, GN_Fs2=42, GN_G2=43, GN_Gs2=44, GN_A2=45, GN_Bb2=46, GN_B2=47,
    GN_C3=48, GN_Cs3=49, GN_D3=50, GN_Eb3=51, GN_E3=52, GN_F3=53, GN_Fs3=54, GN_G3=55, GN_Gs3=56, GN_A3=57, GN_Bb3=58, GN_B3=59,
    GN_C4=60, GN_Cs4=61, GN_D4=62, GN_Eb4=63, GN_E4=64, GN_F4=65, GN_Fs4=66, GN_G4=67, GN_Gs4=68, GN_A4=69, GN_Bb4=70, GN_B4=71,
    GN_C5=72, GN_Cs5=73, GN_D5=74, GN_Eb5=75, GN_E5=76, GN_F5=77, GN_Fs5=78, GN_G5=79, GN_Gs5=80, GN_A5=81, GN_Bb5=82, GN_B5=83,
    GN_C6=84, GN_D6=86
};

/* Concert A=440Hz NTSC YM2612 F-Numbers (< 1 cent error across all octaves!) */
static const u16 GFM_SEMI_FNUM[12] = {
    644u, 682u, 723u, 766u, 811u, 859u, 910u, 965u, 1022u, 1083u, 1147u, 1215u
};

/* ============================================================================
 * 2. FULL REMASTERED 17-TRACK ORCHESTRAL SCORES (1:1 PARITY WITH PC/WEB REMASTER)
 * ============================================================================ */
typedef struct {
    u8        length;
    u16       step_ms;
    const u8 *lead;
    const u8 *arp;
    const u8 *bass;
    const u8 *drum; /* 0=none, 1=soft brush, 2=concert snare, 3=tuned timpani/kick */
} GenBgmTrack;

/* 0: BGM_HAMLET — Windmill Hamlet (3/4 Pastoral Waltz, 48 steps) */
static const u8 GFM_HAMLET_LEAD[48] = {
    GN_G4, GN_B4, GN_D5, GFM_HOLD, GN_E5, GN_D5,
    GN_B4, GFM_HOLD, GN_G4, GFM_HOLD, GN_A4, GN_B4,
    GN_C5, GFM_HOLD, GN_E5, GN_D5, GN_C5, GN_B4,
    GN_A4, GFM_HOLD, GFM_HOLD, GFM_HOLD, GN_B4, GN_C5,
    GN_D5, GFM_HOLD, GN_G5, GN_Fs5, GN_E5, GN_D5,
    GN_B4, GFM_HOLD, GN_E5, GN_D5, GN_C5, GN_B4,
    GN_A4, GN_B4, GN_C5, GN_D5, GN_B4, GN_A4,
    GN_G4, GFM_HOLD, GFM_HOLD, GFM_HOLD, GFM_REST, GFM_REST
};
static const u8 GFM_HAMLET_ARP[48] = {
    GN_G3, GN_B3, GN_D4, GN_G4, GN_D4, GN_B3,
    GN_E3, GN_G3, GN_B3, GN_E4, GN_B3, GN_G3,
    GN_C4, GN_E4, GN_G4, GN_E4, GN_C4, GN_G3,
    GN_D3, GN_Fs3, GN_A3, GN_D4, GN_C4, GN_A3,
    GN_B3, GN_D4, GN_Fs4, GN_D4, GN_B3, GN_Fs3,
    GN_E3, GN_G3, GN_B3, GN_E4, GN_B3, GN_G3,
    GN_A3, GN_C4, GN_E4, GN_D4, GN_Fs4, GN_C4,
    GN_G3, GN_B3, GN_D4, GN_G4, GN_D4, GN_B3
};
static const u8 GFM_HAMLET_BASS[48] = {
    GN_G2, GFM_HOLD, GN_D3, GFM_REST, GN_D3, GFM_REST,
    GN_E2, GFM_HOLD, GN_B2, GFM_REST, GN_B2, GFM_REST,
    GN_C3, GFM_HOLD, GN_G3, GFM_REST, GN_G3, GFM_REST,
    GN_D2, GFM_HOLD, GN_A2, GFM_REST, GN_A2, GFM_REST,
    GN_B2, GFM_HOLD, GN_Fs3, GFM_REST, GN_Fs3, GFM_REST,
    GN_E2, GFM_HOLD, GN_B2, GFM_REST, GN_B2, GFM_REST,
    GN_A2, GFM_HOLD, GN_E3, GN_D2, GFM_HOLD, GN_A2,
    GN_G2, GFM_HOLD, GN_D3, GN_G2, GFM_HOLD, GFM_REST
};
static const u8 GFM_HAMLET_DRUM[48] = {
    3, 0, 1, 0, 1, 0,  3, 0, 1, 0, 1, 0,
    3, 0, 1, 0, 1, 0,  3, 0, 1, 0, 1, 0,
    3, 0, 1, 0, 1, 0,  3, 0, 1, 0, 1, 0,
    3, 0, 1, 3, 0, 1,  3, 0, 1, 0, 0, 0
};

/* 1: BGM_ALDERBROOK — "Steam & Pine" (96 steps, 6/8 Waltz, C Major) */
static const u8 GFM_ALDER_LEAD[96] = {
    GN_E4, GFM_HOLD, GN_G4, GN_C5, GFM_HOLD, GN_B4,
    GN_A4, GFM_HOLD, GN_G4, GN_E4, GFM_HOLD, GFM_REST,
    GN_F4, GFM_HOLD, GN_A4, GN_G4, GFM_HOLD, GN_F4,
    GN_E4, GFM_HOLD, GN_D4, GN_C4, GFM_HOLD, GFM_REST,
    GN_E4, GFM_HOLD, GN_G4, GN_C5, GFM_HOLD, GN_D5,
    GN_E5, GFM_HOLD, GN_D5, GN_C5, GFM_HOLD, GN_A4,
    GN_G4, GFM_HOLD, GN_A4, GN_B4, GFM_HOLD, GN_D5,
    GN_C5, GFM_HOLD, GFM_HOLD, GFM_HOLD, GFM_REST, GFM_REST,
    GN_A4, GFM_HOLD, GN_C5, GN_E5, GFM_HOLD, GN_D5,
    GN_C5, GFM_HOLD, GN_B4, GN_A4, GFM_HOLD, GN_G4,
    GN_F4, GFM_HOLD, GN_A4, GN_C5, GFM_HOLD, GN_B4,
    GN_A4, GFM_HOLD, GN_G4, GN_E4, GFM_HOLD, GFM_REST,
    GN_D5, GFM_HOLD, GN_E5, GN_F5, GFM_HOLD, GN_E5,
    GN_D5, GFM_HOLD, GN_C5, GN_B4, GFM_HOLD, GN_A4,
    GN_G4, GFM_HOLD, GN_B4, GN_D5, GFM_HOLD, GN_B4,
    GN_C5, GFM_HOLD, GFM_HOLD, GFM_HOLD, GFM_REST, GFM_REST
};
static const u8 GFM_ALDER_ARP[96] = {
    GN_C4, GN_E4, GN_G4, GN_E4, GN_G4, GN_C5,  GN_A3, GN_C4, GN_E4, GN_C4, GN_E4, GN_A4,
    GN_F3, GN_A3, GN_C4, GN_A3, GN_C4, GN_F4,  GN_G3, GN_B3, GN_D4, GN_G3, GN_C4, GN_E4,
    GN_C4, GN_E4, GN_G4, GN_E4, GN_G4, GN_C5,  GN_A3, GN_C4, GN_E4, GN_F3, GN_A3, GN_C4,
    GN_G3, GN_B3, GN_D4, GN_G3, GN_B3, GN_F4,  GN_C4, GN_E4, GN_G4, GN_E4, GN_C4, GN_G3,
    GN_A3, GN_C4, GN_E4, GN_A4, GN_E4, GN_C4,  GN_E3, GN_G3, GN_B3, GN_E4, GN_B3, GN_G3,
    GN_F3, GN_A3, GN_C4, GN_F4, GN_C4, GN_A3,  GN_C4, GN_E4, GN_G4, GN_E4, GN_C4, GN_G3,
    GN_D3, GN_F3, GN_A3, GN_D4, GN_A3, GN_F3,  GN_F3, GN_A3, GN_C4, GN_A3, GN_F3, GN_C4,
    GN_G3, GN_B3, GN_D4, GN_G4, GN_D4, GN_B3,  GN_C4, GN_E4, GN_G4, GN_C5, GN_G4, GN_E4
};
static const u8 GFM_ALDER_BASS[96] = {
    GN_C3, GFM_HOLD, GN_G2, GFM_REST, GN_G2, GFM_REST,  GN_A2, GFM_HOLD, GN_E3, GFM_REST, GN_E3, GFM_REST,
    GN_F2, GFM_HOLD, GN_C3, GFM_REST, GN_C3, GFM_REST,  GN_G2, GFM_HOLD, GN_D3, GN_C3, GFM_HOLD, GFM_REST,
    GN_C3, GFM_HOLD, GN_G2, GFM_REST, GN_G2, GFM_REST,  GN_A2, GFM_HOLD, GN_E3, GN_F2, GFM_HOLD, GN_C3,
    GN_G2, GFM_HOLD, GN_D3, GFM_REST, GN_G2, GFM_REST,  GN_C3, GFM_HOLD, GN_G2, GN_C3, GFM_HOLD, GFM_REST,
    GN_A2, GFM_HOLD, GN_E3, GFM_REST, GN_E3, GFM_REST,  GN_E2, GFM_HOLD, GN_B2, GFM_REST, GN_B2, GFM_REST,
    GN_F2, GFM_HOLD, GN_C3, GFM_REST, GN_C3, GFM_REST,  GN_C3, GFM_HOLD, GN_G2, GFM_REST, GN_G2, GFM_REST,
    GN_D2, GFM_HOLD, GN_A2, GFM_REST, GN_A2, GFM_REST,  GN_F2, GFM_HOLD, GN_C3, GFM_REST, GN_C3, GFM_REST,
    GN_G2, GFM_HOLD, GN_D3, GFM_REST, GN_G2, GFM_REST,  GN_C3, GFM_HOLD, GN_G2, GN_C3, GFM_HOLD, GFM_REST
};
static const u8 GFM_ALDER_DRUM[96] = {
    3, 0, 1, 0, 1, 0,  3, 0, 1, 0, 1, 0,  3, 0, 1, 0, 1, 0,  3, 0, 1, 0, 0, 0,
    3, 0, 1, 0, 1, 0,  3, 0, 1, 3, 0, 1,  3, 0, 1, 0, 1, 0,  3, 0, 1, 0, 0, 0,
    3, 0, 1, 0, 1, 0,  3, 0, 1, 0, 1, 0,  3, 0, 1, 0, 1, 0,  3, 0, 1, 0, 1, 0,
    3, 0, 1, 0, 1, 0,  3, 0, 1, 0, 1, 0,  3, 0, 1, 0, 1, 0,  3, 0, 0, 0, 0, 0
};

/* 2: BGM_WHISKERBURGH — Jaunty Mouse Market Jig (32 steps, F Major) */
static const u8 GFM_WHISK_LEAD[32] = {
    GN_F4, GN_A4, GN_C5, GN_A4, GN_D5, GN_C5, GN_Bb4, GN_A4,
    GN_G4, GN_Bb4, GN_D5, GN_C5, GN_A4, GFM_HOLD, GN_F4, GFM_REST,
    GN_C5, GN_D5, GN_F5, GN_E5, GN_D5, GN_C5, GN_Bb4, GN_G4,
    GN_A4, GN_C5, GN_Bb4, GN_G4, GN_F4, GFM_HOLD, GFM_REST, GFM_REST
};
static const u8 GFM_WHISK_ARP[32] = {
    GN_F3, GN_A3, GN_C4, GN_A3, GN_Bb3, GN_D4, GN_F4, GN_D4,
    GN_C4, GN_E4, GN_G4, GN_E4, GN_F3, GN_A3, GN_C4, GN_A3,
    GN_A3, GN_C4, GN_F4, GN_C4, GN_Bb3, GN_D4, GN_G4, GN_D4,
    GN_C4, GN_E4, GN_G4, GN_E4, GN_F3, GN_A3, GN_C4, GN_F4
};
static const u8 GFM_WHISK_BASS[32] = {
    GN_F2, GN_C3, GN_F2, GN_C3, GN_Bb2, GN_F3, GN_Bb2, GN_F2,
    GN_C3, GN_G2, GN_C3, GN_G2, GN_F2, GN_C3, GN_F2, GFM_REST,
    GN_F2, GN_C3, GN_A2, GN_C3, GN_Bb2, GN_F3, GN_G2, GN_D3,
    GN_C3, GN_G2, GN_C3, GN_G2, GN_F2, GFM_HOLD, GFM_REST, GFM_REST
};
static const u8 GFM_WHISK_DRUM[32] = {
    3, 1, 2, 1, 3, 1, 2, 1,  3, 1, 2, 1, 3, 1, 2, 0,
    3, 1, 2, 1, 3, 1, 2, 1,  3, 1, 2, 1, 3, 2, 1, 0
};

/* 3: BGM_SEWERS — Mysterious Eerie Minor Pluck (32 steps, E Minor) */
static const u8 GFM_SEWER_LEAD[32] = {
    GN_E4, GFM_REST, GN_G4, GFM_REST, GN_Fs4, GN_E4, GN_B3, GFM_HOLD,
    GN_C4, GFM_REST, GN_B3, GFM_REST, GN_A3, GFM_HOLD, GFM_REST, GFM_REST,
    GN_E4, GN_Fs4, GN_G4, GFM_REST, GN_A4, GN_G4, GN_Fs4, GFM_HOLD,
    GN_D4, GFM_REST, GN_Fs4, GN_E4, GN_E4, GFM_HOLD, GFM_REST, GFM_REST
};
static const u8 GFM_SEWER_ARP[32] = {
    GN_E3, GN_B3, GN_G3, GN_B3, GN_E3, GN_B3, GN_Fs3, GN_B3,
    GN_C3, GN_G3, GN_E3, GN_G3, GN_B2, GN_Fs3, GN_D3, GN_Fs3,
    GN_E3, GN_B3, GN_G3, GN_B3, GN_A2, GN_E3, GN_C3, GN_E3,
    GN_B2, GN_Fs3, GN_Eb3, GN_Fs3, GN_E3, GN_B3, GN_G3, GFM_REST
};
static const u8 GFM_SEWER_BASS[32] = {
    GN_E2, GFM_REST, GFM_REST, GN_E2, GN_G2, GFM_REST, GN_Fs2, GFM_REST,
    GN_C2, GFM_REST, GFM_REST, GN_C2, GN_B2, GFM_REST, GN_B2, GFM_REST,
    GN_E2, GFM_REST, GN_G2, GFM_REST, GN_A2, GFM_REST, GN_Fs2, GFM_REST,
    GN_B2, GFM_REST, GN_B2, GFM_REST, GN_E2, GFM_HOLD, GFM_REST, GFM_REST
};
static const u8 GFM_SEWER_DRUM[32] = {
    3, 0, 0, 1, 0, 0, 2, 0,  3, 0, 0, 1, 0, 0, 1, 0,
    3, 0, 1, 0, 0, 0, 2, 0,  3, 0, 1, 0, 3, 0, 0, 0
};

/* 4: BGM_BOARHOLD — Brassy Iron March (32 steps, G Minor) */
static const u8 GFM_BOAR_LEAD[32] = {
    GN_G4, GFM_HOLD, GN_G4, GN_A4, GN_Bb4, GFM_HOLD, GN_A4, GN_G4,
    GN_F4, GFM_HOLD, GN_G4, GN_A4, GN_D4, GFM_HOLD, GFM_REST, GN_D4,
    GN_Bb4, GFM_HOLD, GN_C5, GN_D5, GN_C5, GN_Bb4, GN_A4, GN_G4,
    GN_A4, GFM_HOLD, GN_Fs4, GN_A4, GN_G4, GFM_HOLD, GFM_REST, GFM_REST
};
static const u8 GFM_BOAR_ARP[32] = {
    GN_G3, GN_Bb3, GN_D4, GN_Bb3, GN_G3, GN_Bb3, GN_D4, GN_Bb3,
    GN_F3, GN_A3, GN_C4, GN_A3, GN_D3, GN_Fs3, GN_A3, GN_Fs3,
    GN_Eb3, GN_G3, GN_Bb3, GN_G3, GN_C3, GN_Eb3, GN_G3, GN_Eb3,
    GN_D3, GN_Fs3, GN_A3, GN_Fs3, GN_G3, GN_Bb3, GN_D4, GN_G3
};
static const u8 GFM_BOAR_BASS[32] = {
    GN_G2, GN_G2, GN_D2, GN_G2, GN_G2, GN_G2, GN_F2, GN_G2,
    GN_F2, GN_F2, GN_C2, GN_F2, GN_D2, GN_D2, GN_A2, GN_D2,
    GN_Eb2, GN_Eb2, GN_Bb2, GN_Eb2, GN_C2, GN_C2, GN_G2, GN_C2,
    GN_D2, GN_D2, GN_D2, GN_D2, GN_G2, GFM_HOLD, GN_D2, GN_G2
};
static const u8 GFM_BOAR_DRUM[32] = {
    3, 1, 2, 3, 3, 1, 2, 1,  3, 1, 2, 3, 3, 2, 2, 1,
    3, 1, 2, 3, 3, 1, 2, 1,  3, 2, 2, 2, 3, 1, 2, 2
};

/* 5: BGM_SHADOW — "Eclipse of Shadow Grandma" 16-Bit Electric Rock Guitar (64 steps, C Minor) */
static const u8 GFM_SHADOW_LEAD[64] = {
    GN_C5, GFM_HOLD, GN_Eb5, GN_D5, GN_C5, GFM_HOLD, GN_B4, GN_G4,
    GN_C5, GFM_HOLD, GN_Eb5, GN_F5, GN_G5, GFM_HOLD, GFM_HOLD, GFM_REST,
    GN_G5, GFM_HOLD, GN_Fs5, GN_F5, GN_Eb5, GFM_HOLD, GN_D5, GN_C5,
    GN_B4, GFM_HOLD, GN_D5, GN_F5, GN_G5, GFM_HOLD, GN_D5, GN_B4,
    GN_C6, GFM_HOLD, GN_B5, GN_G5, GN_Gs5, GFM_HOLD, GN_G5, GN_Eb5,
    GN_F5, GFM_HOLD, GN_Eb5, GN_D5, GN_G5, GFM_HOLD, GFM_HOLD, GFM_REST,
    GN_Gs5, GFM_HOLD, GN_G5, GN_F5, GN_Eb5, GN_D5, GN_C5, GN_B4,
    GN_C5, GFM_HOLD, GN_G4, GN_B4, GN_C5, GFM_HOLD, GFM_HOLD, GFM_REST
};
static const u8 GFM_SHADOW_ARP[64] = {
    GN_C4, GN_G4, GN_Eb4, GN_G4, GN_C4, GN_G4, GN_B3, GN_G4,
    GN_Gs3, GN_Eb4, GN_C4, GN_Eb4, GN_G3, GN_D4, GN_B3, GN_D4,
    GN_C4, GN_G4, GN_Eb4, GN_Fs4, GN_F3, GN_C4, GN_Gs3, GN_C4,
    GN_G3, GN_D4, GN_B3, GN_F4, GN_G3, GN_D4, GN_B3, GN_D4,
    GN_C4, GN_G4, GN_Eb4, GN_G4, GN_Gs3, GN_Eb4, GN_C4, GN_Eb4,
    GN_F3, GN_C4, GN_Gs3, GN_C4, GN_G3, GN_D4, GN_B3, GN_F4,
    GN_Gs3, GN_Eb4, GN_F3, GN_C4, GN_G3, GN_D4, GN_B3, GN_D4,
    GN_C4, GN_G4, GN_Eb4, GN_G4, GN_C4, GFM_HOLD, GFM_REST, GFM_REST
};
static const u8 GFM_SHADOW_BASS[64] = {
    GN_C2, GN_C2, GN_C3, GN_C2, GN_C2, GN_C2, GN_B2, GN_G2,
    GN_Gs2, GN_Gs2, GN_Eb2, GN_Gs2, GN_G2, GN_G2, GN_D2, GN_G2,
    GN_C2, GN_C2, GN_C3, GN_C2, GN_F2, GN_F2, GN_C3, GN_F2,
    GN_G2, GN_G2, GN_D2, GN_F2, GN_G2, GN_G2, GN_B2, GN_G2,
    GN_C2, GN_C2, GN_C3, GN_C2, GN_Gs2, GN_Gs2, GN_Eb2, GN_Gs2,
    GN_F2, GN_F2, GN_C3, GN_F2, GN_G2, GN_G2, GN_D2, GN_G2,
    GN_Gs2, GN_Gs2, GN_F2, GN_F2, GN_G2, GN_G2, GN_B2, GN_G2,
    GN_C2, GN_C2, GN_G2, GN_B2, GN_C2, GFM_HOLD, GFM_REST, GFM_REST
};
static const u8 GFM_SHADOW_DRUM[64] = {
    3, 1, 2, 1, 3, 3, 2, 1,  3, 1, 2, 1, 3, 2, 2, 1,
    3, 1, 2, 1, 3, 3, 2, 1,  3, 1, 2, 2, 3, 2, 3, 2,
    3, 3, 2, 1, 3, 1, 2, 3,  3, 3, 2, 1, 3, 2, 2, 1,
    3, 1, 2, 1, 3, 3, 2, 2,  3, 2, 3, 2, 3, 0, 0, 0
};

/* 6: BGM_BATTLE — Whispering Meadow Battle (64 steps, A Minor) */
static const u8 GFM_BATTLE_LEAD[64] = {
    GN_A4, GFM_HOLD, GN_C5, GN_E5, GN_A5, GFM_HOLD, GN_G5, GN_E5,
    GN_D5, GN_E5, GN_F5, GN_E5, GN_D5, GN_C5, GN_B4, GFM_HOLD,
    GN_C5, GFM_HOLD, GN_E5, GN_G5, GN_C6, GFM_HOLD, GN_B5, GN_G5,
    GN_A5, GN_G5, GN_E5, GN_D5, GN_E5, GFM_HOLD, GFM_REST, GN_E5,
    GN_F5, GFM_HOLD, GN_E5, GN_D5, GN_C5, GFM_HOLD, GN_D5, GN_E5,
    GN_G5, GFM_HOLD, GN_F5, GN_E5, GN_D5, GFM_HOLD, GN_C5, GN_B4,
    GN_A4, GN_C5, GN_E5, GN_A5, GN_Gs5, GN_E5, GN_B4, GN_Gs5,
    GN_A5, GFM_HOLD, GN_E5, GN_C5, GN_A4, GFM_HOLD, GFM_REST, GFM_REST
};
static const u8 GFM_BATTLE_ARP[64] = {
    GN_A3, GN_E4, GN_C4, GN_E4, GN_A3, GN_E4, GN_C4, GN_E4,
    GN_G3, GN_D4, GN_B3, GN_D4, GN_G3, GN_D4, GN_B3, GN_D4,
    GN_C4, GN_G4, GN_E4, GN_G4, GN_C4, GN_G4, GN_E4, GN_G4,
    GN_E3, GN_B3, GN_Gs3, GN_B3, GN_E3, GN_B3, GN_E4, GN_B3,
    GN_F3, GN_C4, GN_A3, GN_C4, GN_C4, GN_G4, GN_E4, GN_G4,
    GN_G3, GN_D4, GN_B3, GN_D4, GN_D3, GN_A3, GN_F3, GN_A3,
    GN_A3, GN_E4, GN_C4, GN_E4, GN_E3, GN_B3, GN_Gs3, GN_B3,
    GN_A3, GN_E4, GN_C4, GN_E4, GN_A3, GN_C4, GN_E4, GN_G4
};
static const u8 GFM_BATTLE_BASS[64] = {
    GN_A2, GN_A2, GN_A3, GN_A2, GN_A2, GN_A2, GN_G2, GN_A2,
    GN_G2, GN_G2, GN_G3, GN_G2, GN_G2, GN_G2, GN_F2, GN_G2,
    GN_C3, GN_C3, GN_C4, GN_C3, GN_C3, GN_C3, GN_B2, GN_C3,
    GN_E2, GN_E2, GN_E3, GN_E2, GN_E2, GN_Fs2, GN_G2, GN_Gs2,
    GN_F2, GN_F2, GN_F3, GN_F2, GN_C3, GN_C3, GN_C4, GN_C3,
    GN_G2, GN_G2, GN_G3, GN_G2, GN_D2, GN_D2, GN_D3, GN_D2,
    GN_A2, GN_A2, GN_A3, GN_A2, GN_E2, GN_E2, GN_E3, GN_E2,
    GN_A2, GN_A2, GN_E2, GN_G2, GN_A2, GFM_HOLD, GFM_REST, GN_E2
};
static const u8 GFM_BATTLE_DRUM[64] = {
    3, 1, 2, 1, 3, 3, 2, 1,  3, 1, 2, 1, 3, 1, 2, 2,
    3, 1, 2, 1, 3, 3, 2, 1,  3, 1, 2, 1, 3, 2, 2, 1,
    3, 1, 2, 1, 3, 3, 2, 1,  3, 1, 2, 1, 3, 1, 2, 1,
    3, 1, 2, 1, 3, 3, 2, 1,  3, 2, 3, 2, 3, 0, 2, 2
};

/* 7: BGM_BOSS — Briar Warden Boss (64 steps, D Minor) */
static const u8 GFM_BOSS_LEAD[64] = {
    GN_D5, GFM_HOLD, GN_Eb5, GN_D5, GN_C5, GN_Bb4, GN_A4, GFM_HOLD,
    GN_D5, GN_F5, GN_A5, GFM_HOLD, GN_G5, GN_F5, GN_E5, GFM_HOLD,
    GN_F5, GFM_HOLD, GN_G5, GN_F5, GN_E5, GN_D5, GN_Cs5, GFM_HOLD,
    GN_A4, GN_Cs5, GN_E5, GN_G5, GN_F5, GN_E5, GN_D5, GFM_HOLD,
    GN_Bb5, GFM_HOLD, GN_A5, GN_G5, GN_F5, GFM_HOLD, GN_G5, GN_A5,
    GN_G5, GFM_HOLD, GN_F5, GN_E5, GN_D5, GFM_HOLD, GN_E5, GN_F5,
    GN_E5, GN_F5, GN_G5, GN_A5, GN_Bb5, GN_A5, GN_G5, GN_E5,
    GN_A5, GFM_HOLD, GFM_HOLD, GN_G5, GN_F5, GN_E5, GN_D5, GFM_HOLD
};
static const u8 GFM_BOSS_ARP[64] = {
    GN_D4, GN_A3, GN_F4, GN_A3, GN_D4, GN_A3, GN_Eb4, GN_A3,
    GN_D4, GN_A3, GN_F4, GN_A3, GN_C4, GN_G3, GN_E4, GN_G3,
    GN_Bb3, GN_F3, GN_D4, GN_F3, GN_A3, GN_E3, GN_Cs4, GN_E3,
    GN_A3, GN_E3, GN_Cs4, GN_E3, GN_D4, GN_A3, GN_F4, GN_A3,
    GN_Bb3, GN_F4, GN_D4, GN_F4, GN_F3, GN_C4, GN_A3, GN_C4,
    GN_G3, GN_D4, GN_Bb3, GN_D4, GN_D4, GN_A3, GN_F4, GN_A3,
    GN_C4, GN_G4, GN_E4, GN_G4, GN_A3, GN_E4, GN_Cs4, GN_E4,
    GN_A3, GN_Cs4, GN_E4, GN_G4, GN_F4, GN_E4, GN_D4, GN_A3
};
static const u8 GFM_BOSS_BASS[64] = {
    GN_D2, GN_D2, GN_D3, GN_D2, GN_Eb2, GN_D2, GN_C2, GN_D2,
    GN_D2, GN_D2, GN_D3, GN_D2, GN_C2, GN_C2, GN_C3, GN_C2,
    GN_Bb2, GN_Bb2, GN_Bb2, GN_A2, GN_A2, GN_A2, GN_A3, GN_A2,
    GN_A2, GN_G2, GN_F2, GN_E2, GN_D2, GN_D2, GN_A2, GN_D2,
    GN_Bb2, GN_Bb2, GN_Bb2, GN_Bb2, GN_F2, GN_F2, GN_F3, GN_F2,
    GN_G2, GN_G2, GN_G3, GN_G2, GN_D2, GN_D2, GN_D3, GN_D2,
    GN_C3, GN_C3, GN_C3, GN_C3, GN_A2, GN_A2, GN_A3, GN_A2,
    GN_A2, GN_A2, GN_A2, GN_G2, GN_F2, GN_E2, GN_D2, GN_A2
};
static const u8 GFM_BOSS_DRUM[64] = {
    3, 3, 2, 1, 3, 1, 2, 3,  3, 3, 2, 1, 3, 2, 2, 2,
    3, 3, 2, 1, 3, 1, 2, 3,  3, 1, 2, 1, 3, 2, 3, 2,
    3, 3, 2, 1, 3, 1, 2, 3,  3, 3, 2, 1, 3, 2, 2, 1,
    3, 1, 2, 1, 3, 3, 2, 2,  3, 2, 3, 2, 2, 2, 3, 2
};

/* 8: BGM_VICTORY — Bright C Major Celebration (32 steps) */
static const u8 GFM_VICTORY_LEAD[32] = {
    GN_C5, GN_C5, GN_C5, GFM_HOLD, GN_C5, GFM_HOLD, GN_G4, GN_A4,
    GN_B4, GFM_HOLD, GN_C5, GFM_HOLD, GN_D5, GN_E5, GN_G5, GFM_HOLD,
    GN_E5, GN_C5, GN_D5, GN_E5, GN_F5, GFM_HOLD, GN_E5, GN_D5,
    GN_C5, GFM_HOLD, GN_E5, GN_G5, GN_C6, GFM_HOLD, GFM_HOLD, GFM_REST
};
static const u8 GFM_VICTORY_ARP[32] = {
    GN_C4, GN_E4, GN_G4, GN_E4, GN_C4, GN_E4, GN_G4, GN_E4,
    GN_G3, GN_B3, GN_D4, GN_B3, GN_G3, GN_B3, GN_D4, GN_B3,
    GN_A3, GN_C4, GN_E4, GN_C4, GN_F3, GN_A3, GN_C4, GN_A3,
    GN_G3, GN_C4, GN_E4, GN_G4, GN_C5, GN_G4, GN_E4, GN_C4
};
static const u8 GFM_VICTORY_BASS[32] = {
    GN_C3, GFM_REST, GN_G2, GFM_REST, GN_C3, GFM_REST, GN_G2, GFM_REST,
    GN_G2, GFM_REST, GN_D3, GFM_REST, GN_G2, GFM_REST, GN_B2, GFM_REST,
    GN_A2, GFM_REST, GN_E3, GFM_REST, GN_F2, GFM_REST, GN_C3, GFM_REST,
    GN_G2, GFM_REST, GN_G2, GFM_REST, GN_C3, GFM_HOLD, GN_G2, GN_C3
};
static const u8 GFM_VICTORY_DRUM[32] = {
    3, 2, 2, 1, 3, 1, 2, 1,  3, 1, 2, 1, 3, 2, 2, 1,
    3, 1, 2, 1, 3, 1, 2, 1,  3, 1, 2, 2, 3, 1, 2, 1
};

/* 9: BGM_CINEMA_WONDER — "Beyond the Hollow Oak" Heroic 90s Anime JRPG Anthem (64 steps, D Major, 172ms) */
static const u8 GFM_WONDER_LEAD[64] = {
    GN_D5, GFM_HOLD, GN_Fs5, GN_A5, GN_B5, GFM_HOLD, GN_A5, GN_Fs5,
    GN_E5, GFM_HOLD, GN_D5, GN_B4, GN_A4, GFM_HOLD, GN_B4, GN_D5,
    GN_G5, GFM_HOLD, GN_Fs5, GN_E5, GN_Fs5, GFM_HOLD, GN_A5, GFM_HOLD,
    GN_G5, GN_Fs5, GN_E5, GN_D5, GN_E5, GFM_HOLD, GN_Fs5, GN_G5,
    GN_A5, GFM_HOLD, GFM_HOLD, GN_Fs5, GN_B5, GFM_HOLD, GN_A5, GN_G5,
    GN_A5, GFM_HOLD, GN_Fs5, GN_E5, GN_D5, GFM_HOLD, GN_B4, GN_D5,
    GN_G5, GFM_HOLD, GN_A5, GN_B5, GN_A5, GFM_HOLD, GN_G5, GN_Fs5,
    GN_E5, GFM_HOLD, GN_Fs5, GN_E5, GN_D5, GFM_HOLD, GFM_HOLD, GFM_REST
};
static const u8 GFM_WONDER_ARP[64] = {
    GN_D4, GN_Fs4, GN_A4, GN_D5, GN_A3, GN_Cs4, GN_E4, GN_A4,
    GN_B3, GN_D4, GN_Fs4, GN_B4, GN_Fs3, GN_A3, GN_Cs4, GN_Fs4,
    GN_G3, GN_B3, GN_D4, GN_G4, GN_D4, GN_Fs4, GN_A4, GN_D5,
    GN_E3, GN_G3, GN_B3, GN_E4, GN_A3, GN_Cs4, GN_E4, GN_G4,
    GN_D4, GN_Fs4, GN_A4, GN_D5, GN_G3, GN_B3, GN_D4, GN_G4,
    GN_A3, GN_Cs4, GN_E4, GN_A4, GN_B3, GN_D4, GN_Fs4, GN_B4,
    GN_G3, GN_B3, GN_D4, GN_G4, GN_A3, GN_Cs4, GN_E4, GN_A4,
    GN_A3, GN_Cs4, GN_E4, GN_G4, GN_D4, GN_Fs4, GN_A4, GN_D5
};
static const u8 GFM_WONDER_BASS[64] = {
    GN_D2, GFM_HOLD, GN_D3, GN_A2, GN_Cs2, GFM_HOLD, GN_A2, GN_Cs3,
    GN_B2, GFM_HOLD, GN_Fs2, GN_B2, GN_Fs2, GFM_HOLD, GN_Cs3, GN_Fs2,
    GN_G2, GFM_HOLD, GN_G3, GN_D2, GN_Fs2, GFM_HOLD, GN_D3, GN_Fs2,
    GN_E2, GFM_HOLD, GN_B2, GN_G2, GN_A2, GFM_HOLD, GN_E2, GN_A2,
    GN_D2, GFM_HOLD, GN_D3, GN_A2, GN_G2, GFM_HOLD, GN_G3, GN_D2,
    GN_A2, GFM_HOLD, GN_E2, GN_A2, GN_B2, GFM_HOLD, GN_Fs2, GN_B2,
    GN_G2, GFM_HOLD, GN_D2, GN_G2, GN_A2, GFM_HOLD, GN_E2, GN_A2,
    GN_A2, GN_G2, GN_Fs2, GN_E2, GN_D2, GFM_HOLD, GN_A2, GFM_REST
};
static const u8 GFM_WONDER_DRUM[64] = {
    3, 1, 2, 1, 3, 1, 2, 1,  3, 1, 2, 1, 3, 1, 2, 1,
    3, 1, 2, 1, 3, 3, 2, 1,  3, 1, 2, 1, 3, 2, 2, 1,
    3, 1, 2, 1, 3, 3, 2, 1,  3, 1, 2, 1, 3, 1, 2, 1,
    3, 1, 2, 1, 3, 3, 2, 1,  3, 1, 2, 2, 3, 0, 1, 0
};

/* 10: BGM_CINEMA_LULLABY — "Lantern Lullaby" (64 steps, F Major) */
static const u8 GFM_LULLABY_LEAD[64] = {
    GN_A4, GFM_HOLD, GN_C5, GFM_HOLD, GN_D5, GFM_HOLD, GN_C5, GN_A4,
    GN_G4, GFM_HOLD, GN_A4, GFM_HOLD, GN_F4, GFM_HOLD, GFM_REST, GFM_REST,
    GN_Bb4, GFM_HOLD, GN_D5, GFM_HOLD, GN_C5, GFM_HOLD, GN_A4, GN_G4,
    GN_A4, GFM_HOLD, GFM_HOLD, GFM_HOLD, GFM_REST, GFM_REST, GN_G4, GN_A4,
    GN_C5, GFM_HOLD, GN_F5, GFM_HOLD, GN_E5, GFM_HOLD, GN_D5, GN_C5,
    GN_D5, GFM_HOLD, GN_C5, GN_A4, GN_G4, GFM_HOLD, GFM_REST, GN_G4,
    GN_A4, GFM_HOLD, GN_Bb4, GN_A4, GN_G4, GFM_HOLD, GN_E4, GN_G4,
    GN_F4, GFM_HOLD, GFM_HOLD, GFM_HOLD, GFM_REST, GFM_REST, GFM_REST, GFM_REST
};
static const u8 GFM_LULLABY_ARP[64] = {
    GN_F3, GN_A3, GN_C4, GN_F4, GN_Bb3, GN_D4, GN_F4, GN_D4,
    GN_C4, GN_E4, GN_G4, GN_E4, GN_F3, GN_A3, GN_C4, GN_A3,
    GN_Bb3, GN_D4, GN_F4, GN_D4, GN_A3, GN_C4, GN_F4, GN_C4,
    GN_D3, GN_F3, GN_A3, GN_D4, GN_C4, GN_E4, GN_G4, GN_C4,
    GN_F3, GN_A3, GN_C4, GN_F4, GN_C4, GN_E4, GN_G4, GN_E4,
    GN_Bb3, GN_D4, GN_F4, GN_D4, GN_C4, GN_E4, GN_G4, GN_E4,
    GN_D3, GN_F3, GN_A3, GN_D4, GN_C4, GN_E4, GN_G4, GN_Bb4,
    GN_F3, GN_A3, GN_C4, GN_F4, GN_C4, GN_A3, GN_F3, GFM_REST
};
static const u8 GFM_LULLABY_BASS[64] = {
    GN_F2, GFM_HOLD, GFM_HOLD, GFM_HOLD, GN_Bb2, GFM_HOLD, GFM_HOLD, GFM_HOLD,
    GN_C3, GFM_HOLD, GFM_HOLD, GFM_HOLD, GN_F2, GFM_HOLD, GFM_HOLD, GFM_HOLD,
    GN_Bb2, GFM_HOLD, GFM_HOLD, GFM_HOLD, GN_A2, GFM_HOLD, GFM_HOLD, GFM_HOLD,
    GN_D2, GFM_HOLD, GFM_HOLD, GFM_HOLD, GN_C3, GFM_HOLD, GFM_HOLD, GFM_HOLD,
    GN_F2, GFM_HOLD, GFM_HOLD, GFM_HOLD, GN_C3, GFM_HOLD, GFM_HOLD, GFM_HOLD,
    GN_Bb2, GFM_HOLD, GFM_HOLD, GFM_HOLD, GN_C3, GFM_HOLD, GFM_HOLD, GFM_HOLD,
    GN_D2, GFM_HOLD, GFM_HOLD, GFM_HOLD, GN_C3, GFM_HOLD, GFM_HOLD, GFM_HOLD,
    GN_F2, GFM_HOLD, GFM_HOLD, GFM_HOLD, GFM_REST, GFM_REST, GFM_REST, GFM_REST
};
static const u8 GFM_LULLABY_DRUM[64] = {
    0, 0, 1, 0, 0, 0, 0, 0,  0, 0, 1, 0, 0, 0, 0, 0,
    0, 0, 1, 0, 0, 0, 0, 0,  0, 0, 1, 0, 0, 0, 0, 0,
    3, 0, 1, 0, 0, 0, 1, 0,  3, 0, 1, 0, 0, 0, 1, 0,
    3, 0, 1, 0, 0, 0, 1, 0,  0, 0, 0, 0, 0, 0, 0, 0
};

/* 11: BGM_DESERT — Sands of Babana (D Phrygian caravan sway, 32 steps) */
static const u8 GFM_DESERT_LEAD[32] = {
    GN_D4, GN_E4, GN_F4, GFM_HOLD, GN_A4, GN_G4, GN_F4, GN_E4,
    GN_D4, GFM_HOLD, GN_C4, GN_D4, GN_E4, GFM_HOLD, GFM_REST, GN_E4,
    GN_F4, GN_G4, GN_A4, GFM_HOLD, GN_Bb4, GN_A4, GN_G4, GN_F4,
    GN_E4, GN_F4, GN_E4, GN_D4, GN_D4, GFM_HOLD, GFM_REST, GFM_REST
};
static const u8 GFM_DESERT_ARP[32] = {
    GN_D3, GN_A3, GN_F3, GN_A3, GN_D3, GN_A3, GN_F3, GN_A3,
    GN_D3, GN_A3, GN_E3, GN_A3, GN_C4, GN_A3, GN_E3, GN_A3,
    GN_F3, GN_C4, GN_A3, GN_C4, GN_Bb3, GN_F4, GN_D4, GN_F4,
    GN_A3, GN_E4, GN_C4, GN_E4, GN_D3, GN_A3, GN_F3, GN_A3
};
static const u8 GFM_DESERT_BASS[32] = {
    GN_D2, GFM_HOLD, GN_A2, GFM_REST, GN_D2, GFM_HOLD, GN_A2, GFM_REST,
    GN_D2, GFM_HOLD, GN_A2, GFM_REST, GN_C3, GFM_HOLD, GN_A2, GFM_REST,
    GN_F2, GFM_HOLD, GN_C3, GFM_REST, GN_Bb2, GFM_HOLD, GN_F2, GFM_REST,
    GN_A2, GFM_HOLD, GN_E2, GFM_REST, GN_D2, GFM_HOLD, GN_A2, GFM_REST
};
static const u8 GFM_DESERT_DRUM[32] = {
    3, 0, 1, 2, 3, 0, 1, 0,  3, 0, 1, 2, 3, 1, 2, 1,
    3, 0, 1, 2, 3, 0, 1, 0,  3, 1, 2, 1, 3, 0, 1, 0
};

/* 12: BGM_PARADISE — Suncrest Coral Reefs (32 steps, C Major) */
static const u8 GFM_PARADISE_LEAD[32] = {
    GN_E4, GN_G4, GN_C5, GFM_HOLD, GN_B4, GN_A4, GN_G4, GFM_REST,
    GN_F4, GN_A4, GN_D5, GFM_HOLD, GN_C5, GN_B4, GN_A4, GN_G4,
    GN_E4, GN_G4, GN_C5, GN_D5, GN_E5, GFM_HOLD, GN_D5, GN_C5,
    GN_A4, GN_B4, GN_C5, GFM_HOLD, GN_G4, GFM_HOLD, GFM_REST, GFM_REST
};
static const u8 GFM_PARADISE_ARP[32] = {
    GN_C4, GN_E4, GN_G4, GN_E4, GN_C4, GN_E4, GN_G4, GN_E4,
    GN_F3, GN_A3, GN_C4, GN_A3, GN_G3, GN_B3, GN_D4, GN_B3,
    GN_C4, GN_E4, GN_G4, GN_E4, GN_A3, GN_C4, GN_E4, GN_C4,
    GN_F3, GN_A3, GN_G3, GN_B3, GN_C4, GN_E4, GN_G4, GN_E4
};
static const u8 GFM_PARADISE_BASS[32] = {
    GN_C3, GFM_REST, GN_G2, GFM_HOLD, GN_C3, GFM_REST, GN_G2, GFM_HOLD,
    GN_F2, GFM_REST, GN_C3, GFM_HOLD, GN_G2, GFM_REST, GN_D3, GFM_HOLD,
    GN_C3, GFM_REST, GN_G2, GFM_HOLD, GN_A2, GFM_REST, GN_E3, GFM_HOLD,
    GN_F2, GFM_REST, GN_G2, GFM_HOLD, GN_C3, GFM_HOLD, GFM_REST, GFM_REST
};
static const u8 GFM_PARADISE_DRUM[32] = {
    3, 0, 1, 0, 2, 0, 1, 1,  3, 0, 1, 0, 2, 0, 1, 0,
    3, 0, 1, 0, 2, 0, 1, 1,  3, 0, 2, 1, 3, 0, 1, 0
};

/* 13: BGM_FROST — Frostmere North (32 steps, C Major winter chimes) */
static const u8 GFM_FROST_LEAD[32] = {
    GN_G4, GFM_HOLD, GN_C5, GN_B4, GN_A4, GFM_HOLD, GN_G4, GFM_REST,
    GN_F4, GN_G4, GN_A4, GN_C5, GN_B4, GFM_HOLD, GN_G4, GFM_REST,
    GN_E5, GFM_HOLD, GN_D5, GN_C5, GN_A4, GFM_HOLD, GN_F4, GN_A4,
    GN_G4, GN_C5, GN_B4, GN_D5, GN_C5, GFM_HOLD, GFM_REST, GFM_REST
};
static const u8 GFM_FROST_ARP[32] = {
    GN_C4, GN_G4, GN_E4, GN_G4, GN_A3, GN_E4, GN_C4, GN_E4,
    GN_F3, GN_C4, GN_A3, GN_C4, GN_G3, GN_D4, GN_B3, GN_D4,
    GN_C4, GN_G4, GN_E4, GN_G4, GN_F3, GN_C4, GN_A3, GN_C4,
    GN_G3, GN_D4, GN_G3, GN_B3, GN_C4, GN_E4, GN_G4, GN_C5
};
static const u8 GFM_FROST_BASS[32] = {
    GN_C3, GFM_HOLD, GFM_HOLD, GFM_REST, GN_A2, GFM_HOLD, GFM_HOLD, GFM_REST,
    GN_F2, GFM_HOLD, GFM_HOLD, GFM_REST, GN_G2, GFM_HOLD, GFM_HOLD, GFM_REST,
    GN_C3, GFM_HOLD, GFM_HOLD, GFM_REST, GN_F2, GFM_HOLD, GFM_HOLD, GFM_REST,
    GN_G2, GFM_HOLD, GN_G2, GFM_HOLD, GN_C3, GFM_HOLD, GFM_REST, GFM_REST
};
static const u8 GFM_FROST_DRUM[32] = {
    0, 0, 1, 0, 0, 0, 1, 0,  0, 0, 1, 0, 0, 0, 1, 0,
    3, 0, 1, 0, 0, 0, 1, 0,  3, 0, 1, 0, 1, 0, 0, 0
};

/* 14: BGM_JUNGLE — Canopy Wilds (32 steps, A Pentatonic groove) */
static const u8 GFM_JUNGLE_LEAD[32] = {
    GN_A4, GN_C5, GN_D5, GFM_REST, GN_E5, GN_D5, GN_C5, GN_A4,
    GN_G4, GN_A4, GN_C5, GFM_HOLD, GN_A4, GFM_REST, GN_G4, GN_E4,
    GN_A4, GN_C5, GN_D5, GN_E5, GN_G5, GFM_HOLD, GN_E5, GN_D5,
    GN_C5, GN_D5, GN_C5, GN_A4, GN_A4, GFM_HOLD, GFM_REST, GFM_REST
};
static const u8 GFM_JUNGLE_ARP[32] = {
    GN_A3, GN_E4, GN_C4, GN_E4, GN_D4, GN_A3, GN_C4, GN_E4,
    GN_G3, GN_D4, GN_B3, GN_D4, GN_A3, GN_E4, GN_C4, GN_A3,
    GN_A3, GN_E4, GN_C4, GN_E4, GN_C4, GN_G4, GN_E4, GN_G4,
    GN_G3, GN_D4, GN_E3, GN_B3, GN_A3, GN_C4, GN_E4, GN_A3
};
static const u8 GFM_JUNGLE_BASS[32] = {
    GN_A2, GFM_REST, GN_E2, GN_A2, GN_D2, GFM_REST, GN_A2, GN_D2,
    GN_G2, GFM_REST, GN_D2, GN_G2, GN_A2, GFM_REST, GN_E2, GN_G2,
    GN_A2, GFM_REST, GN_E2, GN_A2, GN_C3, GFM_REST, GN_G2, GN_C3,
    GN_G2, GFM_REST, GN_E2, GN_G2, GN_A2, GFM_HOLD, GFM_REST, GFM_REST
};
static const u8 GFM_JUNGLE_DRUM[32] = {
    3, 1, 2, 1, 3, 2, 1, 1,  3, 1, 2, 3, 3, 1, 2, 1,
    3, 1, 2, 1, 3, 2, 1, 1,  3, 2, 2, 1, 3, 1, 2, 0
};

/* 15: BGM_VOLCANO — Cinderpeak Caldera (32 steps, D Minor march) */
static const u8 GFM_VOLCANO_LEAD[32] = {
    GN_D4, GFM_HOLD, GN_F4, GN_E4, GN_D4, GFM_HOLD, GN_A3, GFM_REST,
    GN_Bb3, GFM_HOLD, GN_C4, GN_D4, GN_E4, GFM_HOLD, GFM_REST, GFM_REST,
    GN_F4, GFM_HOLD, GN_G4, GN_F4, GN_E4, GFM_HOLD, GN_D4, GN_C4,
    GN_D4, GN_E4, GN_F4, GN_E4, GN_D4, GFM_HOLD, GFM_REST, GFM_REST
};
static const u8 GFM_VOLCANO_ARP[32] = {
    GN_D3, GN_A3, GN_D3, GN_A3, GN_D3, GN_F3, GN_A3, GN_F3,
    GN_Bb2, GN_F3, GN_Bb2, GN_F3, GN_A2, GN_E3, GN_A2, GN_E3,
    GN_D3, GN_A3, GN_F3, GN_A3, GN_C3, GN_G3, GN_E3, GN_G3,
    GN_Bb2, GN_F3, GN_A2, GN_E3, GN_D3, GN_A3, GN_D3, GFM_REST
};
static const u8 GFM_VOLCANO_BASS[32] = {
    GN_D2, GN_D2, GN_A2, GN_D2, GN_D2, GN_D2, GN_F2, GN_D2,
    GN_Bb2, GN_Bb2, GN_F2, GN_Bb2, GN_A2, GN_A2, GN_E2, GN_A2,
    GN_D2, GN_D2, GN_F2, GN_D2, GN_C3, GN_C3, GN_G2, GN_C3,
    GN_Bb2, GN_Bb2, GN_A2, GN_A2, GN_D2, GFM_HOLD, GN_A2, GN_D2
};
static const u8 GFM_VOLCANO_DRUM[32] = {
    3, 0, 2, 3, 3, 0, 2, 1,  3, 0, 2, 3, 3, 2, 2, 1,
    3, 0, 2, 3, 3, 0, 2, 1,  3, 2, 3, 2, 3, 0, 2, 2
};

/* 16: BGM_TECH — Aetheris Citadel (32 steps, E Minor crystalline synth) */
static const u8 GFM_TECH_LEAD[32] = {
    GN_E5, GFM_REST, GN_B4, GN_E5, GN_G5, GFM_HOLD, GN_F5, GN_E5,
    GN_D5, GFM_REST, GN_A4, GN_D5, GN_E5, GFM_HOLD, GFM_REST, GFM_REST,
    GN_C5, GN_E5, GN_G5, GN_A5, GN_G5, GFM_HOLD, GN_E5, GN_D5,
    GN_E5, GN_G5, GN_F5, GN_D5, GN_E5, GFM_HOLD, GFM_REST, GFM_REST
};
static const u8 GFM_TECH_ARP[32] = {
    GN_E4, GN_B4, GN_E4, GN_G4, GN_E4, GN_B4, GN_G4, GN_B4,
    GN_D4, GN_A4, GN_D4, GN_F4, GN_E4, GN_B4, GN_G4, GN_B4,
    GN_C4, GN_G4, GN_E4, GN_G4, GN_D4, GN_A4, GN_F4, GN_A4,
    GN_E4, GN_B4, GN_D4, GN_A4, GN_E4, GN_G4, GN_B4, GN_E5
};
static const u8 GFM_TECH_BASS[32] = {
    GN_E2, GN_E3, GN_E2, GN_E3, GN_E2, GN_E3, GN_G2, GN_E2,
    GN_D2, GN_D3, GN_D2, GN_D3, GN_E2, GN_E3, GN_B2, GN_E2,
    GN_C3, GN_C3, GN_G2, GN_C3, GN_D2, GN_D3, GN_A2, GN_D2,
    GN_E2, GN_E3, GN_D2, GN_D3, GN_E2, GFM_HOLD, GN_B2, GN_E2
};
static const u8 GFM_TECH_DRUM[32] = {
    3, 1, 1, 2, 3, 1, 1, 2,  3, 1, 1, 2, 3, 1, 2, 1,
    3, 1, 1, 2, 3, 1, 1, 2,  3, 1, 2, 1, 3, 1, 2, 1
};

/* 17: BGM_HEARTLAND — "Meadows of Evertale" Pastoral Overworld Theme (64 steps, C Major, 225ms) */
static const u8 GFM_HEARTLAND_LEAD[64] = {
    GN_E5, GFM_HOLD, GN_G5, GN_A5, GN_G5, GFM_HOLD, GN_E5, GN_D5,
    GN_D5, GFM_HOLD, GN_B4, GN_G4, GN_A4, GFM_HOLD, GN_B4, GFM_HOLD,
    GN_C5, GFM_HOLD, GN_E5, GN_G5, GN_E5, GFM_HOLD, GN_C5, GN_B4,
    GN_A4, GFM_HOLD, GN_C5, GN_D5, GN_D5, GFM_HOLD, GFM_HOLD, GFM_REST,

    GN_F5, GFM_HOLD, GN_E5, GN_D5, GN_C5, GFM_HOLD, GN_A4, GN_C5,
    GN_B4, GFM_HOLD, GN_D5, GN_E5, GN_C5, GFM_HOLD, GN_A4, GFM_HOLD,
    GN_D5, GFM_HOLD, GN_E5, GN_F5, GN_E5, GFM_HOLD, GN_D5, GN_B4,
    GN_C5, GFM_HOLD, GFM_HOLD, GFM_HOLD, GN_G4, GFM_HOLD, GFM_REST, GFM_REST
};
static const u8 GFM_HEARTLAND_ARP[64] = {
    GN_C4, GN_E4, GN_G4, GN_C5, GN_G4, GN_E4, GN_C4, GN_G4,
    GN_B3, GN_D4, GN_G4, GN_B4, GN_G4, GN_D4, GN_B3, GN_G4,
    GN_A3, GN_C4, GN_E4, GN_A4, GN_G4, GN_E4, GN_C4, GN_E4,
    GN_F3, GN_A3, GN_C4, GN_F4, GN_G3, GN_B3, GN_D4, GN_G4,

    GN_F3, GN_A3, GN_C4, GN_E4, GN_C4, GN_A3, GN_F3, GN_C4,
    GN_E3, GN_G3, GN_B3, GN_E4, GN_A3, GN_C4, GN_E4, GN_A4,
    GN_D3, GN_F3, GN_A3, GN_D4, GN_G3, GN_B3, GN_D4, GN_F4,
    GN_C4, GN_E4, GN_G4, GN_D5, GN_C5, GN_G4, GN_E4, GN_C4
};
static const u8 GFM_HEARTLAND_BASS[64] = {
    GN_C3, GFM_HOLD, GFM_HOLD, GN_G2, GN_C3, GFM_HOLD, GN_G2, GFM_REST,
    GN_B2, GFM_HOLD, GFM_HOLD, GN_G2, GN_B2, GFM_HOLD, GN_G2, GFM_REST,
    GN_A2, GFM_HOLD, GFM_HOLD, GN_E3, GN_A2, GFM_HOLD, GN_E2, GFM_REST,
    GN_F2, GFM_HOLD, GN_C3, GFM_HOLD, GN_G2, GFM_HOLD, GN_D3, GFM_REST,

    GN_F2, GFM_HOLD, GFM_HOLD, GN_C3, GN_F2, GFM_HOLD, GN_C3, GFM_REST,
    GN_E2, GFM_HOLD, GN_B2, GFM_HOLD, GN_A2, GFM_HOLD, GN_E3, GFM_REST,
    GN_D2, GFM_HOLD, GN_A2, GFM_HOLD, GN_G2, GFM_HOLD, GN_D3, GFM_REST,
    GN_C3, GFM_HOLD, GN_G2, GFM_HOLD, GN_C2, GFM_HOLD, GFM_REST, GFM_REST
};
static const u8 GFM_HEARTLAND_DRUM[64] = {
    3, 0, 0, 1, 0, 0, 1, 0,  0, 0, 0, 1, 0, 0, 1, 0,
    3, 0, 0, 1, 0, 0, 1, 0,  0, 0, 1, 0, 0, 0, 1, 0,
    3, 0, 0, 1, 0, 0, 1, 0,  0, 0, 0, 1, 0, 0, 1, 0,
    3, 0, 0, 1, 0, 0, 1, 0,  3, 0, 0, 0, 0, 0, 0, 0
};

/* 18: BGM_PROLOGUE — "Stillness of Alderbrook" Slow Melodic Opening (64 steps, D Major, 285ms) */
static const u8 GFM_PROLOGUE_LEAD[64] = {
    GN_A4, GFM_HOLD, GFM_HOLD, GN_Fs4, GN_A4, GFM_HOLD, GN_D5, GFM_HOLD,
    GN_Cs5, GFM_HOLD, GFM_HOLD, GN_B4, GN_A4, GFM_HOLD, GN_Fs4, GFM_REST,
    GN_G4, GFM_HOLD, GN_B4, GN_D5, GN_Cs5, GFM_HOLD, GN_B4, GN_A4,
    GN_E4, GFM_HOLD, GFM_HOLD, GN_Fs4, GN_E4, GFM_HOLD, GFM_REST, GFM_REST,

    GN_Fs5, GFM_HOLD, GFM_HOLD, GN_E5, GN_D5, GFM_HOLD, GN_A4, GFM_HOLD,
    GN_B4, GFM_HOLD, GN_D5, GN_Fs5, GN_E5, GFM_HOLD, GN_D5, GFM_REST,
    GN_E5, GFM_HOLD, GN_D5, GN_B4, GN_Cs5, GFM_HOLD, GN_A4, GN_B4,
    GN_D5, GFM_HOLD, GFM_HOLD, GFM_HOLD, GN_A4, GFM_HOLD, GFM_REST, GFM_REST
};
static const u8 GFM_PROLOGUE_ARP[64] = {
    GN_D4, GFM_REST, GN_A4, GFM_REST, GN_Fs4, GFM_REST, GN_A4, GFM_REST,
    GN_B3, GFM_REST, GN_Fs4, GFM_REST, GN_D4, GFM_REST, GN_Fs4, GFM_REST,
    GN_G3, GFM_REST, GN_D4, GFM_REST, GN_B3, GFM_REST, GN_D4, GFM_REST,
    GN_A3, GFM_REST, GN_E4, GFM_REST, GN_Cs4, GFM_REST, GN_E4, GFM_REST,

    GN_D4, GFM_REST, GN_A4, GFM_REST, GN_Fs4, GFM_REST, GN_D5, GFM_REST,
    GN_G3, GFM_REST, GN_D4, GFM_REST, GN_B3, GFM_REST, GN_G4, GFM_REST,
    GN_E3, GFM_REST, GN_B3, GFM_REST, GN_A3, GFM_REST, GN_E4, GFM_REST,
    GN_D4, GFM_REST, GN_Fs4, GFM_REST, GN_A4, GFM_REST, GN_Fs4, GFM_REST
};
static const u8 GFM_PROLOGUE_BASS[64] = {
    GN_D2, GFM_HOLD, GFM_HOLD, GFM_HOLD, GN_A2, GFM_HOLD, GFM_HOLD, GFM_REST,
    GN_B2, GFM_HOLD, GFM_HOLD, GFM_HOLD, GN_Fs2, GFM_HOLD, GFM_HOLD, GFM_REST,
    GN_G2, GFM_HOLD, GFM_HOLD, GFM_HOLD, GN_D2, GFM_HOLD, GFM_HOLD, GFM_REST,
    GN_A2, GFM_HOLD, GFM_HOLD, GFM_HOLD, GN_E2, GFM_HOLD, GFM_HOLD, GFM_REST,

    GN_D2, GFM_HOLD, GFM_HOLD, GFM_HOLD, GN_Fs2, GFM_HOLD, GFM_HOLD, GFM_REST,
    GN_G2, GFM_HOLD, GFM_HOLD, GFM_HOLD, GN_B2, GFM_HOLD, GFM_HOLD, GFM_REST,
    GN_E2, GFM_HOLD, GFM_HOLD, GFM_HOLD, GN_A2, GFM_HOLD, GFM_HOLD, GFM_REST,
    GN_D2, GFM_HOLD, GFM_HOLD, GFM_HOLD, GN_A2, GFM_HOLD, GFM_REST, GFM_REST
};
static const u8 GFM_PROLOGUE_DRUM[64] = {
    0, 0, 0, 0, 0, 0, 0, 0,  0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0,  0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0,  0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0,  0, 0, 0, 0, 0, 0, 0, 0
};

/* 19: BGM_VORTEX — "Astral Rift" First-Person Mode 7 Portal Vortex (D Lydian Spiral, 64 steps, 110ms) */
static const u8 GFM_VORTEX_LEAD[64] = {
    GN_D5, GN_E5, GN_Fs5, GN_A5, GN_B5, GN_A5, GN_Fs5, GN_E5,
    GN_E5, GN_Fs5, GN_A5, GN_B5, GN_D6, GN_B5, GN_A5, GN_Fs5,
    GN_E5, GN_Fs5, GN_Gs5, GN_B5, GN_D6, GN_B5, GN_Gs5, GN_Fs5,
    GN_Fs5, GN_Gs5, GN_A5, GN_B5, GN_C6, GN_B5, GN_A5, GN_Gs5,

    GN_G5, GN_A5, GN_B5, GN_D6, GN_C6, GN_B5, GN_A5, GN_G5,
    GN_A5, GN_B5, GN_C6, GN_D6, GN_C6, GN_B5, GN_A5, GN_Fs5,
    GN_D6, GN_B5, GN_A5, GN_Fs5, GN_D6, GN_B5, GN_A5, GN_E5,
    GN_D6, GFM_HOLD, GN_C6, GN_B5, GN_A5, GN_Fs5, GN_E5, GN_D5
};
static const u8 GFM_VORTEX_ARP[64] = {
    GN_D4, GN_A4, GN_E5, GN_A4, GN_D4, GN_A4, GN_Fs5, GN_A4,
    GN_D4, GN_A4, GN_E5, GN_A4, GN_Fs4, GN_A4, GN_E5, GN_A4,
    GN_E4, GN_B4, GN_Fs5, GN_B4, GN_E4, GN_B4, GN_Gs5, GN_B4,
    GN_Fs4, GN_Cs5, GN_Gs5, GN_Cs5, GN_Fs4, GN_C5, GN_A5, GN_C5,

    GN_G4, GN_D5, GN_A5, GN_D5, GN_G4, GN_D5, GN_B5, GN_D5,
    GN_A4, GN_E5, GN_B5, GN_E5, GN_A4, GN_E5, GN_C6, GN_E5,
    GN_B4, GN_Fs5, GN_D6, GN_Fs5, GN_A4, GN_E5, GN_C6, GN_E5,
    GN_G4, GN_D5, GN_B5, GN_D5, GN_A4, GN_E5, GN_A5, GN_E5
};
static const u8 GFM_VORTEX_BASS[64] = {
    GN_D2, GFM_HOLD, GN_D3, GFM_HOLD, GN_D2, GFM_HOLD, GN_A2, GFM_HOLD,
    GN_D2, GFM_HOLD, GN_D3, GFM_HOLD, GN_D2, GFM_HOLD, GN_A2, GFM_HOLD,
    GN_E2, GFM_HOLD, GN_E3, GFM_HOLD, GN_E2, GFM_HOLD, GN_B2, GFM_HOLD,
    GN_Fs2, GFM_HOLD, GN_Fs3, GFM_HOLD, GN_Fs2, GFM_HOLD, GN_Cs3, GFM_HOLD,

    GN_G2, GFM_HOLD, GN_G3, GFM_HOLD, GN_G2, GFM_HOLD, GN_D3, GFM_HOLD,
    GN_A2, GFM_HOLD, GN_A3, GFM_HOLD, GN_A2, GFM_HOLD, GN_E3, GFM_HOLD,
    GN_B2, GFM_HOLD, GN_Fs3, GFM_HOLD, GN_A2, GFM_HOLD, GN_E3, GFM_HOLD,
    GN_G2, GFM_HOLD, GN_D3, GFM_HOLD, GN_A2, GFM_HOLD, GN_E3, GN_A2
};
static const u8 GFM_VORTEX_DRUM[64] = {
    3, 1, 0, 1, 2, 1, 0, 1,  3, 1, 0, 1, 2, 1, 0, 1,
    3, 1, 0, 1, 2, 1, 0, 1,  3, 1, 0, 1, 2, 1, 2, 1,
    3, 1, 0, 1, 2, 1, 0, 1,  3, 1, 0, 1, 2, 1, 0, 1,
    3, 1, 2, 1, 3, 1, 2, 1,  3, 2, 1, 2, 3, 2, 2, 1
};

/* 20: BGM_TITLE — "Overture of Two Worlds" Majestic Whimsical & Epic Overture (D Major, 96 steps, 245ms) */
static const u8 GFM_TITLE_LEAD[96] = {
    GN_A4,  GFM_HOLD, GN_D5,  GFM_HOLD, GN_Fs5, GFM_HOLD, GFM_HOLD, GN_E5,
    GN_D5,  GFM_HOLD, GFM_HOLD, GN_A4,  GN_B4,  GFM_HOLD, GN_Cs5,   GN_D5,
    GN_G5,  GFM_HOLD, GFM_HOLD, GN_Fs5, GN_E5,  GN_D5,    GN_Fs5,   GFM_HOLD,
    GN_E5,  GFM_HOLD, GFM_HOLD, GN_D5,  GN_Cs5, GFM_HOLD, GN_A4,    GFM_HOLD,
    GN_A4,  GFM_HOLD, GN_D5,  GFM_HOLD, GN_A5,  GFM_HOLD, GFM_HOLD, GN_G5,
    GN_Fs5, GFM_HOLD, GN_G5,  GN_A5,    GN_B5,  GFM_HOLD, GN_A5,    GN_G5,
    GN_Fs5, GFM_HOLD, GFM_HOLD, GN_D5,  GN_E5,  GN_Fs5,   GN_G5,    GFM_HOLD,
    GN_A5,  GFM_HOLD, GN_G5,  GN_Fs5,   GN_E5,  GFM_HOLD, GFM_HOLD, GFM_HOLD,
    GN_Bb5, GFM_HOLD, GFM_HOLD, GN_A5,  GN_G5,  GFM_HOLD, GN_F5,    GN_G5,
    GN_A5,  GFM_HOLD, GFM_HOLD, GN_Fs5, GN_D6,  GFM_HOLD, GFM_HOLD, GFM_HOLD,
    GN_B5,  GFM_HOLD, GN_A5,  GN_G5,    GN_Bb5, GFM_HOLD, GN_A5,    GN_G5,
    GN_Fs5, GFM_HOLD, GN_E5,  GFM_HOLD, GN_D5,  GFM_HOLD, GFM_HOLD, GFM_HOLD
};
static const u8 GFM_TITLE_ARP[96] = {
    GN_D3,  GN_A3,  GN_D4,  GN_Fs4, GN_A4,  GN_Fs4, GN_D4,  GN_A3,
    GN_Cs3, GN_A3,  GN_E4,  GN_A4,  GN_B3,  GN_D4,  GN_Fs4, GN_B4,
    GN_G3,  GN_B3,  GN_D4,  GN_G4,  GN_D3,  GN_Fs3, GN_A3,  GN_D4,
    GN_E3,  GN_G3,  GN_B3,  GN_E4,  GN_A3,  GN_Cs4, GN_E4,  GN_A4,
    GN_D3,  GN_Fs3, GN_A3,  GN_D4,  GN_Fs3, GN_A3,  GN_Cs4, GN_Fs4,
    GN_G3,  GN_B3,  GN_D4,  GN_G4,  GN_A3,  GN_Cs4, GN_E4,  GN_A4,
    GN_B3,  GN_D4,  GN_Fs4, GN_B4,  GN_Fs3, GN_A3,  GN_Cs4, GN_Fs4,
    GN_G3,  GN_B3,  GN_D4,  GN_G4,  GN_A3,  GN_Cs4, GN_E4,  GN_G4,
    GN_Bb3, GN_D4,  GN_F4,  GN_Bb4, GN_C4,  GN_E4,  GN_G4,  GN_C5,
    GN_D4,  GN_Fs4, GN_A4,  GN_D5,  GN_B3,  GN_D4,  GN_Fs4, GN_B4,
    GN_G3,  GN_B3,  GN_D4,  GN_G4,  GN_G3,  GN_Bb3, GN_D4,  GN_G4,
    GN_D3,  GN_A3,  GN_A3,  GN_Cs4, GN_D3,  GN_Fs3, GN_A3,  GN_D4
};
static const u8 GFM_TITLE_BASS[96] = {
    GN_D2,  GFM_HOLD, GFM_HOLD, GFM_HOLD, GN_A2,  GFM_HOLD, GFM_HOLD, GFM_HOLD,
    GN_Cs2, GFM_HOLD, GFM_HOLD, GFM_HOLD, GN_B2,  GFM_HOLD, GFM_HOLD, GFM_HOLD,
    GN_G2,  GFM_HOLD, GFM_HOLD, GFM_HOLD, GN_Fs2, GFM_HOLD, GFM_HOLD, GFM_HOLD,
    GN_E2,  GFM_HOLD, GFM_HOLD, GFM_HOLD, GN_A2,  GFM_HOLD, GN_E2,    GFM_HOLD,
    GN_D2,  GFM_HOLD, GN_A2,    GN_D2,    GN_Fs2, GFM_HOLD, GN_Cs3,   GN_Fs2,
    GN_G2,  GFM_HOLD, GN_D3,    GN_G2,    GN_A2,  GFM_HOLD, GN_E3,    GN_A2,
    GN_B2,  GFM_HOLD, GN_Fs2,   GN_B2,    GN_Fs2, GFM_HOLD, GN_Cs3,   GN_Fs2,
    GN_G2,  GFM_HOLD, GN_D3,    GN_G2,    GN_A2,  GFM_HOLD, GN_E2,    GN_A2,
    GN_Bb2, GFM_HOLD, GN_F2,    GN_Bb2,   GN_C3,  GFM_HOLD, GN_G2,    GN_C3,
    GN_D2,  GFM_HOLD, GN_A2,    GN_D2,    GN_B2,  GFM_HOLD, GN_Fs2,   GN_B2,
    GN_G2,  GFM_HOLD, GN_D3,    GN_G2,    GN_G2,  GFM_HOLD, GN_D3,    GN_G2,
    GN_A2,  GFM_HOLD, GN_E3,    GN_A2,    GN_D2,  GFM_HOLD, GFM_HOLD, GFM_HOLD
};
static const u8 GFM_TITLE_DRUM[96] = {
    3, 0, 0, 0, 0, 0, 1, 0,  3, 0, 0, 0, 2, 0, 1, 0,
    3, 0, 0, 1, 2, 0, 1, 0,  3, 0, 0, 1, 2, 0, 2, 1,
    3, 0, 1, 0, 2, 0, 1, 3,  3, 0, 1, 0, 2, 0, 3, 2,
    3, 0, 1, 0, 2, 0, 1, 0,  3, 0, 1, 3, 2, 2, 3, 2,
    3, 0, 3, 1, 2, 0, 3, 1,  3, 0, 3, 1, 2, 0, 2, 1,
    3, 0, 1, 0, 2, 0, 1, 0,  3, 0, 2, 0, 3, 0, 0, 0
};

static const GenBgmTrack GFM_TRACKS[BGM_COUNT] = {
    /* 0: BGM_HAMLET         */ { 48u, 240u, GFM_HAMLET_LEAD,    GFM_HAMLET_ARP,    GFM_HAMLET_BASS,    GFM_HAMLET_DRUM    },
    /* 1: BGM_ALDERBROOK     */ { 96u, 245u, GFM_ALDER_LEAD,     GFM_ALDER_ARP,     GFM_ALDER_BASS,     GFM_ALDER_DRUM     },
    /* 2: BGM_WHISKERBURGH   */ { 32u, 185u, GFM_WHISK_LEAD,     GFM_WHISK_ARP,     GFM_WHISK_BASS,     GFM_WHISK_DRUM     },
    /* 3: BGM_SEWERS         */ { 32u, 235u, GFM_SEWER_LEAD,     GFM_SEWER_ARP,     GFM_SEWER_BASS,     GFM_SEWER_DRUM     },
    /* 4: BGM_BOARHOLD       */ { 32u, 175u, GFM_BOAR_LEAD,      GFM_BOAR_ARP,      GFM_BOAR_BASS,      GFM_BOAR_DRUM      },
    /* 5: BGM_SHADOW         */ { 64u, 162u, GFM_SHADOW_LEAD,    GFM_SHADOW_ARP,    GFM_SHADOW_BASS,    GFM_SHADOW_DRUM    },
    /* 6: BGM_BATTLE         */ { 64u, 155u, GFM_BATTLE_LEAD,    GFM_BATTLE_ARP,    GFM_BATTLE_BASS,    GFM_BATTLE_DRUM    },
    /* 7: BGM_BOSS           */ { 64u, 140u, GFM_BOSS_LEAD,      GFM_BOSS_ARP,      GFM_BOSS_BASS,      GFM_BOSS_DRUM      },
    /* 8: BGM_VICTORY        */ { 32u, 165u, GFM_VICTORY_LEAD,   GFM_VICTORY_ARP,   GFM_VICTORY_BASS,   GFM_VICTORY_DRUM   },
    /* 9: BGM_CINEMA_WONDER  */ { 64u, 172u, GFM_WONDER_LEAD,    GFM_WONDER_ARP,    GFM_WONDER_BASS,    GFM_WONDER_DRUM    },
    /* 10: BGM_CINEMA_LULLABY*/ { 64u, 270u, GFM_LULLABY_LEAD,   GFM_LULLABY_ARP,   GFM_LULLABY_BASS,   GFM_LULLABY_DRUM   },
    /* 11: BGM_DESERT        */ { 32u, 195u, GFM_DESERT_LEAD,    GFM_DESERT_ARP,    GFM_DESERT_BASS,    GFM_DESERT_DRUM    },
    /* 12: BGM_PARADISE      */ { 32u, 185u, GFM_PARADISE_LEAD,  GFM_PARADISE_ARP,  GFM_PARADISE_BASS,  GFM_PARADISE_DRUM  },
    /* 13: BGM_FROST         */ { 32u, 225u, GFM_FROST_LEAD,     GFM_FROST_ARP,     GFM_FROST_BASS,     GFM_FROST_DRUM     },
    /* 14: BGM_JUNGLE        */ { 32u, 170u, GFM_JUNGLE_LEAD,    GFM_JUNGLE_ARP,    GFM_JUNGLE_BASS,    GFM_JUNGLE_DRUM    },
    /* 15: BGM_VOLCANO       */ { 32u, 180u, GFM_VOLCANO_LEAD,   GFM_VOLCANO_ARP,   GFM_VOLCANO_BASS,   GFM_VOLCANO_DRUM   },
    /* 16: BGM_TECH          */ { 32u, 160u, GFM_TECH_LEAD,      GFM_TECH_ARP,      GFM_TECH_BASS,      GFM_TECH_DRUM      },
    /* 17: BGM_HEARTLAND     */ { 64u, 225u, GFM_HEARTLAND_LEAD, GFM_HEARTLAND_ARP, GFM_HEARTLAND_BASS, GFM_HEARTLAND_DRUM },
    /* 18: BGM_PROLOGUE      */ { 64u, 285u, GFM_PROLOGUE_LEAD,  GFM_PROLOGUE_ARP,  GFM_PROLOGUE_BASS,  GFM_PROLOGUE_DRUM  },
    /* 19: BGM_VORTEX        */ { 64u, 110u, GFM_VORTEX_LEAD,    GFM_VORTEX_ARP,    GFM_VORTEX_BASS,    GFM_VORTEX_DRUM    },
    /* 20: BGM_TITLE         */ { 96u, 245u, GFM_TITLE_LEAD,     GFM_TITLE_ARP,     GFM_TITLE_BASS,     GFM_TITLE_DRUM     }
};

/* ============================================================================
 * 3. HAND-CRAFTED 16-BIT ORCHESTRAL YM2612 4-OPERATOR FM INSTRUMENT PATCHES
 *
 * Operator arrays are stored in YM2612 hardware register slot order:
 *   slot 0 (+0x00) = OP1 (M1)
 *   slot 1 (+0x04) = OP3 (M2)
 *   slot 2 (+0x08) = OP2 (C1)
 *   slot 3 (+0x0C) = OP4 (C2)
 * ============================================================================ */
enum {
    GFM_PATCH_FLUTE = 0,
    GFM_PATCH_OBOE,
    GFM_PATCH_STRINGS,
    GFM_PATCH_STRINGS_PAD,
    GFM_PATCH_BRASS,
    GFM_PATCH_HARP,
    GFM_PATCH_PIANO,
    GFM_PATCH_CELESTA,
    GFM_PATCH_MARIMBA,
    GFM_PATCH_CELLO_BASS,
    GFM_PATCH_TIMPANI,
    GFM_PATCH_SNARE,
    GFM_PATCH_GUITAR,
    GFM_PATCH_COUNT
};

typedef struct {
    u8 fb_algo;  /* Reg 0xB0: (feedback << 3) | algo */
    u8 pms;      /* Reg 0xB4 low bits: LFO vibrato sensitivity (0..7) */
    u8 dt_mul[4];/* Reg 0x30: (dt << 4) | mul  [OP1, OP3, OP2, OP4] */
    u8 tl[4];    /* Reg 0x40: total level 0..127 (0=loudest, 127=silent) */
    u8 ks_ar[4]; /* Reg 0x50: (ks << 6) | ar (0..31) */
    u8 am_d1r[4];/* Reg 0x60: (am << 7) | d1r (0..31) */
    u8 d2r[4];   /* Reg 0x70: d2r (0..31) */
    u8 sl_rr[4]; /* Reg 0x80: (sl << 4) | rr (0..15) */
} GenFmPatch;

/* Carrier slot bitmask in register slot order [OP1=bit0, OP3=bit1, OP2=bit2, OP4=bit3] */
static const u8 GFM_ALGO_CARRIER_MASK[8] = {
    0x08u, 0x08u, 0x08u, 0x08u, 0x0Cu, 0x0Eu, 0x0Eu, 0x0Fu
};

#define FM_DT_MUL(dt, mul) ((u8)(((dt) << 4) | ((mul) & 15u)))
#define FM_KS_AR(ks, ar)   ((u8)(((ks) << 6) | ((ar) & 31u)))
#define FM_SL_RR(sl, rr)   ((u8)(((sl) << 4) | ((rr) & 15u)))
#define FM_FB_ALG(fb, alg) ((u8)(((fb) << 3) | ((alg) & 7u)))

static const GenFmPatch GFM_PATCHES[GFM_PATCH_COUNT] = {
    /* 0: GFM_PATCH_FLUTE — Warm breathy wooden concert flute (Algo 4 + soft LFO vibrato) */
    {
        FM_FB_ALG(3u, 4u), 2u,
        { FM_DT_MUL(0u, 2u), FM_DT_MUL(1u, 3u), FM_DT_MUL(0u, 1u), FM_DT_MUL(5u, 1u) },
        { 32u, 40u, 8u, 14u },
        { FM_KS_AR(0u, 22u), FM_KS_AR(0u, 20u), FM_KS_AR(1u, 17u), FM_KS_AR(1u, 15u) },
        { 14u, 12u, 2u, 3u },
        { 2u, 2u, 1u, 1u },
        { FM_SL_RR(3u, 6u), FM_SL_RR(4u, 6u), FM_SL_RR(1u, 6u), FM_SL_RR(2u, 6u) }
    },
    /* 1: GFM_PATCH_OBOE — Expressive chamber oboe / English horn (Algo 4 + warm reed FB) */
    {
        FM_FB_ALG(4u, 4u), 2u,
        { FM_DT_MUL(0u, 2u), FM_DT_MUL(1u, 3u), FM_DT_MUL(0u, 1u), FM_DT_MUL(5u, 1u) },
        { 24u, 30u, 8u, 12u },
        { FM_KS_AR(1u, 20u), FM_KS_AR(1u, 19u), FM_KS_AR(1u, 18u), FM_KS_AR(1u, 17u) },
        { 6u, 8u, 2u, 3u },
        { 1u, 2u, 1u, 1u },
        { FM_SL_RR(2u, 6u), FM_SL_RR(3u, 6u), FM_SL_RR(2u, 6u), FM_SL_RR(2u, 6u) }
    },
    /* 2: GFM_PATCH_STRINGS — Lush symphonic lead strings (Algo 4, detuned chorus + bow swell) */
    {
        FM_FB_ALG(5u, 4u), 1u,
        { FM_DT_MUL(2u, 1u), FM_DT_MUL(6u, 2u), FM_DT_MUL(1u, 1u), FM_DT_MUL(6u, 1u) },
        { 25u, 31u, 9u, 11u },
        { FM_KS_AR(1u, 15u), FM_KS_AR(1u, 14u), FM_KS_AR(1u, 14u), FM_KS_AR(1u, 13u) },
        { 3u, 4u, 1u, 1u },
        { 0u, 1u, 0u, 0u },
        { FM_SL_RR(1u, 5u), FM_SL_RR(2u, 5u), FM_SL_RR(1u, 5u), FM_SL_RR(1u, 5u) }
    },
    /* 3: GFM_PATCH_STRINGS_PAD — Velvety concert-hall background pad (slow bow swell, warm level) */
    {
        FM_FB_ALG(4u, 4u), 1u,
        { FM_DT_MUL(2u, 1u), FM_DT_MUL(6u, 2u), FM_DT_MUL(1u, 1u), FM_DT_MUL(5u, 1u) },
        { 31u, 38u, 19u, 21u },
        { FM_KS_AR(0u, 10u), FM_KS_AR(0u, 10u), FM_KS_AR(0u, 11u), FM_KS_AR(0u, 10u) },
        { 2u, 2u, 1u, 1u },
        { 0u, 0u, 0u, 0u },
        { FM_SL_RR(1u, 4u), FM_SL_RR(1u, 4u), FM_SL_RR(1u, 4u), FM_SL_RR(1u, 4u) }
    },
    /* 4: GFM_PATCH_BRASS — Heroic orchestral French horn / brass ensemble (Algo 4, warm bloom) */
    {
        FM_FB_ALG(5u, 4u), 1u,
        { FM_DT_MUL(0u, 1u), FM_DT_MUL(1u, 2u), FM_DT_MUL(0u, 1u), FM_DT_MUL(5u, 1u) },
        { 20u, 27u, 8u, 11u },
        { FM_KS_AR(1u, 18u), FM_KS_AR(1u, 16u), FM_KS_AR(1u, 22u), FM_KS_AR(1u, 20u) },
        { 7u, 9u, 2u, 2u },
        { 1u, 2u, 1u, 1u },
        { FM_SL_RR(3u, 6u), FM_SL_RR(4u, 6u), FM_SL_RR(2u, 6u), FM_SL_RR(2u, 6u) }
    },
    /* 5: GFM_PATCH_HARP — Shimmering plucked Celtic concert harp (crisp attack, warm decay) */
    {
        FM_FB_ALG(2u, 4u), 0u,
        { FM_DT_MUL(0u, 2u), FM_DT_MUL(1u, 3u), FM_DT_MUL(0u, 1u), FM_DT_MUL(5u, 1u) },
        { 25u, 34u, 14u, 17u },
        { FM_KS_AR(1u, 31u), FM_KS_AR(1u, 31u), FM_KS_AR(1u, 31u), FM_KS_AR(1u, 31u) },
        { 14u, 16u, 7u, 8u },
        { 4u, 5u, 3u, 3u },
        { FM_SL_RR(4u, 6u), FM_SL_RR(5u, 6u), FM_SL_RR(4u, 5u), FM_SL_RR(4u, 5u) }
    },
    /* 6: GFM_PATCH_PIANO — Warm felt acoustic grand piano (gentle hammer brightness -> woody body) */
    {
        FM_FB_ALG(3u, 4u), 0u,
        { FM_DT_MUL(0u, 2u), FM_DT_MUL(1u, 1u), FM_DT_MUL(0u, 1u), FM_DT_MUL(5u, 1u) },
        { 23u, 31u, 13u, 17u },
        { FM_KS_AR(1u, 31u), FM_KS_AR(1u, 31u), FM_KS_AR(1u, 31u), FM_KS_AR(1u, 31u) },
        { 12u, 9u, 6u, 7u },
        { 3u, 3u, 2u, 2u },
        { FM_SL_RR(4u, 6u), FM_SL_RR(4u, 6u), FM_SL_RR(4u, 6u), FM_SL_RR(4u, 6u) }
    },
    /* 7: GFM_PATCH_CELESTA — Fairy-tale crystalline music-box / celesta bell */
    {
        FM_FB_ALG(1u, 4u), 0u,
        { FM_DT_MUL(0u, 4u), FM_DT_MUL(1u, 7u), FM_DT_MUL(0u, 1u), FM_DT_MUL(5u, 1u) },
        { 26u, 34u, 9u, 13u },
        { FM_KS_AR(1u, 31u), FM_KS_AR(1u, 31u), FM_KS_AR(1u, 31u), FM_KS_AR(1u, 31u) },
        { 13u, 16u, 6u, 7u },
        { 4u, 5u, 2u, 2u },
        { FM_SL_RR(4u, 5u), FM_SL_RR(5u, 5u), FM_SL_RR(3u, 4u), FM_SL_RR(3u, 4u) }
    },
    /* 8: GFM_PATCH_MARIMBA — Warm resonant rosewood marimba (mallet transient + hollow wood body) */
    {
        FM_FB_ALG(1u, 4u), 0u,
        { FM_DT_MUL(0u, 4u), FM_DT_MUL(0u, 2u), FM_DT_MUL(0u, 1u), FM_DT_MUL(1u, 1u) },
        { 26u, 36u, 9u, 14u },
        { FM_KS_AR(1u, 31u), FM_KS_AR(1u, 31u), FM_KS_AR(1u, 31u), FM_KS_AR(1u, 31u) },
        { 22u, 18u, 10u, 11u },
        { 6u, 6u, 4u, 4u },
        { FM_SL_RR(5u, 7u), FM_SL_RR(5u, 7u), FM_SL_RR(5u, 7u), FM_SL_RR(5u, 7u) }
    },
    /* 9: GFM_PATCH_CELLO_BASS — Rich warm bowed cello / upright acoustic bass (zero buzz!) */
    {
        FM_FB_ALG(4u, 4u), 0u,
        { FM_DT_MUL(0u, 1u), FM_DT_MUL(0u, 2u), FM_DT_MUL(0u, 1u), FM_DT_MUL(5u, 1u) },
        { 27u, 34u, 8u, 14u },
        { FM_KS_AR(0u, 26u), FM_KS_AR(0u, 25u), FM_KS_AR(0u, 28u), FM_KS_AR(0u, 26u) },
        { 8u, 11u, 4u, 5u },
        { 2u, 3u, 1u, 2u },
        { FM_SL_RR(3u, 6u), FM_SL_RR(4u, 6u), FM_SL_RR(3u, 6u), FM_SL_RR(3u, 6u) }
    },
    /* 10: GFM_PATCH_TIMPANI — Tuned orchestral kettle-drum / soft kick (pitch-swept in VInt!) */
    {
        FM_FB_ALG(5u, 4u), 0u,
        { FM_DT_MUL(0u, 1u), FM_DT_MUL(2u, 2u), FM_DT_MUL(0u, 1u), FM_DT_MUL(6u, 1u) },
        { 24u, 34u, 11u, 16u },
        { FM_KS_AR(0u, 31u), FM_KS_AR(0u, 31u), FM_KS_AR(0u, 31u), FM_KS_AR(0u, 31u) },
        { 18u, 20u, 11u, 12u },
        { 6u, 6u, 5u, 5u },
        { FM_SL_RR(5u, 7u), FM_SL_RR(5u, 7u), FM_SL_RR(5u, 7u), FM_SL_RR(5u, 7u) }
    },
    /* 11: GFM_PATCH_SNARE — Woody concert snare drum body (paired with soft PSG wire rattle) */
    {
        FM_FB_ALG(7u, 4u), 0u,
        { FM_DT_MUL(3u, 3u), FM_DT_MUL(7u, 5u), FM_DT_MUL(0u, 1u), FM_DT_MUL(2u, 2u) },
        { 14u, 18u, 14u, 18u },
        { FM_KS_AR(0u, 31u), FM_KS_AR(0u, 31u), FM_KS_AR(0u, 31u), FM_KS_AR(0u, 31u) },
        { 22u, 24u, 16u, 18u },
        { 8u, 8u, 7u, 7u },
        { FM_SL_RR(6u, 9u), FM_SL_RR(6u, 9u), FM_SL_RR(6u, 9u), FM_SL_RR(6u, 9u) }
    },
    /* 12: GFM_PATCH_GUITAR — Screaming 16-bit YM2612 Overdriven Electric Rock Guitar */
    {
        FM_FB_ALG(7u, 4u), 2u,
        { FM_DT_MUL(3u, 1u), FM_DT_MUL(7u, 3u), FM_DT_MUL(0u, 1u), FM_DT_MUL(1u, 2u) },
        { 16u, 22u, 10u, 14u },
        { FM_KS_AR(1u, 31u), FM_KS_AR(1u, 29u), FM_KS_AR(1u, 31u), FM_KS_AR(1u, 28u) },
        { 5u, 7u, 4u, 5u },
        { 2u, 3u, 2u, 2u },
        { FM_SL_RR(2u, 7u), FM_SL_RR(3u, 7u), FM_SL_RR(2u, 6u), FM_SL_RR(2u, 6u) }
    }
};

/* ============================================================================
 * 4. LOW-LEVEL YM2612 REGISTER HELPERS (CALL WITH Z80 BUS HELD!)
 * ============================================================================ */
static u8  g_fm_ch_patch[6]    = { 255u, 255u, 255u, 255u, 255u, 255u };
static u8  g_fm_ch_pan[6]      = { 0xC0u, 0xC0u, 0xC0u, 0xC0u, 0xC0u, 0xC0u };
static u8  g_fm_ch_atten[6]    = { 0u, 0u, 0u, 0u, 0u, 0u };
static u8  g_fm_ch_active[6]   = { 0u, 0u, 0u, 0u, 0u, 0u };

static u8  g_fm_track_id       = 255u;
static u8  g_fm_step_idx       = 0u;
static u16 g_fm_ms3_acc        = 0u; /* Sub-frame exact 60Hz BPM accumulator (+50 per frame = 16.667ms * 3) */
static u8  g_fm_bar_len        = 4u;
static u8  g_fm_pastoral       = 1u;
static u8  g_fm_chorus_lead    = 0u; /* 1=detuned chorus double on Ch4, 0=concert-hall stereo echo on Ch4 */
static u8  g_fm_lead_patch     = GFM_PATCH_FLUTE;
static u8  g_fm_arp_patch      = GFM_PATCH_HARP;
static u8  g_fm_pad_patch      = GFM_PATCH_STRINGS_PAD;
static u8  g_fm_last_bass_midi = GN_G2;
static u8  g_fm_echo_midi      = GFM_REST;
static u8  g_fm_timp_sweep     = 0u;
static u8  g_fm_timp_block     = 2u;
static u16 g_fm_timp_fnum      = 644u;
static u16 g_fm_timp_target    = 644u;

/* External PSG SFX decay & footstep thud pitch-sweep state */
static u8  g_psg_env[4]    = { 15u, 15u, 15u, 15u };
static u8  g_psg_decay[4]  = { 4u, 4u, 2u, 2u };
static u8  g_psg_step[4]   = { 1u, 1u, 1u, 1u };
static u8  g_psg_cnt[4]    = { 0u, 0u, 0u, 0u };
static u16 g_psg_thud_hz     = 0u;
static u16 g_psg_thud_drop   = 0u;
static u8  g_psg_vortex_left = 0u; /* 54-frame (~0.90s) hardware PSG spinning Doppler + wind-whoosh SFX */
static u8  g_psg_title_whoosh_left = 0u; /* 88-frame (~1.47s) Title Logo 2-Act Heroic Crest Reveal */
static u8  g_psg_sleep_left        = 0u; /* 94-frame (~1.57s) Bed Nap dreamy music-box lullaby */
static u8  g_psg_ui_sfx_kind = 0u; /* 0=none, 1=cursor chirp, 2=confirm 2-note chime, 3=cancel drop, 4=4-note chime arp */
static u8  g_psg_ui_sfx_tick = 0u;
static u8  g_psg_last_nf     = 255u; /* Guard PSG_setNoise so 60Hz writes never reset the SN76489 LFSR! */
static volatile u8 g_fm_main_busy  = 0u; /* Main-thread YM2612 guard -> zero SYS_disableInts() blocking H-Int! */
static u8  g_fm_ens_stage          = 0u; /* Staggered 1-ch/VInt BGM ensemble loader (0=ready, 1..6=loading) */
static volatile u8 g_psg_vint_mode = 0u; /* 0=off, 1=splash/intro SFX-only decay, 2=active 60Hz YM2612 BGM + PSG SFX */
static volatile u8 g_psg_bgm_id    = 0u;

static inline u8 gfm_key_ch_code(u8 ch) {
    return (ch < 3u) ? ch : (u8)(ch + 1u); /* 0,1,2 -> 0,1,2; 3,4,5 -> 4,5,6 */
}

static void gfm_load_patch_bus(u8 ch, u8 patch_id, u8 pan_lr, u8 extra_atten) {
    u16 part = (ch >= 3u) ? 1u : 0u;
    u8  c    = (ch >= 3u) ? (u8)(ch - 3u) : ch;
    const GenFmPatch *p = &GFM_PATCHES[patch_id];
    u8 cmask = GFM_ALGO_CARRIER_MASK[p->fb_algo & 7u];
    u8 s;

    /* Key-off cleanly before altering operators */
    YM2612_writeReg(0u, 0x28u, gfm_key_ch_code(ch));
    YM2612_writeReg(part, (u8)(0xB0u + c), p->fb_algo);
    YM2612_writeReg(part, (u8)(0xB4u + c), (u8)((pan_lr & 0xC0u) | (p->pms & 7u)));

    for (s = 0u; s < 4u; s++) {
        u8 off = (u8)((s << 2) | c);
        u8 tl = p->tl[s];
        if (cmask & (u8)(1u << s)) {
            u16 sum = (u16)tl + (u16)extra_atten;
            tl = (sum > 127u) ? 127u : (u8)sum;
        }
        YM2612_writeReg(part, (u8)(0x30u + off), p->dt_mul[s]);
        YM2612_writeReg(part, (u8)(0x40u + off), tl);
        YM2612_writeReg(part, (u8)(0x50u + off), p->ks_ar[s]);
        YM2612_writeReg(part, (u8)(0x60u + off), p->am_d1r[s]);
        YM2612_writeReg(part, (u8)(0x70u + off), p->d2r[s]);
        YM2612_writeReg(part, (u8)(0x80u + off), p->sl_rr[s]);
        YM2612_writeReg(part, (u8)(0x90u + off), 0u);
    }

    g_fm_ch_patch[ch]  = patch_id;
    g_fm_ch_pan[ch]    = pan_lr;
    g_fm_ch_atten[ch]  = extra_atten;
    g_fm_ch_active[ch] = 0u;
}

static void gfm_set_carrier_atten_bus(u8 ch, u8 extra_atten) {
    u16 part;
    u8  c, pid, cmask, s;
    const GenFmPatch *p;
    if (g_fm_ch_atten[ch] == extra_atten) return;
    pid = g_fm_ch_patch[ch];
    if (pid >= GFM_PATCH_COUNT) return;
    part  = (ch >= 3u) ? 1u : 0u;
    c     = (ch >= 3u) ? (u8)(ch - 3u) : ch;
    p     = &GFM_PATCHES[pid];
    cmask = GFM_ALGO_CARRIER_MASK[p->fb_algo & 7u];
    for (s = 0u; s < 4u; s++) {
        if (cmask & (u8)(1u << s)) {
            u16 sum = (u16)p->tl[s] + (u16)extra_atten;
            u8 tl = (sum > 127u) ? 127u : (u8)sum;
            YM2612_writeReg(part, (u8)(0x40u | (s << 2) | c), tl);
        }
    }
    g_fm_ch_atten[ch] = extra_atten;
}

static void gfm_set_freq_raw_bus(u8 ch, u8 block, u16 fnum) {
    u16 part = (ch >= 3u) ? 1u : 0u;
    u8  c    = (ch >= 3u) ? (u8)(ch - 3u) : ch;
    /* YM2612 hardware rule: ALWAYS write Block+FNum MSB (0xA4) BEFORE FNum LSB (0xA0)! */
    YM2612_writeReg(part, (u8)(0xA4u + c), (u8)(((block & 7u) << 3) | ((fnum >> 8) & 7u)));
    YM2612_writeReg(part, (u8)(0xA0u + c), (u8)(fnum & 0xFFu));
}

static void gfm_note_on_bus(u8 ch, u8 midi, s8 fnum_detune, u8 extra_atten) {
    u8  block, semi, kcode;
    s16 fnum;
    if (midi < 24u || midi > 107u) return;
    block = (u8)((midi / 12u) - 1u);
    if (block > 7u) block = 7u;
    semi  = (u8)(midi % 12u);
    fnum  = (s16)GFM_SEMI_FNUM[semi] + (s16)fnum_detune;
    if (fnum < 1) fnum = 1;
    if (fnum > 2047) fnum = 2047;

    kcode = gfm_key_ch_code(ch);
    /* Key-off previous note so envelope cleanly re-attacks */
    YM2612_writeReg(0u, 0x28u, kcode);
    gfm_set_carrier_atten_bus(ch, extra_atten);
    gfm_set_freq_raw_bus(ch, block, (u16)fnum);
    YM2612_writeReg(0u, 0x28u, (u8)(0xF0u | kcode));
    g_fm_ch_active[ch] = 1u;
}

static void gfm_note_off_bus(u8 ch) {
    if (!g_fm_ch_active[ch]) return;
    YM2612_writeReg(0u, 0x28u, gfm_key_ch_code(ch));
    g_fm_ch_active[ch] = 0u;
}

static void gfm_all_keyoff_bus(void) {
    for (u8 ch = 0u; ch < 6u; ch++) {
        YM2612_writeReg(0u, 0x28u, gfm_key_ch_code(ch));
        g_fm_ch_active[ch] = 0u;
    }
    g_fm_timp_sweep = 0u;
}

static void gen_audio_init_fm(void) {
    u16 busTaken;
    YM2612_reset();
    busTaken = Z80_getAndRequestBus(TRUE);
    /* Enable global YM2612 LFO at 5.53Hz (0x08 | 0x02) for warm orchestral vibrato! */
    YM2612_writeReg(0u, 0x22u, 0x0Au);
    /* Disable DAC so FM Ch 5 is dedicated to tuned orchestral timpani / snare body */
    YM2612_writeReg(0u, 0x2Bu, 0x00u);
    for (u8 ch = 0u; ch < 6u; ch++) {
        g_fm_ch_patch[ch]  = 255u;
        g_fm_ch_active[ch] = 0u;
    }
    g_fm_track_id       = 255u;
    g_fm_ens_stage      = 0u;
    g_fm_main_busy      = 0u;
    g_fm_step_idx       = 0u;
    g_fm_ms3_acc        = 0u;
    g_fm_echo_midi      = GFM_REST;
    g_fm_timp_sweep     = 0u;
    g_fm_last_bass_midi = GN_G2;
    if (!busTaken) Z80_releaseBus();
}

/* ============================================================================
 * 5. PER-TRACK ORCHESTRAL ENSEMBLE CONFIGURATION (MATCHES PC/WEB REMASTER)
 * ============================================================================ */
static void gfm_config_track_ensemble(u8 track_id) {
    u8 lead_p   = GFM_PATCH_FLUTE;
    u8 arp_p    = GFM_PATCH_HARP;
    u8 pad_p    = GFM_PATCH_STRINGS_PAD;
    u8 chorus   = 0u;
    u8 bar_len  = 4u;
    u8 pastoral = 1u;

    switch (track_id) {
        case BGM_ALDERBROOK:
            lead_p = GFM_PATCH_FLUTE;   arp_p = GFM_PATCH_PIANO;   bar_len = 6u; pastoral = 1u;
            break;
        case BGM_HAMLET:
            lead_p = GFM_PATCH_FLUTE;   arp_p = GFM_PATCH_HARP;    bar_len = 6u; pastoral = 1u;
            break;
        case BGM_CINEMA_WONDER:
            lead_p = GFM_PATCH_BRASS;   arp_p = GFM_PATCH_HARP;    pad_p = GFM_PATCH_STRINGS_PAD;
            chorus = 1u; bar_len = 4u; pastoral = 0u;
            break;
        case BGM_CINEMA_LULLABY:
            lead_p = GFM_PATCH_CELESTA; arp_p = GFM_PATCH_PIANO;   bar_len = 4u; pastoral = 1u;
            break;
        case BGM_SHADOW:
            lead_p = GFM_PATCH_GUITAR;  arp_p = GFM_PATCH_PIANO;   pad_p = GFM_PATCH_STRINGS_PAD;
            chorus = 1u; bar_len = 4u; pastoral = 0u;
            break;
        case BGM_SEWERS:
            lead_p = GFM_PATCH_FLUTE;   arp_p = GFM_PATCH_HARP;    bar_len = 4u; pastoral = 1u;
            break;
        case BGM_WHISKERBURGH:
            lead_p = GFM_PATCH_OBOE;    arp_p = GFM_PATCH_HARP;    bar_len = 4u; pastoral = 0u;
            break;
        case BGM_BATTLE:
            lead_p = GFM_PATCH_STRINGS; arp_p = GFM_PATCH_PIANO;   pad_p = GFM_PATCH_BRASS;
            chorus = 1u; pastoral = 0u;
            break;
        case BGM_BOSS:
        case BGM_BOARHOLD:
        case BGM_VOLCANO:
            lead_p = GFM_PATCH_BRASS;   arp_p = GFM_PATCH_STRINGS; pad_p = GFM_PATCH_STRINGS_PAD;
            chorus = 1u; pastoral = 0u;
            break;
        case BGM_VICTORY:
            lead_p = GFM_PATCH_BRASS;   arp_p = GFM_PATCH_HARP;    pad_p = GFM_PATCH_STRINGS_PAD;
            chorus = 1u; pastoral = 0u;
            break;
        case BGM_DESERT:
            lead_p = GFM_PATCH_OBOE;    arp_p = GFM_PATCH_HARP;    pastoral = 0u;
            break;
        case BGM_PARADISE:
            lead_p = GFM_PATCH_MARIMBA; arp_p = GFM_PATCH_HARP;    pastoral = 1u;
            break;
        case BGM_FROST:
            lead_p = GFM_PATCH_CELESTA; arp_p = GFM_PATCH_HARP;    pastoral = 1u;
            break;
        case BGM_JUNGLE:
            lead_p = GFM_PATCH_MARIMBA; arp_p = GFM_PATCH_FLUTE;   pastoral = 0u;
            break;
        case BGM_TECH:
            lead_p = GFM_PATCH_PIANO;   arp_p = GFM_PATCH_CELESTA; pastoral = 0u;
            break;
        case BGM_HEARTLAND:
            lead_p = GFM_PATCH_FLUTE;   arp_p = GFM_PATCH_HARP;    bar_len = 4u; pastoral = 1u;
            break;
        case BGM_PROLOGUE:
            lead_p = GFM_PATCH_CELESTA; arp_p = GFM_PATCH_PIANO;   bar_len = 4u; pastoral = 1u;
            break;
        case BGM_VORTEX:
            lead_p = GFM_PATCH_CELESTA; arp_p = GFM_PATCH_HARP;    chorus = 1u; bar_len = 8u; pastoral = 0u;
            break;
        case BGM_TITLE:
            lead_p = GFM_PATCH_BRASS;   arp_p = GFM_PATCH_HARP;    pad_p = GFM_PATCH_STRINGS_PAD;
            chorus = 1u; bar_len = 8u; pastoral = 0u;
            break;
        default:
            break;
    }

    g_fm_lead_patch  = lead_p;
    g_fm_arp_patch   = arp_p;
    g_fm_pad_patch   = pad_p;
    g_fm_chorus_lead = chorus;
    g_fm_bar_len     = bar_len;
    g_fm_pastoral    = pastoral;
}

/* Load a single YM2612 ensemble channel (~28 writes = ~0.35ms -> safely fits inside NTSC VBlank!) */
static void gfm_load_ensemble_ch_bus(u8 ch) {
    switch (ch) {
        case 0u: gfm_load_patch_bus(0u, g_fm_lead_patch,      0xC0u, 0u); break;
        case 1u: gfm_load_patch_bus(1u, g_fm_arp_patch,       0x80u, g_fm_pastoral ? 4u : 5u); break;
        case 2u: gfm_load_patch_bus(2u, GFM_PATCH_CELLO_BASS, 0xC0u, g_fm_pastoral ? 3u : 1u); break;
        case 3u: gfm_load_patch_bus(3u, g_fm_pad_patch,       0x40u, (g_fm_pad_patch == GFM_PATCH_BRASS) ? 11u : 2u); break;
        case 4u: gfm_load_patch_bus(4u, g_fm_lead_patch,      g_fm_chorus_lead ? 0xC0u : 0x40u, g_fm_chorus_lead ? 5u : 13u); break;
        case 5u: gfm_load_patch_bus(5u, GFM_PATCH_TIMPANI,    0xC0u, g_fm_pastoral ? 5u : 1u); break;
        default: break;
    }
}

/* ============================================================================
 * 6. CRISP PSG SFX + SOFT PERCUSSION WIRE ACCENT (ZERO MUSIC INTERRUPTION)
 * ============================================================================ */
static void psg_trigger_tone_raw(u8 ch, u16 hz, u8 start_env, u8 decay_frames) {
    if (hz < 110u) return;
    if (ch == 0u) g_psg_thud_drop = 0u;
    if (ch == 2u) g_psg_ui_sfx_kind = 0u;
    PSG_setFrequency(ch, hz);
    PSG_setEnvelope(ch, start_env);
    g_psg_env[ch]   = start_env;
    g_psg_decay[ch] = decay_frames;
    g_psg_step[ch]  = 1u;
    g_psg_cnt[ch]   = 0u;
}

static void psg_trigger_tone(u8 ch, u16 hz, u8 start_env, u8 decay_frames) {
    if (hz < 110u) return;
    SYS_disableInts();
    psg_trigger_tone_raw(ch, hz, start_env, decay_frames);
    SYS_enableInts();
}

static void psg_trigger_thud(u16 start_hz, u16 drop_hz, u8 start_env, u8 env_step) {
    if (start_hz < 110u) return;
    SYS_disableInts();
    PSG_setEnvelope(0, PSG_ENVELOPE_MIN);
    PSG_setFrequency(0, start_hz);
    PSG_setEnvelope(0, start_env);
    g_psg_env[0]    = start_env;
    g_psg_decay[0]  = 1u;
    g_psg_step[0]   = env_step;
    g_psg_cnt[0]    = 0u;
    g_psg_thud_hz   = start_hz;
    g_psg_thud_drop = drop_hz;
    SYS_enableInts();
}

static void psg_trigger_noise_step_raw(u8 type, u8 freq, u8 start_env, u8 decay_frames, u8 env_step) {
    PSG_setEnvelope(3, PSG_ENVELOPE_MIN);
    PSG_setNoise(type, freq);
    PSG_setEnvelope(3, start_env);
    g_psg_env[3]   = start_env;
    g_psg_decay[3] = decay_frames;
    g_psg_step[3]  = env_step;
    g_psg_cnt[3]   = 0u;
}

static void psg_trigger_noise_raw(u8 type, u8 freq, u8 start_env, u8 decay_frames) {
    psg_trigger_noise_step_raw(type, freq, start_env, decay_frames, 1u);
}

static void psg_trigger_noise(u8 type, u8 freq, u8 start_env, u8 decay_frames) {
    SYS_disableInts();
    psg_trigger_noise_step_raw(type, freq, start_env, decay_frames, 1u);
    SYS_enableInts();
}

static void psg_trigger_noise_step(u8 type, u8 freq, u8 start_env, u8 decay_frames, u8 env_step) {
    SYS_disableInts();
    psg_trigger_noise_step_raw(type, freq, start_env, decay_frames, env_step);
    SYS_enableInts();
}

static void psg_trigger_ui_tone_raw(u8 ch, u16 hz, u8 start_env, u8 decay_frames, u8 env_step) {
    if (hz < 110u) return;
    if (ch == 0u) g_psg_thud_drop = 0u;
    PSG_setFrequency(ch, hz);
    PSG_setEnvelope(ch, start_env);
    g_psg_env[ch]   = start_env;
    g_psg_decay[ch] = decay_frames;
    g_psg_step[ch]  = env_step;
    g_psg_cnt[ch]   = 0u;
}

/* Clean, SNES-balanced single-voice PSG UI & Chime SFX on Ch 2 (zero harsh double-square clank!) */
static void psg_trigger_ui_sfx(u8 kind) {
    SYS_disableInts();
    if (g_psg_title_whoosh_left > 0u) {
        g_psg_title_whoosh_left = 0u;
        g_psg_last_nf = 255u;
        g_psg_env[3] = PSG_ENVELOPE_MIN;
        PSG_setEnvelope(3, PSG_ENVELOPE_MIN);
    }
    g_psg_ui_sfx_kind = kind;
    g_psg_ui_sfx_tick = 0u;
    if (kind == 1u) {
        /* SFX_CURSOR: Crisp gentle rising chirp (~100ms, clearly audible over YM2612 BGM) */
        psg_trigger_ui_tone_raw(2u, 587u, 5u, 1u, 2u);
    } else if (kind == 2u) {
        /* SFX_CONFIRM: Warm clear 2-note rising fifth chime (587Hz D5 -> 880Hz A5, ~167ms, single-voice clank-free) */
        psg_trigger_ui_tone_raw(2u, 587u, 4u, 2u, 1u);
    } else if (kind == 3u) {
        /* SFX_CANCEL: Clear soft descending drop (440Hz -> 330Hz, ~117ms) */
        psg_trigger_ui_tone_raw(2u, 440u, 4u, 1u, 2u);
    } else {
        /* SFX_CHEST_OPEN / HEART_GIVE / HEAL: Warm 4-note rising arpeggio C5->E5->G5->C6 (~333ms) */
        psg_trigger_ui_tone_raw(2u, 523u, 4u, 2u, 1u);
    }
    SYS_enableInts();
}

static void play_genesis_sfx(uint8_t sfx) {
    switch (sfx) {
        case SFX_STEP:
            /* Warm two-layer boot thud + crisp earth brush matching Native PC walking SFX */
            psg_trigger_thud(148u, 18u, 5u, 3u);
            psg_trigger_noise_step(PSG_NOISE_TYPE_WHITE, PSG_NOISE_FREQ_CLOCK8, 4u, 1u, 2u);
            break;
        case SFX_GRASS_RUSTLE:
            psg_trigger_thud(138u, 14u, 7u, 3u);
            psg_trigger_noise_step(PSG_NOISE_TYPE_WHITE, PSG_NOISE_FREQ_CLOCK4, 4u, 1u, 2u);
            break;
        case SFX_DASH:
            /* Brisk punchy running stride: faster downward boot thud + fuller earth brush */
            psg_trigger_thud(182u, 24u, 3u, 3u);
            psg_trigger_noise_step(PSG_NOISE_TYPE_WHITE, PSG_NOISE_FREQ_CLOCK8, 2u, 1u, 2u);
            break;
        case SFX_WATER_SPLASH:
            psg_trigger_thud(260u, 36u, 6u, 3u);
            psg_trigger_noise_step(PSG_NOISE_TYPE_WHITE, PSG_NOISE_FREQ_CLOCK4, 4u, 2u, 2u);
            break;
        case SFX_CURSOR:
            psg_trigger_ui_sfx(1u);
            break;
        case SFX_CONFIRM:
        case SFX_ENEMY_ALERT:
            psg_trigger_ui_sfx(2u);
            break;
        case SFX_EMOTE:
            psg_trigger_tone(2, 880, 4, 2);
            break;
        case SFX_CANCEL:
            psg_trigger_ui_sfx(3u);
            break;
        case SFX_TEXT_HERO:
        case SFX_TEXT_PIP:
        case SFX_TEXT_ELDER: {
            /* Dedicated Ch 1 soft speech blips matching SNES pitches (never cut off Ch 2 chest/lantern chimes!) */
            u16 hz = (sfx == SFX_TEXT_PIP) ? 740u : ((sfx == SFX_TEXT_ELDER) ? 370u : 494u);
            SYS_disableInts();
            psg_trigger_ui_tone_raw(1u, hz, 8u, 1u, 2u);
            SYS_enableInts();
            break;
        }
        case SFX_HIT_NORMAL:
        case SFX_HURT:
            psg_trigger_noise(PSG_NOISE_TYPE_WHITE, PSG_NOISE_FREQ_CLOCK8, 5, 2);
            psg_trigger_tone(2, 220, 6, 2);
            break;
        case SFX_HIT_CRITICAL:
        case SFX_PARRY_CLANG:
        case SFX_LOCK_BREAK:
        case SFX_LOCK_ALL_BREAK:
            psg_trigger_tone(2, 1047, 4, 3);
            psg_trigger_noise(PSG_NOISE_TYPE_WHITE, PSG_NOISE_FREQ_CLOCK2, 6, 2);
            break;
        case SFX_COIN:
            psg_trigger_tone(2, 1175, 5, 2);
            break;
        case SFX_FISH_BITE:
            psg_trigger_tone(2, 988, 4, 3);
            psg_trigger_noise(PSG_NOISE_TYPE_WHITE, PSG_NOISE_FREQ_CLOCK4, 6, 2);
            break;
        case SFX_FISH_REEL:
            psg_trigger_tone(2, 523, 8, 1);
            break;
        case SFX_PORTAL:
            break;
        case SFX_VORTEX:
            /* Launch 54-frame (~0.90s) spinning Doppler PSG tone + sweeping white-noise wind whoosh */
            SYS_disableInts();
            g_psg_ui_sfx_kind = 0u;
            g_psg_vortex_left = 54u;
            g_psg_last_nf = PSG_NOISE_FREQ_CLOCK8;
            PSG_setNoise(PSG_NOISE_TYPE_WHITE, PSG_NOISE_FREQ_CLOCK8);
            PSG_setEnvelope(3, 8u);
            g_psg_env[3] = 8u;
            PSG_setFrequency(2, 220u);
            PSG_setEnvelope(2, 7u);
            g_psg_env[2] = 7u;
            SYS_enableInts();
            break;
        case SFX_TITLE_WHOOSH: {
            /* Launch epic 88-frame (~1.47s) 6-channel stereo YM2612 + continuous TONE3-swept wind reveal!
             * Uses g_fm_main_busy (NEVER SYS_disableInts around YM2612 writes) so H-Int curtains never jitter,
             * and loads all 6 Act-1/Act-2 patches upfront so frame 40 impact has ZERO VInt patch-load spike! */
            u16 busTaken;
            g_fm_main_busy = 1u;
            g_psg_vortex_left = 0u;
            g_psg_title_whoosh_left = 0u;
            g_psg_ui_sfx_kind = 0u;
            g_fm_ens_stage = 0u;
            busTaken = Z80_getAndRequestBus(TRUE);
            gfm_all_keyoff_bus();
            g_fm_track_id = 255u; /* Ensure Title BGM cleanly reloads its ensemble at tick 120 */
            gfm_load_patch_bus(0u, GFM_PATCH_BRASS,   0xC0u, 16u);
            gfm_load_patch_bus(1u, GFM_PATCH_STRINGS, 0x80u, 18u);
            gfm_load_patch_bus(2u, GFM_PATCH_STRINGS, 0x40u, 18u);
            gfm_load_patch_bus(3u, GFM_PATCH_CELESTA, 0x80u, 5u);
            gfm_load_patch_bus(4u, GFM_PATCH_HARP,    0x40u, 5u);
            gfm_load_patch_bus(5u, GFM_PATCH_TIMPANI, 0xC0u, 0u);
            /* Act 1 held fifths swell (G2 + D3 + G3 detuned -> quadratic glide up to C3 + G3 + C4!) */
            gfm_note_on_bus(0u, GN_G2, 0, 16u);
            gfm_note_on_bus(1u, GN_D3, 0, 18u);
            gfm_note_on_bus(2u, GN_G3, 3, 18u);
            if (!busTaken) Z80_releaseBus();
            /* Mute PSG Ch 2 completely (ZERO buzzing square wave!) and drive PSG Ch 3 white noise
             * via PSG_NOISE_FREQ_TONE3 for silky 1024-step continuously-swept astral wind rush! */
            PSG_setEnvelope(2, PSG_ENVELOPE_MIN);
            g_psg_env[2] = PSG_ENVELOPE_MIN;
            PSG_setFrequency(2, 220u);
            PSG_setNoise(PSG_NOISE_TYPE_WHITE, PSG_NOISE_FREQ_TONE3);
            g_psg_last_nf = PSG_NOISE_FREQ_TONE3;
            PSG_setEnvelope(3, 13u);
            g_psg_env[3] = 13u;
            g_psg_title_whoosh_left = 88u;
            g_fm_main_busy = 0u;
            break;
        }
        case SFX_TITLE_CHIME: {
            /* Lush stereo YM2612 FM Celesta + Harp crystal chord (G4 + C5 + G5 + C6) + crisp PSG G6 ping!
             * Guarded via g_fm_main_busy (NO SYS_disableInts around YM2612!) -> ZERO Title H-Int flicker! */
            u16 busTaken;
            g_fm_main_busy = 1u;
            g_psg_title_whoosh_left = 0u;
            g_psg_ui_sfx_kind = 0u;
            g_fm_ens_stage = 0u;
            PSG_setEnvelope(3, PSG_ENVELOPE_MIN);
            g_psg_env[3] = PSG_ENVELOPE_MIN;
            g_psg_last_nf = 255u;
            busTaken = Z80_getAndRequestBus(TRUE);
            gfm_all_keyoff_bus();
            g_fm_track_id = 255u; /* Staggered 1-ch/VInt BGM_TITLE load begins cleanly at tick 120 */
            gfm_load_patch_bus(0u, GFM_PATCH_CELESTA, 0xC0u, 1u);
            gfm_load_patch_bus(1u, GFM_PATCH_CELESTA, 0x80u, 2u);
            gfm_load_patch_bus(2u, GFM_PATCH_HARP,    0x40u, 3u);
            gfm_load_patch_bus(3u, GFM_PATCH_CELESTA, 0x40u, 2u);
            gfm_load_patch_bus(4u, GFM_PATCH_CELESTA, 0x80u, 3u);
            gfm_note_on_bus(0u, GN_G4, 0, 1u);
            gfm_note_on_bus(1u, GN_C5, 0, 2u);
            gfm_note_on_bus(2u, GN_C4, 0, 4u);
            gfm_note_on_bus(3u, GN_G5, 0, 2u);
            gfm_note_on_bus(4u, GN_C6, 0, 3u);
            if (!busTaken) Z80_releaseBus();
            psg_trigger_tone_raw(2u, 1568u, 5u, 6u);
            g_fm_main_busy = 0u;
            break;
        }
        case SFX_SLEEP_JINGLE: {
            /* Cozy 1.57s JRPG bed nap lullaby: key off FM BGM cleanly (preserving patches) and play PSG music-box */
            u16 busTaken;
            g_fm_main_busy = 1u;
            g_psg_ui_sfx_kind = 0u;
            g_psg_vortex_left = 0u;
            g_psg_title_whoosh_left = 0u;
            busTaken = Z80_getAndRequestBus(TRUE);
            gfm_all_keyoff_bus();
            if (!busTaken) Z80_releaseBus();
            g_psg_sleep_left = 94u;
            g_fm_main_busy = 0u;
            break;
        }
        case SFX_FISH_CATCH:
        case SFX_HEAL:
        case SFX_HEART_TAKE:
        case SFX_HEART_GIVE:
        case SFX_SUMMON_ARC:
        case SFX_SPELL_CAST:
        case SFX_CHEST_OPEN:
        case SFX_VICTORY_FANFARE:
        case SFX_BATTLE_SWOOP:
            psg_trigger_ui_sfx(4u);
            break;
        default:
            break;
    }
}

static void gen_audio_pause_bgm(void) {
    u16 busTaken;
    g_fm_main_busy = 1u;
    g_psg_vint_mode = 1u;
    g_fm_ens_stage = 0u;
    busTaken = Z80_getAndRequestBus(TRUE);
    gfm_all_keyoff_bus();
    g_fm_track_id = 255u;
    if (!busTaken) Z80_releaseBus();
    g_fm_main_busy = 0u;
}

static void psg_decay_all_raw(void) {
    if (g_psg_vortex_left > 0u) {
        u8 step = (u8)(54u - g_psg_vortex_left); /* 0..53 */
        /* Bell-curve pitch rise (220 -> 1080 -> 380 Hz) + 12Hz spinning Doppler sine warble */
        u16 base_hz = (step < 32u) ? (u16)(220u + (u16)step * 27u)
                                   : (u16)(1084u - (u16)(step - 32u) * 32u);
        s16 warble = (s16)((HEARTH_SIN64[(u8)((step * 11u) & 63u)] * 85) >> 7);
        s16 hz_s = (s16)base_hz + warble;
        if (hz_s < 140) hz_s = 140;
        if (hz_s > 1600) hz_s = 1600;
        PSG_setFrequency(2, (u16)hz_s);
        u8 t_env = (step < 10u) ? (u8)(8u - (step >> 1))
                 : (step < 34u) ? 3u
                 : (u8)(3u + ((step - 34u) >> 1));
        if (t_env > PSG_ENVELOPE_MIN) t_env = PSG_ENVELOPE_MIN;
        g_psg_env[2] = t_env;
        PSG_setEnvelope(2, t_env);

        /* Sweeping PSG white-noise wind tunnel across CLOCK8 -> CLOCK4 -> CLOCK2 -> CLOCK4 -> CLOCK8 */
        u8 nf = (step < 12u || step >= 44u) ? PSG_NOISE_FREQ_CLOCK8
              : (step < 24u || step >= 36u) ? PSG_NOISE_FREQ_CLOCK4
              : PSG_NOISE_FREQ_CLOCK2;
        u8 n_env = (step < 12u) ? (u8)(10u - (step >> 1))
                 : (step < 34u) ? 4u
                 : (u8)(4u + ((step - 34u) >> 1));
        if (n_env > PSG_ENVELOPE_MIN) n_env = PSG_ENVELOPE_MIN;
        if (nf != g_psg_last_nf) {
            g_psg_last_nf = nf;
            PSG_setNoise(PSG_NOISE_TYPE_WHITE, nf);
        }
        g_psg_env[3] = n_env;
        PSG_setEnvelope(3, n_env);

        g_psg_vortex_left--;
        if (g_psg_vortex_left == 0u) {
            g_psg_last_nf = 255u;
            g_psg_env[2] = PSG_ENVELOPE_MIN;
            g_psg_env[3] = PSG_ENVELOPE_MIN;
            PSG_setEnvelope(2, PSG_ENVELOPE_MIN);
            PSG_setEnvelope(3, PSG_ENVELOPE_MIN);
        }
    } else if (g_psg_title_whoosh_left > 0u) {
        static const u8 ARP_NOTES[6] = { GN_C5, GN_D5, GN_E5, GN_G5, GN_B5, GN_C6 };
        static const u8 ARP_STEPS[6] = { 4u, 9u, 15u, 20u, 26u, 31u };
        u8 step = (u8)(88u - g_psg_title_whoosh_left); /* 0..87 (frame 40 = exact 0.667s crest impact!) */

        /* 1. YM2612 6-channel stereo orchestral riser -> Timpani Slam + 5-Voice C-Major Fanfare + Hall Echo!
         *    ZERO gfm_load_patch_bus() inside VInt -> <0.25ms VInt time, 100% smooth 60fps! */
        if (!g_fm_main_busy) {
            u8 need_arp = 0u;
            u8 aidx = 0u;
            if (step <= 32u) {
                for (u8 k = 0u; k < 6u; k++) {
                    if (step == ARP_STEPS[k]) { need_arp = 1u; aidx = k; break; }
                }
            }
            if ((step > 0u && step < 40u) || need_arp || step == 40u || step == 45u || step == 52u ||
                (step >= 68u && step <= 86u && ((step & 1u) == 0u)) || step == 87u || (g_fm_timp_sweep > 0u)) {
                u16 busTaken = Z80_getAndRequestBus(TRUE);
                if (step > 0u && step < 40u) {
                    /* Quadratic u^2 upward glide matching Native PC (G2->C3, D3->G3, G3->C4) + lush volume swell! */
                    u32 u2 = ((u32)step * (u32)step); /* 1..1521 (40^2 = 1600) */
                    u16 f_g = (u16)(965u + (u16)((u2 * 323u) / 1600u)); /* 965 -> 1288 (G2..C3 / G3..C4) */
                    u16 f_d = (u16)(723u + (u16)((u2 * 242u) / 1600u)); /* 723 -> 965  (D3..G3) */
                    u8  att0 = (step < 38u) ? (u8)(16u - (u8)(((u16)step * 15u) / 38u)) : 1u;
                    u8  att1 = (u8)(att0 + 2u);
                    gfm_set_freq_raw_bus(0u, 2u, f_g);
                    gfm_set_freq_raw_bus(1u, 3u, f_d);
                    gfm_set_freq_raw_bus(2u, 3u, (u16)(f_g + 3u)); /* Wide stereo chorus detune */
                    gfm_set_carrier_atten_bus(0u, att0);
                    gfm_set_carrier_atten_bus(1u, att1);
                    gfm_set_carrier_atten_bus(2u, att1);
                }
                if (need_arp) {
                    u8 ch = (aidx & 1u) ? 4u : 3u;
                    u8 aatt = (u8)(6u - (aidx >> 1));
                    gfm_note_on_bus(ch, ARP_NOTES[aidx], 0, aatt);
                }
                if (step == 40u) {
                    /* ACT 2 IMPACT (0.667s): Thunderous C2 Timpani Slam + Radiant 5-Voice C-Major Fanfare!
                     * All 6 patches were pre-loaded at step 0 -> ZERO patch-load stall in VInt! */
                    u8 blk = (u8)((GN_C2 / 12u) - 1u);
                    u16 tgt = GFM_SEMI_FNUM[GN_C2 % 12u];
                    u16 start = (u16)((tgt * 8u) / 5u);
                    if (start > 2047u) start = 2047u;
                    gfm_note_on_bus(0u, GN_C3, 0, 0u);
                    gfm_note_on_bus(1u, GN_G3, 0, 1u);
                    gfm_note_on_bus(2u, GN_E4, 2, 1u);
                    gfm_note_on_bus(3u, GN_C5, 0, 1u);
                    gfm_note_on_bus(4u, GN_G5, 0, 2u);
                    YM2612_writeReg(0u, 0x28u, gfm_key_ch_code(5u));
                    gfm_set_carrier_atten_bus(5u, 0u);
                    gfm_set_freq_raw_bus(5u, blk, start);
                    YM2612_writeReg(0u, 0x28u, (u8)(0xF0u | gfm_key_ch_code(5u)));
                    g_fm_ch_active[5u] = 1u;
                    g_fm_timp_block = blk;
                    g_fm_timp_fnum = start;
                    g_fm_timp_target = tgt;
                    g_fm_timp_sweep = 5u;
                } else if (g_fm_timp_sweep > 0u) {
                    g_fm_timp_sweep--;
                    g_fm_timp_fnum = (g_fm_timp_sweep == 0u)
                        ? g_fm_timp_target
                        : (u16)((g_fm_timp_fnum + g_fm_timp_target) >> 1);
                    gfm_set_freq_raw_bus(5u, g_fm_timp_block, g_fm_timp_fnum);
                }
                if (step == 45u) {
                    /* Concert-hall stereo shimmer echo bloom (+83ms) */
                    gfm_note_on_bus(4u, GN_C6, 0, 5u);
                } else if (step == 52u) {
                    /* Second high celesta echo tail (+200ms) */
                    gfm_note_on_bus(3u, GN_G5, 0, 7u);
                }
                if (step >= 68u && step <= 86u && ((step & 1u) == 0u)) {
                    /* Smooth natural concert-hall fade-out (never cuts off abruptly!) */
                    u8 fade_add = (u8)(((step - 66u) >> 1) * 2u);
                    gfm_set_carrier_atten_bus(0u, fade_add);
                    gfm_set_carrier_atten_bus(1u, (u8)(1u + fade_add));
                    gfm_set_carrier_atten_bus(2u, (u8)(1u + fade_add));
                }
                if (step == 87u) {
                    gfm_all_keyoff_bus();
                }
                if (!busTaken) Z80_releaseBus();
            }
        }

        /* 2. Silky Continuous 1024-Step TONE3-Swept PSG Wind Rush -> Shimmering Crash Cymbal!
         *    PSG Ch 2 stays 100% muted (env=15, zero square-wave buzz!) and drives Ch 3 LFSR clock! */
        if (step < 40u) {
            u32 u2 = (u32)step * (u32)step;
            u16 wind_hz = (u16)(220u + (u16)((u2 * 2980u) / 1600u)); /* Smooth 220 Hz -> 3,200 Hz rush */
            u8 n_env = (u8)(13u - (u8)(((u16)step * 7u) / 39u));     /* Soft swell 13 -> 6 */
            PSG_setFrequency(2, wind_hz);
            g_psg_env[3] = n_env;
            PSG_setEnvelope(3, n_env);
        } else {
            u8 dt = (u8)(step - 40u); /* 0..47 */
            if (dt < 34u) {
                u16 cym_hz = (u16)(4800u - (u16)dt * 88u); /* 4,800 Hz -> 1,808 Hz airy crash tail */
                u8 c_env = (u8)(4u + ((u16)dt * 11u) / 33u);
                if (c_env > PSG_ENVELOPE_MIN) c_env = PSG_ENVELOPE_MIN;
                PSG_setFrequency(2, cym_hz);
                g_psg_env[3] = c_env;
                PSG_setEnvelope(3, c_env);
            } else if (g_psg_env[3] < PSG_ENVELOPE_MIN) {
                g_psg_env[3] = PSG_ENVELOPE_MIN;
                PSG_setEnvelope(3, PSG_ENVELOPE_MIN);
            }
        }

        g_psg_title_whoosh_left--;
        if (g_psg_title_whoosh_left == 0u) {
            g_psg_last_nf = 255u;
            g_psg_env[2] = PSG_ENVELOPE_MIN;
            g_psg_env[3] = PSG_ENVELOPE_MIN;
            PSG_setEnvelope(2, PSG_ENVELOPE_MIN);
            PSG_setEnvelope(3, PSG_ENVELOPE_MIN);
        }
    }
    {
        u8 ui_retrig = 0u;
        u8 sleep_retrig_ch1 = 0u;
        if (g_psg_sleep_left > 0u) {
            /* Dreamy 7-note JRPG lullaby: E5 -> G5 -> C6 -> B5 -> A5 -> G5 -> E5 + soft warm harmony on Ch 1 */
            u8 step = (u8)(94u - g_psg_sleep_left); /* 0..93 */
            if (step == 0u) {
                psg_trigger_ui_tone_raw(2u, 659u, 4u, 2u, 1u);
                psg_trigger_ui_tone_raw(1u, 262u, 7u, 3u, 1u);
                ui_retrig = 1u;
                sleep_retrig_ch1 = 1u;
            } else if (step == 12u) {
                psg_trigger_ui_tone_raw(2u, 784u, 4u, 2u, 1u);
                ui_retrig = 1u;
            } else if (step == 24u) {
                psg_trigger_ui_tone_raw(2u, 1047u, 4u, 2u, 1u);
                psg_trigger_ui_tone_raw(1u, 330u, 7u, 3u, 1u);
                ui_retrig = 1u;
                sleep_retrig_ch1 = 1u;
            } else if (step == 37u) {
                psg_trigger_ui_tone_raw(2u, 988u, 4u, 2u, 1u);
                ui_retrig = 1u;
            } else if (step == 49u) {
                psg_trigger_ui_tone_raw(2u, 880u, 4u, 2u, 1u);
                psg_trigger_ui_tone_raw(1u, 349u, 7u, 3u, 1u);
                ui_retrig = 1u;
                sleep_retrig_ch1 = 1u;
            } else if (step == 62u) {
                psg_trigger_ui_tone_raw(2u, 784u, 4u, 2u, 1u);
                ui_retrig = 1u;
            } else if (step == 74u) {
                psg_trigger_ui_tone_raw(2u, 659u, 4u, 2u, 1u);
                psg_trigger_ui_tone_raw(1u, 523u, 6u, 2u, 1u);
                ui_retrig = 1u;
                sleep_retrig_ch1 = 1u;
            }
            g_psg_sleep_left--;
        } else if (g_psg_ui_sfx_kind > 0u) {
            g_psg_ui_sfx_tick++;
            if (g_psg_ui_sfx_kind == 1u && g_psg_ui_sfx_tick == 1u) {
                /* Cursor upward snap (587Hz -> 740Hz) */
                psg_trigger_ui_tone_raw(2u, 740u, 4u, 1u, 2u);
                g_psg_ui_sfx_kind = 0u;
                ui_retrig = 1u;
            } else if (g_psg_ui_sfx_kind == 2u && g_psg_ui_sfx_tick == 3u) {
                /* Confirm warm fifth resolve (587Hz D5 -> 880Hz A5, ~167ms total) */
                psg_trigger_ui_tone_raw(2u, 880u, 3u, 2u, 2u);
                g_psg_ui_sfx_kind = 0u;
                ui_retrig = 1u;
            } else if (g_psg_ui_sfx_kind == 3u && g_psg_ui_sfx_tick == 2u) {
                /* Cancel soft downward drop (440Hz -> 330Hz) */
                psg_trigger_ui_tone_raw(2u, 330u, 5u, 1u, 2u);
                g_psg_ui_sfx_kind = 0u;
                ui_retrig = 1u;
            } else if (g_psg_ui_sfx_kind == 4u) {
                /* Warm 4-note rising chime arpeggio (C5 -> E5 -> G5 -> C6, ~333ms total) */
                if (g_psg_ui_sfx_tick == 4u) {
                    psg_trigger_ui_tone_raw(2u, 659u, 4u, 2u, 1u);
                    ui_retrig = 1u;
                } else if (g_psg_ui_sfx_tick == 8u) {
                    psg_trigger_ui_tone_raw(2u, 784u, 4u, 2u, 1u);
                    ui_retrig = 1u;
                } else if (g_psg_ui_sfx_tick == 12u) {
                    psg_trigger_ui_tone_raw(2u, 1047u, 3u, 2u, 2u);
                    g_psg_ui_sfx_kind = 0u;
                    ui_retrig = 1u;
                }
            }
        }
        if (g_psg_env[0] < PSG_ENVELOPE_MIN && g_psg_thud_drop > 0u) {
            g_psg_thud_hz = (g_psg_thud_hz > (u16)(110u + g_psg_thud_drop))
                                ? (u16)(g_psg_thud_hz - g_psg_thud_drop)
                                : 110u;
            PSG_setFrequency(0, g_psg_thud_hz);
        }
        for (u8 ch = 0u; ch < 4u; ch++) {
            if ((g_psg_vortex_left > 0u || g_psg_title_whoosh_left > 0u) && (ch == 2u || ch == 3u)) continue;
            if (ui_retrig && ch == 2u) continue;
            if (sleep_retrig_ch1 && ch == 1u) continue;
            if (g_psg_env[ch] < PSG_ENVELOPE_MIN) {
                g_psg_cnt[ch]++;
                if (g_psg_cnt[ch] >= g_psg_decay[ch]) {
                    u8 next_env = (u8)(g_psg_env[ch] + g_psg_step[ch]);
                    if (next_env > PSG_ENVELOPE_MIN) next_env = PSG_ENVELOPE_MIN;
                    g_psg_cnt[ch] = 0u;
                    g_psg_env[ch] = next_env;
                    PSG_setEnvelope(ch, g_psg_env[ch]);
                }
            }
        }
    }
}

/* ============================================================================
 * 7. HARDWARE 60.00Hz VINT YM2612 + PSG SEQUENCER
 * ============================================================================ */
static void gfm_trigger_step_bus(u8 track_id) {
    const GenBgmTrack *tr = &GFM_TRACKS[track_id];
    u8 s = g_fm_step_idx;
    u8 downbeat = (u8)((s % g_fm_bar_len) == 0u ? 1u : 0u);
    u8 dyn_att  = downbeat ? 0u : 2u; /* Subtle musical phrasing accent on downbeats */
    u8 n0 = tr->lead[s];
    u8 n1 = tr->arp[s];
    u8 n2 = tr->bass[s];
    u8 d  = tr->drum[s];

    /* 1. Stereo Concert-Hall Echo on Ch 4 (pastoral tracks: 1-step soft trailing echo of lead!) */
    if (!g_fm_chorus_lead) {
        if (g_fm_echo_midi >= 24u && g_fm_echo_midi <= 107u) {
            gfm_note_on_bus(4u, g_fm_echo_midi, 2, 13u);
        } else if (g_fm_echo_midi == GFM_REST) {
            gfm_note_off_bus(4u);
        }
        g_fm_echo_midi = (n0 == GFM_HOLD) ? GFM_HOLD : n0;
    }

    /* 2. Ch 0: Solo Lead (+ Ch 4 detuned chorus double on heroic battle/boss/fanfare tracks!) */
    if (n0 == GFM_REST) {
        gfm_note_off_bus(0u);
        if (g_fm_chorus_lead) gfm_note_off_bus(4u);
    } else if (n0 != GFM_HOLD) {
        u8 lead_att = (u8)(dyn_att + (g_fm_pastoral ? 0u : 1u));
        gfm_note_on_bus(0u, n0, 0, lead_att);
        if (g_fm_chorus_lead) {
            gfm_note_on_bus(4u, n0, 4, (u8)(lead_att + 5u));
        }
    }

    /* 3. Ch 1: Harp / Felt Piano / Accompaniment Arpeggio (Stereo Left) */
    if (n1 == GFM_REST) {
        gfm_note_off_bus(1u);
    } else if (n1 != GFM_HOLD) {
        u8 arp_att = (u8)((g_fm_pastoral ? 4u : 5u) + dyn_att);
        gfm_note_on_bus(1u, n1, 0, arp_att);
    }

    /* 4. Ch 2: Bowed Cello / Upright Acoustic Bass (Center Low-End) */
    if (n2 == GFM_REST) {
        gfm_note_off_bus(2u);
    } else if (n2 != GFM_HOLD) {
        g_fm_last_bass_midi = n2;
        gfm_note_on_bus(2u, n2, 0, g_fm_pastoral ? 3u : 1u);
    }

    /* 5. Ch 3: Lush Orchestral String / Brass Pad on Bar Downbeats (Stereo Right) */
    if (downbeat && n1 >= 36u && n1 < 96u) {
        u8 pad_midi = n1;
        while (pad_midi < 55u) pad_midi = (u8)(pad_midi + 12u);
        while (pad_midi > 74u) pad_midi = (u8)(pad_midi - 12u);
        gfm_note_on_bus(3u, pad_midi, -2, (g_fm_pad_patch == GFM_PATCH_BRASS) ? 11u : 2u);
    } else if (n1 == GFM_REST && n0 == GFM_REST) {
        gfm_note_off_bus(3u);
    }

    /* 6. Ch 5 + Whisper-Soft PSG Noise: Tuned Orchestral Timpani / Concert Snare / Soft Brush */
    if (d == 3u) {
        /* Tuned Orchestral Timpani pitched to active bass tonic with 3-frame mallet pitch drop! */
        u8 tm = g_fm_last_bass_midi;
        u8 blk, semi;
        u16 tgt, start;
        while (tm < 36u) tm = (u8)(tm + 12u);
        while (tm > 48u) tm = (u8)(tm - 12u);
        blk  = (u8)((tm / 12u) - 1u);
        semi = (u8)(tm % 12u);
        tgt  = GFM_SEMI_FNUM[semi];
        start = (u16)((tgt * 5u) >> 2); /* ~1.25x mallet strike bloom -> settles smoothly to tonic */
        if (start > 2047u) start = 2047u;

        if (g_fm_ch_patch[5u] != GFM_PATCH_TIMPANI) {
            gfm_load_patch_bus(5u, GFM_PATCH_TIMPANI, 0xC0u, g_fm_pastoral ? 5u : 1u);
        }
        YM2612_writeReg(0u, 0x28u, gfm_key_ch_code(5u));
        gfm_set_carrier_atten_bus(5u, g_fm_pastoral ? 5u : 1u);
        gfm_set_freq_raw_bus(5u, blk, start);
        YM2612_writeReg(0u, 0x28u, (u8)(0xF0u | gfm_key_ch_code(5u)));
        g_fm_ch_active[5u] = 1u;
        g_fm_timp_block    = blk;
        g_fm_timp_fnum     = start;
        g_fm_timp_target   = tgt;
        g_fm_timp_sweep    = 3u;
    } else if (d == 2u) {
        /* Concert Snare: FM woody shell on Ch 5 + soft short PSG wire rattle (yields to louder SFX!) */
        if (g_fm_ch_patch[5u] != GFM_PATCH_SNARE) {
            gfm_load_patch_bus(5u, GFM_PATCH_SNARE, 0xC0u, g_fm_pastoral ? 6u : 2u);
        }
        g_fm_timp_sweep = 0u;
        gfm_note_on_bus(5u, GN_G3, 0, g_fm_pastoral ? 6u : 2u);
        if (g_psg_vortex_left == 0u && g_psg_env[3] >= 10u) {
            psg_trigger_noise_raw(PSG_NOISE_TYPE_WHITE, PSG_NOISE_FREQ_CLOCK4,
                                  g_fm_pastoral ? 11u : 9u, 1u);
        }
    } else if (d == 1u) {
        /* Silky Brushed Hi-Hat / Shaker on PSG Noise (only if no louder SFX is active) */
        if (g_psg_vortex_left == 0u && g_psg_env[3] >= 12u) {
            psg_trigger_noise_raw(PSG_NOISE_TYPE_WHITE, PSG_NOISE_FREQ_CLOCK2,
                                  g_fm_pastoral ? 13u : 11u, 1u);
        }
    }

    g_fm_step_idx = (u8)((s + 1u) % tr->length);
}

static void psg_tick_60hz_vint(u8 bgm_id) {
    u8  tid = (bgm_id < BGM_COUNT) ? bgm_id : (u8)BGM_HAMLET;
    u16 step_ms3;
    u16 busTaken;

    /* 1. Decay PSG SFX & soft percussion brushes smoothly at 60Hz */
    psg_decay_all_raw();
    if (g_fm_main_busy || g_psg_sleep_left > 0u) return;

    /* 2. Staggered 1-channel-per-VInt YM2612 ensemble loader (~0.35ms/VInt -> ZERO VBlank DMA overrun!) */
    if (tid != g_fm_track_id) {
        if (g_psg_title_whoosh_left > 0u) {
            g_psg_title_whoosh_left = 0u;
            g_psg_last_nf = 255u;
            g_psg_env[2] = PSG_ENVELOPE_MIN;
            g_psg_env[3] = PSG_ENVELOPE_MIN;
            PSG_setEnvelope(2, PSG_ENVELOPE_MIN);
            PSG_setEnvelope(3, PSG_ENVELOPE_MIN);
        }
        busTaken = Z80_getAndRequestBus(TRUE);
        gfm_all_keyoff_bus();
        g_fm_track_id  = tid;
        g_fm_step_idx  = 0u;
        g_fm_ms3_acc   = 0u;
        g_fm_echo_midi = GFM_REST;
        gfm_config_track_ensemble(tid);
        gfm_load_ensemble_ch_bus(0u);
        g_fm_ens_stage = 1u;
        if (!busTaken) Z80_releaseBus();
        return;
    }
    if (g_fm_ens_stage > 0u) {
        u8 ch = g_fm_ens_stage;
        busTaken = Z80_getAndRequestBus(TRUE);
        gfm_load_ensemble_ch_bus(ch);
        if (ch >= 5u) {
            g_fm_ens_stage = 0u;
            gfm_trigger_step_bus(tid);
        } else {
            g_fm_ens_stage = (u8)(ch + 1u);
        }
        if (!busTaken) Z80_releaseBus();
        return;
    }

    /* Fast path: advance sub-frame exact BPM accumulator (+50 = 16.667ms * 3) */
    step_ms3 = (u16)(GFM_TRACKS[tid].step_ms * 3u);
    g_fm_ms3_acc = (u16)(g_fm_ms3_acc + 50u);
    if (g_fm_ms3_acc >= step_ms3) {
        g_fm_ms3_acc = (u16)(g_fm_ms3_acc - step_ms3);
        busTaken = Z80_getAndRequestBus(TRUE);
        gfm_trigger_step_bus(tid);
        if (!busTaken) Z80_releaseBus();
    } else if (g_fm_timp_sweep > 0u) {
        /* Smooth 3-frame orchestral timpani strike-to-tonic pitch bloom */
        g_fm_timp_sweep--;
        if (g_fm_timp_sweep == 0u) {
            g_fm_timp_fnum = g_fm_timp_target;
        } else {
            g_fm_timp_fnum = (u16)((g_fm_timp_fnum + g_fm_timp_target) >> 1);
        }
        busTaken = Z80_getAndRequestBus(TRUE);
        gfm_set_freq_raw_bus(5u, g_fm_timp_block, g_fm_timp_fnum);
        if (!busTaken) Z80_releaseBus();
    }
}

static void gen_vint_psg_cb(void) {
    u8 mode = g_psg_vint_mode;
    if (mode == 2u) {
        psg_tick_60hz_vint(g_psg_bgm_id);
    } else if (mode == 1u) {
        psg_decay_all_raw();
    }
}

#endif /* HEARTH_GENESIS_AUDIO_H */
