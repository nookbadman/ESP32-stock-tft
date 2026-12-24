#include "dime_ui.h"
#include "dime_assets.h"
#include "dime_fonts.h"
#include "app_state.h"
#include "wifi_portal.h"
#include <Arduino.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

namespace DimeUI {

static volatile DimeScreenId sCurrent = SCREEN_HOME;
static DimeScreenId sWifiReturnScreen = SCREEN_HOME;
static bool sSortAsc = false;
static int sDetailTf = 0; // 0=1D,1=1M,2=6M,3=YTD,4=1Y,5=5Y
static char sSelectedWifiSsid[33] = "";
static bool sSelectedWifiSecured = true;

// Shared LVGL styles (exact Stitch Tailwind tokens)
static lv_style_t stBg;
static lv_style_t stCard;
static lv_style_t stCardLow;
static lv_style_t stBtnPrimary;
static lv_style_t stBtnDark;
static lv_style_t stPill;
static lv_style_t stSearchRow;
static lv_style_t stSearchRowPr;
static lv_style_t stTranspBox;
static bool sStylesInited = false;

static volatile bool sHasPendingScreen = false;
static volatile DimeScreenId sPendingScreen = SCREEN_HOME;

// Active screen dynamic pointers
static lv_obj_t* sHomeScr = nullptr;
static lv_obj_t* sHomeWifiIcon = nullptr;

static lv_obj_t* sWlList = nullptr;
static lv_obj_t* sWlSortIcon = nullptr;
static lv_obj_t* sWlRows[MAX_WATCHLIST_ITEMS] = {nullptr};
static lv_obj_t* sWlFgs[MAX_WATCHLIST_ITEMS] = {nullptr};
static int sWlRowCount = 0;
static int sSwipedIdx = -1;
static int sDragIdx = -1;
static int sRowMode = 0; // 0=idle/tap, 1=horizontal swipe, 2=vertical drag reorder
static lv_point_t sTouchStart = {0, 0};
static bool sSuppressClick = false;
static bool sDeferredWlRefresh = false;

static lv_obj_t* sDetPriceLbl = nullptr;
static lv_obj_t* sDetThbLbl = nullptr;
static lv_obj_t* sDetTimeLbl = nullptr;
static lv_obj_t* sDetDayChgLbl = nullptr;
static lv_obj_t* sDetPrevValLbl = nullptr;
static lv_obj_t* sDetChart = nullptr;
static lv_chart_series_t* sDetSeries = nullptr;
static lv_obj_t* sDetCursorLine = nullptr;
static lv_obj_t* sDetCursorDot = nullptr;
static lv_obj_t* sDetAxisLbls[6] = {nullptr};
static lv_obj_t* sDetTfBtns[6] = {nullptr};
static lv_obj_t* sDetBottomTitleLbl = nullptr;
static lv_obj_t* sDetBottomValLbl = nullptr;
static lv_obj_t* sDetWlBtn = nullptr;
static lv_obj_t* sDetWlLbl = nullptr;

static int sScrubIdx = -1;
static DetailChartData sCachedChart;
static StockItem sCachedStock;
static float sCachedFx = 34.15f;

static lv_obj_t* sSearchTa = nullptr;
static lv_obj_t* sSearchResultsCont = nullptr;
static lv_obj_t* sSearchKb = nullptr;
static lv_obj_t* sSearchFilterBtns[5] = {nullptr};
static int sSearchFilter = 0; // 0=ทั้งหมด, 1=สหรัฐ, 2=ไทย, 3=กองทุน, 4=ทองคำ
static char sSearchRowSyms[10][20];
static char sSearchRowNames[10][48];
static char sSearchRowMarkets[10][12];
static int sSearchRowCount = 0;
static lv_timer_t* sSearchDebounceTimer = nullptr;

static void stopSearchDebounceTimer() {
    if (sSearchDebounceTimer) {
        lv_timer_del(sSearchDebounceTimer);
        sSearchDebounceTimer = nullptr;
    }
}

static lv_obj_t* sToastObj = nullptr;
static lv_timer_t* sToastTimer = nullptr;

static lv_obj_t* sWifiBannerSsid = nullptr;
static lv_obj_t* sWifiBannerSub = nullptr;
static lv_obj_t* sWifiBannerIcon = nullptr;
static lv_obj_t* sWifiBannerCard = nullptr;
static lv_obj_t* sWifiListCont = nullptr;
static lv_obj_t* sWifiPassOverlay = nullptr;
static lv_obj_t* sWifiPassTa = nullptr;
static bool sWifiPassMasked = false;

static void clearDynamicRefs() {
    sHomeScr = nullptr;
    sHomeWifiIcon = nullptr;
    sWlList = nullptr;
    sWlSortIcon = nullptr;
    for (int i = 0; i < MAX_WATCHLIST_ITEMS; i++) {
        sWlRows[i] = nullptr;
        sWlFgs[i] = nullptr;
    }
    sWlRowCount = 0;
    sSwipedIdx = -1;
    sDragIdx = -1;
    sRowMode = 0;
    sSuppressClick = false;
    sDeferredWlRefresh = false;
    sDetPriceLbl = nullptr;
    sDetThbLbl = nullptr;
    sDetTimeLbl = nullptr;
    sDetDayChgLbl = nullptr;
    sDetPrevValLbl = nullptr;
    sDetChart = nullptr;
    sDetSeries = nullptr;
    sDetCursorLine = nullptr;
    sDetCursorDot = nullptr;
    for (int i = 0; i < 6; i++) sDetAxisLbls[i] = nullptr;
    for (int i = 0; i < 6; i++) sDetTfBtns[i] = nullptr;
    sDetBottomTitleLbl = nullptr;
    sDetBottomValLbl = nullptr;
    sDetWlBtn = nullptr;
    sDetWlLbl = nullptr;
    sScrubIdx = -1;
    stopSearchDebounceTimer();
    sSearchTa = nullptr;
    sSearchResultsCont = nullptr;
    sSearchKb = nullptr;
    for (int i = 0; i < 5; i++) sSearchFilterBtns[i] = nullptr;
    sSearchRowCount = 0;
    sWifiBannerSsid = nullptr;
    sWifiBannerSub = nullptr;
    sWifiBannerIcon = nullptr;
    sWifiBannerCard = nullptr;
    sWifiListCont = nullptr;
    sWifiPassOverlay = nullptr;
    sWifiPassTa = nullptr;
}

static void initStyles() {
    if (sStylesInited) return;
    sStylesInited = true;

    lv_style_init(&stBg);
    lv_style_set_bg_color(&stBg, lv_color_hex(DIME_BG));
    lv_style_set_bg_opa(&stBg, LV_OPA_COVER);
    lv_style_set_text_color(&stBg, lv_color_hex(DIME_TEXT));
    lv_style_set_border_width(&stBg, 0);
    lv_style_set_pad_all(&stBg, 0);

    lv_style_init(&stCard);
    lv_style_set_bg_color(&stCard, lv_color_hex(DIME_SURFACE));
    lv_style_set_bg_opa(&stCard, LV_OPA_COVER);
    lv_style_set_border_color(&stCard, lv_color_hex(DIME_OUTLINE_VARIANT));
    lv_style_set_border_width(&stCard, 1);
    lv_style_set_radius(&stCard, 12);
    lv_style_set_pad_all(&stCard, 8);

    lv_style_init(&stCardLow);
    lv_style_set_bg_color(&stCardLow, lv_color_hex(DIME_SURFACE_LOW));
    lv_style_set_bg_opa(&stCardLow, LV_OPA_COVER);
    lv_style_set_border_color(&stCardLow, lv_color_hex(DIME_OUTLINE_VARIANT));
    lv_style_set_border_width(&stCardLow, 1);
    lv_style_set_radius(&stCardLow, 12);
    lv_style_set_pad_all(&stCardLow, 7);

    lv_style_init(&stBtnPrimary);
    lv_style_set_bg_color(&stBtnPrimary, lv_color_hex(DIME_PRIMARY));
    lv_style_set_bg_opa(&stBtnPrimary, LV_OPA_COVER);
    lv_style_set_text_color(&stBtnPrimary, lv_color_hex(0xFFFFFF));
    lv_style_set_border_width(&stBtnPrimary, 0);
    lv_style_set_radius(&stBtnPrimary, 12);
    lv_style_set_shadow_width(&stBtnPrimary, 0);

    lv_style_init(&stBtnDark);
    lv_style_set_bg_color(&stBtnDark, lv_color_hex(DIME_SURFACE_HIGH));
    lv_style_set_bg_opa(&stBtnDark, LV_OPA_COVER);
    lv_style_set_border_color(&stBtnDark, lv_color_hex(DIME_OUTLINE_VARIANT));
    lv_style_set_border_width(&stBtnDark, 1);
    lv_style_set_text_color(&stBtnDark, lv_color_hex(DIME_TEXT));
    lv_style_set_radius(&stBtnDark, 12);
    lv_style_set_shadow_width(&stBtnDark, 0);

    lv_style_init(&stPill);
    lv_style_set_bg_color(&stPill, lv_color_hex(DIME_SURFACE_HIGH));
    lv_style_set_bg_opa(&stPill, LV_OPA_COVER);
    lv_style_set_border_color(&stPill, lv_color_hex(DIME_OUTLINE_VARIANT));
    lv_style_set_border_width(&stPill, 1);
    lv_style_set_radius(&stPill, LV_RADIUS_CIRCLE);
    lv_style_set_pad_hor(&stPill, 8);
    lv_style_set_pad_ver(&stPill, 3);

    lv_style_init(&stSearchRow);
    lv_style_set_bg_color(&stSearchRow, lv_color_hex(DIME_BG));
    lv_style_set_bg_opa(&stSearchRow, LV_OPA_COVER);
    lv_style_set_border_color(&stSearchRow, lv_color_hex(DIME_OUTLINE_VARIANT));
    lv_style_set_border_width(&stSearchRow, 1);
    lv_style_set_border_side(&stSearchRow, LV_BORDER_SIDE_BOTTOM);
    lv_style_set_radius(&stSearchRow, 0);
    lv_style_set_pad_hor(&stSearchRow, 4);
    lv_style_set_pad_ver(&stSearchRow, 4);

    lv_style_init(&stSearchRowPr);
    lv_style_set_bg_color(&stSearchRowPr, lv_color_hex(DIME_SURFACE_HIGH));
    lv_style_set_bg_opa(&stSearchRowPr, LV_OPA_COVER);

    lv_style_init(&stTranspBox);
    lv_style_set_bg_opa(&stTranspBox, LV_OPA_TRANSP);
    lv_style_set_border_width(&stTranspBox, 0);
    lv_style_set_pad_all(&stTranspBox, 0);
}

static void formatWithCommas(float val, int decimals, char* buf, size_t sz) {
    if (!buf || sz == 0) return;
    char raw[32];
    if (decimals <= 0) snprintf(raw, sizeof(raw), "%.0f", val);
    else if (decimals == 1) snprintf(raw, sizeof(raw), "%.1f", val);
    else snprintf(raw, sizeof(raw), "%.2f", val);

    const char* p = raw;
    size_t out = 0;
    if (*p == '-' && out + 1 < sz) {
        buf[out++] = *p++;
    }
    const char* dot = strchr(p, '.');
    size_t intLen = dot ? (size_t)(dot - p) : strlen(p);
    for (size_t i = 0; i < intLen && out + 1 < sz; i++) {
        if (i > 0 && (intLen - i) % 3 == 0) {
            if (out + 1 < sz) buf[out++] = ',';
        }
        if (out + 1 < sz) buf[out++] = p[i];
    }
    if (dot) {
        while (*dot && out + 1 < sz) {
            buf[out++] = *dot++;
        }
    }
    buf[out] = '\0';
}

static void formatPrice(float val, char* buf, size_t sz) {
    if (val <= 0.0f) snprintf(buf, sz, "--");
    else if (val >= 10000.0f) formatWithCommas(val, 0, buf, sz);
    else if (val >= 1000.0f) formatWithCommas(val, 1, buf, sz);
    else formatWithCommas(val, 2, buf, sz);
}

static const char* THAI_MONTHS[12] = {
    "ม.ค.", "ก.พ.", "มี.ค.", "เม.ย.", "พ.ค.", "มิ.ย.",
    "ก.ค.", "ส.ค.", "ก.ย.", "ต.ค.", "พ.ย.", "ธ.ค."
};

static bool toThaiTime(uint32_t epochSec, struct tm& outTm) {
    if (epochSec < 1000000000UL) return false;
    time_t ict = (time_t)epochSec + 7 * 3600;
    gmtime_r(&ict, &outTm);
    return (outTm.tm_mon >= 0 && outTm.tm_mon < 12);
}

static void formatThaiFullTime(uint32_t ts, int tfIndex, char* buf, size_t sz) {
    struct tm t;
    if (!toThaiTime(ts, t)) { buf[0] = '\0'; return; }
    int be2 = (t.tm_year + 1900 + 543) % 100;
    if (tfIndex == 0) {
        snprintf(buf, sz, "ราคา ณ: %d %s %02d - %02d:%02d น.",
                 t.tm_mday, THAI_MONTHS[t.tm_mon], be2, t.tm_hour, t.tm_min);
    } else if (tfIndex == 5) {
        snprintf(buf, sz, "ราคา ณ: %s %02d", THAI_MONTHS[t.tm_mon], be2);
    } else {
        snprintf(buf, sz, "ราคา ณ: %d %s %02d", t.tm_mday, THAI_MONTHS[t.tm_mon], be2);
    }
}

static void formatThaiShortStamp(uint32_t ts, int tfIndex, char* buf, size_t sz) {
    struct tm t;
    if (!toThaiTime(ts, t)) { buf[0] = '\0'; return; }
    int be2 = (t.tm_year + 1900 + 543) % 100;
    if (tfIndex == 0) {
        snprintf(buf, sz, "%02d:%02d", t.tm_hour, t.tm_min);
    } else if (tfIndex == 1) {
        snprintf(buf, sz, "%d %s", t.tm_mday, THAI_MONTHS[t.tm_mon]);
    } else {
        snprintf(buf, sz, "%s %02d", THAI_MONTHS[t.tm_mon], be2);
    }
}

static void formatThaiAxisTick(uint32_t ts, int tfIndex, char* buf, size_t sz) {
    struct tm t;
    if (!toThaiTime(ts, t)) { buf[0] = '\0'; return; }
    int be2 = (t.tm_year + 1900 + 543) % 100;
    if (tfIndex == 0) {
        snprintf(buf, sz, "%02d:%02d", t.tm_hour, t.tm_min);
    } else if (tfIndex == 1) {
        snprintf(buf, sz, "%d %s", t.tm_mday, THAI_MONTHS[t.tm_mon]);
    } else if (tfIndex == 5) {
        snprintf(buf, sz, "พ.ศ.%02d", be2);
    } else {
        snprintf(buf, sz, "%s", THAI_MONTHS[t.tm_mon]);
    }
}

static void hideDetailCursor() {
    if (sDetCursorLine) lv_obj_add_flag(sDetCursorLine, LV_OBJ_FLAG_HIDDEN);
    if (sDetCursorDot) lv_obj_add_flag(sDetCursorDot, LV_OBJ_FLAG_HIDDEN);
}

static void restoreDetailHeaderFromCache() {
    if (!sDetPriceLbl) return;
    const StockItem& st = sCachedStock;
    const DetailChartData& cd = sCachedChart;
    bool useDetail = cd.ready &&
                     strcasecmp(cd.symbol, st.symbol) == 0 &&
                     cd.tfIndex == sDetailTf &&
                     cd.count >= 2;
    static const char* TF_LABELS[6] = {"วันนี้", "1M", "6M", "YTD", "1Y", "5Y"};

    char pBuf[24];
    formatPrice(st.price, pBuf, sizeof(pBuf));
    lv_label_set_text(sDetPriceLbl, pBuf);

    if (sDetThbLbl) {
        if (strcmp(st.currency, "THB") == 0) {
            if (strcasecmp(st.symbol, "MTS-GOLD") == 0 && st.extPrice > 1000.0f) {
                char bidBuf[24];
                formatPrice(st.extPrice, bidBuf, sizeof(bidBuf));
                char thbBuf[64];
                snprintf(thbBuf, sizeof(thbBuf), "บาท • รับซื้อ %s", bidBuf);
                lv_label_set_text(sDetThbLbl, thbBuf);
            } else {
                lv_label_set_text(sDetThbLbl, "บาท");
            }
        } else if (st.price > 0.0f) {
            char thbNum[20];
            formatWithCommas(st.price * sCachedFx, 0, thbNum, sizeof(thbNum));
            char thbBuf[48];
            snprintf(thbBuf, sizeof(thbBuf), "%s ~ %s บาท",
                     st.currency[0] ? st.currency : "USD", thbNum);
            lv_label_set_text(sDetThbLbl, thbBuf);
        } else {
            lv_label_set_text(sDetThbLbl, "กำลังโหลด...");
        }
    }

    if (sDetTimeLbl) {
        if (useDetail && cd.timestamps[cd.count - 1] > 0) {
            char tBuf[64];
            formatThaiFullTime(cd.timestamps[cd.count - 1], cd.tfIndex, tBuf, sizeof(tBuf));
            if (tBuf[0]) {
                lv_label_set_text(sDetTimeLbl, tBuf);
            } else {
                char exBuf[48];
                snprintf(exBuf, sizeof(exBuf), "%s: ช่วงซื้อขายข้ามวัน", st.exchange[0] ? st.exchange : "US");
                lv_label_set_text(sDetTimeLbl, exBuf);
            }
        } else {
            char exBuf[48];
            snprintf(exBuf, sizeof(exBuf), "%s: ช่วงซื้อขายข้ามวัน", st.exchange[0] ? st.exchange : "US");
            lv_label_set_text(sDetTimeLbl, exBuf);
        }
        lv_obj_set_style_text_color(sDetTimeLbl, lv_color_hex(DIME_TEXT_MUTED), 0);
    }

    if (sDetDayChgLbl) {
        float showPct = (useDetail && sDetailTf > 0) ? cd.tfChangePct : st.changePct;
        uint32_t showCol = (showPct >= 0.0f) ? DIME_GAIN : DIME_LOSS;
        lv_obj_set_style_text_color(sDetDayChgLbl, lv_color_hex(showCol), 0);
        if (st.valid || useDetail) {
            char chgBuf[48];
            snprintf(chgBuf, sizeof(chgBuf), "%s%.2f%% %s",
                     showPct >= 0.0f ? "+" : "", showPct, TF_LABELS[sDetailTf]);
            lv_label_set_text(sDetDayChgLbl, chgBuf);
        } else {
            lv_label_set_text(sDetDayChgLbl, "-- วันนี้");
        }
    }
}

static constexpr float CHART_Y_BASE = 26.0f;
static constexpr float CHART_Y_SPAN = 68.0f;

static void onDetailChartDraw(lv_event_t* e) {
    lv_event_code_t code = lv_event_get_code(e);
    lv_obj_t* obj = lv_event_get_target(e);

    if (code == LV_EVENT_DRAW_MAIN_BEGIN) {
        bool useDetail = sCachedChart.ready &&
                         strcasecmp(sCachedChart.symbol, sCachedStock.symbol) == 0 &&
                         sCachedChart.tfIndex == sDetailTf &&
                         sCachedChart.count >= 2;
        if (!useDetail) return;

        lv_draw_ctx_t* draw_ctx = lv_event_get_draw_ctx(e);
        if (!draw_ctx) return;

        lv_coord_t bw = lv_obj_get_style_border_width(obj, LV_PART_MAIN);
        lv_coord_t padL = lv_obj_get_style_pad_left(obj, LV_PART_MAIN) + bw;
        lv_coord_t plotX1 = obj->coords.x1 + padL;
        lv_coord_t plotW = lv_obj_get_content_width(obj);
        if (plotW < 1) return;

        lv_coord_t baseY = obj->coords.y2 - 2;
        lv_coord_t maxBarH = 26;
        const lv_area_t* clip = draw_ctx->clip_area;
        if (clip && (baseY < clip->y1 || (baseY - maxBarH) > clip->y2)) return;
        uint8_t cnt = sCachedChart.count;
        lv_coord_t barW = (cnt <= 24) ? 3 : 2;

        lv_draw_rect_dsc_t volDsc;
        lv_draw_rect_dsc_init(&volDsc);
        volDsc.bg_color = lv_color_hex(0x3A3F48);
        volDsc.bg_opa = LV_OPA_COVER;
        volDsc.radius = 1;
        volDsc.border_width = 0;

        for (uint8_t k = 0; k < cnt; k++) {
            uint8_t v = sCachedChart.volumes[k];
            if (v == 0) continue;
            lv_coord_t h = (lv_coord_t)((v * maxBarH) / 100);
            if (h < 2) h = 2;
            lv_coord_t cx = plotX1 + (lv_coord_t)((k * plotW) / (cnt - 1));
            lv_area_t bar;
            bar.x1 = cx - (barW / 2);
            bar.x2 = bar.x1 + barW - 1;
            if (bar.x1 < obj->coords.x1) bar.x1 = obj->coords.x1;
            if (bar.x2 > obj->coords.x2) bar.x2 = obj->coords.x2;
            if (clip && (bar.x2 < clip->x1 || bar.x1 > clip->x2)) continue;
            bar.y2 = baseY;
            bar.y1 = baseY - h + 1;
            lv_draw_rect(draw_ctx, &volDsc, &bar);
        }
        return;
    }

    if (code == LV_EVENT_DRAW_PART_BEGIN) {
        lv_obj_draw_part_dsc_t* dsc = lv_event_get_draw_part_dsc(e);
        if (!dsc || dsc->part != LV_PART_ITEMS || dsc->type != LV_CHART_DRAW_PART_LINE_AND_POINT) return;
        if (!dsc->p1 || !dsc->p2 || !dsc->line_dsc || !dsc->draw_ctx) return;
        if (dsc->p1->x == dsc->p2->x) return;

        lv_coord_t x1 = LV_MIN(dsc->p1->x, dsc->p2->x);
        lv_coord_t x2 = LV_MAX(dsc->p1->x, dsc->p2->x) - 1;
        if (x2 < x1) x2 = x1;
        lv_coord_t y1 = LV_MIN(dsc->p1->y, dsc->p2->y);
        lv_coord_t y2 = obj->coords.y2 - 2;
        if (y2 <= y1) return;

        lv_area_t fillA;
        fillA.x1 = x1;
        fillA.x2 = x2;
        fillA.y1 = y1;
        fillA.y2 = y2;
        const lv_area_t* clip = dsc->draw_ctx->clip_area;
        if (clip && (fillA.x2 < clip->x1 || fillA.x1 > clip->x2 || fillA.y2 < clip->y1 || fillA.y1 > clip->y2)) return;

        lv_draw_mask_line_param_t line_mask_param;
        lv_draw_mask_line_points_init(&line_mask_param,
                                      dsc->p1->x, dsc->p1->y,
                                      dsc->p2->x, dsc->p2->y,
                                      LV_DRAW_MASK_LINE_SIDE_BOTTOM);
        int16_t line_mask_id = lv_draw_mask_add(&line_mask_param, nullptr);

        lv_draw_mask_fade_param_t fade_mask_param;
        lv_draw_mask_fade_init(&fade_mask_param,
                               &obj->coords,
                               LV_OPA_50, obj->coords.y1 + 6,
                               LV_OPA_TRANSP, y2);
        int16_t fade_mask_id = lv_draw_mask_add(&fade_mask_param, nullptr);

        lv_draw_rect_dsc_t areaDsc;
        lv_draw_rect_dsc_init(&areaDsc);
        areaDsc.bg_color = dsc->line_dsc->color;
        areaDsc.bg_opa = LV_OPA_COVER;
        areaDsc.border_width = 0;
        areaDsc.radius = 0;

        lv_draw_rect(dsc->draw_ctx, &areaDsc, &fillA);

        lv_draw_mask_remove_id(fade_mask_id);
        lv_draw_mask_remove_id(line_mask_id);
        lv_draw_mask_free_param(&fade_mask_param);
        lv_draw_mask_free_param(&line_mask_param);
    }
}

static void onSparklineAreaDraw(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_DRAW_PART_BEGIN) return;
    lv_obj_t* obj = lv_event_get_target(e);
    lv_obj_draw_part_dsc_t* dsc = lv_event_get_draw_part_dsc(e);
    if (!dsc || dsc->part != LV_PART_ITEMS || dsc->type != LV_CHART_DRAW_PART_LINE_AND_POINT) return;
    if (!dsc->p1 || !dsc->p2 || !dsc->line_dsc || !dsc->draw_ctx) return;
    if (dsc->p1->x == dsc->p2->x) return;

