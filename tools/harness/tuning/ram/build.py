"""Build the independent PS2 RAM probe in the fixed harness output directory."""
import json
from pathlib import Path
import shutil
import struct
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1]/'iteration'))
import ps2_native as native
sys.path.insert(0, str(HERE.parents[1]))
from disc import package as disc

DEST = native.OUTPUT.parent/'tuning/ram'
FIELDS = ('magic version status completed errors digest words sliceMask written firstSlice '
          'firstAddress expected actual submissions capacityMiB nativeMarker').split()
OFFSETS = [0, 4, 0xfffc, 0x10000, 0xfffffc, 0x1000000, 0x1fffff8, 0x1fffffc]
MARKER = b'PS2R256M'


def expected(enabled=True):
    """<summary>Independently reconstruct both complete 64-byte guest reports.</summary>"""
    digest = 2166136261
    if enabled:
        for section in range(7, 0, -1):
            for offset in OFFSETS:
                marker = ((section << 25 | offset) * 0x9e3779b1) ^ 0x613cfd17
                digest = ((digest ^ marker) * 16777619) & 0xffffffff
    mask = 0xfe if enabled else 0
    magic, version = struct.unpack('<II', MARKER)
    return dict(magic=magic, version=version, status=2 if enabled else 3, completed=7 if enabled else 0,
                errors=0, digest=digest, words=56 if enabled else 0, sliceMask=mask, written=mask,
                firstSlice=0xffffffff, firstAddress=0, expected=0, actual=0, submissions=2 if enabled else 1,
                capacityMiB=256 if enabled else 32, nativeMarker=0x613cfd17 if enabled else 0)


def address(elf, layout):
    """<summary>Locate the report in an aligned, writable EE load segment by ELF symbol.</summary>"""
    data = elf.read_bytes()
    table, = struct.unpack_from('<I', data, 32)
    stride, count = struct.unpack_from('<HH', data, 46)
    if stride != 40 or table+stride*count > len(data):
        raise ValueError('invalid ELF section table')
    sections = [struct.unpack_from('<10I', data, table+40*i) for i in range(count)]
    found = []
    for section in sections:
        if section[1] != 2:
            continue
        strings = sections[section[6]][4]
        for pos in range(section[4], section[4]+section[5], 16):
            name, addr, size, info, _, index = struct.unpack_from('<3IBBH', data, pos)
            if not data.startswith(b'ps2_ram_report\0', strings+name):
                continue
            target = sections[index]
            start = target[4]+addr-target[3]
            if info & 15 != 1 or size != 64 or addr % 64 or target[2] & 3 != 3:
                raise ValueError('invalid EE RAM report symbol')
            segment, = [s for s in layout['segments'] if s['flags'] & 2 and
                        s['address'] <= addr <= s['address']+s['size']-64]
            if start != segment['offset'] + addr - segment['address'] or data[start:start+8] != MARKER:
                raise ValueError('EE symbol does not match loaded bytes')
            found.append(addr)
    report, = found
    return report


def main():
    """<summary>Link against unmodified A, reparse the complete ISO and retain the verified outputs.</summary>"""
    probe = HERE/'probe.cpp'
    source = native.PAIR/'A/generated-core'
    before = native.tree(source)
    with native.Compiler(rom_only=False, probe=probe, wrap='gsKit_finish') as compiler:
        built = compiler.build(0, source)
    if before != native.tree(source):
        raise ValueError('generated input changed')
    elf = built/native.ELF
    addr = address(elf, compiler.layout)
    package = built/'package'
    package.mkdir()
    image = disc.preview(elf, package)
    info = disc.verify(image, elf)
    info.update(probe=native.sha(probe), kit=native.sha(native.PRESET/'manifest.json'),
                marker=MARKER.decode(), virtualAddress=addr, ramOffset=addr,
                fieldsLE32=FIELDS, offsets=OFFSETS, expected=expected(), unexpanded=expected(False))
    (DEST/'package').mkdir(parents=True, exist_ok=True)
    for name in [native.ELF, native.MAP, 'log', 'package/game.iso']:
        target = DEST/name
        if target.resolve() != target:
            raise ValueError('linked output')
        shutil.copyfile(built/name, target)
        if native.sha(target) != native.sha(built/name):
            raise ValueError('output transfer failed')
    (DEST/'manifest.json').write_text(json.dumps(info, indent=2)+'\n', encoding='utf8')
    print(json.dumps(info))


if __name__ == '__main__':
    main()
