// Pixel-art visitors: their look, poses and drawing (the snow core's People.swift: Look/makeLook, Canvas,
// Pose, pose(), draw(), emit()) in C++.
// Lapa's own behaviour (sim/people/village) decides what each visitor is doing; this file only shows it,
// at the original size: one "pixel" is 2 points.

#include "renderer.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace {

enum : uint8_t {
    cSkin = 1, cEye, cHat, cHat2, cPom, cJacket, cJacketD, cSleeve, cScarf, cMitten,
    cPants, cBoots, cSnow, cSnowD, cMouth, cHair, cWood, cMetal, kColors
};

struct Look {
    Renderer::C3 pal[kColors];
    int hatKind = 0;    // 0 bobble, 1 ushanka, 2 hood, 3 striped
    bool kid = false, girl = false;
};

struct Canvas {
    static constexpr int W = 36, H = 34, OX = 18, OY = 26;
    uint8_t px[W * H];
    void clear() { std::memset(px, 0, sizeof px); }
    void set(int x, int y, uint8_t c) {
        const int cx = x + OX, cy = y + OY;
        if (cx >= 0 && cx < W && cy >= 0 && cy < H) px[cy * W + cx] = c;
    }
    void rect(int x, int y, int w, int h, uint8_t c) {
        for (int yy = y; yy < y + h; ++yy) for (int xx = x; xx < x + w; ++xx) set(xx, yy, c);
    }
    void line(int x0, int y0, int x1, int y1, uint8_t c) {
        const int n = std::max(std::abs(x1 - x0), std::abs(y1 - y0));
        if (n == 0) { set(x0, y0, c); return; }
        for (int k = 0; k <= n; ++k) {
            const float f = float(k) / float(n);
            set(x0 + int(std::lround(float(x1 - x0) * f)), y0 + int(std::lround(float(y1 - y0) * f)), c);
        }
    }
};

struct Hand { int x, y; };
struct Pose {
    int bob = 0, jump = 0, crouch = 0;
    float lean = 0;
    int footA = 0, footB = 0, liftA = 0, liftB = 0;
    Hand handA{ 0, 4 }, handB{ 0, 4 };
    bool back = false, sit = false, mouth = false, eyesShut = false, lying = false;
    int lump = 0, lumpX = 0, lumpY = 0, shovel = 0;
};

enum class Anim { Stand, Walk, Run, Carry, Scoop, Pat, Pack, Windup, Thrown, Flinch, Flail, Down, Getup,
                  Cheer, Wave, Sit, Gaze, Push, Climb, Hold, Dig, Pull, Ride, Warm, CarryTree, Angel, Crawl };

// Same palettes and choices as makeLook, seeded from the visitor's id so it never changes.
struct Hash {
    uint64_t s;
    uint64_t next() { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return s; }
    float f() { return float(next() >> 40) * (1.0f / 16777216.0f); }
};

