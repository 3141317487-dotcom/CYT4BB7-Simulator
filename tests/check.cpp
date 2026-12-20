#include "app.hpp"
#include <cassert>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>

void noiseChecks();
void noiseReport();

namespace {
void closeTo(double actual,double expected,double eps=1e-6) {
    if (std::abs(actual-expected)>eps || !std::isfinite(actual)) {
        std::cerr<<"expected "<<expected<<", got "<<actual<<", eps "<<eps<<std::endl;
        std::abort();
    }
}

void geometry() {
    Pose origin{{0,0},0};
    closeTo(origin.travel(3).p.x,3);
    for (double radius:{.5,.8,1.25,2.}) for (double sign:{-1.,1.}) {
        auto quarter=origin.travel(radius*pi/2,sign/radius);
        closeTo(quarter.p.x,radius);
        closeTo(quarter.p.y,radius*sign);
        closeTo(quarter.a,sign*pi/2);
        closeTo(origin.travel(radius*2*pi,sign/radius).p.len(),0);
    }
    Track t("maps/01-basic.txt");
    closeTo(t.length,2*(3.6+1.6)+2*pi*1.25);
    for (double s=0;s<t.length;s+=.045) {
        auto q=t.at(s);
        closeTo((t.at(t.nearest(q.p)).p-q.p).len(),0);
        for (double side:{-1.,1.}) {
            V on=q.p+q.forward().right()*(side*.215);
            V off=q.p+q.forward().right()*(side*.235);
            assert(t.gray(on.x,on.y)==Track::white && t.gray(off.x,off.y)==Track::ground);
            closeTo((t.at(t.nearest(on)).p-on).len(),.215);
        }
    }
    auto cam=std::make_unique<Camera>();
    for (auto view:{CameraView::raised,CameraView::legacy}) {
        cam->configure(view);
        auto lens=cam->lens;
        double pitch=lens.pitchDeg*rad;
        V centre=cam->ground[H/2][W/2];
        closeTo(centre.x,0);
        closeTo(centre.y,cam->forwardOffset+lens.height/std::tan(pitch));
        cam->capture(t,t.at(0));
        for (int v=0;v<H;++v) for (int u=0;u<W;++u) {
            if (v<cam->firstGroundRow) {
                assert(mt9v03x_image[v][u]==Track::ground);
                continue;
            }
            V uv=cam->pixel(camera_x[v][u],camera_y[v][u]);
            closeTo(uv.x,u,.0001);
            closeTo(uv.y,v,.0001);
            if (v>cam->firstGroundRow) assert(cam->ground[v][u].y<cam->ground[v-1][u].y);
        }
        if (view==CameraView::raised) {
            assert(cam->firstGroundRow>0);
            closeTo(cam->ground[int(.78f*H)][W/2].y,cfg::wheelbase);
        } else assert(cam->firstGroundRow==0);
        for (int v:{45,60,90,95,110}) {
            int white=0;
            for (int u=0;u<W;++u) white+=mt9v03x_image[v][u]==Track::white;
            double projection=lens.fx*(std::sin(pitch)+(v-H/2)*std::cos(pitch)/lens.fy);
            closeTo(white,t.width*projection/lens.height,1.1);
            if (view==CameraView::raised && v==95) assert(white>=99 && white<=108);
        }
    }
    std::cout<<"PASS  motion, track width, both camera projections, horizon and lane width\n";
}

void trialChecks() {
    auto sim=std::make_unique<Simulation>(Track("maps/01-basic.txt"));
    auto &s=*sim;
    const PvcConfig cfgTest={.2f,.45f,102.f,2.4f,.60f,.43f,float(dt)};
    PvcState trial{};
    auto process=[&](){return pvc_step(&trial,&cfgTest,mt9v03x_image,camera_x,camera_y);};
    for (int offset:{-1,1}) {
        pvc_reset(&trial);
        auto pose=s.track.at(0);
        pose.p.y+=offset*.05;
        s.camera.capture(s.track,pose);
        assert(process() && trial.command_deg*offset>0);
    }
    float previous=trial.command_deg;
    for (auto &row:mt9v03x_image) std::fill(row,row+W,0);
    assert(!process() && trial.aim==-1 && trial.path_n==0);
    closeTo(previous,trial.command_deg);
    for (int i=0;i<25;++i) assert(!process());
    closeTo(trial.command_deg,0);
    for (auto &row:mt9v03x_image) std::fill(row,row+W,255);
    assert(!process());
    s.camera.capture(s.track,s.track.at(0));
    assert(process() && trial.missing==0 && trial.aim>=0);
    s.rear.p={3,2.5};
    for (int i=0;i<fps;++i) s.step();
    assert(s.stopped && s.lost==25);
    s.reset();
    assert(s.frame==0 && s.data.valid && !s.stopped && !s.lost && !s.laps);
    std::cout<<"PASS  steering sign, dark/white frames, loss response, pause and recovery\n";
}

void controls() {
    App a;
    using A=Action;
    assert(!a.running && a.sim->reference && !a.showDemo);
    for (int i=0;i<55;++i) a.act(A::faster);
    closeTo(a.sim->speed,5.);
    for (int i=0;i<55;++i) a.act(A::slower);
    closeTo(a.sim->speed,.1);
    for (int i=0;i<19;++i) a.act(A::faster);
    auto start=a.sim->rear.p;
    a.act(A::step);
    closeTo((a.sim->rear.p-start).len(),2.*dt);
    a.act(A::slower);
    a.act(A::step);
    closeTo(a.sim->distanceSinceGate,3.9*dt);
    closeTo(a.sim->samples.front().speed,2.);
    closeTo(a.sim->samples.back().speed,1.9);
    a.act(A::reset);
    a.act(A::reload);
    closeTo(a.sim->speed,1.9);
    closeTo(a.sim->distanceSinceGate,0.);
    for (int i=0;i<9;++i) a.act(A::slower);
    a.act(A::play); a.tick(.1);
    assert(a.sim->frame==5);
    a.act(A::step); a.tick(.1);
    assert(!a.running && a.sim->frame==6);
    a.act(A::reset);
    a.act(A::pace);
    a.act(A::play); a.tick(.1);
    assert(a.sim->frame==10);
    a.act(A::play);
    V placement=a.sim->track.at(3.1).p;
    a.act(A::place,placement);
    closeTo((placement-a.sim->rear.p).len(),0);
    a.act(A::ipmPage);
    assert(a.page==Page::ipm && a.sim->camera.view==CameraView::raised && a.sim->frame==0);
    a.act(A::ipmPage);
    assert(a.page==Page::map && a.sim->camera.view==CameraView::raised);
    closeTo((placement-a.sim->rear.p).len(),0);
    for (int i=0;i<15;++i) a.act(A::step);
    a.act(A::noise);
    auto file=fs::path("build/solo/export-check.csv");
    a.sim->saveCSV(file);
    std::ifstream csv(file);
    std::string line;
    int lines=0;
    while (std::getline(csv,line)) {
        assert(std::count(line.begin(),line.end(),',')==19);
        if (!lines) assert(line.find(",noise_mode,left_tracer_called,right_tracer_called,speed_mps")!=std::string::npos);
        else assert(line.find(lines==16?",mild,-1,-1":",off,-1,-1")!=std::string::npos);
        ++lines;
    }
    assert(lines==17);
    a.act(A::next); assert(a.index==1);
    a.act(A::prev); a.act(A::reload);
    assert(a.index==0 && a.sim->frame==0 && a.page==Page::map && a.sim->camera.view==CameraView::raised);
    std::ofstream("build/solo/bad.txt")<<"name test\nstart 1 1 0\nturn 0.1 30\n";
    bool rejected=false;
    try { Track bad("build/solo/bad.txt"); } catch(const std::runtime_error &) { rejected=true; }
    assert(rejected);
    std::cout<<"PASS  start, pause, step, speed, reset, place, camera, CSV, switch, reload, invalid map\n";
}

void demoCheck() {
    Track t("maps/05-twin.txt");
    assert(Demo::supported(t));
    for (auto &r:t.rings) {
        auto opposite=r.tangent.pose.travel(pi*r.radius,r.side/r.radius);
        auto placed=t.closestPose(opposite.p);
        closeTo((placed.p-opposite.p).len(),0);
        closeTo(wrap(placed.a-opposite.a),0);
    }
    Demo d;
    double minimum=1e5;
    bool visited[6]{};
    V prevHead,prevTrailer;
    double lastTime=0;
    for (int frame=0;frame<fps*60 && !d.finished;++frame) {
        d.update(t,frame*dt);
        visited[d.phase]=true;
        if (frame>0) {
            assert((prevHead-d.head.p).len()<.035);
            assert((prevTrailer-d.trailer.p).len()<.035);
        }
        prevHead=d.head.p; prevTrailer=d.trailer.p;
        minimum=std::min(minimum,(d.head.p-d.trailer.p).len());
        assert(d.seconds>=lastTime);
        lastTime=d.seconds;
    }
    for (bool ok:visited) assert(ok);
    assert(minimum>.24 && d.connected && d.finished);
    std::cout<<"PASS  dual-car illustration sequence, continuous positions and separation\n";
}

#if WITH_PROJECT
void probeCalibration() {
    // Same perspective images, compare calibrated and unmodified table.
    // Do not use the project's outputs as the pass criterion of any test.
    Track track("maps/01-basic.txt");
    auto cam=std::make_unique<Camera>();
    for (bool asWritten:{false,true}) {
        cam->configure(false);
        controller_reset();
        if (asWritten) {
            for (int v=0;v<H;++v) for (int u=0;u<W;++u) {
                camera_x[v][u]=mapx[v][u];
                camera_y[v][u]=mapy[v][u];
            }
        }
        auto capture=[&](Pose pose) {
            cam->capture(track,pose);
            return controller_run();
        };
        auto command=capture(track.at(0));
        for (int i=0;i<24;++i) command=capture(track.at(0));
        auto d=command;
        for (int i=0;i<25;++i) d=capture(track.at(3.1));
        for (auto &row:mt9v03x_image) std::fill(row,row+W,0);
        auto blank=controller_run();
        std::cout<<(asWritten?"project table":"virtual calibration")
                 <<" | straight="<<command.servo<<" deg | bend="<<d.servo
                 <<" deg | black frame: valid="<<blank.valid<<", servo="<<blank.servo
                 <<", previous/current PWM="<<d.pwm<<"/"<<blank.pwm<<'\n';
    }
}
#endif

// Ground truth is used for measurement only. No course coordinates or sampled
// errors are fed back to either controller.
void compare() {
    std::ofstream report(WITH_PROJECT?"build/comparison.csv":"build/solo/results.csv");
    report<<"map,mode,sensor,frames,laps,invalid,mean_cm,peak_cm,off_track_frames\n";
    for (const char *name:{"01-basic","02-s-bends","03-cross","04-ring","05-twin","06-pvc-rings"}) {
        for (bool original:{false,true}) for (bool independent:{true,false}) {
            if (!WITH_PROJECT && !independent) continue;
            auto sim=std::make_unique<Simulation>(Track(std::string("maps/")+name+".txt"),
                                                  original,independent);
            auto &s=*sim;
            double peak=0,total=0;
            int invalid=0, outside=0;
            bool basic=name[1]<='2';
            int limit=fps*(basic?65:45);
            for (int i=0;i<limit && !s.stopped && s.laps<3;++i) {
                if (!s.data.valid) ++invalid;
                assert(s.data.left_n>=0 && s.data.left_n<=H);
                assert(s.data.right_n>=0 && s.data.right_n<=H);
                assert(s.data.path_n>=0 && s.data.path_n<=H);
                assert(!s.data.valid || (s.data.aim>=0 && s.data.aim<s.data.path_n));
                assert(std::isfinite(s.data.servo) && std::abs(s.data.servo)<=14.51);
                V p=s.rear.p;
                double d=(p-s.track.at(s.track.nearest(p)).p).len();
                for (auto &r:s.track.rings) {
                    auto b=r.tangent.pose;
                    V centre=b.p+b.forward().right()*(r.radius*r.side);
                    d=std::min(d,std::abs((p-centre).len()-r.radius));
                }
                peak=std::max(d,peak);
                closeTo(d,s.samples.back().deviation);
                total+=d;
                outside+=d>s.track.width/2;
                s.step();
            }
            if (basic && independent) {
                assert(s.laps==3 && !s.stopped && invalid==0 && outside==0);
                assert(peak<(name[1]=='1'?.04:.075));
            }
            std::ostringstream row;
            row<<name<<','<<(independent?"trial":"project")<<','<<(original?"table":"perspective")
               <<','<<s.frame<<','<<s.laps<<','<<invalid<<','<<std::setprecision(3)<<std::fixed
               <<100*total/s.frame<<','<<100*peak<<','<<outside<<'\n';
            std::cout<<row.str()<<std::flush;
            report<<row.str();
        }
    }
}
}

int main() {
    std::cout<<std::unitbuf;
    noiseChecks();
#if WITH_PROJECT
    probeCalibration();
#endif
    if (!WITH_PROJECT) {
        geometry();
        trialChecks();
        controls();
        demoCheck();
    }
    compare();
    noiseReport();
}
