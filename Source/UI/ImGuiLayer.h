#pragma once

#include <memory>

#include "Common/interface/BasicMath.hpp"

namespace Diligent
{
struct IRenderDevice;
struct IDeviceContext;
struct SwapChainDesc;
class ImGuiImplDiligent;
} // namespace Diligent

// Owns the Dear ImGui context and Diligent's ImGui renderer. Platform-independent:
// input arrives already translated (see Application::OnPointer*/OnKey/OnText),
// display size and time step come from the Application each frame.
//
// Coordinates: the platform reports pointer positions in render-surface pixels.
// ImGui works in logical units = pixels / UIScale, so the UI has the same
// physical size on Retina, HiDPI browsers and phones (UIScale = content scale,
// devicePixelRatio, or density/160).
class ImGuiLayer
{
public:
    ImGuiLayer();
    ~ImGuiLayer();
    ImGuiLayer(const ImGuiLayer&)            = delete;
    ImGuiLayer& operator=(const ImGuiLayer&) = delete;

    bool Initialize(Diligent::IRenderDevice* pDevice, const Diligent::SwapChainDesc& scDesc, float uiScale);
    void Shutdown(); // releases GPU objects and the ImGui context
    bool IsInitialized() const { return m_Impl != nullptr; }

    void SetUIScale(float uiScale);
    float UIScale() const { return m_UIScale; }

    // Starts a UI frame: after this, ImGui:: calls are valid until Render().
    void BeginFrame(Diligent::Uint32 surfaceWidth, Diligent::Uint32 surfaceHeight, float deltaSeconds);
    // Draws the UI into the currently bound render target.
    void Render(Diligent::IDeviceContext* pContext);

    // Input forwarding. Positions in surface pixels.
    void AddPointerPos(float xPixels, float yPixels);
    void AddPointerButton(int button, bool down);
    void AddWheel(float dx, float dy);
    void AddKey(int imguiKey, bool down); // ImGuiKey
    void AddText(unsigned int codepoint);

    // True when the UI consumes the pointer / keyboard this frame.
    bool WantsPointer() const;
    bool WantsKeyboard() const;

private:
    std::unique_ptr<Diligent::ImGuiImplDiligent> m_Impl;
    float                                        m_UIScale = 1.0f;
};
