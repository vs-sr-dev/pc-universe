// Universe (Core Design, 1994): what is this game's own, and not the machine's.
#pragma once
#include <filesystem>
#include <functional>
#include <string>
#include "../cd32kit/amiga.h"
#include "../cd32kit/cdaudio.h"
#include "../cd32kit/disc.h"

struct Universe {
    Amiga& m;
    const Disc& disc;
    bool verbose = false;
    CdAudio cd;
    // The computers' mouse, which the console's version left out.  The engine still walks to where
    // the pointer clicks (code.prg $580E), but nothing raises the flag it waits for: the routine that
    // read the mouse ($3552) is on the disc and never called, and does not fit the pad's one any more.
    bool mouse = false;
    struct MouseState {
        uint8_t mouse_x = 0, mouse_y = 0;        // the counters, as last read
        bool mouse_down = false;
        // The game moves the pointer itself: in a menu, all the time, to the item the pad has chosen.
        // While the mouse is what was used last, the pointer stays where the mouse has put it.
        bool mouse_leads = false;
        int pointer_x = 0, pointer_y = 0;
        int click = 0;                           // frames a click still waits for the engine to take it
        bool walking = false;                    // Boris is on his way to where a click has sent him
    } ms;

    // Saves as files, where the console has the one in its memory.  With `pick` set, each time the game
    // saves or loads it is asked for the file: an empty path is a change of mind, and nothing happens.
    // A file is a whole console memory, and the game's own code still writes and reads what is in it.
    std::function<std::filesystem::path(bool saving, int scene)> pick;

    Universe(Amiga& machine, const Disc& d) : m(machine), disc(d), cd(d) {}
    // for tests: to a scene (0-57) by one of its entrances, as soon as the game is in its main loop
    void go_to(int scene, int entrance = 0) { going_to = scene; going_by = entrance; }
    // the mouse's buttons, which are also the pad's red and blue; after setting m.pad
    void buttons(bool left, bool right) {
        m.mouse_left = left;
        m.mouse_right = right;
        if (left) m.pad |= PAD_RED;
        if (right) m.pad |= PAD_BLUE;
    }
    // what AmigaDOS and the first half of `loader` do; the CPU is left at the rest of it
    bool boot(std::string& err);

private:
    int going_to = -1, going_by = 0;
    std::filesystem::path file;      // what `pick` has answered, until the game is done with it
    std::vector<uint8_t> memory;     // the console's, to go back to if it cannot be done
    bool not_loaded = false;
    bool memory_call();              // before the game saves or loads
    void memory_done(bool saving);   // and after
    void mouse_frame();              // after the game has read the pad, each frame
    void walk_step();                // before the game takes the next step of a walk
    void cd_driver();                // the intro's CD-ROM driver, by its command number
};
