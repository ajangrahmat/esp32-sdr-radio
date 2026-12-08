// Konfigurasi hardware & radio. Ubah di sini sesuai rangkaianmu.
#pragma once

// ---------- I2S (PCM1808 = ADC masuk I/Q, PCM5102A = DAC audio) ----------
#define PIN_I2S_MCLK   0    // -> SCK PCM1808 (hanya GPIO0/1/3 yang bisa MCLK)
#define PIN_I2S_BCK   26    // -> BCK PCM1808 & BCK PCM5102A
#define PIN_I2S_WS    25    // -> LRC PCM1808 & LCK PCM5102A
#define PIN_I2S_DOUT  22    // -> DIN PCM5102A
#define PIN_I2S_DIN   34    // <- OUT PCM1808

// ---------- I2C Si5351 ----------
#define PIN_SDA       21
#define PIN_SCL       27
#define SI5351_ADDR   0x60
#define SI5351_XTAL   25000000UL
#define XTAL_CORR_PPB 0       // koreksi kristal (part per billion)

// ---------- Rotary encoder ----------
#define PIN_ENC_A     32
#define PIN_ENC_B     33
#define PIN_ENC_SW    13

// ---------- Jenis LO ----------
// 0 = CLK0 & CLK1 beda fase 90 derajat langsung ke mixer (5 - 30 MHz)
// 1 = CLK0 = 4 x frekuensi, dibagi 74AC74 di board QSD / SoftRock (0.5 - 30 MHz)
#define LO_X4         0

#if LO_X4
  #define FREQ_MIN    500000L
#else
  #define FREQ_MIN    5000000L
#endif
#define FREQ_MAX      30000000L
