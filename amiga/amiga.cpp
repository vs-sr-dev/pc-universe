#include "amiga.h"
#include <algorithm>
#include <cstdio>

enum : int {
    DMACONR = 0x002, VPOSR = 0x004, VHPOSR = 0x006, JOY0DAT = 0x00A, JOY1DAT = 0x00C, ADKCONR = 0x010,
    POTGOR = 0x016, INTENAR = 0x01C, INTREQR = 0x01E, DENISEID = 0x07C, POTGO = 0x034,
    BLTCON0 = 0x040, BLTCON1 = 0x042, BLTAFWM = 0x044, BLTALWM = 0x046, BLTCPT = 0x048, BLTBPT = 0x04C,
    BLTAPT = 0x050, BLTDPT = 0x054, BLTSIZE = 0x058, BLTCON0L = 0x05A, BLTSIZV = 0x05C, BLTSIZH = 0x05E,
    BLTCMOD = 0x060, BLTBMOD = 0x062, BLTAMOD = 0x064, BLTDMOD = 0x066, BLTCDAT = 0x070, BLTBDAT = 0x072,
    BLTADAT = 0x074, COPCON = 0x02E, COP1LC = 0x080, COP2LC = 0x084, COPJMP1 = 0x088, COPJMP2 = 0x08A,
    DIWSTRT = 0x08E, DIWSTOP = 0x090, DDFSTRT = 0x092, DDFSTOP = 0x094, DMACON = 0x096, INTENA = 0x09A,
    INTREQ = 0x09C, BPL1PT = 0x0E0, BPLCON0 = 0x100, BPLCON1 = 0x102, BPLCON2 = 0x104, BPLCON3 = 0x106,
    SPR0PT = 0x120, SPR0POS = 0x140, BPL1MOD = 0x108, BPL2MOD = 0x10A, BPLCON4 = 0x10C, COLOR00 = 0x180, DIWHIGH = 0x1E4, FMODE = 0x1FC
};
enum : uint16_t { DMA_SPR = 0x20, DMA_BLT = 0x40, DMA_COP = 0x80, DMA_BPL = 0x100, DMA_ON = 0x200 };
enum : uint16_t { INT_PORTS = 0x08, INT_COPER = 0x10, INT_VERTB = 0x20, INT_BLIT = 0x40, INT_EXTER = 0x2000, INT_ON = 0x4000 };

#define R(r) reg[(r) / 2]

static std::string hex(uint32_t x, int digits) {
    char s[16];
    snprintf(s, sizeof s, "$%0*X", digits, x);
    return s;
}

Amiga::Amiga() : ram(CHIP_SIZE + 16), fb(size_t(FB_W) * FB_H) {
    m68k_init();
    cpu.map(0, CHIP_SIZE >> 16, ram.data(), CHIP_SIZE - 1, true);
    cpu.ctx = this;
    cpu.odd_data = true;
    cpu.io_r8 = io_r8;
    cpu.io_r16 = io_r16;
    cpu.io_w8 = io_w8;
    cpu.io_w16 = io_w16;
    cpu.on_illegal = [](void* m, uint32_t pc, uint16_t op) {
        static_cast<Amiga*>(m)->warn("illegal opcode " + hex(op, 4) + " at " + hex(pc, 6));
    };
    R(BPLCON4) = 0x0011;                         // the sprites' colours from 16 on
    line_start();
}

void Amiga::warn(const std::string& what) {
    if (warned.insert(what).second) fprintf(stderr, "[frame %llu] %s\n", (unsigned long long)frame, what.c_str());
}

std::string Amiga::text(uint32_t a, size_t max) const {
    std::string s;
    while (s.size() < max && a < CHIP_SIZE && ram[a]) s += char(ram[a++]);
    return s;
}

// ---- the bus ----

static bool is_custom(uint32_t a) { return (a & 0xFFF000) == 0xDFF000; }
static bool is_i2c(uint32_t a) { return (a & 0xFFFFFC) == 0xB80030; }
static bool is_cia(uint32_t a) { return (a & 0xFF0000) == 0xBF0000; }

