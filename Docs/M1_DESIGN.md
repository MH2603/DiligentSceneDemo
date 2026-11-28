# M1 Design — Multi-Scene Architecture

Status: **approved 2026-11-28, implemented** (all three open points accepted as recommended).
Scope: the shared contracts every scene and agent will build on. After approval, changes to anything
in this file go through the main session only.

## 1. What changes, in one picture

```
Platform (GLFW / Web / Android)  ── owns loop, translates input, calls ──►  Application
                                                                              │ owns
              ┌───────────────────────┬───────────────────┬───────────────────┼──────────────┐
           Renderer               ImGuiLayer          OrbitCamera        SceneRegistry   SceneManager
   device, context, swap chain,                                          (id → factory)   (one active
   BeginFrame/Present/Screenshot,                                                          IDemoScene)
   GraphicsCapabilities,                                                                       │
   shared PBR + IBL ("PbrHelper")  ◄──── used by scenes through DemoSceneContext ──────────────┘
```

- **Renderer stops drawing scenes.** Today `Renderer::Render(Scene&, camera)` clears, fills the PBR frame
  constants and draws glTF models. After M1 it only: binds + clears the back buffer (`BeginFrame`), presents,
  takes screenshots, owns the surface lifecycle, exposes capabilities, and offers shared PBR/IBL services
  (`DrawGltf(...)`) that any scene may call. It knows nothing about specific scenes (spec §7.1).
- `Scene` (today: a list of glTF models) is renamed **`GltfModelSet`** and moves to `Render/`, to avoid
  confusion with demo scenes. HelmetScene owns one.
- **Application** keeps the platform-facing API from M0 unchanged, and adds the scene manager + UI wiring.

## 2. `IDemoScene` (`Source/Scenes/Common/IDemoScene.h`)

Spec §5.1, with three deliberate differences: optional hooks have empty defaults (less boilerplate per scene),
the scene receives frame timing and stats explicitly, and it exposes parameters and pointer handling.

```cpp
class IDemoScene {
public:
    virtual ~IDemoScene() = default;                   // must release everything (RAII members)
    virtual bool Initialize(DemoSceneContext& ctx) = 0; // create resources; false = failed (log why)
    virtual void OnEnter() {}                          // became active: set camera framing, reset timers
    virtual void Update(const FrameTime& t) = 0;       // simulation; CPU only, no draw calls
    virtual void Render(FrameStats& stats) = 0;        // draw into the bound back buffer; count draws/tris/instances
    virtual void OnResize(uint32_t w, uint32_t h) {}   // recreate size-dependent render targets
    virtual bool OnPointer(const PointerEvent& e) { return false; } // true = consumed (no orbit)
    virtual void OnExit() {}
    virtual void Shutdown() {}                         // optional early release; destructor must also be safe
    virtual ParameterList& Parameters() = 0;
    virtual Diligent::float4 ClearColor() const;       // linear; Renderer handles sRGB encoding
};
```

- `FrameTime { float Delta; double Total; uint64_t Index; }` — `Delta` is the fixed step under `--fixed-dt`.
- `PointerEvent { enum Type {Down, Move, Up}; float X, Y /*pixels*/; float3 RayOrigin, RayDir /*world*/; }` —
  the app computes the camera ray once, so scenes don't need camera math to pick the ground plane.
- **Pointer policy**: primary button goes to the scene only when the user selected *Interact* mode in the UI
  (shown only for scenes whose `SceneInfo::Interactive` is true); otherwise it orbits. Right-drag always
  orbits on desktop; pinch always zooms on touch. This keeps one-finger touch usable for both.

## 3. `DemoSceneContext` (`Source/Scenes/Common/DemoSceneContext.h`)

Non-owning, valid for the scene's lifetime. Concrete types only (no `IRenderer`/`ICamera`/`IAssetManager`).

```cpp
struct DemoSceneContext {
    Diligent::IRenderDevice*    Device;
    Diligent::IDeviceContext*   Context;
    Renderer*                   Renderer;     // BeginFrame info, formats, shared PBR/IBL, shader factory
    OrbitCamera*                Camera;
    const GraphicsCapabilities* Caps;
    QualityPreset               Quality;      // Low/Medium/High at the time of Initialize
    std::string AssetPath(std::string_view rel) const; // "Models/X.glb" -> platform path
};
```

