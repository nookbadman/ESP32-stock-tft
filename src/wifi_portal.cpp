#include "wifi_portal.h"
#include "app_state.h"
#include "market_service.h"
#include "web_app_html.h"
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <ArduinoJson.h>

static WebServer server(80);
static DNSServer dnsServer;
static bool portalRunning = false;
static bool inHttpHandler = false;
static volatile uint32_t sLastHttpMs = 0;

static bool isOwnPortalHost() {
    String host = server.hostHeader();
    host.trim();
    int colon = host.indexOf(':');
    if (colon >= 0) host = host.substring(0, colon);
    if (host.length() == 0) return true;
    if (host == "192.168.4.1" || host == WiFi.softAPIP().toString()) return true;
    if (host.equalsIgnoreCase("stocktft.local") || host.equalsIgnoreCase("dimetft.local")) return true;
    if (WiFi.isConnected() && host == WiFi.localIP().toString()) return true;
    return false;
}

static void handleCaptiveRedirect() {
    server.sendHeader("Cache-Control", "no-cache, no-store, must-revalidate");
    server.sendHeader("Pragma", "no-cache");
    server.sendHeader("Expires", "-1");
    server.sendHeader("Location", "http://192.168.4.1/", true);
    server.sendHeader("Connection", "close");
    server.send(302, "text/plain", "");
}

static bool requireWifiJson() {
    if (gState.wifiConnected) return true;
    server.send(403, "application/json", "{\"error\":\"wifi_required\",\"message\":\"กรุณาเชื่อมต่อ Wi-Fi ก่อนใช้งาน\"}");
    return false;
}

static String escapeHtml(const String& s) {
    String out;
    out.reserve(s.length() + 8);
    for (size_t i = 0; i < s.length(); i++) {
        char c = s[i];
        if (c == '&') out += "&amp;";
        else if (c == '<') out += "&lt;";
        else if (c == '>') out += "&gt;";
        else if (c == '"') out += "&quot;";
        else out += c;
    }
    return out;
}

static const char* classifyCatalogCategory(const CatalogAsset& a) {
    if (strcmp(a.symbol, "MTS-GOLD") == 0 || strcmp(a.symbol, "GC=F") == 0 || strstr(a.kind, "ทองคำ") != nullptr) {
        return "GOLD";
    }
    if (strcmp(a.market, "CRYPTO") == 0 || strstr(a.symbol, "-USD") != nullptr) {
        return "CRYPTO";
    }
    if (strstr(a.kind, "กองทุน") != nullptr) {
        return "ETF";
    }
    if (a.isThai || strcmp(a.market, "SET") == 0 || strstr(a.symbol, ".BK") != nullptr) {
        return "TH";
    }
    return "US";
}

static void handleApiScan() {
    WifiPortal::performScan();
    JsonDocument doc;
    JsonArray arr = doc.to<JsonArray>();
    if (gState.lock()) {
        for (int i = 0; i < gState.wifiListCount; i++) {
            JsonObject o = arr.add<JsonObject>();
            o["ssid"] = gState.wifiList[i].ssid;
            o["rssi"] = gState.wifiList[i].rssi;
            o["sec"] = gState.wifiList[i].secured;
        }
        gState.unlock();
    }
    String json;
    serializeJson(doc, json);
    server.send(200, "application/json", json);
}

static void handleApiStatus() {
    sLastHttpMs = millis();
    JsonDocument doc;
    if (gState.lock()) {
        doc["wifiConnected"] = (bool)gState.wifiConnected;
        doc["ssid"] = gState.cfg.wifiSsid;
        doc["ip"] = gState.currentIp;
        doc["apSsid"] = AP_SETUP_SSID;
        doc["maxStocks"] = MAX_WATCHLIST_ITEMS;
        doc["hasAiEndpoint"] = (gState.cfg.aiEndpoint.length() > 0);
        doc["aiEndpoint"] = gState.cfg.aiEndpoint;
        doc["aiModel"] = gState.cfg.aiModel;
        doc["hasAiKey"] = (gState.cfg.aiApiKey.length() > 0);
        doc["watchlist"] = gState.buildWatchlistCsv();
        gState.unlock();
    }
    String json;
    serializeJson(doc, json);
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "application/json", json);
}

