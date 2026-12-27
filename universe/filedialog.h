// The system's own dialog to choose a save.
#pragma once
#include <filesystem>
struct SDL_Window;

#ifdef _WIN32
static constexpr bool FILE_DIALOG = true;
#else
static constexpr bool FILE_DIALOG = false;
#endif
// `name` is proposed; empty if it is closed without choosing
std::filesystem::path file_dialog(SDL_Window* over, bool saving, const std::filesystem::path& folder, const std::filesystem::path& name);
// the name of the one written last, or empty
std::filesystem::path newest_file(const std::filesystem::path& folder, const char* extension);
