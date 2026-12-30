# Kernel de Fase 0

Linux 6.8 (fuente del paquete Ubuntu `linux-source-6.8.0`), i686, sin módulos.

```sh
tar xjf /usr/src/linux-source-6.8.0.tar.bz2 && cd linux-source-6.8.0
make ARCH=i386 tinyconfig
./scripts/kconfig/merge_config.sh -m .config ../kernel/octopus-i686.fragment
make ARCH=i386 olddefconfig
make ARCH=i386 -j"$(nproc)" bzImage
cp arch/x86/boot/bzImage ../kernel/bzImage
```

`config-6.8-octopus-i686` es el `.config` completo resultante. Incluye: CPU 686 sin PAE, ACPI,
SATA/PATA (Intel ICH, AMD/ATI), USB 1.1/2.0/3.0 + almacenamiento, teclado PS/2 y USB, touchpad
Synaptics/ALPS, framebuffer VESA, ISO9660, FAT, ext4. No incluye red, audio ni Wi-Fi.

## Kernel x86_64 (imagen de 64 bits, UEFI)

```sh
mkdir linux-x64 && tar xjf /usr/src/linux-source-6.8.0.tar.bz2 -C linux-x64 --strip-components=1 && cd linux-x64
make ARCH=x86_64 tinyconfig
grep -v -E 'M686|HIGHMEM' ../kernel/octopus-i686.fragment > /tmp/f1
sed 's/=m$/=y/' ../kernel/octopus-net.fragment > /tmp/f2
./scripts/kconfig/merge_config.sh -m .config /tmp/f1 /tmp/f2 ../kernel/octopus-fs.fragment ../kernel/octopus-x86_64.fragment
make ARCH=x86_64 olddefconfig && make ARCH=x86_64 -j"$(nproc)" bzImage
cp arch/x86/boot/bzImage ../kernel/bzImage-x86_64
```

`config-6.8-octopus-x86_64` es el `.config` resultante: EFI stub, efifb, red integrada, exFAT/NTFS3, IA32_EMULATION.
