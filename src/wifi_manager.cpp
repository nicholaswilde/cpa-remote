#include "wifi_manager.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <ImprovWiFiLibrary.h>
#include <Preferences.h>
#include <Update.h>
#include <WebServer.h>
#include <WiFi.h>
#include <ctype.h>
#include <esp_mac.h>
#include <stdio.h>

#include <algorithm>
#include <vector>

#include "config.h"
#include "ha_utils.h"
#include "power_policy.h"
#include "voice_stt_utils.h"
#include "web_api_utils.h"
#include "webhook_utils.h"
#include "wifi_portal_html.h"

namespace {

constexpr uint8_t DNS_PORT = 53;
constexpr uint16_t HTTP_PORT = 80;
const IPAddress AP_IP(192, 168, 4, 1);
const IPAddress AP_SUBNET(255, 255, 255, 0);

struct ScannedNetwork {
  String ssid;
  int32_t rssi;
  bool encrypted;
};

String htmlEscape(const String& input) {
  String out;
  out.reserve(input.length());
  for (size_t i = 0; i < input.length(); ++i) {
    const char c = input[i];
    switch (c) {
      case '&':
        out += "&amp;";
        break;
      case '<':
        out += "&lt;";
        break;
      case '>':
        out += "&gt;";
        break;
      case '"':
        out += "&quot;";
        break;
      case '\'':
        out += "&#39;";
        break;
      default:
        out += c;
        break;
    }
  }
  return out;
}

String sanitizeHostname(const String& raw) {
  String cleaned;
  cleaned.reserve(32);
  for (size_t i = 0; i < raw.length() && cleaned.length() < 32; ++i) {
    const unsigned char uc = static_cast<unsigned char>(raw[i]);
    if (isalnum(uc)) {
      cleaned += static_cast<char>(tolower(uc));
    } else if ((uc == '-' || uc == '_' || uc == ' ') && cleaned.length() > 0 &&
               cleaned[cleaned.length() - 1] != '-') {
      cleaned += '-';
    }
  }
  while (cleaned.length() > 0 && cleaned[cleaned.length() - 1] == '-') {
    cleaned.remove(cleaned.length() - 1);
  }
  if (cleaned.length() == 0) {
    return String(WIFI_DEFAULT_HOSTNAME);
  }
  return cleaned;
}

String computeApSsid() {
  uint8_t mac[6] = {};
  char suffix[5] = "0000";
  if (esp_efuse_mac_get_default(mac) == ESP_OK) {
    snprintf(suffix, sizeof(suffix), "%02X%02X", mac[4], mac[5]);
  }
  return String(WIFI_AP_PREFIX) + suffix;
}

const char* stateToString(WifiState state) {
  switch (state) {
    case WifiState::IDLE:
      return "idle";
    case WifiState::DISCONNECTED:
      return "disconnected";
    case WifiState::CONNECTING:
      return "connecting";
    case WifiState::CONNECTED:
      return "connected";
    case WifiState::AP_MODE:
      return "ap_mode";
  }
  return "idle";
}

class ImprovBridgeStream : public Stream {
 public:
  void pushRx(uint8_t byte) {
    const uint8_t next = static_cast<uint8_t>((head_ + 1u) % kBufSize);
    if (next == tail_) {
      return;
    }
    buf_[head_] = byte;
    head_ = next;
  }

  int available() override {
    if (head_ >= tail_) {
      return static_cast<int>(head_ - tail_);
    }
    return static_cast<int>(kBufSize - tail_ + head_);
  }

  int read() override {
    if (head_ == tail_) {
      return -1;
    }
    const uint8_t b = buf_[tail_];
    tail_ = static_cast<uint8_t>((tail_ + 1u) % kBufSize);
    return b;
  }

  int peek() override {
    if (head_ == tail_) {
      return -1;
    }
    return buf_[tail_];
  }

  size_t write(uint8_t b) override { return Serial.write(b); }
  size_t write(const uint8_t* buffer, size_t size) override { return Serial.write(buffer, size); }
  void flush() override { Serial.flush(); }

 private:
  static constexpr uint8_t kBufSize = 16;
  uint8_t buf_[kBufSize] = {};
  uint8_t head_ = 0;
  uint8_t tail_ = 0;
};

}  // namespace

struct WifiManager::Impl {
  WifiState state = WifiState::IDLE;
  String ssid;
  String password;
  String hostname = WIFI_DEFAULT_HOSTNAME;
  String apSsid;
  String configSource;
  String cachedNetworksHtml;

  bool hasConnectedOnce = false;
  bool manualApMode = false;
  bool hasScanResults = false;
  bool improvJustConnected = false;
  bool pendingManualConnect = false;
  String pendingSsid;
  String pendingPassword;
  uint32_t lastReconnectAttempt = 0;
  uint32_t connectionStartTime = 0;
  uint16_t idleTimeoutSec = WIFI_TIMEOUT_DEFAULT_SEC;
  uint32_t lastActivityMs = 0;
  bool otaInProgress = false;
  bool configUploadInProgress = false;
  bool configUploadTooLarge = false;
  bool pendingStaConnect = false;
  uint32_t staConnectAtMs = 0;
  volatile uint8_t lastDisconnectReason = 0;
  wifi_event_id_t discEventId = 0;
  wifi_event_id_t gotIpEventId = 0;
  std::string configUploadPath;
  std::string configUploadError;
  std::string configUploadBuf;
  WifiAppHooks appHooks;
  RemoteSendQueue sendQueue;

  void touchActivity() { lastActivityMs = millis(); }

  DNSServer* dnsServer = nullptr;
  WebServer* webServer = nullptr;
  ImprovBridgeStream improvStream;
  ImprovWiFi* improv = nullptr;
  bool mdnsStarted = false;

  static Impl* active;

  void loadPrefs() {
    Preferences prefs;
    if (prefs.begin(WIFI_NVS_NAMESPACE, true)) {
      ssid = prefs.getString("ssid", "");
      password = prefs.getString("pass", "");
      hostname = sanitizeHostname(prefs.getString("hostname", WIFI_DEFAULT_HOSTNAME));
      prefs.end();
    } else {
      hostname = WIFI_DEFAULT_HOSTNAME;
    }
  }

  bool consumeForceApFlag() {
    bool forceAp = false;
    Preferences prefs;
    if (prefs.begin(WIFI_NVS_NAMESPACE, false)) {
      forceAp = prefs.getBool("force_ap", false);
      if (forceAp) {
        prefs.putBool("force_ap", false);
      }
      prefs.end();
    }
    return forceAp;
  }

  void setForceApFlag(bool value) {
    Preferences prefs;
    if (prefs.begin(WIFI_NVS_NAMESPACE, false)) {
      prefs.putBool("force_ap", value);
      prefs.end();
    }
  }

  void saveCredentials(const String& newSsid, const String& newPass, const String& newHost,
                       bool clearForceAp) {
    ssid = newSsid;
    password = newPass;
    hostname = sanitizeHostname(newHost);

    Preferences prefs;
    if (prefs.begin(WIFI_NVS_NAMESPACE, false)) {
      prefs.putString("ssid", ssid);
      prefs.putString("pass", password);
      prefs.putString("hostname", hostname);
      if (clearForceAp) {
        prefs.putBool("force_ap", false);
      }
      prefs.end();
    }
  }

