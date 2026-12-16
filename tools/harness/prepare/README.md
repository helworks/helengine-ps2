# PS2 Demo Disc Code Iteration inputs

The retained development pair uses **separate PS2 managed conversion**. Reproduce that path by adding `--separate-managed` to each stage invocation below. In this mode, the stock native build fails on the missing `Ps2MaterialAlphaMode.hpp` after both the CLI and platform builder have emitted the required inputs. Inspect the error before proceeding with `retain.py` for each version. A failed CLI run does not produce a verified ISO. Run `managed.py` after `save_profile.py` and use the native iteration worker with `managed.json` instead of invoking `native_outputs.py`. The 38 files listed under `units` come from 19 PS2 project sources. The six `sharedCore` files also exist byte-for-byte in the core and must only be compiled once. Use `managed.py --check` to validate those hashes.

The default stage command includes `platform-plugin.json` so the official builder can process the platform project in the same pipeline. The commands below describe this full-build path.

Use Windows PowerShell from the PS2 repository. Request a private Sweet Storage lease with the storage MCP, check it with `get_lease`, and set `HELWORKS_SWEET_TEMP` to its absolute path. The script uses the local NuGet cache, managed build CLI, converter, and the sibling PS1 routed menu helper. The official PS2 builder invokes Docker for the native ELF and xorriso for the disc.

The fixed output directory is `../builds/helengine-ps2/ps2/harness/pair`. Each build updates its A and B slots. The authored project is copied into the lease, the private menu routes through Rendering to Code Iteration, and a one-byte C# edit changes the gain from 3 to 5. The PS2 settings and original generated sources remain unchanged.

```powershell
$prep = 'tools/harness/prepare'
$project = & "$prep/new_pair.ps1"
foreach ($version in 'A','B') {
    python -B "$prep/stage.py" $project $version
    if ($LASTEXITCODE) { throw 'PS2 CLI failed' }
    python -B "$prep/retain.py" $project $version
    if ($LASTEXITCODE) { throw 'Staged PS2 inputs failed validation' }
}
$cache = (Resolve-Path "$project/A/cache/v2/*/b/ps2/Debug/debug").Path
python -B "$prep/save_profile.py" $cache
if ($LASTEXITCODE) { throw 'Profile export failed' }
python -B "$prep/verify.py" $project
if ($LASTEXITCODE) { throw 'Source and scene verification failed' }
python -B "$prep/native_outputs.py" $project
if ($LASTEXITCODE) { throw 'Native pair verification failed' }
python -B "$prep/gameplay.py"
python -B "$prep/test_gameplay.py"
```

The retained `staged-content` mirrors the builder's runtime inputs, excluding the cook fingerprint cache. The generated runtime catalogs bind both scene IDs to PS2 disc paths. Run `verify.py` and `native_outputs.py` without arguments to recheck the respective receipts after the lease is released. The native check reads each ISO extent and compares all files except the boot ELF across discs.

The local incremental interface is `with gameplay.Compiler() as worker`, then `worker.build(index, sources)` for a directory containing the two Harness C# files. Consume the four C++ files before the context exits. The initial A conversion must match the full CLI. Runtime feature and interface changes outside the reviewed gain edit require a new full build.
