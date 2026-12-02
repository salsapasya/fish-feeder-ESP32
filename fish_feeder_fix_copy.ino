#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Keypad.h>
#include <DHT.h>
#include <RTClib.h>
#include <ESP32Servo.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <Preferences.h>

// ================= OLED =================
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET -1
#define OLED_ADDRESS 0x3C

Adafruit_SSD1306 display(
  SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET
);

// ================= KEYPAD =================
const byte ROWS = 4;
const byte COLS = 4;

char keys[ROWS][COLS] = {
  {'1','2','3','A'},
  {'4','5','6','B'},
  {'7','8','9','C'},
  {'*','0','#','D'}
};

byte rowPins[ROWS] = {33, 14, 27, 13};
byte colPins[COLS] = {19, 15, 18, 32};

Keypad keypad = Keypad(
  makeKeymap(keys), rowPins, colPins, ROWS, COLS
);

// ================= DHT11 =================
#define DHT_PIN 4
#define DHT_TYPE DHT11

DHT dht(DHT_PIN, DHT_TYPE);

// ================= DS18B20 =================
#define ONE_WIRE_BUS 25

OneWire oneWire(ONE_WIRE_BUS);
DallasTemperature sensorAir(&oneWire);

// ================= SERVO =================
#define SERVO_PIN 23

Servo servoPakan;

const int SUDUT_BUKA = 180;
const int SUDUT_TUTUP = 0;

const unsigned long durasiServo = 1000;
const unsigned long jedaServo = 500;

bool servoSedangAktif = false;
bool servoSudahMembuka = false;
unsigned long waktuServo = 0;

// ================= RTC =================
RTC_DS3231 rtc;

// ================= PREFERENCES =================
Preferences penyimpanan;

// ================= SENSOR =================
float humDHT = NAN;
float suhuAir = DEVICE_DISCONNECTED_C;

bool sensorAirTerdeteksi = false;

// ================= JADWAL PAKAN =================
int jumlahPakan = 3;

int jamPakan[3] = {7, 12, 17};
int menitPakan[3] = {0, 0, 0};

bool modeOtomatis = true;

int tanggalTerakhirPakan[3] = {-1, -1, -1};

// ================= HALAMAN =================
enum Halaman {
  HOME,
  MENU_UTAMA,
  MENU_JADWAL,
  INPUT_JUMLAH,
  INPUT_JAM_PAKAN,
  INPUT_JAM_RTC,
  PEMANTAUAN,
  MENU_MODE,
  KONFIRMASI_MANUAL,
  SEDANG_PAKAN,
  PAKAN_BERHASIL
};

Halaman halaman = HOME;

// ================= INPUT =================
String inputBuffer = "";
int slotDipilih = 0;

// ================= TIMER =================
unsigned long lastSensor = 0;
unsigned long lastDisplay = 0;
unsigned long waktuPesan = 0;

// ================= FORMAT WAKTU =================
String formatWaktu(int jam, int menit) {
  char buffer[6];
  sprintf(buffer, "%02d:%02d", jam, menit);
  return String(buffer);
}

// ================= SIMPAN PENGATURAN =================
void simpanPengaturan() {
  penyimpanan.putInt("jumlah", jumlahPakan);
  penyimpanan.putBool("otomatis", modeOtomatis);

  for (int i = 0; i < 3; i++) {
    String kJam = "jam" + String(i);
    String kMenit = "menit" + String(i);

    penyimpanan.putInt(kJam.c_str(), jamPakan[i]);
    penyimpanan.putInt(kMenit.c_str(), menitPakan[i]);
  }
}