static void handleApiWatchlistGet() {
    sLastHttpMs = millis();
    if (!requireWifiJson()) return;
    JsonDocument doc;
    doc["maxStocks"] = MAX_WATCHLIST_ITEMS;
    JsonArray items = doc["items"].to<JsonArray>();

    if (gState.lock()) {
        doc["usdThbRate"] = gState.usdThbRate;
        for (int i = 0; i < gState.stockCount; i++) {
            const StockItem& s = gState.stocks[i];
            JsonObject o = items.add<JsonObject>();
            o["symbol"] = s.symbol;
            o["name"] = s.name;
            o["exchange"] = s.exchange;
            o["currency"] = s.currency;
            o["price"] = s.price;
            o["changePct"] = s.changePct;
            o["extPrice"] = s.extPrice;
            o["extChangePct"] = s.extChangePct;
            o["hasExtPrice"] = s.hasExtPrice;
            o["valid"] = s.valid;
            JsonArray sp = o["sparkline"].to<JsonArray>();
            for (uint8_t k = 0; k < s.sparkCount; k++) {
                sp.add(s.sparkline[k]);
            }
        }
        gState.unlock();
    }

    String json;
    serializeJson(doc, json);
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "application/json", json);
}

static void handleApiWatchlistPost() {
    sLastHttpMs = millis();
    if (!requireWifiJson()) return;
    String body = server.arg("plain");
    if (body.length() > 4096) {
        server.send(413, "application/json", "{\"error\":\"payload_too_large\"}");
        return;
    }

    JsonDocument doc;
    if (deserializeJson(doc, body)) {
        server.send(400, "application/json", "{\"error\":\"invalid_json\"}");
        return;
    }

    JsonArray arr = doc["symbols"];
    if (arr.isNull()) {
        server.send(400, "application/json", "{\"error\":\"missing_symbols\"}");
        return;
    }

    char symBuf[MAX_WATCHLIST_ITEMS][20];
    const char* symPtrs[MAX_WATCHLIST_ITEMS];
    int n = 0;
    for (JsonVariant v : arr) {
        if (n >= MAX_WATCHLIST_ITEMS) break;
        const char* s = v.as<const char*>();
        if (!s || !s[0]) continue;
        strncpy(symBuf[n], s, sizeof(symBuf[n]) - 1);
        symBuf[n][sizeof(symBuf[n]) - 1] = '\0';
        symPtrs[n] = symBuf[n];
        n++;
    }

    int finalCount = 0;
    String csv;
    if (gState.lock()) {
        gState.setWatchlistOrder(symPtrs, n);
        gState.reqRefreshAll = true;
        finalCount = gState.stockCount;
        csv = gState.buildWatchlistCsv();
        gState.unlock();
    }

    Serial.printf("[Web] Watchlist updated (%d): %s\n", finalCount, csv.c_str());

    JsonDocument resp;
    resp["ok"] = true;
    resp["count"] = finalCount;
    resp["watchlist"] = csv;
    String out;
    serializeJson(resp, out);
    server.send(200, "application/json", out);
}

static void handleApiCatalog() {
    sLastHttpMs = millis();
    if (!requireWifiJson()) return;
    JsonDocument doc;
    doc["maxStocks"] = MAX_WATCHLIST_ITEMS;
    JsonArray wl = doc["watchlist"].to<JsonArray>();
    JsonArray items = doc["items"].to<JsonArray>();

    if (gState.lock()) {
        for (int i = 0; i < gState.stockCount; i++) {
            wl.add(gState.stocks[i].symbol);
        }
        for (int i = 0; i < SEARCH_CATALOG_COUNT; i++) {
            const CatalogAsset& a = SEARCH_CATALOG[i];
            JsonObject o = items.add<JsonObject>();
            o["symbol"] = a.symbol;
            o["name"] = a.name;
            o["market"] = a.market;
            o["kind"] = a.kind;
            o["category"] = classifyCatalogCategory(a);
            o["selected"] = (gState.findSymbol(a.symbol) >= 0);
        }
        gState.unlock();
    }

    String json;
    serializeJson(doc, json);
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "application/json", json);
}

