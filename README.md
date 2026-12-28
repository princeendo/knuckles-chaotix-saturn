# Knuckles’ Chaotix on Sega Saturn

Feasibility study for a native SH-2 port on a stock 2 MiB Saturn. The only Saturn executable so far is a synthetic pad and VBlank diagnostic. Gameplay runs in a private host reference.

Start with [results and compatibility](research_log.md), [memory](docs/memory.md) and [next steps](TASKS.md).

## Requirements

| Task | Needs |
|---|---|
| `make test` | Python 3.9 or later and make. No game, compiler or firmware. |
| `make inventory` | Your own ZIPs of the 32X game |
| `make replay` | Both editions, Git, a C compiler, zlib and an Apple Silicon Mac. `tools/replay.sh` currently builds for that platform only. |
| `make diagnostic` | [Janus 0.1.0](#install-janus), CMake 3.21 or later and Ninja. Tested only with the macOS universal Janus package. |
| `make smoke` | The diagnostic requirements, `shasum` and a Saturn BIOS |
| `make mednafen` | The diagnostic requirements, Mednafen and its Saturn firmware in `~/.mednafen/firmware` |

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

## Files and license

Keep all media, captures, firmware, extracted files and binaries in local/ or build/. No distribution license has been selected. See [dependencies](docs/dependencies.md).
