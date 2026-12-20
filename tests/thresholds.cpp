// Matched-image experiment. This executable is separate from both simulators.
#include "sim.hpp"
#include <cassert>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>

extern "C" {
int pc_sweep_threshold, pc_sweep_block_size, pc_sweep_clip_value;
}

namespace {
struct Setting { int seed,window,subtract; };
constexpr Setting cases[]={
    {140,7,2}, {140,5,2}, {140,9,2}, {140,11,2},
    {140,7,0}, {140,7,4}, {140,7,6}, {140,7,8}, {140,7,12},
    {120,7,2}, {100,7,2}, {80,7,2}, {0,7,2} // 0 selects the current firmware
};
struct Metrics {
    int samples=0, noStarts=0, invalid=0, points=0, away=0, badFrames=0;
    int flatTests=0, flatBlack=0;
};

void applySetting(Setting c) {
    pc_sweep_threshold=c.seed;
    pc_sweep_block_size=c.window;
    pc_sweep_clip_value=c.subtract;
}

// Cross-check a few candidates in closed loop. The car can now see different
// images after a steering change, so these data are reported separately.
void drive() {
    std::ofstream out("build/threshold-drive.csv");
    out.exceptions(std::ios::badbit|std::ios::failbit);
    out<<"map,noise_mode,seed_threshold,window,subtract,images,laps,stopped,invalid,"
         "longest_loss,mean_cm,peak_cm,off_track_frames\n";
    for (const char *map:{"01-basic","02-s-bends"})
        for (auto c:{Setting{140,7,2},Setting{140,7,4},Setting{140,9,2},Setting{0,7,2}}) {
            applySetting(c);
            for (Noise mode:{Noise::mild,Noise::mixed,Noise::strong}) {
                auto s=std::make_unique<Simulation>(Track(std::string("maps/")+map+".txt"),false,false,mode);
                int streak=0, outside=0;
                double sum=0;
                for (;;) {
                    streak=std::max(streak,s->lost);
                    sum+=s->samples.back().deviation;
                    outside+=s->samples.back().deviation>s->track.width*.5;
                    if (s->stopped || s->laps>=3 || s->frame>=fps*65) break;
                    s->step();
                }
                out<<map<<','<<noiseName(mode)<<','<<c.seed<<','<<c.window<<','<<c.subtract<<','
                   <<s->frame+1<<','<<s->laps<<','<<s->stopped<<','<<s->invalid<<','<<streak<<','
                   <<std::fixed<<std::setprecision(3)<<sum*100/(s->frame+1)<<','<<s->peakDeviation*100
                   <<','<<outside<<'\n';
            }
            std::cout<<map<<" / "<<c.window<<"x"<<c.window<<" - "<<c.subtract<<" closed loop complete\n"<<std::flush;
        }
}

// Is the detected point within one pixel of a true boundary on the clean
// projected track? No reference controller is used to judge edge accuracy.
bool nearBoundary(const BinaryImage clean,int x,int y) {
    for (int j=std::max(y-1,0);j<=std::min(y+1,H-1);++j)
        for (int i=std::max(x-1,0);i<=std::min(x+1,W-1);++i)
            if (clean[j][i]!=clean[y][x]) return true;
    return false;
}

void score(Metrics &m,Setting c,const BinaryImage clean) {
    applySetting(c);
    // Reset the selected side and PD history, isolating this particular image.
    controller_reset();
    auto d=controller_run();
    if (c.seed)
        assert(d.thresholds.seed==c.seed && d.thresholds.window==c.window && d.thresholds.subtract==c.subtract);
    ++m.samples;
    m.noStarts+=d.starts==0;
    m.invalid+=!d.valid;
    int misses=0;
    auto measure=[&](const int pts[][2],int count) {
        for (int i=0;i<count;++i) {
            int x=pts[i][0],y=pts[i][1];
            assert(x>=0 && x<W && y>=0 && y<H);
            ++m.points;
            misses+=!nearBoundary(clean,x,y);
        }
    };
    measure(d.left,d.left_n);
    measure(d.right,d.right_n);
    m.away+=misses;
    m.badFrames+=misses>0;

    // Diagnostic only. What fraction of a uniform white-road patch appears
    // black in a full-frame threshold preview? The tracer only visits edges.
    for (int y=50;y<=90;y+=10) for (int x=74;x<=114;x+=10) {
        int r=d.thresholds.window/2;
        bool white=true;
        for (int j=y-r;j<=y+r;++j) for (int i=x-r;i<=x+r;++i) {
            white&=clean[j][i]==Track::white;
        }
        if (!white) continue;
        ++m.flatTests;
        m.flatBlack+=mt9v03x_image[y][x]<preview_threshold(x,y,d.thresholds);
    }
}
}

int main() {
    auto cam=std::make_unique<Camera>();
    cam->configure(false);
    std::ofstream report("build/threshold-sweep.csv");
    report.exceptions(std::ios::badbit|std::ios::failbit);
    report<<"map,noise_mode,seed_threshold,window,subtract,images,both_starts_missing,invalid,"
            "frames_with_off_edge_points,edge_points,off_edge_points,road_probes,black_road_probes\n";
    for (const char *map:{"01-basic","02-s-bends"}) {
        Track track(std::string("maps/")+map+".txt");
        for (Noise mode:{Noise::off,Noise::mild,Noise::mixed,Noise::strong,Noise::light,Noise::grain}) {
            Metrics results[std::size(cases)]{};
            BinaryImage clean,input;
            // Fixed poses and identical sensor bytes for every setting. No
            // evaluated steering command can change a subsequent camera pose.
            for (int f=0;f*dt*cfg::speed<track.length;++f) {
                Pose p=track.at(f*dt*cfg::speed);
                cam->capture(track,p);
                std::memcpy(clean,mt9v03x_image,sizeof clean);
                cam->capture(track,p,mode,f);
                std::memcpy(input,mt9v03x_image,sizeof input);
                for (size_t i=0;i<std::size(cases);++i) {
                    score(results[i],cases[i],clean);
                    assert(!std::memcmp(input,mt9v03x_image,sizeof input));
                }
            }
            for (size_t i=0;i<std::size(cases);++i) {
                auto c=cases[i];
                auto m=results[i];
                if (c.seed==140) assert(m.noStarts==results[0].noStarts);
                report<<map<<','<<noiseName(mode)<<','<<c.seed<<','<<c.window<<','<<c.subtract<<','
                      <<m.samples<<','<<m.noStarts<<','<<m.invalid<<','<<m.badFrames<<','<<m.points
                      <<','<<m.away<<','<<m.flatTests<<','<<m.flatBlack<<'\n';
            }
            std::cout<<map<<" / "<<noiseName(mode)<<": "<<results[0].samples
                     <<" identical inputs x "<<std::size(cases)<<" settings\n"<<std::flush;
        }
    }
    std::cout<<"PASS  matched frames, unchanged sensor bytes and fixed seed-stage counts\n";
    report.close();
    drive();
}
