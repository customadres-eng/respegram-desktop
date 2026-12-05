> **Актуальное состояние:** дерево переименовано в RespeGram и настроено на
> сервер `31.76.79.20` — см. `REBRAND_RESPEGRAM.md`. Этот файл описывает
> исходный exe и провенанс, поэтому в нём сохранены прежние имена.

# StaticGram — исходники

Папка получена из `C:\Users\user\Desktop\StaticGram.exe` (276 135 936 байт).
Ниже — что это за файл, откуда взяты исходники и чем подтверждено соответствие.

## Коротко

`StaticGram.exe` — нативное Windows-приложение на **C++/Qt** (форк Telegram Desktop),
а не .NET / Python / Electron. Поэтому «декомпилировать в исходный C++» нельзя:
в бинаре нет ни байткода, ни PDB, ни встроенного архива с сурсами.

Реальные исходники этого форка лежат в открытом репозитории, и версия в репозитории
совпадает с версией в exe. Именно они и склонированы в эту папку.

## Провенанс исходников

| Параметр | Значение |
|---|---|
| Репозиторий | https://github.com/serrov3061/Static-Desktop |
| Ветка | `sg-744` |
| Коммит (HEAD) | `df113aecfc9d222b7a7e60e249b3a2d67370baef` |
| Дата коммита | 2026-11-15 17:50:28 +0000 |
| Сообщение | `fix(dns): new .ton names: letters and digits only, starting with a letter` |
| Лицензия | GPL-3.0 (`LICENSE`, `LEGAL`) |
| Размер репозитория | ~248 МБ, 38 git-сабмодулей |
| Тегов/релизов | нет |

Ветка `sg-744` выбрана потому, что в ней `Telegram/SourceFiles/core/version.h`:

```cpp
constexpr auto AppName = "StaticGram"_cs;
constexpr auto AppVersion = 7004004;
constexpr auto AppVersionStr = "7.4.4";
```

Другие ветки: `sg-moka` (= 7.4.1, дефолтная), `sg-moka-fixes-1110`, dependabot-ветки.

## Доказательства, что сурсы — от этого exe

1. **Версия из ресурсов exe** (`_binary_extract/version_info.txt`):
   `FileVersion = 7.4.4.0`, `ProductName = StaticGram`, `CompanyName = StaticGram`,
   `LegalCopyright = Copyright (C) 2014-2026`.
2. **Версия в исходниках**: `AppVersionStr = "7.4.4"` / `AppVersion = 7004004` — совпадает.
3. **Встроенные пути сборки в бинаре**: в exe найдено 873 пути вида
   `D:\a\Static-Desktop\Static-Desktop\TBuild\Static-Desktop\Telegram\SourceFiles\...`
   — это ровно структура этого репозитория (сборка в GitHub Actions).
4. **699 из 873 путей** уже присутствуют в клоне; остальные 174 — файлы
   сабмодулей (`Telegram/lib_*`, `Telegram/ThirdParty/*`) и сгенерированные
   `out/Telegram/gen/*`. Список: `_binary_extract/source_paths_missing.txt`.
5. **Фирменные строки** в бинаре: `StaticGram`, `mokaGram`, `mokagram`-код
   (`Telegram/SourceFiles/mokagram/streamer/mokagram_streamer.cpp` есть в клоне),
   Qt 6.11.2.
6. **Дата**: exe записан 16.11.2026, HEAD ветки — 15.11.2026, т.е. сборка
   сделана сразу после этого коммита.

## Что лежит в папке

```
staticgram\
  Telegram\            — основной код клиента (C++/Qt)
    SourceFiles\       — core, ui, boxes, settings, calls, mokagram, ...
  cmake\, cmake_helpers\, tools\, tasks\, docs\, snap\, lib\
  .github\workflows\   — CI-сборка (в т.ч. Windows)
  CMakeLists.txt, LEGAL, LICENSE, README.md, MOKAGRAM_NOTICE.md
  _binary_extract\     — извлечённые из exe метаданные (см. ниже)
  README_STATICGRAM_SOURCES.md — этот файл
```

### `_binary_extract\`

| Файл | Содержимое |
|---|---|
| `pe_info.json` | PE-заголовок: секции, timestamp, entry point, импорты, delay-imports, version info |
| `version_info.txt` | VERSIONINFO из ресурсов |
| `manifest_1.xml` | встроенный манифест (DPI-aware, UTF-8, asInvoker) |
| `icons\group_None.ico` | иконка приложения, восстановленная из RT_GROUP_ICON + RT_ICON |
| `source_paths.txt` | 873 встроенных пути исходников (нормализованы в `/`) |
| `source_paths_missing.txt` | 174 пути, отсутствующих в клоне (сабмодули/генерённое) |
| `strings_interesting.txt` | 3 139 «интересных» строк (бренд, URL, версии, mokagram) |
| `strings_all.txt.gz` | все ASCII-строки ≥6 символов (~5 МБ в gzip) |
| `summary.json` | сводка: 873 / 699 / 174 / 3139 / 1 / 1 |

Характеристики exe: PE32+ x64, GUI, timestamp `1794791489` (2026-11-15),
секции `.text` 0x796FABE, `.rdata` 0x3D3F53C, `.data` 0x4F2DAAC, `.pdata`,
`.qtmimed`, `.rsrc`, `.reloc`; overlay отсутствует; debug-запись type 13
(Pogo/embedded, без имени PDB); подписи Authenticode нет.

## Сабмодули

В `.gitmodules` — 38 сабмодулей. Клон сделан с `--depth 1`, поэтому сначала
папки `Telegram/lib_*` и `Telegram/ThirdParty/*` были пустыми. Догрузить:

```bat
cd /d C:\Users\user\Desktop\staticgram
git submodule update --init --recursive --depth 1 --jobs 8
```

Если нужна полная история (для `git blame`/сборки из тега):

```bat
git fetch --unshallow
git submodule update --init --recursive
```

## Сборка (кратко)

Инструкция — `README.md` и `.github/workflows/` в корне. В общем виде:

```bat
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

Официально проект собирается в GitHub Actions (Windows x64, Qt 6.11.2,
MSVC). Локальная сборка требует Qt 6.11.2, CMake ≥ 3.24, MSVC 2022 и
инициализированных сабмодулей.

## Правовая заметка

Проект распространяется под **GPL-3.0**. Это неофициальный форк Telegram
Desktop; «Telegram» — товарный знак Telegram FZ-LLC. Исходники предоставлены
как есть, без гарантий; использование — на ваш риск.
