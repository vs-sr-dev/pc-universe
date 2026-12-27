#include "disc.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

static uint32_t le32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | uint32_t(p[3]) << 24; }

static std::string upper(std::string s) {
    for (char& c : s) c = char(std::toupper(uint8_t(c)));
    return s;
}

// the PCM of a WAV file: its place and size
static bool wav_data(const std::string& path, uint64_t& start, uint64_t& size) {
    std::ifstream f(path, std::ios::binary);
    uint8_t h[12];
    if (!f.read(reinterpret_cast<char*>(h), 12) || memcmp(h, "RIFF", 4) || memcmp(h + 8, "WAVE", 4)) return false;
    uint64_t at = 12;
    while (f.seekg(std::streamoff(at)) && f.read(reinterpret_cast<char*>(h), 8)) {
        const uint32_t n = le32(h + 4);
        if (!memcmp(h, "data", 4)) { start = at + 8; size = n; return true; }
        at += 8 + uint64_t(n) + (n & 1);
    }
    return false;
}

bool Disc::open(const std::string& cue, std::string& err) {
    std::ifstream f(cue);
    if (!f) { err = "cannot open " + cue; return false; }
    const fs::path dir = fs::path(cue).parent_path();
    std::string line, file, type;
    std::vector<uint32_t> index;             // each track's INDEX 01, in sectors of its file
    std::vector<uint32_t> pregap;            // each track's PREGAP: silence that no file holds
    auto msf = [](const std::string& s) {
        int m = 0, sec = 0, fr = 0;
        sscanf(s.c_str(), "%d:%d:%d", &m, &sec, &fr);
        return uint32_t((m * 60 + sec) * 75 + fr);
    };
    while (std::getline(f, line)) {
        const size_t b = line.find_first_not_of(" \t");
        if (b == std::string::npos) continue;
        line = line.substr(b);
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (line.rfind("FILE", 0) == 0) {
            const size_t q = line.find('"'), r = line.rfind('"');
            if (q == std::string::npos || r <= q) { err = "bad FILE line in the cue sheet"; return false; }
            file = (dir / line.substr(q + 1, r - q - 1)).string();
            type = upper(line.substr(r + 1));
        } else if (line.rfind("TRACK", 0) == 0) {
            char kind[32] = {};
            Track t;
            sscanf(line.c_str(), "TRACK %d %31s", &t.number, kind);
            t.file = file;
            const std::string k = kind;
            if (k == "AUDIO") { t.audio = true; t.sector_size = 2352; }
            else if (k == "MODE1/2048") { t.sector_size = 2048; }
            else if (k == "MODE1/2352") { t.sector_size = 2352; t.data_offset = 16; }
            else if (k == "MODE2/2352") { t.sector_size = 2352; t.data_offset = 24; }
            else { err = "track mode not supported: " + k; return false; }
            tracks.push_back(t);
            index.push_back(0);
            pregap.push_back(0);
        } else if (line.rfind("PREGAP", 0) == 0 && !tracks.empty()) {
            pregap.back() = msf(line.substr(6));
        } else if (line.rfind("INDEX 01", 0) == 0 && !tracks.empty()) {
            index.back() = msf(line.substr(8));
        }
    }
    uint32_t lba = 0;
    for (size_t i = 0; i < tracks.size(); i++) {
        Track& t = tracks[i];
        std::error_code ec;
        uint64_t size = fs::file_size(t.file, ec), start = 0;
        if (ec) { err = "cannot open " + t.file; return false; }
        uint64_t s = 0, n = 0;
        if (t.audio && wav_data(t.file, s, n)) { start = s; size = n; }
        const uint32_t in_file = uint32_t(size / uint64_t(t.sector_size));
        const bool same = i + 1 < tracks.size() && tracks[i + 1].file == t.file;
        t.file_start = start + uint64_t(index[i]) * uint64_t(t.sector_size);
        t.sectors = (same ? index[i + 1] : in_file) - index[i];
        lba += pregap[i];
        t.lba = lba;
        lba += t.sectors;
    }
    if (tracks.empty() || tracks[0].audio) { err = "no data track"; return false; }
    uint8_t pvd[2048];
    if (!read_sector(16, pvd) || memcmp(pvd + 1, "CD001", 5)) { err = "no ISO 9660 volume on track 1"; return false; }
    if (!walk(le32(pvd + 156 + 2), le32(pvd + 156 + 10), "", 0)) { err = "damaged ISO 9660 directory"; return false; }
    return true;
}

bool Disc::read_sector(uint32_t lba, uint8_t* out) const {
    const Track& t = tracks[0];
    if (lba >= t.sectors) return false;
    std::ifstream f(t.file, std::ios::binary);
    f.seekg(std::streamoff(t.file_start + uint64_t(lba) * uint64_t(t.sector_size) + uint64_t(t.data_offset)));
    return bool(f.read(reinterpret_cast<char*>(out), 2048));
}

bool Disc::walk(uint32_t extent, uint32_t size, const std::string& prefix, int depth) {
    if (depth > 8) return false;
    std::vector<uint8_t> d;
    if (!read({"", extent, size}, d)) return false;
    for (size_t i = 0; i + 33 <= d.size();) {
        const uint8_t n = d[i];
        if (!n) { i = (i / 2048 + 1) * 2048; continue; }        // records do not cross sectors
        const uint8_t len = d[i + 32];
        if (i + n > d.size() || 33 + size_t(len) > n) return false;
        std::string name(reinterpret_cast<char*>(&d[i + 33]), len);
        const uint32_t ext = le32(&d[i + 2]), sz = le32(&d[i + 10]);
        const bool dir = d[i + 25] & 2;
        i += n;
        if (len == 1 && uint8_t(name[0]) <= 1) continue;         // "." and ".."
        name = upper(name.substr(0, name.find(';')));
        if (dir) { if (!walk(ext, sz, prefix + name + "/", depth + 1)) return false; }
        else files.push_back({prefix + name, ext, sz});
    }
    return true;
}

const DiscFile* Disc::find(std::string name) const {
    name = upper(name);
    if (const size_t c = name.find(':'); c != std::string::npos) name = name.substr(c + 1);
    while (!name.empty() && name[0] == '/') name.erase(0, 1);
    for (const DiscFile& f : files) if (f.path == name) return &f;
    return nullptr;
}

bool Disc::read(const DiscFile& f, std::vector<uint8_t>& out) const {
    out.assign((size_t(f.size) + 2047) / 2048 * 2048, 0);
    for (size_t i = 0; i * 2048 < out.size(); i++)
        if (!read_sector(f.extent + uint32_t(i), &out[i * 2048])) return false;
    out.resize(f.size);
    return true;
}

const Track* Disc::track(int number) const {
    for (const Track& t : tracks) if (t.number == number) return &t;
    return nullptr;
}
