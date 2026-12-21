// Built in a separate executable. Exercise the real renderer off-screen.
// No notification icon, global shortcuts, desktop changes or user state files.
#include <iostream>
#include <stdexcept>
using namespace st;
#define REQUIRE(x) if (!(x)) throw std::runtime_error(#x)
static void render(App& app,int w,int h,float scale,const fs::path& name) {
    app.dpi=scale;
    BITMAPINFO bi{};
    bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth=w;
    bi.bmiHeader.biHeight=-h;
    bi.bmiHeader.biPlanes=1;
    bi.bmiHeader.biBitCount=32;
    auto dc=CreateCompatibleDC(nullptr);
    void* pixels=nullptr;
    auto buffer=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,&pixels,nullptr,0);
    REQUIRE(pixels);
    auto old=SelectObject(dc,buffer);
    app.paint(dc,w,h);
    GdiFlush();
    if (!name.empty()) {
        auto bytes=static_cast<unsigned char*>(pixels);
        for (int i=0; i<w*h; ++i) bytes[i*4+3]=255;
        REQUIRE(savePNG(name,w,h,pixels));
    }
    SelectObject(dc,old);
    DeleteObject(buffer);
    DeleteDC(dc);
    for (auto& hit:app.hits) {
        POINT center{(hit.box.right+hit.box.left)/2,(hit.box.top+hit.box.bottom)/2};
        REQUIRE(app.find(center)==hit.action);
    }
}
// Exercise the same play and timer handlers as the production build.
struct ScreenPair : Desktop {
    List pair{L"one",L"two"};
    Snapshot last;
    bool fail=false;
    List monitors() override { return pair; }
    Str current(const Str& id) override { return last[id]; }
    bool set(const Str& id,const Str& file) override {
        if (id==pair.back() && fail) return false;
        last[id]=file;
        return true;
    }
};
static void simulateImports(const fs::path& tmp) {
    auto root=tmp/L"Grouped";
    auto land=root/L"01 山水";
    auto city=root/L"02 城市";
    REQUIRE(fs::create_directories(land/L"lake"));
    REQUIRE(fs::create_directories(city));
    std::uint32_t p=0xff993311;
    for (auto f:{root/L"unlisted.png",land/L"one.png",land/L"lake"/L"one.png",
                 land/L"other.png",city/L"one.png"}) REQUIRE(savePNG(f,1,1,&p));
    App app;
    ScreenPair pair;
    app.mock=&pair;
    app.alerted=true;
    app.state.root=tmp.wstring();
    int original=app.album().add(L"Keep");
    app.album().active=original;
    app.album().decks[original].files={L"a.png",L"b.png"};
    app.album().decks[original].history={L"a.png"};
    app.refresh(false);
    app.resumeOnLogin();
    REQUIRE(app.playing && pair.last.empty());
    auto before=serialize(app.state);
    auto manifest=parseCSV("分类,NAS 相对路径\n山水,01 山水/one.png\n山水,01 山水/lake/one.png\n城市,02 城市/one.png");
    auto files=scanLibrary(root.wstring(),{},&manifest);
    REQUIRE(files && files->size()==3);
    auto preview=byManifest({},*files,manifest);
    REQUIRE(preview.ready() && preview.created==2 && serialize(app.state)==before);
    REQUIRE(!app.commitImport(root.wstring(),{},*files) && serialize(app.state)==before);
    REQUIRE(app.commitImport(root.wstring(),preview,*files));
    REQUIRE(!app.playing && pair.last.empty() && app.view==First);
    app.command(Refresh);
    REQUIRE(app.pools[All].size()==3 && app.pools[First].size()==2);
    REQUIRE(app.state.albums.at(tmp.wstring()).decks[original].history==List{L"a.png"});
    app.command(Play);
    REQUIRE(app.playing && pair.last[L"one"]==land/L"lake"/L"one.png");
    REQUIRE(pair.last[L"two"]==land/L"one.png");
    app.command(MenuGroup+First+1);
    REQUIRE(pair.last[L"one"]==city/L"one.png" && pair.last[L"two"]==city/L"one.png");
    app.switchView(First);
    app.click({Zone::Tile,0},false);
    app.command(Unassign);
    app.command(Refresh);
    REQUIRE(app.pools[Inbox].size()==1 && app.pools[All].size()==3);
    auto saved=tmp/L"import-test.txt";
    REQUIRE(writeState(saved,app.state));
    State reopened;
    REQUIRE(readState(saved,reopened) && serialize(reopened)==serialize(app.state));
    REQUIRE(scanLibrary(root.wstring(),reopened.album())==files);
    REQUIRE(fs::remove(saved));
    auto nested=scan(root.wstring(),Layout::Folders);
    REQUIRE(nested && nested->size()==5);
    auto folderPreview=byFolder(app.album(),*nested);
    REQUIRE(folderPreview.ready() && folderPreview.created==0);
    REQUIRE(app.commitImport(root.wstring(),folderPreview,*nested));
    REQUIRE(!app.playing && app.pools[First].size()==3);
    app.click({Zone::Tile,0},false);
    app.command(Unassign);
    REQUIRE(savePNG(land/L"new.png",1,1,&p));
    REQUIRE(fs::create_directory(root/L"03 新组"));
    REQUIRE(savePNG(root/L"03 新组"/L"one.png",1,1,&p));
    app.command(Refresh);
    REQUIRE(app.pools[First].size()==3 && app.pools[Inbox].size()==2);
    REQUIRE(app.album().decks[First+2].name==L"新组");
    app.openLibrary(tmp.wstring());
    REQUIRE(app.album().active==original && app.pools[original].size()==2);
    REQUIRE(app.album().decks[original].history==List{L"a.png"});
    app.openLibrary(root.wstring());
    REQUIRE(app.pools[First].size()==3 && app.pools[Inbox].size()==2);
    for (auto& path:app.pools[All]) REQUIRE(fs::remove(root/path));
    for (auto dir:{land/L"lake",land,city,root/L"03 新组",root}) REQUIRE(fs::remove(dir));
    std::cout<<"Scoped CSV, nested paths, duplicate basenames, import pause, edit, refresh and library switching passed\n";
}
static void simulate() {
    auto tmp=fs::temp_directory_path()/(L"StillTray-session-"+std::to_wstring(GetCurrentProcessId()));
    REQUIRE(fs::create_directory(tmp));
    std::uint32_t p=0xff224466;
    for (auto file:{L"a.png",L"b.png",L"c.png",L"d.png",L"e.png",L"f.png"})
        REQUIRE(savePNG(tmp/file,1,1,&p));
    simulateImports(tmp);
    ScreenPair screens;
    App app;
    app.mock=&screens;
    app.state.root=tmp.wstring();
    int one=app.album().add(L"Land");
    int two=app.album().add(L"Portrait");
    int empty=app.album().add(L"Empty");
    app.album().decks[one].files={L"a.png",L"b.png",L"c.png",L"d.png"};
    app.album().decks[two].files={L"e.png",L"f.png"};
    app.refresh(false);
    REQUIRE(!app.playing && !app.alerted);
    {
        ScreenPair manualScreens;
        App manual;
        manual.mock=&manualScreens;
        manual.state=app.state;
        manual.alerted=true;
        manual.refresh(false);
        manual.switchView(one);
        manual.command(Play);
        REQUIRE(manual.playing && manual.album().active==one);
        REQUIRE(manualScreens.last[L"one"]==tmp/L"a.png" && manualScreens.last[L"two"]==tmp/L"b.png");
    }
    app.album().active=empty;
    app.resumeOnLogin();
    REQUIRE(!app.playing && !app.alerted && screens.last.empty());
    app.album().active=one;
    app.resumeOnLogin();
    REQUIRE(app.playing && app.alerted && screens.last.empty());
    REQUIRE(app.album().decks[one].history.empty() && app.state.minutes==30);
    app.receive(WM_TIMER,SlideTimer,0);
    REQUIRE(app.playing && app.album().active==one);
    REQUIRE(screens.last[L"one"]==tmp/L"a.png" && screens.last[L"two"]==tmp/L"b.png");
    app.command(MenuGroup+two);
    REQUIRE(app.album().active==two && screens.last[L"two"]==tmp/L"f.png");
    app.command(MenuGroup+one);
    REQUIRE(screens.last[L"one"]==tmp/L"c.png" && screens.last[L"two"]==tmp/L"d.png");
    app.command(MenuGroup+empty);
    REQUIRE(app.album().active==one && screens.last[L"one"]==tmp/L"c.png");
    app.pause();
    app.alerted=false;
    app.resumeOnLogin();
    REQUIRE(app.playing && app.alerted && screens.last[L"one"]==tmp/L"c.png");
    app.receive(WM_TIMER,SlideTimer,0);
    REQUIRE(screens.last[L"one"]==tmp/L"a.png");
    app.command(Pause);
    app.receive(WM_TIMER,SlideTimer,0);
    REQUIRE(!app.playing && screens.last[L"one"]==tmp/L"a.png");
    app.command(Next);
    REQUIRE(app.playing && screens.last[L"one"]==tmp/L"c.png");
    screens.fail=true;
    app.command(MenuGroup+two);
    REQUIRE(app.album().active==one && screens.last[L"one"]==tmp/L"c.png");
    screens.fail=false;
    app.switchView(Inbox);
    REQUIRE(savePNG(tmp/L"incoming.png",1,1,&p));
    app.refresh(false);
    REQUIRE(app.pools[Inbox]==List{L"incoming.png"});
    app.command(AllSelect);
    app.command(MenuAdd+two);
    REQUIRE(app.pools[Inbox].empty() && app.pools[two].size()==3);
    for (auto& file:app.pools[All]) REQUIRE(fs::remove(tmp/file));
    app.refresh(false);
    REQUIRE(!app.playing && screens.last[L"one"]==tmp/L"c.png");
    app.resumeOnLogin();
    REQUIRE(!app.playing && screens.last[L"one"]==tmp/L"c.png");
    REQUIRE(fs::remove(tmp));
    std::cout << "Login resume, deferred first tick, empty group and missing files passed\n";
    std::cout << "Switch, resume, timer, pause, failure rollback, inbox and removal passed\n";
}
static void checkView(int argc,wchar_t** argv) {
    simulate();
    App app;
    auto frame=[&](const Str& key) -> fs::path {
        if (argc>=3) return fs::path(Str(argv[2])+key+L".png");
        return {};
    };
    render(app,920,565,1,frame(L"-empty"));
    REQUIRE(std::any_of(app.hits.begin(),app.hits.end(),[](const Hit& hit){
        return hit.action==Target{Zone::Command,ImportMenu};
    }));
    Album a;
    int landscapes=a.add(tr(L"风景",L"Landscapes"));
    int evening=a.add(tr(L"日落",L"Sunsets"));
    int cities=a.add(tr(L"城市",L"Cities"));
    List images;
    if (argc>=2) {
        auto files=scan(fs::absolute(argv[1]).wstring());
        REQUIRE(files && files->size()>=12);
        images=*files;
        for (auto& file:images) REQUIRE(decode(fs::path(argv[1])/file,&app.cache[file]));
    } else {
        for (int i=0; i<72; ++i) images.push_back(L"scene "+std::to_wstring(i)+L".png");
    }
    app.state.root=LR"(C:\Demo\Alpine Light)";
    app.available=true;
    app.state.shortcuts=true;
    app.registered={landscapes,evening,cities};
    for (size_t i=0; i<images.size(); ++i) {
        if (i==4 || i==8) a.decks[cities].files.insert(images[i]);
        else if (i!=10) a.decks[landscapes].files.insert(images[i]);
        if (i==2 || i==6 || i==8) a.decks[evening].files.insert(images[i]);
    }
    app.album()=a;
    app.pools=a.contents(images);
    app.album().active=landscapes;
    app.playing=true;
    app.switchView(All);
    render(app,1140,700,1,frame(L""));
    app.click({Zone::Tile,1},false);
    app.click({Zone::Tile,3},true);
    REQUIRE(app.selection.size()==3);
    render(app,1305,855,1.5f,frame(L"-small"));
    app.click({Zone::Group,landscapes},false);
    REQUIRE(app.selection.empty());
    app.click({Zone::Tile,0},false);
    app.click({Zone::Tile,3},false);
    REQUIRE(app.selection.size()==2);
    render(app,1440,922,1.25f,frame(L"-selected"));
    app.command(Unassign);
    REQUIRE(app.selection.empty());
    render(app,940,640,1,{});
    std::cout << "Empty, library, mixed DPI, hit testing, multi-select and removal passed\n";
}
int wmain(int argc,wchar_t** argv) {
    if (FAILED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED))) return 2;
    if (argc>3) SetThreadUILanguage(_wcsicmp(argv[3],L"zh")==0?0x804:0x409);
    Gdiplus::GdiplusStartupInput input;
    ULONG_PTR token{};
    if (Gdiplus::GdiplusStartup(&token,&input,nullptr)!=Gdiplus::Ok) return 3;
    int rc=0;
    try { checkView(argc,argv); }
    catch (const std::exception& ex) { std::cerr<<ex.what()<<'\n'; rc=1; }
    Gdiplus::GdiplusShutdown(token);
    CoUninitialize();
    return rc;
}
