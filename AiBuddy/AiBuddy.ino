/*
  Key Buddy - DIY firmware for a plain ESP32-S3 board
  Parts: ESP32-S3-DevKitC-1 N16R8 (16 MB flash, 8 MB PSRAM), INMP441 I2S
         microphone, MAX98357A I2S amplifier + small speaker, 0.96" SSD1306
         I2C OLED, and one push button for power/volume. Wiring: README and
         docs/wiring.svg. Your pins: "YOUR WIRING" just below.

  The device only moves audio. It streams the microphone to the Botacle
  server over one WebSocket and plays the audio that comes back. The AI
  itself runs on the server, which needs a linked botacle.com account with
  a plan. This build has no camera.

  Buddy's tools (the AI calls them when you ask): light, face, alarms and
  timers, battery/temperature status, volume, Wi-Fi scan and join. The
  server sends {"type":"tool"}, runTool() answers. Besides talking, Buddy
  checks in with the server every few minutes (clock, the pet's needs),
  watches its chip temperature (heat guard) and rings alarms even offline.
  Updates: flash a newer release over USB (README).

  Buttons
    BOOT  (on the board) tap: open the talk window (connects once). It
          closes by itself after TALK_WINDOW_MS without talk, or when BOOT
          is tapped again. Tap while Buddy is speaking: it stops and listens
          (your turn, same conversation); tap again to close. Hold 3 s:
          Wi-Fi setup network. Tap while an alarm rings: stop it. The screen
          names what each tap did (TALK, YOUR TURN, END TALK, STOP ALARM...).
    PWR   (your button) tap: volume min / mid / max (or stop a ringing
          alarm). Hold POWER_HOLD_MS: sleep. When asleep, hold it to wake.

  Serial monitor (115200): every event is printed with a timestamp, and the
  latest one is shown on the OLED's bottom line. Typing a command and Enter
  works like the buttons: talk, close, vol, off, chime, status, restart;
  "say <text>" talks to Buddy by typing. Type "help" for the rest (alarms,
  light, face, Wi-Fi, battery, diagnostics such as "soundtest").

  Libraries (Library Manager):
    WebSockets by Markus Sattler, U8g2 by oliver, ArduinoJson by Benoit Blanchon
  Board settings (Tools menu): ESP32S3 Dev Module, PSRAM: OPI PSRAM,
    Flash Size: 16MB, Partition Scheme: 16M Flash (3MB APP/9.9MB FATFS),
    USB CDC On Boot: Enabled
*/

// ===========================================================================
// YOUR WIRING: change these to the GPIO numbers you used. -1 = not wired.
// Avoid GPIO 0, 3, 45, 46 (boot pins), 19-20 (USB), 26-37 (flash and PSRAM
// on N16R8 boards) and 43-44 (serial).
// ===========================================================================

// INMP441 microphone (VDD -> 3V3, GND -> GND, L/R -> GND)
#define PIN_MIC_SCK 4
#define PIN_MIC_WS  5
#define PIN_MIC_SD  6
#define MIC_ON_RIGHT 0      // 1 if you tied the mic's L/R pin to 3V3 instead

// MAX98357A amplifier (VIN -> 5V, GND -> GND, speaker on + and -)
#define PIN_AMP_BCLK 15
#define PIN_AMP_LRC  16
#define PIN_AMP_DIN  7
#define PIN_AMP_SD   17     // turns the amp off while quiet (no hiss); -1 = always on

// SSD1306 OLED, I2C (VCC -> 3V3, GND -> GND)
#define PIN_OLED_SDA 8
#define PIN_OLED_SCL 9

// Buttons: each between the GPIO and GND (no resistor needed)
#define PIN_BOOT_KEY 0      // the board's own BOOT button
#define PIN_POWER_KEY 14    // your power/volume button (any of GPIO 1-21)

// Light: the board's RGB LED (GPIO 48 on DevKitC-1 v1.0, GPIO 38 on v1.1),
// or a plain LED with a 330 ohm resistor (set LED_IS_RGB 0).
#define PIN_LED 48
#define LED_IS_RGB 1
#define LED_RGB_LEVEL 24    // RGB brightness, 0-255

// Battery (optional): VBAT through two 100k resistors in series, the middle
// point to PIN_BATTERY (an ADC pin, GPIO 1-10). Charger status (optional):
// a TP4056 module's CHRG pin to PIN_CHARGING.
#define PIN_BATTERY -1
#define BATTERY_DIVIDER 2.0f   // VBAT = pin voltage x this (100k / 100k)
#define PIN_CHARGING -1

// ===========================================================================

#include <WiFi.h>
#include <WebSocketsClient.h>
#include <lwip/sockets.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <esp_sleep.h>
#include <esp_timer.h>
#include <esp_task_wdt.h>
#include <driver/rtc_io.h>

#include "config.h"
#include "build_settings.h"
#include "board.h"
#include "audio.h"
#include "face.h"
#include "health.h"
#include "clock.h"
#include "net.h"
#include "portal.h"

// The talk WebSocket, plus a look at its socket. canSend(): the TCP send
// buffer has room, so a mic frame goes out without waiting. A blocked send
// used to freeze loop() for seconds on a slow link or phone hotspot.
class TalkSocket : public WebSocketsClient {
 public:
  bool canSend() {
    if (!_client.tcp) return false;
    const int fd = _client.tcp->fd();
    if (fd < 0) return false;
    fd_set w;
    FD_ZERO(&w);
    FD_SET(fd, &w);
    timeval none = {0, 0};
    return select(fd + 1, nullptr, &w, nullptr, &none) > 0;
  }
  // Bytes from the server are waiting to be read.
  bool hasData() { return _client.tcp && _client.tcp->available() > 0; }
};
TalkSocket ws;
Face face;

// The package from the website (its name, for the setup page; "" = none).
String planName;

// Talk window: from a BOOT tap until it closes.
struct {
  bool open = false;          // we want the WebSocket up
  bool ready = false;         // the server said "ready"
  bool replyEnded = false;    // got audio_end, waiting for the speaker to drain
  bool socketPending = false; // BOOT came while a check-in was on the line: connect when it is done
  bool muteReply = false;     // BOOT cut Buddy off: drop that reply's late audio until the next audio_start
  uint32_t openedMs = 0;
  uint32_t lastTalkMs = 0;    // the auto-close countdown starts from here
  const char* closeReason = nullptr;  // set from the WebSocket callback, handled in loop()
  char serverError[96] = "";          // last error the server sent, shown when it closes
  bool photoWanted = false;           // the server asked for a photo: answer once ready (no camera)
  bool adpcm = false;                 // reply audio arrives compressed (audio_start says)
  uint32_t replyBytes = 0;            // reply audio received (as PCM), and since when
  uint32_t replyStartMs = 0;
  String pendingText;                 // "say" typed before the window was ready
  bool typed = false;                 // a "say" window: mic muted (room noise would count as talk)
  bool caughtUp = false;              // the words said while connecting were sent
  uint32_t blockedSince = 0;          // the uplink has had no room since then (0 = fine)
  uint32_t droppedMs = 0, blockedMs = 0;  // mic audio dropped as too late; time the uplink was full
  uint32_t sentFrames = 0, sentBytes = 0; // mic frames sent this window
} talk;
audio::AdpcmEncoder micEncoder;

// What a BOOT tap does (bootAction(), bootTap()).
enum class BootAction { StopAlarm, CloseSetup, Talk, YourTurn, EndTalk };

// Things that wait until Buddy has finished speaking (they drop the
// connection): joining another Wi-Fi (serial "join").
struct {
  String wifiSsid, wifiPass;
  uint32_t since = 0;
} later;

uint32_t lastCheckinMs = 0;
uint32_t lastCommandsMs = 0;
uint32_t pendingCheckin = 0;  // a planned check-in: the next window asks the server to speak first
bool checkinSoon = true;   // check in as soon as Wi-Fi is up

// Linking to a website account. The owner gets a pair code at botacle.com
// ("Add a buddy") and types it on Buddy's setup page once Wi-Fi is connected
// (serial: "pair <code>"). Buddy sends it as soon as it is online; the code's
// account becomes Buddy's owner, who then chooses a plan on the website.
struct Link {
  String code;                   // typed, waiting to be sent
  String status;                 // for the setup page: "", "waiting", "linking", "ok", "error"
  String message;
  String access;                 // from the server: "open", "unpaired", "unpaid", "ok" ("" unknown)
  uint32_t linkedMs = 0;         // when it was linked (fast check-ins while a plan is chosen)
  uint32_t shownUntilMs = 0;     // the result stays on the screen until then
  uint32_t lastHintMs = 0;       // "not linked yet" on the screen, now and then
} acct;

// Keeps only what a code can hold (letters, digits); "" if nothing is left.
String cleanCode(const String& typed) {
  String code;
  for (char ch : typed) {
    if (isalnum((unsigned char)ch) && code.length() < 12) code += (char)toupper((unsigned char)ch);
  }
  return code;
}

void queuePairCode(const String& typed) {
  const String code = cleanCode(typed);
  if (code.length() != 6) {
    acct.status = "error";
    acct.message = "That is not a pair code (6 letters and numbers, like K7M-4QX).";
    return;
  }
  acct.code = code;
  acct.status = WiFi.status() == WL_CONNECTED ? "linking" : "waiting";
  acct.message = "";
  logEvent("PAIR", "pair code entered; linking %s", acct.status == "linking" ? "now" : "once online");
}

