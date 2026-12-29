#include "esp-now.h"
#include <ESP8266WiFi.h>
#include <espnow.h>
#include "config.h"
#include "crypto.h"

#define MAX_MESSAGE_SIZE 250
#define RX_QUEUE_LENGTH 6
#define ESPNOW_CHANNEL 1

// The receive callback runs inside the Wi-Fi system code, where writing flash or waiting is not
// allowed. It only stores the message here, loopEspNow() does the work.
struct ReceivedMessage {
    uint8_t mac[6];
    uint8_t length;
    uint8_t data[MAX_MESSAGE_SIZE];
};
static ReceivedMessage rxQueue[RX_QUEUE_LENGTH];
static volatile uint8_t rxWrite = 0;
static volatile uint8_t rxRead = 0;

// array of up to 5 message handlers
void (*messageHandlers[5])(JsonDocument &doc, uint8_t *mac);
int messageHandlerCount = 0;

void onDataSent(uint8_t *mac, uint8_t sendStatus);
void onDataRecv(uint8_t *mac, uint8_t *incomingData, uint8_t len);

void setupEspNow() {
    WiFi.persistent(false);
    WiFi.setAutoReconnect(false); // connecting to Wi-Fi would move the radio to another channel
    WiFi.mode(WIFI_STA);
    WiFi.setSleepMode(WIFI_NONE_SLEEP); // always listen
    wifi_set_channel(ESPNOW_CHANNEL);
    if (esp_now_init() != 0) {
        Serial.println("Error initializing ESP-NOW");
        // wait 1 minute and reboot
        delay(60000);
        ESP.restart();
        return;
    }
    // Once ESPNow is successfully Init, we will register for recv CB to
    // get recv packer info
    esp_now_set_self_role(ESP_NOW_ROLE_COMBO);
    esp_now_register_send_cb(onDataSent);
    esp_now_register_recv_cb(onDataRecv);
    uint8_t gatewayMac[] = GATEWAY_MAC;
    esp_now_add_peer(gatewayMac, ESP_NOW_ROLE_COMBO, ESPNOW_CHANNEL, NULL, 0);
    Serial.println("Gw peer added");
}

bool isFromGateway(const uint8_t *mac) {
    const uint8_t gatewayMac[] = GATEWAY_MAC;
    return memcmp(mac, gatewayMac, 6) == 0;
}

// Callback when data is sent
void onDataSent(uint8_t *mac_addr, uint8_t sendStatus) {
    Serial.println(sendStatus == 0 ? "Last espnow send status: Delivery success"
                                   : "Last espnow send status: Delivery fail");
}

void addMessageHandler(void (*handler)(JsonDocument &doc, uint8_t *mac)) {
    if (messageHandlerCount < 5) {
        messageHandlers[messageHandlerCount] = handler;
        messageHandlerCount++;
    }
}

void onDataRecv(uint8_t *mac, uint8_t *incomingData, uint8_t len) {
    const uint8_t next = (rxWrite + 1) % RX_QUEUE_LENGTH;
    if (len == 0 || len > MAX_MESSAGE_SIZE || next == rxRead) return; // invalid or queue full
    ReceivedMessage &message = rxQueue[rxWrite];
    memcpy(message.mac, mac, 6);
    message.length = len;
    memcpy(message.data, incomingData, len);
    rxWrite = next;
}

static void processMessage(ReceivedMessage &message) {
    char text[MAX_MESSAGE_SIZE + 1];
    if (ENABLE_ENCRYPTION) {
        if (!aes_decrypt(message.data, message.length, text)) {
            Serial.println("Message too short, ignored");
            return;
        }
    } else {
        memcpy(text, message.data, message.length);
        text[message.length] = '\0';
    }

    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, text);
    if (error) {
        Serial.print(F("deserializeJson() failed: "));
        Serial.println(error.c_str());
        return;
    }
    Serial.print("Received: ");
    Serial.println(text);
    for (int i = 0; i < messageHandlerCount; i++) {
        messageHandlers[i](doc, message.mac);
    }
}

void loopEspNow() {
    if (rxRead == rxWrite) return;
    processMessage(rxQueue[rxRead]);
    rxRead = (rxRead + 1) % RX_QUEUE_LENGTH;
}

void sendJsonDocumentToEspNow(JsonDocument &doc, uint8_t *mac) {
    String text;
    serializeJson(doc, text);
    Serial.print("Sending: ");
    Serial.println(text);
    byte dataBytes[MAX_MESSAGE_SIZE];
    int length = messageToByteArray(text.c_str(), dataBytes, ENABLE_ENCRYPTION);
    if (length > 0 && esp_now_send(mac, dataBytes, length) != 0) {
        Serial.println("esp_now_send failed");
    }
}
