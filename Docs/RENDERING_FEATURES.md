# Rendering Features and Benchmarks

## Scenes and techniques

| Scene | Technique | Draws | Key parameters (`--set <scene>.<id>=…`) |
|---|---|---|---|
| `helmet` | glTF PBR via DiligentFX `GLTF_PBR_Renderer`, IBL (prefiltered + irradiance cubes) + directional light | 1 per primitive | `metallic`, `roughness`, `light`, `env`, `rotation` |
| `animation` | glTF skeletal animation (19 joints) through the shared PBR skinning path | 1 | `play`, `speed`, `time`, `rotation` |
| `grass` | one blade mesh, per-instance vertex buffer, wind + interaction bending in the VS, one instanced draw | 2 | `count`, `height`, `wind_strength`, `wind_speed`, `wind_dir`, `bend`, `radius`, `wind`, `reset` |
| `water` | CPU-generated flow map + tiling normal map, two-phase flow animation (2 layers), Schlick Fresnel with IBL reflection, alpha blending over an opaque basin; fallback PSO | 2 | `flow_speed`, `flow_dir`, `wave_strength`, `normal_scale`, `water_color`, `transparency`, `fresnel`, `foam`, `fallback`, `reset` |
| `snow` | ping-pong render-target heightmap (R16F → RGBA16F → RGBA8) with stamping + recovery, displaced grid, CPU snowflake sim drawn as instanced billboards | 4 | `particles`, `density`, `wind_dir`, `wind`, `deform`, `recovery`, `particle_speed`, `wander`, `reset` |
| `flow_field` | CPU flow field (Dijkstra integration, no corner cutting) + SoA agents; animation baked into an RGBA32F joint texture, instanced GPU skinning with per-instance time and distance animation LOD; CPU frustum culling; debug heat map / arrows / obstacles | 3 | `agents`, `grid`, `speed`, `animation`, `simulation`, `separation`, `culling`, `anim_lod`, `show_*`, `tool`, `brush`, `validate` |

All custom shaders are HLSL, compiled by Diligent for every backend, and use only what GL 4.1 / WebGL 2 /
GLES 3.0 provide (no compute, no storage buffers, constant buffers far below 16 KB).

## Benchmark configuration

Comparisons are only meaningful with the same configuration (spec §10.2). These numbers use:

- Apple M4 (10-core), macOS, Release build, window 1280×720, `--no-ui`, vsync on (display at 100 Hz, so FPS caps at 100)
- Default camera of each scene, default parameters, `--quality low|medium|high`
- `--frames 600 --metrics out.json --metrics-warmup 120` (480 measured frames)

```sh
./Build/macos-release/DiligentSceneDemo --mode vk --frames 600 --no-ui --scene <id> --quality <q> \
    --metrics out.json --metrics-warmup 120
```

Columns: average FPS, 95th-percentile frame interval, CPU work per frame (excludes the vsync wait), CPU
simulation (`Update`), GPU frame time (timestamps; n/a on macOS GL), and submitted draws/triangles/instances.

### Vulkan (MoltenVK)

| Scene | Quality | FPS | Frame p95 ms | CPU frame ms | CPU update ms | GPU ms | Draws | Triangles | Instances |
|---|---|---|---|---|---|---|---|---|---|
| helmet | any | 100 | 10.3 | 0.05 | 0.00 | 0.5 | 1 | 15k | 1 |
| animation | any | 100 | 10.3 | 0.07 | 0.02 | 0.35 | 1 | 5k | 1 |
| grass | low | 100 | 10.3 | 0.04 | 0.00 | 0.38 | 2 | 25k | 5,000 |
| grass | medium | 100 | 10.4 | 0.04 | 0.00 | 0.45 | 2 | 50k | 10,000 |
| grass | high | 100 | 10.2 | 0.03 | 0.00 | 2.84 | 2 | 250k | 50,000 |
| water | any | 100 | 10.3 | 0.04 | 0.00 | 0.55 | 2 | 106k | 2 |
| snow | low | 100 | 10.4 | 0.14 | 0.08 | 0.56 | 4 | 38k | 2,003 |
| snow | medium | 100 | 10.4 | 0.48 | 0.39 | 0.70 | 4 | 152k | 10,003 |
| snow | high | 100 | 10.3 | 1.52 | 1.32 | 1.28 | 4 | 605k | 40,003 |
| flow_field | low (500 agents) | 100 | 10.4 | 0.22 | 0.15 | 2.0 | 3 | 2.2M | 1,147 |
| flow_field | medium (2,000) | 60 | 21.2 | 0.89 | 0.74 | 10.8 | 3 | 9.0M | 2,608 |
| flow_field | high (8,000) | 22 | 51.1 | 4.53 | 4.13 | 38.5 | 3 | 36.8M | 8,559 |

### OpenGL 4.1

GPU time is not available. CPU frame time is higher than on Vulkan because the GL driver does more work on the
submitting thread (~4 ms even for one draw).

| Scene | Quality | FPS | Frame p95 ms | CPU frame ms | CPU update ms |
|---|---|---|---|---|---|
| helmet / animation / water | any | 100 | 12.5–12.6 | 3.7–4.3 | ≤ 0.01 |
| grass | high | 100 | 12.4 | 3.0 | 0.00 |
| snow | high | 100 | 12.9 | 4.8 | 1.11 |
| flow_field | medium | 73 | 21.3 | 12.4 | 0.58 |
| flow_field | high | 23.5 | 51.8 | 41.9 | 3.79 |

### Flow Field experiments (Vulkan, Release, 10,000 agents, default camera)

| Variant | GPU ms | CPU update ms | Notes |
|---|---|---|---|
| all agents interpolate two frames (`anim_lod=200`) | 50.8 | 5.6 | 24 joint-texture fetches per vertex |
| default animation LOD (30 m) | 31.4 | 4.7 | far agents: nearest frame (12 fetches) |
| nearest frame everywhere (`anim_lod=0`) | 30.7 | 5.3 | |
| animation off (static pipeline, no skinning) | 30.7 | 5.4 | → the remaining ~31 ms is geometry: 10k × 4,672 triangles |
| separation off | 50.7 | 0.34 | agent–agent separation dominates CPU simulation |
| culling off | 52.0 | 2.9 | everything is on screen at the default camera, so culling only costs CPU here |

Simulation (Release, measured by unit-test perf case): integration + direction field for 256×256 in 3.0 ms;
10k-agent update 0.33 ms (1.4 ms with separation).

## Known limitations

- The Flow Field crowd is geometry-bound at high counts: there is no mesh LOD for CesiumMan (4,672 triangles).
  A lower-poly LOD for distant agents would be the next optimization.
- No shadows in any scene; custom scenes use Lambert/Blinn-Phong lighting, not the PBR model.
- The shared environment map is an indoor HDR (papermill), which tints water reflections.
- Grass draws every blade (no culling or distance density reduction).
- Snow's interaction sphere doesn't read back the heightmap (no CPU readback by design).
- Android numbers come from the emulator only; WebGPU is built but untested.
