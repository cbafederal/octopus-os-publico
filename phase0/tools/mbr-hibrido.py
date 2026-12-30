#!/usr/bin/env python3
"""Convierte la tabla GPT que deja grub-mkrescue en una tabla MBR híbrida (estilo isohybrid):
  entrada 1: tipo 0x17, cubre toda la ISO (así octo-persist no pisa la ISO)
  entrada 2: tipo 0xEF, la partición EFI (UEFI arranca desde ella)
Sin GPT, octo-persist puede agregar OCTODATA en la entrada 3 y el pendrive sigue arrancando
por UEFI y por BIOS. Uso: mbr-hibrido.py imagen.iso"""
import struct, sys, uuid
ESP = uuid.UUID("C12A7328-F81F-11D2-BA4B-00A0C93EC93B").bytes_le
f = open(sys.argv[1], "r+b"); img = bytearray(f.read(512 * 64))
assert img[446 + 4] == 0xEE and img[512:520] == b"EFI PART", "la imagen no tiene GPT de grub-mkrescue"
ent_lba, n_ent, ent_sz = struct.unpack_from("<QII", img, 512 + 72)
f.seek(0, 2); total = f.tell() // 512
f.seek(ent_lba * 512); ents = f.read(n_ent * ent_sz)
esp = None
for i in range(n_ent):
    e = ents[i * ent_sz:(i + 1) * ent_sz]
    if e[:16] == ESP: esp = struct.unpack_from("<QQ", e, 32)
assert esp, "no encontré la partición EFI"
def entrada(tipo, ini, n, act=0):
    return struct.pack("<B3sB3sII", act, b"\xfe\xff\xff", tipo, b"\xfe\xff\xff", ini, n)
mbr = entrada(0x17, 0, total, 0x80) + entrada(0xEF, esp[0], esp[1] - esp[0] + 1) + b"\0" * 32
img[446:510] = mbr
img[512:512 * 34] = b"\0" * (512 * 33)       # sin GPT primaria: el MBR manda
f.seek(0); f.write(img[:512 * 34])
f.seek((total - 33) * 512); f.write(b"\0" * (512 * 33))  # sin GPT de respaldo
f.close()
print(f"MBR híbrido: ISO 0-{total - 1}, EFI {esp[0]}-{esp[1]}")
