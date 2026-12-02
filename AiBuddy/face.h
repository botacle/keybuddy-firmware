// OLED screen (128x64), drawn by its own task at ~40 fps so Wi-Fi work
// never makes it stutter.
//
//   eyes        one look per mood; every change eases in smoothly
//   frame       a border around the screen while the talk window is open,
//               with a bar that shrinks as the window's time runs out
//   bottom line the latest event (long text scrolls)
//   expression  happy, sad, love... over the eyes: for a while (set_face),
//               or as the resting look (characters, the pet's mood)
//   overlay     a full screen of text for a while (Wi-Fi list, updates)
//
// The Charm eyes animation will replace these eyes later; the moods stay.
#pragma once

#include <U8g2lib.h>
#include <atomic>
#include "config.h"
#include "board.h"
#include "audio.h"
#include "faces.h"

enum class Mood {
  Offline,     // no Wi-Fi yet
  Idle,        // Wi-Fi up, talk window closed: awake, looking around
  Connecting,
  Waiting,     // talk window open, nobody talking
  Hearing,     // user is talking
  Thinking,
  Speaking,
  Error,
};

inline const char* moodName(Mood mood) {
  switch (mood) {
    case Mood::Offline:    return "OFFLINE";
    case Mood::Idle:       return "IDLE";
    case Mood::Connecting: return "CONNECT";
    case Mood::Waiting:    return "READY";
    case Mood::Hearing:    return "HEARING";
    case Mood::Thinking:   return "THINKING";
    case Mood::Speaking:   return "SPEAKING";
    case Mood::Error:      return "ERROR";
  }
  return "";
}

#if OLED_SH1106
using Oled = U8G2_SH1106_128X64_NONAME_F_HW_I2C;  // on Wire
#else
using Oled = U8G2_SSD1306_128X64_NONAME_F_HW_I2C;
#endif

class Face {
 public:
  // The OLED on Wire (started in setup() on PIN_OLED_SDA / PIN_OLED_SCL).
  bool begin() {
    oled_ = new Oled(U8G2_R0, U8X8_PIN_NONE);
    BusLock lock;
    oled_->setI2CAddress(I2C_ADDR_OLED * 2);
    oled_->setBusClock(OLED_I2C_HZ);
    return oled_->begin();
  }

  // Sends one command to the OLED; true if it answered.
  bool selfTest() {
    BusLock lock;
    Wire.beginTransmission(I2C_ADDR_OLED);
    Wire.write(0x00);  // command stream
    Wire.write(0xAF);  // display on
    return Wire.endTransmission() == 0;
  }

  // Starts drawing on core 0 (the main loop and audio run on core 1).
  void start() { xTaskCreatePinnedToCore(task, "face", 4096, this, 2, nullptr, 0); }

  void setMood(Mood mood) { mood_.store((int)mood); }
  Mood mood() const { return (Mood)mood_.load(); }

  void setEvent(const char* text) {
    portENTER_CRITICAL(&textLock_);
    snprintf(event_, sizeof(event_), "%s", text);
    eventChanged_ = true;
    portEXIT_CRITICAL(&textLock_);
  }

  // left: how much of the talk window is left, 0.0-1.0; < 0 = window closed.
  void setWindow(float left) { window_.store((int)(left * 1000)); }

  // Screen off for power-off; the drawing task stops.
  void off() { off_.store(true); }
  // Screen asleep (at night with nothing going on): fully off (power save),
  // and no frames are drawn. false: back on, the next frame is sent whole.
  void setAsleep(bool asleep) { asleep_.store(asleep); }
  bool asleep() const { return asleep_.load(); }

