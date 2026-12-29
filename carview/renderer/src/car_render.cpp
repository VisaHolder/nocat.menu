#include "car_render.h"
#include "car_model.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <d3d11.h>
#include <dxgi1_6.h>
#include <wrl/client.h>
#include "shaders.inl"
#include "environment.inl"

using Microsoft::WRL::ComPtr;
namespace {
constexpr int kSamples = 4;               // edge samples of one pass; shifted passes add up to more in little memory
constexpr int kDirections = 256;          // of the baked shadowing (CarVS divides by it)
constexpr UINT kCube = 256, kCubeMips = 6, kDepthMap = 1024, kFloorMap = 160;
constexpr float kPi = 3.14159265f;
constexpr float kLens = 20.f, kPitch = 8.f;               // degrees: a long lens, a little above the car
constexpr float kFillWidth = 0.80f;                       // how much of the picture's width the car takes at its widest

struct Mat { float m[16]; };  // column by column, for mul(matrix, vector)
Mat operator*(const Mat& a, const Mat& b) {
    Mat o = {};
    for (int c = 0; c < 4; ++c) for (int r = 0; r < 4; ++r) for (int k = 0; k < 4; ++k) o.m[c * 4 + r] += a.m[k * 4 + r] * b.m[c * 4 + k];
    return o;
}
Mat turned(float a) { const float c = std::cos(a), s = std::sin(a); return {{c, 0, -s, 0, 0, 1, 0, 0, s, 0, c, 0, 0, 0, 0, 1}}; }

// The shaders' constants, laid out as in shaders.hlsl.
struct Frame { Mat viewProj, model; float eye[3], shadow, floorRect[4], floorOpen, reflect, measure, glint; Mat sunMap; float sun[4], look[4], lightAt[kMaxCarLights][4], lightColour[kMaxCarLights][4], lightDir[kMaxCarLights][4], lightAxis[kMaxCarLights][4], sunColour[4]; Mat envRot; };
struct Material { float base[4], emissive[4], metallic, roughness, coat, coatRoughness, flake, normalScale, alphaCut, occlusion; uint32_t maps; float pad[3], uvTransform[4], flip[4], ramp[32][4], rampInfo[4], rampPhase[4], mask[4], mask2[4], uvMR[4], uvN[4]; };
struct Blur { float step[2], pad[2]; };
struct Cube { uint32_t face; float roughness, sky, pad; float sun[4], ground[4], tint[4], sunColour[4], aureole[4]; };
struct Bake { Mat viewProj; float dir[3]; uint32_t count; float box[4]; };

double now() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
D3D11_VIEWPORT viewport(UINT w, UINT h) { return {0, 0, float(w), float(h), 0, 1}; }
// An orthographic camera looking down -dir at the middle of a car `top` high, all within `radius`; depth 0 to 1.
Mat lookFrom(const float* dir, float radius, float top) {
    const float r = std::hypot(dir[0], dir[2]), s0 = r > 1e-3f ? -dir[2] / r : 1, s2 = r > 1e-3f ? dir[0] / r : 0, k = 1 / radius, mid = 0.5f * top;
    const float u[3] = {dir[1] * s2, dir[2] * s0 - dir[0] * s2, -dir[1] * s0};
    return {{s0 * k, u[0] * k, -dir[0] * k * 0.5f, 0, 0, u[1] * k, -dir[1] * k * 0.5f, 0, s2 * k, u[2] * k, -dir[2] * k * 0.5f, 0, 0, -u[1] * mid * k, 0.5f + dir[1] * mid * k * 0.5f, 1}};
}
}  // namespace

struct CarRender::Impl {
    std::string error, info;
    CarRenderOptions o;
    ComPtr<ID3D11Device> dev;
    ComPtr<ID3D11DeviceContext> cx;
    ComPtr<ID3D11VertexShader> quadVS, depthVS, floorVS, carVS, lampVS;
    ComPtr<ID3D11PixelShader> studioPS, specularPS, irradiancePS, floorPS, carPS, resolvePS, outputPS, glowPS, blurPS, lampPS, envPS;
    ComPtr<ID3D11ComputeShader> seenCS, floorCS, packCS;
    ComPtr<ID3D11InputLayout> depthLayout, carLayout;
    ComPtr<ID3D11Buffer> frameCB, materialCB, cubeCB, bakeCB, blurCB;
    ComPtr<ID3D11SamplerState> wrap, clamp, compare;
    ComPtr<ID3D11RasterizerState> solid, decal;
    ComPtr<ID3D11DepthStencilState> depthOn, depthRead, depthOff;
    ComPtr<ID3D11BlendState> over, add;
    ComPtr<ID3D11ShaderResourceView> specular, metalSpecular, irradiance, sampleSRV, sumSRV;
    ComPtr<ID3D11RenderTargetView> sampleRTV, sumRTV, outRTV;
    ComPtr<ID3D11DepthStencilView> sampleDSV, sunDSV;
    ComPtr<ID3D11ShaderResourceView> sunSRV;
    // the glow of the lit parts: how much of each sample they gave (with the samples), then half and quarter size, blurred
    ComPtr<ID3D11RenderTargetView> shareRTV, glowRTV[4];
    ComPtr<ID3D11ShaderResourceView> shareSRV, glowSRV[4];
    bool aureoleOff = false;  // while the metals' reflections are made: the bright sky round the sun is the paint's (fitted on paint; rims came out too bright)
    float envFloor = 0;  // 1: the place's cube shows our floor below the horizon (the stage)
    bool glows = false;
    int lamps = 0;  // the car has a part bright enough to glow; else none of it is drawn
    float sunWorld[3] = {0, 1, 0};
    ComPtr<ID3D11Texture2D> outTex, readback;
    ComPtr<ID3D11Query> clock, begun, ended, reached;
    ComPtr<IDXGIAdapter3> card;
    float gpuMs = 0;
    // the car
    CarModel car;
    ComPtr<ID3D11Buffer> vertices, indices;
    ComPtr<ID3D11ShaderResourceView> seen, floorMap;
    std::vector<ComPtr<ID3D11ShaderResourceView>> images;
    std::vector<CarPart> order;  // solid, then stickers, then glass
    Mat view, proj;
    float eye[3], floorRect[4], floorOpen = 1;
    std::vector<uint8_t> savedShadow;  // CarRender::useShadowing(): the next load takes it instead of baking, when it fits

    bool fail(const char* what) { error = what; return false; }
    template <class T> void fill(ComPtr<ID3D11Buffer>& b, const T& v) { cx->UpdateSubresource(b.Get(), 0, nullptr, &v, 0, 0); }
    void unbind() { ID3D11ShaderResourceView* none[8] = {}; cx->PSSetShaderResources(0, 8, none); cx->VSSetShaderResources(0, 8, none); }
    ComPtr<ID3D11Texture2D> texture(UINT w, UINT h, DXGI_FORMAT f, UINT bind, UINT mips = 1, UINT layers = 1, UINT samples = 1, UINT misc = 0) {
        D3D11_TEXTURE2D_DESC d = {};
        d.Width = w; d.Height = h; d.MipLevels = mips; d.ArraySize = layers; d.Format = f; d.SampleDesc.Count = samples; d.BindFlags = bind; d.MiscFlags = misc;
        ComPtr<ID3D11Texture2D> t; dev->CreateTexture2D(&d, nullptr, &t);
        return t;
    }

