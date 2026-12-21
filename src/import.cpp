#include "import.hpp"
#include "platform.hpp"
#include <fstream>
#include <sstream>

namespace st {
static constexpr size_t Limit=32u*1024u*1024u;
static int findGroup(const Album& album, const Str& name) {
    for (int i=First; album.valid(i); ++i)
        if (!_wcsicmp(album.decks[i].name.c_str(),name.c_str())) return i;
    return -1;
}
static Str folderTitle(Str folder) {
    // "01 Mountains" and "02_Sea" are commonly used for sorting.
    size_t n=folder.find_first_not_of(L"0123456789");
    if (n>0 && n<=3 && n<folder.size() && wcschr(L" .-_、",folder[n])) {
        auto start=folder.find_first_not_of(L" .-_、",n);
        if (start!=Str::npos) folder.erase(0,start);
    }
    return trim(folder);
}
static Str shortened(Str name, size_t limit) {
    if (name.size()>limit) {
        name.resize(limit);
        if (IS_HIGH_SURROGATE(name.back())) name.pop_back();
    }
    return trim(name);
}
static int linkFolder(Album& album, const Str& folder) {
    const auto title=folderTitle(folder);
    int i=findGroup(album,title);
    if (i<First || !album.decks[i].folder.empty()) {
        if (album.decks.size()>=First+MaxGroups) return -1;
        auto name=shortened(title,32);
        for (int suffix=2; !album.available(name); ++suffix) {
            auto tail=L" ("+std::to_wstring(suffix)+L")";
            name=shortened(title,32-tail.size())+tail;
        }
        i=album.add(name);
    }
    album.decks[i].folder=folder;
    return i;
}
static bool linkFolders(Album& album, const List& files, ImportPlan* preview) {
    std::map<Str,int> folders;
    for (int i=First; album.valid(i); ++i)
        if (!album.decks[i].folder.empty()) folders[album.decks[i].folder]=i;
    for (const auto& file:files) {
        auto slash=file.find(L'\\');
        if (slash==Str::npos) continue;
        auto dir=file.substr(0,slash);
        if (album.ignored.contains(dir)) continue;
        auto [it,added]=folders.try_emplace(dir,-1);
        if (added) it->second=linkFolder(album,dir);
        int i=it->second;
        if (i<First) return false;
        if (preview && album.decks[i].contains(file)) {
            ++preview->matched;
            ++preview->counts[i];
        }
    }
    return true;
}
bool discover(Album& album, const List& files) {
    if (album.layout!=Layout::Folders) return false;
    auto old=album.decks.size();
    linkFolders(album,files,nullptr);
    return old!=album.decks.size();
}
static Str capacityError() {
    return tr(L"导入后会超过 64 个分组。请选择更小的目录或精简清单。",
              L"This would exceed 64 groups. Choose a smaller library or list.");
}
ImportPlan byFolder(const Album& existing, const List& files) {
    ImportPlan plan;
    plan.album=existing;
    plan.album.layout=Layout::Folders;
    plan.album.keepRoot=false;
    plan.album.catalog.clear();
    plan.album.ignored.clear();
    if (!linkFolders(plan.album,files,&plan)) plan.error=capacityError();
    else if (!plan.matched)
        plan.error=tr(L"没有可分组的图片。请选择包含多个分类文件夹的上一级目录，或检查已移出的分组。",
                      L"No pictures to group. Choose the parent of your category folders or check previously removed groups.");
    plan.created=plan.album.decks.size()-existing.decks.size();
    return plan;
}

// Only the selected file is read. Text from its cells is never passed to a filesystem API.
std::string readCSV(const fs::path& path) {
    std::error_code ec;
    auto size=fs::file_size(path,ec);
    if (ec || !size || size>Limit) return {};
    std::ifstream stream(path,std::ios::binary);
    std::string bytes(static_cast<size_t>(size),'\0');
    if (!stream.read(bytes.data(),static_cast<std::streamsize>(size))) return {};
    return bytes;
}
static bool readRow(const Str& data, size_t& pos, List& fields) {
    fields.clear();
    for (;;) {
        if (fields.size()>=256) return false;
        Str& cell=fields.emplace_back();
        if (pos<data.size() && data[pos]==L'"') {
            ++pos;
            for (;;) {
                auto end=data.find(L'"',pos);
                if (end==Str::npos) return false;
                cell.append(data,pos,end-pos);
                pos=end+1;
                if (pos==data.size() || data[pos]!=L'"') break;
                cell+=L'"';
                ++pos;
            }
            while (pos<data.size() && (data[pos]==L' ' || data[pos]==L'\t')) ++pos;
        } else {
            auto end=data.find_first_of(L",\r\n\"",pos);
            if (end==Str::npos) end=data.size();
            cell.assign(data,pos,end-pos);
            pos=end;
        }
        if (pos==data.size()) return true;
        auto c=data[pos++];
        if (c==L',') continue;
        if (c==L'\r' && pos<data.size() && data[pos]==L'\n') ++pos;
        return c==L'\n' || c==L'\r';
    }
}
static size_t column(const List& header, std::initializer_list<const wchar_t*> aliases) {
    for (auto alias:aliases)
        for (size_t i=0;i<header.size();++i)
            if (!_wcsicmp(trim(header[i]).c_str(),alias)) return i;
    return Str::npos;
}
// Follow only directories selected by the user or found in a validated relative
// path. A manifest never adds unrelated siblings to a newly imported library.
std::optional<List> scanLibrary(const Str& root, const Album& album, const Manifest* extra) {
    if (album.layout==Layout::Folders || (!extra && album.layout==Layout::Flat))
        return scan(root,album.layout);
    ScanFilter scope;
    scope.keepRoot=album.keepRoot;
    auto add=[&](const Str& path) {
        scope.names.insert(path);
        auto pos=path.rfind(L'\\');
        while (pos!=Str::npos) {
            if (!scope.names.insert(path.substr(0,pos+1)).second || !pos) break;
            pos=path.rfind(L'\\',pos-1);
        }
    };
    for (auto& file:album.catalog) add(file);
    if (extra) for (auto& row:extra->rows) add(row.second);
    return scan(root,Layout::Manifest,&scope);
}
Manifest parseCSV(const std::string& bytes) {
    Manifest plan;
    auto data=bytes.size()<=Limit?wide(bytes):Str{};
    if (data.empty() || data.find(L'\0')!=Str::npos) {
        plan.error=tr(L"无法读取清单。请选择不超过 32 MiB 的 UTF-8 CSV 文件。",
                      L"Cannot read this list. Choose a UTF-8 CSV file up to 32 MiB.");
        return plan;
    }
    size_t pos=data.front()==0xfeff?1:0;
    List fields;
    if (!readRow(data,pos,fields)) fields.clear();
    auto group=column(fields,{L"分类",L"分组",L"主题",L"group",L"category"});
    auto path=column(fields,{L"NAS 相对路径",L"相对路径",L"文件名",L"relative_path",L"path",L"filename",L"file"});
    if (group==Str::npos || path==Str::npos) {
        plan.error=tr(L"清单需要「分类」和「相对路径」两列，也支持「NAS 相对路径」。",
                      L"Include group and path columns. Paths are relative to the picture folder.");
        return plan;
    }
    const Album empty;
    while (pos<data.size()) {
        if (!readRow(data,pos,fields)) {
            plan.error=tr(L"清单中的 CSV 引号格式有误。",L"Malformed CSV quoting.");
            return plan;
        }
        if (fields.size()==1 && trim(fields[0]).empty()) continue;
        if (fields.size()<=std::max(group,path)) { ++plan.invalid; continue; }
        auto title=trim(fields[group]);
        auto key=trim(fields[path]);
        std::replace(key.begin(),key.end(),L'/',L'\\');
        if (!picturePath(key) || !empty.available(title)) { ++plan.invalid; continue; }
        plan.rows.emplace_back(std::move(title),std::move(key));
    }
    if (plan.rows.empty()) plan.error=tr(L"清单中没有有效的分类和图片路径。",L"No valid groups and picture paths in this list.");
    return plan;
}
ImportPlan byManifest(const Album& existing, const List& files, const Manifest& manifest) {
    ImportPlan plan;
    plan.invalid=manifest.invalid;
    plan.error=manifest.error;
    if (!plan.error.empty()) return plan;
    plan.album=existing;
    if (plan.album.layout==Layout::Flat) plan.album.layout=Layout::Manifest;
    std::set<Str,ByPath> available(files.begin(),files.end());
    Names matched;
    std::set<std::pair<int,Str>> rows;
    for (auto& [title,key]:manifest.rows) {
        int i=findGroup(plan.album,title);
        auto it=available.find(key);
        if (it==available.end()) { ++plan.missing; continue; }
        if (i<First) i=plan.album.add(title);
        if (i<First) { plan.error=capacityError(); return plan; }
        if (!rows.emplace(i,*it).second) { ++plan.duplicates; continue; }
        plan.album.decks[i].include(*it);
        matched.insert(*it);
        ++plan.counts[i];
    }
    plan.matched=matched.size();
    if (plan.album.layout==Layout::Manifest)
        plan.album.catalog.insert(matched.begin(),matched.end());
    plan.created=plan.album.decks.size()-existing.decks.size();
    if (!plan.matched)
        plan.error=tr(L"没有匹配的图片。请检查清单中的相对路径和所选图片根目录。",
                      L"No matching pictures. Check the relative paths and the selected picture folder.");
    return plan;
}
Str describe(const ImportPlan& plan) {
    std::wostringstream out;
    if (!plan.error.empty()) out<<plan.error;
    else {
        if (chinese()) out<<L"匹配 "<<plan.matched<<L" 张图片，共 "<<plan.counts.size()
                         <<L" 个分组，其中新建 "<<plan.created<<L" 个。";
        else out<<plan.matched<<L" pictures in "<<plan.counts.size()
                <<L" groups ("<<plan.created<<L" new).";
        int shown=0;
        out<<L"\n";
        for (auto [index,count]:plan.counts) {
            if (++shown>10) { out<<L"\n…"; break; }
            out<<L"\n"<<plan.album.decks[index].name<<L"   ·   "<<count;
        }
    }
    if (plan.missing || plan.invalid || plan.duplicates)
        out<<L"\n\n"<<tr(L"跳过  ·  未找到 ",L"Skipped  ·  Missing ")<<plan.missing
           <<tr(L"  ·  无效 ",L"  ·  Invalid ")<<plan.invalid
           <<tr(L"  ·  重复 ",L"  ·  Duplicate ")<<plan.duplicates;
    return out.str();
}
} // namespace st
