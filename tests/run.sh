#!/bin/sh
# Build and run every test.  The lockstep test needs the reference checkout (tgeczy/ssi263-speech):
#   REF=/path/to/ssi263-speech tests/run.sh
# Output goes to a temporary directory; nothing in the checkout is modified.
set -e
HERE=$(cd "$(dirname "$0")/.." && pwd)
REF=${REF:-$HERE/../tgeczy/ssi263-speech}
OUT=$(mktemp -d)
trap 'rm -rf "$OUT"' EXIT
CC=${CC:-gcc}
cd "$HERE"

echo "== sequencer and API checks"
$CC -std=gnu99 -O2 -Wall -Wextra -Iinclude -Isrc -o "$OUT/seq_test" tests/seq_test.c src/sc02.c src/sc02_seq.c -lm
"$OUT/seq_test"

echo "== text layer: every CMUdict word against an independent Python reference, then edge cases"
$CC -std=gnu99 -O2 -Wall -Wextra -Iinclude -Isrc -o "$OUT/text_test" tests/text_test.c src/sc02_text.c
if python3 -I -c "import cmudict" 2>/dev/null; then
    python3 -I tools/text_ref.py > "$OUT/words.tsv"
    "$OUT/text_test" "$OUT/words.tsv"
else
    echo "   (pip install cmudict wordfreq for the word-by-word check; running the edge cases only)"
    "$OUT/text_test"
fi

if [ ! -f "$REF/src/csrc/ssi263.c" ]; then
    echo "== lockstep test skipped: reference not found at $REF (set REF=...)"
    exit 0
fi

echo "== lockstep against the reference chip (double precision), seeded random host sessions"
$CC -std=gnu99 -O2 -ffp-contract=off -Iinclude -Isrc -I"$REF/src/csrc" -o "$OUT/compare" \
    tests/compare.c tests/ref_shim.c tests/sc02_shim.c "$REF/src/csrc/ssi263dsp.c" -lm
for cfg in "22050 0" "22050 1" "44100 0" "16000 0"; do
    set -- $cfg
    "$OUT/compare" unused "$1" "$2" 12 250 | tail -4 | sed "s/^/   /"
done
