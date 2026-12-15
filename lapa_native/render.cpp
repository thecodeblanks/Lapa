#include "render.h"

#include <cstring>

#include "ballPS.h"
#include "ballVS.h"
#include "gridPS.h"
#include "gridVS.h"
#include "partPS.h"
#include "partVS.h"
#include "pxPS.h"
#include "pxVS.h"

namespace {
struct Globals {
    float viewW, viewH, gridW, gridH;
    float cell, time, scale, fade;
    float dim, pad[3];
};
static_assert(sizeof(Globals) % 16 == 0);
}

bool GridRenderer::init(ID3D11Device* d, ID3D11DeviceContext* c) {
    dev = d;
    ctx = c;
    if (FAILED(dev->CreateVertexShader(g_gridVS, sizeof g_gridVS, nullptr, &gridVS)) ||
        FAILED(dev->CreatePixelShader(g_gridPS, sizeof g_gridPS, nullptr, &gridPS)) ||
        FAILED(dev->CreateVertexShader(g_ballVS, sizeof g_ballVS, nullptr, &ballVS)) ||
        FAILED(dev->CreatePixelShader(g_ballPS, sizeof g_ballPS, nullptr, &ballPS)) ||
        FAILED(dev->CreateVertexShader(g_partVS, sizeof g_partVS, nullptr, &partVS)) ||
        FAILED(dev->CreatePixelShader(g_partPS, sizeof g_partPS, nullptr, &partPS)) ||
        FAILED(dev->CreateVertexShader(g_pxVS, sizeof g_pxVS, nullptr, &pxVS)) ||
        FAILED(dev->CreatePixelShader(g_pxPS, sizeof g_pxPS, nullptr, &pxPS)))
        return false;

    auto inst = [](UINT idx, UINT off) {
        return D3D11_INPUT_ELEMENT_DESC{ "TEXCOORD", idx, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, off, D3D11_INPUT_PER_INSTANCE_DATA, 1 };
    };
    D3D11_INPUT_ELEMENT_DESC ball[] = { inst(0, 0), inst(1, 16), inst(2, 32) };
    D3D11_INPUT_ELEMENT_DESC part[] = { inst(0, 0) };
    D3D11_INPUT_ELEMENT_DESC px[] = { inst(0, 0), inst(1, 16) };
    if (FAILED(dev->CreateInputLayout(ball, 3, g_ballVS, sizeof g_ballVS, &ballIL)) ||
        FAILED(dev->CreateInputLayout(part, 1, g_partVS, sizeof g_partVS, &partIL)) ||
        FAILED(dev->CreateInputLayout(px, 2, g_pxVS, sizeof g_pxVS, &pxIL)))
        return false;

    D3D11_BUFFER_DESC bd{};
    bd.ByteWidth = sizeof(Globals);
    bd.Usage = D3D11_USAGE_DYNAMIC;
    bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (FAILED(dev->CreateBuffer(&bd, nullptr, &cb))) return false;

    // gl.blendFunc(ONE, ONE_MINUS_SRC_ALPHA)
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

bool GridRenderer::makeGrid(GridTex& g, int W, int H) {
    g = GridTex{};
    D3D11_TEXTURE2D_DESC td{};
    td.Width = UINT(W);
    td.Height = UINT(H);
    td.MipLevels = 1;
    td.ArraySize = 1;
    td.Format = DXGI_FORMAT_R8_UNORM;
    td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_DEFAULT;
    td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    for (int k = 0; k < 3; k++) {
        if (FAILED(dev->CreateTexture2D(&td, nullptr, &g.tex[k])) ||
            FAILED(dev->CreateShaderResourceView(g.tex[k].Get(), nullptr, &g.srv[k])))
            return false;
    }
    g.W = W;
    g.H = H;
    return true;
}

void GridRenderer::uploadGrid(GridTex& g, int k, const uint8_t* data) {
    if (!data || !g.tex[k]) return;
    ctx->UpdateSubresource(g.tex[k].Get(), 0, nullptr, data, UINT(g.W), UINT(g.W * g.H));
}

bool GridRenderer::fill(Dyn& d, const void* data, UINT bytes) {
    if (bytes > d.cap) {
        UINT cap = 64 * 1024;
        while (cap < bytes) cap <<= 1;
        D3D11_BUFFER_DESC bd{};
        bd.ByteWidth = cap;
        bd.Usage = D3D11_USAGE_DYNAMIC;
        bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        d.buf.Reset();
        d.cap = 0;
        if (FAILED(dev->CreateBuffer(&bd, nullptr, &d.buf))) return false;
        d.cap = cap;
    }
    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(ctx->Map(d.buf.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return false;
    memcpy(m.pData, data, bytes);
    ctx->Unmap(d.buf.Get(), 0);
    return true;
}

void GridRenderer::drawBalls(const FrameIn& f, int first, int count) {
    if (count <= 0) return;
    const UINT stride = 48, off = UINT(first) * 48;
    ID3D11Buffer* b = ballBuf.buf.Get();
    ctx->IASetInputLayout(ballIL.Get());
    ctx->IASetVertexBuffers(0, 1, &b, &stride, &off);
    ctx->VSSetShader(ballVS.Get(), nullptr, 0);
    ctx->PSSetShader(ballPS.Get(), nullptr, 0);
    ctx->DrawInstanced(4, UINT(count), 0, 0);
}

void GridRenderer::draw(GridTex& g, const FrameIn& f) {
    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(ctx->Map(cb.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return;
    Globals gl{ f.viewW, f.viewH, float(g.W), float(g.H), f.cell, f.time, f.scale, f.fade, f.dim, {} };
    memcpy(m.pData, &gl, sizeof gl);
    ctx->Unmap(cb.Get(), 0);

    ctx->RSSetViewports(1, &f.vp);
    ctx->RSSetState(rs.Get());
    const float bf[4] = {};
    ctx->OMSetBlendState(blend.Get(), bf, 0xffffffff);
    ID3D11Buffer* cbs[] = { cb.Get() };
    ctx->VSSetConstantBuffers(0, 1, cbs);
    ctx->PSSetConstantBuffers(0, 1, cbs);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);

    const bool haveBalls = f.nBalls > 0 && fill(ballBuf, f.balls, UINT(f.nBalls) * 48);
    if (haveBalls) drawBalls(f, 0, f.nUnder);        // standing balls go under the snow: what sticks to them is on top

    ID3D11ShaderResourceView* srvs[] = { g.srv[0].Get(), g.srv[1].Get(), g.srv[2].Get() };
    ctx->PSSetShaderResources(0, 3, srvs);
    ctx->IASetInputLayout(nullptr);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->VSSetShader(gridVS.Get(), nullptr, 0);
    ctx->PSSetShader(gridPS.Get(), nullptr, 0);
    ctx->Draw(3, 0);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);

    if (f.nParts > 0 && fill(partBuf, f.parts, UINT(f.nParts) * 16)) {
        const UINT stride = 16, off = 0;
        ID3D11Buffer* b = partBuf.buf.Get();
        ctx->IASetInputLayout(partIL.Get());
        ctx->IASetVertexBuffers(0, 1, &b, &stride, &off);
        ctx->VSSetShader(partVS.Get(), nullptr, 0);
        ctx->PSSetShader(partPS.Get(), nullptr, 0);
        ctx->DrawInstanced(4, UINT(f.nParts), 0, 0);
    }

    if (haveBalls && f.nBalls > f.nUnder) drawBalls(f, f.nUnder, f.nBalls - f.nUnder);

    if (f.nPx > 0 && fill(pxBuf, f.px, UINT(f.nPx) * 32)) {
        const UINT stride = 32, off = 0;
        ID3D11Buffer* b = pxBuf.buf.Get();
        ctx->IASetInputLayout(pxIL.Get());
        ctx->IASetVertexBuffers(0, 1, &b, &stride, &off);
        ctx->VSSetShader(pxVS.Get(), nullptr, 0);
        ctx->PSSetShader(pxPS.Get(), nullptr, 0);
        ctx->DrawInstanced(4, UINT(f.nPx), 0, 0);
    }
}
