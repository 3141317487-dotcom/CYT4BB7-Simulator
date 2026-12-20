#pragma once
#include "demo.hpp"
#include "generator.hpp"
#include "sim.hpp"
#include <memory>
#include <stdexcept>
#include <chrono>
#include <ctime>

namespace fs=std::filesystem;
#include "profiles.hpp"
enum class Action {
    none, play, step, reset, patrol, pace, exportCsv, prev, next, reload,
    trial, firmware, ipmPage, ipmPoints, exportPair, place, demo, noise, preset, threshold, cornerPause,
    slower, faster, mapPage, tunePage, scopePage, buildPage, compile, logFile, codeFolder,
    profiles, profilePrev, profileNext, profileLoad,
    profileNew, profileUpdate, profileRename, profileRemove, profileImport, profileExport,
    profileFirst, profileLast=profileFirst+Profiles::rows-1,
    pcTab, deviceTab, makeHex, checkDevice, burn, outputFolder, defaults, discard, apply, scanOverlay, scopeTime, refreshPorts,
    generator, gentle, mixed, tight, fewerCross, moreCross, fewerRing, moreRing,
    eight, randomize, seedEdit, openGenerated, saveGenerated,
    topView, chaseView, orbitView, sensorView, resetView, canvas3d,
    fieldBase, fieldLast=fieldBase+T_COUNT*3-1
};

enum class Page { map, tune, profiles, scope, build, ipm, generator };
inline Action fieldAction(int i,int part) { return Action(int(Action::fieldBase)+3*i+part); }
enum class View { top, chase, orbit, sensor };
struct Orbit {
    double azimuth=0, elevation=0, zoom=1;
    V shift{};
    void rotate(V d,double pitch) {
        azimuth=wrap(azimuth+d.x*.008);
        elevation=std::clamp(elevation+d.y*.006,rad*12-pitch,rad*86-pitch);
    }
};
struct App {
    View view=View::top;
    Orbit chase, panorama;
    bool spatial() const {return view==View::chase || view==View::orbit;}
    Orbit &orbit() {return view==View::chase?chase:panorama;}
    void turnView(V d) {orbit().rotate(d,rad*(view==View::chase?27:55));}
    void zoomView(double ticks) {
        auto &v=orbit();
        v.zoom=std::clamp(v.zoom*std::pow(1.13,ticks),.45,view==View::chase?2.4:14.);
    }
    Page page=Page::map;
    bool showPoints=false;
    int probeX=-1,probeY=-1;
    Editor editor;
    Profiles profiles;
    bool deviceTab=false;
    std::wstring imageInfo;
    bool overlay=false, compiling=false, buildFailed=false;
    std::wstring buildStatus, ports;
    std::vector<std::wstring> log;
    int logOffset=0, scopeSeconds=3;
    bool changed() const { return !same(sim->tuning,controller_defaults()); }
    bool pending() const { return !same(sim->tuning,editor.draft) || !editor.input.empty(); }
    void scrollLog(int lines) {logOffset=std::clamp(logOffset+lines,0,std::max(0,int(log.size())-20));}

    std::vector<fs::path> maps;
    size_t index=0;
    std::unique_ptr<Simulation> sim;
    bool running=false, showDemo=false;
    bool patrol=false, patrolOverlay=true;
    double patrolSpeed=.8;
    struct Keys {
        bool w=false,s=false,a=false,d=false,q=false,e=false,fine=false;
        bool moving() const {return w!=s || a!=d || q!=e;}
    } keys;
    void releaseKeys() {
        keys={};
        if (patrol) accumulator=0;
    }
    bool showScan() const {return patrol?patrolOverlay:overlay;}
    void patrolStep() {
        int turn=keys.d-keys.a;
        double scale=keys.fine?.2:1.;
        Pose next=sim->rear;
        next.a=wrap(next.a+turn*90*rad*scale*dt);
        V f=next.forward();
        V move=f*(keys.w-keys.s)+f.right()*(keys.e-keys.q);
        next.p=next.p+move*(dt*scale*patrolSpeed/std::max(1.,move.len()));
        sim->inspect(next);
    }
    void togglePatrol() {
        if (showDemo) return;
        running=false;
        accumulator=0;
        releaseKeys();
        patrol=!patrol;
        // Entering and leaving without a move preserves the paused observation.
        if (!patrol && sim->samples.back().manual) reset(sim->rear);
    }
    bool viewSeed=false, pauseOnCorners=false;
    Noise preset=Noise::mild;
    Demo demo;
    int demoFrame=0, paceIndex=0;
    Pose start;
    double accumulator=0;
    Action hover=Action::none;
    static constexpr double rates[]={1,2,4,.25,.5};
    double rate() const { return rates[paceIndex]; }

