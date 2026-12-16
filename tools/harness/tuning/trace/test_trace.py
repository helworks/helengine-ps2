"""Exercise the PS2 Linux trace hooks without booting an emulator."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

from apply import apply
from validate import validate


class TraceTests(unittest.TestCase):
    """<summary>Use a synthetic parser and VSync queue to test the actual installed hooks.</summary>"""

    def setUp(self):
        """<summary>Prepare two minimal translation units inside a private Sweet Storage lease.</summary>"""
        folder = tempfile.TemporaryDirectory(dir=os.environ["HELWORKS_SWEET_TEMP"])
        self.addCleanup(folder.cleanup)
        self.Root = Path(folder.name)
        self.Core = self.Root / "pcsx2"
        self.State = self.Core / "GS/GSState.cpp"
        self.Mtgs = self.Core / "MTGS.cpp"
        self.Log = self.Root / "gif.jsonl"
        self.State.parent.mkdir(parents=True)
        self.State.with_suffix(".h").touch()
        self.Mtgs.with_suffix(".h").touch()
        (self.Core / "R5900.h").touch()
        self.State.write_text('''#include "GS/GSState.h"
/// <summary>Leave rendering out of this hook test.</summary>
void Draw() {}
/// <summary>Exercise parser and draw sites with a split GIF packet.</summary>
void submit(const unsigned char* start, unsigned size, bool header)
{
    auto mem = start;
    int index = 3;
    struct { void SetTag(const unsigned char*) {} } path;
    struct { unsigned PRIM; } mode{3};
    auto PRIM = &mode;
    struct { unsigned tail; } idx_buff{3};
    bool m_dump = false, skip_draw = !header;
    if (header)
    {
\t\t\tpath.SetTag(mem);
    }
    mem += size;
\tif (m_dump && mem > start)
        return;
\t\tif (!skip_draw)
\t\t\tDraw();
}
''')
        self.Mtgs.write_text('''#include "MTGS.h"
void submit(const unsigned char*, unsigned, bool);
/// <summary>Simulate MTGS accepting a field after the EE has posted the VSync.</summary>
void GSvsync(unsigned, bool) {}
/// <summary>Provide test ring slot and GIF bytes covering packed, reglist and image payloads.</summary>
int main()
{
    using u32 = unsigned;
    struct { u32 Regs[0x1001]; } RingBuffer{};
    struct { unsigned long long cycle; } cpuRegs{12345678901ULL};
    u32 remainder[5]{};
    bool registers_written = true;
    unsigned char packed[16] = {2,0,0,0,0,0,0,0x10};
    unsigned char tail[80] = {};
    tail[32] = 1;
    tail[39] = 0x14;
    tail[64] = 2;
    tail[71] = 0x08;
\tremainder[4] = static_cast<u32>(registers_written);
    submit(packed, sizeof(packed), true);
    submit(tail, 32, false);
    submit(tail+32, 32, true);
    submit(tail+64, 16, true);
    submit(tail, 32, false);
    GSvsync((((u32&)RingBuffer.Regs[0x1000]) & 0x2000) ? 0 : 1, remainder[4] != 0);
}
''')

    def test_preflight(self):
        """<summary>Changing a ring anchor must leave the GS source unmodified.</summary>"""
        self.Mtgs.write_text("")
        original = self.State.read_bytes()
        with self.assertRaises(ValueError):
            apply(self.Root)
        self.assertEqual(original, self.State.read_bytes())
        self.assertFalse((self.State.parent / "HelworksGsTrace.h").exists())

    def test_trace(self):
        """<summary>Verify Linux path handling, packet fragments, counters and failure modes.</summary>"""
        apply(self.Root)
        with self.assertRaises(ValueError):
            apply(self.Root)
        probe = self.Root / "probe"
        subprocess.run(["g++", "-std=c++20", "-Wall", "-Wextra", "-Werror", "-I", self.Core,
                        self.State, self.Mtgs, "-o", probe], check=True)
        for path in ["", "gif.jsonl", str(self.Log), str(self.Log)]:
            result = subprocess.run([probe], cwd=self.Root, check=True, capture_output=True,
                                    env=dict(os.environ, HELWORKS_PS2_TRACE=path))
            self.assertEqual(self.Log.exists(), path == str(self.Log))
        self.assertIn(b"new absolute", result.stderr)
        stats = validate(self.Log)
        self.assertTrue(stats["complete"])
        self.assertEqual(stats["commands"], 5)
        self.assertEqual(stats["bytes"], 128)
        self.assertEqual(stats["draws"], 3)
        self.assertEqual(stats["formats"], dict(packed=1, reglist=1, image=1, image2=0))
        self.assertEqual(stats["pendingPayloadBytes"], [0] * 4)
        self.assertEqual(stats["lastTicks"], 12345678901)
        rows = self.Log.read_bytes().splitlines(keepends=True)
        prefix = b"".join(rows[:-1])
        self.Log.write_bytes(prefix)
        with self.assertRaises(ValueError):
            validate(self.Log)
        self.assertFalse(validate(self.Log, partial=True)["complete"])
        for bad in [prefix[:-1], prefix + rows[-2], prefix + b'{"event":"limit"}\n',
                    prefix.replace(b'"path":3', b'"path":4'),
                    prefix.replace(b'"tags":3', b'"tags":2'),
                    prefix.replace(b'"indices":9', b'"indices":8'),
                    prefix.replace(b'"hex":"02', b'"hex":"01', 1), prefix + rows[-1] * 2]:
            self.Log.write_bytes(bad)
            with self.assertRaises(ValueError):
                validate(self.Log, partial=True)


if __name__ == "__main__":
    unittest.main()
