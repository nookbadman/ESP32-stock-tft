<p align="center">
  <img src="docs/images/banner.jpg" alt="stock! tft Banner" width="100%">
</p>

# stock! tft — ESP32-2432S028 (2.8" CYD + LVGL + Mobile Web App)

แอปติดตามราคา **หุ้นสหรัฐ / ETF**, **หุ้นไทย (`.BK`)**, **ทองคำไทย 96.5% แม่ทองสุก (`MTS-GOLD`)**, และ **คริปโต** แบบโหมดมืดภาษาไทยเต็มรูปแบบ สำหรับบอร์ด **ESP32-2432S028R ("Cheap Yellow Display" / CYD) ขนาด 2.8 นิ้ว (`240×320` TFT + XPT2046 Touch)** พัฒนาด้วย **LVGL 8.4** พร้อม **Mobile Web App** ฝังตัวอยู่ในบอร์ดและฟีเจอร์ค้นหาหุ้นด้วย AI

---

## ตัวอย่างการใช้งานจริง (Screenshots)

<table>
  <tr>
    <td align="center" width="25%"><img src="docs/images/logo.jpg" alt="stock! tft Logo" width="220"><br><sub><b>โลโก้ stock! tft</b></sub></td>
    <td align="center" width="25%"><img src="docs/images/screen-home.jpg" alt="หน้าหลัก" width="220"><br><sub><b>หน้าหลัก (Home)</b></sub></td>
    <td align="center" width="25%"><img src="docs/images/screen-watchlist.jpg" alt="รายการโปรด" width="220"><br><sub><b>รายการโปรด + ปัดซ้ายลบ</b></sub></td>
    <td align="center" width="25%"><img src="docs/images/screen-detail.jpg" alt="รายละเอียด MTS-GOLD" width="220"><br><sub><b>รายละเอียดหุ้น / ทองคำ</b></sub></td>
  </tr>
  <tr>
    <td align="center"><img src="docs/images/screen-chart-scrub.jpg" alt="แตะลากดูราคากราฟ" width="220"><br><sub><b>แตะลากดูราคาบนกราฟ (Scrub)</b></sub></td>
    <td align="center"><img src="docs/images/screen-search.jpg" alt="ค้นหาหุ้น" width="220"><br><sub><b>ค้นหาหุ้น + ตัวกรองหมวดหมู่</b></sub></td>
    <td align="center"><img src="docs/images/screen-keyboard.jpg" alt="คีย์บอร์ดสัมผัส" width="220"><br><sub><b>คีย์บอร์ดค้นหาบนหน้าจอ</b></sub></td>
    <td align="center"><img src="docs/images/screen-qr-setup.jpg" alt="QR Setup" width="220"><br><sub><b>QR Setup &amp; Wi-Fi AP</b></sub></td>
  </tr>
</table>

---

## 1. หลักการทำงานและสถาปัตยกรรม (How It Works)

### Dual-Core FreeRTOS Architecture
โปรเจกต์แยกงานระหว่าง 2 Core ของ ESP32 เพื่อไม่ให้การเชื่อมต่อเน็ตหรือ TLS ทำให้หน้าจอค้างหรือกระตุก:
- **Core 1 (UI & Display Loop):** รัน `lv_timer_handler()` อ่านค่าทัชสกรีน `XPT2046`, อัปเดตวิดเจ็ต LVGL, และส่งเฟรมภาพแบบไม่บล็อก CPU ด้วย DMA ไปยังจอ TFT
- **Core 0 (Network & Web Portal Task):** จัดการ Wi-Fi, WebServer / Captive Portal / DNSServer, และยิง HTTPS API (Yahoo Finance, MTS Gold, Finnhub, Pollinations AI)
- **การสื่อสารข้าม Core:** ใช้ `gState` (`AppState`) กลางที่มี **FreeRTOS Mutex** พร้อม request flags (Core 1 → Core 0) และ UI dirty flags (Core 0 → Core 1) เพื่ออัปเดตหน้าจอเฉพาะเมื่อข้อมูลเปลี่ยน