static void handleApiSearchLive() {
    sLastHttpMs = millis();
    if (!requireWifiJson()) return;
    String q = server.arg("q");
    q.trim();
    if (q.length() == 0) {
        server.send(200, "application/json", "{\"results\":[]}");
        return;
    }

    AiSearchResult res[6];
    int cnt = 0;
    MarketService::searchYahooSymbols(q.c_str(), res, 6, cnt);

    JsonDocument doc;
    JsonArray arr = doc["results"].to<JsonArray>();
    for (int i = 0; i < cnt; i++) {
        JsonObject o = arr.add<JsonObject>();
        o["ticker"] = res[i].ticker;
        o["name"] = res[i].name;
        o["market"] = res[i].market;
        o["reason"] = res[i].reason;
    }
    String json;
    serializeJson(doc, json);
    server.send(200, "application/json", json);
}

static void handleApiAiConfigGet() {
    if (!requireWifiJson()) return;
    JsonDocument doc;
    if (gState.lock()) {
        doc["endpoint"] = gState.cfg.aiEndpoint;
        doc["model"] = gState.cfg.aiModel;
        doc["hasKey"] = (gState.cfg.aiApiKey.length() > 0);
        gState.unlock();
    }
    String json;
    serializeJson(doc, json);
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "application/json", json);
}

static void handleApiAiConfigPost() {
    if (!requireWifiJson()) return;
    String body = server.arg("plain");
    if (body.length() > 2048) {
        server.send(413, "application/json", "{\"error\":\"payload_too_large\"}");
        return;
    }

    JsonDocument doc;
    if (deserializeJson(doc, body)) {
        server.send(400, "application/json", "{\"error\":\"invalid_json\"}");
        return;
    }

    if (gState.lock()) {
        if (doc["endpoint"].is<const char*>()) {
            String ep = doc["endpoint"].as<const char*>();
            ep.trim();
            gState.cfg.aiEndpoint = ep.length() ? ep : String(DEFAULT_AI_ENDPOINT);
        }
        if (doc["model"].is<const char*>()) {
            String md = doc["model"].as<const char*>();
            md.trim();
            gState.cfg.aiModel = md.length() ? md : String(DEFAULT_AI_MODEL);
        }
        if (doc["apiKey"].is<const char*>()) {
            String ak = doc["apiKey"].as<const char*>();
            ak.trim();
            gState.cfg.aiApiKey = ak;
        }
        gState.saveConfig();
        gState.unlock();
    }
    server.send(200, "application/json", "{\"ok\":true}");
}

static void handleApiAiSearch() {
    sLastHttpMs = millis();
    if (!requireWifiJson()) return;
    String body = server.arg("plain");
    if (body.length() > 4096) {
        server.send(413, "application/json", "{\"ok\":false,\"error\":\"ข้อความยาวเกินไป\",\"results\":[]}");
        return;
    }

    JsonDocument doc;
    if (deserializeJson(doc, body)) {
        server.send(400, "application/json", "{\"ok\":false,\"error\":\"invalid_json\",\"results\":[]}");
        return;
    }

    String prompt = doc["prompt"] | "";
    String endpoint, model, apiKey, wlCsv;
    if (gState.lock()) {
        endpoint = gState.cfg.aiEndpoint;
        model = gState.cfg.aiModel;
        apiKey = gState.cfg.aiApiKey;
        wlCsv = gState.buildWatchlistCsv();
        gState.unlock();
    }

    AiSearchResult res[6];
    int cnt = 0;
    String mode, errMsg;
    bool ok = MarketService::runAiInference(prompt, endpoint, model, apiKey, wlCsv, res, 5, cnt, mode, errMsg);

    JsonDocument out;
    out["ok"] = ok;
    out["mode"] = mode;
    if (errMsg.length()) out["error"] = errMsg;
    JsonArray arr = out["results"].to<JsonArray>();
    for (int i = 0; i < cnt; i++) {
        JsonObject o = arr.add<JsonObject>();
        o["ticker"] = res[i].ticker;
        o["name"] = res[i].name;
        o["market"] = res[i].market;
        o["reason"] = res[i].reason;
    }
    String json;
    serializeJson(out, json);
    server.send(200, "application/json; charset=utf-8", json);
}