    // ---- once ------------------------------------------------------------------------------------------------------------------
    bool device() {
        ComPtr<IDXGIFactory6> factory; ComPtr<IDXGIAdapter1> adapter;
        if (!o.software && SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) {
            if (o.adapterLuid) factory->EnumAdapterByLuid(*static_cast<const LUID*>(o.adapterLuid), IID_PPV_ARGS(&adapter));
            if (!adapter) factory->EnumAdapterByGpuPreference(0, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_PPV_ARGS(&adapter));
        }
        const D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;
        const D3D_DRIVER_TYPE type = o.software ? D3D_DRIVER_TYPE_WARP : adapter ? D3D_DRIVER_TYPE_UNKNOWN : D3D_DRIVER_TYPE_HARDWARE;
        if (FAILED(D3D11CreateDevice(adapter.Get(), type, nullptr, D3D11_CREATE_DEVICE_SINGLETHREADED, &level, 1, D3D11_SDK_VERSION, &dev, nullptr, &cx))) return fail("no Direct3D 11 device");
        ComPtr<IDXGIDevice> dx;
        if (SUCCEEDED(dev.As(&dx))) {
            dx->SetGPUThreadPriority(-7);  // the game's own drawing goes first
            ComPtr<IDXGIAdapter> a; if (SUCCEEDED(dx->GetAdapter(&a))) a.As(&card);
        }
        return true;
    }
    bool pipeline() {
        bool ok = true;
        auto check = [&](HRESULT hr) { ok = ok && SUCCEEDED(hr); };
#define VS(v, name) check(dev->CreateVertexShader(k##name, sizeof k##name, nullptr, &v))
#define PS(v, name) check(dev->CreatePixelShader(k##name, sizeof k##name, nullptr, &v))
#define CS(v, name) check(dev->CreateComputeShader(k##name, sizeof k##name, nullptr, &v))
        VS(quadVS, QuadVS); VS(depthVS, DepthVS); VS(floorVS, FloorVS); VS(carVS, CarVS); VS(lampVS, LampVS);
        PS(studioPS, StudioPS); PS(specularPS, SpecularPS); PS(irradiancePS, IrradiancePS); PS(floorPS, FloorPS); PS(carPS, CarPS); PS(resolvePS, ResolvePS); PS(outputPS, OutputPS); PS(glowPS, GlowPS); PS(blurPS, BlurPS); PS(lampPS, LampPS); PS(envPS, EnvPS);
        CS(seenCS, SeenCS); CS(floorCS, FloorCS); CS(packCS, PackCS);
#undef VS
#undef PS
#undef CS
        const D3D11_INPUT_ELEMENT_DESC in[] = {{"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
                                               {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0},
                                               {"TEXCOORD", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0}};
        check(dev->CreateInputLayout(in, 1, kDepthVS, sizeof kDepthVS, &depthLayout));
        check(dev->CreateInputLayout(in, 3, kCarVS, sizeof kCarVS, &carLayout));
        auto constants = [&](ComPtr<ID3D11Buffer>& b, size_t size) { const D3D11_BUFFER_DESC d = {UINT(size), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0}; check(dev->CreateBuffer(&d, nullptr, &b)); };
        constants(frameCB, sizeof(Frame)); constants(materialCB, sizeof(Material)); constants(cubeCB, sizeof(Cube)); constants(bakeCB, sizeof(Bake)); constants(blurCB, sizeof(Blur));

        D3D11_SAMPLER_DESC s = {};
        s.Filter = D3D11_FILTER_ANISOTROPIC; s.MaxAnisotropy = 8; s.MaxLOD = D3D11_FLOAT32_MAX;
        s.AddressU = s.AddressV = s.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
        check(dev->CreateSamplerState(&s, &wrap));
        s.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR; s.AddressU = s.AddressV = s.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        check(dev->CreateSamplerState(&s, &clamp));
        s.Filter = D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT; s.ComparisonFunc = D3D11_COMPARISON_LESS_EQUAL;
        s.AddressU = s.AddressV = D3D11_TEXTURE_ADDRESS_BORDER; std::fill(s.BorderColor, s.BorderColor + 4, 1.f);
        check(dev->CreateSamplerState(&s, &compare));

        D3D11_RASTERIZER_DESC r = {};
        r.FillMode = D3D11_FILL_SOLID; r.CullMode = D3D11_CULL_NONE; r.FrontCounterClockwise = TRUE; r.DepthClipEnable = TRUE; r.MultisampleEnable = TRUE;
        check(dev->CreateRasterizerState(&r, &solid));
        r.DepthBias = -20; r.SlopeScaledDepthBias = -1;
        check(dev->CreateRasterizerState(&r, &decal));

        D3D11_DEPTH_STENCIL_DESC d = {};
        d.DepthEnable = TRUE; d.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL; d.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
        check(dev->CreateDepthStencilState(&d, &depthOn));
        d.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
        check(dev->CreateDepthStencilState(&d, &depthRead));
        d.DepthEnable = FALSE;
        check(dev->CreateDepthStencilState(&d, &depthOff));

        D3D11_BLEND_DESC b = {};
        auto& t = b.RenderTarget[0];
        t.BlendEnable = TRUE; t.BlendOp = t.BlendOpAlpha = D3D11_BLEND_OP_ADD; t.RenderTargetWriteMask = 15;
        t.SrcBlend = t.SrcBlendAlpha = D3D11_BLEND_ONE; t.DestBlend = t.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
        check(dev->CreateBlendState(&b, &over));
        t.SrcBlend = t.SrcBlendAlpha = D3D11_BLEND_BLEND_FACTOR; t.DestBlend = t.DestBlendAlpha = D3D11_BLEND_ONE;
        check(dev->CreateBlendState(&b, &add));
        auto query = [&](ComPtr<ID3D11Query>& q, D3D11_QUERY kind) { const D3D11_QUERY_DESC d2 = {kind, 0}; check(dev->CreateQuery(&d2, &q)); };
        query(clock, D3D11_QUERY_TIMESTAMP_DISJOINT); query(begun, D3D11_QUERY_TIMESTAMP); query(ended, D3D11_QUERY_TIMESTAMP); query(reached, D3D11_QUERY_EVENT);
        return ok || fail("the card refused the shaders");
    }
    bool targets() {
        const UINT w = UINT(o.width), h = UINT(o.height), both = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        auto samples = texture(w, h, DXGI_FORMAT_R16G16B16A16_FLOAT, both, 1, 1, kSamples), sum = texture(w, h, DXGI_FORMAT_R16G16B16A16_FLOAT, both);
        auto depth = texture(w, h, DXGI_FORMAT_D32_FLOAT, D3D11_BIND_DEPTH_STENCIL, 1, 1, kSamples);
        if (!glowTargets()) return false;
        outTex = texture(w, h, DXGI_FORMAT_B8G8R8A8_UNORM, D3D11_BIND_RENDER_TARGET);
        cx->OMSetRenderTargets(0, nullptr, nullptr);
        const D3D11_TEXTURE2D_DESC d = {w, h, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, {1, 0}, D3D11_USAGE_STAGING, 0, D3D11_CPU_ACCESS_READ, 0};
        dev->CreateTexture2D(&d, nullptr, readback.ReleaseAndGetAddressOf());
        if (!samples || !depth || !sum || !outTex || !readback) return fail("not enough video memory");
        dev->CreateRenderTargetView(samples.Get(), nullptr, sampleRTV.ReleaseAndGetAddressOf()); dev->CreateShaderResourceView(samples.Get(), nullptr, sampleSRV.ReleaseAndGetAddressOf());
        dev->CreateDepthStencilView(depth.Get(), nullptr, sampleDSV.ReleaseAndGetAddressOf());
        dev->CreateRenderTargetView(sum.Get(), nullptr, sumRTV.ReleaseAndGetAddressOf()); dev->CreateShaderResourceView(sum.Get(), nullptr, sumSRV.ReleaseAndGetAddressOf());
        dev->CreateRenderTargetView(outTex.Get(), nullptr, outRTV.ReleaseAndGetAddressOf());
        auto sun = texture(kDepthMap, kDepthMap, DXGI_FORMAT_R16_TYPELESS, D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE);  // 16 bits: plenty for a soft shadow
        if (!sun) return fail("not enough video memory");
        D3D11_DEPTH_STENCIL_VIEW_DESC dv = {}; dv.Format = DXGI_FORMAT_D16_UNORM; dv.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
        D3D11_SHADER_RESOURCE_VIEW_DESC sv = {}; sv.Format = DXGI_FORMAT_R16_UNORM; sv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D; sv.Texture2D.MipLevels = 1;
        dev->CreateDepthStencilView(sun.Get(), &dv, sunDSV.ReleaseAndGetAddressOf()); dev->CreateShaderResourceView(sun.Get(), &sv, sunSRV.ReleaseAndGetAddressOf());
        return true;
    }
    bool glowTargets() {  // only for a car that glows: 6 MB at 1280x720
        for (int k = 0; k < 4; ++k) glowRTV[k].Reset(), glowSRV[k].Reset();
        shareRTV.Reset(); shareSRV.Reset();
        if (!glows) return true;
        const UINT w = UINT(o.width), h = UINT(o.height), both = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        auto share = texture(w, h, DXGI_FORMAT_R8_UNORM, both, 1, 1, kSamples);
        ComPtr<ID3D11Texture2D> glow[4];
        for (int k = 0; k < 4; ++k) glow[k] = texture(std::max(1u, w >> (1 + k / 2)), std::max(1u, h >> (1 + k / 2)), DXGI_FORMAT_R11G11B10_FLOAT, both);
        if (!share || !glow[0] || !glow[1] || !glow[2] || !glow[3]) return fail("not enough video memory");
        dev->CreateRenderTargetView(share.Get(), nullptr, &shareRTV); dev->CreateShaderResourceView(share.Get(), nullptr, &shareSRV);
        for (int k = 0; k < 4; ++k) dev->CreateRenderTargetView(glow[k].Get(), nullptr, &glowRTV[k]), dev->CreateShaderResourceView(glow[k].Get(), nullptr, &glowSRV[k]);
        return true;
    }
    void fullScreen(ID3D11PixelShader* ps, ID3D11RenderTargetView* to, UINT w, UINT h, ID3D11ShaderResourceView* from, UINT slot) {
        const D3D11_VIEWPORT vp = viewport(w, h);
        cx->OMSetRenderTargets(1, &to, nullptr); cx->OMSetDepthStencilState(depthOff.Get(), 0); cx->RSSetViewports(1, &vp); cx->RSSetState(solid.Get());
        cx->IASetInputLayout(nullptr); cx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        cx->VSSetShader(quadVS.Get(), nullptr, 0); cx->PSSetShader(ps, nullptr, 0);
        cx->PSSetShaderResources(slot, 1, &from); cx->PSSetSamplers(1, 1, clamp.GetAddressOf());
        cx->Draw(3, 0);
        unbind();
    }
    // `first` draws the sharpest level, `ps` the rougher ones.
    ComPtr<ID3D11ShaderResourceView> cube(ID3D11PixelShader* first, ID3D11PixelShader* ps, UINT size, UINT mips, bool makeMips, ID3D11ShaderResourceView* from, const float* ground, DXGI_FORMAT format = DXGI_FORMAT_R16G16B16A16_FLOAT, float plain = 0) {
        auto t = texture(size, size, format, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE, makeMips ? 0 : mips, 6, 1,
                         D3D11_RESOURCE_MISC_TEXTURECUBE | (makeMips ? D3D11_RESOURCE_MISC_GENERATE_MIPS : 0));
        ComPtr<ID3D11ShaderResourceView> srv;
        if (!t) return srv;
        cx->PSSetConstantBuffers(2, 1, cubeCB.GetAddressOf());
        for (UINT mip = 0; mip < mips; ++mip) for (UINT face = 0; face < 6; ++face) {
            D3D11_RENDER_TARGET_VIEW_DESC d = {};
            d.Format = format; d.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2DARRAY; d.Texture2DArray = {mip, face, 1};
            ComPtr<ID3D11RenderTargetView> rtv; dev->CreateRenderTargetView(t.Get(), &d, &rtv);
            fill(cubeCB, Cube{face, float(mip) / float(kCubeMips - 1), o.light.sky, plain, {sunWorld[0], sunWorld[1], sunWorld[2], o.light.sun}, {ground[0], ground[1], ground[2], envFloor}, {o.light.skyTint[0], o.light.skyTint[1], o.light.skyTint[2], envFloor > 0.5f ? o.light.stageStrip : 0.f}, {o.light.sunColour[0], o.light.sunColour[1], o.light.sunColour[2], 0}, {aureoleOff ? 0.f : o.light.aureole, o.light.aureoleSharpness, o.light.aureoleFrom, o.light.aureoleFull}});
            fullScreen(mip ? ps : first, rtv.Get(), size >> mip, size >> mip, from, 4);
        }
        cx->OMSetRenderTargets(0, nullptr, nullptr);
        dev->CreateShaderResourceView(t.Get(), nullptr, &srv);
        if (makeMips) cx->GenerateMips(srv.Get());
        return srv;
    }
    bool gameCamera() const { return o.focal > 0; }
    ComPtr<ID3D11ShaderResourceView> loadEnvironment() {
        ComPtr<ID3D11ShaderResourceView> v;
        uint32_t head[2] = {}; std::vector<uint8_t> px;
        if (o.environment == "game") {  // built in: the game's surroundings
            memcpy(head, kGameSurroundings, 8);
            if (sizeof kGameSurroundings == 8 + size_t(head[1]) * head[1] * 48) px.assign(kGameSurroundings + 8, kGameSurroundings + sizeof kGameSurroundings);
        } else {
            FILE* f = fopen(o.environment.c_str(), "rb"); if (!f) return v;
            if (fread(head, 4, 2, f) == 2 && head[0] == 0x31564E45 && head[1] >= 8 && head[1] <= 1024) {  // "ENV1"
                px.resize(size_t(head[1]) * head[1] * 8 * 6);
                if (fread(px.data(), 1, px.size(), f) != px.size()) px.clear();
            }
            fclose(f);
        }
        if (px.empty()) return v;
        D3D11_TEXTURE2D_DESC d = {}; d.Width = d.Height = head[1]; d.MipLevels = 1; d.ArraySize = 6; d.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
        d.SampleDesc.Count = 1; d.BindFlags = D3D11_BIND_SHADER_RESOURCE; d.MiscFlags = D3D11_RESOURCE_MISC_TEXTURECUBE;
        D3D11_SUBRESOURCE_DATA s[6];
        for (int k = 0; k < 6; ++k) s[k] = {px.data() + size_t(k) * head[1] * head[1] * 8, head[1] * 8, 0};
        ComPtr<ID3D11Texture2D> t; dev->CreateTexture2D(&d, s, &t);
        if (t) dev->CreateShaderResourceView(t.Get(), nullptr, &v);
        return v;
    }
    bool studio() {
        cx->OMSetBlendState(nullptr, nullptr, ~0u);
        // the sun, from the camera: level axes, whatever the camera's tilt
        const float az = o.light.sunAzimuth * kPi / 180, el = o.light.sunElevation * kPi / 180;
        float side[3] = {1, 0, 0}, back[3] = {0, 0, 1};
        if (gameCamera()) for (int k = 0; k < 3; k += 2) side[k] = o.view[k], back[k] = o.view[8 + k];
        const float sl = std::max(1e-4f, std::hypot(side[0], side[2])), bl = std::max(1e-4f, std::hypot(back[0], back[2]));
        for (int k = 0; k < 3; ++k) sunWorld[k] = (side[k] / sl * std::sin(az) + back[k] / bl * std::cos(az)) * std::cos(el) + (k == 1) * std::sin(el);
        const float* g = o.light.ground;
        const float* rg = o.light.reflectGround[0] < 0 ? g : o.light.reflectGround;  // the ground as reflections see it
        const float* mg = o.light.metalGround[0] < 0 || gameCamera() ? rg : o.light.metalGround;
        if (!o.environment.empty()) {  // a real place: one cube for the light and the reflections
            const auto place = loadEnvironment();
            if (!place) return fail("can't read the environment");
            envFloor = gameCamera() ? 0.f : 1.f;  // over the game's own picture its ground is real; on the stage the floor is ours
            const auto sharp = cube(envPS.Get(), nullptr, kCube, 1, true, place.Get(), g);
            envFloor = 0;
            irradiance = cube(irradiancePS.Get(), nullptr, 32, 1, false, sharp.Get(), g);
            specular = cube(envPS.Get(), specularPS.Get(), kCube, kCubeMips, false, sharp.Get(), g, DXGI_FORMAT_R11G11B10_FLOAT, 1);
            metalSpecular = specular;
            if (o.light.aureole > 0) { aureoleOff = true; metalSpecular = cube(envPS.Get(), specularPS.Get(), kCube, kCubeMips, false, sharp.Get(), g, DXGI_FORMAT_R11G11B10_FLOAT, 1); aureoleOff = false; }
            return (specular && irradiance && metalSpecular) || fail("no studio");
        }
        const auto sharp = cube(studioPS.Get(), nullptr, kCube, 1, true, nullptr, g);
        irradiance = cube(irradiancePS.Get(), nullptr, 32, 1, false, sharp.Get(), g);
        if (rg == g) specular = cube(studioPS.Get(), specularPS.Get(), kCube, kCubeMips, false, sharp.Get(), g, DXGI_FORMAT_R11G11B10_FLOAT);
        else {
            const auto seen = cube(studioPS.Get(), nullptr, kCube, 1, true, nullptr, rg);
            specular = cube(studioPS.Get(), specularPS.Get(), kCube, kCubeMips, false, seen.Get(), rg, DXGI_FORMAT_R11G11B10_FLOAT);
        }
        if (mg == rg) metalSpecular = specular;
        else {
            const auto metalSharp = cube(studioPS.Get(), nullptr, kCube, 1, true, nullptr, mg);
            metalSpecular = cube(studioPS.Get(), specularPS.Get(), kCube, kCubeMips, false, metalSharp.Get(), mg, DXGI_FORMAT_R11G11B10_FLOAT);
        }
        return (specular && irradiance && metalSpecular) || fail("no studio");
    }

    void drop() {  // the car's memory goes back now, not when Direct3D gets round to it
        seen.Reset(); floorMap.Reset(); vertices.Reset(); indices.Reset(); images.clear();
        cx->ClearState(); cx->Flush();
        ComPtr<IDXGIDevice3> dx;
        if (SUCCEEDED(dev.As(&dx))) dx->Trim();
    }

    // ---- for each car ------------------------------------------------------------------------------------------------------------
    ComPtr<ID3D11ShaderResourceView> upload(const CarImage& i, bool colour) {
        if (i.format == 71 || i.format == 77) {  // block compressed, every size given: as it is
            std::vector<D3D11_SUBRESOURCE_DATA> s; size_t at = 0; int w = i.width, h = i.height;
            for (int k = 0; k < i.mips; ++k) {
                const size_t n = blockBytes(i.format, w, h); if (at + n > i.blocks.size()) break;
                s.push_back({i.blocks.data() + at, UINT((w + 3) / 4 * (i.format == 77 ? 16 : 8)), 0}); at += n; w = std::max(1, w / 2); h = std::max(1, h / 2);
            }
            const DXGI_FORMAT f = i.format == 71 ? (colour ? DXGI_FORMAT_BC1_UNORM_SRGB : DXGI_FORMAT_BC1_UNORM) : (colour ? DXGI_FORMAT_BC3_UNORM_SRGB : DXGI_FORMAT_BC3_UNORM);
            const D3D11_TEXTURE2D_DESC d = {UINT(i.width), UINT(i.height), UINT(s.size()), 1, f, {1, 0}, D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE, 0, 0};
            ComPtr<ID3D11Texture2D> t; ComPtr<ID3D11ShaderResourceView> v;
            if (s.empty() || (i.width % 4 && i.width > 4) || (i.height % 4 && i.height > 4) || FAILED(dev->CreateTexture2D(&d, s.data(), &t))) return v;
            dev->CreateShaderResourceView(t.Get(), nullptr, &v); return v;
        }
        auto t = texture(UINT(i.width), UINT(i.height), DXGI_FORMAT_R8G8B8A8_TYPELESS, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE, 0, 1, 1, D3D11_RESOURCE_MISC_GENERATE_MIPS);
        ComPtr<ID3D11ShaderResourceView> v;
        if (!t) return v;
        D3D11_SHADER_RESOURCE_VIEW_DESC d = {};
        d.Format = colour ? DXGI_FORMAT_R8G8B8A8_UNORM_SRGB : DXGI_FORMAT_R8G8B8A8_UNORM; d.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D; d.Texture2D.MipLevels = UINT(-1);
        cx->UpdateSubresource(t.Get(), 0, nullptr, i.rgba.data(), UINT(i.width) * 4, 0);
        dev->CreateShaderResourceView(t.Get(), &d, &v);
        if (v) cx->GenerateMips(v.Get());
        return v;
    }
    bool geometry() {
        const D3D11_BUFFER_DESC d = {UINT(car.vertices.size() * sizeof(CarVertex)), D3D11_USAGE_DEFAULT, D3D11_BIND_VERTEX_BUFFER | D3D11_BIND_SHADER_RESOURCE, 0, D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS, 0};
        const D3D11_SUBRESOURCE_DATA s = {car.vertices.data(), 0, 0};
        if (FAILED(dev->CreateBuffer(&d, &s, &vertices))) return fail("the car doesn't fit");
        const D3D11_BUFFER_DESC id = {UINT(car.indices.size() * 4), D3D11_USAGE_IMMUTABLE, D3D11_BIND_INDEX_BUFFER, 0, 0, 0};
        const D3D11_SUBRESOURCE_DATA is = {car.indices.data(), 0, 0};
        if (FAILED(dev->CreateBuffer(&id, &is, &indices))) return fail("the car doesn't fit");
        std::vector<bool> colour(car.images.size(), false);
        for (const CarMaterial& m : car.materials) for (int i : {m.baseMap, m.emissiveMap}) if (i >= 0) colour[size_t(i)] = true;
        images.assign(car.images.size(), nullptr);
        for (size_t i = 0; i < images.size(); ++i) if (car.images[i].width) images[i] = upload(car.images[i], colour[i]), car.images[i].rgba = {}, car.images[i].blocks = {};
        order = car.parts;
        glows = false;  // a lamp that is off (a faint emissive) doesn't glow: kGlowFrom in shaders.hlsl
        for (const CarMaterial& m : car.materials) if (!m.hide && std::max({m.emissive[0], m.emissive[1], m.emissive[2]}) * o.light.exposure > 0.3f) glows = true;
        lamps = 0;  // underglow tubes and light bars are drawn as glowing lamps of their own
        for (const CarLightSource& l : car.lights) if (l.kind == 1 || l.kind == 2) ++lamps;
        if (lamps) glows = true;
        if (o.light.glint > 0 && o.light.sun > 0) glows = true;  // the sun's glints glow too, as in the game
        if (!glowTargets()) return false;
        auto rank = [&](const CarPart& p) { const CarMaterial& m = car.materials[size_t(p.material)]; return m.glass ? 2 : m.blend ? 1 : 0; };
        std::stable_sort(order.begin(), order.end(), [&](const CarPart& a, const CarPart& b) { return rank(a) < rank(b); });
        return true;
    }
    void bindGeometry(ID3D11InputLayout* layout) {
        const UINT stride = sizeof(CarVertex), zero = 0;
        cx->IASetInputLayout(layout); cx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        cx->IASetVertexBuffers(0, 1, vertices.GetAddressOf(), &stride, &zero); cx->IASetIndexBuffer(indices.Get(), DXGI_FORMAT_R32_UINT, 0);
    }
    bool bake() {  // what every vertex and the floor see of the studio: a depth map from each direction, added up
        const UINT count = UINT(car.vertices.size());
        const float hx = car.hi[0], hz = car.hi[2], top = car.hi[1], radius = 0.5f * std::sqrt(4 * hx * hx + 4 * hz * hz + top * top) + 0.05f;
        floorRect[0] = floorRect[1] = 0; floorRect[2] = hx + (o.floorOnly ? 6.f : 1.3f); floorRect[3] = hz + (o.floorOnly ? 6.f : 1.3f);
        ComPtr<ID3D11Buffer> sums;
        ComPtr<ID3D11UnorderedAccessView> sumsUAV, floorUAV;
        ComPtr<ID3D11ShaderResourceView> vertexSRV, depthSRV;
        ComPtr<ID3D11DepthStencilView> depthDSV;
        const D3D11_BUFFER_DESC d = {count * 64, D3D11_USAGE_DEFAULT, D3D11_BIND_UNORDERED_ACCESS | D3D11_BIND_SHADER_RESOURCE, 0, D3D11_RESOURCE_MISC_BUFFER_STRUCTURED, 64};
        dev->CreateBuffer(&d, nullptr, &sums);
        auto depth = texture(kDepthMap, kDepthMap, DXGI_FORMAT_R32_TYPELESS, D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE);
        auto floor = texture(kFloorMap, kFloorMap, DXGI_FORMAT_R32_FLOAT, D3D11_BIND_UNORDERED_ACCESS | D3D11_BIND_SHADER_RESOURCE);
        if (!sums || !depth || !floor) return fail("not enough video memory");
        D3D11_SHADER_RESOURCE_VIEW_DESC sv = {};
        sv.Format = DXGI_FORMAT_R32_TYPELESS; sv.ViewDimension = D3D11_SRV_DIMENSION_BUFFEREX; sv.BufferEx = {0, count * 10, D3D11_BUFFEREX_SRV_FLAG_RAW};
        dev->CreateShaderResourceView(vertices.Get(), &sv, &vertexSRV);
        sv = {};
        sv.Format = DXGI_FORMAT_R32_FLOAT; sv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D; sv.Texture2D.MipLevels = 1;
        dev->CreateShaderResourceView(depth.Get(), &sv, &depthSRV);
        D3D11_DEPTH_STENCIL_VIEW_DESC dv = {};
        dv.Format = DXGI_FORMAT_D32_FLOAT; dv.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
        dev->CreateDepthStencilView(depth.Get(), &dv, &depthDSV);
        dev->CreateUnorderedAccessView(sums.Get(), nullptr, &sumsUAV); dev->CreateUnorderedAccessView(floor.Get(), nullptr, &floorUAV);
        ComPtr<ID3D11ShaderResourceView> sumsSRV;
        dev->CreateShaderResourceView(sums.Get(), nullptr, &sumsSRV); dev->CreateShaderResourceView(floor.Get(), nullptr, &floorMap);
        if (!vertexSRV || !depthSRV || !depthDSV || !sumsUAV || !floorUAV || !sumsSRV || !floorMap) return fail("no shadowing");
        const float zero[4] = {}; const UINT zeroU[4] = {};
        cx->ClearUnorderedAccessViewFloat(floorUAV.Get(), zero); cx->ClearUnorderedAccessViewUint(sumsUAV.Get(), zeroU);
        floorOpen = 0;
        for (int i = 0; i < kDirections; ++i) {
            const float y = 1 - (float(i) + 0.5f) * 2 / kDirections, r = std::sqrt(1 - y * y), a = float(i) * 2.39996323f;
            const float dir[3] = {r * std::cos(a), y, r * std::sin(a)};
            // a camera looking down -dir at the car's middle, everything within `radius`
            Bake b = {};
            b.viewProj = lookFrom(dir, radius, top);
            std::copy(dir, dir + 3, b.dir); b.count = count; b.box[2] = hx; b.box[3] = hz;
            fill(bakeCB, b);
            const D3D11_VIEWPORT vp = viewport(kDepthMap, kDepthMap);
            cx->OMSetRenderTargets(0, nullptr, depthDSV.Get()); cx->ClearDepthStencilView(depthDSV.Get(), D3D11_CLEAR_DEPTH, 1, 0);
            cx->OMSetDepthStencilState(depthOn.Get(), 0); cx->RSSetViewports(1, &vp); cx->RSSetState(solid.Get());
            bindGeometry(depthLayout.Get());
            cx->VSSetShader(depthVS.Get(), nullptr, 0); cx->VSSetConstantBuffers(3, 1, bakeCB.GetAddressOf()); cx->PSSetShader(nullptr, nullptr, 0);
            for (const CarPart& p : order) if (!car.materials[size_t(p.material)].blend) cx->DrawIndexed(p.indexCount, p.firstIndex, 0);
            cx->OMSetRenderTargets(0, nullptr, nullptr);
            ID3D11ShaderResourceView *in[] = {vertexSRV.Get(), depthSRV.Get()}, *noIn[2] = {};
            ID3D11UnorderedAccessView *out[] = {sumsUAV.Get(), floorUAV.Get()}, *noOut[2] = {};
            cx->CSSetConstantBuffers(3, 1, bakeCB.GetAddressOf()); cx->CSSetSamplers(2, 1, compare.GetAddressOf());
            cx->CSSetShaderResources(0, 2, in); cx->CSSetUnorderedAccessViews(0, 2, out, nullptr);
            cx->CSSetShader(seenCS.Get(), nullptr, 0); cx->Dispatch(std::min(1024u, (count + 63) / 64), (count + 65535) / 65536, 1);
            if (y > 0) {
                floorOpen += y;
                std::copy(floorRect, floorRect + 4, b.box); fill(bakeCB, b);
                cx->CSSetShader(floorCS.Get(), nullptr, 0); cx->Dispatch((kFloorMap + 7) / 8, (kFloorMap + 7) / 8, 1);
            }
            cx->CSSetShaderResources(0, 2, noIn); cx->CSSetUnorderedAccessViews(0, 2, noOut, nullptr);
            if (i % std::max(1, o.bakeBite) == std::max(1, o.bakeBite) - 1) breathe();
        }
        // to half floats for drawing; the sums go
        ComPtr<ID3D11Buffer> half; ComPtr<ID3D11UnorderedAccessView> halfUAV;
        const D3D11_BUFFER_DESC hd = {count * 32, D3D11_USAGE_DEFAULT, D3D11_BIND_UNORDERED_ACCESS | D3D11_BIND_SHADER_RESOURCE, 0, D3D11_RESOURCE_MISC_BUFFER_STRUCTURED, 32};
        dev->CreateBuffer(&hd, nullptr, &half);
        if (!half) return fail("not enough video memory");
        dev->CreateUnorderedAccessView(half.Get(), nullptr, &halfUAV); dev->CreateShaderResourceView(half.Get(), nullptr, seen.ReleaseAndGetAddressOf());
        if (!halfUAV || !seen) return fail("no shadowing");
        Bake b = {}; b.count = count; fill(bakeCB, b);
        ID3D11ShaderResourceView *noIn = nullptr; ID3D11UnorderedAccessView* noOut = nullptr;
        cx->CSSetConstantBuffers(3, 1, bakeCB.GetAddressOf()); cx->CSSetShaderResources(0, 1, sumsSRV.GetAddressOf()); cx->CSSetUnorderedAccessViews(0, 1, halfUAV.GetAddressOf(), nullptr);
        cx->CSSetShader(packCS.Get(), nullptr, 0); cx->Dispatch(std::min(1024u, (count + 63) / 64), (count + 65535) / 65536, 1);
        cx->CSSetShaderResources(0, 1, &noIn); cx->CSSetUnorderedAccessViews(0, 1, &noOut, nullptr);
        breathe();
        return true;
    }
    bool unbake() {  // the shadowing an earlier bake gave (CarRender::shadowing()), for this car: no bake
        std::vector<uint8_t> s; s.swap(savedShadow);
        const UINT count = UINT(car.vertices.size()); const size_t head = 32, need = head + size_t(count) * 32 + size_t(kFloorMap) * kFloorMap * 4;
        uint32_t u[3] = {}; if (s.size() != need) return false;
        memcpy(u, s.data(), 12); if (u[0] != 0x31444853 || u[1] != count || u[2] != kFloorMap) return false;  // "SHD1"
        memcpy(&floorOpen, s.data() + 12, 4); memcpy(floorRect, s.data() + 16, 16);
        const D3D11_BUFFER_DESC hd = {count * 32, D3D11_USAGE_DEFAULT, D3D11_BIND_UNORDERED_ACCESS | D3D11_BIND_SHADER_RESOURCE, 0, D3D11_RESOURCE_MISC_BUFFER_STRUCTURED, 32};
        const D3D11_SUBRESOURCE_DATA hv = {s.data() + head, 0, 0}, fv = {s.data() + head + size_t(count) * 32, kFloorMap * 4, 0};
        D3D11_TEXTURE2D_DESC td = {}; td.Width = td.Height = kFloorMap; td.MipLevels = td.ArraySize = 1; td.Format = DXGI_FORMAT_R32_FLOAT; td.SampleDesc.Count = 1; td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        ComPtr<ID3D11Buffer> half; ComPtr<ID3D11Texture2D> floor; dev->CreateBuffer(&hd, &hv, &half); dev->CreateTexture2D(&td, &fv, &floor);
        if (!half || !floor) return false;
        dev->CreateShaderResourceView(half.Get(), nullptr, seen.ReleaseAndGetAddressOf()); dev->CreateShaderResourceView(floor.Get(), nullptr, floorMap.ReleaseAndGetAddressOf());
        return seen && floorMap;
    }
    void breathe() {  // the work so far is done before more is asked for: small bites, so the game's frames fit in between
        cx->End(reached.Get()); cx->Flush();
        for (int i = 0; i < 200 && cx->GetData(reached.Get(), nullptr, 0, 0) == S_FALSE; ++i) carPause(0.5);
    }
    // The camera stands still and the car turns about its middle: found once so that it fits at every angle.
    void frameCar() {
        if (gameCamera()) {  // the game's camera, in the file's frame: our world is the file's, the car is moved back into it
            const float* v = o.view;
            view = {{v[0], v[4], v[8], 0, v[1], v[5], v[9], 0, v[2], v[6], v[10], 0, v[3], v[7], v[11], 1}};
            for (int k = 0; k < 3; ++k) eye[k] = -(v[k] * v[3] + v[4 + k] * v[7] + v[8 + k] * v[11]);
            const float n = 1.5f, z = 80, q = z / (n - z);  // the game's camera stands metres from the car
            proj = {{2 * o.focal / float(o.width), 0, 0, 0, 0, 2 * o.focal / float(o.height), 0, 0, 0, 0, q, -1, 0, 0, q * n, 0}};
            return;
        }
        constexpr int kRows = 48, kTurns = 180;
        const float pitch = kPitch * kPi / 180, sp = std::sin(pitch), cp = std::cos(pitch), f = 1 / std::tan(kLens * kPi / 360), aspect = float(o.width) / float(o.height);
        float reach[kRows], sine[kTurns], cosine[kTurns], x = 0, lo = 0, hi = 0;  // the widest point at each height, at any heading
        std::fill(reach, reach + kRows, 0.f);
        for (uint32_t i : car.indices) { const float* p = car.vertices[i].pos; float& r = reach[std::clamp(int(p[1] / car.hi[1] * kRows), 0, kRows - 1)]; r = std::max(r, std::hypot(p[0], p[2])); }
        for (int t = 0; t < kTurns; ++t) sine[t] = std::sin(float(t) * 2 * kPi / kTurns), cosine[t] = std::cos(float(t) * 2 * kPi / kTurns);
        auto measure = [&](float distance) {
            x = 0; lo = 1e9f; hi = -1e9f;
            for (int row = 0; row < kRows; ++row) for (int edge = 0; edge < 2; ++edge) for (int t = 0; t < kTurns; ++t) {
                const float y = float(row + edge) * car.hi[1] / kRows, z = reach[row] * sine[t], depth = distance - z * cp - y * sp, h = f * (y * cp - z * sp) / depth;
                x = std::max(x, f / aspect * reach[row] * cosine[t] / depth); lo = std::min(lo, h); hi = std::max(hi, h);
            }
        };
        float tooNear = car.hi[0] + car.hi[2], distance = 60;
        const float shift = 1 - 2 * o.floorAt;  // where the turntable's middle stands, in the picture's -1..1
        for (int i = 0; i < 22; ++i) { const float mid = 0.5f * (tooNear + distance); measure(mid); (x > kFillWidth || hi + shift > 0.92f || lo + shift < -0.97f ? tooNear : distance) = mid; }
        measure(distance);
        eye[0] = 0; eye[1] = distance * sp; eye[2] = distance * cp;
        view = {{1, 0, 0, 0, 0, cp, sp, 0, 0, -sp, cp, 0, 0, 0, -distance, 1}};
        const float n = std::max(0.5f, distance - 5), z = distance + 8, q = z / (n - z);
        proj = {{f / aspect, 0, 0, 0, 0, f, 0, 0, 0, -shift, q, -1, 0, 0, q * n, 0}};
    }

    // ---- each picture --------------------------------------------------------------------------------------------------------------
    void sunShadow(const Mat& sunMap) {  // the car seen from the sun, once a picture
        Bake b = {}; b.viewProj = sunMap; fill(bakeCB, b);
        const D3D11_VIEWPORT vp = viewport(kDepthMap, kDepthMap);
        cx->OMSetRenderTargets(0, nullptr, sunDSV.Get()); cx->ClearDepthStencilView(sunDSV.Get(), D3D11_CLEAR_DEPTH, 1, 0);
        cx->OMSetDepthStencilState(depthOn.Get(), 0); cx->RSSetViewports(1, &vp); cx->RSSetState(solid.Get());
        bindGeometry(depthLayout.Get());
        cx->VSSetShader(depthVS.Get(), nullptr, 0); cx->VSSetConstantBuffers(3, 1, bakeCB.GetAddressOf()); cx->PSSetShader(nullptr, nullptr, 0);
        for (const CarPart& p : order) if (!car.materials[size_t(p.material)].blend) cx->DrawIndexed(p.indexCount, p.firstIndex, 0);
        cx->OMSetRenderTargets(0, nullptr, nullptr);
    }
    void drawPart(const CarPart& p) {
        const CarMaterial& m = car.materials[size_t(p.material)];
        const int maps[] = {m.baseMap, m.normalMap, m.metalRoughMap, m.emissiveMap};
        Material c = {};
        std::copy(m.base, m.base + 4, c.base); std::copy(m.emissive, m.emissive + 3, c.emissive); std::copy(m.uvTransform, m.uvTransform + 4, c.uvTransform); std::copy(m.uvTransformMR, m.uvTransformMR + 4, c.uvMR); std::copy(m.uvTransformN, m.uvTransformN + 4, c.uvN); std::copy(m.flipTint, m.flipTint + 3, c.flip); c.flip[3] = m.flipPower;
        for (int r = 0; r < m.flipRampRows; ++r) for (int k = 0; k < m.flipRampCount; ++k) std::copy(m.flipRamp[r][k], m.flipRamp[r][k] + 3, c.ramp[r * 8 + k]);
        std::copy(m.flipRampPhase, m.flipRampPhase + 4, c.rampPhase);
        c.rampInfo[0] = float(m.flipRampCount); c.rampInfo[1] = m.flipStrength; c.rampInfo[2] = m.flipMaskFromMetalRough ? 1.f : 0.f;
        c.rampInfo[3] = float(m.flipRampRows);
        std::copy(m.printColour, m.printColour + 3, c.mask); c.mask[3] = m.print ? 1.f : 0.f; c.mask2[0] = m.printMetallic; c.mask2[1] = m.printRoughness; c.mask2[2] = m.printCoat;
        c.metallic = m.metallic; c.roughness = m.roughness; c.coat = m.clearcoat; c.coatRoughness = m.clearcoatRoughness;
        c.flake = m.flake; c.normalScale = m.normalScale; c.alphaCut = m.alphaCut; c.occlusion = m.occlusion;
        c.maps = uint32_t(m.uvSets) << 4 | (m.glass ? 256u : 0u);
        ID3D11ShaderResourceView* v[4] = {};
        for (int i = 0; i < 4; ++i) if (maps[i] >= 0 && images[size_t(maps[i])]) v[i] = images[size_t(maps[i])].Get(), c.maps |= 1u << i;
        fill(materialCB, c);
        cx->PSSetShaderResources(0, 4, v);
        cx->OMSetDepthStencilState(m.blend ? depthRead.Get() : depthOn.Get(), 0);
        cx->RSSetState(m.blend && !m.glass ? decal.Get() : solid.Get());
        cx->DrawIndexed(p.indexCount, p.firstIndex, 0);
    }
    void drawLamps() {  // the tubes and bars themselves: quads that face the camera, hidden by the car where it is in front
        cx->OMSetDepthStencilState(depthRead.Get(), 0); cx->RSSetState(solid.Get());
        cx->IASetInputLayout(nullptr); cx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
        cx->VSSetShader(lampVS.Get(), nullptr, 0); cx->PSSetShader(lampPS.Get(), nullptr, 0);
        cx->DrawInstanced(4, UINT(car.lights.size()), 0, 0);
        bindGeometry(carLayout.Get());
        cx->VSSetShader(carVS.Get(), nullptr, 0); cx->PSSetShader(carPS.Get(), nullptr, 0);
    }
    bool draw(float turn, uint32_t* out) {
        static const float kShift[][2] = {{0, 0}, {-0.25f, -0.25f}, {0.25f, 0.25f}, {-0.125f, -0.375f}, {0.375f, -0.125f}, {-0.375f, 0.125f}, {0.125f, 0.375f}};  // in pixels: for 1, 2 and 4 passes
        const int passes = o.passes >= 4 ? 4 : o.passes >= 2 ? 2 : 1;
        const UINT w = UINT(o.width), h = UINT(o.height);
        const D3D11_VIEWPORT vp = viewport(w, h);
        const float none[4] = {}, part = 1.f / float(passes), share[4] = {part, part, part, part};
        Frame f = {};
        f.model = gameCamera() ? Mat{{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -car.move[0], -car.move[1], -car.move[2], 1}} : turned(car.heading * kPi / 180 + turn * 2 * kPi);
        f.shadow = 0.88f; f.floorOpen = floorOpen; f.reflect = o.light.reflections; f.measure = o.measure ? 1.f : 0.f; f.glint = o.light.sun > 0 ? o.light.glint : 0.f;
        std::copy(o.light.sunColour, o.light.sunColour + 3, f.sunColour);
        // the sun in the car's own frame (the turn undone), and its shadow map
        float sunLocal[3], sunNow[3] = {sunWorld[0], sunWorld[1], sunWorld[2]};
        f.envRot = Mat{{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}};
        if (!gameCamera() && o.lightTurnsWithCar) {  // the sun and the surroundings stay with the car, as if the camera walked round it
            const Mat start = turned(car.heading * kPi / 180), now = f.model;
            float local[3];
            for (int k = 0; k < 3; ++k) local[k] = start.m[k * 4 + 0] * sunWorld[0] + start.m[k * 4 + 1] * sunWorld[1] + start.m[k * 4 + 2] * sunWorld[2];
            for (int k = 0; k < 3; ++k) sunNow[k] = now.m[0 * 4 + k] * local[0] + now.m[1 * 4 + k] * local[1] + now.m[2 * 4 + k] * local[2];
            Mat back = {}; for (int c = 0; c < 4; ++c) for (int r = 0; r < 4; ++r) back.m[c * 4 + r] = now.m[r * 4 + c];  // the turn undone (a rotation)
            f.envRot = start * back;
        }
        for (int k = 0; k < 3; ++k) sunLocal[k] = f.model.m[k * 4 + 0] * sunNow[0] + f.model.m[k * 4 + 1] * sunNow[1] + f.model.m[k * 4 + 2] * sunNow[2];
        const float radius = 0.5f * std::sqrt(4 * car.hi[0] * car.hi[0] + 4 * car.hi[2] * car.hi[2] + car.hi[1] * car.hi[1]) + 0.05f;
        f.sunMap = lookFrom(sunLocal, radius, car.hi[1]);
        std::copy(sunNow, sunNow + 3, f.sun); f.sun[3] = o.light.sun;
        f.look[0] = o.light.exposure; f.look[1] = o.light.floorShadow; f.look[2] = gameCamera() ? 0 : o.light.rim;
        f.look[3] = float(car.lights.size());
        for (size_t k = 0; k < car.lights.size(); ++k) {
            const CarLightSource& l = car.lights[k];
            for (int c = 0; c < 3; ++c) f.lightAt[k][c] = l.pos[c], f.lightColour[k][c] = l.colour[c], f.lightDir[k][c] = l.dir[c];
            f.lightAt[k][3] = l.radius; f.lightColour[k][3] = l.cone;
            for (int c = 0; c < 3; ++c) f.lightAxis[k][c] = l.axis[c];
            f.lightAxis[k][3] = float(l.kind);
        }
        sunShadow(f.sunMap);
        std::copy(eye, eye + 3, f.eye); std::copy(floorRect, floorRect + 4, f.floorRect);
        cx->Begin(clock.Get()); cx->End(begun.Get());
        cx->ClearRenderTargetView(sumRTV.Get(), none);
        for (int pass = 0; pass < passes; ++pass) {
            const float* shift = kShift[passes - 1 + pass];
            Mat shifted = proj; shifted.m[8] -= shift[0] * 2 / float(w); shifted.m[9] -= shift[1] * 2 / float(h);
            f.viewProj = shifted * view;
            fill(frameCB, f);
            cx->ClearRenderTargetView(sampleRTV.Get(), none); cx->ClearDepthStencilView(sampleDSV.Get(), D3D11_CLEAR_DEPTH, 1, 0);
            ID3D11RenderTargetView* to[] = {sampleRTV.Get(), shareRTV.Get()};
            const bool glowPass = glows && pass == passes - 1;  // the glow is soft: one pass's samples are plenty
            if (glowPass) cx->ClearRenderTargetView(shareRTV.Get(), none);
            cx->OMSetRenderTargets(glowPass ? 2 : 1, to, sampleDSV.Get()); cx->OMSetBlendState(over.Get(), nullptr, ~0u);
            cx->RSSetViewports(1, &vp); cx->RSSetState(solid.Get());
            ID3D11Buffer* cb[] = {frameCB.Get(), materialCB.Get()};
            cx->VSSetConstantBuffers(0, 2, cb); cx->PSSetConstantBuffers(0, 2, cb);
            ID3D11SamplerState* smp[] = {wrap.Get(), clamp.Get()};
            cx->PSSetSamplers(0, 2, smp);
            ID3D11ShaderResourceView* room[] = {specular.Get(), irradiance.Get(), floorMap.Get(), nullptr, sunSRV.Get(), metalSpecular.Get()};
            cx->PSSetShaderResources(4, 6, room); cx->VSSetShaderResources(7, 1, seen.GetAddressOf()); cx->PSSetSamplers(2, 1, compare.GetAddressOf());

            cx->OMSetDepthStencilState(depthOff.Get(), 0);
            cx->IASetInputLayout(nullptr); cx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
            if (!gameCamera() || o.floorOnly) {  // over the game's own picture its own ground and shadow are there already
                cx->VSSetShader(floorVS.Get(), nullptr, 0); cx->PSSetShader(floorPS.Get(), nullptr, 0);
                cx->Draw(4, 0);
            }

            bindGeometry(carLayout.Get());
            cx->VSSetShader(carVS.Get(), nullptr, 0); cx->PSSetShader(carPS.Get(), nullptr, 0);
            bool lampsDrawn = o.floorOnly;
            for (const CarPart& p : order) {
                if (o.floorOnly) break;
                if (lamps && !lampsDrawn && car.materials[size_t(p.material)].glass) drawLamps(), lampsDrawn = true;  // behind the glass, over the rest
                drawPart(p);
            }
            if (lamps && !lampsDrawn) drawLamps();
            unbind();
            cx->OMSetBlendState(add.Get(), share, ~0u);
            fullScreen(resolvePS.Get(), sumRTV.Get(), w, h, sampleSRV.Get(), 0);
        }
        cx->OMSetBlendState(nullptr, nullptr, ~0u);
        if (glows) {  // half size: near glow; quarter: wide
            const UINT hw = std::max(1u, w / 2), hh = std::max(1u, h / 2), qw = std::max(1u, w / 4), qh = std::max(1u, h / 4);
            cx->PSSetShaderResources(1, 1, shareSRV.GetAddressOf());
            fullScreen(glowPS.Get(), glowRTV[0].Get(), hw, hh, sampleSRV.Get(), 0);
            cx->PSSetConstantBuffers(4, 1, blurCB.GetAddressOf());
            const float scale = float(h) / 720;  // the same glow at any size of the picture
            auto blur = [&](int from, int to, UINT tw, UINT th, float dx, float dy) {
                Blur b = {{dx * scale / float(tw), dy * scale / float(th)}, {}}; fill(blurCB, b);
                fullScreen(blurPS.Get(), glowRTV[to].Get(), tw, th, glowSRV[from].Get(), 0);
            };
            blur(0, 1, hw, hh, 1, 0); blur(1, 0, hw, hh, 0, 1);
            blur(0, 3, qw, qh, 2, 0); blur(3, 2, qw, qh, 0, 2); blur(2, 3, qw, qh, 4, 0); blur(3, 2, qw, qh, 0, 4);
        }
        ID3D11ShaderResourceView* glowIn[] = {glows ? glowSRV[0].Get() : nullptr, glows ? glowSRV[2].Get() : nullptr};
        cx->PSSetShaderResources(1, 2, glowIn);
        fullScreen(outputPS.Get(), outRTV.Get(), w, h, sumSRV.Get(), 0);
        cx->CopyResource(readback.Get(), outTex.Get());
        cx->End(ended.Get()); cx->End(clock.Get());
        D3D11_MAPPED_SUBRESOURCE px;
        if (FAILED(cx->Map(readback.Get(), 0, D3D11_MAP_READ, 0, &px))) return fail("the graphics card was reset");
        for (UINT y = 0; y < h; ++y) memcpy(out + size_t(y) * w, static_cast<const uint8_t*>(px.pData) + size_t(y) * px.RowPitch, size_t(w) * 4);
        cx->Unmap(readback.Get(), 0);
        D3D11_QUERY_DATA_TIMESTAMP_DISJOINT rate; UINT64 t0, t1;
        while (cx->GetData(clock.Get(), &rate, sizeof rate, 0) == S_FALSE) Sleep(0);
        if (cx->GetData(begun.Get(), &t0, sizeof t0, 0) == S_OK && cx->GetData(ended.Get(), &t1, sizeof t1, 0) == S_OK && !rate.Disjoint) gpuMs = float(double(t1 - t0) * 1000 / double(rate.Frequency));
        return true;
    }
};

void carPause(double ms) {
    thread_local const HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, 0x2 /* CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, Windows 10 1803 */, TIMER_ALL_ACCESS);
    LARGE_INTEGER due; due.QuadPart = -LONGLONG(ms * 10000);
    if (timer && due.QuadPart < 0 && SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE)) WaitForSingleObject(timer, 1000);
    else Sleep(DWORD(std::max(0.0, ms)));
}

