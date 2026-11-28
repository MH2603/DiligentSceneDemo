# Development Roadmap — Diligent Rendering Playground

Execution plan for `Docs/ARCHITECTURE.md` (the spec). The spec says *what*; this file says *in which
order, how each step is verified, and who does it*. Where they disagree, this file wins: the
deviations below were decided with the project owner on 2026-11-28.

Branch: `playground` (from `main` @ `fb4e7f0`). One commit per completed milestone.

---

## 0. Decisions that override the spec

| Spec says | We do | Why |
|---|---|---|
| `IRenderer`, `ICamera`, `IAssetManager`, `IPlatform`, `MainLoop` | Concrete classes. `IDemoScene` is the only new interface. | CLAUDE.md: no single-implementation interfaces. |
| `Application/MainLoop` | Platform keeps owning the loop and calls `Application::Frame()`. | Required by Emscripten and Android (CLAUDE.md). |
| Restructure into `Source/Application`, `Rendering/`, `Resources/`, `Core/`, `Entry/` | Keep `App/ Render/ Camera/ Platform/`; add `Scenes/`, `UI/`, `Sim/` only as needed. | Minimal churn; spec §4 allows incremental creation. |
| Milestone order 3 Grass → 4 Water → 5 Snow → 6 Flow Field | Android first, then M0–M2, **M2.5 CesiumMan single character**, then Grass/Water/Snow, then Flow Field. | Every scene must run on Android; animation render is a primary goal, so get it early. |
| `Tests/` framework unspecified | GoogleTest from `External/DiligentCore/ThirdParty/googletest` (`DILIGENT_BUILD_GOOGLE_TEST`). | No new dependency. |
| Water normal/flow maps | Generated procedurally (CPU at init, or in shader). | No external texture licensing. |
| CesiumMan | Downloaded from Khronos glTF-Sample-Assets, CC-BY 4.0, credited in `Assets/CREDITS.md`. | |
| Architecture review for every interface change (§13.3) | **One review checkpoint**: after the M1 design note. Afterwards Claude proceeds autonomously and reports deviations in the progress log. | Long autonomous session. |

---

## 1. Platform constraints that shape every scene

- **No compute, no storage buffers** on macOS GL 4.1 and WebGL 2 (and GLES 3.0 devices). Every
  scene's *baseline path* uses only: vertex/index buffers, per-instance vertex attributes, uniform
  (constant) buffers, textures, render-to-texture. Compute paths are optional extras behind
  `GraphicsCapabilities`.
- **Uniform-buffer size**: keep per-draw constant buffers ≤ 16 KB (WebGL 2 minimum). Large per-instance
  data goes in instance vertex buffers or textures, never in big cbuffers.
- **WebGPU on the Web: ≤ 16 textures per shader stage.**
- **GPU timestamps** may be missing (GL on macOS, Web) → overlay shows `GPU: n/a`, CPU timing still works.
- **Non-sRGB back buffers** (WebGL, Safari): custom shaders must encode output to sRGB exactly like the
  PBR shader does, otherwise backends diverge. Put the helper in one shared shader include.
- **Shaders**: HLSL source in `Assets/Shaders/`, compiled by Diligent for every backend. Use
  `texelFetch`-style loads (`Texture.Load`) for data textures; avoid features HLSL→GLSL can't express
  in GLSL ES 3.0 (e.g. no `SV_InstanceID` reliance beyond what Diligent maps; test on GL early).
- **Android surface loss**: scene GPU resources survive `SuspendSurface()` (only the surface dies), so
  scenes need no special handling. Render targets sized to the swap chain must be recreated in
  `OnResize`.
- **Time**: all animation uses the `deltaTime` passed by the app. A `--fixed-dt` flag makes frames
  reproducible so VK/GL/WebGL screenshots of animated scenes can be diffed.

---

## 2. Verification toolkit (used by every task)

Scratch dir below = the session scratchpad; never write test output into the repo.

