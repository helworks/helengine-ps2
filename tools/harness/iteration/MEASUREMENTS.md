# PS2 local iteration results

Measured on December 16, 2026 with the Demo Disc, a resident Roslyn worker,
the local PS2SDK container, and isolated PCSX2 on Ubuntu 24.04 under WSL.
[Individual timings](samples.json) include both busy sessions. The host was
shared with other work. These numbers measure developer latency, not game FPS.

| Series | Setup | Compatible edits | C# to ISO median | C# to result median | Slowest compatible result | Cold result median |
|---|---:|---:|---:|---:|---:|---:|
| Gain and position | 14.15 s | 12 | 1.42 s | 2.71 s | 5.20 s | 9.74 s (one boot) |
| Mixed edits 1 | 23.56 s | 8 | 2.43 s | 4.61 s | 5.63 s | 10.64 s (7 boots) |
| Mixed edits 2 | 23.24 s | 8 | 2.40 s | 4.73 s | 8.68 s | 18.21 s (7 boots) |

The setup column covers opening all three workers once. Each observation
starts before the source edit and includes conversion, native build, linking,
verified ELF transfer, ISO generation and hashing, then execution to frame
790 and readback. All 43 observations agreed with independent launches for
the corresponding ten distinct ISOs. The two later series reused the same
set of control observations, with a fresh worker and preview guest each time.

## Reproduce

Follow the [build and runtime instructions](../README.md) first.

~~~powershell
$it = 'tools/harness/iteration'
py -3.11 -B "$it/replay.py" --run edits A B position minus gain-7 gain-4 gain-9 gain-13 double gain-2 B double A minus A
py -3.11 -B "$it/compare_cold.py" edits controls
py -3.11 -B "$it/replay.py" --run interactive A B position A position B A B position B A position A
py -3.11 -B "$it/compare_cold.py" interactive controls --offline
~~~

Every cold control launches its own disc from before instruction one. Both
paths request one save at frame 773 because even saving can affect EE
scheduling. Only the compatible preview can load that checkpoint and edit
RAM. The control reviewer rejects any load or write in the cold journal.
It compares the scene breakpoint, all 35 registers, tick, gain, result and
displayed RGB hash. Each step uses a separate digest for the newly built
target disc and the original mounted image.

The shortcut permits just the measured C# gain values and one horizontal
offset edit against the pinned source pair. Eligibility also requires an
existing matching image layout and the verified EE word range. The two
slots fill on demand. An arbitrary change, even an operator change in the
same function, gets a full boot. In a rejected pilot, replacing addition
with subtraction preserved the image and result but changed the final PC
relative to three independent controls. That edit now always boots. This
preview is for iteration only. The public Code run uses four fresh boots,
no patches, and 840 captured steps in each.
