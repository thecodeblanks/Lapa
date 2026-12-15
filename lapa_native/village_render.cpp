#include "renderer.h"
#include <algorithm>
#include <cmath>

void Renderer::village(const Sim& sim,const Village& v) {
    const Ledge* l=sim.ledge(v.key);if(!l) return;
    const float d=v.dpi,off=l->left;
    auto ground=[&](float lx){return Sim::surface(*l,lx);};
    const C3 wood{0.39f,0.25f,0.15f},ice{0.79f,0.86f,0.95f};
    auto igloo=[&](float at,int blocks,bool main) {
    const float ix=off+at,iy=ground(at);
    if(Sim::visibleAt(*l,ix)) {
        // Staggered blocks get narrower in each course, giving a curved dome with individual seams.
        const int counts[]={7,6,4,2};const float widths[]={39,35,27,15};
        int block=0;
        for(int row=0;row<4;++row) {
            float bw=widths[row]/counts[row];
            for(int col=0;col<counts[row];++col,++block) {
                if(block>=blocks) continue;
                float x0=ix+(-widths[row]*0.5f+col*bw)*d,x1=x0+bw*d;
                float y1=iy-row*5.1f*d,y0=y1-5.2f*d;
                const float tone=0.91f+0.05f*std::sin(float(block)*1.7f);
                quad(x0,y0,x1,y1,1,4,{0.56f,0.65f,0.76f});
                quad(x0+0.4f*d,y0+0.4f*d,x1-0.3f*d,y1-0.2f*d,1,4,{tone*0.94f,tone*0.98f,tone});
            }
        }
        if(blocks>=12) {
            float door=ix+12*d;
            // Entrance arch: dark during the day, softly amber after dusk.
            disc(door,iy-5*d,5.6f*d,ice);
            quad(door-5.6f*d,iy-5*d,door+5.6f*d,iy,1,4,ice);
            C3 inside=sim.night?C3{0.95f,0.47f,0.12f}:C3{0.21f,0.28f,0.38f};
            disc(door,iy-5*d,3.8f*d,inside);
            quad(door-3.8f*d,iy-5*d,door+3.8f*d,iy,1,4,inside);
            if(sim.night) disc(door,iy-2*d,20*d,{1,0.57f,0.17f},0.30f,6);
        }
    }
    // Improvements, once all the igloos stand: lanterns at the doors, then a chimney and a flag on the first.
    if(Sim::visibleAt(*l,ix) && blocks>=19) {
        const float door=ix+12*d;
        if(v.upgrade>=1) {
            seg(door+8*d,iy,door+8*d,iy-11*d,0.9f*d,wood);
            disc(door+8*d,iy-12*d,1.6f*d,{1,0.82f,0.35f});
            disc(door+8*d,iy-12*d,(sim.night?12:5)*d,{1,0.7f,0.25f},sim.night?0.35f:0.15f,6);
        }
        if(main && v.upgrade>=2) {
            quad(ix+7*d,iy-22*d,ix+11*d,iy-14*d,1,4,{0.45f,0.47f,0.52f});
            for(int k=0;k<3;++k) {
                const float age=std::fmod(sim.time*0.5f+k*0.33f,1.0f);
                disc(ix+9*d+sim.windSpeed()*0.15f*age*d,iy-(24+18*age)*d,(1.5f+3*age)*d,{0.75f,0.77f,0.8f},0.4f*(1-age));
            }
        }
        if(main && v.upgrade>=3) {
            seg(ix-2*d,iy-20*d,ix-2*d,iy-34*d,0.8f*d,wood);
            const float wave=std::sin(sim.time*4)*1.2f*d;
            tri(ix-2*d,iy-34*d,ix-2*d,iy-28*d,ix+7*d,iy-31*d+wave,{0.86f,0.2f,0.2f});
        }
    }
    };
    igloo(v.igloo,v.blocks,true);
    for(int k=0;k<v.extraCount;++k) igloo(v.extraIgloo[k],v.extraBlocks[k],false);
    // Inside the tunnel: a little shade where it runs under the drift.
    if(v.tunnelDug>2*d) {
        const float x0=off+v.tunnel-20*d;
        quad(x0,l->top-13*d,x0+v.tunnelDug,l->top,0.22f,4,{0.10f,0.14f,0.22f});
    }
    // The chest at the end of a finished tunnel, opening; what was in it shows above for a moment.
    {
        const float cx=off+v.tunnel+26*d,cy=ground(v.tunnel+26*d);
        if((v.chestT>0 || v.lootT>0) && Sim::visibleAt(*l,cx)) {
            const C3 brown{0.47f,0.29f,0.13f},gold{0.95f,0.78f,0.25f};
            quad(cx-6*d,cy-6*d,cx+6*d,cy,1,4,brown);
            quad(cx-6*d,cy-4*d,cx+6*d,cy-3*d,1,4,gold);
            const float open=v.lootT>0?1.0f:std::min(1.0f,v.chestT/2);
            seg(cx-6*d,cy-6*d,cx-6*d+12*d*std::cos(open*1.9f),cy-6*d-12*d*std::sin(open*1.9f)*0.5f,2*d,brown);
            if(v.lootT>0) {
                const float y=cy-14*d-(4-v.lootT)*3*d;
                if(v.loot==0) {seg(cx,y,cx,y-10*d,1*d,wood);quad(cx-2.5f*d,y,cx+2.5f*d,y+4*d,1,4,{0.7f,0.72f,0.76f});}
                else if(v.loot==1) {quad(cx-4*d,y-2*d,cx+4*d,y,1,4,{0.25f,0.27f,0.32f});quad(cx-3*d,y,cx-1*d,y+3*d,1,4,{0.25f,0.27f,0.32f});quad(cx+4*d,y-2*d,cx+5*d,y,1,4,{1,0.55f,0.15f});}
                else {disc(cx,y-2*d,3.5f*d,gold);disc(cx,y-2*d,1.5f*d,brown);}
            }
        }
    }
    float fx=off+v.fire,fy=ground(v.fire);
    if(Sim::visibleAt(*l,fx) && v.wood) {
        quad(fx-12*d,fy-0.7f*d,fx+12*d,fy+0.8f*d,0.38f,3,{0.19f,0.17f,0.17f});
        for(int k=0;k<7;++k) {
            float a=float(k)*6.28318f/7;
            disc(fx+std::cos(a)*8*d,fy+std::sin(a)*2*d,1.4f*d,{0.41f,0.43f,0.47f});
        }
        seg(fx-5*d,fy-1*d,fx+5*d,fy-4*d,2.6f*d,wood);
        seg(fx-5*d,fy-4*d,fx+5*d,fy-1*d,2.5f*d,{0.52f,0.32f,0.17f});
        if(v.flame>0) {
            // Size follows the fire's strength; the flames lean (and flicker harder) in the wind.
            const float f=0.3f+0.7f*v.flame;
            const float lean=std::clamp(sim.windSpeed()/90.0f,-1.6f,1.6f);
            disc(fx,fy-4*d,27*d*f,{1,0.48f,0.12f},(sim.night?0.43f:0.18f)*v.flame,6);
            for(int k=0;k<5;++k) {
                float ph=sim.time*(7+k*0.7f+std::fabs(lean)*3)+k*2.1f;
                float h=(6+2.5f*std::sin(ph))*d*f,x=fx+(k-2)*1.6f*d;
                tri(x-2.2f*d,fy-3*d,x+2*d,fy-3*d,x+std::sin(ph*0.7f)*1.5f*d+lean*h*0.6f,fy-h-3*d,{1,0.37f+0.08f*k,0.08f});
                tri(x-1*d,fy-3*d,x+1*d,fy-3*d,x+lean*h*0.35f,fy-h*0.6f-3*d,{1,0.89f,0.40f});
            }
        } else if(v.wood>0) {
            // Out: a few embers, and smoke blown off with the wind for a while.
            for(int k=0;k<3;++k) disc(fx+(k-1)*2.5f*d,fy-2.5f*d,1.1f*d,{0.85f,0.25f,0.08f},0.5f+0.3f*std::sin(sim.time*3+k));
            if(v.smoke>0) for(int k=0;k<5;++k) {
                const float age=std::fmod(sim.time*0.8f+k*0.2f,1.0f);
                disc(fx+sim.windSpeed()*0.25f*age*d+std::sin(age*6+k)*2*d,fy-(5+28*age)*d,(2+4*age)*d,
                     {0.55f,0.57f,0.6f},0.35f*(1-age)*std::min(1.0f,v.smoke/2));
            }
        }
    }
    // A carried tree stays with its carrier until planted.
    float tx=off+v.tree,ty=ground(v.tree);bool tree=v.treePlanted>0;
    if(!tree) for(const Person& p:sim.people) if(p.site>=0 && p.site<int(sim.villages.size()) &&
        &sim.villages[p.site]==&v && p.cargo==3) {tx=p.x+8*d;ty=p.y-7*d;tree=true;break;}
    if(tree && Sim::visibleAt(*l,tx)) {
        seg(tx,ty,tx,ty-21*d,2.2f*d,wood);
        for(int k=0;k<3;++k) {
            float y=ty-(3+6*k)*d,half=(10-2*k)*d;
            tri(tx-half,y,tx+half,y,tx,ty-(14+6*k)*d,{0.08f,0.28f+0.04f*k,0.19f});
            seg(tx-half*0.65f,y-2*d,tx+half*0.2f,y-3*d,1.1f*d,{0.79f,0.88f,0.91f},0.9f);
        }
        for(int k=0;k<v.ornaments;++k) {
            float y=ty-(6+float(k)*1.7f)*d;
            float x=tx+std::sin(k*2.4f)*(8-k*0.55f)*d;
            C3 c=k%3==0?C3{1,0.25f,0.19f}:k%3==1?C3{1,0.84f,0.25f}:C3{0.32f,0.72f,1};
            float blink=0.6f+0.4f*std::sin(sim.time*2.1f+k);
            disc(x,y,1.15f*d,c,blink);
            if(sim.night) disc(x,y,4*d,c,blink*0.5f,6);
        }
        if(v.ornaments>=10) {
            float sy=ty-27*d;
            tri(tx-2*d,sy+1*d,tx+2*d,sy+1*d,tx,sy-3*d,{1,0.83f,0.30f});
            tri(tx-2*d,sy-1*d,tx+2*d,sy-1*d,tx,sy+3*d,{1,0.83f,0.30f});
        }
    }
    for(int team=0;team<2;++team) if(v.walls[team]>0) {
        float x=off+v.center-(team?315.0f:225.0f)*d,y=ground(x-off);
        float h=5*v.walls[team]*d;
        for(int k=0;k<4;++k) {
            quad(x+(k-2)*4*d,y-h,x+(k-1)*4*d-0.3f*d,y,1,4,{0.84f,0.91f,0.98f});
            seg(x+(k-2)*4*d,y-h,x+(k-1)*4*d,y-h,0.5f*d,{0.48f,0.59f,0.72f});
        }
        seg(x+10*d,y,x+10*d,y-11*d,0.55f*d,wood);
        tri(x+10*d,y-11*d,x+16*d,y-9*d,x+10*d,y-7*d,team?C3{0.24f,0.55f,0.91f}:C3{0.90f,0.26f,0.24f});
    }
    for(const Person& p:sim.people) if(p.site>=0 && p.site<int(sim.villages.size()) &&
        &sim.villages[p.site]==&v && p.job==Person::Job::Sled) {
        // Pulled behind on the way up, ridden on the way down; it faces where it goes and lies on the slope.
        const float f=p.dir>=0?1.0f:-1.0f;
        float x=p.x+(p.taskPhase==0?-f*11.0f:f*2.0f)*d;
        const float ym=ground(x-off)-1*d;
        const float tilt=std::clamp(ground(x+f*7*d-off)-ground(x-f*7*d-off),-6*d,6*d);
        const float yb=ym-tilt*0.5f, yf=ym+tilt*0.5f;
        auto at=[&](float u){return x+f*u*d;};
        auto ay=[&](float u){return yb+(yf-yb)*(u+7)/14;};
        seg(at(-7),ay(-7),at(7),ay(7),1.2f*d,{0.46f,0.25f,0.15f});
        seg(at(-5),ay(-5)-3*d,at(6),ay(6)-3*d,2*d,{0.75f,0.34f,0.19f});
        seg(at(7),ay(7),at(9),ay(7)-2*d,1*d,wood);
        if(p.taskPhase==0) seg(p.x,p.y-7*d,at(9),ay(7)-2*d,0.4f*d,{0.65f,0.59f,0.47f});
    }
    if(v.angel>0) {
        float x=off+v.center+47*d,y=ground(x-off);
        for(int k=-1;k<=1;k+=2) {
            seg(x,y-1*d,x+float(k)*9*d,y-3*d,3*d,{0.55f,0.65f,0.77f},0.30f*v.angel);
            seg(x,y-1*d,x+float(k)*7*d,y+1*d,2*d,{0.55f,0.65f,0.77f},0.27f*v.angel);
        }
    }
}

