// Tests for the hardware-independent parts. They run on a PC, not on the relay.
// From a Visual Studio developer prompt in the repository root:
//   cl /nologo /EHsc /std:c++17 /Iinclude /Fe:%TEMP%\rltest.exe /Fo:%TEMP%\ test\host\test_logic.cpp && %TEMP%\rltest.exe
#include <cstdio>
#include <initializer_list>
#include "relay_logic.h"

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { failures++; printf("FAIL line %d: %s\n", __LINE__, #cond); } } while (0)

static void testCounter() {
    CHECK(!isCounterValid(100, 100)); // repeated message
    CHECK(!isCounterValid(100, 99));
    CHECK(!isCounterValid(100, 0));   // counter missing
    CHECK(isCounterValid(100, 101));
    CHECK(isCounterValid(100, 100 + COUNTER_WINDOW));
    CHECK(!isCounterValid(100, 101 + COUNTER_WINDOW));
    CHECK(isCounterValid(0xFFFFFFF0u, 0xFFFFFFFFu));
    CHECK(!isCounterValid(0xFFFFFFF0u, 5));
}

static void testClients() {
    const uint8_t car[6] = {1, 2, 3, 4, 5, 6}, other[6] = {1, 2, 3, 4, 5, 7};
    Client c[3] = {};
    memcpy(c[0].mac, car, 6); strcpy(c[0].name, "REMOTE-1-1");
    memcpy(c[1].mac, car, 6); strcpy(c[1].name, "REMOTE-1-2");
    CHECK(findClient(c, 2, car, "REMOTE-1-1") == 0);
    CHECK(findClient(c, 2, car, "REMOTE-1-2") == 1);  // second button of the same remote
    CHECK(findClient(c, 2, car, "RENAMED") == 0);
    CHECK(findClient(c, 2, car, nullptr) == 0);
    CHECK(findClient(c, 2, other, "REMOTE-1-1") == -1); // right name, wrong device
    CHECK(findClient(c, 0, car, "REMOTE-1-1") == -1);
    CHECK(findPairedButton(c, 1, car, "REMOTE-1-2") == -1); // new button gets its own entry
    CHECK(findPairedButton(c, 2, car, "REMOTE-1-2") == 1);
    char longName[80]; memset(longName, 'x', 79); longName[79] = 0; // stored name is cut
    memcpy(c[2].mac, car, 6); memset(c[2].name, 'x', NAME_LENGTH - 1);
    CHECK(findPairedButton(c, 3, car, longName) == 2);
}

static void testTimer() {
    Timer t;
    CHECK(!t.isActive() && !t.isExpired(1000));
    for (uint32_t start : {0u, 5000u, 0xFFFFFF00u, 0xFFFFFFFFu}) { // the last ones wrap around
        t.start(start, 500);
        CHECK(t.isActive() && !t.isExpired(start) && !t.isExpired(start + 499));
        CHECK(t.isExpired(start + 500) && t.isExpired(start + 5000));
        t.stop();
        CHECK(!t.isActive() && !t.isExpired(start + 500));
    }
}

int main() {
    testCounter();
    testClients();
    testTimer();
    printf(failures ? "%d checks FAILED\n" : "all checks passed\n", failures);
    return failures ? 1 : 0;
}
