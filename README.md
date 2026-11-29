# Challenge: Sistem Kontrol Jarak Jauh dengan Node-RED + EMQX + Wokwi

- Nama : Maya Ardila Riani
- NPM  : 2410020050
- Mata kuliah : Pemrograman Internet of Things (Pertemuan 10)

ESP32 (disimulasikan di **Wokwi**) mengirim suhu dari DHT22 ke broker **broker.emqx.io:1883**.
**Node-RED Dashboard** menampilkan suhu dan mengontrol aktuator (LED, PWM, buzzer, servo) dua arah,
lengkap dengan feedback status dari perangkat.

```
 Wokwi (ESP32 + DHT22 + LED [+ buzzer + servo])
          |  MQTT (uplink: suhu, status, alarm  /  downlink: perintah)
          v
   broker.emqx.io:1883  (EMQX publik)
          ^
          |  MQTT
 Node-RED  --->  Dashboard (http://localhost:1880/ui)
```

## Isi repo

| Folder | Isi |
|---|---|
| `level1/` | Dasar: suhu (gauge), switch LED, status LED |
| `level2/` | + slider PWM, notifikasi suhu > 35 C, alarm dari ESP32 |
| `level3/` | + buzzer, servo, mode AUTO/MANUAL (bonus) |
| `LAPORAN.md` | Kerangka laporan per level |
| `docs/` | Screenshot dan video demo |

Setiap folder level berisi: `sketch.ino`, `diagram.json`, `libraries.txt` (untuk Wokwi) dan `flow_levelN.json` (Node-RED).

Video Demo

Demo Level 1 :
https://drive.google.com/file/d/1XBGSIFLoXOfLr6fnUQhQ5F0YFW4vR5Lh/view?usp=drivesdk

Demo Level 2 :
https://drive.google.com/file/d/1QImhDSYCR7xlCtcREyNvSeBS98lUR9SN/view?usp=drivesdk

Demo Level 3 :
https://drive.google.com/file/d/1-G4Q9gvzgA21Ev7oIyow5I2Q5E2D6AAu/view?usp=drivesdk

## Topik MQTT (prefiks `iot/2410020050/`)

| Fungsi | Topik | Arah | Level |
|---|---|---|---|
| Suhu | `iot/2410020050/sensor/suhu` | ESP32 -> Node-RED | 1 |
| Kontrol LED ("ON"/"OFF") | `iot/2410020050/aktuator/led` | Node-RED -> ESP32 | 1 |
| Status LED | `iot/2410020050/status/led` | ESP32 -> Node-RED | 1 |
| PWM LED (0-255) | `iot/2410020050/aktuator/pwm` | Node-RED -> ESP32 | 2 |
| Status PWM | `iot/2410020050/status/pwm` | ESP32 -> Node-RED | 2 |
| Alarm suhu > 35 C | `iot/2410020050/alarm/suhu` | ESP32 -> Node-RED | 2 |
| Mode ("AUTO"/"MANUAL") | `iot/2410020050/mode` | Node-RED -> ESP32 | 3 |
| Buzzer ("ON"/"OFF") | `iot/2410020050/aktuator/buzzer` | Node-RED -> ESP32 | 3 |
| Servo (0-180) | `iot/2410020050/aktuator/servo` | Node-RED -> ESP32 | 3 |
| Status mode / buzzer / servo | `iot/2410020050/status/mode`, `/status/buzzer`, `/status/servo` | ESP32 -> Node-RED | 3 |

## Pin

| Komponen | Pin ESP32 |
|---|---|
| DHT22 (SDA) | GPIO 15 |
| LED (+ resistor 220 ohm) | GPIO 2 |
| Buzzer | GPIO 4 |
| Servo (PWM) | GPIO 13 |

## Cara menjalankan (per level)

### A. Wokwi
1. Buka https://wokwi.com, buat project baru **ESP32**.
2. Ganti isi `sketch.ino` dengan file `levelN/sketch.ino`.
3. Buka tab `diagram.json`, ganti isinya dengan `levelN/diagram.json`.
4. Buka `libraries.txt` (atau Library Manager) dan pastikan library sesuai file `libraries.txt`.
5. Klik **Start the simulation**. Serial Monitor harus menampilkan `[MQTT] Terhubung ke broker` lalu `[SENSOR] Publish suhu ...` tiap 5 detik.
6. Klik **Save**, lalu salin link project untuk laporan.

### B. Node-RED
1. Pastikan `node-red-dashboard` terpasang (Manage palette).
2. Menu -> **Import** -> pilih `levelN/flow_levelN.json` -> **Import** -> **Deploy**.
3. Node MQTT harus berstatus hijau **connected** (broker.emqx.io:1883, perlu internet).
4. Buka dashboard di `http://localhost:1880/ui`.

Kerjakan satu level pada satu waktu. Hapus atau nonaktifkan tab level sebelumnya sebelum mengimpor level berikutnya.

## Pengujian

**Level 1:** suhu tampil di gauge 0-50 C dan berubah tiap 5 detik; switch LED ON/OFF menyalakan/mematikan LED di Wokwi; **Status LED** berubah sesuai feedback dari ESP32.

**Level 2:** slider mengatur kecerahan LED; saat suhu > 35 C (ubah suhu DHT22 di Wokwi) muncul teks dan toast merah di dashboard, dan ESP32 mengirim alarm ke `alarm/suhu`.

**Level 3:** mode AUTO: suhu > 35 C -> buzzer ON dan servo 90 derajat; suhu <= 35 C -> buzzer OFF dan servo 0 derajat (kontrol manual diabaikan). Mode MANUAL: buzzer dan servo dikontrol dari dashboard. Mode dan status semua aktuator tampil di dashboard.

## Catatan teknis

- Switch di dashboard memakai mode **decoupled**: posisi switch berubah mengikuti status feedback dari ESP32 (bukan sekadar mengikuti klik), sehingga tampilan selalu sama dengan keadaan perangkat, termasuk saat mode AUTO mengubah buzzer sendiri.
- Pada Level 2 dan 3, switch LED dan slider PWM mengendalikan pin yang sama (GPIO 2). Switch ON memakai kecerahan terakhir (awal 255), OFF mengatur duty 0, dan duty > 0 dianggap status "ON".
- Topik `status/pwm`, `status/mode`, `status/buzzer`, `status/servo`, dan pesan `NORMAL` pada `alarm/suhu` adalah tambahan untuk feedback dan tidak mengganggu topik wajib.
- ESP32 mengirim ulang status aktuator tiap 5 detik (bersama suhu), sehingga dashboard yang baru dibuka atau Node-RED yang baru di-Deploy otomatis sinkron.
- Simulasi Wokwi harus berada di **tab/jendela yang terlihat**. Browser memperlambat tab di latar belakang sehingga simulasi nyaris berhenti.
- Sketch kompatibel dengan core Arduino-ESP32 versi 2.x dan 3.x (API LEDC dipilih otomatis).
