// Networking besides the talk WebSocket:
//
//   Wi-Fi     up to 8 saved networks (plus the one in secrets.h); joins the
//             strongest one it knows. New ones on the setup page Buddy
//             hosts (portal.h): hold BOOT 3 s, or no known Wi-Fi around for
//             WIFI_SETUP_AFTER_MS.
//   HTTPS     registration, pairing, check-in, guard photos.
//
// DIY edition: no over-the-air updates. Flash new releases over USB.
#pragma once

#include <WiFi.h>
#include <atomic>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include "config.h"
#include "build_settings.h"
#include "root_certs.h"
#include <mbedtls/sha256.h>
#include <bootloader_random.h>
#include <esp_random.h>

namespace net {

// Every HTTPS connection checks the server's certificate against ROOT_CAS
// (root_certs.h), so nobody on the network can pose as the server and catch
// this robot's secret. ALLOW_INSECURE_TLS (secrets.h, development only) turns it off.
inline void secure(WiFiClientSecure& client) {
  client.setHandshakeTimeout(12);  // seconds; the default 120 s froze Buddy on a stalled link
#ifdef ALLOW_INSECURE_TLS
  client.setInsecure();
#else
  client.setCACert(ROOT_CAS);
#endif
}

// ---------------------------------------------------------------------------
// This robot's identity
// ---------------------------------------------------------------------------
// On first boot the robot makes its own random secret and keeps it in flash.
// Its ID is "bot-" and the first 16 hex digits of the secret's SHA-256. It
// registers once with the server, and can talk once its owner has linked it
// to a botacle.com account (pair code) and chosen a plan there.
// Erasing the flash makes a new secret, so the robot becomes a new device
// that has to be linked again.

Preferences authStore;
String regId;          // "bot-..."
String regSecret;      // 64 hex characters
bool registered = false;

String deviceId() { return regId; }

String sha256Hex(const String& text) {
  uint8_t digest[32];
  mbedtls_sha256((const unsigned char*)text.c_str(), text.length(), digest, 0);
  char out[65];
  for (int i = 0; i < 32; i++) snprintf(out + i * 2, 3, "%02x", digest[i]);
  return String(out);
}

// 32 random bytes from the hardware generator. Before Wi-Fi is on, the
// bootloader's entropy source keeps it truly random.
String newSecret() {
  uint8_t bytes[32];
  bootloader_random_enable();
  esp_fill_random(bytes, sizeof(bytes));
  bootloader_random_disable();
  char out[65];
  for (int i = 0; i < 32; i++) snprintf(out + i * 2, 3, "%02x", bytes[i]);
  return String(out);
}

void loadToken() {
  static bool opened = false;
  if (!opened) opened = authStore.begin("auth");
  regSecret = authStore.getString("reg_secret", "");
  if (regSecret.length() != 64) {
    regSecret = newSecret();
    authStore.putString("reg_secret", regSecret);
  }
  regId = "bot-" + sha256Hex(regSecret).substring(0, 16);
  registered = authStore.getString("reg_done", "") == regId;  // registered with the server as this ID
}

String bearer() { return "Bearer " + regSecret; }

// ---------------------------------------------------------------------------
// Saved networks
// ---------------------------------------------------------------------------

constexpr int MAX_SAVED = 8;  // home, work, phone hotspot...
Preferences store;

struct Network {
  String ssid, pass;
};

void loadSaved(Network* out, int& n) {
  n = 0;
  const int count = min((int)store.getUChar("n", 0), MAX_SAVED);
  for (int i = 0; i < count; i++) {
    out[n].ssid = store.getString(("s" + String(i)).c_str(), "");
    out[n].pass = store.getString(("p" + String(i)).c_str(), "");
    if (out[n].ssid.length()) n++;
  }
}

// How many networks Buddy knows (saved here or built into the firmware).
int knownCount() {
  Network list[MAX_SAVED];
  int n;
  loadSaved(list, n);
  return n + (strlen(WIFI_SSID) ? 1 : 0);
}

// Keep existing slots intact and publish a new slot only after both fields are stored.
bool saveNetwork(const String& ssid, const String& pass) {
  const int count = min((int)store.getUChar("n", 0), MAX_SAVED);
  int slot = 0;
  while (slot < count && store.getString(("s" + String(slot)).c_str(), "") != ssid) ++slot;
  if (slot >= MAX_SAVED) return false;
  const String passKey = "p" + String(slot);
  const String ssidKey = "s" + String(slot);
  store.putString(passKey.c_str(), pass);
  if (!store.isKey(passKey.c_str()) || store.getString(passKey.c_str()) != pass) return false;
  if (slot < count) return true;
  if (store.putString(ssidKey.c_str(), ssid) != ssid.length()) return false;
  return store.putUChar("n", count + 1) != 0;
}

void forgetNetwork(const String& ssid) {
  Network list[MAX_SAVED];
  int n;
  loadSaved(list, n);
  int k = 0;
  for (int i = 0; i < n; i++) {
    if (list[i].ssid == ssid) continue;
    store.putString(("s" + String(k)).c_str(), list[i].ssid);
    store.putString(("p" + String(k)).c_str(), list[i].pass);
    k++;
  }
  store.putUChar("n", k);
}

// Password for a network Buddy knows, or false.
bool known(const String& ssid, String& pass) {
  Network list[MAX_SAVED];
  int n;
  loadSaved(list, n);
  for (int i = 0; i < n; i++) {
    if (list[i].ssid == ssid) {
      pass = list[i].pass;
      return true;
    }
  }
  if (ssid == WIFI_SSID) {
    pass = WIFI_PASS;
    return true;
  }
  return false;
}

// ---------------------------------------------------------------------------
// Scanning and joining
// ---------------------------------------------------------------------------

struct Seen {
  String ssid;
  int rssi;
  bool open;
};
Seen seen[12];
int seenCount = 0;

// Scans (blocks 2-4 s); results in seen[], strongest first, no duplicates.
int scan() {
  const int found = WiFi.scanNetworks(false, false);
  seenCount = 0;
  for (int i = 0; i < found && seenCount < 12; i++) {
    const String ssid = WiFi.SSID(i);
    if (!ssid.length()) continue;
    bool dup = false;
    for (int j = 0; j < seenCount; j++) dup |= seen[j].ssid == ssid;
    if (dup) continue;
    seen[seenCount++] = {ssid, WiFi.RSSI(i), WiFi.encryptionType(i) == WIFI_AUTH_OPEN};
  }
  WiFi.scanDelete();
  std::sort(seen, seen + seenCount, [](const Seen& a, const Seen& b) { return a.rssi > b.rssi; });
  return seenCount;
}

// Joins the strongest known network in range (scans first). Non-blocking
// after the scan. Returns the SSID it tries, or "".
String joinBest() {
  scan();
  for (int i = 0; i < seenCount; i++) {
    String pass;
    if (known(seen[i].ssid, pass)) {
      // A join still running (a wrong password, a network gone) makes
      // WiFi.begin() refuse the new one: stop it first.
      if (WiFi.status() != WL_CONNECTED) {
        WiFi.disconnect(false);
        delay(100);
      }
      WiFi.begin(seen[i].ssid.c_str(), pass.c_str());
      return seen[i].ssid;
    }
  }
  return "";
}

// Switches to a network and waits for it (up to 20 s). If it fails, goes
// back to the previous one and returns false.
bool tryJoin(const String& ssid, const String& pass) {
  const String oldSsid = WiFi.SSID();
  String oldPass;
  known(oldSsid, oldPass);
  WiFi.disconnect(false);
  delay(200);
  WiFi.begin(ssid.c_str(), pass.c_str());
  const uint32_t start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 20000) delay(100);
  if (WiFi.status() == WL_CONNECTED) {
    return saveNetwork(ssid, pass);
  }
  WiFi.disconnect(false);
  delay(200);
  if (oldSsid.length()) WiFi.begin(oldSsid.c_str(), oldPass.c_str());
  return false;
}

