// Rope lines and cable cars between windows, built by the visitors themselves.
//
// The village learns over time (Sim::tech):
//   1 - by hand: one visitor climbs a ladder onto each window; one swings a rope across, the other tries to catch it.
//       It can take a few tries. A caught rope is pulled tight and becomes a cable car.
//   2 - catapults: for wide gaps, and from one monitor to the other, a little catapult is built on the window and
//       shoots the rope's end across; the visitor on the far window has to catch it.

#include "sim.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace {
char g_why[256] = "";
constexpr float kRopeG = 900;        // gravity on a thrown rope end, pixels/s^2 at 100%
constexpr float kHandRise = 20;      // the hand, above the feet, points
}

bool Sim::crossEnds(const Crossing& c, float& ax, float& ay, float& bx, float& by) const {
    const Ledge* A = ledge(c.a);
    const Ledge* B = ledge(c.b);
    if (!A || !B || A->h.empty() || B->h.empty()) return false;
    const float da = dpiAt(A->right(), A->top), db = dpiAt(B->left, B->top);
    const float wa = A->right() - A->left;
    ax = A->right() - 5 * da;
    ay = surface(*A, std::max(0.0f, wa - 5 * da)) - kHandRise * da;
    bx = B->left + 5 * db;
    by = surface(*B, 5 * db) - kHandRise * db;
    return true;
}

static const Crossing* FindCrossing(const std::vector<Crossing>& v, int index) {
    return index >= 0 && index < int(v.size()) ? &v[size_t(index)] : nullptr;
}