uint16_t Amiga::io_r16(void* p, uint32_t a) {
    Amiga& m = *static_cast<Amiga*>(p);
    if (is_custom(a)) return m.custom_read(int(a & 0x1FE));
    if (is_cia(a)) return uint16_t(io_r8(p, a) << 8 | io_r8(p, a | 1));
    if (is_i2c(a)) {
        if (a & 2) return m.i2c_lo;
        const bool scl = !(m.i2c_lo & 0x8000) || (m.i2c_hi & 0x8000);              // an input is pulled up
        const bool sda = (!(m.i2c_lo & 0x4000) || (m.i2c_hi & 0x4000)) && m.eeprom.sda();
        return uint16_t(scl << 15 | sda << 14);
    }
    m.warn("read of " + hex(a, 6) + " by " + hex(m.cpu.ipc, 6));
    return 0;
}
uint8_t Amiga::io_r8(void* p, uint32_t a) {
    Amiga& m = *static_cast<Amiga*>(p);
    if (is_custom(a)) { const uint16_t w = m.custom_read(int(a & 0x1FE)); return uint8_t(a & 1 ? w : w >> 8); }
    if (is_cia(a)) {
        const int r = int(a >> 8 & 15);
        if ((a & 1) && !(a & 0x1000)) return m.cia_read(false, r);       // CIA-A: odd bytes, A12 low
        if (!(a & 1) && !(a & 0x2000)) return m.cia_read(true, r);       // CIA-B: even bytes, A13 low
        return 0xFF;
    }
    m.warn("read of " + hex(a, 6) + " by " + hex(m.cpu.ipc, 6));
    return 0;
}
void Amiga::io_w16(void* p, uint32_t a, uint16_t d) {
    Amiga& m = *static_cast<Amiga*>(p);
    if (is_custom(a)) { m.draw_to(m.cck); m.custom_write(int(a & 0x1FE), d); return; }
    if (is_cia(a)) { io_w8(p, a & ~1u, uint8_t(d >> 8)); io_w8(p, a | 1, uint8_t(d)); return; }
    if (is_i2c(a)) {                                                               // a long: it counts once whole
        if (!(a & 2)) { m.i2c_hi = d; return; }
        m.i2c_lo = d;
        m.eeprom.wires(!(d & 0x8000) || (m.i2c_hi & 0x8000), !(d & 0x4000) || (m.i2c_hi & 0x4000));
        return;
    }
    m.warn("write to " + hex(a, 6) + " by " + hex(m.cpu.ipc, 6));
}
void Amiga::io_w8(void* p, uint32_t a, uint8_t d) {
    Amiga& m = *static_cast<Amiga*>(p);
    if (is_custom(a)) { io_w16(p, a & ~1u, uint16_t(d << 8 | d)); return; }   // the byte is on both halves of the bus
    if (is_cia(a)) {
        const int r = int(a >> 8 & 15);
        if ((a & 1) && !(a & 0x1000)) m.cia_write(false, r, d);
        else if (!(a & 1) && !(a & 0x2000)) m.cia_write(true, r, d);
        return;
    }
    m.warn("write to " + hex(a, 6) + " by " + hex(m.cpu.ipc, 6));
}

// ---- interrupts ----

void Amiga::irq() {
    static const uint8_t level[14] = {1, 1, 1, 2, 3, 3, 3, 4, 4, 4, 4, 5, 5, 6};
    int l = 0;
    if (intena & INT_ON)
        for (int b = 0; b < 14; b++) if (intena & intreq & (1 << b)) l = std::max<int>(l, level[b]);
    m68k_set_irq(cpu, l);
}

// ---- the custom registers ----

