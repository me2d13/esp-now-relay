#pragma once

// Rules for commands from paired remotes. No Arduino dependencies, so they can be unit tested.

#include <stdint.h>
#include <string.h>
#include "pers-state.h"

// How far a remote's counter may run ahead, i.e. how many presses out of range are tolerated
#define COUNTER_WINDOW 500

// The counter must grow with every press, so a recorded message can't be used again
inline bool isCounterValid(uint32_t lastUsed, uint32_t incoming) {
    return incoming > lastUsed && incoming - lastUsed <= COUNTER_WINDOW;
}

// One remote has a separate pairing for each button. They share the MAC address and differ by name.
// Returns -1 if this button is not paired.
inline int findPairedButton(const Client *clients, int count, const uint8_t *mac, const char *name) {
    for (int i = 0; i < count; i++) {
        if (memcmp(mac, clients[i].mac, 6) == 0 && name != nullptr && strncmp(name, clients[i].name, NAME_LENGTH - 1) == 0) return i;
    }
    return -1;
}

// Same, but falls back to the first pairing with this MAC (remote renamed after pairing)
inline int findClient(const Client *clients, int count, const uint8_t *mac, const char *name) {
    const int exact = findPairedButton(clients, count, mac, name);
    if (exact >= 0) return exact;
    for (int i = 0; i < count; i++) {
        if (memcmp(mac, clients[i].mac, 6) == 0) return i;
    }
    return -1;
}

// Time limit that keeps working when millis() starts again from zero after 49 days
class Timer {
public:
    void start(uint32_t now, uint32_t durationMs) {
        m_start = now;
        m_duration = durationMs;
        m_active = true;
    }
    void stop() { m_active = false; }
    bool isActive() const { return m_active; }
    bool isExpired(uint32_t now) const { return m_active && now - m_start >= m_duration; }

private:
    uint32_t m_start = 0;
    uint32_t m_duration = 0;
    bool m_active = false;
};
