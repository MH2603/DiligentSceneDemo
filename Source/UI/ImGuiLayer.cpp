#include "UI/ImGuiLayer.h"

#include <algorithm>

#include "Graphics/GraphicsEngine/interface/RenderDevice.h"
#include "Graphics/GraphicsEngine/interface/DeviceContext.h"
#include "Graphics/GraphicsEngine/interface/SwapChain.h"
#include "Imgui/interface/ImGuiImplDiligent.hpp"
#include "imgui.h"

using namespace Diligent;

ImGuiLayer::ImGuiLayer()  = default;
ImGuiLayer::~ImGuiLayer() { Shutdown(); }

bool ImGuiLayer::Initialize(IRenderDevice* pDevice, const SwapChainDesc& scDesc, float uiScale)
{
    // The base implementation creates the ImGui context and the GPU renderer;
    // we do the platform part (display size, time, input) ourselves.
    m_Impl = std::make_unique<ImGuiImplDiligent>(ImGuiDiligentCreateInfo{pDevice, scDesc});

    ImGuiIO& io            = ImGui::GetIO();
    io.BackendPlatformName = "DiligentSceneDemo";
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

    ImGui::StyleColorsDark();
    ImGuiStyle& style      = ImGui::GetStyle();
    style.WindowRounding   = 4.0f;
    style.FrameRounding    = 3.0f;
    style.Colors[ImGuiCol_WindowBg].w = 0.88f;

    SetUIScale(uiScale);
    return true;
}

void ImGuiLayer::Shutdown()
{
    m_Impl.reset(); // destroys GPU objects, then the ImGui context
}

void ImGuiLayer::SetUIScale(float uiScale)
{
    m_UIScale = std::clamp(uiScale, 0.5f, 8.0f);
    if (m_Impl)
        ImGui::GetIO().DisplayFramebufferScale = ImVec2{m_UIScale, m_UIScale};
}

void ImGuiLayer::BeginFrame(Uint32 surfaceWidth, Uint32 surfaceHeight, float deltaSeconds)
{
    ImGuiIO& io                = ImGui::GetIO();
    io.DisplayFramebufferScale = ImVec2{m_UIScale, m_UIScale};
    io.DisplaySize             = ImVec2{static_cast<float>(surfaceWidth) / m_UIScale, static_cast<float>(surfaceHeight) / m_UIScale};
    io.DeltaTime               = deltaSeconds > 0.0f ? deltaSeconds : 1.0f / 60.0f;
    // Identity: we never pre-rotate (the compositor handles display rotation).
    m_Impl->NewFrame(surfaceWidth, surfaceHeight, SURFACE_TRANSFORM_IDENTITY);
}

void ImGuiLayer::Render(IDeviceContext* pContext)
{
    m_Impl->Render(pContext);
}

void ImGuiLayer::AddPointerPos(float xPixels, float yPixels)
{
    if (m_Impl)
        ImGui::GetIO().AddMousePosEvent(xPixels / m_UIScale, yPixels / m_UIScale);
}

void ImGuiLayer::AddPointerButton(int button, bool down)
{
    if (m_Impl && button >= 0 && button < ImGuiMouseButton_COUNT)
        ImGui::GetIO().AddMouseButtonEvent(button, down);
}

void ImGuiLayer::AddWheel(float dx, float dy)
{
    if (m_Impl)
        ImGui::GetIO().AddMouseWheelEvent(dx, dy);
}

void ImGuiLayer::AddKey(int imguiKey, bool down)
{
    if (m_Impl && imguiKey != ImGuiKey_None)
        ImGui::GetIO().AddKeyEvent(static_cast<ImGuiKey>(imguiKey), down);
}

void ImGuiLayer::AddText(unsigned int codepoint)
{
    if (m_Impl)
        ImGui::GetIO().AddInputCharacter(codepoint);
}

bool ImGuiLayer::WantsPointer() const
{
    return m_Impl && ImGui::GetIO().WantCaptureMouse;
}

bool ImGuiLayer::WantsKeyboard() const
{
    return m_Impl && ImGui::GetIO().WantCaptureKeyboard;
}
