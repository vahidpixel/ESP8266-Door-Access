
/* main.cpp
   ESP8266 + RC522 RFID system + RX22 RF receiver (433MHz remote)
   LittleFS: config.json, cards.json, logs.json, remotes.json
   - endpoints: /api/cards, /api/cards/delete, /api/start_add, /api/cancel_add, /api/logs
   - /api/remotes, /api/remotes/delete, /api/start_remote_learn, /api/cancel_remote_learn
   - /login (JSON), /unlock (POST)
   - LED + relay + optional buzzer + button long-press
   - RC522 reader + RX22 RF receiver on D1
*/

#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <ESP8266mDNS.h>
#include <LittleFS.h>
#include <ArduinoJson.h>
#include <SPI.h>
#include <FS.h>
#include <MFRC522.h>
#include <RCSwitch.h>
#include <vector>
#include <time.h>
#include <coredecls.h> // for settimeofday_cb

ESP8266WebServer server(80);


// ---------------- PIN CONFIG ----------------
#define PIN_SDA    D0  
 // RC522 SDA (SS)
#define PIN_RST    D8  // RC522 RST (changed from D1 to D8 as requested)
#define PIN_MOSI   D7
#define PIN_MISO   D6
#define PIN_SCK    D5

#define LED_GREEN  -1
#define LED_RED    -1

#define RELAY_PIN  D2
#define BUTTON_PIN A0
#define RF_RX_PIN  D1  // RX22 RF receiver DATA pin

#define MAX_LOGS 10
// optional buzzer pin: set to -1 if unused
const int BUZZER_PIN = D4;
int logCount = 0;

// Relay timing (milliseconds) - کاهش یافته برای سرعت بیشتر
const unsigned long RELAY_DURATION = 800; // 800ms کافی برای قفل برقی (قبلاً 1500ms بود)

// If PCB uses A0 for a button, read it via analogRead and compare to this threshold.
const int BUTTON_THRESHOLD = 120; // 0..1023

MFRC522 mfrc(PIN_SDA, PIN_RST);
RCSwitch rfReceiver = RCSwitch();

// ---------------- Sector Authentication Security ----------------
// کلید مخفی برای Sector 1 (فقط در ESP ذخیره می‌شود - هرگز به کلاینت ارسال نشود!)
// این کلید را می‌توانید تغییر دهید - باید 6 بایت باشد
MFRC522::MIFARE_Key sectorKey;
const byte SECTOR_NUM = 1;      // استفاده از Sector 1
const byte BLOCK_NUM = 4;       // Block 4 (اولین block در Sector 1)
const byte CHALLENGE_SIZE = 16; // 16 بایت Challenge

// مقداردهی اولیه کلید مخفی
void initSectorKey() {
  sectorKey.keyByte[0] = 0xA7;
  sectorKey.keyByte[1] = 0x3B;
  sectorKey.keyByte[2] = 0x9F;
  sectorKey.keyByte[3] = 0x2E;
  sectorKey.keyByte[4] = 0xD4;
  sectorKey.keyByte[5] = 0x51;
}

// ---------------- Paths & state ----------------
const char* CONFIG_PATH = "/config.json";
const char* CARDS_PATH  = "/cards.json";
const char* LOGS_PATH   = "/logs.json";
const char* REMOTES_PATH = "/remotes.json";

String adminUser = "admin";
String adminPass = "1234";

// WiFi state machine (single-mode: AP only or STA only)
enum WifiState {
  STATE_AP_ONLY,
  STATE_STA_CONNECTING,
  STATE_STA_ONLY
};

WifiState wifiState = STATE_AP_ONLY;
bool staEnabled = false;           // persisted flag: user explicitly enabled STA
unsigned long staConnectStart = 0; // connection timer
const unsigned long STA_CONNECT_TIMEOUT_MS = 30000UL; // 30s

// simple server-side session (support up to 3 concurrent sessions for multiple tabs/devices)
const int MAX_SESSIONS = 3;
struct UserSession {
  String token;
  unsigned long expireMillis;
};
UserSession sessions[MAX_SESSIONS];
const unsigned long SESSION_TIMEOUT_MS = 5UL * 60UL * 1000UL; // 5 minutes

// Panel password recovery / factory reset state
bool awaitingPanelRecovery = false;
unsigned long panelRecoveryRequestedMillis = 0;
String panelRecoveryToken = "";
unsigned long panelRecoveryTokenExpireMillis = 0;
const unsigned long PANEL_RECOVERY_WINDOW_MS = 60UL * 1000UL; // 60s window to press button after requesting via web
const unsigned long PANEL_RECOVERY_HOLD_MS = 10UL * 1000UL; // 10s hold for panel password recovery
const unsigned long FACTORY_RESET_HOLD_MS = 30UL * 1000UL; // 30s hold for full factory reset

String generateSimpleToken() {
  String t = String(millis()) + "_" + String(random(1000000, 9999999));
  return t;
}

// read a cookie value from the Cookie header
String getCookie(const String &name) {
  String c = server.header("Cookie");
  if (c.length() == 0) return String();
  int idx = c.indexOf(name + "=");
  if (idx == -1) return String();
  int start = idx + name.length() + 1;
  int end = c.indexOf(';', start);
  if (end == -1) end = c.length();
  return c.substring(start, end);
}

// validate current session token (sliding expiration, supports multiple sessions)
bool validateSession() {
  // Accept either cookie or X-Session header or query param
  String tok = getCookie("session");
  if (tok.length() == 0) {
    tok = server.header("X-Session");
    if (tok.length() == 0) {
      tok = server.hasArg("session") ? server.arg("session") : String();
    }
  }
  
  if (tok.length() == 0) {
    Serial.println("[SESSION] no token provided");
    return false;
  }
  
  // Check if token exists in any session slot
  unsigned long now = millis();
  for (int i = 0; i < MAX_SESSIONS; i++) {
    if (sessions[i].token.length() > 0 && sessions[i].token.equals(tok)) {
      // Fixed: Safe timeout check that handles millis() overflow
      unsigned long elapsed = now - (sessions[i].expireMillis - SESSION_TIMEOUT_MS);
      if (elapsed >= SESSION_TIMEOUT_MS) {
        Serial.println("[SESSION] token expired, slot=" + String(i));
        sessions[i].token = "";
        return false;
      }
      // extend sliding expiry
      sessions[i].expireMillis = now + SESSION_TIMEOUT_MS;
      return true;
    }
  }
  
  Serial.println("[SESSION] token not found in active sessions");
  return false;
}

struct Config {
  String ssid;
  String pass;
  bool hidden;
  String motherUID;
  String staSsid; // home network to connect as STA
  String staPass;
  bool apAlwaysOn;
  bool disableApAfterSta;
  bool staEnabled; // user explicitly enabled STA-only mode
} cfg;


bool addingMode = false;
String addingName = "";
// support multiple master (mother) cards
std::vector<String> masterUIDs;  // list of master UIDs
unsigned long addingStartMillis = 0;
bool addingByMaster = false;
unsigned long masterBuzzLastToggle = 0;
bool masterBuzzState = false;
const unsigned long ADD_TIMEOUT = 30000;
bool vacationMode = false;
// master-add mode (triggered from web UI): next scanned card becomes a master
bool masterAddingMode = false;
unsigned long masterAddingStartMillis = 0;
const unsigned long MASTER_ADD_TIMEOUT = 30000;
// delete-by-master flow
bool awaitingDeleteByMaster = false; // web requested: wait for master to arm delete
bool masterDeleteMode = false; // legacy flag (not used as primary)
unsigned long masterDeleteStartMillis = 0;
const unsigned long MASTER_DELETE_TIMEOUT = 30000;
// master target armed state: after scanning master we wait for a target card
bool masterTargetArmed = false;
unsigned long masterTargetStartMillis = 0;
unsigned long masterMelodyLastToggle = 0;
int masterMelodyPos = 0;
const unsigned long MASTER_MELODY_PATTERN[] = {200, 100, 200, 1000}; // ON,OFF,ON,PAUSE
const int MASTER_MELODY_LEN = 4;
bool masterMelodyState = false; // current on/off for 500ms toggle

// RF remote learning mode
bool remoteLearnMode = false;
unsigned long remoteLearnStartMillis = 0;
const unsigned long REMOTE_LEARN_TIMEOUT = 30000;
std::vector<unsigned long> knownRemoteCodes; // list of learned RF codes

// ---------------- Time sync (NTP only - no AP mode time) ----------------
// Time is ONLY available in STA mode via NTP.
// In AP mode, there is NO time - getTime() returns 0.

// NTP sync for STA mode
bool ntpSynced = false;
unsigned long lastNtpSync = 0;
const unsigned long NTP_SYNC_INTERVAL = 3600000UL; // هر 1 ساعت یکبار sync
const char* ntpServer1 = "pool.ntp.org";
const char* ntpServer2 = "time.nist.gov";
const char* ntpServer3 = "ir.pool.ntp.org"; // سرور ایران

// Fixed: Safe timeout checker that handles millis() overflow correctly
// Returns true if 'duration' milliseconds have passed since 'startMillis'
inline bool isTimeout(unsigned long startMillis, unsigned long duration) {
  return (millis() - startMillis) >= duration;
}

// Forward declarations
String formatTimestamp(unsigned long epochSeconds);

struct LogItem {
  String name;
  String date;
  String time;
};
LogItem logs[MAX_LOGS];
// NTP time sync callback (called when NTP gets time)
void ntpCallback() {
  ntpSynced = true;
  time_t now = time(nullptr);
  Serial.print("[NTP] Time synced: ");
  Serial.println(formatTimestamp((unsigned long)now));
}

// Initialize NTP (only in STA mode) - Non-blocking!
void initNTP() {
  if (WiFi.status() != WL_CONNECTED) return;
  
  Serial.println("[NTP] Configuring NTP servers (non-blocking)...");
  configTime(0, 0, ntpServer1, ntpServer2, ntpServer3); // UTC timezone
  
  // Set callback for when time is synced
  settimeofday_cb(ntpCallback);
  
  // Don't wait! Let it sync in background via updateNTP()
  Serial.println("[NTP] NTP will sync in background");
  lastNtpSync = millis();
}

// Periodic NTP sync check (call in loop when STA connected)
void updateNTP() {
  if (WiFi.status() != WL_CONNECTED) return;
  
  // Re-sync every hour or if not yet synced
  if (!ntpSynced || isTimeout(lastNtpSync, NTP_SYNC_INTERVAL)) {
    time_t now = time(nullptr);
    if (now >= 1000000000) {
      ntpSynced = true;
      lastNtpSync = millis();
      Serial.print("[NTP] Time updated: ");
      Serial.println(formatTimestamp((unsigned long)now));
    }
  }
}

// Get current epoch seconds (NTP only - returns 0 in AP mode)
// Time is ONLY available in STA mode when NTP has synced.
unsigned long getTime() {
  // Only in STA mode with NTP sync
  if (ntpSynced && WiFi.status() == WL_CONNECTED) {
    time_t now = time(nullptr);
    if (now >= 1000000000) {
      return (unsigned long)now;
    }
  }
  
  // No time available in AP mode
  return 0;
}

