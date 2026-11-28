#include "Render/Renderer.h"

#include <algorithm>
#include <fstream>

#if DEMO_HAS_GL
#    include "Graphics/GraphicsEngineOpenGL/interface/EngineFactoryOpenGL.h"
#endif
#if DEMO_HAS_VULKAN
#    include "Graphics/GraphicsEngineVulkan/interface/EngineFactoryVk.h"
#endif
#if DEMO_HAS_WEBGPU
#    include "Graphics/GraphicsEngineWebGPU/interface/EngineFactoryWebGPU.h"
#    if PLATFORM_WEB
#        include <webgpu/webgpu.h> // emscripten_webgpu_get_device()
#    endif
#endif

#include "Graphics/GraphicsAccessories/interface/ColorConversion.h"
#include "Graphics/GraphicsTools/interface/MapHelper.hpp"
#include "Graphics/GraphicsTools/interface/DurationQueryHelper.hpp"
#include "Graphics/GraphicsTools/interface/GraphicsUtilities.h"
#include "TextureLoader/interface/TextureUtilities.h"
#include "TextureLoader/interface/Image.h"
#include "Primitives/interface/DataBlob.h"
#include "PBR/interface/GLTF_PBR_Renderer.hpp"
#if PLATFORM_ANDROID && DEMO_HAS_GL
#    include <EGL/egl.h>
#    include "Graphics/GraphicsEngineOpenGL/interface/RenderDeviceGLES.h"
#endif

#include "Camera/OrbitCamera.h"
#include "Render/GltfModelSet.h"
#include "Scenes/Common/SceneTypes.h"

namespace Diligent
{
namespace HLSL
{
// C++ mirrors of the HLSL constant-buffer layouts used by the PBR shaders.
#include "Shaders/Common/public/BasicStructures.fxh"
#include "Shaders/PBR/public/PBR_Structures.fxh"
#include "Shaders/PBR/private/RenderPBR_Structures.fxh"
} // namespace HLSL
} // namespace Diligent

using namespace Diligent;

Renderer::Renderer() = default;

Renderer::~Renderer()
{
    Shutdown();
}

bool Renderer::Initialize(const RendererCreateInfo& ci)
{
    m_PlatformPresents = ci.PlatformPresents;

    if (!CreateDevice(ci))
        return false;

    // Swap chains created for an existing GL context start with a dummy size
    // on macOS, so always apply the real framebuffer size.
    Resize(ci.Width, ci.Height);

    m_Caps.Query(m_pDevice, m_pSwapChain);
    m_Caps.Log();
    if (m_Caps.TimestampQueries)
        m_GpuTimer = std::make_unique<DurationQueryHelper>(m_pDevice, 4);

    if (!ci.ShaderDirectory.empty())
        m_pDevice->GetEngineFactory()->CreateDefaultShaderSourceStreamFactory(ci.ShaderDirectory.c_str(), &m_pShaderFactory);

    if (!CreatePBRRenderer())
        return false;

    LoadEnvironment(ci.EnvironmentMapPath);
    return true;
}