static void serveWifiSetupPage() {
    server.sendHeader("Cache-Control", "no-cache, no-store, must-revalidate");
    String ssid, wl, fkey, aiUrl, aiModel;
    uint8_t rot = 0;
    bool connected = false;
    String ipStr;
    WifiScanItem nets[12];
    int netCount = 0;

    if (gState.lock()) {
        ssid    = gState.cfg.wifiSsid;
        wl      = gState.buildWatchlistCsv();
        fkey    = gState.cfg.finnhubKey;
        aiUrl   = gState.cfg.aiEndpoint;
        aiModel = gState.cfg.aiModel;
        rot     = gState.cfg.rotation;
        connected = gState.wifiConnected;
        ipStr   = gState.currentIp;
        netCount = gState.wifiListCount;
        memcpy(nets, gState.wifiList, sizeof(WifiScanItem) * netCount);
        gState.unlock();
    }

    bool needWifiBanner = server.hasArg("need_wifi");

    String html = F(
        "<!DOCTYPE html><html lang='th'><head><meta charset='UTF-8'>"
        "<meta name='viewport' content='width=device-width,initial-scale=1'>"
        "<title>stock! tft Wi-Fi Setup</title>"
        "<style>"
        "body{margin:0;background:#131316;color:#F3F0F4;font-family:-apple-system,BlinkMacSystemFont,'Segoe UI',sans-serif;padding:16px;}"
        ".card{max-width:420px;margin:0 auto;background:#1F1F22;border:1px solid #2E2E34;border-radius:16px;padding:18px;}"
        "h1{margin:0 0 2px;font-size:22px;color:#F3F0F4;}p.sub{margin:0 0 12px;color:#9E9EA7;font-size:13px;}"
        ".banner{background:rgba(246,201,94,.14);border:1px solid rgba(246,201,94,.4);color:#F6C95E;border-radius:10px;padding:9px 11px;font-size:12px;margin-bottom:12px;}"
        ".okb{display:flex;justify-content:space-between;align-items:center;background:#0D2E1A;border:1px solid #1E6A38;color:#3AE36A;border-radius:10px;padding:9px 11px;font-size:12px;margin-bottom:12px;}"
        ".okb a{background:#F3F0F4;color:#131316;text-decoration:none;font-weight:700;padding:6px 10px;border-radius:8px;white-space:nowrap;}"
        "label{display:block;font-size:12px;color:#B39CFF;margin:12px 0 4px;font-weight:600;}"
        "input,select{width:100%;box-sizing:border-box;padding:10px 12px;border-radius:10px;border:1px solid #2E2E34;background:#2A2A2D;color:#F3F0F4;font-size:14px;}"
        ".btn{margin-top:16px;width:100%;padding:12px;border:0;border-radius:12px;background:#6833EA;color:#fff;font-size:15px;font-weight:700;cursor:pointer;}"
        ".btn-sm{padding:6px 12px;border:1px solid #2E2E34;border-radius:999px;background:#2A2A2D;color:#B39CFF;font-size:12px;cursor:pointer;}"
        ".row{display:flex;justify-content:space-between;align-items:center;margin-top:10px;}"
        ".nets{display:flex;flex-direction:column;gap:6px;margin-top:8px;max-height:170px;overflow-y:auto;}"
        ".net{display:flex;justify-content:space-between;align-items:center;padding:8px 10px;border-radius:10px;background:#2A2A2D;border:1px solid #2E2E34;color:#F3F0F4;font-size:13px;cursor:pointer;text-align:left;}"
        ".net:hover{border-color:#6833EA;}"
        ".rssi{color:#9E9EA7;font-size:11px;}"
        ".hint{font-size:11px;color:#9E9EA7;margin-top:4px;}"
        "</style></head><body><div class='card'>"
        "<h1>stock<span style='color:#9E9EA7'>! tft</span></h1><p class='sub'>ตั้งค่า Wi-Fi &amp; AI Inference</p>"
    );

    if (connected) {
        html += "<div class='okb'><span>เชื่อมต่อแล้ว (" + escapeHtml(ipStr) + ")</span><a href='/'>← จัดการหุ้น</a></div>";
    } else if (needWifiBanner) {
        html += F("<div class='banner'>กรุณาเชื่อมต่อ Wi-Fi ก่อนเข้าใช้งานหน้าจัดการหุ้น เพิ่มหุ้น และค้นหาด้วย AI</div>");
    }

    html += F(
        "<div class='row'><span style='font-size:12px;color:#9E9EA7'>เครือข่าย 2.4GHz ใกล้เคียง</span>"
        "<button type='button' class='btn-sm' onclick='scanNets()'>สแกน Wi-Fi</button></div>"
        "<div id='nets' class='nets'>"
    );

    if (netCount == 0) {
        html += F("<div class='hint'>กด 'สแกน Wi-Fi' เพื่อเลือกเครือข่าย</div>");
    } else {
        for (int i = 0; i < netCount; i++) {
            String esc = escapeHtml(String(nets[i].ssid));
            html += "<button type='button' class='net' onclick=\"pick('" + esc + "')\"><span>" + esc +
                    "</span><span class='rssi'>" + String(nets[i].rssi) + " dBm" +
                    (nets[i].secured ? " (Lock)" : "") + "</span></button>";
        }
    }

    html += F(
        "</div><form method='POST' action='/save'>"
        "<label>Wi-Fi SSID (2.4GHz)</label>"
        "<input id='ssid' name='ssid' value='"
    );
    html += escapeHtml(ssid);
    html += F(
        "' placeholder='Home_2.4G' required>"
        "<label>Wi-Fi Password</label>"
        "<input id='pass' name='pass' type='password' placeholder='เว้นว่างถ้าใช้รหัสเดิมหรือไม่มีรหัส'>"
        "<label>Watchlist Tickers (คั่นด้วย , สูงสุด 8)</label>"
        "<input name='watchlist' value='"
    );
    html += escapeHtml(wl);
    html += F(
        "' placeholder='DELTA.BK,TSM,MTS-GOLD,NVDA'>"
        "<div class='hint'>รองรับ US/ETF, หุ้นไทย (.BK), ทองคำแม่ทองสุก (MTS-GOLD), GC=F, Crypto (-USD)</div>"
        "<label>AI Inference Endpoint URL (ค่าเริ่มต้นฟรี)</label>"
        "<input name='ai_url' value='"
    );
    html += escapeHtml(aiUrl);
    html += F(
        "' placeholder='https://text.pollinations.ai/openai/v1/chat/completions'>"
        "<label>AI Model</label>"
        "<input name='ai_model' value='"
    );
    html += escapeHtml(aiModel);
    html += F(
        "' placeholder='openai-fast'>"
        "<label>AI API Key (Optional — เว้นว่างได้สำหรับ Pollinations ฟรี)</label>"
        "<input name='ai_key' type='password' placeholder='Optional'>"
        "<label>Finnhub API Key (Optional)</label>"
        "<input name='finnhub' value='"
    );
    html += escapeHtml(fkey);
    html += F(
        "' placeholder='Optional'>"
        "<label>การวางจอแนวตั้ง</label><select name='rot'>"
    );
    html += (rot == 0)
        ? F("<option value='0' selected>0 deg (USB ด้านล่าง)</option><option value='2'>180 deg (USB ด้านบน)</option>")
        : F("<option value='0'>0 deg (USB ด้านล่าง)</option><option value='2' selected>180 deg (USB ด้านบน)</option>");
    html += F(
        "</select><button class='btn' type='submit'>บันทึกและเชื่อมต่อ</button></form></div>"
        "<script>"
        "function pick(s){document.getElementById('ssid').value=s;document.getElementById('pass').focus();}"
        "async function scanNets(){"
        "const box=document.getElementById('nets');box.innerHTML='<div class=\"hint\">กำลังสแกน...</div>';"
        "try{const r=await fetch('/api/scan');const a=await r.json();"
        "if(!a.length){box.innerHTML='<div class=\"hint\">ไม่พบ Wi-Fi 2.4GHz</div>';return;}"
        "box.innerHTML=a.map(n=>`<button type='button' class='net' onclick=\"pick('${n.ssid.replace(/'/g,\"\\\\'\")}')\"><span>${n.ssid}</span><span class='rssi'>${n.rssi} dBm${n.sec?' (Lock)':''}</span></button>`).join('');"
        "}catch(e){box.innerHTML='<div class=\"hint\">สแกนผิดพลาด</div>';}}"
        "</script></body></html>"
    );
    server.send(200, "text/html", html);
}

