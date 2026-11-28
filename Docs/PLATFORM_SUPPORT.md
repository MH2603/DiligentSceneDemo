# Platform Support

Status of every scene on every configuration we can test here (2026-11-28, branch `playground`).
"✅" = renders correctly, no Diligent errors, lifecycle/scene-switch tests pass.

| Scene | macOS Vulkan (MoltenVK) | macOS GL 4.1 | WebGL 2 (Safari 18.3) | Android GLES 3 (emulator API 34) | Android Vulkan (emulator) |
|---|---|---|---|---|---|
| Helmet (PBR) | ✅ | ✅ | ✅ | ✅ | ✅ |
| Animated Character | ✅ | ✅ | ✅ | ✅ | ✅ |
| Interactive Grass | ✅ | ✅ | ✅ | ✅ | ✅ |
| Flowing Water | ✅ | ✅ | ✅ | ✅ | ✅ |
| Interactive Snow | ✅ | ✅ | ✅ | ✅ | ✅ |
| Flow Field Crowd | ✅ | ✅ | ✅ | ✅ | ✅ |
| Test Triangle | ✅ | ✅ | ✅ | ✅ | ✅ |

How it was checked:
- macOS: `--no-ui --fixed-dt` screenshots on VK and GL, diffed with `Tools/imgdiff.py` (all scenes 0.000–0.04/255
  except Flow Field 0.020), `--cycle-scenes`, `leaks` (0).
- Web: `serve.py` + Safari, `?api=webgl&report=1&args=--scene%20<id>`, ready state and zero `ERROR` log lines per scene.
- Android: `APP_ARGS="--scene <id>" Android/test_lifecycle.sh emulator-5554 gl|vk` (start, swipe, HOME, relaunch,
  BACK; rotation for helmet/empty/flow_field) — 0 errors, 0 crashes, screenshots inspected.
- WebGPU: builds, still not run (no WebGPU in this Safari). Windows: not started.

## Capabilities reported by the backends

| Backend | Compute / storage buffers | GPU timestamps | R16F / RGBA16F render target | RGBA32F sampled | Shader sRGB encode |
|---|---|---|---|---|---|
| macOS Vulkan | yes | yes | yes | yes | no (sRGB back buffer) |
| macOS GL 4.1 | no | reported, but returns 0 → shown as n/a | yes | yes | no |
| WebGL 2 (Safari) | no | no | yes | yes | **yes** |
| Android GLES 3 (emulator) | no | no | yes | yes | **yes** |
| Android Vulkan (emulator) | yes | yes | yes | yes | no |

## Fallbacks actually used

Every scene's baseline already avoids compute and storage buffers, so no backend needed a different code path to
run. The fallbacks that exist:

| Feature | Preferred | Fallback | Selected by | Exercised here? |
|---|---|---|---|---|
| GPU frame time | timestamp queries | "n/a" (CPU timings stay) | `Caps.TimestampQueries` + non-zero result | yes: macOS GL, WebGL, Android GLES |
| Output color encoding | sRGB back buffer | `EncodeOutput()` in shaders, encoded clear color | `Caps.NonSRGBBackBuffer` | yes: WebGL, Android GLES |
| Snow heightmap format | R16F | RGBA16F → RGBA8 (1/255 depth steps) | render-target format support | no (all backends here support R16F) |
| Water shading | 2 normal layers, IBL reflection, foam | 1 layer, analytic sky, no foam | `fallback` param, default on at `--quality low` | yes (desktop) |
| Crowd skinning | baked joint texture (RGBA32F, `Load`) | scene refuses to initialize (error in UI) | `Caps.RGBA32FSampled` | no (supported everywhere here) |
| Crowd animation cost | 2-frame interpolation | nearest frame beyond `anim_lod` distance | per instance, in the vertex shader | yes |
| Agent / blade / particle counts | High preset | Medium / Low presets | `--quality`, Debug panel "Apply" | yes |

## Known platform notes

- macOS GL is 4.1 (no compute); WebGL 2 and GLES 3.0 share that baseline.
- Android emulator performance is not representative of devices; use `--metrics` on real hardware for benchmarks.
- On portrait phones the main panel starts collapsed and the overlay sits bottom-right.
