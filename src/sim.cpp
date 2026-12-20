#include "sim.hpp"
#include <fstream>
#include <iomanip>
#include <stdexcept>

namespace {
constexpr int cx=W/2, cy=H/2, reference=int(H*.78f);
const V look=direction(cfg::cameraYawDeg*rad);
}

void Camera::configure(CameraView mode) {
    view=mode;
    lens=view==CameraView::legacy?cfg::legacyLens:cfg::raisedLens;
    sn=std::sin(lens.pitchDeg*rad);
    cs=std::cos(lens.pitchDeg*rad);
    const auto [height,fx,fy,pitch]=lens;
    if (!(height>0 && fx>0 && fy>0 && pitch>0 && pitch<90))
        throw std::runtime_error("Invalid camera calibration");
    forwardOffset=view==CameraView::legacy?cfg::legacyForward:cfg::cameraForward;
    firstGroundRow=view==CameraView::table?0:std::max(0,int(std::floor(cy-fy*sn/cs))+1);
    double scale=cfg::mapScale;
    if (!(scale>0)) throw std::runtime_error("pixel_per_meter must be positive");
    for (int v=H-1;v>=0;--v) for (int u=0;u<W;++u) {
        V &g=ground[v][u];
        if (view==CameraView::table) {
#if WITH_PROJECT
            camera_x[v][u]=mapx[v][u]; camera_y[v][u]=mapy[v][u];
            double ox=mapx[reference][cx],oy=mapy[reference][cx];
#else
            camera_x[v][u]=float(u); camera_y[v][u]=float(v);
            double ox=cx,oy=reference;
#endif
            g={(camera_x[v][u]-ox)/scale,cfg::wheelbase+(oy-camera_y[v][u])/scale};
        } else if (v<firstGroundRow) {
            // No road intersection above the horizon. Keep the lookup finite
            // at the horizon boundary, but never sample the course here.
            g=ground[firstGroundRow][u];
            camera_x[v][u]=camera_x[firstGroundRow][u];
            camera_y[v][u]=camera_y[firstGroundRow][u];
        } else {
            // Intersect the ray through the pixel with the horizontal PVC plane.
            double depth=fy*sn+(v-cy)*cs;
            double x=height*(u-cx)*(fy/fx)/depth;
            double y=height*(fy*cs-(v-cy)*sn)/depth;
            g={cfg::cameraRight+x*look.x+y*look.y,forwardOffset+y*look.x-x*look.y};
            camera_x[v][u]=float(cx+scale*g.x);
            camera_y[v][u]=float(reference+scale*(cfg::wheelbase-g.y));
        }
    }
    ipm.calibrate(*this);
}

void GroundImage::calibrate(const Camera &camera) {
    footprint.clear();
    source.assign(width*height,-1);
    gray.assign(width*height,0);
    // The identity-table comparison is an offline test, not an optical image.
    if (camera.view==CameraView::table) return;
    shiftY=height-1-int(std::floor(camera_y[H-1][W/2]));
    for (int y=0;y<height;y++) for (int x=0;x<width;x++) {
        V q=camera.pixel(x-shiftX,y-shiftY);
        // Nearest pixel centre, with a half-pixel footprint at the sensor edges.
        if (!(q.x>=-.5 && q.x<W-.5 && q.y>=camera.firstGroundRow-.5 && q.y<H-.5)) continue;
        int u=int(std::floor(q.x+.5)), v=int(std::floor(q.y+.5));
        source[y*width+x]=v*W+u;
    }
    // The map shading is the boundary of valid samples, not a second FOV.
    std::vector<V> right;
    for (int y=0;y<height;++y) {
        int lo=0, hi=width-1;
        while (lo<width && index(lo,y)<0) ++lo;
        if (lo==width) continue;
        while (hi>lo && index(hi,y)<0) --hi;
        footprint.push_back(metres(lo,y));
        right.push_back(metres(hi,y));
    }
    footprint.insert(footprint.end(),right.rbegin(),right.rend());
}

void GroundImage::remap(const unsigned char (&raw)[H][W]) {
    for (size_t i=0;i<source.size();i++) {
        const int k=source[i];
        gray[i]=k<0 ? 0 : raw[k/W][k%W];
    }
}

void Camera::capture(const Track &track, Pose rear,Noise noise,int frame) const {
    V f=rear.forward(), r=f.right();
    NoiseFrame lighting(noise,frame,frame*dt,track.w,track.h);
    for (int v=0;v<H;++v) for (int u=0;u<W;++u) {
        V q=ground[v][u];
        V p=rear.p+f*q.y+r*q.x;
        auto base=v<firstGroundRow?Track::ground:track.gray(p.x,p.y);
        mt9v03x_image[v][u]=noise==Noise::off?base:lighting.pixel(base,p.x,p.y);
    }
}

