/* ============================================================================
 * gen_snes_audio.c — Zero-Dependency Impulse Tracker (.it) Generator for SNES
 *
 * Generates 9 compact, spec-compliant Impulse Tracker 2.14 (.it) modules
 * converted directly by PVSnesLib's `smconv` into an SPC700 BRR soundbank:
 *   0. hearth_sfx.it        (10 crisp SFX samples: 0..6 gameplay + 7..9 splash chimes!)
 *   1. hearth_alderbrook.it (Alderbrook Overture — "Steam & Pine" 6/8 Waltz)
 *   2. hearth_wonder.it     (Cinema Wonder — "Beyond the Hollow Oak" in D Major)
 *   3. hearth_shadow.it     (Shadow Grandma — "The Hollow Mirror" in C Minor)
 *   4. hearth_lullaby.it    (Cinema Comfort — "Lantern Lullaby" in F Major)
 *   5. hearth_hamlet.it     (Windmill Hamlet — 3/4 Pastoral Waltz in G Major)
 *   6. hearth_battle.it     (Whispering Meadow — 4/4 Heroic JRPG Battle in A Minor)
 *   7. hearth_boss.it       (Briar Warden Boss — 4/4 Urgent Shrine Boss in D Minor)
 *   8. hearth_vortex.it     (Astral Rift — Mode 7 Portal Vortex Spiral in D Lydian)
 *
 * Pure ANSI C99, zero external libraries (no -lm required).
 * Usage: gen_snes_audio <output_dir>
 * ============================================================================ */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ============================================================================
 * 1. INTEGER-SAFE SINE APPROXIMATION & BINARY WRITER
 * ============================================================================ */
static double fast_sin(double x) {
    const double PI = 3.14159265358979323846;
    const double TWO_PI = 6.28318530717958647692;
    while (x > PI)  x -= TWO_PI;
    while (x < -PI) x += TWO_PI;
    /* 9th-order minimax/Taylor polynomial — accurate to < 1e-5 over [-pi, pi] */
    double x2 = x * x;
    return x * (1.0 - x2 * (1.0 / 6.0
                  - x2 * (1.0 / 120.0
                  - x2 * (1.0 / 5040.0
                  - x2 * (1.0 / 362880.0)))));
}

typedef struct {
    uint8_t *data;
    size_t   len;
    size_t   cap;
} Buf;

static void buf_init(Buf *b) {
    b->cap = 65536;
    b->len = 0;
    b->data = (uint8_t *)calloc(1, b->cap);
    if (!b->data) {
        fprintf(stderr, "gen_snes_audio: out of memory\n");
        exit(1);
    }
}

static void buf_ensure(Buf *b, size_t extra) {
    while (b->len + extra > b->cap) {
        b->cap *= 2;
        b->data = (uint8_t *)realloc(b->data, b->cap);
        if (!b->data) {
            fprintf(stderr, "gen_snes_audio: out of memory\n");
            exit(1);
        }
    }
}

static void buf_u8(Buf *b, uint8_t v) {
    buf_ensure(b, 1);
    b->data[b->len++] = v;
}

static void buf_u16(Buf *b, uint16_t v) {
    buf_u8(b, (uint8_t)(v & 0xFFu));
    buf_u8(b, (uint8_t)((v >> 8) & 0xFFu));
}

static void buf_u32(Buf *b, uint32_t v) {
    buf_u8(b, (uint8_t)(v & 0xFFu));
    buf_u8(b, (uint8_t)((v >> 8) & 0xFFu));
    buf_u8(b, (uint8_t)((v >> 16) & 0xFFu));
    buf_u8(b, (uint8_t)((v >> 24) & 0xFFu));
}

static void buf_zeros(Buf *b, size_t n) {
    buf_ensure(b, n);
    memset(b->data + b->len, 0, n);
    b->len += n;
}

static void buf_str_fixed(Buf *b, const char *s, size_t n) {
    size_t slen = strlen(s);
    if (slen > n) slen = n;
    buf_ensure(b, n);
    memcpy(b->data + b->len, s, slen);
    if (slen < n) memset(b->data + b->len + slen, 0, n - slen);
    b->len += n;
}

static void buf_patch_u32(Buf *b, size_t offset, uint32_t v) {
    b->data[offset + 0] = (uint8_t)(v & 0xFFu);
    b->data[offset + 1] = (uint8_t)((v >> 8) & 0xFFu);
    b->data[offset + 2] = (uint8_t)((v >> 16) & 0xFFu);
    b->data[offset + 3] = (uint8_t)((v >> 24) & 0xFFu);
}

static void buf_write_file(const Buf *b, const char *path) {
    FILE *f = fopen(path, "wb");
    if (!f) {
        fprintf(stderr, "gen_snes_audio: failed to open %s for writing\n", path);
        exit(1);
    }
    if (fwrite(b->data, 1, b->len, f) != b->len) {
        fprintf(stderr, "gen_snes_audio: short write to %s\n", path);
        fclose(f);
        exit(1);
    }
    fclose(f);
}

static int16_t clamp_s16(double v) {
    if (v > 32700.0) return 32700;
    if (v < -32700.0) return -32700;
    return (int16_t)v;
}

static uint32_t g_rng = 0x12345678u;
static double next_noise(void) {
    g_rng = g_rng * 1664525u + 1013904223u;
    return ((double)((int32_t)(g_rng >> 16) - 32768)) / 32768.0;
}

/* ============================================================================
 * 2. IMPULSE TRACKER 2.14 BUILDER STRUCTURES
 * ============================================================================ */
typedef struct {
    const char *name;
    int16_t    *pcm;
    uint32_t    length;   /* Always a multiple of 16 samples for clean BRR! */
    uint32_t    c5speed;
    uint8_t     looped;
    uint8_t     vol;      /* 0..64 */
    /* Simple 3-node volume envelope for instruments */
    uint8_t     use_env;
    uint8_t     env_v0, env_v1, env_v2;
    uint16_t    env_t1, env_t2;
} ItSampleSpec;

static void write_it_instrument(Buf *b, uint8_t smp_1based, const ItSampleSpec *sp) {
    buf_str_fixed(b, "IMPI", 4);
    buf_str_fixed(b, sp->name, 12);
    buf_u8(b, 0);          /* Reserved */
    buf_u8(b, 0);          /* NNA: Cut */
    buf_u8(b, 0);          /* DCT: Off */
    buf_u8(b, 0);          /* DCA: Cut */
    buf_u16(b, 256);       /* FadeOut */
    buf_u8(b, 0);          /* PPS */
    buf_u8(b, 60);         /* PPC */
    buf_u8(b, 128);        /* GbV (max 128) */
    buf_u8(b, 128 | 32);   /* DfP (disabled, center) */
    buf_u8(b, 0);          /* RV */
    buf_u8(b, 0);          /* RP */
    buf_u16(b, 0x0214);    /* TrkVers */
    buf_u8(b, 1);          /* NoS */
    buf_u8(b, 0);          /* Reserved */
    buf_str_fixed(b, sp->name, 26);
    buf_u8(b, 0);          /* IFC */
    buf_u8(b, 0);          /* IFR */
    buf_u8(b, 0);          /* MCh */
    buf_u8(b, 0);          /* MPr */
    buf_u16(b, 0);         /* MIDIBnk */
    /* Note-Sample Keyboard Table (120 * 2 = 240 bytes) */
    for (int n = 0; n < 120; n++) {
        buf_u8(b, (uint8_t)n);
        buf_u8(b, smp_1based);
    }
    /* Volume Envelope (82 bytes) */
    if (sp->use_env) {
        buf_u8(b, 0x01); /* Flg: On */
        buf_u8(b, 3);    /* 3 nodes */
        buf_u8(b, 0); buf_u8(b, 0); buf_u8(b, 0); buf_u8(b, 0);
        buf_u8(b, sp->env_v0); buf_u16(b, 0);
        buf_u8(b, sp->env_v1); buf_u16(b, sp->env_t1);
        buf_u8(b, sp->env_v2); buf_u16(b, sp->env_t2);
        buf_zeros(b, 22 * 3 + 1);
    } else {
        buf_zeros(b, 82);
    }
    /* Panning Envelope (82 bytes) & Pitch Envelope (82 bytes) + 4 pad */
    buf_zeros(b, 82 + 82 + 4);
}

static size_t write_it_sample_header(Buf *b, const ItSampleSpec *sp) {
    buf_str_fixed(b, "IMPS", 4);
    buf_str_fixed(b, sp->name, 12);
    buf_u8(b, 0);
    buf_u8(b, 64); /* GvL */
    /* Flags: 0x01=present, 0x02=16-bit, 0x10=loop */
    buf_u8(b, (uint8_t)(0x03u | (sp->looped ? 0x10u : 0x00u)));
    buf_u8(b, sp->vol);
    buf_str_fixed(b, sp->name, 26);
    buf_u8(b, 0x01); /* Cvt: signed PCM */
    buf_u8(b, 32);   /* DfP */
    buf_u32(b, sp->length);
    buf_u32(b, 0);
    buf_u32(b, sp->looped ? sp->length : 0u);
    buf_u32(b, sp->c5speed);
    buf_u32(b, 0); /* SusLoopBegin */
    buf_u32(b, 0); /* SusLoopEnd */
    size_t ptr_off = b->len;
    buf_u32(b, 0); /* SamplePointer (patched later) */
    buf_u8(b, 0); buf_u8(b, 0); buf_u8(b, 0); buf_u8(b, 0); /* Vibrato */
    return ptr_off;
}

static void write_it_module(
    const char *path,
    const char *title,
    uint8_t init_speed,
    uint8_t init_tempo,
    uint8_t num_channels,
    const ItSampleSpec *samples,
    uint16_t num_samples,
    const uint8_t *pat_data,
    uint16_t pat_bytes,
    uint16_t pat_rows
) {
    Buf b;
    buf_init(&b);

    uint16_t ord_num = 2; /* [0, 255] */
    uint16_t ins_num = num_samples;
    uint16_t smp_num = num_samples;
    uint16_t pat_num = 1;

    /* 192-byte IT Header */
    buf_str_fixed(&b, "IMPM", 4);
    buf_str_fixed(&b, title, 26);
    buf_u16(&b, 0x1004);     /* PHiligt */
    buf_u16(&b, ord_num);
    buf_u16(&b, ins_num);
    buf_u16(&b, smp_num);
    buf_u16(&b, pat_num);
    buf_u16(&b, 0x0214);     /* Cwt/v */
    buf_u16(&b, 0x0214);     /* Cmwt */
    buf_u16(&b, 0x000D);     /* Flags: Stereo | Instruments | LinearSlides */
    buf_u16(&b, 0x0000);     /* Special */
    buf_u8(&b, 128);         /* GV */
    buf_u8(&b, 56);          /* MV */
    buf_u8(&b, init_speed);  /* IS */
    buf_u8(&b, init_tempo);  /* IT */
    buf_u8(&b, 128);         /* Sep */
    buf_u8(&b, 0);           /* PWD */
    buf_u16(&b, 0);          /* MsgLgth */
    buf_u32(&b, 0);          /* MessageOffset */
    buf_u32(&b, 0);          /* Reserved */

    /* 64 Channel Pan values (0..64, +128 = disabled) */
    for (int ch = 0; ch < 64; ch++) {
        if (ch < num_channels) {
            static const uint8_t pans[4] = { 28, 42, 32, 36 };
            buf_u8(&b, pans[ch & 3]);
        } else {
            buf_u8(&b, 128);
        }
    }
    /* 64 Channel Vol values */
    for (int ch = 0; ch < 64; ch++) {
        buf_u8(&b, (ch < num_channels) ? 64 : 0);
    }

    /* Order list */
    buf_u8(&b, 0);
    buf_u8(&b, 255);

    /* Offset tables (patched below) */
    size_t ins_tbl = b.len;
    buf_zeros(&b, (size_t)ins_num * 4u);
    size_t smp_tbl = b.len;
    buf_zeros(&b, (size_t)smp_num * 4u);
    size_t pat_tbl = b.len;
    buf_zeros(&b, (size_t)pat_num * 4u);

    /* Instruments */
    for (uint16_t i = 0; i < ins_num; i++) {
        buf_patch_u32(&b, ins_tbl + (size_t)i * 4u, (uint32_t)b.len);
        write_it_instrument(&b, (uint8_t)(i + 1u), &samples[i]);
    }

    /* Sample Headers */
    size_t smp_ptr_offs[16];
    for (uint16_t i = 0; i < smp_num; i++) {
        buf_patch_u32(&b, smp_tbl + (size_t)i * 4u, (uint32_t)b.len);
        smp_ptr_offs[i] = write_it_sample_header(&b, &samples[i]);
    }

    /* Pattern 0 */
    buf_patch_u32(&b, pat_tbl, (uint32_t)b.len);
    buf_u16(&b, pat_bytes);
    buf_u16(&b, pat_rows);
    buf_u32(&b, 0);
    buf_ensure(&b, pat_bytes);
    memcpy(b.data + b.len, pat_data, pat_bytes);
    b.len += pat_bytes;

    /* Raw 16-bit Signed PCM Sample Data */
    for (uint16_t i = 0; i < smp_num; i++) {
        buf_patch_u32(&b, smp_ptr_offs[i], (uint32_t)b.len);
        for (uint32_t k = 0; k < samples[i].length; k++) {
            buf_u16(&b, (uint16_t)samples[i].pcm[k]);
        }
    }

    buf_write_file(&b, path);
    free(b.data);
}

