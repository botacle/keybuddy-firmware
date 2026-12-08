// OLED screen (128x64), drawn by its own task at ~40 fps so Wi-Fi work
// never makes it stutter. No border: the eyes use the whole screen.
//
//   eyes        one look per mood; every change eases in smoothly
//   expression  happy, sad, love... (faces.h): for a while (set_face),
//               or as the resting look (characters)
//   bottom area under the eyes, one thing at a time, highest first:
//               talking wave > listening bar > thinking dots >
//               text (events, what you said, Buddy's reply; ~6 s, long
//               text scrolls) > the expression's resting mouth.
//               While text shows, the eyes move up a little.
//   window      a thin bar on the top edge while the talk window is open,
//               shrinking as its time runs out
//   overlay     a full screen of text for a while (Wi-Fi settings, updates)
//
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

  // What a button just did, shown big at the bottom for `ms` (faces.h action()).
  void setAction(const char* text, uint32_t ms = 1500) {
    portENTER_CRITICAL(&textLock_);
    snprintf(action_, sizeof(action_), "%s", text);
    portEXIT_CRITICAL(&textLock_);
    actionUntil_.store(millis() + ms);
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
  char action_[16] = "";
  std::atomic<uint32_t> actionUntil_{0};


  // Animated values: `cur` eases toward `target` every frame.
  struct Look {
    float dx = 0, dy = 0;   // where the eyes look
    float w = 32, h = 25;   // eye size
    float speak = 0;        // talking wave, 0..1
    float mic = 0;          // listening bar, 0..1
    float window = 0;       // talk-window bar width
    float lift = 0;         // 1 = eyes moved up for a text
    float mouth = 0;        // 1 = the expression's mouth fully in
  };
  Look cur_;
  float waveBars_[9] = {};
  float lookX_ = 0, lookY_ = 0;   // idle glances
  uint32_t nextGlance_ = 0;
  uint32_t blinkAt_ = 2000;
  Mood shownMood_ = Mood::Offline;
  uint32_t moodSince_ = 0;
  screen::BottomArea bottom_;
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
    const bool speaking = mood == Mood::Speaking, hearing = mood == Mood::Hearing, thinking = mood == Mood::Thinking;

    char event[sizeof(event_)];
    bool newEvent = false;
    portENTER_CRITICAL(&textLock_);
    if (eventChanged_) {
      memcpy(event, event_, sizeof(event));
      eventChanged_ = false;
      newEvent = true;
    }
    portEXIT_CRITICAL(&textLock_);
    if (newEvent) bottom_.add(event, speaking || hearing || thinking);
    const screen::Bottom area = bottom_.pick(now, speaking, hearing, thinking);

    const bool action = (int32_t)(actionUntil_.load() - now) > 0;
    Look target = targetFor(mood, now);
    target.lift = area == screen::Bottom::Text || action ? 1 : 0;
    const float rate = 0.22f;  // per frame at 40 fps: settles in ~150 ms
    cur_.dx = ease(cur_.dx, target.dx, rate);
    cur_.dy = ease(cur_.dy, target.dy, rate);
    cur_.w = ease(cur_.w, target.w, rate);
    cur_.h = ease(cur_.h, target.h, 0.24f);
    cur_.speak = ease(cur_.speak, target.speak, 0.38f);
    cur_.mic = ease(cur_.mic, target.mic, 0.35f);
    cur_.window = ease(cur_.window, target.window, 0.2f);
    cur_.lift = ease(cur_.lift, target.lift, 0.25f);
    // The mouth leaves at once (never under the wave or a text) and slides back in.
    cur_.mouth = area == screen::Bottom::Mouth ? ease(cur_.mouth, 1, 0.2f) : 0;
    if (area != screen::Bottom::Wave) memset(waveBars_, 0, sizeof(waveBars_));

    oled_->clearBuffer();
    if (now < overlayUntil_.load()) {
      char text[sizeof(overlay_)];
      portENTER_CRITICAL(&textLock_);
      memcpy(text, overlay_, sizeof(text));
      portEXIT_CRITICAL(&textLock_);
      screen::overlay(*oled_, text);
    } else {
      // Short look > the face the user asked for > the resting look.
      const bool held = held_.load() && (heldForever_.load() || (int32_t)(heldUntil_.load() - now) > 0);
      const int expr = (int32_t)(exprUntil_.load() - now) > 0 ? expr_.load() : held ? held_.load() : baseExpr_.load();
      // A held face stays on in every mood but an error (thinking dots go under it).
      const bool showsExpr = expr != 0 && mood != Mood::Error &&
                             (held || (mood != Mood::Thinking && mood != Mood::Connecting));
      const bool text = area == screen::Bottom::Text || action;
      const int dx = (int)lroundf(cur_.dx), dy = (int)lroundf(cur_.dy - cur_.lift * 5);
      if (text) oled_->setClipWindow(0, 0, 128, screen::TEXT_TOP - 2);  // eyes never touch the text
      if (mood == Mood::Error) screen::crossEyes(*oled_);
      else if (showsExpr) faces::draw(*oled_, (Expr)expr, dx, dy, blink(mood, now), now, cur_.mouth);
      else screen::eyes(*oled_, cur_.w, cur_.h * blink(mood, now) * (1 - 0.15f * cur_.lift), dx, dy);
      oled_->setMaxClipWindow();

      switch (area) {
        case screen::Bottom::Wave:   screen::wave(*oled_, waveBars_, cur_.speak, now); break;
        case screen::Bottom::Listen: screen::listening(*oled_, cur_.mic, now); break;
        case screen::Bottom::Dots:   screen::dots(*oled_, now - moodSince_); break;
        case screen::Bottom::Text:   screen::text(*oled_, bottom_.text(), bottom_.shownMs(now)); break;
        case screen::Bottom::Mouth:  break;  // drawn with the expression
      }
      if (action) {
        char label[sizeof(action_)];
        portENTER_CRITICAL(&textLock_);
        memcpy(label, action_, sizeof(label));
        portEXIT_CRITICAL(&textLock_);
        screen::action(*oled_, label);
      }
      if (window_.load() >= 0) screen::windowBar(*oled_, cur_.window);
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
    t.window = window > 0 ? 124.0f * window / 1000 : 0;

    switch (mood) {
      case Mood::Offline:
        t.w = 26; t.h = 16; t.dy = 4;
        break;
      case Mood::Idle:
        glance(now);
        t.h = 25; t.dx = lookX_; t.dy = lookY_;
        break;
      case Mood::Connecting:
        t.w = 28; t.h = 18; t.dx = sinf(s * 5.0f) * 12;   // scanning
        break;
      case Mood::Waiting:
        t.w = 34; t.h = 28; t.dy = -2;                    // window open: looking at you
        break;
      case Mood::Hearing: {
        const float level = min(1.0f, audio::micLevel.load() / 180.0f);
        t.w = 34; t.h = 27 + level * 5; t.dy = -3;       // eyes swell with your voice
        t.mic = 0.25f + level * 0.75f;
        break;
      }
      case Mood::Thinking:
        t.w = 30; t.h = 18; t.dx = 8 + sinf(s * 2.4f) * 3.5f; t.dy = -7;
        break;
      case Mood::Speaking: {
        const float level = min(1.0f, audio::speakLevel.load() / 160.0f);
        t.h = 22; t.dy = -5;
        t.speak = 0.35f + level * 0.65f;
        break;
      }
      case Mood::Error:
        break;
    }
    return t;
  }

  // Random small glances while idle, so the eyes feel alive.
  void glance(uint32_t now) {
    if (now < nextGlance_) return;
    const int pick = esp_random() % 4;
    lookX_ = pick == 0 ? 0 : (int)(esp_random() % 19) - 9;
    lookY_ = pick == 0 ? 0 : (int)(esp_random() % 7) - 3;
    nextGlance_ = now + 1300 + esp_random() % 2600;
  }

  // Multiplier for eye height: a quick 150 ms close-and-open every few seconds.
  float blink(Mood mood, uint32_t now) {
    if (mood == Mood::Thinking) return 1;
    if (now > blinkAt_ + 150) blinkAt_ = now + 2500 + esp_random() % 3500;
    if (now < blinkAt_) return 1;
    const float p = (now - blinkAt_) / 150.0f;
    return 1 - 0.85f * sinf(p * PI);
  }
};
