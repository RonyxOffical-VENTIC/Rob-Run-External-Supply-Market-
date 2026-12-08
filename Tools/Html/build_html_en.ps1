$b64 = [System.IO.File]::ReadAllText("C:\Users\TaySt\Downloads\RRTool\RRTool_Public\2_src_port\logo_b64.txt")

$htmlBefore = @'
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<title>SUPPLY Checker</title>
<style>
:root {
  color-scheme: dark;
  --bg-main:    #09090c;
  --bg-panel:   #0d0d12;
  --card:       #121219;
  --card-head:  #151520;
  --line:       #191924;
  --line-light: #232332;
  --text:       #eef0f8;
  --muted:      #767688;
  --faint:      #474758;
  
  --pink:       #f06c9b;
  --pink-hi:    #ff7ea8;
  --pink-lo:    rgba(240, 108, 155, 0.12);
  --pink-glow:  rgba(240, 108, 155, 0.35);
  
  --purple:     #a855f7;
  --purple-hi:  #c084fc;
  --purple-lo:  rgba(168, 85, 247, 0.14);
  
  --green:      #22c55e;
  --green-hi:   #4ade80;
  --green-lo:   rgba(34, 197, 94, 0.14);
  
  --red:        #f43f5e;
  --red-hi:     #fb7185;
  --red-lo:     rgba(244, 63, 94, 0.14);
  
  --amber:      #f59e0b;
}

* { box-sizing: border-box; margin: 0; padding: 0; }
html, body { height: 100%; width: 100%; overflow: hidden; }
body {
  background: var(--bg-main);
  color: var(--text);
  font: 12px/1.35 -apple-system, BlinkMacSystemFont, 'Segoe UI', 'Inter', system-ui, sans-serif;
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
  border: 1px solid #20202e;
  border-radius: 8px;
  overflow: hidden;
  box-shadow: 0 24px 80px rgba(0, 0, 0, 0.95);
}

/* Snowflake Canvas */
#snow-canvas {
  position: absolute;
  inset: 0;
  pointer-events: none;
  z-index: 1;
}

