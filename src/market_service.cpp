#include "market_service.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>

static String urlEncodeSymbol(const char* sym) {
    String out;
    while (*sym) {
        char c = *sym++;
        if (c == '=') out += "%3D";
        else if (c == '^') out += "%5E";
        else if (c == ' ') out += "%20";
        else out += c;
    }
    return out;
}

static void mapExchangeName(const char* raw, char* dst, size_t dstSize) {
    if (!raw || !raw[0]) return;
    if (strcmp(raw, "NMS") == 0 || strcmp(raw, "NGM") == 0 || strcmp(raw, "NCM") == 0) {
        strncpy(dst, "NASDAQ", dstSize - 1);
    } else if (strcmp(raw, "NYQ") == 0 || strcmp(raw, "PCX") == 0 || strcmp(raw, "BTS") == 0 || strcmp(raw, "ASE") == 0) {
        strncpy(dst, "NYSE", dstSize - 1);
    } else if (strcmp(raw, "SET") == 0 || strcmp(raw, "BKK") == 0) {
        strncpy(dst, "SET", dstSize - 1);
    } else if (strcmp(raw, "CCC") == 0) {
        strncpy(dst, "CRYPTO", dstSize - 1);
    } else {
        strncpy(dst, raw, dstSize - 1);
    }
    dst[dstSize - 1] = '\0';
}

static bool httpGetYahooFiltered(const String& url, const JsonDocument& filter, JsonDocument& outDoc) {
    if (WiFi.status() != WL_CONNECTED) return false;

    for (int attempt = 0; attempt < 2; attempt++) {
        WiFiClientSecure client;
        client.setInsecure();
        client.setHandshakeTimeout(10);
        client.setTimeout(8000);

        HTTPClient https;
        https.useHTTP10(true);
        https.setTimeout(8000);
        https.setReuse(false);
        https.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
        https.setUserAgent("Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36");

        if (!https.begin(client, url)) {
            Serial.println("[Market] https.begin failed");
            return false;
        }
        https.addHeader("Accept", "application/json");
        https.addHeader("Accept-Encoding", "identity");
        https.addHeader("Connection", "close");

        int code = https.GET();
        if (code != HTTP_CODE_OK) {
            Serial.printf("[Market] HTTP %d heap=%lu max=%lu for %s\n",
                          code, (unsigned long)ESP.getFreeHeap(), (unsigned long)ESP.getMaxAllocHeap(), url.c_str());
            https.end();
            return false;
        }

        WiFiClient* stream = https.getStreamPtr();
        stream->setTimeout(8000);
        int expectedLen = https.getSize();
        String payload;
        if (expectedLen > 0 && expectedLen < 32768) {
            payload.reserve(expectedLen + 1);
        }

        uint8_t buf[512];
        uint32_t tStart = millis();
        uint32_t lastDataMs = tStart;
        while ((millis() - tStart) < 8000) {
            int avail = stream->available();
            if (avail > 0) {
                int toRead = (avail > (int)sizeof(buf)) ? (int)sizeof(buf) : avail;
                if (expectedLen > 0) {
                    int rem = expectedLen - (int)payload.length();
                    if (rem <= 0) break;
                    if (toRead > rem) toRead = rem;
                }
                int r = stream->read(buf, toRead);
                if (r > 0) {
                    payload.concat((const char*)buf, (unsigned int)r);
                    lastDataMs = millis();
                    if (expectedLen > 0 && (int)payload.length() >= expectedLen) break;
                }
            } else {
                if (expectedLen > 0 && (int)payload.length() >= expectedLen) break;
                if (!https.connected() && stream->available() <= 0) break;
                if (expectedLen < 0 && payload.length() > 0 && (millis() - lastDataMs) > 1500) break;
                vTaskDelay(pdMS_TO_TICKS(5));
            }
        }
        https.end();

        outDoc.clear();
        DeserializationError err = deserializeJson(outDoc, payload, DeserializationOption::Filter(filter));
        if (!err) return true;

        Serial.printf("[Market] JSON err: %s (got=%u exp=%d attempt=%d)\n",
                      err.c_str(), (unsigned)payload.length(), expectedLen, attempt + 1);
        if (err != DeserializationError::IncompleteInput) return false;
        delay(150);
    }
    return false;
}

static bool fetchFinnhubFallback(const char* symbol, const String& apiKey, StockItem& out) {
    if (apiKey.length() < 6 || WiFi.status() != WL_CONNECTED) return false;

    WiFiClientSecure client;
    client.setInsecure();
    client.setHandshakeTimeout(10);
    client.setTimeout(7000);

    HTTPClient https;
    https.setTimeout(7000);
    String url = "https://finnhub.io/api/v1/quote?symbol=" + urlEncodeSymbol(symbol) + "&token=" + apiKey;
    if (!https.begin(client, url)) return false;

    int code = https.GET();
    if (code != HTTP_CODE_OK) {
        https.end();
        return false;
    }

    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, https.getStream());
    https.end();
    if (err) return false;

    float c = doc["c"] | 0.0f;
    if (c <= 0.0f) return false;

    out.price     = c;
    out.change    = doc["d"] | 0.0f;
    out.changePct = doc["dp"] | 0.0f;
    out.high      = doc["h"] | c;
    out.low       = doc["l"] | c;
    out.open      = doc["o"] | c;
    out.prevClose = doc["pc"] | c;
    out.valid     = true;
    out.lastUpdatedMs = millis();

    if (out.sparkCount < SPARKLINE_POINTS) {
        out.sparkline[out.sparkCount++] = c;
    } else {
        memmove(&out.sparkline[0], &out.sparkline[1], sizeof(float) * (SPARKLINE_POINTS - 1));
        out.sparkline[SPARKLINE_POINTS - 1] = c;
    }
    return true;
}

