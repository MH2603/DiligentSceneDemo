#include "App/Application.h"

#include "Graphics/GraphicsAccessories/interface/GraphicsAccessories.hpp"
#include "Primitives/interface/Errors.hpp"
#include "imgui.h"

using namespace Diligent;

bool Application::Initialize(const RendererCreateInfo& rendererCI, const AppConfig& config)
{
    if (!m_Renderer.Initialize(rendererCI))
        return false;

    if (!m_Scene.LoadModel(m_Renderer.Device(), m_Renderer.Context(), config.ModelPath))
        return false;

    for (SceneModel& model : m_Scene.Models())
        m_Renderer.PrepareModel(model);

    // Frame the scene: orbit around its center at a distance that fits it.
    const BoundBox bounds = m_Scene.Bounds();
    const float    radius = length(bounds.Max - bounds.Min) * 0.5f;
    m_Camera.SetTarget((bounds.Min + bounds.Max) * 0.5f);
    m_Camera.SetDistanceRange(radius * 0.2f, radius * 20.0f);
    m_Camera.SetDefaultDistance(radius * 2.5f);

    m_ShowUI = config.ShowUI;
    if (m_ShowUI && !m_UI.Initialize(m_Renderer.Device(), m_Renderer.SwapChainDescription(), config.UIScale))
        return false;

    m_Initialized = true;
    return true;
}

void Application::Frame(double elapsedSeconds)
{
    if (!m_Initialized || !m_Renderer.HasSurface())
        return;

    const float dt = static_cast<float>(elapsedSeconds);
    if (m_ShowUI)
    {
        const SwapChainDesc& sc = m_Renderer.SwapChainDescription();
        m_UI.BeginFrame(sc.Width, sc.Height, dt);
        BuildUI(dt);
    }

    m_Camera.Update(m_Renderer.AspectRatio(), m_Renderer.IsNegativeOneToOneZ());
    m_Renderer.Render(m_Scene, m_Camera);
    if (m_ShowUI)
        m_UI.Render(m_Renderer.Context()); // same render target, on top of the scene

    if (!m_ScreenshotPath.empty())
    {
        if (!m_Renderer.SaveBackBuffer(m_ScreenshotPath))
            LOG_ERROR_MESSAGE("Failed to save screenshot to ", m_ScreenshotPath);
        m_ScreenshotPath.clear();
    }
    m_Renderer.Present();
}

void Application::BuildUI(float /*deltaSeconds*/)
{
    const ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2{10, 10}, ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Diligent Playground", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::Text("Backend: %s", GetRenderDeviceTypeString(m_Renderer.Device()->GetDeviceInfo().Type));
        ImGui::Text("%.1f FPS (%.2f ms)", io.Framerate, io.Framerate > 0 ? 1000.0f / io.Framerate : 0.0f);
        ImGui::Text("Surface: %u x %u  (UI scale %.2f)", m_Renderer.SwapChainDescription().Width,
                    m_Renderer.SwapChainDescription().Height, m_UI.UIScale());
        if (ImGui::Button("Reset camera"))
            m_Camera.Reset();
    }
    ImGui::End();
}

void Application::OnPointerMove(float x, float y)
{
    if (m_ShowUI)
        m_UI.AddPointerPos(x, y);
    if (m_ViewportDrag)
    {
        // Pixels -> UI units, so a drag feels the same at any pixel density.
        const float s = m_ShowUI ? m_UI.UIScale() : 1.0f;
        m_Camera.Orbit((x - m_PointerX) / s, (y - m_PointerY) / s);
    }
    m_PointerX = x;
    m_PointerY = y;
}

void Application::OnPointerButton(int button, bool down)
{
    if (m_ShowUI)
        m_UI.AddPointerButton(button, down);
    if (button != 0)
        return;
    if (!down)
        m_ViewportDrag = false;
    else if (!m_UI.WantsPointer()) // press outside any UI window
        m_ViewportDrag = true;
}

void Application::OnWheel(float steps)
{
    if (m_ShowUI)
        m_UI.AddWheel(0.0f, steps);
    if (!m_UI.WantsPointer())
        m_Camera.Zoom(steps);
}

void Application::OnKey(int imguiKey, bool down)
{
    if (m_ShowUI)
        m_UI.AddKey(imguiKey, down);
    if (down && !m_UI.WantsKeyboard() && imguiKey == ImGuiKey_R)
        m_Camera.Reset();
}

void Application::OnText(unsigned int codepoint)
{
    if (m_ShowUI)
        m_UI.AddText(codepoint);
}

void Application::Resize(Uint32 width, Uint32 height)
{
    if (m_Initialized)
        m_Renderer.Resize(width, height);
}

void Application::Shutdown()
{
    // GPU objects owned by the scene and the UI must be released while the
    // device lives. Renderer::Shutdown() waits for the GPU to go idle before releasing.
    if (m_Renderer.Device())
        m_Renderer.Context()->WaitForIdle();
    m_UI.Shutdown();
    m_Scene.Clear();
    m_Renderer.Shutdown();
    m_Initialized = false;
}