  // A short look for `ms` milliseconds (alarm, heat, pet),
  // over whatever mood. A held face (below) comes back after it.
  void setExpression(int expr, uint32_t ms) {
    expr_.store(expr);
    exprUntil_.store(millis() + ms);
  }
  // The face the user asked for (set_face): stays for `ms` (0 = until
  // another face is asked for or Buddy restarts). Neutral clears it.
  void holdExpression(int expr, uint32_t ms) {
    held_.store(expr);
    heldForever_.store(expr != 0 && ms == 0);
    heldUntil_.store(millis() + ms);
    exprUntil_.store(0);  // replaces any short look now showing
  }
  // The resting look while idle or waiting (character, pet mood).
  void setBaseExpression(int expr) { baseExpr_.store(expr); }
  int baseExpression() const { return baseExpr_.load(); }

  // Full screen of text: a title and up to 5 lines ('\n' between them).
  // A line that starts with '#' is drawn big and centred (a pairing code).
  void showOverlay(const char* text, uint32_t ms) {
    portENTER_CRITICAL(&textLock_);
    snprintf(overlay_, sizeof(overlay_), "%s", text);
    portEXIT_CRITICAL(&textLock_);
    overlayUntil_.store(millis() + ms);
  }
  void hideOverlay() { overlayUntil_.store(0); }

 private:
  U8G2* oled_ = nullptr;

  // Holds the I2C bus while talking to the OLED.
  struct BusLock {
    BusLock() { xSemaphoreTake(board::i2cLock, portMAX_DELAY); }
    ~BusLock() { xSemaphoreGive(board::i2cLock); }
  };

  std::atomic<int> mood_{(int)Mood::Offline};
  std::atomic<int> window_{-1000};
  std::atomic<bool> off_{false};
  std::atomic<bool> asleep_{false};
  std::atomic<int> expr_{0};
  std::atomic<uint32_t> exprUntil_{0};
  std::atomic<int> baseExpr_{0};
  std::atomic<int> held_{0};
  std::atomic<bool> heldForever_{false};
  std::atomic<uint32_t> heldUntil_{0};
  std::atomic<uint32_t> overlayUntil_{0};
  char overlay_[200] = "";
  bool isOff_ = false;
  portMUX_TYPE textLock_ = portMUX_INITIALIZER_UNLOCKED;
  char event_[128] = "";
  bool eventChanged_ = false;

  // Animated values: `cur` eases toward `target` every frame.
  struct Look {
    float dx = 0, dy = 0;   // where the eyes look
    float w = 24, h = 3;    // eye size
    float mouth = 0;        // mouth height (0 = none)
    float window = 0;       // countdown bar width
  };
  Look cur_;
  float lookX_ = 0, lookY_ = 0;   // idle glances
  uint32_t nextGlance_ = 0;
  uint32_t blinkAt_ = 2000;
  Mood shownMood_ = Mood::Offline;
  uint32_t moodSince_ = 0;
  char shownEvent_[128] = "";
  uint32_t eventSince_ = 0;
  uint8_t sent_[128 * 64 / 8] = {};  // last frame sent to the screen

  static void task(void* self) {
    TickType_t wake = xTaskGetTickCount();
    for (;;) {
      static_cast<Face*>(self)->frame();
      vTaskDelayUntil(&wake, pdMS_TO_TICKS(FRAME_MS));
    }
  }

  static float ease(float from, float to, float rate) { return from + (to - from) * rate; }