static void handleRoot() {
    sLastHttpMs = millis();
    if (portalRunning && !isOwnPortalHost()) {
        handleCaptiveRedirect();
        return;
    }
    if (gState.wifiConnected) {
        server.sendHeader("Cache-Control", "no-cache, no-store, must-revalidate");
        server.send_P(200, "text/html; charset=utf-8", WEB_APP_HTML);
        return;
    }
    serveWifiSetupPage();
}

static void handleAppRoute() {
    sLastHttpMs = millis();
    if (portalRunning && !isOwnPortalHost()) {
        handleCaptiveRedirect();
        return;
    }
    if (!gState.wifiConnected) {
        server.sendHeader("Location", "/?need_wifi=1", true);
        server.send(302, "text/plain", "");
        return;
    }
    server.sendHeader("Cache-Control", "no-cache, no-store, must-revalidate");
    server.send_P(200, "text/html; charset=utf-8", WEB_APP_HTML);
}

static void handleSave() {
    String ssid    = server.arg("ssid");
    String pass    = server.arg("pass");
    String wl      = server.arg("watchlist");
    String aiUrl   = server.arg("ai_url");
    String aiModel = server.arg("ai_model");
    String aiKey   = server.arg("ai_key");
    String fkey    = server.arg("finnhub");
    int rot        = server.arg("rot").toInt();

    ssid.trim();
    wl.trim();
    aiUrl.trim();
    aiModel.trim();
    aiKey.trim();
    fkey.trim();

    bool needReconnect = false;
    if (gState.lock()) {
        if (ssid.length() > 0) {
            if (ssid != gState.cfg.wifiSsid || pass.length() > 0 || !gState.wifiConnected) {
                needReconnect = true;
            }
            gState.cfg.wifiSsid = ssid;
            if (pass.length() > 0) gState.cfg.wifiPass = pass;
        }
        if (wl.length() > 0) {
            gState.loadWatchlistFromCsv(wl);
            gState.cfg.watchlistCsv = gState.buildWatchlistCsv();
        }
        if (server.hasArg("ai_url")) gState.cfg.aiEndpoint = aiUrl.length() ? aiUrl : String(DEFAULT_AI_ENDPOINT);
        if (server.hasArg("ai_model")) gState.cfg.aiModel = aiModel.length() ? aiModel : String(DEFAULT_AI_MODEL);
        if (aiKey.length() > 0) gState.cfg.aiApiKey = aiKey;
        gState.cfg.finnhubKey = fkey;
        gState.cfg.rotation = (rot == 2) ? 2 : 0;
        gState.saveConfig();

        if (needReconnect) {
            strncpy(gState.reqConnectSsid, gState.cfg.wifiSsid.c_str(), sizeof(gState.reqConnectSsid) - 1);
            strncpy(gState.reqConnectPass, gState.cfg.wifiPass.c_str(), sizeof(gState.reqConnectPass) - 1);
            gState.reqWifiConnect = true;
        }
        gState.uiDirtyWatchlist = true;
        gState.unlock();
    }

    if (needReconnect) {
        server.send(200, "text/html",
            "<!DOCTYPE html><html lang='th'><head><meta charset='UTF-8'><meta http-equiv='refresh' content='6;url=/'></head>"
            "<body style='background:#131316;color:#3AE36A;font-family:sans-serif;text-align:center;padding:40px;'>"
            "<h2>บันทึกแล้ว!</h2><p style='color:#F3F0F4;'>กำลังเชื่อมต่อ Wi-Fi... เมื่อเชื่อมต่อสำเร็จจะเข้าหน้าจัดการหุ้นอัตโนมัติ</p>"
            "<a href='/' style='color:#B39CFF'>กลับหน้าหลัก</a></body></html>");
    } else {
        server.sendHeader("Location", "/", true);
        server.send(302, "text/plain", "");
    }
}

