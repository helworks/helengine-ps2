"""MIPS code identity at a real instruction stop inside a single-frame step."""
from pathlib import Path
import re
import struct

from ps2session import require, sha

MENU = '_ZN13MenuComponent6UpdateEv'
SCENE = '_ZN21HarnessSceneComponent6UpdateEv'
PRESENT = '_ZN21HarnessSceneComponent11PresentCodeEv'
RAM = 0


def ee_address(address, length):
    require(length > 0 and RAM <= address < address + length <= RAM + 0x2000000,
            'outside PS2 EE RAM')
    return address


def function(full_elf_path, symbol):
    """Return (guest PC, linked bytes) for one exact ELF32 MIPS function."""
    return _extract(Path(full_elf_path).read_bytes(), symbol)


def gain_word(full_elf_path):
    """Locate the four-byte constant referenced by the HUD as well as the immediate in code."""
    address,value = _extract(Path(full_elf_path).read_bytes(),'_ZN21HarnessSceneComponent8CodeGainE',1)
    require(len(value)==4,'invalid gain size')
    return address,value


def _extract(data, symbol, kind=2):
    require(len(data) >= 52 and data[:7] == b'\x7fELF\x01\x01\x01'
            and struct.unpack_from('<HH', data, 16) == (2, 8),
            'expected ELF32 little-endian MIPS executable')
    table = struct.unpack_from('<I', data, 32)[0]
    stride, count = struct.unpack_from('<HH', data, 46)
    require(stride == 40 and table + count * stride <= len(data), 'bad section table')
    sections = list(struct.iter_unpack('<10I', data[table:table + count * stride]))
    name_bytes = symbol.encode()
    found = []
    for section in sections:
        if section[1] != 2:  # SHT_SYMTAB
            continue
        start, length, link = section[4:7]
        require(section[9] == 16 and length % 16 == 0 and start + length <= len(data)
                and link < count, 'bad symtab')
        strings = sections[link]
        require(strings[1] == 3 and sum(strings[4:6]) <= len(data), 'bad strtab')
        names_blob = data[strings[4]:sum(strings[4:6])]
        for name, pc, size, info, _, index in struct.iter_unpack('<IIIBBH', data[start:start + length]):
            if info & 15 != kind or not index:
                continue
            end = names_blob.find(b'\0', name)
            if end < 0 or names_blob[name:end] != name_bytes:
                continue
            require(index < count and pc % 4 == size % 4 == 0, 'bad MIPS function')
            ee_address(pc, size)
            code = sections[index]
            delta = pc - code[3]
            pos = code[4] + delta
            require(code[1] == 1 and code[2] & 6 == (6 if kind==2 else 2) and delta >= 0
                    and delta + size <= code[5] and pos + size <= len(data),
                    'symbol outside expected section')
            found.append((pc, data[pos:pos + size]))
    require(len(found) == 1, 'missing or ambiguous ELF function ' + symbol)
    return found[0]


