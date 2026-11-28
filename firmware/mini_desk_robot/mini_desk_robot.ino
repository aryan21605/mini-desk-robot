#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SH110X.h>
#include <Adafruit_VL53L0X.h>
#include <math.h>

const int BAT_ADC_PIN = 0;
const int PAN_PIN     = 3;
const int TILT_PIN    = 4;
const int I2C_SDA_PIN = 5;
const int I2C_SCL_PIN = 6;
const int TOUCH_PIN   = 7;

const int TOUCH_ACTIVE_LEVEL = HIGH;

const int PAN_CENTER       = 90;
const int PAN_MIN          = 66;
const int PAN_MAX          = 114;

const int TILT_CENTER      = 90;
const int TILT_MIN         = 60;
const int TILT_MAX         = 110;
const int TILT_LOOK_UP     = 68;
const int TILT_HIGH_UP     = 62;
const int TILT_WINK_ANGLE  = 78;
const int TILT_YAWN_UP     = 76;
const int TILT_SAD_VISIBLE = 84;
const int TILT_ANGRY_DOWN  = 102;
const int TILT_SAD_DOWN    = 104;

const uint16_t CLOSE_REACT_MM         = 90;
const uint16_t NORMAL_DETECT_MAX_MM   = 1000;
const uint16_t SEARCH_DETECT_MAX_MM   = 1500;
const unsigned long HOLD_ON_HAND_MS   = 3000;
const unsigned long PERSON_LOCK_MS    = 3500;
const unsigned long TOUCH_COOLDOWN_MS = 3500;
const unsigned long HOLD_CLAP_MS      = 3000;
const unsigned long HOLD_BDAY_MS      = 6000;
const unsigned long HOLD_LUMOS_MS     = 2000;
const unsigned long SPELL_DURATION_MS = 10000;
const unsigned long HP_CARD_MS        = 2600;
const unsigned long HP_TITLES_MS      = 20800;
const unsigned long BDAY_BANNER_MS    = 5000;
const unsigned long BDAY_BLOW_CYCLE   = 1400;
const unsigned long MODE_SWITCH_MS    = 1600;

const unsigned long SAD_AFTER_MS       = 30000;
const unsigned long SAD_VISIBLE_MS     = 16000;
const unsigned long SAD_DOWN_MS        = 8000;
const unsigned long YAWN_DURATION_MS   = 2800;

const unsigned long TRACK_LOST_DEBOUNCE_MS = 450;
const unsigned long LOCAL_TRACK_DWELL_MS   = 420;

const float DIVIDER_RATIO              = 2.025;
const float LOW_BAT_VOLTS              = 3.55;

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
Adafruit_SH1106G display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);
Adafruit_VL53L0X lox = Adafruit_VL53L0X();
bool hasVL53 = false;
bool isLaserActive = false;
int liveDistanceCm = -1;
uint16_t liveDistanceMm = 0;

enum Expression {
  EXPR_NORMAL,
  EXPR_BLINK,
  EXPR_SUSPICIOUS,
  EXPR_SAD_VISIBLE,
  EXPR_SAD_DOWN,
  EXPR_YAWN,
  EXPR_ANGRY,
  EXPR_CLOSE_REACTION,
  EXPR_HAPPY,
  EXPR_WINK,
  EXPR_HEART,
  EXPR_CLAPPING,
  EXPR_BDAY_BANNER,
  EXPR_BDAY_FACE,
  EXPR_LEVIOSA,
  EXPR_LUMOS,
  EXPR_HP_TITLES,
  EXPR_MODE_SWITCH,
  EXPR_SLEEP
};

bool puppyMode = false;
Expression currentExpr = EXPR_NORMAL;
unsigned long exprStartTime = 0;
unsigned long exprEndTime = 0;
unsigned long lastTouchTime = 0;
unsigned long lastActivityTime = 0;
unsigned long nextBlinkTime = 3500;
unsigned long nextIdleMoveTime = 2400;
unsigned long lastSleepOledDraw = 0;
unsigned long proximityCooldownUntil = 0;
unsigned long personLockUntil = 0;
int searchStep = 0;
int nodStep = 0;
bool doubleBlinkPending = false;
bool isPowerSaveSleep = false;

const int FULL_SCAN_STEPS = 8;
const int scanPan[FULL_SCAN_STEPS]  = { PAN_MIN, 78, PAN_CENTER, 102, PAN_MAX, 102, PAN_CENTER, 78 };
const int scanTilt[FULL_SCAN_STEPS] = { 76,      86, 74,         86,  76,      88,  84,         88 };

bool wasPersonLocked = false;
bool fullRoomScanDone = false;
int scanStepsCompleted = 0;
int scanDir = 1;
unsigned long sleepTimerStart = 0;

int lastRadarPan = PAN_CENTER;
int lastRadarTilt = TILT_LOOK_UP;
uint16_t lastRadarDistMm = 0;
int lastTrackDir = 1;
unsigned long lastGoodRadarTime = 0;

bool localTrackingSearch = false;
int localSearchStep = 0;
int localSearchTargets[4];
int localSearchCount = 0;
bool localSearchStepIssued = false;
unsigned long localSearchArrivedTime = 0;

int lastActivePan = PAN_CENTER;
int lastActiveTilt = TILT_CENTER;
int gestureSavedPan = PAN_CENTER;
int gestureSavedTilt = TILT_CENTER;
bool hasGestureSavedPose = false;

enum ActiveMotor {
  MOTOR_NONE,
  MOTOR_PAN,
  MOTOR_TILT
};

ActiveMotor activeMotor = MOTOR_NONE;
float currentPan = PAN_CENTER;
float currentTilt = TILT_CENTER;
int targetPan = PAN_CENTER;
int targetTilt = TILT_CENTER;
unsigned long lastServoStepTime = 0;
unsigned long motorCooldownUntil = 0;
unsigned long lastMotorStopTime = 0;

float batteryVolts = 4.07;
int batteryPct = 88;
bool batteryInitialized = false;
bool isLowBattery = false;
int lowBatStreak = 0;
unsigned long lastBatReadTime = 0;
unsigned long lastPctStepTime = 0;

bool stableTouch = false;
bool rawTouchLast = false;
unsigned long rawChangeTime = 0;
unsigned long touchDownTime = 0;
unsigned long lastTapReleaseTime = 0;
int tapCount = 0;
bool hold3sTriggered = false;
bool hold6sTriggered = false;
bool holdLumosTriggered = false;

int secretStage = 0;
unsigned long secretLastRelease = 0;
bool secretHoldArmed = false;

bool isPersonLocked(unsigned long now) {
  return (now < personLockUntil);
}

int clampPanSafe(int p) {
  return constrain(p, PAN_MIN, PAN_MAX);
}

int clampTiltSafe(int t) {
  return constrain(t, TILT_MIN, TILT_MAX);
}

void captureGestureSavedPose() {
  if (!hasGestureSavedPose) {
    gestureSavedPan  = clampPanSafe(lastActivePan);
    gestureSavedTilt = clampTiltSafe(lastActiveTilt);
    hasGestureSavedPose = true;
  }
}

void startLocalTrackingSweep() {
  int offsets[4] = {
    14 * lastTrackDir,
    -14 * lastTrackDir,
    28 * lastTrackDir,
    -28 * lastTrackDir
  };

  localSearchCount = 0;
  for (int i = 0; i < 4; i++) {
    int cand = clampPanSafe(lastRadarPan + offsets[i]);
    if (abs(cand - lastRadarPan) < 4) continue;

    bool duplicate = false;
    for (int j = 0; j < localSearchCount; j++) {
      if (abs(cand - localSearchTargets[j]) < 4) {
        duplicate = true;
        break;
      }
    }
    if (!duplicate) {
      localSearchTargets[localSearchCount++] = cand;
    }
  }

  if (localSearchCount > 0) {
    localTrackingSearch = true;
    localSearchStep = 0;
    localSearchStepIssued = false;
    localSearchArrivedTime = 0;
  }
}

void beginRoomSearchFromLastRadar(unsigned long now) {
  int bestIdx = 0;
  int bestDiff = 999;
  for (int i = 0; i < FULL_SCAN_STEPS; i++) {
    int diff = abs(scanPan[i] - lastRadarPan);
    if (diff < bestDiff) {
      bestDiff = diff;
      bestIdx = i;
    }
  }

  searchStep = bestIdx;
  scanDir = (lastTrackDir >= 0) ? 1 : -1;
  wasPersonLocked = false;
  localTrackingSearch = false;
  personLockUntil = 0;
  fullRoomScanDone = false;
  scanStepsCompleted = 0;
  nextIdleMoveTime = now + 450;
}

void writeServoNative(int pin, int channel, int angle) {
  angle = constrain(angle, 0, 180);
  int pulseUs = map(angle, 0, 180, 500, 2400);
  uint32_t duty = (uint32_t)(((uint64_t)pulseUs * 16384ULL) / 20000ULL);
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(pin, duty);
#else
  ledcWrite(channel, duty);
#endif
}

void releaseServoNative(int pin, int channel) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(pin, 0);
#else
  ledcWrite(channel, 0);
#endif
}

void updateServos() {
  unsigned long now = millis();
  if (now - lastServoStepTime < 22) return;
  lastServoStepTime = now;

  if (isLowBattery) {
    releaseServoNative(PAN_PIN, 0);
    releaseServoNative(TILT_PIN, 1);
    activeMotor = MOTOR_NONE;
    return;
  }

  if (now < motorCooldownUntil) return;

  int goalPan  = clampPanSafe(targetPan);
  int goalTilt = clampTiltSafe(targetTilt);
  bool panNeedsMove  = (fabs((float)goalPan - currentPan) > 0.6f);
  bool tiltNeedsMove = (fabs((float)goalTilt - currentTilt) > 0.6f);

  if (activeMotor == MOTOR_NONE) {
    if (panNeedsMove) {
      activeMotor = MOTOR_PAN;
    } else if (tiltNeedsMove) {
      activeMotor = MOTOR_TILT;
    }
  }

  if (activeMotor == MOTOR_PAN) {
    if (panNeedsMove) {
      currentPan += (goalPan > currentPan) ? 1.5f : -1.5f;
      writeServoNative(PAN_PIN, 0, (int)round(currentPan));
    } else {
      currentPan = goalPan;
      writeServoNative(PAN_PIN, 0, goalPan);
      releaseServoNative(PAN_PIN, 0);
      activeMotor = MOTOR_NONE;
      lastMotorStopTime = now;
      motorCooldownUntil = now + 120;
    }
  } else if (activeMotor == MOTOR_TILT) {
    if (tiltNeedsMove) {
      currentTilt += (goalTilt > currentTilt) ? 1.5f : -1.5f;
      writeServoNative(TILT_PIN, 1, (int)round(currentTilt));
    } else {
      currentTilt = goalTilt;
      writeServoNative(TILT_PIN, 1, goalTilt);
      releaseServoNative(TILT_PIN, 1);
      activeMotor = MOTOR_NONE;
      lastMotorStopTime = now;
      motorCooldownUntil = now + 120;
    }
  }
}

