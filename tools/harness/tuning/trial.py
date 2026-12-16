"""One muted, cold Demo Disc observation inside the private PS2 launcher."""
import argparse
import hashlib
import os
from pathlib import Path
import shutil
import socket
import struct
import sys
from time import monotonic

from timing import PROFILES, decode, require

HERE = Path(__file__).resolve().parent
sys.path.insert(0,str(HERE.parent/'runtime'))
REPLAY = '304298efa594c019006e0d647d8f0d6e99b3aafb8f44343a4b63965e6ea846ba'
ORIGINAL = 'a454ecc4652c774e48a36a0d5d4ccfb01b9122df29bb852ab692a8a44eb02678'
HOST = '9ca22f2c5ec1bfaf53d99f422378b65cb3ef9064ff5aa5d4e4f09ccac90f109e'
SIDECAR = '3ef6a2ed96dfe79b13fcd4616aaa34d19f658c7c9b055b7dd0e0cdd9938f640b'
LOCK = '051728b4d4bdb640ec9b0bdb03dff4f19c8d43fb5d24baeffa02d16ac63587c8'
FRAMES = [340,380,400]
PROBE_FRAMES = [340,400,720]
COMMON = 340
PROBE_MANIFEST = '232b96f48d786a3ecc4438b60492ece91015e5bfe10604513501f36681c91c6a'


def digest(path):
    """<summary>Bind a file to its exact content without retaining the entire ISO in memory.</summary>"""
    with path.open('rb') as f:
        return hashlib.file_digest(f,'sha256').hexdigest()


def route(cpu):
    """<summary>Stop 80x EE launches at the common boundary to bound interpreter and trace costs.</summary>"""
    return [COMMON] if cpu==8000 else FRAMES


def install(home,source,target,expected):
    """<summary>Copy only into regular unlinked files under the launcher tmpfs.</summary>"""
    require(target.resolve()==target and target.is_relative_to(home/'ps2')
            and target.is_file() and target.stat().st_nlink==1,'unsafe staging path')
    require(digest(source)==expected,'source mismatch '+source.name)
    shutil.copyfile(source,target)
    require(digest(target)==expected,'staging mismatch '+target.name)


def stage(home,tuning):
    """<summary>Install the instrumented native host, sidecar and lock for exactly one launch.</summary>"""
    root=home/'ps2/frame-native-3'
    require(home==Path.home() and home.parent==Path(os.environ['HELWORKS_SWEET_TEMP'])
            and home.is_mount() and root.resolve()==root and os.environ['SDL_AUDIODRIVER']=='dummy'
            and [name for _,name in socket.if_nameindex()]==['lo']
            and digest(root/'pcsx2-qt')==ORIGINAL,'unverified launcher')
    host=tuning/'host'
    install(home,host/'pcsx2-qt',root/'pcsx2-qt',HOST)
    install(home,host/'emucap-pcsx2-build.json',root/'emucap-pcsx2-build.json',SIDECAR)
    install(home,host/'upstream.lock',root/'repo/adapters/pcsx2/upstream.lock',LOCK)


def keep(home,out):
    """<summary>Preserve native diagnostics and the optional raw GIF stream after managed stop.</summary>"""
    if not out.is_dir():
        return
    logs=[p for run in (home/'tmp').glob('emu-*') for p in run.rglob('pcsx2.log') if p.is_file()]
    for index,path in enumerate(logs):
        shutil.copyfile(path,out/('host.log' if index==0 else f'host{index}.log'))
    if (home/'gif.jsonl').is_file():
        shutil.copyfile(home/'gif.jsonl',out/'gif.jsonl')


def observe(guest,frames,probe):
    """<summary>Check the frozen process at each chosen frame and hash stable internal pixels.</summary>"""
    from presentation import Presentation, image
    start=monotonic()
    view=Presentation(guest.pid)
    observations=[]
    try:
        view.place(0)
        guest.input([])
        for frame in frames:
            guest.step(frame-guest.frame)
            status=guest.status()
            rgb=view.rgb()
            pixels=image(*rgb)
            require(view.rgb()==rgb,'unstable pixels')
            reading=dict(frame=frame,native=status['frame'],pixels=pixels,ee=guest.read(0,32).hex())
            if probe and frame==frames[-1]:
                data=guest.read(probe['ramOffset'],64)
                reading['probe']=dict(zip(probe['fieldsLE32'],struct.unpack('<16I',data),strict=True))
            observations.append(reading)
            print(frame,round(monotonic()-start,2),pixels['rgb'][:12],flush=True)
    finally:
        view.close()
    return observations


def probe_spec(tuning):
    """<summary>Pin the independent RAM probe and its signed-off native EE report layout.</summary>"""
    manifest=tuning/'ram/manifest.json'
    require(digest(manifest)==PROBE_MANIFEST,'unrecognized RAM probe manifest')
    spec=decode(manifest.read_bytes())
    require(spec['marker']=='PS2R256M' and len(set(spec['fieldsLE32']))==16
            and 0<=spec['ramOffset']<=32*1024**2-64 and spec['ramOffset']%4==0
            and spec['virtualAddress']==spec['ramOffset']
            and digest(tuning/'ram/package/game.iso')==spec['imageSha256'],'wrong RAM package')
    return spec


def main():
    """<summary>Collect exactly one non-ranking Demo Disc profile in its fixed evidence folder.</summary>"""
    from ps2session import cold, encode
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('name')
    cli.add_argument('profile',choices=PROFILES)
    cli.add_argument('ram',type=int,choices=[32,256])
    cli.add_argument('--pilot',nargs='+',type=int)
    cli.add_argument('--probe',action='store_true')
    args=cli.parse_args()
    require(args.name.isascii() and args.name.isalnum(),'invalid name')
    home=Path.home()
    tuning=Path(os.environ['HELWORKS_PS2_BASE']).parent/'tuning'
    out=tuning/'measurements'/args.name
    require(not out.exists(),'folder exists')
    stage(home,tuning)
    cpu,gpu=PROFILES[args.profile]
    os.environ.update(HELWORKS_PS2_CPU=str(cpu),HELWORKS_PS2_GPU=str(gpu),HELWORKS_PS2_RAM=str(args.ram),
                      HELWORKS_PS2_TRACE=str(home/'gif.jsonl'))
    iso=home/'ps2/r3/output/game.iso'
    expected=REPLAY
    probe=None
    if args.probe:
        require(args.profile=='stock' and digest(iso)==REPLAY,'RAM control requires the original launch setup')
        probe=probe_spec(tuning)
        expected=probe['imageSha256']
        install(home,tuning/'ram/package/game.iso',iso,expected)
    frames=args.pilot or (PROBE_FRAMES if args.probe else route(cpu))
    require(0<frames[0] and frames==sorted(set(frames)) and frames[-1]<=1000,'invalid pilot frames')
    try:
        with cold(iso,expected,out,preview=True,host_sha=HOST) as guest:
            readings=observe(guest,frames,probe)
    finally:
        keep(home,out)
    result=dict(ranking_eligible=False,pilot=bool(args.pilot),profile=args.profile,cpu=cpu,gpu=gpu,
                ram=args.ram,host=HOST,disc=expected,readings=readings,pid=guest.pid,launch=guest.generation)
    if probe:
        result['manifest']=PROBE_MANIFEST
    with (out/'trial.json').open('xb') as f:
        f.write(encode(result)+b'\n')


if __name__=='__main__':
    main()
