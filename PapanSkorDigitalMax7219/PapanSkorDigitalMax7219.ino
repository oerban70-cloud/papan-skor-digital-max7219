// Papan Skor Digital — ESP32 + MAX7219 + 3 Tombol
// -------------------------------------------------------
// Dua tombol menambah skor Tim A dan Tim B (0-99), satu tombol
// reset yang harus DITAHAN 1,5 detik supaya skor tidak terhapus
// tanpa sengaja saat pertandingan sedang ramai.
//
// Tampilan: satu modul MAX7219 8 digit 7-segmen. Digit kiri
// (digit 7-6) = skor Tim A, digit kanan (digit 1-0) = skor
// Tim B, 4 digit tengah dibiarkan kosong sebagai pemisah.
//
// Driver MAX7219 ditulis LANGSUNG lewat SPI bawaan Arduino
// (SPI.h) — TIDAK butuh library eksternal (LedControl /
// MD_MAX72XX tidak terinstal), jadi sketch ini compile dengan
// library bawaan saja.
//
// Wiring (lihat schematic.png):
//   MAX7219 DIN  -> ESP32 GPIO23 (MOSI hardware SPI)
//   MAX7219 CLK  -> ESP32 GPIO18 (SCK hardware SPI)
//   MAX7219 CS   -> ESP32 GPIO5  (LOAD, dikendalikan manual)
//   MAX7219 VCC  -> 5V adaptor (modul 7-segmen butuh 5V)
//   MAX7219 GND  -> GND
//   Tombol A     -> ESP32 GPIO32 -> GND (INPUT_PULLUP, aktif LOW)
//   Tombol B     -> ESP32 GPIO33 -> GND (INPUT_PULLUP, aktif LOW)
//   Tombol Reset -> ESP32 GPIO25 -> GND (INPUT_PULLUP, aktif LOW)
//   ESP32 VIN    -> 5V adaptor, ESP32 GND -> GND
//
// Terverifikasi compile: lihat README.md (ukuran sketch + RAM).

#include <SPI.h>

// ---------------- Konfigurasi pin ----------------
const uint8_t PIN_CS_MAX7219    = 5;   // LOAD/CS MAX7219
const uint8_t PIN_DIN_MAX7219   = 23;  // MOSI hardware SPI
const uint8_t PIN_CLK_MAX7219   = 18;  // SCK hardware SPI
const uint8_t PIN_TOMBOL_TIM_A  = 32;  // tambah skor Tim A
const uint8_t PIN_TOMBOL_TIM_B  = 33;  // tambah skor Tim B
const uint8_t PIN_TOMBOL_RESET  = 25;  // reset skor (tahan 1,5 detik)

// ---------------- Konfigurasi MAX7219 ----------------
// Alamat register MAX7219 (datasheet Maxim MAX7219/MAX7221).
const uint8_t REG_NO_OP        = 0x00;
const uint8_t REG_DIGIT_0      = 0x01;  // digit 0 = paling kanan
const uint8_t REG_DECODE_MODE  = 0x09;
const uint8_t REG_INTENSITY    = 0x0A;
const uint8_t REG_SCAN_LIMIT   = 0x0B;
const uint8_t REG_SHUTDOWN     = 0x0C;
const uint8_t REG_DISPLAY_TEST = 0x0F;

const uint8_t DECODE_SEMUA_DIGIT = 0xFF;  // mode Code B untuk 8 digit
const uint8_t INTENSITAS_TENGAH  = 0x08;  // kecerahan 0-15
const uint8_t BATAS_SCAN_8_DIGIT = 0x07;  // tampilkan digit 0-7
const uint8_t MODE_NORMAL        = 0x01;  // keluar dari shutdown
const uint8_t TES_MATI           = 0x00;  // matikan display-test
const uint8_t DIGIT_KOSONG       = 0x0F;  // Code B: digit blank

const uint32_t KECEPATAN_SPI_HZ = 10000000;  // 10 MHz, aman untuk MAX7219

// Digit tempat tiap angka skor ditulis (digit 0 = paling kanan).
const uint8_t DIGIT_A_PULUHAN = 7;
const uint8_t DIGIT_A_SATUAN  = 6;
const uint8_t DIGIT_B_PULUHAN = 1;
const uint8_t DIGIT_B_SATUAN  = 0;