    lv_coord_t x1 = LV_MIN(dsc->p1->x, dsc->p2->x);
    lv_coord_t x2 = LV_MAX(dsc->p1->x, dsc->p2->x) - 1;
    if (x2 < x1) x2 = x1;
    lv_coord_t y1 = LV_MIN(dsc->p1->y, dsc->p2->y);
    lv_coord_t y2 = obj->coords.y2 - 1;
    if (y2 <= y1) return;

    lv_area_t fillA;
    fillA.x1 = x1;
    fillA.x2 = x2;
    fillA.y1 = y1;
    fillA.y2 = y2;
    const lv_area_t* clip = dsc->draw_ctx->clip_area;
    if (clip && (fillA.x2 < clip->x1 || fillA.x1 > clip->x2 || fillA.y2 < clip->y1 || fillA.y1 > clip->y2)) return;

    lv_draw_mask_line_param_t line_mask_param;
    lv_draw_mask_line_points_init(&line_mask_param,
                                  dsc->p1->x, dsc->p1->y,
                                  dsc->p2->x, dsc->p2->y,
                                  LV_DRAW_MASK_LINE_SIDE_BOTTOM);
    int16_t line_mask_id = lv_draw_mask_add(&line_mask_param, nullptr);

    lv_draw_mask_fade_param_t fade_mask_param;
    lv_draw_mask_fade_init(&fade_mask_param,
                           &obj->coords,
                           LV_OPA_60, obj->coords.y1 + 2,
                           LV_OPA_TRANSP, y2);
    int16_t fade_mask_id = lv_draw_mask_add(&fade_mask_param, nullptr);

    lv_draw_rect_dsc_t areaDsc;
    lv_draw_rect_dsc_init(&areaDsc);
    areaDsc.bg_color = dsc->line_dsc->color;
    areaDsc.bg_opa = LV_OPA_COVER;
    areaDsc.border_width = 0;
    areaDsc.radius = 0;

    lv_draw_rect(dsc->draw_ctx, &areaDsc, &fillA);

    lv_draw_mask_remove_id(fade_mask_id);
    lv_draw_mask_remove_id(line_mask_id);
    lv_draw_mask_free_param(&fade_mask_param);
    lv_draw_mask_free_param(&line_mask_param);
}

static void applyDetailScrubAtIndex(int k) {
    if (!sDetChart) return;

    bool useDetail = sCachedChart.ready &&
                     strcasecmp(sCachedChart.symbol, sCachedStock.symbol) == 0 &&
                     sCachedChart.tfIndex == sDetailTf &&
                     sCachedChart.count >= 2;
    const float* pts = useDetail ? sCachedChart.points : sCachedStock.sparkline;
    const uint32_t* tss = useDetail ? sCachedChart.timestamps : nullptr;
    uint8_t cnt = useDetail ? sCachedChart.count : sCachedStock.sparkCount;
    if (cnt < 2) return;

    k = constrain(k, 0, (int)cnt - 1);
    if (k == sScrubIdx) return;
    sScrubIdx = k;

    lv_coord_t bw = lv_obj_get_style_border_width(sDetChart, LV_PART_MAIN);
    lv_coord_t padL = lv_obj_get_style_pad_left(sDetChart, LV_PART_MAIN) + bw;
    lv_coord_t padT = lv_obj_get_style_pad_top(sDetChart, LV_PART_MAIN) + bw;
    lv_coord_t plotW = lv_obj_get_content_width(sDetChart);
    lv_coord_t plotH = lv_obj_get_content_height(sDetChart);
    if (plotW < 1) plotW = 1;
    if (plotH < 1) plotH = 1;

    float val = pts[k];
    float mn = pts[0], mx = pts[0];
    if (useDetail) {
        mn = sCachedChart.minVal;
        mx = sCachedChart.maxVal;
    } else {
        for (uint8_t i = 1; i < cnt; i++) {
            if (pts[i] < mn) mn = pts[i];
            if (pts[i] > mx) mx = pts[i];
        }
    }
    float span = (mx - mn < 0.0001f) ? 1.0f : (mx - mn);
    int32_t yVal = (int32_t)(((val - mn) / span) * CHART_Y_SPAN + CHART_Y_BASE);
    yVal = constrain(yVal, 0, 100);

    lv_coord_t cx = padL + (lv_coord_t)((k * plotW) / (cnt - 1));
    lv_coord_t cy = padT + plotH - (lv_coord_t)((yVal * plotH) / 100);

    float base = useDetail
        ? (sCachedChart.basePrice > 0.0001f ? sCachedChart.basePrice : pts[0])
        : (sCachedStock.prevClose > 0.0001f ? sCachedStock.prevClose : pts[0]);
    float pct = (base > 0.0001f) ? ((val - base) / base) * 100.0f : 0.0f;
    uint32_t trendCol = (pct >= 0.0f) ? DIME_GAIN : DIME_LOSS;

    if (sDetCursorLine) {
        lv_obj_set_pos(sDetCursorLine, cx - 1, 0);
        lv_obj_clear_flag(sDetCursorLine, LV_OBJ_FLAG_HIDDEN);
    }
    if (sDetCursorDot) {
        lv_obj_set_pos(sDetCursorDot, cx - 4, cy - 4);
        lv_obj_set_style_border_color(sDetCursorDot, lv_color_hex(trendCol), 0);
        lv_obj_clear_flag(sDetCursorDot, LV_OBJ_FLAG_HIDDEN);
    }

    if (sDetPriceLbl) {
        char pBuf[24];
        formatPrice(val, pBuf, sizeof(pBuf));
        lv_label_set_text(sDetPriceLbl, pBuf);
    }
    if (sDetThbLbl) {
        if (strcmp(sCachedStock.currency, "THB") == 0) {
            lv_label_set_text(sDetThbLbl, "บาท");
        } else {
            char thbNum[20];
            formatWithCommas(val * sCachedFx, 0, thbNum, sizeof(thbNum));
            char thbBuf[48];
            snprintf(thbBuf, sizeof(thbBuf), "%s ~ %s บาท",
                     sCachedStock.currency[0] ? sCachedStock.currency : "USD", thbNum);
            lv_label_set_text(sDetThbLbl, thbBuf);
        }
    }
    if (sDetTimeLbl && tss && tss[k] > 0) {
        char tBuf[64];
        formatThaiFullTime(tss[k], useDetail ? sCachedChart.tfIndex : 0, tBuf, sizeof(tBuf));
        if (tBuf[0]) {
            lv_label_set_text(sDetTimeLbl, tBuf);
            lv_obj_set_style_text_color(sDetTimeLbl, lv_color_hex(DIME_PRIMARY_SOFT), 0);
        }
    }
    if (sDetDayChgLbl) {
        char sBuf[24] = "";
        if (tss && tss[k] > 0) {
            formatThaiShortStamp(tss[k], useDetail ? sCachedChart.tfIndex : 0, sBuf, sizeof(sBuf));
        }
        lv_obj_set_style_text_color(sDetDayChgLbl, lv_color_hex(trendCol), 0);
        char chgBuf[48];
        if (sBuf[0]) {
            snprintf(chgBuf, sizeof(chgBuf), "%s%.2f%% %s", pct >= 0.0f ? "+" : "", pct, sBuf);
        } else {
            snprintf(chgBuf, sizeof(chgBuf), "%s%.2f%%", pct >= 0.0f ? "+" : "", pct);
        }
        lv_label_set_text(sDetDayChgLbl, chgBuf);
    }

    Serial.printf("[SCRUB] tf=%d k=%d/%u val=%.2f pct=%+.2f%%\n",
                  useDetail ? sCachedChart.tfIndex : 0, k, (unsigned)cnt, val, pct);
}

static void onDetailChartScrub(lv_event_t* e) {
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        sScrubIdx = -1;
        hideDetailCursor();
        restoreDetailHeaderFromCache();
        return;
    }
    if (code != LV_EVENT_PRESSED && code != LV_EVENT_PRESSING) return;
    if (!sDetChart) return;

    lv_indev_t* indev = lv_indev_get_act();
    if (!indev) return;

    bool useDetail = sCachedChart.ready &&
                     strcasecmp(sCachedChart.symbol, sCachedStock.symbol) == 0 &&
                     sCachedChart.tfIndex == sDetailTf &&
                     sCachedChart.count >= 2;
    uint8_t cnt = useDetail ? sCachedChart.count : sCachedStock.sparkCount;
    if (cnt < 2) return;

    lv_area_t ca;
    lv_obj_get_coords(sDetChart, &ca);
    lv_coord_t pad = 4;
    lv_coord_t plotX1 = ca.x1 + pad;
    lv_coord_t plotX2 = ca.x2 - pad;
    lv_coord_t plotW = (plotX2 > plotX1) ? (plotX2 - plotX1) : 1;

    lv_point_t touchPt;
    lv_indev_get_point(indev, &touchPt);
    int relX = constrain((int)(touchPt.x - plotX1), 0, (int)plotW);
    int k = (relX * (cnt - 1) + (plotW / 2)) / plotW;
    applyDetailScrubAtIndex(k);
}

static lv_obj_t* makeIconBtn(lv_obj_t* parent, const char* sym, lv_coord_t size, lv_event_cb_t cb, void* ud = nullptr) {
    lv_obj_t* btn = lv_btn_create(parent);
    lv_obj_add_style(btn, &stBtnDark, 0);
    lv_obj_set_size(btn, size, size);
    lv_obj_set_style_pad_all(btn, 0, 0);
    lv_obj_t* lbl = lv_label_create(btn);
    lv_label_set_text(lbl, sym);
    lv_obj_set_style_text_font(lbl, &font_thai_13, 0);
    lv_obj_center(lbl);
    if (cb) lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, ud);
    return btn;
}

static void styleDimeKeyboard(lv_obj_t* kb) {
    lv_obj_set_style_bg_color(kb, lv_color_hex(DIME_SURFACE_LOW), LV_PART_MAIN);
    lv_obj_set_style_border_color(kb, lv_color_hex(DIME_OUTLINE_VARIANT), LV_PART_MAIN);
    lv_obj_set_style_border_width(kb, 1, LV_PART_MAIN);
    lv_obj_set_style_radius(kb, 12, LV_PART_MAIN);
    lv_obj_set_style_pad_all(kb, 4, LV_PART_MAIN);
    lv_obj_set_style_pad_gap(kb, 2, LV_PART_MAIN);

    lv_obj_set_style_bg_color(kb, lv_color_hex(DIME_SURFACE_HIGH), LV_PART_ITEMS);
    lv_obj_set_style_bg_color(kb, lv_color_hex(DIME_PRIMARY), (lv_style_selector_t)LV_PART_ITEMS | (lv_style_selector_t)LV_STATE_PRESSED);
    lv_obj_set_style_bg_color(kb, lv_color_hex(DIME_SURFACE_HIGHEST), (lv_style_selector_t)LV_PART_ITEMS | (lv_style_selector_t)LV_STATE_CHECKED);
    lv_obj_set_style_text_color(kb, lv_color_hex(DIME_TEXT), LV_PART_ITEMS);
    lv_obj_set_style_text_font(kb, &font_thai_13, LV_PART_ITEMS);
    lv_obj_set_style_radius(kb, 6, LV_PART_ITEMS);
    lv_obj_set_style_shadow_width(kb, 0, LV_PART_ITEMS);
}

// Forward declarations
static lv_obj_t* buildHomeScreen();
static lv_obj_t* buildDetailScreen();
static lv_obj_t* buildSearchScreen();
static lv_obj_t* buildQrSetupScreen();
static lv_obj_t* buildWifiScreen();

static void refreshWatchlistRows();
static void refreshDetailWidgets();
static void refreshWifiListWidgets();
static void refreshSearchResults(const char* query);
static void openWifiPasswordModal();

// ============================================================
// NAVIGATION & ACTION CALLBACKS
// ============================================================
static void onNavHome(lv_event_t*) {
    if (sHomeScr && (sCurrent == SCREEN_HOME || sCurrent == SCREEN_WATCHLIST)) {
        sCurrent = SCREEN_HOME;
        lv_obj_scroll_to_y(sHomeScr, 0, LV_ANIM_ON);
    } else {
        showScreen(SCREEN_HOME);
    }
}
static void onNavWatchlist(lv_event_t*) {
    if (sHomeScr && (sCurrent == SCREEN_HOME || sCurrent == SCREEN_WATCHLIST)) {
        sCurrent = SCREEN_WATCHLIST;
        lv_obj_scroll_to_y(sHomeScr, SCREEN_HEIGHT, LV_ANIM_ON);
    } else {
        showScreen(SCREEN_WATCHLIST);
    }
}
static void onNavSearchList(lv_event_t*) { showScreen(SCREEN_SEARCH_LIST); }

static void onNavWifiFromHome(lv_event_t*) {
    sWifiReturnScreen = SCREEN_HOME;
    showScreen(SCREEN_WIFI);
}

static void onNavWifiFromQr(lv_event_t*) {
    sWifiReturnScreen = SCREEN_QR_SETUP;
    showScreen(SCREEN_WIFI);
}

static void onWifiBack(lv_event_t*) {
    showScreen(gState.wifiConnected ? SCREEN_WATCHLIST : sWifiReturnScreen);
}

static void onToggleSort(lv_event_t*) {
    sSortAsc = !sSortAsc;
    if (gState.lock()) {
        gState.sortWatchlistByChange(sSortAsc);
        gState.unlock();
    }
    if (sWlSortIcon) {
        lv_label_set_text(sWlSortIcon, sSortAsc ? LV_SYMBOL_UP : LV_SYMBOL_DOWN);
    }
    refreshWatchlistRows();
}

static int findRowIdxByFg(lv_obj_t* fg) {
    for (int i = 0; i < sWlRowCount; i++) {
        if (sWlFgs[i] == fg) return i;
    }
    return -1;
}

static int findRowIdxByWrap(lv_obj_t* wrap) {
    for (int i = 0; i < sWlRowCount; i++) {
        if (sWlRows[i] == wrap) return i;
    }
    return -1;
}

static void setWatchlistScrollable(bool en) {
    if (sWlList) {
        if (en) lv_obj_add_flag(sWlList, LV_OBJ_FLAG_SCROLLABLE);
        else lv_obj_clear_flag(sWlList, LV_OBJ_FLAG_SCROLLABLE);
    }
    if (sHomeScr) {
        if (en) lv_obj_add_flag(sHomeScr, LV_OBJ_FLAG_SCROLLABLE);
        else lv_obj_clear_flag(sHomeScr, LV_OBJ_FLAG_SCROLLABLE);
    }
}

static void closeAllSwipes(int exceptIdx = -1) {
    for (int i = 0; i < sWlRowCount; i++) {
        if (i != exceptIdx && sWlFgs[i]) {
            lv_obj_set_x(sWlFgs[i], 0);
        }
    }
    sSwipedIdx = (exceptIdx >= 0 && sSwipedIdx == exceptIdx) ? exceptIdx : -1;
}

static void clearDragVisuals() {
    for (int i = 0; i < sWlRowCount; i++) {
        if (sWlRows[i]) lv_obj_set_style_opa(sWlRows[i], LV_OPA_COVER, 0);
        if (sWlFgs[i]) {
            lv_obj_set_style_bg_color(sWlFgs[i], lv_color_hex(DIME_BG), 0);
            lv_obj_set_style_border_width(sWlFgs[i], 0, 0);
        }
    }
}

static void onWatchlistDeleteBtn(lv_event_t* e) {
    lv_obj_t* btn = lv_event_get_target(e);
    int idx = findRowIdxByWrap(lv_obj_get_parent(btn));
    if (idx >= 0) {
        bool removed = false;
        if (gState.lock()) {
            removed = gState.removeSymbol(idx);
            gState.unlock();
        }
        Serial.printf("[WL] Delete idx=%d removed=%d\n", idx, removed ? 1 : 0);
    }
    sSwipedIdx = -1;
    sDragIdx = -1;
    sRowMode = 0;
    sDeferredWlRefresh = false;
    gState.uiDirtyWatchlist = true;
}

