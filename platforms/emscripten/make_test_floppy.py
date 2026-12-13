#!/usr/bin/env python3
"""Build a bootable 1.44 MB floppy that plays a tune through the MT-32.

Geardox boots the image, the boot sector puts the MPU-401 into UART mode, sets
the MT-32 master volume, resets all parameters, then loops a short arpeggio on
channel 2 (the MT-32 maps parts 1-8 to MIDI channels 2-9 by default, so channel 1
stays silent). Handy to check that MIDI reaches the synth without a game.

    python make_test_floppy.py test/mt32test.img

Then load that .img as content in the page.
"""

import struct
import sys

SECTOR = 512
TOTAL_SECTORS = 2880          # 1.44 MB
SECTORS_PER_TRACK = 18
HEADS = 2

CODE_AT = 62                  # right after the BPB


def sysex(body):
    """Wrap address+data bytes in a Roland DT1 message, checksum included."""
    payload = [0xF0, 0x41, 0x10, 0x16, 0x12] + body
    total = sum(body[:-1]) & 0x7F          # address + data, no checksum byte
    payload.append((0x80 - total) & 0x7F)
    payload.append(0xF7)
    return payload


MT32_VOLUME_100 = sysex([0x7F, 0x00, 0x00, 0x64])          # master volume
MT32_ALL_RESET = sysex([0x7F, 0x00, 0x00, 0x01, 0x00])     # all parameters reset


def out_al(value):
    return bytes([0xB0, value, 0xEE])          # mov al,imm8 ; out dx,al


def delay(cx=0xFFFF):
    return bytes([0xB9, cx & 0xFF, cx >> 8, 0xE2, 0xFE])   # mov cx,imm16 ; loop $


def long_delay(outer=0x0010):
    # mov bx,outer ; L: mov cx,0FFFFh ; L2: loop L2 ; dec bx ; jnz L
    code = bytearray([0xBB, outer & 0xFF, outer >> 8])
    label = len(code)
    code += bytes([0xB9, 0xFF, 0xFF, 0xE2, 0xFE])
    code += bytes([0x4B])                                   # dec bx
    code += bytes([0x75, (label - (len(code) + 2)) & 0xFF])  # jnz L
    return bytes(code)


def print_char(char):
    return bytes([0xB4, 0x0E, 0xB0, char, 0xCD, 0x10])      # mov ah,0Eh; mov al,ch; int 10h


def note_on(channel, note, velocity):
    return out_al(0x90 | channel) + out_al(note) + out_al(velocity)


def note_off(channel, note):
    return out_al(0x80 | channel) + out_al(note) + out_al(0x00)


# A major arpeggio, played on channel 2 (index 1)
ARPEGGIO = [0x3C, 0x40, 0x43, 0x48, 0x43, 0x40]


def build_code():
    code = bytearray()

    code += print_char(ord("X"))                           # prove the sector ran

    # MPU-401 -> UART mode
    code += bytes([0xBA, 0x31, 0x03])                      # mov dx,0331h
    code += out_al(0x3F)
    code += delay(0x2000)

    # read the data port: 'Y' if the ACK (0FEh) came back, 'N' if not
    code += bytes([0xBA, 0x30, 0x03])                      # mov dx,0330h
    code += bytes([0xEC])                                  # in al,dx
    code += bytes([0x3C, 0xFE])                            # cmp al,0FEh
    je_at = len(code)
    code += bytes([0x74, 0x00])                            # je yes  (patched)
    code += bytes([0xB0, 0x4E])                            # mov al,'N'
    jmp_at = len(code)
    code += bytes([0xEB, 0x00])                            # jmp print (patched)
    yes_at = len(code)
    code += bytes([0xB0, 0x59])                            # mov al,'Y'
    print_at = len(code)
    code += bytes([0xB4, 0x0E, 0xCD, 0x10])                # mov ah,0Eh ; int 10h

    code[je_at + 1] = (yes_at - (je_at + 2)) & 0xFF
    code[jmp_at + 1] = (print_at - (jmp_at + 2)) & 0xFF

    # data port for everything that follows
    code += bytes([0xBA, 0x30, 0x03])                      # mov dx,0330h

    for message in (MT32_VOLUME_100, MT32_ALL_RESET):
        for byte in message:
            code += out_al(byte)
        code += delay()

    code += out_al(0xC1) + out_al(0x00)                    # program change, ch2 -> AcouPiano 1

    loop_at = len(code)

    for note in ARPEGGIO:
        code += note_on(1, note, 0x64)
        code += long_delay()
        code += note_off(1, note)

    back = len(code) + 2 - loop_at

    if back < 128:
        code += bytes([0xEB, (-back) & 0xFF])              # jmp short loop
    else:
        code += bytes([0xE9, 0x00, 0x00])
        code[-2:] = struct.pack("<h", loop_at - len(code))

    return bytes(code)


CODE = build_code()


def build():
    image = bytearray(TOTAL_SECTORS * SECTOR)

    bs = bytearray(SECTOR)
    bs[0:3] = b"\xEB\x3C\x90"             # jmp short +0x3C, room for a BPB
    bs[3:11] = b"MT32TST "
    struct.pack_into("<H", bs, 11, SECTOR)
    bs[13] = 1                            # sectors per cluster
    struct.pack_into("<H", bs, 14, 1)     # reserved sectors
    bs[16] = 2                            # FAT count
    struct.pack_into("<H", bs, 17, 224)   # root entries
    struct.pack_into("<H", bs, 19, TOTAL_SECTORS)
    bs[21] = 0xF0                         # media
    struct.pack_into("<H", bs, 22, 9)     # sectors per FAT
    struct.pack_into("<H", bs, 24, SECTORS_PER_TRACK)
    struct.pack_into("<H", bs, 26, HEADS)

    if CODE_AT + len(CODE) > 510:
        raise SystemExit(f"boot code too big: {len(CODE)} bytes")
    bs[CODE_AT:CODE_AT + len(CODE)] = CODE
    bs[510:512] = b"\x55\xAA"

    image[0:SECTOR] = bs
    return bytes(image)


if __name__ == "__main__":
    out = sys.argv[1] if len(sys.argv) > 1 else "mt32test.img"
    with open(out, "wb") as f:
        f.write(build())
    print(f"{out}: {TOTAL_SECTORS * SECTOR} bytes, boot code {len(CODE)} bytes")
