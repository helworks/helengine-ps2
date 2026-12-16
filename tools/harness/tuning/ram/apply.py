"""Install the optional linear EE data extension in a private EmuCap PCSX2 copy."""
import argparse
from pathlib import Path

STATE = '''\t/// <summary>Preserve the stock archive ABI and distinguish the expanded EE payload.</summary>
\tconst char* GetFilename() const override { return HelworksEE.Active() ? "eeMemory256.bin" : "eeMemory.bin"; }
\t/// <summary>Keep the native pointer limited to the PCSX2-owned allocation.</summary>
\tu8* GetDataPtr() const override { return eeMem->Main; }
\t/// <summary>Report the size of the native prefix, never the combined storage size.</summary>
\tuint GetDataSize() const override { return Ps2MemSize::ExposedRam; }

\t/// <summary>Write the ordinary EE RAM followed by its contiguous expansion payload.</summary>
\tbool FreezeOut(SaveStateBase& writer) const override
\t{
\t\tif (!MemorySavestateEntry::FreezeOut(writer))
\t\t\treturn false;
\t\tif (HelworksEE.Active())
\t\t\twriter.FreezeMem(HelworksEE.Data(), HelworksRam::Bytes);
\t\treturn writer.IsOkay();
\t}

\t/// <summary>Reject incomplete or oversized expansion images, retaining native behavior otherwise.</summary>
\tbool FreezeIn(zip_file_t* zf) const override
\t{
\t\tif (!HelworksEE.Active())
\t\t\treturn MemorySavestateEntry::FreezeIn(zf);
\t\tu8 tail = 0;
\t\treturn GetDataSize() == HelworksRam::Base &&
\t\t\tzip_fread(zf, GetDataPtr(), HelworksRam::Base) == HelworksRam::Base &&
\t\t\tzip_fread(zf, HelworksEE.Data(), HelworksRam::Bytes) == HelworksRam::Bytes &&
\t\t\tzip_fread(zf, &tail, 1) == 0;
\t}
'''


def change(text, before, after):
    """<summary>Require exactly one matching source block in the EmuCap baseline.</summary>"""
    if text.count(before) != 1:
        raise ValueError(f'unexpected PCSX2 source near {before[:64]!r}')
    return text.replace(before, after)


def include(text):
    """<summary>Use the same singleton from the EE memory and archive translation units.</summary>"""
    return change(text, '#include "SaveState.h"\n', '#include "SaveState.h"\n#include "HelworksRam.h"\n')


def memory(text):
    """<summary>Route all ten null read/write paths through the bounded optional EE region.</summary>"""
    text = include(text)
    if 'vtlb_MapHandler(null_handler, Ps2MemSize::ExposedRam, 0x10000000 - Ps2MemSize::ExposedRam);' not in text:
        raise ValueError('unexpected PCSX2 VTLB null range')
    anchor = 'void memReset()\n{\n'
    text = change(text, anchor, anchor + '''\tif (!HelworksEE.Open(std::getenv("HELWORKS_PS2_RAM"), Ps2MemSize::ExposedRam))
\t{
\t\tstd::fprintf(stderr, "HELWORKS_PS2_RAM invalid setting, incompatible EE base or allocation failure\\n");
\t\tstd::exit(EXIT_FAILURE);
\t}
''')
    anchor = 'void memRelease()\n{\n'
    text = change(text, anchor, anchor + '\tHelworksEE.Close();\n')
    for bits in [8, 16, 32, 64, 128]:
        kind = 'r128' if bits == 128 else f'mem{bits}_t'
        start = f'nullRead{bits}(u32 mem) {{\n'
        text = change(text, start, start + f'\t{kind} value;\n\tif (HelworksEE.Read(mem, value))\n\t\treturn value;\n')
        start = f'nullWrite{bits}(u32 mem, {kind} value)\n{{\n'
        text = change(text, start, start + '\tif (HelworksEE.Write(mem, value))\n\t\treturn;\n')
    return text


def apply(root):
    """<summary>Validate both sources before writing any files into the private copy.</summary>"""
    core = Path(root).resolve(strict=True)/'pcsx2'
    header = core/'HelworksRam.h'
    mem = core/'Memory.cpp'
    state = core/'SaveState.cpp'
    for path in [header, mem, state]:
        if path.resolve() != path or path.is_symlink():
            raise ValueError('linked PCSX2 source')
    if header.exists():
        raise ValueError('already patched')
    m = memory(mem.read_text(encoding='utf8'))
    original = '''\tconst char* GetFilename() const override { return "eeMemory.bin"; }
\tu8* GetDataPtr() const override { return eeMem->Main; }
\tuint GetDataSize() const override { return Ps2MemSize::ExposedRam; }

\tvirtual bool FreezeIn(zip_file_t* zf) const override
\t{
\t\treturn MemorySavestateEntry::FreezeIn(zf);
\t}
'''
    s = change(include(state.read_text(encoding='utf8')), original, STATE)
    with header.open('xb') as output:
        output.write(Path(__file__).with_name(header.name).read_bytes())
    mem.write_bytes(m.encode())
    state.write_bytes(s.encode())


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('pcsx2', type=Path)
    apply(parser.parse_args().pcsx2)
