#include <Arduino.h>
#include <SPI.h>
#include <TFT_eSPI.h>
#include <XPT2046_Touchscreen.h>
#include <lvgl.h>
#include <esp_heap_caps.h>

#include "config.h"
#include "app_state.h"
#include "market_service.h"
#include "wifi_portal.h"
#include "dime_ui.h"

// Hardware instances (TFT on HSPI via USE_HSPI_PORT=1; Touch on VSPI)
static TFT_eSPI tft = TFT_eSPI();
static SPIClass touchSpi(VSPI);
static XPT2046_Touchscreen touch(XPT2046_CS, XPT2046_IRQ);

// LVGL Display Double Buffers (240 * 16 pixels * 2 = 15 KB DMA DRAM; frees 8 KB for AP+TLS)
static constexpr uint16_t LVGL_BUF_LINES = 16;
static lv_disp_draw_buf_t drawBuf;
static lv_color_t* sDrawBuf1 = nullptr;
static lv_color_t* sDrawBuf2 = nullptr;
static bool gDmaEnabled = false;
static bool gDmaInFlight = false;

// Boot auto-navigation state
static volatile bool gBootNavPending = false;
static volatile DimeScreenId gBootNavTarget = SCREEN_WATCHLIST;

// Touch debug throttle
static bool gWasTouched = false;
static String gSerialBuf;

// ============================================================
// ESP32-2432S028 ILI9341 GAMMA FIX (deep blacks on dark UI!)
// ============================================================
#ifdef CYD_ILI9341_GAMMA_FIX
static void applyCydIli9341GammaFix() {
    tft.writecommand(ILI9341_GAMMASET);
    tft.writedata(2);
    delay(120);
    tft.writecommand(ILI9341_GAMMASET);
    tft.writedata(1);
}
#endif

// ============================================================
// CYD ONBOARD RGB LED (Active LOW)
// ============================================================
static void setRgbLed(bool r, bool g, bool b) {
    digitalWrite(CYD_RGB_RED,   r ? LOW : HIGH);
    digitalWrite(CYD_RGB_GREEN, g ? LOW : HIGH);
    digitalWrite(CYD_RGB_BLUE,  b ? LOW : HIGH);
}

static void updateLedFromMarket() {
    if (!gState.wifiConnected) {
        setRgbLed(false, false, true); // Blue = offline / setup
        return;
    }
    bool valid = false;
    float pct = 0.0f;
    if (gState.lock(5)) {
        if (gState.viewingPreview && gState.previewStock.valid) {
            valid = true;
            pct = gState.previewStock.changePct;
        } else if (gState.stockCount > 0) {
            int idx = (gState.selectedIndex >= 0 && gState.selectedIndex < gState.stockCount) ? gState.selectedIndex : 0;
            if (gState.stocks[idx].valid) {
                valid = true;
                pct = gState.stocks[idx].changePct;
            }
        }
        gState.unlock();
    }
    if (!valid) {
        setRgbLed(false, false, true);
    } else if (pct >= 0.0f) {
        setRgbLed(false, true, false); // Green = gain
    } else {
        setRgbLed(true, false, false); // Red = loss
    }
}

// ============================================================
// LVGL DISPLAY FLUSH CALLBACK
// ============================================================
static inline void waitTftDmaDone() {
    if (gDmaInFlight) {
        tft.dmaWait();
        tft.endWrite();
        gDmaInFlight = false;
    }
}

static void lvglDispFlush(lv_disp_drv_t* disp, const lv_area_t* area, lv_color_t* color_p) {
    uint32_t w = (area->x2 - area->x1 + 1);
    uint32_t h = (area->y2 - area->y1 + 1);
    uint32_t len = w * h;

    if (gDmaEnabled) {
        waitTftDmaDone();
        tft.startWrite();
        tft.setAddrWindow(area->x1, area->y1, w, h);
        tft.pushPixelsDMA((uint16_t*)&color_p->full, len);
        gDmaInFlight = true;
    } else {
        tft.startWrite();
        tft.setAddrWindow(area->x1, area->y1, w, h);
        tft.pushColors((uint16_t*)&color_p->full, len, false);
        tft.endWrite();
    }

    lv_disp_flush_ready(disp);
}

