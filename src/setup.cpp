#define NOMINMAX
#include <windows.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <string>

static int error(const wchar_t* text) {
    MessageBoxW(nullptr,text,L"SystemPulse Setup",MB_ICONERROR);
    return 1;
}
static bool shortcut(const std::wstring& file,const std::wstring& link) {
    IShellLinkW* shell=nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellLink,nullptr,CLSCTX_INPROC_SERVER,IID_IShellLinkW,
                                reinterpret_cast<void**>(&shell)))) return false;
    IPersistFile* dest=nullptr;
    bool ok=SUCCEEDED(shell->SetPath(file.c_str())) &&
        SUCCEEDED(shell->QueryInterface(IID_IPersistFile,reinterpret_cast<void**>(&dest)));
    if (ok) {
        ok=SUCCEEDED(dest->Save(link.c_str(),TRUE));
        dest->Release();
    }
    shell->Release();
    return ok;
}
int WINAPI WinMain(HINSTANCE instance,HINSTANCE,LPSTR,int) {
    wchar_t local[MAX_PATH]{},menu[MAX_PATH]{};
    if (FAILED(SHGetFolderPathW(nullptr,CSIDL_LOCAL_APPDATA,nullptr,0,local)) ||
        FAILED(SHGetFolderPathW(nullptr,CSIDL_PROGRAMS,nullptr,0,menu)))
        return error(L"Cannot locate your user folders.");
    std::wstring dir=std::wstring(local)+L"\\SystemPulse",file=dir+L"\\SystemPulse.exe";
    std::wstring link=std::wstring(menu)+L"\\SystemPulse.lnk";
    int choice=MessageBoxW(nullptr,L"Install or update SystemPulse 1.0 for your account?\n\nYes   Install and add a Start menu shortcut\nNo    Remove the app and shortcut, keeping your readings and preferences\nCancel    Exit setup",
                           L"SystemPulse Setup",MB_YESNOCANCEL|MB_ICONQUESTION);
    if (choice==IDCANCEL) return 0;
    if (choice==IDNO) {
        if (MessageBoxW(nullptr,L"Remove SystemPulse from this account?",L"SystemPulse Setup",
                        MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)!=IDYES) return 0;
        if (!DeleteFileW(file.c_str()) && GetLastError()!=ERROR_FILE_NOT_FOUND && GetLastError()!=ERROR_PATH_NOT_FOUND)
            return error(L"Close SystemPulse and try again.");
        if (!DeleteFileW(link.c_str()) && GetLastError()!=ERROR_FILE_NOT_FOUND) return error(L"Could not remove the shortcut.");
        MessageBoxW(nullptr,L"SystemPulse removed. Saved readings and preferences were kept.",L"SystemPulse Setup",MB_OK);
        return 0;
    }
    if (choice!=IDYES) return 0;
    HRSRC resource=FindResourceW(instance,MAKEINTRESOURCEW(200),MAKEINTRESOURCEW(10));
    if (!resource) return error(L"Missing installation resource.");
    auto data=LockResource(LoadResource(instance,resource));
    DWORD length=SizeofResource(instance,resource),written=0;
    if (!length || !data) return error(L"Cannot read installation resource.");
    if (!CreateDirectoryW(dir.c_str(),nullptr) && GetLastError()!=ERROR_ALREADY_EXISTS)
        return error(L"Cannot create installation folder.");
    wchar_t temp[MAX_PATH]{};
    if (!GetTempFileNameW(dir.c_str(),L"spl",0,temp)) return error(L"Cannot create temporary file.");
    HANDLE output=CreateFileW(temp,GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    bool ok=output!=INVALID_HANDLE_VALUE && WriteFile(output,data,length,&written,nullptr) && written==length;
    if (output!=INVALID_HANDLE_VALUE) CloseHandle(output);
    if (!ok || !MoveFileExW(temp,file.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(temp);
        return error(L"Installation failed. Close SystemPulse and try again.");
    }
    if (FAILED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED))) return error(L"Cannot initialize shortcuts.");
    ok=shortcut(file,link);
    CoUninitialize();
    if (!ok) return error(L"Installed in Local AppData under SystemPulse, but could not add the shortcut.");
    MessageBoxW(nullptr,L"SystemPulse is ready. Open it from the Start menu.",L"SystemPulse Setup",MB_OK);
    return 0;
}
