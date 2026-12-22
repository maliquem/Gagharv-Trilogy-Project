#include "presenter.h"

#include "runtime_util.h"

#include <d3d11.h>
#include <d3dcompiler.h>
#include <dxgi1_2.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <utility>

namespace gag {
namespace {

using Microsoft::WRL::ComPtr;

constexpr int kTexW = 864, kTexH = 480;

struct Constants {
    float srcOrigin[2], srcSize[2];   // visible part of the picture, in texture coordinates
    float texSize[2];
    float scanlines, mask;
    float bloom, sharpness, curvature, brightness;
    int crt, nearest;
    float pitchX, pitchY;             // of the color dots, in points of the window
    float light, contrast, saturation, gamma;
    float warmth, pad[3];
};

// The CRT code follows Timothy Lottes' public-domain CRT shader.
constexpr char kShader[] = R"HLSL(
cbuffer C : register(b0) {
    float2 uOrigin, uSize, uTex;
    float uScanlines, uMask, uBloom, uSharpness, uCurvature, uBrightness;
    int uCrt, uNearest;
    float2 uPitch;
    float uLight, uContrast, uSaturation, uGamma;
    float uWarmth;
};
Texture2D uImage : register(t0);
Texture2D uWords : register(t1);
SamplerState uLinear : register(s0);
SamplerState uPoint : register(s1);

struct V { float4 pos : SV_Position; float2 uv : TEXCOORD0; };

V VSMain(uint id : SV_VertexID) {
    V o;
    float2 p = float2(id == 1 ? 3.0 : -1.0, id == 2 ? -3.0 : 1.0);
    o.pos = float4(p, 0.0, 1.0);
    o.uv = float2((p.x + 1.0) * 0.5, (1.0 - p.y) * 0.5);
    return o;
}

// The sides of a 4:3 picture: the picture itself, enlarged, out of focus and dark.
float4 PSSides(V i) : SV_Target {
    float2 uv = uOrigin + uSize * i.uv;
    float3 c = 0;
    [unroll] for (int y = -2; y <= 2; y++)
        [unroll] for (int x = -2; x <= 2; x++)
            c += uImage.SampleLevel(uLinear, clamp(uv + float2(x, y) * 12.0 / uTex, uOrigin + 8.0 / uTex, uOrigin + uSize - 8.0 / uTex), 4.0).rgb;
    return float4(c / 25.0 * 0.35, 1.0);
}

// Smaller than its points on most screens: four samples inside each pixel of the window.
float4 PSLayer(V i) : SV_Target {
    float2 uv = uOrigin + uSize * i.uv, d = fwidth(uv) * 0.25;
    float4 c = uImage.SampleLevel(uLinear, uv + d, 0.0) + uImage.SampleLevel(uLinear, uv - d, 0.0) +
               uImage.SampleLevel(uLinear, uv + float2(d.x, -d.y), 0.0) + uImage.SampleLevel(uLinear, uv + float2(-d.x, d.y), 0.0);
    return float4(c.rgb / max(c.a, 0.001), c.a * 0.25);
}

float4 PSMenu(V i) : SV_Target { return uImage.SampleLevel(uPoint, i.uv, 0.0); }

float3 ToLinear(float3 c) { return c <= 0.04045 ? c / 12.92 : pow(max((c + 0.055) / 1.055, 0.0), 2.4); }
float3 ToSrgb(float3 c) { c = max(c, 0.0); return c < 0.0031308 ? c * 12.92 : 1.055 * pow(c, 1.0 / 2.4) - 0.055; }
float Gaus(float p, float s) { return exp2(s * p * p); }

float3 Fetch(float2 texel) {
    float2 uv = (floor(texel) + 0.5) / uTex;
    if (any(uv < uOrigin) || any(uv > uOrigin + uSize)) return 0.0;
    return ToLinear(uImage.SampleLevel(uPoint, uv, 0.0).rgb);
}

float3 Horizontal(float2 texel, float row, float scale) {
    float d = 0.5 - frac(texel.x);
    float3 sum = 0.0;
    float total = 0.0;
    [unroll] for (int x = -2; x <= 2; x++) {
        float w = Gaus(d + x, scale);
        sum += Fetch(texel + float2(x, row)) * w;
        total += w;
    }
    return sum / total;
}

// How much of the point of the window that starts at x lies in stripes of this width, one every `pitch` points.
float3 Before(float3 x, float width, float pitch) { return floor(x / pitch) * width + min(x - floor(x / pitch) * pitch, width); }
float3 Cover(float3 x, float width, float pitch) { return saturate(Before(x + 1.0, width, pitch) - Before(x, width, pitch)); }

// Red, green and blue stripes; on a TV every other row of dots is half a pitch aside. They keep their size on the picture.
float3 Mask(float2 p) {
    float3 stripe = uPitch.x * float3(0.0, 1.0, 2.0) / 3.0;
    float x = fmod(p.x, uPitch.x);
    float3 c = Cover(x - stripe, uPitch.x / 3.0, uPitch.x);
    if (uCrt == 1) c = lerp(c, Cover(x + uPitch.x * 0.5 - stripe, uPitch.x / 3.0, uPitch.x), Cover(fmod(p.y, uPitch.y) - uPitch.y * 0.5, uPitch.y * 0.5, uPitch.y).x);
    return lerp(1.0 - uMask * 0.6, 1.0 + uMask * 1.2, c);
}

float4 PSPicture(V i) : SV_Target {
    if (uCrt == 0 && uNearest) return float4(uImage.SampleLevel(uPoint, uOrigin + uSize * i.uv, 0.0).rgb, 1.0);
    if (uCrt == 0) { // sharp pixels: only the edge between two of them is blended, at any scale
        float2 texel = (uOrigin + uSize * i.uv) * uTex, fw = max(fwidth(texel), 1e-4), t = texel - 0.5;
        float2 snapped = floor(t) + 0.5 + saturate((frac(t) - 0.5) / fw + 0.5);
        return float4(uImage.SampleLevel(uLinear, clamp(snapped / uTex, uOrigin + 0.5 / uTex, uOrigin + uSize - 0.5 / uTex), 0.0).rgb, 1.0);
    }
    float2 p = i.uv * 2.0 - 1.0;
    p *= float2(1.0 + p.y * p.y * uCurvature * 0.5, 1.0 + p.x * p.x * uCurvature);
    p = p * 0.5 + 0.5;
    if (any(p < 0.0) || any(p > 1.0)) return float4(0.0, 0.0, 0.0, 1.0);
    float2 texel = (uOrigin + uSize * p) * uTex;
    float d = 0.5 - frac(texel.y), hard = uScanlines <= 0.35 ? -8.0 : lerp(-8.0, -14.0, (uScanlines - 0.35) / 0.65);
    float3 mid = Horizontal(texel, 0.0, -uSharpness);
    float lines = saturate(uScanlines / 0.35);
    float3 beam = Horizontal(texel, -1.0, -uSharpness) * Gaus(d - 1.0, hard) + mid * Gaus(d, hard) + Horizontal(texel, 1.0, -uSharpness) * Gaus(d + 1.0, hard);
    float3 c = lerp(mid, beam, lines);
    float3 wide = Horizontal(texel, -1.0, -1.5) * Gaus(d - 1.0, -2.0) + Horizontal(texel, 0.0, -1.5) * Gaus(d, -2.0) + Horizontal(texel, 1.0, -1.5) * Gaus(d + 1.0, -2.0);
    c += wide / (Gaus(d - 1.0, -2.0) + Gaus(d, -2.0) + Gaus(d + 1.0, -2.0)) * uBloom;
    float3 dots = Mask(floor(i.pos.xy)) * uBrightness;
    c = saturate(ToSrgb(c * dots));
    float4 words = uWords.SampleLevel(uLinear, p, 0.0); // the sharp letters, behind the same lines and dots
    float3 ink = ToLinear(words.rgb / max(words.a, 0.001)) * lerp(1.0, Gaus(d - 1.0, hard) + Gaus(d, hard) + Gaus(d + 1.0, hard), lines) * dots;
    return float4(lerp(c, saturate(ToSrgb(ink)), words.a), 1.0);
}

float4 PSColor(V i) : SV_Target {
    const float3 eye = float3(0.299, 0.587, 0.114);
    float3 c = uImage.Load(int3(i.pos.xy, 0)).rgb, warm = float3(1.0 + 0.2 * uWarmth, 1.0, 1.0 - 0.2 * uWarmth);
    c = (c * uLight * warm / dot(warm, eye) - 0.5) * uContrast + 0.5;
    c = lerp(dot(c, eye), c, uSaturation);
    return float4(pow(saturate(c), 1.0 / uGamma), 1.0);
}
)HLSL";

} // namespace