void updateGestureHeadPosture() {
  unsigned long now = millis();
  unsigned long elapsed = now - exprStartTime;

  switch (currentExpr) {
    case EXPR_HAPPY: {
      const int nodAngles[] = { 74, 84, 72, 82, 70 };
      int step = constrain((int)(elapsed / 420UL), 0, 4);
      targetTilt = clampTiltSafe(nodAngles[step]);
      break;
    }
    case EXPR_WINK: {
      targetTilt = clampTiltSafe(TILT_WINK_ANGLE);
      if (elapsed > 500UL && elapsed < 1600UL) {
        targetPan = clampPanSafe(gestureSavedPan + 5);
      } else {
        targetPan = clampPanSafe(gestureSavedPan);
      }
      break;
    }
    case EXPR_HEART: {
      targetTilt = clampTiltSafe(TILT_HIGH_UP);
      int sway = (int)round(sin(elapsed / 550.0) * 4.0);
      targetPan = clampPanSafe(gestureSavedPan + sway);
      break;
    }
    case EXPR_ANGRY: {
      targetTilt = clampTiltSafe(TILT_ANGRY_DOWN);
      int pounce = ((elapsed / 650UL) % 2 == 0) ? -4 : 4;
      targetPan = clampPanSafe(gestureSavedPan + pounce);
      break;
    }
    case EXPR_LEVIOSA: {
      targetTilt = clampTiltSafe(TILT_HIGH_UP - 1);
      int sweep = (int)round(cos(elapsed / 950.0) * 7.0);
      targetPan = clampPanSafe(PAN_CENTER + sweep);
      break;
    }
    case EXPR_LUMOS: {
      targetTilt = clampTiltSafe(TILT_HIGH_UP);
      int beamAim = (int)round(sin(elapsed / 1200.0) * 5.0);
      targetPan = clampPanSafe(PAN_CENTER + beamAim);
      break;
    }
    case EXPR_HP_TITLES: {
      targetTilt = clampTiltSafe(TILT_LOOK_UP - 2);
      int cardIdx = constrain((int)(elapsed / HP_CARD_MS), 0, 7);
      const int hpPanSteps[] = { 82, 86, 90, 94, 98, 94, 90, 86 };
      targetPan = clampPanSafe(hpPanSteps[cardIdx]);
      break;
    }
    case EXPR_CLAPPING: {
      targetTilt = clampTiltSafe(TILT_LOOK_UP - 4);
      break;
    }
    case EXPR_BDAY_BANNER:
    case EXPR_BDAY_FACE: {
      targetTilt = clampTiltSafe(TILT_LOOK_UP - 4);
      int bdayPan = (currentExpr == EXPR_BDAY_FACE) ? 95 : 86;
      targetPan = clampPanSafe(bdayPan);
      break;
    }
    case EXPR_MODE_SWITCH: {
      targetTilt = clampTiltSafe(TILT_LOOK_UP);
      break;
    }
    default:
      break;
  }
}

void disableLaser() {
  if (hasVL53 && isLaserActive) {
    lox.stopRangeContinuous();
    isLaserActive = false;
  }
  liveDistanceCm = -1;
  liveDistanceMm = 0;
  personLockUntil = 0;
}

void enableLaser() {
  if (hasVL53 && !isLaserActive) {
    lox.startRangeContinuous();
    isLaserActive = true;
  }
}

void enterPowerSaveSleep() {
  if (isPowerSaveSleep) return;
  isPowerSaveSleep = true;
  localTrackingSearch = false;
  currentExpr = EXPR_SLEEP;
  exprStartTime = millis();
  exprEndTime = 0;

  disableLaser();
  releaseServoNative(PAN_PIN, 0);
  releaseServoNative(TILT_PIN, 1);
  activeMotor = MOTOR_NONE;

  display.setContrast(1);
  lastSleepOledDraw = 0;
  setCpuFrequencyMhz(80);
}

void exitPowerSaveSleep() {
  if (!isPowerSaveSleep) return;
  isPowerSaveSleep = false;

  setCpuFrequencyMhz(160);
  display.setContrast(255);
  enableLaser();
}

int voltageToPercent18650(float v) {
  const float vTable[] = { 3.40, 3.55, 3.63, 3.69, 3.74, 3.79, 3.85, 3.92, 4.00, 4.10, 4.18 };
  const int   pTable[] = {    0,   10,   20,   30,   40,   50,   60,   70,   80,   92,  100 };
  const int   n = sizeof(vTable) / sizeof(vTable[0]);

  if (v <= vTable[0]) return 0;
  if (v >= vTable[n - 1]) return 100;

  for (int i = 0; i < n - 1; i++) {
    if (v >= vTable[i] && v <= vTable[i + 1]) {
      float frac = (v - vTable[i]) / (vTable[i + 1] - vTable[i]);
      return (int)round(pTable[i] + frac * (pTable[i + 1] - pTable[i]));
    }
  }
  return 88;
}

void updateBatteryReading(bool immediateInit) {
  for (int i = 0; i < 8; i++) {
    analogReadMilliVolts(BAT_ADC_PIN);
  }

  uint32_t sumMv = 0;
  for (int i = 0; i < 32; i++) {
    sumMv += analogReadMilliVolts(BAT_ADC_PIN);
  }
  float pinVolts = (sumMv / 32.0f) / 1000.0f;
  float measuredVolts = pinVolts * DIVIDER_RATIO;

  if (immediateInit) {
    batteryVolts = measuredVolts;
    batteryPct = voltageToPercent18650(batteryVolts);
    batteryInitialized = true;
    lastPctStepTime = millis();
  } else {
    batteryVolts = (batteryVolts * 0.85f) + (measuredVolts * 0.15f);
    int targetPct = voltageToPercent18650(batteryVolts);

    if (millis() - lastPctStepTime >= 5000) {
      if (targetPct < batteryPct) {
        batteryPct--;
        lastPctStepTime = millis();
      } else if (targetPct > batteryPct + 3) {
        batteryPct++;
        lastPctStepTime = millis();
      }
    }
  }

  if (batteryVolts <= LOW_BAT_VOLTS) {
    lowBatStreak++;
    if (lowBatStreak >= 3) {
      isLowBattery = true;
    }
  } else {
    lowBatStreak = 0;
    if (batteryVolts >= LOW_BAT_VOLTS + 0.08f) {
      isLowBattery = false;
    }
  }
}

void drawStatusOverlays() {
  display.setTextSize(1);
  display.setTextColor(SH110X_WHITE);

  display.setCursor(2, 2);
  if (isPowerSaveSleep) {
    display.print("SLP");
  } else if (!hasVL53) {
    display.print("ERR");
  } else if (!isLaserActive) {
    display.print("OFF");
  } else if (liveDistanceCm > 0) {
    display.print(liveDistanceCm);
    display.print("cm");
  } else {
    display.print("--cm");
  }

  if (puppyMode) {
    display.setCursor(35, 2);
    display.print("P");
  }

  if (stableTouch) {
    display.fillCircle(52, 6, 3, SH110X_WHITE);
    if (secretHoldArmed) {
      display.drawCircle(52, 6, 5, SH110X_WHITE);
    }
  }

  if (batteryInitialized) {
    int textX = (batteryPct == 100) ? 76 : (batteryPct >= 10) ? 82 : 88;
    display.setCursor(textX, 2);
    display.print(batteryPct);
    display.print("%");

    display.drawRect(104, 2, 20, 9, SH110X_WHITE);
    display.fillRect(124, 4, 2, 5, SH110X_WHITE);

    int fillW = map(batteryPct, 0, 100, 0, 16);
    if (fillW > 0) {
      display.fillRect(106, 4, fillW, 5, SH110X_WHITE);
    }
  }
}

void drawLowBatteryWarning() {
  display.clearDisplay();
  bool flashOn = ((millis() / 500) % 2) == 0;

  if (flashOn) {
    display.drawRect(0, 0, 128, 64, SH110X_WHITE);
    display.drawRect(46, 8, 32, 14, SH110X_WHITE);
    display.fillRect(78, 12, 3, 6, SH110X_WHITE);
    display.drawLine(48, 20, 75, 10, SH110X_WHITE);
  }

  display.setTextSize(1);
  display.setTextColor(SH110X_WHITE);
  display.setCursor(28, 28);
  display.print("LOW BATTERY!");

  display.setCursor(24, 42);
  display.print(batteryVolts, 2);
  display.print("V  (");
  display.print(batteryPct);
  display.print("% left)");

  display.setCursor(16, 53);
  display.print("Plug USB-C to charge");
  display.display();
}

void setExpression(Expression expr, unsigned long durationMs, int panGoal, int tiltGoal) {
  if (isPowerSaveSleep && expr != EXPR_SLEEP) {
    exitPowerSaveSleep();
  }
  currentExpr   = expr;
  exprStartTime = millis();
  exprEndTime   = (durationMs > 0) ? (exprStartTime + durationMs) : 0;
  targetPan     = clampPanSafe(panGoal);
  targetTilt    = clampTiltSafe(tiltGoal);
}

void drawHeart(int cx, int cy, int r) {
  display.fillCircle(cx - r / 2, cy - r / 4, r / 2 + 1, SH110X_WHITE);
  display.fillCircle(cx + r / 2, cy - r / 4, r / 2 + 1, SH110X_WHITE);
  display.fillTriangle(cx - r - 1, cy - r / 8, cx + r + 1, cy - r / 8, cx, cy + r + 2, SH110X_WHITE);
}

void drawPuppyEars(int leftX, int rightX, bool droopy) {
  int earY = droopy ? 23 : 18;
  int earH = droopy ? 25 : 23;
  display.fillRoundRect(leftX - 24, earY, 8, earH, 4, SH110X_WHITE);
  display.fillRoundRect(rightX + 16, earY, 8, earH, 4, SH110X_WHITE);
}

void drawPuppySnout(bool withTongue, bool fastWag) {
  display.fillTriangle(60, 41, 68, 41, 64, 45, SH110X_WHITE);
  display.drawLine(64, 45, 58, 49, SH110X_WHITE);
  display.drawLine(64, 45, 70, 49, SH110X_WHITE);

  if (withTongue) {
    int period = fastWag ? 130 : 220;
    int wag = ((millis() / period) % 2);
    display.fillRoundRect(61, 49, 6, 7 + wag, 3, SH110X_WHITE);
    display.drawLine(64, 50, 64, 54 + wag, SH110X_BLACK);
  }
}

void drawPuppyFace(int leftX, int rightX, bool excited) {
  drawPuppyEars(leftX, rightX, false);

  int eyeY = 30;
  display.fillCircle(leftX, eyeY, 12, SH110X_WHITE);
  display.fillCircle(leftX + 1, eyeY + 1, 6, SH110X_BLACK);
  display.fillCircle(leftX - 2, eyeY - 2, 2, SH110X_WHITE);

  display.fillCircle(rightX, eyeY, 12, SH110X_WHITE);
  display.fillCircle(rightX - 1, eyeY + 1, 6, SH110X_BLACK);
  display.fillCircle(rightX - 3, eyeY - 2, 2, SH110X_WHITE);

  drawPuppySnout(true, excited);

  if (excited) {
    int spark = (millis() / 220) % 2;
    drawHeart(14, 20 - spark * 2, 3);
    drawHeart(114, 22 - (1 - spark) * 2, 3);
  }
}

