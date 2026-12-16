# PlayStation 2 Code proof

Run the offline producer and reviewer from the PS2 repository on Windows.
They read preserved EmuCap and Code journals without starting PCSX2 or
capturing a screen. The live session imports `events.Log` to record evidence
while the game is running.

## Commands

Use Python 3.11 or later with Pillow, Node.js, the sibling helworks.github.io
checkout and FFmpeg with ffprobe, libx264rgb, libx264 and libx265. Set
`HELWORKS_SWEET_TEMP` to the verified absolute path of a private Sweet Storage
lease. The tests and temporary encodes need write access to that folder.
Set `$public` to a separate local staging path on the same volume, outside
the site. Keep it under the lease if it is temporary.

```powershell
$run = (Resolve-Path ../builds/helengine-ps2/ps2/harness/proof).Path
python -B tools/harness/runtime/test_code_server.py
python -B tools/harness/proof/test_proof.py
python -B tools/harness/proof/ps2_proof.py build $run $public
python -B tools/harness/proof/ps2_proof.py review $run $public
```

Build validates a candidate in Sweet Storage before installing either
directory. It swaps only recognized PS2 Code proof directories, reversing a
partial installation on failure. In case rollback itself fails, keep the
lease and inspect the recovery path in the error. Close tools holding files
open before retrying. Review is read-only for the evidence and staged
presentation. It re-encodes both clips in the lease for byte comparison, so
use the same FFmpeg build and machine. Neither command publishes files.

## Preserved inputs and outputs

Keep the fixed layout under `builds/helengine-ps2/ps2/harness`. Requests
identify the original WSL paths.

- `pair/pair.json` and `iteration/disc/model/game.iso` supply the
  reviewed build metadata and disc template.
- `iteration/native/{00,01}` holds `game.iso` and the associated
  `helengine_ps2.elf` for A and B. The disc verifier compares the boot file
  with the supplied executable and every other payload with the template.
- `proof` holds `manifest.json`, `recording.json`, `code.jsonl` and
  `A1`, `A2`, `B1`, `B2`. Each launch contains `journal.jsonl`,
  `observations.json`, `events.jsonl` and a numbered PNG for each completed
  step in `frames`.
- `proof/bundle` contains the lossless RGB master, both presentation clips,
  full run timeline, full receipt, private manifest and projected timeline.
  Preserve it together with the source evidence.
- The five public files are `clip.mp4`, `clip-h264.mp4`, `manifest.json`,
  `timeline.json` and `receipt.json`. Copy reviewed durable outputs to the
  intended destination before releasing the lease.

## Verification

The external policy binds the staged pair, input route and ISO hashes.
Each run has 43 checks. A1 records the route. A2 replays the same disc, then
B1 and B2 repeat the recording on the second disc. Each of the four refusals
is followed by another frozen status and a read of the result in EE memory.
The verifier checks all 18 Code exchanges, including the guest generation
and first changed image. Each version must repeat its frames and result.

The EE clock counts completed steps from the initial frozen state. A debug
stop with zero advance consumes no image. At both instruction stops, the
reviewer checks the MIPS function bytes, PC and component pointer in a0.
Counter reads are little-endian. The menu uses elapsed time in microseconds.
The scene uses the game tick. The displayed RESULT string must agree with
the observed tick, gain and revision.

The reviewed route has 840 completed steps per launch. It holds Cross on
steps 731–735 and 751–755 and leaves all buttons released elsewhere.
The 824×544 game crop produces 3,360 samples over 56 seconds at 60 fps.
The video uses guest time across four launches and excludes host delays.
The master must decode to the complete ordered RGB sequence. Both silent
presentations retain one sample per completed step. Each HEVC or H.264 file
must fit within 2,000,000 bytes. The site validator checks the full bundle
and player projection before installation. Raw commands, guest memory and
local paths remain private.
