#pragma once
#include "library.hpp"
#include <optional>

namespace st {
// Previews are detached from the live album until the user confirms.
struct ImportPlan {
    Album album;
    std::map<int,size_t> counts;
    size_t matched=0, missing=0, invalid=0, duplicates=0, created=0;
    Str error;
    bool ready() const { return error.empty() && matched!=0; }
};
struct Manifest {
    std::vector<std::pair<Str,Str>> rows;
    size_t invalid=0;
    Str error;
};
Manifest parseCSV(const std::string& bytes);
std::optional<List> scanLibrary(const Str& root, const Album& album, const Manifest* extra=nullptr);
bool discover(Album& album, const List& files);
ImportPlan byFolder(const Album& existing, const List& files);
ImportPlan byManifest(const Album& existing, const List& files, const Manifest& manifest);
std::string readCSV(const fs::path& path);
Str describe(const ImportPlan& plan);
} // namespace st
