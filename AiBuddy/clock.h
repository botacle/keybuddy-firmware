// Clock and alarms. The server tells the device the time (and the local
// time zone's offset) when a talk window opens and at every check-in; the
// ESP32 keeps counting in between. Alarms are kept in flash (NVS), so they
// survive a restart, and ring without the internet.
#pragma once

#include <Preferences.h>
#include <sys/time.h>
#include "config.h"

namespace clk {

int32_t utcOffset = 0;  // seconds, local = UTC + offset
bool synced = false;

void sync(uint32_t epoch, int32_t offset) {
  if (epoch < 1700000000) return;
  timeval tv = {(time_t)epoch, 0};
  settimeofday(&tv, nullptr);
  utcOffset = offset;
  synced = true;
}

uint32_t now() { return synced ? (uint32_t)time(nullptr) : 0; }
uint32_t localNow() { return now() + utcOffset; }

// "07:30" style, local.
String hhmm(uint32_t epochUtc) {
  const uint32_t local = epochUtc + utcOffset;
  char text[8];
  snprintf(text, sizeof(text), "%02lu:%02lu", (local / 3600) % 24, (local / 60) % 60);
  return text;
}

// ---------------------------------------------------------------------------
// Alarms
// ---------------------------------------------------------------------------

constexpr int MAX_ALARMS = 8;
struct Alarm {
  uint32_t at;     // UTC epoch seconds; 0 = free slot
  char label[24];
};
Alarm alarms[MAX_ALARMS] = {};
Preferences store;

void save() { store.putBytes("alarms", alarms, sizeof(alarms)); }

void begin() {
  store.begin("clock");
  if (store.getBytesLength("alarms") == sizeof(alarms)) store.getBytes("alarms", alarms, sizeof(alarms));
  utcOffset = store.getInt("offset", 0);
}

void rememberOffset() {
  if (store.getInt("offset", 0) != utcOffset) store.putInt("offset", utcOffset);
}

int count() {
  int n = 0;
  for (auto& a : alarms) n += a.at != 0;
  return n;
}

// Sorts set alarms first, soonest first, so numbers match list().
void sort() {
  std::sort(std::begin(alarms), std::end(alarms), [](const Alarm& a, const Alarm& b) {
    if (!a.at || !b.at) return a.at != 0 && b.at == 0;
    return a.at < b.at;
  });
}

// `time` "HH:MM" (local, next time it comes round) or `minutes` from now.
// Returns the alarm's number (1...), or 0 with `error` set.
int add(const char* time, float minutes, const char* label, String& error) {
  if (!synced) {
    error = "my clock is not set yet (it sets when I talk to the server)";
    return 0;
  }
  uint32_t at = 0;
  if (minutes > 0) {
    at = now() + (uint32_t)(minutes * 60);
  } else if (time && strlen(time) >= 4) {
    int h = -1, m = -1;
    if (sscanf(time, "%d:%d", &h, &m) != 2 || h < 0 || h > 23 || m < 0 || m > 59) {
      error = "time must be HH:MM, 24-hour";
      return 0;
    }
    const uint32_t local = localNow();
    const uint32_t midnight = local - local % 86400;
    uint32_t target = midnight + h * 3600 + m * 60;
    if (target <= local) target += 86400;
    at = target - utcOffset;
  } else {
    error = "give a time (HH:MM) or minutes";
    return 0;
  }
  for (auto& a : alarms) {
    if (!a.at) {
      a.at = at;
      snprintf(a.label, sizeof(a.label), "%s", label ? label : "");
      sort();
      save();
      for (int i = 0; i < MAX_ALARMS; i++) {
        if (alarms[i].at == at) return i + 1;
      }
    }
  }
  error = "all 8 alarm slots are in use";
  return 0;
}

// number 1... from list(); 0 = all. Returns how many were cancelled.
int cancel(int number) {
  int n = 0;
  for (int i = 0; i < MAX_ALARMS; i++) {
    if (alarms[i].at && (number == 0 || number == i + 1)) {
      alarms[i].at = 0;
      n++;
    }
  }
  sort();
  save();
  return n;
}

// The alarm due now, if any (removed from the list). nullptr if none.
const Alarm* due() {
  static Alarm ringing;
  if (!synced) return nullptr;
  const uint32_t t = now();
  for (auto& a : alarms) {
    // An alarm missed by more than 10 minutes (Buddy was off) is dropped.
    if (a.at && t >= a.at) {
      ringing = a;
      a.at = 0;
      sort();
      save();
      if (t - ringing.at > 600) return nullptr;
      return &ringing;
    }
  }
  return nullptr;
}

}  // namespace clk