void drawRoboCloseSmile(int leftX, int rightX, int centerY) {
  int eyeY = centerY - 6;
  bool inCloseZone = (liveDistanceMm > 0 && liveDistanceMm < CLOSE_REACT_MM);

  if (inCloseZone && liveDistanceMm < 38) {
    display.fillRoundRect(leftX - 15, eyeY - 14, 30, 28, 8, SH110X_WHITE);
    display.fillCircle(leftX + 1, eyeY + 1, 6, SH110X_BLACK);
    display.fillCircle(leftX - 2, eyeY - 3, 2, SH110X_WHITE);

    display.fillRect(rightX - 14, eyeY - 2, 28, 5, SH110X_WHITE);

    display.fillCircle(64, 47, 11, SH110X_WHITE);
    display.fillCircle(64, 44, 9, SH110X_BLACK);
    display.fillRect(51, 33, 26, 14, SH110X_BLACK);
  } else if (inCloseZone && liveDistanceMm < 65) {
    int expand = map(constrain((int)liveDistanceMm, 38, 65), 38, 65, 4, 0);
    int halfW = 13 + expand;
    int halfH = 12 + expand;
    int boxW = halfW * 2;
    int boxH = halfH * 2;
    int rad = 6 + (expand / 2);

    display.fillRoundRect(leftX - halfW, eyeY - halfH, boxW, boxH, rad, SH110X_WHITE);
    display.fillCircle(leftX, eyeY + 1, 5 + (expand / 2), SH110X_BLACK);
    display.fillCircle(leftX - 2, eyeY - 2, 2, SH110X_WHITE);

    display.fillRoundRect(rightX - halfW, eyeY - halfH, boxW, boxH, rad, SH110X_WHITE);
    display.fillCircle(rightX, eyeY + 1, 5 + (expand / 2), SH110X_BLACK);
    display.fillCircle(rightX - 2, eyeY - 2, 2, SH110X_WHITE);

    display.fillCircle(64, 48, 11, SH110X_WHITE);
    display.fillCircle(64, 45, 9, SH110X_BLACK);
    display.fillRect(51, 34, 26, 14, SH110X_BLACK);
  } else {
    int sideShift = (int)round(sin((millis() - exprStartTime) / 320.0) * 6.0);

    display.fillRoundRect(leftX - 13, eyeY - 12, 26, 24, 6, SH110X_WHITE);
    display.fillRoundRect(leftX - 4 + sideShift, eyeY - 5, 8, 10, 3, SH110X_BLACK);
    display.fillCircle(leftX - 2 + sideShift, eyeY - 2, 1, SH110X_WHITE);

    display.fillRoundRect(rightX - 13, eyeY - 12, 26, 24, 6, SH110X_WHITE);
    display.fillRoundRect(rightX - 4 + sideShift, eyeY - 5, 8, 10, 3, SH110X_BLACK);
    display.fillCircle(rightX - 2 + sideShift, eyeY - 2, 1, SH110X_WHITE);

    display.fillCircle(64, 48, 10, SH110X_WHITE);
    display.fillCircle(64, 46, 9, SH110X_BLACK);
    display.fillRect(52, 35, 24, 14, SH110X_BLACK);
  }
}

void drawSadFace(int leftX, int rightX) {
  if (puppyMode) {
    drawPuppyEars(leftX, rightX, true);
  }

  int eyeY = puppyMode ? 31 : 36;
  display.fillRoundRect(leftX - 12, eyeY - 3, 24, 12, 4, SH110X_WHITE);
  display.fillTriangle(leftX - 13, eyeY - 5, leftX + 13, eyeY - 5, leftX - 13, eyeY + 4, SH110X_BLACK);
  display.drawLine(leftX - 12, eyeY + 2, leftX + 11, eyeY - 7, SH110X_WHITE);

  display.fillRoundRect(rightX - 12, eyeY - 3, 24, 12, 4, SH110X_WHITE);
  display.fillTriangle(rightX - 13, eyeY - 5, rightX + 13, eyeY - 5, rightX + 13, eyeY + 4, SH110X_BLACK);
  display.drawLine(rightX + 12, eyeY + 2, rightX - 11, eyeY - 7, SH110X_WHITE);

  if (puppyMode) {
    display.fillTriangle(60, 42, 68, 42, 64, 46, SH110X_WHITE);
    display.drawLine(57, 52, 64, 47, SH110X_WHITE);
    display.drawLine(64, 47, 71, 52, SH110X_WHITE);
  } else {
    display.drawLine(56, 56, 61, 52, SH110X_WHITE);
    display.drawLine(61, 52, 67, 52, SH110X_WHITE);
    display.drawLine(67, 52, 72, 56, SH110X_WHITE);
  }

  int tearDrop = ((millis() - exprStartTime) / 220) % 14;
  int ty = eyeY + 7 + tearDrop;
  display.fillCircle(leftX - 10, ty, 1, SH110X_WHITE);
  display.drawPixel(leftX - 10, ty - 2, SH110X_WHITE);
}

void drawAngryEyes(int leftX, int rightX, int centerY) {
  if (puppyMode) {
    drawPuppyEars(leftX, rightX, false);
    centerY -= 5;
  }

  display.fillRoundRect(leftX - 13, centerY - 10, 26, 21, 5, SH110X_WHITE);
  display.fillRoundRect(rightX - 13, centerY - 10, 26, 21, 5, SH110X_WHITE);

  display.fillTriangle(leftX - 14, centerY - 12, leftX + 14, centerY - 12, leftX + 14, centerY - 1, SH110X_BLACK);
  display.fillTriangle(rightX - 14, centerY - 12, rightX + 14, centerY - 12, rightX - 14, centerY - 1, SH110X_BLACK);

  display.drawLine(leftX - 13, centerY - 13, leftX + 13, centerY - 3, SH110X_WHITE);
  display.drawLine(rightX + 13, centerY - 13, rightX - 13, centerY - 3, SH110X_WHITE);

  if (puppyMode) {
    display.fillTriangle(60, 42, 68, 42, 64, 45, SH110X_WHITE);
    display.drawLine(54, 53, 59, 49, SH110X_WHITE);
    display.drawLine(59, 49, 64, 53, SH110X_WHITE);
    display.drawLine(64, 53, 69, 49, SH110X_WHITE);
    display.drawLine(69, 49, 74, 53, SH110X_WHITE);
  }

  int puffStep = ((millis() - exprStartTime) / 180) % 4;
  int py = centerY - 4 - (puffStep * 4);
  int pr = 1 + (puffStep / 2);
  display.drawCircle(14, py, pr, SH110X_WHITE);
  display.drawCircle(114, py - 2, pr, SH110X_WHITE);
}

void drawYawnFace(int leftX, int rightX, int centerY) {
  unsigned long elapsed = millis() - exprStartTime;
  if (puppyMode) {
    drawPuppyEars(leftX, rightX, true);
    centerY -= 5;
  }

  display.drawLine(leftX - 10, centerY - 8, leftX + 6, centerY - 3, SH110X_WHITE);
  display.drawLine(leftX + 6, centerY - 3, leftX - 10, centerY + 2, SH110X_WHITE);

  display.drawLine(rightX + 10, centerY - 8, rightX - 6, centerY - 3, SH110X_WHITE);
  display.drawLine(rightX - 6, centerY - 3, rightX + 10, centerY + 2, SH110X_WHITE);

  int mouthR = 2;
  if (elapsed < 700) {
    mouthR = map(elapsed, 0, 700, 2, 8);
  } else if (elapsed < 2100) {
    mouthR = 8;
  } else {
    mouthR = map(elapsed, 2100, YAWN_DURATION_MS, 8, 2);
  }
  mouthR = constrain(mouthR, 2, 8);
  display.fillCircle(64, centerY + 13, mouthR, SH110X_WHITE);
  if (mouthR > 4) {
    display.fillCircle(64, centerY + 13, mouthR - 2, SH110X_BLACK);
  }
}

void drawModeSwitchBanner() {
  display.drawRoundRect(14, 16, 100, 40, 5, SH110X_WHITE);
  display.setTextSize(1);
  display.setTextColor(SH110X_WHITE);

  if (puppyMode) {
    display.fillCircle(64, 32, 4, SH110X_WHITE);
    display.fillCircle(58, 26, 2, SH110X_WHITE);
    display.fillCircle(62, 24, 2, SH110X_WHITE);
    display.fillCircle(66, 24, 2, SH110X_WHITE);
    display.fillCircle(70, 26, 2, SH110X_WHITE);

    display.setCursor(34, 43);
    display.print("PUPPY MODE");
  } else {
    display.drawRoundRect(52, 22, 24, 14, 3, SH110X_WHITE);
    display.fillRect(56, 26, 5, 6, SH110X_WHITE);
    display.fillRect(67, 26, 5, 6, SH110X_WHITE);

    display.setCursor(37, 43);
    display.print("ROBO MODE");
  }
}

void drawClappingHands() {
  int phase = (millis() / 160) % 2;
  int offset = (phase == 0) ? 10 : 2;

  display.drawCircle(42, 24, 9, SH110X_WHITE);
  display.fillRect(30, 24, 24, 12, SH110X_BLACK);
  display.drawCircle(86, 24, 9, SH110X_WHITE);
  display.fillRect(74, 24, 24, 12, SH110X_BLACK);

  int lx = 54 - offset;
  display.fillRoundRect(lx - 10, 38, 12, 18, 4, SH110X_WHITE);
  display.fillRoundRect(lx - 4, 31, 6, 10, 2, SH110X_WHITE);

  int rx = 74 + offset;
  display.fillRoundRect(rx - 2, 38, 12, 18, 4, SH110X_WHITE);
  display.fillRoundRect(rx - 2, 31, 6, 10, 2, SH110X_WHITE);

  if (phase == 1) {
    display.drawLine(64, 26, 64, 31, SH110X_WHITE);
    display.drawLine(55, 29, 59, 33, SH110X_WHITE);
    display.drawLine(73, 29, 69, 33, SH110X_WHITE);
  }
}

void drawBalloon(int x, int y) {
  display.fillCircle(x, y, 5, SH110X_WHITE);
  display.fillTriangle(x - 2, y + 5, x + 2, y + 5, x, y + 7, SH110X_WHITE);
  display.drawLine(x, y + 7, x - 1, y + 11, SH110X_WHITE);
  display.drawLine(x - 1, y + 11, x + 1, y + 15, SH110X_WHITE);
}

void drawBirthdayBanner() {
  unsigned long elapsed = millis() - exprStartTime;

  display.drawRoundRect(23, 14, 82, 37, 4, SH110X_WHITE);
  display.setTextColor(SH110X_WHITE);

  display.setTextSize(2);
  display.setCursor(34, 17);
  display.print("HAPPY");

  display.setTextSize(1);
  display.setCursor(40, 33);
  display.print("BIRTHDAY");

  display.setCursor(39, 41);
  display.print("DHRITI");
  drawHeart(81, 44, 3);

  int riseOffset = (elapsed / 55) % 34;
  drawBalloon(11, 52 - riseOffset);
  drawBalloon(116, 44 - ((riseOffset + 16) % 34));

  display.fillTriangle(3, 62, 13, 55, 9, 63, SH110X_WHITE);
  display.fillTriangle(124, 62, 114, 55, 118, 63, SH110X_WHITE);

  int burstStep = (elapsed / 120) % 7;
  int d = burstStep * 3;

  display.fillCircle(15 + d, 52 - d, 1, SH110X_WHITE);
  display.fillCircle(18 + d, 56 - (d / 2), 1, SH110X_WHITE);
  display.drawLine(13 + d, 48 - d, 15 + d, 46 - d, SH110X_WHITE);
  display.drawPixel(21 + d, 50 - d, SH110X_WHITE);

  display.fillCircle(112 - d, 52 - d, 1, SH110X_WHITE);
  display.fillCircle(109 - d, 56 - (d / 2), 1, SH110X_WHITE);
  display.drawLine(114 - d, 48 - d, 112 - d, 46 - d, SH110X_WHITE);
  display.drawPixel(106 - d, 50 - d, SH110X_WHITE);

  if ((elapsed / 250) % 2 == 0) {
    display.drawPixel(35, 56, SH110X_WHITE);
    display.drawPixel(64, 58, SH110X_WHITE);
    display.drawPixel(92, 55, SH110X_WHITE);
  } else {
    display.fillCircle(45, 57, 1, SH110X_WHITE);
    display.fillCircle(82, 57, 1, SH110X_WHITE);
  }
}

