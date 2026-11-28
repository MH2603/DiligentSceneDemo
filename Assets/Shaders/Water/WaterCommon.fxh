// Constants shared by the basin and water shaders of the Flowing Water scene.
// Updated once per frame by WaterScene::Render(); every material parameter lives
// here, so changing one never recreates a pipeline, buffer or texture.

cbuffer WaterConstants
{
    float4x4 g_ViewProj;    // transposed on upload, use mul(float4(p, 1), g_ViewProj)
    float4   g_CameraPos;   // xyz = camera position, w = scene time (s)
    float4   g_LightDir;    // xyz = direction the light travels (normalized), w = intensity
    float4   g_WaterColor;  // rgb = linear water color, a = unused
    float4   g_Flow;        // xy = global flow rotation*scale (complex multiplier), z = flow speed, w = phase period (s)
    float4   g_Phase;       // x,y = main layer phases [0,1), z,w = detail layer phases
    float4   g_Jump;        // scalar uv jumps: x,y = main layer A/B, z,w = detail layer A/B (change only at weight 0)
    float4   g_Material;    // x = wave strength, y = normal scale (tiles per unit), z = transparency, w = fresnel strength
    float4   g_Extra;       // x = env map mip, y = foam amount, z = vertex wave amplitude, w = unused
    float4   g_Terrain;     // xy = basin min corner (world xz), zw = 1 / basin size
};

// Flow map uv for a world-space xz position.
float2 BasinUV(float2 xz)
{
    return (xz - g_Terrain.xy) * g_Terrain.zw;
}