bool Renderer::CreateDevice(const RendererCreateInfo& ci)
{
    SwapChainDesc scDesc; // defaults: RGBA8_UNORM_SRGB color, D32_FLOAT depth
    // Let the compositor handle display rotation, so the projection never
    // needs a pre-rotation matrix (Android Vulkan would otherwise pick one).
    scDesc.PreTransform = SURFACE_TRANSFORM_IDENTITY;
    m_DeviceType        = ci.DeviceType;

    switch (ci.DeviceType)
    {
#if DEMO_HAS_GL
        case RENDER_DEVICE_TYPE_GL:
        {
            // Static linking: the factory function is available directly.
            IEngineFactoryOpenGL* pFactory = GetEngineFactoryOpenGL();

            EngineGLCreateInfo engineCI;
            engineCI.Window = ci.Window;
            // macOS: the GL context must already be current on this thread
            // (created by the platform layer); Diligent attaches to it.
            // Web: Diligent creates a WebGL 2 context on Window.pCanvasId.
#if PLATFORM_WEB
            engineCI.WebGLAttribs.Alpha           = false; // opaque canvas
            engineCI.WebGLAttribs.PowerPreference = WEBGL_POWER_PREFERENCE_HIGH_PERFORMANCE;
#endif
            pFactory->CreateDeviceAndSwapChainGL(engineCI, &m_pDevice, &m_pContext, scDesc, &m_pSwapChain);
            break;
        }
#endif
#if DEMO_HAS_VULKAN
        case RENDER_DEVICE_TYPE_VULKAN:
        {
            IEngineFactoryVk* pFactory = GetEngineFactoryVk();

            EngineVkCreateInfo engineCI;
            pFactory->CreateDeviceAndContextsVk(engineCI, &m_pDevice, &m_pContext);
            if (m_pDevice)
                pFactory->CreateSwapChainVk(m_pDevice, m_pContext, scDesc, ci.Window, &m_pSwapChain);
            break;
        }
#endif
#if DEMO_HAS_WEBGPU
        case RENDER_DEVICE_TYPE_WEBGPU:
        {
            IEngineFactoryWebGPU* pFactory = GetEngineFactoryWebGPU();

            EngineWebGPUCreateInfo engineCI;
#    if PLATFORM_WEB
            // On the Web the device is created asynchronously in JavaScript
            // before main() (Module.preinitializedWebGPUDevice); attach to it.
            WGPUDevice   wgpuDevice   = emscripten_webgpu_get_device();
            WGPUInstance wgpuInstance = wgpuCreateInstance(nullptr);
            pFactory->AttachToWebGPUDevice(wgpuInstance, nullptr, wgpuDevice, engineCI, &m_pDevice, &m_pContext);
#    else
            pFactory->CreateDeviceAndContextsWebGPU(engineCI, &m_pDevice, &m_pContext);
#    endif
            if (m_pDevice)
                pFactory->CreateSwapChainWebGPU(m_pDevice, m_pContext, scDesc, ci.Window, &m_pSwapChain);
            break;
        }
#endif
        default:
            LOG_ERROR_MESSAGE("Requested render device type is not supported in this build");
            return false;
    }

    if (!m_pDevice || !m_pContext || !m_pSwapChain)
    {
        LOG_ERROR_MESSAGE("Failed to create Diligent render device / swap chain");
        return false;
    }

    m_SwapChainDesc = m_pSwapChain->GetDesc();

    const RenderDeviceInfo& info = m_pDevice->GetDeviceInfo();
    LOG_INFO_MESSAGE("Render device: ", GetRenderDeviceTypeString(info.Type), " ", info.APIVersion.Major, ".", info.APIVersion.Minor);
    return true;
}

bool Renderer::CreatePBRRenderer()
{
    const SwapChainDesc& scDesc = m_pSwapChain->GetDesc();

    GLTF_PBR_Renderer::CreateInfo rendererCI;
    rendererCI.NumRenderTargets      = 1;
    rendererCI.RTVFormats[0]         = scDesc.ColorBufferFormat;
    rendererCI.DSVFormat             = scDesc.DepthBufferFormat;
    rendererCI.FrontCounterClockwise = true; // glTF winding (see Scene::LoadModel)
    rendererCI.PackMatrixRowMajor    = true; // Diligent float4x4 is row-major
    rendererCI.MaxLightCount         = 1;
    // Morph targets use a StructuredBuffer, which macOS GL 4.1 (and WebGL 2)
    // lack. DiligentFX only auto-disables this for GLES < 3.1, so do it here.
    // Static scenes don't need morph targets anyway.
    rendererCI.MaxActiveMorphTargetCount = 0;

    // sRGB texture views need TextureSubresourceViews; otherwise convert in shader.
    rendererCI.TexColorConversionMode = m_pDevice->GetDeviceInfo().Features.TextureSubresourceViews ?
        GLTF_PBR_Renderer::CreateInfo::TEX_COLOR_CONVERSION_MODE_NONE :
        GLTF_PBR_Renderer::CreateInfo::TEX_COLOR_CONVERSION_MODE_SRGB_TO_LINEAR;

    m_PBR = std::make_unique<GLTF_PBR_Renderer>(m_pDevice, nullptr, m_pContext, rendererCI);

    GLTF_PBR_Renderer::PSO_FLAGS flags = GLTF_PBR_Renderer::PSO_FLAG_DEFAULT | GLTF_PBR_Renderer::PSO_FLAG_ENABLE_TEXCOORD_TRANSFORM;
    // A non-sRGB back buffer (e.g. GL on macOS without sRGB framebuffer)
    // needs the shader to encode its output to sRGB.
    if (scDesc.ColorBufferFormat == TEX_FORMAT_RGBA8_UNORM || scDesc.ColorBufferFormat == TEX_FORMAT_BGRA8_UNORM)
        flags |= GLTF_PBR_Renderer::PSO_FLAG_CONVERT_OUTPUT_TO_SRGB;
    m_PSOFlags = static_cast<Uint64>(flags);

    CreateUniformBuffer(m_pDevice, m_PBR->GetPRBFrameAttribsSize(), "PBR frame attribs", &m_pFrameAttribsCB);
    if (!m_pFrameAttribsCB)
        return false;

    StateTransitionDesc barrier{m_pFrameAttribsCB, RESOURCE_STATE_UNKNOWN, RESOURCE_STATE_CONSTANT_BUFFER, STATE_TRANSITION_FLAG_UPDATE_STATE};
    m_pContext->TransitionResourceStates(1, &barrier);

    // IBL cubemaps (filled from the environment map in LoadEnvironment).
    // (No sheen map: the sheen extension is not enabled in this renderer.)
    RefCntAutoPtr<ITexture> pIrradiance  = m_PBR->CreateIrradianceCube(m_pContext, "Irradiance cube");
    RefCntAutoPtr<ITexture> pPrefiltered = m_PBR->CreatePrefilteredEnvMap(m_pContext, "Prefiltered env map");
    if (!pIrradiance || !pPrefiltered)
    {
        LOG_ERROR_MESSAGE("Failed to create IBL cubemaps");
        return false;
    }
    m_pIrradianceSRV     = pIrradiance->GetDefaultView(TEXTURE_VIEW_SHADER_RESOURCE);
    m_pPrefilteredEnvSRV = pPrefiltered->GetDefaultView(TEXTURE_VIEW_SHADER_RESOURCE);
    return true;
}