    courses::Options options;
    courses::Preview preview;
    std::string typedSeed;
    bool seedFocus=false;
    std::wstring courseNote;
    std::mt19937 courseSeeds{unsigned(std::chrono::steady_clock::now().time_since_epoch().count())};
    void nextSeed() {
        unsigned old=options.seed;
        do {options.seed=10000+courseSeeds()%90000;} while (old==options.seed);
    }
    fs::path practiceFile="build/active-track.txt";
    fs::path mapFolder="maps";
    void refreshCourse() {
        seedFocus=false;typedSeed.clear();courseNote.clear();
        preview=courses::generate(options);
    }
    void generatorAction(Action a) {
        using A=Action;
        running=false;releaseKeys();
        if (a==A::generator) {
            if (preview.text.empty()) {
                nextSeed();
                refreshCourse();
            }
            page=Page::generator;seedFocus=false;return;
        }
        if (a==A::seedEdit) {seedFocus=true;typedSeed.clear();return;}
        if (seedFocus && !typedSeed.empty()) {
            options.seed=unsigned(std::stoul(typedSeed));
            refreshCourse();
        }
        seedFocus=false;
        if (a==A::openGenerated || a==A::saveGenerated) {
            const bool save=a==A::saveGenerated;
            fs::path saved=mapFolder/("90-"+options.id()+".txt");
            if (!save && fs::exists(saved)) {
                std::ifstream f(saved,std::ios::binary);
                std::ostringstream contents;contents<<f.rdbuf();
                if (contents.str()==preview.text) {
                    reload(0,saved);page=Page::map;patrol=false;return;
                }
            }
            fs::path file=save?saved:practiceFile;
            fs::create_directories(file.parent_path());
            if (save && fs::exists(file)) {
                courseNote=L"文件已存在，未覆盖  ·  "+file.filename().wstring();
                return;
            }
            auto tmp=file;tmp+=L"."+std::to_wstring(GetCurrentProcessId())+L".tmp";
            std::ofstream out(tmp,std::ios::binary);
            out<<preview.text;
            out.close();
            if (!out || !MoveFileExW(tmp.c_str(),file.c_str(),MOVEFILE_WRITE_THROUGH|(save?0:MOVEFILE_REPLACE_EXISTING))) {
                courseNote=L"无法保存，请检查文件权限或重试";return;
            }
            if (save) {
                auto current=maps[index];
                auto it=std::find(maps.begin(),maps.end(),practiceFile);
                maps.insert(std::lower_bound(maps.begin(),it,file),file);
                index=size_t(std::find(maps.begin(),maps.end(),current)-maps.begin());
                courseNote=L"已保存至 maps  /  "+file.filename().wstring();
                return;
            }
            reload(0,file);
            page=Page::map;patrol=false;
            return;
        }
        if (a==A::randomize) nextSeed();
        if (a==A::eight) options.eight=!options.eight;
        if (a>=A::gentle && a<=A::tight) options.style=int(a)-int(A::gentle);
        options.crosses=std::clamp(options.crosses+(a==A::moreCross)-(a==A::fewerCross),0,4);
        options.singles=std::clamp(options.singles+(a==A::moreRing)-(a==A::fewerRing),0,3);
        refreshCourse();
    }
    App() { reload(); }

