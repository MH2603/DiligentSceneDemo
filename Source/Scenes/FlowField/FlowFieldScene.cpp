// Scene 05: Flow Field crowd (spec §2 Scene 05).
//
//   Source/Sim/FlowField   CPU navigation + agents (no Diligent; unit-tested)
//   CrowdRenderer          baked-animation-texture GPU skinning, one instanced draw
//   DebugRenderer          ground heat map, obstacle/arrow/target/bounds boxes
//
// Simulation (Update) and rendering (Render) are timed separately by the app
// (CPU update vs CPU submit vs GPU), so the costs can be compared.

#include <algorithm>
#include <chrono>
#include <cmath>
#include <memory>
#include <vector>

#include "Camera/OrbitCamera.h"
#include "Graphics/GraphicsEngine/interface/DeviceContext.h"
#include "Graphics/GraphicsEngine/interface/RenderDevice.h"
#include "Graphics/GraphicsTools/interface/GraphicsUtilities.h"
#include "Graphics/GraphicsTools/interface/MapHelper.hpp"
#include "Render/Renderer.h"
#include "Scenes/Common/DemoSceneContext.h"
#include "Scenes/Common/IDemoScene.h"
#include "Scenes/FlowField/CrowdRenderer.h"
#include "Scenes/FlowField/DebugRenderer.h"
#include "Scenes/SceneFactories.h"
#include "Sim/FlowField/AgentSystem.h"
#include "Sim/FlowField/FlowField.h"
#include "Sim/FlowField/NavGrid.h"

using namespace Diligent;
using namespace FlowFieldDraw;

namespace
{

constexpr float kWorldSize   = 48.0f; // the grid always covers 48 x 48 m, whatever its resolution
constexpr float kAgentHeight = 1.0f;
constexpr int   kMaxAgents   = 20000;

uint32_t PackRGBA(float r, float g, float b)
{
    auto c = [](float v) { return static_cast<uint32_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); };
    return c(r) | (c(g) << 8) | (c(b) << 16) | (255u << 24);
}

// Blue (near) -> green -> yellow -> red (far) ramp for the integration field.
float3 HeatColor(float t)
{
    t = std::clamp(t, 0.0f, 1.0f);
    const float3 stops[] = {{0.05f, 0.15f, 0.55f}, {0.05f, 0.5f, 0.3f}, {0.75f, 0.7f, 0.1f}, {0.7f, 0.12f, 0.08f}};
    const float  s       = t * 3.0f;
    const int    i       = std::min(static_cast<int>(s), 2);
    const float  f       = s - static_cast<float>(i);
    return stops[i] + (stops[i + 1] - stops[i]) * f;
}

class FlowFieldScene final : public IDemoScene
{
public:
    FlowFieldScene()
    {
        m_Params.Int("agents", "Agent count", m_AgentCount, 0, 10000, [this] { m_AgentsDirty = true; })
            .Int("grid", "Grid resolution", m_GridRes, 32, 256, [this] { m_GridDirty = true; })
            .Float("speed", "Agent speed", m_AgentSpeed, 0.5f, 5.0f)
            .Bool("animation", "Animation enabled", m_Animation)
            .Bool("simulation", "Simulation enabled", m_Simulation)
            .Bool("separation", "Agent separation", m_Separation)
            .Bool("culling", "Frustum culling", m_Culling)
            .Float("anim_lod", "Anim LOD distance (m)", m_AnimLodDistance, 0.0f, 200.0f)
            .Bool("show_integration", "Show integration field", m_ShowIntegration, [this] { m_GroundDirty = true; })
            .Bool("show_direction", "Show direction field", m_ShowDirection, [this] { m_BoxesDirty = true; })
            .Bool("show_obstacles", "Show obstacles", m_ShowObstacles, [this] { m_BoxesDirty = true; })
            .Bool("show_bounds", "Show agent bounds", m_ShowBounds)
            .Enum("tool", "Pointer tool", m_Tool, {"Place obstacle", "Remove obstacle", "Set target"})
            .Int("brush", "Brush radius (cells)", m_Brush, 0, 4)
            .Action("spawn", "Spawn 1000 agents", [this] { m_AgentCount = std::min(m_AgentCount + 1000, kMaxAgents); m_AgentsDirty = true; })
            .Action("clear_agents", "Clear agents", [this] { m_AgentCount = 0; m_AgentsDirty = true; })
            .Action("clear_obstacles", "Remove all obstacles", [this] { if (m_Grid) m_Grid->Clear(); })
            .Action("reset", "Reset simulation", [this] { m_GridDirty = true; })
            // Validation of the instanced skinning against the shared PBR skinning path.
            .Enum("validate", "Validation view", m_Validate, {"Off", "PBR reference", "Instanced"}, [this] { m_FramingDirty = true; })
            .Float("validate_time", "Validation time (s)", m_ValidateTime, 0.0f, 2.0f);
    }

