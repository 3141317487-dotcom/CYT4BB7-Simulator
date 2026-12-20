// Run from a disposable standalone simulator copy as simulator-solo.exe.
// The linker must be able to publish over a busy executable on Windows.
#include "desktop.hpp"
#include <cassert>
#include <iostream>

int main() {
    App app;
    app.reload(2);
    app.act(Action::ipmPage);
    app.act(Action::faster);
    app.act(Action::pace);
    app.setNoise(Noise::grain);
    app.reset(app.sim->track.at(1.25));
    Builder b;
    auto build=[&](){
        b.start(app);
        assert(app.compiling && b.process);
        assert(WaitForSingleObject(b.process,90000)==WAIT_OBJECT_0);
        DWORD result;
        assert(GetExitCodeProcess(b.process,&result));
        b.readLog(app);
        for (auto &line:app.log) std::wcout<<line<<std::endl;
        assert(!app.log.empty());
        return result;
    };
    // A missing build script must leave the running session usable.
    if (!fs::exists("disposable-test")) return 2;
    fs::rename("build.py","build.paused");
    b.start(app);
    fs::rename("build.paused","build.py");
    assert(!app.compiling && app.buildFailed);
    auto before=fs::file_size(b.target+L".exe");
    std::ofstream("src/intentional-test-error.cpp")<<"#error compiler failure test\n";
    assert(build()!=0);
    b.poll(app,nullptr);
    assert(app.buildFailed && !app.compiling && before==fs::file_size(b.target+L".exe"));
    fs::rename("src/intentional-test-error.cpp","test-error.txt");
    assert(build()==0);
    b.release();
    assert(fs::exists("build/solo/previous.exe"));
    std::wistringstream stream(b.resumeCommand(app));
    std::wstring arg;
    std::vector<std::string> args;
    while (stream>>std::quoted(arg)) args.emplace_back(arg.begin(),arg.end());
    std::vector<char*> argv;
    for (auto &s:args) argv.push_back(s.data());
    App restored;
    b.resume(restored,int(args.size()),argv.data());
    assert(restored.index==app.index && restored.sim->camera.view==CameraView::raised);
    assert(restored.rate()==2 && restored.sim->noise==Noise::grain && restored.sim->speed==1.1);
    assert(restored.start.p.x==app.start.p.x && restored.start.p.y==app.start.p.y);
    std::cout<<"PASS  live build, log, failure, locked exe replacement, session restore\n";
}