// A CD image: a cue sheet, its data track's ISO 9660 files and its audio tracks.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

struct Track {
    int number = 0;
    bool audio = false;
    std::string file;
    int sector_size = 2048;      // bytes per sector in the file
    int data_offset = 0;         // where a data sector's 2048 bytes start
    uint64_t file_start = 0;     // the track's first byte in the file (a WAV's header skipped)
    uint32_t sectors = 0;
    uint32_t lba = 0;            // the track's first sector on the disc
};

struct DiscFile {
    std::string path;            // upper case, '/' between directories, no version
    uint32_t extent = 0, size = 0;
};

struct Disc {
    std::vector<Track> tracks;
    std::vector<DiscFile> files;

    bool open(const std::string& cue, std::string& err);
    bool read_sector(uint32_t lba, uint8_t* out2048) const;
    // by path, in any case; "cd0:" and a leading '/' are ignored
    const DiscFile* find(std::string name) const;
    bool read(const DiscFile& f, std::vector<uint8_t>& out) const;
    const Track* track(int number) const;

private:
    bool walk(uint32_t extent, uint32_t size, const std::string& prefix, int depth);
};
