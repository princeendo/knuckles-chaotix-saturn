# Knuckles’ Chaotix on Sega Saturn

Native SH-2 port for a stock 2 MiB Saturn, in an early state. One solo stage without enemies can be played, from the opening to the point where the partner joins. Its movement, animation, rings and sound timing match the original in replays. The stage and the movement self-test work on one physical Saturn, by the owner's report.

Start with [results and compatibility](research_log.md) and [next steps](TASKS.md). Details are in [contents](docs/contents.md), [state](docs/state.md), [composition](docs/composition.md), [playable stage](docs/stage.md), [movement](docs/motion.md), [packs](docs/pack.md), [audio](docs/audio.md) and [memory](docs/memory.md).

## Requirements

| Task | Needs |
|---|---|
| `make test` | Python 3.10 or later, make and a C compiler. No game or firmware. |
| `make inventory` | Your own ZIPs of the 32X game |
| `make contents` | The inventory requirements. Counts stages and objects in the Japan/USA edition |
| `make replay` | Both editions, Git, a C compiler, zlib and an Apple Silicon Mac. `tools/replay.sh` currently builds for that platform only. |
| `make diagnostic` | [Janus 0.1.0](#install-janus), CMake 3.21 or later and Ninja. Tested only with the macOS universal Janus package. |
| `make smoke` | The diagnostic requirements, `shasum` and a Saturn BIOS |
| `make mednafen` | The diagnostic requirements, Mednafen and its Saturn firmware in `~/.mednafen/firmware` |
| `make captures` | The replay requirements. Builds a traced copy of the emulator and writes private captures |
| `make slice` | `make captures` and the Mednafen requirements |
| `make scene` | The replay and Mednafen requirements. Captures and draws private game frames |
| `make music` | The replay requirements. Records every song and sound effect, about 350 MB, private |
| `make song` | `make music`, the Mednafen requirements and [uv](https://docs.astral.sh/uv/), which fetches numpy. Private |
| `make stage` | `make captures`, `make music` and the requirements of `make song`. Private |
| `make play` | The requirements of `make stage`, and the private recordings and lists that [engine](docs/engine.md) and [porting](docs/porting.md) describe. Private |
| `make crosscheck` | The `make stage` requirements without Janus, MAME 0.289, and your own `32x_g_bios.bin`, `32x_m_bios.bin` and `32x_s_bios.bin` in `local/mame/32x` |
| `make audio`, `make bench` | The Mednafen requirements. Synthetic data only |

Tools are found through `PATH`. Exact versions used for the recorded results are in the [research log](research_log.md) and [dependencies](docs/dependencies.md).

## Configuration

Set these in the environment, or pass them on the make command line.

| Variable | Default | Purpose |
|---|---|---|
| `ROMS` | `~/Downloads/kc32x` | Directory holding the game ZIPs |
| `JANUS_ROOT` | None, required for Saturn builds | Absolute path of the extracted Janus package, the directory containing `bin/` and `share/` |
| `BIOS` | `~/.mednafen/firmware/sega_101.bin` | Saturn BIOS used by `make smoke` |

## Host replay

Run from the repository root.

```sh
make test
make inventory ROMS=/path/to/roms
make replay ROMS=/path/to/roms
shasum -a 256 -c tests/replay.sha256
```

Inventory reads every ZIP in `ROMS`, checks each 3 MiB `.32x` image against the fingerprints in `tools/catalog.py` and copies matches to `local/`. The source ZIPs are not modified. File names do not matter. Two editions are recognized: Japan/USA (`ju`) and Europe (`eu`).

`make replay` expects both editions. For one edition, run inventory then `sh tools/replay.sh ju` or `sh tools/replay.sh eu`. The first replay downloads PicoDrive and its pinned submodules into `build/`. Output under `build/` is replaced on rerun.

Each trace has zero-based frames, hexadecimal P1 masks and CRC32s. Empty state columns between samples are intentional. To review every 120th frame, install [uv](https://docs.astral.sh/uv/), run `uv run --no-project --with pillow==13.0.0 --python 3.12 tools/sheet.py build/ju-a` and open the resulting `sheet.png`.

## Saturn

### Install Janus

Janus is the Saturn SDK from [cheviman/saturn-fullset](https://github.com/cheviman/saturn-fullset). Use the [v0.1.0 release](https://github.com/cheviman/saturn-fullset/releases/tag/v0.1.0), which this project pins. The macOS package is a 168 MB download.

```sh
mkdir -p local
curl -fL -o local/janus.tar.xz https://github.com/cheviman/saturn-fullset/releases/download/v0.1.0/janus-0.1.0-macos-universal.tar.xz
echo "b7b660d6653fb291ed34ff8658450a8df6fbadb5a0c16b853660a5573e3dbfe6  local/janus.tar.xz" | shasum -a 256 -c &&
  tar -xJf local/janus.tar.xz -C local
export JANUS_ROOT="$PWD/local/janus-0.1.0-macos-universal"
```

The release also has Linux and Windows packages, untested here. See its [getting started guide](https://github.com/cheviman/saturn-fullset/blob/v0.1.0/sdk/GETTING_STARTED.md) for those, and for the macOS quarantine step if you download with a browser.

### Build and check

```sh
make diagnostic
make smoke
make mednafen
```

- `make diagnostic` builds `build/saturn/probe.cue`, the ISO, ELF, map, sections and symbols.
- `make smoke` builds the diagnostic, then checks three headless Chevoz frames against the reviewed hashes. Chevoz comes with Janus.
- `make mednafen` builds the diagnostic, then opens a Mednafen window for 24 seconds with sound off and reads the VBlank counter from an autosave. It uses a fresh private profile. Timing depends on host speed. Inspect `run.log` if it fails.

- `make slice` replays captured movement on the master SH-2 in Chevoz and Mednafen, NTSC and PAL, and fails on any difference.
- `make audio` streams synthetic tones while files load, records both emulators and fails on any gap. It plays nothing on your speakers.
- `make scene` draws captured stage frames with VDP2 and VDP1, and fails if a picture differs from the original by more than 128 pixels or VDP2 lacks a read.
- `make song` converts all 41 songs and 68 effects to sampled instruments, plays them in Chevoz and Mednafen, and fails if one differs too much from its recording. Allow 45 minutes. The disc is `build/song-ntsc/song.cue`: left and right choose a song, up and down an effect, A plays it.
- `make stage` builds the playable stage, replays five recordings in Chevoz and Mednafen, NTSC and PAL, and fails if movement, rings, sound timing or a picture differs. Allow 20 minutes. The disc is `build/stage-ntsc/stage.cue`: the D-pad moves, A, B and C are the original's buttons with C to jump, Start pauses.
- `make play` builds all stages of zones 0 to 5 and the World Entrance, run by the original's own translated code from title card to results, with two pads, songs and effects. It compares a run with made-up buttons with the host in both emulators. Allow 15 minutes. The disc is `build/play-any/play.cue`. Start pauses, L, R and Start together show a report.
- `make crosscheck` plays the recordings in MAME and checks movement, rings and sound requests against that second emulator.
- `make bench` times VDP1, VDP2 and software drawing.

The last three open Mednafen windows and need the firmware names `sega_101.bin` (NTSC) and `mpr-17933.bin` (PAL).

## Files and license

Keep all media, captures, firmware, extracted files and binaries in local/ or build/. No distribution license has been selected. See [dependencies](docs/dependencies.md).
