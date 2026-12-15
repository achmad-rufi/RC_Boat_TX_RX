// =====================================================
//  RC BOAT - TRANSMITTER (ESP32 biasa) + TRIM STEERING
//  Butuh: library RF24 (TMRh20)
//
//  Trim: tombol KIRI  GPIO26 -> GND
//        tombol KANAN GPIO27 -> GND   (INPUT_PULLUP, tanpa resistor luar)
//  Tahan kedua tombol 1 detik = reset trim ke 0
//  Throttle tanpa pegas: isi THR_ADC_* dari Serial Monitor (RAW_THR)
// =====================================================

#include <SPI.h>
#include <RF24.h>
#include <Preferences.h>

// ===================== NRF24 =====================
#define CE_PIN    4
#define CSN_PIN   5
#define SCK_PIN   18
#define MOSI_PIN  23
#define MISO_PIN  19

#define RF_CHANNEL   110
#define RF_DATARATE  RF24_250KBPS
#define RF_PA_LEVEL  RF24_PA_LOW     // naikkan ke RF24_PA_HIGH / MAX bila perlu jarak jauh

RF24 radio(CE_PIN, CSN_PIN);
const byte address[6] = "RADIO";     // HARUS SAMA DENGAN RX

// ===================== JOYSTICK =====================
#define THROTTLE_PIN 35              // input-only, ADC1
#define STEERING_PIN 34             // input-only, ADC1

#define INVERT_STEERING false

// ===== THROTTLE TANPA PEGAS (gaya remot pesawat) =====
// Throttle TIDAK dikalibrasi saat boot. Isi nilai ADC dari Serial Monitor (RAW_THR).
// Arah ditentukan oleh nilai FULL vs NEUTRAL, jadi tak perlu invert (tukar saja nilainya).
#define THROTTLE_ONEWAY  true    // true  = posisi bawah = stop, ke atas = maju (tanpa mundur)
                                 // false = tengah = netral, satu sisi maju, sisi lain mundur
#define THR_ADC_NEUTRAL  300     // ADC saat stop (ONEWAY) / saat netral tengah   <-- UKUR DULU
#define THR_ADC_FULL     3800    // ADC saat maju penuh                           <-- UKUR DULU
#define THR_ADC_REV      300     // ADC saat mundur penuh (hanya jika ONEWAY=false) <-- UKUR DULU

#define STICK_DEADBAND  40           // dalam satuan output (us)
#define ADC_MAX         4095
#define ADC_SAMPLES     4            // oversampling per pembacaan
#define FILTER_ALPHA    0.35f        // 0..1, makin kecil makin halus

// ===================== BUZZER (aktif HIGH) =====================
#define BUZZER_PIN 25

// ===================== TRIM STEERING =====================
#define TRIM_LEFT_PIN        26
#define TRIM_RIGHT_PIN       27
#define TRIM_STEP_US         5       // per langkah
#define TRIM_MAX_US          150     // batas +/-
#define TRIM_REPEAT_DELAY_MS 400     // jeda sebelum auto-repeat
#define TRIM_REPEAT_MS       100
#define TRIM_RESET_HOLD_MS   1000    // tahan 2 tombol untuk reset
#define TRIM_SAVE_DELAY_MS   2000    // simpan ke flash setelah tak ada perubahan

// ===================== MODE MUNDUR (SWITCH) =====================
// Switch SPST: satu kaki ke GPIO32, satu kaki ke GND (pull-up internal).
//   Terbuka (atau kabel putus) = MAJU   |   Tertutup ke GND = MUNDUR
// Syarat: THROTTLE_ONEWAY true dan ESC DUA ARAH (RX: ESC_BIDIRECTIONAL true).
// Arah baru hanya berlaku saat throttle di posisi stop.
#define REVERSE_SW_PIN       32
#define REVERSE_LIMIT_PCT    60      // batas daya mundur (0-100)
#define REVERSE_DEBOUNCE_MS  30

// ===================== TIMING =====================
#define SEND_INTERVAL_MS   20        // 50 Hz
#define FAIL_THRESHOLD     10        // gagal berturut-turut sebelum dianggap putus (~0.25 detik)
#define DISC_BEEP_INTERVAL 1000

// ===================== PAKET (HARUS SAMA DENGAN RX) =====================
#define PKT_MAGIC 0xA5

struct __attribute__((packed)) RCPacket {
  uint8_t  magic;
  uint16_t throttle;
  uint16_t steering;
  uint32_t sequence;
  uint8_t  crc;
};

uint8_t crc8(const uint8_t *data, size_t len) {
  uint8_t crc = 0;
  for (size_t i = 0; i < len; i++) {
    crc ^= data[i];
    for (uint8_t b = 0; b < 8; b++) {
      crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x07) : (uint8_t)(crc << 1);
    }
  }
  return crc;
}

