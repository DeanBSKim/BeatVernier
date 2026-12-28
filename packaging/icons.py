"""Pack the app's original bunny sprite into Windows resources and a macOS icon set."""
from pathlib import Path
import re, struct, zlib, sys

root = Path(__file__).resolve().parents[1]
out = Path(sys.argv[1])
out.mkdir(parents=True, exist_ok=True)
sprite = (root/'ui/Sprites.h').read_text().split('bunnyIdle{{')[1].split('}}')[0]
pixels = [int(d,16) for pair in re.findall(r'0x(..)', sprite) for d in pair]
assert len(pixels)==1024
colors = [bytes.fromhex(c) for c in ['15171c','0e1014','f4f6f9','dfe3ea','5cb8f2','4ad89d']]
def raster(n):
    return [colors[pixels[y*32//n*32+x*32//n]] for y in range(n) for x in range(n)]
def dib(n,icon):
    data = b''.join(c[::-1]+(b'\xff' if icon else b'') for c in raster(n))
    header = struct.pack('<IiiHH6I',40,n,n*(1+icon),1,32 if icon else 24,0,len(data),0,0,0,0)
    rows = n*(4 if icon else 3)
    return header+b''.join(data[i:i+rows] for i in range(len(data)-rows,-1,-rows)) + bytes(n*n//8 if icon else 0)
bmp = dib(96,False)
(out/'bunny.bmp').write_bytes(struct.pack('<2sIII',b'BM',14+len(bmp),0,54)+bmp)
images = [(n,dib(n,True)) for n in (32,64)]
header = struct.pack('<HHH',0,1,len(images))
offset = 6+16*len(images)
for n,data in images:
    header += struct.pack('<BBBBHHII',n,n,0,0,1,32,len(data),offset)
    offset += len(data)
(out/'bunny.ico').write_bytes(header+b''.join(d for n,d in images))
if sys.platform=='darwin':
    def chunk(tag,data):
        return struct.pack('>I',len(data))+tag+data+struct.pack('>I',zlib.crc32(tag+data))
    icons = out/'bunny.iconset'
    icons.mkdir(exist_ok=True)
    for base in (16,32,128,256,512):
        for scale in (1,2):
            n = base*scale
            img = b''.join(raster(n))
            rows = b''.join(b'\0'+img[i:i+3*n] for i in range(0,len(img),3*n))
            png = b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',n,n,8,2,0,0,0))
            png += chunk(b'IDAT',zlib.compress(rows))+chunk(b'IEND',b'')
            (icons/f"icon_{base}x{base}{'@2x' if scale==2 else ''}.png").write_bytes(png)
