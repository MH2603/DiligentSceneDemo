#include "App/Application.h"

#include "Primitives/interface/Errors.hpp"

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

    m_Initialized = true;
    return true;
}

void Application::Frame(double /*elapsedSeconds*/)
{
    if (!m_Initialized || !m_Renderer.HasSurface())
        return;

    m_Camera.Update(m_Renderer.AspectRatio(), m_Renderer.IsNegativeOneToOneZ());
    m_Renderer.Render(m_Scene, m_Camera);
    if (!m_ScreenshotPath.empty())
    {
        if (!m_Renderer.SaveBackBuffer(m_ScreenshotPath))
            LOG_ERROR_MESSAGE("Failed to save screenshot to ", m_ScreenshotPath);
        m_ScreenshotPath.clear();
    }
    m_Renderer.Present();
}

void Application::Resize(Uint32 width, Uint32 height)
{
    if (m_Initialized)
        m_Renderer.Resize(width, height);
}

void Application::Shutdown()
{
    // GPU objects owned by the scene must be released while the device lives.
    // Renderer::Shutdown() waits for the GPU to go idle before releasing.
    if (m_Renderer.Device())
        m_Renderer.Context()->WaitForIdle();
    m_Scene.Clear();
    m_Renderer.Shutdown();
    m_Initialized = false;
}
