/* Tests for sc02_seq and the small API around it.  Plain asserts; exits non-zero on the first failure. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sc02.h"
#include "sc02_seq.h"

static int failures;
#define CHECK(cond) do { if (!(cond)) { printf("FAIL line %d: %s\n", __LINE__, #cond); failures++; } } while (0)

static void fresh(sc02_t *c, sc02_seq_t *s, int strict)
{
    sc02_config_t cfg;
    memset(&cfg, 0, sizeof cfg);
    cfg.out_rate_hz = 22050;
    cfg.strict_ar = strict != 0;
    sc02_init(c, &cfg);
    sc02_seq_init(s, c, 3, NULL);
}

static double rms(const float *x, size_t n) { double a = 0; size_t i; for (i = 0; i < n; i++) a += x[i] * x[i]; return sqrt(a / (double)n); }

int main(void)
{
    static sc02_t chip, chip2;
    static sc02_seq_t seq, seq2;
    static float a[40000], b[40000];
    int i;

    /* names */
    CHECK(sc02_phoneme_code("PA") == 0);
    CHECK(sc02_phoneme_code("eh1") == 11);
    CHECK(sc02_phoneme_code(":A") == 58);
    CHECK(sc02_phoneme_code("nonsense") == -1);
    CHECK(sc02_phoneme_name(43) && !strcmp(sc02_phoneme_name(43), "HVC"));
    CHECK(sc02_phoneme_name(64) == NULL);

    /* before anything is pushed: silence, exactly n samples, not powered, no A/R */
    fresh(&chip, &seq, 0);
    CHECK(sc02_seq_render_f32(&seq, a, 1000) == 1000);
    CHECK(rms(a, 1000) == 0.0);
    CHECK(!sc02_request(&chip));
    CHECK(!sc02_seq_idle(&seq));

    /* text parsing: counts, settings, errors */
    CHECK(sc02_seq_say(&seq, "HF EH1 L OU") == 4);
    CHECK(sc02_seq_pending(&seq) == 4);
    CHECK(sc02_seq_say(&seq, "@rate=12 @dur=1 @pitch=150 @amp=10 @artic=3 @tone=230 PA") == 1);
    CHECK(seq.attrs.rate == 12 && seq.dur == 1 && seq.attrs.amp == 10 && seq.attrs.artic == 3 && seq.attrs.tone == 230);
    CHECK(sc02_seq_say(&seq, "HF XYZ L") == -2);            /* the second token is bad; HF before it was queued */
    CHECK(sc02_seq_pending(&seq) == 4 + 1 + 1);
    CHECK(sc02_seq_say(&seq, "@rate=99") == -1);
    CHECK(sc02_seq_say(&seq, "@bogus=1") == -1);
    CHECK(sc02_seq_say(&seq, "  \t\n,  ") == 0);
    CHECK(sc02_seq_say(&seq, "VERYLONGTOKENNAMEHERE") == -1);
    /* per-phoneme duration: NAME.D sets DR for that phoneme only */
    {
        unsigned h, mask = SC02_SEQ_DEPTH - 1;
        size_t before = sc02_seq_pending(&seq);
        CHECK(sc02_seq_say(&seq, "@dur=2 E.0 EH1.3 :A.1 I") == 4);
        CHECK(sc02_seq_pending(&seq) == before + 4);
        h = (unsigned)(seq.tail - 4) & mask;
        CHECK(seq.q[h].r[0] == ((0u << 6) | 1));                 /* E.0: DR 0 */
        CHECK(seq.q[(h + 1) & mask].r[0] == ((3u << 6) | 11));   /* EH1.3 */
        CHECK(seq.q[(h + 2) & mask].r[0] == ((1u << 6) | 58));   /* :A.1 */
        CHECK(seq.q[(h + 3) & mask].r[0] == ((2u << 6) | 7));    /* I: back to @dur */
        CHECK(seq.dur == 2);
        CHECK(sc02_seq_say(&seq, "E.4") == -1);                  /* durations are 0..3 */
        CHECK(sc02_seq_say(&seq, "E.") == -1);
        CHECK(sc02_seq_say(&seq, "XX.1") == -1);
        (void)h;
    }
    {   /* @semi: semitones from the last @pitch; @glide: R1's low bits, kept by later pitch changes */
        float hz;
        CHECK(sc02_seq_say(&seq, "@pitch=100") == 0);
        CHECK(fabsf(seq.base_hz - 100.0f) < 0.01f);
        CHECK(sc02_seq_say(&seq, "@glide=5 @semi=+12") == 0);
        hz = sc02_regs_pitch(&chip, seq.attrs.r1, seq.attrs.r2lo);
        CHECK(hz > 190.0f && hz < 210.0f && (seq.attrs.r1 & 7) == 5);   /* an octave up, to the chip's resolution */
        CHECK(sc02_seq_say(&seq, "@semi=-12") == 0);
        hz = sc02_regs_pitch(&chip, seq.attrs.r1, seq.attrs.r2lo);
        CHECK(hz > 60.0f && hz < 62.0f && (seq.attrs.r1 & 7) == 5);     /* 50 Hz is in the other bank: stops at its edge */
        CHECK(sc02_seq_say(&seq, "@semi=0") == 0);
        CHECK(fabsf(sc02_regs_pitch(&chip, seq.attrs.r1, seq.attrs.r2lo) - 100.0f) < 3.0f);
        CHECK(sc02_seq_say(&seq, "@pitch=150 @semi=0") == 0);           /* a new @pitch moves the whole tune */
        CHECK(fabsf(sc02_regs_pitch(&chip, seq.attrs.r1, seq.attrs.r2lo) - 150.0f) < 5.0f);
        CHECK((seq.attrs.r1 & 7) == 3);                                  /* @pitch picks the glide: slower field, higher pitch */
        CHECK(sc02_seq_say(&seq, "@pitch=400") == 0 && (seq.attrs.r1 & 7) == 0);
        CHECK(sc02_seq_say(&seq, "@pitch=100") == 0 && (seq.attrs.r1 & 7) == 5);
        CHECK(sc02_seq_say(&seq, "@pitch=50") == 0 && (seq.attrs.r1 & 7) == 6);
        CHECK(sc02_seq_say(&seq, "@pitch=150 @glide=5 @semi=+2") == 0 && (seq.attrs.r1 & 7) == 5);   /* yours, after @pitch */
        CHECK(sc02_seq_say(&seq, "@semi=37") == -1);
        CHECK(sc02_seq_say(&seq, "@semi=+x") == -1);
        CHECK(sc02_seq_say(&seq, "@glide=8") == -1);
        {   /* near 60 Hz bit 11 must not change within a tune: it switches at once while R1 glides (a squeal) */
            int sp, bank;
            CHECK(sc02_seq_say(&seq, "@pitch=60") == 0);
            bank = (seq.attrs.r2lo >> 3) & 1;
            CHECK(bank == 1);                                              /* room above for the accents */
            for (sp = -12; sp <= 12; sp++) {
                char t[24]; snprintf(t, sizeof t, "@semi=%+d", sp);
                CHECK(sc02_seq_say(&seq, t) == 0);
                CHECK(((seq.attrs.r2lo >> 3) & 1) == bank);
            }
            CHECK(sc02_seq_say(&seq, "@pitch=40") == 0 && ((seq.attrs.r2lo >> 3) & 1) == 0);
            CHECK(sc02_seq_say(&seq, "@semi=+12 @semi=-12") == 0 && ((seq.attrs.r2lo >> 3) & 1) == 0);
            CHECK(sc02_seq_say(&seq, "@pitch=30 @semi=-12") == 0);         /* below the chip's range: its lowest */
        }
        CHECK(sc02_seq_say(&seq, "@pitch=100 @glide=0") == 0);
    }

    {   /* the output lowpass: off by default, dulls the top when on, and off again restores the bright output exactly */
        static float a[8000], b[8000], d[8000];
        double hf_a = 0, hf_b = 0;
        int i;
        fresh(&chip, &seq, 0); sc02_seq_say(&seq, "S.0 S.0 E.0 S.0"); sc02_seq_render_f32(&seq, a, 8000);
        fresh(&chip, &seq, 0); sc02_set_lowpass(&chip, 2000.0f); sc02_seq_say(&seq, "S.0 S.0 E.0 S.0"); sc02_seq_render_f32(&seq, b, 8000);
        for (i = 1; i < 8000; i++) { hf_a += (a[i] - a[i - 1]) * (a[i] - a[i - 1]); hf_b += (b[i] - b[i - 1]) * (b[i] - b[i - 1]); }
        CHECK(hf_a > 0 && hf_b < hf_a * 0.3);                          /* the hiss of S mostly gone */
        fresh(&chip, &seq, 0); sc02_set_lowpass(&chip, 2000.0f); sc02_set_lowpass(&chip, 0.0f);
        sc02_seq_say(&seq, "S.0 S.0 E.0 S.0"); sc02_seq_render_f32(&seq, d, 8000);
        CHECK(memcmp(a, d, sizeof a) == 0);
        fresh(&chip, &seq, 0); sc02_set_lowpass(&chip, 20000.0f);         /* above what 22 kHz output carries: off */
        sc02_seq_say(&seq, "S.0 S.0 E.0 S.0"); sc02_seq_render_f32(&seq, d, 8000);
        CHECK(memcmp(a, d, sizeof a) == 0);
    }

    {   /* the bass boost: off by default, changes the sound when on, never above 24 dB, off again restores it exactly */
        static float a[8000], b[8000], d[8000];
        double lo_a = 0, lo_b = 0, sa = 0, sb = 0;
        int i;
        fresh(&chip, &seq, 0); sc02_seq_say(&seq, "@pitch=60 AH.0 AH.0 AH.0 AH.0"); sc02_seq_render_f32(&seq, a, 8000);
        fresh(&chip, &seq, 0); sc02_set_bass(&chip, 12.0f); sc02_seq_say(&seq, "@pitch=60 AH.0 AH.0 AH.0 AH.0"); sc02_seq_render_f32(&seq, b, 8000);
        for (i = 0; i < 8000; i++) { sa += a[i] * a[i]; sb += b[i] * b[i]; }
        for (i = 64; i < 8000; i++) {                                    /* a crude lowpass: 64-sample moving sums */
            double ma = 0, mb = 0; int k;
            if (i % 64) continue;
            for (k = 0; k < 64; k++) { ma += a[i - k]; mb += b[i - k]; }
            lo_a += ma * ma; lo_b += mb * mb;
        }
        CHECK(lo_b / sb > 2.0 * lo_a / sa);                              /* more of it is low end */
        fresh(&chip, &seq, 0); sc02_set_bass(&chip, 12.0f); sc02_set_bass(&chip, 0.0f);
        sc02_seq_say(&seq, "@pitch=60 AH.0 AH.0 AH.0 AH.0"); sc02_seq_render_f32(&seq, d, 8000);
        CHECK(memcmp(a, d, sizeof a) == 0);
    }

    {   /* a cold start begins in the first phoneme's shape: not from the power-up zeros, which glided up through R's
           colouring ("I" heard as "rye").  The first 15 ms of a cold AH1 has its energy where the settled vowel does. */
        static float a[1400];
        sc02_config_t c11 = {11025, 0, false, 0};
        double lo_first = 0, lo_settled = 0, t1 = 0, t2 = 0;
        int k, i;
        sc02_init(&chip, &c11);
        sc02_seq_init(&seq, &chip, 3, NULL);
        sc02_seq_say(&seq, "AH1.0 AH1.0");
        sc02_seq_render_f32(&seq, a, 1400);
        for (k = 1; k < 165 / 2; k++) {
            double r1 = 0, i1 = 0, r2 = 0, i2 = 0, w = 2 * 3.14159265358979 * k / 165;
            for (i = 0; i < 165; i++) {
                r1 += a[i] * cos(w * i); i1 -= a[i] * sin(w * i);
                r2 += a[1100 + i] * cos(w * i); i2 -= a[1100 + i] * sin(w * i);
            }
            t1 += r1 * r1 + i1 * i1; t2 += r2 * r2 + i2 * i2;
            if (k * 11025.0 / 165 < 500) { lo_first += r1 * r1 + i1 * i1; lo_settled += r2 * r2 + i2 * i2; }
        }
        CHECK(lo_first / t1 < 0.2 && lo_settled / t2 < 0.2);         /* without set_tract: 0.58 at first */
    }
    {   /* decimals in @pitch and @semi */
        fresh(&chip, &seq, 0);
        CHECK(sc02_seq_say(&seq, "@pitch=41.2") == 0 && fabsf(seq.base_hz - 41.2f) < 0.001f);
        CHECK(sc02_seq_say(&seq, "@pitch=110 @semi=+0.5") == 0);
        CHECK(sc02_seq_say(&seq, "@pitch=41.") == -1 && sc02_seq_say(&seq, "@pitch=4x") == -1 && sc02_seq_say(&seq, "@semi=36.5") == -1);
    }
    {   /* interrupt: the new word starts at once, mid-phoneme; alone, a pause starts at once */
        static float a[4000];
        fresh(&chip, &seq, 0);
        sc02_seq_say(&seq, "AH.0 AH.0 AH.0 AH.0 AH.0 AH.0");
        sc02_seq_render_f32(&seq, a, 1000);                           /* well into the first AH */
        sc02_seq_interrupt(&seq);
        sc02_seq_say(&seq, "E.0 E.0");
        CHECK(sc02_seq_pending(&seq) == 5 + 2);                       /* nothing dropped until the next render */
        sc02_seq_render_f32(&seq, a, 64);
        CHECK((sc02_read_reg(&chip, 0) & 0x3F) == (unsigned)sc02_phoneme_code("E"));
        CHECK(sc02_seq_pending(&seq) == 1);                           /* the old AHs gone, one E left */
        sc02_seq_interrupt(&seq);
        sc02_seq_render_f32(&seq, a, 64);
        CHECK((sc02_read_reg(&chip, 0) & 0x3F) == 0 && sc02_seq_pending(&seq) == 0);   /* a pause, now */
    }
    {   /* apply_now: a new rate reaches the chip at once and the rows still queued */
        static float a[2000];
        fresh(&chip, &seq, 0);
        sc02_seq_say(&seq, "AH.0 AH.0 AH.0");
        sc02_seq_render_f32(&seq, a, 500);
        CHECK(sc02_seq_say(&seq, "@rate=14") == 0);
        CHECK((sc02_read_reg(&chip, 2) >> 4) == 10);                  /* not yet */
        sc02_seq_apply_now(&seq);
        CHECK((sc02_read_reg(&chip, 2) >> 4) == 14);
        CHECK((seq.q[seq.head].r[2] >> 4) == 14);
    }

    /* say_ex: where it stopped, and why */
    fresh(&chip, &seq, 0);
    {
        const char *rest; int pushed;
        CHECK(sc02_seq_say_ex(&seq, "HF EH1 @rate=3 BOGUS L", &rest, &pushed) == SC02_SAY_BAD_TOKEN);
        CHECK(pushed == 2 && !strncmp(rest, "BOGUS", 5) && seq.attrs.rate == 3);
        CHECK(sc02_seq_say_ex(&seq, "L OU", &rest, &pushed) == SC02_SAY_OK && pushed == 2 && *rest == 0);
        fresh(&chip, &seq, 0);
        for (i = 0; i < SC02_SEQ_DEPTH - 3; i++) sc02_seq_push(&seq, 1);       /* leave room for exactly 2 */
        CHECK(sc02_seq_say_ex(&seq, "A E I O U", &rest, &pushed) == SC02_SAY_QUEUE_FULL);
        CHECK(pushed == 2 && !strncmp(rest, "I O U", 5));
    }

    /* queue limits: depth-1 rows fit, one more is refused, space/pending agree */
    fresh(&chip, &seq, 0);
    for (i = 0; i < SC02_SEQ_DEPTH - 1; i++) CHECK(sc02_seq_push(&seq, 1));
    CHECK(!sc02_seq_push(&seq, 1));
    CHECK(sc02_seq_space(&seq) == 0 && sc02_seq_pending(&seq) == SC02_SEQ_DEPTH - 1);

    /* a short utterance: exact sample counts, sound, and then idle with the queue drained */
    fresh(&chip, &seq, 0);
    CHECK(sc02_seq_say(&seq, "@pitch=110 @rate=9 HF EH1 L OU") == 4);
    {
        size_t done = 0; int idle_at = -1;
        while (done < 30000) {
            CHECK(sc02_seq_render_f32(&seq, a + done, 500) == 500);
            done += 500;
            if (idle_at < 0 && sc02_seq_idle(&seq)) idle_at = (int)done;
        }
        CHECK(idle_at > 0);
        /* 4 phonemes x 2 frames x (4096 x 7) cycles at 1 MHz = 229 ms, plus the first request and PA: 0.23-0.5 s */
        CHECK(idle_at > 0.20 * 22050 && idle_at < 0.55 * 22050);
        CHECK(sc02_seq_pending(&seq) == 0);
        CHECK(rms(a + 500, 4000) > 0.01);                    /* it speaks */
        CHECK(rms(a + 25000, 5000) < 0.005);                 /* and then rests quietly on PA */
    }

    /* the sequencer equals a hand-written host loop, sample for sample (it is the same loop) */
    fresh(&chip, &seq, 0);
    CHECK(sc02_seq_say(&seq, "@pitch=120 @rate=10 @dur=1 S EH1 V EH1 N PA") == 6);
    {
        sc02_row_t rows[6];
        size_t n = 0, k;
        sc02_seq_t probe;
        fresh(&chip2, &seq2, 0);
        sc02_seq_init(&probe, &chip2, 3, NULL);
        CHECK(sc02_seq_say(&probe, "@pitch=120 @rate=10 @dur=1 S EH1 V EH1 N PA") == 6);
        for (k = 0; k < 6; k++) rows[k] = probe.q[(probe.head + k) & (SC02_SEQ_DEPTH - 1)];
        /* hand loop on chip2, as drivers.play_rows does */
        sc02_write(&chip2, 4, rows[0].r[4]); sc02_write(&chip2, 2, rows[0].r[2]); sc02_write(&chip2, 1, rows[0].r[1]);
        sc02_write(&chip2, 3, 0x80u | rows[0].r[3]); sc02_write(&chip2, 0, 3u << 6); sc02_write(&chip2, 3, rows[0].r[3]);
        for (k = 0; k < 6; k++) {
            n += sc02_render_until_request_f32(&chip2, b + n, 20000 - n);
            sc02_write(&chip2, 1, rows[k].r[1]); sc02_write(&chip2, 2, rows[k].r[2]);
            sc02_write(&chip2, 3, rows[k].r[3]); sc02_write(&chip2, 4, rows[k].r[4]); sc02_write(&chip2, 0, rows[k].r[0]);
        }
        n += sc02_render_until_request_f32(&chip2, b + n, 20000 - n);
        sc02_write(&chip2, 0, 3u << 6);                       /* PA to finish */
        CHECK(sc02_seq_render_f32(&seq, a, 12000) == 12000);
        {
            size_t cmp = n < 12000 ? n : 12000;
            CHECK(memcmp(a, b, cmp * sizeof(float)) == 0);
        }
    }

    /* pushing while it is speaking and again after it has finished works (the A/R wake-up path) */
    fresh(&chip, &seq, 0);
    CHECK(sc02_seq_say(&seq, "@rate=11 AH PA") == 2);
    for (i = 0; i < 40; i++) sc02_seq_render_f32(&seq, a, 500);
    CHECK(sc02_seq_idle(&seq));
    CHECK(sc02_seq_say(&seq, "O PA") == 2);
    CHECK(!sc02_seq_idle(&seq));
    {
        double peak = 0; size_t k;
        for (i = 0; i < 20; i++) { sc02_seq_render_f32(&seq, a, 500); for (k = 0; k < 500; k++) if (fabs(a[k]) > peak) peak = fabs(a[k]); }
        CHECK(peak > 0.05);                                  /* it spoke again */
    }
    for (i = 0; i < 40; i++) sc02_seq_render_f32(&seq, a, 500);
    CHECK(sc02_seq_idle(&seq));

    /* i16 path: same shape, within range, gain applied */
    fresh(&chip, &seq, 0);
    CHECK(sc02_seq_say(&seq, "E") == 1);
    {
        static int16_t pcm[4000];
        long peak = 0; size_t k;
        CHECK(sc02_seq_render_i16(&seq, pcm, 4000) == 4000);
        for (k = 0; k < 4000; k++) { long v = pcm[k] < 0 ? -pcm[k] : pcm[k]; if (v > peak) peak = v; }
        CHECK(peak > 1000 && peak < 32767);
    }

    /* strict_ar: A/R rises at the phoneme's end, not ahead of a stop's release.  T (a stop, DR 0 = 4 frames at rate 9:
       4 x 4096 x 7 cycles = 114.7 ms = 2529 samples).  The default model asks early, about 2.25 frames in (1422). */
    {
        size_t first[2];
        int strict;
        for (strict = 0; strict < 2; strict++) {
            static sc02_t c; static sc02_seq_t sq; static float tmp[8000];
            sc02_attrs_t at = { 9, 5, 15, 0xE4, 0x60, 0 };
            sc02_config_t cfg;
            memset(&cfg, 0, sizeof cfg); cfg.out_rate_hz = 22050; cfg.strict_ar = strict != 0;
            sc02_init(&c, &cfg); (void)sq;
            sc02_power_on(&c, 3, &at);
            sc02_render_until_request_f32(&c, tmp, 8000);        /* the power-up request */
            CHECK(sc02_request(&c));
            sc02_write(&c, 0, (0u << 6) | 40u);                  /* T, DR 0 */
            CHECK(!sc02_request(&c));
            first[strict] = sc02_render_until_request_f32(&c, tmp, 8000);
        }
        CHECK(first[1] > 2480 && first[1] < 2580);
        CHECK(first[0] > 1350 && first[0] < 1500);
    }

    /* two chips don't share state (the coefficient tables are shared and read-only) */
    {
        static sc02_t x, y; static sc02_seq_t sx, sy; static float ax[6000], ay[6000];
        fresh(&x, &sx, 0); fresh(&y, &sy, 0);
        sc02_seq_say(&sx, "@pitch=90 AH"); sc02_seq_say(&sy, "@pitch=90 AH");
        sc02_seq_render_f32(&sx, ax, 3000);
        sc02_seq_say(&sy, "O PA PA");                         /* y gets different work before rendering */
        sc02_seq_render_f32(&sy, ay, 3000);
        CHECK(memcmp(ax, ay, 600 * sizeof(float)) == 0);      /* the start (AH) is identical in both */
    }

    printf(failures ? "\n%d check(s) FAILED\n" : "all sequencer/API checks passed\n", failures);
    return failures ? 1 : 0;
}
