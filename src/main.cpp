#include "app.hpp"
#include <windowsx.h>
#include <shellapi.h>
#include <commctrl.h>
#include <gdiplus.h>
#include <cmath>
#include <iterator>
#include <sstream>

namespace st {
constexpr wchar_t WindowClass[] = L"StillTray.View.1";
static const Str Product = L"StillTray  ·  景序";

void Loader::start(HWND target) {
    if (worker.joinable()) return;
    done=false;
    worker=std::thread([this,target] {
        CoInitializeEx(nullptr,COINIT_MULTITHREADED);
        while (true) {
            std::unique_lock lock(mutex);
            wake.wait(lock,[&]{ return done || !queue.empty(); });
            if (done) break;
            auto [file,key,gen]=std::move(queue.front());
            queue.pop_front();
            lock.unlock();
            auto value = std::make_unique<Thumb>(Thumb{std::move(key),gen,{}});
            decode(file,&value->pixels);
            if (PostMessageW(target,ImageReady,0,reinterpret_cast<LPARAM>(value.get())))
                value.release();
        }
        CoUninitialize();
    });
}
void Loader::request(const fs::path& file, const Str& key, unsigned gen) {
    std::lock_guard lock(mutex);
    queue.push_back({file,key,gen});
    wake.notify_one();
}
void Loader::clear() {
    std::lock_guard lock(mutex);
    queue.clear();
}
void Loader::stop() {
    if (!worker.joinable()) return;
    {
        std::lock_guard lock(mutex);
        queue.clear();
        done=true;
    }
    wake.notify_one();
    worker.join();
}
Str App::title(int i) {
    if (i==All) return tr(L"全部图片",L"All pictures");
    if (i==Inbox) return tr(L"未分组",L"Ungrouped");
    return album().valid(i) ? album().decks[i].name : L"";
}
Str App::hotkey(int i) {
    return registered.contains(i) ? L"Ctrl+Alt+" + std::to_wstring(i-First+1) : L"";
}
void App::save() {
#ifdef STILLTRAY_REVIEW
    return;
#else
    if (!loaded) return;
    if (writeState(settings,state)) { warnedSave=false; return; }
    if (!warnedSave) {
        warnedSave=true;
        MessageBoxW(hwnd,tr(L"无法保存设置。请检查本地配置文件夹的权限和可用空间。",
            L"Could not save settings. Check your local storage permissions and disk space.").c_str(),
            Product.c_str(),MB_OK|MB_ICONERROR);
    }
#endif
}
void App::notice(const Str& s,bool alert) {
    message=s;
    if (hwnd) SetTimer(hwnd,MessageTimer,4500,nullptr);
    if (alert && trayAdded && !IsWindowVisible(hwnd)) {
        NOTIFYICONDATAW n{sizeof(n)};
        n.hWnd=hwnd; n.uID=1; n.uFlags=NIF_INFO;
        wcscpy_s(n.szInfoTitle,L"StillTray");
        wcsncpy_s(n.szInfo,s.c_str(),_TRUNCATE);
        n.dwInfoFlags=NIIF_INFO|NIIF_NOSOUND;
        Shell_NotifyIconW(NIM_MODIFY,&n);
    }
    redraw();
}
bool App::confirm(const Str& s) {
    return MessageBoxW(hwnd,s.c_str(),Product.c_str(),MB_OKCANCEL|MB_ICONINFORMATION)==IDOK;
}
void App::tray(bool add) {
#ifdef STILLTRAY_REVIEW
    (void)add;
#else
    if (!hwnd) return;
    NOTIFYICONDATAW data{sizeof(data)};
    data.hWnd=hwnd;
    data.uID=1;
    data.uFlags=NIF_ICON|NIF_MESSAGE|NIF_TIP;
    data.uCallbackMessage=TrayEvent;
    data.hIcon=icon;
    auto tip=L"StillTray  ·  "+(playing?title(album().active):tr(L"暂停",L"Paused"));
    wcsncpy_s(data.szTip,tip.c_str(),_TRUNCATE);
    trayAdded=Shell_NotifyIconW((add||!trayAdded)?NIM_ADD:NIM_MODIFY,&data)!=FALSE;
    if (!trayAdded && !add) tray(true);
#endif
}
static VOID CALLBACK changed(PVOID context, BOOLEAN) {
    PostMessageW(static_cast<HWND>(context),FolderChange,0,0);
}
void App::watch(bool start) {
    if (wait) { UnregisterWaitEx(wait,INVALID_HANDLE_VALUE); wait=nullptr; }
    if (change!=INVALID_HANDLE_VALUE) {
        FindCloseChangeNotification(change);
        change=INVALID_HANDLE_VALUE;
    }
    if (!start || !hwnd || state.root.empty() || !available) return;
    change=FindFirstChangeNotificationW(state.root.c_str(),album().layout!=Layout::Flat,
            FILE_NOTIFY_CHANGE_FILE_NAME|FILE_NOTIFY_CHANGE_DIR_NAME|FILE_NOTIFY_CHANGE_LAST_WRITE);
    if (change!=INVALID_HANDLE_VALUE)
        RegisterWaitForSingleObject(&wait,change,changed,hwnd,INFINITE,WT_EXECUTEONLYONCE);
}
void App::clearImages() {
    ++generation;
    loader.clear();
    pending.clear();
    cache.clear();
    cacheOrder.clear();
}
void App::refresh(bool dropCache) {
    if (dropCache) clearImages();
    auto names=scanLibrary(state.root,album());
    available=names.has_value();
    if (names && discover(album(),*names)) {
        shortcuts(state.shortcuts);
        save();
    }
    pools=names?album().contents(*names):album().contents({});
    if (!album().valid(view)) view=All;
    Names stillHere(pools[view].begin(),pools[view].end());
    std::erase_if(selection,[&](const Str& x){return !stillHere.contains(x);});
    anchor=focus=-1;
    if (playing && pools[album().active].empty()) {
        pause();
        notice(tr(L"当前分组不可用，已暂停。",L"Group unavailable. Playback paused."),true);
    }
    redraw();
}
void App::switchView(int i) {
    if (!album().valid(i)) return;
    view=i;
    scroll=0;
    focus=anchor=-1;
    selection.clear();
    hover={};
    message.clear();
    redraw();
}
void App::shortcuts(bool enable) {
    for (int i:registered) UnregisterHotKey(hwnd,HotkeyBase+i);
    registered.clear();
    state.shortcuts=enable;
    if (!enable) return;
    bool failed=false;
    for (int i=First; i<First+9 && album().valid(i); ++i) {
        if (RegisterHotKey(hwnd,HotkeyBase+i,MOD_CONTROL|MOD_ALT|MOD_NOREPEAT,'1'+i-First))
            registered.insert(i);
        else failed=true;
    }
    if (failed) notice(tr(L"部分热键已被占用，请使用托盘切换。",
                           L"Some shortcuts are in use. Switch groups in the tray."),true);
}
void App::pause() {
    playing=false;
    if (hwnd) KillTimer(hwnd,SlideTimer);
    tray(); redraw();
}

void App::startTimer() {
    if (hwnd && !SetTimer(hwnd,SlideTimer,UINT(state.minutes)*60000u,nullptr)) {
        pause();
        notice(tr(L"无法启动轮播计时器。",L"Unable to start the slideshow timer."),true);
        return;
    }
    playing=true;
    tray();
    redraw();
}

void App::resumeOnLogin() {
    // --resume opts into timed playback. Leave the desktop untouched until
    // the first interval, when Windows has finished restoring the session.
    if (!available || !album().valid(album().active) || pools[album().active].empty()) {
        notice(tr(L"上次的分组暂时不可用，已保持暂停。",L"Previous group unavailable. Playback remains paused."),true);
        return;
    }
    startTimer();
    alerted=playing;
}

void App::play(int index,bool manual) {
    if (!album().valid(index)) return;
#ifdef STILLTRAY_REVIEW
    if (!mock) return;
#endif
    // A swap never falls through to All pictures if its group is empty.
    if (manual) refresh(false);
    auto stop=[&](Str why) {
        if (!manual || album().active==index) pause();
        notice(why,true);
    };
    if (pools[index].empty()) {
        stop(tr(L"此组没有可用图片。",L"No pictures available in this group."));
        return;
    }
    if (!alerted) {
        if (!confirm(tr(L"开始后会更换所有已连接屏幕的壁纸。\n\n如果 Wallhaven 也在轮播，请先在「壁纸设置 → 定时切换」选择「关闭」，以免两个程序交替换图。景序不会修改其他应用的设置。\n\n现在开始播放？",
            L"Start changing the wallpaper on all connected displays?\n\nIf another app is rotating wallpapers, turn its timer off first. StillTray will leave other apps’ settings alone."))) return;
        alerted=true;
    }
    if (!album().valid(index) || pools[index].empty()) return;
#ifdef STILLTRAY_REVIEW
    Desktop& desktop=*mock;
#else
    WinDesktop desktop;
#endif
    auto ids=desktop.monitors();
    auto& deck=album().decks[index];
    auto root=fs::path(state.root);
    auto batch=plan(pools[index],deck.history,ids.size(),state.random,rng,
                    [&](const Str& f){return decode(root/f);});
    if (batch.pictures.empty()) {
        stop(tr(L"没有可用的屏幕或可读取的图片。",L"No connected display or readable picture.")); return;
    }
    List paths;
    for (auto& name:batch.pictures) paths.push_back((root/name).wstring());
    if (!apply(desktop,ids,paths,originals)) {
        stop(tr(L"Windows 未能设置壁纸，请检查系统背景设置。",
                L"Windows could not set the wallpaper. Check your background settings.")); return;
    }
    deck.history=std::move(batch.history);
    album().active=index;
    startTimer();
    save();
    if (manual && playing) notice(tr(L"正在播放  ·  ",L"Playing  ·  ")+title(index));
    redraw();
}
struct Prompt { Str title; Str value; };
static INT_PTR CALLBACK promptProc(HWND w,UINT m,WPARAM wp,LPARAM lp) {
    if (m==WM_INITDIALOG) {
        auto p=reinterpret_cast<Prompt*>(lp);
        SetWindowLongPtrW(w,DWLP_USER,lp);
        SetWindowTextW(w,p->title.c_str());
        SetDlgItemTextW(w,101,p->value.c_str());
        SetDlgItemTextW(w,IDOK,tr(L"确定",L"OK").c_str());
        SetDlgItemTextW(w,IDCANCEL,tr(L"取消",L"Cancel").c_str());
        SendDlgItemMessageW(w,101,EM_SETLIMITTEXT,32,0);
        SendDlgItemMessageW(w,101,EM_SETSEL,0,-1);
        return TRUE;
    }
    if (m==WM_COMMAND) {
        if (LOWORD(wp)==IDOK) {
            auto p=reinterpret_cast<Prompt*>(GetWindowLongPtrW(w,DWLP_USER));
            wchar_t buf[34]{};
            GetDlgItemTextW(w,101,buf,34);
            p->value=trim(buf);
            if (p->value.empty()) return TRUE;
            EndDialog(w,IDOK); return TRUE;
        }
        if (LOWORD(wp)==IDCANCEL) { EndDialog(w,IDCANCEL); return TRUE; }
    }
    return FALSE;
}

static Str knownRoot(const State& state, const Str& path) {
    for (const auto& [key,album]:state.albums)
        if (CompareStringOrdinal(key.c_str(),-1,path.c_str(),-1,TRUE)==CSTR_EQUAL) return key;
    return path;
}
void App::openLibrary(Str folder) {
    if (folder.empty()) return;
    folder=knownRoot(state,folder);
    if (folder==state.root) {
        refresh(true); watch(true); return;
    }
    auto it=state.albums.find(folder);
    bool fresh=it==state.albums.end();
    auto names=fresh?scan(folder):scanLibrary(folder,it->second);
    if (!names) {
        notice(tr(L"无法访问图库。新建共享图库请用「导入分组」。",
                  L"Cannot open folder. Use Import groups for a new network share."));
        return;
    }
    pause(); watch(false);
    state.root=folder;
    state.albums.erase(L"");
    if (fresh) {
        album().add(tr(L"风景",L"Landscapes"));
        album().add(tr(L"人物",L"People"));
    }
    side=std::max(0,(album().active-First-1)*44);
    switchView(album().active);
    clearImages();
    discover(album(),*names);
    pools=album().contents(*names);
    available=true;
    shortcuts(state.shortcuts);
    tray(); watch(true); save();
}
bool App::commitImport(const Str& folder, ImportPlan plan, const List& files) {
    if (!plan.ready() || plan.counts.empty() || !validRoot(folder,true)) return false;
    State draft=state;
    int first=plan.counts.begin()->first;
    if (!draft.albums.contains(folder)) plan.album.active=first;
    draft.root=folder;
    draft.albums.erase(L"");
    draft.album()=std::move(plan.album);
#ifndef STILLTRAY_REVIEW
    if (!loaded || !writeState(settings,draft)) return false;
#endif
    pause(); watch(false); clearImages();
    state=std::move(draft);
    available=true;
    pools=album().contents(files);
    side=std::max(0,(first-First-1)*44);
    switchView(first);
    shortcuts(state.shortcuts);
    tray(); watch(true);
    notice(tr(L"已导入分组。点击「播放这组」开始。",L"Groups imported. Click Play group to start."));
    return true;
}
void App::importGroups(bool csv) {
    Str previous=state.root;
    Manifest manifest;
    if (csv) {
        auto path=chooseCSV(hwnd);
        if (path.empty()) return;
        manifest=parseCSV(readCSV(path));
        if (!manifest.error.empty()) {
            MessageBoxW(hwnd,manifest.error.c_str(),Product.c_str(),MB_OK|MB_ICONWARNING);
            return;
        }
        previous=fs::path(path).parent_path().wstring();
    }
    auto title=csv?tr(L"选择清单中相对路径对应的图片根目录",L"Choose the picture folder for the paths in this CSV"):
                   tr(L"选择包含各分类子文件夹的上一级目录",L"Choose the folder containing your category folders");
    auto folder=knownRoot(state,chooseRoot(hwnd,previous,title));
    if (folder.empty()) return;
    const auto it=state.albums.find(folder);
    Album base;
    if (it!=state.albums.end()) {
        base=it->second;
        if (csv && base.layout==Layout::Flat) base.keepRoot=true;
    }
    auto cursor=SetCursor(LoadCursorW(nullptr,IDC_WAIT));
    auto files=csv?scanLibrary(folder,base,&manifest):scan(folder,Layout::Folders);
    SetCursor(cursor);
    if (!files) {
        MessageBoxW(hwnd,tr(L"无法读取图片目录，请检查路径、共享连接和访问权限。",
            L"Cannot read the picture folder. Check the path, share and permissions.").c_str(),
            Product.c_str(),MB_OK|MB_ICONWARNING);
        return;
    }
    auto plan=csv?byManifest(base,*files,manifest):byFolder(base,*files);
    auto preview=describe(plan);
    if (!plan.ready()) {
        MessageBoxW(hwnd,preview.c_str(),Product.c_str(),MB_OK|MB_ICONWARNING);
        return;
    }
    preview+=L"\n\n"+folder+L"\n";
    preview+=csv?tr(L"按清单合并同名分组。",L"Merge the listed pictures into groups by name."):
                 tr(L"按子文件夹分组，刷新时自动加入新图。",L"Group by subfolder and add new pictures on refresh.");
    preview+=tr(L"\n保留已有分组，不复制原图。导入后暂停播放。\n\n确认导入？",
                L"\nKeep existing groups and originals in place. Playback will pause.\n\nImport groups?");
    if (!confirm(preview)) return;
    if (!commitImport(folder,std::move(plan),*files))
        MessageBoxW(hwnd,tr(L"未能保存导入结果，原有图库保持不变。请检查设置目录的写入权限和空间。",
            L"Could not save the import. Your library is unchanged. Check permissions and disk space.").c_str(),
            Product.c_str(),MB_OK|MB_ICONERROR);
}
void App::command(int id) {
    if (!id || importing) return;
    message.clear();
    if (id>=MenuLibrary && id<MenuLibrary+int(state.albums.size())) {
        openLibrary(std::next(state.albums.begin(),id-MenuLibrary)->first);
    } else if (id>=MenuMinutes && id<MenuMinutes+int(std::size(Minutes))) {
        state.minutes=Minutes[id-MenuMinutes];
        if (playing) startTimer();
        save();
    } else if (id>=MenuAdd && id<MenuAdd+int(album().decks.size())) {
        auto& deck=album().decks[id-MenuAdd];
        for (const auto& name:selection) deck.include(name);
        auto text=tr(L"已加入  ·  ",L"Added to  ·  ")+deck.name;
        selection.clear();
        refresh(false); save(); notice(text);
    } else if (id>=MenuGroup && id<MenuGroup+int(album().decks.size())) {
        play(id-MenuGroup,true);
    } else switch (id) {
    case Choose: openLibrary(chooseRoot(hwnd,state.root)); break;
    case ImportFolders:
    case ImportCSV:
        importing=true;
        importGroups(id==ImportCSV);
        importing=false;
        break;
    case Add:
    case Rename: {
        if (state.root.empty()) { command(Choose); break; }
        if (id==Rename && view<First) break;
        Prompt p{id==Add ? tr(L"新建分组",L"New group") : tr(L"重命名分组",L"Rename group"),
                 id==Add ? Str{} : title(view)};
        if (DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(100),hwnd,promptProc,
                            reinterpret_cast<LPARAM>(&p))!=IDOK) break;
        if (!album().available(p.value,id==Add?-1:view)) {
            notice(tr(L"名称重复或不可用，请换一个。",L"Name unavailable. Choose another.")); break;
        }
        if (id==Rename) {
            album().decks[view].name=p.value;
            tray();
        } else {
            int idx=album().add(p.value);
            if (idx<0) { notice(tr(L"最多 64 个自建分组。",L"Up to 64 custom groups.")); break; }
            album().decks[idx].files=selection;
            switchView(idx);
            side=idx*44;
            shortcuts(state.shortcuts);
        }
        refresh(false); save(); break;
    }
    case Remove: {
        if (view<First) break;
        Str question=tr(L"删除分组「",L"Delete “")+title(view)+
            tr(L"」？原始图片仍保留在磁盘上。",L"”? Original pictures will stay on disk.");
        if (!confirm(question)) break;
        if (album().active==view) pause();
        album().remove(view);
        switchView(All); refresh(false); shortcuts(state.shortcuts); save(); break;
    }
    case Unassign:
        if (view>=First && !selection.empty()) {
            for (auto& s:selection) album().decks[view].exclude(s);
            selection.clear();
            refresh(false); save();
            notice(tr(L"已移出分组，原图保留。",L"Removed from this group. Originals kept."));
        }
        break;
    case AllSelect: selection=Names(pools[view].begin(),pools[view].end()); break;
    case Clear: selection.clear(); anchor=focus=-1; break;
    case Play: play(view,true); break;
    case Next: play(album().active,true); break;
    case Pause: if (playing) pause(); else play(album().active,true); break;
    case Show: show(); break;
    case Restore: {
#ifndef STILLTRAY_REVIEW
        pause();
        WinDesktop desktop;
        bool ok=restore(desktop,originals);
        notice(ok?tr(L"已恢复本次播放前的静态壁纸。",L"Previous pictures restored.") :
                  tr(L"部分屏幕未恢复，请检查连接和原图。",L"Check the original files and display connections."),true);
#endif
        break;
    }
    case Shuffle: state.random=!state.random; save(); break;
    case Keys: shortcuts(!state.shortcuts); save(); break;
    case Refresh: refresh(true); watch(true); break;
    case Info:
        MessageBoxW(hwnd,tr(
            L"景序   ·   StillTray 0.1.0-preview.1+import\n\n点「导入分组」可按子文件夹建组，或读取 CSV 的分类和相对路径。\n\n在左侧选组浏览。点击缩略图可多选，按住 Shift 连选，Ctrl+A 全选。按 F5 刷新。\n\n播放时关闭窗口会收进托盘。右键托盘图标可切换分组、暂停或退出。热键对应前 9 个自建分组，删除或切换图库后编号会变化。\n\n设置保存在 %LOCALAPPDATA%\\StillTray。\nMIT License  ·  Ggx21 / StillTray",
            L"StillTray 0.1.0-preview.1+import\n\nUse Import groups to read subfolders or a CSV list with group and path columns.\n\nBrowse groups on the left. Click to select multiple pictures, Shift for a range, Ctrl+A for all. F5 refreshes the folder.\n\nClose to the tray. Right-click the tray icon to switch groups, pause, or quit. Hotkeys follow the first nine custom groups in order.\n\nSettings in %LOCALAPPDATA%\\StillTray.\nMIT License  ·  Ggx21 / StillTray").c_str(),Product.c_str(),MB_OK);
        break;
    case Exit: DestroyWindow(hwnd); return;
    default: break;
    }
    redraw();
}
static void item(HMENU m, int id, Str text, bool enabled=true, bool check=false) {
    AppendMenuW(m,MF_STRING|(enabled?MF_ENABLED:MF_GRAYED)|(check?MF_CHECKED:MF_UNCHECKED),
                id,text.c_str());
}
static void sep(HMENU m) { AppendMenuW(m,MF_SEPARATOR,0,nullptr); }
void App::showMenu(int menu,POINT pt) {
    HMENU root=CreatePopupMenu();
    if (menu==ImportMenu) {
        item(root,ImportFolders,tr(L"按子文件夹分组…",L"Group by subfolder…"));
        item(root,ImportCSV,tr(L"从 CSV 清单导入…",L"Import a CSV list…"));
    } else if (menu==LibraryMenu) {
        item(root,Choose,tr(L"选择本地文件夹…\tCtrl+O",L"Choose local folder…\tCtrl+O"));
        sep(root);
        int index=MenuLibrary;
        for (const auto& entry:state.albums) {
            if (!entry.first.empty())
                item(root,index,quoteMenu(entry.first),true,entry.first==state.root);
            ++index;
        }
    } else if (menu==Assign) {
        for (int i=First; album().valid(i); ++i) item(root,MenuAdd+i,quoteMenu(title(i)));
        if (album().valid(First)) sep(root);
        item(root,Add,tr(L"新建分组并加入…",L"Add to a new group…"));
    } else if (menu==More) {
        item(root,Rename,tr(L"重命名…",L"Rename…"));
        item(root,Remove,tr(L"删除分组…",L"Delete group…"));
    } else {
        HMENU preferences=root;
        if (menu==Nothing) {
            item(root,Show,tr(L"打开景序",L"Open StillTray"));
            SetMenuDefaultItem(root,Show,FALSE);
            sep(root);
            for (int i=0; album().valid(i); ++i) {
                if (i==Inbox && pools[i].empty()) continue;
                Str label=quoteMenu(title(i))+L"   ("+std::to_wstring(pools[i].size())+L")";
                if (registered.contains(i)) label+=L"\t"+hotkey(i);
                item(root,MenuGroup+i,label,!pools[i].empty(),playing && album().active==i);
            }
            sep(root);
            item(root,Pause,playing?tr(L"暂停轮播",L"Pause"):tr(L"继续播放",L"Resume"),
                 !pools[album().active].empty());
            item(root,Next,tr(L"下一张",L"Next"),!pools[album().active].empty());
            preferences=CreatePopupMenu();
            AppendMenuW(root,MF_POPUP,reinterpret_cast<UINT_PTR>(preferences),tr(L"设置",L"Settings").c_str());
        }
        HMENU intervals=CreatePopupMenu();
        for (int j=0; j<int(std::size(Minutes)); ++j)
            item(intervals,MenuMinutes+j,std::to_wstring(Minutes[j])+tr(L" 分钟",L" min"),
                 true,state.minutes==Minutes[j]);
        AppendMenuW(preferences,MF_POPUP,reinterpret_cast<UINT_PTR>(intervals),tr(L"播放间隔",L"Interval").c_str());
        item(preferences,Shuffle,tr(L"打乱顺序",L"Shuffle"),true,state.random);
        item(preferences,Keys,tr(L"分组热键   Ctrl+Alt+1–9",L"Group shortcuts   Ctrl+Alt+1–9"),true,state.shortcuts);
        sep(preferences);
        item(preferences,Refresh,tr(L"刷新图库\tF5",L"Refresh\tF5"));
        item(preferences,Restore,tr(L"恢复播放前的壁纸",L"Restore previous pictures"),!originals.empty());
        item(preferences,Info,tr(L"使用说明与版本",L"Help and version"));
        sep(root);
        item(root,Exit,tr(L"退出景序",L"Quit StillTray"));
    }
    SetForegroundWindow(hwnd);
    int id=TrackPopupMenu(root,TPM_RETURNCMD|TPM_RIGHTBUTTON|TPM_NONOTIFY,
                          pt.x,pt.y,0,hwnd,nullptr);
    DestroyMenu(root);
    if (hwnd) PostMessageW(hwnd,WM_NULL,0,0);
    hover={};
    command(id);
}
void App::hide() {
    if (!trayAdded) tray(true);
    if (!trayAdded) {
        if (confirm(tr(L"系统托盘不可用，是否退出景序？",L"No tray available. Quit StillTray?")))
            DestroyWindow(hwnd);
        return;
    }
    ShowWindow(hwnd,SW_HIDE);
    clearImages();
    loader.stop();
    hover={};
    selection.clear();
}
void App::show() {
    if (!IsWindowVisible(hwnd)) {
        refresh(false);
        watch(true);
    }
    ShowWindow(hwnd,SW_RESTORE);
    SetForegroundWindow(hwnd);
    redraw();
}
void App::init() {
    dpi=GetDpiForWindow(hwnd)/96.0f;
    icon=static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(1),IMAGE_ICON,
                       GetSystemMetrics(SM_CXSMICON),GetSystemMetrics(SM_CYSMICON),LR_SHARED));
    settings=statePath();
    std::error_code ec;
    bool exists=fs::exists(settings,ec);
    if (settings.empty() || ec || (exists && !readState(settings,state))) {
        MessageBoxW(hwnd,tr(L"设置不可读取，景序没有覆盖它。请检查 %LOCALAPPDATA%\\StillTray\\state.txt。",
            L"Cannot read settings. Your file was left intact. Check %LOCALAPPDATA%\\StillTray\\state.txt.").c_str(),
            Product.c_str(),MB_ICONERROR|MB_OK);
        return;
    }
    loaded=true;
    view=album().active;
    refresh(false);
    tray(true); watch(true); shortcuts(state.shortcuts);
}
void App::end() {
    watch(false);
    loader.stop();
    MSG m;
    while (PeekMessageW(&m,hwnd,ImageReady,ImageReady,PM_REMOVE)) delete reinterpret_cast<Thumb*>(m.lParam);
    shortcuts(false);
    if (trayAdded) {
        NOTIFYICONDATAW n{sizeof(n)}; n.hWnd=hwnd; n.uID=1;
        Shell_NotifyIconW(NIM_DELETE,&n);
    }
}