// ================= BACA PENGATURAN =================
void bacaPengaturan() {
  jumlahPakan = penyimpanan.getInt("jumlah", 3);
  modeOtomatis = penyimpanan.getBool("otomatis", true);

  if (jumlahPakan < 1 || jumlahPakan > 3) {
    jumlahPakan = 3;
  }

  for (int i = 0; i < 3; i++) {
    String kJam = "jam" + String(i);
    String kMenit = "menit" + String(i);

    jamPakan[i] = penyimpanan.getInt(
      kJam.c_str(), jamPakan[i]
    );

    menitPakan[i] = penyimpanan.getInt(
      kMenit.c_str(), menitPakan[i]
    );

    if (jamPakan[i] < 0 || jamPakan[i] > 23) {
      jamPakan[i] = 7;
    }

    if (menitPakan[i] < 0 || menitPakan[i] > 59) {
      menitPakan[i] = 0;
    }
  }
}


// ================= BACA SENSOR =================
void bacaSensor() {

  // ---------- MEMBACA DHT11 ----------
  float h = dht.readHumidity();

  if (!isnan(h) && h >= 0 && h <= 100) {
    humDHT = h;

    Serial.print("Kelembapan DHT11: ");
    Serial.print(humDHT);
    Serial.println(" %");
  } else {
    humDHT = NAN;

    Serial.println("ERROR: Pembacaan DHT11 gagal!");
  }

  // ---------- MEMERIKSA DS18B20 ----------
  int jumlahSensorAir = sensorAir.getDeviceCount();

  sensorAirTerdeteksi = (jumlahSensorAir > 0);

  if (sensorAirTerdeteksi) {

    sensorAir.requestTemperatures();

    float hasilSuhu = sensorAir.getTempCByIndex(0);

    if (hasilSuhu != DEVICE_DISCONNECTED_C &&
        isfinite(hasilSuhu) &&
        hasilSuhu >= -55.0 &&
        hasilSuhu <= 125.0) {

      suhuAir = hasilSuhu;

      Serial.print("Suhu Air DS18B20: ");
      Serial.print(suhuAir);
      Serial.println(" C");

    } else {

      suhuAir = DEVICE_DISCONNECTED_C;

      sensorAirTerdeteksi = false;

      Serial.println("ERROR: Pembacaan DS18B20 gagal!");
    }

  } else {

    suhuAir = DEVICE_DISCONNECTED_C;

    Serial.println("ERROR: DS18B20 tidak terdeteksi!");
  }

  // ---------- MENAMPILKAN WAKTU RTC ----------
  DateTime now = rtc.now();

  Serial.print("Jam RTC: ");
  Serial.println(formatWaktu(now.hour(), now.minute()));

  Serial.println("=========================");
}


// ================= MULAI MEMBERI PAKAN =================
void mulaiPakan(String sumber) {
  if (servoSedangAktif) return;

  Serial.print("Mulai memberi pakan: ");
  Serial.println(sumber);

  servoSedangAktif = true;
  servoSudahMembuka = false;
  waktuServo = millis();

  halaman = SEDANG_PAKAN;

  servoPakan.write(SUDUT_BUKA);
  Serial.println("Servo bergerak membuka.");
}

// ================= PROSES SERVO =================
void prosesServo() {
  if (!servoSedangAktif) return;

  unsigned long sekarang = millis();

  if (!servoSudahMembuka &&
      sekarang - waktuServo >= durasiServo) {

    servoPakan.write(SUDUT_TUTUP);

    servoSudahMembuka = true;
    waktuServo = sekarang;

    Serial.println("Servo kembali menutup.");
  }

  if (servoSudahMembuka &&
      sekarang - waktuServo >= jedaServo) {

    servoSedangAktif = false;

    Serial.println("Pemberian pakan selesai.");

    halaman = PAKAN_BERHASIL;
    waktuPesan = millis();
  }
}

// ================= CEK JADWAL OTOMATIS =================
void cekJadwalPakan() {
  if (!modeOtomatis || servoSedangAktif) return;

  DateTime now = rtc.now();

  int tanggalHariIni =
    now.year() * 10000 +
    now.month() * 100 +
    now.day();

  for (int i = 0; i < jumlahPakan; i++) {

    if (now.hour() == jamPakan[i] &&
        now.minute() == menitPakan[i] &&
        tanggalTerakhirPakan[i] != tanggalHariIni) {

      tanggalTerakhirPakan[i] = tanggalHariIni;

      Serial.print("Jadwal pakan ke-");
      Serial.println(i + 1);

      mulaiPakan("Otomatis");
      break;
    }
  }
}

