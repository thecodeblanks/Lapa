#include "sim.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace {

constexpr float kGravity = 1400.0f;
constexpr size_t kMaxFlakes = 6000; // falling weather has its own much lower cap; reserve room for shed snow
constexpr float kRepose = 1.6f;        // the steepest step between neighbouring columns, in pixels
constexpr float kShakeSpeed = 1800.0f; // a window moved faster than this (px/s) sheds some of its snow
// Keep weather sparse: faster travel and more settled powder per flake, not more particles.
float FallSpeed(float r, Rng& rng) { return rng.range(85, 120)+r*24; }
constexpr float kWeatherDeposit = 3.0f; // column-height contribution per unit flake radius (formerly 0.6)

struct ModeInfo { float rate, wind, gust; };
// rate: flakes per second for every 1000 px of width.
constexpr ModeInfo kModes[] = {
    { 6.0f, 6.0f, 4.0f },     // light
    { 16.0f, 14.0f, 10.0f },   // normal
    { 60.0f, 110.0f, 65.0f }, // blizzard
};

const ModeInfo& Info(int mode) { return kModes[std::clamp(mode, 0, 2)]; }
size_t WeatherCap(int mode) { return mode==2?1900:mode==1?950:420; }

}

Sim::Sim(int w_, int h_) : w(w_), h(h_) {
    flakes.reserve(kMaxFlakes+32);people.reserve(40);balls.reserve(128);
    rng.s ^= GetTickCount();
    if (!rng.s) rng.s = 1;
}

void Sim::setBounds(int w_, int h_) { w = w_; h = h_; }

void Sim::clear() {
    flakes.clear();
    balls.clear();
    snowmen.clear();
    footprints.clear(); sparks.clear(); icicles.clear();
    for(Village& v:villages) {
        v.blocks=v.wood=v.ornaments=0;v.blockStock=v.flame=v.treePlanted=v.tunnelDug=v.angel=0;
        v.walls[0]=v.walls[1]=0;
    }
    populated=false; heldMass=heldRadius=0; heldPerson=-1;
    for (Person& p : people) {
        if(p.site>=0 && p.site<int(villages.size()) && villages[p.site].key==p.key) p.job=p.homeJob;
        else {p.site=-1;p.job=Person::Job::Wander;p.visit=std::min(p.visit,90.0f);}
        p.inside=p.held=p.traveler=false;p.taskPhase=0;p.taskT=p.cargo=0;p.angle=0;p.target=p.lx;
    }

    for (Person& p : people) {
        p.snowman = -1;
        p.ballR = 0;
        if (p.job == Person::Job::Roll || p.job == Person::Job::Carry || p.job == Person::Job::Decorate) p.job = Person::Job::Wander;
    }
    for (Ledge& l : ledges) {
        std::fill(l.h.begin(), l.h.end(), 0.0f);
        l.spill = 0; l.cornice[0]=l.cornice[1]=0;
    }
}

float Sim::settled() const {
    float sum = 0;
    for (const Ledge& l : ledges)
        for (float v : l.h) sum += v * COL;
    return sum;
}

float Sim::wind() const {
    const ModeInfo& m = Info(mode);
    return m.wind + m.gust * (0.6f * std::sin(time * 0.23f) + 0.4f * std::sin(time * 0.71f + 1.3f));
}

void Sim::makeCap(Ledge& l) {
    const int n = int(l.h.size());
    l.cap.resize(n);
    l.hard.resize(n, 0);
    const float base = l.floor ? 46.0f : 23.0f;
    const float width = float(n) * COL;
    for (int i = 0; i < n; ++i) {
        float x = (float(i) + 0.5f) * COL;
        float edge = std::min(x, width - x);
        // Snow thins out towards the corners, as it does on a real ledge.
        float taper = std::sqrt(std::clamp(edge / 16.0f, 0.0f, 1.0f));
        float wave = 0.86f + 0.10f * std::sin(x * 0.045f + l.seed) + 0.06f * std::sin(x * 0.013f + l.seed * 2.1f);
        l.cap[i] = base * taper * wave;
    }
}

