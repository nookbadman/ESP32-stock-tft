#include "app_state.h"
#include <Preferences.h>
#include <string.h>

AppState gState;

const CatalogAsset SEARCH_CATALOG[] = {
    // US Stocks
    {"NVDA",      "NVIDIA Corp.",       "NASDAQ", "หุ้นสามัญ",     false},
    {"AAPL",      "Apple Inc.",         "NASDAQ", "หุ้นสามัญ",     false},
    {"TSLA",      "Tesla Inc.",         "NASDAQ", "หุ้นสามัญ",     false},
    {"MSFT",      "Microsoft Corp.",    "NASDAQ", "หุ้นสามัญ",     false},
    {"TSM",       "TSMC ADR",           "NYSE",   "หุ้นสามัญ",     false},
    {"AMZN",      "Amazon.com Inc.",    "NASDAQ", "หุ้นสามัญ",     false},
    {"GOOGL",     "Alphabet Inc.",      "NASDAQ", "หุ้นสามัญ",     false},
    {"META",      "Meta Platforms",     "NASDAQ", "หุ้นสามัญ",     false},
    {"NET",       "Cloudflare Inc.",    "NYSE",   "หุ้นสามัญ",     false},
    {"KO",        "Coca-Cola Co.",      "NYSE",   "หุ้นสามัญ",     false},
    // Thai Stocks
    {"PTT.BK",    "PTT Public Co.",     "SET",    "หุ้นไทย",       true},
    {"DELTA.BK",  "Delta Electronics",  "SET",    "หุ้นไทย",       true},
    {"ADVANC.BK", "AIS Public Co.",     "SET",    "หุ้นไทย",       true},
    {"KBANK.BK",  "Kasikornbank",       "SET",    "หุ้นไทย",       true},
    {"SCB.BK",    "SCB X Public Co.",   "SET",    "หุ้นไทย",       true},
    {"AOT.BK",    "Airports of TH",     "SET",    "หุ้นไทย",       true},
    {"CPALL.BK",  "CP ALL Public Co.",  "SET",    "หุ้นไทย",       true},
    {"BDMS.BK",   "Bangkok Dusit Med",  "SET",    "หุ้นไทย",       true},
    // ETFs / Mutual Funds
    {"SGOV",      "0-3M Treasury ETF",  "NYSE",   "กองทุน ETF",   false},
    {"VOO",       "Vanguard S&P 500",   "NYSE",   "กองทุน ETF",   false},
    {"QQQ",       "Invesco Nasdaq-100", "NASDAQ", "กองทุน ETF",   false},
    {"SPY",       "SPDR S&P 500 ETF",   "NYSE",   "กองทุน ETF",   false},
    {"SCHD",      "Schwab US Div ETF",  "NYSE",   "กองทุน ETF",   false},
    // Gold & Thai Gold 96.5%
    {"MTS-GOLD",  "แม่ทองสุก 96.5%",    "MTS",    "ทองคำไทย",     true},
    {"GC=F",      "ทองคำโลก (COMEX)",   "COMEX",  "ทองคำโลก",     false},
    {"GLD",       "SPDR Gold Shares",   "NYSE",   "กองทุนทองคำ",  false},
    {"IAU",       "iShares Gold Trust", "NYSE",   "กองทุนทองคำ",  false},
    {"SGOL",      "abrdn Physical Gold","NYSE",   "กองทุนทองคำ",  false},
    {"GDX",       "VanEck Gold Miners", "NYSE",   "หุ้นทองคำ",    false},
    {"NEM",       "Newmont Corp.",      "NYSE",   "หุ้นทองคำ",    false},
    {"AEM",       "Agnico Eagle Mines", "NYSE",   "หุ้นทองคำ",    false},
    {"GOLD",      "Gold.com Inc.",      "NYSE",   "หุ้นทองคำ",    false},
    // Crypto
    {"BTC-USD",   "Bitcoin USD",        "CRYPTO", "คริปโต 24 ชม.", false},
    {"ETH-USD",   "Ethereum USD",       "CRYPTO", "คริปโต 24 ชม.", false}
};
const int SEARCH_CATALOG_COUNT = sizeof(SEARCH_CATALOG) / sizeof(SEARCH_CATALOG[0]);

static const CatalogAsset* lookupCatalog(const char* sym) {
    for (int i = 0; i < SEARCH_CATALOG_COUNT; i++) {
        if (strcasecmp(SEARCH_CATALOG[i].symbol, sym) == 0) {
            return &SEARCH_CATALOG[i];
        }
    }
    return nullptr;
}

void AppState::begin() {
    mutex = xSemaphoreCreateMutex();
    memset(stocks, 0, sizeof(stocks));
    memset(&previewStock, 0, sizeof(previewStock));
    viewingPreview = false;
    memset(&detailChart, 0, sizeof(detailChart));
    loadConfig();
    loadWatchlistFromCsv(cfg.watchlistCsv);
}

bool AppState::lock(uint32_t timeoutMs) const {
    if (!mutex) return true;
    return xSemaphoreTake(mutex, pdMS_TO_TICKS(timeoutMs)) == pdTRUE;
}