uint16_t Amiga::custom_read(int r) {
    switch (r) {
    case DMACONR: return uint16_t((dmacon & 0x7FF) | (blt_zero ? 0x2000 : 0));     // never busy
    case VPOSR: return uint16_t(0x8000 | 0x2300 | v >> 8);                         // a long frame; Alice, PAL
    case VHPOSR: return uint16_t(v << 8 | cck);
    case INTENAR: return intena;
    case INTREQR: return intreq;
    case DENISEID: return 0xF8;                                                    // Lisa
    case JOY0DAT: return uint16_t(mouse_y << 8 | mouse_x);
    case JOY1DAT: {
        const bool u = pad & PAD_UP, d = pad & PAD_DOWN, l = pad & PAD_LEFT, rt = pad & PAD_RIGHT;
        return uint16_t(l << 9 | (l != u) << 8 | rt << 1 | int(rt != d));
    }
    case POTGOR: {
        uint16_t w = 0xFF00;
        const uint16_t po = R(POTGO);
        for (int b = 8; b < 16; b += 2)                                            // a pin set as output reads itself
            if ((po & 2 << b) && !(po & 1 << b)) w &= uint16_t(~(1 << b));
        bool low;
        if (pad_shift) low = pad_bit < 7 ? (pad & (PAD_BLUE >> pad_bit)) != 0 : pad_bit > 7;   // then a 1: it is a CD32 pad
        else low = pad & PAD_BLUE;
        if (low) w &= uint16_t(~0x4000);
        if (mouse_right) w &= uint16_t(~0x0400);
        return w;
    }
    case ADKCONR: return 0;
    default:
        warn("read of custom register " + hex(uint32_t(r), 3) + " by " + hex(cpu.ipc, 6));
        return 0;
    }
}

static void setclr(uint16_t& w, uint16_t d) {
    if (d & 0x8000) w |= d & 0x7FFF; else w &= uint16_t(~d);
}

void Amiga::custom_write(int r, uint16_t d) {
    R(r) = d;
    // the pointers, two words each
    const bool pointer = (r >= BLTCPT && r < BLTSIZE) || (r >= COP1LC && r < COPJMP1) ||
                         (r >= BPL1PT && r < 0x100) || (r >= 0x120 && r < 0x140);
    if (pointer) {
        uint32_t& p = ptr[(r & ~2) / 2];
        p = r & 2 ? (p & 0xFFFF0000) | (d & 0xFFFE) : (p & 0xFFFF) | uint32_t(d) << 16;
        return;
    }
    if (r >= SPR0POS && r < COLOR00) {
        const int n = (r - SPR0POS) / 8;
        Sprite& s = sprite[n];
        switch (r & 6) {
        case 0: sprite_place(n); break;
        case 2: sprite_place(n); s.armed = false; break;
        case 4: s.a = d; s.armed = true; break;
        default: s.b = d; break;
        }
        return;
    }
    if (r >= COLOR00 && r < COLOR00 + 64) {
        uint32_t& c = colour[(r - COLOR00) / 2 + (R(BPLCON3) >> 13) * 32];
        const uint32_t n = uint32_t(d & 0xF00) << 8 | uint32_t(d & 0xF0) << 4 | (d & 0xF);      // 0x0R0G0B
        if (R(BPLCON3) & 0x200) c = (c & 0xF0F0F0) | n; else c = n << 4 | n;                    // LOCT: the low nibbles
        return;
    }
    switch (r) {
    case DMACON: setclr(dmacon, d & 0x87FF); break;
    case INTENA: setclr(intena, d); irq(); break;
    case INTREQ: setclr(intreq, d); irq(); break;
    case POTGO: pad_lines(); break;
    case COPJMP1: cop_pc = ptr[COP1LC / 2]; cop_run = true; cop_wait = false; cop_free = std::max(cop_free, cck); break;
    case COPJMP2: cop_pc = ptr[COP2LC / 2]; cop_run = true; cop_wait = false; cop_free = std::max(cop_free, cck); break;
    case BLTCON0L: R(BLTCON0) = uint16_t((R(BLTCON0) & 0xFF00) | (d & 0xFF)); break;
    case BLTBDAT: {
        const int sh = R(BLTCON1) >> 12;
        blt_b = R(BLTCON1) & 2 ? uint16_t((uint32_t(d) << 16 | blt_bold) << sh >> 16) : uint16_t((uint32_t(blt_bold) << 16 | d) >> sh);
        blt_bold = d;
        break;
    }
    case BLTSIZE: blit(d & 63 ? d & 63 : 64, d >> 6 ? d >> 6 : 1024); break;
    case BLTSIZH: blit(d & 0x7FF ? d & 0x7FF : 2048, R(BLTSIZV) & 0x7FFF ? R(BLTSIZV) & 0x7FFF : 32768); break;
    case DIWSTRT: case DIWSTOP: R(DIWHIGH) = 0; break;       // DIWHIGH counts only if written after them
    case FMODE: if (d) warn("FMODE " + hex(d, 4) + " is not implemented"); break;
    case BPLCON0:
        if (d & 0x400) warn("dual playfield is not implemented");
        if (d & 0x40) warn("SuperHires is not implemented");
        break;
    default:
        if (r >= 0x0A0 && r < 0x0E0 && d) warn("Paula is not implemented (" + hex(uint32_t(r), 3) + ")");
        break;
    }
}