void Sim::chunk(float x, float y, float vx, float vy, float r,float mass) {
    if (flakes.size() >= kMaxFlakes) {
        // A large simultaneous window collapse coalesces excess mass rather than discarding it.
        if(mass>0 && !flakes.empty()) flakes.back().mass+=mass;
        return;
    }
    flakes.push_back(Flake{ x, y, vx, vy, r, rng.range(0, 6.28f), 1.0f, 1, mass });
}

// Throws loose a fraction of a ledge's visible snow as chunks.
void Sim::crumble(const Ledge& l, float fraction, float vx, float vy) {
    const int n = int(l.h.size());
    for (int i = 0; i < n; i += 3) {
        float mass=0;
        for (int j=i;j<std::min(n,i+3);++j) mass+=l.h[j]*fraction*COL;
        if (mass<0.05f) continue;
        chunk(l.left+(float(i)+1.5f)*COL, l.top-l.h[i]*0.5f,
              vx+rng.range(-22,22), vy+rng.range(-35,10), std::clamp(std::sqrt(mass)*0.25f,1.2f,5.0f),mass);
    }
}

void Sim::setWindows(const std::vector<WinInfo>& wins, const std::vector<RECT>& floors, float dt) {
    std::unordered_map<uintptr_t, size_t> old;
    for (size_t i = 0; i < ledges.size(); ++i)
        if (!ledges[i].floor) old[ledges[i].key] = i;
    std::vector<bool> kept(ledges.size(), false);

    occ.clear();
    shaken.clear();
    std::vector<Ledge> next;
    int z = 0;
    for (const WinInfo& wi : wins) {
        occ.push_back({ wi.r, z });
        if (wi.ledge) {
            const uintptr_t key = reinterpret_cast<uintptr_t>(wi.hwnd);
            const int n = std::max(1, int(float(wi.r.right - wi.r.left) / COL));
            Ledge l;
            if (auto it = old.find(key); it != old.end()) {
                kept[it->second] = true;
                l = std::move(ledges[it->second]);
                const float dx = float(wi.r.left) - l.left, dy = float(wi.r.top) - l.top;
                const float speed = std::sqrt(dx * dx + dy * dy) / std::max(dt, 0.001f);
                if (speed > kShakeSpeed && !sink) {
                    const float f = std::min(0.85f, (speed - kShakeSpeed) / 4000.0f);
                    crumble(l, f, -dx / std::max(dt, 0.001f) * 0.15f, -80);
                    shaken.push_back(key);
                    for (float& v : l.h) v *= 1 - f;
                }
                if (int(l.h.size()) > n && !sink) {
                    // The window got narrower: what hung past the new edge falls.
                    for (int i = n; i < int(l.h.size()); ++i) {
                        if (l.h[i]<=0) continue;
                        chunk(float(wi.r.left)+float(i)*COL, l.top-l.h[i]*0.5f,rng.range(-30,30),-40,2.5f,l.h[i]*COL);
                    }
                }
            } else {
                l.key = key;
                l.seed = rng.range(0, 100);
            }
            if (int(l.h.size()) != n) {
                l.h.resize(n, 0.0f); l.hard.resize(n,0);
                makeCap(l);
                if (demo) for (int i = 0; i < n; ++i) l.h[size_t(i)] = std::max(l.h[size_t(i)], l.cap[size_t(i)] * 0.7f);
            }
            l.left = float(wi.r.left);
            l.top = float(wi.r.top);
            l.z = z;
            next.push_back(std::move(l));
        }
        ++z;
    }

    // Floors keep their snow while the monitor layout stays the same.
    std::vector<Ledge> oldFloors;
    for (Ledge& l : ledges) if (l.floor) oldFloors.push_back(std::move(l));
    for (size_t i = 0; i < floors.size(); ++i) {
        const RECT& r = floors[i];
        const int n = std::max(1, int(float(r.right - r.left) / COL));
        Ledge l;
        if (i < oldFloors.size() && int(oldFloors[i].h.size()) == n && oldFloors[i].left == float(r.left) && oldFloors[i].top == float(r.bottom))
            l = std::move(oldFloors[i]);
        else {
            l.floor = true;
            l.key = kFloorKey | i;
            l.seed = rng.range(0, 100);
            l.h.assign(n, 0.0f);
            makeCap(l);
            if (demo) for (int k = 0; k < n; ++k) l.h[size_t(k)] = l.cap[size_t(k)] * 0.7f;
        }
        l.left = float(r.left);
        l.top = float(r.bottom);
        l.z = 1 << 30;
        next.push_back(std::move(l));
    }

    // Windows that closed or were minimized drop their snow.
    for (size_t i = 0; i < ledges.size(); ++i)
        if (!sink && !ledges[i].floor && !kept[i] && !ledges[i].h.empty()) crumble(ledges[i], 1.0f, 0, -30);

    ledges = std::move(next);
    index.clear();
    for (size_t i = 0; i < ledges.size(); ++i) index.push_back({ ledges[i].key, int(i) });
    std::sort(index.begin(), index.end());
    computeVis();

    // Visitors on a window that went away or was shaken hard fall off; snowmen there crumble.
    for (Person& p : people) {
        if (p.mode == Person::Mode::Fall) continue;
        const Ledge* l = ledge(p.key);
        const bool shook = std::find(shaken.begin(), shaken.end(), p.key) != shaken.end();
        if (!l || shook) dropOff(p, rng.range(-60, 60), -150);
        else if (p.mode == Person::Mode::Climb) p.x = (p.dir > 0 ? l->left : l->right()) - float(p.dir) * 3 * p.size*sceneScaleAt(p.x,p.y);
    }
    for (size_t i = 0; i < snowmen.size();) {
        const bool shook = std::find(shaken.begin(), shaken.end(), snowmen[i].key) != shaken.end();
        if (!ledge(snowmen[i].key) || shook) {
            crumbleSnowman(snowmen[i]);
            snowmen.erase(snowmen.begin() + long(i));
        } else {
            ++i;
        }
    }
}

