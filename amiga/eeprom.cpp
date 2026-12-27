#include "eeprom.h"
#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

bool Eeprom::load(const fs::path& path) {
    std::ifstream f(path, std::ios::binary);
    std::vector<uint8_t> d((std::istreambuf_iterator<char>(f)), {});
    if (d.size() != mem.size()) return false;
    mem = std::move(d);
    dirty = false;
    return true;
}

bool Eeprom::save(const fs::path& path) {
    std::error_code ec;
    if (const fs::path dir = path.parent_path(); !dir.empty()) fs::create_directories(dir, ec);
    fs::path tmp = path;
    tmp += ".tmp";
    {
        std::ofstream f(tmp, std::ios::binary);
        f.write(reinterpret_cast<const char*>(mem.data()), std::streamsize(mem.size()));
        if (!f.flush()) return false;
    }
    fs::rename(tmp, path, ec);
    if (ec) return false;
    dirty = false;
    return true;
}

bool Eeprom::save_keeping(const fs::path& path) {
    std::error_code ec;
    if (fs::exists(path, ec)) {
        Eeprom old;
        if (old.load(path) && old.mem == mem) { dirty = false; return true; }
        const auto written = fs::last_write_time(path, ec);
        if (ec) return false;
        // the file's clock is not the system's: by how long ago it was
        const time_t t = time(nullptr) - time_t(std::chrono::duration_cast<std::chrono::seconds>(fs::file_time_type::clock::now() - written).count());
        char stamp[32];
        strftime(stamp, sizeof stamp, " (%Y-%m-%d %H-%M-%S", localtime(&t));
        const fs::path dir = path.parent_path() / "previous";
        fs::create_directories(dir, ec);
        fs::path copy;
        for (int n = 1; copy.empty() || fs::exists(copy); n++) {
            fs::path name = path.stem();
            name += stamp;
            name += n > 1 ? "-" + std::to_string(n) + ")" : ")";
            name += path.extension();
            copy = dir / name;
        }
        if (!fs::copy_file(path, copy, ec) || ec) return false;
        fs::last_write_time(copy, written, ec);
    }
    return save(path);
}

// a whole byte from the machine: `out` low acknowledges it
void Eeprom::received() {
    switch (state) {
    case DEVICE:
        // 1010, A2 (the chip answers to 0), two bits of the address, read or write
        if ((shift & 0xF8) != 0xA0) { state = IDLE; return; }
        at = uint16_t((at & 0xFF) | (shift & 6) << 7);
        state = shift & 1 ? READ : ADDRESS;
        break;
    case ADDRESS:
        at = uint16_t((at & 0x300) | shift);
        state = WRITE;
        break;
    case WRITE:
        if (mem[at] != shift) { mem[at] = shift; dirty = true; }
        at = uint16_t((at & 0x3F0) | ((at + 1) & 15));         // a write stays in its page of 16
        break;
    default:
        return;
    }
    out = false;
}

void Eeprom::wires(bool scl, bool sda) {
    if (scl && scl_was) {
        if (sda_was && !sda) { state = DEVICE; bits = 0; out = true; }     // START
        if (!sda_was && sda) { state = IDLE; out = true; }                 // STOP
    } else if (scl && !scl_was && state != IDLE) {
        if (bits < 8) { shift = uint8_t(shift << 1 | int(sda)); bits++; }
        else if (bits == 8) { acknowledged = !sda || !out; bits = 9; }     // by the machine, or by the chip itself
    } else if (!scl && scl_was && state != IDLE) {
        const bool sending = state == READ;
        if (bits == 8) {
            out = true;                                                    // the machine's turn to acknowledge
            if (!sending) received();
        } else if (bits == 9) {
            bits = 0;
            out = true;
            if (sending) {
                if (!acknowledged) state = IDLE;
                else { shift = mem[at]; at = (at + 1) & 0x3FF; out = shift & 0x80; }
            }
        } else if (sending && bits > 0) {
            out = shift & 0x80;                                            // shifted as each bit was read
        }
    }
    scl_was = scl;
    sda_was = sda;
}
