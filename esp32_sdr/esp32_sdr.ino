/*
 * ESP32 SDR - radio SDR mandiri tanpa PC
 * ESP32 + TFT ILI9341 2.8" (touch XPT2046) + PCM1808 + PCM5102A + Si5351 + QSD
 */
#include <Preferences.h>
#include "config.h"
#include "audio.h"
#include "si5351.h"
#include "ui.h"

struct Band { const char* name; long freq; int mode; };
static const Band BANDS[] = {
#if LO_X4
  {"MW",      999000, MODE_AM},
  {"80m",    3700000, MODE_LSB},
#endif
  {"60mSW",  5000000, MODE_AM},
  {"40m",    7050000, MODE_LSB},
  {"31mSW",  9600000, MODE_AM},
  {"20m",   14200000, MODE_USB},
  {"15m",   21200000, MODE_USB},
  {"CB",    27555000, MODE_USB},
  {"10m",   28400000, MODE_USB},
};
static const int BAND_N = sizeof(BANDS) / sizeof(BANDS[0]);
static const long STEPS[] = {10, 100, 1000, 5000, 9000, 10000, 100000};
static const int STEP_N = sizeof(STEPS) / sizeof(STEPS[0]);

static Si5351Lo lo;
static Preferences prefs;
static long freq = 7050000;
static int stepIdx = 2, vol = 8, band = 1;
static bool dirty = false, redraw = true, loOk = false;
static uint32_t lastChange = 0;

// ---------- Encoder (interrupt) ----------
static volatile int encCount = 0;
static void IRAM_ATTR encIsr() {
  static DRAM_ATTR const int8_t table[16] = {0,-1,1,0, 1,0,0,-1, -1,0,0,1, 0,1,-1,0};
  static uint8_t state = 0;
  state = ((state << 2) | (digitalRead(PIN_ENC_A) << 1) | digitalRead(PIN_ENC_B)) & 0x0F;
  encCount += table[state];
}

static void changed() { dirty = true; redraw = true; lastChange = millis(); }

static void tune(long f) {
  freq = constrain(f, FREQ_MIN, FREQ_MAX);
  if (loOk) lo.set(freq - (long)IF_HZ);
  changed();
}

static void setVolume(int v) {
  vol = constrain(v, 0, 20);
  gVolume = (vol / 20.0f) * (vol / 20.0f) * 1.8f;
  changed();
}

static void loadSettings() {
  prefs.begin("sdr", false);
  freq    = constrain(prefs.getLong("freq", freq), FREQ_MIN, FREQ_MAX);
  stepIdx = constrain(prefs.getInt("step", stepIdx), 0, STEP_N - 1);
  vol     = prefs.getInt("vol", vol);
  gMode   = constrain(prefs.getInt("mode", MODE_LSB), 0, MODE_COUNT - 1);
  gSwapIQ = prefs.getBool("swap", false);
}

static void saveSettings() {
  prefs.putLong("freq", freq);
  prefs.putInt("step", stepIdx);
  prefs.putInt("vol", vol);
  prefs.putInt("mode", gMode);
  prefs.putBool("swap", gSwapIQ);
  dirty = false;
}

static void setupTouch() {
  uint16_t cal[5];
  bool force = digitalRead(PIN_ENC_SW) == LOW;      // tahan tombol saat boot
  if (!force && prefs.getBytes("cal", cal, sizeof(cal)) == sizeof(cal)) {
    tft.setTouch(cal);
    return;
  }
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString("Sentuh tiap sudut yang ditandai", 40, 110, 2);
  tft.calibrateTouch(cal, TFT_YELLOW, TFT_BLACK, 15);
  prefs.putBytes("cal", cal, sizeof(cal));
  tft.fillScreen(TFT_BLACK);
}

static void handleTouch() {
  static bool was = false;
  static uint32_t lastRepeat = 0;
  uint16_t x, y;
  bool now = tft.getTouch(&x, &y);
  bool press = now && !was;
  bool repeat = now && was && millis() - lastRepeat > 250;
  was = now;
  if (!press && !repeat) return;
  lastRepeat = millis();

  if (y >= BTN_Y) {
    int b = x / (320 / BTN_N);
    if (b == 3) setVolume(vol - 1);
    else if (b == 4) setVolume(vol + 1);
    else if (press && b == 0) { gMode = (gMode + 1) % MODE_COUNT; changed(); }
    else if (press && b == 1) {
      band = (band + 1) % BAND_N;
      gMode = BANDS[band].mode;
      tune(BANDS[band].freq);
    }
    else if (press && b == 2) { stepIdx = (stepIdx + 1) % STEP_N; changed(); }
  } else if (press && y >= SPEC_Y) {
    // sentuh spektrum / waterfall untuk lompat ke sinyal
    long df = ((long)x - DIAL_X) * (long)FS_HZ / 320;
    long s = STEPS[stepIdx] > 1000 ? 1000 : STEPS[stepIdx];
    tune(((freq + df + s / 2) / s) * s);
  }
}

static void handleEncoder() {
  noInterrupts();
  int detent = encCount / 4;
  encCount -= detent * 4;
  interrupts();
  if (detent) tune(freq + detent * STEPS[stepIdx]);

  // tekan singkat = ganti step, tahan 1 detik = tukar I/Q
  static bool down = false;
  static uint32_t t0 = 0;
  bool now = digitalRead(PIN_ENC_SW) == LOW;
  if (now && !down) t0 = millis();
  if (!now && down) {
    uint32_t held = millis() - t0;
    if (held > 1000) { gSwapIQ = !gSwapIQ; changed(); }
    else if (held > 30) { stepIdx = (stepIdx + 1) % STEP_N; changed(); }
  }
  down = now;
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_ENC_A, INPUT_PULLUP);
  pinMode(PIN_ENC_B, INPUT_PULLUP);
  pinMode(PIN_ENC_SW, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(PIN_ENC_A), encIsr, CHANGE);
  attachInterrupt(digitalPinToInterrupt(PIN_ENC_B), encIsr, CHANGE);

  loadSettings();
  uiBegin();
  setupTouch();
  drawButtons();

  loOk = lo.begin();
  if (!loOk) Serial.println("Si5351 tidak terdeteksi, cek SDA/SCL");

  setVolume(vol);
  tune(freq);
  dirty = false;

  if (audioBegin())
    xTaskCreatePinnedToCore(audioTask, "audio", 8192, NULL, configMAX_PRIORITIES - 2, NULL, 0);
  else
    Serial.println("Gagal inisialisasi I2S");
}

void loop() {
  static uint32_t lastFrame = 0;
  handleEncoder();
  handleTouch();
  if (redraw) {
    drawHeader(freq, gMode, STEPS[stepIdx], vol, gSwapIQ);
    if (!loOk) {
      tft.setTextColor(TFT_RED, TFT_BLACK);
      tft.drawString("Si5351?", 150, 24, 1);
    }
    redraw = false;
  }
  if (millis() - lastFrame >= 60) {
    lastFrame = millis();
    drawSpectrum();
    drawSmeter(gSmeter);
  }
  if (dirty && millis() - lastChange > 3000) saveSettings();   // hemat flash
  delay(2);
}
