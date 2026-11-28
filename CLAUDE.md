# CLAUDE.md

Multi-scene rendering playground on Diligent Engine (was: static 3D scene viewer). NOT a game engine:
no ECS, physics, audio, UI framework (ImGui only).
See README.md for build/run commands and layout.

## Build & verify

- Configure/build: `cmake --preset macos-debug && cmake --build --preset macos-debug`
- Smoke test (use after every rendering change, then look at the PNG):
  `./Build/macos-debug/DiligentSceneDemo --mode vk --frames 30 --screenshot <scratch>/out.png`
- Cross-check backends: capture with `--mode vk` and `--mode gl`; the frames should be near-identical
  (measured mean diff 0.17/255, `python3 -I Tools/imgdiff.py a.png b.png`). A visible difference means a
  backend-specific bug. Use `--no-ui` for pixel comparisons (the ImGui panel shows live FPS).
- Web check: `python3 Build/web-release/serve.py --dir Build/web-release --port 8765 --report-dir <scratch>/r`
  then `open -a Safari "http://localhost:8765/?api=webgl&report=1"` and read `<scratch>/r/webgl.png` +
  `webgl-ready.json` (or `-error.json`). Safari 18.3 here has no WebGPU (`webgpuAvailable: false`).
- Leaks: `MallocStackLogging=1 leaks --atExit -- ./Build/macos-debug/DiligentSceneDemo --frames 60`
- Debug builds have Diligent validation on; a SIGTRAP (exit 133) is a Diligent assertion —
  run under `lldb --batch -o run -o bt -- <exe> ...` to see the message.

## Architecture (Docs/M1_DESIGN.md)

- `Application` owns Renderer, ImGuiLayer, OrbitCamera, SceneRegistry, SceneManager (one active `IDemoScene`).
- A scene lives entirely in `Source/Scenes/<Name>/` (+ `Assets/Shaders/<Name>/`); its factory is declared in
  `Scenes/SceneFactories.h` and registered in `Scenes/RegisterScenes.cpp`. Sources are globbed: no CMake edits.
  Start from `Source/Scenes/Empty/EmptyScene.cpp` (custom PSO, cbuffer, parameters, FrameStats).
- Renderer is scene-agnostic: `BeginFrame` (bind+clear), `DrawGltf` (shared PBR/IBL), `CreateShader` (HLSL from
  Assets/Shaders with `CONVERT_OUTPUT_TO_SRGB`), `Caps()`. Custom pixel shaders return through
  `EncodeOutput()` from `Assets/Shaders/Common/Output.fxh`.
- Parameters: scene owns values, registers them in a `ParameterList`; `OnChange` only sets dirty flags; buffers
  are rebuilt in `Update`. `--set id=v` / `--set scene.id=v` applies on scene init.
- Test flags (all platforms): `--scene ID --set ID=V --fixed-dt S --cycle-scenes N --no-ui --quality low|medium|high
  --interact --pointer down|move|up|rdown|rup:X,Y@FRAME` (X,Y normalized 0..1) `--metrics out.json [--metrics-warmup N]`
  (Web: `?args=--scene%20empty`; Android: `APP_ARGS="--scene empty" Android/test_lifecycle.sh …`).
  In zsh, `F="--frames 20"; $E $F` passes ONE argument — run multi-flag test scripts with `bash -c`.
- Pointer events need a frame between them: ImGui decides hover (`WantCaptureMouse`) at NewFrame, so script
  `move@N`, `down@N+1`, `move@N+2…`, `up@…`.
- Metrics: scenes count draws/triangles/instances into `FrameStats` and can add up to 8 named counters
  (`stats.AddCounter("Agents", n)`); the overlay and `--metrics` JSON show them.

## Rules

- Platform-specific code lives only in `Source/Platform/<Platform>/`. Renderer/Scene/Camera/App
  must not include GLFW, Cocoa, Android or Emscripten headers.
