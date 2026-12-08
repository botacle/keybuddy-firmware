// Key Buddy firmware settings.
// Optional build-time Wi-Fi in secrets.h (copy secrets.example.h).
#pragma once

// The DIY firmware version (GitHub releases are tagged v<this>).
#define FIRMWARE_VERSION "3.1.0"
#define FACE_HOLD_MS 42000          // a face asked for by voice stays this long (unless a time is said)

// ---------------------------------------------------------------------------
// Behaviour
// ---------------------------------------------------------------------------

// Tap BOOT to open a talk window. It closes by itself after this long
// without anyone talking (the timer pauses while Buddy thinks or speaks),
// or when BOOT is tapped again.
#define TALK_WINDOW_MS 15000
#define CONNECT_TIMEOUT_MS 10000   // give up if the server is not ready by then

// Speaker volume steps for a PWR tap (min, mid, max), in dB, all done in
// software (above 0 a soft limiter rounds off the loudest peaks). The
// MAX98357A adds 9 dB of its own (GAIN pin left open). The choice is
// remembered across power-offs.
#define VOLUME_LEVELS_DB {-16, -8, 0}
// Microphone level: the INMP441's 32-bit samples are shifted right by this
// to make 16-bit audio. 14 suits talking at arm's length; 13 = twice as
// loud, 15 = half.
#define MIC_SHIFT 14
// Screen sleep: the screen switches fully off after this long without
// anything happening (a button, talk, Buddy speaking, an alarm or reminder,
// setup or pairing); any of those wakes it. Serial "screen on|off|auto".
// (No motion sensor on this board: moving Buddy does not count.)
#define SCREEN_SLEEP_AFTER_MS (15UL * 60 * 1000)
#define WIFI_CHIME 1               // play a soft two-note "du-lu" when Wi-Fi connects

// PWR tap: next volume step. Hold POWER_HOLD_MS: Buddy goes to deep sleep
// (to cut a battery completely, use a power switch). Hold WAKE_HOLD_MS to
// wake it.
#define POWER_HOLD_MS 2000
#define WAKE_HOLD_MS 1000

// Check-in with the server while idle (clock, pet).
#define CHECKIN_EVERY_MS (5 * 60 * 1000)
// While idle, how often Buddy asks whether the website chat wants something
// done (light, face, alarms, volume). Check-ins and these asks run on their
// own task (bgnet), so BOOT works at once even while one is under way.
#define COMMANDS_EVERY_MS 20000
#define COMMANDS_ASLEEP_MS 45000   // the same while the screen is asleep (saves the radio)
#define BG_HTTP_TIMEOUT_MS 8000    // a check-in or command poll gives up after this
// After linking to an account without a plan: check in this often for this
// long, so Buddy says "All set!" soon after the plan is bought.
#define PLAN_WAIT_MS (30 * 60 * 1000)
#define PLAN_WAIT_CHECKIN_MS 15000

// Heat (chip temperature, deg C). WARN: logged. HOT: the
// talk window closes and Buddy rests. SHUTDOWN: Buddy powers off (on USB it
// sleeps HEAT_SLEEP_MIN minutes, then starts again).
#define HEAT_WARN_C 68
#define HEAT_HOT_C 75
#define HEAT_SHUTDOWN_C 82
#define HEAT_SLEEP_MIN 15


// Alarms ring at most this long unless BOOT or PWR is tapped.
#define ALARM_RING_MS 60000

// No known Wi-Fi for this long (or BOOT held 3 s): open the "Buddy-Setup"
// network; join it with a phone and pick your Wi-Fi at 192.168.4.1.
#define WIFI_SETUP_AFTER_MS 60000
#define WIFI_SETUP_AP "Buddy-Setup"

// ---------------------------------------------------------------------------
// Display
// ---------------------------------------------------------------------------

#define OLED_SH1106 0              // 0.96" OLEDs are SSD1306; set 1 for SH1106 (common on 1.3")
#define OLED_I2C_HZ 400000         // try 1000000 for smoother frames if your wires are short

#define I2C_ADDR_OLED 0x3C          // most 0.96" OLEDs; some use 0x3D
#define FRAME_MS 25                 // 40 frames per second

// The pins are in AiBuddy.ino ("YOUR WIRING").

// ---------------------------------------------------------------------------
// Audio format (must match the server)
// ---------------------------------------------------------------------------

#define SAMPLE_RATE 16000
#define FRAME_SAMPLES 320                               // 20 ms
#define FRAME_BYTES (FRAME_SAMPLES * 2)
// Mic uplink (3.0.3): sent ADPCM-compressed, MIC_SEND_MS per WebSocket frame,
// and only when the socket has room, so a slow link never blocks the main loop
// (before, the countdown bar froze and Buddy answered long after). Audio older
// than MIC_MAX_LAG_MS is dropped (late words are worse than lost ones). If
// nothing can be sent for UPLINK_STUCK_MS while you talk, the window closes
// ("Wi-Fi too slow") instead of hanging.
#define MIC_SEND_MS 40
#define MIC_MAX_LAG_MS 700
#define UPLINK_STUCK_MS 6000
#define MIC_BUFFER_BYTES (SAMPLE_RATE * 2 * 2)          // 2 s: covers the connect time
#define SPEAKER_BUFFER_BYTES (2 * 1024 * 1024)          // ~65 s of reply audio, in PSRAM
#define PREBUFFER_MS 600                                // audio to collect before playing starts
                                                        // (the server can ask for more: prebuffer_ms)
                                                        // (covers a real-time-paced stream)
