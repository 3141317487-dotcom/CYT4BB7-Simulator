#pragma once
#include "sim.hpp"

// Future serial decoders can supply the same timestamped values directly.
// Time in seconds, steering in degrees, unsigned centre error in metres.
struct ScopePoint {
    double seconds,servo,pure,deviation;
    bool valid;
};
using ScopeTrace=std::vector<ScopePoint>;
inline ScopeTrace simulationTrace(const Simulation &s,int seconds) {
    ScopeTrace trace;
    const auto &samples=s.samples;
    size_t n=std::min(samples.size(),size_t(fps*seconds+1));
    trace.reserve(n);
    for (auto it=samples.end()-n;it!=samples.end();++it)
        trace.push_back({it->frame*dt,it->servo,it->pure,it->deviation,bool(it->valid)});
    return trace;
}