// ---------------------------------------------------------------------------
// HTTPS to the server
// ---------------------------------------------------------------------------

// GET or POST (body = JPEG) to the server. Returns the HTTP status (or a
// negative error); the reply text goes to `reply`.
int request(const String& path, String& reply, const uint8_t* jpeg = nullptr, size_t len = 0, uint32_t timeoutMs = 15000) {
  WiFiClientSecure client;
  secure(client);
  if (timeoutMs < 12000) client.setHandshakeTimeout(max(3UL, (unsigned long)timeoutMs / 1000));
  HTTPClient http;
  http.setTimeout(timeoutMs);
  http.setConnectTimeout(min(timeoutMs, 5000UL));
  if (!http.begin(client, String("https://") + SERVER_HOST + path)) return -1;
  http.addHeader("Authorization", bearer());
  int status;
  if (jpeg) {
    http.addHeader("Content-Type", "image/jpeg");
    status = http.POST((uint8_t*)jpeg, len);
  } else {
    status = http.GET();
  }
  reply = status > 0 ? http.getString() : http.errorToString(status);
  http.end();
  return status;
}

// POST a JSON body to the server with this robot's password. Returns the HTTP
// status (or a negative error); the reply text goes to `reply`.
int postJson(const String& path, const String& json, String& reply) {
  WiFiClientSecure client;
  secure(client);
  HTTPClient http;
  http.setTimeout(15000);
  if (!http.begin(client, String("https://") + SERVER_HOST + path)) return -1;
  http.addHeader("Authorization", bearer());
  http.addHeader("Content-Type", "application/json");
  const int status = http.POST(json);
  reply = status > 0 ? http.getString() : http.errorToString(status);
  http.end();
  return status;
}

