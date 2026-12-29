// Every scene of the game, by the engine's own way of going to one: a picture of each, and what went wrong.
// The way to the first room is played once; each scene starts from a copy of the machine there.  It is a new
// game's state in every room, so what the story has changed by then is not seen.
//   scenes DISC.cue OUT [FIRST LAST [FRAMES]]
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include "../cd32kit/png.h"
#include "../universe/universe.h"

static constexpr int SCENES = 58;
static constexpr uint32_t SCENE = 0x80400 + 0x120D8 + 0x5A0;       // code.prg's variable

int main(int argc, char** argv) {
    if (argc < 3) { fprintf(stderr, "scenes DISC.cue OUT [FIRST LAST [FRAMES]]\n"); return 2; }
    const int first = argc > 4 ? atoi(argv[3]) : 0, last = argc > 4 ? atoi(argv[4]) : SCENES - 1, frames = argc > 5 ? atoi(argv[5]) : 500;
    Disc disc;
    std::string err;
    if (!disc.open(argv[1], err)) { fprintf(stderr, "%s\n", err.c_str()); return 1; }
    Amiga m;
    Universe game(m, disc);
    game.mouse = true;
    if (!game.boot(err)) { fprintf(stderr, "%s\n", err.c_str()); return 1; }
    std::filesystem::create_directories(argv[2]);

    static const struct { uint64_t from, to; uint32_t pad; } way[] = {
        {1150, 1170, PAD_RW | PAD_FF}, {1700, 1706, PAD_RED}, {1850, 1856, PAD_BLUE}, {2100, 2106, PAD_BLUE},
        {2250, 2256, PAD_RED}, {2400, 2406, PAD_RED}};
    while (m.frame < 2480) {
        m.pad = 0;
        for (const auto& w : way) if (m.frame >= w.from && m.frame < w.to) m.pad |= w.pad;
        m.run_frame();
    }
    const Amiga there = m;                                   // its CPU goes on pointing at m's RAM, which stays where it is
    int bad = 0;
    for (int s = first; s <= last; s++) {
        m = there;
        game.ms = {};
        game.go_to(s);
        bool alive = true;
        for (int f = 0; f < frames && alive; f++) {
            alive = m.run_frame();
        }
        std::vector<uint32_t> px(size_t(Amiga::VIEW_W / 2) * Amiga::VIEW_H);
        for (int y = 0; y < Amiga::VIEW_H; y++)
            for (int x = 0; x < Amiga::VIEW_W / 2; x++)
                px[size_t(y) * (Amiga::VIEW_W / 2) + size_t(x)] = m.fb[size_t(Amiga::VIEW_Y + y) * Amiga::FB_W + Amiga::VIEW_X + size_t(x) * 2];
        char name[32];
        snprintf(name, sizeof name, "/scene%02d.png", s);
        if (!png_write(std::string(argv[2]) + name, px.data(), Amiga::VIEW_W / 2, Amiga::VIEW_H, Amiga::VIEW_W / 2)) { fprintf(stderr, "cannot write the pictures\n"); return 1; }
        const int now = int(m.long_at(SCENE) >> 16);
        printf("scene %2d: now in %2d, pc $%06X%s\n", s, now, m.cpu.pc, alive ? "" : "  THE CPU HAS HALTED");
        fflush(stdout);
        if (!alive) bad++;
    }
    return bad ? 1 : 0;
}
