"""Retain source evidence and the exact CLI-staged PS2 inputs."""
import argparse
from hashlib import sha256
from pathlib import Path
import re
import shutil
import subprocess
import sys
from stage import PAIR, REPO, SCENES, SETTINGS, lease


def sha(path):
    """Hash complete files, including large raw images, without retaining their data."""
    h = sha256()
    with path.open('rb') as stream:
        while data := stream.read(1024*1024):
            h.update(data)
    return h.hexdigest()


def tree(folder):
    """Map each staged path to its byte-level identity."""
    files = {item.relative_to(folder).as_posix(): sha(item) for item in sorted(folder.rglob('*')) if item.is_file()}
    if not files:
        raise ValueError('empty directory')
    return files


HARNESS = REPO.parent/'helengine-ps1/tools/harness/ps1-code/menu-route'
sys.path.insert(0, str(HARNESS))
import prepare


def require(ok, message):
    """Reject an untrusted, stale or incomplete input."""
    if not ok:
        raise ValueError(message)


def git(root, *args):
    """Identify the checkout used to produce the pair."""
    return subprocess.check_output(['git','-C',root,*args], text=True).strip()


def retain(src, dst):
    """Publish the untouched CLI artifact in its fixed PS2 output slot and compare bytes."""
    require(src.is_file() and not src.is_symlink(), 'invalid artifact')
    require(dst.resolve().is_relative_to(PAIR) and not dst.is_symlink(), 'invalid output')
    dst.parent.mkdir(parents=True, exist_ok=True)
    if not dst.exists() or sha(src)!=sha(dst):
        with src.open('rb') as r, dst.open('wb') as w:
            shutil.copyfileobj(r, w)
    require(sha(src) == sha(dst), 'different artifact ' + dst.name)


def check_manifest(core, content):
    """Match the two scene IDs, native cdrom0 paths and boot target to staged assets."""
    runtime = core/'runtime'
    require((runtime/'runtime_ps2_platform_info.hpp').stat().st_size>0, 'missing PS2 identity')
    catalog = (runtime/'runtime_scene_catalog_manifest.cpp').read_text()
    paths = (runtime/'runtime_ps2_asset_path_manifest.cpp').read_text()
    pattern = r'\{ "([^"]+)", "([^"]+)" \}'
    scenes = re.findall(pattern, catalog)
    mapping = dict(re.findall(pattern, paths))
    require([s for s,_ in scenes] == SCENES.split(';'), 'wrong scene order')
    startup, = re.findall(r'kRuntimePs2StartupScenePath\[\] = "([^"]+)";', paths)
    require(startup == scenes[0][1], 'wrong startup')
    logical = ['cooked/scenes/demodiscmainmenu.hasset','cooked/scenes/diagnostics/harness-code.hasset']
    for name, scene in zip(logical, scenes, strict=True):
        require(scene[1].startswith('cdrom0:') and mapping[name]==scene[1], 'wrong physical scene path')
        require((content/name).is_file(), 'missing staged scene')
    require((content/'vidmode.bin').read_bytes()[:6]==b'HVMR\x01\x00', 'missing video mode record')


def staged(root, version):
    """Check the official catalog and copy the exact inputs consumed by Docker."""
    work = root/version
    dest = PAIR/version
    cache, = (work/'cache/v2').glob('*/b/ps2/Debug/debug')
    core = cache/'generated-core'
    require((core/'helengine_core_unity.cpp').is_file(), 'missing generated core')
    content = cache/'build-graph/builder/ps2-staging'
    check_manifest(core, content)
    for source, name in [(core, 'generated-core'), (content, 'staged-content')]:
        # Ps2DiscLayoutWriter omits the local cook cache when publishing runtime files.
        files = tree(source)
        if name == 'staged-content':
            files.pop('.helengine-cook-fingerprints.json', None)
        for path in files:
            retain(source/path, dest/name/path)
        require(files == tree(dest/name), 'staged artifact changed')
    for key in [SETTINGS, prepare.MENU, prepare.RUNTIME, *prepare.sources.PINNED]:
        retain(work/'game'/key, dest/key)
    return dest


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('root', type=Path)
    parser.add_argument('variant', choices=['A','B'])
    args = parser.parse_args()
    require(args.root.resolve(strict=True).parent == lease(), 'private project required')
    print(staged(args.root, args.variant))