static void resampleClosesWithTs(JsonArray closes, JsonArray tsArr, JsonArray volArr,
                                 float* dstPts, uint32_t* dstTs, uint8_t* dstVol,
                                 uint8_t maxPts, uint8_t& outCount) {
    static float rawPts[256];
    static uint32_t rawTs[256];
    static uint32_t rawVol[256];
    static uint32_t tmpVol[64];
    int n = 0;
    size_t i = 0;
    bool hasTs = !tsArr.isNull();
    bool hasVol = !volArr.isNull();
    for (JsonVariant v : closes) {
        if (!v.isNull() && n < 256) {
            float val = v.as<float>();
            if (val > 0.0f) {
                rawPts[n] = val;
                rawTs[n] = (hasTs && i < tsArr.size() && !tsArr[i].isNull()) ? tsArr[i].as<uint32_t>() : 0U;
                rawVol[n] = (hasVol && i < volArr.size() && !volArr[i].isNull()) ? volArr[i].as<uint32_t>() : 0U;
                n++;
            }
        }
        i++;
    }

    if (n == 0) {
        outCount = 0;
        return;
    }

    // Median outlier filter to drop glitch ticks (e.g., 58,000 -> 10,000 spikes)
    if (n >= 5) {
        static float sorted[256];
        for (int k = 0; k < n; k++) sorted[k] = rawPts[k];
        for (int k = 1; k < n; k++) {
            float key = sorted[k];
            int j = k - 1;
            while (j >= 0 && sorted[j] > key) {
                sorted[j + 1] = sorted[j];
                j--;
            }
            sorted[j + 1] = key;
        }
        float median = (n & 1) ? sorted[n / 2] : 0.5f * (sorted[n / 2 - 1] + sorted[n / 2]);
        if (median > 0.0f) {
            bool isShortRange = hasTs && rawTs[n - 1] > rawTs[0] && (rawTs[n - 1] - rawTs[0]) <= 172800UL;
            float lo = median * (isShortRange ? 0.85f : 0.65f);
            float hi = median * (isShortRange ? 1.15f : 1.55f);
            int kept = 0;
            for (int k = 0; k < n; k++) {
                if (rawPts[k] >= lo && rawPts[k] <= hi) {
                    rawPts[kept] = rawPts[k];
                    rawTs[kept]  = rawTs[k];
                    rawVol[kept] = rawVol[k];
                    kept++;
                }
            }
            if (kept >= 2) {
                if (kept != n) {
                    Serial.printf("[Market] Filtered %d outlier tick(s) (median=%.2f)\n", n - kept, median);
                }
                n = kept;
            }
        }
    }

    if (n <= maxPts) {
        for (int k = 0; k < n; k++) {
            dstPts[k] = rawPts[k];
            if (dstTs) dstTs[k] = rawTs[k];
            if (dstVol && k < 64) tmpVol[k] = rawVol[k];
        }
        outCount = (uint8_t)n;
    } else {
        for (int k = 0; k < maxPts; k++) {
            int srcIdx = (k * (n - 1)) / (maxPts - 1);
            dstPts[k] = rawPts[srcIdx];
            if (dstTs) dstTs[k] = rawTs[srcIdx];
            if (dstVol && k < 64) {
                int bStart = (k * n) / maxPts;
                int bEnd = ((k + 1) * n) / maxPts - 1;
                if (bEnd < bStart) bEnd = bStart;
                if (bEnd >= n) bEnd = n - 1;
                uint32_t mv = 0;
                for (int j = bStart; j <= bEnd; j++) {
                    if (rawVol[j] > mv) mv = rawVol[j];
                }
                tmpVol[k] = mv;
            }
        }
        outCount = maxPts;
    }

    if (dstVol) {
        uint32_t maxV = 0;
        for (int k = 0; k < outCount && k < 64; k++) {
            if (tmpVol[k] > maxV) maxV = tmpVol[k];
        }
        for (int k = 0; k < outCount && k < 64; k++) {
            if (maxV == 0 || tmpVol[k] == 0) {
                dstVol[k] = 0;
            } else {
                uint32_t norm = (uint32_t)(((uint64_t)tmpVol[k] * 100ULL) / maxV);
                if (norm < 8) norm = 8;
                if (norm > 100) norm = 100;
                dstVol[k] = (uint8_t)norm;
            }
        }
    }
}

static void resampleCloses(JsonArray closes, float* dst, uint8_t maxPts, uint8_t& outCount) {
    resampleClosesWithTs(closes, JsonArray(), JsonArray(), dst, nullptr, nullptr, maxPts, outCount);
}

static bool isThaiGoldSymbol(const char* sym) {
    return sym && strcasecmp(sym, "MTS-GOLD") == 0;
}

struct MtsGoldQuote {
    float ask;
    float bid;
    float dayChange;
    uint32_t fetchedMs;
    bool valid;
};

static MtsGoldQuote sMtsCache = {0.0f, 0.0f, 0.0f, 0U, false};

static float parseCommaFloat(const char* s) {
    if (!s) return 0.0f;
    char buf[32];
    size_t j = 0;
    for (size_t i = 0; s[i] && j < sizeof(buf) - 1; i++) {
        char c = s[i];
        if ((c >= '0' && c <= '9') || c == '.' || c == '-') {
            buf[j++] = c;
        }
    }
    buf[j] = '\0';
    return j > 0 ? strtof(buf, nullptr) : 0.0f;
}

static bool fetchMtsGoldLive(MtsGoldQuote& out, bool forceFresh) {
    if (!forceFresh && sMtsCache.valid && (millis() - sMtsCache.fetchedMs) < 10000UL) {
        out = sMtsCache;
        return true;
    }

    // Primary: official real-time MTS Gold JSON API
    {
        JsonDocument filter;
        filter["items"][0]["id"] = true;
        filter["items"][0]["bid"] = true;
        filter["items"][0]["ask"] = true;
        filter["items"][0]["dayChange"] = true;

        JsonDocument doc;
        if (httpGetYahooFiltered("https://www.mtsgold.co.th/api/gold-price", filter, doc)) {
            JsonArray items = doc["items"];
            float mtsBid = 0.0f, mtsAsk = 0.0f, mtsChg = 0.0f;
            float gtaBid = 0.0f, gtaAsk = 0.0f, gtaChg = 0.0f;
            for (JsonObject it : items) {
                const char* id = it["id"] | "";
                if (strcmp(id, "mts965") == 0) {
                    mtsBid = it["bid"] | 0.0f;
                    mtsAsk = it["ask"] | 0.0f;
                    mtsChg = it["dayChange"] | 0.0f;
                } else if (strcmp(id, "gta965") == 0) {
                    gtaBid = it["bid"] | 0.0f;
                    gtaAsk = it["ask"] | 0.0f;
                    gtaChg = it["dayChange"] | 0.0f;
                }
            }
            float ask = (mtsAsk > 10000.0f && mtsAsk < 200000.0f) ? mtsAsk : gtaAsk;
            float bid = (mtsAsk > 10000.0f && mtsAsk < 200000.0f) ? mtsBid : gtaBid;
            float chg = (mtsAsk > 10000.0f && mtsAsk < 200000.0f) ? mtsChg : gtaChg;
            if (ask > 10000.0f && ask < 200000.0f) {
                out.ask = ask;
                out.bid = (bid > 10000.0f && bid < 200000.0f) ? bid : ask;
                out.dayChange = (fabsf(chg) < ask * 0.25f) ? chg : 0.0f;
                out.fetchedMs = millis();
                out.valid = true;
                sMtsCache = out;
                Serial.printf("[MTS] live 96.5%%: ask=%.0f bid=%.0f chg=%+.0f\n",
                              out.ask, out.bid, out.dayChange);
                return true;
            }
        }
    }

    // Secondary fallback: Thai Gold API (GTA gold_bar)
    {
        JsonDocument filter;
        filter["response"]["price"]["gold_bar"]["buy"] = true;
        filter["response"]["price"]["gold_bar"]["sell"] = true;

        JsonDocument doc;
        if (httpGetYahooFiltered("https://api.chnwt.dev/thai-gold-api/latest", filter, doc)) {
            const char* sellStr = doc["response"]["price"]["gold_bar"]["sell"] | "";
            const char* buyStr  = doc["response"]["price"]["gold_bar"]["buy"] | "";
            float ask = parseCommaFloat(sellStr);
            float bid = parseCommaFloat(buyStr);
            if (ask > 10000.0f && ask < 200000.0f) {
                out.ask = ask;
                out.bid = (bid > 10000.0f && bid < 200000.0f) ? bid : ask;
                out.dayChange = 0.0f;
                out.fetchedMs = millis();
                out.valid = true;
                sMtsCache = out;
                Serial.printf("[MTS] fallback chnwt: ask=%.0f bid=%.0f\n", out.ask, out.bid);
                return true;
            }
        }
    }

    out.valid = false;
    return false;
}

