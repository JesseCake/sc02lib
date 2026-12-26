"""ARPAbet -> SC-02 phoneme mapping.  THIS IS THE FILE TO TUNE BY EAR.  After editing, run gen_text_tables.py again.

ARPA is the phoneme set the dictionary and the NRL rules speak (AX = unstressed schwa).

Each MAP entry is a list of (context, stressed, unstressed).  Only vowels carry stress: a consonant always uses its
stressed (first) string, and its second string is ignored (keep it the same).  The first entry whose context matches is used; the last
entry of each list must be "any".  stressed / unstressed are SC-02 phoneme strings in the sequencer's format, each
phoneme with its duration as in the data book's notation: NAME.D, D = the DR bits, 0 = 4 frames (longest) .. 3 = 1 frame.
At the default rate a frame is about 25 ms.  "" drops the phoneme.

Contexts (join with "+" for "all of these"):
  start           the first phoneme of the word           final           the last phoneme of the word
  after_cons      the previous phoneme is a consonant     after_s         the previous phoneme is S
  after_er        the previous phoneme is ER
  before_vowel    the next phoneme is a vowel             before_voiceless  the next is P T K F TH S SH CH or HH
  before_front    the next is IY IH EY EH AE or Y         before_round    the next is OW OY UH, or AO before a final R (they start with rounded lips)
  before_s / _w / _l / _r / _er   the next is S / W / L / R / ER
  before_coda_l   the next is an L that is not followed by a vowel ("mail", "smile")
  before_coda_r   the next is an R that is not followed by a vowel ("fire", "four")
  coda            not followed by a vowel (the next is a consonant, or the word ends)
  dark            sc02_text_cfg_t.dark_l is set (the default)
  any             always

Where the choices come from: Silicon Systems' "User's Guide for Phonetic Programming Using the SSI 263A" (the diphthong
chart, the multi-unit chart for CH and JH (its HF after stops is not used: see the consonants below), the allophone rules for L, R and Y, and the worked "Hello"), and the SSI 263A data sheet's
phoneme chart (the example word for each phoneme, quoted in the comments below).  Diphthong durations follow the guide's
advice: shorten the first and last sounds by one step and the middle ones by two.  Nobody has listened to these yet.
"""
ARPA = ["AA", "AE", "AH", "AO", "AW", "AX", "AY", "B", "CH", "D", "DH", "EH", "ER", "EY", "F", "G", "HH", "IH", "IY", "JH",
        "K", "L", "M", "N", "NG", "OW", "OY", "P", "R", "S", "SH", "T", "TH", "UH", "UW", "V", "W", "Y", "Z", "ZH"]
VOWELS = {"AA", "AE", "AH", "AO", "AW", "AX", "AY", "EH", "ER", "EY", "IH", "IY", "OW", "OY", "UH", "UW"}
VOICELESS = {"P", "T", "K", "F", "TH", "S", "SH", "CH", "HH"}
FRONT = {"IY", "IH", "EY", "EH", "AE", "Y"}
ROUND = {"OW", "OY", "UH"}                                       # their first SC-02 vowel is rounded: F2 code 1-4, F1 5-8

