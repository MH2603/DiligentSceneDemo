#pragma once

#include <string>

#include "Camera/OrbitCamera.h"
#include "Render/Renderer.h"
#include "Scene/Scene.h"

struct AppConfig
{
    std::string ModelPath;
    std::string EnvironmentMapPath;
};

// Platform-independent application. The platform layer owns the window and
// the main loop, and calls into this class:
//
//   Initialize() -> { OnXxx() input, Resize(), Frame(), [platform swap] }* -> Shutdown()
class Application
{
public:
    ~Application() { Shutdown(); }

    bool Initialize(const RendererCreateInfo& rendererCI, const AppConfig& config);
    void Shutdown();

    void Frame(double elapsedSeconds);
    void Resize(Diligent::Uint32 width, Diligent::Uint32 height); // 0,0 = re-query surface

    // Mobile lifecycle (Android): window destroyed / recreated.
    void OnSurfaceLost() { m_Renderer.SuspendSurface(); }
    bool OnSurfaceRestored(const Diligent::NativeWindow& window) { return m_Renderer.ResumeSurface(window); }

    // Input, already translated by the platform layer.
    void OnOrbit(float dxPixels, float dyPixels) { m_Camera.Orbit(dxPixels, dyPixels); }
    void OnZoom(float wheelSteps) { m_Camera.Zoom(wheelSteps); }
    void OnResetCamera() { m_Camera.Reset(); }

    // Saves the next rendered frame to a PNG (verification aid).
    void RequestScreenshot(std::string path) { m_ScreenshotPath = std::move(path); }

private:
    // Declaration order matters for destruction: Scene must die before Renderer.
    Renderer    m_Renderer;
    Scene       m_Scene;
    OrbitCamera m_Camera;
    std::string m_ScreenshotPath;
    bool        m_Initialized = false;
};
