#pragma once

#include <cstdint>

#include "Common/interface/BasicMath.hpp"
#include "Scenes/Common/Parameters.h"
#include "Scenes/Common/SceneTypes.h"

struct DemoSceneContext;

// One rendering demonstration (spec §5.1, Docs/M1_DESIGN.md §2).
//
// Lifecycle, driven by SceneManager:
//   create → Initialize → OnEnter → { OnPointer*, Update, Render, OnResize }* → OnExit → Shutdown → destroy
//
// The scene owns only its own resources (RAII members: RefCntAutoPtr, std::unique_ptr).
// It never creates or destroys the device, the swap chain or the window, and must
// not include platform headers. GPU objects are released before the device dies
// because the SceneManager destroys the scene first (after WaitForIdle).
class IDemoScene
{
public:
    virtual ~IDemoScene() = default;

    // Create scene-owned resources. Return false on failure (log the reason);
    // the manager then destroys the scene and keeps the app running.
    virtual bool Initialize(DemoSceneContext& context) = 0;

    // Became active: set the camera framing, reset timers.
    virtual void OnEnter() {}

    // Simulation for this frame. CPU only: no draw calls here.
    virtual void Update(const FrameTime& time) = 0;

    // Record draws into the bound back buffer (already cleared to ClearColor()).
    // Count submitted work in stats (draw calls, triangles, instances, counters).
    virtual void Render(FrameStats& stats) = 0;

    // The render surface changed size: recreate size-dependent render targets.
    virtual void OnResize(uint32_t /*width*/, uint32_t /*height*/) {}

    // Pointer input in Interact mode (only if SceneInfo::Interactive).
    // Return true if consumed.
    virtual bool OnPointer(const PointerEvent& /*e*/) { return false; }

    virtual void OnExit() {}

    // Optional early release; the destructor must also be safe without it.
    virtual void Shutdown() {}

    virtual ParameterList& Parameters() = 0;

    // Linear RGBA; the renderer encodes it for non-sRGB back buffers.
    virtual Diligent::float4 ClearColor() const { return Diligent::float4{0.05f, 0.06f, 0.08f, 1.0f}; }
};
