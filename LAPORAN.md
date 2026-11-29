# Laporan Challenge: Sistem Kontrol Jarak Jauh dengan Node-RED + EMQX + Wokwi

Nama : Maya Ardila Riani
NPM  : 2410020050

Isi bagian yang bertanda `[ISI]`. Tempel screenshot ke folder `docs/` lalu rujuk dengan `![keterangan](docs/nama-file.png)`.

---

## Level 1 - Dasar

### 1. Arsitektur sistem

```
DHT22 --> ESP32 (Wokwi) --publish--> broker.emqx.io:1883 --subscribe--> Node-RED --> ui_gauge (suhu)
                       <--subscribe--                      <--publish---  ui_switch (LED)
                       --publish status LED-->                          --> ui_text (status LED)
```

### 2. Daftar topik MQTT

| Fungsi | Topik | Arah |
|---|---|---|
| Suhu | `iot/2410020050/sensor/suhu` | ESP32 -> Node-RED |
| Kontrol LED | `iot/2410020050/aktuator/led` | Node-RED -> ESP32 |
| Status LED | `iot/2410020050/status/led` | ESP32 -> Node-RED |

### 3. Screenshot Serial Monitor Wokwi
![serial level 1](docs/level1-serial.png)`

### 4. Screenshot Dashboard Node-RED
![dashboard level 1](docs/level1-dashboard.png)`

Video demo: [Tonton video Level 1]
https://drive.google.com/file/d/1XBGSIFLoXOfLr6fnUQhQ5F0YFW4vR5Lh/view?usp=drivesdk

### 5. Kendala dan solusi
- Library Manager Wokwi gagal memuat (*Error loading library index*). Solusi: library ditulis manual lewat file `libraries.txt` (PubSubClient, DHT sensor library, Adafruit Unified Sensor).
- Tombol dashboard terlihat tidak berfungsi dan data tidak masuk. Penyebabnya simulasi Wokwi berada di tab latar belakang sehingga diperlambat browser. Solusi: Wokwi dipindah ke jendela sendiri yang selalu terlihat.
- Switch tidak mengikuti status perangkat. Solusi: switch dibuat *decoupled* sehingga posisinya mengikuti feedback `status/led` dari ESP32, dan ESP32 mengirim ulang status tiap 5 detik agar dashboard yang baru dibuka langsung sinkron.

### 6. Link project Wokwi
https://wokwi.com/projects/481986002923510785

---

## Level 2 - Menengah

### 1. Arsitektur sistem
Sama seperti Level 1, ditambah:
```
ui_slider (PWM) --> aktuator/pwm --> ESP32 (ledcWrite ke LED GPIO 2)
ESP32 --> alarm/suhu (suhu > 35 C) --> ui_text merah
Node-RED: suhu > 35 C --> ui_text + ui_toast merah
```

### 2. Daftar topik MQTT

| Fungsi | Topik | Arah |
|---|---|---|
| Suhu | `iot/2410020050/sensor/suhu` | ESP32 -> Node-RED |
| Kontrol LED | `iot/2410020050/aktuator/led` | Node-RED -> ESP32 |
| Status LED | `iot/2410020050/status/led` | ESP32 -> Node-RED |
| PWM | `iot/2410020050/aktuator/pwm` | Node-RED -> ESP32 |
| Status PWM | `iot/2410020050/status/pwm` | ESP32 -> Node-RED |
| Alarm suhu | `iot/2410020050/alarm/suhu` | ESP32 -> Node-RED |

### 3. Screenshot Serial Monitor Wokwi
![serial level 2](docs/level2-serial.png)

### 4. Screenshot Dashboard Node-RED
![dashboard level 2](docs/level2-dashboard.png)

Video demo: [Tonton video Level 2]
https://drive.google.com/file/d/1QImhDSYCR7xlCtcREyNvSeBS98lUR9SN/view?usp=drivesdk

### 5. Kendala dan solusi
- Switch LED dan slider PWM memakai pin yang sama (GPIO 2) sehingga saling memengaruhi. Solusi: status LED ditentukan dari duty PWM (duty > 0 = ON, 0 = OFF), switch ON memakai kecerahan terakhir.
- Slider tertarik kembali ke nilai lama karena menerima feedback status tiap 5 detik. Solusi: feedback tidak lagi dikirim ke slider; nilai aktual ditampilkan pada teks "Nilai PWM".
- Peringatan suhu tidak kembali normal. Solusi: ESP32 mengirim pesan `NORMAL` ke `alarm/suhu` saat suhu turun.

### 6. Link project Wokwi
https://wokwi.com/projects/482000953086656513

---

## Level 3 - Lanjutan (Bonus)

### 1. Arsitektur sistem
Sama seperti Level 2, ditambah:
```
ui_switch (mode AUTO/MANUAL) --> mode            --> ESP32
ui_switch (buzzer)           --> aktuator/buzzer --> ESP32 (GPIO 4)
ui_slider (servo 0-180)      --> aktuator/servo  --> ESP32 (GPIO 13)
ESP32 --> status/mode, status/buzzer, status/servo --> ui_text
Mode AUTO: suhu > 35 C -> buzzer ON + servo 90 ; suhu <= 35 C -> buzzer OFF + servo 0
```

### 2. Daftar topik MQTT

| Fungsi | Topik | Arah |
|---|---|---|
| Suhu | `iot/2410020050/sensor/suhu` | ESP32 -> Node-RED |
| LED / status | `iot/2410020050/aktuator/led`, `iot/2410020050/status/led` | dua arah |
| PWM / status | `iot/2410020050/aktuator/pwm`, `iot/2410020050/status/pwm` | dua arah |
| Alarm suhu | `iot/2410020050/alarm/suhu` | ESP32 -> Node-RED |
| Mode / status | `iot/2410020050/mode`, `iot/2410020050/status/mode` | dua arah |
| Buzzer / status | `iot/2410020050/aktuator/buzzer`, `iot/2410020050/status/buzzer` | dua arah |
| Servo / status | `iot/2410020050/aktuator/servo`, `iot/2410020050/status/servo` | dua arah |

### 3. Screenshot Serial Monitor Wokwi
![serial level 3](docs/level3-serial.png)

### 4. Screenshot Dashboard Node-RED
![dashboard level 3](docs/level3-dashboard-auto.png)

Video demo: [Tonton video Level 3]
https://drive.google.com/file/d/1-G4Q9gvzgA21Ev7oIyow5I2Q5E2D6AAu/view?usp=drivesdk

### 5. Kendala dan solusi
- Kontrol manual bentrok dengan mode AUTO. Solusi: pada mode AUTO perintah manual buzzer dan servo diabaikan dan status dikirim ulang agar switch kembali sesuai kondisi perangkat.
- Servo dan LED sama-sama memakai PWM (timer LEDC). Solusi: servo memakai library ESP32Servo dengan alokasi timer terpisah.
- Slider servo tertarik kembali oleh feedback. Solusi: feedback dilepas dari slider seperti pada Level 2.

### 6. Link project Wokwi
https://wokwi.com/projects/482006199698408449
