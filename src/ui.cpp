#include "ui.hpp"
#include "scene3d.hpp"
#include "scope.hpp"
#include <cstdarg>
#include <fstream>
#include <array>

using namespace Gdiplus;
using std::wstring;

std::wstring wide(const std::string &text) {
    int n=MultiByteToWideChar(CP_UTF8,0,text.c_str(),-1,nullptr,0);
    if (!n) return L"";
    std::wstring out(n,0);
    MultiByteToWideChar(CP_UTF8,0,text.c_str(),-1,out.data(),n);
    out.pop_back();
    return out;
}

namespace {
using Ink=uint32_t;
constexpr Ink bg=0xfff1f5f8, paper=0xffffffff, ink=0xff172c3c, muted=0xff607487,
    hair=0xffdce4eb, teal=0xff007b73, mint=0xffdef5ef, navy=0xff344973,
    leftColor=0xfffc5248, rightColor=0xff13bd7e, blue=0xff079fda, yellow=0xffffbf25,
    orange=0xfff68422, dark=0xff14263f, violet=0xff9749ed;
wstring fmt(const wchar_t *pattern,...) {
    wchar_t result[256]{};
    va_list args;
    va_start(args,pattern);
    std::vswprintf(result,256,pattern,args);
    va_end(args);
    return result;
}
PointF point(V v) { return PointF(float(v.x),float(v.y)); }
RectF rect(Box b) { return {b.x,b.y,b.w,b.h}; }
struct Canvas {
    Graphics &g;
    Layout &layout;
    const App &app;
    const Simulation &sim;