Look MakeLook(int id, bool kid) {
    static const Renderer::C3 bright[8] = { {0.87f,0.23f,0.24f},{0.96f,0.56f,0.16f},{0.97f,0.80f,0.22f},{0.27f,0.70f,0.38f},
                                            {0.14f,0.66f,0.70f},{0.24f,0.47f,0.90f},{0.60f,0.38f,0.84f},{0.94f,0.46f,0.67f} };
    static const Renderer::C3 pants[4] = { {0.25f,0.29f,0.45f},{0.35f,0.37f,0.43f},{0.42f,0.31f,0.27f},{0.20f,0.35f,0.40f} };
    static const Renderer::C3 skins[3] = { {1.0f,0.85f,0.74f},{0.96f,0.77f,0.63f},{0.68f,0.49f,0.38f} };
    static const Renderer::C3 hair[4] = { {0.36f,0.22f,0.12f},{0.86f,0.66f,0.30f},{0.72f,0.30f,0.14f},{0.16f,0.13f,0.12f} };
    Hash r{ 0x9E3779B97F4A7C15ull ^ (uint64_t(uint32_t(id)) * 0xD1B54A32D192ED03ull) };
    for (int k = 0; k < 4; ++k) r.next();
    auto c = [](Renderer::C3 v, float k = 1) { return Renderer::C3{ std::min(1.0f, v.r * k), std::min(1.0f, v.g * k), std::min(1.0f, v.b * k) }; };
    Look L;
    L.kid = kid;
    L.girl = (r.next() & 3) == 0;
    const int j = int(r.next() % 8);
    int h = int(r.next() % 8);
    if (h == j) h = (h + 3) % 8;
    int sc = int(r.next() % 8);
    while (sc == j || sc == h) sc = (sc + 1) % 8;
    L.hatKind = L.girl ? ((r.next() & 1) == 0 ? 0 : 3) : int(r.next() % 4);
    for (auto& p : L.pal) p = { 0, 0, 0 };
    L.pal[cHair] = c(hair[r.next() % 4]);
    L.pal[cWood] = { 0.47f, 0.31f, 0.18f };
    L.pal[cMetal] = { 0.72f, 0.76f, 0.82f };
    L.pal[cSkin] = c(skins[r.next() % 3]);
    L.pal[cEye] = { 0.10f, 0.10f, 0.17f };
    L.pal[cHat] = c(bright[h]);
    L.pal[cHat2] = L.hatKind == 1 ? Renderer::C3{ 0.93f, 0.90f, 0.84f } : c(bright[h], 0.76f);
    L.pal[cPom] = r.f() < 0.5f ? Renderer::C3{ 0.98f, 0.98f, 1 } : c(bright[sc]);
    L.pal[cJacket] = c(bright[j]);
    L.pal[cJacketD] = c(bright[j], 0.78f);
    L.pal[cSleeve] = c(bright[j], 0.88f);
    L.pal[cScarf] = c(bright[sc]);
    L.pal[cMitten] = r.f() < 0.5f ? c(bright[h]) : c(bright[sc], 0.9f);
    L.pal[cPants] = c(pants[r.next() % 4]);
    L.pal[cBoots] = { 0.13f, 0.12f, 0.17f };
    L.pal[cSnow] = { 0.97f, 0.985f, 1 };
    L.pal[cSnowD] = { 0.80f, 0.86f, 0.96f };
    L.pal[cMouth] = { 0.55f, 0.18f, 0.20f };
    return L;
}

// What Lapa's visitor is doing, in the pixel people's animation vocabulary.
Anim AnimOf(const Person& p) {
    using J = Person::Job;
    using M = Person::Mode;
    if (p.held) return Anim::Flail;
    if (p.mode == M::Fall) return Anim::Flail;
    if (p.mode == M::Down) return p.downT < 0.35f ? Anim::Getup : Anim::Down;
    if (p.mode == M::Climb) return p.riding ? Anim::Stand : Anim::Climb;
    if (p.enterTo >= 0) return Anim::Walk;
    if (p.cursorAim) return p.throwT > 0 ? Anim::Thrown : Anim::Windup;
    if (p.wave > 0) return Anim::Wave;
    const bool moving = std::fabs(p.target - p.lx) > 1.5f;
    switch (p.job) {
    case J::Arrive: case J::Leave: case J::Traverse: return Anim::Walk;
    case J::Wander: return moving ? Anim::Walk : Anim::Stand;
    case J::Idle: return Anim::Stand;
    case J::Roll: return Anim::Push;
    case J::Carry: return Anim::Carry;
    case J::Decorate: return Anim::Pat;
    case J::Admire: return Anim::Gaze;
    case J::Fight: return p.throwCd > 0.9f ? Anim::Thrown : (p.throwT > 0 ? Anim::Windup : Anim::Pack);
    case J::BuildIgloo: return p.taskPhase == 0 ? Anim::Scoop : (p.taskPhase == 1 ? Anim::Carry : Anim::Pat);
    case J::Wood: return p.taskPhase == 3 ? Anim::Warm : (p.cargo > 0 ? Anim::Carry : Anim::Walk);
    case J::Warm: return Anim::Warm;
    case J::Sled: return p.taskPhase == 1 ? Anim::Ride : Anim::Pull;
    case J::Tree: return p.taskPhase == 0 ? Anim::CarryTree : Anim::Pat;
    case J::Dig: return p.crawl ? Anim::Crawl : Anim::Dig;
    case J::Angel: return Anim::Angel;
    case J::Drinks: return Anim::Hold;
    case J::Cover: return moving ? Anim::Walk : Anim::Scoop;
    case J::Lift: return p.taskPhase == 3 ? Anim::Pat : Anim::Walk;
    case J::Cross:
        if (p.crossPhase != 3) return Anim::Walk;
        switch (p.taskPhase) {
        case 1: return Anim::Windup;
        case 2: return Anim::Thrown;
        case 3: return Anim::Pat;
        case 4: return Anim::Wave;
        case 5: return Anim::Cheer;
        default: return Anim::Stand;
        }
    }
    return Anim::Stand;
}

