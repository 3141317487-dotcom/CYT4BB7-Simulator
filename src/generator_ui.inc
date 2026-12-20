    void generatePage() {
        using A=Action;
        const auto &p=app.preview;
        const auto &o=app.options;
        panel({20,86,830,724},14,paper,hair);
        label({44,101,236,40},L"随机赛道",22,ink,true);
        label({277,102,545,38},fmt(L"场地 %.2f × %.2f m     /     主线 %.1f m     /     道宽 45 cm",p.w,p.h,p.length),14,muted,false,StringAlignmentFar);
        Box b{41,155,787,535};
        panel(b,10,navy);
        double k=layout.ppm=std::min((b.w-26)/p.w,(b.h-26)/p.h);
        layout.corner={b.x+(b.w-k*p.w)/2,b.y+(b.h-k*p.h)/2};
        auto world=[&](V v){return layout.corner+v*k;};
        for (int x=0;x<=int(p.w);++x) line(world({double(x),0}),world({double(x),p.h}),0x15ffffff,1);
        for (int y=0;y<=int(p.h);++y) line(world({0,double(y)}),world({p.w,double(y)}),0x15ffffff,1);
        drawRoad(p.road,p.rings,.45);
        for (size_t i=0;i<p.crosses.size();i+=2) {
            auto c=world(p.crosses[i].pose.p);
            line(c-V{5,0},c+V{5,0},violet,3);
            line(c-V{0,5},c+V{0,5},violet,3);
        }
        for (size_t i=0;i<p.rings.size();++i) {
            auto &r=p.rings[i];
            auto base=r.tangent.pose;
            bool twin=(i && p.rings[i-1].tangent.s==r.tangent.s) ||
                (i+1<p.rings.size() && p.rings[i+1].tangent.s==r.tangent.s);
            dot(world(base.p+base.forward().right()*(r.radius*r.side)),5,twin?yellow:0xff48dfc2);
        }
        auto start=world(p.road.front().start.p);
        line(start-V{7,0},start+V{8,0},orange,4);
        line(start+V{2,-6},start+V{8,0},orange,4);
        line(start+V{2,6},start+V{8,0},orange,4);
        auto legend=[&](int x,Ink color,const wchar_t *text) {
            dot({double(x),722},5,color);
            label({float(x+13),706,125,32},text,14,ink);
        };
        legend(55,orange,L"发车方向");legend(197,violet,L"十字路口");
        legend(341,teal,L"普通环岛");legend(482,yellow,L"八字环岛");
        label({598,705,224,34},fmt(L"最小半径 %.0f cm",100*p.minRadius),14,muted,false,StringAlignmentFar);
        fill({44,751,779,1},hair);
        label({45,759,779,36},app.courseNote.empty()?L"彩色标记仅用于预览。按空格换图，回车载入，Esc 返回。":app.courseNote,
              14,app.courseNote.empty()?muted:teal);
        panel({866,86,394,724},14,paper,hair);
        label({890,101,310,40},L"生成设置",20,ink,true);
        label({891,154,220,28},L"弯道风格",15,ink,true);
        const wchar_t *styles[]={L"舒缓",L"混合",L"密集"};
        for (int i=0;i<3;++i) button({891.f+118*i,191,109,39},styles[i],Action(int(A::gentle)+i),false,o.style==i);
        label({892,237,343,27},o.style==0?L"长缓弯为主，适合基础循迹。":o.style==1?
              L"组合 S 弯、不同半径的圆弧和折返弯。":L"增加连续转向和急弯，测试丢线恢复。",13,muted);
        fill({891,276,344,1},hair);
        auto count=[&](float y,const wchar_t *title,int val,int max,A less,A more){
            label({891,y,155,38},title,15,ink,true);
            center({1057,y,36,38},std::to_wstring(val),18,teal,true);
            if (val>0) button({1014,y,38,38},L"−",less);
            else center({1014,y,38,38},L"−",17,hair);
            if (val<max) button({1098,y,38,38},L"+",more);
            else center({1098,y,38,38},L"+",17,hair);
            label({1154,y,82,38},fmt(L"0 – %d 个",max),13,muted,false,StringAlignmentFar);
        };
        count(298,L"十字路口",o.crosses,4,A::fewerCross,A::moreCross);
        count(359,L"普通环岛",o.singles,3,A::fewerRing,A::moreRing);
        label({891,419,120,38},L"八字环岛",15,ink,true);
        button({1014,419,122,38},o.eight?L"已开启":L"已关闭",A::eight,false,o.eight);
        label({1150,419,86,38},L"最多 1 个",13,muted,false,StringAlignmentFar);
        fill({891,478,344,1},hair);
        label({891,500,120,36},L"随机种子",15,ink,true);
        wstring seed=app.seedFocus?wide(app.typedSeed)+L"│":std::to_wstring(o.seed);
        button({1014,498,122,39},seed,A::seedEdit,false,app.seedFocus);
        button({1146,498,90,39},L"换一张",A::randomize,false,false,false,14);
        label({891,544,345,28},L"点击数字输入种子，同样的设置可复现赛道。",13,muted);
        panel({891,588,344,79},9,bg);
        label({905,595,318,29},L"紧凑十字    /    直行通过，短回环",14,ink,true);
        label({905,625,318,28},L"回环半径 50–58 cm，路口外留直道。",13,muted);
        button({891,693,345,43},L"保存为赛道文件     Ctrl + S",A::saveGenerated);
        button({891,748,345,45},L"载入赛道     Enter",A::openGenerated,false,false,true,16);
    }
