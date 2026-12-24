#pragma once

#include <Arduino.h>

// ============================================================
// DEFAULT WIFI & PORTAL CONFIGURATION
// Leave DEFAULT_WIFI_SSID empty to auto-start StockTFT_Setup QR Portal,
// or set your 2.4GHz Wi-Fi here (overridden by NVS once saved).
// ============================================================
#define DEFAULT_WIFI_SSID      ""
#define DEFAULT_WIFI_PASS      ""

#define AP_SETUP_SSID          "StockTFT_Setup"
#define AP_SETUP_PASS          "12345678"

// ============================================================
// MARKET DATA CONFIGURATION
// Yahoo Finance works out-of-the-box with NO API key needed
// (US stocks/ETFs, Thai .BK stocks, Gold GC=F, Crypto -USD, USDTHB=X).
// Optional: Finnhub API key (https://finnhub.io/) as backup.
// ============================================================
#define DEFAULT_FINNHUB_KEY    ""
#define DEFAULT_AI_ENDPOINT    "https://text.pollinations.ai/openai/v1/chat/completions"
#define DEFAULT_AI_MODEL       "openai-fast"
#define DEFAULT_AI_KEY         ""

// Default watchlist starts empty (user adds stocks via Search)
#define DEFAULT_WATCHLIST_CSV  ""

// Watchlist limits & refresh intervals
#define MAX_WATCHLIST_ITEMS    8
#define SPARKLINE_POINTS       16
#define DETAIL_CHART_POINTS    48
#define REFRESH_INTERVAL_MS    60000UL   // Refresh active view every 60s
#define DETAIL_LIVE_POLL_MS    3500UL    // Fast live quote poll while viewing Detail screen
#define DETAIL_CHART_SYNC_MS   30000UL   // Periodic 1D 48-pt chart resync while viewing Detail
#define FX_REFRESH_INTERVAL_MS 300000UL  // Refresh USD/THB every 5 min

// ============================================================
// ESP32-2432S028 (2.8" TFT) DISPLAY & TOUCH CALIBRATION
// Portrait 240x320:
//   0 = Portrait (USB port at bottom)
//   2 = Portrait 180 deg (USB port at top)
// ============================================================
#define SCREEN_WIDTH           240
#define SCREEN_HEIGHT          320
#define DEFAULT_ROTATION       0
#define CYD_BL_BRIGHTNESS      235       // 0..255 PWM backlight

// XPT2046 resistive touch calibration for ESP32-2432S028 2.8"
// Touch coordinates are printed to Serial (115200) on tap for easy tuning.
#define TOUCH_RAW_MIN_X        200
#define TOUCH_RAW_MAX_X        3800
#define TOUCH_RAW_MIN_Y        240
#define TOUCH_RAW_MAX_Y        3800
#define TOUCH_SWAP_XY          0
#define TOUCH_INVERT_X         0
#define TOUCH_INVERT_Y         0
#define TOUCH_PRESSURE_MIN     250

// ============================================================
// ESP32-2432S028R HARDWARE PINOUT (2.8" CYD)
//   TFT Display (HSPI): MISO=12, MOSI=13, SCLK=14, CS=15, DC=2, RST=-1, BL=21
//   Touch XPT2046 (VSPI): CLK=25, MISO=39, MOSI=32, CS=33, IRQ=36
//   RGB LED (Active LOW): R=4, G=16, B=17
//   LDR Light Sensor: GPIO 34
// ============================================================
#define CYD_TFT_BL             21
#define CYD_RGB_RED            4
#define CYD_RGB_GREEN          16
#define CYD_RGB_BLUE           17
#define CYD_LDR_PIN            34

#define XPT2046_IRQ            36
#define XPT2046_MOSI           32
#define XPT2046_MISO           39
#define XPT2046_CLK            25
#define XPT2046_CS             33

// ============================================================
// DIME! DARK THEME COLOR PALETTE (from Stitch Design System)
// ============================================================
#define DIME_BG                0x131316
#define DIME_SURFACE_LOW       0x1B1B1E
#define DIME_SURFACE           0x1F1F22
#define DIME_SURFACE_HIGH      0x2A2A2D
#define DIME_SURFACE_HIGHEST   0x353438
#define DIME_OUTLINE           0x8A8A93
#define DIME_OUTLINE_VARIANT   0x2E2E34
#define DIME_TEXT              0xF3F0F4
#define DIME_TEXT_MUTED        0x9E9EA7
#define DIME_PRIMARY           0x6833EA
#define DIME_PRIMARY_SOFT      0xB39CFF
#define DIME_PRIMARY_CONTAINER 0x4F00D0
#define DIME_GAIN              0x3AE36A
#define DIME_GAIN_BG           0x00531E
#define DIME_LOSS              0xF25C6E
#define DIME_LOSS_BG           0x410002
