#include "library.hpp"
#include <windows.h>
#include <fstream>
#include <sstream>

namespace st {
Str trim(Str s) {
    auto a = s.find_first_not_of(L" \t\r\n");
    return a == Str::npos ? L"" : s.substr(a, s.find_last_not_of(L" \t\r\n") - a + 1);
}
static bool clean(const Str& s) {
    return !s.empty() && std::none_of(s.begin(), s.end(), [](wchar_t c) { return c < 32; });
}
bool Album::available(const Str& title, int except) const {
    if (!clean(title) || title.size() > 32 || title != trim(title)) return false;
    for (const auto& key : {L"全部图片", L"未分组", L"All pictures", L"Ungrouped"})
        if (!_wcsicmp(title.c_str(), key)) return false;
    for (int i = First; valid(i); ++i)
        if (i != except && !_wcsicmp(decks[i].name.c_str(), title.c_str())) return false;
    return true;
}
int Album::add(const Str& title) {
    if (decks.size() >= First + MaxGroups || !available(title)) return -1;
    decks.emplace_back().name = title;
    return int(decks.size()) - 1;
}
bool Album::remove(int index) {
    if (index < First || !valid(index)) return false;
    if (!decks[index].folder.empty()) ignored.insert(decks[index].folder);
    decks.erase(decks.begin() + index);
    if (active == index) active = All;
    else if (active > index) --active;
    return true;
}
bool Deck::tracks(const Str& path) const {
    return !folder.empty() && path.size() > folder.size() &&
        path[folder.size()] == L'\\' && path.starts_with(folder);
}
bool Deck::contains(const Str& path) const {
    return files.contains(path) || (tracks(path) && !excluded.contains(path));
}
void Deck::include(const Str& path) {
    if (tracks(path)) excluded.erase(path);
    else files.insert(path);
}
void Deck::exclude(const Str& path) {
    files.erase(path);
    if (tracks(path)) excluded.insert(path);
}
std::vector<List> Album::contents(const List& files) const {
    std::vector<List> result(decks.size());
    result[All] = files;
    for (auto& name : files) {
        bool assigned = false;
        for (int i = First; valid(i); ++i) {
            if (decks[i].contains(name)) {
                result[i].push_back(name);
                assigned = true;
            }
        }
        if (!assigned) result[Inbox].push_back(name);
    }
    return result;
}
bool pathComponent(const Str& s) {
    if (!clean(s) || s.size() > 255 || s.back()==L' ' || s.back()==L'.' ||
        s.find_first_of(L"/\\:*?\"<>|") != Str::npos) return false;
    auto base = trim(s.substr(0,s.find(L'.')));
    for (auto device : {L"CON", L"PRN", L"AUX", L"NUL", L"CONIN$", L"CONOUT$"})
        if (!_wcsicmp(base.c_str(),device)) return false;
    return base.size()!=4 || !wcschr(L"0123456789¹²³",base[3]) ||
        (_wcsnicmp(base.c_str(),L"COM",3) && _wcsnicmp(base.c_str(),L"LPT",3));
}
bool pictureName(const Str& s) {
    if (!pathComponent(s)) return false;
    const auto dot = s.rfind(L'.');
    if (dot == Str::npos) return false;
    auto ext = s.c_str() + dot;
    return !_wcsicmp(ext,L".jpg") || !_wcsicmp(ext,L".jpeg")
        || !_wcsicmp(ext,L".png") || !_wcsicmp(ext,L".bmp");
}
bool picturePath(const Str& s) {
    if (s.size()>32767) return false;
    size_t start=0;
    for (;;) {
        auto end=s.find(L'\\',start);
        if (end==Str::npos) return pictureName(s.substr(start));
        if (!pathComponent(s.substr(start,end-start))) return false;
        start=end+1;
    }
}
std::string utf8(const Str& s) {
    if (s.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,s.data(),int(s.size()),nullptr,0,nullptr,nullptr);
    std::string out(n,0);
    if (n) WideCharToMultiByte(CP_UTF8,0,s.data(),int(s.size()),out.data(),n,nullptr,nullptr);
    return out;
}
Str wide(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),int(s.size()),nullptr,0);
    Str out(n,L'\0');
    if (n) MultiByteToWideChar(CP_UTF8,0,s.data(),int(s.size()),out.data(),n);
    return out;
}
bool validRoot(const Str& s, bool shared) {
    if (s.size()<3 || s.size()>32767) return false;
    bool unc=s.starts_with(L"\\\\");
    if (unc) {
        if (!shared) return false;
    } else if (!((s[0]>=L'A' && s[0]<=L'Z') || (s[0]>=L'a' && s[0]<=L'z')) ||
               s[1]!=L':' || s[2]!=L'\\') return false;
    int parts=0;
    for (size_t start=unc?2:3; start<s.size(); ) {
        auto end=s.find(L'\\',start);
        if (!pathComponent(s.substr(start,end-start))) return false;
        ++parts;
        if (end==Str::npos) break;
        start=end+1;
    }
    return !unc || parts>=2;
}
std::string serialize(const State& state) {
    std::ostringstream out;
    const bool extended=std::any_of(state.albums.begin(),state.albums.end(),
        [](const auto& entry){return entry.second.layout!=Layout::Flat;});
    out << (extended?"StillTray/2\n":"StillTray/1\n") << state.minutes << ' ' << state.random << ' '
        << state.shortcuts << "\nroot\t" << utf8(state.root) << "\n";
    for (auto& [folder, a] : state.albums) {
        if (folder.empty()) continue;
        out << "folder\t" << utf8(folder) << "\nactive\t" << a.active << '\n';
        if (a.layout!=Layout::Flat)
            out << "layout\t" << (a.layout==Layout::Folders?"folders":a.keepRoot?"csv+flat":"csv") << "\n";
        for (auto& file : a.catalog) out << "image\t" << utf8(file) << "\n";
        for (auto& folderName : a.ignored) out << "ignore\t" << utf8(folderName) << "\n";
        for (int i = 0; a.valid(i); ++i) {
            auto& d = a.decks[i];
            out << "deck\t" << utf8(d.name) << "\n";
            if (!d.folder.empty()) out << "source\t" << utf8(d.folder) << "\n";
            for (auto& file : d.excluded) out << "exclude\t" << utf8(file) << "\n";
            for (auto& file : d.files) out << "file\t" << utf8(file) << "\n";
            for (auto& file : d.history) out << "seen\t" << utf8(file) << "\n";
        }
    }
    out << "end\n";
    return out.str();
}
bool parse(std::string bytes, State& result) {
    if (bytes.size() > 32u * 1024u * 1024u) return false;
    std::istringstream stream(std::move(bytes));
    std::string line;
    auto next = [&] {
        if (!std::getline(stream,line)) return false;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        return true;
    };
    State s;
    if (!next()) return false;
    bool extended=line=="StillTray/2";
    if ((!extended && line!="StillTray/1") || !next()) return false;
    std::istringstream options(line);
    if (!(options >> s.minutes >> s.random >> s.shortcuts) ||
        std::find(std::begin(Minutes),std::end(Minutes),s.minutes) == std::end(Minutes)) return false;
    if (!next() || !line.starts_with("root\t")) return false;
    s.root = wide(line.substr(5));
    if (line.size() > 5 && !validRoot(s.root,extended)) return false;
    Album* a = nullptr;
    int index = -1;
    Str folder;
    Names sources;
    auto complete = [&] { return !a || (index >= Inbox && a->valid(a->active) &&
        (a->layout!=Layout::Flat || !folder.starts_with(L"\\\\"))); };
    while (next()) {
        if (line == "end") {
            if (!complete() || (!s.root.empty() && !s.albums.contains(s.root)) || next()) return false;
            result = std::move(s);
            return true;
        }
        auto split = line.find('\t');
        if (split == std::string::npos) return false;
        auto key = line.substr(0,split);
        auto val = wide(line.substr(split+1));
        if (val.empty() && line.size() > split+1) return false;
        if (key == "folder") {
            if (!complete() || !validRoot(val,extended) || s.albums.contains(val)) return false;
            folder=val;
            sources.clear();
            a = &s.albums[val];
            index = -1;
        } else if (!a) return false;
        else if (key == "active") {
            if (val.empty() || val.size() > 3 || val.find_first_not_of(L"0123456789") != Str::npos)
                return false;
            a->active = _wtoi(val.c_str());
        } else if (extended && key=="layout" && index<0 && a->layout==Layout::Flat) {
            if (val==L"folders") a->layout=Layout::Folders;
            else if (val==L"csv" || val==L"csv+flat") {
                a->layout=Layout::Manifest;
                a->keepRoot=val==L"csv+flat";
            }
            else return false;
        } else if (key=="image" && index<0 && a->layout==Layout::Manifest) {
            if (!picturePath(val)) return false;
            a->catalog.insert(val);
        } else if (key=="ignore" && index<0 && a->layout==Layout::Folders) {
            if (!pathComponent(val) || !sources.insert(val).second) return false;
            a->ignored.insert(val);
        } else if (key == "deck") {
            ++index;
            if (index < First ? !val.empty() : a->add(val) != index) return false;
        } else if (key=="source" && index>=First && a->layout==Layout::Folders) {
            if (!pathComponent(val) || !a->decks[index].folder.empty() || !sources.insert(val).second)
                return false;
            a->decks[index].folder=val;
        } else if (!a->valid(index) || !(a->layout==Layout::Flat ? pictureName(val) : picturePath(val))) return false;
        else if (key=="exclude" && a->decks[index].tracks(val)) a->decks[index].excluded.insert(val);
        else if (key == "file" && index >= First) a->decks[index].files.insert(val);
        else if (key == "seen") a->decks[index].history.push_back(val);
        else return false;
    }
    return false;
}
bool readState(const fs::path& path, State& target) {
    std::error_code ec;
    if (fs::file_size(path,ec) > 32u * 1024u * 1024u || ec) return false;
    std::ifstream in(path,std::ios::binary);
    return in && parse({std::istreambuf_iterator<char>(in),{}},target);
}
bool writeState(const fs::path& path, const State& state) {
    std::error_code ec;
    fs::create_directories(path.parent_path(),ec);
    if (ec) return false;
    auto temp = path;
    temp += L".new";
    auto bytes = serialize(state);
    State check;
    if (!parse(bytes,check)) return false;
    {
        std::ofstream out(temp,std::ios::binary|std::ios::trunc);
        out << bytes;
        out.close();
        if (!out) return false;
    }
    return MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH) != 0;
}

