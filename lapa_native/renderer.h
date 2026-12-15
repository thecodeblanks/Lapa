#pragma once
// Draws a Sim with Direct3D 11: one dynamic vertex buffer, one shader pair, premultiplied alpha.

#include <d3d11.h>
#include <wrl/client.h>

#include <vector>

#include "sim.h"

using Microsoft::WRL::ComPtr;

class Renderer {
public:
    bool init(ID3D11Device* dev, ID3D11DeviceContext* ctx);
    // fade 1 = fully shown, 0 = gone.
    void draw(const Sim& sim, ID3D11RenderTargetView* rtv, int pxW, int pxH, float fade);

    struct C3 { float r, g, b; };

private:
    struct Vtx { float x, y, u, v, a, k, r, g, b; };

    ComPtr<ID3D11Device> dev;
    ComPtr<ID3D11DeviceContext> ctx;
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11InputLayout> layout;
    ComPtr<ID3D11Buffer> cb, vb;
    ComPtr<ID3D11BlendState> blend;
    ComPtr<ID3D11RasterizerState> rs;
    UINT vbCap = 0;
    std::vector<Vtx> verts;

    void quad(float x0, float y0, float x1, float y1, float a, float k, C3 c = { 1, 1, 1 });
    void disc(float x, float y, float r, C3 c, float a = 1, float k = 3);
    void snowDisc(float x, float y, float r, float a = 1);
    void seg(float x0, float y0, float x1, float y1, float th, C3 c, float a = 1);
    void tri(float x0, float y0, float x1, float y1, float x2, float y2, C3 c);
    void ledge(const Sim& sim, const Ledge& l);
    void person(const Sim& sim, const Person& p);
    void pixelPerson(const Sim& sim, const Person& p);   // pixfolk.cpp: the pixel look
    void cableCar(const Sim& sim);                       // pixfolk.cpp
    void snowman(const Snowman& s, float scale);
    void village(const Sim& sim, const Village& v);
    void extras(const Sim& sim);
};
