#pragma once

// Lets the CPU slow down while nothing needs it ("power": {"save": true}). Call at start and after every rehash.
void power_apply();
// The lowest CPU speed in use: 40 MHz while saving, else the top speed
int power_min_mhz();
// Holds full speed while it lives (firmware updates: the same conditions as with saving off)
struct FullSpeed {
    FullSpeed();
    ~FullSpeed();
};
