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
    """ph: [(arpa_idx, stress)] -> SC-02 phoneme string (same context rules as say_phones in sc02_text.c)"""
    out = []
    for i, (idx, st) in enumerate(ph):
        name = sc02_map.ARPA[idx]
        s = sc02_map.MAP[name][0 if st else 1]
        nxt_r = i + 1 < len(ph) and sc02_map.ARPA[ph[i + 1][0]] == "R"
        prev_v = i > 0 and sc02_map.ARPA[ph[i - 1][0]] in sc02_map.VOWELS
        next_v = i + 1 < len(ph) and sc02_map.ARPA[ph[i + 1][0]] in sc02_map.VOWELS
        if name == "AO" and nxt_r: s = "O"
        if dark_l and name == "L" and prev_v and not next_v: s = "LF"
        out.append(s)
    return " ".join(x for x in out if x)

def rules_ph(word):
    out = []
    for x in nrl_ref.word_to_nrl(word):
        a = sc02_map.NRL_TO_ARPA[x]
        out.append((ARPA_IDX[a], 1 if (a in sc02_map.VOWELS and a != "AX") else 0))
    return out

def speak(word, d):
    return to_sc02(d[word] if word in d else rules_ph(word))

if __name__ == "__main__":
    import cmudict
    d = load_dict(sys.argv[1]) if len(sys.argv) > 1 else load_dict()
    ws = sorted(w for w in cmudict.dict() if re.match(r"^[a-z]+('[a-z]+)*$", w) and len(w) <= 30)
    ws += ["xyzzy", "votrax", "a", "i", "qwertyuiopasdfghjklzxcvbnm"]    # words CMUdict lacks: rules only (unless in the dictionary)
    for w in ws: print(w + "\t" + speak(w, d))
