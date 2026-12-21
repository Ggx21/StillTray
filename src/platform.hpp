#pragma once
#include "library.hpp"
#include <windows.h>
#include <shobjidl.h>
#include <wrl/client.h>
#include <cstdint>
#include <memory>
#include <optional>

namespace st {
template <class T> using Ptr = Microsoft::WRL::ComPtr<T>;

class WinDesktop final : public Desktop {
    Ptr<IDesktopWallpaper> api;
public:
    WinDesktop();
    List monitors() override;
    Str current(const Str& id) override;
    bool set(const Str& id, const Str& path) override;
};
fs::path statePath();
Str chooseRoot(HWND parent, const Str& previous);
std::optional<List> scan(const Str& root);
struct Pixels {
    unsigned w = 0, h = 0;
    std::vector<std::uint32_t> data;
};
bool decode(const fs::path& input, Pixels* out = nullptr);
bool savePNG(const fs::path& file, int w, int h, void* bgra);
Str quoteMenu(Str text);
bool chinese();
inline Str tr(const wchar_t* zh, const wchar_t* en) { return chinese() ? zh : en; }
} // namespace st
