// AmigaDOS load files ("hunks"): LoadSeg into the machine's memory.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

// Places the hunks one after another from `base` (long-aligned) and relocates them.
// Returns the hunks' addresses; empty, with `err` set, when the file is not one.
std::vector<uint32_t> hunk_load(const std::vector<uint8_t>& file, uint8_t* ram, uint32_t ram_size,
                                uint32_t base, std::string& err);
