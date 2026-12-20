#pragma once
#include "ui.hpp"
#include <shellapi.h>
#include <fstream>
#include <sstream>

inline std::wstring serialPorts() {
    std::wstring list;
    wchar_t target[1024];
    for (int i=1;i<=256;++i) {
        auto name=L"COM"+std::to_wstring(i);
        if (QueryDosDeviceW(name.c_str(),target,1024)) {
            if (!list.empty()) list+=L"     ";
            list+=name;
        }
    }
    return list;
}

inline bool launch(std::wstring command,HANDLE *child=nullptr,HANDLE output=nullptr) {
    STARTUPINFOW si{};
    si.cb=sizeof(si);
    if (output) {
        si.dwFlags=STARTF_USESTDHANDLES;
        si.hStdOutput=si.hStdError=output;
        SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};
        si.hStdInput=CreateFileW(L"NUL",GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,&sa,OPEN_EXISTING,0,nullptr);
    }
    PROCESS_INFORMATION pi{};
    bool ok=CreateProcessW(nullptr,command.data(),nullptr,nullptr,output!=nullptr,
                           CREATE_NO_WINDOW,nullptr,nullptr,&si,&pi);
    if (output) CloseHandle(si.hStdInput);
    if (!ok) return false;
    CloseHandle(pi.hThread);
    if (child) *child=pi.hProcess;
    else CloseHandle(pi.hProcess);
    return true;
}

