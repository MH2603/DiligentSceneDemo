// Riverbed / banks: static grid mesh generated on the CPU.
#include "Water/WaterCommon.fxh"

struct VSInput
{
    float3 Pos    : ATTRIB0;
    float3 Normal : ATTRIB1;
    float3 Color  : ATTRIB2;
};

struct PSInput
{
    float4 Pos      : SV_POSITION;
    float3 WorldPos : WORLD_POS;
    float3 Normal   : NORMAL;
    float3 Color    : COLOR0;
};

void main(in VSInput VSIn, out PSInput PSIn)
{
    PSIn.Pos      = mul(float4(VSIn.Pos, 1.0), g_ViewProj);
    PSIn.WorldPos = VSIn.Pos;
    PSIn.Normal   = VSIn.Normal;
    PSIn.Color    = VSIn.Color;
}
