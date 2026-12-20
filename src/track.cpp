#include "track.hpp"
#include <fstream>
#include <sstream>
#include <stdexcept>

Pose Pose::travel(double distance, double k) const {
    if (std::abs(k) < 1e-10) return {p + forward()*distance, a};
    double next = a + k*distance;
    return {p + (forward() - direction(next)).right()*(1/k), wrap(next)};
}

Track::Track(const std::filesystem::path &file) {
    std::ifstream in(file);
    if (!in) throw std::runtime_error("Cannot open track");
    Pose cursor;
    bool started = false;
    int number = 0;
    auto require = [&](bool ok, const char *why){
        if (!ok) throw std::runtime_error("Line " + std::to_string(number) + ": " + why);
    };
    for (std::string line; std::getline(in, line);) {
        ++number;
        if (number == 1 && line.compare(0,3,"\xef\xbb\xbf")==0) line.erase(0,3);
        std::istringstream row(line.substr(0,line.find('#')));
        std::string op, extra;
        if (!(row >> op)) continue;
        auto get = [&]() {
            double x = 0;
            require(bool(row >> x) && std::isfinite(x), "expected a number");
            return x;
        };
        auto segment = [&](double d, double k){
            require(d > 0 && d < 100 && length+d < 300, "invalid length");
            road.push_back({cursor, length, d, k});
            cursor = cursor.travel(d,k);
            length += d;
        };
        if (op=="name") {
            std::getline(row >> std::ws, name);
            continue;
        } else if (op=="field") {
            w=get(); h=get();
            require(w>=2 && h>=2 && w<=20 && h<=20, "field size outside 2..20 m");
        } else if (op=="width") {
            width=get();
            require(width>=.45 && width<=1.2, "width outside 0.45..1.20 m");
        } else if (op=="start") {
            require(!started, "duplicate start");
            cursor.p={get(),get()};
            cursor.a=get()*rad;
            require(std::abs(cursor.a)<=2*pi, "start heading outside +/-360 degrees");
            started=true;
        } else {
            require(started, "missing start");
            if (op=="line") segment(get(),0);
            else if (op=="turn") {
                double r=get(), a=get();
                require(r>=.5 && std::abs(a)<=360, "turn needs radius >= 0.50 and angle within +/-360");
                segment(r*std::abs(a)*rad, (a>0?1:-1)/r);
            } else if (op=="zebra") stripes.push_back({cursor,length});
            else if (op=="cross") crossings.push_back({cursor,length});
            else if (op=="ring") {
                std::string side;
                row >> side;
                double r=get();
                require(r>=.5 && r<10, "ring radius outside 0.50..10 m");
                require(side=="left" || side=="right" || side=="both","ring left/right/both radius");
                if (side!="right") rings.push_back({{cursor,length},r,-1});
                if (side!="left") rings.push_back({{cursor,length},r,1});
            } else require(false,"unknown track command");
        }
        require(!(row>>extra),"unexpected argument");
    }
    require(!road.empty() && !name.empty() && length>1,"missing name or route");
    require((cursor.p-road.front().start.p).len()<.002 &&
            std::abs(wrap(cursor.a-road.front().start.a)) < .001, "route does not close");
    require(rings.size()<=16 && crossings.size()<=32 && stripes.size()<=8,"too many elements");
    paint();
}

Pose Track::at(double s) const {
    s=std::fmod(s,length);
    if (s<0) s+=length;
    for (auto &e:road)
        if (s<=e.s+e.length) return e.start.travel(s-e.s,e.curvature);
    return road.front().start;
}

double Track::nearest(V p) const {
    double best=1e9, s=0;
    for (const auto &e:road) {
        auto evaluate=[&](double ds) {
            V d=p-e.start.travel(ds,e.curvature).p;
            if (d.dot(d)<best) { best=d.dot(d); s=e.s+ds; }
        };
        V offset=p-e.start.p, f=e.start.forward();
        if (!e.curvature) {
            evaluate(std::clamp(offset.dot(f),0.,e.length));
        } else {
            V radius=f.right()*(-1/e.curvature), v=radius+offset;
            double a=std::atan2(radius.x*v.y-radius.y*v.x,radius.dot(v));
            if (a*e.curvature<0) a+=std::copysign(2*pi,e.curvature);
            double ds=a/e.curvature;
            if (ds<=e.length) evaluate(ds);
            else { evaluate(0); evaluate(e.length); }
        }
    }
    return s;
}

// Used for diagnostics and initial placement only. Never sent to the controller.
Pose Track::closestPose(V p) const {
    Pose best=at(nearest(p));
    for (const auto &ring:rings) {
        Pose base=ring.tangent.pose;
        V centre=base.p+base.forward().right()*(ring.radius*ring.side);
        V d=p-centre;
        double norm=d.len();
        if (norm>0 && std::abs(norm-ring.radius)<(best.p-p).len()) {
            best.p=centre+d*(ring.radius/norm);
            best.a=wrap(std::atan2(d.y,d.x)+ring.side*pi/2);
        }
    }
    return best;
}

// One fixed physical raster for the camera, with no GUI graphics on it.
// Pixel centres are (x+.5, y+.5) / ppm. Sweep round footprints in 5 mm steps.
void Track::paint() {
    nx=int(std::ceil(w*ppm)); ny=int(std::ceil(h*ppm));
    texture.assign(nx*ny,ground);
    double r=width*.5*ppm;
    auto stamp=[&](V p){
        V q=p*ppm;
        if (!(q.x>=r-.01 && q.x<=nx-r+.01 && q.y>=r-.01 && q.y<=ny-r+.01))
            throw std::runtime_error("Track goes outside field");
        for (int y=std::max(0,int(q.y-r)); y<ny && y+.5<=q.y+r; ++y) {
            double dy=y+.5-q.y;
            double dx=std::sqrt(std::max(0.0,r*r-dy*dy));
            int a=std::max(0,int(std::ceil(q.x-dx-.5)));
            int b=std::min(nx,int(std::floor(q.x+dx-.5))+1);
            if (b>a) std::fill(texture.begin()+y*nx+a,texture.begin()+y*nx+b,white);
        }
    };
    for (auto &e:road)
        for (double d=0; d<e.length; d+=1.0/ppm) stamp(e.start.travel(d,e.curvature).p);
    for (auto &ring:rings)
        for (double d=0; d<2*pi*ring.radius; d+=1.0/ppm)
            stamp(ring.tangent.pose.travel(d,ring.side/ring.radius).p);
    for (auto &stripe:stripes) {
        V f=stripe.pose.forward();
        for (int y=0;y<ny;++y) for (int x=0;x<nx;++x) {
            V d=V{(x+.5)/ppm,(y+.5)/ppm}-stripe.pose.p;
            double across=d.dot(f.right());
            if (std::abs(d.dot(f))<.05 && std::abs(across)<width*.5 &&
                std::abs(std::remainder(across,.05))<.0125-1e-8)
                texture[y*nx+x]=black;
        }
    }
}
