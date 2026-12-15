// Lapa's own little winter village. Jobs advance by arriving, collecting and placing material;
// nobody builds by a timer while standing on the other side of the desktop.
#include "sim.h"
#include "collision.h"
#include <algorithm>
#include <cmath>
#include <limits>

int Sim::monitorAt(float x,float y) const {
    for(size_t i=0;i<monitors.size();++i) {
        const RECT& r=monitors[i].bounds;
        if(x>=r.left && x<r.right && y>=r.top && y<r.bottom) return int(i);
    }
    return -1;
}
float Sim::dpiAt(float x,float y) const {
    const int m=monitorAt(x,y);
    if(m>=0) return monitors[m].dpi;
    float best=std::numeric_limits<float>::max(),dpi=1;
    for(const auto& mon:monitors) {
        const float dx=x-std::clamp(x,float(mon.bounds.left),float(mon.bounds.right));
        const float dy=y-std::clamp(y,float(mon.bounds.top),float(mon.bounds.bottom));
        const float d=dx*dx+dy*dy;
        if(d<best) {best=d;dpi=mon.dpi;}
    }
    return dpi;
}
void Sim::setMonitors(const std::vector<Monitor>& value) {
    edgeLadders.clear();
    const auto old=monitors;
    monitors=value;
    auto ratio=[&](float x,float y) {
        for(const Monitor& m:old) if(x>=m.bounds.left && x<m.bounds.right && y>=m.bounds.top && y<m.bounds.bottom)
            return dpiAt(x,y)/m.dpi;
        return 1.0f;
    };
    for(Snowman& sm:snowmen) for(float& r:sm.r) r*=ratio(sm.x,sm.y-2);
    for(Person& p:people) p.ballR*=ratio(p.x,p.y-2);
    for(Village& v:villages) {
        const Ledge* l=ledge(v.key);if(!l) continue;
        const float d=sceneScaleAt(l->left+v.center,l->top-2),r=d/v.dpi;
        for(float* x:{&v.igloo,&v.fire,&v.tree,&v.tunnel,&v.sled0,&v.sled1,&v.extraIgloo[0],&v.extraIgloo[1]}) *x=v.center+(*x-v.center)*r;
        v.tunnelDug*=r;v.dpi=d;
    }
}
void Sim::hands(bool on,bool down) { mitten=on;button=on&&down; }
void Sim::localClock(int hour,bool celebrate) {
    night=hour>=17 || hour<7;
    if(celebrate && !newyear) {newyear=true;fireworksT=0;}
}
float Sim::digAt(uintptr_t key,float lx,float radius,float amount) {
    Ledge* l=ledgeMut(key);
    if(!l) return 0;
    float volume=0;
    int a=std::max(0,int((lx-radius)/COL)),b=std::min(int(l->h.size())-1,int((lx+radius)/COL));
    for(int i=a;i<=b;++i) {
        const float take=takeSnow(*l,i,amount/(1+l->hard[i]));
        volume+=take*COL;
    }
    return volume;
}
void Sim::stamp(Person& p,float dt) {
    if(p.mode!=Person::Mode::Walk || p.inside || p.held) return;
    p.footprintT-=dt;
    if(p.footprintT>0) return;
    const Ledge* l=ledge(p.key);
    if(!l || !visibleAt(*l,p.x)) return;
    p.footprintT=0.38f;
    float s=p.size*sceneScaleAt(p.x,p.y);
    if(std::fabs(p.x-p.lastStampX)<3*s) return;
    p.lastStampX=p.x;
    if(footprints.size()<700) footprints.push_back({p.key,p.lx,32,s,int(p.phase*2)%2});
    if(std::sin(p.phase)>0.3f) crunch=std::max(crunch,0.25f);
}

// Crossing a floor boundary never removes a person. A lower monitor catches a real fall;
// an upward step or a physical gap without a reachable floor makes a walker turn around.
// The fire went out in the snow: build the next one under a window, where the window above keeps the snow off.
bool Sim::fireSheltered(const Village& v,const Ledge& l,float lx) const {
    const float x=l.left+lx;
    for(const Ledge& w:ledges) if(!w.floor && x>=w.left+8*v.dpi && x<w.right()-8*v.dpi && w.top<l.top-60*v.dpi) return true;
    return false;
}

void Sim::moveFire(Village& v,const Ledge& l) {
    auto sheltered=[&](float lx){return fireSheltered(v,l,lx);};
    if(sheltered(v.fire)) return;
    const float width=l.right()-l.left;
    float best=-1,bd=1e9f;
    for(float lx=std::max(20*v.dpi,v.center-600*v.dpi);lx<std::min(width-20*v.dpi,v.center+600*v.dpi);lx+=6*v.dpi) {
        if(!visibleAt(l,l.left+lx) || !sheltered(lx)) continue;
        if(std::fabs(lx-v.igloo)<30*v.dpi || std::fabs(lx-v.tree)<20*v.dpi) continue;
        const float dd=std::fabs(lx-v.fire);
        if(dd<bd) {bd=dd;best=lx;}
    }
    if(best<0) {
        // No window to shelter under nearby: at least somewhere else, where less snow lies.
        float low=1e9f;
        for(float lx=std::max(20*v.dpi,v.fire-260*v.dpi);lx<std::min(width-20*v.dpi,v.fire+260*v.dpi);lx+=6*v.dpi) {
            if(std::fabs(lx-v.fire)<50*v.dpi || !visibleAt(l,l.left+lx)) continue;
            if(std::fabs(lx-v.igloo)<30*v.dpi || std::fabs(lx-v.tree)<20*v.dpi || std::fabs(lx-v.tunnel)<40*v.dpi) continue;
            const float hgt=l.h[size_t(std::clamp(int(lx/COL),0,int(l.h.size())-1))];
            if(hgt<low) {low=hgt;best=lx;}
        }
    }
    if(best>=0) {v.fire=best;v.wood=0;}
}

