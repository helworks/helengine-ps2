"""Build PS2 code previews from the official xorriso disc."""
import argparse
from functools import lru_cache
from hashlib import sha256
import json
from pathlib import Path
import struct

PAIR = Path(__file__).resolve().parents[4] / "builds/helengine-ps2/ps2/harness/pair"
OFFLINE = PAIR.parent / "iteration/disc/model/game.iso"
MODEL = OFFLINE if OFFLINE.is_file() else PAIR / "A/package/game.iso"
SECTOR = 2048
PVD = 16 * SECTOR
BOOT = "HELENGIN.ELF"


def both(value):
    """Encode an ISO 9660 type 733 integer."""
    return struct.pack("<I", value) + struct.pack(">I", value)


def number(data, pos):
    """Reject disagreement between stored endiannesses."""
    value = struct.unpack_from("<I", data, pos)[0]
    if data[pos:pos+8] != both(value):
        raise ValueError("Invalid ISO integer")
    return value


def extent(data, record):
    """Bound the record's payload inside the ISO image."""
    start = number(data, record + 2) * SECTOR
    end = start + number(data, record + 10)
    if start < 18 * SECTOR or end > len(data):
        raise ValueError("Invalid ISO extent")
    return range(start, end)


def payload(data, entries, name):
    """Read a named file directly from its data extent."""
    area = extent(data, entries[name])
    return memoryview(data)[area.start:area.stop]


def inspect(data):
    """Check the official primary descriptor, single-extent file tree and BIOS configuration."""
    if (data[PVD:PVD+7] != b"\x01CD001\x01" or data[PVD+SECTOR:PVD+SECTOR+7] != b"\xffCD001\x01"
            or data[PVD+128:PVD+132] != b"\0\x08\x08\0" or number(data, PVD+80)*SECTOR != len(data)):
        raise ValueError("Invalid PS2 ISO descriptor")
    files = {}
    dirs = [[PVD + 156, ""]]
    seen = set()
    used = []
    while dirs:
        record, prefix = dirs.pop()
        area = extent(data, record)
        if area.start in seen or not area:
            raise ValueError("Invalid ISO directory")
        seen.add(area.start)
        used.append(area)
        pos = area.start
        while pos < area.stop:
            length = data[pos]
            if not length:
                pos += SECTOR - pos % SECTOR
                continue
            if (length < 34 or pos + length > area.stop or pos % SECTOR + length > SECTOR
                    or data[pos + 32] + 33 > length or data[pos + 25] & 0x80):
                raise ValueError("Malformed ISO record")
            raw = data[pos+33:pos+33+data[pos+32]]
            if raw not in [b"\0", b"\1"]:
                name = prefix + raw.decode("ascii").removesuffix(";1")
                if data[pos+25] & 2:
                    dirs.append([pos, name + "/"])
                else:
                    if name in files:
                        raise ValueError("Duplicate ISO entry")
                    files[name] = pos
                    region = extent(data, pos)
                    if region:
                        used.append(region)
            pos += length
    end = 0
    for area in sorted(used, key=lambda item: item.start):
        if area.start < end:
            raise ValueError("Overlapping ISO extents")
        end = area.stop
    if not {BOOT, "SYSTEM.CNF", "VIDMODE.BIN"} <= files.keys():
        raise ValueError("Incomplete PS2 disc")
    mode = payload(data, files, "VIDMODE.BIN")
    if len(mode) != 16 or mode[:6] != b"HVMR\x01\0" or mode[6] > 1:
        raise ValueError("Invalid PS2 video mode")
    region = "PAL" if mode[6] else "NTSC"
    config = f"BOOT2 = cdrom0:\\{BOOT};1\r\nVER = 1.00\r\nVMODE = {region}\r\n"
    if payload(data, files, "SYSTEM.CNF") != config.encode("ascii"):
        raise ValueError("Invalid SYSTEM.CNF")
    return files


def executable(elf):
    """Accept the native loop's little-endian ELF32 MIPS executable."""
    code = elf.read_bytes()
    if len(code) < 52 or code[:7] != b"\x7fELF\x01\x01\x01" or code[16:20] != b"\x02\0\x08\0":
        raise ValueError("Expected a PS2 ELF")
    return code


@lru_cache(maxsize=1)
def model(image, modified):
    """Check each file against the builder's extracted disc once per ISO revision."""
    data = image.read_bytes()
    entries = inspect(data)
    disc = image.parent / "disc"
    expected = {p.relative_to(disc).as_posix(): p for p in disc.rglob("*") if p.is_file()}
    if expected.keys() != entries.keys():
        raise ValueError("ISO file list differs from staged disc")
    for name, path in expected.items():
        if payload(data, entries, name) != path.read_bytes():
            raise ValueError(f"Staged disc mismatch for {name}")
    return [data, entries]


def preview(elf, folder):
    """Write a complete ISO with the new ELF and unchanged asset locations."""
    data, entries = model(MODEL, MODEL.stat().st_mtime_ns)
    code = executable(elf)
    record = entries[BOOT]
    old = extent(data, record)
    start = old.start
    slot = (len(old) + SECTOR - 1) // SECTOR * SECTOR
    result = bytearray(data)
    if len(code) > slot:
        # Append a new extent without shifting any existing file or directory.
        result[start:start+slot] = bytes(slot)
        start = len(result)
        result.extend(code)
        result.extend(bytes(150 * SECTOR + (-len(code)) % SECTOR))
        result[PVD+80:PVD+88] = both(len(result) // SECTOR)
        result[record+2:record+10] = both(start // SECTOR)
    else:
        result[start:start+len(code)] = code
        result[start+len(code):start+slot] = bytes(slot - len(code))
    result[record+10:record+18] = both(len(code))
    image = folder / "game.iso"
    with image.open("xb+") as stream:
        stream.write(result)
        stream.seek(start)
        if stream.read(len(code)) != code:
            raise ValueError("Embedded ELF differs from native output")
    return image


def verify(image, elf):
    """Reparse the new disc and compare the ELF and all packaged content."""
    template, before = model(MODEL, MODEL.stat().st_mtime_ns)
    data = image.read_bytes()
    entries = inspect(data)
    code = executable(elf)
    if entries.keys() != before.keys():
        raise ValueError("ISO file list changed")
    for name in entries:
        expected = code if name == BOOT else payload(template, before, name)
        if payload(data, entries, name) != expected:
            raise ValueError(f"Incorrect ISO payload {name}")
    return dict(platform="ps2", files=len(entries), imageBytes=len(data),
                elfOffset=extent(data, entries[BOOT]).start, elfSha256=sha256(code).hexdigest(),
                imageSha256=sha256(data).hexdigest(), templateSha256=sha256(template).hexdigest())


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("elf", type=Path)
    parser.add_argument("folder", type=Path)
    args = parser.parse_args()
    print(json.dumps(verify(preview(args.elf, args.folder), args.elf)))
