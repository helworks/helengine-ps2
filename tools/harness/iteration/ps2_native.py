"""Compile PlayStation 2 development ELFs from the staged Demo Disc gameplay module."""
import argparse
import hashlib
import io
import json
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import tarfile
import tempfile
from time import perf_counter

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
OUTPUT = ROOT.parent/'builds/helengine-ps2/ps2/harness/iteration'
PAIR = OUTPUT.parent/'pair'
PRESET = OUTPUT/'kit'
IMAGE = 'sha256:3819d6b71a520c81fcaffb870efff65ad4c13f8fa1a37c2668372702868831d0'
ELF = 'helengine_ps2.elf'
MAP = 'helengine_ps2.map'
MODULE = Path('assets/codebase/Harness')
DESERIALIZER = 'GeneratedRuntimeHarnessSceneComponentDeserializer.cpp'
GENERATED = [name+ext for name in ('HarnessSceneComponent','HarnessState') for ext in ('.cpp','.hpp')]


def sha(path):
    """Fingerprint exact binary inputs and outputs without normalizing line endings."""
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def tree(folder):
    """Collect source hashes for staging, rejecting links to other trees."""
    result = {}
    for f in sorted(folder.rglob('*')):
        if f.is_symlink():
            raise ValueError(f'linked input {f.name}')
        if f.is_file():
            result[f.relative_to(folder).as_posix()] = sha(f)
    if not result:
        raise ValueError(f'empty input {folder}')
    return result


def slot_dir():
    """Allocate a Docker mount inside the caller's private Sweet lease."""
    base = Path(os.environ['HELWORKS_SWEET_TEMP'])
    if base.parent != Path('C:/sweet-temp') or base.resolve(strict=True) != base:
        raise ValueError('expected a verified Sweet Storage lease')
    folder = Path(tempfile.mkdtemp(dir=base, prefix='ee-'))
    (folder/'ram').mkdir()
    (folder/'edit').mkdir()
    return folder


def inventory(core):
    """Read the CLI unity include order as a manifest for two harness-owned units."""
    fixed = []
    game = []
    for line in (core/'helengine_core_unity.cpp').read_text(encoding='utf-8-sig').splitlines():
        if not line.strip() or line.startswith('//'):
            continue
        found = re.fullmatch(r'#include "([a-zA-Z0-9_/-]+\.cpp)"', line)
        if not found or not (core/found[1]).is_file():
            raise ValueError(f'unexpected unity member {line[:100]}')
        file = found[1]
        if file in GENERATED or file == DESERIALIZER:
            game.append(file)
        else:
            fixed.append(file)
    if not fixed or len(set(fixed+game)) != len(fixed+game):
        raise ValueError('empty or duplicate unity entries')
    if set(game) != {DESERIALIZER, 'HarnessSceneComponent.cpp', 'HarnessState.cpp'}:
        raise ValueError('incomplete Harness module')
    return {'engine.cpp': fixed, 'gameplay.cpp': game}


def inputs():
    """Capture every platform and C++ input used to create the object kit."""
    core = PAIR/'A/generated-core'
    managed = {name:digest for name,digest in tree(PAIR/'managed-ps2').items()
               if not name.startswith('Ps2Gs')}
    receipt = json.loads((PAIR/'managed.json').read_bytes())
    if managed != {name:digest for name,digest in receipt['units'].items() if not name.startswith('Ps2Gs')}:
        raise ValueError('PS2 platform units differ from the separate conversion')
    units = inventory(core)
    # The demo does not record strokes. Keep Core's service, canvas and interfaces.
    # No unresolved references are allowed at link time.
    omitted = [name for name in units['engine.cpp'] if name.startswith('Paint')
               and name not in ('PaintSurfaceService.cpp','PaintCanvasDescriptor.cpp')]
    units['engine.cpp'] = [name for name in units['engine.cpp'] if name not in omitted]
    # The editor-only plugin descriptor builds a JsonObject and is not an EE runtime asset.
    units['managed.cpp'] = sorted(name for name in managed
                                  if name.endswith('.cpp') and name != 'Ps2PlatformPluginManifest.cpp')
    if not all(re.fullmatch(r'Ps2\w+\.(cpp|hpp)',name) and not (core/name).exists() for name in managed):
        raise ValueError('unexpected or overlapping managed PS2 support unit')
    return dict(core=tree(core), units=units, src=tree(ROOT/'src'), managed=managed,
                decimal=sha(HERE/'decimal.hpp'), omitted=omitted,
                sdk=sha(ROOT/'Dockerfile'), image=IMAGE,
                make=sha(ROOT/'Makefile'), rules=sha(HERE/'fixed.mk'))