    void fill(Box b,Ink c) {
        SolidBrush brush{Color(c)};
        g.FillRectangle(&brush,rect(b));
    }
    void panel(Box b,float r,Ink c,Ink outline=0) {
        GraphicsPath p;
        p.AddArc(b.x,b.y,r*2,r*2,180.f,90.f);
        p.AddArc(b.x+b.w-r*2,b.y,r*2,r*2,270.f,90.f);
        p.AddArc(b.x+b.w-r*2,b.y+b.h-r*2,r*2,r*2,0.f,90.f);
        p.AddArc(b.x,b.y+b.h-r*2,r*2,r*2,90.f,90.f);
        p.CloseFigure();
        SolidBrush brush{Color(c)};
        g.FillPath(&brush,&p);
        if (outline) {
            Pen pen(Color(outline),1.f);
            g.DrawPath(&pen,&p);
        }
    }
    void dot(V v,double radius,Ink c,Ink outside=0,float thickness=1.5f) {
        RectF bounds(float(v.x-radius),float(v.y-radius),float(radius*2),float(radius*2));
        SolidBrush brush{Color(c)};
        g.FillEllipse(&brush,bounds);
        if (outside) {
            Pen pen(Color(outside),thickness);
            g.DrawEllipse(&pen,bounds);
        }
    }
    void path(const std::vector<PointF> &points,Ink c,float thickness=1.6f) {
        if (points.size()<2) return;
        Pen pen(Color(c),thickness);
        pen.SetLineJoin(LineJoinRound);
        pen.SetLineCap(LineCapRound,LineCapRound,DashCapRound);
        g.DrawLines(&pen,points.data(),int(points.size()));
    }
    void line(V a,V b,Ink c,float width=1.6f) { path({point(a),point(b)},c,width); }
    void label(Box b,const wstring &s,float size=15,Ink c=ink,bool bold=false,
               StringAlignment align=StringAlignmentNear,bool number=false) {
        Font font(number?L"Consolas":L"Microsoft YaHei UI",size,
                  bold?FontStyleBold:FontStyleRegular,UnitPixel);
        StringFormat format(StringFormat::GenericTypographic());
        format.SetFormatFlags(StringFormatFlagsNoWrap);
        format.SetTrimming(StringTrimmingEllipsisCharacter);
        format.SetAlignment(align);
        format.SetLineAlignment(StringAlignmentCenter);
        SolidBrush brush{Color(c)};
        g.DrawString(s.c_str(),-1,&font,rect(b),&format,&brush);
    }
    void center(Box b,const wstring &s,float size=15,Ink c=ink,bool bold=false) {
        label(b,s,size,c,bold,StringAlignmentCenter);
    }
    void icon(Action op,float x,float y,Ink c) {
        auto triangle=[&](float a){
            PointF p[3]={{a-4,y-7},{a+6,y},{a-4,y+7}};
            SolidBrush brush{Color(c)};
            g.FillPolygon(&brush,p,3);
        };
        switch (op) {
        case Action::play:
            if (app.running) {
                fill({x-6,y-7,4,14},c); fill({x+2,y-7,4,14},c);
            } else triangle(x);
            break;
        case Action::step:
            triangle(x-2); line({x+6,y-6},{x+6,y+6},c,2); break;
        case Action::reset: case Action::reload: {
            Pen pen(Color(c),1.9f);
            g.DrawArc(&pen,x-7,y-7,14.f,14.f,215.f,300.f);
            path({{x-6,y-9},{x-6,y-3},{x,y-3}},c,1.9f); break;
        }
        case Action::prev: case Action::next: {
            float d=op==Action::prev?-1:1;
            path({{x-3*d,y-6},{x+3*d,y},{x-3*d,y+6}},c,2); break;
        }
        case Action::exportCsv:
            line({x,y-8},{x,y+3},c);
            path({{x-4,y-1},{x,y+3},{x+4,y-1}},c);
            path({{x-7,y+3},{x-7,y+7},{x+7,y+7},{x+7,y+3}},c); break;
        default: break;
        }
    }
    void button(Box b,const wstring &s,Action op,bool symbol=false,bool active=false,
                bool accent=false,float size=15) {
        layout.targets.push_back({b,op});
        bool hot=app.hover==op;
        Ink c=accent?paper:(hot||active?teal:ink);
        panel(b,8,accent?(hot?0xff006960:teal):(active?mint:(hot?0xffeffaf9:paper)),
              accent?0:(hot?0xff60bdb4:active?0xffbee4db:hair));
        if (symbol) {
            icon(op,s.empty()?b.x+b.w*.5f:b.x+21,b.y+b.h*.5f,c);
            b.x+=21; b.w-=21;
        }
        if (!s.empty()) center(b,s,size,c,accent||active);
    }
    void header() {
        fill({0,0,1280,70},paper);
        fill({0,69,1280,1},hair);
        panel({22,15,40,40},11,teal);
        path({{32,45},{32,31},{33,27},{36,25},{47,25},{50,27},{51,31},
              {50,34},{47,36},{41,36},{39,38},{39,44},{51,44}},paper,3.3f);
        dot({51,44},3.4,yellow);
        label({75,10,140,50},L"CYT4BB7",23,ink,true);
        using A=Action;
        auto nav=[&](float x,float w,const wchar_t *name,A op,Page page){
            bool active=app.page==page || (page==Page::map && app.page==Page::generator) || (page==Page::tune && app.page==Page::profiles);
            Box tab{x,14,w,42};
            layout.targets.push_back({tab,op});
            if (active || app.hover==op) panel(tab,8,active?mint:bg);
            center(tab,name,15,active?teal:ink,active);
        };
        nav(210,74,L"赛道",A::mapPage,Page::map);
        if (WITH_PROJECT) nav(289,110,app.pending()?L"调参 ·":L"调参",A::tunePage,Page::tune);
        nav(404,70,L"监视",A::scopePage,Page::scope);
        nav(479,70,L"构建",A::buildPage,Page::build);
        fill({201,24,1,22},hair);
        if (app.page==Page::build || app.page==Page::profiles || app.page==Page::generator) {
            panel({576,18,130,34},9,app.running?mint:bg);
            center({576,18,130,34},app.compiling?L"任务进行中":app.running?L"仿真运行中":L"仿真已暂停",14,app.running?teal:muted,true);
            label({722,14,355,42},app.page==Page::generator?L"赛道生成    /    PVC":app.page==Page::profiles?L"参数管理    /    本机仿真":L"构建与下载    /    CYT4BB7",14,muted,false,StringAlignmentFar);
            if (!app.compiling) button({1100,15,158,40},L"返回赛道",A::mapPage);
            return;
        }
        bool warning=!app.showDemo && !sim.data.valid;
        wstring state=app.patrol?(warning?L"巡视丢线":L"巡视中"):app.done()?(app.showDemo?L"示意结束":L"丢线暂停"):
                      warning?L"丢线":app.running?L"运行中":L"已暂停";
        Ink dotColor=warning?0xffc85719:(app.running||app.patrol?teal:muted);
        panel({560,19,96,32},16,warning?0xffffebdd:(app.running||app.patrol)?mint:bg);
        dot({573,35},4,dotColor);
        label({584,19,71,32},state,14,dotColor,true);
        button({665,14,114,42},app.patrol?L"自动循迹":app.done()?L"重新开始":app.running?L"暂停":L"开始",
               A::play,true,false,true,15);
        button({786,14,89,42},L"单步",A::step,true,false,false,14);
        button({882,14,90,42},L"复位",A::reset,true,false,false,14);
        if (!app.showDemo)
            button({979,14,93,42},app.patrol?L"退出巡视":L"自由巡视",A::patrol,false,app.patrol,false,14);
        if (app.patrol) {
            if (!sim.reference) button({1079,14,78,42},L"起扫线",A::scanOverlay,false,app.showScan(),false,14);
        } else button({1079,14,78,42},fmt(L"%g×",app.rate()),A::pace,false,false,false,14);
        if (!app.showDemo) button({1164,14,96,42},L"导出 CSV",A::exportCsv,true,false,false,13);
    }
    void car(Pose carPose,bool trailer=false,double steer=0) {
        auto saved=g.Save();
        V p=layout.corner+carPose.p*layout.ppm;
        g.TranslateTransform(float(p.x),float(p.y));
        g.RotateTransform(float(carPose.a/rad));
        float unit=float(layout.ppm*.01);
        g.ScaleTransform(unit,unit);
        Ink body=trailer?0xff30d4c0:orange;
        float half=trailer?6.0f:float((cfg::wheelbase*100+5)*.5);
        float wheel=float(cfg::trackWidth*50);
        panel({-half-1,-8,2*half+2,18},4,0x55203350);
        for (int side:{-1,1}) {
            for (float longitudinal:{-half+2.5f,half-2.5f}) {
                auto beforeWheel=g.Save();
                g.TranslateTransform(trailer?0:longitudinal,wheel*side);
                if (longitudinal>0 && !trailer) g.RotateTransform(float(steer/rad));
                panel({-3.3f,-1.7f,6.6f,3.4f},.8f,dark);
                g.Restore(beforeWheel);
                if (trailer) break;
            }
        }
        panel({-half,-6.8f,half*2,13.6f},2.4f,body,dark);
        if (!trailer) {
            panel({-6,-5,9,10},2,dark);
            fill({0,-4,1.4f,8},0xff7693a8);
            path({{5,-3},{8,0},{5,3}},paper,1.7f);
            fill({-half,-4,1.7f,8},0xffcc461d);
        } else {
            panel({-3,-4,6,8},1,dark);
            dot({1,0},1.6,paper);
        }
        g.Restore(saved);
    }