struct Builder {
    const std::wstring target=!WITH_PROJECT?L"simulator-solo":RING_TRIAL?L"simulator-ring":L"simulator";
    const fs::path log=fs::path("build")/(target+L".log");
    bool writing=false;
    Action job=Action::compile;
    const fs::path deviceLog="build/firmware.log";
    fs::path logPath(const App &app) const { return app.deviceTab?deviceLog:log; }
    std::wstring confirmation;
    void inspectImage(App &app) const {
        app.imageInfo.clear();
        std::ifstream info("build/firmware/image.json");
        std::string line;
        while (std::getline(info,line)) {
            if (line.find("\"created\": \"")!=std::string::npos)
                app.imageInfo=wide(line.substr(line.find(": \"")+3,19));
            if (line.find(".hex\": \"")!=std::string::npos)
                app.imageInfo+=L"     SHA-256  "+wide(line.substr(line.find(": \"")+3,12));
        }
    }
    HANDLE process=nullptr, lock=nullptr;
    ULONGLONG nextPoll=0;
    ~Builder() { release(); }
    void release() {
        if (process) CloseHandle(process);
        if (lock) CloseHandle(lock);
        process=lock=nullptr;
    }
    void readLog(App &app) {
        app.log.clear();
        if (app.deviceTab) inspectImage(app);
        std::ifstream file(logPath(app));
        std::string line;
        while (std::getline(file,line)) {
            if (line.rfind("CONFIRM ",0)==0) {confirmation=wide(line.substr(8));continue;}
            auto text=wide(line);
            for (size_t i=0;i<text.size();i+=84) app.log.push_back(text.substr(i,84));
        }
        app.scrollLog(0);
    }
    void start(App &app,Action op=Action::compile,bool confirmed=false) {
        if (app.compiling) return;
        job=op;
        app.deviceTab=job!=Action::compile;
        if (app.deviceTab && !WITH_PROJECT) return;
        if (!confirmed) confirmation.clear();
        app.running=false;
        app.page=Page::build;
        app.logOffset=0;
        app.buildFailed=true;
        if (!fs::exists("build.py") || (app.deviceTab && !fs::exists("firmware.py"))) {
            app.buildStatus=L"缺少构建脚本，请从完整仿真工程目录编译。";
            return;
        }
        fs::create_directories("build");
        lock=CreateMutexW(nullptr,FALSE,(L"Local\\CYT4BB7-build-"+(app.deviceTab?L"firmware":target)).c_str());
        if (!lock || GetLastError()==ERROR_ALREADY_EXISTS) {
            release();
            app.buildStatus=L"另一个窗口正在编译，请稍后重试。";
            return;
        }
        SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};
        auto file=CreateFileW(logPath(app).c_str(),GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,&sa,
                              CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
        if (file==INVALID_HANDLE_VALUE) {
            release();
            app.buildStatus=L"无法写入编译日志，请检查 build 目录。";
            return;
        }
        std::wstring cmd=L"python.exe -X utf8 -u build.py --live";
        if (app.deviceTab) {
            cmd=L"python.exe -X utf8 -u firmware.py ";
            if (op==Action::makeHex) cmd+=L"build";
            else if (confirmed) cmd+=L"flash --confirm "+confirmation;
            else cmd+=L"check";
        } else {
            if (!WITH_PROJECT) cmd+=L" --solo";
            if (RING_TRIAL) cmd+=L" --ring";
        }
        writing=confirmed;
        bool started=launch(cmd,&process,file);
        CloseHandle(file);
        if (!started) {
            release();
            app.buildStatus=L"未能启动 Python，请检查 PATH。";
            return;
        }
        app.log.clear();
        app.buildStatus=!app.deviceTab?L"正在编译  ·  仿真已暂停":
            job==Action::makeHex?L"IAR 正在全量编译 M7_0，请稍候…":
            confirmed?L"正在烧录，切勿断电或拔出调试器…":L"正在检查源码、固件与 C-SPY 配置…";
        app.compiling=true;
        app.buildFailed=false;
    }
    std::wstring resumeCommand(const App &a) const {
        std::wostringstream cmd;
        cmd<<L"\""<<fs::absolute(target+L".exe").wstring()<<L"\" --resume "<<std::setprecision(17)
           <<a.index<<' '<<0<<' '<<int(a.sim->noise)<<' '<<int(a.preset)
           <<' '<<a.sim->speed<<' '<<a.paceIndex<<' '<<a.sim->reference<<' '<<a.pauseOnCorners
           <<' '<<a.viewSeed<<' '<<a.overlay<<' '<<a.start.p.x<<' '<<a.start.p.y<<' '<<a.start.a;
        return cmd.str();
    }
    void resume(App &a,int argc,char **argv) {
        if (argc!=15) throw std::runtime_error("Bad resume arguments");
        auto arg=[&](int pos,int low,int high){return std::clamp(std::stoi(argv[pos]),low,high);};
        a.reload(arg(2,0,int(a.maps.size())-1));
        // Ignore legacy camera IDs in sessions from older builds.
        a.sim->noise=Noise(arg(4,0,5));
        a.preset=Noise(arg(5,1,5));
        a.sim->setSpeed(std::stod(argv[6]));
        a.paceIndex=arg(7,0,4);
        a.sim->reference=!WITH_PROJECT || arg(8,0,1);
        a.pauseOnCorners=arg(9,0,1);
        a.viewSeed=arg(10,0,1);
        a.overlay=arg(11,0,1);
        a.reset({{std::stod(argv[12]),std::stod(argv[13])},std::stod(argv[14])});
        a.buildStatus=L"编译成功，已载入当前版本  "+wide(BUILD_ID);
        readLog(a);
    }
    void poll(App &app,HWND window) {
        if (!process || GetTickCount64()<nextPoll) return;
        nextPoll=GetTickCount64()+250;
        DWORD result=STILL_ACTIVE;
        GetExitCodeProcess(process,&result);
        readLog(app);
        InvalidateRect(window,nullptr,FALSE);
        if (result==STILL_ACTIVE) return;
        if (app.deviceTab) {
            if (job==Action::makeHex) {
                std::error_code ec;
                fs::copy_file(deviceLog,"build/firmware-build.log",fs::copy_options::overwrite_existing,ec);
            }
            release();
            app.buildFailed=result!=0;
            if (result) app.buildStatus=writing?L"烧录失败，请查看日志并检查连接。":L"未完成，请检查下方日志。未执行烧录。";
            else if (job==Action::makeHex) app.buildStatus=L"HEX 与 OUT 已生成，文件校验通过。未烧录。";
            else if (writing) app.buildStatus=L"C-SPY 下载命令已完成。请在板端确认运行状态。";
            else app.buildStatus=L"离线预检通过，尚未连接调试器。";
            if (!result && job==Action::burn && !writing) {
                if (confirmation.size()!=64 || confirmation.find_first_not_of(L"0123456789abcdef")!=std::wstring::npos) {
                    app.buildFailed=true; app.buildStatus=L"固件标识无效，请重新生成。";
                } else {
                    auto msg=L"将覆盖所连接的 CYT4BB7 板载 M7_0 程序。\n\n"+app.imageInfo+
                        L"\nCMSIS-DAP  /  SWD  /  Debug\n\n使用本次 HEX 同批生成的 OUT，不包含仿真调参。"
                        L"\n请只连接一块目标板，确认车辆已架空且驱动电源已断开。\n\n确认烧录？";
                    bool yes=MessageBoxW(window,msg.c_str(),L"确认写入实车固件",MB_YESNO|MB_DEFBUTTON2|MB_ICONWARNING)==IDYES;
                    if (yes) {app.compiling=false;start(app,Action::burn,true);return;}
                    app.buildStatus=L"已取消烧录，未写入设备。";
                }
            }
            app.compiling=false;
            writing=false;
            InvalidateRect(window,nullptr,FALSE);
            return;
        }
        app.compiling=false;
        app.buildFailed=true;
        if (result) app.buildStatus=L"编译失败，当前版本仍可用。请查看日志并重试。";
        else if (!launch(resumeCommand(app))) app.buildStatus=L"编译成功，但启动失败，请手动打开新程序。";
        else PostMessageW(window,WM_CLOSE,0,0);
        release();
    }
};