- The platform owns the main loop and calls `Application::Frame()`; keep it that way
  (required for Emscripten's browser-driven loop and Android surface loss/recreation).
- Shutdown order: Scene (models/SRBs) → PBR renderer → context flush → swap chain/context/device →
  window. GPU objects must be released while the GL context is still alive.
- Avoid single-implementation interfaces and new dependencies.
- Input: platforms translate native events into `Application::OnPointerMove/OnPointerButton/OnWheel/OnKey/OnText`
  (pixels, ImGuiKey values). The app gives them to ImGui first and to the viewport only if ImGui doesn't want them.
  Don't add per-platform gesture logic beyond pinch-zoom.

## Parallel agents (worked well)

- Create worktrees yourself from `playground` (`git worktree add .claude/worktrees/<n> -b scene/<n> playground`);
  the Agent tool's own isolation starts from an old commit without submodules. Leave the empty `External/*` dirs and
  configure with `-DDEMO_EXTERNAL_DIR=<main checkout>/External`. Agents commit only their own dirs; the main session
  re-verifies and merges. Only the main session uses the emulator and Safari.

## Diligent gotchas found so far

- Don't include `<mach-o/dyld.h>` (or `<mach-o/loader.h>`) in TUs that include Diligent headers:
  it defines `PLATFORM_IOS`/`PLATFORM_TVOS` and trips "Conflicting platform macros".
- macOS GL is 4.1: no storage buffers/compute. `MaxActiveMorphTargetCount = 0` is required
  (DiligentFX only auto-disables it for GLES < 3.1). Same will apply to WebGL 2.
- GL: Diligent's swap chain draws into the default framebuffer, so depth comes from the GL pixel
  format — the GLFW window MUST request `GLFW_DEPTH_BITS` (we use 24). With 0 there is silently no
  depth test (found by the GL-vs-Vulkan diff).
- Vulkan on macOS: the NSView must be backed by a `CAMetalLayer` before swap-chain creation
  (`Platform/Desktop/MetalLayer.mm`). The loader is dlopen()ed by leaf name → we set BUILD_RPATH.
  `<Validation layer not available>` warning in Debug is harmless; `brew install vulkan-validationlayers`
  to get validation.
- `enable_language(OBJC OBJCXX)` must come right after `project()`: enabling only OBJCXX makes
  GLFW's `.m` files compile as Objective-C++ and fail; enabling it later breaks regeneration.
- Vulkan staging readback: Diligent never waits on map; call `WaitForIdle()` then map with
  `MAP_FLAG_DO_NOT_WAIT`.
- GL on macOS: `ISwapChain::Present()` must NOT be called (platform does `glfwSwapBuffers`), and the
  swap chain starts at a dummy 1024x768 — always `Resize()` after creation.
- Sheen prefiltered env map requires `EnableSheen`; we don't enable it.
- glslang (HLSL→SPIR-V) asserts on `Load()` from an untyped `Texture2D`: declare `Texture2D<float4>`.
- Diligent's glTF loader creates textures as `Texture2DArray`; check `TextureDim` before binding to a custom shader.
- glTF characters face −Z after our Z-mirror root transform.
- GPU timing uses timestamp queries (`DurationQueryHelper`). macOS GL reports support but returns 0 → treated as
  n/a; Safari WebGL has none. Vulkan (macOS, Android) works.
- Coordinate conventions: Diligent is left-handed, row-vector (`v * M`). glTF→Diligent uses a Z mirror
  root transform with `FrontCounterClockwise = true`. Verified with BoomBoxWithAxes (+X right, +Y up,
  +Z toward a camera at glTF +Z; text unmirrored).
- Metal backend needs a commercial license — don't plan on it.
- Web: the browser owns the loop (`emscripten_set_main_loop_arg`), so `Application` lives in a global
  and `main()` returns. WebGPU device must be created in JS before the wasm starts
  (`Module.preinitializedWebGPUDevice`, see `Web/index.html`), then
  `IEngineFactoryWebGPU::AttachToWebGPUDevice`. WebGPU on the Web still needs `ISwapChain::Present()`;
  WebGL does not (browser composites). `SaveBackBuffer()` blocks — don't use it on the Web.
- Non-sRGB back buffers (WebGL, Safari): the PBR shader encodes output (`CONVERT_OUTPUT_TO_SRGB`), so
  the clear color must be encoded too (`LinearToSRGBA`), or backgrounds differ between backends.
- Web builds use `GLES_SUPPORTED` (not `GL_SUPPORTED`) for WebGL; same `Diligent-GraphicsEngineOpenGL` target.
- WebGPU on the Web allows only 16 textures per shader: keep extra PBR extensions (iridescence,
  transmission, …) off, as now.

- Android build: Gradle needs JDK 17 — `export JAVA_HOME=/opt/homebrew/opt/openjdk@17/libexec/openjdk.jdk/Contents/Home`
  (system `java` is 1.8). Verify with `Android/test_lifecycle.sh emulator-5554 gl|vk <scratch>` and look at
  the per-step PNGs. Emulator GLES logs `Failed to enable debug messages` / `GL_MAX_ELEMENT_INDEX` errors: harmless.

## Roadmap

1. macOS GL ✅  2. macOS Vulkan via MoltenVK ✅  3. Web (Emscripten) ✅ WebGL 2 verified; WebGPU built but not yet run in a WebGPU browser  4. Android ✅ GLES + Vulkan verified on emulator (lifecycle test)  5. Windows.

Rendering Playground (branch `playground`): M0–M8 done 2026-11-28 — 6 scenes on macOS VK/GL, WebGL, Android GLES/VK.
See `Docs/PLATFORM_SUPPORT.md` and `Docs/RENDERING_FEATURES.md`. Open: WebGPU run, real Android device, Windows.
Spec: `Docs/ARCHITECTURE.md`. Execution plan, verification commands, agent rules and progress log:
`Docs/DEVELOPMENT_ROADMAP.md` — read it before starting any playground task; it overrides the spec where
they differ. Emscripten: `source /Volumes/MH_Kingston/PersonProject/emsdk/emsdk_env.sh` before web builds.
