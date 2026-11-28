// Scene 04: Flowing Water (spec §2, Roadmap M4).
//
// An opaque procedural riverbed (curving channel, a pool with an eddy, a few rocks) and an
// alpha-blended water surface grid above it. All content is generated at Initialize:
//   - riverbed heights/normals/colors -> static vertex buffer (WaterTerrain.cpp)
//   - flow map (RG velocity, B depth) -> 256² RGBA8 texture, generated on the CPU
//   - tileable normal map (+ height in A) with a CPU-built mip chain -> 256² RGBA8 texture
// The water pixel shader does two-phase flow-mapped normals, Fresnel between a depth-tinted
// body color and the shared prefiltered environment cube map, sun specular and foam.
//
// Draw order: basin (opaque, depth write on), then water (depth test on, depth write off,
// SRC_ALPHA / INV_SRC_ALPHA). Every parameter is a constant-buffer value: no GPU object is
// created after Initialize (each creation is logged to prove it).
//
// Fallback (spec §9.6): a second water PSO compiled with WATER_FALLBACK=1 (one normal layer,
// analytic sky, no foam), chosen by the "fallback" parameter, which defaults to on at Low quality.
// Both PSOs are created at Initialize, so toggling never compiles anything.

#include <cmath>
#include <vector>

#include "Camera/OrbitCamera.h"
#include "Common/interface/RefCntAutoPtr.hpp"
#include "Graphics/GraphicsEngine/interface/DeviceContext.h"
#include "Graphics/GraphicsEngine/interface/RenderDevice.h"
#include "Graphics/GraphicsTools/interface/GraphicsUtilities.h"
#include "Graphics/GraphicsTools/interface/MapHelper.hpp"
#include "Render/Renderer.h"
#include "Scenes/Common/DemoSceneContext.h"
#include "Scenes/Common/IDemoScene.h"
#include "Scenes/SceneFactories.h"
#include "Scenes/Water/WaterTerrain.h"

using namespace Diligent;

namespace
{

constexpr uint32_t kBasinCells    = 192; // basin grid cells per side
constexpr uint32_t kWaterCells    = 128; // water grid cells per side
constexpr uint32_t kFlowMapSize   = 256;
constexpr uint32_t kNormalMapSize = 256;
constexpr float    kPhasePeriod   = 2.0f; // seconds per flow-map cycle
constexpr float    kEnvMip        = 4.0f; // blurred reflection: the shared environment is an interior HDR

struct Constants
{
    float4x4 ViewProj;
    float4   CameraPos; // w = time
    float4   LightDir;  // w = intensity
    float4   WaterColor;
    float4   Flow;      // xy = rotation*scale, z = speed, w = period
    float4   Phase;
    float4   Jump;
    float4   Material;  // wave strength, normal scale, transparency, fresnel strength
    float4   Extra;     // env mip, foam, vertex swell amplitude, -
    float4   Terrain;   // min xz, 1/size
};
static_assert(sizeof(Constants) <= 16384, "cbuffer must stay within the WebGL 2 minimum");

struct BasinVertex
{
    float3 Pos;
    float3 Normal;
    float3 Color;
};

float Frac(double v) { return static_cast<float>(v - std::floor(v)); }

// Grid indices for (cells+1)² vertices, two triangles per cell.
std::vector<Uint32> GridIndices(uint32_t cells)
{
    std::vector<Uint32> idx;
    idx.reserve(size_t{cells} * cells * 6);
    const uint32_t row = cells + 1;
    for (uint32_t j = 0; j < cells; ++j)
        for (uint32_t i = 0; i < cells; ++i)
        {
            const Uint32 a = j * row + i, b = a + 1, c = a + row, d = c + 1;
            idx.insert(idx.end(), {a, c, b, b, c, d});
        }
    return idx;
}

float3 BasinColor(float h, float slope)
{
    const float3 sand{0.52f, 0.45f, 0.33f};
    const float3 wet{0.30f, 0.26f, 0.20f};
    const float3 grass{0.20f, 0.33f, 0.11f};
    const float3 rock{0.38f, 0.37f, 0.35f};
    float3       c = h < -0.05f ? sand : lerp(wet, grass, std::clamp((h - 0.0f) / 0.12f, 0.0f, 1.0f));
    if (h < 0.0f && h > -0.12f)
        c = lerp(wet, sand, (-h - 0.0f) / 0.12f);
    return lerp(c, rock, std::clamp((slope - 0.45f) * 2.5f, 0.0f, 1.0f));
}

class WaterScene final : public IDemoScene
{
public:
    WaterScene()
    {
        m_Params.Float("flow_speed", "Flow Speed", m_FlowSpeed, 0.0f, 2.0f)
            .Vec2("flow_dir", "Flow Direction (rotates/scales the flow map)", m_FlowDir, -1.0f, 1.0f)
            .Float("wave_strength", "Wave Strength", m_WaveStrength, 0.0f, 2.0f)
            .Float("normal_scale", "Normal Scale (tiles / unit)", m_NormalScale, 0.1f, 3.0f)
            .Color("water_color", "Water Color", m_WaterColor)
            .Float("transparency", "Transparency", m_Transparency, 0.0f, 1.0f)
            .Float("fresnel", "Fresnel Strength", m_Fresnel, 0.0f, 2.0f)
            .Float("foam", "Foam", m_Foam, 0.0f, 1.0f)
            .Bool("fallback", "Fallback (cheap shader)", m_Fallback)
            .Action("reset", "Reset Animation", [this] { m_Time = 0.0; });
    }

