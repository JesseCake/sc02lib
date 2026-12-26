# sc02 — a Votrax SC-02 / SSI-263 voice as a small C library

The SC-02 is the Votrax name for Silicon Systems' **SSI-263** speech chip. This library is a **reimplementation of what the chip
does**, not an emulation of any machine around it: write its five registers, watch the A/R line, pull audio. It runs
on any host with a C99 compiler, and is written for the Raspberry Pi Pico 2 (RP2350: Cortex-M33 with a single-precision FPU).

> **Not yet tested on a real Pico.** Everything here has been built and tested on a desktop PC, and the Pico 2 example
> compiles for the RP2350, but none of it has been run on an actual board yet: speed, audio output and timing on the
> Pico are unverified. See *What was and wasn't tested*.

It is a float, no-malloc port of the chip model in [tgeczy/ssi263-speech](https://github.com/tgeczy/ssi263-speech)
(MIT, Tamas Geczy). That project's engine, ROM reading and measurements are the substance; see `NOTICE`.

Four layers, use whichever you need:

| Layer | Header | What you do |
|---|---|---|
| the chip | `sc02.h` | `sc02_write()` registers, `sc02_request()` is A/R, `sc02_render_*()` gives audio |
| a sequencer | `sc02_seq.h` | queue phonemes (or text); it answers A/R for you |
| English text | `sc02_text.h` | turns ordinary text into phonemes for the sequencer (rules + a small dictionary) |
| your own front end | — | a serial protocol, a bus bridge… in front of any of these |

## Quick start

```c
#include "sc02_seq.h"

static sc02_t chip;            /* 3 KB, caller-owned: no heap */
static sc02_seq_t seq;

sc02_config_t cfg = { .out_rate_hz = 22050 };
sc02_init(&chip, &cfg);
sc02_seq_init(&seq, &chip, 3, NULL);              /* mode 3, default voice */

sc02_seq_say(&seq, "@pitch=110 @rate=9 HF EH1 L OU PA");      /* from anywhere */

int16_t buf[256];
sc02_seq_render_i16(&seq, buf, 256);               /* from your audio-fill loop; call it continuously */
```

`sc02_seq_render_*` always returns exactly the samples you ask for: silence before the first phoneme, the speech, then a
rest on PA when the queue runs dry. `sc02_seq_idle()` tells you the utterance is over.

For live control (a keyboard, a MIDI note, a knob): `sc02_seq_interrupt()` cuts off what is playing, so the next phoneme
you push starts at the next render instead of when the current one ends (with nothing pushed, a pause starts at once).
`sc02_seq_apply_now()` applies settings you have just given, such as `sc02_seq_say(&seq, "@rate=13")`, to the sound
playing now and to the rows still queued, not only to phonemes pushed later. It is for knobs that should be felt mid-word.
Call it from the thread that renders.

When the sequencer powers the chip up, it first puts the vocal tract straight into the first phoneme's shape
(`sc02_set_tract()`). The model powers up with every formant at zero, and a first vowel used to glide up from there for
about 65 ms through a low F3, which is R's colouring: "I" at the start of a line sounded like "rye". Driving the chip
yourself, call `sc02_set_tract(chip, phoneme)` after powering it on to get the same start.

**On the Pico:** call `sc02_seq_render_i16` from whatever refills your audio buffer (a DMA-fed PWM or I²S double
buffer, or a loop on the second core), and convert the int16 samples to your output format (PWM duty = `(s >> 6) + 512`,
say). Feed text from the main loop, a UART handler or another core; the queue is safe for **one producer and one
consumer** without a lock. **I haven't run it on hardware** (see *What was and wasn't tested*).

### In a PlatformIO project

Add the library to `platformio.ini`; it builds on any platform with a C99 compiler:

```ini
lib_deps = https://github.com/JesseCake/sc02lib.git
```

