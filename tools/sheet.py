from pathlib import Path
from PIL import Image
import sys
root = Path(sys.argv[1])
files = sorted(root.glob('*.rgb'))
sheet = Image.new('RGB', (640,112*((len(files)+3)//4)))
for i, path in enumerate(files):
    with path.open('rb') as stream:
        size = tuple(map(int, stream.readline().split()))
        im = Image.frombytes('RGB', size, stream.read(), 'raw', 'BGR;16')
        sheet.paste(im.resize((160,112)),(160*(i%4),112*(i//4)))
sheet.save(root/'sheet.png')
