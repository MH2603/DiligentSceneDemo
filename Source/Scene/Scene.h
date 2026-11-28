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

// One glTF model placed in the scene.
struct SceneModel
{
    std::unique_ptr<Diligent::GLTF::Model> Model;
    Diligent::GLTF::ModelTransforms        Transforms;   // node matrices, root transform applied
    Diligent::float4x4                     RootTransform = Diligent::float4x4::Identity();
    Diligent::BoundBox                     WorldBounds{};
    Diligent::Uint32                       SceneIndex = 0;

    // GPU bindings (SRBs) created by the Renderer for this model. SRBs hold
    // their own references to the textures/buffers they bind.
    Diligent::GLTF_PBR_Renderer::ModelResourceBindings Bindings;
};

// A static scene: a list of glTF models. Owns their CPU and GPU data.
class Scene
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

    std::vector<SceneModel>&       Models() { return m_Models; }
    const std::vector<SceneModel>& Models() const { return m_Models; }

    // Union of all model bounds in world space.
    Diligent::BoundBox Bounds() const;

private:
    std::vector<SceneModel> m_Models;
};
