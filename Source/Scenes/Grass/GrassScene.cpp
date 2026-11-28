// Scene 02: Interactive Grass (spec §2, Roadmap M3).
//
// - One blade mesh (3 segments, 7 vertices, 5 triangles) drawn with GPU instancing in ONE draw call.
// - Per-instance vertex buffer (2 x float4): position xz, rotation, height scale, phase, lean,
//   color variation, width scale. Placement is deterministic (R2 low-discrepancy sequence + hash
//   jitter, fixed seed), so any prefix of the buffer covers the field evenly: drawing fewer
//   instances than the capacity is just a sparser field.
// - Wind, bending and interaction are computed in the vertex shader from one per-frame cbuffer.
//   Uniform parameter changes never recreate PSOs or buffers; a larger Grass Count grows the
//   instance buffer once (old one released), a smaller one only draws fewer instances.
// - Interaction (Interact mode): pointer ray ∩ ground plane y = 0. The point follows the pointer
//   while the button is held and STAYS where it was released. Reset (or re-entering) removes it.
//   It is shown on the ground as a darker spot, an orange ring at the radius and a center dot.
// - Quality preset at Initialize picks the default count: Low 5k, Medium 10k, High 50k.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

#include "Camera/OrbitCamera.h"
#include "Common/interface/RefCntAutoPtr.hpp"
#include "Graphics/GraphicsEngine/interface/DeviceContext.h"
#include "Graphics/GraphicsEngine/interface/RenderDevice.h"
#include "Graphics/GraphicsTools/interface/GraphicsUtilities.h"
#include "Graphics/GraphicsTools/interface/MapHelper.hpp"
#include "Primitives/interface/Errors.hpp"
#include "Render/Renderer.h"
#include "Scenes/Common/DemoSceneContext.h"
#include "Scenes/Common/IDemoScene.h"
#include "Scenes/SceneFactories.h"

using namespace Diligent;

namespace
{

constexpr float kFieldHalfSize  = 12.0f; // grass covers [-12, 12]^2 (24 x 24 world units)
constexpr float kGroundHalfSize = 18.0f;
constexpr float kBladeWidth     = 0.11f;
constexpr int   kMinCount       = 1000;
constexpr int   kMaxCount       = 200000;

constexpr Uint32 kBladeVertexCount = 7;
constexpr Uint32 kBladeIndexCount  = 15; // 5 triangles

struct GrassConstants
{
    float4x4 ViewProj;
    float4   CameraPos; // w = wind time
    float4   Wind;      // xy dir, z strength
    float4   Blade;     // height, bend strength, radius, width
    float4   Interact;  // xy point, z active, w field half size
    float4   Light;     // xyz direction, w intensity
    float4   Ground;    // x ground half size
};
static_assert(sizeof(GrassConstants) <= 16 * 1024, "WebGL 2 minimum uniform block size");

struct BladeInstance
{
    float4 Inst0; // x, z, rotation, height scale
    float4 Inst1; // phase, lean, color variation, width scale
};
static_assert(sizeof(BladeInstance) == 32);

// splitmix64-style integer hash -> [0, 1)
float Hash01(uint64_t x)
{
    x += 0x9E3779B97F4A7C15ull;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
    x ^= x >> 31;
    return static_cast<float>(x >> 40) * (1.0f / 16777216.0f);
}

int DefaultCount(QualityPreset q)
{
    switch (q)
    {
        case QualityPreset::Low: return 5000;
        case QualityPreset::High: return 50000;
        default: return 10000;
    }
}

class GrassScene final : public IDemoScene
{
public:
    GrassScene()
    {
        m_Params.Int("count", "Grass Count", m_Count, kMinCount, kMaxCount, [this] { m_CountDirty = true; })
            .Float("height", "Grass Height", m_Height, 0.2f, 3.0f)
            .Float("wind_strength", "Wind Strength", m_WindStrength, 0.0f, 2.0f)
            .Float("wind_speed", "Wind Speed", m_WindSpeed, 0.0f, 5.0f)
            .Float("wind_dir", "Wind Direction (deg)", m_WindDirDeg, 0.0f, 360.0f)
            .Float("bend", "Bend Strength", m_BendStrength, 0.0f, 3.0f)
            .Float("radius", "Interaction Radius", m_Radius, 0.25f, 8.0f)
            .Bool("wind", "Wind Enabled", m_WindEnabled)
            .Action("reset", "Reset", [this] { ResetState(); });
    }

