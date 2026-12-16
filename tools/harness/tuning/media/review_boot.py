"""Validate native timing samples and paired Demo Disc media observations."""
import json
from pathlib import Path
import re
import sys

from boot import FRAMES, profile, trial
from timing import decode, require


def delays(log, speed):
    """Recompute sampled IOP cycles, rejecting incomplete or malformed receipts."""
    samples = {"read": [], "seek": []}
    pattern = rb"HELWORKS_PS2_MEDIA (read|seek) (\d+) (\d+) (\d+)"
    for operation, before, factor, after in re.findall(pattern, log):
        a, b, c = int(before), int(factor), int(after)
        require(b == int(speed) and c == (a + b - 1) // b, "invalid device timing")
        samples[operation.decode()].append([a, c])
    require(len(samples["read"]) == 32 and samples["seek"], "incomplete CDVD trace")
    require(sum(map(len, samples.values())) == log.count(b"HELWORKS_PS2_MEDIA "),
            "malformed CDVD timing")
    return samples


def run(path, speed):
    """Cross-check emulator launch, timing records, GS progress and frozen observations."""
    report = decode((path / "boot.json").read_bytes())
    require(report["profile"] == profile(speed) and report["host"] == trial.HOST and
            report["disc"] == trial.REPLAY and report["ranking_eligible"] is False, "wrong profile")
    for key in ("host.log", "journal.jsonl", "gif.jsonl"):
        require(trial.digest(path / key) == report["hashes"][key], f"modified {key}")
    journal = [decode(line) for line in (path / "journal.jsonl").read_bytes().splitlines()]
    launch = journal[0]["response"]
    require(launch["launch_id"] == report["launch"] and journal[0]["params"]["sound"] is False and
            journal[-1]["response"]["stopped"] is True, "incomplete cold boot")
    frames = [r["response"]["frame"] for r in journal
              if r["method"] == "status" and r["response"]["state"] == "frozen"]
    reads = report["readings"]
    require([r["frame"] for r in reads] == FRAMES and
            [r["native"] for r in reads] == frames[-len(reads):] == FRAMES, "wrong frame samples")
    steps = [r["response"] for r in journal if r["method"] == "step"]
    require([s["advanced"] for s in steps if s["status"] == "completed" and
             s["state"] == "frozen"] == [b-a for a, b in zip([0] + FRAMES, FRAMES)],
            "unexpected step advances")
    samples = delays((path / "host.log").read_bytes(), speed)
    with (path / "gif.jsonl").open("rb") as trace:
        fields = [e for e in map(decode, trace) if e["event"] == "vsync"]
    require(len(fields) == FRAMES[-1] and [e["fields"] for e in fields] == list(range(1, len(fields) + 1)),
            "missing GS fields")
    require(fields[-1]["draws"] > 0, "no GS drawings during boot")
    first = next(e["fields"] for e in fields if e["draws"])
    return dict(run=path.name, launch=report["launch"], first_draw=first, fields=len(fields),
                native=frames[-len(reads):], draws=fields[-1]["draws"], rgb=[r["pixels"]["rgb"] for r in reads],
                read_samples=len(samples["read"]), seek_samples=len(samples["seek"]),
                first_read=samples["read"][0], first_seek=samples["seek"][0])


def review(root):
    """Report each independent launch so divergent trials remain visible."""
    runs = [run(root / f"dvd{speed}{rep}", speed)
            for speed in ("1", "4", "16") for rep in ("A", "B")]
    require(len({r["launch"] for r in runs}) == 6, "duplicate launches")
    return dict(host=trial.HOST, disc=trial.REPLAY, frames=FRAMES,
                ranking_eligible=False, runs=runs)


if __name__ == "__main__":
    print(json.dumps(review(Path(sys.argv[1])), indent=2))
