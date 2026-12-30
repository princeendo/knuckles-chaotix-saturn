"""Build a Saturn test disc for one region, run it, and return the program's big-endian `result` struct."""
import os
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