    void cornerMark(V p,bool distant) {
        if (distant) {
            auto saved=g.Save();
            g.TranslateTransform(float(p.x),float(p.y));
            g.RotateTransform(45);
            fill({-5,-5,10,10},dark);
            fill({-4,-4,8,8},violet);
            fill({-1.5f,-1.5f,3,3},paper);
            g.Restore(saved);
        } else {
            // A hollow ring leaves a coincident far corner visible.
            dot(p,7.3,orange,dark,1.4f);
            dot(p,3.6,paper);
        }
    }
    template<class Project>
    void drawCorners(Project project) {
        if (sim.reference) return;
        auto &j=sim.data.junction;
        for (bool distant:{false,true}) {
            for (auto c:{distant?j.far_left:j.near_left,distant?j.far_right:j.near_right}) {
                if (c.index<0) continue;
                V p=project(c);
                if (std::isfinite(p.x) && std::isfinite(p.y)) cornerMark(p,distant);
            }
        }
    }
    void junctionInfo() {
        auto &j=sim.data.junction;
        auto id=[](Corner c){return c.index<0?wstring(L"—"):fmt(L"%d",c.index);};
        const wchar_t *phases[]={L"",L"准备",L"入环",L"环内",L"出环",L"收尾"};
        bool ring=j.ring_phase>0 && j.ring_phase<=5;
        bool active=j.state!=JUNCTION_NONE || ring;
        panel({36,644,110,30},8,active?mint:bg);
        center({36,644,110,30},ring?wstring(j.ring_right?L"右环 · ":L"左环 · ")+phases[j.ring_phase]:
               j.state==JUNCTION_IN?L"十字内":j.state==JUNCTION_BEGIN?
               L"十字准备":L"常规循迹",14,active?teal:muted,true);
        cornerMark({170,659},false);
        label({184,643,151,32},L"近角   左 "+id(j.near_left)+L"   右 "+id(j.near_right),14);
        cornerMark({349,659},true);
        label({363,643,151,32},L"远角   左 "+id(j.far_left)+L"   右 "+id(j.far_right),14);
        label({525,643,149,32},ring?fmt(L"起扫行  %d",j.scan_row):
              fmt(L"远线点  %d / %d",j.far_left_n,j.far_right_n),14,muted);
        label({673,643,112,32},fmt(L"预瞄 %.2f m",j.aim_m),14,muted,false,StringAlignmentFar);
    }
#include "workbench.inc"
    void drawRoad(const std::vector<Segment> &segments,const std::vector<Ring> &rings,double width) {
        double k=layout.ppm;
        auto world=[&](V p){return layout.corner+p*k;};
        std::vector<PointF> route;
        for (auto &e:segments) {
            int n=e.curvature==0?1:int(std::ceil(e.length/.035));
            for (int i=0;i<n;++i)
                route.push_back(point(world(e.start.travel(i*e.length/n,e.curvature).p)));
        }
        route.push_back(route[0]);
        float thickness=float(k*width);
        path(route,paper,thickness);
        Pen road(Color(paper),thickness);
        for (auto &r:rings) {
            Pose base=r.tangent.pose;
            V p=world(base.p+base.forward().right()*(r.radius*r.side));
            double radius=r.radius*k;
            g.DrawEllipse(&road,RectF(float(p.x-radius),float(p.y-radius),float(2*radius),float(2*radius)));
        }
    }
#include "generator_ui.inc"
    void views(Box b) {
        using A=Action;
        float y=b.y+b.h+8;
        const wchar_t *names[]={L"俯视",L"3D 跟车",L"3D 全景",L"车载"};
        for (int i=0;i<(app.showDemo?3:4);++i) {
            button({36.f+86*i,y,80,32},names[i],Action(int(A::topView)+i),false,
                   i==int(app.view),false,14);
        }
        if (app.spatial()) {
            label({391,y,299,32},app.view==View::orbit?L"拖动旋转   右键平移   滚轮缩放":L"拖动环视   滚轮缩放   V 切换视角",
                  13,muted,false,StringAlignmentFar);
            button({702,y,84,32},L"回正视角",A::resetView,false,false,false,13);
        } else label({392,y,393,32},app.view==View::sensor?L"相机原图  ·  188 × 120  ·  与算法输入一致":
                  L"V 切换视角    ·    "+fmt(L"%g × %g m",sim.track.w,sim.track.h),13,muted,false,StringAlignmentFar);
    }
    void perspective(Box b) {
        if (app.view==View::sensor) {
            panel(b,8,dark);
            float scale=std::min(b.w/W,b.h/H);
            imageFrame({b.x+(b.w-scale*W)*.5f,b.y+(b.h-scale*H)*.5f,W*scale,H*scale},mt9v03x_image);
            return;
        }
        layout.targets.push_back({b,Action::canvas3d});
        int width=std::clamp(int(layout.scale*b.w),520,860);
        int height=int(std::round(width*b.h/b.w));
        scene::Projection camera(app,b.w/b.h);
        static thread_local scene::Renderer renderer(camera);
        renderer.camera=camera;
        renderer.render(app,width,height);
        Bitmap bmp(width,height,width*4,PixelFormat32bppPARGB,reinterpret_cast<BYTE*>(renderer.finished.data()));
        auto saved=g.Save();
        g.SetInterpolationMode(InterpolationModeBilinear);
        g.SetPixelOffsetMode(PixelOffsetModeHalf);
        g.DrawImage(&bmp,rect(b),0.f,0.f,float(width),float(height),UnitPixel);
        g.Restore(saved);
    }
    void map() {
        const Track &t=sim.track;
        panel({20,86,782,604},14,paper,hair);
        button({36,97,34,34},L"",Action::prev,true);
        center({76,95,156,38},fmt(L"%02d   ",int(app.index+1))+wide(t.name),17,ink,true);
        button({238,97,34,34},L"",Action::next,true);
        button({284,97,88,34},L"重载",Action::reload,true,false,false,14);
        if (Demo::supported(t)) button({384,97,112,34},
            app.showDemo?L"返回循迹":L"双车示意",Action::demo,false,app.showDemo,false,14);
        bool diagnostic=!app.showDemo && !sim.reference;
        bool twin=Demo::supported(t);
        if (diagnostic && !app.patrol) button({twin?505.f:384.f,97,111,34},L"角点暂停",Action::cornerPause,
                               false,app.pauseOnCorners,false,14);
        button({676,97,110,34},L"随机赛道  G",Action::generator,false,true,false,14);
        float infoX=diagnostic && twin && !app.patrol?618.f:twin?505.f:diagnostic && !app.patrol?500.f:384.f;
        if (app.patrol) {
            label({infoX,95,667-infoX,38},fmt(L"X %.2f   Y %.2f   %+.0f°",sim.rear.p.x,sim.rear.p.y,wrap(sim.rear.a)/rad),
                  13,teal,true,StringAlignmentFar);
        } else if (infoX<610) label({infoX,95,667-infoX,38},diagnostic?fmt(L"后轴偏差 %.1f cm",sim.samples.back().deviation*100):
              fmt(L"%g × %g m",t.w,t.h),14,muted,false,StringAlignmentFar);
        if (diagnostic) junctionInfo();
        Box b{36,142,750,diagnostic?448.f:489.f};
        layout.viewport=b;
        views(b);
        if (app.view!=View::top) {perspective(b);return;}
        panel(b,9,navy);
        double k=std::min((b.w-4)/t.w,(b.h-4)/t.h);
        layout.ppm=k;
        layout.corner=V{b.x+(b.w-k*t.w)*.5,b.y+(b.h-k*t.h)*.5};
        auto world=[&](V p){ return layout.corner+p*k; };
        auto saved=g.Save();
        g.SetClip(rect({b.x+2,b.y+2,b.w-4,b.h-4}));
        for (double x=.5;x<t.w;x+=.5)
            line(world({x,0}),world({x,t.h}),0x0dffffff,.9f);
        for (double y=.5;y<t.h;y+=.5)
            line(world({0,y}),world({t.w,y}),0x0dffffff,.9f);
        for (int x=1;x<t.w;++x) for (int y=1;y<t.h;++y)
            dot(world({double(x),double(y)}),1.25,0x24ffffff);
        drawRoad(t.road,t.rings,t.width);
        for (auto &z:t.stripes) {
            auto temp=g.Save();
            V p=world(z.pose.p);
            g.TranslateTransform(float(p.x),float(p.y));
            g.RotateTransform(float(z.pose.a/rad));
            for (int i=-int(t.width*10);i<=int(t.width*10);++i)
                fill({float(-k*.05),float((i*.05-.0125)*k),float(k*.10),float(k*.025)},dark);
            g.Restore(temp);
        }
        if (app.showDemo) {
            if (app.demo.connected) line(world(app.demo.head.p),world(app.demo.trailer.p),dark,4);
            car(app.demo.trailer,true);
            car(app.demo.head);
        } else {
            layout.targets.push_back({b,Action::place});
            std::vector<PointF> trace;
            for (auto &p:sim.trail) trace.push_back(point(world(p)));
            path(trace,0xffcb7917,3.8f);
            path(trace,0xffffbf2f,2.2f);
            V f=sim.rear.forward();
            auto local=[&](V q){ return world(sim.rear.p+f*q.y+f.right()*q.x); };
            std::vector<PointF> cone;
            for (V p:sim.camera.ipm.footprint) cone.push_back(point(local(p)));
            if (cone.size()>=3) {
                SolidBrush glow(Color(0x2020c8b7));
                g.FillPolygon(&glow,cone.data(),int(cone.size()));
                cone.push_back(cone.front());
                path(cone,0x8138c2b9,1.1f);
            }
            auto calibrated=[&](double x,double y) {
                return local({(x-camera_x[int(.78f*H)][W/2])/cfg::mapScale,
                    cfg::wheelbase+(camera_y[int(.78f*H)][W/2]-y)/cfg::mapScale});
            };
            if (sim.data.valid) {
                auto p=sim.data.path[sim.data.aim];
                V goal=calibrated(p[0],p[1]);
                line(world(sim.rear.p),goal,teal,1.5f);
                dot(goal,4,yellow,dark);
            }
            drawCorners([&](Corner c){ return calibrated(c.x,c.y); });
            car(sim.rear.travel(cfg::wheelbase*.5),false,sim.steer);
        }
        g.Restore(saved);
    }
    void metrics() {
        panel({20,704,782,108},14,paper,hair);
        int frame=app.showDemo?app.demoFrame:sim.frame;
        auto stat=[&](float x,float width,const wstring &title,const wstring &value){
            label({x,718,width,24},title,14,muted);
            label({x,742,width,38},value,24,ink,true,StringAlignmentNear,true);
        };
        stat(40,132,L"仿真时间",fmt(L"%.2f s",frame*dt));
        stat(175,98,L"图像帧",fmt(L"%d",frame));
        if (app.showDemo) {
            stat(334,212,L"拖挂车计时示意",fmt(L"%.2f s",app.demo.seconds));
            label({552,725,225,48},app.demo.connected?L"已连接 · 协同行驶":L"尚未连接",17,teal,true);
        } else {
            center({277,718,164,24},app.patrol?L"巡视速度 (m/s)  ↑ ↓":L"车速 (m/s)   ↑ ↓",14,muted);
            button({277,744,34,34},L"−",Action::slower,false,false,false,20);
            label({311,742,96,38},fmt(L"%.1f",app.patrol?app.patrolSpeed:sim.speed),24,teal,true,StringAlignmentCenter,true);
            button({407,744,34,34},L"+",Action::faster,false,false,false,20);
            stat(474,134,app.patrol?L"算法指令":L"舵机偏角",fmt(L"%+.2f°",std::abs(sim.data.servo)<.005 ? 0.:sim.data.servo));
            Box graph{618,727,163,45};
            fill({graph.x,graph.y+graph.h*.5f,graph.w,1},hair);
            std::vector<PointF> curve;
            double graphRange=sim.reference?15.:std::max(15.,double(sim.tuning.v[T_LIMIT]));
            for (auto it=sim.samples.rbegin();it!=sim.samples.rend() && curve.size()<fps*3;++it) {
                float x=graph.x+graph.w-float(curve.size())*graph.w/(3*fps);
                curve.push_back({x,float(graph.y+graph.h*.5-it->servo*graph.h/(2*graphRange))});
            }
            path(curve,teal,2.2f);
            if (!curve.empty()) dot({curve[0].X,curve[0].Y},3,teal);
        }
        if (app.patrol) {
            label({40,780,748,25},app.view!=View::top?L"W / S 前后    A / D 转向    Q / E 横移    Shift 慢移    V 切视角    M 退出    空格自动循迹":L"W / S 前后    A / D 转向    Q / E 横移    Shift 慢移    点击地图摆车    M 退出    空格自动循迹",14,teal,true);
        } else if (app.showDemo) {
            label({40,781,545,22},L"几何路线示意，未运行车辆控制算法",13,muted);
        } else {
            label({40,781,323,22},app.page==Page::map?(app.view==View::top?L"空格 启停    → 单步    R 复位    点击赛道摆车":L"空格 启停    → 单步    M 巡视    V 切换视角"):
                  fmt(L"%02d  %ls    /    后轴偏差 %.1f cm",int(app.index+1),wide(sim.track.name).c_str(),sim.samples.back().deviation*100),13,muted);
            label({371,781,120,22},fmt(L"累计丢线 %d 帧",sim.invalid),13,sim.invalid?0xffbd5114:muted);
            label({500,781,154,22},fmt(L"最大偏差 %.1f cm",100*sim.peakDeviation),13,
                  sim.peakDeviation>sim.track.width*.5?leftColor:muted);
            label({654,781,128,22},sim.track.rings.empty()?fmt(L"已完成 %d 圈",sim.laps):
                 L"环岛练习 · 不计成绩",13,muted,false,StringAlignmentFar);
        }
    }
    void imageFrame(Box b,const unsigned char *image,int width,int height) {
        auto saved=g.Save();
        g.SetClip(rect(b));
        std::vector<uint32_t> pixels(width*height);
        for (int i=0;i<width*height;i++) pixels[i]=0xff000000u+0x10101u*image[i];
        Bitmap bmp(width,height,4*width,PixelFormat32bppPARGB,reinterpret_cast<BYTE*>(pixels.data()));
        g.SetInterpolationMode(InterpolationModeNearestNeighbor);
        g.SetPixelOffsetMode(PixelOffsetModeHalf);
        g.DrawImage(&bmp,rect(b),0.f,0.f,float(width),float(height),UnitPixel);
        g.Restore(saved);
    }
    void imageFrame(Box b,const unsigned char image[][W]) {
        imageFrame(b,reinterpret_cast<const unsigned char*>(image),W,H);
    }
    void locator(V p) {
        for (auto color:{dark,yellow}) {
            float width=color==dark?3.5f:1.6f;
            for (V d:{V{1,0},V{0,1},V{-1,0},V{0,-1}})
                line(p+d*4,p+d*11,color,width);
        }
    }
    void inverse() {
        using Grid=GroundImage;
        const auto &ipm=sim.camera.ipm;
        const auto &d=sim.data;
        constexpr Box b=Layout::ipmBox;
        panel({20,86,782,604},14,paper,hair);
        label({42,96,110,40},L"逆透视",20,ink,true);
        label({139,96,338,40},fmt(L"%d × %d   /   %g px/m   /   最近邻",Grid::width,Grid::height,cfg::mapScale),14,muted);
        button({513,100,118,34},app.showPoints?L"隐藏点集":L"显示点集",Action::ipmPoints,false,app.showPoints,false,14);
        button({641,100,138,34},L"导出同帧图像",Action::exportPair,false,false,false,14);
        imageFrame(b,ipm.gray.data(),Grid::width,Grid::height);
        auto saved=g.Save();
        g.SetClip(rect(b));
        auto at=[&](V q){return V{b.x+(q.x+.5)*b.w/Grid::width,b.y+(q.y+.5)*b.h/Grid::height};};
        auto mark=[&](V q,Ink color,bool aim=false) {
            if (!(q.x>=-.5 && q.x<Grid::width-.5 && q.y>=-.5 && q.y<Grid::height-.5) ||
                ipm.index(int(q.x+.5),int(q.y+.5))<0) return;
            if (aim) dot(at(q),5.5,yellow,dark);
            else dot(at(q),2,color);
        };
        if (app.showPoints) {
            auto edge=[&](const int pts[][2],int n,Ink color){
                for (int i=0;i<n;++i) {
                    int u=pts[i][0], v=pts[i][1];
                    if (u<0 || u>=W || v<sim.camera.firstGroundRow || v>=H) continue;
                    mark(ipm.fromPlane(camera_x[v][u],camera_y[v][u]),color);
                }
            };
            edge(d.left,d.left_n,leftColor);
            edge(d.right,d.right_n,rightColor);
            edge(d.far_left,d.junction.far_left_n,violet);
            edge(d.far_right,d.junction.far_right_n,violet);
            for (int i=0;i<d.path_n;i++)
                mark(ipm.fromPlane(d.path[i][0],d.path[i][1]),blue,d.valid && i==d.aim);
        }
        int x=app.probeX,y=app.probeY,k=ipm.index(x,y);
        if (x>=0) locator(at({double(x),double(y)}));
        g.Restore(saved);
        if (k>=0) {
            V m=ipm.metres(x,y);
            label({43,618,738,28},fmt(L"俯视 (%d, %d)    ←    原图 (%d, %d)       灰度 %d       横向 %+.1f cm     前方 %.1f cm",
                  x,y,k%W,k/W,int(ipm.gray[y*Grid::width+x]),100*m.x,100*m.y),14,teal,true);
        } else label({43,618,738,28},x<0?L"鼠标移入俯视图，查看对应的相机像素、灰度和相对后轴的位置。":
                       L"此处在相机视野外，没有对应的原图像素。",14,teal,true);
        label({43,648,740,26},fmt(L"第 %d 帧    /    机高 %.0f cm    /    俯角 %.0f°    /    黑色区域为视野外填充",
              sim.frame,100*sim.camera.lens.height,sim.camera.lens.pitchDeg),13,muted);
    }

