// Visitors: little people in parkas who turn up now and then, wander along the snow, roll snowballs into
// snowmen and pelt each other, then go home. A window shaken hard or closed under them sends them tumbling.

#include "sim.h"
#include "collision.h"

#include <algorithm>
#include <cmath>

namespace {
constexpr float kWalk = 20.0f;      // points per second
constexpr float kClimb = 18.0f;
constexpr float kFall = 900.0f;     // gravity for a falling person, points per second squared
constexpr float kBallG = 900.0f;    // snowball gravity, points/s^2 (times the monitor's DPI scale)
constexpr int kMaxPeople = 24;
constexpr size_t kMaxSnowmen = 6;
}

Person* Sim::person(int id) {
    for (Person& p : people) if (p.id == id && !p.gone) return &p;
    return nullptr;
}

Snowman* Sim::snowmanById(int id) {
    for (Snowman& s : snowmen) if (s.id == id) return &s;
    return nullptr;
}

bool Sim::hiddenAt(float x, float y, int z) const {
    for (const Occ& o : occ) {
        if (o.z >= z) break;
        if (x >= o.r.left && x < o.r.right && y >= o.r.top && y < o.r.bottom) return true;
    }
    return false;
}

// The stretch of visible snow around lx, as [a, b] along the ledge. False if lx itself is out of view.
bool Sim::runAt(const Ledge& l, float lx, float& a, float& b) const {
    const int n = int(l.vis.size());
    int i = int(lx / COL);
    if (i < 0 || i >= n || !l.vis[size_t(i)]) return false;
    int i0 = i, i1 = i;
    while (i0 > 0 && l.vis[size_t(i0 - 1)]) --i0;
    while (i1 + 1 < n && l.vis[size_t(i1 + 1)]) ++i1;
    a = float(i0) * COL;
    b = float(i1 + 1) * COL;
    return true;
}

void Sim::crumbleSnowman(const Snowman& s) {
    float cy = s.y;
    for (int k = 0; k < s.parts; ++k) {
        const float r = s.r[k];
        cy -= r * (k == 0 ? 0.92f : 0.85f);
        const int n = std::clamp(int(r / scale), 2, 7);
        for (int j = 0; j < n; ++j)
            chunk(s.x + rng.range(-r, r), cy + rng.range(-r, r) * 0.6f, rng.range(-70, 70), rng.range(-180, -40),
                  std::clamp(r * 0.35f, 1.5f, 4.0f));
        cy -= r * 0.85f;
    }
}

void Sim::dropOff(Person& p, float vx, float vy) {
    p.mode = Person::Mode::Fall;
    p.vx = vx;
    p.vy = vy;
    p.job = Person::Job::Wander;
    p.foe = -1;
    p.snowman = -1;
    p.stage = 0;
    if (p.ballR > 2.5f * scale) chunk(p.x, p.y - p.ballR, vx, vy, std::min(p.ballR, 4.0f));
    p.ballR = 0;
}