    bool Initialize(DemoSceneContext& ctx) override
    {
        m_Ctx      = &ctx;
        m_Fallback = ctx.Quality == QualityPreset::Low;
        IRenderDevice* dev = ctx.Device;

        if (!CreateBasinMesh(dev) || !CreateWaterMesh(dev) || !CreateTextures(dev))
            return false;

        CreateUniformBuffer(dev, sizeof(Constants), "Water constants", &m_pConstants);
        if (!Created(m_pConstants, "buffer", "Water constants"))
            return false;

        if (!CreateBasinPSO() || !CreateWaterPSO(false) || !CreateWaterPSO(true))
            return false;
        LOG_INFO_MESSAGE("WaterScene: initialized, ", m_CreatedObjects, " GPU objects created",
                         m_Ctx->Renderer->PrefilteredEnvironmentSRV() ? "" : " (no environment map: fallback only)");
        return true;
    }

    void OnEnter() override
    {
        OrbitCamera& cam = *m_Ctx->Camera;
        cam.SetTarget(float3{0.0f, -0.2f, 0.0f});
        cam.SetDistanceRange(2.5f, 30.0f);
        cam.SetDefaultOrientation(0.6f, 0.62f); // look down into the river
        cam.SetDefaultDistance(11.5f);
        cam.Reset();
        m_Time = 0.0;
    }

    void Update(const FrameTime& t) override { m_Time += t.Delta; }

    void Render(FrameStats& stats) override
    {
        IDeviceContext* ctx = m_Ctx->Context;
        const OrbitCamera& cam = *m_Ctx->Camera;
        const PbrLighting  light = m_Ctx->Renderer->DefaultLighting();

        {
            const double cycle = m_Time / kPhasePeriod;
            const double detail = cycle + 0.25;
            MapHelper<Constants> c{ctx, m_pConstants, MAP_WRITE, MAP_FLAG_DISCARD};
            c->ViewProj   = (cam.View() * cam.Proj()).Transpose();
            c->CameraPos  = float4{cam.Position(), static_cast<float>(m_Time)};
            c->LightDir   = float4{light.Direction, light.Intensity};
            c->WaterColor = m_WaterColor;
            c->Flow       = float4{m_FlowDir.x, m_FlowDir.y, m_FlowSpeed, kPhasePeriod};
            c->Phase      = float4{Frac(cycle), Frac(cycle + 0.5), Frac(detail), Frac(detail + 0.5)};
            // Jumps change only when the matching phase wraps (its weight is 0 then).
            c->Jump       = float4{Frac(std::floor(cycle) * 0.3183), Frac(std::floor(cycle + 0.5) * 0.3183 + 0.5),
                                   Frac(std::floor(detail) * 0.2718), Frac(std::floor(detail + 0.5) * 0.2718 + 0.5)};
            c->Material   = float4{m_WaveStrength, m_NormalScale, m_Transparency, m_Fresnel};
            c->Extra      = float4{kEnvMip, m_Foam, 0.012f * m_WaveStrength, 0.0f};
            c->Terrain    = float4{-Water::kHalfSize, -Water::kHalfSize, 0.5f / Water::kHalfSize, 0.5f / Water::kHalfSize};
        }

        // 1. Opaque basin.
        DrawMesh(m_pBasinPSO, m_pBasinSRB, m_pBasinVB, m_pBasinIB, m_BasinIndexCount);
        // 2. Water, blended over it (depth test on, depth write off).
        const bool fallback = m_Fallback || !m_pWaterSRB[0];
        DrawMesh(m_pWaterPSO[fallback], m_pWaterSRB[fallback], m_pWaterVB, m_pWaterIB, m_WaterIndexCount);

        stats.DrawCalls += 2;
        stats.Triangles += (m_BasinIndexCount + m_WaterIndexCount) / 3;
        stats.Instances += 2;
        stats.AddCounter("Water verts", m_WaterVertexCount);
        stats.AddCounter("Fallback", fallback ? 1 : 0);
    }