// ---- the CIAs and the pad ----

// The pad: pin 5 low (POTGO's DATRX as an output at 0) turns it into a shift register, loaded
// then and clocked by the rising edge of the fire button's pin, driven by CIA-A's PA7.
void Amiga::pad_lines() {
    const uint16_t po = R(POTGO);
    const bool shift = (po & 0x2000) && !(po & 0x1000);
    if (shift && !pad_shift) pad_bit = 0;
    pad_shift = shift;
}

void Amiga::cia_irq() {
    if (ciaa.icr & ciaa.mask) { ciaa.icr |= 0x80; raise(INT_PORTS); }
    if (ciab.icr & ciab.mask) { ciab.icr |= 0x80; raise(INT_EXTER); }
}

void Amiga::cia_clock(int ticks) {
    for (Cia* c : {&ciaa, &ciab}) {
        for (int t = 0; t < ticks; t++) {
            bool under = false;
            if ((c->cra & 0x21) == 1) {
                if (c->ta-- == 0) { c->ta = c->la; c->icr |= 1; under = true; if (c->cra & 8) c->cra &= 0xFE; }
            }
            if ((c->crb & 1) && ((c->crb & 0x60) == 0 || ((c->crb & 0x40) && under))) {
                if (c->tb-- == 0) { c->tb = c->lb; c->icr |= 2; if (c->crb & 8) c->crb &= 0xFE; }
            }
        }
    }
    cia_irq();
}

uint8_t Amiga::cia_read(bool b, int r) {
    Cia& c = b ? ciab : ciaa;
    switch (r) {
    case 0: {
        uint8_t in = 0xFF;                                   // CIA-A: the fire buttons are bits 6 and 7
        if (!b && !pad_shift && (pad & PAD_RED)) in &= 0x7F;
        if (!b && mouse_left) in &= 0xBF;
        return uint8_t((c.pra & c.ddra) | (in & ~c.ddra));
    }
    case 1: return uint8_t((c.prb & c.ddrb) | ~c.ddrb);
    case 2: return c.ddra;
    case 3: return c.ddrb;
    case 4: return uint8_t(c.ta);
    case 5: return uint8_t(c.ta >> 8);
    case 6: return uint8_t(c.tb);
    case 7: return uint8_t(c.tb >> 8);
    case 8: return uint8_t(c.tod);
    case 9: return uint8_t(c.tod >> 8);
    case 10: return uint8_t(c.tod >> 16);
    case 13: { const uint8_t i = c.icr; c.icr = 0; return i; }
    case 14: return c.cra;
    case 15: return c.crb;
    default: return 0;
    }
}

void Amiga::cia_write(bool b, int r, uint8_t d) {
    Cia& c = b ? ciab : ciaa;
    const auto fire = [&] { return !(ciaa.ddra & 0x80) || (ciaa.pra & 0x80); };      // port 2's pin 6
    const bool was = fire();
    switch (r) {
    case 0: c.pra = d; break;
    case 1: c.prb = d; break;
    case 2: c.ddra = d; break;
    case 3: c.ddrb = d; break;
    case 4: c.la = uint16_t((c.la & 0xFF00) | d); break;
    case 5: c.la = uint16_t((c.la & 0xFF) | d << 8); if (!(c.cra & 1)) c.ta = c.la; if (c.cra & 8) { c.ta = c.la; c.cra |= 1; } break;
    case 6: c.lb = uint16_t((c.lb & 0xFF00) | d); break;
    case 7: c.lb = uint16_t((c.lb & 0xFF) | d << 8); if (!(c.crb & 1)) c.tb = c.lb; if (c.crb & 8) { c.tb = c.lb; c.crb |= 1; } break;
    case 8: c.tod = (c.tod & 0xFFFF00) | d; break;
    case 9: c.tod = (c.tod & 0xFF00FF) | uint32_t(d) << 8; break;
    case 10: c.tod = (c.tod & 0x00FFFF) | uint32_t(d) << 16; break;
    case 13: if (d & 0x80) c.mask |= d & 0x1F; else c.mask &= uint8_t(~d); cia_irq(); break;
    case 14: if (d & 0x10) c.ta = c.la; c.cra = d & 0xEF; break;
    case 15: if (d & 0x10) c.tb = c.lb; c.crb = d & 0xEF; break;
    default: break;
    }
    if (pad_shift && !was && fire() && pad_bit < 9) pad_bit++;
}

