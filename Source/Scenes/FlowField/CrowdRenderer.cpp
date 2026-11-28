#include "Scenes/FlowField/CrowdRenderer.h"

#include <algorithm>
#include <cmath>

#include "Graphics/GraphicsAccessories/interface/GraphicsAccessories.hpp"
#include "Graphics/GraphicsEngine/interface/DeviceContext.h"
#include "Graphics/GraphicsEngine/interface/RenderDevice.h"
#include "Graphics/GraphicsTools/interface/MapHelper.hpp"
#include "Primitives/interface/Errors.hpp"
#include "Render/Renderer.h"
#include "Scenes/Common/DemoSceneContext.h"
#include "Scenes/Common/SceneTypes.h"

using namespace Diligent;
using namespace FlowFieldDraw;

namespace
{
// Column k of a row-major float4x4 (row-vector math: p' = p * M, so p'.k = dot(p, column k)).
float4 Column(const float4x4& m, int k)
{
    return float4{m.m[0][k], m.m[1][k], m.m[2][k], m.m[3][k]};
}
} // namespace

bool CrowdRenderer::Initialize(DemoSceneContext& ctx, const char* modelPath, float agentHeight)
{
    m_Ctx    = &ctx;
    m_Height = agentHeight;
    if (!ctx.Caps->RGBA32FSampled)
    {
        LOG_ERROR_MESSAGE("CrowdRenderer: RGBA32F textures are not supported; instanced skinning unavailable");
        return false;
    }
    // Real-size model (no unit-cube normalization): we normalize to agentHeight ourselves.
    if (!m_Model.LoadModel(ctx.Device, ctx.Context, ctx.AssetPath(modelPath), false))
        return false;
    ctx.Renderer->PrepareModel(m_Model.Models().front()); // for the PBR reference (validation)

    return BakeAnimation(ctx) && CreatePipelines(ctx);
}

bool CrowdRenderer::BakeAnimation(DemoSceneContext& ctx)
{
    GltfModel&         gm    = m_Model.Models().front();
    const GLTF::Model& model = *gm.Model;

    for (const GLTF::Node* node : model.Scenes[gm.SceneIndex].LinearNodes)
        if (node->pMesh != nullptr && node->pSkin != nullptr && node->SkinTransformsIndex >= 0)
        {
            m_MeshNode = node;
            break;
        }
    if (m_MeshNode == nullptr || m_MeshNode->pMesh->Primitives.empty() || gm.AnimationCount() == 0)
    {
        LOG_ERROR_MESSAGE("CrowdRenderer: model needs a skinned mesh and an animation");
        return false;
    }
    if (m_MeshNode->pMesh->Primitives.size() > 1)
        LOG_WARNING_MESSAGE("CrowdRenderer: only the first primitive of the skinned mesh is drawn");
    m_Primitive  = &m_MeshNode->pMesh->Primitives.front();
    m_JointCount = static_cast<int>(m_MeshNode->pSkin->Joints.size());
    m_Duration   = gm.AnimationDuration(0);

    // Normalization: feet at y = 0, centered on the origin, height = m_Height (bind-pose bounds).
    const BoundBox bb     = gm.WorldBounds;
    const float    height = std::max(bb.Max.y - bb.Min.y, 1e-4f);
    const float3   center = (bb.Min + bb.Max) * 0.5f;
    gm.SetWorldTransform(float4x4::Translation(-center.x, -bb.Min.y, -center.z) * float4x4::Scale(m_Height / height));

    // Bake: final matrix per joint = jointMatrix * meshNodeGlobal (the normalization is part of
    // the node's global matrix; the joint matrices are relative to the mesh node).
    m_FrameCount = std::max(1, static_cast<int>(std::lround(m_Duration * BakeFps)));
    const int          width = m_JointCount * 3;
    std::vector<float4> texels(static_cast<size_t>(width) * m_FrameCount);
    for (int f = 0; f < m_FrameCount; ++f)
    {
        gm.Animate(0, static_cast<float>(f) / BakeFps);
        const float4x4&              node   = gm.Transforms.NodeGlobalMatrices[m_MeshNode->Index];
        const std::vector<float4x4>& joints = gm.Transforms.Skins[m_MeshNode->SkinTransformsIndex].JointMatrices;
        for (int j = 0; j < m_JointCount; ++j)
        {
            const float4x4 m = joints[j] * node;
            for (int k = 0; k < 3; ++k)
                texels[static_cast<size_t>(f) * width + j * 3 + k] = Column(m, k);
        }
    }

    // Static path: bind pose (no animation) uses joint 0's final matrix as a rigid transform.
    gm.Animate(-1, 0);
    m_BindTransform = gm.Transforms.Skins[m_MeshNode->SkinTransformsIndex].JointMatrices[0] *
        gm.Transforms.NodeGlobalMatrices[m_MeshNode->Index];

    TextureDesc desc;
    desc.Name      = "Crowd joint matrices";
    desc.Type      = RESOURCE_DIM_TEX_2D;
    desc.Width     = static_cast<Uint32>(width);
    desc.Height    = static_cast<Uint32>(m_FrameCount);
    desc.Format    = TEX_FORMAT_RGBA32_FLOAT;
    desc.Usage     = USAGE_IMMUTABLE;
    desc.BindFlags = BIND_SHADER_RESOURCE;
    TextureSubResData sub{texels.data(), static_cast<Uint64>(width) * sizeof(float4)};
    TextureData       data{&sub, 1};
    ctx.Device->CreateTexture(desc, &data, &m_pJointTex);
    if (!m_pJointTex)
        return false;
    LOG_INFO_MESSAGE("CrowdRenderer: baked ", m_FrameCount, " frames x ", m_JointCount, " joints (",
                     width, "x", m_FrameCount, " RGBA32F, ", texels.size() * sizeof(float4) / 1024, " KB), clip ", m_Duration, " s");
    return true;
}

