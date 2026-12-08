$b64 = [System.IO.File]::ReadAllText("C:\Users\TaySt\Downloads\RRTool\RRTool_Public\2_src_port\logo_b64.txt")

$htmlBefore = @'
<!DOCTYPE html>
<html lang="de">
<head>
<meta charset="utf-8">
<title>SUPPLY Checker - Holiday Edition</title>
<style>
:root {
  color-scheme: dark;
  --bg-main:   #09090c;
  --bg-panel:  #0e0e13;
  --card:      #13131a;
  --card-2:    #181822;
  --line:      #1a1a24;
  --line-2:    #252535;
  --text:      #f0f0f8;
  --muted:     #7f7f94;
  --faint:     #525266;
  --pink:      #f06c9b;
  --pink-hi:   #ff85b3;
  --pink-lo:   rgba(240, 108, 155, 0.14);
  --pink-glow: rgba(240, 108, 155, 0.35);
  --purple:    #a855f7;
  --purple-hi: #c084fc;
  --purple-lo: rgba(168, 85, 247, 0.16);
  --green:     #22c55e;
  --green-hi:  #4ade80;
  --green-lo:  rgba(34, 197, 94, 0.16);
  --red:       #f87171;
  --red-lo:    rgba(248, 113, 113, 0.16);
  --amber:     #f59e0b;
  --snow:      #e2e8f0;
}

* { box-sizing: border-box; margin: 0; padding: 0; }
html, body { height: 100%; width: 100%; overflow: hidden; }
body {
  background: var(--bg-main);
  color: var(--text);
  font: 12px/1.38 'Inter', 'Segoe UI Variable Text', 'Segoe UI', system-ui, sans-serif;
  -webkit-font-smoothing: antialiased;
  user-select: none;
}
button, input { font: inherit; color: inherit; }

#app {
  position: fixed;
  inset: 0;
  display: flex;
  flex-direction: column;
  background: var(--bg-main);
  border: 1px solid #232332;
  border-radius: 9px;
  overflow: hidden;
  box-shadow: 0 24px 80px rgba(0, 0, 0, 0.95);
}

/* Falling snow canvas */
#snow-canvas {
  position: absolute;
  inset: 0;
  pointer-events: none;
  z-index: 1;
}

