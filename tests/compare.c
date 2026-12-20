/* Lockstep test: sc02 (float) against the reference chip (double).

   For each seeded random host session:
     1. drive the reference as a host would (write, run until A/R, write ...), logging every register write with the
        reference's filter-clock tick;
     2. replay those writes on the float chip on the same ticks;
     3. compare the audio sample for sample, and the tick at which A/R first rises against where the reference's
        host saw it.
   The float chip's own timer, early request and held writes run for themselves; only the host's writes are
   forced, so a logic bug shows as a wrong A/R tick or a low SNR, and float rounding as a one-tick wobble.

   Usage: compare <ref csrc dir unused> [out_rate] [strict 0|1] [sessions] [rows]  (defaults 22050 0 12 250) */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#include "sc02.h"
#include "ssi263.h"

unsigned long long ref_tick(const ssi263 *c);
size_t sc02t_run_to_tick(sc02_t *cc, uint32_t T, float *out, uint32_t *first_req);
int sc02t_state(const sc02_t *cc, double *o);
void sc02t_set_phase(sc02_t *cc, double phase, double pending_pulse, double trans);
#define NOTSET 0xFFFFFFFFu

typedef struct { uint32_t tick; unsigned char reg, val; int row_start; double st[40]; } ev_t;

static uint32_t rs;
static uint32_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs; }
static int chance(int percent) { return (int)(rnd() % 100) < percent; }


/* ---- log-spectral distance: how different the two sound, ignoring tiny timing offsets ---- */
#define FN 512
static void fft(double *re, double *im)
{
    int n = FN, i, j = 0, k;
    for (i = 1; i < n; i++) {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) { double t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; }
    }
    for (k = 2; k <= n; k <<= 1) {
        double ang = -2.0 * M_PI / k;
        for (i = 0; i < n; i += k) {
            for (j = 0; j < k / 2; j++) {
                double wr = cos(ang * j), wi = sin(ang * j);
                double xr = re[i + j + k / 2] * wr - im[i + j + k / 2] * wi;
                double xi = re[i + j + k / 2] * wi + im[i + j + k / 2] * wr;
                re[i + j + k / 2] = re[i + j] - xr; im[i + j + k / 2] = im[i + j] - xi;
                re[i + j] += xr; im[i + j] += xi;
            }
        }
    }
}
static double *lsd_all;
static size_t nlsd;
static int cmp_d(const void *a, const void *b) { double x = *(const double *)a, y = *(const double *)b; return (x > y) - (x < y); }

/* per 512-sample frame (hop 256, Hann) whose reference is not near-silent: the rms dB difference over bins within
   60 dB of that frame's peak and below 0.45 fs */
static void lsd_frames(const double *a, const float *b, size_t m)
{
    size_t f0;
    double ar[FN], ai[FN], br[FN], bi[FN], win[FN];
    int i;
    for (i = 0; i < FN; i++) win[i] = 0.5 - 0.5 * cos(2.0 * M_PI * i / FN);
    for (f0 = 0; f0 + FN <= m; f0 += FN / 2) {
        double rms = 0, peak = 0, acc = 0; int nb = 0;
        for (i = 0; i < FN; i++) { rms += a[f0 + i] * a[f0 + i]; }
        if (sqrt(rms / FN) < 0.003) continue;
        for (i = 0; i < FN; i++) { ar[i] = a[f0 + i] * win[i]; br[i] = b[f0 + i] * win[i]; ai[i] = bi[i] = 0; }
        fft(ar, ai); fft(br, bi);
        for (i = 1; i < (int)(0.45 * FN); i++) { double mg = hypot(ar[i], ai[i]); if (mg > peak) peak = mg; }
        for (i = 1; i < (int)(0.45 * FN); i++) {
            double ma = hypot(ar[i], ai[i]), mb = hypot(br[i], bi[i]);
            if (ma > peak * 1e-3) { double d = 20.0 * log10((ma + 1e-12) / (mb + 1e-12)); acc += d * d; nb++; }
        }
        if (nb) lsd_all[nlsd++] = sqrt(acc / nb);
    }
}

static ev_t *ev;
static int nev;
static double *refbuf;
static size_t nref;

