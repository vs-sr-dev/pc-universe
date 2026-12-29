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
#include "../cd32kit/png.h"

struct Press { uint64_t from, to; uint32_t button; int dx, dy, scene, entrance; };
enum : uint32_t { MOUSE_LEFT = 1u << 30, MOUSE_RIGHT = 1u << 31 };

static uint32_t button(const std::string& s) {
    static const std::pair<const char*, uint32_t> names[] = {
        {"red", PAD_RED}, {"blue", PAD_BLUE}, {"green", PAD_GREEN}, {"yellow", PAD_YELLOW}, {"play", PAD_PLAY},
        {"rw", PAD_RW}, {"ff", PAD_FF}, {"up", PAD_UP}, {"down", PAD_DOWN}, {"left", PAD_LEFT}, {"right", PAD_RIGHT},
        {"lmb", MOUSE_LEFT}, {"rmb", MOUSE_RIGHT}};
    for (const auto& n : names) if (s == n.first) return n.second;
    return 0;
}

static int usage() {
    fprintf(stderr, "universe DISC.cue [--mouse] [--files] [--nvram FILE] [--verbose]    play, in a window\n"
                    "universe DISC.cue --frames N [--snap N,N,...] [--every N] [--out DIR]\n"
                    "                  [--press FRAME+COUNT:BUTTON;...] [--mouse] [--nvram FILE] [--verbose]   without one\n"
                    "buttons: red blue green yellow play rw ff up down left right;\n"
                    "with --mouse also lmb, rmb, and mDX,DY to move it so much each frame;\n"
                    "with --pick FILE;FILE;... each save or load takes the next one; an empty name cancels\n"
                    "sN or sN.E goes to scene N, by its entrance E, for tests\n");
    return 2;
}

int main(int argc, char** argv) {
    std::string cue, nvram, out = ".";
    uint64_t frames = 0, every = 0;
    std::set<uint64_t> snaps;
    std::vector<Press> presses;
    bool verbose = false, mouse = false, files = false, picking = false;
    std::vector<std::string> picks;
    for (int i = 1; i < argc; i++) {
        const std::string a = argv[i];
        const bool more = i + 1 < argc;
        if (a == "--verbose") verbose = true;
        else if (a == "--mouse") mouse = true;
        else if (a == "--files") files = true;
        else if (a == "--pick" && more) {
            std::stringstream s(argv[++i]);
            for (std::string x; std::getline(s, x, ';');) picks.push_back(x);
            picking = true;
        } else if (a == "--frames" && more) frames = strtoull(argv[++i], nullptr, 10);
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
                if (sscanf(x.c_str(), "%llu+%llu:%15s", &at, &n, name) != 3) return usage();
                Press p = {at, at + n, button(name), 0, 0, -1, 0};
                if (!p.button && sscanf(name, "m%d,%d", &p.dx, &p.dy) != 2 && (sscanf(name, "s%d.%d", &p.scene, &p.entrance) < 1 || p.entrance < 0 || p.entrance > 9 || p.scene < 0 || p.scene > 57)) return usage();
                presses.push_back(p);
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
    game.mouse = mouse;
    if (!game.boot(err)) { fprintf(stderr, "%s\n", err.c_str()); return 1; }
    if (nvram.empty() && !frames) nvram = (std::filesystem::absolute(argv[0]).parent_path() / "nvram" / "universe.nvr").string();
    if (!nvram.empty() && std::filesystem::exists(nvram) && !m.eeprom.load(nvram)) {
        fprintf(stderr, "%s is not a CD32 memory (1024 bytes)\n", nvram.c_str());       // and would be overwritten
        return 1;
    }
    if (!frames) return window_run(game, nvram, files);
    size_t next = 0;
    if (picking) game.pick = [&](bool, int) { return std::filesystem::path(next < picks.size() ? picks[next++] : ""); };
    std::filesystem::create_directories(out);

    const auto t0 = std::chrono::steady_clock::now();
    bool alive = true;
    while (alive && m.frame < frames) {
        uint32_t held = 0;
        for (const Press& p : presses) {
            if (m.frame < p.from || m.frame >= p.to) continue;
            held |= p.button;
            if (p.scene >= 0 && m.frame == p.from) game.go_to(p.scene, p.entrance);
            m.mouse_x = uint8_t(m.mouse_x + p.dx);
            m.mouse_y = uint8_t(m.mouse_y + p.dy);
        }
        m.pad = held & ~(MOUSE_LEFT | MOUSE_RIGHT);
        game.buttons(held & MOUSE_LEFT, held & MOUSE_RIGHT);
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
    if (!nvram.empty() && m.eeprom.dirty && !m.eeprom.save_keeping(nvram)) { fprintf(stderr, "cannot write %s\n", nvram.c_str()); return 1; }
    const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    printf("%llu frames, %llu instructions, %.1f s (%.0f frames/s); pc $%06X sr $%04X\n", (unsigned long long)m.frame,
           (unsigned long long)m.instructions, s, double(m.frame) / s, m.cpu.pc, m.cpu.sr);
    if (!alive) { fprintf(stderr, "the CPU has halted\n"); return 1; }
    return 0;
}
