// Lapa's own shared C++ world, rendered over the physical virtual desktop with DirectComposition.
#include "api.h"
#include "sim.h"
#include "renderer.h"
#include "sound.h"
#include "core.h"
#include "render.h"
#include <memory>
#include <unordered_map>

#include <windows.h>
#include <dcomp.h>
#include <dwmapi.h>
#include <dxgi1_2.h>
#include <shellscalingapi.h>

#include <algorithm>
#include <cmath>
#include <atomic>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <thread>
#include <vector>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "dcomp.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "shcore.lib")

SnowCore g_core;

namespace {
constexpr float kCell = 3;       // the snow core's cell, points
constexpr float kCorner = 8;     // Windows 11 window corner radius, points
int g_slot = -1;                 // the core simulation the bridge has selected
void Select(int slot) { if (slot != g_slot) { g_core.select(slot); g_slot = slot; } }

// One monitor: Lapa's shared world spans them all, the core's snow is one simulation per monitor (in its points).
struct Screen {
    RECT mon{}, work{};
    int floorPx = 0;
    float scale = 1;
    int slot = -1;
    GridTex grid;
    bool upload = true;
    float wPt = 0, hPt = 0;
    int W = 0, H = 0;
};
struct Win {
    uintptr_t id;
    RECT r;
    bool shown;
};

struct Stage {
    std::thread thread;
    std::mutex m;                       // guards the settings and stats below
    std::condition_variable readyCv;
    bool ready = false, ok = false;
    std::atomic<bool> quit{ false };

    int mode = LP_NORMAL;
    bool snowing = true, visible = true, clearReq = false, visitors = true;
    bool cfgDirty = true;
    bool focus=false,sound=false;
    bool snowballsBurstOnCursor=true;
    bool hidden = false;                // a full-screen app is in front
    LpStats stats{};

