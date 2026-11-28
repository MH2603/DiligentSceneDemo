// Interaction object: unit sphere scaled/translated to g_Ball.
#include "Snow/SnowCommon.fxh"

struct VSInput
{
    float3 Pos : ATTRIB0;
};

struct PSInput
{
    float4 Pos      : SV_POSITION;
    float3 WorldPos : WORLD_POS;
    float3 Normal   : NORMAL;
};

void main(in VSInput VSIn, out PSInput PSIn)
{
    float3 wp     = g_Ball.xyz + VSIn.Pos * g_Ball.w;
    PSIn.Pos      = mul(float4(wp, 1.0), g_ViewProj);
    PSIn.WorldPos = wp;
    PSIn.Normal   = VSIn.Pos;
}