Frame plan(const List& pool, const List& history, size_t count, bool random,
           std::mt19937& rng, const std::function<bool(const Str&)>& usable) {
    if (pool.empty() || count == 0) return {};
    Names remaining(pool.begin(),pool.end());
    List seen;
    for (auto& file : history) if (remaining.erase(file)) seen.push_back(file);
    List order;
    if (random) {
        // Unseen items first. Keeping a recent tail also avoids two identical
        // consecutive frames when a deck spans more than one screen.
        order.assign(remaining.begin(),remaining.end());
        std::shuffle(order.begin(),order.end(),rng);
        auto window = seen.size() > count ? seen.size()-count : 0;
        auto old = seen;
        std::shuffle(old.begin(),old.begin()+window,rng);
        order.insert(order.end(),old.begin(),old.end());
    } else {
        order = pool;
        if (!seen.empty()) {
            auto last = std::find(order.begin(),order.end(),seen.back());
            if (last != order.end()) std::rotate(order.begin(),last+1,order.end());
        }
    }
    Frame frame;
    Names used;
    for (auto& file : order) {
        if (!used.insert(file).second || !usable(file)) continue;
        frame.pictures.push_back(file);
        std::erase(seen,file);
        seen.push_back(file);
        if (frame.pictures.size() == count) break;
    }
    size_t n = frame.pictures.size();
    if (!n) return {};
    for (size_t i=n; i<count; ++i) frame.pictures.push_back(frame.pictures[i%n]);
    frame.history = std::move(seen);
    return frame;
}
bool apply(Desktop& api, const List& ids, const List& paths, Snapshot& originals) {
    if (ids.empty() || paths.size() != ids.size()) return false;
    Snapshot before;
    for (auto& id : ids) before[id] = api.current(id);
    for (size_t i=0; i<ids.size(); ++i) {
        auto& id = ids[i];
        if (!api.set(id,paths[i])) {
            for (size_t j=0; j<i; ++j) api.set(ids[j],before[ids[j]]);
            return false;
        }
        originals.try_emplace(id,before[id]);
    }
    return true;
}
bool restore(Desktop& api, Snapshot& originals) {
    auto ids = api.monitors();
    for (auto& id : ids) {
        auto it = originals.find(id);
        if (it != originals.end() && api.set(id,it->second)) originals.erase(it);
    }
    return originals.empty();
}
} // namespace st