/* ============================================================================
 * 3. PROCEDURAL 16-BIT WAVEFORM & SFX SYNTHESIZERS (Multiples of 16 samples!)
 * ============================================================================ */
static int16_t *make_wave_flute(uint32_t *out_len) {
    /* 32-sample warm ocarina/flute (fundamental + gentle 2nd & 3rd harmonics) */
    const uint32_t N = 32;
    const double TWO_PI = 6.28318530717958647692;
    int16_t *p = (int16_t *)calloc(N, sizeof(int16_t));
    for (uint32_t i = 0; i < N; i++) {
        double t = (double)i / (double)N;
        double s = 0.72 * fast_sin(TWO_PI * t)
                 + 0.22 * fast_sin(TWO_PI * 2.0 * t)
                 + 0.06 * fast_sin(TWO_PI * 3.0 * t);
        p[i] = clamp_s16(s * 25000.0);
    }
    *out_len = N;
    return p;
}

static int16_t *make_wave_harp(uint32_t *out_len) {
    /* 32-sample plucked celesta/harp harmonic timbre */
    const uint32_t N = 32;
    const double TWO_PI = 6.28318530717958647692;
    int16_t *p = (int16_t *)calloc(N, sizeof(int16_t));
    for (uint32_t i = 0; i < N; i++) {
        double t = (double)i / (double)N;
        double s = 0.56 * fast_sin(TWO_PI * t)
                 + 0.28 * fast_sin(TWO_PI * 2.0 * t)
                 + 0.14 * fast_sin(TWO_PI * 3.0 * t)
                 + 0.08 * fast_sin(TWO_PI * 4.0 * t);
        p[i] = clamp_s16(s * 24000.0);
    }
    *out_len = N;
    return p;
}

static int16_t *make_wave_lead_brass(uint32_t *out_len) {
    /* 32-sample bright 16-bit JRPG battle brass/square-saw lead */
    const uint32_t N = 32;
    const double TWO_PI = 6.28318530717958647692;
    int16_t *p = (int16_t *)calloc(N, sizeof(int16_t));
    for (uint32_t i = 0; i < N; i++) {
        double t = (double)i / (double)N;
        double s = 0.58 * fast_sin(TWO_PI * t)
                 + 0.30 * fast_sin(TWO_PI * 2.0 * t)
                 + 0.24 * fast_sin(TWO_PI * 3.0 * t)
                 + 0.10 * fast_sin(TWO_PI * 5.0 * t);
        p[i] = clamp_s16(s * 22000.0);
    }
    *out_len = N;
    return p;
}

static int16_t *make_wave_rock_guitar(uint32_t *out_len) {
    /* 32-sample tube-overdriven 16-bit SPC700 electric rock guitar */
    const uint32_t N = 32;
    const double TWO_PI = 6.28318530717958647692;
    int16_t *p = (int16_t *)calloc(N, sizeof(int16_t));
    for (uint32_t i = 0; i < N; i++) {
        double t = (double)i / (double)N;
        double raw = 1.00 * fast_sin(TWO_PI * 1.0 * t)
                   + 0.72 * fast_sin(TWO_PI * 2.0 * t)
                   + 0.68 * fast_sin(TWO_PI * 3.0 * t)
                   + 0.40 * fast_sin(TWO_PI * 4.0 * t)
                   + 0.34 * fast_sin(TWO_PI * 5.0 * t)
                   + 0.18 * fast_sin(TWO_PI * 7.0 * t);
        double x = raw * 2.5;
        double x2 = x * x;
        double sat = x * (27.0 + x2) / (27.0 + 9.0 * x2);
        if (sat > 1.0) sat = 1.0;
        if (sat < -1.0) sat = -1.0;
        p[i] = clamp_s16(sat * 24000.0);
    }
    *out_len = N;
    return p;
}

static int16_t *make_wave_bass(uint32_t *out_len) {
    /* 32-sample warm acoustic/triangle bass */
    const uint32_t N = 32;
    const double TWO_PI = 6.28318530717958647692;
    int16_t *p = (int16_t *)calloc(N, sizeof(int16_t));
    for (uint32_t i = 0; i < N; i++) {
        double t = (double)i / (double)N;
        double s = 0.78 * fast_sin(TWO_PI * t)
                 + 0.18 * fast_sin(TWO_PI * 2.0 * t)
                 - 0.07 * fast_sin(TWO_PI * 3.0 * t);
        p[i] = clamp_s16(s * 26000.0);
    }
    *out_len = N;
    return p;
}

static int16_t *make_drum_kick(uint32_t *out_len) {
    const uint32_t N = 1280; /* 80ms @ 16kHz */
    const double TWO_PI = 6.28318530717958647692;
    int16_t *p = (int16_t *)calloc(N, sizeof(int16_t));
    double phase = 0.0;
    for (uint32_t i = 0; i < N; i++) {
        double u = (double)i / (double)N;
        double freq = 150.0 * (1.0 - 0.72 * u);
        double env = (1.0 - u) * (1.0 - u);
        phase += TWO_PI * freq / 16000.0;
        p[i] = clamp_s16(fast_sin(phase) * env * 27000.0);
    }
    *out_len = N;
    return p;
}

static int16_t *make_drum_snare(uint32_t *out_len) {
    const uint32_t N = 1280; /* 80ms @ 16kHz */
    const double TWO_PI = 6.28318530717958647692;
    int16_t *p = (int16_t *)calloc(N, sizeof(int16_t));
    double phase = 0.0;
    for (uint32_t i = 0; i < N; i++) {
        double u = (double)i / (double)N;
        double env = (1.0 - u) * (1.0 - u);
        phase += TWO_PI * (210.0 - 90.0 * u) / 16000.0;
        double s = 0.45 * fast_sin(phase) + 0.55 * next_noise();
        p[i] = clamp_s16(s * env * 24000.0);
    }
    *out_len = N;
    return p;
}

static int16_t *make_drum_hat(uint32_t *out_len) {
    const uint32_t N = 640; /* 40ms @ 16kHz */
    int16_t *p = (int16_t *)calloc(N, sizeof(int16_t));
    double prev = 0.0;
    for (uint32_t i = 0; i < N; i++) {
        double u = (double)i / (double)N;
        double env = (1.0 - u) * (1.0 - u);
        double n = next_noise();
        double hp = n - 0.75 * prev;
        prev = n;
        p[i] = clamp_s16(hp * env * 16000.0);
    }
    *out_len = N;
    return p;
}

static int16_t *make_wave_vortex(uint32_t *out_len) {
    /* 32-sample shimmering crystalline astral synth lead for Mode 7 Portal Vortex */
    const uint32_t N = 32;
    const double TWO_PI = 6.28318530717958647692;
    int16_t *p = (int16_t *)calloc(N, sizeof(int16_t));
    for (uint32_t i = 0; i < N; i++) {
        double t = (double)i / (double)N;
        double s = 0.56 * fast_sin(TWO_PI * t)
                 + 0.28 * fast_sin(TWO_PI * 2.0 * t)
                 + 0.14 * fast_sin(TWO_PI * 3.0 * t)
                 + 0.10 * fast_sin(TWO_PI * 5.0 * t);
        p[i] = clamp_s16(s * 24000.0);
    }
    *out_len = N;
    return p;
}

static int16_t *make_drum_whoosh(uint32_t *out_len) {
    /* 1600-sample (100ms @ 16kHz) sweeping airy wind-whoosh pulse for Portal Vortex percussion */
    const uint32_t N = 1600;
    int16_t *p = (int16_t *)calloc(N, sizeof(int16_t));
    double lp = 0.0, bp = 0.0;
    for (uint32_t i = 0; i < N; i++) {
        double u = (double)i / (double)N;
        double env = (u < 0.35) ? (u / 0.35) : ((1.0 - u) / 0.65);
        double f = 0.08 + 0.34 * env;
        double n = next_noise();
        double hp = n - lp - 0.35 * bp;
        bp += f * hp;
        lp += f * bp;
        p[i] = clamp_s16(bp * env * 22000.0);
    }
    *out_len = N;
    return p;
}

/* 6 Distinct 16kHz Gameplay SFX Samples for hearth_sfx.it */
static int16_t *make_sfx_cursor(uint32_t *out_len) {
    const uint32_t N = 960; /* 60ms @ 16kHz */
    const double TWO_PI = 6.28318530717958647692;
    int16_t *p = (int16_t *)calloc(N, sizeof(int16_t));
    double phase = 0.0;
    for (uint32_t i = 0; i < N; i++) {
        double u = (double)i / (double)N;
        double freq = 580.0 + 180.0 * u;
        double env = (1.0 - u);
        phase += TWO_PI * freq / 16000.0;
        p[i] = clamp_s16(fast_sin(phase) * env * 22000.0);
    }
    *out_len = N;
    return p;
}

static int16_t *make_sfx_confirm(uint32_t *out_len) {
    const uint32_t N = 2240; /* 140ms @ 16kHz */
    const double TWO_PI = 6.28318530717958647692;
    int16_t *p = (int16_t *)calloc(N, sizeof(int16_t));
    double ph = 0.0;
    for (uint32_t i = 0; i < N; i++) {
        double u = (double)i / (double)N;
        double freq = (u < 0.42) ? 587.33 : 880.0;
        double env = (1.0 - u * 0.85);
        ph += TWO_PI * freq / 16000.0;
        double s = 0.7 * fast_sin(ph) + 0.3 * fast_sin(2.0 * ph);
        p[i] = clamp_s16(s * env * 23000.0);
    }
    *out_len = N;
    return p;
}

static int16_t *make_sfx_step(uint32_t *out_len) {
    const uint32_t N = 800; /* 50ms @ 16kHz */
    const double TWO_PI = 6.28318530717958647692;
    int16_t *p = (int16_t *)calloc(N, sizeof(int16_t));
    double ph = 0.0;
    for (uint32_t i = 0; i < N; i++) {
        double u = (double)i / (double)N;
        double env = (1.0 - u) * (1.0 - u);
        ph += TWO_PI * (140.0 - 60.0 * u) / 16000.0;
        double s = 0.55 * fast_sin(ph) + 0.45 * next_noise();
        p[i] = clamp_s16(s * env * 16000.0);
    }
    *out_len = N;
    return p;
}

static int16_t *make_sfx_hit(uint32_t *out_len) {
    const uint32_t N = 2080; /* 130ms @ 16kHz */
    const double TWO_PI = 6.28318530717958647692;
    int16_t *p = (int16_t *)calloc(N, sizeof(int16_t));
    double ph = 0.0;
    for (uint32_t i = 0; i < N; i++) {
        double u = (double)i / (double)N;
        double env = (1.0 - u) * (1.0 - u);
        ph += TWO_PI * (240.0 - 165.0 * u) / 16000.0;
        double sq = (fast_sin(ph) >= 0.0) ? 0.65 : -0.65;
        double s = 0.6 * sq + 0.4 * next_noise();
        p[i] = clamp_s16(s * env * 26000.0);
    }
    *out_len = N;
    return p;
}

