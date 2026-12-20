#include "desktop.hpp"
#include "scene3d.hpp"
#include "profile_dialog.hpp"
#include <fstream>

namespace {
using Clock=std::chrono::steady_clock;
struct Window {
    App app;
    Builder builder;
    Screen screen;
    Clock::time_point last=Clock::now();
    bool tracking=false;
    int dragging=0;
    V lastPoint{};
    void moveCamera(V p) {
        if (dragging==1) app.turnView(p-lastPoint);
        else if (app.view==View::orbit) {
            auto b=screen.layout.viewport;
            scene::Projection cam(app,b.w/b.h);
            auto hit=[&](V pos) {
                return cam.floorPoint({(pos.x-b.x)/b.w,(pos.y-b.y)/b.h},b.w/b.h);
            };
            auto &o=app.panorama;
            V diff=hit(lastPoint)-hit(p);
            if (diff.len()<10) o.shift=o.shift+diff;
            const auto &t=app.sim->track;
            o.shift.x=std::clamp(o.shift.x,-t.w*.5,t.w*.5);
            o.shift.y=std::clamp(o.shift.y,-t.h*.5,t.h*.5);
        }
        lastPoint=p;
    }
    void perform(HWND hwnd,Action a,V world={}) {
        try {
            if (app.compiling && a!=Action::logFile) return;
            if (app.patrol && a!=Action::slower && a!=Action::faster) app.releaseKeys();
            if (a==Action::scopePage || a==Action::refreshPorts) app.ports=serialPorts();
            if (a==Action::buildPage) builder.readLog(app);
            if (a==Action::pcTab || a==Action::deviceTab) {
                app.act(a);builder.readLog(app);
            } else if (a==Action::makeHex || a==Action::checkDevice || a==Action::burn) {
                builder.start(app,a);
            } else if (a>=Action::profileLoad && a<=Action::profileExport) {
                manageProfile(hwnd,app,a);
            } else if (a==Action::compile) {
                app.running=false;
                if ((app.pending() || app.changed()) && MessageBoxW(hwnd,
                    L"新版本会使用源码默认参数，未保存的调参将丢失。继续编译吗？",
                    L"编译并重启",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)!=IDYES) return;
                app.editor.select(-1);
                builder.start(app);
            } else if (a==Action::logFile || a==Action::codeFolder || a==Action::outputFolder) {
                if (a==Action::outputFolder) fs::create_directories("build/firmware");
                auto path=a==Action::logFile?builder.logPath(app):a==Action::outputFolder?fs::path("build/firmware"):fs::path(WITH_PROJECT?
                    "../CYT4BB7_Library/Seekfree_CYT4BB_Opensource_Library/project":"algorithms");
                if (!fs::exists(path) || INT_PTR(ShellExecuteW(hwnd,L"open",fs::absolute(path).c_str(),
                        nullptr,nullptr,SW_SHOWNORMAL))<=32)
                    MessageBoxW(hwnd,fs::absolute(path).c_str(),L"文件不存在或无法打开",MB_ICONWARNING);
            } else if (a==Action::exportPair && app.page==Page::ipm) {
                app.running=false;
                std::time_t now=std::time(nullptr);
                wchar_t stamp[48]{};
                std::wcsftime(stamp,48,L"%Y%m%d-%H%M%S",std::localtime(&now));
                fs::create_directories("captures");
                auto stem=std::wstring(stamp)+L"-frame-"+std::to_wstring(app.sim->frame);
                fs::path folder=fs::path("captures")/stem;
                for (int i=1;fs::exists(folder);++i) folder=fs::path("captures")/(stem+L"-"+std::to_wstring(i));
                Screen::savePair(folder,*app.sim);
                MessageBoxW(hwnd,fs::absolute(folder).c_str(),L"已导出原图、逆透视图和像素对应表",MB_OK);
            } else if (a==Action::exportCsv && !app.showDemo) {
                app.running=false;
                std::time_t now=std::time(nullptr);
                wchar_t stamp[40]{};
                std::wcsftime(stamp,40,L"%Y%m%d-%H%M%S",std::localtime(&now));
                std::wstring stem=app.maps[app.index].stem().wstring()+
                    (app.sim->reference?L"-trial-":RING_TRIAL?L"-ring-trial-":L"-project-")+
                    (app.sim->camera.view==CameraView::table?L"table-":
                     app.sim->camera.view==CameraView::legacy?L"legacy-":L"raised-")+stamp;
                fs::path file=stem+L".csv";
                for (int i=1;fs::exists(file);++i) file=stem+L"-"+std::to_wstring(i)+L".csv";
                app.sim->saveCSV(file);
                MessageBoxW(hwnd,fs::absolute(file).c_str(),L"已导出最近 10 分钟内的数据",MB_OK);
            } else app.act(a,world);
        } catch(const std::exception &e) {
            app.running=false;
            MessageBoxW(hwnd,wide(e.what()).c_str(),L"操作失败，请检查文件或参数",MB_ICONWARNING);
        }
        if (a!=Action::slower && a!=Action::faster) last=Clock::now();
        InvalidateRect(hwnd,nullptr,FALSE);
    }
    bool patrolKey(HWND hwnd,WPARAM key,bool down) {
        if (!app.patrol || app.compiling || app.editor.focus>=0) return false;
        auto &k=app.keys;
        bool wasMoving=k.moving();
        switch (key) {
        case 'W': k.w=down; break;
        case 'S': k.s=down; break;
        case 'A': k.a=down; break;
        case 'D': k.d=down; break;
        case 'Q': k.q=down; break;
        case 'E': k.e=down; break;
        case VK_SHIFT: k.fine=down; break;
        default: return false;
        }
        if (!k.moving()) app.accumulator=0;
        if (down && !wasMoving && k.moving()) {
            // A tap shorter than a timer period should still move one step.
            k.fine=GetKeyState(VK_SHIFT)<0;
            app.patrolStep();
            last=Clock::now();
        }
        InvalidateRect(hwnd,nullptr,FALSE);
        return true;
    }
    void timer(HWND hwnd) {
        builder.poll(app,hwnd);
        auto now=Clock::now();
        if ((app.running || (app.patrol && app.keys.moving())) && !IsIconic(hwnd)) {
            app.tick(std::chrono::duration<double>(now-last).count());
            InvalidateRect(hwnd,nullptr,FALSE);
        }
        last=now;
    }
};
LRESULT CALLBACK procedure(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp) {
    if (msg==WM_NCCREATE) {
        auto info=reinterpret_cast<CREATESTRUCTW*>(lp);
        SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(info->lpCreateParams));
    }
    auto win=reinterpret_cast<Window*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
    if (!win) return DefWindowProcW(hwnd,msg,wp,lp);
    App &app=win->app;
    auto &layout=win->screen.layout;
    using A=Action;
    switch (msg) {
    case WM_CLOSE:
        if (app.compiling) {MessageBeep(MB_ICONINFORMATION);return 0;}
        break;
    case WM_CREATE: SetTimer(hwnd,1,16,nullptr); return 0;
    case WM_TIMER: win->timer(hwnd); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_GETMINMAXINFO:
        reinterpret_cast<MINMAXINFO*>(lp)->ptMinTrackSize={850,580}; return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc=BeginPaint(hwnd,&ps);
        RECT client;
        GetClientRect(hwnd,&client);
        if (client.right>0 && client.bottom>0) {
            win->screen.render(app,client.right,client.bottom);
            win->screen.show(hdc);
        }
        EndPaint(hwnd,&ps);
        return 0;
    }
    case WM_CAPTURECHANGED:
        win->dragging=0;
        return 0;
    case WM_KILLFOCUS:
        if (GetCapture()==hwnd) ReleaseCapture();
        app.releaseKeys();
        InvalidateRect(hwnd,nullptr,FALSE);
        break;
    case WM_SIZE:
        if (wp==SIZE_MINIMIZED) {app.running=false; app.releaseKeys();}
        InvalidateRect(hwnd,nullptr,FALSE);
        return 0;
    case WM_MOUSELEAVE:
        win->tracking=false;
        app.probeX=app.probeY=-1;
        app.hover=A::none;
        InvalidateRect(hwnd,nullptr,FALSE);
        return 0;
    case WM_MOUSEMOVE: {
        if (!win->tracking) {
            TRACKMOUSEEVENT track{sizeof(TRACKMOUSEEVENT),TME_LEAVE,hwnd,0};
            TrackMouseEvent(&track); win->tracking=true;
        }
        V p=layout.logical(GET_X_LPARAM(lp),GET_Y_LPARAM(lp));
        if (win->dragging && app.page==Page::map && app.spatial()) {
            win->moveCamera(p);
            InvalidateRect(hwnd,nullptr,FALSE);
            return 0;
        }
        if (app.page==Page::ipm) {
            auto b=Layout::ipmBox;
            int x=b.contains(p)?int((p.x-b.x)*GroundImage::width/b.w):-1;
            int y=b.contains(p)?int((p.y-b.y)*GroundImage::height/b.h):-1;
            if (x!=app.probeX || y!=app.probeY) {
                app.probeX=x; app.probeY=y;
                InvalidateRect(hwnd,nullptr,FALSE);
            }
        }
        A hot=layout.hit(p);
        if (hot!=app.hover) {
            app.hover=hot;
            InvalidateRect(hwnd,nullptr,FALSE);
        }
        SetCursor(LoadCursorW(nullptr,(hot==A::place || (app.page==Page::ipm && app.probeX>=0))?IDC_CROSS:hot==A::none?IDC_ARROW:IDC_HAND));
        return 0;
    }
    case WM_LBUTTONUP: case WM_RBUTTONUP:
        if (GetCapture()==hwnd) ReleaseCapture();
        return 0;
    case WM_RBUTTONDOWN:
    case WM_LBUTTONDOWN: {
        V p=layout.logical(GET_X_LPARAM(lp),GET_Y_LPARAM(lp));
        A action=layout.hit(p);
        if (action==A::canvas3d && !app.compiling) {
            if (msg==WM_RBUTTONDOWN && app.view!=View::orbit) return 0;
            win->dragging=msg==WM_RBUTTONDOWN?2:1;
            win->lastPoint=p;SetCapture(hwnd);
        } else if (msg==WM_LBUTTONDOWN && action!=A::none) win->perform(hwnd,action,layout.world(p));
        return 0;
    }
    case WM_MOUSEWHEEL:
        if (app.page==Page::map && app.spatial()) {
            POINT cursor{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
            ScreenToClient(hwnd,&cursor);
            if (layout.viewport.contains(layout.logical(cursor.x,cursor.y))) {
                app.zoomView(double(GET_WHEEL_DELTA_WPARAM(wp))/WHEEL_DELTA);
                InvalidateRect(hwnd,nullptr,FALSE);
            }
            return 0;
        }
        if (app.page==Page::profiles) {
            win->perform(hwnd,GET_WHEEL_DELTA_WPARAM(wp)>0?A::profilePrev:A::profileNext);
        } else if (app.page==Page::build) {
            app.scrollLog(3*GET_WHEEL_DELTA_WPARAM(wp)/WHEEL_DELTA);
            InvalidateRect(hwnd,nullptr,FALSE);
        }
        return 0;
    case WM_CHAR:
        if (app.editor.focus>=0) {
            app.editor.type(wchar_t(wp));
            InvalidateRect(hwnd,nullptr,FALSE);
        }
        return 0;
    case WM_KEYUP:
        if (win->patrolKey(hwnd,wp,false)) return 0;
        break;
    case WM_KEYDOWN:
        if (app.compiling) return 0;
        if (app.page==Page::generator) {
            if (app.seedFocus) {
                if (wp==VK_ESCAPE) app.seedFocus=false;
                else if (wp==VK_RETURN) {
                    if (!app.typedSeed.empty()) app.options.seed=unsigned(std::stoul(app.typedSeed));
                    app.refreshCourse();
                } else if (wp==VK_BACK && !app.typedSeed.empty()) app.typedSeed.pop_back();
                else if (app.typedSeed.size()<5) {
                    if (wp>='0' && wp<='9') app.typedSeed+=char(wp);
                    if (wp>=VK_NUMPAD0 && wp<=VK_NUMPAD9) app.typedSeed+=char('0'+wp-VK_NUMPAD0);
                }
                InvalidateRect(hwnd,nullptr,FALSE);return 0;
            }
            if (lp&(1<<30)) return 0;
            if (wp==VK_ESCAPE || wp=='G') win->perform(hwnd,A::mapPage);
            else if (wp==VK_SPACE) win->perform(hwnd,A::randomize);
            else if (wp==VK_RETURN) win->perform(hwnd,A::openGenerated);
            else if (wp=='S' && GetKeyState(VK_CONTROL)<0) win->perform(hwnd,A::saveGenerated);
            else if (wp=='1') win->perform(hwnd,A::mapPage);
            else if (wp=='2' && WITH_PROJECT) win->perform(hwnd,A::tunePage);
            else if (wp=='3') win->perform(hwnd,A::scopePage);
            else if (wp=='4') win->perform(hwnd,A::buildPage);
            return 0;
        }
        if (app.editor.focus>=0) {
            int i=app.editor.focus;
            if (wp==VK_ESCAPE) app.editor.select(-1);
            else if (wp==VK_RETURN || wp==VK_TAB) {
                if (app.editor.commit() && wp==VK_TAB)
                    app.editor.select((i+(GetKeyState(VK_SHIFT)<0?T_COUNT-1:1))%T_COUNT);
            } else if ((wp==VK_UP || wp==VK_DOWN) && app.editor.commit()) {
                app.editor.adjust(i,wp==VK_UP?1:-1);
                app.editor.select(i);
            }
            InvalidateRect(hwnd,nullptr,FALSE);
            return 0;
        }
        if ((lp&(1<<30)) && wp!=VK_RIGHT && wp!=VK_UP && wp!=VK_DOWN) return 0;
        if (win->patrolKey(hwnd,wp,true)) return 0;
        switch (wp) {
        case 'V':
            if (app.page==Page::map) win->perform(hwnd,A(int(A::topView)+(int(app.view)+1)%(app.showDemo?3:4)));
            break;
        case 'G': win->perform(hwnd,A::generator); break;
        case 'M': win->perform(hwnd,A::patrol); break;
        case VK_SPACE: win->perform(hwnd,A::play); break;
        case VK_RIGHT: win->perform(hwnd,A::step); break;
        case VK_UP: win->perform(hwnd,A::faster); break;
        case VK_DOWN: win->perform(hwnd,A::slower); break;
        case '1': win->perform(hwnd,A::mapPage); break;
        case '2': if (WITH_PROJECT) win->perform(hwnd,A::tunePage); break;
        case '3': win->perform(hwnd,A::scopePage); break;
        case '4': win->perform(hwnd,A::buildPage); break;
        case VK_F10:
            if (app.page!=Page::build) win->perform(hwnd,A::buildPage);
            else win->perform(hwnd,app.deviceTab?A::makeHex:A::compile);
            break;
        case 'I': win->perform(hwnd,A::ipmPage); break;
        case 'R': win->perform(hwnd,A::reset); break;
        case VK_F5: win->perform(hwnd,A::reload); break;
        case VK_F6: win->perform(hwnd,A::noise); break;
        case VK_F7: win->perform(hwnd,A::preset); break;
        case VK_F8: win->perform(hwnd,A::threshold); break;
        case VK_F9: win->perform(hwnd,A::cornerPause); break;
        case VK_PRIOR: win->perform(hwnd,A::prev); break;
        case VK_NEXT: win->perform(hwnd,A::next); break;
        case VK_ESCAPE: app.releaseKeys(); app.running=false; InvalidateRect(hwnd,nullptr,FALSE); break;
        }
        return 0;
    case WM_DESTROY: KillTimer(hwnd,1); PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(hwnd,msg,wp,lp);
}

void openWindow(Window &win) {
    HINSTANCE instance=GetModuleHandleW(nullptr);
    WNDCLASSW cls{};
    cls.hInstance=instance;
    cls.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(101));
    cls.lpszClassName=L"Cyt4bb7Sim";
    cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    cls.lpfnWndProc=procedure;
    if (!RegisterClassW(&cls)) throw std::runtime_error("Window class unavailable");
    RECT work;
    SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
    double scale=std::min({(work.right-work.left)*.92/1280,(work.bottom-work.top-50)*.94/830,1.55});
    RECT box{0,0,LONG(1280*scale),LONG(830*scale)};
    AdjustWindowRect(&box,WS_OVERLAPPEDWINDOW,FALSE);
    int w=box.right-box.left,h=box.bottom-box.top;
    HWND hwnd=CreateWindowW(cls.lpszClassName,RING_TRIAL?L"CYT4BB7  ·  环岛试参  ·  调参与仿真":L"CYT4BB7  ·  调参与循迹仿真",
        WS_OVERLAPPEDWINDOW,(work.left+work.right-w)/2,(work.top+work.bottom-h)/2,
        w,h,nullptr,nullptr,instance,&win);
    if (!hwnd) throw std::runtime_error("Cannot create window");
    if (!win.app.buildStatus.empty())
        SetWindowTextW(hwnd,(std::wstring(RING_TRIAL?L"CYT4BB7  ·  环岛试参":L"CYT4BB7  ·  调参与循迹仿真")+
                        L"    /    已编译  "+wide(BUILD_ID)).c_str());
    ShowWindow(hwnd,SW_SHOW);
    MSG msg{};
    while (GetMessageW(&msg,nullptr,0,0)>0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
}
}