    ParameterList&   Parameters() override { return m_Params; }
    Diligent::float4 ClearColor() const override { return float4{0.32f, 0.42f, 0.52f, 1.0f}; }

private:
    template <typename T>
    bool Created(const RefCntAutoPtr<T>& p, const char* kind, const char* name)
    {
        if (!p)
        {
            LOG_ERROR_MESSAGE("WaterScene: failed to create ", kind, " '", name, "'");
            return false;
        }
        ++m_CreatedObjects;
        LOG_INFO_MESSAGE("WaterScene: created ", kind, " '", name, "' (#", m_CreatedObjects, ")");
        return true;
    }

    bool CreateStaticBuffer(IRenderDevice* dev, const char* name, BIND_FLAGS bind, const void* data, Uint64 size,
                            RefCntAutoPtr<IBuffer>& out)
    {
        BufferDesc desc;
        desc.Name      = name;
        desc.Usage     = USAGE_IMMUTABLE;
        desc.BindFlags = bind;
        desc.Size      = size;
        BufferData init{data, size};
        dev->CreateBuffer(desc, &init, &out);
        return Created(out, "buffer", name);
    }

    bool CreateBasinMesh(IRenderDevice* dev)
    {
        const uint32_t           row  = kBasinCells + 1;
        const float              step = 2.0f * Water::kHalfSize / kBasinCells;
        std::vector<float>       h(size_t{row} * row);
        std::vector<BasinVertex> verts(h.size());
        for (uint32_t j = 0; j < row; ++j)
            for (uint32_t i = 0; i < row; ++i)
                h[size_t{j} * row + i] = Water::TerrainHeight(-Water::kHalfSize + i * step, -Water::kHalfSize + j * step);
        auto H = [&](int i, int j) {
            i = std::clamp(i, 0, int(row) - 1);
            j = std::clamp(j, 0, int(row) - 1);
            return h[size_t(j) * row + i];
        };
        for (uint32_t j = 0; j < row; ++j)
            for (uint32_t i = 0; i < row; ++i)
            {
                const float  dx = (H(i + 1, j) - H(i - 1, j)) / (2 * step);
                const float  dz = (H(i, j + 1) - H(i, j - 1)) / (2 * step);
                const float3 n  = normalize(float3{-dx, 1.0f, -dz});
                const float  y  = H(i, j);
                verts[size_t{j} * row + i] = {float3{-Water::kHalfSize + i * step, y, -Water::kHalfSize + j * step}, n,
                                              BasinColor(y, std::sqrt(dx * dx + dz * dz))};
            }
        const std::vector<Uint32> idx = GridIndices(kBasinCells);
        m_BasinIndexCount             = static_cast<Uint32>(idx.size());
        return CreateStaticBuffer(dev, "Water basin VB", BIND_VERTEX_BUFFER, verts.data(), verts.size() * sizeof(BasinVertex), m_pBasinVB) &&
            CreateStaticBuffer(dev, "Water basin IB", BIND_INDEX_BUFFER, idx.data(), idx.size() * sizeof(Uint32), m_pBasinIB);
    }

