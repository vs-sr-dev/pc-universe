// A mouse button as the game can read it.  It looks at the button once in two or three frames, and a
// quick click or a tap on a touchpad can be over by then: each press is held for a few frames, and
// two quick ones stay two.
#pragma once

struct Click {
    static constexpr int HOLD = 6, GAP = 3;      // frames
    void press() { waiting++; real = true; }
    void release() { real = false; }
    // whether it is down in the next frame
    bool frame() {
        if (down) {
            held++;
            if (held >= HOLD && (!real || waiting)) { down = false; held = 0; }
        } else if (++held >= GAP && waiting) {
            waiting--;
            down = true;
            held = 0;
        }
        return down;
    }
    void clear() { *this = Click(); }

private:
    int waiting = 0, held = GAP;
    bool real = false, down = false;
};
