// Inti DSP: C++ murni (tanpa Arduino) supaya bisa dites di komputer.
#pragma once
#include <math.h>
#include <string.h>

#define FS_HZ      48000.0f
#define BLOCK      256          // frame per blok I2S
#define DECIM      4            // 48 kHz -> 12 kHz
#define FS_LO      (FS_HZ / DECIM)
#define IF_HZ      6000.0f      // LO digeser agar sinyal tidak kena derau DC
#define DEC_TAPS   64
#define CH_TAPS    127
#define INT_TAPS   64           // harus kelipatan DECIM
#define CW_PITCH   700.0f

enum Mode { MODE_USB = 0, MODE_LSB, MODE_CW, MODE_AM, MODE_COUNT };
static const char* const MODE_NAME[MODE_COUNT] = {"USB", "LSB", "CW", "AM"};

// Lowpass windowed-sinc (Hamming), gain DC = 1
static inline void designLowpass(float* h, int n, float cutoff, float fs) {
  const float fc = cutoff / fs, mid = (n - 1) / 2.0f;
  float sum = 0;
  for (int i = 0; i < n; i++) {
    float x = i - mid;
    float s = fabsf(x) < 1e-6f ? 2 * fc : sinf(2 * (float)M_PI * fc * x) / ((float)M_PI * x);
    h[i] = s * (0.54f - 0.46f * cosf(2 * (float)M_PI * i / (n - 1)));
    sum += h[i];
  }
  for (int i = 0; i < n; i++) h[i] /= sum;
}

// Osilator kompleks (phasor berputar)
struct Nco {
  float c = 1, s = 0, dc = 1, ds = 0;
  void set(float hz, float fs) {
    float w = 2 * (float)M_PI * hz / fs;
    dc = cosf(w); ds = sinf(w);
  }
  // (i + jq) * e^(jwt)
  inline void mix(float& i, float& q) {
    float oi = i * c - q * s, oq = i * s + q * c;
    float nc = c * dc - s * ds;
    s = c * ds + s * dc;
    c = nc;
    i = oi; q = oq;
  }
  void normalize() {
    float g = 1.0f / sqrtf(c * c + s * s);
    c *= g; s *= g;
  }
};

// FIR dengan delay line ganda (tanpa modulo di loop dalam)
template <int N>
struct Fir {
  float z[2 * N] = {0};
  int p = 0;
  inline void push(float x) {
    p = p ? p - 1 : N - 1;
    z[p] = z[p + N] = x;
  }
  inline float run(const float* h) const {
    const float* d = &z[p];
    float a = 0;
    for (int k = 0; k < N; k++) a += h[k] * d[k];
    return a;
  }
  void clear() { memset(z, 0, sizeof(z)); p = 0; }
};

class SdrDsp {
 public:
  float smeterDb = -140;   // level kanal (dBFS)
  bool swapIQ = false;

  void begin() {
    designLowpass(hDec, DEC_TAPS, 6000, FS_HZ);
    designLowpass(hInt, INT_TAPS, 4500, FS_HZ);
    for (int i = 0; i < INT_TAPS; i++) hInt[i] *= DECIM;
    setMode(MODE_USB);
  }

  void setMode(Mode m) {
    mode = m;
    float center = 0, half = 4000, bfo = 0;
    if (m == MODE_USB) { center = 1500;  half = 1200; bfo = 1500; }
    if (m == MODE_LSB) { center = -1500; half = 1200; bfo = -1500; }
    if (m == MODE_CW)  { center = 0;     half = 250;  bfo = CW_PITCH; }
    designLowpass(hCh, CH_TAPS, half, FS_LO);
    ncoDown.set(-(IF_HZ + center), FS_HZ);
    ncoBfo.set(bfo, FS_LO);
    chI.clear(); chQ.clear();
    agcPeak = 1e-4f; amDc = 0;
  }