MAP = {
    # ---- vowels.  Data book: E "meet", E1 "bent", I "six", A "made", AY "please", EH "nest", EH1 "belt", AE "dad",
    # AH "got", AH1 "father", AW "office", O "store", OU "boat", OO "look", IU "you", U "tune", U1 "cartoon",
    # UH "wonder", UH1 "love", UH2 "what", UH3 "nut", ER "bird", Y "before", YI "year", IE "any".
    # Stressed vowels are timed to Klatt's (1979) durations for a stressed vowel inside a sentence (his inherent duration
    # shortened to 60% of its stretch above the minimum): IH ~97 ms, EH ~118, AE ~170, AA and AO ~184, UH ~120, AH ~108,
    # ER ~140.  A chip phoneme lasts at most 100 ms (.0), so the longest are the same phoneme twice (AE.0 AE.2, 150 ms).
    # As single phonemes they had been 55-75% of that ("help" and "bad" too quick), while the gliding vowels (time, rain,
    # food), spelled with several phonemes, were already about right.
    "IY": [("before_coda_l", "E.1 UH3.3", "E1.2 UH3.3"),          # feel: the guide glides into a dark L through UH3
           ("final", "E.0", "Y.1"),                               # happy: the guide's Y "as the final sound in words ending with y"
           ("any", "E.0", "E1.2")],                               # see
    "IH": [("any", "I.0", "I.2")],                                # sit
    "EY": [("before_coda_l", "A.2 IE.2 EH1.2 UH3.3", "A.2 IE.3 UH3.3"),   # mail, hale, avail
           ("any", "A.1 AY.2 Y.1", "A.2 Y.3")],                   # rain, became, stay
    "EH": [("before_l", "EH1.0 UH3.3", "EH1.2"),                  # belt, help (the guide's "Hello": EH1 UH3 LF)
           ("any", "EH.0", "EH1.2")],                             # bed
    "AE": [("any", "AE.0 AE.2", "AE.2")],                         # cat
    "AA": [("before_coda_r", "AH.0", "AH.2"),                     # car (the R becomes ER)
           ("any", "AH.0 AH.2", "AH.2")],                         # hot, father
    "AO": [("before_coda_r", "OU.2 O.1", "O.2"),                  # tore, four, floor (guide: OU O O)
           ("any", "AW.0 AW.2", "AW.2")],                         # law, office
    "AH": [("any", "UH3.0", "UH3.2")],                            # but: UH3 is the data book's "nut"
    "AX": [("any", "UH3.2", "UH3.2")],                            # schwa: the guide spells "nation" N A AY SH UH3 N
    "ER": [("any", "ER.0 ER.3", "ER.2")],                         # bird, motor (guide: M OU T ER)
    "UH": [("any", "OO.0", "OO.2")],                              # book: OO is the data book's "look"
    "UW": [("any", "IU.2 U.1 U.2", "IU.3 U.2")],                  # tune, spoon, do (guide: IU U U)
    "OW": [("before_coda_r", "OU.2 O.1", "O.2"),                  # tore, four, floor
           ("any", "O.2 OU.1 U.3", "OU.2 U.3")],                  # road, stone (guide: O U; its "Hello" ends O OU U)
    "AY": [("before_coda_l", "AH1.2 EH1.2 IE.2 AW.3 UH3.3", "AH1.2 EH1.3 IE.3 UH3.3"),   # smile, style, while
           ("before_coda_r", "AH1.1 EH1.2 IE.2 UH3.3", "AH1.2 EH1.3 IE.3"),             # fire, liar, inspire
           ("before_er", "AH1.1 EH1.2 IE.2 UH3.3", "AH1.2 EH1.3 IE.3"),                 # the same, as CMUdict spells them (F AY ER)
           ("before_voiceless", "UH3.2 AH1.1 Y.1", "UH3.2 AH1.2 Y.2"),                  # mice, right, sniper
           ("any", "AH1.1 AE1.2 EH1.2 Y.1", "AH1.2 EH1.3 Y.2")],                        # time, rhyme, sky
    "AW": [("before_voiceless", "UH3.2 AH1.1 O.3 U.2", "UH3.2 AH1.2 U.3"),             # house, about, ouch
           ("any", "AH1.1 AW.2 O.3 U.2", "AH1.2 AW.3 U.3")],                            # loud, flower, hour
    "OY": [("before_coda_l", "O.1 UH3.3 EH1.3 I.3 OO.2", "O.2 EH1.3 I.3 OO.3"),        # boil, spoil, doily
           ("any", "O.1 UH1.3 AH1.3 I.2 IE.2", "O.2 AH1.3 IE.3")],                      # boy, noise, annoy

    # ---- consonants.  The guide's multi-unit chart adds HF (the "h" hiss) after stops: T HF "top", P HF "pay", KV HF HFC "lake",
    # KV HVC HF "good", K HF W "quest".  On this engine that is wrong: its stops already make their own burst, and the HF adds
    # 15-30 ms of hiss louder than the burst, heard as "ch" ("tell" -> "chell").  Measured, then heard: the plain stops go from
    # burst to vowel in about 16 ms, so they are used here.
    # T is the exception: its own burst is weak (10 ms, 21 dB under the vowel; K's is 13 under), so it gets one frame of TH:
    # 20 ms of hiss centred near 4.2 kHz, a T's breath.  HF's hiss is centred near 2.3 kHz, where SCH is: that was the "ch".
    # After S it stays plain, as English T is there ("stop").
    # G is K.2 KV.3: K's burst (~16 ms of hiss above 1.5 kHz), then KV's voiced, velar-coloured onset (~25 ms), then the
    # vowel.  Sharp, if a little like "could"; clear in a sentence.  Tried and dropped: KV.2 HVC.3 (KV's sound came before
    # the gap, the release was soft) and K.3 HVC.2 (the engine's hard-G hold: silence then a bare vowel, heard as "h-ood").
    "P": [("any", "P.2", "P.2")],
    "T": [("after_s", "T.2", "T.2"),                              # stop, last: no breath after S
          ("any", "T.2 TH.3", "T.2 TH.3")],                       # tommy, tell, cat
    "K": [("any", "K.2", "K.2")],                                 # K is the data book's "kit"
    "B": [("any", "HVC.2 B.3", "HVC.2 B.3")],                     # big: see below
    # B.2 never closes: the engine shuts a stop's gate a frame in and opens it 1.25 frames before the end, which a 2-frame
    # B doesn't leave room for.  So it was 30 ms of low voiced murmur with no gap, which is what M is ("big" -> "mig").
    # HVC.2 shuts the gate (HVC is a closure that doesn't release), then B.3 is the release: a gap, then the voice.
    "D": [("any", "HVC.2 D.3", "HVC.2 D.3")],                     # day: as B (D.2 is too short to close: it sounded like N)
    "G": [("any", "K.2 KV.3", "K.2 KV.3")],                       # good: K's burst, then KV's voiced onset (see above)
    "CH": [("any", "T.2 HFC.3 SCH.1", "T.2 HFC.3 SCH.1")],        # church
    "JH": [("any", "D.2 J.1", "D.2 J.1")],                        # just
    "F": [("any", "F.1", "F.1")],
    "V": [("any", "V.1", "V.1")],
    "TH": [("any", "TH.1", "TH.1")],
    "DH": [("any", "THV.2", "THV.2")],                            # there
    "S": [("any", "S.1", "S.1")],
    "Z": [("any", "Z.1", "Z.1")],
    "SH": [("any", "SCH.1", "SCH.1")],
    "ZH": [("any", "J.1", "J.1")],                                # J is the data book's "measure"
    "HH": [("before_round", "HF.3 F.2", "HF.3 F.2"),              # home, hood, horse: see below
           ("any", "HF.1", "HF.1")],                              # the guide's "Hello" starts HF.1
    # Every SC-02 H (HF HFC HV HVC HN) has the same tract, F2 code 9, an "eh" shape.  A real h takes the next vowel's shape;
    # before a back vowel (F2 1-3) the chip's H made the vowel glide in from "eh" ("home" -> "he-ome").  F has the same
    # noise routing as HF with F2 at 3, so HF.3 F.2 is a short h, then a rounded breath, and the vowel starts on its shape.
    # Only before a rounded vowel: F's F1 is 2 (lips nearly closed), and before an open vowel (hot, hall: F1 13-15) F1 then
    # sweeps up through the first 35 ms of the vowel, which is a "w" ("h-wot").
    # Those keep HF.1, and the vowel glides in from "eh" over ~40 ms ("he-ot").  Shaping the tract first with a silent
    # vowel doesn't work: an amplitude change slides over a whole phoneme, so an amp-0 vowel fades out audibly and the H
    # after it fades in ("h-h"), and no silent phoneme but PA (a neutral tract) exists.
    "M": [("any", "M.1", "M.1")],
    "N": [("any", "N.1", "N.1")],
    "NG": [("any", "NG.1", "NG.1")],
    "L": [("start", "L.1", "L.1"),                                # the guide: L begins words, LF is medial or final ("lull" = L UH LF)
          ("after_cons+before_vowel", "L1.2", "L1.2"),            # play: L1 is the data book's "play"
          ("dark", "LF.1", "LF.1"),                               # full, bell, hello
          ("any", "L.1", "L.1")],                                 # dark_l off
    "R": [("after_er", "", ""),                                   # an ER already says it
          ("coda", "ER.1", "ER.1"),                               # car, four: the guide vowelises a medial or final R as ER
          ("any", "R.2", "R.2")],                                 # red: R is the initial-position phoneme
    "W": [("any", "W.1", "W.1")],                                 # white: W.2 spent its 50 ms gliding to W's low F2 and
                                                                  # only reached it at the end, heard as R ("right")
    "Y": [("before_vowel", "YI.2", "YI.2"),                       # year, you: the guide's YI starts words with y
          ("any", "Y.2", "Y.2")],
}

