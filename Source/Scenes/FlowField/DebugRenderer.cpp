#include "Scenes/FlowField/DebugRenderer.h"

#include <algorithm>

#include "Graphics/GraphicsEngine/interface/DeviceContext.h"
#include "Graphics/GraphicsEngine/interface/RenderDevice.h"
#include "Graphics/GraphicsEngine/interface/Texture.h"
#include "Graphics/GraphicsTools/interface/MapHelper.hpp"
#include "Primitives/interface/Errors.hpp"
#include "Render/Renderer.h"
#include "Scenes/Common/DemoSceneContext.h"
#include "Scenes/Common/SceneTypes.h"

using namespace Diligent;
using namespace FlowFieldDraw;

namespace
{

struct BoxVertex
{
    float3 Pos;
    float3 Normal;
};

// Unit box: x,z in [-0.5, 0.5], y in [0, 1]; 4 vertices per face for flat normals.
void MakeBox(std::vector<BoxVertex>& v, std::vector<Uint32>& idx)
{
    const float3 n[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    for (const float3& f : n)
    {
        // Two axes spanning the face.
        const float3 u = std::abs(f.y) > 0.5f ? float3{1, 0, 0} : float3{0, 1, 0};
        const float3 w = cross(f, u);
        const Uint32 base = static_cast<Uint32>(v.size());
        for (int i = 0; i < 4; ++i)
        {
            const float su = (i == 1 || i == 2) ? 0.5f : -0.5f;
            const float sw = (i >= 2) ? 0.5f : -0.5f;
            float3      p  = f * 0.5f + u * su + w * sw; // [-0.5, 0.5]^3
            p.y += 0.5f;                                 // y in [0, 1]
            v.push_back({p, f});
        }
        for (Uint32 i : {0u, 1u, 2u, 0u, 2u, 3u})
            idx.push_back(base + i);
    }
}

} // namespace

bool DebugRenderer::Initialize(DemoSceneContext& ctx, IBuffer* pConstants)
{
    m_Ctx                   = &ctx;
    Renderer&            r  = *ctx.Renderer;
    const SwapChainDesc& sc = r.SwapChainDescription();

    // ---- Ground -------------------------------------------------------------
    {
        RefCntAutoPtr<IShader> pVS = r.CreateShader("Ground VS", "FlowField/Ground.vsh", SHADER_TYPE_VERTEX);
        RefCntAutoPtr<IShader> pPS = r.CreateShader("Ground PS", "FlowField/Ground.psh", SHADER_TYPE_PIXEL);
        if (!pVS || !pPS)
            return false;
        GraphicsPipelineStateCreateInfo ci;
        ci.PSODesc.Name                               = "FlowField ground PSO";
        ci.GraphicsPipeline.NumRenderTargets          = 1;
        ci.GraphicsPipeline.RTVFormats[0]             = sc.ColorBufferFormat;
        ci.GraphicsPipeline.DSVFormat                 = sc.DepthBufferFormat;
        ci.GraphicsPipeline.PrimitiveTopology         = PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
        ci.GraphicsPipeline.RasterizerDesc.CullMode   = CULL_MODE_NONE;
        ci.pVS                                        = pVS;
        ci.pPS                                        = pPS;
        ci.PSODesc.ResourceLayout.DefaultVariableType = SHADER_RESOURCE_VARIABLE_TYPE_STATIC;
        const ShaderResourceVariableDesc vars[]       = {{SHADER_TYPE_PIXEL, "g_GridTex", SHADER_RESOURCE_VARIABLE_TYPE_MUTABLE}};
        ci.PSODesc.ResourceLayout.Variables           = vars;
        ci.PSODesc.ResourceLayout.NumVariables        = _countof(vars);
        const SamplerDesc          point{FILTER_TYPE_POINT, FILTER_TYPE_POINT, FILTER_TYPE_POINT, TEXTURE_ADDRESS_CLAMP, TEXTURE_ADDRESS_CLAMP, TEXTURE_ADDRESS_CLAMP};
        const ImmutableSamplerDesc samplers[] = {{SHADER_TYPE_PIXEL, "g_GridTex", point}};
        ci.PSODesc.ResourceLayout.ImmutableSamplers    = samplers;
        ci.PSODesc.ResourceLayout.NumImmutableSamplers = _countof(samplers);
        r.Device()->CreateGraphicsPipelineState(ci, &m_pGroundPSO);
        if (!m_pGroundPSO)
            return false;
        m_pGroundPSO->GetStaticVariableByName(SHADER_TYPE_VERTEX, "FFConstants")->Set(pConstants);
        m_pGroundPSO->GetStaticVariableByName(SHADER_TYPE_PIXEL, "FFConstants")->Set(pConstants);
        m_pGroundPSO->CreateShaderResourceBinding(&m_pGroundSRB, true);
    }

    // ---- Boxes --------------------------------------------------------------
    {
        RefCntAutoPtr<IShader> pVS = r.CreateShader("Box VS", "FlowField/Box.vsh", SHADER_TYPE_VERTEX);
        RefCntAutoPtr<IShader> pPS = r.CreateShader("Box PS", "FlowField/Box.psh", SHADER_TYPE_PIXEL);
        if (!pVS || !pPS)
            return false;
        const LayoutElement layout[] = {
            {0, 0, 3, VT_FLOAT32, False},
            {1, 0, 3, VT_FLOAT32, False},
            {2, 1, 4, VT_FLOAT32, False, INPUT_ELEMENT_FREQUENCY_PER_INSTANCE},
            {3, 1, 4, VT_FLOAT32, False, INPUT_ELEMENT_FREQUENCY_PER_INSTANCE},
            {4, 1, 4, VT_FLOAT32, False, INPUT_ELEMENT_FREQUENCY_PER_INSTANCE},
        };
        GraphicsPipelineStateCreateInfo ci;
        ci.PSODesc.Name                               = "FlowField box PSO";
        ci.GraphicsPipeline.NumRenderTargets          = 1;
        ci.GraphicsPipeline.RTVFormats[0]             = sc.ColorBufferFormat;
        ci.GraphicsPipeline.DSVFormat                 = sc.DepthBufferFormat;
        ci.GraphicsPipeline.PrimitiveTopology         = PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        ci.GraphicsPipeline.RasterizerDesc.CullMode   = CULL_MODE_NONE;
        ci.GraphicsPipeline.InputLayout.LayoutElements = layout;
        ci.GraphicsPipeline.InputLayout.NumElements    = _countof(layout);
        ci.pVS                                        = pVS;
        ci.pPS                                        = pPS;
        ci.PSODesc.ResourceLayout.DefaultVariableType = SHADER_RESOURCE_VARIABLE_TYPE_STATIC;
        r.Device()->CreateGraphicsPipelineState(ci, &m_pBoxPSO);
        if (!m_pBoxPSO)
            return false;
        m_pBoxPSO->GetStaticVariableByName(SHADER_TYPE_VERTEX, "FFConstants")->Set(pConstants);
        m_pBoxPSO->GetStaticVariableByName(SHADER_TYPE_PIXEL, "FFConstants")->Set(pConstants);
        m_pBoxPSO->CreateShaderResourceBinding(&m_pBoxSRB, true);

        std::vector<BoxVertex> verts;
        std::vector<Uint32>    idx;
        MakeBox(verts, idx);
        BufferDesc vb{"Box VB", verts.size() * sizeof(BoxVertex), BIND_VERTEX_BUFFER, USAGE_IMMUTABLE};
        BufferData vbData{verts.data(), vb.Size};
        r.Device()->CreateBuffer(vb, &vbData, &m_pBoxVB);
        BufferDesc ib{"Box IB", idx.size() * sizeof(Uint32), BIND_INDEX_BUFFER, USAGE_IMMUTABLE};
        BufferData ibData{idx.data(), ib.Size};
        r.Device()->CreateBuffer(ib, &ibData, &m_pBoxIB);
        if (!m_pBoxVB || !m_pBoxIB)
            return false;
    }
    return true;
}

void DebugRenderer::SetGroundTexture(int width, int height, const std::vector<uint32_t>& rgba)
{
    if (!m_pGroundTex || width != m_TexW || height != m_TexH)
    {
        TextureDesc desc;
        desc.Name      = "FlowField grid texture";
        desc.Type      = RESOURCE_DIM_TEX_2D;
        desc.Width     = static_cast<Uint32>(width);
        desc.Height    = static_cast<Uint32>(height);
        desc.Format    = TEX_FORMAT_RGBA8_UNORM; // linear values
        desc.Usage     = USAGE_DEFAULT;
        desc.BindFlags = BIND_SHADER_RESOURCE;
        m_pGroundTex.Release();
        m_Ctx->Device->CreateTexture(desc, nullptr, &m_pGroundTex);
        m_TexW = width;
        m_TexH = height;
        m_pGroundSRB->GetVariableByName(SHADER_TYPE_PIXEL, "g_GridTex")->Set(m_pGroundTex->GetDefaultView(TEXTURE_VIEW_SHADER_RESOURCE));
        LOG_INFO_MESSAGE("FlowField: grid texture ", width, "x", height);
    }
    TextureSubResData sub{rgba.data(), static_cast<Uint64>(width) * 4};
    Box               box{0, static_cast<Uint32>(width), 0, static_cast<Uint32>(height)};
    m_Ctx->Context->UpdateTexture(m_pGroundTex, 0, 0, box, sub, RESOURCE_STATE_TRANSITION_MODE_NONE, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
}

void DebugRenderer::SetStaticBoxes(const std::vector<BoxInstance>& boxes)
{
    m_StaticCount = boxes.size();
    if (boxes.empty())
        return;
    if (boxes.size() > m_StaticCapacity)
    {
        m_StaticCapacity = std::max(boxes.size(), m_StaticCapacity * 3 / 2);
        BufferDesc desc{"FlowField static boxes", m_StaticCapacity * sizeof(BoxInstance), BIND_VERTEX_BUFFER, USAGE_DEFAULT};
        m_pStaticBoxes.Release();
        m_Ctx->Device->CreateBuffer(desc, nullptr, &m_pStaticBoxes);
        LOG_INFO_MESSAGE("FlowField: static box buffer capacity ", m_StaticCapacity);
    }
    m_Ctx->Context->UpdateBuffer(m_pStaticBoxes, 0, boxes.size() * sizeof(BoxInstance), boxes.data(), RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
}

void DebugRenderer::DrawGround(FrameStats& stats)
{
    if (!m_pGroundTex)
        return;
    IDeviceContext* ctx = m_Ctx->Context;
    ctx->SetPipelineState(m_pGroundPSO);
    ctx->CommitShaderResources(m_pGroundSRB, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
    ctx->Draw(DrawAttribs{4, DRAW_FLAG_VERIFY_ALL});
    stats.DrawCalls += 1;
    stats.Triangles += 2;
    stats.Instances += 1;
}

void DebugRenderer::DrawStaticBoxes(FrameStats& stats)
{
    DrawBoxes(m_pStaticBoxes, m_StaticCount, stats);
}

void DebugRenderer::DrawDynamicBoxes(const std::vector<BoxInstance>& boxes, FrameStats& stats)
{
    if (boxes.empty())
        return;
    if (boxes.size() > m_DynamicCapacity)
    {
        m_DynamicCapacity = std::max(boxes.size(), std::max<size_t>(m_DynamicCapacity * 3 / 2, 1024));
        BufferDesc desc{"FlowField dynamic boxes", m_DynamicCapacity * sizeof(BoxInstance), BIND_VERTEX_BUFFER, USAGE_DYNAMIC, CPU_ACCESS_WRITE};
        m_pDynamicBoxes.Release();
        m_Ctx->Device->CreateBuffer(desc, nullptr, &m_pDynamicBoxes);
        LOG_INFO_MESSAGE("FlowField: dynamic box buffer capacity ", m_DynamicCapacity);
    }
    {
        MapHelper<BoxInstance> map{m_Ctx->Context, m_pDynamicBoxes, MAP_WRITE, MAP_FLAG_DISCARD};
        std::copy(boxes.begin(), boxes.end(), static_cast<BoxInstance*>(map));
    }
    DrawBoxes(m_pDynamicBoxes, boxes.size(), stats);
}

void DebugRenderer::DrawBoxes(IBuffer* pInstances, size_t count, FrameStats& stats)
{
    if (count == 0 || pInstances == nullptr)
        return;
    IDeviceContext* ctx       = m_Ctx->Context;
    IBuffer*        vbs[]     = {m_pBoxVB, pInstances};
    const Uint64    offsets[] = {0, 0};
    ctx->SetVertexBuffers(0, 2, vbs, offsets, RESOURCE_STATE_TRANSITION_MODE_TRANSITION, SET_VERTEX_BUFFERS_FLAG_RESET);
    ctx->SetIndexBuffer(m_pBoxIB, 0, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
    ctx->SetPipelineState(m_pBoxPSO);
    ctx->CommitShaderResources(m_pBoxSRB, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
    ctx->DrawIndexed(DrawIndexedAttribs{36, VT_UINT32, DRAW_FLAG_VERIFY_ALL, static_cast<Uint32>(count)});
    stats.DrawCalls += 1;
    stats.Triangles += 12 * count;
    stats.Instances += count;
}
