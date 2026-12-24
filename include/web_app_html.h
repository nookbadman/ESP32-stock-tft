#pragma once

#include <Arduino.h>

static const char WEB_APP_HTML[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="th">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1,user-scalable=no">
<title>stock! tft — จัดการหุ้น</title>
<style>
:root{
  --bg:#131316;--surf-low:#1B1B1E;--surf:#1F1F22;--surf-hi:#2A2A2D;--surf-top:#353438;
  --text:#F3F0F4;--muted:#9E9EA7;--line:#2E2E34;--pri:#6833EA;--pri-soft:#B39CFF;
  --gain:#3AE36A;--loss:#F25C6E;--on-loss:#410002;--cta:#F3F0F4;--on-cta:#131316;
}
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent;}
html,body{margin:0;padding:0;background:var(--bg);color:var(--text);font-family:-apple-system,BlinkMacSystemFont,'Segoe UI','Noto Sans Thai','IBM Plex Sans Thai',sans-serif;min-height:100vh;}
button,input,textarea,a{font-family:inherit;color:inherit;}
a{text-decoration:none;}
.app{max-width:440px;margin:0 auto;min-height:100vh;display:flex;flex-direction:column;padding-bottom:24px;}
#view-hub{padding-bottom:72px;}
.view{display:none;flex-direction:column;flex:1;}
.view.active{display:flex;}
.topbar{position:sticky;top:0;z-index:30;background:rgba(19,19,22,.94);backdrop-filter:blur(8px);border-bottom:1px solid var(--line);padding:11px 14px;display:flex;align-items:center;justify-content:space-between;gap:10px;}
.tb-l{display:flex;align-items:center;gap:10px;min-width:0;}
.tb-title{font-size:17px;font-weight:700;margin:0;white-space:nowrap;overflow:hidden;text-overflow:ellipsis;}
.status-dot{width:8px;height:8px;border-radius:50%;background:var(--gain);display:inline-block;flex-shrink:0;}
.status-dot.warn{background:#F6C95E;}
.icon-btn{width:38px;height:38px;border-radius:50%;background:var(--surf-low);border:1px solid var(--line);display:inline-flex;align-items:center;justify-content:center;cursor:pointer;flex-shrink:0;padding:0;}
.icon-btn:active{background:var(--surf-hi);}
.pill-link{display:inline-flex;align-items:center;gap:6px;padding:6px 11px;border-radius:999px;background:var(--surf-low);border:1px solid var(--line);font-size:12px;font-weight:600;color:var(--text);cursor:pointer;white-space:nowrap;}
.pill-link:active{background:var(--surf-hi);}
main{padding:14px;display:flex;flex-direction:column;gap:16px;flex:1;}
.hub-grid{display:grid;grid-template-columns:1fr 1fr;gap:10px;}
.hub-card{border-radius:16px;padding:13px 12px;display:flex;align-items:center;gap:10px;cursor:pointer;border:1px solid var(--line);background:var(--surf-low);text-align:left;transition:border-color .15s,background .15s;}
.hub-card.ai{background:var(--surf);border-color:rgba(104,51,234,.45);}
.hub-card:active{background:var(--surf-hi);}
.hub-ic{width:38px;height:38px;border-radius:12px;background:var(--surf-hi);display:flex;align-items:center;justify-content:center;flex-shrink:0;color:var(--text);}
.hub-card.ai .hub-ic{background:var(--pri);color:#fff;}
.hub-t{font-size:14px;font-weight:700;margin:0;white-space:nowrap;}
.hub-s{font-size:11px;color:var(--muted);margin:1px 0 0;white-space:nowrap;overflow:hidden;text-overflow:ellipsis;}
.sec-head{display:flex;align-items:center;justify-content:space-between;gap:8px;}
.sec-title{font-size:16px;font-weight:700;margin:0;}
.btn-xs{padding:5px 10px;border-radius:8px;background:var(--surf-low);border:1px solid var(--line);font-size:11px;color:var(--muted);cursor:pointer;}
.btn-xs:active{color:var(--text);background:var(--surf-hi);}
.asset-list{border-radius:16px;background:var(--surf-low);border:1px solid var(--line);overflow:hidden;user-select:none;}
.asset-row{position:relative;overflow:hidden;border-bottom:1px solid var(--line);}
.asset-row:last-child{border-bottom:0;}
.del-btn{position:absolute;top:0;right:0;bottom:0;width:64px;border:0;background:var(--loss);color:#fff;display:flex;flex-direction:column;align-items:center;justify-content:center;gap:2px;font-size:11px;font-weight:700;cursor:pointer;}
.row-fg{position:relative;z-index:2;background:var(--surf-low);display:flex;align-items:center;justify-content:space-between;gap:8px;padding:12px 11px;transition:transform .16s ease-out;touch-action:pan-y;cursor:grab;}
.row-fg.dragging{background:var(--surf-top);z-index:10;box-shadow:0 8px 24px rgba(0,0,0,.45);}
.row-dim{opacity:.42;}
.rl{display:flex;align-items:center;gap:6px;width:112px;flex-shrink:0;min-width:0;}
.drag-ic{color:var(--muted);opacity:.5;flex-shrink:0;display:flex;}
.sym-t{font-size:15px;font-weight:700;margin:0;white-space:nowrap;overflow:hidden;text-overflow:ellipsis;}
.sym-s{font-size:11px;color:var(--muted);margin:1px 0 0;}
.rr{text-align:right;flex:1;min-width:0;}
.pr{font-size:14px;font-weight:600;margin:0;font-variant-numeric:tabular-nums;}
.chg{font-size:11px;font-weight:600;margin:1px 0 0;font-variant-numeric:tabular-nums;}
.gain{color:var(--gain);}.loss{color:var(--loss);}.muted{color:var(--muted);}
.empty{border-radius:16px;background:var(--surf-low);border:1px solid var(--line);padding:26px 16px;text-align:center;}
.empty p{margin:6px 0 0;font-size:13px;color:var(--muted);}
.card{border-radius:16px;background:var(--surf-low);border:1px solid var(--line);padding:14px;display:flex;flex-direction:column;gap:10px;}
.ai-entry{border-radius:16px;background:var(--surf);border:1px solid rgba(104,51,234,.4);padding:13px 14px;display:flex;align-items:center;justify-content:space-between;gap:10px;cursor:pointer;}
.ai-entry:active{background:var(--surf-hi);}
.search-box{display:flex;align-items:center;gap:8px;background:var(--surf-low);border:1px solid var(--line);border-radius:12px;padding:9px 12px;}
.search-box:focus-within{border-color:var(--pri);}
.search-box input{flex:1;background:transparent;border:0;outline:0;font-size:14px;min-width:0;}
.search-box input::placeholder,.ta::placeholder{color:var(--muted);}
.clr-btn{background:transparent;border:0;padding:2px;color:var(--muted);cursor:pointer;display:none;}
.clr-btn.show{display:inline-flex;}
.chips{display:flex;gap:7px;overflow-x:auto;padding-bottom:2px;scrollbar-width:none;}
.chips::-webkit-scrollbar{display:none;}
.chip{padding:6px 13px;border-radius:999px;background:var(--surf-low);border:1px solid var(--line);color:var(--muted);font-size:12px;font-weight:600;white-space:nowrap;cursor:pointer;flex-shrink:0;}
.chip.active{background:var(--pri);border-color:var(--pri);color:#fff;}
.meta-row{display:flex;justify-content:space-between;align-items:center;font-size:12px;color:var(--muted);}
.meta-row .hi{color:var(--pri-soft);font-weight:700;}
.sc-top{display:flex;align-items:center;gap:6px;}
.badge{padding:2px 6px;border-radius:5px;background:var(--surf-hi);color:var(--muted);font-size:10px;font-weight:600;white-space:nowrap;}
.sc-name{font-size:12px;color:var(--muted);margin:2px 0 0;white-space:nowrap;overflow:hidden;text-overflow:ellipsis;}
.sc-reason{font-size:11px;color:var(--pri-soft);margin:3px 0 0;line-height:1.35;}
.ai-row{padding:12px;display:flex;align-items:center;justify-content:space-between;gap:10px;border-bottom:1px solid var(--line);}
.ai-row:last-child{border-bottom:0;}
.plus-btn{width:36px;height:36px;border-radius:10px;background:#000;border:1px solid var(--line);color:#fff;display:inline-flex;align-items:center;justify-content:center;cursor:pointer;flex-shrink:0;padding:0;}
.plus-btn:disabled{background:var(--surf-top);border-color:var(--line);color:#6E6E77;cursor:default;opacity:.75;}
.ta{width:100%;border-radius:12px;background:var(--surf);border:1px solid var(--line);padding:11px 12px;font-size:14px;resize:none;outline:0;min-height:80px;}
.ta:focus{border-color:var(--pri);}
.btn-pri{width:100%;padding:13px;border:0;border-radius:12px;background:var(--pri);color:#fff;font-size:14px;font-weight:700;display:inline-flex;align-items:center;justify-content:center;gap:8px;cursor:pointer;}
.btn-pri:disabled{opacity:.6;cursor:wait;}
.note-box{display:none;border-radius:12px;background:rgba(246,201,94,.12);border:1px solid rgba(246,201,94,.38);color:#F6C95E;padding:9px 12px;font-size:12px;line-height:1.4;}
.note-box.ok{background:rgba(58,227,106,.12);border-color:rgba(58,227,106,.35);color:var(--gain);}
.note-box.show{display:block;}
.footer{position:fixed;bottom:0;left:50%;transform:translateX(-50%);width:100%;max-width:440px;z-index:40;background:rgba(27,27,30,.96);backdrop-filter:blur(8px);border-top:1px solid var(--line);padding:11px 14px;display:flex;align-items:center;justify-content:space-between;gap:10px;}
.ft-info{min-width:0;flex:1;}
.ft-lbl{font-size:11px;color:var(--muted);margin:0;}
.ft-val{font-size:13px;font-weight:700;margin:2px 0 0;white-space:nowrap;overflow:hidden;text-overflow:ellipsis;}
.btn-cta{padding:11px 16px;border:0;border-radius:12px;background:var(--cta);color:var(--on-cta);font-size:13px;font-weight:700;display:inline-flex;align-items:center;gap:6px;cursor:pointer;white-space:nowrap;flex-shrink:0;}
.btn-cta:active{opacity:.88;}
.toast{position:fixed;bottom:78px;left:50%;transform:translateX(-50%);z-index:60;width:calc(100% - 28px);max-width:400px;border-radius:12px;background:var(--gain);color:#002B0E;padding:11px 14px;font-size:13px;font-weight:700;display:none;align-items:center;gap:8px;box-shadow:0 8px 24px rgba(0,0,0,.45);}
.toast.err{background:var(--loss);color:#fff;}
.toast.show{display:flex;}
.modal-bg{position:fixed;inset:0;z-index:70;background:rgba(0,0,0,.72);display:none;align-items:flex-end;justify-content:center;padding:12px;}
.modal-bg.show{display:flex;}
.modal{width:100%;max-width:420px;border-radius:18px;background:var(--surf-low);border:1px solid var(--line);padding:16px;display:flex;flex-direction:column;gap:10px;max-height:90vh;overflow-y:auto;}
.modal label{font-size:12px;color:var(--pri-soft);font-weight:600;display:block;margin-bottom:4px;}
.modal input{width:100%;padding:10px 11px;border-radius:10px;border:1px solid var(--line);background:var(--surf-hi);color:var(--text);font-size:13px;outline:0;}
.modal input:focus{border-color:var(--pri);}
.preset-grid{display:flex;flex-wrap:wrap;gap:6px;}
.pchip{padding:6px 10px;border-radius:999px;background:var(--surf);border:1px solid var(--line);color:var(--text);font-size:11px;font-weight:600;cursor:pointer;}
.pchip:active,.pchip.sel{background:var(--pri);border-color:var(--pri);color:#fff;}
@keyframes spin{to{transform:rotate(360deg);}}
.spin{animation:spin .9s linear infinite;}
</style>
</head>
<body>
<div class="app">

<!-- VIEW 1: HUB / MANAGE WATCHLIST (/) -->
<section id="view-hub" class="view">
  <header class="topbar">
    <div class="tb-l">
      <span class="status-dot"></span>
      <h1 class="tb-title">stock<span style="color:var(--muted)">! tft</span></h1>
    </div>
    <a href="/wifi" class="pill-link">
      <svg width="14" height="14" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round"><path d="M5 12.55a11 11 0 0 1 14.08 0M1.42 9a16 16 0 0 1 21.16 0M8.53 16.11a6 6 0 0 1 6.95 0"/><circle cx="12" cy="20" r="1" fill="currentColor"/></svg>
      <span>ตั้งค่า Wi-Fi</span>
    </a>
  </header>
  <main>
    <div class="hub-grid">
      <button type="button" class="hub-card" onclick="nav('/add')">
        <div class="hub-ic">
          <svg width="19" height="19" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.2" stroke-linecap="round"><circle cx="11" cy="11" r="7"/><path d="m20 20-3.5-3.5"/></svg>
        </div>
        <div style="min-width:0">
          <p class="hub-t">ค้นหาหุ้น</p>
          <p class="hub-s">เลือกจากรายการ</p>
        </div>
      </button>
      <button type="button" class="hub-card ai" onclick="nav('/ai')">
        <div class="hub-ic">
          <svg width="19" height="19" viewBox="0 0 24 24" fill="currentColor"><path d="M12 2l2.2 6.6L21 11l-6.8 2.4L12 20l-2.2-6.6L3 11l6.8-2.4L12 2zM19 3l.8 2.2L22 6l-2.2.8L19 9l-.8-2.2L16 6l2.2-.8L19 3z"/></svg>
        </div>
        <div style="min-width:0">
          <p class="hub-t">ค้นหาด้วย AI</p>
          <p class="hub-s">พิมพ์ข้อความหาหุ้น</p>
        </div>
      </button>
    </div>

    <div class="sec-head">
      <h2 id="hubTitle" class="sec-title">รายการโปรด</h2>
      <button type="button" class="btn-xs" onclick="resetHubList()">รีเซ็ต</button>
    </div>

    <div id="hubList" class="asset-list"></div>
    <div id="hubEmpty" class="empty" style="display:none">
      <svg width="28" height="28" viewBox="0 0 24 24" fill="none" stroke="#9E9EA7" stroke-width="1.8" stroke-linecap="round"><path d="M3 6h18M3 12h12M3 18h8M16 14l5 5M21 14l-5 5"/></svg>
      <p><b>ยังไม่มีหุ้นบนหน้าจอ ESP32</b></p>
      <p>กด “ค้นหาหุ้น” หรือ “ค้นหาด้วย AI” ด้านบนเพื่อเพิ่ม</p>
    </div>
    <p style="margin:0;font-size:11px;color:var(--muted);text-align:center">ปัดซ้ายเพื่อลบ • กดค้างแล้วลากขึ้น-ลงเพื่อเรียงลำดับ</p>
  </main>
  <footer class="footer">
    <div class="ft-info">
      <p class="ft-lbl">ลำดับบนจอ ESP32</p>
      <p id="hubOrder" class="ft-val">กำลังโหลด...</p>
    </div>
    <button type="button" class="btn-cta" onclick="saveHubOrder()">
      <svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.2" stroke-linecap="round" stroke-linejoin="round"><path d="M19 21H5a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h11l5 5v11a2 2 0 0 1-2 2z"/><path d="M17 21v-8H7v8M7 3v5h8"/></svg>
      <span>บันทึกลำดับ</span>
    </button>
  </footer>
</section>

<!-- VIEW 2: ADD STOCK (/add) -->
<section id="view-add" class="view">
  <header class="topbar">
    <div class="tb-l">
      <button type="button" class="icon-btn" onclick="nav('/')" aria-label="ย้อนกลับ">
        <svg width="18" height="18" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.3" stroke-linecap="round" stroke-linejoin="round"><path d="M15 18l-6-6 6-6"/></svg>
      </button>
      <div>
        <h1 class="tb-title" style="line-height:1.1">เพิ่มหุ้น</h1>
        <div style="display:flex;align-items:center;gap:5px;margin-top:2px;font-size:11px;color:var(--muted)">
          <span class="status-dot" style="width:6px;height:6px"></span><span>ESP32 พร้อมซิงค์</span>
        </div>
      </div>
    </div>
  </header>
  <main>
    <div class="ai-entry" onclick="nav('/ai')">
      <div style="display:flex;align-items:center;gap:12px">
        <div class="hub-ic" style="background:var(--pri);color:#fff;width:42px;height:42px">
          <svg width="20" height="20" viewBox="0 0 24 24" fill="currentColor"><path d="M12 2l2.2 6.6L21 11l-6.8 2.4L12 20l-2.2-6.6L3 11l6.8-2.4L12 2z"/></svg>
        </div>
        <div>
          <p style="margin:0;font-size:15px;font-weight:700">ค้นหาด้วย AI</p>
          <p style="margin:2px 0 0;font-size:11px;color:var(--muted)">พิมพ์คำอธิบายให้ AI ช่วยหาหุ้น</p>
        </div>
      </div>
      <svg width="18" height="18" viewBox="0 0 24 24" fill="none" stroke="#B39CFF" stroke-width="2.3" stroke-linecap="round" stroke-linejoin="round"><path d="M9 18l6-6-6-6"/></svg>
    </div>

    <div class="search-box">
      <svg width="17" height="17" viewBox="0 0 24 24" fill="none" stroke="#9E9EA7" stroke-width="2.2" stroke-linecap="round"><circle cx="11" cy="11" r="7"/><path d="m20 20-3.5-3.5"/></svg>
      <input id="addSearch" type="text" placeholder="ค้นหา Ticker หรือชื่อหุ้น เช่น NVDA, PTT, MTS-GOLD...">
      <button id="addClear" type="button" class="clr-btn" aria-label="ล้างคำค้นหา">
        <svg width="17" height="17" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.2" stroke-linecap="round"><path d="M18 6L6 18M6 6l12 12"/></svg>
      </button>
    </div>

    <div id="addChips" class="chips">
      <button type="button" class="chip active" data-f="all">ทั้งหมด</button>
      <button type="button" class="chip" data-f="US">หุ้นสหรัฐฯ</button>
      <button type="button" class="chip" data-f="ETF">ETF &amp; พันธบัตร</button>
      <button type="button" class="chip" data-f="TH">หุ้นไทย</button>
      <button type="button" class="chip" data-f="GOLD">ทองคำ</button>
      <button type="button" class="chip" data-f="selected">ที่เลือกไว้</button>
    </div>

    <div class="meta-row">
      <span id="addCount">พบ 0 รายการ</span>
      <span id="addSelBadge" class="hi">มีแล้ว 0 / 8 ตัว</span>
    </div>

    <div id="addList" class="asset-list" style="display:none"></div>
    <div id="addEmpty" class="empty" style="display:none">
      <p><b>ไม่พบหุ้นที่ตรงกับคำค้นหา</b></p>
      <p>ลองกด Enter เพื่อค้นหาสดจาก Yahoo Finance หรือใช้ค้นหาด้วย AI</p>
    </div>
  </main>
</section>

<!-- VIEW 3: AI SEARCH (/ai) -->
<section id="view-ai" class="view">
  <header class="topbar">
    <div class="tb-l">
      <button type="button" class="icon-btn" onclick="nav('/add')" aria-label="ย้อนกลับ">
        <svg width="18" height="18" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.3" stroke-linecap="round" stroke-linejoin="round"><path d="M15 18l-6-6 6-6"/></svg>
      </button>
      <h1 class="tb-title">ค้นหาด้วย AI</h1>
    </div>
    <button type="button" class="pill-link" onclick="openAiCfg()">
      <span id="aiCfgDot" class="status-dot"></span>
      <span>AI Inference</span>
    </button>
  </header>
  <main>
    <div class="card">
      <div style="display:flex;justify-content:space-between;align-items:center">
        <span style="display:flex;align-items:center;gap:7px;font-size:14px;font-weight:700">
          <svg width="17" height="17" viewBox="0 0 24 24" fill="#B39CFF"><path d="M12 2l2.2 6.6L21 11l-6.8 2.4L12 20l-2.2-6.6L3 11l6.8-2.4L12 2z"/></svg>
          <span>พิมพ์สิ่งที่อยากให้ AI ช่วยหา</span>
        </span>
        <button type="button" class="btn-xs" style="border:0;background:transparent" onclick="document.getElementById('aiPrompt').value='';document.getElementById('aiPrompt').focus()">ล้างข้อความ</button>
      </div>
      <textarea id="aiPrompt" class="ta" rows="3" placeholder="เช่น หุ้นชิป AI สหรัฐ, กองทุนปันผล, ทองคำแม่ทองสุก..."></textarea>
      <button id="aiRunBtn" type="button" class="btn-pri" onclick="runAiSearch()">
        <svg id="aiRunIc" width="17" height="17" viewBox="0 0 24 24" fill="currentColor"><path d="M12 2l2.2 6.6L21 11l-6.8 2.4L12 20l-2.2-6.6L3 11l6.8-2.4L12 2z"/></svg>
        <span id="aiRunLbl">ค้นหาหุ้นด้วย AI</span>
      </button>
    </div>

    <div id="aiNote" class="note-box"></div>

    <div class="sec-head">
      <h2 class="sec-title">ผลลัพธ์</h2>
      <span id="aiModeLbl" style="font-size:11px;color:var(--muted)">Pollinations ฟรี</span>
    </div>
    <div id="aiResults" class="asset-list" style="display:none"></div>
    <div id="aiEmpty" class="empty">
      <p>พิมพ์สิ่งที่อยากค้นหา แล้วกด “ค้นหาหุ้นด้วย AI”</p>
    </div>
  </main>
</section>

</div>

<!-- AI Inference Settings Modal -->
<div id="aiModal" class="modal-bg" onclick="if(event.target===this)closeAiCfg()">
  <div class="modal">
    <div class="sec-head">
      <h2 class="sec-title">ตั้งค่า AI Inference</h2>
      <button type="button" class="icon-btn" style="width:32px;height:32px" onclick="closeAiCfg()">
        <svg width="15" height="15" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.2" stroke-linecap="round"><path d="M18 6L6 18M6 6l12 12"/></svg>
      </button>
    </div>
    <div>
      <label>เลือกผู้ให้บริการฟรี (แตะเติมอัตโนมัติ)</label>
      <div class="preset-grid">
        <button type="button" class="pchip" onclick="applyPreset('pollinations')">Pollinations ฟรี</button>
        <button type="button" class="pchip" onclick="applyPreset('groq')">Groq ฟรี</button>
        <button type="button" class="pchip" onclick="applyPreset('openrouter')">OpenRouter ฟรี</button>
        <button type="button" class="pchip" onclick="applyPreset('gemini')">Gemini ฟรี</button>
        <button type="button" class="pchip" onclick="applyPreset('custom')">Custom Server</button>
      </div>
    </div>
    <div>
      <label>Endpoint URL</label>
      <input id="cfgAiUrl" type="url" placeholder="https://text.pollinations.ai/openai/v1/chat/completions">
    </div>
    <div>
      <label>Model</label>
      <input id="cfgAiModel" type="text" placeholder="openai-fast">
    </div>
    <div>
      <label>API Key (เว้นว่างได้สำหรับ Pollinations ฟรี)</label>
      <input id="cfgAiKey" type="password" placeholder="sk-... (เว้นว่างเพื่อใช้ค่าเดิม)">
    </div>
    <p style="margin:0;font-size:11px;color:var(--muted);line-height:1.4">หากใช้ Pollinations ฟรีแล้วติดคูลดาวน์ ระบบจะสลับไปค้นหาอัตโนมัติจาก Catalog + Yahoo ให้ทันที หรือใช้ Groq / OpenRouter / Gemini Key ฟรีเพื่อใช้งานไม่สะดุด</p>
    <button type="button" class="btn-pri" onclick="saveAiCfg()">บันทึกการตั้งค่า AI</button>
  </div>
</div>

<div id="toast" class="toast">
  <span id="toastTxt"></span>
</div>

<script>
let MAX_STOCKS = 8;
let origWatchlist = [];
let hubItems = [];
let catalogItems = [];
let selectedSet = new Set();
let liveResults = [];
let addFilter = 'all';
let aiResults = [];
let liveSearchTimer = null;

function esc(s){return String(s||'').replace(/&/g,'&amp;').replace(/</g,'&lt;').replace(/>/g,'&gt;').replace(/"/g,'&quot;');}
function fmtNum(v){
  const n = Number(v||0);
  if(!(n>0)) return '--';
  const d = n>=10000?0:(n>=1000?1:2);
  return n.toLocaleString('en-US',{minimumFractionDigits:d,maximumFractionDigits:d});
}
function showToast(msg,isErr){
  const el=document.getElementById('toast');
  document.getElementById('toastTxt').textContent=msg;
  el.className='toast show'+(isErr?' err':'');
  clearTimeout(el._t);
  el._t=setTimeout(()=>el.className='toast',2600);
}
function nav(path){
  if(location.pathname!==path) history.pushState({},'',path);
  showView(path);
}
function showView(path){
  const p = path==='/add'?'add':(path==='/ai'?'ai':'hub');
  document.getElementById('view-hub').classList.toggle('active',p==='hub');
  document.getElementById('view-add').classList.toggle('active',p==='add');
  document.getElementById('view-ai').classList.toggle('active',p==='ai');
  if(p==='hub') loadWatchlist();
  if(p==='add') loadCatalog();
  if(p==='ai'){loadAiCfg();syncSelectedFromEsp();}
  window.scrollTo(0,0);
}
window.addEventListener('popstate',()=>showView(location.pathname));

function sparkSvg(pts,chg,idx){
  const col = chg>0.005?'#3AE36A':(chg<-0.005?'#F25C6E':'#8A8A93');
  const w=62,h=26,pad=2;
  let arr = Array.isArray(pts)&&pts.length>=2?pts:[50,50];
  let mn=Math.min(...arr), mx=Math.max(...arr), sp=mx-mn;
  if(sp<0.0001) sp=1;
  const coords=arr.map((v,i)=>{
    const x=+(pad+i*(w-pad*2)/Math.max(1,arr.length-1)).toFixed(1);
    const y=+(h-pad-((v-mn)/sp)*(h-pad*2-2)).toFixed(1);
    return [x,y];
  });
  const line=coords.map((p,i)=>(i?'L':'M')+p[0]+','+p[1]).join(' ');
  const area=line+` L${coords[coords.length-1][0]},${h} L${coords[0][0]},${h} Z`;
  const last=coords[coords.length-1];
  const gid='sg'+idx;
  return `<svg width="${w}" height="${h}" viewBox="0 0 ${w} ${h}" style="flex-shrink:0"><defs><linearGradient id="${gid}" x1="0" y1="0" x2="0" y2="1"><stop offset="0%" stop-color="${col}" stop-opacity=".35"/><stop offset="100%" stop-color="${col}" stop-opacity="0"/></linearGradient></defs><path d="${area}" fill="url(#${gid})"/><path d="${line}" fill="none" stroke="${col}" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"/><circle cx="${last[0]}" cy="${last[1]}" r="2" fill="${col}"/></svg>`;
}

// ===== HUB / WATCHLIST =====
async function loadWatchlist(){
  try{
    const r = await fetch('/api/watchlist');
    if(r.status===403){location.href='/?need_wifi=1';return;}
    const d = await r.json();
    MAX_STOCKS = d.maxStocks || 8;
    hubItems = d.items || [];
    origWatchlist = JSON.parse(JSON.stringify(hubItems));
    selectedSet = new Set(hubItems.map(x=>String(x.symbol||'').toUpperCase()));
    renderHubList();
  }catch(e){showToast('โหลดรายการโปรดไม่สำเร็จ',true);}
}
function updateHubMeta(){
  const rows = Array.from(document.querySelectorAll('#hubList .asset-row'));
  document.getElementById('hubTitle').textContent = `รายการโปรด (${rows.length}/${MAX_STOCKS})`;
  document.getElementById('hubEmpty').style.display = rows.length?'none':'block';
  document.getElementById('hubList').style.display = rows.length?'block':'none';
  document.getElementById('hubOrder').textContent = rows.length?rows.map((r,i)=>`${i+1}.${r.dataset.sym}`).join(' → '):'ไม่มีหุ้นในรายการ';
}
function renderHubList(){
  const el = document.getElementById('hubList');
  el.innerHTML = hubItems.map((it,idx)=>{
    const chg = Number(it.changePct||0);
    const cls = chg>0.005?'gain':(chg<-0.005?'loss':'muted');
    const arr = chg>0.005?'↗ ':chg<-0.005?'↘ ':'';
    const pctTxt = it.valid ? `${arr}${Math.abs(chg).toFixed(2)}%` : 'โหลด...';
    return `<div class="asset-row" data-sym="${esc(it.symbol)}">
      <button type="button" class="del-btn" onclick="delHubRow(this)">
        <svg width="15" height="15" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.2" stroke-linecap="round"><path d="M3 6h18M8 6V4h8v2M6 6l1 14h10l1-14"/></svg>
        <span>ลบ</span>
      </button>
      <div class="row-fg">
        <div class="rl">
          <span class="drag-ic"><svg width="15" height="15" viewBox="0 0 24 24" fill="currentColor"><circle cx="9" cy="6" r="1.6"/><circle cx="15" cy="6" r="1.6"/><circle cx="9" cy="12" r="1.6"/><circle cx="15" cy="12" r="1.6"/><circle cx="9" cy="18" r="1.6"/><circle cx="15" cy="18" r="1.6"/></svg></span>
          <div style="min-width:0">
            <p class="sym-t">${esc(it.symbol)}</p>
            <p class="sym-s">${esc(it.exchange||'US')}</p>
          </div>
        </div>
        ${sparkSvg(it.sparkline,chg,idx)}
        <div class="rr">
          <p class="pr">${fmtNum(it.price)} <span style="font-size:10px;color:var(--muted)">${esc(it.currency||'USD')}</span></p>
          <p class="chg ${cls}">${pctTxt}</p>
        </div>
      </div>
    </div>`;
  }).join('');
  updateHubMeta();
}
function delHubRow(btn){
  const row=btn.closest('.asset-row');
  if(!row) return;
  const sym=row.dataset.sym;
  row.remove();
  updateHubMeta();
  showToast(`นำ ${sym} ออกแล้ว — กดบันทึกลำดับเพื่อยืนยัน`);
}
function resetHubList(){
  hubItems = JSON.parse(JSON.stringify(origWatchlist));
  renderHubList();
  showToast('รีเซ็ตลำดับเดิมแล้ว');
}
async function saveHubOrder(){
  const syms = Array.from(document.querySelectorAll('#hubList .asset-row')).map(r=>r.dataset.sym);
  try{
    const r = await fetch('/api/watchlist',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({symbols:syms})});
    const d = await r.json();
    if(!r.ok||!d.ok){showToast('บันทึกไม่สำเร็จ',true);return;}
    showToast(`บันทึกลำดับ ${d.count} หุ้นลงจอ ESP32 สำเร็จ`);
    await loadWatchlist();
  }catch(e){showToast('เชื่อมต่อ ESP32 ไม่ได้',true);}
}

// Swipe-left + long-press drag reorder on Hub list
(function(){
  const list=document.getElementById('hubList');
  let active=null,sx=0,sy=0,mode=null,tmr=null;
  function closeSwipes(ex){
    list.querySelectorAll('.asset-row').forEach(r=>{
      if(r!==ex){r.querySelector('.row-fg').style.transform='translateX(0)';r.dataset.sw='0';}
    });
  }
  function clearDrag(){
    list.querySelectorAll('.asset-row').forEach(r=>{
      r.classList.remove('row-dim');
      r.querySelector('.row-fg').classList.remove('dragging');
    });
  }
  list.addEventListener('pointerdown',e=>{
    if(e.target.closest('.del-btn')) return;
    const fg=e.target.closest('.row-fg'); if(!fg) return;
    active=fg.closest('.asset-row'); sx=e.clientX; sy=e.clientY; mode=null;
    try{fg.setPointerCapture(e.pointerId);}catch(_){}
    tmr=setTimeout(()=>{
      if(!active||mode==='swipe') return;
      mode='drag'; closeSwipes();
      list.querySelectorAll('.asset-row').forEach(r=>{if(r!==active)r.classList.add('row-dim');});
      fg.classList.add('dragging');
    },290);
  });
  list.addEventListener('pointermove',e=>{
    if(!active) return;
    const fg=active.querySelector('.row-fg');
    const dx=e.clientX-sx, dy=e.clientY-sy;
    if(mode===null && Math.abs(dx)>10 && Math.abs(dx)>Math.abs(dy)){
      clearTimeout(tmr); mode='swipe'; closeSwipes(active);
    }
    if(mode==='swipe'){
      const base=active.dataset.sw==='1'?-64:0;
      const nx=Math.max(-64,Math.min(0,base+dx));
      fg.style.transition='none'; fg.style.transform=`translateX(${nx}px)`;
    }else if(mode==='drag'){
      e.preventDefault();
      const rc=active.getBoundingClientRect();
      if(e.clientY<rc.top-4 && active.previousElementSibling){
        list.insertBefore(active,active.previousElementSibling); updateHubMeta();
      }else if(e.clientY>rc.bottom+4 && active.nextElementSibling){
        list.insertBefore(active.nextElementSibling,active); updateHubMeta();
      }
    }
  });
  function end(e){
    clearTimeout(tmr); if(!active) return;
    const fg=active.querySelector('.row-fg');
    if(mode==='swipe'){
      const dx=e.clientX-sx;
      const open=active.dataset.sw==='1'?(dx<20):(dx<-24);
      fg.style.transition=''; fg.style.transform=open?'translateX(-64px)':'translateX(0)';
      active.dataset.sw=open?'1':'0';
    }else if(mode==='drag'){clearDrag();}
    active=null; mode=null;
  }
  list.addEventListener('pointerup',end);
  list.addEventListener('pointercancel',end);
})();

// ===== ADD STOCK (/add) =====
async function loadCatalog(){
  try{
    const r = await fetch('/api/catalog');
    if(r.status===403){location.href='/?need_wifi=1';return;}
    const d = await r.json();
    MAX_STOCKS = d.maxStocks || 8;
    catalogItems = d.items || [];
    selectedSet = new Set((d.watchlist || []).map(x=>String(x||'').toUpperCase()));
    renderAddList();
  }catch(e){showToast('โหลดรายการหุ้นไม่สำเร็จ',true);}
}
function renderAddList(){
  const q = document.getElementById('addSearch').value.trim().toLowerCase();
  document.getElementById('addClear').classList.toggle('show',q.length>0);

  const combined = [...catalogItems];
  liveResults.forEach(lr=>{
    if(!combined.some(c=>c.symbol.toUpperCase()===lr.symbol.toUpperCase())) combined.push(lr);
  });

  const filtered = combined.filter(it=>{
    const sel = selectedSet.has(it.symbol.toUpperCase());
    const mf = addFilter==='all' || (addFilter==='selected'&&sel) || it.category===addFilter;
    const ms = !q || it.symbol.toLowerCase().includes(q) || String(it.name||'').toLowerCase().includes(q);
    return mf && ms;
  });

  // Allow adding custom ticker directly when typed
  const qu = q.toUpperCase();
  if(qu && /^[A-Z0-9.\-=]{1,14}$/.test(qu) && !filtered.some(x=>x.symbol.toUpperCase()===qu)){
    const isTh = addFilter==='TH';
    const cs = (isTh && !qu.includes('.')) ? qu+'.BK' : qu;
    filtered.unshift({symbol:cs,name:'เพิ่ม Ticker นี้เข้าจอ ESP32',market:isTh?'SET':'CUSTOM',category:isTh?'TH':'US'});
  }

  document.getElementById('addCount').textContent = `พบ ${filtered.length} รายการ`;
  document.getElementById('addSelBadge').textContent = `มีแล้ว ${selectedSet.size} / ${MAX_STOCKS} ตัว`;

  const el = document.getElementById('addList');
  document.getElementById('addEmpty').style.display = filtered.length?'none':'block';
  el.style.display = filtered.length?'block':'none';
  el.innerHTML = filtered.map(it=>{
    const sel = selectedSet.has(String(it.symbol||'').toUpperCase());
    return `<div class="ai-row">
      <div style="min-width:0;flex:1">
        <div class="sc-top">
          <span style="font-size:15px;font-weight:700">${esc(it.symbol)}</span>
          <span class="badge">${esc(it.market||it.category||'US')}</span>
        </div>
        <p class="sc-name">${esc(it.name)}</p>
      </div>
      <button type="button" class="plus-btn" ${sel?'disabled':''} onclick="addSingleStock('${esc(it.symbol)}', this)" aria-label="เพิ่มเข้าจอ">
        <svg width="17" height="17" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.6" stroke-linecap="round"><path d="M12 5v14M5 12h14"/></svg>
      </button>
    </div>`;
  }).join('');
}
document.querySelectorAll('#addChips .chip').forEach(ch=>{
  ch.addEventListener('click',()=>{
    addFilter=ch.dataset.f;
    document.querySelectorAll('#addChips .chip').forEach(c=>c.classList.toggle('active',c===ch));
    renderAddList();
  });
});
document.getElementById('addSearch').addEventListener('input',e=>{
  const v=e.target.value.trim();
  liveResults=[];
  renderAddList();
  clearTimeout(liveSearchTimer);
  if(v.length>=2){
    liveSearchTimer=setTimeout(()=>fetchLiveSearch(v),550);
  }
});
document.getElementById('addClear').addEventListener('click',()=>{
  document.getElementById('addSearch').value='';
  liveResults=[];
  renderAddList();
});
async function fetchLiveSearch(q){
  try{
    const r = await fetch('/api/search-live?q='+encodeURIComponent(q));
    if(!r.ok) return;
    const d = await r.json();
    liveResults = (d.results||[]).map(x=>({
      symbol:x.ticker, name:x.name, market:x.market,
      category:(x.ticker==='MTS-GOLD'||x.ticker==='GC=F')?'GOLD':(String(x.ticker).endsWith('.BK')?'TH':(String(x.ticker).includes('-USD')?'CRYPTO':'US'))
    }));
    renderAddList();
  }catch(_){}
}
// ===== AI SEARCH (/ai) =====
async function loadAiCfg(){
  try{
    const r = await fetch('/api/ai-config');
    if(!r.ok) return;
    const d = await r.json();
    document.getElementById('cfgAiUrl').value = d.endpoint || '';
    document.getElementById('cfgAiModel').value = d.model || 'openai-fast';
    const isFree = (d.endpoint||'').includes('pollinations') && !d.hasKey;
    document.getElementById('aiModeLbl').textContent = isFree ? 'Pollinations ฟรี' : (d.model||'Custom AI');
    document.getElementById('aiCfgDot').className = 'status-dot' + ((d.hasKey||isFree)?'':' warn');
  }catch(_){}
}
function openAiCfg(){loadAiCfg();document.getElementById('aiModal').classList.add('show');}
function closeAiCfg(){document.getElementById('aiModal').classList.remove('show');}
function applyPreset(name){
  const u=document.getElementById('cfgAiUrl'), m=document.getElementById('cfgAiModel');
  if(name==='pollinations'){u.value='https://text.pollinations.ai/openai/v1/chat/completions';m.value='openai-fast';}
  if(name==='groq'){u.value='https://api.groq.com/openai/v1/chat/completions';m.value='llama-3.3-70b-versatile';}
  if(name==='openrouter'){u.value='https://openrouter.ai/api/v1/chat/completions';m.value='google/gemma-3-12b-it:free';}
  if(name==='gemini'){u.value='https://generativelanguage.googleapis.com/v1beta/openai/chat/completions';m.value='gemini-2.5-flash';}
  if(name==='custom'){u.value='';m.value='';u.focus();}
}
async function saveAiCfg(){
  const payload={endpoint:document.getElementById('cfgAiUrl').value.trim(),model:document.getElementById('cfgAiModel').value.trim()};
  const k=document.getElementById('cfgAiKey').value.trim();
  if(k) payload.apiKey=k;
  try{
    const r=await fetch('/api/ai-config',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(payload)});
    if(!r.ok){showToast('บันทึกไม่สำเร็จ',true);return;}
    document.getElementById('cfgAiKey').value='';
    closeAiCfg();
    loadAiCfg();
    showToast('บันทึกการตั้งค่า AI Inference แล้ว');
  }catch(e){showToast('เชื่อมต่อ ESP32 ไม่ได้',true);}
}

async function syncSelectedFromEsp(){
  try{
    const r = await fetch('/api/watchlist');
    if(!r.ok) return;
    const d = await r.json();
    MAX_STOCKS = d.maxStocks || 8;
    selectedSet = new Set((d.items||[]).map(x=>String(x.symbol||'').toUpperCase()));
    const b = document.getElementById('addSelBadge');
    if(b) b.textContent = `มีแล้ว ${selectedSet.size} / ${MAX_STOCKS} ตัว`;
    if(aiResults.length) renderAiResults();
  }catch(_){}
}

function renderAiResults(){
  const resEl = document.getElementById('aiResults');
  document.getElementById('aiEmpty').style.display = aiResults.length?'none':'block';
  resEl.style.display = aiResults.length?'block':'none';
  resEl.innerHTML = aiResults.map(it=>{
    const sym = String(it.ticker||'').toUpperCase();
    const isAdded = selectedSet.has(sym);
    return `<div class="ai-row">
      <div style="min-width:0;flex:1">
        <div class="sc-top">
          <span style="font-size:15px;font-weight:700">${esc(it.ticker)}</span>
          <span class="badge">${esc(it.market||'US')}</span>
        </div>
        <p class="sc-name">${esc(it.name)}</p>
        ${it.reason?`<p class="sc-reason">${esc(it.reason)}</p>`:''}
      </div>
      <button type="button" class="plus-btn" ${isAdded?'disabled':''} onclick="addSingleStock('${esc(it.ticker)}', this)" aria-label="เพิ่มเข้าจอ">
        <svg width="17" height="17" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.6" stroke-linecap="round"><path d="M12 5v14M5 12h14"/></svg>
      </button>
    </div>`;
  }).join('');
}

async function runAiSearch(){
  const ta = document.getElementById('aiPrompt');
  const prompt = ta.value.trim();
  if(!prompt){showToast('กรุณาพิมพ์ข้อความที่ต้องการค้นหา',true);ta.focus();return;}
  const btn = document.getElementById('aiRunBtn');
  const lbl = document.getElementById('aiRunLbl');
  const note = document.getElementById('aiNote');
  btn.disabled=true; lbl.textContent='กำลังค้นหาด้วย AI...';
  note.className='note-box';
  try{
    await syncSelectedFromEsp();
    const r = await fetch('/api/ai-search',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({prompt})});
    const d = await r.json();
    if(r.status===403){location.href='/?need_wifi=1';return;}
    aiResults = d.results || [];
    if(d.mode==='inference'){
      note.textContent='วิเคราะห์สำเร็จผ่าน AI Inference';
      note.className='note-box ok show';
    }else if(d.error){
      note.textContent=d.error;
      note.className='note-box show';
    }
    renderAiResults();
    if(!aiResults.length) showToast(d.error||'ไม่พบผลลัพธ์',true);
  }catch(e){showToast('เชื่อมต่อ AI Proxy ไม่สำเร็จ',true);}
  btn.disabled=false; lbl.textContent='ค้นหาหุ้นด้วย AI';
}

async function addSingleStock(ticker, btn){
  const sym = String(ticker||'').toUpperCase();
  if(!sym) return;
  if(selectedSet.has(sym)){if(btn)btn.disabled=true;return;}
  if(selectedSet.size>=MAX_STOCKS){showToast(`รายการโปรดเต็มแล้ว (สูงสุด ${MAX_STOCKS} ตัว)`,true);return;}
  if(btn) btn.disabled=true;
  try{
    const wr = await fetch('/api/watchlist');
    const wd = await wr.json();
    MAX_STOCKS = wd.maxStocks || 8;
    const merged = (wd.items||[]).map(x=>String(x.symbol||'').toUpperCase());
    if(!merged.includes(sym)){
      if(merged.length>=MAX_STOCKS){
        selectedSet = new Set(merged);
        const b = document.getElementById('addSelBadge');
        if(b) b.textContent = `มีแล้ว ${selectedSet.size} / ${MAX_STOCKS} ตัว`;
        if(btn) btn.disabled=false;
        showToast(`รายการโปรดเต็มแล้ว (สูงสุด ${MAX_STOCKS} ตัว)`,true);
        return;
      }
      merged.push(sym);
    }
    const sr = await fetch('/api/watchlist',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({symbols:merged})});
    const sd = await sr.json();
    if(!sr.ok||!sd.ok){
      if(btn) btn.disabled=false;
      showToast('เพิ่มเข้าจอไม่สำเร็จ',true);
      return;
    }
    selectedSet = new Set(merged);
    const b = document.getElementById('addSelBadge');
    if(b) b.textContent = `มีแล้ว ${selectedSet.size} / ${MAX_STOCKS} ตัว`;
    if(btn) btn.disabled=true;
    showToast(`เพิ่ม ${sym} เข้ารายการโปรดแล้ว`);
  }catch(e){
    if(btn) btn.disabled=false;
    showToast('เชื่อมต่อ ESP32 ไม่ได้',true);
  }
}

showView(location.pathname);
</script>
</body>
</html>
)rawliteral";
