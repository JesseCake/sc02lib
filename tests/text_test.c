/* Tests for sc02_text: every word against text_ref.py (an independent reference), then the edge cases.
     python3 -I tools/text_ref.py > words.tsv ; text_test words.tsv                                              */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "sc02_text.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* user_lookup that records the words it is asked for and says nothing itself */
static char seen[2048];
static const char *spy(const char *w, void *ctx) { (void)ctx; if (strlen(seen) + strlen(w) + 2 < sizeof seen) { strcat(seen, w); strcat(seen, " "); } return "UH"; }
static const char *words_of(const char *text)
{
    sc02_text_cfg_t c; char out[2048];
    sc02_text_cfg_init(&c); c.user_lookup = spy; seen[0] = 0;
    sc02_text_to_phonemes(text, out, sizeof out, &c);
    if (*seen) seen[strlen(seen) - 1] = 0;           /* drop the trailing space */
    return seen;
}
static const char *say(const char *text, const sc02_text_cfg_t *c)
{
    static char out[4096];
    return sc02_text_to_phonemes(text, out, sizeof out, c) < 0 ? "(overflow)" : out;
}
static const char *user_votrax(const char *w, void *ctx) { (void)ctx; return strcmp(w, "votrax") == 0 ? "V OU T R AE1 K S" : NULL; }

