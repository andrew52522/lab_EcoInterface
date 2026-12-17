#!/bin/sh
set -eu
unset CDPATH
root=$(cd -P "$(dirname "$0")" && pwd)
image="$root/work/MySimpleEcoOS/AssemblyFiles/EcoOS/aarch64_gcc_13_2_1/kernel8.img"
qemu=${QEMU:-"$root/environment/qemu-8.2.2/xpack-qemu-arm-8.2.2-1/bin/qemu-system-aarch64"}
if [ ! -s "$image" ] || [ ! -r "$image" ]; then
    printf 'Нет доступного образа %s. Выполните build.sh.\n' "$image" >&2
    exit 1
fi
if [ ! -f "$qemu" ] || [ ! -x "$qemu" ]; then
    echo 'Укажите в QEMU полный путь к qemu-system-aarch64 из xPack QEMU ARM 8.2.2-1.' >&2
    exit 1
fi
version=$("$qemu" --version)
if [ "$(printf '%s\n' "$version" | head -n 1)" != 'xPack QEMU emulator version 8.2.2 (v8.2.2-xpack)' ]; then
    printf 'Нужен xPack QEMU ARM 8.2.2-1. Обнаружено: %s\n' "$version" >&2
    exit 1
fi
exec "$qemu" -M raspi3b -kernel "$image" -display cocoa -serial stdio "$@"
