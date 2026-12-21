#pragma once
#include "platform.hpp"
#include "import.hpp"
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>

namespace st {
constexpr UINT TrayEvent = WM_APP+2, ImageReady = WM_APP+3, FolderChange = WM_APP+4,
               ShowApp = WM_APP+5, QuitApp = WM_APP+6;
constexpr UINT_PTR SlideTimer=1, ChangeTimer=2, MessageTimer=3;
constexpr UINT HotkeyBase = 70;
enum Command {
    Nothing, Choose, Settings, Add, Rename, Remove, Assign, Unassign, Clear,
    Play, Next, Pause, AllSelect, Show, Restore, Exit, Shuffle, Keys,
    Refresh, Info, More, ImportMenu, ImportFolders, ImportCSV, LibraryMenu,
    MenuGroup=100, MenuAdd=200, MenuMinutes=300, MenuLibrary=400
};
enum class Zone { Command, Group, Tile };
struct Target {
    Zone zone = Zone::Command;
    int id = Nothing;
    bool operator==(const Target&) const = default;
};
struct Hit { RECT box; Target action; };
struct Thumb {
    Str file;
    unsigned generation;
    Pixels pixels;
};
class Loader {
    std::mutex mutex;
    std::condition_variable wake;
    struct Job { fs::path file; Str key; unsigned generation; };
    std::deque<Job> queue;
    std::thread worker;
    bool done = false;
public:
    void start(HWND hwnd);
    void request(const fs::path& path, const Str& key, unsigned generation);
    void clear();
    void stop();
    ~Loader() { stop(); }
};

struct App {
    HWND hwnd = nullptr;
    HICON icon = nullptr;
    float dpi = 1;
    State state;
    fs::path settings;
    Snapshot originals;
    std::mt19937 rng{std::random_device{}()};
    std::vector<List> pools{List{},List{}};
    int view = All, scroll = 0, maxScroll = 0, side = 0, sideMax = 0;
    int columns = 3, rowH = 178, anchor = -1, focus = -1;
    Names selection;
    bool playing = false, alerted = false, loaded = false, available = false;
    bool trayAdded = false, warnedSave = false, importing = false;
#ifdef STILLTRAY_REVIEW
    Desktop* mock = nullptr;
#endif
    Str message;
    std::vector<Hit> hits;
    Target hover, down;
    std::set<int> registered;
    HANDLE change = INVALID_HANDLE_VALUE, wait = nullptr;
    Loader loader;
    unsigned generation = 0;
    Names pending;
    std::map<Str,Pixels> cache;
    std::deque<Str> cacheOrder;
    UINT taskbar = RegisterWindowMessageW(L"TaskbarCreated");
    Album& album() { return state.album(); }
    Str title(int i);
    Str hotkey(int i);
    void save();
    void notice(const Str& s, bool alert=false);
    bool confirm(const Str& s);
    void redraw() { if (hwnd) InvalidateRect(hwnd,nullptr,FALSE); }
    void tray(bool add=false);
    void watch(bool start);
    void clearImages();
    void refresh(bool dropCache);
    void importGroups(bool csv);
    bool commitImport(const Str& folder, ImportPlan plan, const List& files);
    void openLibrary(Str folder);
    void switchView(int i);
    void shortcuts(bool enable);
    void pause();
    void startTimer();
    void resumeOnLogin();
    void play(int index, bool manual);
    void command(int id);
    void showMenu(int menu, POINT point);
    void show();
    void hide();
    void updateLayout(int index);
    void init();
    void end();
    void key(int vk);
    void click(Target t, bool shift);
    void paint(HDC dest, int pixelW, int pixelH);
    Target find(POINT pt) const;
    LRESULT receive(UINT m, WPARAM wp, LPARAM lp);
};
} // namespace st
