// =====================================================
//  RC BOAT - RECEIVER (ESP32-C3) + ESC
//  Butuh: arduino-esp32 core 2.x ATAU 3.x (otomatis terdeteksi),
//         library RF24 (TMRh20)
//  ESC dan servo digerakkan via LEDC (tanpa library ESP32Servo)
//
//  WIRING PENTING:
//   - ESC: sambungkan HANYA sinyal (GPIO2) dan GND.
//          Kabel MERAH (BEC) ESC jangan disambung ke 5V lain!
//   - Servo: 5V dari Mini560 5V (bukan dari pin 5V ESP).
//   - Semua GND disatukan.
// =====================================================

#include <SPI.h>
#include <RF24.h>

// ===================== NRF24 =====================
#define CE_PIN    4
#define CSN_PIN   5
#define SCK_PIN   6
#define MISO_PIN  10
#define MOSI_PIN  7

#define RF_CHANNEL   110
#define RF_DATARATE  RF24_250KBPS
#define RF_PA_LEVEL  RF24_PA_LOW     // naikkan ke RF24_PA_HIGH / MAX bila perlu jarak jauh

RF24 radio(CE_PIN, CSN_PIN);
const byte address[6] = "RADIO";     // HARUS SAMA DENGAN TX

// ===================== ESC =====================
#define ESC_PIN            2         // GPIO2 = strapping pin; lepas kabel sinyal ESC jika gagal boot/upload
#define ESC_PWM_FREQ       50
#define ESC_PWM_BITS       14
#define ESC_PWM_CH         0         // channel 0 -> timer 0 (servo di channel 2 -> timer 1)
#define ESC_BIDIRECTIONAL  true      // true  = ESC dua arah (netral 1500us, bisa mundur)
                                     // false = ESC satu arah (stop 1000us)
#define ESC_MIN_US         1000
#define ESC_MAX_US         2000

#define MOTOR_MIN_PWM          15    // lompatan awal; ESC punya deadband sendiri
#define MOTOR_RAMP_STEP        12    // perubahan per interval (akselerasi halus)
#define MOTOR_RAMP_INTERVAL_MS 10
#define MOTOR_REVERSE_DIR      false // true jika maju/mundur terbalik

// ===================== SERVO (via LEDC) =====================
#define SERVO_PIN      3
#define SERVO_PWM_FREQ 50
#define SERVO_PWM_BITS 14
#define SERVO_PWM_CH   2             // channel 2 -> timer 1 (terpisah dari ESC)

// Batas absolut pulsa (pengaman). Jangan lebih lebar dari kemampuan mekanis servo/ruder.
#define SERVO_MIN_US   700
#define SERVO_MAX_US   2300
#define SERVO_REVERSE  false

// Pemetaan ASIMETRIS: tiap sisi punya ujung sendiri.
//  stick 1000 -> SERVO_US_AT_1000 ; stick 1500 -> SERVO_US_CENTER ; stick 2000 -> SERVO_US_AT_2000
// Lihat kolom STR di Serial RX saat stick ke kiri: STR < 1500 = sisi "1000", STR > 1500 = sisi "2000".
// Lebarkan HANYA sisi yang kurang tajam (mis. +100 us), uji, lalu naikkan bertahap.
#define SERVO_US_AT_1000  820
#define SERVO_US_CENTER   1450
#define SERVO_US_AT_2000  2080

// ===================== SERVO 2 (ruder kedua) =====================
// Mengikuti stick steering yang sama dengan servo 1, tetapi punya ujung & tengah sendiri.
// Arah berlawanan (ruder terpasang terbalik/cermin)? Tukar nilai AT_1000 dan AT_2000-nya.
// Pin 1 dan channel 3: channel 3 memakai timer 1 bersama servo 1 (frekuensi & resolusi sama).
#define SERVO2_ENABLE      true
#define SERVO2_PIN         1
#define SERVO2_PWM_CH      3
#define SERVO2_US_AT_1000  820
#define SERVO2_US_CENTER   1450
#define SERVO2_US_AT_2000  2080

// ===================== KONTROL =====================
#define STICK_CENTER        1500
#define STICK_DEADBAND      50
#define FAILSAFE_TIMEOUT_MS 500

// ===================== PAKET (HARUS SAMA DENGAN TX) =====================
#define PKT_MAGIC 0xA5

