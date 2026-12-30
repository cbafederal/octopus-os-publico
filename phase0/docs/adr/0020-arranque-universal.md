# ADR 0020 — Arranque en cualquier configuración de BIOS/UEFI

Fecha: 2026-12-13 · Estado: aceptada

## Contexto
La ISO x86_64 (grub-mkrescue) arrancaba solo con BIOS/CSM o UEFI de 64 bits **con Secure Boot apagado**. En la notebook de prueba
(Celeron N2840, Bay Trail) la PC "iba directo a Windows". Equipos así suelen tener Secure Boot prendido y a veces UEFI de 32 bits.
El sistema operativo no puede cambiar la BIOS antes de arrancar: la ISO tiene que adaptarse a ella.

## Decisión
- `tools/armar-iso.sh` reemplaza a grub-mkrescue + `mbr-hibrido.py` en la imagen x86_64. Arma con xorriso una ISO híbrida con MBR
  (sin GPT): entrada 1 = ISO (0x17), entrada 2 = partición EFI (0xEF, etiqueta OCTO_EFI); `octo-persist` sigue agregando OCTODATA como 3.
- **BIOS:** GRUB i386-pc (El Torito + boot_hybrid.img): CD y pendrive.
- **UEFI 64 con Secure Boot:** shim firmado por Microsoft (paquete shim-signed) → GRUB firmado por Canonical (gcdx64) → kernel firmado
  con la llave propia de OCTOPUS (sbsign). La llave pública va como `OCTOPUS.cer` en la partición EFI y en la ISO. Si Secure Boot está
  prendido y la llave no está registrada, `grub.cfg` lo explica en pantalla y abre **MokManager** (Enroll key from disk → OCTOPUS.cer),
  una sola vez por equipo. Hay también una entrada de menú para registrarla. Sin Secure Boot, la firma no cambia nada.
- **UEFI de 32 bits con CPU de 64:** `BOOTIA32.EFI` (GRUB i386-efi autónomo) carga el kernel de 64 bits. Sin Secure Boot de 32 bits.
- Los tres GRUB encuentran la ISO por el archivo marca `/.octopus-x64` y leen el mismo `boot/grub/grub.cfg`.
- **Llave de firma** en `~/.octopus-firma` (o `$OCTO_FIRMA`), fuera del repo. Se crea sola la primera vez. Si se pierde, cada equipo
  tiene que registrar la llave nueva.

## Consecuencias
- Pruebas: `tests/qemu-arranque/run.sh` (10 casos): BIOS pendrive y CD; UEFI 64; UEFI 64 Secure Boot con llaves de Microsoft sin registrar
  (frena, explica y abre MokManager) y con OCTOPUS.cer registrada (arranca, el kernel ve Secure Boot prendido); UEFI 32; y pendrive con
  OCTODATA agregada por UEFI y por BIOS.
- La ISO crece ~11 MB (shim, MokManager, GRUB firmado, GRUB de 32 bits, módulos de BIOS).
- Queda afuera: la imagen i686 sigue con grub-mkrescue (equipos viejos, sin Secure Boot). Arrancar desde Ventoy usa el camino de Ventoy.