# ---- stress for words the rules spell (the dictionary carries CMUdict's own stress).  One vowel of a rule-spelled word is
# stressed and the rest are not; it is picked by these, in order.  tools/gen_text_tables.py puts every common word they get
# wrong into the dictionary, so a better rule here means a smaller dictionary, not a different result for those words.
#   1. the word ends in one of STRESS_SUFFIXES: stress the vowel that many from the end (1 = the last vowel)
#   2. else strip one NEUTRAL_SUFFIXES ending, and if what is left starts with one of UNSTRESSED_PREFIXES followed by a
#      consonant, with at least two letters after it: stress the second full vowel
#   3. else the first full vowel (AX never takes the stress)
STRESS_SUFFIXES = [("ation", 2), ("ition", 2), ("ution", 2), ("tion", 2), ("sion", 2), ("cian", 2), ("tial", 2),
                   ("cial", 2), ("ious", 2), ("eous", 2), ("ical", 3), ("ity", 3), ("ety", 3), ("ic", 2), ("ics", 2),
                   ("graphy", 3), ("logy", 3), ("ology", 3), ("ometer", 3), ("ee", 1), ("eer", 1), ("ese", 1),
                   ("ique", 1), ("ette", 1), ("oon", 1)]
NEUTRAL_SUFFIXES = ["ing", "ed", "es", "s", "er", "ers", "ly", "ness", "ment", "ments", "ful", "less", "able", "ible",
                    "ism", "ist", "ists"]
