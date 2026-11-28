// Scene 03: Interactive Snow (Docs/ARCHITECTURE.md §2, roadmap M5).
//
// GPU deformation heightmap (render target, ping-pong):
//   - one channel c = compression in [0, 1] (0 = fresh snow, 1 = pressed to the ground);
//     surface height = SnowDepth * (1 - c). It covers the whole field (FieldSize x FieldSize metres).
//   - format: R16_FLOAT if renderable, else RGBA16_FLOAT, else RGBA8_UNORM (only .r used).
//     16-bit float: ~2^-11 relative precision (sub-mm here), 8-bit: 1/255 of the depth (~1.4 mm).
//   - every frame one full-screen-triangle pass reads the previous texture with Load() and writes the
//     other one: recovery (c -= Recovery Speed * dt) then stamp (the sphere's footprint swept along
//     the segment it moved this frame). Recovery is accumulated on the CPU and applied in quanta that
//     are exact in the target format (1/512 for half floats, 1/255 for UNORM8), so slow recovery
//     doesn't vanish in rounding. No compute, no UAVs, no readback. Reset = clear both to 0.
// Snow surface: (N+1)^2 grid from SV_VertexID, displaced in the VS (SampleLevel), normals from
// heightmap finite differences in the PS, compressed snow darker/bluer, sparkle, ball contact shadow.
// Interaction object: a sphere. Interact mode: drag on the snow to move it (ray vs. snow-top plane);
// with Wander on it follows a Lissajous path when not dragged. It only presses (stamps) while dragged
// or wandering; otherwise it lifts off the snow, so with Wander off the snow stays untouched except
// along the pointer's path.
// Particles: CPU simulation (bounded vector, fixed-seed RNG → deterministic under --fixed-dt):
// gravity with air drag toward the wind velocity, per-particle flutter, lifetime with fade, respawn
// above the field, horizontal wrap. Uploaded each frame (MAP_WRITE_DISCARD, 16 B/flake) and drawn as
// instanced billboards in one draw call (alpha blend, depth test on, depth write off).
// Snow Density = fraction of Particle Count that is active (simulated + drawn).

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "Common/interface/RefCntAutoPtr.hpp"
#include "Graphics/GraphicsEngine/interface/DeviceContext.h"
#include "Graphics/GraphicsEngine/interface/RenderDevice.h"
#include "Graphics/GraphicsTools/interface/GraphicsUtilities.h"
#include "Graphics/GraphicsTools/interface/MapHelper.hpp"
#include "Graphics/GraphicsAccessories/interface/GraphicsAccessories.hpp"
#include "Camera/OrbitCamera.h"
#include "Render/Renderer.h"
#include "Scenes/Common/DemoSceneContext.h"
#include "Scenes/Common/IDemoScene.h"
#include "Scenes/SceneFactories.h"

using namespace Diligent;

namespace
{

constexpr float kFieldSize   = 24.0f; // metres, centred at the origin
constexpr float kFieldMin    = -kFieldSize * 0.5f;
constexpr float kSnowDepth   = 0.35f; // undisturbed snow top = kSnowDepth
constexpr float kBallRadius  = 0.45f;
constexpr float kVolumeTop   = 10.0f; // particles live in [kSnowDepth, kVolumeTop]
constexpr int   kMaxParticles = 100000;

// Must match Assets/Shaders/Snow/SnowCommon.fxh.
struct SnowConstants
{
    float4x4 ViewProj;
    float4   CameraPos;
    float4   CameraRight;
    float4   CameraUp;
    float4   LightDir;
    float4   Field;
    float4   Snow;
    float4   StampA;
    float4   StampB;
    float4   Ball;
    float4   FogColor;
};
static_assert(sizeof(SnowConstants) <= 16384, "cbuffer must fit WebGL's 16 KB minimum");

// Small deterministic RNG (PCG32).
class Pcg32
{
public:
    explicit Pcg32(uint64_t seed) { Seed(seed); }
    void Seed(uint64_t seed)
    {
        m_State = 0;
        Next();
        m_State += seed;
        Next();
    }
    uint32_t Next()
    {
        const uint64_t old = m_State;
        m_State            = old * 6364136223846793005ULL + 1442695040888963407ULL;
        const uint32_t xs  = static_cast<uint32_t>(((old >> 18u) ^ old) >> 27u);
        const uint32_t rot = static_cast<uint32_t>(old >> 59u);
        return (xs >> rot) | (xs << ((32u - rot) & 31u));
    }
    float Uniform() { return static_cast<float>(Next() >> 8) * (1.0f / 16777216.0f); } // [0, 1)
    float Range(float a, float b) { return a + (b - a) * Uniform(); }

private:
    uint64_t m_State = 0;
};

struct Flake
{
    float3 Pos;
    float3 Vel;
    float  Age   = 0;
    float  Life  = 1;
    float  Freq  = 1;
    float  Phase = 0;
    float  Amp   = 0;
    float  SizeF = 0;
};

class SnowScene final : public IDemoScene
{
public:
    SnowScene()
    {
        m_Params.Int("particles", "Particle Count", m_ParticleCount, 0, kMaxParticles, [this] { m_CountDirty = true; })
            .Float("density", "Snow Density (active fraction)", m_Density, 0.0f, 1.0f)
            .Vec2("wind_dir", "Wind Direction", m_WindDir, -1.0f, 1.0f)
            .Float("wind", "Wind Strength (m/s)", m_WindStrength, 0.0f, 10.0f)
            .Float("deform", "Deformation Strength", m_DeformStrength, 0.0f, 1.0f)
            .Float("recovery", "Recovery Speed (depth/s)", m_RecoverySpeed, 0.0f, 1.0f)
            .Float("particle_speed", "Particle Speed", m_ParticleSpeed, 0.0f, 3.0f)
            .Bool("wander", "Auto wander (when not dragging)", m_Wander, [this] { m_Teleport = true; })
            .Bool("sparkle", "Sparkle", m_Sparkle)
            .Action("reset", "Reset Snow", [this] { m_ResetRequested = true; });
    }