// format epoch seconds -> "YYYY/MM/DD HH:MM:SS" (applies Iran offset +3:30 for display)
String formatTimestamp(unsigned long epochSeconds) {
  // apply iran offset (3h30m)
  const long iranOffset = 3 * 3600 + 30 * 60;
  time_t t = (time_t)(epochSeconds + iranOffset);
  struct tm tm;
#if defined(ARDUINO) && defined(ESP8266)
  gmtime_r(&t, &tm); // convert to broken-down time (we added offset already)
#else
  tm = *gmtime(&t);
#endif

  char buf[32];
  snprintf(buf, sizeof(buf), "%04d/%02d/%02d %02d:%02d:%02d",
           tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
           tm.tm_hour, tm.tm_min, tm.tm_sec);
  return String(buf);
}

// ---------------- Helpers ----------------
String uidToString(MFRC522::Uid uid) {
  String s = "";
  for (byte i = 0; i < uid.size; i++) {
    if (uid.uidByte[i] < 0x10) s += "0";
    s += String(uid.uidByte[i], HEX);
  }
  s.toUpperCase();
  return s;
}

// ---------------- Sector Authentication Functions ----------------

// تولید Challenge رندم 16 بایتی
void generateChallenge(byte* challenge) {
  for (int i = 0; i < CHALLENGE_SIZE; i++) {
    challenge[i] = random(0, 256);
  }
}

// نوشتن Challenge در Sector 1 Block 4 کارت
bool writeChallenge(byte* challenge) {
  MFRC522::StatusCode status;
  
  // Authenticate با کلید مخفی
  status = mfrc.PCD_Authenticate(
    MFRC522::PICC_CMD_MF_AUTH_KEY_A,
    BLOCK_NUM,
    &sectorKey,
    &(mfrc.uid)
  );
  
  if (status != MFRC522::STATUS_OK) {
    Serial.print("❌ [SECTOR AUTH] Authenticate failed: ");
    Serial.println(mfrc.GetStatusCodeName(status));
    return false;
  }
  
  // نوشتن 16 بایت Challenge
  status = mfrc.MIFARE_Write(BLOCK_NUM, challenge, 16);
  if (status != MFRC522::STATUS_OK) {
    Serial.print("❌ [SECTOR AUTH] Write failed: ");
    Serial.println(mfrc.GetStatusCodeName(status));
    return false;
  }
  
  Serial.println("✅ [SECTOR AUTH] Challenge written to card");
  return true;
}

// خواندن Challenge از Sector 1 Block 4 کارت
bool readChallenge(byte* challenge) {
  MFRC522::StatusCode status;
  
  // Authenticate با کلید مخفی
  status = mfrc.PCD_Authenticate(
    MFRC522::PICC_CMD_MF_AUTH_KEY_A,
    BLOCK_NUM,
    &sectorKey,
    &(mfrc.uid)
  );
  
  if (status != MFRC522::STATUS_OK) {
    Serial.print("❌ [SECTOR AUTH] Authenticate failed: ");
    Serial.println(mfrc.GetStatusCodeName(status));
    return false;
  }
  
  // خواندن 16 بایت
  byte buffer[18];
  byte size = sizeof(buffer);
  status = mfrc.MIFARE_Read(BLOCK_NUM, buffer, &size);
  
  if (status != MFRC522::STATUS_OK) {
    Serial.print("❌ [SECTOR AUTH] Read failed: ");
    Serial.println(mfrc.GetStatusCodeName(status));
    return false;
  }
  
  // کپی کردن 16 بایت اول (بقیه CRC است)
  memcpy(challenge, buffer, CHALLENGE_SIZE);
  Serial.println("✅ [SECTOR AUTH] Challenge read from card");
  return true;
}

// مقایسه دو Challenge
bool compareChallenges(byte* c1, byte* c2) {
  return (memcmp(c1, c2, CHALLENGE_SIZE) == 0);
}

// تبدیل Challenge به رشته Hex برای debug
String challengeToString(byte* challenge) {
  String s = "";
  for (int i = 0; i < CHALLENGE_SIZE; i++) {
    if (challenge[i] < 0x10) s += "0";
    s += String(challenge[i], HEX);
  }
  s.toUpperCase();
  return s;
}

// ---------------- End Sector Authentication ----------------

String contentType(String filename) {
  if (filename.endsWith(".htm")) return "text/html";
  else if (filename.endsWith(".html")) return "text/html";
  else if (filename.endsWith(".css")) return "text/css";
  else if (filename.endsWith(".js")) return "application/javascript";
  else if (filename.endsWith(".json")) return "application/json";
  else if (filename.endsWith(".png")) return "image/png";
  else if (filename.endsWith(".jpg")) return "image/jpeg";
  else if (filename.endsWith(".gif")) return "image/gif";
  else if (filename.endsWith(".ico")) return "image/x-icon";
  else if (filename.endsWith(".woff2")) return "font/woff2";
  return "text/plain";
}

// ---------------- RF Remote helpers ----------------
// load known remote codes from /remotes.json (array of objects: [{code, name}, ...])
void loadRemoteCodes() {
  knownRemoteCodes.clear();
  if (!LittleFS.exists(REMOTES_PATH)) return;
  File f = LittleFS.open(REMOTES_PATH, "r");
  if (!f) return;
  DynamicJsonDocument doc(2048);
  DeserializationError err = deserializeJson(doc, f);
  f.close();
  if (err || !doc.is<JsonArray>()) return;
  for (JsonObject obj : doc.as<JsonArray>()) {
    unsigned long code = obj["code"] | 0UL;
    if (code > 0) knownRemoteCodes.push_back(code);
  }
  Serial.print("[RF] Loaded ");
  Serial.print(knownRemoteCodes.size());
  Serial.println(" remote codes");
}

// save remote codes to /remotes.json
bool saveRemoteCodes() {
  DynamicJsonDocument doc(2048);
  JsonArray arr = doc.to<JsonArray>();
  // read existing to preserve names
  if (LittleFS.exists(REMOTES_PATH)) {
    File fr = LittleFS.open(REMOTES_PATH, "r");
    if (fr) {
      DynamicJsonDocument old(2048);
      deserializeJson(old, fr);
      fr.close();
      if (old.is<JsonArray>()) {
        for (JsonObject o : old.as<JsonArray>()) arr.add(o);
      }
    }
  }
  File f = LittleFS.open(REMOTES_PATH, "w");
  if (!f) return false;
  serializeJson(arr, f);
  f.close();
  return true;
}

// add a new remote code with auto name
bool addRemoteCode(unsigned long code, const String &name) {
  // check if exists
  for (auto c : knownRemoteCodes) if (c == code) return false;
  knownRemoteCodes.push_back(code);

  // read existing json, add new entry, save
  DynamicJsonDocument doc(2048);
  if (LittleFS.exists(REMOTES_PATH)) {
    File fr = LittleFS.open(REMOTES_PATH, "r");
    if (fr) { deserializeJson(doc, fr); fr.close(); }
  }
  if (!doc.is<JsonArray>()) doc.to<JsonArray>();
  JsonArray arr = doc.as<JsonArray>();
  JsonObject obj = arr.createNestedObject();
  obj["code"] = (unsigned long)code;
  obj["name"] = name;
  File f = LittleFS.open(REMOTES_PATH, "w");
  if (!f) return false;
  serializeJson(arr, f);
  f.close();
  return true;
}

// remove remote code
bool removeRemoteCode(unsigned long code) {
  bool removed = false;
  for (auto it = knownRemoteCodes.begin(); it != knownRemoteCodes.end(); ++it) {
    if (*it == code) { knownRemoteCodes.erase(it); removed = true; break; }
  }
  if (!removed) return false;

  // rewrite json without this code
  DynamicJsonDocument doc(2048);
  if (LittleFS.exists(REMOTES_PATH)) {
    File fr = LittleFS.open(REMOTES_PATH, "r");
    if (fr) { deserializeJson(doc, fr); fr.close(); }
  }
  if (doc.is<JsonArray>()) {
    JsonArray arr = doc.as<JsonArray>();
    for (JsonArray::iterator it = arr.begin(); it != arr.end(); ++it) {
      JsonObject o = it->as<JsonObject>();
      unsigned long c = o["code"] | 0UL;
      if (c == code) { arr.remove(it); break; }
    }
    File fw = LittleFS.open(REMOTES_PATH, "w");
    if (fw) { serializeJson(arr, fw); fw.close(); }
  }
  return true;
}

// check if code is known
bool isKnownRemote(unsigned long code) {
  for (auto c : knownRemoteCodes) if (c == code) return true;
  return false;
}

// get remote name by code from remotes.json
String getRemoteNameByCode(unsigned long code) {
  if (!LittleFS.exists(REMOTES_PATH)) return "REMOTE_" + String(code);
  File f = LittleFS.open(REMOTES_PATH, "r");
  if (!f) return "REMOTE_" + String(code);
  DynamicJsonDocument doc(2048);
  DeserializationError err = deserializeJson(doc, f);
  f.close();
  if (err || !doc.is<JsonArray>()) return "REMOTE_" + String(code);
  
  for (JsonObject obj : doc.as<JsonArray>()) {
    unsigned long c = obj["code"] | 0UL;
    if (c == code) {
      String name = obj["name"] | "";
      return name.length() > 0 ? name : ("REMOTE_" + String(code));
    }
  }
  return "REMOTE_" + String(code);
}

// forward declaration
void sanitizeWifiConfig();

// ---------------- WiFi single-mode helpers ----------------
void startApOnly() {
  Serial.println("[WIFI] Switching to AP-only mode");
  ntpSynced = false; // AP mode has no time
  WiFi.softAPdisconnect(true);
  delay(100);
  WiFi.disconnect(true);
  delay(100);
  WiFi.mode(WIFI_AP);
  delay(100);

  sanitizeWifiConfig();
  const int AP_CHANNEL = 6; // fixed channel
  bool apOk = WiFi.softAP(cfg.ssid.c_str(), cfg.pass.c_str(), AP_CHANNEL, /*hidden=*/ false, /*max_connections=*/ 4);
  if (apOk) {
    Serial.printf("[WIFI] AP started ssid=%s passLen=%u channel=%d\n", cfg.ssid.c_str(), cfg.pass.length(), AP_CHANNEL);
    Serial.print("[WIFI] AP IP: "); Serial.println(WiFi.softAPIP());
  } else {
    Serial.println("[WIFI] AP start FAILED");
  }
  wifiState = STATE_AP_ONLY;
}

void startStaOnly() {
  Serial.printf("[WIFI] Switching to STA-only ssid=%s passLen=%u\n", cfg.staSsid.c_str(), cfg.staPass.length());
  ntpSynced = false; // reset until NTP sync occurs after connect
  WiFi.softAPdisconnect(true);
  delay(100);
  WiFi.mode(WIFI_STA);
  delay(100);
  WiFi.begin(cfg.staSsid.c_str(), cfg.staPass.c_str());
  staConnectStart = millis();
  wifiState = STATE_STA_CONNECTING;
}

// ---------------- LittleFS (config/cards/logs) ----------------
String makeApSsid(); // forward declaration

void loadDefaultConfig() {
  cfg.ssid = makeApSsid(); // always generate unique SSID
  cfg.pass = "12345678";
  cfg.hidden = false;
  cfg.motherUID = "";
  adminPass = "1234";
  cfg.staSsid = "";
  cfg.staPass = "";
  cfg.apAlwaysOn = true;
  cfg.disableApAfterSta = false;
  cfg.staEnabled = false;
}

