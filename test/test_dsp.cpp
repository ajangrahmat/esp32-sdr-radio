// Tes di komputer: g++ -O2 -std=c++17 test/test_dsp.cpp -o t && ./t
#include <cstdio>
#include <vector>
#include "../esp32_sdr/dsp.h"
#include "../esp32_sdr/si5351_calc.h"

static int fails = 0;
static void check(const char* name, bool ok, double v) {
  printf("%s  %-44s %.2f\n", ok ? "LULUS" : "GAGAL", name, v);
  if (!ok) fails++;
}

// amplitudo komponen frekuensi f (Goertzel sederhana)
static double amp(const std::vector<float>& x, double f) {
  double c = 0, s = 0;
  for (size_t n = 0; n < x.size(); n++) {
    c += x[n] * cos(2 * M_PI * f * n / FS_HZ);
    s += x[n] * sin(2 * M_PI * f * n / FS_HZ);
  }
  return 2 * sqrt(c * c + s * s) / x.size();
}

// sinyal RF pada offset (Hz) dari frekuensi dial; opsional AM
static std::vector<float> run(Mode m, double offset, double amMod, float* db = nullptr) {
  static SdrDsp d;
  d = SdrDsp(); d.begin(); d.setMode(m);
  float I[BLOCK], Q[BLOCK], out[BLOCK];
  std::vector<float> y;
  long n = 0;
  for (int b = 0; b < 600; b++) {
    for (int k = 0; k < BLOCK; k++, n++) {
      double a = 0.1 * (1 + (amMod ? 0.5 * cos(2 * M_PI * amMod * n / FS_HZ) : 0));
      double w = 2 * M_PI * (IF_HZ + offset) * n / FS_HZ;
      I[k] = a * cos(w); Q[k] = a * sin(w);
    }
    d.process(I, Q, out, BLOCK, 1.0f);
    if (b >= 400) y.insert(y.end(), out, out + BLOCK);
  }
  if (db) *db = d.smeterDb;
  return y;
}

int main() {
  float want, image;
  auto y = run(MODE_USB, 1000, 0, &want);
  check("USB: nada 1000 Hz terdengar (amplitudo)", amp(y, 1000) > 0.3, amp(y, 1000));
  run(MODE_USB, -1000, 0, &image);
  check("USB: peredaman sideband lawan (dB)", want - image > 40, want - image);

  y = run(MODE_LSB, -1000, 0, &want);
  check("LSB: nada 1000 Hz terdengar", amp(y, 1000) > 0.3, amp(y, 1000));
  run(MODE_LSB, 1000, 0, &image);
  check("LSB: peredaman sideband lawan (dB)", want - image > 40, want - image);

  y = run(MODE_CW, 0, 0, &want);
  check("CW: nada pitch 700 Hz", amp(y, CW_PITCH) > 0.3, amp(y, CW_PITCH));
  run(MODE_CW, 1500, 0, &image);
  check("CW: stasiun +1.5 kHz teredam (dB)", want - image > 40, want - image);

  y = run(MODE_AM, 0, 800);
  check("AM: audio 800 Hz terdemodulasi", amp(y, 800) > 0.3, amp(y, 800));

  run(MODE_USB, 1000 + 12000, 0, &image);
  run(MODE_USB, 1000, 0, &want);
  check("Alias 12 kHz teredam (dB)", want - image > 40, want - image);

  // koreksi I/Q: Q diberi gain 1.15 dan galat fase 5 derajat
  SdrDsp d; d.begin();
  float I[BLOCK], Q[BLOCK];
  long n = 0;
  for (int b = 0; b < 3000; b++) {
    for (int k = 0; k < BLOCK; k++, n++) {
      double w = 2 * M_PI * 5000 * n / FS_HZ;
      I[k] = 0.1 * cos(w); Q[k] = 0.115 * sin(w + 5 * M_PI / 180);
    }
    d.condition(I, Q, BLOCK);
  }
  std::vector<float> vi(I, I + BLOCK), vq(Q, Q + BLOCK);
  double c = 0, s = 0, c2 = 0, s2 = 0;
  for (int k = 0; k < BLOCK; k++, n++) {
    double w = 2 * M_PI * 5000 * (n - BLOCK - BLOCK) / FS_HZ;
    double win = 0.5 - 0.5 * cos(2 * M_PI * k / BLOCK);
    c  += win * (I[k] * cos(w) + Q[k] * sin(w));  s  += win * (Q[k] * cos(w) - I[k] * sin(w));
    c2 += win * (I[k] * cos(w) - Q[k] * sin(w));  s2 += win * (Q[k] * cos(w) + I[k] * sin(w));
  }
  double rej = 20 * log10(hypot(c, s) / (hypot(c2, s2) + 1e-12));
  check("Koreksi I/Q otomatis: rejeksi image (dB)", rej > 35, rej);

  // Si5351: cek frekuensi hasil register di seluruh rentang
  double worst = 0; bool vcoOk = true;
  for (uint32_t f = 5000000 - 6000; f <= 30000000; f += 997) {
    SiPlan p = siPlan(f, 25000000, true);
    double vco = 25e6 * (p.a + (double)p.b / p.c);
    double err = fabs(vco / p.divider - f);
    if (err > worst) worst = err;
    if (vco < 600e6 || vco > 900e6 || p.divider > 126 || (p.divider & 1)) vcoOk = false;
  }
  check("Si5351 quadrature: galat maksimum (Hz)", worst < 1.0, worst);
  check("Si5351 quadrature: VCO & pembagi valid", vcoOk, vcoOk);

  printf("\n%s\n", fails ? "ADA TES GAGAL" : "SEMUA TES LULUS");
  return fails ? 1 : 0;
}
