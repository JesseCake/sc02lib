/* say_demo -- English text to a WAV file through the whole chain: sc02_text -> sc02_seq -> the chip.

     say_demo out.wav "Hello, this is a cloned Votrax." [pitch_hz] [rate] [out_rate_hz] [strict 0|1] [dur 0..3] [intonation]

   Defaults: pitch 100 Hz, rate 10, dur 2, intonation 4 (semitones; 0 speaks on one pitch).  rate sets the speed (0..15, higher is faster).  The text layer gives every phoneme
   its own duration, so dur (0 longest .. 3) only sets the length of the pauses between words.  It feeds the text one token at a time, as a UART handler would, and renders audio
   whenever the sequencer's queue is full. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "sc02.h"
#include "sc02_seq.h"
#include "sc02_text.h"

static void put32(FILE *f, uint32_t v) { fputc(v & 255, f); fputc(v >> 8 & 255, f); fputc(v >> 16 & 255, f); fputc(v >> 24, f); }
static void put16(FILE *f, uint16_t v) { fputc(v & 255, f); fputc(v >> 8, f); }

static const char *votrax_hook(const char *w, void *ctx)      /* an example of tuning one word by hand */
{
    (void)ctx;
    return strcmp(w, "votrax") == 0 ? "V OU T R AE1 K S" : NULL;
}

int main(int argc, char **argv)
{
    static sc02_t chip;
    static sc02_seq_t seq;
    sc02_config_t cfg;
    sc02_text_cfg_t tc;
    sc02_text_state_t st = {0};
    char setting[96], tok[SC02_TEXT_BUF];
    const char *text, *p;
    int16_t *pcm;
    size_t cap, n = 0;
    int len;

    if (argc < 3) { fprintf(stderr, "usage: %s out.wav \"text\" [pitch_hz] [rate] [out_rate] [strict] [dur]\n", argv[0]); return 2; }
    text = argv[2];
    memset(&cfg, 0, sizeof cfg);
    cfg.out_rate_hz = argc > 5 ? (uint32_t)atoi(argv[5]) : 22050;
    cfg.strict_ar = argc > 6 && atoi(argv[6]) != 0;
    sc02_init(&chip, &cfg);
    sc02_seq_init(&seq, &chip, 3, NULL);
    sc02_text_cfg_init(&tc);
    tc.user_lookup = votrax_hook;
    if (argc > 8) tc.intonation = (signed char)atoi(argv[8]);

    snprintf(setting, sizeof setting, "@pitch=%d @rate=%d @dur=%d", argc > 3 ? atoi(argv[3]) : 100, argc > 4 ? atoi(argv[4]) : 10,
             argc > 7 ? atoi(argv[7]) : 2);
    if (sc02_seq_say(&seq, setting) != 0) { fprintf(stderr, "bad pitch, rate or dur\n"); return 2; }

    cap = (size_t)cfg.out_rate_hz * 120;
    pcm = malloc(cap * sizeof *pcm);
    if (!pcm) return 1;

    p = text;
    while ((len = sc02_text_next_ex(&p, tok, sizeof tok, &tc, &st)) > 0) {
        const char *q = tok;
        while (*q) {
            sc02_say_result_t r = sc02_seq_say_ex(&seq, q, &q, NULL);
            if (r == SC02_SAY_BAD_TOKEN) { fprintf(stderr, "internal: the sequencer cannot read '%.20s'\n", q); return 1; }
            if (r == SC02_SAY_QUEUE_FULL && n + 2048 < cap) n += sc02_seq_render_i16(&seq, pcm + n, 2048);
        }
    }
    while (!sc02_seq_idle(&seq) && n + 512 < cap) n += sc02_seq_render_i16(&seq, pcm + n, 512);
    n += sc02_seq_render_i16(&seq, pcm + n, cfg.out_rate_hz / 4);

    {
        FILE *f = fopen(argv[1], "wb");
        if (!f) { perror(argv[1]); return 1; }
        fwrite("RIFF", 1, 4, f); put32(f, (uint32_t)(36 + n * 2)); fwrite("WAVEfmt ", 1, 8, f);
        put32(f, 16); put16(f, 1); put16(f, 1); put32(f, cfg.out_rate_hz); put32(f, cfg.out_rate_hz * 2);
        put16(f, 2); put16(f, 16); fwrite("data", 1, 4, f); put32(f, (uint32_t)(n * 2));
        fwrite(pcm, 2, n, f);
        fclose(f);
        printf("%s: %.2f s at %u Hz\n", argv[1], (double)n / cfg.out_rate_hz, cfg.out_rate_hz);
    }
    free(pcm);
    return 0;
}