`examples/pico2_serial_say` is a complete Pico 2 project (Arduino-Pico core): it speaks at boot, then says each line you
type in the serial monitor, as 22,050 Hz PWM audio on GPIO 1. Wire an amplifier, or for a quick test a small speaker
through a 100 Ω resistor, between GPIO 1 and GND. Build and flash it with `cd examples/pico2_serial_say && pio run -t upload`.
It compiles (22 KB RAM, 129 KB flash) but **has not been run on a real Pico yet**.

### With the Pico SDK (CMake)

`add_subdirectory(sc02lib)` and `target_link_libraries(your_app sc02)` (`CMakeLists.txt`).

### Bridging input from something else

Text is the easy pipe: send lines like `@pitch=105 HF EH1 L OU\n` over UART/USB/SPI and hand each to the sequencer. When the
queue fills, `sc02_seq_say_ex` tells you exactly where to resume:

```c
const char *p = line;
while (*p) {
    sc02_say_result_t r = sc02_seq_say_ex(&seq, p, &p, NULL);
    if (r == SC02_SAY_BAD_TOKEN) { report_error(p); break; }
    if (r == SC02_SAY_QUEUE_FULL) wait_for_audio_to_drain();     /* then loop: it resumes at p */
}
```

Text format: whitespace- or comma-separated tokens. **Phonemes** are the data-book names (`PA E E1 Y … HF HFC HN Z S J SCH V
F THV TH M N NG :A :OH :U :UH E2 LB`; `sc02_phoneme_name(i)` lists all 64). **Settings** apply to what follows:
`@rate=0..15 @artic=0..7 @amp=0..15 @tone=0..255 @dur=0..3 @pitch=<Hz>` (also `@r1`, `@r2`). `@pitch` and `@semi`
take decimals (`@pitch=130.81`, `@semi=+0.5`), for example to tune to musical notes. `@dur` is the DR bits: 0 is four frames,
3 is one. `@semi=+3` moves the pitch in semitones from the last `@pitch` (`@semi=-2`, `@semi=0` back to it), so a later `@pitch`
moves a whole tune; `@glide=0..7` sets how fast the chip slides to a new pitch (0 slowest, 7 eight times faster). The chip
glides a fixed number of register counts per second, which is twice as many semitones at twice the pitch, so `@pitch` picks
the glide field that keeps slides near 60 ms per 4 semitones at rate 10 (write `@glide` after it to choose your own). The chip's pitch register has a top bit that switches at once while the rest glides; it flips near 60 Hz,
so `@pitch` picks a side (above, unless you ask for less than about 57 Hz) and `@semi` stays on it. Around 60 Hz a tune
therefore can't go much lower than 61 Hz; below 57 Hz it can't go above 59 Hz. A phoneme can carry its own duration, written as in the data book: `HF.1 EH1.1 UH3.2 LF.0` (DR bits after the dot; it
overrides `@dur` for that phoneme only). This is what the text layer produces. Rows (`sc02_row_t`, the five register values) give full control; `sc02_seq_push_row`.

To act as the chip on a real bus, use layer 1: capture each bus write and call `sc02_write(reg, value)` (reg is RS2..RS0),
drive your A/R pin from `sc02_request()`, and render in small blocks so A/R is updated on time. Note that the chip's
time advances in **filter-clock ticks** (`fc = XCK / (2 (256 − tone))`, about 18 kHz at the default tone, ~56 µs per tick) and only
inside `sc02_render_*`, so a write takes effect at the sample position where you made it: keep render blocks small (tens of samples)
if A/R latency matters. **Capturing the bus (PIO) and level-shifting a 5 V host are not part of this library.**