  void frame() {
    if (off_.load() || asleep_.load()) {
      if (!isOff_) {
        BusLock lock;
        oled_->setPowerSave(1);
        isOff_ = true;
      }
      return;
    }
    if (isOff_) {  // waking: screen on, and the next frame goes out in full
      BusLock lock;
      oled_->setPowerSave(0);
      isOff_ = false;
      memset(sent_, 0xA5, sizeof(sent_));
    }
    const uint32_t now = millis();
    const Mood mood = this->mood();
    if (mood != shownMood_) {
      shownMood_ = mood;
      moodSince_ = now;
    }
    portENTER_CRITICAL(&textLock_);
    if (eventChanged_) {
      memcpy(shownEvent_, event_, sizeof(shownEvent_));
      eventChanged_ = false;
      eventSince_ = now;
    }
    portEXIT_CRITICAL(&textLock_);

    const Look target = targetFor(mood, now);
    const float rate = 0.25f;  // per frame at 40 fps: settles in ~150 ms
    cur_.dx = ease(cur_.dx, target.dx, rate);
    cur_.dy = ease(cur_.dy, target.dy, rate);
    cur_.w = ease(cur_.w, target.w, rate);
    cur_.h = ease(cur_.h, target.h, rate);
    cur_.mouth = ease(cur_.mouth, target.mouth, 0.45f);
    cur_.window = ease(cur_.window, target.window, 0.2f);

    oled_->clearBuffer();
    if (now < overlayUntil_.load()) {
      overlay();
    } else {
    // Short look > the face the user asked for > the resting look.
    const bool held = held_.load() && (heldForever_.load() || (int32_t)(heldUntil_.load() - now) > 0);
    const int expr = (int32_t)(exprUntil_.load() - now) > 0 ? expr_.load() : held ? held_.load() : baseExpr_.load();
    // A held face stays on in every mood but an error (thinking dots go over it).
    const bool showsExpr = expr != 0 && mood != Mood::Error &&
                           (held || (mood != Mood::Thinking && mood != Mood::Connecting));
    if (mood == Mood::Error) crossEyes();
    else if (showsExpr) expression((Expr)expr, blink(mood, now), now);
    else eyes(cur_.h * blink(mood, now));
    if (cur_.mouth > 0.5f) mouth(cur_.mouth);  // talking: a face's own mouth steps aside (faces.h)
    if (mood == Mood::Thinking) dots(now - moodSince_);
    if (window_.load() >= 0) windowFrame(cur_.window);
    eventLine(now);
    }

    // Most idle frames are identical (eyes resting between glances):
    // skip the I2C transfer then, it is most of the screen's CPU and power.
    uint8_t* pixels = oled_->getBufferPtr();
    if (memcmp(pixels, sent_, sizeof(sent_)) == 0) return;
    memcpy(sent_, pixels, sizeof(sent_));
    BusLock lock;
    oled_->sendBuffer();
  }

  Look targetFor(Mood mood, uint32_t now) {
    Look t;
    const float s = now / 1000.0f;
    const int window = window_.load();
    t.window = window > 0 ? 120.0f * window / 1000 : 0;

    switch (mood) {
      case Mood::Offline:
        t.h = 14; t.w = 20; t.dy = 2;
        break;
      case Mood::Idle:
        glance(now);
        t.h = 20; t.dx = lookX_; t.dy = lookY_;
        break;
      case Mood::Connecting:
        t.h = 16; t.dx = sinf(s * 5.0f) * 10;        // scanning
        break;
      case Mood::Waiting:
        t.h = 24; t.w = 26;                          // window open: looking at you
        break;
      case Mood::Hearing:
        t.h = 24 + audio::micLevel.load() / 24.0f;   // eyes swell with your voice
        t.w = 26; t.dy = -1;
        break;
      case Mood::Thinking:
        t.h = 14; t.dx = 9 + sinf(s * 2.0f) * 3; t.dy = -7;
        break;
      case Mood::Speaking:
        t.h = 18; t.dy = -4;
        t.mouth = 2 + audio::speakLevel.load() / 32.0f;
        break;
      case Mood::Error:
        break;
    }
    return t;
  }

  // Random small glances while idle, so the eyes feel alive.
  void glance(uint32_t now) {
    if (now < nextGlance_) return;
    const int pick = esp_random() % 4;
    lookX_ = pick == 0 ? 0 : (int)(esp_random() % 17) - 8;
    lookY_ = pick == 0 ? 0 : (int)(esp_random() % 7) - 3;
    nextGlance_ = now + 1200 + esp_random() % 2500;
  }