String sanitizeCredential(String s) {
  s.trim();
  s.replace("\r", "");
  s.replace("\n", "");
  return s;
}

bool loadConfig() {
  if (!LittleFS.exists(CONFIG_PATH)) { loadDefaultConfig(); return false; }
  File f = LittleFS.open(CONFIG_PATH, "r");
  if (!f) { loadDefaultConfig(); return false; }
  StaticJsonDocument<512> doc; // увеличено для безопасности
  DeserializationError err = deserializeJson(doc, f);
  f.close();
  if (err) { loadDefaultConfig(); return false; }
  cfg.ssid = sanitizeCredential(String((const char*)(doc["ssid"] | "DOOR")));
  cfg.pass = sanitizeCredential(String((const char*)(doc["pass"] | "12345678")));
  cfg.hidden = doc["hidden"] | false;
  cfg.motherUID = String((const char*)(doc["motherUID"] | ""));
  cfg.staSsid = sanitizeCredential(String((const char*)(doc["staSsid"] | "")));
  cfg.staPass = sanitizeCredential(String((const char*)(doc["staPass"] | "")));
  adminPass = String((const char*)(doc["adminPass"] | "1234"));
  cfg.apAlwaysOn = doc["apAlwaysOn"] | true;
  cfg.disableApAfterSta = doc["disableApAfterSta"] | false;
  cfg.staEnabled = doc["staEnabled"] | false;
  return true;
}

bool saveConfig() {
  StaticJsonDocument<512> doc; // increased buffer size
  doc["ssid"] = cfg.ssid.length() > 0 ? cfg.ssid : makeApSsid(); // safety
  doc["pass"] = cfg.pass;
  doc["hidden"] = cfg.hidden;
  doc["motherUID"] = cfg.motherUID;
  doc["staSsid"] = cfg.staSsid;
  doc["staPass"] = cfg.staPass;
  doc["adminPass"] = adminPass;
  doc["apAlwaysOn"] = cfg.apAlwaysOn;
  doc["disableApAfterSta"] = cfg.disableApAfterSta;
  doc["staEnabled"] = cfg.staEnabled;
  File f = LittleFS.open(CONFIG_PATH, "w");
  if (!f) return false;
  serializeJson(doc, f);
  f.close();
  return true;
}

String makeApSsid() {
  uint8_t mac[6];
  WiFi.softAPmacAddress(mac);
  char buf[32];
  snprintf(buf, sizeof(buf), "DOOR-%02X%02X%02X", mac[3], mac[4], mac[5]);
  return String(buf);
}

void sanitizeWifiConfig() {
  cfg.ssid = sanitizeCredential(cfg.ssid);
  cfg.pass = sanitizeCredential(cfg.pass);
  cfg.staSsid = sanitizeCredential(cfg.staSsid);
  cfg.staPass = sanitizeCredential(cfg.staPass);

  // enforce WPA2 minimum length for AP/STA passwords
  auto enforcePass = [](String &p) {
    if (p.length() < 8) p = "12345678";
  };
  enforcePass(cfg.pass);
  enforcePass(cfg.staPass);

  // if STA SSID is empty, treat STA as disabled
  if (cfg.staSsid.length() == 0) {
    cfg.staEnabled = false;
  }

  // ensure AP SSID always set
  if (cfg.ssid.length() == 0 || cfg.ssid == "DOOR") {
    cfg.ssid = makeApSsid();
  }
}

DynamicJsonDocument readCardsDoc(size_t cap=2048) {
  DynamicJsonDocument doc(cap);
  if (!LittleFS.exists(CARDS_PATH)) {
    doc.to<JsonArray>();
    File f = LittleFS.open(CARDS_PATH, "w");
    serializeJson(doc, f);
    f.close();
    return doc;
  }
  File f = LittleFS.open(CARDS_PATH, "r");
  if (!f) return doc;
  DeserializationError err = deserializeJson(doc, f);
  f.close();
  if (err || !doc.is<JsonArray>()) {
    DynamicJsonDocument empty(256);
    empty.to<JsonArray>();
    File fw = LittleFS.open(CARDS_PATH, "w");
    serializeJson(empty, fw);
    fw.close();
    return readCardsDoc(cap);
  }
  return doc;
}

bool saveCardsDoc(DynamicJsonDocument &doc) {
  File f = LittleFS.open(CARDS_PATH, "w");
  if (!f) return false;
  if (serializeJson(doc, f) == 0) { f.close(); return false; }
  f.close();
  return true;
}

DynamicJsonDocument readLogsDoc(size_t cap=2048) {
  DynamicJsonDocument doc(cap);
  if (!LittleFS.exists(LOGS_PATH)) {
    doc.to<JsonArray>();
    File f = LittleFS.open(LOGS_PATH, "w");
    serializeJson(doc, f);
    f.close();
    return doc;
  }
  File f = LittleFS.open(LOGS_PATH, "r");
  if (!f) return doc;
  DeserializationError err = deserializeJson(doc, f);
  f.close();
  if (err || !doc.is<JsonArray>()) {
    DynamicJsonDocument empty(256);
    empty.to<JsonArray>();
    File fw = LittleFS.open(LOGS_PATH, "w");
    serializeJson(empty, fw);
    fw.close();
    return readLogsDoc(cap);
  }
  return doc;
}

bool saveLogsDoc(DynamicJsonDocument &doc) {
  File f = LittleFS.open(LOGS_PATH, "w");
  if (!f) return false;
  if (serializeJson(doc, f) == 0) { f.close(); return false; }
  f.close();
  return true;
}

// Time GET endpoints removed: in AP mode, no time is available.
// In STA mode, time comes from NTP only. Logs show time via formatTimestamp.
// If you need to read time programmatically, use getTime() internally.

// push log: store epoch seconds (UTC)
void pushLog(const String &uid, const String &name) {
  DynamicJsonDocument doc = readLogsDoc();
  JsonArray arr = doc.as<JsonArray>();
  JsonObject obj = arr.createNestedObject();
  obj["uid"] = uid;
  obj["name"] = name;
  obj["ts"] = getTime(); // epoch seconds (UTC)
  while (arr.size() > 50) arr.remove(0);
  saveLogsDoc(doc);
}

// --- master cards: support multiple master UIDs ---
// load master list from /master.json (array of uids)
void loadMasterCards() {
  masterUIDs.clear();
  if (LittleFS.exists("/master.json")) {
    File file = LittleFS.open("/master.json", "r");
    if (file) {
      DynamicJsonDocument doc(1024);
      DeserializationError err = deserializeJson(doc, file);
      file.close();
      if (!err && doc.is<JsonArray>()) {
        for (JsonVariant v : doc.as<JsonArray>()) {
          const char* s = v.as<const char*>();
          if (s && String(s).length() > 0) masterUIDs.push_back(String(s));
        }
      }
    }
  }

  // Backwards compatibility: if master.json empty but cfg has motherUID, create list
  if (masterUIDs.empty() && cfg.motherUID.length() > 0) {
    masterUIDs.push_back(cfg.motherUID);
    DynamicJsonDocument out(512);
    JsonArray arr = out.to<JsonArray>();
    arr.add(cfg.motherUID);
    File f = LittleFS.open("/master.json", "w");
    if (f) { serializeJson(out, f); f.close(); }
  }

  // If master.json has entries but cfg empty, set cfg.motherUID to first for compatibility
  if (cfg.motherUID.length() == 0 && !masterUIDs.empty()) {
    cfg.motherUID = masterUIDs[0];
    saveConfig();
  }
}

// persist current masterUIDs vector to file
bool saveMasterCards() {
  DynamicJsonDocument out(1024);
  JsonArray arr = out.to<JsonArray>();
  for (auto &s : masterUIDs) arr.add(s);
  File f = LittleFS.open("/master.json", "w");
  if (!f) return false;
  serializeJson(out, f);
  f.close();
  return true;
}

// add a master UID (if not exists)
bool addMasterCard(const String &uid) {
  for (auto &s : masterUIDs) if (s.equalsIgnoreCase(uid)) return false;
  masterUIDs.push_back(uid);
  // ensure cfg.motherUID set for compatibility
  if (cfg.motherUID.length() == 0) { cfg.motherUID = uid; saveConfig(); }
  return saveMasterCards();
}

// remove a master UID (return true if removed)
bool removeMasterCard(const String &uid) {
  bool removed = false;
  for (auto it = masterUIDs.begin(); it != masterUIDs.end(); ++it) {
    if (it->equalsIgnoreCase(uid)) { masterUIDs.erase(it); removed = true; break; }
  }
  if (removed) {
    saveMasterCards();
    // update cfg.motherUID to first master or clear
    if (!masterUIDs.empty()) { cfg.motherUID = masterUIDs[0]; saveConfig(); }
    else { cfg.motherUID = ""; saveConfig(); }
  }
  return removed;
}

// clear all masters
void clearMasterCards() {
  masterUIDs.clear();
  LittleFS.remove("/master.json");
  cfg.motherUID = "";
  saveConfig();
}

// helper: check if uid is a master
bool isMasterUID(const String &uid) {
  if (uid.length() == 0) return false;
  for (auto &s : masterUIDs) if (s.equalsIgnoreCase(uid)) return true;
  if (cfg.motherUID.length() > 0 && uid.equalsIgnoreCase(cfg.motherUID)) return true;
  return false;
}
// ---------------- Extra web handlers ----------------
// toggle vacation mode (requires login)
void handleVacation() {
  if (!validateSession()) { server.send(403, "text/plain", "forbidden"); return; }
  vacationMode = !vacationMode;
  Serial.print("[API] Vacation toggled -> "); Serial.println(vacationMode ? "ON" : "OFF");
  DynamicJsonDocument doc(128);
  doc["vacation"] = vacationMode;
  String json;
  serializeJson(doc, json);
  server.send(200, "application/json", json);
}

// logout (clear specific session or all)
void handleLogout() {
  // Get token from cookie/header/query
  String tok = getCookie("session");
  if (tok.length() == 0) tok = server.header("X-Session");
  if (tok.length() == 0) tok = server.hasArg("session") ? server.arg("session") : String();
  
  // Clear matching session(s)
  for (int i = 0; i < MAX_SESSIONS; i++) {
    if (tok.length() > 0 && sessions[i].token.equals(tok)) {
      sessions[i].token = "";
      Serial.println("[LOGOUT] cleared session slot=" + String(i));
    }
  }
  
  server.sendHeader("Set-Cookie", "session=; Path=/; Max-Age=0");
  server.send(200, "text/plain", "OK");
}

// ---------------- Setup & loop ----------------
void relaySet(bool on)   { digitalWrite(RELAY_PIN, on ? HIGH : LOW); }

void buzz(int ms) {
  if (BUZZER_PIN < 0) return;
  digitalWrite(BUZZER_PIN, HIGH);
  delay(ms);
  digitalWrite(BUZZER_PIN, LOW);
}

void ledGreenOn(bool on) { if (LED_GREEN >= 0) digitalWrite(LED_GREEN, on ? HIGH : LOW); }
void ledRedOn(bool on)   { if (LED_RED >= 0) digitalWrite(LED_RED, on ? HIGH : LOW); }