// A ringing alarm.
struct {
  bool on = false;
  char label[24] = "";
  uint32_t startMs = 0;
} ringing;

// ---------------------------------------------------------------------------
// Event log: serial monitor + bottom line of the OLED
// ---------------------------------------------------------------------------

// logEvent("BTN", "BOOT") prints "[   12.345] BTN   BOOT" and shows "BOOT" on the OLED.
void logEvent(const char* tag, const char* fmt, ...) {
  char text[200];
  va_list args;
  va_start(args, fmt);
  vsnprintf(text, sizeof(text), fmt, args);
  va_end(args);

  const uint32_t ms = millis();
  Serial.printf("[%5lu.%03lu] %-5s %s\n", ms / 1000, ms % 1000, tag, text);
  face.setEvent(text);
}

// Extra detail for the serial monitor only.
void logDetail(const char* fmt, ...) {
  char text[200];
  va_list args;
  va_start(args, fmt);
  vsnprintf(text, sizeof(text), fmt, args);
  va_end(args);
  Serial.printf("              %s\n", text);
}

void setMood(Mood mood) {
  if (mood == face.mood()) return;
  const uint32_t ms = millis();
  Serial.printf("[%5lu.%03lu] %-5s %s -> %s\n", ms / 1000, ms % 1000, "STATE", moodName(face.mood()), moodName(mood));
  face.setMood(mood);
}

// ---------------------------------------------------------------------------
// Talk window
// ---------------------------------------------------------------------------

void onWebSocket(WStype_t type, uint8_t* payload, size_t len);
void startSocket();

