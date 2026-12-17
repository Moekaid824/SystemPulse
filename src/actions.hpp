#pragma once
#include <shellapi.h>

namespace pulse {
struct WindowTarget {
    DWORD id;
    HWND window{};
};
inline BOOL CALLBACK visibleWindow(HWND window,LPARAM data) {
    auto& target=*reinterpret_cast<WindowTarget*>(data);
    DWORD id=0;
    GetWindowThreadProcessId(window,&id);
    if (id!=target.id || !IsWindowVisible(window) || GetWindow(window,GW_OWNER)
        || !GetWindowTextLengthW(window)) return TRUE;
    target.window=window;
    return FALSE;
}
inline void requestClose(HWND owner,const Process& p) {
    if (!p.time.created || p.id==GetCurrentProcessId() || !p.id) {
        MessageBoxW(owner,L"This process is unavailable for closing.",L"SystemPulse",MB_ICONINFORMATION);
        return;
    }
    HANDLE proc=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,FALSE,p.id);
    FILETIME start{},end{},kernel{},user{};
    WindowTarget target{p.id};
    if (proc && GetProcessTimes(proc,&start,&end,&kernel,&user)
        && ((Tick(start.dwHighDateTime)<<32)|start.dwLowDateTime)==p.time.created)
        EnumWindows(visibleWindow,reinterpret_cast<LPARAM>(&target));
    if (!target.window) {
        MessageBoxW(owner,L"No accessible application window was found.",L"SystemPulse",MB_ICONINFORMATION);
    } else {
        wchar_t title[256]{};
        GetWindowTextW(target.window,title,256);
        std::wstring question=L"Ask "+p.name+L" to close this window?\n\n"+title+
            L"\n\nSave your changes first. The application may show its own prompt.";
        if (MessageBoxW(owner,question.c_str(),L"SystemPulse",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)==IDYES) {
            DWORD id=0;
            GetWindowThreadProcessId(target.window,&id);
            if (id!=target.id || WaitForSingleObject(proc,0)!=WAIT_TIMEOUT || !PostMessageW(target.window,WM_CLOSE,0,0))
                MessageBoxW(owner,L"Windows could not deliver the close request.",L"SystemPulse",MB_ICONWARNING);
        }
    }
    if (proc) CloseHandle(proc);
}
}