// ===================== STICK =====================
struct Stick {
  uint8_t pin;
  bool    invert;
  int     center;      // hasil kalibrasi
  float   filtered;
};

// Array + indeks (bukan parameter bertipe Stick) agar lolos auto-prototype Arduino
Stick sticks[2] = {
  { THROTTLE_PIN, false, 2048, 2048.0f },
  { STEERING_PIN, INVERT_STEERING, 2048, 2048.0f }
};
#define STICK_THR 0
#define STICK_STR 1

int readAdcAveraged(uint8_t pin) {
  long sum = 0;
  for (int i = 0; i < ADC_SAMPLES; i++) sum += analogRead(pin);
  return (int)(sum / ADC_SAMPLES);
}

void calibrateStick(uint8_t idx) {
  Stick &s = sticks[idx];
  long sum = 0;
  const int N = 64;
  for (int i = 0; i < N; i++) {
    sum += analogRead(s.pin);
    delay(5);
  }
  int c = (int)(sum / N);

  if (c < 1200 || c > 2900) {
    Serial.printf("PERINGATAN: pusat joystick pin %u tidak wajar (%d), pakai 2048\n", s.pin, c);
    c = 2048;
  }
  s.center = c;
  s.filtered = c;
}

uint16_t readStick(uint8_t idx) {
  Stick &s = sticks[idx];
  int raw = constrain(readAdcAveraged(s.pin), 0, ADC_MAX);
  s.filtered += FILTER_ALPHA * (raw - s.filtered);
  int r = (int)s.filtered;

  // Mapping asimetris terhadap pusat hasil kalibrasi
  int us;
  if (r >= s.center) {
    us = 1500 + (long)(r - s.center) * 500 / max(1, ADC_MAX - s.center);
  } else {
    us = 1500 - (long)(s.center - r) * 500 / max(1, s.center);
  }

  if (s.invert) us = 3000 - us;
  us = constrain(us, 1000, 2000);

  if (abs(us - 1500) < STICK_DEADBAND) us = 1500;
  return (uint16_t)us;
}

// Throttle tanpa pegas: batas tetap, tanpa kalibrasi otomatis
uint16_t readThrottle() {
  Stick &s = sticks[STICK_THR];
  int raw = constrain(readAdcAveraged(s.pin), 0, ADC_MAX);
  s.filtered += FILTER_ALPHA * (raw - s.filtered);
  float r = s.filtered;

  float c = THR_ADC_NEUTRAL;
  float fwdSpan = (float)THR_ADC_FULL - c;
  if (fabsf(fwdSpan) < 1.0f) fwdSpan = 1.0f;
  float side = (r - c) / fwdSpan;          // >0 = sisi maju

  float us;
  if (side >= 0) {
    us = 1500.0f + 500.0f * side;
  } else if (THROTTLE_ONEWAY) {
    us = 1500.0f;                          // di bawah posisi stop = tetap stop
  } else {
    float revSpan = (float)THR_ADC_REV - c;
    if (fabsf(revSpan) < 1.0f) revSpan = 1.0f;
    us = 1500.0f - 500.0f * ((r - c) / revSpan);
  }

  int u = constrain((int)us, 1000, 2000);
  if (abs(u - 1500) < STICK_DEADBAND) u = 1500;
  return (uint16_t)u;
}

// ===================== BUZZER NON-BLOCKING =====================
// Pola: elemen bergantian ON, OFF, ON, ... (dalam ms)
const uint16_t PAT_START[]       = { 100 };
const uint16_t PAT_CONNECTED[]   = { 80, 80, 80 };
const uint16_t PAT_LOST[]        = { 300 };
const uint16_t PAT_DISC[]        = { 100 };
const uint16_t PAT_TRIM[]        = { 15 };
const uint16_t PAT_TRIM_CENTER[] = { 80 };
const uint16_t PAT_REV[]         = { 60, 60, 60 };         // 2 bip = mode MUNDUR aktif
const uint16_t PAT_FWD[]         = { 150 };                // 1 bip = mode MAJU aktif
const uint16_t PAT_REV_WARN[]    = { 40, 60, 40, 60, 40 }; // switch diubah saat throttle naik

const uint16_t *beepPattern = nullptr;
uint8_t  beepLen = 0;
uint8_t  beepIdx = 0;
unsigned long beepNext = 0;

void beepStart(const uint16_t *p, uint8_t n) {
  beepPattern = p;
  beepLen = n;
  beepIdx = 0;
  digitalWrite(BUZZER_PIN, HIGH);
  beepNext = millis() + p[0];
}