void drawBirthdayFace() {
  unsigned long elapsed = millis() - exprStartTime;

  display.fillTriangle(64, 13, 47, 27, 81, 27, SH110X_WHITE);
  display.drawLine(55, 20, 62, 27, SH110X_BLACK);
  display.drawLine(60, 16, 71, 27, SH110X_BLACK);
  display.fillCircle(64, 12, 2, SH110X_WHITE);

  int leftEyeX = 40;
  int rightEyeX = 88;
  int eyeY = 39;

  display.fillCircle(leftEyeX, eyeY + 3, 11, SH110X_WHITE);
  display.fillCircle(leftEyeX, eyeY + 7, 10, SH110X_BLACK);
  display.fillRect(leftEyeX - 13, eyeY + 4, 26, 14, SH110X_BLACK);

  display.fillCircle(rightEyeX, eyeY + 3, 11, SH110X_WHITE);
  display.fillCircle(rightEyeX, eyeY + 7, 10, SH110X_BLACK);
  display.fillRect(rightEyeX - 13, eyeY + 4, 26, 14, SH110X_BLACK);

  unsigned long cyclePos = elapsed % BDAY_BLOW_CYCLE;
  float extendRatio = 0.0f;

  if (cyclePos < 300) {
    extendRatio = 0.0f;
  } else if (cyclePos < 500) {
    extendRatio = (cyclePos - 300) / 200.0f;
  } else if (cyclePos < 1150) {
    extendRatio = 1.0f;
  } else {
    extendRatio = 1.0f - ((cyclePos - 1150) / 250.0f);
  }
  extendRatio = constrain(extendRatio, 0.0f, 1.0f);

  int mouthX = 62;
  int mouthY = 55;
  display.fillRect(mouthX, mouthY - 1, 10, 4, SH110X_WHITE);

  int tubeLen = (int)(40 * extendRatio);
  int tipX = mouthX + 10 + tubeLen;

  if (tubeLen > 2) {
    display.drawRect(mouthX + 10, mouthY - 2, tubeLen, 5, SH110X_WHITE);
    for (int sx = mouthX + 14; sx < tipX - 2; sx += 6) {
      display.drawLine(sx, mouthY - 2, sx + 2, mouthY + 2, SH110X_WHITE);
    }
  }

  int coilRadius = (extendRatio > 0.85f) ? 2 : 4;
  display.fillCircle(tipX + 2, mouthY, coilRadius, SH110X_WHITE);
  if (coilRadius == 4) {
    display.drawCircle(tipX + 2, mouthY, 2, SH110X_BLACK);
  }

  if (extendRatio > 0.85f) {
    display.drawLine(tipX + 6, mouthY - 4, tipX + 10, mouthY - 6, SH110X_WHITE);
    display.drawLine(tipX + 7, mouthY,     tipX + 12, mouthY,     SH110X_WHITE);
    display.drawLine(tipX + 6, mouthY + 4, tipX + 10, mouthY + 6, SH110X_WHITE);
  }
}

void drawLeviosaSpell() {
  unsigned long elapsed = millis() - exprStartTime;

  display.setTextSize(1);
  display.setTextColor(SH110X_WHITE);
  display.setCursor(40, 13);
  display.print("LEVIOSA!");

  int flickY = (int)(sin(elapsed / 170.0) * 5.0);
  int tipX = 32;
  int tipY = 47 + flickY;
  display.drawLine(8, 61, tipX, tipY, SH110X_WHITE);
  display.drawLine(8, 62, tipX, tipY + 1, SH110X_WHITE);
  display.fillCircle(tipX, tipY, 2, SH110X_WHITE);

  int sp = (elapsed / 140) % 3;
  display.drawPixel(tipX + 4 + sp, tipY - 4 - sp, SH110X_WHITE);
  display.drawPixel(tipX + 6, tipY + 2 + sp, SH110X_WHITE);
  display.fillCircle(tipX + 2, tipY - 7, 1, SH110X_WHITE);

  int broomX = 124 - (int)(((elapsed % 2800) * 162UL) / 2800UL);
  int broomY = 31 + (int)(sin(elapsed / 230.0) * 4.0);

  display.drawLine(broomX, broomY, broomX + 23, broomY, SH110X_WHITE);
  display.drawLine(broomX, broomY + 1, broomX + 23, broomY + 1, SH110X_WHITE);

  display.fillRect(broomX + 23, broomY - 2, 3, 6, SH110X_WHITE);
  display.fillTriangle(broomX + 26, broomY - 2, broomX + 38, broomY - 6, broomX + 38, broomY + 7, SH110X_WHITE);
  display.drawLine(broomX + 30, broomY - 1, broomX + 38, broomY - 2, SH110X_BLACK);
  display.drawLine(broomX + 30, broomY + 2, broomX + 38, broomY + 3, SH110X_BLACK);

  display.fillCircle(broomX + 43, broomY - 2, 1, SH110X_WHITE);
  display.drawPixel(broomX + 48, broomY + 3, SH110X_WHITE);
  display.drawPixel(broomX + 52, broomY - 4, SH110X_WHITE);
}

void drawLumosSpell() {
  unsigned long elapsed = millis() - exprStartTime;

  display.setTextSize(1);
  display.setTextColor(SH110X_WHITE);
  display.setCursor(8, 18);
  display.print("LUMOS!");

  int tipX = 66;
  int tipY = 37;
  display.drawLine(14, 61, tipX - 5, tipY + 3, SH110X_WHITE);
  display.drawLine(15, 62, tipX - 4, tipY + 4, SH110X_WHITE);

  int pulse = (int)(sin(elapsed / 220.0) * 2.0);
  int orbR = 16 + pulse;

  display.drawCircle(tipX, tipY, orbR + 5, SH110X_WHITE);
  display.drawCircle(tipX, tipY, orbR + 2, SH110X_WHITE);
  display.fillCircle(tipX, tipY, orbR, SH110X_WHITE);

  int rayOuter = orbR + 9;
  int rayInner = orbR + 6;
  display.drawLine(tipX, tipY - rayInner, tipX, tipY - rayOuter, SH110X_WHITE);
  display.drawLine(tipX, tipY + rayInner, tipX, tipY + rayOuter, SH110X_WHITE);
  display.drawLine(tipX - rayInner, tipY, tipX - rayOuter, tipY, SH110X_WHITE);
  display.drawLine(tipX + rayInner, tipY, tipX + rayOuter, tipY, SH110X_WHITE);

  int diagIn  = (int)(rayInner * 0.71f);
  int diagOut = (int)(rayOuter * 0.71f);
  display.drawLine(tipX - diagIn, tipY - diagIn, tipX - diagOut, tipY - diagOut, SH110X_WHITE);
  display.drawLine(tipX + diagIn, tipY - diagIn, tipX + diagOut, tipY - diagOut, SH110X_WHITE);
  display.drawLine(tipX + diagIn, tipY + diagIn, tipX + diagOut, tipY + diagOut, SH110X_WHITE);
}

void drawHarryPotterLogo() {
  int y0 = 13;

  display.drawLine(9,  y0,     9,  y0 + 18, SH110X_WHITE);
  display.drawLine(10, y0,     10, y0 + 18, SH110X_WHITE);
  display.drawLine(15, y0 + 1, 15, y0 + 19, SH110X_WHITE);
  display.drawLine(16, y0 + 1, 16, y0 + 19, SH110X_WHITE);
  display.drawLine(8,  y0 + 10, 17, y0 + 8, SH110X_WHITE);
  display.drawLine(8,  y0,     11, y0,      SH110X_WHITE);
  display.drawLine(14, y0 + 1, 17, y0 + 1,  SH110X_WHITE);

  display.drawLine(20, y0 + 8,  24, y0 + 7,  SH110X_WHITE);
  display.drawLine(24, y0 + 7,  24, y0 + 17, SH110X_WHITE);
  display.drawLine(20, y0 + 12, 24, y0 + 11, SH110X_WHITE);
  display.drawLine(19, y0 + 12, 19, y0 + 16, SH110X_WHITE);
  display.drawLine(19, y0 + 16, 24, y0 + 16, SH110X_WHITE);

  display.drawLine(27, y0 + 7,  27, y0 + 17, SH110X_WHITE);
  display.drawLine(28, y0 + 7,  28, y0 + 17, SH110X_WHITE);
  display.drawLine(28, y0 + 9,  31, y0 + 7,  SH110X_WHITE);

  display.drawLine(33, y0 + 7,  33, y0 + 17, SH110X_WHITE);
  display.drawLine(34, y0 + 7,  34, y0 + 17, SH110X_WHITE);
  display.drawLine(34, y0 + 9,  37, y0 + 7,  SH110X_WHITE);

  display.drawLine(39, y0 + 7,  42, y0 + 14, SH110X_WHITE);
  display.drawLine(45, y0 + 7,  41, y0 + 21, SH110X_WHITE);
  display.drawLine(41, y0 + 21, 39, y0 + 23, SH110X_WHITE);

  display.drawLine(57, y0,      57, y0 + 12, SH110X_WHITE);
  display.drawLine(58, y0,      58, y0 + 12, SH110X_WHITE);
  display.drawLine(57, y0 + 12, 55, y0 + 16, SH110X_WHITE);
  display.drawLine(55, y0 + 16, 59, y0 + 15, SH110X_WHITE);
  display.drawLine(59, y0 + 15, 56, y0 + 24, SH110X_WHITE);
  display.drawLine(56, y0,      63, y0 + 1,  SH110X_WHITE);
  display.drawLine(63, y0 + 1,  64, y0 + 7,  SH110X_WHITE);
  display.drawLine(64, y0 + 7,  58, y0 + 10, SH110X_WHITE);

  display.drawRect(67, y0 + 8, 6, 9, SH110X_WHITE);
  display.drawPixel(67, y0 + 8, SH110X_BLACK);
  display.drawPixel(72, y0 + 16, SH110X_BLACK);

  display.drawLine(77, y0 + 2,  77, y0 + 17, SH110X_WHITE);
  display.drawLine(78, y0 + 2,  78, y0 + 17, SH110X_WHITE);
  display.drawLine(75, y0 + 7,  81, y0 + 6,  SH110X_WHITE);

  display.drawLine(85, y0 + 2,  85, y0 + 17, SH110X_WHITE);
  display.drawLine(86, y0 + 2,  86, y0 + 17, SH110X_WHITE);
  display.drawLine(83, y0 + 7,  89, y0 + 6,  SH110X_WHITE);

  display.drawRect(91, y0 + 8, 6, 9, SH110X_WHITE);
  display.drawLine(91, y0 + 12, 96, y0 + 12, SH110X_WHITE);
  display.drawPixel(96, y0 + 14, SH110X_BLACK);

  display.drawLine(99,  y0 + 7,  99,  y0 + 17, SH110X_WHITE);
  display.drawLine(100, y0 + 7,  100, y0 + 17, SH110X_WHITE);
  display.drawLine(100, y0 + 9,  104, y0 + 7,  SH110X_WHITE);
}

