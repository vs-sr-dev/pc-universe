// The machine under the game: a CD32 as a game that has taken it over sees it.
// 2 MB of chip RAM, the 68000 core at 14 MHz, the copper, the Blitter, the bitplanes,
// the two CIAs, the CD32 pad and a mouse.  No Kickstart: whatever a game asks of the ROM or of
// the CD drive is replaced at a trap (an address of its code, and a C++ function).
//
// Time is in colour clocks (CCK, 3.55 MHz): 227 a line, 313 lines a frame (PAL), four
// CPU cycles each.  A blit is done at once.  Everything is deterministic: the same disc
// and the same pad give the same frames.
//
// Not there yet: Paula, dual playfield, FMODE other than 0, the rest of Akiko.  What a game
// uses of them is reported once on stderr.
#pragma once
#include <cstdint>
#include <functional>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>
#include "eeprom.h"
#include "m68k.h"

enum PadButton : uint32_t {
    PAD_PLAY = 1, PAD_RW = 2, PAD_FF = 4, PAD_GREEN = 8, PAD_YELLOW = 16, PAD_RED = 32, PAD_BLUE = 64,
    PAD_UP = 128, PAD_DOWN = 256, PAD_LEFT = 512, PAD_RIGHT = 1024
};

struct Cia {
    uint8_t pra = 0, prb = 0, ddra = 0, ddrb = 0, cra = 0, crb = 0, icr = 0, mask = 0;
    uint16_t ta = 0xFFFF, tb = 0xFFFF, la = 0xFFFF, lb = 0xFFFF;
    uint32_t tod = 0;
};

struct Amiga {
    static constexpr uint32_t CHIP_SIZE = 0x200000;
    static constexpr int LINE_CCK = 227, LINES = 313, CPU_PER_CCK = 4;
    // the picture: a pixel is a hires one, x = 4 per colour clock
    static constexpr int FB_W = LINE_CCK * 4, FB_H = LINES;
    // the part of it a television shows
    static constexpr int VIEW_X = 224, VIEW_Y = 28, VIEW_W = 736, VIEW_H = 284;

    M68K cpu;
    std::vector<uint8_t> ram;
    std::vector<uint32_t> fb;                    // FB_W x FB_H, 0xRRGGBB
    uint32_t pad = 0;                            // the pad in port 2: PadButton bits held
    uint8_t mouse_x = 0, mouse_y = 0;            // the mouse in port 1: its counters, which wrap
    bool mouse_left = false, mouse_right = false;
    Eeprom eeprom;                               // Akiko's $B80030
    uint64_t frame = 0;
    uint64_t instructions = 0;

    Amiga();
    // the CPU reaching `pc` calls f first: true if it stood in for what is there (and moved the PC),
    // false to run it as it is
    void trap(uint32_t pc, std::function<bool(Amiga&)> f) { traps[pc] = std::move(f); }
    void ret() { cpu.pc = pop32(cpu); }          // the RTS of a trapped routine
    // one frame; false if the CPU has halted
    bool run_frame();

    uint32_t long_at(uint32_t a) const { return uint32_t(chip_r16(a)) << 16 | chip_r16(a + 2); }
    std::string text(uint32_t a, size_t max = 64) const;     // a C string in RAM
    void warn(const std::string& what);                      // on stderr, once each

private:
    std::unordered_map<uint32_t, std::function<bool(Amiga&)>> traps;
    std::set<std::string> warned;

    // ---- the beam ----
    int v = 0;
    int cck = 0;                                 // within the line
    int cpu_debt = 0;                            // CPU cycles not yet turned into colour clocks

    // ---- the custom chips ----
    uint16_t reg[256] = {};                      // as last written
    uint32_t ptr[256] = {};                      // the 32-bit pointers, by their high word's register
    uint16_t dmacon = 0, intena = 0, intreq = 0;
    uint32_t colour[256] = {};
    Cia ciaa, ciab;
    int e_clock = 0;
    uint16_t i2c_hi = 0, i2c_lo = 0;             // Akiko's register: the levels, the directions
    int pad_bit = 0;                             // the pad's shift register
    bool pad_shift = false;

    uint16_t chip_r16(uint32_t a) const { a &= CHIP_SIZE - 2; return uint16_t(ram[a] << 8 | ram[a + 1]); }
    void chip_w16(uint32_t a, uint16_t d) { a &= CHIP_SIZE - 2; ram[a] = uint8_t(d >> 8); ram[a + 1] = uint8_t(d); }

    static uint8_t io_r8(void* m, uint32_t a);
    static uint16_t io_r16(void* m, uint32_t a);
    static void io_w8(void* m, uint32_t a, uint8_t d);
    static void io_w16(void* m, uint32_t a, uint16_t d);

    uint16_t custom_read(int r);
    void custom_write(int r, uint16_t d);        // by the CPU or the copper
    uint8_t cia_read(bool b, int r);
    void cia_write(bool b, int r, uint8_t d);
    void cia_clock(int ticks);
    void cia_irq();
    void irq();
    void raise(uint16_t bits) { intreq |= bits; irq(); }
    void pad_lines();

    // ---- the copper ----
    uint32_t cop_pc = 0;
    int cop_free = 0;                            // the colour clock it can act at
    bool cop_run = false, cop_wait = false;
    uint16_t cop_ir1 = 0, cop_ir2 = 0;
    void copper(int until);
    bool cop_reached(int h) const;

    // ---- the Blitter ----
    uint16_t blt_b = 0, blt_bold = 0;            // BLTBDAT as shifted when written
    bool blt_zero = true;
    void blit(int width, int height);
    void blit_line(int height);

    // ---- the sprites ----
    struct Sprite {
        uint16_t a = 0, b = 0;                   // the line's data
        int x = 0, from = 0, to = 0;             // in lores pixels; the lines it spans
        bool attached = false, armed = false, on = false;
    } sprite[8];
    static constexpr int SPRITE_LINE = 25;       // the first line their DMA works on
    void sprite_place(int n);                    // from SPRxPOS and SPRxCTL
    void sprite_dma();
    int sprite_pixel(int x, int& pair) const;    // its colour register, or -1

    // ---- the display ----
    bool diw_v = false;
    int drawn = 0;                               // the line is drawn up to this colour clock
    bool fetched = false, stepped = false;
    int fetch_words = 0, fetch_planes = 0, fetch_x = 0;
    uint16_t plane[8][128] = {};
    void draw_to(int h);
    void draw(int from, int to);
    void fetch();
    void line_start();
    void line_end();
    int planes() const { return (reg[0x100 / 2] >> 12 & 7) | (reg[0x100 / 2] >> 4 & 1) << 3; }
};