float Sim::carveAt(Ledge& l,float lx,float w,float h) {
    if(sink) return sink->carve(l.left+lx,l.top,w,h);
    float area=0;
    for(int i=std::max(0,int(lx/COL));i<=std::min(int(l.h.size())-1,int((lx+w)/COL));++i) area+=takeSnow(l,i,std::min(l.h[size_t(i)],h))*COL;
    return area;
}

// Igloos stand on a levelled floor: snow under the footprint is cut down or packed up to where the first block
// went, and snow blown onto the footprint since is cleared off.
void Sim::levelIgloos(float dt) {
    for(Village& v:villages) {
        Ledge* l=ledgeMut(v.key);if(!l || l->h.empty()) continue;
        const int n=int(l->h.size());
        const float at[3]={v.igloo,v.extraIgloo[0],v.extraIgloo[1]};
        const int blocks[3]={v.blocks,v.extraBlocks[0],v.extraBlocks[1]};
        for(int k=0;k<3;++k) {
            if(k>0 && k>v.extraCount) break;
            if(blocks[k]<=0) continue;
            const int c=std::clamp(int(at[k]/COL),0,n-1);
            if(v.base[k]<0) v.base[k]=l->h[size_t(c)];
            const int a=std::max(0,int((at[k]-22*v.dpi)/COL)),b=std::min(n-1,int((at[k]+22*v.dpi)/COL));
            for(int i=a;i<=b;++i) {
                const float diff=l->h[size_t(i)]-v.base[k];
                if(diff>0.5f) takeSnow(*l,i,std::min(diff,40*dt));
                else if(diff<-0.5f) addSnow(*l,i,std::min(-diff,40*dt));
            }
        }
    }
}

bool Sim::joinsFloor(const Ledge& l,int dir) const {
    const float edge=dir<0?l.left:l.right();
    for(const Ledge& next:ledges) {
        if(!next.floor || next.key==l.key) continue;
        const float gap=dir>0?next.left-edge:edge-next.right();
        if(gap>=-4 && gap<=12*sceneScaleAt(edge,l.top)) return true;
    }
    return false;
}

bool Sim::transfer(Person& p,const Ledge& l) {
    if(!l.floor) {
        dropOff(p,float(p.dir)*28,0);
        return true;
    }
    const float edge=p.lx<0?l.left:l.right();
    for(const Ledge& next:ledges) {
        if(!next.floor || next.key==l.key) continue;
        const float gap=p.dir>0?next.left-edge:edge-next.right();
        if(gap < -4 || gap>12*sceneScaleAt(p.x,p.y)) continue;
        p.x=edge+float(p.dir)*2;
        if(next.top<l.top-14) {
            // The next monitor's floor is higher up: put a ladder against the screen edge and climb to it.
            p.key=next.key;
            p.mode=Person::Mode::Climb;
            // Climb stands them beside the end of the higher floor they are walking towards.
            p.taskPhase=1;
            p.climbBottom=p.y;
            p.x=p.dir>0?next.left-3*sceneScaleAt(p.x,p.y):next.right()+3*sceneScaleAt(p.x,p.y);
            // The ladder stays there for everyone after.
            bool have=false;
            for(const EdgeLadder& e:edgeLadders) have=have||std::fabs(e.x-p.x)<20;
            if(!have) edgeLadders.push_back({p.x,next.top,p.y});
            return true;
        }
        if(next.top-l.top<12) {
            p.key=next.key;p.lx=p.x-next.left;p.y=surface(next,p.lx);
            p.target=std::clamp(p.lx+float(p.dir)*150,5.0f,next.right()-next.left-5);
        } else {
            dropOff(p,float(p.dir)*65,0);
            if(p.traveler) p.job=Person::Job::Traverse;
        }
        return true;
    }
    if(p.job==Person::Job::Leave || p.leaving) {p.gone=true;return true;}   // an outer screen edge: off they go
    p.dir=-p.dir;
    p.lx=std::clamp(p.lx,2.0f,l.right()-l.left-2);
    p.target=p.lx+float(p.dir)*80;
    return true;
}

void Sim::makeVillages() {
    if(!visitors) return;
    for(const Ledge& l:ledges) {
        if(!l.floor) continue;
        if(std::any_of(villages.begin(),villages.end(),[&](const Village& v){return v.key==l.key;})) continue;
        // Pick a visible stretch, leaving windows and taskbar controls legible.
        int bestA=0,bestB=0;
        for(int i=0;i<int(l.vis.size());) {
            if(!l.vis[i]) {++i;continue;}
            int a=i;while(i<int(l.vis.size())&&l.vis[i]) ++i;
            if(i-a>bestB-bestA) {bestA=a;bestB=i;}
        }
        float dpi=sceneScaleAt(l.left+(bestA+bestB)*COL*0.5f,l.top-2);
        if((bestB-bestA)*COL<400*dpi) continue;
        Village v;v.key=l.key;v.dpi=dpi;
        v.center=(bestA+bestB)*COL*0.5f;v.y=l.top;
        v.igloo=v.center-142*dpi; v.fire=v.center-55*dpi; v.tree=v.center+15*dpi;
        v.tunnel=v.center+90*dpi;v.sled0=v.center+150*dpi;v.sled1=v.center+205*dpi;
        villages.push_back(v);
    }
    for(size_t i=0;i<villages.size();++i) {
        Village& v=villages[i];
        if(v.populated || (!demo && time<12)) continue;
        v.populated=true;
        const Ledge* l=ledge(v.key);if(!l) continue;
        const Person::Job jobs[]={Person::Job::BuildIgloo,Person::Job::Wood,Person::Job::Tree,
            Person::Job::Sled,Person::Job::Dig,Person::Job::Angel,Person::Job::Drinks,
            Person::Job::Cover,Person::Job::Cover,Person::Job::Cover,Person::Job::Cover};
        const int count=(i==0?11:7);
        for(int k=0;k<count;++k) {
            Person p;p.id=nextId++;p.key=v.key;p.site=int(i);p.job=p.homeJob=jobs[k];p.coat=k%6;
            p.child=k==3||k==4||k==5;p.size=Person::DRAWING_SCALE*(p.child?0.85f:1.0f);p.visit=100000;
            p.team=k%2;p.phase=rng.range(0,6.28f);p.dir=k%2?1:-1;
            const float spots[]={v.igloo-22*v.dpi,v.fire-20*v.dpi,v.tree-30*v.dpi,
                v.sled1,v.tunnel-18*v.dpi,v.center+45*v.dpi,v.fire+22*v.dpi,
                v.center-225*v.dpi,v.center-315*v.dpi,v.center-245*v.dpi,v.center-335*v.dpi};
            // They walk in from the nearer side of the screen, one after another, to their spot.
            const float width=l->right()-l->left;
            p.enterTo=std::clamp(spots[k],8.0f,width-8);
            const bool fromLeft=p.enterTo<width*0.5f;
            p.lx=fromLeft?-14*v.dpi-float(k)*30*v.dpi:width+14*v.dpi+float(k)*30*v.dpi;
            p.dir=fromLeft?1:-1;
            p.x=l->left+std::clamp(p.lx,0.0f,width-0.01f);p.y=surface(*l,std::clamp(p.lx,0.0f,width-0.01f));
            p.x=l->left+p.lx;p.monitor=monitorAt(l->left+std::clamp(p.lx,0.0f,width-0.01f),p.y);
            people.push_back(p);
        }
    }
}