// ================= TAMPILAN HOME =================
void tampilHome() {
  DateTime now = rtc.now();

  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);

  display.setCursor(8, 0);
  display.println("FISH FEEDER");

  display.drawLine(0, 10, 127, 10, SSD1306_WHITE);

  display.setCursor(0, 16);
  display.print("Kelembapan: ");

  if (isnan(humDHT)) {
    display.println("ERROR");
  } else {
    display.print(humDHT, 0);
    display.println(" %");
  }

  display.setCursor(0, 28);
  display.print("Suhu Air: ");

  if (suhuAir == DEVICE_DISCONNECTED_C) {
    display.println("ERROR");
  } else {
    display.print(suhuAir, 1);
    display.println(" C");
  }

  display.setCursor(0, 40);
  display.print("Jam: ");
  display.print(formatWaktu(now.hour(), now.minute()));
  display.print(":");

  if (now.second() < 10) display.print("0");
  display.println(now.second());

  display.drawLine(0, 53, 127, 53, SSD1306_WHITE);

  display.setCursor(0, 55);
  display.println("A: MENU  B: PAKAN");

  display.display();
}

// ================= MENU UTAMA =================
void tampilMenuUtama() {
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);

  display.setCursor(25, 0);
  display.println("MENU UTAMA");

  display.drawLine(0, 10, 127, 10, SSD1306_WHITE);

  display.setCursor(0, 13);
  display.println("1. Jadwal Pakan");

  display.setCursor(0, 23);
  display.println("2. Atur Waktu RTC");

  display.setCursor(0, 33);
  display.println("3. Pemantauan Sensor");

  display.setCursor(0, 43);
  display.println("4. Mode Otomatis");

  display.setCursor(0, 55);
  display.println("D: Kembali");

  display.display();
}

// ================= MENU JADWAL =================
void tampilMenuJadwal() {
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);

  display.setCursor(25, 0);
  display.println("JADWAL PAKAN");

  display.drawLine(0, 10, 127, 10, SSD1306_WHITE);

  display.setCursor(0, 12);
  display.print("Jumlah: ");
  display.print(jumlahPakan);
  display.println(" kali/hari");

  for (int i = 0; i < 3; i++) {
    display.setCursor(0, 23 + i * 9);

    display.print(i + 1);
    display.print(". ");

    if (i < jumlahPakan) {
      display.println(formatWaktu(jamPakan[i], menitPakan[i]));
    } else {
      display.println("--:--");
    }
  }

  display.setCursor(0, 51);
  display.println("A:Jumlah  1-3:Jam");

  display.setCursor(0, 59);
  display.println("D:Kembali");

  display.display();
}

// ================= INPUT JUMLAH =================
void tampilInputJumlah() {
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);

  display.setCursor(10, 5);
  display.println("ATUR JUMLAH PAKAN");

  display.setCursor(0, 22);
  display.println("Masukkan angka 1-3");

  display.setCursor(0, 38);
  display.print("Input: ");
  display.println(inputBuffer);

  display.setCursor(0, 55);
  display.println("#:Simpan  *:Hapus");

  display.display();
}

// ================= INPUT JAM PAKAN =================
void tampilInputJamPakan() {
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);

  display.setCursor(10, 5);
  display.println("UBAH JADWAL PAKAN");

  display.setCursor(0, 20);
  display.print("Jadwal ke-");
  display.println(slotDipilih + 1);

  display.setCursor(0, 32);
  display.println("Format: HHMM");

  display.setCursor(0, 43);
  display.print("Input: ");
  display.println(inputBuffer);

  display.setCursor(0, 55);
  display.println("#:Simpan *:Hapus");

  display.display();
}