void Sim::crossings_(float dt) {
    techT += dt;
    tech = techT > (demo ? 80.0f : 900.0f) ? 3 : techT > (demo ? 40.0f : 360.0f) ? 2 : (techT > (demo ? 6.0f : 60.0f) ? 1 : 0);
    lifts_(dt);

    auto release = [&](int pid) {
        for (Person& p : people) if (p.id == pid) {
            p.crossing = -1; p.crossRole = p.crossPhase = 0; p.taskPhase = 0;
            if (p.job == Person::Job::Cross) { p.job = Person::Job::Wander; p.target = p.lx; }
        }
    };

    // Lines whose windows went away (or hid their ends) break; the crew goes back to wandering.
    for (size_t i = 0; i < crossings.size();) {
        Crossing& c = crossings[i];
        float ax, ay, bx, by;
        const Ledge* A = ledge(c.a);
        const Ledge* B = ledge(c.b);
        bool ok = crossEnds(c, ax, ay, bx, by) && A->vis.back() && B->vis.front() && bx > ax;
        if (ok && c.state < 3) {
            // A crew member who fell off or left gives the project up.
            for (int pid : { c.thrower, c.catcher }) {
                bool here = false;
                for (const Person& p : people) here = here || (p.id == pid && p.crossing == int(i) && !p.gone);
                ok = ok && here;
            }
        }
        if (!ok) {
            release(c.thrower); release(c.catcher);
            // Later crossings shift down by one: fix the crews' indices.
            for (Person& p : people) if (p.crossing > int(i)) --p.crossing;
            crossings.erase(crossings.begin() + long(i));
            continue;
        }
        ++i;
    }

    // A new project: the nearest pair of facing window corners not yet joined.
    crossT -= dt;
    bool busy = false;
    for (const Crossing& c : crossings) busy = busy || c.state < 3;
    if (crossT <= 0 && tech >= 1 && visitors && !busy && crossings.size() < 4) {
        crossT = demo ? 6.0f : rng.range(25, 50);
        const Ledge* bestA = nullptr;
        const Ledge* bestB = nullptr;
        float bestGap = 1e9f;
        bool bestCat = false;
        for (const Ledge& A : ledges) {
            if (A.floor || A.vis.empty() || !A.vis.back()) continue;
            for (const Ledge& B : ledges) {
                if (&A == &B || B.floor || B.vis.empty() || !B.vis.front()) continue;
                const float gap = B.left - A.right();
                const float d = dpiAt(A.right(), A.top);
                if (gap < 50 * d) continue;
                const bool apart = monitorAt(A.right() - 1, A.top) != monitorAt(B.left + 1, B.top);
                const bool wide = gap > 700 * d || std::fabs(B.top - A.top) > 0.6f * gap;
                const bool cat = apart || wide;
                if (cat && tech < 2) continue;
                if (gap > 4000 * d) continue;
                bool joined = false;
                for (const Crossing& c : crossings) joined = joined || (c.a == A.key && c.b == B.key);
                if (joined || gap >= bestGap) continue;
                bestGap = gap; bestA = &A; bestB = &B; bestCat = cat;
            }
        }
        std::snprintf(g_why, sizeof g_why, "no pair");
        if (bestA) {
            // Crew: a free visitor on the floor under each window's facing side.
            auto floorUnder = [&](float x) -> const Ledge* {
                for (const Ledge& l : ledges) if (l.floor && x >= l.left && x < l.right()) return &l;
                return nullptr;
            };
            const float xa = bestA->right() + 8 * dpiAt(bestA->right(), bestA->top);
            const float xb = bestB->left - 8 * dpiAt(bestB->left, bestB->top);
            const Ledge* fa = floorUnder(xa);
            const Ledge* fb = floorUnder(xb);
            auto pick = [&](const Ledge* f, float x, int other) -> Person* {
                Person* best = nullptr;
                float bd = 1e9f;
                if (!f) return nullptr;
                for (Person& p : people) {
                    if (p.id == other || p.key != f->key || p.crossing >= 0 || p.held || p.inside || p.cursorAim ||
                        p.mode != Person::Mode::Walk || p.traveler || p.enterTo >= 0 || p.leaving || p.ballR > 0)
                        continue;
                    if (p.job == Person::Job::Leave || p.job == Person::Job::Carry || p.job == Person::Job::Roll) continue;
                    // Villagers can be spared too, but a free visitor is asked first.
                    const float dd = std::fabs(p.x - x) + (p.site >= 0 ? 2000.0f : 0.0f);
                    if (dd < bd) { bd = dd; best = &p; }
                }
                return best;
            };
            Person* t = pick(fa, xa, -1);
            Person* k = t ? pick(fb, xb, t->id) : nullptr;
            std::snprintf(g_why, sizeof g_why, "pair %.0f..%.0f gap %.0f cat %d floorA %d floorB %d thrower %d catcher %d",
                          bestA->right(), bestB->left, bestGap, int(bestCat), fa ? 1 : 0, fb ? 1 : 0, t ? t->id : -1, k ? k->id : -1);
            if (t && k) {
                Crossing c;
                c.a = bestA->key; c.b = bestB->key; c.catapult = bestCat;
                c.thrower = t->id; c.catcher = k->id;
                crossings.push_back(c);
                const int idx = int(crossings.size()) - 1;
                for (Person* p : { t, k }) {
                    p->site = -1; p->snowman = -1;
                    p->job = Person::Job::Cross; p->crossing = idx; p->crossPhase = 0; p->taskPhase = 0;
                    p->visit = std::max(p->visit, 400.0f); p->foe = -1; p->ballR = 0;
                }
                t->crossRole = 1; k->crossRole = 2;
            }
        }
    }

    // Demo mode leaves a trace of the projects in %TEMP%\lapa_cross.txt.
    if (demo) {
        static float logT = 0;
        logT += dt;
        if (logT > 2) {
            logT = 0;
            char path[512];
            char tmp[400] = ".";
            size_t got = 0;
            getenv_s(&got, tmp, sizeof tmp, "TEMP");
            std::snprintf(path, sizeof path, "%s\\lapa_cross.txt", got ? tmp : ".");
            FILE* f = nullptr;
            if (fopen_s(&f, path, "w") == 0 && f) {
                int wins = 0;
                for (const Ledge& l : ledges) wins += l.floor ? 0 : 1;
                std::fprintf(f, "time %.0f tech %d nextTry %.1f windows %d people %zu crossings %zu\n", time, tech, crossT, wins, people.size(), crossings.size());
                std::fprintf(f, "last try: %s\n", g_why);
                for (const Lift& L : lifts) std::fprintf(f, "  lift %d side %d build %.2f builder %d carY %.0f\n", L.id, L.side, L.build, L.builder, L.carY);
                for (const Ledge& l : ledges)
                    if (!l.floor) std::fprintf(f, "  win %.0f..%.0f top %.0f vis %d/%d\n", l.left, l.right(), l.top,
                                               l.vis.empty() ? -1 : int(l.vis.front()), l.vis.empty() ? -1 : int(l.vis.back()));
                for (const Ledge& l : ledges) {
                    int on = 0;
                    for (uint8_t v : l.vis) on += v ? 1 : 0;
                    std::fprintf(f, "  ledge z %d floor %d visible columns %d/%zu\n", l.z, int(l.floor), on, l.vis.size());
                }
                std::fprintf(f, "  screen %d x %d\n", w, h);
                for (const Occ& o : occ) std::fprintf(f, "  occ z %d %ld,%ld..%ld,%ld\n", o.z, o.r.left, o.r.top, o.r.right, o.r.bottom);
                for (const Crossing& c : crossings)
                    std::fprintf(f, "  state %d catapult %d tries %d build %.2f flying %d\n", c.state, int(c.catapult), c.tries, c.build, int(c.flying));
                for (const Person& p : people)
                    if (p.traveler) std::fprintf(f, "  traveler %d mode %d x %.0f y %.0f dir %d\n", p.id, int(p.mode), p.x, p.y, p.dir);
                for (const Person& p : people)
                    if (p.crossing >= 0) std::fprintf(f, "  crew %d role %d phase %d mode %d x %.0f y %.0f\n", p.id, p.crossRole, p.crossPhase, int(p.mode), p.x, p.y);
                std::fclose(f);
            }
        }
    }

    // Each project's progress.
    for (Crossing& c : crossings) {
        c.t += dt;
        float ax, ay, bx, by;
        if (!crossEnds(c, ax, ay, bx, by)) continue;
        const float d = dpiAt(ax, ay);
        if (c.state == 0) {
            bool ready = true;
            for (const Person& p : people)
                if ((p.id == c.thrower || p.id == c.catcher) && p.crossPhase != 3) ready = false;
            if (ready) { c.state = 1; c.t = 0; c.tryT = 0; }
        } else if (c.state == 1) {
            if (c.catapult && c.build < 1) { c.build = std::min(1.0f, c.build + dt / (demo ? 2.5f : 6.0f)); continue; }
            if (!c.flying) {
                c.tryT += dt;
                if (c.tryT > (c.catapult ? 1.2f : 1.8f)) {
                    // Off it goes: aimed at the catcher's hands, a little short or long.
                    const float gap = bx - ax;
                    const float T = (c.catapult ? 0.9f : 0.7f) + gap / (c.catapult ? 1500.0f : 700.0f) / d;
                    const float err = rng.range(-1, 1) * (c.catapult ? 0.07f : 0.12f);
                    const float g = kRopeG * d;
                    c.rx = ax; c.ry = ay;
                    c.rvx = (bx - ax) / T * (1 + err);
                    c.rvy = (by - ay) / T - 0.5f * g * T;
                    c.flying = true;
                    c.caught = rng.next() < std::min(0.9f, (c.catapult ? 0.45f : 0.3f) + 0.14f * float(c.tries));
                    thud = std::max(thud, 0.2f);
                }
            } else {
                const float g = kRopeG * d;
                const float x0 = c.rx;
                c.rx += c.rvx * dt;
                c.ry += c.rvy * dt + 0.5f * g * dt * dt;
                c.rvy += g * dt;
                if (c.caught && x0 < bx && c.rx >= bx) {
                    c.rx = bx; c.ry = by;
                    c.flying = false; c.state = 2; c.t = 0;
                } else if (c.ry > by + 120 * d || c.rx > bx + 200 * d) {
                    c.flying = false; c.tryT = 0; ++c.tries;      // missed: reel it back in and try again
                }
            }
        } else if (c.state == 2) {
            if (c.t > 3) {
                c.state = 3; c.t = 0;
                release(c.thrower); release(c.catcher);
            }
        } else {
            c.runT += dt;
        }
    }
}