// Background HTTPS: check-ins and command polls run on their own
// task, so loop() (buttons, the countdown bar, alarms) never waits for the
// network. One request at a time; loop() starts it and takes the answer.
// Up to 2.10.x a poll every 20 s blocked loop() for 1-27 s, and a BOOT tap
// made then opened the talk window only afterwards.
namespace bg {
std::atomic<int> state{0};  // 0 free, 1 on the line, 2 answer waiting
int kind = 0, code = 0;
String path, body;
SemaphoreHandle_t go = nullptr;
uint32_t startedMs = 0, tookMs = 0;

void task(void*) {
  for (;;) {
    xSemaphoreTake(go, portMAX_DELAY);
    String reply;
    const uint32_t t0 = millis();
    const int status = request(path, reply, nullptr, 0, BG_HTTP_TIMEOUT_MS);
    tookMs = millis() - t0;
    body = reply;
    code = status;
    state.store(2);
  }
}

bool begin() {
  go = xSemaphoreCreateBinary();
  // Core 1 next to loop(), same priority: Wi-Fi runs on core 0.
  return go && xTaskCreatePinnedToCore(task, "bgnet", 12288, nullptr, 1, nullptr, 1) == pdPASS;
}

bool busy() { return state.load() == 1; }
bool idle() { return state.load() == 0; }

bool start(int what, const String& where) {
  if (!go || state.load() != 0) return false;
  kind = what;
  path = where;
  startedMs = millis();
  state.store(1);
  xSemaphoreGive(go);
  return true;
}

// The answer, once (false while none is waiting).
bool take(int& what, int& status, String& reply) {
  if (state.load() != 2) return false;
  what = kind;
  status = code;
  reply = body;
  body = "";
  state.store(0);
  return true;
}
}  // namespace bg

// Registers this robot once (POST /v1/device/register).
// true when it is registered.
bool ensureRegistered() {
  if (registered) return true;
  WiFiClientSecure client;
  secure(client);
  HTTPClient http;
  http.setTimeout(15000);
  if (!http.begin(client, String("https://") + SERVER_HOST + "/v1/device/register")) return false;
  http.addHeader("Content-Type", "application/json");
  const int status = http.POST("{\"device\":\"" + regId + "\",\"secret\":\"" + regSecret + "\"}");
  http.end();
  if (status != 200) return false;
  registered = true;
  authStore.putString("reg_done", regId);
  return true;
}

void begin() { store.begin("wifi"); }

}  // namespace net