Pose PoseOf(const Person& p, Anim anim, float time) {
    Pose po;
    // walkPhase advances one per two steps; Lapa's phase is in radians of the stride.
    const int f = int(std::floor(p.phase / 1.5707963f)) & 3;
    const int beat = int(time * 7 + float(p.id)) & 1;
    auto legs = [&](int amp) {
        switch (f) {
        case 0: po.footA = amp; po.footB = -amp; break;
        case 1: po.liftB = 1; po.bob = -1; break;
        case 2: po.footA = -amp; po.footB = amp; break;
        default: po.liftA = 1; po.bob = -1; break;
        }
    };
    auto swing = [&](int amp) {
        const int k = f == 0 ? 1 : (f == 2 ? -1 : 0);
        po.handA = { k * amp, 4 - std::abs(k) };
        po.handB = { -k * amp, 4 - std::abs(k) };
    };
    switch (anim) {
    case Anim::Stand: break;
    case Anim::Walk: legs(2); swing(1); break;
    case Anim::Run: legs(3); swing(2); po.lean = 1; break;
    case Anim::Carry: legs(2); po.handA = { 6, 2 }; po.handB = { 1, 2 }; po.lump = 3; po.lumpX = 3; po.lumpY = 1; break;
    case Anim::Scoop: po.crouch = 2; po.lean = 2; po.footA = 1; po.footB = 1; po.handA = { 6, 4 }; po.handB = { 2, 5 }; break;
    case Anim::Pat: po.crouch = 1; po.lean = 1; po.handA = { 5, 2 + beat }; po.handB = { 1, 3 - beat }; break;
    case Anim::Pack: po.handA = { 6, 2 }; po.handB = { 1, 2 - beat }; po.lump = 2; po.lumpX = 3; po.lumpY = 1; break;
    case Anim::Windup: po.lean = -1; po.handA = { 5, 1 }; po.handB = { -2, -4 }; po.lump = 2; po.lumpX = 0; po.lumpY = -6; break;
    case Anim::Thrown: po.lean = 2; po.handA = { 2, 4 }; po.handB = { 3, 0 }; po.footB = 2; po.footA = -1; break;
    case Anim::Flinch: po.lean = -2; po.handA = { 4, 0 }; po.handB = { -1, 1 }; po.eyesShut = true; break;
    case Anim::Flail: po.handA = { -1 - beat, -4 }; po.handB = { 1 + beat, -4 }; po.footA = -2; po.footB = 2; po.mouth = true; break;
    case Anim::Down: po.lying = true; po.eyesShut = beat == 0; po.handA = { -1, 3 }; po.handB = { 2, 3 }; break;
    // On the belly in a tunnel, arms scraping forward in turn.
    case Anim::Crawl: po.lying = true; po.handA = { -3 - beat, 3 }; po.handB = { -2 + beat, 2 }; po.footA = beat; po.footB = -beat; break;
    case Anim::Getup: po.crouch = 2; po.lean = 1; break;
    case Anim::Cheer: po.handA = { -1, -5 }; po.handB = { 1, -5 }; po.jump = beat == 0 ? 2 : 0; po.mouth = true; break;
    case Anim::Wave: po.handB = { 1 + beat, -5 }; po.mouth = true; break;
    case Anim::Sit: {
        po.sit = true;
        const int sw = int(time * 2.2f + float(p.id)) & 1;
        po.footA = sw; po.footB = 1 - sw; po.handA = { 0, 3 }; po.handB = { 0, 3 };
        break;
    }
    case Anim::Gaze: po.lean = -1; po.mouth = true; po.handA = { -1, 3 }; po.handB = { 1, 3 }; break;
    case Anim::Push: legs(2); po.lean = 2; po.handA = { 6, 1 }; po.handB = { 2, 1 }; break;
    case Anim::Climb: {
        po.back = true;
        const int c = int(std::floor(p.phase / 1.5707963f)) & 1;
        po.handA = { 0, -6 + c * 2 }; po.handB = { 0, -4 - c * 2 };
        po.liftA = c == 0 ? 2 : 0; po.liftB = c == 0 ? 0 : 2;
        break;
    }
    case Anim::Hold: legs(0); po.handA = { 4, 1 }; po.handB = { 5, 0 }; po.lump = 2; po.lumpX = 4; po.lumpY = -1; break;
    case Anim::Dig:
        po.crouch = 1; po.lean = 2; po.footA = 1; po.footB = 1;
        po.handA = beat == 0 ? Hand{ 6, 4 } : Hand{ 3, -1 };
        po.handB = beat == 0 ? Hand{ -3, -2 } : Hand{ 2, 5 };
        break;
    case Anim::Pull: legs(2); po.lean = 1; po.handA = { -3, 2 }; po.handB = { 1, 3 }; break;
    case Anim::Ride: po.sit = true; po.handA = { 1, 3 }; po.handB = { 1, 3 }; break;
    case Anim::Warm: po.sit = true; po.handA = { 5, 0 }; po.handB = { 2, 0 + beat }; break;
    case Anim::CarryTree: legs(2); po.handA = { 1, -2 }; po.handB = { 0, -3 }; break;
    case Anim::Angel:
        po.lying = true;
        po.handA = { -1 - beat * 2, 1 + beat }; po.handB = { 1 + beat * 2, 1 + beat };
        po.footA = -1 - beat; po.footB = 1 + beat; po.mouth = true;
        break;
    }
    if (!po.eyesShut && std::fmod(time + float(p.id) * 1.7f, 4.3f) < 0.13f) po.eyesShut = true;   // a blink
    return po;
}