static void applyThaiGoldMeta(StockItem& out) {
    out.hasExtPrice = false;
    out.extChangePct = 0.0f;
    strncpy(out.currency, "THB", sizeof(out.currency) - 1);
    out.currency[sizeof(out.currency) - 1] = '\0';
    strncpy(out.exchange, "MTS", sizeof(out.exchange) - 1);
    out.exchange[sizeof(out.exchange) - 1] = '\0';
    strncpy(out.name, "แม่ทองสุก 96.5%", sizeof(out.name) - 1);
    out.name[sizeof(out.name) - 1] = '\0';
}

static constexpr float THAI_GOLD_965_FACTOR = 0.472947f; // (15.244g / 31.1035g) * 0.965

namespace MarketService {
    bool fetchUsdThbRate(float& outRate);
}

static float getThaiGoldMultiplier() {
    float fx = 34.15f;
    bool loaded = false;
    if (gState.lock()) {
        fx = gState.usdThbRate;
        loaded = gState.fxLoaded;
        gState.unlock();
    }
    if (!loaded || fx < 20.0f || fx > 60.0f) {
        float liveFx = 0.0f;
        if (MarketService::fetchUsdThbRate(liveFx)) {
            fx = liveFx;
            if (gState.lock()) {
                gState.usdThbRate = fx;
                gState.fxLoaded = true;
                gState.unlock();
            }
        } else {
            fx = 34.15f;
        }
    }
    return fx * THAI_GOLD_965_FACTOR;
}