static void onWatchlistRowFgEvent(lv_event_t* e) {
    lv_event_code_t code = lv_event_get_code(e);
    lv_obj_t* fg = lv_event_get_target(e);
    int idx = findRowIdxByFg(fg);
    if (idx < 0) return;

    if (code == LV_EVENT_PRESSED) {
        lv_indev_t* indev = lv_indev_get_act();
        if (indev) lv_indev_get_point(indev, &sTouchStart);
        sRowMode = 0;
        sSuppressClick = false;
    } else if (code == LV_EVENT_LONG_PRESSED) {
        if (sRowMode == 0) {
            sRowMode = 2;
            sDragIdx = idx;
            sSuppressClick = true;
            closeAllSwipes();
            setWatchlistScrollable(false);
            for (int k = 0; k < sWlRowCount; k++) {
                if (sWlRows[k]) lv_obj_set_style_opa(sWlRows[k], (k == idx) ? LV_OPA_COVER : LV_OPA_50, 0);
            }
            if (sWlFgs[idx]) {
                lv_obj_set_style_bg_color(sWlFgs[idx], lv_color_hex(DIME_SURFACE_HIGHEST), 0);
                lv_obj_set_style_border_color(sWlFgs[idx], lv_color_hex(DIME_PRIMARY), 0);
                lv_obj_set_style_border_width(sWlFgs[idx], 1, 0);
            }
            Serial.printf("[WL] Drag start idx=%d\n", idx);
        }
    } else if (code == LV_EVENT_PRESSING) {
        lv_indev_t* indev = lv_indev_get_act();
        if (!indev) return;
        lv_point_t pt;
        lv_indev_get_point(indev, &pt);
        lv_coord_t dx = pt.x - sTouchStart.x;
        lv_coord_t dy = pt.y - sTouchStart.y;

        if (sRowMode == 0 && abs(dx) > 12 && abs(dx) > abs(dy) + 4) {
            sRowMode = 1;
            sSuppressClick = true;
            closeAllSwipes(idx);
            setWatchlistScrollable(false);
        }

        if (sRowMode == 1) {
            int base = (sSwipedIdx == idx) ? -60 : 0;
            int nextX = constrain(base + (int)dx, -60, 0);
            lv_obj_set_x(fg, (lv_coord_t)nextX);
        } else if (sRowMode == 2 && sDragIdx >= 0 && sDragIdx < sWlRowCount) {
            lv_area_t a;
            lv_obj_get_coords(sWlRows[sDragIdx], &a);
            if (pt.y < a.y1 - 6 && sDragIdx > 0) {
                if (gState.lock()) { gState.moveSymbol(sDragIdx, -1); gState.unlock(); }
                lv_obj_swap(sWlRows[sDragIdx], sWlRows[sDragIdx - 1]);
                lv_obj_t* tmpR = sWlRows[sDragIdx]; sWlRows[sDragIdx] = sWlRows[sDragIdx - 1]; sWlRows[sDragIdx - 1] = tmpR;
                lv_obj_t* tmpF = sWlFgs[sDragIdx];  sWlFgs[sDragIdx]  = sWlFgs[sDragIdx - 1];  sWlFgs[sDragIdx - 1]  = tmpF;
                sDragIdx--;
            } else if (pt.y > a.y2 + 6 && sDragIdx < sWlRowCount - 1) {
                if (gState.lock()) { gState.moveSymbol(sDragIdx, +1); gState.unlock(); }
                lv_obj_swap(sWlRows[sDragIdx], sWlRows[sDragIdx + 1]);
                lv_obj_t* tmpR = sWlRows[sDragIdx]; sWlRows[sDragIdx] = sWlRows[sDragIdx + 1]; sWlRows[sDragIdx + 1] = tmpR;
                lv_obj_t* tmpF = sWlFgs[sDragIdx];  sWlFgs[sDragIdx]  = sWlFgs[sDragIdx + 1];  sWlFgs[sDragIdx + 1]  = tmpF;
                sDragIdx++;
            }
        }
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        setWatchlistScrollable(true);
        if (sRowMode == 1) {
            if (lv_obj_get_x(fg) <= -24) {
                lv_obj_set_x(fg, -60);
                sSwipedIdx = idx;
            } else {
                lv_obj_set_x(fg, 0);
                if (sSwipedIdx == idx) sSwipedIdx = -1;
            }
        } else if (sRowMode == 2) {
            clearDragVisuals();
            sDragIdx = -1;
        }
        sRowMode = 0;
        if (sDeferredWlRefresh && sSwipedIdx < 0 && sDragIdx < 0) {
            sDeferredWlRefresh = false;
            gState.uiDirtyWatchlist = true;
        }
    } else if (code == LV_EVENT_SHORT_CLICKED) {
        if (sSuppressClick) return;
        if (sSwipedIdx >= 0) {
            closeAllSwipes();
            if (sDeferredWlRefresh) {
                sDeferredWlRefresh = false;
                gState.uiDirtyWatchlist = true;
            }
            return;
        }
        openDetailForIndex(idx);
    }
}

static void onDetailTfClicked(lv_event_t* e) {
    setDetailTimeframe((int)(intptr_t)lv_event_get_user_data(e));
}

static void onDetailRefresh(lv_event_t*) {
    if (gState.lock()) {
        const char* sym = nullptr;
        if (gState.viewingPreview && gState.previewStock.symbol[0]) {
            sym = gState.previewStock.symbol;
            gState.reqSingleIdx = -1;
        } else if (gState.selectedIndex >= 0 && gState.selectedIndex < gState.stockCount) {
            sym = gState.stocks[gState.selectedIndex].symbol;
            gState.reqSingleIdx = gState.selectedIndex;
        }
        if (sym) {
            strncpy(gState.reqSingleSymbol, sym, sizeof(gState.reqSingleSymbol) - 1);
            gState.reqSingleSymbol[sizeof(gState.reqSingleSymbol) - 1] = '\0';
            gState.reqRefreshSingle = true;
            strncpy(gState.reqDetailSymbol, sym, sizeof(gState.reqDetailSymbol) - 1);
            gState.reqDetailSymbol[sizeof(gState.reqDetailSymbol) - 1] = '\0';
            gState.reqDetailTf = sDetailTf;
            gState.detailChart.loading = true;
            gState.detailChart.ready = false;
            gState.reqDetailChart = true;
        }
        gState.unlock();
    }
    refreshDetailWidgets();
}

static void toastAnimYCb(void* obj, int32_t v) {
    lv_obj_set_y((lv_obj_t*)obj, (lv_coord_t)v);
}

static void toastHideCb(lv_timer_t*) {
    if (sToastObj) {
        lv_anim_del(sToastObj, toastAnimYCb);
        lv_obj_del(sToastObj);
        sToastObj = nullptr;
    }
    sToastTimer = nullptr;
}