struct Canvas { // somewhere to draw that is drawn again later
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<ID3D11RenderTargetView> target;
    ComPtr<ID3D11ShaderResourceView> view;
    int w = 0, h = 0;
    bool fit(ID3D11Device* device, int width, int height) {
        if (view && w == width && h == height) return true;
        *this = {};
        const CD3D11_TEXTURE2D_DESC td(DXGI_FORMAT_B8G8R8A8_UNORM, static_cast<UINT>(width), static_cast<UINT>(height), 1, 1, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE);
        w = width;
        h = height;
        return SUCCEEDED(device->CreateTexture2D(&td, nullptr, &texture)) && SUCCEEDED(device->CreateRenderTargetView(texture.Get(), nullptr, &target)) &&
               SUCCEEDED(device->CreateShaderResourceView(texture.Get(), nullptr, &view));
    }
};

struct Presenter::Gpu {
    Canvas words, scene;              // the sharp letters for the old TV; the picture before the color correction
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> ctx;
    ComPtr<IDXGISwapChain1> swap;
    ComPtr<ID3D11Texture2D> target, image, menu, layer;
    ComPtr<ID3D11RenderTargetView> targetView;
    ComPtr<ID3D11ShaderResourceView> imageView, menuView, layerView;
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> picture, sides, menuPs, layerPs, color;
    ComPtr<ID3D11Buffer> constants;
    ComPtr<ID3D11SamplerState> linear, point;
    ComPtr<ID3D11BlendState> alpha;
    std::vector<hd::Overlay> texts;
    unsigned number = 0;
};

