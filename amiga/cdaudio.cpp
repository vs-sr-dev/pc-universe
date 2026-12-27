#include "cdaudio.h"
#include <cstring>

void CdAudio::close() {
    if (f) fclose(f);
    f = nullptr;
    left = 0;
    now = 0;
}

bool CdAudio::open(int n) {
    close();
    const Track* t = disc.track(n);
    if (!t || !t->audio) return false;
    f = fopen(t->file.c_str(), "rb");
    if (!f || _fseeki64(f, int64_t(t->file_start), SEEK_SET)) { close(); return false; }
    left = uint64_t(t->sectors) * 2352;
    now = n;
    return true;
}

bool CdAudio::play(int n, int count) {
    const std::lock_guard<std::mutex> g(lock);
    paused = false;
    last = n + count - 1;
    return open(n);
}
void CdAudio::stop() {
    const std::lock_guard<std::mutex> g(lock);
    close();
}
void CdAudio::pause(bool on) {
    const std::lock_guard<std::mutex> g(lock);
    paused = on;
}
int CdAudio::track() {
    const std::lock_guard<std::mutex> g(lock);
    return now;
}

void CdAudio::read(int16_t* out, size_t frames) {
    const std::lock_guard<std::mutex> g(lock);
    uint8_t* p = reinterpret_cast<uint8_t*>(out);
    size_t want = frames * 4;
    while (want && f && !paused) {
        const size_t n = fread(p, 1, want < left ? want : size_t(left), f);
        p += n;
        want -= n;
        left -= n;
        if (!n || !left) { if (now < last) open(now + 1); else close(); }
    }
    memset(p, 0, want);
}