void beepUpdate() {
  if (!beepPattern) return;
  if ((long)(millis() - beepNext) < 0) return;

  beepIdx++;
  if (beepIdx >= beepLen) {
    digitalWrite(BUZZER_PIN, LOW);
    beepPattern = nullptr;
    return;
  }
  digitalWrite(BUZZER_PIN, (beepIdx % 2 == 0) ? HIGH : LOW);
  beepNext = millis() + beepPattern[beepIdx];
}

// ===================== STATE =====================
RCPacket pkt;
uint32_t sequenceNumber = 0;
bool connected = false;
uint8_t failCount = 0;
unsigned long lastSend = 0;
unsigned long lastDiscBeep = 0;
unsigned long lastPrint = 0;

// ===================== TRIM =====================
Preferences prefs;
int  trimUs = 0;
bool trimDirty = false;
unsigned long trimChangedAt = 0;

void setTrim(int v) {
  v = constrain(v, -TRIM_MAX_US, TRIM_MAX_US);
  if (v == trimUs) return;
  trimUs = v;
  trimDirty = true;
  trimChangedAt = millis();
  beepStart(trimUs == 0 ? PAT_TRIM_CENTER : PAT_TRIM, 1);
  Serial.printf("TRIM: %d us\n", trimUs);
}

void trimUpdate() {
  static unsigned long lSince = 0, rSince = 0, bothSince = 0, nextRepeat = 0;
  static bool resetDone = false;
  unsigned long now = millis();

  bool l = digitalRead(TRIM_LEFT_PIN)  == LOW;
  bool r = digitalRead(TRIM_RIGHT_PIN) == LOW;

  if (l) { if (!lSince) lSince = now; } else lSince = 0;
  if (r) { if (!rSince) rSince = now; } else rSince = 0;

  // Dua tombol ditahan -> reset
  if (l && r) {
    if (!bothSince) bothSince = now;
    if (!resetDone && now - bothSince >= TRIM_RESET_HOLD_MS) {
      resetDone = true;
      setTrim(0);
      beepStart(PAT_CONNECTED, 3);
    }
    nextRepeat = 0;
    return;
  }
  bothSince = 0;

  if (!l && !r) { resetDone = false; nextRepeat = 0; return; }
  if (resetDone) return;

  // Debounce 50 ms
  unsigned long since = l ? lSince : rSince;
  if (now - since < 50) return;

  int dir = l ? -TRIM_STEP_US : TRIM_STEP_US;
  if (nextRepeat == 0) {
    setTrim(trimUs + dir);
    nextRepeat = now + TRIM_REPEAT_DELAY_MS;
  } else if (now >= nextRepeat) {
    setTrim(trimUs + dir);
    nextRepeat = now + TRIM_REPEAT_MS;
  }
}

void trimSaveIfNeeded() {
  if (trimDirty && millis() - trimChangedAt >= TRIM_SAVE_DELAY_MS) {
    prefs.putShort("trim", (int16_t)trimUs);
    trimDirty = false;
    Serial.println("TRIM tersimpan");
  }
}

// Geser titik tengah, ujung 1000 dan 2000 tetap (rentang penuh tidak hilang)
uint16_t applyTrim(uint16_t us) {
  int c = 1500 + trimUs;
  int out;
  if (us >= 1500) out = c + (long)(us - 1500) * (2000 - c) / 500;
  else            out = c - (long)(1500 - us) * (c - 1000) / 500;
  return (uint16_t)constrain(out, 1000, 2000);
}

// ===================== MODE MUNDUR =====================
bool reverseActive = false;

// thr: 1500..2000 dari readThrottle() (lever satu arah). Mengembalikan 1500..2000 (maju)
// atau 1500..(1500 - limit) (mundur). Arah hanya berganti saat throttle di posisi stop.
uint16_t applyReverse(uint16_t thr) {
  if (!THROTTLE_ONEWAY) return thr;

  static bool swLast = false, swStable = false;
  static unsigned long swChanged = 0, lastWarn = 0;
  unsigned long now = millis();

  bool raw = digitalRead(REVERSE_SW_PIN) == LOW;
  if (raw != swLast) { swLast = raw; swChanged = now; }
  if (now - swChanged >= REVERSE_DEBOUNCE_MS) swStable = raw;

  bool atStop = (thr == 1500);

  if (atStop && swStable != reverseActive) {
    reverseActive = swStable;
    if (reverseActive) beepStart(PAT_REV, 3);
    else               beepStart(PAT_FWD, 1);
    Serial.println(reverseActive ? "MODE: MUNDUR" : "MODE: MAJU");
  } else if (!atStop && swStable != reverseActive && now - lastWarn >= 1000) {
    lastWarn = now;                         // turunkan throttle dulu agar arah berganti
    beepStart(PAT_REV_WARN, 5);
  }

  if (!reverseActive) return thr;
  int offset = ((int)thr - 1500) * REVERSE_LIMIT_PCT / 100;
  return (uint16_t)(1500 - offset);
}

