# Wiring TX dan RX

Dokumen ini merangkum pin yang didefinisikan di dalam sketch sumber. Cocokkan kembali dengan board, modul, dan revisi PCB yang benar-benar digunakan sebelum menyalakan sistem.

## 1. Transmitter (TX) – ESP32 klasik

### nRF24L01

| Pin nRF24L01 | Pin ESP32 |
|---|---:|
| CE | GPIO 4 |
| CSN (CS) | GPIO 5 |
| SCK | GPIO 18 |
| MOSI | GPIO 23 |
| MISO | GPIO 19 |
| VCC | 3.3 V |
| GND | GND |

### Input dan indikator

| Perangkat | Pin ESP32 | Keterangan |
|---|---:|---|
| Throttle analog | GPIO 35 | ADC1, input-only |
| Steering analog | GPIO 34 | ADC1, input-only |
| Buzzer | GPIO 25 | Aktif HIGH |
| Trim kiri | GPIO 26 | Tombol ke GND, `INPUT_PULLUP` |
| Trim kanan | GPIO 27 | Tombol ke GND, `INPUT_PULLUP` |
| Reverse switch | GPIO 32 | Switch ke GND, `INPUT_PULLUP` |

## 2. Receiver (RX) – ESP32-C3

### nRF24L01

| Pin nRF24L01 | Pin ESP32-C3 |
|---|---:|
| CE | GPIO 4 |
| CSN (CS) | GPIO 5 |
| SCK | GPIO 6 |
| MISO | GPIO 10 |
| MOSI | GPIO 7 |
| VCC | 3.3 V |
| GND | GND |

### Aktuator

| Perangkat | Pin ESP32-C3 | Keterangan |
|---|---:|---|
| Sinyal ESC | GPIO 2 | PWM 50 Hz |
| Sinyal servo 1 | GPIO 3 | PWM 50 Hz |
| Sinyal servo 2 | GPIO 1 | Aktif jika `SERVO2_ENABLE true` |

### Catu daya dan ground

- Sketch RX mengasumsikan servo mendapat suplai 5 V dari regulator eksternal (Mini560 pada komentar sumber), bukan dari pin 5 V board ESP32-C3.
- Ground regulator servo, ESP32-C3, ESC, dan rangkaian terkait harus disatukan sebagai referensi sinyal.
- Komentar pada sketch menyatakan kabel merah BEC ESC tidak boleh disambungkan bersamaan dengan suplai 5 V eksternal tanpa rancangan power-path yang benar.
- Pastikan level tegangan sinyal, arus regulator, dan kemampuan suplai sesuai spesifikasi perangkat.

## 3. Hal yang harus diverifikasi

- Pin GPIO dapat berbeda fungsi atau memiliki batasan boot/strapping pada varian board tertentu. GPIO2 RX diberi catatan khusus pada sketch karena dapat memengaruhi proses boot.
- Pastikan pinout board ESP32-C3 yang digunakan benar; nama GPIO pada modul dan board development bisa membingungkan.
- Letakkan kapasitor decoupling dekat modul nRF24L01 dan gunakan suplai 3.3 V yang stabil. Modul radio dapat mengalami gangguan saat suplai drop.
- Jangan memasang propeler saat memeriksa PWM atau arah motor.
- Wiring ini diturunkan dari definisi pin di sketch, bukan hasil inspeksi rangkaian fisik.