bool CrowdRenderer::CreatePipelines(DemoSceneContext& ctx)
{
    const GLTF::Model& model = *m_Model.Models().front().Model;

    // Base color texture of the primitive's material.
    ITextureView* pBaseColor = nullptr;
    bool          decode     = false;
    bool          isArray    = false;
    if (m_Primitive->MaterialId < model.Materials.size())
    {
        const int attrib = model.GetTextureAttributeIndex(GLTF::BaseColorTextureName);
        const int texId  = attrib >= 0 ? model.Materials[m_Primitive->MaterialId].GetTextureId(static_cast<Uint32>(attrib)) : -1;
        if (texId >= 0)
            if (ITexture* pTex = model.GetTexture(static_cast<Uint32>(texId)))
            {
                pBaseColor = pTex->GetDefaultView(TEXTURE_VIEW_SHADER_RESOURCE);
                decode     = !IsSRGBFormat(pBaseColor->GetDesc().Format);
                isArray    = pBaseColor->GetDesc().TextureDim == RESOURCE_DIM_TEX_2D_ARRAY;
            }
    }
    if (pBaseColor == nullptr)
    {
        LOG_ERROR_MESSAGE("CrowdRenderer: model has no base color texture");
        return false;
    }

    const SwapChainDesc& sc = ctx.Renderer->SwapChainDescription();
    for (int skinned = 0; skinned < 2; ++skinned)
    {
        ShaderMacro            vsMacro{"SKINNING", skinned ? "1" : "0"};
        const ShaderMacro      psMacros[] = {{"BASECOLOR_NEEDS_DECODE", decode ? "1" : "0"}, {"BASECOLOR_IS_ARRAY", isArray ? "1" : "0"}};
        RefCntAutoPtr<IShader> pVS = ctx.Renderer->CreateShader("Agent VS", "FlowField/Agent.vsh", SHADER_TYPE_VERTEX, "main", {&vsMacro, 1});
        RefCntAutoPtr<IShader> pPS = ctx.Renderer->CreateShader("Agent PS", "FlowField/Agent.psh", SHADER_TYPE_PIXEL, "main", {psMacros, 2});
        if (!pVS || !pPS)
            return false;

        // Slot 0/1: the glTF model's own vertex buffers (pos/normal/uv0, joints/weights);
        // slot 2: per-instance data.
        const LayoutElement layout[] = {
            {0, 0, 3, VT_FLOAT32, False},
            {1, 0, 3, VT_FLOAT32, False},
            {2, 0, 2, VT_FLOAT32, False},
            {3, 1, 4, VT_FLOAT32, False},
            {4, 1, 4, VT_FLOAT32, False},
            {5, 2, 4, VT_FLOAT32, False, INPUT_ELEMENT_FREQUENCY_PER_INSTANCE},
            {6, 2, 4, VT_FLOAT32, False, INPUT_ELEMENT_FREQUENCY_PER_INSTANCE},
        };

        GraphicsPipelineStateCreateInfo ci;
        ci.PSODesc.Name                                  = skinned ? "Crowd skinned PSO" : "Crowd static PSO";
        ci.GraphicsPipeline.NumRenderTargets             = 1;
        ci.GraphicsPipeline.RTVFormats[0]                = sc.ColorBufferFormat;
        ci.GraphicsPipeline.DSVFormat                    = sc.DepthBufferFormat;
        ci.GraphicsPipeline.PrimitiveTopology            = PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        ci.GraphicsPipeline.RasterizerDesc.CullMode      = CULL_MODE_NONE; // mirrored glTF winding; cheap enough for a demo
        ci.GraphicsPipeline.InputLayout.LayoutElements   = layout;
        ci.GraphicsPipeline.InputLayout.NumElements      = _countof(layout);
        ci.pVS                                           = pVS;
        ci.pPS                                           = pPS;
        ci.PSODesc.ResourceLayout.DefaultVariableType    = SHADER_RESOURCE_VARIABLE_TYPE_STATIC;

        const SamplerDesc          pointClamp{FILTER_TYPE_POINT, FILTER_TYPE_POINT, FILTER_TYPE_POINT, TEXTURE_ADDRESS_CLAMP, TEXTURE_ADDRESS_CLAMP, TEXTURE_ADDRESS_CLAMP};
        const SamplerDesc          linearWrap{FILTER_TYPE_LINEAR, FILTER_TYPE_LINEAR, FILTER_TYPE_LINEAR, TEXTURE_ADDRESS_WRAP, TEXTURE_ADDRESS_WRAP, TEXTURE_ADDRESS_WRAP};
        const ImmutableSamplerDesc samplers[] = {{SHADER_TYPE_VERTEX, "g_JointTex", pointClamp}, {SHADER_TYPE_PIXEL, "g_BaseColor", linearWrap}};
        ci.PSODesc.ResourceLayout.ImmutableSamplers    = samplers;
        ci.PSODesc.ResourceLayout.NumImmutableSamplers = _countof(samplers);

        ctx.Device->CreateGraphicsPipelineState(ci, &m_pPSO[skinned]);
        if (!m_pPSO[skinned])
            return false;
        if (skinned)
            m_pPSO[skinned]->GetStaticVariableByName(SHADER_TYPE_VERTEX, "g_JointTex")->Set(m_pJointTex->GetDefaultView(TEXTURE_VIEW_SHADER_RESOURCE));
        m_pPSO[skinned]->GetStaticVariableByName(SHADER_TYPE_PIXEL, "g_BaseColor")->Set(pBaseColor);
        LOG_INFO_MESSAGE("CrowdRenderer: created ", ci.PSODesc.Name);
    }
    return true;
}

