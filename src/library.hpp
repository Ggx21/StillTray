#pragma once
#include <algorithm>
#include <filesystem>
#include <functional>
#include <map>
#include <random>
#include <set>
#include <string>
#include <vector>

namespace st {
namespace fs = std::filesystem;
using Str = std::wstring;
using List = std::vector<Str>;
using Names = std::set<Str>;
inline constexpr int All = 0, Inbox = 1, First = 2, MaxGroups = 64;
inline constexpr int Minutes[] = {1, 5, 10, 15, 30, 60, 120, 360, 720, 1440};
struct Deck {
    Str name;
    Names files;     // Names relative to the root, never paths.
    List history;    // Oldest first, bounded to one entry per file.
};
struct Album {
    std::vector<Deck> decks = {Deck{}, Deck{}};
    int active = All;
    bool valid(int i) const { return i >= 0 && i < int(decks.size()); }
    bool available(const Str& title, int except = -1) const;
    int add(const Str& title);
    bool remove(int index);
    std::vector<List> contents(const List& files) const;
};
struct State {
    int minutes = 30;
    bool random = false;
    bool shortcuts = false;
    Str root;
    std::map<Str, Album> albums;
    Album& album() { return albums[root]; }
};
bool pictureName(const Str& name);
Str trim(Str value);
std::string utf8(const Str& value);
Str wide(const std::string& value);
bool parse(std::string bytes, State& result);
std::string serialize(const State& state);
bool readState(const fs::path& path, State& target);
bool writeState(const fs::path& path, const State& state);

// A proposed frame is committed only once every connected display accepts it.
struct Frame {
    List pictures;
    List history;
};
Frame plan(const List& pool, const List& history, size_t screens, bool random,
           std::mt19937& rng, const std::function<bool(const Str&)>& usable);
struct Desktop {
    virtual ~Desktop() = default;
    virtual List monitors() = 0;
    virtual Str current(const Str& id) = 0;
    virtual bool set(const Str& id, const Str& path) = 0;
};
using Snapshot = std::map<Str,Str>;
bool apply(Desktop& desktop, const List& ids, const List& paths, Snapshot& originals);
bool restore(Desktop& desktop, Snapshot& originals);
} // namespace st