// ============================================================
// LVGL TOUCHSCREEN READ CALLBACK (ESP32-2432S028 XPT2046)
// Polls touch.touched() directly for reliability across all CYD revisions.
// ============================================================
static void lvglTouchRead(lv_indev_drv_t*, lv_indev_data_t* data) {
    if (!touch.touched()) {
        data->state = LV_INDEV_STATE_REL;
        gWasTouched = false;
        return;
    }

    TS_Point p = touch.getPoint();
    if (p.z < TOUCH_PRESSURE_MIN) {
        data->state = LV_INDEV_STATE_REL;
        gWasTouched = false;
        return;
    }

    int rawX = TOUCH_SWAP_XY ? p.y : p.x;
    int rawY = TOUCH_SWAP_XY ? p.x : p.y;

    int x = map(rawX, TOUCH_RAW_MIN_X, TOUCH_RAW_MAX_X, 0, SCREEN_WIDTH - 1);
    int y = map(rawY, TOUCH_RAW_MIN_Y, TOUCH_RAW_MAX_Y, 0, SCREEN_HEIGHT - 1);

    if (TOUCH_INVERT_X) x = (SCREEN_WIDTH - 1) - x;
    if (TOUCH_INVERT_Y) y = (SCREEN_HEIGHT - 1) - y;

    x = constrain(x, 0, SCREEN_WIDTH - 1);
    y = constrain(y, 0, SCREEN_HEIGHT - 1);

    if (!gWasTouched) {
        gWasTouched = true;
        Serial.printf("[TOUCH] raw=(%d,%d,z=%d) -> screen=(%d,%d)\n", p.x, p.y, p.z, x, y);
    }

    data->state = LV_INDEV_STATE_PR;
    data->point.x = (lv_coord_t)x;
    data->point.y = (lv_coord_t)y;
}

