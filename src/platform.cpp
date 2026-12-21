#include "platform.hpp"
#include <shlobj.h>
#include <wincodec.h>
#include <cmath>

namespace st {
WinDesktop::WinDesktop() {
    CoCreateInstance(CLSID_DesktopWallpaper,nullptr,CLSCTX_ALL,IID_PPV_ARGS(&api));
}
List WinDesktop::monitors() {
    List ids;
    UINT count = 0;
    if (api && SUCCEEDED(api->GetMonitorDevicePathCount(&count))) {
        for (UINT i=0; i<count; ++i) {
            PWSTR id = nullptr;
            RECT rc{};
            if (SUCCEEDED(api->GetMonitorDevicePathAt(i,&id)) && id &&
                api->GetMonitorRECT(id,&rc)==S_OK && !IsRectEmpty(&rc))
                ids.emplace_back(id);
            CoTaskMemFree(id);
        }
    }
    return ids;
}
Str WinDesktop::current(const Str& id) {
    PWSTR s = nullptr;
    Str value;
    if (api && SUCCEEDED(api->GetWallpaper(id.c_str(),&s)) && s) value = s;
    CoTaskMemFree(s);
    return value;
}
bool WinDesktop::set(const Str& id, const Str& path) {
    return api && SUCCEEDED(api->SetWallpaper(id.c_str(),path.empty()?nullptr:path.c_str()));
}
fs::path statePath() {
    PWSTR folder = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&folder))) return {};
    fs::path result = fs::path(folder)/L"StillTray"/L"state.txt";
    CoTaskMemFree(folder);
    return result;
}
static Str choose(HWND parent, const Str& previous, const Str& title, bool csv) {
    Ptr<IFileOpenDialog> dialog;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&dialog)))) return {};
    dialog->SetOptions((csv ? FOS_FILEMUSTEXIST : FOS_PICKFOLDERS) |
                       FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST | FOS_DONTADDTORECENT | FOS_NOCHANGEDIR);
    if (csv) {
        const COMDLG_FILTERSPEC filter{L"CSV (*.csv)", L"*.csv"};
        dialog->SetFileTypes(1,&filter);
    }
    dialog->SetTitle(title.c_str());
    Ptr<IShellItem> item;
    if (!previous.empty() && SUCCEEDED(SHCreateItemFromParsingName(
            previous.c_str(),nullptr,IID_PPV_ARGS(&item)))) dialog->SetFolder(item.Get());
    item.Reset();
    if (FAILED(dialog->Show(parent)) || FAILED(dialog->GetResult(&item))) return {};
    PWSTR s = nullptr;
    if (FAILED(item->GetDisplayName(SIGDN_FILESYSPATH,&s))) return {};
    Str result(s);
    CoTaskMemFree(s);
    return result;
}
Str chooseRoot(HWND parent, const Str& previous, const Str& title) {
    return choose(parent,previous,title.empty()?tr(L"选择本地图片文件夹",L"Choose a local picture folder"):title,false);
}
Str chooseCSV(HWND parent) {
    return choose(parent,{},tr(L"选择壁纸清单（UTF-8 CSV）",L"Choose a wallpaper list (UTF-8 CSV)"),true);
}
static bool ordinary(DWORD attr) {
    constexpr DWORD skipped = FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_OFFLINE |
        FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_DIRECTORY |
        FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS | FILE_ATTRIBUTE_RECALL_ON_OPEN;
    return attr != INVALID_FILE_ATTRIBUTES && (attr & skipped) == 0;
}
std::optional<List> scan(const Str& root, Layout layout, const ScanFilter* filter) {
    const bool recursive=layout!=Layout::Flat;
    if (!validRoot(root,recursive)) return {};
    fs::path folder(root);
    bool share=root.starts_with(L"\\\\");
    if (!share) {
        const auto drive=GetDriveTypeW(folder.root_path().c_str());
        if (drive!=DRIVE_FIXED && drive!=DRIVE_REMOVABLE && drive!=DRIVE_RAMDISK &&
            !(recursive && drive==DRIVE_REMOTE)) return {};
    }
    auto path=folder.root_path();
    for (auto& part : folder.relative_path()) {
        path/=part;
        // GetFileAttributes is not supported on the share itself.
        if (share) { share=false; continue; }
        DWORD flags=GetFileAttributesW(path.c_str());
        if (flags==INVALID_FILE_ATTRIBUTES || (flags & FILE_ATTRIBUTE_REPARSE_POINT) ||
            !(flags & FILE_ATTRIBUTE_DIRECTORY)) return {};
    }
    List files, pending{L""};
    while (!pending.empty()) {
        auto prefix=std::move(pending.back());
        pending.pop_back();
        WIN32_FIND_DATAW f{};
        HANDLE search=FindFirstFileExW((folder/(prefix+L"*")).c_str(),FindExInfoBasic,&f,
                                       FindExSearchNameMatch,nullptr,0);
        if (search==INVALID_HANDLE_VALUE) {
            auto err=GetLastError();
            if (err==ERROR_FILE_NOT_FOUND || (!prefix.empty() &&
                (err==ERROR_ACCESS_DENIED || err==ERROR_PATH_NOT_FOUND))) continue;
            return {};
        }
        do {
            DWORD flags=f.dwFileAttributes;
            if (ordinary(flags) && pictureName(f.cFileName)) {
                if (!filter || (prefix.empty() && filter->keepRoot) || filter->names.contains(prefix+f.cFileName))
                    files.push_back(prefix+f.cFileName);
            }
            else if (recursive && (flags & FILE_ATTRIBUTE_DIRECTORY) &&
                     ordinary(flags & ~FILE_ATTRIBUTE_DIRECTORY) && pathComponent(f.cFileName) &&
                     std::count(prefix.begin(),prefix.end(),L'\\')<32 &&
                     (!filter || filter->names.contains(prefix+f.cFileName+L"\\")))
                pending.push_back(prefix+f.cFileName+L"\\");
        } while (FindNextFileW(search,&f));
        DWORD last=GetLastError();
        FindClose(search);
        if (last!=ERROR_NO_MORE_FILES) return {};
    }
    std::sort(files.begin(),files.end(),[](const Str& a, const Str& b) {
        return CompareStringOrdinal(a.c_str(),-1,b.c_str(),-1,TRUE) == CSTR_LESS_THAN;
    });
    return files;
}
// WIC parses only the three built-in static formats, in the caller's COM apartment.
// The cache stores a center crop, never the full-resolution source.
bool decode(const fs::path& input, Pixels* out) {
    if (!pictureName(input.filename().wstring()) ||
        !ordinary(GetFileAttributesW(input.c_str()))) return false;
    Ptr<IWICImagingFactory> factory;
    Ptr<IWICBitmapDecoder> decoder;
    Ptr<IWICBitmapFrameDecode> frame;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&factory)))) return false;
    auto ext = input.extension().wstring();
    auto& clsid = !_wcsicmp(ext.c_str(),L".png") ? CLSID_WICPngDecoder :
        (!_wcsicmp(ext.c_str(),L".bmp") ? CLSID_WICBmpDecoder : CLSID_WICJpegDecoder);
    Ptr<IWICStream> stream;
    if (FAILED(factory->CreateStream(&stream)) ||
        FAILED(stream->InitializeFromFilename(input.c_str(),GENERIC_READ)) ||
        FAILED(CoCreateInstance(clsid,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&decoder))) ||
        FAILED(decoder->Initialize(stream.Get(),WICDecodeMetadataCacheOnDemand)) ||
        FAILED(decoder->GetFrame(0,&frame))) return false;
    UINT w=0,h=0;
    if (FAILED(frame->GetSize(&w,&h)) || !w || !h || w > 32768 || h > 32768 ||
        std::uint64_t(w)*h > 120000000) return false;
    if (!out) {
        WICRect line{0,0,1,1};
        BYTE pixel[16]{};
        return SUCCEEDED(frame->CopyPixels(&line,16,16,pixel));
    }
    constexpr UINT width=400, height=250;
    WICRect crop{0,0,int(w),int(h)};
    if (w*height > h*width) {
        crop.Width = int(h*width/height);
        crop.X = (int(w)-crop.Width)/2;
    } else {
        crop.Height = std::max(1,int(w*height/width));
        crop.Y = (int(h)-crop.Height)/2;
    }
    Ptr<IWICBitmapClipper> clip;
    Ptr<IWICBitmapScaler> scale;
    Ptr<IWICFormatConverter> format;
    if (FAILED(factory->CreateBitmapClipper(&clip)) ||
        FAILED(clip->Initialize(frame.Get(),&crop)) ||
        FAILED(factory->CreateBitmapScaler(&scale)) ||
        FAILED(scale->Initialize(clip.Get(),width,height,WICBitmapInterpolationModeFant)) ||
        FAILED(factory->CreateFormatConverter(&format)) ||
        FAILED(format->Initialize(scale.Get(),GUID_WICPixelFormat32bppPBGRA,
            WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom))) return false;
    out->data.resize(width*height);
    if (FAILED(format->CopyPixels(nullptr,width*4,width*height*4,
                                  reinterpret_cast<BYTE*>(out->data.data())))) {
        out->data.clear();
        return false;
    }
    out->w=width;
    out->h=height;
    return true;
}
bool savePNG(const fs::path& file, int w, int h, void* bgra) {
    Ptr<IWICImagingFactory> f;
    Ptr<IWICStream> stream;
    Ptr<IWICBitmapEncoder> png;
    Ptr<IWICBitmapFrameEncode> frame;
    WICPixelFormatGUID fmt = GUID_WICPixelFormat32bppBGRA;
    return SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,
                                     IID_PPV_ARGS(&f))) &&
        SUCCEEDED(f->CreateStream(&stream)) &&
        SUCCEEDED(stream->InitializeFromFilename(file.c_str(),GENERIC_WRITE)) &&
        SUCCEEDED(f->CreateEncoder(GUID_ContainerFormatPng,nullptr,&png)) &&
        SUCCEEDED(png->Initialize(stream.Get(),WICBitmapEncoderNoCache)) &&
        SUCCEEDED(png->CreateNewFrame(&frame,nullptr)) && SUCCEEDED(frame->Initialize(nullptr)) &&
        SUCCEEDED(frame->SetSize(w,h)) && SUCCEEDED(frame->SetPixelFormat(&fmt)) &&
        fmt==GUID_WICPixelFormat32bppBGRA &&
        SUCCEEDED(frame->WritePixels(h,w*4,w*h*4,static_cast<BYTE*>(bgra))) &&
        SUCCEEDED(frame->Commit()) && SUCCEEDED(png->Commit());
}
Str quoteMenu(Str text) {
    for (size_t i=0; i<text.size(); ++i) if (text[i] == L'&') text.insert(i++,1,L'&');
    return text;
}
bool chinese() {
    static const bool zh = PRIMARYLANGID(GetThreadUILanguage()) == LANG_CHINESE;
    return zh;
}
} // namespace st
