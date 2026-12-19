#include <Arduino.h>
#include "esp_sleep.h"
#include "esp_timer.h"
#include "driver/gpio.h"

// Gunakan Serial0 agar selalu terkunci ke pin fisik TX/RX (GPIO 43/44)
#define MON_SERIAL Serial0

// =====================================================================
// 1. PENGATURAN DURASI FASE (UBAH BAGIAN INI SESUAI KEBUTUHAN)
// =====================================================================
// - Mode Normal (Demo Tugas) : ACTIVE_EXTRA_MS = 0,     LIGHT_SLEEP_MS = 60,    DEEP_SLEEP_SEC = 120
// - Mode Ukur Multimeter     : ACTIVE_EXTRA_MS = 10000, LIGHT_SLEEP_MS = 10000, DEEP_SLEEP_SEC = 120
const uint32_t ACTIVE_EXTRA_MS = 0;    // Durasi tambahan fase Active (ms) sebelum masuk siklus ping
const uint64_t LIGHT_SLEEP_MS  = 10000;   // Durasi Light-Sleep antar-ping (ms) -> wajib ±60 ms di soal
const uint64_t DEEP_SLEEP_SEC  = 10;  // Durasi Deep-Sleep antar-siklus (detik) -> 120 s = 2 menit

// =====================================================================
// 2. KONFIGURASI PIN & DIMENSI TANDON (ESP32-S3-DevKitC-1)
// =====================================================================
const int TRIG_PIN = 18;
const int ECHO_PIN = 17; // Ubah ke 19 jika kabel ECHO masih di GPIO 19
const int LED_PIN  = 4;  // Pin RTC GPIO untuk LED eksternal (Active-High ke GND)

const float TINGGI_TANDON_CM = 100.0f; // Jarak dasar tandon ke sensor (cm)
const float JARAK_PENUH_CM   = 10.0f;  // Jarak permukaan air penuh ke sensor (cm)

const int NUM_SAMPLES         = 5;       // Jumlah sampel ping per siklus
const int64_t ECHO_TIMEOUT_US = 30000LL; // Batas tunggu pantulan 30 ms (~5 meter)

// Menyimpan jumlah siklus bangun pada memori RTC (tidak ter-reset saat deep-sleep)
RTC_DATA_ATTR uint32_t bootCount = 0;

// Variabel ISR untuk menangkap lebar pulsa ECHO menggunakan timer perangkat keras
volatile int64_t echoStartUs = 0;
volatile int64_t echoEndUs   = 0;
volatile bool echoDone       = false;

void IRAM_ATTR onEchoChange() {
  int64_t now = esp_timer_get_time();
  if (digitalRead(ECHO_PIN) == HIGH) {
    echoStartUs = now;
  } else if (echoStartUs > 0) {
    echoEndUs = now;
    echoDone = true;
  }
}

// =====================================================================
// FUNGSI KEDIP LED PENANDA TRANSISI (DIPASTIKAN LOW SEBELUM SLEEP)
// =====================================================================
void blinkTransition(int count) {
  for (int i = 0; i < count; i++) {
    digitalWrite(LED_PIN, HIGH);
    delay(60);
    digitalWrite(LED_PIN, LOW);
    if (i < count - 1) {
      delay(80);
    }
  }
}

// =====================================================================
// FUNGSI PENGUKURAN 1x PING (FASE ACTIVE)
// =====================================================================
float measureSinglePingCm() {
  echoStartUs = 0;
  echoEndUs   = 0;
  echoDone    = false;

  attachInterrupt(digitalPinToInterrupt(ECHO_PIN), onEchoChange, CHANGE);

  // Kirim pulsa trigger HIGH selama 10 mikrodetik
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);

  // Tunggu pulsa ECHO selesai atau mencapai batas timeout
  int64_t waitStart = esp_timer_get_time();
  while (!echoDone && (esp_timer_get_time() - waitStart) < ECHO_TIMEOUT_US) {
    // Menunggu interupsi tepi turun ECHO
  }

  detachInterrupt(digitalPinToInterrupt(ECHO_PIN));

  if (!echoDone || echoEndUs <= echoStartUs) {
    return -1.0f;
  }

  float durationUs = (float)(echoEndUs - echoStartUs);
  return (durationUs * 0.0343f) / 2.0f;
}

