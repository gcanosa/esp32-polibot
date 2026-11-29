#pragma once

// A button that acts once it has been held down long enough. No ESP-IDF, so it can be tested on a PC.
#include <cstdint>

class HoldButton {
public:
    // Called with every reading; true once per press. A button that was never seen released does
    // nothing, so one that is stuck or shorted to ground cannot act.
    bool step(bool pressed, int64_t now_ms, int64_t hold_ms) {
        if (!pressed) {
            released_ = true;
            since_ = -1;
            return false;
        }
        if (!released_) return false;
        if (since_ < 0) since_ = now_ms;
        if (now_ms - since_ < hold_ms) return false;
        released_ = false;
        return true;
    }

private:
    bool released_ = false;
    int64_t since_ = -1;
};