// ================= INPUT JAM RTC =================
void tampilInputJamRTC() {
  DateTime now = rtc.now();

  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);

  display.setCursor(25, 0);
  display.println("ATUR WAKTU RTC");

  display.drawLine(0, 10, 127, 10, SSD1306_WHITE);

  display.setCursor(0, 15);
  display.print("Jam sekarang: ");
  display.println(formatWaktu(now.hour(), now.minute()));

  display.setCursor(0, 28);
  display.println("Masukkan jam baru");

  display.setCursor(0, 40);
  display.print("Input HHMM: ");
  display.println(inputBuffer);

  display.setCursor(0, 55);
  display.println("#:Simpan *:Hapus");

  display.display();
}

// ================= PEMANTAUAN SENSOR =================
void tampilPemantauan() {
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);

  display.setCursor(20, 0);
  display.println("PEMANTAUAN SENSOR");

  display.drawLine(0, 10, 127, 10, SSD1306_WHITE);

  display.setCursor(0, 17);
  display.print("Kelembapan: ");

  if (isnan(humDHT)) {
    display.println("ERROR");
  } else {
    display.print(humDHT, 0);
    display.println(" %");
  }

  display.setCursor(0, 30);
  display.print("Suhu Air: ");

  if (suhuAir == DEVICE_DISCONNECTED_C) {
    display.println("SENSOR ERROR");
  } else {
    display.print(suhuAir, 1);
    display.println(" C");
  }

  display.setCursor(0, 43);

  if (suhuAir == DEVICE_DISCONNECTED_C) {
    display.println("Periksa sensor air");
  } else if (suhuAir < 22.0) {
    display.println("SUHU AIR TERLALU RENDAH!");
  } else if (suhuAir > 28.0) {
    display.println("SUHU AIR TERLALU TINGGI!");
  } else {
    display.println("SUHU AIR NORMAL");
  }

  display.setCursor(0, 57);
  display.println("D:Kembali");

  display.display();
}

// ================= MODE OTOMATIS =================
void tampilMode() {
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);

  display.setCursor(20, 5);
  display.println("MODE OTOMATIS");

  display.setCursor(0, 25);
  display.print("Status: ");

  display.println(modeOtomatis ? "AKTIF" : "NONAKTIF");

  display.setCursor(0, 42);
  display.println("A: Ubah Mode");

  display.setCursor(0, 55);
  display.println("D: Kembali");

  display.display();
}

// ================= KONFIRMASI MANUAL =================
void tampilKonfirmasiManual() {
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);

  display.setCursor(20, 5);
  display.println("PAKAN MANUAL");

  display.setCursor(5, 23);
  display.println("Beri pakan sekarang?");

  display.setCursor(5, 42);
  display.println("#: YA, BERI PAKAN");

  display.setCursor(5, 55);
  display.println("D: BATAL");

  display.display();
}

// ================= TAMPILAN SERVO =================
void tampilSedangPakan() {
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);

  display.setCursor(15, 15);
  display.println("SEDANG MEMBERI");

  display.setCursor(35, 30);
  display.println("PAKAN...");

  display.display();
}

// ================= PAKAN BERHASIL =================
void tampilPakanBerhasil() {
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);

  display.setCursor(20, 20);
  display.println("PAKAN BERHASIL");

  display.setCursor(20, 35);
  display.println("DIBERIKAN!");

  display.display();
}

// ================= UPDATE TAMPILAN =================
void perbaruiTampilan() {
  switch (halaman) {
    case HOME:
      tampilHome();
      break;

    case MENU_UTAMA:
      tampilMenuUtama();
      break;

    case MENU_JADWAL:
      tampilMenuJadwal();
      break;

    case INPUT_JUMLAH:
      tampilInputJumlah();
      break;

    case INPUT_JAM_PAKAN:
      tampilInputJamPakan();
      break;

    case INPUT_JAM_RTC:
      tampilInputJamRTC();
      break;

    case PEMANTAUAN:
      tampilPemantauan();
      break;

    case MENU_MODE:
      tampilMode();
      break;

    case KONFIRMASI_MANUAL:
      tampilKonfirmasiManual();
      break;

    case SEDANG_PAKAN:
      tampilSedangPakan();
      break;

    case PAKAN_BERHASIL:
      tampilPakanBerhasil();
      break;
  }
}