namespace MarketService {

bool fetchQuoteAndSparkline(const char* symbol, const String& finnhubKey, StockItem& out) {
    const bool thaiGold = isThaiGoldSymbol(symbol);
    MtsGoldQuote mts = {0.0f, 0.0f, 0.0f, 0U, false};
    if (thaiGold) {
        fetchMtsGoldLive(mts, true);
    }

    const char* querySym = thaiGold ? "GC=F" : symbol;
    String enc = urlEncodeSymbol(querySym);
    String url = "https://query1.finance.yahoo.com/v8/finance/chart/" + enc + "?range=1d&interval=15m&includePrePost=true";

    JsonDocument filter;
    filter["chart"]["result"][0]["meta"]["regularMarketPrice"] = true;
    filter["chart"]["result"][0]["meta"]["fulldayPrice"] = true;
    filter["chart"]["result"][0]["meta"]["hasPrePostMarketData"] = true;
    filter["chart"]["result"][0]["meta"]["chartPreviousClose"] = true;
    filter["chart"]["result"][0]["meta"]["previousClose"] = true;
    filter["chart"]["result"][0]["meta"]["regularMarketDayHigh"] = true;
    filter["chart"]["result"][0]["meta"]["regularMarketDayLow"] = true;
    filter["chart"]["result"][0]["meta"]["currency"] = true;
    filter["chart"]["result"][0]["meta"]["exchangeName"] = true;
    filter["chart"]["result"][0]["meta"]["shortName"] = true;
    filter["chart"]["result"][0]["indicators"]["quote"][0]["close"] = true;

    JsonDocument doc;
    bool yahooOk = httpGetYahooFiltered(url, filter, doc);
    JsonObject res = yahooOk ? doc["chart"]["result"][0] : JsonObject();

    // If MTS live quote succeeded, never let Yahoo failure/stale ticks corrupt MTS-GOLD price
    if (thaiGold && mts.valid) {
        float rawSpark[SPARKLINE_POINTS];
        uint8_t rawCnt = 0;
        if (!res.isNull()) {
            JsonArray closes = res["indicators"]["quote"][0]["close"];
            if (!closes.isNull()) {
                resampleCloses(closes, rawSpark, SPARKLINE_POINTS, rawCnt);
            }
        }

        out.price = mts.ask;
        out.change = mts.dayChange;
        out.prevClose = (mts.ask - mts.dayChange > 1000.0f) ? (mts.ask - mts.dayChange) : mts.ask;
        out.changePct = (out.prevClose > 0.0001f) ? ((out.price - out.prevClose) / out.prevClose) * 100.0f : 0.0f;
        out.extPrice = mts.bid;

        if (rawCnt >= 2 && rawSpark[rawCnt - 1] > 1.0f) {
            float scale = mts.ask / rawSpark[rawCnt - 1];
            float mn = rawSpark[0] * scale;
            float mx = mn;
            for (uint8_t i = 0; i < rawCnt; i++) {
                float v = (i == rawCnt - 1) ? mts.ask : (rawSpark[i] * scale);
                out.sparkline[i] = v;
                if (v < mn) mn = v;
                if (v > mx) mx = v;
            }
            out.sparkCount = rawCnt;
            out.open = out.sparkline[0];
            out.low = mn;
            out.high = mx;
        } else {
            if (out.sparkCount >= 2 && out.sparkline[0] > 10000.0f && out.sparkline[0] < 200000.0f) {
                out.sparkline[out.sparkCount - 1] = mts.ask;
            } else {
                out.sparkCount = 0;
            }
            out.open = out.prevClose;
            out.high = mts.ask;
            out.low = mts.ask;
        }

        applyThaiGoldMeta(out);
        out.valid = true;
        out.lastUpdatedMs = millis();
        Serial.printf("[Market] %s = %.2f %s (%+.2f%%) bid=%.0f pts=%u\n",
                      symbol, out.price, out.currency, out.changePct, out.extPrice, out.sparkCount);
        return true;
    }

    if (!yahooOk || res.isNull()) {
        if (yahooOk) {
            Serial.printf("[Market] Empty/invalid result for %s\n", symbol);
        }
        return fetchFinnhubFallback(querySym, finnhubKey, out);
    }

    JsonObject meta = res["meta"];
    float price = meta["regularMarketPrice"] | 0.0f;
    float prev  = meta["chartPreviousClose"] | (meta["previousClose"] | price);
    if (price <= 0.0f) {
        Serial.printf("[Market] Empty/invalid price for %s\n", symbol);
        return fetchFinnhubFallback(querySym, finnhubKey, out);
    }

    out.price     = price;
    out.prevClose = prev;
    out.change    = price - prev;
    out.changePct = (prev > 0.0001f) ? ((price - prev) / prev) * 100.0f : 0.0f;
    out.high      = meta["regularMarketDayHigh"] | price;
    out.low       = meta["regularMarketDayLow"] | price;

    bool hasPrePost = meta["hasPrePostMarketData"] | false;
    float fullPrice = meta["fulldayPrice"] | 0.0f;
    if (!thaiGold && hasPrePost && fullPrice > 0.0f && fabsf(fullPrice - price) > 0.004f) {
        out.extPrice = fullPrice;
        out.extChangePct = (price > 0.0001f) ? ((fullPrice - price) / price) * 100.0f : 0.0f;
        out.hasExtPrice = true;
    } else {
        out.extPrice = 0.0f;
        out.extChangePct = 0.0f;
        out.hasExtPrice = false;
    }

    const char* cur = meta["currency"] | "";
    if (cur[0]) {
        strncpy(out.currency, cur, sizeof(out.currency) - 1);
        out.currency[sizeof(out.currency) - 1] = '\0';
    }
    const char* exch = meta["exchangeName"] | "";
    if (exch[0]) {
        mapExchangeName(exch, out.exchange, sizeof(out.exchange));
    }
    const char* sname = meta["shortName"] | "";
    if (sname[0]) {
        strncpy(out.name, sname, sizeof(out.name) - 1);
        out.name[sizeof(out.name) - 1] = '\0';
    }

    float rawSpark[SPARKLINE_POINTS];
    uint8_t rawCnt = 0;
    JsonArray closes = res["indicators"]["quote"][0]["close"];
    if (!closes.isNull()) {
        resampleCloses(closes, rawSpark, SPARKLINE_POINTS, rawCnt);
        if (rawCnt > 0) {
            for (uint8_t i = 0; i < rawCnt; i++) {
                out.sparkline[i] = rawSpark[i];
            }
            out.sparkCount = rawCnt;
            out.open = out.sparkline[0];
        }
    }
    if (out.open <= 0.0f) out.open = prev;

    if (thaiGold) {
        float mul = getThaiGoldMultiplier();
        out.price     *= mul;
        out.prevClose *= mul;
        out.change    *= mul;
        out.high      *= mul;
        out.low       *= mul;
        out.open      *= mul;
        out.extPrice   = 0.0f;
        // Scale sparkline ONLY when freshly fetched (avoids double-multiplication on stale data)
        if (rawCnt > 0) {
            for (uint8_t i = 0; i < rawCnt; i++) {
                out.sparkline[i] = rawSpark[i] * mul;
            }
        }
        applyThaiGoldMeta(out);
    }

    out.valid = true;
    out.lastUpdatedMs = millis();
    if (out.hasExtPrice) {
        Serial.printf("[Market] %s = %.2f %s (%+.2f%%) ext=%.2f (%+.2f%%) pts=%u\n",
                      symbol, out.price, out.currency, out.changePct,
                      out.extPrice, out.extChangePct, out.sparkCount);
    } else {
        Serial.printf("[Market] %s = %.2f %s (%+.2f%%) pts=%u\n",
                      symbol, out.price, out.currency, out.changePct, out.sparkCount);
    }
    return true;
}

bool fetchLiveQuoteFast(const char* symbol, StockItem& out) {
    if (!symbol || !symbol[0]) return false;
    const bool thaiGold = isThaiGoldSymbol(symbol);
    if (thaiGold) {
        MtsGoldQuote mts = {0.0f, 0.0f, 0.0f, 0U, false};
        if (fetchMtsGoldLive(mts, true)) {
            out.price = mts.ask;
            out.change = mts.dayChange;
            out.prevClose = (mts.ask - mts.dayChange > 1000.0f) ? (mts.ask - mts.dayChange) : mts.ask;
            out.changePct = (out.prevClose > 0.0001f) ? ((out.price - out.prevClose) / out.prevClose) * 100.0f : 0.0f;
            out.extPrice = mts.bid;
            if (out.high < 10000.0f || out.high > 200000.0f) out.high = mts.ask;
            if (out.low < 10000.0f || out.low > 200000.0f) out.low = mts.ask;
            if (mts.ask > out.high) out.high = mts.ask;
            if (mts.ask < out.low) out.low = mts.ask;
            if (out.sparkCount >= 2 && out.sparkline[0] > 10000.0f && out.sparkline[0] < 200000.0f) {
                out.sparkline[out.sparkCount - 1] = mts.ask;
            }
            applyThaiGoldMeta(out);
            out.valid = true;
            out.lastUpdatedMs = millis();
            return true;
        }
    }

    const char* querySym = thaiGold ? "GC=F" : symbol;
    String enc = urlEncodeSymbol(querySym);
    String url = "https://query1.finance.yahoo.com/v8/finance/chart/" + enc + "?range=1d&interval=15m&includePrePost=true";

    JsonDocument filter;
    filter["chart"]["result"][0]["meta"]["regularMarketPrice"] = true;
    filter["chart"]["result"][0]["meta"]["fulldayPrice"] = true;
    filter["chart"]["result"][0]["meta"]["hasPrePostMarketData"] = true;
    filter["chart"]["result"][0]["meta"]["chartPreviousClose"] = true;
    filter["chart"]["result"][0]["meta"]["previousClose"] = true;
    filter["chart"]["result"][0]["meta"]["regularMarketDayHigh"] = true;
    filter["chart"]["result"][0]["meta"]["regularMarketDayLow"] = true;

    JsonDocument doc;
    if (!httpGetYahooFiltered(url, filter, doc)) {
        return false;
    }

    JsonObject meta = doc["chart"]["result"][0]["meta"];
    if (meta.isNull()) return false;

    float price = meta["regularMarketPrice"] | 0.0f;
    if (price <= 0.0f) return false;
    float prev = meta["chartPreviousClose"] | (meta["previousClose"] | price);

    out.price     = price;
    out.prevClose = prev;
    out.change    = price - prev;
    out.changePct = (prev > 0.0001f) ? ((price - prev) / prev) * 100.0f : 0.0f;
    out.high      = meta["regularMarketDayHigh"] | price;
    out.low       = meta["regularMarketDayLow"] | price;

    bool hasPrePost = meta["hasPrePostMarketData"] | false;
    float fullPrice = meta["fulldayPrice"] | 0.0f;
    if (!thaiGold && hasPrePost && fullPrice > 0.0f && fabsf(fullPrice - price) > 0.004f) {
        out.extPrice = fullPrice;
        out.extChangePct = (price > 0.0001f) ? ((fullPrice - price) / price) * 100.0f : 0.0f;
        out.hasExtPrice = true;
    } else {
        out.extPrice = 0.0f;
        out.extChangePct = 0.0f;
        out.hasExtPrice = false;
    }

    if (thaiGold) {
        float mul = getThaiGoldMultiplier();
        out.price     *= mul;
        out.prevClose *= mul;
        out.change    *= mul;
        out.high      *= mul;
        out.low       *= mul;
        out.extPrice   = 0.0f;
        applyThaiGoldMeta(out);
    }

    if (out.sparkCount >= 2 && (!thaiGold || (out.sparkline[0] > 10000.0f && out.sparkline[0] < 200000.0f))) {
        out.sparkline[out.sparkCount - 1] = out.price;
    }
    out.valid = true;
    out.lastUpdatedMs = millis();
    return true;
}

static bool fetchYahooDetailUrl(const String& url, const char* symbol, int tfIndex, DetailChartData& out) {
    JsonDocument filter;
    filter["chart"]["result"][0]["meta"]["regularMarketPrice"] = true;
    filter["chart"]["result"][0]["meta"]["chartPreviousClose"] = true;
    filter["chart"]["result"][0]["timestamp"] = true;
    filter["chart"]["result"][0]["indicators"]["quote"][0]["close"] = true;
    filter["chart"]["result"][0]["indicators"]["quote"][0]["volume"] = true;

    JsonDocument doc;
    if (!httpGetYahooFiltered(url, filter, doc)) {
        return false;
    }

    JsonObject res = doc["chart"]["result"][0];
    if (res.isNull()) {
        Serial.printf("[Chart] Empty/invalid result for %s tf=%d\n", symbol, tfIndex);
        return false;
    }

    JsonArray closes = res["indicators"]["quote"][0]["close"];
    if (closes.isNull()) {
        Serial.printf("[Chart] Missing closes for %s tf=%d\n", symbol, tfIndex);
        return false;
    }
    JsonArray tsArr = res["timestamp"];
    JsonArray volArr = res["indicators"]["quote"][0]["volume"];

    uint8_t cnt = 0;
    resampleClosesWithTs(closes, tsArr, volArr, out.points, out.timestamps, out.volumes, DETAIL_CHART_POINTS, cnt);
    if (cnt < 2) {
        Serial.printf("[Chart] Too few points (%u) for %s tf=%d\n", cnt, symbol, tfIndex);
        return false;
    }

    float mn = out.points[0], mx = out.points[0];
    for (uint8_t i = 1; i < cnt; i++) {
        if (out.points[i] < mn) mn = out.points[i];
        if (out.points[i] > mx) mx = out.points[i];
    }

    float base = res["meta"]["chartPreviousClose"] | out.points[0];
    if (tfIndex > 0) base = out.points[0];
    float last = out.points[cnt - 1];

    strncpy(out.symbol, symbol, sizeof(out.symbol) - 1);
    out.symbol[sizeof(out.symbol) - 1] = '\0';
    out.tfIndex = tfIndex;
    out.count = cnt;
    out.minVal = mn;
    out.maxVal = mx;
    out.basePrice = (base > 0.0001f) ? base : out.points[0];
    out.tfChangePct = (out.basePrice > 0.0001f) ? ((last - out.basePrice) / out.basePrice) * 100.0f : 0.0f;
    out.loading = false;
    out.ready = true;
    Serial.printf("[Chart] %s tf=%d pts=%u (%+.2f%%) ts=%lu..%lu\n",
                  symbol, tfIndex, cnt, out.tfChangePct,
                  (unsigned long)out.timestamps[0],
                  (unsigned long)out.timestamps[cnt - 1]);
    return true;
}

bool fetchDetailChart(const char* symbol, int tfIndex, DetailChartData& out) {
    static const char* RANGES[]    = {"1d",  "1mo", "6mo", "ytd", "1y",  "5y"};
    static const char* INTERVALS[] = {"15m", "1d",  "1wk", "1wk", "1wk", "1mo"};

    if (tfIndex < 0 || tfIndex > 5) tfIndex = 0;
    const bool thaiGold = isThaiGoldSymbol(symbol);
    const char* querySym = thaiGold ? "GC=F" : symbol;
    String enc = urlEncodeSymbol(querySym);
    String url = "https://query1.finance.yahoo.com/v8/finance/chart/" + enc +
                 "?range=" + RANGES[tfIndex] + "&interval=" + INTERVALS[tfIndex];
    if (tfIndex == 0) {
        url += "&includePrePost=true";
    }

    bool ok = fetchYahooDetailUrl(url, symbol, tfIndex, out);

    // Fallback for 1D when market is closed/holiday and returns < 2 intraday bars
    if (!ok && tfIndex == 0) {
        String fbUrl = "https://query1.finance.yahoo.com/v8/finance/chart/" + enc +
                       "?range=5d&interval=1h&includePrePost=true";
        Serial.printf("[Chart] Retrying 1D fallback for %s (5d/1h)\n", symbol);
        ok = fetchYahooDetailUrl(fbUrl, symbol, tfIndex, out);
    }

    if (ok && thaiGold) {
        MtsGoldQuote mts = {0.0f, 0.0f, 0.0f, 0U, false};
        fetchMtsGoldLive(mts, false);
        float lastRaw = (out.count > 0) ? out.points[out.count - 1] : 0.0f;
        float mul = (mts.valid && lastRaw > 1.0f) ? (mts.ask / lastRaw) : getThaiGoldMultiplier();
        for (uint8_t i = 0; i < out.count; i++) {
            out.points[i] *= mul;
        }
        out.minVal *= mul;
        out.maxVal *= mul;
        out.basePrice *= mul;

        if (tfIndex == 0 && mts.valid && out.count >= 2) {
            out.points[out.count - 1] = mts.ask;
            float mn = out.points[0], mx = out.points[0];
            for (uint8_t i = 1; i < out.count; i++) {
                if (out.points[i] < mn) mn = out.points[i];
                if (out.points[i] > mx) mx = out.points[i];
            }
            out.minVal = mn;
            out.maxVal = mx;
            out.basePrice = (mts.ask - mts.dayChange > 1000.0f) ? (mts.ask - mts.dayChange) : out.points[0];
            out.tfChangePct = (out.basePrice > 0.0001f) ? ((mts.ask - out.basePrice) / out.basePrice) * 100.0f : 0.0f;
        }

        Serial.printf("[Chart] MTS-GOLD calibrated (mts=%d mul=%.4f) range=%.0f..%.0f chg=%+.2f%%\n",
                      mts.valid ? 1 : 0, mul, out.minVal, out.maxVal, out.tfChangePct);
    }
    return ok;
}

bool fetchUsdThbRate(float& outRate) {
    String url = "https://query1.finance.yahoo.com/v8/finance/chart/USDTHB%3DX?range=1d&interval=1d";
    JsonDocument filter;
    filter["chart"]["result"][0]["meta"]["regularMarketPrice"] = true;

    JsonDocument doc;
    if (!httpGetYahooFiltered(url, filter, doc)) return false;

    float r = doc["chart"]["result"][0]["meta"]["regularMarketPrice"] | 0.0f;
    if (r > 20.0f && r < 60.0f) {
        outRate = r;
        Serial.printf("[FX] USD/THB = %.2f\n", outRate);
        return true;
    }
    return false;
}

static void jsonAppendEscaped(String& out, const char* s) {
    if (!s) return;
    while (*s) {
        unsigned char c = (unsigned char)*s++;
        if (c == '"') out += "\\\"";
        else if (c == '\\') out += "\\\\";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else if (c == '\t') out += "\\t";
        else if (c >= 0x20) out += (char)c;
    }
}

static void utf8SafeCopy(char* dst, const char* src, size_t dstSize) {
    if (!dst || dstSize == 0) return;
    if (!src) { dst[0] = '\0'; return; }
    size_t maxBytes = dstSize - 1;
    size_t i = 0;
    while (src[i] && i < maxBytes) {
        unsigned char c = (unsigned char)src[i];
        size_t charLen = 1;
        if ((c & 0xE0) == 0xC0) charLen = 2;
        else if ((c & 0xF0) == 0xE0) charLen = 3;
        else if ((c & 0xF8) == 0xF0) charLen = 4;
        if (i + charLen > maxBytes) break;
        for (size_t k = 0; k < charLen && src[i + k]; k++) {
            dst[i + k] = src[i + k];
        }
        i += charLen;
    }
    dst[i] = '\0';
}

static void pushUniqueAiResult(AiSearchResult* out, int maxResults, int& outCount,
                               const char* ticker, const char* name,
                               const char* market, const char* reason) {
    if (!ticker || !ticker[0] || outCount >= maxResults) return;
    char upper[20];
    size_t len = strlen(ticker);
    while (len > 0 && (ticker[len - 1] == ' ' || ticker[len - 1] == '\t')) len--;
    size_t start = 0;
    while (start < len && (ticker[start] == ' ' || ticker[start] == '\t')) start++;
    size_t n = len - start;
    if (n == 0) return;
    if (n >= sizeof(upper)) n = sizeof(upper) - 1;
    for (size_t i = 0; i < n; i++) upper[i] = (char)toupper((unsigned char)ticker[start + i]);
    upper[n] = '\0';

    for (int i = 0; i < outCount; i++) {
        if (strcasecmp(out[i].ticker, upper) == 0) return;
    }

    AiSearchResult& r = out[outCount++];
    memset(&r, 0, sizeof(r));
    strncpy(r.ticker, upper, sizeof(r.ticker) - 1);
    utf8SafeCopy(r.name, (name && name[0]) ? name : upper, sizeof(r.name));
    if (market && market[0]) {
        strncpy(r.market, market, sizeof(r.market) - 1);
    } else if (strcmp(upper, "MTS-GOLD") == 0) {
        strncpy(r.market, "MTS", sizeof(r.market) - 1);
    } else if (strstr(upper, ".BK")) {
        strncpy(r.market, "SET", sizeof(r.market) - 1);
    } else if (strcmp(upper, "GC=F") == 0) {
        strncpy(r.market, "COMEX", sizeof(r.market) - 1);
    } else if (strstr(upper, "-USD")) {
        strncpy(r.market, "CRYPTO", sizeof(r.market) - 1);
    } else {
        strncpy(r.market, "US", sizeof(r.market) - 1);
    }
    utf8SafeCopy(r.reason, (reason && reason[0]) ? reason : "แนะนำโดย AI Inference", sizeof(r.reason));
}

static void addCatalogPresetIfFound(const char* sym, const char* reason,
                                    AiSearchResult* out, int maxResults, int& outCount) {
    for (int i = 0; i < SEARCH_CATALOG_COUNT; i++) {
        if (strcasecmp(SEARCH_CATALOG[i].symbol, sym) == 0) {
            pushUniqueAiResult(out, maxResults, outCount,
                               SEARCH_CATALOG[i].symbol,
                               SEARCH_CATALOG[i].name,
                               SEARCH_CATALOG[i].market,
                               reason);
            return;
        }
    }
}

bool searchYahooSymbols(const char* query, AiSearchResult* out, int maxResults, int& outCount) {
    outCount = 0;
    if (!query || !query[0] || !out || maxResults <= 0) return false;
    if (!WiFi.isConnected()) return false;

    String enc;
    const char* p = query;
    while (*p) {
        unsigned char c = (unsigned char)*p++;
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            enc += (char)c;
        } else {
            char hx[4];
            snprintf(hx, sizeof(hx), "%%%02X", c);
            enc += hx;
        }
    }

