"""Observe a paired media profile only inside runtime/run.sh on the PS2 Demo Disc."""
import argparse
import os
from pathlib import Path
import shutil
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import trial
from timing import require


def profile(speed):
    """Keep stock clocks and memory, varying only the two optical drive delays."""
    return dict(HELWORKS_PS2_DVD_READ=speed, HELWORKS_PS2_DVD_SEEK=speed,
                HELWORKS_PS2_CPU="100", HELWORKS_PS2_GPU="100", HELWORKS_PS2_RAM="32",
                HELWORKS_PS2_MEDIA_TRACE="1")


FRAMES = [150, 300, 450]


def observe(guest):
    """Distinguish completed frame advances from PCSX2's independent status counter."""
    from presentation import Presentation, image
    readings = []
    view = Presentation(guest.pid)
    try:
        view.place(0)
        guest.input([])
        for frame in FRAMES:
            result = guest.step(frame - guest.frame)
            status = guest.call("status")
            require(result["reason"] == "requested_count" and status["state"] == "frozen" and
                    status["runtime_instance"]["launch_id"] == guest.generation, "wrong boundary")
            rgb = view.rgb()
            pixels = image(*rgb)
            require(view.rgb() == rgb, "unstable pixels")
            readings.append(dict(frame=frame, native=status["frame"], pixels=pixels))
            print(frame, status["frame"], pixels["rgb"][:12], flush=True)
    finally:
        view.close()
    return readings


def publish(staged, output):
    """Publish a completed trial into its fixed slot, committing the report last."""
    output.mkdir(parents=True, exist_ok=True)
    require(output.resolve() == output, "invalid media evidence directory")
    for name in ("host.log", "mcp.log", "journal.jsonl", "gif.jsonl", "boot.json"):
        target = output / name
        require(not target.is_symlink() and (not target.exists() or target.stat().st_nlink == 1),
                "unsafe evidence target")
        shutil.copyfile(staged / name, target)


def main():
    """Capture isolated emulator receipts, GS events and stable hashes of internal frames."""
    from ps2session import cold, encode
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("speed", choices=("1", "4", "16"))
    parser.add_argument("repeat", choices=("A", "B"))
    args = parser.parse_args()
    home = Path.home()
    tuning = Path(os.environ["HELWORKS_PS2_BASE"]).parent / "tuning"
    name = "dvd" + args.speed + args.repeat
    trial.stage(home, tuning)
    staged = home / "media"
    config = profile(args.speed)
    os.environ.update(config, HELWORKS_PS2_TRACE=str(home / "gif.jsonl"))
    disc = home / "ps2/r3/output/game.iso"
    with cold(disc, trial.REPLAY, staged, preview=True, host_sha=trial.HOST) as guest:
        env = Path(f"/proc/{guest.pid}/environ").read_bytes().split(b"\0")
        for key, value in config.items():
            require(f"{key}={value}".encode() in env, f"missing {key}")
        readings = observe(guest)
    trial.keep(home, staged)
    hashes = {name: trial.digest(staged / name) for name in ("host.log", "journal.jsonl", "gif.jsonl")}
    report = dict(profile=config, host=trial.HOST, disc=trial.REPLAY, launch=guest.generation,
                  readings=readings, hashes=hashes, ranking_eligible=False)
    (staged / "boot.json").write_bytes(encode(report) + b"\n")
    publish(staged, tuning / "media" / name)
    print(name, "complete", flush=True)


if __name__ == "__main__":
    main()