    bool CreateWaterMesh(IRenderDevice* dev)
    {
        const uint32_t      row  = kWaterCells + 1;
        const float         step = 2.0f * Water::kHalfSize / kWaterCells;
        std::vector<float2> verts;
        verts.reserve(size_t{row} * row);
        for (uint32_t j = 0; j < row; ++j)
            for (uint32_t i = 0; i < row; ++i)
                verts.emplace_back(-Water::kHalfSize + i * step, -Water::kHalfSize + j * step);
        const std::vector<Uint32> idx = GridIndices(kWaterCells);
        m_WaterIndexCount             = static_cast<Uint32>(idx.size());
        m_WaterVertexCount            = static_cast<Uint32>(verts.size());
        return CreateStaticBuffer(dev, "Water surface VB", BIND_VERTEX_BUFFER, verts.data(), verts.size() * sizeof(float2), m_pWaterVB) &&
            CreateStaticBuffer(dev, "Water surface IB", BIND_INDEX_BUFFER, idx.data(), idx.size() * sizeof(Uint32), m_pWaterIB);
    }

    bool CreateTextures(IRenderDevice* dev)
    {
        {
            const std::vector<uint8_t> flow = Water::BuildFlowMap(kFlowMapSize);
            TextureDesc                desc;
            desc.Name      = "Water flow map";
            desc.Type      = RESOURCE_DIM_TEX_2D;
            desc.Width     = kFlowMapSize;
            desc.Height    = kFlowMapSize;
            desc.Format    = TEX_FORMAT_RGBA8_UNORM;
            desc.MipLevels = 1;
            desc.Usage     = USAGE_IMMUTABLE;
            desc.BindFlags = BIND_SHADER_RESOURCE;
            TextureSubResData sub{flow.data(), kFlowMapSize * 4};
            TextureData       init{&sub, 1};
            RefCntAutoPtr<ITexture> tex;
            dev->CreateTexture(desc, &init, &tex);
            if (!Created(tex, "texture", desc.Name))
                return false;
            m_pFlowMapSRV = tex->GetDefaultView(TEXTURE_VIEW_SHADER_RESOURCE);
        }
        {
            const std::vector<std::vector<uint8_t>> mips = Water::BuildNormalMapMips(kNormalMapSize);
            std::vector<TextureSubResData>          subs;
            for (size_t m = 0; m < mips.size(); ++m)
                subs.emplace_back(mips[m].data(), (kNormalMapSize >> m) * 4);
            TextureDesc desc;
            desc.Name      = "Water normal map";
            desc.Type      = RESOURCE_DIM_TEX_2D;
            desc.Width     = kNormalMapSize;
            desc.Height    = kNormalMapSize;
            desc.Format    = TEX_FORMAT_RGBA8_UNORM;
            desc.MipLevels = static_cast<Uint32>(mips.size());
            desc.Usage     = USAGE_IMMUTABLE;
            desc.BindFlags = BIND_SHADER_RESOURCE;
            TextureData             init{subs.data(), static_cast<Uint32>(subs.size())};
            RefCntAutoPtr<ITexture> tex;
            dev->CreateTexture(desc, &init, &tex);
            if (!Created(tex, "texture", desc.Name))
                return false;
            m_pNormalMapSRV = tex->GetDefaultView(TEXTURE_VIEW_SHADER_RESOURCE);
        }
        return true;
    }

    void FillCommonPSO(GraphicsPipelineStateCreateInfo& ci)
    {
        const SwapChainDesc& sc                 = m_Ctx->Renderer->SwapChainDescription();
        ci.PSODesc.PipelineType                 = PIPELINE_TYPE_GRAPHICS;
        ci.GraphicsPipeline.NumRenderTargets    = 1;
        ci.GraphicsPipeline.RTVFormats[0]       = sc.ColorBufferFormat;
        ci.GraphicsPipeline.DSVFormat           = sc.DepthBufferFormat;
        ci.GraphicsPipeline.PrimitiveTopology   = PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        ci.GraphicsPipeline.RasterizerDesc.CullMode = CULL_MODE_NONE;
        ci.GraphicsPipeline.DepthStencilDesc.DepthEnable = True;
        ci.PSODesc.ResourceLayout.DefaultVariableType    = SHADER_RESOURCE_VARIABLE_TYPE_STATIC;
    }

    void SetStatic(IPipelineState* pso, SHADER_TYPE stage, const char* name, IDeviceObject* obj)
    {
        if (IShaderResourceVariable* v = pso->GetStaticVariableByName(stage, name))
            v->Set(obj);
    }

