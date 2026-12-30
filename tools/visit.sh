#!/bin/sh
# Usage: visit.sh zone act [frames]. Starts any JU stage in the traced emulator, pictures in build/visit-<zone><act>.
# EXTRA adds pokes in the form of tools/trace.sh. Synthetic entry: the title leads straight to stage mode 0x18, with zone and act forced until it starts.
set -eu
poke=$(python3 -c '
import sys
z, a = map(int, sys.argv[1:])
print(*(f"{f}:{x}={v:x}" for f in range(200, 600) for x, v in (("ffdff3", z), ("ffdff5", a))))' "$1" "$2")
MODE=884c26 POKE="$poke ${EXTRA:-}" sh tools/trace.sh ju tests/stand.txt "visit-$1$2" "${3:-1200}"
rm -f "build/visit-$1$2/events.csv"
