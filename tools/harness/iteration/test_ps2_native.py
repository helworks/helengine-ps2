"""Host checks for Ps2 build input and output contracts."""
from pathlib import Path
import struct
import unittest
from unittest.mock import patch

import ps2_native as ps2


class Ps2BuildTests(unittest.TestCase):
    """Reject malformed load images and missing or duplicated gameplay members."""

    def test_ee_image(self):
        """Validate PS2SDK-style MIPS program headers, BSS, symbols and entry point."""
        data = bytearray(240)
        data[:7] = b'\x7fELF\x01\x01\x01'
        struct.pack_into('<HHIII',data,16,2,8,1,0x100004,52)
        struct.pack_into('<HH',data,42,32,2)
        struct.pack_into('<8I',data,52,0x70000003,128,0x100000,0x100000,24,24,4,8)
        struct.pack_into('<8I',data,84,1,128,0x100000,0x100000,32,40,7,128)
        data.extend(b'.symtab\0_ZN13MenuComponent6UpdateEv\0_ZN21HarnessSceneComponent6UpdateEv\0')
        info = ps2.sections(data)
        self.assertEqual(info['entry'],0x100004)
        self.assertEqual(len(info['segments']),1)
        data[128] ^= 1
        self.assertNotEqual(info,ps2.sections(data))
        for index in [5,18,26,42,92,96,103,108,241]:
            bad = data.copy()
            bad[index] ^= 1
            with self.assertRaises(ValueError):
                ps2.sections(bad)

    def test_transfer(self):
        """Check partial pages, identical images and out-of-order or truncated frames."""
        initial = bytes(32774)
        header = struct.pack('<I',len(initial))
        last = struct.pack('<I',32768)+b'ABCDEF'
        self.assertEqual(ps2.rebuild(initial,header),initial)
        self.assertEqual(ps2.rebuild(initial,header+last),initial[:-6]+b'ABCDEF')
        for blob in [b'',header+last[:-1],header+last+last,header+struct.pack('<I',32769)+b'ABCDE']:
            with self.assertRaises(ValueError):
                ps2.rebuild(initial,blob)

    def test_unity_order(self):
        """Preserve source order and reject undeclared transformations of unity."""
        names = ['Core.cpp', ps2.DESERIALIZER, 'MenuComponent.cpp', 'HarnessSceneComponent.cpp',
                 'HarnessState.cpp']
        manifest = ''.join(f'#include "{name}"\r\n' for name in names)
        with patch.object(Path,'read_text',return_value=manifest) as reader, patch.object(Path,'is_file',return_value=True):
            inventory = ps2.inventory(Path('generated'))
            self.assertEqual(inventory['engine.cpp'], ['Core.cpp','MenuComponent.cpp'])
            self.assertEqual(inventory['gameplay.cpp'], [ps2.DESERIALIZER,'HarnessSceneComponent.cpp','HarnessState.cpp'])
            for invalid in [manifest+manifest, manifest+'#define FEATURE 1', manifest.replace(ps2.DESERIALIZER,'Other.cpp')]:
                reader.return_value = invalid
                with self.assertRaises(ValueError):
                    ps2.inventory(Path('generated'))

    def test_pair_scope(self):
        """Only gameplay or noncompiled conversion report edits are supported."""
        base = {'Core.hpp':'fixed', 'HarnessSceneComponent.hpp':'a'}
        with patch.object(ps2, 'tree', side_effect=[base,{**base,'HarnessSceneComponent.hpp':'b'}]):
            ps2.require_pair()
        with patch.object(ps2, 'tree', side_effect=[base,{**base,'Core.hpp':'b'}]):
            with self.assertRaises(ValueError):
                ps2.require_pair()


if __name__ == '__main__':
    unittest.main()
