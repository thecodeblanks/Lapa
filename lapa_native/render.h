#pragma once
// Draws one monitor's frame of the snow core's simulation with Direct3D 11, the way web/site/render.js does with WebGL2:
// standing balls, the voxel grid, falling snow, moving balls, then the little people. Premultiplied alpha.

#include <d3d11.h>
#include <wrl/client.h>

#include <cstdint>

using Microsoft::WRL::ComPtr;

// The snow grid of one monitor, kept on the GPU.
struct GridTex {
    int W = 0, H = 0;
    ComPtr<ID3D11Texture2D> tex[3];               // snow, hardness, hollows
    ComPtr<ID3D11ShaderResourceView> srv[3];
};

struct FrameIn {
    const float* parts; int nParts;            // x, y, size, alpha
    const float* balls; int nBalls, nUnder;    // 12 floats each, standing balls first
    const float* px; int nPx;                  // rect, colour
    float viewW, viewH, cell, time, scale, fade, dim;
    D3D11_VIEWPORT vp;
};

class GridRenderer {
public:
    bool init(ID3D11Device* dev, ID3D11DeviceContext* ctx);
    bool makeGrid(GridTex& g, int W, int H);
    void uploadGrid(GridTex& g, int k, const uint8_t* data);
    void draw(GridTex& g, const FrameIn& f);

private:
    ComPtr<ID3D11Device> dev;
    ComPtr<ID3D11DeviceContext> ctx;
    ComPtr<ID3D11VertexShader> gridVS, ballVS, partVS, pxVS;
    ComPtr<ID3D11PixelShader> gridPS, ballPS, partPS, pxPS;
    ComPtr<ID3D11InputLayout> ballIL, partIL, pxIL;
    ComPtr<ID3D11Buffer> cb;
    ComPtr<ID3D11BlendState> blend;
    ComPtr<ID3D11RasterizerState> rs;

    struct Dyn { ComPtr<ID3D11Buffer> buf; UINT cap = 0; };
    Dyn ballBuf, partBuf, pxBuf;
    bool fill(Dyn& d, const void* data, UINT bytes);
    void drawBalls(const FrameIn& f, int first, int count);
};