  void clearCredentialsPrefs(bool forceApNextBoot) {
    ssid = "";
    password = "";
    Preferences prefs;
    if (prefs.begin(WIFI_NVS_NAMESPACE, false)) {
      prefs.remove("ssid");
      prefs.remove("pass");
      prefs.putBool("force_ap", forceApNextBoot);
      prefs.end();
    }
  }

  void stopServers() {
    if (dnsServer != nullptr) {
      dnsServer->stop();
      delete dnsServer;
      dnsServer = nullptr;
    }
    if (webServer != nullptr) {
      webServer->stop();
      delete webServer;
      webServer = nullptr;
    }
    if (mdnsStarted) {
      MDNS.end();
      mdnsStarted = false;
    }
  }

  void startMdns() {
    if (mdnsStarted) {
      MDNS.end();
      mdnsStarted = false;
    }
    if (MDNS.begin(hostname.c_str())) {
      MDNS.addService("http", "tcp", HTTP_PORT);
      mdnsStarted = true;
      Serial.printf("[mDNS] Responder started: http://%s.local\n", hostname.c_str());
    } else {
      Serial.println("[mDNS] Error setting up mDNS responder");
    }
  }

  void clearPendingManual() {
    pendingManualConnect = false;
    pendingSsid = "";
    pendingPassword = "";
  }

