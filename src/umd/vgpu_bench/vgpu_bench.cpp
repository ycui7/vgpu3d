/*
 * vgpu_bench: 6-API (GDI, Win32, OpenGL, DirectX, Vulkan, OpenCL) baseline
 * microbenchmark suite for vgpu3d (2D + 3D + compute + presentation).
 *
 * Cross-compile:
 *   x86_64-w64-mingw32-g++ -O2 -std=c++17 vgpu_bench.cpp -o vgpu_bench.exe \
 *     -static -lgdi32 -luser32 -lmsimg32 -ldwmapi -lopengl32 -ld3d11 -ldxgi \
 *     -ld2d1 -ld3dcompiler_47
 */
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <dwmapi.h>
#include <wingdi.h>
#include <GL/gl.h>
#include <d3d11.h>
#include <dxgi1_5.h>
#include <d3dcompiler.h>
#include <d2d1.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

static LARGE_INTEGER g_qpf;
static inline double now_ms() {
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return (double)t.QuadPart * 1000.0 / (double)g_qpf.QuadPart;
}

struct BenchResult {
    std::string api;
    std::string name;
    double value;
    std::string unit;
    double p50_ms;
    double p95_ms;
    double p99_ms;
    std::string note;
};

static std::vector<BenchResult> g_results;

static void record(const char* api, const char* name, double val, const char* unit,
                   std::vector<double> samples_ms = {}, const char* note = "") {
    double p50 = 0, p95 = 0, p99 = 0;
    if (!samples_ms.empty()) {
        std::sort(samples_ms.begin(), samples_ms.end());
        auto at = [&](double q) {
            size_t idx = (size_t)(q * (samples_ms.size() - 1));
            return samples_ms[std::min(idx, samples_ms.size() - 1)];
        };
        p50 = at(0.50);
        p95 = at(0.95);
        p99 = at(0.99);
    }
    g_results.push_back({api, name, val, unit, p50, p95, p99, note});
    if (!samples_ms.empty()) {
        printf("[%-7s] %-28s : %10.2f %-12s (p50=%.3f p95=%.3f p99=%.3f ms) %s\n",
               api, name, val, unit, p50, p95, p99, note);
    } else {
        printf("[%-7s] %-28s : %10.2f %-12s %s\n", api, name, val, unit, note);
    }
    fflush(stdout);
}

static LRESULT CALLBACK bench_wndproc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_ERASEBKGND) return 1;
    return DefWindowProcW(h, m, w, l);
}

