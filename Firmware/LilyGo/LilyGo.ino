#ifndef ARDUINO_T_WATCH_S3
#error "HALT! Bitte im Menü das Board auf 'LilyGo T-Watch-S3' umstellen!"
#endif

#include <LilyGoLib.h>
#include <LV_Helper.h>
#include <WiFi.h>
// #include <WiFiManager.h>
#include <esp_system.h>
#include <esp_sleep.h>

#include "timerEvent.h"
#include "watchFace.h"
#include "dataCollection.h"
#include "alertData.h"
#include "deviceEvent.h"
#include "accellData.h"
#include "settings.h"
#include "locationData.h"
#include "weatherData.h"
#include "syncNTP.h"
#include "powerData.h"
#include "config.h"
#include "timerEvent.h"
#include "TOTP.h"
#include "lora.h"

RTC_DATA_ATTR bool update_gui_request;

RTC_DATA_ATTR uint32_t stepCounter;

RTC_DATA_ATTR locationData currentLocation;

RTC_DATA_ATTR alertData currentAlerts;

RTC_DATA_ATTR accellData currentAccelleration;

RTC_DATA_ATTR bool WIFI_CONFIGURED = false;
RTC_DATA_ATTR bool WIFI_CONNECTED = false;

RTC_DATA_ATTR int guiState = -1;

RTC_DATA_ATTR lilygoSettings settings;

RTC_DATA_ATTR weatherData currentWeather;

RTC_DATA_ATTR powerData currentPower;

RTC_DATA_ATTR bool bleBonded = false;

RTC_DATA_ATTR uint8_t binKey[32];
RTC_DATA_ATTR int keyLen = 0;

singleAlert allAlerts[ALERT_MAX_NO];

String lastLocalIP = "";
String lastGatewayIP = "";
String lastMACAdress = "";

int watchType = DIGITAL_WATCH;

bool newAlertsIndicator = false;

uint8_t batteryCapacityHistory[1440];
uint16_t batteryVoltageHistory[1440];

uint16_t stepCounterHistory[1440];

lv_color_t color_bg;
lv_color_t color_text;

uint32_t lastAckedSteps = 0;

agendaItem allAgendaItems[AGENDA_MAX_NO];
int agendaCount;

static const char* resetReasonToString(esp_reset_reason_t reason) {
  switch (reason) {
    case ESP_RST_POWERON:   return "POWERON";
    case ESP_RST_EXT:       return "EXT";
    case ESP_RST_SW:        return "SW";
    case ESP_RST_PANIC:     return "PANIC (Exception/Guru Meditation)";
    case ESP_RST_INT_WDT:   return "INT_WDT";
    case ESP_RST_TASK_WDT:  return "TASK_WDT";
    case ESP_RST_WDT:       return "OTHER_WDT";
    case ESP_RST_DEEPSLEEP: return "DEEPSLEEP";
    case ESP_RST_BROWNOUT:  return "BROWNOUT";
    case ESP_RST_SDIO:      return "SDIO";
    default:                return "UNKNOWN";
  }
}

void setup() {
  Serial.begin(115200);
  delay(300); // kurze Chance für USB-CDC nach Reconnect

  esp_reset_reason_t reason = esp_reset_reason();
  esp_sleep_wakeup_cause_t wakeup = esp_sleep_get_wakeup_cause();
  Serial.printf("Reset reason: %d (%s) | Last wakeup cause: %d\n",
                static_cast<int>(reason),
                resetReasonToString(reason),
                static_cast<int>(wakeup));
                  
  // onetime action: reset battery calibration
  // resetBatteryCalibration();

  instance.begin();
  Serial.println("setup Instance started");

  beginLvglHelper(instance);
  Serial.println("setup LVGL helper started");

  // take settings
  settings = setSetting();
  Serial.println("setup Settings loaded");

  // Accelerator
  setupAccellData();
  Serial.println("setup Accelerometer");

  // Register power event
  // Register sensor event
  setupDeviceEvent();
  Serial.println("setup Power events registered");

  // setup power management
  setupPowerMgt();
  Serial.println("setup power management");

  // setup location and weather data
  setupLocationData();
  setupWeatherData();

  // setup data collection
  setupDataCollection();

  // setup TOTP
  setupTOTP(settings.totpSecret);

  // setup Lora
  setupLora();

  // Set brightness to MAX
  // T-LoRa-Pager brightness level is 0 ~ 16
  // T-Watch-S3 , T-Watch-S3-Plus , T-Watch-Ultra brightness level is 0 ~ 255
  displayWakeUp();
  Serial.println("setup Brightness set to Max");

  // start timer for watch face
  update_gui_request = false;

  // timer for watchface
  timerEventWatchface();

  // timer for brightness
  timerEventBrightness(10);

  // initial operation:
  // get the data initially
  Serial.println("setup Collect data");
  collectData();

  // initial watchface
  // GUI state
  guiState = WATCHFACE_STATE;
  watchFaceSetup();
  displayWakeUp();
  drawWatchFace();
  BacklightOn();
  startBrightnessTimer(BRIGHTNESS_TIMEOUT_DEFAULT);
}