class Witness:
    """Call step() once per frame. on_hit(phase, registers) runs while frozen."""

    def __init__(self, g, log, on_hit=None):
        self.g, self.log, self.on_hit = g, log, on_hit
        self.armed = None

    def read(self, address, size):
        return self.g.read(ee_address(address, size), size)

    def u32(self, address):
        return int.from_bytes(self.read(address, 4), 'little')

    def _text(self, component, field):
        # TextComponent::TextValue is a managed libstdc++ string, followed by IsNull.
        text = self.u32(component + field)
        header = self.read(text + 0x40, 25)
        ptr, length = struct.unpack_from('<II', header)
        require(header[24] == 0 and 0 < length <= 32, 'invalid HUD string header')
        raw = self.read(ptr, length + 1)
        require(raw[-1:] == b'\0' and raw[:-1].isascii() and b'\0' not in raw[:-1],
                'invalid HUD string')
        return ee_address(ptr, length + 1), raw

    def result(self, component):
        """Return the absolute EE RAM address and exact NUL-terminated SeenText receipt."""
        address, raw = self._text(component, 0x54)
        require(re.fullmatch(rb'RESULT [0-9]{1,10}\x00', raw), 'unexpected RESULT text')
        return address, raw

    def hud(self, component):
        held = self._text(component, 0x50)[1]
        seen = self.result(component)[1]
        return held[:-1].decode('ascii'), seen[:-1].decode('ascii')

    def elapsed(self, address):
        raw = self.read(address, 8)
        seconds, = struct.unpack('<d', raw)
        require(0 <= seconds < (1 << 53) / 1_000_000, 'invalid Core elapsed time')
        value = int(seconds * 1_000_000)
        self.log.counter('menu', self.g.frame, value, ee_address(address, 8), raw)
        return value

    def counter(self, phase, address):
        raw = self.read(address, 4)
        value = int.from_bytes(raw, 'little')
        self.log.counter(phase, self.g.frame, value, ee_address(address, 4), raw)
        return value

    def arm(self, phase, start, expected):
        require(self.armed is None and phase in ('menu', 'scene'), 'invalid witness phase')
        ee_address(start, len(expected))
        require(start % 4 == len(expected) % 4 == 0, 'unaligned code')
        self.g.status()
        drain = self.g.call('poll_events')
        require(drain['events'] == [] and drain['dropped'] == 0, 'stale breakpoint events')
        request = dict(kind='exec', memory_type='ee', start=start, end=start, pause_on_hit=True)
        bp = self.g.call('set_breakpoint', request)
        require(type(bp['id']) is int and bp['id'] > 0, 'breakpoint refused')
        self.armed = (bp['id'], phase, start, bytes(expected))
        if any(bp.get(k) != v for k, v in request.items()):
            self._clear()
            raise ValueError('wrong PCSX2 breakpoint')

    def _clear(self):
        result = self.g.call('clear_breakpoint', dict(id=self.armed[0]))
        require(result['cleared'] == self.armed[0], 'breakpoint cleanup failed')
        self.armed = None

    def close(self):
        if self.armed is not None:
            phase = self.armed[1]
            self._clear()
            raise ValueError('missing breakpoint hit for ' + phase)

    def _observe(self):
        bid, phase, start, expected = self.armed
        g = self.g
        g.status()
        poll = g.call('poll_events')
        require(poll['dropped'] == 0 and len(poll['events']) == 1, 'ambiguous breakpoint event')
        event = poll['events'][0]
        regs = g.registers()['state']
        require(event['type'] == 'breakpoint_hit' and event['kind'] == 'exec'
                and event['address'] == start
                and event['breakpoint_id'] == bid and event['pc'] == event['regs']['cpu.pc']
                == regs['cpu.pc'] == start and event['regs']['cpu.a0'] == regs['cpu.a0']
                and all(regs.get(key) == value for key, value in event['regs'].items()),
                'breakpoint register mismatch')
        actual = self.read(start, len(expected))
        require(actual == expected, 'guest code differs from ELF at ' + hex(start))
        self.log.pc(phase, g.frame, regs['cpu.pc'], start, start + len(expected))
        self.log.code(phase, g.frame, sha(expected), sha(actual), len(actual))
        if self.on_hit:
            self.on_hit(phase, regs)

    def step(self):
        """Advance one vblank, even if stopped before an instruction. Return whether hit."""
        g = self.g
        if self.armed is None:
            g.step(1)
            return False
        try:
            result = g.call('step', dict(unit='frames', count=1, cpu='main'))
            if result['status'] == 'completed':
                require(result['advanced'] == 1 and result['state'] == 'frozen'
                        and result['reason'] == 'requested_count', 'wrong frame')
                g.frame += 1
                g.status()
                return False
            require(result['status'] == 'interrupted' and result['reason'] == 'external_pause_or_debugger_stop'
                    and result['advanced'] == 0 and result['state'] == 'frozen', 'wrong stop')
            self._observe()
        except BaseException:
            self._clear()
            raise
        self._clear()
        g.step(1)
        g.status()
        return True