    void reload(int delta=0,fs::path target={}) {
        releaseKeys();
        running=false;
        std::vector<fs::path> list;
        for (auto &entry:fs::directory_iterator(mapFolder))
            if (entry.is_regular_file() && entry.path().extension()==".txt")
                list.push_back(entry.path());
        std::sort(list.begin(),list.end());
        if (list.empty()) throw std::runtime_error("No maps/*.txt found");
        if (fs::is_regular_file(practiceFile)) list.push_back(practiceFile);
        int i=0;
        if (!target.empty()) {
            auto it=std::find(list.begin(),list.end(),target);
            if (it==list.end()) throw std::runtime_error("Track unavailable");
            i=int(it-list.begin());
        } else if (!maps.empty()) {
            auto it=std::find(list.begin(),list.end(),maps[index]);
            if (it!=list.end()) i=int(it-list.begin());
        }
        i=(i+delta+int(list.size()))%int(list.size());
        auto fresh=std::make_unique<Simulation>(Track(list[i]),CameraView::raised,
                                               !sim || sim->reference,sim?sim->noise:Noise::off);
        if (sim) {
            if (!same(fresh->tuning,sim->tuning)) {
                fresh->tuning=sim->tuning;
                fresh->reset();
            }
            fresh->setSpeed(sim->speed);
        }
        maps=std::move(list); index=i; panorama.shift={};
        sim=std::move(fresh);
        showDemo=false;
        start=sim->rear;
        accumulator=0;
    }
    void reset() { reset(sim->track.at(0)); }
    void reset(Pose s) {
        releaseKeys();
        running=false; accumulator=0; start=s;
        if (showDemo) {
            demoFrame=0;
            demo.update(sim->track,0);
        } else sim->reset(s);
    }
    bool done() const { return showDemo ? demo.finished : !patrol && sim->stopped; }
    bool viewAdaptive() const { return sim->hasLocalImage() && !viewSeed; }
    void setNoise(Noise mode) {
        if (showDemo) return;
        if (mode!=Noise::off) preset=mode;
        sim->setNoise(mode);
        if (done()) running=false;
    }
    void step() {
        if (patrol) {patrolStep(); return;}
        if (showDemo) demo.update(sim->track,(++demoFrame)*dt);
        else {
            const auto previous=sim->data.junction;
            sim->step();
            if (pauseOnCorners && !sim->reference) {
                auto &now=sim->data.junction;
                bool firstNear=previous.state==JUNCTION_NONE && previous.near_left.index<0 &&
                    previous.near_right.index<0 && (now.near_left.index>=0 || now.near_right.index>=0);
                bool entering=now.state!=previous.state && now.state!=JUNCTION_NONE;
                if (firstNear || entering) {
                    running=false;
                    accumulator=0;
                }
            }
        }
        if (done()) running=false;
    }
    void tick(double elapsed) {
        if (patrol) {
            if (!keys.moving() || compiling || editor.focus>=0) {accumulator=0; return;}
            accumulator+=std::min(.10,elapsed);
            while (accumulator+1e-10>=dt) {
                accumulator-=dt;
                patrolStep();
            }
            return;
        }
        if (!running) return;
        accumulator+=std::min(.15,elapsed)*rate();
        while (running && accumulator+1e-10>=dt) {
            accumulator-=dt;
            step();
        }
    }
    void act(Action a, V world={}) {
        if (compiling && a!=Action::logFile) return;
        if (a==Action::discard || a==Action::defaults) {
            editor.select(-1);
            editor.draft=a==Action::discard?sim->tuning:controller_defaults();
            return;
        }
        if (!editor.commit()) return;
        if (a>=Action::generator && a<=Action::saveGenerated) {generatorAction(a);return;}
        if (a>=Action::profileFirst && a<=Action::profileLast) {
            profiles.select(int(a)-int(Action::profileFirst)); return;
        }
        if (a>=Action::fieldBase && a<=Action::fieldLast) {
            int id=int(a)-int(Action::fieldBase);
            if (id%3==1) editor.select(id/3);
            else editor.adjust(id/3,id%3-1);
            return;
        }
        switch(a) {
        case Action::topView: case Action::chaseView: case Action::orbitView: case Action::sensorView:
            view=View(int(a)-int(Action::topView));break;
        case Action::resetView: orbit()={};break;
        case Action::mapPage: page=Page::map; break;
        case Action::tunePage: page=Page::tune; break;
        case Action::scopePage: page=Page::scope; break;
        case Action::buildPage: page=Page::build; break;
        case Action::scopeTime: scopeSeconds=scopeSeconds==3?6:scopeSeconds==6?12:3; break;
        case Action::scanOverlay:
            if (patrol) patrolOverlay=!patrolOverlay;
            else overlay=!overlay;
            break;
        case Action::patrol: togglePatrol(); break;
        case Action::profiles:
            profiles.refresh(); page=Page::profiles; break;
        case Action::profilePrev: profiles.turn(-1); break;
        case Action::profileNext: profiles.turn(1); break;
        case Action::profileLoad:
            if (auto *p=profiles.current();p && !p->values.warning) {
                editor.draft=p->values.draft;
                editor.note(L"已载入「"+p->name+L"」的草稿，点击应用并复位后生效");
                page=Page::tune;
            }
            break;
        case Action::deviceTab: case Action::pcTab:
            if (deviceTab!=(a==Action::deviceTab)) {
                deviceTab=a==Action::deviceTab;
                buildStatus.clear(); buildFailed=false; logOffset=0; log.clear();
            }
            break;
        case Action::apply: {
            if (!WITH_PROJECT) break;
            auto error=validate(editor.draft);
            if (!error.empty()) {editor.note(error,true); break;}
            showDemo=false;
            sim->reference=false;
            sim->tuning=editor.draft;
            reset(patrol?sim->rear:start);
            editor.note(L"已应用并回到摆车点，可按空格运行");
            break;
        }
        case Action::play:
            if (patrol) togglePatrol();
            if (done()) reset(start);
            running=!running;
            break;
        case Action::step:
            running=false;
            if (!done()) step();
            break;
        case Action::reset: reset(); break;
        case Action::pace: paceIndex=(paceIndex+1)%5; break;
        case Action::slower: case Action::faster:
            if (patrol) patrolSpeed=std::clamp(std::round(patrolSpeed*10)+(a==Action::faster?1:-1),1.,50.)/10.;
            else if (!showDemo) sim->setSpeed(sim->speed+(a==Action::faster?.1:-.1));
            break;
        case Action::prev: reload(-1); break;
        case Action::next: reload(1); break;
        case Action::reload: reload(); break;
        case Action::cornerPause:
            if (!showDemo && !sim->reference) pauseOnCorners=!pauseOnCorners;
            break;
        case Action::threshold:
            if (!showDemo && sim->hasLocalImage()) viewSeed=!viewSeed;
            break;
        case Action::noise:
            setNoise(sim->noise==Noise::off?preset:Noise::off);
            break;
        case Action::preset:
            if (!showDemo) {
                preset=nextNoise(preset);
                if (sim->noise!=Noise::off) setNoise(preset);
            }
            break;
        case Action::trial:
        case Action::firmware:
            if (!WITH_PROJECT && a==Action::firmware) break;
            if (showDemo || sim->reference!=(a==Action::trial)) {
                showDemo=false;
                sim->reference=a==Action::trial;
                reset(patrol?sim->rear:start);
            }
            break;
        case Action::ipmPage:
            if (!showDemo) page=page==Page::ipm?Page::map:Page::ipm;
            probeX=probeY=-1;
            break;
        case Action::ipmPoints: showPoints=!showPoints; break;
        case Action::place:
            if (patrol) {
                // Jump without snapping to a centreline. Never connect unrelated
                // pieces of road with a fictitious control history.
                if (world.x>=0 && world.x<=sim->track.w && world.y>=0 && world.y<=sim->track.h)
                    reset({world,sim->rear.a});
            } else if (!showDemo) {
                Pose pose=sim->track.closestPose(world);
                if ((world-pose.p).len()<=sim->track.width*.5) reset(pose);
            }
            break;
        case Action::demo:
            if (Demo::supported(sim->track)) {
                patrol=false;
                showDemo=!showDemo;
                if (showDemo && view==View::sensor) view=View::chase;
                reset();
            }
            break;
        default: break;
        }
    }
};
