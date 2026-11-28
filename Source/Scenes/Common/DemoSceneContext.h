#pragma once

#include <string>
#include <string_view>

#include "Scenes/Common/SceneTypes.h"

namespace Diligent
{
struct IRenderDevice;
struct IDeviceContext;
} // namespace Diligent

class Renderer;
class OrbitCamera;
struct GraphicsCapabilities;

// Shared services handed to a scene (spec §5.2). All pointers are non-owning
// and valid for the scene's whole lifetime. Scenes must never release or
// recreate these services.
struct DemoSceneContext
{
    Diligent::IRenderDevice*    Device   = nullptr;
    Diligent::IDeviceContext*   Context  = nullptr;
    Renderer*                   Renderer = nullptr; // formats, shared PBR/IBL (DrawGltf), CreateShader()
    OrbitCamera*                Camera   = nullptr;
    const GraphicsCapabilities* Caps     = nullptr;
    QualityPreset               Quality  = QualityPreset::Medium;

    // Root of the Assets directory for this platform ("…/Assets/", "/Assets/" on the Web,
    // "" on Android where the APK assets are the root).
    std::string AssetRoot;

    std::string AssetPath(std::string_view relative) const { return AssetRoot + std::string{relative}; }
};
