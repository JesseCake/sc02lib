/* wav_demo -- say a phoneme string through the library and write a WAV.

     wav_demo out.wav "@pitch=110 @rate=9 HF EH1 L OU" [out_rate_hz] [strict 0|1]

   Doubles as a smoke test of sc02_seq and a speed check on the host. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "sc02.h"
#include "sc02_seq.h"

static void put32(FILE *f, uint32_t v) { fputc(v & 255, f); fputc(v >> 8 & 255, f); fputc(v >> 16 & 255, f); fputc(v >> 24, f); }
static void put16(FILE *f, uint16_t v) { fputc(v & 255, f); fputc(v >> 8, f); }

int main(int argc, char **argv)
{
    static sc02_t chip;
    static sc02_seq_t seq;
    sc02_config_t cfg;
    int16_t *pcm;
    size_t cap, n = 0;
    const char *text;
    struct timespec t0, t1;

    if (argc < 3) {
        fprintf(stderr, "usage: %s out.wav \"phonemes\" [out_rate] [strict]\n", argv[0]);
        return 2;
    }
    text = argv[2];
    memset(&cfg, 0, sizeof cfg);
    cfg.out_rate_hz = argc > 3 ? (uint32_t)atoi(argv[3]) : 22050;
    cfg.strict_ar = argc > 4 && atoi(argv[4]) != 0;
    sc02_init(&chip, &cfg);
    sc02_seq_init(&seq, &chip, 3, NULL);

    cap = (size_t)cfg.out_rate_hz * 60;
    pcm = malloc(cap * sizeof *pcm);
    if (!pcm)
        return 1;

    clock_gettime(CLOCK_MONOTONIC, &t0);
    /* Feed the text as a serial link would: whatever fits, render some audio, then carry on from where it stopped. */
    {
        const char *p = text;
        while (*p) {
            sc02_say_result_t r = sc02_seq_say_ex(&seq, p, &p, NULL);
            if (r == SC02_SAY_BAD_TOKEN) {
                fprintf(stderr, "can't read the text at: %.20s\n", p);
                return 1;
            }
            if (r == SC02_SAY_QUEUE_FULL)
                n += sc02_seq_render_i16(&seq, pcm + n, 2048);   /* let the chip use some of the queue */
        }
    }
    while (!sc02_seq_idle(&seq) && n + 512 < cap)
        n += sc02_seq_render_i16(&seq, pcm + n, 512);
    n += sc02_seq_render_i16(&seq, pcm + n, cfg.out_rate_hz / 4);     /* let it ring out */
    clock_gettime(CLOCK_MONOTONIC, &t1);

    {
        FILE *f = fopen(argv[1], "wb");
        double secs = (double)n / cfg.out_rate_hz;
        double wall = (double)(t1.tv_sec - t0.tv_sec) + (double)(t1.tv_nsec - t0.tv_nsec) * 1e-9;
        if (!f) { perror(argv[1]); return 1; }
        fwrite("RIFF", 1, 4, f); put32(f, (uint32_t)(36 + n * 2)); fwrite("WAVEfmt ", 1, 8, f);
        put32(f, 16); put16(f, 1); put16(f, 1); put32(f, cfg.out_rate_hz); put32(f, cfg.out_rate_hz * 2);
        put16(f, 2); put16(f, 16); fwrite("data", 1, 4, f); put32(f, (uint32_t)(n * 2));
        fwrite(pcm, 2, n, f);
        fclose(f);
        {
            long peak = 0; size_t i;
            for (i = 0; i < n; i++) { long a = pcm[i] < 0 ? -pcm[i] : pcm[i]; if (a > peak) peak = a; }
            printf("%s: %.2f s, %zu samples at %u Hz, peak %ld/32767, rendered in %.1f ms (%.0fx realtime)\n", argv[1], secs, n,
                   cfg.out_rate_hz, peak, wall * 1000.0, secs / wall);
        }
    }
    free(pcm);
    return 0;
}
