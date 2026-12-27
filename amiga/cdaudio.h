// The disc's audio tracks as a stream of 44.1 kHz stereo samples.
#pragma once
#include <cstdint>
#include <cstdio>
#include <mutex>
#include "disc.h"

class CdAudio {
public:
    explicit CdAudio(const Disc& d) : disc(d) {}
    ~CdAudio() { stop(); }
    CdAudio(const CdAudio&) = delete;
    CdAudio& operator=(const CdAudio&) = delete;

    bool play(int track, int count = 1);         // from its start, to the end of the last one
    void stop();
    void pause(bool on);
    int track();                                 // the one playing, 0 for none
    void read(int16_t* out, size_t frames);      // silence once it is over; from any thread

private:
    const Disc& disc;
    std::mutex lock;
    FILE* f = nullptr;
    uint64_t left = 0;                           // bytes of the track still to play
    int now = 0, last = 0;
    bool paused = false;
    bool open(int track);
    void close();
};
