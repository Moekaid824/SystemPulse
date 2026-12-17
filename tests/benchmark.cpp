#include "core.hpp"
#include <chrono>
#include <iostream>
int main() {
    using namespace pulse;
    using Clock=std::chrono::steady_clock;
    History h;
    for (int i=0;i<3600;++i) h.append({"",{double(i%100),50,10,1,2}});
    auto begin=Clock::now();
    double sum=0;
    for (int i=0;i<10000;++i) sum+=stats(h,i%5,900).mean();
    auto duration=std::chrono::duration<double,std::milli>(Clock::now()-begin).count();
    std::cout<<"10000 summaries of 900 readings: "<<duration<<" ms, checksum "<<sum<<"\n";
    return sum==225000?0:1;
}
