# Protokol komunikasi TX–RX

## Media radio

Kedua sketch menggunakan modul **nRF24L01** melalui library RF24 (TMRh20).

| Parameter | Nilai TX | Nilai RX |
|---|---|---|
| RF channel | 110 | 110 |
| Data rate | 250 kbps | 250 kbps |
| PA level | `RF24_PA_LOW` | `RF24_PA_LOW` |
| Pipe address | `"RADIO"` | `"RADIO"` |
| CRC radio | 16-bit | 16-bit |
| Payload size | `sizeof(RCPacket)` | `sizeof(RCPacket)` |

TX membuka writing pipe dan `stopListening()`. RX membuka reading pipe nomor 1 dan `startListening()`.

## Struktur payload aplikasi

Kedua sketch mendefinisikan struktur packed yang sama:

| Field | Tipe | Ukuran | Kegunaan |
|---|---|---:|---|
| `magic` | `uint8_t` | 1 byte | Penanda paket, `0xA5` |
| `throttle` | `uint16_t` | 2 byte | Perintah throttle, umumnya 1000–2000 |
| `steering` | `uint16_t` | 2 byte | Perintah steering, umumnya 1000–2000 |
| `sequence` | `uint32_t` | 4 byte | Nomor urut paket |
| `crc` | `uint8_t` | 1 byte | CRC-8 aplikasi |

Total payload: **10 byte**.

Kedua sisi memakai `__attribute__((packed))` agar tidak ada padding struktur yang mengubah tata letak byte.

## Validasi paket pada RX

RX menerima paket lalu memeriksa:

1. `magic` harus sama dengan `0xA5`.
2. CRC-8 harus cocok.
3. Throttle berada pada rentang 900–2100.
4. Steering berada pada rentang 900–2100.

Algoritma CRC aplikasi menggunakan polinomial `0x07`, nilai awal 0, dan diproses atas seluruh byte sebelum field `crc`.

## Perilaku kontrol

- TX mengirim setiap 20 ms (target 50 Hz).
- Throttle TX dipetakan ke nilai pulsa 1000–2000. Pada mode one-way, posisi stop berada di sekitar 1500 dan perintah maju di atas 1500.
- Reverse TX dipilih melalui switch, tetapi perubahan arah hanya diterapkan saat throttle terdeteksi stop.
- Steering TX dikoreksi dengan trim yang disimpan menggunakan `Preferences`.
- RX memetakan throttle menjadi target PWM motor dan menerapkan ramp.
- RX memetakan steering menjadi pulsa servo 1 dan, jika diaktifkan, servo 2.
- RX mengaktifkan failsafe jika tidak ada paket valid selama lebih dari 500 ms.

## Catatan interpretasi status link

`radio.write()` pada TX mengembalikan status berdasarkan mekanisme auto-ack nRF24. Status tersebut tidak mengonfirmasi bahwa aktuator di kapal bergerak sesuai perintah. Untuk validasi end-to-end yang lebih kuat, diperlukan telemetri aplikasi dari RX ke TX; fitur tersebut belum ada pada sketch ini.
