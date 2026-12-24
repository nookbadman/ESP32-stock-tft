#pragma once

#include <Arduino.h>

namespace WifiPortal {
    void init();
    bool connectSavedWifi(uint32_t timeoutMs = 12000);
    bool connectToWifi(const char* ssid, const char* pass, uint32_t timeoutMs = 12000);
    void startSetupAP();
    void stopSetupAP();
    void handlePortalLoop();
    uint32_t lastHttpMs();
    void performScan();
}