    void processedFrame(Box b) {
        // Only the threshold preview and actual returned points go here.
        imageFrame(b,app.viewAdaptive()?sim.localImage:sim.fixedImage);
        auto saved=g.Save();
        g.SetClip(rect(b));
        auto screen=[&](V q){ return V{b.x+(q.x+.5)*b.w/W,b.y+(q.y+.5)*b.h/H}; };
        auto edge=[&](const int pts[][2],int n,Ink c){
            for (int i=0;i<n;++i) {
                V p=screen({double(pts[i][0]),double(pts[i][1])});
                fill({float(p.x)-1.4f,float(p.y)-1.4f,2.8f,2.8f},c);
            }
        };
        const Telemetry &d=sim.data;
        if (!sim.reference && app.showScan()) {
            double row=d.junction.scan_row;
            line(screen({0,row}),screen({W-1,row}),0xc9e64dec,1.3f);
            for (int sign:{-1,1}) dot(screen({W/2+sign*sim.tuning.v[T_OFFSET],row}),3.8,paper,dark);
        }
        edge(d.left,d.left_n,leftColor);
        edge(d.right,d.right_n,rightColor);
        if (!sim.reference && d.junction.state!=JUNCTION_NONE) {
            edge(d.far_left,d.junction.far_left_n,violet);
            edge(d.far_right,d.junction.far_right_n,violet);
        }
        for (int i=0;i<d.path_n;++i) {
            V q=sim.camera.pixel(d.path[i][0],d.path[i][1]);
            if (!(q.x>=0 && q.y>=0 && q.x<W && q.y<H)) continue;
            V p=screen(q);
            if (d.valid && d.aim==i) {
                dot(p,5.5,yellow,dark);
                line(p-V{9,0},p+V{9,0},dark,1);
                line(p-V{0,9},p+V{0,9},dark,1);
            } else dot(p,1.65,blue);
        }
        drawCorners([&](Corner c){
            V q=sim.camera.pixel(c.x,c.y);
            return q.x>=0 && q.y>=0 && q.x<W && q.y<H ? screen(q) : V{-100,-100};
        });
        g.Restore(saved);
    }

