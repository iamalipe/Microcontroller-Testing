#pragma once

#include <Arduino.h>

const char INDEX_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>ESP32-C3 Temp &amp; Humidity | Sinric Pro</title>
<style>
  :root {
    --bg: #0f1419;
    --surface: #18202a;
    --surface-alt: #1f2936;
    --border: #2e3b4e;
    --text: #e6edf3;
    --muted: #9aa7b8;
    --accent: #38bdf8;
    --ok: #22c55e;
    --warn: #f59e0b;
    --err: #ef4444;
    --err-bg: rgba(239, 68, 68, 0.14);
    --radius: 10px;
  }
  * { box-sizing: border-box; }
  body {
    margin: 0;
    background: var(--bg);
    color: var(--text);
    font-family: system-ui, -apple-system, Segoe UI, Roboto, sans-serif;
    line-height: 1.5;
    padding: 1rem;
  }
  .container { max-width: 1100px; margin: 0 auto; display: grid; gap: 1.25rem; }
  header {
    display: flex; flex-wrap: wrap; align-items: center; justify-content: space-between; gap: 0.75rem;
    padding: 1rem 1.25rem; background: var(--surface); border: 1px solid var(--border); border-radius: var(--radius);
  }
  header h1 { margin: 0; font-size: 1.25rem; }
  .sub { color: var(--muted); font-size: 0.875rem; }
  .badges { display: flex; flex-wrap: wrap; gap: 0.5rem; align-items: center; }
  .badge {
    display: inline-flex; align-items: center; gap: 0.35rem;
    padding: 0.3rem 0.65rem; border-radius: 999px; font-size: 0.8rem; font-weight: 600;
    border: 1px solid var(--border); background: var(--surface-alt);
  }
  .badge.ok { border-color: var(--ok); color: #86efac; }
  .badge.warn { border-color: var(--warn); color: #fcd34d; }
  .badge.err { border-color: var(--err); color: #fca5a5; }

  .cards { display: grid; grid-template-columns: repeat(auto-fit, minmax(220px, 1fr)); gap: 1rem; }
  .card {
    background: var(--surface); border: 1px solid var(--border); border-radius: var(--radius); padding: 1rem 1.15rem;
  }
  .card h2 { margin: 0 0 0.5rem; font-size: 0.9rem; color: var(--muted); text-transform: uppercase; letter-spacing: 0.04em; }
  .metric { font-size: 1.75rem; font-weight: 700; font-variant-numeric: tabular-nums; }
  .metric-sub { color: var(--muted); font-size: 0.95rem; margin-top: 0.25rem; font-variant-numeric: tabular-nums; }

  section.panel {
    background: var(--surface); border: 1px solid var(--border); border-radius: var(--radius); padding: 1rem 1.25rem;
  }
  .panel-head {
    display: flex; flex-wrap: wrap; align-items: center; justify-content: space-between; gap: 0.75rem; margin-bottom: 0.85rem;
  }
  .panel-head h2 { margin: 0; font-size: 1.05rem; }
  .actions { display: flex; flex-wrap: wrap; gap: 0.5rem; }

  button, .btn-link {
    display: inline-flex; align-items: center; justify-content: center; gap: 0.35rem;
    min-height: 44px; padding: 0.55rem 0.95rem; border-radius: 8px; border: 1px solid var(--border);
    background: var(--surface-alt); color: var(--text); font: inherit; font-size: 0.92rem; font-weight: 600;
    cursor: pointer; text-decoration: none;
  }
  button.primary, .btn-link.primary { background: var(--accent); color: #081018; border-color: var(--accent); }
  button.danger { border-color: var(--err); color: #fca5a5; }
  button:hover, .btn-link:hover { filter: brightness(1.1); }
  button:focus-visible, .btn-link:focus-visible, input:focus-visible, select:focus-visible {
    outline: 3px solid var(--accent); outline-offset: 2px;
  }
  button:disabled { opacity: 0.55; cursor: not-allowed; }

  .table-wrapper {
    overflow: auto; max-inline-size: 100%; max-block-size: 360px;
    border: 1px solid var(--border); border-radius: 8px; container-type: inline-size;
  }
  table { width: 100%; border-collapse: separate; border-spacing: 0; font-size: 0.9rem; font-variant-numeric: tabular-nums; }
  caption { text-align: left; padding: 0.6rem 0.75rem; color: var(--muted); font-size: 0.85rem; }
  thead { position: sticky; inset-block-start: 0; z-index: 1; background: var(--surface-alt); }
  th, td { padding: 0.55rem 0.75rem; border-bottom: 1px solid var(--border); text-align: left; white-space: nowrap; }
  tbody th { position: sticky; inset-inline-start: 0; background: var(--surface); font-weight: 600; }
  tbody tr:hover td, tbody tr:hover th { background: var(--surface-alt); }

  @container (width < 600px) {
    table, thead, tbody, tr, th, td { display: block; }
    thead { display: none; }
    tr { margin-block-end: 0.85rem; border: 1px solid var(--border); border-radius: 8px; overflow: hidden; }
    tbody th { position: sticky; inset-block-start: 0; z-index: 2; background: var(--surface-alt); }
    td { display: flex; justify-content: space-between; gap: 0.75rem; white-space: normal; }
    td::before { content: attr(data-label) ": "; color: var(--muted); font-weight: 600; }
  }

  .log-box {
    background: #090d12; border: 1px solid var(--border); border-radius: 8px; padding: 0.75rem;
    max-block-size: 260px; overflow: auto; font-family: ui-monospace, SFMono-Regular, Menlo, monospace;
    font-size: 0.84rem; line-height: 1.45;
  }
  .log-line { padding: 0.15rem 0; border-bottom: 1px solid rgba(46, 59, 78, 0.35); word-break: break-word; }

  form { display: grid; gap: 1.15rem; }
  fieldset {
    border: 1px solid var(--border); border-radius: 8px; padding: 1rem; margin: 0;
    display: grid; grid-template-columns: repeat(auto-fit, minmax(260px, 1fr)); gap: 1rem;
  }
  legend { padding: 0 0.45rem; font-weight: 700; color: var(--accent); font-size: 0.95rem; }
  .field { display: flex; flex-direction: column; gap: 0.3rem; }
  label { font-weight: 600; font-size: 0.92rem; }
  .hint { color: var(--muted); font-size: 0.82rem; }
  .input-row { display: flex; gap: 0.45rem; align-items: stretch; }
  .input-row input { flex: 1; min-width: 0; }
  input, select {
    font: inherit; font-size: max(1rem, 1em); min-height: 48px; padding: 0.6rem 0.75rem;
    border-radius: 8px; border: 1px solid var(--border); background: #0d131a; color: var(--text);
  }
  :is(input:user-invalid, select:user-invalid, .user-invalid-fallback) {
    border-color: var(--err); background: var(--err-bg);
  }
  :is(input:user-valid, select:user-valid) {
    border-color: #166534;
  }
  .error-msg { display: none; color: #fca5a5; font-size: 0.84rem; }
  :is(input:user-invalid, .user-invalid-fallback) + .error-msg,
  .input-row:has(:is(input:user-invalid, .user-invalid-fallback)) + .error-msg {
    display: block;
  }

  .status-banner {
    min-height: 1.5rem; padding: 0.55rem 0.85rem; border-radius: 8px;
    background: var(--surface-alt); border: 1px solid var(--border); font-size: 0.9rem;
  }
  .storage-row { display: flex; flex-wrap: wrap; align-items: center; justify-content: space-between; gap: 0.75rem; margin-bottom: 0.65rem; }
  progress { width: 100%; height: 12px; accent-color: var(--accent); border-radius: 999px; }
  progress.warn { accent-color: var(--warn); }
  progress.err { accent-color: var(--err); }
  .visually-hidden:where(:not(:focus-within, :active)) {
    position: absolute !important; clip-path: inset(50%) !important; overflow: hidden !important;
    width: 1px !important; height: 1px !important; margin: -1px !important; padding: 0 !important;
    border: 0 !important; white-space: nowrap !important;
  }
</style>
</head>
<body>
<div class="container">
  <header>
    <div>
      <h1>Dual Temp &amp; Humidity Logger</h1>
      <div class="sub" id="sys-meta">Loading device info…</div>
    </div>
    <div class="badges">
      <span class="badge" id="badge-wifi">Wi-Fi: …</span>
      <span class="badge" id="badge-sinric">Sinric Pro: …</span>
      <span class="badge" id="badge-aht">AHT21B: …</span>
      <span class="badge" id="badge-nsht">NSHT30: …</span>
    </div>
  </header>

  <div class="cards" aria-label="Current Sensor Readings">
    <div class="card">
      <h2>ASAIR AHT21B (0x38)</h2>
      <div class="metric" id="val-aht-t">-- °C</div>
      <div class="metric-sub" id="val-aht-h">-- %RH</div>
    </div>
    <div class="card">
      <h2>NOVOSENSE NSHT30 (0x44)</h2>
      <div class="metric" id="val-nsht-t">-- °C</div>
      <div class="metric-sub" id="val-nsht-h">-- %RH</div>
    </div>
    <div class="card">
      <h2>Average (Both Sensors)</h2>
      <div class="metric" id="val-avg-t">-- °C</div>
      <div class="metric-sub" id="val-avg-h">-- %RH</div>
    </div>
    <div class="card">
      <h2>Sinric Pro Cloud</h2>
      <div class="metric" id="val-sinric-cnt">0 pushed</div>
      <div class="metric-sub" id="val-sinric-last">Waiting…</div>
    </div>
  </div>

  <div class="status-banner" id="action-status" role="status" aria-live="polite">
    Ready.
  </div>

  <section class="panel" aria-labelledby="storage-heading">
    <div class="panel-head">
      <h2 id="storage-heading">Persistent Flash Storage (Avg Readings + Date/Time)</h2>
      <div class="actions">
        <a class="btn-link primary" href="/api/history.csv" download="persistent_avg_log.csv">Download Persistent CSV</a>
        <button type="button" class="danger" id="btn-clear-history">Clear Stored History</button>
      </div>
    </div>
    <div class="storage-row">
      <span id="store-usage">Used: -- / -- (0%)</span>
      <span class="sub" id="store-records">Records: 0 | Auto-prunes oldest at 90%</span>
    </div>
    <progress id="store-prog" max="100" value="0" aria-labelledby="store-usage"></progress>
  </section>

  <section class="panel" aria-labelledby="readings-heading">
    <div class="panel-head">
      <h2 id="readings-heading">Recent Live Sensor Readings</h2>
      <div class="actions">
        <button type="button" id="btn-read-now">Read Sensors Now</button>
        <button type="button" class="primary" id="btn-push-now">Push to Sinric Pro</button>
        <button type="button" id="btn-toggle-poll" aria-pressed="true">Auto-Refresh: ON</button>
        <a class="btn-link" href="/api/export.csv" download="temp_humidity_live.csv">Download Live CSV</a>
      </div>
    </div>
    <div tabindex="0" role="region" aria-labelledby="readings-caption" class="table-wrapper">
      <table>
        <caption id="readings-caption">Latest buffered live samples in Celsius (°C) and Relative Humidity (%RH)</caption>
        <thead>
          <tr>
            <th>Sample</th>
            <th>Date / Time</th>
            <th>AHT21B °C</th>
            <th>NSHT30 °C</th>
            <th>Avg °C</th>
            <th>AHT21B %RH</th>
            <th>NSHT30 %RH</th>
            <th>Avg %RH</th>
            <th>Sinric</th>
          </tr>
        </thead>
        <tbody id="readings-body">
          <tr><td colspan="9">Loading…</td></tr>
        </tbody>
      </table>
    </div>
  </section>

  <section class="panel" aria-labelledby="logs-heading">
    <div class="panel-head">
      <h2 id="logs-heading">System &amp; Sinric Pro Logs</h2>
      <div class="actions">
        <button type="button" id="btn-refresh-logs">Refresh Logs</button>
        <button type="button" id="btn-clear-logs">Clear Logs</button>
      </div>
    </div>
    <div class="log-box" id="log-box" role="log" aria-live="off">Loading logs…</div>
  </section>

  <section class="panel" aria-labelledby="config-heading">
    <div class="panel-head">
      <h2 id="config-heading">Configuration</h2>
      <div class="actions">
        <button type="button" id="btn-reboot">Reboot ESP32</button>
        <button type="button" class="danger" id="btn-reset">Factory Reset Config</button>
      </div>
    </div>

    <form id="config-form" action="/api/config" method="POST">
      <fieldset>
        <legend>Wi-Fi &amp; Device Network</legend>
        <div class="field">
          <label for="wifiSsid">Wi-Fi SSID <span aria-hidden="true">*</span></label>
          <span id="ssid-hint" class="hint">2.4 GHz network name</span>
          <input type="text" id="wifiSsid" name="wifiSsid" required maxlength="32"
                 autocorrect="off" autocapitalize="none" spellcheck="false"
                 aria-describedby="ssid-hint" data-error="ssid-err">
          <div id="ssid-err" class="error-msg"><span role="img" aria-label="Error">!</span> Please enter your Wi-Fi SSID.</div>
        </div>

        <div class="field">
          <label for="wifiPass">Wi-Fi Password</label>
          <span id="wpass-hint" class="hint">Leave blank to keep the saved password</span>
          <div class="input-row">
            <input type="password" id="wifiPass" name="wifiPass" maxlength="64"
                   autocomplete="new-password" aria-describedby="wpass-hint">
            <button type="button" class="toggle-vis" data-target="wifiPass" aria-pressed="false" aria-label="Show Wi-Fi password">Show</button>
          </div>
        </div>

        <div class="field">
          <label for="hostname">mDNS Hostname <span aria-hidden="true">*</span></label>
          <span id="host-hint" class="hint">Letters, digits, or hyphens (e.g. temp-logger.local)</span>
          <input type="text" id="hostname" name="hostname" required pattern="[A-Za-z0-9\-]{2,32}"
                 autocorrect="off" autocapitalize="none" spellcheck="false"
                 aria-describedby="host-hint" data-error="host-err">
          <div id="host-err" class="error-msg"><span role="img" aria-label="Error">!</span> Use 2–32 letters, numbers, or hyphens.</div>
        </div>
      </fieldset>

      <fieldset>
        <legend>Sinric Pro Credentials</legend>
        <div class="field">
          <label for="appKey">App Key</label>
          <span id="key-hint" class="hint">From Sinric Pro Portal &rarr; Credentials</span>
          <input type="text" id="appKey" name="appKey" maxlength="64"
                 autocorrect="off" autocapitalize="none" spellcheck="false" aria-describedby="key-hint">
        </div>

        <div class="field">
          <label for="appSecret">App Secret</label>
          <span id="sec-hint" class="hint">Leave blank to keep the saved secret</span>
          <div class="input-row">
            <input type="password" id="appSecret" name="appSecret" maxlength="96"
                   autocomplete="off" aria-describedby="sec-hint">
            <button type="button" class="toggle-vis" data-target="appSecret" aria-pressed="false" aria-label="Show App Secret">Show</button>
          </div>
        </div>

        <div class="field">
          <label for="deviceId">Temperature Sensor Device ID</label>
          <span id="dev-hint" class="hint">24-char ID from Sinric Pro Portal &rarr; Devices</span>
          <input type="text" id="deviceId" name="deviceId" maxlength="48"
                 autocorrect="off" autocapitalize="none" spellcheck="false" aria-describedby="dev-hint">
        </div>
      </fieldset>

      <fieldset>
        <legend>Sampling &amp; Cloud Push</legend>
        <div class="field">
          <label for="sampleSec">Sensor Log Interval (seconds) <span aria-hidden="true">*</span></label>
          <span id="samp-hint" class="hint">Between 2 and 3600 seconds</span>
          <input type="number" id="sampleSec" name="sampleSec" required min="2" max="3600"
                 inputmode="numeric" aria-describedby="samp-hint" data-error="samp-err">
          <div id="samp-err" class="error-msg"><span role="img" aria-label="Error">!</span> Enter a value from 2 to 3600.</div>
        </div>

        <div class="field">
          <label for="sinricSec">Sinric Pro Push Interval (seconds) <span aria-hidden="true">*</span></label>
          <span id="push-hint" class="hint">Minimum 10s (recommended 60s+)</span>
          <input type="number" id="sinricSec" name="sinricSec" required min="10" max="86400"
                 inputmode="numeric" aria-describedby="push-hint" data-error="push-err">
          <div id="push-err" class="error-msg"><span role="img" aria-label="Error">!</span> Enter a value from 10 to 86400.</div>
        </div>

        <div class="field">
          <label for="sinricSource">Sinric Pro Temperature Source</label>
          <span id="src-hint" class="hint">Which reading is pushed to Sinric Pro</span>
          <select id="sinricSource" name="sinricSource" aria-describedby="src-hint">
            <option value="0">Average (AHT21B + NSHT30)</option>
            <option value="1">ASAIR AHT21B only (0x38)</option>
            <option value="2">NOVOSENSE NSHT30 only (0x44)</option>
          </select>
        </div>

        <div class="field">
          <label for="tzOffsetMin">Timezone Offset (minutes from UTC) <span aria-hidden="true">*</span></label>
          <span id="tz-hint" class="hint">e.g. 330 for UTC+05:30, 0 for UTC</span>
          <input type="number" id="tzOffsetMin" name="tzOffsetMin" required min="-720" max="840"
                 inputmode="numeric" aria-describedby="tz-hint" data-error="tz-err">
          <div id="tz-err" class="error-msg"><span role="img" aria-label="Error">!</span> Enter a value between -720 and 840.</div>
        </div>
      </fieldset>

      <div class="actions">
        <button type="submit" class="primary" id="btn-save-cfg">Save Config &amp; Apply</button>
      </div>
    </form>
  </section>
</div>

<script>
(() => {
  const $ = (id) => document.getElementById(id);
  const statusEl = $('action-status');
  let autoPoll = true;
  let configLoaded = false;

  const setStatus = (msg) => { statusEl.textContent = msg; };
  const fmtNum = (v, unit) => (v === null || v === undefined || Number.isNaN(v)) ? '-- ' + unit : `${Number(v).toFixed(2)} ${unit}`;

  const setBadge = (id, text, cls) => {
    const el = $(id);
    el.textContent = text;
    el.className = 'badge ' + cls;
  };

  const fmtBytes = (b) => b < 1024 ? `${b} B` : `${(b / 1024).toFixed(1)} KB`;

  async function fetchStatus() {
    const res = await fetch('/api/status');
    const d = await res.json();

    $('sys-meta').textContent = `FW: v${d.fwVersion} | Time: ${d.dateTime}${d.ntpSynced ? '' : ' (waiting NTP)'} | IP: ${d.ip} | Host: ${d.hostname}.local | RSSI: ${d.rssi} dBm | Heap: ${d.freeHeap} B`;

    setBadge('badge-wifi', d.wifiMode === 'AP' ? 'Wi-Fi: Setup AP' : `Wi-Fi: ${d.ip}`, d.wifiConnected ? 'ok' : 'warn');

    if (!d.sinricConfigured) {
      setBadge('badge-sinric', 'Sinric Pro: Not Configured', 'warn');
    } else {
      setBadge('badge-sinric', d.sinricConnected ? 'Sinric Pro: Connected' : 'Sinric Pro: Disconnected', d.sinricConnected ? 'ok' : 'err');
    }

    setBadge('badge-aht', d.ahtReady ? 'AHT21B: OK' : 'AHT21B: ERR', d.ahtReady ? 'ok' : 'err');
    setBadge('badge-nsht', d.nshtReady ? 'NSHT30: OK' : 'NSHT30: ERR', d.nshtReady ? 'ok' : 'err');

    $('val-aht-t').textContent = fmtNum(d.ahtTempC, '°C');
    $('val-aht-h').textContent = fmtNum(d.ahtHumPct, '%RH');
    $('val-nsht-t').textContent = fmtNum(d.nshtTempC, '°C');
    $('val-nsht-h').textContent = fmtNum(d.nshtHumPct, '%RH');
    $('val-avg-t').textContent = fmtNum(d.avgTempC, '°C');
    $('val-avg-h').textContent = fmtNum(d.avgHumPct, '%RH');

    $('val-sinric-cnt').textContent = `${d.sinricPushOk} pushed / ${d.sinricPushFail} err`;
    $('val-sinric-last').textContent = d.lastPushStatus || 'No pushes yet';

    if (d.storage) {
      const s = d.storage;
      $('store-usage').textContent = s.ready
        ? `Used: ${fmtBytes(s.usedBytes)} / ${fmtBytes(s.totalBytes)} (${s.usedPct.toFixed(1)}%)`
        : 'Storage unavailable';
      $('store-records').textContent = `Stored Records: ${s.totalRecords} | Chunks: ${s.chunkCount} | Pruned Events: ${s.pruneCount} (auto-prunes at ${s.pruneThresholdPct}%)`;
      const prog = $('store-prog');
      prog.value = Math.min(100, Math.max(0, s.usedPct));
      prog.className = s.usedPct >= s.pruneThresholdPct ? 'err' : (s.usedPct >= 75 ? 'warn' : '');
    }

    if (!configLoaded) {
      $('wifiSsid').value = d.cfg.wifiSsid || '';
      $('wifiPass').placeholder = d.cfg.hasWifiPass ? 'Saved (leave blank to keep)' : 'Enter Wi-Fi password';
      $('hostname').value = d.cfg.hostname || '';
      $('appKey').value = d.cfg.appKey || '';
      $('appSecret').placeholder = d.cfg.hasAppSecret ? 'Saved (leave blank to keep)' : 'Enter App Secret';
      $('deviceId').value = d.cfg.deviceId || '';
      $('sampleSec').value = d.cfg.sampleSec;
      $('sinricSec').value = d.cfg.sinricSec;
      $('sinricSource').value = String(d.cfg.sinricSource);
      $('tzOffsetMin').value = d.cfg.tzOffsetMin;
      configLoaded = true;
    }
  }

  async function fetchReadings() {
    const res = await fetch('/api/readings');
    const rows = await res.json();
    const tbody = $('readings-body');
    tbody.textContent = '';

    if (!rows.length) {
      const tr = document.createElement('tr');
      const td = document.createElement('td');
      td.colSpan = 9;
      td.textContent = 'No readings recorded yet.';
      tr.appendChild(td);
      tbody.appendChild(tr);
      return;
    }

    const labels = ['Date / Time', 'AHT21B °C', 'NSHT30 °C', 'Avg °C', 'AHT21B %RH', 'NSHT30 %RH', 'Avg %RH', 'Sinric'];
    for (const r of rows) {
      const tr = document.createElement('tr');
      const th = document.createElement('th');
      th.scope = 'row';
      th.textContent = `#${r.id}`;
      tr.appendChild(th);

      const vals = [
        r.dateTime || `${(r.uptimeMs / 1000).toFixed(1)}s`,
        r.ahtT === null ? 'NaN' : r.ahtT.toFixed(2),
        r.nshtT === null ? 'NaN' : r.nshtT.toFixed(2),
        r.avgT === null ? 'NaN' : r.avgT.toFixed(2),
        r.ahtH === null ? 'NaN' : r.ahtH.toFixed(2),
        r.nshtH === null ? 'NaN' : r.nshtH.toFixed(2),
        r.avgH === null ? 'NaN' : r.avgH.toFixed(2),
        r.pushed ? 'Yes' : 'No'
      ];
      vals.forEach((txt, i) => {
        const td = document.createElement('td');
        td.dataset.label = labels[i];
        td.textContent = txt;
        tr.appendChild(td);
      });
      tbody.appendChild(tr);
    }
  }

  async function fetchLogs() {
    const res = await fetch('/api/logs');
    const lines = await res.json();
    const box = $('log-box');
    box.textContent = '';
    if (!lines.length) {
      box.textContent = 'No log entries.';
      return;
    }
    for (const line of lines) {
      const div = document.createElement('div');
      div.className = 'log-line';
      div.textContent = line;
      box.appendChild(div);
    }
  }

  async function refreshAll() {
    try {
      await Promise.all([fetchStatus(), fetchReadings(), fetchLogs()]);
    } catch (err) {
      setStatus('Connection error refreshing dashboard: ' + err.message);
    }
  }

  document.querySelectorAll('.toggle-vis').forEach((btn) => {
    btn.addEventListener('click', () => {
      const target = $(btn.dataset.target);
      const show = target.type === 'password';
      target.type = show ? 'text' : 'password';
      btn.setAttribute('aria-pressed', String(show));
      btn.textContent = show ? 'Hide' : 'Show';
    });
  });

  $('btn-toggle-poll').addEventListener('click', (e) => {
    autoPoll = !autoPoll;
    e.currentTarget.setAttribute('aria-pressed', String(autoPoll));
    e.currentTarget.textContent = autoPoll ? 'Auto-Refresh: ON' : 'Auto-Refresh: OFF';
  });

  $('btn-read-now').addEventListener('click', async () => {
    setStatus('Reading sensors…');
    const res = await fetch('/api/read', { method: 'POST' });
    const data = await res.json();
    setStatus(data.message || 'Sensor read complete.');
    await refreshAll();
  });

  $('btn-push-now').addEventListener('click', async () => {
    setStatus('Pushing to Sinric Pro…');
    const res = await fetch('/api/push', { method: 'POST' });
    const data = await res.json();
    setStatus(data.message || 'Push finished.');
    await refreshAll();
  });

  $('btn-refresh-logs').addEventListener('click', fetchLogs);

  $('btn-clear-logs').addEventListener('click', async () => {
    await fetch('/api/logs/clear', { method: 'POST' });
    setStatus('System logs cleared.');
    await fetchLogs();
  });

  $('btn-clear-history').addEventListener('click', async () => {
    const res = await fetch('/api/history/clear', { method: 'POST' });
    const data = await res.json();
    setStatus(data.message || 'Persistent history cleared.');
    await refreshAll();
  });

  $('btn-reboot').addEventListener('click', async () => {
    setStatus('Rebooting ESP32-C3… reconnect in a few seconds.');
    await fetch('/api/reboot', { method: 'POST' });
  });

  $('btn-reset').addEventListener('click', async () => {
    setStatus('Resetting saved configuration and rebooting…');
    await fetch('/api/reset', { method: 'POST' });
  });

  const form = $('config-form');
  form.addEventListener('submit', async (e) => {
    e.preventDefault();
    if (!form.reportValidity()) {
      const firstInvalid = form.querySelector(':invalid');
      if (firstInvalid) firstInvalid.focus();
      return;
    }

    const saveBtn = $('btn-save-cfg');
    saveBtn.disabled = true;
    setStatus('Saving configuration…');

    try {
      const body = new URLSearchParams(new FormData(form));
      const res = await fetch('/api/config', { method: 'POST', body });
      const data = await res.json();
      setStatus(data.message || 'Configuration saved.');
      if (data.rebooting) {
        setTimeout(() => { configLoaded = false; refreshAll(); }, 5000);
      } else {
        configLoaded = false;
        await refreshAll();
      }
    } catch (err) {
      setStatus('Failed to save configuration: ' + err.message);
    } finally {
      saveBtn.disabled = false;
    }
  });

  if (!CSS.supports('selector(:user-invalid)')) {
    form.addEventListener('blur', (ev) => {
      const el = ev.target;
      if (el.checkValidity) el.classList.toggle('user-invalid-fallback', !el.validity.valid);
    }, true);
    form.addEventListener('input', (ev) => {
      const el = ev.target;
      if (el.classList.contains('user-invalid-fallback') && el.validity.valid) {
        el.classList.remove('user-invalid-fallback');
      }
    });
  }

  refreshAll();
  setInterval(() => {
    if (autoPoll) refreshAll();
  }, 5000);
})();
</script>
</body>
</html>
)rawliteral";
