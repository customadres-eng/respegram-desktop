# RespeGram Desktop — перебрендинг исходников

Исходники в этой папке получены из `C:\Users\user\Desktop\StaticGram.exe`
(StaticGram 7.4.4, форк Telegram Desktop) и переименованы в **RespeGram**.
Провенанс оригинала — в `README_STATICGRAM_SOURCES.md`, метаданные exe — в
`_binary_extract\`.

Git: ветка `respegram`, коммит `fd2c134` (базовый снимок — `51881a9`).

## 1. Что переименовано

Замена выполнена по всему дереву (кроме `.git`, `.gitmodules` и
`_binary_extract`), в тексте и в именах файлов/каталогов:

| Было | Стало |
|---|---|
| `StaticGram`, `Staticgram`, `staticGram`, `staticgram`, `STATICGRAM` | `RespeGram`, `Respegram`, `respeGram`, `respegram`, `RESPEGRAM` |
| `Telegram`, `telegram`, `TELEGRAM` | `RespeGram`, `respegram`, `RESPEGRAM` |
| каталог `Telegram\` | `RespeGram\` |
| `namespace Telegram` | `namespace RespeGram` |
| `org.telegram` (в Android-сабмодулях) | `org.respegram` |
| `*.staticgram.top` | `*.respegram.ru` |

Итог: изменено содержимое ~4 350 текстовых файлов, переименовано 31 путь
(каталоги и файлы с брендом в имени). Внутри дерева не осталось ни одного
вхождения `staticgram` (кроме этого файла и `README_STATICGRAM_SOURCES.md`,
сохранённого как исторический документ).

`namespace Telegram` → `namespace RespeGram` заменён согласованно во всех
файлах и во всех сабмодулях, поэтому код остаётся внутренне консистентным.
Внешние ссылки `github.com/telegramdesktop` в комментариях тоже переименованы.

## 2. Вставлен наш сервер (IP + RSA + отпечаток)

Файл: `RespeGram\SourceFiles\mtproto\mtproto_dc_options.cpp`

```cpp
constexpr auto kRespeGramServerHost = "_cfg.respegram.ru";
constexpr auto kRespeGramServerPort = 2398;
constexpr const char *kRespeGramServerFallbackIps[] = {
	"31.76.79.20",
};
```

- **IP:** `31.76.79.20`, порт **2398** (тот же порт, что слушает `telesrv` на
  RespeGram).
- **DoH-хост:** `_cfg.respegram.ru` — если подписанной TXT-записи нет, клиент
  просто использует запасной IP выше (запрос асинхронный, старт не блокирует).
- **RSA-ключ сервера** вставлен как PKCS#1 PEM в `sgServerKey0[]`
  (2048 бит). Источник: `/root/gramsrv/data/server_rsa.pub` на RespeGram.
- **Отпечаток** (SHA-1 от DER SubjectPublicKeyInfo):
  `4f2ca7fbda30544e5518526d5b56c4ff42ef988e`
  Он же указан комментарием рядом с ключом; клиент вычисляет его сам при
  разборе `res_pq`, отдельная константа не нужна.

Модуль ключа (hex, без пробелов):

```
D2C153940B171737C217B107B132977D3A96AE8271E8164B065F2CD69A3670E47950C242C7F55834284371A6340811E813E765F24DCA7FBDDBD21BD2DC4792B82D7EEAAEADFCF2F496048E31B68A2F667A36E6C0527D1170D925F298AE8ADA4D578B2DB8988EA1C1B775E4F22CD36A35F3A9D933BCB2C6BCB3AB9137B61B760D089126E98D802648D5CC5D69395F34B8C5305D59F6FD6585D8721B802ACA07B1C729F391793CFEFF49C3620DC8F811AAA2A57F843B2074BF8FB6AB109E1110C5AE8991FDAD642B11F875E968B25FED78AE8752F8C8727CB6425892A42139F4FF144A72A3868B764DA4286CE63FA9F5DEF8E045BE0958A05B4404C1AA8A35F5B9
```

`api_id` / `api_hash` в `RespeGram\SourceFiles\config.h` оставлены как есть
(17349 / `344583e4…`): `telesrv` не проверяет `api_id`, только сохраняет его в
сессии. Менять их нужно лишь если сервер начнёт валидацию.

## 3. Где что лежит

| Что | Файл |
|---|---|
| IP, порт, DoH-хост, RSA-ключ | `RespeGram\SourceFiles\mtproto\mtproto_dc_options.cpp` |
| `api_id` / `api_hash` | `RespeGram\SourceFiles\config.h` |
| Имя и версия продукта | `RespeGram\SourceFiles\core\version.h` |
| Установщик (имя, GUID, URL) | `RespeGram\build\setup.iss` |
| Лента обновлений | `RespeGram\SourceFiles\core\update_checker.cpp` |
| Фирменные модули (`sg_*`) | `RespeGram\SourceFiles\respegram\` |

## 4. Что намеренно не менялось

- `.gitmodules` — URL сабмодулей оставлены реальными, иначе `git submodule`
  перестанет работать. Пути внутри файла обновлены на `RespeGram/`.
- Служебные `.git`-файлы сабмодулей и `.git\modules\*`.
- `_binary_extract\` — извлечённые из оригинального exe метаданные, это улики,
  их переименование исказило бы доказательства.
- `README_STATICGRAM_SOURCES.md` — отчёт о провенансе оригинала.

## 5. Сборка

```bat
cd /d C:\Users\user\Desktop\staticgram
git submodule update --init --recursive
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

Требуется Qt 6.11.2, MSVC 2022, CMake ≥ 3.24. В репозитории также есть
`.github\workflows` — сборка Windows x64 в GitHub Actions.

## 6. Ограничения

- **Проект не компилировался и не запускался**: в этой среде нет Qt/MSVC и
  ~40-минутной сборки. Переименование идентификаторов выполнено согласованно,
  но гарантировать сборку без прогона нельзя.
- Изменения внутри сабмодулей лежат в их рабочих копиях и не закоммичены в
  самих сабмодулях (в корневом репозитории они видны как `M`).
- Лента обновлений указывает на `respegram.ru`, где desktop-обновлений нет:
  автопроверка будет получать 404, на работу клиента это не влияет.
- Лицензия исходного проекта — GPL-3.0 (`LICENSE`, `LEGAL`). Переименование
  не отменяет требования GPL при распространении бинарников.
