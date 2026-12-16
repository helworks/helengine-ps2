# PS2 instruction and memory checks

Run `python -B test_witness.py` from this directory. The tests use synthetic
ELF32 sections and PCSX2 replies in memory. They do not start an emulator.

## Stopping inside one frame

Read the unstripped little-endian MIPS ELF for the selected disc. While the
guest is frozen, call `w.arm('menu', *function(elf, MENU))`. Repeat with
`'scene'` and `SCENE` for HarnessSceneComponent. Each symbol must identify
one aligned function in an allocated executable section of EE memory.

Apply the route input and call `w.step()` once per frame. PCSX2 reports
`advanced=1` after a completed step. With `advanced=0`, the reason
`external_pause_or_debugger_stop` can indicate an unrelated pause. The
collector requires a single execution hit with the armed ID and address,
zero dropped events and matching frozen CPU registers. It checks the
complete function bytes against the ELF before calling
`on_hit(phase, registers)` and removing the breakpoint. A second step
finishes the interrupted frame with the same input. Call `w.close()`
at the deadline to reject a missing hit.

## Reading the guest

The PCSX2 bridge uses the `ee` window with addresses in
`[0x00000000, 0x02000000)`. At each update entry, `registers['cpu.a0']`
holds the component pointer. Read the component fields again at each
sample. `w.elapsed(address)` converts a little-endian double in seconds
to integer microseconds. `w.counter('scene', address)` reads the unsigned
32-bit tick. The log retains the addresses and original bytes for both.

`w.hud(component)` reads the revision and result strings.
`w.result(component)` returns the EE character address and the exact bytes
including the trailing zero. The caller checks the displayed value against
the observed tick, gain and revision. Compare the linked `PresentCode`
bytes with guest memory to identify the arithmetic used by each variant.

## Verified Code pair layout

Offsets are in bytes. The component is the low 32 bits of `cpu.a0` at
entry to the corresponding update function. Recheck these offsets after
changes to the generated classes, compiler ABI or native string library.

| Observation | Field path | Linked code used to check it |
| --- | --- | --- |
| Menu time | Follow `OwnerCore` at +8 and read the double at +448. | `Component::get_OwnerCore`, `Core::AdvanceUpdate` |
| Harness Code | Read `Scenario` at +40 and require 6. | `HarnessSceneComponent::get_Scenario` |
| Scene tick | Follow `StateValue` at +68 and read the word at +4. | `Update`, `PresentCode` |
| HUD | Follow `HeldText` at +80 or `SeenText` at +84. The string starts at +64, with its byte length at +68 and null flag at +88. | `PresentCode`, `TextComponent::set_Text` |

For the initial pair, the MIPS instruction at `PresentCode + 0x2c` is
`0x00021040` in A and `0x00021080` in B. It shifts the tick left by one
or two bits before adding the original tick and revision 1. The separate
`CodeGain` object returned by `gain_word(elf)` contains 3 or 5 respectively.
Resolve addresses from the selected ELF on each run.