    void right() {
        panel({818,86,442,726},14,paper,hair);
        if (app.showDemo) {
            label({838,104,385,36},L"双驰合璧   /   双车路线示意",19,ink,true);
            dot({846,167},6,orange);
            label({862,150,160,34},L"四轮头车",15);
            dot({1020,167},6,0xff27b7ab);
            label({1036,150,168,34},L"两轮拖挂车",15);
            const wchar_t *names[]={L"拖挂车先发车",L"头车反向出发",L"进入八字环岛",
                                     L"直道对接",L"协同行驶",L"拖挂车再次过线"};
            const wchar_t *notes[]={L"越过斑马线后开始计时",L"两车分别向八字环岛行驶",
                L"头车绕两个圆环，拖挂车绕一个",L"在环岛对应的直道上连接",
                L"头车牵引拖挂车，十字路口直行",L"结束计时，复位可再次演示"};
            for (int i=0;i<6;++i) {
                float y=207+i*84.f;
                bool active=i==app.demo.phase;
                if (active) panel({834,y,410,73},9,mint);
                dot({863,y+36},15,i<=app.demo.phase?teal:bg);
                center({848,y+21,30,30},fmt(L"%d",i+1),14,i<=app.demo.phase?paper:muted,true);
                label({894,y+8,332,27},names[i],16,active?teal:ink,true);
                label({894,y+36,332,26},notes[i],14,muted);
            }
            label({841,731,410,30},L"仅演示路线，未模拟平衡和机械对接。",14,muted);
            return;
        }
        label({835,93,85,20},L"相机原图",15,ink,true);
        label({835,112,85,19},fmt(L"%d × %d",W,H),13,muted);
        bool on=sim.noise!=Noise::off;
        bool hot=app.hover==Action::noise;
        layout.targets.push_back({{918,96,111,34},Action::noise});
        label({923,96,64,34},L"赛场噪声",14,on||hot?teal:ink,on);
        panel({988,104,34,18},9,on?teal:hot?muted:0xffa4b3bf);
        dot({on?1013.:997.,113},6.4,paper);
        const wchar_t *preset=app.preset==Noise::mild?L"日常":app.preset==Noise::mixed?L"中等":
                              app.preset==Noise::strong?L"强干扰":app.preset==Noise::light?L"强光影":L"强颗粒";
        button({1034,96,78,34},wstring(preset)+L"  ›",Action::preset,false,on,false,14);
        button({1121,96,122,34},app.page==Page::ipm?L"返回赛道":L"逆透视   I",
               Action::ipmPage,false,app.page==Page::ipm,false,14);
        const Box raw{835,141,408,260.43f};
        imageFrame(raw,mt9v03x_image);
        if (app.page==Page::ipm) {
            int k=sim.camera.ipm.index(app.probeX,app.probeY);
            if (k>=0) {
                auto saved=g.Save();
                g.SetClip(rect(raw));
                locator({raw.x+(k%W+.5)*raw.w/W,raw.y+(k/W+.5)*raw.h/H});
                g.Restore(saved);
            }
        }
        label({835,410,80,39},L"处理结果",17,ink,true);
        auto t=sim.data.thresholds;
        if (sim.hasLocalImage())
            button({916,413,111,34},app.viewAdaptive()?fmt(L"自适应 %d×%d  ›",t.window,t.window):
                   fmt(L"起点 %d  ›",t.seed),Action::threshold,false,false,false,13);
        else label({921,410,110,39},fmt(L"固定阈值 %d",t.seed),13,muted);
        button({1035,413,99,34},L"独立 C 版",Action::trial,false,sim.reference,false,14);
        if (WITH_PROJECT)
            button({1142,413,101,34},app.changed()?(RING_TRIAL?L"环岛 · 已调":L"工程 · 已调"):RING_TRIAL?L"环岛试参":L"工程原版",Action::firmware,false,!sim.reference,false,14);
        processedFrame({835,459,408,260.43f});
        const auto &d=sim.data;
        auto legend=[&](float x,Ink c,const wchar_t *title,int value){
            dot({x,745},4.6,c);
            label({x+12,731,88,28},title+(value<0?wstring(L" —"):fmt(L" %d",value)),14,ink);
        };
        legend(841,leftColor,L"左边",d.left_n);
        legend(943,rightColor,L"右边",d.right_n);
        legend(1045,blue,L"中线",d.path_n);
        legend(1147,yellow,L"预瞄",d.aim);
        fill({835,768,408,1},hair);
        dot({841,790},4,d.valid?teal:leftColor);
        wstring msg=d.valid?(sim.reference?L"双边循迹":d.use_right?L"跟踪右边":L"跟踪左边"):
            fmt(L"连续丢线 %d 帧",sim.lost);
        if (!sim.reference) {
            const wchar_t *status=d.starts==3?L"双侧起爬":d.starts==2?L"右侧起爬":
                                  d.starts==1?L"左侧起爬":L"未找到起点";
            msg=wstring(status)+L" · "+msg;
        }
        label({853,774,242,30},msg,14,d.valid?teal:leftColor,true);
        label({sim.reference?997.f:1095.f,774,sim.reference?246.f:148.f,30},sim.reference?fmt(L"纯追踪 %+.2f°    ·    %d Hz",std::abs(d.pure)<.005 ? 0.:d.pure,fps):
            fmt(L"PWM %d    ·    %d Hz",d.pwm,fps),14,muted,false,StringAlignmentFar);
    }
};
}