// =====================================================================
// FUNGSI FILTER MEDIAN UNTUK MEREDAM RIAK PERMUKAAN AIR
// =====================================================================
float getMedian(float arr[], int n) {
  for (int i = 0; i < n - 1; i++) {
    for (int j = 0; j < n - i - 1; j++) {
      if (arr[j] > arr[j + 1]) {
        float temp = arr[j];
        arr[j] = arr[j + 1];
        arr[j + 1] = temp;
      }
    }
  }
  return arr[n / 2];
}

// =====================================================================
// SIKLUS UTAMA (BERJALAN SEKALI SETIAP BANGUN DARI DEEP-SLEEP)
// =====================================================================
void setup() {
  bootCount++;

  // 1. Lepas kunci pin LED dari siklus deep-sleep sebelumnya & inisialisasi GPIO
  gpio_hold_dis((gpio_num_t)LED_PIN);
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);

  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
  digitalWrite(TRIG_PIN, LOW);

  MON_SERIAL.begin(115200);
  delay(20); // Stabilisasi tegangan sensor setelah bangun

  MON_SERIAL.println("\n==========================================");
  MON_SERIAL.printf("Siklus Pengukuran ke-%lu (Mode: ACTIVE)\n", bootCount);

  // 2. FASE ACTIVE TAMBAHAN (Hanya berjalan jika ACTIVE_EXTRA_MS > 0 untuk ukur multimeter)
  if (ACTIVE_EXTRA_MS > 0) {
    MON_SERIAL.printf("Menahan mode ACTIVE selama %lu ms untuk pengukuran arus...\n", ACTIVE_EXTRA_MS);
    uint32_t activeStart = millis();
    while ((millis() - activeStart) < ACTIVE_EXTRA_MS) {
      measureSinglePingCm();
      delay(60); // Jeda aktif CPU (bukan sleep) agar gema ultrasonik tidak bertabrakan
    }
  }

  // 3. FASE MULTI-PING + LIGHT-SLEEP ANTAR-PING
  float validReadings[NUM_SAMPLES];
  int validCount = 0;

  for (int i = 0; i < NUM_SAMPLES; i++) {
    float jarak = measureSinglePingCm();
    if (jarak > 0.0f) {
      validReadings[validCount++] = jarak;
      MON_SERIAL.printf("  Ping #%d: %.2f cm\n", i + 1, jarak);
    } else {
      MON_SERIAL.printf("  Ping #%d: Out of range\n", i + 1);
    }

    // Masuk Light-Sleep di antara tiap ping (kecuali setelah ping terakhir)
    if (i < NUM_SAMPLES - 1) {
      blinkTransition(1); // 1x kedip = penanda masuk Light-Sleep
      MON_SERIAL.flush();
      esp_sleep_enable_timer_wakeup(LIGHT_SLEEP_MS * 1000ULL);
      esp_light_sleep_start();
    }
  }

  // 4. FASE ACTIVE: PENGOLAHAN DATA LEVEL AIR TANDON
  if (validCount > 0) {
    float jarakPermukaan = getMedian(validReadings, validCount);
    float kapasitasMaks  = TINGGI_TANDON_CM - JARAK_PENUH_CM;
    float tinggiAir      = constrain(TINGGI_TANDON_CM - jarakPermukaan, 0.0f, kapasitasMaks);
    float persenIsi      = (tinggiAir / kapasitasMaks) * 100.0f;

    MON_SERIAL.println("------------------------------------------");
    MON_SERIAL.printf("Jarak Sensor ke Air : %.2f cm\n", jarakPermukaan);
    MON_SERIAL.printf("Ketinggian Air      : %.2f cm (%.1f%%)\n", tinggiAir, persenIsi);
  } else {
    MON_SERIAL.println("ERROR: Semua ping gagal. Periksa kabel ECHO / suplai 5V.");
  }

  // 5. FASE DEEP-SLEEP: KUNCI PIN LED KE 0V LALU TIDUR PANJANG
  MON_SERIAL.printf("Masuk Deep-Sleep selama %llu detik...\n", DEEP_SLEEP_SEC);
  MON_SERIAL.println("==========================================");

  blinkTransition(2); // 2x kedip = penanda masuk Deep-Sleep
  MON_SERIAL.flush();

  digitalWrite(TRIG_PIN, LOW);
  digitalWrite(LED_PIN, LOW);
  gpio_hold_en((gpio_num_t)LED_PIN);
  gpio_deep_sleep_hold_en();

  esp_sleep_enable_timer_wakeup(DEEP_SLEEP_SEC * 1000000ULL);
  esp_deep_sleep_start();
}

void loop() {
  // Tidak pernah dijalankan karena ESP32 masuk deep-sleep di akhir setup()
}