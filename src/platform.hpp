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
Str chooseRoot(HWND parent, const Str& previous, const Str& title = {});
Str chooseCSV(HWND parent);
struct ByPath {
    bool operator()(const Str& a,const Str& b) const {
        return CompareStringOrdinal(a.c_str(),-1,b.c_str(),-1,TRUE)==CSTR_LESS_THAN;
    }
};
struct ScanFilter {
    std::set<Str,ByPath> names;
    bool keepRoot=false;
};
std::optional<List> scan(const Str& root, Layout layout = Layout::Flat, const ScanFilter* filter=nullptr);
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