void CrowdRenderer::FillConstants(Constants& c, float agentScale, float animLodDistance) const
{
    // glTF characters face +Z; after the glTF->Diligent Z mirror they face -Z. Agent
    // heading 0 means "moving toward +Z", so turn the model around.
    c.Anim    = float4{BakeFps, static_cast<float>(m_FrameCount), static_cast<float>(m_JointCount), PI_F};
    c.Agent   = float4{agentScale, animLodDistance, 0, 0};
    c.Static0 = Column(m_BindTransform, 0);
    c.Static1 = Column(m_BindTransform, 1);
    c.Static2 = Column(m_BindTransform, 2);
}

void CrowdRenderer::EnsureInstanceCapacity(size_t count)
{
    if (count <= m_InstanceCapacity && m_pInstances)
        return;
    // Grow geometrically; never shrink (bounded by the largest agent count used).
    m_InstanceCapacity = std::max<size_t>(count, std::max<size_t>(m_InstanceCapacity * 3 / 2, 1024));
    BufferDesc desc;
    desc.Name           = "Crowd instances";
    desc.Size           = m_InstanceCapacity * sizeof(AgentInstance);
    desc.Usage          = USAGE_DYNAMIC;
    desc.BindFlags      = BIND_VERTEX_BUFFER;
    desc.CPUAccessFlags = CPU_ACCESS_WRITE;
    m_pInstances.Release();
    m_Ctx->Device->CreateBuffer(desc, nullptr, &m_pInstances);
    LOG_INFO_MESSAGE("CrowdRenderer: instance buffer capacity ", m_InstanceCapacity);
}