V Camera::pixel(double x, double y) const {
    if (view==CameraView::table) {
        // The current placeholder is identity. Also support future calibrated
        // tables, with a nearest-pixel lookup for the preview only.
        if (x>=0 && y>=0 && x<W && y<H &&
            camera_x[int(y)][int(x)]==int(x) && camera_y[int(y)][int(x)]==int(y)) return {x,y};
        double best=1e12;
        V result{-1,-1};
        for (int v=0;v<H;++v) for (int u=0;u<W;++u) {
            double dx=camera_x[v][u]-x, dy=camera_y[v][u]-y, d=dx*dx+dy*dy;
            if (d<best) { best=d; result={double(u),double(v)}; }
        }
        return best<16?result:V{-1,-1};
    }
    double dx=(x-cx)/cfg::mapScale-cfg::cameraRight;
    double dy=cfg::wheelbase+(reference-y)/cfg::mapScale-forwardOffset;
    double side=dx*look.x-dy*look.y, forward=dy*look.x+dx*look.y;
    double d=forward*cs+lens.height*sn;
    if (d<=0) return {-1,-1};
    return {cx+lens.fx*side/d,cy+lens.fy*(lens.height*cs-forward*sn)/d};
}

Simulation::Simulation(Track road,bool original,bool useReference,Noise mode)
    : Simulation(std::move(road),original?CameraView::table:CameraView::raised,useReference,mode) {}

Simulation::Simulation(Track road,CameraView view,bool useReference,Noise mode)
    : track(std::move(road)), reference(useReference), noise(mode) {
    if (!WITH_PROJECT && !reference) throw std::runtime_error("Project adapter not compiled");
    camera.configure(view);
    reset();
}

void Simulation::reset(Pose start) {
    if (!reference) controller_configure(tuning);
    pvc_reset(&trial);
    rear=gate=start;
    steer=0;
    frame=lost=laps=invalid=0;
    for (auto &a:wheelRoll) a=0;
    peakDeviation=distanceSinceGate=0;
    stopped=false;
    samples.clear();
    trail.clear();
    sense();
}

void Simulation::setSpeed(double metresPerSecond) {
    speed=std::clamp(std::round(metresPerSecond*10),1.,50.)/10.;
    // The speed on this row applies to the interval until the next frame.
    samples.back().speed=speed;
}

void Simulation::setNoise(Noise mode) {
    if (mode==noise) return;
    // Replace just this observation. Position, time, history and the steering
    // actuator are unchanged. This also works on the frame that triggered a stop.
    if (reference) trial=trialBefore;
    else controller_rewind_frame();
    noise=mode;
    lost=lostBefore;
    invalid-=!data.valid;
    bool manual=samples.back().manual;
    samples.pop_back();
    sense();
    if (manual) { samples.back().manual=true; samples.back().speed=0; }
}

void Simulation::sense() {
    camera.capture(track,rear,noise,frame);
    // Exactly the frame received by both controllers, including the same noise.
    camera.ipm.remap(mt9v03x_image);
    lostBefore=lost;
    if (reference) {
        trialBefore=trial;
        static_assert(int(W)==int(PVC_W) && int(H)==int(PVC_H));
        const PvcConfig cfgTrial={float(cfg::wheelbase),float(cfg::nominalRoadWidth),float(cfg::mapScale),
                                  float(cfg::steeringRatio),float(cfg::farPreview),float(cfg::nearPreview),float(dt)};
        int valid=pvc_step(&trial,&cfgTrial,mt9v03x_image,camera_x,camera_y);
        data={trial.left,trial.right,trial.path,trial.left_n,trial.right_n,
              trial.left_n,trial.right_n,trial.path_n,valid,trial.aim,-1,-1,
              trial.command_deg,trial.pure_deg,0,0,-1,{PVC_THRESHOLD,0,0},{},nullptr,nullptr,{}};
    } else data=controller_run();
    // Display buffers never replace mt9v03x_image or enter the steering loop.
    for (int y=0;y<H;++y) for (int x=0;x<W;++x)
        fixedImage[y][x]=mt9v03x_image[y][x]<data.thresholds.seed?0:255;
#if WITH_PROJECT
    if (hasLocalImage()) preview_adaptive(localImage,data.thresholds);
#endif
    lost=data.valid?0:lost+1;
    invalid+=!data.valid;
    stopped=lost*dt>=cfg::lostSeconds;
    if (trail.empty() || (trail.back()-rear.p).len()>.015) trail.push_back(rear.p);
    if (trail.size()>5000) trail.pop_front();
    double deviation=(track.closestPose(rear.p).p-rear.p).len();
    peakDeviation=std::max(peakDeviation,deviation);
    samples.push_back({frame,data.left_n,data.right_n,data.path_n,data.aim,data.valid,
        data.use_right,data.pwm,rear.p.x,rear.p.y,rear.a/rad,data.pure,data.servo,steer/rad,deviation,
        noise,data.starts,data.junction,speed,data.terms,data.thresholds});
    if (samples.size()>fps*600) samples.pop_front();
}