/* Header */
header {
  position: relative;
  z-index: 10;
  display: flex;
  align-items: center;
  justify-content: space-between;
  height: 50px;
  padding: 0 16px;
  background: linear-gradient(180deg, #111118 0%, #0c0c11 100%);
  border-bottom: 1px solid var(--line);
  cursor: grab;
}
header.dragging { cursor: grabbing; }

.head-brand {
  display: flex;
  align-items: center;
  gap: 11px;
}
.logo-wrap {
  width: 34px;
  height: 34px;
  display: flex;
  align-items: center;
  justify-content: center;
  filter: drop-shadow(0 0 8px rgba(168, 85, 247, 0.6));
}
.logo-img {
  width: 100%;
  height: 100%;
  object-fit: contain;
}

.brand-info {
  display: flex;
  align-items: center;
  gap: 8px;
}
.brand-name {
  font-size: 14px;
  font-weight: 800;
  letter-spacing: 0.08em;
  color: #ffffff;
  text-transform: uppercase;
}
.brand-name span {
  background: linear-gradient(135deg, var(--pink-hi) 0%, var(--purple-hi) 100%);
  -webkit-background-clip: text;
  -webkit-text-fill-color: transparent;
}
.pill-ver {
  display: inline-flex;
  align-items: center;
  gap: 4px;
  padding: 2px 7px;
  border-radius: 4px;
  background: #171722;
  border: 1px solid rgba(240, 108, 155, 0.25);
  color: var(--pink-hi);
  font-size: 10px;
  font-weight: 700;
  font-family: ui-monospace, 'Consolas', monospace;
}

.head-center {
  position: absolute;
  left: 50%;
  transform: translateX(-50%);
  display: flex;
  align-items: center;
  gap: 6px;
  font-size: 11.5px;
  font-weight: 600;
  color: var(--muted);
  letter-spacing: 0.08em;
  text-transform: uppercase;
  pointer-events: none;
}
.head-center b {
  color: var(--pink);
  font-weight: 700;
}

.head-controls {
  display: flex;
  align-items: center;
  gap: 4px;
  z-index: 10;
}
.ctrl-btn {
  width: 28px;
  height: 28px;
  border: 0;
  border-radius: 5px;
  background: transparent;
  color: #727284;
  font-size: 13px;
  cursor: pointer;
  display: grid;
  place-items: center;
  transition: all 0.14s;
}
.ctrl-btn:hover {
  color: #fff;
  background: #1a1a26;
}
.ctrl-btn.close:hover {
  background: #e11d48;
  color: #fff;
}

/* Two-column Layout */
.content-grid {
  position: relative;
  z-index: 5;
  flex: 1;
  display: grid;
  grid-template-columns: 330px 1fr;
  gap: 12px;
  padding: 10px 14px 8px;
  overflow: hidden;
  min-height: 0;
}

/* Left Column */
.col-left {
  display: flex;
  flex-direction: column;
  gap: 8px;
  overflow-y: auto;
  min-height: 0;
}
.col-left::-webkit-scrollbar,
.col-right::-webkit-scrollbar {
  width: 4px;
}
.col-left::-webkit-scrollbar-track,
.col-right::-webkit-scrollbar-track {
  background: transparent;
}
.col-left::-webkit-scrollbar-thumb,
.col-right::-webkit-scrollbar-thumb {
  background: #2a2a3c;
  border-radius: 3px;
}
.col-left::-webkit-scrollbar-thumb:hover,
.col-right::-webkit-scrollbar-thumb:hover {
  background: var(--pink);
}

/* Right Column */
.col-right {
  display: flex;
  flex-direction: column;
  gap: 8px;
  overflow-y: auto;
  padding-right: 3px;
  min-height: 0;
}

/* Cards & Panels */
.panel {
  background: var(--bg-panel);
  border: 1px solid var(--line);
  border-radius: 6px;
  padding: 8px 12px;
  display: flex;
  flex-direction: column;
  gap: 6px;
  position: relative;
  overflow: hidden;
  flex-shrink: 0;
}
  gap: 7px;
  position: relative;
  overflow: hidden;
}
.panel::before {
  content: '';
  position: absolute;
  top: 0; left: 0; right: 0; height: 1px;
  background: linear-gradient(90deg, transparent, rgba(240, 108, 155, 0.35), transparent);
}

.panel-title {
  font-size: 10px;
  font-weight: 700;
  letter-spacing: 0.08em;
  text-transform: uppercase;
  color: var(--pink-hi);
  display: flex;
  align-items: center;
  justify-content: space-between;
}
.panel-title.purple { color: var(--purple-hi); }

/* Key-Value Lists */
.kv-list {
  display: flex;
  flex-direction: column;
  gap: 5px;
}
.kv-row {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 8px;
  font-size: 11.5px;
}
.kv-k {
  color: var(--muted);
  font-weight: 500;
}
.kv-v {
  color: #f1f2fa;
  font-weight: 600;
  text-align: right;
  overflow: hidden;
  text-overflow: ellipsis;
  white-space: nowrap;
}
.kv-v.mono {
  font-family: ui-monospace, 'Consolas', monospace;
  font-size: 11px;
}
.kv-v.pink { color: var(--pink-hi); }
.kv-v.green { color: var(--green-hi); }

