    // Tools occupy the map pane so the camera and transport remain usable.
    void tuning() {
        using A=Action;
        auto &e=app.editor;
        panel({20,86,782,604},14,paper,hair);
        label({42,98,200,36},L"循迹参数",20,ink,true);
        bool dirty=app.pending();
        panel({148,102,103,28},7,dirty?0xfffff3e5:mint);
        center({148,102,103,28},dirty?L"待应用":app.changed()?L"自定义":L"编译默认",13,
               dirty?0xffad530d:teal,true);
        button({507,98,126,37},L"参数方案库",A::profiles,false,false,false,14);
        button({643,98,137,37},L"草稿另存为…",A::profileNew,false,false,true,14);
        label({42,135,740,23},sim.reference || app.showDemo?
              L"应用后切换至工程控制器，并从摆车点重新开始。独立 C 版使用自己的控制逻辑。":
              L"点击数字输入，回车确认。应用后清空本次轨迹，仅影响 PC 仿真。",13,muted);
        fill({42,169,737,1},hair);
        fill({404,186,1,354},hair);
        label({42,179,220,30},L"舵机 PID",16,teal,true);
        label({428,179,220,30},L"视觉与纯追踪",16,teal,true);
        auto field=[&](int i,float x,float y) {
            bool selected=e.focus==i, modified=e.draft.v[i]!=sim.tuning.v[i];
            label({x,y,151,34},params[i].title,14,modified?teal:ink,modified);
            if (modified) dot({x+154,y+17},3,orange);
            button({x+170,y,34,34},L"−",fieldAction(i,0),false,false,false,18);
            auto id=fieldAction(i,1);
            Box edit{x+209,y,98,34};
            layout.targets.push_back({edit,id});
            panel(edit,6,selected?mint:bg,selected||app.hover==id?teal:bg);
            wstring value=selected&&!e.input.empty()?e.input:decimal(e.draft.v[i]);
            center(edit,value+(selected?L"│":L""),15,selected||modified?teal:ink,true);
            button({x+312,y,34,34},L"+",fieldAction(i,2),false,false,false,18);
        };
        for (int i=0;i<T_ROW;i++) field(i,42,216+46*i);
        for (int i=T_ROW;i<T_COUNT;i++) field(i,428,216+46*(i-T_ROW));
        button({42,492,142,34},app.showScan()?L"隐藏起扫线":L"显示起扫线",A::scanOverlay,false,app.showScan(),false,14);
        label({195,490,196,38},sim.reference?L"仅工程控制器":fmt(L"当前行 %d    阈值 %d",
              sim.data.junction.scan_row,sim.data.thresholds.seed),13,muted);
        panel({42,544,738,42},8,bg);
        auto &d=sim.data;
        if (sim.reference || app.showDemo) center({42,544,738,42},L"应用参数后显示工程 PID 实时输出",14,muted);
        else {
            label({55,544,710,42},fmt(L"%ls    P  %+.3f°      I  %+.3f°      D  %+.3f°      舵机  %+.2f°      PWM  %d",
                  d.valid?L"本帧":L"保持",d.terms.p,d.terms.i,d.terms.d,d.servo,d.pwm),14,ink,true);
        }
        wstring note=e.message;
        if (e.focus>=0 && !e.warning) {
            auto p=params[e.focus];
            note=wstring(p.title)+L"    "+decimal(p.low)+L" ～ "+decimal(p.high)+
                (p.step==2?L"（奇数）":p.step==1?L"（整数）":L"")+L"    当前生效值  "+decimal(sim.tuning.v[e.focus]);
        }
        label({43,590,738,30},note.empty()?L"起扫行从顶部第 0 行往下数。环内起扫行用于入环至收尾阶段。":note,
              13,e.warning?leftColor:muted);
        button({42,631,120,38},L"恢复默认",A::defaults);
        button({174,631,120,38},L"撤销草稿",A::discard);
        wstring target=RING_TRIAL?L"环岛试参":L"工程版";
        for (const auto &entry:app.profiles.items) {
            if (!entry.values.warning && same(entry.values.draft,e.draft)) {
                target+=L"  /  "+entry.name;
                break;
            }
        }
        label({308,631,290,38},target,14,muted,false,StringAlignmentFar);
        button({618,631,161,38},L"应用并复位",A::apply,false,false,true);
    }

    void monitor(const ScopeTrace &trace) {
        using A=Action;
        panel({20,86,782,604},14,paper,hair);
        label({42,98,170,40},L"实时监视",20,ink,true);
        label({184,99,437,38},app.showDemo?L"示意模式暂停采集":
              fmt(L"%ls   /   %ls   /   %d Hz",wide(sim.track.name).c_str(),
              sim.reference?L"独立 C 版":RING_TRIAL?L"环岛试参":L"工程版",fps),14,muted);
        button({653,100,126,34},fmt(L"最近 %d 秒  ›",app.scopeSeconds),A::scopeTime,false,false,false,14);
        const auto &last=trace.back();
        auto chart=[&](float y,const wchar_t *title,Ink color,double range,auto first,auto second,
                       const wchar_t *name,bool pairs) {
            dot({48,y+14},4,color);
            label({61,y,335,28},fmt(L"%ls   %+.2f",title,first(last)),14,ink,true);
            if (pairs) {
                dot({408,y+14},4,orange);
                label({420,y,350,28},fmt(L"%ls   %+.2f",name,second(last)),14,ink,true);
            }
            Box b{42,y+34,737,126};
            panel(b,8,0xfff4f8fa);
            const double left=100, width=662;
            double baseline=b.y+(pairs?63:113), scale=(pairs?50.:100.)/range;
            for (int k=-1;k<=1;k++) {
                double v=b.y+63+50*k;
                label({48,float(v-12),44,24},fmt(L"%g",(baseline-v)/scale),12,muted,false,StringAlignmentFar,true);
                line({left,v},{left+width,v},v==baseline?0xffb4c7d4:hair,1);
            }
            for (int k=0;k<=6;k++) {
                double u=left+width*k/6;
                line({u,b.y+13},{u,b.y+113},hair,1);
            }
            std::vector<PointF> a,c;
            for (auto i=trace.rbegin();i!=trace.rend();++i) {
                double x=left+width*(1.-(last.seconds-i->seconds)/app.scopeSeconds);
                auto pos=[&](double v){return point({x,baseline-scale*std::clamp(v,pairs?-range:0.,range)});};
                if (!i->valid) fill({float(x),b.y+4,2,5},leftColor);
                a.push_back(pos(first(*i)));
                if (pairs) c.push_back(pos(second(*i)));
            }
            path(c,orange,1.6f);
            path(a,color,2.f);
        };
        chart(148,L"舵机指令  °",teal,25,[](const ScopePoint &s){return s.servo;},
              [](const ScopePoint &s){return s.pure;},L"纯追踪  °",true);
        chart(323,L"后轴偏差  cm",blue,50,[](const ScopePoint &s){return 100*s.deviation;},
              [](const ScopePoint &){return 0.;},L"",false);
        label({43,490,731,30},L"右端为当前帧，红标表示丢线。超出纵轴的部分按边界显示，CSV 保留原值。",13,muted);
        fill({42,533,737,1},hair);
        label({42,545,300,36},L"真车串口",16,ink,true);
        label({141,545,430,36},L"仅枚举设备  ·  未连接",13,muted);
        button({657,545,121,34},L"刷新端口",A::refreshPorts,false,false,false,14);
        label({43,586,730,31},app.ports.empty()?L"未检测到 COM 端口":app.ports,15,teal,true);
        label({43,622,732,37},L"当前曲线来自仿真。真车帧格式待接入，刷新不会打开串口或发送指令。",13,muted);
    }

#include "management.inc"
