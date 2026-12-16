"""Record the reviewed PS2 Demo Disc route from four genuine cold boots."""
import argparse
from time import sleep
from datetime import datetime, timezone
from functools import partial
import os
from pathlib import Path
import re
import sys

from ps2session import cold, digest, require, HOST, MCP
from presentation import Presentation, image
from witness import Witness, function, MENU, SCENE, PRESENT
from code_server import collect, media
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'proof'))
from events import Log, LABELS, encode

ROOT = Path(os.environ['HELWORKS_PS2_BASE']).parent
PAIR = ROOT/'iteration/native'
INPUTS = [['cross'] if 731<=n<=735 or 751<=n<=755 else [] for n in range(1,841)]


def capture_this(objects,label,guest,phase,registers):
    """Retain the object passed to the actual EE update function."""
    objects[phase] = registers['cpu.a0'] & 0xffffffff
    print(label,guest.frame,phase,hex(objects[phase]),flush=True)


def run(root,manifest,label,probe,live=None):
    """Observe the actual executable, scene and displayed output without touching the desktop."""
    inputs = manifest['inputs']
    version = label[0]
    gain = 3 if version=='A' else 5
    full = PAIR/('00' if version=='A' else '01')/'helengine_ps2.elf'
    expected = manifest['contentSha256' if version=='A' else 'contentBSha256']
    code = {k:function(full,sym) for k,sym in [('menu',MENU),('scene',SCENE),('present',PRESENT)]}
    out = root/label
    with cold(media(PAIR)[version],expected,out,preview=probe) as g:
        log = Log(root,manifest,label)
        objects = {}
        witness = Witness(g,log,partial(capture_this,objects,label,g))
        view = Presentation(g.pid)
        frames = out/'frames'
        frames.mkdir()
        try:
            view.place(0)
            for frame,buttons in enumerate(inputs,1):
                if frame==705:
                    witness.arm('menu',*code['menu'])
                if frame==758:
                    witness.close()
                    witness.arm('scene',*code['scene'])
                if frame==1 or inputs[frame-2]!=buttons:
                    g.input(buttons)
                witness.step()
                # EE is frozen before the asynchronous GS presentation can reach the window.
                sleep(0.035)
                rgb = view.rgb(code=True)
                for _ in range(5):
                    sleep(0.018)
                    following = view.rgb(code=True)
                    if following==rgb:
                        break
                    rgb = following
                else:
                    raise ValueError('unstable PS2 presentation')
                pic = image(*rgb,frames/f'{frame:04d}.png')
                log.step(frame,buttons,pic['png'])
                if frame in (715,728):
                    elapsed = witness.u32(objects['menu']+8)+448
                    print(frame,'elapsed',witness.elapsed(elapsed),flush=True)
                if frame in (815,len(inputs)):
                    scene = objects['scene']
                    require(witness.u32(scene+40)==6,'wrong scenario')
                    tick = witness.counter('scene',witness.u32(scene+68)+4)
                    print(frame,'tick',tick,witness.hud(scene),flush=True)
            witness.close()
            require(view.rgb(code=True)==rgb and g.status()['frame']==len(inputs)+g.first_frame,'unstable endpoint')
            address,active = code['present']
            require(witness.read(address,len(active))==active,'wrong arithmetic in guest')
            address,raw = witness.result(scene)
            value = int(raw[7:-1])
            require(witness.hud(scene)==(f'REV 1  GAIN {gain}',f'RESULT {value}'),'wrong code HUD')
            log.finish(g.frame,value,tick*gain+1,address,raw)
            if live:
                live.finish(g,label,log)
        finally:
            view.close()


if __name__=='__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('run')
    parser.add_argument('--probe',action='store_true')
    args = parser.parse_args()
    require(re.fullmatch('[a-z0-9-]+',args.run),'invalid name')
    root = (Path(os.environ['HELWORKS_SWEET_TEMP'])/args.run if args.probe else ROOT/'proof')
    root.mkdir()
    digests = [digest(media(PAIR)[k]) for k in 'AB']
    require(digests[0]!=digests[1],'same executable')
    manifest = dict(runId=args.run,recordedUtc=datetime.now(timezone.utc).isoformat().replace('+00:00','Z'),
                    emulatorSha256=HOST,serverSha256=MCP,contentSha256=digests[0],
                    contentBSha256=digests[1],fps=60,inputs=INPUTS,firstFrame=0)
    (root/'manifest.json').write_bytes(encode(manifest))
    if args.probe:
        run(root,manifest,LABELS[0],True)
    else:
        collect(root,manifest,PAIR)