**A duller, period sound:** `sc02_set_lowpass(&chip, 3000.0f)` adds a lowpass filter after the model's output (cutoff in Hz,
−6 dB there, 24 dB an octave above it; 0 turns it off, the default). The model is bright up to the output's limit. The real
chips were heard through output filters and small speakers that took the top off. 2,500–4,000 Hz sounds like an arcade cabinet
or toy. It costs two biquads per output sample. `sc02_set_bass(&chip, 12.0f)` is the opposite end: a boost in dB below about 300 Hz (0 off, at most 24),
with the whole turned down by half as much so peaks don't grow, for a fuller voice than the chip ever had. One biquad.

## From Python, on a PC

The Python package is a separate repo, [sc02py](https://github.com/JesseCake/sc02py). It binds this same C code, so
it sounds identical:

```
pip install git+https://github.com/JesseCake/sc02py.git
sc02py "Hello, this is a cloned Votrax."
```

It carries a copy of `src/` and `include/`; after changing the C here, run its `tools/update_vendor.sh`.

## Text to speech

```c
#include "sc02_text.h"

sc02_text_cfg_t tc;  sc02_text_cfg_init(&tc);          /* or pass NULL for the defaults */
char tok[SC02_TEXT_BUF];
sc02_text_state_t st = {0};                            /* zero it for each new text */
const char *p = "Hello, this is a cloned Votrax.";
while (sc02_text_next_ex(&p, tok, sizeof tok, &tc, &st) > 0) {  /* one word, number or pause at a time */
    const char *q = tok;
    while (*q) {
        if (sc02_seq_say_ex(&seq, q, &q, NULL) == SC02_SAY_QUEUE_FULL)
            wait_for_audio_to_drain();                  /* the queue is full: let the audio loop run, then resume */
    }
}
```

`examples/desktop/say_demo.c` is this loop as a program (build it as shown under *Files*): `say_demo out.wav "Hello, this is a cloned Votrax." 80 8` (pitch 80 Hz, rate 8; the default rate is 10, higher is faster).

**How a word is spoken:** your own hook first (`user_lookup`, below), then the exception dictionary, then the NRL letter-to-sound rules.
The rules (348 of them, from the 1976 Naval Research Laboratory report) say any string of letters, so nothing is ever
unpronounceable; they get about 70% of the 5,000 commonest words right by that measure, and fewer of the rarer ones. The dictionary
holds only the words the rules get wrong, taken from CMUdict in order of how common they are, so a little data goes a long way.
It also holds the words whose phonemes the rules get right but whose stress the stress rule (below) gets wrong, because stress
now changes how a word sounds.

| `--words` | dictionary entries | dictionary bytes | rules alone right (the commonest N words) |
|---|---|---|---|
| 0 | 0 | 0 | — |
| 1,000 | 300 | 3.2 KB | 77% |
| 2,000 | 637 | 7.1 KB | 74% |
| **5,000 (default)** | **1,839** | **21.2 KB** | 70% |
| 10,000 | 4,048 | 47.0 KB | 67% |
| 20,000 | 8,814 | 103.0 KB | 64% |

("Right" means the same phonemes as CMUdict, counting a different unstressed vowel as right; the last column is the share of those commonest words whose phonemes need no dictionary entry, before the stress entries are added. It measures the pronunciation, not how it sounds on the chip.) Regenerate with a different size or your own words:

```
pip install cmudict wordfreq
python3 -I tools/gen_text_tables.py --words 10000 --overrides my_words.txt > src/sc02_text_tables.h
```

`tools/extra_words.txt` lists words that are always included, even outside the commonest N, because the rules get them
wrong ("Jesse": the rules make the final e silent). Add a line there to fix a word for everyone, or use `--overrides`
for your own build.

`my_words.txt` has lines like `votrax  V OW1 T R AE2 K S` (CMUdict spelling: phonemes, stress digits 0/1/2); a line replaces the same word from CMUdict.
Without regenerating, `cfg.user_lookup` lets you say a word your way at run time; return an SC-02 phoneme string
(`"V OU T R AE1 K S"`, with or without durations) or NULL to carry on.

**Tuning the sound:** `tools/sc02_map.py` is the table from English phonemes to SC-02 phonemes. Edit it, regenerate, listen. Each
English phoneme has a list of renderings chosen by context (the first that fits wins), each with a stressed and an unstressed form,
and every SC-02 phoneme in them carries its duration. The choices come from Silicon Systems' own *User's Guide for Phonetic
Programming Using the SSI 263A*:
- **Diphthongs:** the guide's conversion chart. "time" is `AH1 AE1 EH1 Y`, "right" (before a voiceless consonant) `UH3 AH1 Y`, "boy"
  `O UH1 AH1 I IE`, "tune" `IU U U`, with their forms before L and R ("mail", "smile", "fire", "boil").
- **Consonants:** "church" is `T HFC SCH` and "just" `D J`, from the guide's multi-unit chart. The guide also adds `HF` (the "h"
  hiss) after stops (`T HF`, `P HF`, `KV HVC HF`). That is not used here: this engine's stops make their own burst, and the
  extra hiss turned "tell" into "chell". So P and K are the plain phonemes. B is `HVC.2 B.3`: a plain `B.2` is too short for the engine to
  close it, so it had no silent gap before the voice and sounded like M ("big" as "mig"); HVC closes it first. T's own burst is weak, so it gets one short frame of TH, whose hiss sits high
  like a real T's breath (HF's sits where "ch" does); after S it stays plain, as in "stop". G is `K.2 KV.3`: K's sharp burst, then KV's voiced
  onset. It leans a little towards "could", but the burst keeps it clear. The reference project's hard G (`KV HVC`, which
  holds a silent gap and snaps the voice on) has no burst, and "good" came out as "h-ood".
