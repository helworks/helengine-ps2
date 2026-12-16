"""Local controlled PS2 route probe for the Demo Disc."""
import argparse
import os
from pathlib import Path
import re
from time import perf_counter
from ps2session import cold, digest, require
from presentation import Presentation, image

BASE = Path(os.environ['HELWORKS_PS2_BASE']).parent
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('out')
parser.add_argument('--disc',type=Path,default=BASE/'iteration/native/00/game.iso')
parser.add_argument('--normal',action='store_true')
parser.add_argument('--scan',action='store_true')
parser.add_argument('--route',nargs='+',default=['360','400','430','435:cross','450','455:cross','480','520','540'])
args = parser.parse_args()
require(args.out.isalnum(),'invalid name')
output = Path(os.environ['HELWORKS_SWEET_TEMP'])/args.out
start = perf_counter()
with cold(args.disc.resolve(),digest(args.disc),output,preview=not args.normal) as g:
    print('frozen',g.pid,g.cpu,round(perf_counter()-start,3),flush=True)
    view = Presentation(g.pid)
    try:
        view.place(0)
        print('game',view.window[1:],flush=True)
        for segment in args.route:
            frame,_,button=segment.partition(':')
            g.input([button] if button else [])
            g.step(int(frame)-g.frame)
            g.status()
            rgb = view.rgb()
            pixels = image(*rgb,output/f'{frame}.png')
            require(view.rgb()==rgb,'unstable pixels')
            print(g.frame,round(perf_counter()-start,3),pixels['rgb'][:9],flush=True)
        print(str(g.registers())[:300],flush=True)
        print('RAM',g.read(0,32).hex(),flush=True)
        if args.scan:
            ram=g.read(0,32*1024**2)
            for m in re.finditer(rb'(REV 1  GAIN|RESULT |CODE ITERATION)',ram):
                print(hex(m.start()+0),ram[m.start():m.start()+38])
    finally:
        view.close()