static HWND create_bench_window(const wchar_t* title, int w, int h) {
    static bool reg = false;
    if (!reg) {
        WNDCLASSW wc = {};
        wc.style = CS_OWNDC | CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = bench_wndproc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"VgpuBenchWnd";
        RegisterClassW(&wc);
        reg = true;
    }
    RECT rc = {0, 0, w, h};
    AdjustWindowRect(&rc, WS_OVERLAPPEDWINDOW, FALSE);
    HWND hwnd = CreateWindowExW(0, L"VgpuBenchWnd", title,
                                WS_OVERLAPPEDWINDOW | WS_VISIBLE,
                                40, 40, rc.right - rc.left, rc.bottom - rc.top,
                                nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);
    MSG msg;
    while (PeekMessageW(&msg, hwnd, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return hwnd;
}

static void pump_msgs(HWND hwnd) {
    MSG msg;
    while (PeekMessageW(&msg, hwnd, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
}

/* ==================== 1. GDI BENCHMARKS ==================== */
static void run_gdi_bench() {
    const int W = 1280, H = 720;
    HWND hwnd = create_bench_window(L"vgpu_bench - GDI", W, H);
    HDC hdc = GetDC(hwnd);

    // 1a. FillRect 256x256
    HBRUSH br1 = CreateSolidBrush(RGB(40, 120, 220));
    HBRUSH br2 = CreateSolidBrush(RGB(220, 100, 40));
    const int N_FILL = 5000;
    for (int i = 0; i < 200; i++) { RECT r = {0,0,256,256}; FillRect(hdc, &r, br1); }
    GdiFlush();
    double t0 = now_ms();
    for (int i = 0; i < N_FILL; i++) {
        int x = (i * 37) % (W - 256);
        int y = (i * 23) % (H - 256);
        RECT r = {x, y, x + 256, y + 256};
        FillRect(hdc, &r, (i & 1) ? br1 : br2);
    }
    GdiFlush();
    double dt = now_ms() - t0;
    record("GDI", "gdi_fillrect_256", N_FILL / (dt / 1000.0), "ops/s");
    DeleteObject(br1);
    DeleteObject(br2);

    // 1b. TextOutW
    const wchar_t* txt = L"vgpu3d 2D GDI text rendering benchmark 0123456789";
    int tlen = (int)wcslen(txt);
    const int N_TXT = 5000;
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(240, 240, 240));
    t0 = now_ms();
    for (int i = 0; i < N_TXT; i++) {
        TextOutW(hdc, (i * 19) % (W - 300), (i * 13) % (H - 20), txt, tlen);
    }
    GdiFlush();
    dt = now_ms() - t0;
    record("GDI", "gdi_textout_49ch", N_TXT / (dt / 1000.0), "ops/s");

    // 1c. BitBlt 1280x720
    HDC memdc = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, W, H);
    HGDIOBJ old = SelectObject(memdc, bmp);
    RECT full = {0, 0, W, H};
    HBRUSH bg = CreateSolidBrush(RGB(20, 80, 140));
    FillRect(memdc, &full, bg);
    DeleteObject(bg);

    for (int i = 0; i < 10; i++) BitBlt(hdc, 0, 0, W, H, memdc, 0, 0, SRCCOPY);
    GdiFlush();
    std::vector<double> samples;
    const int N_BLT = 200;
    t0 = now_ms();
    for (int i = 0; i < N_BLT; i++) {
        double s0 = now_ms();
        BitBlt(hdc, 0, 0, W, H, memdc, 0, 0, SRCCOPY);
        GdiFlush();
        samples.push_back(now_ms() - s0);
    }
    dt = now_ms() - t0;
    double mpix = ((double)N_BLT * W * H / 1e6) / (dt / 1000.0);
    record("GDI", "gdi_bitblt_720p", mpix, "MPix/s", samples);

    // 1d. AlphaBlend 1280x720
    BLENDFUNCTION bf = {AC_SRC_OVER, 0, 128, 0};
    samples.clear();
    const int N_ALPHA = 120;
    t0 = now_ms();
    for (int i = 0; i < N_ALPHA; i++) {
        double s0 = now_ms();
        AlphaBlend(hdc, 0, 0, W, H, memdc, 0, 0, W, H, bf);
        GdiFlush();
        samples.push_back(now_ms() - s0);
    }
    dt = now_ms() - t0;
    record("GDI", "gdi_alphablend_720p", ((double)N_ALPHA * W * H / 1e6) / (dt / 1000.0), "MPix/s", samples);

    // 1e. SetDIBitsToDevice 1280x720 (3.68 MB)
    std::vector<uint32_t> dib(W * H, 0xFF336699u);
    BITMAPINFO bmi = {};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = W;
    bmi.bmiHeader.biHeight = -H;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    samples.clear();
    const int N_DIB = 120;
    t0 = now_ms();
    for (int i = 0; i < N_DIB; i++) {
        double s0 = now_ms();
        SetDIBitsToDevice(hdc, 0, 0, W, H, 0, 0, 0, H, dib.data(), &bmi, DIB_RGB_COLORS);
        GdiFlush();
        samples.push_back(now_ms() - s0);
    }
    dt = now_ms() - t0;
    double mbs = ((double)N_DIB * W * H * 4.0 / (1024.0 * 1024.0)) / (dt / 1000.0);
    record("GDI", "gdi_dib_upload_720p", mbs, "MB/s", samples);

    SelectObject(memdc, old);
    DeleteObject(bmp);
    DeleteDC(memdc);
    ReleaseDC(hwnd, hdc);
    DestroyWindow(hwnd);
}

/* ==================== 2. WIN32 BENCHMARKS ==================== */
static void run_win32_bench() {
    const int W = 1280, H = 720;
    HWND hwnd = create_bench_window(L"vgpu_bench - Win32", W, H);

    // 2a. Move + Resize + UpdateWindow
    std::vector<double> samples;
    const int N_MR = 120;
    double t0 = now_ms();
    for (int i = 0; i < N_MR; i++) {
        double s0 = now_ms();
        int dw = (i & 1) ? 40 : 0;
        SetWindowPos(hwnd, nullptr, 40 + (i % 40), 40 + (i % 20), W + dw, H + dw, SWP_NOZORDER);
        InvalidateRect(hwnd, nullptr, FALSE);
        UpdateWindow(hwnd);
        pump_msgs(hwnd);
        samples.push_back(now_ms() - s0);
    }
    double dt = now_ms() - t0;
    record("Win32", "win32_move_resize", N_MR / (dt / 1000.0), "ops/s", samples);

    // 2b. ScrollWindowEx
    samples.clear();
    const int N_SCR = 200;
    t0 = now_ms();
    for (int i = 0; i < N_SCR; i++) {
        double s0 = now_ms();
        ScrollWindowEx(hwnd, 0, -16, nullptr, nullptr, nullptr, nullptr, SW_INVALIDATE);
        UpdateWindow(hwnd);
        samples.push_back(now_ms() - s0);
    }
    dt = now_ms() - t0;
    record("Win32", "win32_scroll_720p", N_SCR / (dt / 1000.0), "ops/s", samples);

    // 2c. DwmFlush pacing
    samples.clear();
    const int N_DWM = 60;
    DwmFlush();
    t0 = now_ms();
    for (int i = 0; i < N_DWM; i++) {
        double s0 = now_ms();
        if (FAILED(DwmFlush())) break;
        samples.push_back(now_ms() - s0);
    }
    dt = now_ms() - t0;
    if (!samples.empty())
        record("Win32", "win32_dwm_flush", samples.size() / (dt / 1000.0), "FPS", samples);

    DestroyWindow(hwnd);
}

/* ==================== 3. OPENGL BENCHMARKS ==================== */
static void run_opengl_bench() {
    const int W = 1280, H = 720;
    HWND hwnd = create_bench_window(L"vgpu_bench - OpenGL", W, H);
    HDC hdc = GetDC(hwnd);

    PIXELFORMATDESCRIPTOR pfd = {};
    pfd.nSize = sizeof(pfd);
    pfd.nVersion = 1;
    pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pfd.iPixelType = PFD_TYPE_RGBA;
    pfd.cColorBits = 32;
    pfd.cDepthBits = 24;
    int pf = ChoosePixelFormat(hdc, &pfd);
    SetPixelFormat(hdc, pf, &pfd);
    HGLRC rc = wglCreateContext(hdc);
    if (!rc || !wglMakeCurrent(hdc, rc)) {
        record("OpenGL", "gl_init", 0, "FAIL", {}, "wglMakeCurrent failed");
        ReleaseDC(hwnd, hdc);
        DestroyWindow(hwnd);
        return;
    }

    const char* rend = (const char*)glGetString(GL_RENDERER);
    std::string rstr = rend ? rend : "unknown";
    glViewport(0, 0, W, H);

    // Disable vsync if wglSwapIntervalEXT is available
    typedef BOOL(WINAPI* PFNWGLSWAPINTERVALEXT)(int);
    auto swapInterval = (PFNWGLSWAPINTERVALEXT)wglGetProcAddress("wglSwapIntervalEXT");
    if (swapInterval) swapInterval(0);

    // 3a. Real 3D lit rotating multi-cube scene (perspective + depth test + directional lighting)
    glViewport(0, 0, W, H);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_CULL_FACE);

    // Build a 3D scene of 8x8x4 = 256 lit cubes (3,072 triangles, 9,216 vertices)
    struct GlVert { float px, py, pz, r, g, b; };
    std::vector<GlVert> gl_verts;
    {
        static const float cube_pos[6][4][3] = {
            {{-1,-1, 1},{ 1,-1, 1},{ 1, 1, 1},{-1, 1, 1}}, // +Z
            {{ 1,-1,-1},{-1,-1,-1},{-1, 1,-1},{ 1, 1,-1}}, // -Z
            {{ 1,-1, 1},{ 1,-1,-1},{ 1, 1,-1},{ 1, 1, 1}}, // +X
            {{-1,-1,-1},{-1,-1, 1},{-1, 1, 1},{-1, 1,-1}}, // -X
            {{-1, 1, 1},{ 1, 1, 1},{ 1, 1,-1},{-1, 1,-1}}, // +Y
            {{-1,-1,-1},{ 1,-1,-1},{ 1,-1, 1},{-1,-1, 1}}, // -Y
        };
        static const float face_shade[6] = {1.0f, 0.55f, 0.85f, 0.65f, 0.95f, 0.45f};
        static const int tri_idx[6] = {0, 1, 2, 0, 2, 3};
        for (int gx = -4; gx < 4; gx++) {
            for (int gy = -2; gy < 2; gy++) {
                for (int gz = -4; gz < 4; gz++) {
                    float cx = gx * 2.4f, cy = gy * 2.4f, cz = gz * 2.4f;
                    float cr = 0.25f + 0.7f * ((gx + 4) / 7.0f);
                    float cg = 0.25f + 0.7f * ((gy + 2) / 3.0f);
                    float cb = 0.25f + 0.7f * ((gz + 4) / 7.0f);
                    for (int f = 0; f < 6; f++) {
                        float sh = face_shade[f];
                        for (int k = 0; k < 6; k++) {
                            const float* p = cube_pos[f][tri_idx[k]];
                            gl_verts.push_back({cx + p[0] * 0.75f, cy + p[1] * 0.75f, cz + p[2] * 0.75f,
                                                cr * sh, cg * sh, cb * sh});
                        }
                    }
                }
            }
        }
    }
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    {
        float aspect = (float)W / (float)H;
        float f = 1.0f / tanf(45.0f * 3.14159265f / 360.0f);
        float znear = 0.5f, zfar = 120.0f;
        float proj[16] = {
            f / aspect, 0, 0, 0,
            0, f, 0, 0,
            0, 0, (zfar + znear) / (znear - zfar), -1.0f,
            0, 0, (2.0f * zfar * znear) / (znear - zfar), 0
        };
        glLoadMatrixf(proj);
    }
    glMatrixMode(GL_MODELVIEW);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glVertexPointer(3, GL_FLOAT, sizeof(GlVert), &gl_verts[0].px);
    glColorPointer(3, GL_FLOAT, sizeof(GlVert), &gl_verts[0].r);

    auto draw_gl_3d_frame = [&](int frame) {
        glClearColor(0.06f, 0.08f, 0.13f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glLoadIdentity();
        glTranslatef(0.0f, 0.0f, -26.0f);
        glRotatef(frame * 1.8f, 0.35f, 1.0f, 0.15f);
        glDrawArrays(GL_TRIANGLES, 0, (GLsizei)gl_verts.size());
    };

    for (int i = 0; i < 10; i++) { draw_gl_3d_frame(i); SwapBuffers(hdc); }
    glFinish();
    std::vector<double> samples;
    const int N_CLR = 180;
    double t0 = now_ms();
    for (int i = 0; i < N_CLR; i++) {
        double s0 = now_ms();
        draw_gl_3d_frame(i);
        SwapBuffers(hdc);
        pump_msgs(hwnd);
        samples.push_back(now_ms() - s0);
    }
    glFinish();
    double dt = now_ms() - t0;
    glDisableClientState(GL_COLOR_ARRAY);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glMatrixMode(GL_PROJECTION); glLoadIdentity();
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    record("OpenGL", "gl_3d_scene_720p", N_CLR / (dt / 1000.0), "FPS", samples, rstr.c_str());

    // 3b. Draw-call rate (2000 colored triangles spread across viewport per frame)
    static const float tri[6] = {-0.03f, -0.03f, 0.03f, -0.03f, 0.0f, 0.03f};
    glVertexPointer(2, GL_FLOAT, 0, tri);
    samples.clear();
    const int N_DFR = 60, DRAWS_PER_FRAME = 2000;
    t0 = now_ms();
    for (int f = 0; f < N_DFR; f++) {
        double s0 = now_ms();
        glClearColor(0.05f, 0.06f, 0.10f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        for (int d = 0; d < DRAWS_PER_FRAME; d++) {
            float gx = -0.92f + 1.84f * ((d % 50) / 49.0f);
            float gy = -0.92f + 1.84f * (((d / 50) % 40) / 39.0f);
            glLoadIdentity();
            glTranslatef(gx, gy, 0.0f);
            glRotatef((float)((f * 6 + d) % 360), 0.0f, 0.0f, 1.0f);
            glColor3f(0.2f + 0.8f * ((d % 50) / 49.0f), 0.7f, 0.9f - 0.7f * (((d / 50) % 40) / 39.0f));
            glDrawArrays(GL_TRIANGLES, 0, 3);
        }
        SwapBuffers(hdc);
        pump_msgs(hwnd);
        samples.push_back(now_ms() - s0);
    }
    glFinish();
    dt = now_ms() - t0;
    glDisableClientState(GL_VERTEX_ARRAY);
    record("OpenGL", "gl_drawcalls_2k", ((double)N_DFR * DRAWS_PER_FRAME / 1000.0) / (dt / 1000.0), "kDraws/s", samples);

    // 3c. Texture upload 1024x1024 RGBA8 (4 MB)
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    std::vector<uint8_t> pixels(1024 * 1024 * 4, 0xAB);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1024, 1024, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glFinish();
    samples.clear();
    const int N_UP = 60;
    t0 = now_ms();
    for (int i = 0; i < N_UP; i++) {
        double s0 = now_ms();
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 1024, 1024, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        glFinish();
        samples.push_back(now_ms() - s0);
    }
    dt = now_ms() - t0;
    record("OpenGL", "gl_tex_upload_4MB", ((double)N_UP * 4.0) / (dt / 1000.0), "MB/s", samples);
    glDeleteTextures(1, &tex);

    // 3d. glReadPixels 1024x720
    samples.clear();
    const int N_RD = 40;
    t0 = now_ms();
    for (int i = 0; i < N_RD; i++) {
        double s0 = now_ms();
        glReadPixels(0, 0, 1024, 720, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        samples.push_back(now_ms() - s0);
    }
    dt = now_ms() - t0;
    record("OpenGL", "gl_readpixels_720p", ((double)N_RD * 1024.0 * 720.0 * 4.0 / (1024.0 * 1024.0)) / (dt / 1000.0), "MB/s", samples);

    wglMakeCurrent(nullptr, nullptr);
    wglDeleteContext(rc);
    ReleaseDC(hwnd, hdc);
    DestroyWindow(hwnd);
}

/* ==================== 4. DIRECTX (D2D + D3D11) BENCHMARKS ==================== */
static void run_directx_bench() {
    const int W = 1280, H = 720;

    // 4a. Direct2D1 Hardware RenderTarget
    {
        HWND hwnd = create_bench_window(L"vgpu_bench - Direct2D", W, H);
        ID2D1Factory* fac = nullptr;
        if (SUCCEEDED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &fac))) {
            D2D1_RENDER_TARGET_PROPERTIES rtp = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_HARDWARE);
            D2D1_HWND_RENDER_TARGET_PROPERTIES htp = D2D1::HwndRenderTargetProperties(hwnd, D2D1::SizeU(W, H), D2D1_PRESENT_OPTIONS_IMMEDIATELY);
            ID2D1HwndRenderTarget* rt = nullptr;
            if (SUCCEEDED(fac->CreateHwndRenderTarget(rtp, htp, &rt))) {
                ID2D1SolidColorBrush* br = nullptr;
                rt->CreateSolidColorBrush(D2D1::ColorF(0.2f, 0.7f, 0.9f, 0.8f), &br);
                std::vector<double> samples;
                const int N_FR = 60, N_PRIM = 2000;
                double t0 = now_ms();
                for (int f = 0; f < N_FR; f++) {
                    double s0 = now_ms();
                    rt->BeginDraw();
                    rt->Clear(D2D1::ColorF(0.08f, 0.08f, 0.12f));
                    for (int p = 0; p < N_PRIM; p++) {
                        float x = (float)((p * 29 + f * 7) % (W - 40));
                        float y = (float)((p * 17 + f * 5) % (H - 40));
                        rt->FillRectangle(D2D1::RectF(x, y, x + 32.0f, y + 24.0f), br);
                    }
                    rt->EndDraw();
                    pump_msgs(hwnd);
                    samples.push_back(now_ms() - s0);
                }
                double dt = now_ms() - t0;
                record("DirectX", "d2d_hw_rects_2k", ((double)N_FR * N_PRIM / 1000.0) / (dt / 1000.0), "kPrims/s", samples);
                if (br) br->Release();
                rt->Release();
            }
            fac->Release();
        }
        DestroyWindow(hwnd);
    }

    // 4b. D3D11 Device + Adapter info
    ID3D11Device* dev = nullptr;
    ID3D11DeviceContext* ctx = nullptr;
    D3D_FEATURE_LEVEL fl;
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
                                   nullptr, 0, D3D11_SDK_VERSION, &dev, &fl, &ctx);
    if (FAILED(hr)) {
        record("DirectX", "d3d11_init", 0, "FAIL", {}, "D3D11CreateDevice failed");
        return;
    }
    IDXGIDevice* dxgiDev = nullptr;
    IDXGIAdapter* adapter = nullptr;
    IDXGIFactory2* factory = nullptr;
    std::string adapterName = "unknown";
    if (SUCCEEDED(dev->QueryInterface(__uuidof(IDXGIDevice), (void**)&dxgiDev))) {
        if (SUCCEEDED(dxgiDev->GetAdapter(&adapter))) {
            DXGI_ADAPTER_DESC adesc = {};
            adapter->GetDesc(&adesc);
            char buf[256];
            wcstombs(buf, adesc.Description, sizeof(buf) - 1);
            buf[255] = 0;
            adapterName = buf;
            adapter->GetParent(__uuidof(IDXGIFactory2), (void**)&factory);
        }
    }

    // Helper for Flip & Blt swapchain present with a REAL HLSL-shaded 3D rotating cube-grid scene
    const char* vs3d_src = R"(
        cbuffer CB : register(b0) { float4x4 mvp; float4 lightDir; };
        struct VSIn { float3 pos : POSITION; float3 nrm : NORMAL; float3 col : COLOR; };
        struct VSOut { float4 pos : SV_Position; float3 col : COLOR; };
        VSOut main(VSIn i) {
            VSOut o;
            o.pos = mul(mvp, float4(i.pos, 1.0));
            float ndl = max(dot(normalize(i.nrm), normalize(lightDir.xyz)), 0.0);
            o.col = i.col * (0.28 + 0.72 * ndl);
            return o;
        }
    )";
    const char* ps3d_src = "struct PSIn { float4 pos : SV_Position; float3 col : COLOR; }; float4 main(PSIn i) : SV_Target { return float4(i.col, 1.0); }";

    struct D3DVert { float px, py, pz, nx, ny, nz, r, g, b; };
    std::vector<D3DVert> d3d_verts;
    {
        static const float cube_pos[6][4][3] = {
            {{-1,-1, 1},{ 1,-1, 1},{ 1, 1, 1},{-1, 1, 1}},
            {{ 1,-1,-1},{-1,-1,-1},{-1, 1,-1},{ 1, 1,-1}},
            {{ 1,-1, 1},{ 1,-1,-1},{ 1, 1,-1},{ 1, 1, 1}},
            {{-1,-1,-1},{-1,-1, 1},{-1, 1, 1},{-1, 1,-1}},
            {{-1, 1, 1},{ 1, 1, 1},{ 1, 1,-1},{-1, 1,-1}},
            {{-1,-1,-1},{ 1,-1,-1},{ 1,-1, 1},{-1,-1, 1}},
        };
        static const float cube_nrm[6][3] = {
            {0,0,1},{0,0,-1},{1,0,0},{-1,0,0},{0,1,0},{0,-1,0}
        };
        static const int tri_idx[6] = {0, 1, 2, 0, 2, 3};
        for (int gx = -4; gx < 4; gx++) {
            for (int gy = -2; gy < 2; gy++) {
                for (int gz = -4; gz < 4; gz++) {
                    float cx = gx * 2.4f, cy = gy * 2.4f, cz = gz * 2.4f;
                    float cr = 0.20f + 0.75f * ((gx + 4) / 7.0f);
                    float cg = 0.30f + 0.65f * ((gy + 2) / 3.0f);
                    float cb = 0.25f + 0.70f * ((gz + 4) / 7.0f);
                    for (int f = 0; f < 6; f++) {
                        for (int k = 0; k < 6; k++) {
                            const float* p = cube_pos[f][tri_idx[k]];
                            const float* n = cube_nrm[f];
                            d3d_verts.push_back({cx + p[0]*0.75f, cy + p[1]*0.75f, cz + p[2]*0.75f,
                                                 n[0], n[1], n[2], cr, cg, cb});
                        }
                    }
                }
            }
        }
    }

    ID3D11VertexShader* vs3d = nullptr;
    ID3D11PixelShader* ps3d = nullptr;
    ID3D11InputLayout* il3d = nullptr;
    ID3D11Buffer* vb3d = nullptr;
    ID3D11Buffer* cb3d = nullptr;
    {
        ID3DBlob *vsb = nullptr, *psb = nullptr;
        if (SUCCEEDED(D3DCompile(vs3d_src, strlen(vs3d_src), nullptr, nullptr, nullptr, "main", "vs_5_0", 0, 0, &vsb, nullptr)) &&
            SUCCEEDED(D3DCompile(ps3d_src, strlen(ps3d_src), nullptr, nullptr, nullptr, "main", "ps_5_0", 0, 0, &psb, nullptr))) {
            dev->CreateVertexShader(vsb->GetBufferPointer(), vsb->GetBufferSize(), nullptr, &vs3d);
            dev->CreatePixelShader(psb->GetBufferPointer(), psb->GetBufferSize(), nullptr, &ps3d);
            D3D11_INPUT_ELEMENT_DESC ied[3] = {
                {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0,  D3D11_INPUT_PER_VERTEX_DATA, 0},
                {"NORMAL",   0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0},
                {"COLOR",    0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0},
            };
            dev->CreateInputLayout(ied, 3, vsb->GetBufferPointer(), vsb->GetBufferSize(), &il3d);
            vsb->Release(); psb->Release();
        }
        D3D11_BUFFER_DESC vbd = {};
        vbd.ByteWidth = (UINT)(d3d_verts.size() * sizeof(D3DVert));
        vbd.Usage = D3D11_USAGE_IMMUTABLE;
        vbd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        D3D11_SUBRESOURCE_DATA vinit = {d3d_verts.data(), 0, 0};
        dev->CreateBuffer(&vbd, &vinit, &vb3d);

        D3D11_BUFFER_DESC cbd = {};
        cbd.ByteWidth = 80; // 4x4 float matrix + float4 lightDir
        cbd.Usage = D3D11_USAGE_DYNAMIC;
        cbd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        cbd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        dev->CreateBuffer(&cbd, nullptr, &cb3d);
    }

    auto build_mvp = [&](float angle, float out[16]) {
        float c = cosf(angle), s = sinf(angle);
        float c2 = cosf(angle * 0.45f), s2 = sinf(angle * 0.45f);
        // RotY(angle) * RotX(angle*0.45) + translate(0, 0, 26) (left-handed D3D)
        float mv[16] = {
            c,        s * s2,  s * c2,  0,
            0,        c2,     -s2,      0,
           -s,        c * s2,  c * c2,  0,
            0,        0,       26.0f,   1
        };
        float aspect = (float)W / (float)H;
        float f = 1.0f / tanf(45.0f * 3.14159265f / 360.0f);
        float zn = 0.5f, zf = 120.0f;
        float pr[16] = {
            f / aspect, 0, 0, 0,
            0, f, 0, 0,
            0, 0, zf / (zf - zn), 1.0f,
            0, 0, (-zn * zf) / (zf - zn), 0
        };
        // out = pr^T * mv^T (HLSL column-major mul(mvp, v))
        float tmp[16] = {};
        for (int r = 0; r < 4; r++)
            for (int col = 0; col < 4; col++)
                for (int k = 0; k < 4; k++)
                    tmp[r * 4 + col] += mv[r * 4 + k] * pr[k * 4 + col];
        for (int r = 0; r < 4; r++)
            for (int col = 0; col < 4; col++)
                out[col * 4 + r] = tmp[r * 4 + col];
    };

    auto bench_swapchain = [&](const char* label, const wchar_t* wtitle, DXGI_SWAP_EFFECT effect, UINT bufCount, bool tryTearing) {
        HWND hwnd = create_bench_window(wtitle, W, H);
        BOOL allowTearing = FALSE;
        if (tryTearing && factory) {
            IDXGIFactory5* fac5 = nullptr;
            if (SUCCEEDED(factory->QueryInterface(__uuidof(IDXGIFactory5), (void**)&fac5))) {
                fac5->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &allowTearing, sizeof(allowTearing));
                fac5->Release();
            }
        }
        DXGI_SWAP_CHAIN_DESC1 scd = {};
        scd.Width = W; scd.Height = H;
        scd.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        scd.SampleDesc.Count = 1;
        scd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        scd.BufferCount = bufCount;
        scd.SwapEffect = effect;
        if (allowTearing) scd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING;
        IDXGISwapChain1* sc = nullptr;
        if (!factory || FAILED(factory->CreateSwapChainForHwnd(dev, hwnd, &scd, nullptr, nullptr, &sc))) {
            if (allowTearing) {
                allowTearing = FALSE;
                scd.Flags = 0;
                if (!factory || FAILED(factory->CreateSwapChainForHwnd(dev, hwnd, &scd, nullptr, nullptr, &sc))) {
                    DestroyWindow(hwnd);
                    return;
                }
            } else {
                DestroyWindow(hwnd);
                return;
            }
        }
        ID3D11Texture2D* bb = nullptr;
        ID3D11RenderTargetView* rtv = nullptr;
        sc->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&bb);
        dev->CreateRenderTargetView(bb, nullptr, &rtv);
        bb->Release();

        D3D11_TEXTURE2D_DESC dsd = {};
        dsd.Width = W; dsd.Height = H; dsd.MipLevels = 1; dsd.ArraySize = 1;
        dsd.Format = DXGI_FORMAT_D24_UNORM_S8_UINT; dsd.SampleDesc.Count = 1;
        dsd.Usage = D3D11_USAGE_DEFAULT; dsd.BindFlags = D3D11_BIND_DEPTH_STENCIL;
        ID3D11Texture2D* dsTex = nullptr;
        ID3D11DepthStencilView* dsv = nullptr;
        dev->CreateTexture2D(&dsd, nullptr, &dsTex);
        if (dsTex) dev->CreateDepthStencilView(dsTex, nullptr, &dsv);

        D3D11_VIEWPORT vp = {0, 0, (float)W, (float)H, 0.0f, 1.0f};
        UINT stride = sizeof(D3DVert), offset = 0;
        const UINT presentFlags = allowTearing ? DXGI_PRESENT_ALLOW_TEARING : 0;

        auto draw_d3d_3d_frame = [&](int i) {
            float bg[4] = {0.06f, 0.09f, 0.14f, 1.0f};
            ctx->RSSetViewports(1, &vp);
            ctx->OMSetRenderTargets(1, &rtv, dsv);
            ctx->ClearRenderTargetView(rtv, bg);
            if (dsv) ctx->ClearDepthStencilView(dsv, D3D11_CLEAR_DEPTH, 1.0f, 0);
            if (vs3d && ps3d && il3d && vb3d && cb3d) {
                D3D11_MAPPED_SUBRESOURCE m = {};
                if (SUCCEEDED(ctx->Map(cb3d, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) {
                    float* dst = (float*)m.pData;
                    build_mvp(i * 0.035f, dst);
                    dst[16] = 0.45f; dst[17] = 0.75f; dst[18] = -0.50f; dst[19] = 0.0f;
                    ctx->Unmap(cb3d, 0);
                }
                ctx->IASetInputLayout(il3d);
                ctx->IASetVertexBuffers(0, 1, &vb3d, &stride, &offset);
                ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
                ctx->VSSetShader(vs3d, nullptr, 0);
                ctx->VSSetConstantBuffers(0, 1, &cb3d);
                ctx->PSSetShader(ps3d, nullptr, 0);
                ctx->Draw((UINT)d3d_verts.size(), 0);
            }
            sc->Present(0, presentFlags);
        };

        for (int i = 0; i < 10; i++) draw_d3d_3d_frame(i);
        std::vector<double> samples;
        const int N_PR = 180;
        double t0 = now_ms();
        for (int i = 0; i < N_PR; i++) {
            double s0 = now_ms();
            draw_d3d_3d_frame(i);
            pump_msgs(hwnd);
            samples.push_back(now_ms() - s0);
        }
        double dt = now_ms() - t0;
        std::string note = adapterName + (allowTearing ? " [tearing]" : "");
        record("DirectX", label, N_PR / (dt / 1000.0), "FPS", samples, note.c_str());
        if (dsv) dsv->Release();
        if (dsTex) dsTex->Release();
        rtv->Release();
        sc->Release();
        DestroyWindow(hwnd);
    };
    bench_swapchain("d3d11_3d_flip_720p",      L"vgpu_bench - D3D11 3D (Flip 2buf)", DXGI_SWAP_EFFECT_FLIP_DISCARD, 2, false);
    bench_swapchain("d3d11_3d_flip_3buf_720p", L"vgpu_bench - D3D11 3D (Flip 3buf)", DXGI_SWAP_EFFECT_FLIP_DISCARD, 3, true);
    bench_swapchain("d3d11_3d_blt_720p",       L"vgpu_bench - D3D11 3D (Blt)",       DXGI_SWAP_EFFECT_DISCARD,      1, false);
    if (cb3d) cb3d->Release();
    if (vb3d) vb3d->Release();
    if (il3d) il3d->Release();
    if (vs3d) vs3d->Release();
    if (ps3d) ps3d->Release();

    // 4c. D3D11 Draw-call rate (2000 small draws/frame -> offscreen RT + GPU query sync)
    {
        const char* vs_src = "float4 main(uint id : SV_VertexID) : SV_Position { float2 p[3] = {float2(-0.1,-0.1), float2(0.1,-0.1), float2(0.0,0.1)}; return float4(p[id % 3], 0, 1); }";
        const char* ps_src = "float4 main() : SV_Target { return float4(0.2, 0.8, 0.4, 1.0); }";
        ID3DBlob *vsb = nullptr, *psb = nullptr;
        ID3D11VertexShader* vs = nullptr;
        ID3D11PixelShader* ps = nullptr;
        if (SUCCEEDED(D3DCompile(vs_src, strlen(vs_src), nullptr, nullptr, nullptr, "main", "vs_5_0", 0, 0, &vsb, nullptr)) &&
            SUCCEEDED(D3DCompile(ps_src, strlen(ps_src), nullptr, nullptr, nullptr, "main", "ps_5_0", 0, 0, &psb, nullptr))) {
            dev->CreateVertexShader(vsb->GetBufferPointer(), vsb->GetBufferSize(), nullptr, &vs);
            dev->CreatePixelShader(psb->GetBufferPointer(), psb->GetBufferSize(), nullptr, &ps);
            vsb->Release(); psb->Release();

            D3D11_TEXTURE2D_DESC td = {};
            td.Width = W; td.Height = H; td.MipLevels = 1; td.ArraySize = 1;
            td.Format = DXGI_FORMAT_B8G8R8A8_UNORM; td.SampleDesc.Count = 1;
            td.Usage = D3D11_USAGE_DEFAULT; td.BindFlags = D3D11_BIND_RENDER_TARGET;
            ID3D11Texture2D* rtTex = nullptr;
            ID3D11RenderTargetView* rtv = nullptr;
            dev->CreateTexture2D(&td, nullptr, &rtTex);
            dev->CreateRenderTargetView(rtTex, nullptr, &rtv);

            D3D11_QUERY_DESC qd = {D3D11_QUERY_EVENT, 0};
            ID3D11Query* q = nullptr;
            dev->CreateQuery(&qd, &q);

            D3D11_VIEWPORT vp = {0, 0, (float)W, (float)H, 0.0f, 1.0f};
            ctx->RSSetViewports(1, &vp);
            ctx->OMSetRenderTargets(1, &rtv, nullptr);
            ctx->VSSetShader(vs, nullptr, 0);
            ctx->PSSetShader(ps, nullptr, 0);
            ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

            std::vector<double> samples;
            const int N_FR = 50, N_DR = 2000;
            double t0 = now_ms();
            for (int f = 0; f < N_FR; f++) {
                double s0 = now_ms();
                float c[4] = {0, 0, 0, 1};
                ctx->ClearRenderTargetView(rtv, c);
                for (int d = 0; d < N_DR; d++) ctx->Draw(3, 0);
                ctx->End(q);
                ctx->Flush();
                BOOL done = FALSE;
                while (ctx->GetData(q, &done, sizeof(done), 0) == S_FALSE) {}
                samples.push_back(now_ms() - s0);
            }
            double dt = now_ms() - t0;
            record("DirectX", "d3d11_drawcalls_2k", ((double)N_FR * N_DR / 1000.0) / (dt / 1000.0), "kDraws/s", samples);

            // 4d. Staging readback 1280x720 (3.68 MB)
            D3D11_TEXTURE2D_DESC sd = td;
            sd.Usage = D3D11_USAGE_STAGING;
            sd.BindFlags = 0;
            sd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            ID3D11Texture2D* stg = nullptr;
            dev->CreateTexture2D(&sd, nullptr, &stg);
            samples.clear();
            const int N_RB = 60;
            volatile uint32_t sink = 0;
            t0 = now_ms();
            for (int i = 0; i < N_RB; i++) {
                double s0 = now_ms();
                ctx->CopyResource(stg, rtTex);
                D3D11_MAPPED_SUBRESOURCE m = {};
                if (SUCCEEDED(ctx->Map(stg, 0, D3D11_MAP_READ, 0, &m))) {
                    sink += ((const uint32_t*)m.pData)[0];
                    ctx->Unmap(stg, 0);
                }
                samples.push_back(now_ms() - s0);
            }
            dt = now_ms() - t0;
            (void)sink;
            record("DirectX", "d3d11_staging_readback_720p", ((double)N_RB * W * H * 4.0 / (1024.0 * 1024.0)) / (dt / 1000.0), "MB/s", samples);
            stg->Release();

            q->Release(); rtv->Release(); rtTex->Release();
            vs->Release(); ps->Release();
        }
    }

    // 4e. Dynamic buffer Map(WRITE_DISCARD) 1 MB
    {
        const size_t SZ = 1024 * 1024;
        D3D11_BUFFER_DESC bd = {};
        bd.ByteWidth = (UINT)SZ;
        bd.Usage = D3D11_USAGE_DYNAMIC;
        bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        ID3D11Buffer* buf = nullptr;
        if (SUCCEEDED(dev->CreateBuffer(&bd, nullptr, &buf))) {
            std::vector<uint8_t> src(SZ, 0x5A);
            std::vector<double> samples;
            const int N_MAP = 200;
            double t0 = now_ms();
            for (int i = 0; i < N_MAP; i++) {
                double s0 = now_ms();
                D3D11_MAPPED_SUBRESOURCE m = {};
                if (SUCCEEDED(ctx->Map(buf, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) {
                    memcpy(m.pData, src.data(), SZ);
                    ctx->Unmap(buf, 0);
                }
                samples.push_back(now_ms() - s0);
            }
            double dt = now_ms() - t0;
            record("DirectX", "d3d11_dynbuf_map_1MB", (double)N_MAP / (dt / 1000.0), "MB/s", samples);
            buf->Release();
        }
    }

    // 4f. Shared texture create + export + open on second device
    {
        ID3D11Device* dev2 = nullptr;
        ID3D11DeviceContext* ctx2 = nullptr;
        if (SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
                                        nullptr, 0, D3D11_SDK_VERSION, &dev2, &fl, &ctx2))) {
            D3D11_TEXTURE2D_DESC td = {};
            td.Width = 512; td.Height = 512; td.MipLevels = 1; td.ArraySize = 1;
            td.Format = DXGI_FORMAT_B8G8R8A8_UNORM; td.SampleDesc.Count = 1;
            td.Usage = D3D11_USAGE_DEFAULT;
            td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
            td.MiscFlags = D3D11_RESOURCE_MISC_SHARED;
            std::vector<double> samples;
            const int N_SH = 30;
            double t0 = now_ms();
            for (int i = 0; i < N_SH; i++) {
                double s0 = now_ms();
                ID3D11Texture2D *t1 = nullptr, *t2 = nullptr;
                if (SUCCEEDED(dev->CreateTexture2D(&td, nullptr, &t1))) {
                    IDXGIResource* res = nullptr;
                    HANDLE h = nullptr;
                    if (SUCCEEDED(t1->QueryInterface(__uuidof(IDXGIResource), (void**)&res))) {
                        if (SUCCEEDED(res->GetSharedHandle(&h)) && h) {
                            dev2->OpenSharedResource(h, __uuidof(ID3D11Texture2D), (void**)&t2);
                            if (t2) t2->Release();
                        }
                        res->Release();
                    }
                    t1->Release();
                }
                samples.push_back(now_ms() - s0);
            }
            double dt = now_ms() - t0;
            record("DirectX", "d3d11_shared_open_512", (dt * 1000.0) / N_SH, "us/op", samples);
            ctx2->Release();
            dev2->Release();
        }
    }

    if (factory) factory->Release();
    if (adapter) adapter->Release();
    if (dxgiDev) dxgiDev->Release();
    ctx->Release();
    dev->Release();
}