    bool Initialize(DemoSceneContext& ctx) override
    {
        m_Ctx = &ctx;
        switch (ctx.Quality)
        {
            case QualityPreset::Low: m_AgentCount = 500; break;
            case QualityPreset::Medium: m_AgentCount = 2000; break;
            case QualityPreset::High: m_AgentCount = 8000; break;
        }
        CreateUniformBuffer(ctx.Device, sizeof(Constants), "FlowField constants", &m_pConstants);
        if (!m_pConstants)
            return false;
        if (!m_Crowd.Initialize(ctx, "Models/CesiumMan/CesiumMan.glb", kAgentHeight))
            return false;
        if (!m_Debug.Initialize(ctx, m_pConstants))
            return false;
        RebuildGrid();
        return true;
    }

    void OnEnter() override
    {
        FrameCamera();
    }

    void Update(const FrameTime& t) override
    {
        if (m_FramingDirty)
            FrameCamera();
        if (m_GridDirty)
            RebuildGrid();

        // Navigation: full recompute whenever obstacles or the target changed.
        if (m_Field.GridVersion() != m_Grid->Version() || !(m_Field.Target() == m_Target) || !m_Field.IsValid())
        {
            const auto t0 = std::chrono::steady_clock::now();
            m_Field.Compute(*m_Grid, m_Target);
            m_FieldMs     = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            m_GroundDirty = m_BoxesDirty = true;
        }
        if (m_AgentsDirty)
        {
            m_Agents.Resize(*m_Grid, m_Field, m_AgentCount);
            m_AgentsDirty = false;
        }

        if (m_Simulation && t.Delta > 0)
        {
            Sim::AgentParams p;
            p.MaxSpeed         = m_AgentSpeed;
            p.SeparationRadius = m_Separation ? 0.45f : 0.0f;
            // Clamp the step: a hitch (e.g. a scene switch) must not tunnel agents.
            m_Agents.Update(std::min(t.Delta, 0.05f), *m_Grid, m_Field, p);
        }

        if (m_GroundDirty)
            UpdateGroundTexture();
        if (m_BoxesDirty)
            UpdateStaticBoxes();
    }

    void Render(FrameStats& stats) override
    {
        const OrbitCamera& cam = *m_Ctx->Camera;
        const float4x4     viewProj = cam.View() * cam.Proj();
        {
            MapHelper<Constants> c{m_Ctx->Context, m_pConstants, MAP_WRITE, MAP_FLAG_DISCARD};
            *c          = Constants{};
            c->ViewProj = viewProj.Transpose();
            const PbrLighting light = m_Ctx->Renderer->DefaultLighting();
            c->LightDir   = float4{light.Direction, 0};
            c->LightColor = float4{1.0f, 0.96f, 0.9f, 0};
            c->Ambient    = float4{0.32f, 0.35f, 0.42f, 0};
            const Sim::Vec2 mn = m_Grid->WorldMin(), mx = m_Grid->WorldMax();
            c->Grid = float4{mn.x, mn.y, mx.x, mx.y};
            c->CameraPos = float4{cam.Position(), 1};
            // Validation always interpolates (exact match with the reference).
            m_Crowd.FillConstants(*c, 1.0f, m_Validate != 0 ? 1e9f : m_AnimLodDistance);
        }

        if (m_Validate != 0)
        {
            RenderValidation(stats);
            return;
        }

        m_Debug.DrawGround(stats);
        m_Debug.DrawStaticBoxes(stats);

        BuildAgentInstances(viewProj);
        m_Crowd.Draw(m_Instances, m_Animation, m_pConstants, stats);

        if (m_ShowBounds)
        {
            m_BoundBoxes.clear();
            for (const AgentInstance& a : m_Instances)
                m_BoundBoxes.push_back({float4{a.Inst0.x, 0.02f, a.Inst0.y, a.Inst0.z}, float4{0.6f, 0.03f, 0.6f, 0}, float4{0.9f, 0.9f, 0.2f, 1}});
            m_Debug.DrawDynamicBoxes(m_BoundBoxes, stats);
        }

        stats.AddCounter("Agents", static_cast<double>(m_Agents.Count()));
        stats.AddCounter("Visible", static_cast<double>(m_Instances.size()));
        stats.AddCounter("Arrived", static_cast<double>(m_Agents.ArrivedTotal()));
        stats.AddCounter("Grid", static_cast<double>(m_GridRes));
        stats.AddCounter("Field ms", m_FieldMs);
    }

