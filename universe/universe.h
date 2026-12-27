// Universe (Core Design, 1994): what is this game's own, and not the machine's.
#pragma once
#include <string>
#include "../amiga/amiga.h"
#include "../amiga/cdaudio.h"
#include "../amiga/disc.h"

struct Universe {
    Amiga& m;
    const Disc& disc;
    bool verbose = false;
    CdAudio cd;

    Universe(Amiga& machine, const Disc& d) : m(machine), disc(d), cd(d) {}
    // what AmigaDOS and the first half of `loader` do; the CPU is left at the rest of it
    bool boot(std::string& err);

private:
    void cd_driver();                // the intro's CD-ROM driver, by its command number
};
