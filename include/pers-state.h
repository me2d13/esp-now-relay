#pragma once

#include <stdint.h>

#define NAME_LENGTH 50
#define MAX_CLIENTS 10

void setupPersStateAndReadState();

struct Client
{
    uint8_t mac[6];
    uint32_t counter;
    char name[NAME_LENGTH];
    uint8_t channel;
};

class PersState
{
public:
    PersState();
    Client clients[MAX_CLIENTS];
    int otaMs = 0;
    char lastIp[16];
    int clientCount = 0;
    bool saveState();
    // Save a moment later from loopPersState()
    void requestSave() { savePending = true; }
    bool savePending = false;
    void loadState();
};

// Write requested changes. Waits while busy is true, but not forever.
void loopPersState(bool busy);

extern PersState state;