// Drives a crew member: walk to the foot of the window, climb a ladder, go to its corner, then throw or catch.
bool Sim::crossingPerson(Person& p, float dt) {
    const Crossing* c = FindCrossing(crossings, p.crossing);
    if (!c) { p.crossing = -1; p.job = Person::Job::Wander; return false; }
    const Ledge* l = ledge(p.key);
    const Ledge* goal = ledge(p.crossRole == 1 ? c->a : c->b);
    if (!l || !goal) return false;
    const float d = dpiAt(p.x, p.y), s = p.size * sceneScaleAt(p.x, p.y);
    const float width = l->right() - l->left;
    auto walkTo = [&](float lx) {
        const float dx = lx - p.lx;
        if (std::fabs(dx) < 1.5f * d) return true;
        p.dir = dx > 0 ? 1 : -1;
        const float step = std::min(std::fabs(dx), 32 * d * dt);
        p.lx += float(p.dir) * step;
        p.phase += step / (2.8f * s);
        return false;
    };
    auto place = [&] {
        const float lx = std::clamp(p.lx, 0.0f, width - 0.01f);
        p.x = l->left + p.lx; p.y = surface(*l, lx);
    };

    if (p.crossPhase == 0) {
        if (!l->floor) {
            if (l->key == goal->key) p.crossPhase = 2;
            else { p.crossing = -1; p.job = Person::Job::Wander; return false; }
        } else {
            // The thrower climbs the right side of the left window, the catcher the left side of the right one.
            const float foot = p.crossRole == 1 ? goal->right() + 6 * d : goal->left - 6 * d;
            const bool there = walkTo(foot - l->left);
            place();
            if (there) {
                p.key = goal->key;
                p.mode = Person::Mode::Climb;
                p.dir = p.crossRole == 1 ? -1 : 1;
                p.taskPhase = 1;            // the ladder is already here: straight up
                p.climbBottom = p.y;
                p.crossPhase = 1;
            }
            return true;
        }
    }
    if (p.crossPhase == 1) { p.crossPhase = 2; p.taskPhase = 0; }
    if (p.crossPhase == 2) {
        const float spot = p.crossRole == 1 ? width - 9 * d : 9 * d;
        if (walkTo(spot)) { p.crossPhase = 3; p.dir = p.crossRole == 1 ? 1 : -1; }
        place();
        return true;
    }
    // In place, facing the gap. taskPhase tells the drawing what the hands are doing.
    place();
    p.dir = p.crossRole == 1 ? 1 : -1;
    int pose = 0;
    if (c->state == 1) {
        if (p.crossRole == 1) {
            if (c->catapult && c->build < 1) pose = 3;                       // building the catapult
            else if (c->flying) pose = 2;                                    // just let go
            else pose = c->catapult ? 3 : 1;                                 // swinging the rope / winding up
        } else {
            pose = c->flying ? 4 : 0;                                        // hands up for it
        }
    } else if (c->state == 2) {
        pose = p.crossRole == 2 ? 5 : 1;                                     // caught it! / pulling tight
    }
    p.taskPhase = pose;
    return true;
}

