# Open Window Counter

Чистий open-source проєкт для аналізу frame windows (вікон натискань) у Geometry Dash:
1. **Geode C++23 мод (`open-window-counter/`)** під Geode `6.1.0` / GD `2.2091`.
2. **Супутній CLI-аналізатор логів (`tools/WindowLogAnalyzer/`)** на .NET 10, сумісний як із логами цього мода, так і з локальними форматами даних (`timing-eligibility.json`, `baseline-*.csv`, `corridor-*.tsv`).

## Можливості мода
- Підрахунок натискань і опційно відпускань (`count-releases`) для Player 1 та Player 2.
- Налаштовувана частота фізики TPS (`60`, `120`, `240`, `360` або `Custom`).
- Опційний **CBF-режим** (`cbf-mode`) з оцінкою sub-frame зміщення у мілісекундах та дробових кадрах.
- Ігровий оверлей (`OverlayNode`): останнє вікно, мінімальне вікно за спробу, середнє значення, загальна кількість кліків, індекс щільності `L*` і колірна індикація по діапазонах (`1f`, `2f`, `3f`, `4f`, `5f+`).
- Налаштування у `mod.json`: позиція X/Y, масштаб, прозорість, формат (`Full` / `Compact` / `Minimal`), одиниці (`Frames` / `Milliseconds` / `Both`), автоекспорт у `CSV` / `TSV` / `JSON`.

## Збірка Geode-мода (за наявності Geode SDK)
```powershell
cd open-window-counter
geode build
```
Потрібні змінні/інструменти: `GEODE_SDK` (v5.0.0+), `geode` CLI, CMake 3.21+, компілятор C++23 (MSVC / Clang).

## Збірка та запуск CLI-аналізатора логів
```powershell
cd open-window-counter/tools/WindowLogAnalyzer
dotnet build
dotnet run -- --self-test
dotnet run -- --input ..\..\..\jade.counter\recordings\10243130962054451968\timing-eligibility.json --tps 240
```
