"""Check the staging patch without changing PCSX2 files."""
from pathlib import Path
import sys

from apply import DVD, DMA, SIO, ISO, INCLUDES, transform


def check(root):
    """Verify the expected integration points, idempotence and rejected partial edits."""
    for name in INCLUDES:
        text = (root / "pcsx2" / name).read_text(encoding="utf-8")
        patched = transform(name, text)
        assert transform(name, patched) == patched
        if name == DVD:
            assert patched.count("HelworksMedia::Read(") == 10
            assert patched.count("HelworksMedia::Seek(") == 3
            assert patched.count("HelworksMedia::Geometry(") == 2
        elif name == DMA:
            assert patched.index("BeginTransfer()") < patched.index("g_Sio2.Write(data)")
            assert patched.index("g_Sio2.Write(data)") < patched.index("CardDelay(")
            assert "PSX_INT(IopEvt_Dma12, (size >> 2));" in patched
        elif name == SIO:
            assert patched.count("++HelworksMedia::card_writes") == 2
            assert patched.count("++HelworksMedia::card_reads") == 1
        elif name == ISO:
            assert "m_blocks > HelworksMedia::SectorLimit" in patched
        for broken in (patched.replace("HelworksMedia::", "", 1), patched + patched):
            try:
                transform(name, broken)
            except ValueError:
                continue
            raise AssertionError(f"Unexpectedly accepted {name}")


if __name__ == "__main__":
    check(Path(sys.argv[1]))
