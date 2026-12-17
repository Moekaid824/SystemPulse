#include "monitor.hpp"
#include "actions.hpp"
#include "preferences.hpp"
#include <commdlg.h>
#include <thread>
#include <fstream>
#include <filesystem>
#include <memory>
#include <cwctype>
#include <windowsx.h>

namespace {
using namespace pulse;
using std::wstring;
using std::to_wstring;
Preferences prefs;
Archive storage;
History archiveView;
Alarm alarmState;
bool storageOk=false;
long long lastSaved=0;
COLORREF bg,panel,edge,ink,muted,mint,warning,shade;
void theme() {
    if (prefs.light) {
        bg=RGB(237,235,229); panel=RGB(253,252,248); edge=RGB(224,226,218);
        ink=RGB(36,40,38); muted=RGB(82,89,86); mint=RGB(13,97,86);
        warning=RGB(157,59,32); shade=RGB(222,236,230);
    } else {
        bg=RGB(26,28,30); panel=RGB(35,38,40); edge=RGB(54,59,61);
        ink=RGB(242,239,230); muted=RGB(185,189,186); mint=RGB(136,206,186);
        warning=RGB(245,171,120); shade=RGB(42,63,59);
    }
}
wstring rangeName() { return prefs.hours==1?L"1 hour":prefs.hours==24?L"24 hours":L"7 days"; }
void reloadArchive() {
    if (!storage.ready || !storage.load(std::time(nullptr),prefs.hours,archiveView)) {
        archiveView.rows.clear();
        storageOk=false;
    }
}
void cycleRange() {
    prefs.hours=prefs.hours==1?24:prefs.hours==24?168:1;
    reloadArchive();
}
const wstring labels[]={L"CPU",L"Memory",L"GPU",L"Disk",L"Network"};
const wstring details[]={L"Processor usage",L"Physical memory in use",L"Busiest GPU engine",
                         L"Disk reads + writes",L"Network sent + received"};
History history;
Frame latest;
int selected=0, span=60, threshold=90, offset=0, visible=1, sortColumn=4;
bool paused=false, descending=true;
wstring filter;
int page=0,hoverX=-1,hoverY=-1;
HWND searchBox;
HFONT searchFont;
HBRUSH searchBrush;
WNDPROC originalEdit;
int dpi=96;
int device(int v) { return MulDiv(v,dpi,96); }
int logical(int v) { return MulDiv(v,96,dpi); }
std::vector<Process> displayed;
Process picked{};
bool inspecting=false;
wstring imagePath;
int tableTop() { return page==2?(inspecting?225:100):448; }
std::array<int,6> columns(int w) {
    return {44,w*34/100,w*45/100,w*56/100,w*70/100,w-46};
}
bool sameProcess(const Process& p) {
    return picked.time.created && p.id==picked.id && p.time.created==picked.time.created;
}
void inspect(const Process& item) {
    picked=item;
    inspecting=true;
    page=2;
    imagePath=L"Executable path unavailable";
    if (!item.time.created) return;
    HANDLE handle=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,item.id);
    if (!handle) return;
    FILETIME start{},end{},kernel{},user{};
    wchar_t path[32768];
    DWORD length=32768;
    if (GetProcessTimes(handle,&start,&end,&kernel,&user) &&
        ((Tick(start.dwHighDateTime)<<32)|start.dwLowDateTime)==item.time.created &&
        QueryFullProcessImageNameW(handle,0,path,&length)) imagePath.assign(path,length);
    CloseHandle(handle);
}
void arrange(HWND window) {
    if (!searchBox) return;
    RECT rect{};
    GetClientRect(window,&rect);
    MoveWindow(searchBox,device(355),device(tableTop()+16),
               device(std::min(380,logical(rect.right)-555)),device(25),TRUE);
    ShowWindow(searchBox,(page!=0 && page!=2)?SW_HIDE:SW_SHOWNA);
    InvalidateRect(window,nullptr,FALSE);
}
LRESULT CALLBACK editProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp) {
    if (msg==WM_KEYDOWN && wp==VK_ESCAPE) {
        SetWindowTextW(hwnd,L"");
        SetFocus(GetParent(hwnd));
        return 0;
    }
    if (msg==WM_CHAR && wp==27) return 0;
    if (msg==WM_MOUSEWHEEL || (msg==WM_KEYDOWN && (wp==VK_NEXT || wp==VK_PRIOR)))
        return SendMessageW(GetParent(hwnd),msg,wp,lp);
    return CallWindowProcW(originalEdit,hwnd,msg,wp,lp);
}
HANDLE stopEvent;
std::thread worker;

