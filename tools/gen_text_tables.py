#!/usr/bin/env python3
"""Generate sc02_text_tables.h: the NRL rules, the exception dictionary and the ARPA -> SC-02 map.

    python3 -I tools/gen_text_tables.py [--words 5000] [--overrides my_words.txt] > src/sc02_text_tables.h

Needs   pip install cmudict wordfreq
The dictionary holds only words the rules get wrong (unstressed-vowel differences do not count), taken from the --words most
common English words that CMUdict knows, plus tools/extra_words.txt, plus your overrides.  --words 0 gives rules only; a bigger number is a bigger table
(about 11 bytes per entry; roughly 1,700 entries for 5,000 words).  Overrides file: one "word  PH1 PH2 ..." per line in
CMUdict spelling with stress digits (e.g.  votrax  V OW1 T R AE2 K S ), '#' starts a comment.
"""
import argparse, os, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import nrl_ref, sc02_map, text_ref

WORD_RE = re.compile(r"^[a-z]+('[a-z]+)*$")
ARPA_IDX = {n: i for i, n in enumerate(sc02_map.ARPA)}

VOWEL_LIST = [a for a in sc02_map.ARPA if a in sc02_map.VOWELS]        # a secondary-stressed vowel is stored as 40 + its place here

def cmu_to_bytes(phones):
    """CMUdict phones -> list of (arpa_idx, stress): stress 0 none, 1 primary, 2 secondary (consonants 0); AH0 becomes AX."""
    out = []
    for p in phones:
        base, st = re.sub(r"\d", "", p), (p[-1] if p[-1].isdigit() else "")
        if base == "AH" and st == "0": base = "AX"
        out.append((ARPA_IDX[base], {"1": 1, "2": 2}.get(st, 0)))
    return out

def cmu_primary(phones):
    """like cmu_to_bytes, but only primary stress (1) counts as stressed: used to check the stress rule"""
    return [(ARPA_IDX["AX" if (re.sub(r"\d", "", p) == "AH" and p.endswith("0")) else re.sub(r"\d", "", p)], 1 if p.endswith("1") else 0)
            for p in phones]

def wlev(ref, got):
    """Phoneme edit distance; swapping one vowel for another costs nothing when the dictionary's vowel is unstressed."""
    d = list(range(len(got) + 1))
    for i, (ri, rs) in enumerate(ref, 1):
        prev, d[0] = d[:], i
        for j, gi in enumerate(got, 1):
            rn, gn = sc02_map.ARPA[ri], sc02_map.ARPA[gi]
            free = rn == gn or (rn in sc02_map.VOWELS and gn in sc02_map.VOWELS and rs == 0)
            d[j] = min(prev[j] + 1, d[j - 1] + 1, prev[j - 1] + (0 if free else 1))
    return d[-1]

def rules_phones(word):
    return [ARPA_IDX[sc02_map.NRL_TO_ARPA[x]] for x in nrl_ref.word_to_nrl(word)]

def stress_wrong(ref, word):
    """the rules say the right phonemes, but does the stress rule in sc02_map.py pick CMUdict's primary-stressed vowel?"""
    ref_v = [s for i, s in ref if sc02_map.ARPA[i] in sc02_map.VOWELS]
    got = text_ref.rules_ph(word)
    got_v = [s for i, s in got if sc02_map.ARPA[i] in sc02_map.VOWELS]
    if len(ref_v) < 2 or len(ref_v) != len(got_v):
        return False
    return got_v.index(1) != ref_v.index(1) if 1 in ref_v and 1 in got_v else False

