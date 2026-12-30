#!/bin/sh
# Usage: visit.sh zone act [frames [output]]. Starts any JU stage in the traced emulator, pictures in build/visit-<zone><act>.
# TIME=0 to 3 sets the time of day, EXTRA adds pokes in the form of tools/trace.sh.
# Synthetic entry: the title leads straight to stage mode 0x18, with zone, act and time forced until it starts.
set -eu
name=${4:-visit-$1$2}
MODE=884c26 POKE="200-599:ffdff3=$1 200-599:ffdff5=$2 200-599:ffdff7=$((${TIME:-0} * 2)) ${EXTRA:-}" \
    sh tools/trace.sh ju tests/stand.txt "$name" "${3:-1200}"
rm -f "build/$name/events.csv"
