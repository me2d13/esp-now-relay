#include <Arduino.h>
#include "pairing.h"
#include "esp-now.h"
#include "config.h"
#include "pers-state.h"
#include <ArduinoJson.h>
#include "relay.h"
#include "relay_logic.h"

static Timer pairingTimer;
int pairingChannel = -1;

bool isPairing() {
    if (pairingTimer.isExpired(millis())) {
        pairingTimer.stop();
        digitalWrite(LED_PIN, HIGH);
    }
    return pairingTimer.isActive();
}

void sendPairingResponse(Client *client, int id) {
    JsonDocument doc;
    doc["pairMagic"] = PAIRING_MAGIC;
    doc["counter"] = client->counter;
    doc["from"] = MY_NAME;
    doc["id"] = id;
    doc["channel"] = client->channel + 1;
    sendJsonDocumentToEspNow(doc, client->mac);
}

void fillClient(Client *client, JsonObject& parent, int index) {
    parent["name"] = client->name;
    parent["counter"] = client->counter;
    parent["index"] = index;
    parent["channel"] = client->channel + 1;
}

void sendNewPairingLog(Client *client, int index) {
    JsonDocument doc;
    doc["log"] = "New pairing";
    JsonObject clientObject = doc["client"].to<JsonObject>();
    fillClient(client, clientObject, index);
    uint8_t gatewayMac[] = GATEWAY_MAC;
    sendJsonDocumentToEspNow(doc, gatewayMac);
}

void processActualPairingMessage(JsonDocument &doc, uint8_t *mac) {
    // the caller has already checked the magic number
    const uint32_t counter = doc["counter"] | 0U;
    int id = doc["id"];
    const char *from = doc["from"] | "unknown";
    Serial.printf("Pairing request from %s, counter: %u, id: %d, current channel: %d\n",
                  from, (unsigned) counter, id, pairingChannel);

    // Pairing a known button again replaces its entry, otherwise the old one would still be used
    int index = findPairedButton(state.clients, state.clientCount, mac, from);
    if (index < 0) {
        if (state.clientCount >= MAX_CLIENTS) {
            Serial.println("Client list is full");
            return;
        }
        index = state.clientCount++;
    }
    Client *client = &state.clients[index];
    memcpy(client->mac, mac, 6);
    // The first press uses the same counter value as the pairing request
    client->counter = counter > 0 ? counter - 1 : 0;
    strlcpy(client->name, from, sizeof(client->name));
    client->channel = pairingChannel;
    state.requestSave();
    sendPairingResponse(client, id);
    sendNewPairingLog(client, index);
}

void sendPairedClients() {
    Serial.print("Sending ");
    Serial.print(state.clientCount);
    Serial.println(" paired clients");
    // send list of paired clients to gateway - one message per each client
    for (int i = 0; i < state.clientCount; i++) {
        Client *client = &state.clients[i];
        JsonDocument doc;
        doc["log"] = "Paired client";
        JsonObject clientObject = doc["client"].to<JsonObject>();
        fillClient(client, clientObject, i);
        uint8_t gatewayMac[] = GATEWAY_MAC;
        sendJsonDocumentToEspNow(doc, gatewayMac);
        delay(100); // not nice but who cares, this will be used with hands on
    }
}

void unpairClient(JsonDocument &doc) {
    int index = doc["index"] | -1;
    if (index >= 0 && index < state.clientCount) {
        for (int i = index; i < state.clientCount - 1; i++) {
            state.clients[i] = state.clients[i + 1];
        }
        state.clientCount--;
        state.requestSave();
        Serial.print("Client at index ");
        Serial.print(index);
        Serial.println(" unpaired");
    } else if (index == -1) {
        state.clientCount = 0;
        memset(state.clients, 0, sizeof(state.clients));
        state.requestSave();
        Serial.println("All clients unpaired");
    } else {
        Serial.println("Invalid index to unpair");
    }
}

void pairingMessageHandler(JsonDocument &doc, uint8_t *mac) {
    int pairMs = doc["pairMs"] | 0;
    // message to start pairing
    if (pairMs > 0) {
        if (!isFromGateway(mac)) {
            Serial.println("Pairing request from unknown sender");
            return;
        }
        int channel = doc["channel"] | 0;
        if (channel < 1 || channel > RELAY_NUMBER) {
            Serial.println("Pairing channel missing or invalid, request ignored");
            return;
        }
        Serial.print("Pairing requested for ");
        Serial.print(pairMs);
        Serial.print("ms ");
        Serial.print("on channel ");
        Serial.println(channel);
        pairingTimer.start(millis(), pairMs);
        pairingChannel = channel - 1;
        digitalWrite(LED_PIN, LOW);
    }
    // pairing messages
    int pairMagic = doc["pairMagic"] | 0;
    if (pairMagic == PAIRING_MAGIC) {
        int id = doc["id"] | -1;
        if (id >= 0) {
            if (isPairing()) {
                processActualPairingMessage(doc, mac);
            } else {
                Serial.println("Pairing message received outside pairing interval");
            }
        } else {
            // The list of remotes may be read and changed only by the gateway
            if (!isFromGateway(mac)) {
                Serial.println("Pairing action from unknown sender");
                return;
            }
            const char *action = doc["action"] | "";
            if (strcmp(action, "list") == 0) {
                sendPairedClients();
            } else if (strcmp(action, "unpair") == 0) {
                unpairClient(doc);
            }
        }
    }
}

void setupPairing() {
    addMessageHandler(pairingMessageHandler);
}