// ---- Lifts -------------------------------------------------------------------------------------------------------

float Sim::groundBelow(float x, float top, const Ledge** under) const {
    float best = -1;
    for (const Ledge& o : ledges) {
        if (x < o.left || x >= o.right() || !visibleAt(o, x)) continue;
        const float sy = surface(o, x - o.left);
        if (sy > top + 4 && (best < 0 || sy < best)) { best = sy; if (under) *under = &o; }
    }
    return best;
}

const Lift* Sim::liftFor(uintptr_t win, int side) const {
    for (const Lift& f : lifts) if (f.win == win && f.side == side && f.build >= 1) return &f;
    return nullptr;
}

float Sim::liftX(const Lift& f) const {
    const Ledge* A = ledge(f.win);
    if (!A) return 0;
    const float d = dpiAt(f.side < 0 ? A->left : A->right(), A->top);
    return f.side < 0 ? A->left - 9 * d : A->right() + 9 * d;
}

static bool FreeVisitor(const Person& p) {
    return p.crossing < 0 && p.liftId < 0 && !p.held && !p.inside && !p.cursorAim && p.mode == Person::Mode::Walk &&
           !p.traveler && p.enterTo < 0 && !p.leaving && p.ballR <= 0 &&
           (p.job == Person::Job::Wander || p.job == Person::Job::Idle || p.job == Person::Job::Admire);
}

