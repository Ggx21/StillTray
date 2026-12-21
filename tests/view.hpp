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
static void simulate() {
    auto tmp=fs::temp_directory_path()/(L"StillTray-session-"+std::to_wstring(GetCurrentProcessId()));
    REQUIRE(fs::create_directory(tmp));
    std::uint32_t p=0xff224466;
    for (auto file:{L"a.png",L"b.png",L"c.png",L"d.png",L"e.png",L"f.png"})
        REQUIRE(savePNG(tmp/file,1,1,&p));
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
