/*
 * vgpu_tear_check.cpp - Automated tear-free frame validator for vgpu3d
 *
 * Renders an alternating full-frame RED/BLUE pattern with a sweeping vertical
 * WHITE bar into a 1280x720 D3D11 window across Flip 2-buf, Flip 3-buf, and
 * Blt swapchains, while concurrently capturing the composited desktop output
 * (via DXGI Desktop Duplication API, with GDI DWM desktop BitBlt fallback)
 * and checking every captured frame for:
 *   1. Horizontal color-split tears (RED and BLUE scanlines in the same frame)
 *   2. Vertical bar shear (white bar X-position shifted across scanlines)
 *   3. Incomplete / black frames (half-written GPU buffers)
 *
 * Exits 0 if 0 torn/sheared/corrupt frames are detected across all modes,
 * non-zero otherwise.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <d3dcompiler.h>
#include <GL/gl.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <math.h>
#include <vector>
#include <atomic>
#include <algorithm>

static LARGE_INTEGER g_qpf;
static double now_ms() {
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return (double)t.QuadPart * 1000.0 / (double)g_qpf.QuadPart;
}

static LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_DESTROY) return 0;
    return DefWindowProcW(h, m, w, l);
}

static HWND make_window(const wchar_t* title, int w, int h) {
    static bool reg = false;
    if (!reg) {
        WNDCLASSW wc = {};
        wc.lpfnWndProc = WndProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"VgpuTearCheckWnd";
        RegisterClassW(&wc);
        reg = true;
    }
    RECT rc = {0, 0, w, h};
    AdjustWindowRect(&rc, WS_OVERLAPPEDWINDOW, FALSE);
    HWND hwnd = CreateWindowExW(WS_EX_TOPMOST, L"VgpuTearCheckWnd", title,
                                WS_OVERLAPPEDWINDOW | WS_VISIBLE,
                                80, 60, rc.right - rc.left, rc.bottom - rc.top,
                                nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    ShowWindow(hwnd, SW_SHOW);
    SetForegroundWindow(hwnd);
    UpdateWindow(hwnd);
    return hwnd;
}

static void pump_msgs(HWND hwnd) {
    MSG msg;
    while (PeekMessageW(&msg, hwnd, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
}

struct TearStats {
    int captured = 0;
    int red_frames = 0;
    int blue_frames = 0;
    int torn_color = 0;
    int torn_shear = 0;
    int corrupt_other = 0;
    const char* capture_method = "none";
};

// Analyze a BGRA8 image buffer of the window's client rect for tearing.
static void analyze_frame(const uint8_t* bgra, int pitch, int w, int h, TearStats& st) {
    if (w < 128 || h < 128) return;
    const int margin_x = w / 20;
    const int margin_y = h / 20;
    const int rows = 32;
    int red_rows = 0, blue_rows = 0, other_rows = 0;
    int first_red_y = -1, first_blue_y = -1;
    int bar_min_x = 1000000, bar_max_x = -1, bar_rows = 0;

    for (int ri = 0; ri < rows; ri++) {
        int y = margin_y + (ri * (h - 2 * margin_y)) / (rows - 1);
        const uint8_t* row = bgra + (size_t)y * pitch;
        int rc = 0, bc = 0, wc = 0, oc = 0;
        long long white_x_sum = 0;
        int samples = 0;
        for (int x = margin_x; x < w - margin_x; x += 4) {
            uint8_t b = row[x * 4 + 0];
            uint8_t g = row[x * 4 + 1];
            uint8_t r = row[x * 4 + 2];
            samples++;
            if (r > 200 && g > 200 && b > 200) {
                wc++;
                white_x_sum += x;
            } else if (r > 180 && g < 80 && b < 80) {
                rc++;
            } else if (b > 180 && g < 80 && r < 80) {
                bc++;
            } else {
                oc++;
            }
        }
        if (samples == 0) continue;
        // Classify dominant row background color (excluding white bar)
        int bg_samples = samples - wc;
        if (bg_samples > 0) {
            if (rc > bg_samples * 8 / 10) {
                red_rows++;
                if (first_red_y < 0) first_red_y = y;
            } else if (bc > bg_samples * 8 / 10) {
                blue_rows++;
                if (first_blue_y < 0) first_blue_y = y;
            } else {
                other_rows++;
            }
        }
        // Track white vertical bar center X (32 px wide -> ~8 samples at stride 4)
        if (wc >= 4) {
            int cx = (int)(white_x_sum / wc);
            if (cx < bar_min_x) bar_min_x = cx;
            if (cx > bar_max_x) bar_max_x = cx;
            bar_rows++;
        }
    }

    st.captured++;
    if (st.captured <= 3) {
        const uint8_t* p1 = bgra + (size_t)(h / 4) * pitch + (size_t)(w / 4) * 4;
        const uint8_t* p2 = bgra + (size_t)(3 * h / 4) * pitch + (size_t)(3 * w / 4) * 4;
        printf("    [SAMPLE #%d] (%dx%d) topL=(R=%u,G=%u,B=%u) botR=(R=%u,G=%u,B=%u) red_rows=%d blue_rows=%d other=%d\n",
               st.captured, w, h, p1[2], p1[1], p1[0], p2[2], p2[1], p2[0], red_rows, blue_rows, other_rows);
    }
    if (red_rows > 0 && blue_rows > 0) {
        st.torn_color++;
        if (st.torn_color <= 5) {
            printf("    [TEAR:COLOR] frame #%d mixed red_rows=%d (y=%d) blue_rows=%d (y=%d)\n",
                   st.captured, red_rows, first_red_y, blue_rows, first_blue_y);
        }
    } else if (other_rows > rows / 4) {
        st.corrupt_other++;
        if (st.corrupt_other <= 5) {
            printf("    [CORRUPT] frame #%d red_rows=%d blue_rows=%d other_rows=%d\n",
                   st.captured, red_rows, blue_rows, other_rows);
        }
    } else {
        if (red_rows > 0) st.red_frames++;
        else if (blue_rows > 0) st.blue_frames++;
        if (bar_rows >= rows / 2 && (bar_max_x - bar_min_x) > 6) {
            st.torn_shear++;
            if (st.torn_shear <= 5) {
                printf("    [TEAR:SHEAR] frame #%d bar_x range=[%d..%d] delta=%d px\n",
                       st.captured, bar_min_x, bar_max_x, bar_max_x - bar_min_x);
            }
        }
    }
}

struct ObserverCtx {
    HWND hwnd;
    std::atomic<bool> stop{false};
    TearStats stats;
};

static bool try_init_dxgi_dup(HWND hwnd, ID3D11Device** outDev, ID3D11DeviceContext** outCtx,
                              IDXGIOutputDuplication** outDup, RECT* outDeskRect) {
    HMONITOR hmon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTOPRIMARY);
    IDXGIFactory1* fac = nullptr;
    if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), (void**)&fac))) return false;
    bool ok = false;
    for (UINT ai = 0; !ok; ai++) {
        IDXGIAdapter1* ad = nullptr;
        if (fac->EnumAdapters1(ai, &ad) == DXGI_ERROR_NOT_FOUND) break;
        for (UINT oi = 0; !ok; oi++) {
            IDXGIOutput* out = nullptr;
            if (ad->EnumOutputs(oi, &out) == DXGI_ERROR_NOT_FOUND) break;
            DXGI_OUTPUT_DESC od = {};
            out->GetDesc(&od);
            if (od.Monitor == hmon || hmon == nullptr) {
                ID3D11Device* d = nullptr;
                ID3D11DeviceContext* c = nullptr;
                D3D_FEATURE_LEVEL fl;
                if (SUCCEEDED(D3D11CreateDevice(ad, D3D_DRIVER_TYPE_UNKNOWN, nullptr, 0,
                                                nullptr, 0, D3D11_SDK_VERSION, &d, &fl, &c))) {
                    IDXGIOutput1* out1 = nullptr;
                    if (SUCCEEDED(out->QueryInterface(__uuidof(IDXGIOutput1), (void**)&out1))) {
                        IDXGIOutputDuplication* dup = nullptr;
                        if (SUCCEEDED(out1->DuplicateOutput(d, &dup))) {
                            *outDev = d; *outCtx = c; *outDup = dup;
                            *outDeskRect = od.DesktopCoordinates;
                            ok = true;
                        }
                        out1->Release();
                    }
                    if (!ok) { c->Release(); d->Release(); }
                }
            }
            out->Release();
        }
        ad->Release();
    }
    fac->Release();
    return ok;
}

static DWORD WINAPI observer_thread(LPVOID param) {
    ObserverCtx* oc = (ObserverCtx*)param;

    // Wait briefly for window to paint first frame
    Sleep(150);

    POINT tl = {0, 0};
    RECT cr = {};
    GetClientRect(oc->hwnd, &cr);
    ClientToScreen(oc->hwnd, &tl);
    int cw = cr.right - cr.left;
    int ch = cr.bottom - cr.top;

    ID3D11Device* dDev = nullptr;
    ID3D11DeviceContext* dCtx = nullptr;
    IDXGIOutputDuplication* dup = nullptr;
    RECT deskRc = {};
    // Use GDI DWM Desktop BitBlt in RDP sessions (DXGI OutputDuplication on
    // the virtual RDP display adapter returns black frames), and DXGI Output
    // Duplication on local console sessions.
    if (!GetSystemMetrics(SM_REMOTESESSION) &&
        try_init_dxgi_dup(oc->hwnd, &dDev, &dCtx, &dup, &deskRc)) {
        oc->stats.capture_method = "DXGI OutputDuplication";
        ID3D11Texture2D* stg = nullptr;
        int ox = tl.x - deskRc.left;
        int oy = tl.y - deskRc.top;
        while (!oc->stop.load(std::memory_order_relaxed)) {
            DXGI_OUTDUPL_FRAME_INFO fi = {};
            IDXGIResource* res = nullptr;
            HRESULT hr = dup->AcquireNextFrame(50, &fi, &res);
            if (hr == DXGI_ERROR_WAIT_TIMEOUT) continue;
            if (FAILED(hr)) break;
            ID3D11Texture2D* tex = nullptr;
            if (SUCCEEDED(res->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&tex))) {
                D3D11_TEXTURE2D_DESC td = {};
                tex->GetDesc(&td);
                int copyW = std::min(cw, (int)td.Width - ox);
                int copyH = std::min(ch, (int)td.Height - oy);
                if (ox >= 0 && oy >= 0 && copyW >= 128 && copyH >= 128) {
                    if (!stg) {
                        D3D11_TEXTURE2D_DESC sd = {};
                        sd.Width = copyW; sd.Height = copyH; sd.MipLevels = 1; sd.ArraySize = 1;
                        sd.Format = td.Format; sd.SampleDesc.Count = 1;
                        sd.Usage = D3D11_USAGE_STAGING; sd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
                        dDev->CreateTexture2D(&sd, nullptr, &stg);
                    }
                    if (stg) {
                        D3D11_BOX box = {(UINT)ox, (UINT)oy, 0, (UINT)(ox + copyW), (UINT)(oy + copyH), 1};
                        dCtx->CopySubresourceRegion(stg, 0, 0, 0, 0, tex, 0, &box);
                        D3D11_MAPPED_SUBRESOURCE m = {};
                        if (SUCCEEDED(dCtx->Map(stg, 0, D3D11_MAP_READ, 0, &m))) {
                            analyze_frame((const uint8_t*)m.pData, (int)m.RowPitch, copyW, copyH, oc->stats);
                            dCtx->Unmap(stg, 0);
                        }
                    }
                }
                tex->Release();
            }
            res->Release();
            dup->ReleaseFrame();
        }
        if (stg) stg->Release();
        dup->Release(); dCtx->Release(); dDev->Release();
        return 0;
    }

    // Fallback: DWM desktop DC BitBlt capture
    oc->stats.capture_method = "GDI DWM Desktop BitBlt";
    HDC screenDC = GetDC(nullptr);
    HDC memDC = CreateCompatibleDC(screenDC);
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = cw;
    bi.bmiHeader.biHeight = -ch;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP dib = CreateDIBSection(memDC, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HGDIOBJ old = SelectObject(memDC, dib);
    while (!oc->stop.load(std::memory_order_relaxed)) {
        if (BitBlt(memDC, 0, 0, cw, ch, screenDC, tl.x, tl.y, SRCCOPY)) {
            analyze_frame((const uint8_t*)bits, cw * 4, cw, ch, oc->stats);
        }
        Sleep(4);
    }
    SelectObject(memDC, old);
    DeleteObject(dib);
    DeleteDC(memDC);
    ReleaseDC(nullptr, screenDC);
    return 0;
}

static int run_mode(ID3D11Device* dev, ID3D11DeviceContext* ctx, IDXGIFactory2* factory,
                    ID3D11VertexShader* vs, ID3D11PixelShader* ps, ID3D11Buffer* cb,
                    const char* label, DXGI_SWAP_EFFECT eff, UINT bufs, UINT syncInterval) {
    const int W = 1280, H = 720;
    HWND hwnd = make_window(L"vgpu_tear_check", W, H);
    DXGI_SWAP_CHAIN_DESC1 scd = {};
    scd.Width = W; scd.Height = H; scd.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    scd.SampleDesc.Count = 1; scd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    scd.BufferCount = bufs; scd.SwapEffect = eff;
    IDXGISwapChain1* sc = nullptr;
    if (FAILED(factory->CreateSwapChainForHwnd(dev, hwnd, &scd, nullptr, nullptr, &sc))) {
        printf("[FAIL] %s: CreateSwapChainForHwnd failed\n", label);
        DestroyWindow(hwnd);
        return 1;
    }
    ID3D11Texture2D* bb = nullptr;
    ID3D11RenderTargetView* rtv = nullptr;
    sc->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&bb);
    dev->CreateRenderTargetView(bb, nullptr, &rtv);
    bb->Release();

    ID3D11RasterizerState* rs = nullptr;
    D3D11_RASTERIZER_DESC rd = {};
    rd.FillMode = D3D11_FILL_SOLID;
    rd.CullMode = D3D11_CULL_NONE;
    dev->CreateRasterizerState(&rd, &rs);

    D3D11_VIEWPORT vp = {0, 0, (float)W, (float)H, 0.0f, 1.0f};
    ObserverCtx oc;
    oc.hwnd = hwnd;
    HANDLE hObs = CreateThread(nullptr, 0, observer_thread, &oc, 0, nullptr);

    double t0 = now_ms();
    int frames = 0;
    while (now_ms() - t0 < 2500.0) {
        bool is_red = (frames & 1) == 0;
        float bg[4] = { is_red ? 0.95f : 0.08f, 0.08f, is_red ? 0.08f : 0.95f, 1.0f };
        ctx->RSSetViewports(1, &vp);
        ctx->RSSetState(rs);
        ctx->OMSetRenderTargets(1, &rtv, nullptr);
        ctx->ClearRenderTargetView(rtv, bg);
        D3D11_MAPPED_SUBRESOURCE m = {};
        if (SUCCEEDED(ctx->Map(cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) {
            float* p = (float*)m.pData;
            p[0] = bg[0]; p[1] = bg[1]; p[2] = bg[2]; p[3] = 1.0f;
            float bar_x = (float)(64 + ((frames * 32) % (W - 160)));
            p[4] = bar_x;
            p[5] = bar_x + 32.0f;
            p[6] = 0.0f;
            p[7] = 0.0f;
            ctx->Unmap(cb, 0);
        }
        ctx->IASetInputLayout(nullptr);
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ctx->VSSetShader(vs, nullptr, 0);
        ctx->PSSetShader(ps, nullptr, 0);
        ctx->PSSetConstantBuffers(0, 1, &cb);
        ctx->Draw(3, 0);
        sc->Present(syncInterval, 0);
        pump_msgs(hwnd);
        frames++;
    }
    if (rs) rs->Release();
    double dt = now_ms() - t0;

    oc.stop.store(true, std::memory_order_relaxed);
    WaitForSingleObject(hObs, 3000);
    CloseHandle(hObs);

    rtv->Release();
    sc->Release();
    DestroyWindow(hwnd);

    int bad = oc.stats.torn_color + oc.stats.torn_shear + oc.stats.corrupt_other;
    bool pass = (oc.stats.captured >= 10) && (bad == 0);
    printf("[%s] %-30s | prod=%6.1f FPS | cap=%3d (%s) | red=%3d blue=%3d | torn_color=%d torn_shear=%d corrupt=%d\n",
           pass ? "PASS" : "FAIL", label, frames / (dt / 1000.0),
           oc.stats.captured, oc.stats.capture_method,
           oc.stats.red_frames, oc.stats.blue_frames,
           oc.stats.torn_color, oc.stats.torn_shear, oc.stats.corrupt_other);
    return pass ? 0 : 1;
}

static int run_gl_mode(const char* label) {
    const int W = 1280, H = 720;
    HWND hwnd = make_window(L"vgpu_tear_check_gl", W, H);
    HDC hdc = GetDC(hwnd);
    PIXELFORMATDESCRIPTOR pfd = {};
    pfd.nSize = sizeof(pfd); pfd.nVersion = 1;
    pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pfd.iPixelType = PFD_TYPE_RGBA; pfd.cColorBits = 32; pfd.cDepthBits = 24;
    int pf = ChoosePixelFormat(hdc, &pfd);
    SetPixelFormat(hdc, pf, &pfd);
    HGLRC rc = wglCreateContext(hdc);
    wglMakeCurrent(hdc, rc);

    ObserverCtx oc;
    oc.hwnd = hwnd;
    HANDLE hObs = CreateThread(nullptr, 0, observer_thread, &oc, 0, nullptr);

    double t0 = now_ms();
    int frames = 0;
    while (now_ms() - t0 < 2500.0) {
        bool is_red = (frames & 1) == 0;
        glViewport(0, 0, W, H);
        glClearColor(is_red ? 0.95f : 0.08f, 0.08f, is_red ? 0.08f : 0.95f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        float bar_x = (float)(64 + ((frames * 32) % (W - 160)));
        float x0 = (bar_x / (float)W) * 2.0f - 1.0f;
        float x1 = ((bar_x + 32.0f) / (float)W) * 2.0f - 1.0f;
        glBegin(GL_TRIANGLES);
        glColor3f(1.0f, 1.0f, 1.0f);
        glVertex2f(x0, -1.0f); glVertex2f(x1, -1.0f); glVertex2f(x1, 1.0f);
        glVertex2f(x0, -1.0f); glVertex2f(x1,  1.0f); glVertex2f(x0, 1.0f);
        glEnd();
        SwapBuffers(hdc);
        pump_msgs(hwnd);
        frames++;
    }
    double dt = now_ms() - t0;

    oc.stop.store(true, std::memory_order_relaxed);
    WaitForSingleObject(hObs, 3000);
    CloseHandle(hObs);

    wglMakeCurrent(nullptr, nullptr);
    wglDeleteContext(rc);
    ReleaseDC(hwnd, hdc);
    DestroyWindow(hwnd);

    int bad = oc.stats.torn_color + oc.stats.torn_shear + oc.stats.corrupt_other;
    bool pass = (oc.stats.captured >= 10) && (bad == 0);
    printf("[%s] %-30s | prod=%6.1f FPS | cap=%3d (%s) | red=%3d blue=%3d | torn_color=%d torn_shear=%d corrupt=%d\n",
           pass ? "PASS" : "FAIL", label, frames / (dt / 1000.0),
           oc.stats.captured, oc.stats.capture_method,
           oc.stats.red_frames, oc.stats.blue_frames,
           oc.stats.torn_color, oc.stats.torn_shear, oc.stats.corrupt_other);
    return pass ? 0 : 1;
}

int main() {
    QueryPerformanceFrequency(&g_qpf);
    SetEnvironmentVariableA("VGPU_TEARCHECK", "1");

    D3D_FEATURE_LEVEL fl;
    ID3D11Device* dev = nullptr;
    ID3D11DeviceContext* ctx = nullptr;
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0,
                                 D3D11_SDK_VERSION, &dev, &fl, &ctx))) {
        printf("D3D11CreateDevice failed\n");
        return 1;
    }
    IDXGIDevice* dxgiDev = nullptr;
    IDXGIAdapter* adapter = nullptr;
    IDXGIFactory2* factory = nullptr;
    dev->QueryInterface(__uuidof(IDXGIDevice), (void**)&dxgiDev);
    dxgiDev->GetAdapter(&adapter);
    adapter->GetParent(__uuidof(IDXGIFactory2), (void**)&factory);

    DXGI_ADAPTER_DESC ad = {};
    adapter->GetDesc(&ad);
    printf("=== vgpu3d Tear-Free Frame Validator ===\nAdapter: %ls  SM_REMOTESESSION=%d\n",
           ad.Description, GetSystemMetrics(SM_REMOTESESSION));

    const char* vs_src =
        "float4 main(uint id : SV_VertexID) : SV_Position {\n"
        "  float2 p = float2((id << 1) & 2, id & 2);\n"
        "  return float4(p * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);\n"
        "}\n";
    const char* ps_src =
        "cbuffer CB : register(b0) { float4 bg; float4 bar; };\n"
        "float4 main(float4 pos : SV_Position) : SV_Target {\n"
        "  if (pos.x >= bar.x && pos.x < bar.y) return float4(1.0, 1.0, 1.0, 1.0);\n"
        "  return bg;\n"
        "}\n";
    ID3DBlob *vsb = nullptr, *psb = nullptr;
    D3DCompile(vs_src, strlen(vs_src), nullptr, nullptr, nullptr, "main", "vs_5_0", 0, 0, &vsb, nullptr);
    D3DCompile(ps_src, strlen(ps_src), nullptr, nullptr, nullptr, "main", "ps_5_0", 0, 0, &psb, nullptr);
    ID3D11VertexShader* vs = nullptr;
    ID3D11PixelShader* ps = nullptr;
    dev->CreateVertexShader(vsb->GetBufferPointer(), vsb->GetBufferSize(), nullptr, &vs);
    dev->CreatePixelShader(psb->GetBufferPointer(), psb->GetBufferSize(), nullptr, &ps);
    vsb->Release(); psb->Release();

    D3D11_BUFFER_DESC cbd = {};
    cbd.ByteWidth = 32; cbd.Usage = D3D11_USAGE_DYNAMIC;
    cbd.BindFlags = D3D11_BIND_CONSTANT_BUFFER; cbd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    ID3D11Buffer* cb = nullptr;
    dev->CreateBuffer(&cbd, nullptr, &cb);

    int fails = 0;
    fails += run_mode(dev, ctx, factory, vs, ps, cb, "FLIP_DISCARD 2buf sync=0", DXGI_SWAP_EFFECT_FLIP_DISCARD, 2, 0);
    fails += run_mode(dev, ctx, factory, vs, ps, cb, "FLIP_DISCARD 3buf sync=0", DXGI_SWAP_EFFECT_FLIP_DISCARD, 3, 0);
    fails += run_mode(dev, ctx, factory, vs, ps, cb, "FLIP_DISCARD 2buf sync=1", DXGI_SWAP_EFFECT_FLIP_DISCARD, 2, 1);
    fails += run_mode(dev, ctx, factory, vs, ps, cb, "DISCARD(Blt) 1buf sync=0", DXGI_SWAP_EFFECT_DISCARD,      1, 0);
    fails += run_gl_mode("OpenGL double-buffered");

    cb->Release(); vs->Release(); ps->Release();
    factory->Release(); adapter->Release(); dxgiDev->Release();
    ctx->Release(); dev->Release();
    printf("=== Summary: %s (%d failures) ===\n", fails == 0 ? "ALL TEAR-FREE" : "TEARING DETECTED", fails);
    return fails ? 1 : 0;
}