void Sim::spawnVisitor() {
    struct Cand { size_t ledge; float a, b, weight; };
    std::vector<Cand> cands;
    float total = 0;
    const float minRun = 80.0f * scale;
    for (size_t li = 0; li < ledges.size(); ++li) {
        const Ledge& l = ledges[li];
        // Visitors only walk in from the side of a screen, along the floor;
        // they reach window tops later by climbing, never by appearing there.
        if (!l.floor) continue;
        const int n = int(l.vis.size());
        for (int i = 0; i < n;) {
            if (!l.vis[size_t(i)]) { ++i; continue; }
            int j = i;
            while (j < n && l.vis[size_t(j)]) ++j;
            const float a = float(i) * COL, b = float(j) * COL;
            const bool touchesEnd = i == 0 || j == n;
            if (b - a >= minRun && touchesEnd) {
                const float wgt = (b - a) * (l.floor ? 2.0f : 1.0f);
                cands.push_back({ li, a, b, wgt });
                total += wgt;
            }
            i = j;
        }
    }
    if (cands.empty()) return;
    float pick = rng.range(0, total);
    const Cand* c = &cands.back();
    for (const Cand& k : cands) {
        if (pick < k.weight) { c = &k; break; }
        pick -= k.weight;
    }
    const Ledge& l = ledges[c->ledge];
    const float width = l.right() - l.left;
    const float s = scale*dpiAt(l.left+(c->a+c->b)*0.5f,l.top-2);

    Person p;
    p.id = nextId++;
    p.child=(p.id%5==0); p.size=Person::DRAWING_SCALE*(p.child?0.85f:1.0f);
    p.key = l.key;
    p.coat = int(rng.next() * 6) % 6;
    p.visit = rng.range(90, 180);
    p.phase = rng.range(0, 6.28f);
    const bool leftOpen = c->a <= 0.5f, rightOpen = c->b >= width - 0.5f;
    const bool fromLeft = leftOpen && rightOpen ? rng.next() < 0.5f : leftOpen;
    p.dir = fromLeft ? 1 : -1;
    const float inset = rng.range(25, 70) * s;
    p.target = std::clamp(fromLeft ? c->a + inset : c->b - inset, c->a + 4 * s, c->b - 4 * s);
    const bool atEnd = fromLeft ? c->a <= 0.5f : c->b >= width - 0.5f;
    if (!l.floor && atEnd) {
        // Up the side of the window.
        p.mode = Person::Mode::Climb;
        p.lx = fromLeft ? 0 : width;
        p.x = fromLeft ? l.left - 3 * s : l.right() + 3 * s;
        p.y = l.top + 45 * s;
        p.climbBottom = p.y;
        p.taskPhase=0;p.cargo=5;
        p.x-=float(p.dir)*18*s;
    } else {
        // In from behind whatever hides the rest of the ledge, or from off the screen.
        p.mode = Person::Mode::Walk;
        p.lx = fromLeft ? -12 * s : width + 12 * s;   // just off the screen's edge
        p.x = l.left + p.lx;
        p.y = surface(l, p.lx);
    }
    p.job = Person::Job::Arrive;
    people.push_back(p);
}

void Sim::think(Person& p) {
    const Ledge* l = ledge(p.key);
    if (!l) return;
    float a, b;
    if (!runAt(*l, p.lx, a, b) || p.visit <= 0) {
        p.job = Person::Job::Leave;
        return;
    }
    const float s = p.size*sceneScaleAt(p.x,p.y);
    // Now and then a ride up a lift that stands on this floor.
    if (l->floor && !p.traveler && rng.next() < 0.12f) {
        for (const Lift& f : lifts)
            if (f.build >= 1 && f.ground == p.key) { p.job = Person::Job::Lift; p.liftId = f.id; p.taskPhase = 0; return; }
    }
    const float r = rng.next();
    bool building = false;
    for (const Person& q : people)
        if (q.id != p.id && q.key == p.key && (q.job == Person::Job::Roll || q.job == Person::Job::Carry || q.job == Person::Job::Decorate))
            building = true;
    if (r < 0.45f && !building && b - a > 100 * s) {
        p.job = Person::Job::Roll;
        p.stage = 0;
        p.ballR = 2 * s;
        p.rolled = 0;
        p.snowman = -1;
        return;
    }
    if (r < 0.75f) {
        // Same ledge first; otherwise someone up on a window or down below, lobbed at from afar.
        Person* q2 = nullptr;
        for (int pass = 0; pass < 2 && !q2; ++pass)
        for (Person& q : people) {
            if (q.id == p.id || q.gone || q.mode != Person::Mode::Walk || q.crossing >= 0 || (pass == 1 && q.site >= 0)) continue;
            if (q.job != Person::Job::Idle && q.job != Person::Job::Wander) continue;
            if (pass == 0 && q.key != p.key) continue;
            if (pass == 1 && (q.key == p.key || monitorAt(q.x, q.y) != monitorAt(p.x, p.y) ||
                              std::fabs(q.x - p.x) > 700 * s || std::fabs(q.y - p.y) < 40 * s || rng.next() < 0.5f)) continue;
            q2 = &q;
            break;
        }
        if (Person* qp = q2) {
            Person& q = *qp;
            p.job = q.job = Person::Job::Fight;
            p.foe = q.id;
            q.foe = p.id;
            p.jobT = q.jobT = rng.range(10, 18);
            p.throwCd = rng.range(0.3f, 1.0f);
            q.throwCd = rng.range(0.9f, 1.7f);
            return;
        }
    }
    p.job = Person::Job::Wander;
    p.target = rng.range(a + 6 * s, std::max(a + 6 * s, b - 6 * s));
}

