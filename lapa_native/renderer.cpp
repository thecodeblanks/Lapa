#include "renderer.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "snowPS.h"
#include "snowVS.h"

namespace {
struct Globals { float w, h, fade, pad; };
}

bool Renderer::init(ID3D11Device* d, ID3D11DeviceContext* c) {
    dev = d;
    ctx = c;
    if (FAILED(dev->CreateVertexShader(g_snowVS, sizeof g_snowVS, nullptr, &vs))) return false;
    if (FAILED(dev->CreatePixelShader(g_snowPS, sizeof g_snowPS, nullptr, &ps))) return false;
    D3D11_INPUT_ELEMENT_DESC el[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 8, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 1, DXGI_FORMAT_R32G32_FLOAT, 0, 16, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "COLOR", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0 },
    };
    if (FAILED(dev->CreateInputLayout(el, 4, g_snowVS, sizeof g_snowVS, &layout))) return false;

    D3D11_BUFFER_DESC bd{};
    bd.ByteWidth = sizeof(Globals);
    bd.Usage = D3D11_USAGE_DYNAMIC;
    bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (FAILED(dev->CreateBuffer(&bd, nullptr, &cb))) return false;

    D3D11_BLEND_DESC bl{};
    auto& rt = bl.RenderTarget[0];
    rt.BlendEnable = TRUE;
    rt.SrcBlend = D3D11_BLEND_ONE;
    rt.DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    rt.BlendOp = D3D11_BLEND_OP_ADD;
    rt.SrcBlendAlpha = D3D11_BLEND_ONE;
    rt.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    rt.BlendOpAlpha = D3D11_BLEND_OP_ADD;
    rt.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    if (FAILED(dev->CreateBlendState(&bl, &blend))) return false;

    D3D11_RASTERIZER_DESC rd{};
    rd.FillMode = D3D11_FILL_SOLID;
    rd.CullMode = D3D11_CULL_NONE;
    rd.DepthClipEnable = TRUE;
    return SUCCEEDED(dev->CreateRasterizerState(&rd, &rs));
}

void Renderer::quad(float x0, float y0, float x1, float y1, float a, float k, C3 c) {
    const Vtx tl{ x0, y0, -1, -1, a, k, c.r, c.g, c.b }, tr{ x1, y0, 1, -1, a, k, c.r, c.g, c.b },
              bl{ x0, y1, -1, 1, a, k, c.r, c.g, c.b }, br{ x1, y1, 1, 1, a, k, c.r, c.g, c.b };
    verts.insert(verts.end(), { tl, tr, bl, tr, br, bl });
}

void Renderer::disc(float x, float y, float r, C3 c, float a, float k) { quad(x - r, y - r, x + r, y + r, a, k, c); }

// A ball of snow: shaded, with a faint dark rim so it reads on white windows.
void Renderer::snowDisc(float x, float y, float r, float a) {
    disc(x, y, r + 1.1f, { 0.38f, 0.45f, 0.58f }, 0.45f * a);
    disc(x, y, r, { 1, 1, 1 }, a, 5);
}

void Renderer::seg(float x0, float y0, float x1, float y1, float th, C3 c, float a) {
    float dx = x1 - x0, dy = y1 - y0;
    const float len = std::sqrt(dx * dx + dy * dy);
    const float hw = th * 0.5f;
    if (len > 0.01f) {
        const float nx = -dy / len * hw, ny = dx / len * hw;
        const Vtx p0{ x0 + nx, y0 + ny, 0, 0, a, 4, c.r, c.g, c.b }, p1{ x1 + nx, y1 + ny, 0, 0, a, 4, c.r, c.g, c.b },
                  p2{ x1 - nx, y1 - ny, 0, 0, a, 4, c.r, c.g, c.b }, p3{ x0 - nx, y0 - ny, 0, 0, a, 4, c.r, c.g, c.b };
        verts.insert(verts.end(), { p0, p1, p2, p0, p2, p3 });
    }
    disc(x0, y0, hw, c, a);
    disc(x1, y1, hw, c, a);
}