### แหล่งข้อมูล (Data Sources)
| ข้อมูล | แหล่งหลัก | แหล่งสำรอง / หมายเหตุ |
|---|---|---|
| หุ้นสหรัฐ / ETF / หุ้นไทย / คริปโต | **Yahoo Finance v8** (`/v8/finance/chart`) | ไม่ต้องใช้ API Key รองรับ Finnhub fallback (ตัวเลือกเสริม) |
| ทองคำไทย 96.5% (`MTS-GOLD`) | **MTS Gold API** (`mtsgold.co.th/api/gold-price`, `mts965`) | สำรอง `gta965` และ `api.chnwt.dev/thai-gold-api/latest` + คาลิเบรตกราฟ `GC=F` ให้ตรงราคาขายออกจริง พร้อม **Median Outlier Filter** ตัดจุดราคาเพี้ยน |
| อัตราแลกเปลี่ยน USD/THB | Yahoo Finance (`USDTHB=X`) | รีเฟรชทุก 5 นาที เพื่อแสดงราคาแปลงเป็นเงินบาท |
| ค้นหาหุ้นด้วย AI (`/ai`) | **Pollinations OpenAI-compatible** (`text.pollinations.ai`) | ฟรีไม่ต้องใส่ API Key และรองรับการตั้งค่า endpoint/model/key เอง |

### การจัดเก็บข้อมูล (NVS Storage)
ใช้ `Preferences` ใน namespace `"dime_tft"` เพื่อเก็บค่าถาวรข้ามการรีสตาร์ท ได้แก่:
- ชื่อและรหัสผ่าน Wi-Fi
- รายการโปรด (Watchlist CSV สูงสุด `8` ตัว)
- การหมุนหน้าจอ (`ROT 0` / `ROT 2`)
- ค่า API สำหรับ Finnhub และ AI Inference

### การปรับแต่งประสิทธิภาพหน้าจอ (Performance Pipeline)
- **แยกบัส SPI:** จอ TFT ใช้ **HSPI (40 MHz + DMA)** ส่วนทัชสกรีน `XPT2046` ใช้ **VSPI (2.5 MHz)** เพื่อไม่ให้สัญญาณชนกัน
- **Zero-Copy Byte Swap:** ตั้ง `LV_COLOR_16_SWAP = 1` ร่วมกับรูปพื้นหลัง/โลโก้ที่สลับไบต์ไว้ล่วงหน้าใน `dime_assets.c` และปิด `swapBytes` ฝั่ง `TFT_eSPI`
- **Double Buffer SRAM:** ใช้บัฟเฟอร์วาด `240×16` × 2 ชุด เพื่อรักษาสมดุลระหว่างความลื่นและ `Free Heap` สำหรับงาน TLS
- **Compiler & Flash Tuning:** รัน `240 MHz` + Flash `QIO 80 MHz` และใช้สคริปต์ `optimize_gfx.py` เปิด `-O3` เฉพาะโค้ดกราฟิก (`lvgl`, `tft_espi`, `dime_ui.cpp`, `main.cpp`) โดยคง `-Os` ให้ส่วน Wi-Fi/TLS เพื่อความเสถียร
- **Clip-Area Culling:** วาดเส้นกราฟและแท่ง Volume เฉพาะส่วนที่ตัดกับพื้นที่รีเฟรช (`clip_area`)

---

## 2. ฟีเจอร์หลัก

### หน้าจอบนบอร์ด ESP32 TFT (7 หน้าจอ)
1. **หน้าหลัก (`SCREEN_HOME`)** — โลโก้ `stock! tft`, สถานะ Wi-Fi, ปุ่มเข้าหน้ารายการโปรด, ค้นหา, QR Setup และตั้งค่า Wi-Fi
2. **รายการโปรด (`SCREEN_WATCHLIST`)** — แสดงราคาสด, `%` เปลี่ยนแปลง, กราฟ **Sparkline**, เรต `USD/THB`, เรียงลำดับ (`↑/↓`), ปัดซ้ายเพื่อลบ, และกดค้างเพื่อสลับลำดับ (บันทึกลง NVS อัตโนมัติ)
3. **รายละเอียดหุ้น (`SCREEN_DETAIL`)** — ราคาสด (โพลทุก `3.5s` เฉพาะตัวที่เปิดดู), แปลงเป็นเงินบาท (หรือแสดง `รับซื้อ` สำหรับ `MTS-GOLD`), กราฟพื้นที่ 48 จุด + แท่ง Volume, แตะลากบนกราฟเพื่อดูราคา/เวลาแต่ละจุด (`scrub`), และสลับช่วงเวลา 6 ระดับ (`1D`, `1M`, `6M`, `YTD`, `1Y`, `5Y`)
4. **ค้นหาหุ้น (`SCREEN_SEARCH_LIST`)** — ค้นหาพร้อมตัวกรองหมวดหมู่ (`ทั้งหมด`, `สหรัฐ`, `ไทย`, `กองทุน`, `ทองคำ`), แสดงผลใกล้เคียงทันที (Fuzzy match), ค้นหาสดจาก Yahoo Finance (Debounce `650ms`), และปุ่ม `+` เพิ่มเข้ารายการโปรด
5. **คีย์บอร์ดค้นหา (`SCREEN_SEARCH_KB`)** — คีย์บอร์ดสัมผัสสำหรับพิมพ์ชื่อย่อหุ้นบนหน้าจอ
6. **QR Setup (`SCREEN_QR_SETUP`)** — แสดง `lv_qrcode` สำหรับเข้าหน้า `http://192.168.4.1` และข้อมูล SoftAP **`StockTFT_Setup`** (รหัส `12345678`)
7. **ตั้งค่า Wi-Fi (`SCREEN_WIFI`)** — สแกนเครือข่าย 2.4 GHz สดและกดกรอกรหัสผ่านผ่านคีย์บอร์ดบนหน้าจอได้เลย