CarRender::CarRender() : m(new Impl) {}
CarRender::~CarRender() = default;
void CarRender::setPasses(int passes) { m->o.passes = passes; }
void CarRender::rest() {
    m->sunDSV.Reset(); m->sunSRV.Reset();
    m->shareRTV.Reset(); m->shareSRV.Reset(); for (int k = 0; k < 4; ++k) m->glowRTV[k].Reset(), m->glowSRV[k].Reset();
    m->sampleSRV.Reset(); m->sumSRV.Reset(); m->sampleRTV.Reset(); m->sumRTV.Reset(); m->outRTV.Reset(); m->sampleDSV.Reset(); m->outTex.Reset(); m->readback.Reset();
    m->drop();
}
bool CarRender::resize(int width, int height) { m->o.width = width; m->o.height = height; return m->targets(); }
float CarRender::gpuMs() const { return m->gpuMs; }
float CarRender::videoMb() const { DXGI_QUERY_VIDEO_MEMORY_INFO v = {}; return m->card && SUCCEEDED(m->card->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &v)) ? float(double(v.CurrentUsage) / 1048576) : 0; }
const std::string& CarRender::error() const { return m->error; }
const std::string& CarRender::info() const { return m->info; }
bool CarRender::start(const CarRenderOptions& options) {
    m.reset(new Impl); m->o = options;
    return m->device() && m->pipeline() && m->targets() && m->studio();
}
bool CarRender::load(const std::string& glb, const std::string& materials) {
    const double t0 = now();
    if (!loadCarModel(glb, materials, m->car, m->error)) return false;
    capTextures(m->car);  // a loader of another format (nocat's .ncar) may not have
    const double t1 = now();
    m->drop();
    if (!m->geometry()) return false;
    m->frameCar();
    if (!m->unbake() && !m->bake()) return false;
    char s[200];
    snprintf(s, sizeof s, "%zu triangles, %zu vertices, %zu parts; read %.0f ms, upload and shadowing %.0f ms", m->car.indices.size() / 3, m->car.vertices.size(), m->order.size(), t1 - t0, now() - t1);
    m->info = s;
    m->car.vertices = {}; m->car.indices = {};  // the graphics card has them
    m->cx->Flush();  // what the shadowing used goes back now, not later
    ComPtr<IDXGIDevice3> dx;
    if (SUCCEEDED(m->dev.As(&dx))) dx->Trim();
    return true;
}
bool CarRender::draw(float turn, uint32_t* out) { return m->draw(turn, out); }