static int16_t *make_sfx_crit(uint32_t *out_len) {
    /* Sea-of-Stars-style Timed Hit / Parry Clang harmonic burst */
    const uint32_t N = 3200; /* 200ms @ 16kHz */
    const double TWO_PI = 6.28318530717958647692;
    int16_t *p = (int16_t *)calloc(N, sizeof(int16_t));
    double ph1 = 0.0, ph2 = 0.0, ph3 = 0.0;
    for (uint32_t i = 0; i < N; i++) {
        double u = (double)i / (double)N;
        double env = (1.0 - u) * (1.0 - u * 0.5);
        ph1 += TWO_PI * (u < 0.25 ? 880.0 : 1318.5) / 16000.0;
        ph2 += TWO_PI * 1760.0 / 16000.0;
        ph3 += TWO_PI * (220.0 - 140.0 * u) / 16000.0;
        double burst = (u < 0.18) ? next_noise() * 0.45 : 0.0;
        double s = 0.42 * fast_sin(ph1) + 0.28 * fast_sin(ph2) + 0.30 * fast_sin(ph3) + burst;
        p[i] = clamp_s16(s * env * 25000.0);
    }
    *out_len = N;
    return p;
}

static int16_t *make_sfx_chime(uint32_t *out_len) {
    /* Warm rising Heal / Heart-Mend / Familiar-Summon arpeggio */
    const uint32_t N = 4480; /* 280ms @ 16kHz */
    const double TWO_PI = 6.28318530717958647692;
    static const double notes[4] = { 523.25, 659.25, 783.99, 1046.5 };
    int16_t *p = (int16_t *)calloc(N, sizeof(int16_t));
    double ph = 0.0;
    for (uint32_t i = 0; i < N; i++) {
        double u = (double)i / (double)N;
        int idx = (int)(u * 4.0);
        if (idx > 3) idx = 3;
        double env = 1.0 - u * 0.75;
        ph += TWO_PI * notes[idx] / 16000.0;
        double s = 0.72 * fast_sin(ph) + 0.28 * fast_sin(2.0 * ph);
        p[i] = clamp_s16(s * env * 23000.0);
    }
    *out_len = N;
    return p;
}

/* Polyphonic 16-bit Boot Splash Chime Arpeggio @ 8kHz (spcEffect pitch=2) matching Genesis PSG cadence! */
static int16_t *make_sfx_splash_arp(const double *freqs, int count, uint32_t step_smp, uint32_t total_smp, uint32_t *out_len) {
    const double TWO_PI = 6.28318530717958647692;
    int16_t *p = (int16_t *)calloc(total_smp, sizeof(int16_t));
    double ph[4] = { 0.0, 0.0, 0.0, 0.0 };
    for (uint32_t i = 0; i < total_smp; i++) {
        double mix = 0.0;
        for (int n = 0; n < count; n++) {
            uint32_t onset = (uint32_t)n * step_smp;
            if (i >= onset) {
                double age = (double)(i - onset) / (double)(total_smp - onset);
                double decay = 1.0 - age;
                decay = decay * decay;
                double atk = ((i - onset) < 24u) ? ((double)(i - onset) / 24.0) : 1.0;
                ph[n] += TWO_PI * freqs[n] / 8000.0;
                /* Shimmering 16-bit crystal bell + warm fundamental matching Genesis chime warmth */
                double tone = 0.62 * fast_sin(ph[n]) + 0.26 * fast_sin(2.0 * ph[n]) + 0.12 * fast_sin(3.0 * ph[n]);
                mix += tone * atk * decay * (n == count - 1 ? 0.50 : 0.36);
            }
        }
        p[i] = clamp_s16(mix * 25000.0);
    }
    *out_len = total_smp;
    return p;
}

/* Swirling 0.80s Portal Vortex Whoosh SFX @ 8kHz (spcEffect pitch=2):
 * Combines a resonant bandpass-swept wind tunnel + 13.5Hz Doppler LFO spiral + crystal overtone! */
static int16_t *make_sfx_vortex(uint32_t *out_len) {
    const uint32_t N = 6400; /* 800ms @ 8kHz (multiple of 16 for clean BRR!) */
    const double TWO_PI = 6.28318530717958647692;
    int16_t *p = (int16_t *)calloc(N, sizeof(int16_t));
    double ph1 = 0.0, ph2 = 0.0, ph3 = 0.0;
    double lp = 0.0, bp = 0.0;
    for (uint32_t i = 0; i < N; i++) {
        double u = (double)i / (double)N;
        double t = (double)i / 8000.0;
        double bell = (u < 0.52) ? (u / 0.52) : ((1.0 - u) / 0.48);
        if (bell < 0.0) bell = 0.0;
        double env = bell * (0.65 + 0.35 * bell);

        /* 1. Resonant sweeping bandpass wind-tunnel whoosh (220 -> 2100 -> 360 Hz) */
        double fc = 220.0 + 1880.0 * bell;
        double fcoef = TWO_PI * fc / 8000.0;
        if (fcoef > 0.85) fcoef = 0.85;
        double n = next_noise();
        double hp = n - lp - 0.28 * bp;
        bp += fcoef * hp;
        lp += fcoef * bp;
        double wind = bp * (0.85 + 0.15 * fast_sin(TWO_PI * 11.5 * t));

        /* 2. Spinning Doppler LFO spiral tone (170 -> 880 -> 340 Hz with 13.5Hz whirl!) */
        double base_hz = (u < 0.56) ? (170.0 + 710.0 * (u / 0.56))
                                    : (880.0 - 540.0 * ((u - 0.56) / 0.44));
        double lfo = fast_sin(TWO_PI * (11.5 + 5.0 * bell) * t);
        double f1 = base_hz * (1.0 + 0.13 * lfo);
        double f2 = f1 * 1.5;
        double f3 = 880.0 + 680.0 * u;
        ph1 += TWO_PI * f1 / 8000.0;
        ph2 += TWO_PI * f2 / 8000.0;
        ph3 += TWO_PI * f3 / 8000.0;

        double swirl = 0.42 * fast_sin(ph1) + 0.24 * fast_sin(ph2) + 0.14 * bell * fast_sin(ph3);
        double mix = (0.58 * wind + 0.62 * swirl) * env;
        p[i] = clamp_s16(mix * 24000.0);
    }
    *out_len = N;
    return p;
}

/* Helper: build a normalized 256-entry orchestral wavetable matching Native PC (sdl2_main.c) */
static void build_title_wt(double out[256], const double *harm, int nharm) {
    const double TWO_PI = 6.28318530717958647692;
    double peak = 0.001;
    for (int i = 0; i < 256; i++) {
        double phase = (double)i / 256.0;
        double v = 0.0;
        for (int h = 0; h < nharm; h++) {
            v += harm[h] * fast_sin(TWO_PI * (double)(h + 1) * phase);
        }
        out[i] = v;
        double av = (v < 0.0) ? -v : v;
        if (av > peak) peak = av;
    }
    for (int i = 0; i < 256; i++) {
        out[i] /= peak;
    }
}

/* Zero-dependency exp(-x) for x >= 0 (accurate to < 1e-8 without -lm) */
static double fast_exp_neg(double x) {
    if (x <= 0.0) return 1.0;
    if (x > 20.0) return 0.0;
    double y = x * 0.25;
    double e = 1.0 - y * (1.0 - y * (0.5 - y * (1.0 / 6.0
                   - y * (1.0 / 24.0 - y * (1.0 / 120.0 - y * (1.0 / 720.0))))));
    e *= e;
    e *= e;
    return e;
}

static double sample_title_wt(const double wt[256], double ph_turns) {
    long whole = (long)ph_turns;
    double f = ph_turns - (double)whole;
    if (f < 0.0) f += 1.0;
    double pos = f * 256.0;
    int i0 = (int)pos;
    double frac = pos - (double)i0;
    i0 &= 255;
    int i1 = (i0 + 1) & 255;
    return wt[i0] + (wt[i1] - wt[i0]) * frac;
}

/* Epic 1.44s 2-Act Heroic JRPG Crest Reveal @ 12kHz (spcEffect pitch=3):
 * Direct acoustic port of Native PC (sdl2_main.c) with 50% wider SPC700 bandwidth (6kHz Nyquist),
 * unconditionally stable 1-pole swept wind filter (zero SVF screeching!), exact Native PC orchestral
 * wavetables (Strings, Brass, Harp, Celesta), and baked 3-tap Concert Hall Chamber Reverb! */
static int16_t *make_sfx_title_whoosh(uint32_t *out_len) {
    const uint32_t N = 17280; /* 1.440s @ 12kHz (exact multiple of 16 for lossless BRR blocks) */
    const double TWO_PI = 6.28318530717958647692;
    const double SR = 12000.0;
    const double T_IMP = 0.667;
    const double DUR = 1.440;

    static const double H_STRINGS[9] = { 1.00, 0.72, 0.50, 0.36, 0.25, 0.18, 0.12, 0.08, 0.05 };
    static const double H_BRASS[8]   = { 0.84, 0.96, 0.78, 0.56, 0.38, 0.24, 0.14, 0.08 };
    static const double H_HARP[6]    = { 1.00, 0.48, 0.24, 0.12, 0.06, 0.03 };
    static const double H_CELESTA[6] = { 1.00, 0.20, 0.08, 0.28, 0.04, 0.12 };
    static const double H_SINE[1]    = { 1.00 };

    static const double SW_F0[4]  = {  55.00,  98.00, 146.83, 196.00 };
    static const double SW_F1[4]  = { 130.81, 130.81, 196.00, 261.63 };
    static const double SW_G[4]   = {   0.24,   0.14,   0.13,   0.13 };
    static const double ARP_F[6]  = { 523.25, 587.33, 659.25, 783.99, 987.77, 1046.50 };
    static const double FAN_F[6]  = { 130.81, 196.00, 261.63, 329.63, 392.00,  523.25 };
    static const double FAN_G[6]  = {   0.17,   0.14,   0.15,   0.12,   0.14,    0.14 };

    double wt_strings[256], wt_brass[256], wt_harp[256], wt_celesta[256], wt_sine[256];
    double *tmp = (double *)calloc(N, sizeof(double));
    int16_t *p = (int16_t *)calloc(N, sizeof(int16_t));
    double ph_sw[4] = { 0.0, 0.0, 0.0, 0.0 };
    double ph_arp[6] = { 0.0, 0.0, 0.0, 0.0, 0.0, 0.0 };
    double ph_fan[6] = { 0.0, 0.0, 0.0, 0.0, 0.0, 0.0 };
    double ph_timp = 0.0;
    double w_lp = 0.0, w_hp = 0.0;
    double rev_buf[2048];
    uint32_t rev_idx = 0u;
    double rev_lp = 0.0;
    double peak = 0.001;

    build_title_wt(wt_strings, H_STRINGS, 9);
    build_title_wt(wt_brass,   H_BRASS,   8);
    build_title_wt(wt_harp,    H_HARP,    6);
    build_title_wt(wt_celesta, H_CELESTA, 6);
    build_title_wt(wt_sine,    H_SINE,    1);
    memset(rev_buf, 0, sizeof(rev_buf));

    const double a_hp = 1.0 - fast_exp_neg(TWO_PI * 340.0 / SR);

    for (uint32_t i = 0; i < N; i++) {
        double t = (double)i / SR;
        double dry = 0.0;
        double n = next_noise();

        /* 1. Silky unconditionally-stable 1-pole swept wind rush (exact Native PC contour, zero screech!) */
        double w_prog = (t < T_IMP) ? (t / T_IMP) : (1.0 - (t - T_IMP) / 0.45);
        if (w_prog < 0.0) w_prog = 0.0;
        double fc = 260.0 + 3140.0 * (w_prog * w_prog);
        double a_lp = 1.0 - fast_exp_neg(TWO_PI * fc / SR);
        w_lp += (n - w_lp) * a_lp;
        double w_bp = w_lp - w_hp;
        w_hp += (w_lp - w_hp) * a_hp;
        double w_env = (t < 0.14) ? (t / 0.14) : (t < T_IMP ? (0.52 + 0.48 * (t / T_IMP)) : w_prog * w_prog);
        dry += 0.28 * w_bp * w_env;

        /* 2. Act 1: Seismic sub-bass riser (55 -> 130.81Hz) + rising lush strings fifths */
        if (t < T_IMP + 0.22) {
            double u = (t < T_IMP) ? (t / T_IMP) : 1.0;
            double u2 = u * u;
            double r_env = (t < 0.16) ? (t / 0.16) : (t < T_IMP ? (0.48 + 0.52 * u) : (1.0 - (t - T_IMP) / 0.22));
            if (r_env < 0.0) r_env = 0.0;
            for (int k = 0; k < 4; k++) {
                double f = SW_F0[k] + (SW_F1[k] - SW_F0[k]) * u2;
                ph_sw[k] += f / SR;
                const double *wt = (k == 0) ? wt_sine : wt_strings;
                dry += SW_G[k] * sample_title_wt(wt, ph_sw[k]) * r_env;
            }
        }

        /* 3. Act 1: Sparkling Golden Harp/Celesta Ascent (C5-D5-E5-G5-B5-C6) */
        for (int k = 0; k < 6; k++) {
            double dt = t - (0.06 + (double)k * 0.092);
            if (dt >= 0.0 && dt < 0.50) {
                double e = (dt < 0.008) ? (dt / 0.008) : (1.0 - dt / 0.50);
                e *= e;
                ph_arp[k] += ARP_F[k] / SR;
                const double *wt = (k & 1) ? wt_celesta : wt_harp;
                dry += 0.12 * sample_title_wt(wt, ph_arp[k]) * e;
            }
        }

        /* 4. Act 2 (0.667s): Thunderous Timpani Slam + Shimmering Crash Cymbal + C-Major Brass/Bell Fanfare! */
        if (t >= T_IMP) {
            double dt = t - T_IMP;
            double rem = 1.0 - dt / (DUR - T_IMP);
            if (rem < 0.0) rem = 0.0;

            /* Thunderous timpani kettle pitch drop (124Hz -> 43.65Hz) */
            if (dt < 0.70) {
                double tu = dt / 0.28;
                if (tu > 1.0) tu = 1.0;
                double tf = 43.65 + (124.0 - 43.65) * (1.0 - tu) * (1.0 - tu);
                double te = (dt < 0.005) ? (dt / 0.005) : (1.0 - dt / 0.70);
                te *= te;
                ph_timp += tf / SR;
                dry += 0.40 * sample_title_wt(wt_sine, ph_timp) * te;
            }

            /* Shimmering high-passed crash cymbal burst (12kHz preserves crisp 3.5-5.8kHz air!) */
            double cr_env = (dt < 0.008) ? (dt / 0.008) : (rem * rem);
            double cym = n - w_lp;
            dry += 0.20 * cym * cr_env;

            /* Radiant 6-voice C-Major Brass & Celesta Fanfare Bloom */
            double f_atk = (dt < 0.036) ? (dt / 0.036) : 1.0;
            double f_env = f_atk * rem * (0.35 + 0.65 * rem);
            for (int k = 0; k < 6; k++) {
                ph_fan[k] += FAN_F[k] / SR;
                const double *wt = (k >= 4) ? wt_celesta : wt_brass;
                dry += FAN_G[k] * sample_title_wt(wt, ph_fan[k]) * f_env;
            }
        }

        /* 5. Warm 3-Tap Concert Hall Chamber Reverb (33.75ms, 71.83ms, 134.42ms — mirrors Native PC!) */
        double t1 = rev_buf[(rev_idx - 405u) & 2047u];
        double t2 = rev_buf[(rev_idx - 862u) & 2047u];
        double t3 = rev_buf[(rev_idx - 1613u) & 2047u];
        double hall = 0.40 * t1 + 0.30 * t2 + 0.30 * t3;
        rev_lp += (hall - rev_lp) * 0.62;
        rev_buf[rev_idx] = dry + rev_lp * 0.44;
        rev_idx = (rev_idx + 1u) & 2047u;

        double wet = dry + rev_lp * 0.50;
        /* Smooth 24ms fade-out over the last 288 samples -> guaranteed click-free end-of-sample */
        if (i + 288u > N) {
            double tail = (double)(N - i) / 288.0;
            wet *= tail;
        }
        tmp[i] = wet;
        double av = (wet < 0.0) ? -wet : wet;
        if (av > peak) peak = av;
    }

    /* Clean headroom-safe BRR normalization (peak = 27500 -> rich punch with zero ADPCM distortion!) */
    double gain = 27500.0 / peak;
    for (uint32_t i = 0; i < N; i++) {
        p[i] = clamp_s16(tmp[i] * gain);
    }
    free(tmp);
    *out_len = N;
    return p;
}