    bool Initialize(DemoSceneContext& ctx) override
    {
        m_Ctx   = &ctx;
        m_Count = DefaultCount(ctx.Quality); // --set overrides are applied after Initialize
        LOG_INFO_MESSAGE("[Grass] quality preset -> default count ", m_Count);

        if (!CreatePipelines() || !CreateBladeMesh())
            return false;
        // The instance buffer is created in the first Update(), after --set overrides,
        // so a non-default count doesn't create it twice.
        m_CountDirty = true;
        return true;
    }

    void OnEnter() override
    {
        OrbitCamera& cam = *m_Ctx->Camera;
        cam.SetTarget(float3{0.0f, 0.0f, 0.0f});
        cam.SetDistanceRange(2.0f, 60.0f);
        cam.SetDefaultDistance(26.0f);
        cam.Reset();
        ResetState();
    }

    void Update(const FrameTime& t) override
    {
        if (m_CountDirty)
        {
            m_CountDirty = false;
            m_Count      = std::clamp(m_Count, kMinCount, kMaxCount);
            if (static_cast<Uint32>(m_Count) > m_Capacity)
                CreateInstanceBuffer(static_cast<Uint32>(m_Count));
        }
        // Wind time advances with the speed (no phase jump when the speed changes) and freezes when off.
        if (m_WindEnabled)
            m_WindTime += static_cast<double>(t.Delta) * m_WindSpeed;
#ifndef NDEBUG
        DebugParamSweep(t.Index);
#endif
    }

