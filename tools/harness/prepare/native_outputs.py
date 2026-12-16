"""Retain and independently check the official PS2 disc images against their executable and assets."""
import argparse
import json
from pathlib import Path
import re
import sys

from retain import PAIR, lease, require, retain, sha, tree

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'disc'))
from package import BOOT, executable, model, payload


def verify(folder):
    """Verify every ISO extent, the boot record, and logical-to-physical payload identities."""
    package = folder/'package'
    image = package/'game.iso'
    data, entries = model(image, image.stat().st_mtime_ns)
    code = package/'helengine_ps2.elf'
    require(payload(data,entries,BOOT) == executable(code), 'wrong boot executable')
    video = bytes(payload(data,entries,'VIDMODE.BIN'))
    require(len(video)==16 and video[6] in (0,1), 'invalid video record')
    standard = 'PAL' if video[6] else 'NTSC'
    boot = f'BOOT2 = cdrom0:\\{BOOT};1\r\nVER = 1.00\r\nVMODE = {standard}\r\n'.encode()
    require(payload(data,entries,'SYSTEM.CNF')==boot, 'wrong PS2 boot configuration')
    manifest = (folder/'generated-core/runtime/runtime_ps2_asset_path_manifest.cpp').read_text()
    mapping = dict(re.findall(r'\{ "([^"]+)", "([^"]+)" \}', manifest))
    files = tree(folder/'staged-content')
    require(len(entries)==len(files)+2, 'unexpected ISO contents')
    for name, digest in files.items():
        disc_path = mapping[name].removeprefix('cdrom0:').removesuffix(';1').replace('\\\\','/').lstrip('/')
        require(disc_path in entries and sha(package/'disc'/disc_path)==digest, 'wrong disc asset '+name)
    return dict(elf=sha(code),iso=sha(image),entries=len(entries),video=standard)


def publish(root, version):
    """Keep the CLI outputs without retaining compiler caches or editing the media."""
    require(root.resolve(strict=True).parent == lease(), 'expected private project')
    work = root/version
    folder = PAIR/version
    package = folder/'package'
    native, = (work/'cache/v2').glob('*/b/ps2/Debug/debug/native/*/helengine_ps2.elf')
    retain(native, package/native.name)
    for symbol in native.parent.glob('*.map'):
        retain(symbol, package/symbol.name)
    output = work/'output'
    for name in tree(output/'disc'):
        retain(output/'disc'/name, package/'disc'/name)
    retain(output/'game.iso', package/'game.iso')
    retain(work/'build.log', folder/'stage.log')
    return verify(folder)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('root', type=Path, nargs='?', help='omit to recheck retained disc images')
    args = parser.parse_args()
    result = {v:publish(args.root,v) if args.root else verify(PAIR/v) for v in 'AB'}
    for key in ('elf','iso'):
        require(result['A'][key]!=result['B'][key],'unchanged '+key)
    assets = [tree(PAIR/v/'package/disc') for v in 'AB']
    for files in assets:
        files.pop(BOOT)
    require(assets[0]==assets[1], 'non-executable disc contents changed')
    result['sharedDiscFiles'] = assets[0]
    target = PAIR/'native.json'
    if not args.root:
        require(json.loads(target.read_bytes())==result,'native receipt mismatch')
    else:
        with target.open('w', encoding='utf8') as stream:
            stream.write(json.dumps(result, indent=2, sort_keys=True)+'\n')
    print(json.dumps({v:result[v] for v in 'AB'}))