UNSTRESSED_PREFIXES = ["be", "re", "de", "a", "con", "com", "ex", "pre", "pro", "dis", "per", "sup", "sur", "en", "em",
                       "in", "im", "ad", "ob", "ac", "ap", "as", "at", "ef", "es"]

# ---- intonation (sc02_text_cfg_t.intonation, the range R in semitones; 0 turns it off).  Pitch is written as @semi
# tokens relative to your @pitch.  Per sentence, with h = R/2 and q = (R+2)/4 (whole numbers, rounded down):
#   declination   the top line T falls from h (six or more words before the sentence ends) to 0 (its last word)
#   content words their primary-stressed vowel peaks at T + h (T + R in a sentence ending "!"), the rest sits at B = T - q
#   function words (FUNCTION_WORDS) stay at B: no accent
#   the last word before . ! or the end of the text: the peak, then a fall to -h
#   the last word before ? : the stressed vowel low (B), then a rise to +R; but a question that starts with one of
#                 WH_WORDS ends like a statement ("Where are you going?")
#   the last word before , ; : the stressed vowel low (B), then a rise to T + h ("there is more")
FUNCTION_WORDS = sorted("""a about after all also am an and any are as at be been before but by can could did do does for from
had has have he her him his how i if in into is it its just me my no nor not of on or our out over she should so some than
that the their them then there these they this those to up us very was we were what when where which while who whom whose
why will with would you your""".split())
WH_WORDS = ["how", "what", "when", "where", "which", "who", "whom", "whose", "why"]

