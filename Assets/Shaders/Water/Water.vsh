// Water surface grid at y = 0. Small analytic swell (shader animation, no CPU vertex
// updates); the detailed waves come from the normal maps in the pixel shader.
#include "Water/WaterCommon.fxh"

struct VSInput
{
    float2 XZ : ATTRIB0;
};

struct PSInput
{
    float4 Pos      : SV_POSITION;
    float3 WorldPos : WORLD_POS;
};

void main(in VSInput VSIn, out PSInput PSIn)
{
    float  t = g_CameraPos.w;
    float2 p = VSIn.XZ;
    float  y = g_Extra.z * (sin(dot(p, float2(0.9, 1.3)) - 1.7 * t) + 0.6 * sin(dot(p, float2(-1.7, 0.6)) - 2.3 * t));
    float3 world  = float3(p.x, y, p.y);
    PSIn.Pos      = mul(float4(world, 1.0), g_ViewProj);
    PSIn.WorldPos = world;
}
