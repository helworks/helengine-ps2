// Link this translation unit with -Wl,--wrap=gsKit_finish.
#include <cstdint>

/// <summary>Guest data words and report fields use EE little-endian byte order.</summary>
using Word = std::uint32_t;

extern "C" {
/// <summary>Preserve the normal graphics submission completion call.</summary>
void __real_gsKit_finish();

/// <summary>One cache line in native EE RAM with field order defined in manifest.json.</summary>
alignas(64) volatile Word ps2_ram_report[16] = {
    0x52325350u, 0x4d363532u, 0, 0, 0, 2166136261u, 0, 0,
    0, 0xffffffffu, 0, 0, 0, 0, 32, 0
};
}

namespace {
/// <summary>Sample the start, 64 KiB edge, midpoint and final words in each 32 MiB slice.</summary>
constexpr Word Offsets[] = {0, 4, 0xfffc, 0x10000, 0xfffffc, 0x1000000, 0x1fffff8, 0x1fffffc};

#ifdef HELWORKS_PS2_RAM_TEST
/// <summary>Use the patched VTLB handler directly for offline testing.</summary>
Word Read(Word offset) { return nullRead32(offset); }
/// <summary>Forward test writes at the physical address seen by the VTLB.</summary>
void Write(Word offset, Word value) { nullWrite32(offset, value); }
#else
/// <summary>Use the KSEG1 alias to bypass caching and user TLB mappings.</summary>
Word Read(Word offset) {
    return *reinterpret_cast<volatile Word*>(0xa0000000u + offset);
}
/// <summary>Issue an uncached store to the selected physical EE address.</summary>
void Write(Word offset, Word value) {
    *reinterpret_cast<volatile Word*>(0xa0000000u + offset) = value;
}
#endif

/// <summary>Use a bijective 32-bit marker to expose aliases between any two tested words.</summary>
Word Marker(Word offset) {
    return (offset * 0x9e3779b1u) ^ 0x613cfd17u;
}

/// <summary>Record the first divergent physical location and count all failures.</summary>
void Check(Word physical, Word actual) {
    const Word expected = Marker(physical);
    if (actual == expected) return;
    volatile Word* r = ps2_ram_report;
    if (r[4] == 0) {
        r[9] = physical >> 25;
        r[10] = physical;
        r[11] = expected;
        r[12] = actual;
    }
    r[4] = r[4] + 1;
}

/// <summary>Write all slices first, then verify in reverse after another graphics submission.</summary>
void Sample() {
    volatile Word* r = ps2_ram_report;
    if (r[2] >= 2) return;
    r[13] = r[13] + 1;
    if (!r[2]) {
        // Retail PCSX2 discards this store and returns zero from the null handler.
        constexpr Word last = 0x0ffffffc;
        Write(last, Marker(last));
        if (Read(last) != Marker(last)) {
            r[2] = 3;
            return;
        }
        r[15] = Marker(0);
        for (Word slice = 1; slice <= 7; ++slice) {
            for (Word local : Offsets) {
                const Word physical = (slice << 25) + local;
                Write(physical, Marker(physical));
            }
            r[8] = r[8] | (1u << slice);
        }
        r[2] = 1;
        return;
    }
    for (Word slice = 7; slice; --slice) {
        for (Word local : Offsets) {
            const Word physical = (slice << 25) + local;
            const Word actual = Read(physical);
            Check(physical, actual);
            r[5] = (r[5] ^ actual) * 16777619u;
            r[6] = r[6] + 1;
        }
        r[3] = r[3] + 1;
        r[7] = r[7] | (1u << slice);
    }
    Check(0, r[15]);
    if (!r[4]) r[14] = 256;
    r[2] = r[4] ? 4 : 2;
}
}

/// <summary>Check RAM after two distinct completed submissions and forward every call.</summary>
extern "C" void __wrap_gsKit_finish() {
    __real_gsKit_finish();
    Sample();
}
