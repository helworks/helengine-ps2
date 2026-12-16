"""Install optional Linux GIF, GS and VSync instrumentation in a PCSX2 source copy."""
import argparse
from pathlib import Path


def insert(text: str, anchor: str, hook: str, after: bool = False) -> str:
    """<summary>Fail on any drift in the number of sites to instrument.</summary>"""
    if text.count(anchor) != 1:
        raise ValueError(f"expected one PCSX2 anchor {anchor!r}")
    return text.replace(anchor, anchor + hook if after else hook + anchor)


def apply(root: Path) -> None:
    """<summary>Preflight the execution paths before installing the shared writer.</summary>"""
    core = root.resolve(strict=True) / "pcsx2"
    state = core / "GS/GSState.cpp"
    mtgs = core / "MTGS.cpp"
    header = core / "GS/HelworksGsTrace.h"
    for path in [state, mtgs, header]:
        if path.resolve() != path:
            raise ValueError(f"unexpected redirected source {path}")
    include = '#include "GS/HelworksGsTrace.h"\n'
    gs = state.read_text(encoding="utf-8")
    ring = mtgs.read_text(encoding="utf-8")
    if header.exists() or "HelworksGs" in gs or "HelworksGs" in ring:
        raise ValueError("already instrumented")
    gs = insert(gs, '#include "GS/GSState.h"', include)
    gs = insert(gs, "\t\t\tpath.SetTag(mem);",
                "\t\t\tif (auto* trace = HelworksGs::Trace::Get())\n"
                "\t\t\t\ttrace->Tag(index, mem, static_cast<unsigned>(mem - start));\n")
    gs = insert(gs, "\tif (m_dump && mem > start)",
                "\tif (auto* trace = HelworksGs::Trace::Get(); trace && mem > start)\n"
                "\t\ttrace->Transfer(index, start, static_cast<unsigned>(mem - start));\n\n")
    gs = insert(gs, "\t\tif (!skip_draw)\n\t\t\tDraw();",
                "\t\tif (auto* trace = HelworksGs::Trace::Get(); trace && !skip_draw)\n"
                "\t\t\ttrace->Draw(PRIM->PRIM, idx_buff.tail);\n")
    ring = insert(ring, '#include "MTGS.h"', include + '#include "R5900.h"\n')
    ring = insert(ring, "\tremainder[4] = static_cast<u32>(registers_written);\n",
                  "\tif (auto* trace = HelworksGs::Trace::Get())\n"
                  "\t\ttrace->Post(remainder, cpuRegs.cycle);\n", after=True)
    field = "(((u32&)RingBuffer.Regs[0x1000]) & 0x2000) ? 0 : 1"
    ring = insert(ring, f"GSvsync({field}, remainder[4] != 0);\n",
                  "\t\t\t\t\t\t\tif (auto* trace = HelworksGs::Trace::Get())\n"
                  f"\t\t\t\t\t\t\t\ttrace->VSync(remainder, {field}, remainder[4] != 0);\n",
                  after=True)
    with header.open("xb") as output:
        output.write(Path(__file__).with_name(header.name).read_bytes())
    state.write_bytes(gs.encode())
    mtgs.write_bytes(ring.encode())


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("pcsx2", type=Path)
    apply(parser.parse_args().pcsx2)
