# Linear EE RAM profile for PCSX2

Run `python3 -B apply.py PATH_PCSX2` on a private copy of the modified
PCSX2 fd9d310c source tree, then rebuild the host. The transformation
checks the VTLB mapping before editing `pcsx2/Memory.cpp` and
`pcsx2/SaveState.cpp`. It adds `pcsx2/HelworksRam.h`.

## Memory model

Set `HELWORKS_PS2_RAM` in the native PCSX2 process.

- Omitted preserves the PCSX2 configuration.
- `32` requires the retail 32 MiB EE profile.
- `256` requires that same base and supplies another 224 MiB of linear
  CPU data storage. Other explicit values or an incompatible PCSX2
  extra-memory mode fail initialization.

The retail VTLB maps physical addresses `0x02000000..0x0fffffff` to
handlers for uninstalled memory. The patch backs that entire range,
including the last word before the hardware registers. The guest
uses the uncached KSEG1 alias `0xa2000000..0xafffffff`. No selector is
needed. All five original read and write widths are supported, from
8 to 128 bits. Addresses crossing either end are rejected by the backing
store. Reset clears the allocation and memory teardown releases it.

This is a CPU data extension. The native game allocator, reported
retail heap size, fastmem, DMA, IOP, and EmuCap's usual 32 MiB window
retain their original layouts. Only software using the additional
addresses benefits. Execute code and read the guest report from
ordinary EE RAM. Use the probe only on the controlled PCSX2 profiles.

The expanded profile requires a separate `eeMemory256.bin` archive
entry. It contains the native EE prefix followed by all extra bytes.
The existing required-entry check rejects a profile mismatch before
loading. An incomplete or oversized extended entry fails restoration.
Stock states continue to use `eeMemory.bin`.

## Tests and artifacts

Use a verified private Sweet Storage lease as `HELWORKS_SWEET_TEMP`,
`TMPDIR`, `TMP` and `TEMP`, using the absolute path for the relevant OS.

1. In WSL run `python3 -B test_ram.py PATH_PCSX2` on the patched copy.
   It compiles the real callbacks, writes all 58,720,256 expansion
   words and verifies them in reverse. It also checks mixed widths,
   boundaries, reset and both probe reports. Counting writer and ZIP
   substitutes check the state hooks and reject short and oversized
   entries. A full emulator save and restore needs separate validation.
2. Once variant A, the offline reference ISO and the PS2 iteration kit exist,
   run `python -B tools/harness/tuning/ram/build.py` from helengine-ps2
   on Windows. This links `probe.cpp` as an independent translation unit
   using `--wrap=gsKit_finish`. It verifies unchanged generated sources
   and compares the embedded ELF and every original asset in the ISO.
   The fixed output is `builds/helengine-ps2/ps2/harness/tuning/ram`.
3. Use `package/game.iso` in the controlled runtime. The first completed
   graphics submission tests the final word and writes distinct markers
   to seven contiguous 32 MiB slices. The next submission verifies all
   56 markers in reverse slice order. The native host emits
   `HELWORKS_PS2_RAM` records to stderr when expansion is active and when
   the read or write mask reaches 254. These masks show coverage only.
4. Read 64 bytes at `manifest.json`'s `ramOffset` in ordinary EE RAM.
   Decode 16 little-endian unsigned 32-bit words using `fieldsLE32`.
   Compare the entire record to `expected` for 256 or `unexpanded` for
   32. The signature is `PS2R256M`. Status 0 means pending, 1 written,
   2 verified, 3 final word unavailable and 4 mismatch.

The report signature is part of the loaded ELF, so seeing it alone
does not establish that gameplay started. In the initial 256 MiB
trial the report was pending at F400. At F900 both submissions had
completed, all 56 words matched, and both access masks were 254.
Use the submission and status fields to distinguish an early sample
from a completed check. The boot duration can vary across profiles.