    void Render(FrameStats& stats) override
    {
        if (!m_pInstanceBuffer)
            return;
        IDeviceContext* ctx = m_Ctx->Context;
        const OrbitCamera& cam = *m_Ctx->Camera;
        const PbrLighting  light = m_Ctx->Renderer->DefaultLighting();

        const float windRad = m_WindDirDeg * PI_F / 180.0f;
        {
            MapHelper<GrassConstants> c{ctx, m_pConstants, MAP_WRITE, MAP_FLAG_DISCARD};
            c->ViewProj  = (cam.View() * cam.Proj()).Transpose();
            const float3 p = cam.Position();
            c->CameraPos = float4{p.x, p.y, p.z, static_cast<float>(m_WindTime)};
            c->Wind      = float4{std::cos(windRad), std::sin(windRad), m_WindEnabled ? m_WindStrength : 0.0f, 0.0f};
            c->Blade     = float4{m_Height, m_BendStrength, m_Radius, kBladeWidth};
            c->Interact  = float4{m_Point.x, m_Point.y, m_PointActive ? 1.0f : 0.0f, kFieldHalfSize};
            // DefaultLighting() intensity is for the PBR shader (radiance, divided by pi there);
            // our Lambert shading uses it the same way.
            c->Light  = float4{light.Direction.x, light.Direction.y, light.Direction.z, light.Intensity / PI_F};
            c->Ground = float4{kGroundHalfSize, 0, 0, 0};
        }

        // Ground: 1 draw, 2 triangles.
        ctx->SetPipelineState(m_pGroundPSO);
        ctx->CommitShaderResources(m_pGroundSRB, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
        ctx->Draw(DrawAttribs{6, DRAW_FLAG_VERIFY_ALL});

        // Grass: 1 instanced draw.
        IBuffer*     vbs[]     = {m_pBladeVB, m_pInstanceBuffer};
        const Uint64 offsets[] = {0, 0};
        ctx->SetVertexBuffers(0, 2, vbs, offsets, RESOURCE_STATE_TRANSITION_MODE_TRANSITION, SET_VERTEX_BUFFERS_FLAG_RESET);
        ctx->SetIndexBuffer(m_pBladeIB, 0, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
        ctx->SetPipelineState(m_pBladePSO);
        ctx->CommitShaderResources(m_pBladeSRB, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
        DrawIndexedAttribs draw{kBladeIndexCount, VT_UINT16, DRAW_FLAG_VERIFY_ALL};
        draw.NumInstances = static_cast<Uint32>(m_Count);
        ctx->DrawIndexed(draw);

        stats.DrawCalls += 2;
        stats.Triangles += 2 + static_cast<uint64_t>(m_Count) * (kBladeIndexCount / 3);
        stats.Instances += static_cast<uint64_t>(m_Count); // blades (the ground quad is not instanced)
        stats.AddCounter("Blades", m_Count);
        stats.AddCounter("Blade capacity", m_Capacity);
    }

    bool OnPointer(const PointerEvent& e) override
    {
        if (e.Kind == PointerEvent::Type::Up)
        {
            m_Dragging = false; // the point stays where it was released
            return true;
        }
        if (e.Kind == PointerEvent::Type::Move && !m_Dragging)
            return false; // hover: nothing to do

        // Ray ∩ ground plane y = 0.
        if (e.RayDir.y < -1e-4f)
        {
            const float  t   = -e.RayOrigin.y / e.RayDir.y;
            const float3 hit = e.RayOrigin + e.RayDir * t;
            if (std::abs(hit.x) <= kGroundHalfSize && std::abs(hit.z) <= kGroundHalfSize)
            {
                m_Point       = float2{hit.x, hit.z};
                m_PointActive = true;
            }
        }
        if (e.Kind == PointerEvent::Type::Down)
            m_Dragging = true;
        return true;
    }

    ParameterList&   Parameters() override { return m_Params; }
    Diligent::float4 ClearColor() const override { return float4{0.32f, 0.45f, 0.62f, 1.0f}; }

private:
    void ResetState()
    {
        m_WindTime    = 0.0;
        m_PointActive = false;
        m_Dragging    = false;
        m_Point       = float2{0, 0};
    }

    bool CreatePipelines()
    {
        Renderer& r = *m_Ctx->Renderer;

        CreateUniformBuffer(m_Ctx->Device, sizeof(GrassConstants), "Grass constants", &m_pConstants);
        if (!m_pConstants)
            return false;
        LOG_INFO_MESSAGE("[Grass] created constant buffer (", sizeof(GrassConstants), " bytes)");

        const SwapChainDesc& sc = r.SwapChainDescription();
        auto makePSO = [&](const char* name, const char* vsPath, const char* psPath, bool instanced,
                           RefCntAutoPtr<IPipelineState>& pso, RefCntAutoPtr<IShaderResourceBinding>& srb) -> bool {
            RefCntAutoPtr<IShader> pVS = r.CreateShader(name, vsPath, SHADER_TYPE_VERTEX);
            RefCntAutoPtr<IShader> pPS = r.CreateShader(name, psPath, SHADER_TYPE_PIXEL);
            if (!pVS || !pPS)
                return false;

            GraphicsPipelineStateCreateInfo ci;
            ci.PSODesc.Name                                  = name;
            ci.PSODesc.PipelineType                          = PIPELINE_TYPE_GRAPHICS;
            ci.GraphicsPipeline.NumRenderTargets             = 1;
            ci.GraphicsPipeline.RTVFormats[0]                = sc.ColorBufferFormat;
            ci.GraphicsPipeline.DSVFormat                    = sc.DepthBufferFormat;
            ci.GraphicsPipeline.PrimitiveTopology            = PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
            ci.GraphicsPipeline.RasterizerDesc.CullMode      = CULL_MODE_NONE; // blades are two-sided
            ci.GraphicsPipeline.DepthStencilDesc.DepthEnable = True;

            // Slot 0: blade mesh (per vertex). Slot 1: instances.
            const LayoutElement layout[] = {
                LayoutElement{0, 0, 2, VT_FLOAT32, False},
                LayoutElement{1, 1, 4, VT_FLOAT32, False, INPUT_ELEMENT_FREQUENCY_PER_INSTANCE},
                LayoutElement{2, 1, 4, VT_FLOAT32, False, INPUT_ELEMENT_FREQUENCY_PER_INSTANCE},
            };
            if (instanced)
            {
                ci.GraphicsPipeline.InputLayout.LayoutElements = layout;
                ci.GraphicsPipeline.InputLayout.NumElements    = 3;
            }
            ci.pVS = pVS;
            ci.pPS = pPS;
            ci.PSODesc.ResourceLayout.DefaultVariableType = SHADER_RESOURCE_VARIABLE_TYPE_STATIC;

            m_Ctx->Device->CreateGraphicsPipelineState(ci, &pso);
            if (!pso)
                return false;
            ++m_PsoCreations;
            LOG_INFO_MESSAGE("[Grass] created PSO '", name, "' (total ", m_PsoCreations, ")");
            for (SHADER_TYPE st : {SHADER_TYPE_VERTEX, SHADER_TYPE_PIXEL})
                if (IShaderResourceVariable* var = pso->GetStaticVariableByName(st, "GrassConstants"))
                    var->Set(m_pConstants);
            pso->CreateShaderResourceBinding(&srb, true);
            return srb != nullptr;
        };

        return makePSO("Grass blades PSO", "Grass/Blade.vsh", "Grass/Blade.psh", true, m_pBladePSO, m_pBladeSRB) &&
            makePSO("Grass ground PSO", "Grass/Ground.vsh", "Grass/Ground.psh", false, m_pGroundPSO, m_pGroundSRB);
    }

    bool CreateBladeMesh()
    {
        // (side, v): three segments of two vertices, then the tip.
        const float2 verts[kBladeVertexCount] = {
            {-1, 0.0f}, {1, 0.0f}, {-1, 0.35f}, {1, 0.35f}, {-1, 0.68f}, {1, 0.68f}, {0, 1.0f},
        };
        const Uint16 indices[kBladeIndexCount] = {0, 1, 2, 2, 1, 3, 2, 3, 4, 4, 3, 5, 4, 5, 6};

        BufferDesc vb;
        vb.Name      = "Grass blade VB";
        vb.Usage     = USAGE_IMMUTABLE;
        vb.BindFlags = BIND_VERTEX_BUFFER;
        vb.Size      = sizeof(verts);
        BufferData vbData{verts, sizeof(verts)};
        m_Ctx->Device->CreateBuffer(vb, &vbData, &m_pBladeVB);

        BufferDesc ib;
        ib.Name      = "Grass blade IB";
        ib.Usage     = USAGE_IMMUTABLE;
        ib.BindFlags = BIND_INDEX_BUFFER;
        ib.Size      = sizeof(indices);
        BufferData ibData{indices, sizeof(indices)};
        m_Ctx->Device->CreateBuffer(ib, &ibData, &m_pBladeIB);
        LOG_INFO_MESSAGE("[Grass] created blade mesh buffers");
        return m_pBladeVB && m_pBladeIB;
    }

    void CreateInstanceBuffer(Uint32 capacity)
    {
        std::vector<BladeInstance> inst(capacity);
        // R2 sequence: every prefix is evenly spread over the unit square.
        constexpr double a1 = 0.7548776662466927, a2 = 0.5698402909980532;
        const float      cell = 2.0f * kFieldHalfSize / std::sqrt(static_cast<float>(kMaxCount));
        for (Uint32 i = 0; i < capacity; ++i)
        {
            const uint64_t s  = static_cast<uint64_t>(i) * 8u + 0x6A5Du; // fixed seed
            const double   u  = std::fmod(0.5 + a1 * (i + 1), 1.0);
            const double   v  = std::fmod(0.5 + a2 * (i + 1), 1.0);
            const float    x  = (static_cast<float>(u) * 2.0f - 1.0f) * kFieldHalfSize + (Hash01(s) - 0.5f) * cell;
            const float    z  = (static_cast<float>(v) * 2.0f - 1.0f) * kFieldHalfSize + (Hash01(s + 1) - 0.5f) * cell;
            const float    rot = Hash01(s + 2) * 2.0f * PI_F;
            const float    hs  = 0.6f + 0.6f * Hash01(s + 3);
            inst[i].Inst0 = float4{x, z, rot, hs};
            inst[i].Inst1 = float4{Hash01(s + 4) * 2.0f * PI_F, // phase
                                   (Hash01(s + 5) - 0.5f) * 0.5f, // lean
                                   Hash01(s + 6),                 // color variation
                                   0.7f + 0.6f * Hash01(s + 7)};  // width scale
        }

        m_pInstanceBuffer.Release(); // bounded memory: the old buffer goes first
        BufferDesc desc;
        desc.Name      = "Grass instances";
        desc.Usage     = USAGE_IMMUTABLE;
        desc.BindFlags = BIND_VERTEX_BUFFER;
        desc.Size      = sizeof(BladeInstance) * capacity;
        BufferData data{inst.data(), desc.Size};
        m_Ctx->Device->CreateBuffer(desc, &data, &m_pInstanceBuffer);
        m_Capacity = m_pInstanceBuffer ? capacity : 0;
        ++m_InstanceBufferCreations;
        LOG_INFO_MESSAGE("[Grass] created instance buffer: capacity ", capacity, " (", desc.Size / 1024, " KB, creation #",
                         m_InstanceBufferCreations, ")");
    }

#ifndef NDEBUG
    // Verification aid (Debug builds only): GRASS_PARAM_SWEEP=1 changes parameters at runtime
    // through the same path as the UI (ParameterList::SetFromString), to show in the log that
    // uniform changes create no PSOs/buffers and that only a larger count grows the buffer.
    void DebugParamSweep(uint64_t frame)
    {
        static const bool enabled = std::getenv("GRASS_PARAM_SWEEP") != nullptr;
        if (!enabled || frame < 10 || frame > 50)
            return;
        const float k = static_cast<float>(frame - 10) / 40.0f;
        m_Params.SetFromString("height", std::to_string(0.5f + k));
        m_Params.SetFromString("wind_strength", std::to_string(1.5f * k));
        m_Params.SetFromString("wind_speed", std::to_string(0.5f + 2.0f * k));
        m_Params.SetFromString("bend", std::to_string(2.0f - k));
        m_Params.SetFromString("radius", std::to_string(1.0f + 3.0f * k));
        m_Params.SetFromString("wind", frame % 2 ? "true" : "false");
        if (frame == 20)
            m_Params.SetFromString("count", "4000"); // shrink: no new buffer
        if (frame == 30)
            m_Params.SetFromString("count", "8000"); // still within capacity
        if (frame == 40)
            m_Params.SetFromString("count", "30000"); // grow: one new buffer
        if (frame == 50)
            LOG_INFO_MESSAGE("[Grass] sweep done: PSO creations ", m_PsoCreations, ", instance buffer creations ",
                             m_InstanceBufferCreations);
    }
#endif

    DemoSceneContext* m_Ctx = nullptr;
    ParameterList     m_Params;

    RefCntAutoPtr<IPipelineState>         m_pBladePSO;
    RefCntAutoPtr<IShaderResourceBinding> m_pBladeSRB;
    RefCntAutoPtr<IPipelineState>         m_pGroundPSO;
    RefCntAutoPtr<IShaderResourceBinding> m_pGroundSRB;
    RefCntAutoPtr<IBuffer>                m_pConstants;
    RefCntAutoPtr<IBuffer>                m_pBladeVB;
    RefCntAutoPtr<IBuffer>                m_pBladeIB;
    RefCntAutoPtr<IBuffer>                m_pInstanceBuffer;
    Uint32                                m_Capacity                = 0;
    int                                   m_PsoCreations            = 0;
    int                                   m_InstanceBufferCreations = 0;

    // Parameters
    int   m_Count        = 10000;
    float m_Height       = 1.0f;
    float m_WindStrength = 0.5f;
    float m_WindSpeed    = 1.0f;
    float m_WindDirDeg   = 25.0f;
    float m_BendStrength = 1.0f;
    float m_Radius       = 2.0f;
    bool  m_WindEnabled  = true;
    bool  m_CountDirty   = true;

    // State
    double m_WindTime    = 0.0;
    float2 m_Point       = float2{0, 0};
    bool   m_PointActive = false;
    bool   m_Dragging    = false;
};

} // namespace

std::unique_ptr<IDemoScene> CreateGrassScene()
{
    return std::make_unique<GrassScene>();
}
