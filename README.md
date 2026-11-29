# Papan Skor Digital — ESP32 + MAX7219 + 3 Tombol

Skor futsal sering diperdebatkan karena tidak ada yang mencatat? Papan kecil
ini mencatatnya otomatis: dua tombol menambah skor Tim A dan Tim B, satu
layar 7-segmen besar menampilkan skornya, dan semua orang di pinggir
lapangan bisa melihat angka yang sama — tidak ada lagi yang bisa membantah.

Tiap tombol ditekan, ESP32 menambah skor, lalu chip MAX7219 menyalakan
angka tujuh segmen lewat SPI. Skor bertahan sampai 99 per tim. Kalau
pertandingan selesai, tahan tombol reset 1,5 detik dan kedua skor kembali
ke nol — tahan yang lama ini sengaja, supaya skor tidak terhapus tanpa
sengaja saat pertandingan sedang ramai.

Video penjelasan (60 detik):
https://www.youtube.com/shorts/UWS3qoZpBL4

## Komponen

| Bagian | Keterangan |
|---|---|
| ESP32 DevKit | Otak alat |
| Modul MAX7219 | Driver 7-segmen, 8 digit (satu modul) |
| Tombol tekan × 3 | Tim A +1, Tim B +1, Reset (INPUT_PULLUP) |
| Adaptor USB 5V 2A | Catu daya (modul 7-segmen butuh 5V) |

## Wiring

| Dari | Ke |
|---|---|
| MAX7219 DIN | ESP32 GPIO23 (MOSI hardware SPI) |
| MAX7219 CLK | ESP32 GPIO18 (SCK hardware SPI) |
| MAX7219 CS | ESP32 GPIO5 (LOAD, dikendalikan manual) |
| MAX7219 VCC | 5V adaptor |
| Tombol Tim A | ESP32 GPIO32 → GND |
| Tombol Tim B | ESP32 GPIO33 → GND |
| Tombol Reset | ESP32 GPIO25 → GND |
| ESP32 VIN | 5V adaptor |
| Semua GND | Digabung |

Skema lengkap: [schematic.png](schematic.png)

## Cara kerja

1. ESP32 membaca ketiga tombol dengan debounce 50 ms, jadi satu tekanan
   jari hanya dihitung sekali walau kontak tombol memantul.
2. Tombol Tim A / Tim B ditekan → skor tim itu naik 1 (maksimal 99),
   lalu ESP32 menulis angka baru ke MAX7219 lewat SPI.
3. Layar menampilkan skor sebagai "AA    BB": dua digit kiri untuk Tim A,
   dua digit kanan untuk Tim B, empat digit tengah dibiarkan kosong
   sebagai pemisah.
4. Tombol reset harus DITAHAN 1,5 detik — tekan singkat tidak berpengaruh,
   jadi skor aman dari ketidaksengajaan.
5. Skor juga dicetak ke Serial (115200) untuk debugging.

## Konfigurasi (di awal sketch)

- `PIN_CS_MAX7219` (5), `PIN_DIN_MAX7219` (23), `PIN_CLK_MAX7219` (18)
  — pin SPI ke modul MAX7219.
- `PIN_TOMBOL_TIM_A` (32), `PIN_TOMBOL_TIM_B` (33),
  `PIN_TOMBOL_RESET` (25) — pin tombol (INPUT_PULLUP, aktif LOW).
- `INTENSITAS_TENGAH` (8, skala 0–15) — kecerahan digit 7-segmen.
- `SKOR_MAKSIMAL` (99) — skor tertinggi per tim.
- `WAKTU_DEBOUNCE_MS` (50) — waktu debounce tombol.
- `WAKTU_TAHAN_RESET_MS` (1500) — lama tahan tombol reset.

## Library yang dibutuhkan

Tidak ada library eksternal. Sketch ini hanya memakai `SPI.h` bawaan
Arduino — driver MAX7219 ditulis langsung di sketch (tulis register
lewat SPI), jadi tidak perlu menginstal LedControl atau MD_MAX72XX.

## Compile

```sh
arduino-cli compile --fqbn esp32:esp32:esp32 PapanSkorDigitalMax7219
```

Terverifikasi 29 Nov 2026: sketch 296.597 byte (22% flash),
RAM 23.352 byte (7%), ESP32 core 4.0.0.

## Lisensi

MIT — lihat [LICENSE](LICENSE).