int drawSerifChar(int x, int y, char c) {
  switch (c) {
    case 'A':
      display.drawLine(x + 2, y, x, y + 6, SH110X_WHITE);
      display.drawLine(x + 2, y, x + 4, y + 6, SH110X_WHITE);
      display.drawLine(x + 1, y + 4, x + 3, y + 4, SH110X_WHITE);
      display.drawPixel(x, y + 6, SH110X_WHITE);
      display.drawPixel(x + 4, y + 6, SH110X_WHITE);
      return 6;
    case 'B':
      display.drawLine(x + 1, y, x + 1, y + 6, SH110X_WHITE);
      display.drawLine(x, y, x + 3, y, SH110X_WHITE);
      display.drawLine(x + 1, y + 3, x + 3, y + 3, SH110X_WHITE);
      display.drawLine(x, y + 6, x + 3, y + 6, SH110X_WHITE);
      display.drawLine(x + 4, y + 1, x + 4, y + 2, SH110X_WHITE);
      display.drawLine(x + 4, y + 4, x + 4, y + 5, SH110X_WHITE);
      return 6;
    case 'C':
      display.drawLine(x + 1, y, x + 4, y, SH110X_WHITE);
      display.drawLine(x, y + 1, x, y + 5, SH110X_WHITE);
      display.drawLine(x + 1, y + 6, x + 4, y + 6, SH110X_WHITE);
      display.drawPixel(x + 4, y + 1, SH110X_WHITE);
      display.drawPixel(x + 4, y + 5, SH110X_WHITE);
      return 6;
    case 'D':
      display.drawLine(x + 1, y, x + 1, y + 6, SH110X_WHITE);
      display.drawLine(x, y, x + 3, y, SH110X_WHITE);
      display.drawLine(x, y + 6, x + 3, y + 6, SH110X_WHITE);
      display.drawLine(x + 4, y + 1, x + 4, y + 5, SH110X_WHITE);
      return 6;
    case 'E':
      display.drawLine(x + 1, y, x + 1, y + 6, SH110X_WHITE);
      display.drawLine(x, y, x + 4, y, SH110X_WHITE);
      display.drawLine(x + 1, y + 3, x + 3, y + 3, SH110X_WHITE);
      display.drawLine(x, y + 6, x + 4, y + 6, SH110X_WHITE);
      return 6;
    case 'F':
      display.drawLine(x + 1, y, x + 1, y + 6, SH110X_WHITE);
      display.drawLine(x, y, x + 4, y, SH110X_WHITE);
      display.drawLine(x + 1, y + 3, x + 3, y + 3, SH110X_WHITE);
      display.drawLine(x, y + 6, x + 2, y + 6, SH110X_WHITE);
      return 6;
    case 'G':
      display.drawLine(x + 1, y, x + 4, y, SH110X_WHITE);
      display.drawLine(x, y + 1, x, y + 5, SH110X_WHITE);
      display.drawLine(x + 1, y + 6, x + 4, y + 6, SH110X_WHITE);
      display.drawLine(x + 4, y + 3, x + 4, y + 6, SH110X_WHITE);
      display.drawLine(x + 2, y + 3, x + 4, y + 3, SH110X_WHITE);
      return 6;
    case 'H':
      display.drawLine(x + 1, y, x + 1, y + 6, SH110X_WHITE);
      display.drawLine(x + 3, y, x + 3, y + 6, SH110X_WHITE);
      display.drawLine(x + 1, y + 3, x + 3, y + 3, SH110X_WHITE);
      display.drawPixel(x, y, SH110X_WHITE);
      display.drawPixel(x + 4, y, SH110X_WHITE);
      display.drawPixel(x, y + 6, SH110X_WHITE);
      display.drawPixel(x + 4, y + 6, SH110X_WHITE);
      return 6;
    case 'I':
      display.drawLine(x + 1, y, x + 1, y + 6, SH110X_WHITE);
      display.drawLine(x, y, x + 2, y, SH110X_WHITE);
      display.drawLine(x, y + 6, x + 2, y + 6, SH110X_WHITE);
      return 4;
    case 'K':
      display.drawLine(x + 1, y, x + 1, y + 6, SH110X_WHITE);
      display.drawLine(x, y, x + 2, y, SH110X_WHITE);
      display.drawLine(x, y + 6, x + 2, y + 6, SH110X_WHITE);
      display.drawLine(x + 4, y, x + 1, y + 3, SH110X_WHITE);
      display.drawLine(x + 1, y + 3, x + 4, y + 6, SH110X_WHITE);
      return 6;
    case 'L':
      display.drawLine(x + 1, y, x + 1, y + 6, SH110X_WHITE);
      display.drawLine(x, y, x + 2, y, SH110X_WHITE);
      display.drawLine(x, y + 6, x + 4, y + 6, SH110X_WHITE);
      display.drawPixel(x + 4, y + 5, SH110X_WHITE);
      return 6;
    case 'M':
      display.drawLine(x, y, x, y + 6, SH110X_WHITE);
      display.drawLine(x + 4, y, x + 4, y + 6, SH110X_WHITE);
      display.drawLine(x, y, x + 2, y + 3, SH110X_WHITE);
      display.drawLine(x + 4, y, x + 2, y + 3, SH110X_WHITE);
      return 6;
    case 'N':
      display.drawLine(x + 1, y, x + 1, y + 6, SH110X_WHITE);
      display.drawLine(x + 4, y, x + 4, y + 6, SH110X_WHITE);
      display.drawLine(x + 1, y, x + 4, y + 6, SH110X_WHITE);
      display.drawPixel(x, y, SH110X_WHITE);
      display.drawPixel(x, y + 6, SH110X_WHITE);
      return 6;
    case 'O':
      display.drawLine(x + 1, y, x + 3, y, SH110X_WHITE);
      display.drawLine(x + 1, y + 6, x + 3, y + 6, SH110X_WHITE);
      display.drawLine(x, y + 1, x, y + 5, SH110X_WHITE);
      display.drawLine(x + 4, y + 1, x + 4, y + 5, SH110X_WHITE);
      return 6;
    case 'P':
      display.drawLine(x + 1, y, x + 1, y + 6, SH110X_WHITE);
      display.drawLine(x, y, x + 3, y, SH110X_WHITE);
      display.drawLine(x + 1, y + 3, x + 3, y + 3, SH110X_WHITE);
      display.drawLine(x + 4, y + 1, x + 4, y + 2, SH110X_WHITE);
      display.drawLine(x, y + 6, x + 2, y + 6, SH110X_WHITE);
      return 6;
    case 'R':
      display.drawLine(x + 1, y, x + 1, y + 6, SH110X_WHITE);
      display.drawLine(x, y, x + 3, y, SH110X_WHITE);
      display.drawLine(x + 1, y + 3, x + 3, y + 3, SH110X_WHITE);
      display.drawLine(x + 4, y + 1, x + 4, y + 2, SH110X_WHITE);
      display.drawLine(x + 2, y + 3, x + 4, y + 6, SH110X_WHITE);
      display.drawLine(x, y + 6, x + 2, y + 6, SH110X_WHITE);
      return 6;
    case 'S':
      display.drawLine(x + 1, y, x + 4, y, SH110X_WHITE);
      display.drawLine(x, y + 1, x, y + 2, SH110X_WHITE);
      display.drawLine(x + 1, y + 3, x + 3, y + 3, SH110X_WHITE);
      display.drawLine(x + 4, y + 4, x + 4, y + 5, SH110X_WHITE);
      display.drawLine(x, y + 6, x + 3, y + 6, SH110X_WHITE);
      return 6;
    case 'T':
      display.drawLine(x + 2, y, x + 2, y + 6, SH110X_WHITE);
      display.drawLine(x, y, x + 4, y, SH110X_WHITE);
      display.drawPixel(x, y + 1, SH110X_WHITE);
      display.drawPixel(x + 4, y + 1, SH110X_WHITE);
      display.drawLine(x + 1, y + 6, x + 3, y + 6, SH110X_WHITE);
      return 6;
    case 'U':
      display.drawLine(x + 1, y, x + 1, y + 5, SH110X_WHITE);
      display.drawLine(x + 4, y, x + 4, y + 5, SH110X_WHITE);
      display.drawLine(x + 2, y + 6, x + 3, y + 6, SH110X_WHITE);
      display.drawPixel(x, y, SH110X_WHITE);
      return 6;
    case 'W':
      display.drawLine(x, y, x + 1, y + 6, SH110X_WHITE);
      display.drawLine(x + 4, y, x + 3, y + 6, SH110X_WHITE);
      display.drawLine(x + 1, y + 6, x + 2, y + 3, SH110X_WHITE);
      display.drawLine(x + 3, y + 6, x + 2, y + 3, SH110X_WHITE);
      return 6;
    case 'X':
      display.drawLine(x, y, x + 4, y + 6, SH110X_WHITE);
      display.drawLine(x + 4, y, x, y + 6, SH110X_WHITE);
      return 6;
    case 'Y':
      display.drawLine(x, y, x + 2, y + 3, SH110X_WHITE);
      display.drawLine(x + 4, y, x + 2, y + 3, SH110X_WHITE);
      display.drawLine(x + 2, y + 3, x + 2, y + 6, SH110X_WHITE);
      display.drawLine(x + 1, y + 6, x + 3, y + 6, SH110X_WHITE);
      return 6;
    case 'Z':
      display.drawLine(x, y, x + 4, y, SH110X_WHITE);
      display.drawLine(x + 4, y, x, y + 6, SH110X_WHITE);
      display.drawLine(x, y + 6, x + 4, y + 6, SH110X_WHITE);
      return 6;
    case '\'':
      display.drawLine(x + 1, y, x, y + 2, SH110X_WHITE);
      return 3;
    case '-':
      display.drawLine(x, y + 3, x + 2, y + 3, SH110X_WHITE);
      return 4;
    case '1':
      display.drawLine(x + 1, y, x + 1, y + 6, SH110X_WHITE);
      display.drawPixel(x, y + 1, SH110X_WHITE);
      display.drawLine(x, y + 6, x + 2, y + 6, SH110X_WHITE);
      return 4;
    case '2':
      display.drawLine(x, y, x + 3, y, SH110X_WHITE);
      display.drawLine(x + 3, y, x + 3, y + 3, SH110X_WHITE);
      display.drawLine(x, y + 3, x + 3, y + 3, SH110X_WHITE);
      display.drawLine(x, y + 3, x, y + 6, SH110X_WHITE);
      display.drawLine(x, y + 6, x + 3, y + 6, SH110X_WHITE);
      return 5;
    default:
      return 4;
  }
}

void drawMovieSerifText(int x, int y, const char* str) {
  int cx = x;
  for (int i = 0; str[i] != '\0'; i++) {
    cx += drawSerifChar(cx, y, str[i]);
  }
}

