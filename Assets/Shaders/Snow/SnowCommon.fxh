// Constants shared by every Snow pass (one dynamic buffer, updated once per frame).
// Layout must match SnowConstants in Source/Scenes/Snow/SnowScene.cpp.
//
// Heightmap convention: one channel, c = compression in [0, 1] (0 = undisturbed snow,
// 1 = pressed down to the ground). Snow surface height = depth * (1 - c).
// Texel (u, v) of the heightmap covers world XZ = FieldMin + (u, v) * FieldSize.

cbuffer SnowConstants
{
    float4x4 g_ViewProj;
    float4   g_CameraPos;   // xyz camera position
    float4   g_CameraRight; // xyz camera right (world), w = flake base size (m)
    float4   g_CameraUp;    // xyz camera up (world), w = flake opacity
    float4   g_LightDir;    // xyz direction TOWARD the sun (normalized), w = sparkle on (0/1)
    float4   g_Field;       // xy = field min XZ, z = field size (m), w = 1 / size
    float4   g_Snow;        // x = snow depth (m), y = 1 / heightmap resolution, z = texel size (m), w = grid quads per side
    float4   g_StampA;      // xy = stamp segment start XZ, z = sphere radius, w = compression at the centre
    float4   g_StampB;      // xy = stamp segment end XZ, z = stamp active (0/1), w = recovery amount this frame
    float4   g_Ball;        // xyz sphere centre, w = radius
    float4   g_FogColor;    // rgb linear fog colour, w = fog density (1/m)
};

float3 ApplyFog(float3 color, float3 worldPos)
{
    float d = length(worldPos - g_CameraPos.xyz);
    float f = 1.0 - exp(-d * g_FogColor.w);
    return lerp(color, g_FogColor.rgb, f);
}
