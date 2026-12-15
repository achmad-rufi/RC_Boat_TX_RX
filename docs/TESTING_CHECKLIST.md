# Checklist pengujian

Lakukan pengujian bertahap. Jangan memasang propeler selama pengujian meja.

## A. Pemeriksaan sebelum daya dinyalakan

- [ ] Verifikasi semua pin TX dan RX terhadap board aktual.
- [ ] Pastikan modul nRF24L01 mendapat 3.3 V stabil.
- [ ] Pastikan tidak ada hubungan singkat antara VCC dan GND.
- [ ] Pastikan ground antarperangkat memiliki referensi bersama.
- [ ] Pastikan catu servo dan ESC sesuai spesifikasi.
- [ ] Lepaskan propeler atau lepaskan hubungan mekanis motor untuk pengujian awal.

## B. Pengujian TX

- [ ] Pilih board ESP32 klasik yang sesuai.
- [ ] Ukur nilai ADC throttle pada posisi stop.
- [ ] Ukur nilai ADC throttle pada posisi maju penuh.
- [ ] Sesuaikan `THR_ADC_NEUTRAL` dan `THR_ADC_FULL`.
- [ ] Pastikan steering netral terbaca sekitar 1500.
- [ ] Periksa arah steering dan `INVERT_STEERING`.
- [ ] Uji tombol trim kiri dan kanan.
- [ ] Uji penyimpanan trim setelah perubahan berhenti.
- [ ] Uji reset trim dengan menahan kedua tombol.
- [ ] Uji reverse switch hanya ketika throttle stop.
- [ ] Pastikan serial monitor menunjukkan TX READY dan status link yang sesuai.

## C. Pengujian RX tanpa motor aktif

- [ ] Pilih board ESP32-C3 yang benar.
- [ ] Pastikan nRF24L01 terdeteksi.
- [ ] Pastikan RX READY dan dapat menerima paket.
- [ ] Periksa nilai SEQ, THR, dan STR di Serial Monitor.
- [ ] Periksa servo center dan arah gerak.
- [ ] Sesuaikan endpoint servo agar tidak menabrak batas mekanis.
- [ ] Jika servo kedua digunakan, periksa arah dan endpoint-nya.

## D. Pengujian ESC

- [ ] Ikuti prosedur arming/kalibrasi ESC dari produsennya.
- [ ] Pastikan ESC menerima nilai netral/stop yang benar.
- [ ] Pastikan motor tidak aktif sebelum kondisi ARM terpenuhi.
- [ ] Uji maju dan mundur dengan motor diamankan.
- [ ] Jika arah terbalik, evaluasi `MOTOR_REVERSE_DIR` dan konfigurasi reverse TX.
- [ ] Periksa respons ramp dan pastikan tidak ada lonjakan yang tidak diinginkan.

## E. Pengujian failsafe dan radio

- [ ] Dengan sistem aman, matikan TX atau putuskan link.
- [ ] Pastikan RX masuk FAILSAFE setelah timeout 500 ms.
- [ ] Pastikan motor berhenti dan servo kembali ke center.
- [ ] Hidupkan kembali TX.
- [ ] Pastikan RX meminta throttle kembali ke netral sebelum ARM.
- [ ] Uji kehilangan paket dan jangkauan di area terkendali.
- [ ] Catat jarak, kondisi antena, tegangan suplai, dan jumlah paket gagal.

## F. Sebelum uji air

- [ ] Periksa kekedapan enclosure dan konektor.
- [ ] Pastikan baterai terpasang aman dan terlindung.
- [ ] Sediakan pemutus daya motor yang mudah dijangkau.
- [ ] Lakukan uji kendali pada kecepatan rendah di area aman.
- [ ] Jangan mengoperasikan kapal di dekat orang, perahu lain, atau area terlarang.