    String url = "https://query1.finance.yahoo.com/v1/finance/search?q=" + enc + "&quotesCount=8&newsCount=0";
    JsonDocument filter;
    filter["quotes"][0]["symbol"] = true;
    filter["quotes"][0]["shortname"] = true;
    filter["quotes"][0]["longname"] = true;
    filter["quotes"][0]["exchDisp"] = true;
    filter["quotes"][0]["quoteType"] = true;

    JsonDocument doc;
    if (!httpGetYahooFiltered(url, filter, doc)) return false;

    JsonArray quotes = doc["quotes"];
    if (quotes.isNull()) return false;

    for (JsonObject q : quotes) {
        if (outCount >= maxResults) break;
        const char* sym = q["symbol"] | "";
        if (!sym[0]) continue;
        const char* qt = q["quoteType"] | "";
        if (strcasecmp(qt, "OPTION") == 0) continue;
        const char* nm = q["shortname"] | (q["longname"] | sym);
        const char* ex = q["exchDisp"] | qt;
        char exMapped[12] = "";
        if (ex[0]) mapExchangeName(ex, exMapped, sizeof(exMapped));

        const char* kindTxt = "หุ้นสามัญ";
        if (strcasecmp(sym, "MTS-GOLD") == 0) {
            kindTxt = "ทองคำไทย";
        } else if (strcasecmp(sym, "GC=F") == 0) {
            kindTxt = "ทองคำโลก";
        } else if (strcasecmp(qt, "FUTURE") == 0) {
            kindTxt = "ฟิวเจอร์ส";
        } else if (strcasecmp(qt, "ETF") == 0 || strcasecmp(qt, "MUTUALFUND") == 0) {
            kindTxt = "กองทุน ETF";
        } else if (strcasecmp(qt, "CRYPTOCURRENCY") == 0 || strstr(sym, "-USD") != nullptr) {
            kindTxt = "คริปโต";
        } else if (strstr(sym, ".BK") != nullptr || strcasecmp(exMapped, "SET") == 0) {
            kindTxt = "หุ้นไทย";
        }
        pushUniqueAiResult(out, maxResults, outCount, sym, nm, exMapped, kindTxt);
    }
    Serial.printf("[Search] Yahoo q='%s' -> %d results\n", query, outCount);
    return (outCount > 0);
}

