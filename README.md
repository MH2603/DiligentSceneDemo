# Diligent Rendering Playground

Cross-platform real-time rendering playground: C++20 + [Diligent Engine](https://github.com/DiligentGraphics/DiligentEngine),
one app with switchable demo scenes, a Dear ImGui parameter panel and a performance overlay.

| Scene (`--scene`) | Shows |
|---|---|
| `helmet` | glTF PBR (metallic/roughness), image-based + directional lighting |
| `animation` | skeletal animation (Khronos CesiumMan) through the PBR renderer |
| `grass` | GPU-instanced grass, wind and pointer bending in the vertex shader |
| `water` | flow-map water: two-phase normals, Fresnel, environment reflection, transparency |
| `snow` | GPU heightmap deformation with recovery, instanced snowflakes |
| `flow_field` | CPU flow-field navigation + thousands of agents with instanced GPU skinning |
| `empty` | minimal reference scene (custom PSO/shader) |

Architecture: `Docs/ARCHITECTURE.md` (spec), `Docs/M1_DESIGN.md` (as built), `Docs/DEVELOPMENT_ROADMAP.md`
(plan + progress log), `Docs/PLATFORM_SUPPORT.md` (test matrix, fallbacks).

| Platform | Status | Backend |
|---|---|---|
| macOS   | ✅ working | Vulkan (MoltenVK, default) · OpenGL 4.1 |
| Windows | planned | D3D11/D3D12/Vulkan |
| Android | ✅ verified on emulator (API 34, arm64), incl. pause/resume + rotation | GLES 3 · Vulkan |
| Web     | ✅ WebGL 2 verified (Safari 18.3) · WebGPU builds, not yet run | WebGL 2 · WebGPU |

## Prerequisites (macOS)

- Xcode **Command Line Tools** (full Xcode is *not* required)
- CMake ≥ 3.22 and Ninja: `brew install cmake ninja`
- Vulkan: `brew install molten-vk vulkan-loader` (or the LunarG Vulkan SDK with `VULKAN_SDK` set).
  All free, Apache 2.0 — no Diligent license needed (only Diligent's Metal backend is commercial).
  To build without Vulkan: `cmake --preset macos-debug -DDEMO_MACOS_VULKAN=OFF`.
- Python 3 (Diligent's configure step pip-installs `libclang` and `jinja2` for its shader tooling)
- Network access on first configure (fetches GLFW 3.4 and EnTT)

## Get the sources

```sh
git clone --recursive <this repo>
# or, in an existing checkout:
git submodule update --init --recursive
```

Diligent modules are pinned submodules in `External/` (Core, Tools, FX only).

## Build

```sh
cmake --preset macos-debug          # configure (Build/macos-debug)
cmake --build --preset macos-debug  # build; clean build ~1.5 min on M-series (GL + Vulkan)

cmake --preset macos-release && cmake --build --preset macos-release
```

## Run

```sh
./Build/macos-debug/DiligentSceneDemo                       # DamagedHelmet, Vulkan
./Build/macos-debug/DiligentSceneDemo --mode gl             # OpenGL 4.1 instead
./Build/macos-debug/DiligentSceneDemo path/to/model.gltf    # any .gltf / .glb
```

The executable finds `libvulkan.dylib` through its rpath (set at build time to the loader's
directory), and the Homebrew loader finds the MoltenVK driver on its own. With the LunarG SDK you may
also need `VK_ICD_FILENAMES` / `VK_DRIVER_FILES` pointing at `MoltenVK_icd.json`.

Assets are copied next to the executable at build time, so it runs from any working directory.

| Input | Action |
|---|---|
| Left-drag | orbit (or interact with the scene in *Interact* mode: grass, snow, flow field) |
| Right-drag | orbit |
| Scroll | zoom |
| `R` | reset camera |
| `Esc` | quit |

### Automated smoke test

```sh
./Build/macos-debug/DiligentSceneDemo [--mode vk|gl] --frames 60 --screenshot out.png [--orbit DX]
```

Renders 60 frames, saves the last back buffer as PNG (read back through Diligent, no OS
screen-capture permission needed), and exits through the normal shutdown path.
Exit code is non-zero if initialization fails (e.g. bad model path).

Leak check: `MallocStackLogging=1 leaks --atExit -- ./Build/macos-debug/DiligentSceneDemo --frames 60`

## Web (Emscripten)

Prerequisites: [emsdk](https://emscripten.org/docs/getting_started/downloads.html) **6.0.11**
(the version Diligent's CI uses), CMake, Ninja. First configure downloads Dawn (for Tint and the
WebGPU browser bindings); the first build compiles ~1,400 files.

```sh
# once per terminal (emsdk lives next to this repo in this setup):
source ../emsdk/emsdk_env.sh

cmake --preset web-release && cmake --build --preset web-release
python3 Build/web-release/serve.py --dir Build/web-release --port 8000
# open http://localhost:8000/            (pick WebGL 2 or WebGPU)
#      http://localhost:8000/?api=webgl  (start directly)
#      http://localhost:8000/?api=webgpu
```

- Use `serve.py`, not `python3 -m http.server`: the wasm uses threads, which need the COOP/COEP
  cross-origin-isolation headers that `serve.py` sends.
- WebGPU needs a browser with WebGPU enabled (Chrome/Edge 113+; Safari 26+ — on Safari 18 enable
  *Develop → Feature Flags → WebGPU*) and a secure context (`localhost` counts).
- Assets are packaged into `DiligentSceneDemo.data` (`--preload-file`) and mounted at `/Assets`.
- The page sets `document.body.dataset.state` to `ready` after 30 rendered frames, or `error`.
- Automated check without screenshots: start `serve.py ... --report-dir out/`, open
  `http://localhost:8000/?api=webgl&report=1` in any browser (e.g. `open -a Safari "<url>"`). After 30
  frames the page POSTs its state, console log and a PNG of the frame; they land in `out/`.

## Android

Prerequisites: Android SDK with NDK **30.0.16248370** and CMake 3.31.6 (SDK Manager), **JDK 17**
(`brew install openjdk@17`; the system Java 8 is too old for the Android Gradle plugin).

```sh
cd Android
export JAVA_HOME=/opt/homebrew/opt/openjdk@17/libexec/openjdk.jdk/Contents/Home
./gradlew assembleDebug                       # builds the same top-level CMake project, arm64-v8a
adb install -r app/build/outputs/apk/debug/app-debug.apk
adb shell am start -n com.diligentscenedemo/android.app.NativeActivity --es mode vk   # or gl
```

`Assets/` is packaged as the APK assets root. One-finger drag orbits, pinch zooms.

Lifecycle test (start → swipe → HOME → relaunch → rotate → BACK; screenshots + logcat per step,
exit 0 if no errors/crashes):

```sh
Android/test_lifecycle.sh emulator-5554 gl out/ && Android/test_lifecycle.sh emulator-5554 vk out/
```

## Layout

```
Source/
  App/        Application   – owns Renderer, UI, Camera, scene manager; lifecycle + input routing
              AppArgs       – shared command-line flags (--scene, --set, --fixed-dt, --cycle-scenes, --no-ui)
  Render/     Renderer      – Diligent device/context/swap chain, shared PBR + IBL, shader creation, capabilities
              GltfModelSet  – glTF loading (Diligent AssetLoader), model transforms/bounds
  Scenes/     Common/       – IDemoScene, DemoSceneContext, Parameters, SceneRegistry, SceneManager
              <Name>/       – one directory per demo scene (Helmet, Empty, Grass, Water, Snow, Animation, FlowField)
  UI/         ImGuiLayer    – Dear ImGui context + Diligent renderer
  Camera/     OrbitCamera   – yaw/pitch/distance → view/projection
  Platform/
    Desktop/  MainGLFW.cpp  – window, GL context, input, main loop (only file using GLFW)
              MetalLayer.mm – macOS: backs the window with a CAMetalLayer for Vulkan/MoltenVK
    Web/      MainWeb.cpp   – canvas, browser events, requestAnimationFrame loop
    Android/  MainAndroid.cpp – NativeActivity loop, touch input, surface loss/restore
Android/      Gradle project (APK packaging, assets) + test_lifecycle.sh
Web/          index.html (API picker, WebGPU device pre-creation), serve.py (COOP/COEP dev server)
Assets/       models + environment map (see Assets/CREDITS.md)
External/     DiligentCore, DiligentTools, DiligentFX (submodules)
```

Only `Platform/` knows about the OS. The renderer receives Diligent's `NativeWindow` struct
and a flag saying whether the platform presents (GL on macOS/Web swaps buffers itself).