bool Sim::villagePerson(Person& p,float dt) {
    if(p.site<0 || p.site>=int(villages.size())) return false;
    Village& v=villages[p.site];
    const Ledge* l=ledge(p.key);if(!l) return false;
    const float d=sceneScaleAt(p.x,p.y),s=p.size*d;
    p.taskT+=dt;
    auto walk=[&](float at,float speed=1.0f) {
        float dx=at-p.lx;
        if(std::fabs(dx)<1.2f*d) return true;
        p.dir=dx>0?1:-1;
        float step=std::min(std::fabs(dx),23*d*speed*dt);
        p.lx+=float(p.dir)*step;p.phase+=step/(2.8f*s);
        return false;
    };
    auto next=[&](int phase) {p.taskPhase=phase;p.taskT=0;};
    auto finish=[&] {p.x=l->left+p.lx;p.y=surface(*l,std::clamp(p.lx,0.0f,l->right()-l->left-0.01f));};
    if(p.enterTo>=0) {
        if(walk(p.enterTo)) p.enterTo=-1;
        finish();
        return true;
    }
    switch(p.job) {
    case Person::Job::BuildIgloo: {
        // The first igloo, then up to two more further along, then improvements to them all.
        float* at=&v.igloo;int* blocks=&v.blocks;
        if(v.blocks>=19) {
            at=nullptr;
            for(int k=0;k<2;++k) {
                if(k>=v.extraCount) {
                    const float x=v.igloo-(260+70*float(k))*d;
                    if(x<24*d || !visibleAt(*l,l->left+x)) break;
                    v.extraIgloo[k]=x;v.extraCount=k+1;
                }
                if(v.extraBlocks[k]<19) {at=&v.extraIgloo[k];blocks=&v.extraBlocks[k];break;}
            }
        }
        if(at) {
            if(p.taskPhase==0) {
                if(walk(*at-19*d) && p.taskT>(demo?0.45f:1.4f)) {
                    v.blockStock+=digAt(p.key,p.lx,7*d,(demo?24.0f:6.0f)*dt);
                    if(v.blockStock>8*d*d) {v.blockStock-=8*d*d;p.cargo=1;next(1);}
                }
            } else if(p.taskPhase==1) {
                if(walk(*at+6*d) && p.taskT>0.6f) {++*blocks;++audit.blocks;p.cargo=0;next(0);}
            } else next(0);
        } else if(v.upgrade<3) {
            // Improving the igloos: lanterns at the doors, a chimney, a flag on top.
            if(p.taskPhase==0) {if(walk(v.igloo+4*d)) next(1);}
            else if(p.taskT>(demo?4.0f:20.0f)) {++v.upgrade;next(0);}
        } else {
            const float door=v.igloo+12*d;
            if(p.taskPhase<2) {p.inside=false;if(walk(door)) next(2);}
            else if(p.taskPhase==2) {p.inside=true;if(p.taskT>5) {p.inside=false;next(3);}}
            else if(walk(v.fire-15*d)) {p.job=Person::Job::Warm;next(0);}
        }
        break;
    }
    case Person::Job::Wood:
        if(p.taskPhase==0) {
            if(walk(v.fire-25*d)) {p.cargo=2;next(1);}
        } else if(p.taskPhase==1) {
            if(walk(v.fire-5*d) && p.taskT>0.8f) {++v.wood;++audit.wood;p.cargo=0;next(2);}
        } else if(p.taskPhase==2) {
            if(p.taskT>1.1f) {v.flame=std::min(1.0f,v.flame+0.6f);next(3);}
        } else {
            if(v.treePlanted && v.ornaments<10) {p.job=Person::Job::Tree;next(1);}
            // Back for more wood sooner when the fire is low or out.
            else if(walk(v.fire-18*d) && (p.taskT>18 || (p.taskT>3 && v.flame<0.35f))) next(0);
        }
        break;
    case Person::Job::Warm:
        if(walk(v.fire+(p.id%2?18.0f:-18.0f)*d)) {
            p.dir=p.lx<v.fire?1:-1;
            if(p.taskT>22) {p.job=Person::Job::BuildIgloo;next(0);}
        }
        break;
    case Person::Job::Tree:
        if(!v.treePlanted) {
            p.cargo=3;
            if(walk(v.tree) && p.taskT>2) {v.treePlanted=1;p.cargo=0;++audit.planted;next(1);}
        } else if(v.ornaments<10) {
            if(walk(v.tree+((v.ornaments%2)?6.0f:-6.0f)*d) && p.taskT>0.7f) {
                ++v.ornaments;++audit.decorated;next(1);
            }
        } else {
            p.job=p.homeJob==Person::Job::Wood?Person::Job::Wood:Person::Job::Warm;
            next(p.homeJob==Person::Job::Wood?3:0);
        }
        break;
    case Person::Job::Sled: {
        // Walking uphill pulls the wooden sled behind; the downhill leg accelerates with the actual slope.
        // A ride needs a real slope. At the start of each round they look over the snow around the village
        // for the best run (enough drop, no hump on the way) and keep that choice for the whole round; with
        // no hill anywhere they go and warm up instead. Up on foot pulling the sled, down riding it: it
        // speeds up on the slope, slows with friction and stops where its speed runs out.
        const float wmax=l->right()-l->left-1;
        auto yAt=[&](float x){float s=0;for(int k=-2;k<=2;++k) s+=surface(*l,std::clamp(x+k*3*d,0.0f,wmax));return s/5;};
        if(p.taskPhase==0) {
            if(p.sledTop<0) {
                float best=0;
                for(float x=std::max(10*d,v.center-260*d);x<std::min(wmax-10*d,v.center+260*d);x+=6*d)
                    for(float len:{50*d,75*d,100*d}) for(int s=-1;s<=1;s+=2) {
                        const float e=x+s*len;if(e<10*d || e>wmax-10*d) continue;
                        if(std::fabs(x-v.fire)<25*d || std::fabs(e-v.fire)<25*d) continue;
                        const float lo=std::min(x,e),hi=std::max(x,e);           // keep clear of the tunnel mouth
                        if(v.tunnelDug>0 && hi>v.tunnel-45*d && lo<v.tunnel+30*d) continue;
                        const float y0=yAt(x),drop=yAt(e)-y0;          // > 0: the end is lower
                        if(drop<8*d) continue;
                        bool smooth=true;
                        for(float u=0.2f;u<0.95f && smooth;u+=0.2f) smooth=yAt(x+s*len*u)>y0+u*drop*0.3f-2*d;
                        if(smooth && drop/len>best) {best=drop/len;p.sledTop=x;p.sledEnd=e;}
                    }
                if(p.sledTop<0) {p.cargo=0;p.job=Person::Job::Warm;next(0);break;}
            }
            p.cargo=0;
            if(walk(p.sledTop,0.65f)) {p.dir=p.sledEnd>p.sledTop?1:-1;p.cargo=22;next(1);}   // a push off
        } else {
            const float dir=p.sledEnd>p.sledTop?1.0f:-1.0f;p.dir=int(dir);
            const float down=(yAt(p.lx+dir*6*d)-yAt(p.lx-dir*6*d))/(12*d);   // > 0: the snow falls away ahead
            p.cargo=std::clamp(p.cargo+dt*(300*down-14),0.0f,140.0f);
            p.lx=std::clamp(p.lx+dir*p.cargo*d*dt,0.0f,wmax);p.phase+=dt*2;
            const bool there=dir>0?p.lx>=p.sledEnd:p.lx<=p.sledEnd;
            if(there || p.cargo<=0 || p.taskT>15) {
                p.cargo=0;++audit.rides;p.sledTop=p.sledEnd=-1;next(0);
            }
        }
        break;
    }
    case Person::Job::Dig: {
        // A tunnel goes INTO a drift at ground level: lying on the belly, a slice at a time, the roof left on.
        // No drift big enough here yet: first heap snow up over the spot.
        Ledge* lm=ledgeMut(p.key);
        const float mouth=v.tunnel-20*d,tunnelH=13*d,need=tunnelH+7*d;
        const int n=int(lm->h.size());
        auto pileAt=[&](float lx){return lm->h[size_t(std::clamp(int(lx/COL),0,n-1))];};
        const float tool=v.shovel?2.0f:1.0f;            // a shovel from a chest digs twice as fast
        if(v.tunnelDug<44*d) {
            const float front=mouth+v.tunnelDug;
            if(v.tunnelDug<COL && pileAt(front+3*d)<need) {
                p.crawl=false;
                if(p.taskPhase!=1) {
                    // Scoop where there is snow: the spot moves along every few seconds that turn up nothing,
                    // and after a while they carry over whatever they have.
                    const float spot=mouth-(30+28*float(int(p.taskT/5)%4))*d;
                    if(walk(spot,0.8f)) {
                        p.dir=1;
                        v.heap+=digAt(p.key,p.lx,8*d,(demo?40.0f:12.0f)*dt*tool);
                        if(v.heap>60*d*d || (p.taskT>24 && v.heap>4*d*d)) next(1);
                        else if(p.taskT>40) {v.tunnelDug=COL;next(0);}   // nothing to heap: dig what is there
                    }
                } else if(walk(mouth+22*d,0.8f)) {
                    const int a=int(mouth/COL),b=int((mouth+44*d)/COL);
                    for(int i=std::max(0,a);i<=std::min(n-1,b);++i) addSnow(*lm,i,v.heap/(float(b-a+1)*COL));
                    v.heap=0;next(0);
                }
            } else if(pileAt(front+3*d)<need*0.6f && v.tunnelDug>12*d) {
                v.tunnelDug=44*d;                       // came out of the drift: the tunnel is as long as it gets
            } else if(walk(front-7*d,0.4f)) {
                p.crawl=v.tunnelDug>2*d;p.dir=1;p.downSide=1;p.phase+=dt*6;
                if(p.taskT>(demo?0.25f:0.6f)/tool) {
                    v.spoil+=carveAt(*lm,front,COL,tunnelH);
                    v.tunnelDug=std::min(44*d,v.tunnelDug+COL);
                    chunk(l->left+mouth-4*d,l->top-6*d,-60,-110,1.2f*d);
                    ++audit.dug;next(p.taskPhase);
                }
                // The dug-out snow lands outside the mouth.
                if(v.spoil>COL*8*d) {addSnow(*lm,std::clamp(int((mouth-10*d)/COL),0,n-1),v.spoil/COL*0.5f);v.spoil=0;}
            }
        } else if((p.crawl=p.lx>mouth+2*d, walk(v.tunnel+22*d,0.3f))) {
            p.crawl=true;
            // At the end of the tunnel: a chest! Open it, take what is inside, and dig the next tunnel.
            p.dir=1;
            v.chestT+=dt;
            if(v.chestT>(demo?2.0f:4.0f)) {
                const float r=rng.next();
                v.loot=r<0.35f?0:r<0.7f?1:2;      // 0 shovel, 1 snowball blaster, 2 old gears (know-how)
                if(v.loot==0) v.shovel=true;
                if(v.loot==1) p.gun=true;
                techT+=demo?20.0f:150.0f;          // every find moves their inventions along
                v.lootT=4;++v.chests;
                v.chestT=0;v.tunnelDug=0;
                v.tunnel+=(v.chests%2?-1.0f:1.0f)*30*d;
                p.crawl=false;
            }
        }
        break;
    }
    case Person::Job::Angel:
        if(walk(v.center+47*d)) {
            v.angel=std::min(1.0f,v.angel+dt*0.2f);
            p.angle=1.55f;p.phase+=dt*5;
            if(p.taskT>12) {p.angle=0;++audit.angels;p.job=Person::Job::Drinks;next(0);}
        }
        break;
    case Person::Job::Drinks:
        if(!v.flame) {walk(v.fire+27*d);break;}
        if(p.taskPhase==0) {if(walk(v.fire+8*d)) {p.cargo=4;next(1);}}
        else if(p.taskPhase==1) {
            if(walk(v.fire+(p.id%2?24.0f:-24.0f)*d)) {
                if(p.taskT>1.5f) {
                    for(Person& neighbour:people) if(neighbour.id!=p.id && neighbour.key==p.key &&
                        std::fabs(neighbour.lx-p.lx)<22*d && !neighbour.inside) {neighbour.drink=12;neighbour.wave=0.6f;break;}
                    p.cargo=0;++audit.drinks;p.wave=1;next(2);
                }
            }
        } else if(p.taskT>9) {p.job=Person::Job::Warm;next(0);}
        break;
    case Person::Job::Cover: {
        float spot=v.center-(p.team?315.0f:225.0f)*d;
        if(walk(spot+(p.id%2?6.0f:-6.0f)*d)) {
            float volume=digAt(p.key,p.lx-9*d,6*d,12*dt);
            v.walls[p.team]=std::min(1.0f,v.walls[p.team]+volume/(80*d*d));
            if(v.walls[p.team]>=1) {
                for(Person& q:people) if(q.site==p.site && q.team!=p.team && q.job==Person::Job::Cover) {
                    p.foe=q.id;q.foe=p.id;p.job=q.job=Person::Job::Fight;
                    p.jobT=q.jobT=demo?75.0f:35.0f;p.throwCd=0.5f;q.throwCd=1.1f;break;
                }
            }
        }
        break;
    }
    case Person::Job::Traverse:
        p.lx+=float(p.dir)*42*d*dt;p.phase+=dt*9;
        if(p.lx<0 || p.lx>=l->right()-l->left) {transfer(p,*l);return true;}
        break;
    default:return false;
    }
    finish();
    if(p.job==Person::Job::Dig && p.crawl) p.y=l->top;
    if(p.job!=Person::Job::Dig) p.crawl=false;
    if(p.job!=Person::Job::Sled) p.sledTop=p.sledEnd=-1;
    return true;
}

