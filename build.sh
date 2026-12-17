#!/bin/sh
# ЛР4. Чистая сборка штатными Makefile.
set -eu
fail() { printf 'Ошибка сборки: %s\n' "$*" >&2; exit 1; }
unset CDPATH MAKEFLAGS MFLAGS MAKEFILES GNUMAKEFLAGS
root=$(cd -P "$(dirname "$0")" && pwd)
src="$root/work"
arch=AssemblyFiles/EcoOS/aarch64_gcc_13_2_1
lib=BuildFiles/EcoOS/arm64-v8a/StaticRelease
os=MySimpleEcoOS/$arch
modules='Eco.MemoryManager1Lab Eco.Mutex1Lab Eco.Semaphore1Lab Eco.TaskScheduler1Lab'

: "${ECO_FRAMEWORK:?Задайте путь к каталогу Eco.Framework}"
: "${ECO_TOOLCHAIN:?Задайте путь к каталогу с комплектом GCC}"
sdk=$(cd -P "$ECO_FRAMEWORK" && pwd) || fail "Проверьте ECO_FRAMEWORK"
tools=$(cd -P "$ECO_TOOLCHAIN" && pwd) || fail "Проверьте ECO_TOOLCHAIN"
[ -f "$sdk/Eco.Core1/SharedFiles/IEcoBase1.h" ] || fail "В ECO_FRAMEWORK отсутствует Eco.Core1"
case $(uname -s) in
    Darwin) platform=macos-$(uname -m) ;;
    Linux)  platform=linux-x86_64 ;;
    *) fail "Нужны macOS или Linux с комплектом Eco GCC" ;;
esac
bin="$tools/eco-aarch64-none-elf-gcc-13.2.0-$platform/bin"
make --version | grep -q 'GNU Make' || fail "Требуется GNU Make"
for tool in gcc gcc-ar ar as ld nm objdump objcopy; do
    [ -x "$bin/aarch64-none-elf-$tool" ] || fail "Нет $bin/aarch64-none-elf-$tool"
done
[ "$("$bin/aarch64-none-elf-gcc" -dumpfullversion)" = 13.2.0 ] || fail "Требуется GCC 13.2.0"

# Makefile подставляют пути SDK без кавычек. Короткие ссылки также работают с пробелами.
tmp=$(mktemp -d /tmp/eco-lab4.XXXXXXXX)
trap 'rm -rf "$tmp"' EXIT
trap 'exit 1' HUP INT TERM
ln -s "$sdk" "$tmp/sdk"
ln -s "$tools" "$tmp/tools"
export ECO_FRAMEWORK="$tmp/sdk" ECO_TOOLCHAIN="$tmp/tools"
export PATH="$bin:$PATH"
cd "$tmp"
for m in $modules MySimpleEcoOS; do
    mkdir -p "$m/$arch" "$m/SourceFiles"
    cp "$src/$m/$arch/Makefile" "$m/$arch/"
    cp "$src/$m/SourceFiles/"*.c "$m/SourceFiles/"
    if [ "$m" != MySimpleEcoOS ]; then
        mkdir -p "$m/$lib"
        cp -R "$src/$m/HeaderFiles" "$src/$m/SharedFiles" "$m/"
    fi
done
cp "$src/MySimpleEcoOS/SourceFiles/entry.S" MySimpleEcoOS/SourceFiles/
cp "$src/$os/startup.ld" "$os/"

flags='-DECO_LIB -DECO_QEMU_C1'
for m in $modules; do
    opts=-DECO_LIB
    if [ "$m" = Eco.TaskScheduler1Lab ]; then opts=$flags; fi
    make -C "$m/$arch" all TARGET=1 DEBUG=0 CCFLAGS_TARGET="$opts"
done
make -C "$os" Pi3-64 TARGET=1 DEBUG=0 CCFLAGS_TARGET="$flags"
[ -s "$os/kernel8.img" ] || fail "Пустой образ"
for symbol in EcoMain EcoContextC1 RunSuite; do
    grep -q " $symbol$" "$os/kernel.map" || fail "В ядре отсутствует $symbol"
done

# Публикация только после успешной линковки и проверки профиля.
for m in $modules; do
    mkdir -p "$src/$m/$lib"
    cp "$m/$lib/"*.a "$src/$m/$lib/"
done
cp "$os/kernel.elf" "$os/kernel.list" "$os/kernel.map" "$src/$os/"
cp "$os/kernel8.img" "$src/$os/kernel8.img"
printf '\nГотово: %s\n' "$src/$os/kernel8.img"