- **L, R and Y:** the guide's allophone rules. L begins a word, and LF is used elsewhere (switchable with `cfg.dark_l`); L1 follows a
  consonant ("play"). R begins a syllable; after a vowel it is vowelised to `ER`. YI begins a syllable, and Y ends a word ("happy"). W is
  `W.1`, a frame longer than most consonants: the chip glides into W's low second resonance, and at `W.2` it only got there
  as the next vowel began, so "white" sounded like "right".
- **Durations:** long vowels are stressed at DR 0 and short ones at DR 1, unstressed vowels get DR 2, and diphthongs follow the
  guide's advice: shorten the first and last sounds by one step and the middle ones by two.

The single phonemes follow the data book's example words (`UH3` is "nUt", so it is used for "but" and for schwa, as the guide's
"nation" does).

**What it does with the text:** words are case-insensitive, and an apostrophe inside a word is part of it ("don't"). Digits are spoken
as numbers (up to 999,999,999, "3.14" as "three point one four", up to 12 decimals; longer or zero-padded strings digit by digit); `& % @ + =` are spoken;
`, ; :` and `. ! ?` give pauses (`comma_gap`, `sentence_gap`, in PA phonemes); everything else is skipped. There is no abbreviation or
acronym handling ("Dr." is a sentence end), and no homograph handling ("read", "lead"). Stress sets durations and vowel choices,
and the pitch (below). Dictionary
words carry CMUdict's stress. Words spelled by the rules get one stressed vowel, picked by a small rule (`STRESS_SUFFIXES` and
friends in `tools/sc02_map.py`): a suffix such as "-tion" or "-ity" fixes it, an unstressed prefix such as "be-", "re-" or "con-"
moves it to the second vowel, and otherwise it falls on the first. That rule is right for 84% of the commonest 5,000 words it
handles; the generator puts the rest in the dictionary. A doubled consonant the rules produce is said once.

**Intonation** (`cfg.intonation`, the range in semitones: default 4, 0 for one flat pitch). The text layer writes `@semi` tokens,
so the tune rides on whatever `@pitch` you set. The rules are the classic ones of rule-based synthesizers, in
`tools/sc02_map.py` with their numbers:

