# Node Sensor Hemat Energi – Pemantau Level Air Tandon

Tugas Final mata kuliah **Sistem Tertanam** (Alternatif C). Node sensor ini mengukur level air tandon menggunakan **ESP32-S3-DevKitC-1** dan sensor ultrasonik **HC-SR04**. Untuk menghemat baterai, sistem memakai mode **light-sleep** dan **deep-sleep**.

**Anggota kelompok:**
- Faruq Awliya Labiib (5024241020)
- Atika Najwa Azzahra (5024241091)

**Dosen pengampu:** Dr. Muhtadin, S.T., M.T.

- Video pengujian: https://drive.google.com/drive/folders/1S-ZRIkyOpELcsVavHZQDIGrcTk12rRd2

## Cara Kerja

Satu siklus kerja berjalan seperti berikut:

1. **Active**: ESP32-S3 bangun dari deep-sleep, lalu memicu HC-SR04 dan mengukur lebar pulsa ECHO dengan interupsi + `esp_timer_get_time()`.
2. **Light-sleep 60 ms**: dijalankan di antara setiap *ping* agar gema *ping* sebelumnya hilang. Isi RAM tetap tersimpan, jadi hasil *ping* tidak hilang.
3. Setelah 5 *ping*, sistem menghitung **median**, lalu mengubahnya menjadi tinggi air (cm) dan persentase isi tandon. Hasilnya dicetak ke Serial Monitor.
4. **Deep-sleep 120 detik**, lalu siklus diulang. Nomor siklus disimpan di RTC memory (`RTC_DATA_ATTR`).

| Jeda | Mode | Alasan |
|---|---|---|
| ±60 ms antar-*ping* | Light-sleep | Jeda singkat, dan hasil *ping* harus tetap ada di RAM untuk menghitung median |
| 120 detik antarsiklus | Deep-sleep | Level air berubah lambat, dan tidak ada data RAM yang perlu dipertahankan |

LED pada GPIO 4 berkedip **1×** sebelum light-sleep dan **2×** sebelum deep-sleep, sebagai penanda fase saat mengukur arus.

## Perangkat Keras

- ESP32-S3-DevKitC-1
- HC-SR04 (5 V)
- 2 × baterai Li-ion 18650 2000 mAh, disusun seri (2S, 7,4 V)
- Modul step-down MP1584, keluaran diatur ke 5,0 V
- 3 × resistor 1 kΩ untuk pembagi tegangan ECHO
- Multimeter DT9205A untuk pengukuran arus

### Wiring

| Dari | Ke | Keterangan |
|---|---|---|
| Baterai (+) 2S | MP1584 IN+ | 7,4 V |
| Baterai (−) 2S | MP1584 IN− | GND |
| MP1584 OUT+ | ESP32-S3 5V dan HC-SR04 VCC | 5,0 V, paralel (multimeter seri di sini saat mengukur arus) |
| MP1584 OUT− | ESP32-S3 GND dan HC-SR04 GND | GND bersama |
| ESP32-S3 GPIO 18 | HC-SR04 TRIG | Langsung |
| HC-SR04 ECHO | R1 1 kΩ → GPIO 17, lalu R2 2 kΩ (2 × 1 kΩ) ke GND | Menurunkan 5 V menjadi ±3,3 V |
| ESP32-S3 GPIO 4 | LED (melalui resistor) ke GND | Penanda fase |

## Build dan Upload (PlatformIO)

1. Buka folder proyek di Visual Studio Code dengan ekstensi PlatformIO.
2. Hubungkan papan ke laptop lewat port **UART** (USB) di ESP32-S3-DevKitC-1.
3. Build dan upload:
   ```bash
   pio run -t upload
   ```
4. Buka Serial Monitor (baud 115200):
   ```bash
   pio device monitor -b 115200
   ```

Output serial memakai `Serial0` (UART0, GPIO 43/44), yang terhubung ke port UART papan.

## Konfigurasi

Konfigurasi ada di bagian atas `src/main.cpp`:

| Konstanta | Normal | Mode ukur arus | Fungsi |
|---|---|---|---|
| `LIGHT_SLEEP_MS` | 60 | 10000 | Durasi light-sleep antar-*ping* (ms) |
| `DEEP_SLEEP_SEC` | 120 | 120 | Durasi deep-sleep antarsiklus (detik) |
| `ACTIVE_EXTRA_MS` | 0 | 10000 | Menahan fase active agar terbaca multimeter (ms) |
| `NUM_SAMPLES` | 5 | 5 | Jumlah *ping* per siklus |
| `TRIG_PIN` / `ECHO_PIN` / `LED_PIN` | 18 / 17 / 4 | – | Pin |
| `TINGGI_TANDON_CM` | 100 | – | Jarak sensor ke dasar tandon (cm) |
| `JARAK_PENUH_CM` | 10 | – | Jarak sensor ke permukaan air saat penuh (cm) |

## Hasil Pengukuran Arus

Arus diukur di keluaran 5 V MP1584 dengan DT9205A pada skala 200 mA DC.

| Fase | Arus |
|---|---|
| Active | 22,3 mA |
| Light-sleep | 7,3 mA |
| Deep-sleep | 5,1 mA |

## Perkiraan Umur Baterai (2000 mAh)

Satu siklus terdiri dari active ±1,0 s, light-sleep 0,24 s, dan deep-sleep 120 s.

- Arus rata-rata di sisi 5 V: 636,05 mA·s / 121,24 s ≈ **5,25 mA**
- Arus dari baterai 2S, dengan asumsi efisiensi step-down 80%: (5 V × 5,25 mA) / (0,8 × 7,4 V) ≈ **4,43 mA**
- Umur baterai: 2000 mAh / 4,43 mA ≈ **451 jam (±18,8 hari)**

Fase deep-sleep menyumbang ±96% konsumsi energi. Arus deep-sleep tetap tinggi karena komponen di papan DevKit dan arus diam HC-SR04 (±2 mA). Memutus daya HC-SR04 dengan MOSFET saat deep-sleep diperkirakan memperpanjang umur baterai hingga ±725 jam.