// ---- the copper ----

bool Amiga::cop_reached(int h) const {
    const int ve = (cop_ir2 >> 8 & 0x7F) | 0x80, he = cop_ir2 & 0xFE;
    const int vp = cop_ir1 >> 8 & ve, hp = cop_ir1 & he;
    const int vb = v & 0xFF & ve, hb = h & he;
    return vb > vp || (vb == vp && hb >= hp);
}

// the line's colour clocks up to `until`
void Amiga::copper(int until) {
    if ((dmacon & (DMA_ON | DMA_COP)) != (DMA_ON | DMA_COP)) { cop_free = std::max(cop_free, until); return; }
    while (cop_run && cop_free < until) {
        if (cop_wait) {
            while (cop_free < until && !cop_reached(cop_free)) cop_free += 2;
            if (cop_free >= until) return;
            cop_wait = false;
        }
        cop_ir1 = chip_r16(cop_pc);
        cop_ir2 = chip_r16(cop_pc + 2);
        cop_pc += 4;
        const int at = cop_free;
        cop_free += 4;
        if (!(cop_ir1 & 1)) {
            const int r = cop_ir1 & 0x1FE;
            if (r < 0x80 && !(R(COPCON) & 2)) { cop_run = false; return; }       // a register it may not write stops it
            draw_to(at);
            custom_write(r, cop_ir2);
        } else if (!(cop_ir2 & 1)) {
            cop_wait = true;
        } else if (cop_reached(at)) {
            cop_pc += 4;                                                         // SKIP
        }
    }
}

// ---- the Blitter ----

static uint16_t minterm(uint8_t f, uint16_t a, uint16_t b, uint16_t c) {
    uint16_t d = 0;
    if (f & 0x80) d |= a & b & c;
    if (f & 0x40) d |= a & b & uint16_t(~c);
    if (f & 0x20) d |= a & uint16_t(~b) & c;
    if (f & 0x10) d |= a & uint16_t(~b) & uint16_t(~c);
    if (f & 0x08) d |= uint16_t(~a) & b & c;
    if (f & 0x04) d |= uint16_t(~a) & b & uint16_t(~c);
    if (f & 0x02) d |= uint16_t(~a) & uint16_t(~b) & c;
    if (f & 0x01) d |= uint16_t(~a) & uint16_t(~b) & uint16_t(~c);
    return d;
}