### เว็บแอปมือถือในตัว (Embedded Web App)
เข้าได้ผ่าน `http://<ESP32-IP>`, `http://stocktft.local` (เมื่อต่อ Wi-Fi บ้านแล้ว) หรือ `http://192.168.4.1` (โหมด AP `StockTFT_Setup`) — **ไม่พึ่ง CDN ภายนอก**:
- **`/`** — จัดการรายการโปรดและบันทึกลำดับ
- **`/add`** — ค้นหาหุ้นและกดปุ่ม `+` เพิ่มเข้ารายการโปรด
- **`/ai`** — พิมพ์ข้อความภาษาไทย/อังกฤษให้ AI แนะนำหุ้นและกดเพิ่มเข้าจอ ESP32
- **`/wifi`** — สแกนและบันทึกการเชื่อมต่อ Wi-Fi

---

## 3. โครงสร้างโปรเจกต์และหน้าที่ของแต่ละไฟล์

```text
esp32-stock-tft/
├── .gitignore
├── README.md
├── platformio.ini
├── optimize_gfx.py
├── docs/
│   └── images/
│       ├── banner.jpg
│       ├── logo.jpg
│       ├── screen-home.jpg
│       ├── screen-watchlist.jpg
│       ├── screen-detail.jpg
│       ├── screen-chart-scrub.jpg
│       ├── screen-search.jpg
│       ├── screen-keyboard.jpg
│       └── screen-qr-setup.jpg
├── include/
│   ├── app_state.h
│   ├── config.h
│   ├── dime_assets.h
│   ├── dime_fonts.h
│   ├── dime_ui.h
│   ├── lv_conf.h
│   ├── market_service.h
│   ├── web_app_html.h
│   └── wifi_portal.h
└── src/
    ├── app_state.cpp
    ├── dime_assets.c
    ├── dime_ui.cpp
    ├── font_thai_11.c
    ├── font_thai_13.c
    ├── font_thai_16.c
    ├── main.cpp
    ├── market_service.cpp
    └── wifi_portal.cpp
```

### ไฟล์ระดับบน (Root) & รูปภาพ (`docs/images/`)
| ไฟล์ | หน้าที่ |
|---|---|
| `platformio.ini` | ตั้งค่าการคอมไพล์ PlatformIO, partitions (`huge_app.csv`), `f_cpu=240MHz`, `qio 80MHz`, ไลบรารี (`TFT_eSPI`, `ArduinoJson`, `XPT2046_Touchscreen`, `lvgl`), ขาจอ HSPI และ 2 environment (`esp32-2432s028r` / `esp32-2432s028r-st7789`) |
| `optimize_gfx.py` | สคริปต์ pre-build สำหรับ PlatformIO ที่บังคับ `-O3` เฉพาะส่วนกราฟิก/UI (`lvgl`, `tft_espi`, `dime_ui.cpp`, `main.cpp`) เพื่อเร่ง FPS โดยไม่กระทบความเสถียรของ Wi-Fi/TLS |
| `.gitignore` | ยกเว้นไฟล์ build/editor (`.pio/`, `.vscode/`, `compile_commands.json`, `*.pyc`, ฯลฯ) ไม่ให้ถูก commit |
| `README.md` | เอกสารอธิบายสถาปัตยกรรม วิธีใช้งาน ขาเชื่อมต่อ และหน้าที่ของแต่ละไฟล์ในโปรเจกต์ |
| `docs/images/` | เก็บไฟล์ภาพ banner (`banner.jpg`), โลโก้ (`logo.jpg`) และภาพตัวอย่างหน้าจอการใช้งานจริงบนฮาร์ดแวร์ทั้ง 7 หน้า (`screen-*.jpg`) |

