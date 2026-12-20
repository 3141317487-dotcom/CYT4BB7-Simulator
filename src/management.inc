    void library() {
        using A=Action;
        const auto &lib=app.profiles;
        auto p=lib.current();
        bool ok=p && !p->values.warning;
        panel({20,86,362,724},14,paper,hair);
        label({42,101,190,38},L"参数方案",21,ink,true);
        button({253,102,108,36},L"导入文件",A::profileImport,false,false,false,14);
        label({43,145,320,26},fmt(L"%ls    /    %d 个方案    ·    最近更新",RING_TRIAL?L"环岛试参":L"工程版",int(lib.items.size())),13,muted);
        if (!p) {
            center({42,327,318,36},L"还没有保存的方案",17,ink,true);
            center({42,364,318,28},L"将右侧草稿另存，或导入 .cfg 参数文件",13,muted);
        }
        for (int i=lib.first();i<std::min(int(lib.items.size()),lib.first()+Profiles::rows);++i) {
            auto &entry=lib.items[i];
            float y=183+77*(i-lib.first());
            auto action=Action(int(A::profileFirst)+i-lib.first());
            Box b{36,y,330,69};
            bool on=i==lib.selected;
            layout.targets.push_back({b,action});
            panel(b,9,on?mint:app.hover==action?bg:paper,on?0xff93d9cb:hair);
            label({50,y+5,229,30},entry.name,16,on?teal:ink,true);
            label({50,y+34,206,25},entry.date,13,muted);
            if (entry.legacy) center({286,y+9,65,22},entry.path.empty()?L"内置":L"旧版只读",12,muted);
            if (entry.values.warning) center({272,y+35,78,24},L"格式异常",12,leftColor,true);
            else if (same(entry.values.draft,sim.tuning)) center({272,y+35,78,24},L"与生效相同",12,teal);
        }
        if (lib.pages()>1) {
            if (lib.first()) button({42,654,82,32},L"上一页",A::profilePrev,false,false,false,13);
            center({133,654,136,32},fmt(L"%d / %d",lib.first()/Profiles::rows+1,lib.pages()),14,muted);
            if (lib.first()/Profiles::rows+1<lib.pages()) button({279,654,82,32},L"下一页",A::profileNext,false,false,false,13);
        }
        fill({42,701,318,1},hair);
        if (p && !p->legacy) {
            button({42,720,95,36},L"重命名",A::profileRename,false,false,false,14);
            button({145,720,109,36},L"移入归档",A::profileRemove,false,false,false,14);
        }
        if (ok) button({264,720,96,36},L"导出",A::profileExport,false,false,false,14);
        label({42,765,319,26},p && p->legacy && !p->path.empty()?L"原 A/B 文件保留，载入后可另存为新方案。":L"保存和载入仅影响本机仿真。",13,muted);

        panel({398,86,862,724},14,paper,hair);
        label({422,101,527,38},p?L"对比  /  "+p->name:L"参数对比",20,ink,true);
        button({1083,102,152,37},L"草稿另存为…",A::profileNew,false,false,true,14);
        int n=0;
        if (ok) for (int i=0;i<T_COUNT;++i) n+=p->values.draft.v[i]!=sim.tuning.v[i];
        label({422,145,808,25},ok?fmt(L"方案与生效值有 %d 项差异    ·    橙点标记草稿中尚未应用的修改",n):
              p?p->values.message:L"保存草稿后，可在这里逐项查看差异。",14,p&&!ok?leftColor:muted);
        panel({420,181,818,35},6,bg);
        label({438,181,224,35},L"参数名称",14,muted,true);
        center({675,181,150,35},L"已应用",14,muted,true);
        center({860,181,150,35},L"当前草稿",14,muted,true);
        center({1053,181,150,35},L"已选方案",14,teal,true);
        for (int i=0;i<T_COUNT;++i) {
            float y=219+35*i;
            auto value=sim.tuning.v[i],draft=app.editor.draft.v[i];
            bool changed=ok && value!=p->values.draft.v[i];
            if (changed) panel({1037,y+2,181,31},5,mint);
            label({438,y,223,35},params[i].title,15,ink);
            center({675,y,150,35},decimal(value),15,ink);
            center({860,y,150,35},decimal(draft),15,draft==value?ink:teal,draft!=value);
            if (value!=draft) dot({874,y+18},3,orange);
            center({1053,y,150,35},ok?decimal(p->values.draft.v[i]):L"—",15,changed?teal:ink,changed);
            fill({422,y+34,812,1},hair);
        }
        label({424,680,811,38},lib.message.empty()?L"载入只替换草稿。返回调参页，点击「应用并复位」后才会改变仿真。":lib.message,
              14,lib.warning?leftColor:muted);
        button({422,740,128,42},L"返回调参",A::tunePage);
        if (p && !p->legacy) button({873,740,177,42},L"用草稿更新方案",A::profileUpdate);
        if (ok) button({1060,740,175,42},L"载入到草稿",A::profileLoad,false,false,true);
    }

    void buildPage() {
        using A=Action;
        bool hw=app.deviceTab,busy=app.compiling,ready=!app.imageInfo.empty();
        int warnings=0;
        for (const auto &line:app.log) warnings+=line.find(L"Warning[")!=wstring::npos;
        panel({20,86,1240,149},14,paper,hair);
        label({44,101,129,40},L"构建中心",21,ink,true);
        if (!busy) {
            button({192,103,116,36},L"PC 仿真",A::pcTab,false,!hw,false,14);
            if (WITH_PROJECT) button({315,103,122,36},L"实车固件",A::deviceTab,false,hw,false,14);
            if (hw) {
                button({776,102,161,39},L"生成 HEX   F10",A::makeHex,false,false,true,15);
                if (ready) {
                    button({947,102,132,39},L"离线预检",A::checkDevice);
                    button({1089,102,146,39},L"烧录到设备…",A::burn);
                } else center({949,102,286,39},L"生成成功后可预检和烧录",14,muted);
            } else button({1043,101,192,41},L"编译并重启   F10",A::compile,false,false,true);
        } else label({192,102,1000,40},hw?L"实车固件   /   任务进行中":L"PC 仿真   /   任务进行中",16,teal,true);
        label({45,145,1188,30},hw?L"读取已保存的 M7_0 工程，独立生成 HEX 和 OUT。仿真参数、环岛试参补丁均不写入固件。":
            L"重建 Windows 仿真器，保留赛道、摆车点和车速，恢复编译默认参数。请先保存需要的参数方案。",14,muted);
        panel({42,182,1195,38},7,app.buildFailed?0xffffece6:mint);
        dot({60,201},4,app.buildFailed?leftColor:teal);
        label({75,182,1149,38},app.buildStatus.empty()?(hw?(ready?L"已有固件，烧录前会重新核对源码和文件。":L"请先生成实车固件。"):L"就绪    ·    编译仿真器不会生成或下载实车固件。"):app.buildStatus,14,app.buildFailed?0xffb64619:teal,true);
        panel({20,251,832,558},14,paper,hair);
        label({43,264,225,36},L"任务日志",17,ink,true);
        label({184,264,280,36},L"滚轮查看历史输出",13,muted);
        if (warnings) {
            panel({561,267,130,28},6,0xfffff3e5);
            center({561,267,130,28},fmt(L"%d 条编译警告",warnings),13,0xff9e570d,true);
        }
        if (!app.log.empty()) button({708,264,121,34},L"完整日志",A::logFile,false,false,false,14);
        panel({40,312,792,474},9,dark);
        int end=int(app.log.size())-app.logOffset;
        if (app.log.empty()) label({61,331,730,30},busy?L"等待工具输出…":L"运行任务后在此显示日志",15,0xffa7bcd2);
        float y=325;
        for (int i=std::max(0,end-20);i<end;++i,y+=22) {
            auto &s=app.log[i];
            bool error=s.find(L"Error[")!=wstring::npos || s.find(L"ERROR")!=wstring::npos || s.find(L"failed")!=wstring::npos;
            bool warn=s.find(L"Warning[")!=wstring::npos;
            label({59,y,752,22},s,14,error?0xffffa389:warn?0xffffcd75:0xffdae7f2,false,StringAlignmentNear,true);
        }
        panel({868,251,392,558},14,paper,hair);
        label({892,263,310,37},hw?L"实车目标":L"仿真目标",17,ink,true);
        auto item=[&](float y,const wchar_t *title,wstring value){
            label({893,y,112,39},title,14,muted);
            label({1007,y,228,39},value,14,ink,true,StringAlignmentFar);
            fill({893,y+39,342,1},hair);
        };
        item(311,L"目标",hw?L"CYT4BB7  ·  M7_0":!WITH_PROJECT?L"独立 C 版":RING_TRIAL?L"环岛试参":L"工程版");
        item(356,L"工具链",hw?L"IAR EWARM  /  Debug":L"MinGW-w64  /  Python");
        item(401,hw?L"下载配置":L"当前构建",hw?L"CMSIS-DAP  ·  SWD":wide(BUILD_ID));
        item(446,hw?L"上次生成":L"可执行文件",hw?(ready?app.imageInfo.substr(0,19):L"尚未生成"):!WITH_PROJECT?L"simulator-solo.exe":RING_TRIAL?L"simulator-ring.exe":L"simulator.exe");
        if (hw && app.imageInfo.size()>19) item(491,L"HEX 摘要",app.imageInfo.substr(19));
        label({893,552,343,30},hw?L"下载前确认":L"构建说明",15,ink,true);
        label({893,587,345,26},hw?L"离线预检不连接硬件。烧录时只连接一块板，":L"改完代码先保存，再编译并重启。",14,muted);
        label({893,614,345,26},hw?L"使用同批 OUT，由 C-SPY 下载至 M7_0。":L"如果构建失败，当前程序仍可用。",14,muted);
        label({893,641,345,26},hw?L"确认前请架空车辆并断开电机驱动电源。":L"需要保留本次轨迹时，先导出 CSV。",14,muted);
        if (!busy) {
            button({892,732,hw?161.f:344.f,43},L"打开源码目录",A::codeFolder);
            if (hw) button({1066,732,170,43},L"打开固件目录",A::outputFolder);
        }
    }