wstring number(double n) {
    if (n<0) return L"\u2014";
    wchar_t b[64];
    swprintf(b,64,L"%.1f",n);
    return b;
}
wstring reading(double value,int metric) {
    return value<0?L"\u2014":number(value)+(metric<3?L"%":L" MiB/s");
}
void box(HDC dc,int x,int y,int w,int h,COLORREF color,int radius=2) {
    auto brush=CreateSolidBrush(color);
    auto old=SelectObject(dc,brush);
    auto pen=SelectObject(dc,GetStockObject(NULL_PEN));
    RoundRect(dc,x,y,x+w,y+h,radius,radius);
    SelectObject(dc,pen);
    SelectObject(dc,old);
    DeleteObject(brush);
}
void label(HDC dc,wstring str,int x,int y,int w,int px,COLORREF color=ink,
           int weight=400,UINT align=DT_LEFT) {
    auto font=CreateFontW(-(px+1),0,0,0,weight,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Times New Roman");
    auto old=SelectObject(dc,font);
    RECT r{x,y,x+w,y+px+8};
    SetTextColor(dc,color);
    DrawTextW(dc,str.c_str(),-1,&r,DT_SINGLELINE|DT_NOPREFIX|DT_END_ELLIPSIS|align);
    SelectObject(dc,old);
    DeleteObject(font);
}
void graph(HDC dc,int x,int y,int w,int h,int metric,int count,bool large,const History& source) {
    int n=int(source.rows.size()), start=std::max(0,n-count);
    int intervals=chartIntervals(n,count);
    double peak=metric<3 ? 100 : 1;
    for (int i=start;i<n;i++) peak=std::max(peak,source.rows[i].value[metric]);
    if (large) {
        for (int j=0;j<=4;j++) {
            int top=y+h*j/4;
            box(dc,x,top,w,2,edge,0);
            label(dc,number(peak*(4-j)/4),x+w+6,top-9,59,13,muted,400,DT_RIGHT);
        }
    }
    if (large) {
        // Close each contiguous segment independently to preserve gaps.
        auto brush=CreateSolidBrush(shade);
        auto lastBrush=SelectObject(dc,brush);
        auto lastPen=SelectObject(dc,GetStockObject(NULL_PEN));
        std::vector<POINT> points;
        for (int i=start;i<=n;i++) {
            double v=i==n?-1:source.rows[i].value[metric];
            if (v>=0) points.push_back({x+w-(n-1-i)*w/intervals,y+h-int(v*h/peak)});
            else {
                if (points.size()>1) {
                    points.push_back({points.back().x,y+h});
                    points.push_back({points.front().x,y+h});
                    Polygon(dc,points.data(),int(points.size()));
                }
                points.clear();
            }
        }
        SelectObject(dc,lastPen);
        SelectObject(dc,lastBrush);
        DeleteObject(brush);
    }
    auto pen=CreatePen(PS_SOLID,large?3:2,mint);
    auto old=SelectObject(dc,pen);
    bool line=false;
    for (int i=start;i<n;i++) {
        double v=source.rows[i].value[metric];
        if (v<0) { line=false; continue; }
        int left=x+w-(n-1-i)*w/intervals,top=y+h-int(v*h/peak);
        if (line) LineTo(dc,left,top);
        else MoveToEx(dc,left,top,nullptr);
        line=true;
        if (i==n-1 || (large && source.rows[i+1].value[metric]<0)) box(dc,left-3,top-3,7,7,mint,7);
    }
    SelectObject(dc,old);
    DeleteObject(pen);
}
wstring lower(wstring s) {
    for (auto& c:s) c=wchar_t(std::towlower(c));
    return s;
}
void table(HDC dc,int w,int h) {
    std::vector<Process> tasks;
    auto search=lower(filter);
    for (auto& p:latest.tasks)
        if (lower(p.name).find(search)!=wstring::npos || to_wstring(p.id).find(search)!=wstring::npos)
            tasks.push_back(p);
    std::sort(tasks.begin(),tasks.end(),[](const Process& a,const Process& b) {
        auto less=[](const Process& x,const Process& y) {
            if (sortColumn==0 && x.name!=y.name) return x.name<y.name;
            if (sortColumn==2 && x.cpu!=y.cpu) return x.cpu<y.cpu;
            if (sortColumn==3 && x.threads!=y.threads) return x.threads<y.threads;
            if (sortColumn==4 && x.bytes!=y.bytes) return x.bytes<y.bytes;
            return x.id<y.id;
        };
        if (sortColumn==2 && (a.cpu<0)!=(b.cpu<0)) return a.cpu>=0;
        if (sortColumn==4 && (!a.bytes)!=(!b.bytes)) return a.bytes!=0;
        return descending ? less(b,a) : less(a,b);
    });
    SIZE_T largest=1;
    for (const auto& p:tasks) largest=std::max(largest,p.bytes);
    int size=int(tasks.size());
    visible=std::max(1,(h-558)/30);
    offset=std::clamp(offset,0,std::max(0,size-visible));
    box(dc,24,448,w-48,h-471,panel);
    label(dc,L"Processes   "+to_wstring(size),44,462,225,20,ink,600);
    int field=std::min(380,w-555);
    box(dc,246,457,field+122,38,edge);
    label(dc,L"Search",260,465,88,17,mint,600);
    if (size) label(dc,to_wstring(offset+1)+L" - "+to_wstring(std::min(offset+visible,size))
                   +L" of "+to_wstring(size),w-180,467,135,14,muted,400,DT_RIGHT);
    const wstring heads[]={L"Name",L"PID",L"CPU",L"Threads",L"Working set"};
    auto cols=columns(w);
    for (int j=0;j<5;j++)
        label(dc,heads[j]+(sortColumn==j?(descending?L"  \u2193":L"  \u2191"):L""),
              cols[j],502,cols[j+1]-cols[j],15,sortColumn==j?mint:muted,600,j==4?DT_RIGHT:DT_LEFT);
    box(dc,44,525,w-88,2,edge,0);
    displayed.clear();
    for (int j=0;j<visible && j+offset<size;j++) {
        auto& p=tasks[j+offset];
        int top=531+j*30;
        displayed.push_back(p);
        if (page==2 && inspecting && sameProcess(p)) box(dc,36,top-3,w-72,29,shade,4);
        else if (j%2) box(dc,36,top-3,w-72,29,bg,4);
        int barWidth=cols[5]-cols[4]-125;
        if (p.bytes && barWidth>0) {
            box(dc,cols[4],top+7,barWidth,7,edge,6);
            box(dc,cols[4],top+7,std::max(2,int(double(p.bytes)/largest*barWidth)),7,mint,6);
        }
        label(dc,p.name,44,top,cols[1]-60,16);
        label(dc,to_wstring(p.id),cols[1],top,120,16,muted);
        label(dc,p.cpu<0?L"\u2014":number(p.cpu)+L"%",cols[2],top,cols[3]-cols[2],16,p.cpu>0?mint:muted);
        label(dc,to_wstring(p.threads),cols[3],top,cols[4]-cols[3],16);
        label(dc,p.bytes?number(p.bytes/1048576.0)+L" MiB":L"\u2014",
              cols[4],top,cols[5]-cols[4],16,ink,500,DT_RIGHT);
    }
    if (!size) label(dc,latest.sample.time.empty()?L"Collecting data...":L"No matching processes",44,531,400,16,muted);
}
void draw(HDC dc,int w,int h) {
    SetBkMode(dc,TRANSPARENT);
    box(dc,0,0,w+1,h+1,bg,0);
    label(dc,L"SystemPulse",24,14,174,26,ink,700);
    label(dc,latest.hardware,205,22,w-425,15,muted);
    SYSTEMTIME local{};
    GetLocalTime(&local);
    wchar_t clock[24];
    swprintf(clock,24,L"%02d:%02d:%02d",local.wHour,local.wMinute,local.wSecond);
    label(dc,paused?L"Paused":alarmState.active?L"High CPU or RAM":clock,w-218,19,192,18,
          alarmState.active?warning:muted,500,DT_RIGHT);
    box(dc,24,55,w-48,2,edge);
    const wstring pages[]={L"Overview",L"Performance",L"Processes",L"History",L"Settings"};
    for (int i=0;i<5;i++) {
        label(dc,pages[i],24+i*108,65,106,17,i==page?mint:muted,i==page?700:400,DT_CENTER);
        if (i==page) box(dc,26+i*108,92,102,3,mint);
    }
    auto action=[&](int x,int width,wstring title) {
        label(dc,title,x,66,width,16,ink,500,DT_CENTER);
    };
    if (page==3) action(w-318,102,rangeName());
    else if (page<=1) action(w-318,102,span==60?L"1 minute":span==300?L"5 minutes":L"15 minutes");
    action(w-214,82,paused?L"Resume":L"Pause");
    box(dc,w-134,64,2,22,edge);
    action(w-128,105,L"Export CSV");
    if (page==4) {
        box(dc,24,107,w-48,h-131,panel);
        label(dc,L"Preferences",46,126,320,24,ink,600);
        label(dc,prefs.saved?L"Changes save automatically":L"Settings could not be saved",w-386,132,336,16,muted,400,DT_RIGHT);
        const wstring names[]={L"Appearance",L"Keep window on top",L"CPU or memory alert",L"Play a sound after three high readings",
            L"Save local history every 30 seconds",L"History range",L"Delete saved readings"};
        const wstring options[]={prefs.light?L"Paper":L"Graphite",prefs.top?L"On":L"Off",
            threshold?to_wstring(threshold)+L"%":L"Off",prefs.sound?L"On":L"Off",
            prefs.recording?L"On":L"Off",rangeName(),L"Clear history..."};
        for (int j=0;j<7;j++) {
            int y=172+j*51;
            box(dc,46,y,w-92,2,edge);
            label(dc,names[j],48,y+13,w-355,18);
            box(dc,w-248,y+8,198,35,edge,5);
            label(dc,options[j],w-246,y+14,194,17,j==6?warning:mint,600,DT_CENTER);
        }
        label(dc,storageOk?L"History stays on this PC for seven days. Process names and paths are excluded.":
              L"History is unavailable. Check storage access in Local AppData.",48,552,w-96,16,storageOk?muted:warning);
        label(dc,L"SystemPulse 1.0.0     /     Windows x64",48,h-58,w-96,15,muted);
        return;
    }
    if (page==2) {
        if (inspecting) {
            auto current=std::find_if(latest.tasks.begin(),latest.tasks.end(),sameProcess);
            const bool found=current!=latest.tasks.end();
            const Process& p=found?*current:picked;
            box(dc,24,100,w-48,113,panel);
            label(dc,p.name+L"   /   PID "+to_wstring(p.id),44,111,w-586,20,mint,600);
            label(dc,!found?L"Snapshot only":paused?L"Paused":L"Tracking",w-550,114,120,16,muted,500,DT_RIGHT);
            if (found) {
                box(dc,w-418,109,119,30,edge);
                label(dc,L"Show file",w-418,113,119,16,ink,500,DT_CENTER);
                box(dc,w-290,109,138,30,edge);
                label(dc,L"Close window...",w-290,113,138,16,ink,500,DT_CENTER);
            }
            box(dc,w-142,109,98,30,edge);
            label(dc,L"Dismiss",w-142,113,98,16,ink,600,DT_CENTER);
            wstring cpu=p.cpu<0?L"\u2014":number(p.cpu)+L"%";
            wstring ram=p.bytes?number(p.bytes/1048576.0)+L" MiB":L"\u2014";
            label(dc,L"CPU   "+cpu+L"       Memory   "+ram+L"       Threads   "+to_wstring(p.threads)
                  +L"       Parent PID   "+to_wstring(p.parent)+L"       CPU time   "+
                  (p.time.created?number(p.time.work/1e7)+L" s":L"\u2014"),44,146,w-88,17);
            label(dc,imagePath,44,179,w-88,16,muted);
        }
        int saved=SaveDC(dc);
        OffsetViewportOrgEx(dc,0,device(tableTop()-448),nullptr);
        table(dc,w,h+448-tableTop());
        RestoreDC(dc,saved);
        return;
    }
    bool past=page==3;
    const auto& source=past?archiveView:history;
    int count=past?int(source.rows.size()):span;
    int bottom=page==0?434:h-26;
    int row=(bottom-121)/5;
    box(dc,24,106,w-48,bottom-106,panel);
    box(dc,261,120,2,bottom-134,edge);
    for (int j=0;j<5;j++) {
        int y=114+j*row;
        if (j==selected) {
            box(dc,32,y,221,row-1,edge);
            box(dc,32,y,4,row-1,mint);
        }
        double value=past?stats(source,j,count).mean():latest.sample.value[j];
        label(dc,labels[j],45,y+row/2-23,119,17,j==selected?mint:ink,600);
        label(dc,reading(value,j),45,y+row/2,119,16,muted);
        graph(dc,167,y+row/2-15,74,30,j,past?count:60,false,source);
    }
    label(dc,details[selected],285,124,w-540,23,ink,600);
    auto summary=stats(source,selected,count);
    label(dc,past?L"Mean   "+reading(summary.mean(),selected):reading(latest.sample.value[selected],selected),
          w-270,123,220,23,mint,600,DT_RIGHT);
    int floorY=bottom-(page==0?78:130);
    graph(dc,286,177,w-402,floorY-177,selected,count,true,source);
    int shown=std::min(count,int(source.rows.size()));
    if (shown && hoverX>=286 && hoverX<=w-116 && hoverY>=177 && hoverY<=floorY) {
        int index=MulDiv(hoverX-286,shown-1,w-402);
        int x=shown==1?w-116:286+MulDiv(index,w-402,shown-1);
        const auto& sample=source.rows[source.rows.size()-shown+index];
        wstring stamp(sample.time.begin(),sample.time.end());
        if (stamp.size()>=19) stamp=stamp.substr(5,5)+L"  "+stamp.substr(11,8)+L" UTC";
        box(dc,x,177,2,floorY-177,muted);
        int tip=std::min(w-392,x+8);
        box(dc,tip,hoverY<235?floorY-40:182,275,35,ink,4);
        label(dc,stamp+L"     "+reading(sample.value[selected],selected),tip+6,hoverY<235?floorY-32:190,263,15,bg,500,DT_CENTER);
    }
    if (!summary.count)
        label(dc,past?(storageOk?L"No stored readings in this range":L"Local history unavailable"):
              (history.rows.empty()?L"Waiting for readings...":L"Counter unavailable"),
              290,185+(floorY-177)/2,w-415,17,muted,500,DT_CENTER);
    wstring left=past?(prefs.hours==1?L"30-second intervals":prefs.hours==24?L"5-minute averages":L"30-minute averages"):
        to_wstring(std::min(count,int(source.rows.size())))+L" samples";
    if (past && !source.rows.empty()) {
        const auto& date=source.rows.front().time;
        left+=L"   /   "+wstring(date.begin()+5,date.begin()+10)+L"  "+wstring(date.begin()+11,date.begin()+16)+L" UTC";
    }
    label(dc,left,286,floorY+10,w-528,15,muted);
    label(dc,past?rangeName():paused?L"Paused":L"Latest",w-225,floorY+10,114,15,muted,400,DT_RIGHT);
    int gap=(w-337)/3;
    const wstring captions[]={L"Low",L"Average",L"Peak"};
    double values[]={summary.count?summary.low:-1,summary.mean(),summary.count?summary.peak:-1};
    for (int j=0;j<3;j++) {
        int x=286+gap*j;
        if (page==0) label(dc,captions[j]+L"   "+reading(values[j],selected),x,bottom-36,gap,16,ink);
        else {
            label(dc,captions[j],x,bottom-81,gap,16,muted);
            label(dc,reading(values[j],selected),x,bottom-55,gap,23,ink,600);
        }
    }
    if (page==0) table(dc,w,h);
}

void save(HWND hwnd) {
    const bool past=page==3;
    History report;
    if (past) {
        for (auto& row:archiveView.rows)
            if (std::any_of(row.value.begin(),row.value.end(),[](double v){return v>=0;})) report.append(row);
    } else report=history;
    if (report.rows.empty()) {
        MessageBoxW(hwnd,L"Wait for a reading before exporting.",L"SystemPulse",MB_OK);
        return;
    }
    wchar_t path[MAX_PATH]=L"SystemPulse.csv";
    if (past) wcscpy(path,L"SystemPulse-history.csv");
    OPENFILENAMEW dialog{};
    dialog.lStructSize=sizeof(dialog);
    dialog.hwndOwner=hwnd;
    dialog.lpstrFilter=L"CSV files\0*.csv\0";
    dialog.lpstrFile=path;
    dialog.nMaxFile=MAX_PATH;
    dialog.lpstrDefExt=L"csv";
    dialog.Flags=OFN_OVERWRITEPROMPT|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
    if (GetSaveFileNameW(&dialog)) {
        std::ofstream out(std::filesystem::path(path),std::ios::binary);
        report.csv(out);
        out.close();
        if (!out) MessageBoxW(hwnd,L"Could not save the report.",L"SystemPulse",MB_ICONERROR);
    }
}
LRESULT CALLBACK handle(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp) {
    RECT r{};
    GetClientRect(hwnd,&r);
    int w=logical(r.right),h=logical(r.bottom);
    switch (msg) {
    case WM_MOUSEMOVE: {
        if (page==2 || page==4) return 0;
        int x=logical(GET_X_LPARAM(lp)),y=logical(GET_Y_LPARAM(lp));
        if (hoverX<0) {
            TRACKMOUSEEVENT track{sizeof(TRACKMOUSEEVENT),TME_LEAVE,hwnd,0};
            TrackMouseEvent(&track);
        }
        bool redraw=(hoverY>=177 || y>=177) && (x!=hoverX || y!=hoverY);
        hoverX=x; hoverY=y;
        if (!redraw) return 0;
        break;
    }
    case WM_MOUSELEAVE: hoverX=hoverY=-1; break;
    case WM_SIZE: arrange(hwnd); return 0;
    case WM_CTLCOLOREDIT:
        SetTextColor(reinterpret_cast<HDC>(wp),ink);
        SetBkColor(reinterpret_cast<HDC>(wp),edge);
        return reinterpret_cast<LRESULT>(searchBrush);
    case WM_COMMAND:
        if (HIWORD(wp)==EN_CHANGE && reinterpret_cast<HWND>(lp)==searchBox) {
            wchar_t term[81]{};
            GetWindowTextW(searchBox,term,81);
            filter=term;
            offset=0;
        }
        break;
    case WM_GETMINMAXINFO:
        reinterpret_cast<MINMAXINFO*>(lp)->ptMinTrackSize={device(920),device(670)};
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC front=BeginPaint(hwnd,&ps);
        if (w && h) {
            HDC dc=CreateCompatibleDC(front);
            auto buffer=CreateCompatibleBitmap(front,r.right,r.bottom);
            auto old=SelectObject(dc,buffer);
            SetMapMode(dc,MM_ANISOTROPIC);
            SetWindowExtEx(dc,96,96,nullptr);
            SetViewportExtEx(dc,dpi,dpi,nullptr);
            draw(dc,w,h);
            SetMapMode(dc,MM_TEXT);
            BitBlt(front,0,0,r.right,r.bottom,dc,0,0,SRCCOPY);
            SelectObject(dc,old);
            DeleteObject(buffer);
            DeleteDC(dc);
        }
        EndPaint(hwnd,&ps);
        return 0;
    }
    case update: {
        std::unique_ptr<Frame> frame(reinterpret_cast<Frame*>(lp));
        if (!paused) {
            latest=std::move(*frame);
            if (inspecting) {
                auto it=std::find_if(latest.tasks.begin(),latest.tasks.end(),sameProcess);
                if (it!=latest.tasks.end()) picked=*it;
            }
            history.append(latest.sample);
            if (alarmState.push(high(latest.sample,threshold))) {
                if (prefs.sound) MessageBeep(MB_ICONEXCLAMATION);
                if (GetForegroundWindow()!=hwnd) {
                    FLASHWINFO flash{sizeof(FLASHWINFO),hwnd,FLASHW_TRAY,3,0};
                    FlashWindowEx(&flash);
                }
            }
            long long now=std::time(nullptr);
            if (now<lastSaved || now-lastSaved>=30) {
                if (prefs.recording) storageOk=storage.record(now,latest.sample);
                if (page==3) reloadArchive();
                lastSaved=now;
            }
        }
        break;
    }
    case WM_LBUTTONDOWN: {
        SetFocus(hwnd);
        int x=logical(GET_X_LPARAM(lp)),y=logical(GET_Y_LPARAM(lp));
        if (y>=62 && y<=94 && x>=24 && x<564) {
            hoverX=hoverY=-1;
            page=(x-24)/108;
            if (page==3) reloadArchive();
            arrange(hwnd);
            return 0;
        }
        if (page==2 && inspecting && y>=109 && y<139 && x>=w-418 && x<w-152 &&
            std::any_of(latest.tasks.begin(),latest.tasks.end(),sameProcess)) {
            Process copy=picked;
            if (x>=w-290) requestClose(hwnd,copy);
            else if (x<w-299) {
                auto param=L"/select,\""+imagePath+L"\"";
                wchar_t root[MAX_PATH]{};
                GetWindowsDirectoryW(root,MAX_PATH);
                auto explorer=wstring(root)+L"\\explorer.exe";
                if (imagePath==L"Executable path unavailable" ||
                    reinterpret_cast<INT_PTR>(ShellExecuteW(hwnd,L"open",explorer.c_str(),param.c_str(),nullptr,SW_SHOWNORMAL))<=32)
                    MessageBoxW(hwnd,L"File location unavailable.",L"SystemPulse",MB_ICONINFORMATION);
            }
            return 0;
        }
        if (page==2 && inspecting && x>=w-142 && x<w-44 && y>=109 && y<139) {
            inspecting=false;
            arrange(hwnd);
            return 0;
        }
        if ((page==0 || page==2) && x>=36 && x<w-36 && y>=tableTop()+80) {
            int index=(y-tableTop()-80)/30;
            if (index<int(displayed.size())) {
                inspect(displayed[index]);
                arrange(hwnd);
                return 0;
            }
        }
        if ((page==0 || page==2) && y>=tableTop()+9 && y<tableTop()+47 && x>=246 && x<355)
            SetFocus(searchBox);
        if (y>=62 && y<=94) {
            if (x>=w-128 && x<w-23) save(hwnd);
            else if (x>=w-214 && x<w-134) paused=!paused;
            else if (x>=w-318 && x<w-216) {
                if (page==3) cycleRange();
                else if (page<=1) span=span==60?300:span==300?900:60;
                prefs.persist(threshold,span,selected);
            }
        }
        if (page==4 && x>=w-248 && x<w-50 && y>=172 && y<529) {
            switch ((y-172)/51) {
            case 0:
                prefs.light=!prefs.light;
                theme();
                DeleteObject(searchBrush);
                searchBrush=CreateSolidBrush(edge);
                break;
            case 1:
                prefs.top=!prefs.top;
                SetWindowPos(hwnd,prefs.top?HWND_TOPMOST:HWND_NOTOPMOST,0,0,0,0,SWP_NOSIZE|SWP_NOMOVE);
                break;
            case 2:
                threshold=threshold==90?95:threshold==95?0:threshold==0?75:90;
                alarmState={};
                break;
            case 3: prefs.sound=!prefs.sound; break;
            case 4: prefs.recording=!prefs.recording; lastSaved=0; break;
            case 5: cycleRange(); break;
            case 6:
                if (MessageBoxW(hwnd,L"Delete all saved readings on this PC? Live session data stays in memory.",
                                L"SystemPulse",MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2)==IDYES) {
                    storageOk=storage.clear();
                    if (!storageOk) MessageBoxW(hwnd,L"Could not clear local history.",L"SystemPulse",MB_ICONERROR);
                    reloadArchive();
                }
                break;
            }
            prefs.persist(threshold,span,selected);
        }
        if ((page<=1 || page==3) && x>=32 && x<254 && y>=114) {
            int row=((page==0?434:h-26)-121)/5;
            if (row>0 && (y-114)/row<5) {
                selected=(y-114)/row;
                prefs.persist(threshold,span,selected);
            }
        }
        if ((page==0 || page==2) && y>=tableTop()+47 && y<=tableTop()+77) {
            auto bounds=columns(w);
            int column=0;
            while (column<4 && x>=bounds[column+1]) ++column;
            descending=column==sortColumn?!descending:column>=2;
            sortColumn=column;
            offset=0;
        }
        break;
    }
    case WM_MOUSEWHEEL: offset-=3*GET_WHEEL_DELTA_WPARAM(wp)/WHEEL_DELTA; break;
    case WM_KEYDOWN:
        if (wp==VK_NEXT) offset+=visible;
        if (wp==VK_PRIOR) offset-=visible;
        if (wp==VK_HOME) offset=0;
        break;
    case WM_CHAR:
        if (page==2 && inspecting && wp==27 && filter.empty()) {
            inspecting=false;
            arrange(hwnd);
        }
        else if ((page==0 || page==2) && wp==27) SetWindowTextW(searchBox,L"");
        else if ((page==0 || page==2) && (wp>=32 || wp==8)) {
            SetFocus(searchBox);
            SendMessageW(searchBox,WM_CHAR,wp,lp);
        }
        break;
    case WM_DESTROY: {
        SetEvent(stopEvent);
        if (worker.joinable()) worker.join();
        MSG pending{};
        while (PeekMessageW(&pending,hwnd,update,update,PM_REMOVE))
            delete reinterpret_cast<Frame*>(pending.lParam);
        CloseHandle(stopEvent);
        PostQuitMessage(0);
        return 0;
    }
    default: return DefWindowProcW(hwnd,msg,wp,lp);
    }
    InvalidateRect(hwnd,nullptr,FALSE);
    return 0;
}
}