void drawHarryPotterEmblem(int idx, unsigned long elapsed) {
  int cx = 25;
  int cy = 46;
  int phase = (elapsed / 220) % 2;

  switch (idx) {
    case 0: {
      display.drawTriangle(cx, cy - 8, cx - 7, cy, cx + 7, cy, SH110X_WHITE);
      display.drawTriangle(cx, cy + 8, cx - 7, cy, cx + 7, cy, SH110X_WHITE);
      display.drawLine(cx - 4, cy, cx + 4, cy, SH110X_WHITE);
      display.drawLine(cx, cy - 5, cx, cy + 5, SH110X_WHITE);
      if (phase == 0) {
        display.drawPixel(cx - 10, cy - 5, SH110X_WHITE);
        display.drawPixel(cx + 10, cy + 5, SH110X_WHITE);
      } else {
        display.drawPixel(cx + 10, cy - 5, SH110X_WHITE);
        display.drawPixel(cx - 10, cy + 5, SH110X_WHITE);
      }
      break;
    }
    case 1: {
      display.drawCircle(cx - 2, cy - 5, 3, SH110X_WHITE);
      display.drawLine(cx + 1, cy - 5, cx + 6, cy - 5, SH110X_WHITE);
      if (phase == 0) {
        display.drawLine(cx + 6, cy - 5, cx + 9, cy - 7, SH110X_WHITE);
        display.drawLine(cx + 6, cy - 5, cx + 9, cy - 3, SH110X_WHITE);
      }
      display.drawLine(cx - 4, cy - 2, cx - 7, cy + 2, SH110X_WHITE);
      display.drawLine(cx - 7, cy + 2, cx + 4, cy + 2, SH110X_WHITE);
      display.drawLine(cx + 4, cy + 2, cx + 7, cy + 6, SH110X_WHITE);
      display.drawLine(cx + 7, cy + 6, cx - 8, cy + 6, SH110X_WHITE);
      break;
    }
    case 2: {
      display.drawCircle(cx, cy, 8, SH110X_WHITE);
      int rx = (phase == 0) ? 5 : 2;
      display.drawCircle(cx, cy, rx, SH110X_WHITE);
      display.drawLine(cx - 10, cy, cx + 10, cy, SH110X_WHITE);
      display.fillTriangle(cx - 2, cy - 4, cx + 2, cy - 4, cx, cy, SH110X_WHITE);
      display.fillTriangle(cx - 2, cy + 4, cx + 2, cy + 4, cx, cy, SH110X_WHITE);
      break;
    }
    case 3: {
      display.fillTriangle(cx - 6, cy - 1, cx + 6, cy - 1, cx, cy + 5, SH110X_WHITE);
      display.drawLine(cx, cy + 5, cx, cy + 8, SH110X_WHITE);
      display.drawLine(cx - 4, cy + 8, cx + 4, cy + 8, SH110X_WHITE);
      int fh = (phase == 0) ? 7 : 5;
      display.fillTriangle(cx - 3, cy - 2, cx + 3, cy - 2, cx, cy - 2 - fh, SH110X_WHITE);
      if (phase == 1) {
        display.drawPixel(cx - 4, cy - 7, SH110X_WHITE);
        display.drawPixel(cx + 4, cy - 8, SH110X_WHITE);
      }
      break;
    }
    case 4: {
      int wingY = (phase == 0) ? -6 : -3;
      display.fillTriangle(cx, cy - 4, cx - 2, cy + 3, cx + 2, cy + 3, SH110X_WHITE);
      display.drawLine(cx - 1, cy - 1, cx - 10, cy + wingY, SH110X_WHITE);
      display.drawLine(cx - 10, cy + wingY, cx - 6, cy + 2, SH110X_WHITE);
      display.drawLine(cx + 1, cy - 1, cx + 10, cy + wingY, SH110X_WHITE);
      display.drawLine(cx + 10, cy + wingY, cx + 6, cy + 2, SH110X_WHITE);
      display.drawLine(cx, cy + 3, cx - 3, cy + 8, SH110X_WHITE);
      display.drawLine(cx, cy + 3, cx, cy + 9, SH110X_WHITE);
      display.drawLine(cx, cy + 3, cx + 3, cy + 8, SH110X_WHITE);
      break;
    }
    case 5: {
      display.fillCircle(cx, cy + 3, 5, SH110X_WHITE);
      display.fillRect(cx - 6, cy - 3, 12, 4, SH110X_BLACK);
      display.drawLine(cx - 6, cy - 1, cx + 6, cy - 1, SH110X_WHITE);
      display.drawLine(cx - 4, cy + 7, cx - 5, cy + 9, SH110X_WHITE);
      display.drawLine(cx + 4, cy + 7, cx + 5, cy + 9, SH110X_WHITE);
      if (phase == 0) {
        display.drawCircle(cx - 2, cy - 5, 1, SH110X_WHITE);
        display.drawPixel(cx + 3, cy - 8, SH110X_WHITE);
      } else {
        display.drawCircle(cx + 2, cy - 5, 1, SH110X_WHITE);
        display.drawPixel(cx - 3, cy - 8, SH110X_WHITE);
      }
      break;
    }
    case 6: {
      int r = 9;
      display.drawTriangle(cx, cy - r, cx - r, cy + r - 1, cx + r, cy + r - 1, SH110X_WHITE);
      display.drawCircle(cx, cy + 3, 5, SH110X_WHITE);
      display.drawLine(cx, cy - r, cx, cy + r - 1, SH110X_WHITE);
      break;
    }
    case 7: {
      int r = 9;
      display.drawTriangle(cx, cy - r, cx - r, cy + r - 1, cx + r, cy + r - 1, SH110X_WHITE);
      display.drawCircle(cx, cy + 3, 5, SH110X_WHITE);
      display.drawLine(cx, cy - r, cx, cy + r - 1, SH110X_WHITE);
      if (phase == 0) {
        display.drawLine(cx - 12, cy - 3, cx - 9, cy - 1, SH110X_WHITE);
        display.drawLine(cx + 12, cy - 3, cx + 9, cy - 1, SH110X_WHITE);
        display.drawLine(cx - 12, cy + 5, cx - 9, cy + 3, SH110X_WHITE);
        display.drawLine(cx + 12, cy + 5, cx + 9, cy + 3, SH110X_WHITE);
      } else {
        display.drawPixel(cx - 11, cy - 6, SH110X_WHITE);
        display.drawPixel(cx + 11, cy - 6, SH110X_WHITE);
        display.drawPixel(cx - 11, cy + 7, SH110X_WHITE);
        display.drawPixel(cx + 11, cy + 7, SH110X_WHITE);
      }
      break;
    }
  }
}

void drawHarryPotterTitles() {
  unsigned long elapsed = millis() - exprStartTime;
  int idx = constrain((int)(elapsed / HP_CARD_MS), 0, 7);

  drawHarryPotterLogo();
  drawHarryPotterEmblem(idx, elapsed);

  display.setTextSize(1);
  display.setTextColor(SH110X_WHITE);
  display.setCursor(62, 33);
  display.print("AND");
  display.drawLine(82, 35, 92, 35, SH110X_WHITE);
  display.drawLine(87, 35, 87, 39, SH110X_WHITE);
  display.drawLine(94, 35, 94, 39, SH110X_WHITE);
  display.drawLine(97, 35, 97, 39, SH110X_WHITE);
  display.drawLine(94, 37, 97, 37, SH110X_WHITE);
  display.drawLine(99, 35, 102, 35, SH110X_WHITE);
  display.drawLine(99, 37, 101, 37, SH110X_WHITE);
  display.drawLine(99, 39, 102, 39, SH110X_WHITE);
  display.drawLine(99, 35, 99, 39, SH110X_WHITE);

  switch (idx) {
    case 0:
      drawMovieSerifText(53, 43, "PHILOSOPHER'S");
      drawMovieSerifText(82, 53, "STONE");
      break;
    case 1:
      drawMovieSerifText(66, 43, "CHAMBER");
      drawMovieSerifText(64, 53, "OF SECRETS");
      break;
    case 2:
      drawMovieSerifText(65, 43, "PRISONER");
      drawMovieSerifText(64, 53, "OF AZKABAN");
      break;
    case 3:
      drawMovieSerifText(64, 43, "GOBLET");
      drawMovieSerifText(74, 53, "OF FIRE");
      break;
    case 4:
      drawMovieSerifText(58, 43, "ORDER OF THE");
      drawMovieSerifText(76, 53, "PHOENIX");
      break;
    case 5:
      drawMovieSerifText(62, 43, "HALF-BLOOD");
      drawMovieSerifText(78, 53, "PRINCE");
      break;
    case 6:
      drawMovieSerifText(68, 42, "DEATHLY");
      drawMovieSerifText(68, 50, "HALLOWS");
      drawMovieSerifText(82, 57, "PART 1");
      break;
    case 7:
      drawMovieSerifText(68, 42, "DEATHLY");
      drawMovieSerifText(68, 50, "HALLOWS");
      drawMovieSerifText(82, 57, "PART 2");
      break;
  }

  display.setCursor(2, 57);
  display.print(idx + 1);
  display.print("/8");
}

void renderOLED() {
  if (isLowBattery) {
    drawLowBatteryWarning();
    return;
  }

  if (isPowerSaveSleep) {
    unsigned long now = millis();
    if (now - lastSleepOledDraw < 1000 && lastSleepOledDraw != 0) {
      return;
    }
    lastSleepOledDraw = now;
  }

  display.clearDisplay();
  drawStatusOverlays();

  int lookShiftX = map((int)currentPan, PAN_MIN, PAN_MAX, 6, -6);
  int leftEyeX   = 40 + lookShiftX;
  int rightEyeX  = 88 + lookShiftX;
  int eyeCenterY = 38;

  switch (currentExpr) {
    case EXPR_NORMAL:
      if (puppyMode) {
        drawPuppyFace(leftEyeX, rightEyeX, false);
      } else {
        display.fillRoundRect(leftEyeX - 14, eyeCenterY - 16, 28, 32, 7, SH110X_WHITE);
        display.fillRoundRect(rightEyeX - 14, eyeCenterY - 16, 28, 32, 7, SH110X_WHITE);
      }
      break;

    case EXPR_BLINK:
      if (puppyMode) {
        drawPuppyEars(leftEyeX, rightEyeX, false);
        display.fillRect(leftEyeX - 11, 29, 22, 3, SH110X_WHITE);
        display.fillRect(rightEyeX - 11, 29, 22, 3, SH110X_WHITE);
        drawPuppySnout(true, false);
      } else {
        display.fillRect(leftEyeX - 14, eyeCenterY - 2, 28, 4, SH110X_WHITE);
        display.fillRect(rightEyeX - 14, eyeCenterY - 2, 28, 4, SH110X_WHITE);
      }
      break;

    case EXPR_SUSPICIOUS:
      if (puppyMode) {
        drawPuppyEars(leftEyeX, rightEyeX, false);
        display.fillRoundRect(leftEyeX - 11, 26, 22, 11, 4, SH110X_WHITE);
        display.drawLine(leftEyeX - 12, 24, leftEyeX + 12, 24, SH110X_WHITE);
        display.fillRoundRect(rightEyeX - 11, 26, 22, 11, 4, SH110X_WHITE);
        display.drawLine(rightEyeX - 12, 24, rightEyeX + 12, 24, SH110X_WHITE);
        drawPuppySnout(false, false);
      } else {
        display.fillRoundRect(leftEyeX - 14, eyeCenterY - 5, 28, 15, 4, SH110X_WHITE);
        display.drawLine(leftEyeX - 15, eyeCenterY - 7, leftEyeX + 15, eyeCenterY - 7, SH110X_WHITE);
        display.fillRoundRect(rightEyeX - 14, eyeCenterY - 5, 28, 15, 4, SH110X_WHITE);
        display.drawLine(rightEyeX - 15, eyeCenterY - 7, rightEyeX + 15, eyeCenterY - 7, SH110X_WHITE);
      }
      break;

    case EXPR_SAD_VISIBLE:
    case EXPR_SAD_DOWN:
      drawSadFace(leftEyeX, rightEyeX);
      break;

    case EXPR_YAWN:
      drawYawnFace(leftEyeX, rightEyeX, eyeCenterY);
      break;

    case EXPR_ANGRY:
      drawAngryEyes(leftEyeX, rightEyeX, eyeCenterY + 2);
      break;

    case EXPR_CLOSE_REACTION:
      if (puppyMode) {
        drawPuppyFace(leftEyeX, rightEyeX, true);
      } else {
        drawRoboCloseSmile(leftEyeX, rightEyeX, eyeCenterY);
      }
      break;

    case EXPR_HAPPY:
      if (puppyMode) {
        drawPuppyEars(leftEyeX, rightEyeX, false);
        display.fillCircle(leftEyeX, 32, 11, SH110X_WHITE);
        display.fillCircle(leftEyeX, 36, 10, SH110X_BLACK);
        display.fillRect(leftEyeX - 13, 33, 26, 14, SH110X_BLACK);

        display.fillCircle(rightEyeX, 32, 11, SH110X_WHITE);
        display.fillCircle(rightEyeX, 36, 10, SH110X_BLACK);
        display.fillRect(rightEyeX - 13, 33, 26, 14, SH110X_BLACK);
        drawPuppySnout(true, true);
      } else {
        display.fillCircle(leftEyeX, eyeCenterY + 4, 14, SH110X_WHITE);
        display.fillCircle(leftEyeX, eyeCenterY + 9, 13, SH110X_BLACK);
        display.fillRect(leftEyeX - 16, eyeCenterY + 5, 32, 18, SH110X_BLACK);

        display.fillCircle(rightEyeX, eyeCenterY + 4, 14, SH110X_WHITE);
        display.fillCircle(rightEyeX, eyeCenterY + 9, 13, SH110X_BLACK);
        display.fillRect(rightEyeX - 16, eyeCenterY + 5, 32, 18, SH110X_BLACK);
      }
      break;

    case EXPR_WINK:
      if (puppyMode) {
        drawPuppyEars(leftEyeX, rightEyeX, false);
        display.fillCircle(leftEyeX, 30, 12, SH110X_WHITE);
        display.fillCircle(leftEyeX + 1, 31, 6, SH110X_BLACK);
        display.fillCircle(leftEyeX - 2, 28, 2, SH110X_WHITE);
        display.fillRect(rightEyeX - 11, 29, 22, 4, SH110X_WHITE);
        drawPuppySnout(true, false);
      } else {
        display.fillRoundRect(leftEyeX - 14, eyeCenterY - 16, 28, 32, 7, SH110X_WHITE);
        display.fillRect(rightEyeX - 14, eyeCenterY - 2, 28, 5, SH110X_WHITE);
      }
      break;

    case EXPR_HEART: {
      int pulse = ((millis() / 250) % 2 == 0) ? (puppyMode ? 10 : 13) : (puppyMode ? 8 : 11);
      if (puppyMode) {
        drawPuppyEars(leftEyeX, rightEyeX, false);
        drawHeart(leftEyeX, 29, pulse);
        drawHeart(rightEyeX, 29, pulse);
        drawPuppySnout(true, true);
      } else {
        drawHeart(leftEyeX, eyeCenterY - 2, pulse);
        drawHeart(rightEyeX, eyeCenterY - 2, pulse);
      }
      break;
    }

    case EXPR_CLAPPING:
      drawClappingHands();
      break;

    case EXPR_BDAY_BANNER:
      drawBirthdayBanner();
      break;

    case EXPR_BDAY_FACE:
      drawBirthdayFace();
      break;

    case EXPR_LEVIOSA:
      drawLeviosaSpell();
      break;

    case EXPR_LUMOS:
      drawLumosSpell();
      break;

    case EXPR_HP_TITLES:
      drawHarryPotterTitles();
      break;

    case EXPR_MODE_SWITCH:
      drawModeSwitchBanner();
      break;

    case EXPR_SLEEP:
      if (puppyMode) {
        drawPuppyEars(leftEyeX, rightEyeX, true);
        display.fillRect(leftEyeX - 10, 31, 20, 3, SH110X_WHITE);
        display.fillRect(rightEyeX - 10, 31, 20, 3, SH110X_WHITE);
        drawPuppySnout(false, false);
      } else {
        display.fillRect(30, 42, 24, 3, SH110X_WHITE);
        display.fillRect(74, 42, 24, 3, SH110X_WHITE);
      }
      display.setTextSize(1);
      display.setCursor(100, 22 + ((millis() / 1000) % 2) * 3);
      display.print("zZ");
      break;
  }

  display.display();
}