// ================= PROSES KEYPAD =================
void prosesKeypad(char key) {
  if (!key) return;

  Serial.print("Tombol: ");
  Serial.println(key);

  if (halaman == HOME) {

    if (key == 'A') {
      halaman = MENU_UTAMA;
    }
    else if (key == 'B') {
      halaman = KONFIRMASI_MANUAL;
    }
  }

  else if (halaman == MENU_UTAMA) {

    if (key == '1') {
      halaman = MENU_JADWAL;
    }
    else if (key == '2') {
      inputBuffer = "";
      halaman = INPUT_JAM_RTC;
    }
    else if (key == '3') {
      halaman = PEMANTAUAN;
    }
    else if (key == '4') {
      halaman = MENU_MODE;
    }
    else if (key == 'D') {
      halaman = HOME;
    }
  }

  else if (halaman == MENU_JADWAL) {

    if (key == 'A') {
      inputBuffer = "";
      halaman = INPUT_JUMLAH;
    }
    else if (key >= '1' && key <= '3') {
      slotDipilih = key - '1';
      inputBuffer = "";
      halaman = INPUT_JAM_PAKAN;
    }
    else if (key == 'D') {
      halaman = MENU_UTAMA;
    }
  }

  else if (halaman == INPUT_JUMLAH) {

    if (key >= '1' && key <= '3' &&
        inputBuffer.length() < 1) {
      inputBuffer += key;
    }
    else if (key == '*') {
      inputBuffer = "";
    }
    else if (key == '#') {
      if (inputBuffer.length() == 1) {
        jumlahPakan = inputBuffer.toInt();

        simpanPengaturan();

        inputBuffer = "";
        halaman = MENU_JADWAL;
      }
    }
    else if (key == 'D') {
      inputBuffer = "";
      halaman = MENU_JADWAL;
    }
  }

  else if (halaman == INPUT_JAM_PAKAN) {

    if (key >= '0' && key <= '9' &&
        inputBuffer.length() < 4) {
      inputBuffer += key;
    }
    else if (key == '*') {
      inputBuffer = "";
    }
    else if (key == '#') {
      if (inputBuffer.length() == 4) {
        int jam = inputBuffer.substring(0, 2).toInt();
        int menit = inputBuffer.substring(2, 4).toInt();

        if (jam >= 0 && jam <= 23 &&
            menit >= 0 && menit <= 59) {

          jamPakan[slotDipilih] = jam;
          menitPakan[slotDipilih] = menit;

          simpanPengaturan();

          inputBuffer = "";
          halaman = MENU_JADWAL;
        } else {
          inputBuffer = "";
          Serial.println("Format jam tidak valid.");
        }
      }
    }
    else if (key == 'D') {
      inputBuffer = "";
      halaman = MENU_JADWAL;
    }
  }
    else if (halaman == INPUT_JAM_RTC) {

    if (key >= '0' && key <= '9' &&
        inputBuffer.length() < 4) {
      inputBuffer += key;
    }
    else if (key == '*') {
      inputBuffer = "";
    }
    else if (key == '#') {
      if (inputBuffer.length() == 4) {
        int jam = inputBuffer.substring(0, 2).toInt();
        int menit = inputBuffer.substring(2, 4).toInt();

        if (jam >= 0 && jam <= 23 &&
            menit >= 0 && menit <= 59) {

          DateTime now = rtc.now();

          rtc.adjust(DateTime(
            now.year(),
            now.month(),
            now.day(),
            jam,
            menit,
            0
          ));

          // Tandai bahwa RTC sudah pernah disetel pengguna.
          penyimpanan.putBool("rtc_set", true);

          inputBuffer = "";
          halaman = MENU_UTAMA;

          Serial.println("Jam RTC berhasil diubah dan disimpan.");
        } else {
          inputBuffer = "";
          Serial.println("Format jam tidak valid.");
        }
      }
    }
    else if (key == 'D') {
      inputBuffer = "";
      halaman = MENU_UTAMA;
    }
  }

  else if (halaman == PEMANTAUAN) {

    if (key == 'D') {
      halaman = MENU_UTAMA;
    }
  }

  else if (halaman == MENU_MODE) {

    if (key == 'A') {
      modeOtomatis = !modeOtomatis;
      simpanPengaturan();
    }
    else if (key == 'D') {
      halaman = MENU_UTAMA;
    }
  }

  else if (halaman == KONFIRMASI_MANUAL) {

    if (key == '#') {
      mulaiPakan("Manual");
    }
    else if (key == 'D') {
      halaman = HOME;
    }
  }
}