SIZE whole_steps(int w, int h, int outW, int outH, float pixel) {
    for (int down = outH / h; down > 0; --down) {
        const int across = std::max(1L, std::lround(down * pixel));
        if (across * w <= outW) return {across, down};
    }
    return {};
}

Placement place_picture(int frameW, int outW, int outH, bool whole, SIZE points, float pixel) {
    Placement p;
    if (outW <= 0 || outH <= 0) return p;
    if (const SIZE k = whole ? whole_steps(points.cx, points.cy, outW, outH, pixel) : SIZE{}; k.cx) { // a window smaller than the picture: as usual
        const float step = static_cast<float>(k.cx * points.cx) / 640;     // for each point of the frame
        const int w = std::min(std::max(640, frameW), static_cast<int>(outW / step));
        p.srcW = static_cast<float>(w);
        p.srcX = static_cast<float>((frameW - w) / 2);
        p.w = std::floor(w * step);
        p.h = static_cast<float>(points.cy * k.cy);
        p.x = std::floor((outW - p.w) / 2);
        p.y = std::floor((outH - p.h) / 2);
        return p;
    }
    p.srcW = std::clamp(480.0f * outW / outH, 640.0f, static_cast<float>(std::max(640, frameW)));
    p.srcX = (frameW - p.srcW) / 2;
    const float scale = std::min(outW / p.srcW, outH / 480.0f);
    p.w = std::round(p.srcW * scale);
    p.h = std::round(480.0f * scale);
    p.x = std::floor((outW - p.w) / 2);
    p.y = std::floor((outH - p.h) / 2);
    return p;
}

