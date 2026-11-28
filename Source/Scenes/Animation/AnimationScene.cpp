// Scene: single animated character (Khronos CesiumMan) through the shared PBR
// renderer's skinning path. This is the correctness baseline for the instanced
// GPU skinning in the Flow Field scene: its frames are the reference images.

#include <algorithm>
#include <string>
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

class AnimationScene final : public IDemoScene
{
public:
    AnimationScene()
    {
        m_Params.Bool("play", "Play", m_Playing)
            .Float("speed", "Speed", m_Speed, 0.0f, 3.0f)
            .Float("time", "Time (s)", m_Time, 0.0f, 10.0f, [this] { m_TimeEdited = true; })
            .Float("rotation", "Model rotation (deg)", m_RotationDeg, -180.0f, 180.0f, [this] { m_TransformDirty = true; })
            .Float("light", "Light intensity", m_Lighting.Intensity, 0.0f, 10.0f)
            .Float("env", "Environment intensity", m_Lighting.IBLScale, 0.0f, 3.0f)
            .Action("restart", "Restart clip", [this] { m_Time = 0; });
    }

    bool Initialize(DemoSceneContext& ctx) override
    {
        m_Ctx = &ctx;
        if (!m_Models.LoadModel(ctx.Device, ctx.Context, ctx.AssetPath("Models/CesiumMan/CesiumMan.glb")))
            return false;

        GltfModel& model = m_Models.Models().front();
        ctx.Renderer->PrepareModel(model);
        if (model.AnimationCount() == 0)
        {
            LOG_ERROR_MESSAGE("AnimationScene: model has no animations");
            return false;
        }
        m_Duration = model.AnimationDuration(0);
        // Time slider range = one clip.
        if (ParamDesc* t = m_Params.Find("time"))
            t->Max = std::max(m_Duration, 0.01f);

        for (const GLTF::Skin& skin : model.Model->Skins)
            m_JointCount = std::max(m_JointCount, static_cast<int>(skin.Joints.size()));
        LOG_INFO_MESSAGE("AnimationScene: ", model.AnimationCount(), " clip(s), clip 0 '", model.Model->Animations[0].Name,
                         "' ", m_Duration, " s, ", m_JointCount, " joints");
        return true;
    }

    void OnEnter() override
    {
        const BoundBox bounds = m_Models.Bounds(); // bind pose
        const float    radius = length(bounds.Max - bounds.Min) * 0.5f;
        OrbitCamera&   cam    = *m_Ctx->Camera;
        cam.SetTarget((bounds.Min + bounds.Max) * 0.5f);
        cam.SetDistanceRange(radius * 0.3f, radius * 20.0f);
        cam.SetDefaultDistance(radius * 2.6f);
        cam.Reset();
    }

    void Update(const FrameTime& t) override
    {
        if (m_TransformDirty)
        {
            m_Models.Models().front().WorldTransform = float4x4::RotationY(m_RotationDeg * PI_F / 180.0f);
            m_TransformDirty                         = false;
        }
        if (m_Playing && !m_TimeEdited)
        {
            m_Time += t.Delta * m_Speed;
            if (m_Duration > 0 && m_Time >= m_Duration)
                m_Time -= m_Duration * static_cast<float>(static_cast<int>(m_Time / m_Duration));
        }
        m_TimeEdited = false;
        m_Models.Models().front().Animate(0, m_Time);
    }

    void Render(FrameStats& stats) override
    {
        m_Ctx->Renderer->DrawGltf(m_Models, *m_Ctx->Camera, m_Lighting, stats);
        stats.AddCounter("Joints", m_JointCount);
        stats.AddCounter("Clip time ms", m_Time * 1000.0);
    }

    ParameterList& Parameters() override { return m_Params; }

private:
    DemoSceneContext* m_Ctx = nullptr;
    GltfModelSet      m_Models;
    ParameterList     m_Params;
    PbrLighting       m_Lighting;

    bool  m_Playing        = true;
    float m_Speed          = 1.0f;
    float m_Time           = 0.0f;
    float m_Duration       = 0.0f;
    float m_RotationDeg    = 0.0f;
    bool  m_TimeEdited     = false;
    bool  m_TransformDirty = false;
    int   m_JointCount     = 0;
};

} // namespace

std::unique_ptr<IDemoScene> CreateAnimationScene()
{
    return std::make_unique<AnimationScene>();
}
