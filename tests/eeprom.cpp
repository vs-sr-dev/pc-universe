// The 24C08 driven as a program drives it: what is written comes back, a page wraps, other chips' addresses are refused.
#include <cstdio>
#include <cstdlib>
#include "../amiga/eeprom.h"

static Eeprom e;
static bool line = true;
static void w(bool scl, bool sda) { line = sda; e.wires(scl, sda); }
static void start() { w(false, true); w(true, true); w(true, false); w(false, false); }
static void stop() { w(false, false); w(true, false); w(true, true); }
static bool send(int b) {
    for (int i = 7; i >= 0; i--) { const bool d = b >> i & 1; w(false, d); w(true, d); w(false, d); }
    w(false, true); w(true, true);
    const bool ack = !e.sda();
    w(false, true);
    return ack;
}
static int receive(bool more) {
    int b = 0;
    for (int i = 0; i < 8; i++) { w(false, true); w(true, true); b = b << 1 | int(e.sda()); w(false, true); }
    w(false, !more); w(true, !more); w(false, !more);
    return b;
}
static void check(bool ok, const char* what) { if (!ok) { printf("FAILED: %s\n", what); exit(1); } }

int main() {
    start();
    check(send(0xA4) && send(0xA5), "address acknowledged");
    for (int i = 0; i < 4; i++) check(send(0x10 + i), "data acknowledged");
    stop();
    check(e.dirty && e.mem[0x2A5] == 0x10 && e.mem[0x2A8] == 0x13, "written in place");
    start(); send(0xA4); send(0xA5);
    start(); check(send(0xA5), "read acknowledged");
    for (int i = 0; i < 4; i++) check(receive(i < 3) == 0x10 + i, "read back in sequence");
    stop();
    start(); send(0xA0); send(0x0F); send(0x55); send(0x66); stop();
    check(e.mem[0x0F] == 0x55 && e.mem[0x00] == 0x66 && e.mem[0x10] == 0xFF, "a write stays in its page");
    start(); check(!send(0xA8), "beyond 1 KB there is no chip"); stop();
    puts("eeprom: ok");
}