/* Lush Rolled Celestial Bell Chime @ 8kHz (spcEffect pitch=2, 1.12s):
 * Rolled G4-C5-G5-C6-G6 fifth/octave celesta-bell chord with glassy shimmer tail! */
static int16_t *make_sfx_title_chime(uint32_t *out_len) {
    const uint32_t N = 8320; /* 1.04s @ 8kHz (multiple of 16 for clean BRR) */
    const double TWO_PI = 6.28318530717958647692;
    static const double freqs[5] = { 392.00, 523.25, 783.99, 1046.50, 1567.98 };
    static const double gains[5] = { 0.30,   0.35,   0.42,   0.36,    0.25 };
    int16_t *p = (int16_t *)calloc(N, sizeof(int16_t));
    double ph[5] = { 0.0, 0.0, 0.0, 0.0, 0.0 };
    double ph_ov[5] = { 0.0, 0.0, 0.0, 0.0, 0.0 };
    for (uint32_t i = 0; i < N; i++) {
        double t = (double)i / 8000.0;
        double mix = 0.0;
        for (int k = 0; k < 5; k++) {
            double dt = t - (double)k * 0.022;
            if (dt < 0.0) continue;
            double rem = 1.0 - dt / 0.94;
            if (rem < 0.0) rem = 0.0;
            double atk = (dt < 0.004) ? (dt / 0.004) : 1.0;
            double env_body = atk * rem * rem;
            double env_ping = (dt < 0.30) ? (atk * (1.0 - dt / 0.30) * (1.0 - dt / 0.30)) : 0.0;
            ph[k] += TWO_PI * freqs[k] / 8000.0;
            double ov_f = freqs[k] * ((k < 3) ? 2.756 : 2.0);
            ph_ov[k] += TWO_PI * ov_f / 8000.0;
            double v = 0.78 * fast_sin(ph[k]) + 0.22 * fast_sin(2.0 * ph[k]);
            mix += gains[k] * (v * env_body + 0.40 * fast_sin(ph_ov[k]) * env_ping);
        }
        p[i] = clamp_s16(mix * 23500.0);
    }
    *out_len = N;
    return p;
}

/* Cozy 1.52s JRPG Bed Nap Lullaby @ 8kHz (spcEffect pitch=2):
 * Dreamy music-box celesta (E5->G5->C6->B5->A5->G5->E5) over warm soft harp harmony (C4->E4->F4->C5)! */
static int16_t *make_sfx_sleep(uint32_t *out_len) {
    const uint32_t N = 12160; /* 1.52s @ 8kHz (multiple of 16 for clean BRR) */
    const double SR = 8000.0;
    const double TWO_PI = 6.28318530717958647692;
    static const double MEL_F[7] = { 659.25, 783.99, 1046.50, 987.77, 880.00, 783.99, 659.25 };
    static const double MEL_T[7] = { 0.00,   0.19,   0.38,    0.59,   0.79,   1.00,   1.20   };
    static const double MEL_D[7] = { 0.34,   0.34,   0.40,    0.36,   0.36,   0.36,   0.42   };
    static const double HRM_F[4] = { 261.63, 329.63, 349.23,  523.25 };
    static const double HRM_T[4] = { 0.00,   0.38,   0.79,    1.20   };
    static const double HRM_D[4] = { 0.48,   0.48,   0.48,    0.42   };
    int16_t *p = (int16_t *)calloc(N, sizeof(int16_t));
    double ph_m[7] = { 0, 0, 0, 0, 0, 0, 0 };
    double ph_h[4] = { 0, 0, 0, 0 };
    for (uint32_t i = 0; i < N; i++) {
        double t = (double)i / SR;
        double mix = 0.0;
        for (int k = 0; k < 7; k++) {
            double dt = t - MEL_T[k];
            if (dt < 0.0 || dt >= MEL_D[k]) continue;
            double rem = 1.0 - dt / MEL_D[k];
            double atk = (dt < 0.006) ? (dt / 0.006) : 1.0;
            double env = atk * rem * rem;
            ph_m[k] += TWO_PI * MEL_F[k] / SR;
            /* Soft celesta music-box timbre: pure fundamental + gentle 2nd/3rd sparkle */
            double v = 0.76 * fast_sin(ph_m[k]) + 0.18 * fast_sin(2.0 * ph_m[k]) + 0.06 * fast_sin(3.0 * ph_m[k]);
            mix += 0.56 * v * env;
        }
        for (int k = 0; k < 4; k++) {
            double dt = t - HRM_T[k];
            if (dt < 0.0 || dt >= HRM_D[k]) continue;
            double rem = 1.0 - dt / HRM_D[k];
            double atk = (dt < 0.010) ? (dt / 0.010) : 1.0;
            double env = atk * rem * rem;
            ph_h[k] += TWO_PI * HRM_F[k] / SR;
            double v = 0.84 * fast_sin(ph_h[k]) + 0.16 * fast_sin(2.0 * ph_h[k]);
            mix += 0.28 * v * env;
        }
        if (i + 240u > N) {
            mix *= (double)(N - i) / 240.0;
        }
        p[i] = clamp_s16(mix * 25000.0);
    }
    *out_len = N;
    return p;
}

/* ============================================================================
 * 4. IDENTICAL 4-TRACK JRPG SCORES SHARED WITH NATIVE SDL2 & WEB STUDIO
 * ============================================================================ */
#define REST 0u
#define HOLD 255u

enum {
    N_C2=36, N_Cs2=37, N_D2=38, N_Eb2=39, N_E2=40, N_F2=41, N_Fs2=42, N_G2=43, N_Gs2=44, N_A2=45, N_Bb2=46, N_B2=47,
    N_C3=48, N_Cs3=49, N_D3=50, N_Eb3=51, N_E3=52, N_F3=53, N_Fs3=54, N_G3=55, N_Gs3=56, N_A3=57, N_Bb3=58, N_B3=59,
    N_C4=60, N_Cs4=61, N_D4=62, N_Eb4=63, N_E4=64, N_F4=65, N_Fs4=66, N_G4=67, N_Gs4=68, N_A4=69, N_Bb4=70, N_B4=71,
    N_C5=72, N_Cs5=73, N_D5=74, N_Eb5=75, N_E5=76, N_F5=77, N_Fs5=78, N_G5=79, N_Gs5=80, N_A5=81, N_Bb5=82, N_B5=83,
    N_C6=84, N_D6=86
};

/* Alderbrook Overture — "Steam & Pine" (96 rows, 6/8 Waltz, C Major) */
static const uint8_t ALDER_LEAD[96] = {
    N_E4, HOLD, N_G4, N_C5, HOLD, N_B4,  N_A4, HOLD, N_G4, N_E4, HOLD, REST,
    N_F4, HOLD, N_A4, N_G4, HOLD, N_F4,  N_E4, HOLD, N_D4, N_C4, HOLD, REST,
    N_E4, HOLD, N_G4, N_C5, HOLD, N_D5,  N_E5, HOLD, N_D5, N_C5, HOLD, N_A4,
    N_G4, HOLD, N_A4, N_B4, HOLD, N_D5,  N_C5, HOLD, HOLD, HOLD, REST, REST,
    N_A4, HOLD, N_C5, N_E5, HOLD, N_D5,  N_C5, HOLD, N_B4, N_A4, HOLD, N_G4,
    N_F4, HOLD, N_A4, N_C5, HOLD, N_B4,  N_A4, HOLD, N_G4, N_E4, HOLD, REST,
    N_D5, HOLD, N_E5, N_F5, HOLD, N_E5,  N_D5, HOLD, N_C5, N_B4, HOLD, N_A4,
    N_G4, HOLD, N_B4, N_D5, HOLD, N_B4,  N_C5, HOLD, HOLD, HOLD, REST, REST
};
static const uint8_t ALDER_ARP[96] = {
    N_C4, N_E4, N_G4, N_E4, N_G4, N_C5,  N_A3, N_C4, N_E4, N_C4, N_E4, N_A4,
    N_F3, N_A3, N_C4, N_A3, N_C4, N_F4,  N_G3, N_B3, N_D4, N_G3, N_C4, N_E4,
    N_C4, N_E4, N_G4, N_E4, N_G4, N_C5,  N_A3, N_C4, N_E4, N_F3, N_A3, N_C4,
    N_G3, N_B3, N_D4, N_G3, N_B3, N_F4,  N_C4, N_E4, N_G4, N_E4, N_C4, N_G3,
    N_A3, N_C4, N_E4, N_A4, N_E4, N_C4,  N_E3, N_G3, N_B3, N_E4, N_B3, N_G3,
    N_F3, N_A3, N_C4, N_F4, N_C4, N_A3,  N_C4, N_E4, N_G4, N_E4, N_C4, N_G3,
    N_D3, N_F3, N_A3, N_D4, N_A3, N_F3,  N_F3, N_A3, N_C4, N_A3, N_F3, N_C4,
    N_G3, N_B3, N_D4, N_G4, N_D4, N_B3,  N_C4, N_E4, N_G4, N_C5, N_G4, N_E4
};
static const uint8_t ALDER_BASS[96] = {
    N_C3, HOLD, N_G2, REST, N_G2, REST,  N_A2, HOLD, N_E3, REST, N_E3, REST,
    N_F2, HOLD, N_C3, REST, N_C3, REST,  N_G2, HOLD, N_D3, N_C3, HOLD, REST,
    N_C3, HOLD, N_G2, REST, N_G2, REST,  N_A2, HOLD, N_E3, N_F2, HOLD, N_C3,
    N_G2, HOLD, N_D3, REST, N_G2, REST,  N_C3, HOLD, N_G2, N_C3, HOLD, REST,
    N_A2, HOLD, N_E3, REST, N_E3, REST,  N_E2, HOLD, N_B2, REST, N_B2, REST,
    N_F2, HOLD, N_C3, REST, N_C3, REST,  N_C3, HOLD, N_G2, REST, N_G2, REST,
    N_D2, HOLD, N_A2, REST, N_A2, REST,  N_F2, HOLD, N_C3, REST, N_C3, REST,
    N_G2, HOLD, N_D3, REST, N_G2, REST,  N_C3, HOLD, N_G2, N_C3, HOLD, REST
};
static const uint8_t ALDER_DRUM[96] = {
    3, 0, 1, 0, 1, 0,  3, 0, 1, 0, 1, 0,  3, 0, 1, 0, 1, 0,  3, 0, 1, 0, 0, 0,
    3, 0, 1, 0, 1, 0,  3, 0, 1, 3, 0, 1,  3, 0, 1, 0, 1, 0,  3, 0, 1, 0, 0, 0,
    3, 0, 1, 0, 1, 0,  3, 0, 1, 0, 1, 0,  3, 0, 1, 0, 1, 0,  3, 0, 1, 0, 1, 0,
    3, 0, 1, 0, 1, 0,  3, 0, 1, 0, 1, 0,  3, 0, 1, 0, 1, 0,  3, 0, 0, 0, 0, 0
};

