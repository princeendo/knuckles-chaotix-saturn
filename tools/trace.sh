#!/bin/sh
# Usage: trace.sh ju|eu route-file output-name [frames]. Set DUMP=first,end to save work RAM at each main-loop boundary,
# COUNT=pc to count one SH-2 instruction per picture (draw.csv), POLYGONS=1 for the special stage's polygons (polygons.csv),
# MID=1 to also save it between the player update and the stage objects (mid.bin), POKE="frame:address=value" or "first-last:address=value" to force a synthetic state, or HIDE=mask to hide video layers.
set -eu
rev=dbdec263599e9aed2a845899ee7e2c32ee74ef0c
edition=$1 route=$PWD/$2 dir=build/$3 frames=${4:-2520}
case "$edition" in ju|eu) ;; *) exit 2 ;; esac
[ -d build/pico ] || { echo "Run make replay first" >&2; exit 1; }
stamp="$rev $(shasum tools/trace.patch)"
if [ "$(cat build/pico-trace/stamp 2>/dev/null)" != "$stamp" ]; then
    rm -rf build/pico-trace
    cp -R build/pico build/pico-trace
    (cd build/pico-trace && git checkout -q -f --detach "$rev" && git apply ../../tools/trace.patch &&
        make -f Makefile.libretro platform=osx ARCH=aarch64 clean && make -j8 -f Makefile.libretro platform=osx ARCH=aarch64) >build/trace-build.log 2>&1
    echo "$stamp" >build/pico-trace/stamp
fi
[ build/capture-trace -nt tools/capture.c ] ||
    cc -O2 -Wall -Ibuild/pico/platform/libretro/libretro-common/include tools/capture.c build/pico/picodrive_libretro.dylib -lz -o build/capture-trace
mkdir -p "$dir"
rom=$PWD/local/$edition.32x
# MODE=885850 sends the title entry of the JU mode table to another handler. Synthetic entry, build/ only.
if [ -n "${MODE:-}" ]; then
    [ "$edition" = ju ] || { echo "MODE supports ju only" >&2; exit 2; }
    python3 -c 'import sys; r=bytearray(open(sys.argv[1],"rb").read()); assert r[0x3278:0x327e]==bytes.fromhex("4ef900883712"); r[0x327a:0x327e]=int(sys.argv[2],16).to_bytes(4,"big"); open(sys.argv[3],"wb").write(r)' "$rom" "$MODE" "$dir/mode.32x"
    rom=$PWD/$dir/mode.32x
fi
# SONG="frame number" plays one song alone: the game's own sound requests return at once in a private ROM copy.
if [ -n "${SONG:-}" ]; then
    python3 -c 'import sys; r=bytearray(open(sys.argv[1],"rb").read()); assert r[0x76e76:0x76e7c]==bytes.fromhex("33fc010000a1"); r[0x76e76:0x76e78]=bytes.fromhex("4e75"); open(sys.argv[2],"wb").write(r)' "$rom" "$dir/song.32x"
    rom=$PWD/$dir/song.32x
fi
(cd "$dir" && DYLD_LIBRARY_PATH="$OLDPWD/build/pico-trace" "$OLDPWD/build/capture-trace" "$rom" "$route" "$frames")