POINT to_picture(const Placement& p, int x, int y) { // from the middle of the window's point
    return {static_cast<LONG>(std::floor((x + 0.5f - p.x) / p.w * p.srcW + p.srcX)), static_cast<LONG>(std::floor((y + 0.5f - p.y) / p.h * 480))};
}

bool Presenter::init(HWND hwnd, int w, int h) {
    delete m_gpu; // one swap chain per window
    m_gpu = nullptr;
    auto gpu = std::make_unique<Gpu>();
    m_hwnd = hwnd;
    m_outW = w;
    m_outH = h;
    m_wanted = true;
    m_lost = false;
    m_nextTry = GetTickCount64() + 1000;
    HRESULT hr = E_FAIL;
    for (const D3D_DRIVER_TYPE type : {D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP}) {
        hr = D3D11CreateDevice(nullptr, type, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, &gpu->device, nullptr, &gpu->ctx);
        if (SUCCEEDED(hr)) break;
    }
    const auto fail = [](const char* what, HRESULT code) {
        RuntimeLogger::instance().logf("Direct3D 11: %s failed (0x%08lX)", what, static_cast<unsigned long>(code));
        return false;
    };
    if (FAILED(hr)) return fail("device", hr);

    ComPtr<ID3DBlob> code, error;
    const auto compile = [&](const char* entry, const char* model) {
        code.Reset();
        hr = D3DCompile(kShader, sizeof(kShader) - 1, "gag", nullptr, nullptr, entry, model, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &error);
        if (FAILED(hr) && error) RuntimeLogger::instance().logf("%s", static_cast<const char*>(error->GetBufferPointer()));
        return SUCCEEDED(hr);
    };
    if (!compile("VSMain", "vs_4_0") || FAILED(hr = gpu->device->CreateVertexShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &gpu->vs))) return fail("vertex shader", hr);
    for (const auto& [entry, ps] : {std::pair{"PSPicture", gpu->picture.GetAddressOf()}, std::pair{"PSSides", gpu->sides.GetAddressOf()}, std::pair{"PSMenu", gpu->menuPs.GetAddressOf()}, std::pair{"PSLayer", gpu->layerPs.GetAddressOf()}, std::pair{"PSColor", gpu->color.GetAddressOf()}}) {
        if (!compile(entry, "ps_4_0") || FAILED(hr = gpu->device->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, ps))) return fail(entry, hr);
    }

    CD3D11_BUFFER_DESC cb(sizeof(Constants), D3D11_BIND_CONSTANT_BUFFER);
    CD3D11_TEXTURE2D_DESC td(DXGI_FORMAT_B8G8R8A8_UNORM, kTexW, kTexH, 1, 0, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET);
    td.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
    CD3D11_SAMPLER_DESC sd(D3D11_DEFAULT);
    CD3D11_BLEND_DESC bd(D3D11_DEFAULT);
    auto& rt = bd.RenderTarget[0];
    rt.BlendEnable = TRUE;
    rt.SrcBlend = D3D11_BLEND_SRC_ALPHA;
    rt.DestBlend = rt.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    if (FAILED(hr = gpu->device->CreateBuffer(&cb, nullptr, &gpu->constants)) || FAILED(hr = gpu->device->CreateTexture2D(&td, nullptr, &gpu->image)) ||
        FAILED(hr = gpu->device->CreateShaderResourceView(gpu->image.Get(), nullptr, &gpu->imageView)) ||
        FAILED(hr = gpu->device->CreateSamplerState(&sd, &gpu->linear)) || FAILED(hr = gpu->device->CreateBlendState(&bd, &gpu->alpha))) return fail("resources", hr);
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
    if (FAILED(hr = gpu->device->CreateSamplerState(&sd, &gpu->point))) return fail("sampler", hr);

    if (hwnd) {
        ComPtr<IDXGIDevice1> dxgi;
        ComPtr<IDXGIAdapter> adapter;
        ComPtr<IDXGIFactory2> factory;
        gpu->device.As(&dxgi);
        if (!dxgi || FAILED(hr = dxgi->GetAdapter(&adapter)) || FAILED(hr = adapter->GetParent(IID_PPV_ARGS(&factory)))) return fail("factory", hr);
        dxgi->SetMaximumFrameLatency(1);
        DXGI_SWAP_CHAIN_DESC1 sc{};
        sc.Width = static_cast<UINT>(w);
        sc.Height = static_cast<UINT>(h);
        sc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        sc.SampleDesc.Count = 1;
        sc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        sc.BufferCount = 2;
        sc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        if (FAILED(factory->CreateSwapChainForHwnd(gpu->device.Get(), hwnd, &sc, nullptr, nullptr, &gpu->swap))) {
            sc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD; // before Windows 10
            sc.BufferCount = 1;
            if (FAILED(hr = factory->CreateSwapChainForHwnd(gpu->device.Get(), hwnd, &sc, nullptr, nullptr, &gpu->swap))) return fail("swap chain", hr);
        }
        factory->MakeWindowAssociation(hwnd, DXGI_MWA_NO_ALT_ENTER);
    }
    static unsigned made = 0;
    gpu->number = ++made;
    m_gpu = gpu.release();
    if (!m_bgra.empty()) m_gpu->ctx->UpdateSubresource(m_gpu->image.Get(), 0, nullptr, m_bgra.data(), kTexW * 4, 0);
    if (m_layer) set_layer(m_layer, m_layerW, m_layerH, {0, 0, m_layerW, m_layerH});
    if (m_menu) set_menu(m_menu, m_menuRect.left, m_menuRect.top, m_menuRect.right - m_menuRect.left, m_menuRect.bottom - m_menuRect.top);
    return create_target();
}

