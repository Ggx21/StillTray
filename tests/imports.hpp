// Import tests use synthetic names and, optionally, a directory of empty files.
// No user library is opened for writing.
#include "import.hpp"
static ImportPlan fromCSV(const Album& existing,const List& files,const std::string& bytes) {
    return byManifest(existing,files,parseCSV(bytes));
}
static void testImports() {
    CHECK(validRoot(LR"(\\server\share\photos)",true));
    CHECK(!validRoot(LR"(\\server\share\photos)",false));
    CHECK(!validRoot(LR"(\\?\C:\photos)",true));
    CHECK(!validRoot(LR"(\\.\pipe\foo)",true));
    CHECK(!validRoot(LR"(\\server)",true));
    CHECK(!validRoot(LR"(D:\one\..\two)",true));
    CHECK(!picturePath(LR"(C:\one\pic.jpg)"));
    CHECK(!picturePath(LR"(\\server\other\pic.jpg)"));
    CHECK(!picturePath(LR"(group\..\pic.jpg)"));
    CHECK(!picturePath(LR"(group\\pic.jpg)"));
    CHECK(!picturePath(LR"(group\file:stream.jpg)"));
    CHECK(!picturePath(LR"(group\NUL.png)"));
    CHECK(!picturePath(LR"(group. \pic.jpg)"));
    CHECK(picturePath(LR"(group\album\pic.jpg)"));
    const List files={LR"(01 山水\photo.jpg)",LR"(01 山水\湖泊\photo.jpg)",
                      LR"(02 人像\photo.jpg)",L"alone.png"};
    Album manual;
    int old=manual.add(L"自选");
    manual.active=old;
    manual.decks[old].files={L"alone.png"};
    manual.decks[old].history={L"alone.png"};
    const auto preview=byFolder(manual,files);
    CHECK(manual.decks.size()==3 && manual.layout==Layout::Flat);
    CHECK(preview.ready() && preview.matched==3 && preview.created==2);
    auto folders=preview.album;
    CHECK(folders.decks[3].name==L"山水" && folders.decks[4].name==L"人像");
    CHECK(folders.decks[old].history==List{L"alone.png"} && folders.active==old);
    auto pools=folders.contents(files);
    CHECK(pools[3].size()==2 && pools[4]==List{files[2]} && pools[Inbox].empty());
    CHECK(byFolder(folders,files).created==0);
    CHECK(!byFolder(manual,{L"one.jpg"}).ready());
    auto conflict=byFolder({}, {L"01 A\\1.jpg",L"02 A\\1.jpg",L"未分组\\2.png"});
    CHECK(conflict.ready() && conflict.created==3 && conflict.counts.size()==3);
    folders.decks[3].name=L"改名";
    folders.decks[3].exclude(files[0]);
    folders.decks[3].include(files[2]);
    List extra=files;
    extra.push_back(L"01 山水\\新.jpg");
    extra.push_back(L"03 动漫\\新.jpg");
    CHECK(discover(folders,extra) && !discover(folders,extra));
    CHECK(folders.decks[3].name==L"改名" && folders.contents(extra)[3].size()==3);
    CHECK(folders.contents(extra)[Inbox]==List{files[0]});
    CHECK(folders.remove(4) && !discover(folders,extra));
    State s,check;
    s.root=LR"(\\server\shared\Wallpapers)";
    s.album()=folders;
    s.albums[LR"(C:\Flat)"]=manual;
    auto v2=serialize(s);
    CHECK(v2.starts_with("StillTray/2\n") && parse(v2,check));
    CHECK(serialize(check)==v2 && check.album().contents(extra)==folders.contents(extra));
    CHECK(!discover(check.album(),extra));
    CHECK(!parse("StillTray/2\n30 0 0\nroot\tC:\\x\nfolder\tC:\\x\nlayout\tcsv\ndeck\t\ndeck\t\ndeck\tA\nfile\t..\\a.jpg\nend\n",check));
    CHECK(!parse("StillTray/2\n30 0 0\nroot\tC:\\x\nfolder\tC:\\x\nlayout\tfolders\ndeck\t\ndeck\t\ndeck\tA\nsource\t..\nend\n",check));
    s.album().decks[3].include(files[0]);
    CHECK(s.album().contents(extra)[Inbox].empty());
    const std::string csv="\xEF\xBB\xBF分类,备注,NAS 相对路径\r\n"
        "山水,\"一行,\r\n二行\",01 山水/photo.jpg\r\n"
        "山水,重复,01 山水\\PHOTO.JPG\r\n"
        "山水,多层,01 山水/湖泊/photo.jpg\r\n"
        "\"A,\"\"B\"\"\",逗号,02 人像/photo.jpg\r\n"
        "自选,多组,01 山水/photo.jpg\r\n"
        "缺失,,photo.jpg\r\n"
        "无效,,../photo.jpg\r\n"
        "无效,,C:/other/photo.jpg\r\n"
        "无效,,//server/share/photo.jpg\r\n"
        "无效,,https://example.com/photo.jpg\r\n"
        ",,alone.png\r\n"
        "无效,,movie.mp4";
    auto list=fromCSV(manual,files,csv);
    CHECK(list.ready() && list.matched==3 && list.created==2 && list.counts.size()==3);
    CHECK(list.duplicates==1 && list.missing==1 && list.invalid==6);
    CHECK(list.album.layout==Layout::Manifest && list.album.decks[4].name==L"A,\"B\"");
    CHECK(list.album.contents(files)[old].size()==2 && list.album.contents(files)[3].size()==2);
    CHECK(list.album.decks[old].history==manual.decks[old].history);
    CHECK(fromCSV(list.album,files,csv).created==0);
    CHECK(byFolder(list.album,files).created==1);
    CHECK(!fromCSV({},files,"group,path\nA,missing.jpg\n").ready());
    CHECK(!fromCSV({},files,"group,path\nA,alone.png\nB,\"unclosed\n").ready());
    CHECK(!fromCSV({},files,"name,other\nA,alone.png").ready());
    CHECK(!fromCSV({},files,"\xff\xfe").ready());
    CHECK(!fromCSV({},files,{}).ready());
    CHECK(fromCSV({},files,"path,Group\nalone.png,Yes").matched==1);
    State csvState;
    csvState.root=L"X:\\Images";
    csvState.album()=list.album;
    CHECK(parse(serialize(csvState),check) && serialize(check)==serialize(csvState));
    Album full;
    for (int i=0;i<MaxGroups;++i) full.add(std::to_wstring(i));
    CHECK(!byFolder(full,files).ready());
    CHECK(!fromCSV(full,files,csv).ready());
}
static void compareImports(const fs::path& root,const fs::path& manifest) {
    auto files=scan(fs::absolute(root).wstring(),Layout::Folders);
    CHECK(files);
    auto folders=byFolder({},*files);
    auto list=parseCSV(readCSV(manifest));
    auto subset=scanLibrary(fs::absolute(root).wstring(),{},&list);
    CHECK(subset);
    auto csv=byManifest({},*subset,list);
    CHECK(scanLibrary(fs::absolute(root).wstring(),csv.album)==subset);
    std::cout<<"Folder preview\n"<<utf8(describe(folders))
             <<"\nCSV preview\n"<<utf8(describe(csv))<<"\n";
    CHECK(folders.ready() && csv.ready());
    CHECK(!csv.missing && !csv.invalid && !csv.duplicates);
    CHECK(folders.matched==csv.matched && folders.created==csv.created);
    auto memberships=[&](const Album& album) {
        std::map<Str,List> groups;
        auto pools=album.contents(*files);
        for (int i=First;album.valid(i);++i) groups[album.decks[i].name]=pools[i];
        return groups;
    };
    CHECK(memberships(folders.album)==memberships(csv.album));
    CHECK(byManifest(folders.album,*files,list).created==0);
    CHECK(byFolder(csv.album,*files).created==0);
    std::cout<<"Identical memberships. Repeat imports add no groups.\n";
}
