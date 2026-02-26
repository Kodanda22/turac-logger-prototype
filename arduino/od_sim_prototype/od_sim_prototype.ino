#include <LiquidCrystal.h>
#include <Servo.h>

// ================= LCD SETUP =================

// LCD pin mapping for Mega (must match your wiring)
LiquidCrystal lcd(12, 11, 5, 4, 3, 2);

// ================= LED PINS ==================

const int LED_GREEN  = 22;
const int LED_YELLOW = 23;
const int LED_RED    = 24;

// ================= SERVO (PUMP) ==============

const int SERVO_PIN       = 8;
const int SERVO_OFF_ANGLE = 0;   // Pump OFF position
const int SERVO_ON_ANGLE  = 90;  // Pump ON position

Servo pumpServo;

// Pump hysteresis
bool  pumpOn               = false;
const float PUMP_ON_THRESHOLD  = 0.70;  // Turn ON at or above this
const float PUMP_OFF_THRESHOLD = 0.69;  // Turn OFF at or below this

// ================= OD LIMITS =================

float OD_MIN = 0.40;
float OD_MAX = 0.70;

// ================= TIMING ====================

unsigned long prevMillis        = 0;
const long interval             = 1000;  // 1 Hz

// For 1-minute averaging (optional)
float sumOD    = 0.0;
int   countOD  = 0;
float minuteAvg = 0.0;

// Real time sent from Python (HH:MM)
String lastMinuteTime = "--:--";

// ================= DEMO STATE MACHINE ========

enum State {
  NORMAL_1,       // 30 s   -> green
  WARNING_LOW,    // 5 s    -> yellow
  CRITICAL_LOW,   // 10 s   -> red (low)
  NORMAL_2,       // 30 s   -> green
  WARNING_HIGH,   // 5 s    -> yellow
  CRITICAL_HIGH,  // 10 s   -> red (high, pump ON)
  NORMAL_3        // 30 s   -> green, then repeat
};

State currentState = NORMAL_1;
unsigned long stateStartMillis = 0;

// ------------------ OD BY STATE --------------
float getODForState(State s) {
  switch (s) {
    case NORMAL_1:
    case NORMAL_2:
    case NORMAL_3:
      // Normal range ~0.45–0.55
      return 0.50 + (random(-5, 6) / 100.0);   // 0.45–0.55

    case WARNING_LOW:
      // Slightly below normal, near OD_MIN
      return 0.42 + (random(-2, 3) / 100.0);   // ~0.40–0.44

    case CRITICAL_LOW:
      // Clearly below OD_MIN
      return 0.35 + (random(-2, 3) / 100.0);   // ~0.33–0.37

    case WARNING_HIGH:
      // Slightly below upper limit
      return 0.68 + (random(-2, 3) / 100.0);   // ~0.66–0.70

    case CRITICAL_HIGH:
      // Clearly above OD_MAX
      return 0.75 + (random(-2, 3) / 100.0);   // ~0.73–0.77
  }
  return 0.50; // fallback
}

// ------------------ LED LOGIC ----------------
void updateLEDs(float od) {
  if (od < OD_MIN || od > OD_MAX) {
    // Critical region
    digitalWrite(LED_RED, HIGH);
    digitalWrite(LED_YELLOW, LOW);
    digitalWrite(LED_GREEN, LOW);
  }
  else if ((od >= OD_MIN && od <= (OD_MIN + 0.03)) ||   // near low limit
           (od <= OD_MAX && od >= (OD_MAX - 0.03))) {   // near high limit
    // Warning region
    digitalWrite(LED_RED, LOW);
    digitalWrite(LED_YELLOW, HIGH);
    digitalWrite(LED_GREEN, LOW);
  }
  else {
    // Normal region
    digitalWrite(LED_RED, LOW);
    digitalWrite(LED_YELLOW, LOW);
    digitalWrite(LED_GREEN, HIGH);
  }
}