// ---------------- Konfigurasi tombol & skor ----------------
const uint8_t  SKOR_MAKSIMAL     = 99;    // 2 digit per tim
const uint8_t  SKOR_AWAL         = 0;
const uint32_t WAKTU_DEBOUNCE_MS = 50;    // abaikan pantulan tombol
const uint32_t WAKTU_TAHAN_RESET_MS = 1500;  // reset butuh tahan 1,5 detik

// ---------------- Keadaan program ----------------
uint8_t skorTimA = SKOR_AWAL;
uint8_t skorTimB = SKOR_AWAL;

// Satu tombol = satu keadaan debounce + satu pencatat waktu tekan.
struct Tombol {
  uint8_t  pin;                    // pin GPIO tombol
  bool     keadaanTerakhir;        // bacaan mentah terakhir (HIGH = lepas)
  bool     keadaanStabil;          // bacaan stabil sesudah debounce
  uint32_t waktuPerubahanTerakhir; // millis() saat bacaan mentah berubah
  uint32_t waktuMulaiDitekan;      // millis() saat tombol mulai ditekan
  bool     resetSudahJalan;        // khusus reset: cegah reset berulang
};

Tombol tombolA     = {PIN_TOMBOL_TIM_A, HIGH, HIGH, 0, 0, false};
Tombol tombolB     = {PIN_TOMBOL_TIM_B, HIGH, HIGH, 0, 0, false};
Tombol tombolReset = {PIN_TOMBOL_RESET, HIGH, HIGH, 0, 0, false};

// ---------------- Driver MAX7219 (SPI bawaan) ----------------

// Kirim satu pasangan (register, data) ke MAX7219.
// CS ditarik LOW selama transfer, lalu HIGH supaya data dikunci.
void tulisRegisterMax7219(uint8_t registerTujuan, uint8_t data) {
  SPI.beginTransaction(SPISettings(KECEPATAN_SPI_HZ, MSBFIRST, SPI_MODE0));
  digitalWrite(PIN_CS_MAX7219, LOW);
  SPI.transfer(registerTujuan);
  SPI.transfer(data);
  digitalWrite(PIN_CS_MAX7219, HIGH);
  SPI.endTransaction();
}

// Siapkan MAX7219: matikan tes, atur decode, kecerahan, jumlah digit,
// lalu nyalakan tampilan. Dipanggil sekali di setup().
void inisialisasiMax7219() {
  pinMode(PIN_CS_MAX7219, OUTPUT);
  digitalWrite(PIN_CS_MAX7219, HIGH);
  SPI.begin(PIN_CLK_MAX7219, -1, PIN_DIN_MAX7219, PIN_CS_MAX7219);
  tulisRegisterMax7219(REG_DISPLAY_TEST, TES_MATI);
  tulisRegisterMax7219(REG_DECODE_MODE, DECODE_SEMUA_DIGIT);
  tulisRegisterMax7219(REG_SCAN_LIMIT, BATAS_SCAN_8_DIGIT);
  tulisRegisterMax7219(REG_INTENSITY, INTENSITAS_TENGAH);
  tulisRegisterMax7219(REG_SHUTDOWN, MODE_NORMAL);
}

// Tulis skor kedua tim ke 8 digit: "AA    BB" (tengah kosong).
// Digit puluhan selalu ditulis (jadi 07, bukan 7) supaya posisi
// angka tidak bergeser saat skor berubah.
void tampilkanSkor() {
  tulisRegisterMax7219(REG_DIGIT_0 + DIGIT_A_PULUHAN, skorTimA / 10);
  tulisRegisterMax7219(REG_DIGIT_0 + DIGIT_A_SATUAN,  skorTimA % 10);
  tulisRegisterMax7219(REG_DIGIT_0 + DIGIT_B_PULUHAN, skorTimB / 10);
  tulisRegisterMax7219(REG_DIGIT_0 + DIGIT_B_SATUAN,  skorTimB % 10);
  // Empat digit tengah dibiarkan kosong sebagai pemisah antar tim.
  for (uint8_t digit = 2; digit <= 5; digit++) {
    tulisRegisterMax7219(REG_DIGIT_0 + digit, DIGIT_KOSONG);
  }
}

