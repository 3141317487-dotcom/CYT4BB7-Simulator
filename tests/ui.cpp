#include "desktop.hpp"
#include <cassert>
#include <cstring>
#include <iostream>

// Exercise actual drawing and the same scaled hit targets used by WM_LBUTTONDOWN.
int main() {
    ULONG_PTR token{};
    Gdiplus::GdiplusStartupInput input;
    assert(Gdiplus::GdiplusStartup(&token,&input,nullptr)==Gdiplus::Ok);
    App app;
    Screen screen;
    using A=Action;
    auto paint=[&](){screen.render(app,1280,830);};
    auto click=[&](int x,int y,A expected){
        auto &l=screen.layout;
        V p=l.logical(x,y);
        assert(l.hit(p)==expected);
        app.act(expected,l.world(p));
    };
    // Change the raw buffer without calling the controller. Only the upper
    // panel may change. The lower one must be a pure view of its last output.
    auto verifyPanels=[&](){
        paint();
        assert(app.viewAdaptive()==!app.sim->reference);
        auto t=app.sim->data.thresholds;
        int different=0;
        for (int y=0;y<H;++y) for (int x=0;x<W;++x) {
            int value=mt9v03x_image[y][x];
            assert(app.sim->fixedImage[y][x]==(value<t.seed?0:255));
            if (!app.viewAdaptive()) continue;
            int r=t.window/2;
            int x0=std::clamp(x-r,0,W-t.window);
            int y0=std::clamp(y-r,0,H-t.window);
            int sum=0;
            for (int j=y0;j<y0+t.window;++j) for (int i=x0;i<x0+t.window;++i)
                sum+=mt9v03x_image[j][i];
            int threshold=std::clamp(sum/(t.window*t.window)-t.subtract,64,160);
            assert(app.sim->localImage[y][x]==(value<threshold?0:255));
            different+=app.sim->localImage[y][x]!=app.sim->fixedImage[y][x];
        }
        if (app.viewAdaptive()) assert(different>0);
        auto old=screen.pixels;
        unsigned char input[H][W];
        std::memcpy(input,mt9v03x_image,sizeof input);
        std::memset(mt9v03x_image,0,sizeof input);
        paint();
        int changed=0, marks=0;
        for (int y=0;y<258;++y) for (int x=836;x<1242;++x) {
            int raw=(142+y)*screen.w+x, result=(460+y)*screen.w+x;
            changed+=screen.pixels[raw]!=old[raw];
            assert(screen.pixels[result]==old[result]);
            marks+=screen.pixels[result]!=screen.pixels[460*screen.w+836];
        }
        assert(changed>90000 && marks>100);
        std::memcpy(mt9v03x_image,input,sizeof input);
        paint();
        assert(old==screen.pixels);
    };
    paint();
    for (auto size:{std::pair<int,int>{900,600},{1280,830},{1920,1080}}) {
        screen.render(app,size.first,size.second);
        const auto &l=screen.layout;
        for (auto [b,a]:l.targets) {
            V p=l.logical(int(l.dx+(b.x+b.w/2)*l.scale),int(l.dy+(b.y+b.h/2)*l.scale));
            assert(l.hit(p)==a);
        }
    }
    paint();
    click(730,35,A::play);
    app.tick(.10);
    assert(app.sim->frame==5);
    click(850,35,A::step);
    assert(!app.running && app.sim->frame==6);
    click(970,35,A::reset);
    assert(app.sim->frame==0);
    click(424,760,A::faster);
    assert(app.sim->speed==1.1 && app.sim->frame==0 && !app.running);
    click(730,35,A::play);
    app.tick(.1);
    click(294,760,A::slower);
    assert(app.sim->speed==1.0 && app.running && app.sim->frame==5);
    click(970,35,A::reset);
    click(1001,113,A::noise);
    assert(app.sim->noise==Noise::mild);
    click(1070,113,A::preset);
    assert(app.sim->noise==Noise::mixed);
    click(1070,113,A::preset);
    assert(app.sim->noise==Noise::strong);
    verifyPanels();
    click(1190,430,A::firmware);
    assert(!app.sim->reference && app.sim->noise==Noise::strong);
    verifyPanels();
    auto adaptive=screen.pixels;
    auto sample=app.sim->samples.back();
    click(968,430,A::threshold);
    paint();
    assert(!app.viewAdaptive() && app.sim->frame==sample.frame && app.sim->samples.size()==1);
    assert(app.sim->data.servo==sample.servo && app.sim->data.pwm==sample.pwm);
    int changed=0;
    for (int y=0;y<258;++y) for (int x=836;x<1242;++x) {
        int raw=(142+y)*screen.w+x, result=(460+y)*screen.w+x;
        assert(screen.pixels[raw]==adaptive[raw]);
        changed+=screen.pixels[result]!=adaptive[result];
    }
    assert(changed>1000);
    click(968,430,A::threshold);
    paint();
    assert(app.viewAdaptive() && screen.pixels==adaptive);
    click(1070,113,A::preset);
    assert(app.sim->noise==Noise::light);
    click(1070,113,A::preset);
    assert(app.sim->noise==Noise::grain);
    click(1001,113,A::noise);
    assert(app.sim->noise==Noise::off);
    click(1070,113,A::preset);
    assert(app.preset==Noise::mild && app.sim->noise==Noise::off);
    click(1001,113,A::noise);
    assert(app.sim->noise==Noise::mild);
    click(1070,113,A::preset);
    assert(app.sim->noise==Noise::mixed);
    click(411,190,A::place);
    assert(app.sim->rear.p.y<.5);
    click(1190,430,A::firmware);
    assert(!app.sim->reference);
    paint();
    click(1065,430,A::trial);
    assert(app.sim->reference);
    // Per-pixel validation against a fresh projection, including the noisy frame.
    app.setNoise(Noise::grain);
    auto &ipm=app.sim->camera.ipm;
    auto verifyIpm=[&]() {
        int visible=0, outside=0;
        for (int y=0;y<GroundImage::height;y++) for (int x=0;x<GroundImage::width;x++) {
            int k=ipm.index(x,y);
            V q=ipm.metres(x,y);
            double optical=q.y-cfg::cameraForward;
            double depth=optical*std::cos(pi/6)+.37*.5;
            int u=int(std::round(W/2+91*q.x/depth));
            int v=int(std::round(H/2+65*(.37*std::cos(pi/6)-optical*.5)/depth));
            auto value=ipm.gray[y*GroundImage::width+x];
            if (u>=0 && u<W && v>=app.sim->camera.firstGroundRow && v<H) {
                assert(k==v*W+u && value==mt9v03x_image[v][u]);
                ++visible;
            } else {
                assert(k==-1 && !value);
                ++outside;
            }
        }
        assert(visible>40000 && outside>1000);
    };
    verifyIpm();
    auto noisy=ipm.gray;
    app.setNoise(Noise::off);
    verifyIpm();
    assert(ipm.gray!=noisy);
    app.setNoise(Noise::grain);
    assert(ipm.gray==noisy);
    // Even with a contrived sensor frame and no new capture, the warp must
    // reproduce those bytes. This catches accidental sampling from Track.
    BinaryImage buffer;
    std::memcpy(buffer,mt9v03x_image,sizeof buffer);
    for(int y=0;y<H;++y) for(int x=0;x<W;++x) mt9v03x_image[y][x]=(17*x+73*y)%256;
    ipm.remap(mt9v03x_image);
    verifyIpm();
    std::memcpy(mt9v03x_image,buffer,sizeof buffer);
    ipm.remap(mt9v03x_image);
    auto folder=fs::path("build/project")/("ipm-"+std::to_string(GetTickCount64()));
    Screen::savePair(folder,*app.sim);
    std::cout<<"PASS  pixel lookup, blind zones, fresh noise, synthetic frame; exported "<<folder<<std::endl;
    app.setNoise(Noise::mixed);
    auto prior=app.sim->samples.back();
    click(1160,116,A::ipmPage);
    paint();
    assert(app.page==Page::ipm && app.sim->camera.view==CameraView::raised);
    auto cleanScreen=screen.pixels;
    auto gray=app.sim->camera.ipm.gray;
    click(561,116,A::ipmPoints);
    paint();
    assert(cleanScreen!=screen.pixels && app.sim->camera.ipm.gray==gray);
    assert(screen.layout.hit({720,120})==A::exportPair);
    click(1160,116,A::ipmPage);
    assert(app.page==Page::map && app.sim->frame==prior.frame && app.sim->data.servo==prior.servo);
    paint();
    click(325,114,A::reload);
    click(50,112,A::prev);
    while (app.index>5) app.act(A::prev);
    paint();
    assert(app.index==5 && app.sim->track.rings.size()==2);
    assert(app.sim->track.crossings.size()==8 && !Demo::supported(app.sim->track));
    assert(app.sim->track.rings[0].tangent.s!=app.sim->track.rings[1].tangent.s);
    click(50,112,A::prev);
    paint();
    assert(app.index==4 && app.sim->noise==Noise::mixed);
    click(444,113,A::demo);
    assert(app.showDemo);
    paint();
    assert(screen.layout.hit({1001,113})==A::none);
    app.act(A::noise);
    assert(app.sim->noise==Noise::mixed);
    for (int i=0;i<fps*60 && !app.done();++i) app.step();
    assert(app.done());
    paint();
    click(439,112,A::demo);
    assert(!app.showDemo);
    click(255,117,A::next);
    paint();
    assert(app.index==5);
    while (app.index+1<app.maps.size()) app.act(A::next);
    app.act(A::next);
    assert(app.index==0);
    auto start=std::chrono::steady_clock::now();
    for (int i=0;i<50;++i) {
        app.step();
        paint();
    }
    const auto frameTime=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()/50;
    app.setNoise(Noise::off);
    app.act(A::firmware);
    app.reload(2);
    paint();
    click(434,114,A::cornerPause);
    assert(app.pauseOnCorners);
    auto &s=*app.sim;
    auto advance=[&](){
        app.act(A::play);
        for (int i=0;i<300 && app.running;++i) app.step();
        assert(!app.running && !s.stopped);
        paint();
    };
    advance();
    assert(s.data.junction.near_left.index>=0 || s.data.junction.near_right.index>=0);
    while (s.data.junction.state==JUNCTION_NONE && s.frame<350) advance();
    auto j=s.data.junction;
    assert(j.state==JUNCTION_BEGIN && (j.near_left.index>=0 || j.near_right.index>=0));
    assert(j.far_left.index==0 && j.far_right.index==0 && j.far_left_n>=3);
    assert(j.far_left_n==j.far_right_n && std::abs(j.aim_m-s.tuning.v[T_CROSS])<1e-5);
    int entry=s.frame;
    advance();
    j=s.data.junction;
    assert(j.state==JUNCTION_IN && (j.far_left.index>=0 || j.far_right.index>=0));
    assert(j.far_left_n>0 && j.far_right_n>0);
    auto farFrame=screen.pixels;
    int inside=s.frame;
    app.act(A::noise); app.act(A::noise);
    paint();
    assert(s.frame==inside && screen.pixels==farFrame);
    for (int i=0;i<100 && s.data.junction.state==JUNCTION_IN;++i) app.step();
    assert(s.data.junction.state==JUNCTION_NONE && s.data.junction.far_left_n==0);
    assert(s.data.junction.far_left.index==-1 && s.data.junction.far_right.index==-1);
    int exitFrame=s.frame;
    app.reset();
    for (int i=0;i<inside;++i) app.step();
    paint();
    assert(screen.pixels==farFrame);
    app.reset();
    assert(s.data.junction.state==JUNCTION_NONE && s.data.junction.far_right.index==-1);
    // Tuning must affect the real PC controller, never just the labels.
    auto defaults=controller_defaults();
    paint();
    click(325,35,A::tunePage);
    paint();
    assert(app.page==Page::tune && !app.changed());
    click(295,232,fieldAction(T_KP,1));
    app.editor.type('2');
    click(690,233,fieldAction(T_ROW,1));
    app.editor.type('9');
    app.editor.type('2');
    click(745,648,A::apply);
    assert(app.changed() && s.data.kp==2 && s.data.junction.scan_row==92);
    assert(s.frame==0 && !app.running && !app.pending());
    app.editor.draft.v[T_KI]=.005f;
    app.editor.draft.v[T_KD]=.45f;
    app.editor.draft.v[T_AIM]=.48f;
    app.editor.draft.v[T_CROSS]=.30f;
    app.editor.draft.v[T_WINDOW]=9;
    app.editor.draft.v[T_CLIP]=5;
    app.editor.draft.v[T_OFFSET]=18;
    app.act(A::apply);
    assert(s.data.thresholds.window==9 && s.data.thresholds.subtract==5);
    assert(s.data.junction.aim_m==.48f && s.data.kd==.45f);
    app.act(A::scanOverlay);
    paint();
    auto overlay=screen.pixels;
    app.act(A::scanOverlay);
    paint();
    assert(screen.pixels!=overlay && s.samples.size()==1);
    app.editor.select(T_WINDOW);
    app.editor.type('6');
    app.act(A::apply);
    assert(app.editor.warning && s.data.thresholds.window==9);
    app.act(A::discard);
    app.editor.draft.v[T_ROW]=116;
    app.act(A::apply);
    assert(app.editor.warning && s.data.junction.scan_row==92);
    app.act(A::discard);
    app.editor.profile("build/project/test.cfg",true);
    app.act(A::defaults);
    assert(same(app.editor.draft,defaults) && app.changed());
    app.editor.profile("build/project/test.cfg",false);
    assert(!app.editor.warning && !app.pending());
    bool limited=false, integral=false;
    for (int i=0;i<160;++i) {
        app.step();
        auto &d=s.data;
        if (d.valid) {
            auto t=d.terms;
            assert(std::abs(d.servo-std::clamp(t.p+t.i+t.d,-s.tuning.v[T_LIMIT],s.tuning.v[T_LIMIT]))<1e-5);
            if (std::abs(t.i)>.00001) integral=true;
            if (d.junction.state!=JUNCTION_NONE && d.junction.aim_m==.30f) limited=true;
        }
    }
    assert(limited && integral);
    s.saveCSV("build/project/test-tuning.csv");
    std::ifstream file("build/project/test-tuning.csv");
    std::string heading, row;
    std::getline(file,heading);
    assert(heading.find("p_deg,i_deg,d_deg,build_id,kp,ki,kd")!=std::string::npos);
    while (std::getline(file,row)) assert(std::count(heading.begin(),heading.end(),',')==std::count(row.begin(),row.end(),','));
    for (Action tab:{A::ipmPage,A::scopePage,A::buildPage,A::tunePage}) {
        app.act(tab);
        for (auto size:{std::pair<int,int>{900,600},{1280,830},{1920,1080}}) {
            screen.render(app,size.first,size.second);
            const auto &l=screen.layout;
            for (auto [b,op]:l.targets) {
                auto point=l.logical(int(l.dx+(b.x+b.w/2)*l.scale),int(l.dy+(b.y+b.h/2)*l.scale));
                assert(l.hit(point)==op);
            }
        }
    }
    app.act(A::next);
    assert(app.changed() && app.sim->data.junction.scan_row==92);
    app.act(A::trial);
    app.act(A::defaults);
    app.act(A::apply);
    assert(!app.sim->reference && !app.changed() && !app.pending());
    {
        app.act(A::mapPage);
        app.reload(-int(app.index));
        app.setNoise(Noise::off);
        auto &car=*app.sim;
        const auto origin=car.rear;
        const double autoSpeed=car.speed;
        app.act(A::play);
        assert(app.running);
        paint();
        click(1025,35,A::patrol);
        assert(!app.running && app.patrol && app.showScan());
        paint();
        click(1120,35,A::scanOverlay);
        assert(!app.showScan());
        app.act(A::scanOverlay);
        app.act(A::faster);
        assert(car.speed==autoSpeed && app.patrolSpeed==.9);
        app.keys.w=true;
        app.tick(.1);
        assert(car.frame==5 && std::abs(car.rear.p.x-origin.p.x-.09)<1e-7);
        app.keys.s=true;
        app.tick(.1);
        assert(car.frame==5);
        app.releaseKeys();
        app.tick(.1);
        assert(car.frame==5);
        app.act(A::ipmPage);
        auto before=car.camera.ipm.gray;
        app.keys.e=true;
        app.tick(.1);
        assert(car.camera.ipm.gray!=before && car.rear.p.y>origin.p.y);
        assert(car.samples.back().manual && car.samples.back().path==car.data.path_n);
        app.releaseKeys();
        auto point=car.rear.p;
        app.keys.q=app.keys.s=app.keys.fine=true;
        app.tick(.1);
        assert(std::abs((car.rear.p-point).len()-.018)<1e-7);
        app.releaseKeys();
        app.keys.a=true;
        app.tick(.1);
        assert(std::abs(car.rear.a/rad+9)<1e-6);
        app.releaseKeys();
        app.keys.d=true;
        app.tick(.1);
        assert(std::abs(car.rear.a)<1e-6);
        app.act(A::mapPage);
        app.act(A::place,{3.5,2.5});
        assert(!app.keys.moving() && car.rear.p.y==2.5);
        for(int i=0;i<30;++i) app.step();
        assert(car.stopped && !app.done());
        app.keys.w=true;
        app.tick(.1);
        assert(car.rear.p.x>3.5 && car.frame==35 && !car.laps);
        car.saveCSV("build/project/patrol.csv");
        std::ifstream csv("build/project/patrol.csv");
        std::getline(csv,heading);
        assert(heading.find("manual,speed_mps")!=std::string::npos);
        while(std::getline(csv,row)) assert(std::count(heading.begin(),heading.end(),',')==std::count(row.begin(),row.end(),','));
        app.act(A::place,{.01,.01});
        app.keys.s=app.keys.q=true;
        app.tick(.1);
        assert(car.rear.p.x==0 && car.rear.p.y==0);
        app.act(A::reset);
        app.keys.w=true;
        app.tick(.1);
        auto finalPose=car.rear;
        app.act(A::patrol);
        assert(!app.running && !app.patrol && !app.keys.moving());
        assert(car.frame==0 && (car.rear.p-finalPose.p).len()<1e-8 && car.speed==autoSpeed);
        app.act(A::patrol);
        app.act(A::play);
        app.tick(.1);
        assert(!app.patrol && app.running && car.frame>0 && !car.samples.back().manual);
        std::cout<<"PASS  patrol movement, fine speed, IPM, lost line, CSV and handover\n";
    }
    {
        app.running=false;
        auto base=fs::path("build/project")/("profiles-"+std::to_string(GetTickCount64()));
        auto &lib=app.profiles;
        lib.folder=base/"profiles/project";
        fs::create_directories(lib.folder);
        app.editor.profile(base/"project-A.cfg",true);
        app.act(A::tunePage);
        paint();
        click(554,115,A::profiles);
        assert(lib.items.size()==2 && lib.current()->legacy);
        lib.archive();
        assert(fs::exists(base/"project-A.cfg"));
        auto initial=app.sim->tuning;
        auto adjusted=initial;
        adjusted.v[T_KP]=initial.v[T_KP]==2?1:2;
        lib.save(L"十字 · 低速",adjusted);
        assert(!lib.warning && !lib.current()->legacy && same(lib.current()->values.draft,adjusted));
        lib.save(L"十字 · 低速",initial);
        assert(lib.warning && same(lib.current()->values.draft,adjusted));
        lib.save(L"../bad",adjusted);
        assert(lib.warning && !fs::exists(base/"profiles/bad.cfg"));
        lib.rename(L"环岛试跑 01");
        assert(!lib.warning && lib.current()->name==L"环岛试跑 01");
        paint();
        click(1150,765,A::profileLoad);
        assert(app.page==Page::tune && app.pending() && same(initial,app.sim->tuning));
        app.act(A::profiles);
        lib.update(initial);
        assert(same(lib.current()->values.draft,initial));
        lib.archive();
        assert(lib.items.size()==2 && lib.current()->legacy);
        Editor restored;
        restored.profile(fs::directory_iterator(lib.folder/"archive")->path(),false);
        assert(!restored.warning && same(restored.draft,initial));
        assert(lib.items.back().path.empty() && same(lib.items.back().values.draft,controller_defaults()));
        for(int k=0;k<8;k++) lib.save(L"test"+std::to_wstring(k),adjusted);
        lib.selected=0;
        app.act(A::profileNext);
        assert(lib.selected==6 && lib.pages()==2);
        app.act(A::profilePrev);
        assert(lib.selected==0);
        std::ofstream(lib.current()->path,std::ios::app)<<"extra 1\n";
        lib.refresh();
        assert(lib.current()->values.warning);
        app.act(A::profileLoad);
        assert(app.page==Page::profiles);
        for (auto tab:{A::profiles,A::buildPage,A::deviceTab}) {
            app.act(tab);
            if (app.deviceTab) app.imageInfo=L"2026-12-18 20:30:00";
            for(auto size:{std::pair<int,int>{900,600},{1280,830},{1920,1080}}) {
                screen.render(app,size.first,size.second);
                for(auto [b,op]:screen.layout.targets)
                    assert(screen.layout.hit({b.x+b.w*.5,b.y+b.h*.5})==op);
            }
        }
        paint();
        assert(screen.layout.hit({853,120})==A::makeHex && screen.layout.hit({1140,120})==A::burn);
        app.imageInfo.clear();
        paint();
        assert(screen.layout.hit({1140,120})==A::none);
        std::cout<<"PASS  named profiles, immutable legacy slot, validation, archive, paging, draft isolation and firmware controls\n";
    }
    {
        app.act(A::mapPage);
        paint();
        auto old=app.sim.get();
        auto initial=app.sim->tuning;
        click(725,114,A::generator);
        assert(app.page==Page::generator && !app.running && app.sim.get()==old);
        app.options.seed=14317;
        app.refreshCourse();
        paint();
        click(1050,436,A::eight);
        paint();
        click(1120,317,A::moreCross);
        paint();
        click(1119,379,A::moreRing);
        paint();
        assert(app.preview.crosses.size()==6 && app.preview.rings.size()==4);
        screen.save("build/course.png");
        auto root=fs::path("build/project")/("courses-"+std::to_string(GetTickCount64()));
        app.mapFolder=root/"maps";
        app.practiceFile=root/"temporary.txt";
        app.maps={app.mapFolder/"01-test.txt"};app.index=0;
        click(1040,712,A::saveGenerated);
        assert(app.maps.size()==2 && app.sim.get()==old);
        app.act(A::saveGenerated);
        assert(app.maps.size()==2);
        app.act(A::openGenerated);
        assert(app.page==Page::map && app.sim->track.rings.size()==4 && app.sim->track.crossings.size()==6);
        assert(app.maps[app.index]!=app.practiceFile && same(initial,app.sim->tuning));
        for (int k=0;k<40;++k) app.step();
        assert(app.sim->frame==40);
        app.act(A::generator);
        app.act(A::randomize);
        app.act(A::openGenerated);
        assert(app.maps[app.index]==app.practiceFile && app.sim->frame==0);
        app.act(A::reload);
        assert(app.sim->track.rings.size()==4);
        app.act(A::generator);
        app.act(A::seedEdit);
        app.typedSeed="14317";
        app.act(A::openGenerated);
        assert(app.options.seed==14317 && app.maps[app.index]!=app.practiceFile);
        std::cout<<"PASS  generator preview, controls, replay, save, active track and simulation\n";
    }
    {
        app.act(A::mapPage);
        app.act(A::firmware);
        app.act(A::reset);
        paint();
        auto &car=*app.sim;
        auto old=screen.pixels;
        auto ipm=car.camera.ipm.gray;
        unsigned char sensor[H][W];
        std::memcpy(sensor,mt9v03x_image,sizeof sensor);
        const int button=int(screen.layout.viewport.y+screen.layout.viewport.h+20);
        click(165,button,A::chaseView);
        paint();
        assert(screen.pixels!=old && car.frame==0);
        auto chase=screen.pixels;
        assert(screen.layout.hit({410,355})==A::canvas3d);
        app.turnView({60,30});
        assert(app.chase.azimuth>0 && app.chase.elevation>0);
        app.zoomView(-1);
        paint();
        assert(chase!=screen.pixels);
        click(740,button,A::resetView);
        paint();
        assert(chase==screen.pixels);
        click(248,button,A::orbitView);
        app.turnView({-60,0});
        assert(app.panorama.azimuth<0 && app.panorama.elevation==0);
        assert(app.chase.azimuth==0);
        paint();
        assert(chase!=screen.pixels);
        click(340,button,A::sensorView);
        paint();
        assert(car.camera.ipm.gray==ipm && !std::memcmp(sensor,mt9v03x_image,sizeof sensor));
        click(70,button,A::topView);
        paint();
        assert(screen.pixels==old);
        app.act(A::chaseView);
        app.act(A::patrol);
        app.keys.w=true;
        app.tick(.1);
        assert(car.wheelRoll[0]!=0);
        app.releaseKeys();
        app.act(A::patrol);
        car.steer=.31;
        assert(car.wheelAngle(3)>car.wheelAngle(2) && car.wheelAngle(0)==0);
        car.steer=-.31;
        assert(car.wheelAngle(2)<car.wheelAngle(3));
        auto t=std::chrono::steady_clock::now();
        for(int j=0;j<24;++j) {
            app.turnView({32.,j%2==0?9.:-9.});
            app.step();paint();
        }
        double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t).count()/24;
        std::cout<<"PASS  3D chase, orbit, steering, sensor isolation and reset, "<<ms<<" ms/frame\n";
    }
    std::cout<<"PASS  workspace pages, input validation, profiles, PID terms, adaptive trace, scan rows, CSV and defaults\n";
    std::cout<<"PASS  near corners, far lines, pause, replay and exit at frames "
             <<entry<<", "<<inside<<", "<<exitFrame<<'\n';
    std::cout<<"PASS  hit targets, scaling, noise controls, raw/results separation, both binary views, camera and route demo. "
             <<frameTime
             <<" ms / 1280x830 frame\n";
    Gdiplus::GdiplusShutdown(token);
}