void CrowdRenderer::Draw(const std::vector<AgentInstance>& instances, bool skinning, IBuffer* pConstants, FrameStats& stats)
{
    if (instances.empty())
        return;
    const int idx = skinning ? 1 : 0;
    if (!m_pSRB[idx])
    {
        m_pPSO[idx]->GetStaticVariableByName(SHADER_TYPE_VERTEX, "FFConstants")->Set(pConstants);
        if (IShaderResourceVariable* v = m_pPSO[idx]->GetStaticVariableByName(SHADER_TYPE_PIXEL, "FFConstants"))
            v->Set(pConstants);
        m_pPSO[idx]->CreateShaderResourceBinding(&m_pSRB[idx], true);
    }

    EnsureInstanceCapacity(instances.size());
    IDeviceContext* ctx = m_Ctx->Context;
    {
        MapHelper<AgentInstance> map{ctx, m_pInstances, MAP_WRITE, MAP_FLAG_DISCARD};
        std::copy(instances.begin(), instances.end(), static_cast<AgentInstance*>(map));
    }

    const GLTF::Model& model    = *m_Model.Models().front().Model;
    IBuffer*           vbs[]    = {model.GetVertexBuffer(0), model.GetVertexBuffer(1), m_pInstances};
    const Uint64       offsets[] = {0, 0, 0};
    ctx->SetVertexBuffers(0, 3, vbs, offsets, RESOURCE_STATE_TRANSITION_MODE_TRANSITION, SET_VERTEX_BUFFERS_FLAG_RESET);
    ctx->SetIndexBuffer(model.GetIndexBuffer(), 0, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
    ctx->SetPipelineState(m_pPSO[idx]);
    ctx->CommitShaderResources(m_pSRB[idx], RESOURCE_STATE_TRANSITION_MODE_TRANSITION);

    DrawIndexedAttribs draw{m_Primitive->IndexCount, VT_UINT32, DRAW_FLAG_VERIFY_ALL, static_cast<Uint32>(instances.size())};
    draw.FirstIndexLocation = m_Primitive->FirstIndex + model.GetFirstIndexLocation();
    draw.BaseVertex         = model.GetBaseVertex();
    ctx->DrawIndexed(draw);

    stats.DrawCalls += 1;
    stats.Instances += instances.size();
    stats.Triangles += static_cast<Uint64>(m_Primitive->IndexCount / 3) * instances.size();
}
