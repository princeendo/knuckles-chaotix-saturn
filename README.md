# Knuckles’ Chaotix on Sega Saturn

Feasibility study for a native SH-2 port on a stock 2 MiB Saturn. The only Saturn executable so far is a synthetic pad and VBlank diagnostic. Gameplay runs in a private host reference.

Start with [results and compatibility](research_log.md), [memory](docs/memory.md) and [next steps](TASKS.md).

## Reproduce on Apple Silicon

Run from the repository root. The synthetic suite uses Python 3.9.6 and GNU Make 3.81. No game, compiler or firmware is needed for that suite.

```sh
make test
make inventory ROMS="$HOME/Downloads/kc32x"
make replay
shasum -a 256 -c tests/replay.sha256
```

The private replay target expects both supplied ZIPs. For a single edition, run inventory then `sh tools/replay.sh ju` or `sh tools/replay.sh eu`. Git downloads PicoDrive and its pinned submodules on first use. Apple Clang 17 builds the libretro core and frontend with system zlib. Output under build/ is replaced on rerun. Each trace has zero-based frames, hexadecimal P1 masks and CRC32s. Empty state columns between samples are intentional. To review every 120th frame locally, run `uv run --no-project --with pillow==13.0.0 --python 3.12 tools/sheet.py build/ju-a` and open the resulting sheet.png.

## Saturn

Use Janus 0.1.0 macOS universal. By default the scripts read the package in the sibling sor_collection_saturn/build/sdk-compare/janus directory. Set JANUS_ROOT to another absolute extracted package root if needed. SATURN_TOOLS defaults to ~/Documents/ChatGPT/saturn-development-tools. Its .venv/bin provides CMake 4.5.2 and Ninja 1.13.2, also usable via PATH.

```sh
make diagnostic
make smoke
make mednafen
```

Diagnostic builds build/saturn/probe.cue, the ISO, ELF, map, sections and symbols. Smoke also checks three headless Chevoz frames against the reviewed hashes using ~/.mednafen/firmware/sega_101.bin (override BIOS). Mednafen 1.32.1 uses the normal local firmware folder through a fresh private profile, opens a window for 24 seconds with sound off and reads the VBlank counter from an autosave. Timing depends on host speed. Inspect run.log if it fails.

Keep all media, captures, firmware, extracted files and binaries in local/ or build/. No distribution license has been selected. See [dependencies](docs/dependencies.md).