```sh
# macOS build + smoke
cmake --preset macos-debug && cmake --build --preset macos-debug
./Build/macos-debug/DiligentSceneDemo --mode vk --frames 30 --screenshot $S/vk.png
./Build/macos-debug/DiligentSceneDemo --mode gl --frames 30 --screenshot $S/gl.png
python3 -I Tools/imgdiff.py $S/vk.png $S/gl.png --max-mean 0.5   # stdlib-only PNG diff; ~0.17/255 expected
# --region x0,y0,x1,y1 to compare part of the frame, --out diff.png for an amplified diff image

# Web
source /Volumes/MH_Kingston/PersonProject/emsdk/emsdk_env.sh >/dev/null
cmake --preset web-release && cmake --build --preset web-release
python3 Build/web-release/serve.py --dir Build/web-release --port 8765 --report-dir $S/r &
open -a Safari "http://localhost:8765/?api=webgl&report=1"   # read $S/r/webgl.png + webgl-ready.json
# extra app flags on the Web: &args=--no-ui%20--scene%20grass  (space-separated, same as desktop)

# Android (emulator DiligentSceneDemo_API34 = emulator-5554)
export JAVA_HOME=/opt/homebrew/opt/openjdk@17/libexec/openjdk.jdk/Contents/Home
cd Android && ./gradlew assembleDebug && adb -s emulator-5554 install -r app/build/outputs/apk/debug/app-debug.apk
Android/test_lifecycle.sh emulator-5554 gl $S/android && Android/test_lifecycle.sh emulator-5554 vk $S/android

# Leaks / stability
MallocStackLogging=1 leaks --atExit -- ./Build/macos-debug/DiligentSceneDemo --frames 60
# Unit tests (DemoTests: GoogleTest, globs Tests/**/*.cpp + Source/Sim/**)
cmake --build --preset macos-debug --target DemoTests && ctest --test-dir Build/macos-debug --output-on-failure
```

**Test-harness flags added in M1/M2** (desktop; Web gets the same via URL query, Android via intent extras
where practical). They are what lets agents verify features without a human:

| Flag | Purpose |
|---|---|
| `--scene <id>` | start in a given scene |
| `--set <param>=<value>` (repeatable) | set a scene parameter before the first frame |
| `--fixed-dt <sec>` | deterministic time step |
| `--pointer <x>,<y>[@frame]` (repeatable) | inject a pointer press/drag in normalized viewport coords (interaction tests) |
| `--cycle-scenes <N>` | switch through all scenes N times then exit (leak/stability test) |
| `--metrics <out.json>` | write averaged overlay metrics at exit (benchmark runs) |
| `--no-ui` | hide ImGui so screenshots compare only the 3D image |

---

## 3. Phases

Each phase lists **Tasks → Verify → Done when**. "Done" follows spec §15: a phase that only compiles is
not done. After each phase: update the progress log (§6), commit on `playground`.

### P0 — Android baseline (main session)
- Tasks: build APK; run `test_lifecycle.sh` for `gl` and `vk`; fix failures; update README/CLAUDE.md
  Android rows and CLAUDE.md gotchas.
- Verify: both lifecycle runs exit 0; look at every step's screenshot (start, orbit, home→relaunch, rotate).
- Done when: helmet renders correctly on the emulator with GL and Vulkan, and surface loss/restore works.

### M0 — ImGui integration (main session)
- Tasks: link `Diligent-Imgui`; `UI/ImGuiLayer` owning `ImGuiImplDiligent`; platform input bridges:
  Desktop → `imgui_impl_glfw.cpp` from `External/DiligentTools/ThirdParty/imgui/backends` (in
  `Platform/Desktop`), Web → `ImGuiImplEmscripten`, Android → `ImGuiImplAndroid`. Render ImGui after the
  scene, before Present. Input routing: when `io.WantCaptureMouse`, the viewport doesn't get orbit/zoom.
  Shutdown order: ImGui before the context flush.
- Verify: demo window visible on VK, GL, WebGL, Android; dragging an ImGui window doesn't orbit; leaks clean.
- Done when: the helmet still renders identically with `--no-ui` (diff vs. pre-M0 screenshot ≈ 0).

### M1 — Multi-scene architecture (main session) ⛔ REVIEW CHECKPOINT
1. **Design note first** → `Docs/M1_DESIGN.md`, ~1 page: `IDemoScene` (spec §5.1 plus
   `GetParameters()`/`OnPointer()`), `DemoSceneContext` (device, context, `Renderer&`, camera, asset
   paths, `GraphicsCapabilities`, `FrameStats&`), `SceneRegistry` (id, display name, description, factory),
   `SceneManager` (deferred switch at frame start, failed-init handling), parameter model (spec §8.4 types,
   stored by value in the scene, UI writes through a validated setter), how the existing helmet path
   becomes `HelmetScene`, and what moves out of `Renderer` (renderer keeps device/swap chain/frame
   begin-end/shared PBR+IBL; scene-specific drawing moves to scenes).
   **Stop and ask the owner to review.** Proceed only after approval.