void Sim::stepPerson(Person& p, float dt) {
    const float s = p.size*sceneScaleAt(p.x,p.y);
    p.throwT = std::max(0.0f, p.throwT - dt);
    p.drink=std::max(0.0f,p.drink-dt);
    p.wave=std::max(0.0f,p.wave-dt);
    if(p.held) { p.phase+=dt*12; p.angle=std::sin(time*9)*0.25f; return; }
    const int mon=monitorAt(p.x,p.y);
    if(mon>=0 && p.monitor>=0 && mon!=p.monitor) ++audit.crossings;
    if(mon>=0) p.monitor=mon;


    if (p.mode == Person::Mode::Fall) {
        p.vy += kFall * s * dt;
        p.x += p.vx * dt;
        const float y0 = p.y;
        p.y += p.vy * dt;
        p.angle += dt * 5 * (p.vx >= 0 ? 1.0f : -1.0f);
        if (p.vy > 0) {
            for (const Ledge& l : ledges) {
                if (p.x < l.left || p.x >= l.right() || !visibleAt(l, p.x)) continue;
                const float sy = surface(l, p.x - l.left);
                if (y0 <= sy + 1 && p.y >= sy) {
                    p.key = l.key;
                    p.lx = p.x - l.left;
                    p.y = sy;
                    p.mode = Person::Mode::Down;
                    p.downT = 1.4f;
                    p.downSide = p.vx >= 0 ? 1.0f : -1.0f;
                    p.angle = 0;
                    p.job = Person::Job::Wander;
                    p.target = p.lx;
                    chunk(p.x, sy - 2, -40, -120, 2.0f);
                    chunk(p.x, sy - 2, 40, -120, 2.0f);
                    break;
                }
            }
        }
        if (p.y > float(h) + 60 * s) p.gone = true;
        return;
    }

    const Ledge* l = ledge(p.key);
    if (!l) { dropOff(p, 0, 0); return; }
    const float width = l->right() - l->left;

    if (p.mode == Person::Mode::Climb) {
        p.phase += dt * 7;
        if(!p.leaving && p.taskPhase==0) {
            const float edge=p.dir>0?l->left-3*s:l->right()+3*s;
            p.x+=float(p.dir)*kWalk*s*dt;
            if(std::fabs(p.x-edge)<2*s) {p.x=edge;p.taskPhase=1;p.cargo=0;}
            return;
        }
        p.x = p.dir > 0 ? l->left - 3 * s : l->right() + 3 * s;
        // A lift on this side of the window: ride its cabin instead of climbing a ladder.
        const Lift* lift = l->floor ? nullptr : liftFor(l->key, p.dir > 0 ? -1 : 1);
        p.riding = lift != nullptr;
        if (lift) p.x = liftX(*lift);
        if (!p.leaving) {
            p.climbBottom = std::max(p.climbBottom, l->top);
            // A rope crew climbs the full height of a window, briskly.
            const bool tall = p.crossing >= 0 || p.climbBottom - l->top > 150 * s;
            p.y -= kClimb * s * dt * (p.riding ? 7.0f : tall ? 4.0f : 1.0f);
            if (p.y <= l->top) {
                p.mode = Person::Mode::Walk;
                p.riding = false;
                p.lx = p.dir > 0 ? 2 * s : width - 2 * s;
                if (l->floor) {                   // up a screen edge: carry on the way they were going
                    p.target = std::clamp(p.lx + float(p.dir) * 150 * s, 5.0f, width - 5.0f);
                    if (p.traveler) p.job = Person::Job::Traverse;
                }
            }
        } else {
            // Down the ladder to whatever is below: the floor, or a lower window. Nothing there: they let go.
            float below = 1e9f;
            const Ledge* under = nullptr;
            for (const Ledge& o : ledges) {
                if (&o == l || p.x < o.left || p.x >= o.right() || !visibleAt(o, p.x)) continue;
                const float sy = surface(o, p.x - o.left);
                if (sy > l->top + 4 * s && sy < below) { below = sy; under = &o; }
            }
            if (!under) { dropOff(p, 0, 0); return; }
            p.climbBottom = below;
            p.y += kClimb * s * dt * (p.riding ? 7.0f : below - l->top > 150 * s ? 4.0f : 1.0f);
            if (p.y >= below) {
                p.riding = false;
                p.key = under->key;
                p.lx = p.x - under->left;
                p.y = below;
                p.mode = Person::Mode::Walk;
                p.leaving = false;
                p.taskPhase = 0;
                p.job = Person::Job::Leave;        // still on the way out
            }
        }
        return;
    }

    if (p.mode == Person::Mode::Down) {
        p.downT -= dt;
        const float goal = p.downT > 0.35f ? p.downSide * 1.45f : 0.0f;
        p.angle += (goal - p.angle) * std::min(1.0f, dt * 12);
        p.x = l->left + p.lx;
        p.y = surface(*l, p.lx);
        if (p.downT <= 0) { p.mode = Person::Mode::Walk; p.angle = 0; }
        return;
    }

    if (p.crossing >= 0 && crossingPerson(p, dt)) return;
    if (p.liftId >= 0 && liftPerson(p, dt)) { stamp(p, dt); return; }

    if((p.gun || p.berserk>0) && armedPerson(p, dt)) { stamp(p, dt); return; }

    if(p.cursorAim) {
        if(p.throwT>0) {p.y=surface(*l,p.lx);return;}
        p.cursorAim=false;
    }
    if(p.site>=0 && villagePerson(p,dt)) { stamp(p,dt); return; }
    p.visit -= dt;
    auto walkTo = [&](float tgt, float mul) {
        const float d = tgt - p.lx;
        if (std::fabs(d) < 1.5f * s) return true;
        p.dir = d > 0 ? 1 : -1;
        const float step = std::min(std::fabs(d), kWalk * s * mul * dt);
        p.lx += float(p.dir) * step;
        p.phase += step / (2.8f * s);
        return false;
    };
    auto giveUp = [&] {
        p.ballR = 0;
        p.snowman = -1;
        p.stage = 0;
        p.job = Person::Job::Idle;
        p.jobT = rng.range(1, 2);
    };

    switch (p.job) {
    case Person::Job::Arrive:
    case Person::Job::Wander:
        if (walkTo(p.target, 1)) { p.job = Person::Job::Idle; p.jobT = rng.range(1, 4); }
        break;
    case Person::Job::Idle:
    case Person::Job::Admire:
        p.jobT -= dt;
        if (p.jobT <= 0) think(p);
        break;
    case Person::Job::Roll: {
        Snowman* sm = p.stage > 0 ? snowmanById(p.snowman) : nullptr;
        if (p.stage > 0 && !sm) { giveUp(); break; }
        float a, b;
        if (!runAt(*l, p.lx, a, b)) { giveUp(); break; }
        auto blocked = [&](int dir) {
            const float ahead = p.lx + float(dir) * (2 * p.ballR + 4 * s);
            return ahead < a + 2 * s || ahead > b - 2 * s || (sm && std::fabs(ahead - sm->lx) < sm->r[0] + p.ballR + 3 * s);
        };
        if (blocked(p.dir)) {
            // Boxed in on both sides (a window's edge, the snowman): stop rolling rather than turn on the spot.
            if (blocked(-p.dir)) { giveUp(); break; }
            p.dir = -p.dir;
        }
        const float step = 12 * s * dt;
        p.lx += float(p.dir) * step;
        p.phase += step / (2.8f * s);
        p.rolled += step;
        p.ballLx = p.lx + float(p.dir) * (p.ballR + 3 * s);
        // The ball picks up the snow it rolls over.
        Ledge* lm = ledgeMut(p.key);
        const int n = int(lm->h.size());
        const int i0 = std::max(0, int((p.ballLx - p.ballR * 0.6f) / COL)), i1 = std::min(n - 1, int((p.ballLx + p.ballR * 0.6f) / COL));
        float took = 0;
        for (int i = i0; i <= i1; ++i) {
            const float t = takeSnow(*lm, i, (demo?32.0f:9.0f) * dt);
            took += t;
        }
        p.ballR = std::sqrt(p.ballR * p.ballR + took * COL * 0.5f);
        const float goal[3] = { 7.5f * s, 5.5f * s, 3.9f * s };
        if (p.ballR >= goal[p.stage] || p.rolled > 700 * s) {
            if (p.ballR < goal[p.stage] * 0.55f) { giveUp(); break; }
            if (p.stage == 0) {
                if (snowmen.size() >= kMaxSnowmen) {
                    crumbleSnowman(snowmen.front());
                    snowmen.erase(snowmen.begin());
                }
                Snowman nsm;
                nsm.id = nextId++;
                nsm.key = p.key;
                nsm.lx = p.ballLx;
                nsm.r[0] = p.ballR;
                nsm.parts = 1;
                nsm.hat = int(rng.next() * 3) % 3;
                nsm.x = l->left + nsm.lx;
                nsm.y = surface(*l, nsm.lx);
                snowmen.push_back(nsm);
                p.snowman = nsm.id;
                p.stage = 1;
                p.ballR = 2 * s;
                p.rolled = 0;
                p.dir = -p.dir;
                p.lx += float(p.dir) * 4 * s;
            } else {
                p.job = Person::Job::Carry;
            }
        }
        break;
    }
    case Person::Job::Carry: {
        Snowman* sm = snowmanById(p.snowman);
        if (!sm) { giveUp(); break; }
        const float side = p.lx < sm->lx ? -1.0f : 1.0f;
        const float spot = sm->lx + side * (sm->r[0] + 4 * s);
        if (walkTo(spot, 0.8f)) {
            p.dir = side > 0 ? -1 : 1;
            sm->r[p.stage] = std::min(p.ballR, sm->r[p.stage - 1] * 0.85f);
            sm->parts = p.stage + 1;
            p.ballR = 0;
            if (p.stage == 2) {
                p.job = Person::Job::Decorate;
                p.jobT = 2.5f;
            } else {
                p.stage = 2;
                p.ballR = 2 * s;
                p.rolled = 0;
                p.job = Person::Job::Roll;
                p.dir = side > 0 ? 1 : -1;
            }
        }
        break;
    }
    case Person::Job::Decorate:
        p.jobT -= dt;
        if (p.jobT <= 0) {
            if (Snowman* sm = snowmanById(p.snowman)) sm->done = true;
            p.snowman = -1;
            p.stage = 0;
            p.job = Person::Job::Admire;
            p.jobT = 3;
        }
        break;
    case Person::Job::Fight: {
        Person* f = person(p.foe);
        p.jobT -= dt;
        if (!f || monitorAt(f->x, f->y) != monitorAt(p.x, p.y) || f->mode == Person::Mode::Fall || f->job != Person::Job::Fight || p.jobT <= 0) {
            p.foe = -1;
            p.job = Person::Job::Idle;
            p.jobT = rng.range(1, 3);
            break;
        }
        const float d = f->x - p.x;
        const int face = d > 0 ? 1 : -1;
        float a, b;
        // Fight spacing (u = 2 points): closer than 28u step back to 45-70u, further than 125u come to 60-110u.
        const float u = 2 * dpiAt(p.x, p.y);
        bool moving = false;
        if (runAt(*l, p.lx, a, b)) {
            const float k = float((p.id * 37) % 100) / 100.0f;      // where in those ranges this one stands
            // While walking they face where they go; standing, they face the other one.
            if (std::fabs(d) > 125 * u) moving = !walkTo(std::clamp(p.lx + d - float(face) * (60 + 50 * k) * u, a + 4 * s, b - 4 * s), 1);
            else if (std::fabs(d) < 28 * u) moving = !walkTo(std::clamp(p.lx - float(face) * (45 + 25 * k) * u, a + 4 * s, b - 4 * s), 1);
        }
        if (!moving) p.dir = face;
        p.throwCd -= dt;
        if (p.throwCd <= 0 && !moving && f->mode == Person::Mode::Walk && p.gun) {
            p.throwCd = rng.range(0.6f, 1.1f);           // a blaster: quick little shots
            shoot(p, f->x, f->y - 9 * u);
        } else if (p.throwCd <= 0 && !moving && f->mode == Person::Mode::Walk) {
            p.throwCd = rng.range(1.2f, 2.6f);
            p.throwT = 0.35f;
            const float hx = p.x + float(p.dir) * 3 * u, hy = p.y - 14 * u;
            float vx, vy;
            aimShot(hx, hy, f->x, f->y - 9 * u, u * 0.5f, vx, vy);
            float mass=digAt(p.key,p.lx,4*s,1.2f);
            balls.push_back({ hx, hy, vx, vy, 1.8f * p.size, p.id,mass });
        }
        break;
    }
    case Person::Job::Leave: {
        float a, b;
        if (!runAt(*l, std::clamp(p.lx, 0.0f, width - 0.01f), a, b)) {
            // Already out of view: keep walking the way they face until well clear, then go.
            p.lx += float(p.dir) * kWalk * s * dt;
            if (p.lx < -20 * s || p.lx > width + 20 * s || !visibleAt(*l, l->left + p.lx)) p.gone = true;
            break;
        }
        bool toLeft = p.lx - a < b - p.lx;
        // A floor end that joins another monitor is no way out (they would only cross over and come back):
        // leave by an outer edge.
        if (l->floor) {
            const bool leftOpen = !joinsFloor(*l, -1), rightOpen = !joinsFloor(*l, 1);
            if (toLeft && !leftOpen && rightOpen) toLeft = false;
            else if (!toLeft && !rightOpen && leftOpen) toLeft = true;
        }
        const bool ledgeEnd = toLeft ? a <= 0.5f : b >= width - 0.5f;
        if (!l->floor && ledgeEnd) {
            if (walkTo(toLeft ? 2 * s : width - 2 * s, 1)) {
                p.mode = Person::Mode::Climb;
                p.leaving = true;
                p.dir = toLeft ? 1 : -1;
                p.y = l->top;
            }
        } else if (walkTo(toLeft ? a - 12 * s : b + 12 * s, 1)) {
            p.gone = true;
        }
        break;
    }
    }

    if (p.mode == Person::Mode::Walk) {
        if((p.lx<0 || p.lx>=width) && transfer(p,*l)) return;
        p.x = l->left + p.lx;
        p.y = surface(*l, std::clamp(p.lx, 0.0f, width - 0.01f));
    }
    stamp(p,dt);
}

