#!/bin/bash
# Fotos de la luz de la reparación, en ráfaga. Uso (root): tests/autorreparar/luces.sh CARPETA_ISO [CARPETA]
cd "$(dirname "$0")/../.." || exit 1; T=${2:-/tmp/octo-luces}; I=$T/iso; rm -rf "$T"; mkdir -p "$T/fotos" "$T/x"; cp -a "$1" "$I"; install -m755 tests/autorreparar/luces-adentro.sh "$T/x/prueba.sh"
while [ $(( $(stat -c %s "$I/boot/initrd.xz") % 4 )) -ne 0 ]; do printf '\0' >> "$I/boot/initrd.xz"; done; ( cd "$T/x"; echo prueba.sh | cpio -o -H newc --quiet ) >> "$I/boot/initrd.xz"
sed -i 's/quiet loglevel=3/console=ttyS0 loglevel=3/; s/^set timeout=10/set timeout=1/' "$I/boot/grub/grub.cfg"; sbattach --remove "$I/boot/vmlinuz" 2>/dev/null; rm -rf "$I/boot/grub/i386-pc" "$I/boot/efi.img" "$I/boot/boot.cat" "$I"/octopus.firma*; OCTO_VERSION=prueba sh tools/armar-iso.sh "$I" "$T/p.img" >/dev/null 2>&1; rm -rf "$I"; truncate -s 8G "$T/p.img"
timeout 900 qemu-system-x86_64 -m 4096 -smp 2 -cpu Nehalem -display none -vga std -no-reboot -serial "file:$T/log" -monitor "unix:$T/mon,server,nowait" -nic user,model=e1000 -device qemu-xhci -drive if=none,id=u,format=raw,file="$T/p.img" -device usb-storage,drive=u & Q=$!
python3 -I - "$T" $Q <<'P'
import os, socket, sys, time
T, q = sys.argv[1], int(sys.argv[2]); n = 0
while not os.path.exists(T + "/mon"): time.sleep(.2)
s = socket.socket(socket.AF_UNIX); s.connect(T + "/mon"); s.settimeout(3)
def cmd(c):
    s.send((c + "\n").encode()); b = b""
    while b.count(b"(qemu)") < 1:
        try: b += s.recv(65536)
        except TimeoutError: break
time.sleep(1); s.recv(65536)
while os.path.exists(f"/proc/{q}"):
    l = open(T + "/log", errors="replace").read() if os.path.exists(T + "/log") else ""
    r = [x.split()[1] for x in l.splitlines() if x.startswith("RAFAGA")]
    if len(r) > n:
        t = time.time()
        for k in range(45): cmd(f"screendump {T}/fotos/{r[n]}-{k:02d}-{time.time() - t:.2f}.ppm"); time.sleep(.13)
        n += 1
    if "\nFIN" in l: break
    time.sleep(.05)
P
kill $Q; grep -a "^R" "$T/log" | tr -d '\r'; rm -f "$T/p.img"
