"""Install GameCube-style media controls in a disposable PCSX2 source tree."""

import argparse
from pathlib import Path

HEADER = "HelworksMedia.h"
DVD = "CDVD/CDVD.cpp"
ISO = "CDVD/InputIsoFile.cpp"
DMA = "IopDma.cpp"
SIO = "SIO/Sio2.cpp"
INCLUDES = {DVD: "CDVD/CDVD.h", ISO: "CDVD/IsoFileFormats.h",
            DMA: "SIO/Sio2.h", SIO: "IopDma.h"}


def changes(name):
    """List the exact timing and geometry sites used by this PCSX2 revision."""
    include = f'#include "{INCLUDES[name]}"'
    yield include, include + '\n#include "HelworksMedia.h"', 1
    if name == DVD:
        yield "numSectors = 2298496;", "numSectors = HelworksMedia::Geometry(cdvd.MaxSector);", 2
        for argument in ("MODE_DVDROM", "mode"):
            old = f"cdvdBlockReadTime({argument})"
            yield old + ";", f"HelworksMedia::Read({old});", 1
        for kind in ("Full", "Fast"):
            old = f"Cdvd_{kind}Seek_Cycles"
            yield f"seektime = {old};", f"seektime = HelworksMedia::Seek({old});", 1
        rotation = "cdvdRotationTime(static_cast<CDVD_MODE_TYPE>(cdvdIsDVD())) / 2"
        yield rotation + ";", f"HelworksMedia::Seek({rotation});", 1
        # Match only executable expressions, leaving the commented diagnostic intact.
        dma = "(cdvd.BlockSize / 4) * 12"
        for prefix, count in (("CDVDREAD_INT(", 2), ("return ", 1), ("seektime += ", 2),
                              ("psxRemainingCycles(IopEvt_CdvdSectorReady) + (", 3)):
            yield prefix + dma, prefix + f"HelworksMedia::Read({dma})", count
    elif name == ISO:
        size = "m_blocks = m_reader->GetBlockCount();"
        yield size, size + """
	if (m_type == ISOTYPE_DVD && HelworksMedia::Capacity() > 1 &&
		m_blocks > HelworksMedia::SectorLimit(HelworksMedia::Capacity()))
	{
		Error::SetStringFmt(error, "DVD image exceeds configured capacity ({} sectors)", m_blocks);
		Close();
		return false;
	}""", 1
    elif name == DMA:
        loop = "for (i = 0; i < (bcr >> 16); i++)"
        yield loop, "HelworksMedia::BeginTransfer();\n\t" + loop, 1
        yield "PSX_INT(IopEvt_Dma11, (size >> 2));", \
              "PSX_INT(IopEvt_Dma11, HelworksMedia::CardDelay(size >> 2, bcr >> 16));", 1
    elif name == SIO:
        for command in ("READ_DATA", "WRITE_DATA", "ERASE_BLOCK"):
            case = f"case MemcardCommand::{command}:"
            counter = "card_reads" if command == "READ_DATA" else "card_writes"
            yield case, case + f"\n\t\t\t++HelworksMedia::{counter};", 1


def transform(name, source):
    """Reject incomplete installations and upstream changes to any required anchor."""
    installed = HEADER in source
    for old, new, count in changes(name):
        if source.count(new if installed else old) != count or (not installed and new in source):
            raise ValueError(f"Unexpected PCSX2 source {name} near {old}")
        if not installed:
            source = source.replace(old, new)
    return source


def apply(root):
    """Validate every source and the header before changing the staging tree."""
    tree = root / "pcsx2"
    header = tree / HEADER
    data = Path(__file__).with_name(HEADER).read_bytes()
    if header.exists() and header.read_bytes() != data:
        raise ValueError(f"Existing header differs at {header}")
    updates = {}
    for name in INCLUDES:
        path = tree / name
        source = path.read_text(encoding="utf-8")
        patched = transform(name, source)
        if patched != source:
            updates[path] = patched.encode()
    if not header.exists():
        updates[header] = data
    for path, contents in updates.items():
        path.write_bytes(contents)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    apply(parser.parse_args().root)