void openWindow() {
  if (WiFi.status() != WL_CONNECTED) {
    logEvent("TALK", "no Wi-Fi yet");
    return;
  }
  if (health::heat >= health::Heat::Hot) {
    logEvent("HEAT", "too warm to talk (%.0f C), resting", health::tempC);
    return;
  }
  talk.open = true;
  talk.ready = false;
  talk.replyEnded = false;
  talk.muteReply = false;
  talk.closeReason = nullptr;
  talk.serverError[0] = 0;
  talk.openedMs = talk.lastTalkMs = millis();
  WiFi.setSleep(false);  // full-power radio while talking: lowest latency

  // Record from now on; the buffer keeps what you say while connecting.
  xStreamBufferReset(audio::micBuffer);
  audio::capturing.store(true);

  logEvent("TALK", "window open, connecting");
  logDetail("free heap %u, largest block %u", ESP.getFreeHeap(), heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
  setMood(Mood::Connecting);
  // A check-in or command poll is on the line (its own task, bgnet): two TLS
  // sessions at once can run out of memory, so the socket waits for it (a
  // second or so; at most BG_HTTP_TIMEOUT_MS). The mic records meanwhile.
  talk.socketPending = net::bg::busy();
  if (talk.socketPending) logDetail("waiting for a check-in to finish");
  else startSocket();
}

void startSocket() {
  talk.socketPending = false;
  talk.openedMs = millis();
  String path = "/v1/session?device=" + net::deviceId();
  path += "&codec=adpcm&mic=adpcm";  // reply and mic audio at a quarter of the bytes
  talk.caughtUp = false;
  talk.blockedSince = talk.droppedMs = talk.blockedMs = 0;
  talk.sentFrames = talk.sentBytes = 0;
  micEncoder.reset();
  if (pendingCheckin) {  // opened by Buddy itself: it speaks first about the task
    path += "&checkin=" + String(pendingCheckin);
    pendingCheckin = 0;
  }

  ws.onEvent(onWebSocket);
  ws.setExtraHeaders(("Authorization: " + net::bearer()).c_str());
  // The library also waits this long before its *first* attempt. It never
  // gets to reconnect: a drop closes the window and we stop calling ws.loop().
  ws.setReconnectInterval(100);
  ws.enableHeartbeat(15000, 5000, 2);
#ifdef ALLOW_INSECURE_TLS
  ws.beginSSL(SERVER_HOST, 443, path.c_str());
#else
  ws.beginSslWithCA(SERVER_HOST, 443, path.c_str(), ROOT_CAS);  // the server's certificate is checked (root_certs.h)
#endif
}

void closeWindow(const char* reason) {
  if (!talk.open) return;
  const bool talked = talk.ready;
  logDetail("uplink: %u frames, %u KB; %u ms full, %u ms dropped as too late", talk.sentFrames, talk.sentBytes / 1024,
            talk.blockedMs, talk.droppedMs);
  talk.socketPending = false;
  talk.open = false;
  talk.ready = false;
  talk.replyEnded = false;
  talk.muteReply = false;
  talk.photoWanted = false;
  talk.typed = false;
  audio::capturing.store(false);
  audio::speaker.flush();
  // Wait for the speaker task to drop it (one 20 ms frame at most), so a
  // sound queued right after this (goodbye chime) is not dropped too.
  for (int i = 0; i < 50 && audio::speaker.flushPending(); i++) delay(1);
  audio::endStream();
  // Closed with BOOT: "got it" (a reminder Buddy started is not said again).
  if (talked && !strcmp(reason, "BOOT pressed")) ws.sendTXT("{\"type\":\"dismiss\"}");
  ws.disconnect();
  WiFi.setSleep(true);  // radio naps between beacons while idle: much cooler
  setMood(Mood::Idle);
  logEvent("TALK", "window closed: %s", reason);
}

// The auto-close clock only runs while Buddy waits for you (or shows an
// error), not while you talk or it thinks or speaks.
bool waitingForUser() { return face.mood() == Mood::Waiting || face.mood() == Mood::Error; }

// Fraction of the talk window left, for the countdown bar.
float windowLeft() {
  if (!talk.open) return -1;
  if (!waitingForUser()) return 1;
  return 1.0f - min(1.0f, (millis() - talk.lastTalkMs) / (float)TALK_WINDOW_MS);
}

// Mic audio out, MIC_SEND_MS per WebSocket frame, ADPCM. Never waits for the
// network: a frame goes out only when the socket has room. While the speaker
// plays, mic audio is dropped, not sent: Buddy never hears (and answers)
// itself, and the link is free for the reply coming in.
void sendMic() {
  static int16_t pcm[SAMPLE_RATE * MIC_SEND_MS / 1000];
  static uint8_t packed[4 + sizeof(pcm) / 4 + 1];
  constexpr size_t CHUNK = sizeof(pcm);
  constexpr size_t MAX_LAG = SAMPLE_RATE * 2 * MIC_MAX_LAG_MS / 1000;
  while (talk.ready && !talk.closeReason) {
    size_t have = xStreamBufferBytesAvailable(audio::micBuffer);
    // Behind (the link paused): keep only the newest MIC_MAX_LAG_MS, once the
    // words said while connecting have gone out (caughtUp).
    if (talk.caughtUp && have > MAX_LAG) {
      size_t drop = (have - MAX_LAG) & ~(size_t)1;
      talk.droppedMs += drop / (SAMPLE_RATE * 2 / 1000);
      while (drop) {
        const size_t n = xStreamBufferReceive(audio::micBuffer, pcm, min(drop, CHUNK), 0);
        if (!n) break;
        drop -= n;
      }
      have = xStreamBufferBytesAvailable(audio::micBuffer);
    }
    if (have < CHUNK) {
      talk.caughtUp = true;
      break;
    }
    if (audio::playing()) {
      // Buddy is talking: nothing is sent, so the uplink is not stuck (a
      // block from just before the reply must not close the window mid-answer).
      if (talk.blockedSince) {
        talk.blockedMs += millis() - talk.blockedSince;
        talk.blockedSince = 0;
      }
      xStreamBufferReceive(audio::micBuffer, pcm, CHUNK, 0);
      continue;
    }
    if (!ws.canSend()) {
      if (!talk.blockedSince) talk.blockedSince = millis();
      break;
    }
    if (talk.blockedSince) {
      talk.blockedMs += millis() - talk.blockedSince;
      talk.blockedSince = 0;
    }
    xStreamBufferReceive(audio::micBuffer, pcm, CHUNK, 0);
    if (talk.typed) memset(pcm, 0, CHUNK);
    const size_t n = micEncoder.encode(pcm, CHUNK / 2, packed);
    if (ws.sendBIN(packed, n)) {
      talk.sentFrames++;
      talk.sentBytes += n;
    }
  }
  // Nothing has gone out for a long time: the link is gone or useless. Say so
  // and close, instead of looking like Buddy is listening.
  if (talk.blockedSince && !audio::playing() && millis() - talk.blockedSince > UPLINK_STUCK_MS && !talk.closeReason) {
    talk.closeReason = "Wi-Fi too slow, tap BOOT to try again";
  }
}

void updateWindow() {
  if (!talk.open) return;
  if (talk.socketPending) {  // BOOT came during a check-in: connect once it is done
    if (!net::bg::busy()) startSocket();
    return;
  }
  // Before ws.loop(): after a drop, ws.loop() would start a new connection.
  if (talk.closeReason) {
    closeWindow(talk.closeReason);
    return;
  }
  ws.loop();
  // After BOOT cut Buddy off, the rest of that answer may still be on its
  // way (a minute of audio, all sent ahead). One frame a pass took ~10 s to
  // get through and held back the reply to your next question: read up to
  // 40 ms of it a pass (the loop stays responsive; the link sets the pace).
  for (const uint32_t t0 = millis(); talk.open && talk.muteReply && !talk.closeReason && millis() - t0 < 40 && ws.hasData();) ws.loop();
  if (!talk.open) return;  // closed from inside a callback

  if (talk.closeReason) {
    closeWindow(talk.closeReason);
    return;
  }
  if (!talk.ready && millis() - talk.openedMs > CONNECT_TIMEOUT_MS) {
    closeWindow("server not responding");
    return;
  }

  if (talk.photoWanted && talk.ready) {
    talk.photoWanted = false;
    photoFailed("this Buddy has no camera");
  }

  sendMic();

  // The server sent the whole reply; tell it once the speaker is done.
  if (talk.replyEnded && !audio::playing()) {
    talk.replyEnded = false;
    ws.sendTXT("{\"type\":\"playback_done\"}");
    logDetail("playback done, %u dropouts (%u ms paused, longest %u ms)", audio::underruns.load(),
              audio::pausedMs.load(), audio::longestPauseMs.load());
    talk.lastTalkMs = millis();
    setMood(Mood::Waiting);
  }

  if (waitingForUser() && millis() - talk.lastTalkMs > TALK_WINDOW_MS) {
    closeWindow("no talk, timed out");
  }
}

// ---------------------------------------------------------------------------
// Photos (this build has no camera: it says so when asked)
// ---------------------------------------------------------------------------

// Tells the server (and so Buddy) why there is no photo.
void photoFailed(const char* reason) {
  logEvent("CAM", "%s", reason);
  JsonDocument doc;
  doc["type"] = "photo_failed";
  doc["reason"] = reason;
  String json;
  serializeJson(doc, json);
  ws.sendTXT(json);
}

// ---------------------------------------------------------------------------
// Messages from the server
// ---------------------------------------------------------------------------

void onServerEvent(const char* json, size_t len) {
  JsonDocument doc;
  if (deserializeJson(doc, json, len)) return;
  const char* type = doc["type"] | "";
  // Any real step of a conversation restarts the talk window's countdown;
  // "listening" and "idle" do not (a cough or a door is not talk: the bar
  // goes on from where it was).
  if (strcmp(type, "listening") && strcmp(type, "idle")) talk.lastTalkMs = millis();

  if (!strcmp(type, "ready")) {
    talk.ready = true;
    logEvent("WS", "ready - talk now");
    logDetail("connected in %lu ms, %s, model %s, voice %s", millis() - talk.openedMs,
              (const char*)(doc["character"] | ""), (const char*)(doc["llm"] | ""), (const char*)(doc["voice"] | ""));
    if (doc["note"]) logEvent("NOTE", "%s", (const char*)doc["note"]);
    clk::sync(doc["time"] | 0, doc["utc_offset"] | 0);
    clk::rememberOffset();
    face.setBaseExpression(max(0, exprFromName(doc["face"] | "neutral")));
    sendHello();
    if (talk.pendingText.length()) {
      sendText(talk.pendingText);
      talk.pendingText = "";
    }
    setMood(Mood::Waiting);
  } else if (!strcmp(type, "idle") || !strcmp(type, "interrupted")) {
    // "interrupted" comes after everything left of the answer BOOT cut off
    // (one connection, in order): what follows is new and is played again.
    if (!strcmp(type, "interrupted")) talk.muteReply = false;
    // The server is listening again (after a noise that was not words, or a
    // reply with no sound): waiting for you, the countdown bar runs again.
    if (!audio::playing() && !talk.replyEnded && face.mood() != Mood::Error) setMood(Mood::Waiting);
  } else if (!strcmp(type, "listening")) {
    setMood(Mood::Hearing);
  } else if (!strcmp(type, "transcript")) {
    if (doc["final"]) logEvent("YOU", "%s", (const char*)(doc["text"] | ""));
  } else if (!strcmp(type, "thinking")) {
    setMood(Mood::Thinking);
  } else if (!strcmp(type, "reply_text")) {
    if (talk.muteReply) return;  // the rest of the answer BOOT cut off: not on the screen either
    logEvent("BUDDY", "%s", (const char*)(doc["text"] | ""));
  } else if (!strcmp(type, "audio_start")) {
    talk.muteReply = false;  // a new reply (the one cut off never sends another audio_start)
    talk.replyEnded = false;
    talk.replyBytes = 0;
    talk.replyStartMs = millis();
    talk.adpcm = !strcmp(doc["codec"] | "pcm", "adpcm");
    audio::beginStream(doc["prebuffer_ms"] | PREBUFFER_MS, doc["refill_ms"] | 0);
    setMood(Mood::Speaking);
  } else if (!strcmp(type, "audio_end")) {
    if (talk.muteReply) return;  // the end of the reply BOOT cut off
    talk.replyEnded = true;
    audio::endStream();
    logDetail("received %u ms of audio in %lu ms", talk.replyBytes / (SAMPLE_RATE * 2 / 1000),
              millis() - talk.replyStartMs);
  } else if (!strcmp(type, "turn_done")) {
    JsonObject t = doc["timings"];
    logDetail("reply after %d ms, %d ms of audio", (int)(t["first_audio"] | 0), (int)(t["audio_ms"] | 0));
    if (face.mood() == Mood::Thinking) setMood(Mood::Waiting);  // reply had no audio
  } else if (!strcmp(type, "take_photo")) {
    talk.photoWanted = true;  // taken in updateWindow(), outside this callback
  } else if (!strcmp(type, "tool")) {
    JsonDocument result;
    runTool(doc["name"] | "", doc["args"].as<JsonObject>(), result);
    JsonDocument reply;
    reply["type"] = "tool_result";
    reply["id"] = doc["id"];
    reply["result"] = result;
    String json;
    serializeJson(reply, json);
    ws.sendTXT(json);
  } else if (!strcmp(type, "character")) {
    logEvent("CHAR", "now %s", (const char*)(doc["name"] | "?"));
    face.setBaseExpression(max(0, exprFromName(doc["face"] | "neutral")));
  } else if (!strcmp(type, "pet")) {
    face.setBaseExpression(max(0, exprFromName(doc["face"] | "neutral")));
  } else if (!strcmp(type, "error")) {
    snprintf(talk.serverError, sizeof(talk.serverError), "%s", (const char*)(doc["message"] | "server error"));
    logEvent("ERROR", "%s", talk.serverError);
    setMood(Mood::Error);
  }
}

void onWebSocket(WStype_t type, uint8_t* payload, size_t len) {
  switch (type) {
    case WStype_CONNECTED:
      logEvent("WS", "connected");
      // One connection per window. Left to itself the library reconnects
      // 100 ms after a drop, inside ws.loop(), and a TLS handshake on a
      // stalled link blocks up to 120 s: Buddy froze mid-talk and even PWR
      // did nothing. A drop closes the window instead.
      ws.setReconnectInterval(24UL * 3600 * 1000);
      break;
    case WStype_DISCONNECTED:
      // One connection per window: never retry, close the window instead.
      if (len) logDetail("server said: %.*s", (int)len, (const char*)payload);
      if (talk.open && !talk.closeReason) {
        talk.closeReason = talk.serverError[0] ? talk.serverError : talk.ready ? "connection lost" : "could not connect";
      }
      break;
    case WStype_TEXT:
      onServerEvent((const char*)payload, len);
      break;
    case WStype_BIN:
      if (talk.muteReply) break;  // still on its way when BOOT cut Buddy off
      talk.replyBytes += talk.adpcm ? audio::writeAdpcm(payload, len) : audio::speaker.write(payload, len);
      talk.lastTalkMs = millis();
      break;
    case WStype_ERROR:
      logEvent("WS", "error");
      break;
    default:
      break;
  }
}

// ---------------------------------------------------------------------------
// Tools: Buddy's hands (the server asks, the device does it)
// ---------------------------------------------------------------------------

void setVolume(int level, bool tick);
void updateAmp();
void openWifiSetup(bool byHand);
void activity();  // wakes the screen (screen sleep)
void closeWifiSetup(const char* why);
extern int volumeLevel;
extern Preferences prefs;
extern const char* const volumeNames[];

void sendText(const String& text) {
  JsonDocument doc;
  doc["type"] = "text";
  doc["text"] = text;
  String json;
  serializeJson(doc, json);
  ws.sendTXT(json);
}

// Why the board last started: "power-on", "crash", "brownout"... A crash
// or brownout shows up in the check-in, so the laptop page can tell.
const char* resetName() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON: return "power-on";
    case ESP_RST_SW: return "restart";
    case ESP_RST_DEEPSLEEP: return "wake";
    case ESP_RST_PANIC: return "crash";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT: return "watchdog";
    case ESP_RST_BROWNOUT: return "brownout";
    case ESP_RST_EXT: return "reset pin";
    case ESP_RST_USB: return "usb";
    default: return "other";
  }
}

