# Linux PCSX2 GIF and GS trace

Run `python3 -B tools/harness/tuning/trace/apply.py PATH_PCSX2` on a disposable copy
of PCSX2 fd9d310ccbb6b8b62c976da8886a3c8fd3a10ff3 with the EmuCap patch set, before
compiling. The installer checks all anchors in pcsx2/GS/GSState.cpp and pcsx2/MTGS.cpp,
then installs one shared header and the hooks. It rejects a second application.

Set `HELWORKS_PS2_TRACE` to a **new absolute path** such as a private run directory's
gif.jsonl. Create the parent directory first. The writer uses exclusive creation and
reports an invalid or occupied path on stderr. An empty or absent variable disables
capture. Use a fresh process from cold boot for each sample. Keep the logs private
since they contain game data. Record wall-time comparisons separately with tracing
disabled because file I/O and synchronization affect host scheduling.

## JSONL records

The stream starts with `start` and schema `helworks.ps2.gif.v1`.

* `tag` captures the 16 guest bytes at each GSState::Transfer call to GIFPath::SetTag.
  The zero-based byte offset and one-based command number associate it with a later
  `transfer` record. Draw events can appear between these records.
* `transfer` contains the consumed guest bytes in hexadecimal at the same boundary as
  the PCSX2 GS dump. Each nonempty transfer counts as one command. A transfer can
  contain several tags or continue a previous payload. Path is the GSState template
  index from 0 through 3. The common GSgifTransfer entry uses index 3, so it cannot
  identify which original DMA channel supplied the data.
* `draw` records GSState submissions immediately before Draw(), after the skip_draw
  depth test. Primitive is the GS PRIM field. Indices counts entries in the index
  buffer. Backend batching, culling and the final pixels are outside this trace.
* `vsync` is emitted and flushed after GSvsync on the MTGS thread. Ticks are the
  EE cpuRegs.cycle sampled at PostVsyncStart on the posting thread. A private table
  keyed by the ring slot pairs the two callbacks without writing to the ring.
  Field and written identify the page flip field and register-write flag.
  Fields, commands, bytes, tags, draws and indices are cumulative.
* `end` reports totals on normal process exit. A missing timestamp emits `error`.
  The writer emits `limit` and stops if a transfer exceeds 16 MiB or the next
  record would exhaust the 512 MiB log budget including closure space.

## Offline checks

Run `python3 -B tools/harness/tuning/trace/validate.py LOG.jsonl` or import
`validate(Path(log), partial=False)`. The validator requires a draw, a tag and a
VSync. It checks tag offsets and raw bytes against each transfer, reconstructs
little-endian PACKED, REGLIST, IMAGE and IMAGE2 payload lengths independently per
path, checks cumulative counters and requires increasing EE cycles. Use cold boots
without resets or savestate restores. Such discontinuities can change the parser
or clock state outside this log.

The summary includes commandBytesSha256 over concatenated transfer bytes,
formats by GIFtag mode, primitive counts by GS PRIM and pendingPayloadBytes by
path. A pending payload can span a VSync. The digest omits timing, path and draw
metadata. It cannot establish visual equivalence.

`--partial` permits a missing exit record and reports complete=false. Malformed
records and explicit error or limit events remain failures. For managed stops,
preserve and hash the original file. If the last line was interrupted, check for
writer errors, then validate a separate prefix ending at the last complete
`{"event":"vsync",` line. Report the prefix hash and excluded byte count.
This describes the verified prefix only.

For standalone tests, point HELWORKS_SWEET_TEMP, TMPDIR, TMP and TEMP at a verified
private Sweet Storage reservation. Run `python3 -B tools/harness/tuning/trace/test_trace.py -v`
with Linux g++ and C++20. The test compiles two minimal translation units with
the actual hooks and exercises fragments, VSync, disabled output, duplicate installation,
exclusive file creation and corrupted records without running PCSX2.