void Renderer::LoadEnvironment(const std::string& path)
{
    if (path.empty())
        return;

    RefCntAutoPtr<ITexture> pEnvMap;
    CreateTextureFromFile(path.c_str(), TextureLoadInfo{"Environment map"}, m_pDevice, &pEnvMap);
    if (!pEnvMap)
    {
        // Not fatal: the model still renders with the directional light only.
        LOG_ERROR_MESSAGE("Failed to load environment map '", path, "'; IBL will be black");
        return;
    }

    StateTransitionDesc barrier{pEnvMap, RESOURCE_STATE_UNKNOWN, RESOURCE_STATE_SHADER_RESOURCE, STATE_TRANSITION_FLAG_UPDATE_STATE};
    m_pContext->TransitionResourceStates(1, &barrier);

    PBR_Renderer::PrecomputeCubemapsAttribs attribs;
    attribs.pEnvironmentMapSRV       = pEnvMap->GetDefaultView(TEXTURE_VIEW_SHADER_RESOURCE);
    attribs.pIrradianceCube          = m_pIrradianceSRV->GetTexture();
    attribs.pPrefilteredEnvMap       = m_pPrefilteredEnvSRV->GetTexture();
    attribs.SphereMapRow0IsNegativeY = true;
    m_PBR->PrecomputeCubemaps(m_pContext, attribs);
    // pEnvMap is released here; only the precomputed cubemaps are kept.
}

void Renderer::PrepareModel(GltfModel& model)
{
    model.Bindings = m_PBR->CreateResourceBindings(*model.Model, m_pFrameAttribsCB);
    for (RefCntAutoPtr<IShaderResourceBinding>& pSRB : model.Bindings.MaterialSRB)
    {
        if (pSRB)
            m_PBR->SetIBLResourceViews(pSRB, m_pIrradianceSRV, m_pPrefilteredEnvSRV);
    }
}

void Renderer::Resize(Uint32 width, Uint32 height)
{
    if (HasSurface() && ((width > 0 && height > 0) || (width == 0 && height == 0)))
        m_pSwapChain->Resize(width, height, SURFACE_TRANSFORM_IDENTITY);
}

const SwapChainDesc& Renderer::SwapChainDescription() const
{
    // Swap chain may be gone while the app is paused (mobile).
    return m_pSwapChain ? m_pSwapChain->GetDesc() : m_SwapChainDesc;
}

float Renderer::AspectRatio() const
{
    const SwapChainDesc& d = SwapChainDescription();
    return d.Height > 0 ? static_cast<float>(d.Width) / static_cast<float>(d.Height) : 1.0f;
}

bool Renderer::IsNegativeOneToOneZ() const
{
    return m_pDevice->GetDeviceInfo().NDC.MinZ == -1;
}

