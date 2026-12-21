#include "platform.hpp"
#include <iostream>
#include <fstream>
#include <stdexcept>

using namespace st;
static int checks;
#define CHECK(x) do { ++checks; if (!(x)) throw std::runtime_error(#x); } while (false)

#include "imports.hpp"

struct Mock : Desktop {
    Snapshot live = {{L"L", L"left.jpg"},{L"R", L"right.jpg"}};
    List monitors() override { return {L"L",L"R"}; }
    Str current(const Str& id) override { return live.at(id); }
    bool set(const Str& id,const Str& path) override {
        if (path == L"bad.png") return false;
        live[id] = path;
        return true;
    }
};
void run() {
    State s;
    s.root = LR"(C:\Test\带 空格)";
    auto& album = s.album();
    int first = album.add(L"风景 🌊");
    int second = album.add(L"People & friends");
    CHECK(first == 2 && second == 3);
    CHECK(album.add(L"风景 🌊")==-1 && album.add(L"Ungrouped")==-1);
    CHECK(album.add(L"bad\nname")==-1 && !album.remove(All));
    CHECK(quoteMenu(L"A&B")==L"A&&B");
    album.decks[first].files = {L"a.jpg",L"b.png",L"已删除.jpeg"};
    album.decks[second].files = {L"b.png"};
    List names = {L"a.jpg",L"b.png",L"c.bmp",L"D.JPEG"};
    auto pools = album.contents(names);
    CHECK(pools[All]==names && pools[Inbox]==List({L"c.bmp",L"D.JPEG"}));
    CHECK(pools[first].size()==2 && pools[second].size()==1);
    CHECK(album.contents({L"b.png",L"new.jpg"})[Inbox]==List({L"new.jpg"}));
    album.active=second;
    album.decks[first].history={L"b.png"};
    State other;
    CHECK(parse(serialize(s),other));
    CHECK(serialize(other)==serialize(s));
    CHECK(other.album().decks[first].history==List{L"b.png"});
    CHECK(album.remove(first) && album.active==first);
    CHECK(album.remove(first) && album.active==All);
    CHECK(!pictureName(L"..\\file.jpg") && !pictureName(L"a.jpg:bad.jpg"));
    CHECK(!pictureName(L"script.ps1") && pictureName(L"文件.JpG"));
    CHECK(!parse("StillTray/1\n1 0 0\nroot\t\n",s));
    CHECK(!parse("StillTray/1\n30 0 0\nroot\t\nfolder\tC:\\x\ndeck\t\ndeck\t\nfile\t..\\foo.jpg\nend\n",s));
    CHECK(!parse("StillTray/1\n30 0 0\nroot\t\\\\example\\share\nend\n",s));
    std::mt19937 engine(1234);
    auto yes=[](const Str&){return true;};
    auto skip=[](const Str& n){return n!=L"b.png";};
    auto a=plan(names,{},2,false,engine,yes);
    CHECK(a.pictures==List({L"a.jpg",L"b.png"}));
    auto b=plan(names,a.history,2,false,engine,yes);
    CHECK(b.pictures==List({L"c.bmp",L"D.JPEG"}));
    CHECK(plan(names,b.history,2,false,engine,yes).pictures==a.pictures);
    CHECK(plan(names,{},2,false,engine,skip).pictures==List({L"a.jpg",L"c.bmp"}));
    CHECK(plan({L"one.jpg"},{},2,false,engine,yes).pictures==List(2,L"one.jpg"));
    CHECK(plan({L"b.png"},{},2,false,engine,skip).pictures.empty());
    CHECK(plan({}, {},2,true,engine,yes).pictures.empty());
    CHECK(plan(names,{},0,false,engine,yes).pictures.empty());
    Frame f;
    for (int i=0; i<64; ++i) {
        auto next=plan(names,f.history,2,true,engine,yes);
        Names unique(f.pictures.begin(),f.pictures.end());
        unique.insert(next.pictures.begin(),next.pictures.end());
        CHECK(unique.size()==(i ? 4u : 2u));
        f=next;
    }
    Mock desktop;
    auto before = desktop.live;
    Snapshot originals;
    CHECK(!apply(desktop,desktop.monitors(),{L"ok.png",L"bad.png"},originals));
    CHECK(desktop.live==before);
    CHECK(apply(desktop,desktop.monitors(),a.pictures,originals));
    CHECK(apply(desktop,desktop.monitors(),b.pictures,originals));
    CHECK(restore(desktop,originals) && originals.empty() && desktop.live==before);
    auto tmp=fs::temp_directory_path()/(L"StillTray-test-"+std::to_wstring(GetCurrentProcessId()));
    CHECK(fs::create_directory(tmp));
    CHECK(writeState(tmp/L"state.txt",other));
    CHECK(readState(tmp/L"state.txt",s) && serialize(s)==serialize(other));
    std::uint32_t pixels[4]={0xff001122,0xff556677,0xff001122,0xff556677};
    auto image=tmp/L"测试.png";
    CHECK(savePNG(image,2,2,pixels));
    std::ofstream(tmp/"bad.jpg") << "bad image";
    CHECK(scan(tmp.wstring())->size()==2);
    CHECK(!decode(tmp/"bad.jpg") && decode(image));
    Pixels thumb;
    CHECK(decode(image,&thumb) && thumb.w==400 && thumb.h==250);
    CHECK(fs::remove(image)); // file must not be locked by the thumbnail cache
    fs::remove(tmp/L"bad.jpg");
    fs::remove(tmp/L"state.txt");
    fs::remove(tmp);
}
int wmain(int argc, wchar_t** argv) {
    if (FAILED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED))) return 2;
    int rc=0;
    try {
        run();
        testImports();
        std::cout << checks << " checks passed\n";
        // Optional smoke test. No setter is called on a real display.
        if (argc==4 && Str(argv[1])==L"--compare-imports") {
            compareImports(argv[2],argv[3]);
        } else if (argc > 1) {
            WinDesktop desktop;
            auto ids=desktop.monitors();
            std::cout << "Connected monitors: " << ids.size() << '\n';
            auto files=scan(argv[1]);
            CHECK(files);
            size_t good=0;
            for (auto& name:*files) {
                Pixels t;
                auto file=fs::path(argv[1])/name;
                if (decode(file) && decode(file,&t)) ++good;
            }
            std::cout << "WIC images: " << good << "/" << files->size() << '\n';
            CHECK(good==files->size());
            if (argc > 2) {
                State s;
                CHECK(readState(argv[2],s));
                CHECK(s.root==argv[1]);
                for (auto& pool:s.album().contents(*files)) std::cout << pool.size() << ' ';
                std::cout << "live group sizes\n";
            }
        }
    } catch (const std::exception& ex) {
        std::cerr << "Check failed: " << ex.what() << '\n';
        rc=1;
    }
    CoUninitialize();
    return rc;
}