int main(int argc, char **argv)
{
    sc02_text_cfg_t c0;
    sc02_text_cfg_init(&c0); c0.word_gap = 0;

    if (argc > 1) {
        FILE *f = fopen(argv[1], "r"); char line[512]; long n = 0, bad = 0;
        if (!f) { perror(argv[1]); return 2; }
        while (fgets(line, sizeof line, f)) {
            char *tab = strchr(line, '\t'); char out[512];
            if (!tab) continue;
            *tab = 0; tab++; tab[strcspn(tab, "\n")] = 0;
            n++;
            if (sc02_text_to_phonemes(line, out, sizeof out, &c0) < 0 || strcmp(out, tab)) {
                if (bad++ < 10) printf("MISMATCH %s: C='%s' ref='%s'\n", line, out, tab);
            }
        }
        fclose(f);
        printf("%ld words against the reference: %ld mismatches\n", n, bad);
        fails += bad != 0;
    }

    /* tokens: words, numbers, symbols, punctuation */
    CHECK(!strcmp(words_of("Hello, World"), "hello world"), "case/comma: '%s'", words_of("Hello, World"));
    CHECK(!strcmp(words_of("don't stop"), "don't stop"), "apostrophe inside: '%s'", words_of("don't stop"));
    CHECK(!strcmp(words_of("'quoted' text"), "quoted text"), "outer apostrophes: '%s'", words_of("'quoted' text"));
    CHECK(!strcmp(words_of("rock'n'roll"), "rock'n'roll"), "two inner apostrophes");
    CHECK(!strcmp(words_of("a-b c_d"), "a b c d"), "hyphen/underscore split: '%s'", words_of("a-b c_d"));
    CHECK(!strcmp(words_of("7"), "seven"), "7");
    CHECK(!strcmp(words_of("0"), "zero"), "0");
    CHECK(!strcmp(words_of("13"), "thirteen"), "13");
    CHECK(!strcmp(words_of("21"), "twenty one"), "21");
    CHECK(!strcmp(words_of("100"), "one hundred"), "100");
    CHECK(!strcmp(words_of("101"), "one hundred one"), "101");
    CHECK(!strcmp(words_of("1000"), "one thousand"), "1000");
    CHECK(!strcmp(words_of("1234567"), "one million two hundred thirty four thousand five hundred sixty seven"), "1234567: '%s'", words_of("1234567"));
    CHECK(!strcmp(words_of("999999999"), "nine hundred ninety nine million nine hundred ninety nine thousand nine hundred ninety nine"), "999999999");
    CHECK(!strcmp(words_of("0042"), "zero zero four two"), "zero padded: '%s'", words_of("0042"));
    CHECK(!strcmp(words_of("1234567890"), "one two three four five six seven eight nine zero"), "10 digits");
    CHECK(!strcmp(words_of("3.14"), "three point one four"), "3.14: '%s'", words_of("3.14"));
    CHECK(!strcmp(words_of("3. Next"), "three next"), "number then full stop: '%s'", words_of("3. Next"));
    CHECK(!strcmp(words_of("a & b % @ + ="), "a and b percent at plus equals"), "symbols: '%s'", words_of("a & b % @ + ="));
    CHECK(!strcmp(words_of(""), ""), "empty");
    CHECK(!strcmp(words_of("  \t\n  "), ""), "blank");
    CHECK(!strcmp(words_of("\xc3\xa9\xc3\xa9"), ""), "non-ASCII bytes are skipped");
    CHECK(!strcmp(words_of("abcdefghijklmnopqrstuvwxyzabcdefghij"), "abcdefghijklmnopqrstuvwxyzabcd"), "long word is cut at 30 letters: '%s'", words_of("abcdefghijklmnopqrstuvwxyzabcdefghij"));

    /* pauses */
    {
        sc02_text_cfg_t c; sc02_text_cfg_init(&c); c.user_lookup = spy;
        CHECK(!strcmp(say("a,b", &c), "UH PA PA PA UH PA"), "comma: '%s'", say("a,b", &c));
        CHECK(!strcmp(say("a.", &c), "UH PA PA PA PA PA"), "sentence end: '%s'", say("a.", &c));
        CHECK(!strcmp(say(",,", &c), "PA PA PA PA"), "bare commas: '%s'", say(",,", &c));
        c.word_gap = 0; c.comma_gap = 0; c.sentence_gap = 0;
        CHECK(!strcmp(say("a, b. c", &c), "UH UH UH"), "no gaps: '%s'", say("a, b. c", &c));
    }

    /* user lookup, NULL cfg, case, dark L */
    {
        sc02_text_cfg_t c; sc02_text_cfg_init(&c); c.word_gap = 0; c.user_lookup = user_votrax;
        CHECK(!strcmp(say("Votrax", &c), "V OU T R AE1 K S"), "user lookup: '%s'", say("Votrax", &c));
        CHECK(strcmp(say("votrax", &c0), "V OU T R AE1 K S") != 0, "without the hook the rules speak it");
        CHECK(!strcmp(say("hello", NULL), say("HELLO", NULL)), "case independent");
        CHECK(!strcmp(say("full", &c0), "F OO LF"), "dark L: '%s'", say("full", &c0));
        c.user_lookup = NULL; c.dark_l = 0;
        CHECK(!strcmp(say("full", &c), "F OO L"), "dark L off: '%s'", say("full", &c));
    }

    /* streaming and buffer limits */
    {
        const char *p = "one two"; char b[SC02_TEXT_BUF]; int n;
        n = sc02_text_next(&p, b, sizeof b, &c0); CHECK(n > 0 && *p == ' ', "first token n=%d rest='%s'", n, p);
        n = sc02_text_next(&p, b, sizeof b, &c0); CHECK(n > 0 && *p == 0, "second token");
        n = sc02_text_next(&p, b, sizeof b, &c0); CHECK(n == 0, "end returns 0");
        p = "thousand"; { char tiny[4]; n = sc02_text_next(&p, tiny, sizeof tiny, &c0); CHECK(n == -1 && p[0] == 't', "too small: n=%d, nothing consumed", n); }
        p = ","; { char tiny[2]; n = sc02_text_next(&p, tiny, sizeof tiny, NULL); CHECK(n == -1 && p[0] == ',', "tiny buffer on a pause"); }
        p = "x"; n = sc02_text_next(&p, b, 0, NULL); CHECK(n == -1, "cap 0");
        { char out[8]; CHECK(sc02_text_to_phonemes("hello there my friend", out, sizeof out, NULL) == -1, "overflow reported"); }
        { char out[2] = "x"; CHECK(sc02_text_to_phonemes("", out, 1, NULL) == 0 && out[0] == 0, "empty text, cap 1"); }
        /* the longest token fits SC02_TEXT_BUF */
        p = "999999999"; n = sc02_text_next(&p, b, sizeof b, NULL); CHECK(n > 0 && n < SC02_TEXT_BUF - 1, "longest number: %d chars", n);
        p = "888888888"; n = sc02_text_next(&p, b, sizeof b, NULL); CHECK(n > 0, "nine eights");
    }

    printf(fails ? "text tests: %d FAILED\n" : "text tests: all passed\n", fails);
    return fails != 0;
}
