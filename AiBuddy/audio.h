// Audio plumbing: the microphone task fills `micBuffer` (sent to the
// server by the main loop) and the speaker task plays whatever is in
// `speaker` (reply audio and chimes). Both run on their own FreeRTOS tasks
// so Wi-Fi and the display never cause gaps.
#pragma once

#include <freertos/stream_buffer.h>
#include <atomic>
#include "config.h"
#include "board.h"

namespace audio {

// Speaker buffer. One writer (the main loop), one reader (speaker task).
class Ring {
 public:
  bool begin(size_t size) {
    buf_ = (uint8_t*)heap_caps_malloc(size, MALLOC_CAP_SPIRAM);
    size_ = size;
    return buf_ != nullptr;
  }
  size_t available() const { return head_.load() - tail_.load(); }

  size_t write(const uint8_t* data, size_t len) {
    const size_t head = head_.load();
    len = min(len, size_ - (head - tail_.load()));
    for (size_t i = 0; i < len; i++) buf_[(head + i) % size_] = data[i];
    head_.store(head + len);
    return len;
  }

  // Applies a pending flush(). The reader calls this on every pass, even
  // while idle: otherwise a flush with an empty buffer would linger and eat
  // the next sound (the Wi-Fi chime after a talk window closed).
  void applyFlush() {
    if (flush_.exchange(false)) tail_.store(head_.load());
  }

  size_t read(uint8_t* out, size_t len) {
    applyFlush();
    const size_t tail = tail_.load();
    len = min(len, head_.load() - tail);
    for (size_t i = 0; i < len; i++) out[i] = buf_[(tail + i) % size_];
    tail_.store(tail + len);
    return len;
  }

  void flush() { flush_.store(true); }  // the reader drops everything on its next pass
  bool flushPending() const { return flush_.load(); }

