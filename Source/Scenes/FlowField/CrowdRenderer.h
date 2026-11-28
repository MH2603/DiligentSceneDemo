#pragma once

#include <vector>

#include "Render/GltfModelSet.h"
#include "Scenes/FlowField/FlowFieldCommon.h"

struct DemoSceneContext;
struct FrameStats;

// Draws many animated copies of one skinned glTF character in a single
// instanced draw call (spec §5.4 "Shared Animation Data + GPU Skinning").
//
// At load, every joint's final matrix (skin * mesh node * normalization) is
// sampled for each frame of clip 0 at BakeFps and stored in an RGBA32F texture
// (3 texels = 3 matrix columns per joint, one row per frame). The vertex
// shader fetches and blends them per instance with the instance's own
// animation time, so mesh, material, skeleton and animation are shared by all
// agents. Only Load() is used on the texture: no filtering of float textures,
// no storage buffers — works on GL 4.1 / WebGL 2.
class CrowdRenderer
{
public:
    static constexpr float BakeFps = 60.0f;

    bool Initialize(DemoSceneContext& ctx, const char* modelPath, float agentHeight);

    // Uploads instances and draws them (one draw call). skinning=false draws the
    // bind pose with a non-skinned pipeline (for the animation on/off experiment).
    void Draw(const std::vector<FlowFieldDraw::AgentInstance>& instances, bool skinning, Diligent::IBuffer* pConstants, FrameStats& stats);

    // Values for the shared constant buffer.
    void FillConstants(FlowFieldDraw::Constants& c, float agentScale, float animLodDistance) const;

    // Reference model posed with the same normalization, for validation against
    // the shared PBR skinning path (Renderer::DrawGltf).
    GltfModelSet& ReferenceModel() { return m_Model; }

    float ClipDuration() const { return m_Duration; }
    int   JointCount() const { return m_JointCount; }
    int   FrameCount() const { return m_FrameCount; }
    float AgentHeight() const { return m_Height; }

private:
    bool BakeAnimation(DemoSceneContext& ctx);
    bool CreatePipelines(DemoSceneContext& ctx);
    void EnsureInstanceCapacity(size_t count);

    DemoSceneContext* m_Ctx = nullptr;
    GltfModelSet      m_Model;
    const Diligent::GLTF::Node*      m_MeshNode = nullptr;
    const Diligent::GLTF::Primitive* m_Primitive = nullptr;

    float m_Duration   = 0;
    int   m_JointCount = 0;
    int   m_FrameCount = 0;
    float m_Height     = 1.0f;
    Diligent::float4x4 m_BindTransform = Diligent::float4x4::Identity(); // mesh node * normalization, bind pose

    Diligent::RefCntAutoPtr<Diligent::ITexture>               m_pJointTex;
    Diligent::RefCntAutoPtr<Diligent::IPipelineState>         m_pPSO[2]; // [0] static, [1] skinned
    Diligent::RefCntAutoPtr<Diligent::IShaderResourceBinding> m_pSRB[2];
    Diligent::RefCntAutoPtr<Diligent::IBuffer>                m_pInstances;
    size_t                                                    m_InstanceCapacity = 0;
};