void addLog(String name, String date, String time) {
  // Ø¬Ø§Ø¨Ø¬Ø§ÛÛ Ø¨Ø±Ø§Û ÙÚ¯Ù Ø¯Ø§Ø´ØªÙ 10 Ø±Ú©ÙØ±Ø¯ Ø¢Ø®Ø±
  for (int i = MAX_LOGS - 1; i > 0; i--) {
    logs[i] = logs[i - 1];
  }
  logs[0] = { name, date, time };
  if (logCount < MAX_LOGS) logCount++;

  // Ø°Ø®ÛØ±Ù Ø¯Ø± ÙØ§ÛÙ JSON
  DynamicJsonDocument doc(1024);
  JsonArray arr = doc.to<JsonArray>();
  for (int i = 0; i < logCount; i++) {
    JsonObject obj = arr.createNestedObject();
    obj["name"] = logs[i].name;
    obj["date"] = logs[i].date;
    obj["time"] = logs[i].time;
  }
  File f = LittleFS.open("/logs.json", "w");
  serializeJson(doc, f);
  f.close();
}

void blinkGreen(int msInterval, int times) {
  for (int i=0;i<times;i++){ ledGreenOn(true); delay(msInterval); ledGreenOn(false); delay(msInterval); }
}
void blinkRed(int msInterval, int times) {
  for (int i=0;i<times;i++){ ledRedOn(true); delay(msInterval); ledRedOn(false); delay(msInterval); }
}

// ---------------- Card store helpers ----------------
String findCardNameByUid(const String &uid) {
  DynamicJsonDocument doc = readCardsDoc();
  JsonArray arr = doc.as<JsonArray>();
  for (JsonObject obj : arr) {
    const char* u = obj["uid"];
    if (u && uid.equalsIgnoreCase(String(u))) {
      const char* name = obj["name"] | "";
      return String(name);
    }
  }
  return String();
}

// تأیید امنیت کارت با Challenge (جلوگیری از کپی)
// تأیید امنیت کارت با Challenge (جلوگیری از کپی)
// ⚡ OPTIMIZATION: برای سرعت بیشتر، Challenge check غیرفعال شده است
// می‌توانید با تغییر ENABLE_CHALLENGE_CHECK به true فعالش کنید
const bool ENABLE_CHALLENGE_CHECK = false; // false = سریع، true = امن

bool verifyCardChallenge(const String &uid) {
  // ⚡ برای سرعت: Challenge check غیرفعال است
  if (!ENABLE_CHALLENGE_CHECK) {
    return true; // همه کارت‌ها قبول می‌شوند (سریع اما کم‌امن‌تر)
  }
  
  DynamicJsonDocument doc = readCardsDoc();
  JsonArray arr = doc.as<JsonArray>();
  
  for (JsonObject obj : arr) {
    const char* u = obj["uid"];
    if (u && uid.equalsIgnoreCase(String(u))) {
      const char* savedChallengeHex = obj["challenge"] | "";
      
      // اگر کارت قدیمی است و Challenge ندارد، قبول می‌کنیم (backward compatibility)
      if (strlen(savedChallengeHex) == 0) {
        Serial.println("⚠️ [SECURITY] Old card without challenge - accepting (less secure)");
        return true;
      }
      
      // خواندن Challenge از کارت
      byte cardChallenge[CHALLENGE_SIZE];
      if (!readChallenge(cardChallenge)) {
        Serial.println("❌ [SECURITY] Failed to read challenge from card - CLONE DETECTED!");
        return false;
      }
      
      // تبدیل Hex string ذخیره شده به byte array
      byte savedChallenge[CHALLENGE_SIZE];
      String hexStr = String(savedChallengeHex);
      for (int i = 0; i < CHALLENGE_SIZE; i++) {
        String byteStr = hexStr.substring(i * 2, i * 2 + 2);
        savedChallenge[i] = (byte)strtol(byteStr.c_str(), NULL, 16);
      }
      
      // مقایسه Challenge
      if (compareChallenges(cardChallenge, savedChallenge)) {
        Serial.println("✅ [SECURITY] Challenge verified - AUTHENTIC CARD");
        return true;
      } else {
        Serial.println("❌ [SECURITY] Challenge mismatch - CLONE DETECTED!");
        Serial.println("   Expected: " + String(savedChallengeHex));
        Serial.println("   Got:      " + challengeToString(cardChallenge));
        return false;
      }
    }
  }
  
  // کارت در لیست نیست
  return false;
}

bool addCard(const String &uid, const String &name) {
  DynamicJsonDocument doc = readCardsDoc();
  JsonArray arr = doc.as<JsonArray>();
  for (JsonObject obj : arr) {
    const char* u = obj["uid"];
    if (u && uid.equalsIgnoreCase(String(u))) return false;
  }
  
  // تولید Challenge رندم برای امنیت
  byte challenge[CHALLENGE_SIZE];
  generateChallenge(challenge);
  
  // ⚡ OPTIMIZATION: برای سرعت، Challenge را اصلاً نمی‌نویسیم
  // فقط در JSON ذخیره می‌کنیم (برای سازگاری)
  
  // ذخیره کارت با Challenge در JSON
  JsonObject o = arr.createNestedObject();
  o["uid"] = uid;
  o["name"] = name;
  o["ts"] = getTime(); // store epoch seconds (UTC)
  o["challenge"] = challengeToString(challenge); // فقط در JSON (نه روی کارت)
  
  bool ok = saveCardsDoc(doc);
  
  // ⚡ برای سرعت: Challenge را روی کارت نمی‌نویسیم (200-300ms صرفه‌جویی)
  if (ok && ENABLE_CHALLENGE_CHECK) {
    // فقط اگر امنیت فعال باشد
    Serial.println("🔐 [SECURITY] Writing challenge to card...");
    bool writeOk = writeChallenge(challenge);
    if (!writeOk) {
      Serial.println("⚠️ [SECURITY] Failed to write challenge");
    }
  } else if (ok) {
    Serial.println("⚡ [FAST MODE] Card registered instantly (challenge check disabled)");
  }
  
  return ok;
}

bool removeCardByUid(const String &uid) {
  DynamicJsonDocument doc = readCardsDoc();
  JsonArray arr = doc.as<JsonArray>();
  bool removed = false;
  for (JsonArray::iterator it = arr.begin(); it != arr.end(); ++it) {
    JsonObject obj = it->as<JsonObject>();
    const char* u = obj["uid"];
    if (u && uid.equalsIgnoreCase(String(u))) {
      arr.remove(it);
      removed = true;
      break;
    }
  }
  if (removed) saveCardsDoc(doc);
  return removed;
}

void handleLogsAPI() {
  if (!validateSession()) {
    server.send(403, "application/json", "{\"error\":\"forbidden\"}");
    return;
  }
  
  File f = LittleFS.open("/logs.json", "r");
  if (!f) {
    server.send(200, "application/json", "[]");
    return;
  }
  String data = f.readString();
  f.close();
  server.send(200, "application/json", data);
}
// ---------------- Button (long press) ----------------
unsigned long btnPressedAt = 0;
bool btnWasPressed = false;
bool btnLongHandled = false;

void handleButton() {
  int val;
  if (BUTTON_PIN == A0) {
    // read analog value and convert to a digital-like pressed/not-pressed
    int a = analogRead(A0); // 0..1023
    // assume pressed pulls value LOW (near 0)
    val = (a < BUTTON_THRESHOLD) ? LOW : HIGH;
  } else {
    val = digitalRead(BUTTON_PIN);
  }

  if (val == LOW) {
    if (!btnWasPressed) {
      // button just pressed
      btnWasPressed = true;
      btnPressedAt = millis();
      btnLongHandled = false;
    } else {
      // button is still held
      if (!btnLongHandled) {
        unsigned long held = millis() - btnPressedAt;
        // Priority: factory reset (30s)
        if (held >= FACTORY_RESET_HOLD_MS) {
          btnLongHandled = true;
          Serial.println("[BTN] factory reset long-hold detected -> wiping storage");
          // audible long confirmation (3 short then long)
          if (BUZZER_PIN >= 0) { buzz(150); delay(80); buzz(150); delay(80); buzz(150); delay(200); buzz(600); }
          // perform factory reset (wipe files and restart)
          // Note: factoryReset will restart the ESP
          // run it after a short pause so serial prints flush
          delay(200);
          // perform reset
          // remove config and data files
          LittleFS.remove(CONFIG_PATH);
          LittleFS.remove(CARDS_PATH);
          LittleFS.remove(LOGS_PATH);
          LittleFS.remove(REMOTES_PATH);
          LittleFS.remove("/master.json");
          Serial.println("[FACTORY] Files removed, restarting...");
          delay(200);
          ESP.restart();
        }

        // Panel recovery (10s) - only valid if a web request initiated it
        else if (awaitingPanelRecovery && held >= PANEL_RECOVERY_HOLD_MS) {
          btnLongHandled = true;
          // generate token and set expiry (2 minutes)
          panelRecoveryToken = generateSimpleToken();
          panelRecoveryTokenExpireMillis = millis() + (2UL * 60UL * 1000UL);
          awaitingPanelRecovery = false;
          panelRecoveryRequestedMillis = 0;
          Serial.println("[PANEL RECOVERY] physical button held -> token generated: " + panelRecoveryToken);
          // audible confirmation (2s)
          if (BUZZER_PIN >= 0) { buzz(2000); }
        }
      }
    }
  } else {
    // button released; reset state
    if (btnWasPressed) btnWasPressed = false;
    btnLongHandled = false;
  }
}

// ---------------- RF Remote loop ----------------
void rfRemoteLoop() {
  if (rfReceiver.available()) {
    unsigned long code = rfReceiver.getReceivedValue();
    unsigned int protocol = rfReceiver.getReceivedProtocol();
    rfReceiver.resetAvailable();

    if (code == 0) {
      Serial.println("[RF] Unknown encoding");
      return;
    }

    Serial.print("[RF] Received code: ");
    Serial.print(code);
    Serial.print(" / Protocol: ");
    Serial.println(protocol);

    // if in learn mode, add this code
    if (remoteLearnMode) {
      String name = "REMOTE_" + String(knownRemoteCodes.size() + 1);
      bool ok = addRemoteCode(code, name);
      if (ok) {
        Serial.println("[RF] Remote learned: " + name + " -> " + String(code));
        if (BUZZER_PIN >= 0) { buzz(120); delay(40); buzz(120); }
      } else {
        Serial.println("[RF] Remote already exists: " + String(code));
        if (BUZZER_PIN >= 0) { buzz(400); }
      }
      remoteLearnMode = false;
      return;
    }

    // if masterTargetArmed is active (after scanning master card), add this remote too
    if (masterTargetArmed) {
      String name = "REMOTE_" + String(knownRemoteCodes.size() + 1);
      bool ok = addRemoteCode(code, name);
      if (ok) {
        Serial.println("[RF] Remote added via master-armed mode: " + name + " -> " + String(code));
        // stop master melody and play success melody (like card add)
        if (BUZZER_PIN >= 0) {
          digitalWrite(BUZZER_PIN, LOW);
          buzz(120); delay(40); buzz(120); delay(40); buzz(120);
        }
      } else {
        Serial.println("[RF] Remote already exists: " + String(code));
        if (BUZZER_PIN >= 0) { buzz(400); }
      }
      // disarm master target mode (stop melody) after adding remote so behaviour matches card add
      masterTargetArmed = false;
      if (BUZZER_PIN >= 0) digitalWrite(BUZZER_PIN, LOW);
      return;
    }

    // if known remote -> open door
    if (isKnownRemote(code)) {
      String remoteName = getRemoteNameByCode(code);
      Serial.println("[RF] Known remote -> opening door: " + remoteName);
      if (!vacationMode) {
        relaySet(true); delay(RELAY_DURATION); relaySet(false);
        
        // Log remote access
        String remoteId = "RF_" + String(code);
        pushLog(remoteId, remoteName);
        
        // ð¢ Ø§Ø¶Ø§ÙÙ Ø¨Ø±Ø§Û Ø«Ø¨Øª Ú¯Ø²Ø§Ø±Ø´ Ú©Ø§ÙÙ Ø¨Ø§ ØªØ§Ø±ÛØ® Ù Ø³Ø§Ø¹Øª Ø¯ÙÛÙ
        unsigned long now = getTime();
        String dateTime = formatTimestamp(now);
        int splitIndex = dateTime.indexOf(' ');
        String datePart = dateTime.substring(0, splitIndex);
        String timePart = dateTime.substring(splitIndex + 1);
        addLog(remoteName, datePart, timePart);
        
        if (BUZZER_PIN >= 0) buzz(80);
      } else {
        Serial.println("[RF] Vacation mode active - ignore");
      }
    } else {
      Serial.println("[RF] Unknown remote (not learned)");
    }
  }
}