// Battery, heat, Wi-Fi... as JSON fields (status tool, hello, check-in).
void fillStatus(JsonDocument& out) {
  const health::Battery b = health::battery();
  if (b.percent >= 0) {
    out["battery"] = b.percent;
    out["mv"] = b.mv;
  }
  out["charging"] = b.charging;
  out["temp"] = roundf(health::tempC * 10) / 10;
  out["heat"] = health::heatName(health::heat);
  out["rssi"] = WiFi.RSSI();
  out["fw"] = FIRMWARE_VERSION;
  out["uptime"] = millis() / 1000;
  out["heap"] = ESP.getFreeHeap();
  out["volume"] = volumeNames[volumeLevel];
  out["alarms"] = clk::count();
  out["camera"] = false;
  out["light"] = health::lightName(health::light);
  out["reset"] = resetName();
}

void sendHello() {
  JsonDocument doc;
  doc["type"] = "hello";
  fillStatus(doc);
  String json;
  serializeJson(doc, json);
  ws.sendTXT(json);
}

void runTool(const char* name, JsonObject args, JsonDocument& out) {
  logEvent("TOOL", "%s", name);
  if (!strcmp(name, "set_light")) {
    const char* mode = args["mode"] | "on";
    if (health::setLight(mode)) out["result"] = String("light ") + mode;
    else out["error"] = "mode must be on, off, blink or heartbeat";
  } else if (!strcmp(name, "set_face")) {
    const int e = exprFromName(args["face"] | "");
    if (e < 0) {
      out["error"] = "unknown face";
      return;
    }
    // How long to keep it: 42 s unless the user says (minutes; 0 = until
    // another face, max a day).
    const uint32_t ms = args["minutes"].is<float>()
                            ? (uint32_t)(constrain(args["minutes"].as<float>(), 0.0f, 1440.0f) * 60000)
                            : FACE_HOLD_MS;
    face.holdExpression(e, ms);
    if (!e) out["result"] = "back to the normal face";
    else if (!ms) out["result"] = String("showing ") + EXPR_NAMES[e] + " until asked for another face";
    else out["result"] = String("showing ") + EXPR_NAMES[e] + " for " + String(ms / 1000) + " seconds";
  } else if (!strcmp(name, "set_alarm")) {
    String error;
    const int n = clk::add(args["time"] | "", args["minutes"] | 0.0f, args["label"] | "", error);
    if (!n) {
      out["error"] = error;
      return;
    }
    out["result"] = "alarm " + String(n) + " set for " + clk::hhmm(clk::alarms[n - 1].at) + " (local time)";
    logDetail("alarm %d at %s: %s", n, clk::hhmm(clk::alarms[n - 1].at).c_str(), clk::alarms[n - 1].label);
  } else if (!strcmp(name, "list_alarms")) {
    JsonArray list = out["alarms"].to<JsonArray>();
    for (int i = 0; i < clk::MAX_ALARMS; i++) {
      if (!clk::alarms[i].at) continue;
      JsonObject a = list.add<JsonObject>();
      a["number"] = i + 1;
      a["time"] = clk::hhmm(clk::alarms[i].at);
      a["in_minutes"] = (int)((clk::alarms[i].at - clk::now()) / 60);
      a["label"] = clk::alarms[i].label;
    }
    out["now"] = clk::synced ? clk::hhmm(clk::now()) : "clock not set";
  } else if (!strcmp(name, "cancel_alarm")) {
    out["cancelled"] = clk::cancel(args["number"] | 0);
  } else if (!strcmp(name, "device_status")) {
    fillStatus(out);
    out["note"] = "battery is an estimate from the voltage; temp is the chip, in C";
  } else if (!strcmp(name, "set_volume")) {
    const char* level = args["level"] | "mid";
    const int i = !strcmp(level, "min") ? 0 : !strcmp(level, "max") ? 2 : 1;
    setVolume(i, false);
    out["result"] = String("volume ") + volumeNames[i];
  } else if (!strcmp(name, "install_update")) {
    out["result"] = "This DIY Buddy does not update over the air: its owner flashes new releases over USB (see the GitHub page).";
  } else {
    out["error"] = "unknown tool";
  }
}

// Wi-Fi switch, once Buddy has said its piece.
void runLater() {
  if (!later.wifiSsid.length()) return;
  const bool spoken = !talk.open || (face.mood() == Mood::Waiting && !audio::playing());
  if (!spoken && millis() - later.since < 20000) return;
  if (millis() - later.since < 2500) return;

  if (later.wifiSsid.length()) {
    const String ssid = later.wifiSsid, pass = later.wifiPass;
    later.wifiSsid = later.wifiPass = "";
    closeWindow("switching Wi-Fi");
    logEvent("WIFI", "joining %s", ssid.c_str());
    face.showOverlay(("Wi-Fi\nJoining\n" + ssid).c_str(), 25000);
    const bool ok = net::tryJoin(ssid, pass);
    face.hideOverlay();
    logEvent("WIFI", ok ? "joined %s" : "could not join %s, back on the old one", ssid.c_str());
    if (ok) audio::wifiChime();
  }
}

// ---------------------------------------------------------------------------
// Background jobs: check-in, guard mode, alarms, heat
// ---------------------------------------------------------------------------

String urlEncode(const String& s) {
  String out;
  for (char c : s) {
    if (isalnum((unsigned char)c) || c == '-' || c == '_' || c == '.') out += c;
    else {
      char hex[4];
      snprintf(hex, sizeof(hex), "%%%02X", (uint8_t)c);
      out += hex;
    }
  }
  return out;
}


// Sends the pair code (POST /v1/device/pair). Blocks for a second or two.
void sendPairCode() {
  const String code = acct.code;
  acct.code = "";
  acct.status = "linking";
  if (!net::ensureRegistered()) {
    acct.status = "error";
    acct.message = "Could not reach the server. Check the Wi-Fi and try again.";
    return;
  }
  String reply;
  const int status = net::postJson("/v1/device/pair?device=" + net::deviceId() + "&fw=" FIRMWARE_VERSION, "{\"code\":\"" + code + "\"}", reply);
  JsonDocument doc;
  deserializeJson(doc, reply);
  if (status == 200 && (doc["ok"] | false)) {
    acct.access = doc["access"] | "ok";
    acct.status = "ok";
    acct.linkedMs = millis();
    acct.shownUntilMs = millis() + 12000;
    acct.message = acct.access == "unpaid" ? "Linked! Now choose a plan at " ACCOUNT_SITE "." : "Linked! Buddy is ready to talk.";
    logEvent("PAIR", "linked to a website account (%s)", acct.access.c_str());
    face.showOverlay(acct.access == "unpaid" ? "Linked!\n\nNow choose a plan\nat " ACCOUNT_SITE "\nto start talking."
                                             : "Linked!\n\nYour plan is active.\nTap BOOT to talk.", 12000);
    face.setExpression((int)Expr::Happy, 20000);
    audio::wifiChime();
    updateAmp();
    checkinSoon = true;
  } else {
    acct.status = "error";
    acct.shownUntilMs = millis() + 8000;
    acct.message = status < 0 ? String("No connection to the server. Try again.") : String((const char*)(doc["error"] | "That code did not work."));
    logEvent("PAIR", "code not accepted: %s", acct.message.c_str());
    face.showOverlay(("Code not accepted\n\n" + acct.message.substring(0, 60)).c_str(), 8000);
  }
}

// Background HTTPS jobs (net::bg): what each answer is for.
enum { JOB_CHECKIN = 1, JOB_COMMANDS = 2 };
bool checkinSentCustom = false;  // the check-in on the line carries setup-page changes

// Tells the server how Buddy is, gets the clock, guard mode, the pet's needs
// and update news back. The request runs on the bgnet task; checkInDone()
// takes the answer in loop().
void checkIn() {
  lastCheckinMs = millis();
  checkinSoon = false;
  if (!net::ensureRegistered()) {  // public firmware, first boot: tried again next time
    logDetail("registration with the server failed");
    return;
  }
  JsonDocument status;
  fillStatus(status);
  String path = "/v1/device/state?device=" + net::deviceId();
  for (JsonPair kv : status.as<JsonObject>()) path += "&" + String(kv.key().c_str()) + "=" + urlEncode(kv.value().as<String>());
  // Settings changed on the setup page go to the server (it keeps them).
  const bool sendingCustom = portal::custom.dirty;
  if (sendingCustom) {
    path += "&set_character=" + urlEncode(portal::custom.character) + "&set_mode=" + urlEncode(portal::custom.mode) +
            "&set_name=" + urlEncode(portal::custom.name) + "&set_persona=" + urlEncode(portal::custom.persona) +
            "&set_search=" + portal::custom.search;
  }
  checkinSentCustom = sendingCustom;
  if (!net::bg::start(JOB_CHECKIN, path)) checkinSoon = true;  // another request is on the line: next pass
}

