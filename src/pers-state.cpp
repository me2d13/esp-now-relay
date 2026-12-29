#include <Arduino.h>
#include "pers-state.h"
#include <ArduinoJson.h>
#include <LittleFS.h>
#include "esp-now.h"
#include "config.h"

#define PERS_STATE_FILE "/state.json"
#define PERS_STATE_TEMP_FILE "/state.tmp"
#define MAX_SAVE_DELAY_MS 5000

PersState state;

void stateMessageHandler(JsonDocument &doc, uint8_t *mac) {
    int otaMsParam = doc["otaMs"] | 0;
    if (otaMsParam > 0) {
        // This mode stops gate control, so only the gateway may start it
        if (!isFromGateway(mac)) {
            Serial.println("OTA request from unknown sender, ignoring");
            return;
        }
        Serial.print("OTA requested for ");
        Serial.print(otaMsParam);
        Serial.println("ms. Writing to state...");
        state.otaMs = otaMsParam;
        state.saveState();
        Serial.println("Restarting...");
        ESP.restart();
    }
}

void setupPersStateAndReadState()
{
    state.lastIp[0] = '\0';
    addMessageHandler(stateMessageHandler);
    if (!LittleFS.begin())
    {
        Serial.println("Failed to mount file system");
        return;
    }
    Serial.println("File system mounted");
    if (!LittleFS.exists(PERS_STATE_FILE))
    {
        Serial.println("State file does not exist");
        return;
    }
    Serial.println("State file exists");
    state.loadState();
}

void PersState::loadState()
{
    File file = LittleFS.open(PERS_STATE_FILE, "r");
    if (!file)
    {
        Serial.println("Failed to open state file for reading");
        return;
    }
    JsonDocument stateDocument;
    DeserializationError error = deserializeJson(stateDocument, file);
    if (error)
    {
        Serial.println("Failed to read state file");
        file.close();
        return;
    }
    state.otaMs = stateDocument["otaMs"];
    // read last ip
    strlcpy(state.lastIp, stateDocument["lastIp"] | "", sizeof(state.lastIp));

    // read clients
    int clientCount = 0;
    for (JsonObject clientJson : stateDocument["clients"].as<JsonArray>()) {
        uint32_t counter = clientJson["counter"];
        const char* name = clientJson["name"] | "";
        const char* macStr = clientJson["mac"] | "";
        if (clientCount < MAX_CLIENTS) {
            Client *client = &state.clients[clientCount];
            client->counter = counter;
            strlcpy(client->name, name, sizeof(client->name));
            int parts = sscanf(macStr, "%hhx:%hhx:%hhx:%hhx:%hhx:%hhx", &client->mac[0], &client->mac[1], &client->mac[2], &client->mac[3], &client->mac[4], &client->mac[5]);
            if (parts != 6) continue; // damaged entry
            client->channel = clientJson["channel"];
            clientCount++;
        }
    }
    state.clientCount = clientCount;
    Serial.print("State loaded from file with ");
    Serial.print(clientCount);
    Serial.println(" clients");
    file.close();
}

String mac2string(uint8_t *mac)
{
    char macStr[18];
    snprintf(macStr, sizeof(macStr), "%02x:%02x:%02x:%02x:%02x:%02x", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    return String(macStr);
}

bool PersState::saveState()
{
    savePending = false;
    JsonDocument stateDocument;
    stateDocument["lastIp"] = lastIp;
    stateDocument["otaMs"] = otaMs;
    JsonArray clients = stateDocument["clients"].to<JsonArray>();
    for (int i = 0; i < clientCount; i++)
    {
        JsonObject client = clients.add<JsonObject>();
        client["name"] = this->clients[i].name;
        client["counter"] = this->clients[i].counter;
        client["mac"] = mac2string(this->clients[i].mac);
        client["channel"] = this->clients[i].channel;
    }

    // Write a new file and swap it in one step. If the power fails, the old file stays valid.
    const size_t expected = measureJson(stateDocument);
    File file = LittleFS.open(PERS_STATE_TEMP_FILE, "w");
    const size_t written = file ? serializeJson(stateDocument, file) : 0;
    file.close();
    if (written != expected || !LittleFS.rename(PERS_STATE_TEMP_FILE, PERS_STATE_FILE))
    {
        Serial.println("Failed to write state file");
        return false;
    }
    Serial.println("State written to file");
    return true;
}

void loopPersState(bool busy)
{
    static unsigned long pendingSinceMs = 0;
    static bool wasPending = false;
    if (!state.savePending)
    {
        wasPending = false;
        return;
    }
    if (!wasPending)
    {
        wasPending = true;
        pendingSinceMs = millis();
    }
    if (busy && millis() - pendingSinceMs < MAX_SAVE_DELAY_MS) return;

    if (!state.saveState())
    {
        JsonDocument doc;
        doc["log"] = "State could not be saved";
        uint8_t gatewayMac[] = GATEWAY_MAC;
        sendJsonDocumentToEspNow(doc, gatewayMac);
    }
}

// in constructor, reset clients memory to block of zeros
PersState::PersState()
{
    clientCount = 0;
    for (int i = 0; i < MAX_CLIENTS; i++)
    {
        memset(&clients[i], 0, sizeof(Client));
    }
}