/* ==================== 5. VULKAN BENCHMARKS (dynamic vulkan-1.dll) ==================== */
typedef uint32_t VkFlags;
typedef int32_t VkResult;
typedef uint64_t VkDeviceSize;
typedef void* VkInstance;
typedef void* VkPhysicalDevice;
typedef void* VkDevice;
typedef void* VkQueue;
typedef uint64_t VkCommandPool;
typedef void* VkCommandBuffer;
typedef uint64_t VkFence;
typedef uint64_t VkBuffer;
typedef uint64_t VkDeviceMemory;

struct VkApplicationInfo { uint32_t sType; const void* pNext; const char* app; uint32_t appV; const char* eng; uint32_t engV; uint32_t apiV; };
struct VkInstanceCreateInfo { uint32_t sType; const void* pNext; VkFlags flags; const VkApplicationInfo* pApp; uint32_t lc; const char* const* ll; uint32_t ec; const char* const* ee; };
struct VkDeviceQueueCreateInfo { uint32_t sType; const void* pNext; VkFlags flags; uint32_t qfi; uint32_t qc; const float* qp; };
struct VkDeviceCreateInfo { uint32_t sType; const void* pNext; VkFlags flags; uint32_t qcc; const VkDeviceQueueCreateInfo* qci; uint32_t lc; const char* const* ll; uint32_t ec; const char* const* ee; const void* feat; };
struct VkCommandPoolCreateInfo { uint32_t sType; const void* pNext; VkFlags flags; uint32_t qfi; };
struct VkCommandBufferAllocateInfo { uint32_t sType; const void* pNext; VkCommandPool pool; uint32_t level; uint32_t count; };
struct VkCommandBufferBeginInfo { uint32_t sType; const void* pNext; VkFlags flags; const void* inh; };
struct VkFenceCreateInfo { uint32_t sType; const void* pNext; VkFlags flags; };
struct VkSubmitInfo { uint32_t sType; const void* pNext; uint32_t wsc; const void* ws; const void* wsm; uint32_t cbc; const VkCommandBuffer* cb; uint32_t ssc; const void* ss; };
struct VkBufferCreateInfo { uint32_t sType; const void* pNext; VkFlags flags; VkDeviceSize size; VkFlags usage; uint32_t sharing; uint32_t qfc; const uint32_t* qfi; };
struct VkMemoryRequirements { VkDeviceSize size; VkDeviceSize alignment; uint32_t memoryTypeBits; };
struct VkMemoryType { VkFlags propertyFlags; uint32_t heapIndex; };
struct VkMemoryHeap { VkDeviceSize size; VkFlags flags; };
struct VkPhysicalDeviceMemoryProperties { uint32_t memoryTypeCount; VkMemoryType memoryTypes[32]; uint32_t memoryHeapCount; VkMemoryHeap memoryHeaps[16]; };
struct VkMemoryAllocateInfo { uint32_t sType; const void* pNext; VkDeviceSize allocationSize; uint32_t memoryTypeIndex; };
struct VkBufferCopy { VkDeviceSize srcOffset; VkDeviceSize dstOffset; VkDeviceSize size; };
struct VkPhysicalDeviceProperties { uint32_t apiVersion; uint32_t driverVersion; uint32_t vendorID; uint32_t deviceID; uint32_t deviceType; char deviceName[256]; uint8_t rest[1024]; };