void Sim::villageStep(float dt) {
    extraT+=dt;
    if(extraT>=1) {extraT=0;makeVillages();}
    levelIgloos(dt);
    for(Village& v:villages) {
        Ledge* l=ledgeMut(v.key);if(!l) continue;
        v.y=l->top;
        if(v.flame>0) {
            // The weather works on the fire: the wood burns down, falling snow hisses on it, a strong wind
            // tears at it and a blizzard nearly snuffs it, and snow heaped on the logs smothers it.
            // The villager on wood duty keeps feeding it (Job::Wood).
            const int fc=std::clamp(int(v.fire/COL),0,int(l->h.size())-1);
            const float gale=std::fabs(wind());
            // Under a window no snow falls on it and the wind is half as strong.
            const bool roof=fireSheltered(v,*l,v.fire);
            const float under=l->h[size_t(fc)];
            if(v.fireBase<0) v.fireBase=under;               // the snow level it was lit on
            float burn=1.0f/240;
            if(snowing && !roof) burn+=mode==2?1.0f/25:mode==1?1.0f/160:1.0f/420;
            if(gale>60) burn+=(gale-60)/110*(1.0f/30)*(roof?0.5f:1.0f);
            if(under>v.fireBase+6*v.dpi) burn+=0.25f;        // snow heaped on the logs since it was lit
            v.flame=std::max(0.0f,v.flame-burn*dt);
            if(v.flame<0.04f) {v.flame=0;v.smoke=4;v.fireBase=-1;if(snowing) moveFire(v,*l);}
            // A live fire melts a shallow bowl around its logs, as much as it is burning, but no deeper:
            // it sits on the snow it was lit on rather than sinking to the ground.
            int a=std::max(0,int((v.fire-18*v.dpi)/COL));
            int b=std::min(int(l->h.size())-1,int((v.fire+18*v.dpi)/COL));
            for(int i=a;i<=b && v.fireBase>=0;++i) {
                float falloff=std::max(0.0f,1-std::fabs((i+0.5f)*COL-v.fire)/(20*v.dpi));
                const float floorH=v.fireBase-3*v.dpi*falloff;
                const float over=l->h[size_t(i)]-floorH;
                if(over>0) takeSnow(*l,i,std::min(over,falloff*dt*3.4f*v.flame));
            }
        }
        v.smoke=std::max(0.0f,v.smoke-dt);
        v.lootT=std::max(0.0f,v.lootT-dt);
        // Sledders pack a real little slope; it remains part of the same snow height field.
        if(visitors && (demo || l->age>45)) {
            for(int i=std::max(0,int((v.sled0-18*v.dpi)/COL));i<std::min(int(l->h.size()),int(v.sled1/COL));++i) {
                float u=((i+0.5f)*COL-v.sled0)/(v.sled1-v.sled0);
                float goal=std::max(0.0f,1-u)*20*v.dpi;
                if(std::fabs(u)<1.1f && l->h[i]<goal) {
                    float supply=digAt(v.key,v.sled1+12*v.dpi,10*v.dpi,dt*0.8f);
                    addSnow(*l,i,supply/COL); l->hard[i]=std::max(l->hard[i],0.6f);
                }
            }
        }
    }
    for(Person& p:people) {
        if(p.traveler && p.mode==Person::Mode::Walk) p.job=Person::Job::Traverse;
        if(p.site>=0 && (!visitors || p.site>=int(villages.size()))) {p.site=-1;p.inside=false;}
    }
    if(visitors && (crossingT-=dt)<=0 && monitors.size()>1) {
        crossingT=demo?24.0f:70.0f;
        // Deliberately send a visitor and a ball across an adjacent edge, from the higher floor.
        for(size_t i=0;i<monitors.size();++i) for(size_t j=0;j<monitors.size();++j) {
            if(i==j) continue;
            const auto& a=monitors[i];const auto& b=monitors[j];
            int dir=std::abs(a.bounds.right-b.bounds.left)<=3?1:std::abs(a.bounds.left-b.bounds.right)<=3?-1:0;
            if(!dir) continue;            // lower floor -> jump down, higher floor -> ladder up
            const Ledge* l=ledge(kFloorKey|i);if(!l) continue;
            if(!demo) {
                int traveling=0;for(const Person& p:people) if(p.traveler) ++traveling;
                if(traveling<2) for(Person& p:people) {
                    if(p.key!=l->key || p.mode!=Person::Mode::Walk || p.held || p.inside) continue;
                    p.traveler=true;p.site=std::max(0,p.site);p.job=Person::Job::Traverse;p.dir=dir;break;
                }
                return;
            }
            if(people.size()>=30) return;
            Person p;p.id=nextId++;p.key=l->key;p.dir=dir;p.traveler=true;p.site=0;
            p.job=Person::Job::Traverse;p.coat=3;p.visit=10000;
            p.lx=dir>0?l->right()-l->left-32:32;p.x=l->left+p.lx;p.y=surface(*l,p.lx);
            p.monitor=int(i);people.push_back(p);
            const float edge=dir>0?float(a.bounds.right):float(a.bounds.left);
            balls.push_back({edge-float(dir)*24,a.floor-75,float(dir)*410,-180,2.5f,-3,0,int(i)});
            return;
        }
    }
}

