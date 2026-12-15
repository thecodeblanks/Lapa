// Shaders for the snow core's grid, balls, flakes and pixels, with the Windows-side fade and dim.

cbuffer Globals : register(b0) {
    float2 uView;   // monitor size in points
    float2 uGrid;   // snow grid size in cells
    float uCell;
    float uTime;
    float uScale;   // pixels per point
    float uFade;    // Lapa: 0 while a full-screen app is in front
    float uDim;     // Lapa: the faint veil of mitten mode (the Mac app clears to alpha 0.05)
    float3 pad;
};

float hash21(float2 p) {
    p = frac(p * float2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return frac(p.x * p.y);
}

float4 toClip(float2 p) { return float4(p.x / uView.x * 2.0 - 1.0, 1.0 - p.y / uView.y * 2.0, 0.0, 1.0); }

// ---------- settled snow (the voxel grid)

Texture2D<float> uG : register(t0);
Texture2D<float> uHd : register(t1);
Texture2D<float> uCv : register(t2);

struct GridOut { float4 pos : SV_Position; float2 vP : TEXCOORD0; };

GridOut gridVS(uint id : SV_VertexID) {
    float2 uv = float2(float((id << 1) & 2), float(id & 2));
    GridOut o;
    o.pos = float4(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, 0.0, 1.0);
    o.vP = uv * uView;
    return o;
}

float cellAt(Texture2D<float> g, int2 c, int2 size) {
    if (c.x < 0 || c.y < 0 || c.x >= size.x || c.y >= size.y) return 0.0;
    return g.Load(int3(c, 0));
}

float4 gridPS(GridOut i) : SV_Target {
    int2 size = int2(uGrid);
    int2 c = int2(floor(i.vP / uCell));
    float v = cellAt(uG, c, size);
    if (v == 0.0) {
        if (cellAt(uCv, c, size) > 0.0) {
            // a hollow inside the drift (under the crust): its far wall shows, bluish snow in shade
            float3 col = float3(0.63, 0.72, 0.88);
            if (cellAt(uG, c + int2(0, -1), size) > 0.0) col *= 0.84;
            else if (cellAt(uG, c + int2(0, -2), size) > 0.0) col *= 0.92;
            if (cellAt(uCv, c + int2(-1, 0), size) == 0.0 && cellAt(uG, c + int2(-1, 0), size) == 0.0) col *= 1.08;
            if (cellAt(uCv, c + int2(1, 0), size) == 0.0 && cellAt(uG, c + int2(1, 0), size) == 0.0) col *= 1.08;
            col *= 0.96 + 0.05 * hash21(float2(c) * 0.53 + 1.7);
            float a = 0.92;
            return float4(col * a, a) * uFade;
        }
        // a soft shadow under the snow, so it reads on light windows too
        float a = 0.0;
        if (cellAt(uG, c + int2(0, -1), size) > 0.0) a = 0.20;
        else if (cellAt(uG, c + int2(-1, -1), size) > 0.0 || cellAt(uG, c + int2(1, -1), size) > 0.0) a = 0.09;
        else if (cellAt(uG, c + int2(-1, 0), size) > 0.0 || cellAt(uG, c + int2(1, 0), size) > 0.0) a = 0.07;
        a = max(a, uDim);
        if (a == 0.0) discard;
        return float4(0.0, 0.0, 0.02 * a, a) * uFade;
    }
    int d = 0;
    for (int k = 1; k <= 5; k++) {
        if (cellAt(uG, c + int2(0, -k), size) > 0.0) d++; else break;
    }
    float3 col;
    if (d == 0) col = float3(1.0, 1.0, 1.0);
    else col = lerp(float3(0.94, 0.965, 1.0), float3(0.77, 0.845, 0.965), float(d - 1) / 4.0);
    bool edge = cellAt(uG, c + int2(-1, 0), size) == 0.0 || cellAt(uG, c + int2(1, 0), size) == 0.0;
    if (edge && d > 0) col *= float3(0.93, 0.95, 0.985);
    if (d == 0 && cellAt(uCv, c + int2(0, -1), size) > 0.0) col *= float3(0.80, 0.85, 0.94);
    col *= 0.95 + 0.06 * v;
    // packed snow is a touch darker and bluer, the crust is blue ice with glints
    float hv = uHd.Load(int3(c, 0));
    float dense = smoothstep(0.27, 0.36, hv);
    float frozen = smoothstep(0.74, 0.82, hv);
    col = lerp(col, col * float3(0.895, 0.93, 0.985), dense);
    float3 ice = d == 0 ? float3(0.88, 0.96, 1.0)
                        : lerp(float3(0.68, 0.84, 0.99), float3(0.50, 0.69, 0.95), float(min(d, 5) - 1) / 4.0);
    col = lerp(col, ice, frozen * 0.9);
    if (frozen > 0.5 && hash21(float2(c) * 1.37 + 9.1) > 0.94) col = lerp(col, float3(1.0, 1.0, 1.0), 0.65);
    // rare sparkles inside the snow
    float sp = hash21(float2(c) * 0.731 + 3.1);
    if (sp > 0.99 && d >= 1) {
        float sd = frac(sp * 977.0);
        float a = pow(max(0.0, sin(uTime * (1.3 + sd * 3.0) + sd * 57.0)), 8.0);
        col = lerp(col, float3(1.0, 1.0, 1.0), a);
    }
    return float4(min(col, float3(1.0, 1.0, 1.0)), 1.0) * uFade;
}

// ---------- balls

struct BallIn {
    float4 aA : TEXCOORD0;   // centre, radius, rotation
    float4 aB : TEXCOORD1;   // marks, seed, squash, cover
    float4 aE : TEXCOORD2;   // cut: direction and depth; age; rotation of the marks
    uint id : SV_VertexID;
};

struct BallOut {
    float4 pos : SV_Position;
    float2 vL : TEXCOORD0;
    nointerpolation float4 vA : TEXCOORD1;   // r, angle, flags, seed
    nointerpolation float4 vB : TEXCOORD2;   // squash, cutA, cutD, age
    nointerpolation float vTurn : TEXCOORD3;
};

BallOut ballVS(BallIn i) {
    float2 q = float2(float(i.id & 1), float((i.id >> 1) & 1)) * 2.0 - 1.0;
    float r = i.aA.z;
    float ext = r * (1.0 + 0.3 * i.aB.z) + 6.0;
    if ((int(i.aB.x + 0.5) & 2) != 0) ext = max(ext, r * 1.95 + 4.0);   // a snowman's body has stick arms
    float2 p = i.aA.xy + q * ext;
    BallOut o;
    o.pos = toClip(p);
    o.vL = q * ext;
    o.vA = float4(r, i.aA.w, i.aB.x, i.aB.y);
    o.vB = float4(i.aB.z, i.aE.x, i.aE.y, i.aE.z);
    o.vTurn = i.aE.w;
    return o;
}

float segDist(float2 p, float2 a, float2 b) {
    float2 ab = b - a;
    float t = clamp(dot(p - a, ab) / dot(ab, ab), 0.0, 1.0);
    return length(p - (a + ab * t));
}

float4 ballPS(BallOut i) : SV_Target {
    float vR = i.vA.x, vAngle = i.vA.y, vFlags = i.vA.z, vSeed = i.vA.w;
    float vSquash = i.vB.x, vCutA = i.vB.y, vCutD = i.vB.z, vAge = i.vB.w, vTurn = i.vTurn;
    int flags = int(vFlags + 0.5);
    if ((flags & 8) != 0) {
        // the mitten's ring
        float dd = length(i.vL);
        float a = smoothstep(vR - 2.6, vR - 1.6, dd) * (1.0 - smoothstep(vR - 0.6, vR + 0.4, dd));
        if (a < 0.01) discard;
        a *= 0.6;
        return float4(a, a, a, a) * uFade;
    }
    float r = vR;
    // a settled ball: wider and lower, its bottom stays put
    float2 l = i.vL;
    l.y -= r * 0.35 * vSquash;
    l = float2(l.x / (1.0 + 0.3 * vSquash), l.y / (1.0 - 0.35 * vSquash));
    float2 q = (floor(l / uCell) + 0.5) * uCell;
    float d = length(q);
    float ca = cos(-vAngle), sa = sin(-vAngle);
    float2 rq = float2(q.x * ca - q.y * sa, q.x * sa + q.y * ca);     // axes that turn with the ball

    // a snowman's marks belong to the ball and turn with it
    float ct = cos(-vTurn), st = sin(-vTurn);
    float2 fq = float2(q.x * ct - q.y * st, q.x * st + q.y * ct);

    // a chip: a ball broken off a frozen base is missing a segment
    float2 cdir = float2(cos(vCutA), sin(vCutA));
    float toCut = r * (1.0 - vCutD) - dot(rq, cdir);
    bool chipped = vCutD > 0.01 && toCut < 0.0;
    bool body = d <= r && !chipped;
    if (!body) {
        // the body's sticks poke out past the ball
        if ((flags & 2) != 0 && r > 9.0 && d > r) {
            for (int sg = -1; sg <= 1; sg += 2) {
                float2 a = float2(float(sg) * 0.8 * r, -0.05 * r), b = float2(float(sg) * 1.75 * r, -0.6 * r);
                float2 m = a + (b - a) * 0.62;
                if (segDist(fq, a, b) < uCell * 0.62 || segDist(fq, m, m + float2(float(sg) * 0.12 * r, -0.36 * r)) < uCell * 0.55) {
                    return float4(0.36, 0.25, 0.16, 1.0) * uFade;
                }
            }
        }
        discard;
    }

    float2 n = q / r;
    float nz = sqrt(max(0.0, 1.0 - dot(n, n)));
    float light = dot(normalize(float3(n, nz)), normalize(float3(-0.45, -0.65, 0.6)));
    float3 col = lerp(float3(0.64, 0.74, 0.93), float3(1.0, 1.0, 1.0), clamp(light * 0.62 + 0.5, 0.0, 1.0));
    float h = hash21(floor(rq / uCell) + vSeed);
    col *= 0.94 + 0.07 * h;
    if (h > 0.9) col *= 0.93;
    if (d > r - uCell * 1.05) col *= float3(0.84, 0.89, 0.97);
    col = lerp(col, col * float3(0.86, 0.91, 0.985), vAge * 0.7);       // a packed ball is denser and bluer
    if (vCutD > 0.01 && toCut < uCell * 1.3) col *= float3(0.76, 0.84, 0.96) * (0.9 + 0.12 * h);   // rough break

    if ((flags & 1) != 0) {
        // the snowman's face
        float es = max(uCell * 0.51, r * 0.11);
        float2 ec = (floor(float2(0.34 * r, -0.24 * r) / uCell) + 0.5) * uCell;
        float2 e1 = abs(fq - float2(-ec.x, ec.y));
        float2 e2 = abs(fq - ec);
        if (max(e1.x, e1.y) < es || max(e2.x, e2.y) < es) col = float3(0.09, 0.10, 0.16);
        float nx = fq.x + uCell * 0.5, ny = fq.y - (floor(0.10 * r / uCell) + 0.5) * uCell;
        float len = 0.78 * r;
        if (nx > 0.0 && nx < len && abs(ny) < 0.17 * r * (1.0 - nx / len) + uCell * 0.35) {
            col = lerp(float3(0.98, 0.52, 0.12), float3(0.85, 0.36, 0.08), nx / len);
        }
        if (r > 11.0) {
            float ms = max(uCell * 0.51, r * 0.045);
            for (int k = -2; k <= 2; k++) {
                float2 m = abs(fq - (floor(float2(float(k) * 0.2 * r, (0.5 - 0.03 * float(k * k)) * r) / uCell) + 0.5) * uCell);
                if (max(m.x, m.y) < ms) col = float3(0.11, 0.12, 0.18);
            }
        }
    }
    if ((flags & 2) != 0) {
        float bs = max(uCell * 0.51, r * 0.09);
        for (int k = -1; k <= 1; k++) {
            if (r < 13.0 && k != 0) continue;       // a small ball has room for one button
            float2 m = abs(fq - (floor(float2(0.0, float(k) * 0.42 * r) / uCell) + 0.5) * uCell);
            if (max(m.x, m.y) < bs) col = float3(0.11, 0.12, 0.18);
        }
    }
    return float4(col, 1.0) * uFade;
}

// ---------- falling snow (point sprites in WebGL; quads here, D3D11 has no point size)

struct PartOut { float4 pos : SV_Position; float2 pc : TEXCOORD0; nointerpolation float vAlpha : TEXCOORD1; };

PartOut partVS(float4 aP : TEXCOORD0, uint id : SV_VertexID) {   // x, y, size, alpha (2 = chunk)
    float2 q = float2(float(id & 1), float((id >> 1) & 1));
    float half_ = max(1.0, aP.z * uScale) * 0.5 / uScale;
    PartOut o;
    o.pos = toClip(aP.xy + (q * 2.0 - 1.0) * half_);
    o.pc = q;
    o.vAlpha = aP.w;
    return o;
}

float4 partPS(PartOut i) : SV_Target {
    if (i.vAlpha > 1.5) return float4(0.97, 0.985, 1.0, 1.0) * uFade;   // a chunk is a whole voxel
    float d = length(i.pc - 0.5) * 2.0;                                // a flake is a soft dot
    float a = i.vAlpha * (1.0 - smoothstep(0.3, 1.0, d));
    return float4(float3(0.96, 0.98, 1.0) * a, a) * uFade;
}

// ---------- the little people: coloured rectangles

struct PxOut { float4 pos : SV_Position; nointerpolation float4 vColor : COLOR0; };

PxOut pxVS(float4 aRect : TEXCOORD0, float4 aColor : TEXCOORD1, uint id : SV_VertexID) {
    float2 q = float2(float(id & 1), float((id >> 1) & 1));
    PxOut o;
    o.pos = toClip(aRect.xy + q * aRect.zw);
    o.vColor = aColor;
    return o;
}

float4 pxPS(PxOut i) : SV_Target { return i.vColor * uFade; }