void checkInDone(int code, const String& body) {
  const bool sendingCustom = checkinSentCustom;
  portal::checking = false;
  if (code != 200) {
    logDetail("check-in failed: %d %s (%lu ms)", code, body.substring(0, 80).c_str(), net::bg::tookMs);
    return;
  }
  JsonDocument doc;
  if (deserializeJson(doc, body)) return;
  // The server's settings (also changed by voice or on the laptop page).
  if (sendingCustom) portal::custom.dirty = false;
  if (!portal::custom.dirty) {
    portal::custom.character = doc["character"] | portal::custom.character.c_str();
    portal::custom.mode = doc["mode"] | portal::custom.mode.c_str();
    portal::custom.name = doc["name"] | portal::custom.name.c_str();
    portal::custom.persona = doc["persona"] | portal::custom.persona.c_str();
    portal::custom.search = doc["search"] | portal::custom.search.c_str();
    portal::saveCustom();
  }
  clk::sync(doc["time"] | 0, doc["utc_offset"] | 0);
  clk::rememberOffset();
  // Public firmware: not linked yet -> say how; linked without a plan -> say
  // where to choose one; a plan just started -> say so.
  const String access = doc["access"] | "open";
  const String before = acct.access;
  acct.access = access;
  const bool quiet = talk.open || portal::isOpen() || (int32_t)(millis() - acct.shownUntilMs) < 0;
  if (access == "unpaired" && !quiet && (millis() - acct.lastHintMs > 60000 || !acct.lastHintMs)) {
    acct.lastHintMs = millis();
    face.showOverlay("Not linked yet\nGet a pair code at\n" ACCOUNT_SITE ", then\nhold BOOT 3 s and\nenter it in setup", 15000);
  }
  if (access == "unpaid" && before != "unpaid" && !quiet) {
    logEvent("PLAN", "no active plan: choose one at %s", ACCOUNT_SITE);
    face.showOverlay("Almost ready!\n\nChoose a plan at\n" ACCOUNT_SITE "\nto start talking.", 15000);
  }
  if (access == "ok" && before == "unpaid") {
    logEvent("PLAN", "plan active");
    face.showOverlay("All set!\n\nYour plan is active.\nTap BOOT to talk.", 12000);
    face.setExpression((int)Expr::Happy, 20000);
    audio::wifiChime();
    updateAmp();
  }
  if (doc["pet"].is<JsonObject>()) {
    face.setBaseExpression(max(0, exprFromName(doc["pet"]["face"] | "neutral")));
    if (doc["pet"]["nag"] | false) {
      const char* need = doc["pet"]["need"] | "attention";
      logEvent("PET", !strcmp(need, "food") ? "Pixel is hungry! Tap BOOT" : !strcmp(need, "sleep") ? "Pixel is sleepy, tap BOOT" : "Pixel is bored! Tap BOOT");
      face.setExpression((int)Expr::Sad, 20000);
      audio::chirp();
      updateAmp();
      health::flash(8000);
    }
  } else if (face.baseExpression() && strcmp(doc["character"] | "", "pixel")) {
    // nothing: characters set their own look when a window opens
  }
  planName = doc["plan"]["name"] | "";
  logDetail("checked in: %s, temp %.1f C", clk::synced ? clk::hhmm(clk::now()).c_str() : "?", health::tempC);
}

// What the website chat asked for (light, face, alarms, volume...): fetched
// every COMMANDS_EVERY_MS while idle and run like a conversation's tool
// calls. "checkin": a reminder changed, check in now to get it.
void pollCommands() {
  lastCommandsMs = millis();
  net::bg::start(JOB_COMMANDS, "/v1/device/commands?device=" + net::deviceId() + "&fw=" + FIRMWARE_VERSION);
}

void pollCommandsDone(int code, const String& body) {
  if (code != 200) {
    logDetail("commands failed: %d (%lu ms)", code, net::bg::tookMs);
    return;
  }
  JsonDocument doc;
  if (deserializeJson(doc, body)) return;
  for (JsonObject cmd : doc["commands"].as<JsonArray>()) {
    const char* name = cmd["name"] | "";
    if (!strcmp(name, "checkin")) {
      checkinSoon = true;
      continue;
    }
    if (!strcmp(name, "talk")) {  // a check-in the user planned with Buddy: start talking
      if (talk.open) continue;
      pendingCheckin = cmd["args"]["checkin"] | 0;
      logEvent("CHECKIN", "Buddy starts a check-in (%u)", (unsigned)pendingCheckin);
      openWindow();
      continue;
    }
    logEvent("CHAT", "%s from the website", name);
    JsonDocument result;
    runTool(name, cmd["args"].as<JsonObject>(), result);
  }
}

// Calendar reminders and voice check-ins are spoken, never rung: the
// server sends a "talk" command at their time (pollCommands) and Buddy says
// them. Only alarms and timers the user asked for ring (clock.h).
void startAlarm(const clk::Alarm& a);

void startAlarm(const clk::Alarm& a) {
  ringing.on = true;
  ringing.startMs = millis();
  snprintf(ringing.label, sizeof(ringing.label), "%s", a.label);
  logEvent("ALARM", "%s", a.label[0] ? a.label : "ring ring!");
  health::flash(ALARM_RING_MS);
}

void stopAlarm(const char* why) {
  if (!ringing.on) return;
  ringing.on = false;
  health::lightUntil = millis();  // back to the normal light
  face.setExpression(0, 0);
  logEvent("ALARM", "stopped (%s)", why);
}

void updateAlarms() {
  static uint32_t lastCheck = 0;
  if (millis() - lastCheck >= 1000) {
    lastCheck = millis();
    if (const clk::Alarm* a = clk::due()) startAlarm(*a);
  }
  if (!ringing.on) return;
  if (millis() - ringing.startMs > ALARM_RING_MS) {
    stopAlarm("nobody answered");
    return;
  }
  face.setExpression((int)Expr::Surprised, 2000);
  if (!audio::playing()) audio::alarmTone();
}

void powerOff();
void heatShutdown();

// Chip temperature, every 5 s.
void updateHeat() {
  static uint32_t last = 0;
  if (millis() - last < 5000) return;
  last = millis();
  if (!health::updateHeat()) return;
  switch (health::heat) {
    case health::Heat::Ok:
      logEvent("HEAT", "cool again (%.0f C)", health::tempC);
      break;
    case health::Heat::Warm:
      logEvent("HEAT", "warm (%.0f C)", health::tempC);
      break;
    case health::Heat::Hot:
      logEvent("HEAT", "hot (%.0f C): resting", health::tempC);
      closeWindow("too hot, resting");
      face.setExpression((int)Expr::Dizzy, 15000);
      break;
    case health::Heat::Critical:
      logEvent("HEAT", "too hot (%.0f C): shutting down", health::tempC);
      heatShutdown();
      break;
  }
}

// ---------------------------------------------------------------------------
// Buttons and serial commands
// ---------------------------------------------------------------------------

// Debounced button, read every 5 ms by a timer (sampleButtons), not by
// loop(): loop() blocks for seconds at a time (a check-in or command poll is
// an HTTPS call of up to 15 s), and a quick BOOT tap made while it was
// blocked was never seen. Presses are remembered and handled as soon as
// loop() comes round. A pin of -1 means the button is not wired.
//
// press() reports a Short press on release, or a Long one once it has been
// held long enough. A button already held at boot (PWR, when it is used to
// switch on) only counts after a release.
class Button {
 public:
  enum Press { None, Short, Long };

  Button(int pin, uint32_t longMs) : pin_(pin), longMs_(longMs) {}
  void begin() {
    if (pin_ < 0) return;  // not wired
    pinMode(pin_, INPUT_PULLUP);
    down_ = digitalRead(pin_) == LOW;
    longDone_ = down_;
  }

  // Timer task only.
  void sample(uint32_t now) {
    if (pin_ < 0) return;
    const bool down = digitalRead(pin_) == LOW;
    if (down != down_ && now - changedMs_ >= 30) {
      down_ = down;
      changedMs_ = now;
      if (down) {
        pressedMs_ = now;
        longDone_ = false;
      } else if (!longDone_) {
        shorts_++;
      }
    } else if (down_ && !longDone_ && now - pressedMs_ >= longMs_) {
      longDone_ = true;
      longs_++;
    }
  }

  // loop(): the press made since last time. Several taps made while loop()
  // was blocked count as one (two would open and close the talk window).
  Press press() {
    const uint32_t longs = longs_, shorts = shorts_;
    if (longs != longsSeen_) {
      longsSeen_ = longs;
      shortsSeen_ = shorts;
      return Long;
    }
    if (shorts != shortsSeen_) {
      shortsSeen_ = shorts;
      return Short;
    }
    return None;
  }

 private:
  const int pin_;
  const uint32_t longMs_;
  bool down_ = false;
  bool longDone_ = false;  // the hold was reported (or began at boot)
  uint32_t changedMs_ = 0;
  uint32_t pressedMs_ = 0;
  volatile uint32_t shorts_ = 0, longs_ = 0;  // written by the timer
  uint32_t shortsSeen_ = 0, longsSeen_ = 0;
};

Button bootKey(PIN_BOOT_KEY, 3000);
Button powerKey(PIN_POWER_KEY, POWER_HOLD_MS);

// loop() ran last at this time (it stamps it every pass).
volatile uint32_t loopAliveMs = 0;
void emergencyOff();

void sampleButtons(void*) {
  const uint32_t now = millis();
  bootKey.sample(now);
  powerKey.sample(now);
  // PWR held while loop() is stuck (it would normally sleep after
  // POWER_HOLD_MS): sleep from here, so PWR always works.
  if (PIN_POWER_KEY < 0) return;
  static uint32_t heldSince = 0;
  static bool armed = false;
  if (digitalRead(PIN_POWER_KEY) != LOW) {
    heldSince = 0;
    if (armed) emergencyOff();  // on release, so the release does not wake it at once
    return;
  }
  if (!heldSince) heldSince = now;
  if (!armed && now - heldSince >= POWER_HOLD_MS + 1000 && now - loopAliveMs > 2000) armed = true;
}

