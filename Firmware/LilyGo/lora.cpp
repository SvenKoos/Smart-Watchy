#include <lvgl.h>
#include <LilyGoLib.h>
#include <Arduino.h>
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include <Crypto.h>
#include <AES.h>
#include <CTR.h>
#include <time.h>

#include "dataCollection.h"
#include "alertData.h"
#include "settings.h"
#include "lora.h"
#include "config.h"

extern alertData currentAlerts;
extern singleAlert allAlerts[ALERT_MAX_NO];
extern lilygoSettings settings;

QueueHandle_t loraQueue;

CTR<AES128> ctraes;

uint32_t getEpochTime() {
  time_t now;
  time(&now);  // Füllt 'now' mit den aktuellen Sekunden seit 1970
  return (uint32_t)now;
}

void setupLora() {
  loraQueue = xQueueCreate(ALERT_MAX_NO, sizeof(LoraNotification));
  xQueueReset(loraQueue);

  // HARTER POWER-CYCLE DES SX1262 VIA PMU
  Serial.println("Force-Resetting LoRa Power Rail (ALDO4)...");
  // instance.pmu.disableALDO4();  // Strom zum SX1262 komplett KAPPEN
  instance.powerControl(POWER_RADIO, false);
  delay(1000);                  // 1 Sekunde warten, damit alle Kondensatoren entladen
  // instance.pmu.enableALDO4();   // Strom wieder EINSCHALTEN
  instance.powerControl(POWER_RADIO, true);
  delay(200);                   // Warten, bis Spannung stabil ist

  // Jetzt das Radio neu initialisieren
  int initResult = radio.begin();
  Serial.printf("Radio re-init state: %d\n", initResult);

  // Parameter anwenden
  settingLoRaParams();
}

void addMsgToLora(const char *msg) {
  LoraNotification loraMsg;
  strncpy(loraMsg.data.appName, "LilyGo", NAME_LEN);
  strncpy(loraMsg.data.title, "Messenger", TITLE_LEN);
  strncpy(loraMsg.data.body, msg, LORA_BODY_LEN);
  loraMsg.data.magic = settings.loraMagic;
  loraMsg.packetCounter = getEpochTime();

  xQueueSend(loraQueue, &loraMsg, 0);  // Schiebt es in die Queue und läuft sofort weiter

  Serial.print("addMsgToLora Msg: ");
  Serial.println(msg);
}

void addAlertToLora(singleAlert alert) {
  LoraNotification loraMsg;
  strncpy(loraMsg.data.appName, alert.appName, NAME_LEN);
  strncpy(loraMsg.data.title, alert.title, TITLE_LEN);
  strncpy(loraMsg.data.body, alert.body, LORA_BODY_LEN);
  loraMsg.data.magic = settings.loraMagic;
  loraMsg.packetCounter = getEpochTime();

  xQueueSend(loraQueue, &loraMsg, 0);  // Schiebt es in die Queue und läuft sofort weiter

  Serial.print("addAlertToLora ID: ");
  Serial.println(alert.id, DEC);
}

void processNewAlertsToLora(int oldMinIdx, int oldMaxIdx, int newMinIdx, int newMaxIdx) {
  // range: oldMaxIdx + 1 ... newMaxIdx
  for (int i = 0; i < currentAlerts.count; i++) {
    if ((allAlerts[i].id >= (oldMaxIdx + 1)) && (allAlerts[i].id <= newMaxIdx))
      addAlertToLora(allAlerts[i]);
  }
}

void transmitAlertsToLora() {
  LoraNotification loraMsg;

  UBaseType_t uxMessagesWaiting;
  // Check how many items are in the queue
  uxMessagesWaiting = uxQueueMessagesWaiting(loraQueue);

  if (uxMessagesWaiting > 0) {
    // Queue is not empty

    // send only 1 message per cycle (1 min)
    if (xQueueReceive(loraQueue, &loraMsg, 0) == pdPASS) {
      // encryption
      // 1. IV vorbereiten (Die ersten 4 Bytes sind der Counter, der Rest bleibt Null)
      byte iv[16] = { 0 };
      memcpy(iv, &(loraMsg.packetCounter), sizeof(loraMsg.packetCounter));

      // 2. Krypto-Engine initialisieren
      ctraes.setKey(key, sizeof(key));
      ctraes.setIV(iv, sizeof(iv));

      // 3. Nur den inneren Teil (data) "In-Place" verschlüsseln
      // Wir überschreiben die Klartext-Daten direkt mit dem Chiffre
      ctraes.encrypt((byte *)&(loraMsg.data), (byte *)&(loraMsg.data), sizeof(EncryptedPayload));

      // Vor dem Senden prüfen, ob der BUSY-Pin noch als belegt gilt
      Serial.printf("Radio busy check before transmit: %d\n", radio.standby());

      // max 255 bytes in LoRa mode
      Serial.printf("LoRa payload size: %u bytes\n", sizeof(LoraNotification));

      // observed case: ALDO4 off
/*      
      if (instance.pmu.isEnableALDO4() == false) {
        instance.pmu.enableALDO4();  // Strom wieder EINSCHALTEN
        delay(200);                  // Warten, bis Spannung stabil ist

        // Jetzt das Radio neu initialisieren
        int initResult = radio.begin();
        delay(200);
        Serial.printf("Radio re-init state: %d\n", initResult);

        // Parameter anwenden
        settingLoRaParams();
      }
*/
      // observed case: ALDO4 off
      auto *ch = instance.pmic.getChannel();
      if (ch == nullptr || !ch->isEnabled(AXP2101Channel::CH_ALDO4)) {
        if (ch != nullptr) {
          ch->setVoltage(AXP2101Channel::CH_ALDO4, 3300);
          ch->enable(AXP2101Channel::CH_ALDO4, true);
        } else {
          instance.powerControl(POWER_RADIO, true);
        }
        delay(200);                  // Warten, bis Spannung stabil ist

        // Jetzt das Radio neu initialisieren
        int initResult = radio.begin();
        delay(200);
        Serial.printf("Radio re-init state: %d\n", initResult);

        // Parameter anwenden
        settingLoRaParams();
      }

      //  Senden (Blockiert kurz während des Funkvorgangs)
      int state = radio.transmit((uint8_t *)&loraMsg, sizeof(LoraNotification));
      Serial.print("transmitAlertsToLora transmit state: ");
      Serial.println(state, DEC);
    } else {
      Serial.print("transmitAlertsToLora No msg. in the queue");
    }

    // 4. Radio sofort wieder in den Deep Sleep
    // can be done only in blocking mode
    radio.sleep();
  }
}