void Renderer::SuspendSurface()
{
    if (!m_pDevice || m_SurfaceSuspended)
        return;
    m_pContext->Flush();
    m_pContext->WaitForIdle();
#if DEMO_HAS_VULKAN
    if (m_DeviceType == RENDER_DEVICE_TYPE_VULKAN)
        m_pSwapChain.Release(); // the VkSurface belongs to the dying window
#endif
#if PLATFORM_ANDROID && DEMO_HAS_GL
    if (m_DeviceType == RENDER_DEVICE_TYPE_GL)
    {
        // Destroys the EGL surface; the context (and all GL objects) stay alive.
        const EGLDisplay display = eglGetCurrentDisplay();
        if (RefCntAutoPtr<IRenderDeviceGLES> pGLES{m_pDevice, IID_RenderDeviceGLES})
            pGLES->Suspend();
        // Diligent's Suspend() rebinds the context with no surface, which fails
        // silently without EGL_KHR_surfaceless_context (e.g. the emulator); the
        // destroyed surface then stays current and Resume() re-attaches to it,
        // so every eglSwapBuffers fails. Unbinding the context always works,
        // and Resume() creates a new surface and makes the context current again.
        if (display != EGL_NO_DISPLAY)
            eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    }
#endif
    m_SurfaceSuspended = true;
    LOG_INFO_MESSAGE("Surface suspended");
}

bool Renderer::ResumeSurface(const NativeWindow& window)
{
    if (!m_pDevice || !m_SurfaceSuspended)
        return HasSurface();

    bool ok = false;
#if DEMO_HAS_VULKAN
    if (m_DeviceType == RENDER_DEVICE_TYPE_VULKAN)
    {
        GetEngineFactoryVk()->CreateSwapChainVk(m_pDevice, m_pContext, m_SwapChainDesc, window, &m_pSwapChain);
        ok = m_pSwapChain != nullptr;
    }
#endif
#if PLATFORM_ANDROID && DEMO_HAS_GL
    if (m_DeviceType == RENDER_DEVICE_TYPE_GL)
    {
        RefCntAutoPtr<IRenderDeviceGLES> pGLES{m_pDevice, IID_RenderDeviceGLES};
        ok = pGLES && pGLES->Resume(static_cast<ANativeWindow*>(window.pAWindow)) == EGL_SUCCESS;
    }
#endif
    (void)window;
    m_SurfaceSuspended = !ok;
    if (ok)
        Resize(0, 0);
    LOG_INFO_MESSAGE(ok ? "Surface resumed" : "Failed to resume surface");
    return ok;
}