// ---------------- RFID loop ----------------
unsigned long lastRFIDCheck = 0;

void rfidLoop() {
  if (millis() - lastRFIDCheck < 150) return;
  lastRFIDCheck = millis();

  if (!mfrc.PICC_IsNewCardPresent()) return;
  if (!mfrc.PICC_ReadCardSerial()) return;

  String uid = uidToString(mfrc.uid);
  Serial.println("[RFID] UID: " + uid);

  // If web requested master-add mode, the next scanned UID becomes a master
  if (masterAddingMode) {
    bool ok = addMasterCard(uid);
    if (ok) {
      Serial.println("[RFID] Master card added via web: " + uid);
      if (BUZZER_PIN >= 0) { buzz(150); delay(50); buzz(150); }
    } else {
      Serial.println("[RFID] Master add failed (exists): " + uid);
      if (BUZZER_PIN >= 0) { buzz(400); }
    }
    masterAddingMode = false;
    return;
  }

  // === اگر کارت مادر هنوز تعریف نشده، اولین کارت اسکن‌شده به عنوان مادر ثبت شود ===
  if (masterUIDs.empty() && cfg.motherUID.length() == 0) {
    bool ok = addMasterCard(uid);
    if (ok) Serial.println("[INIT] Mother card added and saved: " + uid);
    else Serial.println("[INIT] Mother card add failed or already exists: " + uid);

    if (BUZZER_PIN >= 0) {
      buzz(150); delay(100);
      buzz(150); delay(100);
      buzz(150);
    }
    return; // بعد از تعیین مادر از تابع خارج شو
  }

  // If we previously scanned a master and armed target-handling, handle the next scanned UID here
  if (masterTargetArmed) {
    // if the scanned UID is a master again, refresh the armed timer
    if (isMasterUID(uid)) {
      masterTargetStartMillis = millis();
      Serial.println("[RFID] master scanned while armed -> refresh 30s");
      return;
    }

    // Otherwise: if card exists -> remove it; else -> add it
    DynamicJsonDocument doc = readCardsDoc();
    JsonArray arr = doc.as<JsonArray>();
    bool removed = false;
    for (JsonArray::iterator it = arr.begin(); it != arr.end(); ++it) {
      JsonObject obj = it->as<JsonObject>();
      const char* u = obj["uid"];
      if (u && uid.equalsIgnoreCase(String(u))) {
        arr.remove(it);
        removed = true;
        break;
      }
    }
    if (removed) {
      saveCardsDoc(doc);
      Serial.println("[RFID] card removed by master-target flow: " + uid);
      pushLog(uid, "(deleted)");
      if (BUZZER_PIN >= 0) { buzz(150); }
    } else {
      // add new card with default name
      String nameToUse = "";
      int idx = arr.size() + 1;
      nameToUse = "CARD_" + String(idx);
      JsonObject o = arr.createNestedObject();
      o["uid"] = uid;
      o["name"] = nameToUse;
      o["ts"] = getTime();
      saveCardsDoc(doc);
      Serial.println("[RFID] card added by master-target flow: " + uid + " -> " + nameToUse);
      pushLog(uid, nameToUse);
      if (BUZZER_PIN >= 0) { digitalWrite(BUZZER_PIN, LOW); buzz(120); delay(40); buzz(120); }
    }

    // disarm and stop melody
    masterTargetArmed = false;
    if (BUZZER_PIN >= 0) digitalWrite(BUZZER_PIN, LOW);
    return;
  }

  // mother card triggers add mode (start master-add flow)
  // mother/master card triggers add mode
  if (isMasterUID(uid)) {
    // If web flow requested delete-by-master, this master arms delete mode
    if (awaitingDeleteByMaster) {
      masterDeleteMode = true;
      awaitingDeleteByMaster = false;
      masterDeleteStartMillis = millis();
      Serial.println("[RFID] master scanned -> delete armed (next card will be deleted)");
      if (BUZZER_PIN >= 0) { buzz(80); delay(40); buzz(80); }
      return;
    }

    // If API requested master-add specifically, honor that
      if (masterAddingMode) {
        addingMode = true;
        addingByMaster = true;
        addingName = "";
        addingStartMillis = millis();
        masterBuzzLastToggle = millis();
        masterBuzzState = false; // will turn on soon in loop
        masterAddingMode = false; // consume the request
        Serial.println("[RFID] mother card -> master add mode (from API)");
        return;
      }

    // Default behavior: when a master card is scanned, arm target-handling mode
    // The device will wait for the next scanned card (30s). While waiting play a 500ms on/off tone.
    masterTargetArmed = true;
    masterTargetStartMillis = millis();
    masterMelodyLastToggle = millis();
    masterMelodyState = true;
    if (BUZZER_PIN >= 0) digitalWrite(BUZZER_PIN, HIGH); // start melody ON
    Serial.println("[RFID] master scanned -> awaiting target (30s) with melody");
    return;
    }

  // if adding mode -> register
  if (addingMode) {
    String nameToUse = addingName;
    if (nameToUse.length() == 0) {
      DynamicJsonDocument doc = readCardsDoc();
      int idx = doc.size() + 1;
      nameToUse = "CARD_" + String(idx);
    }
    bool ok = addCard(uid, nameToUse);
    if (ok) {
      Serial.println("[RFID] registered: " + uid + " -> " + nameToUse);
      pushLog(uid, nameToUse);
      if (addingByMaster) {
        // stop master buzzing and play success melody
        if (BUZZER_PIN >= 0) { 
          digitalWrite(BUZZER_PIN, LOW);
          buzz(120); delay(40); buzz(120); delay(40); buzz(120);
        }
      } else {
        if (BUZZER_PIN >= 0) { buzz(500); delay(500); buzz(500); }
      }
    } else {
      Serial.println("[RFID] register failed (exists): " + uid);
      if (addingByMaster) {
        if (BUZZER_PIN >= 0) { buzz(800); }
      } else {
        if (BUZZER_PIN >= 0) { buzz(150); }
      }
    }
    addingMode = false; addingName = "";
    addingByMaster = false;
    digitalWrite(BUZZER_PIN, LOW);
    return;
  }

  // if masterDeleteMode is armed, next scanned card should be removed if present
  if (masterDeleteMode) {
    // If card exists -> remove it. Otherwise -> add it (same behavior as add-mode)
    DynamicJsonDocument doc = readCardsDoc();
    JsonArray arr = doc.as<JsonArray>();
    bool removed = false;
    for (JsonArray::iterator it = arr.begin(); it != arr.end(); ++it) {
      JsonObject obj = it->as<JsonObject>();
      const char* u = obj["uid"];
      if (u && uid.equalsIgnoreCase(String(u))) {
        arr.remove(it);
        removed = true;
        break;
      }
    }
    if (removed) {
      saveCardsDoc(doc);
      Serial.println("[RFID] card removed by master: " + uid);
      pushLog(uid, "(deleted)");
      if (BUZZER_PIN >= 0) { buzz(150); }
    } else {
      // add new card with default name
      String nameToUse;
      int idx = arr.size() + 1;
      nameToUse = "CARD_" + String(idx);
      JsonObject o = arr.createNestedObject();
      o["uid"] = uid;
      o["name"] = nameToUse;
      o["ts"] = getTime();
      saveCardsDoc(doc);
      Serial.println("[RFID] card added by master flow: " + uid + " -> " + nameToUse);
      pushLog(uid, nameToUse);
      if (BUZZER_PIN >= 0) { buzz(120); delay(40); buzz(120); }
    }
    masterDeleteMode = false;
    return;
  }

  // normal operate: find and open
  String name = findCardNameByUid(uid);
  if (name.length() > 0) {
    Serial.println("[RFID] Known: " + name);
    
    // 🔐 بررسی امنیتی Challenge (جلوگیری از کپی)
    if (!verifyCardChallenge(uid)) {
      Serial.println("❌ [SECURITY] CLONED CARD REJECTED: " + uid);
      if (BUZZER_PIN >= 0) {
        // صدای هشدار برای کارت کپی: 3 بوق کوتاه
        buzz(100); delay(100);
        buzz(100); delay(100);
        buzz(100);
      }
      return; // کارت کپی - رد می‌کنیم
    }
    
    // کارت اصلی تأیید شد ✅
    if (!vacationMode) {
      relaySet(true); delay(RELAY_DURATION); relaySet(false);
      pushLog(uid, name); // Ø°Ø®ÛØ±Ù Ø³Ø§Ø¯Ù Ø¯Ø± ÙØ§ÛÙ logs.json

      // ð¢ Ø§Ø¶Ø§ÙÙ Ø¨Ø±Ø§Û Ø«Ø¨Øª Ú¯Ø²Ø§Ø±Ø´ Ú©Ø§ÙÙ Ø¨Ø§ ØªØ§Ø±ÛØ® Ù Ø³Ø§Ø¹Øª Ø¯ÙÛÙ
      unsigned long now = getTime();
      String dateTime = formatTimestamp(now);
      int splitIndex = dateTime.indexOf(' ');
      String datePart = dateTime.substring(0, splitIndex);
      String timePart = dateTime.substring(splitIndex + 1);
      addLog(name, datePart, timePart); // Ø°Ø®ÛØ±Ù 10 Ú¯Ø²Ø§Ø±Ø´ Ø¢Ø®Ø±

      if (BUZZER_PIN >= 0) buzz(80);
    } else {
      Serial.println("[RFID] Vacation mode active - ignore");
    }
  }

}

// ---------------- Web handlers ----------------

// list cards (includes readable date)
void handleListCards() {
  if (!validateSession()) {
    server.send(403, "application/json", "{\"error\":\"forbidden\"}");
    return;
  }

  DynamicJsonDocument cardsDoc = readCardsDoc();
  JsonArray arr = cardsDoc.as<JsonArray>();

  DynamicJsonDocument out(4096);
  JsonArray outArr = out.to<JsonArray>();
  // add master cards first
  for (auto &muid : masterUIDs) {
    JsonObject m = outArr.createNestedObject();
    m["uid"] = muid;
    m["name"] = "کارت مادر";
    m["date"] = "-";
    m["isMaster"] = true;
  }

  for (JsonObject obj : arr) {
    JsonObject o = outArr.createNestedObject();
    o["uid"] = obj["uid"] | "";
    o["name"] = obj["name"] | "";
    unsigned long ts = obj["ts"] | 0; // epoch seconds (UTC)
    if (ts == 0) o["date"] = String("-");
    else o["date"] = formatTimestamp(ts); // formatted to Iran local time
  }

  String json;
  serializeJson(out, json);
  server.send(200, "application/json", json);
}

