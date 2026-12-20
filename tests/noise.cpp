#include "app.hpp"
#include <cassert>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>

namespace {
constexpr Noise cases[]={Noise::off,Noise::mild,Noise::mixed,Noise::strong,Noise::light,Noise::grain};

// Give the actual firmware a fixed pose and vary one part of the same input.
// This is a diagnostic, not a pass criterion for the team's current algorithm.
#if WITH_PROJECT
void thresholdProbe() {
    auto sim=std::make_unique<Simulation>(Track("maps/01-basic.txt"),false,false);
    std::ofstream csv("build/threshold-probe.csv");
    csv<<"near_white,far_white,left_tracer_called,right_tracer_called,left_points,right_points,"
          "min_left_row,min_right_row,valid,angle_deg\n";
    for (auto [nearWhite,farWhite]:{std::pair{237,237},{139,139},{140,140},{237,100},{100,237}}) {
        controller_reset();
        sim->camera.capture(sim->track,sim->rear);
        for (int y=0;y<H;++y) for (auto &gray:mt9v03x_image[y])
            if (gray==Track::white) gray=y>=70?nearWhite:farWhite;
        auto d=controller_run();
        auto top=[](const int (*pts)[2],int n) {
            int y=H;
            for (int i=0;i<n;++i) y=std::min(y,pts[i][1]);
            return n?y:-1;
        };
        csv<<nearWhite<<','<<farWhite<<','<<(d.starts&1)<<','<<((d.starts>>1)&1)<<','
           <<d.left_n<<','<<d.right_n<<','<<top(d.left,d.left_n)<<','<<top(d.right,d.right_n)
           <<','<<d.valid<<','<<d.servo<<'\n';
    }
}
#endif

void reportCase(std::ostream &csv,const std::string &map,bool trial,Noise mode) {
    auto sim=std::make_unique<Simulation>(Track("maps/"+map+".txt"),false,trial,mode);
    auto &s=*sim;
    int outside=0, streak=0, noStart=0, oneStart=0, invalid=0, nonempty=0;
    double sum=0, peak=0;
    for (;;) {
        auto &sample=s.samples.back();
        assert(sample.noise==mode && sample.frame==s.frame);
        assert(std::isfinite(sample.servo) && std::isfinite(sample.deviation));
        assert(sample.left>=0 && sample.left<=H && sample.right>=0 && sample.right<=H);
        assert(!sample.valid || (sample.aim>=0 && sample.aim<sample.path && sample.path<=H));
        assert(trial?sample.starts==-1:(sample.starts>=0 && sample.starts<=3));
        invalid+=!sample.valid;
        noStart+=sample.starts==0;
        oneStart+=sample.starts==1 || sample.starts==2;
        nonempty+=!sample.valid && (sample.left || sample.right);
        streak=std::max(streak,s.lost);
        sum+=sample.deviation;
        peak=std::max(peak,sample.deviation);
        outside+=sample.deviation>s.track.width*.5;
        if (s.stopped || s.laps>=3 || s.frame>=fps*65) break;
        s.step();
    }
    assert(invalid==s.invalid && peak==s.peakDeviation);
    std::ostringstream row;
    row<<map<<','<<(trial?"trial":"project")<<','<<noiseName(mode)<<','<<s.frame+1<<','<<s.laps
       <<','<<s.stopped<<','<<s.invalid<<','<<streak<<','<<(trial?-1:noStart)<<','<<(trial?-1:oneStart)
       <<','<<nonempty<<','<<std::fixed<<std::setprecision(3)<<sum*100/(s.frame+1)<<','<<peak*100
       <<','<<outside<<'\n';
    csv<<row.str();
    std::cout<<row.str();
}
}

void noiseReport() {
#if WITH_PROJECT
    thresholdProbe();
#endif
    std::ofstream csv(WITH_PROJECT?"build/noise-results.csv":"build/solo/noise-results.csv");
    csv.exceptions(std::ios::failbit|std::ios::badbit);
    csv<<"map,mode,noise_mode,images,laps,stopped,invalid,longest_loss,both_starts_missing,"
         "one_start_missing,invalid_with_points,mean_cm,peak_cm,off_track_frames\n";
    for (const char *map:{"01-basic","02-s-bends"}) for (bool trial:{false,true}) {
        if (!WITH_PROJECT && !trial) continue;
        for (auto mode:cases) reportCase(csv,map,trial,mode);
    }
}

void noiseChecks() {
    App app;
    auto &s=*app.sim;
    assert(s.noise==Noise::off);
    unsigned char clean[H][W],noisy[H][W];
    std::memcpy(clean,mt9v03x_image,sizeof clean);
    for (Noise mode:cases) {
        s.setNoise(mode);
        assert(s.frame==0 && s.samples.size()==1);
        assert((std::memcmp(clean,mt9v03x_image,sizeof clean)==0)==(mode==Noise::off));
        std::memcpy(noisy,mt9v03x_image,sizeof noisy);
        s.camera.capture(s.track,s.rear,mode,1);
        assert((std::memcmp(noisy,mt9v03x_image,sizeof noisy)!=0)==(mode!=Noise::off));
        s.reset();
        assert(!std::memcmp(noisy,mt9v03x_image,sizeof noisy));
    }

    // A world point keeps its illumination, independent of scan order.
    NoiseFrame scene(Noise::light,0,0,7,5);
    assert(scene.pixel(237,3.89,4.55)<140 && scene.pixel(237,3.2,4.55)>140);
    assert(scene.pixel(42,4.42,4.77)>140);
    assert(scene.pixel(237,3.89,4.55)==scene.pixel(237,3.89,4.55));

    for (bool trial:{true,false}) {
        if (!WITH_PROJECT && !trial) continue;
        s.reference=trial;
        for (bool table:{false,true}) {
            s.camera.configure(table);
            s.reset();
            s.setNoise(Noise::strong);
            for (int frame=0;frame<135 && !s.stopped;++frame) {
                auto a=s.samples.back();
                int lost=s.lost, invalid=s.invalid;
                auto points=s.trail.size();
                std::memcpy(noisy,mt9v03x_image,sizeof noisy);
                s.setNoise(Noise::off);
                s.setNoise(Noise::mixed);
                s.setNoise(Noise::strong);
                assert(!std::memcmp(noisy,mt9v03x_image,sizeof noisy));
                assert(s.lost==lost && s.invalid==invalid);
                assert(s.trail.size()==points && s.samples.size()==size_t(frame+1));
                auto &b=s.samples.back();
                assert(a.frame==b.frame && a.x==b.x && a.y==b.y && a.heading==b.heading);
                assert(a.valid==b.valid && a.pwm==b.pwm && a.servo==b.servo && a.pure==b.pure);
                assert(a.left==b.left && a.right==b.right && a.path==b.path && a.aim==b.aim);
                assert(a.starts==b.starts && a.rightSide==b.rightSide);
                s.step();
            }
            auto replay=s.samples;
            s.reset();
            for (auto &sample:replay) {
                if (sample.frame) s.step();
                assert(s.frame==sample.frame && s.rear.p.x==sample.x && s.rear.p.y==sample.y);
                assert(s.data.servo==sample.servo && s.data.valid==sample.valid);
            }
        }
    }
    std::cout<<"PASS  clean input, lighting, grain, deterministic reset, in-place toggles and steering replay\n";
}