    bool OnPointer(const PointerEvent& e) override
    {
        if (e.Kind == PointerEvent::Type::Up || std::abs(e.RayDir.y) < 1e-4f)
            return true;
        const float t = -e.RayOrigin.y / e.RayDir.y; // ground plane y = 0
        if (t <= 0)
            return true;
        const float3    hit  = e.RayOrigin + e.RayDir * t;
        const Sim::Cell cell = m_Grid->WorldToCell(Sim::Vec2{hit.x, hit.z});
        if (!m_Grid->InBounds(cell))
            return true;

        if (m_Tool == 2) // set target
        {
            if (m_Grid->IsWalkable(cell))
                m_Target = cell;
            return true;
        }
        const bool block = m_Tool == 0;
        for (int dy = -m_Brush; dy <= m_Brush; ++dy)
            for (int dx = -m_Brush; dx <= m_Brush; ++dx)
            {
                const Sim::Cell c{cell.x + dx, cell.y + dy};
                if (m_Grid->InBounds(c) && !(c == m_Target) && dx * dx + dy * dy <= m_Brush * m_Brush)
                    m_Grid->SetBlocked(c, block);
            }
        return true;
    }

    ParameterList&   Parameters() override { return m_Params; }
    Diligent::float4 ClearColor() const override { return float4{0.38f, 0.45f, 0.55f, 1.0f}; }

private:
    void FrameCamera()
    {
        m_FramingDirty = false;
        OrbitCamera& cam = *m_Ctx->Camera;
        if (m_Validate != 0)
        {
            // Same framing for both validation views (a single character at the origin).
            cam.SetTarget(float3{0, kAgentHeight * 0.5f, 0});
            cam.SetDistanceRange(0.3f, 20.0f);
            cam.SetDefaultOrientation(0.6f, 0.3f);
            cam.SetDefaultDistance(kAgentHeight * 2.2f);
        }
        else
        {
            cam.SetTarget(float3{0, 0, 0});
            cam.SetDistanceRange(3.0f, kWorldSize * 2.0f);
            cam.SetDefaultOrientation(0.5f, 0.85f); // look down over the field
            cam.SetDefaultDistance(kWorldSize * 0.95f);
        }
        cam.Reset();
    }

    void RebuildGrid()
    {
        m_GridDirty         = false;
        const float cell    = kWorldSize / static_cast<float>(m_GridRes);
        m_Grid              = std::make_unique<Sim::NavGrid>(m_GridRes, m_GridRes, cell, Sim::Vec2{-kWorldSize * 0.5f, -kWorldSize * 0.5f});

        // Default layout in normalized [0,1] coordinates so it scales with the resolution.
        auto wall = [&](float x0, float z0, float x1, float z1) {
            const int cx0 = static_cast<int>(x0 * m_GridRes), cx1 = static_cast<int>(x1 * m_GridRes);
            const int cz0 = static_cast<int>(z0 * m_GridRes), cz1 = static_cast<int>(z1 * m_GridRes);
            for (int z = cz0; z <= cz1; ++z)
                for (int x = cx0; x <= cx1; ++x)
                    m_Grid->SetBlocked(Sim::Cell{x, z}, true);
        };
        wall(0.10f, 0.30f, 0.70f, 0.32f);
        wall(0.30f, 0.58f, 0.95f, 0.60f);
        wall(0.50f, 0.62f, 0.52f, 0.85f);
        wall(0.15f, 0.70f, 0.30f, 0.80f);
        wall(0.75f, 0.12f, 0.85f, 0.22f);
        m_Target = Sim::Cell{static_cast<int>(0.85f * m_GridRes), static_cast<int>(0.85f * m_GridRes)};

        m_Field.Compute(*m_Grid, m_Target);
        m_Agents = Sim::AgentSystem{1};
        m_Agents.Spawn(*m_Grid, m_Field, m_AgentCount);
        m_AgentsDirty = false;
        m_GroundDirty = m_BoxesDirty = true;
    }

