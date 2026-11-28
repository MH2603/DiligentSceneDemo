#include "Render/GltfModelSet.h"

#include <algorithm>
#include <cmath>
#include <exception>

#include "Primitives/interface/Errors.hpp"

using namespace Diligent;

bool GltfModelSet::LoadModel(IRenderDevice* pDevice, IDeviceContext* pContext, const std::string& path, bool normalize)
{
    GltfModel entry;

    GLTF::ModelCreateInfo modelCI;
    modelCI.FileName = path.c_str();

    try
    {
        // Parses the file and creates vertex/index buffers and textures.
        entry.Model = std::make_unique<GLTF::Model>(pDevice, pContext, modelCI);
    }
    catch (const std::exception& e)
    {
        LOG_ERROR_MESSAGE("Failed to load glTF model '", path, "': ", e.what());
        return false;
    }

    entry.SceneIndex = entry.Model->DefaultSceneId >= 0 ? static_cast<Uint32>(entry.Model->DefaultSceneId) : 0;

    // glTF is right-handed (+Y up, camera looks down -Z); Diligent's view space
    // is left-handed. Mirroring Z converts handedness. The PBR renderer is
    // created with FrontCounterClockwise = true to match glTF winding.
    float4x4 rootTransform = float4x4::Scale(1, 1, -1);

    if (normalize)
    {
        entry.Model->ComputeTransforms(entry.SceneIndex, entry.Transforms);
        const BoundBox bb = entry.Model->ComputeBoundingBox(entry.SceneIndex, entry.Transforms);

        const float3 size   = bb.Max - bb.Min;
        const float  maxDim = std::max({size.x, size.y, size.z, 1e-4f});
        const float3 center = (bb.Max + bb.Min) * 0.5f;

        rootTransform = float4x4::Translation(-center) * float4x4::Scale(1.0f / maxDim) * rootTransform;
    }

    entry.RootTransform = rootTransform;
    entry.Model->ComputeTransforms(entry.SceneIndex, entry.Transforms, entry.RootTransform);
    entry.WorldBounds = entry.Model->ComputeBoundingBox(entry.SceneIndex, entry.Transforms);

    for (const GLTF::Node* node : entry.Model->Scenes[entry.SceneIndex].LinearNodes)
    {
        if (node->pMesh == nullptr)
            continue;
        for (const GLTF::Primitive& prim : node->pMesh->Primitives)
        {
            ++entry.DrawCount;
            entry.TriangleCount += (prim.HasIndices() ? prim.IndexCount : prim.VertexCount) / 3;
        }
    }

    LOG_INFO_MESSAGE("Loaded '", path, "': ", entry.Model->Meshes.size(), " meshes, ",
                     entry.Model->Materials.size(), " materials, ", entry.Model->GetTextureCount(), " textures");

    m_Models.push_back(std::move(entry));
    return true;
}

void GltfModel::SetWorldTransform(const float4x4& world)
{
    WorldTransform = world;
    Model->ComputeTransforms(SceneIndex, Transforms, RootTransform * WorldTransform);
    WorldBounds = Model->ComputeBoundingBox(SceneIndex, Transforms);
}

int GltfModel::AnimationCount() const
{
    return static_cast<int>(Model->Animations.size());
}

float GltfModel::AnimationDuration(int index) const
{
    if (index < 0 || index >= AnimationCount())
        return 0;
    const GLTF::Animation& a = Model->Animations[index];
    return a.End > a.Start ? a.End - a.Start : 0;
}

void GltfModel::Animate(int index, float time)
{
    if (index < 0 || index >= AnimationCount())
    {
        Model->ComputeTransforms(SceneIndex, Transforms, RootTransform * WorldTransform);
        return;
    }
    const GLTF::Animation& a        = Model->Animations[index];
    const float            duration = AnimationDuration(index);
    float                  t        = duration > 0 ? std::fmod(time, duration) : 0;
    if (t < 0)
        t += duration;
    Model->ComputeTransforms(SceneIndex, Transforms, RootTransform * WorldTransform, index, a.Start + t);
}

BoundBox GltfModelSet::Bounds() const
{
    if (m_Models.empty())
        return BoundBox{float3{-0.5f, -0.5f, -0.5f}, float3{0.5f, 0.5f, 0.5f}};

    BoundBox result = m_Models.front().WorldBounds;
    for (const GltfModel& m : m_Models)
    {
        result.Min = Diligent::min(result.Min, m.WorldBounds.Min);
        result.Max = Diligent::max(result.Max, m.WorldBounds.Max);
    }
    return result;
}