void AppState::unlock() const {
    if (mutex) xSemaphoreGive(mutex);
}

void AppState::loadConfig() {
    Preferences prefs;
    prefs.begin("dime_tft", false);
    cfg.wifiSsid     = prefs.getString("ssid", DEFAULT_WIFI_SSID);
    cfg.wifiPass     = prefs.getString("pass", DEFAULT_WIFI_PASS);
    cfg.finnhubKey   = prefs.getString("finnhub", DEFAULT_FINNHUB_KEY);
    cfg.aiEndpoint   = prefs.getString("ai_url", DEFAULT_AI_ENDPOINT);
    cfg.aiModel      = prefs.getString("ai_model", DEFAULT_AI_MODEL);
    cfg.aiApiKey     = prefs.getString("ai_key", DEFAULT_AI_KEY);
    if (cfg.aiEndpoint.length() == 0) cfg.aiEndpoint = DEFAULT_AI_ENDPOINT;
    if (cfg.aiModel.length() == 0) cfg.aiModel = DEFAULT_AI_MODEL;
    if (cfg.aiEndpoint.indexOf("pollinations") >= 0 && cfg.aiModel == "openai") {
        cfg.aiModel = DEFAULT_AI_MODEL;
    }
    if (prefs.getUChar("wl_v", 0) < 2) {
        cfg.watchlistCsv = "";
        prefs.putString("watchlist", "");
        prefs.putUChar("wl_v", 2);
    } else {
        cfg.watchlistCsv = prefs.getString("watchlist", DEFAULT_WATCHLIST_CSV);
    }
    cfg.rotation     = prefs.getUChar("rot", DEFAULT_ROTATION);
    prefs.end();

    if (cfg.rotation != 0 && cfg.rotation != 2) {
        cfg.rotation = DEFAULT_ROTATION;
    }
}

void AppState::saveConfig() {
    Preferences prefs;
    prefs.begin("dime_tft", false);
    prefs.putString("ssid", cfg.wifiSsid);
    prefs.putString("pass", cfg.wifiPass);
    prefs.putString("finnhub", cfg.finnhubKey);
    prefs.putString("ai_url", cfg.aiEndpoint);
    prefs.putString("ai_model", cfg.aiModel);
    prefs.putString("ai_key", cfg.aiApiKey);
    prefs.putString("watchlist", cfg.watchlistCsv);
    prefs.putUChar("rot", cfg.rotation);
    prefs.end();
}

void AppState::saveWatchlist() {
    cfg.watchlistCsv = buildWatchlistCsv();
    Preferences prefs;
    prefs.begin("dime_tft", false);
    prefs.putString("watchlist", cfg.watchlistCsv);
    prefs.end();
}

void AppState::loadWatchlistFromCsv(const String& csv) {
    stockCount = 0;
    memset(stocks, 0, sizeof(stocks));

    int start = 0;
    while (start < (int)csv.length() && stockCount < MAX_WATCHLIST_ITEMS) {
        int comma = csv.indexOf(',', start);
        if (comma < 0) comma = csv.length();
        String tok = csv.substring(start, comma);
        tok.trim();
        tok.toUpperCase();
        if (tok.length() > 0) {
            addSymbol(tok.c_str());
        }
        start = comma + 1;
    }

    selectedIndex = (stockCount > 0) ? 0 : -1;
}

String AppState::buildWatchlistCsv() const {
    String out;
    for (int i = 0; i < stockCount; i++) {
        if (i > 0) out += ",";
        out += stocks[i].symbol;
    }
    return out;
}

int AppState::findSymbol(const char* symbol) const {
    for (int i = 0; i < stockCount; i++) {
        if (strcasecmp(stocks[i].symbol, symbol) == 0) {
            return i;
        }
    }
    return -1;
}

void AppState::initStockItemDefaults(StockItem& item, const char* symbol, const char* name, const char* exchange) {
    memset(&item, 0, sizeof(item));
    if (!symbol || strlen(symbol) == 0) return;

    char upper[20];
    size_t len = strlen(symbol);
    if (len >= sizeof(upper)) len = sizeof(upper) - 1;
    for (size_t i = 0; i < len; i++) {
        upper[i] = (char)toupper((unsigned char)symbol[i]);
    }
    upper[len] = '\0';

    strncpy(item.symbol, upper, sizeof(item.symbol) - 1);

    const CatalogAsset* cat = lookupCatalog(upper);
    if (name && strlen(name) > 0) {
        strncpy(item.name, name, sizeof(item.name) - 1);
    } else if (cat) {
        strncpy(item.name, cat->name, sizeof(item.name) - 1);
    } else {
        strncpy(item.name, upper, sizeof(item.name) - 1);
    }

    if (exchange && strlen(exchange) > 0) {
        strncpy(item.exchange, exchange, sizeof(item.exchange) - 1);
    } else if (cat) {
        strncpy(item.exchange, cat->market, sizeof(item.exchange) - 1);
    } else if (strstr(upper, ".BK")) {
        strncpy(item.exchange, "SET", sizeof(item.exchange) - 1);
    } else if (strstr(upper, "-USD")) {
        strncpy(item.exchange, "CRYPTO", sizeof(item.exchange) - 1);
    } else {
        strncpy(item.exchange, "US", sizeof(item.exchange) - 1);
    }

    strncpy(item.currency, (strstr(upper, ".BK") || strcmp(upper, "MTS-GOLD") == 0) ? "THB" : "USD", sizeof(item.currency) - 1);
    item.is24h = (strstr(upper, "-USD") != nullptr || strcmp(upper, "SGOV") == 0 ||
                  strcmp(upper, "NVDA") == 0 || strcmp(upper, "AAPL") == 0 ||
                  strcmp(upper, "TSLA") == 0 || strcmp(upper, "KO") == 0);
}