static void run_vulkan_bench() {
    HMODULE vk = LoadLibraryA("vulkan-1.dll");
    if (!vk) { record("Vulkan", "vk_init", 0, "SKIP", {}, "vulkan-1.dll not found"); return; }

    auto vkCreateInstance = (VkResult(WINAPI*)(const VkInstanceCreateInfo*, const void*, VkInstance*))GetProcAddress(vk, "vkCreateInstance");
    auto vkDestroyInstance = (void(WINAPI*)(VkInstance, const void*))GetProcAddress(vk, "vkDestroyInstance");
    auto vkEnumeratePhysicalDevices = (VkResult(WINAPI*)(VkInstance, uint32_t*, VkPhysicalDevice*))GetProcAddress(vk, "vkEnumeratePhysicalDevices");
    auto vkGetPhysicalDeviceProperties = (void(WINAPI*)(VkPhysicalDevice, VkPhysicalDeviceProperties*))GetProcAddress(vk, "vkGetPhysicalDeviceProperties");
    auto vkGetPhysicalDeviceMemoryProperties = (void(WINAPI*)(VkPhysicalDevice, VkPhysicalDeviceMemoryProperties*))GetProcAddress(vk, "vkGetPhysicalDeviceMemoryProperties");
    auto vkCreateDevice = (VkResult(WINAPI*)(VkPhysicalDevice, const VkDeviceCreateInfo*, const void*, VkDevice*))GetProcAddress(vk, "vkCreateDevice");
    auto vkDestroyDevice = (void(WINAPI*)(VkDevice, const void*))GetProcAddress(vk, "vkDestroyDevice");
    auto vkGetDeviceQueue = (void(WINAPI*)(VkDevice, uint32_t, uint32_t, VkQueue*))GetProcAddress(vk, "vkGetDeviceQueue");
    auto vkCreateCommandPool = (VkResult(WINAPI*)(VkDevice, const VkCommandPoolCreateInfo*, const void*, VkCommandPool*))GetProcAddress(vk, "vkCreateCommandPool");
    auto vkDestroyCommandPool = (void(WINAPI*)(VkDevice, VkCommandPool, const void*))GetProcAddress(vk, "vkDestroyCommandPool");
    auto vkAllocateCommandBuffers = (VkResult(WINAPI*)(VkDevice, const VkCommandBufferAllocateInfo*, VkCommandBuffer*))GetProcAddress(vk, "vkAllocateCommandBuffers");
    auto vkBeginCommandBuffer = (VkResult(WINAPI*)(VkCommandBuffer, const VkCommandBufferBeginInfo*))GetProcAddress(vk, "vkBeginCommandBuffer");
    auto vkEndCommandBuffer = (VkResult(WINAPI*)(VkCommandBuffer))GetProcAddress(vk, "vkEndCommandBuffer");
    auto vkResetCommandBuffer = (VkResult(WINAPI*)(VkCommandBuffer, VkFlags))GetProcAddress(vk, "vkResetCommandBuffer");
    auto vkCreateFence = (VkResult(WINAPI*)(VkDevice, const VkFenceCreateInfo*, const void*, VkFence*))GetProcAddress(vk, "vkCreateFence");
    auto vkDestroyFence = (void(WINAPI*)(VkDevice, VkFence, const void*))GetProcAddress(vk, "vkDestroyFence");
    auto vkResetFences = (VkResult(WINAPI*)(VkDevice, uint32_t, const VkFence*))GetProcAddress(vk, "vkResetFences");
    auto vkWaitForFences = (VkResult(WINAPI*)(VkDevice, uint32_t, const VkFence*, uint32_t, uint64_t))GetProcAddress(vk, "vkWaitForFences");
    auto vkQueueSubmit = (VkResult(WINAPI*)(VkQueue, uint32_t, const VkSubmitInfo*, VkFence))GetProcAddress(vk, "vkQueueSubmit");
    auto vkCreateBuffer = (VkResult(WINAPI*)(VkDevice, const VkBufferCreateInfo*, const void*, VkBuffer*))GetProcAddress(vk, "vkCreateBuffer");
    auto vkDestroyBuffer = (void(WINAPI*)(VkDevice, VkBuffer, const void*))GetProcAddress(vk, "vkDestroyBuffer");
    auto vkGetBufferMemoryRequirements = (void(WINAPI*)(VkDevice, VkBuffer, VkMemoryRequirements*))GetProcAddress(vk, "vkGetBufferMemoryRequirements");
    auto vkAllocateMemory = (VkResult(WINAPI*)(VkDevice, const VkMemoryAllocateInfo*, const void*, VkDeviceMemory*))GetProcAddress(vk, "vkAllocateMemory");
    auto vkFreeMemory = (void(WINAPI*)(VkDevice, VkDeviceMemory, const void*))GetProcAddress(vk, "vkFreeMemory");
    auto vkBindBufferMemory = (VkResult(WINAPI*)(VkDevice, VkBuffer, VkDeviceMemory, VkDeviceSize))GetProcAddress(vk, "vkBindBufferMemory");
    auto vkMapMemory = (VkResult(WINAPI*)(VkDevice, VkDeviceMemory, VkDeviceSize, VkDeviceSize, VkFlags, void**))GetProcAddress(vk, "vkMapMemory");
    auto vkUnmapMemory = (void(WINAPI*)(VkDevice, VkDeviceMemory))GetProcAddress(vk, "vkUnmapMemory");
    auto vkCmdCopyBuffer = (void(WINAPI*)(VkCommandBuffer, VkBuffer, VkBuffer, uint32_t, const VkBufferCopy*))GetProcAddress(vk, "vkCmdCopyBuffer");

    VkApplicationInfo app = {0, nullptr, "vgpu_bench", 1, "vgpu_bench", 1, (1u << 22) | (2u << 12)};
    VkInstanceCreateInfo ici = {1, nullptr, 0, &app, 0, nullptr, 0, nullptr};
    VkInstance inst = nullptr;
    if (vkCreateInstance(&ici, nullptr, &inst) != 0) { record("Vulkan", "vk_init", 0, "FAIL"); return; }

    uint32_t nphys = 0;
    vkEnumeratePhysicalDevices(inst, &nphys, nullptr);
    if (nphys == 0) { record("Vulkan", "vk_init", 0, "FAIL", {}, "0 physical devices"); vkDestroyInstance(inst, nullptr); return; }
    std::vector<VkPhysicalDevice> phys(nphys);
    vkEnumeratePhysicalDevices(inst, &nphys, phys.data());
    VkPhysicalDeviceProperties props = {};
    vkGetPhysicalDeviceProperties(phys[0], &props);
    VkPhysicalDeviceMemoryProperties mp = {};
    vkGetPhysicalDeviceMemoryProperties(phys[0], &mp);

    float prio = 1.0f;
    VkDeviceQueueCreateInfo qci = {2, nullptr, 0, 0, 1, &prio};
    VkDeviceCreateInfo dci = {3, nullptr, 0, 1, &qci, 0, nullptr, 0, nullptr, nullptr};
    VkDevice dev = nullptr;
    if (vkCreateDevice(phys[0], &dci, nullptr, &dev) != 0) { vkDestroyInstance(inst, nullptr); return; }
    VkQueue q = nullptr;
    vkGetDeviceQueue(dev, 0, 0, &q);

    VkCommandPoolCreateInfo cpci = {39, nullptr, 2 /* RESET_COMMAND_BUFFER */, 0};
    VkCommandPool pool = 0;
    vkCreateCommandPool(dev, &cpci, nullptr, &pool);
    VkCommandBufferAllocateInfo cbai = {40, nullptr, pool, 0, 1};
    VkCommandBuffer cb = nullptr;
    vkAllocateCommandBuffers(dev, &cbai, &cb);
    VkFenceCreateInfo fci = {8, nullptr, 0};
    VkFence fence = 0;
    vkCreateFence(dev, &fci, nullptr, &fence);

    // 5a. Empty submit + fence wait latency
    VkCommandBufferBeginInfo bi = {42, nullptr, 0, nullptr};
    vkBeginCommandBuffer(cb, &bi);
    vkEndCommandBuffer(cb);
    VkSubmitInfo si = {4, nullptr, 0, nullptr, nullptr, 1, &cb, 0, nullptr};
    for (int i = 0; i < 20; i++) { vkQueueSubmit(q, 1, &si, fence); vkWaitForFences(dev, 1, &fence, 1, UINT64_MAX); vkResetFences(dev, 1, &fence); }
    std::vector<double> samples;
    const int N_SUB = 200;
    double t0 = now_ms();
    for (int i = 0; i < N_SUB; i++) {
        double s0 = now_ms();
        vkQueueSubmit(q, 1, &si, fence);
        vkWaitForFences(dev, 1, &fence, 1, UINT64_MAX);
        vkResetFences(dev, 1, &fence);
        samples.push_back(now_ms() - s0);
    }
    double dt = now_ms() - t0;
    record("Vulkan", "vk_submit_fence_lat", (dt * 1000.0) / N_SUB, "us/submit", samples, props.deviceName);

    // 5b & 5c. 4 MB Host->Device and Device->Host copy bandwidth
    auto find_mem = [&](uint32_t bits, VkFlags req) -> uint32_t {
        for (uint32_t i = 0; i < mp.memoryTypeCount; i++)
            if ((bits & (1u << i)) && (mp.memoryTypes[i].propertyFlags & req) == req) return i;
        return 0;
    };
    const VkDeviceSize SZ = 4 * 1024 * 1024;
    VkBuffer bHost = 0, bDev = 0;
    VkDeviceMemory mHost = 0, mDev = 0;
    VkBufferCreateInfo bciH = {12, nullptr, 0, SZ, 3 /* SRC|DST */, 0, 0, nullptr};
    vkCreateBuffer(dev, &bciH, nullptr, &bHost);
    vkCreateBuffer(dev, &bciH, nullptr, &bDev);
    VkMemoryRequirements mrH = {}, mrD = {};
    vkGetBufferMemoryRequirements(dev, bHost, &mrH);
    vkGetBufferMemoryRequirements(dev, bDev, &mrD);
    VkMemoryAllocateInfo maiH = {5, nullptr, mrH.size, find_mem(mrH.memoryTypeBits, 0x6 /* HOST_VIS|COHERENT */)};
    VkMemoryAllocateInfo maiD = {5, nullptr, mrD.size, find_mem(mrD.memoryTypeBits, 0x1 /* DEVICE_LOCAL */)};
    if (vkAllocateMemory(dev, &maiH, nullptr, &mHost) == 0 && vkAllocateMemory(dev, &maiD, nullptr, &mDev) == 0) {
        vkBindBufferMemory(dev, bHost, mHost, 0);
        vkBindBufferMemory(dev, bDev, mDev, 0);
        void* ptr = nullptr;
        vkMapMemory(dev, mHost, 0, SZ, 0, &ptr);
        memset(ptr, 0x3C, (size_t)SZ);

        VkBufferCopy region = {0, 0, SZ};
        // H2D
        vkResetCommandBuffer(cb, 0);
        vkBeginCommandBuffer(cb, &bi);
        vkCmdCopyBuffer(cb, bHost, bDev, 1, &region);
        vkEndCommandBuffer(cb);
        samples.clear();
        const int N_CP = 60;
        t0 = now_ms();
        for (int i = 0; i < N_CP; i++) {
            double s0 = now_ms();
            vkQueueSubmit(q, 1, &si, fence);
            vkWaitForFences(dev, 1, &fence, 1, UINT64_MAX);
            vkResetFences(dev, 1, &fence);
            samples.push_back(now_ms() - s0);
        }
        dt = now_ms() - t0;
        record("Vulkan", "vk_copy_h2d_4MB", (N_CP * 4.0) / (dt / 1000.0), "MB/s", samples);

        // D2H
        vkResetCommandBuffer(cb, 0);
        vkBeginCommandBuffer(cb, &bi);
        vkCmdCopyBuffer(cb, bDev, bHost, 1, &region);
        vkEndCommandBuffer(cb);
        samples.clear();
        t0 = now_ms();
        for (int i = 0; i < N_CP; i++) {
            double s0 = now_ms();
            vkQueueSubmit(q, 1, &si, fence);
            vkWaitForFences(dev, 1, &fence, 1, UINT64_MAX);
            vkResetFences(dev, 1, &fence);
            samples.push_back(now_ms() - s0);
        }
        dt = now_ms() - t0;
        record("Vulkan", "vk_copy_d2h_4MB", (N_CP * 4.0) / (dt / 1000.0), "MB/s", samples);

        vkUnmapMemory(dev, mHost);
    }
    if (mHost) vkFreeMemory(dev, mHost, nullptr);
    if (mDev) vkFreeMemory(dev, mDev, nullptr);
    if (bHost) vkDestroyBuffer(dev, bHost, nullptr);
    if (bDev) vkDestroyBuffer(dev, bDev, nullptr);
    vkDestroyFence(dev, fence, nullptr);
    vkDestroyCommandPool(dev, pool, nullptr);
    vkDestroyDevice(dev, nullptr);
    vkDestroyInstance(inst, nullptr);
    FreeLibrary(vk);
}

