// Scene 01: glTF PBR model (DamagedHelmet by default) with the shared PBR renderer.
// The original single-scene behaviour of the viewer, now as a scene.

#include <cmath>
#include <vector>

#include "Camera/OrbitCamera.h"
#include "Render/GltfModelSet.h"
#include "Render/Renderer.h"
#include "Scenes/Common/DemoSceneContext.h"
#include "Scenes/Common/IDemoScene.h"
#include "Scenes/SceneFactories.h"

using namespace Diligent;

namespace
{

class HelmetScene final : public IDemoScene
{
public:
    explicit HelmetScene(std::string modelPath) :
        m_ModelPath{std::move(modelPath)}
    {
        m_Params.Float("metallic", "Metallic x", m_MetallicScale, 0.0f, 2.0f, [this] { m_MaterialsDirty = true; })
            .Float("roughness", "Roughness x", m_RoughnessScale, 0.0f, 2.0f, [this] { m_MaterialsDirty = true; })
            .Float("light", "Light intensity", m_Lighting.Intensity, 0.0f, 10.0f)
            .Float("env", "Environment intensity", m_Lighting.IBLScale, 0.0f, 3.0f)
            .Float("rotation", "Model rotation (deg)", m_RotationDeg, -180.0f, 180.0f, [this] { m_TransformDirty = true; });
        // "Reset camera" is a global control in the app panel (applies to every scene).
    }

    bool Initialize(DemoSceneContext& ctx) override
    {
        m_Ctx = &ctx;
        const std::string path = m_ModelPath.empty() ? ctx.AssetPath("Models/DamagedHelmet/DamagedHelmet.gltf") : m_ModelPath;
        if (!m_Models.LoadModel(ctx.Device, ctx.Context, path))
            return false;
        for (GltfModel& model : m_Models.Models())
        {
            ctx.Renderer->PrepareModel(model);
            for (const GLTF::Material& mat : model.Model->Materials)
                m_OriginalFactors.push_back({mat.Attribs.MetallicFactor, mat.Attribs.RoughnessFactor});
        }
        return true;
    }

    void OnEnter() override
    {
        // Frame the model: orbit around its center at a distance that fits it.
        const BoundBox bounds = m_Models.Bounds();
        const float    radius = length(bounds.Max - bounds.Min) * 0.5f;
        OrbitCamera&   cam    = *m_Ctx->Camera;
        cam.SetTarget((bounds.Min + bounds.Max) * 0.5f);
        cam.SetDistanceRange(radius * 0.2f, radius * 20.0f);
        cam.SetDefaultDistance(radius * 2.5f);
        cam.Reset();
    }

    void Update(const FrameTime&) override
    {
        if (m_MaterialsDirty)
        {
            // CPU-side material factors are uploaded per draw by the PBR renderer:
            // no buffer or pipeline is recreated.
            size_t i = 0;
            for (GltfModel& model : m_Models.Models())
                for (GLTF::Material& mat : model.Model->Materials)
                {
                    mat.Attribs.MetallicFactor  = m_OriginalFactors[i].x * m_MetallicScale;
                    mat.Attribs.RoughnessFactor = m_OriginalFactors[i].y * m_RoughnessScale;
                    ++i;
                }
            m_MaterialsDirty = false;
        }
        if (m_TransformDirty)
        {
            const float4x4 rotation = float4x4::RotationY(m_RotationDeg * PI_F / 180.0f);
            for (GltfModel& model : m_Models.Models())
                model.SetWorldTransform(rotation);
            m_TransformDirty = false;
        }
    }

    void Render(FrameStats& stats) override
    {
        m_Ctx->Renderer->DrawGltf(m_Models, *m_Ctx->Camera, m_Lighting, stats);
    }

    ParameterList& Parameters() override { return m_Params; }

private:
    std::string       m_ModelPath;
    DemoSceneContext* m_Ctx = nullptr;
    GltfModelSet      m_Models;
    ParameterList     m_Params;

    PbrLighting         m_Lighting;
    float               m_MetallicScale  = 1.0f;
    float               m_RoughnessScale = 1.0f;
    float               m_RotationDeg    = 0.0f;
    bool                m_MaterialsDirty = false;
    bool                m_TransformDirty = false;
    std::vector<float2> m_OriginalFactors; // (metallic, roughness) per material, in model order
};

} // namespace

std::unique_ptr<IDemoScene> CreateHelmetScene(std::string modelPath)
{
    return std::make_unique<HelmetScene>(std::move(modelPath));
}
