#include "App/Application.h"

#include <chrono>
#include <cstdio>
#include <fstream>
#include <variant>

#include "Graphics/GraphicsAccessories/interface/GraphicsAccessories.hpp"
#include "Primitives/interface/Errors.hpp"
#include "Scenes/Common/IDemoScene.h"
#include "imgui.h"

using namespace Diligent;

namespace
{
constexpr int kFramesPerCycledScene = 5;

double NowSeconds()
{
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

const char* QualityName(QualityPreset q)
{
    switch (q)
    {
        case QualityPreset::Low: return "low";
        case QualityPreset::Medium: return "medium";
        case QualityPreset::High: return "high";
    }
    return "?";
}
} // namespace

Application::Application() = default;

Application::~Application()
{
    Shutdown();
}

bool Application::Initialize(const RendererCreateInfo& rendererCIIn, const AppConfig& config)
{
    m_Config = config;

    RendererCreateInfo rendererCI = rendererCIIn;
    if (rendererCI.EnvironmentMapPath.empty())
        rendererCI.EnvironmentMapPath = config.AssetRoot + "Textures/papermill.ktx";
    if (rendererCI.ShaderDirectory.empty())
        rendererCI.ShaderDirectory = config.AssetRoot + "Shaders";

    if (!m_Renderer.Initialize(rendererCI))
        return false;

    m_UI.SetUIScale(config.UIScale); // also used for drag speed when the UI is off
    if (config.ShowUI && !m_UI.Initialize(m_Renderer.Device(), m_Renderer.SwapChainDescription(), config.UIScale))
        return false;

    RegisterAllScenes(m_Registry, config.ModelOverride);

    m_SceneContext.Device    = m_Renderer.Device();
    m_SceneContext.Context   = m_Renderer.Context();
    m_SceneContext.Renderer  = &m_Renderer;
    m_SceneContext.Camera    = &m_Camera;
    m_SceneContext.Caps      = &m_Renderer.Caps();
    m_SceneContext.AssetRoot = config.AssetRoot;
    m_SceneContext.Quality   = config.Quality;
    m_PendingQuality         = config.Quality;
    m_InteractMode           = config.StartInteract;

    m_Scenes = std::make_unique<SceneManager>(m_Registry, m_SceneContext);
    m_Scenes->SetParameterOverrides(config.ParamOverrides);

    if (config.CycleScenes > 0)
    {
        for (const SceneInfo& info : m_Registry.All())
            if (!info.DebugOnly)
                m_CycleList.push_back(info.Id);
    }

    // Load the first scene now (not on the first frame) so the platform can
    // adjust the camera before rendering starts (e.g. desktop --orbit).
    m_Scenes->RequestSwitch(config.InitialScene);
    m_Scenes->ApplyPendingSwitch();
    if (m_Scenes->ActiveScene() == nullptr && m_Registry.Find(config.InitialScene) == nullptr)
    {
        LOG_ERROR_MESSAGE("Unknown --scene '", config.InitialScene, "'");
        return false;
    }

    m_Initialized = true;
    return true;
}

void Application::UpdateSceneCycling()
{
    if (m_CycleList.empty() || m_QuitRequested)
        return;
    if (++m_FramesInScene < kFramesPerCycledScene)
        return;
    m_FramesInScene = 0;
    m_CycleIndex    = (m_CycleIndex + 1) % m_CycleList.size();
    if (m_CycleIndex == 0 && ++m_CyclesDone >= m_Config.CycleScenes)
    {
        LOG_INFO_MESSAGE("--cycle-scenes: ", m_CyclesDone, " cycles, ", m_Scenes->SwitchCount(), " switches done");
        m_QuitRequested = true;
        return;
    }
    m_Scenes->RequestSwitch(m_CycleList[m_CycleIndex]);
}

void Application::ApplyScriptedPointer()
{
    const SwapChainDesc& sc = m_Renderer.SwapChainDescription();
    for (const ScriptedPointer& p : m_Config.PointerScript)
    {
        if (static_cast<uint64_t>(p.Frame) != m_FrameIndex)
            continue;
        OnPointerMove(p.X * static_cast<float>(sc.Width), p.Y * static_cast<float>(sc.Height));
        if (p.Action != ScriptedPointer::Kind::Move)
            OnPointerButton(p.Button, p.Action == ScriptedPointer::Kind::Down);
    }
}

void Application::Frame(double elapsedSeconds)
{
    if (!m_Initialized || !m_Renderer.HasSurface())
        return;

    const double frameStart = NowSeconds();
    const double intervalMs = m_LastFrameStart >= 0 ? (frameStart - m_LastFrameStart) * 1000.0 : 0.0;
    m_LastFrameStart        = frameStart;

    ApplyScriptedPointer();

    // Safe frame boundary: nothing has been recorded yet this frame.
    if (m_Scenes->ApplyPendingSwitch())
    {
        m_SurfaceW = m_SurfaceH = 0; // tell the new scene the size below
        m_SceneDrag             = false;
        m_Metrics.ResetBenchmark();  // --metrics describes the final scene only
    }

    float dt = m_Config.FixedDt > 0 ? m_Config.FixedDt : static_cast<float>(elapsedSeconds);
    dt       = m_Paused ? 0.0f : dt * m_TimeScale;

    const SwapChainDesc& sc = m_Renderer.SwapChainDescription();
    if (sc.Width != m_SurfaceW || sc.Height != m_SurfaceH)
    {
        m_SurfaceW = sc.Width;
        m_SurfaceH = sc.Height;
        m_Scenes->OnResize(sc.Width, sc.Height);
    }

    if (m_Config.ShowUI)
    {
        m_UI.BeginFrame(sc.Width, sc.Height, static_cast<float>(elapsedSeconds));
        BuildUI();
    }

    m_Camera.Update(m_Renderer.AspectRatio(), m_Renderer.IsNegativeOneToOneZ());

    FrameSample sample;
    sample.IntervalMs = intervalMs;

    const double updateStart = NowSeconds();
    m_Scenes->Update(dt);
    sample.CpuUpdateMs = (NowSeconds() - updateStart) * 1000.0;

    IDemoScene* scene = m_Scenes->ActiveScene();
    m_Renderer.BeginGpuTiming();
    m_Renderer.BeginFrame(scene ? scene->ClearColor() : float4{0.05f, 0.06f, 0.08f, 1.0f});
    const double renderStart = NowSeconds();
    m_Scenes->Render(sample.Stats);
    sample.CpuRenderMs = (NowSeconds() - renderStart) * 1000.0;
    if (m_Config.ShowUI)
        m_UI.Render(m_Renderer.Context()); // same render target, on top of the scene
    m_Renderer.EndGpuTiming();
    sample.GpuMs = m_Renderer.LastGpuFrameMs();

    if (!m_ScreenshotPath.empty())
    {
        if (!m_Renderer.SaveBackBuffer(m_ScreenshotPath))
            LOG_ERROR_MESSAGE("Failed to save screenshot to ", m_ScreenshotPath);
        m_ScreenshotPath.clear();
    }
    sample.CpuFrameMs = (NowSeconds() - frameStart) * 1000.0; // before Present: excludes vsync wait
    m_Renderer.Present();

    m_Metrics.Add(sample);
    ++m_FrameIndex;
    UpdateSceneCycling();
}

void Application::WriteMetrics()
{
    if (m_Config.MetricsPath.empty() || m_Scenes == nullptr)
        return;
    const SwapChainDesc& sc = m_Renderer.SwapChainDescription();
    char                 head[512];
    std::snprintf(head, sizeof(head),
                  "\"scene\": \"%s\", \"backend\": \"%s\", \"width\": %u, \"height\": %u, \"quality\": \"%s\", "
                  "\"fixed_dt\": %g, \"ui\": %s, ",
                  m_Scenes->ActiveId().c_str(), m_Renderer.Caps().Backend.c_str(), sc.Width, sc.Height,
                  QualityName(m_SceneContext.Quality), m_Config.FixedDt, m_Config.ShowUI ? "true" : "false");
    const std::string json = m_Metrics.SummaryJson(m_Config.MetricsWarmup, head);
    LOG_INFO_MESSAGE("Metrics: ", json);
    std::ofstream out{m_Config.MetricsPath};
    out << json << "\n";
    if (!out)
        LOG_ERROR_MESSAGE("Failed to write metrics to ", m_Config.MetricsPath);
}

// ---- UI --------------------------------------------------------------------

void Application::BuildUI()
{
    ImGui::SetNextWindowPos(ImVec2{10, 10}, ImGuiCond_FirstUseEver);
    // On narrow (portrait phone) screens start collapsed so the scene is visible; tap the title to open.
    if (ImGui::GetIO().DisplaySize.x < 700.0f)
        ImGui::SetNextWindowCollapsed(true, ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Diligent Playground", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        // Scene selector
        const SceneInfo* active  = m_Scenes->ActiveInfo();
        const char*      preview = active ? active->DisplayName.c_str() : "(none)";
        ImGui::SetNextItemWidth(220);
        if (ImGui::BeginCombo("Scene", preview))
        {
            for (const SceneInfo& info : m_Registry.All())
            {
#ifndef DILIGENT_DEBUG
                if (info.DebugOnly)
                    continue;
#endif
                const bool selected = active == &info;
                if (ImGui::Selectable(info.DisplayName.c_str(), selected))
                    m_Scenes->RequestSwitch(info.Id);
                if (ImGui::IsItemHovered() && !info.Description.empty())
                    ImGui::SetTooltip("%s", info.Description.c_str());
            }
            ImGui::EndCombo();
        }
        if (active != nullptr)
            ImGui::TextWrapped("%s", active->Description.c_str());
        if (!m_Scenes->LastError().empty())
            ImGui::TextColored(ImVec4{1.0f, 0.4f, 0.4f, 1.0f}, "%s", m_Scenes->LastError().c_str());

        if (active != nullptr && active->Interactive)
        {
            ImGui::TextUnformatted("Pointer:");
            ImGui::SameLine();
            if (ImGui::RadioButton("Orbit", !m_InteractMode))
                m_InteractMode = false;
            ImGui::SameLine();
            if (ImGui::RadioButton("Interact", m_InteractMode))
                m_InteractMode = true;
        }

        BuildParameterPanel();

        ImGui::Separator();
        if (ImGui::Button("Reset camera"))
            m_Camera.Reset();
        ImGui::SameLine();
        ImGui::TextDisabled(m_UI.UIScale() > 1.5f ? "drag: orbit, pinch: zoom" : "drag: orbit, wheel: zoom, R: reset");
        ImGui::Checkbox("Performance overlay", &m_ShowOverlay);
        BuildDebugPanel();
    }
    ImGui::End();

    if (m_ShowOverlay)
        BuildOverlay();
}

void Application::BuildDebugPanel()
{
    if (!ImGui::CollapsingHeader("Debug"))
        return;

    ImGui::Checkbox("Pause simulation", &m_Paused);
    ImGui::SetNextItemWidth(180);
    ImGui::SliderFloat("Time scale", &m_TimeScale, 0.0f, 4.0f);

    int q = static_cast<int>(m_PendingQuality);
    ImGui::SetNextItemWidth(180);
    if (ImGui::Combo("Quality", &q, "Low\0Medium\0High\0"))
        m_PendingQuality = static_cast<QualityPreset>(q);
    if (m_PendingQuality != m_SceneContext.Quality)
    {
        ImGui::SameLine();
        if (ImGui::Button("Apply (reloads scene)"))
        {
            m_SceneContext.Quality = m_PendingQuality;
            if (!m_Scenes->ActiveId().empty())
                m_Scenes->RequestSwitch(m_Scenes->ActiveId());
        }
    }
    ImGui::Text("Active quality: %s", QualityName(m_SceneContext.Quality));

    float uiScale = m_UI.UIScale();
    ImGui::SetNextItemWidth(180);
    if (ImGui::SliderFloat("UI scale", &uiScale, 0.5f, 4.0f, "%.2f"))
        m_UI.SetUIScale(uiScale);

    const GraphicsCapabilities& c = m_Renderer.Caps();
    ImGui::TextDisabled("Caps: compute %d, storage buf %d, timestamps %d", c.ComputeShaders, c.StorageBuffers, c.TimestampQueries);
    ImGui::TextDisabled("      R16F RT %d, RGBA16F RT %d, RGBA32F SRV %d, sRGB enc %d", c.R16FRenderable,
                        c.RGBA16FRenderable, c.RGBA32FSampled, c.NonSRGBBackBuffer);
}

void Application::BuildOverlay()
{
    const ImGuiIO&     io = ImGui::GetIO();
    const FrameSample& s  = m_Metrics.Smoothed();

    // Top-right; on narrow (portrait phone) screens bottom-right, so it doesn't cover the main panel.
    const bool narrow = io.DisplaySize.x < 700.0f;
    ImGui::SetNextWindowPos(narrow ? ImVec2{io.DisplaySize.x - 10.0f, io.DisplaySize.y - 30.0f} : ImVec2{io.DisplaySize.x - 10.0f, 10.0f},
                            ImGuiCond_Always, narrow ? ImVec2{1.0f, 1.0f} : ImVec2{1.0f, 0.0f});
    ImGui::SetNextWindowBgAlpha(0.6f);
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav |
        ImGuiWindowFlags_NoMove;
    if (ImGui::Begin("##overlay", nullptr, flags))
    {
        const SwapChainDesc& sc = m_Renderer.SwapChainDescription();
        ImGui::Text("%s  %ux%u  %s", m_Renderer.Caps().Backend.c_str(), sc.Width, sc.Height, QualityName(m_SceneContext.Quality));
        ImGui::Text("FPS          %7.1f", m_Metrics.Fps());
        ImGui::Text("Frame        %7.2f ms", s.IntervalMs);
        ImGui::Text("CPU frame    %7.2f ms", s.CpuFrameMs);
        ImGui::Text("CPU update   %7.2f ms", s.CpuUpdateMs);
        ImGui::Text("CPU submit   %7.2f ms", s.CpuRenderMs);
        if (s.GpuMs >= 0)
            ImGui::Text("GPU frame    %7.2f ms", s.GpuMs);
        else
            ImGui::TextDisabled("GPU frame        n/a");
        ImGui::Text("Draw calls   %7u", s.Stats.DrawCalls);
        ImGui::Text("Triangles    %7llu", static_cast<unsigned long long>(s.Stats.Triangles));
        ImGui::Text("Instances    %7llu", static_cast<unsigned long long>(s.Stats.Instances));
        for (uint32_t i = 0; i < s.Stats.CustomCount; ++i)
            ImGui::Text("%-12s %7.0f", s.Stats.Custom[i].Name, s.Stats.Custom[i].Value);
        if (m_Config.QueryMemoryBytes)
            ImGui::Text("%-12s %7.1f MB", m_Config.MemoryLabel.c_str(), static_cast<double>(m_Config.QueryMemoryBytes()) / (1024.0 * 1024.0));
        const std::vector<float>& h = m_Metrics.IntervalHistory();
        if (!h.empty())
            ImGui::PlotLines("##frametimes", h.data(), static_cast<int>(h.size()), 0, "frame ms (last 120)", 0.0f, 50.0f, ImVec2{0, 40});
    }
    ImGui::End();
}

void Application::BuildParameterPanel()
{
    IDemoScene* scene = m_Scenes->ActiveScene();
    if (scene == nullptr)
        return;
    ParameterList& params = scene->Parameters();
    if (params.All().empty())
        return;

    ImGui::Separator();
    for (ParamDesc& p : params.All())
    {
        ImGui::PushID(p.Id.c_str());
        ImGui::SetNextItemWidth(180);
        bool changed = false;
        switch (p.Type)
        {
            case ParamType::Float: changed = ImGui::SliderFloat(p.Label.c_str(), std::get<float*>(p.Value), p.Min, p.Max); break;
            case ParamType::Int:
                changed = ImGui::SliderInt(p.Label.c_str(), std::get<int*>(p.Value), static_cast<int>(p.Min), static_cast<int>(p.Max));
                break;
            case ParamType::Bool: changed = ImGui::Checkbox(p.Label.c_str(), std::get<bool*>(p.Value)); break;
            case ParamType::Vec2: changed = ImGui::SliderFloat2(p.Label.c_str(), &std::get<float2*>(p.Value)->x, p.Min, p.Max); break;
            case ParamType::Vec3: changed = ImGui::SliderFloat3(p.Label.c_str(), &std::get<float3*>(p.Value)->x, p.Min, p.Max); break;
            case ParamType::Color: changed = ImGui::ColorEdit4(p.Label.c_str(), &std::get<float4*>(p.Value)->x, ImGuiColorEditFlags_Float); break;
            case ParamType::Enum:
            {
                int* v = std::get<int*>(p.Value);
                if (ImGui::BeginCombo(p.Label.c_str(), (*v >= 0 && *v < static_cast<int>(p.EnumNames.size())) ? p.EnumNames[*v].c_str() : "?"))
                {
                    for (int i = 0; i < static_cast<int>(p.EnumNames.size()); ++i)
                        if (ImGui::Selectable(p.EnumNames[i].c_str(), i == *v))
                        {
                            *v      = i;
                            changed = true;
                        }
                    ImGui::EndCombo();
                }
                break;
            }
            case ParamType::Action: changed = ImGui::Button(p.Label.c_str()); break;
        }
        if (changed)
            params.Commit(p); // validates and fires OnChange
        ImGui::PopID();
    }
}

// ---- Input -----------------------------------------------------------------

PointerEvent Application::MakePointerEvent(PointerEvent::Type type) const
{
    PointerEvent e;
    e.Kind = type;
    e.X    = m_PointerX;
    e.Y    = m_PointerY;

    // Unproject the pointer through the camera (row-vector convention: v * M).
    const SwapChainDesc& sc = m_Renderer.SwapChainDescription();
    const float          w  = static_cast<float>(sc.Width > 0 ? sc.Width : 1);
    const float          h  = static_cast<float>(sc.Height > 0 ? sc.Height : 1);
    const float          nx = 2.0f * m_PointerX / w - 1.0f;
    const float          ny = 1.0f - 2.0f * m_PointerY / h;
    const float          zNear = m_Renderer.IsNegativeOneToOneZ() ? -1.0f : 0.0f;

    const float4x4 invViewProj = (m_Camera.View() * m_Camera.Proj()).Inverse();
    float4         pNear       = float4{nx, ny, zNear, 1.0f} * invViewProj;
    float4         pFar        = float4{nx, ny, 1.0f, 1.0f} * invViewProj;
    const float3   a           = float3{pNear.x, pNear.y, pNear.z} / pNear.w;
    const float3   b           = float3{pFar.x, pFar.y, pFar.z} / pFar.w;
    e.RayOrigin                = a;
    e.RayDir                   = normalize(b - a);
    return e;
}

void Application::OnPointerMove(float x, float y)
{
    if (m_Config.ShowUI)
        m_UI.AddPointerPos(x, y);
    if (m_OrbitDrag)
    {
        // Pixels -> UI units, so a drag feels the same at any pixel density.
        const float s = m_UI.UIScale();
        m_Camera.Orbit((x - m_PointerX) / s, (y - m_PointerY) / s);
    }
    m_PointerX = x;
    m_PointerY = y;
    if (m_SceneDrag || (m_InteractMode && !m_UI.WantsPointer()))
        m_Scenes->OnPointer(MakePointerEvent(PointerEvent::Type::Move));
}

void Application::OnPointerButton(int button, bool down)
{
    if (m_Config.ShowUI)
        m_UI.AddPointerButton(button, down);

    if (!down)
    {
        if (m_SceneDrag && button == 0)
            m_Scenes->OnPointer(MakePointerEvent(PointerEvent::Type::Up));
        if (button == 0)
            m_SceneDrag = false;
        m_OrbitDrag = false;
        return;
    }
    if (m_UI.WantsPointer()) // press on a UI window
        return;

    const SceneInfo* info = m_Scenes->ActiveInfo();
    if (button == 0 && m_InteractMode && info && info->Interactive)
    {
        m_SceneDrag = true;
        m_Scenes->OnPointer(MakePointerEvent(PointerEvent::Type::Down));
    }
    else if (button == 0 || button == 1) // right-drag always orbits
        m_OrbitDrag = true;
}

void Application::OnWheel(float steps)
{
    if (m_Config.ShowUI)
        m_UI.AddWheel(0.0f, steps);
    if (!m_UI.WantsPointer())
        m_Camera.Zoom(steps);
}

void Application::OnKey(int imguiKey, bool down)
{
    if (m_Config.ShowUI)
        m_UI.AddKey(imguiKey, down);
    if (down && !m_UI.WantsKeyboard() && imguiKey == ImGuiKey_R)
        m_Camera.Reset();
}

void Application::OnText(unsigned int codepoint)
{
    if (m_Config.ShowUI)
        m_UI.AddText(codepoint);
}

void Application::Resize(Uint32 width, Uint32 height)
{
    if (m_Initialized)
        m_Renderer.Resize(width, height); // scenes are told in Frame() if the size really changed
}

void Application::Shutdown()
{
    WriteMetrics();

    // Order: scene (models/SRBs) -> UI -> wait for GPU -> renderer (PBR, swap chain, device).
    if (m_Scenes)
    {
        m_Scenes->Shutdown();
        m_Scenes.reset();
    }
    if (m_Renderer.Device())
        m_Renderer.Context()->WaitForIdle();
    m_UI.Shutdown();
    m_Renderer.Shutdown();
    m_Initialized = false;
}