2. Implement: the above + `HelmetScene` (existing behaviour) + `EmptyScene` (clear color + a test
   triangle, exercises a custom PSO) + `FailingScene` (debug-only, init returns false).
3. Harness flags `--scene`, `--set`, `--fixed-dt`, `--cycle-scenes`.
- Verify: helmet screenshot unchanged vs. M0; `--cycle-scenes 50` + `leaks` shows no growth and no leaks;
  selecting `FailingScene` logs an error and the app keeps running; device pointer identical before/after
  switches (log it).
- Done when: spec M1 acceptance criteria all hold on macOS VK+GL; Web and Android smoke still pass.

### M2 — Application UI and metrics (main session)
- Tasks: scene selector (list, description, active scene, init error); generic parameter panel driven by
  the scene's parameter list; performance overlay (rolling-window FPS, CPU frame / update / submit times,
  GPU time via timestamp queries when `GraphicsCapabilities` says so, draw calls, triangles, instances
  — counted explicitly through a `FrameStats` the scenes increment); camera controls; quality preset
  combo (Low/Medium/High, visible, applied only on user action); `--metrics`, `--pointer`, `--no-ui`.
- Verify: screenshot with UI on each backend; changing a helmet parameter with `--set` changes the image;
  overlay numbers sane (draw calls of helmet match the node count).
- Done when: spec M2 acceptance holds; UI works on Android (touch) and Web.

### M2.5 — CesiumMan single character (main session)
- Tasks: download CesiumMan (glTF-Sample-Assets, `glTF-Binary` variant) to `Assets/Models/CesiumMan/`,
  credit it; `AnimationScene`: load with `GLTF::Model`, play clip with `ComputeTransforms(..., AnimationIndex, time)`,
  render through `GLTF_PBR_Renderer` with skinning (check `MaxJointCount ≥` joint count); parameters:
  play/pause, speed, time scrub, show skeleton (debug lines optional).
- Verify: `--fixed-dt` screenshots at t=0, 0.25, 0.5 s on VK/GL/WebGL/Android: pose changes over time and
  backends match; the character isn't mirrored (check against the Khronos preview images).
- Done when: walk cycle plays correctly on all four configurations. This frame set becomes the
  **reference** for M6-C.

### M3 Grass · M4 Water · M5 Snow (parallel agents, see §4)
Common to all three: own directory `Source/Scenes/<Name>/` + `Assets/Shaders/<Name>/`; register in the
registry with one line; baseline path = instanced vertex buffers + textures only; parameters per spec §2;
`Reset` action; no PSO/buffer recreation on uniform parameter changes (log PSO creation count to prove it);
buffer recreation only when a count changes, and bounded (old buffer released).

- **Grass**: one blade mesh, per-instance buffer (pos, rotation, height, phase); wind + bend in vertex
  shader; interaction point from `OnPointer` ray-cast to ground plane; one draw call (stats show 1 draw,
  N instances). Default 10 000, target ≥ 100 000 on M4 at 60 fps (record it).
- **Water**: grid mesh; flow map + two-phase normal sampling (offset phases, lerp to hide reset); Fresnel
  using the shared IBL; alpha-blended after opaque, depth write off; simple ground/riverbed under it so
  transparency is visible; fallback = single normal sample.
- **Snow**: heightmap render target (R16F or RGBA8-packed fallback where R16F isn't renderable — check
  `GraphicsCapabilities`), ping-pong pass that stamps deformation and applies recovery; displaced grid
  mesh samples it in the vertex shader; particles simulated on CPU (bounded array, respawn) and drawn
  as instanced billboards; `Reset` clears the target.
- Verify each: VK vs GL diff with `--fixed-dt --no-ui`; `--pointer` run shows the interaction in the
  screenshot; parameter change via `--set` visibly changes the image; Web + Android screenshots;
  `--cycle-scenes` leak test; record `--metrics` at default and High preset.