void Renderer::extras(const Sim& sim) {
    for(const Footprint& f:sim.footprints) {
        const Ledge* l=sim.ledge(f.key);if(!l) continue;
        float x=l->left+f.lx,y=Sim::surface(*l,f.lx);
        if(!Sim::visibleAt(*l,x)) continue;
        quad(x-1.2f*f.size,y-0.6f*f.size,x+1.2f*f.size,y+0.5f*f.size,std::min(0.30f,f.life/80),3,{0.25f,0.36f,0.50f});
    }
    for(const Icicle& ice:sim.icicles) {
        const Ledge* l=sim.ledge(ice.key);if(!l || ice.length<0.5f) continue;
        float x=l->left+ice.lx,y=l->top+ice.y,d=sim.dpiAt(x,y);
        if(sim.hiddenAt(x,y,l->z)) continue;
        tri(x-1.5f*d,y,x+1.5f*d,y,x,y+ice.length,{0.67f,0.79f,0.91f});
        seg(x-0.3f*d,y,x,y+ice.length*0.72f,0.45f*d,{0.95f,0.98f,1});
    }
    for(const Bird& b:sim.birds) {
        const Ledge* l=sim.ledge(b.key);
        if(b.state==1 && l && !Sim::visibleAt(*l,b.x)) continue;
        float d=sim.sceneScaleAt(b.x,b.y),x=b.x,y=b.y;
        C3 body{0.40f,0.29f,0.21f},wing{0.26f,0.22f,0.20f};
        disc(x,y-3*d,2.7f*d,body);disc(x+b.dir*2*d,y-5*d,1.9f*d,{0.49f,0.37f,0.26f});
        disc(x+b.dir*2.8f*d,y-5.2f*d,0.35f*d,{0.06f,0.06f,0.07f});
        tri(x+b.dir*3.5f*d,y-5*d,x+b.dir*5*d,y-4.6f*d,x+b.dir*3.5f*d,y-4.3f*d,{0.75f,0.62f,0.37f});
        seg(x-b.dir*2*d,y-2*d,x-b.dir*5*d,y-3*d,1.6f*d,wing);
        if(b.state!=1) seg(x,y-3*d,x-4*d,y-3*d-std::sin(b.phase)*5*d,1.8f*d,wing);
        else {seg(x-d,y-d,x-d,y,0.45f*d,wing);seg(x+d,y-d,x+d,y,0.45f*d,wing);}
    }
    const Cat& c=sim.cat;const Ledge* l=sim.ledge(c.key);
    if(l && Sim::visibleAt(*l,c.x)) {
        float d=sim.sceneScaleAt(c.x,c.y),x=c.x,y=c.y;int dir=c.dir;
        C3 fur{0.63f,0.39f,0.21f},dark{0.37f,0.24f,0.17f};
        seg(x-4*d,y-4*d,x+3*d,y-4*d,4.2f*d,fur);
        disc(x+dir*5*d,y-6*d,2.6f*d,fur);
        tri(x+dir*3*d,y-7*d,x+dir*4*d,y-10*d,x+dir*5*d,y-7*d,fur);
        tri(x+dir*5*d,y-7*d,x+dir*7*d,y-9.6f*d,x+dir*7*d,y-6.5f*d,fur);
        disc(x+dir*6.3f*d,y-6.4f*d,0.4f*d,{0.17f,0.22f,0.13f});
        for(int k=0;k<4;++k) {
            float px=x+(k<2?-3.0f:3.0f)*d;
            float step=std::sin(c.phase+k*2.4f)*1.4f*d;
            seg(px,y-3*d,px+step,y,1.1f*d,k%2?fur:dark);
        }
        seg(x-dir*4*d,y-4*d,x-dir*8*d,y-6*d-std::sin(c.phase*0.5f)*d,1.8f*d,fur);
        seg(x-dir*8*d,y-6*d,x-dir*9*d,y-10*d,1.5f*d,dark);
        for(int k=-1;k<=1;++k) seg(x+dir*6*d,y-5*d,x+dir*9*d,y-5*d+k*d,0.25f*d,{0.88f,0.85f,0.75f});
        if(c.carrot) tri(x+dir*7*d,y-4*d,x+dir*7*d,y-2.5f*d,x+dir*12*d,y-2*d,{0.98f,0.47f,0.09f});
    }
    const C3 colors[]={{1,0.66f,0.23f},{1,0.33f,0.46f},{0.38f,0.75f,1},{1,0.87f,0.36f},{0.75f,0.87f,0.98f}};
    for(const Spark& p:sim.sparks) {
        C3 col=colors[std::clamp(p.color,0,4)];
        if(p.color==5) {
            tri(p.x-1,p.y,p.x+1,p.y,p.x+std::sin(sim.time*5)*2,p.y+p.r,{0.76f,0.88f,0.98f});
            continue;
        }
        if(p.color>0 && p.color<4) seg(p.x-p.vx*0.035f,p.y-p.vy*0.035f,p.x,p.y,p.r,col,std::min(1.0f,p.life));
        disc(p.x,p.y,p.r,col,std::min(1.0f,p.life));
    }
}
