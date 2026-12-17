#define NOMINMAX
#include "archive.hpp"
#include <iostream>
#include <cstdio>
#define REQUIRE(check) do { if (!(check)) { std::cerr<<"Failure at "<<__LINE__; return 1; } } while(false)
int main() {
    using namespace pulse;
    constexpr long long now=1800000090;
    const char* path="archive-test-temp.sqlite";
    History h;
    {
        Archive a;
        REQUIRE(a.open(path));
        REQUIRE(a.clear());
        REQUIRE(a.record(now-604801,{"",{99,20,50,3,2}}));
        REQUIRE(a.record(now-30,{"",{50,20,-1,3,2}}));
        REQUIRE(a.record(now,{"",{10,60,30,5,4}}));
        REQUIRE(a.load(now,1,h));
        REQUIRE(h.rows.size()==120 && stats(h,0,120).count==2);
        REQUIRE(h.rows.back().value[0]==10 && h.rows[118].value[2]==-1);
    }
    {
        Archive a;
        REQUIRE(a.open(path));
        REQUIRE(a.load(now,24,h));
        REQUIRE(h.rows.size()==288 && h.rows.back().value[0]==30 && h.rows.back().value[2]==30);
        REQUIRE(a.load(now,168,h) && h.rows.size()==336);
        REQUIRE(a.run("SELECT count(*) FROM samples",[](void*,int,char** v,char**){return std::atoi(v[0])==2?0:1;}));
        REQUIRE(a.clear() && a.load(now,1,h) && !stats(h,0,120).count);
    }
    std::remove(path);
    Alarm alarm;
    REQUIRE(!alarm.push(true) && !alarm.push(true) && alarm.push(true));
    REQUIRE(!alarm.push(true) && !alarm.push(false) && !alarm.active);
    std::cout<<"Storage and alarm checks passed\n";
}