- **Declination:** the pitch line drifts down through the last five words of each sentence, then resets for the next.
- **Accents:** the stressed syllable of each content word is raised; function words ("the", "of", "and", "you"…, the
  `FUNCTION_WORDS` list) stay low. In a sentence ending `!` the accents are twice as high.
- **Endings:** `.` and the end of the text fall to the bottom of the range. `?` rises to the top, unless the sentence began with a
  question word ("Where are you going?" falls, as people say it). A word before `, ; :` rises a little ("red, green, and blue").
  That last word is also said a little slower, its stressed vowel a step longer, as speech slows at the end of a phrase
  (the "me" of "please help me"). With intonation off (0) the timing is left alone.

The pitch moves start on the consonant before the stressed vowel, and the chip glides between them (at the speed `@pitch` chose). When
the move has to happen inside a single vowel (the last word "home?"), its phoneme is split in two of the same total length. Timing
is unchanged. It knows nothing of meaning, so it cannot stress the new or contrasting word as a person would. This needs the
few bytes of `sc02_text_state_t` carried between tokens: `sc02_text_next_ex` (or `sc02_text_to_phonemes`, which keeps its own).
Plain `sc02_text_next` keeps no state and speaks on one pitch.

**Markup.** `*word*` (or `*several words*`) is emphasised: twice the accent, its stressed vowel one duration step longer, and
no accents after it to the end of its sentence ("I didn't say *he* took it"). `[ ... ]` passes SC-02 phonemes and `@settings`
straight through ("Say [V OU T R AE1 K S] please", "[@pitch=70] lower now"; up to 400 characters, an unclosed `[` is ignored).
With intonation on, use `@pitch` inside, not `@semi`: the next word writes its own. Without a state only the lengthening of a
single `*word*` works.

**Cost:** about 35 KB of flash on the Cortex-M33 with the default 5,000-word dictionary (21 KB of it the dictionary), no RAM of its own beyond the 4-byte `sc02_text_state_t` you keep.
I have not timed it on the Pico. The buffer a caller needs is `SC02_TEXT_BUF` (1,024 bytes).

## One decision you should make: `strict_ar`

The reference model makes stops (B D P T K…) sound right by **raising A/R early**, before the stop ends, and **holding the host's
writes** until it does. Its own notes say it is not established how the real chip could know the next phoneme that early: this is a
modelled device, tuned by ear against the Blazie, Speak-Out and Accent firmwares.

| `strict_ar` | A/R | Host sees | Sound |
|---|---|---|---|
| `false` (default) | early before a stop's release; writes made then are held to its end | not how a plain bus host would see a real chip | the reference's tuned stops |
| `true` | only at the phoneme's end; writes land at once | register-faithful | stops lose the tuned release behaviour |

The sequencer works either way. For a drop-in on a host that polls A/R, test with `true` first.

## What was and wasn't tested

**Against the reference (double precision), on a PC** — `tests/run.sh`: seeded random host sessions (~270 phonemes each × 12;
modes 1, 2, 3; random tones, rates, pitches, amplitudes, stops, hard-G sequences, power cycles) are run on the reference, every
register write is logged with its filter-clock tick, and replayed on this library at the same ticks.

| | 22.05 kHz | strict | 44.1 kHz | 16 kHz |
|---|---|---|---|---|
| log-spectral distance, mean / 95th pct | 0.07 / 0.25 dB | 0.06 / 0.21 | 0.07 / 0.21 | 0.08 / 0.30 |
| A/R rises on the same tick as the reference | 93.0% | 95.7% | 93.0% | 93.0% |
| …one tick (≈56 µs) *earlier* | 6.5% | 4.3% | 6.5% | 6.5% |
| …more than one tick earlier | 0.6% | 0 | 0.6% | 0.6% |
| …later, or never | 0 | 0 | 0 | 0 |