// delete card
void handleDeleteCard() {
  if (!validateSession()) { server.send(403, "text/plain", "forbidden"); return; }
  if (server.method() != HTTP_POST) { server.send(405, "text/plain", "method not allowed"); return; }
  if (!server.hasArg("plain")) { server.send(400, "text/plain", "empty body"); return; }
  String body = server.arg("plain");
  DynamicJsonDocument req(256);
  if (deserializeJson(req, body)) { server.send(400, "text/plain", "bad json"); return; }
  String uid = req["uid"].as<String>();
  if (uid.length() == 0) { server.send(400, "text/plain", "missing uid"); return; }
  // Prevent server-side deletion of master/mother card
  if (isMasterUID(uid)) {
    server.send(403, "text/plain", "cannot delete master card");
    return;
  }

  bool ok = removeCardByUid(uid);
  if (ok) server.send(200, "text/plain", "OK"); else server.send(404, "text/plain", "not found");
}

// start add (from web) - optional name
void handleStartAdd() {
  if (!validateSession()) { server.send(403, "text/plain", "forbidden"); return; }
  if (!server.hasArg("plain")) { server.send(400, "text/plain", "empty body"); return; }
  String body = server.arg("plain");
  DynamicJsonDocument req(256);
  if (deserializeJson(req, body)) { server.send(400, "text/plain", "bad json"); return; }
  String name = req["name"].as<String>();
  addingMode = true;
  addingName = name;
  addingStartMillis = millis();
  server.send(200, "text/plain", "OK");
  Serial.println("[API] Start add name=" + addingName);
}

// cancel add
void handleCancelAdd() {
  if (!validateSession()) { server.send(403, "text/plain", "forbidden"); return; }
  addingMode = false; addingName = "";
  server.send(200, "text/plain", "OK");
}

// handleGetTimeRaw removed - no raw time endpoint in AP mode.
// Time is only available via NTP in STA mode; logs internally use getTime().

// logs (last 5)
// logs (last 10 with readable time and card name)
// logs (last 10 - formatted like cards)
void handleGetLogs() {
  if (!validateSession()) {
    server.send(403, "application/json", "{\"error\":\"forbidden\"}");
    return;
  }

  DynamicJsonDocument doc = readLogsDoc();
  JsonArray arr = doc.as<JsonArray>();
  int n = arr.size();
  int start = max(0, n - 10);

  DynamicJsonDocument out(2048);
  JsonArray outArr = out.to<JsonArray>();

  for (int i = start; i < n; i++) {
    JsonObject src = arr[i];
    JsonObject o = outArr.createNestedObject();

    String uid = src["uid"] | "";
    String name = src["name"] | "";
    unsigned long ts = src["ts"] | 0;

    o["uid"] = uid;
    o["name"] = name;
    o["date"] = (ts > 0) ? formatTimestamp(ts).substring(0, 10) : "-";
    o["time"] = (ts > 0) ? formatTimestamp(ts).substring(11) : "-";
  }

  String s;
  serializeJson(out, s);
  server.send(200, "application/json", s);
}


// login (support multiple sessions)
void handleLogin() {
  if (!server.hasArg("plain")) { server.send(400, "text/plain", "Bad Request"); return; }
  DynamicJsonDocument doc(256);
  DeserializationError err = deserializeJson(doc, server.arg("plain"));
  if (err) { server.send(400, "text/plain", "Invalid JSON"); return; }
  String username = doc["username"] | "";
  String password = doc["password"] | "";
  if (username == adminUser && password == adminPass) {
    // create a new session token
    String token = String(millis()) + "_" + String(random(100000, 999999));
    
    // Find an empty slot or replace the oldest
    int slot = -1;
    unsigned long oldestTime = ULONG_MAX;
    for (int i = 0; i < MAX_SESSIONS; i++) {
      if (sessions[i].token.length() == 0) {
        slot = i;
        break;
      }
      if (sessions[i].expireMillis < oldestTime) {
        oldestTime = sessions[i].expireMillis;
        slot = i;
      }
    }
    
    sessions[slot].token = token;
    sessions[slot].expireMillis = millis() + SESSION_TIMEOUT_MS;
    
    server.sendHeader("Set-Cookie", "session=" + token + "; Path=/; HttpOnly");
    server.sendHeader("X-Session", token);
    server.send(200, "text/plain", "OK");
    Serial.println("[LOGIN] Success - session created token=" + token + " slot=" + String(slot));
  } else {
    server.send(200, "text/plain", "FAIL");
    Serial.println("[LOGIN] Failed");
  }
}

// unlock via web button
void handleUnlock() {
  if (!validateSession()) { Serial.println("[UNLOCK] denied - session invalid"); server.send(403, "text/plain", "forbidden"); return; }
  if (vacationMode) { Serial.println("[UNLOCK] blocked - vacation mode"); server.send(403, "text/plain", "vacation"); return; }
  Serial.println("[UNLOCK] authorized - opening relay");
  relaySet(true); delay(RELAY_DURATION); relaySet(false);
  server.send(200, "text/plain", "OK");
}

// ==================== REMOTE CONTROL API ====================
// list remotes
void handleListRemotes() {
  if (!validateSession()) {
    server.send(403, "application/json", "{\"error\":\"forbidden\"}");
    return;
  }

  DynamicJsonDocument doc(2048);
  if (LittleFS.exists(REMOTES_PATH)) {
    File f = LittleFS.open(REMOTES_PATH, "r");
    if (f) {
      deserializeJson(doc, f);
      f.close();
    }
  }
  if (!doc.is<JsonArray>()) doc.to<JsonArray>();

  String json;
  serializeJson(doc, json);
  server.send(200, "application/json", json);
}

// delete remote
void handleDeleteRemote() {
  if (!validateSession()) { server.send(403, "text/plain", "forbidden"); return; }
  if (!server.hasArg("plain")) { server.send(400, "text/plain", "empty body"); return; }
  String body = server.arg("plain");
  DynamicJsonDocument req(256);
  if (deserializeJson(req, body)) { server.send(400, "text/plain", "bad json"); return; }
  unsigned long code = req["code"] | 0UL;
  if (code == 0) { server.send(400, "text/plain", "missing code"); return; }

  bool ok = removeRemoteCode(code);
  if (ok) server.send(200, "text/plain", "OK"); else server.send(404, "text/plain", "not found");
}

// start remote learning mode
void handleStartRemoteLearn() {
  if (!validateSession()) { server.send(403, "text/plain", "forbidden"); return; }
  remoteLearnMode = true;
  remoteLearnStartMillis = millis();
  server.send(200, "text/plain", "OK");
  Serial.println("[API] Remote learning mode started (awaiting RF signal)");
}

// cancel remote learning
void handleCancelRemoteLearn() {
  if (!validateSession()) { server.send(403, "text/plain", "forbidden"); return; }
  remoteLearnMode = false;
  server.send(200, "text/plain", "OK");
  Serial.println("[API] Remote learning mode cancelled");
}