  // Buang DC dan perbaiki ketidakseimbangan I/Q (otomatis)
  void condition(float* I, float* Q, int n) {
    if (swapIQ)
      for (int k = 0; k < n; k++) { float t = I[k]; I[k] = Q[k]; Q[k] = t; }
    float sii = 0, sqq = 0, siq = 0;
    for (int k = 0; k < n; k++) {
      dcI += 0.001f * (I[k] - dcI);
      dcQ += 0.001f * (Q[k] - dcQ);
      float i = I[k] - dcI, q = Q[k] - dcQ;
      sii += i * i; sqq += q * q; siq += i * q;
      I[k] = i;
      Q[k] = (q - phaseK * i) * gainK;
    }
    eii += 0.01f * (sii / n - eii);
    eqq += 0.01f * (sqq / n - eqq);
    eiq += 0.01f * (siq / n - eiq);
    if (eii > 1e-10f) {
      float p = eiq / eii;
      float res = eqq - p * eiq;
      if (res > 1e-10f && fabsf(p) < 0.5f) {
        float g = sqrtf(eii / res);
        if (g > 0.5f && g < 2.0f) { phaseK = p; gainK = g; }
      }
    }
  }

  // Masukan n sampel I/Q 48 kHz, keluaran n sampel audio 48 kHz (-1..1)
  void process(const float* I, const float* Q, float* out, int n, float volume) {
    float power = 0;
    int count = 0;
    for (int k = 0; k < n; k++) {
      float i = I[k], q = Q[k];
      ncoDown.mix(i, q);
      decI.push(i); decQ.push(q);
      if (++phase < DECIM) continue;
      phase = 0;

      chI.push(decI.run(hDec));
      chQ.push(decQ.run(hDec));
      float a = chI.run(hCh), b = chQ.run(hCh);
      float p = a * a + b * b;
      power += p; count++;

      float audio;
      if (mode == MODE_AM) {
        float env = sqrtf(p);
        amDc += 0.002f * (env - amDc);
        audio = env - amDc;
      } else {
        ncoBfo.mix(a, b);
        audio = 2 * a;
      }

      // AGC: naik cepat, turun pelan
      float mag = fabsf(audio);
      agcPeak += (mag > agcPeak ? 0.2f : 0.0003f) * (mag - agcPeak);
      float y = audio * (0.5f / (agcPeak + 2e-4f)) * volume;
      if (y > 0.95f) y = 0.95f;
      if (y < -0.95f) y = -0.95f;

      audioLo[nLo++] = y;
    }
    ncoDown.normalize();
    ncoBfo.normalize();

    // Interpolasi 12 kHz -> 48 kHz (polyphase)
    int o = 0;
    for (int m = 0; m < nLo; m++) {
      intp.push(audioLo[m]);
      const float* d = &intp.z[intp.p];
      for (int ph = 0; ph < DECIM && o < n; ph++) {
        float a = 0;
        for (int t = 0; t < INT_TAPS / DECIM; t++) a += hInt[t * DECIM + ph] * d[t];
        out[o++] = a;
      }
    }
    while (o < n) out[o++] = 0;
    nLo = 0;
    if (count) smeterDb = 10 * log10f(power / count + 1e-14f);
  }

 private:
  Mode mode = MODE_USB;
  Nco ncoDown, ncoBfo;
  float hDec[DEC_TAPS], hCh[CH_TAPS], hInt[INT_TAPS];
  Fir<DEC_TAPS> decI, decQ;
  Fir<CH_TAPS> chI, chQ;
  Fir<INT_TAPS / DECIM> intp;
  float audioLo[BLOCK / DECIM + 1];
  int nLo = 0, phase = 0;
  float dcI = 0, dcQ = 0, phaseK = 0, gainK = 1;
  float eii = 0, eqq = 0, eiq = 0;
  float agcPeak = 1e-4f, amDc = 0;
};

// FFT radix-2 in-place, n = pangkat dua
static inline void fftRadix2(float* re, float* im, int n) {
  for (int i = 1, j = 0; i < n; i++) {
    int bit = n >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) {
      float t = re[i]; re[i] = re[j]; re[j] = t;
      t = im[i]; im[i] = im[j]; im[j] = t;
    }
  }
  for (int len = 2; len <= n; len <<= 1) {
    float ang = -2 * (float)M_PI / len;
    float wr = cosf(ang), wi = sinf(ang);
    for (int i = 0; i < n; i += len) {
      float cr = 1, ci = 0;
      for (int k = 0; k < len / 2; k++) {
        int a = i + k, b = a + len / 2;
        float vr = re[b] * cr - im[b] * ci, vi = re[b] * ci + im[b] * cr;
        re[b] = re[a] - vr; im[b] = im[a] - vi;
        re[a] += vr; im[a] += vi;
        float nr = cr * wr - ci * wi;
        ci = cr * wi + ci * wr;
        cr = nr;
      }
    }
  }
}
