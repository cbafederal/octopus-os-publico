#!/usr/bin/env python3
"""Saca de la raíz de la ISO los firmwares que ninguna PC usa, para que entre la biblioteca. Uso: podar-firmware.py RAIZ
 - Chips de routers y de celulares/tablets ARM (la ISO es para PC x86): MediaTek mt79xx de puntos de acceso y mt81xx, Atheros IPQ y WCN de Snapdragon, NVIDIA Tegra.
 - Sonido Intel (SOF): queda lo firmado por Intel y las placas de PC.
 - Intel Wi-Fi: de cada placa vienen hasta 8 versiones del mismo firmware y el kernel carga la más nueva que conoce. Quedan las dos más nuevas de las que conoce ESTE kernel."""
import glob, gzip, os, re, shutil, sys
r = os.path.abspath(sys.argv[1]); F = r + "/lib/firmware/"; sac = 0
def sacar(p):
    global sac
    for x in glob.glob(F + p):
        if os.path.islink(x) or os.path.isfile(x): sac += 0 if os.path.islink(x) else os.path.getsize(x); os.unlink(x)
        else: sac += sum(os.path.getsize(os.path.join(d, a)) for d, _, l in os.walk(x) for a in l if not os.path.islink(os.path.join(d, a))); shutil.rmtree(x)
for p in ("mediatek/mt7996", "mediatek/mt7988", "mediatek/mt7987", "mediatek/mt798*", "mediatek/mt7622*", "mediatek/mt81*", "ath11k/IPQ*", "ath11k/WCN6750", "ath10k/WCN3990", "nvidia/tegra*",
    # sonido SOF: textos de depuración, copias con la firma de la comunidad (las PC piden la de Intel) y placas ARM
    "intel/sof/*.ldc", "intel/sof/community", "intel/sof-ipc4/*/*.ldc", "intel/sof-ipc4/*/community", "intel/sof-tplg/sof-imx*", "intel/sof-tplg/sof-mt8*"): sacar(p)
decl = {}
for m in ("iwlwifi", "iwlmvm", "iwlmld", "iwldvm"):
    for k in glob.glob(f"{r}/lib/modules/*/kernel/drivers/net/wireless/intel/iwlwifi/**/{m}.ko*", recursive=True) + glob.glob(f"{r}/lib/modules/*/kernel/drivers/net/wireless/intel/iwlwifi/{m}.ko*"):
        for l in [x.decode() for x in re.findall(rb"\0firmware=([^\0]+)", b"\0" + (gzip.open(k).read() if k.endswith(".gz") else open(k, "rb").read()))]:
            q = re.match(r"(?:intel/iwlwifi/)?(iwlwifi-.+)-c?(\d+)\.ucode$", l)
            if q: decl[q[1]] = max(decl.get(q[1], 0), int(q[2]))
assert len(decl) > 20, f"los módulos no dicen qué firmwares usa iwlwifi: {decl}"
fam = {}
for f in glob.glob(F + "intel/iwlwifi/*.ucode*") + glob.glob(F + "iwlwifi-*.ucode*"):
    q = re.match(r"(iwlwifi-.+)-c?(\d+)\.ucode", os.path.basename(f)); q and fam.setdefault((os.path.dirname(f), q[1]), []).append((int(q[2]), f))
for (d, n), l in fam.items():
    tope = decl.get(n)
    if tope is None: continue                                             # familia que este kernel no nombra: no se toca
    sirven = sorted({v for v, _ in l if v <= tope}, reverse=True)[:2]
    if not sirven: continue
    for v, f in l:
        if v not in sirven: sac += 0 if os.path.islink(f) else os.path.getsize(f); os.unlink(f)
while True:                                                              # enlaces que quedaron sin destino
    rotos = [os.path.join(d, a) for d, s, l in os.walk(F) for a in l + s if os.path.islink(os.path.join(d, a)) and not os.path.exists(os.path.join(d, a))]
    if not rotos: break
    for x in rotos: os.unlink(x)
print(f"firmwares que ninguna PC usa: {sac / 1e6:.0f} MB menos")