// POST /api/time (browser -> device time) has been removed to force NTP-only time source.
// The handler was intentionally deleted to prevent clients from setting device time.
// If you need a secure manual time-set later, implement an authenticated admin-only
// endpoint that verifies and validates the request.
// ---------------- Setup & loop ----------------
void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println("Booting...");

  // GPIO2 (D4) must stay HIGH (boot strap) -> keep pull-up active during boot.
  pinMode(D4, INPUT_PULLUP);

  // Leave RC522 RST pin (GPIO0/D3) for the MFRC522 library to manage so it can pulse LOW when needed.
  pinMode(PIN_RST, INPUT_PULLUP);

  // Ensure buzzer pin is driven LOW as early as possible to prevent
  // the transistor/base from floating and partially enabling the buzzer.
  if (BUZZER_PIN >= 0) {
    digitalWrite(BUZZER_PIN, LOW); // set output value before mode change
    pinMode(BUZZER_PIN, OUTPUT);
  }
  
  // Enable watchdog timer (8 seconds) to auto-reboot if hung
  ESP.wdtEnable(8000);

  if (LED_GREEN >= 0) pinMode(LED_GREEN, OUTPUT);
  if (LED_RED >= 0) pinMode(LED_RED, OUTPUT);
  pinMode(RELAY_PIN, OUTPUT);
  // A0 on ESP8266 is analog-only; if the PCB uses A0 for a button we must read it with analogRead.
  // Only call pinMode for digital GPIOs.
  if (BUTTON_PIN != A0) pinMode(BUTTON_PIN, INPUT_PULLUP);
  else Serial.println("Using A0 as button (analogRead). Ensure PCB wiring supports this.");
  if (BUZZER_PIN >= 0) {
    pinMode(BUZZER_PIN, OUTPUT);
    digitalWrite(BUZZER_PIN, LOW); // ensure buzzer is off at startup
  }

  ledGreenOn(false); ledRedOn(false); relaySet(false);

  if (!LittleFS.begin()) { Serial.println("LittleFS mount failed!"); return; }
  loadConfig();
  // Safety check: ensure cfg.ssid is valid
  if (cfg.ssid.length() == 0 || cfg.ssid == "DOOR") {
    cfg.ssid = makeApSsid();
    saveConfig();
  }
  Serial.println("Loaded SSID: " + cfg.ssid);

  loadMasterCards();
  loadRemoteCodes();
  
  // 🔐 Initialize sector authentication key for security
  initSectorKey();
  Serial.println("🔐 [SECURITY] Sector authentication initialized");

  // Optimize WiFi for stability and speed
  WiFi.persistent(false);
  WiFi.setOutputPower(20.5);
  WiFi.setSleepMode(WIFI_NONE_SLEEP);

  // Sanitize credentials and decide startup mode (single-mode: AP-only or STA-only)
  sanitizeWifiConfig();
  if (cfg.staEnabled && cfg.staSsid.length() > 0) {
    startStaOnly();
  } else {
    cfg.staEnabled = false; // ensure persisted state reflects AP-only
    startApOnly();
    saveConfig();
  }

  // start mDNS only when STA is connected (handled in loop after connection)

  SPI.begin();
  mfrc.PCD_Init();
  Serial.println("RFID initialized");

  // RX22 RF receiver init
  rfReceiver.enableReceive(RF_RX_PIN);
  Serial.println("RF receiver initialized on pin D1");

  // routes
  server.on("/api/cards", HTTP_GET, handleListCards);
  server.on("/api/cards/delete", HTTP_POST, handleDeleteCard);
  server.on("/api/start_add", HTTP_POST, handleStartAdd);
  server.on("/api/cancel_add", HTTP_POST, handleCancelAdd);
  server.on("/api/logs", HTTP_GET, handleGetLogs);       // ÙÙØ· 10 ÙÙØ±Ø¯ Ø¢Ø®Ø±
  server.on("/api/logs/all", HTTP_GET, handleLogsAPI);   // Ú©Ù Ú¯Ø²Ø§Ø±Ø´âÙØ§
  // Time endpoints removed: only NTP in STA mode sets time.
  // In AP mode, no time is available or displayed.
  // server.on("/api/time", HTTP_POST, handleSetTime); // disabled
  // server.on("/api/time/get", HTTP_GET, handleGetTime); // disabled - no time in AP
  // server.on("/api/time/get_raw", HTTP_GET, handleGetTimeRaw); // disabled - no time in AP
  server.on("/login", HTTP_POST, handleLogin);
  // session check endpoint for clients
  server.on("/api/session", HTTP_GET, []() {
    if (validateSession()) server.send(200, "text/plain", "OK");
    else server.send(403, "text/plain", "forbidden");
  });
  // Panel recovery endpoints (start via web; actual verification requires pressing physical button)
  server.on("/api/panel/recover_start", HTTP_POST, []() {
    // Allow unauthenticated start (user on login page can request recovery)
    awaitingPanelRecovery = true;
    panelRecoveryRequestedMillis = millis();
    panelRecoveryToken = ""; panelRecoveryTokenExpireMillis = 0;
    Serial.println("[PANEL RECOVERY] recovery requested via web; waiting for physical button hold");
    server.send(200, "application/json", "{\"ok\":true}");
  });

  server.on("/api/panel/recover_status", HTTP_GET, []() {
    DynamicJsonDocument out(256);
    // if token created, return it
    if (panelRecoveryToken.length() > 0 && millis() < panelRecoveryTokenExpireMillis) {
      out["ready"] = true;
      out["token"] = panelRecoveryToken;
    } else {
      out["ready"] = false;
      out["awaiting"] = awaitingPanelRecovery;
      unsigned long remain = 0;
      if (awaitingPanelRecovery && panelRecoveryRequestedMillis > 0) {
        unsigned long elapsed = millis() - panelRecoveryRequestedMillis;
        if (elapsed < PANEL_RECOVERY_WINDOW_MS) remain = PANEL_RECOVERY_WINDOW_MS - elapsed;
      }
      out["wait_ms"] = remain;
    }
    String s; serializeJson(out, s); server.send(200, "application/json", s);
  });

  // finalize reset: client posts token + new password
  server.on("/api/panel/reset", HTTP_POST, []() {
    if (!server.hasArg("plain")) { server.send(400, "text/plain", "empty body"); return; }
    DynamicJsonDocument req(512);
    if (deserializeJson(req, server.arg("plain"))) { server.send(400, "text/plain", "bad json"); return; }
    String token = req["token"].as<String>();
    String newPassword = req["newPassword"].as<String>();
    if (token.length() == 0 || newPassword.length() == 0) { 
      server.send(400, "application/json", "{\"success\":false,\"error\":\"missing token or password\"}"); 
      return; 
    }
    // Fixed: Safe timeout check that handles millis() overflow
    unsigned long now = millis();
    bool tokenExpired = (panelRecoveryTokenExpireMillis > 0 && 
                         (now - panelRecoveryTokenExpireMillis) < 0x80000000UL);
    if (token != panelRecoveryToken || tokenExpired) { 
      server.send(403, "application/json", "{\"success\":false,\"error\":\"invalid or expired token\"}"); 
      return; 
    }
    // set new admin password (do not wipe other data)
    adminPass = newPassword;
    if (!saveConfig()) Serial.println("[PANEL RESET] warning: failed to save new password to config");
    // clear token
    panelRecoveryToken = ""; panelRecoveryTokenExpireMillis = 0;
    Serial.println("[PANEL RESET] admin password updated via recovery flow");
    server.send(200, "application/json", "{\"success\":true}");
  });

  // تغییر رمز پنل (با احراز هویت - یا اولین ورود با رمز پیش‌فرض)
  server.on("/api/panel/change_password", HTTP_POST, []() {
    // اگر رمز فعلی پیش‌فرض نیست، session لازم است
    bool isFirstLogin = (adminPass == "1234");
    if (!isFirstLogin && !validateSession()) { 
      server.send(403, "application/json", "{\"success\":false,\"error\":\"forbidden\"}"); 
      return; 
    }
    if (!server.hasArg("plain")) { 
      server.send(400, "application/json", "{\"success\":false,\"error\":\"empty body\"}"); 
      return; 
    }
    DynamicJsonDocument req(512);
    if (deserializeJson(req, server.arg("plain"))) { 
      server.send(400, "application/json", "{\"success\":false,\"error\":\"bad json\"}"); 
      return; 
    }
    String newPassword = req["newPassword"].as<String>();
    if (newPassword.length() < 4) { 
      server.send(400, "application/json", "{\"success\":false,\"error\":\"password too short (min 4 chars)\"}"); 
      return; 
    }
    if (newPassword.length() > 32) { 
      server.send(400, "application/json", "{\"success\":false,\"error\":\"password too long (max 32 chars)\"}"); 
      return; 
    }
    // تنظیم رمز جدید
    adminPass = newPassword;
    if (!saveConfig()) {
      Serial.println("[CHANGE PASSWORD] warning: failed to save new password to config");
      server.send(500, "application/json", "{\"success\":false,\"error\":\"failed to save config\"}");
      return;
    }
    Serial.println("[CHANGE PASSWORD] admin password updated successfully (firstLogin=" + String(isFirstLogin ? "true" : "false") + ")");
    server.send(200, "application/json", "{\"success\":true}");
  });

  // بررسی اولین ورود (رمز پیش‌فرض)
  server.on("/api/panel/check_first_login", HTTP_GET, []() {
    bool isFirstLogin = (adminPass == "1234"); // رمز پیش‌فرض
    DynamicJsonDocument out(256);
    out["isFirstLogin"] = isFirstLogin;
    String s;
    serializeJson(out, s);
    server.send(200, "application/json", s);
  });

  server.on("/unlock", HTTP_POST, handleUnlock);
  // Wi-Fi management endpoints
  server.on("/api/wifi/scan", HTTP_GET, []() {
    if (!validateSession()) { server.send(403, "application/json", "{\"error\":\"forbidden\"}"); return; }
    int n = WiFi.scanNetworks();
    DynamicJsonDocument out(2048);
    JsonArray arr = out.to<JsonArray>();
    for (int i = 0; i < n; i++) {
      JsonObject o = arr.createNestedObject();
      o["ssid"] = WiFi.SSID(i);
      o["rssi"] = WiFi.RSSI(i);
    }
    String s; serializeJson(out, s); server.send(200, "application/json", s);
  });

  server.on("/api/wifi/connect", HTTP_POST, []() {
    if (!validateSession()) { server.send(403, "text/plain", "forbidden"); return; }
    if (!server.hasArg("plain")) { server.send(400, "text/plain", "empty body"); return; }
    DynamicJsonDocument req(512);
    if (deserializeJson(req, server.arg("plain"))) { server.send(400, "text/plain", "bad json"); return; }
    String ssid = req["ssid"].as<String>();
    String pass = req["pass"].as<String>();
    bool disableAfter = req.containsKey("disableApAfterSta") ? req["disableApAfterSta"].as<bool>() : cfg.disableApAfterSta;
    ssid = sanitizeCredential(ssid);
    pass = sanitizeCredential(pass);
    if (ssid.length() == 0) { server.send(400, "text/plain", "missing ssid"); return; }
    cfg.staSsid = ssid; cfg.staPass = pass; cfg.disableApAfterSta = disableAfter; cfg.staEnabled = true;
    sanitizeWifiConfig();
    if (!saveConfig()) Serial.println("[WIFI] warning: failed to save config");
    startStaOnly();
    Serial.println("[WIFI] Connect requested -> STA-only state machine");
    DynamicJsonDocument out(256); out["connecting"] = true; out["ssid"] = cfg.staSsid; out["disableApAfterSta"] = cfg.disableApAfterSta; out["staEnabled"] = cfg.staEnabled;
    String s; serializeJson(out, s); server.send(200, "application/json", s);
  });

  server.on("/api/wifi/status", HTTP_GET, []() {
    // allow status to be seen without strict session (so mobile can show connection state)
    DynamicJsonDocument out(512);
    bool connected = (WiFi.status() == WL_CONNECTED);
    out["connected"] = connected;
    out["state"] = (wifiState == STATE_AP_ONLY ? "AP" : (wifiState == STATE_STA_CONNECTING ? "STA_CONNECTING" : "STA"));
    out["staEnabled"] = cfg.staEnabled;
    out["ap_ip"] = WiFi.softAPIP().toString();
    if (wifiState == STATE_AP_ONLY) {
      out["ap_ssid"] = cfg.ssid;
    }
    if (connected) {
      out["ssid"] = WiFi.SSID();
      out["ip"] = WiFi.localIP().toString();
      out["ntp_synced"] = ntpSynced;
      if (ntpSynced) {
        out["ntp_time"] = formatTimestamp(getTime());
      }
    } else {
      out["ssid"] = cfg.staSsid;
      out["ip"] = "";
      out["ntp_synced"] = false;
    }
    out["ap_ssid"] = cfg.ssid;
    out["apAlwaysOn"] = cfg.apAlwaysOn;
    out["disableApAfterSta"] = cfg.disableApAfterSta;
    String s; serializeJson(out, s); server.send(200, "application/json", s);
  });

  // Debug endpoint: return AP info (no auth) to help diagnose visibility
  server.on("/api/wifi/debug", HTTP_GET, []() {
    DynamicJsonDocument out(512);
    out["ap_ssid"] = cfg.ssid;
    out["ap_ip"] = WiFi.softAPIP().toString();
    out["ap_mac"] = WiFi.softAPmacAddress();
    out["ap_channel"] = WiFi.channel();
    out["ap_station_count"] = WiFi.softAPgetStationNum();
    out["ap_visible"] = false; // we force visible in code, so false means not hidden
    String s; serializeJson(out, s); server.send(200, "application/json", s);
  });
  server.on("/api/vacation", HTTP_POST, handleVacation);
  server.on("/logout", HTTP_GET, handleLogout);

  // ==================== REMOTE CONTROL API ====================
  server.on("/api/remotes", HTTP_GET, handleListRemotes);
  server.on("/api/remotes/delete", HTTP_POST, handleDeleteRemote);
  server.on("/api/start_remote_learn", HTTP_POST, handleStartRemoteLearn);
  server.on("/api/cancel_remote_learn", HTTP_POST, handleCancelRemoteLearn);

  // ==================== SETTINGS API ====================
  server.on("/api/settings", HTTP_GET, []() {
    if (!validateSession()) { server.send(403, "application/json", "{\"error\":\"forbidden\"}"); return; }
    StaticJsonDocument<256> doc;
    doc["ssid"] = cfg.ssid;
    doc["pass"] = cfg.pass;
    doc["hidden"] = cfg.hidden;
    doc["staSsid"] = cfg.staSsid;
    doc["staEnabled"] = cfg.staEnabled;
    doc["adminPass"] = adminPass;
    doc["apAlwaysOn"] = cfg.apAlwaysOn;
    doc["disableApAfterSta"] = cfg.disableApAfterSta;
    String json;
    serializeJson(doc, json);
    server.send(200, "application/json", json);
  });

  // return master UIDs (array)
  server.on("/api/master", HTTP_GET, []() {
    if (!validateSession()) { server.send(403, "application/json", "{\"error\":\"forbidden\"}"); return; }
    DynamicJsonDocument doc(1024);
    JsonArray arr = doc.to<JsonArray>();
    for (auto &s : masterUIDs) {
      JsonObject o = arr.createNestedObject();
      o["uid"] = s;
      o["initial"] = (cfg.motherUID.length() > 0 && s.equalsIgnoreCase(cfg.motherUID));
    }
    String json;
    serializeJson(doc, json);
    server.send(200, "application/json", json);
  });

  // start master-add mode: next scanned card will be saved as master
  server.on("/api/master/start", HTTP_POST, []() {
    if (!validateSession()) { server.send(403, "text/plain", "forbidden"); return; }
    masterAddingMode = true;
    masterAddingStartMillis = millis();
    server.send(200, "text/plain", "OK");
    Serial.println("[API] master-add mode started (awaiting next scan)");
  });

  // cancel master-add mode
  server.on("/api/master/cancel", HTTP_POST, []() {
    if (!validateSession()) { server.send(403, "text/plain", "forbidden"); return; }
    masterAddingMode = false;
    server.send(200, "text/plain", "OK");
    Serial.println("[API] master-add mode cancelled");
  });

  // start delete-by-master flow: web requests that next master scan will arm delete
  server.on("/api/master/start_delete", HTTP_POST, []() {
    if (!validateSession()) { server.send(403, "text/plain", "forbidden"); return; }
    awaitingDeleteByMaster = true;
    masterDeleteMode = false;
    masterDeleteStartMillis = millis();
    server.send(200, "text/plain", "OK");
    Serial.println("[API] awaiting master to arm delete (start_delete)");
  });

  // cancel delete-by-master
  server.on("/api/master/cancel_delete", HTTP_POST, []() {
    if (!validateSession()) { server.send(403, "text/plain", "forbidden"); return; }
    awaitingDeleteByMaster = false;
    masterDeleteMode = false;
    server.send(200, "text/plain", "OK");
    Serial.println("[API] delete-by-master cancelled");
  });

  // add a new master UID
  server.on("/api/master/set", HTTP_POST, []() {
    if (!validateSession()) { server.send(403, "text/plain", "forbidden"); return; }
    if (server.hasArg("plain")) {
      DynamicJsonDocument doc(256);
      DeserializationError error = deserializeJson(doc, server.arg("plain"));
      if (error) {
        server.send(400, "text/plain", "Invalid JSON");
        return;
      }
      String uid = doc["uid"].as<String>();
      if (uid.length() > 0) {
        bool ok = addMasterCard(uid);
        if (ok) server.send(200, "text/plain", "OK");
        else server.send(409, "text/plain", "exists");
      } else {
        server.send(400, "text/plain", "Invalid UID");
      }
    } else {
      server.send(400, "text/plain", "Missing body");
    }
  });

  // delete a master UID (pass JSON { uid: "..." }) or clear all if empty body
  server.on("/api/master/delete", HTTP_POST, []() {
    if (!validateSession()) { server.send(403, "text/plain", "forbidden"); return; }
    if (!server.hasArg("plain") || server.arg("plain").length() == 0) {
      // clear only panel-added masters (keep initial cfg.motherUID if present)
      std::vector<String> toRemove;
      for (auto &s : masterUIDs) {
        if (!(cfg.motherUID.length() > 0 && s.equalsIgnoreCase(cfg.motherUID))) toRemove.push_back(s);
      }
      for (auto &r : toRemove) removeMasterCard(r);
      server.send(200, "text/plain", "OK");
      return;
    }
    DynamicJsonDocument doc(256);
    DeserializationError err = deserializeJson(doc, server.arg("plain"));
    if (err) { server.send(400, "text/plain", "bad json"); return; }
    String uid = doc["uid"].as<String>();
    if (uid.length() == 0) { server.send(400, "text/plain", "missing uid"); return; }
    // Prevent deletion of the initial mother card (cfg.motherUID)
    if (cfg.motherUID.length() > 0 && uid.equalsIgnoreCase(cfg.motherUID)) {
      server.send(403, "text/plain", "cannot delete initial master");
      return;
    }
    bool ok = removeMasterCard(uid);
    if (ok) server.send(200, "text/plain", "OK"); else server.send(404, "text/plain", "not found");
  });