/* ==================== 6. OPENCL BENCHMARKS (dynamic OpenCL.dll) ==================== */
typedef int32_t cl_int;
typedef uint32_t cl_uint;
typedef uint64_t cl_ulong;
typedef void* cl_platform_id;
typedef void* cl_device_id;
typedef void* cl_context;
typedef void* cl_command_queue;
typedef void* cl_mem;
typedef void* cl_program;
typedef void* cl_kernel;

static void run_opencl_bench() {
    HMODULE cl = LoadLibraryA("OpenCL.dll");
    if (!cl) { record("OpenCL", "cl_init", 0, "SKIP", {}, "OpenCL.dll not found"); return; }

    auto clGetPlatformIDs = (cl_int(WINAPI*)(cl_uint, cl_platform_id*, cl_uint*))GetProcAddress(cl, "clGetPlatformIDs");
    auto clGetDeviceIDs = (cl_int(WINAPI*)(cl_platform_id, cl_ulong, cl_uint, cl_device_id*, cl_uint*))GetProcAddress(cl, "clGetDeviceIDs");
    auto clGetDeviceInfo = (cl_int(WINAPI*)(cl_device_id, cl_uint, size_t, void*, size_t*))GetProcAddress(cl, "clGetDeviceInfo");
    auto clCreateContext = (cl_context(WINAPI*)(const void*, cl_uint, const cl_device_id*, void*, void*, cl_int*))GetProcAddress(cl, "clCreateContext");
    auto clCreateCommandQueue = (cl_command_queue(WINAPI*)(cl_context, cl_device_id, cl_ulong, cl_int*))GetProcAddress(cl, "clCreateCommandQueue");
    auto clCreateBuffer = (cl_mem(WINAPI*)(cl_context, cl_ulong, size_t, void*, cl_int*))GetProcAddress(cl, "clCreateBuffer");
    auto clEnqueueWriteBuffer = (cl_int(WINAPI*)(cl_command_queue, cl_mem, cl_uint, size_t, size_t, const void*, cl_uint, const void*, void*))GetProcAddress(cl, "clEnqueueWriteBuffer");
    auto clEnqueueReadBuffer = (cl_int(WINAPI*)(cl_command_queue, cl_mem, cl_uint, size_t, size_t, void*, cl_uint, const void*, void*))GetProcAddress(cl, "clEnqueueReadBuffer");
    auto clCreateProgramWithSource = (cl_program(WINAPI*)(cl_context, cl_uint, const char**, const size_t*, cl_int*))GetProcAddress(cl, "clCreateProgramWithSource");
    auto clBuildProgram = (cl_int(WINAPI*)(cl_program, cl_uint, const cl_device_id*, const char*, void*, void*))GetProcAddress(cl, "clBuildProgram");
    auto clCreateKernel = (cl_kernel(WINAPI*)(cl_program, const char*, cl_int*))GetProcAddress(cl, "clCreateKernel");
    auto clSetKernelArg = (cl_int(WINAPI*)(cl_kernel, cl_uint, size_t, const void*))GetProcAddress(cl, "clSetKernelArg");
    auto clEnqueueNDRangeKernel = (cl_int(WINAPI*)(cl_command_queue, cl_kernel, cl_uint, const size_t*, const size_t*, const size_t*, cl_uint, const void*, void*))GetProcAddress(cl, "clEnqueueNDRangeKernel");
    auto clFinish = (cl_int(WINAPI*)(cl_command_queue))GetProcAddress(cl, "clFinish");
    auto clReleaseMemObject = (cl_int(WINAPI*)(cl_mem))GetProcAddress(cl, "clReleaseMemObject");
    auto clReleaseKernel = (cl_int(WINAPI*)(cl_kernel))GetProcAddress(cl, "clReleaseKernel");
    auto clReleaseProgram = (cl_int(WINAPI*)(cl_program))GetProcAddress(cl, "clReleaseProgram");
    auto clReleaseCommandQueue = (cl_int(WINAPI*)(cl_command_queue))GetProcAddress(cl, "clReleaseCommandQueue");
    auto clReleaseContext = (cl_int(WINAPI*)(cl_context))GetProcAddress(cl, "clReleaseContext");

    cl_uint nplat = 0;
    if (!clGetPlatformIDs || clGetPlatformIDs(0, nullptr, &nplat) != 0 || nplat == 0) {
        record("OpenCL", "cl_init", 0, "SKIP", {}, "no OpenCL platforms");
        FreeLibrary(cl);
        return;
    }
    std::vector<cl_platform_id> plats(nplat);
    clGetPlatformIDs(nplat, plats.data(), nullptr);
    cl_device_id dev = nullptr;
    for (auto p : plats) {
        if (clGetDeviceIDs(p, 4 /* CL_DEVICE_TYPE_GPU */, 1, &dev, nullptr) == 0 && dev) break;
    }
    if (!dev) { record("OpenCL", "cl_init", 0, "SKIP", {}, "no GPU OpenCL device"); FreeLibrary(cl); return; }

    char dname[256] = {};
    clGetDeviceInfo(dev, 0x102B /* CL_DEVICE_NAME */, sizeof(dname), dname, nullptr);

    cl_int err = 0;
    cl_context ctx = clCreateContext(nullptr, 1, &dev, nullptr, nullptr, &err);
    cl_command_queue q = clCreateCommandQueue(ctx, dev, 0, &err);

    // 6a & 6b. 16 MB H2D / D2H bandwidth
    const size_t SZ = 16 * 1024 * 1024;
    std::vector<uint8_t> hbuf(SZ, 0x42);
    cl_mem dbuf = clCreateBuffer(ctx, 1 /* CL_MEM_READ_WRITE */, SZ, nullptr, &err);
    if (dbuf) {
        clEnqueueWriteBuffer(q, dbuf, 1, 0, SZ, hbuf.data(), 0, nullptr, nullptr);
        std::vector<double> samples;
        const int N_BW = 25;
        double t0 = now_ms();
        for (int i = 0; i < N_BW; i++) {
            double s0 = now_ms();
            clEnqueueWriteBuffer(q, dbuf, 1, 0, SZ, hbuf.data(), 0, nullptr, nullptr);
            samples.push_back(now_ms() - s0);
        }
        double dt = now_ms() - t0;
        record("OpenCL", "cl_h2d_16MB", (N_BW * 16.0) / (dt / 1000.0), "MB/s", samples, dname);

        samples.clear();
        t0 = now_ms();
        for (int i = 0; i < N_BW; i++) {
            double s0 = now_ms();
            clEnqueueReadBuffer(q, dbuf, 1, 0, SZ, hbuf.data(), 0, nullptr, nullptr);
            samples.push_back(now_ms() - s0);
        }
        dt = now_ms() - t0;
        record("OpenCL", "cl_d2h_16MB", (N_BW * 16.0) / (dt / 1000.0), "MB/s", samples);
        clReleaseMemObject(dbuf);
    }

    // 6c & 6d. Kernel launch latency + FP32 GFLOPS
    const char* ksrc =
        "__kernel void noop(__global float* out) { if (get_global_id(0) == 0) out[0] = 1.0f; }\n"
        "__kernel void fp32_mad(__global float* out, int iters) {\n"
        "  int gid = get_global_id(0);\n"
        "  float a = (float)(gid & 255) * 0.001f + 1.0f, b = 1.0001f, c = 0.9999f;\n"
        "  for (int i = 0; i < iters; i++) {\n"
        "    a = a * b + c; b = b * c + a; c = c * a + b; a = a * b + c;\n"
        "    a = a * b + c; b = b * c + a; c = c * a + b; a = a * b + c;\n"
        "  }\n"
        "  out[gid] = a + b + c;\n"
        "}\n";
    cl_program prog = clCreateProgramWithSource(ctx, 1, &ksrc, nullptr, &err);
    if (prog && clBuildProgram(prog, 1, &dev, nullptr, nullptr, nullptr) == 0) {
        const size_t N_WI = 65536;
        cl_mem out = clCreateBuffer(ctx, 1, N_WI * sizeof(float), nullptr, &err);
        cl_kernel kNoop = clCreateKernel(prog, "noop", &err);
        cl_kernel kMad = clCreateKernel(prog, "fp32_mad", &err);

        if (kNoop && out) {
            clSetKernelArg(kNoop, 0, sizeof(cl_mem), &out);
            size_t gs = 64;
            for (int i = 0; i < 10; i++) { clEnqueueNDRangeKernel(q, kNoop, 1, nullptr, &gs, nullptr, 0, nullptr, nullptr); clFinish(q); }
            std::vector<double> samples;
            const int N_L = 100;
            double t0 = now_ms();
            for (int i = 0; i < N_L; i++) {
                double s0 = now_ms();
                clEnqueueNDRangeKernel(q, kNoop, 1, nullptr, &gs, nullptr, 0, nullptr, nullptr);
                clFinish(q);
                samples.push_back(now_ms() - s0);
            }
            double dt = now_ms() - t0;
            record("OpenCL", "cl_kernel_launch_lat", (dt * 1000.0) / N_L, "us/launch", samples);
        }

        if (kMad && out) {
            int iters = 2048; // 8 MADs = 16 FLOPs per iter * 2048 * 65536 = 2.147 GFLOPs per dispatch
            clSetKernelArg(kMad, 0, sizeof(cl_mem), &out);
            clSetKernelArg(kMad, 1, sizeof(int), &iters);
            size_t gs = N_WI;
            clEnqueueNDRangeKernel(q, kMad, 1, nullptr, &gs, nullptr, 0, nullptr, nullptr);
            clFinish(q);
            std::vector<double> samples;
            const int N_K = 20;
            double t0 = now_ms();
            for (int i = 0; i < N_K; i++) {
                double s0 = now_ms();
                clEnqueueNDRangeKernel(q, kMad, 1, nullptr, &gs, nullptr, 0, nullptr, nullptr);
                clFinish(q);
                samples.push_back(now_ms() - s0);
            }
            double dt = now_ms() - t0;
            double total_gflops = (double)N_K * (double)N_WI * (double)iters * 16.0 / 1e9;
            record("OpenCL", "cl_fp32_compute", total_gflops / (dt / 1000.0), "GFLOPS", samples);
        }
        if (kNoop) clReleaseKernel(kNoop);
        if (kMad) clReleaseKernel(kMad);
        if (out) clReleaseMemObject(out);
    }
    if (prog) clReleaseProgram(prog);
    clReleaseCommandQueue(q);
    clReleaseContext(ctx);
    FreeLibrary(cl);
}