/* Hardware Spec Box */
.hw-box {
  background: linear-gradient(180deg, #12121a 0%, #0c0c11 100%);
  border: 1px solid var(--line-light);
  border-radius: 6px;
  padding: 8px 12px;
  display: flex;
  flex-direction: column;
  gap: 5px;
  flex-shrink: 0;
}
.hw-entry {
  display: flex;
  flex-direction: column;
  gap: 1px;
}
.hw-k {
  font-size: 9.5px;
  font-weight: 700;
  color: #636375;
  text-transform: uppercase;
  letter-spacing: 0.06em;
}
.hw-v {
  font-size: 11.5px;
  font-weight: 600;
  color: #ffffff;
  overflow: hidden;
  text-overflow: ellipsis;
  white-space: nowrap;
}
.hw-v.mono {
  font-family: ui-monospace, 'Consolas', monospace;
}

/* Driver Transport Card */
.driver-card {
  border-radius: 6px;
  border: 1px solid var(--line);
  background: #111118;
  padding: 7px 12px;
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 10px;
  flex-shrink: 0;
}
.drv-text {
  display: flex;
  flex-direction: column;
  gap: 1px;
}
.drv-title {
  font-size: 11.5px;
  font-weight: 700;
  color: #ffffff;
}
.drv-sub {
  font-size: 10px;
  color: var(--muted);
}
.drv-badge {
  padding: 3px 9px;
  border-radius: 4px;
  font-size: 10.5px;
  font-weight: 700;
  letter-spacing: 0.05em;
  text-transform: uppercase;
  white-space: nowrap;
}
.drv-badge.active {
  background: var(--green-lo);
  color: var(--green-hi);
  border: 1px solid rgba(34, 197, 94, 0.4);
  box-shadow: 0 0 10px rgba(34, 197, 94, 0.25);
}
.drv-badge.inactive {
  background: rgba(240, 108, 155, 0.12);
  color: var(--pink-hi);
  border: 1px solid rgba(240, 108, 155, 0.3);
}

/* Defender Control Card on Left */
.dc-card {
  border-radius: 6px;
  border: 1px solid rgba(168, 85, 247, 0.25);
  background: linear-gradient(180deg, #12101a 0%, #0d0c13 100%);
  padding: 7px 12px;
  display: flex;
  flex-direction: column;
  gap: 6px;
  flex-shrink: 0;
}
.dc-head {
  display: flex;
  align-items: center;
  justify-content: space-between;
}
.dc-title {
  font-size: 10.5px;
  font-weight: 700;
  letter-spacing: 0.06em;
  text-transform: uppercase;
  color: var(--purple-hi);
}
.dc-status {
  font-size: 10px;
  font-weight: 700;
  color: var(--muted);
}
.dc-actions {
  display: grid;
  grid-template-columns: 1fr 1fr;
  gap: 6px;
}
.btn-dc-action {
  height: 26px;
  border-radius: 4px;
  font-size: 10.5px;
  font-weight: 700;
  letter-spacing: 0.04em;
  cursor: pointer;
  display: inline-flex;
  align-items: center;
  justify-content: center;
  gap: 5px;
  transition: all 0.14s ease;
}
.btn-dc-action.off {
  background: rgba(244, 63, 94, 0.14);
  border: 1px solid rgba(244, 63, 94, 0.4);
  color: #ff758f;
}
.btn-dc-action.off:hover {
  background: #f43f5e;
  color: #fff;
  box-shadow: 0 0 12px rgba(244, 63, 94, 0.5);
}
.btn-dc-action.on {
  background: rgba(34, 197, 94, 0.14);
  border: 1px solid rgba(34, 197, 94, 0.4);
  color: #4ade80;
}
.btn-dc-action.on:hover {
  background: #22c55e;
  color: #0b0b0e;
  box-shadow: 0 0 12px rgba(34, 197, 94, 0.5);
}

/* Right Section Categories */
.sec-group {
  background: var(--bg-panel);
  border: 1px solid var(--line);
  border-radius: 6px;
  overflow: hidden;
  flex-shrink: 0;
}
.sec-head {
  padding: 6px 12px;
  background: var(--card-head);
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
.sec-head.purple { color: var(--purple-hi); }
.sec-count {
  font-size: 10px;
  font-weight: 600;
  color: var(--muted);
}

.table-body {
  display: flex;
  flex-direction: column;
}
.check-item {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 12px;
  padding: 4.5px 12px;
  border-top: 1px solid rgba(255, 255, 255, 0.025);
  font-size: 11.5px;
}
.check-item:first-child { border-top: 0; }
.check-item:hover { background: rgba(255, 255, 255, 0.015); }

.item-label {
  color: #dedee8;
  font-weight: 500;
}
.item-badge {
  font-size: 10px;
  font-weight: 700;
  letter-spacing: 0.05em;
  padding: 2px 7px;
  border-radius: 3px;
  white-space: nowrap;
}
.item-badge.ok {
  color: var(--green-hi);
  background: var(--green-lo);
  border: 1px solid rgba(34, 197, 94, 0.28);
}
.item-badge.bad {
  color: var(--pink-hi);
  background: var(--pink-lo);
  border: 1px solid rgba(240, 108, 155, 0.4);
  animation: pulse-badge 1.5s infinite ease-in-out;
}
.item-badge.warn {
  color: var(--amber);
  background: rgba(245, 158, 11, 0.15);
  border: 1px solid rgba(245, 158, 11, 0.3);
}

@keyframes pulse-badge {
  0%, 100% { box-shadow: 0 0 0 0 rgba(240, 108, 155, 0.3); }
  50% { box-shadow: 0 0 10px 1px rgba(240, 108, 155, 0.6); }
}

/* Bottom Bar */
.bottom-bar {
  position: relative;
  z-index: 10;
  padding: 8px 14px 11px;
  background: linear-gradient(180deg, #0e0e14 0%, #09090d 100%);
  border-top: 1px solid var(--line);
  display: flex;
  flex-direction: column;
  gap: 7px;
}

/* Master Action Button */
.btn-master {
  width: 100%;
  height: 40px;
  display: flex;
  align-items: center;
  justify-content: center;
  gap: 9px;
  border-radius: 6px;
  background: linear-gradient(135deg, rgba(240, 108, 155, 0.24) 0%, rgba(168, 85, 247, 0.18) 100%);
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
.btn-master:hover:not(:disabled) {
  background: linear-gradient(135deg, #f06c9b 0%, #a855f7 100%);
  box-shadow: 0 0 28px rgba(240, 108, 155, 0.55);
  transform: translateY(-1px);
}
.btn-master.ready {
  background: linear-gradient(135deg, rgba(34, 197, 94, 0.2) 0%, rgba(22, 163, 74, 0.15) 100%);
  border-color: var(--green);
  box-shadow: 0 0 16px rgba(34, 197, 94, 0.25);
}
.btn-master.ready:hover:not(:disabled) {
  background: linear-gradient(135deg, #22c55e 0%, #16a34a 100%);
  box-shadow: 0 0 28px rgba(34, 197, 94, 0.55);
}
.btn-master:disabled {
  opacity: 0.55;
  cursor: wait;
}

.sub-bar {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 6px;
}
.btn-sub {
  height: 27px;
  padding: 0 10px;
  border-radius: 4px;
  border: 1px solid #232332;
  background: #13131c;
  color: #c4c4d4;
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
  background: #181824;
}
.btn-sub.reboot {
  border-color: rgba(245, 158, 11, 0.35);
  color: #fbbf24;
}
.btn-sub.reboot:hover {
  background: rgba(245, 158, 11, 0.15);
  border-color: var(--amber);
}

/* Monospace Log Drawer */
.log-drawer {
  background: #07070a;
  border: 1px solid var(--line-light);
  border-radius: 5px;
  padding: 6px 10px;
  max-height: 75px;
  overflow-y: auto;
  font: 11px/1.4 ui-monospace, 'Consolas', monospace;
  color: #88889a;
  display: flex;
  flex-direction: column;
  gap: 2px;
}
.log-drawer.hidden { display: none; }
.log-drawer::-webkit-scrollbar { width: 3px; }
.log-drawer::-webkit-scrollbar-thumb { background: #20202c; }

.log-row { display: flex; gap: 6px; }
.l-time { color: #464658; }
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
    <div class="head-brand">
      <div class="logo-wrap">
        <img class="logo-img" alt="SUPPLY Logo" src="data:image/png;base64,
'@

$htmlAfter = @'
">
      </div>
      <div class="brand-info">
        <div class="brand-name">SUPPLY <span>CHECKER</span></div>
        <div class="pill-ver"><span>❄ v1.0.0</span></div>
      </div>
    </div>

    <div class="head-center">
      <span>KERNEL DRIVER <b>PRE-FLIGHT</b> SUITE</span>
    </div>

    <div class="head-controls">
      <button class="ctrl-btn" id="btn-min" title="Minimize">&#8211;</button>
      <button class="ctrl-btn close" id="btn-close" title="Close">&#10005;</button>
    </div>
  </header>

  <!-- Content Grid -->
  <div class="content-grid">
    <!-- LEFT COLUMN -->
    <div class="col-left">
      <!-- Platform Panel -->
      <div class="panel">
        <div class="panel-title">
          <span>PLATFORM &amp; SYSTEM</span>
          <span style="color:var(--green-hi);" id="tag-sys-ok">VERIFIED</span>
        </div>
        <div class="kv-list">
          <div class="kv-row">
            <span class="kv-k">Operating System</span>
            <span class="kv-v" id="txt-os-name">Windows 11 Pro</span>
          </div>
          <div class="kv-row">
            <span class="kv-k">Version</span>
            <span class="kv-v mono pink" id="txt-os-ver">24H2</span>
          </div>
          <div class="kv-row">
            <span class="kv-k">OS Build</span>
            <span class="kv-v mono" id="txt-os-build">26100.2033</span>
          </div>
          <div class="kv-row">
            <span class="kv-k">Resolution</span>
            <span class="kv-v mono green" id="txt-res">1920x1080</span>
          </div>
          <div class="kv-row">
            <span class="kv-k">System Uptime</span>
            <span class="kv-v mono" id="txt-uptime">--</span>
          </div>
        </div>
      </div>

      <!-- Hardware Specs Panel -->
      <div class="hw-box">
        <div class="panel-title purple">
          <span>HARDWARE SPECIFICATIONS</span>
          <span style="color:var(--muted); font-size:9.5px;">LIVE</span>
        </div>
        <div class="hw-entry">
          <span class="hw-k">Processor</span>
          <span class="hw-v" id="txt-cpu">Detecting CPU...</span>
        </div>
        <div class="hw-entry">
          <span class="hw-k">System Memory</span>
          <span class="hw-v mono" id="txt-ram">-- / -- GB</span>
        </div>
        <div class="hw-entry">
          <span class="hw-k">Graphics Processing Unit</span>
          <span class="hw-v" id="txt-gpu">Detecting GPU...</span>
        </div>
      </div>

      <!-- Kernel Transport Card -->
      <div class="driver-card">
        <div class="drv-text">
          <div class="drv-title">Kernel Driver (SharedMem)</div>
          <div class="drv-sub" id="txt-drv-desc">NaCoreFilter Shared Memory</div>
        </div>
        <div class="drv-badge inactive" id="pill-driver">INACTIVE</div>
      </div>

      <!-- Defender Control Override Card -->
      <div class="dc-card">
        <div class="dc-head">
          <span class="dc-title">DEFENDER CONTROL</span>
          <span class="dc-status" id="txt-dc-status">OVERRIDE</span>
        </div>
        <div class="dc-actions">
          <button class="btn-dc-action off" id="btn-dc-off" type="button">🛑 Disable AV</button>
          <button class="btn-dc-action on" id="btn-dc-on" type="button">🛡️ Enable AV</button>
        </div>
      </div>
    </div>

    <!-- RIGHT COLUMN -->
    <div class="col-right">
      <!-- Section 1: Windows Security & Core Isolation -->
      <div class="sec-group">
        <div class="sec-head">
          <span>WINDOWS SECURITY &amp; CORE ISOLATION</span>
          <span class="sec-count" id="badge-cat1">0/10 OK</span>
        </div>
        <div class="table-body">
          <div class="check-item" id="row-hvci">
            <span class="item-label">Memory Integrity (HVCI)</span>
            <span class="item-badge ok" id="b-hvci">DISABLED</span>
          </div>
          <div class="check-item" id="row-blocklist">
            <span class="item-label">Vulnerable Driver Blocklist</span>
            <span class="item-badge ok" id="b-blocklist">DISABLED</span>
          </div>
          <div class="check-item" id="row-vbs">
            <span class="item-label">Virtualization-Based Security (VBS)</span>
            <span class="item-badge ok" id="b-vbs">DISABLED</span>
          </div>
          <div class="check-item" id="row-hypervisor">
            <span class="item-label">Hypervisor Launch Type (bcdedit)</span>
            <span class="item-badge ok" id="b-hypervisor">OFF</span>
          </div>
          <div class="check-item" id="row-shadowstacks">
            <span class="item-label">Kernel Shadow Stacks</span>
            <span class="item-badge ok" id="b-shadowstacks">DISABLED</span>
          </div>
          <div class="check-item" id="row-lsa">
            <span class="item-label">LSA Protection (RunAsPPL)</span>
            <span class="item-badge ok" id="b-lsa">DISABLED</span>
          </div>
          <div class="check-item" id="row-systemguard">
            <span class="item-label">System Guard Secure Launch</span>
            <span class="item-badge ok" id="b-systemguard">DISABLED</span>
          </div>
          <div class="check-item" id="row-faststartup">
            <span class="item-label">Windows Fast Startup (Hiberboot)</span>
            <span class="item-badge ok" id="b-faststartup">DISABLED</span>
          </div>
          <div class="check-item" id="row-defender">
            <span class="item-label">Tool Directory Defender Exclusion</span>
            <span class="item-badge ok" id="b-defender">CONFIGURED</span>
          </div>
          <div class="check-item" id="row-secureboot">
            <span class="item-label">UEFI Secure Boot</span>
            <span class="item-badge ok" id="b-secureboot">DISABLED</span>
          </div>
        </div>
      </div>

      <!-- Section 2: Conflicting Drivers -->
      <div class="sec-group">
        <div class="sec-head purple">
          <span>CONFLICTING DRIVERS</span>
          <span class="sec-count" id="badge-cat2">OK</span>
        </div>
        <div class="table-body">
          <div class="check-item" id="row-vgk">
            <span class="item-label">Vanguard Driver (vgk.sys)</span>
            <span class="item-badge ok" id="b-vgk">STOPPED</span>
          </div>
          <div class="check-item" id="row-faceit">
            <span class="item-label">FACEIT Driver (faceit.sys)</span>
            <span class="item-badge ok" id="b-faceit">STOPPED</span>
          </div>
        </div>
      </div>

      <!-- Section 3: Background Services -->
      <div class="sec-group">
        <div class="sec-head">
          <span>BACKGROUND SERVICES</span>
          <span class="sec-count" id="badge-cat3">OK</span>
        </div>
        <div class="table-body">
          <div class="check-item" id="row-vgc">
            <span class="item-label">Riot Vanguard Service (vgc)</span>
            <span class="item-badge ok" id="b-vgc">STOPPED</span>
          </div>
        </div>
      </div>
    </div>
  </div>

  <!-- Bottom Bar -->
  <div class="bottom-bar">
    <div class="log-drawer hidden" id="log-drawer">
      <div class="log-row"><span class="l-time">[--:--:--]</span><span class="l-tag">[SYSTEM]</span><span>SUPPLY Checker initialized and ready.</span></div>
    </div>

    <button class="btn-master" id="btn-master" type="button">
      <span id="txt-master">FIX ALL CONFIGURATIONS</span>
    </button>

    <div class="sub-bar">
      <div style="display:flex; gap:6px;">
        <button class="btn-sub" id="btn-recheck" type="button">🔄 Re-Check</button>
        <button class="btn-sub" id="btn-test-drv" type="button">⚡ Test Driver</button>
        <button class="btn-sub reboot" id="btn-reboot" type="button">🔁 Reboot PC</button>
      </div>
      <div>
        <button class="btn-sub" id="btn-toggle-log" type="button">📟 Console Log</button>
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

  // Window controls
  document.getElementById('btn-min').addEventListener('click', () => sendCmd('min'));
  document.getElementById('btn-close').addEventListener('click', () => sendCmd('close'));

  // Action Buttons
  const btnMaster = document.getElementById('btn-master');
  const btnRecheck = document.getElementById('btn-recheck');
  const btnTestDrv = document.getElementById('btn-test-drv');
  const btnReboot = document.getElementById('btn-reboot');
  const btnToggleLog = document.getElementById('btn-toggle-log');
  const logDrawer = document.getElementById('log-drawer');

  // Defender Control actions
  const btnDcOff = document.getElementById('btn-dc-off');
  const btnDcOn = document.getElementById('btn-dc-on');
  const txtDcStatus = document.getElementById('txt-dc-status');

  btnDcOff.addEventListener('click', () => {
    btnDcOff.disabled = true;
    btnDcOn.disabled = true;
    btnDcOff.textContent = '⏳ Disabling...';
    txtDcStatus.textContent = 'DISABLING...';
    txtDcStatus.style.color = 'var(--amber)';
    addLog('INFO', '[dControl] Disabling Windows Defender Realtime Protection (Silent)...');
    sendCmd('dcontrol_off');
  });
  btnDcOn.addEventListener('click', () => {
    btnDcOff.disabled = true;
    btnDcOn.disabled = true;
    btnDcOn.textContent = '⏳ Enabling...';
    txtDcStatus.textContent = 'ENABLING...';
    txtDcStatus.style.color = 'var(--amber)';
    addLog('INFO', '[dControl] Restoring Windows Defender Realtime Protection (Silent)...');
    sendCmd('dcontrol_on');
  });

  btnMaster.addEventListener('click', () => {
    btnMaster.disabled = true;
    btnMaster.querySelector('#txt-master').textContent = 'APPLYING CONFIGURATIONS...';
    addLog('INFO', '[SYS] Running automated 1-click system optimization...');
    sendCmd('fix_all');
  });

  btnRecheck.addEventListener('click', () => {
    addLog('INFO', '[SYS] Refreshing system status...');
    sendCmd('check_all');
  });

  btnTestDrv.addEventListener('click', () => {
    addLog('INFO', '[DRIVER] Initiating driver mapping test with kd2.exe...');
    sendCmd('test_driver');
  });

  btnReboot.addEventListener('click', () => {
    if (confirm('Reboot your computer now to apply kernel changes?')) {
      addLog('WARN', '[SYSTEM] Sending immediate reboot command...');
      sendCmd('reboot');
    }
  });

  btnToggleLog.addEventListener('click', () => {
    logDrawer.classList.toggle('hidden');
  });

  // Falling Snow Particles
  const canvas = document.getElementById('snow-canvas');
  const ctx = canvas.getContext('2d');
  let flakes = [];

  function resizeCanvas() {
    canvas.width = window.innerWidth;
    canvas.height = window.innerHeight;
  }
  window.addEventListener('resize', resizeCanvas);
  resizeCanvas();

  for (let i = 0; i < 55; i++) {
    flakes.push({
      x: Math.random() * window.innerWidth,
      y: Math.random() * window.innerHeight,
      r: Math.random() * 2.0 + 0.6,
      d: Math.random() * 60,
      vy: Math.random() * 0.6 + 0.3,
      vx: (Math.random() - 0.5) * 0.35,
      o: Math.random() * 0.55 + 0.15
    });
  }

  function drawSnow() {
    ctx.clearRect(0, 0, canvas.width, canvas.height);
    for (let i = 0; i < flakes.length; i++) {
      let f = flakes[i];
      ctx.beginPath();
      ctx.fillStyle = `rgba(235, 240, 255, ${f.o})`;
      ctx.arc(f.x, f.y, f.r, 0, Math.PI * 2);
      ctx.fill();

      f.y += f.vy;
      f.x += Math.sin(f.d) * 0.3 + f.vx;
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
    entry.className = 'log-row';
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

  function setBadge(id, isOk, okText = 'DISABLED', badText = 'ENABLED', isWarn = false) {
    const el = document.getElementById(id);
    if (!el) return;
    if (isOk) {
      el.className = 'item-badge ok';
      el.textContent = okText;
    } else if (isWarn) {
      el.className = 'item-badge warn';
      el.textContent = badText;
    } else {
      el.className = 'item-badge bad';
      el.textContent = badText;
    }
  }

  function updateUi(state) {
    btnMaster.disabled = false;
    btnDcOff.disabled = false;
    btnDcOn.disabled = false;
    btnDcOff.textContent = '🛑 Disable AV';
    btnDcOn.textContent = '🛡️ Enable AV';

    if (txtDcStatus && state.defender_active !== undefined) {
      if (state.defender_active) {
        txtDcStatus.textContent = 'ACTIVE';
        txtDcStatus.style.color = 'var(--green-hi)';
      } else {
        txtDcStatus.textContent = 'DISABLED';
        txtDcStatus.style.color = 'var(--red-hi)';
      }
    }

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
      pillDrv.className = 'drv-badge active';
      pillDrv.textContent = 'ACTIVE';
      txtDrvDesc.textContent = 'Kernel Driver mapped & ready';
    } else {
      pillDrv.className = 'drv-badge inactive';
      pillDrv.textContent = 'INACTIVE';
      txtDrvDesc.textContent = 'NaCoreFilter not connected';
    }

    const items = state.items || [];
    let cat1Ok = 0, cat1Total = 0;
    let cat2Ok = true, cat3Ok = true;

    items.forEach(it => {
      if (it.id === 'hvci') { setBadge('b-hvci', it.is_good, 'DISABLED', 'ENABLED'); cat1Total++; if (it.is_good) cat1Ok++; }
      else if (it.id === 'blocklist') { setBadge('b-blocklist', it.is_good, 'DISABLED', 'ENABLED'); cat1Total++; if (it.is_good) cat1Ok++; }
      else if (it.id === 'vbs') { setBadge('b-vbs', it.is_good, 'DISABLED', 'ENABLED'); cat1Total++; if (it.is_good) cat1Ok++; }
      else if (it.id === 'hypervisor') { setBadge('b-hypervisor', it.is_good, 'OFF', 'ENABLED'); cat1Total++; if (it.is_good) cat1Ok++; }
      else if (it.id === 'shadowstacks') { setBadge('b-shadowstacks', it.is_good, 'DISABLED', 'ENABLED'); cat1Total++; if (it.is_good) cat1Ok++; }
      else if (it.id === 'lsa') { setBadge('b-lsa', it.is_good, 'DISABLED', 'ENABLED'); cat1Total++; if (it.is_good) cat1Ok++; }
      else if (it.id === 'systemguard') { setBadge('b-systemguard', it.is_good, 'DISABLED', 'ENABLED'); cat1Total++; if (it.is_good) cat1Ok++; }
      else if (it.id === 'faststartup') { setBadge('b-faststartup', it.is_good, 'DISABLED', 'WARN', true); cat1Total++; if (it.is_good) cat1Ok++; }
      else if (it.id === 'defender') { setBadge('b-defender', it.is_good, 'CONFIGURED', 'MISSING'); cat1Total++; if (it.is_good) cat1Ok++; }
      else if (it.id === 'secureboot') { setBadge('b-secureboot', it.is_good, 'DISABLED', 'ACTIVE', it.is_warn); cat1Total++; if (it.is_good) cat1Ok++; }
      else if (it.id === 'vgk') { setBadge('b-vgk', it.is_good, 'STOPPED', 'RUNNING'); if (!it.is_good) cat2Ok = false; }
      else if (it.id === 'faceit_drv') { setBadge('b-faceit', it.is_good, 'STOPPED', 'RUNNING'); if (!it.is_good) cat2Ok = false; }
      else if (it.id === 'vgc') { setBadge('b-vgc', it.is_good, 'STOPPED', 'RUNNING'); if (!it.is_good) cat3Ok = false; }
    });

    document.getElementById('badge-cat1').textContent = `${cat1Ok}/${cat1Total} OK`;
    document.getElementById('badge-cat2').textContent = cat2Ok ? 'OK' : 'BLOCK';
    document.getElementById('badge-cat2').style.color = cat2Ok ? 'var(--green-hi)' : 'var(--pink-hi)';
    document.getElementById('badge-cat3').textContent = cat3Ok ? 'OK' : 'BLOCK';
    document.getElementById('badge-cat3').style.color = cat3Ok ? 'var(--green-hi)' : 'var(--pink-hi)';

    if (state.overall_ok) {
      btnMaster.className = 'btn-master ready';
      btnMaster.querySelector('#txt-master').textContent = '✓ SYSTEM OPTIMIZED — READY FOR DRIVER';
    } else {
      btnMaster.className = 'btn-master';
      btnMaster.querySelector('#txt-master').textContent = 'FIX ALL CONFIGURATIONS';
    }

    if (state.needs_reboot) {
      addLog('WARN', '[SYSTEM] A PC restart is required for Windows kernel policies to update.');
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
Write-Host "English checker.html generated! Total length: $($fullHtml.Length)"