void App::updateLayout(int index) {
    RECT rc{};
    GetClientRect(hwnd,&rc);
    int grid=std::max(1,int(rc.bottom/dpi)-220);
    int y=(index/std::max(1,columns))*rowH;
    if (y<scroll) scroll=y;
    if (y+rowH>scroll+grid) scroll=std::min(maxScroll,y+rowH-grid);
}
void App::click(Target t, bool shift) {
    if (t.zone==Zone::Group) { switchView(t.id); return; }
    if (t.zone==Zone::Tile) {
        auto& names=pools[view];
        if (t.id<0 || t.id>=int(names.size())) return;
        focus=t.id;
        if (shift && anchor>=0 && anchor<int(names.size())) {
            for (int i=std::min(t.id,anchor); i<=std::max(t.id,anchor); ++i)
                selection.insert(names[i]);
        } else {
            anchor=t.id;
            if (!selection.erase(names[t.id])) selection.insert(names[t.id]);
        }
        message.clear(); redraw(); return;
    }
    if (t.id==Settings || t.id==Assign || t.id==More || t.id==ImportMenu || t.id==LibraryMenu) {
        POINT p{};
        GetCursorPos(&p);
        showMenu(t.id,p);
    } else command(t.id);
}
Target App::find(POINT pt) const {
    for (auto it=hits.rbegin(); it!=hits.rend(); ++it)
        if (PtInRect(&it->box,pt)) return it->action;
    return {};
}
void App::key(int vk) {
    bool ctrl=(GetKeyState(VK_CONTROL)&0x8000)!=0;
    bool shift=(GetKeyState(VK_SHIFT)&0x8000)!=0;
    if (vk==VK_ESCAPE) { if (selection.empty()) hide(); else command(Clear); }
    else if (vk==VK_F5) command(Refresh);
    else if (ctrl && vk=='A') command(AllSelect);
    else if (ctrl && vk=='O') command(Choose);
    else if (ctrl && vk=='N') command(Add);
    else if (vk==VK_F2) command(Rename);
    else if (vk==VK_RETURN && selection.empty()) command(Play);
    else if (vk==VK_DELETE && view>=First && !selection.empty()) command(Unassign);
    else if (vk==VK_RETURN && !selection.empty()) {
        POINT pt{int(260*dpi),int(138*dpi)}; ClientToScreen(hwnd,&pt); showMenu(Assign,pt);
    } else if (vk==VK_TAB) {
        int count=int(album().decks.size());
        switchView((view+(shift?-1:1)+count)%count);
        side=std::min(sideMax,std::max(0,(view-First-1)*44)); redraw();
    } else if (!pools[view].empty()) {
        if (vk==VK_SPACE && focus>=0) click({Zone::Tile,focus},shift);
        else if (vk==VK_SPACE) command(Pause);
        else if (vk>=VK_LEFT && vk<=VK_DOWN) {
            int step=vk==VK_LEFT?-1:vk==VK_RIGHT?1:vk==VK_UP?-columns:columns;
            focus=std::clamp(focus<0?0:focus+step,0,int(pools[view].size())-1);
            updateLayout(focus); redraw();
        }
    }
}
LRESULT App::receive(UINT m,WPARAM wp,LPARAM lp) {
    if (m==taskbar) { trayAdded=false; tray(true); if (!trayAdded) show(); return 0; }
    switch (m) {
    case WM_ERASEBKGND: return TRUE;
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        auto dc=BeginPaint(hwnd,&ps);
        RECT r; GetClientRect(hwnd,&r);
        if (r.right>0 && r.bottom>0) paint(dc,r.right,r.bottom);
        EndPaint(hwnd,&ps);
        return 0;
    }
    case WM_SIZE: if (wp!=SIZE_MINIMIZED) redraw(); return 0;
    case WM_GETMINMAXINFO: {
        auto mm=reinterpret_cast<MINMAXINFO*>(lp);
        mm->ptMinTrackSize={int(864*dpi),int(560*dpi)};
        return 0;
    }
    case WM_DPICHANGED: {
        dpi=HIWORD(wp)/96.0f;
        auto rc=reinterpret_cast<RECT*>(lp);
        SetWindowPos(hwnd,nullptr,rc->left,rc->top,rc->right-rc->left,rc->bottom-rc->top,
                     SWP_NOZORDER|SWP_NOACTIVATE);
        redraw(); return 0;
    }
    case WM_MOUSEWHEEL: {
        POINT pt{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
        ScreenToClient(hwnd,&pt);
        int d=GET_WHEEL_DELTA_WPARAM(wp);
        if (pt.x<220*dpi) side=std::clamp(side-(d*44)/120,0,sideMax);
        else scroll=std::clamp(scroll-(d*105)/120,0,maxScroll);
        hover={}; redraw(); return 0;
    }
    case WM_MOUSEMOVE: {
        TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,hwnd,0};
        TrackMouseEvent(&track);
        Target t=find({GET_X_LPARAM(lp),GET_Y_LPARAM(lp)});
        if (t!=hover) { hover=t; redraw(); }
        SetCursor(LoadCursorW(nullptr,t==Target{}?IDC_ARROW:IDC_HAND));
        return 0;
    }
    case WM_MOUSELEAVE: hover={}; redraw(); return 0;
    case WM_LBUTTONDOWN:
        SetCapture(hwnd);
        down=find({GET_X_LPARAM(lp),GET_Y_LPARAM(lp)});
        return 0;
    case WM_LBUTTONUP: {
        Target t=find({GET_X_LPARAM(lp),GET_Y_LPARAM(lp)});
        bool activate=down==t;
        down={}; ReleaseCapture();
        if (activate && t!=Target{}) click(t,(wp&MK_SHIFT)!=0);
        return 0;
    }
    case WM_RBUTTONUP: {
        POINT pt{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
        auto t=find(pt);
        ClientToScreen(hwnd,&pt);
        if (t.zone==Zone::Tile && t.id<int(pools[view].size())) {
            if (!selection.contains(pools[view][t.id])) { selection.clear(); click(t,false); }
            showMenu(Assign,pt);
        } else if (t.zone==Zone::Group && t.id>=First) {
            switchView(t.id); showMenu(More,pt);
        }
        return 0;
    }
    case WM_KEYDOWN:
        if (!(lp&(1LL<<30)) || (wp>=VK_LEFT && wp<=VK_DOWN)) key(int(wp));
        return 0;
    case ImageReady: {
        std::unique_ptr<Thumb> thumb(reinterpret_cast<Thumb*>(lp));
        if (thumb->generation!=generation) return 0;
        pending.erase(thumb->file);
        cacheOrder.push_back(thumb->file);
        cache[thumb->file]=std::move(thumb->pixels);
        while (cacheOrder.size()>std::max<size_t>(54,hits.size()*2)) {
            cache.erase(cacheOrder.front()); cacheOrder.pop_front();
        }
        redraw();
        return 0;
    }
    case FolderChange:
        if (change!=INVALID_HANDLE_VALUE) {
            watch(true);
            SetTimer(hwnd,ChangeTimer,550,nullptr);
        }
        return 0;
    case WM_TIMER:
        if (importing && (wp==SlideTimer || wp==ChangeTimer)) return 0;
        if (wp==SlideTimer && playing) {
            refresh(false);
            if (playing) play(album().active,false);
        } else if (wp==ChangeTimer) {
            KillTimer(hwnd,wp); refresh(true);
        } else if (wp==MessageTimer) {
            KillTimer(hwnd,wp); message.clear(); redraw();
        }
        return 0;
    case WM_HOTKEY:
        if (!importing && registered.contains(int(wp)-HotkeyBase)) play(int(wp)-HotkeyBase,true);
        return 0;
    case TrayEvent:
        if (importing) return 0;
        if (lp==WM_RBUTTONUP || lp==WM_CONTEXTMENU) {
            POINT pt; GetCursorPos(&pt); showMenu(Nothing,pt);
        } else if (lp==WM_LBUTTONUP) show();
        return 0;
    case ShowApp: show(); return 0;
    case QuitApp: DestroyWindow(hwnd); return 0;
    case WM_CLOSE: hide(); return 0;
    case WM_DESTROY: end(); PostQuitMessage(0); return 0;
    default: return DefWindowProcW(hwnd,m,wp,lp);
    }
}
#ifndef STILLTRAY_REVIEW
static LRESULT CALLBACK windowProc(HWND w,UINT m,WPARAM wp,LPARAM lp) {
    if (m==WM_NCCREATE) {
        auto p=static_cast<App*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        p->hwnd=w;
        SetWindowLongPtrW(w,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(p));
    }
    auto p=reinterpret_cast<App*>(GetWindowLongPtrW(w,GWLP_USERDATA));
    return p ? p->receive(m,wp,lp) : DefWindowProcW(w,m,wp,lp);
}
static int launch(HINSTANCE instance,const Str& args) {
    bool close=_wcsicmp(args.c_str(),L"--quit")==0;
    bool resume=_wcsicmp(args.c_str(),L"--resume")==0;
    bool background=resume || _wcsicmp(args.c_str(),L"--tray")==0;
    HANDLE single=CreateMutexW(nullptr,FALSE,L"Local\\StillTray.Application.1");
    if (!single || GetLastError()==ERROR_ALREADY_EXISTS) {
        if (auto prev=FindWindowW(WindowClass,nullptr)) {
            DWORD pid{};
            GetWindowThreadProcessId(prev,&pid);
            if (close) PostMessageW(prev,QuitApp,0,0);
            else if (!background) {
                AllowSetForegroundWindow(pid);
                PostMessageW(prev,ShowApp,0,0);
            }
        }
        if (single) CloseHandle(single);
        return 0;
    }
    if (close) { CloseHandle(single); return 0; }
    WNDCLASSEXW wc{sizeof(wc)};
    wc.hInstance=instance; wc.lpszClassName=WindowClass;
    wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    wc.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(1));
    wc.lpfnWndProc=windowProc;
    if (!RegisterClassExW(&wc)) return 1;
    RECT work{}; SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
    App app;
    app.dpi=GetDpiForSystem()/96.0f;
    int w=std::min(int(1140*app.dpi),int(work.right-work.left));
    int h=std::min(int(782*app.dpi),int(work.bottom-work.top));
    auto win=CreateWindowExW(0,WindowClass,Product.c_str(),WS_OVERLAPPEDWINDOW,
                            (work.left+work.right-w)/2,(work.bottom+work.top-h)/2,w,h,
                            nullptr,nullptr,instance,&app);
    if (!win) return 2;
    app.init();
    if (!app.loaded) { DestroyWindow(win); return 3; }
    if (resume) app.resumeOnLogin();
    if (!background || !app.trayAdded) app.show();
    MSG msg;
    while (GetMessageW(&msg,nullptr,0,0)>0) {
        TranslateMessage(&msg); DispatchMessageW(&msg);
    }
    CloseHandle(single);
    return 0;
}
#endif
} // namespace st

#ifndef STILLTRAY_REVIEW
int WINAPI wWinMain(HINSTANCE h,HINSTANCE,PWSTR args,int) {
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (FAILED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED))) return 2;
    Gdiplus::GdiplusStartupInput input;
    ULONG_PTR token{};
    if (Gdiplus::GdiplusStartup(&token,&input,nullptr)!=Gdiplus::Ok) return 3;
    int rc=st::launch(h,args);
    Gdiplus::GdiplusShutdown(token);
    CoUninitialize();
    return rc;
}
#else
#include "../tests/view.hpp"
#endif
