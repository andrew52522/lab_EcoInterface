# Среда сборки

Проверено на macOS 26.7 (25G229), Apple Silicon arm64. Использованы Apple Clang 21.0.0 (clang-2100.3.34.2), GNU Make 3.81 и Command Line Tools 27.0.0.0.1788430756. Достаточно CLT с clang, ar, make и macOS SDK (Foundation и Cocoa). Полный Xcode, Eco Wizard, VS Code и Harness для сборки и запуска не требуются.

## Eco.Framework

Используется локальный комплект SDK без подтверждённого общего номера версии. В переменной ECO_FRAMEWORK укажите абсолютный путь к каталогу, внутри которого лежат Eco.Core1, Eco.InterfaceBus1, Eco.MemoryManager1, Eco.FileSystemManagement1 и Eco.System1. Пример приведён в README. По умолчанию Makefile ищет $HOME/Downloads/Eco.Framework. Используйте путь без пробелов для файлов зависимостей Make.

Нужны SharedFiles первых четырёх компонентов и следующие статические библиотеки в BuildFiles/Mac/arm64/StaticRelease каждого соответствующего компонента. SHA-256 идентифицирует проверенный комплект.

```
6cab5093689c65e31cbff8deecaf0d1d204d4eabdc9ba45d64d0f3440e794ba4  Eco.System1/BuildFiles/Mac/arm64/StaticRelease/lib00000000000000000000000053595333.a
bf683594ea2b031f39172bc9e89a165080eb249a07860fd151cd1292e37e91be  Eco.InterfaceBus1/BuildFiles/Mac/arm64/StaticRelease/lib00000000000000000000000042757331.a
3559ea6b73405a257a99d4d239477077e038faff8ce9b695d09ecdd3566b75f8  Eco.MemoryManager1/BuildFiles/Mac/arm64/StaticRelease/lib0000000000000000000000004D656D31.a
1f13537960bb82d668a230fc39dd843b39f906dc8fba961c3d7aa9cb9d9281b7  Eco.FileSystemManagement1/BuildFiles/Mac/arm64/StaticRelease/lib00000000000000000000000046534D31.a
```

В корне проекта выполните `make -C AssemblyFiles/Mac/clang_arm64 check-env`. При MISSING проверьте указанный файл. Сборка использует C89 и создаёт библиотеку Eco.MaxMin и UnitTest. Готовому приложению из архива не нужны SDK и средства компиляции. Минимальная версия в Mach-O — macOS 26.0, фактический запуск проверен на 26.7.
