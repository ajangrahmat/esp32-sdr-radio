// Tampilan 320x240: frekuensi, S-meter, spektrum, waterfall, tombol sentuh
#pragma once
#include <TFT_eSPI.h>
#include "audio.h"

#define SPEC_Y    52
#define SPEC_H    60
#define WF_Y      (SPEC_Y + SPEC_H + 2)
#define WF_H      88
#define BTN_Y     206
#define BTN_H     34
#define BTN_N     5
// posisi frekuensi dial pada layar (LO berada di tengah)
#define DIAL_X    (160 + (int)(IF_HZ * 320 / FS_HZ))

static TFT_eSPI tft;
static uint8_t* wf = nullptr;            // riwayat waterfall (indeks warna)
static uint16_t palette[64];
static int wfHead = 0;
static float specDb[320];
static float noiseFloor = -100;

static void uiBegin() {
  tft.init();
  tft.setRotation(1);
  tft.fillScreen(TFT_BLACK);
  for (int i = 0; i < 64; i++) {         // hitam-biru-cyan-kuning-merah
    int r = 0, g = 0, b = 0;
    if (i < 16)      { b = i * 12; }
    else if (i < 32) { g = (i - 16) * 16; b = 192; }
    else if (i < 48) { r = (i - 32) * 16; g = 255; b = 192 - (i - 32) * 12; }
    else             { r = 255; g = 255 - (i - 48) * 17; }
    palette[i] = tft.color565(r, g, b);
  }
  wf = (uint8_t*)calloc(320 * WF_H, 1);
  for (int x = 0; x < 320; x++) specDb[x] = -100;
}

static void drawHeader(long freq, int mode, long step, int vol, bool swap) {
  char buf[48];
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(TFT_YELLOW, TFT_BLACK);
  snprintf(buf, sizeof(buf), "%2ld.%03ld.%03ld", freq / 1000000, (freq / 1000) % 1000, freq % 1000);
  tft.setTextPadding(200);
  tft.drawString(buf, 4, 4, 4);

  tft.setTextColor(TFT_CYAN, TFT_BLACK);
  tft.setTextPadding(110);
  snprintf(buf, sizeof(buf), "%s  VOL %d", MODE_NAME[mode], vol);
  tft.drawString(buf, 210, 4, 2);
  if (step >= 1000) snprintf(buf, sizeof(buf), "STEP %ldk%s", step / 1000, swap ? " QI" : "");
  else              snprintf(buf, sizeof(buf), "STEP %ld%s", step, swap ? " QI" : "");
  tft.drawString(buf, 210, 22, 2);
  tft.setTextPadding(0);
}

static void drawButtons() {
  static const char* const label[BTN_N] = {"MODE", "BAND", "STEP", "VOL-", "VOL+"};
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_WHITE, TFT_NAVY);
  for (int i = 0; i < BTN_N; i++) {
    int x = i * (320 / BTN_N);
    tft.fillRoundRect(x + 2, BTN_Y, 320 / BTN_N - 4, BTN_H, 5, TFT_NAVY);
    tft.drawString(label[i], x + 160 / BTN_N, BTN_Y + BTN_H / 2, 2);
  }
  tft.setTextDatum(TL_DATUM);
}

static void drawSmeter(float db) {
  static float shown = -140;
  shown += (db > shown ? 0.6f : 0.15f) * (db - shown);
  int w = constrain((int)((shown + 120) * 312 / 100), 0, 312);   // -120..-20 dBFS
  tft.fillRect(4, 38, w, 8, w > 220 ? TFT_RED : TFT_GREEN);
  tft.fillRect(4 + w, 38, 312 - w, 8, TFT_DARKGREY);
}

static void drawSpectrum() {
  if (!gSpecReady) return;
  static float re[FFT_N], im[FFT_N];
  for (int k = 0; k < FFT_N; k++) {
    float win = 0.5f - 0.5f * cosf(2 * (float)M_PI * k / (FFT_N - 1));
    re[k] = gSpecI[k] * win;
    im[k] = gSpecQ[k] * win;
  }
  gSpecReady = false;
  fftRadix2(re, im, FFT_N);

  float minSum = 0;
  for (int x = 0; x < 320; x++) {
    int b0 = x * FFT_N / 320, b1 = (x + 1) * FFT_N / 320;
    float peak = 1e-20f;
    for (int b = b0; b < b1; b++) {
      int k = (b + FFT_N / 2) % FFT_N;       // -fs/2 di kiri
      float p = re[k] * re[k] + im[k] * im[k];
      if (p > peak) peak = p;
    }
    float db = 10 * log10f(peak) - 42;       // kira-kira dBFS
    specDb[x] += 0.5f * (db - specDb[x]);
    minSum += specDb[x];
  }
  noiseFloor += 0.05f * (minSum / 320 - noiseFloor);

  uint16_t col[SPEC_H];
  wfHead = (wfHead + WF_H - 1) % WF_H;
  tft.startWrite();
  for (int x = 0; x < 320; x++) {
    float rel = specDb[x] - (noiseFloor - 10);       // rentang 60 dB
    int h = constrain((int)(rel * SPEC_H / 60), 0, SPEC_H);
    for (int y = 0; y < SPEC_H; y++) {
      uint16_t c = (y >= SPEC_H - h) ? TFT_GREEN : TFT_BLACK;
      if (x == DIAL_X && c == TFT_BLACK) c = TFT_RED;
      col[y] = c;
    }
    tft.setAddrWindow(x, SPEC_Y, 1, SPEC_H);
    tft.pushColors(col, SPEC_H, true);
    if (wf) wf[wfHead * 320 + x] = constrain((int)(rel * 63 / 60), 0, 63);
  }
  if (wf) {
    uint16_t line[320];
    tft.setAddrWindow(0, WF_Y, 320, WF_H);
    for (int y = 0; y < WF_H; y++) {
      const uint8_t* src = &wf[((wfHead + y) % WF_H) * 320];
      for (int x = 0; x < 320; x++) line[x] = palette[src[x]];
      tft.pushColors(line, 320, true);
    }
  }
  tft.endWrite();
}
