"""Independent reference for sc02_text.c: reads the GENERATED dictionary back out of sc02_text_tables.h with its own
decoder, runs the Python NRL matcher and the map in sc02_map.py, and prints "word<TAB>SC-02 string" for every
word in CMUdict.  run.sh feeds that to text_test.c.   python3 -I tools/text_ref.py [other_tables.h] > words.tsv"""
import os, re, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import nrl_ref, sc02_map

def load_dict(header=os.path.join(HERE, "..", "src", "sc02_text_tables.h")):
    txt = open(header).read()
    blob = bytes(int(x) for x in re.search(r"sc02_dict\[\d+\] = \{(.*?)\};", txt, re.S).group(1).replace("\n", " ").split(",") if x.strip())
    n = int(re.search(r"SC02_DICT_ENTRIES (\d+)", txt).group(1))
    d, i, prev = {}, 0, ""
    while n and i < len(blob):
        pre, suf = blob[i], blob[i + 1]; i += 2
        w = prev[:pre] + blob[i:i + suf].decode(); i += suf
        ph = []
        while True:
            b = blob[i]; i += 1
            ph.append((b & 0x3F, (b >> 6) & 1))
            if b & 0x80: break
        d[w] = ph; prev = w
    assert len(d) == n, (len(d), n)
    return d

ARPA_IDX = {n: i for i, n in enumerate(sc02_map.ARPA)}

def to_sc02(ph, dark_l=True):
    """ph: [(arpa_idx, stress)] -> SC-02 phoneme string: for each phoneme the first MAP entry whose context holds"""
    names = [sc02_map.ARPA[idx] for idx, _ in ph]
    out = []
    for i, (idx, st) in enumerate(ph):
        have = sc02_map.contexts_of(names, i, dark_l)
        for ctx, s, u in sc02_map.MAP[names[i]]:
            m = sc02_map.context_mask(ctx)
            if have & m == m:
                out.append(s if (st or names[i] not in sc02_map.VOWELS) else u)   # consonants: always the first string
                break
    return " ".join(x for x in out if x)

def stress_index(word, vowels):
    """which of a rule-spelled word's vowels (ARPA names, in order) takes the stress: see STRESS_SUFFIXES in sc02_map.py"""
    w = word.replace("'", "")
    n = len(vowels)
    full = [i for i, a in enumerate(vowels) if a != "AX"] or [0]
    for suf, k in sc02_map.STRESS_SUFFIXES:
        if w.endswith(suf) and n >= k:
            return n - k
    base = w
    for suf in sc02_map.NEUTRAL_SUFFIXES:
        if w.endswith(suf) and len(w) > len(suf) + 2:
            base = w[:-len(suf)]
            break
    for p in sc02_map.UNSTRESSED_PREFIXES:
        if base.startswith(p) and len(base) > len(p) + 2 and base[len(p)] not in "aeiouy" and n >= 2:
            return full[1] if len(full) > 1 else full[0]
    return full[0]

def rules_ph(word):
    arpa = [sc02_map.NRL_TO_ARPA[x] for x in nrl_ref.word_to_nrl(word)]
    vowels = [a for a in arpa if a in sc02_map.VOWELS]
    k = stress_index(word, vowels) if vowels else -1
    out, vi = [], 0
    for a in arpa:
        st = 0
        if a in sc02_map.VOWELS:
            st = 1 if vi == k else 0
            vi += 1
        out.append((ARPA_IDX[a], st))
    return out

def speak(word, d):
    return to_sc02(d[word] if word in d else rules_ph(word))

if __name__ == "__main__":
    import cmudict
    d = load_dict(sys.argv[1]) if len(sys.argv) > 1 else load_dict()
    ws = sorted(w for w in cmudict.dict() if re.match(r"^[a-z]+('[a-z]+)*$", w) and len(w) <= 30)
    ws += ["xyzzy", "votrax", "a", "i", "qwertyuiopasdfghjklzxcvbnm"]    # words CMUdict lacks: rules only (unless in the dictionary)
    for w in ws: print(w + "\t" + speak(w, d))
