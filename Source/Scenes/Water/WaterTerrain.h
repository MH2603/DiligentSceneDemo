#pragma once

// Procedural content of the Flowing Water scene (CPU only, no Diligent GPU objects):
// the riverbed height field, the flow map and the tileable normal map.
// Everything is generated once at Initialize; nothing here is loaded from disk.

#include <cstdint>
#include <vector>

namespace Water
{

// World-space extent of the basin (x, z in [-kHalfSize, kHalfSize]); the water plane is y = 0.
constexpr float kHalfSize = 6.0f;
constexpr float kMaxDepth = 1.0f; // depth stored in the flow map is depth / kMaxDepth

// Riverbed / bank height at world (x, z). Below 0 = under water.
float TerrainHeight(float x, float z);

// Flow velocity (world x, z per second, |v| <= 1) at world (x, z), before the global
// direction/speed parameters are applied. Zero on dry land.
void FlowVelocity(float x, float z, float& vx, float& vz);

// RGBA8 flow map, size x size texels over the basin:
//   R,G = flow velocity * 0.5 + 0.5, B = water depth / kMaxDepth, A = 1.
std::vector<uint8_t> BuildFlowMap(uint32_t size);

// Tileable RGBA8 normal map with a full CPU-built mip chain (mip 0 first, each mip size >> 1).
//   R,G,B = tangent-space normal * 0.5 + 0.5 (z up), A = height (foam pattern).
// size must be a power of two.
std::vector<std::vector<uint8_t>> BuildNormalMapMips(uint32_t size);

} // namespace Water
