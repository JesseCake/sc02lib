/* pico2_serial_say -- type a line in the serial monitor and the Pico 2 says it.

   A line is English text ("Hello there.") or, starting with '!', the sequencer's phoneme format
   ("!@pitch=110 HF EH1 L OU").  Audio is 22,050 Hz PWM on GPIO 1 through the Arduino-Pico core's PWMAudio.
   Everything runs in loop(): it feeds the sequencer when there is room in its queue and renders small blocks of audio;
   PWMAudio's write() blocks while its buffers are full, which is what paces the loop.

   NOT YET TESTED ON A REAL PICO: this compiles for the RP2350 but has not been run on a board. */
#include <Arduino.h>
#include <PWMAudio.h>

#include "sc02.h"
#include "sc02_seq.h"
#include "sc02_text.h"

static const int RATE = 22050;
static const int AUDIO_PIN = 1;
static const int BLOCK = 32;                   /* samples per render: small, so serial input is read often */

static PWMAudio pwm(AUDIO_PIN);
static sc02_t chip;
static sc02_seq_t seq;

static char line[256];                         /* what is being typed */
static size_t line_len;
static char speak[256];                        /* the line being spoken */
static const char *text_p;                     /* next English text to convert, or NULL */
static char tok[SC02_TEXT_BUF];                /* one converted word */
static const char *tok_p;                      /* the part of tok (or of a '!' line) not yet queued, or NULL */
static sc02_text_state_t text_st;              /* intonation's place in the sentence; zeroed for each new line */

/* Move as much as fits into the sequencer's queue; returns at once when the queue is full. */
static void feed()
{
    for (;;) {
        if (tok_p && *tok_p) {
            sc02_say_result_t r = sc02_seq_say_ex(&seq, tok_p, &tok_p, NULL);
            if (r == SC02_SAY_QUEUE_FULL) return;
            if (r == SC02_SAY_BAD_TOKEN) { Serial.printf("bad token: %s\n", tok_p); tok_p = NULL; }
            continue;
        }
        tok_p = NULL;
        if (!text_p) return;
        if (sc02_text_next_ex(&text_p, tok, sizeof tok, NULL, &text_st) <= 0) { text_p = NULL; return; }
        tok_p = tok;
    }
}

static void start_speaking(const char *s)
{
    strncpy(speak, s, sizeof speak - 1);
    speak[sizeof speak - 1] = 0;
    if (speak[0] == '!') { text_p = NULL; tok_p = speak + 1; }      /* raw phonemes */
    else                 { text_p = speak; tok_p = NULL; memset(&text_st, 0, sizeof text_st); }
}

static void read_serial()
{
    while (Serial.available()) {
        int c = Serial.read();
        if (c == '\r' || c == '\n') {
            if (!line_len) continue;
            line[line_len] = 0;
            line_len = 0;
            if (text_p || tok_p) Serial.println("busy: still speaking the last line");
            else { Serial.printf("> %s\n", line); start_speaking(line); }
        } else if (line_len < sizeof line - 1) {
            line[line_len++] = (char)c;
        }
    }
}

void setup()
{
    Serial.begin(115200);

    sc02_config_t cfg = {};
    cfg.out_rate_hz = RATE;
    sc02_init(&chip, &cfg);
    sc02_seq_init(&seq, &chip, 3, NULL);       /* mode 3, default voice */
    sc02_seq_say(&seq, "@pitch=100 @rate=10");

    pwm.begin(RATE);
    start_speaking("Hello. Type something and I will say it.");
}

void loop()
{
    int16_t buf[BLOCK];
    read_serial();
    feed();
    sc02_seq_render_i16(&seq, buf, BLOCK);
    for (int i = 0; i < BLOCK; i++) pwm.write(buf[i]);              /* blocks while PWMAudio's buffers are full */
}
