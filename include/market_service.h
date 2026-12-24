#pragma once

#include "app_state.h"

struct AiSearchResult {
    char ticker[20];
    char name[48];
    char market[12];
    char reason[96];
};

namespace MarketService {
    bool fetchQuoteAndSparkline(const char* symbol, const String& finnhubKey, StockItem& out);
    bool fetchLiveQuoteFast(const char* symbol, StockItem& out);
    bool fetchDetailChart(const char* symbol, int tfIndex, DetailChartData& out);
    bool fetchUsdThbRate(float& outRate);
    bool searchYahooSymbols(const char* query, AiSearchResult* out, int maxResults, int& outCount);
    bool runAiInference(const String& prompt,
                        const String& endpoint, const String& model, const String& apiKey,
                        const String& watchlistCsv,
                        AiSearchResult* out, int maxResults, int& outCount,
                        String& outMode, String& outError);
}
