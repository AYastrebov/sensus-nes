# SPDX-License-Identifier: GPL-2.0-only
"""A cartridge of our own for the tests: a tone, and a screen that is blue, red while A is held, green while right is held, white with anything else.
It remembers two buttons: Start in the console's memory, which only a kept place brings back, and Select in the cartridge's, which a battery keeps.
With nothing held the screen is then purple after Start, else yellow after Select."""


def program():
    out, labels, jumps = bytearray(), {}, []
    def op(*b): out.extend(b)
    def store(value, address): op(0xA9, value, 0x8D, address & 255, address >> 8)            # LDA #value, STA address
    def branch(code, to): op(code, 0); jumps.append((len(out) - 1, to))
    def label(n): labels[n] = len(out)
    op(0x78, 0xD8, 0xA2, 0xFF, 0x9A)                                                         # SEI, CLD, the stack
    store(0, 0x2000); store(0, 0x2001); store(0, 0x0001)                                     # Start is forgotten at a reset, Select is not
    for n in 'one', 'two': label(n); op(0x2C, 0x02, 0x20); branch(0x10, n)                   # the picture unit warms up
    store(0x01, 0x4015); store(0xBF, 0x4000); store(0x08, 0x4001); store(0xFD, 0x4002); store(0x00, 0x4003)      # 440 Hz
    label('frame'); op(0x2C, 0x02, 0x20); branch(0x10, 'frame')
    store(1, 0x4016); store(0, 0x4016)
    op(0xA2, 8); label('bit'); op(0xAD, 0x16, 0x40, 0x4A, 0x26, 0x00, 0xCA); branch(0xD0, 'bit')     # A comes first and ends as the highest
    op(0xA5, 0x00, 0xC9, 0x10); branch(0xD0, 'no start'); op(0xA9, 0x01, 0x85, 0x01); label('no start')
    op(0xA5, 0x00, 0xC9, 0x20); branch(0xD0, 'no select'); op(0xA9, 0xA5, 0x8D, 0x00, 0x60); label('no select')
    store(0x3F, 0x2006); store(0x00, 0x2006)
    op(0xA5, 0x00); branch(0xD0, 'held')
    op(0xA2, 0x14, 0xA5, 0x01); branch(0xD0, 'put')
    op(0xA2, 0x28, 0xAD, 0x00, 0x60, 0xC9, 0xA5); branch(0xF0, 'put')
    op(0xA2, 0x01); branch(0xD0, 'put')
    label('held'); op(0xA5, 0x00)
    op(0xA2, 0x16, 0xC9, 0x80); branch(0xF0, 'put')
    op(0xA2, 0x1A, 0xC9, 0x01); branch(0xF0, 'put')
    op(0xA2, 0x30)
    label('put'); op(0x8E, 0x07, 0x20)
    store(0, 0x2006); store(0, 0x2006); store(0, 0x2005); store(0, 0x2005); store(0x0A, 0x2001)
    op(0x4C, 0xC000 + labels['frame'] & 255, 0xC000 + labels['frame'] >> 8)
    for at, to in jumps: out[at] = labels[to] - at - 1 & 255
    return bytes(out)


def cartridge(kind=0, battery=False):
    prg = program().ljust(0x4000 - 6, b'\xEA') + b'\0\xC0' * 3
    return b'NES\x1A' + bytes([1, 1, (kind & 15) << 4 | 2 * battery, kind & 0xF0 | 8 * (kind > 255), kind >> 8]) + bytes(7) + prg + bytes(0x2000)
