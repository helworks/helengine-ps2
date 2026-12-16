"""In-memory MIPS ELF and PCSX2 receipts. No live emulator required."""
import struct
import unittest
from unittest.mock import Mock

import witness


PC = witness.RAM + 0x10000
CODE = b'\x08\x00\xe0\x03'


def elf(flags=6, duplicate=False, symbol=witness.MENU, kind=2):
    # ELF header, null / text / strings / symbols section headers, then payloads.
    header = bytearray(52)
    struct.pack_into('<7s', header, 0, b'\x7fELF\x01\x01\x01')
    struct.pack_into('<HH', header, 16, 2, 8)
    struct.pack_into('<I', header, 32, 52)
    struct.pack_into('<HH', header, 46, 40, 4)
    strings = b'\0' + symbol.encode() + b'\0'
    symbols = struct.pack('<IIIBBH', 1, PC, 4, 16 | kind, 0, 1) * (2 if duplicate else 1)
    header += bytes(40)
    header += struct.pack('<10I', 0, 1, flags, PC, 212, 4, 0, 0, 2, 0)
    header += struct.pack('<10I', 0, 3, 0, 0, 216, len(strings), 0, 0, 1, 0)
    header += struct.pack('<10I', 0, 2, 0, 0, 216 + len(strings), len(symbols), 2, 0, 4, 16)
    return bytes(header) + CODE + strings + symbols


def reads(obj, text):
    return [struct.pack('<I', obj), struct.pack('<II17x', obj + 0x48, len(text)), text + b'\0']


