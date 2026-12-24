#pragma once

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include "config.h"

struct StockItem {
    char symbol[20];
    char name[36];
    char exchange[12];
    char currency[6];
    float price;
    float prevClose;
    float change;
    float changePct;
    float open;
    float high;
    float low;
    bool valid;
    bool is24h;
    float extPrice;
    float extChangePct;
    bool hasExtPrice;
    float sparkline[SPARKLINE_POINTS];
    uint8_t sparkCount;
    uint32_t lastUpdatedMs;
};

struct DetailChartData {
    char symbol[20];
    int tfIndex; // 0=1D, 1=1M, 2=6M, 3=YTD, 4=1Y, 5=5Y
    float points[DETAIL_CHART_POINTS];
    uint32_t timestamps[DETAIL_CHART_POINTS];
    uint8_t volumes[DETAIL_CHART_POINTS];
    uint8_t count;
    float minVal;
    float maxVal;
    float basePrice;
    float tfChangePct;
    bool loading;
    bool ready;
};

struct WifiScanItem {
    char ssid[33];
    int32_t rssi;
    bool secured;
};

struct CatalogAsset {
    const char* symbol;
    const char* name;
    const char* market;
    const char* kind;
    bool isThai;
};

struct LiveSearchItem {
    char symbol[20];
    char name[64];
    char market[12];
    char kind[48];
};

extern const CatalogAsset SEARCH_CATALOG[];
extern const int SEARCH_CATALOG_COUNT;

struct AppConfig {
    String wifiSsid;
    String wifiPass;
    String finnhubKey;
    String aiEndpoint;
    String aiModel;
    String aiApiKey;
    String watchlistCsv;
    uint8_t rotation;
};

class AppState {
public:
    SemaphoreHandle_t mutex = nullptr;
    AppConfig cfg;

    StockItem stocks[MAX_WATCHLIST_ITEMS];
    int stockCount = 0;
    int selectedIndex = -1;

    StockItem previewStock;
    bool viewingPreview = false;

    float usdThbRate = 34.15f;
    bool fxLoaded = false;

    DetailChartData detailChart;

    // Network status & requests (Core 1 sets request flags, Core 0 executes)
    volatile bool wifiConnected = false;
    volatile bool apModeActive = false;
    char currentIp[20] = "0.0.0.0";
    char statusText[48] = "Starting...";

    volatile bool reqRefreshAll = false;
    volatile bool reqRefreshSingle = false;
    int reqSingleIdx = -1;
    char reqSingleSymbol[20] = "";
    volatile bool reqDetailChart = false;
    char reqDetailSymbol[20] = "";
    int reqDetailTf = 0;

    volatile bool reqLiveSearch = false;
    volatile bool liveSearching = false;
    bool liveSearchDone = false;
    char reqLiveSearchQuery[24] = "";
    char liveSearchQuery[24] = "";
    int reqLiveSearchFilter = 0;
    LiveSearchItem liveSearchResults[8];
    int liveSearchCount = 0;

    volatile bool reqWifiScan = false;
    volatile bool reqWifiConnect = false;
    volatile bool reqStartAp = false;
    volatile bool reqStopAp = false;
    char reqConnectSsid[33] = "";
    char reqConnectPass[65] = "";

    WifiScanItem wifiList[12];
    int wifiListCount = 0;
    volatile bool wifiScanning = false;
    volatile bool wifiConnecting = false;
    bool wifiConnectFailed = false;
    char wifiTryingSsid[33] = "";

    // UI dirty flags (set by Core 0, consumed by Core 1)
    volatile bool uiDirtyWatchlist = false;
    volatile bool uiDirtyDetail = false;
    volatile bool uiDirtyWifi = false;
    volatile bool uiDirtySearch = false;
    volatile bool uiDirtyStatus = false;

    void begin();
    void loadConfig();
    void saveConfig();
    void saveWatchlist();

    void loadWatchlistFromCsv(const String& csv);
    String buildWatchlistCsv() const;

    int findSymbol(const char* symbol) const;
    void initStockItemDefaults(StockItem& item, const char* symbol, const char* name = nullptr, const char* exchange = nullptr);
    int addStockItem(const StockItem& item);
    int addSymbol(const char* symbol, const char* name = nullptr, const char* exchange = nullptr);
    bool removeSymbol(int idx);
    bool moveSymbol(int idx, int delta);
    bool setWatchlistOrder(const char* const* symbols, int count);
    void sortWatchlistByChange(bool ascending);

    bool lock(uint32_t timeoutMs = 200) const;
    void unlock() const;
};

extern AppState gState;
