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
<title>Cardputer Adv Remote Setup</title>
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
.checkbox-row { display: flex; align-items: center; gap: 8px; margin-bottom: 18px; color: #a6adc8; font-size: 14px; cursor: pointer; }
.checkbox-row input { width: 16px; height: 16px; accent-color: #cba6f7; }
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
function escHtml(s) {
  return String(s || '').replace(/[&<>"']/g, function(c) {
    return {'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c];
  });
}
function submitWifiForm(e, form) {
  if (!window.fetch || !window.FormData || !window.URLSearchParams) return true;
  if (e) e.preventDefault();
  var btn = form.querySelector('button[type="submit"]');
  var origText = btn ? btn.textContent : '';
  if (btn) { btn.disabled = true; btn.textContent = 'Saving...'; }
  var ssidEl = form.querySelector('[name="ssid"]');
  var hostEl = form.querySelector('[name="hostname"]');
  var ssidVal = ssidEl ? ssidEl.value.trim() : '';
  var hostVal = (hostEl && hostEl.value.trim()) ? hostEl.value.trim() : 'cpa-remote';
  var body = new URLSearchParams(new FormData(form));
  fetch(form.getAttribute('action') || '/save', {
    method: 'POST',
    headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
    body: body.toString()
  })
    .then(function(r) {
      return r.text().then(function(t) { return { ok: r.ok, text: t }; });
    })
    .then(function(res) {
      if (!res.ok) {
        if (btn) { btn.disabled = false; btn.textContent = origText; }
        alert(res.text || 'Failed to save Wi-Fi settings');
        return;
      }
      if (window.history && window.history.replaceState) {
        window.history.replaceState(null, '', '/');
      }
      document.open();
      document.write(res.text);
      document.close();
    })
    .catch(function() {
      if (btn) { btn.disabled = false; btn.textContent = origText; }
      alert('Could not reach device. Verify you are still connected to the setup Wi-Fi network and try again.');
    });
  return false;
}
</script>
</head>
<body>
<div class="card">
  <h2>Cardputer Adv Remote Setup</h2>
  <p class="subtitle">Version %FW_VERSION%</p>
  <form method="POST" action="/save" onsubmit="return submitWifiForm(event, this);">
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

    <label class="checkbox-row">
      <input type="checkbox" id="always_on" name="always_on" value="1" %ALWAYS_ON_CHECKED%>
      <span>Keep Wi-Fi always on (disable idle timeout)</span>
    </label>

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
.check-icon { width: 48px; height: 48px; margin: 0 auto 14px; border-radius: 50%; background: rgba(166,227,161,0.12); border: 1px solid #a6e3a1; display: flex; align-items: center; justify-content: center; }
h2 { color: #a6e3a1; margin-top: 0; margin-bottom: 14px; font-weight: 600; }
p { color: #cdd6f4; margin: 0 0 16px; line-height: 1.5; font-size: 14px; }
.hint { color: #a6adc8; font-size: 13px; margin-bottom: 0; }
.info-box { background: #11111b; border: 1px solid #313244; border-radius: 6px; padding: 12px 14px; margin-bottom: 18px; text-align: left; }
.info-row { display: flex; justify-content: space-between; gap: 12px; padding: 5px 0; border-bottom: 1px solid #1e1e2e; font-size: 13px; }
.info-row:last-child { border-bottom: none; }
.info-key { color: #a6adc8; }
.info-val { color: #cdd6f4; font-weight: 600; text-align: right; word-break: break-all; }
.info-val a { color: #89b4fa; text-decoration: none; }
.info-val a:hover { color: #b4befe; }
.footer { margin-top: 22px; margin-bottom: 0; font-size: 13px; color: #7f849c; text-align: center; }
.footer a { color: #89b4fa; text-decoration: none; }
</style>
<script>
if (window.history && window.history.replaceState) { window.history.replaceState(null, '', '/'); }
setTimeout(function() {
  var targetUrl = 'http://%HOSTNAME%.local/';
  var isApHost = (window.location.hostname === '192.168.4.1');
  var timer = setInterval(function() {
    if (isApHost) {
      fetch(targetUrl, { mode: 'no-cors' })
        .then(function() { clearInterval(timer); window.location.href = targetUrl; })
        .catch(function() {});
    } else {
      fetch('/')
        .then(function(r) { if (r.ok) { clearInterval(timer); window.location.href = '/'; } })
        .catch(function() {});
    }
  }, 2000);
}, 5000);
</script>
</head>
<body>
<div class="card">
  <div class="check-icon"><svg width="26" height="26" viewBox="0 0 24 24" fill="none" stroke="#a6e3a1" stroke-width="2.5" stroke-linecap="round" stroke-linejoin="round"><polyline points="20 6 9 17 4 12"></polyline></svg></div>
  <h2>Configuration Saved</h2>
  <p>Connecting to <strong>%SSID%</strong>...</p>
  <div class="info-box">
    <div class="info-row"><span class="info-key">Network</span><span class="info-val">%SSID%</span></div>
    <div class="info-row"><span class="info-key">Dashboard</span><span class="info-val"><a href="http://%HOSTNAME%.local">http://%HOSTNAME%.local</a></span></div>
  </div>
  <p class="hint">The device is switching to your Wi-Fi network to apply your new settings. Once back on <strong>%SSID%</strong>, you will be redirected automatically to <strong>http://%HOSTNAME%.local</strong>, or you can close this page.</p>
  <p class="footer">Built for %DEVICE_NAME% | <a href="https://github.com/nicholaswilde/cpa-remote" target="_blank">GitHub</a></p>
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
<title>Cardputer Adv Remote</title>
<style>
body { font-family: 'Inter', system-ui, sans-serif; background: #1e1e2e; color: #cdd6f4; margin: 0; padding: 20px; display: flex; justify-content: center; align-items: center; min-height: 100vh; box-sizing: border-box; }
.card { background: #181825; border-radius: 12px; padding: 34px 30px; width: 100%; max-width: 400px; box-shadow: 0 8px 30px rgba(0,0,0,0.3); border: 1px solid #313244; text-align: center; }
h1 { color: #cba6f7; margin-top: 0; margin-bottom: 5px; font-weight: 700; font-size: 24px; }
p.subtitle { color: #a6adc8; margin-top: 0; margin-bottom: 24px; font-size: 14px; }
.btn { display: flex; align-items: center; justify-content: center; text-decoration: none; width: 100%; padding: 14px; border-radius: 8px; color: #11111b; font-size: 16px; font-weight: bold; cursor: pointer; transition: transform 0.2s, background 0.2s; margin-bottom: 12px; box-sizing: border-box; border: none; font-family: inherit; }
.btn:active { transform: scale(0.98); }
.btn-remote { background: #94e2d5; }
.btn-remote:hover { background: #a6e3a1; }
.btn-integrations { background: #f5c2e7; }
.btn-integrations:hover { background: #cba6f7; }
.btn-settings { background: #89b4fa; }
.btn-settings:hover { background: #b4befe; }
.btn-config { background: #fab387; }
.btn-config:hover { background: #f5c2e7; }
.btn-update { background: #a6e3a1; margin-bottom: 0; }
.btn-update:hover { background: #94e2d5; }
.footer { margin-top: 24px; margin-bottom: 0; font-size: 13px; color: #7f849c; }
.footer a { color: #89b4fa; text-decoration: none; }
</style>
</head>
<body>
<div class="card">
  <h1>Cardputer Adv Remote</h1>
  <p class="subtitle">Version %FW_VERSION%</p>
  <a href="/remote" class="btn btn-remote">Apple TV Text</a>
  <a href="/integrations" class="btn btn-integrations">Integrations</a>
  <a href="/wifi" class="btn btn-settings">Wi-Fi &amp; Network</a>
  <a href="/config" class="btn btn-config">Config Manager</a>
  <a href="/update" class="btn btn-update">Firmware Update</a>
  <p class="footer">Built for %DEVICE_NAME% | <a href="https://github.com/nicholaswilde/cpa-remote" target="_blank">GitHub</a></p>
</div>
</body>
</html>
)rawhtml";

const char WIFI_REMOTE_HTML[] PROGMEM = R"rawhtml(
<!DOCTYPE html>
<html>
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Cardputer Adv Remote — Apple TV Text</title>
<style>
body { font-family: 'Inter', system-ui, sans-serif; background: #1e1e2e; color: #cdd6f4; margin: 0; padding: 20px; display: flex; justify-content: center; align-items: center; min-height: 100vh; box-sizing: border-box; }
.card { background: #181825; border-radius: 12px; padding: 30px; width: 100%; max-width: 400px; box-shadow: 0 8px 30px rgba(0,0,0,0.3); border: 1px solid #313244; }
h2 { color: #94e2d5; margin-top: 0; margin-bottom: 20px; font-weight: 600; text-align: center; }
.type-box { background: #11111b; border: 1px solid #313244; border-radius: 6px; padding: 14px; text-align: left; }
.type-title { font-size: 13px; font-weight: 600; color: #94e2d5; margin: 0 0 8px 0; }
.type-input { width: 100%; box-sizing: border-box; background: #1e1e2e; color: #cdd6f4; border: 1px solid #45475a; border-radius: 6px; padding: 10px 12px; font-size: 14px; font-family: inherit; margin-bottom: 10px; }
.type-input:focus { outline: none; border-color: #94e2d5; }
.password-wrapper { position: relative; display: block; margin-bottom: 10px; }
.password-wrapper .type-input { padding-right: 40px; margin-bottom: 0; }
.toggle-password { position: absolute; right: 10px; top: 50%; transform: translateY(-50%); cursor: pointer; color: #a6adc8; user-select: none; display: flex; align-items: center; justify-content: center; height: 20px; width: 20px; transition: color 0.2s; }
.toggle-password:hover { color: #cdd6f4; }
.type-opts { display: flex; gap: 14px; flex-wrap: wrap; font-size: 12px; color: #a6adc8; margin-bottom: 10px; }
.type-opts label { display: flex; align-items: center; gap: 5px; cursor: pointer; }
.type-opts input { width: 15px; height: 15px; accent-color: #94e2d5; }
.btn { display: flex; align-items: center; justify-content: center; width: 100%; padding: 11px; border-radius: 6px; color: #11111b; font-size: 14px; font-weight: bold; cursor: pointer; transition: background 0.2s; border: none; font-family: inherit; background: #94e2d5; }
.btn:hover { background: #a6e3a1; }
.type-status { font-size: 12px; margin: 8px 0 0 0; min-height: 16px; color: #a6adc8; }
.btn-back { display: block; margin-top: 18px; color: #a6adc8; text-decoration: none; font-size: 14px; text-align: center; transition: color 0.2s; }
.btn-back:hover { color: #cdd6f4; }
.footer { margin-top: 22px; margin-bottom: 0; font-size: 13px; color: #7f849c; text-align: center; }
.footer a { color: #89b4fa; text-decoration: none; }
</style>
</head>
<body>
<div class="card">
  <h2>Apple TV Text</h2>
  <div class="type-box">
    <p class="type-title">Send Text to Apple TV (BLE)</p>
    <form onsubmit="return sendAtvText(event);">
      <input type="text" id="atv-text" class="type-input" maxlength="256" placeholder="Search, password, or URL (ASCII)" autocomplete="off" spellcheck="false">
      <div class="type-opts">
        <label><input type="checkbox" id="atv-clear"> Clear field first</label>
        <label><input type="checkbox" id="atv-submit"> Press Enter</label>
      </div>
      <button type="submit" id="atv-btn" class="btn">Send Text</button>
    </form>
    <p id="atv-status" class="type-status"></p>
  </div>
  <a href="/" class="btn-back">&larr; Back to Dashboard</a>
  <p class="footer">Built for %DEVICE_NAME% | <a href="https://github.com/nicholaswilde/cpa-remote" target="_blank">GitHub</a></p>
</div>
<script>
function sendAtvText(e) {
  if (e) e.preventDefault();
  var input = document.getElementById('atv-text');
  var clearEl = document.getElementById('atv-clear');
  var submitEl = document.getElementById('atv-submit');
  var btn = document.getElementById('atv-btn');
  var status = document.getElementById('atv-status');
  var payload = {
    text: input ? input.value : '',
    clear: clearEl ? clearEl.checked : false,
    submit: submitEl ? submitEl.checked : false
  };
  if (btn) btn.disabled = true;
  if (status) { status.style.color = '#a6adc8'; status.textContent = 'Sending...'; }
  fetch('/api/type', {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify(payload)
  })
    .then(function(r) { return r.json().then(function(d) { return { ok: r.ok, data: d }; }); })
    .then(function(res) {
      if (btn) btn.disabled = false;
      if (!status) return;
      if (res.ok && res.data && res.data.ok) {
        status.style.color = '#a6e3a1';
        status.textContent = 'Queued (' + res.data.length + ' chars)';
        if (input) input.value = '';
      } else {
        status.style.color = '#f38ba8';
        status.textContent = (res.data && res.data.error) ? res.data.error : 'Failed to send';
      }
    })
    .catch(function() {
      if (btn) btn.disabled = false;
      if (status) { status.style.color = '#f38ba8'; status.textContent = 'Network error'; }
    });
  return false;
}
</script>
</body>
</html>
)rawhtml";

const char WIFI_INTEGRATIONS_HTML[] PROGMEM = R"rawhtml(
<!DOCTYPE html>
<html>
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Cardputer Adv Remote — Integrations</title>
<style>
body { font-family: 'Inter', system-ui, sans-serif; background: #1e1e2e; color: #cdd6f4; margin: 0; padding: 20px; display: flex; justify-content: center; align-items: center; min-height: 100vh; box-sizing: border-box; }
.card { background: #181825; border-radius: 12px; padding: 30px; width: 100%; max-width: 400px; box-shadow: 0 8px 30px rgba(0,0,0,0.3); border: 1px solid #313244; }
h2 { color: #f5c2e7; margin-top: 0; margin-bottom: 20px; font-weight: 600; text-align: center; }
.type-box { background: #11111b; border: 1px solid #313244; border-radius: 6px; padding: 14px; margin-bottom: 16px; text-align: left; }
.type-box:last-of-type { margin-bottom: 0; }
.type-title { font-size: 13px; font-weight: 600; color: #94e2d5; margin: 0 0 8px 0; }
.type-input { width: 100%; box-sizing: border-box; background: #1e1e2e; color: #cdd6f4; border: 1px solid #45475a; border-radius: 6px; padding: 10px 12px; font-size: 14px; font-family: inherit; margin-bottom: 10px; }
.type-input:focus { outline: none; border-color: #94e2d5; }
.password-wrapper { position: relative; display: block; margin-bottom: 10px; }
.password-wrapper .type-input { padding-right: 40px; margin-bottom: 0; }
.toggle-password { position: absolute; right: 10px; top: 50%; transform: translateY(-50%); cursor: pointer; color: #a6adc8; user-select: none; display: flex; align-items: center; justify-content: center; height: 20px; width: 20px; transition: color 0.2s; }
.toggle-password:hover { color: #cdd6f4; }
.type-opts { display: flex; gap: 14px; flex-wrap: wrap; font-size: 12px; color: #a6adc8; margin-bottom: 10px; }
.type-opts label { display: flex; align-items: center; gap: 5px; cursor: pointer; }
.type-opts input { width: 15px; height: 15px; accent-color: #94e2d5; }
.btn { display: flex; align-items: center; justify-content: center; width: 100%; padding: 11px; border-radius: 6px; color: #11111b; font-size: 14px; font-weight: bold; cursor: pointer; transition: background 0.2s; border: none; font-family: inherit; background: #94e2d5; }
.btn:hover { background: #a6e3a1; }
.type-status { font-size: 12px; margin: 8px 0 0 0; min-height: 16px; color: #a6adc8; }
.btn-back { display: block; margin-top: 18px; color: #a6adc8; text-decoration: none; font-size: 14px; text-align: center; transition: color 0.2s; }
.btn-back:hover { color: #cdd6f4; }
.footer { margin-top: 22px; margin-bottom: 0; font-size: 13px; color: #7f849c; text-align: center; }
.footer a { color: #89b4fa; text-decoration: none; }
</style>
</head>
<body>
<div class="card">
  <h2>Integrations</h2>
  <div class="type-box">
    <p class="type-title">Home Assistant</p>
    <form onsubmit="return saveHaConfig(event);">
      <input type="text" id="ha-url" class="type-input" maxlength="192" value="%HA_URL%" placeholder="http://192.168.1.50:8123" autocomplete="off" spellcheck="false">
      <div class="password-wrapper">
        <input type="password" id="ha-token" class="type-input" maxlength="384" value="%HA_TOKEN%" placeholder="Long-lived access token" autocomplete="off" spellcheck="false">
        <span class="toggle-password" onclick="togglePwd('ha-token', this)" title="Toggle token"><svg xmlns="http://www.w3.org/2000/svg" width="20" height="20" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><path d="M1 12s4-8 11-8 11 8 11 8-4 8-11 8-11-8-11-8z"></path><circle cx="12" cy="12" r="3"></circle></svg></span>
      </div>
      <div class="type-opts">
        <label><input type="checkbox" id="ha-clear-token"> Clear saved token</label>
      </div>
      <button type="submit" id="ha-btn" class="btn">Save HA Config</button>
    </form>
    <p id="ha-status" class="type-status"></p>
  </div>
  <div class="type-box">
    <p class="type-title">Voice Search (STT)</p>
    <form onsubmit="return saveSttUrl(event);">
      <input type="text" id="stt-url" class="type-input" maxlength="192" value="%STT_URL%" placeholder="http://192.168.1.50:8080/inference" autocomplete="off" spellcheck="false">
      <button type="submit" id="stt-btn" class="btn">Save STT URL</button>
    </form>
    <p id="stt-status" class="type-status"></p>
  </div>
  <a href="/" class="btn-back">&larr; Back to Dashboard</a>
  <p class="footer">Built for %DEVICE_NAME% | <a href="https://github.com/nicholaswilde/cpa-remote" target="_blank">GitHub</a></p>
</div>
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
function saveHaConfig(e) {
  if (e) e.preventDefault();
  var urlEl = document.getElementById('ha-url');
  var tokEl = document.getElementById('ha-token');
  var clearEl = document.getElementById('ha-clear-token');
  var btn = document.getElementById('ha-btn');
  var status = document.getElementById('ha-status');
  var payload = { url: urlEl ? urlEl.value.trim() : '' };
  var tokVal = tokEl ? tokEl.value.trim() : '';
  if (clearEl && clearEl.checked) {
    payload.clear_token = true;
  } else if (tokVal.length > 0) {
    payload.token = tokVal;
  }
  if (btn) btn.disabled = true;
  if (status) { status.style.color = '#a6adc8'; status.textContent = 'Saving...'; }
  fetch('/api/ha-config', {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify(payload)
  })
    .then(function(r) { return r.json().then(function(d) { return { ok: r.ok, data: d }; }); })
    .then(function(res) {
      if (btn) btn.disabled = false;
      if (!status) return;
      if (res.ok && res.data && res.data.ok) {
        if (tokEl && (payload.clear_token || !res.data.ha_token_set)) {
          tokEl.value = '';
        }
        if (clearEl) clearEl.checked = false;
        status.style.color = '#a6e3a1';
        status.textContent = (res.data.ha_configured || res.data.ha_token_set) ? 'Saved' : 'Cleared';
      } else {
        status.style.color = '#f38ba8';
        status.textContent = (res.data && res.data.error) ? res.data.error : 'Save failed';
      }
    })
    .catch(function() {
      if (btn) btn.disabled = false;
      if (status) { status.style.color = '#f38ba8'; status.textContent = 'Network error'; }
    });
  return false;
}
function saveSttUrl(e) {
  if (e) e.preventDefault();
  var input = document.getElementById('stt-url');
  var btn = document.getElementById('stt-btn');
  var status = document.getElementById('stt-status');
  var url = input ? input.value.trim() : '';
  if (btn) btn.disabled = true;
  if (status) { status.style.color = '#a6adc8'; status.textContent = 'Saving...'; }
  fetch('/api/stt-config', {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify({ url: url })
  })
    .then(function(r) { return r.json().then(function(d) { return { ok: r.ok, data: d }; }); })
    .then(function(res) {
      if (btn) btn.disabled = false;
      if (!status) return;
      if (res.ok && res.data && res.data.ok) {
        status.style.color = '#a6e3a1';
        status.textContent = res.data.stt_configured ? 'Saved' : 'Cleared';
      } else {
        status.style.color = '#f38ba8';
        status.textContent = (res.data && res.data.error) ? res.data.error : 'Save failed';
      }
    })
    .catch(function() {
      if (btn) btn.disabled = false;
      if (status) { status.style.color = '#f38ba8'; status.textContent = 'Network error'; }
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
<title>Cardputer Adv Remote — Wi-Fi &amp; Network</title>
<style>
body { font-family: 'Inter', system-ui, sans-serif; background: #1e1e2e; color: #cdd6f4; margin: 0; padding: 20px; display: flex; justify-content: center; align-items: center; min-height: 100vh; box-sizing: border-box; }
.card { background: #181825; border-radius: 12px; padding: 30px; width: 100%; max-width: 400px; box-shadow: 0 8px 30px rgba(0,0,0,0.3); border: 1px solid #313244; }
h2 { color: #89b4fa; margin-top: 0; margin-bottom: 20px; font-weight: 600; text-align: center; }
.section-title { color: #89b4fa; font-size: 14px; font-weight: 600; margin: 0 0 10px 0; text-transform: uppercase; letter-spacing: 0.04em; }
.info-box { background: #11111b; border: 1px solid #313244; border-radius: 6px; padding: 12px 14px; margin-bottom: 22px; text-align: left; }
.info-row { display: flex; justify-content: space-between; gap: 12px; padding: 5px 0; border-bottom: 1px solid #1e1e2e; font-size: 13px; }
.info-row:last-child { border-bottom: none; }
.info-key { color: #a6adc8; }
.info-val { color: #cdd6f4; font-weight: 600; text-align: right; word-break: break-all; }
label { display: block; margin-bottom: 8px; color: #a6adc8; font-size: 14px; }
input[type='text'], input[type='password'] { width: 100%; padding: 12px; margin-bottom: 18px; border-radius: 6px; border: 1px solid #45475a; background: #313244; color: #cdd6f4; font-size: 16px; box-sizing: border-box; }
input:focus { outline: none; border-color: #89b4fa; }
.password-wrapper { position: relative; display: block; margin-bottom: 12px; }
.password-wrapper input[type='password'], .password-wrapper input[type='text'] { padding-right: 42px; margin-bottom: 0; }
.toggle-password { position: absolute; right: 12px; top: 12px; cursor: pointer; color: #a6adc8; user-select: none; display: flex; align-items: center; justify-content: center; height: 20px; width: 20px; transition: color 0.2s; }
.toggle-password:hover { color: #cdd6f4; }
.checkbox-row { display: flex; align-items: center; gap: 8px; margin-bottom: 18px; color: #a6adc8; font-size: 14px; cursor: pointer; }
.checkbox-row input { width: 16px; height: 16px; accent-color: #cba6f7; }
button { width: 100%; padding: 12px; background: #cba6f7; border: none; border-radius: 6px; color: #11111b; font-size: 16px; font-weight: bold; cursor: pointer; transition: background 0.2s; font-family: inherit; }
button:hover { background: #f5c2e7; }
.actions { margin-top: 22px; padding-top: 18px; border-top: 1px solid #313244; }
.btn-reboot-ap { background: #cba6f7; margin-bottom: 10px; padding: 12px; font-size: 15px; }
.btn-reboot-ap:hover { background: #b4befe; }
.btn-reset { background: #f38ba8; padding: 12px; font-size: 15px; }
.btn-reset:hover { background: #eba0ac; }
.btn-back { display: block; margin-top: 18px; color: #a6adc8; text-decoration: none; font-size: 14px; text-align: center; transition: color 0.2s; }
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
function submitWifiForm(e, form) {
  if (!window.fetch || !window.FormData || !window.URLSearchParams) return true;
  if (e) e.preventDefault();
  var btn = form.querySelector('button[type="submit"]');
  var origText = btn ? btn.textContent : '';
  if (btn) { btn.disabled = true; btn.textContent = 'Saving...'; }
  var body = new URLSearchParams(new FormData(form));
  fetch(form.getAttribute('action') || '/wifi/save', {
    method: 'POST',
    headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
    body: body.toString()
  })
    .then(function(r) {
      return r.text().then(function(t) { return { ok: r.ok, text: t }; });
    })
    .then(function(res) {
      if (!res.ok) {
        if (btn) { btn.disabled = false; btn.textContent = origText; }
        alert(res.text || 'Failed to save Wi-Fi settings');
        return;
      }
      if (window.history && window.history.replaceState) {
        window.history.replaceState(null, '', '/');
      }
      document.open();
      document.write(res.text);
      document.close();
    })
    .catch(function() {
      if (btn) { btn.disabled = false; btn.textContent = origText; }
      alert('Could not reach device. Verify you are still connected to the setup Wi-Fi network and try again.');
    });
  return false;
}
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
</head>
<body>
<div class="card">
  <h2>Wi-Fi &amp; Network</h2>
  <p class="section-title">Connection Details</p>
  <div class="info-box">
    <div class="info-row"><span class="info-key">SSID</span><span class="info-val">%SSID%</span></div>
    <div class="info-row"><span class="info-key">IP Address</span><span class="info-val">%IP%</span></div>
    <div class="info-row"><span class="info-key">Signal</span><span class="info-val">%RSSI% dBm</span></div>
    <div class="info-row"><span class="info-key">Hostname</span><span class="info-val">http://%HOSTNAME%.local</span></div>
    <div class="info-row"><span class="info-key">Wi-Fi Power</span><span class="info-val">%WIFI_POWER%</span></div>
    <div class="info-row"><span class="info-key">Config Source</span><span class="info-val">%CONFIG_SOURCE%</span></div>
  </div>
  <p class="section-title">Wi-Fi Settings</p>
  <form method="POST" action="/wifi/save" onsubmit="return submitWifiForm(event, this);">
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

    <label class="checkbox-row">
      <input type="checkbox" id="always_on" name="always_on" value="1" %ALWAYS_ON_CHECKED%>
      <span>Keep Wi-Fi always on (disable idle timeout)</span>
    </label>

    <button type="submit">Save &amp; Reconnect</button>
  </form>
  <div class="actions">
    <p class="section-title">Device Wi-Fi Actions</p>
    <form method="POST" action="/reboot_ap" style="margin: 0;" onsubmit="return submitAction(event, this, 'Reboot device into Access Point (AP) setup mode? Stored settings will NOT be erased.');">
      <button type="submit" class="btn-reboot-ap">Reboot to AP Setup Mode</button>
    </form>
    <form method="POST" action="/reset" style="margin: 0;" onsubmit="return submitAction(event, this, 'Forget saved Wi-Fi credentials and restart in AP setup mode?');">
      <button type="submit" class="btn-reset">Forget Wi-Fi &amp; Reset</button>
    </form>
  </div>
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
<title>Cardputer Adv Remote Firmware Update</title>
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
  <h2>Cardputer Adv Remote Firmware Update</h2>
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

const char WIFI_CONFIG_HTML[] PROGMEM = R"rawhtml(
<!DOCTYPE html>
<html>
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Cardputer Adv Remote Config Manager</title>
<style>
body { font-family: 'Inter', system-ui, sans-serif; background: #1e1e2e; color: #cdd6f4; margin: 0; padding: 20px; display: flex; justify-content: center; align-items: flex-start; min-height: 100vh; box-sizing: border-box; }
.card { background: #181825; border-radius: 12px; padding: 26px; width: 100%; max-width: 640px; box-shadow: 0 8px 30px rgba(0,0,0,0.3); border: 1px solid #313244; }
.top-row { display: flex; justify-content: space-between; align-items: flex-start; gap: 12px; flex-wrap: wrap; margin-bottom: 14px; }
h2 { color: #f5c2e7; margin: 0 0 4px 0; font-weight: 600; font-size: 22px; }
.meta { color: #a6adc8; font-size: 13px; margin: 0; }
.section { margin-top: 20px; padding-top: 16px; border-top: 1px solid #313244; }
.section-title { color: #89b4fa; font-size: 16px; font-weight: 600; margin: 0 0 10px 0; }
.status-banner { display: none; border-radius: 6px; padding: 10px 12px; font-size: 13px; margin-bottom: 14px; border: 1px solid #313244; background: #11111b; }
.status-banner.ok { display: block; color: #a6e3a1; border-color: #a6e3a1; }
.status-banner.err { display: block; color: #f38ba8; border-color: #f38ba8; }
.status-banner.info { display: block; color: #89b4fa; border-color: #89b4fa; }
.btn { padding: 10px 14px; border: none; border-radius: 6px; color: #11111b; font-size: 14px; font-weight: bold; cursor: pointer; font-family: inherit; transition: background 0.2s; }
.btn:disabled { background: #45475a; color: #a6adc8; cursor: not-allowed; }
.btn-primary { background: #cba6f7; }
.btn-primary:hover { background: #f5c2e7; }
.btn-reload { background: #89b4fa; }
.btn-reload:hover { background: #b4befe; }
.btn-save { background: #a6e3a1; }
.btn-save:hover { background: #94e2d5; }
.btn-danger { background: #f38ba8; }
.btn-danger:hover { background: #eba0ac; }
.btn-sm { padding: 6px 10px; font-size: 12px; }
.btn-chip { background: #313244; color: #cdd6f4; border: 1px solid #45475a; padding: 5px 10px; font-size: 12px; font-weight: 600; border-radius: 6px; cursor: pointer; }
.btn-chip:hover { border-color: #f5c2e7; color: #f5c2e7; }
.file-list { background: #11111b; border: 1px solid #313244; border-radius: 6px; padding: 6px; max-height: 200px; overflow-y: auto; }
.file-row { display: flex; justify-content: space-between; align-items: center; gap: 10px; padding: 8px; border-bottom: 1px solid #1e1e2e; }
.file-row:last-child { border-bottom: none; }
.file-info { min-width: 0; }
.file-path { font-family: monospace; font-size: 13px; color: #cdd6f4; word-break: break-all; }
.file-size { font-size: 12px; color: #a6adc8; }
.file-actions { display: flex; gap: 6px; flex-shrink: 0; }
.empty-msg { color: #a6adc8; font-size: 13px; padding: 10px; text-align: center; }
.drop-zone { border: 2px dashed #45475a; border-radius: 8px; padding: 18px 12px; text-align: center; cursor: pointer; transition: border-color 0.2s, background 0.2s; }
.drop-zone:hover, .drop-zone.dragover { border-color: #89b4fa; background: #313244; }
.drop-zone p { margin: 0; color: #a6adc8; font-size: 13px; }
input[type='file'] { display: none; }
label { display: block; color: #a6adc8; font-size: 13px; margin-bottom: 6px; }
input[type='text'], textarea { width: 100%; padding: 10px 12px; border-radius: 6px; border: 1px solid #45475a; background: #313244; color: #cdd6f4; font-size: 14px; box-sizing: border-box; font-family: monospace; }
input[type='text']:focus, textarea:focus { outline: none; border-color: #f5c2e7; }
textarea { min-height: 220px; resize: vertical; line-height: 1.4; margin-top: 8px; }
.chip-row { display: flex; gap: 8px; flex-wrap: wrap; align-items: center; margin-bottom: 8px; }
.action-row { display: flex; gap: 10px; flex-wrap: wrap; margin-top: 12px; align-items: center; }
.btn-back { display: block; margin-top: 18px; color: #a6adc8; text-decoration: none; font-size: 14px; text-align: center; }
.btn-back:hover { color: #cdd6f4; }
.footer { margin-top: 18px; margin-bottom: 0; font-size: 13px; color: #7f849c; text-align: center; }
.footer a { color: #89b4fa; text-decoration: none; }
</style>
</head>
<body>
<div class="card">
  <div class="top-row">
    <div>
      <h2>Config Manager</h2>
      <p class="meta" id="meta-line">Loading status...</p>
    </div>
    <button type="button" class="btn btn-reload" id="reload-btn">Reload Config</button>
  </div>

  <div class="status-banner" id="banner"></div>

  <div class="section">
    <h3 class="section-title">Stored Files</h3>
    <div class="file-list" id="file-list"><div class="empty-msg">Loading files...</div></div>
  </div>

  <div class="section">
    <h3 class="section-title">Upload Config File</h3>
    <div class="drop-zone" id="drop-zone">
      <p>Click or drag &amp; drop <code>cpa-remote.json</code> or <code>*.ir</code> / <code>*.json</code> remote file</p>
      <input type="file" id="file-input" accept=".json,.ir">
    </div>
  </div>

  <div class="section">
    <h3 class="section-title">Create / Edit File</h3>
    <div class="chip-row">
      <span style="color:#a6adc8;font-size:12px;">Quick path:</span>
      <button type="button" class="btn-chip" id="chip-main">/cpa-remote.json</button>
      <button type="button" class="btn-chip" id="chip-ir">/remotes/custom.ir</button>
    </div>
    <label for="editor-path">File Path (<code>/cpa-remote.json</code> or <code>/remotes/&lt;name&gt;.ir|.json</code>)</label>
    <input type="text" id="editor-path" value="/cpa-remote.json" maxlength="64" autocomplete="off" spellcheck="false" autocapitalize="off">
    <textarea id="editor-content" rows="12" spellcheck="false" placeholder="Paste JSON config or Flipper .ir file content here..."></textarea>
    <div class="action-row">
      <button type="button" class="btn btn-save" id="save-btn">Save &amp; Reload</button>
      <button type="button" class="btn btn-chip" id="clear-btn">Clear Editor</button>
    </div>
  </div>

  <a href="/" class="btn-back">&larr; Back to Dashboard</a>
  <p class="footer">Built for %DEVICE_NAME% | <a href="https://github.com/nicholaswilde/cpa-remote" target="_blank">GitHub</a></p>
</div>
<script>
const banner = document.getElementById('banner');
const metaLine = document.getElementById('meta-line');
const fileList = document.getElementById('file-list');
const editorPath = document.getElementById('editor-path');
const editorContent = document.getElementById('editor-content');
const dropZone = document.getElementById('drop-zone');
const fileInput = document.getElementById('file-input');

function showStatus(kind, msg) {
  banner.className = 'status-banner ' + kind;
  banner.textContent = msg;
}

function updateMeta(data) {
  const storage = data.storage || 'none';
  const source = data.config_source || 'builtin';
  const count = (typeof data.device_count === 'number') ? data.device_count : '?';
  metaLine.textContent = 'Active: ' + source + ' | Storage: ' + storage + ' | Devices: ' + count;
}

function renderFiles(files) {
  fileList.innerHTML = '';
  if (!files || files.length === 0) {
    const empty = document.createElement('div');
    empty.className = 'empty-msg';
    empty.textContent = 'No config files found. Upload or create /cpa-remote.json or /remotes/*.ir.';
    fileList.appendChild(empty);
    return;
  }
  files.forEach(function(item) {
    const row = document.createElement('div');
    row.className = 'file-row';

    const info = document.createElement('div');
    info.className = 'file-info';
    const pathEl = document.createElement('div');
    pathEl.className = 'file-path';
    pathEl.textContent = item.path;
    const sizeEl = document.createElement('div');
    sizeEl.className = 'file-size';
    sizeEl.textContent = item.size + ' bytes';
    info.appendChild(pathEl);
    info.appendChild(sizeEl);

    const actions = document.createElement('div');
    actions.className = 'file-actions';

    const editBtn = document.createElement('button');
    editBtn.type = 'button';
    editBtn.className = 'btn btn-primary btn-sm';
    editBtn.textContent = 'Edit';
    editBtn.addEventListener('click', function() { loadFile(item.path); });

    const delBtn = document.createElement('button');
    delBtn.type = 'button';
    delBtn.className = 'btn btn-danger btn-sm';
    delBtn.textContent = 'Delete';
    delBtn.addEventListener('click', function() { deleteFile(item.path); });

    actions.appendChild(editBtn);
    actions.appendChild(delBtn);
    row.appendChild(info);
    row.appendChild(actions);
    fileList.appendChild(row);
  });
}

function refreshFiles() {
  return fetch('/config/files')
    .then(function(r) { return r.json(); })
    .then(function(data) {
      updateMeta(data);
      renderFiles(data.files || []);
    })
    .catch(function() {
      showStatus('err', 'Failed to fetch config file list.');
    });
}

function loadFile(path) {
  showStatus('info', 'Loading ' + path + '...');
  fetch('/config/file?path=' + encodeURIComponent(path))
    .then(function(r) {
      if (!r.ok) return r.text().then(function(t) { throw new Error(t || r.status); });
      return r.text();
    })
    .then(function(text) {
      editorPath.value = path;
      editorContent.value = text;
      showStatus('ok', 'Loaded ' + path + '.');
    })
    .catch(function(err) {
      showStatus('err', 'Load failed: ' + err.message);
    });
}

function deleteFile(path) {
  if (!confirm('Delete ' + path + ' and reload config?')) return;
  showStatus('info', 'Deleting ' + path + '...');
  fetch('/config/file?path=' + encodeURIComponent(path), { method: 'DELETE' })
    .then(function(r) { return r.json().then(function(d) { return { ok: r.ok, data: d }; }); })
    .then(function(res) {
      if (!res.ok) throw new Error((res.data && res.data.error) || 'Delete failed');
      showStatus('ok', 'Deleted ' + path + ' and reloaded (' + res.data.config_source + ').');
      if (editorPath.value.trim() === path) editorContent.value = '';
      refreshFiles();
    })
    .catch(function(err) {
      showStatus('err', 'Delete failed: ' + err.message);
    });
}

function saveFile() {
  const path = editorPath.value.trim();
  const body = editorContent.value;
  if (!path) {
    showStatus('err', 'Enter a file path first.');
    return;
  }
  showStatus('info', 'Saving ' + path + '...');
  fetch('/config/file?path=' + encodeURIComponent(path), {
    method: 'POST',
    headers: { 'Content-Type': 'text/plain; charset=utf-8' },
    body: body
  })
    .then(function(r) { return r.json().then(function(d) { return { ok: r.ok, data: d }; }); })
    .then(function(res) {
      if (!res.ok) throw new Error((res.data && res.data.error) || 'Save failed');
      showStatus('ok', 'Saved ' + res.data.path + ' (' + res.data.bytes + ' B) and reloaded.');
      refreshFiles();
    })
    .catch(function(err) {
      showStatus('err', 'Save failed: ' + err.message);
    });
}

function uploadFile(file) {
  if (!file) return;
  showStatus('info', 'Uploading ' + file.name + '...');
  const formData = new FormData();
  formData.append('file', file, file.name);
  fetch('/config/upload', { method: 'POST', body: formData })
    .then(function(r) { return r.json().then(function(d) { return { ok: r.ok, data: d }; }); })
    .then(function(res) {
      if (!res.ok) throw new Error((res.data && res.data.error) || 'Upload failed');
      showStatus('ok', 'Uploaded ' + res.data.path + ' (' + res.data.bytes + ' B) and reloaded.');
      editorPath.value = res.data.path;
      refreshFiles();
    })
    .catch(function(err) {
      showStatus('err', 'Upload failed: ' + err.message);
    });
}

document.getElementById('reload-btn').addEventListener('click', function() {
  showStatus('info', 'Reloading config...');
  fetch('/config/reload', { method: 'POST' })
    .then(function(r) { return r.json().then(function(d) { return { ok: r.ok, data: d }; }); })
    .then(function(res) {
      if (!res.ok) throw new Error((res.data && res.data.error) || 'Reload failed');
      showStatus('ok', 'Reloaded active config: ' + res.data.config_source + ' (' + res.data.device_count + ' devices).');
      refreshFiles();
    })
    .catch(function(err) {
      showStatus('err', 'Reload failed: ' + err.message);
    });
});

document.getElementById('save-btn').addEventListener('click', saveFile);
document.getElementById('clear-btn').addEventListener('click', function() { editorContent.value = ''; });
document.getElementById('chip-main').addEventListener('click', function() { editorPath.value = '/cpa-remote.json'; });
document.getElementById('chip-ir').addEventListener('click', function() { editorPath.value = '/remotes/custom.ir'; });

dropZone.addEventListener('click', function() { fileInput.click(); });
fileInput.addEventListener('change', function(e) {
  if (e.target.files.length > 0) uploadFile(e.target.files[0]);
  fileInput.value = '';
});
dropZone.addEventListener('dragover', function(e) {
  e.preventDefault();
  dropZone.classList.add('dragover');
});
dropZone.addEventListener('dragleave', function() { dropZone.classList.remove('dragover'); });
dropZone.addEventListener('drop', function(e) {
  e.preventDefault();
  dropZone.classList.remove('dragover');
  if (e.dataTransfer.files.length > 0) uploadFile(e.dataTransfer.files[0]);
});

refreshFiles();
</script>
</body>
</html>
)rawhtml";
