"""Run from repository root after tools/play.py. Reuse private assets locally."""
import os
from pathlib import Path
import shutil
import struct
import sys
import zipfile
import zlib

root = Path.cwd()
src = Path(__file__).resolve().parent
base = root/'build/play'
compare = '--compare' in sys.argv
actors = compare or '--actors' in sys.argv
foreground = actors or '--foreground' in sys.argv
lab = root/'build'/('daylight-both' if foreground else 'daylight')
bundle = 'botanic-both.zip' if foreground else 'botanic-live.zip'
if actors:
    lab = root/'build/daylight-actors'
    bundle = 'botanic-actors.zip'
if compare:
    lab = root/'build/daylight-compare'
    bundle = 'botanic-compare.zip'
out = lab/'build/play'
out.mkdir(parents=True, exist_ok=True)
sys.path.insert(0, str(root/'tools'))
import play

raw = (base/'media/PLAY.PAK').read_bytes()
magic, count, sectors, crc = struct.unpack_from('>4s3I', raw)
if (magic != b'KCP1' or sectors*2048 != len(raw) or
        zlib.crc32(raw[:12]+raw[16:2048]) != crc):
    raise ValueError('invalid playable pack')
items = {}
for i in range(count):
    key, sector, size, crc = struct.unpack_from('>4s3I', raw, 16+i*16)
    data = raw[sector*2048:sector*2048+size]
    if len(data) != size or zlib.crc32(data) != crc:
        raise ValueError(key)
    if key != b'TEST' and not key.startswith(b'B_'):
        items[key.decode()] = data

os.chdir(lab)
for folder in ('saturn/play', 'saturn/common', 'saturn/engine'):
    shutil.copytree(root/folder, folder, dirs_exist_ok=True)
for path in ('tools', 'local/ju.32x', 'build/m68c_check'):
    p = Path(path)
    p.parent.mkdir(exist_ok=True)
    if not p.is_symlink():
        p.symlink_to(root/path)
for name in ['code.c'] + [f'code-{i}.c' for i in range(6)]:
    shutil.copyfile(base/name, out/name)


def patch(file, old, new):
    p = Path(file)
    s = p.read_text()
    if s.count(old) != 1:
        raise ValueError(f'check hook {old} in {file}')
    p.write_text(s.replace(old, new))


picture = 'saturn/engine/picture.c'
main = 'saturn/play/main.c'
shutil.copy(src/'light.h', 'saturn/engine')
shutil.copy(src/'clock.h', 'saturn/play')
patch(picture, '(n >> 13 & 3);', '(n >> 13 & 3) | (plane ? 4 : 0);')
patch(picture, 'void video_put(', '#include "light.h"\n\nvoid video_put(')
patch(picture, 'COLOURS[at >> 1] = colour(value);', '''{
        unsigned i = at >> 1;
        u16 c = colour(value);
        COLOURS[i] = c;
        if (daylight_base[i] != c) {
            daylight_base[i] = c;
            COLOURS[64+i] = daylight_colour(c);
        }
    }''')
patch(picture, 'shown[i] = 0;', 'shown[i] = 0;\n    for (int i=0; i<64; ++i) COLOURS[64+i] = daylight_colour(daylight_base[i]);')
patch(main, 'static int leaving(', '#include "clock.h"\n\nstatic int leaving(')
patch(main, '    picture_sprites();', '''    daylight_tick(!loading && handler == PLAY && !game_ram[0xdff3]);
    picture_sprites();''')
patch(main, '    last = fields;', '    last = fields;\n    daylight_flush();')
if foreground:
    patch(picture, '#include "light.h"', '#define LIGHT_FOREGROUND\n#include "light.h"')
title = 'KC TWILIGHT' if foreground else 'KC DAYLIGHT'
if actors:
    title = 'KC AFTERGLOW'
    shutil.copy(src/'actors.h', 'saturn/engine')
    light = 'saturn/engine/light.h'
    patch(light, 'void daylight_set(', '#include "actors.h"\n\nvoid daylight_set(')
    patch(light, 'daylight_phase = phase;', 'daylight_phase = phase;\n    actors_prepare(phase);')
    patch(light, 'if (!pending) return;', 'if (!pending) return;\n    actors_flush();')
    patch(picture, '0x100 | half << 7', 'sprite_bank(group) | half << 7')
    patch(picture, 'COLOURS[256 + i] = shown[i] = 0;',
          'COLOURS[512+i] = COLOURS[256 + i] = shown[i] = 0;')
    patch(picture, 'COLOURS[256 + i] = (shown[i] = mars[i]) & 0x7FFF;', """{
        COLOURS[256 + i] = (shown[i] = mars[i]) & 0x7FFF;
        COLOURS[512 + i] = actor_colour(mars[i]);
    }""")
if compare:
    title = 'KC LIGHTING'
    for file, header in ((main, 'clock.h'), (picture, 'light.h')):
        include = f'#include "{header}"'
        patch(file, include, '#define LIGHT_COMPARE\n' + include)
patch('saturn/play/CMakeLists.txt', '"KC PLAY"', f'"{title}"')
d = play.disc(items, 'any')
with zipfile.ZipFile(root/'build'/bundle, 'w', zipfile.ZIP_DEFLATED) as archive:
    for name in ('play.iso', 'play.cue'):
        archive.write(d/name, name)
if '--check' in sys.argv:
    passes = 2048
    log, crc = play.host(passes, 1)
    test = play.disc(items, 'ntsc', log)
    ok = play.live(d)
    data = play.chevoz(test, 'play', 5100)
    if not play.report('Chevoz', data, passes, crc)[0] or not ok:
        sys.exit(1)