void Sim::cursorPeople(float dt) {
    handX=cx;handY=cy;
    if(mitten && button && !previousButton && cValid) {
        float best=24;
        for(Person& p:people) {
            float dx=p.x-cx,dy=p.y-10*p.size*sceneScaleAt(p.x,p.y)-cy;
            float distance=std::sqrt(dx*dx+dy*dy);
            if(distance<best && !p.inside) {heldPerson=p.id;best=distance;}
        }
        if(Person* p=person(heldPerson)) {p->held=true;++audit.pickedPeople;}
    }
    if(Person* p=person(heldPerson)) {
        if(mitten && button) {p->x=cx;p->y=cy+10*p->size*sceneScaleAt(cx,cy);p->phase+=dt*10;}
        else {
            p->held=false;p->inside=false;p->site=-1;p->angle=0;
            dropOff(*p,std::clamp(cvx*0.2f,-150.0f,150.0f),0);
            heldPerson=-1;
        }
    } else if(mitten && button && cValid) {
        for(Ledge& l:ledges) {
            if(cx<l.left || cx>=l.right() || cy>l.top+8 || cy<surface(l,cx-l.left)-12) continue;
            heldMass+=digAt(l.key,cx-l.left,12*sceneScaleAt(cx,cy),28*dt);
        }
        heldRadius=std::clamp(std::sqrt(heldMass/3.14159f),0.0f,12*sceneScaleAt(cx,cy));
    }
    if(previousButton && !button && heldMass>0) {
        balls.push_back({cx,cy,std::clamp(cvx,-2200.0f,2200.0f),std::clamp(cvy,-2000.0f,1800.0f)-80,
            std::max(1.5f,heldRadius/sceneScaleAt(cx,cy)),-1,heldMass,monitorAt(cx,cy)});
        heldMass=heldRadius=0;++audit.scoops;
    }
    previousButton=button;
    if(!cValid) return;
    const float speed=std::sqrt(cvx*cvx+cvy*cvy);
    cursorStill=speed<30?cursorStill+dt:0;
    const int cursorMon=monitorAt(cx,cy);
    const float sweepSpeed=std::hypot(cx-sweepX,cy-sweepY)/std::max(dt,0.0001f);
    for(Person& p:people) {
        if(p.held || p.inside) continue;
        const float d=sceneScaleAt(p.x,p.y),s=p.size*d;
        const float dx=cx-p.x,dy=cy-(p.y-14*s),r2=dx*dx+dy*dy;
        p.cursorCd-=dt;
        p.waveCd-=dt;
        if(p.mode!=Person::Mode::Walk && p.mode!=Person::Mode::Climb) continue;
        // The cursor stopped nearby - wave at it (once in a while).
        if(p.mode==Person::Mode::Walk && cursorStill>0.7f && p.waveCd<=0 && std::fabs(dx)<90*d && std::fabs(dy)<90*d) {
            p.dir=dx>0?1:-1;p.wave=1.5f;p.waveCd=30;
        }
        if(sweepSpeed>600 && !mitten && SegmentHitsBox(sweepX,sweepY,cx,cy,
            p.x-6*s-3*d,p.y-28*s-3*d,p.x+6*s+3*d,p.y+3*d)) {
            if(p.mode==Person::Mode::Climb) dropOff(p,std::clamp(cvx*0.1f,-180.0f,180.0f),-40);
            else {p.mode=Person::Mode::Down;p.downT=1.7f;p.downSide=cvx>0?1.0f:-1.0f;}
            p.cursorAim=false;p.throwT=0;++audit.cursorKnockdowns;
            // Three times out of four they hold a grudge and throw back once up, wherever the cursor is.
            p.grudge=rng.next()<0.75f;p.cursorCd=0;
            chunk(p.x,p.y-4*s,cvx*0.08f,-100,1.5f*SCENE_SCALE);thud=0.5f;
        } else if(p.mode==Person::Mode::Walk && !mitten && p.cursorCd<=0 && p.crossing<0 && cursorMon==monitorAt(p.x,p.y)) {
            // Reach: a cursor within 125u (u = 2 points) now and then; a grudge, from anywhere.
            const float dpi=dpiAt(p.x,p.y),u=2*dpi;
            if(!p.grudge && (r2>(p.gun?300:125)*(p.gun?300:125)*u*u || r2<40*40)) continue;
            p.dir=dx>0?1:-1;
            if(p.gun) {               // a blaster shoots the cursor instead of lobbing at it
                shoot(p,cx,cy);p.cursorAim=true;p.cursorCd=rng.range(3,6);p.grudge=false;++audit.cursorThrows;continue;
            }
            const float hx=p.x+float(p.dir)*3*u,hy=p.y-14*u;
            float vx,vy;
            aimShot(hx,hy,cx,cy,dpi,vx,vy);
            float mass=digAt(p.key,p.lx,3*d,1.0f);
            balls.push_back({hx,hy,vx,vy,1.6f,p.id,mass});
            p.throwT=0.35f;p.cursorAim=true;
            if(p.grudge) {p.grudge=rng.next()<0.5f;p.cursorCd=p.grudge?1.4f:rng.range(9,18);}   // one or two throws
            else p.cursorCd=rng.range(9,18);
            ++audit.cursorThrows;
        }
    }
}

