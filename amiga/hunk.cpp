#include "hunk.h"
#include <cstring>

std::vector<uint32_t> hunk_load(const std::vector<uint8_t>& f, uint8_t* ram, uint32_t ram_size,
                                uint32_t base, std::string& err) {
    size_t p = 0;
    bool bad = false;
    auto next = [&]() -> uint32_t {
        if (p + 4 > f.size()) { bad = true; return 0; }
        const uint32_t v = uint32_t(f[p]) << 24 | f[p + 1] << 16 | f[p + 2] << 8 | f[p + 3];
        p += 4;
        return v;
    };
    auto fail = [&](const char* why) { err = why; return std::vector<uint32_t>{}; };
    if (next() != 0x3F3) return fail("not a load file");
    if (next()) return fail("resident libraries in a load file are not supported");
    const uint32_t count = next(), first = next(), last = next();
    if (bad || !count || count > 4096 || last < first || last - first + 1 != count) return fail("bad hunk header");
    std::vector<uint32_t> at, size;
    for (uint32_t i = 0; i < count; i++) {
        const uint32_t n = next();
        if ((n >> 30) == 3) next();                       // an extra word of memory flags
        const uint32_t bytes = (n & 0x3FFFFFFF) * 4;
        if (bad || bytes > ram_size || base > ram_size - bytes) return fail("the hunks do not fit in memory");
        at.push_back(base);
        size.push_back(bytes);
        memset(ram + base, 0, bytes);
        base += bytes;
    }
    for (uint32_t h = 0; h < count && p < f.size();) {
        const uint32_t type = next() & 0x3FFFFFFF;
        if (type == 0x3E9 || type == 0x3EA) {             // CODE, DATA
            const uint32_t n = (next() & 0x3FFFFFFF) * 4;
            if (bad || n > size[h] || n > f.size() - p) return fail("bad CODE or DATA hunk");
            memcpy(ram + at[h], &f[p], n);
            p += n;
        } else if (type == 0x3EB) {                       // BSS
            next();
        } else if (type == 0x3EC) {                       // RELOC32
            while (const uint32_t n = next()) {
                const uint32_t to = next();
                if (bad || to >= count) return fail("bad relocation");
                for (uint32_t i = 0; i < n; i++) {
                    const uint32_t o = next();
                    if (bad || size[h] < 4 || o > size[h] - 4) return fail("bad relocation");
                    uint8_t* q = ram + at[h] + o;
                    const uint32_t v = (uint32_t(q[0]) << 24 | q[1] << 16 | q[2] << 8 | q[3]) + at[to];
                    q[0] = uint8_t(v >> 24); q[1] = uint8_t(v >> 16); q[2] = uint8_t(v >> 8); q[3] = uint8_t(v);
                }
            }
        } else if (type == 0x3F2) {                       // END
            h++;
        } else if (type == 0x3F0) {                       // SYMBOL
            while (const uint32_t n = next()) p += size_t(n & 0xFFFFFF) * 4 + 4;
        } else if (type == 0x3F1) {                       // DEBUG
            p += size_t(next()) * 4;
        } else return fail("hunk type not supported");
        if (bad) return fail("the load file is cut short");
    }
    return at;
}