// ---------------- Tombol (debounce + tahan reset) ----------------

// Perbarui keadaan debounce satu tombol. Mengembalikan true tepat
// sekali saat tombol TERKONFIRMASI ditekan (transisi HIGH -> LOW
// yang bertahan melewati waktu debounce).
bool tombolBaruDitekan(Tombol &tombol) {
  const bool bacaan = digitalRead(tombol.pin);  // LOW = ditekan
  const uint32_t sekarang = millis();

  if (bacaan != tombol.keadaanTerakhir) {
    tombol.waktuPerubahanTerakhir = sekarang;
    tombol.keadaanTerakhir = bacaan;
  }
  if (sekarang - tombol.waktuPerubahanTerakhir < WAKTU_DEBOUNCE_MS) {
    return false;  // masih dalam masa pantulan, belum stabil
  }
  if (bacaan == tombol.keadaanStabil) {
    return false;  // tidak ada perubahan keadaan
  }
  tombol.keadaanStabil = bacaan;
  if (bacaan == LOW) {
    tombol.waktuMulaiDitekan = sekarang;
    return true;   // tepi turun terkonfirmasi = tombol ditekan
  }
  return false;    // tombol dilepas
}

// Cek apakah tombol reset sedang ditahan cukup lama. Mengembalikan
// true tepat sekali per sekali tahan (tidak berulang selama tombol
// masih ditekan). Debounce ditangani di dalam fungsi ini sendiri,
// karena tombolBaruDitekan() tidak dipakai untuk tombol reset.
bool resetDitahanCukupLama() {
  const uint32_t sekarang = millis();
  const bool bacaan = digitalRead(tombolReset.pin);  // LOW = ditekan

  if (bacaan != tombolReset.keadaanTerakhir) {
    tombolReset.waktuPerubahanTerakhir = sekarang;
    tombolReset.keadaanTerakhir = bacaan;
  }
  if (bacaan == HIGH) {
    tombolReset.keadaanStabil = HIGH;
    tombolReset.resetSudahJalan = false;  // tombol dilepas, siap lagi
    return false;
  }
  // Tombol ditekan: tunggu sampai bacaan stabil (lewat debounce).
  if (sekarang - tombolReset.waktuPerubahanTerakhir < WAKTU_DEBOUNCE_MS) {
    return false;
  }
  if (tombolReset.keadaanStabil == HIGH) {
    // Baru terkonfirmasi ditekan — mulai hitung waktu tahan dari sini.
    tombolReset.keadaanStabil = LOW;
    tombolReset.waktuMulaiDitekan = sekarang;
    return false;
  }
  if (tombolReset.resetSudahJalan) {
    return false;  // sudah direset pada tahan kali ini
  }
  if (sekarang - tombolReset.waktuMulaiDitekan >= WAKTU_TAHAN_RESET_MS) {
    tombolReset.resetSudahJalan = true;
    return true;
  }
  return false;
}

// ---------------- Program utama ----------------

void setup() {
  Serial.begin(115200);
  pinMode(PIN_TOMBOL_TIM_A, INPUT_PULLUP);
  pinMode(PIN_TOMBOL_TIM_B, INPUT_PULLUP);
  pinMode(PIN_TOMBOL_RESET, INPUT_PULLUP);
  inisialisasiMax7219();
  tampilkanSkor();
  Serial.println("Papan skor digital siap. Tim A 0 - 0 Tim B.");
}

void loop() {
  bool skorBerubah = false;

  if (tombolBaruDitekan(tombolA) && skorTimA < SKOR_MAKSIMAL) {
    skorTimA++;
    skorBerubah = true;
  }
  if (tombolBaruDitekan(tombolB) && skorTimB < SKOR_MAKSIMAL) {
    skorTimB++;
    skorBerubah = true;
  }
  if (resetDitahanCukupLama()) {
    skorTimA = SKOR_AWAL;
    skorTimB = SKOR_AWAL;
    skorBerubah = true;
    Serial.println("Skor direset ke 0 - 0.");
  }

  if (skorBerubah) {
    tampilkanSkor();
    Serial.print("Skor — Tim A: ");
    Serial.print(skorTimA);
    Serial.print("  Tim B: ");
    Serial.println(skorTimB);
  }
}
