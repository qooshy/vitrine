// Vitrine native layer: one window, one D3D11 device, a GDI glyph atlas, read-only file access.
// Everything else (formats, animation, particles, UI) is Blood code in ../src.
#include <windows.h>
#include <windowsx.h>
#include <d3d11.h>
#include <dxgi1_4.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <stdio.h>
#include <stdint.h>
#include "shaders.inc"

#define F2 DXGI_FORMAT_R32G32_FLOAT
#define F3 DXGI_FORMAT_R32G32B32_FLOAT
#define F4 DXGI_FORMAT_R32G32B32A32_FLOAT
typedef struct { int32_t kind, x, y, a; } VtEvent;
enum { E_MOVE = 1, E_LDOWN, E_LUP, E_RDOWN, E_RUP, E_WHEEL, E_CHAR, E_KEY, E_SIZE, E_CLOSE, E_FOCUS, E_PAINT, E_MDOWN, E_MUP, E_LEAVE, E_DROP };

static HWND hwnd;
static VtEvent q[256]; static unsigned qh, qt;
static int W = 1280, H = 800, focused = 1, minimized, occluded, resized; static float scale = 1;
static ID3D11Device *dev; static ID3D11DeviceContext *ctx; static IDXGISwapChain3 *sc;
static ID3D11RenderTargetView *rtMs, *rtBack; static ID3D11DepthStencilView *dsv; static ID3D11Texture2D *msTex, *dsTex;
static ID3D11VertexShader *vsModel, *vsQuad, *vsMesh, *vsSkinFx, *vsGrid, *vsUi;
static ID3D11PixelShader *psModel, *psMat, *psAspect, *psFx, *psGrid, *psUi, *psDown, *psUp; static ID3D11VertexShader *vsFull;
static ID3D11InputLayout *ilSkin, *ilQuad, *ilMesh, *ilUi;
static ID3D11Buffer *cbFrame, *cbFx, *cbMat, *vbDyn, *vbUi, *ibQuad, *bBones; static ID3D11ShaderResourceView *svBones;
static UINT vbDynCap, vbUiCap, bonesCap;
static ID3D11BlendState *bl[6]; static ID3D11DepthStencilState *ds[3], *dsx[2][4]; static ID3D11DepthStencilView *dsvRead; static ID3D11ShaderResourceView *svDepth, *svScene; static ID3D11Texture2D *sceneTex; static int sceneFresh, reading, glowing; static ID3D11Texture2D *glowMs; static ID3D11RenderTargetView *rtGlow, *rtMip[5]; static ID3D11ShaderResourceView *svMip[5]; static ID3D11Texture2D *mipTex[5]; static int mipW[5], mipH[5]; static ID3D11RasterizerState *rs[4]; static ID3D11SamplerState *smp[4];
static ID3D11ShaderResourceView *atlas, *white;
#define MAXR 2048
static ID3D11ShaderResourceView *tex[MAXR]; static ID3D11Buffer *buf[MAXR];
#define REL(x) do { if (x) { IUnknown_Release((IUnknown*)(x)); (x) = 0; } } while (0)

static void push(int k, int x, int y, int a) {
  if (k == E_MOVE && qt != qh && q[(qt - 1) & 255].kind == E_MOVE) { q[(qt - 1) & 255].x = x; q[(qt - 1) & 255].y = y; return; }
  if (qt - qh < 256) { q[qt & 255] = (VtEvent){ k, x, y, a }; qt++; }
}
static HANDLE frameReady; static int every = 1;
static void refresh(void) { MONITORINFOEXW mi = { { sizeof mi } }; DEVMODEW m = { 0 }; m.dmSize = sizeof m; if (GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), (MONITORINFO*)&mi) && EnumDisplaySettingsW(mi.szDevice, ENUM_CURRENT_SETTINGS, &m)) every = max(1, min(4, (int)(m.dmDisplayFrequency + 20) / 60)); }
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
  int x = GET_X_LPARAM(l), y = GET_Y_LPARAM(l);
  switch (m) {
  case WM_MOUSEMOVE: { TRACKMOUSEEVENT t = { sizeof t, TME_LEAVE, h, 0 }; TrackMouseEvent(&t); push(E_MOVE, x, y, 0); return 0; }
  case WM_MOUSELEAVE: push(E_LEAVE, 0, 0, 0); return 0;
  case WM_LBUTTONDOWN: SetCapture(h); push(E_LDOWN, x, y, 0); return 0;
  case WM_LBUTTONUP: ReleaseCapture(); push(E_LUP, x, y, 0); return 0;
  case WM_RBUTTONDOWN: SetCapture(h); push(E_RDOWN, x, y, 0); return 0;
  case WM_RBUTTONUP: ReleaseCapture(); push(E_RUP, x, y, 0); return 0;
  case WM_MBUTTONDOWN: SetCapture(h); push(E_MDOWN, x, y, 0); return 0;
  case WM_MBUTTONUP: ReleaseCapture(); push(E_MUP, x, y, 0); return 0;
  case WM_MOUSEWHEEL: { POINT p = { x, y }; ScreenToClient(h, &p); push(E_WHEEL, p.x, p.y, GET_WHEEL_DELTA_WPARAM(w)); return 0; }
  case WM_CHAR: push(E_CHAR, 0, 0, (int)w); return 0;
  case WM_KEYDOWN: push(E_KEY, GetKeyState(VK_CONTROL) < 0, GetKeyState(VK_SHIFT) < 0, (int)w); return 0;
  case WM_SIZE: minimized = w == SIZE_MINIMIZED; if (!minimized && LOWORD(l) && HIWORD(l)) { W = LOWORD(l); H = HIWORD(l); resized = 1; } push(E_SIZE, 0, 0, 0); return 0;
  case WM_SETFOCUS: case WM_KILLFOCUS: focused = m == WM_SETFOCUS; push(E_FOCUS, 0, 0, focused); return 0;
  case WM_PAINT: ValidateRect(h, 0); push(E_PAINT, 0, 0, 0); return 0;
  case WM_ERASEBKGND: return 1;
  case WM_GETMINMAXINFO: ((MINMAXINFO*)l)->ptMinTrackSize = (POINT){ (LONG)(860 * scale), (LONG)(520 * scale) }; return 0;
  case WM_DPICHANGED: { RECT *r = (RECT*)l; scale = LOWORD(w) / 96.f; SetWindowPos(h, 0, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE); push(E_SIZE, 0, 0, 1); return 0; }
  case WM_DISPLAYCHANGE: case WM_EXITSIZEMOVE: refresh(); return 0;
  case WM_DROPFILES: { extern void took(HDROP); took((HDROP)w); push(E_DROP, 0, 0, 0); return 0; }
  case WM_CLOSE: push(E_CLOSE, 0, 0, 0); return 0;
  }
  return DefWindowProcW(h, m, w, l);
}

