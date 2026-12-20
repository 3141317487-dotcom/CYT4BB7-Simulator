#pragma once
#include "track.hpp"
#include <array>
#include <iomanip>
#include <random>
#include <sstream>
#include <stdexcept>

// Coordinates use metres; all curves are tangent circular arcs. A trial is
// constructed without touching the active simulation or its camera buffers.
namespace courses {
struct Options {
    int style=1, crosses=2, singles=1;
    bool eight=false;
    unsigned seed=12345;
    std::string id() const {
        return std::to_string(seed)+"-"+std::to_string(style)+std::to_string(crosses)
               +std::to_string(singles)+(eight?"1":"0");
    }
};
struct Preview {
    std::string text;
    std::vector<Segment> road;
    std::vector<Ring> rings;
    std::vector<Marker> crosses;
    double length=0, w=0, h=0, minRadius=10;
};

namespace detail {
struct Route {
    Preview map;
    Pose pose;
    std::ostringstream script;
    int mirror;
    explicit Route(int sign):mirror(sign) {script<<std::setprecision(12);}
    void advance(double d,double k) {
        map.road.push_back({pose,map.length,d,k});
        map.length+=d;
        pose=pose.travel(d,k);
    }
    void line(double d) {
        if (d<1e-8) return;
        script<<"line "<<d<<"\n";
        advance(d,0);
    }
    void arc(double r,int degrees) {
        script<<"turn "<<r<<" "<<degrees*mirror<<"\n";
        map.minRadius=std::min(map.minRadius,r);
        advance(r*std::abs(degrees)*rad,(degrees>0?mirror:-mirror)/r);
    }
    void crossing() {
        script<<"cross\n";
        map.crosses.push_back({pose,map.length});
    }
    void island(double r,int side) {
        script<<"ring "<<(!side?"both":side*mirror==1?"right":"left")<<" "<<r<<"\n";
        for (int sign:{-1,1}) if (!side || side*mirror==sign)
            map.rings.push_back({{pose,map.length},r,sign});
        map.minRadius=std::min(map.minRadius,r);
    }
    bool finish(const Options &opt) {
        if (pose.p.len()>.00001 || std::abs(wrap(pose.a))>.00001) return false;
        // Measure actual extents; reject unintended contacts. The 5 mm margin
        // covers sampling error at the shortest allowed radius.
        V lo{},hi{};
        struct Sample {V p;double s;};
        std::vector<Sample> points;
        auto include=[&](V p) {
            lo.x=std::min(lo.x,p.x);hi.x=std::max(hi.x,p.x);
            lo.y=std::min(lo.y,p.y);hi.y=std::max(hi.y,p.y);
        };
        auto gap=[&](double a,double b) {
            double ds=std::abs(a-b);
            return std::min(ds,map.length-ds);
        };
        auto sameCross=[&](double a,double b) {
            for (size_t i=0;i<map.crosses.size();i+=2) {
                double s=map.crosses[i].s,t=map.crosses[i+1].s;
                if ((gap(a,s)<.69 && gap(b,t)<.69) || (gap(a,t)<.69 && gap(b,s)<.69)) return true;
            }
            return false;
        };
        constexpr double clearance=.605;
        for (auto &e:map.road) {
            int n=int(std::ceil(e.length/.035));
            for(int i=0;i<n;++i) {
                double d=e.length*i/n,s=e.s+d;
                V p=e.start.travel(d,e.curvature).p;
                include(p);
                for (auto &q:points) {
                    V delta=p-q.p;
                    if (delta.dot(delta)<clearance*clearance && gap(s,q.s)>.69 && !sameCross(s,q.s))
                        return false;
                }
                points.push_back({p,s});
            }
        }
        auto centre=[](const Ring &r) {
            auto p=r.tangent.pose;
            return p.p+p.forward().right()*(r.radius*r.side);
        };
        for (auto &r:map.rings) {
            V c=centre(r);
            include(c+V{r.radius,r.radius});include(c-V{r.radius,r.radius});
            for (auto &q:points) {
                // Only the intentional tangent straight is allowed near an island.
                if (gap(q.s,r.tangent.s)<r.radius+.50) continue;
                if ((c-q.p).len()<r.radius+clearance) return false;
            }
            for (auto &q:map.rings)
                if (r.tangent.s!=q.tangent.s && (c-centre(q)).len()<r.radius+q.radius+clearance) return false;
        }
        V shift={.36-lo.x,.36-lo.y};
        map.w=std::ceil((hi.x-lo.x+.72)*100)/100;
        map.h=std::ceil((hi.y-lo.y+.72)*100)/100;
        if (map.w>20 || map.h>20) return false;
        for(auto &e:map.road) e.start.p=e.start.p+shift;
        for(auto &r:map.rings) r.tangent.pose.p=r.tangent.pose.p+shift;
        for(auto &c:map.crosses) c.pose.p=c.pose.p+shift;
        std::ostringstream out;
        out<<std::setprecision(12)<<"name 随机 "<<opt.seed<<"\n# PVC generator v1  "<<opt.id()
           <<"\nfield "<<map.w<<" "<<map.h<<"\nwidth 0.45\nstart "<<shift.x<<" "<<shift.y<<" 0\n"<<script.str();
        map.text=out.str();
        return true;
    }
};

struct Part {
    double outer, inner, depth;
    int angle,side;
    double span() const {
        if (!angle) return 2*(outer+.53);
        return 2*((outer+inner)*std::sin(angle*rad)+depth*std::cos(angle*rad));
    }
    void draw(Route &r) const {
        if (!angle) {
            r.line(outer+.53);r.island(outer,side);r.line(outer+.53);
        } else {
            r.arc(outer,side*angle);r.line(depth);
            r.arc(inner,-2*side*angle);r.line(depth);r.arc(outer,side*angle);
        }
    }
};
struct Corner {
    double radius;
    bool cross;
    double inset() const {return cross?.52:radius;}
    void draw(Route &r) const {
        if (!cross) {r.arc(radius,90);return;}
        // A short 270 degree return uses the same centre twice, 90 degrees apart.
        // Even R=0.50 leaves 0.275 m straight beyond the 45 cm crossing.
        r.line(inset());r.crossing();r.line(radius);
        r.arc(radius,-270);
        r.line(radius);r.crossing();r.line(inset());
    }
};
} // namespace detail

inline Preview generate(const Options &o) {
    using namespace detail;
    if (o.crosses<0 || o.crosses>4 || o.singles<0 || o.singles>3 || o.style<0 || o.style>2)
        throw std::runtime_error("Invalid track options");
    std::mt19937 rng(o.seed);
    auto pick=[&](int low,int high){return low+int(rng()%unsigned(high-low+1));};
    auto sign=[&](){return pick(0,1)?1:-1;};
    auto order=[&](){
        std::array<int,4> seq={0,1,2,3};
        for(int i=3;i>0;--i) std::swap(seq[i],seq[pick(0,i)]);
        return seq;
    };
    Preview best;
    double bestScore=1e9;
    int candidates=0;
    for(int attempt=0;attempt<100;++attempt) {
        Route r(sign());
        Corner ends[4]{};
        auto indices=order();
        for(int i=0;i<4;++i) {
            bool cross=i<o.crosses;
            ends[indices[i]]={(cross?pick(50,58):pick(50,o.style?90:115))*.01,cross};
        }
        std::vector<Part> sides[4];
        indices=order();
        for (int i=0;i<o.singles+int(o.eight);++i)
            sides[indices[i]].push_back({.01*pick(50,64),0,0,0,o.eight && i==0?0:pick(0,2)?1:-1});
        indices=order();
        // Some layouts put successive bends on the two long sides.
        if (pick(0,1)) {
            indices[0]=2;indices[1]=0;indices[2]=pick(0,1)?1:3;indices[3]=4-indices[2];
        }
        int count=pick(1+o.style*2,2+o.style*2);
        for (int i=0;i<count;++i) {
            int k=indices[i%4];
            bool deep=o.style && pick(0,2)<o.style;
            int angle=deep?pick(74,105):pick(24,o.style?74:49);
            double a=pick(50,deep?62:82)*.01, b=pick(50,deep?63:85)*.01;
            double depth=deep?pick(0,angle>92?32:88)*.01:pick(0,20)*.01;
            int side=attempt>=30?-1:pick(0,3)?1:-1;
            if (!sides[k].empty() && sides[k].back().angle) side=-sides[k].back().side;
            Part bend{a,b,depth,angle,side};
            if (pick(0,1)) sides[k].push_back(bend);
            else sides[k].insert(sides[k].begin(),bend);
        }
        double need[4]{},axis[2]={pick(500,620)*.01,pick(320,446)*.01};
        for (int i=0;i<4;++i) {
            double d=ends[(i+3)%4].inset()+ends[i].inset()+(i?0:1.35);
            for(auto &p:sides[i]) d+=p.span();
            need[i]=d;
            axis[i%2]=std::max(axis[i%2],d+.12*(sides[i].size()+1)+.01*pick(0,46));
        }
        for(int i=0;i<4;++i) {
            if (i==0) r.line(1.35);
            double room=axis[i%2]-need[i];
            int slots=int(sides[i].size())+1;
            for(auto &part:sides[i]) {
                double gap=.12+(room-.12*slots)/slots*pick(40,145)*.01;
                r.line(gap);room-=gap;--slots;
                part.draw(r);
            }
            r.line(room);
            ends[i].draw(r);
        }
        if (!r.finish(o)) continue;
        // Prefer compact layouts that make good use of the landscape map panel.
        double score=r.map.w*r.map.h+std::max(0.,r.map.h-r.map.w)*6;
        if (score<bestScore) {bestScore=score;best=std::move(r.map);}
        if (++candidates==5) break;
    }
    if (candidates) return best;
    throw std::runtime_error("Track generation failed; try another seed");
}
} // namespace courses