const Ledge* Sim::ledge(uintptr_t key) const {
    auto it = std::lower_bound(index.begin(), index.end(), std::pair<uintptr_t, int>{ key, -1 });
    return it != index.end() && it->first == key ? &ledges[size_t(it->second)] : nullptr;
}

Ledge* Sim::ledgeMut(uintptr_t key) { return const_cast<Ledge*>(ledge(key)); }

bool Sim::visibleAt(const Ledge& l, float x) {
    const int i = int(std::floor((x - l.left) / COL));
    return i >= 0 && i < int(l.vis.size()) && l.vis[size_t(i)];
}

float Sim::surface(const Ledge& l, float lx) {
    const int i = std::clamp(int(lx / COL), 0, int(l.h.size()) - 1);
    return l.top - l.h[size_t(i)];
}

void Sim::computeVis() {
    for (Ledge& l : ledges) {
        const int n = int(l.h.size());
        l.vis.assign(n, 1);
        const int y = int(l.top) - 1;
        const bool offscreen = l.top < 2 || l.top > float(h);
        for (int i = 0; i < n; ++i) {
            const int x = int(l.left + (float(i) + 0.5f) * COL);
            if (offscreen || x < 0 || x >= w) { l.vis[i] = 0; continue; }
            if(l.floor) continue; // taskbar snow sits in front of ordinary windows, on every monitor
            for (const Occ& o : occ) {
                if (o.z >= l.z) break;    // occ is in z-order, so the rest are below this ledge
                if (x >= o.r.left && x < o.r.right && y >= o.r.top && y < o.r.bottom) { l.vis[i] = 0; break; }
            }
        }
    }
}

float Sim::addSnow(Ledge& l, int i, float amt) {
    if (i < 0 || i >= int(l.h.size()) || amt <= 0) return 0;
    if (sink) amt = sink->change(l.left + (float(i) + 0.5f) * COL, l.top, amt);
    l.h[size_t(i)] += amt;
    return amt;
}

float Sim::takeSnow(Ledge& l, int i, float amt) {
    if (i < 0 || i >= int(l.h.size())) return 0;
    amt = std::min(amt, l.h[size_t(i)]);
    if (amt <= 0) return 0;
    if (sink) amt = -sink->change(l.left + (float(i) + 0.5f) * COL, l.top, -amt);
    l.h[size_t(i)] = std::max(0.0f, l.h[size_t(i)] - amt);
    return amt;
}