static ID3D11Buffer *mkbuf(UINT size, UINT bind, const void *data, int dyn) {
  D3D11_BUFFER_DESC d = { size, dyn ? D3D11_USAGE_DYNAMIC : D3D11_USAGE_IMMUTABLE, bind, dyn ? D3D11_CPU_ACCESS_WRITE : 0, 0, 0 };
  D3D11_SUBRESOURCE_DATA s = { data, 0, 0 }; ID3D11Buffer *b = 0;
  ID3D11Device_CreateBuffer(dev, &d, data ? &s : 0, &b); return b;
}
static void upload(ID3D11Buffer *b, const void *p, size_t n) {
  D3D11_MAPPED_SUBRESOURCE m;
  if (b && SUCCEEDED(ID3D11DeviceContext_Map(ctx, (ID3D11Resource*)b, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, p, n); ID3D11DeviceContext_Unmap(ctx, (ID3D11Resource*)b, 0); }
}
static void targets(void) {
  ID3D11DeviceContext_OMSetRenderTargets(ctx, 0, 0, 0);
  REL(rtMs); REL(rtBack); REL(dsv); REL(msTex); REL(dsTex); REL(dsvRead); REL(svDepth); REL(svScene); REL(sceneTex); REL(glowMs); REL(rtGlow); for (int i = 0; i < 5; i++) { REL(rtMip[i]); REL(svMip[i]); REL(mipTex[i]); }
  IDXGISwapChain3_ResizeBuffers(sc, 0, W, H, DXGI_FORMAT_UNKNOWN, DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT);
  D3D11_TEXTURE2D_DESC d = { W, H, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, { 4, 0 }, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET, 0, 0 };
  ID3D11Device_CreateTexture2D(dev, &d, 0, &msTex); ID3D11Device_CreateRenderTargetView(dev, (ID3D11Resource*)msTex, 0, &rtMs);
  d.Format = DXGI_FORMAT_R8G8B8A8_UNORM; ID3D11Device_CreateTexture2D(dev, &d, 0, &glowMs); ID3D11Device_CreateRenderTargetView(dev, (ID3D11Resource*)glowMs, 0, &rtGlow);
  for (int i = 0; i < 5; i++) { // full size first, for the resolve, then halves
    mipW[i] = max(1, W >> i); mipH[i] = max(1, H >> i); D3D11_TEXTURE2D_DESC m = { mipW[i], mipH[i], 1, 1, i ? DXGI_FORMAT_R11G11B10_FLOAT : DXGI_FORMAT_R8G8B8A8_UNORM, { 1, 0 }, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE, 0, 0 };
    ID3D11Device_CreateTexture2D(dev, &m, 0, &mipTex[i]); ID3D11Device_CreateRenderTargetView(dev, (ID3D11Resource*)mipTex[i], 0, &rtMip[i]); ID3D11Device_CreateShaderResourceView(dev, (ID3D11Resource*)mipTex[i], 0, &svMip[i]);
  }
  d.Format = DXGI_FORMAT_R24G8_TYPELESS; d.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
  ID3D11Device_CreateTexture2D(dev, &d, 0, &dsTex);
  D3D11_DEPTH_STENCIL_VIEW_DESC dd = { DXGI_FORMAT_D24_UNORM_S8_UINT, D3D11_DSV_DIMENSION_TEXTURE2DMS, 0 }; ID3D11Device_CreateDepthStencilView(dev, (ID3D11Resource*)dsTex, &dd, &dsv);
  dd.Flags = D3D11_DSV_READ_ONLY_DEPTH; ID3D11Device_CreateDepthStencilView(dev, (ID3D11Resource*)dsTex, &dd, &dsvRead);
  D3D11_SHADER_RESOURCE_VIEW_DESC sd = { DXGI_FORMAT_R24_UNORM_X8_TYPELESS, D3D11_SRV_DIMENSION_TEXTURE2DMS }; ID3D11Device_CreateShaderResourceView(dev, (ID3D11Resource*)dsTex, &sd, &svDepth);
  ID3D11Texture2D *bb; IDXGISwapChain3_GetBuffer(sc, 0, &IID_ID3D11Texture2D, (void**)&bb);
  ID3D11Device_CreateRenderTargetView(dev, (ID3D11Resource*)bb, 0, &rtBack); ID3D11Texture2D_Release(bb); resized = 0;
}

int32_t vt_init(int32_t hidden) {
  HDC dc = GetDC(0); scale = GetDeviceCaps(dc, LOGPIXELSX) / 96.f; ReleaseDC(0, dc);
  WNDCLASSW wc = { 0, proc, 0, 0, GetModuleHandleW(0), 0, LoadCursorW(0, IDC_ARROW), 0, 0, L"Vitrine" };
  RegisterClassW(&wc);
  RECT r = { 0, 0, (LONG)(1280 * scale), (LONG)(780 * scale) }; AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, 0);
  hwnd = CreateWindowExW(0, L"Vitrine", L"Vitrine", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left, r.bottom - r.top, 0, 0, wc.hInstance, 0);
  if (!hwnd) return 1;
  static const uint8_t ic[] = {
#embed "icon48.png"
  };
  HICON icon = CreateIconFromResourceEx((BYTE*)ic, sizeof ic, TRUE, 0x00030000, 48, 48, 0);
  SendMessageW(hwnd, WM_SETICON, ICON_BIG, (LPARAM)icon); SendMessageW(hwnd, WM_SETICON, ICON_SMALL, (LPARAM)icon);
  DragAcceptFiles(hwnd, TRUE); BOOL dark = 1; DwmSetWindowAttribute(hwnd, 20, &dark, sizeof dark);
  GetClientRect(hwnd, &r); W = r.right; H = r.bottom;
  D3D_FEATURE_LEVEL fl = D3D_FEATURE_LEVEL_11_0;
  UINT fl2 = D3D11_CREATE_DEVICE_SINGLETHREADED | D3D11_CREATE_DEVICE_PREVENT_INTERNAL_THREADING_OPTIMIZATIONS;
  DXGI_SWAP_CHAIN_DESC sd = { { W, H, { 0, 0 }, DXGI_FORMAT_R8G8B8A8_UNORM }, { 1, 0 }, DXGI_USAGE_RENDER_TARGET_OUTPUT, 2, hwnd, TRUE, DXGI_SWAP_EFFECT_FLIP_DISCARD, DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT };
  IDXGISwapChain *s0; 
  if (FAILED(D3D11CreateDeviceAndSwapChain(0, D3D_DRIVER_TYPE_HARDWARE, 0, fl2, &fl, 1, D3D11_SDK_VERSION, &sd, &s0, &dev, 0, &ctx))) return 2;
  IDXGISwapChain_QueryInterface(s0, &IID_IDXGISwapChain3, (void**)&sc); IDXGISwapChain_Release(s0);
  IDXGISwapChain3_SetMaximumFrameLatency(sc, 1); frameReady = IDXGISwapChain3_GetFrameLatencyWaitableObject(sc);
#define VS(n) ID3D11Device_CreateVertexShader(dev, n##_cso, sizeof n##_cso, 0, &n)
#define PS(n) ID3D11Device_CreatePixelShader(dev, n##_cso, sizeof n##_cso, 0, &n)
  VS(vsModel); VS(vsQuad); VS(vsMesh); VS(vsSkinFx); VS(vsGrid); VS(vsUi); PS(psModel); PS(psMat); PS(psAspect); PS(psFx); PS(psGrid); PS(psUi); VS(vsFull); PS(psDown); PS(psUp);
  D3D11_INPUT_ELEMENT_DESC a[] = { { "P", 0, F3, 0, 0 }, { "B", 0, DXGI_FORMAT_R8G8B8A8_UINT, 0, 12 }, { "W", 0, F4, 0, 16 }, { "N", 0, F3, 0, 32 }, { "T", 0, F2, 0, 44 } };
  ID3D11Device_CreateInputLayout(dev, a, 5, vsModel_cso, sizeof vsModel_cso, &ilSkin);
  D3D11_INPUT_ELEMENT_DESC b[] = { { "P", 0, F3, 0, 0 }, { "C", 0, F4, 0, 12 }, { "TA", 0, F2, 0, 28 }, { "TB", 0, F2, 0, 36 }, { "TC", 0, F2, 0, 44 }, { "M", 0, F3, 0, 52 } };
  ID3D11Device_CreateInputLayout(dev, b, 6, vsQuad_cso, sizeof vsQuad_cso, &ilQuad);
  D3D11_INPUT_ELEMENT_DESC c[] = { { "P", 0, F3, 0, 0 }, { "T", 0, F2, 0, 12 }, { "N", 0, F3, 0, 20 }, { "C", 0, DXGI_FORMAT_B8G8R8A8_UNORM, 0, 32 } };
  ID3D11Device_CreateInputLayout(dev, c, 4, vsMesh_cso, sizeof vsMesh_cso, &ilMesh);
  D3D11_INPUT_ELEMENT_DESC u[] = { { "P", 0, F2, 0, 0 }, { "T", 0, F2, 0, 8 }, { "C", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, 16 }, { "R", 0, F3, 0, 20 } };
  ID3D11Device_CreateInputLayout(dev, u, 4, vsUi_cso, sizeof vsUi_cso, &ilUi);
  cbFrame = mkbuf(112, D3D11_BIND_CONSTANT_BUFFER, 0, 1); cbMat = mkbuf(160, D3D11_BIND_CONSTANT_BUFFER, 0, 1); cbFx = mkbuf(272, D3D11_BIND_CONSTANT_BUFFER, 0, 1);
  static uint16_t ix[6 * 8192]; for (int i = 0; i < 8192; i++) { uint16_t v = i * 4; uint16_t t[6] = { v, v + 1, v + 2, v + 2, v + 1, v + 3 }; memcpy(ix + i * 6, t, 12); }
  ibQuad = mkbuf(sizeof ix, D3D11_BIND_INDEX_BUFFER, ix, 0);
  // blend: 0 off, 1 alpha, 2 add, 3 subtract (dst * (1 - src))
  for (int i = 0; i < 4; i++) {
    D3D11_BLEND_DESC d = { 0 }; d.IndependentBlendEnable = 1; d.RenderTarget[1].RenderTargetWriteMask = i < 2 ? 15 : 0; d.RenderTarget[1].SrcBlend = d.RenderTarget[1].SrcBlendAlpha = D3D11_BLEND_ONE; d.RenderTarget[1].DestBlend = d.RenderTarget[1].DestBlendAlpha = D3D11_BLEND_ZERO; d.RenderTarget[1].BlendOp = d.RenderTarget[1].BlendOpAlpha = D3D11_BLEND_OP_ADD; D3D11_RENDER_TARGET_BLEND_DESC *t = &d.RenderTarget[0]; t->BlendEnable = i > 0; t->RenderTargetWriteMask = 15;
    t->BlendOp = t->BlendOpAlpha = D3D11_BLEND_OP_ADD; t->SrcBlendAlpha = D3D11_BLEND_ZERO; t->DestBlendAlpha = D3D11_BLEND_ONE;
    t->SrcBlend = i == 1 ? D3D11_BLEND_SRC_ALPHA : i == 3 ? D3D11_BLEND_ZERO : D3D11_BLEND_ONE;
    t->DestBlend = i == 1 ? D3D11_BLEND_INV_SRC_ALPHA : i == 3 ? D3D11_BLEND_INV_SRC_COLOR : D3D11_BLEND_ONE;
    ID3D11Device_CreateBlendState(dev, &d, &bl[i]);
  }
  for (int i = 4; i < 6; i++) { // 4 leaves a mask in the picture's alpha, 5 paints through that mask
    D3D11_BLEND_DESC d = { 0 }; d.IndependentBlendEnable = 1; d.RenderTarget[0] = i == 4 ? (D3D11_RENDER_TARGET_BLEND_DESC){ 0, D3D11_BLEND_ONE, D3D11_BLEND_ZERO, D3D11_BLEND_OP_ADD, D3D11_BLEND_ONE, D3D11_BLEND_ZERO, D3D11_BLEND_OP_ADD, 8 } : (D3D11_RENDER_TARGET_BLEND_DESC){ 1, D3D11_BLEND_DEST_ALPHA, D3D11_BLEND_INV_DEST_ALPHA, D3D11_BLEND_OP_ADD, D3D11_BLEND_ZERO, D3D11_BLEND_ONE, D3D11_BLEND_OP_ADD, 7 };
    ID3D11Device_CreateBlendState(dev, &d, &bl[i]);
  }
  for (int i = 0; i < 3; i++) { D3D11_DEPTH_STENCIL_DESC d = { i < 2, i == 0 ? D3D11_DEPTH_WRITE_MASK_ALL : D3D11_DEPTH_WRITE_MASK_ZERO, D3D11_COMPARISON_LESS_EQUAL }; ID3D11Device_CreateDepthStencilState(dev, &d, &ds[i]); }
  for (int w = 0; w < 2; w++) for (int m = 0; m < 4; m++) { // stencil: 0 off, 1 write, 2 inside, 3 outside
    D3D11_DEPTH_STENCILOP_DESC o = { D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP, m == 1 ? D3D11_STENCIL_OP_REPLACE : D3D11_STENCIL_OP_KEEP, m == 2 ? D3D11_COMPARISON_EQUAL : m == 3 ? D3D11_COMPARISON_NOT_EQUAL : D3D11_COMPARISON_ALWAYS };
    D3D11_DEPTH_STENCIL_DESC d = { 1, w ? D3D11_DEPTH_WRITE_MASK_ALL : D3D11_DEPTH_WRITE_MASK_ZERO, D3D11_COMPARISON_LESS_EQUAL, m > 0, 255, 255, o, o }; ID3D11Device_CreateDepthStencilState(dev, &d, &dsx[w][m]);
  }
  for (int i = 0; i < 4; i++) { D3D11_RASTERIZER_DESC d = { D3D11_FILL_SOLID, i & 1 ? D3D11_CULL_BACK : D3D11_CULL_NONE, 0, i & 2 ? -200 : 0, 0, i & 2 ? -1.f : 0, 1, 0, 1, 0 }; ID3D11Device_CreateRasterizerState(dev, &d, &rs[i]); }
  D3D11_TEXTURE_ADDRESS_MODE am[4] = { D3D11_TEXTURE_ADDRESS_WRAP, D3D11_TEXTURE_ADDRESS_MIRROR, D3D11_TEXTURE_ADDRESS_CLAMP, D3D11_TEXTURE_ADDRESS_BORDER };
  for (int i = 0; i < 4; i++) { D3D11_SAMPLER_DESC d = { D3D11_FILTER_ANISOTROPIC, am[i], am[i], am[i], 0, 4, D3D11_COMPARISON_NEVER, { 0 }, 0, D3D11_FLOAT32_MAX }; ID3D11Device_CreateSamplerState(dev, &d, &smp[i]); }
  uint32_t wp = ~0u; D3D11_TEXTURE2D_DESC wd = { 1, 1, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, { 1, 0 }, D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE }; D3D11_SUBRESOURCE_DATA ws = { &wp, 4, 0 }; ID3D11Texture2D *wt;
  ID3D11Device_CreateTexture2D(dev, &wd, &ws, &wt); ID3D11Device_CreateShaderResourceView(dev, (ID3D11Resource*)wt, 0, &white); ID3D11Texture2D_Release(wt);
  targets();
  refresh();
  if (!hidden) { ShowWindow(hwnd, SW_SHOWDEFAULT); }
  return 0;
}
void vt_title(const uint8_t *s, size_t n) { wchar_t w[256]; int k = MultiByteToWideChar(CP_UTF8, 0, (const char*)s, (int)n, w, 255); w[k] = 0; SetWindowTextW(hwnd, w); }
void vt_wait(int32_t ms) { if (qh == qt) MsgWaitForMultipleObjectsEx(0, 0, ms < 0 ? INFINITE : (DWORD)ms, QS_ALLINPUT, MWMO_INPUTAVAILABLE); }
int32_t vt_poll(VtEvent *e) {
  MSG m; while (qh == qt && PeekMessageW(&m, 0, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); }
  if (qh == qt) return 0; *e = q[qh++ & 255]; return 1;
}
float vt_width(void) { return (float)W; }
float vt_height(void) { return (float)H; }
float vt_scale(void) { return scale; }
int32_t vt_visible(void) { return !minimized; }
double vt_time(void) { static LARGE_INTEGER f; LARGE_INTEGER t; if (!f.QuadPart) QueryPerformanceFrequency(&f); QueryPerformanceCounter(&t); return (double)t.QuadPart / f.QuadPart; }
// Milliseconds since Windows started this process: the honest startup number.
double vt_uptime(void) { FILETIME c, e, k, u, n; GetProcessTimes(GetCurrentProcess(), &c, &e, &k, &u); GetSystemTimePreciseAsFileTime(&n); return (double)(*(int64_t*)&n - *(int64_t*)&c) / 1e4; }