  void prepareStaRadio(bool autoReconnect) {
    WiFi.scanDelete();
    WiFi.persistent(false);
    WiFi.softAPdisconnect(true);
    WiFi.disconnect(false, false);
    delay(100);
    WiFi.setHostname(hostname.c_str());
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(autoReconnect);
    WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);
    WiFi.setSortMethod(WIFI_CONNECT_AP_BY_SIGNAL);
    WiFi.setMinSecurity(WIFI_AUTH_WPA_PSK);
  }

  void beginStaWith(const String& targetSsid, const String& targetPass) {
    if (targetPass.length() > 0) {
      WiFi.begin(targetSsid.c_str(), targetPass.c_str());
    } else {
      WiFi.begin(targetSsid.c_str());
    }
  }

  void applyAlwaysOnPref(bool alwaysOn) {
    const uint16_t nextTimeout =
        alwaysOn ? 0 : (idleTimeoutSec == 0 ? WIFI_TIMEOUT_DEFAULT_SEC : idleTimeoutSec);
    idleTimeoutSec = nextTimeout;
    if (appHooks.setWifiTimeoutSec != nullptr) {
      appHooks.setWifiTimeoutSec(nextTimeout);
    }
  }

  void connectSTA() {
    if (ssid.length() == 0) {
      state = WifiState::IDLE;
      return;
    }
    clearPendingManual();
    pendingStaConnect = false;
    lastDisconnectReason = 0;
    stopServers();
    prepareStaRadio(true);
    beginStaWith(ssid, password);
    state = WifiState::CONNECTING;
    connectionStartTime = millis();
    touchActivity();
    Serial.printf("[WiFi] Connecting to %s...\n", ssid.c_str());
  }

  static bool improvConnectCallback(const char* newSsid, const char* newPass) {
    if (active == nullptr) {
      return false;
    }
    Serial.printf("[WiFi] Improv connecting to %s...\n", newSsid);
    active->stopServers();
    active->lastDisconnectReason = 0;
    active->prepareStaRadio(false);
    active->beginStaWith(String(newSsid != nullptr ? newSsid : ""),
                         String(newPass != nullptr ? newPass : ""));
    int attempts = 0;
    // Wait up to 8s (16 * 500ms) to avoid browser RPC timeout (~10s).
    while (WiFi.status() != WL_CONNECTED && attempts < 16) {
      delay(500);
      ++attempts;
    }
    return WiFi.status() == WL_CONNECTED;
  }

  static void improvConnectedCallback(const char* newSsid, const char* newPass) {
    if (active == nullptr) {
      return;
    }
    Serial.println("[WiFi] Improv provisioned successfully");
    active->saveCredentials(String(newSsid), String(newPass), active->hostname, true);
    active->manualApMode = false;
    active->improvJustConnected = true;
  }

  void initImprov() {
    if (improv != nullptr) {
      return;
    }
    active = this;
    improv = new ImprovWiFi(&improvStream);
    improv->setDeviceInfo(ImprovTypes::ChipFamily::CF_ESP32_S3, WIFI_DEFAULT_HOSTNAME, FW_VERSION,
                          WIFI_DEFAULT_HOSTNAME, "http://{LOCAL_IPV4}");
    improv->setCustomConnectWiFi(&Impl::improvConnectCallback);
    improv->onImprovConnected(&Impl::improvConnectedCallback);
  }

  void buildNetworksHtml(int16_t count) {
    std::vector<ScannedNetwork> networks;
    networks.reserve(count > 0 ? static_cast<size_t>(count) : 0);

    for (int i = 0; i < count; ++i) {
      String netSsid = WiFi.SSID(i);
      if (netSsid.length() == 0) {
        continue;
      }
      const int32_t rssi = WiFi.RSSI(i);
      const bool encrypted = WiFi.encryptionType(i) != WIFI_AUTH_OPEN;

      bool found = false;
      for (auto& existing : networks) {
        if (existing.ssid == netSsid) {
          if (rssi > existing.rssi) {
            existing.rssi = rssi;
            existing.encrypted = encrypted;
          }
          found = true;
          break;
        }
      }
      if (!found) {
        networks.push_back(ScannedNetwork{netSsid, rssi, encrypted});
      }
    }

    std::sort(networks.begin(), networks.end(),
              [](const ScannedNetwork& a, const ScannedNetwork& b) { return a.rssi > b.rssi; });

    if (networks.empty()) {
      cachedNetworksHtml =
          "<div class='net-item' style='color:#a6adc8;cursor:default;'>No networks found. Tap "
          "Refresh List.</div>";
      return;
    }

    cachedNetworksHtml = "";
    for (const auto& net : networks) {
      const String escaped = htmlEscape(net.ssid);
      cachedNetworksHtml += "<div class='net-item' data-ssid=\"";
      cachedNetworksHtml += escaped;
      cachedNetworksHtml += "\" onclick='selectSSID(this)'><span>";
      cachedNetworksHtml += escaped;
      cachedNetworksHtml += "</span><span class='net-meta'>";
      if (net.encrypted) {
        cachedNetworksHtml += "&#128274; ";
      }
      cachedNetworksHtml += String(net.rssi);
      cachedNetworksHtml += " dBm</span></div>";
    }
  }

  void registerOtaRoutes() {
    if (webServer == nullptr) {
      return;
    }

    webServer->on("/update", HTTP_GET, [this]() {
      touchActivity();
      String html = FPSTR(WIFI_OTA_HTML);
      html.replace("%DEVICE_NAME%", DEVICE_DISPLAY_NAME);
      webServer->send(200, "text/html", html);
    });

    webServer->on(
        "/update", HTTP_POST,
        [this]() {
          otaInProgress = false;
          touchActivity();
          webServer->sendHeader("Connection", "close");
          if (Update.hasError()) {
            webServer->send(500, "text/plain", String(Update.errorString()));
          } else {
            webServer->send(200, "text/plain", "OK");
            webServer->client().flush();
            delay(1000);
            ESP.restart();
          }
        },
        [this]() {
          HTTPUpload& upload = webServer->upload();
          touchActivity();
          if (upload.status == UPLOAD_FILE_START) {
            otaInProgress = true;
            Serial.printf("[OTA] Update start: %s\n", upload.filename.c_str());
            if (!Update.begin(UPDATE_SIZE_UNKNOWN)) {
              Update.printError(Serial);
            }
          } else if (upload.status == UPLOAD_FILE_WRITE) {
            if (Update.write(upload.buf, upload.currentSize) != upload.currentSize) {
              Update.printError(Serial);
            }
          } else if (upload.status == UPLOAD_FILE_END) {
            otaInProgress = false;
            if (Update.end(true)) {
              Serial.printf("[OTA] Update success: %u bytes. Rebooting...\n", upload.totalSize);
            } else {
              Update.printError(Serial);
            }
          } else if (upload.status == UPLOAD_FILE_ABORTED) {
            otaInProgress = false;
            Serial.println("[OTA] Update aborted");
          }
        });
  }

  void handlePortalRoot() {
    touchActivity();
    const int16_t scanStatus = WiFi.scanComplete();
    if (scanStatus >= 0) {
      buildNetworksHtml(scanStatus);
      WiFi.scanDelete();
      hasScanResults = true;
    } else if (!hasScanResults && scanStatus == WIFI_SCAN_FAILED) {
      WiFi.scanNetworks(true, false, false, 150);
      if (cachedNetworksHtml.length() == 0) {
        cachedNetworksHtml =
            "<div class='net-item' style='color:#a6adc8;cursor:default;'>Scanning in progress... "
            "Please wait.</div>";
      }
    }

    String html = FPSTR(WIFI_PORTAL_HTML);
    const String metaRefresh = !hasScanResults ? "<meta http-equiv='refresh' content='3'>" : "";
    html.replace("%META_REFRESH%", metaRefresh);
    html.replace("%FW_VERSION%", FW_VERSION);
    html.replace("%NETWORK_LIST%", cachedNetworksHtml);
    html.replace("%SSID%", htmlEscape(ssid));
    html.replace("%HOSTNAME%", htmlEscape(hostname));
    html.replace("%ALWAYS_ON_CHECKED%", isWifiAlwaysOn(idleTimeoutSec) ? "checked" : "");
    html.replace("%DEVICE_NAME%", DEVICE_DISPLAY_NAME);
    webServer->send(200, "text/html", html);
  }

  void sendWifiSavedPage() {
    String html = FPSTR(WIFI_SAVED_HTML);
    html.replace("%SSID%", htmlEscape(ssid));
    html.replace("%HOSTNAME%", htmlEscape(hostname));
    html.replace("%DEVICE_NAME%", DEVICE_DISPLAY_NAME);
    webServer->sendHeader("Connection", "close");
    webServer->send(200, "text/html", html);
    webServer->client().flush();
    pendingStaConnect = true;
    staConnectAtMs = millis() + 1500;
  }

  void handlePortalSave() {
    touchActivity();
    String newSsid = webServer->arg("ssid");
    String newPass = webServer->arg("pass");
    String newHost = webServer->arg("hostname");
    const bool alwaysOn = webServer->hasArg("always_on") && webServer->arg("always_on") == "1";
    newSsid.trim();
    newHost.trim();

    if (newSsid.length() == 0) {
      webServer->send(400, "text/plain", "SSID is required");
      return;
    }

    WiFi.scanDelete();
    applyAlwaysOnPref(alwaysOn);
    saveCredentials(newSsid, newPass, newHost, true);
    Serial.printf("[WiFi] Saved credentials via captive portal: %s\n", ssid.c_str());
    sendWifiSavedPage();
  }

  void handleDashboard() {
    touchActivity();
    String html = FPSTR(WIFI_DASHBOARD_HTML);
    html.replace("%FW_VERSION%", FW_VERSION);
    html.replace("%DEVICE_NAME%", DEVICE_DISPLAY_NAME);
    webServer->send(200, "text/html", html);
  }

  void handleRemotePage() {
    touchActivity();
    String html = FPSTR(WIFI_REMOTE_HTML);
    html.replace("%DEVICE_NAME%", DEVICE_DISPLAY_NAME);
    webServer->send(200, "text/html", html);
  }

  void handleIntegrationsPage() {
    touchActivity();
    String html = FPSTR(WIFI_INTEGRATIONS_HTML);
    const std::string sttUrl = appHooks.getSttUrl != nullptr ? appHooks.getSttUrl() : std::string();
    html.replace("%STT_URL%", htmlEscape(String(sttUrl.c_str())));
    const std::string haUrl = appHooks.getHaUrl != nullptr ? appHooks.getHaUrl() : std::string();
    const std::string haToken =
        appHooks.getHaToken != nullptr ? appHooks.getHaToken() : std::string();
    html.replace("%HA_URL%", htmlEscape(String(haUrl.c_str())));
    html.replace("%HA_TOKEN%", htmlEscape(String(haToken.c_str())));
    html.replace("%DEVICE_NAME%", DEVICE_DISPLAY_NAME);
    webServer->send(200, "text/html", html);
  }

  void handleWifiSettings() {
    touchActivity();
    String html = FPSTR(WIFI_SETTINGS_HTML);
    const String activeSsid = WiFi.SSID().length() > 0 ? WiFi.SSID() : ssid;
    html.replace("%SSID%", htmlEscape(activeSsid));
    html.replace("%IP%", WiFi.localIP().toString());
    html.replace("%RSSI%", String(WiFi.RSSI()));
    html.replace("%HOSTNAME%", htmlEscape(hostname));
    char wifiPowerBuf[24];
    if (isWifiAlwaysOn(idleTimeoutSec)) {
      snprintf(wifiPowerBuf, sizeof(wifiPowerBuf), "Always On");
    } else {
      char toBuf[12];
      formatTimeoutLabel(idleTimeoutSec, toBuf, sizeof(toBuf));
      snprintf(wifiPowerBuf, sizeof(wifiPowerBuf), "Idle off (%s)", toBuf);
    }
    html.replace("%WIFI_POWER%", wifiPowerBuf);
    html.replace("%CONFIG_SOURCE%",
                 configSource.length() > 0 ? htmlEscape(configSource) : String("Built-in"));
    html.replace("%AP_SSID%", htmlEscape(apSsid));
    html.replace("%ALWAYS_ON_CHECKED%", isWifiAlwaysOn(idleTimeoutSec) ? "checked" : "");
    html.replace("%DEVICE_NAME%", DEVICE_DISPLAY_NAME);
    webServer->send(200, "text/html", html);
  }

  void handleWifiSettingsSave() {
    touchActivity();
    String newSsid = webServer->arg("ssid");
    String newPass = webServer->arg("pass");
    String newHost = webServer->arg("hostname");
    const bool openNet = webServer->hasArg("open_net") && webServer->arg("open_net") == "1";
    const bool alwaysOn = webServer->hasArg("always_on") && webServer->arg("always_on") == "1";

    newSsid.trim();
    newHost.trim();

    if (newSsid.length() == 0) {
      webServer->send(400, "text/plain", "SSID is required");
      return;
    }

    String passToSave;
    if (openNet) {
      passToSave = "";
    } else if (newPass.length() == 0 && newSsid == ssid) {
      passToSave = password;
    } else {
      passToSave = newPass;
    }

    WiFi.scanDelete();
    applyAlwaysOnPref(alwaysOn);
    saveCredentials(newSsid, passToSave, newHost, true);
    Serial.printf("[WiFi] Updated credentials via dashboard: %s\n", ssid.c_str());
    sendWifiSavedPage();
  }

  void sendActionResult(const char* headingColor, const char* heading, const char* message) {
    String html = FPSTR(WIFI_ACTION_RESULT_HTML);
    html.replace("%HEADING_COLOR%", headingColor);
    html.replace("%HEADING%", heading);
    html.replace("%MESSAGE%", message);
    html.replace("%AP_SSID%", htmlEscape(apSsid));
    webServer->sendHeader("Connection", "close");
    webServer->send(200, "text/html", html);
    webServer->client().flush();
  }

  void sendJsonDoc(int statusCode, const JsonDocument& doc) {
    String body;
    serializeJson(doc, body);
    webServer->send(statusCode, "application/json", body);
  }

  void sendJsonError(int statusCode, const char* message) {
    JsonDocument doc;
    doc["ok"] = false;
    doc["error"] = message != nullptr ? message : "Error";
    sendJsonDoc(statusCode, doc);
  }

  size_t getNonSettingsDeviceCount() const {
    if (appHooks.getDevices == nullptr) {
      return 0;
    }
    const std::vector<Device>* devices = appHooks.getDevices();
    if (devices == nullptr) {
      return 0;
    }
    size_t count = 0;
    for (const auto& dev : *devices) {
      if (dev.mode != DeviceMode::SETTINGS) {
        ++count;
      }
    }
    return count;
  }

  const char* getActiveConfigSourceName() const {
    if (appHooks.getConfigSource != nullptr) {
      return configSourceName(appHooks.getConfigSource());
    }
    return "builtin";
  }

  void appendReloadFields(JsonDocument& doc, bool triggerReload) {
    bool reloaded = false;
    if (triggerReload && appHooks.reloadConfig != nullptr) {
      reloaded = appHooks.reloadConfig();
    }
    doc["reloaded"] = reloaded;
    doc["config_source"] = getActiveConfigSourceName();
    doc["device_count"] = getNonSettingsDeviceCount();
  }

  void resetConfigUploadState() {
    configUploadInProgress = false;
    configUploadTooLarge = false;
    configUploadPath.clear();
    configUploadError.clear();
    std::string().swap(configUploadBuf);
  }

  void handleConfigPage() {
    touchActivity();
    String html = FPSTR(WIFI_CONFIG_HTML);
    html.replace("%DEVICE_NAME%", DEVICE_DISPLAY_NAME);
    webServer->send(200, "text/html", html);
  }

  void handleConfigFiles() {
    touchActivity();
    const ConfigFileList listing = listConfigFiles();
    JsonDocument doc;
    doc["storage"] = configStorageName(listing.storage);
    doc["config_source"] = getActiveConfigSourceName();
    doc["device_count"] = getNonSettingsDeviceCount();
    JsonArray filesArr = doc["files"].to<JsonArray>();
    for (const auto& entry : listing.files) {
      JsonObject obj = filesArr.add<JsonObject>();
      obj["path"] = entry.path;
      obj["size"] = entry.size;
    }
    sendJsonDoc(200, doc);
  }

  void handleConfigFileGet() {
    touchActivity();
    std::string normPath;
    if (!webServer->hasArg("path") ||
        !normalizeManagedConfigPath(webServer->arg("path").c_str(), &normPath)) {
      webServer->send(400, "text/plain", "Invalid config path");
      return;
    }
    std::string content;
    if (!readConfigFile(normPath, &content)) {
      webServer->send(404, "text/plain", "File not found");
      return;
    }
    webServer->send(200, "text/plain; charset=utf-8", content.c_str());
  }

  void handleConfigFileSave() {
    touchActivity();
    std::string normPath;
    if (!webServer->hasArg("path") ||
        !normalizeManagedConfigPath(webServer->arg("path").c_str(), &normPath)) {
      sendJsonError(400, "Invalid config path");
      return;
    }

    String rawBody = webServer->arg("plain");
    if (rawBody.length() == 0 && webServer->hasArg("content")) {
      rawBody = webServer->arg("content");
    }
    const std::string content(rawBody.c_str(), rawBody.length());
    std::string validationErr;
    if (!validateConfigFileContent(normPath, content, &validationErr)) {
      sendJsonError(400, validationErr.c_str());
      return;
    }

    ConfigStorageTarget target = ConfigStorageTarget::NONE;
    std::string writeErr;
    if (!writeConfigFile(normPath, content, &target, &writeErr)) {
      sendJsonError(500, writeErr.empty() ? "Write failed" : writeErr.c_str());
      return;
    }

    JsonDocument doc;
    doc["ok"] = true;
    doc["path"] = normPath;
    doc["storage"] = configStorageName(target);
    doc["bytes"] = content.size();
    appendReloadFields(doc, true);
    sendJsonDoc(200, doc);
  }

  void handleConfigFileDelete() {
    touchActivity();
    std::string rawPath;
    if (webServer->hasArg("path")) {
      rawPath = webServer->arg("path").c_str();
    } else if (webServer->hasArg("plain")) {
      JsonDocument reqDoc;
      if (!deserializeJson(reqDoc, webServer->arg("plain"))) {
        const char* pathStr = reqDoc["path"].as<const char*>();
        if (pathStr != nullptr) {
          rawPath = pathStr;
        }
      }
    }

    std::string normPath;
    if (!normalizeManagedConfigPath(rawPath, &normPath)) {
      sendJsonError(400, "Invalid config path");
      return;
    }

    ConfigStorageTarget target = ConfigStorageTarget::NONE;
    std::string delErr;
    if (!deleteConfigFile(normPath, &target, &delErr)) {
      const int code = delErr == "File not found" ? 404 : 500;
      sendJsonError(code, delErr.empty() ? "Delete failed" : delErr.c_str());
      return;
    }

    JsonDocument doc;
    doc["ok"] = true;
    doc["path"] = normPath;
    doc["storage"] = configStorageName(target);
    appendReloadFields(doc, true);
    sendJsonDoc(200, doc);
  }

  void handleConfigReload() {
    touchActivity();
    JsonDocument doc;
    doc["ok"] = true;
    appendReloadFields(doc, true);
    sendJsonDoc(200, doc);
  }

  void registerConfigRoutes() {
    if (webServer == nullptr) {
      return;
    }

    webServer->on("/config", HTTP_GET, [this]() { handleConfigPage(); });
    webServer->on("/config/files", HTTP_GET, [this]() { handleConfigFiles(); });
    webServer->on("/config/file", HTTP_GET, [this]() { handleConfigFileGet(); });
    webServer->on("/config/file", HTTP_POST, [this]() { handleConfigFileSave(); });
    webServer->on("/config/file", HTTP_DELETE, [this]() { handleConfigFileDelete(); });
    webServer->on("/config/delete", HTTP_POST, [this]() { handleConfigFileDelete(); });
    webServer->on("/config/reload", HTTP_POST, [this]() { handleConfigReload(); });

    webServer->on(
        "/config/upload", HTTP_POST,
        [this]() {
          touchActivity();
          configUploadInProgress = false;
          std::string path = std::move(configUploadPath);
          std::string err = std::move(configUploadError);
          std::string content;
          content.swap(configUploadBuf);
          const bool tooLarge = configUploadTooLarge;
          resetConfigUploadState();

          if (tooLarge) {
            sendJsonError(413, "File exceeds 64 KB limit");
            return;
          }
          if (!err.empty()) {
            sendJsonError(400, err.c_str());
            return;
          }
          if (path.empty()) {
            sendJsonError(400, "No file uploaded");
            return;
          }

          std::string validationErr;
          if (!validateConfigFileContent(path, content, &validationErr)) {
            sendJsonError(400, validationErr.c_str());
            return;
          }

          ConfigStorageTarget target = ConfigStorageTarget::NONE;
          std::string writeErr;
          const size_t bytes = content.size();
          const bool wrote = writeConfigFile(path, content, &target, &writeErr);
          std::string().swap(content);
          if (!wrote) {
            sendJsonError(500, writeErr.empty() ? "Write failed" : writeErr.c_str());
            return;
          }

          JsonDocument doc;
          doc["ok"] = true;
          doc["path"] = path;
          doc["storage"] = configStorageName(target);
          doc["bytes"] = bytes;
          appendReloadFields(doc, true);
          sendJsonDoc(200, doc);
        },
        [this]() {
          HTTPUpload& upload = webServer->upload();
          touchActivity();
          if (upload.status == UPLOAD_FILE_START) {
            resetConfigUploadState();
            configUploadInProgress = true;
            std::string target;
            bool valid = false;
            if (webServer->hasArg("path") && webServer->arg("path").length() > 0) {
              valid = normalizeManagedConfigPath(webServer->arg("path").c_str(), &target);
            } else {
              valid = buildUploadTargetPath(upload.filename.c_str(), &target);
            }
            if (valid) {
              configUploadPath = std::move(target);
            } else {
              configUploadError = "Invalid filename (use cpa-remote.json or *.ir/*.json)";
            }
          } else if (upload.status == UPLOAD_FILE_WRITE) {
            if (!configUploadError.empty() || configUploadTooLarge) {
              return;
            }
            if (configUploadBuf.size() + upload.currentSize > MAX_CONFIG_FILE_BYTES) {
              configUploadTooLarge = true;
              std::string().swap(configUploadBuf);
              return;
            }
            configUploadBuf.append(reinterpret_cast<const char*>(upload.buf), upload.currentSize);
          } else if (upload.status == UPLOAD_FILE_END) {
            configUploadInProgress = false;
          } else if (upload.status == UPLOAD_FILE_ABORTED) {
            resetConfigUploadState();
          }
        });
  }

  void handleApiDevices() {
    touchActivity();
    const std::vector<Device> emptyDevices;
    const std::vector<Device>& devices =
        (appHooks.getDevices != nullptr && appHooks.getDevices() != nullptr)
            ? *appHooks.getDevices()
            : emptyDevices;
    const ConfigSource source =
        appHooks.getConfigSource != nullptr ? appHooks.getConfigSource() : ConfigSource::BUILTIN;
    const bool bleEnabled = appHooks.isBleEnabled != nullptr ? appHooks.isBleEnabled() : false;
    const bool bleConnected =
        appHooks.isBleConnected != nullptr ? appHooks.isBleConnected() : false;

    JsonDocument doc;
    populateDevicesJson(doc, devices, source, bleEnabled, bleConnected);
    sendJsonDoc(200, doc);
  }

  void handleApiSend() {
    touchActivity();
    std::string deviceName;
    std::string keySpec;
    std::string labelSpec;

    const String rawBody = webServer->arg("plain");
    if (rawBody.length() > 0) {
      JsonDocument reqDoc;
      const DeserializationError err = deserializeJson(reqDoc, rawBody);
      if (err) {
        sendJsonError(400, "Invalid JSON body");
        return;
      }
      if (reqDoc["device"].is<const char*>()) {
        deviceName = reqDoc["device"].as<const char*>();
      }
      if (reqDoc["key"].is<const char*>()) {
        keySpec = reqDoc["key"].as<const char*>();
      }
      if (reqDoc["label"].is<const char*>()) {
        labelSpec = reqDoc["label"].as<const char*>();
      }
    } else {
      if (webServer->hasArg("device")) {
        deviceName = webServer->arg("device").c_str();
      }
      if (webServer->hasArg("key")) {
        keySpec = webServer->arg("key").c_str();
      }
      if (webServer->hasArg("label")) {
        labelSpec = webServer->arg("label").c_str();
      }
    }

    if (appHooks.getDevices == nullptr || appHooks.getDevices() == nullptr) {
      sendJsonError(503, "Device registry unavailable");
      return;
    }

    const bool bleEnabled = appHooks.isBleEnabled != nullptr ? appHooks.isBleEnabled() : false;
    const bool bleConnected =
        appHooks.isBleConnected != nullptr ? appHooks.isBleConnected() : false;

    RemoteSendRequest req;
    std::string errMsg;
    const ApiSendResolveStatus status = resolveRemoteApiCommand(
        *appHooks.getDevices(), bleEnabled, bleConnected, deviceName, keySpec, labelSpec, &req,
        &errMsg);
    if (status != ApiSendResolveStatus::OK) {
      sendJsonError(apiResolveHttpStatus(status), errMsg.c_str());
      return;
    }

    if (!sendQueue.push(req)) {
      sendJsonError(503, "Command queue is full");
      return;
    }

    JsonDocument doc;
    doc["ok"] = true;
    doc["queued"] = true;
    doc["device"] = req.deviceName;
    doc["label"] = req.label;
    doc["key"] = formatApiKeyName(req.key);
    const char* transportName = "ir";
    if (req.transport == ApiCommandTransport::BLE_NAV) {
      transportName = "ble";
    } else if (req.transport == ApiCommandTransport::MACRO) {
      transportName = "macro";
    } else if (req.transport == ApiCommandTransport::BLE_TYPE_TEXT) {
      transportName = "ble_type";
    } else if (req.transport == ApiCommandTransport::WEBHOOK) {
      transportName = "webhook";
    }
    doc["transport"] = transportName;
    sendJsonDoc(200, doc);
  }

  void handleApiType() {
    touchActivity();
    std::string text;
    bool clearBeforeType = false;
    bool submitAfterType = false;

    const String rawBody = webServer->arg("plain");
    if (rawBody.length() > 0) {
      JsonDocument reqDoc;
      const DeserializationError err = deserializeJson(reqDoc, rawBody);
      if (err) {
        sendJsonError(400, "Invalid JSON body");
        return;
      }
      if (!reqDoc.is<JsonObject>()) {
        sendJsonError(400, "JSON body must be an object");
        return;
      }
      if (reqDoc["text"].is<const char*>()) {
        text = reqDoc["text"].as<const char*>();
      }
      if (reqDoc["clear"].is<bool>()) {
        clearBeforeType = reqDoc["clear"].as<bool>();
      }
      if (reqDoc["submit"].is<bool>()) {
        submitAfterType = reqDoc["submit"].as<bool>();
      }
    } else {
      if (webServer->hasArg("text")) {
        text = webServer->arg("text").c_str();
      }
      if (webServer->hasArg("clear")) {
        const String v = webServer->arg("clear");
        clearBeforeType = (v == "1" || v.equalsIgnoreCase("true") || v.equalsIgnoreCase("on"));
      }
      if (webServer->hasArg("submit")) {
        const String v = webServer->arg("submit");
        submitAfterType = (v == "1" || v.equalsIgnoreCase("true") || v.equalsIgnoreCase("on"));
      }
    }

    const bool bleEnabled = appHooks.isBleEnabled != nullptr ? appHooks.isBleEnabled() : false;
    const bool bleConnected =
        appHooks.isBleConnected != nullptr ? appHooks.isBleConnected() : false;

    RemoteSendRequest req;
    std::string errMsg;
    const ApiSendResolveStatus status = resolveBleTypeApiRequest(
        bleEnabled, bleConnected, text, clearBeforeType, submitAfterType, &req, &errMsg);
    if (status != ApiSendResolveStatus::OK) {
      sendJsonError(apiResolveHttpStatus(status), errMsg.c_str());
      return;
    }

    if (!sendQueue.push(req)) {
      sendJsonError(503, "Command queue is full");
      return;
    }

    JsonDocument doc;
    doc["ok"] = true;
    doc["queued"] = true;
    doc["transport"] = "ble_type";
    doc["length"] = text.size();
    doc["clear"] = clearBeforeType;
    doc["submit"] = submitAfterType;
    sendJsonDoc(200, doc);
  }

  void handleApiSttConfig() {
    touchActivity();
    if (appHooks.setSttUrl == nullptr) {
      sendJsonError(503, "STT config unavailable");
      return;
    }

    std::string url;
    const String rawBody = webServer->arg("plain");
    if (rawBody.length() > 0) {
      JsonDocument reqDoc;
      const DeserializationError err = deserializeJson(reqDoc, rawBody);
      if (err || !reqDoc.is<JsonObject>()) {
        sendJsonError(400, "Invalid JSON body");
        return;
      }
      if (reqDoc["url"].is<const char*>()) {
        url = reqDoc["url"].as<const char*>();
      }
    } else if (webServer->hasArg("url")) {
      url = webServer->arg("url").c_str();
    }

    std::string errMsg;
    if (!appHooks.setSttUrl(url, &errMsg)) {
      sendJsonError(400, errMsg.empty() ? "Invalid STT URL" : errMsg.c_str());
      return;
    }

    const std::string savedUrl =
        appHooks.getSttUrl != nullptr ? appHooks.getSttUrl() : std::string();
    JsonDocument doc;
    doc["ok"] = true;
    doc["stt_url"] = savedUrl;
    doc["stt_configured"] = !savedUrl.empty();
    sendJsonDoc(200, doc);
  }

  void handleApiHaConfig() {
    touchActivity();
    if (appHooks.setHaConfig == nullptr) {
      sendJsonError(503, "HA config unavailable");
      return;
    }

    std::string url;
    std::string token;
    bool hasTokenField = false;
    bool clearToken = false;

    const String rawBody = webServer->arg("plain");
    if (rawBody.length() > 0) {
      JsonDocument reqDoc;
      const DeserializationError err = deserializeJson(reqDoc, rawBody);
      if (err || !reqDoc.is<JsonObject>()) {
        sendJsonError(400, "Invalid JSON body");
        return;
      }
      if (reqDoc["url"].is<const char*>()) {
        url = reqDoc["url"].as<const char*>();
      }
      if (reqDoc["token"].is<const char*>()) {
        token = reqDoc["token"].as<const char*>();
        hasTokenField = true;
      }
      if (reqDoc["clear_token"].is<bool>()) {
        clearToken = reqDoc["clear_token"].as<bool>();
      }
    } else {
      if (webServer->hasArg("url")) {
        url = webServer->arg("url").c_str();
      }
      if (webServer->hasArg("token")) {
        token = webServer->arg("token").c_str();
        hasTokenField = true;
      }
      if (webServer->hasArg("clear_token")) {
        const String clearArg = webServer->arg("clear_token");
        clearToken = (clearArg == "1" || clearArg == "true" || clearArg == "on");
      }
    }

    const bool updateToken = clearToken || hasTokenField;
    if (clearToken) {
      token.clear();
    }

    std::string errMsg;
    if (!appHooks.setHaConfig(url, updateToken, token, &errMsg)) {
      sendJsonError(400, errMsg.empty() ? "Invalid HA config" : errMsg.c_str());
      return;
    }

    const std::string savedUrl = appHooks.getHaUrl != nullptr ? appHooks.getHaUrl() : std::string();
    const bool tokenSet = appHooks.hasHaToken != nullptr ? appHooks.hasHaToken() : false;
    JsonDocument doc;
    doc["ok"] = true;
    doc["ha_url"] = savedUrl;
    doc["ha_configured"] = !savedUrl.empty();
    doc["ha_token_set"] = tokenSet;
    sendJsonDoc(200, doc);
  }

  void handleApiStatus() {
    touchActivity();
    JsonDocument doc;
    doc["version"] = FW_VERSION;
    doc["state"] = stateToString(state);
    doc["ssid"] = state == WifiState::CONNECTED ? WiFi.SSID() : ssid;
    doc["ip"] = state == WifiState::CONNECTED
                    ? WiFi.localIP().toString()
                    : (state == WifiState::AP_MODE ? AP_IP.toString() : String("0.0.0.0"));
    doc["rssi"] = state == WifiState::CONNECTED ? WiFi.RSSI() : -100;
    doc["hostname"] = hostname;
    doc["ap_ssid"] = apSsid;
    doc["config_source"] = configSource.length() > 0 ? configSource : String("Built-in");
    doc["idle_timeout_s"] = idleTimeoutSec;
    doc["wifi_always_on"] = isWifiAlwaysOn(idleTimeoutSec);
    doc["last_error"] = formatWifiDisconnectReason(lastDisconnectReason);
    const std::string sttUrl = appHooks.getSttUrl != nullptr ? appHooks.getSttUrl() : std::string();
    doc["stt_enabled"] = appHooks.isSttEnabled != nullptr ? appHooks.isSttEnabled() : false;
    doc["stt_configured"] = !sttUrl.empty();
    doc["stt_url"] = sttUrl;
    const std::string haUrl = appHooks.getHaUrl != nullptr ? appHooks.getHaUrl() : std::string();
    const bool haTokenSet = appHooks.hasHaToken != nullptr ? appHooks.hasHaToken() : false;
    doc["ha_configured"] = !haUrl.empty();
    doc["ha_url"] = haUrl;
    doc["ha_token_set"] = haTokenSet;

    sendJsonDoc(200, doc);
  }

  void startAPMode(bool manual) {
    clearPendingManual();
    pendingStaConnect = false;
    hasScanResults = false;
    lastDisconnectReason = 0;
    stopServers();
    state = WifiState::AP_MODE;
    manualApMode = manual;
    lastReconnectAttempt = millis();
    touchActivity();

    Serial.printf("[WiFi] Entering AP Mode. SSID: %s\n", apSsid.c_str());

    WiFi.persistent(false);
    WiFi.setAutoReconnect(false);
    WiFi.disconnect();
    delay(100);

    WiFi.mode(WIFI_AP_STA);
    delay(100);

    WiFi.softAPConfig(AP_IP, AP_IP, AP_SUBNET);
    delay(100);
    WiFi.softAP(apSsid.c_str());
    delay(150);

    cachedNetworksHtml =
        "<div class='net-item' style='color:#a6adc8;cursor:default;'>Scanning in progress... "
        "Please wait.</div>";
    WiFi.scanNetworks(true, false, false, 150);

    dnsServer = new DNSServer();
    dnsServer->setErrorReplyCode(DNSReplyCode::NoError);
    dnsServer->start(DNS_PORT, "*", AP_IP);

    webServer = new WebServer(HTTP_PORT);
    startMdns();

    webServer->on("/", HTTP_GET, [this]() { handlePortalRoot(); });
    webServer->on("/scan", HTTP_GET, [this]() {
      touchActivity();
      hasScanResults = false;
      WiFi.scanNetworks(true, false, false, 150);
      String html = FPSTR(WIFI_SCANNING_HTML);
      webServer->send(200, "text/html", html);
    });
    webServer->on("/save", HTTP_POST, [this]() { handlePortalSave(); });
    registerOtaRoutes();
    webServer->onNotFound([this]() {
      touchActivity();
      webServer->sendHeader("Location", "http://192.168.4.1/", true);
      webServer->send(302, "text/plain", "");
    });
    webServer->begin();

    Serial.println("[WiFi] AP Mode Web Server and DNS Server started");
  }

  void startStaWebServer() {
    stopServers();
    touchActivity();
    webServer = new WebServer(HTTP_PORT);
    startMdns();

    webServer->on("/", HTTP_GET, [this]() { handleDashboard(); });
    webServer->on("/remote", HTTP_GET, [this]() { handleRemotePage(); });
    webServer->on("/integrations", HTTP_GET, [this]() { handleIntegrationsPage(); });
    webServer->on("/wifi", HTTP_GET, [this]() { handleWifiSettings(); });
    webServer->on("/wifi/save", HTTP_POST, [this]() { handleWifiSettingsSave(); });
    webServer->on("/api/status", HTTP_GET, [this]() { handleApiStatus(); });
    webServer->on("/api/devices", HTTP_GET, [this]() { handleApiDevices(); });
    webServer->on("/api/send", HTTP_POST, [this]() { handleApiSend(); });
    webServer->on("/api/type", HTTP_POST, [this]() { handleApiType(); });
    webServer->on("/api/stt-config", HTTP_POST, [this]() { handleApiSttConfig(); });
    webServer->on("/api/ha-config", HTTP_POST, [this]() { handleApiHaConfig(); });
    registerConfigRoutes();

    webServer->on("/reboot_ap", HTTP_GET, [this]() {
      touchActivity();
      webServer->sendHeader("Location", "/", true);
      webServer->send(302, "text/plain", "");
    });
    webServer->on("/reboot_ap", HTTP_POST, [this]() {
      touchActivity();
      setForceApFlag(true);
      sendActionResult(
          "#cba6f7", "Rebooting to AP Setup Mode",
          "The device is restarting in Access Point setup mode without erasing stored settings.");
      delay(1000);
      ESP.restart();
    });

    webServer->on("/reset", HTTP_GET, [this]() {
      touchActivity();
      webServer->sendHeader("Location", "/", true);
      webServer->send(302, "text/plain", "");
    });
    webServer->on("/reset", HTTP_POST, [this]() {
      touchActivity();
      sendActionResult(
          "#f38ba8", "Wi-Fi Credentials Cleared",
          "Saved Wi-Fi credentials have been erased. The device is restarting in AP setup mode.");
      delay(500);
      clearCredentialsPrefs(true);
      WiFi.disconnect(true, true);
      delay(500);
      ESP.restart();
    });

    registerOtaRoutes();
    webServer->begin();
    Serial.println("[WiFi] STA Web Server started");
  }

  void stopWifi() {
    otaInProgress = false;
    pendingStaConnect = false;
    lastDisconnectReason = 0;
    resetConfigUploadState();
    sendQueue.clear();
    clearPendingManual();
    stopServers();
    manualApMode = false;
    improvJustConnected = false;
    WiFi.softAPdisconnect(true);
    WiFi.disconnect(true, false);
    WiFi.mode(WIFI_OFF);
    state = WifiState::IDLE;
    Serial.println("[WiFi] Radio turned off");
  }

  void forgetCredentials() {
    clearCredentialsPrefs(false);
    stopWifi();
    Serial.println("[WiFi] Credentials erased");
  }
};