void Sim::deposit(Ledge& l, int i, float amt) {
    if (sink) { addSnow(l, i, amt); return; }   // the snow core settles and slides it itself
    const int n = int(l.h.size());
    const float edgeWind=wind()>0 ? float(i)/std::max(1,n-1) : 1-float(i)/std::max(1,n-1);
    const float old=l.h[i];
    l.h[i] += amt;
    l.hard[i] *= old/std::max(0.01f,l.h[i]);
    // Wind packs the sheltered end into a higher drift; the volume is still the deposited amount.
    const float ceiling=l.cap[i]*(0.85f+0.5f*edgeWind);
    float excess = l.h[i] - ceiling;
    if (excess <= 0) return;
    l.h[i] = ceiling;
    // Slide what does not fit to the nearest neighbour with room; past the ends it falls off.
    for (int d = 1; d <= 6 && excess > 0; ++d) {
        for (int j : { i - d, i + d }) {
            if (j < 0 || j >= n) { l.cornice[j<0?0:1] += excess * 0.5f; excess *= 0.5f; continue; }
            float room = l.cap[j] - l.h[j];
            if (room <= 0) continue;
            float put = std::min(room, excess);
            l.h[j] += put;
            excess -= put;
            if (excess <= 0) break;
        }
    }
    l.spill+=excess;
}

void Sim::relax(Ledge& l) {
    const int n = int(l.h.size());
    for (int i = 0; i + 1 < n; ++i) {
        float d = l.h[i] - l.h[i + 1];
        const float repose=kRepose+2.8f*std::min(l.hard[i],l.hard[i+1]);
        if (d > repose) {
            float m = (d - repose) * 0.25f;
            l.h[i] -= m; l.h[i + 1] += m;
        } else if (d < -repose) {
            float m = (-d - repose) * 0.25f;
            l.h[i + 1] -= m; l.h[i] += m;
        }
    }
    for (int i = 0; i < n; ++i) {
        // Ends hold their cap; the middle may drift a little higher, never into a tower.
        const float top=(i==0||i==n-1)?l.cap[i]:l.cap[i]*1.4f;
        if (l.h[i] > top + 0.5f) {
            l.spill += l.h[i] - top;
            l.h[i] = top;
        }
    }
    if (l.spill > 2.5f && (l.vis.empty() || l.vis[0] || l.vis[n - 1])) {
        bool leftSide = rng.next() < 0.5f;
        float x = leftSide ? l.left - 1 : l.right() + 1;
        chunk(x, l.top - 2, leftSide ? -25.0f : 25.0f, 0, std::clamp(l.spill * 0.5f, 1.5f, 3.5f),l.spill*COL);
        l.spill = 0;
    }
    if (!l.floor) for (int side=0;side<2;++side) {
        const int i=side? n-1:0;
        const float threshold=5+8*l.hard[i];
        if(l.cornice[side]>threshold) {
            chunk(side?l.right()+3:l.left-3,l.top-3,side?28.0f:-28.0f,10,3.5f,l.cornice[side]*COL);
            l.cornice[side]=0;
        }
    }
}

void Sim::setCursor(float x, float y, bool valid) {
    cx = x; cy = y; cValid = valid;
}

// A fast cursor sweeps the snow it passes through off its ledge.
void Sim::brush(float dt) {
    if (!cValid) { pValid = false; cvx=cvy=0; return; }
    sweepX=pValid?pcx:cx;sweepY=pValid?pcy:cy;
    if (pValid && dt > 0) {
        float vx = (cx - pcx) / dt, vy = (cy - pcy) / dt;
        cvx = cvx * 0.5f + vx * 0.5f;
        cvy = cvy * 0.5f + vy * 0.5f;
    }
    pcx = cx; pcy = cy; pValid = true;
    if (cvx * cvx + cvy * cvy < 220.0f * 220.0f) return;

    constexpr float R = 10.0f;
    for (Ledge& l : ledges) {
        if (cx < l.left - R || cx > l.right() + R) continue;
        if (cy > l.top + 4 || cy < l.top - 30) continue;
        const int i0 = std::max(0, int((cx - R - l.left) / COL));
        const int i1 = std::min(int(l.h.size()) - 1, int((cx + R - l.left) / COL));
        for (int i = i0; i <= i1; ++i) {
            if (!l.vis[i]) continue;
            float keep = std::clamp(l.top - cy - 3.0f, 0.0f, l.h[i]);
            float cut = l.h[i] - keep;
            if (cut < 0.4f) continue;
            l.h[i] = keep;
            if (rng.next() < 0.6f)
                chunk(l.left + (float(i) + 0.5f) * COL, l.top - keep - cut * 0.5f,
                      cvx * 0.35f + rng.range(-40, 40), std::min(cvy * 0.35f, 0.0f) - rng.range(60, 200),
                      std::clamp(cut * 0.4f, 1.4f, 3.5f));
        }
    }
}