bool Presenter::ready() {
    const bool gone = m_lost || (m_gpu && FAILED(m_gpu->device->GetDeviceRemovedReason()));
    if (m_gpu && m_gpu->targetView && !gone) return true;
    if (!m_wanted || GetTickCount64() < m_nextTry) return false;
    RuntimeLogger::instance().logf("Direct3D 11: new device (the last one %s)", gone ? "was lost" : "failed");
    return init(m_hwnd, m_outW, m_outH);
}

bool Presenter::create_target() {
    auto& g = *m_gpu;
    g.targetView.Reset();
    g.target.Reset();
    if (g.swap) {
        g.ctx->ClearState();
        g.swap->ResizeBuffers(0, static_cast<UINT>(m_outW), static_cast<UINT>(m_outH), DXGI_FORMAT_UNKNOWN, 0);
        g.swap->GetBuffer(0, IID_PPV_ARGS(&g.target));
    } else {
        const CD3D11_TEXTURE2D_DESC td(DXGI_FORMAT_B8G8R8A8_UNORM, static_cast<UINT>(m_outW), static_cast<UINT>(m_outH), 1, 1, D3D11_BIND_RENDER_TARGET);
        g.device->CreateTexture2D(&td, nullptr, &g.target);
    }
    return g.target && SUCCEEDED(g.device->CreateRenderTargetView(g.target.Get(), nullptr, &g.targetView));
}

void Presenter::resize(int w, int h) {
    if (w <= 0 || h <= 0 || (w == m_outW && h == m_outH)) return;
    m_outW = w;
    m_outH = h;
    if (m_gpu) create_target();
    draw();
}