### M6 — Flow Field
- **A+B Navigation & agents (parallel agent, pure CPU)**: `Source/Sim/FlowField/` — `NavGrid`,
  integration field (Dijkstra/BFS with costs, 8-neighbour, no corner cutting), direction field, agents
  (SoA arrays), obstacles/target edits, full recompute on change. **No Diligent includes** in this folder.
  GoogleTest in `Tests/FlowField/`: unreachable cells, obstacle walls, target moves, agents converge.
- **C Instanced skinning (main session, after M2.5)**: bake the clip into a joint-matrix texture at load
  (frames × joints × 3 rows of float4, RGBA32F; RGBA16F fallback if needed); custom VS reads it with
  per-instance (time, speed) attributes; shared VB/IB/material; CPU frustum culling builds the visible
  instance buffer each frame. First prove 1 instance matches the M2.5 reference frames, then scale.
- **D Scene & interaction**: `FlowFieldScene` wires sim + renderer; debug views (integration heatmap as
  a texture on the ground, direction arrows as instanced lines, obstacles as instanced cubes); pointer
  tools: place/remove obstacle, set target; spawn/clear agents; CPU sim time and render time shown
  separately in the overlay.
- Verify: unit tests pass; `--set agents=10000` runs and `--metrics` is recorded with culling on/off and
  animation on/off; agents visibly avoid a wall placed by `--pointer`; Web/Android with reduced preset.

### M7 — Cross-platform validation (main session)
Full matrix: 6 scenes × {macOS VK, macOS GL, WebGL (Safari), Android GL, Android VK}; screenshot each;
lifecycle test on Android inside each scene; document fallbacks actually taken in `Docs/PLATFORM_SUPPORT.md`.

### M8 — Performance & polish (main session)
Benchmark config per scene (camera, preset, resolution, warm-up, duration) via `--metrics`; results table
with device/backend/resolution in `Docs/RENDERING_FEATURES.md`; final README/CLAUDE.md update.

---

## 4. Agent plan

| Work | Owner | Isolation |
|---|---|---|
| P0, M0, M1, M2, M2.5, M6-C, M6-D, M7, M8, all shared code | **Main session** | `playground` branch |
| M3 Grass, M4 Water, M5 Snow | 1 sub-agent each, started together after M2.5 is committed | `isolation: worktree`, own build dir |
| M6-A/B flow-field sim + tests | 1 sub-agent, can start right after M1 is approved | worktree |

Rules (spec §13.4 made concrete):
- Sub-agents **must not edit** anything outside `Source/Scenes/<Name>/`, `Source/Sim/<Name>/`,
  `Assets/Shaders/<Name>/`, `Tests/<Name>/` — except the single registration line and the scene's
  `CMakeLists` include. If a shared change is needed, the agent stops and reports it; the main session
  makes the change.
- Each agent must finish with: a clean build, its §3 verification done, screenshots saved to its scratch
  dir and listed in the report, the list of files touched, and known limitations.
- The main session reviews each report, looks at the screenshots itself, merges the worktree branch,
  re-runs the cross-backend diff and the cycle-scenes leak test after **each** merge, then commits.
- Concurrency: at most 3 agents building at once (10-core M4; a clean Diligent build is ~1.5 min single).

Agent prompt template:

```
You implement <Scene> for the Diligent Rendering Playground (repo: <worktree path>).
Read first: CLAUDE.md, Docs/ARCHITECTURE.md §2 "<Scene>", Docs/DEVELOPMENT_ROADMAP.md §1–§4,
Docs/M1_DESIGN.md, and Source/Scenes/Empty/ as the reference scene.
Scope: only <allowed dirs>. Do not touch shared code; if you need a shared change, stop and report it.
Baseline path must work on GL 4.1 / WebGL 2 (no compute, no storage buffers, cbuffers ≤ 16 KB).
Verify per Roadmap §3 "<Scene>" with the §2 toolkit; look at every PNG you produce.
Report: files changed, verification commands + results, screenshot paths, metrics, limitations.
```

---

## 5. Risks

