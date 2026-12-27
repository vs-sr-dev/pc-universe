// Clicks shorter than a frame, quick pairs and long presses, as the game will see them.
#include <cstdio>
#include <string>
#include "../universe/click.h"

// one character a frame: p press, r release, b both, . nothing; the answer is # down, - up
static std::string play(const std::string& s) {
    Click c;
    std::string out;
    for (char e : s) {
        if (e == 'p' || e == 'b') c.press();
        if (e == 'r' || e == 'b') c.release();
        out += c.frame() ? '#' : '-';
    }
    return out;
}

int main() {
    const char* cases[][2] = {
        {"b...........", "######------"},                 // a tap within one frame
        {"p.r.........", "######------"},
        {"p.........r.", "##########--"},                 // a long press lasts as long as it lasts
        {"b.b...............", "######---######---"},     // a quick pair stays a pair
        {"............", "------------"}};
    int bad = 0;
    for (const auto& t : cases)
        if (const std::string got = play(t[0]); got != t[1]) { printf("FAILED %s: %s, not %s\n", t[0], got.c_str(), t[1]); bad = 1; }
    if (!bad) puts("click: ok");
    return bad;
}
