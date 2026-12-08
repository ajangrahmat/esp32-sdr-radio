// Tugas audio di core 0: I2S full-duplex -> DSP -> I2S
#pragma once
#include <driver/i2s.h>
#include "config.h"
#include "dsp.h"

#define FFT_N 512

// Parameter dari UI (ditulis core 1, dibaca core 0)
static volatile int   gMode = MODE_USB;
static volatile float gVolume = 0.4f;
static volatile bool  gSwapIQ = false;
static volatile float gSmeter = -140;

// Cuplikan untuk spektrum
static float gSpecI[FFT_N], gSpecQ[FFT_N];
static volatile bool gSpecReady = false;

static SdrDsp dsp;

static bool audioBegin() {
  i2s_config_t cfg = {};
  cfg.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX | I2S_MODE_RX);
  cfg.sample_rate = (int)FS_HZ;
  cfg.bits_per_sample = I2S_BITS_PER_SAMPLE_32BIT;
  cfg.channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT;
  cfg.communication_format = I2S_COMM_FORMAT_STAND_I2S;
  cfg.intr_alloc_flags = ESP_INTR_FLAG_LEVEL1;
  cfg.dma_buf_count = 4;
  cfg.dma_buf_len = BLOCK;
  cfg.use_apll = true;
  cfg.tx_desc_auto_clear = true;
  cfg.fixed_mclk = (int)FS_HZ * 256;       // PCM1808 butuh 256 x fs

  i2s_pin_config_t pins = {};
  pins.mck_io_num = PIN_I2S_MCLK;
  pins.bck_io_num = PIN_I2S_BCK;
  pins.ws_io_num = PIN_I2S_WS;
  pins.data_out_num = PIN_I2S_DOUT;
  pins.data_in_num = PIN_I2S_DIN;

  if (i2s_driver_install(I2S_NUM_0, &cfg, 0, NULL) != ESP_OK) return false;
  return i2s_set_pin(I2S_NUM_0, &pins) == ESP_OK;
}

static void audioTask(void*) {
  static int32_t raw[BLOCK * 2];
  static float I[BLOCK], Q[BLOCK], out[BLOCK];
  int mode = -1, specPos = 0;
  dsp.begin();

  for (;;) {
    size_t got = 0, sent = 0;
    i2s_read(I2S_NUM_0, raw, sizeof(raw), &got, portMAX_DELAY);
    int n = got / 8;
    if (n <= 0) continue;

    if (gMode != mode) { mode = gMode; dsp.setMode((Mode)mode); }
    dsp.swapIQ = gSwapIQ;

    for (int k = 0; k < n; k++) {
      I[k] = raw[2 * k]     / 2147483648.0f;
      Q[k] = raw[2 * k + 1] / 2147483648.0f;
    }
    dsp.condition(I, Q, n);

    if (!gSpecReady) {
      for (int k = 0; k < n && specPos < FFT_N; k++, specPos++) {
        gSpecI[specPos] = I[k];
        gSpecQ[specPos] = Q[k];
      }
      if (specPos >= FFT_N) { specPos = 0; gSpecReady = true; }
    }

    dsp.process(I, Q, out, n, gVolume);
    gSmeter = dsp.smeterDb;

    for (int k = 0; k < n; k++)
      raw[2 * k] = raw[2 * k + 1] = (int32_t)(out[k] * 2147000000.0f);
    i2s_write(I2S_NUM_0, raw, n * 8, &sent, portMAX_DELAY);
  }
}
