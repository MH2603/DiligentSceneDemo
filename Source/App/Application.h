#pragma once

#include <memory>
#include <string>
#include <vector>

#include "App/AppArgs.h"
#include "App/FrameMetrics.h"
#include "Camera/OrbitCamera.h"
#include "Render/Renderer.h"
#include "Scenes/Common/DemoSceneContext.h"
#include "Scenes/Common/SceneManager.h"
#include "Scenes/Common/SceneRegistry.h"
#include "UI/ImGuiLayer.h"

// Platform-independent application. The platform layer owns the window and
// the main loop, and calls into this class:
//
//   Initialize() -> { OnXxx() input, Resize(), Frame(), [platform swap] }* -> Shutdown()
//
// It owns the shared services (renderer, UI, camera) and the scene manager,
// which owns the one active demo scene.
class Application
{
public:
    Application();
    ~Application();

    // rendererCI.EnvironmentMapPath / ShaderDirectory default to config.AssetRoot-based paths.
    bool Initialize(const RendererCreateInfo& rendererCI, const AppConfig& config);
    void Shutdown();

    void Frame(double elapsedSeconds);
    void Resize(Diligent::Uint32 width, Diligent::Uint32 height); // 0,0 = re-query surface

    // Mobile lifecycle (Android): window destroyed / recreated.
    void OnSurfaceLost() { m_Renderer.SuspendSurface(); }
    bool OnSurfaceRestored(const Diligent::NativeWindow& window) { return m_Renderer.ResumeSurface(window); }

    // Input, already translated by the platform layer. The UI gets it first;
    // what the UI doesn't consume goes to the scene (Interact mode) or the camera.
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

    // True when the app wants to exit (e.g. --cycle-scenes finished). Desktop honors it.
    bool WantsQuit() const { return m_QuitRequested; }

private:
    void BuildUI();
    void BuildParameterPanel();
    void BuildDebugPanel();
    void BuildOverlay();
    void UpdateSceneCycling();
    void ApplyScriptedPointer();
    void WriteMetrics();
    PointerEvent MakePointerEvent(PointerEvent::Type type) const;

    // Declaration order matters for destruction (reverse): the scene manager and
    // the UI release GPU objects before the Renderer releases the device.
    Renderer                      m_Renderer;
    OrbitCamera                   m_Camera;
    SceneRegistry                 m_Registry;
    DemoSceneContext              m_SceneContext;
    std::unique_ptr<SceneManager> m_Scenes;
    ImGuiLayer                    m_UI;

    AppConfig   m_Config;
    std::string m_ScreenshotPath;
    bool        m_Initialized   = false;
    bool        m_QuitRequested = false;

    // Pointer state. Primary button drives the scene in Interact mode, else orbits.
    bool  m_InteractMode = false;
    bool  m_OrbitDrag    = false;
    bool  m_SceneDrag    = false;
    float m_PointerX = 0, m_PointerY = 0;

    Diligent::Uint32 m_SurfaceW = 0, m_SurfaceH = 0; // last size reported to the scene

    // Timing, metrics, debug controls
    FrameMetrics  m_Metrics;
    uint64_t      m_FrameIndex      = 0;   // frames since start (scripted pointer events use it)
    double        m_LastFrameStart  = -1;  // seconds, steady clock
    bool          m_ShowOverlay     = true;
    bool          m_Paused          = false;
    float         m_TimeScale       = 1.0f;
    QualityPreset m_PendingQuality  = QualityPreset::Medium;

    // --cycle-scenes
    std::vector<std::string> m_CycleList;
    size_t                   m_CycleIndex       = 0;
    int                      m_CyclesDone       = 0;
    int                      m_FramesInScene    = 0;
};
