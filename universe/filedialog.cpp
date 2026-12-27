#include "filedialog.h"

namespace fs = std::filesystem;

fs::path newest_file(const fs::path& folder, const char* extension) {
    fs::path best;
    fs::file_time_type when{};
    std::error_code ec;
    for (fs::directory_iterator i(folder, ec), end; !ec && i != end; i.increment(ec)) {
        std::error_code e;
        const fs::file_time_type t = i->last_write_time(e);
        if (e || i->path().extension() != extension || (!best.empty() && t <= when)) continue;
        best = i->path().filename();
        when = t;
    }
    return best;
}

#ifdef _WIN32
#include <SDL2/SDL_syswm.h>
#include <windows.h>
#include <commdlg.h>

fs::path file_dialog(SDL_Window* over, bool saving, const fs::path& folder, const fs::path& name) {
    std::error_code ec;
    fs::create_directories(folder, ec);
    const std::wstring dir = fs::absolute(folder, ec).make_preferred().wstring();
    wchar_t file[4096] = {};
    name.wstring().copy(file, 4095);
    SDL_SysWMinfo info;
    SDL_VERSION(&info.version);
    OPENFILENAMEW o = {};
    o.lStructSize = sizeof o;
    if (over && SDL_GetWindowWMInfo(over, &info)) o.hwndOwner = info.info.win.window;
    o.lpstrFilter = L"CD32 memory (*.nvr)\0*.nvr\0*.*\0*.*\0";
    o.lpstrFile = file;
    o.nMaxFile = 4096;
    o.lpstrInitialDir = dir.c_str();
    o.lpstrDefExt = L"nvr";
    o.Flags = OFN_EXPLORER | OFN_NOCHANGEDIR | OFN_HIDEREADONLY | OFN_PATHMUSTEXIST | (saving ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
    if (!(saving ? GetSaveFileNameW(&o) : GetOpenFileNameW(&o))) return {};
    return file;
}
#else
fs::path file_dialog(SDL_Window*, bool, const fs::path&, const fs::path&) { return {}; }
#endif
