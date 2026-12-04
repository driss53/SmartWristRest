// ============================================================================
// SMART WRIST-REST HMI — FIRMWARE ESP32 (SIMULASI CIRKIT & HARDWARE NYATA)
// Pinout: FSR Kiri = GPIO34, FSR Kanan = GPIO35
//         Motor/LED Kiri = GPIO23, Motor/LED Kanan = GPIO22
// ============================================================================

#define SIMULATION 1   // 1 = Simulasi Cirkit (dipercepat 30x), 0 = Hardware Nyata

const uint8_t PIN_FSR[2] = {34, 35}; // 0: Kiri, 1: Kanan
const uint8_t PIN_MOT[2] = {23, 22}; // 0: Motor/LED Kiri, 1: Motor/LED Kanan

const uint8_t  OVERSAMPLE = 16;
const uint32_t PWM_FREQ   = 5000;
const uint8_t  PWM_RES    = 8;       // 0 - 255
const uint32_t SAMPLE_MS  = 100;     // Kirim JSON tiap 100ms (10 Hz)

#if SIMULATION
const float    TIME_SCALE = 30.0f;   // 30x lebih cepat untuk testing/demo
const uint32_t MASSAGE_MS = 10000;   // Durasi pijat 10 detik di simulasi
#else
const float    TIME_SCALE = 1.0f;    // Waktu nyata (real-time)
const uint32_t MASSAGE_MS = 60000;   // Durasi pijat 60 detik di alat asli
#endif

// Laju akumulasi beban (Leaky Integrator) dalam % per detik
const float RATE_NORMAL   = (100.0f / 1800.0f) * TIME_SCALE; // 30 mnt -> 100% (1 mnt di sim)
const float RATE_OVERLOAD = (100.0f / 300.0f)  * TIME_SCALE; // 5 mnt  -> 100% (10 dtk di sim)
const float RATE_RECOVER  = (100.0f / 120.0f)  * TIME_SCALE; // 2 mnt istirahat -> pulih 100%

// Ambang batas tegangan sinyal (mV di atas titik nol/tare)
const float MV_ACTIVE   = 120.0f;    // Mulai terdeteksi tangan bertumpu
const float MV_OVERLOAD = 1600.0f;   // Tekanan berlebih (overload)
const float MV_MAX      = 3000.0f;   // Skala 100% tekanan

enum SystemState { ST_IDLE, ST_ACTIVE, ST_MASSAGE };
SystemState state = ST_IDLE;

float    tareMv[2]      = {0.0f, 0.0f};
float    strain[2]      = {0.0f, 0.0f}; // sl & sr (0.0 - 100.0%)
uint32_t lastTickMs     = 0;
uint32_t massageStartMs = 0;

// --- Abstraksi PWM (Kompatibel Simulasi, ESP32 Core v2, & Core v3) ---
void pwmBegin() {
  for (int h = 0; h < 2; h++) {
#if SIMULATION
    pinMode(PIN_MOT[h], OUTPUT);
    analogWrite(PIN_MOT[h], 0);
#elif ESP_ARDUINO_VERSION_MAJOR >= 3
    ledcAttach(PIN_MOT[h], PWM_FREQ, PWM_RES);
    ledcWrite(PIN_MOT[h], 0);
#else
    ledcSetup(h, PWM_FREQ, PWM_RES);
    ledcAttachPin(PIN_MOT[h], h);
    ledcWrite(h, 0);
#endif
  }
}

void pwmWrite(int h, uint8_t duty) {
#if SIMULATION
  analogWrite(PIN_MOT[h], duty);
#elif ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(PIN_MOT[h], duty);
#else
  ledcWrite(h, duty);
#endif
}

// --- Pembacaan ADC dengan Oversampling (mV) ---
float readMv(uint8_t pin) {
  uint32_t s = 0;
  for (uint8_t i = 0; i < OVERSAMPLE; i++) {
#if SIMULATION
    s += (uint32_t)(analogRead(pin) * 3300.0f / 4095.0f);
#else
    s += analogReadMilliVolts(pin);
#endif
  }
  return s / (float)OVERSAMPLE;
}

// --- Auto-Tare / Kalibrasi Titik Nol ---
void runTare() {
  for (int h = 0; h < 2; h++) {
    float sum = 0;
    for (int i = 0; i < 30; i++) {
      sum += readMv(PIN_FSR[h]);
      delay(5);
    }
    tareMv[h] = sum / 30.0f;
  }
}