int WINAPI WinMain(HINSTANCE instance,HINSTANCE,LPSTR,int show) {
    storageOk=prefs.init(storage);
    threshold=prefs.get(L"threshold",90);
    if (threshold!=0 && threshold!=75 && threshold!=90 && threshold!=95) threshold=90;
    span=prefs.get(L"span",60);
    if (span!=300 && span!=900) span=60;
    selected=std::clamp(prefs.get(L"metric",0),0,4);
    theme();
    SetProcessDPIAware();
    auto screen=GetDC(nullptr);
    dpi=GetDeviceCaps(screen,LOGPIXELSX);
    ReleaseDC(nullptr,screen);
    WNDCLASSW wc{};
    wc.style=CS_HREDRAW|CS_VREDRAW;
    wc.lpfnWndProc=handle;
    wc.hInstance=instance;
    wc.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(101));
    wc.hCursor=LoadCursorW(nullptr,MAKEINTRESOURCEW(32512));
    wc.lpszClassName=L"SystemPulseWindow";
    if (!RegisterClassW(&wc)) return 1;
    stopEvent=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    if (!stopEvent) return 2;
    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
    HWND window=CreateWindowW(wc.lpszClassName,L"SystemPulse  |  1.0.0",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,
        CW_USEDEFAULT,CW_USEDEFAULT,std::min(LONG(device(1160)),work.right-work.left),
        std::min(LONG(device(830)),work.bottom-work.top),nullptr,nullptr,instance,nullptr);
    if (!window) return 3;
    searchBrush=CreateSolidBrush(edge);
    searchFont=CreateFontW(-device(18),0,0,0,400,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Times New Roman");
    searchBox=CreateWindowW(L"EDIT",L"",WS_CHILD|WS_VISIBLE|ES_AUTOHSCROLL,0,0,1,1,window,nullptr,instance,nullptr);
    if (!searchBox) return 4;
    originalEdit=reinterpret_cast<WNDPROC>(SetWindowLongPtrW(searchBox,GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(editProc)));
    SendMessageW(searchBox,WM_SETFONT,reinterpret_cast<WPARAM>(searchFont),TRUE);
    SendMessageW(searchBox,EM_SETLIMITTEXT,80,0);
    arrange(window);
    worker=std::thread(pulse::monitor,window,stopEvent);
    if (prefs.top) SetWindowPos(window,HWND_TOPMOST,0,0,0,0,SWP_NOSIZE|SWP_NOMOVE);
    ShowWindow(window,show);
    MSG msg{};
    while (GetMessageW(&msg,nullptr,0,0)>0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    DeleteObject(searchBrush);
    DeleteObject(searchFont);
    return 0;
}