/* Festive Header */
header {
  position: relative;
  z-index: 10;
  display: flex;
  align-items: center;
  justify-content: space-between;
  height: 52px;
  padding: 0 16px;
  background: linear-gradient(180deg, #12121a 0%, #0c0c11 100%);
  border-bottom: 1px solid var(--line);
  cursor: grab;
}
header.dragging { cursor: grabbing; }

.head-left {
  display: flex;
  align-items: center;
  gap: 12px;
}

.logo-xmas-wrap {
  position: relative;
  width: 40px;
  height: 40px;
  display: flex;
  align-items: center;
  justify-content: center;
  filter: drop-shadow(0 0 10px rgba(168, 85, 247, 0.55));
}
.logo-xmas-img {
  width: 100%;
  height: 100%;
  object-fit: contain;
  transform: translateY(-2px);
}

.brand-titles {
  display: flex;
  align-items: center;
  gap: 9px;
}
.brand-title {
  font-size: 14.5px;
  font-weight: 800;
  letter-spacing: 0.08em;
  color: #ffffff;
  text-transform: uppercase;
}
.brand-title span {
  background: linear-gradient(135deg, var(--pink-hi) 0%, var(--purple-hi) 100%);
  -webkit-background-clip: text;
  -webkit-text-fill-color: transparent;
}

.pill-xmas {
  display: inline-flex;
  align-items: center;
  gap: 4px;
  padding: 2.5px 8px;
  border-radius: 5px;
  background: rgba(240, 108, 155, 0.12);
  border: 1px solid rgba(240, 108, 155, 0.3);
  color: var(--pink-hi);
  font-size: 11px;
  font-weight: 700;
  font-family: ui-monospace, 'Cascadia Mono', monospace;
}
.pill-xmas .snow-icon { font-size: 10px; }

.head-center {
  position: absolute;
  left: 50%;
  transform: translateX(-50%);
  display: flex;
  align-items: center;
  gap: 8px;
  font-size: 12px;
  font-weight: 600;
  color: #8c8c9e;
  letter-spacing: 0.05em;
  text-transform: uppercase;
  pointer-events: none;
}
.head-center .star {
  color: var(--pink);
}

.head-right {
  display: flex;
  align-items: center;
  gap: 5px;
  z-index: 10;
}
.ctrl-btn {
  width: 28px;
  height: 28px;
  border: 0;
  border-radius: 6px;
  background: transparent;
  color: #79798c;
  font-size: 14px;
  cursor: pointer;
  display: grid;
  place-items: center;
  transition: all 0.15s;
}
.ctrl-btn:hover {
  color: #fff;
  background: #1c1c28;
}
.ctrl-btn.close:hover {
  background: #e11d48;
  color: #fff;
}

/* Main Layout Grid */
.content-grid {
  position: relative;
  z-index: 5;
  flex: 1;
  display: grid;
  grid-template-columns: 340px 1fr;
  gap: 14px;
  padding: 12px 16px 10px;
  overflow: hidden;
}

/* Left Column */
.col-left {
  display: flex;
  flex-direction: column;
  gap: 10px;
  overflow-y: auto;
}
.col-left::-webkit-scrollbar { width: 4px; }
.col-left::-webkit-scrollbar-thumb { background: #222230; border-radius: 2px; }

/* Right Column */
.col-right {
  display: flex;
  flex-direction: column;
  gap: 10px;
  overflow-y: auto;
  padding-right: 2px;
}
.col-right::-webkit-scrollbar { width: 4px; }
.col-right::-webkit-scrollbar-thumb { background: #222230; border-radius: 2px; }

/* Panels */
.box {
  background: var(--bg-panel);
  border: 1px solid var(--line);
  border-radius: 8px;
  padding: 10px 13px;
  display: flex;
  flex-direction: column;
  gap: 7px;
  position: relative;
  overflow: hidden;
}
.box::before {
  content: '';
  position: absolute;
  top: 0; left: 0; right: 0; height: 1px;
  background: linear-gradient(90deg, transparent, rgba(240, 108, 155, 0.4), transparent);
}

.box-title {
  font-size: 10.5px;
  font-weight: 700;
  letter-spacing: 0.08em;
  text-transform: uppercase;
  color: var(--pink-hi);
  display: flex;
  align-items: center;
  justify-content: space-between;
}
.box-title.xmas {
  color: var(--purple-hi);
}

.tele-list {
  display: flex;
  flex-direction: column;
  gap: 5.5px;
}
.tele-row {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 10px;
  font-size: 11.5px;
}
.tele-k {
  color: var(--muted);
  font-weight: 500;
}
.tele-v {
  color: #ebebf5;
  font-weight: 600;
  text-align: right;
  overflow: hidden;
  text-overflow: ellipsis;
  white-space: nowrap;
}
.tele-v.mono {
  font-family: ui-monospace, 'Cascadia Mono', monospace;
  font-size: 11px;
}
.tele-v.green { color: var(--green-hi); }
.tele-v.pink { color: var(--pink-hi); }

/* Hardware Box */
.hw-box {
  background: linear-gradient(180deg, #13131c 0%, #0d0d13 100%);
  border: 1px solid var(--line-2);
  border-radius: 8px;
  padding: 10px 13px;
  display: flex;
  flex-direction: column;
  gap: 6px;
}
.hw-item {
  display: flex;
  flex-direction: column;
  gap: 1.5px;
}
.hw-label {
  font-size: 9.5px;
  color: #6a6a7c;
  font-weight: 700;
  text-transform: uppercase;
  letter-spacing: 0.06em;
}
.hw-val {
  font-size: 11.8px;
  font-weight: 600;
  color: #f3f3fb;
  white-space: nowrap;
  overflow: hidden;
  text-overflow: ellipsis;
}
.hw-val.mono {
  font-family: ui-monospace, 'Cascadia Mono', monospace;
  font-size: 11.5px;
}

/* Driver Card */
.driver-card {
  border-radius: 8px;
  border: 1px solid var(--line);
  background: #111118;
  padding: 9px 13px;
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 10px;
}
.drv-info {
  display: flex;
  flex-direction: column;
  gap: 2px;
}
.drv-name {
  font-size: 12px;
  font-weight: 700;
  color: #ffffff;
}
.drv-sub {
  font-size: 10.5px;
  color: var(--muted);
}
.drv-pill {
  padding: 4px 10px;
  border-radius: 5px;
  font-size: 11px;
  font-weight: 700;
  letter-spacing: 0.05em;
  text-transform: uppercase;
}
.drv-pill.active {
  background: var(--green-lo);
  color: var(--green-hi);
  border: 1px solid rgba(34, 197, 94, 0.4);
  box-shadow: 0 0 12px rgba(34, 197, 94, 0.3);
}
.drv-pill.inactive {
  background: rgba(240, 108, 155, 0.12);
  color: var(--pink-hi);
  border: 1px solid rgba(240, 108, 155, 0.35);
}

/* Right Section Categories */
.cat-sec {
  background: var(--bg-panel);
  border: 1px solid var(--line);
  border-radius: 8px;
  overflow: hidden;
}
.cat-head {
  padding: 6px 13px;
  background: #13131c;
  border-bottom: 1px solid var(--line);
  font-size: 10.5px;
  font-weight: 700;
  letter-spacing: 0.08em;
  text-transform: uppercase;
  color: var(--pink);
  display: flex;
  align-items: center;
  justify-content: space-between;
}
.cat-head.purple {
  color: var(--purple-hi);
}
.cat-badge {
  font-size: 10px;
  font-weight: 600;
  color: var(--muted);
}

.check-table {
  display: flex;
  flex-direction: column;
}
.check-row {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 12px;
  padding: 6px 13px;
  border-top: 1px solid rgba(255, 255, 255, 0.03);
  font-size: 11.8px;
}
.check-row:first-child { border-top: 0; }
.check-row:hover { background: rgba(255, 255, 255, 0.018); }

.c-name {
  color: #e0e0ee;
  font-weight: 500;
}
.c-right {
  display: flex;
  align-items: center;
  gap: 8px;
}
.c-badge {
  font-size: 10.5px;
  font-weight: 700;
  letter-spacing: 0.04em;
  padding: 2px 7.5px;
  border-radius: 4px;
}
.c-badge.ok {
  color: var(--green-hi);
  background: var(--green-lo);
  border: 1px solid rgba(34, 197, 94, 0.3);
}
.c-badge.bad {
  color: var(--pink-hi);
  background: var(--pink-lo);
  border: 1px solid rgba(240, 108, 155, 0.4);
  animation: pulse-bad 1.5s infinite ease-in-out;
}
.c-badge.warn {
  color: var(--amber);
  background: rgba(245, 158, 11, 0.15);
  border: 1px solid rgba(245, 158, 11, 0.3);
}

@keyframes pulse-bad {
  0%, 100% { box-shadow: 0 0 0 0 rgba(240, 108, 155, 0.3); }
  50% { box-shadow: 0 0 10px 1px rgba(240, 108, 155, 0.6); }
}

/* Dedicated dControl Buttons */
.check-row.dcontrol-row {
  background: linear-gradient(90deg, rgba(240, 108, 155, 0.06) 0%, rgba(168, 85, 247, 0.04) 100%);
  border-bottom: 1px solid rgba(255, 255, 255, 0.05);
  padding: 7px 13px;
}
.btn-dc {
  height: 24px;
  padding: 0 9px;
  border-radius: 4px;
  font-size: 10.5px;
  font-weight: 700;
  letter-spacing: 0.03em;
  cursor: pointer;
  display: inline-flex;
  align-items: center;
  gap: 4px;
  transition: all 0.14s ease;
}
.btn-dc.off {
  background: rgba(244, 63, 94, 0.14);
  border: 1px solid rgba(244, 63, 94, 0.45);
  color: #ff758f;
}
.btn-dc.off:hover {
  background: #f43f5e;
  color: #fff;
  box-shadow: 0 0 10px rgba(244, 63, 94, 0.5);
}
.btn-dc.on {
  background: rgba(34, 197, 94, 0.14);
  border: 1px solid rgba(34, 197, 94, 0.45);
  color: #4ade80;
}
.btn-dc.on:hover {
  background: #22c55e;
  color: #0b0b0e;
  box-shadow: 0 0 10px rgba(34, 197, 94, 0.5);
}

/* Bottom Bar */
.bottom-bar {
  position: relative;
  z-index: 10;
  padding: 9px 16px 12px;
  background: linear-gradient(180deg, #0d0d13 0%, #08080c 100%);
  border-top: 1px solid var(--line);
  display: flex;
  flex-direction: column;
  gap: 8px;
}

/* Huge Glowing Update / Fix Button */
.btn-update {
  width: 100%;
  height: 40px;
  display: flex;
  align-items: center;
  justify-content: center;
  gap: 10px;
  border-radius: 7px;
  background: linear-gradient(135deg, rgba(240, 108, 155, 0.25) 0%, rgba(168, 85, 247, 0.2) 100%);
  border: 1px solid var(--pink);
  color: #ffffff;
  font-size: 13px;
  font-weight: 700;
  letter-spacing: 0.08em;
  text-transform: uppercase;
  cursor: pointer;
  box-shadow: 0 0 16px rgba(240, 108, 155, 0.28);
  transition: all 0.16s ease;
}
.btn-update:hover:not(:disabled) {
  background: linear-gradient(135deg, #f06c9b 0%, #a855f7 100%);
  box-shadow: 0 0 28px rgba(240, 108, 155, 0.55);
  transform: translateY(-1px);
}
.btn-update.all-ok {
  background: linear-gradient(135deg, rgba(34, 197, 94, 0.22) 0%, rgba(22, 163, 74, 0.16) 100%);
  border-color: var(--green);
  box-shadow: 0 0 16px rgba(34, 197, 94, 0.28);
}
.btn-update.all-ok:hover:not(:disabled) {
  background: linear-gradient(135deg, #22c55e 0%, #16a34a 100%);
  box-shadow: 0 0 28px rgba(34, 197, 94, 0.55);
}
.btn-update:disabled {
  opacity: 0.55;
  cursor: wait;
}

.sub-actions {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 6px;
}
.btn-sub {
  height: 28px;
  padding: 0 10px;
  border-radius: 5px;
  border: 1px solid #232332;
  background: #14141d;
  color: #c8c8d8;
  font-size: 11px;
  font-weight: 600;
  cursor: pointer;
  display: inline-flex;
  align-items: center;
  gap: 5px;
  transition: all 0.14s;
}
.btn-sub:hover {
  border-color: var(--pink);
  color: #fff;
  background: #191926;
}
.btn-sub.dc-off {
  border-color: rgba(244, 63, 94, 0.4);
  color: #ff859b;
}
.btn-sub.dc-off:hover {
  background: rgba(244, 63, 94, 0.2);
  border-color: #f43f5e;
  color: #fff;
}
.btn-sub.dc-on {
  border-color: rgba(34, 197, 94, 0.4);
  color: #4ade80;
}
.btn-sub.dc-on:hover {
  background: rgba(34, 197, 94, 0.2);
  border-color: #22c55e;
  color: #fff;
}
.btn-sub.reboot {
  border-color: rgba(245, 158, 11, 0.35);
  color: #fbbf24;
}
.btn-sub.reboot:hover {
  background: rgba(245, 158, 11, 0.15);
  border-color: var(--amber);
}

/* Log Console Modal Drawer */
.log-drawer {
  background: #08080c;
  border: 1px solid var(--line-2);
  border-radius: 6px;
  padding: 6px 10px;
  max-height: 80px;
  overflow-y: auto;
  font: 11px/1.4 ui-monospace, 'Cascadia Mono', monospace;
  color: #8c8c9e;
  display: flex;
  flex-direction: column;
  gap: 2px;
}
.log-drawer.hidden { display: none; }
.log-drawer::-webkit-scrollbar { width: 3px; }
.log-drawer::-webkit-scrollbar-thumb { background: #22222e; }

.log-entry { display: flex; gap: 6px; }
.l-time { color: #4e4e5e; }
.l-tag { font-weight: 700; color: var(--pink); }
.l-tag.ok { color: var(--green-hi); }
.l-tag.err { color: var(--red); }
.l-tag.warn { color: var(--amber); }
</style>
</head>
<body>
<div id="app">
  <canvas id="snow-canvas"></canvas>

  <!-- Top bar -->
  <header id="head">
    <div class="head-left">
      <!-- 3D Christmas Santa Hat Logo -->
      <div class="logo-xmas-wrap">
        <img class="logo-xmas-img" alt="SUPPLY Xmas" src="data:image/png;base64,
'@

$htmlAfter = @'
">
      </div>
      <div class="brand-titles">
        <div class="brand-title">SUPPLY <span>CHECKER</span></div>
        <div class="pill-xmas"><span class="snow-icon">❄</span> <span>v1.0.0</span></div>
      </div>
    </div>

    <div class="head-center">
      <span>★ KERNEL DRIVER <span class="star">PRE-FLIGHT</span> SUITE ★</span>
    </div>

    <div class="head-right">
      <button class="ctrl-btn" id="btn-min" title="Minimieren">&#8211;</button>
      <button class="ctrl-btn close" id="btn-close" title="Schließen">&#10005;</button>
    </div>
  </header>

  <!-- Content Grid -->
  <div class="content-grid">
    <!-- LEFT COLUMN: SYSTEM & SPECS -->
    <div class="col-left">
      <!-- Windows & System Info Box -->
      <div class="box">
        <div class="box-title">
          <span>SYSTEM &amp; OS</span>
          <span style="color:var(--green-hi);" id="tag-sys-ok">VERIFIED</span>
        </div>
        <div class="tele-list">
          <div class="tele-row">
            <span class="tele-k">Edition</span>
            <span class="tele-v" id="txt-os-name">Windows 11 Pro</span>
          </div>
          <div class="tele-row">
            <span class="tele-k">Version</span>
            <span class="tele-v mono pink" id="txt-os-ver">24H2</span>
          </div>
          <div class="tele-row">
            <span class="tele-k">Build</span>
            <span class="tele-v mono" id="txt-os-build">26100.2033</span>
          </div>
          <div class="tele-row">
            <span class="tele-k">Resolution</span>
            <span class="tele-v mono green" id="txt-res">1920x1080</span>
          </div>
          <div class="tele-row">
            <span class="tele-k">System Uptime</span>
            <span class="tele-v mono" id="txt-uptime">--</span>
          </div>
        </div>
      </div>

      <!-- Hardware Specs Box -->
      <div class="hw-box">
        <div class="box-title xmas">
          <span>HARDWARE SPECS</span>
          <span style="color:var(--muted); font-size:9.5px;">LIVE</span>
        </div>
        <div class="hw-item">
          <span class="hw-label">Processor</span>
          <span class="hw-val" id="txt-cpu">Detecting CPU...</span>
        </div>
        <div class="hw-item">
          <span class="hw-label">Memory (RAM)</span>
          <span class="hw-val mono" id="txt-ram">-- / -- GB</span>
        </div>
        <div class="hw-item">
          <span class="hw-label">Graphics Card</span>
          <span class="hw-val" id="txt-gpu">Detecting GPU...</span>
        </div>
      </div>

      <!-- Driver Live Status Box -->
      <div class="driver-card">
        <div class="drv-info">
          <div class="drv-name">Kernel Driver (SharedMem)</div>
          <div class="drv-sub" id="txt-drv-desc">NaCoreFilter Shared Memory</div>
        </div>
        <div class="drv-pill inactive" id="pill-driver">NOT RUNNING</div>
      </div>
    </div>

    <!-- RIGHT COLUMN: DETAILED CHECKS -->
    <div class="col-right">
      <!-- Category 1: Windows Defender & Security -->
      <div class="cat-sec">
        <div class="cat-head">
          <span>WINDOWS DEFENDER &amp; SECURITY</span>
          <span class="cat-badge" id="badge-cat1">0/10 OK</span>
        </div>
        <div class="check-table">
          <!-- Dedicated dControl Row with Action Buttons -->
          <div class="check-row dcontrol-row" id="row-dcontrol">
            <div style="display:flex; flex-direction:column; gap:2px;">
              <span class="c-name" style="color:#ffffff; font-weight:700;">Windows Defender (dControl)</span>
              <span style="font-size:10.5px; color:var(--muted);">Automatisches Ausschalten &amp; Einschalten</span>
            </div>
            <div class="c-right" style="gap:6px;">
              <button class="btn-dc off" id="btn-dc-off" type="button" title="Antivirus über dControl ausschalten">🛑 Antivirus AUS</button>
              <button class="btn-dc on" id="btn-dc-on" type="button" title="Antivirus über dControl einschalten">🛡️ Antivirus AN</button>
            </div>
          </div>

          <div class="check-row" id="row-hvci">
            <span class="c-name">Memory Integrity (HVCI)</span>
            <div class="c-right"><span class="c-badge ok" id="b-hvci">OK</span></div>
          </div>
          <div class="check-row" id="row-blocklist">
            <span class="c-name">Vulnerable Driver Blocklist</span>
            <div class="c-right"><span class="c-badge ok" id="b-blocklist">OK</span></div>
          </div>
          <div class="check-row" id="row-vbs">
            <span class="c-name">Virtualization-Based Security (VBS)</span>
            <div class="c-right"><span class="c-badge ok" id="b-vbs">OK</span></div>
          </div>
          <div class="check-row" id="row-hypervisor">
            <span class="c-name">Windows Hypervisor (bcdedit)</span>
            <div class="c-right"><span class="c-badge ok" id="b-hypervisor">OK</span></div>
          </div>
          <div class="check-row" id="row-shadowstacks">
            <span class="c-name">Kernel Shadow Stacks</span>
            <div class="c-right"><span class="c-badge ok" id="b-shadowstacks">OK</span></div>
          </div>
          <div class="check-row" id="row-lsa">
            <span class="c-name">LSA Protection (RunAsPPL)</span>
            <div class="c-right"><span class="c-badge ok" id="b-lsa">OK</span></div>
          </div>
          <div class="check-row" id="row-systemguard">
            <span class="c-name">System Guard Secure Launch</span>
            <div class="c-right"><span class="c-badge ok" id="b-systemguard">OK</span></div>
          </div>
          <div class="check-row" id="row-faststartup">
            <span class="c-name">Windows Fast Startup (Hiberboot)</span>
            <div class="c-right"><span class="c-badge ok" id="b-faststartup">OK</span></div>
          </div>
          <div class="check-row" id="row-defender">
            <span class="c-name">Tool Folder Defender Exclusion</span>
            <div class="c-right"><span class="c-badge ok" id="b-defender">OK</span></div>
          </div>
          <div class="check-row" id="row-secureboot">
            <span class="c-name">UEFI Secure Boot</span>
            <div class="c-right"><span class="c-badge ok" id="b-secureboot">OK</span></div>
          </div>
        </div>
      </div>

      <!-- Category 2: Anti-Cheats (Drivers) -->
      <div class="cat-sec">
        <div class="cat-head purple">
          <span>ANTICHEATS (drivers)</span>
          <span class="cat-badge" id="badge-cat2">OK</span>
        </div>
        <div class="check-table">
          <div class="check-row" id="row-vgk">
            <span class="c-name">Vanguard AntiCheat (vgk.sys)</span>
            <div class="c-right"><span class="c-badge ok" id="b-vgk">OK</span></div>
          </div>
          <div class="check-row" id="row-faceit">
            <span class="c-name">FACEIT AntiCheat (faceit.sys)</span>
            <div class="c-right"><span class="c-badge ok" id="b-faceit">OK</span></div>
          </div>
        </div>
      </div>

      <!-- Category 3: AC Services (processes) -->
      <div class="cat-sec">
        <div class="cat-head">
          <span>AC SERVICES (processes)</span>
          <span class="cat-badge" id="badge-cat3">OK</span>
        </div>
        <div class="check-table">
          <div class="check-row" id="row-vgc">
            <span class="c-name">Riot Vanguard Service (vgc)</span>
            <div class="c-right"><span class="c-badge ok" id="b-vgc">OK</span></div>
          </div>
        </div>
      </div>
    </div>
  </div>

  <!-- Bottom Action Bar -->
  <div class="bottom-bar">
    <!-- Log Drawer (Collapsible) -->
    <div class="log-drawer hidden" id="log-drawer">
      <div class="log-entry"><span class="l-time">[--:--:--]</span><span class="l-tag">[INFO]</span><span>SUPPLY Checker initialisiert...</span></div>
    </div>

    <button class="btn-update" id="btn-update" type="button">
      <span id="txt-update">UPDATE &amp; FIX ALL</span>
    </button>

    <div class="sub-actions">
      <div style="display:flex; gap:6px;">
        <button class="btn-sub dc-off" id="btn-bottom-dc-off" type="button">🛑 Antivirus AUS (dControl)</button>
        <button class="btn-sub dc-on" id="btn-bottom-dc-on" type="button">🛡️ Antivirus AN</button>
        <button class="btn-sub" id="btn-recheck" type="button">🔄 Re-Check</button>
        <button class="btn-sub" id="btn-test-drv" type="button">⚡ Test Driver</button>
        <button class="btn-sub reboot" id="btn-reboot" type="button">🔁 Reboot PC</button>
      </div>
      <div>
        <button class="btn-sub" id="btn-toggle-log" type="button">📟 Log Console</button>
      </div>
    </div>
  </div>
</div>

<script>
(function() {
  const isWebView2 = !!(window.chrome && window.chrome.webview);

  function sendCmd(cmd, data) {
    if (isWebView2) {
      window.chrome.webview.postMessage(cmd + (data !== undefined ? (':' + data) : ''));
    } else {
      console.log('UI Command:', cmd, data);
    }
  }

  // Window drag
  const head = document.getElementById('head');
  let dragging = false, startX = 0, startY = 0;
  head.addEventListener('pointerdown', (e) => {
    if (e.target.closest('button')) return;
    dragging = true;
    startX = e.screenX;
    startY = e.screenY;
    head.classList.add('dragging');
    head.setPointerCapture(e.pointerId);
  });
  head.addEventListener('pointermove', (e) => {
    if (!dragging) return;
    const dx = e.screenX - startX;
    const dy = e.screenY - startY;
    sendCmd('drag', `${startX},${startY},${dx},${dy}`);
  });
  function stopDrag() {
    if (dragging) {
      dragging = false;
      head.classList.remove('dragging');
      sendCmd('dragend');
    }
  }
  head.addEventListener('pointerup', stopDrag);
  head.addEventListener('pointercancel', stopDrag);

  // Window buttons
  document.getElementById('btn-min').addEventListener('click', () => sendCmd('min'));
  document.getElementById('btn-close').addEventListener('click', () => sendCmd('close'));

  // Action buttons
  const btnUpdate = document.getElementById('btn-update');
  const btnRecheck = document.getElementById('btn-recheck');
  const btnTestDrv = document.getElementById('btn-test-drv');
  const btnReboot = document.getElementById('btn-reboot');
  const btnToggleLog = document.getElementById('btn-toggle-log');
  const logDrawer = document.getElementById('log-drawer');

  // dControl buttons
  function triggerDcOff() {
    addLog('INFO', 'Deaktiviere Windows Defender & starte dControl...');
    sendCmd('dcontrol_off');
  }
  function triggerDcOn() {
    addLog('INFO', 'Aktiviere Windows Defender & starte dControl...');
    sendCmd('dcontrol_on');
  }

  document.getElementById('btn-dc-off').addEventListener('click', triggerDcOff);
  document.getElementById('btn-bottom-dc-off').addEventListener('click', triggerDcOff);
  document.getElementById('btn-dc-on').addEventListener('click', triggerDcOn);
  document.getElementById('btn-bottom-dc-on').addEventListener('click', triggerDcOn);

  btnUpdate.addEventListener('click', () => {
    btnUpdate.disabled = true;
    btnUpdate.querySelector('#txt-update').textContent = 'APPLYING FIXES... PLEASE WAIT';
    addLog('INFO', 'Führe 1-Klick Komplett-Optimierung aus...');
    sendCmd('fix_all');
  });

  btnRecheck.addEventListener('click', () => {
    addLog('INFO', 'Prüfe Systemstatus erneut...');
    sendCmd('check_all');
  });

  btnTestDrv.addEventListener('click', () => {
    addLog('INFO', 'Starte Kernel Driver Mapping Test mit kd2.exe...');
    sendCmd('test_driver');
  });

  btnReboot.addEventListener('click', () => {
    if (confirm('Möchtest du den Computer jetzt neu starten, um alle Kernel-Änderungen anzuwenden?')) {
      addLog('WARN', 'Neustart-Befehl gesendet...');
      sendCmd('reboot');
    }
  });

  btnToggleLog.addEventListener('click', () => {
    logDrawer.classList.toggle('hidden');
  });

  // Falling Christmas Snow effect
  const canvas = document.getElementById('snow-canvas');
  const ctx = canvas.getContext('2d');
  let flakes = [];

  function resizeCanvas() {
    canvas.width = window.innerWidth;
    canvas.height = window.innerHeight;
  }
  window.addEventListener('resize', resizeCanvas);
  resizeCanvas();

  for (let i = 0; i < 60; i++) {
    flakes.push({
      x: Math.random() * window.innerWidth,
      y: Math.random() * window.innerHeight,
      r: Math.random() * 2.2 + 0.6,
      d: Math.random() * 60,
      vy: Math.random() * 0.7 + 0.3,
      vx: (Math.random() - 0.5) * 0.4,
      o: Math.random() * 0.6 + 0.2
    });
  }

  function drawSnow() {
    ctx.clearRect(0, 0, canvas.width, canvas.height);
    for (let i = 0; i < flakes.length; i++) {
      let f = flakes[i];
      ctx.beginPath();
      ctx.fillStyle = `rgba(230, 235, 255, ${f.o})`;
      ctx.arc(f.x, f.y, f.r, 0, Math.PI * 2);
      ctx.fill();

      f.y += f.vy;
      f.x += Math.sin(f.d) * 0.35 + f.vx;
      f.d += 0.015;

      if (f.y > canvas.height) {
        f.y = -5;
        f.x = Math.random() * canvas.width;
      }
      if (f.x > canvas.width) f.x = 0;
      else if (f.x < 0) f.x = canvas.width;
    }
    requestAnimationFrame(drawSnow);
  }
  drawSnow();

  function addLog(tag, msg) {
    const entry = document.createElement('div');
    entry.className = 'log-entry';
    const d = new Date();
    const time = [d.getHours(), d.getMinutes(), d.getSeconds()]
      .map(n => String(n).padStart(2, '0')).join(':');
    
    let tagClass = 'l-tag';
    if (tag === 'OK' || tag === 'SUCCESS') tagClass += ' ok';
    else if (tag === 'ERR' || tag === 'ERROR') tagClass += ' err';
    else if (tag === 'WARN') tagClass += ' warn';

    entry.innerHTML = `<span class="l-time">[${time}]</span><span class="${tagClass}">[${tag}]</span><span>${escapeHtml(msg)}</span>`;
    logDrawer.appendChild(entry);
    logDrawer.scrollTop = logDrawer.scrollHeight;
  }

  function escapeHtml(s) {
    return String(s).replace(/[&<>"']/g, m => ({
      '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;'
    })[m]);
  }

  function setBadge(id, isOk, okText = 'OK', badText = 'BLOCKED', isWarn = false) {
    const el = document.getElementById(id);
    if (!el) return;
    if (isOk) {
      el.className = 'c-badge ok';
      el.textContent = okText;
    } else if (isWarn) {
      el.className = 'c-badge warn';
      el.textContent = badText;
    } else {
      el.className = 'c-badge bad';
      el.textContent = badText;
    }
  }

  function updateUi(state) {
    btnUpdate.disabled = false;

    if (state.telemetry) {
      const t = state.telemetry;
      if (t.os_name) document.getElementById('txt-os-name').textContent = t.os_name;
      if (t.os_version) document.getElementById('txt-os-ver').textContent = t.os_version;
      if (t.os_build) document.getElementById('txt-os-build').textContent = t.os_build;
      if (t.res) document.getElementById('txt-res').textContent = t.res;
      if (t.uptime) document.getElementById('txt-uptime').textContent = t.uptime;
      if (t.cpu) document.getElementById('txt-cpu').textContent = t.cpu;
      if (t.ram) document.getElementById('txt-ram').textContent = t.ram;
      if (t.gpu) document.getElementById('txt-gpu').textContent = t.gpu;
    }

    const pillDrv = document.getElementById('pill-driver');
    const txtDrvDesc = document.getElementById('txt-drv-desc');
    if (state.driver_loaded) {
      pillDrv.className = 'drv-pill active';
      pillDrv.textContent = 'ACTIVE';
      txtDrvDesc.textContent = 'Kernel Driver gemappt & einsatzbereit';
    } else {
      pillDrv.className = 'drv-pill inactive';
      pillDrv.textContent = 'NOT RUNNING';
      txtDrvDesc.textContent = 'NaCoreFilter nicht verbunden';
    }

    const items = state.items || [];
    let cat1Ok = 0, cat1Total = 0;
    let cat2Ok = true, cat3Ok = true;

    items.forEach(it => {
      if (it.id === 'hvci') { setBadge('b-hvci', it.is_good); cat1Total++; if (it.is_good) cat1Ok++; }
      else if (it.id === 'blocklist') { setBadge('b-blocklist', it.is_good); cat1Total++; if (it.is_good) cat1Ok++; }
      else if (it.id === 'vbs') { setBadge('b-vbs', it.is_good); cat1Total++; if (it.is_good) cat1Ok++; }
      else if (it.id === 'hypervisor') { setBadge('b-hypervisor', it.is_good, 'OK', 'BLOCKED'); cat1Total++; if (it.is_good) cat1Ok++; }
      else if (it.id === 'shadowstacks') { setBadge('b-shadowstacks', it.is_good); cat1Total++; if (it.is_good) cat1Ok++; }
      else if (it.id === 'lsa') { setBadge('b-lsa', it.is_good); cat1Total++; if (it.is_good) cat1Ok++; }
      else if (it.id === 'systemguard') { setBadge('b-systemguard', it.is_good); cat1Total++; if (it.is_good) cat1Ok++; }
      else if (it.id === 'faststartup') { setBadge('b-faststartup', it.is_good, 'OK', 'WARN', true); cat1Total++; if (it.is_good) cat1Ok++; }
      else if (it.id === 'defender') { setBadge('b-defender', it.is_good, 'OK', 'MISSING'); cat1Total++; if (it.is_good) cat1Ok++; }
      else if (it.id === 'secureboot') { setBadge('b-secureboot', it.is_good, 'OK', 'ACTIVE', it.is_warn); cat1Total++; if (it.is_good) cat1Ok++; }
      else if (it.id === 'vgk') { setBadge('b-vgk', it.is_good, 'OK', 'RUNNING'); if (!it.is_good) cat2Ok = false; }
      else if (it.id === 'faceit_drv') { setBadge('b-faceit', it.is_good, 'OK', 'RUNNING'); if (!it.is_good) cat2Ok = false; }
      else if (it.id === 'vgc') { setBadge('b-vgc', it.is_good, 'OK', 'RUNNING'); if (!it.is_good) cat3Ok = false; }
    });

    document.getElementById('badge-cat1').textContent = `${cat1Ok}/${cat1Total} OK`;
    document.getElementById('badge-cat2').textContent = cat2Ok ? 'OK' : 'BLOCKED';
    document.getElementById('badge-cat2').style.color = cat2Ok ? 'var(--green-hi)' : 'var(--pink-hi)';
    document.getElementById('badge-cat3').textContent = cat3Ok ? 'OK' : 'BLOCKED';
    document.getElementById('badge-cat3').style.color = cat3Ok ? 'var(--green-hi)' : 'var(--pink-hi)';

    if (state.overall_ok) {
      btnUpdate.className = 'btn-update all-ok';
      btnUpdate.querySelector('#txt-update').textContent = '✓ SYSTEM 100% READY (DRIVER OPTIMAL)';
    } else {
      btnUpdate.className = 'btn-update';
      btnUpdate.querySelector('#txt-update').textContent = 'UPDATE & FIX ALL';
    }

    if (state.needs_reboot) {
      addLog('WARN', 'Ein PC-Neustart ist erforderlich, um alle Kernel-Änderungen anzuwenden!');
    }
  }

  if (isWebView2) {
    window.chrome.webview.addEventListener('message', (ev) => {
      const data = ev.data;
      if (!data) return;
      
      const c = data.indexOf(':');
      if (c === -1) return;
      const cmd = data.slice(0, c);
      const body = data.slice(c + 1);

      if (cmd === 'state') {
        try {
          const state = JSON.parse(body);
          updateUi(state);
        } catch(e) {
          console.error('State parse error:', e);
        }
      } else if (cmd === 'log') {
        try {
          const l = JSON.parse(body);
          addLog(l.tag || 'INFO', l.msg || '');
        } catch(e) {
          addLog('INFO', body);
        }
      }
    });

    sendCmd('hello');
  }
})();
</script>
</body>
</html>
'@

$fullHtml = $htmlBefore + $b64 + $htmlAfter
[System.IO.File]::WriteAllText("C:\Users\TaySt\Downloads\RRTool\RRTool_Public\2_src_port\checker.html", $fullHtml)
Write-Host "checker.html updated with dControl buttons! Total length: $($fullHtml.Length)"
