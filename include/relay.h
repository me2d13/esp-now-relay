#pragma once

#define RELAY_NUMBER 2

// Switch all relays off. Call as the very first thing after start.
void setupRelayPins();
void setupRelay();
void loopRelay();
// True while a relay is on for a limited time
bool isPushActive();