void Sim::aimShot(float hx, float hy, float tx, float ty, float d, float& vx, float& vy) {
    const float u = 2 * d, g = kBallG * d;
    const float dist = std::hypot(tx - hx, ty - hy);
    const float dx = tx + rng.range(-1, 1) * (4 * u + dist * 0.07f) - hx;
    const float dy = ty + rng.range(-1, 1) * (2 * u + dist * 0.04f) - hy;
    float T = std::max(0.42f, std::fabs(dx) / ((75 * u + 110) * d));
    if (dy < 0) T = std::max(T, std::sqrt(2 * -dy / g) * 0.95f);     // upwards: a lob
    T = std::min(T, 1.7f);
    vx = dx / T;
    vy = dy / T - g * T / 2;
}

// A snowball blaster's shot: small, fast and nearly straight.
void Sim::shoot(Person& p, float tx, float ty) {
    const float d = dpiAt(p.x, p.y), u = 2 * d, g = kBallG * d;
    p.dir = tx > p.x ? 1 : -1;
    const float hx = p.x + float(p.dir) * 6 * u, hy = p.y - 9 * u;
    const float dist = std::hypot(tx - hx, ty - hy);
    const float T = std::max(0.1f, dist / (900 * d));
    const float miss = rng.range(-1, 1) * dist * 0.03f;
    Snowball b{ hx, hy, (tx - hx) / T, (ty + miss - hy) / T - g * T / 2, 0.8f, p.id, 0 };
    b.pellet = true;
    balls.push_back(b);
    p.throwT = 0.2f;
    thud = std::max(thud, 0.15f);
}

