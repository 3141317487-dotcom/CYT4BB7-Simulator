#pragma once
#include "tuning.hpp"
#include "noise.hpp"
#include "pvc.h"
#include "settings.hpp"
#include "track.hpp"
#include <deque>

constexpr int W=MT9V03X_W, H=MT9V03X_H, fps=MT9V03X_FPS_DEF;
constexpr double dt=1.0/fps;
enum class CameraView { raised, legacy, table };
struct Camera;

// A finite viewport on the same metric plane used by the PC controller.
// Every valid cell stores one source pixel, never a colour from the course.
struct GroundImage {
    static constexpr int width=368, height=230;
    // Put the last observable ground row at the bottom of this crop.
    static constexpr int shiftX=width/2-W/2;
    int shiftY=0;
    std::vector<V> footprint;
    std::vector<int> source;
    std::vector<unsigned char> gray;
    void calibrate(const Camera &camera);
    void remap(const unsigned char (&raw)[H][W]);
    int index(int x,int y) const {
        return x<0 || x>=width || y<0 || y>=height ? -1 : source[y*width+x];
    }
    V fromPlane(double x,double y) const { return {x+shiftX,y+shiftY}; }
    V metres(int x,int y) const {
        return {(x-width/2)/cfg::mapScale,
                cfg::wheelbase+(int(.78f*H)+shiftY-y)/cfg::mapScale};
    }
};
struct Camera {
    CameraView view=CameraView::raised;
    cfg::Lens lens=cfg::raisedLens;
    double sn=0, cs=1, forwardOffset=0;
    int firstGroundRow=0;
    GroundImage ipm;
    V ground[H][W]; // local (right, forward) relative to rear axle
    void configure(CameraView mode);
    void configure(bool table) { configure(table?CameraView::table:CameraView::raised); }
    void capture(const Track &track, Pose rear,Noise noise=Noise::off,int frame=0) const;
    V pixel(double x, double y) const; // inverse-table point -> sensor coordinates
};

struct Sample {
    int frame, left, right, path, aim, valid, rightSide, pwm;
    double x,y,heading,pure,servo,steer,deviation;
    Noise noise;
    int starts;
    Junction junction;
    double speed;
    Terms terms;
    Thresholds thresholds;
    bool manual=false;
};

struct Simulation {
    Track track;
    Camera camera;
    bool reference=false;
    Noise noise=Noise::off;
    Tuning tuning=controller_defaults();
    PvcState trial{};
    Pose rear, gate;
    Telemetry data{};
    // Read-only diagnostics generated after the controller finishes this frame.
    BinaryImage fixedImage{}, localImage{};
    bool hasLocalImage() const {
        int n=data.thresholds.window;
        return !reference && n>=3 && n%2==1 && n<=H && n<=W;
    }
    int frame=0, lost=0, laps=0, invalid=0;
    double peakDeviation=0, distanceSinceGate=0;
    double steer=0, speed=cfg::speed;
    double wheelRoll[4]{};
    double wheelAngle(int index) const {
        double offset=(index%2?1:-1)*cfg::trackWidth*.5;
        double k=std::tan(steer)/cfg::wheelbase;
        return index<2?0:std::atan2(cfg::wheelbase*k,1-offset*k);
    }
    bool stopped=false;
    std::deque<V> trail;
    std::deque<Sample> samples;

    explicit Simulation(Track road, bool original=false, bool useReference=true,Noise mode=Noise::off);
    Simulation(Track road, CameraView view, bool useReference,Noise mode);
    void reset() { reset(track.at(0)); }
    void reset(Pose start);
    void setNoise(Noise mode);
    void setSpeed(double metresPerSecond);
    void step();
    void inspect(Pose next);
    double time() const { return frame*dt; }
    void saveCSV(const std::filesystem::path &path) const;
private:
    PvcState trialBefore{};
    int lostBefore=0;
    void sense();
    void roll(double ds,double da);
};