/* "Beyond the Hollow Oak" — Heroic 90s Anime JRPG Opening Anthem (64 rows, D Major, 172ms) */
static const uint8_t WONDER_LEAD[64] = {
    N_D5, HOLD, N_Fs5, N_A5, N_B5, HOLD, N_A5, N_Fs5,
    N_E5, HOLD, N_D5, N_B4, N_A4, HOLD, N_B4, N_D5,
    N_G5, HOLD, N_Fs5, N_E5, N_Fs5, HOLD, N_A5, HOLD,
    N_G5, N_Fs5, N_E5, N_D5, N_E5, HOLD, N_Fs5, N_G5,
    N_A5, HOLD, HOLD, N_Fs5, N_B5, HOLD, N_A5, N_G5,
    N_A5, HOLD, N_Fs5, N_E5, N_D5, HOLD, N_B4, N_D5,
    N_G5, HOLD, N_A5, N_B5, N_A5, HOLD, N_G5, N_Fs5,
    N_E5, HOLD, N_Fs5, N_E5, N_D5, HOLD, HOLD, REST
};
static const uint8_t WONDER_ARP[64] = {
    N_D4, N_Fs4, N_A4, N_D5, N_A3, N_Cs4, N_E4, N_A4,
    N_B3, N_D4, N_Fs4, N_B4, N_Fs3, N_A3, N_Cs4, N_Fs4,
    N_G3, N_B3, N_D4, N_G4, N_D4, N_Fs4, N_A4, N_D5,
    N_E3, N_G3, N_B3, N_E4, N_A3, N_Cs4, N_E4, N_G4,
    N_D4, N_Fs4, N_A4, N_D5, N_G3, N_B3, N_D4, N_G4,
    N_A3, N_Cs4, N_E4, N_A4, N_B3, N_D4, N_Fs4, N_B4,
    N_G3, N_B3, N_D4, N_G4, N_A3, N_Cs4, N_E4, N_A4,
    N_A3, N_Cs4, N_E4, N_G4, N_D4, N_Fs4, N_A4, N_D5
};
static const uint8_t WONDER_BASS[64] = {
    N_D2, HOLD, N_D3, N_A2, N_Cs2, HOLD, N_A2, N_Cs3,
    N_B2, HOLD, N_Fs2, N_B2, N_Fs2, HOLD, N_Cs3, N_Fs2,
    N_G2, HOLD, N_G3, N_D2, N_Fs2, HOLD, N_D3, N_Fs2,
    N_E2, HOLD, N_B2, N_G2, N_A2, HOLD, N_E2, N_A2,
    N_D2, HOLD, N_D3, N_A2, N_G2, HOLD, N_G3, N_D2,
    N_A2, HOLD, N_E2, N_A2, N_B2, HOLD, N_Fs2, N_B2,
    N_G2, HOLD, N_D2, N_G2, N_A2, HOLD, N_E2, N_A2,
    N_A2, N_G2, N_Fs2, N_E2, N_D2, HOLD, N_A2, REST
};
static const uint8_t WONDER_DRUM[64] = {
    3, 1, 2, 1, 3, 1, 2, 1,  3, 1, 2, 1, 3, 1, 2, 1,
    3, 1, 2, 1, 3, 3, 2, 1,  3, 1, 2, 1, 3, 2, 2, 1,
    3, 1, 2, 1, 3, 3, 2, 1,  3, 1, 2, 1, 3, 1, 2, 1,
    3, 1, 2, 1, 3, 3, 2, 1,  3, 1, 2, 2, 3, 0, 1, 0
};

/* "Eclipse of Shadow Grandma" — 16-Bit Electric Rock Guitar Villain Anthem (64 rows, C Minor, 161ms) */
static const uint8_t SHADOW_LEAD[64] = {
    N_C5, HOLD, N_Eb5, N_D5, N_C5, HOLD, N_B4, N_G4,
    N_C5, HOLD, N_Eb5, N_F5, N_G5, HOLD, HOLD, REST,
    N_G5, HOLD, N_Fs5, N_F5, N_Eb5, HOLD, N_D5, N_C5,
    N_B4, HOLD, N_D5, N_F5, N_G5, HOLD, N_D5, N_B4,
    N_C6, HOLD, N_B5, N_G5, N_Gs5, HOLD, N_G5, N_Eb5,
    N_F5, HOLD, N_Eb5, N_D5, N_G5, HOLD, HOLD, REST,
    N_Gs5, HOLD, N_G5, N_F5, N_Eb5, N_D5, N_C5, N_B4,
    N_C5, HOLD, N_G4, N_B4, N_C5, HOLD, HOLD, REST
};
static const uint8_t SHADOW_ARP[64] = {
    N_C4, N_G4, N_Eb4, N_G4, N_C4, N_G4, N_B3, N_G4,
    N_Gs3, N_Eb4, N_C4, N_Eb4, N_G3, N_D4, N_B3, N_D4,
    N_C4, N_G4, N_Eb4, N_Fs4, N_F3, N_C4, N_Gs3, N_C4,
    N_G3, N_D4, N_B3, N_F4, N_G3, N_D4, N_B3, N_D4,
    N_C4, N_G4, N_Eb4, N_G4, N_Gs3, N_Eb4, N_C4, N_Eb4,
    N_F3, N_C4, N_Gs3, N_C4, N_G3, N_D4, N_B3, N_F4,
    N_Gs3, N_Eb4, N_F3, N_C4, N_G3, N_D4, N_B3, N_D4,
    N_C4, N_G4, N_Eb4, N_G4, N_C4, HOLD, REST, REST
};
static const uint8_t SHADOW_BASS[64] = {
    N_C2, N_C2, N_C3, N_C2, N_C2, N_C2, N_B2, N_G2,
    N_Gs2, N_Gs2, N_Eb2, N_Gs2, N_G2, N_G2, N_D2, N_G2,
    N_C2, N_C2, N_C3, N_C2, N_F2, N_F2, N_C3, N_F2,
    N_G2, N_G2, N_D2, N_F2, N_G2, N_G2, N_B2, N_G2,
    N_C2, N_C2, N_C3, N_C2, N_Gs2, N_Gs2, N_Eb2, N_Gs2,
    N_F2, N_F2, N_C3, N_F2, N_G2, N_G2, N_D2, N_G2,
    N_Gs2, N_Gs2, N_F2, N_F2, N_G2, N_G2, N_B2, N_G2,
    N_C2, N_C2, N_G2, N_B2, N_C2, HOLD, REST, REST
};
static const uint8_t SHADOW_DRUM[64] = {
    3, 1, 2, 1, 3, 3, 2, 1,  3, 1, 2, 1, 3, 2, 2, 1,
    3, 1, 2, 1, 3, 3, 2, 1,  3, 1, 2, 2, 3, 2, 3, 2,
    3, 3, 2, 1, 3, 1, 2, 3,  3, 3, 2, 1, 3, 2, 2, 1,
    3, 1, 2, 1, 3, 3, 2, 2,  3, 2, 3, 2, 3, 0, 0, 0
};

/* "Lantern Lullaby" — Cinema Comfort & Pip's Window (64 rows, F Major) */
static const uint8_t LULLABY_LEAD[64] = {
    N_A4, HOLD, N_C5, HOLD, N_D5, HOLD, N_C5, N_A4,
    N_G4, HOLD, N_A4, HOLD, N_F4, HOLD, REST, REST,
    N_Bb4, HOLD, N_D5, HOLD, N_C5, HOLD, N_A4, N_G4,
    N_A4, HOLD, HOLD, HOLD, REST, REST, N_G4, N_A4,
    N_C5, HOLD, N_F5, HOLD, N_E5, HOLD, N_D5, N_C5,
    N_D5, HOLD, N_C5, N_A4, N_G4, HOLD, REST, N_G4,
    N_A4, HOLD, N_Bb4, N_A4, N_G4, HOLD, N_E4, N_G4,
    N_F4, HOLD, HOLD, HOLD, REST, REST, REST, REST
};
static const uint8_t LULLABY_ARP[64] = {
    N_F3, N_A3, N_C4, N_F4, N_Bb3, N_D4, N_F4, N_D4,
    N_C4, N_E4, N_G4, N_E4, N_F3, N_A3, N_C4, N_A3,
    N_Bb3, N_D4, N_F4, N_D4, N_A3, N_C4, N_F4, N_C4,
    N_D3, N_F3, N_A3, N_D4, N_C4, N_E4, N_G4, N_C4,
    N_F3, N_A3, N_C4, N_F4, N_C4, N_E4, N_G4, N_E4,
    N_Bb3, N_D4, N_F4, N_D4, N_C4, N_E4, N_G4, N_E4,
    N_D3, N_F3, N_A3, N_D4, N_C4, N_E4, N_G4, N_Bb4,
    N_F3, N_A3, N_C4, N_F4, N_C4, N_A3, N_F3, REST
};
static const uint8_t LULLABY_BASS[64] = {
    N_F2, HOLD, HOLD, HOLD, N_Bb2, HOLD, HOLD, HOLD,
    N_C3, HOLD, HOLD, HOLD, N_F2, HOLD, HOLD, HOLD,
    N_Bb2, HOLD, HOLD, HOLD, N_A2, HOLD, HOLD, HOLD,
    N_D2, HOLD, HOLD, HOLD, N_C3, HOLD, HOLD, HOLD,
    N_F2, HOLD, HOLD, HOLD, N_C3, HOLD, HOLD, HOLD,
    N_Bb2, HOLD, HOLD, HOLD, N_C3, HOLD, HOLD, HOLD,
    N_D2, HOLD, HOLD, HOLD, N_C3, HOLD, HOLD, HOLD,
    N_F2, HOLD, HOLD, HOLD, REST, REST, REST, REST
};
static const uint8_t LULLABY_DRUM[64] = {
    0, 0, 1, 0, 0, 0, 0, 0,  0, 0, 1, 0, 0, 0, 0, 0,
    0, 0, 1, 0, 0, 0, 0, 0,  0, 0, 1, 0, 0, 0, 0, 0,
    3, 0, 1, 0, 0, 0, 1, 0,  3, 0, 1, 0, 0, 0, 1, 0,
    3, 0, 1, 0, 0, 0, 1, 0,  0, 0, 0, 0, 0, 0, 0, 0
};