def stage(folder, probe=None):
    """Archive unmodified generated files alongside independent include-only units."""
    fixed = inputs()
    core = PAIR/'A/generated-core'
    with tarfile.open(folder/'source.tar', 'w') as archive:
        for name in ['Makefile', 'src', 'Dockerfile']:
            archive.add(ROOT/name, name)
        for name in ['fixed.mk','session.mk','prefix.hpp','templates.cpp','decimal.hpp','blocks.c']:
            archive.add(HERE/name, name)
        for file in fixed['managed']:
            archive.add(PAIR/'managed-ps2'/file, 'managed/'+file)
        if probe:
            archive.add(probe, 'probe.cpp')
        # Stage the platform shim exactly as the native Makefile requires.
        for file in fixed['core']:
            if file != 'system/app_context.hpp':
                archive.add(core/file, 'generated/'+file)
        archive.add(ROOT/'src/app_context_ps2.hpp','generated/system/app_context.hpp')
        archive.add(core/DESERIALIZER, 'game/'+DESERIALIZER)
        for name, sources in fixed['units'].items():
            prefix = {'gameplay.cpp':'game/', 'engine.cpp':'generated/', 'managed.cpp':'managed/'}[name]
            data = ''.join(f'#include "{prefix}{file}"\n' for file in sources).encode()
            entry = tarfile.TarInfo(name)
            entry.size = len(data)
            archive.addfile(entry, io.BytesIO(data))
    if fixed != inputs():
        raise RuntimeError('source changed while staging')
    return fixed


def command(folder, mode, full=False, rapid=False, wrap=None, incremental=False, compact=False):
    """Run only the pinned local PS2SDK image with private tmpfs and no network."""
    (folder/'worker.sh').write_bytes((HERE/'worker.sh').read_bytes().replace(b'\r\n', b'\n'))
    return ['docker','run','-i','--rm','--network=none','--pull=never','--cpus=4','--memory=4g',
            '-v', f'{folder}:/slot','--tmpfs','/slot/ram:rw,exec,size=1g',
            '-e', f'FULL={int(full)}','-e', f'RAPID={int(rapid)}','-e', f'WRAP={wrap or ""}',
            '-e', f'INCREMENTAL={int(incremental)}',
            '-e', f'COMPACT={int(compact)}',
            '--entrypoint','/bin/bash', IMAGE, '/slot/worker.sh', mode]


def tail(file):
    """Limit native failure details emitted to the caller."""
    if not file.exists():
        return 'missing worker log'
    return file.read_bytes()[-1900:].decode(errors='replace')


def prepare(kit=PRESET):
    """Compile reusable runtime objects and retain the standalone object archive."""
    start = perf_counter()
    folder = slot_dir()
    snapshot = stage(folder)
    print('Building fixed objects in', folder, flush=True)
    result = subprocess.run(command(folder,'prepare'), stdin=subprocess.DEVNULL)
    if result.returncode:
        raise RuntimeError(tail(folder/'fixed.log'))
    if inputs() != snapshot:
        raise RuntimeError('PlayStation 2 inputs changed during compilation')
    with tarfile.open(folder/'fixed.tar') as archive:
        objects = archive.extractfile('build/objects.txt').read().decode().splitlines()
        if 'build/generated/engine.o' not in objects or len(objects) != len(set(objects)):
            raise ValueError('expected unique objects including the generated engine')
        if any(not archive.getmember(obj).size for obj in objects):
            raise ValueError('empty object')
    kit.mkdir(parents=True,exist_ok=True)
    for name in ['fixed.log','fixed.tar']:
        shutil.copyfile(folder/name, kit/name)
    report = dict(inputs=snapshot, objects=objects, setup_s=perf_counter()-start,
                  sha256=sha(kit/'fixed.tar'))
    (kit/'manifest.json').write_text(json.dumps(report, indent=2)+'\n')
    print('Built', len(objects), 'objects in', round(report['setup_s'],3), 's', flush=True)