void setup() {
  Serial.begin(115200);
  analogReadResolution(12);

  for (int h = 0; h < 2; h++) {
    pinMode(PIN_FSR[h], INPUT);
#if !SIMULATION
    analogSetPinAttenuation(PIN_FSR[h], ADC_11db);
#endif
  }

  pwmBegin();
  delay(300);
#if !SIMULATION
  runTare(); // Ambil offset awal busa saat boot (khusus hardware nyata)
#endif

  lastTickMs = millis();
  Serial.println("{\"info\":\"Smart Wrist-Rest Ready\"}");
}

void handleSerialCommand() {
  if (!Serial.available()) return;
  String cmd = Serial.readStringUntil('\n');
  cmd.trim();
  cmd.toUpperCase();

  if (cmd == "TARE") {
    runTare();
    strain[0] = 0.0f;
    strain[1] = 0.0f;
  } else if (cmd == "MASSAGE") {
    state = ST_MASSAGE;
    massageStartMs = millis();
  } else if (cmd == "STOP") {
    state = ST_IDLE;
    pwmWrite(0, 0);
    pwmWrite(1, 0);
  }
}

void loop() {
  handleSerialCommand();

  uint32_t now = millis();
  if (now - lastTickMs < SAMPLE_MS) return;

  float dt = (now - lastTickMs) / 1000.0f;
  lastTickMs = now;

  // 1. Baca tegangan bersih relatif terhadap tare (mV)
  float mv[2];
  int   pct[2];
  for (int h = 0; h < 2; h++) {
    mv[h] = readMv(PIN_FSR[h]) - tareMv[h];
    if (mv[h] < 0.0f) mv[h] = 0.0f;
    pct[h] = constrain((int)((mv[h] / MV_MAX) * 100.0f), 0, 100);
  }

  uint8_t currentPwm = 0;

  // 2. State Machine & Software Masking saat Terapi Pijat
  if (state == ST_MASSAGE) {
    uint32_t elapsed = now - massageStartMs;
    if (elapsed >= MASSAGE_MS) {
      // Selesai terapi pijat -> matikan motor & reset kelelahan
      pwmWrite(0, 0);
      pwmWrite(1, 0);
      strain[0] = 0.0f;
      strain[1] = 0.0f;
      state = ST_IDLE;
    } else {
      // Getaran ritmik bergantian/berdenyut (Software Masking aktif: strain ditahan)
      float phase = (elapsed % 1000) / 1000.0f; // Siklus 1 detik
      uint8_t dutyL = (phase < 0.5f) ? 230 : 70;
      uint8_t dutyR = (phase >= 0.5f) ? 230 : 70;
      pwmWrite(0, dutyL);
      pwmWrite(1, dutyR);
      currentPwm = max(dutyL, dutyR);
    }
  } else {
    bool anyActive = false;
    for (int h = 0; h < 2; h++) {
      if (mv[h] >= MV_OVERLOAD) {
        strain[h] += RATE_OVERLOAD * dt;
        anyActive = true;
      } else if (mv[h] >= MV_ACTIVE) {
        strain[h] += RATE_NORMAL * dt;
        anyActive = true;
      } else {
        strain[h] -= RATE_RECOVER * dt;
      }
      strain[h] = constrain(strain[h], 0.0f, 100.0f);
    }

    if (strain[0] >= 100.0f || strain[1] >= 100.0f) {
      state = ST_MASSAGE;
      massageStartMs = now;
    } else {
      state = anyActive ? ST_ACTIVE : ST_IDLE;
    }
  }

  // 3. Output JSON Serial (10 Hz)
  const char* stStr = (state == ST_MASSAGE) ? "MASSAGE" : (state == ST_ACTIVE ? "ACTIVE" : "IDLE");
  Serial.print("{\"l\":");   Serial.print((int)mv[0]);
  Serial.print(",\"r\":");   Serial.print((int)mv[1]);
  Serial.print(",\"pl\":");  Serial.print(pct[0]);
  Serial.print(",\"pr\":");  Serial.print(pct[1]);
  Serial.print(",\"sl\":");  Serial.print(strain[0], 1);
  Serial.print(",\"sr\":");  Serial.print(strain[1], 1);
  Serial.print(",\"st\":\""); Serial.print(stStr);
  Serial.print("\",\"pwm\":"); Serial.print(currentPwm);
  Serial.println("}");
}