// Shares everything, including delete: the League patcher is never blocked by a read here.
static HANDLE fh = INVALID_HANDLE_VALUE;
int64_t vt_open(const uint8_t *p, size_t n) {
  wchar_t w[1024]; int k = MultiByteToWideChar(CP_UTF8, 0, (const char*)p, (int)n, w, 1023); w[k] = 0;
  if (fh != INVALID_HANDLE_VALUE) CloseHandle(fh);
  fh = CreateFileW(w, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, 0, OPEN_EXISTING, 0, 0);
  LARGE_INTEGER s; if (fh == INVALID_HANDLE_VALUE || !GetFileSizeEx(fh, &s)) return -1; return s.QuadPart;
}
int64_t vt_read(uint64_t at, uint8_t *b, size_t n) { OVERLAPPED o = { 0 }; o.Offset = (DWORD)at; o.OffsetHigh = (DWORD)(at >> 32); DWORD g = 0; ReadFile(fh, b, (DWORD)n, &g, &o); return g; }
// ---- a LeagueSkins collection on this PC: skins\<champion>\<skin>\<skin>.fantome, chromas one folder deeper ----
static wchar_t packs[MAX_PATH];
static int is_there(const wchar_t *p) { return GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES; }
// Accepts the collection's own folder or the `skins` folder in it; it must hold folders named by number.
static int use_packs(const wchar_t *p) {
  wchar_t q[MAX_PATH], all[MAX_PATH]; size_t n = wcslen(p); if (!n || n > MAX_PATH - 16) return 0; wcscpy_s(q, MAX_PATH, p);
  for (wchar_t *c = q; *c; c++) if (*c == '/') *c = '\\';
  while (n > 3 && q[n - 1] == '\\') q[--n] = 0;
  for (int pass = 0; pass < 2; pass++) {
    _snwprintf_s(all, MAX_PATH, _TRUNCATE, pass ? L"%s\\*" : L"%s\\skins\\*", q); WIN32_FIND_DATAW f; HANDLE h = FindFirstFileW(all, &f); int ok = 0; if (h == INVALID_HANDLE_VALUE) continue;
    do { const wchar_t *c = f.cFileName; if (!(f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue; while (*c >= '0' && *c <= '9') c++; ok = !*c; } while (!ok && FindNextFileW(h, &f));
    FindClose(h); if (ok) { _snwprintf_s(packs, MAX_PATH, _TRUNCATE, pass ? L"%s" : L"%s\\skins", q); return 1; }
  }
  return 0;
}
// The one setting Vitrine keeps: a text file with that folder's path.
static int note_path(wchar_t *q, int make) {
  wchar_t d[MAX_PATH]; if (SHGetFolderPathW(0, CSIDL_LOCAL_APPDATA, 0, 0, d) != S_OK || _snwprintf_s(q, MAX_PATH, _TRUNCATE, L"%s\\Vitrine", d) < 0) return 0;
  if (make) CreateDirectoryW(q, 0); return wcscat_s(q, MAX_PATH, L"\\leagueskins.txt") == 0;
}
// Uses the folder given, else the one chosen before, else looks where a download usually lands.
void vt_packs(const uint8_t *p, size_t n) {
  wchar_t w[MAX_PATH], q[MAX_PATH]; packs[0] = 0; if (n) { int k = MultiByteToWideChar(CP_UTF8, 0, (const char*)p, (int)n, w, MAX_PATH - 1); w[k] = 0; use_packs(w); return; }
  if (note_path(q, 0)) { HANDLE f = CreateFileW(q, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0); if (f != INVALID_HANDLE_VALUE) { char b[MAX_PATH * 3]; DWORD g = 0; ReadFile(f, b, sizeof b, &g, 0); CloseHandle(f); int k = MultiByteToWideChar(CP_UTF8, 0, b, (int)g, w, MAX_PATH - 1); w[k] = 0; if (use_packs(w)) return; } }
  static const int at[] = { CSIDL_PERSONAL, CSIDL_PROFILE, CSIDL_DESKTOPDIRECTORY }; static const wchar_t *sub[] = { L"", L"\\Downloads", L"" }, *name[] = { L"LeagueSkins-main", L"LeagueSkins", L"LeagueSkins-main\\LeagueSkins-main" };
  for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) { wchar_t d[MAX_PATH]; if (SHGetFolderPathW(0, at[i], 0, 0, d) == S_OK && _snwprintf_s(q, MAX_PATH, _TRUNCATE, L"%s%s\\%s", d, sub[i], name[j]) > 0 && use_packs(q)) return; }
}
// The end of the folder's path, enough to recognise it.
size_t vt_packs_name(uint8_t *b, size_t n) {
  if (!packs[0]) return 0; const wchar_t *c = packs + wcslen(packs); int cuts = 0; while (c > packs && !(c[-1] == '\\' && ++cuts == 3)) c--;
  int k = WideCharToMultiByte(CP_UTF8, 0, c, -1, (char*)b, (int)n, 0, 0); return k > 0 ? k - 1 : 0;
}
// The mod last dropped on the window or chosen in the dialog.
static wchar_t taken[MAX_PATH * 4];
void took(HDROP h) { taken[0] = 0; DragQueryFileW(h, 0, taken, MAX_PATH * 4); DragFinish(h); }
size_t vt_dropped(uint8_t *b, size_t n) { int k = WideCharToMultiByte(CP_UTF8, 0, taken, -1, (char*)b, (int)n, 0, 0); return k > 0 ? k - 1 : 0; }
int32_t vt_exists(const uint8_t *p, size_t n) { wchar_t w[1024]; int k = MultiByteToWideChar(CP_UTF8, 0, (const char*)p, (int)n, w, 1023); w[k] = 0; return is_there(w); }
size_t vt_local(uint8_t *b, size_t n) { wchar_t d[MAX_PATH]; if (SHGetFolderPathW(0, CSIDL_LOCAL_APPDATA, 0, 0, d) != S_OK) return 0; int k = WideCharToMultiByte(CP_UTF8, 0, d, -1, (char*)b, (int)n, 0, 0); return k > 0 ? k - 1 : 0; }
int32_t vt_ask_mod(uint32_t english) {
  HRESULT co = CoInitializeEx(0, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE); IFileOpenDialog *d = 0; int32_t r = 0;
  if (SUCCEEDED(CoCreateInstance(&CLSID_FileOpenDialog, 0, CLSCTX_INPROC_SERVER, &IID_IFileOpenDialog, (void**)&d))) {
    COMDLG_FILTERSPEC f[2] = { { english ? L"Custom skins" : L"Skins personnalis\u00e9s", L"*.fantome;*.modpkg;*.zip" }, { english ? L"All files" : L"Tous les fichiers", L"*.*" } }; IFileOpenDialog_SetFileTypes(d, 2, f);
    IShellItem *it = 0; wchar_t *w = 0;
    if (SUCCEEDED(IFileOpenDialog_Show(d, hwnd)) && SUCCEEDED(IFileOpenDialog_GetResult(d, &it))) { if (SUCCEEDED(IShellItem_GetDisplayName(it, SIGDN_FILESYSPATH, &w))) { r = wcslen(w) < MAX_PATH * 4; if (r) wcscpy_s(taken, MAX_PATH * 4, w); CoTaskMemFree(w); } IShellItem_Release(it); }
    IFileOpenDialog_Release(d);
  }
  if (SUCCEEDED(co)) CoUninitialize(); return r;
}
// Asks for the folder with Windows' own picker and remembers it. 1 chosen, 0 cancelled, -1 no numbered folders in it.
int32_t vt_packs_ask(uint32_t english) {
  HRESULT co = CoInitializeEx(0, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE); IFileOpenDialog *d = 0; int32_t r = 0;
  if (SUCCEEDED(CoCreateInstance(&CLSID_FileOpenDialog, 0, CLSCTX_INPROC_SERVER, &IID_IFileOpenDialog, (void**)&d))) {
    DWORD o = 0; IFileOpenDialog_GetOptions(d, &o); IFileOpenDialog_SetOptions(d, o | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
    IFileOpenDialog_SetTitle(d, english ? L"Choose your LeagueSkins folder" : L"Choisissez votre dossier LeagueSkins");
    IShellItem *at = 0; if (packs[0] && SUCCEEDED(SHCreateItemFromParsingName(packs, 0, &IID_IShellItem, (void**)&at))) { IFileOpenDialog_SetFolder(d, at); IShellItem_Release(at); }
    IShellItem *it = 0; wchar_t *w = 0;
    if (SUCCEEDED(IFileOpenDialog_Show(d, hwnd)) && SUCCEEDED(IFileOpenDialog_GetResult(d, &it))) {
      if (SUCCEEDED(IShellItem_GetDisplayName(it, SIGDN_FILESYSPATH, &w))) { r = use_packs(w) ? 1 : -1; CoTaskMemFree(w); } IShellItem_Release(it);
    }
    IFileOpenDialog_Release(d);
  }
  if (SUCCEEDED(co)) CoUninitialize();
  wchar_t q[MAX_PATH]; char b[MAX_PATH * 3]; int k = r == 1 ? WideCharToMultiByte(CP_UTF8, 0, packs, -1, b, sizeof b, 0, 0) : 0;
  if (k > 1 && note_path(q, 1)) { HANDLE f = CreateFileW(q, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0); if (f != INVALID_HANDLE_VALUE) { DWORD g; WriteFile(f, b, k - 1, &g, 0); CloseHandle(f); } }
  if (r < 0) MessageBoxW(hwnd, english ? L"That folder has no skins in it. Choose the LeagueSkins folder, or the \"skins\" folder inside it." : L"Ce dossier ne contient pas de skins. Choisissez le dossier LeagueSkins, ou le dossier \u00ab skins \u00bb qu'il contient.", L"Vitrine", MB_OK | MB_ICONINFORMATION);
  return r;
}
// Finds a skin there: 0 nothing, 1 its file, 2 only the champion's folder. With `open`, File Explorer shows it; nothing is run or changed.
int32_t vt_pack(uint32_t id, int32_t open) {
  if (!packs[0]) return 0; wchar_t champ[MAX_PATH], dir[MAX_PATH], file[MAX_PATH], arg[MAX_PATH + 16]; int kind = 1;
  if (_snwprintf_s(champ, MAX_PATH, _TRUNCATE, L"%s\\%u", packs, id / 1000) < 0 || !is_there(champ)) return 0;
  if (_snwprintf_s(dir, MAX_PATH, _TRUNCATE, L"%s\\%u", champ, id) < 0) return 0;
  if (!is_there(dir)) {
    wchar_t all[MAX_PATH]; WIN32_FIND_DATAW f; int hit = 0; if (_snwprintf_s(all, MAX_PATH, _TRUNCATE, L"%s\\*", champ) < 0) return 0;
    HANDLE h = FindFirstFileW(all, &f); if (h != INVALID_HANDLE_VALUE) { do { if (f.cFileName[0] != '.' && _snwprintf_s(dir, MAX_PATH, _TRUNCATE, L"%s\\%s\\%u", champ, f.cFileName, id) > 0 && is_there(dir)) { hit = 1; break; } } while (FindNextFileW(h, &f)); FindClose(h); }
    if (!hit) { kind = 2; wcscpy_s(dir, MAX_PATH, champ); }
  }
  if (!open) return kind;
  int whole = kind == 1 && _snwprintf_s(file, MAX_PATH, _TRUNCATE, L"%s\\%u.fantome", dir, id) > 0 && is_there(file);
  _snwprintf_s(arg, MAX_PATH + 16, _TRUNCATE, whole ? L"/select,\"%s\"" : L"\"%s\"", whole ? file : dir);
  ShellExecuteW(hwnd, L"open", L"explorer.exe", arg, 0, SW_SHOWNORMAL); return kind;
}

void vt_close(void) { if (fh != INVALID_HANDLE_VALUE) CloseHandle(fh); fh = INVALID_HANDLE_VALUE; }

static const uint8_t names[] = {
#embed "names.zst"
};
size_t vt_names(uint8_t *b, size_t n) { if (n >= sizeof names) memcpy(b, names, sizeof names); return sizeof names; }

// Sleeps until the display can take a frame. Blocking in Present instead makes the driver spin a core.
void vt_ready(void) { WaitForSingleObjectEx(frameReady, 100, FALSE); }

static uint32_t slot(void **t) { for (uint32_t i = 1; i < MAXR; i++) if (!t[i]) return i; return 0; }
// mips are stored largest first here; off[] holds each level's byte offset
uint32_t vt_tex(uint32_t w, uint32_t h, uint32_t fmt, uint32_t mips, const uint32_t *off, size_t noff, const uint8_t *d, size_t n) {
  uint32_t id = slot((void**)tex); if (!id || noff < mips || mips > 15) return 0;
  DXGI_FORMAT f = fmt == 1 ? DXGI_FORMAT_BC1_UNORM : fmt == 2 ? DXGI_FORMAT_BC2_UNORM : fmt == 3 ? DXGI_FORMAT_BC3_UNORM : fmt == 5 ? DXGI_FORMAT_BC5_UNORM : fmt == 4 ? DXGI_FORMAT_B8G8R8A8_UNORM : fmt == 7 ? DXGI_FORMAT_BC7_UNORM : DXGI_FORMAT_R8G8B8A8_UNORM;
  int bc = fmt == 1 || fmt == 2 || fmt == 3 || fmt == 5 || fmt == 7; UINT bs = fmt == 1 ? 8 : 16;
  D3D11_TEXTURE2D_DESC td = { w, h, mips, 1, f, { 1, 0 }, D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE }; D3D11_SUBRESOURCE_DATA s[16];
  for (uint32_t i = 0; i < mips; i++) {
    uint32_t mw = max(1, w >> i), mh = max(1, h >> i), pitch = bc ? (mw + 3) / 4 * bs : mw * 4, rows = bc ? (mh + 3) / 4 : mh;
    if ((uint64_t)off[i] + (uint64_t)pitch * rows > n) return 0; s[i] = (D3D11_SUBRESOURCE_DATA){ d + off[i], pitch, 0 };
  }
  ID3D11Texture2D *t; if (FAILED(ID3D11Device_CreateTexture2D(dev, &td, s, &t))) return 0;
  ID3D11Device_CreateShaderResourceView(dev, (ID3D11Resource*)t, 0, &tex[id]); ID3D11Texture2D_Release(t); return tex[id] ? id : 0;
}
uint32_t vt_cube(uint32_t w, uint32_t fmt, uint32_t mips, const uint8_t *d, size_t n) {
  uint32_t id = slot((void**)tex); if (!id || !w || mips > 14) return 0; UINT bs = fmt == 1 ? 8 : 16; int bc = fmt == 1 || fmt == 3; size_t at = 0; D3D11_SUBRESOURCE_DATA s[6 * 14];
  D3D11_TEXTURE2D_DESC td = { w, w, mips, 6, fmt == 1 ? DXGI_FORMAT_BC1_UNORM : fmt == 3 ? DXGI_FORMAT_BC3_UNORM : DXGI_FORMAT_B8G8R8A8_UNORM, { 1, 0 }, D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE, 0, D3D11_RESOURCE_MISC_TEXTURECUBE };
  for (uint32_t f = 0; f < 6; f++) for (uint32_t m = 0; m < mips; m++) { uint32_t q = max(1, w >> m), pitch = bc ? (q + 3) / 4 * bs : q * 4, rows = bc ? (q + 3) / 4 : q; if (at + (size_t)pitch * rows > n) return 0; s[f * mips + m] = (D3D11_SUBRESOURCE_DATA){ d + at, pitch, 0 }; at += (size_t)pitch * rows; }
  ID3D11Texture2D *t; if (FAILED(ID3D11Device_CreateTexture2D(dev, &td, s, &t))) return 0;
  ID3D11Device_CreateShaderResourceView(dev, (ID3D11Resource*)t, 0, &tex[id]); ID3D11Texture2D_Release(t); return tex[id] ? id : 0;
}
uint32_t vt_buf(uint32_t index, const uint8_t *d, size_t n) { uint32_t id = slot((void**)buf); if (!id || !n) return 0; buf[id] = mkbuf((UINT)n, index ? D3D11_BIND_INDEX_BUFFER : D3D11_BIND_VERTEX_BUFFER, d, 0); return buf[id] ? id : 0; }
void vt_free(uint32_t t, uint32_t b) { if (t && t < MAXR) REL(tex[t]); if (b && b < MAXR) REL(buf[b]); }
void vt_flush(void) { ID3D11DeviceContext_ClearState(ctx); ID3D11DeviceContext_Flush(ctx); }

static int bonesFresh; static float bonesNow[3072]; static size_t bonesN;
static void rebind(void);
static void common(void) {
  ID3D11SamplerState *sm[4] = { smp[0], smp[0], smp[0], smp[2] };
  D3D11_VIEWPORT v = { 0, 0, (float)W, (float)H, 0, 1 }; ID3D11DeviceContext_RSSetViewports(ctx, 1, &v);
  ID3D11DeviceContext_IASetPrimitiveTopology(ctx, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
  ID3D11DeviceContext_VSSetConstantBuffers(ctx, 0, 1, &cbFrame); ID3D11DeviceContext_VSSetConstantBuffers(ctx, 1, 1, &cbFx); ID3D11DeviceContext_PSSetConstantBuffers(ctx, 0, 1, &cbFrame);
  ID3D11DeviceContext_PSSetConstantBuffers(ctx, 1, 1, &cbFx); ID3D11DeviceContext_PSSetConstantBuffers(ctx, 2, 1, &cbMat); ID3D11DeviceContext_PSSetSamplers(ctx, 0, 4, sm);
}
static void state(int b, int d, int r) { ID3D11DeviceContext_OMSetBlendState(ctx, bl[b], 0, ~0u); ID3D11DeviceContext_OMSetDepthStencilState(ctx, ds[d], 0); ID3D11DeviceContext_RSSetState(ctx, rs[r]); }
static float bg[4] = { 0.075f, 0.071f, 0.094f, 1 };
void vt_backdrop(uint32_t c) { for (int i = 0; i < 3; i++) bg[i] = (c >> (i * 8) & 255) / 255.f; }
void vt_begin(const float *f, size_t n) { // 24 floats: view-projection, eye, spare
  if (resized) targets();
  float c[28] = { 0 }; reading = sceneFresh = 0; memcpy(c, f, min(n, 28) * 4); c[20] = 2.f / W; c[21] = 2.f / H; upload(cbFrame, c, 112);
  ID3D11RenderTargetView *two[2] = { rtMs, rtGlow }; static const float none[4]; glowing = 0; ID3D11DeviceContext_OMSetRenderTargets(ctx, 2, two, dsv);
  ID3D11DeviceContext_ClearRenderTargetView(ctx, rtMs, bg); ID3D11DeviceContext_ClearRenderTargetView(ctx, rtGlow, none); ID3D11DeviceContext_ClearDepthStencilView(ctx, dsv, D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1, 0); common();
}
void vt_bones(const float *f, size_t n) {
  if (!n) return;
  if (n > bonesCap) { REL(bBones); REL(svBones); bonesCap = (UINT)n; bBones = mkbuf((UINT)n * 4, D3D11_BIND_SHADER_RESOURCE, 0, 1);
    D3D11_SHADER_RESOURCE_VIEW_DESC d = { F4, D3D11_SRV_DIMENSION_BUFFER }; d.Buffer.FirstElement = 0; d.Buffer.NumElements = (UINT)n / 4; ID3D11Device_CreateShaderResourceView(dev, (ID3D11Resource*)bBones, &d, &svBones); }
  bonesN = min(n, 3072); memcpy(bonesNow, f, bonesN * 4); bonesFresh = 0;
  upload(bBones, f, n * 4); ID3D11DeviceContext_VSSetShaderResources(ctx, 8, 1, &svBones);
}
static void vb(ID3D11Buffer *b, UINT stride) { UINT o = 0; ID3D11DeviceContext_IASetVertexBuffers(ctx, 0, 1, &b, &stride, &o); }
static ID3D11Buffer *cbShine; static uint32_t shineTex[2];
void vt_shine(uint32_t lit, uint32_t map, const float *c, size_t n) { if (n < 16) return; if (!cbShine) cbShine = mkbuf(64, D3D11_BIND_CONSTANT_BUFFER, 0, 1); shineTex[0] = lit % MAXR; shineTex[1] = map % MAXR; upload(cbShine, c, 64); }
void vt_model(uint32_t v, uint32_t stride, uint32_t i, uint32_t first, uint32_t count, uint32_t base, uint32_t t, uint32_t gloss) {
  if (!buf[v] || !buf[i]) return; rebind(); state(1, 0, 0); vb(buf[v], stride); ID3D11DeviceContext_IASetIndexBuffer(ctx, buf[i], DXGI_FORMAT_R16_UINT, 0); ID3D11DeviceContext_IASetInputLayout(ctx, ilSkin);
  ID3D11DeviceContext_VSSetShader(ctx, vsModel, 0, 0); ID3D11DeviceContext_PSSetShader(ctx, psModel, 0, 0); ID3D11DeviceContext_PSSetSamplers(ctx, 0, 1, &smp[0]);
  ID3D11DeviceContext_PSSetShaderResources(ctx, 0, 1, tex[t] ? &tex[t] : &white);
  if (cbShine) { ID3D11DeviceContext_PSSetConstantBuffers(ctx, 3, 1, &cbShine); ID3D11ShaderResourceView *q[2] = { shineTex[0] ? tex[shineTex[0]] : 0, gloss ? tex[gloss % MAXR] : white }, *k = shineTex[1] ? tex[shineTex[1]] : 0; ID3D11DeviceContext_PSSetShaderResources(ctx, 1, 2, q); ID3D11DeviceContext_PSSetShaderResources(ctx, 13, 1, &k); }
  ID3D11DeviceContext_DrawIndexed(ctx, count, first, base);
}
// ---- the game's own shaders ----
typedef struct { ID3D11VertexShader *vs; ID3D11PixelShader *ps; void *code; size_t size; ID3D11InputLayout *il[3]; } Prog;
static Prog prog[1024]; static uint32_t progs = 1; static ID3D11Buffer *cbReal[2][14], *cbBones, *vbWhite; static ID3D11SamplerState *smpReal[64]; static ID3D11ShaderResourceView *own[6]; 
uint32_t vt_shader(uint32_t pixel, const uint8_t *d, size_t n) {
  if (progs >= 1024) return 0; Prog *p = &prog[progs]; HRESULT h = pixel ? ID3D11Device_CreatePixelShader(dev, d, n, 0, &p->ps) : ID3D11Device_CreateVertexShader(dev, d, n, 0, &p->vs); if (FAILED(h)) return 0;
  if (!pixel) { p->code = HeapAlloc(GetProcessHeap(), 0, n); memcpy(p->code, d, n); p->size = n; } return progs++;
}
static ID3D11InputLayout *layout(Prog *p, uint32_t stride) {
  int k = stride >= 72 ? 2 : stride >= 56 ? 1 : 0; if (p->il[k]) return p->il[k];
  D3D11_INPUT_ELEMENT_DESC e[] = { { "POSITION", 0, F3, 0, 0 }, { "BLENDINDICES", 0, DXGI_FORMAT_R8G8B8A8_UINT, 0, 12 }, { "BLENDWEIGHT", 0, F4, 0, 16 }, { "NORMAL", 0, F3, 0, 32 }, { "TEXCOORD", 0, F2, 0, 44 },
    { "COLOR", 0, DXGI_FORMAT_B8G8R8A8_UNORM, k ? 0 : 1, k ? 52 : 0, k ? D3D11_INPUT_PER_VERTEX_DATA : D3D11_INPUT_PER_INSTANCE_DATA, k ? 0 : 1 }, { "TANGENT", 0, F4, k == 2 ? 0 : 1, k == 2 ? 56 : 16, k == 2 ? D3D11_INPUT_PER_VERTEX_DATA : D3D11_INPUT_PER_INSTANCE_DATA, k == 2 ? 0 : 1 } };
  ID3D11Device_CreateInputLayout(dev, e, 7, p->code, p->size, &p->il[k]); return p->il[k];
}
static void scales(float k) {
  float one[16]; for (int i = 0; i < 16; i++) one[i] = k; D3D11_BUFFER_DESC d = { 64, D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE, 0, D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS, 0 }; D3D11_SUBRESOURCE_DATA s = { one, 0, 0 }; ID3D11Buffer *b; ID3D11Device_CreateBuffer(dev, &d, &s, &b);
    D3D11_SHADER_RESOURCE_VIEW_DESC w = { DXGI_FORMAT_R32_TYPELESS, D3D11_SRV_DIMENSION_BUFFEREX }; w.BufferEx.NumElements = 16; w.BufferEx.Flags = D3D11_BUFFEREX_SRV_FLAG_RAW; ID3D11Device_CreateShaderResourceView(dev, (ID3D11Resource*)b, &w, &own[5]); ID3D11Buffer_Release(b); }
static void stand_ins(void) { // clear, white, grey cube, grey cube array, light grid
  uint32_t v[5] = { 0, 0xffffffff, 0xff9a9a9a, 0xff9a9a9a, 0xffd0d0d0 };
  for (int i = 0; i < 5; i++) { int cube = i == 2 || i == 3, n = cube ? 6 : 1; uint32_t px[6]; for (int f = 0; f < 6; f++) px[f] = cube ? (f == 2 ? 0xffe8e8e8 : f == 3 ? 0xff484848 : v[i]) : v[i]; D3D11_SUBRESOURCE_DATA s[6]; for (int f = 0; f < 6; f++) s[f] = (D3D11_SUBRESOURCE_DATA){ &px[f], 4, 0 };
    D3D11_TEXTURE2D_DESC d = { 1, 1, 1, n, DXGI_FORMAT_R8G8B8A8_UNORM, { 1, 0 }, D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE, 0, cube ? D3D11_RESOURCE_MISC_TEXTURECUBE : 0 }; ID3D11Texture2D *t; ID3D11Device_CreateTexture2D(dev, &d, s, &t);
    D3D11_SHADER_RESOURCE_VIEW_DESC w = { d.Format, i == 2 ? D3D11_SRV_DIMENSION_TEXTURECUBE : i == 3 ? D3D11_SRV_DIMENSION_TEXTURECUBEARRAY : i == 4 ? D3D11_SRV_DIMENSION_TEXTURE2DARRAY : D3D11_SRV_DIMENSION_TEXTURE2D };
    if (i == 3) { w.TextureCubeArray.MipLevels = 1; w.TextureCubeArray.NumCubes = 1; } else if (i == 4) { w.Texture2DArray.MipLevels = 1; w.Texture2DArray.ArraySize = 1; } else w.Texture2D.MipLevels = 1;
    ID3D11Device_CreateShaderResourceView(dev, (ID3D11Resource*)t, &w, &own[i]); ID3D11Texture2D_Release(t); }
  scales(1);
  static const float ones[8] = { 0, 0, 0, 0, 1, 0, 0, 1 }; float w[8]; memcpy(w, ones, 32); memset(w, 0xff, 4); vbWhite = mkbuf(32, D3D11_BIND_VERTEX_BUFFER, w, 0); cbBones = mkbuf(12288, D3D11_BIND_CONSTANT_BUFFER, 0, 1);
}
// The map's own surroundings, once its probe is loaded: the same image as a cube and as a list of cubes.
void vt_probe(uint32_t t, float bright) {
  if (!t || t >= MAXR || !tex[t]) return; if (!own[0]) stand_ins(); ID3D11Resource *r; ID3D11ShaderResourceView_GetResource(tex[t], &r); D3D11_TEXTURE2D_DESC d; ID3D11Texture2D_GetDesc((ID3D11Texture2D*)r, &d);
  D3D11_SHADER_RESOURCE_VIEW_DESC w = { d.Format, D3D11_SRV_DIMENSION_TEXTURECUBEARRAY }; w.TextureCubeArray.MipLevels = d.MipLevels; w.TextureCubeArray.NumCubes = 1; ID3D11ShaderResourceView *a = 0, *b = 0; ID3D11Device_CreateShaderResourceView(dev, r, &w, &a);
  w.ViewDimension = D3D11_SRV_DIMENSION_TEXTURECUBE; w.TextureCube.MostDetailedMip = 0; w.TextureCube.MipLevels = d.MipLevels; ID3D11Device_CreateShaderResourceView(dev, r, &w, &b); ID3D11Resource_Release(r);
  if (!a || !b) return; REL(own[2]); REL(own[3]); REL(own[5]); own[2] = b; own[3] = a; scales(bright);
}
// Drawing rules of a material: 1 add, 2 cull, 4 cull the other side, 8 pulled forward, 16 leave depth, 32 ignore depth, then four bits of colour channels.
static void rules(uint32_t f) {
  static ID3D11BlendState *b[32]; static ID3D11DepthStencilState *d[4]; static ID3D11RasterizerState *r[8]; uint32_t bi = (f & 1) | (f >> 8 & 15) << 1, di = f >> 4 & 3, ri = f >> 1 & 7;
  if (!b[bi]) { D3D11_BLEND_DESC x = { 0 }; x.IndependentBlendEnable = 1; x.RenderTarget[0] = (D3D11_RENDER_TARGET_BLEND_DESC){ 1, D3D11_BLEND_SRC_ALPHA, f & 1 ? D3D11_BLEND_ONE : D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_OP_ADD, D3D11_BLEND_ZERO, D3D11_BLEND_ONE, D3D11_BLEND_OP_ADD, f >> 8 & 15 }; x.RenderTarget[1] = (D3D11_RENDER_TARGET_BLEND_DESC){ 0, D3D11_BLEND_ONE, D3D11_BLEND_ZERO, D3D11_BLEND_OP_ADD, D3D11_BLEND_ONE, D3D11_BLEND_ZERO, D3D11_BLEND_OP_ADD, f >> 8 & 7 ? 15 : 0 }; ID3D11Device_CreateBlendState(dev, &x, &b[bi]); }
  if (!d[di]) { D3D11_DEPTH_STENCIL_DESC x = { !(di & 2), di & 1 ? D3D11_DEPTH_WRITE_MASK_ZERO : D3D11_DEPTH_WRITE_MASK_ALL, D3D11_COMPARISON_LESS_EQUAL }; ID3D11Device_CreateDepthStencilState(dev, &x, &d[di]); }
  if (!r[ri]) { D3D11_RASTERIZER_DESC x = { D3D11_FILL_SOLID, !(ri & 1) ? D3D11_CULL_NONE : ri & 2 ? D3D11_CULL_FRONT : D3D11_CULL_BACK, 0, ri & 4 ? -16 : 0, 0, ri & 4 ? -1.f : 0, 1, 0, 1, 0 }; ID3D11Device_CreateRasterizerState(dev, &x, &r[ri]); }
  ID3D11DeviceContext_OMSetBlendState(ctx, b[bi], 0, ~0u); ID3D11DeviceContext_OMSetDepthStencilState(ctx, d[di], 0); ID3D11DeviceContext_RSSetState(ctx, r[ri]);
}
// p: vs ps vb stride ib first count base flags | n (slot at rows)* | n (slot image)* | n (slot mode)*
void vt_real(const uint32_t *p, size_t n, const float *c, size_t nc) {
  if (n < 12 || p[0] >= progs || p[1] >= progs || !buf[p[2] % MAXR] || !buf[p[4] % MAXR]) return; if (!own[0]) stand_ins(); Prog *vs = &prog[p[0]], *ps = &prog[p[1]]; ID3D11InputLayout *il = layout(vs, p[3]); if (!il || !vs->vs || !ps->ps) return;
  rules(p[8]); size_t i = 9; uint32_t k = p[i++];
  for (; k-- && i + 3 <= n; i += 3) {
    int side = p[i] >> 8 & 1, slot = p[i] & 15; ID3D11Buffer *b;
    if (p[i + 1] == 0xffffffff) { b = cbBones; if (!bonesFresh) { upload(cbBones, bonesNow, sizeof bonesNow); bonesFresh = 1; } }
    else { ID3D11Buffer **q = &cbReal[side][min(slot, 13)]; if (!*q) *q = mkbuf(4096, D3D11_BIND_CONSTANT_BUFFER, 0, 1); size_t rows = min(p[i + 2], 256); if ((size_t)p[i + 1] + rows * 4 > nc) return; upload(*q, c + p[i + 1], rows * 16); b = *q; }
    if (side) ID3D11DeviceContext_PSSetConstantBuffers(ctx, slot, 1, &b); else ID3D11DeviceContext_VSSetConstantBuffers(ctx, slot, 1, &b);
  }
  for (k = i < n ? p[i++] : 0; k-- && i + 2 <= n; i += 2) { ID3D11ShaderResourceView *t = p[i + 1] >= 0xfff0 ? own[min(p[i + 1] - 0xfff0, 5)] : tex[p[i + 1] % MAXR]; if (p[i] >> 8 & 1) ID3D11DeviceContext_PSSetShaderResources(ctx, p[i] & 127, 1, &t); else ID3D11DeviceContext_VSSetShaderResources(ctx, p[i] & 127, 1, &t); }
  for (k = i < n ? p[i++] : 0; k-- && i + 2 <= n; i += 2) {
    uint32_t m = p[i + 1] & 63; if (!smpReal[m]) { static const D3D11_TEXTURE_ADDRESS_MODE am[4] = { D3D11_TEXTURE_ADDRESS_WRAP, D3D11_TEXTURE_ADDRESS_CLAMP, D3D11_TEXTURE_ADDRESS_MIRROR, D3D11_TEXTURE_ADDRESS_BORDER };
      uint32_t v = m >> 3 ? m >> 3 & 3 : m & 3; D3D11_SAMPLER_DESC d = { m & 4 ? D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT : D3D11_FILTER_ANISOTROPIC, am[m & 3], am[v], am[m & 3], 0, 4, D3D11_COMPARISON_NEVER, { 0 }, 0, m & 4 ? 0 : D3D11_FLOAT32_MAX }; ID3D11Device_CreateSamplerState(dev, &d, &smpReal[m]); }
    if (p[i] >> 8 & 1) ID3D11DeviceContext_PSSetSamplers(ctx, p[i] & 15, 1, &smpReal[m]); else ID3D11DeviceContext_VSSetSamplers(ctx, p[i] & 15, 1, &smpReal[m]);
  }
  ID3D11Buffer *b2[2] = { buf[p[2]], vbWhite }; UINT st[2] = { p[3], 32 }, of[2] = { 0, 0 }; ID3D11DeviceContext_IASetVertexBuffers(ctx, 0, 2, b2, st, of); ID3D11DeviceContext_IASetIndexBuffer(ctx, buf[p[4]], DXGI_FORMAT_R16_UINT, 0); ID3D11DeviceContext_IASetInputLayout(ctx, il);
  ID3D11DeviceContext_VSSetShader(ctx, vs->vs, 0, 0); ID3D11DeviceContext_PSSetShader(ctx, ps->ps, 0, 0); ID3D11DeviceContext_DrawIndexed(ctx, p[6], p[5], p[7]); glowing = 1;
}
static void rebind(void) { common(); if (svBones) ID3D11DeviceContext_VSSetShaderResources(ctx, 8, 1, &svBones); }
void vt_bloom(void) {
  ID3D11ShaderResourceView *no[16] = { 0 }; ID3D11DeviceContext_PSSetShaderResources(ctx, 0, 16, no); 
  if (glowing) {
    ID3D11DeviceContext_ResolveSubresource(ctx, (ID3D11Resource*)mipTex[0], 0, (ID3D11Resource*)glowMs, 0, DXGI_FORMAT_R8G8B8A8_UNORM); common(); state(0, 2, 0); ID3D11DeviceContext_IASetInputLayout(ctx, 0); ID3D11DeviceContext_VSSetShader(ctx, vsFull, 0, 0); ID3D11DeviceContext_PSSetShader(ctx, psDown, 0, 0);
    for (int i = 1; i < 5; i++) { D3D11_VIEWPORT v = { 0, 0, (float)mipW[i], (float)mipH[i], 0, 1 }; ID3D11DeviceContext_PSSetShaderResources(ctx, 0, 1, no); ID3D11DeviceContext_OMSetRenderTargets(ctx, 1, &rtMip[i], 0); ID3D11DeviceContext_RSSetViewports(ctx, 1, &v); ID3D11DeviceContext_PSSetShaderResources(ctx, 0, 1, &svMip[i - 1]); ID3D11DeviceContext_Draw(ctx, 3, 0); }
    ID3D11DeviceContext_PSSetShader(ctx, psUp, 0, 0); state(2, 2, 0);
    for (int i = 3; i >= 0; i--) { int w = i ? mipW[i] : W, h = i ? mipH[i] : H; D3D11_VIEWPORT v = { 0, 0, (float)w, (float)h, 0, 1 }; ID3D11DeviceContext_PSSetShaderResources(ctx, 0, 1, no); ID3D11DeviceContext_OMSetRenderTargets(ctx, 1, i ? &rtMip[i] : &rtMs, 0); ID3D11DeviceContext_RSSetViewports(ctx, 1, &v); ID3D11DeviceContext_PSSetShaderResources(ctx, 0, 1, &svMip[i + 1]); ID3D11DeviceContext_Draw(ctx, 3, 0); }
    ID3D11DeviceContext_PSSetShaderResources(ctx, 0, 1, no);
  }
  ID3D11DeviceContext_OMSetRenderTargets(ctx, 1, &rtMs, dsv); rebind();
}
// A part drawn with the shared material: eleven textures and ten constant rows.
void vt_mat(const uint32_t *p, size_t n, const float *c, size_t nc) { // vb stride ib first count base tex[11]
  if (n < 18 || nc < 40 || !buf[p[0]] || !buf[p[2]]) return; upload(cbMat, c, 160); rebind(); state(1, 0, 0); vb(buf[p[0]], p[1]); ID3D11DeviceContext_IASetIndexBuffer(ctx, buf[p[2]], DXGI_FORMAT_R16_UINT, 0); ID3D11DeviceContext_IASetInputLayout(ctx, ilSkin);
  ID3D11DeviceContext_VSSetShader(ctx, vsModel, 0, 0); ID3D11DeviceContext_PSSetShader(ctx, p[17] ? psAspect : psMat, 0, 0); ID3D11DeviceContext_PSSetSamplers(ctx, 0, 1, &smp[0]);
  ID3D11ShaderResourceView *r[11]; for (int i = 0; i < 11; i++) r[i] = tex[p[6 + i] % MAXR] ? tex[p[6 + i] % MAXR] : white; ID3D11DeviceContext_PSSetShaderResources(ctx, 0, 11, r);
  ID3D11DeviceContext_DrawIndexed(ctx, p[4], p[3], p[5]);
}
void vt_grid(void) { rebind(); state(1, 1, 0); ID3D11DeviceContext_IASetInputLayout(ctx, 0); ID3D11DeviceContext_VSSetShader(ctx, vsGrid, 0, 0); ID3D11DeviceContext_PSSetShader(ctx, psGrid, 0, 0); ID3D11DeviceContext_IASetPrimitiveTopology(ctx, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP); ID3D11DeviceContext_Draw(ctx, 4, 0); ID3D11DeviceContext_IASetPrimitiveTopology(ctx, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST); }
void vt_quads(const float *f, size_t n) { if (!n) return; if (n * 4 > vbDynCap) { REL(vbDyn); vbDynCap = (UINT)n * 6; vbDyn = mkbuf(vbDynCap, D3D11_BIND_VERTEX_BUFFER, 0, 1); } upload(vbDyn, f, n * 4); }
// p: kind(0 quad 1 mesh 2 skinned) vb stride ib first count tex[5] addr[3] blend depth raster
void vt_fx(const uint32_t *p, size_t n, const float *c, size_t nc) {
  if (n < 21 || nc < 68) return; upload(cbFx, c, 272); state(min(p[14], 5), p[15] % 3, p[16] & 3);
  if (p[15] < 2) ID3D11DeviceContext_OMSetDepthStencilState(ctx, dsx[p[15] == 0][p[18] & 3], p[19] & 255);
  // Soft edges read the depth buffer, so it is bound read-only for them.
  int soft = c[54] > 0 && p[15] != 0; if (soft != reading) { ID3D11ShaderResourceView *no = 0; if (!soft) ID3D11DeviceContext_PSSetShaderResources(ctx, 12, 1, &no); ID3D11DeviceContext_OMSetRenderTargets(ctx, 1, &rtMs, soft ? dsvRead : dsv); if (soft) ID3D11DeviceContext_PSSetShaderResources(ctx, 12, 1, &svDepth); reading = soft; }
  if (c[53] != 0) { // distortion bends a copy of what is drawn so far
    if (!sceneTex) { D3D11_TEXTURE2D_DESC d = { W, H, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, { 1, 0 }, D3D11_USAGE_DEFAULT, D3D11_BIND_SHADER_RESOURCE }; ID3D11Device_CreateTexture2D(dev, &d, 0, &sceneTex); ID3D11Device_CreateShaderResourceView(dev, (ID3D11Resource*)sceneTex, 0, &svScene); }
    if (sceneFresh < 4) { ID3D11ShaderResourceView *no = 0; ID3D11DeviceContext_PSSetShaderResources(ctx, 11, 1, &no); ID3D11DeviceContext_ResolveSubresource(ctx, (ID3D11Resource*)sceneTex, 0, (ID3D11Resource*)msTex, 0, DXGI_FORMAT_R8G8B8A8_UNORM); sceneFresh++; }
    ID3D11DeviceContext_PSSetShaderResources(ctx, 11, 1, &svScene);
  }
  if (p[20] && tex[p[20] % MAXR]) ID3D11DeviceContext_PSSetShaderResources(ctx, 13, 1, &tex[p[20] % MAXR]);
  ID3D11ShaderResourceView *r[5]; for (int i = 0; i < 5; i++) r[i] = tex[p[6 + i] % MAXR] ? tex[p[6 + i] % MAXR] : white; ID3D11DeviceContext_PSSetShaderResources(ctx, 0, 5, r);
  ID3D11SamplerState *s[3] = { smp[p[11] & 3], smp[p[12] & 3], smp[p[13] & 3] }; ID3D11DeviceContext_PSSetSamplers(ctx, 0, 3, s); ID3D11DeviceContext_PSSetShader(ctx, psFx, 0, 0);
  if (p[0] == 0) { if (!vbDyn) return; vb(vbDyn, 64); ID3D11DeviceContext_IASetInputLayout(ctx, ilQuad); ID3D11DeviceContext_VSSetShader(ctx, vsQuad, 0, 0); ID3D11DeviceContext_IASetIndexBuffer(ctx, ibQuad, DXGI_FORMAT_R16_UINT, 0);
    for (UINT q0 = p[4], left = p[5]; left;) { UINT k = min(left, 8192); ID3D11DeviceContext_DrawIndexed(ctx, k * 6, 0, q0 * 4); q0 += k; left -= k; } return; }
  ID3D11Buffer *v = buf[p[1] % MAXR], *ix = buf[p[3] % MAXR]; if (!v || !ix) return;
  vb(v, p[2]); ID3D11DeviceContext_IASetIndexBuffer(ctx, ix, DXGI_FORMAT_R16_UINT, 0); ID3D11DeviceContext_IASetInputLayout(ctx, p[0] == 1 ? ilMesh : ilSkin); ID3D11DeviceContext_VSSetShader(ctx, p[0] == 1 ? vsMesh : vsSkinFx, 0, 0);
  ID3D11DeviceContext_DrawIndexed(ctx, p[5], p[4], p[17]);
}
void vt_ui(const uint8_t *d, size_t n) {
  if (reading) { ID3D11ShaderResourceView *no = 0; ID3D11DeviceContext_PSSetShaderResources(ctx, 12, 1, &no); ID3D11DeviceContext_OMSetRenderTargets(ctx, 1, &rtMs, dsv); reading = 0; }
  if (!n) return; if (n > vbUiCap) { REL(vbUi); vbUiCap = (UINT)n * 3 / 2; vbUi = mkbuf(vbUiCap, D3D11_BIND_VERTEX_BUFFER, 0, 1); } upload(vbUi, d, n);
  state(1, 2, 0); vb(vbUi, 32); ID3D11DeviceContext_IASetInputLayout(ctx, ilUi); ID3D11DeviceContext_VSSetShader(ctx, vsUi, 0, 0); ID3D11DeviceContext_PSSetShader(ctx, psUi, 0, 0); ID3D11DeviceContext_PSSetShaderResources(ctx, 0, 1, &atlas);
  ID3D11DeviceContext_IASetIndexBuffer(ctx, ibQuad, DXGI_FORMAT_R16_UINT, 0);
  for (UINT q0 = 0, left = (UINT)(n / 128); left;) { UINT k = min(left, 8192); ID3D11DeviceContext_DrawIndexed(ctx, k * 6, 0, q0 * 4); q0 += k; left -= k; }
}
void vt_present(void) {
  ID3D11Texture2D *bb; IDXGISwapChain3_GetBuffer(sc, 0, &IID_ID3D11Texture2D, (void**)&bb);
  ID3D11DeviceContext_ResolveSubresource(ctx, (ID3D11Resource*)bb, 0, (ID3D11Resource*)msTex, 0, DXGI_FORMAT_R8G8B8A8_UNORM); ID3D11Texture2D_Release(bb);
  // About 60 frames a second on any display. Behind another window it halves, as far as the 4-refresh limit allows.
  HRESULT h = IDXGISwapChain3_Present(sc, min(4, focused ? every : every * 2), 0); occluded = h == DXGI_STATUS_OCCLUDED; if (occluded) Sleep(100);
}
// Writes the last drawn frame as a BMP (used by --shot).
int32_t vt_shot(const uint8_t *p, size_t n) {
  wchar_t w[1024]; int k = MultiByteToWideChar(CP_UTF8, 0, (const char*)p, (int)n, w, 1023); w[k] = 0;
  D3D11_TEXTURE2D_DESC d = { W, H, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, { 1, 0 }, D3D11_USAGE_DEFAULT }; ID3D11Texture2D *a, *s; ID3D11Device_CreateTexture2D(dev, &d, 0, &a);
  d.Usage = D3D11_USAGE_STAGING; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ; ID3D11Device_CreateTexture2D(dev, &d, 0, &s);
  ID3D11DeviceContext_ResolveSubresource(ctx, (ID3D11Resource*)a, 0, (ID3D11Resource*)msTex, 0, d.Format); ID3D11DeviceContext_CopyResource(ctx, (ID3D11Resource*)s, (ID3D11Resource*)a);
  D3D11_MAPPED_SUBRESOURCE m; if (FAILED(ID3D11DeviceContext_Map(ctx, (ID3D11Resource*)s, 0, D3D11_MAP_READ, 0, &m))) return 0;
  HANDLE f = CreateFileW(w, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0); if (f == INVALID_HANDLE_VALUE) return 0;
  uint8_t *o = HeapAlloc(GetProcessHeap(), 0, (size_t)W * H * 4); for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { uint8_t *z = (uint8_t*)m.pData + (size_t)y * m.RowPitch + x * 4, *t = o + ((size_t)y * W + x) * 4; t[0] = z[2]; t[1] = z[1]; t[2] = z[0]; t[3] = 255; }
  BITMAPFILEHEADER fhd = { 0x4d42, 54 + W * H * 4, 0, 0, 54 }; BITMAPINFOHEADER ih = { 40, W, -H, 1, 32 }; DWORD g; WriteFile(f, &fhd, 14, &g, 0); WriteFile(f, &ih, 40, &g, 0); WriteFile(f, o, W * H * 4, &g, 0);
  CloseHandle(f); HeapFree(GetProcessHeap(), 0, o); ID3D11DeviceContext_Unmap(ctx, (ID3D11Resource*)s, 0); ID3D11Texture2D_Release(a); ID3D11Texture2D_Release(s); return 1;
}

// Glyph atlas. m receives 7 floats per glyph (advance, dx, dy, w, h, u, v), 3 fonts x GLYPHS.
static const uint16_t extra[] = { 0x152, 0x153, 0x160, 0x161, 0x178, 0x17D, 0x17E, 0x2013, 0x2014, 0x2018, 0x2019, 0x201C, 0x201D, 0x2026, 0x2022, 0x2122 };
#define GLYPHS (224 + 16)
int32_t vt_font(float *m, size_t n) {
  if (n < 3 * GLYPHS * 7) return 0; enum { AW = 1024, AH = 512 };
  BITMAPINFO bi = { { sizeof(BITMAPINFOHEADER), AW, -AH, 1, 32 } }; uint32_t *px; HDC dc = CreateCompatibleDC(0); HBITMAP bm = CreateDIBSection(dc, &bi, 0, (void**)&px, 0, 0); SelectObject(dc, bm);
  SetTextColor(dc, 0xffffff); SetBkMode(dc, TRANSPARENT); SetTextAlign(dc, TA_LEFT | TA_TOP);
  int x = 1, y = 1, row = 0; static const int size[3] = { 12, 14, 19 }, weight[3] = { 400, 400, 600 };
  for (int f = 0; f < 3; f++) {
    HFONT fn = CreateFontW(-(int)(size[f] * scale + .5f), 0, 0, 0, weight[f], 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe UI"); HGDIOBJ old = SelectObject(dc, fn); TEXTMETRICW tm; GetTextMetricsW(dc, &tm);
    for (int g = 0; g < GLYPHS; g++) {
      wchar_t ch = g < 224 ? 32 + g : extra[g - 224]; ABC abc = { 0 }; GetCharABCWidthsW(dc, ch, ch, &abc); int w = abc.abcB + 3, h = tm.tmHeight;
      if (x + w + 1 > AW) { x = 1; y += row + 1; row = 0; } if (y + h > AH) break;
      TextOutW(dc, x + 1 - abc.abcA, y, &ch, 1); float *o = m + (f * GLYPHS + g) * 7; o[0] = (float)(abc.abcA + (int)abc.abcB + abc.abcC); o[1] = (float)abc.abcA - 1; o[2] = (float)-tm.tmAscent; o[3] = (float)w; o[4] = (float)h; o[5] = (float)x; o[6] = (float)y;
      x += w + 1; row = max(row, h);
    }
    SelectObject(dc, old); DeleteObject(fn);
  }
  GdiFlush(); uint8_t *a = HeapAlloc(GetProcessHeap(), 0, AW * AH); for (int i = 0; i < AW * AH; i++) a[i] = (uint8_t)(px[i] >> 8);
  D3D11_TEXTURE2D_DESC d = { AW, AH, 1, 1, DXGI_FORMAT_R8_UNORM, { 1, 0 }, D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE }; D3D11_SUBRESOURCE_DATA s = { a, AW, 0 }; ID3D11Texture2D *t;
  REL(atlas); ID3D11Device_CreateTexture2D(dev, &d, &s, &t); ID3D11Device_CreateShaderResourceView(dev, (ID3D11Resource*)t, 0, &atlas); ID3D11Texture2D_Release(t);
  HeapFree(GetProcessHeap(), 0, a); DeleteDC(dc); DeleteObject(bm); return 1;
}