// If loop() is stuck this long, the chip restarts by itself instead of
// staying frozen. Longest normal wait in loop(): an HTTPS call (12 s
// handshake + 15 s timeout) or joining Wi-Fi (20 s).
#define LOOP_WATCHDOG_S 60
void startLoopWatchdog() {
  const esp_task_wdt_config_t cfg = {.timeout_ms = LOOP_WATCHDOG_S * 1000, .idle_core_mask = 0, .trigger_panic = true};
  if (esp_task_wdt_reconfigure(&cfg) != ESP_OK) esp_task_wdt_init(&cfg);
  esp_task_wdt_add(nullptr);  // this task: setup() and loop()
}

// Starts the 5 ms button timer (after begin()).
void startButtonTimer() {
  static esp_timer_handle_t timer = nullptr;
  if (timer) return;
  const esp_timer_create_args_t args = {.callback = sampleButtons, .arg = nullptr, .dispatch_method = ESP_TIMER_TASK, .name = "buttons"};
  if (esp_timer_create(&args, &timer) == ESP_OK) esp_timer_start_periodic(timer, 5000);
}

// Buddy is saying its answer (or the speaker is still playing it).
bool buddySpeaking() {
  return talk.open && talk.ready && !talk.muteReply && (face.mood() == Mood::Speaking || talk.replyEnded);
}

// BOOT while Buddy speaks: stop the answer and listen, same conversation.
// The window stays open; the next BOOT (Buddy waiting for you) closes it.
void interruptReply() {
  talk.muteReply = true;
  talk.replyEnded = false;
  audio::speaker.flush();
  for (int i = 0; i < 50 && audio::speaker.flushPending(); i++) delay(1);
  audio::endStream();
  ws.sendTXT("{\"type\":\"interrupt\"}");
  talk.lastTalkMs = millis();
  setMood(Mood::Waiting);
  logEvent("TALK", "Buddy stopped, your turn");
}

// What a BOOT tap does now, as shown on the screen. One place decides, so
// the label always matches the action.
BootAction bootAction() {
  if (ringing.on) return BootAction::StopAlarm;
  if (portal::isOpen()) return BootAction::CloseSetup;
  if (!talk.open) return BootAction::Talk;
  if (buddySpeaking()) return BootAction::YourTurn;
  return BootAction::EndTalk;
}

void bootTap() {
  const BootAction act = bootAction();
  static const char* const labels[] = {"STOP ALARM", "CLOSE SETUP", "TALK", "YOUR TURN", "END TALK"};
  face.setAction(labels[(int)act]);
  logEvent("BTN", "BOOT: %s", labels[(int)act]);
  switch (act) {
    case BootAction::StopAlarm:  stopAlarm("BOOT"); break;
    case BootAction::CloseSetup: closeWifiSetup("BOOT tapped"); break;  // stops pairing too
    case BootAction::Talk:       openWindow(); break;
    case BootAction::YourTurn:   interruptReply(); break;
    case BootAction::EndTalk:    closeWindow("BOOT pressed"); break;
  }
}

// ---------------------------------------------------------------------------
// Volume and power
// ---------------------------------------------------------------------------

const int volumeLevels[] = VOLUME_LEVELS_DB;
const char* const volumeNames[] = {"min", "mid", "max"};
constexpr int VOLUME_COUNT = sizeof(volumeLevels) / sizeof(volumeLevels[0]);
Preferences prefs;
int volumeLevel = VOLUME_COUNT - 1;

void setVolume(int level, bool tick) {
  volumeLevel = constrain(level, 0, VOLUME_COUNT - 1);
  audio::setVolumeDb(volumeLevels[volumeLevel]);
  prefs.putUChar("volume", volumeLevel);
  logEvent("VOL", "%s (%d dB)", volumeLevel < 3 ? volumeNames[volumeLevel] : "", volumeLevels[volumeLevel]);
  if (tick && !audio::playing()) audio::volumeTick();  // never into the middle of a reply
}

void nextVolume() { setVolume((volumeLevel + 1) % VOLUME_COUNT, true); }

// Deep sleep until PWR is pressed (or the RESET button; without a PWR button
// wired, only RESET or unplugging wakes it).
void sleepUntilPowerKey() {
  Serial.flush();
  if (PIN_POWER_KEY >= 0) {
    rtc_gpio_pullup_en((gpio_num_t)PIN_POWER_KEY);
    esp_sleep_enable_ext0_wakeup((gpio_num_t)PIN_POWER_KEY, 0);
  }
  esp_deep_sleep_start();
}

// Sleep from the button timer while loop() is stuck: no chime, no screen.
void emergencyOff() {
  Serial.println("[PWR] loop stuck: going to sleep from the button timer");
  sleepUntilPowerKey();
}

void powerOff() {
  logEvent("PWR", "powering off");
  closeWindow("power off");
  setMood(Mood::Offline);
  audio::byeChime();
  board::speakerAmp(true);
  delay(700);  // let the chime play
  board::speakerAmp(false);
  face.off();
  delay(100);
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  board::led(false);

  // Wait for PWR to be let go, so the release does not wake it at once.
  if (PIN_POWER_KEY >= 0) while (digitalRead(PIN_POWER_KEY) == LOW) delay(10);
  delay(50);
  sleepUntilPowerKey();
}

// Overheated: like power-off, but on USB it wakes again by itself after
// HEAT_SLEEP_MIN minutes to cool down (or with PWR).
void heatShutdown() {
  closeWindow("too hot");
  face.showOverlay("Too hot!\n\nCooling down.\nBack in a while.", 3000);
  delay(2500);
  face.off();
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  board::led(false);
  Preferences p;
  p.begin("buddy");
  p.putUInt("heatOffs", p.getUInt("heatOffs", 0) + 1);  // reported at the next start
  p.end();
  delay(50);
  esp_sleep_enable_timer_wakeup((uint64_t)HEAT_SLEEP_MIN * 60 * 1000000ULL);
  sleepUntilPowerKey();
}

// Woken from power-off by PWR: only a hold counts, so a bump does not
// turn Buddy on.
void checkWakeHold() {
  if (PIN_POWER_KEY < 0 || esp_sleep_get_wakeup_cause() != ESP_SLEEP_WAKEUP_EXT0) return;
  rtc_gpio_deinit((gpio_num_t)PIN_POWER_KEY);
  pinMode(PIN_POWER_KEY, INPUT_PULLUP);
  const uint32_t start = millis();
  while (digitalRead(PIN_POWER_KEY) == LOW) {
    if (millis() - start >= WAKE_HOLD_MS) return;  // held: power on
    delay(10);
  }
  sleepUntilPowerKey();  // just a tap
}

void restart() {
  logEvent("PWR", "restarting...");
  closeWindow("restart");
  delay(400);  // let the screen show it
  ESP.restart();
}

void logStatus() {
  logEvent("INFO", "%s", moodName(face.mood()));
  logDetail("Wi-Fi %s, %d dBm, ip %s", WiFi.SSID().c_str(), WiFi.RSSI(), WiFi.localIP().toString().c_str());
  logDetail("talk window %s, ready %d", talk.open ? "open" : "closed", talk.ready);
  logDetail("free heap %u, largest block %u, psram free %u", ESP.getFreeHeap(),
            heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL), ESP.getFreePsram());
  logDetail("chip %.1f C (%s), cpu %u MHz, up %lu s, volume %d dB", health::tempC, health::heatName(health::heat),
            getCpuFrequencyMhz(), millis() / 1000, volumeLevels[volumeLevel]);
  const health::Battery b = health::battery();
  logDetail("battery %d%% (%d mV, adc %d), charge pin %d -> %s", b.percent, b.mv, b.raw, b.chgPin,
            b.charging ? "charging" : "not charging");
  logDetail("firmware %s, clock %s, %d alarms, light %s", FIRMWARE_VERSION,
            clk::synced ? clk::hhmm(clk::now()).c_str() : "not set", clk::count(),
            health::lightName(health::light));
  logDetail("id %s, %s, account %s", net::deviceId().c_str(),
            "DIY (own secret)",
            acct.access.length() ? acct.access.c_str() : "?");
}

// "say <text>": talk by typing (opens the window if needed).
void say(const String& text) {
  talk.typed = true;
  if (talk.ready) sendText(text);
  else {
    talk.pendingText = text;
    if (!talk.open) openWindow();
  }
}

void serialHelp() {
  logDetail("boot (= a BOOT tap), talk, close, say <text>, vol, off, chime, status, restart");
  logDetail("alarms, alarm <HH:MM|+min> [label], cancel <n|0>, light <on|off|blink|heartbeat>, face <name>");
  logDetail("wifi (scan), join <ssid>|<password>, forget <ssid>, setup (Wi-Fi setup network)");
  logDetail("checkin, heat, heatsim <C>, battery");
  logDetail("pair <code> (link Buddy to a website account with a pair code from " ACCOUNT_SITE ")");
  logDetail("screen on|off|auto (screen sleep: off after 15 quiet minutes)");
  logDetail("diagnostics: soundtest, scan");
}