class WitnessTests(unittest.TestCase):
    def setUp(self):
        self.event = dict(pc=PC, breakpoint_id=3, address=PC, kind='exec', type='breakpoint_hit',
                          regs={'cpu.pc': PC, 'cpu.a0': 123})
        self.stop = dict(status='interrupted', reason='external_pause_or_debugger_stop', state='frozen', advanced=0)
        self.queue = dict(events=[], dropped=0)
        self.calls = []
        self.g = Mock(frame=7)
        self.g.step.side_effect = self.advance
        self.g.call.side_effect = self.call
        self.g.registers.return_value = {'state': {'cpu.pc': PC, 'cpu.a0': 123}}
        self.g.read.return_value = CODE
        self.log, self.cb = Mock(), Mock()
        self.w = witness.Witness(self.g, self.log, self.cb)

    def call(self, method, args=None):
        self.calls.append((method, args))
        return dict(set_breakpoint=dict(id=3, kind='exec', memory_type='ee', start=PC,
                                        end=PC, pause_on_hit=True), poll_events=self.queue,
                    step=self.stop, clear_breakpoint=dict(cleared=3))[method]

    def advance(self, n):
        self.g.frame += n

    def arm(self):
        self.w.arm('menu', PC, CODE)
        self.queue['events'].append(self.event)

    def test_extract(self):
        self.assertEqual(witness._extract(elf(), witness.MENU), (PC, CODE))
        for bad in (elf(flags=2), elf(duplicate=True), elf()[:-1], elf()[:20]):
            with self.assertRaises(ValueError):
                witness._extract(bad, witness.MENU)
        with self.assertRaises(ValueError):
            witness._extract(elf(), witness.SCENE)

    def test_gain_is_data(self):
        name = '_ZN21HarnessSceneComponent8CodeGainE'
        data = elf(flags=2, symbol=name, kind=1)
        self.assertEqual(witness._extract(data, name, 1), (PC, CODE))
        with self.assertRaises(ValueError):
            witness._extract(data, name)
        with self.assertRaises(ValueError):
            witness._extract(elf(flags=6, symbol=name, kind=1), name, 1)

    def test_step_across_hit(self):
        self.arm()
        self.assertEqual(self.calls[-1], ('set_breakpoint', dict(kind='exec', memory_type='ee',
                                                                start=PC, end=PC, pause_on_hit=True)))
        interrupted = self.stop
        self.stop = dict(status='completed', advanced=1, reason='requested_count', state='frozen')
        self.assertFalse(self.w.step())
        self.assertEqual(self.calls[-1], ('step', dict(unit='frames', count=1, cpu='main')))
        self.stop = interrupted
        self.assertTrue(self.w.step())
        self.assertEqual(self.g.frame, 9)
        self.g.read.assert_called_once_with(PC, 4)
        self.cb.assert_called_once_with('menu', self.g.registers.return_value['state'])
        self.log.pc.assert_called_once_with('menu', 8, PC, PC, PC + 4)
        self.log.code.assert_called_once_with('menu', 8, witness.sha(CODE), witness.sha(CODE), 4)
        self.assertEqual(self.calls[-1], ('clear_breakpoint', {'id': 3}))
        self.w.close()

    def test_stale(self):
        self.queue['events'].append(self.event)
        with self.assertRaises(ValueError):
            self.arm()
        self.assertEqual(len(self.calls), 1)

    def test_reject_and_clear(self):
        for change in (lambda: self.event.update(pc=PC+2), lambda: self.queue.update(dropped=1),
                       lambda: self.event['regs'].update({'cpu.a0': 321}),
                       lambda: self.event.update(kind='read'), lambda: self.queue['events'].clear(),
                       lambda: self.stop.update(reason='host_deadline'),
                       lambda: self.event['regs'].update({'cpu.ra': 0x100040}),
                       lambda: self.event.update(breakpoint_id=4), lambda: self.stop.update(advanced=1),
                       lambda: self.g.read.configure_mock(return_value=b'xxxx')):
            with self.subTest(change=change):
                self.setUp()
                self.arm()
                change()
                with self.assertRaises(ValueError):
                    self.w.step()
                self.assertEqual(self.calls[-1], ('clear_breakpoint', {'id': 3}))
                self.assertFalse(self.log.mock_calls)
                self.g.step.assert_not_called()

    def test_callback_error(self):
        self.arm()
        self.cb.side_effect = ValueError('invalid component')
        with self.assertRaisesRegex(ValueError, 'invalid component'):
            self.w.step()
        self.assertEqual(self.calls[-1], ('clear_breakpoint', {'id': 3}))
        self.g.step.assert_not_called()

    def test_missing_hit(self):
        self.arm()
        with self.assertRaises(ValueError):
            self.w.close()
        self.assertIsNone(self.w.armed)

    def test_counter(self):
        self.g.read.return_value = b'\x02\x01\0\0'
        self.assertEqual(self.w.counter('scene', PC), 258)
        self.log.counter.assert_called_once_with('scene', 7, 258, PC, b'\x02\x01\0\0')
        with self.assertRaises(ValueError):
            self.w.counter('scene', witness.RAM - 1)

    def test_elapsed(self):
        raw = struct.pack('<d', 1.5)
        self.g.read.return_value = raw
        self.assertEqual(self.w.elapsed(PC), 1500000)
        self.log.counter.assert_called_once_with('menu', 7, 1500000, PC, raw)
        self.g.read.return_value = struct.pack('<d', float('nan'))
        with self.assertRaises(ValueError):
            self.w.elapsed(PC)

    def test_hud(self):
        held = reads(PC + 0x100, b'REV 1  GAIN 3')
        seen = reads(PC + 0x200, b'RESULT 19')
        self.g.read.side_effect = held + seen + seen + held
        self.assertEqual(self.w.hud(PC), ('REV 1  GAIN 3', 'RESULT 19'))
        self.assertEqual(self.w.result(PC), (PC + 0x248, b'RESULT 19\0'))
        self.g.read.assert_called_with(PC + 0x248, 10)
        with self.assertRaises(ValueError):
            self.w.result(PC)

    def test_result_outside_ee_ram(self):
        self.g.read.side_effect = [struct.pack('<I', PC), struct.pack('<II17x', 0x01FFFFFF, 9)]
        with self.assertRaisesRegex(ValueError, 'outside PS2 EE RAM'):
            self.w.result(PC)
        self.assertEqual(self.g.read.call_count, 2)


if __name__ == '__main__':
    unittest.main()
