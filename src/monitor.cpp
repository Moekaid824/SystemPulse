#include "monitor.hpp"
#include <pdh.h>
#include <pdhmsg.h>
#include <tlhelp32.h>
#include <psapi.h>
#include <map>
#include <memory>
#include <cstdio>

namespace pulse {
static Tick ticks(FILETIME t) {
    return (Tick(t.dwHighDateTime)<<32) | t.dwLowDateTime;
}
static Cpu clockTimes() {
    FILETIME i{},k{},u{};
    GetSystemTimes(&i,&k,&u);
    return {ticks(i),ticks(k),ticks(u)};
}

static std::vector<Process> processes(std::map<DWORD,ProcessTime>& previous,unsigned processors) {
    std::map<DWORD,ProcessTime> current;
    std::vector<Process> result;
    HANDLE snap=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
    if (snap==INVALID_HANDLE_VALUE) return result;
    PROCESSENTRY32W e{};
    e.dwSize=sizeof(e);
    if (Process32FirstW(snap,&e)) do {
        PROCESS_MEMORY_COUNTERS info{};
        Process item{e.szExeFile,e.th32ProcessID,0,e.cntThreads,e.th32ParentProcessID};
        HANDLE p=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_READ,FALSE,item.id);
        if (!p && item.id) p=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,item.id);
        if (p) {
            if (GetProcessMemoryInfo(p,&info,sizeof(info))) item.bytes=info.WorkingSetSize;
            FILETIME created{},exitTime{},kernel{},user{};
            if (GetProcessTimes(p,&created,&exitTime,&kernel,&user)) {
                item.time={ticks(created),ticks(kernel)+ticks(user),GetTickCount64()};
                auto prev=previous.find(item.id);
                if (prev!=previous.end()) item.cpu=processCpu(prev->second,item.time,processors);
                current.emplace(item.id,item.time);
            }
            CloseHandle(p);
        }
        result.push_back(std::move(item));
    } while (Process32NextW(snap,&e));
    CloseHandle(snap);
    previous.swap(current);
    return result;
}

// GPU counter instances include a process prefix. Sum by physical engine
// before taking the maximum, so separate engines aren't added together.
static double aggregate(PDH_HCOUNTER counter,bool gpu) {
    DWORD size=0,count=0;
    DWORD format=PDH_FMT_DOUBLE | PDH_FMT_NOCAP100;
    if (!counter || PdhGetFormattedCounterArrayW(counter,format,&size,&count,nullptr)!=PDH_MORE_DATA)
        return -1;
    std::vector<unsigned char> data(size);
    auto items=reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(data.data());
    if (PdhGetFormattedCounterArrayW(counter,format,&size,&count,items)) return -1;
    std::map<std::wstring,double> sums;
    for (DWORD i=0;i<count;i++) {
        auto& item=items[i];
        if (item.FmtValue.CStatus>1 || item.FmtValue.doubleValue<0) continue;
        std::wstring name=item.szName;
        auto pos=name.find(L"luid_");
        if (gpu && pos==std::wstring::npos) continue;
        sums[gpu ? name.substr(pos) : L"all"]+=item.FmtValue.doubleValue;
    }
    double result=-1;
    for (auto& pair:sums) result=std::max(result,pair.second);
    return gpu ? std::min(result,100.0) : result/1048576;
}

void monitor(HWND window,HANDLE stop) {
    PDH_HQUERY query{};
    PDH_HCOUNTER disk{},net{},gpu{};
    if (!PdhOpenQueryW(nullptr,0,&query)) {
        PdhAddEnglishCounterW(query,LR"(\PhysicalDisk(_Total)\Disk Bytes/sec)",0,&disk);
        PdhAddEnglishCounterW(query,LR"(\Network Interface(*)\Bytes Total/sec)",0,&net);
        PdhAddEnglishCounterW(query,LR"(\GPU Engine(*)\Utilization Percentage)",0,&gpu);
        PdhCollectQueryData(query);
    }
    wchar_t model[256]=L"Processor";
    DWORD length=sizeof(model);
    RegGetValueW(HKEY_LOCAL_MACHINE,LR"(HARDWARE\DESCRIPTION\System\CentralProcessor\0)",
                 L"ProcessorNameString",RRF_RT_REG_SZ,nullptr,model,&length);
    SYSTEM_INFO sys{};
    GetNativeSystemInfo(&sys);
    std::map<DWORD,ProcessTime> lastTimes;
    Cpu previous=clockTimes();
    auto next=GetTickCount64()+1000;
    while (WaitForSingleObject(stop,0)==WAIT_TIMEOUT) {
        auto now=GetTickCount64();
        if (next>now && WaitForSingleObject(stop,DWORD(next-now))!=WAIT_TIMEOUT) break;
        next=GetTickCount64()+1000;
        auto frame=std::make_unique<Frame>();
        auto& s=frame->sample;
        SYSTEMTIME t{};
        GetSystemTime(&t);
        char stamp[40];
        std::snprintf(stamp,sizeof(stamp),"%04d-%02d-%02dT%02d:%02d:%02dZ",
                      t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond);
        s.time=stamp;
        Cpu current=clockTimes();
        if (previous.kernel) s.value[0]=utilization(previous,current);
        previous=current;
        MEMORYSTATUSEX mem{};
        mem.dwLength=sizeof(mem);
        if (GlobalMemoryStatusEx(&mem) && mem.ullTotalPhys)
            s.value[1]=100.0*(mem.ullTotalPhys-mem.ullAvailPhys)/mem.ullTotalPhys;
        frame->hardware=std::wstring(model)+L"    /    "+std::to_wstring(sys.dwNumberOfProcessors)
            +L" logical processors    /    "+std::to_wstring((mem.ullTotalPhys+(1ULL<<29))>>30)+L" GiB RAM";
        if (query && !PdhCollectQueryData(query)) {
            PDH_FMT_COUNTERVALUE value{};
            if (disk && !PdhGetFormattedCounterValue(disk,PDH_FMT_DOUBLE,nullptr,&value) && value.CStatus<=1)
                s.value[3]=value.doubleValue/1048576;
            s.value[4]=aggregate(net,false);
            s.value[2]=aggregate(gpu,true);
        }
        frame->tasks=processes(lastTimes,sys.dwNumberOfProcessors);
        auto ptr=frame.release();
        if (!PostMessageW(window,update,0,reinterpret_cast<LPARAM>(ptr))) delete ptr;
    }
    if (query) PdhCloseQuery(query);
}
}