WifiManager::Impl* WifiManager::Impl::active = nullptr;

WifiManager::WifiManager() : impl_(new Impl()) {}

WifiManager::~WifiManager() {
  if (impl_ != nullptr) {
    if (impl_->discEventId != 0) {
      WiFi.removeEvent(impl_->discEventId);
      impl_->discEventId = 0;
    }
    if (impl_->gotIpEventId != 0) {
      WiFi.removeEvent(impl_->gotIpEventId);
      impl_->gotIpEventId = 0;
    }
    impl_->stopServers();
    delete impl_->improv;
    impl_->improv = nullptr;
    if (Impl::active == impl_) {
      Impl::active = nullptr;
    }
    delete impl_;
    impl_ = nullptr;
  }
}

void WifiManager::begin(const char* configSourceLabel) {
  impl_->configSource = configSourceLabel != nullptr ? configSourceLabel : "";
  impl_->apSsid = computeApSsid();
  impl_->loadPrefs();
  impl_->initImprov();
  Impl::active = impl_;

  if (impl_->discEventId == 0) {
    impl_->discEventId = WiFi.onEvent(
        WiFiEventFuncCb([](arduino_event_id_t, arduino_event_info_t info) {
          if (Impl::active == nullptr) {
            return;
          }
          const uint8_t reason = info.wifi_sta_disconnected.reason;
          if (reason != 8) {  // WIFI_REASON_ASSOC_LEAVE
            Impl::active->lastDisconnectReason = reason;
          }
        }),
        ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  }
  if (impl_->gotIpEventId == 0) {
    impl_->gotIpEventId = WiFi.onEvent(
        WiFiEventFuncCb([](arduino_event_id_t, arduino_event_info_t) {
          if (Impl::active == nullptr) {
            return;
          }
          Impl::active->lastDisconnectReason = 0;
        }),
        ARDUINO_EVENT_WIFI_STA_GOT_IP);
  }

  if (impl_->consumeForceApFlag()) {
    Serial.println("[WiFi] Forced AP mode requested. Launching setup portal...");
    impl_->startAPMode(true);
    return;
  }

  if (impl_->ssid.length() > 0) {
    impl_->connectSTA();
  } else {
    WiFi.mode(WIFI_OFF);
    impl_->state = WifiState::IDLE;
    Serial.println("[WiFi] No credentials saved. Radio idle (open Wi-Fi screen to launch AP).");
  }
}

void WifiManager::feedImprovByte(uint8_t byte) {
  if (impl_->improv == nullptr) {
    return;
  }
  impl_->improvStream.pushRx(byte);
  impl_->improv->handleSerial();
}

void WifiManager::update() {
  if (impl_->pendingStaConnect) {
    if (impl_->dnsServer != nullptr) {
      impl_->dnsServer->processNextRequest();
    }
    if (impl_->webServer != nullptr) {
      impl_->webServer->handleClient();
    }
    if (static_cast<int32_t>(millis() - impl_->staConnectAtMs) >= 0) {
      impl_->pendingStaConnect = false;
      impl_->manualApMode = false;
      impl_->connectSTA();
    }
    return;
  }

  while (impl_->improv != nullptr && impl_->improvStream.available() > 0) {
    impl_->improv->handleSerial();
  }

  if (impl_->improvJustConnected) {
    impl_->improvJustConnected = false;
    impl_->stopServers();
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    impl_->state = WifiState::CONNECTED;
    impl_->hasConnectedOnce = true;
    impl_->touchActivity();
    impl_->startStaWebServer();
    Serial.printf("[WiFi] Improv connected! IP: %s\n", WiFi.localIP().toString().c_str());
    return;
  }

  const wl_status_t status = WiFi.status();
  const uint32_t now = millis();

  if (!impl_->otaInProgress && !impl_->configUploadInProgress && !impl_->pendingManualConnect &&
      !impl_->pendingStaConnect &&
      (impl_->state == WifiState::CONNECTED || impl_->state == WifiState::AP_MODE ||
       impl_->state == WifiState::DISCONNECTED) &&
      isIdleTimeoutExpired(now, impl_->lastActivityMs, impl_->idleTimeoutSec)) {
    Serial.println("[WiFi] Idle timeout reached; turning radio off");
    impl_->stopWifi();
    return;
  }

  switch (impl_->state) {
    case WifiState::IDLE:
      break;

    case WifiState::DISCONNECTED:
      if (status == WL_CONNECTED) {
        impl_->state = WifiState::CONNECTED;
        impl_->hasConnectedOnce = true;
        Serial.printf("[WiFi] Reconnected! IP: %s\n", WiFi.localIP().toString().c_str());
        impl_->startStaWebServer();
      } else if (impl_->ssid.length() > 0 &&
                 now - impl_->lastReconnectAttempt >= WIFI_RECONNECT_INTERVAL_MS) {
        impl_->lastReconnectAttempt = now;
        Serial.println("[WiFi] Reconnecting...");
        impl_->connectSTA();
      }
      break;

    case WifiState::CONNECTING: {
      const uint32_t timeoutMs = impl_->pendingManualConnect ? WIFI_MANUAL_CONNECT_TIMEOUT_MS
                                                             : WIFI_CONNECT_TIMEOUT_MS;
      if (status == WL_CONNECTED) {
        if (impl_->pendingManualConnect) {
          impl_->saveCredentials(impl_->pendingSsid, impl_->pendingPassword, impl_->hostname, true);
          impl_->clearPendingManual();
        }
        impl_->state = WifiState::CONNECTED;
        impl_->hasConnectedOnce = true;
        Serial.printf("[WiFi] Connected! IP: %s\n", WiFi.localIP().toString().c_str());
        impl_->startStaWebServer();
      } else if (now - impl_->connectionStartTime >= timeoutMs) {
        if (impl_->pendingManualConnect) {
          Serial.printf("[WiFi] Manual connection attempt timed out (reason=%u)\n",
                        static_cast<unsigned>(impl_->lastDisconnectReason));
          impl_->clearPendingManual();
          WiFi.disconnect(true, false);
        } else {
          Serial.printf("[WiFi] Connection attempt timed out (reason=%u). Retrying later...\n",
                        static_cast<unsigned>(impl_->lastDisconnectReason));
        }
        impl_->state = WifiState::DISCONNECTED;
        impl_->lastReconnectAttempt = now;
      }
      break;
    }

    case WifiState::CONNECTED:
      if (status != WL_CONNECTED) {
        Serial.printf("[WiFi] Connection lost (reason=%u)\n",
                      static_cast<unsigned>(impl_->lastDisconnectReason));
        impl_->stopServers();
        impl_->state = WifiState::DISCONNECTED;
        impl_->lastReconnectAttempt = now;
      } else if (impl_->webServer != nullptr) {
        impl_->webServer->handleClient();
      }
      break;

    case WifiState::AP_MODE:
      if (!impl_->manualApMode && impl_->ssid.length() > 0 &&
          now - impl_->lastReconnectAttempt >= WIFI_AP_BG_RECONNECT_MS) {
        impl_->lastReconnectAttempt = now;
        Serial.println("[WiFi] Background STA reconnect attempt from AP mode...");
        WiFi.setHostname(impl_->hostname.c_str());
        WiFi.begin(impl_->ssid.c_str(), impl_->password.c_str());
      }

      if (!impl_->manualApMode && status == WL_CONNECTED) {
        Serial.println("[WiFi] Background STA connected. Leaving AP mode...");
        impl_->stopServers();
        WiFi.softAPdisconnect(true);
        WiFi.mode(WIFI_STA);
        WiFi.setAutoReconnect(true);
        impl_->state = WifiState::CONNECTED;
        impl_->hasConnectedOnce = true;
        impl_->startStaWebServer();
        Serial.printf("[WiFi] Connected! IP: %s\n", WiFi.localIP().toString().c_str());
      } else {
        if (impl_->dnsServer != nullptr) {
          impl_->dnsServer->processNextRequest();
        }
        if (impl_->webServer != nullptr) {
          impl_->webServer->handleClient();
        }
      }
      break;
  }
}

void WifiManager::setAppHooks(const WifiAppHooks& hooks) {
  impl_->appHooks = hooks;
}

void WifiManager::setConfigSource(const char* configSourceLabel) {
  impl_->configSource = configSourceLabel != nullptr ? configSourceLabel : "";
}

bool WifiManager::popQueuedCommand(RemoteSendRequest* out) {
  return impl_->sendQueue.pop(out);
}

void WifiManager::startAPMode(bool manual) {
  impl_->startAPMode(manual);
}

void WifiManager::reconnect() {
  if (impl_->ssid.length() == 0) {
    return;
  }
  impl_->manualApMode = false;
  impl_->connectSTA();
}

void WifiManager::connectManual(const char* newSsid, const char* newPass) {
  if (newSsid == nullptr || newSsid[0] == '\0') {
    return;
  }
  impl_->stopServers();
  impl_->manualApMode = false;
  impl_->improvJustConnected = false;
  impl_->pendingStaConnect = false;
  impl_->pendingManualConnect = true;
  impl_->pendingSsid = newSsid;
  impl_->pendingPassword = newPass != nullptr ? newPass : "";
  impl_->lastDisconnectReason = 0;

  impl_->prepareStaRadio(false);
  impl_->beginStaWith(impl_->pendingSsid, impl_->pendingPassword);

  impl_->state = WifiState::CONNECTING;
  impl_->connectionStartTime = millis();
  impl_->touchActivity();
  Serial.printf("[WiFi] Manual connecting to %s...\n", impl_->pendingSsid.c_str());
}

void WifiManager::cancelManualConnect() {
  if (!impl_->pendingManualConnect) {
    return;
  }
  impl_->stopWifi();
}

void WifiManager::getSavedCredentials(std::string& ssidOut, std::string& passOut) const {
  ssidOut = impl_->ssid.c_str();
  passOut = impl_->password.c_str();
}

void WifiManager::stopWifi() {
  impl_->stopWifi();
}

void WifiManager::forgetCredentials() {
  impl_->forgetCredentials();
}

void WifiManager::setIdleTimeoutSec(uint16_t seconds) {
  impl_->idleTimeoutSec = sanitizeWifiTimeout(seconds);
  impl_->touchActivity();
}

uint16_t WifiManager::getIdleTimeoutSec() const {
  return impl_->idleTimeoutSec;
}

void WifiManager::touchActivity() {
  impl_->touchActivity();
}

WifiState WifiManager::getState() const {
  return impl_->state;
}

WifiSnapshot WifiManager::getSnapshot() const {
  WifiSnapshot snap;
  snap.state = impl_->state;
  snap.apSsid = impl_->apSsid.c_str();
  snap.hostname = impl_->hostname.c_str();
  snap.hasCredentials = impl_->ssid.length() > 0;
  snap.lastError = formatWifiDisconnectReason(impl_->lastDisconnectReason);

  if (impl_->state == WifiState::CONNECTED) {
    snap.ssid = WiFi.SSID().c_str();
    snap.ip = WiFi.localIP().toString().c_str();
    snap.rssi = static_cast<int8_t>(WiFi.RSSI());
  } else if (impl_->state == WifiState::AP_MODE) {
    snap.ssid = impl_->ssid.c_str();
    snap.ip = AP_IP.toString().c_str();
  } else {
    snap.ssid = impl_->ssid.c_str();
    snap.ip = "0.0.0.0";
  }

  return snap;
}

bool WifiManager::isActiveServer() const {
  return impl_->state == WifiState::CONNECTED || impl_->state == WifiState::AP_MODE;
}