    bool Initialize(DemoSceneContext& ctx) override
    {
        m_Ctx = &ctx;
        Renderer&                   r    = *ctx.Renderer;
        const GraphicsCapabilities& caps = r.Caps();

        switch (ctx.Quality)
        {
            case QualityPreset::Low: m_HeightRes = 256, m_GridN = 128, m_ParticleCount = 2000; break;
            case QualityPreset::Medium: m_HeightRes = 512, m_GridN = 256, m_ParticleCount = 10000; break;
            case QualityPreset::High: m_HeightRes = 1024, m_GridN = 512, m_ParticleCount = 40000; break;
        }
        if (caps.MaxTexture2DSize > 0)
            m_HeightRes = std::min(m_HeightRes, caps.MaxTexture2DSize);

        if (caps.R16FRenderable)
            m_HeightFormat = TEX_FORMAT_R16_FLOAT, m_RecoveryQuantum = 1.0f / 512.0f;
        else if (caps.RGBA16FRenderable)
            m_HeightFormat = TEX_FORMAT_RGBA16_FLOAT, m_RecoveryQuantum = 1.0f / 512.0f;
        else
            m_HeightFormat = TEX_FORMAT_RGBA8_UNORM, m_RecoveryQuantum = 1.0f / 255.0f;

        if (!CreateHeightmaps() || !CreatePipelines() || !CreateMeshes())
            return false;

        LOG_INFO_MESSAGE("Snow: heightmap ", m_HeightRes, "x", m_HeightRes, " ",
                         GetTextureFormatAttribs(m_HeightFormat).Name, ", grid ", m_GridN, "x", m_GridN,
                         ", PSOs created: ", m_PsoCreations);
        ResetState();
        m_CountDirty = true; // particle pool + instance buffer are created in the first Update
        return true;
    }

    void OnEnter() override
    {
        OrbitCamera& cam = *m_Ctx->Camera;
        cam.SetTarget(float3{0, kSnowDepth, 0});
        cam.SetDistanceRange(2.0f, 40.0f);
        cam.SetDefaultOrientation(0.6f, 0.5f); // high enough to see the trails
        cam.SetDefaultDistance(14.0f);
        cam.Reset();
    }

    void Update(const FrameTime& t) override
    {
        const float dt = std::max(t.Delta, 0.0f);

        if (m_ResetRequested)
        {
            m_ResetRequested = false;
            ResetState();
            m_CountDirty = true;
            m_ReseedParticles = true;
        }
        if (m_CountDirty)
            ApplyParticleCount();

        UpdateBall(dt);
        UpdateRecovery(dt);
        UpdateParticles(dt);
    }

