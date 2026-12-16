"""Install runtime EE and GIF timing controls in an isolated PCSX2 tree."""

import argparse
from pathlib import Path


def replace(source, anchor, replacement, count=1):
    """<summary>Validate the pinned source before replacing any hook.</summary>"""
    if source.count(anchor) != count:
        raise ValueError(f"Expected {count} occurrences of {anchor!r}")
    return source.replace(anchor, replacement)


def apply(root):
    """<summary>Stage all edits in memory and reject a second installation.</summary>"""
    core = root / "pcsx2"
    header = core / "HelworksClocks.h"
    if header.exists():
        raise FileExistsError(header)

    sources = {}
    for name in ("VMManager.cpp", "Interpreter.cpp", "Gif.cpp"):
        path = core / name
        raw = path.read_bytes()
        newline = "\r\n" if b"\r\n" in raw else "\n"
        source = raw.decode().replace("\r\n", "\n")
        first = '#include "Achievements.h"' if name == "VMManager.cpp" else '#include "Common.h"'
        source = replace(source, first, first + '\n#include "HelworksClocks.h"')
        if name == "VMManager.cpp":
            # Apply after game overrides on both initial load and runtime reload.
            settings = """
\tif (HelworksPS2::enabled)
\t{
\t\tEmuConfig.Cpu.Recompiler.EnableEE = false;
\t\tEmuConfig.Speedhacks.EECycleRate = 0;
\t}"""
            anchor = "\t\tApplyGameFixes();\n\t}"
            source = replace(source, anchor, anchor + settings, 2)
            anchor = "void VMManager::UpdateCPUImplementations()\n{"
            source = replace(source, anchor, anchor + """
\tif (HelworksPS2::enabled)
\t\tHelworksPS2::Report("config");""")
        elif name == "Interpreter.cpp":
            source = replace(source, "cpuRegs.cycle += (scale_cycles < 1) ? 1 : scale_cycles;",
                             "cpuRegs.cycle += HelworksPS2::ChargeEE((scale_cycles < 1) ? 1 : scale_cycles);")
        else:
            source = replace(source, "void GifDMAInt(int cycles)\n{", """void GifDMAInt(int base, bool transfer = false)
{
\tconst int cycles = transfer ? HelworksPS2::Deadline(base) : base;""")
            for expr, count in (("readSize * BIAS", 2), ("gif.gscycles", 1),
                                ("std::max(gif.mfifocycles, (u32)4)", 1)):
                source = replace(source, f"GifDMAInt({expr});", f"GifDMAInt({expr}, true);", count)
            for channel, indent in (("DMAC_MFIFO_GIF", "\t\t\t"), ("DMAC_GIF", "\t\t")):
                call = f"CPU_INT({channel}, cycles);"
                source = replace(source, call, call + f"""
{indent}if (transfer && base > 0 && HelworksPS2::enabled)
{indent}\tHelworksPS2::Record(HelworksPS2::gs, "gs", base, cycles);""")
        sources[path] = source.replace("\n", newline).encode()

    header.write_bytes(Path(__file__).with_name("clocks.h").read_bytes())
    for path, data in sources.items():
        path.write_bytes(data)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    apply(parser.parse_args().root)
