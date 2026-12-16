# PS2 incremental gameplay builds

The development compiler uses the staged Demo Disc gameplay module, the local PS2SDK image and the platform Makefile. It keeps the original CLI-generated files intact. Harness-owned translation units refer to implementation files in the order listed by helengine_core_unity.cpp. The private include tree stages src/app_context_ps2.hpp as system/app_context.hpp, following the platform Makefile.

## Run

Use Python 3.11 on Windows with the local Docker image identified by IMAGE in ps2_native.py. No network access or image pull is needed. Reserve a private Sweet Storage folder with request_folder and verify it with get_lease. Set HELWORKS_SWEET_TEMP, TEMP, TMP and TMPDIR to the absolute lease path. Run from the repository root after the prepare harness stages A and B.

~~~powershell
py -3.11 -B tools/harness/iteration/test_ps2_native.py
py -3.11 -B tools/harness/iteration/ps2_native.py --prepare
py -3.11 -B tools/harness/iteration/ps2_native.py --run native A B
py -3.11 -B tools/harness/iteration/ps2_native.py --run managed --managed --elf-only A B C:\path\to\edited\Harness A
~~~

The output root is the sibling builds/helengine-ps2/ps2/harness. Each command reuses its fixed output slots. The pair folders contain CLI input evidence. The iteration/kit folder contains the fixed object archive and manifest. Each numbered slot under iteration/native or iteration/managed contains helengine_ps2.elf and a receipt. Omit --elf-only to also export a linker map. Repeat --prepare if platform sources, generated inputs, the SDK image or cold compile rules change.

## Integration

The staged platform project must also be available in pair/managed-ps2 with the pair/managed.json receipt. The separate platform conversion supplies the serializer and PS2 asset types. The harness compiles 18 implementation units from it. It omits the editor-only plugin manifest, which depends on JsonObject, and uses the shared Ps2Gs texture units from the main conversion.

The local R5900 GCC 15.2 fails internally while allocating registers in PaintContract.cpp at -O2 and in stopwatch.hpp with -O0. The two-scene build keeps the painting interfaces, PaintSurfaceService and PaintCanvasDescriptor, which Core uses. It excludes the remaining Paint-prefixed implementations from the harness inventory and records their names in manifest.json under inputs.omitted. The linker still rejects unresolved references. This kit is specific to the Demo Disc menu and gameplay scenes and cannot be used for painting sessions.

The SDK lacks the floating-point overload of std::from_chars. The private decimal.hpp provides the general-format double overload only on the affected EE toolchain. It ports the integer rounding implementation from docs/codex/platform-resume/ps2-build/from-chars-fallback.patch. The standalone test_decimal.cpp compares 700 cases to host libstdc++ including invalid inputs, ties, subnormal values, overflow and long mantissas. The test requires C++20, assertions enabled and a host implementation of floating-point std::from_chars.

## Session API

~~~python
with ps2_native.Compiler(kit=ps2_native.PRESET, rom_only=True) as compiler:
    folder = compiler.build(index, emitted)
    executable = folder / ps2_native.ELF
~~~

The emitted directory contains HarnessSceneComponent.cpp, HarnessSceneComponent.hpp, HarnessState.cpp and HarnessState.hpp. A managed edit starts with the two corresponding C# files. The resident converter checks the interface and compares A and B to their independent CLI emissions. The compiler reuses one result slot, so copy the executable before making another request. Wait for container shutdown before discarding the lease.

The fixed objects include the platform, VU programs, embedded IRX modules, four runtime manifests and the engine compiled at -O2. Each edit recompiles the component, state and component deserializer at -O0 and relinks a complete symbol-bearing EE executable. The worker precompiles stable headers and explicit template instantiations. An edit requiring a new template instantiation may fail to link. Start a session with rapid=False or --implicit to allow normal implicit generation. Optional probe and wrap arguments add a separate instrumentation translation unit and a linker wrapper.

The development layout can differ from the official stripped executable and between build modes. Derive symbol addresses from the exact ELF used for the run. The loader checks MIPS ELF32 identity, entry, load ranges, transferred file hashes and gameplay symbol names. Timings include the managed conversion when requested, native compile, link, transfer and validation. They exclude session startup, archival, disc packaging and emulator execution.

## Resident link and transfer modes

Use --incremental or incremental=True to enable the GCC 15.2 incremental LTO cache inside the session tmpfs. gsKit and related SDK libraries contain LTO inputs, so the initial warm-up performs one full link. Every subsequent request still recompiles the edited units and relinks the executable. Debug metadata records the compiler option, changing the full ELF digest. Compare program segments and repeatability within the same mode.

The optional --compact flag requires --incremental --elf-only. The corresponding Python constructor uses incremental=True, compact=True with rom_only=True. The worker compares the new ELF to the preceding image in 16 KiB blocks. A size change uses an ordinary file copy. Otherwise the host reconstructs the new image from changed pages and verifies its complete SHA-256 against the just-linked ELF. The transfer byte count covers the ELF payload and block headers. Logs and checksums travel separately.

Local validation used two sessions per transfer mode. Each session built A, B and a method edit twice. The method edit changed Tick++ to Tick += 2u. All three ELF digests repeated across sessions and transfer modes. Loadable segment hashes matched the conventional build, and the A to B difference occupied only offsets 2013424 and 3823324. The incremental median was 1.113 s across 12 C# edits. The compact run recorded 1.314 s under varying host load and sent 32,780 bytes for A to B. Compact mode reduced transfer volume without a demonstrated overall time gain. See iteration/managed/incremental.json and compact.json for individual samples.
