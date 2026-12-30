#!/usr/bin/env python3
"""Placa Bluetooth simulada: contesta por /dev/vhci lo mínimo del protocolo HCI para que el kernel y BlueZ la prendan. Corre adentro de OCTOPUS."""
import os, struct, sys
f = os.open("/dev/vhci", os.O_RDWR); os.write(f, b"\xff\x00")
R = {0x1001: bytes([0, 9, 0, 0, 9, 15, 0, 0, 0]), 0x1002: b"\0" + b"\xff" * 20 + b"\0" * 44, 0x1003: b"\0" + bytes([0xff, 0xff, 0x8f, 0xfe, 0xdb, 0xff, 0x5b, 0x87]), 0x1004: b"\0\0\1" + b"\0" * 8, 0x1005: struct.pack("<BHBHH", 0, 1021, 64, 8, 1),
     0x1009: b"\0" + bytes.fromhex("665544332211"), 0x2002: struct.pack("<BHB", 0, 251, 8), 0x2003: b"\0" + b"\xff" + b"\0" * 7, 0x201c: b"\0" + b"\xff\x03" + b"\0" * 6, 0x2007: b"\0\0", 0x200f: b"\0\x08", 0x202a: b"\0\x08", 0x2023: struct.pack("<BHH", 0, 27, 328), 0x202f: struct.pack("<BHHHH", 0, 251, 17040, 251, 17040)}
print("placa puesta", flush=True)
while True:
    p = os.read(f, 1024)
    if not p or p[0] != 1: continue
    op = struct.unpack("<H", p[1:3])[0]; r = R.get(op, b"\0" * 40 if op >> 10 in (3, 4, 5) else b"\0" * 12)
    if op == 0x0c14: r = b"\0" + b"OCTO-BT".ljust(248, b"\0")
    if op in (0x0c03, 0x0c1a, 0x0c13): r = b"\0"
    os.write(f, bytes([4, 0x0e, 3 + len(r), 1]) + p[1:3] + r)
