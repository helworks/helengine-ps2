# PlayStation 2 Demo Disc harness

The Code route starts in the Demo Disc menu, selects Rendering and then
Code Iteration. A and B have the same scene data and differ in the C# gain.
Use the separate instrumented PCSX2 only for hardware measurements.

## Prerequisites

Run the Windows commands from the PS2 repository. Use a private Sweet
Storage reservation and verify its owner and expiration. Set
HELWORKS_SWEET_TEMP, TEMP, TMP, TMPDIR and DOTNET_CLI_HOME to its absolute
path. Use the corresponding /mnt/c/sweet-temp path for HELWORKS_SWEET_TEMP
inside the Ubuntu 24.04 WSL distribution. Keep the reservation while the
interactive session or its controls are running. The fixed build directory
is ../builds/helengine-ps2/ps2/harness.

1. Use `stage.py --separate-managed` and then `managed.py` as described in
   the retained build procedure. Prepare both [managed conversions](prepare/README.md) and the separate
   managed PS2 platform project. Keep the four generated gameplay units
   identical to the independent conversions.
2. Build the [native kit](iteration/README.md) and the unstripped EE ELF
   for each variant. The PS2SDK image is pinned by digest.
3. Use the [disc packager](disc/README.md) to write game.iso next to
   helengine_ps2.elf in iteration/native/00 and iteration/native/01 in
   the build directory. Both discs use the same ISO template.
4. Restore the private host prerequisites below. In WSL check them with
   `bash tools/harness/runtime/run.sh --check`.

The runtime requires two archives under the fixed runtime build directory
matching runtime/archives.sha256. The pinned archive contains the Timeline
frame-native-3 PCSX2 host, resources, translations, sidecar and repo
snapshot, emucap-mcp d1d301c, the PCSX2 bridge and the R3 reference disc.
The dependencies archive contains the matching Linux loader, system and
Qt libraries, XCB plugins and software rendering libraries. Reuse the
Xvfb files in ../builds/helengine-n64/code-runtime-20261216/deps matching
runtime/display.sha256. The launch script verifies the existing local PS2
BIOS in ../builds/helengine-ps2/ps2/rot/pcsx2/bios. None of these inputs
are distributed in this repository or on the public site.

The launcher runs Xvfb in private mount and network namespaces. It uses
tmpfs mounted under the reservation and a short internal bind mount for
the PINE socket. The host receives sound=false, with dummy SDL audio,
no Pulse server and no sound devices. Only the PCSX2-owned game region
is read. The private display and emulator exit with the worker.

## Measure an edit

~~~powershell
py -3.11 -B tools/harness/iteration/replay.py --run edits A B position minus gain-7 double A
py -3.11 -B tools/harness/iteration/compare_cold.py edits controls
py -3.11 -B tools/harness/iteration/compare_cold.py edits controls --offline
~~~

In continuous mode, replace the variant list with --stdin. Send one variant
name or path to a directory containing the two Harness C# sources per line.
Close stdin to release workers. The two names above are fresh directories
within the lease. Preserve the reviewed summary before releasing it.
Setup is measured once. Per-edit times begin before writing C# and include
conversion, compilation, link, ELF transfer, ISO packaging and the request
to the live guest. The response includes the digest of the target ISO and
the digest of the disc actually mounted in PCSX2.

See the [local measurements and control runs](iteration/MEASUREMENTS.md).
The preview can keep two booted guests. Only reviewed EE words within
a compatible image may change, at most 256 bytes per request. The worker
restores the original state, verifies the CPU, reads the old words, writes
the replacements and checks the active function. Other layouts take a
new boot. Compare each distinct image to a separate launch that uses
neither load_state nor write_memory. Both paths save once at frame 773
to align the effect of a save on scheduling. Checks include the scene hit, tick,
HUD values, CPU registers and the displayed RGB digest.

## Proof

The independent Code proof uses four complete launches and one game
image per step. PCSX2 starts frozen at frame zero. The capture always
uses the reference build. Run the following in the private WSL setup,
then follow the [offline review](proof/README.md).

~~~bash
bash tools/harness/runtime/run.sh -- tools/harness/runtime/record.py ps2-code-local
~~~

The proof directory is fixed. Preserve accepted evidence before replacing
a run. Only the two reviewed clips, manifest, timeline and public receipt
belong on the site. The emulator, BIOS, game images, raw observations and
debug logs remain private.