void Amiga::blit(int width, int height) {
    if ((dmacon & (DMA_ON | DMA_BLT)) != (DMA_ON | DMA_BLT)) warn("a blit with the Blitter's DMA off is done at once");
    blt_zero = true;
    if (R(BLTCON1) & 1) { blit_line(height); raise(INT_BLIT); return; }
    const uint16_t c0 = R(BLTCON0), c1 = R(BLTCON1);
    const bool ua = c0 & 0x800, ub = c0 & 0x400, uc = c0 & 0x200, ud = c0 & 0x100;
    const bool desc = c1 & 2, fill = c1 & 0x18, fill_xor = c1 & 0x10;
    const int as = c0 >> 12, bs = c1 >> 12, step = desc ? -2 : 2;
    uint32_t &ap = ptr[BLTAPT / 2], &bp = ptr[BLTBPT / 2], &cp = ptr[BLTCPT / 2], &dp = ptr[BLTDPT / 2];
    const auto mod = [&](int r) { const int m = int16_t(R(r) & 0xFFFE); return desc ? -m : m; };
    const auto shift = [&](uint16_t old, uint16_t now, int s) {
        return desc ? uint16_t((uint32_t(now) << 16 | old) << s >> 16) : uint16_t((uint32_t(old) << 16 | now) >> s);
    };
    uint16_t aold = 0;
    if (ub) blt_bold = 0;
    for (int y = 0; y < height; y++) {
        bool carry = c1 & 4;
        for (int x = 0; x < width; x++) {
            if (ua) { R(BLTADAT) = chip_r16(ap); ap += uint32_t(step); }
            uint16_t a = R(BLTADAT);
            if (x == 0) a &= R(BLTAFWM);
            if (x == width - 1) a &= R(BLTALWM);
            const uint16_t as_ = shift(aold, a, as);
            aold = a;
            if (ub) {
                const uint16_t b = chip_r16(bp);
                bp += uint32_t(step);
                blt_b = shift(blt_bold, b, bs);
                blt_bold = R(BLTBDAT) = b;
            }
            if (uc) { R(BLTCDAT) = chip_r16(cp); cp += uint32_t(step); }
            uint16_t d = minterm(uint8_t(c0), as_, blt_b, R(BLTCDAT));
            if (fill) {
                uint16_t o = 0;
                for (int bit = 0; bit < 16; bit++) {
                    const bool on = d >> bit & 1;
                    if (fill_xor) { carry ^= on; o |= uint16_t(carry << bit); }        // EFE: carry, without the left edge
                    else { o |= uint16_t((on || carry) << bit); carry ^= on; }
                }
                d = o;
            }
            if (d) blt_zero = false;
            if (ud) { chip_w16(dp, d); dp += uint32_t(step); }
        }
        if (ua) ap += uint32_t(mod(BLTAMOD));
        if (ub) bp += uint32_t(mod(BLTBMOD));
        if (uc) cp += uint32_t(mod(BLTCMOD));
        if (ud) dp += uint32_t(mod(BLTDMOD));
    }
    raise(INT_BLIT);
}

void Amiga::blit_line(int height) {
    const uint16_t c0 = R(BLTCON0);
    uint16_t c1 = R(BLTCON1);
    int ash = c0 >> 12, bsh = c1 >> 12;
    uint32_t &ap = ptr[BLTAPT / 2], &cp = ptr[BLTCPT / 2], &dp = ptr[BLTDPT / 2];
    int16_t err = int16_t(ap);
    bool sign = c1 & 0x40, dot = false;
    const uint16_t tex = R(BLTBDAT);
    const int cmod = int16_t(R(BLTCMOD) & 0xFFFE);
    const auto dx = [&](bool left) {
        if (left) { if (ash-- == 0) { ash = 15; cp -= 2; } } else if (++ash == 16) { ash = 0; cp += 2; }
    };
    const auto dy = [&](bool up) { cp += uint32_t(up ? -cmod : cmod); dot = false; };
    for (int i = 0; i < height; i++) {
        const uint16_t c = c0 & 0x200 ? chip_r16(cp) : R(BLTCDAT);
        const uint16_t a = uint16_t((R(BLTADAT) & R(BLTAFWM)) >> ash);
        const uint16_t b = tex >> ((16 - bsh) & 15) & 1 ? 0xFFFF : 0;                  // the pattern, from BLTCON1's bit on
        const bool draw_it = !((c1 & 2) && dot);
        const uint16_t d = minterm(uint8_t(c0), draw_it ? a : uint16_t(0), b, c);
        dot = true;
        if (d) blt_zero = false;
        const uint32_t at = i ? cp : dp;
        if (!sign) { if (c1 & 0x10) dy(c1 & 8); else dx(c1 & 8); }
        if (c1 & 0x10) dx(c1 & 4); else dy(c1 & 4);
        if (c0 & 0x800) err = int16_t(err + int16_t(R(sign ? BLTBMOD : BLTAMOD)));
        sign = err < 0;
        if (c0 & 0x100) chip_w16(at, d);
        bsh = (bsh + 15) & 15;
    }
    ap = (ap & 0xFFFF0000) | uint16_t(err);
    dp = cp;
    R(BLTCON0) = uint16_t((c0 & 0xFFF) | ash << 12);
    R(BLTCON1) = uint16_t((c1 & 0xFBF) | bsh << 12 | (sign ? 0x40 : 0));
}

// ---- the sprites ----