(3,210 phoneme rows per configuration; the A/R ticks don't depend on the audio rate, hence the identical columns.)

I also compared the two chips' complete internal state at every write and looked at the first difference in 5 of the 12 sessions (2, 3, 5, 8, 9; 5 is the weakest): each was float precision or a timer tie, none a logic difference. I did not examine every difference in
every session. What differs is noise-level: the pitch phase and glide counters drift ~1e-5 cycle / ~0.1 cent in float (the test
**resyncs those two** at each write; otherwise sample-for-sample SNR over a long run says nothing), a formant counter wobbles by
~1e-4 of a code, and when a timer boundary falls *exactly* on a tick the reference's accumulated double rounds one way while this
library's exact cycle count rounds the other (the "one tick earlier" rows are consistent with that; I did not separately prove
every one is a tie, and the 0.6% that are two or more ticks early are the least explained). Sample-for-sample SNR is 23–59 dB per session, dominated by those one-tick moves; the spectral distance is the
audibility measure. **Nobody has listened to this library**: that includes me. The reference project's rule is that the
ear is the final gate; a person should listen before trusting it.

**Text layer:** `tests/text_test.c`. Every one of the 124,106 words of CMUdict (plus a few it lacks) is spoken by the C code and by an
independent Python implementation (`tools/text_ref.py`, which reads the generated dictionary back with its own decoder, runs its own
rule matcher, and applies the map in `tools/sc02_map.py`); the results are identical. The same test also covers the edge cases
(numbers, symbols, pauses, apostrophes, long words, tiny buffers, the user hook, NULL config) and was run on a rules-only build, a build with
overrides and a 20,000-word build. **What this proves is that the C code does what the tables and the reference say. It says nothing about whether the mapping to
SC-02 phonemes sounds right: nobody has listened.**

**Sequencer and API:** `tests/seq_test.c` — queue limits, text parsing and error reporting, the sequencer is bit-identical to a
hand-written host loop, strict-mode A/R timing, resume after the idle rest.

**Cortex-M33:** cross-compiled with Zig/clang for `cortex_m33+fp_armv8d16sp`, hard-float. The per-sample path contains no
soft-float and no double-precision calls (one `cosf`); double math is confined to `sc02_init`, which builds the coefficient
tables once. **Size: 17 KB flash, 6.8 KB shared RAM, 3 KB per voice; the text layer adds 34 KB of flash and no RAM** (its default dictionary is 21 KB of that). (Needs the FPU: a soft-float build would be much slower.) **Not run on a Pico 2 — no hardware here.**

**Speed:** on an x86 server the float library renders **~130–220× real time** at 22.05 kHz (four test phrases). On the M33 I haven't measured; my
estimate is **roughly 10–30% of one 150 MHz core at 22 kHz and the default tone, scaling with the filter clock**, so tones that
set fc near 40 kHz (tone ≈ 0xF3) cost about twice what 0xE4 does, and tones near 0xFF (fc → 500 kHz) won't run in real time. Time it on
the board. If it's too heavy, `-DSC02_OVERSAMPLE=2` halves the output filter's work at some cost in fidelity (untested for sound).

## What isn't here

- **Good text to speech.** The chip knows phonemes, never words, and `sc02_text` is a plain rule-and-dictionary converter
  (see *Text to speech* for what it leaves out): expect the robotic delivery these chips are known for (the intonation is
  rules, not understanding), and some
  mispronounced words. The reference project has no standalone text-to-phoneme to lift out (its text rules are the original
  devices' firmware), so this layer is new, from public rules and a public dictionary.
- **Whatever the reference lists as unmodelled:** the source of F4, the meaning of NAS/F2Q, ROM flag bits b03–b04, power-down
  and reset details. They are inherited, not fixed.
- **Hardware I/O:** no bus capture, A/R pin, DAC/PWM/I²S code.
- **Real-chip validation of the prosody:** `@pitch` and `@semi` follow the chip's own steps (about a semitone near 100 Hz, two
  near 200 Hz, four near 400 Hz), so high voices get a coarse tune: small moves vanish and others overshoot. The text layer's phoneme choices follow the manufacturer's guide but have not been checked by ear here.