 private:
  uint8_t* buf_ = nullptr;
  size_t size_ = 0;
  std::atomic<size_t> head_{0}, tail_{0};
  std::atomic<bool> flush_{false};
};

Ring speaker;
StreamBufferHandle_t micBuffer = nullptr;

std::atomic<bool> capturing{false};     // mic task feeds micBuffer
std::atomic<bool> streamEnded{true};    // no more audio is coming: play out what is left
std::atomic<uint32_t> underruns{0};     // times the speaker ran dry mid-stream
std::atomic<uint32_t> pausedMs{0};      // ... how long playback waited in total
std::atomic<uint32_t> longestPauseMs{0};
std::atomic<uint32_t> lastPlayedMs{0};  // last time real audio reached the speaker
std::atomic<uint8_t> micLevel{0};       // 0-255, for the eyes
std::atomic<uint8_t> speakLevel{0};     // 0-255, for the mouth
std::atomic<float> boost{1.0f};         // speaker volume as a gain (setVolumeDb)
// Audio to collect before a reply starts playing. The server says how much
// in audio_start: more for models that stream in real time (no lead).
std::atomic<uint32_t> prebufferBytes{SAMPLE_RATE * 2 * PREBUFFER_MS / 1000};
// After running dry mid-reply, collect this much before going on (0 = twice
// the prebuffer, for bursty streams). Real-time streams pause between
// sentences: waiting long there only adds silence.
std::atomic<uint32_t> refillBytes{0};

// Speaker volume, in dB (0 = as sent). The MAX98357A has no volume control,
// so it is all done in software; above 0 dB a soft limiter rounds off the
// loudest peaks instead of clipping (which crackles).
void setVolumeDb(int db) { boost.store(powf(10.0f, db / 20.0f)); }

inline int16_t boosted(int16_t s, float gain) {
  const float knee = 0.6f * 32767;  // untouched below this
  float x = s * gain;
  const float a = fabsf(x);
  if (a > knee) {
    const float room = 32767 - knee;
    x = copysignf(knee + room * tanhf((a - knee) / room), x);
  }
  return (int16_t)x;
}

// The INMP441's 24-bit samples arrive left-aligned in 32 bits. MIC_SHIFT
// turns them into 16-bit audio (smaller = louder), and a slow high-pass
// removes the microphone's small DC offset.
void micTask(void*) {
  static int32_t raw[FRAME_SAMPLES];
  static int16_t mono[FRAME_SAMPLES];
  float dc = 0;
  for (;;) {
    size_t got = 0;
    i2s_channel_read(board::i2sRx, raw, sizeof(raw), &got, portMAX_DELAY);
    if (!capturing.load()) {
      micLevel.store(0);
      continue;
    }

    const size_t frames = got / 4;
    int peak = 0;
    for (size_t i = 0; i < frames; i++) {
      const float x = (float)(raw[i] >> MIC_SHIFT);
      dc += (x - dc) * 0.002f;
      const int32_t s = constrain((int32_t)(x - dc), -32768, 32767);
      mono[i] = (int16_t)s;
      peak = max(peak, abs((int)s));
    }
    micLevel.store(min(255, peak / 48));
    // If the WebSocket falls behind, drop audio rather than block the mic.
    xStreamBufferSend(micBuffer, mono, frames * 2, 0);
  }
}

// Plays only whole 20 ms frames. Audio arrives over the network in bursts,
// so playback starts once PREBUFFER_MS is buffered (or the stream has
// ended), and if the buffer runs dry mid-stream it waits to refill rather
// than playing fragments with silence between them (which sounds choppy).
// After a dropout it refills twice as much, so a slow network causes one
// pause instead of many.
void speakerTask(void*) {
  static int16_t mono[FRAME_SAMPLES];
  static int16_t stereo[FRAME_SAMPLES * 2];
  size_t prebuffer = prebufferBytes.load();
  bool flowing = false;
  size_t refill = prebuffer;
  uint32_t pauseStart = 0;  // when a mid-stream dropout began (0 = none)
  for (;;) {
    speaker.applyFlush();
    const size_t buffered = speaker.available();
    const bool ended = streamEnded.load();
    if (!flowing && buffered > 0 && (buffered >= refill || ended)) {
      flowing = true;
      if (pauseStart) {
        const uint32_t paused = millis() - pauseStart;
        pausedMs.fetch_add(paused);
        if (paused > longestPauseMs.load()) longestPauseMs.store(paused);
        pauseStart = 0;
      }
    }
    if (flowing && buffered < FRAME_BYTES && !ended) {
      flowing = false;  // ran dry mid-stream: refill first
      refill = refillBytes.load() ? refillBytes.load() : prebuffer * 2;
      underruns.fetch_add(1);
      pauseStart = millis();
    }
    if (ended && buffered == 0) {  // next reply starts fresh
      refill = prebuffer = prebufferBytes.load();
      pauseStart = 0;  // a gap at the very end is not a dropout (it skewed the stats by minutes)
    }
    if (flowing && buffered == 0) flowing = false;

    const size_t samples = flowing ? speaker.read((uint8_t*)mono, sizeof(mono)) / 2 : 0;
    int peak = 0;
    const float gain = boost.load();
    for (size_t i = 0; i < FRAME_SAMPLES; i++) {
      const int16_t s = i >= samples ? 0 : gain > 1.0f ? boosted(mono[i], gain) : (int16_t)(mono[i] * gain);
      stereo[i * 2] = stereo[i * 2 + 1] = s;
      peak = max(peak, abs((int)s));
    }
    if (samples) lastPlayedMs.store(millis());
    speakLevel.store(min(255, peak / 64));

    size_t written = 0;  // blocks until the DMA has room: this paces playback
    i2s_channel_write(board::i2sTx, stereo, sizeof(stereo), &written, portMAX_DELAY);
  }
}

bool begin() {
  if (!speaker.begin(SPEAKER_BUFFER_BYTES)) return false;
  micBuffer = xStreamBufferCreate(MIC_BUFFER_BYTES, FRAME_BYTES);
  if (!micBuffer) return false;
  xTaskCreatePinnedToCore(micTask, "mic", 4096, nullptr, 5, nullptr, 1);
  xTaskCreatePinnedToCore(speakerTask, "speaker", 4096, nullptr, 6, nullptr, 1);
  return true;
}

// True while anything is playing or about to: the main loop keeps the
// amplifier on during this.
bool playing() { return speaker.available() > 0 || millis() - lastPlayedMs.load() < 300; }

// Appends one soft note (a sine with a touch of its octave, quick fade-in,
// gentle decay) to the speaker buffer.
void note(float hz, int ms, float volume) {
  static int16_t block[FRAME_SAMPLES];
  const int total = SAMPLE_RATE * ms / 1000;
  for (int start = 0; start < total; start += FRAME_SAMPLES) {
    const int n = min(FRAME_SAMPLES, total - start);
    for (int i = 0; i < n; i++) {
      const float t = (float)(start + i) / SAMPLE_RATE;
      const float attack = min(1.0f, t / 0.008f);
      const float decay = expf(-t * 6.0f);
      const float release = min(1.0f, (float)(total - start - i) / (SAMPLE_RATE * 0.03f));
      const float wave = sinf(TWO_PI * hz * t) + 0.15f * sinf(TWO_PI * 2 * hz * t);
      block[i] = (int16_t)(wave / 1.15f * attack * decay * release * volume * 32767);
    }
    speaker.write((const uint8_t*)block, n * 2);
  }
}

// Reply audio is about to stream in: hold playback until it is buffered.
void beginStream(uint32_t prebufferMs = PREBUFFER_MS, uint32_t refillMs = 0) {
  prebufferBytes.store(SAMPLE_RATE * 2 * constrain(prebufferMs, 100u, 3000u) / 1000);
  refillBytes.store(SAMPLE_RATE * 2 * min(refillMs, (uint32_t)3000) / 1000);
  streamEnded.store(false);
  underruns.store(0);
  pausedMs.store(0);
  longestPauseMs.store(0);
}

void endStream() { streamEnded.store(true); }

// Reply audio compressed with IMA ADPCM (4 bits per sample, a quarter of the
// bytes, so it keeps ahead of playback on slow links). Decodes one frame
// into the speaker buffer; IMA ADPCM frames. Returns the
// PCM bytes written.
size_t writeAdpcm(const uint8_t* frame, size_t len) {
  static const int16_t steps[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97,
    107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796,
    876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871,
    5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623,
    27086, 29794, 32767};
  static const int8_t indexStep[8] = {-1, -1, -1, -1, 2, 4, 6, 8};
  static int16_t pcm[FRAME_SAMPLES * 4];
  if (len < 4) return 0;

  int predictor = (int16_t)(frame[0] | (frame[1] << 8));
  int index = min(88, (int)frame[2]);
  const size_t count = (len - 4) * 2 - (frame[3] & 1);
  size_t written = 0, n = 0;
  for (size_t i = 0; i < count; i++) {
    const uint8_t code = (frame[4 + i / 2] >> ((i & 1) * 4)) & 0x0F;
    const int step = steps[index];
    int delta = step >> 3;
    if (code & 4) delta += step;
    if (code & 2) delta += step >> 1;
    if (code & 1) delta += step >> 2;
    predictor = constrain(predictor + ((code & 8) ? -delta : delta), -32768, 32767);
    index = constrain(index + indexStep[code & 7], 0, 88);
    pcm[n++] = predictor;
    if (n == sizeof(pcm) / 2 || i + 1 == count) {
      written += speaker.write((const uint8_t*)pcm, n * 2);
      n = 0;
    }
  }
  return written;
}

void silence(int ms) {
  static const int16_t zeros[FRAME_SAMPLES] = {};
  for (int left = SAMPLE_RATE * ms / 1000; left > 0; left -= FRAME_SAMPLES) {
    speaker.write((const uint8_t*)zeros, min(left, FRAME_SAMPLES) * 2);
  }
}

// "Connected": a quiet rising "du-lu", 330 Hz then 494 Hz.
void wifiChime() {
  silence(80);  // lets the amplifier wake up without a pop
  note(330.0f, 120, 0.25f);
  note(494.0f, 260, 0.25f);
  endStream();
}

// "Goodbye" before powering off: the same two notes, falling.
void byeChime() {
  silence(80);
  note(494.0f, 120, 0.25f);
  note(330.0f, 300, 0.25f);
  endStream();
}

// Alarm: a bright three-note "bee-bee-beep", repeated by the caller.
void alarmTone() {
  silence(40);
  for (int i = 0; i < 2; i++) {
    note(880.0f, 120, 0.45f);
    silence(60);
  }
  note(1175.0f, 260, 0.45f);
  silence(350);
  endStream();
}

// Pet chirp: a little rising "wee-oo?" asking for attention.
void chirp() {
  silence(60);
  note(660.0f, 90, 0.3f);
  note(990.0f, 90, 0.3f);
  note(784.0f, 200, 0.3f);
  endStream();
}

// One short tick at the new volume after a volume change.
void volumeTick() {
  silence(60);
  note(440.0f, 90, 0.35f);
  endStream();
}

// The microphone the same way (?mic=adpcm): a quarter of the bytes on the
// uplink, so a slow Wi-Fi or a phone hotspot keeps up (raw PCM is 32 KB/s and
// filled the 5.7 KB TCP send buffer in under 0.2 s whenever the link paused,
// which blocked the main loop). The state carries over between frames; the
// header lets the server decode each frame on its own.
struct AdpcmEncoder {
  int predictor = 0, index = 0;
  void reset() { predictor = index = 0; }
  // pcm -> out (4 + ceil(n/2) bytes). Returns the bytes written.
  size_t encode(const int16_t* pcm, size_t n, uint8_t* out) {
    static const int16_t steps[89] = {
      7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97,
      107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796,
      876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871,
      5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623,
      27086, 29794, 32767};
    static const int8_t indexStep[8] = {-1, -1, -1, -1, 2, 4, 6, 8};
    out[0] = predictor & 0xFF;
    out[1] = (predictor >> 8) & 0xFF;
    out[2] = index;
    out[3] = n & 1;
    for (size_t i = 0; i < n; i++) {
      int step = steps[index];
      int diff = pcm[i] - predictor;
      uint8_t code = 0;
      if (diff < 0) { code = 8; diff = -diff; }
      int delta = step >> 3;
      if (diff >= step) { code |= 4; diff -= step; delta += step; }
      step >>= 1;
      if (diff >= step) { code |= 2; diff -= step; delta += step; }
      step >>= 1;
      if (diff >= step) { code |= 1; delta += step; }
      predictor = constrain(predictor + ((code & 8) ? -delta : delta), -32768, 32767);
      index = constrain(index + indexStep[code & 7], 0, 88);
      if (i & 1) out[4 + i / 2] |= code << 4;
      else out[4 + i / 2] = code;
    }
    return 4 + (n + 1) / 2;
  }
};

}  // namespace audio