void Screen::render(const App &app,int width,int height) {
    w=width; h=height;
    pixels.resize(size_t(w)*h);
    Bitmap surface(w,h,w*4,PixelFormat32bppPARGB,reinterpret_cast<BYTE*>(pixels.data()));
    Graphics g(&surface);
    g.Clear(Color(bg));
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    float k=layout.scale=std::min(w/float(Layout::designW),h/float(Layout::designH));
    layout.dx=(w-Layout::designW*k)*.5f;
    layout.dy=(h-Layout::designH*k)*.5f;
    layout.targets.clear();
    g.TranslateTransform(layout.dx,layout.dy);
    g.ScaleTransform(k,k);
    Canvas c{g,layout,app,*app.sim};
    c.header();
    switch (app.page) {
    case Page::generator: c.generatePage(); return;
    case Page::map: c.map(); break;
    case Page::ipm: c.inverse(); break;
    case Page::tune: c.tuning(); break;
    case Page::scope: c.monitor(simulationTrace(*app.sim,app.scopeSeconds)); break;
    case Page::build: c.buildPage(); return;
    case Page::profiles: c.library(); return;
    }
    c.metrics(); c.right();
}

void Screen::show(HDC hdc) const {
    BITMAPINFO info{};
    auto &header=info.bmiHeader;
    header.biSize=sizeof(BITMAPINFOHEADER);
    header.biWidth=w; header.biHeight=-h;
    header.biPlanes=1; header.biBitCount=32; header.biCompression=BI_RGB;
    SetDIBitsToDevice(hdc,0,0,w,h,0,0,0,h,pixels.data(),&info,DIB_RGB_COLORS);
}