void Renderer::tri(float x0, float y0, float x1, float y1, float x2, float y2, C3 c) {
    verts.push_back({ x0, y0, 0, 0, 1, 4, c.r, c.g, c.b });
    verts.push_back({ x1, y1, 0, 0, 1, 4, c.r, c.g, c.b });
    verts.push_back({ x2, y2, 0, 0, 1, 4, c.r, c.g, c.b });
}

namespace {
const Renderer::C3 kCoats[6] = {
    { 0.86f, 0.22f, 0.22f }, { 0.20f, 0.46f, 0.86f }, { 0.18f, 0.64f, 0.36f },
    { 0.96f, 0.74f, 0.16f }, { 0.56f, 0.30f, 0.76f }, { 0.96f, 0.50f, 0.16f },
};
const Renderer::C3 kPants{ 0.16f, 0.19f, 0.30f }, kBoots{ 0.22f, 0.14f, 0.10f }, kSkin{ 1.0f, 0.84f, 0.70f },
    kInk{ 0.10f, 0.10f, 0.13f }, kWood{ 0.42f, 0.27f, 0.14f }, kCarrot{ 0.98f, 0.52f, 0.12f };
Renderer::C3 Shade(Renderer::C3 c, float k) { return { c.r * k, c.g * k, c.b * k }; }
}

