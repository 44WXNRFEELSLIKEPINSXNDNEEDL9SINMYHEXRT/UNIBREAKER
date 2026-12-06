# UniShop

Учебная библиотека и CLI магазина на C11. Результаты курсового аудита, модель угроз и каталог дефектов находятся в [отчёте Markdown](audit/REPORT.md) и [оформленной курсовой работе Word](<audit/Курсовая работа — аудит UniShop.docx>). Исходная версия для сравнения — `3655b7c`.

## Сборка

Требуются Linux или WSL2, GCC 11+ или Clang 14+, CMake 3.20+ и заголовки OpenSSL. Для полного аудита дополнительно нужны Python 3.9+, gcovr 5.2+, cppcheck, scan-build, Valgrind и runtime libFuzzer для Clang.

```bash
cmake -S . -B /tmp/unishop-build -DCMAKE_BUILD_TYPE=Debug
cmake --build /tmp/unishop-build
ctest --test-dir /tmp/unishop-build --output-on-failure
/tmp/unishop-build/unishop_cli
```

## Аудит

```bash
podman build -t unishop-audit -f audit/Containerfile audit
mkdir -p /tmp/unishop-results
podman run --rm --network=none --userns=keep-id --security-opt label=disable \
  -v "$PWD:/source:ro" -v /tmp/unishop-results:/results -w /source \
  unishop-audit bash scripts/audit.sh /results
```

При наличии инструментов можно выполнить `bash scripts/audit.sh /tmp/unishop-results` на хосте. Вторым аргументом можно выбрать проверку `coverage`, `sanitizers`, `static`, `valgrind`, `fuzz` или `mutation`. Для тестов используются временные каталоги. [HTML-отчёт](audit/results/coverage/index.html), текстовое покрытие и журналы сохранены в `audit/results/`.

### Сравнение двух ревизий

Выполните из корня проекта UniShop.

```bash
baseline=$(mktemp -d)
git -C "$(git rev-parse --show-toplevel)" archive 3655b7c:testing-c-coursework |
  tar -xf - -C "$baseline"
bash scripts/compare_baseline.sh "$baseline" /tmp/unishop-results
```

## Форматы и контракт API

- Импорт принимает одиночную строку `sku,name,price_cents,stock` до 128 байт включительно. Числа задаются десятичными цифрами. Конечный LF или CRLF допускается. CSV-экспорт предназначен для просмотра каталога и поддерживает кавычки, разделители и переводы строк в текстовых полях.
- Бинарный формат `USHP` v1 использует порядок байтов big-endian. Заголовок содержит 4 байта magic, 2 байта версии и 2 байта числа записей. Каждая запись начинается с 2 байтов длины полезной нагрузки. В нагрузке находятся длины SKU и имени по 1 байту, цена в 8 байтах, остаток в 4 байтах и обе строки в указанном порядке без терминальных нулей. Загрузка прежнего формата дампов возвращает ошибку формата. Права создаваемых при атомарной записи файлов равны `0600`.
- `us_cart_subtotal_checked` возвращает код статуса и записывает сумму при успехе. В заказе `order.cart` хранит снимок с товарами по значению. Ссылки `inventory` нужны до оплаты или отмены, поэтому соответствующие товары должны оставаться доступными. Вызовы с общей изменяемой структурой требуют внешней синхронизации.
- Для выдачи токена восстановления требуется выходной буфер размером `US_TOKEN_MAX`. Время передаётся в секундах Unix. SKU и username нормализуют регистр букв ASCII.