// ================= SETUP =================
void setup() {
  Serial.begin(115200);
  delay(500);

  Wire.begin(21, 22);

  // OLED
  if (!display.begin(SSD1306_SWITCHCAPVCC, OLED_ADDRESS)) {
    Serial.println("OLED GAGAL");
    while (true) {
      delay(100);
    }
  }

  Serial.println("OLED OK");

  // Penyimpanan dibuka lebih awal agar status RTC dapat dibaca.
  penyimpanan.begin("fishfeeder", false);
  bacaPengaturan();

  // ================= RTC DS3231 =================
  if (!rtc.begin()) {
    Serial.println("RTC GAGAL - Periksa SDA, SCL, VCC, dan GND.");
    while (true) {
      delay(100);
    }
  }

  // ================= PEMERIKSAAN RTC =================

if (rtc.lostPower()) {
  Serial.println("PERINGATAN: RTC kehilangan daya!");
  Serial.println("Silakan atur waktu RTC melalui keypad.");
} else {
  Serial.println("RTC berjalan normal.");
}

DateTime waktuAwal = rtc.now();

Serial.print("Waktu RTC saat ESP32 menyala: ");
Serial.print(waktuAwal.hour());
Serial.print(":");
Serial.print(waktuAwal.minute());
Serial.print(":");
Serial.println(waktuAwal.second());

  // DHT11
  dht.begin();
  Serial.println("DHT11 OK");

  // DS18B20
  sensorAir.begin();
  sensorAir.setResolution(10);
  sensorAir.setWaitForConversion(true);

  Serial.println("DS18B20 berhasil diinisialisasi.");

  Serial.print("Jumlah DS18B20 saat awal: ");
  Serial.println(sensorAir.getDeviceCount());

  // Servo
  servoPakan.setPeriodHertz(50);

  int hasilAttach = servoPakan.attach(
    SERVO_PIN, 500, 2400
  );

  if (hasilAttach >= 0) {
    Serial.println("Servo berhasil di-attach.");
    servoPakan.write(SUDUT_TUTUP);
  } else {
    Serial.println("GAGAL ATTACH SERVO!");
  }

  // Pembacaan sensor pertama
  bacaSensor();

  halaman = HOME;
  perbaruiTampilan();

  Serial.println("FISH FEEDER SIAP");
}

// ================= LOOP =================
void loop() {

  // Pembacaan sensor setiap 2 detik
  if (millis() - lastSensor >= 2000) {
    bacaSensor();
    lastSensor = millis();
  }

  // Proses gerakan servo
  prosesServo();

  // Cek jadwal otomatis
  cekJadwalPakan();

  // Kembali ke tampilan awal setelah pakan selesai
  if (halaman == PAKAN_BERHASIL &&
      millis() - waktuPesan >= 1500) {
    halaman = HOME;
  }

  // Keypad hanya diproses saat servo tidak aktif
  if (!servoSedangAktif) {
    char key = keypad.getKey();

    if (key) {
      prosesKeypad(key);
      perbaruiTampilan();
    }
  }

  // Update OLED
  if (millis() - lastDisplay >= 500) {
    perbaruiTampilan();
    lastDisplay = millis();
  }
}