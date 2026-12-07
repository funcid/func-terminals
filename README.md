# Proof of Concept: Card reader

Идея после ролика Veritasium — [The Secret Spy Tech Inside Every Credit Card](https://www.youtube.com/watch?v=YSJY3DvnybE).

Lab-ридер бесконтактных карт на Arduino Uno + PN532. Поднёс карту → Serial → публичные EMV-записи (включая PAN). Нет сертифицированного L1/L2 kernel и нет host-авторизации.

**Прошивка за 3 шага**

1. Lib: **Seeed-Studio PN532** (`PN532_SPI` + `PN532`)
2. Upload [`terminal/emv_nfc_reader/emv_nfc_reader.ino`](terminal/emv_nfc_reader/)
3. Monitor **115200** → `[hb] waiting card` → поднести карту

Важно: активация с **`inlist=true`** — без этого `inDataExchange` / PPSE падает (`exchange failed`).

<table>
<tr>
<td valign="top" width="40%">

## Железо
- Arduino Uno R3 (совместимый)
- PN532 в режиме **SPI** (SET0=L, SET1=H; на части плат шёлк SET перепутан)
- Serial **115200**

## Распиновка
| PN532 | Uno | Назначение |
|-------|-----|------------|
| VCC | 5V | питание |
| GND | GND | земля |
| SCK | D13 | SPI clock |
| M / MISO | D12 | SPI MISO |
| MO / MOSI | D11 | SPI MOSI |
| NSS / SS | D10 | chip select |

Рабочий стек: **SPI + Seeed + inlist**, не Adafruit I2C.

</td>
<td valign="top" width="60%">
<img src="docs/assets/hardware.png" alt="Arduino + PN532 + card" width="680" style="margin-top: 48px;" />
</td>
</tr>
</table>

## Уровни обработки платежа

| Уровень | Что обрабатывает | Протоколы / спецификации | Актуальность технологии |
|---------|------------------|--------------------------|-------------------------|
| **RF / EMV L1** | Питание карты полем, модуляция, антиколлизия, кадры | [ISO/IEC 14443-2/3](https://www.iso.org/standard/73597.html); [EMV Contactless L1](https://www.emvco.com/news-publications/what-are-emv-level-1-and-level-2-testing/) | **База 2020-х.** Весь tap-to-pay (карта/телефон) держится на 14443 + EMV L1; без замены в горизонте лет. |
| **Transport** | Надёжный обмен блоками с картой (ISO-DEP) | [ISO/IEC 14443-4](https://www.iso.org/standard/73599.html) | **Актуально.** ISO-DEP — стандартный транспорт NFC-платежей и многих eID; альтернатив в POS почти нет. |
| **APDU** | Команды/ответы приложения (CLA INS P1 P2, SW) | [ISO/IEC 7816-4](https://www.iso.org/standard/77180.html) | **Актуально.** Язык общения с чипом с 90-х; меняются команды приложений, модель APDU — нет. |
| **Entry Point** | PPSE, выбор AID, запуск kernel | [EMV Contactless Book B (Entry Point)](https://www.emvco.com/emv-technologies/contactless/) | **Актуально (contactless).** PPSE/`2PAY…` — норма для мультиприложенческих карт Visa/MC/MIR; на contact-only путь другой. |
| **EMV Kernel / L2** | GPO, AFL, READ RECORD, CVM, криптограмма | [EMV Contactless Books C (Kernels 1–8)](https://www.emvco.com/emv-technologies/contactless/) · [Chip At-a-Glance](https://www.emvco.com/wp-content/uploads/2022/09/EMV%C2%AE-Chip-At-A-Glance-EMVCo-eBook.pdf) | **Актуально + эволюция.** Ядра схем живут и обновляются; рядом растут wallet/token (device-side), но терминальный L2 никуда не делся. |
| **Host / авторизация** | Онлайн-запрос к эмитенту, клиринг | [ISO 8583](https://www.iso.org/standard/79451.html) (и схемы Visa/MC/Mir…) | **Живой legacy.** ISO 8583 всё ещё хребет эквайринга; новые контуры часто JSON/ISO 20022 *поверх* или рядом, но 8583 не «мертв». |

Этот PoC закрывает lab-путь **RF → APDU → PPSE/SELECT/GPO/READ RECORD**. Дальше по таблице — вне скоупа.

---

## Гид по сессии

Навигация по шагам → разворот: **зачем** → **что шлём** → **что ждём** → код.

| # | Шаг | Коротко |
|---|-----|---------|
| [1](#1-ожидание-карты) | Ожидание карты | RF поле включено, ждём ISO14443A |
| [2](#2-detect-uid) | Detect (UID) | Карта ответила, фиксируем UID |
| [3](#3-select-ppse) | SELECT PPSE | Каталог приложений `2PAY.SYS.DDF01` |
| [4](#4-извлечь-aid) | Извлечь AID | Берём первый тег `4F` |
| [5](#5-select-aid) | SELECT AID | Выбираем платёжное приложение |
| [6](#6-собрать-pdol) | Собрать PDOL | Lab-данные для GPO (или пусто) |
| [7](#7-gpo) | GPO | Получаем AIP + AFL |
| [8](#8-разобрать-afl) | Разобрать AFL | SFI и диапазоны записей |
| [9](#9-read-record) | READ RECORD | Читаем TLV-записи по AFL |
| [10](#10-pan) | PAN | Достаём `5A` или `57` |

```mermaid
sequenceDiagram
  participant Host as Host_Serial
  participant Uno as Arduino
  participant Nfc as PN532
  participant Card as EMV_Card

  Host->>Uno: открыть Serial-лог сессии
  Uno->>Nfc: включить RF и ждать карту
  Note over Uno,Nfc: 1 Ожидание карты

  Card-->>Nfc: ответ ISO14443A
  Nfc-->>Uno: UID карты
  Note over Uno,Card: 2 Detect UID

  Uno->>Nfc: запрос каталога приложений
  Nfc->>Card: SELECT PPSE 2PAY.SYS.DDF01
  Card-->>Nfc: FCI + AID 4F + SW 9000
  Nfc-->>Uno: ответ PPSE
  Note over Uno,Card: 3 SELECT PPSE

  Note over Uno: 4 Извлечь AID 4F

  Uno->>Nfc: выбрать платёжное приложение
  Nfc->>Card: SELECT AID
  Card-->>Nfc: FCI + PDOL 9F38 + SW 9000
  Nfc-->>Uno: ответ SELECT
  Note over Uno,Card: 5 SELECT AID

  Note over Uno: 6 Собрать PDOL lab data

  Uno->>Nfc: запросить опции обработки
  Nfc->>Card: GPO + PDOL data
  Card-->>Nfc: AIP 82 + AFL 94 + SW 9000
  Nfc-->>Uno: ответ GPO
  Note over Uno,Card: 7 GPO

  Note over Uno: 8 Разобрать AFL SFI/records

  loop 9 READ RECORD по AFL
    Uno->>Nfc: прочитать запись приложения
    Nfc->>Card: READ RECORD
    Card-->>Nfc: 70 + TLV + SW 9000
    Nfc-->>Uno: запись / TLV
  end

  Note over Uno: 10 PAN из 57 или 5A
  Uno-->>Host: вывести PAN / Track2 в лог
```

### 1. Ожидание карты

| | |
|---|---|
| **Зачем** | Включить RF-поле и крутить poll, пока карта не ответит. |
| **Что шлём** | `SAMConfig` + poll ISO14443A (через PN532). |
| **Что ждём** | В логе периодически: `[hb] waiting card`. |
| **Код** | [`emv_nfc_reader.ino` L47–L49](terminal/emv_nfc_reader/emv_nfc_reader.ino#L47-L49) |

### 2. Detect (UID)

| | |
|---|---|
| **Зачем** | Убедиться, что карта в поле, и стартовать EMV-сессию. |
| **Что шлём** | `readPassiveTargetID(..., inlist=true)` (ISO14443A). |
| **Что ждём** | UID → вызов `runCardSession`. |
| **Код** | [`emv_nfc_reader.ino` L59–L66](terminal/emv_nfc_reader/emv_nfc_reader.ino#L59-L66) |

### 3. SELECT PPSE

| | |
|---|---|
| **Зачем** | Спросить у карты каталог платёжных приложений (Entry Point). |
| **Что шлём** | SELECT файла `2PAY.SYS.DDF01`. |
| **Что ждём** | FCI с тегом **`4F`** (AID), SW `90 00`. |
| **Код** | [`emv_session.cpp` L182–L190](terminal/emv_nfc_reader/emv_session.cpp#L182-L190) |

**Разбор APDU**

```text
00 A4 04 00 0E 32 50 41 59 2E 53 59 53 2E 44 44 46 30 31 00
│  │  │  │  │  └──────────── data = "2PAY.SYS.DDF01" ────────────┘  │
│  │  │  │  └── Lc = 14 байт                                        Le
│  │  │  └── P2 = 00
│  │  └── P1 = 04  (select by name)
│  └── INS = A4  (SELECT)
└── CLA = 00
```

| Поле | Байты | Значение |
|------|-------|----------|
| <span style="background:#FFE082;padding:2px 6px;border-radius:4px">CLA</span> | `00` | ISO-команда |
| <span style="background:#FFAB91;padding:2px 6px;border-radius:4px">INS</span> | `A4` | SELECT |
| <span style="background:#80CBC4;padding:2px 6px;border-radius:4px">P1</span> | `04` | по имени |
| <span style="background:#81D4FA;padding:2px 6px;border-radius:4px">P2</span> | `00` | первый/only |
| <span style="background:#CE93D8;padding:2px 6px;border-radius:4px">Lc</span> | `0E` | длина data |
| <span style="background:#A5D6A7;padding:2px 6px;border-radius:4px">Data</span> | `32 50…30 31` | ASCII `2PAY.SYS.DDF01` |
| <span style="background:#B0BEC5;padding:2px 6px;border-radius:4px">Le</span> | `00` | «верни что есть» |

### 4. Извлечь AID

| | |
|---|---|
| **Зачем** | Узнать, какое приложение выбирать дальше. |
| **Что шлём** | Парсинг TLV ответа PPSE (`extractFirstAid`). |
| **Что ждём** | Первый **`4F`**, напр. MIR `A0 00 00 06 58 10 10`. |
| **Код** | [`emv_session.cpp` L11–L17](terminal/emv_nfc_reader/emv_session.cpp#L11-L17) |

### 5. SELECT AID

| | |
|---|---|
| **Зачем** | Выбрать конкретное платёжное приложение на карте. |
| **Что шлём** | `00 A4 04 00` + длина AID + AID + `00`. |
| **Что ждём** | FCI; часто тег **`9F38`** (PDOL). SW `90 00`. |
| **Код** | [`emv_session.cpp` L200–L221](terminal/emv_nfc_reader/emv_session.cpp#L200-L221) |

**Разбор APDU** (пример MIR AID)

```text
00 A4 04 00 07 A0 00 00 06 58 10 10 00
│  │  │  │  │  └──── AID (7 байт) ────┘  │
│  │  │  │  └── Lc                       Le
│  │  │  └── P2
│  │  └── P1 = 04
│  └── INS = A4
└── CLA = 00
```

### 6. Собрать PDOL

| | |
|---|---|
| **Зачем** | Подготовить terminal data object list, который карта просит перед GPO. |
| **Что шлём** | `buildPdolData`: RUB `06 43`, сумма `1.00`, тип терминала… Либо пустой `83 00`. |
| **Что ждём** | Буфер PDOL-data нужной длины (или 0). |
| **Код** | [`buildPdolData`](terminal/emv_nfc_reader/emv_session.cpp#L20-L50) · [пустой PDOL](terminal/emv_nfc_reader/emv_session.cpp#L89-L95) |

### 7. GPO

| | |
|---|---|
| **Зачем** | Узнать возможности приложения и **какие записи читать**. |
| **Что шлём** | Get Processing Options + PDOL-data. |
| **Что ждём** | **AIP** (`82`) и **AFL** (`94`). Без AFL дальше некуда. |
| **Код** | [`emv_session.cpp` L97–L114](terminal/emv_nfc_reader/emv_session.cpp#L97-L114) |

**Разбор APDU** (каркас)

```text
80 A8 00 00 Lc 83 <pdolLen> <pdolData…> 00
│  │  │  │     │  └─ DO с PDOL-данными ─┘  │
│  │  │  │     └── Lc = длина всего data   Le
│  │  │  └── P2
│  │  └── P1
│  └── INS = A8  (GPO)
└── CLA = 80  (proprietary / EMV)
```

### 8. Разобрать AFL

| | |
|---|---|
| **Зачем** | Понять, из каких SFI/записей тянуть данные приложения. |
| **Что шлём** | Парсинг тега `94`: каждые 4 байта = одна запись AFL. |
| **Что ждём** | `SFI | first | last | offlineAuthCount`. Для READ RECORD: `P2 = (SFI << 3) \| 0x04`. |
| **Код** | [`emv_session.cpp` L116–L149](terminal/emv_nfc_reader/emv_session.cpp#L116-L149) |

```text
AFL entry (4 байта):  [ SFI<<3 | … ]  [ first ]  [ last ]  [ oda count ]
                         └── SFI = byte0 >> 3
```

### 9. READ RECORD

| | |
|---|---|
| **Зачем** | Прочитать публичные записи приложения по AFL. |
| **Что шлём** | `00 B2 <record> <P2> 00` для каждой пары `(SFI, record)`. |
| **Что ждём** | TLV внутри шаблона **`70`**. Ищем **`5A`** / **`57`**. |
| **Код** | [`emv_session.cpp` L151–L165](terminal/emv_nfc_reader/emv_session.cpp#L151-L165) |

**Разбор APDU**

```text
00 B2 04 14 00
│  │  │  │  └── Le
│  │  │  └── P2 = 14  →  SFI = 0x14>>3 = 2, режим (SFI<<3)|04
│  │  └── P1 = 04     →  номер записи
│  └── INS = B2       →  READ RECORD
└── CLA = 00
```

| Поле | Байты | Значение |
|------|-------|----------|
| <span style="background:#FFE082;padding:2px 6px;border-radius:4px">CLA</span> | `00` | ISO |
| <span style="background:#FFAB91;padding:2px 6px;border-radius:4px">INS</span> | `B2` | READ RECORD |
| <span style="background:#80CBC4;padding:2px 6px;border-radius:4px">P1</span> | `04` | record 4 |
| <span style="background:#81D4FA;padding:2px 6px;border-radius:4px">P2</span> | `14` | SFI 2, read record |
| <span style="background:#B0BEC5;padding:2px 6px;border-radius:4px">Le</span> | `00` | |

### 10. PAN

| | |
|---|---|
| **Зачем** | Показать, что lab-путь дошёл до публичного идентификатора карты. |
| **Что шлём** | `logPanFromRecord`: ищем `5A` (PAN) или `57` (Track2). |
| **Что ждём** | Строка `PAN: …` и длина. SW шагов — `90 00`. |
| **Код** | [`emv_session.cpp` L56–L79](terminal/emv_nfc_reader/emv_session.cpp#L56-L79) |

**Разбор Track2** (`57`) — synthetic пример

```text
57 13  22 00 00 11 22 33 44 55  D  2 61 12  01 01 23 45 67 89 0F
│  │   └──────── PAN ────────┘  │  └ YYMM┘  └──── discretionary ────┘
│  └── LEN = 19 nibble-байтов   └── разделитель
└── TAG
```

| Часть | Значение | Смысл |
|-------|----------|-------|
| <span style="background:#A5D6A7;padding:2px 6px;border-radius:4px">PAN</span> | `2200001122334455` | synthetic BIN-стиль MIR |
| <span style="background:#FFAB91;padding:2px 6px;border-radius:4px">D</span> | `D` | разделитель Track2 |
| <span style="background:#81D4FA;padding:2px 6px;border-radius:4px">Expiry</span> | `2612` | YYMM |
| <span style="background:#CE93D8;padding:2px 6px;border-radius:4px">Service + rest</span> | `101…` | service code + discretionary |

---

**Теги-шпаргалка:** `4F` AID · `9F38` PDOL · `82` AIP · `94` AFL · `70` Record Template · `57` Track2 · `5A` PAN · `90 00` OK

---

## Synthetic логи (контекст MIR)

Данные **вымышленные**. Сценарий как у бесконтактной **МИР**: после PPSE/SELECT AID (`A000000658…`) читаем записи по AFL. Протокол — EMV Contactless + спецификация ядра МИР (НСПК).

**Ссылки (MIR / EMV):**
- [AID list — MIR `A000000658…`](https://emv.cool/2020/12/23/Complete-list-of-application-identifiers-AID/) (`A0000006581010` Credit, `A0000006582010` Debit)
- [EMV Contactless (Entry Point / Kernels)](https://www.emvco.com/emv-technologies/contactless/)
- [EMV flow: PDOL на MIR (SELECT → 9F38)](https://mstcompany.net/blog/acquiring-emv-transaction-flow-part-4-pdol-and-contactless-cards-characteristic-features-of-qvsdc-and-quics)
- [Эксплуатация ядра МИР / NSPK](http://xn--80akajcqkef3agbn1c1ehh.xn--p1ai/downld/bcam01/SocSys_MIR__exploitation.pdf)
- [ISO 7816-4 APDU](https://www.iso.org/standard/54550.html) · [ISO 14443](https://www.iso.org/standard/73596.html)

**Как читать лог:** `INS=B2` = READ RECORD; `P1` = номер записи; `P2=14` → SFI=2. Шаблон `70` — record template; `57` — Track2 (PAN до `D`).

```
---- CMD ----
NAME: READ RECORD
HEX : 00 B2 03 14 00
  CLA=00
  INS=B2 (READ RECORD)
  P1 =03          # record 3 в SFI=2 (из AFL после GPO)
  P2 =14          # (SFI<<3)|0x04
  Lc =0
---- RSP ----
HEX : 70 18 9F 32 03 01 00 01 92 0C A1 22 33 44 55 66 77 88 99 AA BB CC 9F 47 01 03 90 00
DATA LEN: 26
DATA TLV:
  TAG 70 LEN 24 VAL 9F 32 03 01 00 01 92 0C A1 22 33 44 55 66 77 88 99 AA BB CC 9F 47 01 03
    meaning: Record Template
    TAG 9F32 LEN 3 VAL 01 00 01   # Issuer Public Key Exponent (synthetic)
    TAG 92 LEN 12 VAL A1 22 33 44 55 66 77 88 99 AA BB CC  # Issuer PK Remainder (synthetic)
    TAG 9F47 LEN 1 VAL 03         # ICC Public Key Exponent (synthetic)
SW  : 90 00
  SW interpretation: OK
# Запись без PAN — крипто/ключевые теги. Offline-auth / ARQC в PoC не строим.

---- CMD ----
NAME: READ RECORD
HEX : 00 B2 04 14 00
  CLA=00
  INS=B2 (READ RECORD)
  P1 =04          # record 4 — часто лежит Track2/PAN
  P2 =14
---- RSP ----
HEX : 70 15 57 13 22 00 00 11 22 33 44 55 D2 61 12 01 01 23 45 67 89 0F 90 00
DATA LEN: 23
DATA TLV:
  TAG 70 LEN 21 VAL 57 13 22 00 00 11 22 33 44 55 D2 61 12 01 01 23 45 67 89 0F
    meaning: Record Template
    TAG 57 LEN 19 VAL 22 00 00 11 22 33 44 55 D2 61 12 01 01 23 45 67 89 0F
    meaning: Track2 Equivalent (tag 57)
    # 2200001122334455 — synthetic PAN (не реальная карта)
    # D = разделитель; далее YYMM + service code + discretionary
SW  : 90 00
  SW interpretation: OK
Track2 VAL: 22 00 00 11 22 33 44 55 D2 61 12 01 01 23 45 67 89 0F
PAN: 2200001122334455
PAN length: 16
AFL SFI=2 records 1-4
SESSION RESULT: debug + pan complete
# Итог lab: Entry Point → SELECT MIR AID → GPO/AFL → READ RECORD → tag 57.
# До host ISO 8583 / авторизации эмитента этот PoC не доходит.
```