void Screen::save(const fs::path &path) {
    Bitmap surface(w,h,w*4,PixelFormat32bppPARGB,reinterpret_cast<BYTE*>(pixels.data()));
    const CLSID png={0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0,0,0xf8,0x1e,0xf3,0x2e}};
    if (surface.Save(path.c_str(),&png,nullptr)!=Ok) throw std::runtime_error("PNG export failed");
}

void Screen::savePair(const fs::path &folder,const Simulation &sim) {
    if (!fs::create_directory(folder)) throw std::runtime_error("Image folder exists");
    Screen output;
    auto saveGray=[&](const char *file,int width,int height,const unsigned char *image) {
        output.w=width;
        output.h=height;
        output.pixels.resize(width*height);
        for (int i=0;i<width*height;i++) output.pixels[i]=0xff000000u+0x10101u*image[i];
        output.save(folder/file);
    };
    using Grid=GroundImage;
    const auto &ipm=sim.camera.ipm;
    saveGray("raw.png",W,H,reinterpret_cast<const unsigned char*>(&mt9v03x_image));
    saveGray("ipm.png",Grid::width,Grid::height,ipm.gray.data());
    std::ofstream csv(folder/"pixels.csv");
    csv.exceptions(std::ios::badbit|std::ios::failbit);
    csv<<"ipm_x,ipm_y,source_u,source_v,gray,right_m,forward_m\n";
    for (int y=0;y<Grid::height;y++) for (int x=0;x<Grid::width;x++) {
        int k=ipm.index(x,y);
        auto m=ipm.metres(x,y);
        csv<<x<<','<<y<<','<<(k<0?-1:k%W)<<','<<(k<0?-1:k/W)<<','
           <<int(ipm.gray[y*Grid::width+x])<<','<<m.x<<','<<m.y<<'\n';
    }
    csv.close();
}
