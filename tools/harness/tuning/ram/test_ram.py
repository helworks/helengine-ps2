"""Test the real patched EE callback bodies, without starting PCSX2."""
import argparse
import os
from pathlib import Path
import subprocess

PREAMBLE = r'''
#include <cassert>
#include <immintrin.h>
#include "HelworksRam.h"
using u32 = std::uint32_t;
using mem8_t = std::uint8_t;
using mem16_t = std::uint16_t;
using mem32_t = std::uint32_t;
using mem64_t = std::uint64_t;
using r128 = __m128i;
#define RETURNS_R128 r128
#define TAKES_R128
#define r128_zero _mm_setzero_si128
#define MEM_LOG(...)
'''

TEST = r'''
#define HELWORKS_PS2_RAM_TEST
#include "probe.cpp"

/// <summary>Count the original graphics calls independently of the probe state.</summary>
static unsigned Calls = 0;
/// <summary>Replace the graphics library in this isolated exercise of the wrapper.</summary>
extern "C" void __real_gsKit_finish() { ++Calls; }

/// <summary>Exercise all 224 MiB in descending order after writing distinct ascending data.</summary>
int main()
{
    constexpr u32 base = 32u << 20;
    constexpr u32 limit = 256u << 20;
    assert(HelworksEE.Open(nullptr, base) && !HelworksEE.Active());
    assert(!HelworksEE.Open("0256", base) && !HelworksEE.Open("257", base));
    assert(!HelworksEE.Open("256", 128u << 20));
    assert(HelworksEE.Open("32", base) && !HelworksEE.Active());
    VerifyState();
    __wrap_gsKit_finish();
    assert(ps2_ram_report[2] == 3 && ps2_ram_report[13] == 1);
    ps2_ram_report[2] = 0;
    ps2_ram_report[13] = 0;
    assert(HelworksEE.Open("256", base));
    VerifyState();
    assert(HelworksRam::Bytes == 224u << 20);
    for (u32 addr = base; addr < limit; addr += 4)
        nullWrite32(addr, addr ^ 0xa9af3665u);
    for (u32 addr = limit; addr > base; addr -= 4)
        assert(nullRead32(addr - 4) == ((addr - 4) ^ 0xa9af3665u));
    nullWrite8(base, 0xd5);
    nullWrite16(base+2, 0x5511);
    assert(nullRead8(base) == 0xd5 && nullRead16(base+2) == 0x5511);
    nullWrite64(limit-8, UINT64_C(0x8899aabbccddeeff));
    assert(nullRead32(limit-4) == 0x8899aabb);
    assert(nullRead64(limit-8) == UINT64_C(0x8899aabbccddeeff));
    const r128 marker = _mm_set_epi32(4, 3, 2, 1);
    nullWrite128(limit-16, marker);
    assert(_mm_movemask_epi8(_mm_cmpeq_epi8(nullRead128(limit-16), marker)) == 65535);
    assert(nullRead32(limit-4) == 4);
    nullWrite128(limit-15, _mm_setzero_si128());
    nullWrite32(0xfffffffeu, 0);
    assert(nullRead32(base-1) == 0 && nullRead32(limit) == 0 && nullRead32(limit-4) == 4);
    assert(HelworksEE.Open("256", base));
    assert(nullRead32(base) == 0 && nullRead32(limit-4) == 0);
    __wrap_gsKit_finish();
    assert(ps2_ram_report[2] == 1 && ps2_ram_report[8] == 254);
    __wrap_gsKit_finish();
    __wrap_gsKit_finish();
    assert(Calls == 4 && ps2_ram_report[13] == 2);
    assert(ps2_ram_report[2] == 2 && ps2_ram_report[3] == 7 && ps2_ram_report[4] == 0);
    assert(ps2_ram_report[5] == 3738339765u && ps2_ram_report[6] == 56);
    assert(ps2_ram_report[7] == 254 && ps2_ram_report[14] == 256);
    HelworksEE.Close();
    assert(!HelworksEE.Active() && nullRead32(limit-4) == 0);
    std::puts("PASS: 58720256 words, scalar and quadword widths, bounds, reset and both reports");
}
'''


