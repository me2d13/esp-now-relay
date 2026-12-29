#include <Arduino.h>
#include "relay.h"
#include "esp-now.h"
#include "config.h"
#include "pers-state.h"
#include <ArduinoJson.h>
#include "relay_logic.h"
#include "version.h"


const uint8_t relayPins[RELAY_NUMBER] = {D5, D6};
static Timer pushTimers[RELAY_NUMBER];

void setRelayState(int index, int state, const JsonDocument* meta = NULL);

void sendPingResponse()
{
  JsonDocument doc;
  doc["log"] = "pong";
  doc["from"] = MY_NAME;
  doc["free_heap"] = ESP.getFreeHeap();
  doc["uptime"] = millis() / 1000;
  doc["version"] = SW_VERSION;
  uint8_t gatewayMac[] = GATEWAY_MAC;
  sendJsonDocumentToEspNow(doc, gatewayMac);
}

void relayMessageHandler(JsonDocument &doc, uint8_t *mac)
{
  // Handle ping from gateway
  int ping = doc["ping"] | 0;
  if (ping == 1) {
    if (!isFromGateway(mac)) {
      Serial.println("Ping from unknown sender, ignoring");
      return;
    }
    Serial.println("Ping received, sending pong");
    sendPingResponse();
    return;
  }

  // Only messages that switch a relay continue here. Pairing messages contain "channel" too.
  if (doc["state"].isNull() && doc["push"].isNull()) return;

  int channel = doc["channel"] | 0;
  if (channel < 1 || channel > RELAY_NUMBER) {
    Serial.println("Missing or invalid channel, ignoring");
    return;
  }

  JsonDocument meta;
  if (isFromGateway(mac)) {
    meta["from"] = "gateway";
  } else {
    const int index = findClient(state.clients, state.clientCount, mac, doc["from"]);
    if (index < 0) {
      Serial.println("Relay message from unknown sender, ignoring");
      return;
    }
    Client &client = state.clients[index];
    meta["from"] = client.name;
    const uint32_t incomingCounter = doc["counter"] | 0U;
    if (!isCounterValid(client.counter, incomingCounter)) {
      // make message also as String to be sent out
      String message = "Invalid counter value " + String(incomingCounter) + " from client, expected between "
        + String(client.counter + 1) + " and " + String(client.counter + COUNTER_WINDOW);
      Serial.println(message);
      meta["error"] = message;
      uint8_t gatewayMac[] = GATEWAY_MAC;
      sendJsonDocumentToEspNow(meta, gatewayMac);
      return;
    }
    client.counter = incomingCounter;
    state.requestSave();
    meta["battery"] = doc["battery"];
  }

  const int relayIndex = channel - 1;
  const int newState = doc["state"] | 99;
  if (newState == 0 || newState == 1) {
    if (newState == 0) pushTimers[relayIndex].stop();
    setRelayState(relayIndex, newState, &meta);
  }
  const int push = doc["push"] | 0;
  if (push > 1) {
    pushTimers[relayIndex].start(millis(), push);
    setRelayState(relayIndex, 1, &meta);
  }
}

void setupRelayPins() {
  for (int i = 0; i < RELAY_NUMBER; i++)
  {
    // Level first, then output. The other way round the relay would get a short "on" pulse.
    digitalWrite(relayPins[i], HIGH);
    pinMode(relayPins[i], OUTPUT);
  }
}

void setupRelay() {
  addMessageHandler(relayMessageHandler);
}

void sendRelayStateToEspNow(int index, int state, const JsonDocument* meta = NULL)
{
  JsonDocument doc;
  doc["index"] = index;
  doc["state"] = state;
  if (meta != NULL)
  {
    JsonObject metaOutputObject = doc["meta"].to<JsonObject>();
    JsonObjectConst metaInputObject = meta->as<JsonObjectConst>();
    // add every element from meta to doc
    for (JsonPairConst kv : metaInputObject)
    {
      metaOutputObject[kv.key().c_str()] = kv.value();
    }
  }
  uint8_t gatewayMac[] = GATEWAY_MAC;
  sendJsonDocumentToEspNow(doc, gatewayMac);
}

void setRelayState(int index, int state, const JsonDocument* meta)
{
  if (index < 0 || index >= RELAY_NUMBER)
    return;
  if (state != 0 && state != 1)
    return;
  digitalWrite(relayPins[index], state ? LOW : HIGH);
  sendRelayStateToEspNow(index+1, state, meta);
}

void loopRelay() {
  // check if release time for some relay is set and reached
  for (int i = 0; i < RELAY_NUMBER; i++)
  {
    if (pushTimers[i].isExpired(millis()))
    {
      pushTimers[i].stop();
      setRelayState(i, 0, NULL);
    }
  }
}

bool isPushActive() {
  for (int i = 0; i < RELAY_NUMBER; i++)
  {
    if (pushTimers[i].isActive()) return true;
  }
  return false;
}
