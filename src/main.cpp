#include <Arduino.h>
#include "esp_sleep.h"
#include "esp_timer.h"
#include "driver/gpio.h"

// Gunakan Serial0 agar selalu terkunci ke pin fisik TX/RX (GPIO 43/44)
#define MON_SERIAL Serial0


// - Mode Normal (Demo Tugas) : ACTIVE_EXTRA_MS = 0,     LIGHT_SLEEP_MS = 60,    DEEP_SLEEP_SEC = 120
// - Mode Ukur Multimeter     : ACTIVE_EXTRA_MS = 10000, LIGHT_SLEEP_MS = 10000, DEEP_SLEEP_SEC = 120
const uint32_t ACTIVE_EXTRA_MS = 0;
const uint64_t LIGHT_SLEEP_MS  = 60;
const uint64_t DEEP_SLEEP_SEC  = 120;

const int TRIG_PIN = 18;
const int ECHO_PIN = 17; 
const int LED_PIN  = 4;  

const float TINGGI_TANDON_CM = 100.0f;
const float JARAK_PENUH_CM   = 10.0f;  

const int NUM_SAMPLES         = 5;       
const int64_t ECHO_TIMEOUT_US = 30000LL; 


RTC_DATA_ATTR uint32_t bootCount = 0;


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


float measureSinglePingCm() {
  echoStartUs = 0;
  echoEndUs   = 0;
  echoDone    = false;

  attachInterrupt(digitalPinToInterrupt(ECHO_PIN), onEchoChange, CHANGE);


  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);

  int64_t waitStart = esp_timer_get_time();
  while (!echoDone && (esp_timer_get_time() - waitStart) < ECHO_TIMEOUT_US) {
  
  }

  detachInterrupt(digitalPinToInterrupt(ECHO_PIN));

  if (!echoDone || echoEndUs <= echoStartUs) {
    return -1.0f;
  }

  float durationUs = (float)(echoEndUs - echoStartUs);
  return (durationUs * 0.0343f) / 2.0f;
}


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


void setup() {
  bootCount++;


  gpio_hold_dis((gpio_num_t)LED_PIN);
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);

  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
  digitalWrite(TRIG_PIN, LOW);

  MON_SERIAL.begin(115200);
  delay(20); 

  MON_SERIAL.println("\n==========================================");
  MON_SERIAL.printf("Siklus Pengukuran ke-%lu (Mode: ACTIVE)\n", bootCount);


  if (ACTIVE_EXTRA_MS > 0) {
    MON_SERIAL.printf("Menahan mode ACTIVE selama %lu ms untuk pengukuran arus...\n", ACTIVE_EXTRA_MS);
    uint32_t activeStart = millis();
    while ((millis() - activeStart) < ACTIVE_EXTRA_MS) {
      measureSinglePingCm();
      delay(60);
    }
  }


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


    if (i < NUM_SAMPLES - 1) {
      blinkTransition(1); 
      MON_SERIAL.flush();
      esp_sleep_enable_timer_wakeup(LIGHT_SLEEP_MS * 1000ULL);
      esp_light_sleep_start();
    }
  }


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


  MON_SERIAL.printf("Masuk Deep-Sleep selama %llu detik...\n", DEEP_SLEEP_SEC);
  MON_SERIAL.println("==========================================");

  blinkTransition(2);
  MON_SERIAL.flush();

  digitalWrite(TRIG_PIN, LOW);
  digitalWrite(LED_PIN, LOW);
  gpio_hold_en((gpio_num_t)LED_PIN);
  gpio_deep_sleep_hold_en();

  esp_sleep_enable_timer_wakeup(DEEP_SLEEP_SEC * 1000000ULL);
  esp_deep_sleep_start();
}

void loop() {
}