Shaders live in `Assets/Shaders/<Scene>/`; `Renderer::CreateShaderSourceFactory()` returns a factory rooted
at `Assets/Shaders` (works on all platforms through Diligent's file system). `Assets/Shaders/Common/Output.fxh`
holds the shared sRGB output encoding, driven by a macro the Renderer supplies
(`Renderer::CommonShaderMacros()`), so custom shaders match PBR output on non-sRGB back buffers.

No AssetManager in M1: the only expensive shared resource is the IBL cubemaps, which already live in the
Renderer. A model cache can be added if switching to the CesiumMan/Flow Field scenes proves slow.

## 4. `GraphicsCapabilities` (`Source/Render/GraphicsCapabilities.h`)

Filled once from `DeviceInfo`/`AdapterInfo` and per-format queries — never from platform names (spec §7.4):
`Backend`, `ComputeShaders`, `StorageBuffers` (structured), `TimestampQueries`, `R16FRenderable`,
`RGBA16FRenderable`, `RGBA32FTexture`, `NonSRGBBackBuffer`, `MaxTexture2DSize`. Logged at startup and shown
in the debug panel.

## 5. Parameters (`Source/Scenes/Common/Parameters.h`)

Scenes own the values; the list holds typed pointers to them plus metadata. The UI and `--set` write through
the list, which validates (clamp / enum range) and then calls the optional `OnChange`.

```cpp
enum class ParamType { Float, Int, Bool, Vec2, Vec3, Color, Enum, Action };
struct ParamDesc {
    std::string Id, Label;            // Id is used by --set: --set grass.count=20000
    ParamType   Type;
    std::variant<float*, int*, bool*, Diligent::float2*, Diligent::float3*, Diligent::float4*, std::monostate> Value;
    float Min = 0, Max = 1;           // floats/ints/vectors
    std::vector<std::string> EnumNames;
    std::function<void()> OnChange;   // Action: called on press
};
class ParameterList {
public:
    ParameterList& Float(id, label, float& v, min, max, onChange = {});   // ...Int, Bool, Vec2, Vec3, Color, Enum, Action
    std::span<ParamDesc> All();
    bool SetFromString(std::string_view id, std::string_view value); // validated; false + log on bad input
};
```

Rule for scenes: `OnChange` only records intent (e.g. `m_CountDirty = true`); buffers are recreated in the
next `Update`, never inside UI code. Ordinary uniform values are read every frame and never recreate PSOs or
buffers (spec §8.4).

## 6. Registry and manager

```cpp
struct SceneInfo { std::string Id, DisplayName, Description, Category; bool Interactive = false;
                   bool DebugOnly = false; std::function<std::unique_ptr<IDemoScene>()> Factory; };
class SceneRegistry { void Register(SceneInfo); std::span<const SceneInfo> All() const; const SceneInfo* Find(std::string_view) const; };
```

`Source/Scenes/RegisterScenes.cpp` contains one `Register` call per scene. In M1 it registers **all planned
scenes up front**: `helmet` (real), `empty` (test triangle with a custom PSO + shader from `Assets/Shaders`),
`failing` (debug-only, `Initialize` returns false), and **stubs** for `grass`, `water`, `snow`, `animation`,
`flow_field` that render a clear color and a "not implemented" label. Scene sources are picked up with
`file(GLOB CONFIGURE_DEPENDS Source/Scenes/*/*.cpp)`. Result: parallel agents only edit files inside their own
scene directory — no shared file is touched, so merges can't conflict.

`SceneManager` (owns the active scene, holds a reference to the registry and the context):

- `RequestSwitch(id)` only records the request. `ApplyPendingSwitch()` runs at the **start** of
  `Application::Frame`, before any command is recorded — the safe frame boundary (spec §5.3).
- Switch: `OnExit → Shutdown → context Flush + WaitForIdle → destroy → create → Initialize → OnEnter`.
  `WaitForIdle` makes destruction trivially safe on every backend; switching is rare, the stall is fine.
- Init failure: log, destroy the partial scene, keep `LastError()` for the UI, leave **no active scene**
  (the app clears to the default color and shows the error in the selector). The device is never touched.

## 7. Application frame (after M1)

```
ApplyPendingSwitch
UI.BeginFrame → scene selector + parameter panel + overlay (M2 fills these out)
Camera.Update
[cpu timer] scene.Update(frameTime)
Renderer.BeginFrame(scene.ClearColor())                  // bind back buffer, clear color+depth
[cpu timer] scene.Render(stats)
UI.Render → screenshot (if requested) → Renderer.Present
```

Shutdown order: SceneManager (active scene) → UI → context flush → Renderer (PBR/IBL, swap chain, device) —
the existing CLAUDE.md order with the UI added.

## 8. Command line (shared by all platforms)

Parsing of app-level flags moves into `App/AppArgs.cpp` so desktop, Web (`?args=`) and Android (intent extra
`args`, space-separated) behave the same: `--scene <id>`, `--set <id>=<v>` (repeatable), `--fixed-dt <s>`,
`--cycle-scenes <N>`, `--no-ui`. Platform-only flags stay in the platform (`--mode`, `--frames`,
`--screenshot`, `--orbit`).

## 9. How M1 is verified

1. `--scene helmet --no-ui` frame identical to the M0 frame (`imgdiff` mean < 0.01).
2. `--scene empty` shows the test triangle on VK, GL, WebGL, Android (custom shader path works everywhere).
3. `--scene failing`: error logged, app keeps running, exit code 0, selector shows the error.
4. `--cycle-scenes 50` under `leaks`: 0 leaks; resident memory after cycle 10 vs cycle 50 within 5%.
5. Device pointer logged at start and after cycling is the same object (no device recreation).
6. Android lifecycle test while in `empty` and `helmet`.

## 10. Open points for the reviewer

- **Pointer policy** (§2): UI toggle *Orbit / Interact* vs. alternatives (e.g. interact with primary,
  orbit only with right-drag/two fingers). I recommend the toggle: it's the only option that works the same
  with one finger on a phone.
- **Stub scenes up front** (§6): adds 5 placeholder entries to the selector until each lands. Alternative is
  letting each agent add its registration line (small merge conflicts in one file).
- **No AssetManager** in M1 (§3): spec lists one; I'd add it only when a second scene shares a model.
