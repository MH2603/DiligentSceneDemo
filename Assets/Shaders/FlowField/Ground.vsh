// Ground quad covering the navigation grid; no vertex buffer (triangle strip from vertex id).
#include "FlowField/Common.fxh"

struct PSInput
{
    float4 Pos : SV_POSITION;
    float2 UV  : TEX_COORD;
};

void main(in uint VertId : SV_VertexID, out PSInput PSIn)
{
    float2 uv    = float2(float(VertId & 1u), float(VertId >> 1u));
    float3 world = float3(lerp(g_Grid.x, g_Grid.z, uv.x), 0.0, lerp(g_Grid.y, g_Grid.w, uv.y));
    PSIn.Pos     = mul(float4(world, 1.0), g_ViewProj);
    PSIn.UV      = uv;
}
