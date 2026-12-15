#include "sim.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

static int checks=0;
static void require(bool yes,const char* label) {
    ++checks;if(!yes) {std::printf("FAIL: %s\n",label);std::exit(1);}
    std::printf("PASS: %s\n",label);
}
static void tick(Sim& s,float seconds) {for(int i=0;i<int(seconds*60);++i) s.step(1.0f/60);}
static double flyingMass(const Sim& s) {double n=0;for(const auto& f:s.flakes) n+=f.mass;return n;}
static std::vector<Monitor> monitors={{{0,301,2560,1901},1853,1.25f},{{2560,0,6400,2160},2088,1.5f}};
static std::vector<RECT> floors={{0,301,2560,1853},{2560,0,6400,2088}};
static void setup(Sim& s,bool demo=false) {
    s.demo=demo;s.snowing=false;s.visitors=false;
    s.setMonitors(monitors);s.setWindows({},floors,0.05f);
}
int main() {
    Sim s(6400,2160);setup(s);
    WinInfo win{reinterpret_cast<HWND>(42),{2800,600,3400,1100},true};
    s.setWindows({win},floors,0.1f);
    for(auto& l:s.ledges) if(!l.floor) std::fill(l.h.begin(),l.h.end(),12.0f);
    double before=s.settled();s.setWindows({},floors,0.1f);
    require(std::fabs(flyingMass(s)-before)<0.1,"closed/minimised window preserves its snow as falling mass");
    tick(s,3);
    require(s.settled()>before*0.80,"detached snow lands on the lower floor");
    s.clear();require(s.flakes.empty()&&s.balls.empty()&&s.settled()==0,"clear is safe with empty particle storage");

    s.setWindows({win},floors,0.1f);
    for(auto& l:s.ledges) if(!l.floor) std::fill(l.h.begin(),l.h.end(),9.0f);
    win.r.left+=15;win.r.right+=15;s.setWindows({win},floors,0.1f);
    require(std::fabs(s.ledge(42)->left-2815)<0.1 && s.ledge(42)->h[10]==9,"window movement carries its snow");
    win.r.right-=300;s.setWindows({win},floors,0.1f);
    require(flyingMass(s)>2500,"narrowing sheds the unsupported half");
    s.clear();s.setWindows({},floors,0.1f);

    Person p;p.id=900;p.key=kFloorKey;p.lx=2555;p.x=2555;p.y=1853;p.dir=1;
    p.job=Person::Job::Traverse;p.traveler=true;p.site=0;p.monitor=0;p.visit=10000;
    Village v;v.key=kFloorKey;v.populated=true;s.villages.push_back(v);s.people.push_back(p);
    // Keep the traveller active while exercising genuine falling between unequal taskbar floors.
    s.visitors=true;tick(s,5);
    const auto it=std::find_if(s.people.begin(),s.people.end(),[](const Person& p){return p.id==900;});
    require(it!=s.people.end()&&it->x>2560 && it->key==(kFloorKey|1),"person crosses to lower monitor and lands without removal");
    require(s.audit.crossings>=1,"person crossing is observed in the shared world");
    require(s.dpiAt(2000,1000)==1.25f&&s.dpiAt(3000,1000)==1.5f,"both monitor DPIs are used in world coordinates");

    Sim b(6400,2160);setup(b);
    b.balls.push_back({2540,1000,400,-80,2,-1,0,0});tick(b,0.3f);
    require(!b.balls.empty()&&b.balls[0].x>2560&&b.audit.ballCrossings==1,"snowball crosses the seam with one continuous trajectory");
    b.mode=2;b.flakes.push_back({2559,900,0,60,1,0,1,0});tick(b,0.1f);
    require(b.audit.flakeCrossings>0,"wind carries flakes across the same seam");
    b.focus=true;b.focusRect={3000,300,3300,1400};b.flakes.push_back({3100,800,0,50,1,0,1,0});tick(b,0.05f);
    require(std::none_of(b.flakes.begin(),b.flakes.end(),[](const Flake& f){return f.x>=3000&&f.x<3300&&f.y>=300&&f.y<1400;}),"focus mode clears falling flakes from the active rectangle");

    Sim hand(6400,2160);setup(hand);hand.setCursor(3000,2086,true);hand.step(1.0f/60);
    for(auto& l:hand.ledges) if(l.floor) std::fill(l.h.begin(),l.h.end(),18.0f);
    hand.hands(true,true);tick(hand,0.6f);require(hand.heldRadius>0,"mitten scoops and packs settled snow");
    hand.setCursor(3200,1900,true);hand.hands(true,false);hand.step(1.0f/60);
    require(hand.audit.scoops==1&&!hand.balls.empty()&&hand.balls.back().vx>0,"release throws snow with the mouse velocity");
    Person hp;hp.id=55;hp.key=kFloorKey|1;hp.x=3500;hp.lx=940;hp.y=2070;hand.people.push_back(hp);
    hand.setCursor(3500,2064,true);hand.hands(true,true);hand.step(1.0f/60);
    require(hand.heldPerson==55&&hand.people.back().held,"mitten can pick up a visitor");
    hand.hands(false,false);hand.step(1.0f/60);
    require(!hand.people.back().held&&hand.people.back().mode==Person::Mode::Fall,"releasing a visitor restores gravity");

    Sim physics(6400,2160);setup(physics);
    auto& pile=physics.ledges.front();pile.h[100]=38;
    tick(physics,1);
    require(pile.h[100]<38&&pile.h[99]>0,"loose snow slides from steep piles");
    float height=pile.h[100];tick(physics,9);
    require(pile.hard[100]>0.04f&&pile.h[100]<height,"snow hardens and compacts with time");
    physics.setWindows({win},floors,0.1f);
    for(auto& l:physics.ledges) if(!l.floor) l.cornice[1]=22;
    tick(physics,0.2f);
    require(flyingMass(physics)>50,"an unstable cornice breaks into falling snow");
    tick(physics,3);
    require(!physics.icicles.empty(),"new windows grow top and bottom icicles");
    auto ice=physics.icicles.front();const auto* iceLedge=physics.ledge(ice.key);
    for(auto& ic:physics.icicles) ic.length=12;
    physics.setCursor(iceLedge->left+ice.lx,iceLedge->top+ice.y+5,true);tick(physics,0.05f);
    require(physics.audit.icicleBreaks>0,"cursor contact breaks ice into falling shards");

    Sim interaction(6400,2160);setup(interaction);
    Person friendly;friendly.id=77;friendly.key=kFloorKey|1;friendly.x=3600;friendly.lx=1040;friendly.y=2088;
    friendly.job=Person::Job::Idle;friendly.jobT=20;friendly.cursorCd=0;
    interaction.people.push_back(friendly);interaction.setCursor(3650,2076,true);tick(interaction,0.05f);
    require(interaction.audit.cursorThrows>0,"nearby visitors sometimes throw at the cursor");
    {
        // The left monitor's floor (1853) is higher than the main one's (2088): a ladder up the screen edge.
        Sim edge(6400,2160);setup(edge);edge.visitors=true;
        Person up;up.id=91;up.key=kFloorKey|1;up.lx=6;up.x=2566;up.y=2088;up.dir=-1;
        up.job=Person::Job::Wander;up.target=-60;up.visit=1000;
        edge.people.push_back(up);
        bool climbed=false;
        for(int k=0;k<120 && !climbed;++k) {tick(edge,0.05f);for(auto& q:edge.people) if(q.id==91 && q.mode==Person::Mode::Climb) climbed=true;}
        require(climbed,"a visitor reaching a higher monitor floor climbs a ladder at the screen edge");
        tick(edge,4);
        bool arrived=false;
        for(auto& q:edge.people) if(q.id==91) arrived=q.key==(kFloorKey|0) && q.mode==Person::Mode::Walk && q.x<2560 && std::fabs(q.y-1853)<2;
        require(arrived,"the climber steps onto the higher monitor's floor");
        require(edge.edgeLadders.size()==1,"the ladder at the screen edge stays standing");
        Person out;out.id=94;out.key=kFloorKey|0;out.lx=30;out.x=30;out.y=1853;out.dir=-1;out.job=Person::Job::Leave;out.visit=0;
        edge.people.push_back(out);
        tick(edge,6);
        bool still=false;for(auto& q:edge.people) still=still||q.id==94;
        require(!still,"a leaving visitor walks off the outer screen edge");
    }
    {
        // Leaving a window: down a ladder all the way to the floor, then off (no vanishing halfway).
        Sim down(6400,2160);setup(down);down.visitors=true;down.setWindows({win},floors,0.05f);
        const Ledge* wl=nullptr;for(auto& l:down.ledges) if(!l.floor) wl=&l;
        Person lv;lv.id=93;lv.key=wl->key;lv.lx=2;lv.x=wl->left-3*1.5f;lv.y=wl->top;lv.dir=1;
        lv.mode=Person::Mode::Climb;lv.leaving=true;lv.job=Person::Job::Leave;
        down.people.push_back(lv);
        bool landed=false,stayed=true;
        for(int k=0;k<300 && !landed;++k) {
            tick(down,0.05f);
            bool there=false;
            for(auto& q:down.people) if(q.id==93) {there=true;landed=q.key==(kFloorKey|1) && q.mode==Person::Mode::Walk;}
            stayed=stayed&&there;
        }
        require(stayed,"a visitor climbing down from a window does not vanish on the ladder");
        require(landed,"a visitor climbing down from a window reaches the floor");
    }
    {
        // Reach: a cursor 700 px off (beyond 125u) is left alone by a visitor with no grudge.
        Sim distant(6400,2160);setup(distant);
        Person calm=friendly;calm.id=92;distant.people.push_back(calm);
        distant.setCursor(4300,1500,true);tick(distant,0.5f);
        require(distant.audit.cursorThrows==0,"visitors do not throw at a far cursor unprovoked");
    }
    {
        Sim waving(6400,2160);setup(waving);
        Person still=friendly;still.cursorCd=100;waving.people.push_back(still);
        waving.setCursor(3650,2076,true);tick(waving,0.3f);
        require(waving.people[0].wave<=0,"visitors do not wave at a cursor that has only just arrived");
        tick(waving,0.6f);
        require(waving.people[0].wave>0,"visitors wave at a cursor resting nearby");
    }
    interaction.birds.push_back({kFloorKey|1,3652,2077,1092,0,0,4,0,1,1});tick(interaction,0.05f);
    require(interaction.audit.birdFlights>0,"sparrows flee when the cursor approaches");
    interaction.setCursor(3900,2000,true);tick(interaction,0.05f);
    interaction.setCursor(3600,2078,true);tick(interaction,0.05f);
    require(interaction.people[0].mode==Person::Mode::Down,"a fast cursor sweep knocks a visitor over");
    interaction.cat.key=kFloorKey|1;interaction.cat.lx=1500;interaction.cat.x=4060;interaction.cat.y=2088;interaction.cat.t=20;
    Snowman carrot;carrot.id=88;carrot.key=kFloorKey|1;carrot.lx=1500;carrot.done=true;carrot.parts=3;
    carrot.r[0]=5;carrot.r[1]=4;carrot.r[2]=3;interaction.snowmen.push_back(carrot);
    tick(interaction,2);
    require(interaction.audit.carrots>0&&!interaction.snowmen[0].carrot,"cat jumps up, steals the carrot and runs");

    // A stationary cursor is solid; a ball may cross its entire diameter in one frame.
    require(Sim(6400,2160).snowballsBurstOnCursor,"cursor bursting is enabled by default");
    for(float dpi:{1.25f,1.5f}) {
        const float x=dpi==1.25f?1200.0f:3600.0f;
        Sim contact(6400,2160);setup(contact);contact.setCursor(x,1700,true);contact.step(1.0f/60);
        contact.balls.push_back({x-80,1700,9600,0,1.6f,77,21});contact.step(1.0f/60);
        require(contact.balls.empty()&&contact.audit.cursorHits==1,"fast snowball bursts against a stationary cursor on either DPI");
        require(contact.flakes.size()==7&&std::fabs(flyingMass(contact)-21)<0.01,"cursor impact emits seven powder fragments and preserves snow mass");
        require(std::all_of(contact.flakes.begin(),contact.flakes.end(),[&](const Flake& f){return f.x<x;}),"impact occurs on the near side of the cursor, without tunnelling");
        contact.setCursor(0,0,false);tick(contact,3);
        require(contact.settled()>19,"cursor splash falls and settles as snow on the floor");
        require(std::fabs(Person{}.size*contact.sceneScaleAt(x,1700)-dpi)<0.0001f&&contact.scale==1.0f,
            "adult drawing points map to the original physical size at each monitor DPI");
    }
    Sim sweep(6400,2160);setup(sweep);
    sweep.setCursor(3400,1700,true);sweep.step(1.0f/60);
    sweep.balls.push_back({3500,1700,0,0,2,78,14});
    sweep.setCursor(3600,1700,true);sweep.step(1.0f/60);
    require(sweep.balls.empty()&&sweep.audit.cursorHits==1,"a fast cursor crossing a ball bursts it even when the endpoint misses");
    sweep.setCursor(3700,1700,true);sweep.balls.push_back({3650,1760,0,0,2,78,14});sweep.step(1.0f/60);
    require(sweep.balls.size()==1,"a cursor passing outside a ball does not cause a false impact");
    sweep.balls.push_back({3700,1700,800,-100,3,-1,14});sweep.step(1.0f/60);
    require(sweep.balls.size()==2,"mitten throws leave the hand without immediately hitting their owner");

    for(float x:{1200.0f,3600.0f}) {
        Sim intact(6400,2160);setup(intact);intact.snowballsBurstOnCursor=false;
        intact.setCursor(x,1700,true);intact.step(1.0f/60);
        intact.balls.push_back({x-80,1700,9600,-40,1.6f,77,21});intact.step(1.0f/60);
        require(intact.balls.size()==1&&intact.balls[0].cursorDeflected&&intact.flakes.empty()&&
            intact.audit.cursorHits==1&&intact.audit.cursorDeflections==1,
            "disabled bursting keeps a fast cursor hit whole without powder on either DPI");
        const Snowball hit=intact.balls[0];
        require(hit.x<x&&std::fabs(hit.vx)<100&&hit.vy>=0&&hit.vy<100&&hit.mass==21,
            "intact impact stops at the near side, loses speed and preserves snow mass");
        tick(intact,0.1f);
        require(intact.balls.size()==1&&intact.balls[0].y>hit.y&&intact.audit.cursorHits==1,
            "an intact ball falls under gravity without repeated overlapping cursor hits");
        intact.setCursor(0,0,false);tick(intact,3);
        require(intact.balls.empty()&&intact.flakes.empty()&&intact.settled()>19,
            "a deflected ball merges into the floor snow without a splash");
    }
    Sim toggle(6400,2160);setup(toggle);toggle.snowballsBurstOnCursor=false;
    toggle.setCursor(3400,1700,true);toggle.step(1.0f/60);
    toggle.balls.push_back({3500,1700,0,0,2,78,14});
    toggle.setCursor(3600,1700,true);toggle.step(1.0f/60);
    require(toggle.balls.size()==1&&toggle.balls[0].cursorDeflected&&toggle.flakes.empty(),
        "a moving cursor also drops a snowball whole when bursting is disabled");
    toggle.snowballsBurstOnCursor=true;
    toggle.balls.push_back({3520,1700,9600,0,2,78,14});toggle.step(1.0f/60);
    require(toggle.balls.size()==1&&toggle.balls[0].cursorDeflected&&toggle.flakes.size()==7&&
        toggle.audit.cursorHits==2&&toggle.audit.cursorDeflections==1,
        "enabling bursting applies to the next hit without restarting or bursting a previously dropped ball");
    toggle.snowballsBurstOnCursor=false;
    toggle.balls.push_back({3520,1700,9600,0,2,78,14});toggle.step(1.0f/60);
    require(toggle.balls.size()==2&&toggle.audit.cursorDeflections==2,
        "disabling bursting again applies immediately to new cursor hits");
    Sim edge(6400,2160);setup(edge);edge.snowballsBurstOnCursor=false;
    edge.setCursor(6300,1700,true);edge.step(1.0f/60);
    edge.balls.push_back({6220,1700,24000,0,2,78});edge.step(1.0f/60);
    require(edge.balls.size()==1&&edge.balls[0].cursorDeflected&&edge.balls[0].x<6300&&
        edge.balls[0].mass>0,"cursor contact keeps a ball inside even if its unconstrained step left the screen");

    for(float x:{1200.0f,3600.0f}) {
        Sim knock(6400,2160);setup(knock);knock.visitors=true;
        const int mon=x<2560?0:1;const float ground=monitors[mon].floor;
        Person kp;kp.id=501;kp.key=kFloorKey|mon;kp.lx=x-float(monitors[mon].bounds.left);
        kp.x=x;kp.y=ground;kp.job=Person::Job::Idle;kp.jobT=100;kp.visit=100;kp.cursorCd=100;
        knock.people.push_back(kp);
        const float torso=ground-14*kp.size*knock.sceneScaleAt(x,ground);
        knock.setCursor(x-100,torso,true);knock.step(1.0f/60);
        knock.setCursor(x+100,torso,true);knock.step(1.0f/60);
        require(knock.people[0].mode==Person::Mode::Down&&knock.audit.cursorKnockdowns==1,"cursor sweep knocks over a visitor between two distant endpoints on either DPI");
        tick(knock,2);
        require(knock.people[0].mode==Person::Mode::Walk,"a swept visitor recovers after lying down");
        knock.setCursor(0,0,false);knock.step(1.0f/60);
        knock.setCursor(x,torso,true);knock.step(1.0f/60);
        require(knock.audit.cursorKnockdowns==1,"cursor reentry after invalid tracking does not create a phantom sweep");
    }

    Sim gentle(6400,2160);setup(gentle);gentle.visitors=true;
    Person gp;gp.id=502;gp.key=kFloorKey|1;gp.x=3600;gp.lx=1040;gp.y=2088;
    gp.job=Person::Job::Idle;gp.jobT=100;gp.visit=100;gp.cursorCd=100;
    gentle.people.push_back(gp);gentle.setCursor(3590,2070,true);gentle.step(1.0f/60);
    for(int i=0;i<20;++i) {gentle.setCursor(3590+float(i),2070,true);gentle.step(1.0f/60);}
    require(gentle.people[0].mode==Person::Mode::Walk&&gentle.audit.cursorKnockdowns==0,"slow cursor contact leaves a visitor standing");
    gentle.people[0].mode=Person::Mode::Climb;gentle.people[0].y=1900;gentle.people[0].taskPhase=0;
    gentle.setCursor(3500,1880,true);gentle.step(1.0f/60);
    gentle.setCursor(3700,1880,true);gentle.step(1.0f/60);
    require(gentle.people[0].mode==Person::Mode::Fall&&gentle.audit.cursorKnockdowns==1,"a fast cursor knocks a climbing visitor off the ladder into gravity");

    // Weather flakes have their own air response; these are not visitor snowballs.
    for(float x:{1200.0f,3600.0f}) {
        const float dpi=x<2560?1.25f:1.5f;
        auto sweptFlake=[&](float dx,float dy) {
            Sim air(6400,2160);setup(air);
            air.setCursor(x-dx,1000-dy,true);air.step(1.0f/60);
            air.flakes.push_back({x,1000,0,100,1,1,1,0});
            air.setCursor(x+dx,1000+dy,true);air.step(1.0f/60);
            require(air.audit.flakeSweeps==1,"fast cursor path catches a weather flake between distant endpoints on either DPI");
            return air.flakes.front();
        };
        const auto right=sweptFlake(140*dpi,0),left=sweptFlake(-140*dpi,0);
        const auto up=sweptFlake(0,-140*dpi),down=sweptFlake(0,140*dpi);
        require(right.vx>80&&left.vx<-80,"opposite horizontal cursor sweeps scatter weather flakes in opposite directions");
        require(up.kickY<-80&&down.kickY>80,"vertical cursor sweeps also lift and push weather flakes down");
        const auto slow=sweptFlake(5*dpi,0);
        require(right.vx>slow.vx*1.3f,"faster cursor movement produces a stronger weather wake");

        Sim still(6400,2160),away(6400,2160);setup(still);setup(away);
        still.setCursor(x,1000,true);still.step(1.0f/60);away.step(1.0f/60);
        for(float side:{-1.0f,1.0f}) {
            const Flake f{x+side*10*dpi,980,0,100,1,1,1,0};
            still.flakes.push_back(f);away.flakes.push_back(f);
        }
        tick(still,0.4f);tick(away,0.4f);
        require(still.flakes[0].x<away.flakes[0].x-1&&still.flakes[1].x>away.flakes[1].x+1,
            "flakes gently pass on both sides of a stationary cursor");
        require(still.flakes[0].y>980&&still.flakes[1].y>980&&still.flakes[0].vy==100,
            "stationary cursor keeps snowfall moving and preserves terminal fall speed");
        Sim missed(6400,2160);setup(missed);missed.setCursor(x-150,1000,true);missed.step(1.0f/60);
        missed.flakes.push_back({x,1000+70*dpi,0,100,1,1,1,0});
        missed.setCursor(x+150,1000,true);missed.step(1.0f/60);
        require(missed.audit.flakeSweeps==0&&missed.flakes[0].vx==0&&missed.flakes[0].kickY==0,
            "cursor sweep leaves weather flakes outside its local radius unchanged");
        missed.setCursor(0,0,false);missed.step(1.0f/60);
        missed.setCursor(x+300,1000+70*dpi,true);missed.step(1.0f/60);
        require(missed.audit.flakeSweeps==0,"invalid cursor tracking cannot create a phantom weather sweep");
        still.setCursor(0,0,false);tick(still,3);
        require(std::fabs(still.flakes[0].vx)<0.1f&&std::fabs(still.flakes[0].kickY)<0.1f,
            "cursor wake fades and flakes resume their usual fall");
    }
    Sim landing(6400,2160);setup(landing);
    landing.flakes.push_back({3600,2087,0,100,1,0,1,0});landing.step(1.0f/60);
    require(landing.flakes.empty()&&landing.settled()>8.9f,"each landing weather flake deposits five times the former snow volume");

    Sim shed(6400,2160);setup(shed);shed.step(1.0f/60);shed.snowing=true;
    for(int i=0;i<1000;++i) shed.flakes.push_back({3000,800,0,20,1,0,1,1,3});
    tick(shed,0.2f);
    require(std::any_of(shed.flakes.begin(),shed.flakes.end(),[](const Flake& f){return f.kind==0;}),
        "shed snow fragments do not consume the separate sparse weather allowance");

    double normalDepth=0;
    for(int weather:{1,2}) {
        Sim snowfall(6400,2160);setup(snowfall);snowfall.mode=weather;snowfall.snowing=true;
        WinInfo roof{reinterpret_cast<HWND>(314),{2850,600,3650,1100},true};
        snowfall.setWindows({roof},floors,0.1f);
        size_t peak=0;bool speeds=true;
        for(int frame=0;frame<180*60;++frame) {
            snowfall.step(1.0f/60);size_t weatherCount=0;
            for(const auto& f:snowfall.flakes) if(f.kind==0) {++weatherCount;speeds&=f.vy>=84&&f.vy<=185;}
            peak=std::max(peak,weatherCount);
        }
        double floorSum=0,roofSum=0;int floorN=0,roofN=0,covered=0;
        for(const auto& l:snowfall.ledges) for(float height:l.h) {
            if(l.floor) {floorSum+=height;++floorN;if(height>=3) ++covered;}
            else {roofSum+=height;++roofN;}
        }
        const double depth=floorSum/floorN,roofDepth=roofSum/roofN;
        std::printf("weather %d after 180s: floor %.2f px, window %.2f px, floor coverage %.1f%%, peak %zu flakes\n",
            weather,depth,roofDepth,100.0*covered/floorN,peak);
        require(depth>6&&roofDepth>6&&covered>floorN*0.60,
            "unseeded snowfall builds a visible layer on taskbars and window tops within three minutes");
        require(peak<=size_t(weather==1?950:1900)&&speeds,
            "faster snowfall retains the sparse airborne particle caps and modest terminal speeds");
        if(weather==1) normalDepth=depth;
        else require(depth>normalDepth*1.2,"blizzard accumulation is faster than normal snowfall");
    }

    Sim village(6400,2160);setup(village,true);village.visitors=true;village.localClock(22,false);
    tick(village,120);
    auto a=village.audit;
    for(const Village& vv:village.villages) {
        const Ledge* vl=village.ledge(vv.key);
        const float d=village.sceneScaleAt(vl->left+vv.center,vl->top-2);
        require(std::fabs(vv.dpi-d)<0.001f&&std::fabs(vv.tree-vv.center-15*d)<0.01f&&
            std::fabs(vv.igloo-vv.center+142*d)<0.01f,"village props and layout share the original per-monitor transform");
    }
    Snowman resize;resize.key=kFloorKey;resize.x=1200;resize.y=1800;resize.r[0]=10;village.snowmen.push_back(resize);
    auto changed=monitors;changed[0].dpi=1.75f;village.setMonitors(changed);
    require(std::fabs(village.snowmen.back().r[0]-14)<0.001f&&std::fabs(village.villages[0].dpi-1.75f*Sim::SCENE_SCALE)<0.001f,
        "existing snowmen and village props follow a live DPI change");
    village.setMonitors(monitors);
    std::printf("village: blocks=%d wood=%d rides=%d tree=%d lights=%d dig=%d angels=%d drinks=%d hits=%d crossings=%d snowmen=%zu\n",
        a.blocks,a.wood,a.rides,a.planted,a.decorated,a.dug,a.angels,a.drinks,a.hits,a.crossings,village.snowmen.size());
    require(village.villages.size()==2,"a visible village can form on both monitors");
    require(a.blocks>=38,"both igloos are built block by block");
    require(a.wood>0&&a.rides>0&&a.planted==2&&a.decorated>=20&&a.dug>0,"wood, sled, decorated trees and excavation all progress");
    require(a.angels>0&&a.drinks>0&&a.hits>0,"snow angels, hot drinks and snowball fights run");
    require(!village.birds.empty()&&village.cat.key!=0&&!village.footprints.empty(),"birds, cat and slowly fading footprints are alive");
    {
        int chests=0,extra=0;
        for(const Village& vg:village.villages) {chests+=vg.chests;extra+=vg.extraBlocks[0];}
        std::printf("village: chests=%d second-igloo blocks=%d tech=%d\n",chests,extra,village.tech);
        require(chests>0,"a finished tunnel turns up a treasure chest");
        require(extra>0,"once the first igloo stands they start another");
        require(village.tech>=2,"inventions advance with time");
    }
    {
        // A blaster: shots are small, quick pellets; a berserker drops the blaster afterwards.
        Sim armed(6400,2160);setup(armed);armed.visitors=true;
        Person a;a.id=95;a.key=kFloorKey|1;a.lx=1000;a.x=3560;a.y=2088;a.gun=true;a.berserk=1;a.job=Person::Job::Idle;a.jobT=50;a.visit=1000;
        Person b;b.id=96;b.key=kFloorKey|1;b.lx=1150;b.x=3710;b.y=2088;b.job=Person::Job::Idle;b.jobT=50;b.visit=1000;
        armed.people.push_back(a);armed.people.push_back(b);
        tick(armed,0.3f);
        bool pellet=false;for(auto& ball:armed.balls) pellet=pellet||ball.pellet;
        require(pellet||armed.audit.hits>0,"a berserk visitor shoots blaster pellets");
        tick(armed,1.5f);
        bool dropped=false;for(auto& q:armed.people) if(q.id==95) dropped=!q.gun&&q.berserk<=0;
        require(dropped,"after the rampage the blaster is dropped");
    }
    auto& vv=village.villages.back();auto* fireLedge=const_cast<Ledge*>(village.ledge(vv.key));
    int fireColumn=int(vv.fire/Sim::COL);vv.flame=1;vv.fireBase=0;fireLedge->h[fireColumn]=15;   // lit on bare ground, then snowed on
    tick(village,2);require(fireLedge->h[fireColumn]<14,"lit campfire melts the adjacent settled snow");
    {
        // Weather works on the fire: a blizzard weakens it much faster than calm, light snow.
        auto& fv=village.villages.back();
        village.snowing=false;fv.flame=1;tick(village,1);const float calm=fv.flame;
        village.snowing=true;village.mode=2;fv.flame=1;tick(village,1);const float storm=fv.flame;
        village.mode=1;
        std::printf("fire after 1 s: calm %.3f blizzard %.3f\n",calm,storm);
        require(storm<calm-0.03f,"a blizzard weakens the campfire");
        fv.flame=0.5f;int col=int(fv.fire/Sim::COL);for(int i=col-12;i<=col+12;++i) fireLedge->h[i]=40;tick(village,0.5f);
        require(fv.flame<0.5f-0.1f,"snow heaped on the logs smothers the fire");
        village.snowing=false;for(int i=col-12;i<=col+12;++i) fireLedge->h[i]=0;
        // A fire on a deep snow floor is not smothered by the old snow under it, only by new snow on the logs.
        for(int i=col-12;i<=col+12;++i) fireLedge->h[i]=30;
        fv.flame=1;fv.fireBase=-1;tick(village,2);
        require(fv.flame>0.9f,"a fire lit on deep old snow keeps burning");
        tick(village,20);
        std::printf("snow under the fire after 22 s: %.1f (was 30)\n",fireLedge->h[col]);
        require(fireLedge->h[col]>30-3*fv.dpi-1,"the fire melts a shallow bowl and does not sink to the ground");
        for(int i=col-12;i<=col+12;++i) fireLedge->h[i]=0;
    }
    {
        // Under a window it is out of the snowfall: a blizzard barely touches it.
        auto& rv=village.villages.back();
        {
            const Ledge* f0=village.ledge(rv.key);const LONG wx=LONG(f0->left+rv.fire),wt=LONG(f0->top);
            WinInfo over{reinterpret_cast<HWND>(77),{wx-300,wt-700,wx+300,wt-300},true};
            village.setWindows({over},floors,0.05f);
        }
        const Ledge* fl=village.ledge(rv.key);
        float spot=-1;
        for(float lx=40;fl && lx<fl->right()-fl->left-40;lx+=6) if(village.fireSheltered(rv,*fl,lx)) {spot=lx;break;}
        std::printf("sheltered spot %.0f\n",spot);
        if(spot>=0) {
            const float keep=rv.fire;rv.fire=spot;
            village.snowing=true;village.mode=2;rv.flame=1;rv.fireBase=-1;tick(village,1);
            std::printf("sheltered fire after 1 s of blizzard: %.3f\n",rv.flame);
            require(rv.flame>0.97f,"a fire under a window shrugs off the blizzard");
            village.snowing=false;village.mode=1;rv.fire=keep;
        }
        require(spot>=0,"a window over the village shelters a fire spot");
        village.setWindows({},floors,0.05f);
    }
    village.localClock(0,true);tick(village,2);
    require(std::any_of(village.sparks.begin(),village.sparks.end(),[](const Spark& s){return s.color>=1&&s.color<=3;}),"New Year test clock triggers fireworks");
    village.clear();require(village.settled()==0&&village.snowmen.empty(),"clear resets the lived-in world");
    std::printf("%d checks passed\n",checks);
}