    void UpdateGroundTexture()
    {
        m_GroundDirty = false;
        const int w = m_Grid->Width(), h = m_Grid->Height();
        m_GroundTexels.resize(static_cast<size_t>(w) * h);
        const float maxI = std::max(m_Field.MaxFiniteIntegration(), 1.0f);
        for (int z = 0; z < h; ++z)
            for (int x = 0; x < w; ++x)
            {
                const Sim::Cell c{x, z};
                float3          color;
                if (m_Grid->IsBlocked(c))
                    color = float3{0.12f, 0.1f, 0.1f};
                else if (m_ShowIntegration)
                    color = m_Field.IsReachable(c) ? HeatColor(m_Field.Integration(c) / maxI) : float3{0.3f, 0.0f, 0.3f};
                else
                {
                    const bool checker = ((x / 4) + (z / 4)) % 2 == 0;
                    color              = checker ? float3{0.42f, 0.45f, 0.38f} : float3{0.38f, 0.41f, 0.34f};
                }
                if (c == m_Target)
                    color = float3{1.0f, 0.85f, 0.1f};
                m_GroundTexels[static_cast<size_t>(z) * w + x] = PackRGBA(color.x, color.y, color.z);
            }
        m_Debug.SetGroundTexture(w, h, m_GroundTexels);
    }

    void UpdateStaticBoxes()
    {
        m_BoxesDirty    = false;
        const float cs  = m_Grid->CellSize();
        m_StaticBoxes.clear();
        if (m_ShowObstacles)
            for (int i = 0; i < m_Grid->CellCount(); ++i)
            {
                const Sim::Cell c = m_Grid->CellAt(i);
                if (!m_Grid->IsBlocked(c))
                    continue;
                const Sim::Vec2 p = m_Grid->CellCenter(c);
                m_StaticBoxes.push_back({float4{p.x, 0, p.y, 0}, float4{cs, 1.2f, cs, 0}, float4{0.45f, 0.42f, 0.4f, 1}});
            }
        if (m_ShowDirection)
        {
            // At most ~64 arrows per row so dense grids stay readable.
            const int step = std::max(1, m_Grid->Width() / 64);
            for (int z = 0; z < m_Grid->Height(); z += step)
                for (int x = 0; x < m_Grid->Width(); x += step)
                {
                    const Sim::Cell c{x, z};
                    const Sim::Vec2 d = m_Field.Direction(c);
                    if (d.x == 0 && d.y == 0)
                        continue;
                    const Sim::Vec2 p = m_Grid->CellCenter(c);
                    m_StaticBoxes.push_back({float4{p.x, 0.05f, p.y, std::atan2(d.x, d.y)}, float4{cs * 0.12f * step, 0.05f, cs * 0.8f * step, 0},
                                             float4{0.95f, 0.95f, 0.95f, 1}});
                }
        }
        const Sim::Vec2 t = m_Grid->CellCenter(m_Target);
        m_StaticBoxes.push_back({float4{t.x, 0, t.y, 0}, float4{cs * 0.8f, 3.0f, cs * 0.8f, 0}, float4{1.0f, 0.8f, 0.1f, 1}});
        m_Debug.SetStaticBoxes(m_StaticBoxes);
    }

