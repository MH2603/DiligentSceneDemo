#pragma once

#include <string>

#include "Camera/OrbitCamera.h"
#include "Render/Renderer.h"
#include "Scene/Scene.h"
#include "UI/ImGuiLayer.h"

struct AppConfig
{
    std::string ModelPath;
    std::string EnvironmentMapPath;
    float       UIScale = 1.0f; // physical pixels per UI unit (content scale / devicePixelRatio / density)
    bool        ShowUI  = true; // false: no ImGui at all (pixel-exact screenshots of the 3D view)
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

    // Input, already translated by the platform layer. The UI gets it first;
    // whatever the UI doesn't consume drives the viewport (camera).
    //   positions: render-surface pixels, origin top-left
    //   button:    0 = primary (left mouse / first finger), 1 = right, 2 = middle
    //   wheel:     + = scroll up = zoom in
    //   key:       ImGuiKey value (imgui.h is platform-independent)
    void OnPointerMove(float xPixels, float yPixels);
    void OnPointerButton(int button, bool down);
    void OnWheel(float steps);
    void OnKey(int imguiKey, bool down);
    void OnText(unsigned int codepoint);
    void SetUIScale(float uiScale) { m_UI.SetUIScale(uiScale); }

    // Direct camera control for gestures the platform recognizes itself (pinch)
    // and for scripted tests. Orbit deltas are in UI units (points / CSS px / dp).
    void OnOrbit(float dx, float dy) { m_Camera.Orbit(dx, dy); }
    void OnZoom(float wheelSteps) { m_Camera.Zoom(wheelSteps); }
    void OnResetCamera() { m_Camera.Reset(); }

    // Saves the next rendered frame to a PNG (verification aid).
    void RequestScreenshot(std::string path) { m_ScreenshotPath = std::move(path); }

private:
    void BuildUI(float deltaSeconds);

    // Declaration order matters for destruction: GPU users (Scene, UI) must die before Renderer.
    Renderer    m_Renderer;
    Scene       m_Scene;
    ImGuiLayer  m_UI;
    OrbitCamera m_Camera;
    std::string m_ScreenshotPath;
    bool        m_Initialized = false;
    bool        m_ShowUI      = true;

    // Viewport drag state (pointer pressed outside the UI).
    bool  m_ViewportDrag = false;
    float m_PointerX = 0, m_PointerY = 0;
};
