# ESP32 SDR Radio — radio SDR tanpa PC

Pada SDR tipe I/Q (SoftRock dan sejenisnya), PC + soundcard biasanya mengerjakan DSP.
Di proyek ini tugas itu diambil alih ESP32 dengan layar ILI9341 2.8".

> **Status:** firmware berhasil di-compile dan inti DSP lulus tes di komputer.
> **Belum diuji di hardware asli.**

## Fitur
- Mode USB, LSB, CW, AM (48 kHz I/Q, spektrum selebar 48 kHz)
- Spektrum + waterfall; sentuh sinyal untuk langsung pindah frekuensi
- AGC, S-meter (relatif, dBFS), koreksi ketidakseimbangan I/Q otomatis
- Tombol sentuh MODE / BAND / STEP / VOL, plus rotary encoder
- Pengaturan tersimpan otomatis
- 5–30 MHz (LO quadrature) atau 0,5–30 MHz (LO x4), tergantung front-end

## Alur sinyal
```
Antena -> filter band -> QSD (Tayloe) -> I/Q -> PCM1808 -> ESP32 -> PCM5102A -> headphone/ampli
                            ^                               |
                          Si5351 <----------- I2C ----------+--> TFT ILI9341 + touch
```

## Komponen
| Komponen | Catatan |
|---|---|
| ESP32 DevKitC **38 pin** (WROOM-32) | GPIO0 harus tersedia di pin header |
| TFT 2.8" ILI9341 SPI + touch XPT2046 | 320x240 |
| Modul ADC PCM1808 | input I/Q |
| Modul DAC PCM5102A | output audio |
| Modul Si5351 (kristal 25 MHz) | osilator lokal |
| Board QSD / Tayloe (mis. FST3253 + op-amp) atau SoftRock | keluaran I/Q level line |
| Rotary encoder dengan tombol | tuning |
| Filter band-pass/low-pass, PAM8403 + speaker | filter sangat disarankan, speaker opsional |

**Dongle RTL-SDR tidak bisa dipakai:** ESP32 WROOM tidak punya USB host.
**Board CYD (ESP32-2432S028) tidak didukung:** pin bebasnya tidak cukup untuk I2S.

## Wiring
| TFT / Touch | ESP32 |
|---|---|
| SDI (MOSI), T_DIN | 23 |
| SDO (MISO), T_DO | 19 |
| SCK, T_CLK | 18 |
| CS | 15 |
| DC | 2 |
| RESET | 4 |
| T_CS | 5 |
| VCC, LED | 3V3 |

| PCM1808 | ESP32 |
|---|---|
| SCK (SCKI) | 0 |
| BCK | 26 |
| LRC | 25 |
| OUT | 34 |
| 5V / 3.3V / GND | 5V / 3V3 / GND |
| FMT, MD0, MD1 | GND (format I2S, mode slave) |
| LIN / RIN | I / Q dari QSD |

| PCM5102A | ESP32 |
|---|---|
| BCK | 26 |
| LCK | 25 |
| DIN | 22 |
| SCK | GND |
| FMT | GND |
| XSMT | 3V3 |
| VIN / GND | 5V / GND |

| Lainnya | ESP32 |
|---|---|
| Si5351 SDA / SCL | 21 / 27 |
| Encoder A / B / SW | 32 / 33 / 13 (common ke GND) |

**Si5351 ke QSD:** mode default (`LO_X4 0`) memakai CLK0 dan CLK1 beda fase 90 derajat.
Board SoftRock atau QSD dengan pembagi 74AC74 memakai `LO_X4 1` (hanya CLK0).
Atur di `esp32_sdr/config.h`.

## Upload
**PlatformIO**
```
pio run -t upload
pio device monitor
```
**Arduino IDE**
1. Pasang board **esp32 by Espressif versi 2.0.17** (kode memakai driver I2S versi lama).
2. Pasang library **TFT_eSPI** 2.5.43.
3. Salin isi `User_Setup.h` ke `libraries/TFT_eSPI/User_Setup.h`.
4. Buka `esp32_sdr/esp32_sdr.ino`, pilih **ESP32 Dev Module**, upload.

## Pemakaian
- Boot pertama: kalibrasi sentuh. Ulangi dengan menahan tombol encoder saat boot.
- Putar encoder: tuning. Tekan: ganti step.
- Tahan tombol 1 detik: tukar I/Q (pakai jika USB/LSB terbalik; muncul tanda `QI`).
- Garis merah di spektrum = frekuensi yang sedang didengar.

## Urutan uji hardware
1. Layar dan sentuh saja. Tulisan `Si5351?` merah berarti I2C belum terhubung.
2. Pasang Si5351, cek frekuensinya (LO = frekuensi layar − 6 kHz).
3. Pasang PCM1808 + PCM5102A, sentuh input I/Q: spektrum harus bergerak.
4. Pasang QSD dan antena, cari stasiun AM/SSB.

## Tes di komputer
```
g++ -O2 -std=c++17 test/test_dsp.cpp -o t && ./t
```

## Batasan
- Penerima saja, tidak bisa memancar.
- Belum ada mode FM; FM broadcast (88–108 MHz) di luar jangkauan.
- Kualitas terima sangat bergantung pada front-end, filter, dan grounding.