void Sim::lifts_(float dt) {
    // Lifts go with their windows; the cabin follows its rider, or sinks back to the ground.
    for (size_t i = 0; i < lifts.size();) {
        Lift& f = lifts[i];
        const Ledge* A = ledge(f.win);
        const bool sideSeen = A && !A->vis.empty() && (f.side < 0 ? A->vis.front() : A->vis.back());
        if (!A || !ledge(f.ground) || (!sideSeen && f.build < 1)) {
            for (Person& p : people) if (p.liftId == f.id) { p.liftId = -1; p.job = Person::Job::Wander; p.target = p.lx; p.taskPhase = 0; }
            lifts.erase(lifts.begin() + long(i));
            continue;
        }
        const float x = liftX(f);
        const float ground = groundBelow(x, A->top);
        const Person* rider = nullptr;
        for (const Person& p : people)
            if (p.riding && p.mode == Person::Mode::Climb && p.key == f.win && std::fabs(p.x - x) < 2) rider = &p;
        const float d = dpiAt(x, A->top);
        if (rider) f.carY = rider->y;
        else if (ground > 0) f.carY = std::min(ground, f.carY + 90 * d * dt);
        if (f.carY <= 0) f.carY = ground > 0 ? ground : A->top;
        ++i;
    }

    // A new lift, now and then, once they know how: up a window side that stands on visible ground.
    if (tech < 3 || !visitors) return;
    liftT -= dt;
    if (liftT > 0) return;
    liftT = demo ? 10.0f : rng.range(120, 240);
    if (lifts.size() >= 3) return;
    for (const Lift& f : lifts) if (f.build < 1) return;     // one at a time
    struct Cand { const Ledge* w; int side; const Ledge* g; };
    std::vector<Cand> cands;
    for (const Ledge& w : ledges) {
        if (w.floor || w.vis.empty()) continue;
        for (int side : { -1, 1 }) {
            if (!(side < 0 ? w.vis.front() : w.vis.back())) continue;
            bool taken = false;
            for (const Lift& f : lifts) taken = taken || (f.win == w.key);
            if (taken) continue;
            const float d = dpiAt(w.left, w.top);
            const float x = side < 0 ? w.left - 9 * d : w.right() + 9 * d;
            const Ledge* g = nullptr;
            const float ground = groundBelow(x, w.top, &g);
            if (ground < 0 || !g || !g->floor || ground - w.top < 120 * d) continue;
            cands.push_back({ &w, side, g });
        }
    }
    if (cands.empty()) return;
    const Cand c = cands[size_t(rng.next() * float(cands.size())) % cands.size()];
    Lift f;
    f.id = nextId++;
    f.win = c.w->key; f.ground = c.g->key; f.side = c.side;
    const float fx = liftX(f);
    Person* best = nullptr;
    float bd = 1e9f;
    for (Person& p : people) {
        if (p.key != c.g->key || !FreeVisitor(p)) continue;
        const float dd = std::fabs(p.x - fx) + (p.site >= 0 ? 2000.0f : 0.0f);
        if (dd < bd) { bd = dd; best = &p; }
    }
    if (!best) return;
    f.builder = best->id;
    lifts.push_back(f);
    best->site = -1;
    best->job = Person::Job::Lift; best->liftId = f.id; best->taskPhase = 0;
    best->visit = std::max(best->visit, 300.0f);
}

// Walk to the lift's foot; the builder builds it, and then whoever came rides it up.
bool Sim::liftPerson(Person& p, float dt) {
    Lift* f = nullptr;
    for (Lift& q : lifts) if (q.id == p.liftId) f = &q;
    const Ledge* l = ledge(p.key);
    if (!f || !l || p.key != f->ground) { p.liftId = -1; p.job = Person::Job::Wander; p.target = p.lx; p.taskPhase = 0; return false; }
    const float d = dpiAt(p.x, p.y), s = p.size * sceneScaleAt(p.x, p.y);
    const float x = liftX(*f);
    const float stand = x + float(f->side) * 14 * d;       // beside the shaft, away from the window
    const float width = l->right() - l->left;
    const float dx = stand - p.x;
    if (std::fabs(dx) > 1.5f * d && p.taskPhase == 0) {
        p.dir = dx > 0 ? 1 : -1;
        const float step = std::min(std::fabs(dx), 32 * d * dt);
        p.lx += float(p.dir) * step;
        p.phase += step / (2.8f * s);
    } else if (f->build < 1) {
        // Building: hammering at the shaft; it rises from the ground up.
        p.taskPhase = 3;
        p.dir = -f->side;
        if (f->builder == p.id) f->build = std::min(1.0f, f->build + dt / (demo ? 6.0f : 22.0f));
    } else {
        // In and up.
        const Ledge* A = ledge(f->win);
        p.key = f->win;
        p.mode = Person::Mode::Climb;
        p.dir = f->side < 0 ? 1 : -1;
        p.taskPhase = 1;
        p.climbBottom = p.y;
        p.x = x;
        p.lx = f->side < 0 ? 2 * s : (A ? A->right() - A->left : 0) - 2 * s;
        p.liftId = -1;
        p.job = Person::Job::Wander;
        p.target = p.lx;
        if (f->builder == p.id) f->builder = -1;
        return true;
    }
    p.x = l->left + std::clamp(p.lx, 0.0f, width - 0.01f);
    p.y = surface(*l, std::clamp(p.lx, 0.0f, width - 0.01f));
    return true;
}