  // Multiplier for eye height: a quick 150 ms close-and-open every few seconds.
  float blink(Mood mood, uint32_t now) {
    if (mood == Mood::Thinking) return 1;
    if (now > blinkAt_ + 150) blinkAt_ = now + 2500 + esp_random() % 3500;
    if (now < blinkAt_) return 1;
    const float p = (now - blinkAt_) / 150.0f;
    return 1 - 0.85f * sinf(p * PI);
  }

  void eyes(float h) {
    const int w = (int)(cur_.w + 0.5f);
    const int height = max(3, (int)(h + 0.5f));
    const int cy = 25 + (int)lroundf(cur_.dy);
    const int r = min(7, max(1, height / 2 - 1));
    for (int cx : {40, 88}) {
      oled_->drawRBox(cx + (int)lroundf(cur_.dx) - w / 2, cy - height / 2, w, height, r);
    }
  }

  // The eyes with an expression. Eye centres x 40 and 88, y ~25.
  void expression(Expr e, float blinkMul, uint32_t now) {
    faces::draw(*oled_, e, (int)lroundf(cur_.dx), (int)lroundf(cur_.dy), blinkMul, now, cur_.mouth > 0.5f);
  }

  // Title + lines of text over the whole screen.
  void overlay() {
    char text[200];
    portENTER_CRITICAL(&textLock_);
    memcpy(text, overlay_, sizeof(text));
    portEXIT_CRITICAL(&textLock_);
    oled_->setFont(u8g2_font_6x10_tr);
    int y = 9;
    char* line = strtok(text, "\n");
    bool title = true;
    while (line && y <= 64) {
      if (line[0] == '#' && !title) {
        oled_->setFont(u8g2_font_10x20_tr);
        oled_->drawStr((128 - oled_->getStrWidth(line + 1)) / 2, y + 9, line + 1);
        oled_->setFont(u8g2_font_6x10_tr);
        y += 20;
        line = strtok(nullptr, "\n");
        continue;
      }
      oled_->drawStr(title ? 2 : 4, y, line);
      if (title) oled_->drawHLine(0, y + 2, 128);
      y += title ? 13 : 10;
      title = false;
      line = strtok(nullptr, "\n");
    }
  }

  void crossEyes() {
    for (int cx : {40, 88}) {
      oled_->drawLine(cx - 8, 17, cx + 8, 33);
      oled_->drawLine(cx + 8, 17, cx - 8, 33);
    }
  }

  void mouth(float h) {
    const int height = max(2, (int)(h + 0.5f));
    oled_->drawRBox(52, 43 - height / 2, 24, height, height > 4 ? 2 : 0);
  }

  void dots(uint32_t t) {
    for (int i = 0; i < 3; i++) {
      const float phase = t / 300.0f - i * 0.6f;
      const int lift = (int)(max(0.0f, sinf(phase)) * 3);
      oled_->drawDisc(56 + i * 8, 44 - lift, 2);
    }
  }

  // Border while the talk window is open; the bottom bar is the time left.
  void windowFrame(float bar) {
    oled_->drawRFrame(0, 0, 128, 64, 4);
    oled_->drawBox(4, 51, (int)bar, 2);
  }

  // Latest event on the bottom line; scrolls if it is wider than the screen.
  void eventLine(uint32_t now) {
    oled_->setFont(u8g2_font_5x7_tr);
    const int width = oled_->getStrWidth(shownEvent_);
    const int room = 120;
    int x = 4;
    if (width > room) {
      const uint32_t t = now - eventSince_;
      const int travel = width + 30;  // gap before the text comes round again
      const int offset = t < 1200 ? 0 : (int)((t - 1200) / 30) % travel;
      x = 4 - offset;
      oled_->setClipWindow(3, 54, 125, 63);
      oled_->drawStr(x + travel, 61, shownEvent_);
    } else {
      x = (128 - width) / 2;
      oled_->setClipWindow(3, 54, 125, 63);
    }
    oled_->drawStr(x, 61, shownEvent_);
    oled_->setMaxClipWindow();
  }
};