    HWND hwnd = nullptr;
    int vx = 0, vy = 0, vw = 0, vh = 0; // the virtual screen, pixels
    bool resize = false;
    ComPtr<ID3D11Device> dev;
    ComPtr<ID3D11DeviceContext> ctx;
    ComPtr<IDXGISwapChain1> swap;
    ComPtr<ID3D11RenderTargetView> rtv;
    ComPtr<IDCompositionDevice> dcomp;
    ComPtr<IDCompositionTarget> target;
    ComPtr<IDCompositionVisual> visual;
    Renderer renderer;
    GridRenderer grid;
    int nextSlot = 1;
    std::vector<Screen> screens;
    std::unique_ptr<Sim> sim;
    Sound audio;
    float fade = 1;
};

Stage* g_stage = nullptr;
std::mutex g_api;                       // one overlay at a time
std::atomic<bool> g_catch{ false };     // mitten mode: the overlay takes the mouse

void ReadVirtualScreen(Stage* s) {
    s->vx = GetSystemMetrics(SM_XVIRTUALSCREEN);
    s->vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
    s->vw = std::max(1, GetSystemMetrics(SM_CXVIRTUALSCREEN));
    s->vh = std::max(1, GetSystemMetrics(SM_CYVIRTUALSCREEN));
}

// MARK: - Monitors

struct MonInfo { RECT mon, work; float scale; };

BOOL CALLBACK GatherMonitor(HMONITOR h, HDC, LPRECT, LPARAM p) {
    auto& out = *reinterpret_cast<std::vector<MonInfo>*>(p);
    MONITORINFO mi{ sizeof mi };
    if (!GetMonitorInfoW(h, &mi)) return TRUE;
    UINT dx = 96, dy = 96;
    if (FAILED(GetDpiForMonitor(h, MDT_EFFECTIVE_DPI, &dx, &dy))) dx = 96;
    out.push_back({ mi.rcMonitor, mi.rcWork, std::clamp(float(dx) / 96.0f, 1.0f, 4.0f) });
    return TRUE;
}

bool DemoMode() {
    wchar_t value[8];return GetEnvironmentVariableW(L"LAPA_DEMO",value,8)>0;
}

// The snow core snows and settles; its own falling flakes stay on, its people are off (Lapa's visitors are drawn instead).
void ApplySettings(bool snowing, int mode) {
    g_core.set(SG_WEATHER, float(mode));
    g_core.set(SG_SNOWING, snowing ? 1.0f : 0.0f);
    g_core.set(SG_OWN_FLAKES, 0);
    // The drift size (settings.depth): medium normally, «huge» banks in a blizzard - with hollows to tunnel.
    g_core.set(2, mode == 2 ? 3.0f : 1.0f);
    g_core.set(SG_PEOPLE, 0);
}

void SyncScreens(Stage* s) {
    std::vector<MonInfo> mons;
    EnumDisplayMonitors(nullptr,nullptr,GatherMonitor,reinterpret_cast<LPARAM>(&mons));
    std::sort(mons.begin(),mons.end(),[](const MonInfo& a,const MonInfo& b) {
        return a.mon.left==b.mon.left?a.mon.top<b.mon.top:a.mon.left<b.mon.left;
    });
    int mode; bool snowing;
    { std::lock_guard<std::mutex> lk(s->m); mode = s->mode; snowing = s->snowing; }
    std::vector<Monitor> world;
    std::vector<Screen> next;
    for(const auto& mi:mons) {
        const bool bottom=mi.work.bottom<mi.mon.bottom && mi.work.left==mi.mon.left && mi.work.right==mi.mon.right;
        const int floorPx=bottom?mi.work.bottom:mi.mon.bottom;
        RECT r=mi.mon;OffsetRect(&r,-s->vx,-s->vy);
        world.push_back({r,float(floorPx-s->vy),mi.scale});
        // A monitor that stayed keeps its snow; a new one starts a fresh core simulation.
        auto it=std::find_if(s->screens.begin(),s->screens.end(),[&](const Screen& sc) {
            return EqualRect(&sc.mon,&mi.mon) && sc.scale==mi.scale && sc.floorPx==floorPx;
        });
        if(it!=s->screens.end()) {
            it->work=mi.work;
            next.push_back(std::move(*it));
            s->screens.erase(it);
            continue;
        }
        Screen sc;sc.mon=mi.mon;sc.work=mi.work;sc.scale=mi.scale;sc.floorPx=floorPx;
        sc.slot=s->nextSlot++;
        sc.wPt=float(mi.mon.right-mi.mon.left)/sc.scale;
        sc.hPt=float(floorPx-mi.mon.top)/sc.scale;
        Select(sc.slot);
        ApplySettings(snowing,mode);
        g_core.init(sc.wPt,sc.hPt,kCell);
        sc.W=g_core.dim(0);sc.H=g_core.dim(1);
        if(!s->grid.makeGrid(sc.grid,sc.W,sc.H)) {g_core.free_();continue;}
        sc.upload=true;
        next.push_back(std::move(sc));
    }
    for(Screen& gone:s->screens) {Select(gone.slot);g_core.free_();}
    s->screens=std::move(next);
    if(s->sim) {s->sim->setBounds(s->vw,s->vh);s->sim->setMonitors(world);}
}

// The core's pile under a column: from the ledge's row upwards while there is snow (gaps of 2 allowed).
int PileTop(const uint8_t* snow, int W, int H, int c, int row) {
    if (!snow || c < 0 || c >= W) return row;
    int top = row, gap = 0;
    for (int y = std::min(row, H) - 1; y >= 0 && row - y <= 250; --y) {
        if (snow[size_t(y) * size_t(W) + size_t(c)]) { top = y; gap = 0; }
        else if (++gap > 2) break;
    }
    return top;
}

const Screen* ScreenAt(const Stage* s, float x, float base) {
    const float sx = x + float(s->vx), sy = base + float(s->vy) - 1;
    for (const Screen& sc : s->screens)
        if (sx >= float(sc.mon.left) && sx < float(sc.mon.right) && sy >= float(sc.mon.top) - 2 && sy <= float(sc.floorPx) + 2)
            return &sc;
    return nullptr;
}

// Lapa's ledges get their heights from the core's grid, every frame.
void CopyHeights(Stage* s) {
    for (const Screen& sc : s->screens) {
        Select(sc.slot);
        const uint8_t* snow = reinterpret_cast<const uint8_t*>(g_core.ptr(0));
        const float cellPx = kCell * sc.scale;
        for (Ledge& l : s->sim->ledges) {
            const float sy = l.top + float(s->vy);
            if (sy < float(sc.mon.top) - 2 || sy > float(sc.floorPx) + 2) continue;
            const int row = l.floor ? sc.H : int(std::lround((sy - float(sc.mon.top)) / cellPx));
            for (size_t i = 0; i < l.h.size(); ++i) {
                const float sx = l.left + (float(i) + 0.5f) * Sim::COL + float(s->vx);
                if (sx < float(sc.mon.left) || sx >= float(sc.mon.right)) continue;
                const int c = int((sx - float(sc.mon.left)) / cellPx);
                l.h[i] = float(row - PileTop(snow, sc.W, sc.H, c, row)) * cellPx;
            }
        }
    }
}

// What people dig and drop goes into the core's grid, one cell at a time; fractions wait in a small purse.
struct CoreSink : SnowSink {
    Stage* s = nullptr;
    std::unordered_map<int64_t, float> purse;
    float change(float x, float base, float delta) override {
        const Screen* sc = ScreenAt(s, x, base);
        if (!sc) return 0;
        const float cellPx = kCell * sc->scale;
        const float xp = (x + float(s->vx) - float(sc->mon.left)) / sc->scale;
        const float yp = std::min((base + float(s->vy) - float(sc->mon.top)) / sc->scale, sc->hPt - 0.5f);
        const int col = int(xp / kCell);
        const int64_t key = (int64_t(sc->slot) << 32) ^ (int64_t(int(yp / kCell)) << 16) ^ int64_t(col);
        float& p = purse[key];
        p += delta * Sim::COL / (cellPx * cellPx);
        int n = int(p);
        if (n == 0) return delta;
        p -= float(n);
        Select(sc->slot);
        if (n > 0) for (int k = 0; k < n; ++k) g_core.drop(xp, yp);
        else g_core.dig(xp, yp, -n);
        return delta;
    }
    float carve(float x0, float base, float w, float h) override {
        const Screen* sc = ScreenAt(s, x0 + w * 0.5f, base);
        if (!sc || !g_core.carve) return 0;
        Select(sc->slot);
        const float k = 1.0f / sc->scale;
        const float xp = (x0 + float(s->vx) - float(sc->mon.left)) * k;
        const float yp = std::min((base + float(s->vy) - float(sc->mon.top)) * k, sc->hPt);
        const float cellPx = kCell * sc->scale;
        return float(g_core.carve(xp, yp, w * k, h * k)) * cellPx * cellPx;
    }
};
CoreSink g_sink;

// MARK: - Windows

struct Gather {
    HWND self;
    std::vector<Win> wins;
};

BOOL CALLBACK GatherWindow(HWND w, LPARAM p) {
    Gather& g = *reinterpret_cast<Gather*>(p);
    if (w == g.self || !IsWindowVisible(w)) return TRUE;
    const LONG_PTR ex = GetWindowLongPtrW(w, GWL_EXSTYLE), st = GetWindowLongPtrW(w, GWL_STYLE);
    if (ex & (WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW)) return TRUE;   // overlays, tooltips, menus
    wchar_t cls[64] = {};
    GetClassNameW(w, cls, 64);
    if (!wcscmp(cls, L"Progman") || !wcscmp(cls, L"WorkerW") || !wcscmp(cls, L"Shell_TrayWnd") ||
        !wcscmp(cls, L"Shell_SecondaryTrayWnd"))
        return TRUE;
    const bool framed = (st & WS_CAPTION) == WS_CAPTION || (st & WS_THICKFRAME);
    // A frameless layered window is usually an invisible helper, not something that hides the snow.
    if (!framed && (ex & WS_EX_LAYERED)) return TRUE;

    // Lapa: minimising removes support, just like closing. Only virtual-desktop cloaking keeps a stash.
    if (IsIconic(w)) return TRUE;
    int cloaked = 0;
    DwmGetWindowAttribute(w, DWMWA_CLOAKED, &cloaked, sizeof cloaked);
    const bool shown = !cloaked;
    if (!shown && !framed) return TRUE;

    RECT r{};
    if (shown) {
        if (FAILED(DwmGetWindowAttribute(w, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof r))) GetWindowRect(w, &r);
        if (r.right - r.left < 2 || r.bottom - r.top < 2) return TRUE;
    }
    g.wins.push_back({ reinterpret_cast<uintptr_t>(w), r, shown });
    return TRUE;
}

// Overlay.updateWindows through the bridge, for one monitor: windows front to back in its points.
void FeedCore(const Screen& sc, const std::vector<Win>& wins, float dt) {
    const float k = 1.0f / sc.scale;
    g_core.winBegin();
    for (const Win& w : wins)
        g_core.winAdd(int32_t(w.id), float(w.r.left - sc.mon.left) * k, float(w.r.top - sc.mon.top) * k,
                      float(w.r.right - w.r.left) * k, float(w.r.bottom - w.r.top) * k, w.shown ? 1 : 0);
    g_core.winEnd(0, kCorner, 0, 0, -1, 0, dt);
}

void FeedWindows(Stage* s,const std::vector<Win>& wins,float dt) {
    std::vector<WinInfo> input;
    for(const Win& w:wins) {
        if(!w.shown) continue;
        RECT r=w.r;OffsetRect(&r,-s->vx,-s->vy);
        input.push_back({reinterpret_cast<HWND>(w.id),r,r.top>0});
    }
    std::vector<RECT> floors;
    for(const Screen& sc:s->screens) {
        RECT r=sc.mon;r.bottom=sc.floorPx;OffsetRect(&r,-s->vx,-s->vy);floors.push_back(r);
    }
    s->sim->setWindows(input,floors,dt);
}

// Full-screen games, videos and presentations get a clear screen: the foreground window covers its whole monitor.
// (SHQueryUserNotificationState can't be used: the overlay itself would count as a full-screen app.)
bool FullScreenAppInFront(HWND self) {
    HWND fg = GetForegroundWindow();
    if (!fg || fg == self) return false;
    wchar_t cls[64] = {};
    GetClassNameW(fg, cls, 64);
    if (!wcscmp(cls, L"Progman") || !wcscmp(cls, L"WorkerW") || !wcscmp(cls, L"Shell_TrayWnd")) return false;
    RECT r;
    if (!GetWindowRect(fg, &r)) return false;
    MONITORINFO mi{ sizeof mi };
    if (!GetMonitorInfoW(MonitorFromWindow(fg, MONITOR_DEFAULTTONEAREST), &mi)) return false;
    return r.left <= mi.rcMonitor.left && r.top <= mi.rcMonitor.top && r.right >= mi.rcMonitor.right && r.bottom >= mi.rcMonitor.bottom;
}

// MARK: - Window and graphics

LRESULT CALLBACK WndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_HOTKEY:
        if(wp==1 && g_stage) {std::lock_guard<std::mutex> lock(g_stage->m);g_stage->visible=!g_stage->visible;}
        return 0;
    case WM_NCHITTEST: return g_catch ? HTCLIENT : HTTRANSPARENT;
    case WM_DISPLAYCHANGE:
    case WM_DPICHANGED:
        if (g_stage) g_stage->resize = true;
        return 0;
    case WM_SETTINGCHANGE:              // the taskbar moved or started hiding
        if (g_stage) g_stage->resize = true;
        break;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: ValidateRect(h, nullptr); return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

bool CreateTarget(Stage* s) {
    ComPtr<ID3D11Texture2D> back;
    return SUCCEEDED(s->swap->GetBuffer(0, IID_PPV_ARGS(&back))) &&
           SUCCEEDED(s->dev->CreateRenderTargetView(back.Get(), nullptr, &s->rtv));
}

bool InitGraphics(Stage* s) {
    const UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0 };
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, levels, 2, D3D11_SDK_VERSION, &s->dev, nullptr, &s->ctx)) &&
        FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, flags, levels, 2, D3D11_SDK_VERSION, &s->dev, nullptr, &s->ctx)))
        return false;
    ComPtr<IDXGIDevice> dxgiDev;
    ComPtr<IDXGIAdapter> adapter;
    ComPtr<IDXGIFactory2> factory;
    if (FAILED(s->dev.As(&dxgiDev)) || FAILED(dxgiDev->GetAdapter(&adapter)) || FAILED(adapter->GetParent(IID_PPV_ARGS(&factory)))) return false;
    DXGI_SWAP_CHAIN_DESC1 sd{};
    sd.Width = UINT(s->vw);
    sd.Height = UINT(s->vh);
    sd.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    sd.SampleDesc.Count = 1;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.BufferCount = 2;
    sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
    sd.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
    if (FAILED(factory->CreateSwapChainForComposition(s->dev.Get(), &sd, nullptr, &s->swap))) return false;
    if (!CreateTarget(s)) return false;
    if (FAILED(DCompositionCreateDevice(dxgiDev.Get(), IID_PPV_ARGS(&s->dcomp)))) return false;
    if (FAILED(s->dcomp->CreateTargetForHwnd(s->hwnd, TRUE, &s->target))) return false;
    if (FAILED(s->dcomp->CreateVisual(&s->visual))) return false;
    s->visual->SetContent(s->swap.Get());
    s->target->SetRoot(s->visual.Get());
    s->dcomp->Commit();
    return s->renderer.init(s->dev.Get(), s->ctx.Get()) && s->grid.init(s->dev.Get(), s->ctx.Get());
}

