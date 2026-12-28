# Tool provenance

The workspace started with only .git and no prior tests, license or review rules. The read-only engineering reference was princeendo/sor_collection_saturn at bd589ae22aa1223d64b38dc30d6b8992dc4b10a8. See its tests/c/test_replay.c, tools/pack/spak.py, src/common/sat_spak.c, tools/saturn/exec_gate.py, saturn/diagnostic and docs/hardware_acceptance.md. Adopt paired tests, separate host and target code, isolated profiles and evidence gates. No game addresses, assets, memory estimates or source files imported.

The shared README, sources.lock and study/stage/README.md informed the bank and transition checks. Our sources.lock records the four verified shared checkouts. Run `sh tools/updates.sh` for isolated upstream screening in build/updates. The first screen found these HEADs.

| Project | License | Result |
|---|---|---|
| console-decomp | BSD-3-Clause | Unchanged. mdref lacks the complete 32X. |
| arcade-decomp | BSD-3-Clause | c890df49aaffac1f89a4d34c2cca861efcc7080e. Python compilation check on m68000 and z80. Standalone structure test requires game_profile. No paired 32X frontend established. |
| saturn-chevoz | GPL-2.0 family | a9ed3799c68ecf64fd5ca87855269d810b3b36af. Headless source present. |
| saturn-fullset | MIT plus third-party notices | 26c4fbbdf7c87c7412dbade0202ad47e3f376897. SDK and tools present. |

These are source checks only. Updated SDK and emulator HEADs have no runtime qualification. No in-place upgrades.

Docker was unavailable for the reference project's Yaul recipe. Use the packaged Janus 0.1.0 from the [saturn-fullset v0.1.0 release](https://github.com/cheviman/saturn-fullset/releases/tag/v0.1.0), commit d3f51c13cfe2ce6c35e57ac0b7e4f862d1e4cb05 (macOS universal archive SHA-256 b7b660d6653fb291ed34ff8658450a8df6fbadb5a0c16b853660a5573e3dbfe6). See its MANIFEST.json, LICENSES.md and share/janus/licenses. GCC 14.3.0 with runtime exception, binutils 2.44, picolibc 1.8.12, MIT Janus with third-party components. Bundled Chevoz 9c0e5bd551cc is GPL-2.0-or-later and runs externally.

Host only, unmodified libretro/PicoDrive dbdec263599e9aed2a845899ee7e2c32ee74ef0c with revision-pinned submodules. Review build/pico/COPYING and bundled CPU, codec and libretro notices before any reuse. Noncommercial restrictions apply. No emulator code is linked into the diagnostic. No commercial downloads.

## Versions behind the recorded results

Python 3.9.6, GNU Make 3.81, Apple Clang 17, CMake 4.5.2, Ninja 1.13.2, Mednafen 1.32.1 and the Janus 0.1.0 macOS universal package, on Apple Silicon.