// ============================================================
// USB SERIAL COMMANDS (115200 baud)
// ============================================================
static void handleSerialCommands() {
    while (Serial.available()) {
        char c = (char)Serial.read();
        if (c == '\r' || c == '\n') {
            gSerialBuf.trim();
            if (gSerialBuf.length() == 0) continue;

            if (gSerialBuf.equalsIgnoreCase("HELP")) {
                Serial.println("Commands: STATUS | BENCH | SCAN | REFRESH | AP | SCR <0-6> | OPEN <idx> | TF <0-5> | SCRUB <idx|-1> | ROT 0 | ROT 2 | INV 0 | INV 1 | ADD <SYM> | WIFI <SSID> <PASS>");
            } else if (gSerialBuf.equalsIgnoreCase("SCAN")) {
                if (gState.lock()) {
                    gState.reqWifiScan = true;
                    gState.wifiScanning = true;
                    gState.uiDirtyWifi = true;
                    gState.unlock();
                }
                Serial.println("[WiFi] Scan requested");
            } else if (gSerialBuf.equalsIgnoreCase("BENCH")) {
                lv_obj_t* act = lv_scr_act();
                if (act) {
                    const int frames = 10;
                    uint32_t t0 = micros();
                    for (int i = 0; i < frames; i++) {
                        lv_obj_invalidate(act);
                        lv_refr_now(nullptr);
                    }
                    waitTftDmaDone();
                    uint32_t dt = micros() - t0;
                    float msPerFrame = (dt / 1000.0f) / frames;
                    float fps = (dt > 0) ? (frames * 1000000.0f) / dt : 0.0f;
                    Serial.printf("[BENCH] LVGL full 240x320: %.1f ms/frame (%.1f FPS) DMA=%s dbl=%d heap=%lu\n",
                                  msPerFrame, fps, gDmaEnabled ? "ON" : "OFF", sDrawBuf2 ? 1 : 0,
                                  (unsigned long)ESP.getFreeHeap());
                }
            } else if (gSerialBuf.startsWith("SCR ") || gSerialBuf.startsWith("scr ")) {
                int id = gSerialBuf.substring(4).toInt();
                if (id >= 0 && id <= 6) {
                    DimeUI::showScreen((DimeScreenId)id);
                }
            } else if (gSerialBuf.startsWith("OPEN ") || gSerialBuf.startsWith("open ")) {
                int idx = gSerialBuf.substring(5).toInt();
                DimeUI::openDetailForIndex(idx);
            } else if (gSerialBuf.startsWith("TF ") || gSerialBuf.startsWith("tf ")) {
                int tf = gSerialBuf.substring(3).toInt();
                DimeUI::setDetailTimeframe(tf);
            } else if (gSerialBuf.startsWith("SCRUB ") || gSerialBuf.startsWith("scrub ")) {
                int pt = gSerialBuf.substring(6).toInt();
                DimeUI::debugScrubChart(pt);
            } else if (gSerialBuf.startsWith("INV ") || gSerialBuf.startsWith("inv ")) {
                bool inv = (gSerialBuf.substring(4).toInt() != 0);
                waitTftDmaDone();
                tft.invertDisplay(inv);
                lv_obj_invalidate(lv_scr_act());
                Serial.printf("[INV] Display inversion set to %d\n", inv ? 1 : 0);
            } else if (gSerialBuf.equalsIgnoreCase("STATUS")) {
                Serial.printf("WiFi=%s IP=%s Heap=%lu Max=%lu Watchlist=%s\n",
                    gState.wifiConnected ? "OK" : "OFF", gState.currentIp,
                    (unsigned long)ESP.getFreeHeap(), (unsigned long)ESP.getMaxAllocHeap(),
                    gState.buildWatchlistCsv().c_str());
            } else if (gSerialBuf.equalsIgnoreCase("REFRESH")) {
                gState.reqRefreshAll = true;
            } else if (gSerialBuf.equalsIgnoreCase("AP")) {
                DimeUI::showScreen(SCREEN_QR_SETUP);
            } else if (gSerialBuf.startsWith("ROT ") || gSerialBuf.startsWith("rot ")) {
                int r = gSerialBuf.substring(4).toInt();
                if (r == 0 || r == 2) {
                    if (gState.lock()) { gState.cfg.rotation = (uint8_t)r; gState.saveConfig(); gState.unlock(); }
                    waitTftDmaDone();
                    tft.setRotation(r);
                    touch.setRotation(r);
                    lv_obj_invalidate(lv_scr_act());
                    Serial.printf("[ROT] Rotation set to %d\n", r);
                }
            } else if (gSerialBuf.startsWith("PREVIEW ") || gSerialBuf.startsWith("preview ")) {
                String sym = gSerialBuf.substring(8);
                sym.trim();
                sym.toUpperCase();
                if (sym.length() > 0) {
                    DimeUI::openDetailForSymbol(sym.c_str());
                    Serial.printf("[PREVIEW] Opening %s\n", sym.c_str());
                }
            } else if (gSerialBuf.startsWith("SEARCH ") || gSerialBuf.startsWith("search ")) {
                String q = gSerialBuf.substring(7);
                q.trim();
                q.toUpperCase();
                if (q.length() > 0) {
                    DimeUI::debugSearch(q.c_str());
                    Serial.printf("[SEARCH-CMD] %s\n", q.c_str());
                }
            } else if (gSerialBuf.startsWith("ADD ") || gSerialBuf.startsWith("add ")) {
                String sym = gSerialBuf.substring(4);
                sym.trim();
                sym.toUpperCase();
                if (sym.length() > 0 && gState.lock()) {
                    int idx = gState.addSymbol(sym.c_str());
                    if (idx >= 0) {
                        gState.saveWatchlist();
                        gState.reqSingleIdx = idx;
                        gState.reqRefreshSingle = true;
                        gState.uiDirtyWatchlist = true;
                        Serial.printf("[ADD] Added %s\n", sym.c_str());
                    }
                    gState.unlock();
                }
            } else if (gSerialBuf.startsWith("WIFI ") || gSerialBuf.startsWith("wifi ")) {
                String args = gSerialBuf.substring(5);
                args.trim();
                int sp = args.indexOf(' ');
                String ssid = (sp > 0) ? args.substring(0, sp) : args;
                String pass = (sp > 0) ? args.substring(sp + 1) : "";
                pass.trim();
                if (ssid.length() > 0 && gState.lock()) {
                    strncpy(gState.reqConnectSsid, ssid.c_str(), sizeof(gState.reqConnectSsid) - 1);
                    strncpy(gState.reqConnectPass, pass.c_str(), sizeof(gState.reqConnectPass) - 1);
                    gState.reqWifiConnect = true;
                    gState.unlock();
                    Serial.printf("[WIFI] Connecting to %s...\n", ssid.c_str());
                }
            } else if (gSerialBuf.startsWith("AIURL ") || gSerialBuf.startsWith("aiurl ")) {
                String u = gSerialBuf.substring(6);
                u.trim();
                if (gState.lock()) {
                    gState.cfg.aiEndpoint = u.length() ? u : String(DEFAULT_AI_ENDPOINT);
                    gState.saveConfig();
                    gState.unlock();
                }
                Serial.printf("[AI] Endpoint set: %s\n", u.length() ? u.c_str() : DEFAULT_AI_ENDPOINT);
            } else if (gSerialBuf.startsWith("AIMODEL ") || gSerialBuf.startsWith("aimodel ")) {
                String m = gSerialBuf.substring(8);
                m.trim();
                if (gState.lock()) {
                    gState.cfg.aiModel = m.length() ? m : String(DEFAULT_AI_MODEL);
                    gState.saveConfig();
                    gState.unlock();
                }
                Serial.printf("[AI] Model set: %s\n", m.length() ? m.c_str() : DEFAULT_AI_MODEL);
            } else if (gSerialBuf.startsWith("AIKEY ") || gSerialBuf.startsWith("aikey ")) {
                String k = gSerialBuf.substring(6);
                k.trim();
                if (gState.lock()) {
                    gState.cfg.aiApiKey = k;
                    gState.saveConfig();
                    gState.unlock();
                }
                Serial.printf("[AI] API Key %s\n", k.length() ? "saved" : "cleared");
            }
            gSerialBuf = "";
        } else if (gSerialBuf.length() < 120) {
            gSerialBuf += c;
        }
    }
}

// ============================================================
// BACKGROUND NETWORK TASK (CORE 0 - Non-blocking for LVGL!)
// ============================================================
static bool getActiveDetailSymbol(char* outSym, size_t sz) {
    outSym[0] = '\0';
    if (gState.lock()) {
        if (gState.viewingPreview && gState.previewStock.symbol[0]) {
            strncpy(outSym, gState.previewStock.symbol, sz - 1);
        } else if (gState.selectedIndex >= 0 && gState.selectedIndex < gState.stockCount) {
            strncpy(outSym, gState.stocks[gState.selectedIndex].symbol, sz - 1);
        }
        gState.unlock();
    }
    outSym[sz - 1] = '\0';
    return outSym[0] != '\0';
}