def sections(data):
    """Validate the little-endian EE executable and hash its loadable segments."""
    if (len(data) < 52 or data[:7] != b'\x7fELF\x01\x01\x01'
            or struct.unpack_from('<HH', data, 16) != (2, 8)):
        raise ValueError('expected an ELF32 little-endian MIPS executable')
    entry,start = struct.unpack_from('<II',data,24)
    stride,count = struct.unpack_from('<HH',data,42)
    if stride != 32 or start+stride*count > len(data):
        raise ValueError('invalid EE program headers')
    segments = []
    for index in range(count):
        kind,pos,address,physical,size,memory,flags,_ = struct.unpack_from('<8I',data,start+index*stride)
        if kind != 1:
            continue
        if (size > memory or pos+size > len(data) or physical != address or
                not 0x100000 <= address < address+memory <= 0x2000000):
            raise ValueError('invalid EE load image')
        segments.append(dict(address=address, offset=pos, flags=flags, size=size, memory=memory,
                             sha256=hashlib.sha256(data[pos:pos+size]).hexdigest()))
    if not any(s['flags'] & 1 and s['address'] <= entry < s['address']+s['size'] for s in segments):
        raise ValueError('invalid PS2 entry point')
    if not all(name in data for name in (b'.symtab', b'MenuComponent6UpdateEv', b'HarnessSceneComponent6UpdateEv')):
        raise ValueError('missing gameplay symbols')
    return dict(entry=entry, segments=segments)


def rebuild(previous, blocks):
    """Apply ordered changed pages to the preceding image, including size changes."""
    if len(blocks) < 4:
        raise ValueError('missing EE transfer size')
    size = int.from_bytes(blocks[:4],'little')
    if not 0 < size <= 64*1024*1024:
        raise ValueError('invalid EE transfer size')
    image = bytearray(size)
    overlap = min(size,len(previous))
    image[:overlap] = memoryview(previous)[:overlap]
    cursor = 4
    last = -1
    while cursor < len(blocks):
        pos = int.from_bytes(blocks[cursor:cursor+4],'little')
        cursor += 4
        length = min(16384,size-pos)
        if pos <= last or pos % 16384 or length <= 0 or cursor+length > len(blocks):
            raise ValueError('invalid EE transfer block')
        image[pos:pos+length] = blocks[cursor:cursor+length]
        cursor += length
        last = pos
    return image


class Compiler:
    """Hold one isolated PS2SDK worker across gameplay builds."""

    def __init__(self, kit=PRESET, *, rom_only=True, rapid=True, probe=None, wrap=None,
                 incremental=False, compact=False):
        """Validate the pinned engine archive and optional separate instrumentation TU."""
        if (probe is None) != (wrap is None) or wrap is not None and not re.fullmatch('[A-Za-z_][A-Za-z0-9_]*',wrap):
            raise ValueError('specify a probe and one linker symbol together')
        if compact and not (incremental and rom_only):
            raise ValueError('compact transfers require incremental mode without a map')
        self.compact = compact
        self.slot = slot_dir()
        self.rom_only = rom_only
        self.products = [ELF] if rom_only else [ELF, MAP]
        snapshot = stage(self.slot, probe)
        meta = json.loads((kit/'manifest.json').read_bytes())
        if snapshot != meta['inputs']:
            raise ValueError('PlayStation 2 kit changed, rebuild it')
        shutil.copyfile(kit/'fixed.tar', self.slot/'fixed.tar')
        if sha(self.slot/'fixed.tar') != meta['sha256']:
            raise ValueError('corrupt PlayStation 2 kit')
        self.cmd = command(self.slot, 'session', not rom_only, rapid, wrap, incremental, compact)

    def __enter__(self):
        """Start the container and wait until the invariant templates are ready."""
        self.worker = subprocess.Popen(self.cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE)
        if self.worker.stdout.readline().strip() != b'ready':
            self.close()
            raise RuntimeError(tail(self.slot/'warm.log'))
        if self.compact:
            self.previous = (self.slot/'previous.elf').read_bytes()
        return self

    def close(self):
        """Signal end of input and wait for the automatic Docker teardown."""
        self.worker.stdin.close()
        self.worker.wait(timeout=30)
        self.worker.stdout.close()

    def __exit__(self, *exc):
        """Release the resident process on normal completion or failure."""
        self.close()

    def build(self,index,emitted):
        """Submit four immutable generated files and return the reusable result slot."""
        start = perf_counter()
        if type(index) is not int or index < 0:
            raise ValueError('invalid edit number')
        for name in GENERATED:
            shutil.copyfile(emitted/name,self.slot/'edit'/name)
        request = f'{index}\n'.encode()
        self.worker.stdin.write(request)
        self.worker.stdin.flush()
        if self.worker.stdout.readline() != request:
            raise RuntimeError(tail(self.slot/'log'))
        hashes = {'game/'+name:sha(emitted/name) for name in GENERATED}
        if self.compact:
            blocks = (self.slot/'blocks').read_bytes()
            if blocks:
                image = rebuild(self.previous, blocks)
                (self.slot/ELF).write_bytes(image)
            else:
                image = (self.slot/ELF).read_bytes()
        for name in self.products:
            hashes['build/'+name] = sha(self.slot/name)
        received = {}
        for line in (self.slot/'hashes').read_text().splitlines():
            digest, name = line.split()
            received[name] = digest
        if hashes != received:
            raise ValueError('PlayStation 2 transfer digest mismatch')
        if self.compact:
            self.previous = image
        self.layout = sections(image if self.compact else (self.slot/ELF).read_bytes())
        before, compiled, linked = map(float,(self.slot/'phases').read_text().split())
        self.timing = dict(compile_s=compiled-before, link_s=linked-compiled,
                           native_s=perf_counter()-start)
        if self.compact:
            self.timing['transfer_bytes'] = len(blocks) or len(image)
        return self.slot