void Renderer::BeginFrame(const float4& clearColorLinear)
{
    if (!HasSurface())
        return;

    ITextureView* pRTV = m_pSwapChain->GetCurrentBackBufferRTV();
    ITextureView* pDSV = m_pSwapChain->GetDepthBufferDSV();
    m_pContext->SetRenderTargets(1, &pRTV, pDSV, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);

    // Clear color is specified in linear space. With a non-sRGB back buffer
    // (e.g. WebGL, GL without sRGB framebuffer) encode it like the PBR shader
    // does (PSO_FLAG_CONVERT_OUTPUT_TO_SRGB), so all backends look the same.
    float4 clearColor = clearColorLinear;
    if (m_Caps.NonSRGBBackBuffer)
        clearColor = LinearToSRGBA(clearColor);
    m_pContext->ClearRenderTarget(pRTV, clearColor.Data(), RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
    m_pContext->ClearDepthStencil(pDSV, CLEAR_DEPTH_FLAG, 1.f, 0, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
}

void Renderer::DrawGltf(GltfModelSet& models, const OrbitCamera& camera, const PbrLighting& lighting, FrameStats& stats)
{
    if (!HasSurface() || models.Models().empty())
        return;

    // ---- Per-frame constants: camera, light, renderer parameters ----------
    {
        const SwapChainDesc& sc       = m_pSwapChain->GetDesc();
        const float4x4       view     = camera.View();
        const float4x4       proj     = camera.Proj();
        const float4x4       viewProj = view * proj;

        MapHelper<HLSL::PBRFrameAttribs> frame{m_pContext, m_pFrameAttribsCB, MAP_WRITE, MAP_FLAG_DISCARD};

        HLSL::CameraAttribs& cam = frame->Camera;
        cam.f4ViewportSize       = float4{static_cast<float>(sc.Width), static_cast<float>(sc.Height), 1.f / sc.Width, 1.f / sc.Height};
        cam.SetClipPlanes(camera.NearZ(), camera.FarZ());
        cam.fHandness    = view.Determinant() > 0 ? 1.f : -1.f;
        cam.mView        = view;
        cam.mProj        = proj;
        cam.mViewProj    = viewProj;
        cam.mViewInv     = view.Inverse();
        cam.mProjInv     = proj.Inverse();
        cam.mViewProjInv = viewProj.Inverse();
        cam.f4Position   = float4{camera.Position(), 1};
        frame->PrevCamera = cam; // static scene: no motion vectors

        // Light data immediately follows PBRFrameAttribs in the buffer.
        GLTF::Light light;
        light.Type      = GLTF::Light::TYPE::DIRECTIONAL;
        light.Intensity = lighting.Intensity;
        HLSL::PBRLightAttribs* pLights = reinterpret_cast<HLSL::PBRLightAttribs*>(frame + 1);
        GLTF_PBR_Renderer::WritePBRLightShaderAttribs({&light, nullptr, &lighting.Direction, 1.f}, pLights);

        HLSL::PBRRendererShaderParameters& params = frame->Renderer;
        m_PBR->SetInternalShaderParameters(params, m_pPrefilteredEnvSRV);
        params.OcclusionStrength = 1.f;
        params.EmissionScale     = 1.f;
        params.AverageLogLum     = 0.3f;
        params.MiddleGray        = 0.18f;
        params.WhitePoint        = 3.f;
        params.IBLScale          = float4{lighting.IBLScale};
        params.HighlightColor    = float4{0.f};
        params.UnshadedColor     = float4{0.f};
        params.PointSize         = 1.f;
        params.MipBias           = 0.f;
        params.LightCount        = 1;
        params.DebugView         = 0;
    }

    // ---- Draw: opaque + alpha-masked first, then blended ------------------
    m_PBR->Begin(m_pContext);

    GLTF_PBR_Renderer::RenderInfo info;
    info.Flags          = static_cast<GLTF_PBR_Renderer::PSO_FLAGS>(m_PSOFlags);
    info.ModelTransform = float4x4::Identity(); // root transform is baked into SceneModel::Transforms

    const GLTF_PBR_Renderer::RenderInfo::ALPHA_MODE_FLAGS passes[] = {
        GLTF_PBR_Renderer::RenderInfo::ALPHA_MODE_FLAG_OPAQUE | GLTF_PBR_Renderer::RenderInfo::ALPHA_MODE_FLAG_MASK,
        GLTF_PBR_Renderer::RenderInfo::ALPHA_MODE_FLAG_BLEND,
    };
    for (GLTF_PBR_Renderer::RenderInfo::ALPHA_MODE_FLAGS alphaModes : passes)
    {
        info.AlphaModes = alphaModes;
        for (GltfModel& m : models.Models())
        {
            info.SceneIndex = m.SceneIndex;
            m_PBR->Render(m_pContext, *m.Model, m.Transforms, nullptr, info, &m.Bindings);
        }
    }

    // Each primitive is drawn in exactly one of the two passes.
    for (const GltfModel& m : models.Models())
    {
        stats.DrawCalls += m.DrawCount;
        stats.Triangles += m.TriangleCount;
        stats.Instances += m.DrawCount;
    }
}

void Renderer::BeginGpuTiming()
{
    if (m_GpuTimer && HasSurface())
    {
        m_GpuTimer->Begin(m_pContext);
        m_GpuTimingActive = true;
    }
}

void Renderer::EndGpuTiming()
{
    if (!m_GpuTimingActive)
        return;
    m_GpuTimingActive = false;
    double seconds    = 0;
    // A real frame never takes 0 s: some drivers (macOS GL) report the feature but
    // return zero timestamps. Treat that as "not available" instead of 0 ms.
    if (m_GpuTimer->End(m_pContext, seconds) && seconds > 0)
        m_LastGpuMs = seconds * 1000.0;
}

RefCntAutoPtr<IShader> Renderer::CreateShader(const char*             name,
                                              const char*             filePath,
                                              SHADER_TYPE             type,
                                              const char*             entryPoint,
                                              const ShaderMacroArray& extraMacros) const
{
    if (!m_pShaderFactory)
    {
        LOG_ERROR_MESSAGE("CreateShader('", filePath, "'): no shader directory configured");
        return {};
    }

    std::vector<ShaderMacro> macros;
    macros.emplace_back("CONVERT_OUTPUT_TO_SRGB", m_Caps.NonSRGBBackBuffer ? "1" : "0");
    for (Uint32 i = 0; i < extraMacros.Count; ++i)
        macros.push_back(extraMacros.Elements[i]);

    ShaderCreateInfo sci;
    sci.Desc.Name                       = name;
    sci.Desc.ShaderType                 = type;
    sci.Desc.UseCombinedTextureSamplers = true; // "g_Tex" + "g_Tex_sampler", works on GL/GLES too
    sci.SourceLanguage                  = SHADER_SOURCE_LANGUAGE_HLSL;
    sci.FilePath                        = filePath;
    sci.EntryPoint                      = entryPoint;
    sci.pShaderSourceStreamFactory      = m_pShaderFactory;
    sci.Macros                          = ShaderMacroArray{macros.data(), static_cast<Uint32>(macros.size())};

    RefCntAutoPtr<IShader> pShader;
    m_pDevice->CreateShader(sci, &pShader);
    if (!pShader)
        LOG_ERROR_MESSAGE("Failed to compile shader '", filePath, "'");
    return pShader;
}

void Renderer::Present()
{
    if (!m_PlatformPresents && HasSurface())
        m_pSwapChain->Present();
}

bool Renderer::SaveBackBuffer(const std::string& pngPath)
{
    ITexture*          pBackBuffer = m_pSwapChain->GetCurrentBackBufferRTV()->GetTexture();
    const TextureDesc& bbDesc      = pBackBuffer->GetDesc();

    TextureDesc stagingDesc    = bbDesc;
    stagingDesc.Name           = "Screenshot staging";
    stagingDesc.Usage          = USAGE_STAGING;
    stagingDesc.BindFlags      = BIND_NONE;
    stagingDesc.CPUAccessFlags = CPU_ACCESS_READ;
    stagingDesc.MipLevels      = 1;

    RefCntAutoPtr<ITexture> pStaging;
    m_pDevice->CreateTexture(stagingDesc, nullptr, &pStaging);
    if (!pStaging)
        return false;

    // Unbind first: the back buffer is about to become a copy source.
    m_pContext->SetRenderTargets(0, nullptr, nullptr, RESOURCE_STATE_TRANSITION_MODE_NONE);

    CopyTextureAttribs copy{pBackBuffer, RESOURCE_STATE_TRANSITION_MODE_TRANSITION, pStaging, RESOURCE_STATE_TRANSITION_MODE_TRANSITION};
    m_pContext->CopyTexture(copy);
    m_pContext->WaitForIdle(); // explicit sync, hence MAP_FLAG_DO_NOT_WAIT below

    MappedTextureSubresource mapped;
    m_pContext->MapTextureSubresource(pStaging, 0, 0, MAP_READ, MAP_FLAG_DO_NOT_WAIT, nullptr, mapped);
    if (mapped.pData == nullptr)
        return false;

    Image::EncodeInfo info;
    info.Width      = bbDesc.Width;
    info.Height     = bbDesc.Height;
    info.TexFormat  = bbDesc.Format;
    info.pData      = mapped.pData;
    info.Stride     = static_cast<Uint32>(mapped.Stride);
    info.FileFormat = IMAGE_FILE_FORMAT_PNG;
    info.FlipY      = m_pDevice->GetDeviceInfo().IsGLDevice(); // GL origin is bottom-left

    RefCntAutoPtr<IDataBlob> pEncoded;
    Image::Encode(info, &pEncoded);
    m_pContext->UnmapTextureSubresource(pStaging, 0, 0);
    if (!pEncoded)
        return false;

    std::ofstream file{pngPath, std::ios::binary};
    file.write(static_cast<const char*>(pEncoded->GetConstDataPtr()), static_cast<std::streamsize>(pEncoded->GetSize()));
    LOG_INFO_MESSAGE("Saved back buffer (", bbDesc.Width, "x", bbDesc.Height, ", ", GetTextureFormatAttribs(bbDesc.Format).Name, ") to ", pngPath);
    return file.good();
}

void Renderer::Shutdown()
{
    if (!m_pDevice)
        return;

    // Make sure the GPU is done with everything before releasing resources.
    m_pContext->Flush();
    m_pContext->WaitForIdle();

    // Release in reverse order of creation. Models (and their SRBs) are owned
    // by scenes, which the Application must destroy before calling this.
    m_pIrradianceSRV.Release();
    m_pPrefilteredEnvSRV.Release();
    m_pFrameAttribsCB.Release();
    m_PBR.reset();
    m_pShaderFactory.Release();
    m_GpuTimer.reset();

    m_pSwapChain.Release();
    m_pContext.Release();
    m_pDevice.Release();
}
