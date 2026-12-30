#!/usr/bin/env python3
"""Impresora USB simulada (USB/IP): el kernel de OCTOPUS la ve como una de verdad, enchufada, con su identificación IEEE 1284.
  impresora_usb.py servir ARCHIVO        en la PC: puerto 3240; guarda en ARCHIVO todo lo que la computadora le manda a imprimir
  impresora_usb.py enchufar IP           adentro de OCTOPUS (root, modprobe vhci-hcd): la "enchufa"
Es una Brother HL-2030 (láser en blanco y negro)."""
import os, socket, struct, sys, threading
VID, PID, SERIE = 0x04F9, 0x0027, "OCTO12345"
ID = b"MFG:Brother;CMD:PJL,HBP;MDL:HL-2030 series;CLS:PRINTER;CID:Brother Laser Type1;"
DEV = struct.pack("<BBHBBBBHHHBBBB", 18, 1, 0x0200, 0, 0, 0, 64, VID, PID, 0x0100, 1, 2, 3, 1)
CFG = struct.pack("<BBHBBBBB", 9, 2, 32, 1, 1, 0, 0xC0, 1) + struct.pack("<BBBBBBBBB", 9, 4, 0, 0, 2, 7, 1, 2, 0) + struct.pack("<BBBBHB", 7, 5, 0x01, 2, 512, 0) + struct.pack("<BBBBHB", 7, 5, 0x82, 2, 512, 0)
TXT = {1: "Brother", 2: "HL-2030 series", 3: SERIE}

def recibir(c, n):
    b = b""
    while len(b) < n:
        x = c.recv(n - len(b))
        if not x: raise EOFError
        b += x
    return b

def control(s):
    tipo, ped, val, ind, largo = struct.unpack("<BBHHH", s)
    if tipo == 0x80 and ped == 6:
        t, i = val >> 8, val & 255
        if t == 1: return DEV
        if t == 2: return CFG
        if t == 3: return b"\4\3\x09\4" if i == 0 else (lambda e: bytes([len(e) + 2, 3]) + e)(TXT.get(i, "").encode("utf-16-le"))
        if t == 6: return struct.pack("<BBHBBBBBB", 10, 6, 0x0200, 0, 0, 0, 64, 1, 0)
        return None
    if tipo == 0x80 and ped == 0: return b"\1\0"
    if tipo == 0x80 and ped == 8: return b"\1"
    if tipo == 0xA1 and ped == 0: return struct.pack(">H", len(ID) + 2) + ID
    if tipo == 0xA1 and ped == 1: return b"\x18"
    return b"" if not tipo & 0x80 else None

def atender(c, archivo):
    recibir(c, 8); recibir(c, 32)                                   # OP_REQ_IMPORT
    c.sendall(struct.pack(">HHI", 0x0111, 3, 0) + b"/sys/octo/1-1".ljust(256, b"\0") + b"1-1".ljust(32, b"\0") + struct.pack(">IIIHHHBBBBBB", 1, 2, 3, VID, PID, 0x0100, 0, 0, 0, 1, 1, 1))
    esperando = set(); print("enchufada", flush=True)
    with open(archivo, "ab", buffering=0) as f:
        while True:
            h = recibir(c, 48); cmd, seq, _, sentido, ep, _, largo = struct.unpack(">7I", h[:28])
            if cmd == 2:                                              # UNLINK
                q = struct.unpack(">I", h[20:24])[0]; est = -104 if q in esperando else 0; esperando.discard(q)
                c.sendall(struct.pack(">5Ii24x", 4, seq, 0, 0, 0, est)); continue
            dato = recibir(c, largo) if sentido == 0 and largo else b""
            if ep == 0:
                r = control(h[40:48]); est = -32 if r is None else 0; r = (r or b"")[:largo] if sentido else b""; n = len(r) if sentido else len(dato)
            elif sentido == 0: f.write(dato); r, n, est = b"", len(dato), 0
            else: esperando.add(seq); continue                        # la impresora no tiene nada para decir
            c.sendall(struct.pack(">5IiIIII8x", 3, seq, 0, 0, 0, est, n, 0, 0, 0) + r)

if sys.argv[1] == "servir":
    s = socket.socket(); s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1); s.bind(("127.0.0.1", 3240)); s.listen()
    while True:
        c, _ = s.accept(); c.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        def uno(c=c):
            try: atender(c, sys.argv[2])
            except (EOFError, OSError): print("desenchufada", flush=True)
        threading.Thread(target=uno, daemon=True).start()
else:
    c = socket.create_connection((sys.argv[2], 3240)); c.sendall(struct.pack(">HHI", 0x0111, 0x8003, 0) + b"1-1".ljust(32, b"\0"))
    r = recibir(c, 8 + 256 + 32 + 24); assert struct.unpack(">HHI", r[:8])[2] == 0
    open("/sys/devices/platform/vhci_hcd.0/attach", "w").write(f"0 {c.fileno()} {1 << 16 | 2} 3"); print("impresora enchufada")
