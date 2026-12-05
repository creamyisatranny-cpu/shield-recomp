"""Builds a tiny fake PS2 ELF for testing the build pipeline and shield_scan.

It contains a handful of made-up instructions and no game code or data.
"""
import struct
import sys

TEXT_VADDR = 0x00100000
DATA_VADDR = 0x00200000


def lui(rt, imm):
    return (0x0F << 26) | (rt << 16) | imm


def ori(rt, rs, imm):
    return (0x0D << 26) | (rs << 21) | (rt << 16) | imm


def addiu(rt, rs, imm):
    return (0x09 << 26) | (rs << 21) | (rt << 16) | (imm & 0xFFFF)


NOP = 0
text_words = [
    lui(1, 0x3FAA), NOP, ori(1, 1, 0xAAAB),       # 4/3 via lui+ori
    lui(2, 0x3F40), NOP, NOP, NOP, NOP, NOP, NOP, NOP,  # 3/4, lui only
    lui(3, 0x3FB7), addiu(3, 3, 0xDB6E),          # 640/448 via lui+addiu (borrow)
    lui(4, 0x1234), ori(4, 4, 0x5678),            # unrelated constant
    0x03E00008, NOP,                              # jr $ra
]
text = b"".join(struct.pack("<I", w) for w in text_words)
data = struct.pack("<II", 0x3FAAAAAB, 0xDEADBEEF) + b"cdrom0:\\MODULES\\SIO2MAN.IRX;1\0pad\0"
while len(data) % 4:
    data += b"\0"
shstr = b"\0.text\0.data\0.shstrtab\0"

EH, PH = 52, 32
text_off = EH + 2 * PH
data_off = text_off + len(text)
shstr_off = data_off + len(data)
sh_off = (shstr_off + len(shstr) + 3) & ~3

hdr = b"\x7fELF" + bytes([1, 1, 1]) + bytes(9)
hdr += struct.pack("<HHIIIIIHHHHHH", 2, 8, 1, TEXT_VADDR, EH, sh_off, 0x20924001,
                   EH, PH, 2, 40, 4, 3)
ph = struct.pack("<8I", 1, text_off, TEXT_VADDR, TEXT_VADDR, len(text), len(text), 5, 16)
ph += struct.pack("<8I", 1, data_off, DATA_VADDR, DATA_VADDR, len(data), len(data), 6, 16)


def sh(name, typ, flags, addr, off, size):
    return struct.pack("<10I", name, typ, flags, addr, off, size, 0, 0, 4, 0)


shs = sh(0, 0, 0, 0, 0, 0)
shs += sh(1, 1, 6, TEXT_VADDR, text_off, len(text))
shs += sh(7, 1, 3, DATA_VADDR, data_off, len(data))
shs += sh(13, 3, 0, 0, shstr_off, len(shstr))

blob = hdr + ph + text + data + shstr
blob += bytes(sh_off - len(blob)) + shs
with open(sys.argv[1], "wb") as f:
    f.write(blob)
