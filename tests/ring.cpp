#include "sim.hpp"
#include <cassert>
#include <iostream>
#include <memory>

// Exercise the exact controller built by --ring on the unmodified 04 map.
int main(int argc,char **argv) {
    static_assert(RING_TRIAL);
    const auto noise=Noise(argc>1?std::stoi(argv[1]):0);
    auto view=argc>2 && std::string(argv[2])=="legacy"?CameraView::legacy:CameraView::raised;
    auto sim=std::make_unique<Simulation>(Track("maps/04-ring.txt"),view,false,noise);
    const auto &ring=sim->track.rings.at(0);
    const auto tangent=ring.tangent.pose;
    int phase=0, exits=0, ringLost=0;
    double totalYaw=0, prevYaw=0, maxOffset=0;
    bool replay=false;
    while (!sim->stopped && sim->laps<3 && sim->frame<4200) {
        auto j=sim->data.junction;
        if (j.ring_phase==2 && !replay) {
            // A fresh start must not keep a previous circle's state.
            int frame=sim->frame;
            sim->reset();
            assert(sim->data.junction.ring_phase==0);
            while(sim->frame<frame && !sim->stopped) sim->step();
            assert(sim->data.junction.ring_phase==2);
            sim->setNoise(noise==Noise::off?Noise::mild:Noise::off);
            sim->setNoise(noise);
            assert(sim->data.junction.ring_phase==2);
            replay=true;
        }
        if (j.ring_phase!=phase) {
            assert(j.ring_phase==(phase+1)%6);
            if (phase==0) {
                totalYaw=maxOffset=0;
                prevYaw=sim->rear.a;
            }
            if (j.ring_phase==0) {
                // Must actually turn once and rejoin the straight beyond the tangent.
                assert(totalYaw < -1.75*pi && totalYaw > -2.25*pi && maxOffset>0.9);
                assert((sim->rear.p-tangent.p).dot(tangent.forward())>0);
                ++exits;
            }
            phase=j.ring_phase;
        }
        if (phase) {
            if (!sim->data.valid) ++ringLost;
            totalYaw+=wrap(sim->rear.a-prevYaw);
            prevYaw=sim->rear.a;
            maxOffset=std::max(maxOffset,-(sim->rear.p-tangent.p).dot(tangent.forward().right()));
        }
        sim->step();
    }
    std::cout<<noiseName(noise)<<" frame="<<sim->frame<<" laps="<<sim->laps<<" exits="<<exits
             <<" lost="<<sim->invalid<<" ring_lost="<<ringLost<<std::endl;
    sim->saveCSV(std::string("build/ring/")+(view==CameraView::legacy?"legacy-":"raised-")+noiseName(noise)+".csv");
    return !(replay && sim->laps==3 && exits==3 && ringLost==0);
}