### โฟลเดอร์ `include/` (Header & Configuration)
| ไฟล์ | หน้าที่ |
|---|---|
| `config.h` | ค่าคงที่หลักทั้งหมด: ขาฮาร์ดแวร์ TFT/Touch/RGB/LDR, ค่าปรับเทียบทัช `XPT2046`, รอบเวลาอัปเดตราคา (`REFRESH_INTERVAL_MS`, `DETAIL_LIVE_POLL_MS`), ชื่อ SoftAP, ค่าเริ่มต้น AI และโทนสี Dark Theme |
| `app_state.h` | นิยาม struct ข้อมูล (`StockItem`, `DetailChartData`, `WifiScanItem`, `CatalogAsset`, `LiveSearchItem`, `AppConfig`) และคลาส `AppState` (`gState`) ที่ใช้แชร์ข้อมูลข้าม Core 0 และ Core 1 |
| `dime_ui.h` | enum รายชื่อทั้ง 7 หน้าจอ (`DimeScreenId`) และประกาศฟังก์ชัน API ของโมดูล UI (`DimeUI`) |
| `market_service.h` | นิยาม `AiSearchResult` และประกาศฟังก์ชันดึงราคาหุ้น กราฟย้อนหลัง เรต `USD/THB` ค้นหา Yahoo และเรียก AI Inference |
| `wifi_portal.h` | ประกาศฟังก์ชันจัดการ Wi-Fi, SoftAP/Captive Portal, สแกนเครือข่าย และ loop ของ WebServer |
| `web_app_html.h` | โค้ด HTML/CSS/JS ของเว็บแอปมือถือทั้งหมด (โหมดมืด ไม่มี CDN ภายนอก) สำหรับหน้า `/`, `/add`, `/ai` เก็บใน `PROGMEM` |
| `lv_conf.h` | ไฟล์ตั้งค่า **LVGL 8.4** (`LV_COLOR_16_SWAP 1`, `LV_DISP_DEF_REFR_PERIOD 5`, `LV_INDEV_DEF_READ_PERIOD 10`, ขนาด memory pool และเปิด/ปิด widget ที่ใช้งาน) |
| `dime_assets.h` | ประกาศ `extern` สำหรับรูปภาพ `img_dime_bg` และ `img_dime_logo` ที่แปลงเป็น array ภาษา C |
| `dime_fonts.h` | ประกาศฟอนต์ภาษาไทย 3 ขนาด (`font_thai_11`, `font_thai_13`, `font_thai_16`) |

### โฟลเดอร์ `src/` (Implementation & Embedded Assets)
| ไฟล์ | หน้าที่ |
|---|---|
| `main.cpp` | จุดเริ่มต้นโปรแกรม (`setup()` / `loop()`), ตั้งค่าจอ TFT (HSPI + DMA + Gamma fix), ทัชสกรีน `XPT2046` (VSPI), LVGL Double Buffer, สร้าง `networkTask` บน Core 0, และรับคำสั่งผ่าน Serial Monitor (`115200` baud) |
| `app_state.cpp` | รายการหุ้นแนะนำตั้งต้น (`SEARCH_CATALOG`), ฟังก์ชันจัดการ `Preferences` (NVS namespace `"dime_tft"`), จัดการรายการโปรด (เพิ่ม/ลบ/สลับลำดับ/จัดเรียง/สร้าง CSV) และ FreeRTOS mutex lock/unlock |
| `dime_ui.cpp` | โค้ด UI ทั้ง 7 หน้าด้วย LVGL: การสร้างหน้าจอ, วาด Sparkline/Area Chart/Volume พร้อม Clip-Area Culling, แตะลากดูราคา (`scrub`), fuzzy search, swipe-to-delete, กดค้างสลับลำดับ, toast notification, และโมดัลกรอกรหัส Wi-Fi |
| `market_service.cpp` | ตรรกะยิง HTTPS API ด้วย `WiFiClientSecure` (`setHandshakeTimeout(10)` + HTTP/1.0 streaming filter): ดึง Yahoo Finance v8, **MTS Gold API** (`mts965`/`gta965`) + fallback `api.chnwt.dev`, Median Outlier Filter, Finnhub fallback, ค้นหา symbol จาก Yahoo, และ AI Inference |
| `wifi_portal.cpp` | ระบบเชื่อมต่อ Wi-Fi, SoftAP **`StockTFT_Setup`** + DNS Captive Portal (`192.168.4.1`), mDNS (`stocktft.local`), หน้า `/wifi` และ REST API ทั้งหมด (`/api/scan`, `/api/status`, `/api/watchlist`, `/api/catalog`, `/api/search-live`, `/api/ai-config`, `/api/ai-search`, `/save`) |
| `dime_assets.c` | ข้อมูลพิกเซล RGB565 (pre-byte-swapped) ของพื้นหลัง (`img_dime_bg`) และโลโก้ **`stock! tft`** (`img_dime_logo`) |
| `font_thai_11.c` | ฟอนต์ภาษาไทยขนาด 11px (แปลงสำหรับ LVGL) |
| `font_thai_13.c` | ฟอนต์ภาษาไทยขนาด 13px (แปลงสำหรับ LVGL) |
| `font_thai_16.c` | ฟอนต์ภาษาไทยขนาด 16px (แปลงสำหรับ LVGL) |

