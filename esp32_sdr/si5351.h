// Driver minimal Si5351 (tanpa library tambahan)
#pragma once
#include <Wire.h>
#include "config.h"
#include "si5351_calc.h"

class Si5351Lo {
 public:
  bool begin() {
    Wire.begin(PIN_SDA, PIN_SCL, 400000);
    Wire.beginTransmission(SI5351_ADDR);
    if (Wire.endTransmission() != 0) return false;
    write(3, 0xFF);                        // matikan semua output
    for (int r = 16; r < 24; r++) write(r, 0x80);
    write(15, 0x00);                       // sumber PLL = kristal
    write(183, 0xD2);                      // beban kristal 10 pF
    return true;
  }

  // f = frekuensi tengah yang diinginkan di mixer
  void set(uint32_t f) {
    const bool quad = !LO_X4;
    uint32_t out = LO_X4 ? f * 4 : f;
    uint32_t xtal = SI5351_XTAL + (int32_t)((int64_t)SI5351_XTAL * XTAL_CORR_PPB / 1000000000LL);
    SiPlan p = siPlan(out, xtal, quad);
    uint8_t r[8];

    siPack(p.a, p.b, p.c, r);
    burst(26, r);                          // PLL A

    if (p.divider != lastDivider) {        // hanya saat pembagi berubah (hindari klik)
      siPack(p.divider, 0, 1, r);
      burst(42, r);                        // MS0
      write(16, 0x0F);                     // CLK0: PLLA, 8 mA
      write(165, 0);
      if (quad) {
        burst(50, r);                      // MS1
        write(17, 0x0F);
        write(166, p.divider);             // geser 90 derajat
      }
      write(177, 0xA0);                    // reset PLL agar fase terkunci
      write(3, quad ? 0xFC : 0xFE);
      lastDivider = p.divider;
    }
  }

 private:
  uint32_t lastDivider = 0;
  void write(uint8_t reg, uint8_t val) {
    Wire.beginTransmission(SI5351_ADDR);
    Wire.write(reg); Wire.write(val);
    Wire.endTransmission();
  }
  void burst(uint8_t reg, const uint8_t* d) {
    Wire.beginTransmission(SI5351_ADDR);
    Wire.write(reg); Wire.write(d, 8);
    Wire.endTransmission();
  }
};
