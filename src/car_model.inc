    static constexpr Color32 carbon=0x273345,rail=0x435169,black=0x111925,alloy=0xb8c8d3,
        amber=0xff9b22,red=0xf34238,board=0x047b72,brass=0xeebb58,blue=0x248ade;
    void wheel(D center,double yaw,double roll,int side) {
        D x={std::cos(yaw),std::sin(yaw),0};
        D y={-x.y*side,x.x*side,0};
        auto axle=[&](double a,double b,double radius,Color32 color,int n=24,double r2=-1) {
            tube(center+y*a,center+y*b,radius,color,n,r2);
        };
        double r=cfg::tyreRadius;
        axle(-.016,.016,r,0x222631,32);
        axle(-.019,-.016,r-.003,0x242935,32,r);
        axle(.016,.019,r,0x303540,32,r-.003);
        axle(.019,.0194,r-.004,0x131821);
        axle(.0194,.0199,.021,alloy);
        axle(.0199,.0204,.019,0x192331);
        for(int j=0;j<6;++j) {
            double angle=roll+j*pi/3;
            D u=x*std::cos(angle)-up*std::sin(angle);
            D v=x*std::sin(angle)+up*std::cos(angle);
            block(center+y*.0208+u*.012,u*.007,v*.0021,y*.0009,amber);
        }
        axle(.0204,.022,.007,amber,12);
        axle(.022,.023,.004,alloy,6);
        axle(.023,.0234,.0018,black,6);
    }
    void electronics(D base) {
        box(base,{.102,.096,.003},board);
        box(base+D{0,0,.003},{.079,.055,.003},0x134767);
        constexpr D X={1,0,0},Y={0,1,0};
        block(base+up*.006,(X+Y)*.009,(X-Y)*.009,up*.002,black);
        for(int s:{-1,1}) {
            for(int i=0;i<14;++i) {
                D pin=base+D{-.034+i*.0052,s*.025,.005};
                box(pin,{.002,.005,.002},brass);
            }
            for(int i=0;i<5;++i) {
                D pin=base+D{-.034+i*.014,s*.037,.005};
                box(pin,{.011,.008,.008},carbon);
                box(pin+up*.004,{.008,.005,.001},alloy);
            }
            for(int end:{-1,1}) {
                D p=base+D{.045*end,.041*s,0};
                tube(p-up*.024,p, .0026,brass,6);
                tube(p,p+up*.0035,.003,alloy,8);
            }
        }
        box(base+D{.038,0,.007},{.016,.014,.008},alloy);
        for (int j=0;j<3;++j)
            box(base+D{-.042,-.010+j*.01,.005},{.005,.005,.004},j==0?0x4cffaf:j==1?red:amber);
    }
    void cameraRig(const Camera &cam) {
        D mount={cam.forwardOffset,cfg::cameraRight,cam.lens.height};
        D u={cam.cs,0,-cam.sn},v={0,1,0},n={cam.sn,0,cam.cs};
        D top=mount-u*.016,root={.008,0,.065};
        // Carbon mast with two clamps, diagonal supports and signal cable.
        tube(root,top,.0048,carbon,12);
        for (int side:{-1,1})
            tube({.051,side*.048,.054},root+(top-root)*.38,.0019,rail,8);
        for(double k:{.06,.38,.88}) {
            D p=root+(top-root)*k;
            tube(p,p+(top-root)*.026,.007,amber,12);
        }
        tube(root+D{0,.006,0},top+D{0,.006,0},.0015,red,6);
        tube(root+D{0,-.006,0},top+D{0,-.006,0},.0015,black,6);
        block(top-u*.003,u*.004,v*.026,n*.017,carbon);
        block(top+u*.002,u*.001,v*.024,n*.015,board);
        block(top+u*.005,u*.003,v*.011,n*.011,black);
        for(double side:{-1.,1.}) {
            for(double h:{-.011,.011}) {
                D screw=top+v*(.020*side)+n*h;
                tube(screw-u*.008,screw+u*.004,.0017,alloy,8);
            }
        }
        tube(mount-u*.010,mount,.009,black,20);
        tube(mount-u*.002,mount+u*.001,.0095,rail,20);
        tube(mount+u*.001,mount+u*.002,.0079,0x091425,20);
        tube(mount+u*.002,mount+u*.0026,.005,0x2863a5,16);
        tube(mount+u*.0026+n*.002,mount+u*.003+n*.002,.0014,0xc3f5ff,10);
        block(top-u*.008,u*.001,v*.011,n*.003,amber);
    }
    void head(Pose rear,const Simulation &sim,bool demo,double travel) {
        frame(rear);
        constexpr double L=cfg::wheelbase,T=cfg::trackWidth*.5,R=cfg::tyreRadius;
        for(int i=0;i<12;++i) {
            double k=i/11.;
            shadow(.10,.015*(1-k),.172-.065*k,.106-.051*k,5+i*2);
        }
        for(int i=0;i<4;++i) for(int j=0;j<5;++j)
            shadow(i<2?0:L,i%2?T:-T,.035-j*.004,.026-j*.002,9+10*j);
        box({.097,0,.025},{.239,.101,.006},black);
        box({.096,0,.029},{.234,.102,.002},rail);
        box({.105,0,.032},{.147,.114,.005},carbon);
        box({.214,0,.036},{.016,.127,.014},carbon);
        box({.222,0,.037},{.006,.127,.012},amber);
        box({-.018,0,.048},{.010,.115,.023},carbon);
        box({-.024,0,.052},{.003,.111,.009},amber);
        for (int s:{-1,1}) {
            box({.098,s*.055,.037},{.142,.005,.011},amber);
            box({-.026,s*.043,.056},{.003,.018,.006},red);
            box({.225,s*.042,.038},{.003,.026,.005},0xe1f9ff);
            // Rear drive units and motor leads.
            tube({0,s*.005,.046},{0,s*.046,.046},.0145,alloy,16);
            tube({0,s*.041,.046},{0,s*.052,.046},.016,carbon,16);
            tube({0,s*.008,.046},{0,s*.012,.046},.015,rail,16);
            tube({0,s*.046,.034},{0,s*T,.031},.005,alloy,10);
            D start={0,s*.032,.057},bend={.031,s*.049,.091},plug={.062,s*.040,.086};
            tube(start,bend,.0024,s>0?red:black,7);
            tube(bend,plug,.0024,s>0?red:black,7);
            // Front wishbones and steering linkages.
            D pivot={L,s*(T-.016),R};
            tube({.169,s*.038,.03},pivot,.004,rail);
            tube({.212,s*.044,.03},pivot,.004,rail);
            tube({.189,0,.056},{.194,s*.063,.047},.0019,alloy);
            tube({.194,s*.063,.046},pivot,.003,amber);
            tube(pivot,{L,s*T,R},.004,alloy);
            tube({.20,s*.029,.069},pivot,.004,carbon);
            for (int j=1;j<8;++j) {
                D d=(pivot-D{.20,s*.029,.069})*.1;
                D p=pivot-d*j;
                tube(p,p+d*.44,.0048,red,7);
            }
        }
        box({.202,0,.070},{.007,.07,.007},rail);
        box({.158,0,.048},{.037,.061,.028},0x1567b1);
        box({.158,0,.064},{.037,.060,.007},carbon);
        tube({.172,0,.066},{.172,0,.074},.008,alloy);
        double turn=demo?0:sim.steer;
        D horn={std::cos(turn),std::sin(turn),0};
        block(D{.172,0,.075}+horn*.01,horn*.015,up.cross(horn)*.003,up*.002,amber);
        box({.081,0,.050},{.105,.080,.031},0x263145);
        for (int s:{-1,1}) box({.081+s*.030,0,.050},{.012,.084,.034},0xe56b15);
        electronics({.082,0,.076});
        box({.023,0,.073},{.031,.103,.003},board);
        for(int s:{-1,1}) {
            for(int i=0;i<5;++i)
                box({.011+i*.005,s*.026,.082},{.002,.036,.012},rail);
            tube({.032,s*.049,.034},{.032,s*.049,.076},.0025,brass,6);
        }
        for(int i=0;i<4;++i) {
            int side=i%2?1:-1;
            wheel({i<2?0:L,side*T,R},demo?0:sim.wheelAngle(i),demo?travel/R:sim.wheelRoll[i],side);
        }
        cameraRig(sim.camera);
    }
    void trailer(Pose p,double travel) {
        frame(p);
        shadow(0,0,.065,.105,75);
        box({0,0,.041},{.061,.130,.035},carbon);
        box({0,0,.081},{.047,.086,.066},0x126c78);
        box({0,0,.115},{.056,.095,.009},amber);
        for (int s:{-1,1}) {
            wheel({0,s*cfg::trackWidth*.5,cfg::tyreRadius},0,travel/cfg::tyreRadius,s);
            tube({0,s*.055,.038},{0,s*.055,.139},.003,alloy);
        }
        box({0,0,.14},{.032,.118,.008},board);
        tube({.015,0,.141},{.031,0,.141},.011,black);
    }
    void overview(const App &a) {
        const auto &path=a.sim->trail;
        if (!a.showDemo && path.size()>1) {
            V prev=path.front();
            for(size_t i=1;i<path.size();++i) {
                V next=path[i],d=next-prev;
                double length=d.len();
                if (length<.001 || (length<.045 && i+1<path.size())) continue;
                V u=d.right()*(.024/length),v=d*(.002/length);
                face(lift(prev-u-v,.0019),lift(prev+u-v,.0019),
                     lift(next+u+v,.0019),lift(next-u+v,.0019),0xfff59314,false);
                prev=next;
            }
        }
        // A ground marker keeps the car visible on the largest maps.
        auto locate=[&](V p,Color32 color) {
            double scale=camera.camera(lift(p)).z/focal*2;
            if(scale<.007) return;
            double radius=std::max(.217,scale*13);
            for (int i=0;i<40;++i) {
                V u=direction(i*pi/20),v=direction((i+1)*pi/20);
                double outer=radius+scale*2.7;
                face(lift(p+u*radius,.0021),lift(p+v*radius,.0021),
                     lift(p+v*outer,.0021),lift(p+u*outer,.0021),color,false);
            }
        };
        auto car=a.showDemo?a.demo.head:a.sim->rear.travel(cfg::wheelbase*.5);
        locate(car.p,0xffffa515);
        if (a.showDemo) locate(a.demo.trailer.p,0xff04b5a3);
    }
    void render(const App &a,int width,int height) {
        begin(width,height);
        auto &sim=*a.sim;
        auto &demo=a.demo;
        ground(sim.track);
        if (a.view==View::orbit) overview(a);
        if (a.showDemo) {
            if (demo.connected) tube(lift(demo.head.p,.041),lift(demo.trailer.p,.041),.005,alloy);
            trailer(demo.trailer,demo.trailerTravel);
        }
        Pose car=a.showDemo?demo.head.travel(-cfg::wheelbase*.5):sim.rear;
        head(car,sim,a.showDemo,demo.headTravel);
        resolve();
    }
