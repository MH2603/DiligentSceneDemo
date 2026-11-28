// Constants shared by the grass blades and the ground (one cbuffer, 160 bytes,
// rewritten every frame: parameter changes never touch PSOs or buffers).

cbuffer GrassConstants
{
    float4x4 g_ViewProj;  // transposed on the CPU, used as mul(pos, g_ViewProj)
    float4   g_CameraPos; // xyz = camera position, w = wind time (advances by dt * speed, frozen when wind is off)
    float4   g_Wind;      // xy = wind direction (world xz, normalized), z = strength (0 when wind is off)
    float4   g_Blade;     // x = height, y = bend strength, z = interaction radius, w = blade width
    float4   g_Interact;  // xy = interaction point (world xz), z = 1 if active, w = grass field half size
    float4   g_Light;     // xyz = direction the light travels (normalized), w = intensity
    float4   g_Ground;    // x = ground half size
};

#define GRASS_SUN_COLOR     float3(1.00, 0.95, 0.85)
#define GRASS_AMBIENT_COLOR float3(0.30, 0.36, 0.45)

// Ground marker for the interaction point: 0 outside, 1 on the ring at the radius.
float InteractionRing(float2 xz)
{
    float d = length(xz - g_Interact.xy);
    return g_Interact.z * (1.0 - smoothstep(0.0, 0.07, abs(d - g_Blade.z)));
}