server.on("/api/settings", HTTP_POST, []() {
  if (!validateSession()) { server.send(403, "text/plain", "forbidden"); return; }

  if (!server.hasArg("plain")) {
    server.send(400, "text/plain", "no body");
    return;
  }

  StaticJsonDocument<256> doc;
  DeserializationError err = deserializeJson(doc, server.arg("plain"));
  if (err) {
    server.send(400, "text/plain", "bad json");
    return;
  }

  if (doc.containsKey("ssid")) cfg.ssid = sanitizeCredential(doc["ssid"].as<String>());
  if (doc.containsKey("pass")) cfg.pass = sanitizeCredential(doc["pass"].as<String>());
  if (doc.containsKey("hidden")) cfg.hidden = doc["hidden"].as<bool>();
  if (doc.containsKey("apAlwaysOn")) cfg.apAlwaysOn = doc["apAlwaysOn"].as<bool>();
  if (doc.containsKey("disableApAfterSta")) cfg.disableApAfterSta = doc["disableApAfterSta"].as<bool>();
  if (doc.containsKey("staSsid")) cfg.staSsid = sanitizeCredential(doc["staSsid"].as<String>());
  if (doc.containsKey("staPass")) cfg.staPass = sanitizeCredential(doc["staPass"].as<String>());
  if (doc.containsKey("staEnabled")) cfg.staEnabled = doc["staEnabled"].as<bool>();

  sanitizeWifiConfig();

  // change user password
  if (doc.containsKey("oldPass") && doc.containsKey("userPass")) {
    String oldP = doc["oldPass"].as<String>();
    String newP = doc["userPass"].as<String>();
    if (oldP == adminPass) {
      adminPass = newP;
    } else {
      server.send(403, "text/plain", "wrong old password");
      return;
    }
  }

  if (saveConfig()) {
    server.send(200, "text/plain", "OK");
    delay(500);
    ESP.restart();
  } else {
    server.send(500, "text/plain", "save failed");
  }
});


  // static files - serve from LittleFS (onNotFound)
  server.onNotFound([]() {
    String path = server.uri();
    if (path == "/") path = "/index.html";
    if (!path.startsWith("/")) path = "/" + path;
    // Protect certain pages and redirect to login if session invalid
    bool protectedPage = (path == "/main.html" || path == "/cards.html" || path == "/remotes.html"
                          || path == "/report.html" || path == "/reports.html" || path == "/settings.html"
                          || path == "/about.html");
    if (protectedPage && !validateSession()) {
      server.sendHeader("Location", "/index.html");
      server.send(302, "text/plain", "Redirect");
      return;
    }

    if (LittleFS.exists(path)) {
      File f = LittleFS.open(path, "r");
      server.streamFile(f, contentType(path));
      f.close();
    } else {
      server.send(404, "text/plain", "404 Not Found");
    }
  });

  server.begin();
  Serial.println("HTTP server started");
}

void loop() {
  ESP.wdtFeed(); // feed watchdog to prevent reboot during normal operation
  server.handleClient();
  handleButton();

  // WiFi single-mode state machine
  switch (wifiState) {
    case STATE_STA_CONNECTING:
      if (WiFi.status() == WL_CONNECTED) {
        wifiState = STATE_STA_ONLY;
        staConnectStart = 0;
        Serial.print("[WIFI] STA connected, IP="); Serial.println(WiFi.localIP());
        if (MDNS.begin("doorpanel")) {
          Serial.println("mDNS responder started: http://doorpanel.local");
        }
        initNTP();
      } else if (staConnectStart > 0 && isTimeout(staConnectStart, STA_CONNECT_TIMEOUT_MS)) {
        Serial.println("[WIFI] STA connect timeout -> fallback to AP-only");
        cfg.staEnabled = false;
        if (!saveConfig()) Serial.println("[WIFI] warning: failed to save staEnabled flag");
        startApOnly();
      }
      break;
    case STATE_STA_ONLY:
      if (WiFi.status() == WL_CONNECTED) {
        MDNS.update();
        updateNTP();
      } else {
        Serial.println("[WIFI] STA lost connection -> retry STA-only");
        startStaOnly();
      }
      break;
    case STATE_AP_ONLY:
    default:
      // nothing to do in AP-only
      break;
  }

  // Fixed: All timeout checks now use isTimeout() which handles millis() overflow
  if (addingMode && isTimeout(addingStartMillis, ADD_TIMEOUT)) {
    addingMode = false; addingName = "";
    addingByMaster = false;
    digitalWrite(BUZZER_PIN, LOW);
    Serial.println("[ADD] timed out");
  }

  if (masterAddingMode && isTimeout(masterAddingStartMillis, MASTER_ADD_TIMEOUT)) {
    masterAddingMode = false;
    if (BUZZER_PIN >= 0) digitalWrite(BUZZER_PIN, LOW);
    Serial.println("[MASTER ADD] timed out");
  }

  if (awaitingDeleteByMaster && isTimeout(masterDeleteStartMillis, MASTER_DELETE_TIMEOUT)) {
    awaitingDeleteByMaster = false;
    Serial.println("[MASTER DELETE] awaiting master timed out");
  }

  // clear web-initiated recovery window if user did not press the button in time
  if (awaitingPanelRecovery && panelRecoveryRequestedMillis > 0 && isTimeout(panelRecoveryRequestedMillis, PANEL_RECOVERY_WINDOW_MS)) {
    awaitingPanelRecovery = false;
    panelRecoveryRequestedMillis = 0;
    Serial.println("[PANEL RECOVERY] web-initiated recovery timed out (no button press)");
  }

  if (masterDeleteMode && isTimeout(masterDeleteStartMillis, MASTER_DELETE_TIMEOUT)) {
    masterDeleteMode = false;
    Serial.println("[MASTER DELETE] armed delete timed out");
  }

  // master-target armed: toggle buzzer 500ms on/off and handle timeout
  if (masterTargetArmed) {
    unsigned long now = millis();
    if (isTimeout(masterMelodyLastToggle, 500)) {
      masterMelodyLastToggle = now;
      masterMelodyState = !masterMelodyState;
      if (BUZZER_PIN >= 0) digitalWrite(BUZZER_PIN, masterMelodyState ? HIGH : LOW);
    }
    if (isTimeout(masterTargetStartMillis, MASTER_DELETE_TIMEOUT)) {
      masterTargetArmed = false;
      if (BUZZER_PIN >= 0) digitalWrite(BUZZER_PIN, LOW);
      Serial.println("[MASTER TARGET] timed out");
    }
  }

  // If we are in master-add mode, toggle buzzer: 1s ON, 200ms OFF repeatedly
  if (addingMode && addingByMaster) {
    unsigned long now = millis();
    // ON for 1000ms, OFF for 200ms
    unsigned long cycle = (masterBuzzState ? 1000 : 200);
    if (isTimeout(masterBuzzLastToggle, cycle)) {
      masterBuzzLastToggle = now;
      masterBuzzState = !masterBuzzState;
      if (BUZZER_PIN >= 0) {
        digitalWrite(BUZZER_PIN, masterBuzzState ? HIGH : LOW);
      }
    }
  }

  // remote learning timeout
  if (remoteLearnMode && isTimeout(remoteLearnStartMillis, REMOTE_LEARN_TIMEOUT)) {
    remoteLearnMode = false;
    Serial.println("[RF] Remote learning timed out");
  }

  rfRemoteLoop();
  rfidLoop();
}
