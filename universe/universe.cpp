#include "universe.h"
#include <algorithm>
#include <cstdio>
#include "../cd32kit/hunk.h"

// `loader` opens intro.prg through dos.library, kills the system, unpacks what it read to
// $70000 and jumps there.  The part that needs AmigaDOS is done here; the rest, from
// "move.w #$2700,sr" on, runs as it is on the disc.
static constexpr uint32_t LOADER = 0x100000;        // LoadSeg would put it anywhere
static constexpr uint32_t LOADER_RESUME = 0x30, LOADER_BUFFER = 0x2F6, LOADER_ROOM = 40002;
// The CD driver, d0 = the command: the intro and code.prg (loaded at $80400) each carry a copy.
static constexpr uint32_t CODE = 0x80400;           // code.prg once unpacked and relocated
static constexpr uint32_t CD_DRIVER[] = {0x77BD8, CODE + 0xAB9C};

// code.prg's variables, from a5
static constexpr uint32_t VARS = CODE + 0x120D8;
enum : uint32_t {
    V_CLICKED = 0x07,       // byte: walk to the pointer
    V_WALK_NEW = 0x0D, V_WALKING = 0x19,            // bytes: a way has to be found; Boris is on it
    V_WALK_RUN = 0x14, V_WALK_TURN = 0x1F, V_WALK_LAST = 0x39,      // bytes: how he goes
    V_WALK_ROOM = 0x1A,     // byte: ... by a way of the room's own
    V_WALK_LIST = 0x4D2,    // long: points still to walk to, 0 for none
    V_PANEL = 0x0F, V_PANEL_2 = 0x10,               // bytes: something is open below the scene, or over it
    V_LOCKED = 0x22,        // byte: the player is not in control
    V_ALLOWED = 0x3F,       // byte: ... but may use the controls all the same: the replies of a dialogue
    V_POINTER_X = 0x598, V_POINTER_Y = 0x59A,       // words: the pointer; with an offset, what it points at
    V_POINTED_X = 0x59C, V_POINTED_Y = 0x59E, V_OFFSET_X = 0x648, V_OFFSET_Y = 0x64A,
    V_SCENE = 0x5A0,        // word
    V_ENTRANCE = 0x65A,     // word: which way into the next scene
    V_MENU_ITEM = 0x9A,     // word: the item the pad has chosen
    V_MENU_UNDER = 0x5FA,   // word: the item under the pointer, or -1
    V_MENU = 0x7C2,         // long: the menu's rectangles, 0 for no menu
    V_POINTER_MODE = 0x7A6  // long: what a click is for, 0 while walking
};
static constexpr int POINTER_MAX_X = 0x13E, POINTER_MAX_Y = 0xD8;
static constexpr int SCENE_MAX_Y = 192;            // with nothing open: lower, the pointer could not be seen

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
    for (const uint32_t at : CD_DRIVER) m.trap(at, [this](Amiga&) { cd_driver(); return true; });
    m.trap(CODE + 0xD66, [this](Amiga&) {            // the main loop's head
        if (going_to < 0) return false;
        m.ram[VARS + V_ENTRANCE] = 0;
        m.ram[VARS + V_ENTRANCE + 1] = uint8_t(going_by);
        m.cpu.d[0] = uint32_t(going_to + 1);
        m.cpu.pc = CODE + 0x1AB4;                    // the engine's vector 31: to scene d0 - 1
        going_to = -1;
        return true;
    });
    // saving and loading: one routine, d0 = 1 or 0, and its two callers
    m.trap(CODE + 0xBEEA, [this](Amiga&) { return pick && m.long_at(CODE + 0xBEEA) == 0x48E72010 && memory_call(); });
    m.trap(CODE + 0x9988, [this](Amiga&) { memory_done(true); return false; });
    m.trap(CODE + 0x973E, [this](Amiga&) { memory_done(false); return false; });
    // The game means to notice that nothing has been loaded, but the routine it closes its menu with ($679A)
    // ends in a MOVE that clears N: it starts the room again.  With files that is only a change of mind,
    // and leaves the menu open, as it does for a save.
    m.trap(CODE + 0x96B6, [this](Amiga&) {
        if (!not_loaded) return false;
        not_loaded = false;
        m.ret();
        return true;
    });
    // the mouse: each one lets the game's instruction run, if it is the one expected
    const auto hook = [this](uint32_t at, uint32_t code, std::function<bool()> f) {
        m.trap(CODE + at, [this, at, code, f](Amiga&) { return mouse && m.long_at(CODE + at) == code && f(); });
    };
    hook(0x3322, 0x61000720, [this] { mouse_frame(); return false; });                    // the pad has been read
    hook(0x5826, 0x50ED0009, [this] {                                                     // the click is taken
        ms.click = 0;
        ms.walking = true;
        m.ram[VARS + V_CLICKED] = 0;
        return false;
    });
    hook(0x5914, 0x4A2D000D, [this] { walk_step(); return false; });                      // the next step of a walk
    hook(0x3AA4, 0x67064A2D, [this] {                                                     // "no pointer while walking"
        if (m.ram[VARS + V_LOCKED] && !m.ram[VARS + V_ALLOWED]) return false;
        m.cpu.pc += 2;
        return true;
    });
    return true;
}

