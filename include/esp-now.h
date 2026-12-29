#pragma once

#include <ArduinoJson.h>

void setupEspNow();
// Handle received messages - call from every loop()
void loopEspNow();
bool isFromGateway(const uint8_t *mac);
void addMessageHandler(void (*handler)(JsonDocument &doc, uint8_t *mac));
void sendJsonDocumentToEspNow(JsonDocument &doc, uint8_t *mac);