void Presenter::submit(const uint32_t* bgra, int w, std::vector<hd::Overlay> texts) {
    if (w > kTexW || !ready()) return;
    m_gpu->texts = std::move(texts);
    m_layerOn = std::exchange(m_layerNew, false);
    m_frameW = w;
    m_bgra.resize(kTexW * kTexH);
    for (int y = 0; y < kTexH; ++y) std::copy_n(bgra + y * w, w, m_bgra.data() + y * kTexW);
    const D3D11_BOX box{0, 0, 0, static_cast<UINT>(w), kTexH, 1};
    m_gpu->ctx->UpdateSubresource(m_gpu->image.Get(), 0, &box, m_bgra.data(), kTexW * 4, 0);
    draw();
}

void Presenter::set_layer(const uint32_t* bgra, int w, int h, const RECT& dirty) {
    m_layerNew = true;
    if (!m_gpu || dirty.right <= dirty.left) return;
    auto& g = *m_gpu;
    RECT part = dirty;
    if (!g.layer) {
        const CD3D11_TEXTURE2D_DESC td(DXGI_FORMAT_B8G8R8A8_UNORM, static_cast<UINT>(w), static_cast<UINT>(h), 1, 1);
        if (FAILED(g.device->CreateTexture2D(&td, nullptr, &g.layer)) || FAILED(g.device->CreateShaderResourceView(g.layer.Get(), nullptr, &g.layerView))) return;
        part = {0, 0, w, h};
    }
    m_layer = bgra;
    m_layerW = w;
    m_layerH = h;
    const D3D11_BOX box{static_cast<UINT>(part.left), static_cast<UINT>(part.top), 0, static_cast<UINT>(part.right), static_cast<UINT>(part.bottom), 1};
    g.ctx->UpdateSubresource(g.layer.Get(), 0, &box, bgra + static_cast<size_t>(part.top) * w + part.left, static_cast<UINT>(w * 4), 0);
}

void Presenter::set_menu(const std::vector<uint32_t>* bgra, int x, int y, int w, int h) {
    m_menu = bgra;
    m_menuRect = {x, y, x + w, y + h};
    if (!m_gpu) return;
    auto& g = *m_gpu;
    g.menuView.Reset();
    g.menu.Reset();
    if (!bgra || bgra->empty()) return;
    const CD3D11_TEXTURE2D_DESC td(DXGI_FORMAT_B8G8R8A8_UNORM, static_cast<UINT>(w), static_cast<UINT>(h), 1, 1);
    const D3D11_SUBRESOURCE_DATA data{bgra->data(), static_cast<UINT>(w * 4), 0};
    if (SUCCEEDED(g.device->CreateTexture2D(&td, &data, &g.menu))) g.device->CreateShaderResourceView(g.menu.Get(), nullptr, &g.menuView);
}

