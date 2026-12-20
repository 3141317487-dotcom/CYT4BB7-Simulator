// Run from the simulator folder after a project build. This never opens a probe.
#include "desktop.hpp"
#include <cassert>
#include <iostream>
int main() {
    App app;
    Builder b;
    auto task=[&](Action op){
        b.start(app,op);
        assert(app.compiling && b.process && app.deviceTab);
        assert(WaitForSingleObject(b.process,300000)==WAIT_OBJECT_0);
        b.poll(app,GetDesktopWindow());
        assert(!app.compiling && !app.buildFailed && !app.log.empty() && !app.imageInfo.empty());
        std::cout<<"PASS firmware job "<<int(op)<<" ("<<app.log.size()<<" lines)\n";
    };
    task(Action::makeHex);
    task(Action::checkDevice);
    assert(b.confirmation.size()==64);
}