static void networkTask(void*) {
    WifiPortal::init();

    bool connected = WifiPortal::connectSavedWifi(10000);
    // Always run AP Web Portal (WIFI_AP_STA) so the 3-screen mobile web app is reachable at http://192.168.4.1
    // once Wi-Fi connects, and the Wi-Fi setup page is reachable when offline.
    WifiPortal::startSetupAP();
    if (!connected) {
        gBootNavTarget = SCREEN_QR_SETUP;
        gBootNavPending = true;
    }
    // When connected on boot, remain on SCREEN_HOME (exact Stitch dashborad wallpaper + logo);
    // user taps logo/wallpaper -> Watchlist, Search pill -> Search, WiFi/BT icons -> Settings.

    uint32_t lastRefreshAllMs = 0;
    uint32_t lastMissingTryMs = 0;
    uint32_t lastDetailRefreshMs = 0;
    uint32_t lastDetailChartSyncMs = 0;
    uint32_t lastFxMs = 0;
    char lastDetailSym[20] = "";

    for (;;) {
        WifiPortal::handlePortalLoop();

        // 0. Deferred AP Portal Start / Stop (Core 0 only)
        if (gState.reqStartAp) {
            gState.reqStartAp = false;
            WifiPortal::startSetupAP();
        }
        if (gState.reqStopAp) {
            gState.reqStopAp = false;
            if (gState.wifiConnected) {
                WifiPortal::stopSetupAP();
            }
        }

        // 1. Explicit Wi-Fi Connect Request
        if (gState.reqWifiConnect) {
            char ssid[33] = "", pass[65] = "";
            if (gState.lock()) {
                strncpy(ssid, gState.reqConnectSsid, sizeof(ssid) - 1);
                strncpy(pass, gState.reqConnectPass, sizeof(pass) - 1);
                gState.reqWifiConnect = false;
                gState.unlock();
            }
            if (WifiPortal::connectToWifi(ssid, pass, 12000)) {
                gBootNavTarget = SCREEN_WATCHLIST;
                gBootNavPending = true;
                lastRefreshAllMs = 0;
            }
        }

        // 2. Wi-Fi Scan Request
        if (gState.reqWifiScan) {
            if (gState.lock()) { gState.reqWifiScan = false; gState.unlock(); }
            WifiPortal::performScan();
        }

        // 3. Single Stock Immediate Refresh (live quote first when opening Detail or adding ticker)
        if (gState.wifiConnected && gState.reqRefreshSingle) {
            int idx = -1;
            char sym[20] = "";
            String fkey;
            StockItem copy;
            memset(&copy, 0, sizeof(copy));
            if (gState.lock()) {
                idx = gState.reqSingleIdx;
                gState.reqRefreshSingle = false;
                fkey = gState.cfg.finnhubKey;
                if (gState.reqSingleSymbol[0]) {
                    strncpy(sym, gState.reqSingleSymbol, sizeof(sym) - 1);
                    gState.reqSingleSymbol[0] = '\0';
                    if (gState.viewingPreview && strcasecmp(gState.previewStock.symbol, sym) == 0) {
                        copy = gState.previewStock;
                    } else {
                        int found = gState.findSymbol(sym);
                        if (found >= 0) copy = gState.stocks[found];
                        else gState.initStockItemDefaults(copy, sym);
                    }
                } else if (idx >= 0 && idx < gState.stockCount) {
                    strncpy(sym, gState.stocks[idx].symbol, sizeof(sym) - 1);
                    copy = gState.stocks[idx];
                }
                gState.unlock();
            }
            if (sym[0] && DimeUI::currentScreen() == SCREEN_DETAIL) {
                char activeSym[20] = "";
                if (getActiveDetailSymbol(activeSym, sizeof(activeSym)) && strcasecmp(activeSym, sym) != 0) {
                    // Ignore non-viewed stock refresh while user is viewing Detail
                    sym[0] = '\0';
                }
            }
            if (sym[0] && MarketService::fetchQuoteAndSparkline(sym, fkey, copy)) {
                if (gState.lock()) {
                    if (gState.viewingPreview && strcasecmp(gState.previewStock.symbol, sym) == 0) {
                        gState.previewStock = copy;
                        gState.uiDirtyDetail = true;
                    }
                    int curIdx = gState.findSymbol(sym);
                    if (curIdx >= 0) {
                        gState.stocks[curIdx] = copy;
                        if (DimeUI::currentScreen() != SCREEN_DETAIL) {
                            gState.uiDirtyWatchlist = true;
                        }
                        if (!gState.viewingPreview && curIdx == gState.selectedIndex) gState.uiDirtyDetail = true;
                    }
                    gState.unlock();
                }
            }
        }

        // 4. High-priority Detail Chart Timeframe Request
        if (gState.wifiConnected && gState.reqDetailChart) {
            char sym[20] = "";
            int tf = 0;
            if (gState.lock()) {
                strncpy(sym, gState.reqDetailSymbol, sizeof(sym) - 1);
                tf = gState.reqDetailTf;
                gState.reqDetailChart = false;
                gState.unlock();
            }
            DetailChartData tmp;
            memset(&tmp, 0, sizeof(tmp));
            bool ok = MarketService::fetchDetailChart(sym, tf, tmp);
            if (gState.lock()) {
                if (ok) {
                    gState.detailChart = tmp;
                } else {
                    gState.detailChart.loading = false;
                }
                gState.uiDirtyDetail = true;
                gState.unlock();
            }
        }

        // 4b. High-priority Live Symbol Search Request (triggered on Enter/Confirm)
        if (gState.wifiConnected && gState.reqLiveSearch) {
            char qBuf[24] = "";
            int filt = 0;
            if (gState.lock()) {
                strncpy(qBuf, gState.reqLiveSearchQuery, sizeof(qBuf) - 1);
                qBuf[sizeof(qBuf) - 1] = '\0';
                filt = gState.reqLiveSearchFilter;
                gState.reqLiveSearch = false;
                gState.liveSearching = true;
                gState.liveSearchDone = false;
                gState.unlock();
            }

            AiSearchResult raw[8];
            int rawCnt = 0;
            if (qBuf[0]) {
                if (filt == 2 && strchr(qBuf, '.') == nullptr) {
                    char thQ[28];
                    snprintf(thQ, sizeof(thQ), "%s.BK", qBuf);
                    MarketService::searchYahooSymbols(thQ, raw, 8, rawCnt);
                    if (rawCnt == 0) {
                        MarketService::searchYahooSymbols(qBuf, raw, 8, rawCnt);
                    }
                } else {
                    MarketService::searchYahooSymbols(qBuf, raw, 8, rawCnt);
                }
            }

            auto matchesLiveTab = [&](const AiSearchResult& r) -> bool {
                bool isTh = (strstr(r.ticker, ".BK") != nullptr || strcasecmp(r.market, "SET") == 0);
                bool isEtf = (strstr(r.reason, "กองทุน") != nullptr);
                bool isGold = (strstr(r.reason, "ทองคำ") != nullptr);
                switch (filt) {
                    case 1: return !isTh && !isEtf;
                    case 2: return isTh;
                    case 3: return isEtf;
                    case 4: return isGold;
                    default: return true;
                }
            };

            auto copyUtf8 = [](char* dst, const char* src, size_t cap) {
                if (!dst || cap == 0) return;
                if (!src) { dst[0] = '\0'; return; }
                size_t len = strnlen(src, cap - 1);
                while (len > 0 && (((unsigned char)src[len]) & 0xC0) == 0x80) {
                    len--;
                }
                if (len > 0) {
                    unsigned char lead = (unsigned char)src[len - 1];
                    size_t need = 0;
                    if ((lead & 0xE0) == 0xC0) need = 2;
                    else if ((lead & 0xF0) == 0xE0) need = 3;
                    else if ((lead & 0xF8) == 0xF0) need = 4;
                    if (need > 1) len--;
                }
                memcpy(dst, src, len);
                dst[len] = '\0';
            };

            int outCnt = 0;
            char firstSym[20] = "", firstMkt[12] = "", firstKind[48] = "";
            if (gState.lock()) {
                for (int i = 0; i < rawCnt && outCnt < 8; i++) {
                    if (!matchesLiveTab(raw[i])) continue;
                    LiveSearchItem& dst = gState.liveSearchResults[outCnt++];
                    strncpy(dst.symbol, raw[i].ticker, sizeof(dst.symbol) - 1);
                    dst.symbol[sizeof(dst.symbol) - 1] = '\0';
                    copyUtf8(dst.name, raw[i].name, sizeof(dst.name));
                    strncpy(dst.market, raw[i].market, sizeof(dst.market) - 1);
                    dst.market[sizeof(dst.market) - 1] = '\0';
                    copyUtf8(dst.kind, raw[i].reason, sizeof(dst.kind));
                }
                if (outCnt == 0 && rawCnt > 0) {
                    // Fallback to unfiltered Yahoo results if tab filter stripped all items
                    for (int i = 0; i < rawCnt && outCnt < 8; i++) {
                        LiveSearchItem& dst = gState.liveSearchResults[outCnt++];
                        strncpy(dst.symbol, raw[i].ticker, sizeof(dst.symbol) - 1);
                        dst.symbol[sizeof(dst.symbol) - 1] = '\0';
                        copyUtf8(dst.name, raw[i].name, sizeof(dst.name));
                        strncpy(dst.market, raw[i].market, sizeof(dst.market) - 1);
                        dst.market[sizeof(dst.market) - 1] = '\0';
                        copyUtf8(dst.kind, raw[i].reason, sizeof(dst.kind));
                    }
                }
                if (outCnt > 0) {
                    strncpy(firstSym, gState.liveSearchResults[0].symbol, sizeof(firstSym) - 1);
                    strncpy(firstMkt, gState.liveSearchResults[0].market, sizeof(firstMkt) - 1);
                    strncpy(firstKind, gState.liveSearchResults[0].kind, sizeof(firstKind) - 1);
                }
                gState.liveSearchCount = outCnt;
                strncpy(gState.liveSearchQuery, qBuf, sizeof(gState.liveSearchQuery) - 1);
                gState.liveSearchQuery[sizeof(gState.liveSearchQuery) - 1] = '\0';
                gState.liveSearching = false;
                gState.liveSearchDone = true;
                gState.uiDirtySearch = true;
                gState.unlock();
                if (outCnt > 0) {
                    Serial.printf("[TFT-Search] q='%s' filt=%d -> %d results (first: %s/%s kind='%s')\n",
                                  qBuf, filt, outCnt, firstSym, firstMkt, firstKind);
                } else {
                    Serial.printf("[TFT-Search] q='%s' filt=%d -> 0 results\n", qBuf, filt);
                }
            }
        }

        // 5. Periodic USD/THB FX Rate (when viewing Detail, only fetch if missing or viewing MTS-GOLD)
        uint32_t now = millis();
        bool needFxNow = (!gState.fxLoaded || (now - lastFxMs) >= FX_REFRESH_INTERVAL_MS);
        if (gState.wifiConnected && needFxNow && DimeUI::currentScreen() == SCREEN_DETAIL && gState.fxLoaded) {
            char activeSym[20] = "";
            if (!getActiveDetailSymbol(activeSym, sizeof(activeSym)) || strcasecmp(activeSym, "MTS-GOLD") != 0) {
                needFxNow = false;
            }
        }
        if (gState.wifiConnected && needFxNow) {
            float rate = 0.0f;
            if (MarketService::fetchUsdThbRate(rate)) {
                if (gState.lock()) {
                    gState.usdThbRate = rate;
                    gState.fxLoaded = true;
                    if (DimeUI::currentScreen() != SCREEN_DETAIL) {
                        gState.uiDirtyWatchlist = true;
                    }
                    gState.uiDirtyDetail = true;
                    gState.unlock();
                }
            }
            lastFxMs = millis();
        }

        // 6. Screen-aware On-Demand Refresh
        if (gState.wifiConnected) {
            DimeScreenId scr = DimeUI::currentScreen();
            if (scr == SCREEN_DETAIL) {
                char sym[20] = "";
                StockItem snap;
                memset(&snap, 0, sizeof(snap));
                bool chartReady1D = false;
                if (gState.lock()) {
                    if (gState.viewingPreview && gState.previewStock.symbol[0]) {
                        snap = gState.previewStock;
                        strncpy(sym, snap.symbol, sizeof(sym) - 1);
                    } else if (gState.selectedIndex >= 0 && gState.selectedIndex < gState.stockCount) {
                        snap = gState.stocks[gState.selectedIndex];
                        strncpy(sym, snap.symbol, sizeof(sym) - 1);
                    }
                    chartReady1D = (gState.detailChart.ready &&
                                    gState.detailChart.tfIndex == 0 &&
                                    sym[0] &&
                                    strcasecmp(gState.detailChart.symbol, sym) == 0);
                    gState.unlock();
                }

                if (sym[0] && strcasecmp(sym, lastDetailSym) != 0) {
                    strncpy(lastDetailSym, sym, sizeof(lastDetailSym) - 1);
                    lastDetailSym[sizeof(lastDetailSym) - 1] = '\0';
                    lastDetailRefreshMs = now;
                    lastDetailChartSyncMs = now;
                }

                if (sym[0] && !gState.reqDetailChart && !gState.reqRefreshSingle &&
                    (gState.reqRefreshAll || (now - lastDetailRefreshMs) >= DETAIL_LIVE_POLL_MS)) {
                    float oldPrice = snap.price;
                    float oldExt = snap.extPrice;
                    float oldHigh = snap.high;
                    float oldLow = snap.low;
                    bool wasValid = snap.valid;
                    bool forceUi = gState.reqRefreshAll;
                    gState.reqRefreshAll = false;

                    if (MarketService::fetchLiveQuoteFast(sym, snap) && DimeUI::currentScreen() == SCREEN_DETAIL) {
                        bool changed = !wasValid || forceUi ||
                                       fabsf(snap.price - oldPrice) > 0.0001f ||
                                       fabsf(snap.extPrice - oldExt) > 0.0001f ||
                                       fabsf(snap.high - oldHigh) > 0.0001f ||
                                       fabsf(snap.low - oldLow) > 0.0001f;
                        if (gState.lock()) {
                            if (gState.viewingPreview && strcasecmp(gState.previewStock.symbol, sym) == 0) {
                                gState.previewStock = snap;
                            }
                            int curIdx = gState.findSymbol(sym);
                            if (curIdx >= 0) {
                                gState.stocks[curIdx] = snap;
                            }
                            if (changed) {
                                if (gState.detailChart.ready &&
                                    strcasecmp(gState.detailChart.symbol, sym) == 0 &&
                                    gState.detailChart.tfIndex == 0 &&
                                    gState.detailChart.count >= 2) {
                                    int last = gState.detailChart.count - 1;
                                    gState.detailChart.points[last] = snap.price;
                                    if (snap.price < gState.detailChart.minVal) gState.detailChart.minVal = snap.price;
                                    if (snap.price > gState.detailChart.maxVal) gState.detailChart.maxVal = snap.price;
                                    if (gState.detailChart.basePrice > 0.0001f) {
                                        gState.detailChart.tfChangePct = ((snap.price - gState.detailChart.basePrice) / gState.detailChart.basePrice) * 100.0f;
                                    }
                                }
                                gState.uiDirtyDetail = true;
                            }
                            gState.unlock();
                        }
                        if (changed) {
                            Serial.printf("[LIVE] %s %.2f -> %.2f %s (%+.2f%%)\n",
                                          sym, oldPrice, snap.price, snap.currency, snap.changePct);
                        }
                    }
                    lastDetailRefreshMs = millis();
                }

                if (sym[0] && chartReady1D && !gState.reqDetailChart && !gState.reqRefreshSingle &&
                    DimeUI::currentScreen() == SCREEN_DETAIL &&
                    (now - lastDetailChartSyncMs) >= DETAIL_CHART_SYNC_MS) {
                    DetailChartData tmp;
                    memset(&tmp, 0, sizeof(tmp));
                    if (MarketService::fetchDetailChart(sym, 0, tmp) && DimeUI::currentScreen() == SCREEN_DETAIL) {
                        if (gState.lock()) {
                            if (gState.detailChart.tfIndex == 0 && strcasecmp(gState.detailChart.symbol, sym) == 0) {
                                gState.detailChart = tmp;
                                gState.uiDirtyDetail = true;
                            }
                            gState.unlock();
                        }
                    }
                    lastDetailChartSyncMs = millis();
                }
            } else if (scr == SCREEN_HOME || scr == SCREEN_WATCHLIST) {
                lastDetailSym[0] = '\0';
                bool anyMissing = false;
                bool wasMissing[MAX_WATCHLIST_ITEMS] = {false};
                int total = 0;
                String fkey;
                if (gState.lock()) {
                    total = gState.stockCount;
                    fkey = gState.cfg.finnhubKey;
                    for (int i = 0; i < total; i++) {
                        if (!gState.stocks[i].valid) {
                            wasMissing[i] = true;
                            anyMissing = true;
                        }
                    }
                    gState.unlock();
                }

                if (total == 0) {
                    gState.reqRefreshAll = false;
                    lastRefreshAllMs = millis();
                } else {
                    bool webBusy = (WifiPortal::lastHttpMs() > 0 && (now - WifiPortal::lastHttpMs()) < 2500UL);
                    bool doPeriodic = gState.reqRefreshAll || (lastRefreshAllMs > 0 && (now - lastRefreshAllMs) >= REFRESH_INTERVAL_MS);
                    bool canTryMissing = anyMissing && (lastMissingTryMs == 0 || (now - lastMissingTryMs) >= 15000UL);
                    if (!webBusy && (canTryMissing || doPeriodic || lastRefreshAllMs == 0)) {
                        gState.reqRefreshAll = false;
                        if (anyMissing) lastMissingTryMs = millis();
                        bool aborted = false;

                        // Pass 0: items missing (!valid); Pass 1: already-valid items only on periodic/explicit refresh
                        for (int pass = 0; pass < 2 && !aborted; pass++) {
                            if (pass == 1 && !doPeriodic) break;
                            bool wantMissing = (pass == 0);
                            for (int i = 0; i < total; i++) {
                                if (wasMissing[i] != wantMissing) continue;

                                WifiPortal::handlePortalLoop();
                                DimeScreenId curScr = DimeUI::currentScreen();
                                if ((curScr != SCREEN_HOME && curScr != SCREEN_WATCHLIST) ||
                                    gState.reqRefreshSingle || gState.reqDetailChart || gState.reqWifiConnect || gState.reqWifiScan) {
                                    aborted = true;
                                    break;
                                }

                                StockItem snap;
                                char sym[20] = "";
                                if (gState.lock()) {
                                    if (i < gState.stockCount) {
                                        snap = gState.stocks[i];
                                        strncpy(sym, snap.symbol, sizeof(sym) - 1);
                                    }
                                    gState.unlock();
                                }
                                if (!sym[0]) continue;

                                if (MarketService::fetchQuoteAndSparkline(sym, fkey, snap)) {
                                    if (gState.lock()) {
                                        int curIdx = gState.findSymbol(sym);
                                        if (curIdx >= 0) {
                                            gState.stocks[curIdx] = snap;
                                            gState.uiDirtyWatchlist = true;
                                            if (!gState.viewingPreview && curIdx == gState.selectedIndex) gState.uiDirtyDetail = true;
                                        }
                                        gState.unlock();
                                    }
                                }
                                vTaskDelay(pdMS_TO_TICKS(150));
                            }
                        }

                        if (!aborted) {
                            lastRefreshAllMs = millis();
                        }
                    }
                }
            }
            // On QR/Wi-Fi/Search screens: pause periodic market polling completely
        }

        vTaskDelay(pdMS_TO_TICKS(gState.apModeActive ? 5 : 40));
    }
}