STATE_TEST = r'''
using u8 = std::uint8_t;
using zip_file_t = std::uint32_t;
/// <summary>Verify read extents and simulate complete, short and overlong entries.</summary>
static std::int64_t zip_fread(zip_file_t* remaining, void* target, unsigned size)
{
    if (size == HelworksRam::Bytes) assert(target == HelworksEE.Data());
    if (size == HelworksRam::Base) assert(target == nullptr);
    const auto n = *remaining < size ? *remaining : size;
    *remaining -= n;
    return n;
}
/// <summary>Exercise the injected save methods with a counting writer and a simulated ZIP stream.</summary>
class ArchiveTest {
public:
    /// <summary>The first write must come from the native EE base handler.</summary>
    bool Native = false;
    /// <summary>Number of expansion bytes passed to the writer.</summary>
    unsigned Extra = 0;
    /// <summary>Match the native memory size for the retail test profile.</summary>
    u32 GetDataSize() const { return HelworksRam::Base; }
    /// <summary>A null sentinel distinguishes native from expansion transfers.</summary>
    u8* GetDataPtr() const { return nullptr; }
    /// <summary>Capture the native save prefix without allocating duplicate EE storage.</summary>
    bool SaveNative(ArchiveTest& writer) const { writer.Native = true; return true; }
    /// <summary>Record the default read path used for a 32 MiB archive.</summary>
    bool LoadNative(zip_file_t* remaining) const { return *remaining == HelworksRam::Base; }
    /// <summary>Require exactly one full expansion payload immediately after the native prefix.</summary>
    void FreezeMem(void* data, unsigned size) {
        assert(Native && !Extra && data == HelworksEE.Data());
        Extra = size;
    }
    /// <summary>Report completion of the native write operation.</summary>
    bool IsOkay() const { return Native; }
    // ACTUAL_STATE_METHODS
};

/// <summary>Validate archive naming and both directions of the stock and expanded paths.</summary>
static void VerifyState()
{
    ArchiveTest state;
    const bool active = HelworksEE.Active();
    assert(std::strcmp(state.GetFilename(), active ? "eeMemory256.bin" : "eeMemory.bin") == 0);
    assert(state.FreezeOut(state) && state.Native);
    assert(state.Extra == (active ? HelworksRam::Bytes : 0));
    zip_file_t length = HelworksRam::Base + state.Extra;
    assert(state.FreezeIn(&length));
    if (active) {
        assert(length == 0);
        length = HelworksRam::Limit - 1;
        assert(!state.FreezeIn(&length));
        length = HelworksRam::Limit + 1;
        assert(!state.FreezeIn(&length));
    }
}
'''


def archive(host):
    """<summary>Use the installed EE save methods with counting host interfaces for offline tests.</summary>"""
    text = (host/'SaveState.cpp').read_text(encoding='utf8')
    start = text.index('const char* GetFilename() const override { return HelworksEE.Active()')
    name = text[start:text.index('\n', start)]
    start = text.index('bool FreezeOut(SaveStateBase& writer) const override', start)
    body = text[start:text.index('\n};', start)]
    methods = (name+'\n'+body).replace(' override', '').replace('SaveStateBase&', 'ArchiveTest&')
    methods = methods.replace('MemorySavestateEntry::FreezeOut', 'SaveNative')
    methods = methods.replace('MemorySavestateEntry::FreezeIn', 'LoadNative')
    return STATE_TEST.replace('// ACTUAL_STATE_METHODS', methods)

def test(root):
    """<summary>Compile the ten patched callbacks and the guest body using the private lease.</summary>"""
    host = root/'pcsx2'
    text = (host/'Memory.cpp').read_text(encoding='utf8')
    start = text.index('static mem8_t nullRead8')
    handlers = text[start:text.index('\ntemplate<int p>', start)]
    if handlers.count('HelworksEE.Read') != 5 or handlers.count('HelworksEE.Write') != 5:
        raise ValueError('apply the RAM patch to a private source copy first')
    temp = Path(os.environ['HELWORKS_SWEET_TEMP']).resolve(strict=True)
    if temp.parent != Path('/mnt/c/sweet-temp'):
        raise ValueError('expected an absolute WSL Sweet Storage lease')
    output = temp/'ee_ram_test'
    subprocess.run(['g++', '-std=c++20', '-O2', '-fno-exceptions', '-Wall', '-Wextra', '-Werror',
                    '-I', str(host), '-I', str(Path(__file__).resolve().parent), '-x', 'c++',
                    '-', '-o', str(output)], input=(PREAMBLE+handlers+archive(host)+TEST).encode(),
                   env=dict(os.environ, TMPDIR=str(temp)), check=True)
    subprocess.run([str(output)], check=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('pcsx2', type=Path)
    test(parser.parse_args().pcsx2)