// A person is drawn from capsules and discs in their own frame (u forward, v up, in points; feet at 0, about
// 24 tall), turned to face their way and tipped over by their angle. Legs and arms bend at knee and elbow.
void Renderer::person(const Sim& sim, const Person& p) {
    const float s = p.size*sim.sceneScaleAt(p.x,p.y);
    const bool sitting=p.job==Person::Job::Warm || (p.job==Person::Job::Wood && p.taskPhase==3)
        || (p.job==Person::Job::Sled && p.taskPhase==1) || (p.job==Person::Job::Fight && p.throwCd>0.9f);
    const float ca = std::cos(p.angle), sa = std::sin(p.angle);
    auto P = [&](float u, float v, float& ox, float& oy) {
        const float dx = float(p.dir) * u * s, dy = -v * s*(p.job==Person::Job::Dig?0.50f:1.0f);
        ox = p.x + dx * ca - dy * sa;
        oy = p.y + dx * sa + dy * ca+(sitting?4.5f*s:0);
    };
    auto S = [&](float u0, float v0, float u1, float v1, float th, C3 c) {
        float x0, y0, x1, y1;
        P(u0, v0, x0, y0);
        P(u1, v1, x1, y1);
        seg(x0, y0, x1, y1, th * s, c);
    };
    auto D = [&](float u, float v, float r, C3 c, float a = 1) {
        float x, y;
        P(u, v, x, y);
        disc(x, y, r * s, c, a);
    };
    auto T = [&](float u0, float v0, float u1, float v1, float u2, float v2, C3 c) {
        float x0, y0, x1, y1, x2, y2;
        P(u0, v0, x0, y0);
        P(u1, v1, x1, y1);
        P(u2, v2, x2, y2);
        tri(x0, y0, x1, y1, x2, y2, c);
    };
    // A limb from a joint: two segments with a bend, angles measured from straight down, forward positive.
    auto limb = [&](float u, float v, float a1, float l1, float a2, float l2, float& ku, float& kv, float& eu, float& ev) {
        ku = u + std::sin(a1) * l1;
        kv = v - std::cos(a1) * l1;
        eu = ku + std::sin(a2) * l2;
        ev = kv - std::cos(a2) * l2;
    };

    const uint32_t h = uint32_t(p.id) * 2654435761u;
    const C3 skins[4] = { { 1.0f, 0.86f, 0.74f }, { 0.94f, 0.76f, 0.60f }, { 0.78f, 0.57f, 0.42f }, { 0.52f, 0.36f, 0.25f } };
    const C3 hairs[4] = { { 0.25f, 0.17f, 0.10f }, { 0.12f, 0.10f, 0.09f }, { 0.72f, 0.52f, 0.25f }, { 0.48f, 0.24f, 0.12f } };
    const C3 skin = skins[(h >> 4) % 4], hair = hairs[(h >> 8) % 4];
    const C3 coat = kCoats[p.coat % 6], hat = kCoats[(p.coat + 3) % 6], scarf = kCoats[(p.coat + 2) % 6];
    const C3 coatBack = Shade(coat, 0.78f), sleeve = Shade(coat, 0.9f), mitt = Shade(scarf, 0.75f);
    const C3 pants{ 0.17f, 0.20f, 0.30f }, boots{ 0.24f, 0.15f, 0.10f };
    const bool climbing = p.mode == Person::Mode::Climb;
    const bool walking = p.mode == Person::Mode::Walk;
    const bool moving = walking && p.wave<=0 &&
        (p.job == Person::Job::Arrive || p.job == Person::Job::Wander || p.job == Person::Job::Leave ||
         p.job == Person::Job::Roll || p.job == Person::Job::Carry || p.site>=0);
    const float ph = p.phase;
    const float bob = moving ? std::fabs(std::sin(ph)) * 0.35f : std::sin(sim.time * 1.7f + float(p.id)) * 0.08f;

    // A soft shadow on the snow.
    if (walking && std::fabs(p.angle) < 0.2f) {
        float x, y;
        P(0, 0, x, y);
        quad(x - 4.2f * s, y - 0.9f * s, x + 4.2f * s, y + 0.9f * s, 0.22f, 3, { 0.15f, 0.18f, 0.28f });
    }

    // Legs: hip at v 11, thigh 5, shin 5.4.
    const float hipV = 11 + bob;
    float legA1[2], legA2[2];
    for (int k = 0; k < 2; ++k) {
        const float q = ph + float(k) * 3.14159f;
        if (moving) {
            legA1[k] = 0.42f * std::sin(q);
            legA2[k] = legA1[k] - std::max(0.0f, -std::cos(q)) * 0.75f;
        } else if (climbing) {
            const float c = std::sin(ph + float(k) * 3.14159f);
            legA1[k] = 0.9f + 0.35f * c;
            legA2[k] = -0.2f + 0.3f * c;
        } else {
            legA1[k] = k == 0 ? 0.08f : -0.06f;
            legA2[k] = legA1[k];
        }
    }
    // Arms: shoulder at v 18, upper 4, forearm 4. Default swing opposite the legs.
    const float shV = 18 + bob;
    float armA1[2] = { -0.35f * std::sin(ph) * (moving ? 1.0f : 0.0f), 0.35f * std::sin(ph) * (moving ? 1.0f : 0.0f) };
    float armA2[2] = { armA1[0] + 0.35f, armA1[1] + 0.35f };
    if (climbing) {
        armA1[0] = 2.7f + 0.25f * std::sin(ph); armA2[0] = 2.9f + 0.25f * std::sin(ph);
        armA1[1] = 2.7f - 0.25f * std::sin(ph); armA2[1] = 2.9f - 0.25f * std::sin(ph);
    } else if (walking && p.job == Person::Job::Roll) {
        armA1[0] = armA1[1] = 1.05f; armA2[0] = armA2[1] = 1.45f;
    } else if (walking && p.job == Person::Job::Carry) {
        armA1[0] = armA1[1] = 2.85f; armA2[0] = armA2[1] = 3.05f;
    } else if (p.job == Person::Job::Decorate) {
        armA1[1] = 1.2f; armA2[1] = 1.9f + std::sin(sim.time * 11) * 0.35f;
    } else if (p.job == Person::Job::Admire) {
        armA1[0] = armA1[1] = 0.25f; armA2[0] = armA2[1] = 2.2f;  // hands on hips, near enough
    }
    if(p.wave>0) {
        armA1[1]=2.7f; armA2[1]=3.4f+std::sin(sim.time*13)*0.5f;
    }
    if(p.held) {
        for(int k=0;k<2;++k) {
            legA1[k]=0.5f*std::sin(ph+k*3.14f);legA2[k]=-0.8f+0.5f*std::cos(ph);
            armA1[k]=1.8f+0.7f*std::sin(ph+k*3.14f);armA2[k]=2.1f;
        }
    }
    if(sitting) {
        legA1[0]=legA1[1]=1.35f;legA2[0]=legA2[1]=0.1f;
        armA1[0]=armA1[1]=1.0f;armA2[0]=armA2[1]=1.9f;
    }
    if((p.cargo>0 || p.drink>0) && p.job!=Person::Job::Sled) {
        armA1[1]=1.2f;armA2[1]=2.2f;
    }
    if(p.job==Person::Job::Dig) {armA1[1]=0.7f;armA2[1]=1.4f+std::sin(ph)*0.5f;}
    if (p.throwT > 0) {
        const float t = p.throwT / 0.35f;   // 1 wound up behind the head, 0 thrown forward
        armA1[1] = 1.4f * (1 - t) + 2.9f * t;
        armA2[1] = 1.6f * (1 - t) + 3.9f * t;
    }

    auto drawLeg = [&](int k, float shade) {
        float ku, kv, fu, fv;
        limb(0.1f, hipV, legA1[k], 5.0f, legA2[k], 5.4f, ku, kv, fu, fv);
        S(0.1f, hipV, ku, kv, 2.5f, Shade(pants, shade));
        S(ku, kv, fu, fv, 2.2f, Shade(pants, shade));
        S(fu - 0.3f, fv + 0.2f, fu + 1.7f, fv + 0.1f, 1.7f, Shade(boots, shade));
    };
    auto drawArm = [&](int k, float shade) {
        float eu, ev, hu, hv;
        limb(0.2f, shV, armA1[k], 4.0f, armA2[k], 4.0f, eu, ev, hu, hv);
        S(0.2f, shV, eu, ev, 2.1f, Shade(sleeve, shade));
        S(eu, ev, hu, hv, 1.9f, Shade(sleeve, shade));
        D(hu, hv, 1.05f, Shade(mitt, shade));
    };

    // Far limbs first, a little darker.
    drawArm(0, 0.8f);
    drawLeg(0, 0.8f);
    drawLeg(1, 1.0f);

    // Parka: a tapered body, darker at the back, with a zip line and a lighter hem.
    const float hb = 10.0f + bob, ht = 18.8f + bob;
    T(-2.9f, hb, 2.9f, hb, 2.6f, ht, coat);
    T(-2.9f, hb, 2.6f, ht, -2.6f, ht, coat);
    T(-2.9f, hb, -1.0f, hb, -2.6f, ht, coatBack);
    T(-1.0f, hb, -1.2f, ht, -2.6f, ht, coatBack);
    S(-2.6f, hb + 0.4f, 2.6f, hb + 0.4f, 1.1f, Shade(coat, 1.12f));
    S(2.45f, hb + 0.9f, 2.25f, ht - 0.6f, 0.35f, Shade(coat, 0.6f));
    D(-1.5f, ht - 0.3f, 1.6f, coat);
    D(1.4f, ht - 0.3f, 1.6f, coat);

    // Hood trim and scarf.
    D(-1.4f, ht + 0.9f, 1.9f, { 0.86f, 0.80f, 0.70f });
    S(-1.2f, ht + 0.5f, 1.6f, ht + 0.5f, 1.8f, scarf);
    const float flap = std::sin(sim.time * 7 + float(p.id)) * 0.5f;
    S(-1.4f, ht + 0.3f, -3.6f + flap, ht - 2.6f, 1.3f, scarf);

    // Head: hair at the back, face, nose, an eye that blinks now and then, beanie with a cuff and a bobble.
    const float hv = ht + 3.4f;
    D(-0.7f, hv - 0.3f, 2.3f, hair);
    D(0.3f, hv, 2.3f, skin);
    D(2.5f, hv - 0.4f, 0.55f, Shade(skin, 0.9f));
    D(1.0f, hv - 0.9f, 0.6f, { 0.95f, 0.55f, 0.55f }, 0.35f);
    if (std::fmod(sim.time + float(p.id) * 1.37f, 3.7f) > 0.13f) D(1.5f, hv - 0.05f, 0.4f, kInk);
    D(0.1f, hv + 1.8f, 2.3f, hat);
    S(-2.3f, hv + 1.15f, 2.5f, hv + 1.15f, 1.2f, Shade(hat, 0.78f));
    D(-0.5f, hv + 4.2f, 0.95f, { 0.97f, 0.97f, 0.97f });

    // Near arm over the body.
    drawArm(1, 1.0f);

    // Breath in the cold air, a puff every few seconds.
    if (walking && std::fabs(p.angle) < 0.2f) {
        const float t = std::fmod(sim.time + float(p.id) * 0.71f, 2.8f);
        if (t < 1.0f) D(3.2f + t * 3.0f, hv - 0.6f + t * 0.8f, 0.5f + t * 1.4f, { 1, 1, 1 }, 0.5f * (1 - t));
    }

    if(p.cargo==1) { // a cut snow block, held against the parka
        float x,y;P(5,15,x,y);quad(x-3*s,y-2*s,x+3*s,y+2*s,1,4,{0.86f,0.92f,1});
    } else if(p.cargo==2) {
        S(1,12,10,15,2.4f,kWood);S(1,14,10,17,2.1f,Shade(kWood,1.2f));
    } else if(p.cargo==4 || p.drink>0) {
        float x,y;P(5,15,x,y);quad(x-1.5f*s,y-2*s,x+1.5f*s,y+1.5f*s,1,4,{0.88f,0.9f,0.94f});
        D(6.8f,15,0.9f,{0.75f,0.82f,0.9f});
        const float steam=std::fmod(sim.time,1.3f);D(5,18+steam*3,0.5f+steam*0.7f,{1,1,1},0.5f*(1-steam/1.3f));
    }
    if(sim.night && !p.inside && p.cargo==0) {
        float x,y;P(-4,10,x,y);
        disc(x,y,15*s,{1,0.63f,0.21f},0.3f,6);
        quad(x-1.5f*s,y-2*s,x+1.5f*s,y+2*s,1,4,{1,0.73f,0.25f});
        seg(x-1.8f*s,y-2.2f*s,x+1.8f*s,y-2.2f*s,0.8f*s,kInk);
        S(-4,12,-4,14,0.6f,kInk);
    }
    // A snowball being carried overhead.
    if (p.job == Person::Job::Carry && p.ballR > 0 && walking) {
        float x, y;
        P(1.0f, 26.5f + bob + p.ballR / s, x, y);
        snowDisc(x, y, p.ballR);
    }
}