// ============================================================
// SETUP & MAIN LOOP (CORE 1)
// ============================================================
void setup() {
    Serial.begin(115200);
    delay(300);
    Serial.println("\n=== stock! tft (ESP32-2432S028 2.8\" TFT + LVGL) ===");

    // RGB LED init (Active LOW)
    pinMode(CYD_RGB_RED, OUTPUT);
    pinMode(CYD_RGB_GREEN, OUTPUT);
    pinMode(CYD_RGB_BLUE, OUTPUT);
    setRgbLed(false, false, true);

    // Load NVS state & watchlist
    gState.begin();

    // Backlight PWM init (off during init to prevent flash)
    pinMode(CYD_TFT_BL, OUTPUT);
    analogWrite(CYD_TFT_BL, 0);

    // TFT Display init on HSPI (240x320 Portrait)
    tft.init();
    #ifdef CYD_ILI9341_GAMMA_FIX
    applyCydIli9341GammaFix();
    #endif
    tft.invertDisplay(true);
    tft.setRotation(gState.cfg.rotation);
    tft.setSwapBytes(false);
    tft.fillScreen(TFT_BLACK);
    gDmaEnabled = tft.initDMA();
    Serial.printf("[TFT] HSPI 40MHz DMA=%s\n", gDmaEnabled ? "ON" : "OFF");

    // XPT2046 Touch init on separate VSPI (no conflict with HSPI TFT!)
    touchSpi.begin(XPT2046_CLK, XPT2046_MISO, XPT2046_MOSI, XPT2046_CS);
    touch.begin(touchSpi);
    touch.setRotation(gState.cfg.rotation);

    // LVGL init with DMA-capable double buffers
    lv_init();
    size_t bufBytes = SCREEN_WIDTH * LVGL_BUF_LINES * sizeof(lv_color_t);
    sDrawBuf1 = (lv_color_t*)heap_caps_malloc(bufBytes, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    sDrawBuf2 = (lv_color_t*)heap_caps_malloc(bufBytes, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    if (!sDrawBuf1) {
        sDrawBuf1 = (lv_color_t*)malloc(SCREEN_WIDTH * 20 * sizeof(lv_color_t));
        gDmaEnabled = false;
        lv_disp_draw_buf_init(&drawBuf, sDrawBuf1, nullptr, SCREEN_WIDTH * 20);
        Serial.printf("[LVGL] Fallback single buf=%u heap=%lu\n",
                      (unsigned)(SCREEN_WIDTH * 20 * sizeof(lv_color_t)), (unsigned long)ESP.getFreeHeap());
    } else {
        lv_disp_draw_buf_init(&drawBuf, sDrawBuf1, sDrawBuf2, SCREEN_WIDTH * LVGL_BUF_LINES);
        Serial.printf("[LVGL] DrawBuf %ux%u (%u B x %d) heap=%lu\n",
                      SCREEN_WIDTH, LVGL_BUF_LINES, (unsigned)bufBytes, sDrawBuf2 ? 2 : 1,
                      (unsigned long)ESP.getFreeHeap());
    }

    static lv_disp_drv_t dispDrv;
    lv_disp_drv_init(&dispDrv);
    dispDrv.hor_res = SCREEN_WIDTH;
    dispDrv.ver_res = SCREEN_HEIGHT;
    dispDrv.flush_cb = lvglDispFlush;
    dispDrv.draw_buf = &drawBuf;
    lv_disp_drv_register(&dispDrv);

    static lv_indev_drv_t indevDrv;
    lv_indev_drv_init(&indevDrv);
    indevDrv.type = LV_INDEV_TYPE_POINTER;
    indevDrv.read_cb = lvglTouchRead;
    lv_indev_drv_register(&indevDrv);

    // Build Dime! Home screen then smoothly enable backlight
    DimeUI::init();
    lv_timer_handler();
    analogWrite(CYD_TFT_BL, CYD_BL_BRIGHTNESS);

    // Launch non-blocking network task on Core 0
    xTaskCreatePinnedToCore(networkTask, "NetTask", 12288, nullptr, 1, nullptr, 0);
    Serial.println("Type HELP in Serial Monitor (115200) for commands.");
}

void loop() {
    lv_timer_handler();
    DimeUI::processUpdates();
    handleSerialCommands();

    if (gBootNavPending) {
        gBootNavPending = false;
        DimeUI::showScreen(gBootNavTarget);
    }

    static uint32_t lastLedMs = 0;
    if (millis() - lastLedMs > 1000) {
        lastLedMs = millis();
        updateLedFromMarket();
    }

    vTaskDelay(1);
}
