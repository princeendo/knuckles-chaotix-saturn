#!/bin/sh
set -eu
mkdir -p build
if [ ! -d build/pico ]; then
    git clone https://github.com/libretro/picodrive build/pico
fi
rev=dbdec263599e9aed2a845899ee7e2c32ee74ef0c
(cd build/pico && git checkout --detach "$rev" && git submodule update --init --recursive && make -j8 -f Makefile.libretro platform=osx ARCH=aarch64)
cc -O2 -Ibuild/pico/platform/libretro/libretro-common/include tools/capture.c build/pico/picodrive_libretro.dylib -lz -o build/capture
for edition in "$@"; do
    case "$edition" in ju|eu) ;; *) exit 2 ;; esac
    python3 -c 'from tools.catalog import identify; import sys, pathlib; e=sys.argv[1]; sys.exit(identify(pathlib.Path("local/"+e+".32x").read_bytes()) != e)' "$edition"
    for pass in a b; do
        dir="build/${PREFIX:-}$edition-$pass"
        mkdir -p "$dir"
        (cd "$dir" && DYLD_LIBRARY_PATH=../pico ../capture "$PWD/../../local/$edition.32x" "../../tests/${ROUTE:-route.txt}" 2520)
    done
    python3 tools/compare.py "build/${PREFIX:-}$edition-a/trace.csv" "build/${PREFIX:-}$edition-b/trace.csv"
done
