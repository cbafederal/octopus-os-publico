# Arrancar OCTOPUS desde el pendrive

Sirve en PC de 64 bits con BIOS viejo o UEFI, con Secure Boot prendido o apagado.

1. **Grabá la ISO** con Rufus en modo **DD** (o con balenaEtcher). Se borra lo que tenga el pendrive.
2. **Apagá la PC del todo.** En Windows, desactivá antes el «Inicio rápido»: Panel de control → Opciones de energía → Elegir el comportamiento de los botones.
3. **Prendé y abrí el menú de arranque** apretando varias veces `F12`, `F11`, `F10`, `F9`, `F7` o `Esc`, según la marca. Elegí el pendrive.
4. **Si Secure Boot está prendido**, la primera vez aparece una pantalla azul (MokManager): `Enroll key from disk` → `OCTO_EFI` → `OCTOPUS.cer` → `Continue` → `Yes` → `Reboot`. Es una sola vez por PC.

**¿No aparece el pendrive?** En la BIOS activá «USB Boot» y, si existe, «CSM» o «Legacy».

**Para que quede guardado lo que hagas,** tocá **«Sin guardar»** en la barra. OCTOPUS usa el lugar libre del pendrive que arrancó y no escribe en el disco.

**Con Ventoy** arranca, pero no puede guardar en el pendrive.
