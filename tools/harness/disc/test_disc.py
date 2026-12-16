"""Exercise preview creation with a complete official ISO and caller-owned lease."""
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
from unittest.mock import patch

import package


def test_preview(image, lease):
    """Test same-size, shorter and relocated ELF payloads plus deliberate ISO corruption."""
    template = image.read_bytes()
    original = image.parent / "disc" / package.BOOT
    code = package.executable(original)
    with patch.object(package, "MODEL", image):
        for length in [len(code), len(code) - 64, len(code) + 2048]:
            with TemporaryDirectory(dir=lease) as folder:
                root = Path(folder)
                elf = root / "sample.elf"
                elf.write_bytes(code[:length].ljust(length, b"a"))
                iso = package.preview(elf, root)
                result = package.verify(iso, elf)
                assert iso == root / "game.iso"
                if length == len(code):
                    assert iso.read_bytes() == template
                elif length > len(code):
                    assert result["elfOffset"] == len(template)
                with iso.open("r+b") as stream:
                    stream.seek(result["elfOffset"] + 1)
                    stream.write(b"x")
                try:
                    package.verify(iso, elf)
                except ValueError:
                    continue
                raise AssertionError("Corrupted ELF was accepted")
    assert image.read_bytes() == template


if __name__ == "__main__":
    test_preview(Path(sys.argv[1]), Path(sys.argv[2]))
    print("PS2 ISO preview tests passed")