void handleTouchGestures() {
  unsigned long now = millis();
  bool rawTouch = (digitalRead(TOUCH_PIN) == TOUCH_ACTIVE_LEVEL);

  if (!stableTouch && secretStage > 0 && (now - secretLastRelease > 750)) {
    secretStage = 0;
    secretHoldArmed = false;
  }

  if (isPowerSaveSleep) {
    if (rawTouch) {
      stableTouch = true;
      rawTouchLast = true;
      touchDownTime = now;
      hold3sTriggered = false;
      hold6sTriggered = false;
      holdLumosTriggered = false;
      secretStage = 0;
      secretHoldArmed = false;
      lastTouchTime = now;
      lastActivityTime = now;
      sleepTimerStart = now;
      wasPersonLocked = false;
      localTrackingSearch = false;
      fullRoomScanDone = false;
      scanStepsCompleted = 0;
      proximityCooldownUntil = now + TOUCH_COOLDOWN_MS;
      personLockUntil = now + PERSON_LOCK_MS;
      captureGestureSavedPose();
      setExpression(EXPR_NORMAL, 0, gestureSavedPan, gestureSavedTilt);
    }
    return;
  }

  if (rawTouch != rawTouchLast) {
    rawTouchLast = rawTouch;
    rawChangeTime = now;
  }

  unsigned long debounceReq = rawTouch ? 20 : 55;
  if ((now - rawChangeTime >= debounceReq) && (rawTouch != stableTouch)) {
    stableTouch = rawTouch;

    if (stableTouch) {
      touchDownTime = now;
      hold3sTriggered = false;
      hold6sTriggered = false;
      holdLumosTriggered = false;
      secretHoldArmed = false;
      lastTouchTime = now;
      lastActivityTime = now;
      sleepTimerStart = now;
      localTrackingSearch = false;
      proximityCooldownUntil = now + TOUCH_COOLDOWN_MS;
      personLockUntil = now + PERSON_LOCK_MS;

      captureGestureSavedPose();
      enableLaser();
      if (currentExpr == EXPR_SAD_VISIBLE || currentExpr == EXPR_SAD_DOWN ||
          currentExpr == EXPR_YAWN || currentExpr == EXPR_CLOSE_REACTION) {
        setExpression(EXPR_NORMAL, 0, gestureSavedPan, gestureSavedTilt);
      }
    } else {
      unsigned long heldMs = now - touchDownTime;
      proximityCooldownUntil = now + TOUCH_COOLDOWN_MS;
      personLockUntil = now + PERSON_LOCK_MS;

      if (secretStage == 2 && heldMs >= 25 && heldMs <= 550 && (now - secretLastRelease <= 750)) {
        puppyMode = !puppyMode;
        secretStage = 0;
        secretHoldArmed = false;
        tapCount = 0;
        captureGestureSavedPose();
        setExpression(EXPR_MODE_SWITCH, MODE_SWITCH_MS, gestureSavedPan, TILT_LOOK_UP);
        return;
      }

      if (secretStage == 1 && secretHoldArmed && heldMs < 2500) {
        secretStage = 2;
        secretLastRelease = now;
        secretHoldArmed = false;
        tapCount = 0;
        return;
      }

      if (!hold3sTriggered && !hold6sTriggered && !holdLumosTriggered &&
          heldMs >= 25 && heldMs < 1200) {
        tapCount++;
        lastTapReleaseTime = now;

        if (tapCount == 1 && heldMs <= 450) {
          secretStage = 1;
          secretLastRelease = now;
        } else {
          secretStage = 0;
        }
      } else {
        secretStage = 0;
      }
    }
  }

  if (stableTouch) {
    proximityCooldownUntil = now + TOUCH_COOLDOWN_MS;
    personLockUntil = now + PERSON_LOCK_MS;
  }

  if (stableTouch && secretStage == 1 && !secretHoldArmed && (now - touchDownTime >= 550)) {
    secretHoldArmed = true;
    tapCount = 0;
  }

  if (stableTouch && !holdLumosTriggered && (tapCount >= 4) &&
      (now - touchDownTime >= HOLD_LUMOS_MS)) {
    holdLumosTriggered = true;
    tapCount = 0;
    secretStage = 0;
    captureGestureSavedPose();
    setExpression(EXPR_LUMOS, SPELL_DURATION_MS, gestureSavedPan, TILT_HIGH_UP);
  }

  if (stableTouch && tapCount == 0 && secretStage == 0 && !hold3sTriggered &&
      (now - touchDownTime >= HOLD_CLAP_MS)) {
    hold3sTriggered = true;
    captureGestureSavedPose();
    setExpression(EXPR_CLAPPING, 3800, gestureSavedPan, TILT_LOOK_UP - 4);
  }

  if (stableTouch && tapCount == 0 && secretStage == 0 && !hold6sTriggered &&
      (now - touchDownTime >= HOLD_BDAY_MS)) {
    hold6sTriggered = true;
    captureGestureSavedPose();
    setExpression(EXPR_BDAY_BANNER, BDAY_BANNER_MS, 86, TILT_LOOK_UP - 4);
  }

  if (!stableTouch && tapCount > 0 && secretStage == 0 && (now - lastTapReleaseTime > 750)) {
    personLockUntil = now + PERSON_LOCK_MS;
    captureGestureSavedPose();
    if (tapCount == 1) {
      nodStep = 0;
      setExpression(EXPR_HAPPY, 2200, gestureSavedPan, 74);
    } else if (tapCount == 2) {
      setExpression(EXPR_WINK, 2200, gestureSavedPan, TILT_WINK_ANGLE);
    } else if (tapCount == 3) {
      setExpression(EXPR_HEART, 3800, gestureSavedPan, TILT_HIGH_UP);
    } else if (tapCount == 4) {
      setExpression(EXPR_ANGRY, 2800, gestureSavedPan, TILT_ANGRY_DOWN);
    } else if (tapCount >= 5 && tapCount <= 7) {
      setExpression(EXPR_LEVIOSA, SPELL_DURATION_MS, PAN_CENTER, TILT_HIGH_UP - 1);
    } else if (tapCount >= 8) {
      setExpression(EXPR_HP_TITLES, HP_TITLES_MS, 82, TILT_LOOK_UP - 2);
    }
    tapCount = 0;
  }

  if (hasGestureSavedPose && !stableTouch && tapCount == 0 && secretStage == 0 &&
      currentExpr == EXPR_NORMAL && exprEndTime == 0) {
    hasGestureSavedPose = false;
  }

  updateGestureHeadPosture();
}