void Sim::step(float dt) {
    time += dt;
    const float wnd = wind();
    const ModeInfo& m = Info(mode);
    // Record this frame's entire cursor path before any particle or person uses it.
    brush(dt);
    const float cursorVX=cValid && dt>0 ? (cx-sweepX)/dt : 0;
    const float cursorVY=cValid && dt>0 ? (cy-sweepY)/dt : 0;
    const float cursorSpeed=std::hypot(cursorVX,cursorVY);
    size_t weatherCount=0;
    for(const Flake& f:flakes) if(f.kind==0) ++weatherCount;

    if (snowing && !sink) {
        // Each physical monitor receives the SAME rate per 1000 px. A single wind/time drives every flake.
        float totalWidth=0;
        for(const auto& mon:monitors) totalWidth+=float(mon.bounds.right-mon.bounds.left);
        if(monitors.empty()) totalWidth=float(w);
        spawnAcc+=m.rate*totalWidth/1000*dt;
        while(spawnAcc>=1) {
            spawnAcc-=1;
            if(weatherCount>=WeatherCap(mode) || flakes.size()>=kMaxFlakes) { spawnAcc=0; break; }
            float pick=rng.range(0,totalWidth),x=pick,y=-5;
            for(const auto& mon:monitors) {
                const float width=float(mon.bounds.right-mon.bounds.left);
                if(pick<width) { x=float(mon.bounds.left)+pick; y=float(mon.bounds.top)-5; break; }
                pick-=width;
            }
            float r=rng.next()<0.92f?rng.range(0.65f,1.5f):rng.range(1.8f,2.5f);
            flakes.push_back({x,y,0,FallSpeed(r,rng),r,rng.range(0,6.28f),rng.range(0.7f,1.3f),0});
            ++weatherCount;
        }
    }
    if(!primed) {
        primed=true;
        if(sink) {} else
        if(snowing) for(const auto& mon:monitors) {
            const int count=int(m.rate*float(mon.bounds.right-mon.bounds.left)/1000*7);
            for(int k=0;k<count && weatherCount<WeatherCap(mode) && flakes.size()<kMaxFlakes;++k) {
                float r=rng.range(0.65f,1.5f);
                flakes.push_back({rng.range(float(mon.bounds.left),float(mon.bounds.right)),
                    rng.range(float(mon.bounds.top),mon.floor),0,FallSpeed(r,rng),r,rng.range(0,6.28f),1,0});
                ++weatherCount;
            }
        }
    }

    for (size_t k = 0; k < flakes.size();) {
        Flake& f = flakes[k];
        const float y0 = f.y;
        const int oldMon=monitorAt(f.x,f.y);
        if (f.kind == 0) {
            if(cValid) {
                const float dpi=dpiAt(f.x,f.y),radius=38*dpi;
                // Closest approach in relative motion catches sweeps even if both endpoints miss.
                const float ax=f.x-sweepX,ay=f.y-sweepY;
                const float bx=f.x+(wnd*f.drift+f.vx)*dt-cx;
                const float by=f.y+(f.vy+f.kickY)*dt-cy;
                const float dx=bx-ax,dy=by-ay,len2=dx*dx+dy*dy;
                const float t=len2>0.0001f?std::clamp(-(ax*dx+ay*dy)/len2,0.0f,1.0f):0;
                float nx=ax+dx*t,ny=ay+dy*t;
                const float dist=std::hypot(nx,ny);
                if(dist<radius) {
                    // Bias the exact centre to a side so flakes cannot fall straight through it.
                    if(dist>0.1f) {nx/=dist;ny/=dist;}
                    else {nx=std::sin(f.phase)>=0?1.0f:-1.0f;ny=0;}
                    const float weight=1-dist/radius;
                    const float wake=std::min(cursorSpeed*0.28f,650*dpi);
                    const float ux=cursorSpeed>0?cursorVX/cursorSpeed:0;
                    const float uy=cursorSpeed>0?cursorVY/cursorSpeed:0;
                    const float response=std::min(1.0f,dt*(5+cursorSpeed/(90*dpi)))*weight;
                    // Air pushed ahead/aside leaves a wake along the cursor's travel direction.
                    const float side=(nx<0?-1.0f:1.0f)*90*dpi*weight;
                    f.vx+=(side+nx*wake*0.6f+ux*wake-f.vx)*response;
                    f.kickY+=(ny*wake*0.6f+uy*wake-55*dpi*weight-f.kickY)*response;
                    if(cursorSpeed>120*dpi) ++audit.flakeSweeps;
                }
            }
            f.x += (wnd * f.drift + std::sin(time * 1.6f + f.phase) * 11.0f) * dt;
            f.x+=f.vx*dt; f.vx*=std::max(0.0f,1-3*dt);
            f.y += (f.vy+f.kickY) * dt;
            f.kickY*=std::max(0.0f,1-2.5f*dt);
        } else {
            f.vy += kGravity * dt;
            f.vx += (wnd * 0.3f - f.vx) * std::min(1.0f, dt * 0.8f);
            f.x += f.vx * dt;
            f.y += f.vy * dt;
        }
        const int newMon=monitorAt(f.x,f.y);
        if(oldMon>=0 && newMon>=0 && oldMon!=newMon) ++audit.flakeCrossings;
        bool gone = f.y > float(h) + 20 || f.x < -150 || f.x > float(w)+150;
        if(f.kind==0 && focus && f.x>=focusRect.left && f.x<focusRect.right && f.y>=focusRect.top && f.y<focusRect.bottom) gone=true;
        if (!gone && f.vy+f.kickY > 0) {
            for (Ledge& l : ledges) {
                if (f.x < l.left || f.x >= l.right()) continue;
                const int i = int((f.x - l.left) / COL);
                if (!l.vis[i]) continue;
                const float s = l.top - l.h[i];
                if (y0 <= s + 1 && f.y >= s) {
                    const float mass=f.mass>0?f.mass/COL:(f.kind==0?kWeatherDeposit*f.r:f.r*1.1f);
                    // Detached clumps spread over their footprint rather than disappearing into one capped cell.
                    if(f.mass>0) {
                        int count=0;
                        for(int j=std::max(0,i-3);j<=std::min(int(l.h.size())-1,i+3);++j) ++count;
                        for(int j=std::max(0,i-3);j<=std::min(int(l.h.size())-1,i+3);++j) deposit(l,j,mass/float(count));
                    } else deposit(l,i,mass);
                    gone = true;
                    break;
                }
            }
        }
        if(!gone) {
            const int mi=monitorAt(f.x,std::min(f.y,y0));
            if(mi>=0 && f.y>=monitors[size_t(mi)].floor) {
                for(Ledge& l:ledges) {
                    if(!l.floor || f.x<l.left || f.x>=l.right()) continue;
                    const int i=std::clamp(int((f.x-l.left)/COL),0,int(l.h.size())-1);
                    deposit(l,i,f.mass>0?f.mass/COL:(f.kind==0?kWeatherDeposit*f.r:f.r*1.1f));
                    break;
                }
                gone=true;
            }
        }
        if (gone) {
            flakes[k] = flakes.back();
            flakes.pop_back();
        } else {
            ++k;
        }
    }

    physicsT+=dt;
    if(physicsT>=0.1f && sink) physicsT=0;      // the snow core compacts and slides its own snow
    if(physicsT>=0.1f) {
        for(Ledge& l:ledges) {
            l.age+=physicsT;
            for(size_t i=0;i<l.h.size();++i) {
                const float compact=std::min(1.0f,l.hard[i]+physicsT/180);
                l.h[i]*=1-(compact-l.hard[i])*0.12f;
                l.hard[i]=compact;
            }
            relax(l);
        }
        physicsT=0;
    }
    villageStep(dt);
    cursorPeople(dt);
    visitors_(dt);
    crossings_(dt);
    stepBalls(dt);
    extras(dt);
}