    void Render(FrameStats& stats) override
    {
        IDeviceContext* ctx = m_Ctx->Context;
        UpdateConstants();

        // ---- 1. Heightmap pass (before any back-buffer draw) ---------------
        if (m_NeedClear)
        {
            const float zero[4] = {0, 0, 0, 0};
            for (auto& rtv : m_HeightRTV)
            {
                ITextureView* p = rtv;
                ctx->SetRenderTargets(1, &p, nullptr, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
                ctx->ClearRenderTarget(p, zero, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
            }
            m_NeedClear = false;
        }
        const int     src = m_Current, dst = 1 - m_Current;
        ITextureView* pRTV = m_HeightRTV[dst];
        ctx->SetRenderTargets(1, &pRTV, nullptr, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
        Viewport vp;
        vp.Width  = static_cast<float>(m_HeightRes);
        vp.Height = static_cast<float>(m_HeightRes);
        ctx->SetViewports(1, &vp, m_HeightRes, m_HeightRes);
        ctx->SetPipelineState(m_pSimPSO);
        ctx->CommitShaderResources(m_pSimSRB[src], RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
        ctx->Draw(DrawAttribs{3, DRAW_FLAG_VERIFY_ALL});
        m_Current = dst;
        stats.DrawCalls += 1;
        stats.Triangles += 1;
        stats.Instances += 1;

        // The renderer has no "rebind back buffer" call; BeginFrame rebinds (and re-clears,
        // harmless since nothing was drawn to the back buffer yet this frame).
        m_Ctx->Renderer->BeginFrame(ClearColor());

        // ---- 2. Snow surface -----------------------------------------------
        ctx->SetPipelineState(m_pSurfacePSO);
        ctx->CommitShaderResources(m_pSurfaceSRB[m_Current], RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
        ctx->SetIndexBuffer(m_pGridIB, 0, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
        ctx->DrawIndexed(DrawIndexedAttribs{m_GridIndexCount, VT_UINT32, DRAW_FLAG_VERIFY_ALL});
        stats.DrawCalls += 1;
        stats.Triangles += m_GridIndexCount / 3;
        stats.Instances += 1;

        // ---- 3. Interaction sphere -----------------------------------------
        {
            IBuffer* vbs[] = {m_pBallVB};
            ctx->SetVertexBuffers(0, 1, vbs, nullptr, RESOURCE_STATE_TRANSITION_MODE_TRANSITION, SET_VERTEX_BUFFERS_FLAG_RESET);
            ctx->SetIndexBuffer(m_pBallIB, 0, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
            ctx->SetPipelineState(m_pBallPSO);
            ctx->CommitShaderResources(m_pBallSRB, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
            ctx->DrawIndexed(DrawIndexedAttribs{m_BallIndexCount, VT_UINT32, DRAW_FLAG_VERIFY_ALL});
            stats.DrawCalls += 1;
            stats.Triangles += m_BallIndexCount / 3;
            stats.Instances += 1;
        }

        // ---- 4. Snowflakes (after opaque) ------------------------------------
        const uint32_t active = ActiveCount();
        if (active > 0 && m_pInstanceVB)
        {
            {
                MapHelper<float4> inst{ctx, m_pInstanceVB, MAP_WRITE, MAP_FLAG_DISCARD};
                for (uint32_t i = 0; i < active; ++i)
                {
                    const Flake& f     = m_Flakes[i];
                    const float  alpha = FlakeAlpha(f);
                    inst[i]            = float4{f.Pos.x, f.Pos.y, f.Pos.z, std::floor(alpha * 255.0f) + f.SizeF * 0.999f};
                }
            }
            IBuffer* vbs[] = {m_pInstanceVB};
            ctx->SetVertexBuffers(0, 1, vbs, nullptr, RESOURCE_STATE_TRANSITION_MODE_TRANSITION, SET_VERTEX_BUFFERS_FLAG_RESET);
            ctx->SetPipelineState(m_pFlakePSO);
            ctx->CommitShaderResources(m_pFlakeSRB, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
            DrawAttribs da{4, DRAW_FLAG_VERIFY_ALL};
            da.NumInstances = active;
            ctx->Draw(da);
            stats.DrawCalls += 1;
            stats.Triangles += 2ull * active;
            stats.Instances += active;
        }

        stats.AddCounter("Particles", active);
        stats.AddCounter("Heightmap px", static_cast<double>(m_HeightRes) * m_HeightRes);
        stats.AddCounter("Particle buffer cap", m_InstanceCapacity);
        stats.AddCounter("Instance buf creations", m_InstanceBufferCreations);
    }

    bool OnPointer(const PointerEvent& e) override
    {
        float2 hit;
        const bool hasHit = HitSnow(e, hit);
        switch (e.Kind)
        {
            case PointerEvent::Type::Down:
                if (!hasHit)
                    return false;
                m_Dragging  = true;
                m_BallXZ    = hit;
                m_Teleport  = true;
                return true;
            case PointerEvent::Type::Move:
                if (!m_Dragging)
                    return false;
                if (hasHit)
                    m_BallXZ = hit;
                return true;
            case PointerEvent::Type::Up:
                if (!m_Dragging)
                    return false;
                m_Dragging = false;
                m_Teleport = true; // wander (if on) resumes on its own path
                return true;
        }
        return false;
    }

    ParameterList&   Parameters() override { return m_Params; }
    Diligent::float4 ClearColor() const override { return kSky; }

private:
    static constexpr float4 kSky{0.55f, 0.62f, 0.72f, 1.0f};

    // ---- Resources ------------------------------------------------------------

    bool CreateHeightmaps()
    {
        TextureDesc td;
        td.Name      = "Snow heightmap";
        td.Type      = RESOURCE_DIM_TEX_2D;
        td.Width     = m_HeightRes;
        td.Height    = m_HeightRes;
        td.Format    = m_HeightFormat;
        td.BindFlags = BIND_RENDER_TARGET | BIND_SHADER_RESOURCE;
        td.Usage     = USAGE_DEFAULT;
        td.ClearValue.Format = m_HeightFormat;
        for (int i = 0; i < 2; ++i)
        {
            m_Ctx->Device->CreateTexture(td, nullptr, &m_pHeight[i]);
            if (!m_pHeight[i])
                return false;
            m_HeightRTV[i] = m_pHeight[i]->GetDefaultView(TEXTURE_VIEW_RENDER_TARGET);
            m_HeightSRV[i] = m_pHeight[i]->GetDefaultView(TEXTURE_VIEW_SHADER_RESOURCE);
        }
        CreateUniformBuffer(m_Ctx->Device, sizeof(SnowConstants), "Snow constants", &m_pConstants);
        return m_pConstants != nullptr;
    }

    void BindConstants(IPipelineState* pso)
    {
        for (SHADER_TYPE s : {SHADER_TYPE_VERTEX, SHADER_TYPE_PIXEL})
            if (IShaderResourceVariable* v = pso->GetStaticVariableByName(s, "SnowConstants"))
                v->Set(m_pConstants);
    }

    RefCntAutoPtr<IPipelineState> MakePSO(GraphicsPipelineStateCreateInfo& ci)
    {
        RefCntAutoPtr<IPipelineState> pso;
        m_Ctx->Device->CreateGraphicsPipelineState(ci, &pso);
        if (pso)
        {
            ++m_PsoCreations;
            BindConstants(pso);
        }
        return pso;
    }

    bool CreatePipelines()
    {
        Renderer&            r  = *m_Ctx->Renderer;
        const SwapChainDesc& sc = r.SwapChainDescription();

        auto vsFull   = r.CreateShader("Snow fullscreen VS", "Snow/SnowFullscreen.vsh", SHADER_TYPE_VERTEX);
        auto psSim    = r.CreateShader("Snow sim PS", "Snow/SnowSim.psh", SHADER_TYPE_PIXEL);
        auto vsSurf   = r.CreateShader("Snow surface VS", "Snow/SnowSurface.vsh", SHADER_TYPE_VERTEX);
        auto psSurf   = r.CreateShader("Snow surface PS", "Snow/SnowSurface.psh", SHADER_TYPE_PIXEL);
        auto vsBall   = r.CreateShader("Snow ball VS", "Snow/SnowBall.vsh", SHADER_TYPE_VERTEX);
        auto psBall   = r.CreateShader("Snow ball PS", "Snow/SnowBall.psh", SHADER_TYPE_PIXEL);
        auto vsFlake  = r.CreateShader("Snow flake VS", "Snow/SnowFlake.vsh", SHADER_TYPE_VERTEX);
        auto psFlake  = r.CreateShader("Snow flake PS", "Snow/SnowFlake.psh", SHADER_TYPE_PIXEL);
        if (!vsFull || !psSim || !vsSurf || !psSurf || !vsBall || !psBall || !vsFlake || !psFlake)
            return false;

        // -- Heightmap update
        {
            GraphicsPipelineStateCreateInfo ci;
            ci.PSODesc.Name                                  = "Snow heightmap update PSO";
            ci.GraphicsPipeline.NumRenderTargets             = 1;
            ci.GraphicsPipeline.RTVFormats[0]                = m_HeightFormat;
            ci.GraphicsPipeline.DSVFormat                    = TEX_FORMAT_UNKNOWN;
            ci.GraphicsPipeline.PrimitiveTopology            = PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
            ci.GraphicsPipeline.RasterizerDesc.CullMode      = CULL_MODE_NONE;
            ci.GraphicsPipeline.DepthStencilDesc.DepthEnable = False;
            ci.pVS                                           = vsFull;
            ci.pPS                                           = psSim;
            ShaderResourceVariableDesc vars[]                = {{SHADER_TYPE_PIXEL, "g_Prev", SHADER_RESOURCE_VARIABLE_TYPE_MUTABLE}};
            ci.PSODesc.ResourceLayout.DefaultVariableType    = SHADER_RESOURCE_VARIABLE_TYPE_STATIC;
            ci.PSODesc.ResourceLayout.Variables              = vars;
            ci.PSODesc.ResourceLayout.NumVariables           = _countof(vars);
            m_pSimPSO                                        = MakePSO(ci);
            if (!m_pSimPSO)
                return false;
            for (int i = 0; i < 2; ++i)
            {
                m_pSimPSO->CreateShaderResourceBinding(&m_pSimSRB[i], true);
                m_pSimSRB[i]->GetVariableByName(SHADER_TYPE_PIXEL, "g_Prev")->Set(m_HeightSRV[i]);
            }
        }

        // -- Snow surface
        {
            GraphicsPipelineStateCreateInfo ci;
            ci.PSODesc.Name                             = "Snow surface PSO";
            ci.GraphicsPipeline.NumRenderTargets        = 1;
            ci.GraphicsPipeline.RTVFormats[0]           = sc.ColorBufferFormat;
            ci.GraphicsPipeline.DSVFormat               = sc.DepthBufferFormat;
            ci.GraphicsPipeline.PrimitiveTopology       = PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
            ci.GraphicsPipeline.RasterizerDesc.CullMode = CULL_MODE_NONE;
            ci.pVS                                      = vsSurf;
            ci.pPS                                      = psSurf;
            const SHADER_TYPE          stages           = SHADER_TYPE_VERTEX | SHADER_TYPE_PIXEL;
            ShaderResourceVariableDesc vars[]           = {{stages, "g_Height", SHADER_RESOURCE_VARIABLE_TYPE_MUTABLE}};
            SamplerDesc                linearClamp{FILTER_TYPE_LINEAR, FILTER_TYPE_LINEAR, FILTER_TYPE_LINEAR,
                                    TEXTURE_ADDRESS_CLAMP, TEXTURE_ADDRESS_CLAMP, TEXTURE_ADDRESS_CLAMP};
            ImmutableSamplerDesc       samplers[] = {{stages, "g_Height", linearClamp}};
            ci.PSODesc.ResourceLayout.DefaultVariableType  = SHADER_RESOURCE_VARIABLE_TYPE_STATIC;
            ci.PSODesc.ResourceLayout.Variables            = vars;
            ci.PSODesc.ResourceLayout.NumVariables         = _countof(vars);
            ci.PSODesc.ResourceLayout.ImmutableSamplers    = samplers;
            ci.PSODesc.ResourceLayout.NumImmutableSamplers = _countof(samplers);
            m_pSurfacePSO                                  = MakePSO(ci);
            if (!m_pSurfacePSO)
                return false;
            for (int i = 0; i < 2; ++i)
            {
                m_pSurfacePSO->CreateShaderResourceBinding(&m_pSurfaceSRB[i], true);
                m_pSurfaceSRB[i]->GetVariableByName(SHADER_TYPE_VERTEX, "g_Height")->Set(m_HeightSRV[i]);
            }
        }

        // -- Ball
        {
            GraphicsPipelineStateCreateInfo ci;
            ci.PSODesc.Name                             = "Snow ball PSO";
            ci.GraphicsPipeline.NumRenderTargets        = 1;
            ci.GraphicsPipeline.RTVFormats[0]           = sc.ColorBufferFormat;
            ci.GraphicsPipeline.DSVFormat               = sc.DepthBufferFormat;
            ci.GraphicsPipeline.PrimitiveTopology       = PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
            ci.GraphicsPipeline.RasterizerDesc.CullMode = CULL_MODE_NONE;
            LayoutElement layout[]                      = {LayoutElement{0, 0, 3, VT_FLOAT32, False}};
            ci.GraphicsPipeline.InputLayout             = {layout, _countof(layout)};
            ci.pVS                                      = vsBall;
            ci.pPS                                      = psBall;
            ci.PSODesc.ResourceLayout.DefaultVariableType = SHADER_RESOURCE_VARIABLE_TYPE_STATIC;
            m_pBallPSO                                  = MakePSO(ci);
            if (!m_pBallPSO)
                return false;
            m_pBallPSO->CreateShaderResourceBinding(&m_pBallSRB, true);
        }

        // -- Snowflakes
        {
            GraphicsPipelineStateCreateInfo ci;
            ci.PSODesc.Name                                   = "Snowflake PSO";
            ci.GraphicsPipeline.NumRenderTargets              = 1;
            ci.GraphicsPipeline.RTVFormats[0]                 = sc.ColorBufferFormat;
            ci.GraphicsPipeline.DSVFormat                     = sc.DepthBufferFormat;
            ci.GraphicsPipeline.PrimitiveTopology             = PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
            ci.GraphicsPipeline.RasterizerDesc.CullMode       = CULL_MODE_NONE;
            ci.GraphicsPipeline.DepthStencilDesc.DepthEnable  = True;
            ci.GraphicsPipeline.DepthStencilDesc.DepthWriteEnable = False;
            RenderTargetBlendDesc& b                          = ci.GraphicsPipeline.BlendDesc.RenderTargets[0];
            b.BlendEnable                                     = True;
            b.SrcBlend                                        = BLEND_FACTOR_SRC_ALPHA;
            b.DestBlend                                       = BLEND_FACTOR_INV_SRC_ALPHA;
            b.BlendOp                                         = BLEND_OPERATION_ADD;
            b.SrcBlendAlpha                                   = BLEND_FACTOR_ZERO; // keep destination alpha
            b.DestBlendAlpha                                  = BLEND_FACTOR_ONE;
            b.BlendOpAlpha                                    = BLEND_OPERATION_ADD;
            LayoutElement layout[] = {LayoutElement{0, 0, 4, VT_FLOAT32, False, INPUT_ELEMENT_FREQUENCY_PER_INSTANCE}};
            ci.GraphicsPipeline.InputLayout                   = {layout, _countof(layout)};
            ci.pVS                                            = vsFlake;
            ci.pPS                                            = psFlake;
            ci.PSODesc.ResourceLayout.DefaultVariableType     = SHADER_RESOURCE_VARIABLE_TYPE_STATIC;
            m_pFlakePSO                                       = MakePSO(ci);
            if (!m_pFlakePSO)
                return false;
            m_pFlakePSO->CreateShaderResourceBinding(&m_pFlakeSRB, true);
        }
        return m_pSimSRB[1] && m_pSurfaceSRB[1] && m_pBallSRB && m_pFlakeSRB;
    }

    bool CreateMeshes()
    {
        IRenderDevice* dev = m_Ctx->Device;

        // Grid: vertices come from SV_VertexID; only the index buffer is needed.
        {
            const uint32_t        n1 = m_GridN + 1;
            std::vector<uint32_t> idx;
            idx.reserve(size_t{6} * m_GridN * m_GridN);
            for (uint32_t z = 0; z < m_GridN; ++z)
                for (uint32_t x = 0; x < m_GridN; ++x)
                {
                    const uint32_t i0 = z * n1 + x, i1 = i0 + 1, i2 = i0 + n1, i3 = i2 + 1;
                    idx.insert(idx.end(), {i0, i2, i1, i1, i2, i3});
                }
            m_GridIndexCount = static_cast<uint32_t>(idx.size());
            BufferDesc bd;
            bd.Name      = "Snow grid IB";
            bd.Usage     = USAGE_IMMUTABLE;
            bd.BindFlags = BIND_INDEX_BUFFER;
            bd.Size      = idx.size() * sizeof(uint32_t);
            BufferData data{idx.data(), bd.Size};
            dev->CreateBuffer(bd, &data, &m_pGridIB);
        }

        // Unit UV sphere.
        {
            constexpr uint32_t   kLat = 16, kLon = 32;
            std::vector<float3>  verts;
            std::vector<uint32_t> idx;
            for (uint32_t i = 0; i <= kLat; ++i)
            {
                const float th = PI_F * i / kLat;
                for (uint32_t j = 0; j <= kLon; ++j)
                {
                    const float ph = 2.0f * PI_F * j / kLon;
                    verts.push_back(float3{std::sin(th) * std::cos(ph), std::cos(th), std::sin(th) * std::sin(ph)});
                }
            }
            for (uint32_t i = 0; i < kLat; ++i)
                for (uint32_t j = 0; j < kLon; ++j)
                {
                    const uint32_t a = i * (kLon + 1) + j, b = a + kLon + 1;
                    idx.insert(idx.end(), {a, b, a + 1, a + 1, b, b + 1});
                }
            m_BallIndexCount = static_cast<uint32_t>(idx.size());

            BufferDesc vb;
            vb.Name      = "Snow ball VB";
            vb.Usage     = USAGE_IMMUTABLE;
            vb.BindFlags = BIND_VERTEX_BUFFER;
            vb.Size      = verts.size() * sizeof(float3);
            BufferData vdata{verts.data(), vb.Size};
            dev->CreateBuffer(vb, &vdata, &m_pBallVB);

            BufferDesc ib;
            ib.Name      = "Snow ball IB";
            ib.Usage     = USAGE_IMMUTABLE;
            ib.BindFlags = BIND_INDEX_BUFFER;
            ib.Size      = idx.size() * sizeof(uint32_t);
            BufferData idata{idx.data(), ib.Size};
            dev->CreateBuffer(ib, &idata, &m_pBallIB);
        }
        return m_pGridIB && m_pBallVB && m_pBallIB;
    }

    // Grows the instance buffer only when the count exceeds its capacity (old one released).
    void ApplyParticleCount()
    {
        m_CountDirty     = false;
        const size_t n   = static_cast<size_t>(std::clamp(m_ParticleCount, 0, kMaxParticles));
        const size_t old = m_ReseedParticles ? 0 : m_Flakes.size();
        if (m_ReseedParticles)
        {
            m_Rng.Seed(kSeed);
            m_ReseedParticles = false;
        }
        m_Flakes.resize(n);
        for (size_t i = old; i < n; ++i)
            SpawnFlake(m_Flakes[i], true);
        m_PrevActive = std::min<uint32_t>(m_PrevActive, static_cast<uint32_t>(std::min(old, n)));

        if (n > m_InstanceCapacity)
        {
            // Grow by at least 1.5x (capped at the max) so dragging the slider up recreates the buffer
            // a handful of times, not every frame. Shrinking keeps the buffer: memory is bounded by
            // the largest count ever requested (<= kMaxParticles * 16 B = 1.6 MB).
            const size_t cap = m_InstanceCapacity == 0
                ? n
                : std::max(n, std::min<size_t>(kMaxParticles, size_t{m_InstanceCapacity} * 3 / 2));
            m_pInstanceVB.Release();
            BufferDesc bd;
            bd.Name           = "Snowflake instances";
            bd.Usage          = USAGE_DYNAMIC;
            bd.BindFlags      = BIND_VERTEX_BUFFER;
            bd.CPUAccessFlags = CPU_ACCESS_WRITE;
            bd.Size           = cap * sizeof(float4);
            m_Ctx->Device->CreateBuffer(bd, nullptr, &m_pInstanceVB);
            m_InstanceCapacity = m_pInstanceVB ? static_cast<uint32_t>(cap) : 0;
            ++m_InstanceBufferCreations;
            LOG_INFO_MESSAGE("Snow: instance buffer (re)created #", m_InstanceBufferCreations, ": count ", n,
                             ", capacity ", cap, " flakes, ", bd.Size, " bytes");
        }
        else if (n != old)
            LOG_INFO_MESSAGE("Snow: particle count ", n, " fits the instance buffer (capacity ", m_InstanceCapacity, "), kept");
    }

    // ---- Simulation -------------------------------------------------------------

    static constexpr uint64_t kSeed = 0x5EED5EEDull;

    void ResetState()
    {
        m_NeedClear       = true;
        m_RecoveryAccum   = 0;
        m_WanderTime      = 0;
        m_BallXZ          = float2{0, 0};
        m_PrevXZ          = m_BallXZ;
        m_Press           = 0;
        m_Dragging        = false;
        m_Teleport        = true;
        m_ReseedParticles = true;
    }

    uint32_t ActiveCount() const
    {
        const float a = std::round(static_cast<float>(m_Flakes.size()) * std::clamp(m_Density, 0.0f, 1.0f));
        return std::min(static_cast<uint32_t>(a), m_InstanceCapacity);
    }

    void SpawnFlake(Flake& f, bool anywhere)
    {
        f.Pos   = float3{m_Rng.Range(kFieldMin, -kFieldMin),
                       anywhere ? m_Rng.Range(kSnowDepth, kVolumeTop) : m_Rng.Range(kVolumeTop - 2.0f, kVolumeTop),
                       m_Rng.Range(kFieldMin, -kFieldMin)};
        f.Vel   = float3{0, -1.0f, 0};
        f.Life  = m_Rng.Range(6.0f, 14.0f);
        f.Age   = anywhere ? m_Rng.Range(0.0f, f.Life) : 0.0f;
        f.Freq  = m_Rng.Range(0.4f, 1.4f);
        f.Phase = m_Rng.Range(0.0f, 2.0f * PI_F);
        f.Amp   = m_Rng.Range(0.5f, 2.0f);
        f.SizeF = m_Rng.Uniform();
    }

    static float FlakeAlpha(const Flake& f)
    {
        const float fadeIn  = std::clamp(f.Age / 0.5f, 0.0f, 1.0f);
        const float fadeOut = std::clamp((f.Life - f.Age) / 1.0f, 0.0f, 1.0f);
        return std::min(fadeIn, fadeOut);
    }

    void UpdateParticles(float dt)
    {
        const uint32_t active = ActiveCount();
        for (uint32_t i = m_PrevActive; i < active; ++i) // newly activated by a density increase
            SpawnFlake(m_Flakes[i], true);
        m_PrevActive = active;

        const float sdt = std::min(dt * m_ParticleSpeed, 0.05f);
        if (sdt <= 0)
            return;

        float2      wd   = m_WindDir;
        const float wl   = length(wd);
        wd               = wl > 1e-3f ? wd / wl : float2{0, 0};
        const float3 wind{wd.x * m_WindStrength, 0, wd.y * m_WindStrength};
        constexpr float kGravity = 9.81f, kDrag = 8.0f; // terminal fall speed ~1.2 m/s

        for (uint32_t i = 0; i < active; ++i)
        {
            Flake& f = m_Flakes[i];
            f.Age += sdt;
            const float  w = 2.0f * PI_F * f.Freq * f.Age + f.Phase;
            const float3 flutter{std::sin(w) * f.Amp, 0, std::cos(w * 0.73f + 1.3f) * f.Amp};
            const float3 acc = float3{0, -kGravity, 0} + (wind - f.Vel) * kDrag + flutter;
            f.Vel += acc * sdt;
            f.Pos += f.Vel * sdt;

            if (f.Pos.x < kFieldMin) f.Pos.x += kFieldSize;
            if (f.Pos.x > -kFieldMin) f.Pos.x -= kFieldSize;
            if (f.Pos.z < kFieldMin) f.Pos.z += kFieldSize;
            if (f.Pos.z > -kFieldMin) f.Pos.z -= kFieldSize;

            if (f.Age >= f.Life || f.Pos.y < kSnowDepth)
                SpawnFlake(f, false);
        }
    }

    void UpdateBall(float dt)
    {
        const float margin = kBallRadius;
        if (!m_Dragging && m_Wander)
        {
            m_WanderTime += dt;
            const float t = m_WanderTime;
            m_BallXZ      = float2{7.0f * std::sin(0.21f * t), 6.0f * std::sin(0.33f * t + 0.7f)};
        }
        m_BallXZ.x = std::clamp(m_BallXZ.x, kFieldMin + margin, -kFieldMin - margin);
        m_BallXZ.y = std::clamp(m_BallXZ.y, kFieldMin + margin, -kFieldMin - margin);

        const bool  pressing = m_Dragging || m_Wander;
        const float k        = std::min(1.0f, dt * 15.0f);
        m_Press += ((pressing ? 1.0f : 0.0f) - m_Press) * k;

        if (m_Teleport || m_Press < 0.01f)
            m_PrevXZ = m_BallXZ;
        m_Teleport = false;

        m_StampA = m_PrevXZ;
        m_StampB = m_BallXZ;
        m_Stamp  = m_Press >= 0.01f;
        m_PrevXZ = m_BallXZ;
    }

    void UpdateRecovery(float dt)
    {
        m_RecoveryAccum += std::max(m_RecoverySpeed, 0.0f) * dt;
        m_RecoveryAmount = 0;
        if (m_RecoveryAccum >= m_RecoveryQuantum)
        {
            m_RecoveryAmount = std::floor(m_RecoveryAccum / m_RecoveryQuantum) * m_RecoveryQuantum;
            m_RecoveryAccum -= m_RecoveryAmount;
        }
    }

    bool HitSnow(const PointerEvent& e, float2& xz) const
    {
        if (e.RayDir.y > -1e-4f)
            return false;
        const float t = (kSnowDepth - e.RayOrigin.y) / e.RayDir.y;
        if (t <= 0)
            return false;
        const float3 p = e.RayOrigin + e.RayDir * t;
        if (p.x < kFieldMin || p.x > -kFieldMin || p.z < kFieldMin || p.z > -kFieldMin)
            return false;
        xz = float2{p.x, p.z};
        return true;
    }

    void UpdateConstants()
    {
        const OrbitCamera& cam = *m_Ctx->Camera;
        const float4x4&    v   = cam.View();
        const float        pressC = m_Press * m_DeformStrength;
        // Sphere centre: bottom at compression pressC.
        const float ballY = kSnowDepth * (1.0f - pressC) + kBallRadius;

        MapHelper<SnowConstants> c{m_Ctx->Context, m_pConstants, MAP_WRITE, MAP_FLAG_DISCARD};
        c->ViewProj    = (cam.View() * cam.Proj()).Transpose();
        c->CameraPos   = float4{cam.Position(), 0};
        c->CameraRight = float4{v._11, v._21, v._31, 0.035f};
        c->CameraUp    = float4{v._12, v._22, v._32, 0.9f};
        c->LightDir    = float4{normalize(float3{-0.55f, 0.5f, 0.45f}), m_Sparkle ? 1.0f : 0.0f};
        c->Field       = float4{kFieldMin, kFieldMin, kFieldSize, 1.0f / kFieldSize};
        c->Snow        = float4{kSnowDepth, 1.0f / m_HeightRes, kFieldSize / m_HeightRes, static_cast<float>(m_GridN)};
        c->StampA      = float4{m_StampA.x, m_StampA.y, kBallRadius, pressC};
        c->StampB      = float4{m_StampB.x, m_StampB.y, m_Stamp ? 1.0f : 0.0f, m_RecoveryAmount};
        c->Ball        = float4{m_BallXZ.x, ballY, m_BallXZ.y, kBallRadius};
        c->FogColor    = float4{kSky.r, kSky.g, kSky.b, 0.03f};
        m_RecoveryAmount = 0; // applied once, even if Render runs without a new Update
    }

    // ---- State ------------------------------------------------------------------

    DemoSceneContext* m_Ctx = nullptr;
    ParameterList     m_Params;

    // Parameters
    int    m_ParticleCount  = 10000;
    float  m_Density        = 1.0f;
    float2 m_WindDir        = float2{1.0f, 0.3f};
    float  m_WindStrength   = 1.5f;
    float  m_DeformStrength = 0.8f;
    float  m_RecoverySpeed  = 0.05f;
    float  m_ParticleSpeed  = 1.0f;
    bool   m_Wander         = true;
    bool   m_Sparkle        = true;

    // Flags set by OnChange, consumed in Update
    bool m_CountDirty      = false;
    bool m_ResetRequested  = false;
    bool m_ReseedParticles = true;
    bool m_NeedClear       = true;

    // Heightmap
    uint32_t                     m_HeightRes       = 512;
    uint32_t                     m_GridN           = 256;
    TEXTURE_FORMAT               m_HeightFormat    = TEX_FORMAT_R16_FLOAT;
    float                        m_RecoveryQuantum = 1.0f / 512.0f;
    float                        m_RecoveryAccum   = 0;
    float                        m_RecoveryAmount  = 0;
    RefCntAutoPtr<ITexture>      m_pHeight[2];
    ITextureView*                m_HeightRTV[2] = {};
    ITextureView*                m_HeightSRV[2] = {};
    int                          m_Current = 0;

    // Interaction
    float2 m_BallXZ{0, 0};
    float2 m_PrevXZ{0, 0};
    float2 m_StampA{0, 0}, m_StampB{0, 0};
    bool   m_Stamp      = false;
    float  m_Press      = 0;
    float  m_WanderTime = 0;
    bool   m_Dragging   = false;
    bool   m_Teleport   = true;

    // Particles
    Pcg32              m_Rng{kSeed};
    std::vector<Flake> m_Flakes;
    uint32_t           m_PrevActive             = 0;
    uint32_t           m_InstanceCapacity       = 0;
    uint32_t           m_InstanceBufferCreations = 0;

    // GPU objects
    uint32_t                              m_PsoCreations = 0;
    RefCntAutoPtr<IBuffer>                m_pConstants;
    RefCntAutoPtr<IPipelineState>         m_pSimPSO, m_pSurfacePSO, m_pBallPSO, m_pFlakePSO;
    RefCntAutoPtr<IShaderResourceBinding> m_pSimSRB[2], m_pSurfaceSRB[2], m_pBallSRB, m_pFlakeSRB;
    RefCntAutoPtr<IBuffer>                m_pGridIB, m_pBallVB, m_pBallIB, m_pInstanceVB;
    uint32_t                              m_GridIndexCount = 0, m_BallIndexCount = 0;
};

} // namespace

std::unique_ptr<IDemoScene> CreateSnowScene()
{
    return std::make_unique<SnowScene>();
}