void Sim::extras(float dt) {
    for(size_t i=0;i<footprints.size();) {
        auto& f=footprints[i];f.life-=dt*(snowing?1.0f+float(mode)*0.8f:0.1f);
        if(f.life<=0 || !ledge(f.key)) {f=footprints.back();footprints.pop_back();} else ++i;
    }
    // Window ice: top AND bottom edges, tracked by window key, so moving a window carries its ice.
    if(time>2 && (icicles.empty() || extraT<dt)) for(const Ledge& l:ledges) {
        if(l.floor) continue;
        if(std::any_of(icicles.begin(),icicles.end(),[&](const Icicle& ice){return ice.key==l.key;})) continue;
        for(float lx=18;lx<l.right()-l.left-10;lx+=117) {
            for(bool bottom:{false,true}) {
                float y=l.top;
                if(bottom) for(const Occ& o:occ) if(o.z==l.z) {y=float(o.r.bottom);break;}
                icicles.push_back({l.key,lx,y-l.top,demo?rng.range(5,13):0,0,rng.range(0,4),bottom});
            }
        }
    }
    for(size_t i=0;i<icicles.size();) {
        Icicle& ice=icicles[i];const Ledge* l=ledge(ice.key);
        if(!l || ice.lx>=l->right()-l->left) {
            if(ice.length>2 && sparks.size()<500) sparks.push_back({ice.lastX,ice.lastY,0,40,2,ice.length,5});
            ice=icicles.back();icicles.pop_back();continue;
        }
        if(ice.bottom) for(const Occ& o:occ) if(o.z==l->z) {ice.y=float(o.r.bottom)-l->top;break;}
        ice.length=std::min(16*dpiAt(l->left,l->top),ice.length+dt*(demo?0.4f:0.025f));
        ice.drip-=dt;
        const float x=l->left+ice.lx,y=l->top+ice.y;
        ice.lastX=x;ice.lastY=y;
        if(ice.drip<0) {ice.drip=rng.range(3,7);if(sparks.size()<500) sparks.push_back({x,y+ice.length,0,35,0.6f,0.7f,4});}
        if(cValid && std::fabs(cx-x)<6 && cy>=y-3 && cy<y+ice.length+4 && ice.length>2) {
            if(sparks.size()<500) sparks.push_back({x,y,cvx*0.12f,40,2,ice.length,5});
            ice.length=0;++audit.icicleBreaks;
        }
        ++i;
    }
    // Small, bounded spark pool also contains droplets and New Year's fireworks.
    // Sparks fly with the fire's strength and drift with the wind.
    for(const Village& v:villages) if(v.flame>0 && sparks.size()<400 && rng.next()<dt*7*v.flame) {
        const Ledge* l=ledge(v.key);if(!l) continue;
        sparks.push_back({l->left+v.fire, surface(*l,v.fire)-7*v.dpi,rng.range(-6,6)+wind()*0.4f,rng.range(-30,-16),rng.range(0.5f,1.6f),v.dpi,0});
    }
    if(newyear) {
        fireworksT+=dt;
        if(fireworksT<45 && std::floor(fireworksT/1.4f)!=std::floor((fireworksT-dt)/1.4f) && sparks.size()<350) {
            for(const auto& mon:monitors) {
                float x=rng.range(float(mon.bounds.left)+80,float(mon.bounds.right)-80);
                float y=rng.range(float(mon.bounds.top)+100,float(mon.bounds.top)+float(mon.bounds.bottom-mon.bounds.top)*0.55f);
                int col=int(rng.range(1,4));
                for(int k=0;k<40;++k) {
                    float a=float(k)*6.2831853f/40;
                    sparks.push_back({x,y,std::cos(a)*rng.range(45,110),std::sin(a)*rng.range(45,110),rng.range(1,2.3f),1.5f*SCENE_SCALE*mon.dpi,col});
                }
            }
            for(Person& p:people) p.wave=2;
        }
    }
    for(size_t i=0;i<sparks.size();) {
        Spark& p=sparks[i];p.life-=dt;p.x+=p.vx*dt;p.y+=p.vy*dt;
        if(p.color!=0) p.vy+=(p.color==5?700.0f:38.0f)*dt;
        if(p.life<=0) {p=sparks.back();sparks.pop_back();} else ++i;
    }
    // Sparrows pick real visible ledges, land, hop and flee from the approaching cursor.
    if(birds.size()<4 && time>(demo?3:20)) {
        Bird b;b.x=rng.range(0,float(w));b.y=40;b.vx=65;b.t=1;b.phase=rng.range(0,6.28f);
        birds.push_back(b);
    }
    for(Bird& b:birds) {
        b.t-=dt;b.phase+=dt*(b.state==1?5:18);
        if(b.state==0 && b.t<=0) {
            std::vector<const Ledge*> choices;
            for(const Ledge& l:ledges) if(!l.vis.empty() && l.top>30) choices.push_back(&l);
            if(!choices.empty()) {
                const Ledge* l=choices[size_t(rng.next()*choices.size())%choices.size()];
                b.key=l->key;b.lx=rng.range(12,std::max(13.0f,l->right()-l->left-12));
                b.t=6;b.state=2;
            }
        }
        const Ledge* l=ledge(b.key);
        if(b.state==2 && l) {
            float tx=l->left+b.lx,ty=surface(*l,b.lx)-2;
            b.x+=(tx-b.x)*std::min(1.0f,dt*3);b.y+=(ty-b.y)*std::min(1.0f,dt*3);
            if(std::fabs(b.x-tx)<3 && std::fabs(b.y-ty)<3) {b.state=1;b.t=rng.range(5,14);}
        } else if(b.state==1 && l) {
            b.x=l->left+b.lx;b.y=surface(*l,b.lx)-std::fabs(std::sin(b.phase))*2;
            if(std::sin(b.phase)>0.9f) b.lx=std::clamp(b.lx+float(b.dir)*dt*24,2.0f,l->right()-l->left-2);
            if(b.t<=0) {b.dir=-b.dir;b.t=8;}
        } else {b.x+=b.vx*dt;b.y+=b.vy*dt;}
        if(cValid && (b.x-cx)*(b.x-cx)+(b.y-cy)*(b.y-cy)<65*65 && b.state!=3) {
            b.state=3;b.vx=b.x<cx?-100.0f:100.0f;b.vy=-85;b.t=5;++audit.birdFlights;
        }
        if(!l && (b.state==1||b.state==2)) {b.state=3;b.t=3;b.vy=-70;}
        if(b.state==3 && b.t<0) {b.state=0;b.t=1;b.vy=0;b.y=80;b.x=std::clamp(b.x,0.0f,float(w));}
    }
    if(!cat.key && !villages.empty()) {
        cat.key=villages.front().key;cat.lx=villages.front().center+65;cat.t=2;
    }
    if(const Ledge* l=ledge(cat.key)) {
        const float d=sceneScaleAt(l->left+cat.lx,l->top-2);
        cat.t-=dt;cat.phase+=dt*(cat.state==3?17:8);
        float goal=cat.lx;
        if(!cat.carrot) for(Snowman& sm:snowmen) if(sm.key==cat.key && sm.done && sm.carrot) {
            goal=sm.lx;
            if(std::fabs(cat.lx-goal)<7*d) {
                if(cat.state==0) {cat.state=2;cat.vy=-160*d;cat.y=surface(*l,cat.lx);}
                if(cat.state==2 && cat.y<surface(*l,cat.lx)-12*d) {
                    sm.carrot=false;cat.carrot=true;cat.t=9;++audit.carrots;
                }
            }
            break;
        }
        if(goal!=cat.lx) cat.dir=goal>cat.lx?1:-1;
        if(cat.t<0) {cat.t=rng.range(2,6);cat.dir=-cat.dir;cat.state=0;cat.carrot=false;}
        if(cat.state==0 || cat.state==3) cat.lx+=float(cat.dir)*dt*(cat.state==3?70:17)*d;
        if(cat.lx<12 || cat.lx>l->right()-l->left-12) {cat.dir=-cat.dir;cat.lx=std::clamp(cat.lx,12.0f,l->right()-l->left-12);}
        cat.x=l->left+cat.lx;
        float floor=surface(*l,cat.lx);
        if(cat.state!=1 && cat.state!=2 && !cat.carrot) for(const Flake& f:flakes) {
            if(f.kind==0 && std::fabs(f.x-cat.x)<13*d && f.y>floor-32*d && f.y<floor-8*d) {cat.state=1;cat.vy=-125*d;cat.y=floor;break;}
        }
        if(cat.state==1 || cat.state==2) {
            cat.vy+=420*d*dt;cat.y+=cat.vy*dt;
            if(cat.y>=floor) {cat.y=floor;cat.state=cat.carrot?3:0;}
        }
        else cat.y=floor;
    }
}