void DrawPose(Canvas& c, const Pose& po, const Look& look) {
    const int legLen = look.kid ? 3 : 4, rows = look.kid ? 4 : 5;
    const int hip = (po.sit ? 0 : -legLen + po.crouch) + po.bob;
    auto leg = [&](int hx, int foot, int lift, int toe) {
        if (po.sit) {
            c.rect(hx + foot, hip, 2, 3, cPants);
            c.rect(hx + foot, hip + 3, 2, 1, cBoots);
            return;
        }
        const int boot = -1 - lift, n = boot - hip;
        for (int k = 0; k < n; ++k)
            c.rect(hx + int(std::lround(float(foot) * float(k + 1) / float(n + 1))), hip + k, 2, 1, cPants);
        c.rect(hx + foot, boot, 2 + toe, 1, cBoots);
    };
    leg(-2, po.footA, po.liftA, 0);
    leg(0, po.footB, po.liftB, po.back ? 0 : 1);

    const int top = hip - rows;                     // the shoulders
    const int lx = int(std::lround(po.lean));
    auto arm = [&](int sx, Hand hand) {
        const int ex = sx + hand.x, ey = top + hand.y;
        c.line(sx, top, ex, ey, cSleeve);
        c.set(ex, ey, cMitten);
    };
    arm(-4 + lx, po.handA);                         // far arm, under the coat

    for (int k = 0; k < rows; ++k) {                // coat
        const int y = hip - 1 - k;
        const int sx = int(std::lround(po.lean * float(k) / float(rows - 1)));
        c.rect(-3 + sx, y, 6, 1, k == 0 ? cJacketD : cJacket);
        c.set(2 + sx, y, cJacketD);
    }
    if (look.girl && !po.sit) {                     // a longer coat
        c.rect(-3, hip - 1, 6, 1, cJacket);
        c.rect(-3, hip, 6, 1, cJacketD);
    }
    c.rect(-3 + lx, top - 1, 6, 1, cScarf);
    if (po.back) c.rect(lx, top, 1, 2, cScarf); else c.rect(-4 + lx, top - 1, 1, 2, cScarf);

    const int hx = int(std::lround(po.lean * 1.25f));
    c.rect(-3 + hx, top - 5, 6, 4, cSkin);          // head
    if (po.back) {
        c.rect(-3 + hx, top - 5, 6, 3, look.hatKind == 2 ? cJacket : cHat);
        if (look.girl) { c.rect(-3 + hx, top - 3, 6, 2, cHair); c.rect(-1 + hx, top - 1, 2, 3, cHair); }
    } else {
        c.set(-1 + hx, top - 3, po.eyesShut ? cHair : cEye);
        c.set(1 + hx, top - 3, po.eyesShut ? cHair : cEye);
        if (po.mouth) c.set(hx, top - 2, cMouth);
        if (look.girl) { c.rect(-4 + hx, top - 4, 1, 4, cHair); c.rect(3 + hx, top - 4, 1, 4, cHair); }
    }
    switch (look.hatKind) {
    case 1:     // ushanka
        c.rect(-3 + hx, top - 7, 6, 2, cHat); c.rect(-3 + hx, top - 5, 6, 1, cHat2);
        c.rect(-4 + hx, top - 5, 1, 3, cHat); c.rect(3 + hx, top - 5, 1, 3, cHat);
        break;
    case 2:     // hood
        c.rect(-3 + hx, top - 7, 6, 2, cJacket); c.rect(-4 + hx, top - 6, 1, 5, cJacket);
        c.rect(3 + hx, top - 6, 1, 5, cJacketD); c.rect(-3 + hx, top - 5, 6, 1, cJacketD);
        c.set(-3 + hx, top - 7, 0); c.set(2 + hx, top - 7, 0);
        break;
    case 3:     // striped
        c.rect(-3 + hx, top - 7, 6, 2, cHat); c.rect(-3 + hx, top - 6, 6, 1, cScarf); c.rect(-3 + hx, top - 5, 6, 1, cHat2);
        c.set(-3 + hx, top - 7, 0); c.set(2 + hx, top - 7, 0);
        break;
    default:    // bobble
        c.rect(-3 + hx, top - 7, 6, 2, cHat); c.rect(-3 + hx, top - 5, 6, 1, cHat2);
        c.set(-3 + hx, top - 7, 0); c.set(2 + hx, top - 7, 0);
        c.rect(-1 + hx, top - 8, 2, 1, cPom);
        break;
    }
    arm(3 + lx, po.handB);                          // near arm, over the coat
    if (po.lump > 0) {
        const int w = po.lump, h = std::max(2, po.lump - 1);
        c.rect(po.lumpX + lx, top + po.lumpY, w, h, cSnow);
        c.rect(po.lumpX + lx, top + po.lumpY + h - 1, w, 1, cSnowD);
    }
}

}

