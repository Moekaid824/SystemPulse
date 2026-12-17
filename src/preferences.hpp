#pragma once
#include "archive.hpp"
#include <filesystem>

namespace pulse {
struct Preferences {
    std::filesystem::path folder;
    bool light=false, sound=false, top=false, recording=true, saved=false;
    int hours=1;
    bool init(Archive& db) {
        wchar_t root[32768]{};
        DWORD length=GetEnvironmentVariableW(L"LOCALAPPDATA",root,32768);
        if (!length || length>=32768) return false;
        folder=std::filesystem::path(root)/L"SystemPulse";
        std::error_code ec;
        std::filesystem::create_directories(folder,ec);
        if (ec) { folder.clear(); return false; }
        saved=true;
        light=get(L"paper",0)!=0;
        sound=get(L"sound",0)!=0;
        top=get(L"top",0)!=0;
        recording=get(L"record",1)!=0;
        hours=get(L"hours",1);
        if (hours!=24 && hours!=168) hours=1;
        return db.open((folder/L"history.sqlite").u8string()) && db.prune(std::time(nullptr));
    }
    int get(const wchar_t* key,int fallback) const {
        if (folder.empty()) return fallback;
        return GetPrivateProfileIntW(L"SystemPulse",key,fallback,(folder/L"settings.ini").c_str());
    }
    void persist(int threshold,int span,int metric) {
        if (folder.empty()) return;
        saved=true;
        auto put=[&](const wchar_t* key,int value) {
            if (!WritePrivateProfileStringW(L"SystemPulse",key,std::to_wstring(value).c_str(),
                                             (folder/L"settings.ini").c_str())) saved=false;
        };
        put(L"paper",light); put(L"sound",sound); put(L"top",top); put(L"record",recording);
        put(L"hours",hours); put(L"threshold",threshold); put(L"span",span); put(L"metric",metric);
    }
};
}