// Wheel phases are display-only. Integrate signed rolling distance at each axle.
void Simulation::roll(double ds,double da) {
    for (int i=0;i<4;++i) {
        double side=(i%2?1:-1)*cfg::trackWidth*.5;
        double angle=wheelAngle(i);
        double travel=(ds-side*da)*std::cos(angle)+(i<2?0:cfg::wheelbase*da*std::sin(angle));
        wheelRoll[i]=wrap(wheelRoll[i]+travel/cfg::tyreRadius);
    }
}

void Simulation::inspect(Pose next) {
    // Drive the camera pose directly. Run the usual vision and control pipeline
    // once per move, even after a loss, without applying steering or counting laps.
    next.p.x=std::clamp(next.p.x,0.,track.w);
    next.p.y=std::clamp(next.p.y,0.,track.h);
    samples.back().manual=true;
    samples.back().speed=(next.p-rear.p).len()/dt;
    steer=0;
    roll((next.p-rear.p).dot(next.forward()),wrap(next.a-rear.a));
    rear=next;
    ++frame;
    sense();
    samples.back().manual=true;
    samples.back().speed=0;
}

void Simulation::step() {
    if (stopped) return;
    // No ideal path is supplied to this model. On a lost frame the real
    // firmware does not write a new PWM, so keep its last command.
    double target=data.servo*cfg::steeringSign*cfg::steeringRatio*rad;
    double alpha=cfg::servoLag>0?1-std::exp(-dt/cfg::servoLag):1;
    steer+=(target-steer)*alpha;
    V old=rear.p;
    roll(speed*dt,speed*dt*std::tan(steer)/cfg::wheelbase);
    rear=rear.travel(speed*dt,std::tan(steer)/cfg::wheelbase);
    distanceSinceGate+=speed*dt;
    ++frame;
    V n=gate.forward();
    if ((old-gate.p).dot(n)<0 && (rear.p-gate.p).dot(n)>=0 &&
        std::abs((rear.p-gate.p).dot(n.right()))<track.width*.5 &&
        distanceSinceGate>track.length*.7) {
        ++laps;
        distanceSinceGate=0;
    }
    sense();
}

void Simulation::saveCSV(const std::filesystem::path &file) const {
    std::ofstream out(file);
    out.exceptions(std::ios::badbit | std::ios::failbit);
    out<<"frame,time_s,rear_x_m,rear_y_m,yaw_deg,ipts0_num,ipts1_num,rptsn_num,aim_idx,"
          "track_valid,track_right,pure_angle_deg,angle_deg,steer_clockwise_deg,pwm_duty,nearest_center_cm,"
          "noise_mode,left_tracer_called,right_tracer_called";
    if (!reference) {
        out<<",cross_state,aim_distance_m,far_ipts0_num,far_ipts1_num";
        for (auto name:{"near_left","near_right","far_left","far_right"})
            out<<','<<name<<"_id,"<<name<<"_u,"<<name<<"_v";
        out<<",ring_phase,ring_side,scan_row,ring_trial,seed_threshold,p_deg,i_deg,d_deg,build_id";
        for (const auto &p:params) out<<','<<p.key;
    }
    const bool hasManual=std::any_of(samples.begin(),samples.end(),[](const Sample &s){return s.manual;});
    if (hasManual) out<<",manual";
    out<<",speed_mps\n"<<std::fixed<<std::setprecision(5);
    for (auto &s:samples) {
        out<<s.frame<<','<<s.frame*dt<<','<<s.x<<','<<s.y<<','<<s.heading<<','<<s.left<<','
           <<s.right<<','<<s.path<<','<<s.aim<<','<<s.valid<<','<<s.rightSide<<','<<s.pure<<','
           <<s.servo<<','<<s.steer<<','<<s.pwm<<','<<s.deviation*100<<','<<noiseName(s.noise)<<','
           <<(s.starts<0?-1:s.starts&1)<<','<<(s.starts<0?-1:(s.starts>>1)&1);
        if (!reference) {
            auto &j=s.junction;
            out<<','<<(j.state==JUNCTION_IN?"CROSS_IN":j.state==JUNCTION_BEGIN?"CROSS_BEGIN":"CROSS_NONE")
               <<','<<j.aim_m<<','<<j.far_left_n<<','<<j.far_right_n;
            for (auto c:{j.near_left,j.near_right,j.far_left,j.far_right}) {
                V p=c.index<0?V{-1,-1}:camera.pixel(c.x,c.y);
                out<<','<<c.index<<','<<p.x<<','<<p.y;
            }
            static const char *phases[]={"NONE","BEGIN","IN","RUNNING","OUT","END"};
            out<<','<<(j.ring_phase>=0 && j.ring_phase<=5?phases[j.ring_phase]:"UNKNOWN")
               <<','<<(j.ring_phase?(j.ring_right?"RIGHT":"LEFT"):"")
               <<','<<j.scan_row<<','<<RING_TRIAL<<','<<s.thresholds.seed
               <<','<<s.terms.p<<','<<s.terms.i<<','<<s.terms.d<<','<<BUILD_ID;
            for (auto v:tuning.v) out<<','<<v;
        }
        if (hasManual) out<<','<<s.manual;
        out<<','<<s.speed<<'\n';
    }
    out.close();
}