void Presenter::draw(bool show) {
    if (!m_gpu || !m_gpu->targetView) return;
    auto& g = *m_gpu;
    auto* ctx = g.ctx.Get();
    const Placement p = placement();
    Constants c{};
    c.texSize[0] = kTexW;
    c.texSize[1] = kTexH;
    c.scanlines = m_cfg.scanlines;
    c.mask = m_cfg.mask;
    c.bloom = m_cfg.bloom;
    c.sharpness = m_cfg.sharpness;
    c.curvature = m_cfg.curvature;
    c.brightness = m_cfg.brightness;
    c.crt = static_cast<int>(m_cfg.crt);
    c.nearest = m_cfg.filter != Filter::Sharp;
    // At 1080 lines the dots are 1 point wide on a monitor and 2 on a TV; whole points for each group of three, or bands show up.
    c.pitchX = std::max(2.0f, std::round((m_cfg.crt == Crt::ShadowMask ? 6 : 3) * p.h / 1080));
    c.pitchY = std::max(2.0f, std::round(2 * p.h / 1080));
    c.light = m_cfg.light;
    c.contrast = m_cfg.contrast;
    c.saturation = m_cfg.saturation;
    c.gamma = m_cfg.gamma;
    c.warmth = m_cfg.warmth;
    const bool neutral = !m_cfg.color || (c.light == 1 && c.contrast == 1 && c.saturation == 1 && c.gamma == 1 && c.warmth == 0);
    const bool graded = !neutral && g.scene.fit(g.device.Get(), m_outW, m_outH);
    ID3D11RenderTargetView* const canvas = graded ? g.scene.target.Get() : g.targetView.Get();

    const float black[4] = {0, 0, 0, 1};
    ctx->OMSetRenderTargets(1, &canvas, nullptr);
    ctx->ClearRenderTargetView(canvas, black);
    ctx->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFF);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->VSSetShader(g.vs.Get(), nullptr, 0);
    ctx->PSSetConstantBuffers(0, 1, g.constants.GetAddressOf());
    ID3D11SamplerState* samplers[] = {g.linear.Get(), g.point.Get()};
    ctx->PSSetSamplers(0, 2, samplers);
    ctx->PSSetShaderResources(0, 1, g.imageView.GetAddressOf());
    const auto pass = [&](ID3D11PixelShader* ps, float x, float y, float w, float h) {
        const D3D11_VIEWPORT vp{x, y, w, h, 0, 1};
        ctx->RSSetViewports(1, &vp);
        ctx->PSSetShader(ps, nullptr, 0);
        ctx->Draw(3, 0);
    };
    const auto source = [&](float x, float y, float w, float h) {
        c.srcOrigin[0] = x / kTexW;
        c.srcOrigin[1] = y / kTexH;
        c.srcSize[0] = w / kTexW;
        c.srcSize[1] = h / kTexH;
        ctx->UpdateSubresource(g.constants.Get(), 0, nullptr, &c, 0, 0);
    };

    if (m_cfg.blurSides && (p.w < m_outW - 1 || p.h < m_outH - 1)) {
        ctx->GenerateMips(g.imageView.Get());
        const float zoom = std::max(m_outW / p.srcW, m_outH / 480.0f), w = m_outW / zoom, h = m_outH / zoom; // fills the window
        source(p.srcX + (p.srcW - w) / 2, (480 - h) / 2, w, h);
        pass(g.sides.Get(), 0, 0, static_cast<float>(m_outW), static_cast<float>(m_outH));
    }
    const auto letters = [&](float left, float top) {
        ctx->OMSetBlendState(g.alpha.Get(), nullptr, 0xFFFFFFFF);
        if (g.layerView && m_layerOn) {
            source(p.srcX * kTexW / m_frameW, 0, p.srcW * kTexW / m_frameW, 480); // the layer covers the whole frame
            ctx->PSSetShaderResources(0, 1, g.layerView.GetAddressOf());
            pass(g.layerPs.Get(), left, top, p.w, p.h);
        }
        for (const hd::Overlay& t : g.texts) {
            hd::Sprite& s = *t.sprite;
            if (!s.texture || s.device != g.number) {
                const CD3D11_TEXTURE2D_DESC td(DXGI_FORMAT_B8G8R8A8_UNORM, static_cast<UINT>(s.w), static_cast<UINT>(s.h), 1, 1, D3D11_BIND_SHADER_RESOURCE, D3D11_USAGE_IMMUTABLE);
                const D3D11_SUBRESOURCE_DATA data{s.bgra.data(), static_cast<UINT>(s.w * 4), 0};
                ComPtr<ID3D11Texture2D> texture;
                ComPtr<ID3D11ShaderResourceView> view;
                if (FAILED(g.device->CreateTexture2D(&td, &data, &texture)) || FAILED(g.device->CreateShaderResourceView(texture.Get(), nullptr, &view))) continue;
                s.texture = {view.Detach(), [](void* v) { static_cast<ID3D11ShaderResourceView*>(v)->Release(); }};
                s.device = g.number;
            }
            auto* view = static_cast<ID3D11ShaderResourceView*>(s.texture.get());
            ctx->PSSetShaderResources(0, 1, &view);
            pass(g.menuPs.Get(), left + t.x, top + t.y, static_cast<float>(s.w), static_cast<float>(s.h));
        }
    };
    ID3D11ShaderResourceView* const none[2] = {};
    const bool tube = m_cfg.crt != Crt::Off && g.words.fit(g.device.Get(), static_cast<int>(p.w), static_cast<int>(p.h));
    if (tube) { // the letters go through the old TV: first alone, then with the picture
        constexpr float clear[4] = {};
        ctx->OMSetRenderTargets(1, g.words.target.GetAddressOf(), nullptr);
        ctx->ClearRenderTargetView(g.words.target.Get(), clear);
        letters(0, 0);
        ctx->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFF);
        ctx->OMSetRenderTargets(1, &canvas, nullptr);
        ctx->PSSetShaderResources(0, 1, g.imageView.GetAddressOf());
        ctx->PSSetShaderResources(1, 1, g.words.view.GetAddressOf());
    }
    source(p.srcX, 0, p.srcW, 480);
    pass(g.picture.Get(), p.x, p.y, p.w, p.h);
    ctx->PSSetShaderResources(0, 2, none);
    if (!tube) letters(p.x, p.y);
    if (graded) {
        ctx->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFF);
        ctx->PSSetShaderResources(0, 1, none);
        ctx->OMSetRenderTargets(1, g.targetView.GetAddressOf(), nullptr);
        ctx->ClearRenderTargetView(g.targetView.Get(), black);
        ctx->PSSetShaderResources(0, 1, g.scene.view.GetAddressOf());
        if (m_cfg.blurSides) pass(g.color.Get(), 0, 0, static_cast<float>(m_outW), static_cast<float>(m_outH));
        else pass(g.color.Get(), p.x, p.y, p.w, p.h);                        // black sides stay black
        ctx->PSSetShaderResources(0, 1, none);
    }
    ctx->OMSetBlendState(g.alpha.Get(), nullptr, 0xFFFFFFFF);
    if (g.menuView) {
        ctx->PSSetShaderResources(0, 1, g.menuView.GetAddressOf());
        pass(g.menuPs.Get(), static_cast<float>(m_menuRect.left), static_cast<float>(m_menuRect.top),
             static_cast<float>(m_menuRect.right - m_menuRect.left), static_cast<float>(m_menuRect.bottom - m_menuRect.top));
    }
    if (g.swap && show) g.swap->Present(0, 0); // the game sets the pace; Windows shows whole frames
}

