#pragma once
#include "core.hpp"
#include <cstdlib>
#include <ctime>
#include <sstream>
#include <locale>
#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace pulse {
struct Archive {
    using Callback=int(*)(void*,int,char**,char**);
    using Open=int(*)(const char*,void**);
    using Exec=int(*)(void*,const char*,Callback,void*,char**);
    using Close=int(*)(void*);
#ifdef _WIN32
    HMODULE lib=LoadLibraryExW(L"winsqlite3.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
    auto symbol(const char* name) { return GetProcAddress(lib,name); }
#else
    void* lib=dlopen("libsqlite3.so.0",RTLD_NOW);
    auto symbol(const char* name) { return dlsym(lib,name); }
#endif
    void* db=nullptr;
    Exec exec{};
    Close closeDb{};
    bool ready=false;
    Archive()=default;
    Archive(const Archive&)=delete;
    Archive& operator=(const Archive&)=delete;
    ~Archive() {
        if (db) closeDb(db);
#ifdef _WIN32
        if (lib) FreeLibrary(lib);
#else
        if (lib) dlclose(lib);
#endif
    }
    bool run(const std::string& sql,Callback callback=nullptr,void* context=nullptr) {
        return db && exec(db,sql.c_str(),callback,context,nullptr)==0;
    }
    bool open(const std::string& file) {
        if (!lib || db) return false;
        auto connect=reinterpret_cast<Open>(symbol("sqlite3_open"));
        exec=reinterpret_cast<Exec>(symbol("sqlite3_exec"));
        closeDb=reinterpret_cast<Close>(symbol("sqlite3_close"));
        if (!connect || !exec || !closeDb || connect(file.c_str(),&db)) return false;
        return ready=run("PRAGMA busy_timeout=150; CREATE TABLE IF NOT EXISTS samples("
                         "t INTEGER PRIMARY KEY,cpu REAL,ram REAL,gpu REAL,disk REAL,net REAL);");
    }
    bool prune(long long now) {
        return ready && run("DELETE FROM samples WHERE t<"+std::to_string(now-604800));
    }
    bool clear() { return ready && run("DELETE FROM samples"); }
    bool record(long long now,const Sample& sample) {
        std::ostringstream sql;
        sql.imbue(std::locale::classic());
        sql<<"INSERT OR REPLACE INTO samples VALUES("<<now;
        for (double v:sample.value) {
            sql<<',';
            if (v>=0) sql<<v;
            else sql<<"NULL";
        }
        sql<<')';
        return ready && run(sql.str()) && prune(now);
    }
    // Populate a fixed time axis, including empty periods when the app was closed.
    bool load(long long now,int hours,History& out) {
        if (!ready || (hours!=1 && hours!=24 && hours!=168)) return false;
        int step=hours==1?30:hours==24?300:1800;
        int count=hours*3600/step;
        long long first=now/step-count+1;
        History result;
        for (int i=0;i<count;i++) {
            std::time_t t=(first+i)*step;
            std::tm* utc=std::gmtime(&t);
            if (!utc) return false;
            char stamp[32];
            std::strftime(stamp,sizeof(stamp),"%Y-%m-%dT%H:%M:%SZ",utc);
            result.append({stamp});
        }
        std::ostringstream sql;
        sql<<"SELECT t/"<<step<<"-"<<first<<",avg(cpu),avg(ram),avg(gpu),avg(disk),avg(net)"
           <<" FROM samples WHERE t BETWEEN "<<first*step<<" AND "<<now<<" GROUP BY 1 ORDER BY 1";
        if (!run(sql.str(),[](void* ptr,int n,char** values,char**)->int {
            auto& rows=static_cast<History*>(ptr)->rows;
            auto i=std::strtoul(values[0],nullptr,10);
            if (i>=rows.size() || n!=6) return 1;
            for (int j=0;j<5;j++)
                if (values[j+1]) rows[i].value[j]=std::strtod(values[j+1],nullptr);
            return 0;
        },&result)) return false;
        out=std::move(result);
        return true;
    }
};
struct Alarm {
    int consecutive=0;
    bool active=false;
    bool push(bool highUsage) {
        if (!highUsage) { consecutive=0; active=false; return false; }
        if (active || ++consecutive<3) return false;
        return active=true;
    }
};
}
