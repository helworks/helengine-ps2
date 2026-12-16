"""Validate Linux PCSX2 GS JSONL offline and summarize decoded traffic."""
import argparse
import hashlib
import json
from pathlib import Path


def unique_object(pairs: list) -> dict:
    """<summary>Reject duplicate keys before a JSON parser can hide ambiguous counters.</summary>"""
    result = dict(pairs)
    if len(result) != len(pairs):
        raise ValueError("duplicate key")
    return result


def check(actual: dict, expected: dict) -> None:
    """<summary>Compare exact event keys and types so booleans cannot pass as counts.</summary>"""
    if actual != expected or any(type(actual[k]) is not type(v) for k, v in expected.items()):
        raise ValueError("event fields disagree with decoded data or cumulative totals")


def number(value: int, limit: int) -> int:
    """<summary>Require an unsigned integer in the trace field's exact domain.</summary>"""
    if type(value) is not int or not 0 <= value < limit:
        raise ValueError("out of range integer")
    return value


def transfer(row: dict, totals: dict, tags: list, remaining: list, formats: dict, digest) -> None:
    """<summary>Reconstruct GIFtag positions in each path across fragmented transfers.</summary>"""
    raw = bytes.fromhex(row["hex"])
    path = number(row["path"], 4)
    size = len(raw)
    if not 0 < size <= 16 << 20 or size % 16:
        raise ValueError("invalid quadword count")
    totals["commands"] += 1
    check(row, dict(event="transfer", command=totals["commands"], path=path, size=size, hex=raw.hex()))
    offset = remaining[path]
    for tag in tags:
        if offset + 16 > size:
            raise ValueError("unexpected GIFtag within payload")
        header = raw[offset:offset+16]
        check(tag, dict(event="tag", command=totals["commands"], path=path, offset=offset,
                        hex=header.hex()))
        bits = int.from_bytes(header[:8], "little")
        loops = bits & 0x7fff
        mode = (bits >> 58) & 3
        registers = (bits >> 60) or 16
        words = loops
        if mode == 0:
            words = loops * registers
        elif mode == 1:
            words = (loops * registers + 1) // 2
        formats[["packed", "reglist", "image", "image2"][mode]] += 1
        offset += (1 + words) * 16
    if offset < size:
        raise ValueError("missing GIFtag")
    remaining[path] = offset - size
    totals["bytes"] += size
    totals["tags"] += len(tags)
    tags.clear()
    digest.update(raw)


def validate(path: Path, partial: bool = False) -> dict:
    """<summary>Verify transfer contents, GS draw submissions and every MTGS boundary.</summary>"""
    if path.stat().st_size > 512 << 20:
        raise ValueError("oversize trace")
    totals = dict(fields=0, commands=0, bytes=0, tags=0, draws=0, indices=0)
    formats = dict(packed=0, reglist=0, image=0, image2=0)
    primitives = [0] * 8
    remaining = [0] * 4
    pending = []
    ticks = -1
    sealed = False
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for number_line, line in enumerate(iter(lambda: stream.readline((32 << 20) + 512), b""), 1):
            try:
                if sealed or not line.endswith(b"\n"):
                    raise ValueError("data after end or incomplete record")
                row = json.loads(line.decode("ascii"), object_pairs_hook=unique_object)
                kind = row["event"]
                if number_line == 1:
                    check(row, {"event": "start", "schema": "helworks.ps2.gif.v1"})
                elif kind == "tag":
                    if len(pending) >= 1 << 20 or len(row["hex"]) != 32:
                        raise ValueError("invalid GIFtag")
                    pending.append(row)
                elif kind == "transfer":
                    transfer(row, totals, pending, remaining, formats, digest)
                elif kind == "draw":
                    primitive = number(row["primitive"], 8)
                    indices = number(row["indices"], 1 << 32)
                    if not indices:
                        raise ValueError("empty GS draw")
                    totals["draws"] += 1
                    totals["indices"] += indices
                    primitives[primitive] += 1
                    check(row, dict(event="draw", draw=totals["draws"], primitive=primitive,
                                    indices=indices))
                elif kind == "vsync":
                    if pending or number(row["ticks"], 1 << 64) <= ticks:
                        raise ValueError("incomplete transfer or non-increasing EE cycles")
                    ticks = row["ticks"]
                    totals["fields"] += 1
                    check(row, dict(event="vsync", ticks=ticks, field=number(row["field"], 2),
                                    written=bool(row["written"]), **totals))
                elif kind == "end":
                    check(row, dict(event="end", **totals))
                    sealed = True
                else:
                    raise ValueError("unexpected event, writer error or capture limit")
            except (KeyError, TypeError, ValueError) as error:
                raise ValueError(f"record {number_line}: {error}") from error
    if pending or (not sealed and not partial):
        raise ValueError("unmatched GIFtag or missing end record")
    if not totals["fields"] or not totals["draws"] or not totals["tags"]:
        raise ValueError("need at least one VSync, one draw and one GIFtag")
    return dict(**totals, complete=sealed, lastTicks=ticks, commandBytesSha256=digest.hexdigest(),
                formats=formats, primitives=primitives, pendingPayloadBytes=remaining)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    parser.add_argument("--partial", action="store_true", help="allow missing process exit record")
    options = parser.parse_args()
    try:
        print(json.dumps(validate(options.log, options.partial), sort_keys=True))
    except (ValueError, OSError) as failure:
        parser.error(str(failure))
