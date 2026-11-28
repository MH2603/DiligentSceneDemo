#pragma once

#include <cstdint>
#include <string>

namespace Diligent
{
struct IRenderDevice;
struct ISwapChain;
} // namespace Diligent

// What the current device can do (spec §7.4). Filled from Diligent's device
// info and per-format queries — never inferred from the platform name.
// Scenes pick their implementation path from this.
struct GraphicsCapabilities
{
    std::string Backend;                  // "Vulkan", "OpenGL", "OpenGLES", "WebGPU"
    bool        IsGLES            = false; // GLES / WebGL 2: the most limited baseline
    bool        Instancing        = true;  // all our backends; kept for completeness
    bool        ComputeShaders    = false;
    bool        StorageBuffers    = false; // structured buffers usable in vertex/pixel shaders
    bool        TimestampQueries  = false;
    bool        DurationQueries   = false;
    bool        R16FRenderable    = false;
    bool        RGBA16FRenderable = false;
    bool        RGBA32FSampled    = false; // can be read with Load() in shaders
    bool        NonSRGBBackBuffer = false; // shaders must encode output (see Assets/Shaders/Common/Output.fxh)
    uint32_t    MaxTexture2DSize  = 0;

    void Query(Diligent::IRenderDevice* pDevice, Diligent::ISwapChain* pSwapChain);
    void Log() const;
};