void handleProximityAndIdle() {
  if (isPowerSaveSleep) return;

  unsigned long now = millis();

  if (!hasGestureSavedPose && !stableTouch && tapCount == 0 && secretStage == 0 &&
      (currentExpr == EXPR_NORMAL || currentExpr == EXPR_CLOSE_REACTION)) {
    lastActivePan  = clampPanSafe(targetPan);
    lastActiveTilt = clampTiltSafe(targetTilt);
  }

  if (hasVL53 && isLaserActive && lox.isRangeComplete()) {
    uint16_t dist = lox.readRange();
    uint8_t status = lox.readRangeStatus();

    if (status != 4 && dist > 15 && dist <= 1650) {
      liveDistanceMm = dist;
      liveDistanceCm = dist / 10;
    } else {
      liveDistanceMm = 0;
      liveDistanceCm = -1;
    }

    bool isBusyWithGesture = (currentExpr == EXPR_HEART || currentExpr == EXPR_CLAPPING ||
                              currentExpr == EXPR_HAPPY || currentExpr == EXPR_WINK ||
                              currentExpr == EXPR_BDAY_BANNER || currentExpr == EXPR_BDAY_FACE ||
                              currentExpr == EXPR_LEVIOSA || currentExpr == EXPR_LUMOS ||
                              currentExpr == EXPR_HP_TITLES || currentExpr == EXPR_MODE_SWITCH ||
                              currentExpr == EXPR_SAD_VISIBLE || currentExpr == EXPR_SAD_DOWN ||
                              currentExpr == EXPR_YAWN || currentExpr == EXPR_ANGRY ||
                              stableTouch || (tapCount > 0) || (secretStage > 0) ||
                              (now < proximityCooldownUntil));

    bool lockedNotSweeping = isPersonLocked(now) && !localTrackingSearch;
    uint16_t activeDetectMaxMm = lockedNotSweeping ? NORMAL_DETECT_MAX_MM : SEARCH_DETECT_MAX_MM;

    bool suddenBackgroundJump = (lockedNotSweeping &&
                                 lastRadarDistMm > 0 && lastRadarDistMm < 600 &&
                                 dist > lastRadarDistMm + 380);

    if (status != 4 && dist > 15 && dist <= activeDetectMaxMm && !suddenBackgroundJump && !isBusyWithGesture) {
      int detectedPan = clampPanSafe((int)round(currentPan));

      if (wasPersonLocked || localTrackingSearch) {
        int deltaPan = detectedPan - lastRadarPan;
        if (abs(deltaPan) >= 4) {
          lastTrackDir = (deltaPan > 0) ? 1 : -1;
        }
      }

      lastRadarPan        = detectedPan;
      lastRadarTilt       = TILT_LOOK_UP;
      lastRadarDistMm     = dist;
      lastGoodRadarTime   = now;
      lastActivityTime    = now;
      personLockUntil     = now + PERSON_LOCK_MS;
      wasPersonLocked     = true;
      localTrackingSearch = false;

      if (dist < CLOSE_REACT_MM) {
        if (currentExpr != EXPR_CLOSE_REACTION) {
          if (activeMotor == MOTOR_PAN) {
            releaseServoNative(PAN_PIN, 0);
            activeMotor = MOTOR_NONE;
            lastMotorStopTime = now;
            motorCooldownUntil = now + 150;
          }
          setExpression(EXPR_CLOSE_REACTION, HOLD_ON_HAND_MS, detectedPan, TILT_LOOK_UP);
        } else {
          exprEndTime = now + HOLD_ON_HAND_MS;
          targetTilt = TILT_LOOK_UP;
        }
      } else {
        if (currentExpr == EXPR_SUSPICIOUS) {
          setExpression(EXPR_NORMAL, 0, detectedPan, TILT_LOOK_UP);
        }
        if (activeMotor == MOTOR_PAN) {
          releaseServoNative(PAN_PIN, 0);
          activeMotor = MOTOR_NONE;
          lastMotorStopTime = now;
          motorCooldownUntil = now + 150;
        }
        if (currentExpr != EXPR_CLOSE_REACTION) {
          targetPan  = detectedPan;
          targetTilt = TILT_LOOK_UP;
        }
      }

      lastActivePan  = clampPanSafe(targetPan);
      lastActiveTilt = clampTiltSafe(targetTilt);
    }
  }

  if (exprEndTime > 0 && now >= exprEndTime) {
    if (currentExpr == EXPR_BDAY_BANNER) {
      setExpression(EXPR_BDAY_FACE, BDAY_BLOW_CYCLE * 3, 95, TILT_LOOK_UP - 4);
    } else if (currentExpr == EXPR_SAD_VISIBLE) {
      disableLaser();
      setExpression(EXPR_SAD_DOWN, SAD_DOWN_MS, (int)round(currentPan), TILT_SAD_DOWN);
    } else if (currentExpr == EXPR_SAD_DOWN) {
      setExpression(EXPR_YAWN, YAWN_DURATION_MS, (int)round(currentPan), TILT_YAWN_UP);
    } else if (currentExpr == EXPR_YAWN) {
      enterPowerSaveSleep();
      return;
    } else if (currentExpr == EXPR_BLINK) {
      int restTilt = isPersonLocked(now) ? TILT_LOOK_UP : targetTilt;
      if (doubleBlinkPending) {
        doubleBlinkPending = false;
        setExpression(EXPR_NORMAL, 130, targetPan, restTilt);
        nextBlinkTime = now + 130;
      } else {
        setExpression(EXPR_NORMAL, 0, targetPan, restTilt);
      }
    } else {
      bool wasTouchGesture = (currentExpr == EXPR_HAPPY || currentExpr == EXPR_WINK ||
                              currentExpr == EXPR_HEART || currentExpr == EXPR_ANGRY ||
                              currentExpr == EXPR_CLAPPING || currentExpr == EXPR_BDAY_FACE ||
                              currentExpr == EXPR_LEVIOSA || currentExpr == EXPR_LUMOS ||
                              currentExpr == EXPR_HP_TITLES || currentExpr == EXPR_MODE_SWITCH);
      if (wasTouchGesture) {
        proximityCooldownUntil = now + TOUCH_COOLDOWN_MS;
        personLockUntil = now + PERSON_LOCK_MS;
        lastGoodRadarTime = now;
      }

      if (wasTouchGesture && hasGestureSavedPose) {
        setExpression(EXPR_NORMAL, 0, gestureSavedPan, gestureSavedTilt);
        lastActivePan  = gestureSavedPan;
        lastActiveTilt = gestureSavedTilt;
        hasGestureSavedPose = false;
      } else {
        int restTilt = isPersonLocked(now) ? TILT_LOOK_UP : TILT_CENTER;
        setExpression(EXPR_NORMAL, 0, (int)round(currentPan), restTilt);
      }
      nextIdleMoveTime = now + PERSON_LOCK_MS;
    }
  }

  bool canTrackOrSearch = (currentExpr == EXPR_NORMAL && !stableTouch && tapCount == 0 &&
                           secretStage == 0 && now >= proximityCooldownUntil);

  if (hasVL53 && isLaserActive && wasPersonLocked && !localTrackingSearch && canTrackOrSearch &&
      (now - lastGoodRadarTime >= TRACK_LOST_DEBOUNCE_MS)) {
    startLocalTrackingSweep();
    if (!localTrackingSearch) {
      beginRoomSearchFromLastRadar(now);
    }
  }

  if (localTrackingSearch && canTrackOrSearch) {
    if (localSearchStep >= localSearchCount) {
      beginRoomSearchFromLastRadar(now);
    } else if (!localSearchStepIssued) {
      if (activeMotor == MOTOR_NONE && now >= motorCooldownUntil) {
        targetPan  = localSearchTargets[localSearchStep];
        targetTilt = lastRadarTilt;
        localSearchStepIssued = true;
        localSearchArrivedTime = 0;
      }
    } else {
      if (activeMotor == MOTOR_NONE && fabs((float)targetPan - currentPan) <= 1.0f) {
        if (localSearchArrivedTime == 0) {
          localSearchArrivedTime = now;
        } else if (now - localSearchArrivedTime >= LOCAL_TRACK_DWELL_MS) {
          localSearchStep++;
          localSearchStepIssued = false;
        }
      }
    }
  }

  bool personLockedNow = isPersonLocked(now);
  if (wasPersonLocked && !personLockedNow && !localTrackingSearch && canTrackOrSearch) {
    beginRoomSearchFromLastRadar(now);
  }

  bool canStartSad = false;
  if (personLockedNow && !localTrackingSearch) {
    if (now - lastTouchTime >= SAD_AFTER_MS) {
      canStartSad = true;
    }
  } else if (fullRoomScanDone && !localTrackingSearch) {
    if (now - sleepTimerStart >= SAD_AFTER_MS) {
      canStartSad = true;
    }
  }

  if (currentExpr == EXPR_NORMAL && canStartSad) {
    setExpression(EXPR_SAD_VISIBLE, SAD_VISIBLE_MS, (int)round(currentPan), TILT_SAD_VISIBLE);
  }

  if (currentExpr == EXPR_NORMAL && !localTrackingSearch) {
    if (now >= nextBlinkTime) {
      if (!doubleBlinkPending && random(0, 10) < 3) {
        doubleBlinkPending = true;
      }
      setExpression(EXPR_BLINK, 130, targetPan, targetTilt);
      nextBlinkTime = now + random(2800, 5200);
    } else if (now >= nextIdleMoveTime && activeMotor == MOTOR_NONE && !personLockedNow) {
      if (!fullRoomScanDone) {
        if (scanStepsCompleted >= FULL_SCAN_STEPS) {
          fullRoomScanDone = true;
          sleepTimerStart = now;
        } else {
          int idx = ((searchStep % FULL_SCAN_STEPS) + FULL_SCAN_STEPS) % FULL_SCAN_STEPS;
          targetPan  = scanPan[idx];
          targetTilt = scanTilt[idx];
          searchStep = (idx + scanDir + FULL_SCAN_STEPS) % FULL_SCAN_STEPS;
          scanStepsCompleted++;
          nextIdleMoveTime = now + random(2200, 3400);
        }
      } else {
        int pick = random(0, 10);
        if (pick < 2) {
          int glancePan = (searchStep % 2 == 0) ? (PAN_MIN + 2) : (PAN_MAX - 2);
          setExpression(EXPR_SUSPICIOUS, 1600, glancePan, 80);
          searchStep = (searchStep + 1) % FULL_SCAN_STEPS;
        } else {
          int idx = ((searchStep % FULL_SCAN_STEPS) + FULL_SCAN_STEPS) % FULL_SCAN_STEPS;
          targetPan  = scanPan[idx];
          targetTilt = scanTilt[idx];
          searchStep = (idx + scanDir + FULL_SCAN_STEPS) % FULL_SCAN_STEPS;
        }
        nextIdleMoveTime = now + random(2200, 3400);
      }
    }
  }
}

void setup() {
  setCpuFrequencyMhz(160);

#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcAttach(PAN_PIN, 50, 14);
  ledcAttach(TILT_PIN, 50, 14);
#else
  ledcSetup(0, 50, 14);
  ledcAttachPin(PAN_PIN, 0);
  ledcSetup(1, 50, 14);
  ledcAttachPin(TILT_PIN, 1);
#endif
  releaseServoNative(PAN_PIN, 0);
  releaseServoNative(TILT_PIN, 1);

  Serial.begin(115200);
  pinMode(TOUCH_PIN, INPUT);

  analogReadResolution(12);
  analogSetAttenuation(ADC_11db);

  Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN);
  Wire.setClock(400000);

  display.begin(0x3C, true);
  display.setContrast(255);
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SH110X_WHITE);
  display.setCursor(22, 28);
  display.print("Starting up...");
  display.display();

  hasVL53 = lox.begin(0x29, false, &Wire, Adafruit_VL53L0X::VL53L0X_SENSE_LONG_RANGE);
  if (hasVL53) {
    lox.startRangeContinuous();
    isLaserActive = true;
  }

  delay(2000);
  updateBatteryReading(true);

  if (!isLowBattery) {
    writeServoNative(PAN_PIN, 0, PAN_CENTER);
    delay(550);
    releaseServoNative(PAN_PIN, 0);

    delay(1000);

    writeServoNative(TILT_PIN, 1, TILT_CENTER);
    delay(550);
    releaseServoNative(TILT_PIN, 1);

    delay(400);
  }

  lastMotorStopTime = millis();
  lastBatReadTime = millis();
  lastTouchTime = millis();
  lastActivityTime = millis();
  sleepTimerStart = millis();
  lastGoodRadarTime = millis();
  lastActivePan = PAN_CENTER;
  lastActiveTilt = TILT_CENTER;
}

void loop() {
  unsigned long now = millis();

  unsigned long batInterval = isPowerSaveSleep ? 10000 : 2000;
  if (activeMotor == MOTOR_NONE &&
      (now - lastMotorStopTime >= 400) &&
      (now - lastBatReadTime >= batInterval)) {
    lastBatReadTime = now;
    updateBatteryReading(false);
  }

  handleTouchGestures();
  handleProximityAndIdle();
  updateServos();
  renderOLED();

  delay(isPowerSaveSleep ? 120 : 2);
}