void Resize(Stage* s) {
    s->resize = false;
    const int ow = s->vw, oh = s->vh, ox = s->vx, oy = s->vy;
    ReadVirtualScreen(s);
    if (ow != s->vw || oh != s->vh || ox != s->vx || oy != s->vy) {
        SetWindowPos(s->hwnd, HWND_TOPMOST, s->vx, s->vy, s->vw, s->vh, SWP_NOACTIVATE);
        s->ctx->OMSetRenderTargets(0, nullptr, nullptr);
        s->rtv.Reset();
        s->ctx->Flush();
        if (FAILED(s->swap->ResizeBuffers(0, UINT(s->vw), UINT(s->vh), DXGI_FORMAT_UNKNOWN, 0)) || !CreateTarget(s)) {
            s->quit = true;
            return;
        }
        s->dcomp->Commit();
    }
    SyncScreens(s);
}

void SetCatch(HWND h, bool on) {
    if (g_catch == on) return;
    g_catch = on;
    LONG_PTR ex = GetWindowLongPtrW(h, GWL_EXSTYLE);
    ex = on ? (ex & ~LONG_PTR(WS_EX_TRANSPARENT)) : (ex | WS_EX_TRANSPARENT);
    SetWindowLongPtrW(h, GWL_EXSTYLE, ex);
}

