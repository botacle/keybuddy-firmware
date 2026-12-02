// Board bring-up for a plain ESP32-S3 board (ESP32-S3-DevKitC-1 N16R8) with
// an INMP441 I2S microphone, a MAX98357A I2S amplifier and an SSD1306 OLED.
// The pins are set at the top of AiBuddy.ino ("YOUR WIRING").
//
// The microphone and the amplifier each get their own I2S port, so either
// can be wired to any free pins.
#pragma once

#include <Wire.h>
#include <driver/i2s_std.h>
#include "config.h"

namespace board {

i2s_chan_handle_t i2sTx = nullptr;  // -> MAX98357A
i2s_chan_handle_t i2sRx = nullptr;  // <- INMP441

// The OLED is drawn from its own task; anything else on the I2C bus holds
// this lock too.
SemaphoreHandle_t i2cLock = xSemaphoreCreateMutex();

struct I2cGuard {
  I2cGuard() { xSemaphoreTake(i2cLock, portMAX_DELAY); }
  ~I2cGuard() { xSemaphoreGive(i2cLock); }
};

// ---------------------------------------------------------------------------
// Speaker amplifier
// ---------------------------------------------------------------------------

// MAX98357A SD pin: high = on, low = shut down (silent, no hiss, saves power).
// Without PIN_AMP_SD wired the amplifier is simply always on.
void speakerAmp(bool on) {
  if (PIN_AMP_SD >= 0) digitalWrite(PIN_AMP_SD, on ? HIGH : LOW);
}

// ---------------------------------------------------------------------------
// I2S
// ---------------------------------------------------------------------------

// Microphone: the INMP441 sends 24-bit samples in 32-bit slots, on the left
// slot when its L/R pin is tied to GND (MIC_ON_RIGHT 1 if tied to 3V3).
bool beginMic() {
  i2s_chan_config_t chan = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
  chan.dma_desc_num = 8;
  chan.dma_frame_num = FRAME_SAMPLES;
  if (i2s_new_channel(&chan, nullptr, &i2sRx) != ESP_OK) return false;

  i2s_std_config_t std = {
    .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(SAMPLE_RATE),
    .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_MONO),
    .gpio_cfg = {
      .mclk = I2S_GPIO_UNUSED,
      .bclk = (gpio_num_t)PIN_MIC_SCK,
      .ws = (gpio_num_t)PIN_MIC_WS,
      .dout = I2S_GPIO_UNUSED,
      .din = (gpio_num_t)PIN_MIC_SD,
      .invert_flags = {},
    },
  };
  std.slot_cfg.slot_mask = MIC_ON_RIGHT ? I2S_STD_SLOT_RIGHT : I2S_STD_SLOT_LEFT;
  return i2s_channel_init_std_mode(i2sRx, &std) == ESP_OK && i2s_channel_enable(i2sRx) == ESP_OK;
}

// Speaker: 16-bit stereo frames. With SD driven high (or tied to VIN) the
// MAX98357A plays the left channel; we write the same sample to both, so
// any SD wiring works.
bool beginSpeaker() {
  if (PIN_AMP_SD >= 0) {
    pinMode(PIN_AMP_SD, OUTPUT);
    speakerAmp(false);
  }
  i2s_chan_config_t chan = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_1, I2S_ROLE_MASTER);
  chan.auto_clear = true;  // play silence if the speaker task falls behind
  chan.dma_desc_num = 8;
  chan.dma_frame_num = FRAME_SAMPLES;
  if (i2s_new_channel(&chan, &i2sTx, nullptr) != ESP_OK) return false;

  i2s_std_config_t std = {
    .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(SAMPLE_RATE),
    .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
    .gpio_cfg = {
      .mclk = I2S_GPIO_UNUSED,
      .bclk = (gpio_num_t)PIN_AMP_BCLK,
      .ws = (gpio_num_t)PIN_AMP_LRC,
      .dout = (gpio_num_t)PIN_AMP_DIN,
      .din = I2S_GPIO_UNUSED,
      .invert_flags = {},
    },
  };
  return i2s_channel_init_std_mode(i2sTx, &std) == ESP_OK && i2s_channel_enable(i2sTx) == ESP_OK;
}

// ---------------------------------------------------------------------------
// Light: a plain LED on PIN_LED, or the board's RGB LED (LED_IS_RGB 1)
// ---------------------------------------------------------------------------

void beginLed() {
  if (PIN_LED < 0) return;
  if (!LED_IS_RGB) pinMode(PIN_LED, OUTPUT);
  if (LED_IS_RGB) rgbLedWrite(PIN_LED, 0, 0, 0);
  else digitalWrite(PIN_LED, LOW);
}

void led(bool on) {
  if (PIN_LED < 0) return;
  if (LED_IS_RGB) rgbLedWrite(PIN_LED, 0, on ? LED_RGB_LEVEL : 0, on ? LED_RGB_LEVEL : 0);  // soft cyan
  else digitalWrite(PIN_LED, on ? HIGH : LOW);
}

}  // namespace board
