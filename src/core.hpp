#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <deque>
#include <ostream>
#include <string>

namespace pulse {
using Tick = std::uint64_t;
struct Cpu { Tick idle, kernel, user; };
inline double utilization(Cpu a, Cpu b) {
    if (b.kernel<a.kernel || b.user<a.user || b.idle<a.idle) return -1;
    // Windows includes idle time in kernel time.
    auto total = (b.kernel-a.kernel)+(b.user-a.user);
    auto idle = b.idle-a.idle;
    if (!total || idle>total) return -1;
    return 100.0*(total-idle)/total;
}

struct Sample {
    std::string time;
    std::array<double,5> value{-1,-1,-1,-1,-1};
};
struct History {
    std::deque<Sample> rows;
    static constexpr unsigned limit=3600;
    void append(const Sample& s) {
        if (rows.size()==limit) rows.pop_front();
        rows.push_back(s);
    }
    void csv(std::ostream& out) const {
        out<<"utc,cpu_percent,ram_percent,gpu_busiest_engine_percent,disk_MiB_s,network_MiB_s\r\n";
        for (const auto& s : rows) {
            out<<s.time;
            for (double x : s.value) {
                out<<',';
                if (x>=0) out<<x;
            }
            out<<"\r\n";
        }
    }
};
struct Stats {
    double low=0, peak=0, total=0;
    int count=0;
    double mean() const { return count ? total/count : -1; }
};
inline Stats stats(const History& h,int index,int span) {
    Stats a;
    for (auto it=h.rows.rbegin();it!=h.rows.rend() && span-->0;++it) {
        double v=it->value.at(index);
        if (v<0) continue;
        if (!a.count || v<a.low) a.low=v;
        a.peak=std::max(a.peak,v);
        a.total+=v;
        ++a.count;
    }
    return a;
}
inline bool high(const Sample& s,int threshold) {
    return threshold>0 && (s.value[0]>=threshold || s.value[1]>=threshold);
}
}

namespace pulse {
struct ProcessTime {
    Tick created{}, work{}, elapsedMs{};
};
// Work is kernel + user time in 100 ns units. Normalize by machine capacity.
inline double processCpu(ProcessTime prev, ProcessTime now, unsigned processors) {
    if (!prev.created || prev.created!=now.created || now.work<prev.work ||
        now.elapsedMs<=prev.elapsedMs || !processors) return -1;
    double capacity=(now.elapsedMs-prev.elapsedMs)*10000.0*processors;
    return std::min(100.0,100.0*(now.work-prev.work)/capacity);
}
inline int chartIntervals(int samples,int span) {
    return std::max(1,std::min(samples,span)-1);
}
}
