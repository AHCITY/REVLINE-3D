#pragma once

#include <windows.h>
#include <psapi.h>
#include <GL/gl.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <iomanip>
#include <numeric>
#include <ostream>

namespace median {

template<class Draw>
void profileRender(std::ostream& out,int width,int height,int preset,Draw frame,const char* scenario="43-car wet night") {
    using BenchmarkClock=std::chrono::steady_clock;
    constexpr std::size_t samples=960;
    std::array<double,samples> frames{}, submission{};
    glFinish();
    for(std::size_t i=0;i<samples;++i) {
        const auto begin=BenchmarkClock::now();
        frame();
        const auto flushed=BenchmarkClock::now();
        glFinish();
        frames[i]=std::chrono::duration<double,std::milli>(BenchmarkClock::now()-begin).count();
        submission[i]=std::chrono::duration<double,std::milli>(flushed-begin).count();
    }
    const double mean=std::accumulate(frames.begin(),frames.end(),0.0)/samples;
    const double cpuMean=std::accumulate(submission.begin(),submission.end(),0.0)/samples;
    std::sort(frames.begin(),frames.end());
    constexpr std::size_t tail=(samples+99)/100;
    const double worstMean=std::accumulate(frames.end()-tail,frames.end(),0.0)/tail;
    PROCESS_MEMORY_COUNTERS_EX memory{};
    memory.cb=sizeof(memory);
    const bool ram=K32GetProcessMemoryInfo(GetCurrentProcess(),reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory),sizeof(memory));
    out<<"BENCH "<<width<<'x'<<height<<" preset "<<preset<<" "<<scenario
       <<std::fixed<<std::setprecision(2)<<" mean "<<mean<<" ms, "
       <<1000/mean<<" FPS-equivalent, 1% low "<<1000/worstMean<<", p95 "<<frames[samples*95/100]
       <<" ms, p99 "<<frames[samples*99/100]<<" ms, max "<<frames.back()
       <<" ms, CPU submission "<<cpuMean<<" ms";
    if(ram) out<<", working set "<<memory.WorkingSetSize/1048576.0
               <<" MiB, peak "<<memory.PeakWorkingSetSize/1048576.0<<" MiB";
    out<<'\n'<<std::flush;
}

} // namespace median