# the NRL rules' own phoneme names -> ARPA
NRL_TO_ARPA = {'p': 'P', 'b': 'B', 't': 'T', 'd': 'D', 'k': 'K', 'g': 'G', 'f': 'F', 'v': 'V', 'TH': 'TH', 'DH': 'DH', 's': 'S',
               'z': 'Z', 'SH': 'SH', 'ZH': 'ZH', 'h': 'HH', 'm': 'M', 'n': 'N', 'NG': 'NG', 'l': 'L', 'w': 'W', 'y': 'Y', 'r': 'R',
               'CH': 'CH', 'j': 'JH', 'WH': 'W', 'IY': 'IY', 'IH': 'IH', 'EY': 'EY', 'EH': 'EH', 'AE': 'AE', 'AA': 'AA', 'AO': 'AO',
               'OW': 'OW', 'UH': 'UH', 'UW': 'UW', 'ER': 'ER', 'AX': 'AX', 'AH': 'AH', 'AY': 'AY', 'AW': 'AW', 'OY': 'OY'}

CONTEXTS = ["start", "final", "after_cons", "after_s", "after_er", "before_vowel", "before_voiceless", "before_front",
            "before_s", "before_w", "before_l", "before_coda_l", "before_coda_r", "coda", "dark", "before_er", "before_r",
            "before_round"]


def context_mask(ctx):
    """'after_cons+before_vowel' -> bit mask (bit i = CONTEXTS[i]); 'any' -> 0"""
    if ctx == "any":
        return 0
    m = 0
    for c in ctx.split("+"):
        m |= 1 << CONTEXTS.index(c)
    return m


def contexts_of(arpa_seq, i, dark_l=True):
    """the context bits that hold for phoneme i of a word given as a list of ARPA names"""
    n, a = len(arpa_seq), arpa_seq
    prv = a[i - 1] if i > 0 else None
    nxt = a[i + 1] if i + 1 < n else None
    nxt2 = a[i + 2] if i + 2 < n else None
    coda_next = nxt2 is None or nxt2 not in VOWELS
    bits = {
        "start": i == 0, "final": i == n - 1,
        "after_cons": prv is not None and prv not in VOWELS, "after_s": prv == "S", "after_er": prv == "ER",
        "before_vowel": nxt in VOWELS, "before_voiceless": nxt in VOICELESS, "before_front": nxt in FRONT,
        "before_s": nxt == "S", "before_w": nxt == "W", "before_l": nxt == "L",
        "before_coda_l": nxt == "L" and coda_next, "before_coda_r": nxt == "R" and coda_next,
        "coda": nxt is None or nxt not in VOWELS, "dark": bool(dark_l), "before_er": nxt == "ER", "before_r": nxt == "R",
        "before_round": nxt in ROUND or (nxt == "AO" and nxt2 == "R" and (i + 3 >= n or a[i + 3] not in VOWELS)),
    }
    return sum(1 << k for k, c in enumerate(CONTEXTS) if bits[c])


_NAMES = {"PA", "E", "E1", "Y", "YI", "AY", "IE", "I", "A", "AI", "EH", "EH1", "AE", "AE1", "AH", "AH1", "AW", "O", "OU", "OO",
          "IU", "IU1", "U", "U1", "UH", "UH1", "UH2", "UH3", "ER", "R", "R1", "R2", "L", "L1", "LF", "W", "B", "D", "KV", "P",
          "T", "K", "HV", "HVC", "HF", "HFC", "HN", "Z", "S", "J", "SCH", "V", "F", "THV", "TH", "M", "N", "NG", ":A", ":OH",
          ":U", ":UH", "E2", "LB"}
assert len(ARPA) == 40 and set(MAP) == set(ARPA) and set(NRL_TO_ARPA.values()) <= set(ARPA)
assert len(CONTEXTS) <= 32, "the C table stores contexts in a 32-bit mask"
for _a, _entries in MAP.items():
    assert _entries and _entries[-1][0] == "any", _a + ": the last entry must be 'any'"
    for _ctx, _s, _u in _entries:
        context_mask(_ctx)
        for _tok in (_s + " " + _u).split():
            _name, _, _d = _tok.rpartition(".")
            assert _name in _NAMES and _d in ("0", "1", "2", "3"), "%s: bad token %r" % (_a, _tok)