bool Presenter::capture(std::vector<uint8_t>& bgra, int& w, int& h) {
    if (!m_gpu || !m_gpu->target) return false;
    draw(false); // what was shown is no longer in the buffer
    auto& g = *m_gpu;
    const CD3D11_TEXTURE2D_DESC td(DXGI_FORMAT_B8G8R8A8_UNORM, static_cast<UINT>(m_outW), static_cast<UINT>(m_outH), 1, 1, 0, D3D11_USAGE_STAGING, D3D11_CPU_ACCESS_READ);
    ComPtr<ID3D11Texture2D> copy;
    D3D11_MAPPED_SUBRESOURCE map{};
    if (FAILED(g.device->CreateTexture2D(&td, nullptr, &copy))) return false;
    g.ctx->CopyResource(copy.Get(), g.target.Get());
    if (FAILED(g.ctx->Map(copy.Get(), 0, D3D11_MAP_READ, 0, &map))) return false;
    w = m_outW;
    h = m_outH;
    bgra.resize(static_cast<size_t>(w) * h * 4);
    for (int y = 0; y < h; ++y) std::memcpy(&bgra[static_cast<size_t>(y) * w * 4], static_cast<const uint8_t*>(map.pData) + static_cast<size_t>(y) * map.RowPitch, static_cast<size_t>(w) * 4);
    g.ctx->Unmap(copy.Get(), 0);
    return true;
}

} // namespace gag