---

## 4. ขาเชื่อมต่อฮาร์ดแวร์และรุ่นบอร์ดที่รองรับ

| อุปกรณ์ | บัส / หมายเหตุ | ขา GPIO |
|---|---|---|
| **2.8" TFT Display (240×320)** | **HSPI** (`USE_HSPI_PORT=1`) | `MISO=12`, `MOSI=13`, `SCLK=14`, `CS=15`, `DC=2`, `RST=-1`, `BL=21` |
| **XPT2046 Resistive Touch** | **VSPI** (แยกบัส ไม่ชนกับจอ) | `CLK=25`, `MISO=39`, `MOSI=32`, `CS=33`, `IRQ=36` |
| **Onboard RGB LED** | Active LOW | `R=4`, `G=16`, `B=17` |
| **LDR Light Sensor** | Analog input | `GPIO 34` |

| รุ่นบอร์ด | ชิปจอ | PlatformIO Environment |
|---|---|---|
| **1-USB (Micro-USB อย่างเดียว)** *(ค่าเริ่มต้น)* | `ILI9341` + Gamma Fix + `40 MHz` | `esp32-2432s028r` |
| **2-USB (Micro-USB + Type-C)** | `ST7789` + Inversion ON + `27 MHz` | `esp32-2432s028r-st7789` |

---

## 5. วิธีคอมไพล์และอัปโหลด (PlatformIO)

**บอร์ด 1-USB (ILI9341 — ค่าเริ่มต้น):**
```powershell
pio run -e esp32-2432s028r -t upload
```

**บอร์ด 2-USB (ST7789):**
```powershell
pio run -e esp32-2432s028r-st7789 -t upload
```

**เปิด Serial Monitor (`115200` baud):**
```powershell
pio device monitor -b 115200
```

### คำสั่ง Serial Monitor ที่รองรับ
| คำสั่ง | หน้าที่ |
|---|---|
| `HELP` | แสดงรายการคำสั่งทั้งหมด |
| `STATUS` | ดูสถานะ Wi-Fi, IP, Free Heap, Max Alloc และรายการโปรด |
| `BENCH` | วัดความเร็วเรนเดอร์ 10 เฟรม (ms/frame และ FPS) ของหน้าปัจจุบัน |
| `SCAN` / `REFRESH` / `AP` | สแกน Wi-Fi / รีเฟรชราคาทั้งหมด / เปิดโหมด AP `StockTFT_Setup` |
| `SCR <0-6>` | สลับหน้าจอ TFT (`0=Home` .. `6=Wi-Fi`) |
| `OPEN <idx>` / `PREVIEW <SYM>` | เปิดหน้ารายละเอียดหุ้นตามลำดับหรือชื่อย่อ |
| `TF <0-5>` / `SCRUB <idx\|-1>` | เปลี่ยนช่วงเวลากราฟ / จำลองการแตะดูจุดราคาบนกราฟ |
| `SEARCH <query>` | จำลองการค้นหาหุ้น (เติม `~` นำหน้าเพื่อจำลองระหว่างกำลังพิมพ์) |
| `ADD <SYM>` | เพิ่มหุ้นเข้ารายการโปรด |
| `ROT 0` / `ROT 2` / `INV 0` / `INV 1` | หมุนหน้าจอ / สลับการกลับสีจอ |
| `WIFI <SSID> <PASS>` | ตั้งค่าและเชื่อม Wi-Fi พร้อมบันทึกลง NVS |
| `AIURL <url>` / `AIMODEL <model>` / `AIKEY <key>` | ตั้งค่า endpoint, model และ API key ของ AI Inference |
