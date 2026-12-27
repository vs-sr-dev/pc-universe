#include "universe.h"
#include <algorithm>
#include <cstdio>
#include "../amiga/hunk.h"

// `loader` opens intro.prg through dos.library, kills the system, unpacks what it read to
// $70000 and jumps there.  The part that needs AmigaDOS is done here; the rest, from
// "move.w #$2700,sr" on, runs as it is on the disc.
static constexpr uint32_t LOADER = 0x100000;        // LoadSeg would put it anywhere
static constexpr uint32_t LOADER_RESUME = 0x30, LOADER_BUFFER = 0x2F6, LOADER_ROOM = 40002;
// The CD driver, d0 = the command: the intro and code.prg (loaded at $80400) each carry a copy.
static constexpr uint32_t CD_DRIVER[] = {0x77BD8, 0x80400 + 0xAB9C};

bool Universe::boot(std::string& err) {
    const DiscFile *lf = disc.find("loader"), *pf = disc.find("intro.prg");
    std::vector<uint8_t> loader, intro;
    if (!lf || !pf || !disc.read(*lf, loader) || !disc.read(*pf, intro)) {
        err = "loader or intro.prg is not on the disc: is this Universe for the CD32?";
        return false;
    }
    const std::vector<uint32_t> hunks = hunk_load(loader, m.ram.data(), Amiga::CHIP_SIZE, LOADER, err);
    if (hunks.empty()) return false;
    if (m.long_at(LOADER + LOADER_RESUME) != 0x46FC2700 || intro.size() > LOADER_ROOM) {
        err = "this is not the loader that is documented";
        return false;
    }
    std::copy(intro.begin(), intro.end(), m.ram.begin() + LOADER + LOADER_BUFFER);
    m.cpu.sr = 0x2700;
    m.cpu.a[7] = 0x1FFFF0;
    m.cpu.a[5] = LOADER + 0x2D0;                    // its scratch block
    m.cpu.pc = LOADER + LOADER_RESUME;
    for (const uint32_t at : CD_DRIVER) m.trap(at, [this](Amiga&) { cd_driver(); });
    return true;
}

void Universe::cd_driver() {
    M68K& c = m.cpu;
    if (m.long_at(c.pc) != 0x48E700F6) m.warn("the CD driver is not at " + std::to_string(c.pc) + " any more");
    const int cmd = int(c.d[0] & 0xFFFF);
    const uint32_t d1 = c.d[1], d2 = c.d[2];
    c.d[0] = 0;
    switch (cmd) {
    case 5: {                                       // a0 = name, a1 = where: a whole file
        const std::string name = m.text(c.a[0]);
        const DiscFile* f = disc.find(name);
        std::vector<uint8_t> data;
        if (!f || !disc.read(*f, data) || c.a[1] >= Amiga::CHIP_SIZE || data.size() > Amiga::CHIP_SIZE - c.a[1]) {
            m.warn("cannot load " + name);
            c.d[0] = 0xFFFFFFE6;                    // what the driver answers for a file it does not find
            break;
        }
        std::copy(data.begin(), data.end(), m.ram.begin() + c.a[1]);
        c.d[1] = uint32_t(data.size());
        if (verbose) printf("[frame %llu] load %s to $%06X, %u bytes\n", (unsigned long long)m.frame, name.c_str(), c.a[1], c.d[1]);
        break;
    }
    case 7:                                         // play d2 tracks from track d1
        if (verbose) printf("[frame %llu] play track %u\n", (unsigned long long)m.frame, d1 & 0xFF);
        if (!cd.play(int(d1 & 0xFF), int(d2 & 0xFF))) c.d[0] = 0xFFFFFFED;
        break;
    case 9: {                                       // a track's start and length, in sectors
        const Track* t = disc.track(int(d1 & 0xFF));
        if (!t) { c.d[0] = 0xFFFFFFED; break; }
        c.d[1] = t->lba;
        c.d[2] = t->sectors;
        break;
    }
    case 0: case 1: case 13:                        // status, close, stop
        if (cmd) cd.stop();
        if (verbose && cmd) printf("[frame %llu] CD command %d\n", (unsigned long long)m.frame, cmd);
        break;
    case 11: case 12:                               // pause, resume
        cd.pause(cmd == 11);
        break;
    default:
        m.warn("CD driver command " + std::to_string(cmd) + " is not implemented (d1 " + std::to_string(d1) + ", d2 " + std::to_string(d2) + ")");
        c.d[0] = 0xFFFFFFF6;
    }
    // the routine's own end sets N from d0's low word through TST.W: the callers test d0 themselves
    m.ret();
}
