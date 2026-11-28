# **Diligent Rendering Playground**

## **Architecture Document & Development Roadmap**

**Version:** 1.0  
**Status:** Proposed  
**Language:** C++20  
**Graphics Framework:** Diligent Engine  
**UI:** Dear ImGui  
**Build System:** CMake  
**AI Development:** Claude Code  
**Target Platforms:** macOS, Android, Web  
**Primary Goal:** Cross-platform real-time rendering demonstration and benchmarking application.

---

# **1\. Project Overview**

## **1.1. Vision**

Diligent Rendering Playground is a cross-platform real-time rendering demonstration application built with C++ and Diligent Engine.

The application provides multiple independent rendering demonstrations. Users can switch between scenes, interact with rendering parameters, visualize technical features, and evaluate performance.

The application is intended to run on:

* macOS  
* Android  
* Web Browser

The same rendering implementation should be shared across supported platforms wherever possible.

## **1.2. Project Goals**

1. Provide a unified application for multiple rendering demonstrations.  
2. Demonstrate different real-time rendering techniques.  
3. Support interactive scene parameters.  
4. Support scene switching without recreating the graphics device.  
5. Provide real-time performance monitoring.  
6. Maintain a shared rendering implementation across platforms.  
7. Make adding new demonstration scenes straightforward.  
8. Allow performance experiments on different hardware and graphics backends.

## **1.3. Non-Goals**

This project is NOT intended to become a full game engine.

The following systems are explicitly out of scope:

* General-purpose Entity Component System.  
* General-purpose game object framework.  
* Full physics engine.  
* General-purpose animation engine.  
* General-purpose audio engine.  
* Full scene editor.  
* Visual scripting.  
* Gameplay framework.  
* Multiplayer or networking.  
* General-purpose asset editor.  
* Advanced game UI framework.

Only implement functionality directly required by the rendering demonstrations.

---

# **2\. Demo Scene Specifications**

The application initially contains five independent scenes.

## **Scene 01: Helmet Rendering**

**Status:** Existing implementation.

### **Objective**

Demonstrate physically based rendering and material configuration.

### **Features**

* glTF model loading.  
* PBR material rendering.  
* Metallic/Roughness workflow.  
* Texture sampling.  
* Environment lighting.  
* Directional lighting.  
* Camera orbit and zoom.

### **User Parameters**

| Parameter | Type |
| ----- | ----- |
| Metallic | Float |
| Roughness | Float |
| Light Intensity | Float |
| Environment Intensity | Float |
| Model Rotation | Float |
| Reset Camera | Action |

### **Acceptance Criteria**

* Existing rendering behavior is preserved.  
* Scene can be entered and exited.  
* Scene resources are released correctly.  
* Material parameters can be changed at runtime.  
* Scene switching does not recreate the Graphics Device.

---

## **Scene 02: Interactive Grass**

### **Objective**

Demonstrate GPU instancing and real-time vertex deformation.

### **Rendering Features**

* Procedural grass placement.  
* GPU instanced rendering.  
* Vertex shader deformation.  
* Wind animation.  
* Interaction-based bending.  
* Distance-based interaction falloff.  
* Optional distance-based density reduction.

### **Interaction**

Users can move an interaction point through the grass field using mouse or touch input.

Grass blades bend when the interaction point approaches them.

### **User Parameters**

| Parameter | Type | Default |
| ----- | ----- | ----- |
| Grass Count | Integer | 10,000 |
| Grass Height | Float | 1.0 |
| Wind Strength | Float | 0.5 |
| Wind Speed | Float | 1.0 |
| Bend Strength | Float | 1.0 |
| Interaction Radius | Float | 2.0 |
| Wind Enabled | Boolean | True |
| Reset | Action | \- |

### **Technical Constraints**

* Do not create one independent draw call per grass blade.  
* Use GPU instancing.  
* Prefer shader-based deformation over per-instance CPU physics.  
* Support different grass densities according to device capabilities.  
* Avoid unnecessary GPU buffer recreation when only parameter values change.

### **Acceptance Criteria**

* Render at least 10,000 grass instances on the reference desktop configuration.  
* Interaction point produces visible grass deformation.  
* Wind animation runs independently of interaction.  
* Parameters can be changed without reloading the scene.  
* Scene works on all supported platforms using compatible rendering paths.

---

## **Scene 03: Interactive Snow**

### **Objective**

Demonstrate dynamic surface deformation and particle rendering.

### **Rendering Features**

1. Snow surface rendering.  
2. Heightmap-based deformation.  
3. Snow particle simulation.  
4. Wind-driven particle movement.  
5. Surface recovery simulation.

### **Surface Deformation**

Use a texture-based heightmap to store snow deformation.

When an interaction object contacts the snow surface:

1. Convert world position into snow texture coordinates.  
2. Update the affected heightmap region.  
3. Use the heightmap during vertex displacement.  
4. Modify surface appearance around the affected region.

### **Snow Particle System**

Use GPU instancing for particle rendering.

Particle movement should support:

* Gravity.  
* Wind.  
* Randomized movement.  
* Particle lifetime.  
* Particle respawning.

### **User Parameters**