int main(int argc,char **argv) {
    SetProcessDPIAware();
    wchar_t file[32768];
    GetModuleFileNameW(nullptr,file,32768);
    const bool smoke=argc>1 && std::string(argv[1])=="--smoke";
    if (!smoke) SetCurrentDirectoryW(fs::path(file).parent_path().c_str());
    ULONG_PTR token{};
    Gdiplus::GdiplusStartupInput input;
    if (Gdiplus::GdiplusStartup(&token,&input,nullptr)!=Gdiplus::Ok) return 1;
    int result=0;
    try {
        Window win;
        const bool selectMap=argc==3 && std::string(argv[1])=="--map";
        if (selectMap || (RING_TRIAL && (argc<2 || std::string(argv[1])!="--preview"))) {
            auto &maps=win.app.maps;
            const auto name=selectMap?argv[2]:"04-ring";
            auto it=std::find_if(maps.begin(),maps.end(),[&](const auto &m){return m.stem()==name;});
            if (selectMap && it==maps.end()) throw std::runtime_error("Unknown map");
            if (it!=maps.end()) win.app.reload(int(it-maps.begin()));
            win.app.act(Action::firmware);
        }
        if (WITH_PROJECT && (argc<2 || std::string(argv[1])=="--project")) win.app.act(Action::firmware);
        if (argc>=2 && std::string(argv[1])=="--resume") win.builder.resume(win.app,argc,argv);
        if (smoke) {
            if (WITH_PROJECT) win.app.act(Action::firmware);
            win.app.step();
            win.screen.render(win.app,1280,830);
        } else if (argc>=5 && std::string(argv[1])=="--preview") {
            int track=std::stoi(argv[2]), frames=std::stoi(argv[3]);
            if (track<1 || track>int(win.app.maps.size())) throw std::runtime_error("Bad track");
            if (track!=1) win.app.reload(track-1);
            for (int i=5;i<argc;++i) {
                std::string option=argv[i];
                if (option=="tune" && WITH_PROJECT) win.app.page=Page::tune;
                if (option=="profiles") win.app.act(Action::profiles);
                if (option=="device") {win.app.page=Page::build;win.app.deviceTab=true;win.builder.readLog(win.app);}
                if (option=="generator") win.app.act(Action::generator);
                if (option=="chase") win.app.act(Action::chaseView);
                if (option=="orbit") win.app.act(Action::orbitView);
                if (option=="sensor") win.app.act(Action::sensorView);
                if (option=="front") win.app.chase.azimuth=3.14;
                if (option=="scope") win.app.page=Page::scope;
                if (option=="build") {win.app.page=Page::build; win.builder.readLog(win.app);}
                if (option=="overlay") win.app.overlay=true;
                if (option=="demo") win.app.act(Action::demo);
                if (option=="project") win.app.act(Action::firmware);
                if (option=="patrol") win.app.act(Action::patrol);
                if (option=="ipm") win.app.act(Action::ipmPage);
                if (option=="points") win.app.showPoints=true;
                if (option=="legacy" || option=="table")
                    throw std::runtime_error("Camera is fixed. Use ipm to inspect the raw frame.");
                if (option=="seed") win.app.viewSeed=true;
                for (auto mode:presets)
                    if (option==noiseName(mode)) win.app.setNoise(mode);
            }
            for (int i=0;i<frames && !win.app.done();++i) win.app.step();
            win.screen.render(win.app,1280,830);
            win.screen.save(argv[4]);
        } else openWindow(win);
    } catch (const std::exception &e) {
        if (smoke || (argc>1 && std::string(argv[1])=="--preview")) std::ofstream("preview-error.txt")<<e.what();
        else MessageBoxW(nullptr,wide(e.what()).c_str(),L"无法启动仿真，请检查 maps 目录",MB_ICONERROR);
        result=1;
    }
    Gdiplus::GdiplusShutdown(token);
    return result;
}