static bool runFallbackKeywordSearch(const String& prompt, AiSearchResult* out, int maxResults, int& outCount) {
    outCount = 0;
    String lower = prompt;
    lower.trim();
    lower.toLowerCase();

    if (lower.length() == 0) {
        addCatalogPresetIfFound("NVDA", "หุ้น AI ยอดนิยม", out, maxResults, outCount);
        addCatalogPresetIfFound("SGOV", "ETF พันธบัตรความเสี่ยงต่ำ", out, maxResults, outCount);
        addCatalogPresetIfFound("MTS-GOLD", "ทองคำแท่งไทย 96.5%", out, maxResults, outCount);
        return outCount > 0;
    }

    if (lower.indexOf("ทอง") >= 0 || lower.indexOf("gold") >= 0 || lower.indexOf("แม่ทองสุก") >= 0 || lower.indexOf("mts") >= 0) {
        addCatalogPresetIfFound("MTS-GOLD", "ทองคำแท่งไทย 96.5% (บาท/บาททอง)", out, maxResults, outCount);
        addCatalogPresetIfFound("GC=F", "สัญญาซื้อขายทองคำโลก COMEX", out, maxResults, outCount);
        addCatalogPresetIfFound("GLD", "กองทุน ETF ทองคำยอดนิยม", out, maxResults, outCount);
        addCatalogPresetIfFound("IAU", "กองทุน ETF ทองคำค่าธรรมเนียมต่ำ", out, maxResults, outCount);
        addCatalogPresetIfFound("GDX", "ETF รวมหุ้นเหมืองทองคำ", out, maxResults, outCount);
    }
    if (lower.indexOf("ai") >= 0 || lower.indexOf("ชิป") >= 0 || lower.indexOf("chip") >= 0 ||
        lower.indexOf("gpu") >= 0 || lower.indexOf("เทค") >= 0 || lower.indexOf("tech") >= 0) {
        addCatalogPresetIfFound("NVDA", "ผู้นำชิป AI และ Data Center", out, maxResults, outCount);
        addCatalogPresetIfFound("TSM", "ผู้ผลิตชิปขั้นสูงอันดับ 1 ของโลก", out, maxResults, outCount);
        addCatalogPresetIfFound("MSFT", "ผู้นำ AI Cloud และ Azure", out, maxResults, outCount);
        addCatalogPresetIfFound("GOOGL", "ผู้นำ AI Search และ Cloud", out, maxResults, outCount);
        addCatalogPresetIfFound("AMZN", "คลาวด์ AWS และ AI Infrastructure", out, maxResults, outCount);
    }
    if (lower.indexOf("ปันผล") >= 0 || lower.indexOf("etf") >= 0 || lower.indexOf("พันธบัตร") >= 0 ||
        lower.indexOf("ปลอดภัย") >= 0 || lower.indexOf("bond") >= 0 || lower.indexOf("div") >= 0) {
        addCatalogPresetIfFound("SGOV", "ETF พันธบัตรสหรัฐฯ 0-3 เดือน", out, maxResults, outCount);
        addCatalogPresetIfFound("SCHD", "ETF หุ้นปันผลสหรัฐฯ คุณภาพ", out, maxResults, outCount);
        addCatalogPresetIfFound("VOO", "ETF ดัชนี S&P 500 ค่าธรรมเนียมต่ำ", out, maxResults, outCount);
        addCatalogPresetIfFound("SPY", "ETF ดัชนี S&P 500 สภาพคล่องสูง", out, maxResults, outCount);
        addCatalogPresetIfFound("KO", "หุ้นปันผลสม่ำเสมอระยะยาว", out, maxResults, outCount);
    }
    if (lower.indexOf("ไทย") >= 0 || lower.indexOf("set") >= 0 || lower.indexOf("thai") >= 0 || lower.indexOf(".bk") >= 0) {
        addCatalogPresetIfFound("DELTA.BK", "หุ้นอิเล็กทรอนิกส์ไทยขนาดใหญ่", out, maxResults, outCount);
        addCatalogPresetIfFound("PTT.BK", "หุ้นพลังงานหลักตลาด SET", out, maxResults, outCount);
        addCatalogPresetIfFound("ADVANC.BK", "ผู้นำโทรคมนาคมไทย", out, maxResults, outCount);
        addCatalogPresetIfFound("KBANK.BK", "หุ้นธนาคารไทยชั้นนำ", out, maxResults, outCount);
        addCatalogPresetIfFound("AOT.BK", "ท่าอากาศยานไทย", out, maxResults, outCount);
    }
    if (lower.indexOf("คริปโต") >= 0 || lower.indexOf("crypto") >= 0 || lower.indexOf("btc") >= 0 || lower.indexOf("eth") >= 0 || lower.indexOf("bitcoin") >= 0) {
        addCatalogPresetIfFound("BTC-USD", "บิตคอยน์ ซื้อขาย 24 ชม.", out, maxResults, outCount);
        addCatalogPresetIfFound("ETH-USD", "อีเธอเรียม ซื้อขาย 24 ชม.", out, maxResults, outCount);
    }

    // Substring match against catalog symbols/names
    for (int i = 0; i < SEARCH_CATALOG_COUNT && outCount < maxResults; i++) {
        String s(SEARCH_CATALOG[i].symbol); s.toLowerCase();
        String n(SEARCH_CATALOG[i].name); n.toLowerCase();
        if (s.indexOf(lower) >= 0 || n.indexOf(lower) >= 0 || lower.indexOf(s) >= 0) {
            pushUniqueAiResult(out, maxResults, outCount,
                               SEARCH_CATALOG[i].symbol,
                               SEARCH_CATALOG[i].name,
                               SEARCH_CATALOG[i].market,
                               "ตรงกับคำค้นหาในรายการ");
        }
    }

    if (outCount < maxResults) {
        AiSearchResult yRes[6];
        int yCnt = 0;
        if (searchYahooSymbols(prompt.c_str(), yRes, 5, yCnt)) {
            for (int i = 0; i < yCnt && outCount < maxResults; i++) {
                pushUniqueAiResult(out, maxResults, outCount,
                                   yRes[i].ticker, yRes[i].name, yRes[i].market, yRes[i].reason);
            }
        }
    }
    return outCount > 0;
}

