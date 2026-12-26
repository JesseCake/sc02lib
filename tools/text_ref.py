"""Independent reference for sc02_text.c: reads the GENERATED dictionary back out of sc02_text_tables.h with its own
decoder, runs the Python NRL matcher and the map in sc02_map.py, and prints "word<TAB>SC-02 string" for every
word in CMUdict.  run.sh feeds that to text_test.c.   python3 -I tools/text_ref.py [other_tables.h] > words.tsv"""
import os, re, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import nrl_ref, sc02_map
ARPA_IDX = {n: i for i, n in enumerate(sc02_map.ARPA)}
VOWEL_LIST = [a for a in sc02_map.ARPA if a in sc02_map.VOWELS]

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
            low = b & 0x3F
            if low >= 40: ph.append((ARPA_IDX[VOWEL_LIST[low - 40]], 2))     # secondary stress
            else: ph.append((low, 1 if b & 0x40 else 0))
            if b & 0x80: break
        d[w] = ph; prev = w
    assert len(d) == n, (len(d), n)
    return d

ARPA_IDX = {n: i for i, n in enumerate(sc02_map.ARPA)}

def split_map(s, target, emit):
    """one map string with the pitch moved to target partway through, said longer (see say_split in sc02_text.c)"""
    toks = s.split()
    if len(toks) > 1: emit(toks[0]); emit(("semi", target)); emit(" ".join(toks[1:])); return
    if len(s) > 2 and s[-2] == "." and s[-1] in "012":
        a, b = {"0": "11", "1": "12", "2": "22"}[s[-1]]
        emit(s[:-1] + a); emit(("semi", target)); emit(s[:-1] + b); return
    emit(s); emit(("semi", target))

def lengthen(s):
    """every duration one step longer, X.0 staying, and a lone X.0 followed by X.3 (see lengthen in sc02_text.c)"""
    if " " not in s and s.endswith(".0"): return s + " " + s[:-1] + "3"
    return " ".join(t[:-1] + str(int(t[-1]) - 1) if len(t) > 2 and t[-2] == "." and t[-1] in "123" else t for t in s.split())

def to_sc02(ph, dark_l=True, plan=None, flat=False, out=None):
    """ph: [(arpa_idx, stress)] -> SC-02 phoneme string: for each phoneme the first MAP entry whose context holds.
    plan: dict(B, P, fin, target) for intonation (fin: None, "fall", "rise"); out: a Pitch to write through."""
    names = [sc02_map.ARPA[idx] for idx, _ in ph]
    out = out or Pitch()
    at, split, split_to = [None] * len(ph), -1, 0
    if plan and ph:
        vow = [i for i, x in enumerate(names) if x in sc02_map.VOWELS]
        prim = [i for i in vow if ph[i][1] == 1]; sec = [i for i in vow if ph[i][1] == 2]
        sv = prim[0] if prim else sec[0] if sec else vow[0] if vow else -1
        at[0] = plan["B"]
        if sv >= 0:
            on = sv - 1 if sv > 0 and names[sv - 1] not in sc02_map.VOWELS else sv
            nv = next((i for i in vow if i > sv), -1)
            if plan["fin"] is None:
                if not flat:
                    at[on] = plan["P"]
                    if sv + 1 < len(ph): at[sv + 1] = plan["B"]
            else:
                at[on] = plan["P"] if plan["fin"] == "fall" else plan["B"]
                if nv >= 0: at[sv + 1] = plan["target"]
                else: split, split_to = sv, plan["target"]
    for i, (idx, st) in enumerate(ph):
        if at[i] is not None: out.add(("semi", at[i]))
        have = sc02_map.contexts_of(names, i, dark_l)
        for ctx, s, u in sc02_map.MAP[names[i]]:
            m = sc02_map.context_mask(ctx)
            if have & m == m:
                s = s if (st or names[i] not in sc02_map.VOWELS) else u   # consonants: always the first string
                if plan and plan["fin"] and i == sv and (i != split or " " in s): s = lengthen(s)   # the end of a sentence
                if i == split: split_map(s, split_to, out.add)
                else: out.add(s)
                break
    return out.text()

class Pitch:
    """collects output, writing @semi only when the pitch changes (as ob_semi in sc02_text.c)"""
    def __init__(self, semi=None): self.parts, self.semi = [], semi
    def add(self, x):
        if isinstance(x, tuple):
            if x[1] == self.semi: return
            self.semi = x[1]; x = "@semi=" + ("%+d" % x[1] if x[1] else "0")
        if x: self.parts.append(x)
    def text(self): return " ".join(self.parts)

def final_word_plan(R):
    """the plan for a word that ends the text (what an isolated word gets): see make_plan in sc02_text.c"""
    h, q = R // 2, (R + 2) // 4
    return dict(B=-q, P=h, fin="fall", target=-h)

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

INTONATION = 4   # sc02_text_cfg_init's default

def speak(word, d, R=INTONATION):
    """a word on its own, as sc02_text_to_phonemes says it with word_gap 0"""
    ph = d[word] if word in d else rules_ph(word)
    if not R: return to_sc02(ph)
    return to_sc02(ph, plan=final_word_plan(R))

if __name__ == "__main__":
    import cmudict
    d = load_dict(sys.argv[1]) if len(sys.argv) > 1 else load_dict()
    ws = sorted(w for w in cmudict.dict() if re.match(r"^[a-z]+('[a-z]+)*$", w) and len(w) <= 30)
    ws += ["xyzzy", "votrax", "a", "i", "qwertyuiopasdfghjklzxcvbnm"]    # words CMUdict lacks: rules only (unless in the dictionary)
    for w in ws: print(w + "\t" + speak(w, d))
