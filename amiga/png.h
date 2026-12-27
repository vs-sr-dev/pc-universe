// A PNG writer (stored, not compressed) for the headless snapshots.
#pragma once
#include <cstdint>
#include <string>

bool png_write(const std::string& path, const uint32_t* xrgb, int width, int height, int stride);
