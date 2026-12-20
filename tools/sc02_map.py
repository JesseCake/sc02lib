"""ARPAbet -> SC-02 phoneme mapping.  THIS IS THE FILE TO TUNE BY EAR.

ARPA is the phoneme set the dictionary and the NRL rules speak (AX = unstressed schwa).  Each entry gives the SC-02 phoneme
string for a STRESSED and an UNSTRESSED occurrence ("" would drop the phoneme).  Rule output has no stress marks, so every
vowel from the rules counts as stressed except AX.  After editing, run gen_text_tables.py again.

The vowel choices come from the chip's own formant targets (F1/F2 in Hz at the default tone, read from its ROM):
  E 308/1937  E1 418/1937  I 418/1665  A 449/1736  EH 531/1513  EH1 555/1590  AE 623/1590  AE1 665/1431
  AH 665/1049  AH1 665/1156  AW 623/931  O 477/796  OU 418/796  OO 505/931  U 348/796  UH 505/1156  UH1 555/1049  ER 449/1156
Diphthongs are two SC-02 phonemes (the formants glide between the two targets).  Nobody has listened to these choices yet.
"""
ARPA = ["AA", "AE", "AH", "AO", "AW", "AX", "AY", "B", "CH", "D", "DH", "EH", "ER", "EY", "F", "G", "HH", "IH", "IY", "JH",
        "K", "L", "M", "N", "NG", "OW", "OY", "P", "R", "S", "SH", "T", "TH", "UH", "UW", "V", "W", "Y", "Z", "ZH"]
VOWELS = {"AA", "AE", "AH", "AO", "AW", "AX", "AY", "EH", "ER", "EY", "IH", "IY", "OW", "OY", "UH", "UW"}
MAP = {  # ARPA: (stressed, unstressed)
    "AA": ("AH", "AH"),         # hot, father
    "AE": ("AE", "AE"),         # cat
    "AH": ("UH", "UH1"),        # but
    "AO": ("AW", "AW"),         # law  (AO before R becomes O, see sc02_text.c)
    "AW": ("AH1 OO", "AH1 OO"), # how
    "AX": ("UH1", "UH1"),       # schwa, "about"
    "AY": ("AH1 IE", "AH1 IE"), # my
    "B": ("B", "B"),
    "CH": ("T SCH", "T SCH"),
    "D": ("D", "D"),
    "DH": ("THV", "THV"),
    "EH": ("EH", "EH1"),        # bed
    "ER": ("ER", "ER"),         # bird
    "EY": ("A AY", "A"),        # day
    "F": ("F", "F"),
    "G": ("KV HVC", "KV HVC"),  # the firmwares' hard G (see the reference project's hold_release)
    "HH": ("HF", "HF"),
    "IH": ("I", "I"),           # sit
    "IY": ("E", "E1"),          # see
    "JH": ("D J", "D J"),
    "K": ("K", "K"),
    "L": ("L", "L"),            # after a vowel and not before one: LF (dark L), see sc02_text.c
    "M": ("M", "M"),
    "N": ("N", "N"),
    "NG": ("NG", "NG"),
    "OW": ("OU", "OU"),         # go
    "OY": ("O IE", "O IE"),     # boy
    "P": ("P", "P"),
    "R": ("R", "R"),
    "S": ("S", "S"),
    "SH": ("SCH", "SCH"),
    "T": ("T", "T"),
    "TH": ("TH", "TH"),
    "UH": ("OO", "OO"),         # book
    "UW": ("U", "U"),           # too
    "V": ("V", "V"),
    "W": ("W", "W"),
    "Y": ("Y", "Y"),
    "Z": ("Z", "Z"),
    "ZH": ("J", "J"),
}
# the NRL rules' own phoneme names -> ARPA
NRL_TO_ARPA = {'p': 'P', 'b': 'B', 't': 'T', 'd': 'D', 'k': 'K', 'g': 'G', 'f': 'F', 'v': 'V', 'TH': 'TH', 'DH': 'DH', 's': 'S',
               'z': 'Z', 'SH': 'SH', 'ZH': 'ZH', 'h': 'HH', 'm': 'M', 'n': 'N', 'NG': 'NG', 'l': 'L', 'w': 'W', 'y': 'Y', 'r': 'R',
               'CH': 'CH', 'j': 'JH', 'WH': 'W', 'IY': 'IY', 'IH': 'IH', 'EY': 'EY', 'EH': 'EH', 'AE': 'AE', 'AA': 'AA', 'AO': 'AO',
               'OW': 'OW', 'UH': 'UH', 'UW': 'UW', 'ER': 'ER', 'AX': 'AX', 'AH': 'AH', 'AY': 'AY', 'AW': 'AW', 'OY': 'OY'}
assert len(ARPA) == 40 and set(MAP) == set(ARPA) and set(NRL_TO_ARPA.values()) <= set(ARPA)