// MARK: - The loop

void Run(Stage* s) {
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    ReadVirtualScreen(s);
    WNDCLASSEXW wc{ sizeof wc };
    wc.lpfnWndProc = WndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"LapaOverlay";
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    RegisterClassExW(&wc);
    // Layered + transparent: every click and the mouse wheel go to the window underneath (except in mitten mode).
    s->hwnd = CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST |
                                  WS_EX_LAYERED | WS_EX_TRANSPARENT,
                              L"LapaOverlay", L"Lapa", WS_POPUP, s->vx, s->vy, s->vw, s->vh,
                              nullptr, nullptr, wc.hInstance, nullptr);
    g_catch = false;
    if (s->hwnd) {
        SetLayeredWindowAttributes(s->hwnd, 0, 255, LWA_ALPHA);
        // Tells the shell this monitor-sized topmost window is not a full-screen app, so the taskbar stays put and
        // notifications are not held back while Lapa runs.
        SetPropW(s->hwnd, L"NonRudeHWND", reinterpret_cast<HANDLE>(TRUE));
    }
    const bool good = s->hwnd && g_core.load() && InitGraphics(s);
    if (good) {
        s->sim=std::make_unique<Sim>(s->vw,s->vh);
        s->sim->demo=DemoMode();
        g_sink.s=s;
        s->sim->sink=&g_sink;
        RegisterHotKey(s->hwnd,1,MOD_CONTROL|MOD_ALT|MOD_NOREPEAT,'S');
        SyncScreens(s);
        const float clear[4] = { 0, 0, 0, 0 };
        s->ctx->ClearRenderTargetView(s->rtv.Get(), clear);
        s->swap->Present(0, 0);
        s->dcomp->Commit();
        ShowWindow(s->hwnd, SW_SHOWNOACTIVATE);
    }
    {
        std::lock_guard<std::mutex> lk(s->m);
        s->ready = true;
        s->ok = good;
    }
    s->readyCv.notify_all();

    LARGE_INTEGER freq, last, now, start;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&last);
    start = last;
    float surveyT = 1, slowT = 0, statT = 0, monT = 0;
    bool shown = true, blank = false;

    std::vector<Win> wins;
    // LAPA_PROFILE set: every 5 s, where the frame time goes goes to %TEMP%\lapa_profile.txt.
    wchar_t profBuf[8];
    const bool profile = GetEnvironmentVariableW(L"LAPA_PROFILE", profBuf, 8) > 0;
    double prof[6] = {}; // survey, simulation, spare, draw, present/wait, frames
    float profT = 0;
    auto clock = [&] { LARGE_INTEGER q; QueryPerformanceCounter(&q); return double(q.QuadPart) / double(freq.QuadPart); };
    // Cap rendering at 60 Hz, including on 144/240 Hz monitors.
    HANDLE pace = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    double nextFrame = clock();
    while (good && !s->quit) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
        if (s->quit) break;
        if (s->resize) Resize(s);
        if (s->quit) break;

        QueryPerformanceCounter(&now);
        float dt = float(double(now.QuadPart - last.QuadPart) / double(freq.QuadPart));
        last = now;
        if (dt > 0.1f) dt = 0.1f;
        const float time = float(double(now.QuadPart - start.QuadPart) / double(freq.QuadPart));

        bool visible, clearReq, cfgDirty, snowing, visitors,focus,sound,snowballsBurstOnCursor;
        int mode;
        {
            std::lock_guard<std::mutex> lk(s->m);
            visible = s->visible;
            clearReq = s->clearReq; s->clearReq = false;
            cfgDirty = s->cfgDirty; s->cfgDirty = false;
            snowing = s->snowing; visitors = s->visitors; mode = s->mode;focus=s->focus;sound=s->sound;
            snowballsBurstOnCursor=s->snowballsBurstOnCursor;
        }
        if (visible != shown) {
            ShowWindow(s->hwnd, visible ? SW_SHOWNOACTIVATE : SW_HIDE);
            shown = visible;
        }
        if (!visible) {
            SetCatch(s->hwnd, false);
            if (cfgDirty) { std::lock_guard<std::mutex> lk(s->m); s->cfgDirty = true; }
            Sleep(100);
            continue;
        }

        surveyT += dt;
        slowT += dt;
        statT += dt;
        monT += dt;
        if (monT >= 2) { monT = 0; SyncScreens(s); }    // a monitor's scaling changed, or one came or went
        if (slowT >= 0.5f) {
            slowT = 0;
            const bool full = FullScreenAppInFront(s->hwnd);
            {
                std::lock_guard<std::mutex> lk(s->m);
                s->hidden = full;
            }
            // Other topmost windows can slip above; put the overlay back on top.
            SetWindowPos(s->hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        }
        bool hidden;
        {
            std::lock_guard<std::mutex> lk(s->m);
            hidden = s->hidden;
        }
        s->fade = std::clamp(s->fade + (hidden ? -dt : dt) / 0.3f, 0.0f, 1.0f);

        const bool survey = surveyT >= 0.05f;
        if (survey) {
            Gather g{ s->hwnd, {} };
            EnumWindows(GatherWindow, reinterpret_cast<LPARAM>(&g));
            wins = std::move(g.wins);
        }

        POINT cur{};
        const bool haveCursor = GetCursorPos(&cur) != 0 && !hidden;
        const bool ctrl = GetAsyncKeyState(VK_CONTROL) & 0x8000, alt = GetAsyncKeyState(VK_MENU) & 0x8000;
        const bool shift = GetAsyncKeyState(VK_SHIFT) & 0x8000;
        const bool win = (GetAsyncKeyState(VK_LWIN) | GetAsyncKeyState(VK_RWIN)) & 0x8000;
        const bool key = ctrl && alt && !shift && !win;
        const int btn = GetSystemMetrics(SM_SWAPBUTTON) ? VK_RBUTTON : VK_LBUTTON;
        const bool down = (GetAsyncKeyState(btn) & 0x8000) != 0;

        const bool idle = s->fade <= 0;
        if (!idle) {
            const float clear[4] = { 0, 0, 0, 0 };
            s->ctx->ClearRenderTargetView(s->rtv.Get(), clear);
            ID3D11RenderTargetView* rtv = s->rtv.Get();
            s->ctx->OMSetRenderTargets(1, &rtv, nullptr);
        }
        double t0=profile?clock():0;
        if(survey) FeedWindows(s,wins,surveyT);
        if(profile) {double t1=clock();prof[0]+=t1-t0;t0=t1;}
        Sim& sim=*s->sim;
        sim.mode=mode;sim.snowing=snowing;sim.visitors=visitors;sim.focus=focus;
        sim.snowballsBurstOnCursor=snowballsBurstOnCursor;
        if(clearReq) sim.clear();
        int coreFlakes=0;
        std::vector<int> stepFlags;
        for(Screen& sc:s->screens) {
            Select(sc.slot);
            if(cfgDirty) ApplySettings(snowing,mode);
            if(clearReq) g_core.action(SG_SHOVEL);
            if(survey) FeedCore(sc,wins,surveyT);
            const bool inside=haveCursor && PtInRect(&sc.mon,cur);
            // Overlay.swift points the cursor a little into the arrow (+3, +5).
            g_core.cursor(float(cur.x-sc.mon.left)/sc.scale+3,float(cur.y-sc.mon.top)/sc.scale+5,inside?1:0);
            g_core.hands(0,0);                  // the mitten is Lapa's (it scoops through the sink)
            const int flags=g_core.step(dt,1);
            stepFlags.push_back(flags);
            for(int k=0;k<3;k++) {
                if(!sc.upload && !(flags&(1<<k))) continue;
                s->grid.uploadGrid(sc.grid,k,reinterpret_cast<const uint8_t*>(g_core.ptr(k)));
            }
            sc.upload=false;
            coreFlakes+=g_core.count(0);
        }
        CopyHeights(s);
        RECT foreground{};
        if(focus && GetWindowRect(GetForegroundWindow(),&foreground)) OffsetRect(&foreground,-s->vx,-s->vy);
        sim.focusRect=foreground;
        SYSTEMTIME local;GetLocalTime(&local);wchar_t ny[8];
        sim.localClock(local.wHour,(local.wMonth==1 && local.wDay==1 && local.wHour==0 && local.wMinute==0)
            || GetEnvironmentVariableW(L"LAPA_NEWYEAR",ny,8)>0);
        sim.setCursor(float(cur.x-s->vx),float(cur.y-s->vy),haveCursor);
        sim.hands(key,down);
        // One world steps exactly once, independently of the number of monitors.
        sim.step(dt);
        if(profile) {double t1=clock();prof[1]+=t1-t0;t0=t1;}
        const int flakes=int(sim.flakes.size())+coreFlakes,people=int(sim.people.size());
        if(!idle) {
            // The core's snow per monitor first, then Lapa's visitors, village and snowballs over it.
            for(size_t i=0;i<s->screens.size();++i) {
                Screen& sc=s->screens[i];
                Select(sc.slot);
                FrameIn f{};
                f.nParts=g_core.count(0);f.parts=reinterpret_cast<const float*>(g_core.ptr(3));
                f.nBalls=g_core.count(1);f.nUnder=g_core.count(2);f.balls=reinterpret_cast<const float*>(g_core.ptr(4));
                f.nPx=g_core.count(3);f.px=reinterpret_cast<const float*>(g_core.ptr(5));
                f.viewW=sc.wPt;f.viewH=sc.hPt;f.cell=kCell;f.time=time;f.scale=sc.scale;f.fade=s->fade;
                f.dim=(i<stepFlags.size() && (stepFlags[i]&SG_HANDS))?0.05f:0.0f;
                f.vp={float(sc.mon.left-s->vx),float(sc.mon.top-s->vy),float(sc.mon.right-sc.mon.left),float(sc.floorPx-sc.mon.top),0,1};
                s->grid.draw(sc.grid,f);
            }
            s->renderer.draw(sim,s->rtv.Get(),s->vw,s->vh,s->fade);
        }
        if(profile) prof[3]+=clock()-t0;
        bool fire=false;for(const auto& v:sim.villages) fire=fire||v.flame>0;
        s->audio.update(sound&&!hidden,sim.windSpeed(),fire,sim.crunch,sim.thud);
        sim.crunch=sim.thud=0;
        if (survey) surveyT = 0;
        SetCatch(s->hwnd,key&&!hidden);

        if (statT >= 1) {
            statT = 0;
            const float settled=sim.settled();
            std::lock_guard<std::mutex> lk(s->m);
            s->stats.flakes = flakes;
            s->stats.people = people;
            s->stats.settled = settled;
            s->stats.hidden = hidden ? 1 : 0;
        }

        if (idle) {
            // Nothing to show: present one empty frame, then just keep the simulation ticking slowly.
            if (!blank) {
                const float clear[4] = { 0, 0, 0, 0 };
                s->ctx->ClearRenderTargetView(s->rtv.Get(), clear);
                s->swap->Present(1, 0);
                blank = true;
            }
            Sleep(50);
            continue;
        }
        blank = false;
        const double tp = profile ? clock() : 0;
        if (FAILED(s->swap->Present(1, 0))) Sleep(16);
        nextFrame = std::max(nextFrame + 1.0 / 60.0, clock() - 1.0 / 60.0);
        if (const double wait = nextFrame - clock(); wait > 0.0005) {
            LARGE_INTEGER due;
            due.QuadPart = -LONGLONG(wait * 1e7);      // relative, 100 ns units
            if (pace && SetWaitableTimer(pace, &due, 0, nullptr, nullptr, FALSE)) WaitForSingleObject(pace, 100);
            else Sleep(DWORD(wait * 1000));
        }
        if (profile) {
            prof[4] += clock() - tp;
            prof[5] += 1;
            profT += dt;
            if (profT >= 5) {
                wchar_t path[MAX_PATH];
                if (GetTempPathW(MAX_PATH, path) && wcscat_s(path, L"lapa_profile.txt") == 0) {
                    FILE* fp = nullptr;
                    if (_wfopen_s(&fp, path, L"a") == 0 && fp) {
                        const double n = std::max(1.0, prof[5]);
                        fprintf(fp, "frames %.0f | ms/frame: windows %.2f sim %.2f spare %.2f draw %.2f present %.2f | flakes %d\n",
                                prof[5], prof[0] / n * 1e3, prof[1] / n * 1e3, prof[2] / n * 1e3, prof[3] / n * 1e3,
                                prof[4] / n * 1e3, flakes);
                        const auto& a=sim.audit;
                        fprintf(fp,"audio buffers %d | weather mode %d | monitors %zu | demo %d\n",s->audio.queued(),mode,s->screens.size(),sim.demo);
                        fprintf(fp,"world people %d wind %.2f night %d | cross people %d balls %d flakes %d | blocks %d wood %d rides %d tree %d ornaments %d dig %d angel %d drinks %d hits %d cursorThrows %d | hands people %d balls %d ice %d birds %d carrot %d\n",
                            people,sim.windSpeed(),sim.night,a.crossings,a.ballCrossings,a.flakeCrossings,a.blocks,a.wood,a.rides,a.planted,a.decorated,a.dug,a.angels,a.drinks,a.hits,a.cursorThrows,a.pickedPeople,a.scoops,a.icicleBreaks,a.birdFlights,a.carrots);
                        fprintf(fp,"cursor impacts %d | cursor knockdowns %d | scene scale %.2f | cursor deflections %d | burst on cursor %d\n",a.cursorHits,a.cursorKnockdowns,Sim::SCENE_SCALE,a.cursorDeflections,sim.snowballsBurstOnCursor);
                        fprintf(fp,"weather cursor sweeps %d | settled area %.0f\n",a.flakeSweeps,sim.settled());
                        fclose(fp);
                    }
                }
                for (double& v : prof) v = 0;
                profT = 0;
            }
        }
    }

    if (pace) CloseHandle(pace);
    UnregisterHotKey(s->hwnd,1);
    s->sim.reset();
    for (Screen& sc : s->screens) { Select(sc.slot); g_core.free_(); }
    g_slot = -1;
    s->screens.clear();
    g_catch = false;
    if (s->ctx) { s->ctx->ClearState(); s->ctx->Flush(); }
    s->visual.Reset(); s->target.Reset(); s->dcomp.Reset();
    s->rtv.Reset(); s->swap.Reset();
    if (s->hwnd) {
        RemovePropW(s->hwnd, L"NonRudeHWND");
        DestroyWindow(s->hwnd);
    }
    s->hwnd = nullptr;
}