// --------------- PUMP (SERVO) LOGIC ----------
// Hysteresis:
// - Once OD >= 0.70, pumpOn = true and stays true
// - Pump only turns OFF again when OD <= 0.69
void updatePump(float od) {
  if (!pumpOn && od >= PUMP_ON_THRESHOLD) {
    pumpOn = true;
  }
  else if (pumpOn && od <= PUMP_OFF_THRESHOLD) {
    pumpOn = false;
  }

  if (pumpOn) {
    pumpServo.write(SERVO_ON_ANGLE);
  } else {
    pumpServo.write(SERVO_OFF_ANGLE);
  }
}

// ================== SETUP ====================

void setup() {
  Serial.begin(115200);
  lcd.begin(16, 2);

  pinMode(LED_GREEN,  OUTPUT);
  pinMode(LED_YELLOW, OUTPUT);
  pinMode(LED_RED,    OUTPUT);

  pumpServo.attach(SERVO_PIN);
  pumpServo.write(SERVO_OFF_ANGLE); // start with pump OFF

  randomSeed(analogRead(A0));

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("TuRAC OD System");
  lcd.setCursor(0, 1);
  lcd.print("Mega + Servo Demo");
  delay(1500);
  lcd.clear();

  stateStartMillis = millis();
}

// ================== LOOP =====================

void loop() {
  unsigned long now = millis();

  // ---- Receive real time from Python (HH:MM) ----
  if (Serial.available()) {
    lastMinuteTime = Serial.readStringUntil('\n');
    lastMinuteTime.trim();
  }

  // ---- 1 Hz OD update ----
  if (now - prevMillis >= interval) {
    prevMillis = now;

    // 1) Get OD based on current demo state
    float od = getODForState(currentState);

    // 2) Send OD to Python (for logging)
    Serial.println(od, 3);

    // 3) Update 1-minute average
    sumOD   += od;
    countOD += 1;
    if (countOD >= 60) {
      minuteAvg = sumOD / countOD;
      sumOD     = 0.0;
      countOD   = 0;
    }

    // 4) Update LEDs + Pump (servo)
    updateLEDs(od);
    updatePump(od);

    // 5) LCD Update
    lcd.clear();

    // Line 1 → current OD
    lcd.setCursor(0, 0);
    lcd.print("OD: ");
    lcd.print(od, 3);

    // Line 2 → Time + 1-min average
    lcd.setCursor(0, 1);
    lcd.print("OD > ");
    lcd.print(lastMinuteTime);
    lcd.print(" ");
    lcd.print(minuteAvg, 3);

    // 6) State transitions based on elapsed time

    unsigned long elapsedSec = (now - stateStartMillis) / 1000;

    switch (currentState) {
      case NORMAL_1:
        if (elapsedSec >= 30) {
          currentState = WARNING_LOW;
          stateStartMillis = now;
        }
        break;

      case WARNING_LOW:
        if (elapsedSec >= 5) {
          currentState = CRITICAL_LOW;
          stateStartMillis = now;
        }
        break;

      case CRITICAL_LOW:
        if (elapsedSec >= 10) {
          currentState = NORMAL_2;
          stateStartMillis = now;
        }
        break;

      case NORMAL_2:
        if (elapsedSec >= 30) {
          currentState = WARNING_HIGH;
          stateStartMillis = now;
        }
        break;

      case WARNING_HIGH:
        if (elapsedSec >= 5) {
          currentState = CRITICAL_HIGH;
          stateStartMillis = now;
        }
        break;

      case CRITICAL_HIGH:
        if (elapsedSec >= 10) {
          currentState = NORMAL_3;
          stateStartMillis = now;
        }
        break;

      case NORMAL_3:
        if (elapsedSec >= 30) {
          currentState = NORMAL_1;   // restart full cycle
          stateStartMillis = now;
        }
        break;
    }
  }
}