static void parseAiResultsArray(JsonArray arr, AiSearchResult* out, int maxResults, int& outCount) {
    for (JsonVariant v : arr) {
        if (outCount >= maxResults) break;
        if (!v.is<JsonObject>()) continue;
        JsonObject o = v.as<JsonObject>();
        const char* tk = o["ticker"] | (o["symbol"] | "");
        if (!tk[0]) continue;
        const char* nm = o["name"] | (o["shortname"] | tk);
        const char* mk = o["market"] | (o["exchange"] | "");
        const char* rs = o["reason"] | (o["desc"] | "แนะนำโดย AI Inference");
        pushUniqueAiResult(out, maxResults, outCount, tk, nm, mk, rs);
    }
}

static bool parseAiJsonPayload(const String& rawText, AiSearchResult* out, int maxResults, int& outCount) {
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, rawText);
    if (!err) {
        if (doc.is<JsonArray>()) {
            parseAiResultsArray(doc.as<JsonArray>(), out, maxResults, outCount);
            if (outCount > 0) return true;
        }
        if (doc["results"].is<JsonArray>()) {
            parseAiResultsArray(doc["results"].as<JsonArray>(), out, maxResults, outCount);
            if (outCount > 0) return true;
        }
        const char* content = doc["choices"][0]["message"]["content"] | "";
        if (content[0]) {
            String inner(content);
            int s = inner.indexOf('[');
            int e = inner.lastIndexOf(']');
            if (s >= 0 && e > s) {
                JsonDocument innerDoc;
                if (!deserializeJson(innerDoc, inner.substring(s, e + 1)) && innerDoc.is<JsonArray>()) {
                    parseAiResultsArray(innerDoc.as<JsonArray>(), out, maxResults, outCount);
                    if (outCount > 0) return true;
                }
            }
            int os = inner.indexOf('{');
            int oe = inner.lastIndexOf('}');
            if (os >= 0 && oe > os) {
                JsonDocument innerDoc;
                if (!deserializeJson(innerDoc, inner.substring(os, oe + 1)) && innerDoc["results"].is<JsonArray>()) {
                    parseAiResultsArray(innerDoc["results"].as<JsonArray>(), out, maxResults, outCount);
                    if (outCount > 0) return true;
                }
            }
        }
    }

    // Fallback: extract bare JSON array directly from text
    int s = rawText.indexOf('[');
    int e = rawText.lastIndexOf(']');
    if (s >= 0 && e > s) {
        JsonDocument arrDoc;
        if (!deserializeJson(arrDoc, rawText.substring(s, e + 1)) && arrDoc.is<JsonArray>()) {
            parseAiResultsArray(arrDoc.as<JsonArray>(), out, maxResults, outCount);
            if (outCount > 0) return true;
        }
    }
    return false;
}

