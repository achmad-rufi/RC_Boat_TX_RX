# RC Boat – Wireless Transmitter & Receiver

Proyek sistem kendali kapal RC menggunakan dua mikrokontroler ESP32 dan radio **nRF24L01**.

> **Catatan penting:** Walaupun sering disebut radio LoRa secara umum, kode pada repository ini menggunakan **nRF24L01** dengan library RF24 (TMRh20), bukan modul LoRa SX1262/SX1278.

## Struktur repository

```text
RC_Boat_TX_RX/
├── TX/
│   └── TX.ino
├── RX/
│   └── RX.ino
├── docs/
│   ├── WIRING.md
│   ├── COMMUNICATION_PROTOCOL.md
│   └── TESTING_CHECKLIST.md
├── .gitignore
└── README.md
```

## Ringkasan sistem

| Bagian | Perangkat | Fungsi |
|---|---|---|
| TX | ESP32 klasik | Membaca throttle dan steering, trim, pemilihan arah maju/mundur, mengirim paket |
| RX | ESP32-C3 | Menerima paket, mengendalikan ESC dan dua servo, menjalankan failsafe |
| Radio | nRF24L01 | Komunikasi data dua arah secara fisik melalui mekanisme ACK radio |
| Aktuator | ESC + motor brushless/DC sesuai ESC | Penggerak propulsi kapal |
| Aktuator | Servo 1 dan servo 2 | Menggerakkan rudder |

## Persyaratan perangkat lunak

- Arduino IDE.
- Board package **ESP32 by Espressif Systems**.
- Library **RF24 by TMRh20**.
- Library `Preferences` tersedia bersama Arduino-ESP32 untuk TX.

Kode RX menyediakan kompatibilitas pemanggilan LEDC untuk Arduino-ESP32 core 2.x dan 3.x. Tetap lakukan kompilasi untuk board dan versi core yang benar sebelum instalasi.

## Cara menggunakan

1. Buka `TX/TX.ino` menggunakan Arduino IDE dan pilih board ESP32 yang sesuai.
2. Buka `RX/RX.ino` dan pilih board ESP32-C3 yang sesuai.
3. Periksa wiring pada [docs/WIRING.md](docs/WIRING.md).
4. Pastikan kedua perangkat memakai konfigurasi radio dan definisi paket yang sama.
5. Atur kalibrasi ADC throttle pada bagian konfigurasi TX berdasarkan hasil pembacaan perangkat fisik.
6. Upload RX terlebih dahulu, lalu TX.
7. Uji penerimaan radio tanpa menghubungkan propeler atau beban motor yang dapat membahayakan.
8. Ikuti [docs/TESTING_CHECKLIST.md](docs/TESTING_CHECKLIST.md).

## Parameter penting

Parameter berikut berada di bagian atas masing-masing sketch.

| Parameter | TX | RX | Nilai saat ini |
|---|---|---|---|
| RF channel | `RF_CHANNEL` | `RF_CHANNEL` | 110 |
| Data rate | `RF_DATARATE` | `RF_DATARATE` | 250 kbps |
| PA level | `RF_PA_LEVEL` | `RF_PA_LEVEL` | LOW |
| Alamat radio | `address` | `address` | `RADIO` |
| Magic packet | `PKT_MAGIC` | `PKT_MAGIC` | `0xA5` |
| Interval kirim | `SEND_INTERVAL_MS` | — | 20 ms (50 Hz) |
| Failsafe RX | — | `FAILSAFE_TIMEOUT_MS` | 500 ms |

## Konfigurasi yang wajib diperiksa sebelum penggunaan

- **Kalibrasi throttle:** `THR_ADC_NEUTRAL` dan `THR_ADC_FULL` pada TX masih berupa nilai contoh. Ukur nilai ADC pada perangkat aktual dan sesuaikan. Jangan menganggap nilai bawaan sudah cocok.
- **Arah throttle:** TX menggunakan `THROTTLE_ONEWAY true`; reverse dipilih melalui switch. RX menggunakan `ESC_BIDIRECTIONAL true`. Kedua pengaturan ini saling berkaitan.
- **Arah motor dan servo:** periksa `MOTOR_REVERSE_DIR`, `SERVO_REVERSE`, serta pemetaan endpoint servo.
- **Endpoint servo:** nilai pulsa harus sesuai batas mekanis rudder dan spesifikasi servo. Jangan memaksa servo menabrak stopper mekanis.
- **ESC:** prosedur kalibrasi dan arming bergantung pada model ESC. Ikuti manual ESC yang digunakan.
- **Catu daya:** suplai servo dan radio harus memadai. Semua ground sistem harus memiliki referensi bersama sesuai rancangan kelistrikan.

## Catatan keselamatan dan batasan implementasi

1. Lepaskan propeler saat pengujian awal, kalibrasi, dan debugging.
2. Pastikan motor berada pada kondisi stop saat sistem dinyalakan.
3. RX menerapkan failsafe ketika tidak menerima paket valid selama lebih dari 500 ms: motor dihentikan, servo kembali ke posisi tengah, dan status arm di-reset.
4. TX menghitung status koneksi dari hasil `radio.write()`. Keberhasilan tersebut bergantung pada ACK radio; itu bukan bukti bahwa ESC, servo, atau aktuator bekerja normal.
5. Failsafe bukan pengganti sakelar pemutus daya fisik. Sediakan cara memutus daya motor secara aman.
6. Uji jangkauan dan kehilangan paket di lingkungan terkendali sebelum kapal digunakan di air.
7. Jangan mengubah definisi struktur `RCPacket`, urutan field, ukuran data, atau algoritma CRC hanya pada salah satu sisi.

## Dokumentasi

- [Wiring TX dan RX](docs/WIRING.md)
- [Protokol komunikasi](docs/COMMUNICATION_PROTOCOL.md)
- [Checklist pengujian](docs/TESTING_CHECKLIST.md)

## Status

Repository ini merapikan dan mendokumentasikan dua sketch yang diberikan. Belum ada klaim bahwa firmware telah dikompilasi, diuji pada perangkat fisik, atau divalidasi di lingkungan operasi kapal.