static void write_json(const char* path) {
    FILE* f = fopen(path, "w");
    if (!f) return;
    fprintf(f, "[\n");
    for (size_t i = 0; i < g_results.size(); i++) {
        const auto& r = g_results[i];
        fprintf(f, "  {\"api\":\"%s\",\"name\":\"%s\",\"value\":%.3f,\"unit\":\"%s\",\"p50_ms\":%.3f,\"p95_ms\":%.3f,\"p99_ms\":%.3f,\"note\":\"%s\"}%s\n",
                r.api.c_str(), r.name.c_str(), r.value, r.unit.c_str(),
                r.p50_ms, r.p95_ms, r.p99_ms, r.note.c_str(),
                (i + 1 < g_results.size()) ? "," : "");
    }
    fprintf(f, "]\n");
    fclose(f);
}

int main(int argc, char** argv) {
    QueryPerformanceFrequency(&g_qpf);
    const char* json_path = nullptr;
    for (int i = 1; i + 1 < argc; i++) {
        if (strcmp(argv[i], "--json") == 0) json_path = argv[i + 1];
    }
    printf("=== vgpu3d 6-API Baseline Benchmark (GDI, Win32, OpenGL, DirectX, Vulkan, OpenCL) ===\n");
    run_gdi_bench();
    run_win32_bench();
    run_opengl_bench();
    run_directx_bench();
    run_vulkan_bench();
    run_opencl_bench();
    if (json_path) write_json(json_path);
    printf("=== Benchmark complete (%zu metrics) ===\n", g_results.size());
    return 0;
}