| Parameter | Type |
| ----- | ----- |
| Particle Count | Integer |
| Snow Density | Float |
| Wind Direction | Vector2 |
| Wind Strength | Float |
| Deformation Strength | Float |
| Recovery Speed | Float |
| Particle Speed | Float |
| Reset Snow | Action |

### **Acceptance Criteria**

* Snow surface responds to interaction.  
* Deformation is visible in geometry or an appropriate visual representation.  
* Particle system supports configurable density.  
* Snow recovery works independently of rendering.  
* Reset restores the initial snow state.  
* Resource usage remains bounded when changing particle count.

---

## **Scene 04: Flowing Water**

### **Objective**

Demonstrate shader-based water animation and flow-map rendering.

### **Rendering Features**

* Water surface mesh.  
* Flow map.  
* Scrolling UV animation.  
* Animated normal maps.  
* Fresnel effect.  
* Specular lighting.  
* Water color.  
* Optional depth-based color variation.  
* Optional foam effect.

### **Water Animation**

Use a flow map to control the direction of water movement.

Normal map sampling should use multiple animation phases to avoid the appearance of a single continuously scrolling texture.

### **User Parameters**

| Parameter | Type |
| ----- | ----- |
| Flow Speed | Float |
| Flow Direction | Vector2 |
| Wave Strength | Float |
| Normal Scale | Float |
| Water Color | Color |
| Transparency | Float |
| Fresnel Strength | Float |
| Reset Animation | Action |

### **Technical Constraints**

* Use shader animation rather than CPU vertex updates for the initial implementation.  
* Keep water material parameters independent from scene management.  
* Handle transparent rendering order correctly.  
* Provide a fallback for platforms with limited rendering capabilities.

### **Acceptance Criteria**

* Water animation is continuous.  
* Flow direction can be changed at runtime.  
* Water appearance responds to parameter changes.  
* No unnecessary material or pipeline recreation occurs when changing parameters.  
* Rendering works on all supported platforms.

---

## **Scene 05: Flow Field Simulation**

### **Objective**

Demonstrate large-scale agent simulation, pathfinding visualization, skeletal animation, and GPU instanced rendering.

This scene is intended to evaluate the performance of rendering thousands of animated objects.

### **5.1. Simulation System**

Implement a grid-based Flow Field.

Core components:

* Navigation Grid.  
* Obstacle Grid.  
* Integration Field.  
* Direction Field.  
* Target Management.

### **Flow Field Algorithm**

1. Create a navigation grid.  
2. Mark obstacle cells as blocked.  
3. Calculate Integration Field using a cost propagation algorithm.  
4. Generate Direction Field from neighboring integration costs.  
5. Sample the direction field for each agent.  
6. Update agent velocity and position.  
7. Handle obstacle and target changes.

Use a CPU implementation as the initial baseline.

GPU simulation is an optional future extension.

### **5.2. Agent Simulation**

Each agent contains:

* Position.  
* Velocity.  
* Rotation.  
* Movement Speed.  
* Animation Time.  
* Animation Speed.  
* Animation State.

Agents follow the Direction Field.

Simulation should be independent of the rendering system.

### **5.3. Dynamic Obstacles**

Users can interact with the grid:

* Place obstacle.  
* Remove obstacle.  
* Place target.  
* Move target.  
* Reset navigation grid.

When obstacle or target configuration changes, recompute the affected navigation data.

The initial implementation may recompute the complete Integration Field. Incremental recomputation is not required.

### **5.4. CesiumMan Animation**

Use the Khronos glTF CesiumMan sample asset.