    void BuildAgentInstances(const float4x4& viewProj)
    {
        // Frustum planes from the view-projection matrix (row-vector convention: clip = p * M).
        float4 planes[6];
        auto   col = [&](int k) { return float4{viewProj.m[0][k], viewProj.m[1][k], viewProj.m[2][k], viewProj.m[3][k]}; };
        const float4 c0 = col(0), c1 = col(1), c2 = col(2), c3 = col(3);
        planes[0] = c3 + c0;
        planes[1] = c3 - c0;
        planes[2] = c3 + c1;
        planes[3] = c3 - c1;
        planes[4] = m_Ctx->Renderer->IsNegativeOneToOneZ() ? c3 + c2 : c2;
        planes[5] = c3 - c2;
        float invLen[6];
        for (int i = 0; i < 6; ++i)
            invLen[i] = 1.0f / std::max(length(float3{planes[i].x, planes[i].y, planes[i].z}), 1e-6f);

        const std::vector<Sim::Vec2>& pos   = m_Agents.Positions();
        const std::vector<float>&     yaw   = m_Agents.Headings();
        const std::vector<float>&     anim  = m_Agents.AnimTimes();
        const std::vector<float>&     speed = m_Agents.SpeedScales();
        const float                   r     = kAgentHeight * 0.6f; // bounding sphere around the body center
        m_Instances.clear();
        m_Instances.reserve(pos.size());
        for (size_t i = 0; i < pos.size(); ++i)
        {
            if (m_Culling)
            {
                const float3 center{pos[i].x, kAgentHeight * 0.5f, pos[i].y};
                bool         inside = true;
                for (int p = 0; p < 6 && inside; ++p)
                    inside = (planes[p].x * center.x + planes[p].y * center.y + planes[p].z * center.z + planes[p].w) * invLen[p] >= -r;
                if (!inside)
                    continue;
            }
            // Slightly larger agents are a bit faster; tint varies per agent.
            const float tint = std::fmod(static_cast<float>(i) * 0.618034f, 1.0f);
            m_Instances.push_back({float4{pos[i].x, pos[i].y, yaw[i], m_Animation ? anim[i] : 0.0f},
                                   float4{0.9f + 0.1f * speed[i], tint, 0, 0}});
        }
    }

    void RenderValidation(FrameStats& stats)
    {
        // Same pose, same transform: the PBR path (exact time) vs. the baked instanced path.
        if (m_Validate == 1)
        {
            GltfModel& model = m_Crowd.ReferenceModel().Models().front();
            model.Animate(0, m_ValidateTime);
            m_Ctx->Renderer->DrawGltf(m_Crowd.ReferenceModel(), *m_Ctx->Camera, m_Ctx->Renderer->DefaultLighting(), stats);
        }
        else
        {
            // Heading -PI cancels the model yaw offset, so the pose matches the reference exactly.
            m_Instances.assign(1, AgentInstance{float4{0, 0, -PI_F, m_ValidateTime}, float4{1, 0.5f, 0, 0}});
            m_Crowd.Draw(m_Instances, true, m_pConstants, stats);
        }
    }

    DemoSceneContext* m_Ctx = nullptr;
    ParameterList     m_Params;

    RefCntAutoPtr<IBuffer> m_pConstants;
    CrowdRenderer          m_Crowd;
    DebugRenderer          m_Debug;

    std::unique_ptr<Sim::NavGrid> m_Grid;
    Sim::FlowField                m_Field;
    Sim::AgentSystem              m_Agents{1};
    Sim::Cell                     m_Target;
    double                        m_FieldMs = 0;

    std::vector<AgentInstance> m_Instances;
    std::vector<BoxInstance>   m_StaticBoxes, m_BoundBoxes;
    std::vector<uint32_t>      m_GroundTexels;

    int   m_AgentCount      = 2000;
    int   m_GridRes         = 96;
    float m_AgentSpeed      = 2.0f;
    float m_AnimLodDistance = 30.0f; // beyond: nearest baked frame, no interpolation
    bool  m_Animation       = true;
    bool  m_Simulation      = true;
    bool  m_Separation      = true;
    bool  m_Culling         = true;
    bool  m_ShowIntegration = false;
    bool  m_ShowDirection   = false;
    bool  m_ShowObstacles   = true;
    bool  m_ShowBounds      = false;
    int   m_Tool            = 0;
    int   m_Brush           = 1;
    int   m_Validate        = 0;
    float m_ValidateTime    = 0.25f;

    bool m_GridDirty = true, m_AgentsDirty = false, m_GroundDirty = true, m_BoxesDirty = true, m_FramingDirty = false;
};

} // namespace

std::unique_ptr<IDemoScene> CreateFlowFieldScene()
{
    return std::make_unique<FlowFieldScene>();
}