// ===================== SETUP =====================
void setup() {
  Serial.begin(115200);
  delay(500);

  Serial.println();
  Serial.println("==============================");
  Serial.println("   RC BOAT TX + TRIM");
  Serial.println("==============================");

  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);
  pinMode(REVERSE_SW_PIN, INPUT_PULLUP);

  pinMode(TRIM_LEFT_PIN,  INPUT_PULLUP);
  pinMode(TRIM_RIGHT_PIN, INPUT_PULLUP);
  prefs.begin("rc", false);
  trimUs = constrain((int)prefs.getShort("trim", 0), -TRIM_MAX_US, TRIM_MAX_US);
  Serial.printf("Trim tersimpan: %d us\n", trimUs);

  analogReadResolution(12);
  analogSetPinAttenuation(THROTTLE_PIN, ADC_11db);
  analogSetPinAttenuation(STEERING_PIN, ADC_11db);

  Serial.println("Kalibrasi joystick - lepas kedua stick di posisi netral...");
  sticks[STICK_THR].filtered = readAdcAveraged(THROTTLE_PIN);   // throttle: tanpa kalibrasi
  calibrateStick(STICK_STR);
  Serial.printf("Pusat STR: %d | THR raw: %d (throttle tidak dikalibrasi)\n",
                sticks[STICK_STR].center, (int)sticks[STICK_THR].filtered);

  SPI.begin(SCK_PIN, MISO_PIN, MOSI_PIN, CSN_PIN);

  if (!radio.begin(&SPI) || !radio.isChipConnected()) {
    Serial.println("nRF24 ERROR! Cek wiring dan catu 3.3V (+ kapasitor).");
    while (true) {              // beep error
      digitalWrite(BUZZER_PIN, HIGH);
      delay(200);
      digitalWrite(BUZZER_PIN, LOW);
      delay(800);
    }
  }
  Serial.println("nRF24 TERDETEKSI");

  radio.setPALevel(RF_PA_LEVEL);
  radio.setDataRate(RF_DATARATE);
  radio.setChannel(RF_CHANNEL);
  radio.setCRCLength(RF24_CRC_16);
  radio.setRetries(4, 10);
  radio.setPayloadSize(sizeof(RCPacket));
  radio.openWritingPipe(address);
  radio.stopListening();

  lastDiscBeep = millis();
  beepStart(PAT_START, 1);

  Serial.println("TX READY - menunggu RX...");
  Serial.println();
}

// ===================== LOOP =====================
void loop() {
  unsigned long now = millis();
  beepUpdate();
  trimUpdate();
  trimSaveIfNeeded();

  if (now - lastSend < SEND_INTERVAL_MS) return;
  lastSend = now;

  // ---- Bangun paket ----
  pkt.magic    = PKT_MAGIC;
  pkt.throttle = applyReverse(readThrottle());
  pkt.steering = applyTrim(readStick(STICK_STR));
  pkt.sequence = sequenceNumber++;
  pkt.crc      = crc8((const uint8_t *)&pkt, sizeof(pkt) - 1);

  // ---- Kirim ----
  bool ok = radio.write(&pkt, sizeof(pkt));

  // ---- Deteksi koneksi (dengan debounce) ----
  if (ok) {
    failCount = 0;
    if (!connected) {
      connected = true;
      Serial.println();
      Serial.println(">>> RX CONNECTED <<<");
      beepStart(PAT_CONNECTED, 3);
    }
  } else {
    if (failCount < 255) failCount++;

    if (connected && failCount >= FAIL_THRESHOLD) {
      connected = false;
      Serial.println();
      Serial.println("!!! RX DISCONNECTED !!!");
      beepStart(PAT_LOST, 1);
      lastDiscBeep = now;
    }
  }

  if (!connected && !beepPattern && now - lastDiscBeep >= DISC_BEEP_INTERVAL) {
    beepStart(PAT_DISC, 1);
    lastDiscBeep = now;
  }

  // ---- Serial 5 Hz ----
  if (now - lastPrint >= 200) {
    lastPrint = now;
    Serial.printf("SEQ:%lu | %s | THR:%u (RAW_THR:%d) | STR:%u | TRIM:%d | %s (fail:%u)\n",
                  (unsigned long)pkt.sequence, reverseActive ? "REV" : "FWD", pkt.throttle, (int)sticks[STICK_THR].filtered,
                  pkt.steering, trimUs, ok ? "OK" : "FAIL", failCount);
  }
}
