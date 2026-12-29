#include <Arduino.h>
#include "config.h"
#include <ArduinoJson.h>
#include "esp-now.h"
#include "relay.h"
#include "crypto.h"
#include "pers-state.h"
#include "wifi-ota.h"
#include "pairing.h"
#include "led.h"
#include "relay_logic.h"
#include "version.h"

#define DEBUG 1

#define MAX_OTA_MS (10UL * 60 * 1000) // the gate cannot be controlled meanwhile

static Timer otaTimer;
unsigned long lastBlickMilis = 0;

void otaSetup(unsigned long ms) {
  ms = min(ms, MAX_OTA_MS);
  Serial.printf("OTA requested for %lu ms\n", ms);
  // Forget the request first: whatever happens next, the following start is a normal one
  state.otaMs = 0;
  state.saveState();

  if (!connectWifi()) {
    strlcpy(state.lastIp, "Can't connect", sizeof(state.lastIp));
    state.saveState();
    delay(1000);
    ESP.restart();
    return;
  }
  setupOTA();
  getIp(state.lastIp);
  Serial.print("Connected, my IP: ");
  Serial.println(state.lastIp);
  state.saveState();
  otaTimer.start(millis(), ms);
}

void regularSetup() {
  Serial.println("Starting in esp-now mode...");
  setupLed();
  setupRelay();
  Serial.println("Starting ESP-NOW...");
  setupEspNow();
  // add message handler for led control as lambda function
  addMessageHandler([](JsonDocument &doc, uint8_t *mac) {
    blickTimes(doc["blickTimes"] | 0);
  });
  addMessageHandler([](JsonDocument &doc, uint8_t *mac) {
    const char *echoValue = doc["echo"];
    if (echoValue != nullptr) {
      Serial.print("Echo request: ");
      Serial.println(echoValue);
      JsonDocument response;
      response["log"] = "echo response";
      response["echo"] = echoValue;
      uint8_t gatewayMac[] = GATEWAY_MAC;
      sendJsonDocumentToEspNow(response, gatewayMac);
    }
  });
  setupPairing();
  // send alive message to gateway with last IP
  JsonDocument doc;
  doc["from"] = MY_NAME;
  doc["ota_ip"] = state.lastIp;
  doc["mac_address"] = getMacAddress();
  doc["version"] = SW_VERSION;
  doc["reset"] = ESP.getResetReason();
  doc["clients"] = state.clientCount;
  uint8_t gatewayMac[] = GATEWAY_MAC;
  sendJsonDocumentToEspNow(doc, gatewayMac);
}

void setup()
{
  // First of all, so the relays can't switch on during start-up
  setupRelayPins();
  // initialize serial for debugging
  Serial.begin(115200);
  if (DEBUG) {
    delay(1000);
    Serial.println("Setup started, debug mode");
  }
  setupPersStateAndReadState();
  int ms = state.otaMs;
  if (ms > 0) {
    otaSetup(ms);
  } else {
    regularSetup();
  }
}

void loop()
{
  // check if OTA is in progress
  if (otaTimer.isActive())
  {
    handleOta();
    if (otaTimer.isExpired(millis()))
    {
      Serial.println("OTA time passed, restarting...");
      ESP.restart();
    }
  } else {
    unsigned long currentMillis = millis();
    if (currentMillis - lastBlickMilis >= 60000)
    {
      lastBlickMilis = currentMillis;
      blickTimes(1);
    }
    loopEspNow();
    loopRelay();
    loopLed();
    isPairing();
    // Writing flash takes a while, so not in the middle of a push
    loopPersState(isPushActive());
  }
}
