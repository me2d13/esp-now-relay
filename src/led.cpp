#include <Arduino.h>
#include "led.h"
#include "config.h"
#include "pairing.h"

#define BLINK_MS 100
#define MAX_BLINKS 100

static int remainingToggles = 0;
static unsigned long lastToggleMs = 0;

void setupLed() {
    digitalWrite(LED_PIN, HIGH);
    pinMode(LED_PIN, OUTPUT);
}

void blickTimes(int times) {
    if (times <= 0) return;
    remainingToggles = 2 * min(times, MAX_BLINKS);
    lastToggleMs = millis() - BLINK_MS;
}

void loopLed() {
    if (remainingToggles == 0 || millis() - lastToggleMs < BLINK_MS) return;
    lastToggleMs = millis();
    remainingToggles--;
    if (remainingToggles == 0) {
        digitalWrite(LED_PIN, isPairing() ? LOW : HIGH); // stays on while pairing
    } else {
        digitalWrite(LED_PIN, remainingToggles % 2 ? LOW : HIGH);
    }
}
