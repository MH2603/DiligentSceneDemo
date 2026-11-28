#pragma once

#include <memory>
#include <string>

#include "Graphics/GraphicsEngine/interface/RenderDevice.h"
#include "Graphics/GraphicsEngine/interface/DeviceContext.h"
#include "Graphics/GraphicsEngine/interface/SwapChain.h"
#include "Platforms/interface/NativeWindow.h"
#include "Common/interface/RefCntAutoPtr.hpp"
#include "Common/interface/BasicMath.hpp"
#include "Graphics/GraphicsEngine/interface/Shader.h"

#include "Render/GraphicsCapabilities.h"

class GltfModelSet;
struct GltfModel;
class OrbitCamera;
struct FrameStats;

namespace Diligent
{
class GLTF_PBR_Renderer;
class DurationQueryHelper;
} // namespace Diligent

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

    // Directory holding the scenes' HLSL sources (Assets/Shaders), searched by CreateShader().
    std::string ShaderDirectory;
};

// Lighting for the shared PBR path (DrawGltf).
struct PbrLighting
{
    Diligent::float3 Direction = Diligent::normalize(Diligent::float3{0.5f, -0.6f, 0.3f});
    float            Intensity = 3.0f; // directional light
    float            IBLScale  = 1.0f; // environment (image-based) light
};

// Owns the Diligent device, context, swap chain and the shared PBR renderer + IBL.
// Platform-independent, and independent of any demo scene: scenes draw
// through DrawGltf() or their own pipelines (created with CreateShader()).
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
    void PrepareModel(GltfModel& model);

    // Binds the back buffer + depth and clears them. clearColor is linear; it is
    // sRGB-encoded for non-sRGB back buffers, like shader output is.
    void BeginFrame(const Diligent::float4& clearColorLinear);

    // Draws glTF models with the shared PBR pipeline and IBL (opaque/mask, then blend).
    void DrawGltf(GltfModelSet& models, const OrbitCamera& camera, const PbrLighting& lighting, FrameStats& stats);

    void Present();

    // HLSL shader from ShaderDirectory (e.g. "Empty/Triangle.vsh"), with the
    // common macros (CONVERT_OUTPUT_TO_SRGB) plus any extra ones. Null on failure (logged).
    Diligent::RefCntAutoPtr<Diligent::IShader> CreateShader(const char*                     name,
                                                            const char*                     filePath,
                                                            Diligent::SHADER_TYPE           type,
                                                            const char*                     entryPoint = "main",
                                                            const Diligent::ShaderMacroArray& extraMacros = {}) const;

    const GraphicsCapabilities& Caps() const { return m_Caps; }

    // Shared image-based lighting (precomputed from the environment map), for custom
    // shaders that want reflections/ambient consistent with the PBR scenes.
    // Prefiltered: cube map, roughness in mips (mip 0 = mirror). Irradiance: diffuse cube.
    Diligent::ITextureView* PrefilteredEnvironmentSRV() const { return m_pPrefilteredEnvSRV; }
    Diligent::ITextureView* IrradianceSRV() const { return m_pIrradianceSRV; }
    PbrLighting             DefaultLighting() const { return PbrLighting{}; }

    // GPU frame timing with timestamp queries (when Caps().TimestampQueries).
    // Results arrive a few frames late; LastGpuFrameMs() < 0 means not available.
    void   BeginGpuTiming();
    void   EndGpuTiming();
    double LastGpuFrameMs() const { return m_LastGpuMs; }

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

    GraphicsCapabilities                                         m_Caps;
    std::unique_ptr<Diligent::DurationQueryHelper>               m_GpuTimer;
    double                                                       m_LastGpuMs = -1;
    bool                                                         m_GpuTimingActive = false;
    Diligent::RefCntAutoPtr<Diligent::IShaderSourceInputStreamFactory> m_pShaderFactory;

    bool m_PlatformPresents = false;
    bool m_SurfaceSuspended = false;

    Diligent::RENDER_DEVICE_TYPE m_DeviceType = Diligent::RENDER_DEVICE_TYPE_UNDEFINED;
    Diligent::SwapChainDesc      m_SwapChainDesc; // kept to recreate the swap chain
};