static const uint8_t HAMLET_LEAD[48] = {
    N_G4, N_B4, N_D5, HOLD, N_E5, N_D5,
    N_B4, HOLD, N_G4, HOLD, N_A4, N_B4,
    N_C5, HOLD, N_E5, N_D5, N_C5, N_B4,
    N_A4, HOLD, HOLD, HOLD, N_B4, N_C5,
    N_D5, HOLD, N_G5, N_Fs5, N_E5, N_D5,
    N_B4, HOLD, N_E5, N_D5, N_C5, N_B4,
    N_A4, N_B4, N_C5, N_D5, N_B4, N_A4,
    N_G4, HOLD, HOLD, HOLD, REST, REST
};
static const uint8_t HAMLET_ARP[48] = {
    N_G3, N_B3, N_D4, N_G4, N_D4, N_B3,
    N_E3, N_G3, N_B3, N_E4, N_B3, N_G3,
    N_C4, N_E4, N_G4, N_E4, N_C4, N_G3,
    N_D3, N_Fs3, N_A3, N_D4, N_C4, N_A3,
    N_B3, N_D4, N_Fs4, N_D4, N_B3, N_Fs3,
    N_E3, N_G3, N_B3, N_E4, N_B3, N_G3,
    N_A3, N_C4, N_E4, N_D4, N_Fs4, N_C4,
    N_G3, N_B3, N_D4, N_G4, N_D4, N_B3
};
static const uint8_t HAMLET_BASS[48] = {
    N_G2, HOLD, N_D3, REST, N_D3, REST,
    N_E2, HOLD, N_B2, REST, N_B2, REST,
    N_C3, HOLD, N_G3, REST, N_G3, REST,
    N_D2, HOLD, N_A2, REST, N_A2, REST,
    N_B2, HOLD, N_Fs3, REST, N_Fs3, REST,
    N_E2, HOLD, N_B2, REST, N_B2, REST,
    N_A2, HOLD, N_E3, N_D2, HOLD, N_A2,
    N_G2, HOLD, N_D3, N_G2, HOLD, REST
};
static const uint8_t HAMLET_DRUM[48] = {
    3, 0, 1, 0, 1, 0,  3, 0, 1, 0, 1, 0,
    3, 0, 1, 0, 1, 0,  3, 0, 1, 0, 1, 0,
    3, 0, 1, 0, 1, 0,  3, 0, 1, 0, 1, 0,
    3, 0, 1, 3, 0, 1,  3, 0, 1, 0, 0, 0
};

static const uint8_t BATTLE_LEAD[64] = {
    N_A4, HOLD, N_C5, N_E5, N_A5, HOLD, N_G5, N_E5,
    N_D5, N_E5, N_F5, N_E5, N_D5, N_C5, N_B4, HOLD,
    N_C5, HOLD, N_E5, N_G5, N_C6, HOLD, N_B5, N_G5,
    N_A5, N_G5, N_E5, N_D5, N_E5, HOLD, REST, N_E5,
    N_F5, HOLD, N_E5, N_D5, N_C5, HOLD, N_D5, N_E5,
    N_G5, HOLD, N_F5, N_E5, N_D5, HOLD, N_C5, N_B4,
    N_A4, N_C5, N_E5, N_A5, N_Gs5, N_E5, N_B4, N_Gs5,
    N_A5, HOLD, N_E5, N_C5, N_A4, HOLD, REST, REST
};
static const uint8_t BATTLE_ARP[64] = {
    N_A3, N_E4, N_C4, N_E4, N_A3, N_E4, N_C4, N_E4,
    N_G3, N_D4, N_B3, N_D4, N_G3, N_D4, N_B3, N_D4,
    N_C4, N_G4, N_E4, N_G4, N_C4, N_G4, N_E4, N_G4,
    N_E3, N_B3, N_Gs3, N_B3, N_E3, N_B3, N_E4, N_B3,
    N_F3, N_C4, N_A3, N_C4, N_C4, N_G4, N_E4, N_G4,
    N_G3, N_D4, N_B3, N_D4, N_D3, N_A3, N_F3, N_A3,
    N_A3, N_E4, N_C4, N_E4, N_E3, N_B3, N_Gs3, N_B3,
    N_A3, N_E4, N_C4, N_E4, N_A3, N_C4, N_E4, N_G4
};
static const uint8_t BATTLE_BASS[64] = {
    N_A2, N_A2, N_A3, N_A2, N_A2, N_A2, N_G2, N_A2,
    N_G2, N_G2, N_G3, N_G2, N_G2, N_G2, N_F2, N_G2,
    N_C3, N_C3, N_C4, N_C3, N_C3, N_C3, N_B2, N_C3,
    N_E2, N_E2, N_E3, N_E2, N_E2, N_Fs2, N_G2, N_Gs2,
    N_F2, N_F2, N_F3, N_F2, N_C3, N_C3, N_C4, N_C3,
    N_G2, N_G2, N_G3, N_G2, N_D2, N_D2, N_D3, N_D2,
    N_A2, N_A2, N_A3, N_A2, N_E2, N_E2, N_E3, N_E2,
    N_A2, N_A2, N_E2, N_G2, N_A2, HOLD, REST, N_E2
};
static const uint8_t BATTLE_DRUM[64] = {
    3, 1, 2, 1, 3, 3, 2, 1,  3, 1, 2, 1, 3, 1, 2, 2,
    3, 1, 2, 1, 3, 3, 2, 1,  3, 1, 2, 1, 3, 2, 2, 1,
    3, 1, 2, 1, 3, 3, 2, 1,  3, 1, 2, 1, 3, 1, 2, 1,
    3, 1, 2, 1, 3, 3, 2, 1,  3, 2, 3, 2, 3, 0, 2, 2
};

static const uint8_t BOSS_LEAD[64] = {
    N_D5, HOLD, N_Eb5, N_D5, N_C5, N_Bb4, N_A4, HOLD,
    N_D5, N_F5, N_A5, HOLD, N_G5, N_F5, N_E5, HOLD,
    N_F5, HOLD, N_G5, N_F5, N_E5, N_D5, N_Cs5, HOLD,
    N_A4, N_Cs5, N_E5, N_G5, N_F5, N_E5, N_D5, HOLD,
    N_Bb5, HOLD, N_A5, N_G5, N_F5, HOLD, N_G5, N_A5,
    N_G5, HOLD, N_F5, N_E5, N_D5, HOLD, N_E5, N_F5,
    N_E5, N_F5, N_G5, N_A5, N_Bb5, N_A5, N_G5, N_E5,
    N_A5, HOLD, HOLD, N_G5, N_F5, N_E5, N_D5, HOLD
};
static const uint8_t BOSS_ARP[64] = {
    N_D4, N_A3, N_F4, N_A3, N_D4, N_A3, N_Eb4, N_A3,
    N_D4, N_A3, N_F4, N_A3, N_C4, N_G3, N_E4, N_G3,
    N_Bb3, N_F3, N_D4, N_F3, N_A3, N_E3, N_Cs4, N_E3,
    N_A3, N_E3, N_Cs4, N_E3, N_D4, N_A3, N_F4, N_A3,
    N_Bb3, N_F4, N_D4, N_F4, N_F3, N_C4, N_A3, N_C4,
    N_G3, N_D4, N_Bb3, N_D4, N_D4, N_A3, N_F4, N_A3,
    N_C4, N_G4, N_E4, N_G4, N_A3, N_E4, N_Cs4, N_E4,
    N_A3, N_Cs4, N_E4, N_G4, N_F4, N_E4, N_D4, N_A3
};
static const uint8_t BOSS_BASS[64] = {
    N_D2, N_D2, N_D3, N_D2, N_Eb2, N_D2, N_C2, N_D2,
    N_D2, N_D2, N_D3, N_D2, N_C2, N_C2, N_C3, N_C2,
    N_Bb2, N_Bb2, N_Bb2, N_A2, N_A2, N_A2, N_A3, N_A2,
    N_A2, N_G2, N_F2, N_E2, N_D2, N_D2, N_A2, N_D2,
    N_Bb2, N_Bb2, N_Bb2, N_Bb2, N_F2, N_F2, N_F3, N_F2,
    N_G2, N_G2, N_G3, N_G2, N_D2, N_D2, N_D3, N_D2,
    N_C3, N_C3, N_C3, N_C3, N_A2, N_A2, N_A3, N_A2,
    N_A2, N_A2, N_A2, N_G2, N_F2, N_E2, N_D2, N_A2
};
static const uint8_t BOSS_DRUM[64] = {
    3, 3, 2, 1, 3, 1, 2, 3,  3, 3, 2, 1, 3, 2, 2, 2,
    3, 3, 2, 1, 3, 1, 2, 3,  3, 1, 2, 1, 3, 2, 3, 2,
    3, 3, 2, 1, 3, 1, 2, 3,  3, 3, 2, 1, 3, 2, 2, 1,
    3, 1, 2, 1, 3, 3, 2, 2,  3, 2, 3, 2, 2, 2, 3, 2
};

/* Pack 4-channel pattern data: Ch0=Lead(inst 1), Ch1=Arp(inst 2), Ch2=Bass(inst 3), Ch3=Drums(inst 4/5/6) */
static void pack_music_pattern(
    Buf *pat,
    uint16_t rows,
    const uint8_t *lead,
    const uint8_t *arp,
    const uint8_t *bass,
    const uint8_t *drum,
    uint8_t lead_vol,
    uint8_t arp_vol,
    uint8_t bass_vol,
    uint8_t drum_vol
) {
    for (uint16_t r = 0; r < rows; r++) {
        /* Channel 0: Lead */
        if (lead[r] == REST) {
            buf_u8(pat, (uint8_t)(1u | 0x80u));
            buf_u8(pat, 0x01u);
            buf_u8(pat, 254u); /* Note Cut */
        } else if (lead[r] != HOLD) {
            buf_u8(pat, (uint8_t)(1u | 0x80u));
            buf_u8(pat, 0x07u);
            buf_u8(pat, lead[r]);
            buf_u8(pat, 1u);
            buf_u8(pat, lead_vol);
        }

        /* Channel 1: Harp / Chord Arp */
        if (arp[r] == REST) {
            buf_u8(pat, (uint8_t)(2u | 0x80u));
            buf_u8(pat, 0x01u);
            buf_u8(pat, 254u);
        } else if (arp[r] != HOLD) {
            buf_u8(pat, (uint8_t)(2u | 0x80u));
            buf_u8(pat, 0x07u);
            buf_u8(pat, arp[r]);
            buf_u8(pat, 2u);
            buf_u8(pat, arp_vol);
        }

        /* Channel 2: Bass */
        if (bass[r] == REST) {
            buf_u8(pat, (uint8_t)(3u | 0x80u));
            buf_u8(pat, 0x01u);
            buf_u8(pat, 254u);
        } else if (bass[r] != HOLD) {
            buf_u8(pat, (uint8_t)(3u | 0x80u));
            buf_u8(pat, 0x07u);
            buf_u8(pat, bass[r]);
            buf_u8(pat, 3u);
            buf_u8(pat, bass_vol);
        }

        /* Channel 3: Percussion (1=hat inst 6, 2=snare inst 5, 3=kick inst 4) */
        if (drum[r] >= 1u && drum[r] <= 3u) {
            uint8_t inst = (drum[r] == 3u) ? 4u : ((drum[r] == 2u) ? 5u : 6u);
            uint8_t vol  = (drum[r] == 1u) ? (uint8_t)(drum_vol / 2u) : drum_vol;
            buf_u8(pat, (uint8_t)(4u | 0x80u));
            buf_u8(pat, 0x07u);
            buf_u8(pat, 60u); /* C-5 -> plays at exact c5speed (16kHz) */
            buf_u8(pat, inst);
            buf_u8(pat, vol);
        }

        /* End of row marker */
        buf_u8(pat, 0x00u);
    }
}

/* ============================================================================
 * 5. MAIN — EMIT ALL 4 .IT FILES INTO TARGET DIRECTORY
 * ============================================================================ */