void StopLocked() {
    if (!g_stage) return;
    g_stage->quit = true;
    if (g_stage->thread.joinable()) g_stage->thread.join();
    delete g_stage;
    g_stage = nullptr;
}

template <class F> void WithStage(F f) {
    std::lock_guard<std::mutex> a(g_api);
    if (!g_stage) return;
    std::lock_guard<std::mutex> lk(g_stage->m);
    f(*g_stage);
}

}

// MARK: - Exports

LP_API int lp_start(int mode, int snowing, int visitors) {
    std::lock_guard<std::mutex> a(g_api);
    StopLocked();
    auto* s = new Stage();
    s->mode = std::clamp(mode, 0, 2);
    s->snowing = snowing != 0;
    s->visitors = visitors != 0;
    g_stage = s;
    s->thread = std::thread(Run, s);
    std::unique_lock<std::mutex> lk(s->m);
    s->readyCv.wait(lk, [s] { return s->ready; });
    const bool ok = s->ok;
    lk.unlock();
    if (!ok) StopLocked();
    return ok ? 1 : 0;
}

LP_API void lp_stop() {
    std::lock_guard<std::mutex> a(g_api);
    StopLocked();
}

LP_API void lp_set_mode(int mode) { WithStage([&](Stage& s) { s.mode = std::clamp(mode, 0, 2); s.cfgDirty = true; }); }
LP_API void lp_set_snowing(int snowing) { WithStage([&](Stage& s) { s.snowing = snowing != 0; s.cfgDirty = true; }); }
LP_API void lp_set_visible(int visible) { WithStage([&](Stage& s) { s.visible = visible != 0; }); }
LP_API void lp_clear() { WithStage([](Stage& s) { s.clearReq = true; }); }
LP_API void lp_set_visitors(int on) { WithStage([&](Stage& s) { s.visitors = on != 0; s.cfgDirty = true; }); }

LP_API int lp_get_stats(LpStats* out) {
    if (!out) return 0;
    std::memset(out, 0, sizeof *out);
    int got = 0;
    WithStage([&](Stage& s) {
        *out = s.stats;
        got = 1;
    });
    return got;
}

LP_API void lp_set_focus(int on) { WithStage([&](Stage& s){s.focus=on!=0;}); }
LP_API void lp_set_sound(int on) { WithStage([&](Stage& s){s.sound=on!=0;}); }
LP_API void lp_set_snowballs_burst_on_cursor(int on) { WithStage([&](Stage& s){s.snowballsBurstOnCursor=on!=0;}); }
LP_API int lp_get_visible() {int visible=0;WithStage([&](Stage& s){visible=s.visible?1:0;});return visible;}