// not used here, only blueprint for LoRa receiver
void processReceivedPacket() {
  LoraNotification receivedMsg;

  // 1. Daten von RadioLib direkt in das Struct einlesen
  int state = radio.readData((uint8_t *)&receivedMsg, sizeof(LoraNotification));

  if (state == RADIOLIB_ERR_NONE) {
    // 2. IV aus dem empfangenen Counter rekonstruieren
    // UNix epoche time is in packetCounter
    byte iv[16] = { 0 };
    memcpy(iv, &(receivedMsg.packetCounter), sizeof(receivedMsg.packetCounter));

    // 3. Krypto-Engine initialisieren
    ctraes.setKey(key, sizeof(key));
    ctraes.setIV(iv, sizeof(iv));

    // 4. Den inneren Teil "In-Place" wieder entschlüsseln
    ctraes.decrypt((byte *)&(receivedMsg.data), (byte *)&(receivedMsg.data), sizeof(EncryptedPayload));

    // 5. Sicherheits-Check: Passt das Magic Word?
    if (receivedMsg.data.magic == settings.loraMagic) {
      // Erfolg! Nachricht ist echt und entschlüsselt.
      // displayOnEPaper(receivedMsg.data.appName, receivedMsg.data.title, receivedMsg.data.body);
    } else {
      // Fehler: Falscher Schlüssel, manipuliert oder unverschlüsselter Müll
      Serial.println("Krypto-Fehler: Magic Word falsch! Paket verworfen.");
    }
  }
}

void settingLoRaParams() {
  // set carrier frequency
  if (radio.setFrequency(868.1) == RADIOLIB_ERR_INVALID_FREQUENCY) {
    Serial.println(F("Selected frequency is invalid for this module!"));
  }

  // set bandwidth (original 125 kHz)
  if (radio.setBandwidth(125.0) == RADIOLIB_ERR_INVALID_BANDWIDTH) {
    Serial.println(F("Selected bandwidth is invalid for this module!"));
  }

  // set spreading factor (original 10)
  if (radio.setSpreadingFactor(9) == RADIOLIB_ERR_INVALID_SPREADING_FACTOR) {
    Serial.println(F("Selected spreading factor is invalid for this module!"));
  }

  // set coding rate (original 6)
  if (radio.setCodingRate(7) == RADIOLIB_ERR_INVALID_CODING_RATE) {
    Serial.println(F("Selected coding rate is invalid for this module!"));
  }

  // set LoRa sync word (original 0xAB)
  if (radio.setSyncWord(0x12) != RADIOLIB_ERR_NONE) {
    Serial.println(F("Unable to set sync word!"));
  }

  // set output power (original 22 dBm) (accepted range is -17 - 22 dBm)
  if (radio.setOutputPower(13) == RADIOLIB_ERR_INVALID_OUTPUT_POWER) {
    Serial.println(F("Selected output power is invalid for this module!"));
  }

  // set over current protection limit (original 140 mA) (accepted range is 45 - 240 mA)
  // NOTE: set value to 0 to disable overcurrent protection
  if (radio.setCurrentLimit(60) == RADIOLIB_ERR_INVALID_CURRENT_LIMIT) {
    Serial.println(F("Selected current limit is invalid for this module!"));
  }

  // set LoRa preamble length (original 15 symbols) (accepted range is 0 - 65535)
  if (radio.setPreambleLength(8) == RADIOLIB_ERR_INVALID_PREAMBLE_LENGTH) {
    Serial.println(F("Selected preamble length is invalid for this module!"));
  }

  // disable CRC
  if (radio.setCRC(false) == RADIOLIB_ERR_INVALID_CRC_CONFIGURATION) {
    Serial.println(F("Selected CRC is invalid for this module!"));
  }

  // Set TCXO voltage (original 3.0V)
  if (radio.setTCXO(1.6) == RADIOLIB_ERR_INVALID_TCXO_VOLTAGE) {
    Serial.println(F("Selected TCXO voltage is invalid for this module!"));
  }

  // Set use DIO2 as RF switch.
  if (radio.setDio2AsRfSwitch() != RADIOLIB_ERR_NONE) {
    Serial.println(F("Failed to set DIO2 as RF switch!"));
  }
}