## Files

```
library.json                PlatformIO manifest          CMakeLists.txt   Pico SDK / CMake build (plus the desktop demos off the Pico)
include/sc02.h              the chip                     src/sc02.c
include/sc02_seq.h          the sequencer                src/sc02_seq.c
include/sc02_text.h         English text -> phonemes     src/sc02_text.c
src/sc02_tables.h           GENERATED: defaults, ROM, phoneme names -- python3 -I tools/gen_tables.py <ssi263-speech checkout> > src/sc02_tables.h
src/sc02_text_tables.h      GENERATED: rules, dictionary, phoneme map -- python3 -I tools/gen_text_tables.py > src/sc02_text_tables.h

examples/pico2_serial_say/  Pico 2 + PlatformIO: serial text in, PWM audio out
examples/desktop/say_demo.c text -> WAV:      say_demo out.wav "Hello, this is a cloned Votrax." [pitch_hz] [rate] [out_rate] [strict] [dur]
examples/desktop/wav_demo.c phonemes -> WAV:  wav_demo out.wav "@pitch=110 HF EH1 L OU PA" [out_rate] [strict]

tools/gen_text_tables.py    regenerates src/sc02_text_tables.h      tools/sc02_map.py   English -> SC-02 phoneme table (the file to tune)
tools/nrl_en_us.py          the NRL rules (public domain)            tools/nrl_ref.py, tools/text_ref.py   the Python reference
tools/gen_tables.py         regenerates src/sc02_tables.h from the reference project

tests/run.sh                builds and runs every test (REF=<ssi263-speech checkout> for the lockstep test)
tests/seq_test.c            sequencer and API          tests/text_test.c   text layer
tests/compare.c, ref_shim.c, sc02_shim.c               lockstep against the reference chip

LICENSE  NOTICE  CMUDICT_LICENSE  MAME_LICENSE
```

To build the desktop demos without CMake:

```
cc -O2 -Iinclude -Isrc -o say_demo examples/desktop/say_demo.c src/sc02.c src/sc02_seq.c src/sc02_text.c -lm
cc -O2 -Iinclude -Isrc -o wav_demo examples/desktop/wav_demo.c src/sc02.c src/sc02_seq.c -lm
```

## What changed from the reference, and nothing else

Defaults frozen (the branches they switch off are gone); per-sample math in float with tables built once in double; the
controller counts **XCK cycles** (a tick is exactly 2(256−tone) of them), which makes timers exact and independent of the clock
frequency; the output FIR is streaming and symmetric; no `skip()`, no state dump. The reference stays the place to change
how the chip sounds: regenerate `src/sc02_tables.h` and re-run `tests/run.sh` after.

## Licence

MIT, see `LICENSE`: Copyright (c) 2026 Jesse Stevens, and Tamas Geczy for the chip model. Some of the contents come from elsewhere, under their own terms, and those notices have to stay with any copy:

- the chip model is a port of [tgeczy/ssi263-speech](https://github.com/tgeczy/ssi263-speech) (MIT, Tamas Geczy): `LICENSE` carries its notice;
- the text layer's dictionary comes from CMUdict (BSD-style, Carnegie Mellon University): `CMUDICT_LICENSE`;
- the choice of which words go in that dictionary used word frequencies from [wordfreq](https://github.com/rspeer/wordfreq) (Robyn Speer; data CC BY-SA 4.0), at generation time only: see `NOTICE`;
- the glottal wave in `src/sc02_tables.h` mixes in MAME's 9-value SC-01 wave (BSD-3-Clause, Olivier Galibert): `MAME_LICENSE`;
- the NRL rules in `tools/nrl_en_us.py` are public domain;
- `src/sc02_tables.h` also holds the SSI-263's 64-phoneme ROM, read from die photographs. No licence covers that table; see `NOTICE`.

`NOTICE` has the details.
