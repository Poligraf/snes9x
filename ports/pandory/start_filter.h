// The cabinet's Start keys (1 and 2), frame by frame. Pure: the clock is the frames it is stepped with.
//  * 1 and 2 pressed together open and close the menu.
//  * Cabinets without Select: a tap of Start is Start, holding it is Select (can be turned off in the menu).
#pragma once

namespace pandory {

// What the game gets from one player's Start key this frame
struct StartOut {
    bool start, select;
};

class StartFilter {
public:
    static const int kHoldBack = 6; // plain mode: frames before Start, so that a chord's first key does nothing
    static const int kPulse = 5;    // the shortest Start or Select the game gets
    static const int kLong = 36;    // hold mode: held this long (0.6 s), the key is Select

    // `holdSelect`: a tap is Start (given when the key is let go), holding the key is Select
    StartOut Step(bool down, bool holdSelect) {
        const bool pressed = down && !was_;
        was_ = down;
        StartOut out = {false, false};
        if (blocked_) {
            blocked_ = down;
            return out;
        }
        if (pressed) {
            age_ = 0;
            tap_ = long_ = 0;
        }
        if (!holdSelect) {
            if (age_ < 0) return out;
            const int age = age_++;
            if (age < kHoldBack) return out;
            out.start = down || age < kHoldBack + kPulse;
            if (!out.start) age_ = -1;
            return out;
        }
        if (age_ >= 0) {
            if (down) {
                if (age_ >= kLong) {
                    out.select = true;
                    long_++;
                } else {
                    age_++;
                }
                return out;
            }
            // let go
            if (long_ == 0) tap_ = kPulse;                        // a tap: Start
            else if (long_ < kPulse) long_tail_ = kPulse - long_; // a barely-long press: finish the Select
            age_ = -1;
        }
        if (tap_ > 0) {
            tap_--;
            out.start = true;
        }
        if (long_tail_ > 0) {
            long_tail_--;
            out.select = true;
        }
        return out;
    }

    // The chord came (or the menu is open): what was pressed comes to nothing until the key is let go
    void Cancel() {
        age_ = -1;
        tap_ = long_ = long_tail_ = 0;
        blocked_ = true;
    }

private:
    int age_ = -1;
    int tap_ = 0, long_ = 0, long_tail_ = 0;
    bool was_ = false;
    bool blocked_ = false;
};

// Is this key-down the second of a 1+2 chord?
inline bool ChordDown(bool isStartKey, bool repeat, bool other, bool &latched) {
    if (!isStartKey || repeat || latched || !other) return false;
    latched = true;
    return true;
}
inline void ChordRelease(bool oneHeld, bool twoHeld, bool &latched) {
    if (!oneHeld && !twoHeld) latched = false;
}

} // namespace pandory