def require_pair():
    """Reject a B project with any native changes outside gameplay."""
    a,b = [tree(PAIR/v/'generated-core') for v in 'AB']
    ignored = {*GENERATED, 'cpp-conversion-report.json','generated_windows_handoff.cmake'}
    changed = {name for name in a.keys() | b.keys() if a.get(name) != b.get(name)}
    if changed - ignored:
        raise ValueError('unexpected native difference '+str(sorted(changed-ignored))[:300])


def run(args):
    """Compile a sequence in one session and retain evidence outside the repository."""
    from contextlib import nullcontext
    start = perf_counter()
    dest = OUTPUT/args.run
    dest.mkdir(parents=True,exist_ok=True)
    converter = nullcontext()
    if args.managed:
        sys.path.insert(0,str(HERE.parent/'prepare'))
        import gameplay
        converter = gameplay.Compiler()
    if 'B' in args.variants:
        require_pair()
    session = {name:sha(HERE/name) for name in ['prefix.hpp','templates.cpp','session.mk','worker.sh','blocks.c']}
    with Compiler(PRESET,rom_only=args.rom_only,rapid=not args.implicit,
                  incremental=args.incremental, compact=args.compact) as native, converter as worker:
        setup = perf_counter()-start
        seen = {}
        for index,variant in enumerate(args.variants):
            known = variant in ('A','B')
            if not known and not worker:
                raise ValueError('C# source directories require --managed')
            source = PAIR/variant/MODULE if known else Path(variant)
            before = tree(source)
            begin = perf_counter()
            emitted = worker.build(index,source) if worker else PAIR/variant/'generated-core'
            if worker and known:
                gameplay.check_reference(emitted,variant)
            generated = perf_counter()
            result = native.build(index,emitted)
            ready = perf_counter()
            digest = sha(result/ELF)
            signature = json.dumps(before, sort_keys=True)
            if before != tree(source) or seen.setdefault(signature,digest) != digest:
                raise RuntimeError('unstable input or ELF')
            folder = dest/f'{index:02d}'
            folder.mkdir(exist_ok=True)
            for name in [*native.products,'log']:
                shutil.copyfile(result/name,folder/name)
            if not known:
                for name in ['HarnessSceneComponent.cs','HarnessState.cs']:
                    shutil.copyfile(source/name,folder/name)
                    if sha(folder/name) != before[name]:
                        raise ValueError('edit changed during retention')
            info = dict(variant=variant if known else source.name, elf_sha256=digest,
                        setup_s=setup, codegen_s=generated-begin if worker else None,
                        edit_to_elf_s=ready-begin, **native.timing)
            print(json.dumps(info),flush=True)
            info.update(inputs=before, generated={name:sha(emitted/name) for name in GENERATED},
                        session=session, kit=sha(PRESET/'manifest.json'), layout=native.layout,
                        managed=args.managed, rapid=not args.implicit, incremental=args.incremental,
                        products={name:sha(folder/name) for name in native.products})
            (folder/'receipt.json').write_text(json.dumps(info,indent=2)+'\n')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--prepare',action='store_true',help='build a new kit using CLI A')
    parser.add_argument('--run',choices=['native','managed'],default='native',help='fixed product slot')
    parser.add_argument('--rom-only','--elf-only',action='store_true',help='export ELF without map')
    parser.add_argument('--managed',action='store_true',help='start from C# in a resident converter')
    parser.add_argument('--implicit',action='store_true',help='instantiate templates normally')
    parser.add_argument('--incremental',action='store_true',help='enable resident GCC LTO cache for SDK libraries')
    parser.add_argument('--compact',action='store_true',help='send changed ELF pages with --incremental --elf-only')
    parser.add_argument('variants',nargs='*',help='A, B or an edited Harness directory')
    options = parser.parse_args()
    if options.prepare:
        prepare()
    if options.variants:
        run(options)
    elif not options.prepare:
        parser.error('provide --prepare or one or more variants')