bool Universe::memory_call() {
    const bool saving = m.cpu.d[0] & 0xFFFF;
    not_loaded = false;
    file = pick(saving, int(m.long_at(VARS + V_SCENE) >> 16));
    memory = m.eeprom.mem;
    if (!file.empty() && (saving || m.eeprom.load(file))) return false;
    if (!file.empty()) fprintf(stderr, "%s is not a CD32 memory (1024 bytes)\n", file.string().c_str());
    file.clear();
    not_loaded = !saving;
    m.cpu.d[0] = 0xFFFFFFFF;                        // not done, as when the memory does not answer
    m.ret();
    return true;
}

void Universe::memory_done(bool saving) {
    if (file.empty()) return;
    bool ok = !(m.cpu.d[0] >> 31);
    if (ok && saving && !m.eeprom.save_keeping(file)) {
        fprintf(stderr, "cannot write %s\n", file.string().c_str());
        m.cpu.d[0] = 0xFFFFFFFF;
        ok = false;
    }
    if (!ok) { m.eeprom.mem = memory; not_loaded = !saving; }
    m.eeprom.dirty = false;                         // it is in its file: the console's own is left alone
    if (verbose) printf("[frame %llu] %s %s%s\n", (unsigned long long)m.frame, saving ? "save to" : "load from", file.string().c_str(), ok ? "" : ": failed");
    file.clear();
}

void Universe::mouse_frame() {
    const auto word = [this](uint32_t v) { return int(int16_t(m.long_at(VARS + v) >> 16)); };
    const auto put = [this](uint32_t v, int x) { m.ram[VARS + v] = uint8_t(x >> 8); m.ram[VARS + v + 1] = uint8_t(x); };
    const int dx = int8_t(m.mouse_x - ms.mouse_x), dy = int8_t(m.mouse_y - ms.mouse_y);
    ms.mouse_x = m.mouse_x;
    ms.mouse_y = m.mouse_y;
    if (m.pad & (PAD_UP | PAD_DOWN | PAD_LEFT | PAD_RIGHT)) ms.mouse_leads = false;
    else if (!ms.mouse_leads && (dx || dy)) {
        ms.mouse_leads = true;
        ms.pointer_x = word(V_POINTER_X);
        ms.pointer_y = word(V_POINTER_Y);
    }
    if (ms.mouse_leads) {
        ms.pointer_x = std::clamp(ms.pointer_x + dx, 0, POINTER_MAX_X);
        const bool below = m.ram[VARS + V_PANEL] || m.ram[VARS + V_PANEL_2] || m.ram[VARS + V_ALLOWED];
        ms.pointer_y = std::clamp(ms.pointer_y + dy, 0, below ? POINTER_MAX_Y : SCENE_MAX_Y);
        put(V_POINTER_X, ms.pointer_x);
        put(V_POINTER_Y, ms.pointer_y);
        put(V_POINTED_X, ms.pointer_x + word(V_OFFSET_X));
        put(V_POINTED_Y, ms.pointer_y + word(V_OFFSET_Y));
        // the pad, if it is used next, goes on from the item the mouse is on
        if (m.long_at(VARS + V_MENU) && word(V_MENU_UNDER) >= 0) put(V_MENU_ITEM, word(V_MENU_UNDER));
    }
    // the left button is the pad's red one, except while walking
    const bool pressed = m.mouse_left && !ms.mouse_down;
    ms.mouse_down = m.mouse_left;
    if (pressed && !m.long_at(VARS + V_POINTER_MODE) && !m.ram[VARS + V_LOCKED]) ms.click = 10;
    else if (ms.click) ms.click--;
    m.ram[VARS + V_CLICKED] = ms.click ? 0xFF : 0;
}

// The engine does not look at the pad until a walk is over, which was right when only the game began
// one.  A walk that a click has begun gives way to the pad; the game's own go on to their end.
void Universe::walk_step() {
    uint8_t* v = &m.ram[VARS];
    if (!v[V_WALK_NEW] && !v[V_WALKING]) ms.walking = false;
    if (!ms.walking || !(m.pad & (PAD_UP | PAD_DOWN | PAD_LEFT | PAD_RIGHT))) return;
    if (v[V_LOCKED] || v[V_WALK_ROOM] || m.long_at(VARS + V_WALK_LIST)) return;
    for (const uint32_t flag : {V_WALK_NEW, V_WALKING, V_WALK_RUN, V_WALK_TURN, V_WALK_LAST}) v[flag] = 0;
    ms.walking = false;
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
