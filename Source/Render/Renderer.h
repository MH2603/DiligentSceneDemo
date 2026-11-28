#pragma once

#include <memory>
#include <string>

#include "Graphics/GraphicsEngine/interface/RenderDevice.h"
#include "Graphics/GraphicsEngine/interface/DeviceContext.h"
#include "Graphics/GraphicsEngine/interface/SwapChain.h"
#include "Platforms/interface/NativeWindow.h"
#include "Common/interface/RefCntAutoPtr.hpp"
#include "Common/interface/BasicMath.hpp"

class Scene;
struct SceneModel;
class OrbitCamera;

namespace Diligent
{
class GLTF_PBR_Renderer;
}

// Everything the platform layer must provide to create the GPU device.
// This is the only place where platform-specific data enters the renderer,
// and it is just Diligent's own NativeWindow struct.
struct RendererCreateInfo
{
    Diligent::RENDER_DEVICE_TYPE DeviceType = Diligent::RENDER_DEVICE_TYPE_UNDEFINED;
    Diligent::NativeWindow       Window;
    Diligent::Uint32             Width  = 0; // framebuffer size in pixels
    Diligent::Uint32             Height = 0;

    // OpenGL on macOS and the Web: the platform swaps buffers itself
    // (glfwSwapBuffers / browser), so Renderer::Present() must not.
    bool PlatformPresents = false;

    // Equirectangular HDR/LDR environment map used for image-based lighting.
    std::string EnvironmentMapPath;
};

// Owns the Diligent device, context, swap chain and the PBR renderer.
// Platform-independent.
class Renderer
{
public:
    Renderer();
    ~Renderer();
    Renderer(const Renderer&)            = delete;
    Renderer& operator=(const Renderer&) = delete;

    bool Initialize(const RendererCreateInfo& ci);
    void Shutdown();

    // width = height = 0: re-query the surface size (Android has no reliable
    // resize events, so the platform calls this every frame).
    void Resize(Diligent::Uint32 width, Diligent::Uint32 height);

    // Mobile lifecycle: the OS destroys the window when the app is paused.
    // GPU resources (models, textures, PSOs) survive; only the surface goes.
    void SuspendSurface();
    bool ResumeSurface(const Diligent::NativeWindow& window);
    bool HasSurface() const { return m_pSwapChain != nullptr && !m_SurfaceSuspended; }

    // Creates SRBs for a freshly loaded model and binds IBL textures.
    void PrepareModel(SceneModel& model);

    void Render(Scene& scene, const OrbitCamera& camera);
    void Present();

    // Reads back the current back buffer and writes it as PNG. Call after
    // Render() and before Present(). Debug/verification aid; stalls the GPU.
    bool SaveBackBuffer(const std::string& pngPath);

    Diligent::IRenderDevice*  Device() const { return m_pDevice; }
    Diligent::IDeviceContext* Context() const { return m_pContext; }

    // Current swap chain description (the last known one while the surface is suspended).
    const Diligent::SwapChainDesc& SwapChainDescription() const;

    float AspectRatio() const;
    bool  IsNegativeOneToOneZ() const;

private:
    bool CreateDevice(const RendererCreateInfo& ci);
    bool CreatePBRRenderer();
    void LoadEnvironment(const std::string& path);

    Diligent::RefCntAutoPtr<Diligent::IRenderDevice>  m_pDevice;
    Diligent::RefCntAutoPtr<Diligent::IDeviceContext> m_pContext;
    Diligent::RefCntAutoPtr<Diligent::ISwapChain>     m_pSwapChain;

    std::unique_ptr<Diligent::GLTF_PBR_Renderer> m_PBR;
    Diligent::Uint64                             m_PSOFlags = 0;

    Diligent::RefCntAutoPtr<Diligent::IBuffer>      m_pFrameAttribsCB;
    Diligent::RefCntAutoPtr<Diligent::ITextureView> m_pIrradianceSRV;
    Diligent::RefCntAutoPtr<Diligent::ITextureView> m_pPrefilteredEnvSRV;

    Diligent::float3 m_LightDirection;
    float            m_LightIntensity = 3.0f;

    bool m_PlatformPresents = false;
    bool m_SurfaceSuspended = false;

    Diligent::RENDER_DEVICE_TYPE m_DeviceType = Diligent::RENDER_DEVICE_TYPE_UNDEFINED;
    Diligent::SwapChainDesc      m_SwapChainDesc; // kept to recreate the swap chain
};