namespace WifiPortal {

void init() {
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
}

bool connectToWifi(const char* ssid, const char* pass, uint32_t timeoutMs) {
    if (!ssid || strlen(ssid) == 0) return false;

    if (gState.lock()) {
        gState.wifiConnecting = true;
        gState.wifiConnectFailed = false;
        strncpy(gState.wifiTryingSsid, ssid, sizeof(gState.wifiTryingSsid) - 1);
        gState.wifiTryingSsid[sizeof(gState.wifiTryingSsid) - 1] = '\0';
        snprintf(gState.statusText, sizeof(gState.statusText), "Connecting %s...", ssid);
        gState.uiDirtyStatus = true;
        gState.uiDirtyWifi = true;
        gState.unlock();
    }

    WiFi.mode(portalRunning ? WIFI_AP_STA : WIFI_STA);
    WiFi.disconnect(false);
    delay(100);
    WiFi.begin(ssid, pass ? pass : "");

    uint32_t start = millis();
    while (WiFi.status() != WL_CONNECTED && (millis() - start) < timeoutMs) {
        handlePortalLoop();
        delay(200);
    }

    bool ok = (WiFi.status() == WL_CONNECTED);
    if (gState.lock()) {
        gState.wifiConnecting = false;
        gState.wifiConnected = ok;
        gState.wifiConnectFailed = !ok;
        if (ok) {
            String ip = WiFi.localIP().toString();
            strncpy(gState.currentIp, ip.c_str(), sizeof(gState.currentIp) - 1);
            snprintf(gState.statusText, sizeof(gState.statusText), "Connected: %s", ip.c_str());
            gState.cfg.wifiSsid = ssid;
            gState.cfg.wifiPass = pass ? pass : "";
            gState.saveConfig();
            gState.reqRefreshAll = true;
        } else {
            strncpy(gState.currentIp, "0.0.0.0", sizeof(gState.currentIp) - 1);
            snprintf(gState.statusText, sizeof(gState.statusText), "Failed: %s", ssid);
        }
        gState.uiDirtyStatus = true;
        gState.uiDirtyWifi = true;
        gState.unlock();
    }
    // Keep AP running in WIFI_AP_STA mode so phones can access the 3-screen web app at http://192.168.4.1
    return ok;
}

bool connectSavedWifi(uint32_t timeoutMs) {
    String ssid, pass;
    if (gState.lock()) {
        ssid = gState.cfg.wifiSsid;
        pass = gState.cfg.wifiPass;
        gState.unlock();
    }
    if (ssid.length() == 0) return false;
    return connectToWifi(ssid.c_str(), pass.c_str(), timeoutMs);
}

void startSetupAP() {
    if (portalRunning) return;
    WiFi.mode(WIFI_AP_STA);
    IPAddress apIP(192, 168, 4, 1);
    IPAddress mask(255, 255, 255, 0);
    WiFi.softAPConfig(apIP, apIP, mask);
    int ch = WiFi.isConnected() ? WiFi.channel() : 1;
    if (ch < 1 || ch > 13) ch = 1;
    WiFi.softAP(AP_SETUP_SSID, AP_SETUP_PASS, ch);
    delay(150);

    dnsServer.setErrorReplyCode(DNSReplyCode::NoError);
    dnsServer.setTTL(60);
    dnsServer.start(53, "*", apIP);

    server.on("/", HTTP_GET, handleRoot);
    server.on("/add", HTTP_GET, handleAppRoute);
    server.on("/ai", HTTP_GET, handleAppRoute);
    server.on("/wifi", HTTP_GET, serveWifiSetupPage);
    server.on("/save", HTTP_POST, handleSave);

    server.on("/api/scan", HTTP_GET, handleApiScan);
    server.on("/api/status", HTTP_GET, handleApiStatus);
    server.on("/api/watchlist", HTTP_GET, handleApiWatchlistGet);
    server.on("/api/watchlist", HTTP_POST, handleApiWatchlistPost);
    server.on("/api/catalog", HTTP_GET, handleApiCatalog);
    server.on("/api/search-live", HTTP_GET, handleApiSearchLive);
    server.on("/api/ai-config", HTTP_GET, handleApiAiConfigGet);
    server.on("/api/ai-config", HTTP_POST, handleApiAiConfigPost);
    server.on("/api/ai-search", HTTP_POST, handleApiAiSearch);

    server.on("/generate_204", HTTP_GET, handleCaptiveRedirect);
    server.on("/gen_204", HTTP_GET, handleCaptiveRedirect);
    server.on("/hotspot-detect.html", HTTP_GET, handleCaptiveRedirect);
    server.on("/library/test/success.html", HTTP_GET, handleCaptiveRedirect);
    server.on("/success.txt", HTTP_GET, handleCaptiveRedirect);
    server.on("/connecttest.txt", HTTP_GET, handleCaptiveRedirect);
    server.on("/ncsi.txt", HTTP_GET, handleCaptiveRedirect);
    server.on("/redirect", HTTP_GET, handleCaptiveRedirect);
    server.on("/canonical.html", HTTP_GET, handleCaptiveRedirect);
    server.on("/fwlink", HTTP_GET, handleCaptiveRedirect);
    server.on("/mobile/status.php", HTTP_GET, handleCaptiveRedirect);
    server.on("/chat", HTTP_GET, handleCaptiveRedirect);
    server.onNotFound([]() {
        if (!isOwnPortalHost()) {
            handleCaptiveRedirect();
        } else {
            handleRoot();
        }
    });
    server.begin();

    portalRunning = true;
    if (gState.lock()) {
        gState.apModeActive = true;
        snprintf(gState.statusText, sizeof(gState.statusText), "AP: %s", AP_SETUP_SSID);
        gState.uiDirtyStatus = true;
        gState.unlock();
    }
    Serial.printf("[Portal] AP started: %s @ http://%s (ch=%d)\n", AP_SETUP_SSID, apIP.toString().c_str(), ch);
}

void stopSetupAP() {
    if (!portalRunning) return;
    server.stop();
    dnsServer.stop();
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
    portalRunning = false;
    if (gState.lock()) {
        gState.apModeActive = false;
        gState.uiDirtyStatus = true;
        gState.unlock();
    }
}

void handlePortalLoop() {
    if (!portalRunning) return;
    dnsServer.processNextRequest();
    if (!inHttpHandler) {
        inHttpHandler = true;
        server.handleClient();
        inHttpHandler = false;
    }
}

uint32_t lastHttpMs() {
    return sLastHttpMs;
}

void performScan() {
    if (gState.lock()) {
        gState.wifiScanning = true;
        gState.uiDirtyWifi = true;
        gState.unlock();
    }

    WiFi.scanDelete();
    WiFi.mode(portalRunning ? WIFI_AP_STA : WIFI_STA);

    if (!WiFi.isConnected()) {
        // Stop background STA reconnect attempts so esp_wifi_scan_start never returns ESP_ERR_WIFI_STATE
        WiFi.disconnect(false);
        delay(80);
    }

    int n = WIFI_SCAN_FAILED;
    for (int attempt = 0; attempt < 2; attempt++) {
        WiFi.scanDelete();
        int r = WiFi.scanNetworks(true, false);
        if (r == WIFI_SCAN_FAILED) {
            Serial.printf("[WiFi] Scan start failed (attempt %d), retrying...\n", attempt + 1);
            uint32_t waitStart = millis();
            while (millis() - waitStart < 300) {
                handlePortalLoop();
                delay(20);
            }
            continue;
        }
        uint32_t t0 = millis();
        while ((n = WiFi.scanComplete()) == WIFI_SCAN_RUNNING && (millis() - t0) < 8000) {
            handlePortalLoop();
            delay(25);
        }
        if (n >= 0) break;
    }
    Serial.printf("[WiFi] Scan done: n=%d\n", n);

    if (gState.lock()) {
        if (n >= 0) {
            gState.wifiListCount = 0;
            for (int i = 0; i < n; i++) {
                String s = WiFi.SSID(i);
                if (s.length() == 0) continue;
                int32_t rssi = WiFi.RSSI(i);
                bool sec = (WiFi.encryptionType(i) != WIFI_AUTH_OPEN);
                int dupIdx = -1;
                for (int k = 0; k < gState.wifiListCount; k++) {
                    if (s == gState.wifiList[k].ssid) { dupIdx = k; break; }
                }
                if (dupIdx >= 0) {
                    if (rssi > gState.wifiList[dupIdx].rssi) {
                        gState.wifiList[dupIdx].rssi = rssi;
                        gState.wifiList[dupIdx].secured = sec;
                    }
                    continue;
                }
                if (gState.wifiListCount < 12) {
                    WifiScanItem& it = gState.wifiList[gState.wifiListCount++];
                    strncpy(it.ssid, s.c_str(), sizeof(it.ssid) - 1);
                    it.ssid[sizeof(it.ssid) - 1] = '\0';
                    it.rssi = rssi;
                    it.secured = sec;
                }
            }
            // Sort strongest RSSI first
            for (int i = 0; i < gState.wifiListCount - 1; i++) {
                for (int j = i + 1; j < gState.wifiListCount; j++) {
                    if (gState.wifiList[j].rssi > gState.wifiList[i].rssi) {
                        WifiScanItem tmp = gState.wifiList[i];
                        gState.wifiList[i] = gState.wifiList[j];
                        gState.wifiList[j] = tmp;
                    }
                }
            }
        }
        gState.wifiScanning = false;
        gState.uiDirtyWifi = true;
        gState.unlock();
    }
    WiFi.scanDelete();
}

} // namespace WifiPortal
