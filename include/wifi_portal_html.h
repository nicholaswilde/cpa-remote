#pragma once

#include <Arduino.h>

// Catppuccin Mocha HTML templates (tokens mirror .agents/design.md).
// Footer muted text uses overlay1 (#7f849c) on mantle (#181825) for WCAG AA contrast.

const char WIFI_PORTAL_HTML[] PROGMEM = R"rawhtml(
<!DOCTYPE html>
<html>
<head>
<meta charset="UTF-8">
%META_REFRESH%
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>cpa-remote Setup</title>
<style>
body { font-family: 'Inter', system-ui, sans-serif; background: #1e1e2e; color: #cdd6f4; margin: 0; padding: 20px; display: flex; justify-content: center; align-items: center; min-height: 100vh; box-sizing: border-box; }
.card { background: #181825; border-radius: 12px; padding: 30px; width: 100%; max-width: 400px; box-shadow: 0 8px 30px rgba(0,0,0,0.3); border: 1px solid #313244; }
h2 { color: #f5c2e7; margin-top: 0; margin-bottom: 6px; font-weight: 600; text-align: center; }
p.subtitle { text-align: center; color: #a6adc8; margin-top: 0; margin-bottom: 20px; font-size: 14px; }
label { display: block; margin-bottom: 8px; color: #a6adc8; font-size: 14px; }
input[type='text'], input[type='password'] { width: 100%; padding: 12px; margin-bottom: 18px; border-radius: 6px; border: 1px solid #45475a; background: #313244; color: #cdd6f4; font-size: 16px; box-sizing: border-box; }
input:focus { outline: none; border-color: #f5c2e7; }
button { width: 100%; padding: 12px; background: #cba6f7; border: none; border-radius: 6px; color: #11111b; font-size: 16px; font-weight: bold; cursor: pointer; transition: background 0.2s; }
button:hover { background: #f5c2e7; }
.section-title { color: #89b4fa; font-size: 18px; margin-top: 0; margin-bottom: 15px; border-bottom: 1px solid #313244; padding-bottom: 5px; }
.net-header { display: flex; justify-content: space-between; align-items: center; margin-bottom: 8px; }
.net-header label { margin-bottom: 0; }
.refresh-link { color: #cba6f7; font-size: 12px; text-decoration: none; }
.refresh-link:hover { color: #f5c2e7; }
.net-list { margin-bottom: 18px; max-height: 160px; overflow-y: auto; border: 1px solid #313244; border-radius: 6px; padding: 6px; background: #11111b; }
.net-item { display: flex; justify-content: space-between; align-items: center; gap: 8px; padding: 8px; cursor: pointer; border-bottom: 1px solid #1e1e2e; font-size: 14px; }
.net-item:last-child { border-bottom: none; }
.net-item:hover { background: #313244; color: #f5c2e7; border-radius: 4px; }
.net-meta { color: #a6adc8; font-size: 12px; white-space: nowrap; }
.password-wrapper { position: relative; display: block; margin-bottom: 18px; }
.password-wrapper input[type='password'], .password-wrapper input[type='text'] { padding-right: 42px; margin-bottom: 0; }
.toggle-password { position: absolute; right: 12px; top: 12px; cursor: pointer; color: #a6adc8; user-select: none; display: flex; align-items: center; justify-content: center; height: 20px; width: 20px; transition: color 0.2s; }
.toggle-password:hover { color: #cdd6f4; }
.secondary-link { display: block; margin-top: 15px; text-align: center; color: #89b4fa; text-decoration: none; font-size: 14px; }
.secondary-link:hover { color: #b4befe; }
.footer { margin-top: 22px; margin-bottom: 0; font-size: 13px; color: #7f849c; text-align: center; }
.footer a { color: #89b4fa; text-decoration: none; }
</style>
<script>
function selectSSID(el) {
  document.getElementById('ssid').value = el.getAttribute('data-ssid') || '';
}
function togglePwd(id, el) {
  var eye = '<svg xmlns="http://www.w3.org/2000/svg" width="20" height="20" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><path d="M1 12s4-8 11-8 11 8 11 8-4 8-11 8-11-8-11-8z"></path><circle cx="12" cy="12" r="3"></circle></svg>';
  var eyeOff = '<svg xmlns="http://www.w3.org/2000/svg" width="20" height="20" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><path d="M17.94 17.94A10.07 10.07 0 0 1 12 20c-7 0-11-8-11-8a18.45 18.45 0 0 1 5.06-5.94M9.9 4.24A9.12 9.12 0 0 1 12 4c7 0 11 8 11 8a18.5 18.5 0 0 1-2.16 3.19m-6.72-1.07a3 3 0 1 1-4.24-4.24"></path><line x1="1" y1="1" x2="23" y2="23"></line></svg>';
  var input = document.getElementById(id);
  if (input.type === 'password') {
    input.type = 'text';
    el.innerHTML = eyeOff;
  } else {
    input.type = 'password';
    el.innerHTML = eye;
  }
}
</script>
</head>
<body>
<div class="card">
  <h2>cpa-remote Setup</h2>
  <p class="subtitle">Version %FW_VERSION%</p>
  <form method="POST" action="/save">
    <div class="section-title">Wi-Fi Connection</div>
    <div class="net-header">
      <label>Select Network</label>
      <a href="/scan" class="refresh-link">&#x21bb; Refresh List</a>
    </div>
    <div class="net-list">%NETWORK_LIST%</div>

    <label for="ssid">SSID</label>
    <input type="text" id="ssid" name="ssid" placeholder="Network name" value="%SSID%" maxlength="32" required>

    <label for="pass">Password</label>
    <div class="password-wrapper">
      <input type="password" id="pass" name="pass" placeholder="Leave blank for open network" maxlength="64">
      <span class="toggle-password" onclick="togglePwd('pass', this)" title="Toggle password"><svg xmlns="http://www.w3.org/2000/svg" width="20" height="20" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><path d="M1 12s4-8 11-8 11 8 11 8-4 8-11 8-11-8-11-8z"></path><circle cx="12" cy="12" r="3"></circle></svg></span>
    </div>

    <label for="hostname">Hostname (mDNS)</label>
    <input type="text" id="hostname" name="hostname" placeholder="cpa-remote" value="%HOSTNAME%" maxlength="32" autocomplete="off" spellcheck="false" autocapitalize="off">

    <button type="submit">Save &amp; Connect</button>
  </form>
  <a href="/update" class="secondary-link">Firmware Update</a>
  <p class="footer">Built for %DEVICE_NAME% | <a href="https://github.com/nicholaswilde/cpa-remote" target="_blank">GitHub</a></p>
</div>
</body>
</html>
)rawhtml";

const char WIFI_SCANNING_HTML[] PROGMEM = R"rawhtml(
<!DOCTYPE html>
<html>
<head>
<meta charset="UTF-8">
<meta http-equiv="refresh" content="3;url=/">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Scanning...</title>
<style>
body { font-family: 'Inter', system-ui, sans-serif; background: #1e1e2e; color: #cdd6f4; margin: 0; padding: 20px; display: flex; justify-content: center; align-items: center; min-height: 100vh; box-sizing: border-box; }
.card { background: #181825; border-radius: 12px; padding: 30px; width: 100%; max-width: 400px; box-shadow: 0 8px 30px rgba(0,0,0,0.3); border: 1px solid #313244; text-align: center; }
h2 { color: #f5c2e7; margin-top: 0; margin-bottom: 12px; }
p { color: #a6adc8; margin: 0; line-height: 1.5; }
</style>
</head>
<body>
<div class="card">
  <h2>Scanning for Wi-Fi...</h2>
  <p>Please wait while we refresh the network list.</p>
</div>
</body>
</html>
)rawhtml";

const char WIFI_SAVED_HTML[] PROGMEM = R"rawhtml(
<!DOCTYPE html>
<html>
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Configuration Saved</title>
<style>
body { font-family: 'Inter', system-ui, sans-serif; background: #1e1e2e; color: #cdd6f4; margin: 0; padding: 20px; display: flex; justify-content: center; align-items: center; min-height: 100vh; box-sizing: border-box; }
.card { background: #181825; border-radius: 12px; padding: 30px; width: 100%; max-width: 400px; box-shadow: 0 8px 30px rgba(0,0,0,0.3); border: 1px solid #313244; text-align: center; }
h2 { color: #a6e3a1; margin-top: 0; margin-bottom: 18px; }
p { color: #cdd6f4; margin-bottom: 16px; line-height: 1.5; }
</style>
</head>
<body>
<div class="card">
  <h2>Configuration Saved</h2>
  <p>Connecting to <strong>%SSID%</strong>...</p>
  <p>The device will now reboot to apply the new settings. You can close this page.</p>
</div>
</body>
</html>
)rawhtml";

const char WIFI_DASHBOARD_HTML[] PROGMEM = R"rawhtml(
<!DOCTYPE html>
<html>
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>cpa-remote</title>
<style>
body { font-family: 'Inter', system-ui, sans-serif; background: #1e1e2e; color: #cdd6f4; margin: 0; padding: 20px; display: flex; justify-content: center; align-items: center; min-height: 100vh; box-sizing: border-box; }
.card { background: #181825; border-radius: 12px; padding: 34px 30px; width: 100%; max-width: 400px; box-shadow: 0 8px 30px rgba(0,0,0,0.3); border: 1px solid #313244; text-align: center; }
h1 { color: #cba6f7; margin-top: 0; margin-bottom: 5px; font-weight: 700; font-size: 24px; }
p.subtitle { color: #a6adc8; margin-top: 0; margin-bottom: 22px; font-size: 14px; }
.info-box { background: #11111b; border: 1px solid #313244; border-radius: 6px; padding: 12px 14px; margin-bottom: 22px; text-align: left; }
.info-row { display: flex; justify-content: space-between; gap: 12px; padding: 5px 0; border-bottom: 1px solid #1e1e2e; font-size: 13px; }
.info-row:last-child { border-bottom: none; }
.info-key { color: #a6adc8; }
.info-val { color: #cdd6f4; font-weight: 600; text-align: right; word-break: break-all; }
.btn { display: flex; align-items: center; justify-content: center; text-decoration: none; width: 100%; padding: 14px; border-radius: 8px; color: #11111b; font-size: 16px; font-weight: bold; cursor: pointer; transition: transform 0.2s, background 0.2s; margin-bottom: 12px; box-sizing: border-box; border: none; font-family: inherit; }
.btn:active { transform: scale(0.98); }
.btn-settings { background: #89b4fa; }
.btn-settings:hover { background: #b4befe; }
.btn-update { background: #a6e3a1; }
.btn-update:hover { background: #94e2d5; }
.btn-reboot-ap { background: #cba6f7; }
.btn-reboot-ap:hover { background: #b4befe; }
.btn-reset { background: #f38ba8; margin-bottom: 0; }
.btn-reset:hover { background: #eba0ac; }
.footer { margin-top: 24px; margin-bottom: 0; font-size: 13px; color: #7f849c; }
.footer a { color: #89b4fa; text-decoration: none; }
</style>
</head>
<body>
<div class="card">
  <h1>cpa-remote</h1>
  <p class="subtitle">Version %FW_VERSION%</p>
  <div class="info-box">
    <div class="info-row"><span class="info-key">SSID</span><span class="info-val">%SSID%</span></div>
    <div class="info-row"><span class="info-key">IP Address</span><span class="info-val">%IP%</span></div>
    <div class="info-row"><span class="info-key">Signal</span><span class="info-val">%RSSI% dBm</span></div>
    <div class="info-row"><span class="info-key">Hostname</span><span class="info-val">http://%HOSTNAME%.local</span></div>
    <div class="info-row"><span class="info-key">Config Source</span><span class="info-val">%CONFIG_SOURCE%</span></div>
  </div>
  <a href="/wifi" class="btn btn-settings">Wi-Fi Settings</a>
  <a href="/update" class="btn btn-update">Firmware Update</a>
  <form method="POST" action="/reboot_ap" style="margin: 0;" onsubmit="return submitAction(event, this, 'Reboot device into Access Point (AP) setup mode? Stored settings will NOT be erased.');">
    <button type="submit" class="btn btn-reboot-ap">Reboot to AP Setup Mode</button>
  </form>
  <form method="POST" action="/reset" style="margin: 0;" onsubmit="return submitAction(event, this, 'Forget saved Wi-Fi credentials and restart in AP setup mode?');">
    <button type="submit" class="btn btn-reset">Forget Wi-Fi &amp; Reset</button>
  </form>
  <p class="footer">Built for %DEVICE_NAME% | <a href="https://github.com/nicholaswilde/cpa-remote" target="_blank">GitHub</a></p>
</div>
<script>
function submitAction(e, form, msg) {
  if (!confirm(msg)) {
    if (e) e.preventDefault();
    return false;
  }
  if (!window.fetch) return true;
  if (e) e.preventDefault();
  var btn = form.querySelector('button');
  if (btn) btn.disabled = true;
  fetch(form.action, { method: 'POST' })
    .then(function(r) { return r.text(); })
    .then(function(html) {
      if (window.history && window.history.replaceState) {
        window.history.replaceState(null, '', '/');
      }
      document.open();
      document.write(html);
      document.close();
    })
    .catch(function() {
      var card = document.querySelector('.card');
      if (card) {
        card.innerHTML = '<h2>Device Restarting</h2><p>Connect to <strong>%AP_SSID%</strong> and open <strong>http://192.168.4.1</strong>.</p>';
      }
    });
  return false;
}
</script>
</body>
</html>
)rawhtml";

const char WIFI_SETTINGS_HTML[] PROGMEM = R"rawhtml(
<!DOCTYPE html>
<html>
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Wi-Fi Settings</title>
<style>
body { font-family: 'Inter', system-ui, sans-serif; background: #1e1e2e; color: #cdd6f4; margin: 0; padding: 20px; display: flex; justify-content: center; align-items: center; min-height: 100vh; box-sizing: border-box; }
.card { background: #181825; border-radius: 12px; padding: 30px; width: 100%; max-width: 400px; box-shadow: 0 8px 30px rgba(0,0,0,0.3); border: 1px solid #313244; }
h2 { color: #f5c2e7; margin-top: 0; margin-bottom: 20px; font-weight: 600; text-align: center; }
label { display: block; margin-bottom: 8px; color: #a6adc8; font-size: 14px; }
input[type='text'], input[type='password'] { width: 100%; padding: 12px; margin-bottom: 18px; border-radius: 6px; border: 1px solid #45475a; background: #313244; color: #cdd6f4; font-size: 16px; box-sizing: border-box; }
input:focus { outline: none; border-color: #f5c2e7; }
.password-wrapper { position: relative; display: block; margin-bottom: 12px; }
.password-wrapper input[type='password'], .password-wrapper input[type='text'] { padding-right: 42px; margin-bottom: 0; }
.toggle-password { position: absolute; right: 12px; top: 12px; cursor: pointer; color: #a6adc8; user-select: none; display: flex; align-items: center; justify-content: center; height: 20px; width: 20px; transition: color 0.2s; }
.toggle-password:hover { color: #cdd6f4; }
.checkbox-row { display: flex; align-items: center; gap: 8px; margin-bottom: 18px; color: #a6adc8; font-size: 14px; cursor: pointer; }
.checkbox-row input { width: 16px; height: 16px; accent-color: #cba6f7; }
button { width: 100%; padding: 12px; background: #cba6f7; border: none; border-radius: 6px; color: #11111b; font-size: 16px; font-weight: bold; cursor: pointer; transition: background 0.2s; }
button:hover { background: #f5c2e7; }
.btn-back { display: block; margin-top: 15px; color: #a6adc8; text-decoration: none; font-size: 14px; text-align: center; transition: color 0.2s; }
.btn-back:hover { color: #cdd6f4; }
.footer { margin-top: 22px; margin-bottom: 0; font-size: 13px; color: #7f849c; text-align: center; }
.footer a { color: #89b4fa; text-decoration: none; }
</style>
<script>
function togglePwd(id, el) {
  var eye = '<svg xmlns="http://www.w3.org/2000/svg" width="20" height="20" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><path d="M1 12s4-8 11-8 11 8 11 8-4 8-11 8-11-8-11-8z"></path><circle cx="12" cy="12" r="3"></circle></svg>';
  var eyeOff = '<svg xmlns="http://www.w3.org/2000/svg" width="20" height="20" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><path d="M17.94 17.94A10.07 10.07 0 0 1 12 20c-7 0-11-8-11-8a18.45 18.45 0 0 1 5.06-5.94M9.9 4.24A9.12 9.12 0 0 1 12 4c7 0 11 8 11 8a18.5 18.5 0 0 1-2.16 3.19m-6.72-1.07a3 3 0 1 1-4.24-4.24"></path><line x1="1" y1="1" x2="23" y2="23"></line></svg>';
  var input = document.getElementById(id);
  if (input.type === 'password') {
    input.type = 'text';
    el.innerHTML = eyeOff;
  } else {
    input.type = 'password';
    el.innerHTML = eye;
  }
}
</script>
</head>
<body>
<div class="card">
  <h2>Wi-Fi Settings</h2>
  <form method="POST" action="/wifi/save">
    <label for="ssid">SSID</label>
    <input type="text" id="ssid" name="ssid" placeholder="Network name" value="%SSID%" maxlength="32" required>

    <label for="pass">Password</label>
    <div class="password-wrapper">
      <input type="password" id="pass" name="pass" placeholder="Leave blank to keep current" maxlength="64">
      <span class="toggle-password" onclick="togglePwd('pass', this)" title="Toggle password"><svg xmlns="http://www.w3.org/2000/svg" width="20" height="20" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><path d="M1 12s4-8 11-8 11 8 11 8-4 8-11 8-11-8-11-8z"></path><circle cx="12" cy="12" r="3"></circle></svg></span>
    </div>

    <label class="checkbox-row">
      <input type="checkbox" id="open_net" name="open_net" value="1">
      <span>Open network (no password)</span>
    </label>

    <label for="hostname">Hostname (mDNS)</label>
    <input type="text" id="hostname" name="hostname" placeholder="cpa-remote" value="%HOSTNAME%" maxlength="32" autocomplete="off" spellcheck="false" autocapitalize="off">

    <button type="submit">Save &amp; Reconnect</button>
  </form>
  <a href="/" class="btn-back">&larr; Back to Dashboard</a>
  <p class="footer">Built for %DEVICE_NAME% | <a href="https://github.com/nicholaswilde/cpa-remote" target="_blank">GitHub</a></p>
</div>
</body>
</html>
)rawhtml";

const char WIFI_OTA_HTML[] PROGMEM = R"rawhtml(
<!DOCTYPE html>
<html>
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>cpa-remote Firmware Update</title>
<style>
body { font-family: 'Inter', system-ui, sans-serif; background: #1e1e2e; color: #cdd6f4; margin: 0; padding: 20px; display: flex; justify-content: center; align-items: center; min-height: 100vh; box-sizing: border-box; }
.card { background: #181825; border-radius: 12px; padding: 30px; width: 100%; max-width: 400px; box-shadow: 0 8px 30px rgba(0,0,0,0.3); border: 1px solid #313244; text-align: center; }
h2 { color: #f5c2e7; margin-top: 0; margin-bottom: 14px; font-weight: 600; }
p.note { color: #a6adc8; font-size: 13px; margin-top: 0; margin-bottom: 18px; line-height: 1.5; }
.drop-zone { border: 2px dashed #45475a; border-radius: 8px; padding: 28px 10px; margin-bottom: 20px; cursor: pointer; transition: border-color 0.2s, background-color 0.2s; }
.drop-zone:hover, .drop-zone.dragover { border-color: #89b4fa; background: #313244; }
.drop-zone p { margin: 0; color: #a6adc8; font-size: 14px; word-break: break-all; }
input[type="file"] { display: none; }
button { width: 100%; padding: 12px; background: #cba6f7; border: none; border-radius: 6px; color: #11111b; font-size: 16px; font-weight: bold; cursor: pointer; transition: background-color 0.2s; }
button:hover { background: #f5c2e7; }
button:disabled { background: #45475a; color: #a6adc8; cursor: not-allowed; }
.progress-container { margin-top: 20px; display: none; }
.progress-bar { width: 100%; height: 12px; background: #313244; border-radius: 6px; overflow: hidden; margin-bottom: 8px; }
.progress-fill { height: 100%; width: 0%; background: #a6e3a1; transition: width 0.1s; }
.status-text { font-size: 14px; color: #a6adc8; }
.error-text { color: #f38ba8; }
.success-text { color: #a6e3a1; }
.btn-back { display: block; margin-top: 15px; color: #a6adc8; text-decoration: none; font-size: 14px; text-align: center; transition: color 0.2s; }
.btn-back:hover { color: #cdd6f4; }
.footer { margin-top: 22px; margin-bottom: 0; font-size: 13px; color: #7f849c; text-align: center; }
.footer a { color: #89b4fa; text-decoration: none; }
</style>
</head>
<body>
<div class="card">
  <h2>cpa-remote Firmware Update</h2>
  <p class="note">Upload <strong>firmware.bin</strong> (app image, not <code>cpa-remote-merged.bin</code>).</p>
  <div class="drop-zone" id="drop-zone">
    <p id="file-name">Click or drag &amp; drop firmware.bin here</p>
    <input type="file" id="file-input" accept=".bin">
  </div>
  <button id="upload-btn" disabled>Upload Firmware</button>
  <div class="progress-container" id="progress-container">
    <div class="progress-bar">
      <div class="progress-fill" id="progress-fill"></div>
    </div>
    <div class="status-text" id="status-text">Uploading: 0%</div>
  </div>
  <a href="/" class="btn-back">&larr; Back to Dashboard</a>
  <p class="footer">Built for %DEVICE_NAME% | <a href="https://github.com/nicholaswilde/cpa-remote" target="_blank">GitHub</a></p>
</div>
<script>
const dropZone = document.getElementById('drop-zone');
const fileInput = document.getElementById('file-input');
const uploadBtn = document.getElementById('upload-btn');
const progressContainer = document.getElementById('progress-container');
const progressFill = document.getElementById('progress-fill');
const statusText = document.getElementById('status-text');
let selectedFile = null;

dropZone.addEventListener('click', () => fileInput.click());
fileInput.addEventListener('change', (e) => {
  if (e.target.files.length > 0) handleFileSelect(e.target.files[0]);
});
dropZone.addEventListener('dragover', (e) => {
  e.preventDefault();
  dropZone.classList.add('dragover');
});
dropZone.addEventListener('dragleave', () => dropZone.classList.remove('dragover'));
dropZone.addEventListener('drop', (e) => {
  e.preventDefault();
  dropZone.classList.remove('dragover');
  if (e.dataTransfer.files.length > 0) handleFileSelect(e.dataTransfer.files[0]);
});

function handleFileSelect(file) {
  if (file.name.endsWith('.bin')) {
    selectedFile = file;
    document.getElementById('file-name').innerText = file.name;
    uploadBtn.disabled = false;
  } else {
    alert('Please select a valid .bin file');
  }
}

uploadBtn.addEventListener('click', () => {
  if (!selectedFile) return;
  uploadBtn.disabled = true;
  dropZone.style.pointerEvents = 'none';
  progressContainer.style.display = 'block';

  const formData = new FormData();
  formData.append('update', selectedFile);

  const xhr = new XMLHttpRequest();
  xhr.open('POST', '/update', true);
  xhr.upload.addEventListener('progress', (e) => {
    if (e.lengthComputable) {
      const percent = Math.round((e.loaded / e.total) * 100);
      progressFill.style.width = percent + '%';
      statusText.innerText = 'Uploading: ' + percent + '%';
    }
  });
  xhr.onload = function() {
    if (xhr.status === 200) {
      progressFill.style.backgroundColor = '#a6e3a1';
      statusText.innerHTML = '<span class="success-text">Success! Firmware uploaded. Rebooting...</span>';
      setTimeout(() => { window.location.href = '/'; }, 5000);
    } else {
      progressFill.style.backgroundColor = '#f38ba8';
      statusText.innerHTML = '<span class="error-text">Failed: ' + xhr.responseText + '</span>';
      uploadBtn.disabled = false;
      dropZone.style.pointerEvents = 'auto';
    }
  };
  xhr.onerror = function() {
    progressFill.style.backgroundColor = '#f38ba8';
    statusText.innerHTML = '<span class="error-text">Connection lost during upload.</span>';
    uploadBtn.disabled = false;
    dropZone.style.pointerEvents = 'auto';
  };
  xhr.send(formData);
});
</script>
</body>
</html>
)rawhtml";

const char WIFI_ACTION_RESULT_HTML[] PROGMEM = R"rawhtml(
<!DOCTYPE html>
<html>
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>%HEADING%</title>
<style>
body { font-family: 'Inter', system-ui, sans-serif; background: #1e1e2e; color: #cdd6f4; text-align: center; padding: 40px 20px; margin: 0; }
.card { background: #181825; border-radius: 12px; padding: 30px; max-width: 420px; margin: 0 auto; border: 1px solid #313244; box-shadow: 0 8px 30px rgba(0,0,0,0.3); }
h2 { color: %HEADING_COLOR%; margin-top: 0; }
p { line-height: 1.5; color: #cdd6f4; }
.ssid-badge { display: inline-block; background: #313244; color: #a6e3a1; font-weight: bold; padding: 8px 14px; border-radius: 6px; font-size: 16px; margin: 10px 0; letter-spacing: 0.5px; }
.hint { font-size: 13px; color: #a6adc8; }
</style>
<script>if (window.history && window.history.replaceState) { window.history.replaceState(null, '', '/'); }</script>
</head>
<body>
<div class="card">
  <h2>%HEADING%</h2>
  <p>%MESSAGE%</p>
  <p>Connect to the Wi-Fi network:</p>
  <div class="ssid-badge">%AP_SSID%</div>
  <p class="hint">Once connected, navigate to <strong>http://192.168.4.1</strong> if the setup portal does not open automatically.</p>
</div>
</body>
</html>
)rawhtml";
