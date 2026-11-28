#pragma once

#include <memory>
#include <string>
#include <vector>

#include "AssetLoader/interface/GLTFLoader.hpp"
#include "PBR/interface/GLTF_PBR_Renderer.hpp"

namespace Diligent
{
struct IRenderDevice;
struct IDeviceContext;
} // namespace Diligent

// One glTF model placed in the world.
struct GltfModel
{
    std::unique_ptr<Diligent::GLTF::Model> Model;
    Diligent::GLTF::ModelTransforms        Transforms;   // node matrices, root transform applied
    Diligent::float4x4                     RootTransform = Diligent::float4x4::Identity();
    Diligent::BoundBox                     WorldBounds{};
    Diligent::Uint32                       SceneIndex = 0;

    // GPU bindings (SRBs) created by the Renderer for this model. SRBs hold
    // their own references to the textures/buffers they bind.
    Diligent::GLTF_PBR_Renderer::ModelResourceBindings Bindings;

    // Per-frame submission cost of this model (one draw per primitive), for FrameStats.
    Diligent::Uint32 DrawCount     = 0;
    Diligent::Uint64 TriangleCount = 0;

    Diligent::float4x4 WorldTransform = Diligent::float4x4::Identity(); // applied after RootTransform

    // Recomputes node transforms with an extra world transform applied after the
    // root transform (e.g. a user-controlled rotation). Updates WorldBounds.
    void SetWorldTransform(const Diligent::float4x4& world);

    // Poses the model at `time` seconds of animation `index` (wrapped to the clip),
    // including skin joint matrices. index < 0 = bind pose. Bounds are not updated
    // (they would change every frame; use the bind-pose bounds for framing).
    void Animate(int index, float time);

    int   AnimationCount() const;
    float AnimationDuration(int index) const; // End - Start, seconds
};

// A list of glTF models drawn with the shared PBR renderer (Renderer::DrawGltf).
// Owns their CPU and GPU data. Used by scenes; knows nothing about them.
class GltfModelSet
{
public:
    // Loads a glTF 2.0 file (.gltf / .glb). On success the model is appended.
    // If normalize is true, the model is centered at the origin and scaled to
    // fit in a unit cube (handy for arbitrary downloaded assets).
    bool LoadModel(Diligent::IRenderDevice*  pDevice,
                   Diligent::IDeviceContext* pContext,
                   const std::string&        path,
                   bool                      normalize = true);

    void Clear() { m_Models.clear(); }

    std::vector<GltfModel>&       Models() { return m_Models; }
    const std::vector<GltfModel>& Models() const { return m_Models; }

    // Union of all model bounds in world space.
    Diligent::BoundBox Bounds() const;

private:
    std::vector<GltfModel> m_Models;
};