void Renderer::snowman(const Snowman& sm, float s) {
    float cy = sm.y;
    float centers[3] = {};
    for (int k = 0; k < sm.parts; ++k) {
        const float r = sm.r[k];
        cy -= r * (k == 0 ? 0.92f : 0.85f);
        centers[k] = cy;
        cy -= r * 0.85f;
    }
    // Stick arms go behind the middle ball.
    if (sm.parts >= 2 && sm.done) {
        const float r1 = sm.r[1], y1 = centers[1];
        for (float side : { -1.0f, 1.0f }) {
            const float ex = sm.x + side * (r1 + 6.5f * s), ey = y1 - 4.5f * s;
            seg(sm.x + side * r1 * 0.5f, y1, ex, ey, 1.1f * s, kWood);
            seg(ex - side * 2.2f * s, ey + 1.1f * s, ex - side * 1.0f * s, ey - 2.0f * s, 0.8f * s, kWood);
        }
    }
    for (int k = 0; k < sm.parts; ++k) snowDisc(sm.x, centers[k], sm.r[k]);
    if (!sm.done || sm.parts < 3) return;

    const float hr = sm.r[2], hy = centers[2];
    disc(sm.x - hr * 0.36f, hy - hr * 0.18f, 0.6f * s, kInk);
    disc(sm.x + hr * 0.36f, hy - hr * 0.18f, 0.6f * s, kInk);
    if(sm.carrot) tri(sm.x + 0.2f * s, hy + 0.1f * s, sm.x + 0.2f * s, hy + 1.3f * s, sm.x + hr + 3.2f * s, hy + 0.9f * s, kCarrot);
    for (int j = 0; j < 2; ++j) disc(sm.x, centers[1] - sm.r[1] * 0.25f + float(j) * sm.r[1] * 0.45f, 0.65f * s, kInk);
    if (sm.hat == 1) {
        // A top hat.
        quad(sm.x - hr * 0.95f, hy - hr * 0.95f, sm.x + hr * 0.95f, hy - hr * 0.75f, 1, 4, kInk);
        quad(sm.x - hr * 0.6f, hy - hr * 1.9f, sm.x + hr * 0.6f, hy - hr * 0.9f, 1, 4, kInk);
    } else if (sm.hat == 2) {
        // A bobble hat.
        disc(sm.x, hy - hr * 0.55f, hr * 0.82f, kCoats[0]);
        quad(sm.x - hr * 0.9f, hy - hr * 0.62f, sm.x + hr * 0.9f, hy - hr * 0.38f, 1, 4, Shade(kCoats[0], 0.8f));
        disc(sm.x, hy - hr * 1.45f, hr * 0.3f, { 0.97f, 0.97f, 0.97f });
    }
}