    bool CreateBasinPSO()
    {
        Renderer&              r  = *m_Ctx->Renderer;
        RefCntAutoPtr<IShader> vs = r.CreateShader("Water basin VS", "Water/Basin.vsh", SHADER_TYPE_VERTEX);
        RefCntAutoPtr<IShader> ps = r.CreateShader("Water basin PS", "Water/Basin.psh", SHADER_TYPE_PIXEL);
        if (!vs || !ps)
            return false;

        GraphicsPipelineStateCreateInfo ci;
        ci.PSODesc.Name = "Water basin PSO";
        FillCommonPSO(ci);
        const LayoutElement layout[] = {
            {0, 0, 3, VT_FLOAT32, False},
            {1, 0, 3, VT_FLOAT32, False},
            {2, 0, 3, VT_FLOAT32, False},
        };
        ci.GraphicsPipeline.InputLayout = {layout, _countof(layout)};
        ci.pVS                          = vs;
        ci.pPS                          = ps;
        m_Ctx->Device->CreateGraphicsPipelineState(ci, &m_pBasinPSO);
        if (!Created(m_pBasinPSO, "PSO", ci.PSODesc.Name))
            return false;
        SetStatic(m_pBasinPSO, SHADER_TYPE_VERTEX, "WaterConstants", m_pConstants);
        SetStatic(m_pBasinPSO, SHADER_TYPE_PIXEL, "WaterConstants", m_pConstants);
        m_pBasinPSO->CreateShaderResourceBinding(&m_pBasinSRB, true);
        return Created(m_pBasinSRB, "SRB", "Water basin SRB");
    }

    // fallback: index 1 (WATER_FALLBACK=1), else index 0. The full variant is skipped
    // when the renderer has no environment cube map.
    bool CreateWaterPSO(bool fallback)
    {
        ITextureView* env = m_Ctx->Renderer->PrefilteredEnvironmentSRV();
        if (!fallback && env == nullptr)
            return true;

        Renderer&         r = *m_Ctx->Renderer;
        const ShaderMacro macro{"WATER_FALLBACK", fallback ? "1" : "0"};
        const char*       psName = fallback ? "Water surface PS (fallback)" : "Water surface PS";
        RefCntAutoPtr<IShader> vs = r.CreateShader("Water surface VS", "Water/Water.vsh", SHADER_TYPE_VERTEX);
        RefCntAutoPtr<IShader> ps = r.CreateShader(psName, "Water/Water.psh", SHADER_TYPE_PIXEL, "main", ShaderMacroArray{&macro, 1});
        if (!vs || !ps)
            return false;

        GraphicsPipelineStateCreateInfo ci;
        ci.PSODesc.Name = fallback ? "Water surface PSO (fallback)" : "Water surface PSO";
        FillCommonPSO(ci);
        ci.GraphicsPipeline.DepthStencilDesc.DepthWriteEnable = False;
        RenderTargetBlendDesc& blend = ci.GraphicsPipeline.BlendDesc.RenderTargets[0];
        blend.BlendEnable            = True;
        blend.SrcBlend               = BLEND_FACTOR_SRC_ALPHA;
        blend.DestBlend              = BLEND_FACTOR_INV_SRC_ALPHA;
        blend.BlendOp                = BLEND_OPERATION_ADD;
        blend.SrcBlendAlpha          = BLEND_FACTOR_ONE;
        blend.DestBlendAlpha         = BLEND_FACTOR_INV_SRC_ALPHA;
        blend.BlendOpAlpha           = BLEND_OPERATION_ADD;

        const LayoutElement layout[]    = {{0, 0, 2, VT_FLOAT32, False}};
        ci.GraphicsPipeline.InputLayout = {layout, _countof(layout)};

        const SamplerDesc clampLinear{FILTER_TYPE_LINEAR, FILTER_TYPE_LINEAR, FILTER_TYPE_LINEAR,
                                      TEXTURE_ADDRESS_CLAMP, TEXTURE_ADDRESS_CLAMP, TEXTURE_ADDRESS_CLAMP};
        const SamplerDesc wrapLinear{FILTER_TYPE_LINEAR, FILTER_TYPE_LINEAR, FILTER_TYPE_LINEAR,
                                     TEXTURE_ADDRESS_WRAP, TEXTURE_ADDRESS_WRAP, TEXTURE_ADDRESS_WRAP};
        const ImmutableSamplerDesc samplers[] = {
            {SHADER_TYPE_PIXEL, "g_FlowMap", clampLinear},
            {SHADER_TYPE_PIXEL, "g_NormalMap", wrapLinear},
            {SHADER_TYPE_PIXEL, "g_EnvMap", clampLinear},
        };
        ci.PSODesc.ResourceLayout.ImmutableSamplers    = samplers;
        ci.PSODesc.ResourceLayout.NumImmutableSamplers = fallback ? 2 : 3;
        ci.pVS                                         = vs;
        ci.pPS                                         = ps;

        RefCntAutoPtr<IPipelineState>& pso = m_pWaterPSO[fallback];
        m_Ctx->Device->CreateGraphicsPipelineState(ci, &pso);
        if (!Created(pso, "PSO", ci.PSODesc.Name))
            return false;
        SetStatic(pso, SHADER_TYPE_VERTEX, "WaterConstants", m_pConstants);
        SetStatic(pso, SHADER_TYPE_PIXEL, "WaterConstants", m_pConstants);
        SetStatic(pso, SHADER_TYPE_PIXEL, "g_FlowMap", m_pFlowMapSRV);
        SetStatic(pso, SHADER_TYPE_PIXEL, "g_NormalMap", m_pNormalMapSRV);
        if (!fallback)
            SetStatic(pso, SHADER_TYPE_PIXEL, "g_EnvMap", env);
        pso->CreateShaderResourceBinding(&m_pWaterSRB[fallback], true);
        return Created(m_pWaterSRB[fallback], "SRB", fallback ? "Water surface SRB (fallback)" : "Water surface SRB");
    }

