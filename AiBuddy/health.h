// Buddy's body: battery level (optional), chip temperature (with the heat
// guard) and its LED, which Buddy can switch by voice.
#pragma once

#include "config.h"
#include "board.h"

namespace health {

// ---------------------------------------------------------------------------
// Battery
// ---------------------------------------------------------------------------

struct Battery {
  int mv = -1;        // battery voltage, -1 = unknown
  int percent = -1;
  bool charging = false;
  int raw = -1;       // ADC pin millivolts, for calibration
  int chgPin = -1;    // charger status pin level, for calibration
};

// Li-ion voltage -> charge, resting voltages (mV, %).
inline int percentFor(int mv) {
  static const int table[][2] = {{4180, 100}, {4100, 92}, {4000, 82}, {3900, 70}, {3800, 55},
                                 {3740, 42}, {3680, 30}, {3620, 18}, {3550, 9}, {3450, 3}, {3300, 0}};
  if (mv >= table[0][0]) return 100;
  for (size_t i = 1; i < sizeof(table) / sizeof(table[0]); i++) {
    if (mv >= table[i][0]) {
      const int v0 = table[i][0], v1 = table[i - 1][0], p0 = table[i][1], p1 = table[i - 1][1];
      return p0 + (p1 - p0) * (mv - v0) / (v1 - v0);
    }
  }
  return 0;
}

// Battery voltage through a divider on PIN_BATTERY (-1 = no battery wired:
// unknown). Charging is known only if the charger's status pin is wired to
// PIN_CHARGING (TP4056 "CHRG": pulled low while charging).
Battery battery() {
  Battery b;
  if (PIN_BATTERY >= 0) {
    long sum = 0;
    for (int i = 0; i < 4; i++) sum += analogReadMilliVolts(PIN_BATTERY);
    b.raw = sum / 4;
    b.mv = (int)(b.raw * BATTERY_DIVIDER);
    if (b.mv > 2500) b.percent = percentFor(b.mv);  // below that nothing is connected
    else b.mv = -1;
  }
  if (PIN_CHARGING >= 0) {
    pinMode(PIN_CHARGING, INPUT_PULLUP);
    b.chgPin = digitalRead(PIN_CHARGING);
    b.charging = b.chgPin == LOW;
  }
  return b;
}

// ---------------------------------------------------------------------------
// Heat
// ---------------------------------------------------------------------------

enum class Heat { Ok, Warm, Hot, Critical };

float tempC = 0;  // smoothed chip temperature
Heat heat = Heat::Ok;
// Test only ("heatsim" serial command): pretend the chip is this hot.
float simulatedC = 0;
uint32_t simulatedUntil = 0;

inline const char* heatName(Heat h) {
  switch (h) {
    case Heat::Ok: return "ok";
    case Heat::Warm: return "warm";
    case Heat::Hot: return "hot";
    case Heat::Critical: return "critical";
  }
  return "";
}

// Call every few seconds. Returns true when the heat level changed.
bool updateHeat() {
  float t = temperatureRead();
  if (simulatedC > 0 && millis() < simulatedUntil) t = simulatedC;
  tempC = tempC == 0 ? t : tempC * 0.7f + t * 0.3f;
  // 2 degrees of hysteresis so it does not flicker between levels.
  Heat next = tempC >= HEAT_SHUTDOWN_C ? Heat::Critical
              : tempC >= HEAT_HOT_C   ? Heat::Hot
              : tempC >= HEAT_WARN_C  ? Heat::Warm
                                      : Heat::Ok;
  if (next < heat) {
    const float down = heat == Heat::Critical ? HEAT_SHUTDOWN_C : heat == Heat::Hot ? HEAT_HOT_C : HEAT_WARN_C;
    if (tempC > down - 2) next = heat;
  }
  const bool changed = next != heat;
  heat = next;
  return changed;
}

// ---------------------------------------------------------------------------
// Light: the LED on PIN_LED
// ---------------------------------------------------------------------------

enum class Light { On, Off, Blink, Heartbeat };
Light light = Light::On;
uint32_t lightUntil = 0;  // a temporary blink (alarm) ends here
Light lightAfter = Light::On;

inline const char* lightName(Light l) {
  switch (l) {
    case Light::On: return "on";
    case Light::Off: return "off";
    case Light::Blink: return "blink";
    case Light::Heartbeat: return "heartbeat";
  }
  return "";
}

bool setLight(const char* mode) {
  Light l;
  if (!strcmp(mode, "on")) l = Light::On;
  else if (!strcmp(mode, "off")) l = Light::Off;
  else if (!strcmp(mode, "blink")) l = Light::Blink;
  else if (!strcmp(mode, "heartbeat")) l = Light::Heartbeat;
  else return false;
  light = l;
  lightUntil = 0;
  return true;
}

// Blink for a while, then go back to what it was.
void flash(uint32_t ms) {
  if (!lightUntil) lightAfter = light;
  light = Light::Blink;
  lightUntil = millis() + ms;
}

// Call from loop(): drives the LED (only writes when it changes).
void updateLight() {
  static int shown = -1;
  const uint32_t now = millis();
  if (lightUntil && now > lightUntil) {
    lightUntil = 0;
    light = lightAfter;
  }
  bool on = true;
  switch (light) {
    case Light::On: on = true; break;
    case Light::Off: on = false; break;
    case Light::Blink: on = (now / 300) % 2; break;
    case Light::Heartbeat: {
      const uint32_t t = now % 1200;  // two quick beats, then rest
      on = t < 100 || (t > 200 && t < 300);
      break;
    }
  }
  if ((int)on != shown) {
    shown = on;
    board::led(on);
  }
}

}  // namespace health
