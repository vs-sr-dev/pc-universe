// The CD32's non-volatile memory: a 24C08, 1 KB, on two wires that Akiko drives.
#pragma once
#include <cstdint>
#include <filesystem>
#include <vector>

struct Eeprom {
    std::vector<uint8_t> mem = std::vector<uint8_t>(1024, 0xFF);
    bool dirty = false;                          // written since it was last saved

    bool load(const std::filesystem::path& path); // false if there is no such file, or it is not 1 KB
    bool save(const std::filesystem::path& path); // through a temporary file; clears `dirty`
    // The same, but what the file held goes to a folder `previous` beside it first, under the time it was
    // written.  If that cannot be done, nothing is written.
    bool save_keeping(const std::filesystem::path& path);

    void wires(bool scl, bool sda);              // as the machine drives them
    bool sda() const { return out; }             // what the chip lets the line be

private:
    enum State { IDLE, DEVICE, ADDRESS, WRITE, READ } state = IDLE;
    bool scl_was = true, sda_was = true, out = true;
    int bits = 0;                                // of the byte: 0-8, 9 in its acknowledge
    uint8_t shift = 0;
    uint16_t at = 0;
    bool acknowledged = false;
    void received();
};
