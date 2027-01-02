"""Build a Saturn test disc for one region, run it, and return the program's big-endian `result` struct."""
import os
import re
import struct
import subprocess
from pathlib import Path
from check_state import high_ram, symbol
from ledger import ledger
from mednafen import run

REGIONS = {'ntsc': ('JTU', 'sega_101.bin', 'jp'), 'pal': ('E', 'mpr-17933.bin', 'eu'),
           'any': ('JTUBKAEL', None, None)}         # for a console, built only

def tools():
    janus = Path(os.environ['JANUS_ROOT'])
    return janus, dict(os.environ, PATH=f'{janus}/bin:' + os.environ['PATH'])

def build(name, region, **defines):
    """saturn/<name> to build/<name>-<region>, with the RAM and stack gate."""
    janus, env = tools()
    d = Path(f'build/{name}-{region}')
    subprocess.run(['cmake', '-S', f'saturn/{name}', '-B', d, '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release', '-Wno-dev',
                    f'-DAREAS={REGIONS[region][0]}', *(f'-D{k}={Path(v).resolve()}' for k, v in defines.items()),
                    '--toolchain', janus/'share/janus/cmake/sh2eb-elf.cmake'], env=env, check=True, stdout=subprocess.DEVNULL)
    subprocess.run(['cmake', '--build', d], env=env, check=True, stdout=subprocess.DEVNULL)
    ledger((d/f'{name}.map').read_text())
    with (d/'symbols.txt').open('w') as f:
        subprocess.run(['sh2eb-elf-nm', d/f'{name}.elf'], env=env, check=True, stdout=f)
    return d

def image(d, name):
    """The program for swap_run of saturn/common/swap.h, without its long runs of zeros."""
    data, start = (d/f'{name}.bin').read_bytes(), symbol('start', d/'symbols.txt') + 0x6000000
    data += bytes(-len(data) % 4)
    out, at, runs = struct.pack('>2I', start, len(data)), 0, [*re.finditer(rb'(?:\0{4}){64,}', data)]
    for a, b in [(m.start() + 3 & ~3, m.end() & ~3) for m in runs] + [(len(data), len(data))]:
        if a > at: out += struct.pack('>2I', start + at, a - at) + data[at:a]
        at = b
    return out + bytes(8)

def chevoz(d, name, frames, *options):
    """NTSC only: chevoz_headless 0.1.0 runs every disc as NTSC. The program mirrors result to VDP2 VRAM 0x7F000."""
    with (d/'chevoz.log').open('w') as f:
        subprocess.run(['chevoz_headless', d/f'{name}.cue', str(frames), Path.home()/'.mednafen/firmware'/REGIONS['ntsc'][1],
                        '--cart', 'none', '--dump', d/'dump', *options], env=tools()[1], check=True, stdout=f, stderr=f)
    return (d/'dump/vdp2-vram.bin').read_bytes()[0x7F000:]

def mednafen(d, name, region, layout, seconds, *options):
    ram = high_ram(run(str(d/f'{name}.cue'), seconds,
                       ['-ss.region_autodetect', '0', '-ss.region_default', REGIONS[region][2], *options]))
    words = struct.unpack_from(f'<{struct.calcsize(layout)//2}H', ram, symbol('result', d/'symbols.txt'))
    return struct.pack(f'>{len(words)}H', *words)
