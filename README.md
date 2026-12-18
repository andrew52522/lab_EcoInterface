# Лабораторная работа № 3 · Eco.MaxMin · Вариант 26

Компонент на C выбирает максимум или минимум двух чисел. Десять методов работают с типами `int`, `long`, `float`, `double` и `long double`.

## События

Клиент через IEcoConnectionPointContainer находит точку подключения каждого объекта и вызывает Advise для одного общего приёмника A. Каждая точка хранит одну подписку. Для Unadvise важна пара из точки и cookie, поэтому одинаковые номера у разных объектов допустимы.

CLIENT показывает объект, аргументы и результат. SINK фиксирует OnCompare (операция, тип) и OnSelect (операция, тип, номер выбранного аргумента). Приёмник не получает имя объекта или значения аргументов.

| Активны | Вызов X.MaxInt(-5, 9) | Вызов Y.MinInt(-5, 9) |
|---|---|---|
| X и Y | 9, два события | −5, два события |
| Только Y | 9, без событий | −5, два события |
| Нет подписок | 9, без событий | −5, без событий |

## Сборка и запуск

Из корня проекта на Mac с Apple Silicon выполните команды ниже. Укажите свой каталог SDK по [инструкции](BUILD_REQUIREMENTS.md). Команда clean удаляет предыдущую сборку arm64.

```sh
export ECO_FRAMEWORK="$HOME/Downloads/Eco_labs/Eco.Framework"
make -C AssemblyFiles/Mac/clang_arm64 clean &&
make -C AssemblyFiles/Mac/clang_arm64 check-env all &&
./BuildFiles/Mac/arm64/UnitTest/EcoMaxMin
```

Для повторного запуска достаточно `./BuildFiles/Mac/arm64/UnitTest/EcoMaxMin`. Успешный запуск завершается с кодом 0 и строками

```
TOTAL LR1=12/12  cases=30/30  cycles=100/100  demo=6/6  callbacks=6/6
ALL=ok
```