void CarRender::useShadowing(std::vector<uint8_t> saved) { m->savedShadow = std::move(saved); }
bool CarRender::shadowing(std::vector<uint8_t>* out) {  // the loaded car's baked shadowing as bytes, for useShadowing() another time
    Impl& i = *m; out->clear(); if (!i.seen || !i.floorMap) return false;
    ComPtr<ID3D11Resource> hr, fr; i.seen->GetResource(&hr); i.floorMap->GetResource(&fr);
    ComPtr<ID3D11Buffer> hb; ComPtr<ID3D11Texture2D> ft; if (FAILED(hr.As(&hb)) || FAILED(fr.As(&ft))) return false;
    D3D11_BUFFER_DESC bd; hb->GetDesc(&bd); const UINT count = bd.ByteWidth / 32;
    bd.Usage = D3D11_USAGE_STAGING; bd.BindFlags = 0; bd.CPUAccessFlags = D3D11_CPU_ACCESS_READ; bd.MiscFlags = 0; bd.StructureByteStride = 0;
    D3D11_TEXTURE2D_DESC td; ft->GetDesc(&td); td.Usage = D3D11_USAGE_STAGING; td.BindFlags = 0; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ; td.MiscFlags = 0;
    ComPtr<ID3D11Buffer> sb; ComPtr<ID3D11Texture2D> st; i.dev->CreateBuffer(&bd, nullptr, &sb); i.dev->CreateTexture2D(&td, nullptr, &st);
    if (!sb || !st || td.Format != DXGI_FORMAT_R32_FLOAT) return false;
    i.cx->CopyResource(sb.Get(), hb.Get()); i.cx->CopyResource(st.Get(), ft.Get());
    const size_t head = 32, floorAt = head + size_t(count) * 32; out->assign(floorAt + size_t(td.Width) * td.Height * 4, 0);
    const uint32_t u[3] = {0x31444853, count, td.Width}; memcpy(out->data(), u, 12); memcpy(out->data() + 12, &i.floorOpen, 4); memcpy(out->data() + 16, i.floorRect, 16);
    D3D11_MAPPED_SUBRESOURCE mp;
    if (FAILED(i.cx->Map(sb.Get(), 0, D3D11_MAP_READ, 0, &mp))) { out->clear(); return false; }
    memcpy(out->data() + head, mp.pData, size_t(count) * 32); i.cx->Unmap(sb.Get(), 0);
    if (FAILED(i.cx->Map(st.Get(), 0, D3D11_MAP_READ, 0, &mp))) { out->clear(); return false; }
    for (UINT y = 0; y < td.Height; ++y) memcpy(out->data() + floorAt + size_t(y) * td.Width * 4, static_cast<const uint8_t*>(mp.pData) + size_t(y) * mp.RowPitch, size_t(td.Width) * 4);
    i.cx->Unmap(st.Get(), 0); return true;
}