| Risk | Mitigation |
|---|---|
| HLSL→GLSL ES conversion breaks a custom shader on WebGL/Android only | Test each new shader on GL early (macOS GL uses the same converter); keep shaders simple. |
| RGBA32F textures not filterable / R16F not renderable on some GLES/WebGL | Only `Load()` (no filtering) on data textures; query format support at init, fallback formats. |
| GLTF_PBR_Renderer skinning joint limit | Check CesiumMan joint count vs `MaxJointCount` at load; raise in create info. |
| Instanced skinning pose mismatch | 1-instance vs M2.5 reference diff before scaling. |
| Parallel agents conflict on CMake/registry | Fixed one-line registration points designed in M1. |
| Session context runs long | This file + the progress log are the source of truth; update them at every commit. |

---

## 6. Progress log

| Date | Phase | Result | Commit |
|---|---|---|---|
| 2026-11-28 | Setup | Android WIP committed on main; `playground` branch; spec moved to Docs/ARCHITECTURE.md; this roadmap | fb4e7f0, 6a86701 |
| 2026-11-28 | P0 Android | APK builds (JDK 17); lifecycle test GL + VK on emulator API 34: 0 errors, 0 crashes; screenshots correct at start/orbit/resume/rotate. No code changes needed. | (this commit) |
| 2026-11-28 | M0 ImGui | `UI/ImGuiLayer` (plain `ImGuiImplDiligent`; app sets display size/time/UI scale). Platforms send neutral pointer/wheel/key/text events; the app routes them to ImGui first, viewport (orbit/zoom/R) otherwise. `--no-ui` (desktop, Web `args=`). Added `Tools/imgdiff.py`. Verified: `--no-ui` VK frame identical to pre-M0 (diff 0.000); VK vs GL 0.175/255; panel renders on macOS VK/GL, WebGL (Safari), Android GL/VK (lifecycle tests 0 errors); leaks 0 on VK and GL. Not yet verified automatically: drag on a UI window doesn't orbit (needs `--pointer`, M2). Note: Diligent doesn't build `imgui_demo.cpp`, so `ShowDemoWindow` is unavailable. | (this commit) |
| 2026-11-28 | M1 design | `Docs/M1_DESIGN.md` written; **waiting for owner review** before implementation. | (this commit) |
| 2026-11-28 | M1 multi-scene | Implemented per M1_DESIGN (approved). Renderer → BeginFrame/DrawGltf/CreateShader/Caps; `Scene` → `Render/GltfModelSet`; `Scenes/Common` (IDemoScene, context, Parameters, registry, manager); scenes helmet, empty, failing + placeholders for animation/grass/water/snow/flow_field; `App/AppArgs` (`--scene --set --fixed-dt --cycle-scenes --no-ui`, Web `?args=`, Android extra `args`, `APP_ARGS=` in test_lifecycle.sh); minimal selector + generic parameter panel. Verified: helmet `--no-ui` identical to M0 on VK and GL (0.000); empty scene VK vs GL 0.000 with `--fixed-dt`; failing scene → error in UI, exit 0, 0 leaks; `--set` changes the image (10.6/255), bad id/value logged; `--cycle-scenes` 10 vs 50 (70 vs 350 switches): max RSS 500.8 vs 503.3 MB, one device pointer throughout, 0 leaks (VK, GL); WebGL empty scene OK; Android GL/VK lifecycle tests in helmet and empty: 0 errors. | (this commit) |
| 2026-11-28 | M2 UI + metrics | Performance overlay (rolling 1 s FPS, frame interval, CPU frame/update/submit, GPU via timestamps or n/a, draws/tris/instances, scene counters, memory: resident on macOS/Android, WASM heap on Web, frame-time graph; bottom-anchored on narrow screens); Debug panel (pause, time scale, quality preset with explicit Apply → scene reload, UI scale, caps); Orbit/Interact toggle for interactive scenes; flags `--pointer`, `--interact`, `--quality`, `--metrics`, `--metrics-warmup`. Verified: scripted drag on the panel moves the panel and leaves the camera unchanged, viewport drag orbits (diff 25/255), right-drag == left-drag (0.000); `--metrics` JSON on GL (GPU null) and VK (GPU 0.29 ms, empty scene); overlay on macOS VK/GL, WebGL, Android GL/VK portrait+landscape; Android lifecycle 0 errors; leaks 0 with `--cycle-scenes 3`. Interact mode not exercised yet (no interactive scene until Grass). | (this commit) |
| 2026-11-28 | M6 A+B flow-field sim (agent) | Sub-agent in a worktree: `Source/Sim/FlowField` (NavGrid, FlowField: 8-neighbour Dijkstra without corner cutting + bilinear SampleDirection, AgentSystem: SoA, steering, axis-slide collision, spatial-hash separation, respawn on arrive, PCG32 determinism) + 21 GoogleTests. Cherry-picked (new files only). Re-verified by main session: all 22 DemoTests pass; no non-std includes in Source/Sim; app builds warning-free with Sim compiled in; Release perf on M4: Compute 256×256 3.0 ms, Update 10k 0.33 ms (1.41 ms with separation). | 46394c3 |
| 2026-11-28 | M2.5 CesiumMan | `Assets/Models/CesiumMan/CesiumMan.glb` (CC BY 4.0, credited; Cesium logo = trademark). `GltfModel::Animate/AnimationCount/AnimationDuration`; `AnimationScene` (play, speed, time scrub, rotation, light/env, restart; counters Joints, clip time) through the shared PBR skinning path (19 joints ≤ MaxJointCount 64; clip 1.958 s). Verified: poses at t=0/0.25/0.5 differ (3.4/255), VK vs GL 0.036–0.040/255; WebGL (Safari) and Android GL/VK lifecycle tests 0 errors; leaks 0. **Reference frames for M6-C**: `--no-ui --scene animation --set play=0 --set time=<t>` with t ∈ {0, 0.25, 0.5} (regenerate; not committed). | (this commit) |
| 2026-11-28 | M6 C+D Flow Field scene | `CrowdRenderer` (clip baked at 60 fps into a 57×118 RGBA32F joint texture, one instanced draw, per-instance time/heading, frame interpolation with distance-based animation LOD, static pipeline for animation-off), `DebugRenderer` (ground texture per cell with obstacles/heat map/target, instanced boxes), pointer tools, CPU frustum culling, validation view. Found + fixed: glslang assert on untyped `Texture2D` `Load` (use `Texture2D<float4>`), glTF loader textures are `Texture2DArray`, model faces −Z after the Z mirror (yaw offset π). Verified: validation silhouettes vs PBR path IoU 0.97 at t=0/0.25/0.5 with no edge ghosting (shading differs: PBR vs Lambert); VK vs GL 0.020/255; scripted wall painting recomputes the field and agents route around it; leaks 0 (VK, GL). Release 10k agents (M4, 1280×720): GPU 50.8 ms all-interpolated → 31.4 ms with anim LOD 30 m; static (no skinning) 30.7 ms → remaining cost is 45 M triangles of geometry; CPU update 2.5–5 ms (separation dominates). | a1b0ae8 |
| 2026-11-28 | M3/M4/M5 merge (agents) | Grass (3b77aa8), Water (0da301c), Snow (80d560c) built by parallel agents in worktrees (`DEMO_EXTERNAL_DIR`); each touched only its own dirs. Main session: removed a Debug-only env-var test hook from Grass, raised default camera pitch for Water/Snow, made asset copying a build target (shader-only edits now reach Build/). Re-verified after merge: VK vs GL 0.000 for all three, `--cycle-scenes 3` exit 0 with 0 errors, leaks 0. Agents' own reports: grass 200k blades 3.8 ms GPU (Release); water phase wraps show no per-frame diff spike; snow trail/recovery/reset/particle growth verified, VK=GL. | (this commit) |
| 2026-11-28 | M7 cross-platform | All 7 scenes ✅ on macOS VK/GL, WebGL (Safari), Android GLES/VK (lifecycle tests 0 errors). Main panel starts collapsed on narrow screens. `Docs/PLATFORM_SUPPORT.md` with matrix, capabilities per backend and which fallbacks are exercised. Not covered: WebGPU (no browser here), real Android hardware, Windows. | (this commit) |
| 2026-11-28 | M8 benchmarks | `Docs/RENDERING_FEATURES.md`: techniques/params per scene, benchmark configuration, Release VK + GL tables for 6 scenes × 3 presets, Flow Field experiments (anim LOD, animation off, separation, culling), limitations. All scenes at 100 fps (vsync) except Flow Field Medium 60 fps / High 22 fps on VK (geometry-bound). | (this commit) |