// Someone with a blaster sometimes loses it: for a while they shoot everyone in reach, and the cursor.
// Then they drop the thing. Returns true while it lasts (it takes the person over).
bool Sim::armedPerson(Person& p, float dt) {
    if (p.mode != Person::Mode::Walk || p.crossing >= 0 || p.liftId >= 0) return false;
    if (p.berserk <= 0) {
        if (!p.gun || rng.next() >= dt / (demo ? 25.0f : 300.0f)) return false;
        p.berserk = demo ? 8.0f : 12.0f;
    }
    const Ledge* l = ledge(p.key);
    if (!l) return false;
    const float width = l->right() - l->left;
    p.berserk -= dt;
    p.shootCd -= dt;
    const float d = dpiAt(p.x, p.y), u = 2 * d;
    const int mon = monitorAt(p.x, p.y);
    if (p.shootCd <= 0) {
        p.shootCd = 0.35f;
        const Person* t = nullptr;
        float bd = 700 * d;
        for (const Person& q : people) {
            if (q.id == p.id || q.gone || q.inside || q.held || q.mode != Person::Mode::Walk || monitorAt(q.x, q.y) != mon) continue;
            const float dd = std::hypot(q.x - p.x, q.y - p.y);
            if (dd < bd) { bd = dd; t = &q; }
        }
        if (t) shoot(p, t->x, t->y - 9 * u);
        else if (cValid && monitorAt(cx, cy) == mon) shoot(p, cx, cy);
    }
    if (p.berserk <= 0) {
        p.berserk = 0;
        p.gun = false;                                  // drops the blaster, done with it
        if (p.site < 0) { p.job = Person::Job::Idle; p.jobT = 2; }
    }
    p.x = l->left + p.lx;
    p.y = surface(*l, std::clamp(p.lx, 0.0f, width - 0.01f));
    return true;
}

