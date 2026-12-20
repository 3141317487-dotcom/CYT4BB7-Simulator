#pragma once
#include "ui.hpp"

// Small depth-buffered renderer. Everything uses the simulator's metres, +Y
// right and +Z up. The display never writes into the sensor or controller.
namespace scene {
using Color32=uint32_t;
struct D {
    double x=0,y=0,z=0;
    D operator+(D b) const {return {x+b.x,y+b.y,z+b.z};}
    D operator-(D b) const {return {x-b.x,y-b.y,z-b.z};}
    D operator*(double k) const {return {x*k,y*k,z*k};}
    double dot(D b) const {return x*b.x+y*b.y+z*b.z;}
    D cross(D b) const {return {y*b.z-z*b.y,z*b.x-x*b.z,x*b.y-y*b.x};}
    D unit() const {return *this*(1/std::sqrt(std::max(1e-20,dot(*this))));}
};
inline D lift(V p,double h=0) {return {p.x,p.y,h};}
inline Color32 shade(Color32 c,double light) {
    auto f=[&](int shift){return std::min(255,int(((c>>shift)&255)*light));};
    return 0xff000000u|(f(16)<<16)|(f(8)<<8)|f(0);
}
struct Projection {
    D eye,forward,right,down;
    double f=1;
    Projection(const App &a,double aspect) {
        auto &t=a.sim->track;
        bool chase=a.view==View::chase;
        auto &o=chase?a.chase:a.panorama;
        Pose car=a.showDemo?a.demo.head:a.sim->rear;
        double yaw=(chase?car.a-.77:-pi/2+.21)+o.azimuth;
        double pitch=(chase?27:55)*rad+o.elevation;
        D face=lift(direction(yaw)),up={0,0,1};
        right={-face.y,face.x,0};
        forward=face*std::cos(pitch)-up*std::sin(pitch);
        down=face*(-std::sin(pitch))-up*std::cos(pitch);
        f=1.19;
        D focus;
        double dist=.72;
        if (chase) focus=lift(car.p+car.forward()*(a.showDemo?0:.084),.146);
        else {
            focus={t.w*.5+o.shift.x,t.h*.5+o.shift.y,0};
            for(double x:{-.5,.5}) for(double y:{-.5,.5}) {
                D p={x*t.w,y*t.h,0};
                dist=std::max(dist,2.20*f*std::max(std::abs(p.dot(right))/aspect,
                                      std::abs(p.dot(down)))-p.dot(forward));
            }
        }
        eye=focus-forward*(dist/o.zoom);
    }
    D camera(D p) const {D v=p-eye;return {v.dot(right),v.dot(down),v.dot(forward)};}
    V floorPoint(V relative,double aspect) const {
        D d=forward*f+right*((relative.x-.5)*aspect)+down*(relative.y-.5);
        if (d.z>=-.00001) return {-100,-100};
        D p=eye-d*(eye.z/d.z);
        return {p.x,p.y};
    }
};

struct Renderer {
    int w=0,h=0;
    double focal=0;
    std::vector<Color32> colors,finished;
    std::vector<float> depth;
    Projection camera;
    D origin{},axisX{1,0,0},axisY{0,1,0};
    static constexpr D up{0,0,1};
    static constexpr double clip=.024;
    explicit Renderer(const Projection &p):camera(p){}
    void begin(int width,int height) {
        w=width*2;h=height*2;focal=camera.f*h;
        colors.resize(w*h);depth.assign(w*h,0);
        for(int i=0;i<h;++i)
            std::fill_n(&colors[i*w],w,shade(0xb7c7d7,.85+.14*i/h));
    }
    void resolve() {
        finished.resize(w*h/4);
        for(int y=0;y<h;y+=2) {
            auto a=&colors[y*w],b=a+w;
            auto out=&finished[y*w/4];
            for(int x=0;x<w;x+=2) {
                constexpr Color32 rb=0x00ff00ff,g=0x00ff00;
                auto sums=(a[x]&rb)+(b[x]&rb)+(a[x+1]&rb)+(b[x+1]&rb);
                auto greens=(a[x]&g)+(b[x]&g)+(a[x+1]&g)+(b[x+1]&g);
                *out++=0xff000000u|((sums>>2)&rb)|((greens>>2)&g);
            }
        }
    }
    D world(D p) const {return origin+axisX*p.x+axisY*p.y+up*p.z;}
    void frame(Pose p) {
        origin=lift(p.p);axisX=lift(p.forward());axisY=lift(p.forward().right());
    }
    D project(D p) const {return {w*.5+focal*p.x/p.z,h*.5+focal*p.y/p.z,1/p.z};}
    // Scanline interpolation of reciprocal depth; shadow layers use alpha.
    void raster(D a,D b,D c,Color32 color) {
        if (a.y>b.y) std::swap(a,b);
        if (b.y>c.y) std::swap(b,c);
        if (a.y>b.y) std::swap(a,b);
        if (c.y<=0 || a.y>=h || c.y-a.y<1e-7) return;
        D ac=(c-a)*(1/(c.y-a.y));
        auto half=[&](D p,D q){
            int top=std::max(0,int(std::ceil(p.y-.5))),bottom=std::min(h,int(std::ceil(q.y-.5)));
            if (bottom<=top) return;
            D pq=(q-p)*(1/(q.y-p.y));
            for (int y=top;y<bottom;++y) {
                D u=a+ac*(y+.5-a.y),v=p+pq*(y+.5-p.y);
                if(u.x>v.x) std::swap(u,v);
                int left=std::max(0,int(std::ceil(u.x-.5))),end=std::min(w,int(std::ceil(v.x-.5)));
                if(end<=left) continue;
                double step=(v.z-u.z)/(v.x-u.x);
                double z=u.z+step*(left+.5-u.x);
                int k=y*w+left;
                int alpha=color>>24;
                if (alpha==255) {
                    for (int x=left;x<end;++x,++k,z+=step) if(z>=depth[k]) {
                        depth[k]=float(z);colors[k]=color;
                    }
                } else {
                    for (int x=left;x<end;++x,++k,z+=step) if(z>=depth[k])
                        colors[k]=shade(colors[k],1-alpha/255.);
                }
            }
        };
        half(a,b);half(b,c);
    }
    void polygon(const D *vertices,int count,Color32 color) {
        D clipped[6];
        int n=0;
        D a=vertices[count-1];
        for(int i=0;i<count;++i) {
            D b=vertices[i];
            if ((a.z>=clip)!=(b.z>=clip)) clipped[n++]=project(a+(b-a)*((clip-a.z)/(b.z-a.z)));
            if(b.z>=clip) clipped[n++]=project(b);
            a=b;
        }
        for(int i=2;i<n;++i) raster(clipped[0],clipped[i-1],clipped[i],color);
    }
    void face(D a,D b,D c,D d,Color32 color,bool lit=true) {
        if (lit) {
            D n=(b-a).cross(c-a).unit();
            D normal=axisX*n.x+axisY*n.y+up*n.z;
            if (normal.dot(camera.eye-world(a))<0) normal=normal*(-1);
            double amount=.61+.19*normal.z+.39*std::max(0.,normal.dot({-.42,-.49,.76}));
            color=shade(color,amount);
        }
        D pts[4]={camera.camera(world(a)),camera.camera(world(b)),camera.camera(world(c)),camera.camera(world(d))};
        polygon(pts,4,color);
    }
    void block(D center,D ex,D ey,D ez,Color32 col) {
        D a=center-ex-ey-ez,b=a+ex*2,c=b+ey*2,d=a+ey*2,z=ez*2;
        face(a,b,c,d,col);face(a+z,b+z,c+z,d+z,col);
        face(a,b,b+z,a+z,col);face(b,c,c+z,b+z,col);
        face(c,d,d+z,c+z,col);face(d,a,a+z,d+z,col);
    }
    void box(D center,D size,Color32 col) {
        block(center,{size.x*.5,0,0},{0,size.y*.5,0},{0,0,size.z*.5},col);
    }
    void tube(D a,D b,double r,Color32 color,int steps=10,double endRadius=-1) {
        D f=(b-a).unit(),u=f.cross(std::abs(f.z)>.9?D{0,1,0}:up).unit(),v=f.cross(u);
        D prev=u;
        if(endRadius<0) endRadius=r;
        for(int i=1;i<=steps;++i) {
            double theta=i*2*pi/steps;
            D next=u*std::cos(theta)+v*std::sin(theta);
            face(a+prev*r,b+prev*endRadius,b+next*endRadius,a+next*r,color);
            face(a,a+prev*r,a+next*r,a,color);
            face(b,b+next*endRadius,b+prev*endRadius,b,color);
            prev=next;
        }
    }
    void shadow(double x,double y,double rx,double ry,int alpha) {
        D mid={x,y,.0025},prev=mid+D{rx,0,0};
        for(int i=1;i<=20;++i) {
            D next=mid+D{rx*std::cos(i*pi/10),ry*std::sin(i*pi/10),0};
            face(mid,prev,next,mid,Color32(alpha)<<24,false);prev=next;
        }
    }
    void ground(const Track &t) {
        frame({});
        auto tile=[&](double x,double y,double x2,double y2,double z,Color32 c){
            face({x,y,z},{x2,y,z},{x2,y2,z},{x,y2,z},c,false);
        };
        tile(-60,-60,60,60,-.019,0xffbdcbd5);
        for (int i=-12;i<=32;++i) {
            tile(i,-14,i+.006,34,-.017,0xffabbcc9);
            tile(-14,i,34,i+.006,-.017,0xffabbcc9);
        }
        tile(-.038,-.038,t.w+.038,t.h+.038,-.010,0xff8195a7);
        tile(-.012,-.012,t.w+.012,t.h+.012,-.006,0xff162b51);
        tile(0,0,t.w,t.h,0,0xff294e89);
        for (double x=.5;x<t.w;x+=.5) tile(x,0,x+.002,t.h,.0001,0xff315791);
        for (double y=.5;y<t.h;y+=.5) tile(0,y,t.w,y+.002,.0001,0xff315791);
        for(double y:{.018,t.h-.033}) {
            tile(.02,y,t.w-.02,y+.015,.0003,0xff7797c0);
            for(double x=.22;x<t.w-.22;x+=.18)
                tile(x,y,x+.084,y+.015,.0005,0xff284673);
        }
        for(double x:{.018,t.w-.033}) tile(x,.018,x+.015,t.h-.018,.0003,0xff7797c0);
        auto strip=[&](Pose start,double length,double curvature) {
            int n=curvature?int(std::ceil(length/.028)):1;
            V a=start.p,b=start.forward().right()*(t.width*.5);
            for (int i=1;i<=n;++i) {
                Pose next=start.travel(length*i/n,curvature);
                V c=next.p,d=next.forward().right()*(t.width*.5);
                face(lift(a-b,.001),lift(a+b,.001),lift(c+d,.001),lift(c-d,.001),0xfff4f6f9,false);
                a=c;b=d;
            }
        };
        for(const auto &e:t.road) strip(e.start,e.length,e.curvature);
        for(const auto &r:t.rings) strip(r.tangent.pose,2*pi*r.radius,r.side/r.radius);
        for(const auto &z:t.stripes) {
            frame(z.pose);
            for(int j=-int(t.width*10);j<=int(t.width*10);++j)
                tile(-.05,j*.05-.0125,.05,j*.05+.0125,.0015,0xff111928);
        }
        frame({});
    }
#include "car_model.inc"
};
} // namespace scene
