# Условия сборки и запуска ЛР4

|Параметр|Проверенная конфигурация|
|---|---|
|Хост|macOS 26.7 (25G229), Apple Silicon arm64|
|Цель|Raspberry Pi 3B, AArch64, bare metal|
|Исходная поставка|Eco.Lab4_20261202|
|SDK|Eco.Framework_20261201|
|Компилятор|Eco GNU aarch64-none-elf-gcc 13.2.0|
|Бинарные инструменты|GNU Binutils 2.42|
|Сборка|GNU Make 3.81, /bin/sh|
|Эмулятор|xPack QEMU ARM 8.2.2-1, версия 8.2.2 (v8.2.2-xpack), raspi3b, Cocoa|

## Настройка

Исправьте примеры путей под расположение распакованных комплектов. Кавычки нужны для путей с пробелами.

```sh
export ECO_FRAMEWORK="$HOME/Eco/Eco.Framework"
export ECO_TOOLCHAIN="$HOME/Eco/toolchain"
export QEMU="$HOME/Eco/xpack-qemu-arm-8.2.2-1/bin/qemu-system-aarch64"
```

- В `ECO_FRAMEWORK` должны находиться `Eco.Core1/SharedFiles/IEcoBase1.h` и остальные компоненты SDK со статическими библиотеками для arm64-v8a.
- В `ECO_TOOLCHAIN` должен находиться каталог `eco-aarch64-none-elf-gcc-13.2.0-macos-arm64/bin` с инструментами `aarch64-none-elf-*`. GNU Make должен быть доступен через PATH.
- `QEMU` задаёт путь к исполняемому файлу. Без переменной скрипт ищет только `environment/qemu-8.2.2/xpack-qemu-arm-8.2.2-1/bin/qemu-system-aarch64` рядом с проектом и проверяет строку версии.

## Команды из корня проекта

```sh
# Только запуск готового ядра
sh ./run_macos.sh

# Полная сборка и запуск при успехе
sh ./build.sh && sh ./run_macos.sh
```

Сборка требует записи в каталог проекта и /tmp. В чистом временном каталоге штатные Makefile собирают Eco.MemoryManager1Lab, Eco.Mutex1Lab, Eco.Semaphore1Lab и Eco.TaskScheduler1Lab с целью `all TARGET=1 DEBUG=0` (StaticRelease), затем MySimpleEcoOS с целью `Pi3-64 TARGET=1 DEBUG=0`. После успешной проверки результаты копируются в штатные каталоги под `work/`.

Параметр `CCFLAGS_TARGET='-DECO_LIB -DECO_QEMU_C1'` передаётся планировщику и ОС. В данной модели QEMU штатный ARM Timer не даёт нужных прерываний. Флаг включает канал сравнения C1 System Timer, переключение контекста и встроенные проверки SRTF. Обычный вызов Makefile без этого флага выбирает последовательную демонстрацию. Профиль предназначен для эмулятора.

## Контроль результата

```sh
shasum -a 256 work/MySimpleEcoOS/AssemblyFiles/EcoOS/aarch64_gcc_13_2_1/kernel8.img
```

Для поставленных исходных данных ожидается `ebc4124a7ed5e0f3499dc73768ce76bdda81bbc2d786367cd53d782122c2ac20` (750322 байта). После запуска на странице Summary должно быть 24/24. При изменении примеров допускаются только положительные длительности и общий горизонт до 63 квантов, включая простой. Для PASS каждого свойства нужен соответствующий случай в серии.