static void showTopToast(const char* msg) {
    if (sToastTimer) {
        lv_timer_del(sToastTimer);
        sToastTimer = nullptr;
    }
    if (sToastObj) {
        lv_anim_del(sToastObj, toastAnimYCb);
        lv_obj_del(sToastObj);
        sToastObj = nullptr;
    }

    lv_obj_t* top = lv_layer_top();
    if (!top) return;

    sToastObj = lv_obj_create(top);
    lv_obj_set_size(sToastObj, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(sToastObj, lv_color_hex(DIME_GAIN), 0);
    lv_obj_set_style_bg_opa(sToastObj, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(sToastObj, 0, 0);
    lv_obj_set_style_radius(sToastObj, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_shadow_width(sToastObj, 0, 0);
    lv_obj_set_style_pad_hor(sToastObj, 14, 0);
    lv_obj_set_style_pad_ver(sToastObj, 5, 0);
    lv_obj_clear_flag(sToastObj, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* lbl = lv_label_create(sToastObj);
    lv_label_set_text(lbl, msg);
    lv_obj_set_style_text_font(lbl, &font_thai_13, 0);
    lv_obj_set_style_text_color(lbl, lv_color_hex(0x000000), 0);

    lv_obj_align(sToastObj, LV_ALIGN_TOP_MID, 0, -28);

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, sToastObj);
    lv_anim_set_values(&a, -28, 6);
    lv_anim_set_time(&a, 140);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_set_exec_cb(&a, toastAnimYCb);
    lv_anim_start(&a);

    sToastTimer = lv_timer_create(toastHideCb, 1800, nullptr);
    lv_timer_set_repeat_count(sToastTimer, 1);
}

static void onDetailToggleWatchlist(lv_event_t*) {
    bool didAdd = false;
    if (gState.lock()) {
        if (gState.viewingPreview && gState.previewStock.symbol[0]) {
            int found = gState.findSymbol(gState.previewStock.symbol);
            if (found >= 0) {
                gState.selectedIndex = found;
                gState.viewingPreview = false;
            } else {
                int added = gState.addStockItem(gState.previewStock);
                if (added >= 0) {
                    gState.saveWatchlist();
                    gState.selectedIndex = added;
                    gState.viewingPreview = false;
                    gState.uiDirtyWatchlist = true;
                    didAdd = true;
                    Serial.printf("[WL] Added %s from detail (idx=%d)\n", gState.stocks[added].symbol, added);
                }
            }
        }
        gState.unlock();
    }
    refreshDetailWidgets();
    if (didAdd) showTopToast("เพิ่มรายการโปรดแล้ว");
}

static void setSearchKeyboardVisible(bool visible) {
    if (!sSearchKb || !sSearchResultsCont) return;
    if (visible) {
        lv_obj_clear_flag(sSearchKb, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_size(sSearchResultsCont, SCREEN_WIDTH - 16, 62);
    } else {
        lv_obj_add_flag(sSearchKb, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_size(sSearchResultsCont, SCREEN_WIDTH - 16, 242);
    }
    lv_obj_scroll_to_y(sSearchResultsCont, 0, LV_ANIM_OFF);
    lv_obj_t* scr = lv_obj_get_parent(sSearchResultsCont);
    if (scr) {
        lv_obj_update_layout(scr);
        lv_obj_invalidate(scr);
    }
    Serial.printf("[SEARCH] KB visible=%d rows=%d\n", visible ? 1 : 0, sSearchRowCount);
}

static void updateSearchFilterStyles() {
    for (int i = 0; i < 5; i++) {
        if (!sSearchFilterBtns[i]) continue;
        bool act = (i == sSearchFilter);
        lv_obj_set_style_bg_color(sSearchFilterBtns[i], lv_color_hex(act ? DIME_PRIMARY : DIME_SURFACE_HIGH), 0);
        lv_obj_t* l = lv_obj_get_child(sSearchFilterBtns[i], 0);
        if (l) lv_obj_set_style_text_color(l, lv_color_hex(act ? 0xFFFFFF : DIME_TEXT_MUTED), 0);
    }
}

static void clearLiveSearchState() {
    if (gState.lock()) {
        gState.reqLiveSearch = false;
        gState.liveSearching = false;
        gState.liveSearchDone = false;
        gState.liveSearchCount = 0;
        gState.liveSearchQuery[0] = '\0';
        gState.unlock();
    }
}

static void triggerLiveSearchFromUi(bool foldKeyboard = true) {
    stopSearchDebounceTimer();
    if (foldKeyboard) {
        setSearchKeyboardVisible(false);
    }
    String q(sSearchTa ? lv_textarea_get_text(sSearchTa) : "");
    q.trim();
    q.toUpperCase();
    if (q.length() == 0) {
        clearLiveSearchState();
        refreshSearchResults("");
        return;
    }

    bool shouldReq = false;
    bool alreadyDone = false;
    if (gState.lock()) {
        if (!gState.wifiConnected) {
            gState.unlock();
            refreshSearchResults(q.c_str());
            return;
        }
        if (gState.liveSearchDone && strcasecmp(gState.liveSearchQuery, q.c_str()) == 0) {
            alreadyDone = true;
        } else {
            bool sameActive = (gState.liveSearching || gState.reqLiveSearch) &&
                              strcasecmp(gState.reqLiveSearchQuery, q.c_str()) == 0;
            if (!sameActive) {
                strncpy(gState.reqLiveSearchQuery, q.c_str(), sizeof(gState.reqLiveSearchQuery) - 1);
                gState.reqLiveSearchQuery[sizeof(gState.reqLiveSearchQuery) - 1] = '\0';
                gState.reqLiveSearchFilter = sSearchFilter;
                gState.liveSearching = true;
                gState.liveSearchDone = false;
                gState.liveSearchCount = 0;
                gState.reqLiveSearch = true;
                shouldReq = true;
            }
        }
        gState.unlock();
    }
    if (shouldReq || alreadyDone) {
        refreshSearchResults(q.c_str());
    }
}

static void onSearchDebounceTimer(lv_timer_t*) {
    // Repeat count is 1: LVGL auto-deletes the timer after this callback returns
    sSearchDebounceTimer = nullptr;
    if ((sCurrent == SCREEN_SEARCH_KB || sCurrent == SCREEN_SEARCH_LIST) && sSearchTa) {
        triggerLiveSearchFromUi(false);
    }
}

static void scheduleLiveSearchDebounce(const char* txt) {
    stopSearchDebounceTimer();
    String q(txt ? txt : "");
    q.trim();
    if (q.length() < 2) return;
    bool wifiOk = false;
    if (gState.lock(10)) {
        wifiOk = gState.wifiConnected;
        gState.unlock();
    }
    if (!wifiOk) return;
    sSearchDebounceTimer = lv_timer_create(onSearchDebounceTimer, 650, nullptr);
    if (sSearchDebounceTimer) {
        lv_timer_set_repeat_count(sSearchDebounceTimer, 1);
    }
}

static void onSearchFilterClicked(lv_event_t* e) {
    int f = (int)(intptr_t)lv_event_get_user_data(e);
    if (f < 0 || f > 4) return;
    sSearchFilter = f;
    updateSearchFilterStyles();
    stopSearchDebounceTimer();
    clearLiveSearchState();
    const char* txt = sSearchTa ? lv_textarea_get_text(sSearchTa) : "";
    String q(txt ? txt : "");
    q.trim();
    bool kbHidden = (sSearchKb && lv_obj_has_flag(sSearchKb, LV_OBJ_FLAG_HIDDEN));
    if (kbHidden && q.length() > 0) {
        triggerLiveSearchFromUi(true);
    } else {
        refreshSearchResults(txt);
        scheduleLiveSearchDebounce(txt);
    }
}

static void onSearchTextChanged(lv_event_t* e) {
    lv_obj_t* ta = lv_event_get_target(e);
    const char* txt = lv_textarea_get_text(ta);
    clearLiveSearchState();
    refreshSearchResults(txt);
    scheduleLiveSearchDebounce(txt);
}

static void onSearchTaClicked(lv_event_t*) {
    setSearchKeyboardVisible(true);
}

static void onSearchSubmit(lv_event_t*) {
    triggerLiveSearchFromUi(true);
}

static void onSearchCancelKb(lv_event_t*) {
    setSearchKeyboardVisible(false);
}

static void onSearchClear(lv_event_t*) {
    stopSearchDebounceTimer();
    clearLiveSearchState();
    if (sSearchTa) {
        lv_textarea_set_text(sSearchTa, "");
        refreshSearchResults("");
    }
    setSearchKeyboardVisible(true);
}

static void onSearchRowOpenDetail(lv_event_t* e) {
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (idx < 0 || idx >= sSearchRowCount) return;
    openDetailForSymbol(sSearchRowSyms[idx]);
}

static void onSearchRowToggleWatchlist(lv_event_t* e) {
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (idx < 0 || idx >= sSearchRowCount) return;
    const char* sym = sSearchRowSyms[idx];
    bool nowInWl = false;

    if (gState.lock()) {
        int found = gState.findSymbol(sym);
        if (found >= 0) {
            gState.removeSymbol(found);
            gState.uiDirtyWatchlist = true;
            nowInWl = false;
            Serial.printf("[WL] Removed %s from search\n", sym);
        } else {
            int added = gState.addSymbol(sym, sSearchRowNames[idx], sSearchRowMarkets[idx]);
            if (added >= 0) {
                gState.saveWatchlist();
                gState.reqSingleIdx = added;
                strncpy(gState.reqSingleSymbol, sym, sizeof(gState.reqSingleSymbol) - 1);
                gState.reqSingleSymbol[sizeof(gState.reqSingleSymbol) - 1] = '\0';
                gState.reqRefreshSingle = true;
                gState.uiDirtyWatchlist = true;
                nowInWl = true;
                Serial.printf("[WL] Added %s from search (idx=%d)\n", sym, added);
            }
        }
        gState.unlock();
    }

    lv_obj_t* btn = lv_event_get_target(e);
    lv_obj_t* lbl = lv_obj_get_child(btn, 0);
    if (nowInWl) {
        lv_obj_set_style_bg_color(btn, lv_color_hex(DIME_GAIN_BG), 0);
        if (lbl) {
            lv_label_set_text(lbl, LV_SYMBOL_OK);
            lv_obj_set_style_text_color(lbl, lv_color_hex(DIME_GAIN), 0);
        }
        showTopToast("เพิ่มรายการโปรดแล้ว");
    } else {
        lv_obj_set_style_bg_color(btn, lv_color_hex(DIME_PRIMARY), 0);
        if (lbl) {
            lv_label_set_text(lbl, LV_SYMBOL_PLUS);
            lv_obj_set_style_text_color(lbl, lv_color_hex(0xFFFFFF), 0);
        }
    }
}

static void onSearchKbEvent(lv_event_t* e) {
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_READY) {
        triggerLiveSearchFromUi(true);
    } else if (code == LV_EVENT_CANCEL) {
        setSearchKeyboardVisible(false);
    }
}

// ============================================================
// WI-FI & QR CALLBACKS
// ============================================================
static void triggerWifiConnectNow(const char* pass) {
    if (!sSelectedWifiSsid[0]) return;
    if (gState.lock()) {
        strncpy(gState.reqConnectSsid, sSelectedWifiSsid, sizeof(gState.reqConnectSsid) - 1);
        gState.reqConnectSsid[sizeof(gState.reqConnectSsid) - 1] = '\0';
        strncpy(gState.reqConnectPass, pass ? pass : "", sizeof(gState.reqConnectPass) - 1);
        gState.reqConnectPass[sizeof(gState.reqConnectPass) - 1] = '\0';
        strncpy(gState.wifiTryingSsid, sSelectedWifiSsid, sizeof(gState.wifiTryingSsid) - 1);
        gState.wifiConnecting = true;
        gState.wifiConnectFailed = false;
        gState.reqWifiConnect = true;
        gState.unlock();
    }
}

static void onWifiScanBtn(lv_event_t*) {
    if (gState.lock()) {
        gState.reqWifiScan = true;
        gState.wifiScanning = true;
        gState.unlock();
    }
    gState.uiDirtyWifi = true;
}

static void onWifiItemSelected(lv_event_t* e) {
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    bool secured = true;
    char picked[33] = "";

    if (gState.lock()) {
        if (idx >= 0 && idx < gState.wifiListCount) {
            strncpy(picked, gState.wifiList[idx].ssid, sizeof(picked) - 1);
            secured = gState.wifiList[idx].secured;
        }
        gState.unlock();
    }
    if (!picked[0]) return;

    strncpy(sSelectedWifiSsid, picked, sizeof(sSelectedWifiSsid) - 1);
    sSelectedWifiSsid[sizeof(sSelectedWifiSsid) - 1] = '\0';
    sSelectedWifiSecured = secured;
    Serial.printf("[WIFI-UI] Selected: %s (sec=%d)\n", sSelectedWifiSsid, secured ? 1 : 0);

    if (!sSelectedWifiSecured) {
        triggerWifiConnectNow("");
        gState.uiDirtyWifi = true;
    } else {
        openWifiPasswordModal();
    }
}

static void closeWifiPassOverlay() {
    if (sWifiPassOverlay) {
        lv_obj_del_async(sWifiPassOverlay);
        sWifiPassOverlay = nullptr;
        sWifiPassTa = nullptr;
    }
}

static void submitWifiPassModal(lv_event_t* = nullptr) {
    char passBuf[65] = "";
    if (sWifiPassTa) {
        strncpy(passBuf, lv_textarea_get_text(sWifiPassTa), sizeof(passBuf) - 1);
    }
    triggerWifiConnectNow(passBuf);
    closeWifiPassOverlay();
    gState.uiDirtyWifi = true;
}

static void onWifiPassKbEvent(lv_event_t* e) {
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_READY) submitWifiPassModal();
    else if (code == LV_EVENT_CANCEL) closeWifiPassOverlay();
}

static void onTogglePassMask(lv_event_t* e) {
    sWifiPassMasked = !sWifiPassMasked;
    if (sWifiPassTa) lv_textarea_set_password_mode(sWifiPassTa, sWifiPassMasked);
    lv_obj_t* btn = lv_event_get_target(e);
    lv_obj_t* lbl = lv_obj_get_child(btn, 0);
    if (lbl) lv_label_set_text(lbl, sWifiPassMasked ? LV_SYMBOL_EYE_CLOSE : LV_SYMBOL_EYE_OPEN);
}

static void openWifiPasswordModal() {
    if (sWifiPassOverlay) {
        lv_obj_del(sWifiPassOverlay);
        sWifiPassOverlay = nullptr;
        sWifiPassTa = nullptr;
    }
    sWifiPassMasked = false;
    sWifiPassOverlay = lv_obj_create(lv_layer_top());
    lv_obj_add_style(sWifiPassOverlay, &stBg, 0);
    lv_obj_set_pos(sWifiPassOverlay, 0, 0);
    lv_obj_set_size(sWifiPassOverlay, SCREEN_WIDTH, SCREEN_HEIGHT);
    lv_obj_add_flag(sWifiPassOverlay, LV_OBJ_FLAG_FLOATING);
    lv_obj_move_foreground(sWifiPassOverlay);
    lv_obj_set_flex_flow(sWifiPassOverlay, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(sWifiPassOverlay, 6, 0);
    lv_obj_set_style_pad_gap(sWifiPassOverlay, 5, 0);
    lv_obj_clear_flag(sWifiPassOverlay, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* top = lv_obj_create(sWifiPassOverlay);
    lv_obj_set_size(top, LV_PCT(100), 34);
    lv_obj_set_style_bg_opa(top, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(top, 0, 0);
    lv_obj_set_style_pad_all(top, 0, 0);
    lv_obj_set_flex_flow(top, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(top, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t* lbl = lv_label_create(top);
    lv_label_set_text_fmt(lbl, LV_SYMBOL_WIFI " %s", sSelectedWifiSsid);
    lv_label_set_long_mode(lbl, LV_LABEL_LONG_DOT);
    lv_obj_set_width(lbl, 150);
    lv_obj_set_style_text_font(lbl, &font_thai_13, 0);
    lv_obj_set_style_text_color(lbl, lv_color_hex(DIME_PRIMARY_SOFT), 0);

    lv_obj_t* tBtns = lv_obj_create(top);
    lv_obj_set_size(tBtns, LV_SIZE_CONTENT, 32);
    lv_obj_set_style_bg_opa(tBtns, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(tBtns, 0, 0);
    lv_obj_set_style_pad_all(tBtns, 0, 0);
    lv_obj_set_flex_flow(tBtns, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_gap(tBtns, 4, 0);

    makeIconBtn(tBtns, LV_SYMBOL_EYE_OPEN, 32, onTogglePassMask);
    lv_obj_t* closeBtn = makeIconBtn(tBtns, LV_SYMBOL_CLOSE, 32, [](lv_event_t*) { closeWifiPassOverlay(); });
    lv_obj_set_ext_click_area(closeBtn, 8);

    lv_obj_t* inRow = lv_obj_create(sWifiPassOverlay);
    lv_obj_set_size(inRow, LV_PCT(100), 34);
    lv_obj_set_style_bg_opa(inRow, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(inRow, 0, 0);
    lv_obj_set_style_pad_all(inRow, 0, 0);
    lv_obj_set_flex_flow(inRow, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_gap(inRow, 5, 0);

    sWifiPassTa = lv_textarea_create(inRow);
    lv_obj_set_flex_grow(sWifiPassTa, 1);
    lv_obj_set_height(sWifiPassTa, 34);
    lv_textarea_set_one_line(sWifiPassTa, true);
    lv_textarea_set_password_mode(sWifiPassTa, false);
    lv_textarea_set_placeholder_text(sWifiPassTa, "กรอกรหัสผ่าน Wi-Fi...");
    lv_obj_set_style_bg_color(sWifiPassTa, lv_color_hex(DIME_SURFACE_HIGH), 0);
    lv_obj_set_style_border_color(sWifiPassTa, lv_color_hex(DIME_PRIMARY), 0);
    lv_obj_set_style_text_color(sWifiPassTa, lv_color_hex(DIME_TEXT), 0);
    lv_obj_set_style_radius(sWifiPassTa, 10, 0);
    lv_obj_add_state(sWifiPassTa, LV_STATE_FOCUSED);

    lv_obj_t* btnGo = lv_btn_create(inRow);
    lv_obj_add_style(btnGo, &stBtnPrimary, 0);
    lv_obj_set_size(btnGo, 66, 34);
    lv_obj_t* lGo = lv_label_create(btnGo);
    lv_label_set_text(lGo, "เชื่อมต่อ");
    lv_obj_set_style_text_font(lGo, &font_thai_13, 0);
    lv_obj_center(lGo);
    lv_obj_add_event_cb(btnGo, submitWifiPassModal, LV_EVENT_CLICKED, nullptr);

    lv_obj_t* kb = lv_keyboard_create(sWifiPassOverlay);
    lv_obj_set_size(kb, LV_PCT(100), 226);
    styleDimeKeyboard(kb);
    lv_keyboard_set_mode(kb, LV_KEYBOARD_MODE_TEXT_LOWER);
    lv_keyboard_set_textarea(kb, sWifiPassTa);
    lv_obj_add_event_cb(kb, onWifiPassKbEvent, LV_EVENT_ALL, nullptr);
}

static void onWifiConnectBtn(lv_event_t*) {
    if (!sSelectedWifiSsid[0]) {
        if (gState.lock()) {
            if (gState.wifiListCount > 0) {
                strncpy(sSelectedWifiSsid, gState.wifiList[0].ssid, sizeof(sSelectedWifiSsid) - 1);
                sSelectedWifiSecured = gState.wifiList[0].secured;
            }
            gState.unlock();
        }
        if (!sSelectedWifiSsid[0]) return;
    }
    if (!sSelectedWifiSecured) {
        triggerWifiConnectNow("");
        gState.uiDirtyWifi = true;
    } else {
        openWifiPasswordModal();
    }
}

// ============================================================
// SCREEN 1+2: HOME + WATCHLIST (EXACT Stitch: 240x640 single scroll page)
// Top 240x320: Emerald Dime! BG + Top Bar + silver logo + Search Pill
// Bottom 240x320: Watchlist header (+, Sort) + Asset Rows + Footer hint
// ============================================================
static lv_obj_t* buildHomeScreen() {
    lv_obj_t* scr = lv_obj_create(nullptr);
    lv_obj_add_style(scr, &stBg, 0);
    lv_obj_set_flex_flow(scr, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(scr, 0, 0);
    lv_obj_set_style_pad_gap(scr, 0, 0);
    lv_obj_set_scroll_dir(scr, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(scr, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_scroll_snap_y(scr, LV_SCROLL_SNAP_START);
    sHomeScr = scr;

    // --- TOP SECTION (240x320): Dashboard ---
    lv_obj_t* dashSec = lv_obj_create(scr);
    lv_obj_add_style(dashSec, &stBg, 0);
    lv_obj_set_size(dashSec, SCREEN_WIDTH, SCREEN_HEIGHT);
    lv_obj_set_style_border_color(dashSec, lv_color_hex(DIME_OUTLINE_VARIANT), 0);
    lv_obj_set_style_border_width(dashSec, 1, 0);
    lv_obj_set_style_border_side(dashSec, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_clear_flag(dashSec, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(dashSec, LV_OBJ_FLAG_SCROLL_CHAIN_VER);

    // Top Status Bar (28px, solid #131316, border-b #2E2E34)
    lv_obj_t* bar = lv_obj_create(dashSec);
    lv_obj_set_pos(bar, 0, 0);
    lv_obj_set_size(bar, SCREEN_WIDTH, 28);
    lv_obj_set_style_bg_color(bar, lv_color_hex(DIME_BG), 0);
    lv_obj_set_style_border_color(bar, lv_color_hex(DIME_OUTLINE_VARIANT), 0);
    lv_obj_set_style_border_width(bar, 1, 0);
    lv_obj_set_style_border_side(bar, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_pad_hor(bar, 10, 0);
    lv_obj_set_style_pad_ver(bar, 0, 0);
    lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(bar, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* brandSm = lv_label_create(bar);
    lv_label_set_text(brandSm, "stock! tft");
    lv_obj_set_style_text_font(brandSm, &font_thai_11, 0);
    lv_obj_set_style_text_color(brandSm, lv_color_hex(DIME_TEXT), 0);

    lv_obj_t* icons = lv_obj_create(bar);
    lv_obj_set_size(icons, LV_SIZE_CONTENT, 24);
    lv_obj_set_style_bg_opa(icons, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(icons, 0, 0);
    lv_obj_set_style_pad_all(icons, 0, 0);
    lv_obj_set_flex_flow(icons, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(icons, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_gap(icons, 8, 0);

    lv_obj_t* wifiBtn = lv_btn_create(icons);
    lv_obj_set_style_bg_opa(wifiBtn, LV_OPA_TRANSP, 0);
    lv_obj_set_style_shadow_width(wifiBtn, 0, 0);
    lv_obj_set_style_pad_all(wifiBtn, 2, 0);
    sHomeWifiIcon = lv_label_create(wifiBtn);
    lv_label_set_text(sHomeWifiIcon, LV_SYMBOL_WIFI);
    lv_obj_set_style_text_font(sHomeWifiIcon, &font_thai_13, 0);
    lv_obj_set_style_text_color(sHomeWifiIcon, lv_color_hex(gState.wifiConnected ? DIME_GAIN : DIME_LOSS), 0);
    lv_obj_add_event_cb(wifiBtn, onNavWifiFromHome, LV_EVENT_CLICKED, nullptr);

    // Emerald Wallpaper Background (240x292 below top bar) — tap scrolls to Watchlist
    lv_obj_t* bgImg = lv_img_create(dashSec);
    lv_img_set_src(bgImg, &img_dime_bg);
    lv_obj_set_pos(bgImg, 0, 28);
    lv_obj_add_flag(bgImg, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLL_CHAIN_VER);
    lv_obj_add_event_cb(bgImg, onNavWatchlist, LV_EVENT_CLICKED, nullptr);

    // Centered Brand Logo (exact silver metallic dime! tft PNG) — tap scrolls to Watchlist
    lv_obj_t* logoImg = lv_img_create(dashSec);
    lv_img_set_src(logoImg, &img_dime_logo);
    lv_obj_align(logoImg, LV_ALIGN_CENTER, 0, -14);
    lv_obj_add_flag(logoImg, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLL_CHAIN_VER);
    lv_obj_add_event_cb(logoImg, onNavWatchlist, LV_EVENT_CLICKED, nullptr);

    // Centered Search Pill below logo (exact dashborad/code.html)
    lv_obj_t* searchPill = lv_btn_create(dashSec);
    lv_obj_set_size(searchPill, 214, 34);
    lv_obj_align(searchPill, LV_ALIGN_CENTER, 0, 44);
    lv_obj_set_style_bg_color(searchPill, lv_color_hex(DIME_SURFACE_HIGH), 0);
    lv_obj_set_style_bg_opa(searchPill, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(searchPill, lv_color_hex(DIME_OUTLINE_VARIANT), 0);
    lv_obj_set_style_border_width(searchPill, 1, 0);
    lv_obj_set_style_radius(searchPill, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_shadow_width(searchPill, 0, 0);
    lv_obj_set_style_pad_hor(searchPill, 12, 0);
    lv_obj_set_flex_flow(searchPill, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(searchPill, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_gap(searchPill, 8, 0);
    lv_obj_add_flag(searchPill, LV_OBJ_FLAG_SCROLL_CHAIN_VER);
    lv_obj_add_event_cb(searchPill, onNavSearchList, LV_EVENT_CLICKED, nullptr);

    lv_obj_t* sIcon = lv_label_create(searchPill);
    lv_label_set_text(sIcon, LV_SYMBOL_EDIT);
    lv_obj_set_style_text_font(sIcon, &font_thai_13, 0);
    lv_obj_set_style_text_color(sIcon, lv_color_hex(DIME_PRIMARY_SOFT), 0);

    // --- BOTTOM SECTION (240x320): Watchlist ---
    lv_obj_t* wlSec = lv_obj_create(scr);
    lv_obj_add_style(wlSec, &stBg, 0);
    lv_obj_set_size(wlSec, SCREEN_WIDTH, SCREEN_HEIGHT);
    lv_obj_set_flex_flow(wlSec, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(wlSec, 8, 0);
    lv_obj_set_style_pad_gap(wlSec, 4, 0);
    lv_obj_clear_flag(wlSec, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(wlSec, LV_OBJ_FLAG_SCROLL_CHAIN_VER);

    // Header: Watchlist (tap scrolls back up to Dashboard) + ONLY 2 buttons (+ & Up/Down)
    lv_obj_t* hdr = lv_obj_create(wlSec);
    lv_obj_set_size(hdr, LV_PCT(100), 34);
    lv_obj_set_style_bg_opa(hdr, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_color(hdr, lv_color_hex(DIME_OUTLINE_VARIANT), 0);
    lv_obj_set_style_border_width(hdr, 1, 0);
    lv_obj_set_style_border_side(hdr, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_pad_all(hdr, 0, 0);
    lv_obj_set_style_pad_bottom(hdr, 4, 0);
    lv_obj_set_flex_flow(hdr, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(hdr, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(hdr, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* titleBtn = lv_btn_create(hdr);
    lv_obj_set_style_bg_opa(titleBtn, LV_OPA_TRANSP, 0);
    lv_obj_set_style_shadow_width(titleBtn, 0, 0);
    lv_obj_set_style_pad_all(titleBtn, 2, 0);
    lv_obj_t* title = lv_label_create(titleBtn);
    lv_label_set_text(title, "รายการโปรด");
    lv_obj_set_style_text_font(title, &font_thai_16, 0);
    lv_obj_set_style_text_color(title, lv_color_hex(DIME_TEXT), 0);
    lv_obj_add_event_cb(titleBtn, onNavHome, LV_EVENT_CLICKED, nullptr);

    lv_obj_t* hRight = lv_obj_create(hdr);
    lv_obj_set_size(hRight, LV_SIZE_CONTENT, 28);
    lv_obj_set_style_bg_opa(hRight, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(hRight, 0, 0);
    lv_obj_set_style_pad_all(hRight, 0, 0);
    lv_obj_set_flex_flow(hRight, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_gap(hRight, 6, 0);

    makeIconBtn(hRight, LV_SYMBOL_PLUS, 28, onNavSearchList);

    lv_obj_t* sortBtn = makeIconBtn(hRight, sSortAsc ? LV_SYMBOL_UP : LV_SYMBOL_DOWN, 28, onToggleSort);
    sWlSortIcon = lv_obj_get_child(sortBtn, 0);

    // Asset List
    sWlList = lv_obj_create(wlSec);
    lv_obj_set_size(sWlList, LV_PCT(100), 266);
    lv_obj_set_style_bg_opa(sWlList, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(sWlList, 0, 0);
    lv_obj_set_style_pad_all(sWlList, 0, 0);
    lv_obj_set_style_pad_gap(sWlList, 0, 0);
    lv_obj_set_flex_flow(sWlList, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(sWlList, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(sWlList, LV_SCROLLBAR_MODE_OFF);
    lv_obj_add_flag(sWlList, LV_OBJ_FLAG_SCROLL_CHAIN_VER);

    refreshWatchlistRows();
    return scr;
}

// ============================================================
// SCREEN 2: WATCHLIST (EXACT Stitch: dashbored/code.html)
// Top Bar: Watchlist | [+], [Up/Down]
// Rows: Symbol + Exchange | Middle Sparkline | Price + %
// Footer: Hold: Reorder - Tap: Chart
// ============================================================
static void getAssetBadgeStyle(const StockItem& st, const char*& outText, uint32_t& outBg, uint32_t& outFg) {
    if (strcasecmp(st.symbol, "MTS-GOLD") == 0) {
        outText = "ทองคำไทย";
        outBg = 0x3A2D12;
        outFg = 0xF6C95E;
        return;
    }

    const CatalogAsset* cat = nullptr;
    for (int i = 0; i < SEARCH_CATALOG_COUNT; i++) {
        if (strcasecmp(SEARCH_CATALOG[i].symbol, st.symbol) == 0) {
            cat = &SEARCH_CATALOG[i];
            break;
        }
    }

    if (strcasecmp(st.symbol, "GC=F") == 0 || (cat && strstr(cat->kind, "ทองคำ") != nullptr)) {
        outText = "ทองคำ";
        outBg = 0x3A2D12;
        outFg = 0xF6C95E;
    } else if (strcmp(st.exchange, "CRYPTO") == 0 || strstr(st.symbol, "-USD") != nullptr) {
        outText = "คริปโต";
        outBg = 0x2E2242;
        outFg = 0xC9A8FF;
    } else if (cat && strstr(cat->kind, "กองทุน") != nullptr) {
        outText = "กองทุน ETF";
        outBg = 0x1D2C44;
        outFg = 0x98C5FF;
    } else if (strcmp(st.exchange, "SET") == 0 || strstr(st.symbol, ".BK") != nullptr || (cat && cat->isThai)) {
        outText = "หุ้นไทย";
        outBg = 0x1E2E42;
        outFg = 0x9AC8FF;
    } else {
        outText = "หุ้นสหรัฐฯ";
        outBg = 0x2D2448;
        outFg = 0xD4C4FF;
    }
}

static void refreshWatchlistRows() {
    if (!sWlList) return;
    lv_obj_clean(sWlList);
    for (int i = 0; i < MAX_WATCHLIST_ITEMS; i++) {
        sWlRows[i] = nullptr;
        sWlFgs[i] = nullptr;
    }
    sWlRowCount = 0;
    sSwipedIdx = -1;
    sDragIdx = -1;
    sRowMode = 0;
    sDeferredWlRefresh = false;

    StockItem snap[MAX_WATCHLIST_ITEMS];
    int count = 0;

    if (gState.lock()) {
        count = gState.stockCount;
        if (count > 0) memcpy(snap, gState.stocks, sizeof(StockItem) * count);
        gState.unlock();
    }

    if (count == 0) {
        lv_obj_t* emptyBox = lv_obj_create(sWlList);
        lv_obj_set_size(emptyBox, LV_PCT(100), 220);
        lv_obj_add_style(emptyBox, &stTranspBox, 0);
        lv_obj_set_flex_flow(emptyBox, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(emptyBox, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_gap(emptyBox, 8, 0);
        lv_obj_clear_flag(emptyBox, LV_OBJ_FLAG_SCROLLABLE);

        lv_obj_t* eTitle = lv_label_create(emptyBox);
        lv_label_set_text(eTitle, "ยังไม่มีรายการโปรด");
        lv_obj_set_style_text_font(eTitle, &font_thai_16, 0);
        lv_obj_set_style_text_color(eTitle, lv_color_hex(DIME_TEXT), 0);

        lv_obj_t* eSub = lv_label_create(emptyBox);
        lv_label_set_text(eSub, "กด + หรือค้นหาหุ้นเพื่อเพิ่ม");
        lv_obj_set_style_text_font(eSub, &font_thai_11, 0);
        lv_obj_set_style_text_color(eSub, lv_color_hex(DIME_TEXT_MUTED), 0);

        lv_obj_t* eBtn = lv_btn_create(emptyBox);
        lv_obj_add_style(eBtn, &stBtnPrimary, 0);
        lv_obj_set_size(eBtn, 128, 34);
        lv_obj_t* eBtnLbl = lv_label_create(eBtn);
        lv_label_set_text(eBtnLbl, LV_SYMBOL_PLUS " ค้นหาหุ้น");
        lv_obj_set_style_text_font(eBtnLbl, &font_thai_13, 0);
        lv_obj_center(eBtnLbl);
        lv_obj_add_event_cb(eBtn, onNavSearchList, LV_EVENT_CLICKED, nullptr);
        return;
    }

    for (int i = 0; i < count; i++) {
        const StockItem& st = snap[i];
        bool isUp = st.changePct > 0.005f;
        bool isDown = st.changePct < -0.005f;
        uint32_t trendHex = isUp ? DIME_GAIN : (isDown ? DIME_LOSS : DIME_OUTLINE);

        const char* badgeText = "หุ้นสหรัฐฯ";
        uint32_t badgeBg = 0x2D2448;
        uint32_t badgeFg = 0xD4C4FF;
        getAssetBadgeStyle(st, badgeText, badgeBg, badgeFg);

        bool showExt = (st.valid && st.hasExtPrice && st.extPrice > 0.0f);

        // Outer row wrapper (no flex layout so Delete button sits directly behind sliding panel)
        lv_obj_t* rowWrap = lv_obj_create(sWlList);
        lv_obj_set_size(rowWrap, LV_PCT(100), 72);
        lv_obj_set_style_bg_color(rowWrap, lv_color_hex(DIME_BG), 0);
        lv_obj_set_style_border_color(rowWrap, lv_color_hex(DIME_OUTLINE_VARIANT), 0);
        lv_obj_set_style_border_width(rowWrap, 1, 0);
        lv_obj_set_style_border_side(rowWrap, LV_BORDER_SIDE_BOTTOM, 0);
        lv_obj_set_style_radius(rowWrap, 0, 0);
        lv_obj_set_style_pad_all(rowWrap, 0, 0);
        lv_obj_clear_flag(rowWrap, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(rowWrap, LV_OBJ_FLAG_SCROLL_CHAIN_VER);

        // Behind right: red Delete button revealed on swipe left
        lv_obj_t* delBtn = lv_btn_create(rowWrap);
        lv_obj_set_size(delBtn, 60, 70);
        lv_obj_align(delBtn, LV_ALIGN_RIGHT_MID, 0, 0);
        lv_obj_set_style_bg_color(delBtn, lv_color_hex(DIME_LOSS), 0);
        lv_obj_set_style_bg_opa(delBtn, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(delBtn, 0, 0);
        lv_obj_set_style_shadow_width(delBtn, 0, 0);
        lv_obj_set_style_border_width(delBtn, 0, 0);
        lv_obj_set_style_pad_all(delBtn, 0, 0);
        lv_obj_set_flex_flow(delBtn, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(delBtn, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_gap(delBtn, 2, 0);
        lv_obj_add_event_cb(delBtn, onWatchlistDeleteBtn, LV_EVENT_CLICKED, nullptr);

        lv_obj_t* delIc = lv_label_create(delBtn);
        lv_label_set_text(delIc, LV_SYMBOL_TRASH);
        lv_obj_set_style_text_font(delIc, &font_thai_13, 0);
        lv_obj_set_style_text_color(delIc, lv_color_hex(0xFFFFFF), 0);

        lv_obj_t* delTx = lv_label_create(delBtn);
        lv_label_set_text(delTx, "ลบ");
        lv_obj_set_style_text_font(delTx, &font_thai_11, 0);
        lv_obj_set_style_text_color(delTx, lv_color_hex(0xFFFFFF), 0);

        // Foreground sliding row panel (Dime! style card: badge + ข้ามวัน top | ticker + area spark + price/% pill bottom)
        lv_obj_t* rowFg = lv_obj_create(rowWrap);
        lv_obj_set_size(rowFg, LV_PCT(100), 70);
        lv_obj_set_pos(rowFg, 0, 0);
        lv_obj_set_style_bg_color(rowFg, lv_color_hex(DIME_BG), 0);
        lv_obj_set_style_bg_opa(rowFg, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(rowFg, 0, 0);
        lv_obj_set_style_radius(rowFg, 0, 0);
        lv_obj_set_style_pad_hor(rowFg, 2, 0);
        lv_obj_set_style_pad_ver(rowFg, 3, 0);
        lv_obj_set_style_pad_gap(rowFg, 2, 0);
        lv_obj_set_flex_flow(rowFg, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(rowFg, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
        lv_obj_clear_flag(rowFg, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(rowFg, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLL_CHAIN_VER);
        lv_obj_add_event_cb(rowFg, onWatchlistRowFgEvent, LV_EVENT_ALL, nullptr);

        // Top mini-row: category pill left + ข้ามวัน price % right
        lv_obj_t* topRow = lv_obj_create(rowFg);
        lv_obj_set_size(topRow, LV_PCT(100), 18);
        lv_obj_add_style(topRow, &stTranspBox, 0);
        lv_obj_set_flex_flow(topRow, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(topRow, showExt ? LV_FLEX_ALIGN_SPACE_BETWEEN : LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_clear_flag(topRow, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

        lv_obj_t* catPill = lv_obj_create(topRow);
        lv_obj_set_size(catPill, LV_SIZE_CONTENT, 17);
        lv_obj_set_style_bg_color(catPill, lv_color_hex(badgeBg), 0);
        lv_obj_set_style_bg_opa(catPill, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(catPill, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_border_width(catPill, 0, 0);
        lv_obj_set_style_pad_hor(catPill, 6, 0);
        lv_obj_set_style_pad_ver(catPill, 1, 0);
        lv_obj_clear_flag(catPill, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

        lv_obj_t* catLbl = lv_label_create(catPill);
        lv_label_set_text(catLbl, badgeText);
        lv_obj_set_style_text_font(catLbl, &font_thai_11, 0);
        lv_obj_set_style_text_color(catLbl, lv_color_hex(badgeFg), 0);
        lv_obj_center(catLbl);

        if (showExt) {
            char extPBuf[20];
            formatPrice(st.extPrice, extPBuf, sizeof(extPBuf));
            bool extUp = (st.extChangePct >= 0.0f);
            char extBuf[96];
            snprintf(extBuf, sizeof(extBuf), "#9E9EA7 ข้ามวัน# #F3F0F4 %s# #%s %s %.2f%%#",
                     extPBuf,
                     extUp ? "3AE36A" : "F25C6E",
                     extUp ? LV_SYMBOL_UP : LV_SYMBOL_DOWN,
                     fabsf(st.extChangePct));
            lv_obj_t* extLbl = lv_label_create(topRow);
            lv_label_set_recolor(extLbl, true);
            lv_label_set_text(extLbl, extBuf);
            lv_obj_set_style_text_font(extLbl, &font_thai_11, 0);
        }

        // Bottom main-row: Ticker left | Area sparkline middle | Price + % pill right
        lv_obj_t* botRow = lv_obj_create(rowFg);
        lv_obj_set_size(botRow, LV_PCT(100), 44);
        lv_obj_add_style(botRow, &stTranspBox, 0);
        lv_obj_set_flex_flow(botRow, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(botRow, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_clear_flag(botRow, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

        // Left: Ticker symbol (no logo)
        lv_obj_t* leftBox = lv_obj_create(botRow);
        lv_obj_set_size(leftBox, 68, 44);
        lv_obj_add_style(leftBox, &stTranspBox, 0);
        lv_obj_set_flex_flow(leftBox, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(leftBox, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
        lv_obj_clear_flag(leftBox, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

        lv_obj_t* lSym = lv_label_create(leftBox);
        lv_label_set_text(lSym, st.symbol);
        lv_label_set_long_mode(lSym, LV_LABEL_LONG_CLIP);
        lv_obj_set_width(lSym, 68);
        lv_obj_set_style_text_font(lSym, (strlen(st.symbol) <= 5) ? &font_thai_16 : &font_thai_13, 0);
        lv_obj_set_style_text_color(lSym, lv_color_hex(DIME_TEXT), 0);

        if (strcasecmp(st.symbol, "MTS-GOLD") == 0) {
            lv_obj_t* lSub = lv_label_create(leftBox);
            lv_label_set_text(lSub, "แม่ทองสุก");
            lv_obj_set_style_text_font(lSub, &font_thai_11, 0);
            lv_obj_set_style_text_color(lSub, lv_color_hex(DIME_TEXT_MUTED), 0);
        }

        // Middle: Area-gradient Sparkline (52x28)
        lv_obj_t* sp = lv_chart_create(botRow);
        lv_obj_set_size(sp, 52, 28);
        lv_chart_set_type(sp, LV_CHART_TYPE_LINE);
        lv_chart_set_div_line_count(sp, 0, 0);
        lv_obj_set_style_bg_opa(sp, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(sp, 0, 0);
        lv_obj_set_style_pad_all(sp, 1, 0);
        lv_obj_set_style_line_width(sp, 2, LV_PART_ITEMS);
        lv_obj_set_style_size(sp, 0, LV_PART_INDICATOR);
        lv_obj_clear_flag(sp, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_event_cb(sp, onSparklineAreaDraw, LV_EVENT_DRAW_PART_BEGIN, nullptr);

        uint8_t nPts = st.sparkCount >= 2 ? st.sparkCount : 4;
        lv_chart_set_point_count(sp, nPts);
        lv_chart_series_t* ser = lv_chart_add_series(sp, lv_color_hex(trendHex), LV_CHART_AXIS_PRIMARY_Y);
        lv_chart_set_range(sp, LV_CHART_AXIS_PRIMARY_Y, 0, 100);

        if (st.sparkCount >= 2) {
            float mn = st.sparkline[0], mx = st.sparkline[0];
            for (uint8_t k = 1; k < st.sparkCount; k++) {
                if (st.sparkline[k] < mn) mn = st.sparkline[k];
                if (st.sparkline[k] > mx) mx = st.sparkline[k];
            }
            float span = (mx - mn < 0.0001f) ? 1.0f : (mx - mn);
            for (uint8_t k = 0; k < st.sparkCount; k++) {
                lv_coord_t y = (lv_coord_t)(((st.sparkline[k] - mn) / span) * 82.0f + 10.0f);
                lv_chart_set_value_by_id(sp, ser, k, y);
            }
        } else {
            for (uint8_t k = 0; k < 4; k++) lv_chart_set_value_by_id(sp, ser, k, 50);
        }

        // Right: Price + Currency stacked above rounded % pill badge
        lv_obj_t* rightBox = lv_obj_create(botRow);
        lv_obj_set_size(rightBox, 98, 44);
        lv_obj_add_style(rightBox, &stTranspBox, 0);
        lv_obj_set_flex_flow(rightBox, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(rightBox, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
        lv_obj_set_style_pad_gap(rightBox, 2, 0);
        lv_obj_clear_flag(rightBox, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

        lv_obj_t* priceRow = lv_obj_create(rightBox);
        lv_obj_set_size(priceRow, LV_PCT(100), 21);
        lv_obj_add_style(priceRow, &stTranspBox, 0);
        lv_obj_set_flex_flow(priceRow, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(priceRow, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
        lv_obj_set_style_pad_gap(priceRow, 3, 0);
        lv_obj_clear_flag(priceRow, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

        char pBuf[20];
        formatPrice(st.price, pBuf, sizeof(pBuf));
        lv_obj_t* lPrice = lv_label_create(priceRow);
        lv_label_set_text(lPrice, pBuf);
        lv_obj_set_style_text_font(lPrice, (strlen(pBuf) <= 6) ? &font_thai_16 : &font_thai_13, 0);
        lv_obj_set_style_text_color(lPrice, lv_color_hex(DIME_TEXT), 0);

        lv_obj_t* lCur = lv_label_create(priceRow);
        lv_label_set_text(lCur, st.currency[0] ? st.currency : "USD");
        lv_obj_set_style_text_font(lCur, &font_thai_11, 0);
        lv_obj_set_style_text_color(lCur, lv_color_hex(0xC8C8D2), 0);

        lv_obj_t* pctPill = lv_obj_create(rightBox);
        lv_obj_set_size(pctPill, LV_SIZE_CONTENT, 19);
        lv_obj_set_style_min_width(pctPill, 56, 0);
        uint32_t pillBg = DIME_SURFACE_HIGH;
        uint32_t pillFg = DIME_TEXT_MUTED;
        char cBuf[40];
        if (!st.valid) {
            snprintf(cBuf, sizeof(cBuf), "โหลด...");
        } else if (isUp) {
            pillBg = 0x10341E;
            pillFg = DIME_GAIN;
            snprintf(cBuf, sizeof(cBuf), LV_SYMBOL_UP " %.2f%%", fabsf(st.changePct));
        } else if (isDown) {
            pillBg = 0x3A1620;
            pillFg = DIME_LOSS;
            snprintf(cBuf, sizeof(cBuf), LV_SYMBOL_DOWN " %.2f%%", fabsf(st.changePct));
        } else {
            snprintf(cBuf, sizeof(cBuf), "0.00%%");
        }
        lv_obj_set_style_bg_color(pctPill, lv_color_hex(pillBg), 0);
        lv_obj_set_style_bg_opa(pctPill, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(pctPill, 5, 0);
        lv_obj_set_style_border_width(pctPill, 0, 0);
        lv_obj_set_style_pad_hor(pctPill, 6, 0);
        lv_obj_set_style_pad_ver(pctPill, 1, 0);
        lv_obj_clear_flag(pctPill, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

        lv_obj_t* lChg = lv_label_create(pctPill);
        lv_label_set_text(lChg, cBuf);
        lv_obj_set_style_text_font(lChg, &font_thai_11, 0);
        lv_obj_set_style_text_color(lChg, lv_color_hex(pillFg), 0);
        lv_obj_center(lChg);

        sWlRows[i] = rowWrap;
        sWlFgs[i] = rowFg;
    }
    sWlRowCount = count;
}

// ============================================================
// SCREEN 3: STOCK DETAIL (EXACT Stitch: _2/code.html)
// ============================================================
static void refreshDetailWidgets() {
    if (!sDetPriceLbl || !sDetChart || !sDetSeries) return;

    bool hasStock = false;
    bool inWatchlist = false;

    if (gState.lock()) {
        if (gState.viewingPreview && gState.previewStock.symbol[0]) {
            sCachedStock = gState.previewStock;
            hasStock = true;
            inWatchlist = (gState.findSymbol(sCachedStock.symbol) >= 0);
        } else if (gState.selectedIndex >= 0 && gState.selectedIndex < gState.stockCount) {
            sCachedStock = gState.stocks[gState.selectedIndex];
            hasStock = true;
            inWatchlist = true;
        }
        sCachedChart = gState.detailChart;
        sCachedFx = gState.usdThbRate;
        gState.unlock();
    }
    if (!hasStock) return;

    const StockItem& st = sCachedStock;
    const DetailChartData& cd = sCachedChart;

    if (sDetWlBtn && sDetWlLbl) {
        lv_label_set_text(sDetWlLbl, LV_SYMBOL_PLUS);
        lv_obj_set_style_border_width(sDetWlBtn, 1, 0);
        lv_obj_set_style_border_color(sDetWlBtn, lv_color_hex(DIME_OUTLINE_VARIANT), 0);
        if (inWatchlist) {
            lv_obj_set_style_bg_color(sDetWlBtn, lv_color_hex(DIME_SURFACE_HIGHEST), 0);
            lv_obj_set_style_text_color(sDetWlLbl, lv_color_hex(0x6E6E77), 0);
            lv_obj_add_state(sDetWlBtn, LV_STATE_DISABLED);
            lv_obj_clear_flag(sDetWlBtn, LV_OBJ_FLAG_CLICKABLE);
        } else {
            lv_obj_set_style_bg_color(sDetWlBtn, lv_color_hex(0x000000), 0);
            lv_obj_set_style_text_color(sDetWlLbl, lv_color_hex(0xFFFFFF), 0);
            lv_obj_clear_state(sDetWlBtn, LV_STATE_DISABLED);
            lv_obj_add_flag(sDetWlBtn, LV_OBJ_FLAG_CLICKABLE);
        }
    }

    for (int i = 0; i < 6; i++) {
        if (!sDetTfBtns[i]) continue;
        bool act = (i == sDetailTf);
        lv_obj_set_style_bg_color(sDetTfBtns[i], lv_color_hex(act ? DIME_PRIMARY : DIME_SURFACE), 0);
        lv_obj_t* l = lv_obj_get_child(sDetTfBtns[i], 0);
        if (l) lv_obj_set_style_text_color(l, lv_color_hex(act ? 0xFFFFFF : DIME_TEXT_MUTED), 0);
    }

    bool useDetail = cd.ready &&
                     strcasecmp(cd.symbol, st.symbol) == 0 &&
                     cd.tfIndex == sDetailTf &&
                     cd.count >= 2;

    // Skip overwriting header labels while user is actively scrubbing the chart
    if (sScrubIdx < 0) {
        restoreDetailHeaderFromCache();
    }

    char prevBuf[20];
    formatPrice(st.prevClose, prevBuf, sizeof(prevBuf));
    lv_label_set_text_fmt(sDetPrevValLbl, "%s %s", prevBuf, st.currency[0] ? st.currency : "USD");

    uint32_t dayCol = (st.changePct >= 0.0f) ? DIME_GAIN : DIME_LOSS;
    if (useDetail) {
        uint32_t tfCol = (cd.tfChangePct >= 0.0f) ? DIME_GAIN : DIME_LOSS;
        lv_chart_set_series_color(sDetChart, sDetSeries, lv_color_hex(tfCol));
        lv_chart_set_point_count(sDetChart, cd.count);
        lv_chart_set_range(sDetChart, LV_CHART_AXIS_PRIMARY_Y, 0, 100);
        float span = (cd.maxVal - cd.minVal < 0.0001f) ? 1.0f : (cd.maxVal - cd.minVal);
        for (uint8_t k = 0; k < cd.count; k++) {
            lv_coord_t y = (lv_coord_t)(((cd.points[k] - cd.minVal) / span) * CHART_Y_SPAN + CHART_Y_BASE);
            lv_chart_set_value_by_id(sDetChart, sDetSeries, k, y);
        }
        lv_chart_refresh(sDetChart);

        // Populate dynamic Thai time / date / month X-axis ticks
        int tickCnt = (sDetailTf == 0 || sDetailTf == 1) ? 4 : ((sDetailTf == 5) ? 5 : 6);
        for (int i = 0; i < 6; i++) {
            if (!sDetAxisLbls[i]) continue;
            if (i < tickCnt) {
                int srcIdx = (tickCnt > 1) ? (i * (cd.count - 1)) / (tickCnt - 1) : 0;
                char aBuf[20] = "";
                formatThaiAxisTick(cd.timestamps[srcIdx], cd.tfIndex, aBuf, sizeof(aBuf));
                lv_label_set_text(sDetAxisLbls[i], aBuf);
                lv_obj_clear_flag(sDetAxisLbls[i], LV_OBJ_FLAG_HIDDEN);
            } else {
                lv_obj_add_flag(sDetAxisLbls[i], LV_OBJ_FLAG_HIDDEN);
            }
        }
    } else {
        if (st.sparkCount >= 2) {
            lv_chart_set_series_color(sDetChart, sDetSeries, lv_color_hex(dayCol));
            lv_chart_set_point_count(sDetChart, st.sparkCount);
            lv_chart_set_range(sDetChart, LV_CHART_AXIS_PRIMARY_Y, 0, 100);
            float mn = st.sparkline[0], mx = st.sparkline[0];
            for (uint8_t k = 1; k < st.sparkCount; k++) {
                if (st.sparkline[k] < mn) mn = st.sparkline[k];
                if (st.sparkline[k] > mx) mx = st.sparkline[k];
            }
            float span = (mx - mn < 0.0001f) ? 1.0f : (mx - mn);
            for (uint8_t k = 0; k < st.sparkCount; k++) {
                lv_coord_t y = (lv_coord_t)(((st.sparkline[k] - mn) / span) * CHART_Y_SPAN + CHART_Y_BASE);
                lv_chart_set_value_by_id(sDetChart, sDetSeries, k, y);
            }
            lv_chart_refresh(sDetChart);
        }
        for (int i = 0; i < 6; i++) {
            if (!sDetAxisLbls[i]) continue;
            if (i == 0 && cd.loading) {
                lv_label_set_text(sDetAxisLbls[i], "กำลังโหลดกราฟ...");
                lv_obj_clear_flag(sDetAxisLbls[i], LV_OBJ_FLAG_HIDDEN);
            } else {
                lv_label_set_text(sDetAxisLbls[i], "");
                lv_obj_add_flag(sDetAxisLbls[i], LV_OBJ_FLAG_HIDDEN);
            }
        }
    }

    if (sDetBottomTitleLbl) {
        lv_label_set_text(sDetBottomTitleLbl, (useDetail && sDetailTf > 0) ? "ช่วงราคา" : "ช่วงราคาวัน");
    }
    if (sDetBottomValLbl) {
        char hiB[16], loB[16];
        if (useDetail && sDetailTf > 0) {
            formatPrice(cd.maxVal, hiB, sizeof(hiB));
            formatPrice(cd.minVal, loB, sizeof(loB));
        } else {
            formatPrice(st.high, hiB, sizeof(hiB));
            formatPrice(st.low, loB, sizeof(loB));
        }
        lv_label_set_text_fmt(sDetBottomValLbl, "%s - %s", loB, hiB);
    }
}

static lv_obj_t* buildDetailScreen() {
    StockItem st;
    memset(&st, 0, sizeof(st));
    if (gState.lock()) {
        if (gState.viewingPreview && gState.previewStock.symbol[0]) {
            st = gState.previewStock;
        } else if (gState.selectedIndex >= 0 && gState.selectedIndex < gState.stockCount) {
            st = gState.stocks[gState.selectedIndex];
        }
        gState.unlock();
    }

    lv_obj_t* scr = lv_obj_create(nullptr);
    lv_obj_add_style(scr, &stBg, 0);
    lv_obj_set_flex_flow(scr, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(scr, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_all(scr, 8, 0);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    // Header Block (matching _2/code.html lines 110-148)
    lv_obj_t* hdr = lv_obj_create(scr);
    lv_obj_set_size(hdr, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(hdr, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(hdr, 0, 0);
    lv_obj_set_style_pad_all(hdr, 0, 0);
    lv_obj_set_flex_flow(hdr, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_gap(hdr, 4, 0);
    lv_obj_clear_flag(hdr, LV_OBJ_FLAG_SCROLLABLE);

    // Row 1: < Symbol | Refresh/Market
    lv_obj_t* r1 = lv_obj_create(hdr);
    lv_obj_set_size(r1, LV_PCT(100), 30);
    lv_obj_set_style_bg_opa(r1, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(r1, 0, 0);
    lv_obj_set_style_pad_all(r1, 0, 0);
    lv_obj_set_flex_flow(r1, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(r1, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(r1, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* backRow = lv_btn_create(r1);
    lv_obj_set_size(backRow, LV_SIZE_CONTENT, 30);
    lv_obj_set_style_bg_color(backRow, lv_color_hex(DIME_SURFACE_HIGH), 0);
    lv_obj_set_style_bg_opa(backRow, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(backRow, 0, 0);
    lv_obj_set_style_radius(backRow, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_shadow_width(backRow, 0, 0);
    lv_obj_set_style_pad_hor(backRow, 10, 0);
    lv_obj_set_style_pad_ver(backRow, 4, 0);
    lv_obj_set_ext_click_area(backRow, 8);
    lv_obj_t* symLbl = lv_label_create(backRow);
    lv_label_set_text_fmt(symLbl, "#F3F0F4 " LV_SYMBOL_LEFT "#  #B39CFF %s#", st.symbol);
    lv_label_set_recolor(symLbl, true);
    lv_obj_set_style_text_font(symLbl, &font_thai_16, 0);
    lv_obj_center(symLbl);
    lv_obj_add_event_cb(backRow, onNavWatchlist, LV_EVENT_CLICKED, nullptr);

    lv_obj_t* r1Right = lv_obj_create(r1);
    lv_obj_set_size(r1Right, LV_SIZE_CONTENT, 30);
    lv_obj_add_style(r1Right, &stTranspBox, 0);
    lv_obj_set_flex_flow(r1Right, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(r1Right, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_gap(r1Right, 4, 0);

    lv_obj_t* refBtn = makeIconBtn(r1Right, LV_SYMBOL_REFRESH, 30, onDetailRefresh);
    lv_obj_set_style_radius(refBtn, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_text_color(lv_obj_get_child(refBtn, 0), lv_color_hex(DIME_TEXT_MUTED), 0);
    lv_obj_set_ext_click_area(refBtn, 6);

    // Row 2: Price + USD ~ THB inline
    lv_obj_t* r2 = lv_obj_create(hdr);
    lv_obj_set_size(r2, LV_PCT(100), 24);
    lv_obj_set_style_bg_opa(r2, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(r2, 0, 0);
    lv_obj_set_style_pad_all(r2, 0, 0);
    lv_obj_set_flex_flow(r2, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(r2, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
    lv_obj_set_style_pad_gap(r2, 6, 0);

    sDetPriceLbl = lv_label_create(r2);
    lv_obj_set_style_text_font(sDetPriceLbl, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(sDetPriceLbl, lv_color_hex(DIME_TEXT), 0);

    sDetThbLbl = lv_label_create(r2);
    lv_obj_set_style_text_font(sDetThbLbl, &font_thai_11, 0);
    lv_obj_set_style_text_color(sDetThbLbl, lv_color_hex(DIME_TEXT_MUTED), 0);

    // Row 3: Market status + green dot
    lv_obj_t* r3 = lv_obj_create(hdr);
    lv_obj_set_size(r3, LV_PCT(100), 14);
    lv_obj_set_style_bg_opa(r3, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(r3, 0, 0);
    lv_obj_set_style_pad_all(r3, 0, 0);
    lv_obj_set_flex_flow(r3, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(r3, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_gap(r3, 6, 0);

    sDetTimeLbl = lv_label_create(r3);
    lv_label_set_text_fmt(sDetTimeLbl, "%s: ช่วงซื้อขายข้ามวัน", st.exchange[0] ? st.exchange : "US");
    lv_obj_set_style_text_font(sDetTimeLbl, &font_thai_11, 0);
    lv_obj_set_style_text_color(sDetTimeLbl, lv_color_hex(DIME_TEXT_MUTED), 0);

    lv_obj_t* dot = lv_obj_create(r3);
    lv_obj_set_size(dot, 6, 6);
    lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(dot, lv_color_hex(DIME_GAIN), 0);
    lv_obj_set_style_border_width(dot, 0, 0);

    // Row 5: Today % left | Prev Close right
    lv_obj_t* r5 = lv_obj_create(hdr);
    lv_obj_set_size(r5, LV_PCT(100), 26);
    lv_obj_set_style_bg_opa(r5, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(r5, 0, 0);
    lv_obj_set_style_pad_all(r5, 0, 0);
    lv_obj_set_flex_flow(r5, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(r5, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);

    sDetDayChgLbl = lv_label_create(r5);
    lv_obj_set_style_text_font(sDetDayChgLbl, &font_thai_13, 0);

    lv_obj_t* r5R = lv_obj_create(r5);
    lv_obj_set_size(r5R, LV_SIZE_CONTENT, 26);
    lv_obj_set_style_bg_opa(r5R, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(r5R, 0, 0);
    lv_obj_set_style_pad_all(r5R, 0, 0);
    lv_obj_set_flex_flow(r5R, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(r5R, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);

    lv_obj_t* lPrevT = lv_label_create(r5R);
    lv_label_set_text(lPrevT, "ราคาปิดก่อนหน้า");
    lv_obj_set_style_text_font(lPrevT, &font_thai_11, 0);
    lv_obj_set_style_text_color(lPrevT, lv_color_hex(DIME_PRIMARY_SOFT), 0);

    sDetPrevValLbl = lv_label_create(r5R);
    lv_obj_set_style_text_font(sDetPrevValLbl, &font_thai_11, 0);
    lv_obj_set_style_text_color(sDetPrevValLbl, lv_color_hex(DIME_TEXT), 0);

    // Chart Card + Interactive Crosshair + X-Axis Date/Month Strip + 6 Timeframe Pills
    lv_obj_t* chartCard = lv_obj_create(scr);
    lv_obj_add_style(chartCard, &stCard, 0);
    lv_obj_set_size(chartCard, LV_PCT(100), 158);
    lv_obj_set_style_pad_all(chartCard, 5, 0);
    lv_obj_set_style_pad_gap(chartCard, 2, 0);
    lv_obj_set_flex_flow(chartCard, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(chartCard, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(chartCard, LV_OBJ_FLAG_SCROLLABLE);

    // Non-flex wrapper so vertical crosshair line & dot overlay the chart cleanly
    lv_obj_t* chartWrap = lv_obj_create(chartCard);
    lv_obj_set_size(chartWrap, LV_PCT(100), 102);
    lv_obj_add_style(chartWrap, &stTranspBox, 0);
    lv_obj_clear_flag(chartWrap, LV_OBJ_FLAG_SCROLLABLE);

    sDetChart = lv_chart_create(chartWrap);
    lv_obj_set_pos(sDetChart, 0, 0);
    lv_obj_set_size(sDetChart, LV_PCT(100), 102);
    lv_chart_set_type(sDetChart, LV_CHART_TYPE_LINE);
    lv_chart_set_div_line_count(sDetChart, 0, 0);
    lv_obj_set_style_bg_opa(sDetChart, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(sDetChart, 1, 0);
    lv_obj_set_style_border_side(sDetChart, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_color(sDetChart, lv_color_hex(DIME_OUTLINE_VARIANT), 0);
    lv_obj_set_style_pad_all(sDetChart, 4, 0);
    lv_obj_set_style_line_width(sDetChart, 2, LV_PART_ITEMS);
    lv_obj_set_style_size(sDetChart, 0, LV_PART_INDICATOR);
    lv_obj_clear_flag(sDetChart, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(sDetChart, onDetailChartDraw, LV_EVENT_DRAW_MAIN_BEGIN, nullptr);
    lv_obj_add_event_cb(sDetChart, onDetailChartDraw, LV_EVENT_DRAW_PART_BEGIN, nullptr);
    sDetSeries = lv_chart_add_series(sDetChart, lv_color_hex(DIME_GAIN), LV_CHART_AXIS_PRIMARY_Y);

    sDetCursorLine = lv_obj_create(chartWrap);
    lv_obj_set_size(sDetCursorLine, 2, 102);
    lv_obj_set_style_bg_color(sDetCursorLine, lv_color_hex(0x5A5A64), 0);
    lv_obj_set_style_bg_opa(sDetCursorLine, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(sDetCursorLine, 0, 0);
    lv_obj_set_style_radius(sDetCursorLine, 0, 0);
    lv_obj_set_style_pad_all(sDetCursorLine, 0, 0);
    lv_obj_clear_flag(sDetCursorLine, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(sDetCursorLine, LV_OBJ_FLAG_HIDDEN);

    sDetCursorDot = lv_obj_create(chartWrap);
    lv_obj_set_size(sDetCursorDot, 8, 8);
    lv_obj_set_style_radius(sDetCursorDot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(sDetCursorDot, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_border_color(sDetCursorDot, lv_color_hex(DIME_GAIN), 0);
    lv_obj_set_style_border_width(sDetCursorDot, 2, 0);
    lv_obj_set_style_pad_all(sDetCursorDot, 0, 0);
    lv_obj_clear_flag(sDetCursorDot, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(sDetCursorDot, LV_OBJ_FLAG_HIDDEN);

    // Dedicated non-scrollable overlay captures touch drag without triggering lv_chart scroll/event
    lv_obj_t* scrubHit = lv_obj_create(chartWrap);
    lv_obj_set_pos(scrubHit, 0, 0);
    lv_obj_set_size(scrubHit, LV_PCT(100), 102);
    lv_obj_add_style(scrubHit, &stTranspBox, 0);
    lv_obj_clear_flag(scrubHit, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(scrubHit, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(scrubHit, onDetailChartScrub, LV_EVENT_ALL, nullptr);

    // X-Axis Time / Date / Thai Month Row
    lv_obj_t* axisRow = lv_obj_create(chartCard);
    lv_obj_set_size(axisRow, LV_PCT(100), 14);
    lv_obj_add_style(axisRow, &stTranspBox, 0);
    lv_obj_set_flex_flow(axisRow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(axisRow, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(axisRow, LV_OBJ_FLAG_SCROLLABLE);

    for (int i = 0; i < 6; i++) {
        sDetAxisLbls[i] = lv_label_create(axisRow);
        lv_label_set_text(sDetAxisLbls[i], "");
        lv_obj_set_style_text_font(sDetAxisLbls[i], &font_thai_11, 0);
        lv_obj_set_style_text_color(sDetAxisLbls[i], lv_color_hex(DIME_TEXT_MUTED), 0);
        lv_obj_add_flag(sDetAxisLbls[i], LV_OBJ_FLAG_HIDDEN);
    }

    lv_obj_t* tfRow = lv_obj_create(chartCard);
    lv_obj_set_size(tfRow, LV_PCT(100), 22);
    lv_obj_set_style_bg_opa(tfRow, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(tfRow, 0, 0);
    lv_obj_set_style_pad_all(tfRow, 0, 0);
    lv_obj_set_flex_flow(tfRow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(tfRow, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    static const char* TF_NAMES[6] = {"1D", "1M", "6M", "YTD", "1Y", "5Y"};
    for (int i = 0; i < 6; i++) {
        lv_obj_t* b = lv_btn_create(tfRow);
        lv_obj_set_size(b, 32, 20);
        lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_shadow_width(b, 0, 0);
        lv_obj_set_style_pad_all(b, 0, 0);
        lv_obj_t* l = lv_label_create(b);
        lv_label_set_text(l, TF_NAMES[i]);
        lv_obj_set_style_text_font(l, &font_thai_11, 0);
        lv_obj_center(l);
        lv_obj_add_event_cb(b, onDetailTfClicked, LV_EVENT_CLICKED, (void*)(intptr_t)i);
        sDetTfBtns[i] = b;
    }

    // Bottom Row: Bottom-left black square add (+) button + compact range card
    lv_obj_t* bottomRow = lv_obj_create(scr);
    lv_obj_set_size(bottomRow, LV_PCT(100), 32);
    lv_obj_add_style(bottomRow, &stTranspBox, 0);
    lv_obj_set_flex_flow(bottomRow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(bottomRow, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_gap(bottomRow, 6, 0);
    lv_obj_clear_flag(bottomRow, LV_OBJ_FLAG_SCROLLABLE);

    sDetWlBtn = lv_btn_create(bottomRow);
    lv_obj_set_size(sDetWlBtn, 32, 32);
    lv_obj_set_style_bg_color(sDetWlBtn, lv_color_hex(0x000000), 0);
    lv_obj_set_style_radius(sDetWlBtn, 8, 0);
    lv_obj_set_style_border_width(sDetWlBtn, 1, 0);
    lv_obj_set_style_border_color(sDetWlBtn, lv_color_hex(DIME_OUTLINE_VARIANT), 0);
    lv_obj_set_style_shadow_width(sDetWlBtn, 0, 0);
    lv_obj_set_style_pad_all(sDetWlBtn, 0, 0);
    lv_obj_add_event_cb(sDetWlBtn, onDetailToggleWatchlist, LV_EVENT_CLICKED, nullptr);
    sDetWlLbl = lv_label_create(sDetWlBtn);
    lv_label_set_text(sDetWlLbl, LV_SYMBOL_PLUS);
    lv_obj_set_style_text_font(sDetWlLbl, &font_thai_16, 0);
    lv_obj_set_style_text_color(sDetWlLbl, lv_color_hex(0xFFFFFF), 0);
    lv_obj_center(sDetWlLbl);

    lv_obj_t* bCard = lv_obj_create(bottomRow);
    lv_obj_add_style(bCard, &stCard, 0);
    lv_obj_set_flex_grow(bCard, 1);
    lv_obj_set_height(bCard, 32);
    lv_obj_set_style_pad_hor(bCard, 8, 0);
    lv_obj_set_style_pad_ver(bCard, 0, 0);
    lv_obj_set_flex_flow(bCard, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(bCard, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(bCard, LV_OBJ_FLAG_SCROLLABLE);

    sDetBottomTitleLbl = lv_label_create(bCard);
    lv_label_set_text(sDetBottomTitleLbl, "ช่วงราคาวัน");
    lv_obj_set_style_text_font(sDetBottomTitleLbl, &font_thai_11, 0);
    lv_obj_set_style_text_color(sDetBottomTitleLbl, lv_color_hex(DIME_TEXT_MUTED), 0);

    sDetBottomValLbl = lv_label_create(bCard);
    lv_obj_set_style_text_font(sDetBottomValLbl, &font_thai_13, 0);
    lv_obj_set_style_text_color(sDetBottomValLbl, lv_color_hex(DIME_TEXT), 0);

    refreshDetailWidgets();
    return scr;
}

// ============================================================
// SCREEN 4+5: UNIFIED SEARCH (empty until typed, Enter folds keyboard,
// tap row -> preview chart, tap + -> add/remove รายการโปรด)
// ============================================================
static void addSearchResultRow(const char* sym, const char* sub, const char* mkt, const char* kind, bool inWl) {
    if (sSearchRowCount >= 10) return;
    int rIdx = sSearchRowCount++;
    strncpy(sSearchRowSyms[rIdx], sym, sizeof(sSearchRowSyms[rIdx]) - 1);
    sSearchRowSyms[rIdx][sizeof(sSearchRowSyms[rIdx]) - 1] = '\0';
    strncpy(sSearchRowNames[rIdx], sub ? sub : sym, sizeof(sSearchRowNames[rIdx]) - 1);
    sSearchRowNames[rIdx][sizeof(sSearchRowNames[rIdx]) - 1] = '\0';
    strncpy(sSearchRowMarkets[rIdx], mkt ? mkt : "US", sizeof(sSearchRowMarkets[rIdx]) - 1);
    sSearchRowMarkets[rIdx][sizeof(sSearchRowMarkets[rIdx]) - 1] = '\0';

    lv_obj_t* row = lv_obj_create(sSearchResultsCont);
    lv_obj_set_size(row, LV_PCT(100), 52);
    lv_obj_add_style(row, &stSearchRow, 0);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_gap(row, 4, 0);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);

    // Left clickable area: opens live Detail preview without forcing add to รายการโปรด
    lv_obj_t* tapArea = lv_obj_create(row);
    lv_obj_set_flex_grow(tapArea, 1);
    lv_obj_set_height(tapArea, 42);
    lv_obj_add_style(tapArea, &stTranspBox, 0);
    lv_obj_set_flex_flow(tapArea, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(tapArea, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(tapArea, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(tapArea, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(tapArea, onSearchRowOpenDetail, LV_EVENT_CLICKED, (void*)(intptr_t)rIdx);

    lv_obj_t* left = lv_obj_create(tapArea);
    lv_obj_set_size(left, 102, 40);
    lv_obj_add_style(left, &stTranspBox, 0);
    lv_obj_set_flex_flow(left, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(left, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(left, 2, 0);
    lv_obj_clear_flag(left, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* ls = lv_label_create(left);
    lv_label_set_text(ls, sym);
    lv_label_set_long_mode(ls, LV_LABEL_LONG_CLIP);
    lv_obj_set_size(ls, 102, 17);
    lv_obj_set_style_text_font(ls, &font_thai_13, 0);
    lv_obj_set_style_text_color(ls, lv_color_hex(DIME_TEXT), 0);

    lv_obj_t* ln = lv_label_create(left);
    lv_label_set_text(ln, sub);
    lv_label_set_long_mode(ln, LV_LABEL_LONG_DOT);
    lv_obj_set_size(ln, 102, 16);
    lv_obj_set_style_text_font(ln, &font_thai_11, 0);
    lv_obj_set_style_text_color(ln, lv_color_hex(DIME_TEXT_MUTED), 0);

    lv_obj_t* right = lv_obj_create(tapArea);
    lv_obj_set_size(right, 74, 40);
    lv_obj_add_style(right, &stTranspBox, 0);
    lv_obj_set_flex_flow(right, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(right, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
    lv_obj_set_style_pad_row(right, 2, 0);
    lv_obj_clear_flag(right, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* lm = lv_label_create(right);
    lv_label_set_text(lm, mkt);
    lv_label_set_long_mode(lm, LV_LABEL_LONG_CLIP);
    lv_obj_set_size(lm, 74, 16);
    lv_obj_set_style_text_align(lm, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_style_text_font(lm, &font_thai_11, 0);
    lv_obj_set_style_text_color(lm, lv_color_hex(DIME_TEXT), 0);

    lv_obj_t* lk = lv_label_create(right);
    lv_label_set_text(lk, kind);
    lv_label_set_long_mode(lk, LV_LABEL_LONG_CLIP);
    lv_obj_set_size(lk, 74, 16);
    lv_obj_set_style_text_align(lk, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_style_text_font(lk, &font_thai_11, 0);
    lv_obj_set_style_text_color(lk, lv_color_hex(DIME_PRIMARY_SOFT), 0);

    // Right Watchlist toggle button (+ / Checkmark)
    lv_obj_t* wlBtn = lv_btn_create(row);
    lv_obj_set_size(wlBtn, 32, 28);
    lv_obj_set_style_bg_color(wlBtn, lv_color_hex(inWl ? DIME_GAIN_BG : DIME_PRIMARY), 0);
    lv_obj_set_style_border_width(wlBtn, 0, 0);
    lv_obj_set_style_radius(wlBtn, 8, 0);
    lv_obj_set_style_shadow_width(wlBtn, 0, 0);
    lv_obj_set_style_pad_all(wlBtn, 0, 0);
    lv_obj_add_event_cb(wlBtn, onSearchRowToggleWatchlist, LV_EVENT_CLICKED, (void*)(intptr_t)rIdx);

    lv_obj_t* wlLbl = lv_label_create(wlBtn);
    lv_label_set_text(wlLbl, inWl ? LV_SYMBOL_OK : LV_SYMBOL_PLUS);
    lv_obj_set_style_text_font(wlLbl, &font_thai_13, 0);
    lv_obj_set_style_text_color(wlLbl, lv_color_hex(inWl ? DIME_GAIN : 0xFFFFFF), 0);
    lv_obj_center(wlLbl);
}

static bool matchesSearchFilter(const CatalogAsset& a, int filterIdx) {
    switch (filterIdx) {
        case 1: // สหรัฐ
            return !a.isThai &&
                   (strcmp(a.market, "NYSE") == 0 || strcmp(a.market, "NASDAQ") == 0) &&
                   strstr(a.kind, "กองทุน") == nullptr;
        case 2: // ไทย
            return a.isThai;
        case 3: // กองทุน
            return strstr(a.kind, "กองทุน") != nullptr;
        case 4: // ทองคำ
            return strstr(a.kind, "ทองคำ") != nullptr;
        default: // ทั้งหมด
            return true;
    }
}

static void addSearchStatusLabel(const char* text, uint32_t colorHex, lv_coord_t padVer) {
    lv_obj_t* l = lv_label_create(sSearchResultsCont);
    lv_obj_set_width(l, LV_PCT(100));
    lv_label_set_text(l, text);
    lv_obj_set_style_text_font(l, &font_thai_11, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(colorHex), 0);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_pad_ver(l, padVer, 0);
}

static bool isSubsequenceUpper(const char* needle, const char* hay) {
    if (!needle || !hay) return false;
    while (*needle && *hay) {
        if (*needle == *hay) needle++;
        hay++;
    }
    return (*needle == '\0');
}

static int editDistanceSmall(const char* a, const char* b) {
    if (!a || !b) return 99;
    int la = (int)strlen(a);
    int lb = (int)strlen(b);
    if (la > 16) la = 16;
    if (lb > 16) lb = 16;
    uint8_t dp[17];
    for (int j = 0; j <= lb; j++) dp[j] = (uint8_t)j;
    for (int i = 1; i <= la; i++) {
        uint8_t prev = dp[0];
        dp[0] = (uint8_t)i;
        for (int j = 1; j <= lb; j++) {
            uint8_t cur = dp[j];
            uint8_t cost = (a[i - 1] == b[j - 1]) ? 0 : 1;
            uint8_t m = dp[j] + 1;
            if (dp[j - 1] + 1 < m) m = dp[j - 1] + 1;
            if (prev + cost < m) m = prev + cost;
            dp[j] = m;
            prev = cur;
        }
    }
    return (int)dp[lb];
}

static int fuzzyScoreCatalog(const String& q, const CatalogAsset& a) {
    int ql = (int)q.length();
    if (ql < 2) return 0;

    String baseSym(a.symbol);
    baseSym.toUpperCase();
    if (baseSym.endsWith(".BK")) baseSym = baseSym.substring(0, baseSym.length() - 3);
    else if (baseSym.endsWith("-USD")) baseSym = baseSym.substring(0, baseSym.length() - 4);

    if (isSubsequenceUpper(q.c_str(), baseSym.c_str())) {
        int diff = (int)baseSym.length() - ql;
        if (diff < 0) diff = 0;
        int sc = 100 - diff * 5;
        return (sc < 40) ? 40 : sc;
    }

    int d = editDistanceSmall(q.c_str(), baseSym.c_str());
    if (ql >= 3 && d <= 1) return 75 - d * 15;
    if (ql >= 4 && d <= 2 && q[0] == baseSym[0]) return 60 - d * 15;

    if (ql >= 3) {
        String upNm(a.name);
        upNm.toUpperCase();
        if (upNm.length() > 0 && q[0] == upNm[0] && isSubsequenceUpper(q.c_str(), upNm.c_str())) {
            return 35;
        }
    }
    return 0;
}

static void refreshSearchResults(const char* query) {
    if (!sSearchResultsCont) return;
    lv_obj_clean(sSearchResultsCont);
    sSearchRowCount = 0;

    String q(query ? query : "");
    q.trim();
    q.toUpperCase();

    if (q.length() == 0 && sSearchFilter == 0) {
        return;
    }

    auto rowAlreadyAdded = [&](const char* sym) -> bool {
        for (int j = 0; j < sSearchRowCount; j++) {
            if (strcasecmp(sSearchRowSyms[j], sym) == 0) return true;
        }
        return false;
    };

    // Pass 1: Ranked exact / prefix / substring local catalog matches
    struct ScoredIdx { int idx; int score; };
    ScoredIdx exactHits[16];
    int exactHitCnt = 0;
    for (int i = 0; i < SEARCH_CATALOG_COUNT; i++) {
        const CatalogAsset& a = SEARCH_CATALOG[i];
        if (!matchesSearchFilter(a, sSearchFilter)) continue;
        int sc = 0;
        if (q.length() == 0) {
            sc = 100 - i;
        } else {
            String sym(a.symbol);
            sym.toUpperCase();
            String nm(a.name);
            nm.toUpperCase();
            if (sym == q) sc = 400;
            else if (sym.startsWith(q)) sc = 300;
            else if (sym.indexOf(q) >= 0) sc = 200;
            else if (nm.indexOf(q) >= 0) sc = 100;
            else continue;
        }
        if (exactHitCnt < 16) exactHits[exactHitCnt++] = {i, sc};
    }
    for (int i = 0; i < exactHitCnt - 1; i++) {
        for (int j = i + 1; j < exactHitCnt; j++) {
            if (exactHits[j].score > exactHits[i].score) {
                ScoredIdx tmp = exactHits[i];
                exactHits[i] = exactHits[j];
                exactHits[j] = tmp;
            }
        }
    }
    for (int i = 0; i < exactHitCnt && sSearchRowCount < 10; i++) {
        const CatalogAsset& a = SEARCH_CATALOG[exactHits[i].idx];
        bool inWl = false;
        if (gState.lock()) { inWl = (gState.findSymbol(a.symbol) >= 0); gState.unlock(); }
        addSearchResultRow(a.symbol, a.name, a.market, a.kind, inWl);
    }

    // Pass 2: Live Yahoo Finance results (when ready for current query)
    bool searching = false, done = false;
    char liveQ[24] = "";
    LiveSearchItem liveItems[8];
    int liveCnt = 0;
    if (gState.lock()) {
        searching = gState.liveSearching;
        done = gState.liveSearchDone;
        strncpy(liveQ, gState.liveSearchQuery, sizeof(liveQ) - 1);
        liveQ[sizeof(liveQ) - 1] = '\0';
        liveCnt = gState.liveSearchCount;
        if (liveCnt > 8) liveCnt = 8;
        if (liveCnt > 0) memcpy(liveItems, gState.liveSearchResults, sizeof(LiveSearchItem) * liveCnt);
        gState.unlock();
    }

    int liveAdded = 0;
    if (q.length() > 0 && done && strcasecmp(liveQ, q.c_str()) == 0) {
        for (int i = 0; i < liveCnt && sSearchRowCount < 10; i++) {
            if (rowAlreadyAdded(liveItems[i].symbol)) continue;
            bool inWl = false;
            if (gState.lock()) { inWl = (gState.findSymbol(liveItems[i].symbol) >= 0); gState.unlock(); }
            addSearchResultRow(liveItems[i].symbol, liveItems[i].name, liveItems[i].market, liveItems[i].kind, inWl);
            liveAdded++;
        }
    }

    // Pass 3: Close / fuzzy local catalog suggestions while typing (or when few hits)
    if (q.length() >= 2 && sSearchRowCount < 5) {
        ScoredIdx fuzzyHits[16];
        int fuzzyCnt = 0;
        for (int i = 0; i < SEARCH_CATALOG_COUNT; i++) {
            const CatalogAsset& a = SEARCH_CATALOG[i];
            if (!matchesSearchFilter(a, sSearchFilter)) continue;
            if (rowAlreadyAdded(a.symbol)) continue;
            int sc = fuzzyScoreCatalog(q, a);
            if (sc > 0 && fuzzyCnt < 16) {
                fuzzyHits[fuzzyCnt++] = {i, sc};
            }
        }
        for (int i = 0; i < fuzzyCnt - 1; i++) {
            for (int j = i + 1; j < fuzzyCnt; j++) {
                if (fuzzyHits[j].score > fuzzyHits[i].score) {
                    ScoredIdx tmp = fuzzyHits[i];
                    fuzzyHits[i] = fuzzyHits[j];
                    fuzzyHits[j] = tmp;
                }
            }
        }
        for (int i = 0; i < fuzzyCnt && sSearchRowCount < 5; i++) {
            const CatalogAsset& a = SEARCH_CATALOG[fuzzyHits[i].idx];
            bool inWl = false;
            if (gState.lock()) { inWl = (gState.findSymbol(a.symbol) >= 0); gState.unlock(); }
            addSearchResultRow(a.symbol, a.name, a.market, a.kind, inWl);
        }
    }

    // Status message (shown AFTER close rows so suggestions stay visible while loading)
    if (q.length() > 0 && searching) {
        addSearchStatusLabel("กำลังค้นหาจากตลาดหุ้น...", DIME_PRIMARY_SOFT, 8);
    } else if (q.length() > 0 && done && strcasecmp(liveQ, q.c_str()) == 0 && sSearchRowCount == 0) {
        addSearchStatusLabel("ไม่พบหุ้นที่ตรงกับคำค้นหา", DIME_TEXT_MUTED, 14);
    } else if (q.length() > 0 && sSearchRowCount == 0) {
        addSearchStatusLabel("กด Enter หรือ " LV_SYMBOL_OK " เพื่อค้นหาหุ้น", DIME_TEXT_MUTED, 14);
    }

    if (q.length() > 0) {
        Serial.printf("[SEARCH] q='%s' rows=%d (live=%d searching=%d)\n",
                      q.c_str(), sSearchRowCount, liveAdded, searching ? 1 : 0);
    }
}

static lv_obj_t* buildSearchScreen() {
    sSearchFilter = 0;
    stopSearchDebounceTimer();
    clearLiveSearchState();

    lv_obj_t* scr = lv_obj_create(nullptr);
    lv_obj_add_style(scr, &stBg, 0);
    lv_obj_set_style_pad_all(scr, 0, 0);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    // Top Search Header: (<) + Purple Search Input (blank) + (X)
    lv_obj_t* hdr = lv_obj_create(scr);
    lv_obj_set_pos(hdr, 8, 4);
    lv_obj_set_size(hdr, SCREEN_WIDTH - 16, 40);
    lv_obj_add_style(hdr, &stTranspBox, 0);
    lv_obj_set_flex_flow(hdr, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(hdr, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_gap(hdr, 5, 0);
    lv_obj_clear_flag(hdr, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* backBtn = makeIconBtn(hdr, LV_SYMBOL_LEFT, 40, onNavWatchlist);
    lv_obj_set_style_radius(backBtn, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_text_font(lv_obj_get_child(backBtn, 0), &font_thai_16, 0);
    lv_obj_set_ext_click_area(backBtn, 8);

    sSearchTa = lv_textarea_create(hdr);
    lv_obj_set_flex_grow(sSearchTa, 1);
    lv_obj_set_height(sSearchTa, 34);
    lv_textarea_set_one_line(sSearchTa, true);
    lv_textarea_set_max_length(sSearchTa, 14);
    lv_textarea_set_placeholder_text(sSearchTa, "");
    lv_obj_set_style_bg_color(sSearchTa, lv_color_hex(DIME_SURFACE_HIGH), 0);
    lv_obj_set_style_border_color(sSearchTa, lv_color_hex(DIME_PRIMARY), 0);
    lv_obj_set_style_border_width(sSearchTa, 1, 0);
    lv_obj_set_style_radius(sSearchTa, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_pad_ver(sSearchTa, 5, 0);
    lv_obj_set_style_pad_hor(sSearchTa, 10, 0);
    lv_obj_set_style_text_font(sSearchTa, &font_thai_13, 0);
    lv_obj_set_style_text_color(sSearchTa, lv_color_hex(DIME_TEXT), 0);
    lv_obj_add_state(sSearchTa, LV_STATE_FOCUSED);
    lv_obj_add_event_cb(sSearchTa, onSearchTextChanged, LV_EVENT_VALUE_CHANGED, nullptr);
    lv_obj_add_event_cb(sSearchTa, onSearchTaClicked, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(sSearchTa, onSearchSubmit, LV_EVENT_READY, nullptr);
    lv_obj_add_event_cb(sSearchTa, onSearchCancelKb, LV_EVENT_CANCEL, nullptr);

    lv_obj_t* clrBtn = makeIconBtn(hdr, LV_SYMBOL_CLOSE, 32, onSearchClear);
    lv_obj_set_style_radius(clrBtn, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_ext_click_area(clrBtn, 6);

    // Filter Pills below search bar: ทั้งหมด | สหรัฐ | ไทย | กองทุน | ทองคำ
    lv_obj_t* filterRow = lv_obj_create(scr);
    lv_obj_set_pos(filterRow, 8, 48);
    lv_obj_set_size(filterRow, SCREEN_WIDTH - 16, 22);
    lv_obj_add_style(filterRow, &stTranspBox, 0);
    lv_obj_set_flex_flow(filterRow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(filterRow, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_gap(filterRow, 2, 0);
    lv_obj_clear_flag(filterRow, LV_OBJ_FLAG_SCROLLABLE);

    static const char* FILTER_LABELS[5] = {"ทั้งหมด", "สหรัฐ", "ไทย", "กองทุน", "ทองคำ"};
    for (int i = 0; i < 5; i++) {
        lv_obj_t* b = lv_btn_create(filterRow);
        lv_obj_set_size(b, LV_SIZE_CONTENT, 20);
        lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_border_width(b, 0, 0);
        lv_obj_set_style_shadow_width(b, 0, 0);
        lv_obj_set_style_pad_hor(b, 4, 0);
        lv_obj_set_style_pad_ver(b, 0, 0);
        lv_obj_t* l = lv_label_create(b);
        lv_label_set_text(l, FILTER_LABELS[i]);
        lv_obj_set_style_text_font(l, &font_thai_11, 0);
        lv_obj_center(l);
        lv_obj_add_event_cb(b, onSearchFilterClicked, LV_EVENT_CLICKED, (void*)(intptr_t)i);
        sSearchFilterBtns[i] = b;
    }
    updateSearchFilterStyles();

    // Middle Scrollable Search Results (expands 62px -> 242px when keyboard folds!)
    sSearchResultsCont = lv_obj_create(scr);
    lv_obj_set_pos(sSearchResultsCont, 8, 74);
    lv_obj_set_size(sSearchResultsCont, SCREEN_WIDTH - 16, 62);
    lv_obj_add_style(sSearchResultsCont, &stTranspBox, 0);
    lv_obj_set_style_pad_gap(sSearchResultsCont, 0, 0);
    lv_obj_set_flex_flow(sSearchResultsCont, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(sSearchResultsCont, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(sSearchResultsCont, LV_SCROLLBAR_MODE_OFF);

    // Bottom Touch Keyboard (explicit position overrides default LV_ALIGN_BOTTOM_MID)
    sSearchKb = lv_keyboard_create(scr);
    lv_obj_set_size(sSearchKb, SCREEN_WIDTH - 16, 176);
    lv_obj_align(sSearchKb, LV_ALIGN_TOP_LEFT, 8, 140);
    styleDimeKeyboard(sSearchKb);
    lv_keyboard_set_mode(sSearchKb, LV_KEYBOARD_MODE_TEXT_UPPER);
    lv_keyboard_set_textarea(sSearchKb, sSearchTa);
    lv_obj_add_event_cb(sSearchKb, onSearchKbEvent, LV_EVENT_ALL, nullptr);

    refreshSearchResults("");
    setSearchKeyboardVisible(true);
    return scr;
}

// ============================================================
// SCREEN 6: QR SETUP (EXACT Stitch: esp32_lvgl_240_320_qr_setup/code.html)
// Top QR Card + DimeTFT_Setup Pill | Middle Setup Guide | Full-width Wi-Fi Settings >
// ============================================================
static lv_obj_t* buildQrSetupScreen() {
    gState.reqStartAp = true;

    lv_obj_t* scr = lv_obj_create(nullptr);
    lv_obj_add_style(scr, &stBg, 0);
    lv_obj_set_flex_flow(scr, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(scr, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(scr, 10, 0);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    // Top QR Card — strictly http://192.168.4.1 only
    lv_obj_t* qrCard = lv_obj_create(scr);
    lv_obj_add_style(qrCard, &stCard, 0);
    lv_obj_set_size(qrCard, LV_PCT(100), 156);
    lv_obj_set_style_pad_all(qrCard, 8, 0);
    lv_obj_set_flex_flow(qrCard, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(qrCard, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_gap(qrCard, 8, 0);
    lv_obj_clear_flag(qrCard, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* qrWrap = lv_obj_create(qrCard);
    lv_obj_set_size(qrWrap, 106, 106);
    lv_obj_set_style_bg_color(qrWrap, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_border_width(qrWrap, 0, 0);
    lv_obj_set_style_radius(qrWrap, 6, 0);
    lv_obj_set_style_pad_all(qrWrap, 4, 0);
    lv_obj_clear_flag(qrWrap, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

    const char* qrUrl = "http://192.168.4.1";
    lv_obj_t* qrObj = lv_qrcode_create(qrWrap, 98, lv_color_hex(0x111111), lv_color_hex(0xFFFFFF));
    lv_qrcode_update(qrObj, qrUrl, strlen(qrUrl));
    lv_obj_center(qrObj);

    lv_obj_t* ssidPill = lv_obj_create(qrCard);
    lv_obj_add_style(ssidPill, &stPill, 0);
    lv_obj_set_size(ssidPill, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_clear_flag(ssidPill, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t* pillLbl = lv_label_create(ssidPill);
    lv_label_set_text(pillLbl, "#3AE36A " LV_SYMBOL_WIFI "#  http://192.168.4.1");
    lv_label_set_recolor(pillLbl, true);
    lv_obj_set_style_text_font(pillLbl, &font_thai_13, 0);

    // Setup Guide Card (exact numbered steps matching qr_setup/code.html lines 167-177)
    lv_obj_t* guide = lv_obj_create(scr);
    lv_obj_add_style(guide, &stCardLow, 0);
    lv_obj_set_size(guide, LV_PCT(100), 86);
    lv_obj_set_flex_flow(guide, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_gap(guide, 5, 0);
    lv_obj_clear_flag(guide, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* gTitle = lv_label_create(guide);
    lv_label_set_text(gTitle, "คู่มือการเชื่อมต่อ");
    lv_obj_set_style_text_font(gTitle, &font_thai_11, 0);
    lv_obj_set_style_text_color(gTitle, lv_color_hex(DIME_PRIMARY_SOFT), 0);

    auto addStep = [&](const char* num, const char* txt) {
        lv_obj_t* row = lv_obj_create(guide);
        lv_obj_set_size(row, LV_PCT(100), 20);
        lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(row, 0, 0);
        lv_obj_set_style_pad_all(row, 0, 0);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_gap(row, 6, 0);

        lv_obj_t* badge = lv_obj_create(row);
        lv_obj_set_size(badge, 16, 16);
        lv_obj_set_style_radius(badge, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(badge, lv_color_hex(DIME_PRIMARY_CONTAINER), 0);
        lv_obj_set_style_border_width(badge, 0, 0);
        lv_obj_set_style_pad_all(badge, 0, 0);
        lv_obj_t* ln = lv_label_create(badge);
        lv_label_set_text(ln, num);
        lv_obj_set_style_text_font(ln, &font_thai_11, 0);
        lv_obj_set_style_text_color(ln, lv_color_hex(DIME_PRIMARY_SOFT), 0);
        lv_obj_center(ln);

        lv_obj_t* lt = lv_label_create(row);
        lv_label_set_text(lt, txt);
        lv_obj_set_style_text_font(lt, &font_thai_11, 0);
        lv_obj_set_style_text_color(lt, lv_color_hex(DIME_TEXT), 0);
    };
    addStep("1", "ต่อ Wi-Fi: " AP_SETUP_SSID " (" AP_SETUP_PASS ")");
    addStep("2", "สแกน QR เปิด http://192.168.4.1");

    // Full-Width Purple Wi-Fi Settings Button (exact qr_setup/code.html lines 180-186)
    lv_obj_t* btnWifi = lv_btn_create(scr);
    lv_obj_add_style(btnWifi, &stBtnPrimary, 0);
    lv_obj_set_size(btnWifi, LV_PCT(100), 38);
    lv_obj_set_style_pad_hor(btnWifi, 12, 0);
    lv_obj_set_flex_flow(btnWifi, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(btnWifi, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_add_event_cb(btnWifi, onNavWifiFromQr, LV_EVENT_CLICKED, nullptr);

    lv_obj_t* lLeft = lv_label_create(btnWifi);
    lv_label_set_text(lLeft, LV_SYMBOL_WIFI "  ตั้งค่า Wi-Fi");
    lv_obj_set_style_text_font(lLeft, &font_thai_13, 0);

    lv_obj_t* lRight = lv_label_create(btnWifi);
    lv_label_set_text(lRight, LV_SYMBOL_RIGHT);
    lv_obj_set_style_text_font(lRight, &font_thai_13, 0);

    return scr;
}

// ============================================================
// SCREEN 7: WI-FI SETTINGS (EXACT Stitch: esp32_lvgl_240_320_wi_fi/code.html)
// Header: (<) Wi-Fi Settings | (Refresh)
// Connected Status Banner | Available Networks | [Scan] [Connect]
// ============================================================
static void refreshWifiListWidgets() {
    if (!sWifiListCont || !sWifiBannerSsid) return;

    bool conn = false, scanning = false, connecting = false, failed = false;
    String savedSsid;
    char tryingSsid[33] = "", ipBuf[20] = "0.0.0.0";
    WifiScanItem items[12];
    int count = 0;

    if (gState.lock()) {
        conn = gState.wifiConnected;
        scanning = gState.wifiScanning;
        connecting = gState.wifiConnecting;
        failed = gState.wifiConnectFailed;
        savedSsid = gState.cfg.wifiSsid;
        strncpy(tryingSsid, gState.wifiTryingSsid, sizeof(tryingSsid) - 1);
        strncpy(ipBuf, gState.currentIp, sizeof(ipBuf) - 1);
        count = gState.wifiListCount;
        memcpy(items, gState.wifiList, sizeof(WifiScanItem) * count);
        gState.unlock();
    }

    if (connecting) {
        lv_label_set_text(sWifiBannerSsid, tryingSsid[0] ? tryingSsid : "กำลังเชื่อมต่อ...");
        lv_label_set_text(sWifiBannerSub, "กำลังเชื่อมต่อ Wi-Fi...");
        lv_obj_set_style_text_color(sWifiBannerSub, lv_color_hex(DIME_PRIMARY_SOFT), 0);
        lv_obj_set_style_border_color(sWifiBannerCard, lv_color_hex(DIME_PRIMARY), 0);
        if (sWifiBannerIcon) {
            lv_label_set_text(sWifiBannerIcon, LV_SYMBOL_REFRESH);
            lv_obj_set_style_text_color(sWifiBannerIcon, lv_color_hex(DIME_PRIMARY_SOFT), 0);
        }
    } else if (conn) {
        lv_label_set_text(sWifiBannerSsid, savedSsid.length() ? savedSsid.c_str() : "เชื่อมต่อแล้ว");
        lv_label_set_text_fmt(sWifiBannerSub, "เชื่อมต่อแล้ว - %s", ipBuf);
        lv_obj_set_style_text_color(sWifiBannerSub, lv_color_hex(DIME_GAIN), 0);
        lv_obj_set_style_border_color(sWifiBannerCard, lv_color_hex(DIME_GAIN), 0);
        if (sWifiBannerIcon) {
            lv_label_set_text(sWifiBannerIcon, LV_SYMBOL_OK);
            lv_obj_set_style_text_color(sWifiBannerIcon, lv_color_hex(DIME_GAIN), 0);
        }
    } else if (failed) {
        lv_label_set_text(sWifiBannerSsid, tryingSsid[0] ? tryingSsid : "เชื่อมต่อไม่สำเร็จ");
        lv_label_set_text(sWifiBannerSub, "รหัสไม่ถูกต้อง แตะเพื่อลองใหม่");
        lv_obj_set_style_text_color(sWifiBannerSub, lv_color_hex(DIME_LOSS), 0);
        lv_obj_set_style_border_color(sWifiBannerCard, lv_color_hex(DIME_LOSS), 0);
        if (sWifiBannerIcon) {
            lv_label_set_text(sWifiBannerIcon, LV_SYMBOL_CLOSE);
            lv_obj_set_style_text_color(sWifiBannerIcon, lv_color_hex(DIME_LOSS), 0);
        }
    } else {
        lv_label_set_text(sWifiBannerSsid, "ยังไม่เชื่อมต่อ");
        lv_label_set_text(sWifiBannerSub, scanning ? "กำลังสแกน 2.4GHz..." : "แตะชื่อ Wi-Fi ด้านล่างเพื่อเชื่อมต่อ");
        lv_obj_set_style_text_color(sWifiBannerSub, lv_color_hex(DIME_TEXT_MUTED), 0);
        lv_obj_set_style_border_color(sWifiBannerCard, lv_color_hex(DIME_OUTLINE_VARIANT), 0);
        if (sWifiBannerIcon) {
            lv_label_set_text(sWifiBannerIcon, LV_SYMBOL_WIFI);
            lv_obj_set_style_text_color(sWifiBannerIcon, lv_color_hex(DIME_TEXT_MUTED), 0);
        }
    }

    lv_obj_clean(sWifiListCont);
    if (scanning) {
        lv_obj_t* l = lv_label_create(sWifiListCont);
        lv_label_set_text(l, "กำลังสแกนหา Wi-Fi 2.4GHz...\nหรือเปิด http://192.168.4.1\n(AP: " AP_SETUP_SSID " / " AP_SETUP_PASS ")");
        lv_obj_set_style_text_font(l, &font_thai_11, 0);
        lv_obj_set_style_text_color(l, lv_color_hex(DIME_PRIMARY_SOFT), 0);
        return;
    }
    if (count == 0) {
        lv_obj_t* l = lv_label_create(sWifiListCont);
        lv_label_set_text(l, "ไม่พบเครือข่าย กดสแกนใหม่");
        lv_obj_set_style_text_font(l, &font_thai_13, 0);
        lv_obj_set_style_text_color(l, lv_color_hex(DIME_TEXT_MUTED), 0);
        return;
    }

    for (int i = 0; i < count; i++) {
        bool isSel = (strcmp(sSelectedWifiSsid, items[i].ssid) == 0);
        bool isCur = (conn && savedSsid == items[i].ssid);
        uint32_t sigColor = (items[i].rssi >= -62) ? DIME_GAIN : ((items[i].rssi >= -76) ? DIME_TEXT : DIME_TEXT_MUTED);

        lv_obj_t* btn = lv_btn_create(sWifiListCont);
        lv_obj_set_size(btn, LV_PCT(100), 34);
        lv_obj_set_style_bg_color(btn, lv_color_hex(isSel ? DIME_SURFACE_HIGH : DIME_SURFACE), 0);
        lv_obj_set_style_border_color(btn, lv_color_hex(isSel ? DIME_PRIMARY : (isCur ? DIME_GAIN : DIME_OUTLINE_VARIANT)), 0);
        lv_obj_set_style_border_width(btn, 1, 0);
        lv_obj_set_style_radius(btn, 12, 0);
        lv_obj_set_style_shadow_width(btn, 0, 0);
        lv_obj_set_style_pad_hor(btn, 8, 0);
        lv_obj_set_flex_flow(btn, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_add_event_cb(btn, onWifiItemSelected, LV_EVENT_CLICKED, (void*)(intptr_t)i);

        lv_obj_t* left = lv_obj_create(btn);
        lv_obj_set_size(left, 152, 24);
        lv_obj_set_style_bg_opa(left, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(left, 0, 0);
        lv_obj_set_style_pad_all(left, 0, 0);
        lv_obj_set_flex_flow(left, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(left, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_gap(left, 5, 0);
        lv_obj_clear_flag(left, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

        lv_obj_t* li = lv_label_create(left);
        lv_label_set_text(li, LV_SYMBOL_WIFI);
        lv_obj_set_style_text_font(li, &font_thai_13, 0);
        lv_obj_set_style_text_color(li, lv_color_hex(sigColor), 0);

        lv_obj_t* ls = lv_label_create(left);
        lv_label_set_text(ls, items[i].ssid);
        lv_label_set_long_mode(ls, LV_LABEL_LONG_DOT);
        lv_obj_set_width(ls, 130);
        lv_obj_set_style_text_font(ls, &font_thai_13, 0);
        lv_obj_set_style_text_color(ls, lv_color_hex(DIME_TEXT), 0);

        lv_obj_t* lr = lv_label_create(btn);
        lv_label_set_text_fmt(lr, "%lddB%s", (long)items[i].rssi, items[i].secured ? "*" : "");
        lv_obj_set_style_text_font(lr, &font_thai_11, 0);
        lv_obj_set_style_text_color(lr, lv_color_hex(DIME_TEXT_MUTED), 0);
    }
}

static lv_obj_t* buildWifiScreen() {
    gState.reqStartAp = true;

    lv_obj_t* scr = lv_obj_create(nullptr);
    lv_obj_add_style(scr, &stBg, 0);
    lv_obj_set_flex_flow(scr, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(scr, 8, 0);
    lv_obj_set_style_pad_gap(scr, 6, 0);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    // Header: (<) Wi-Fi Settings | (Refresh) — exact wi_fi/code.html lines 110-120
    lv_obj_t* hdr = lv_obj_create(scr);
    lv_obj_set_size(hdr, LV_PCT(100), 36);
    lv_obj_set_style_bg_opa(hdr, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_color(hdr, lv_color_hex(DIME_OUTLINE_VARIANT), 0);
    lv_obj_set_style_border_width(hdr, 1, 0);
    lv_obj_set_style_border_side(hdr, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_pad_all(hdr, 0, 0);
    lv_obj_set_style_pad_bottom(hdr, 4, 0);
    lv_obj_set_flex_flow(hdr, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(hdr, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t* hL = lv_obj_create(hdr);
    lv_obj_set_size(hL, LV_SIZE_CONTENT, 32);
    lv_obj_set_style_bg_opa(hL, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(hL, 0, 0);
    lv_obj_set_style_pad_all(hL, 0, 0);
    lv_obj_set_flex_flow(hL, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(hL, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_gap(hL, 6, 0);

    lv_obj_t* backBtn = makeIconBtn(hL, LV_SYMBOL_LEFT, 30, onWifiBack);
    lv_obj_set_style_radius(backBtn, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_ext_click_area(backBtn, 8);

    lv_obj_t* title = lv_label_create(hL);
    lv_label_set_text(title, "ตั้งค่า Wi-Fi");
    lv_obj_set_style_text_font(title, &font_thai_16, 0);

    lv_obj_t* scanBtn = makeIconBtn(hdr, LV_SYMBOL_REFRESH, 30, onWifiScanBtn);
    lv_obj_set_style_radius(scanBtn, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_text_color(lv_obj_get_child(scanBtn, 0), lv_color_hex(DIME_PRIMARY_SOFT), 0);
    lv_obj_set_ext_click_area(scanBtn, 6);

    // Connected Status Banner
    sWifiBannerCard = lv_obj_create(scr);
    lv_obj_add_style(sWifiBannerCard, &stCard, 0);
    lv_obj_set_size(sWifiBannerCard, LV_PCT(100), 46);
    lv_obj_set_style_pad_hor(sWifiBannerCard, 8, 0);
    lv_obj_set_style_pad_ver(sWifiBannerCard, 5, 0);
    lv_obj_set_flex_flow(sWifiBannerCard, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(sWifiBannerCard, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(sWifiBannerCard, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* bText = lv_obj_create(sWifiBannerCard);
    lv_obj_set_size(bText, 178, 34);
    lv_obj_set_style_bg_opa(bText, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(bText, 0, 0);
    lv_obj_set_style_pad_all(bText, 0, 0);
    lv_obj_set_flex_flow(bText, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(bText, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_clear_flag(bText, LV_OBJ_FLAG_SCROLLABLE);

    sWifiBannerSsid = lv_label_create(bText);
    lv_obj_set_style_text_font(sWifiBannerSsid, &font_thai_13, 0);
    lv_label_set_long_mode(sWifiBannerSsid, LV_LABEL_LONG_DOT);
    lv_obj_set_width(sWifiBannerSsid, 174);

    sWifiBannerSub = lv_label_create(bText);
    lv_obj_set_style_text_font(sWifiBannerSub, &font_thai_11, 0);

    sWifiBannerIcon = lv_label_create(sWifiBannerCard);
    lv_label_set_text(sWifiBannerIcon, LV_SYMBOL_WIFI);
    lv_obj_set_style_text_font(sWifiBannerIcon, &font_thai_16, 0);

    // Available Networks label + AP HTTP link
    lv_obj_t* secRow = lv_obj_create(scr);
    lv_obj_set_size(secRow, LV_PCT(100), 16);
    lv_obj_add_style(secRow, &stTranspBox, 0);
    lv_obj_set_flex_flow(secRow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(secRow, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(secRow, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* secLbl = lv_label_create(secRow);
    lv_label_set_text(secLbl, "เครือข่ายที่พบ");
    lv_obj_set_style_text_font(secLbl, &font_thai_11, 0);
    lv_obj_set_style_text_color(secLbl, lv_color_hex(DIME_TEXT_MUTED), 0);

    lv_obj_t* apUrlLbl = lv_label_create(secRow);
    lv_label_set_text(apUrlLbl, "http://192.168.4.1");
    lv_obj_set_style_text_font(apUrlLbl, &font_thai_11, 0);
    lv_obj_set_style_text_color(apUrlLbl, lv_color_hex(DIME_PRIMARY_SOFT), 0);

    // Scanned List
    sWifiListCont = lv_obj_create(scr);
    lv_obj_set_size(sWifiListCont, LV_PCT(100), 140);
    lv_obj_set_style_bg_opa(sWifiListCont, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(sWifiListCont, 0, 0);
    lv_obj_set_style_pad_all(sWifiListCont, 0, 0);
    lv_obj_set_style_pad_gap(sWifiListCont, 4, 0);
    lv_obj_set_flex_flow(sWifiListCont, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(sWifiListCont, LV_DIR_VER);

    // Bottom 2-Column Buttons: [Scan] [Connect]
    lv_obj_t* ftr = lv_obj_create(scr);
    lv_obj_set_size(ftr, LV_PCT(100), 34);
    lv_obj_set_style_bg_opa(ftr, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(ftr, 0, 0);
    lv_obj_set_style_pad_all(ftr, 0, 0);
    lv_obj_set_flex_flow(ftr, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_gap(ftr, 6, 0);

    lv_obj_t* bScan = lv_btn_create(ftr);
    lv_obj_add_style(bScan, &stBtnDark, 0);
    lv_obj_set_flex_grow(bScan, 1);
    lv_obj_set_height(bScan, 34);
    lv_obj_t* lScan = lv_label_create(bScan);
    lv_label_set_text(lScan, "สแกนใหม่");
    lv_obj_set_style_text_font(lScan, &font_thai_13, 0);
    lv_obj_center(lScan);
    lv_obj_add_event_cb(bScan, onWifiScanBtn, LV_EVENT_CLICKED, nullptr);

    lv_obj_t* bCon = lv_btn_create(ftr);
    lv_obj_add_style(bCon, &stBtnPrimary, 0);
    lv_obj_set_flex_grow(bCon, 1);
    lv_obj_set_height(bCon, 34);
    lv_obj_t* lCon = lv_label_create(bCon);
    lv_label_set_text(lCon, "เชื่อมต่อ");
    lv_obj_set_style_text_font(lCon, &font_thai_13, 0);
    lv_obj_center(lCon);
    lv_obj_add_event_cb(bCon, onWifiConnectBtn, LV_EVENT_CLICKED, nullptr);

    if (gState.lock()) {
        if (gState.wifiListCount == 0 && !gState.wifiScanning) {
            gState.reqWifiScan = true;
            gState.wifiScanning = true;
        }
        gState.unlock();
    }
    refreshWifiListWidgets();
    return scr;
}

// ============================================================
// PUBLIC API
// ============================================================
static void performScreenSwitch(DimeScreenId id) {
    if (sWifiPassOverlay) { lv_obj_del(sWifiPassOverlay); sWifiPassOverlay = nullptr; sWifiPassTa = nullptr; }

    sCurrent = id;
    clearDynamicRefs();

    // Keep AP Web Portal alive even after Wi-Fi connects so the 3-screen mobile web app stays accessible.

    // Free old screen completely BEFORE allocating nextScr to avoid peak RAM exhaustion
    lv_obj_t* tmpScr = nullptr;
    if (lv_obj_t* oldScr = lv_scr_act()) {
        tmpScr = lv_obj_create(nullptr);
        lv_obj_add_style(tmpScr, &stBg, 0);
        lv_scr_load(tmpScr);
        lv_obj_del(oldScr);
    }

    lv_obj_t* nextScr = nullptr;
    switch (id) {
        case SCREEN_HOME:
        case SCREEN_WATCHLIST:   nextScr = buildHomeScreen(); break;
        case SCREEN_DETAIL:      nextScr = buildDetailScreen(); break;
        case SCREEN_SEARCH_LIST:
        case SCREEN_SEARCH_KB:   nextScr = buildSearchScreen(); break;
        case SCREEN_QR_SETUP:    nextScr = buildQrSetupScreen(); break;
        case SCREEN_WIFI:        nextScr = buildWifiScreen(); break;
    }

    if (nextScr) {
        lv_scr_load(nextScr);
        if (id == SCREEN_WATCHLIST) {
            lv_obj_scroll_to_y(nextScr, SCREEN_HEIGHT, LV_ANIM_OFF);
        }
    }
    if (tmpScr) {
        lv_obj_del(tmpScr);
    }

    lv_mem_monitor_t mon;
    lv_mem_monitor(&mon);
    Serial.printf("[UI] Screen=%d lv_free=%lu/%lu used=%u%% frag=%u%% heap=%lu\n",
                  (int)id, (unsigned long)mon.free_size, (unsigned long)mon.total_size,
                  (unsigned)mon.used_pct, (unsigned)mon.frag_pct, (unsigned long)ESP.getFreeHeap());
}

void init() {
    lv_disp_t* disp = lv_disp_get_default();
    lv_disp_set_bg_color(disp, lv_color_hex(DIME_BG));
    lv_theme_t* th = lv_theme_default_init(
        disp,
        lv_color_hex(DIME_PRIMARY),
        lv_color_hex(DIME_GAIN),
        true,
        &font_thai_13
    );
    lv_disp_set_theme(disp, th);
    initStyles();
    performScreenSwitch(SCREEN_HOME);
}

DimeScreenId currentScreen() {
    return sCurrent;
}

void openDetailForIndex(int stockIdx) {
    if (gState.lock()) {
        if (stockIdx >= 0 && stockIdx < gState.stockCount) {
            gState.viewingPreview = false;
            gState.selectedIndex = stockIdx;
            sDetailTf = 0;
            gState.reqSingleIdx = stockIdx;
            strncpy(gState.reqSingleSymbol, gState.stocks[stockIdx].symbol, sizeof(gState.reqSingleSymbol) - 1);
            gState.reqSingleSymbol[sizeof(gState.reqSingleSymbol) - 1] = '\0';
            gState.reqRefreshSingle = true;
            strncpy(gState.reqDetailSymbol, gState.stocks[stockIdx].symbol, sizeof(gState.reqDetailSymbol) - 1);
            gState.reqDetailSymbol[sizeof(gState.reqDetailSymbol) - 1] = '\0';
            gState.reqDetailTf = sDetailTf;
            gState.detailChart.loading = true;
            gState.detailChart.ready = false;
            gState.reqDetailChart = true;
        }
        gState.unlock();
    }
    showScreen(SCREEN_DETAIL);
}

void openDetailForSymbol(const char* symbol) {
    if (!symbol || !symbol[0]) return;
    int existingIdx = -1;
    if (gState.lock()) {
        existingIdx = gState.findSymbol(symbol);
        if (existingIdx < 0) {
            gState.initStockItemDefaults(gState.previewStock, symbol);
            gState.viewingPreview = true;
            sDetailTf = 0;
            gState.reqSingleIdx = -1;
            strncpy(gState.reqSingleSymbol, gState.previewStock.symbol, sizeof(gState.reqSingleSymbol) - 1);
            gState.reqSingleSymbol[sizeof(gState.reqSingleSymbol) - 1] = '\0';
            gState.reqRefreshSingle = true;
            strncpy(gState.reqDetailSymbol, gState.previewStock.symbol, sizeof(gState.reqDetailSymbol) - 1);
            gState.reqDetailSymbol[sizeof(gState.reqDetailSymbol) - 1] = '\0';
            gState.reqDetailTf = sDetailTf;
            gState.detailChart.loading = true;
            gState.detailChart.ready = false;
            gState.reqDetailChart = true;
        }
        gState.unlock();
    }
    if (existingIdx >= 0) {
        openDetailForIndex(existingIdx);
    } else {
        showScreen(SCREEN_DETAIL);
    }
}

void setDetailTimeframe(int tf) {
    if (tf < 0 || tf > 5) return;
    sDetailTf = tf;
    sScrubIdx = -1;
    hideDetailCursor();
    if (gState.lock()) {
        const char* sym = nullptr;
        if (gState.viewingPreview && gState.previewStock.symbol[0]) {
            sym = gState.previewStock.symbol;
        } else if (gState.selectedIndex >= 0 && gState.selectedIndex < gState.stockCount) {
            sym = gState.stocks[gState.selectedIndex].symbol;
        }
        if (sym) {
            strncpy(gState.reqDetailSymbol, sym, sizeof(gState.reqDetailSymbol) - 1);
            gState.reqDetailSymbol[sizeof(gState.reqDetailSymbol) - 1] = '\0';
            gState.reqDetailTf = tf;
            gState.detailChart.ready = false;
            gState.detailChart.loading = true;
            gState.reqDetailChart = true;
        }
        gState.unlock();
    }
    refreshDetailWidgets();
}

void debugScrubChart(int pointIdx) {
    if (sCurrent != SCREEN_DETAIL) return;
    if (pointIdx < 0) {
        sScrubIdx = -1;
        hideDetailCursor();
        restoreDetailHeaderFromCache();
        Serial.println("[SCRUB] released");
        return;
    }
    applyDetailScrubAtIndex(pointIdx);
}

void debugSearch(const char* query) {
    if ((sCurrent != SCREEN_SEARCH_KB && sCurrent != SCREEN_SEARCH_LIST) || !sSearchTa) return;
    if (query && query[0] == '~') {
        // Simulate typing without pressing Enter: shows fuzzy matches + triggers debounced Yahoo search
        lv_textarea_set_text(sSearchTa, query + 1);
    } else {
        lv_textarea_set_text(sSearchTa, query ? query : "");
        triggerLiveSearchFromUi(true);
    }
}

void showScreen(DimeScreenId id) {
    sPendingScreen = id;
    sHasPendingScreen = true;
}

void processUpdates() {
    if (sHasPendingScreen) {
        DimeScreenId target = sPendingScreen;
        sHasPendingScreen = false;
        performScreenSwitch(target);
        return;
    }

    bool dirtyWl = false, dirtyDet = false, dirtyWifi = false, dirtySearch = false, dirtyStat = false;
    bool wifiConn = false;

    if (gState.lock(10)) {
        dirtyWl     = gState.uiDirtyWatchlist; gState.uiDirtyWatchlist = false;
        dirtyDet    = gState.uiDirtyDetail;    gState.uiDirtyDetail = false;
        dirtyWifi   = gState.uiDirtyWifi;      gState.uiDirtyWifi = false;
        dirtySearch = gState.uiDirtySearch;    gState.uiDirtySearch = false;
        dirtyStat   = gState.uiDirtyStatus;    gState.uiDirtyStatus = false;
        wifiConn    = gState.wifiConnected;
        gState.unlock();
    }

    bool onHomePage = (sCurrent == SCREEN_HOME || sCurrent == SCREEN_WATCHLIST);
    if (dirtyStat && onHomePage && sHomeWifiIcon) {
        lv_obj_set_style_text_color(sHomeWifiIcon, lv_color_hex(wifiConn ? DIME_GAIN : DIME_LOSS), 0);
    }
    if (dirtyWl && onHomePage) {
        if (sRowMode != 0 || sDragIdx >= 0 || sSwipedIdx >= 0) {
            sDeferredWlRefresh = true;
        } else {
            refreshWatchlistRows();
        }
    }
    if ((dirtyDet || dirtyWl) && sCurrent == SCREEN_DETAIL) {
        refreshDetailWidgets();
    }
    if (dirtyWifi && sCurrent == SCREEN_WIFI && !sWifiPassOverlay) {
        refreshWifiListWidgets();
    }
    if (dirtySearch && (sCurrent == SCREEN_SEARCH_KB || sCurrent == SCREEN_SEARCH_LIST) && sSearchTa) {
        refreshSearchResults(lv_textarea_get_text(sSearchTa));
    }
}

} // namespace DimeUI
