#include "core.hpp"
#include <sstream>
#include <iostream>
#define CHECK(expr) do { if (!(expr)) { std::cerr<<"Failure on line "<<__LINE__; return 1; } } while(false)
int main() {
    using namespace pulse;
    Cpu a{100,200,300};
    CHECK(utilization(a,{125,250,350})==75);
    CHECK(utilization(a,{150,250,300})==0);
    CHECK(utilization(a,{100,200,310})==100);
    CHECK(utilization(a,a)==-1);
    CHECK(utilization(a,{90,210,310})==-1);
    CHECK(utilization(a,{140,210,310})==-1);
    History h;
    Sample s{"first",{20,90,-1,0,1.5}};
    CHECK(high(s,90) && !high(s,95) && !high(s,0));
    h.append(s);
    std::ostringstream out;
    h.csv(out);
    CHECK(out.str().find("first,20,90,,0,1.5\r\n")!=std::string::npos);
    for (unsigned i=0;i<h.limit;i++) h.append({std::to_string(i)});
    CHECK(h.rows.size()==h.limit && h.rows.front().time=="0");
    CHECK(stats(h,0,60).mean()==-1);
    h.append(s);
    h.append({});
    s.value[0]=60;
    h.append(s);
    auto summary=stats(h,0,3);
    CHECK(summary.mean()==40 && summary.low==20 && summary.peak==60 && summary.count==2);
    CHECK(stats(h,0,2).mean()==60);
    ProcessTime base{42,1000,1000};
    CHECK(processCpu(base,{42,10001000,2000},8)==12.5);
    CHECK(processCpu(base,{42,1000,2000},8)==0);
    CHECK(processCpu(base,{43,10001000,2000},8)==-1);
    CHECK(processCpu(base,base,8)==-1);
    CHECK(processCpu(base,{42,0,2000},8)==-1);
    CHECK(processCpu(base,{42,90001000,2000},8)==100);
    CHECK(chartIntervals(0,60)==1 && chartIntervals(1,60)==1);
    CHECK(chartIntervals(8,60)==7 && chartIntervals(100,60)==59);
    std::cout<<"Core checks passed\n";
}