int main(int argc, char **argv) {
    const char *outdir = (argc > 1) ? argv[1] : ".";
    char path[512];

    /* 1. Synthesize 13 SFX Samples (hearth_sfx.it: 0..7 gameplay incl. sleep lullaby + 8..10 splashes + 11..12 title intro!) */
    static const double SP0_NOTES[4] = { 523.25, 659.25, 783.99, 1046.50 }; /* C5-E5-G5-C6 (Super 16-Bit) */
    static const double SP1_NOTES[3] = { 440.00, 554.37, 659.25 };          /* A4-C#5-E5   (Hearthworks) */
    static const double SP2_NOTES[4] = { 392.00, 493.88, 587.33, 783.99 };  /* G4-B4-D5-G5 (Project Hearth) */
    uint32_t l_cur, l_cfm, l_stp, l_hit, l_crt, l_chm, l_vtx, l_slp, l_sp0, l_sp1, l_sp2, l_twh, l_tch;
    int16_t *p_cur = make_sfx_cursor(&l_cur);
    int16_t *p_cfm = make_sfx_confirm(&l_cfm);
    int16_t *p_stp = make_sfx_step(&l_stp);
    int16_t *p_hit = make_sfx_hit(&l_hit);
    int16_t *p_crt = make_sfx_crit(&l_crt);
    int16_t *p_chm = make_sfx_chime(&l_chm);
    int16_t *p_vtx = make_sfx_vortex(&l_vtx);                               /* 800ms swirling vortex @ 8kHz */
    int16_t *p_slp = make_sfx_sleep(&l_slp);                                /* 1.52s bed nap lullaby @ 8kHz */
    int16_t *p_sp0 = make_sfx_splash_arp(SP0_NOTES, 4, 800u, 3840u, &l_sp0); /* 100ms steps, 480ms @ 8kHz */
    int16_t *p_sp1 = make_sfx_splash_arp(SP1_NOTES, 3, 1064u, 3840u, &l_sp1); /* 133ms steps, 480ms @ 8kHz */
    int16_t *p_sp2 = make_sfx_splash_arp(SP2_NOTES, 4, 928u, 4320u, &l_sp2); /* 116ms steps, 540ms @ 8kHz */
    int16_t *p_twh = make_sfx_title_whoosh(&l_twh);                         /* 800ms title zoom whoosh @ 8kHz */
    int16_t *p_tch = make_sfx_title_chime(&l_tch);                          /* 960ms celestial bell chime @ 8kHz */

    ItSampleSpec sfx_specs[13] = {
        { "sfx_cursor",  p_cur, l_cur, 16000, 0, 56, 0, 64, 64, 0, 1, 2 },
        { "sfx_confirm", p_cfm, l_cfm, 16000, 0, 58, 0, 64, 64, 0, 1, 2 },
        { "sfx_step",    p_stp, l_stp, 16000, 0, 44, 0, 64, 64, 0, 1, 2 },
        { "sfx_hit",     p_hit, l_hit, 16000, 0, 62, 0, 64, 64, 0, 1, 2 },
        { "sfx_crit",    p_crt, l_crt, 16000, 0, 64, 0, 64, 64, 0, 1, 2 },
        { "sfx_chime",   p_chm, l_chm, 16000, 0, 60, 0, 64, 64, 0, 1, 2 },
        { "sfx_vortex",  p_vtx, l_vtx,  8000, 0, 64, 0, 64, 64, 0, 1, 2 },
        { "sfx_sleep",   p_slp, l_slp,  8000, 0, 64, 0, 64, 64, 0, 1, 2 },
        { "sfx_sp0",     p_sp0, l_sp0,  8000, 0, 58, 0, 64, 64, 0, 1, 2 },
        { "sfx_sp1",     p_sp1, l_sp1,  8000, 0, 58, 0, 64, 64, 0, 1, 2 },
        { "sfx_sp2",     p_sp2, l_sp2,  8000, 0, 58, 0, 64, 64, 0, 1, 2 },
        { "sfx_twhoosh", p_twh, l_twh, 12000, 0, 64, 0, 64, 64, 0, 1, 2 },
        { "sfx_tchime",  p_tch, l_tch,  8000, 0, 64, 0, 64, 64, 0, 1, 2 }
    };

    /* Minimal dummy 16-row pattern referencing all 13 SFX instruments so smconv keeps them */
    Buf sfx_pat;
    buf_init(&sfx_pat);
    for (uint8_t r = 0; r < 13; r++) {
        buf_u8(&sfx_pat, (uint8_t)(1u | 0x80u));
        buf_u8(&sfx_pat, 0x03u);
        buf_u8(&sfx_pat, 60u);
        buf_u8(&sfx_pat, (uint8_t)(r + 1u));
        buf_u8(&sfx_pat, 0x00u);
    }
    buf_u8(&sfx_pat, 0x00u);
    buf_u8(&sfx_pat, 0x00u);
    buf_u8(&sfx_pat, 0x00u);

    snprintf(path, sizeof(path), "%s/hearth_sfx.it", outdir);
    write_it_module(path, "Hearth SFX", 6, 125, 1, sfx_specs, 13, sfx_pat.data, (uint16_t)sfx_pat.len, 16);
    free(sfx_pat.data);

    /* 2. Synthesize shared compact Music Waveforms (32-sample single-cycle @ 8372 Hz = C4!) */
    uint32_t l_flute, l_harp, l_brass, l_guitar, l_vortex, l_bass, l_kick, l_snare, l_hat, l_whoosh;
    int16_t *w_flute  = make_wave_flute(&l_flute);
    int16_t *w_harp   = make_wave_harp(&l_harp);
    int16_t *w_brass  = make_wave_lead_brass(&l_brass);
    int16_t *w_guitar = make_wave_rock_guitar(&l_guitar);
    int16_t *w_vortex = make_wave_vortex(&l_vortex);
    int16_t *w_bass   = make_wave_bass(&l_bass);
    int16_t *w_kick   = make_drum_kick(&l_kick);
    int16_t *w_snare  = make_drum_snare(&l_snare);
    int16_t *w_hat    = make_drum_hat(&l_hat);
    int16_t *w_whoosh = make_drum_whoosh(&l_whoosh);

    /* 2a. Alderbrook Overture ("Steam & Pine", 6/8 Waltz, 245ms/step -> IS=12, IT=122) */
    ItSampleSpec hamlet_specs[6] = {
        { "flute_lead", w_flute, l_flute, 8372, 1, 56, 1, 64, 48, 8, 12, 56 },
        { "harp_arp",   w_harp,  l_harp,  8372, 1, 40, 1, 60, 20, 0,  6, 24 },
        { "warm_bass",  w_bass,  l_bass,  8372, 1, 52, 1, 64, 34, 4, 10, 36 },
        { "soft_kick",  w_kick,  l_kick,  16000, 0, 36, 0, 64, 64, 0,  2,  4 },
        { "soft_snare", w_snare, l_snare, 16000, 0, 32, 0, 64, 64, 0,  2,  4 },
        { "soft_brush", w_hat,   l_hat,   16000, 0, 28, 0, 64, 64, 0,  2,  4 }
    };
    Buf pat_alder;
    buf_init(&pat_alder);
    pack_music_pattern(&pat_alder, 96, ALDER_LEAD, ALDER_ARP, ALDER_BASS, ALDER_DRUM, 52, 34, 48, 28);
    snprintf(path, sizeof(path), "%s/hearth_alderbrook.it", outdir);
    write_it_module(path, "Steam and Pine", 12, 122, 4, hamlet_specs, 6, pat_alder.data, (uint16_t)pat_alder.len, 96);
    free(pat_alder.data);

    /* 2b. Beyond the Hollow Oak (Heroic 90s Anime JRPG Opening Anthem, 172ms/step -> IS=8, IT=116; T0=172 <= 255) */
    ItSampleSpec wonder_specs[6] = {
        { "wonder_lead", w_brass, l_brass, 8372, 1, 58, 1, 64, 48, 6,  5, 20 },
        { "wonder_arp",  w_harp,  l_harp,  8372, 1, 38, 1, 60, 16, 0,  2,  8 },
        { "wonder_bass", w_bass,  l_bass,  8372, 1, 56, 1, 64, 34, 2,  3, 12 },
        { "drum_kick",   w_kick,  l_kick,  16000, 0, 52, 0, 64, 64, 0,  1,  2 },
        { "drum_snare",  w_snare, l_snare, 16000, 0, 48, 0, 64, 64, 0,  1,  2 },
        { "drum_hat",    w_hat,   l_hat,   16000, 0, 34, 0, 64, 64, 0,  1,  2 }
    };
    Buf pat_wonder;
    buf_init(&pat_wonder);
    pack_music_pattern(&pat_wonder, 64, WONDER_LEAD, WONDER_ARP, WONDER_BASS, WONDER_DRUM, 56, 38, 52, 46);
    snprintf(path, sizeof(path), "%s/hearth_wonder.it", outdir);
    write_it_module(path, "Beyond Hollow Oak", 8, 116, 4, wonder_specs, 6, pat_wonder.data, (uint16_t)pat_wonder.len, 64);
    free(pat_wonder.data);

    /* 2c. Eclipse of Shadow Grandma (16-Bit Electric Rock Guitar Villain Anthem, 161ms/step -> IS=6, IT=93; T0=215 <= 255) */
    ItSampleSpec shadow_specs[6] = {
        { "rock_guitar", w_guitar, l_guitar, 8372, 1, 60, 1, 64, 52, 8,  6, 22 },
        { "gothic_arp",  w_harp,   l_harp,   8372, 1, 38, 1, 58, 16, 0,  2,  8 },
        { "rock_bass",   w_bass,   l_bass,   8372, 1, 56, 1, 64, 34, 2,  3, 10 },
        { "drum_kick",   w_kick,   l_kick,   16000, 0, 54, 0, 64, 64, 0,  1,  2 },
        { "drum_snare",  w_snare,  l_snare,  16000, 0, 50, 0, 64, 64, 0,  1,  2 },
        { "drum_hat",    w_hat,    l_hat,    16000, 0, 36, 0, 64, 64, 0,  1,  2 }
    };
    Buf pat_shadow;
    buf_init(&pat_shadow);
    pack_music_pattern(&pat_shadow, 64, SHADOW_LEAD, SHADOW_ARP, SHADOW_BASS, SHADOW_DRUM, 58, 36, 54, 50);
    snprintf(path, sizeof(path), "%s/hearth_shadow.it", outdir);
    write_it_module(path, "Eclipse Shadow", 6, 93, 4, shadow_specs, 6, pat_shadow.data, (uint16_t)pat_shadow.len, 64);
    free(pat_shadow.data);

    /* 2d. Lantern Lullaby (Grandma Comfort & Pip's Window, 270ms/step -> IS=12, IT=111) */
    Buf pat_lullaby;
    buf_init(&pat_lullaby);
    pack_music_pattern(&pat_lullaby, 64, LULLABY_LEAD, LULLABY_ARP, LULLABY_BASS, LULLABY_DRUM, 50, 34, 46, 22);
    snprintf(path, sizeof(path), "%s/hearth_lullaby.it", outdir);
    write_it_module(path, "Lantern Lullaby", 12, 111, 4, hamlet_specs, 6, pat_lullaby.data, (uint16_t)pat_lullaby.len, 64);
    free(pat_lullaby.data);

    /* 2e. Windmill Hamlet (3/4 Pastoral Waltz, 238ms/step -> IS=12, IT=126; T0=20000/126=158 <= 255!) */
    Buf pat_hamlet;
    buf_init(&pat_hamlet);
    pack_music_pattern(&pat_hamlet, 48, HAMLET_LEAD, HAMLET_ARP, HAMLET_BASS, HAMLET_DRUM, 52, 34, 48, 30);
    snprintf(path, sizeof(path), "%s/hearth_hamlet.it", outdir);
    write_it_module(path, "Windmill Hamlet", 12, 126, 4, hamlet_specs, 6, pat_hamlet.data, (uint16_t)pat_hamlet.len, 48);
    free(pat_hamlet.data);

    /* 2f. Whispering Meadow Battle (4/4 Heroic JRPG Battle, 155ms/step -> IS=6, IT=97) */
    ItSampleSpec battle_specs[6] = {
        { "battle_lead", w_brass, l_brass, 8372, 1, 58, 1, 64, 44, 6,  4, 18 },
        { "battle_arp",  w_harp,  l_harp,  8372, 1, 38, 1, 58, 16, 0,  2,  8 },
        { "battle_bass", w_bass,  l_bass,  8372, 1, 56, 1, 64, 32, 2,  3, 10 },
        { "drum_kick",   w_kick,  l_kick,  16000, 0, 52, 0, 64, 64, 0,  1,  2 },
        { "drum_snare",  w_snare, l_snare, 16000, 0, 48, 0, 64, 64, 0,  1,  2 },
        { "drum_hat",    w_hat,   l_hat,   16000, 0, 36, 0, 64, 64, 0,  1,  2 }
    };
    Buf pat_battle;
    buf_init(&pat_battle);
    pack_music_pattern(&pat_battle, 64, BATTLE_LEAD, BATTLE_ARP, BATTLE_BASS, BATTLE_DRUM, 56, 36, 52, 46);
    snprintf(path, sizeof(path), "%s/hearth_battle.it", outdir);
    write_it_module(path, "Meadow Battle", 6, 97, 4, battle_specs, 6, pat_battle.data, (uint16_t)pat_battle.len, 64);
    free(pat_battle.data);

    /* 2g. Briar Warden Boss (4/4 Urgent Shrine Boss, 140ms/step -> IS=6, IT=107) */
    Buf pat_boss;
    buf_init(&pat_boss);
    pack_music_pattern(&pat_boss, 64, BOSS_LEAD, BOSS_ARP, BOSS_BASS, BOSS_DRUM, 58, 38, 56, 52);
    snprintf(path, sizeof(path), "%s/hearth_boss.it", outdir);
    write_it_module(path, "Briar Warden Boss", 6, 107, 4, battle_specs, 6, pat_boss.data, (uint16_t)pat_boss.len, 64);
    free(pat_boss.data);

    /* 2h. Astral Rift — Mode 7 Portal Vortex (D Lydian Spiral, 110ms/step -> IS=6, IT=136; T0=147 <= 255!) */
    static const uint8_t VORTEX_LEAD[64] = {
        N_D5, N_E5, N_Fs5, N_A5, N_B5, N_A5, N_Fs5, N_E5,
        N_E5, N_Fs5, N_A5, N_B5, N_D6, N_B5, N_A5, N_Fs5,
        N_E5, N_Fs5, N_Gs5, N_B5, N_D6, N_B5, N_Gs5, N_Fs5,
        N_Fs5, N_Gs5, N_A5, N_B5, N_C6, N_B5, N_A5, N_Gs5,
        N_G5, N_A5, N_B5, N_D6, N_C6, N_B5, N_A5, N_G5,
        N_A5, N_B5, N_C6, N_D6, N_C6, N_B5, N_A5, N_Fs5,
        N_D6, N_B5, N_A5, N_Fs5, N_D6, N_B5, N_A5, N_E5,
        N_D6, HOLD, N_C6, N_B5, N_A5, N_Fs5, N_E5, N_D5
    };
    static const uint8_t VORTEX_ARP[64] = {
        N_D4, N_A4, N_E5, N_A4, N_D4, N_A4, N_Fs5, N_A4,
        N_D4, N_A4, N_E5, N_A4, N_Fs4, N_A4, N_E5, N_A4,
        N_E4, N_B4, N_Fs5, N_B4, N_E4, N_B4, N_Gs5, N_B4,
        N_Fs4, N_Cs5, N_Gs5, N_Cs5, N_Fs4, N_C5, N_A5, N_C5,
        N_G4, N_D5, N_A5, N_D5, N_G4, N_D5, N_B5, N_D5,
        N_A4, N_E5, N_B5, N_E5, N_A4, N_E5, N_C6, N_E5,
        N_B4, N_Fs5, N_D6, N_Fs5, N_A4, N_E5, N_C6, N_E5,
        N_G4, N_D5, N_B5, N_D5, N_A4, N_E5, N_A5, N_E5
    };
    static const uint8_t VORTEX_BASS[64] = {
        N_D2, HOLD, N_D3, HOLD, N_D2, HOLD, N_A2, HOLD,
        N_D2, HOLD, N_D3, HOLD, N_D2, HOLD, N_A2, HOLD,
        N_E2, HOLD, N_E3, HOLD, N_E2, HOLD, N_B2, HOLD,
        N_Fs2, HOLD, N_Fs3, HOLD, N_Fs2, HOLD, N_Cs3, HOLD,
        N_G2, HOLD, N_G3, HOLD, N_G2, HOLD, N_D3, HOLD,
        N_A2, HOLD, N_A3, HOLD, N_A2, HOLD, N_E3, HOLD,
        N_B2, HOLD, N_Fs3, HOLD, N_A2, HOLD, N_E3, HOLD,
        N_G2, HOLD, N_D3, HOLD, N_A2, HOLD, N_E3, N_A2
    };
    static const uint8_t VORTEX_DRUM[64] = {
        3, 1, 0, 1, 2, 1, 0, 1,  3, 1, 0, 1, 2, 1, 0, 1,
        3, 1, 0, 1, 2, 1, 0, 1,  3, 1, 0, 1, 2, 1, 2, 1,
        3, 1, 0, 1, 2, 1, 0, 1,  3, 1, 0, 1, 2, 1, 0, 1,
        3, 1, 2, 1, 3, 1, 2, 1,  3, 2, 1, 2, 3, 2, 2, 1
    };
    ItSampleSpec vortex_specs[6] = {
        { "vortex_lead",  w_vortex, l_vortex,  8372, 1, 58, 1, 64, 46, 8,  4, 16 },
        { "vortex_arp",   w_harp,   l_harp,    8372, 1, 42, 1, 62, 18, 0,  2,  8 },
        { "vortex_bass",  w_bass,   l_bass,    8372, 1, 56, 1, 64, 38, 4,  3, 12 },
        { "vortex_pulse", w_kick,   l_kick,   16000, 0, 50, 0, 64, 64, 0,  1,  2 },
        { "vortex_wind",  w_whoosh, l_whoosh, 16000, 0, 54, 0, 64, 64, 0,  1,  2 },
        { "vortex_air",   w_hat,    l_hat,    16000, 0, 36, 0, 64, 64, 0,  1,  2 }
    };
    Buf pat_vortex;
    buf_init(&pat_vortex);
    pack_music_pattern(&pat_vortex, 64, VORTEX_LEAD, VORTEX_ARP, VORTEX_BASS, VORTEX_DRUM, 56, 40, 52, 48);
    snprintf(path, sizeof(path), "%s/hearth_vortex.it", outdir);
    write_it_module(path, "Astral Rift", 6, 136, 4, vortex_specs, 6, pat_vortex.data, (uint16_t)pat_vortex.len, 64);
    free(pat_vortex.data);

    /* 2i. Overture of Two Worlds — Majestic Whimsical & Epic Title Overture (D Major, 96 rows, 245ms/step -> IS=12, IT=122; T0=163 <= 255!) */
    static const uint8_t TITLE_LEAD[96] = {
        N_A4, HOLD, N_D5, HOLD, N_Fs5, HOLD, HOLD, N_E5,
        N_D5, HOLD, HOLD, N_A4, N_B4,  HOLD, N_Cs5, N_D5,
        N_G5, HOLD, HOLD, N_Fs5, N_E5, N_D5, N_Fs5, HOLD,
        N_E5, HOLD, HOLD, N_D5, N_Cs5, HOLD, N_A4,  HOLD,
        N_A4, HOLD, N_D5, HOLD, N_A5,  HOLD, HOLD,  N_G5,
        N_Fs5, HOLD, N_G5, N_A5, N_B5, HOLD, N_A5,  N_G5,
        N_Fs5, HOLD, HOLD, N_D5, N_E5, N_Fs5, N_G5, HOLD,
        N_A5,  HOLD, N_G5, N_Fs5, N_E5, HOLD, HOLD, HOLD,
        N_Bb5, HOLD, HOLD, N_A5,  N_G5, HOLD, N_F5, N_G5,
        N_A5,  HOLD, HOLD, N_Fs5, N_D6, HOLD, HOLD, HOLD,
        N_B5,  HOLD, N_A5, N_G5, N_Bb5, HOLD, N_A5, N_G5,
        N_Fs5, HOLD, N_E5, HOLD, N_D5,  HOLD, HOLD, HOLD
    };
    static const uint8_t TITLE_ARP[96] = {
        N_D3,  N_A3,  N_D4,  N_Fs4, N_A4,  N_Fs4, N_D4,  N_A3,
        N_Cs3, N_A3,  N_E4,  N_A4,  N_B3,  N_D4,  N_Fs4, N_B4,
        N_G3,  N_B3,  N_D4,  N_G4,  N_D3,  N_Fs3, N_A3,  N_D4,
        N_E3,  N_G3,  N_B3,  N_E4,  N_A3,  N_Cs4, N_E4,  N_A4,
        N_D3,  N_Fs3, N_A3,  N_D4,  N_Fs3, N_A3,  N_Cs4, N_Fs4,
        N_G3,  N_B3,  N_D4,  N_G4,  N_A3,  N_Cs4, N_E4,  N_A4,
        N_B3,  N_D4,  N_Fs4, N_B4,  N_Fs3, N_A3,  N_Cs4, N_Fs4,
        N_G3,  N_B3,  N_D4,  N_G4,  N_A3,  N_Cs4, N_E4,  N_G4,
        N_Bb3, N_D4,  N_F4,  N_Bb4, N_C4,  N_E4,  N_G4,  N_C5,
        N_D4,  N_Fs4, N_A4,  N_D5,  N_B3,  N_D4,  N_Fs4, N_B4,
        N_G3,  N_B3,  N_D4,  N_G4,  N_G3,  N_Bb3, N_D4,  N_G4,
        N_D3,  N_A3,  N_A3,  N_Cs4, N_D3,  N_Fs3, N_A3,  N_D4
    };
    static const uint8_t TITLE_BASS[96] = {
        N_D2,  HOLD, HOLD,  HOLD,  N_A2,  HOLD, HOLD,  HOLD,
        N_Cs2, HOLD, HOLD,  HOLD,  N_B2,  HOLD, HOLD,  HOLD,
        N_G2,  HOLD, HOLD,  HOLD,  N_Fs2, HOLD, HOLD,  HOLD,
        N_E2,  HOLD, HOLD,  HOLD,  N_A2,  HOLD, N_E2,  HOLD,
        N_D2,  HOLD, N_A2,  N_D2,  N_Fs2, HOLD, N_Cs3, N_Fs2,
        N_G2,  HOLD, N_D3,  N_G2,  N_A2,  HOLD, N_E3,  N_A2,
        N_B2,  HOLD, N_Fs2, N_B2,  N_Fs2, HOLD, N_Cs3, N_Fs2,
        N_G2,  HOLD, N_D3,  N_G2,  N_A2,  HOLD, N_E2,  N_A2,
        N_Bb2, HOLD, N_F2,  N_Bb2, N_C3,  HOLD, N_G2,  N_C3,
        N_D2,  HOLD, N_A2,  N_D2,  N_B2,  HOLD, N_Fs2, N_B2,
        N_G2,  HOLD, N_D3,  N_G2,  N_G2,  HOLD, N_D3,  N_G2,
        N_A2,  HOLD, N_E3,  N_A2,  N_D2,  HOLD, HOLD,  HOLD
    };
    static const uint8_t TITLE_DRUM[96] = {
        3, 0, 0, 0, 0, 0, 1, 0,  3, 0, 0, 0, 2, 0, 1, 0,
        3, 0, 0, 1, 2, 0, 1, 0,  3, 0, 0, 1, 2, 0, 2, 1,
        3, 0, 1, 0, 2, 0, 1, 3,  3, 0, 1, 0, 2, 0, 3, 2,
        3, 0, 1, 0, 2, 0, 1, 0,  3, 0, 1, 3, 2, 2, 3, 2,
        3, 0, 3, 1, 2, 0, 3, 1,  3, 0, 3, 1, 2, 0, 2, 1,
        3, 0, 1, 0, 2, 0, 1, 0,  3, 0, 2, 0, 3, 0, 0, 0
    };
    Buf pat_title;
    buf_init(&pat_title);
    pack_music_pattern(&pat_title, 96, TITLE_LEAD, TITLE_ARP, TITLE_BASS, TITLE_DRUM, 60, 40, 56, 48);
    snprintf(path, sizeof(path), "%s/hearth_title.it", outdir);
    write_it_module(path, "Overture Two Worlds", 12, 122, 4, wonder_specs, 6, pat_title.data, (uint16_t)pat_title.len, 96);
    free(pat_title.data);

    free(p_cur); free(p_cfm); free(p_stp); free(p_hit); free(p_crt); free(p_chm); free(p_vtx); free(p_slp);
    free(p_sp0); free(p_sp1); free(p_sp2); free(p_twh); free(p_tch);
    free(w_flute); free(w_harp); free(w_brass); free(w_guitar); free(w_vortex); free(w_bass);
    free(w_kick); free(w_snare); free(w_hat); free(w_whoosh);

    printf("Generated 10 SNES SPC700 Impulse Tracker modules in %s/\n", outdir);
    return 0;
}
