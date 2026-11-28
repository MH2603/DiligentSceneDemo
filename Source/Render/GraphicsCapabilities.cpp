#include "Render/GraphicsCapabilities.h"

#include "Graphics/GraphicsEngine/interface/RenderDevice.h"
#include "Graphics/GraphicsEngine/interface/SwapChain.h"
#include "Graphics/GraphicsAccessories/interface/GraphicsAccessories.hpp"
#include "Primitives/interface/Errors.hpp"

using namespace Diligent;

void GraphicsCapabilities::Query(IRenderDevice* pDevice, ISwapChain* pSwapChain)
{
    const RenderDeviceInfo&   info = pDevice->GetDeviceInfo();
    const GraphicsAdapterInfo& adapter = pDevice->GetAdapterInfo();
    const DeviceFeatures&     f    = info.Features;

    Backend          = GetRenderDeviceTypeString(info.Type);
    IsGLES           = info.Type == RENDER_DEVICE_TYPE_GLES;
    Instancing       = true; // core in every backend we build (GL 3.3+/GLES 3/WebGL 2/Vk/WebGPU)
    ComputeShaders   = f.ComputeShaders != DEVICE_FEATURE_STATE_DISABLED;
    // Structured/storage buffers come with compute (GL 4.3+, GLES 3.1+); GL 4.1 and WebGL 2 have neither.
    StorageBuffers   = ComputeShaders;
    TimestampQueries = f.TimestampQueries != DEVICE_FEATURE_STATE_DISABLED;
    DurationQueries  = f.DurationQueries != DEVICE_FEATURE_STATE_DISABLED;

    auto renderable = [&](TEXTURE_FORMAT fmt) {
        return (pDevice->GetTextureFormatInfoExt(fmt).BindFlags & BIND_RENDER_TARGET) != 0;
    };
    R16FRenderable    = renderable(TEX_FORMAT_R16_FLOAT);
    RGBA16FRenderable = renderable(TEX_FORMAT_RGBA16_FLOAT);
    RGBA32FSampled    = (pDevice->GetTextureFormatInfoExt(TEX_FORMAT_RGBA32_FLOAT).BindFlags & BIND_SHADER_RESOURCE) != 0;

    if (pSwapChain != nullptr)
    {
        const TEXTURE_FORMAT fmt = pSwapChain->GetDesc().ColorBufferFormat;
        NonSRGBBackBuffer        = fmt == TEX_FORMAT_RGBA8_UNORM || fmt == TEX_FORMAT_BGRA8_UNORM;
    }
    MaxTexture2DSize = adapter.Texture.MaxTexture2DDimension;
}

void GraphicsCapabilities::Log() const
{
    LOG_INFO_MESSAGE("Capabilities: backend=", Backend, " compute=", ComputeShaders, " storageBuffers=", StorageBuffers,
                     " timestamps=", TimestampQueries, " durationQueries=", DurationQueries,
                     " R16F-RT=", R16FRenderable, " RGBA16F-RT=", RGBA16FRenderable, " RGBA32F-SRV=", RGBA32FSampled,
                     " nonSRGBBackBuffer=", NonSRGBBackBuffer, " maxTex2D=", MaxTexture2DSize);
}
