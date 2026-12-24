#pragma once

#include <lvgl.h>

enum DimeScreenId {
    SCREEN_HOME = 0,       // dashborad/code.html
    SCREEN_WATCHLIST,      // dashbored/code.html
    SCREEN_DETAIL,         // _2/code.html
    SCREEN_SEARCH_LIST,    // _1/code.html
    SCREEN_SEARCH_KB,      // esp32_lvgl_240_320/code.html
    SCREEN_QR_SETUP,       // esp32_lvgl_240_320_qr_setup/code.html
    SCREEN_WIFI            // esp32_lvgl_240_320_wi_fi/code.html
};

namespace DimeUI {
    void init();
    void showScreen(DimeScreenId id);
    void openDetailForIndex(int stockIdx);
    void openDetailForSymbol(const char* symbol);
    void setDetailTimeframe(int tf);
    void debugScrubChart(int pointIdx);
    void debugSearch(const char* query);
    DimeScreenId currentScreen();
    void processUpdates();
}