struct __attribute__((packed)) RCPacket {
  uint8_t  magic;
  uint16_t throttle;   // 1000..2000
  uint16_t steering;   // 1000..2000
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

bool packetValid(const RCPacket &p) {
  if (p.magic != PKT_MAGIC) return false;
  if (p.crc != crc8((const uint8_t *)&p, sizeof(p) - 1)) return false;
  if (p.throttle < 900 || p.throttle > 2100) return false;
  if (p.steering < 900 || p.steering > 2100) return false;
  return true;
}

// ===================== STATE =====================
RCPacket latest;
unsigned long lastReceiveTime = 0;
bool failsafeActive = true;
bool armed = false;          // motor baru aktif setelah throttle netral
int  targetPwm  = 0;         // -255..255
int  currentPwm = 0;
uint32_t badPackets = 0;
int  lastServoUs = 0;        // untuk debug
int  lastServo2Us = 0;       // untuk debug
int  lastEscUs   = 0;        // untuk debug

// ===================== PWM (kompatibel core 2.x & 3.x) =====================
#if defined(ESP_ARDUINO_VERSION_MAJOR) && (ESP_ARDUINO_VERSION_MAJOR >= 3)
  // Core 3.x: ledcWrite memakai nomor pin
  bool pwmAttach(uint8_t pin, uint32_t freq, uint8_t bits, uint8_t ch) {
    return ledcAttachChannel(pin, freq, bits, ch);
  }
  void pwmWrite(uint8_t pin, uint8_t ch, uint32_t duty) {
    (void)ch;
    ledcWrite(pin, duty);
  }
#else
  // Core 2.x: ledcWrite memakai nomor channel
  bool pwmAttach(uint8_t pin, uint32_t freq, uint8_t bits, uint8_t ch) {
    ledcSetup(ch, freq, bits);
    ledcAttachPin(pin, ch);
    return true;
  }
  void pwmWrite(uint8_t pin, uint8_t ch, uint32_t duty) {
    (void)pin;
    ledcWrite(ch, duty);
  }
#endif

// ===================== ESC / MOTOR =====================
void escWriteUs(int us) {
  us = constrain(us, ESC_MIN_US, ESC_MAX_US);
  lastEscUs = us;
  uint32_t duty = (uint32_t)us * ((1UL << ESC_PWM_BITS) - 1) / 20000UL;
  pwmWrite(ESC_PIN, ESC_PWM_CH, duty);
}

// s: -255..255
void motorApply(int s) {
  s = constrain(s, -255, 255);
  if (MOTOR_REVERSE_DIR) s = -s;

  int us;
  if (ESC_BIDIRECTIONAL) us = 1500 + s * 500 / 255;
  else                   us = 1000 + max(s, 0) * 1000 / 255;
  escWriteUs(us);
}

void motorStopNow() {
  targetPwm = 0;
  currentPwm = 0;
  motorApply(0);
}

int throttleToPwm(uint16_t throttle) {
  int thr = constrain((int)throttle, 1000, 2000);

  if (abs(thr - STICK_CENTER) <= STICK_DEADBAND) return 0;

  if (thr > STICK_CENTER) {
    return map(thr, STICK_CENTER + STICK_DEADBAND, 2000, MOTOR_MIN_PWM, 255);
  }
  return -map(thr, STICK_CENTER - STICK_DEADBAND, 1000, MOTOR_MIN_PWM, 255);
}

// Akselerasi halus; berhenti/putar balik lewat titik nol
void motorRamp() {
  static unsigned long lastRamp = 0;
  unsigned long now = millis();
  if (now - lastRamp < MOTOR_RAMP_INTERVAL_MS) return;
  lastRamp = now;

  if (currentPwm < targetPwm) {
    currentPwm = min(currentPwm + MOTOR_RAMP_STEP, targetPwm);
  } else if (currentPwm > targetPwm) {
    currentPwm = max(currentPwm - MOTOR_RAMP_STEP, targetPwm);
  }
  motorApply(currentPwm);
}

// ===================== SERVO =====================
void servoWriteUs(int us) {
  us = constrain(us, SERVO_MIN_US, SERVO_MAX_US);
  lastServoUs = us;
  uint32_t duty = (uint32_t)us * ((1UL << SERVO_PWM_BITS) - 1) / 20000UL;
  pwmWrite(SERVO_PIN, SERVO_PWM_CH, duty);
}

void servo2WriteUs(int us) {
  if (!SERVO2_ENABLE) return;
  us = constrain(us, SERVO_MIN_US, SERVO_MAX_US);
  lastServo2Us = us;
  uint32_t duty = (uint32_t)us * ((1UL << SERVO_PWM_BITS) - 1) / 20000UL;
  pwmWrite(SERVO2_PIN, SERVO2_PWM_CH, duty);
}

void servoCenter() {
  servoWriteUs(SERVO_US_CENTER);
  servo2WriteUs(SERVO2_US_CENTER);
}

// Pemetaan asimetris: stick 1000..1500 -> atLow..center, 1500..2000 -> center..atHigh
int mapSteer(int st, int atLow, int center, int atHigh) {
  if (st >= 1500) return map(st, 1500, 2000, center, atHigh);
  return map(st, 1000, 1500, atLow, center);
}

void controlServo(uint16_t steering) {
  int st = constrain((int)steering, 1000, 2000);

  // Servo 1 (SERVO_REVERSE hanya berlaku untuk servo 1)
  int st1 = SERVO_REVERSE ? 3000 - st : st;
  servoWriteUs(mapSteer(st1, SERVO_US_AT_1000, SERVO_US_CENTER, SERVO_US_AT_2000));

  // Servo 2
  servo2WriteUs(mapSteer(st, SERVO2_US_AT_1000, SERVO2_US_CENTER, SERVO2_US_AT_2000));
}

// ===================== FAILSAFE =====================
void enterFailsafe() {
  motorStopNow();
  servoCenter();
  armed = false;

  if (!failsafeActive) {
    failsafeActive = true;
    Serial.println();
    Serial.println("!!! FAILSAFE ACTIVE !!!");
  }
}

// ===================== SETUP =====================
void setup() {
  Serial.begin(115200);
  delay(500);

  Serial.println();
  Serial.println("================================");
  Serial.println("     RC BOAT RX (C3) + ESC");
  Serial.println("================================");

  // PWM ESC & servo, channel eksplisit agar timer tidak bentrok
  if (!pwmAttach(ESC_PIN, ESC_PWM_FREQ, ESC_PWM_BITS, ESC_PWM_CH)) {
    Serial.println("PWM ESC ERROR!");
  }
  if (!pwmAttach(SERVO_PIN, SERVO_PWM_FREQ, SERVO_PWM_BITS, SERVO_PWM_CH)) {
    Serial.println("PWM SERVO ERROR!");
  }
  if (SERVO2_ENABLE && !pwmAttach(SERVO2_PIN, SERVO_PWM_FREQ, SERVO_PWM_BITS, SERVO2_PWM_CH)) {
    Serial.println("PWM SERVO2 ERROR!");
  }
  motorStopNow();     // kirim sinyal netral ke ESC secepat mungkin (untuk arming)
  servoCenter();
  Serial.println("ESC & SERVO READY");

  // SPI + nRF24
  SPI.begin(SCK_PIN, MISO_PIN, MOSI_PIN, CSN_PIN);

  if (!radio.begin(&SPI) || !radio.isChipConnected()) {
    Serial.println("nRF24 ERROR! Cek wiring dan catu 3.3V (+ kapasitor).");
    while (true) {
      motorStopNow();
      delay(1000);
    }
  }
  Serial.println("nRF24 TERDETEKSI");

  radio.setPALevel(RF_PA_LEVEL);
  radio.setDataRate(RF_DATARATE);
  radio.setChannel(RF_CHANNEL);
  radio.setCRCLength(RF24_CRC_16);
  radio.setPayloadSize(sizeof(RCPacket));
  radio.openReadingPipe(1, address);
  radio.startListening();

  lastReceiveTime = millis();

  Serial.println("RX READY - menunggu TX...");
  Serial.println();
}

// ===================== LOOP =====================
void loop() {
  static unsigned long lastPrint = 0;
  unsigned long now = millis();

  // ---- Terima paket, ambil yang valid terbaru ----
  bool gotValid = false;
  RCPacket p;

  while (radio.available()) {
    radio.read(&p, sizeof(p));
    if (packetValid(p)) {
      latest = p;
      gotValid = true;
    } else {
      badPackets++;
    }
  }

  if (gotValid) {
    lastReceiveTime = now;

    if (failsafeActive) {
      failsafeActive = false;
      armed = false;
      Serial.println();
      Serial.println(">>> SIGNAL OK - geser throttle ke netral untuk ARM <<<");
    }

    // ARM: motor baru hidup setelah throttle pernah netral
    if (!armed && abs((int)latest.throttle - STICK_CENTER) <= STICK_DEADBAND) {
      armed = true;
      Serial.println(">>> ARMED <<<");
    }

    targetPwm = armed ? throttleToPwm(latest.throttle) : 0;
    controlServo(latest.steering);
  }

  // ---- Failsafe ----
  if (now - lastReceiveTime > FAILSAFE_TIMEOUT_MS) {
    enterFailsafe();
  } else {
    motorRamp();
  }

  // ---- Debug 5 Hz ----
  if (!failsafeActive && now - lastPrint >= 200) {
    lastPrint = now;
    Serial.printf("SEQ:%lu | THR:%u | STR:%u | SRV:%d | SRV2:%d | ESC:%d | PWM:%d | %s | BAD:%lu\n",
                  (unsigned long)latest.sequence, latest.throttle, latest.steering,
                  lastServoUs, lastServo2Us, lastEscUs, currentPwm,
                  armed ? "ARMED" : "SAFE", (unsigned long)badPackets);
  }
}