void Renderer::pixelPerson(const Sim& sim, const Person& p) {
    static Canvas canvas;
    const float u = 2.0f * sim.dpiAt(p.x, p.y);     // the pixel people's unit: 2 points a pixel
    const Look look = MakeLook(p.id, p.child);
    const Anim anim = AnimOf(p);
    const Pose po = PoseOf(p, anim, sim.time);
    canvas.clear();
    DrawPose(canvas, po, look);
    const float bx = std::round(p.x / u) * u;
    const float by = std::round((p.y + u) / u) * u - float(po.jump) * u;
    const int dir = po.lying ? (p.downSide >= 0 ? 1 : -1) : p.dir;
    for (int cy = 0; cy < Canvas::H; ++cy) {
        for (int cx = 0; cx < Canvas::W; ++cx) {
            const uint8_t ci = canvas.px[cy * Canvas::W + cx];
            if (!ci) continue;
            int lx = cx - Canvas::OX, ly = cy - Canvas::OY;
            if (po.lying) {             // on the back, head towards the fall
                const int h = -ly - 1;
                ly = -(lx + 5);
                lx = h;
            }
            const float wx = dir > 0 ? bx + float(lx) * u : bx - float(lx + 1) * u;
            const float wy = by + float(ly) * u;
            quad(wx, wy, wx + u, wy + u, 1.0f, 4.0f, look.pal[ci]);
        }
    }
    // The snowball blaster from a chest, held at the hand: a dark body, a grip and an orange muzzle.
    if (p.gun && !po.lying && !p.riding) {
        auto px = [&](int lx, int ly, int w, int h, C3 c) {
            const float x0 = dir > 0 ? bx + float(lx) * u : bx - float(lx + w) * u;
            quad(x0, by + float(ly) * u, x0 + float(w) * u, by + float(ly + h) * u, 1.0f, 4.0f, c);
        };
        const C3 body{ 0.24f, 0.26f, 0.31f }, tip{ 1.0f, 0.55f, 0.15f };
        px(3, -10, 4, 1, body);
        px(3, -9, 1, 2, body);
        px(7, -10, 1, 1, tip);
    }
}

