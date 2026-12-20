"""Reference NRL letter-to-sound matcher (Elovitz et al., NRL Report 7948), used by the table generator and the tests.
sc02_text.c must give the same phonemes as word_to_nrl() below -- text_test.c checks it on every CMUdict word.
Apostrophes are removed before matching (the C code does the same)."""
import os, importlib.util
_spec = importlib.util.spec_from_file_location("nrl_en_us", os.path.join(os.path.dirname(os.path.abspath(__file__)), "nrl_en_us.py"))
_m = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(_m)
RULES = _m.Rules
VOW = set("AEIOUY"); CONS = set("BCDFGHJKLMNPQRSTVWXZ"); VOICED = set("BDVGJLMNRWZ")

def _left_ok(pat, t, pos):
    i = pos - 1
    for c in reversed(pat):
        if c == '#':
            if i < 0 or t[i] not in VOW: return False
            i -= 1
            while i >= 0 and t[i] in VOW: i -= 1
        elif c == ':':
            while i >= 0 and t[i] in CONS: i -= 1
        elif c == '^':
            if i < 0 or t[i] not in CONS: return False
            i -= 1
        elif c == '.':
            if i < 0 or t[i] not in VOICED: return False
            i -= 1
        elif c == '+':
            if i < 0 or t[i] not in "EIY": return False
            i -= 1
        else:
            if i < 0 or t[i] != c: return False
            i -= 1
    return True

def _right_ok(pat, t, pos):
    i, n = pos, len(t)
    for c in pat:
        if c == '#':
            if i >= n or t[i] not in VOW: return False
            i += 1
            while i < n and t[i] in VOW: i += 1
        elif c == ':':
            while i < n and t[i] in CONS: i += 1
        elif c == '^':
            if i >= n or t[i] not in CONS: return False
            i += 1
        elif c == '.':
            if i >= n or t[i] not in VOICED: return False
            i += 1
        elif c == '+':
            if i >= n or t[i] not in "EIY": return False
            i += 1
        elif c == '%':
            for suf in ("ELY", "ER", "ES", "ED", "E", "ING"):
                if t.startswith(suf, i): i += len(suf); break
            else: return False
        else:
            if i >= n or t[i] != c: return False
            i += 1
    return True

def word_to_nrl(word):
    """-> list of NRL phoneme names (AX = schwa).  A consonant the rules emit twice in a row ("apples": p p) is said once:
    the rules have no double-letter rule and a doubled stop would stutter.  sc02_text.c does the same."""
    raw = _word_to_nrl(word)
    out = []
    for x in raw:
        if out and out[-1] == x and x not in _VOWEL_NAMES: continue
        out.append(x)
    return out

_VOWEL_NAMES = {"IY", "IH", "EY", "EH", "AE", "AA", "AO", "OW", "UH", "UW", "ER", "AX", "AH", "AY", "AW", "OY"}

def _word_to_nrl(word):
    t = " " + word.replace("'", "").upper() + " "
    out, pos = [], 1
    while pos < len(t) - 1:
        ch = t[pos]
        if ch not in RULES: pos += 1; continue
        for (l, mt, r, o) in RULES[ch]:
            if t.startswith(mt, pos) and _left_ok(l, t, pos) and _right_ok(r, t, pos + len(mt)):
                if o and o != "PAUSE": out.extend(o.split())
                pos += len(mt); break
        else:
            pos += 1
    return out