void Amiga::sprite_place(int n) {
    Sprite& s = sprite[n];
    const uint16_t pos = R(SPR0POS + n * 8), ctl = R(SPR0POS + n * 8 + 2);
    s.x = (pos & 0xFF) << 1 | (ctl & 1);
    s.from = pos >> 8 | (ctl & 4) << 6;
    s.to = ctl >> 8 | (ctl & 2) << 7;
    s.attached = ctl & 0x80;
}

// the two words of each sprite for this line: its data, or its next position
void Amiga::sprite_dma() {
    if ((dmacon & (DMA_ON | DMA_SPR)) != (DMA_ON | DMA_SPR) || v < SPRITE_LINE) return;
    for (int n = 0; n < 8; n++) {
        Sprite& s = sprite[n];
        const int r = SPR0POS + n * 8;
        uint32_t& at = ptr[(SPR0PT + n * 4) / 2];
        if (v == s.from && v != SPRITE_LINE) s.on = true;
        const bool place = v == SPRITE_LINE || (s.on && v == s.to);
        if (place) s.on = false;
        if (!place && !s.on) continue;
        const uint16_t w0 = chip_r16(at), w1 = chip_r16(at + 2);
        at += 4;
        custom_write(place ? r : r + 6, place ? w0 : w1);
        custom_write(place ? r + 2 : r + 4, place ? w1 : w0);
    }
}

int Amiga::sprite_pixel(int x, int& pair) const {
    const auto bits = [&](const Sprite& s) {
        const int p = (x >> 1) - s.x - 1;
        return s.armed && p >= 0 && p < 16 ? (s.a >> (15 - p) & 1) | (s.b >> (15 - p) & 1) << 1 : 0;
    };
    for (pair = 0; pair < 4; pair++) {
        const Sprite &even = sprite[pair * 2], &odd = sprite[pair * 2 + 1];
        const int e = bits(even), o = bits(odd);
        if (!e && !o) continue;
        const int eb = (R(BPLCON4) >> 4 & 15) * 16, ob = (R(BPLCON4) & 15) * 16;
        if (odd.attached) return ob + (o << 2 | e);
        return e ? eb + pair * 4 + e : ob + pair * 4 + o;
    }
    return -1;
}

// ---- the display ----

void Amiga::line_start() {
    const int strt = R(DIWSTRT) >> 8, stop = R(DIWSTOP) >> 8;
    const uint16_t hi = R(DIWHIGH);
    const int vstrt = strt | (hi ? (hi & 7) << 8 : 0);
    const int vstop = stop | (hi ? (hi >> 8 & 7) << 8 : (~stop & 0x80) << 1);
    if (v == vstrt) diw_v = true;
    if (v == vstop) diw_v = false;
    drawn = 0;
    fetched = stepped = false;
    fetch_words = 0;
    sprite_dma();
}

// the line's bitplane words, all at DDFSTRT
void Amiga::fetch() {
    fetched = true;
    const int n = planes();
    if (!diw_v || !n || (dmacon & (DMA_ON | DMA_BPL)) != (DMA_ON | DMA_BPL)) return;
    const bool hires = R(BPLCON0) & 0x8000;
    const int a = R(DDFSTRT) & 0xFC, b = R(DDFSTOP) & 0xFC;
    if (b < a) return;
    fetch_planes = std::min(n, 8);
    fetch_words = hires ? (b - a + 7) / 8 * 2 + 2 : (b - a + 7) / 8 + 1;
    fetch_x = hires ? a * 4 + 18 : a * 4 + 34;
    for (int p = 0; p < fetch_planes; p++) {
        uint32_t& at = ptr[(BPL1PT + p * 4) / 2];
        for (int w = 0; w < fetch_words; w++, at += 2) plane[p][w] = chip_r16(at);
    }
}

void Amiga::draw_to(int h) {
    const int start = R(DDFSTRT) & 0xFC, stop = (R(DDFSTOP) & 0xFC) + 8;
    while (drawn < h) {
        if (!fetched && drawn >= start) fetch();
        if (fetched && !stepped && drawn >= stop) {
            stepped = true;
            if (fetch_words)
                for (int p = 0; p < fetch_planes; p++)
                    ptr[(BPL1PT + p * 4) / 2] += uint32_t(int16_t(R(p & 1 ? BPL2MOD : BPL1MOD) & 0xFFFE));
        }
        int to = h;
        if (!fetched && start > drawn) to = std::min(to, start);
        else if (!stepped && stop > drawn) to = std::min(to, stop);
        draw(drawn, to);
        drawn = to;
    }
}

