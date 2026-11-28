// Constants shared by all Flow Field scene shaders (mirrors FlowFieldConstants in C++).
// Matrices are uploaded transposed and used as mul(float4(p, 1), M) (row-vector math).

cbuffer FFConstants
{
    float4x4 g_ViewProj;
    float4   g_LightDir;    // xyz: direction the light travels (world)
    float4   g_LightColor;  // rgb
    float4   g_Ambient;     // rgb
    float4   g_Anim;        // x: bake fps, y: baked frame count, z: joint count, w: model yaw offset (rad)
    float4   g_Agent;       // x: agent scale, y: animation LOD distance (beyond it: nearest baked frame, no interpolation)
    float4   g_CameraPos;   // xyz: camera position (world)
    float4   g_Grid;        // x: min X, y: min Z, z: max X, w: max Z (world)
    float4   g_Static0;     // columns 0..2 of the bind-pose transform (non-skinned path)
    float4   g_Static1;
    float4   g_Static2;
};

float3 ShadeLambert(float3 albedo, float3 normal)
{
    float diffuse = saturate(dot(normalize(normal), -g_LightDir.xyz));
    return albedo * (g_Ambient.rgb + diffuse * g_LightColor.rgb);
}

// Rotation about +Y: yaw 0 keeps +Z, positive yaw turns +Z toward +X
// (same convention as Sim::AgentSystem headings).
float3 RotateY(float3 v, float yaw)
{
    float s = sin(yaw);
    float c = cos(yaw);
    return float3(v.x * c + v.z * s, v.y, -v.x * s + v.z * c);
}