bool runSerialExtra(const String& line) {
  const int sp = line.indexOf(' ');
  const String cmd = sp > 0 ? line.substring(0, sp) : line;
  const String arg = sp > 0 ? line.substring(sp + 1) : "";
  JsonDocument args, out;
  if (cmd == "say") say(arg);
  else if (cmd == "boot") bootTap();  // same as a BOOT tap (tests)
  else if (cmd == "alarms") {
    runTool("list_alarms", args.to<JsonObject>(), out);
    serializeJson(out, Serial);
    Serial.println();
  } else if (cmd == "alarm") {
    const int sp2 = arg.indexOf(' ');
    const String when = sp2 > 0 ? arg.substring(0, sp2) : arg;
    if (when.startsWith("+")) args["minutes"] = when.substring(1).toFloat();
    else args["time"] = when;
    args["label"] = sp2 > 0 ? arg.substring(sp2 + 1) : "";
    runTool("set_alarm", args.as<JsonObject>(), out);
    serializeJson(out, Serial);
    Serial.println();
  } else if (cmd == "cancel") {
    args["number"] = arg.toInt();
    runTool("cancel_alarm", args.as<JsonObject>(), out);
    serializeJson(out, Serial);
    Serial.println();
  } else if (cmd == "light") {
    args["mode"] = arg;
    runTool("set_light", args.as<JsonObject>(), out);
  } else if (cmd == "face") {
    args["face"] = arg;
    runTool("set_face", args.as<JsonObject>(), out);
  } else if (cmd == "wifi") {
    const int n = net::scan();
    for (int i = 0; i < n; i++) logDetail("%4d dBm %s%s", net::seen[i].rssi, net::seen[i].ssid.c_str(), net::seen[i].open ? " (open)" : "");
  } else if (cmd == "join") {
    const int bar = arg.indexOf('|');
    later.wifiSsid = bar > 0 ? arg.substring(0, bar) : arg;
    later.wifiPass = bar > 0 ? arg.substring(bar + 1) : "";
    later.since = millis() - 3000;
  } else if (cmd == "forget") {
    net::forgetNetwork(arg);
    logDetail("forgot %s", arg.c_str());
  } else if (cmd == "setup") {
    openWifiSetup(true);
  } else if (cmd == "checkin") {
    checkIn();
  } else if (cmd == "heat") {
    logDetail("chip %.1f C now %.1f C, level %s (warn %d, hot %d, off %d)", health::tempC, temperatureRead(),
              health::heatName(health::heat), HEAT_WARN_C, HEAT_HOT_C, HEAT_SHUTDOWN_C);
  } else if (cmd == "heatsim") {  // test the heat guard: "heatsim 80" for 2 minutes, "heatsim 0" ends it
    health::simulatedC = arg.toFloat();
    health::simulatedUntil = millis() + 120000;
    logDetail("pretending the chip is at %.0f C for 2 minutes", health::simulatedC);
  } else if (cmd == "battery") {
    for (int i = 0; i < 3; i++) {
      const health::Battery b = health::battery();
      logDetail("adc %d -> %d mV, %d%%, charge pin %d", b.raw, b.mv, b.percent, b.chgPin);
      delay(200);
    }
  } else if (cmd == "help") serialHelp();
  else return false;
  return true;
}

// Screen sleep (config.h): off after 15 quiet minutes; anything happening
// wakes it. screenMode: 0 auto, 1 always on, 2 off now (serial).
uint32_t lastActivityMs = 0;
int screenMode = 0;
void activity() { lastActivityMs = millis(); }

void readSerialCommand() {
  static String line;
  while (Serial.available()) {
    const char c = Serial.read();
    if (c != '\n' && c != '\r') {
      if (line.length() < 300) line += c;
      continue;
    }
    line.trim();
    if (runSerialExtra(line)) {}
    else if (line == "talk") { if (!talk.open) openWindow(); }
    else if (line == "close") closeWindow("serial command");
    else if (line == "vol") nextVolume();
    else if (line == "off") powerOff();
    else if (line == "scan") scanI2c();
    else if (line == "soundtest") soundTest();
    else if (line == "chime") audio::wifiChime();
    else if (line == "status") logStatus();
    else if (line.startsWith("pair ")) queuePairCode(line.substring(5));
    else if (line == "screen on" || line == "screen off" || line == "screen auto") {
      screenMode = line == "screen on" ? 1 : line == "screen off" ? 2 : 0;
      activity();
      logDetail("screen: %s", line.substring(7).c_str());
    }
    else if (line == "restart") restart();
    else if (line.length()) serialHelp();
    line = "";
  }
}

// Plays a tone and listens for it with the mic: checks the speaker, the
// amplifier and the mic in one go, without anyone listening.
void soundTest() {
  auto peakFor = [](uint32_t ms) {
    static int16_t samples[FRAME_SAMPLES];
    int peak = 0;
    const uint32_t until = millis() + ms;
    while (millis() < until) {
      const size_t got = xStreamBufferReceive(audio::micBuffer, samples, sizeof(samples), pdMS_TO_TICKS(50));
      for (size_t i = 0; i < got / 2; i++) peak = max(peak, abs((int)samples[i]));
    }
    return peak;
  };
  const bool wasCapturing = audio::capturing.load();
  xStreamBufferReset(audio::micBuffer);
  audio::capturing.store(true);
  board::speakerAmp(true);
  const int quiet = peakFor(400);
  audio::silence(100);
  audio::note(1000.0f, 600, 0.5f);
  audio::endStream();
  int played = 0;  // loudest level the speaker task sent out while the tone ran
  const uint32_t until = millis() + 700;
  static int16_t samples[FRAME_SAMPLES];
  int tone = 0;
  while (millis() < until) {
    played = max(played, (int)audio::speakLevel.load());
    const size_t got = xStreamBufferReceive(audio::micBuffer, samples, sizeof(samples), pdMS_TO_TICKS(20));
    for (size_t i = 0; i < got / 2; i++) tone = max(tone, abs((int)samples[i]));
  }
  audio::capturing.store(wasCapturing);
  logDetail("sound test: mic peak %d quiet, %d with the tone (%s)", quiet, tone,
            tone > quiet * 2 && tone > 3000 ? "speaker and mic work" : "NOT HEARD (speaker plugged in? quiet room?)");
  logDetail("  speaker task level %d/255, volume %d dB", played, volumeLevels[volumeLevel]);
}

// Lists every device that answers on the I2C bus.
void scanI2c() {
  String found;
  {
    board::I2cGuard guard;
    for (uint8_t addr = 1; addr < 0x78; addr++) {
      Wire.beginTransmission(addr);
      if (Wire.endTransmission() == 0) found += String(" 0x") + String(addr, HEX);
    }
  }
  logDetail("i2c:%s", found.length() ? found.c_str() : " nothing");
}

// ---------------------------------------------------------------------------

void fail(const char* what) {
  logEvent("ERROR", "%s failed", what);
  setMood(Mood::Error);
  for (;;) delay(1000);
}

void setup() {
  Serial.begin(115200);
  // Never wait on the serial port: if USB is plugged in but nobody reads,
  // each log line would stall the loop (and the reply audio) for 250 ms.
  // Unread log lines are dropped instead.
  Serial.setTxTimeoutMs(0);
  delay(300);
  Serial.println("\n=== Key Buddy ===");
  checkWakeHold();
  bootKey.begin();
  powerKey.begin();
  startButtonTimer();
  startLoopWatchdog();
  prefs.begin("buddy");
  volumeLevel = min((int)prefs.getUChar("volume", VOLUME_COUNT - 1), VOLUME_COUNT - 1);
  clk::begin();
  if (!net::bg::begin()) Serial.println("[boot] background network task failed");
  net::begin();
  net::loadToken();
  portal::loadCustom();
  portal::hooks.volume = [] { return volumeLevel; };
  portal::hooks.setVolume = [](int level) { setVolume(level, true); };
  portal::hooks.checkNow = [] { checkinSoon = true; };
  portal::hooks.prefsChanged = [] { checkinSoon = true; };
  portal::hooks.plan = [] { return planName; };
  portal::hooks.pairCode = [](const String& code) { queuePairCode(code); };
  portal::hooks.linkStatus = [] { return acct.status; };
  portal::hooks.linkMessage = [] { return acct.message; };
  portal::hooks.linkAccess = [] { return acct.access; };

  Wire.begin(PIN_OLED_SDA, PIN_OLED_SCL, OLED_I2C_HZ);
  board::beginLed();

  if (!face.begin()) Serial.println("[boot] OLED not found (check wiring, and I2C_ADDR_OLED in config.h)");
  Serial.printf("[boot] OLED test write %s\n", face.selfTest() ? "ok" : "FAILED");
  face.start();
  logEvent("BOOT", "starting (%s), firmware %s, id %s", resetName(), FIRMWARE_VERSION, net::deviceId().c_str());

  if (!psramFound()) fail("PSRAM (Tools > PSRAM: OPI)");
  audio::setVolumeDb(volumeLevels[volumeLevel]);
  if (!board::beginSpeaker()) fail("I2S speaker (check PIN_AMP_*)");
  if (!board::beginMic()) fail("I2S microphone (check PIN_MIC_*)");
  if (!audio::begin()) fail("audio buffers");

  if (const uint32_t offs = prefs.getUInt("heatOffs", 0)) logDetail("heat shutdowns so far: %u", offs);
  health::updateHeat();

  WiFi.mode(WIFI_STA);
  WiFi.setSleep(true);   // modem sleep while idle; off during a talk window
  WiFi.setAutoReconnect(true);
  String ssid = net::joinBest();
  if (!ssid.length() && strlen(WIFI_SSID)) {
    ssid = WIFI_SSID;
    WiFi.begin(WIFI_SSID, WIFI_PASS);
  }
  if (ssid.length()) logEvent("WIFI", "joining %s", ssid.c_str());
  else logEvent("WIFI", net::knownCount() ? "no saved network in range" : "no Wi-Fi saved yet: opening setup");
}