// Settled snow as a smooth strip: each column is a trapezoid whose top joins its neighbours'.
// A slightly taller, darker strip goes under it first, leaving a thin outline along the surface.
void Renderer::ledge(const Sim& sim,const Ledge& l) {
    const int n = int(l.h.size());
    auto height = [&](int i) { return (i < 0 || i >= n) ? 0.0f : l.h[i]; };
    for (int pass = 0; pass < 2; ++pass) {
        const float k = pass == 0 ? 2.0f : 1.0f;
        const float a = pass == 0 ? 0.42f : 0.97f;
        const float lift = pass == 0 ? 1.3f : 0.0f;
        for (int i = 0; i < n; ++i) {
            if (!l.vis[i]) continue;
            // Heights at the column's left and right edges, averaged with the neighbours so the top is continuous.
            const float hl = std::floor(height(i)), hr = hl;
            if (hl < 0.3f && hr < 0.3f) continue;
            const float x0 = l.left + float(i) * Sim::COL, x1 = x0 + Sim::COL;
            const float yl = l.top - hl - (hl > 0.3f ? lift : 0), yr = l.top - hr - (hr > 0.3f ? lift : 0);
            float base = l.top + (l.floor ? 0.0f : 0.5f);
            // Excavated tunnel is a transparent void under a roof, not a painted black decoration.
            for(const Village& v:sim.villages) if(v.key==l.key && v.tunnelDug>0) {
                float lx=(float(i)+0.5f)*Sim::COL;
                if(lx>v.tunnel-20*v.dpi && lx<v.tunnel-20*v.dpi+v.tunnelDug && hl>12*v.dpi)
                    base=std::min(base,l.top-9*v.dpi);
            }
            const Vtx tl{ x0, yl, 0, 0, a, k, 1, 1, 1 }, tr{ x1, yr, 0, 0, a, k, 1, 1, 1 },
                      bl{ x0, base, 0, 1, a, k, 1, 1, 1 }, br{ x1, base, 0, 1, a, k, 1, 1, 1 };
            verts.insert(verts.end(), { tl, tr, bl, tr, br, bl });
        }
    }
    if(!l.floor) for(int side=0;side<2;++side) if(l.cornice[side]>0.1f) {
        float r=std::min(7.0f,l.cornice[side]);float x=side?l.right():l.left;
        quad(side?x-1:x-r,l.top-4,side?x+r:x+1,l.top-1,0.95f,1);
    }

}

