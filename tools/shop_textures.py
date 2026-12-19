"""Generate original seamless shop materials as BGRA DDS with full mip chains."""
import math
from pathlib import Path
import random
import struct

PALETTE = {
    'oak': (150, 100, 58), 'beam': (89, 56, 35), 'slate': (65, 78, 89),
    'glass': (85, 117, 124), 'paint': (34, 96, 93), 'brass': (209, 157, 71),
    'plaster': (210, 184, 142), 'stone': (115, 108, 99),
}


def sample(name, x, y, rng):
    if name == 'surface_n':
        return (128, 128, 255, 75)
    level = rng.uniform(-0.075, 0.075)
    if name in ('oak', 'beam', 'paint'):
        grain = y + 1.4*math.sin(x*math.pi/32) + 0.5*math.sin((y+x)*math.pi/16)
        level += 0.085*math.sin(grain*2.7) + 0.06*math.cos(grain*0.52)
        if y%16 == 0:
            level -= 0.38
        elif y%16 == 1:
            level += 0.12
    if name in ('slate', 'stone'):
        row = y//16
        col = (x + (row%2)*16)%32
        if not col or not y%16:
            level -= 0.43
        elif col == 1 or y%16 == 1:
            level += 0.2
        level += math.cos(row*3 + ((x + (row%2)*16)%128)//32)*0.09
    if name == 'glass':
        level += 0.14*math.cos((x+y)*math.pi/32)
    return tuple(max(0, min(255, round(v*(1 + level)))) for v in PALETTE[name]) + (255,)


def generate(directory):
    directory = Path(directory)
    directory.mkdir(parents=True, exist_ok=True)
    for name in [*PALETTE, 'surface_n']:
        rng = random.Random(name)
        n = 128
        pixels = [sample(name, i%n, i//n, rng) for i in range(n*n)]
        header = [124, 0x2100F, n, n, n*4, 0, 8] + [0]*11
        header += [32, 0x41, 0, 32, 0xff0000, 0xff00, 0xff, 0xff000000, 0x401008, 0, 0, 0, 0]
        with (directory / (name+'.dds')).open('wb') as out:
            out.write(struct.pack('<4s31I',b'DDS ', *header))
            while n:
                out.write(bytes(c for r,g,b,a in pixels for c in (b,g,r,a)))
                if n == 1:
                    break
                pixels = [tuple(sum(pixels[i+j][c] for j in (0,1,n,n+1))//4 for c in range(4))
                          for i in range(n*n) if i%n%2 == 0 and i//n%2 == 0]
                n //= 2


if __name__ == '__main__':
    import sys
    generate(sys.argv[1])
