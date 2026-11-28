// Ground quad (two triangles from the vertex id, no vertex buffer).

#include "Grass/GrassCommon.fxh"

struct PSInput
{
    float4 Pos      : SV_POSITION;
    float3 WorldPos : WORLD_POS;
};

void main(in uint VertId : SV_VertexID, out PSInput PSIn)
{
    float2 corners[6];
    corners[0] = float2(-1.0, -1.0);
    corners[1] = float2( 1.0, -1.0);
    corners[2] = float2( 1.0,  1.0);
    corners[3] = float2(-1.0, -1.0);
    corners[4] = float2( 1.0,  1.0);
    corners[5] = float2(-1.0,  1.0);

    float2 xz     = corners[VertId] * g_Ground.x;
    PSIn.WorldPos = float3(xz.x, 0.0, xz.y);
    PSIn.Pos      = mul(float4(PSIn.WorldPos, 1.0), g_ViewProj);
}
