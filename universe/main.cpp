// Universe: in a window, or with --frames without one, pressing buttons and saving pictures.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <set>
#include <sstream>
#include "universe.h"
#include "window.h"
#include "../amiga/png.h"

struct Press { uint64_t from, to; uint32_t button; };

static uint32_t button(const std::string& s) {
    static const std::pair<const char*, uint32_t> names[] = {
        {"red", PAD_RED}, {"blue", PAD_BLUE}, {"green", PAD_GREEN}, {"yellow", PAD_YELLOW}, {"play", PAD_PLAY},
        {"rw", PAD_RW}, {"ff", PAD_FF}, {"up", PAD_UP}, {"down", PAD_DOWN}, {"left", PAD_LEFT}, {"right", PAD_RIGHT}};
    for (const auto& n : names) if (s == n.first) return n.second;
    return 0;
}

static int usage() {
    fprintf(stderr, "universe DISC.cue [--nvram FILE] [--verbose]    play, in a window\n"
                    "universe DISC.cue --frames N [--snap N,N,...] [--every N] [--out DIR]\n"
                    "                  [--press FRAME+COUNT:BUTTON;...] [--nvram FILE] [--verbose]   without one\n"
                    "buttons: red blue green yellow play rw ff up down left right\n");
    return 2;
}

int main(int argc, char** argv) {
    std::string cue, nvram, out = ".";
    uint64_t frames = 0, every = 0;
    std::set<uint64_t> snaps;
    std::vector<Press> presses;
    bool verbose = false;
    for (int i = 1; i < argc; i++) {
        const std::string a = argv[i];
        const bool more = i + 1 < argc;
        if (a == "--verbose") verbose = true;
        else if (a == "--frames" && more) frames = strtoull(argv[++i], nullptr, 10);
        else if (a == "--every" && more) every = strtoull(argv[++i], nullptr, 10);
        else if (a == "--out" && more) out = argv[++i];
        else if (a == "--nvram" && more) nvram = argv[++i];
        else if (a == "--snap" && more) {
            std::stringstream s(argv[++i]);
            for (std::string x; std::getline(s, x, ',');) snaps.insert(strtoull(x.c_str(), nullptr, 10));
        } else if (a == "--press" && more) {
            std::stringstream s(argv[++i]);
            for (std::string x; std::getline(s, x, ';');) {
                unsigned long long at = 0, n = 0;
                char name[16] = {};
                if (sscanf(x.c_str(), "%llu+%llu:%15s", &at, &n, name) != 3 || !button(name)) return usage();
                presses.push_back({at, at + n, button(name)});
            }
        } else if (a[0] != '-' && cue.empty()) cue = a;
        else return usage();
    }
    if (cue.empty()) return usage();

    Disc disc;
    std::string err;
    if (!disc.open(cue, err)) { fprintf(stderr, "%s\n", err.c_str()); return 1; }
    Amiga m;
    Universe game(m, disc);
    game.verbose = verbose;
    if (!game.boot(err)) { fprintf(stderr, "%s\n", err.c_str()); return 1; }
    if (nvram.empty() && !frames) nvram = (std::filesystem::absolute(argv[0]).parent_path() / "nvram" / "universe.nvr").string();
    if (!nvram.empty() && std::filesystem::exists(nvram) && !m.eeprom.load(nvram)) {
        fprintf(stderr, "%s is not a CD32 memory (1024 bytes)\n", nvram.c_str());       // and would be overwritten
        return 1;
    }
    if (!frames) return window_run(game, nvram);
    std::filesystem::create_directories(out);

    const auto t0 = std::chrono::steady_clock::now();
    bool alive = true;
    while (alive && m.frame < frames) {
        m.pad = 0;
        for (const Press& p : presses) if (m.frame >= p.from && m.frame < p.to) m.pad |= p.button;
        alive = m.run_frame();
        if (snaps.count(m.frame) || (every && m.frame % every == 0)) {
            std::vector<uint32_t> px(size_t(Amiga::VIEW_W) * Amiga::VIEW_H * 2);       // each line twice: square pixels
            for (int y = 0; y < Amiga::VIEW_H * 2; y++)
                memcpy(&px[size_t(y) * Amiga::VIEW_W], &m.fb[size_t(Amiga::VIEW_Y + y / 2) * Amiga::FB_W + Amiga::VIEW_X],
                       Amiga::VIEW_W * sizeof(uint32_t));
            char name[32];
            snprintf(name, sizeof name, "/f%05llu.png", (unsigned long long)m.frame);
            if (!png_write(out + name, px.data(), Amiga::VIEW_W, Amiga::VIEW_H * 2, Amiga::VIEW_W)) { fprintf(stderr, "cannot write %s\n", (out + name).c_str()); return 1; }
        }
    }
    if (!nvram.empty() && m.eeprom.dirty && !m.eeprom.save(nvram)) { fprintf(stderr, "cannot write %s\n", nvram.c_str()); return 1; }
    const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    printf("%llu frames, %llu instructions, %.1f s (%.0f frames/s); pc $%06X sr $%04X\n", (unsigned long long)m.frame,
           (unsigned long long)m.instructions, s, double(m.frame) / s, m.cpu.pc, m.cpu.sr);
    if (!alive) { fprintf(stderr, "the CPU has halted\n"); return 1; }
    return 0;
}