void loop() {
  instance.loop();

  // bool isPluggedIn = instance.pmu.isVbusIn();
  bool isPluggedIn = instance.pmic.isVbusGood();

  if ((guiState != DARK_STATE) || isPluggedIn) {
    lv_timer_handler();  // Verarbeitet die Timer
  } else {
    // light sleep mode test with timer
    esp_sleep_enable_timer_wakeup(1000 * 1000);
    esp_light_sleep_start();

    // ---------------------- Double Tap filter begin
    // --- HIER WACHT DIE UHR GERADE AUF (JEDE SEKUNDE ODER BEI REIZ) ---

    // Änderung 3: SCHÜTTEL-SCHUTZSCHILD
    // Prüfen, ob der BMA423-Sensor einen Hardware-Interrupt im Speicher hat
    /*    
    if (instance.sensor->readIrqStatus()) {
      // Hat der Sensor das "Wakeup-Event" (Double-Tap) registriert?
      if (instance.sensor->isDoubleTap()) {
        // Änderung 2: Touch-Modul sofort wieder empfangsbereit machen
        instance.touch.wakeup();

        // Wir deklarieren drei einfache Variablen für die Rohdaten der Achsen
        int16_t xAcc = 0;
        int16_t yAcc = 0;
        int16_t zAcc = 0;

        // Aufruf der korrekten Funktion der Library
        instance.sensor->getAccelerometer(xAcc, yAcc, zAcc);
        // Mathematische Filterung: Wir addieren die Querkräfte der X- und Y-Achse.
        // Beim Klopfen aufs Glas (Z-Achse) bleiben X und Y relativ ruhig.
        // Beim Schütteln des Arms schlagen X oder Y extrem aus.
        long lateralMovement = abs(xAcc) + abs(yAcc);

        Serial.printf("[Sensor] Double-Tap detektiert. X/Y-Kräfte: %ld\n", lateralMovement);

        // threshold
        // Klopfe ganz normal auf das Display und schau, wie hoch der Wert steigt (sollte meist unter 200–300 bleiben)
        // Schüttle nun deinen Arm so, wie es im Alltag ungewollt passiert, und beobachte den Ausschlag (sollte weit über 500–800 schießen).
        // Passe die Zahl 450 im Code so an, dass sie genau zwischen deinen Klopf- und deinen Schüttelwerten liegt.
        if (lateralMovement > 450) {
          Serial.println("Schüttel-Schutz gegriffen: Unruhige Armbewegung blockiert.");

          // WICHTIG: Wir brechen den aktuellen loop()-Durchlauf hier ab (return).
          // guiState bleibt DARK_STATE, das Display physisch aus.
          // Die Uhr läuft im nächsten Durchlauf sofort wieder in den Schlaf.
          return;
        }

        // Wenn die Querkräfte unter dem Schwellenwert lagen -> Echtes Klopfen!
        // handle as in device event SENSOR_DOUBLE_TAP_DETECTED in case of guiState == DARK_STATE
        Serial.println("Echtes Klopfen erkannt! Wecke System...");
        guiState = WATCHFACE_STATE;
        currentAccelleration.isMoved = true;

        // sequence: wake-up display, update content, lvgl handler, backlight on, set brightness timer
        displayWakeUp();
        drawWatchFace();
        lv_timer_handler();
        BacklightOn();
        startBrightnessTimer(BRIGHTNESS_TIMEOUT_DEFAULT);
      }
    }
*/
    // ---------------------- Double Tap filter begin
    static uint32_t lastHandledDoubleTaps = 0;
    const auto sensorStatus = instance.getRuntimeStatus();

    if (sensorStatus.doubleTaps != lastHandledDoubleTaps) {
      lastHandledDoubleTaps = sensorStatus.doubleTaps;

      // Touch-Modul wieder empfangsbereit machen
      instance.touch.wakeup();

      long lateralMovement = 0;
      bool haveAccel = false;

      if (sensorStatus.dataValid) {
        lateralMovement = labs(sensorStatus.accel.raw.x) + labs(sensorStatus.accel.raw.y);
        haveAccel = true;
      } else if (instance.sensor) {
        AccelerometerData accData;
        if (instance.sensor->readData(accData)) {
          lateralMovement = labs(accData.raw.x) + labs(accData.raw.y);
          haveAccel = true;
        }
      }

      if (haveAccel) {
        Serial.printf("[Sensor] Double-Tap detektiert. X/Y-Kräfte: %ld\n", lateralMovement);
        if (lateralMovement > 450) {
          Serial.println("Schüttel-Schutz gegriffen: Unruhige Armbewegung blockiert.");
          // Kein return hier, damit der Rest von loop() sauber weiterläuft
        } else {
          Serial.println("Echtes Klopfen erkannt! Wecke System...");
          guiState = WATCHFACE_STATE;
          currentAccelleration.isMoved = true;

          displayWakeUp();
          drawWatchFace();
          lv_timer_handler();
          BacklightOn();
          startBrightnessTimer(BRIGHTNESS_TIMEOUT_DEFAULT);
        }
      }
    }
    // ---------------------- Double Tap filter end
  }

  // 2. Prüfen, ob der Hardware-Timer die Flag gesetzt hat
  if (update_gui_request) {
    Serial.println("loop update watchface");

    update_gui_request = false;  // Flag sofort zurücksetzen

    // verify power mgt setup
    verifyPowerMgt();

    // don't collect new data in alert and menu state (blocking the UI)
    if ((guiState != ALERT_STATE) && (guiState != MENU_STATE)) {
      // get the data
      collectData();
    }

    if (guiState == WATCHFACE_STATE) {
      // draw watch face
      drawWatchFace();
      lv_timer_handler();
    }
  }

  delay(10);
}