int AppState::addStockItem(const StockItem& item) {
    if (!item.symbol[0]) return -1;
    int existing = findSymbol(item.symbol);
    if (existing >= 0) return existing;
    if (stockCount >= MAX_WATCHLIST_ITEMS) return -1;
    stocks[stockCount] = item;
    return stockCount++;
}

int AppState::addSymbol(const char* symbol, const char* name, const char* exchange) {
    if (!symbol || strlen(symbol) == 0) return -1;

    char upper[20];
    size_t len = strlen(symbol);
    if (len >= sizeof(upper)) len = sizeof(upper) - 1;
    for (size_t i = 0; i < len; i++) {
        upper[i] = (char)toupper((unsigned char)symbol[i]);
    }
    upper[len] = '\0';

    int existing = findSymbol(upper);
    if (existing >= 0) return existing;
    if (stockCount >= MAX_WATCHLIST_ITEMS) return -1;

    StockItem& item = stocks[stockCount];
    initStockItemDefaults(item, upper, name, exchange);
    return stockCount++;
}

bool AppState::removeSymbol(int idx) {
    if (idx < 0 || idx >= stockCount) return false;
    for (int i = idx; i < stockCount - 1; i++) {
        stocks[i] = stocks[i + 1];
    }
    stockCount--;
    if (stockCount == 0) selectedIndex = -1;
    else if (selectedIndex >= stockCount) selectedIndex = stockCount - 1;
    saveWatchlist();
    return true;
}

bool AppState::moveSymbol(int idx, int delta) {
    int target = idx + delta;
    if (idx < 0 || idx >= stockCount || target < 0 || target >= stockCount) return false;
    StockItem tmp = stocks[idx];
    stocks[idx] = stocks[target];
    stocks[target] = tmp;
    if (selectedIndex == idx) selectedIndex = target;
    else if (selectedIndex == target) selectedIndex = idx;
    saveWatchlist();
    return true;
}

bool AppState::setWatchlistOrder(const char* const* symbols, int count) {
    StockItem next[MAX_WATCHLIST_ITEMS];
    memset(next, 0, sizeof(next));
    int n = 0;

    for (int i = 0; i < count && n < MAX_WATCHLIST_ITEMS; i++) {
        if (!symbols[i] || !symbols[i][0]) continue;
        char upper[20];
        size_t len = strlen(symbols[i]);
        while (len > 0 && (symbols[i][len - 1] == ' ' || symbols[i][len - 1] == '\t')) len--;
        size_t start = 0;
        while (start < len && (symbols[i][start] == ' ' || symbols[i][start] == '\t')) start++;
        size_t outLen = len - start;
        if (outLen == 0) continue;
        if (outLen >= sizeof(upper)) outLen = sizeof(upper) - 1;
        for (size_t k = 0; k < outLen; k++) {
            upper[k] = (char)toupper((unsigned char)symbols[i][start + k]);
        }
        upper[outLen] = '\0';

        bool dup = false;
        for (int j = 0; j < n; j++) {
            if (strcasecmp(next[j].symbol, upper) == 0) { dup = true; break; }
        }
        if (dup) continue;

        int existing = findSymbol(upper);
        if (existing >= 0) {
            next[n] = stocks[existing];
        } else {
            initStockItemDefaults(next[n], upper);
        }
        n++;
    }

    memcpy(stocks, next, sizeof(stocks));
    stockCount = n;
    if (stockCount == 0) selectedIndex = -1;
    else if (selectedIndex < 0) selectedIndex = 0;
    else if (selectedIndex >= stockCount) selectedIndex = stockCount - 1;

    saveWatchlist();
    uiDirtyWatchlist = true;
    return true;
}

void AppState::sortWatchlistByChange(bool ascending) {
    for (int i = 0; i < stockCount - 1; i++) {
        for (int j = i + 1; j < stockCount; j++) {
            bool swapIt = ascending
                ? (stocks[j].changePct < stocks[i].changePct)
                : (stocks[j].changePct > stocks[i].changePct);
            if (swapIt) {
                StockItem tmp = stocks[i];
                stocks[i] = stocks[j];
                stocks[j] = tmp;
            }
        }
    }
    saveWatchlist();
}