    void DrawMesh(IPipelineState* pso, IShaderResourceBinding* srb, IBuffer* vb, IBuffer* ib, Uint32 indexCount)
    {
        IDeviceContext* ctx      = m_Ctx->Context;
        const Uint64    offset   = 0;
        IBuffer*        vbs[]    = {vb};
        ctx->SetPipelineState(pso);
        ctx->CommitShaderResources(srb, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
        ctx->SetVertexBuffers(0, 1, vbs, &offset, RESOURCE_STATE_TRANSITION_MODE_TRANSITION, SET_VERTEX_BUFFERS_FLAG_RESET);
        ctx->SetIndexBuffer(ib, 0, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
        ctx->DrawIndexed(DrawIndexedAttribs{indexCount, VT_UINT32, DRAW_FLAG_VERIFY_ALL});
    }

    DemoSceneContext* m_Ctx = nullptr;
    ParameterList     m_Params;
    uint32_t          m_CreatedObjects = 0;

    RefCntAutoPtr<IBuffer>                m_pConstants;
    RefCntAutoPtr<IBuffer>                m_pBasinVB, m_pBasinIB, m_pWaterVB, m_pWaterIB;
    RefCntAutoPtr<ITextureView>           m_pFlowMapSRV, m_pNormalMapSRV;
    RefCntAutoPtr<IPipelineState>         m_pBasinPSO;
    RefCntAutoPtr<IShaderResourceBinding> m_pBasinSRB;
    RefCntAutoPtr<IPipelineState>         m_pWaterPSO[2]; // [0] full, [1] fallback
    RefCntAutoPtr<IShaderResourceBinding> m_pWaterSRB[2];
    Uint32                                m_BasinIndexCount = 0, m_WaterIndexCount = 0, m_WaterVertexCount = 0;

    double m_Time = 0.0;

    float  m_FlowSpeed    = 0.6f;
    float2 m_FlowDir      = float2{1.0f, 0.0f};
    float  m_WaveStrength = 0.7f;
    float  m_NormalScale  = 0.8f;
    float4 m_WaterColor   = float4{0.04f, 0.20f, 0.22f, 1.0f};
    float  m_Transparency = 0.75f;
    float  m_Fresnel      = 1.0f;
    float  m_Foam         = 0.6f;
    bool   m_Fallback     = false;
};

} // namespace

std::unique_ptr<IDemoScene> CreateWaterScene()
{
    return std::make_unique<WaterScene>();
}