def encode(entries):
    """entries: sorted [(word, [(idx, stress)])] -> bytes (prefix, suffix length, suffix, phonemes; last phoneme has bit 7).
    A phoneme byte is the ARPA index (bit 6 set: primary stress), or 40 + the vowel's place in VOWEL_LIST for a
    secondary-stressed vowel."""
    blob, prev = bytearray(), ""
    for w, ph in entries:
        pre = 0
        while pre < min(len(prev), len(w), 31) and prev[pre] == w[pre]: pre += 1
        if len(w) - pre > 31 or len(w) > 31 or not ph: raise SystemExit("bad entry " + w)
        blob += bytes([pre, len(w) - pre]) + w[pre:].encode()
        for k, (i, s) in enumerate(ph):
            low = 40 + VOWEL_LIST.index(sc02_map.ARPA[i]) if s == 2 else i | (0x40 if s == 1 else 0)
            blob.append(low | (0x80 if k == len(ph) - 1 else 0))
        prev = w
    return bytes(blob)

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--words", type=int, default=5000, help="consider this many of the most common words (default 5000; 0 = none)")
    ap.add_argument("--overrides", help="file of extra/replacement pronunciations (read after tools/extra_words.txt)")
    a = ap.parse_args()
    import cmudict
    cmu = cmudict.dict()
    chosen = {}
    if a.words:
        from wordfreq import top_n_list
        cand = [w for w in top_n_list("en", max(80000, a.words * 4)) if WORD_RE.match(w) and w in cmu and len(w) <= 30][:a.words]
        for w in cand:
            ref = cmu_to_bytes(cmu[w][0])
            if wlev(ref, rules_phones(w)) >= 1 or stress_wrong(cmu_primary(cmu[w][0]), w): chosen[w] = ref
    files = [os.path.join(os.path.dirname(os.path.abspath(__file__)), "extra_words.txt")] + ([a.overrides] if a.overrides else [])
    for path in files:
        for line in open(path):
            line = line.split("#")[0].split()
            if not line: continue
            w = line[0].lower()
            if not WORD_RE.match(w): raise SystemExit("override word not a-z / apostrophe: " + w)
            bad = [x for x in line[1:] if re.sub(r"\d", "", x) not in ARPA_IDX]
            if bad or len(line) < 2: raise SystemExit("override %r: unknown phoneme(s) %s (use CMUdict names: %s)" % (w, bad or "(none given)", " ".join(sc02_map.ARPA)))
            chosen[w] = cmu_to_bytes(line[1:])
    entries = sorted(chosen.items())
    # sorted by byte value; apostrophe (0x27) sorts before letters, which the C lookup relies on
    blob = encode(entries)
    off, prev, first = 0, "", {}
    for w, ph in entries:
        c = w[0]
        if c not in first: first[c] = off
        pre = 0
        while pre < min(len(prev), len(w), 31) and prev[pre] == w[pre]: pre += 1
        off += 2 + (len(w) - pre) + len(ph); prev = w
    # first-letter index: where words starting with a..z begin (the next letter's start when there are none); [26] = end
    idx, run = [], len(blob)
    for k in range(26, -1, -1):
        ch = chr(97 + k) if k < 26 else None
        if ch is not None and ch in first: run = first[ch]
        idx.append(run)
    idx = list(reversed(idx))
    out = []
    w = out.append
    w("/* GENERATED by tools/gen_text_tables.py -- do not edit; edit tools/sc02_map.py or the generator's options instead.")
    w("   NRL rules: public domain (NRL Report 7948; see NOTICE).  Dictionary entries: from CMUdict (CMU licence, see CMUDICT_LICENSE). */")
    w("typedef struct { const char *l, *m, *r, *o; } sc02_nrl_rule_t;   /* o: ARPA index + 1 per phoneme, 0-terminated */")
    w("#define SC02_ARPA_COUNT %d" % len(sc02_map.ARPA))
    w("#define SC02_DICT_ENTRIES %d" % len(entries))
    for n in sc02_map.ARPA: w("#define SC02_ARPA_%s %d" % (n, ARPA_IDX[n]))
    w("static const char *const sc02_arpa_names[SC02_ARPA_COUNT] = {%s};" % ",".join('"%s"' % n for n in sc02_map.ARPA))
    w("static const uint8_t sc02_arpa_vowel[SC02_ARPA_COUNT] = {%s};" % ",".join("1" if n in sc02_map.VOWELS else "0" for n in sc02_map.ARPA))
    w("static const uint8_t sc02_arpa_voiceless[SC02_ARPA_COUNT] = {%s};" % ",".join("1" if n in sc02_map.VOICELESS else "0" for n in sc02_map.ARPA))
    w("static const uint8_t sc02_arpa_front[SC02_ARPA_COUNT] = {%s};" % ",".join("1" if n in sc02_map.FRONT else "0" for n in sc02_map.ARPA))
    w("static const uint8_t sc02_vowel_list[%d] = {%s};   /* dictionary bytes 40.. are these vowels with secondary stress */" % (len(VOWEL_LIST), ",".join(str(ARPA_IDX[a]) for a in VOWEL_LIST)))
    w("static const char *const sc02_function_words[%d] = {%s};" % (len(sc02_map.FUNCTION_WORDS), ",".join('"%s"' % x for x in sc02_map.FUNCTION_WORDS)))
    w("#define SC02_N_FUNCTION_WORDS %d" % len(sc02_map.FUNCTION_WORDS))
    w("static const char *const sc02_wh_words[%d] = {%s};" % (len(sc02_map.WH_WORDS), ",".join('"%s"' % x for x in sc02_map.WH_WORDS)))
    w("#define SC02_N_WH_WORDS %d" % len(sc02_map.WH_WORDS))
    w("#define SC02_INTONATION_GLIDE %d" % sc02_map.INTONATION_GLIDE)
    for k, c in enumerate(sc02_map.CONTEXTS): w("#define SC02_CTX_%s (1u << %d)" % (c.upper(), k))
    w("typedef struct { uint32_t mask; const char *s, *u; } sc02_map_entry_t;   /* used if all of mask's contexts hold */")
    ents, mstart = [], []
    for n in sc02_map.ARPA:
        mstart.append(len(ents))
        for ctx, st, un in sc02_map.MAP[n]: ents.append((sc02_map.context_mask(ctx), st, un, n, ctx))
    mstart.append(len(ents))
    w("static const sc02_map_entry_t sc02_map_entries[%d] = {" % len(ents))
    for m, st, un, n, ctx in ents: w('  {0x%05x,"%s","%s"},   /* %s %s */' % (m, st, un, n, ctx))
    w("};")
    w("static const uint8_t sc02_map_start[SC02_ARPA_COUNT + 1] = {%s};" % ",".join(map(str, mstart)))
    w("static const char *const sc02_stress_suffix[%d] = {%s};" % (len(sc02_map.STRESS_SUFFIXES), ",".join('"%s"' % x for x, _ in sc02_map.STRESS_SUFFIXES)))
    w("static const uint8_t sc02_stress_suffix_k[%d] = {%s};" % (len(sc02_map.STRESS_SUFFIXES), ",".join(str(k) for _, k in sc02_map.STRESS_SUFFIXES)))
    w("static const char *const sc02_neutral_suffix[%d] = {%s};" % (len(sc02_map.NEUTRAL_SUFFIXES), ",".join('"%s"' % x for x in sc02_map.NEUTRAL_SUFFIXES)))
    w("static const char *const sc02_unstressed_prefix[%d] = {%s};" % (len(sc02_map.UNSTRESSED_PREFIXES), ",".join('"%s"' % x for x in sc02_map.UNSTRESSED_PREFIXES)))
    w("#define SC02_N_STRESS_SUFFIX %d" % len(sc02_map.STRESS_SUFFIXES))
    w("#define SC02_N_NEUTRAL_SUFFIX %d" % len(sc02_map.NEUTRAL_SUFFIXES))
    w("#define SC02_N_UNSTRESSED_PREFIX %d" % len(sc02_map.UNSTRESSED_PREFIXES))
    rules, start = [], [0] * 27
    for k, ch in enumerate("ABCDEFGHIJKLMNOPQRSTUVWXYZ"):
        start[k] = len(rules)
        for (l, m, r, o) in nrl_ref.RULES.get(ch, []):
            codes = [] if o in ("", "PAUSE") else [ARPA_IDX[sc02_map.NRL_TO_ARPA[x]] + 1 for x in o.split()]
            rules.append((l, m, r, "".join("\\x%02x" % c for c in codes)))
    start[26] = len(rules)
    w("static const sc02_nrl_rule_t sc02_nrl_rules[%d] = {" % len(rules))
    for l, m, r, o in rules: w('  {"%s","%s","%s","%s"},' % (l, m, r, o))
    w("};")
    w("static const uint16_t sc02_nrl_start[27] = {%s};" % ",".join(map(str, start)))
    w("static const uint32_t sc02_dict_first[27] = {%s};   /* offset of the first word starting with a..z; [26] = end */" % ",".join(map(str, idx)))
    w("static const uint8_t sc02_dict[%d] = {" % max(1, len(blob)))
    row = []
    for i, b in enumerate(blob or b"\0"):
        row.append("%d" % b)
        if len(row) == 24 or i == len(blob or b"\0") - 1: w("  " + ",".join(row) + ","); row = []
    w("};")
    sys.stdout.write("\n".join(out) + "\n")
    sys.stderr.write("rules: %d  dictionary: %d entries, %d bytes\n" % (len(rules), len(entries), len(blob)))

main()
