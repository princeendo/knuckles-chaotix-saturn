#!/bin/sh
set -eu
J=${JANUS_ROOT:?Set JANUS_ROOT to the absolute path of an extracted Janus package}
export PATH="$J/bin:$PATH"
cmake -S saturn/diagnostic -B build/saturn -G Ninja -DCMAKE_BUILD_TYPE=Release --toolchain "$J/share/janus/cmake/sh2eb-elf.cmake"
cmake --build build/saturn
sh2eb-elf-size -A build/saturn/probe.elf >build/saturn/sections.txt
python3 tools/ledger.py
sh2eb-elf-nm build/saturn/probe.elf > build/saturn/symbols.txt
if [ "${1:-}" = test ]; then
    for frame in 950 1100 1200; do
        input=""; if [ "$frame" -gt 1000 ]; then input="--input tests/start.json"; fi
        chevoz_headless build/saturn/probe.cue "$frame" "${BIOS:-$HOME/.mednafen/firmware/sega_101.bin}" --cart none $input --png "build/$frame.png"
    done
    shasum -a 256 -c tests/screens.sha256
fi
