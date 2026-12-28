import hashlib
import sys
import zipfile
from pathlib import Path

KNOWN = {
    b'5': ('ju', '70e1a92a982f2684be3bc315267e545fb9c530d533fd62b6d38bb625541ed957'),
    b'A': ('eu', '569decc257fd8fab95b60be581f52b4b10d3584db941657e6d707b37629d38fe'),
}

def identify(data):
    if len(data) != 3145728 or data[256:272].strip() != b'SEGA 32X':
        raise ValueError('Expected 3 MiB SEGA 32X')
    region = bytes(data[496:512]).strip()
    if region not in KNOWN:
        raise ValueError('Unknown region')
    name, digest = KNOWN[region]
    if hashlib.sha256(data).hexdigest() != digest:
        raise ValueError('Unexpected revision or damaged input')
    return name

if __name__ == '__main__':
    Path('local').mkdir(exist_ok=True)
    found = set()
    for archive in Path(sys.argv[1]).glob('*.zip'):
        with zipfile.ZipFile(archive) as z:
            for member in z.infolist():
                if member.filename.lower().endswith('.32x') and member.file_size == 3145728:
                    data = z.read(member)
                    name = identify(data)
                    Path(f'local/{name}.32x').write_bytes(data)
                    found.add(name)
                    print(name, len(data), data[496:512].strip(), hashlib.sha256(data).hexdigest())
    if not found:
        sys.exit('No matching 32X images')