// The setup page (portal.h): Buddy becomes the "Buddy-Setup" network.

void openWifiSetup(bool byHand) {
  if (portal::isOpen()) return;
  closeWindow("Wi-Fi setup");
  portal::open(byHand);
  logEvent("WIFI", "setup: join %s, open 192.168.4.1", WIFI_SETUP_AP);
}

void closeWifiSetup(const char* why) {
  if (!portal::isOpen()) return;
  portal::close();
  face.hideOverlay();
  logEvent("WIFI", "setup closed (%s)", why);
}

// The steps on the screen while setup is open (21 characters a line).
void setupScreen() {
  static uint32_t last = 0;
  if (millis() - last < 1000) return;
  last = millis();
  String text;
  if (!portal::visitors()) {
    text = "Wi-Fi settings\nJoin " WIFI_SETUP_AP "\nPassword:\n" + String(portal::hotspotPassword) + "\nSave Wi-Fi or pair\nOpen 192.168.4.1";
  } else if (acct.status == "linking" || acct.status == "waiting") {
    text = "Linking to your\naccount...";
  } else if (acct.status == "ok" && (int32_t)(millis() - acct.shownUntilMs) < 0) {
    text = acct.access == "unpaid" ? String("Linked!\nNow choose a plan\nat " ACCOUNT_SITE "\nTap Done on the page") : String("Linked!\nYour plan is active\nTap Done on the page");
  } else if (acct.status == "error" && (int32_t)(millis() - acct.shownUntilMs) < 0) {
    text = "Pair code not\naccepted. Check it\non the setup page";
  } else if (portal::joinResult == "joining") {
    text = "Joining Wi-Fi\n" + portal::joinSsid.substring(0, 21) + "\nplease wait...";
  } else if (portal::joinResult == "ok") {
    text = acct.access == "ok" || acct.access == "unpaid" ? "Connected!\n" + portal::joinSsid.substring(0, 21) + "\nTap Done on the page"
                                                          : "Connected!\n" + portal::joinSsid.substring(0, 21) + "\nNow type the pair\ncode on the page";
  } else if (portal::joinResult == "failed") {
    text = "Could not join\n" + portal::joinSsid.substring(0, 21) + "\nCheck the password\non the setup page";
  } else {
    text = "Setup: connected!\nOpen 192.168.4.1\non your phone.\nTap BOOT to close";
  }
  face.showOverlay(text.c_str(), 3000);
}

// Rejoins known networks; runs the setup page; opens it when no known
// network is around for WIFI_SETUP_AFTER_MS.
void updateWifi(bool online) {
  static uint32_t offlineSince = 0, lastTry = 0;
  if (portal::isOpen()) {
    portal::service();
    setupScreen();
    if (portal::closeAsked) closeWifiSetup("Done tapped");
    else if (millis() - portal::lastUseMs > 600000) closeWifiSetup("10 minutes unused");
    // Opened because Buddy was offline, and it found a known network by
    // itself before anyone came: not needed any more.
    else if (online && !portal::openedByHand && !portal::everVisited) closeWifiSetup("back online");
  }
  if (online) {
    offlineSince = 0;
    return;
  }
  if (!offlineSince) offlineSince = lastTry = millis();
  // No network saved at all (a new board): setup at once, not after a minute.
  const uint32_t wait = net::knownCount() ? WIFI_SETUP_AFTER_MS : 3000;
  if (!portal::isOpen() && millis() - offlineSince > wait) openWifiSetup(false);
  // Try the other networks Buddy knows (not while a join from the page runs).
  if (millis() - lastTry > 30000 && portal::joinResult != "joining" && portal::visitors() == 0) {
    lastTry = millis();
    const String ssid = net::joinBest();
    if (ssid.length()) logDetail("trying %s", ssid.c_str());
  }
}

// Amplifier on only while there is sound to play or a window is open.
// Call it right after queueing a sound if something slow comes next.
void updateAmp() {
  static bool ampOn = false;
  const bool wantAmp = talk.open || audio::playing();
  if (wantAmp != ampOn) {
    ampOn = wantAmp;
    board::speakerAmp(ampOn);
  }
}


// Radio: while the screen sleeps it wakes every 3rd router beacon (~0.3 s)
// instead of every one. A talk window turns power save off (openWindow).
void updatePower() {
  const bool busy = talk.open || ringing.on || portal::isOpen() || audio::playing() || !net::bg::idle() || WiFi.status() != WL_CONNECTED;
  static int ps = -1;
  if (talk.open || WiFi.status() != WL_CONNECTED) { ps = -1; return; }  // talk: power save off
  const int want = face.asleep() && !busy ? WIFI_PS_MAX_MODEM : WIFI_PS_MIN_MODEM;
  if (want != ps) {
    WiFi.setSleep((wifi_ps_type_t)want);
    static bool saidDeep = false;  // logged when the screen falls asleep or wakes, not around every poll
    if (face.asleep() != saidDeep) {
      saidDeep = face.asleep();
      logDetail("wifi power save %s", saidDeep ? "deep (every 3rd beacon)" : "light");
    }
    ps = want;
  }
}

void updateScreen() {
  const bool busy = talk.open || ringing.on || portal::isOpen() || acct.status == "linking" || audio::playing() || !net::bg::idle();
  if (busy) activity();
  bool sleep = false;
  if (screenMode == 2) sleep = !busy;
  else if (screenMode == 0) sleep = millis() - lastActivityMs > SCREEN_SLEEP_AFTER_MS;
  if (sleep != face.asleep()) {
    face.setAsleep(sleep);
    logDetail(sleep ? "screen off (15 minutes with nothing going on)" : "screen on");
  }
}

void loop() {
  loopAliveMs = millis();
  esp_task_wdt_reset();
  static bool online = false;
  if ((WiFi.status() == WL_CONNECTED) != online) {
    online = !online;
    if (online) {
      logEvent("WIFI", "connected - tap BOOT to talk");
      logDetail("%s, %d dBm, ip %s", WiFi.SSID().c_str(), WiFi.RSSI(), WiFi.localIP().toString().c_str());
      setMood(Mood::Idle);
      checkinSoon = true;
      if (WIFI_CHIME) audio::wifiChime();
    } else {
      closeWindow("Wi-Fi lost");
      logEvent("WIFI", "lost, rejoining");
      setMood(Mood::Offline);
    }
  }

  updateWindow();
  updateWifi(online);
  updateHeat();
  updateAlarms();
  health::updateLight();
  runLater();

  updateAmp();  // before the jobs below: they block, and a chime queued above must be heard

  // Background jobs: the HTTPS part runs on the bgnet task (never blocks
  // here); answers are handled in this loop. New ones only while not talking.
  {
    int kind, code;
    String body;
    if (net::bg::take(kind, code, body)) {
      if (kind == JOB_CHECKIN) checkInDone(code, body);
      else if (kind == JOB_COMMANDS) pollCommandsDone(code, body);
    }
  }
  if (online && !talk.open && !ringing.on && net::bg::idle()) {
    // Just linked and waiting for a plan: check in often, so Buddy hears of it soon.
    const bool waitingForPlan = acct.access == "unpaid" && acct.linkedMs && millis() - acct.linkedMs < PLAN_WAIT_MS;
    if (acct.code.length()) sendPairCode();
    else if (checkinSoon || millis() - lastCheckinMs > (waitingForPlan ? PLAN_WAIT_CHECKIN_MS : CHECKIN_EVERY_MS)) checkIn();
    else if (millis() - lastCommandsMs > (face.asleep() ? COMMANDS_ASLEEP_MS : COMMANDS_EVERY_MS)) pollCommands();
  }

  updateScreen();
  updatePower();

  switch (bootKey.press()) {
    case Button::Short:
      activity();
      bootTap();
      break;
    case Button::Long:
      activity();
      face.setAction("WI-FI SETUP");
      logEvent("BTN", "BOOT held");
      openWifiSetup(true);
      break;
    default:
      break;
  }
  switch (powerKey.press()) {
    case Button::Short:
      activity();
      if (ringing.on) stopAlarm("PWR");
      else nextVolume();
      break;
    case Button::Long:
      powerOff();
      break;
    default:
      break;
  }
  readSerialCommand();

  face.setWindow(windowLeft());
  delay(talk.open || audio::playing() ? 1 : 5);  // idle: fewer wake-ups (BOOT is read by a timer)
}