void Renderer::draw(const Sim& sim, ID3D11RenderTargetView* rtv, int pxW, int pxH, float fade) {
    verts.clear();
    if(verts.capacity()<150000) verts.reserve(150000);
    if (fade > 0.001f) {
        if (!sim.sink) for (const Ledge& l : sim.ledges) ledge(sim,l);   // otherwise the snow core's grid shows the snow
        for(const Village& v:sim.villages) village(sim,v);
        extras(sim);
        cableCar(sim);
        // Ladders left standing at screen edges, where one monitor's floor is higher than the next.
        for (const Sim::EdgeLadder& e : sim.edgeLadders) {
            const float d = sim.sceneScaleAt(e.x, e.bottom), x = e.x;
            const C3 wood = { 0.54f, 0.37f, 0.21f };
            const float y0 = e.top - 4 * d, y1 = e.bottom;
            seg(x - 3 * d, y0, x - 3 * d, y1, 1 * d, wood); seg(x + 3 * d, y0, x + 3 * d, y1, 1 * d, wood);
            for (float y = y0 + 4 * d; y < y1; y += 6 * d) seg(x - 3 * d, y, x + 3 * d, y, 0.8f * d, wood);
        }
        for (const Snowman& sm : sim.snowmen) {
            const Ledge* l = sim.ledge(sm.key);
            if (l && Sim::visibleAt(*l, sm.x)) snowman(sm, Person::DRAWING_SCALE*sim.sceneScaleAt(sm.x,sm.y));
        }
        for (const Person& p : sim.people) {
            const Ledge* l = sim.ledge(p.key);
            bool shown;
            if(p.inside) continue;
            if (p.mode == Person::Mode::Fall || p.held) shown = true;
            else if (!l) shown = false;
            else if (p.mode == Person::Mode::Climb) shown = !sim.hiddenAt(p.x, p.y - 8*p.size*sim.sceneScaleAt(p.x,p.y), l->z);
            else shown = Sim::visibleAt(*l, p.x);
            if (!shown) continue;
            if (p.job == Person::Job::Roll && p.ballR > 0 && p.mode == Person::Mode::Walk && Sim::visibleAt(*l, l->left + p.ballLx))
                snowDisc(l->left + p.ballLx, Sim::surface(*l, p.ballLx) - p.ballR, p.ballR);
            if(p.mode==Person::Mode::Climb && l && !p.riding) {
                const float d=sim.sceneScaleAt(p.x,p.y),x=p.x;
                const float y0=l->top-4*d,y1=std::max(l->top+45*d,p.climbBottom);
                const C3 wood={0.54f,0.37f,0.21f};
                seg(x-3*d,y0,x-3*d,y1,1*d,wood);seg(x+3*d,y0,x+3*d,y1,1*d,wood);
                for(float y=y0+4*d;y<y1;y+=6*d) seg(x-3*d,y,x+3*d,y,0.8f*d,wood);
            }
            pixelPerson(sim, p);
        }
        for (const Snowball& b : sim.balls) snowDisc(b.x, b.y, b.r*sim.sceneScaleAt(b.x,b.y));
        if(sim.heldRadius>0) snowDisc(sim.handX,sim.handY,sim.heldRadius);

        for (const Flake& f : sim.flakes) {
            const float r = (f.r + 0.35f)*sim.dpiAt(f.x,f.y);
            quad(f.x - r, f.y - r, f.x + r, f.y + r, f.kind == 0 ? 0.92f : 1.0f, 0.0f);
        }
    }

    // The stage clears the frame and draws the snow core's snow first; this goes on top.
    if (verts.empty()) return;

    if (verts.size() > vbCap) {
        vbCap = UINT(std::max<size_t>(verts.size() * 3 / 2, 6 * 4096));
        D3D11_BUFFER_DESC bd{};
        bd.ByteWidth = vbCap * sizeof(Vtx);
        bd.Usage = D3D11_USAGE_DYNAMIC;
        bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        vb.Reset();
        if (FAILED(dev->CreateBuffer(&bd, nullptr, &vb))) { vbCap = 0; return; }
    }
    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(ctx->Map(vb.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return;
    std::memcpy(m.pData, verts.data(), verts.size() * sizeof(Vtx));
    ctx->Unmap(vb.Get(), 0);

    if (FAILED(ctx->Map(cb.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return;
    Globals g{ float(pxW), float(pxH), fade, 0 };
    std::memcpy(m.pData, &g, sizeof g);
    ctx->Unmap(cb.Get(), 0);

    D3D11_VIEWPORT vp{ 0, 0, float(pxW), float(pxH), 0, 1 };
    ctx->RSSetViewports(1, &vp);
    ctx->RSSetState(rs.Get());
    ctx->OMSetRenderTargets(1, &rtv, nullptr);
    const float bf[4] = { 0, 0, 0, 0 };
    ctx->OMSetBlendState(blend.Get(), bf, 0xffffffff);
    ctx->IASetInputLayout(layout.Get());
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    const UINT stride = sizeof(Vtx), offset = 0;
    ctx->IASetVertexBuffers(0, 1, vb.GetAddressOf(), &stride, &offset);
    ctx->VSSetShader(vs.Get(), nullptr, 0);
    ctx->VSSetConstantBuffers(0, 1, cb.GetAddressOf());
    ctx->PSSetShader(ps.Get(), nullptr, 0);
    ctx->PSSetConstantBuffers(0, 1, cb.GetAddressOf());
    ctx->Draw(UINT(verts.size()), 0);
}