static void host_write(ssi263 *r, unsigned reg, unsigned val, int row_start)
{
    ev[nev].tick = (uint32_t)ref_tick(r);
    ev[nev].reg = (unsigned char)reg;
    ev[nev].val = (unsigned char)val;
    ev[nev].row_start = row_start;
    ssi263_state(r, ev[nev].st, 40);
    nev++;
    ssi263_write(r, (int)reg, (int)val);
}

static void run_ref(ssi263 *r, long n, int until_request)
{
    static double tmp[300000];
    long got = until_request ? ssi263_run_until_request(r, n, tmp) : ssi263_run(r, n, tmp);
    memcpy(refbuf + nref, tmp, (size_t)got * sizeof(double));
    nref += (size_t)got;
}

int main(int argc, char **argv)
{
    double out_rate = argc > 2 ? atof(argv[2]) : 22050.0;
    int strict = argc > 3 ? atoi(argv[3]) : 0;
    int sessions = argc > 4 ? atoi(argv[4]) : 12;
    int rows = argc > 5 ? atoi(argv[5]) : 250;
    int s, worst_session = -1;
    double worst_snr = 1e9, tot_sig = 0, tot_err = 0;
    long hist[5] = {0}, total_rows = 0, count_mismatch = 0;   /* diffs: <-1, -1, 0, +1, >+1 or never */

    lsd_all = malloc(sizeof(double) * 400000);
    ev = malloc(sizeof(ev_t) * 60000);
    refbuf = malloc(sizeof(double) * 40000000);
    if (!ev || !refbuf) return 2;
    (void)argv[1];

    for (s = 1; s <= sessions; s++) {
        ssi263_params p;
        ssi263 *r;
        sc02_t flt;
        sc02_config_t cfg;
        int mode = (s % 6 == 0) ? 1 : (s % 6 == 1) ? 2 : 3;
        int rate15 = (s % 12 == 0);
        int ff = 0xD8 + (int)(rnd() % 0x1C), i;
        int row_ticks[4000], nrows_logged = 0, first_ev_of_row[4000];
        unsigned r1 = 0x60, r2 = 0x80, r3 = 0x5F;
        size_t nflt = 0;
        float *fltbuf;
        uint32_t first_req = NOTSET, final_tick;
        double sig = 0, err = 0, snr;
        size_t m;

        rs = 2463534242u + (uint32_t)s * 7919u;
        nev = 0;
        nref = 0;
        ssi263_default_params(&p);
        if (strict) { p.release_lookahead = 0.0; p.hold_release = 0.0; }
        r = ssi263_new(&p, ssi263_default_rom(), out_rate);

        /* power-up as drivers.init does: attributes with CTL set, the mode in R0, then CTL clear */
        if (rate15) r2 = 0xF0;
        run_ref(r, 441, 0);
        host_write(r, 4, (unsigned)ff, 0);
        host_write(r, 2, r2, 0);
        host_write(r, 1, r1, 0);
        host_write(r, 3, 0x80 | r3, 0);
        host_write(r, 0, (unsigned)mode << 6, 0);
        host_write(r, 3, r3, 0);

        for (i = 0; i < rows; i++) {
            unsigned ph, dr = rnd() % 4;
            int k, stuck;
            long before = (long)nref;
            run_ref(r, 60000, 1);
            stuck = !ssi263_request(r);
            if (stuck) break;
            row_ticks[nrows_logged] = (int)ref_tick(r);
            first_ev_of_row[nrows_logged] = nev;
            nrows_logged++;
            (void)before;
            if (chance(1)) {                                 /* a power-down and a clean power-up */
                host_write(r, 3, 0x80 | r3, 1);
                run_ref(r, 600, 0);
                host_write(r, 0, (unsigned)mode << 6, 0);
                host_write(r, 3, r3, 0);
                row_ticks[nrows_logged - 1] = -1;            /* this row's A/R is not compared */
            }
            if (chance(40)) { r1 = rnd() & 0xFF; host_write(r, 1, r1, nev == first_ev_of_row[nrows_logged - 1]); }
            if (chance(40) && !rate15) { r2 = (rnd() & 0xF0) | (rnd() & 0x0F); if ((r2 >> 4) < 3) r2 |= 0x30;
                                         host_write(r, 2, r2, 0); }
            if (chance(40)) { r3 = ((rnd() % 8) << 4) | (6 + rnd() % 10); host_write(r, 3, r3, 0); }
            if (chance(4)) { ff = 0xD8 + (int)(rnd() % 0x1C); host_write(r, 4, (unsigned)ff, 0); }
            /* phonemes: mostly uniform; sometimes K or KV then HVC (the hard G), a stop then a vowel */
            ph = rnd() % 64;
            if (chance(8)) { host_write(r, 0, (dr << 6) | (chance(50) ? 41u : 38u), 0); run_ref(r, 60000, 1);
                             row_ticks[nrows_logged] = (int)ref_tick(r); first_ev_of_row[nrows_logged] = nev;
                             nrows_logged++; ph = 43; }
            else if (chance(10)) ph = 36 + (rnd() % 5) * 1;  /* B D KV P T ... into whatever follows */
            for (k = 0; k < 1; k++) host_write(r, 0, (dr << 6) | ph, 0);
        }
        run_ref(r, (long)(out_rate * 0.4), 0);
        final_tick = (uint32_t)ref_tick(r);

        /* ---- replay on the float chip ---- */
        memset(&cfg, 0, sizeof cfg);
        cfg.out_rate_hz = (uint32_t)out_rate;
        cfg.strict_ar = strict != 0;
        sc02_init(&flt, &cfg);
        fltbuf = malloc(sizeof(float) * (nref + 4096));
        {
            int row = 0, state_reported = 0;
            for (i = 0; i < nev; i++) {
                if (row < nrows_logged && i == first_ev_of_row[row]) {
                    nflt += sc02t_run_to_tick(&flt, ev[i].tick, fltbuf + nflt, &first_req);
                    if (row_ticks[row] >= 0) {
                        long d = first_req == NOTSET ? 99 : (long)first_req - (long)ev[i].tick;
                        hist[d < -1 ? 0 : d == -1 ? 1 : d == 0 ? 2 : d == 1 ? 3 : 4]++;
                        total_rows++;
                    }
                    first_req = NOTSET;
                    row++;
                } else {
                    nflt += sc02t_run_to_tick(&flt, ev[i].tick, fltbuf + nflt, &first_req);
                }
                if (!getenv("SC02_NOSYNC")) sc02t_set_phase(&flt, ev[i].st[8], ev[i].st[9], ev[i].st[2]);
                if (getenv("SC02_STATE") && atoi(getenv("SC02_STATE")) == s && !state_reported) {
                    static const char *nm[] = {"elapsed","duration","trans","trans_target","amp_cur","clo","g2","g5","phase",
                        "pending_pulse","noise_phase","lfsr","timer_done","mode","time","cur.F1","cur.F2","cur.F3","cur.NAS",
                        "cur.VA","cur.FA","latch.F1","latch.F2","latch.F3","latch.NAS","latch.VA","latch.FA","released",
                        "early_req","apply_due","npending","onto_silence","hold_ok","hold_open","last_real"};
                    double fs[40]; int nf = sc02t_state(&flt, fs), q;
                    for (q = 0; q < nf; q++) {
                        double a = ev[i].st[q] * (q < 2 ? 1e6 : 1.0), b = fs[q];   /* seconds -> XCK cycles */
                        if (isnan(b)) continue;
                        if (fabs(a - b) > 1e-4 * (fabs(a) + 1e-3)) {
                            printf("  [state] first difference before event %d (tick %u, R%d=%02X): %s ref %.9g flt %.9g\n",
                                   i, ev[i].tick, ev[i].reg, ev[i].val, nm[q], a, b);
                            state_reported = 1; break;
                        }
                    }
                }
                sc02_write(&flt, ev[i].reg, ev[i].val);
                if (ev[i].reg == 0) first_req = NOTSET;
            }
            nflt += sc02t_run_to_tick(&flt, final_tick, fltbuf + nflt, &first_req);
        }

        m = nref < nflt ? nref : nflt;
        if (nref != nflt) count_mismatch++;
        for (i = 0; (size_t)i < m; i++) {
            double d = (double)fltbuf[i] - refbuf[i];
            sig += refbuf[i] * refbuf[i];
            err += d * d;
        }
        snr = err > 0 ? 10.0 * log10(sig / err) : 200.0;
        if (getenv("SC02_DBG") && atoi(getenv("SC02_DBG")) == s) {
            /* windowed SNR over the start, and the first sample that is clearly off */
            size_t w = (size_t)(out_rate * 0.1), k, first = (size_t)-1;
            double peak = 0;
            for (k = 0; k < m; k++) if (fabs(refbuf[k]) > peak) peak = fabs(refbuf[k]);
            for (k = 0; k < m; k++) if (fabs((double)fltbuf[k] - refbuf[k]) > 0.02 * peak) { first = k; break; }
            printf("  [dbg] peak %.4f, first clear mismatch at sample %zd (t = %.4f s)\n", peak, (ssize_t)first,
                   first == (size_t)-1 ? -1.0 : first / out_rate);
            for (k = 0; k + w <= m && k < 30 * w; k += w) {
                double a = 0, b = 0; size_t q;
                for (q = k; q < k + w; q++) { double d = (double)fltbuf[q] - refbuf[q]; a += refbuf[q]*refbuf[q]; b += d*d; }
                printf("  [dbg] t=%5.2fs  rms ref %.5f  SNR %6.1f dB\n", k / out_rate, sqrt(a / w), b > 0 ? 10*log10(a/b) : 200.0);
            }
            if (first != (size_t)-1) {
                /* best lag (flt delayed by L samples) over the half second after the first mismatch */
                int L, bestL = 0; double bestc = -2; size_t q, a0 = first, a1 = first + (size_t)(out_rate * 0.5);
                if (a1 + 16 > m) a1 = m > 16 ? m - 16 : 0;
                for (L = -8; L <= 8; L++) {
                    double sxy = 0, sxx = 0, syy = 0;
                    for (q = a0 + 8; q < a1; q++) { double x = refbuf[q], y = fltbuf[q + L]; sxy += x*y; sxx += x*x; syy += y*y; }
                    if (sxx > 0 && syy > 0 && sxy / sqrt(sxx*syy) > bestc) { bestc = sxy / sqrt(sxx*syy); bestL = L; }
                }
                printf("  [dbg] after the mismatch: best lag %d samples, normalised correlation %.4f\n", bestL, bestc);
            }
            if (first != (size_t)-1) {
                int e; printf("  [dbg] events (tick reg val) near the first mismatch (tick-of-mismatch unknown; first 14 events):\n");
                for (e = 0; e < nev && e < 14; e++) printf("   ev%d tick %u R%d=%02X\n", e, ev[e].tick, ev[e].reg, ev[e].val);
            }
        }
        lsd_frames(refbuf, fltbuf, m);
        tot_sig += sig;
        tot_err += err;
        printf("session %2d mode %d ff %02X rows %3d  samples ref %zu flt %zu  SNR %6.1f dB\n", s, mode, ff, nrows_logged,
               nref, nflt, snr);
        if (snr < worst_snr) { worst_snr = snr; worst_session = s; }
        free(fltbuf);
        ssi263_free(r);
    }
    printf("\nconfig: out_rate %.0f strict_ar %d\n", out_rate, strict);
    printf("overall SNR %.1f dB, worst session %d at %.1f dB, sessions with differing sample counts: %ld\n",
           10.0 * log10(tot_sig / (tot_err > 0 ? tot_err : 1e-300)), worst_session, worst_snr, count_mismatch);
    if (nlsd) {
        double sum = 0; size_t k;
        for (k = 0; k < nlsd; k++) sum += lsd_all[k];
        qsort(lsd_all, nlsd, sizeof(double), cmp_d);
        printf("log-spectral distance over %zu frames: mean %.2f dB, median %.2f, 95th pct %.2f, 99th pct %.2f, max %.2f\n",
               nlsd, sum / nlsd, lsd_all[nlsd / 2], lsd_all[nlsd * 95 / 100], lsd_all[nlsd * 99 / 100], lsd_all[nlsd - 1]);
    }
    printf("A/R tick, float minus reference, over %ld rows:  <-1: %ld   -1: %ld   0: %ld   +1: %ld   >+1/never: %ld\n",
           total_rows, hist[0], hist[1], hist[2], hist[3], hist[4]);
    return 0;
}