bool runAiInference(const String& prompt,
                    const String& endpoint, const String& model, const String& apiKey,
                    const String& watchlistCsv,
                    AiSearchResult* out, int maxResults, int& outCount,
                    String& outMode, String& outError) {
    outCount = 0;
    outError = "";
    outMode = "inference";

    if (!WiFi.isConnected()) {
        outError = "ESP32 ยังไม่ได้เชื่อมต่อ Wi-Fi";
        return false;
    }

    String useUrl = endpoint;
    useUrl.trim();
    if (useUrl.length() == 0) useUrl = DEFAULT_AI_ENDPOINT;

    String useModel = model;
    useModel.trim();
    if (useModel.length() == 0) useModel = DEFAULT_AI_MODEL;

    String lowerUrl = useUrl;
    lowerUrl.toLowerCase();
    if (lowerUrl.indexOf("pollinations") >= 0 && useModel == "openai") {
        useModel = DEFAULT_AI_MODEL;
    }
    bool isOpenAiCompat = (lowerUrl.indexOf("chat/completions") >= 0 ||
                           lowerUrl.indexOf("pollinations") >= 0 ||
                           lowerUrl.indexOf("groq") >= 0 ||
                           lowerUrl.indexOf("openrouter") >= 0 ||
                           lowerUrl.indexOf("openai") >= 0);

    String userPrompt = prompt;
    userPrompt.trim();
    if (userPrompt.length() == 0) {
        outError = "กรุณาพิมพ์ข้อความที่ต้องการค้นหา";
        return false;
    }

    String body;
    body.reserve(userPrompt.length() + 420);

    if (isOpenAiCompat) {
        const char* sysMsg =
            "Return ONLY a valid JSON array (no markdown) of up to 5 objects: "
            "[{\"ticker\":\"NVDA\",\"name\":\"NVIDIA Corp.\",\"market\":\"NASDAQ\",\"reason\":\"เหตุผลสั้นๆภาษาไทย\"}]. "
            "Use Yahoo Finance tickers (.BK for Thai SET stocks, MTS-GOLD for Thai gold 96.5% Mae Thong Suk, GC=F for global gold).";
        body += "{\"model\":\"";
        jsonAppendEscaped(body, useModel.c_str());
        body += "\",\"messages\":[{\"role\":\"system\",\"content\":\"";
        jsonAppendEscaped(body, sysMsg);
        body += "\"},{\"role\":\"user\",\"content\":\"";
        jsonAppendEscaped(body, userPrompt.c_str());
        body += "\"}]}";
    } else {
        body += "{\"prompt\":\"";
        jsonAppendEscaped(body, userPrompt.c_str());
        body += "\",\"watchlist\":[";
        int st = 0;
        bool first = true;
        while (st < (int)watchlistCsv.length()) {
            int c = watchlistCsv.indexOf(',', st);
            if (c < 0) c = watchlistCsv.length();
            String tok = watchlistCsv.substring(st, c);
            tok.trim();
            if (tok.length()) {
                if (!first) body += ",";
                body += "\"";
                jsonAppendEscaped(body, tok.c_str());
                body += "\"";
                first = false;
            }
            st = c + 1;
        }
        body += "],\"maxResults\":" + String(maxResults) + "}";
    }

    Serial.printf("[AI] POST %s (bytes=%u, model=%s)\n",
                  useUrl.c_str(), (unsigned)body.length(), useModel.c_str());

    int httpCode = -1;
    String resp;
    if (lowerUrl.startsWith("https://")) {
        WiFiClientSecure client;
        client.setInsecure();
        client.setHandshakeTimeout(10);
        client.setTimeout(18000);
        HTTPClient https;
        https.useHTTP10(true);
        https.setTimeout(18000);
        if (https.begin(client, useUrl)) {
            https.addHeader("Content-Type", "application/json");
            https.addHeader("User-Agent", "ESP32-StockTFT/1.0");
            if (apiKey.length() > 0) https.addHeader("Authorization", "Bearer " + apiKey);
            httpCode = https.POST(body);
            body = String();
            if (httpCode > 0) resp = https.getString();
            https.end();
        }
    } else {
        WiFiClient client;
        client.setTimeout(18000);
        HTTPClient http;
        http.useHTTP10(true);
        http.setTimeout(18000);
        if (http.begin(client, useUrl)) {
            http.addHeader("Content-Type", "application/json");
            http.addHeader("User-Agent", "ESP32-StockTFT/1.0");
            if (apiKey.length() > 0) http.addHeader("Authorization", "Bearer " + apiKey);
            httpCode = http.POST(body);
            body = String();
            if (httpCode > 0) resp = http.getString();
            http.end();
        }
    }

    Serial.printf("[AI] HTTP %d len=%u heap=%lu max=%lu\n",
                  httpCode, (unsigned)resp.length(),
                  (unsigned long)ESP.getFreeHeap(), (unsigned long)ESP.getMaxAllocHeap());

    if (httpCode >= 200 && httpCode < 300 && resp.length() > 0) {
        if (parseAiJsonPayload(resp, out, maxResults, outCount) && outCount > 0) {
            outMode = "inference";
            return true;
        }
        outError = "AI ตอบกลับไม่ตรงรูปแบบ JSON — ใช้ผลค้นหาอัตโนมัติแทน";
    } else if (httpCode == 402 || httpCode == 429) {
        outError = "Free AI ติดคูลดาวน์ชั่วคราว — แสดงผลค้นหาอัตโนมัติแทน (หรือใส่ API Key ฟรีเพิ่มในปุ่ม AI Inference)";
    } else if (httpCode == 401 || httpCode == 403) {
        outError = "API Key ไม่ถูกต้องหรือหมดสิทธิ์ — ใช้ผลค้นหาอัตโนมัติแทน";
    } else {
        outError = "เชื่อมต่อ AI Inference ไม่สำเร็จ (HTTP " + String(httpCode) + ") — ใช้ผลค้นหาอัตโนมัติแทน";
    }

    if (runFallbackKeywordSearch(userPrompt, out, maxResults, outCount)) {
        outMode = "fallback";
        return true;
    }
    return false;
}

} // namespace MarketService
