"""Build a local xorriso template from the retained runtime manifest and native A."""
from pathlib import Path
import re
import subprocess
import sys

import package

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "iteration"))
from ps2_native import IMAGE, OUTPUT, ELF


def staged(variant):
    """Bind canonical source files to the exact disc paths emitted by the converter."""
    base = package.PAIR / variant
    source = base / "generated-core/runtime/runtime_ps2_asset_path_manifest.cpp"
    content = base / "staged-content"
    mapping = dict(re.findall(r'\{ "([^"]+)", "([^"]+)" \}', source.read_text()))
    paths = {p.relative_to(content).as_posix(): p for p in content.rglob("*") if p.is_file()}
    if mapping.keys() != paths.keys() or "vidmode.bin" not in paths:
        raise ValueError("Incomplete runtime path manifest")
    files = {}
    for key, path in paths.items():
        name = mapping[key].removeprefix("cdrom0:").replace("\\\\", "/").lstrip("/").removesuffix(";1")
        if not re.fullmatch(r"(?:[A-Z0-9_]+/)*[A-Z0-9_]+(?:\.[A-Z0-9_]+)?", name) or name in files:
            raise ValueError(f"Invalid or duplicate ISO path {name}")
        files[name] = path.read_bytes()
    return files


def build(elf, output):
    """Retain a fresh extracted disc and ISO using the native loop's offline SDK."""
    files = staged("A")
    if files != staged("B"):
        raise ValueError("A and B require different asset sets")
    region = "PAL" if files["VIDMODE.BIN"][6] else "NTSC"
    files["SYSTEM.CNF"] = f"BOOT2 = cdrom0:\\{package.BOOT};1\r\nVER = 1.00\r\nVMODE = {region}\r\n".encode("ascii")
    files[package.BOOT] = package.executable(elf)
    output.mkdir(parents=True)
    for name, data in files.items():
        path = output / "disc" / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
    image = output / "game.iso"
    with image.open("xb") as stream:
        subprocess.run(["docker", "run", "--rm", "--pull=never", "--network=none",
                        "-v", f"{output / 'disc'}:/disc:ro", "--entrypoint", "xorriso", IMAGE,
                        "-as", "mkisofs", "-iso-level", "2", "-V", "HELENGINE_PS2",
                        "-o", "-", "/disc"], stdout=stream, check=True)
    package.model(image, image.stat().st_mtime_ns)
    return image


if __name__ == "__main__":
    print(build(OUTPUT / "native/00" / ELF, OUTPUT / "disc/model"))
