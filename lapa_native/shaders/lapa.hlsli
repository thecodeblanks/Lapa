// Lapa's one shader pair. Positions arrive in overlay pixels; colours leave premultiplied.
// kind 0: a snowflake or chunk (uv runs -1..1 across the disc)
// kind 1: settled snow (uv.y 0 at the surface, 1 at the base)
// kind 2: the thin outline under settled snow, so white snow still reads on a white window
// kind 3: a flat-coloured disc (uv -1..1)
// kind 4: a flat-coloured triangle or quad
// kind 5: a shaded ball of snow (uv -1..1), lit from the top left

cbuffer Globals : register(b0) {
    float2 screen;
    float fade;
    float pad;
};

struct VIn {
    float2 pos : POSITION;
    float2 uv : TEXCOORD0;
    float2 ak : TEXCOORD1;   // x alpha, y kind
    float3 col : COLOR;
};

struct VOut {
    float4 pos : SV_Position;
    float2 uv : TEXCOORD0;
    float2 ak : TEXCOORD1;
    float3 col : COLOR;
};

VOut snowVS(VIn i) {
    VOut o;
    o.pos = float4(i.pos.x / screen.x * 2 - 1, 1 - i.pos.y / screen.y * 2, 0, 1);
    o.uv = i.uv;
    o.ak = i.ak;
    o.col = i.col;
    return o;
}

float4 snowPS(VOut i) : SV_Target {
    float a = i.ak.x * fade;
    float kind = i.ak.y;
    if (kind < 0.5) {
        float d = length(i.uv);
        float3 c = lerp(float3(0.60, 0.67, 0.80), float3(1, 1, 1), smoothstep(0.95, 0.35, d));
        float al = smoothstep(1.0, 0.72, d) * a;
        return float4(c * al, al);
    }
    if (kind < 1.5) {
        float t = saturate(i.uv.y);
        float3 c = lerp(float3(1, 1, 1), float3(0.83, 0.88, 0.97), t * t);
        return float4(c * a, a);
    }
    if (kind < 2.5) return float4(float3(0.40, 0.47, 0.60) * a, a);
    if (kind < 3.5) {
        float d = length(i.uv);
        float aa = fwidth(d) * 1.2;
        float al = (1 - smoothstep(1 - aa, 1, d)) * a;
        return float4(i.col * al, al);
    }
    if (kind < 4.5) return float4(i.col * a, a);
    float d = length(i.uv);
    if (kind > 5.5) {
        float al = pow(saturate(1-d), 2) * a;
        return float4(i.col * al, al);
    }
    float aa = fwidth(d) * 1.2;
    float al = (1 - smoothstep(1 - aa, 1, d)) * a;
    float lit = saturate(0.55 - 0.45 * dot(i.uv, normalize(float2(-0.6, -0.8))));
    float3 c = lerp(float3(1, 1, 1), float3(0.80, 0.86, 0.96), lit * lit);
    return float4(c * i.col * al, al);
}
