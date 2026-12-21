#include "app.hpp"
#include <gdiplus.h>
#include <cmath>
using namespace Gdiplus;

namespace st {
namespace {
using Ink=unsigned long;
const Ink paper=0xf7f8f5, dark=0x163d35, pine=0x12624f, mint=0xb5ebce,
          body=0x1c352f, muted=0x64766d, cloud=0xdde5de, snow=0xffffff,
          soft=0xe2efe6, rail=0x103e36, hint=0xa2c2b6;
const Ink colors[]={0x88dcb0,0xffbc97,0x93c8ef,0xe4c7ff,0xf2db8f,0xee9eaf};
Color paintOf(Ink c) { return Color(static_cast<ARGB>(c | 0xff000000)); }
void rounded(GraphicsPath& path, float x,float y,float w,float h,float r) {
    r=std::min({r,w/2,h/2});
    if (r<=0) { path.AddRectangle(RectF(x,y,w,h)); return; }
    path.AddArc(x,y,2*r,2*r,180.f,90.f);
    path.AddArc(x+w-r*2,y,r*2,r*2,270.f,90.f);
    path.AddArc(x+w-r*2,y+h-r*2,r*2,r*2,0.f,90.f);
    path.AddArc(x,y+h-r*2,r*2,r*2,90.f,90.f);
    path.CloseFigure();
}
class Canvas {
public:
    Graphics& g;
    float scale;
    App& app;
    Canvas(Graphics& gc,float s,App& owner):g(gc),scale(s),app(owner) {
        g.ScaleTransform(scale,scale);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        g.SetInterpolationMode(InterpolationModeHighQualityBilinear);
        g.SetPixelOffsetMode(PixelOffsetModeHalf);
    }
    void box(int x,int y,int w,int h,int r,Ink color,Ink border=0,int stroke=1) {
        if (w<=0 || h<=0) return;
        GraphicsPath p;
        rounded(p,float(x),float(y),float(w),float(h),float(r));
        if (color) {
            SolidBrush brush(paintOf(color));
            g.FillPath(&brush,&p);
        }
        if (border) {
            Pen pen(paintOf(border),float(stroke));
            g.DrawPath(&pen,&p);
        }
    }
    void dot(int x,int y,int r,Ink ink) {
        SolidBrush b(paintOf(ink));
        g.FillEllipse(&b,x-r,y-r,r*2,r*2);
    }
    void label(const Str& s,int x,int y,int w,int h,int size,Ink ink,bool bold=false,
               StringAlignment alignment=StringAlignmentNear,bool symbol=false) {
        if (s.empty() || w<2) return;
        Font f(symbol?L"Segoe MDL2 Assets":(chinese()?L"Microsoft YaHei UI":L"Segoe UI"),
               float(size),bold?FontStyleBold:FontStyleRegular,UnitPixel);
        StringFormat fmt(StringFormat::GenericTypographic());
        fmt.SetAlignment(alignment);
        fmt.SetLineAlignment(StringAlignmentCenter);
        fmt.SetFormatFlags(StringFormatFlagsNoWrap);
        fmt.SetTrimming(StringTrimmingEllipsisCharacter);
        SolidBrush brush(paintOf(ink));
        g.DrawString(s.data(),int(s.size()),&f,RectF(float(x),float(y),float(w),float(h)),&fmt,&brush);
    }
    void glyph(wchar_t c,int x,int y,int side,int size,Ink ink) {
        const float a=x+(side-size)*0.5f, b=y+(side-size)*0.5f;
        if (c==0xe8b7 || c==0xe8da) {
            Pen pen(paintOf(ink),1.45f);
            PointF outline[]={{a,b+size*.85f},{a,b+size*.17f},{a+size*.36f,b+size*.17f},
                {a+size*.49f,b+size*.32f},{a+size*.95f,b+size*.32f},{a+size*.95f,b+size*.85f}};
            pen.SetLineJoin(LineJoinRound);
            g.DrawPolygon(&pen,outline,6);
        } else if (c==0xe91b) {
            Pen pen(paintOf(ink),1.35f);
            for (int i=0; i<4; ++i)
                g.DrawRectangle(&pen,a+(i%2)*size*.53f,b+(i/2)*size*.53f,size*.36f,size*.36f);
        } else label(Str(1,c),x,y,side,side,size,ink,false,StringAlignmentCenter,true);
    }
    void hit(Target t,int x,int y,int w,int h) {
        auto px=[&](int v){return LONG(std::lround(float(v)*scale));};
        app.hits.push_back({{px(x),px(y),px(x+w),px(y+h)},t});
    }
    void button(int id,int x,int y,int w,int h,wchar_t icon,const Str& text,
                bool primary=false,bool enabled=true,bool subtle=false) {
        Target tag{Zone::Command,id};
        bool hot=enabled && app.hover==tag;
        if (enabled) hit(tag,x,y,w,h);
        Ink ink=!enabled?0x899d94:(primary?snow:pine);
        Ink bg=!enabled?0xe7ece8:primary?(hot?0x0b4c3a:pine):(hot?0xe3eee6:subtle?0:snow);
        box(x,y,w,h,9,bg,(!primary&&!subtle&&enabled)?cloud:0);
        if (text.empty()) glyph(icon,x+(w-h)/2,y,h,17,ink);
        else {
            if (icon) glyph(icon,x+3,y,h,15,ink);
            int pad=icon?h:0;
            label(text,x+pad-(icon?3:0),y,w-pad-(icon?9:0),h,14,ink,true,StringAlignmentCenter);
        }
    }
    void picture(Pixels& pix,int x,int y,int w,int h) {
        if (pix.data.empty()) return;
        GraphicsPath path;
        rounded(path,float(x),float(y),float(w),float(h),11);
        auto old=g.Save();
        g.SetClip(&path,CombineModeIntersect);
        Bitmap b(INT(pix.w),INT(pix.h),INT(pix.w*4),PixelFormat32bppPARGB,
                 reinterpret_cast<BYTE*>(pix.data.data()));
        g.DrawImage(&b,Rect(x-1,y-1,w+2,h+2),0,0,INT(pix.w),INT(pix.h),UnitPixel);
        g.Restore(old);
    }
    void logo(int x,int y) {
        box(x,y,42,42,12,0x216453);
        dot(x+28,y+12,5,0xffd685);
        Point p[5]={{x+4,y+31},{x+15,y+12},{x+23,y+25},{x+30,y+18},{x+38,y+31}};
        SolidBrush b(paintOf(mint));
        g.FillPolygon(&b,p,5);
        Point q[5]={{x+4,y+34},{x+15,y+24},{x+23,y+32},{x+30,y+27},{x+38,y+34}};
        SolidBrush a(paintOf(snow));
        g.FillPolygon(&a,q,5);
    }
};
} // namespace

void App::paint(HDC dest,int pixelW,int pixelH) {
    hits.clear();
    int w=int(std::round(pixelW/dpi)), h=int(std::round(pixelH/dpi));
    if (w<640 || h<340) return;
    Bitmap buffer(pixelW,pixelH,PixelFormat32bppPARGB);
    Graphics g(&buffer);
    g.Clear(paintOf(paper));
    Canvas c(g,dpi,*this);
    const int railW=220, pad=30, left=railW+pad, right=w-pad, bodyW=right-left;
    const auto center=StringAlignmentCenter;
    const auto endAlign=StringAlignmentFar;
    c.box(-1,-1,railW+1,h+2,0,rail);
    c.logo(22,22);
    c.label(chinese()?L"景序":L"StillTray",76,17,133,32,22,snow,true);
    c.label(chinese()?L"S T I L L T R A Y":L"STILL WALLPAPERS",77,47,137,18,10,hint,true);
    c.label(tr(L"图库",L"LIBRARY"),26,88,148,22,12,hint,true);
    auto row=[&](int i,int y) {
        bool current=i==view;
        Target t{Zone::Group,i};
        if (current || hover==t) c.box(13,y,194,39,9,current?0x2b5f50:0x224f44);
        Ink ink=current?snow:0xd7e7de;
        if (i<First) c.glyph(i==All?0xe91b:0xe8b7,18,y,39,17,current?mint:ink);
        else c.dot(37,y+20,5,colors[(i-First)%std::size(colors)]);
        c.label(title(i),58,y,109,39,14,ink,current);
        c.label(std::to_wstring(pools[i].size()),158,y,34,39,13,current?mint:hint,false,endAlign);
        c.hit(t,13,y,194,39);
        if (playing && i==album().active) c.box(13,y+9,3,21,1,mint);
    };
    row(All,116); row(Inbox,160);
    c.box(23,216,174,1,0,0x366055);
    c.label(tr(L"我的分组",L"MY GROUPS"),26,232,144,27,12,hint,true);
    if (!state.root.empty()) {
        if (hover==Target{Zone::Command,Add}) c.box(168,230,32,32,8,0x326758);
        c.glyph(0xe710,168,230,32,16,mint);
        c.hit({Zone::Command,Add},168,230,32,32);
    }
    int sideH=std::max(1,h-267-143);
    int rows=std::max(1,sideH/44);
    sideMax=std::max(0,(int(album().decks.size())-First-rows)*44);
    side=std::clamp(side,0,sideMax);
    for (int j=0; j<rows; ++j) {
        int i=First+side/44+j;
        if (album().valid(i)) row(i,267+j*44);
    }
    if (sideMax>0) {
        int top=267+(rows*44-32)*side/sideMax;
        c.box(212,top,3,30,1,0x608778);
    }
    if (!album().valid(First)) c.label(tr(L"选择图库后创建分组",L"Choose a folder first"),26,265,180,36,13,hint);
    c.box(15,h-136,190,118,14,0x1d5044);
    c.dot(34,h-111,4,playing?mint:0xe5c886);
    c.label(playing?tr(L"正在播放",L"Playing"):tr(L"已暂停",L"Paused"),46,h-123,98,24,12,0xc1d8ca);
    c.label(std::to_wstring(state.minutes)+tr(L" 分钟",L" min"),128,h-123,60,24,12,0xc1d8ca,false,endAlign);
    c.label(title(album().active),31,h-100,162,28,16,snow,true);
    auto control=[&](int id,int x,wchar_t icon) {
        Target t{Zone::Command,id};
        bool enabled=!pools[album().active].empty();
        if (enabled) c.hit(t,x,h-64,70,34);
        c.box(x,h-64,70,34,8,hover==t?0x437968:0x306458);
        c.glyph(icon,x+18,h-64,34,16,enabled?snow:hint);
    };
    control(Pause,31,playing?0xe769:0xe768);
    control(Next,116,0xe893);

    Str folder=state.root.empty()?tr(L"本地图库",L"Local library"):fs::path(state.root).filename().wstring();
    if (folder.empty()) folder=state.root;
    c.glyph(0xe8b7,left-9,18,34,16,muted);
    int folderW=chinese()?118:150, importW=chinese()?112:148;
    int importX=right-folderW-importW-52;
    c.label(folder,left+30,18,importX-left-42,34,13,muted);
    c.button(ImportMenu,importX,17,importW,36,0xe896,tr(L"导入分组",L"Import groups"));
    c.button(state.albums.size()>1?LibraryMenu:Choose,right-folderW-44,17,folderW,36,0xe8da,
             state.root.empty()?tr(L"选择文件夹",L"Choose folder"):tr(L"切换图库",L"Change folder"));
    c.button(Settings,right-36,17,36,36,0xe713,L"",false,true,true);
    c.box(left,69,bodyW,1,0,cloud);
    auto& files=pools[view];
    const bool isPlaying=playing && album().active==view;
    const int playW=chinese()?126:150;
    const int moreW=view>=First?44:0;
    const int titleW=bodyW-playW-moreW-24;
    c.label(title(view),left,85,titleW,43,29,body,true);
    Str stat=std::to_wstring(files.size())+tr(L" 张图片",files.size()==1?L" picture":L" pictures");
    if (registered.contains(view)) stat+=L"     ·     "+hotkey(view);
    else if (!files.empty()) stat+=state.random?tr(L"    ·    随机播放",L"    ·    Shuffled"):tr(L"    ·    顺序播放",L"    ·    In order");
    c.label(stat,left+1,128,titleW,24,13,muted);
    if (view>=First) c.button(More,right-playW-44,99,36,40,0xe712,L"",false,true,true);
    c.button(isPlaying?Pause:Play,right-playW,99,playW,40,isPlaying?0xe769:0xe768,
        isPlaying?tr(L"暂停播放",L"Pause"):tr(L"播放这组",L"Play group"),true,!files.empty());

    const int gap=14, gridY=171, gridEnd=h-70, gridH=std::max(1,gridEnd-gridY);
    columns=std::max(2,(bodyW+gap)/200);
    int tileW=(bodyW-(columns-1)*gap)/columns, tileH=tileW*5/8;
    rowH=tileH+gap;
    int totalRows=(int(files.size())+columns-1)/columns;
    int extent=totalRows*rowH-gap;
    maxScroll=std::max(0,extent-gridH);
    scroll=std::clamp(scroll,0,maxScroll);
    auto saved=g.Save();
    g.SetClip(RectF(float(left-6),float(gridY-5),float(bodyW+12),float(gridH+10)));
    for (int i=(scroll/rowH)*columns; i<int(files.size()); ++i) {
        int x=left+(i%columns)*(tileW+gap);
        int y=gridY-scroll+(i/columns)*rowH;
        if (y>gridEnd) break;
        if (y+tileH<=gridY) continue;
        auto& name=files[i];
        Target t{Zone::Tile,i};
        bool selected=selection.contains(name);
        bool hovered=hover==t;
        c.box(x,y,tileW,tileH,11,0xe0e8e1);
        auto it=cache.find(name);
        if (it!=cache.end() && !it->second.data.empty()) {
            c.picture(it->second,x,y,tileW,tileH);
        } else {
            if (it==cache.end() && hwnd && !pending.contains(name)) {
                loader.start(hwnd);
                pending.insert(name);
                loader.request(fs::path(state.root)/name,name,generation);
            }
            c.glyph(0xeb9f,x+tileW/2-18,y+tileH/2-25,36,22,0x88a899);
            if (it!=cache.end()) c.label(name,x+10,y+tileH/2+11,tileW-20,21,12,muted,false,center);
        }
        if (selected || hovered || focus==i) {
            c.box(x-2,y-2,tileW+4,tileH+4,13,0,selected?pine:0x84b59b,selected?3:2);
            c.dot(x+20,y+20,12,snow);
            if (selected) {
                c.dot(x+20,y+20,10,pine);
                c.glyph(0xe73e,x+10,y+10,20,12,snow);
            }
        }
        if (hovered) {
            SolidBrush shade(Color(180,10,37,30));
            GraphicsPath bar;
            rounded(bar,float(x+7),float(y+tileH-32),float(tileW-14),25,7);
            g.FillPath(&shade,&bar);
            c.label(name,x+13,y+tileH-32,tileW-26,25,11,snow,false,center);
        }
        int y1=std::max(y,gridY),y2=std::min(y+tileH,gridEnd);
        c.hit(t,x,y1,tileW,y2-y1);
    }
    g.Restore(saved);
    if (maxScroll>0) {
        int bar=std::max(24,int(double(gridH)*gridH/extent));
        int y=gridY+int(double(scroll)*(gridH-bar)/maxScroll);
        c.box(w-14,y,5,bar,2,0xb8ccc0);
    }
    if (files.empty()) {
        int cy=gridY+gridH/2;
        bool first=state.root.empty() || !available;
        c.box(left,gridY,bodyW,gridH,16,0xedf2eb);
        c.box(left+bodyW/2-29,cy-95,58,58,16,0xd9e8dc);
        c.glyph(first?0xe8b7:0xeb9f,left+bodyW/2-29,cy-95,58,25,pine);
        Str headline=state.root.empty()?tr(L"从一个图片文件夹开始",L"Start with a folder"):
            !available?tr(L"图库暂时不可用",L"Folder unavailable"):
            view==Inbox?tr(L"所有图片都已分组",L"Everything is grouped"):
            view==All?tr(L"还没有图片",L"No supported pictures"):
            tr(L"给这个分组添加图片",L"Add pictures to this group");
        c.label(headline,left+5,cy-25,bodyW-10,36,22,dark,true,center);
        Str sub=(first||view==All)?tr(L"已有分类？用「导入分组」读取子文件夹或 CSV 清单。",
            L"Already organized? Import groups from folders or a CSV list."):
            view==Inbox?tr(L"新添加的图片会出现在这里。",L"New pictures will appear here."):
            tr(L"在「全部图片」中选择图片，再点击「加入分组」。",
               L"Select pictures in All pictures, then choose Add to group.");
        c.label(sub,left+5,cy+18,bodyW-10,28,14,muted,false,center);
        if (first || view==All)
            c.button(Choose,left+bodyW/2-83,cy+62,166,41,0xe8da,tr(L"选择图片文件夹",L"Choose folder"),true);
        else {
            c.button(Show,left+bodyW/2-83,cy+62,166,41,0xe8a7,tr(L"浏览全部图片",L"All pictures"),true);
            hits.back().action={Zone::Group,All};
        }
    }
    c.box(railW,h-55,w-railW,56,0,snow);
    c.box(railW,h-56,w-railW,1,0,cloud);
    if (selection.empty()) {
        Str tip=state.root.empty()?tr(L"原图留在原处    ·    无需登录",L"Originals stay in place    ·    No account needed"):
            tr(L"点击图片可多选     ·     Shift 连选     ·     Ctrl+A 全选",L"Click to select    ·    Shift for a range    ·    Ctrl+A for all");
        c.label(message.empty()?tip:message,left,h-55,bodyW-96,55,13,message.empty()?muted:pine,!message.empty());
        if (!files.empty()) c.button(AllSelect,right-86,h-45,86,34,0,tr(L"全选",L"Select all"),false,true,true);
    } else {
        int addW=chinese()?122:150;
        bool remove=view>=First;
        Str chosen=chinese()?L"已选 "+std::to_wstring(selection.size())+L" 张":
                              std::to_wstring(selection.size())+L" selected";
        c.label(chosen,left,h-55,130,55,14,dark,true);
        c.button(Clear,left+100,h-45,84,34,0,tr(L"取消选择",L"Clear"),false,true,true);
        if (remove) c.button(Unassign,right-addW-124,h-46,112,36,0xe738,tr(L"移出分组",L"Remove"));
        c.button(Assign,right-addW,h-46,addW,36,0xe710,tr(L"加入分组",L"Add to group"),true);
    }
    Graphics screen(dest);
    screen.DrawImage(&buffer,0,0,pixelW,pixelH);
}
} // namespace st
