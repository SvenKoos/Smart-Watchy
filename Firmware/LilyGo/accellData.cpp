#include <lvgl.h>
#include <LilyGoLib.h>
#include <WiFi.h>
// #include <WiFiManager.h>
#include <HTTPClient.h>
#include <NTPClient.h>
#include <Arduino_JSON.h>
#include <Time.h>
#include <TimeLib.h>
#include <esp_sntp.h>

#include "config.h"
#include "dataCollection.h"
#include "accellData.h"

extern accellData currentAccelleration;

extern uint16_t stepCounterHistory[1440];

extern uint32_t lastAckedSteps;

accellData getAccellData() {
  Serial.println("getAccellData Start");

  int16_t oldAccelX = currentAccelleration.xAccell;
  int16_t oldAccelY = currentAccelleration.yAccell;
  int16_t oldAccelZ = currentAccelleration.zAccell;

  // instance.sensor->getAccelerometer(currentAccelleration.xAccell, currentAccelleration.yAccell, currentAccelleration.zAccell);
  // currentAccelleration.stepCounter = instance.sensor->getPedometerCounter();
  if (instance.sensor) {
    AccelerometerData accData;
    if (instance.sensor->readData(accData)) {
      currentAccelleration.xAccell = accData.raw.x;
      currentAccelleration.yAccell = accData.raw.y;
      currentAccelleration.zAccell = accData.raw.z;
    }

    auto status = instance.getRuntimeStatus();
    currentAccelleration.stepCounter = status.stepCount;

    Serial.printf("Steps -> count:%u events:%u lastEvent:%d model:%d\n",
                  status.stepCount,
                  status.stepEvents,
                  static_cast<int>(status.lastEvent),
                  static_cast<int>(instance.detectedModel));
  }

  currentAccelleration.isMoved = ((abs(oldAccelX - currentAccelleration.xAccell) > MAX_ACCEL_QUIET) || (abs(oldAccelY - currentAccelleration.yAccell) > MAX_ACCEL_QUIET) || (abs(oldAccelZ - currentAccelleration.zAccell) > MAX_ACCEL_QUIET));

  currentAccelleration.code = CODE_NO_ERROR;

  Serial.print("getAccellData X: ");
  Serial.print(currentAccelleration.xAccell, DEC);
  Serial.print(" Y: ");
  Serial.print(currentAccelleration.yAccell, DEC);
  Serial.print(" Z: ");
  Serial.println(currentAccelleration.zAccell, DEC);

  struct tm timeinfo;
  if (getLocalTime(&timeinfo)) {
    // store current step counter value
    int currentMinuteIndex = timeinfo.tm_hour * 60 + timeinfo.tm_min;
    stepCounterHistory[currentMinuteIndex] = currentAccelleration.stepCounter;
  }

  return currentAccelleration;
}

void resetAccellData() {
  // reset step counter at midnight
  for (int i = 0; i < 1440; i++) {
    stepCounterHistory[i] = 0;
  }

  // instance.sensor->resetPedometer();
  instance.resetStepCounter();
}

void setupAccellData() {
  // Schrittzähler-Historie initialisieren
  for (int i = 0; i < 1440; i++) {
    stepCounterHistory[i] = 0;
  }

  if (!instance.sensor) {
    return;
  }

  // Zuerst alle unerwünschten Interrupts auf PIN1 deaktivieren (Step-IRQ, Activity, Tilt, Any/No-Motion)
  switch (instance.detectedModel) {
    case DetectedModel::BMA423:
      {
        instance.bma423.enableInterrupt(
          InterruptPinMap::PIN1,
          BMA423_STEP_CNTR_INT | BMA423_ACTIVITY_INT | BMA423_TILT_INT | BMA423_ANY_NO_MOTION_INT,
          false);
        instance.bma423.enableStepCounter(true, 1, true); 
        instance.bma423.enableStepDetector(true, true);
        instance.bma423.selectTapType(TapType::DOUBLE_TAP);
        instance.bma423.enableTapDetector(true, true, InterruptPinMap::PIN1);
        instance.bma423.enableInterrupt(InterruptPinMap::PIN1, BMA423_WAKEUP_INT, true);
        break;
      }
    case DetectedModel::BMA456H:
      {
        instance.bma456h.enableStepCounter(true, 1, true);
        instance.bma456h.enableStepDetector(true, true);
        instance.bma456h.enableTapDetector(true, true, InterruptPinMap::PIN1);
        break;
      }
    default:
      break;
  }

  currentAccelleration.isMoved = true;
}

uint32_t getCurrentStepsAbs() {
  return static_cast<uint32_t>(currentAccelleration.stepCounter);
}

uint32_t calcStepsDelta(uint32_t currentStepsAbs) {
  if (currentStepsAbs >= lastAckedSteps) {
    return currentStepsAbs - lastAckedSteps;
  }
  // Pedometer wurde seit dem letzten 200 OK zurückgesetzt (z. B. Mitternacht / Reboot)
  return currentStepsAbs;
}