// Ropes, catapults and cable cars the visitors build between windows (crossing.cpp decides; this draws).
void Renderer::cableCar(const Sim& sim) {
    const C3 dark{ 0.20f, 0.22f, 0.27f }, rope{ 0.80f, 0.68f, 0.45f }, wood{ 0.54f, 0.37f, 0.21f }, woodD{ 0.40f, 0.27f, 0.15f },
             red{ 0.84f, 0.22f, 0.22f }, redD{ 0.62f, 0.14f, 0.16f }, glass{ 0.70f, 0.86f, 0.98f }, white{ 0.97f, 0.985f, 1 };
    // Lifts up the sides of windows: two rails from the ground, a pulley on top, a cabin on a cable.
    for (const Lift& f : sim.lifts) {
        const Ledge* A = sim.ledge(f.win);
        if (!A) continue;
        const float x = sim.liftX(f);
        const float ground = sim.groundBelow(x, A->top);
        if (ground < 0) continue;
        const float d = sim.dpiAt(x, A->top), u = 2 * d;
        const float top = A->top - 30 * d;
        const float reach = ground - (ground - top) * f.build;      // the rails grow from the ground up
        const float hw = 13 * d;
        const C3 steel{ 0.66f, 0.71f, 0.78f }, steelD{ 0.42f, 0.46f, 0.53f };
        quad(x - hw - 1.5f * u, reach, x - hw, ground, 1, 4, steel);
        quad(x + hw, reach, x + hw + 1.5f * u, ground, 1, 4, steel);
        quad(x - hw - 1.5f * u, reach, x - hw - u, ground, 1, 4, steelD);
        quad(x + hw + u, reach, x + hw + 1.5f * u, ground, 1, 4, steelD);
        for (float y = ground - 12 * d; y > reach; y -= 24 * d) seg(x - hw, y, x + hw, y - 10 * d, 0.8f * d, steelD, 0.9f);
        quad(x - hw - u, ground - u, x + hw + u, ground, 1, 4, woodD);
        if (f.build < 1) continue;
        quad(x - hw - 2 * u, top - u, x + hw + 2 * u, top, 1, 4, dark);
        quad(x - 2 * u, top - 3 * u, x + 2 * u, top + u, 1, 4, woodD);         // the pulley
        quad(x - u, top - 2 * u, x + u, top, 1, 4, rope);
        const float cy = std::clamp(f.carY, top + 40 * d, ground);
        const float ct = cy - 38 * d;
        seg(x, top + u, x, ct, 0.6f * d, rope);
        quad(x - hw + u, ct, x + hw - u, cy, 0.16f, 4, glass);                  // the rider shows through
        quad(x - hw, ct - u, x + hw, ct, 1, 4, red);
        quad(x - hw, cy - u, x + hw, cy, 1, 4, redD);
        quad(x - hw, ct, x - hw + u, cy, 1, 4, red);
        quad(x + hw - u, ct, x + hw, cy, 1, 4, red);
        quad(x - hw, ct - 2 * u, x + hw, ct - u, 1, 4, white);
    }
    for (const Crossing& c : sim.crossings) {
        float ax, ay, bx, by;
        if (!sim.crossEnds(c, ax, ay, bx, by)) continue;
        const float d = sim.dpiAt(ax, ay), u = 2 * d;
        auto line = [&](float x0, float y0, float x1, float y1, float sag, float th, C3 col) {
            const float len = std::hypot(x1 - x0, y1 - y0);
            float px = x0, py = y0;
            for (int k = 1; k <= 24; ++k) {
                const float t = float(k) / 24;
                const float x = x0 + (x1 - x0) * t, y = y0 + (y1 - y0) * t + std::sin(t * 3.14159f) * len * sag;
                seg(px, py, x, y, th, col);
                px = x; py = y;
            }
        };
        // The catapult on the left window's corner: a base, two uprights and a throwing arm.
        if (c.catapult) {
            const Ledge* A = sim.ledge(c.a);
            const float u = 3 * d;            // drawn a little chunkier than the people
            const float baseX = std::round((ax - 24 * d) / u) * u;
            const float baseY = std::round((Sim::surface(*A, std::max(0.0f, baseX - A->left)) ) / u) * u;
            const int built = int(c.build * 10);
            if (built >= 1) quad(baseX - 5 * u, baseY - u, baseX + 5 * u, baseY, 1, 4, woodD);
            if (built >= 3) { quad(baseX - 4 * u, baseY - 2 * u, baseX - 3 * u, baseY - u, 1, 4, dark); quad(baseX + 3 * u, baseY - 2 * u, baseX + 4 * u, baseY - u, 1, 4, dark); }
            if (built >= 5) { quad(baseX - u, baseY - 6 * u, baseX, baseY - u, 1, 4, wood); quad(baseX + u, baseY - 6 * u, baseX + 2 * u, baseY - u, 1, 4, wood); }
            if (built >= 8) {
                // The arm: cocked back, flung forward while the shot is in the air.
                const float ang = c.flying || c.state == 2 ? -0.35f : 0.9f;
                const float px = baseX + 0.5f * u, py = baseY - 6 * u;
                const float ex = px + std::cos(3.14159f + ang) * 7 * u, ey = py + std::sin(3.14159f + ang) * 7 * u;
                const float fx = px - std::cos(3.14159f + ang) * 3 * u, fy = py - std::sin(3.14159f + ang) * 3 * u;
                seg(fx, fy, ex, ey, u, wood);
                if (!c.flying && c.state == 1) quad(ex - u, ey - u, ex + u, ey + u, 1, 4, rope);   // the coiled rope in the cup
            }
        }
        if (c.state == 1 && c.flying) {
            // The rope trails from the thrower to its flying end.
            line(ax, ay, c.rx, c.ry, 0.12f, 0.9f * d, rope);
            quad(c.rx - u, c.ry - u, c.rx + u, c.ry + u, 1, 4, rope);
        } else if (c.state == 1 && !c.catapult) {
            // Swinging the coil around before letting go.
            const float a = sim.time * 9;
            const float hx = ax + std::cos(a) * 6 * d, hy = ay - 4 * d + std::sin(a) * 6 * d;
            seg(ax, ay, hx, hy, 0.9f * d, rope);
            quad(hx - u, hy - u, hx + u, hy + u, 1, 4, rope);
        } else if (c.state == 2) {
            // Caught: pulled tighter and tighter.
            line(ax, ay, bx, by, 0.15f * std::max(0.0f, 1 - c.t / 3) + 0.03f, 0.9f * d, rope);
        } else if (c.state == 3) {
            const float x0 = ax, y0 = ay - 6 * d, x1 = bx, y1 = by - 6 * d;
            for (float x : { x0, x1 }) {
                const float yt = x == x0 ? y0 : y1;
                quad(x - u * 0.5f, yt - u, x + u * 0.5f, yt + 14*d, 1, 4, dark);
                quad(x - 2 * u, yt - u, x + 2 * u, yt, 1, 4, dark);
            }
            const float len = std::hypot(x1 - x0, y1 - y0);
            line(x0, y0, x1, y1, 0.05f, 0.8f * d, dark);
            // Back and forth: 40 points a second, three seconds at each end.
            const float travel = len / (40 * d), cycle = 2 * travel + 6;
            const float ph = std::fmod(c.runT, cycle);
            float t;
            if (ph < 3) t = 0;
            else if (ph < 3 + travel) t = (ph - 3) / travel;
            else if (ph < 6 + travel) t = 1;
            else t = 1 - (ph - 6 - travel) / travel;
            t = t * t * (3 - 2 * t);
            const float wt = 0.06f + 0.88f * t;
            float gx = x0 + (x1 - x0) * wt, gy = y0 + (y1 - y0) * wt + std::sin(wt * 3.14159f) * len * 0.05f;
            gx = std::round(gx / u) * u; gy = std::round(gy / u) * u;
            quad(gx - 0.5f * u, gy, gx + 0.5f * u, gy + 3 * u, 1, 4, dark);
            const float cl = gx - 6 * u, cr = gx + 6 * u, ct = gy + 3 * u;
            Person q;
            q.id = 4242 + int(c.a & 0xffff); q.job = Person::Job::Sled; q.taskPhase = 1; q.mode = Person::Mode::Walk;
            q.dir = (ph >= 3 && ph < 3 + travel) ? 1 : -1;
            q.x = gx; q.y = ct + 13 * u; q.phase = 0;
            quad(cl, ct, cr, ct + 15 * u, 1, 4, redD);
            pixelPerson(sim, q);
            quad(cl, ct, cr, ct + u, 1, 4, redD);
            quad(cl - u, ct - u, cr + u, ct, 1, 4, white);
            quad(cl, ct + 9 * u, cr, ct + 15 * u, 1, 4, red);
            quad(cl, ct + 14 * u, cr, ct + 15 * u, 1, 4, redD);
            quad(cl, ct + u, cl + u, ct + 9 * u, 1, 4, red);
            quad(cr - u, ct + u, cr, ct + 9 * u, 1, 4, red);
            quad(cl + u, ct + u, cr - u, ct + 9 * u, 0.18f, 4, glass);
        }
    }
}