void Sim::stepBalls(float dt) {
    const float s = 0.60f;
    for (size_t k = 0; k < balls.size();) {
        Snowball& b = balls[k];
        const float x0=b.x,y0=b.y;
        const float bs=sceneScaleAt(b.x,b.y);
        const int mon=monitorAt(b.x,b.y);
        if(mon>=0 && b.monitor>=0 && mon!=b.monitor) ++audit.ballCrossings;
        if(mon>=0) b.monitor=mon;
        // Exact constant-gravity step matches the visitors' aiming formula.
        b.x += b.vx*dt;
        const float g = kBallG * dpiAt(b.x, b.y);
        b.y += b.vy*dt+0.5f*g*dt*dt;
        b.vy += g*dt;
        bool gone = b.y > float(h) + 20 || b.x < -50 || b.x > float(w) + 50;
        if(cValid && b.from>=0 && !b.cursorDeflected) {
            float t=0;
            // Relative motion tests the entire ball/cursor sweep, even if both endpoints miss.
            const float cd=dpiAt(cx,cy),br=b.r*bs;
            const CursorShape cs;
            if(SegmentBoxEnter(x0-sweepX,y0-sweepY,b.x-cx,b.y-cy,
                               cs.left*cd-br,cs.top*cd-br,cs.right*cd+br,cs.bottom*cd+br,t)) {
                b.x=x0+(b.x-x0)*t;b.y=y0+(b.y-y0)*t;
                const float mass=b.mass>0?b.mass:3.14159f*b.r*bs*b.r*bs;
                if(snowballsBurstOnCursor) {
                    for(int j=0;j<7;++j) {
                        const float angle=float(j)*6.2831853f/7;
                        chunk(b.x,b.y,std::cos(angle)*rng.range(35,85)*bs+b.vx*0.08f,
                            std::sin(angle)*rng.range(30,65)*bs-45*bs,SCENE_SCALE*rng.range(0.65f,1.15f),mass/7);
                    }
                    gone=true;
                } else {
                    // Lose the throw's energy, then fall whole. Ignore later cursor/people/wall
                    // contacts so an overlapping cursor cannot repeatedly stop or burst the ball.
                    b.vx=std::clamp(b.vx*0.08f,-35*bs,35*bs);
                    b.vy=std::clamp(b.vy*0.08f,0.0f,35*bs);
                    b.mass=mass;
                    b.cursorDeflected=true;
                    gone=false; // the contact point is still inside, even if the full step left the screen
                    ++audit.cursorDeflections;
                }
                ++audit.cursorHits;thud=0.4f;
            }
        }
        for(const Village& v:villages) {
            if(gone || b.cursorDeflected) break;
            const Ledge* l=ledge(v.key);if(!l) continue;
            for(int team=0;team<2 && !gone;++team) {
                if(v.walls[team]<=0) continue;
                const float x=l->left+v.center-(team?315.0f:225.0f)*v.dpi;
                const float y=surface(*l,x-l->left);
                if(std::fabs(b.x-x)<9*v.dpi && b.y>=y-5*v.walls[team]*v.dpi && y0<=y && b.y<=y+4) {
                    for(int j=0;j<3;++j) chunk(b.x,b.y,rng.range(-35,35),rng.range(-80,-30),1.2f,b.mass/3);
                    gone=true;thud=0.35f;
                }
            }
        }
        for (Person& q : people) {
            if (gone || b.cursorDeflected) break;
            if (q.id == b.from || q.gone || q.mode != Person::Mode::Walk) continue;
            if (!q.inside && !q.held && std::fabs(q.x - b.x) < 5*q.size*sceneScaleAt(q.x,q.y)+b.r*bs && b.y > q.y - 27*q.size*sceneScaleAt(q.x,q.y) && b.y < q.y) {
                ++audit.hits; thud=1;
                q.mode = Person::Mode::Down;
                q.downT = b.pellet ? 3.5f : 1.1f;        // a blaster's shot keeps them down longer
                q.downSide = b.vx >= 0 ? 1.0f : -1.0f;
                for (int j = 0; j < 4; ++j) chunk(b.x, b.y, b.vx * 0.2f + rng.range(-60, 60), rng.range(-160, -40), 1.6f,b.mass/4);
                gone = true;
            }
        }
        if (!gone && b.vy > 0) {
            for (Ledge& l : ledges) {
                if (b.x < l.left || b.x >= l.right() || !visibleAt(l, b.x)) continue;
                const int i = int((b.x - l.left) / COL);
                const float sy = l.top - l.h[size_t(i)];
                if (y0 <= sy + 1 && b.y >= sy) {
                    if(b.pellet) {gone=true;break;}
                    if(b.mass>0) addSnow(l,i,b.mass/COL);
                    else deposit(l, i, 1.5f * bs);
                    thud=1;
                    gone = true;
                    break;
                }
            }
        }
        if (gone) {
            balls[k] = balls.back();
            balls.pop_back();
        } else {
            ++k;
        }
    }
}

void Sim::visitors_(float dt) {
    if (visitors) {
        visitT -= dt;
        if (visitT <= 0) {
            visitT = demo ? rng.range(3, 6) : rng.range(25, 60);
            if (int(people.size()) < (demo?30:kMaxPeople)) spawnVisitor();
        }
    } else {
        // Visitors switched off: everyone heads home.
        for (Person& p : people) {
            p.site=-1; p.inside=false; p.traveler=false;
            p.visit = 0;
            if (p.mode == Person::Mode::Walk && p.job != Person::Job::Leave) {
                p.job = Person::Job::Leave;
                p.foe = -1;
                p.ballR = 0;
            }
        }
    }
    for (Person& p : people) stepPerson(p, dt);
    people.erase(std::remove_if(people.begin(), people.end(), [](const Person& p) { return p.gone; }), people.end());
    for (Snowman& sm : snowmen) {
        if (const Ledge* l = ledge(sm.key)) {
            sm.x = l->left + sm.lx;
            sm.y = surface(*l, sm.lx);
        }
    }
}
