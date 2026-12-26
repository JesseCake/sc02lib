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
/* the value of the last @semi in s ("" if none) */
static const char *last_semi(const char *s)
{
    static char v[8]; const char *p = s, *q = NULL;
    while ((p = strstr(p, "@semi=")) != NULL) { q = p + 6; p++; }
    v[0] = 0;
    if (q) { size_t n = strcspn(q, " "); if (n < sizeof v) { memcpy(v, q, n); v[n] = 0; } }
    return v;
}
static const char *user_votrax(const char *w, void *ctx) { (void)ctx; return strcmp(w, "votrax") == 0 ? "V OU T R AE1 K S" : NULL; }

int main(int argc, char **argv)
{
    sc02_text_cfg_t c0;
    sc02_text_cfg_init(&c0); c0.word_gap = 0;
    sc02_text_cfg_t cflat = c0; cflat.intonation = 0;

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
        sc02_text_cfg_t c; sc02_text_cfg_init(&c); c.user_lookup = spy; c.intonation = 0;
        CHECK(!strcmp(say("a,b", &c), "UH PA PA PA UH PA"), "comma: '%s'", say("a,b", &c));
        CHECK(!strcmp(say("a.", &c), "UH PA PA PA PA PA"), "sentence end: '%s'", say("a.", &c));
        CHECK(!strcmp(say(",,", &c), "PA PA PA PA"), "bare commas: '%s'", say(",,", &c));
        c.word_gap = 0; c.comma_gap = 0; c.sentence_gap = 0;
        CHECK(!strcmp(say("a, b. c", &c), "UH UH UH"), "no gaps: '%s'", say("a, b. c", &c));
    }

    /* user lookup, NULL cfg, case, dark L */
    {
        sc02_text_cfg_t c; sc02_text_cfg_init(&c); c.word_gap = 0; c.user_lookup = user_votrax; c.intonation = 0;
        CHECK(!strcmp(say("Votrax", &c), "V OU T R AE1 K S"), "user lookup: '%s'", say("Votrax", &c));
        CHECK(strcmp(say("votrax", &c0), "V OU T R AE1 K S") != 0, "without the hook the rules speak it");
        CHECK(!strcmp(say("hello", NULL), say("HELLO", NULL)), "case independent");
        CHECK(!strcmp(say("full", &cflat), "F.1 OO.0 LF.1"), "dark L: '%s'", say("full", &cflat));
        c.user_lookup = NULL; c.dark_l = 0;
        CHECK(!strcmp(say("full", &c), "F.1 OO.0 L.1"), "dark L off: '%s'", say("full", &c));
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
        { int worst = 0; char num[40];                               /* the longest number token: 9 digits + 12 decimals */
          for (int a = 1; a <= 9; a++) for (int t = 2; t <= 9; t++) for (int u = 1; u <= 9; u++) {
              snprintf(num, sizeof num, "%d%d%d%d%d%d%d%d%d.777777777777", a, t, u, a, t, u, a, t, u);
              p = num; n = sc02_text_next(&p, b, sizeof b, NULL); if (n < 0) { worst = -1; break; } if (n > worst) worst = n; }
          CHECK(worst > 0 && worst < SC02_TEXT_BUF - 1, "longest number with decimals: %d chars", worst); }
        p = "1.2345678901234567"; n = sc02_text_next(&p, b, sizeof b, NULL); CHECK(n > 0 && *p == 0, "decimals past 12 are skipped, all consumed");
        { const char *q = "12345678901234567890123456789012345678901234567890"; int tokens = 0; long words = 0;   /* 50 digits */
          while ((n = sc02_text_next(&q, b, sizeof b, NULL)) > 0) { tokens++; for (char *c = b; *c; c++) words += !strncmp(c, "PA", 2) && (c == b || c[-1] == ' '); }
          CHECK(n == 0 && tokens == 5 && words == 50, "a 50-digit run: %d tokens, %ld digit words", tokens, words); }
    }

    /* intonation */
    {
        const char *p; char b[SC02_TEXT_BUF]; int n;
        sc02_text_cfg_t c; sc02_text_cfg_init(&c);
        CHECK(c.intonation == 4, "on by default");
        CHECK(!strncmp(say("Hello there.", &c), "@semi=", 6) && !strstr(say("Hello there.", &c), "@glide"), "starts with a pitch, no @glide: '%s'", say("Hello there.", &c));
        CHECK(!strcmp(last_semi(say("I am going home.", &c)), "-2"), "statement ends low: %s", last_semi(say("I am going home.", &c)));
        CHECK(!strcmp(last_semi(say("I am going home", &c)), "-2"), "end of text ends low");
        CHECK(!strcmp(last_semi(say("Are you going home?", &c)), "+4"), "yes/no question ends high: %s", last_semi(say("Are you going home?", &c)));
        CHECK(!strcmp(last_semi(say("Where are you going?", &c)), "-2"), "wh question ends low: %s", last_semi(say("Where are you going?", &c)));
        CHECK(!strcmp(last_semi(say("Where is it? Is it here?", &c)), "+4"), "the question word is forgotten at the sentence end");
        CHECK(!strcmp(last_semi(say("Is it here? Where is it?", &c)), "-2"), "and noticed in the next sentence");
        CHECK(!strcmp(last_semi(say("Stop now!", &c)), "-2"), "! ends low");
        CHECK(strstr(say("Stop now!", &c), "@semi=+4") != NULL, "! accents higher: '%s'", say("Stop now!", &c));
        { char t[4096]; strcpy(t, say("Red, green and blue.", &c)); *strstr(t, " PA") = 0;
          CHECK(!strcmp(last_semi(t), "+3"), "a word before a comma rises: '%s'", t); }
        CHECK(strchr(say("of the and the", &c) + 9, '@') == NULL || !strcmp(last_semi(say("of the and the", &c)), "-2"), "function words are flat until the last word");
        CHECK(strstr(say("Hello there.", &c), "OO.3 @semi") == NULL, "sanity");
        c.intonation = 0;
        CHECK(strchr(say("Are you going home?", &c), '@') == NULL, "intonation 0: one pitch");
        c.intonation = 4;
        p = "Are you going home?"; n = sc02_text_next(&p, b, sizeof b, &c);
        CHECK(n > 0 && !strchr(b, '@'), "plain sc02_text_next: one pitch");
        { sc02_text_state_t st = {0}, st2 = {0}; char tiny[8], big[SC02_TEXT_BUF];   /* a refused token leaves the state alone */
          p = "Hello."; n = sc02_text_next_ex(&p, tiny, sizeof tiny, &c, &st);
          CHECK(n == -1 && !memcmp(&st, &st2, sizeof st), "state untouched on overflow");
          n = sc02_text_next_ex(&p, big, sizeof big, &c, &st); CHECK(n > 0 && !strncmp(big, "@semi", 5), "then speaks from the start: '%s'", big); }
        { int worst = 0; char num[40];                               /* the longest token with intonation */
          for (int a = 1; a <= 9; a++) for (int t = 2; t <= 9; t++) for (int u = 1; u <= 9; u++) {
              sc02_text_state_t st = {0};
              snprintf(num, sizeof num, "%d%d%d%d%d%d%d%d%d.777777777777", a, t, u, a, t, u, a, t, u);
              p = num; n = sc02_text_next_ex(&p, b, sizeof b, &c, &st); if (n < 0) { worst = -1; break; } if (n > worst) worst = n; }
          CHECK(worst > 0 && worst < SC02_TEXT_BUF - 1, "longest number with decimals and intonation: %d chars", worst); }
        /* markup */
        { char t[4096]; strcpy(t, say("It is really good.", &c));
          CHECK(strstr(t, "R.2 I.0 @semi") != NULL, "plain: '%s'", t);
          strcpy(t, say("It is *really* good.", &c));
          CHECK(strstr(t, "@semi=+4 R.2 I.0 I.3") != NULL, "*emphasis*: a bigger accent, a longer stressed vowel: '%s'", t);
          CHECK(strstr(t, "K.2 KV.3 OO.1 @semi=-2 OO.1") != NULL && strstr(strstr(t, "LF.1"), "@semi=+") == NULL, "nothing raised after it: '%s'", t); }
        { char t[4096]; strcpy(t, say("Not *this* one. That one.", &c));
          CHECK(strstr(strstr(t, "PA PA PA PA"), "@semi=+") != NULL, "accents come back in the next sentence: '%s'", t); }
        CHECK(strstr(say("I said *not now*, later.", &c), "@semi=+5") != NULL, "an emphasised word before a comma rises high: '%s'", say("I said *not now*, later.", &c));
        CHECK(strstr(say("Say [V OU T R AE1 K S] please.", &c), " V OU T R AE1 K S PA ") != NULL, "[phonemes] pass through");
        CHECK(!strncmp(say("[@pitch=80 @rate=8] Hello.", &c), "@pitch=80 @rate=8 @semi", 23), "[settings] pass through, no pause: '%s'", say("[@pitch=80 @rate=8] Hello.", &c));
        CHECK(strstr(say("[@pitch=80] Hi [@pitch=90] hi.", &c), "@pitch=90 @semi=") != NULL, "a pitch is re-sent after a [block]");
        CHECK(strchr(say("a [unclosed bracket", &c), '[') == NULL, "an unclosed [ is ignored");
        CHECK(strstr(say("*", &c), "*") == NULL && strstr(say("a * b", &c), "*") == NULL, "a stray * is ignored");
        { const char *p2 = "*really*"; char b2[256]; sc02_text_next(&p2, b2, sizeof b2, &c);
          CHECK(strstr(b2, "R.2 I.0") != NULL && !strchr(b2, '@'), "no state: still longer, no pitch: '%s'", b2); }
        { sc02_text_cfg_t f = c; f.intonation = 0;
          CHECK(strstr(say("It is *really* good.", &f), "R.2 I.0") != NULL && !strchr(say("It is *really* good.", &f), '@'), "intonation off: still longer"); }
        c.intonation = 36;
        CHECK(strstr(say("Is it?", &c), "@semi=+36") != NULL, "the largest range: '%s'", say("Is it?", &c));
    }

    printf(fails ? "text tests: %d FAILED\n" : "text tests: all passed\n", fails);
    return fails != 0;
}