Asset:  
[https\://github.com/KhronosGroup/glTF-Sample-Assets/tree/main/Models/CesiumMan](https://github.com/KhronosGroup/glTF-Sample-Assets/tree/main/Models/CesiumMan)

Requirements:

* Load model and skeleton.  
* Load animation clips.  
* Support animation playback.  
* Support different animation phases per agent.  
* Share mesh, skeleton, and animation resources.  
* Avoid duplicating static resources per agent.

Preferred implementation:

Shared Animation Data \+ GPU Skinning.

The animation pipeline should support per-instance animation time and speed.

However, the first implementation should establish a correct CPU skinning or single-character GPU skinning baseline before introducing instanced GPU skinning.

Do not assume that the standard glTF loader automatically supports GPU instanced skeletal animation.

### **5.5. Rendering**

* GPU Instancing.  
* Shared Mesh and Material.  
* Skeletal Animation.  
* Frustum Culling.  
* Optional Distance Culling.  
* Optional Animation LOD.

### **5.6. User Parameters**

| Parameter | Type | Suggested Values |
| ----- | ----- | ----- |
| Agent Count | Integer | 100–10,000 |
| Grid Resolution | Integer | 32–256 |
| Agent Speed | Float | 0.5–5.0 |
| Animation Enabled | Boolean | True |
| Show Integration Field | Boolean | False |
| Show Direction Field | Boolean | False |
| Show Obstacles | Boolean | True |
| Show Agent Bounds | Boolean | False |
| Simulation Enabled | Boolean | True |

Additional actions:

* Spawn Agents.  
* Clear Agents.  
* Place Obstacle.  
* Remove Obstacle.  
* Place Target.  
* Reset Simulation.

### **5.7. Performance Experiments**

The application should allow users to compare:

* Different agent counts.  
* Different grid resolutions.  
* Animation enabled versus disabled.  
* CPU simulation cost.  
* Rendering cost.  
* GPU instancing performance.  
* Culling enabled versus disabled.

### **Acceptance Criteria**

* Users can spawn and remove agents.  
* Agents move toward the target.  
* Agents avoid blocked cells.  
* Users can modify obstacles and target positions.  
* CesiumMan animation plays correctly.  
* Animation phase can vary between agents.  
* Agent count can be changed at runtime.  
* The simulation and rendering systems can be profiled independently.  
* Unsupported GPU features use a compatible fallback.

---

# **3\. Application Architecture**

## **3.1. Architecture Overview**

The application is divided into four major layers.

### **Application Layer**

Responsible for:

* Application lifecycle.  
* Main loop.  
* Scene selection.  
* Scene switching.  
* UI integration.  
* Performance overlay.

### **Demo Scene Layer**

Contains independent rendering demonstrations.

Each scene implements a shared interface.

### **Shared Rendering Layer**

Contains reusable rendering infrastructure.

Responsible for:

* Renderer.  
* Camera.  
* Mesh rendering.  
* Material management.  
* Texture management.  
* Shader and pipeline management.  
* Asset loading.  
* Performance metrics collection.

### **Platform Layer**

Responsible for platform-specific functionality:

* Window or surface creation.  
* Input handling.  
* Application lifecycle integration.  
* Platform-specific build configuration.  
* Graphics surface integration.

Diligent Engine is responsible for graphics API abstraction.

## **3.2. Module Dependency Rules**

Dependency direction:

Application → Demo Scene → Shared Rendering → Diligent Engine.

Platform provides services to Application and Rendering initialization.

Important constraints:

1. Demo scenes must not initialize or destroy the Graphics Device.  
2. Demo scenes must not create their own application window.  
3. Gameplay or simulation logic must not depend directly on Diligent APIs unless the module is explicitly a rendering component.  
4. Shared Rendering must not depend on specific demo scenes.  
5. Platform-specific code must not leak into shared scene implementations.  
6. UI code must communicate with scenes through defined parameter interfaces.  
7. No circular module dependencies.

---

# **4\. Proposed Project Structure**

```
DiligentRenderingPlayground/
│
├── CMakeLists.txt
├── CMakePresets.json
├── CLAUDE.md
│
├── External/
│   ├── DiligentEngine/
│   └── imgui/
│
├── Source/
│   │
│   ├── Application/
│   │   ├── Application.h
│   │   ├── Application.cpp
│   │   ├── MainLoop.h
│   │   ├── MainLoop.cpp
│   │   ├── SceneManager.h
│   │   ├── SceneManager.cpp
│   │   └── DemoRegistry.h
│   │
│   ├── Core/
│   │   ├── Time/
│   │   ├── Logging/
│   │   ├── Configuration/
│   │   └── Types/
│   │
│   ├── Platform/
│   │   ├── IPlatform.h
│   │   ├── Desktop/
│   │   ├── Android/
│   │   └── Web/
│   │
│   ├── Rendering/
│   │   ├── Renderer/
│   │   ├── Camera/
│   │   ├── Mesh/
│   │   ├── Material/
│   │   ├── Texture/
│   │   ├── Shader/
│   │   ├── Pipeline/
│   │   ├── Instancing/
│   │   └── Capabilities/
│   │
│   ├── Resources/
│   │   ├── AssetManager.h
│   │   ├── AssetManager.cpp
│   │   ├── ModelLoader/
│   │   └── ResourceCache/
│   │
│   ├── Scenes/
│   │   ├── Common/
│   │   │   ├── IDemoScene.h
│   │   │   └── DemoSceneContext.h
│   │   │
│   │   ├── Helmet/
│   │   ├── Grass/
│   │   ├── Snow/
│   │   ├── Water/
│   │   └── FlowField/
│   │       ├── Simulation/
│   │       ├── Navigation/
│   │       ├── Agents/
│   │       └── Rendering/
│   │
│   ├── UI/
│   │   ├── ImGuiManager.h
│   │   ├── ImGuiManager.cpp
│   │   ├── SceneSelector/
│   │   ├── ParameterPanel/
│   │   └── PerformanceOverlay/
│   │
│   └── Entry/
│       ├── Desktop/
│       ├── Android/
│       └── Web/
│
├── Assets/
│   ├── Models/
│   ├── Textures/
│   ├── Shaders/
│   ├── Environments/
│   └── Scenes/
│
├── Tests/
│   ├── Core/
│   ├── Navigation/
│   └── Simulation/
│
├── Build/
│   ├── MacOS/
│   ├── Android/
│   └── Web/
│
└── Docs/
    ├── ARCHITECTURE.md
    ├── DEVELOPMENT_ROADMAP.md
    ├── RENDERING_FEATURES.md
    └── PLATFORM_SUPPORT.md
```

This structure is a logical organization, not a requirement to create every directory immediately.

Create modules incrementally as features are implemented.

---

# **5\. Core Interfaces**

## **5.1. IDemoScene**

Every scene must implement the same lifecycle.

```
#pragma once

#include <cstdint>

namespace Demo
{
    struct DemoSceneContext;

    class IDemoScene
    {
    public:
        virtual ~IDemoScene() = default;

        // Create scene-owned resources.
        virtual bool Initialize(
            DemoSceneContext& context) = 0;

        // Called when the scene becomes active.
        virtual void OnEnter() = 0;

        // Update scene simulation.
        virtual void Update(float deltaTime) = 0;

        // Record scene rendering commands.
        virtual void Render() = 0;

        // Handle viewport changes.
        virtual void OnResize(
            uint32_t width,
            uint32_t height) = 0;

        // Stop active scene behavior.
        virtual void OnExit() = 0;

        // Release scene-owned resources.
        virtual void Shutdown() = 0;
    };
}
```

The application owns the scene instance.

The scene owns only its scene-specific resources.

The Graphics Device and Renderer remain application-owned.

## **5.2. DemoSceneContext**

The context provides shared services to scenes.

```
#pragma once

namespace Diligent
{
    struct IRenderDevice;
    struct IDeviceContext;
}

namespace Demo
{
    class IRenderer;
    class ICamera;
    class IAssetManager;

    struct DemoSceneContext
    {
        Diligent::IRenderDevice* RenderDevice = nullptr;

        Diligent::IDeviceContext* DeviceContext = nullptr;

        IRenderer* Renderer = nullptr;

        IAssetManager* Assets = nullptr;

        ICamera* Camera = nullptr;
    };
}
```

The context contains non-owning references.

Scenes must never delete or independently recreate these services.

The actual Diligent interfaces and context model must be aligned with the selected backend and Diligent version.

## **5.3. SceneManager**

Responsibilities:

* Register scene factories.  
* Create scene instances.  
* Activate a selected scene.  
* Deactivate the previous scene.  
* Destroy the previous scene.  
* Initialize the new scene.  
* Handle failed initialization.

Proposed API:

```
class SceneManager
{
public:
    void RegisterScene(
        const std::string& id,
        SceneFactory factory);

    bool SwitchTo(
        const std::string& id);

    void Update(float deltaTime);

    void Render();

    void OnResize(
        uint32_t width,
        uint32_t height);

    void Shutdown();

    const std::string& GetActiveSceneId() const;
};
```

Scene switching must happen at a safe frame boundary.

Recommended switching sequence:

1. Receive scene switch request.  
2. Finish or defer the current frame.  
3. Call OnExit on the current scene.  
4. Call Shutdown on the current scene.  
5. Destroy the current scene instance.  
6. Create the requested scene.  
7. Call Initialize.  
8. If initialization succeeds, call OnEnter.  
9. Continue rendering.

If initialization fails:

* Log the error.  
* Destroy the partially initialized scene.  
* Display an error in the application UI.  
* Keep the application running.  
* Allow the user to return to another scene.

The Graphics Device must remain alive throughout this process.

## **5.4. DemoRegistry**

Each demo registers itself through a factory.

Example:

```
registry.Register<HelmetScene>("helmet");
registry.Register<GrassScene>("grass");
registry.Register<SnowScene>("snow");
registry.Register<WaterScene>("water");
registry.Register<FlowFieldScene>("flow_field");
```

Scene metadata should include:

* Scene ID.  
* Display Name.  
* Description.  
* Category.  
* Thumbnail asset.  
* Scene factory.

Avoid hardcoding scene-specific behavior inside SceneManager.

---

# **6\. Scene Lifecycle and Ownership**

## **6.1. Application Lifecycle**

The application lifecycle is:

```
Application Startup
       |
       v
Initialize Platform
       |
       v
Initialize Graphics Device
       |
       v
Initialize Shared Renderer
       |
       v
Initialize Asset Manager
       |
       v
Initialize ImGui
       |
       v
Initialize Scene Manager
       |
       v
Load Initial Scene
       |
       v
      Main Loop
       |
       v
Application Shutdown
```

Shutdown must happen in reverse dependency order.

## **6.2. Scene Lifecycle**

```
Scene Selected
      |
      v
Create Scene
      |
      v
Initialize
      |
      v
OnEnter
      |
      v
Update <-> Render
      |
      v
OnExit
      |
      v
Shutdown
      |
      v
Destroy Scene
```

All scene-owned GPU resources must be released before the Graphics Device is destroyed.

## **6.3. Resource Ownership**

Use explicit ownership and RAII.

| Resource | Owner | Lifetime |
| ----- | ----- | ----- |
| Graphics Device | Application | Application lifetime |
| Device Context | Application | Application lifetime |
| Swap Chain | Platform/Renderer integration | Surface lifetime |
| Shared Renderer | Application | Application lifetime |
| ImGui Context | Application | Application lifetime |
| Scene Instance | Scene Manager | Active scene lifetime |
| Scene-specific GPU Buffer | Scene | Scene lifetime |
| Scene-specific Texture | Scene or Asset Manager | Defined resource lifetime |
| Shared Model Asset | Asset Manager | Cache lifetime |
| Shared Shader | Shader Manager | Cache lifetime |
| Agent Simulation Data | Flow Field Scene | Scene lifetime |
| Grass Instance Buffer | Grass Scene | Scene lifetime |

Important rules:

1. Use Diligent reference-counted interfaces through the appropriate smart pointer wrappers.  
2. Avoid unmanaged raw GPU resource ownership.  
3. Raw pointers in service contexts are non-owning.  
4. Never destroy a shared resource from a scene.  
5. Avoid reference cycles between managers and resources.  
6. Ensure asynchronous asset operations cannot access a destroyed scene.  
7. Destroy scene resources before releasing the Graphics Device.

## **6.4. Scene Switching Policy**

The chosen policy is **Unload Previous Scene**.

The application maintains only one active scene instance.

When switching:

* Release previous scene-owned resources.  
* Clear scene-specific transient state.  
* Load the new scene.  
* Preserve application-level services.  
* Preserve shared asset caches if applicable.

Shared resources may remain cached, but scene instances themselves must not remain alive.

The Asset Manager should support a simple cache policy. Advanced memory budgeting and asynchronous streaming are future extensions.

---

# **7\. Rendering Architecture**

## **7.1. Renderer Responsibilities**

Renderer is responsible for common rendering infrastructure:

* Device and context access.  
* Render target management.  
* Viewport management.  
* Depth buffer management.  
* Common rendering utilities.  
* Camera data.  
* Frame begin/end.  
* Graphics capability access.

Renderer must not know about specific demo scenes.

## **7.2. Rendering Pipeline**

Initial pipeline:

```
Begin Frame
    |
    v
Clear Color / Depth
    |
    v
Scene Update
    |
    v
Scene Render
    |
    v
ImGui Render
    |
    v
Present
```

The exact Diligent command submission and presentation sequence must follow the selected backend's integration requirements.

## **7.3. Shader Management**

Use HLSL as the common shader authoring language where supported by the selected Diligent shader compiler and backend.

Keep shader source independent from platform-specific application code.

Shader management should support:

* Shader compilation.  
* Shader resource reflection.  
* Pipeline creation.  
* Pipeline caching where appropriate.  
* Shader compilation error reporting.

Avoid introducing a complex shader graph or material editor.

## **7.4. Graphics Capabilities**

Create a centralized capability description.

```
struct GraphicsCapabilities
{
    bool SupportsInstancing = false;
    bool SupportsComputeShader = false;
    bool SupportsIndirectDraw = false;
    bool SupportsTimestampQueries = false;
    bool SupportsTextureArrays = false;
};
```

Populate capabilities from the actual Diligent device/backend capabilities.

Do not infer feature support solely from platform names.

Scenes must select an appropriate implementation based on capabilities.

Example:

* Flow Field CPU simulation: universal baseline.  
* Flow Field GPU simulation: optional.  
* Grass GPU instancing: preferred.  
* Alternative rendering paths: available where required.

---

# **8\. UI Architecture**

## **8.1. UI Technology**

Use Dear ImGui.

The UI is intended for technical demonstration, debugging, and benchmarking.

Do not implement a custom UI framework.

The ImGui integration should be isolated behind an ImGuiManager.

## **8.2. Application UI Layout**

The application UI consists of:

1. Scene Selector.  
2. Scene Parameter Panel.  
3. Performance Overlay.  
4. Camera Controls.  
5. Debug Controls.

The viewport should remain the main visual area.

## **8.3. Scene Selector**

Responsibilities:

* Display available scenes.  
* Display scene descriptions.  
* Trigger scene switching.  
* Display the active scene.  
* Show scene initialization errors.

## **8.4. Parameter System**

Each scene provides its own parameter definitions.

The application UI renders these definitions without depending on specific scene implementations.

Supported parameter types:

* Float.  
* Integer.  
* Boolean.  
* Vector2.  
* Vector3.  
* Color.  
* Enum.  
* Action/Button.

Parameter changes must be validated and applied to the active scene.

Do not recreate GPU pipelines or buffers for ordinary uniform parameter updates.

## **8.5. Performance Overlay**

The performance overlay is always available.

Initial metrics:

| Metric | Description |
| ----- | ----- |
| FPS | Frames per second |
| Frame Time | CPU frame duration |
| CPU Update Time | Scene simulation time |
| CPU Render Submission | CPU rendering preparation time |
| GPU Frame Time | GPU execution time when supported |
| Draw Calls | Number of draw submissions |
| Triangle Count | Submitted triangle count |
| Instance Count | Number of rendered instances |
| Agent Count | Flow Field specific |
| Memory Usage | Available or estimated memory metrics |

Important distinctions:

* FPS must be calculated using a rolling time window.  
* CPU frame time must not be confused with GPU frame time.  
* GPU timestamps are optional and capability-dependent.  
* Draw call and triangle counters must be collected explicitly.  
* Memory metrics should be labeled as estimates if exact GPU allocation data is unavailable.

Provide a toggle to show/hide the overlay.

The overlay must not materially affect rendering performance.

---

# **9\. Cross-Platform Strategy**

## **9.1. Platform Architecture**

Keep shared rendering and scene logic in C++.

Platform-specific implementations should be isolated.

```
Application
    |
    +---- Shared Rendering
    |
    +---- Shared Demo Scenes
    |
    +---- Shared UI
    |
    +---- Platform Interface
             |
             +---- macOS
             |
             +---- Android
             |
             +---- Web
```

## **9.2. macOS**

Responsibilities:

* Application entry point.  
* Window integration.  
* Input handling.  
* Surface creation.  
* Graphics initialization.  
* Application shutdown.

Build:

* Clang.  
* CMake.  
* Xcode or Ninja generator.

Validate the selected Diligent backend and its licensing requirements before committing to a specific API.

## **9.3. Android**

Responsibilities:

* Android Native Activity or the selected application integration.  
* ANativeWindow lifecycle.  
* Touch input.  
* Surface recreation.  
* Application pause/resume.  
* Graphics resource recreation where required.

Build:

* Android NDK.  
* CMake.  
* Gradle integration.

Important:

Android can destroy and recreate the native window while the application remains alive.

The renderer must handle surface changes safely.

Do not assume that all scene resources remain valid after graphics device loss or recreation.

## **9.4. Web**

Responsibilities:

* HTML entry point.  
* Canvas management.  
* Browser input.  
* Pointer and touch interaction.  
* Application lifecycle.  
* Browser resize handling.

Build:

* Emscripten.  
* CMake.  
* WebAssembly.

WebAssembly must use a compatible Diligent Web backend.

Validate WebGL/WebGPU support against the actual Diligent Engine version and browser environment.

Do not assume native C++ windowing or filesystem APIs are available.

Assets should be loaded through a platform-compatible asset loading mechanism.

## **9.5. Graphics Backend Strategy**

The application should separate platform support from graphics backend support.

The following matrix is a target configuration, not a guarantee that every combination is available in every Diligent release.

| Platform | Candidate Backend |
| ----- | ----- |
| macOS | Vulkan/MoltenVK or supported Metal backend |
| Android | Vulkan or OpenGL ES |
| Web | WebGL or WebGPU |
| Windows (future) | Direct3D 11/12 or Vulkan |

Before implementing a backend, verify:

* Diligent support in the selected version.  
* License requirements.  
* Shader compatibility.  
* Resource format support.  
* Instancing support.  
* Compute shader support.  
* Timestamp query support.  
* Device capability differences.

## **9.6. Cross-Platform Feature Fallbacks**

| Feature | Preferred Implementation | Fallback |
| ----- | ----- | ----- |
| Grass Rendering | GPU Instancing | Reduced instance count |
| Grass Interaction | Vertex Shader | CPU or simpler shader path |
| Snow Deformation | Heightmap | Lower-resolution heightmap |
| Snow Particles | Instancing | Reduced particle count |
| Flow Field | CPU Simulation | Reduced agent count |
| Agent Rendering | GPU Instancing | Lower rendering density |
| Agent Animation | GPU Skinning | CPU Skinning |
| GPU Timing | Timestamp Queries | CPU Timing |

A fallback must preserve the core visual demonstration even if performance differs.

---

# **10\. Performance and Benchmarking Strategy**

The application is also a rendering benchmark playground.

Performance monitoring should be implemented before the advanced scenes.

## **10.1. Performance Metrics**

Collect:

* Average FPS.  
* Frame time.  
* CPU update time.  
* CPU render submission time.  
* GPU frame time when available.  
* Draw calls.  
* Triangle count.  
* Instance count.  
* Scene-specific counters.

## **10.2. Benchmark Conditions**

For meaningful comparisons:

1. Use the same scene configuration.  
2. Use the same camera position.  
3. Use the same asset quality.  
4. Use consistent rendering resolution.  
5. Use a warm-up period.  
6. Record a fixed measurement duration.  
7. Report average and percentile frame times where possible.

Do not compare performance numbers without recording device, backend, resolution, and configuration.

## **10.3. Device Quality Presets**

Provide initial presets:

* Low.  
* Medium.  
* High.

Presets should control expensive scene parameters such as:

* Grass count.  
* Particle count.  
* Agent count.  
* Shadow quality.  
* Texture resolution.  
* Rendering resolution.

Do not automatically change scene settings without making the active configuration visible to the user.

---

# **11\. Development Roadmap**

Implementation must proceed incrementally.

Each milestone must be buildable and testable before starting the next major milestone.

## **Milestone 0: Repository and Environment**

### **Tasks**

* Establish repository structure.  
* Configure CMake.  
* Integrate Diligent Engine.  
* Integrate Dear ImGui.  
* Configure macOS build.  
* Document existing platform build procedures.

### **Acceptance Criteria**

* Project builds on macOS.  
* Existing Helmet scene runs.  
* Dear ImGui renders correctly.  
* Build commands are documented.  
* No unnecessary changes to the existing rendering implementation.

---

## **Milestone 1: Multi-Scene Architecture**

### **Tasks**

* Implement IDemoScene.  
* Implement DemoSceneContext.  
* Implement DemoRegistry.  
* Implement SceneManager.  
* Implement scene lifecycle.  
* Implement safe scene switching.  
* Implement resource cleanup.  
* Register Helmet Scene.

### **Acceptance Criteria**

* Helmet scene is registered through the registry.  
* SceneManager can instantiate and destroy scenes.  
* A second Empty/Test Scene can be registered.  
* Switching between scenes does not recreate the Graphics Device.  
* Scene-owned resources are released.  
* Failed scene initialization does not crash the application.  
* Repeated scene switching does not cause unbounded memory growth.

---

## **Milestone 2: Application UI**

### **Tasks**

* Implement Scene Selector.  
* Implement Parameter Panel.  
* Implement Performance Overlay.  
* Implement camera controls.  
* Implement debug controls.  
* Implement basic input routing between UI and viewport.

### **Acceptance Criteria**

* All registered scenes are visible in the Scene Selector.  
* Switching scenes works through UI.  
* Active scene parameters are displayed.  
* Parameter changes affect the active scene.  
* Performance overlay displays live metrics.  
* ImGui input does not unintentionally trigger viewport interactions.  
* UI remains functional after repeated scene switching.

---

## **Milestone 3: Grass Rendering**

### **Tasks**

* Create grass mesh.  
* Implement instance data.  
* Implement GPU instancing.  
* Implement vertex deformation.  
* Implement wind animation.  
* Implement interaction point.  
* Implement configurable parameters.

### **Acceptance Criteria**

* Grass instances render correctly.  
* Interaction produces visible bending.  
* Wind animation works.  
* Grass count can be changed at runtime.  
* Rendering does not create one draw call per blade.  
* Works on macOS, Android and Web through supported rendering paths.

---

## **Milestone 4: Water Rendering**

### **Tasks**

* Create water surface.  
* Implement flow map.  
* Implement scrolling UV.  
* Implement animated normal maps.  
* Implement Fresnel.  
* Implement configurable water material.

### **Acceptance Criteria**

* Water flows continuously.  
* Flow direction and speed can be changed.  
* Material parameters update correctly.  
* Transparent rendering is correct.  
* Scene works across supported platforms.

---

## **Milestone 5: Snow Rendering**

### **Tasks**

* Create snow surface.  
* Implement heightmap deformation.  
* Implement particle system.  
* Implement wind.  
* Implement snow recovery.  
* Implement reset functionality.

### **Acceptance Criteria**

* Surface deforms when interacted with.  
* Particle system renders correctly.  
* Particle count is configurable.  
* Recovery works.  
* Reset restores initial state.  
* Memory usage remains bounded.

---

## **Milestone 6: Flow Field Simulation**

### **Phase A: Navigation**

* Create navigation grid.  
* Implement obstacles.  
* Implement Integration Field.  
* Implement Direction Field.  
* Implement target placement.  
* Visualize navigation data.

Acceptance:

* Agents can follow the Direction Field.  
* Obstacles are respected.  
* Target changes update navigation.  
* Debug visualization works.

### **Phase B: Agent Simulation**

* Implement agent data.  
* Implement movement.  
* Implement rotation.  
* Implement spawning and removal.  
* Implement configurable simulation speed.

Acceptance:

* Multiple agents follow the same field.  
* Agent count is configurable.  
* Simulation can be paused and reset.  
* Simulation logic is independent of rendering.

### **Phase C: Character Rendering**

* Import CesiumMan.  
* Load skeleton.  
* Load animation clips.  
* Implement single-character animation.  
* Implement GPU instancing.  
* Implement instanced skeletal animation.

Acceptance:

* CesiumMan animation works.  
* Multiple characters render correctly.  
* Animation phases can differ between agents.  
* Shared model and animation resources are reused.  
* Rendering performance can be measured independently.

### **Phase D: Interaction**

* Place obstacle.  
* Remove obstacle.  
* Place target.  
* Spawn agents.  
* Clear agents.  
* Reset simulation.

Acceptance:

* All interactions work through mouse or touch.  
* Navigation updates correctly.  
* No application restart is required.

---

## **Milestone 7: Cross-Platform Validation**

### **Tasks**

* Validate macOS.  
* Validate Android.  
* Validate Web.  
* Verify backend capabilities.  
* Verify shader compatibility.  
* Verify asset loading.  
* Verify lifecycle handling.  
* Verify scene switching.  
* Verify resource cleanup.

### **Acceptance Criteria**

* All five scenes work on supported platform configurations.  
* Unsupported features use documented fallbacks.  
* Application can handle resize and surface recreation.  
* Scene switching remains stable.  
* No platform-specific implementation leaks into shared scene logic.

---

## **Milestone 8: Performance and Polish**

### **Tasks**

* Benchmark each scene.  
* Profile CPU and GPU.  
* Optimize resource lifetime.  
* Optimize draw submission.  
* Add device quality presets.  
* Improve error handling.  
* Document performance limitations.

### **Acceptance Criteria**

* Performance overlay provides meaningful metrics.  
* All scenes have documented benchmark configurations.  
* No obvious resource leaks during repeated scene switching.  
* Quality presets work.  
* Application remains stable during extended testing.

---

# **12\. Testing Strategy**

## **12.1. Unit Tests**

Prioritize testable CPU logic.

Examples:

* Integration Field calculation.  
* Direction Field calculation.  
* Obstacle placement.  
* Target validation.  
* Agent movement.  
* Parameter validation.  
* Scene registry.

## **12.2. Integration Tests**

Verify:

* Scene initialization.  
* Scene switching.  
* Scene shutdown.  
* Asset loading.  
* Renderer lifecycle.  
* UI integration.  
* Platform surface recreation.

## **12.3. Manual Rendering Tests**

Each scene must be visually inspected on each supported platform.

Verify:

* Shader correctness.  
* Texture sampling.  
* Material appearance.  
* Animation.  
* Camera interaction.  
* Input behavior.  
* Rendering artifacts.

## **12.4. Stability Tests**

Repeatedly:

1. Load scene.  
2. Interact with scene.  
3. Change parameters.  
4. Switch to another scene.  
5. Return to previous scene.  
6. Repeat.

Monitor memory usage and GPU resource lifetime.

---

# **13\. Claude Code Development Guidelines**

Claude Code is the primary implementation agent.

## **13.1. General Rules**

* Read ARCHITECTURE.md before modifying architecture.  
* Read DEVELOPMENT\_ROADMAP.md before implementing features.  
* Inspect existing Diligent integration before creating abstractions.  
* Reuse official Diligent samples where appropriate.  
* Do not modify Diligent Engine source unless explicitly requested.  
* Do not implement unnecessary engine systems.  
* Keep platform-specific code isolated.  
* Preserve existing rendering behavior.

## **13.2. Implementation Workflow**

For each feature:

1. Inspect relevant source code.  
2. Identify affected modules.  
3. Propose an implementation plan.  
4. Identify interface changes.  
5. Implement the smallest complete feature.  
6. Build the project.  
7. Run relevant tests.  
8. Verify resource ownership.  
9. Report modified files and verification results.

## **13.3. Architecture Changes**

Claude must not independently introduce major architecture changes.

Any change affecting:

* IDemoScene.  
* SceneManager.  
* Renderer.  
* Resource ownership.  
* Platform interfaces.  
* Rendering pipeline contracts.

Must be proposed and reviewed before implementation.

## **13.4. Parallel Agent Rules**

Parallel agents may work on independent scene implementations.

However:

* Only one agent should own shared architecture changes.  
* Shared interfaces must be established before parallel scene development.  
* Agents must not independently modify the same shared module.  
* Every feature must pass build verification before integration.

---

# **14\. Technical Constraints and Engineering Principles**

## **C++ Standards**

* C++20.  
* RAII.  
* Const correctness.  
* Explicit ownership.  
* Smart pointers for owned resources.  
* Avoid unnecessary heap allocation.  
* Avoid global mutable state.  
* Use modern C++ features appropriately.

## **Architecture Principles**

* Single Responsibility Principle.  
* Dependency Inversion where useful.  
* Composition over inheritance where appropriate.  
* Explicit interfaces.  
* Minimize abstraction.  
* Avoid overengineering.

## **Rendering Principles**

* Prefer GPU-side work for massively parallel rendering tasks.  
* Avoid unnecessary CPU-GPU synchronization.  
* Reuse GPU resources.  
* Separate simulation from rendering.  
* Profile before optimizing.  
* Use capability-driven rendering paths.

## **Cross-Platform Principles**

* Shared rendering logic.  
* Isolated platform code.  
* Explicit capability detection.  
* Compatible shader implementations.  
* Documented fallback paths.  
* Consistent asset formats.

---

# **15\. Definition of Done**

A feature is considered complete only when:

1. Implementation matches the feature specification.  
2. Code follows existing architecture.  
3. Resource ownership is explicit.  
4. Project builds successfully.  
5. Relevant tests pass.  
6. Rendering behavior is verified.  
7. Platform compatibility is documented.  
8. Performance impact is understood.  
9. User-facing parameters work.  
10. Documentation is updated.

A feature that only compiles is not considered complete.

---

# **16\. Final Project Scope**

The initial release should contain:

| Feature | Priority |
| ----- | ----- |
| Helmet PBR Rendering | Existing |
| Interactive Grass | High |
| Interactive Snow | High |
| Flowing Water | High |
| Flow Field Simulation | High |
| Scene Selector | High |
| Parameter Panel | High |
| Performance Overlay | High |
| Cross-platform Support | High |
| GPU Skinning | After baseline animation |
| GPU Compute Simulation | Future |
| Advanced Benchmark History | Future |
| Additional Rendering Demos | Future |

## **Final Architecture Goal**

The final application should have the following characteristics:

* One application.  
* One shared rendering framework.  
* One active demo scene at a time.  
* A consistent scene lifecycle.  
* Scene-owned resource cleanup.  
* Shared UI and performance monitoring.  
* Shared rendering implementations.  
* Platform-specific initialization and integration.  
* Capability-driven rendering fallbacks.

Adding a new rendering demo should require:

1. Implementing IDemoScene.  
2. Implementing its rendering and interaction logic.  
3. Defining its parameters.  
4. Registering its factory.  
5. Providing assets and documentation.

Existing scenes and shared infrastructure should not need to be modified unless a genuinely shared capability is missing.

**The project should remain a focused rendering playground, not evolve into a general-purpose game engine.**