void Amiga::draw(int from, int to) {
    uint32_t* out = &fb[size_t(v) * FB_W];
    const uint16_t c0 = R(BPLCON0), hi = R(DIWHIGH);
    const int left = ((R(DIWSTRT) & 0xFF) | (hi ? (hi & 0x20) << 3 : 0)) * 2;
    const int right = ((R(DIWSTOP) & 0xFF) | (hi ? (hi & 0x2000) >> 5 : 0x100)) * 2;
    const bool hires = c0 & 0x8000, ham = c0 & 0x800;
    const bool ehb = fetch_planes == 6 && !ham && !hires && !(R(BPLCON2) & 0x200);
    const int delay[2] = {(R(BPLCON1) & 15) * 2, (R(BPLCON1) >> 4 & 15) * 2};
    const uint8_t flip = uint8_t(R(BPLCON4) >> 8);
    const int per = hires ? 1 : 2, bits = fetch_words * 16;
    bool sprites = false;
    for (const Sprite& s : sprite) sprites |= s.armed;
    uint32_t held = from * 4 > left ? (from ? out[from * 4 - 1] : 0) : colour[0];
    for (int x = from * 4; x < to * 4; x++) {
        if (!diw_v || x < left || x >= right) { out[x] = held = colour[0]; continue; }
        int pair = 0;
        const int spr = sprites ? sprite_pixel(x, pair) : -1;
        const bool front = spr >= 0 && pair < (R(BPLCON2) >> 3 & 7);
        int i = 0;
        for (int p = 0; p < fetch_planes; p++) {
            const int s = x - fetch_x - delay[p & 1];
            const int px = s >= 0 ? s / per : -1;
            if (px >= 0 && px < bits) i |= (plane[p][px >> 4] >> (15 - (px & 15)) & 1) << p;
        }
        if (ham && fetch_planes >= 5) {
            const bool h8 = fetch_planes == 8;
            const int op = h8 ? i & 3 : i >> 4, val = h8 ? i >> 2 : i & 15;
            const uint32_t c = h8 ? uint32_t(val << 2 | val >> 4) : uint32_t(val * 17);
            if (op == 0) held = colour[val];
            else if (op == 1) held = (held & 0xFFFF00) | c;
            else if (op == 2) held = (held & 0x00FFFF) | c << 16;
            else held = (held & 0xFF00FF) | c << 8;
            out[x] = held;
        } else if (ehb && i >= 32) out[x] = colour[i & 31] >> 1 & 0x7F7F7F;
        else out[x] = colour[(i ^ flip) & 255];
        if (front || (spr >= 0 && !i)) out[x] = colour[spr];
    }
}

void Amiga::line_end() {
    copper(LINE_CCK);
    draw_to(LINE_CCK);
    cop_free = std::max(0, cop_free - LINE_CCK);
    e_clock += LINE_CCK;
    cia_clock(e_clock / 5);
    e_clock %= 5;
    ciab.tod = (ciab.tod + 1) & 0xFFFFFF;
    v++;
}

bool Amiga::run_frame() {
    while (v < LINES) {
        while (cck < LINE_CCK) {
            copper(cck + 1);
            if (!traps.empty()) {
                if (const auto t = traps.find(cpu.pc); t != traps.end()) { if (t->second(*this)) continue; }
            }
            cpu_debt += m68k_step(cpu);
            instructions++;
            cck += cpu_debt / CPU_PER_CCK;
            cpu_debt %= CPU_PER_CCK;
        }
        const int over = cck - LINE_CCK;
        line_end();
        cck = over;
        if (v < LINES) line_start();
    }
    v = 0;
    ciaa.tod = (ciaa.tod + 1) & 0xFFFFFF;
    line_start();
    cop_pc = ptr[COP1LC / 2];
    cop_run = true;
    cop_wait = false;
    cop_free = 0;
    raise(INT_VERTB);
    frame++;
    return !cpu.halted;
}
