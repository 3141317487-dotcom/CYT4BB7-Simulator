#pragma once
#include "track.hpp"

// A separate geometric illustration of the competition sequence. No sensor,
// control, scoring, balancing or mechanical coupling results are implied.
struct Demo {
    Pose head{}, trailer{};
    int phase=0;
    double seconds=0, headTravel=0, trailerTravel=0;
    bool connected=false, finished=false;
    static bool supported(const Track &t) {
        return t.stripes.size()==1 && t.rings.size()==2 &&
               t.rings[0].tangent.s==t.rings[1].tangent.s &&
               t.rings[0].side==-1 && t.rings[1].side==1 &&
               t.rings[0].radius==t.rings[1].radius &&
               t.stripes[0].s<t.rings[0].tangent.s;
    }
    void update(const Track &t, double time) {
        const double z=t.stripes.front().s, r=t.rings.front().radius;
        const double meet=t.rings.front().tangent.s, loop=2*pi*r;
        const double arrive=t.length-meet+z+.45, lead=arrive+loop*.5;
        const double launch=lead-meet, hold=lead+2*loop+.31;
        const double tow=hold+1.6, gap=.33;
        const double finish=tow+t.length+z-meet-.31+gap;
        double a=std::min(time,finish+.35);
        seconds=std::clamp(a-.45,0.,finish-.45);
        // Motion along the scripted route at 1 m/s, excluding waiting time.
        double towing=std::clamp(a-tow,0.,finish-tow);
        headTravel=std::clamp(a-launch,0.,hold-launch)+towing;
        trailerTravel=std::min(a,arrive+loop+.72)
                     +std::clamp((a-hold)/1.28,0.,1.)*(.31-gap+.72)+towing;
        connected=a>=tow-.32;
        finished=time>=finish+.35;
        phase=a<launch?0:a<arrive?1:a<hold?2:a<tow?3:a<finish?4:5;
        Pose base=t.at(meet);
        if (a>=tow) {
            head=t.at(meet+.31+a-tow);
            trailer=t.at(meet+.31+a-tow-gap);
            return;
        }
        // The trailer starts facing the reverse direction, runs the lower
        // circle and waits clear of the head's path, then pivots to align.
        if (a<arrive) {
            trailer=t.at(z+.45-a);
            trailer.a+=pi;
        } else if (a<arrive+loop) {
            trailer=base.travel(arrive-a,1/r);
            trailer.a+=pi;
        } else {
            double back=std::min(.72,a-arrive-loop);
            double approach=std::clamp((a-hold)/1.28,0.,1.);
            trailer=t.at(meet-back+approach*(.31-gap+.72));
            trailer.a+=pi*std::clamp(1.72-(a-arrive-loop),0.,1.);
        }
        if (a<lead) {
            double s=std::max(0.,a-launch);
            head=t.at(s);
            // Wait off the racing line until the trailer has passed.
            double blend=std::clamp(s/.55,0.,1.);
            head.p=head.p-head.forward().right()*(.40*(1-blend*blend*(3-2*blend)));
        } else if (a<lead+loop) head=base.travel(a-lead,-1/r);
        else if (a<lead+2*loop) head=base.travel(a-lead-loop,1/r);
        else head=t.at(meet+std::min(.31,a-lead-2*loop));
    }
};
